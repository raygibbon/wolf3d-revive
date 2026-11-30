/* SPDX-License-Identifier: GPL-2.0-only */
/* Android-only game-data acquisition. The engine keeps its directory-based
   loader: user-owned WL6 files are staged, validated and only then committed
   into app-private storage. A failed or interrupted import never replaces an
   installed dataset. */
#include "android_data.h"
#include "engine/ID_CA.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <SDL3/SDL.h>

static const char *const required_files[] = {
    "AUDIOHED.WL6", "AUDIOT.WL6", "GAMEMAPS.WL6", "MAPHEAD.WL6",
    "VGADICT.WL6", "VGAGRAPH.WL6", "VGAHEAD.WL6", "VSWAP.WL6"
};
#define REQUIRED_COUNT (sizeof(required_files) / sizeof(required_files[0]))
#define IMPORT_PATH_MAX 4096
static char private_dir[IMPORT_PATH_MAX];

static bool CopyText(char *dst, size_t size, const char *src)
{
    if (!dst || !size || !src) return false;
    int written = snprintf(dst, size, "%s", src);
    return written >= 0 && (size_t)written < size;
}

static bool Error(char *error, size_t size, const char *message)
{
    if (error && size) (void)SDL_strlcpy(error, message, size);
    return false;
}

/* Fast check used before gameplay. Full structural validation happens in
   CA_ValidateDirectory() before an import is committed. */
bool AndroidData_ValidateDirectory(const char *directory)
{
    if (!directory || !*directory) return false;
    for (size_t i = 0; i < REQUIRED_COUNT; ++i) {
        char path[IMPORT_PATH_MAX];
        bool slash = directory[0] && directory[strlen(directory) - 1] == '/';
        int written = SDL_snprintf(path, sizeof(path), "%s%s%s", directory,
                                   slash ? "" : "/", required_files[i]);
        if (written <= 0 || (size_t)written >= sizeof(path)) return false;
        SDL_PathInfo info;
        if (!SDL_GetPathInfo(path, &info) || info.type != SDL_PATHTYPE_FILE || info.size == 0) return false;
        FILE *file = fopen(path, "rb");
        if (!file) return false;
        int first = fgetc(file);
        (void)fclose(file);
        if (first == EOF) return false;
    }
    return true;
}

static const char *EncodedColon(const char *tail)
{
    for (const char *p = tail; p[0] && p[1] && p[2]; ++p)
        if (p[0] == '%' && p[1] == '3' && (p[2] == 'A' || p[2] == 'a')) return p;
    return NULL;
}

/* Decode the final document name. SAF content URIs commonly encode the row id
   and display name as `.../document/<id>%3A<name>`; plain paths are accepted
   too. Only known WL6 names are ever used to write files. */
void AndroidData_CanonicalName(const char *uri, char name[ANDROID_DATA_NAME_MAX])
{
    if (!uri || !name) { if (name) *name = 0; return; }
    const char *tail = strrchr(uri, '/');
    tail = tail ? tail + 1 : uri;
    const char *colon = strrchr(tail, ':');
    const char *encoded = EncodedColon(tail);
    if (encoded && colon && colon > encoded) encoded = NULL;
    const char *start = encoded ? encoded + 3 : (colon ? colon + 1 : tail);
    size_t n = 0;
    for (const char *p = start; *p && n + 1 < ANDROID_DATA_NAME_MAX; ++p) {
        unsigned char c = (unsigned char)*p;
        if (c == '?' || c == '#') break;
        if (c == '%' && p[1] && p[2]) {
            char digits[3] = {p[1], p[2], 0};
            char *end = NULL;
            long value = strtol(digits, &end, 16);
            if (end && *end == 0 && value >= 32 && value <= 126) {
                name[n++] = (char)value;
                p += 2;
                continue;
            }
        }
        name[n++] = (char)c;
    }
    name[n] = 0;
    for (size_t i = 0; i < n; ++i)
        if (name[i] >= 'a' && name[i] <= 'z') name[i] = (char)(name[i] - 'a' + 'A');
}

#ifdef __ANDROID__
#include <jni.h>
#include <SDL3/SDL_dialog.h>
#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_iostream.h>

/* SAF can expose opaque document ids with no readable name in the URI. Ask
   DocumentsContract for the real display name; fall back to URI decoding. */
