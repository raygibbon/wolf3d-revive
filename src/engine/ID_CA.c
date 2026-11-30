/* SPDX-License-Identifier: GPL-2.0-only */
/* Direct port of the title graphics slice in WOLFSRC/ID_CA.C.
   Original Huffman tree numbering, chunk cache and file formats are retained.
   All disk integers are read explicitly; no far pointers or node fixups. */
#include "ID_CA.h"
#include "ID_VL.h"
#include "WL_UI_CANVAS.h"
#include "ID_MAP.h"
#include "ID_PM.h"
#include "platform/data_file.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#define CA_MAX_CHUNK ((size_t)4 * 1024 * 1024)
#define SPARSE UINT32_C(0xffffff)

memptr grsegs[NUMCHUNKS];
size_t grsizes[NUMCHUNKS];
pictabletype pictable[NUMPICS];
static huffnode grhuffman[255];
static uint32_t grstarts[NUMCHUNKS + 1];
static FILE *grhandle;
static char error[512], data_directory[4096];
static legacy_content_t active_content;
static bool content_active;
const char *CA_DataDirectory(void) { return data_directory; }

const char *CA_ResourceName(legacy_resource_t resource)
{
    const legacy_content_t *content = content_active ? &active_content : LegacyContent_Default();
    return LegacyContent_ResourceName(content, resource);
}