static bool AndroidDisplayName(const char *uri, char name[ANDROID_DATA_NAME_MAX])
{
    if (!uri || !*uri) return false;
    JNIEnv *env = (JNIEnv *)SDL_GetAndroidJNIEnv();
    if (!env) return false;
    jclass uri_class = (*env)->FindClass(env, "android/net/Uri");
    jclass contract = (*env)->FindClass(env, "android/provider/DocumentsContract");
    if (!uri_class || !contract) goto cleanup;
    jmethodID parse = (*env)->GetStaticMethodID(env, uri_class, "parse",
        "(Ljava/lang/String;)Landroid/net/Uri;");
    jmethodID get_name = (*env)->GetStaticMethodID(env, contract, "getDocumentName",
        "(Landroid/net/Uri;)Ljava/lang/String;");
    if (!parse || !get_name) goto cleanup;
    jstring juri = (*env)->NewStringUTF(env, uri);
    if (!juri) goto cleanup;
    jobject parsed = (*env)->CallStaticObjectMethod(env, uri_class, parse, juri);
    (*env)->DeleteLocalRef(env, juri);
    if (!parsed) goto cleanup;
    jstring jname = (jstring)(*env)->CallStaticObjectMethod(env, contract, get_name, parsed);
    (*env)->DeleteLocalRef(env, parsed);
    if (!jname) goto cleanup;
    const char *chars = (*env)->GetStringUTFChars(env, jname, NULL);
    bool ok = false;
    if (chars) { ok = CopyText(name, ANDROID_DATA_NAME_MAX, chars); (*env)->ReleaseStringUTFChars(env, jname, chars); }
    (*env)->DeleteLocalRef(env, jname);
    if ((*env)->ExceptionCheck(env)) { (*env)->ExceptionClear(env); ok = false; }
    if (ok) AndroidData_CanonicalName(name, name);
    (*env)->DeleteLocalRef(env, uri_class);
    (*env)->DeleteLocalRef(env, contract);
    return ok;
cleanup:
    if ((*env)->ExceptionCheck(env)) (*env)->ExceptionClear(env);
    if (uri_class) (*env)->DeleteLocalRef(env, uri_class);
    if (contract) (*env)->DeleteLocalRef(env, contract);
    *name = 0;
    return false;
}
#else
static bool AndroidDisplayName(const char *uri, char name[ANDROID_DATA_NAME_MAX])
{
    (void)uri; (void)name;
    return false;
}
#endif

bool AndroidData_ResolveDocumentName(const char *uri, const char *display_name,
                                     char name[ANDROID_DATA_NAME_MAX])
{
    if (!name) return false;
    *name = 0;
    if (display_name && *display_name) {
        AndroidData_CanonicalName(display_name, name);
        if (*name) return true;
    }
    if (AndroidDisplayName(uri, name) && *name) return true;
    AndroidData_CanonicalName(uri, name);
    return *name != 0;
}

static bool PathExists(const char *path)
{
    SDL_PathInfo info;
    return SDL_GetPathInfo(path, &info);
}

/* Staging/backup directories live beside the installed wl6/ directory so no
   temporary state is ever placed inside the directory the engine loads. */
static bool SiblingPath(const char *destination, const char *suffix,
                        char *out, size_t size)
{
    if (!destination || !*destination || !out || !size) return false;
    size_t length = strlen(destination);
    if (length >= IMPORT_PATH_MAX) return false;
    while (length && destination[length - 1] == '/') --length;
    size_t start = length;
    while (start && destination[start - 1] != '/') --start;
    int written = SDL_snprintf(out, size, "%.*s%.*s%s", (int)start, destination,
                               (int)(length - start), destination + start, suffix);
    return written > 0 && (size_t)written < size;
}

enum { MAX_DIRECTORY_ENTRIES = 128, MAX_REMOVE_DEPTH = 8 };
typedef struct {
    char names[MAX_DIRECTORY_ENTRIES][256];
    unsigned count;
    bool overflow;
} entry_list;

static SDL_EnumerationResult SDLCALL CollectEntry(void *userdata, const char *dirname,
                                                  const char *fname)
{
    entry_list *list = userdata;
    (void)dirname;
    if (list->count >= MAX_DIRECTORY_ENTRIES || !fname || !*fname) { list->overflow = true; return SDL_ENUM_FAILURE; }
    if (!CopyText(list->names[list->count], sizeof(list->names[0]), fname)) { list->overflow = true; return SDL_ENUM_FAILURE; }
    ++list->count;
    return SDL_ENUM_CONTINUE;
}

static bool RemoveTreeDepth(const char *path, unsigned depth)
{
    if (!PathExists(path)) return true;
    if (depth > MAX_REMOVE_DEPTH) return false;
    entry_list list;
    memset(&list, 0, sizeof(list));
    if (!SDL_EnumerateDirectory(path, CollectEntry, &list) || list.overflow) return false;
    for (unsigned i = 0; i < list.count; ++i) {
        char child[IMPORT_PATH_MAX];
        int written = SDL_snprintf(child, sizeof(child), "%s/%s", path, list.names[i]);
        if (written <= 0 || (size_t)written >= sizeof(child)) return false;
        SDL_PathInfo info;
        if (SDL_GetPathInfo(child, &info) && info.type == SDL_PATHTYPE_DIRECTORY &&
            !RemoveTreeDepth(child, depth + 1)) return false;
        if (!SDL_RemovePath(child)) return false;
    }
    return SDL_RemovePath(path);
}
static bool RemoveTree(const char *path) { return RemoveTreeDepth(path, 0); }

static int KnownIndex(const char *name)
{
    if (!name) return -1;
    for (size_t i = 0; i < REQUIRED_COUNT; ++i)
        if (!SDL_strcmp(name, required_files[i])) return (int)i;
    return -1;
}

/* Copy through SDL streams so the same code reads local paths in tests and
   content URIs on Android. Both per-file and aggregate bytes are bounded. */
static bool CopyDocument(const char *source, const char *destination, size_t *total,
                         char *error, size_t error_size)
{
    SDL_IOStream *input = SDL_IOFromFile(source, "rb");
    if (!input) return Error(error, error_size, "Cannot open selected game-data document");
    Sint64 reported = SDL_GetIOSize(input);
    if (reported > (Sint64)ANDROID_DATA_MAX_FILE_BYTES ||
        (reported >= 0 && (size_t)reported > ANDROID_DATA_MAX_TOTAL_BYTES - *total)) {
        (void)SDL_CloseIO(input);
        return Error(error, error_size, "Selected game-data document exceeds the import size limit");
    }
    FILE *output = fopen(destination, "wb");
    if (!output) {
        (void)SDL_CloseIO(input);
        return Error(error, error_size, "Cannot create staged game-data file");
    }
    unsigned char buffer[65536];
    size_t copied = 0;
    bool ok = true;
    for (;;) {
        size_t read = SDL_ReadIO(input, buffer, sizeof(buffer));
        if (read) {
            if (copied > ANDROID_DATA_MAX_FILE_BYTES - read ||
                *total > ANDROID_DATA_MAX_TOTAL_BYTES - read ||
                fwrite(buffer, 1, read, output) != read) { ok = false; break; }
            copied += read;
        }
        if (read < sizeof(buffer)) {
            if (SDL_GetIOStatus(input) == SDL_IO_STATUS_ERROR) ok = false;
            break;
        }
    }
    if (fclose(output) != 0) ok = false;
    (void)SDL_CloseIO(input);
    if (!ok) return Error(error, error_size, "Game-data document was unreadable or truncated");
    *total += copied;
    return true;
}

static void WriteSources(const char *stage, const android_data_document_t *documents, unsigned count)
{
    char path[IMPORT_PATH_MAX];
    if (SDL_snprintf(path, sizeof(path), "%s/sources.txt", stage) <= 0) return;
    FILE *file = fopen(path, "wb");
    if (!file) return;
    for (unsigned i = 0; i < count; ++i) {
        const char *source = documents[i].source;
        if (!source) continue;
        if (fputs(source, file) < 0 || fputc('\n', file) == EOF) break;
    }
    (void)fclose(file);
}

static bool CommitDataset(const char *stage, const char *destination, const char *backup)
{
    bool existing = PathExists(destination);
    if (existing && !SDL_RenamePath(destination, backup)) return false;
    if (!SDL_RenamePath(stage, destination)) {
        if (existing) (void)SDL_RenamePath(backup, destination);
        return false;
    }
    if (existing) (void)RemoveTree(backup); /* stale backup is cleaned again on recovery */
    return true;
}

bool AndroidData_Recover(const char *destination, char *error, size_t error_size)
{
    char stage[IMPORT_PATH_MAX], backup[IMPORT_PATH_MAX];
    if (!SiblingPath(destination, ".stage", stage, sizeof(stage)) ||
        !SiblingPath(destination, ".backup", backup, sizeof(backup)))
        return Error(error, error_size, "Game-data recovery path is too long.");
    if (PathExists(stage) && !RemoveTree(stage))
        return Error(error, error_size, "Cannot remove an interrupted game-data import.");
    if (!PathExists(backup)) return true;
    if ((!PathExists(destination) || !AndroidData_ValidateDirectory(destination)) &&
        AndroidData_ValidateDirectory(backup)) {
        if (PathExists(destination) && !RemoveTree(destination))
            return Error(error, error_size, "Cannot clear incomplete game data before recovery.");
        if (!SDL_RenamePath(backup, destination))
            return Error(error, error_size, "Cannot restore the previous game-data installation.");
        return true;
    }
    if (!RemoveTree(backup))
        return Error(error, error_size, "Cannot remove a stale game-data backup.");
    return true;
}