const char *CA_Error(void) { return error; }
bool CA_Fail(const char *format, ...)
{
    va_list args;
    va_start(args, format);
    (void)vsnprintf(error, sizeof(error), format, args);
    va_end(args);
    return false;
}
static uint16_t ReadLE16(const w3r_byte *p)
{
    return (uint16_t)((uint16_t)p[0] | (uint16_t)((uint16_t)p[1] << 8));
}
static uint32_t ReadLE32(const w3r_byte *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static bool ValidateNode(const huffnode table[255], unsigned node, w3r_byte state[255])
{
    uint16_t children[2];
    if (state[node] == 1) return CA_Fail("Cyclic graphics Huffman dictionary");
    if (state[node] == 2) return true;
    state[node] = 1;
    children[0] = table[node].bit0;
    children[1] = table[node].bit1;
    for (unsigned i = 0; i < 2; ++i) {
        if (children[i] > 510) return CA_Fail("Invalid graphics Huffman node %u", (unsigned)children[i]);
        if (children[i] >= 256 && !ValidateNode(table, (unsigned)children[i] - 256, state))
            return false;
    }
    state[node] = 2;
    return true;
}

bool CAL_ValidateHuffman(const huffnode table[255])
{
    w3r_byte state[255] = {0};
    if (!table) return CA_Fail("Missing Huffman dictionary");
    for (unsigned i = 0; i < 255; ++i)
        if (!ValidateNode(table, i, state)) return false;
    return true;
}

bool CAL_HuffExpand(const w3r_byte *source, size_t source_length,
                    w3r_byte *dest, size_t length, const huffnode table[255])
{
    size_t input = 0, output = 0;
    unsigned mask = 1, node = 254, depth = 0;
    if ((!source && source_length) || (!dest && length) || !table)
        return CA_Fail("Invalid Huffman buffers");
    while (output < length) {
        uint16_t code;
        if (input >= source_length) return CA_Fail("Truncated graphics Huffman stream");
        code = (source[input] & mask) ? table[node].bit1 : table[node].bit0;
        mask <<= 1;
        if (mask == 256) { mask = 1; ++input; }
        if (code < 256) {
            dest[output++] = (w3r_byte)code;
            node = 254;
            depth = 0;
        } else {
            if (code > 510 || ++depth > 255) return CA_Fail("Invalid/cyclic graphics Huffman code");
            node = (unsigned)code - 256;
        }
    }
    return true;
}

static FILE *CA_Open(const char *directory, const char *name)
{
    FILE *file = CA_OpenDataFile(directory, name);
    if (!file) (void)CA_Fail("Cannot open %s in '%s' (missing, ambiguous or unreadable; use --data)", name, directory);
    return file;
}

static bool CA_FileSize(FILE *file, const char *name, size_t *size)
{
    long end;
    if (fseek(file, 0, SEEK_END) != 0 || (end = ftell(file)) <= 0 ||
        (unsigned long)end > CA_MAX_ASSET_FILE || fseek(file, 0, SEEK_SET) != 0)
        return CA_Fail("%s is empty, unreadable or larger than 32 MiB", name);
    *size = (size_t)end;
    return true;
}

static bool CA_Read(FILE *file, void *dest, size_t length)
{
    return fread(dest, 1, length, file) == length || CA_Fail("Truncated/unreadable game-data file");
}

/* Used by transactional imports before an installed dataset is replaced. It
   applies the same structural rules as startup without binding active content
   or touching the cache, so a failed validation cannot affect gameplay. */
bool CA_ValidateDirectory(const char *data_dir)
{
    static const legacy_resource_t all[] = {
        LEGACY_RESOURCE_VSWAP, LEGACY_RESOURCE_MAPHEAD, LEGACY_RESOURCE_GAMEMAPS,
        LEGACY_RESOURCE_AUDIOHED, LEGACY_RESOURCE_AUDIOT, LEGACY_RESOURCE_VGADICT,
        LEGACY_RESOURCE_VGAHEAD, LEGACY_RESOURCE_VGAGRAPH
    };
    legacy_content_t content;
    legacy_content_error_t code = LegacyContent_Init(&content, data_dir);
    if (code != LEGACY_CONTENT_OK)
        return CA_Fail("Invalid data directory: %s", LegacyContent_ErrorString(code));
    legacy_resource_t missing = LEGACY_RESOURCE_COUNT;
    code = LegacyContent_ValidateAssets(&content, &missing);
    if (code != LEGACY_CONTENT_OK)
        return CA_Fail("Unusable WL6 resource %s: %s",
                       missing < LEGACY_RESOURCE_COUNT ? LegacyContent_ResourceName(&content, missing) : "set",
                       LegacyContent_ErrorString(code));
    for (size_t i = 0; i < sizeof(all) / sizeof(all[0]); ++i) {
        const char *name = LegacyContent_ResourceName(&content, all[i]);
        size_t size = 0;
        w3r_byte probe = 0;
        FILE *file = CA_Open(content.directory, name);
        if (!file) return false;
        bool ok = CA_FileSize(file, name, &size) && CA_Read(file, &probe, 1);
        (void)fclose(file);
        if (!ok) return false;
    }
    w3r_byte dict[1024];
    huffnode huffman[255];
    FILE *file = CA_Open(content.directory, LegacyContent_ResourceName(&content, LEGACY_RESOURCE_VGADICT));
    if (!file) return false;
    size_t size = 0;
    bool ok = CA_FileSize(file, "VGADICT.WL6", &size);
    if (ok && size != 1020 && size != 1024) ok = CA_Fail("VGADICT.WL6 must contain 255 or 256 four-byte nodes");
    if (ok) ok = CA_Read(file, dict, size);
    (void)fclose(file);
    if (!ok) return false;
    for (size_t i = 0; i < 255; ++i) {
        huffman[i].bit0 = ReadLE16(dict + i * 4);
        huffman[i].bit1 = ReadLE16(dict + i * 4 + 2);
    }
    if (!CAL_ValidateHuffman(huffman)) return false;
    w3r_byte head[(NUMCHUNKS + 1) * 3];
    uint32_t starts[NUMCHUNKS + 1];
    file = CA_Open(content.directory, LegacyContent_ResourceName(&content, LEGACY_RESOURCE_VGAHEAD));
    if (!file) return false;
    ok = CA_FileSize(file, "VGAHEAD.WL6", &size) && size == sizeof(head) &&
         CA_Read(file, head, sizeof(head));
    (void)fclose(file);
    if (!ok) return CA_Fail("Unsupported WL6 graphics layout: expected 149 chunks (450-byte VGAHEAD)");
    file = CA_Open(content.directory, LegacyContent_ResourceName(&content, LEGACY_RESOURCE_VGAGRAPH));
    if (!file) return false;
    size_t graph_size = 0;
    ok = CA_FileSize(file, "VGAGRAPH.WL6", &graph_size);
    (void)fclose(file);
    if (!ok) return false;
    uint32_t previous = 0;
    for (size_t i = 0; i <= NUMCHUNKS; ++i) {
        uint32_t offset = (uint32_t)head[i * 3] | ((uint32_t)head[i * 3 + 1] << 8) |
                          ((uint32_t)head[i * 3 + 2] << 16);
        starts[i] = offset;
        if (offset == SPARSE) continue;
        if (offset < previous || offset > graph_size)
            return CA_Fail("Invalid/nonmonotonic VGAHEAD offset at chunk %zu", i);
        previous = offset;
    }
    if (starts[0] != 0 || starts[NUMCHUNKS] != graph_size)
        return CA_Fail("VGAHEAD terminal offset does not match VGAGRAPH size");
    return true;
}

void CA_Shutdown(void)
{
    CA_UncacheMap(); PM_Shutdown(); data_directory[0]=0;
    memset(&active_content, 0, sizeof(active_content));
    content_active = false;
    if (grhandle) { (void)fclose(grhandle); grhandle = NULL; }
    for (int i = 0; i < NUMCHUNKS; ++i) {
        if (grsegs[i]) (void)MM_FreePtr(&grsegs[i]);
        grsizes[i] = 0;
    }
    memset(pictable, 0, sizeof(pictable));
}

static bool CAL_SetupGrFile(const legacy_content_t *content)
{
    w3r_byte dict[1024], head[(NUMCHUNKS + 1) * 3];
    const char *dict_name = LegacyContent_ResourceName(content, LEGACY_RESOURCE_VGADICT);
    const char *head_name = LegacyContent_ResourceName(content, LEGACY_RESOURCE_VGAHEAD);
    const char *graph_name = LegacyContent_ResourceName(content, LEGACY_RESOURCE_VGAGRAPH);
    FILE *file;
    size_t size;
    if (!dict_name || !head_name || !graph_name)
        return CA_Fail("Invalid legacy graphics resource selection");
    file = CA_Open(content->directory, dict_name);
    if (!file) return false;
    bool ok = CA_FileSize(file, dict_name, &size);
    if (ok && size != 1020 && size != 1024)
        ok = CA_Fail("%s must contain 255 or 256 four-byte nodes", dict_name);
    if (ok) ok = CA_Read(file, dict, size);
    (void)fclose(file);
    if (!ok) return false;
    for (size_t i = 0; i < 255; ++i) {
        grhuffman[i].bit0 = ReadLE16(dict + i * 4);
        grhuffman[i].bit1 = ReadLE16(dict + i * 4 + 2);
    }
    if (!CAL_ValidateHuffman(grhuffman)) return false;
    file = CA_Open(content->directory, head_name);
    if (!file) return false;
    ok = CA_FileSize(file, head_name, &size);
    if (ok && size != sizeof(head)) ok = CA_Fail("Unsupported WL6 graphics layout: expected 149 chunks (450-byte VGAHEAD)");
    if (ok) ok = CA_Read(file, head, sizeof(head));
    (void)fclose(file);
    if (!ok) return false;
    grhandle = CA_Open(content->directory, graph_name);
    if (!grhandle || !CA_FileSize(grhandle, graph_name, &size)) return false;
    uint32_t previous = 0;
    for (size_t i = 0; i <= NUMCHUNKS; ++i) {
        uint32_t offset = (uint32_t)head[i * 3] | ((uint32_t)head[i * 3 + 1] << 8) |
                          ((uint32_t)head[i * 3 + 2] << 16);
        grstarts[i] = offset;
        if (offset == SPARSE) continue;
        if (offset < previous || offset > size) return CA_Fail("Invalid/nonmonotonic VGAHEAD offset at chunk %zu", i);
        previous = offset;
    }
    if (grstarts[0] != 0 || grstarts[NUMCHUNKS] != size)
        return CA_Fail("VGAHEAD terminal offset does not match VGAGRAPH size");
    if (!CA_CacheGrChunk(STRUCTPIC)) return false;
    if (grsizes[STRUCTPIC] != NUMPICS * 4) return CA_Fail("Unsupported WL6 picture table size");
    const w3r_byte *raw = grsegs[STRUCTPIC];
    for (size_t i = 0; i < NUMPICS; ++i) {
        pictable[i].width = ReadLE16(raw + i * 4);
        pictable[i].height = ReadLE16(raw + i * 4 + 2);
    }
    return true;
}

bool CA_StartupWithContent(const legacy_content_t *content)
{
    static const legacy_resource_t required[] = {
        LEGACY_RESOURCE_VSWAP, LEGACY_RESOURCE_GAMEMAPS, LEGACY_RESOURCE_MAPHEAD,
        LEGACY_RESOURCE_AUDIOT, LEGACY_RESOURCE_AUDIOHED
    };
    legacy_content_error_t content_error;
    CA_Shutdown();
    error[0] = '\0';
    content_error = LegacyContent_Validate(content);
    if (content_error != LEGACY_CONTENT_OK)
        return CA_Fail("Invalid legacy content source: %s", LegacyContent_ErrorString(content_error));
    /* Value copy: callers own their descriptors and may clear or reuse them. */
    active_content = *content;
    content_active = true;
    /* Graphics startup checks presence; level and audio parsers have separate lifecycles. */
    for (size_t i = 0; i < sizeof(required) / sizeof(required[0]); ++i) {
        const char *name = LegacyContent_ResourceName(&active_content, required[i]);
        size_t size;
        w3r_byte probe;
        FILE *file = CA_Open(active_content.directory, name);
        if (!file) {
            char message[4200];
            (void)snprintf(message, sizeof(message), "Missing legacy content resource %s in '%s'", name, active_content.directory);
            CA_Shutdown();
            return CA_Fail("%s", message);
        }
        bool ok = CA_FileSize(file, name, &size) && CA_Read(file, &probe, 1);
        (void)fclose(file);
        if (!ok) {
            char message[4200];
            (void)snprintf(message, sizeof(message), "Unreadable legacy content resource %s in '%s'", name, active_content.directory);
            CA_Shutdown();
            return CA_Fail("%s", message);
        }
    }
    if (!CAL_SetupGrFile(&active_content)) { CA_Shutdown(); return false; }
    strcpy(data_directory, active_content.directory);
    return true;
}

bool CA_Startup(const char *data_dir)
{
    legacy_content_t content;
    legacy_content_error_t content_error;
    CA_Shutdown();
    error[0] = '\0';
    if (!data_dir || !*data_dir) return CA_Fail("Empty data directory; supply --data /path/to/WL6");
    if (strlen(data_dir)>=sizeof(data_directory)) return CA_Fail("Data directory too long");
    content_error = LegacyContent_Init(&content, data_dir);
    if (content_error != LEGACY_CONTENT_OK)
        return CA_Fail("Invalid legacy content source: %s", LegacyContent_ErrorString(content_error));
    return CA_StartupWithContent(&content);
}

bool CA_GrChunkPresent(int chunk)
{ return grhandle && chunk>=0 && chunk<NUMCHUNKS && grstarts[chunk]!=SPARSE; }

bool CA_CacheGrChunk(int chunk)
{
    memptr compressed = NULL;
    size_t length, expanded;
    int next;
    bool ok;
    if (!grhandle || chunk < 0 || chunk >= NUMCHUNKS)
        return CA_Fail("Invalid graphics cache request %d", chunk);
    if (grsegs[chunk]) { (void)MM_SetPurge(&grsegs[chunk], 0); return true; }
    if (grstarts[chunk] == SPARSE) return CA_Fail("Missing/sparse graphics chunk %d", chunk);
    next = chunk + 1;
    while (next <= NUMCHUNKS && grstarts[next] == SPARSE) ++next;
    if (next > NUMCHUNKS) return CA_Fail("Missing graphics chunk end offset");
    length = (size_t)(grstarts[next] - grstarts[chunk]);
    if (length < 5 || length > CA_MAX_CHUNK) return CA_Fail("Invalid compressed graphics chunk size");
    if (!MM_GetPtr(&compressed, length)) return CA_Fail("Out of memory reading graphics chunk");
    ok = fseek(grhandle, (long)grstarts[chunk], SEEK_SET) == 0 && CA_Read(grhandle, compressed, length);
    if (!ok) { (void)CA_Fail("Cannot read graphics chunk %d", chunk); goto done; }
    const w3r_byte *source = compressed;
    /* Original tile chunks omit the four-byte size field. */
    if (chunk >= STARTTILE8 && chunk < STARTEXTERNS) {
        expanded = NUMTILE8 * 64;
    } else {
        expanded = ReadLE32(source);
        source += 4;
        length -= 4;
    }
    if (!expanded || expanded > CA_MAX_CHUNK) { ok = CA_Fail("Invalid expanded graphics chunk size"); goto done; }
    if (!MM_GetPtr(&grsegs[chunk], expanded)) { ok = CA_Fail("Out of memory caching graphics chunk"); goto done; }
    ok = CAL_HuffExpand(source, length, grsegs[chunk], expanded, grhuffman);
    if (!ok) (void)MM_FreePtr(&grsegs[chunk]);
    else grsizes[chunk] = expanded;
done:
    (void)MM_FreePtr(&compressed);
    return ok;
}

bool CA_CacheScreen(int chunk)
{
    if (chunk < STARTPICS || chunk >= STARTPICS + NUMPICS)
        return CA_Fail("Invalid full-screen picture %d", chunk);
    if (pictable[chunk - STARTPICS].width != W3R_SCREEN_WIDTH ||
        pictable[chunk - STARTPICS].height != W3R_SCREEN_HEIGHT)
        return CA_Fail("Picture %d is not a 320x200 screen", chunk);
    if (!CA_CacheGrChunk(chunk)) return false;
    if (!VL_MemToScreen(grsegs[chunk], grsizes[chunk], W3R_SCREEN_WIDTH, W3R_SCREEN_HEIGHT, 0, 0))
        return CA_Fail("Invalid full-screen graphics chunk length");
    /* Full-screen art bypasses the primitive layer; refresh the enhanced
       canvas base before the next menu/title primitive draws over it. */
    W3R_UiCanvasInvalidateBase();
    return true;
}