bool AndroidData_ImportDocuments(const android_data_document_t *documents, unsigned count,
                                 const char *destination, char *error, size_t error_size)
{
    if (error && error_size) *error = 0;
    if (!documents || !count || count > ANDROID_DATA_MAX_DOCUMENTS || !destination || !*destination)
        return Error(error, error_size, "Invalid game-data selection.");
    char stage[IMPORT_PATH_MAX], backup[IMPORT_PATH_MAX];
    if (!SiblingPath(destination, ".stage", stage, sizeof(stage)) ||
        !SiblingPath(destination, ".backup", backup, sizeof(backup)))
        return Error(error, error_size, "Game-data import path is too long.");
    if (!AndroidData_Recover(destination, error, error_size)) return false;
    (void)RemoveTree(stage);
    if (!SDL_CreateDirectory(stage) && !PathExists(stage))
        return Error(error, error_size, "Cannot create game-data staging storage.");

    bool seen[REQUIRED_COUNT] = {0};
    size_t total = 0;
    for (unsigned i = 0; i < count; ++i) {
        char name[ANDROID_DATA_NAME_MAX], path[IMPORT_PATH_MAX];
        if (!documents[i].source || !AndroidData_ResolveDocumentName(documents[i].source,
                documents[i].display_name, name)) {
            (void)RemoveTree(stage);
            return Error(error, error_size, "A selected document has no usable WL6 name.");
        }
        int index = KnownIndex(name);
        if (index < 0) continue; /* SAF may return unrelated extra documents */
        if (seen[index]) {
            (void)RemoveTree(stage);
            return Error(error, error_size, "Duplicate WL6 filename in the selection.");
        }
        int written = SDL_snprintf(path, sizeof(path), "%s/%s", stage, name);
        if (written <= 0 || (size_t)written >= sizeof(path)) {
            (void)RemoveTree(stage);
            return Error(error, error_size, "Game-data staging path is too long.");
        }
        if (!CopyDocument(documents[i].source, path, &total, error, error_size)) {
            (void)RemoveTree(stage);
            return false;
        }
        seen[index] = true;
    }
    for (size_t i = 0; i < REQUIRED_COUNT; ++i) {
        if (seen[i]) continue;
        (void)RemoveTree(stage);
        return Error(error, error_size, "The selection is incomplete. Select all eight WL6 files from one folder.");
    }
    WriteSources(stage, documents, count);
    if (!CA_ValidateDirectory(stage)) {
        char message[512];
        (void)SDL_snprintf(message, sizeof(message), "Incompatible WL6 data: %s", CA_Error());
        (void)RemoveTree(stage);
        return Error(error, error_size, message);
    }
    if (!CommitDataset(stage, destination, backup)) {
        (void)RemoveTree(stage);
        return Error(error, error_size, "Cannot commit game data; previous data was kept.");
    }
    return true;
}

#ifdef __ANDROID__
static bool EnsurePrivateDirectory(char *error, size_t error_size)
{
    if (*private_dir) return true;
    char *prefs = SDL_GetPrefPath(NULL, "wolf3d-revive");
    if (!prefs) return Error(error, error_size, "App-private storage is unavailable.");
    int written = SDL_snprintf(private_dir, sizeof(private_dir), "%swl6/", prefs);
    SDL_free(prefs);
    if (written <= 0 || (size_t)written >= sizeof(private_dir)) {
        private_dir[0] = 0;
        return Error(error, error_size, "Game-data path is too long.");
    }
    if (!SDL_CreateDirectory(private_dir)) {
        SDL_PathInfo info;
        if (!SDL_GetPathInfo(private_dir, &info) || info.type != SDL_PATHTYPE_DIRECTORY) {
            char message[256];
            (void)SDL_snprintf(message, sizeof(message), "Cannot create game-data storage: %s", SDL_GetError());
            private_dir[0] = 0;
            return Error(error, error_size, message);
        }
    }
    return true;
}

enum { MAX_SELECTED = ANDROID_DATA_MAX_DOCUMENTS, MAX_URI = 1024 };
static char selected[MAX_SELECTED][MAX_URI];
static unsigned selected_count;
static SDL_AtomicInt dialog_done;
static int dialog_result; /* 1 ok, -1 dialog error, -2 cancelled */
static char dialog_error[256];

static void SDLCALL DialogCallback(void *userdata, const char *const *filelist, int filter)
{
    (void)userdata;
    (void)filter;
    selected_count = 0;
    dialog_result = -2;
    dialog_error[0] = 0;
    if (filelist && *filelist) {
        for (unsigned i = 0; i < MAX_SELECTED && filelist[i]; ++i) {
            (void)SDL_strlcpy(selected[i], filelist[i], sizeof(selected[i]));
            ++selected_count;
        }
        dialog_result = selected_count ? 1 : -2;
    } else if (!filelist) {
        dialog_result = -1;
        (void)SDL_strlcpy(dialog_error, SDL_GetError(), sizeof(dialog_error));
    }
    SDL_SetAtomicInt(&dialog_done, 1);
}
#endif /* __ANDROID__ */

const char *AndroidData_PrivateDirectory(void) { return private_dir; }

bool AndroidData_Resolve(const char *requested, char *out, size_t out_size,
                         char *error, size_t error_size)
{
    if (!out || !out_size) return false;
    if (requested && *requested) return CopyText(out, out_size, requested);
#ifdef __ANDROID__
    if (!EnsurePrivateDirectory(error, error_size)) return false;
    if (!AndroidData_Recover(private_dir, error, error_size)) return false;
    if (AndroidData_ValidateDirectory(private_dir) && CA_ValidateDirectory(private_dir))
        return CopyText(out, out_size, private_dir);
    return Error(error, error_size,
        "Wolf3D Revive needs valid WL6 files from your own copy. Choose all eight files again to repair the installation.");
#else
    (void)error; (void)error_size;
    return false;
#endif
}

bool AndroidData_BeginImport(char *error, size_t error_size)
{
#ifdef __ANDROID__
    if (SDL_GetAtomicInt(&dialog_done)) {
        (void)SDL_CompareAndSwapAtomicInt(&dialog_done, 1, 0);
        if (dialog_result == 1) return true;
    }
    if (!EnsurePrivateDirectory(error, error_size)) return false;
    const SDL_DialogFileFilter filters[] = { { "Wolfenstein 3D WL6 files", "*.WL6" } };
    selected_count = 0;
    dialog_result = 0;
    dialog_error[0] = 0;
    SDL_SetAtomicInt(&dialog_done, 0);
    /* SDL 3.4 returns void here and SDL 3.5 returns bool; failures are always
       delivered to the callback as a NULL file list, so ignore the return. */
    SDL_ShowOpenFileDialog(DialogCallback, NULL, NULL, filters, 1, NULL, true);
    if (SDL_GetAtomicInt(&dialog_done) && dialog_result == -1) {
        char message[256];
        (void)SDL_snprintf(message, sizeof(message), "Cannot open the file picker: %s",
                           *dialog_error ? dialog_error : SDL_GetError());
        SDL_SetAtomicInt(&dialog_done, 0);
        return Error(error, error_size, message);
    }
    return true;
#else
    (void)error; (void)error_size;
    return false;
#endif
}

bool AndroidData_ImportPending(void)
{
#ifdef __ANDROID__
    return SDL_GetAtomicInt(&dialog_done) == 0;
#else
    return false;
#endif
}

int AndroidData_PollImport(char *out, size_t out_size, char *error, size_t error_size)
{
#ifdef __ANDROID__
    if (!SDL_GetAtomicInt(&dialog_done)) return 0;
    if (!SDL_CompareAndSwapAtomicInt(&dialog_done, 1, 0)) return 0;
    if (dialog_result == -2) {
        if (error && error_size) (void)SDL_strlcpy(error, "Game-data selection was cancelled.", error_size);
        return -2;
    }
    if (dialog_result == -1) {
        if (error && error_size) {
            (void)SDL_snprintf(error, error_size, "File picker failed: %s",
                               *dialog_error ? dialog_error : SDL_GetError());
        }
        return -1;
    }
    if (!EnsurePrivateDirectory(error, error_size)) return -1;
    android_data_document_t documents[ANDROID_DATA_MAX_DOCUMENTS];
    for (unsigned i = 0; i < selected_count; ++i) {
        documents[i].source = selected[i];
        documents[i].display_name = NULL; /* resolved via DocumentsContract */
    }
    if (!AndroidData_ImportDocuments(documents, selected_count, private_dir, error, error_size)) return -1;
    if (!AndroidData_Resolve(NULL, out, out_size, error, error_size)) return -1;
    return 1;
#else
    (void)out; (void)out_size; (void)error; (void)error_size;
    return -1;
#endif
}
