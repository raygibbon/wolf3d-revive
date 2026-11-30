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
#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_iostream.h>

enum { MAX_SELECTED = ANDROID_DATA_MAX_DOCUMENTS, MAX_URI = 1024, MAX_FOLDER_ENTRIES = 1024 };
/* SDL's file-dialog request codes start at 1 and are allocated internally. Use
   an application-owned code so our SAF result can never be mistaken for one of
   SDL's dialog results. */
enum { SAF_REQUEST_GAME_DATA_TREE = 0x5746, ANDROID_RESULT_OK = -1, ANDROID_RESULT_CANCELED = 0 };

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

#ifdef __ANDROID__
static bool SafClear(JNIEnv *env)
{
    if ((*env)->ExceptionCheck(env)) { (*env)->ExceptionClear(env); return true; }
    return false;
}

static bool SafString(JNIEnv *env, jstring value, char *out, size_t size)
{
    if (!value) return false;
    const char *chars = (*env)->GetStringUTFChars(env, value, NULL);
    if (!chars) { (void)SafClear(env); return false; }
    bool ok = CopyText(out, size, chars);
    (*env)->ReleaseStringUTFChars(env, value, chars);
    return ok;
}

/* SDL 3.4's bundled Java dialog still issues ACTION_OPEN_DOCUMENT for every
   dialog type. A real ACTION_OPEN_DOCUMENT_TREE result is a content tree URI,
   never a filesystem path; checking with DocumentsContract lets us fall back
   instead of treating that file URI as a directory. */
static int SafIsTreeUri(JNIEnv *env, const char *text, char *error, size_t error_size)
{
    if (!env || !text) return -1;
    jclass uri_class = NULL, contract = NULL;
    jmethodID parse = NULL, is_tree = NULL;
    jstring jtext = NULL;
    jobject uri = NULL;
    int result = -1;

    uri_class = (*env)->FindClass(env, "android/net/Uri");
    contract = (*env)->FindClass(env, "android/provider/DocumentsContract");
    if (!uri_class || !contract || SafClear(env)) goto cleanup;
    parse = (*env)->GetStaticMethodID(env, uri_class, "parse", "(Ljava/lang/String;)Landroid/net/Uri;");
    is_tree = (*env)->GetStaticMethodID(env, contract, "isTreeUri", "(Landroid/net/Uri;)Z");
    if (!parse || !is_tree || SafClear(env)) goto cleanup;
    jtext = (*env)->NewStringUTF(env, text);
    if (!jtext || SafClear(env)) goto cleanup;
    uri = (*env)->CallStaticObjectMethod(env, uri_class, parse, jtext);
    if (!uri || SafClear(env)) goto cleanup;
    jboolean tree = (*env)->CallStaticBooleanMethod(env, contract, is_tree, uri);
    if (SafClear(env)) goto cleanup;
    result = tree == JNI_FALSE ? 0 : 1;

cleanup:
    if (uri) (*env)->DeleteLocalRef(env, uri);
    if (jtext) (*env)->DeleteLocalRef(env, jtext);
    if (contract) (*env)->DeleteLocalRef(env, contract);
    if (uri_class) (*env)->DeleteLocalRef(env, uri_class);
    if (result < 0) (void)Error(error, error_size, "Android returned an unusable folder URI.");
    return result;
}

/* Enumerate a SAF document tree through ContentResolver/DocumentsContract.
   Only child document URIs are copied, so SDL_IOFromFile() still receives the
   content URI the user granted access to rather than a reconstructed path. */
static bool SafCollectTree(JNIEnv *env, const char *tree_text,
                           android_data_document_t *documents,
                           char sources[REQUIRED_COUNT][MAX_URI],
                           char names[REQUIRED_COUNT][ANDROID_DATA_NAME_MAX],
                           unsigned *count, char *error, size_t error_size)
{
    if (!env || !tree_text || !*tree_text || !documents || !sources || !names || !count)
        return Error(error, error_size, "Invalid folder selection.");

    jclass uri_class = NULL, contract = NULL, activity_class = NULL;
    jclass resolver_class = NULL, cursor_class = NULL, string_class = NULL;
    jmethodID parse = NULL, tree_id_method = NULL, children_method = NULL;
    jmethodID document_method = NULL, to_string_method = NULL;
    jmethodID get_resolver = NULL, query = NULL, column_index = NULL;
    jmethodID move_next = NULL, get_string = NULL, close_cursor = NULL;
    jobject activity = NULL, resolver = NULL, uri = NULL, children = NULL;
    jobject cursor = NULL, child_uri = NULL;
    jobjectArray projection = NULL, columns = NULL;
    jsize column_count = 0;
    jstring jtree = NULL, tree_id = NULL, name_key = NULL, id_key = NULL;
    jstring mime_key = NULL, jname = NULL, jdoc_id = NULL, jmime = NULL;
    jstring jchild_text = NULL;
    jint name_col = -1, id_col = -1, mime_col = -1;
    bool seen[REQUIRED_COUNT] = {false};
    bool ok = false;
    unsigned rows = 0;

    uri_class = (*env)->FindClass(env, "android/net/Uri");
    contract = (*env)->FindClass(env, "android/provider/DocumentsContract");
    if (!uri_class || !contract || SafClear(env)) goto cleanup;
    parse = (*env)->GetStaticMethodID(env, uri_class, "parse", "(Ljava/lang/String;)Landroid/net/Uri;");
    tree_id_method = (*env)->GetStaticMethodID(env, contract, "getTreeDocumentId", "(Landroid/net/Uri;)Ljava/lang/String;");
    children_method = (*env)->GetStaticMethodID(env, contract, "buildChildDocumentsUriUsingTree",
                                                "(Landroid/net/Uri;Ljava/lang/String;)Landroid/net/Uri;");
    document_method = (*env)->GetStaticMethodID(env, contract, "buildDocumentUriUsingTree",
                                                "(Landroid/net/Uri;Ljava/lang/String;)Landroid/net/Uri;");
    to_string_method = (*env)->GetMethodID(env, uri_class, "toString", "()Ljava/lang/String;");
    if (!parse || !tree_id_method || !children_method || !document_method || !to_string_method || SafClear(env)) goto cleanup;

    activity = (jobject)SDL_GetAndroidActivity();
    if (!activity) { (void)Error(error, error_size, "Android activity is unavailable."); goto cleanup; }
    activity_class = (*env)->GetObjectClass(env, activity);
    get_resolver = (*env)->GetMethodID(env, activity_class, "getContentResolver", "()Landroid/content/ContentResolver;");
    if (!activity_class || !get_resolver || SafClear(env)) goto cleanup;
    resolver = (*env)->CallObjectMethod(env, activity, get_resolver);
    if (!resolver || SafClear(env)) goto cleanup;
    resolver_class = (*env)->GetObjectClass(env, resolver);
    query = (*env)->GetMethodID(env, resolver_class, "query",
        "(Landroid/net/Uri;[Ljava/lang/String;Ljava/lang/String;[Ljava/lang/String;Ljava/lang/String;)Landroid/database/Cursor;");
    if (!resolver_class || !query || SafClear(env)) goto cleanup;

    /* Some OEM document providers do not return DocumentsContract columns for
       a null projection. Ask for them explicitly by their public names. */
    string_class = (*env)->FindClass(env, "java/lang/String");
    name_key = (*env)->NewStringUTF(env, "display_name");
    id_key = (*env)->NewStringUTF(env, "document_id");
    mime_key = (*env)->NewStringUTF(env, "mime_type");
    projection = (*env)->NewObjectArray(env, 3, string_class, NULL);
    if (!string_class || !name_key || !id_key || !mime_key || !projection || SafClear(env)) goto cleanup;
    (*env)->SetObjectArrayElement(env, projection, 0, name_key);
    (*env)->SetObjectArrayElement(env, projection, 1, id_key);
    (*env)->SetObjectArrayElement(env, projection, 2, mime_key);
    if (SafClear(env)) goto cleanup;

    jtree = (*env)->NewStringUTF(env, tree_text);
    if (!jtree || SafClear(env)) goto cleanup;
    uri = (*env)->CallStaticObjectMethod(env, uri_class, parse, jtree);
    if (!uri || SafClear(env)) goto cleanup;
    tree_id = (jstring)(*env)->CallStaticObjectMethod(env, contract, tree_id_method, uri);
    if (!tree_id || SafClear(env)) goto cleanup;
    children = (*env)->CallStaticObjectMethod(env, contract, children_method, uri, tree_id);
    if (!children || SafClear(env)) goto cleanup;
    cursor = (*env)->CallObjectMethod(env, resolver, query, children, projection, NULL, NULL, NULL);
    if (!cursor || SafClear(env)) {
        (void)Error(error, error_size, "Cannot enumerate the selected folder.");
        goto cleanup;
    }
    cursor_class = (*env)->GetObjectClass(env, cursor);
    column_index = (*env)->GetMethodID(env, cursor_class, "getColumnIndex", "(Ljava/lang/String;)I");
    move_next = (*env)->GetMethodID(env, cursor_class, "moveToNext", "()Z");
    get_string = (*env)->GetMethodID(env, cursor_class, "getString", "(I)Ljava/lang/String;");
    close_cursor = (*env)->GetMethodID(env, cursor_class, "close", "()V");
    if (!cursor_class || !column_index || !move_next || !get_string || !close_cursor || SafClear(env)) goto cleanup;
    name_col = (*env)->CallIntMethod(env, cursor, column_index, name_key);
    id_col = (*env)->CallIntMethod(env, cursor, column_index, id_key);
    mime_col = (*env)->CallIntMethod(env, cursor, column_index, mime_key);
    if (SafClear(env) || name_col < 0 || id_col < 0) {
        jmethodID get_names = (*env)->GetMethodID(env, cursor_class, "getColumnNames", "()[Ljava/lang/String;");
        if (get_names && !SafClear(env)) columns = (jobjectArray)(*env)->CallObjectMethod(env, cursor, get_names);
        if (columns && !SafClear(env)) {
            column_count = (*env)->GetArrayLength(env, columns);
            for (jsize i = 0; i < column_count; ++i) {
                jstring column = (jstring)(*env)->GetObjectArrayElement(env, columns, i);
                char text[128] = {0};
                if (column && SafString(env, column, text, sizeof(text)))
                    SDL_Log("Android data: SAF column %d: %s", (int)i, text);
                if (column) (*env)->DeleteLocalRef(env, column);
            }
        }
        (void)SafClear(env);
        (void)Error(error, error_size, "The folder listing has no usable document names.");
        goto cleanup;
    }

    while ((*env)->CallBooleanMethod(env, cursor, move_next)) {
        char name[ANDROID_DATA_NAME_MAX] = {0}, document_id[512] = {0};
        char canonical[ANDROID_DATA_NAME_MAX] = {0}, mime[128] = {0};
        if (SafClear(env)) goto cleanup;
        if (++rows > MAX_FOLDER_ENTRIES) {
            (void)Error(error, error_size, "The selected folder has too many entries.");
            goto cleanup;
        }
        jname = (jstring)(*env)->CallObjectMethod(env, cursor, get_string, name_col);
        jdoc_id = (jstring)(*env)->CallObjectMethod(env, cursor, get_string, id_col);
        if (SafClear(env)) goto cleanup;
        if (!jdoc_id) goto next_entry;
        if (!SafString(env, jdoc_id, document_id, sizeof(document_id))) goto cleanup;
        if (jname && !SafString(env, jname, name, sizeof(name))) goto cleanup;
        /* Some OEM providers omit display_name even when it is projected. The
           document_id returned by the provider is an authoritative child name
           source; it is not guessed from the tree URI. */
        if (!*name) AndroidData_CanonicalName(document_id, name);
        if (!*name) goto next_entry;
        if (mime_col >= 0) {
            jmime = (jstring)(*env)->CallObjectMethod(env, cursor, get_string, mime_col);
            if (SafClear(env)) goto cleanup;
            if (jmime && SafString(env, jmime, mime, sizeof(mime)) && strstr(mime, "directory")) goto next_entry;
        }
        int index = AndroidData_MatchRequiredName(name, canonical);
        SDL_Log("Android data: SAF row %u name=%s id=%s mime=%s match=%s",
                rows, name, document_id, *mime ? mime : "(none)",
                index >= 0 ? required_files[index] : "(none)");
        if (index < 0) goto next_entry; /* unrelated files are ignored */
        if (seen[index]) {
            (void)Error(error, error_size, "Duplicate WL6 filename in the folder.");
            goto cleanup;
        }
        child_uri = (*env)->CallStaticObjectMethod(env, contract, document_method, uri, jdoc_id);
        if (!child_uri || SafClear(env)) goto cleanup;
        jchild_text = (jstring)(*env)->CallObjectMethod(env, child_uri, to_string_method);
        if (!jchild_text || SafClear(env)) goto cleanup;
        if (!SafString(env, jchild_text, sources[index], MAX_URI) ||
            !CopyText(names[index], sizeof(names[index]), canonical)) goto cleanup;
        documents[index].source = sources[index];
        documents[index].display_name = names[index];
        seen[index] = true;

    next_entry:
        if (jchild_text) { (*env)->DeleteLocalRef(env, jchild_text); jchild_text = NULL; }
        if (child_uri) { (*env)->DeleteLocalRef(env, child_uri); child_uri = NULL; }
        if (jmime) { (*env)->DeleteLocalRef(env, jmime); jmime = NULL; }
        if (jdoc_id) { (*env)->DeleteLocalRef(env, jdoc_id); jdoc_id = NULL; }
        if (jname) { (*env)->DeleteLocalRef(env, jname); jname = NULL; }
        continue;
    }
    if (SafClear(env)) goto cleanup;
    for (size_t i = 0; i < REQUIRED_COUNT; ++i) {
        if (seen[i]) continue;
        char message[256];
        (void)SDL_snprintf(message, sizeof(message), "The selected folder is missing %s.", required_files[i]);
        (void)Error(error, error_size, message);
        goto cleanup;
    }
    *count = (unsigned)REQUIRED_COUNT;
    ok = true;

cleanup:
    if (!ok && !(error && *error)) (void)Error(error, error_size, "Cannot read the selected folder.");
    if (jchild_text) (*env)->DeleteLocalRef(env, jchild_text);
    if (child_uri) (*env)->DeleteLocalRef(env, child_uri);
    if (jmime) (*env)->DeleteLocalRef(env, jmime);
    if (jdoc_id) (*env)->DeleteLocalRef(env, jdoc_id);
    if (jname) (*env)->DeleteLocalRef(env, jname);
    if (mime_key) (*env)->DeleteLocalRef(env, mime_key);
    if (id_key) (*env)->DeleteLocalRef(env, id_key);
    if (name_key) (*env)->DeleteLocalRef(env, name_key);
    if (projection) (*env)->DeleteLocalRef(env, projection);
    if (columns) (*env)->DeleteLocalRef(env, columns);
    if (string_class) (*env)->DeleteLocalRef(env, string_class);
    if (cursor) {
        if (close_cursor) (*env)->CallVoidMethod(env, cursor, close_cursor);
        (*env)->DeleteLocalRef(env, cursor);
    }
    if (children) (*env)->DeleteLocalRef(env, children);
    if (tree_id) (*env)->DeleteLocalRef(env, tree_id);
    if (jtree) (*env)->DeleteLocalRef(env, jtree);
    if (uri) (*env)->DeleteLocalRef(env, uri);
    if (resolver) (*env)->DeleteLocalRef(env, resolver);
    if (activity_class) (*env)->DeleteLocalRef(env, activity_class);
    if (resolver_class) (*env)->DeleteLocalRef(env, resolver_class);
    if (cursor_class) (*env)->DeleteLocalRef(env, cursor_class);
    if (contract) (*env)->DeleteLocalRef(env, contract);
    if (uri_class) (*env)->DeleteLocalRef(env, uri_class);
    (void)SafClear(env);
    return ok;
}
#endif /* __ANDROID__ */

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

int AndroidData_MatchRequiredName(const char *name, char canonical[ANDROID_DATA_NAME_MAX])
{
    if (!canonical) return -1;
    AndroidData_CanonicalName(name, canonical);
    return KnownIndex(canonical);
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
    SDL_Log("Android data: import begins with %u documents into %s.", count, destination);
    if (!AndroidData_Recover(destination, error, error_size)) {
        SDL_Log("Android data: recovery FAILED: %s", *error ? error : "unknown error");
        return false;
    }
    SDL_Log("Android data: recovery complete; preparing staging directory.");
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
            SDL_Log("Android data: copy of %s FAILED: %s", name,
                    *error ? error : "unknown error");
            (void)RemoveTree(stage);
            return false;
        }
        SDL_Log("Android data: staged %s (%zu bytes imported so far).", name, total);
        seen[index] = true;
    }
    for (size_t i = 0; i < REQUIRED_COUNT; ++i) {
        if (seen[i]) continue;
        (void)RemoveTree(stage);
        return Error(error, error_size, "The selection is incomplete. Select a folder containing all eight WL6 files.");
    }
    WriteSources(stage, documents, count);
    SDL_Log("Android data: all eight WL6 files staged; validating archive structure.");
    if (!CA_ValidateDirectory(stage)) {
        char message[512];
        (void)SDL_snprintf(message, sizeof(message), "Incompatible WL6 data: %s", CA_Error());
        SDL_Log("Android data: validation FAILED: %s", message);
        (void)RemoveTree(stage);
        return Error(error, error_size, message);
    }
    SDL_Log("Android data: validation passed; committing staged dataset.");
    if (!CommitDataset(stage, destination, backup)) {
        SDL_Log("Android data: commit FAILED; existing valid data was kept.");
        (void)RemoveTree(stage);
        return Error(error, error_size, "Cannot commit game data; previous data was kept.");
    }
    SDL_Log("Android data: commit completed into %s.", destination);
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

static char selected[MAX_SELECTED][MAX_URI];
static unsigned selected_count;
static char folder_sources[REQUIRED_COUNT][MAX_URI];
static char folder_names[REQUIRED_COUNT][ANDROID_DATA_NAME_MAX];
static android_data_document_t folder_documents[REQUIRED_COUNT];
static unsigned folder_document_count;
static SDL_AtomicInt dialog_done;
static int dialog_result; /* 1 ok, -1 error, -2 cancelled */
static char dialog_error[256];

static void StorePickerResult(int result, const char *uri, const char *message)
{
    selected_count = 0;
    dialog_result = result;
    dialog_error[0] = 0;
    if (uri && *uri) {
        (void)SDL_strlcpy(selected[0], uri, sizeof(selected[0]));
        selected_count = 1;
    }
    if (message) (void)SDL_strlcpy(dialog_error, message, sizeof(dialog_error));
    /* Publish the result last: PollImport only reads it after seeing this. */
    SDL_SetAtomicInt(&dialog_done, 1);
}

/* Java calls this with the ACTION_OPEN_DOCUMENT_TREE result. It owns its
   request code, so SDL's file-dialog state and its null-data path are never
   involved. */
JNIEXPORT void JNICALL
Java_com_gibbyte_wolf3drevive_Wolf3DActivity_nativeOnGameDataTree(JNIEnv *env, jclass clazz,
                                                                  jint request_code, jint result_code,
                                                                  jstring tree_uri, jstring error_text)
{
    (void)clazz;
    char uri[MAX_URI] = {0};
    char message[256] = {0};
    if (request_code != (jint)SAF_REQUEST_GAME_DATA_TREE) {
        SDL_Log("Android data: ignored SAF result for foreign request %d.", (int)request_code);
        return;
    }
    if (tree_uri) (void)SafString(env, tree_uri, uri, sizeof(uri));
    if (error_text) (void)SafString(env, error_text, message, sizeof(message));
    (void)SafClear(env);
    SDL_Log("Android data: SAF tree result request=%d result=%d uri=%s error=%s",
            (int)request_code, (int)result_code, *uri ? uri : "(none)",
            *message ? message : "(none)");
    if (result_code == (jint)ANDROID_RESULT_OK && *uri) {
        StorePickerResult(1, uri, NULL);
    } else if (*message) {
        StorePickerResult(-1, NULL, message);
    } else {
        StorePickerResult(-2, NULL,
            "Game-data folder selection was cancelled. Choose a different folder to try again.");
    }
}

static bool StartTreePicker(char *error, size_t error_size)
{
    JNIEnv *env = (JNIEnv *)SDL_GetAndroidJNIEnv();
    jobject activity = (jobject)SDL_GetAndroidActivity();
    jclass activity_class = NULL;
    jmethodID request_method = NULL;
    bool ok = false;

    if (!env || !activity) return Error(error, error_size, "Android activity is unavailable.");
    activity_class = (*env)->GetObjectClass(env, activity);
    request_method = (*env)->GetMethodID(env, activity_class, "showGameDataFolderPicker", "()V");
    if (!request_method || SafClear(env)) {
        if (activity_class) (*env)->DeleteLocalRef(env, activity_class);
        return Error(error, error_size, "Android activity has no SAF folder-picker entry point.");
    }
    (*env)->CallVoidMethod(env, activity, request_method);
    ok = !SafClear(env);
    (*env)->DeleteLocalRef(env, activity_class);
    if (!ok) return Error(error, error_size, "Android could not start the folder picker.");
    SDL_Log("Android data: requested ACTION_OPEN_DOCUMENT_TREE (request %d).",
            SAF_REQUEST_GAME_DATA_TREE);
    return true;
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
    if (AndroidData_ValidateDirectory(private_dir) && CA_ValidateDirectory(private_dir)) {
        SDL_Log("Android data: existing private WL6 installation is valid; loading it without a picker.");
        return CopyText(out, out_size, private_dir);
    }
    SDL_Log("Android data: private WL6 installation is absent or incomplete.");
    return Error(error, error_size,
        "Wolf3D Revive needs valid WL6 files from your own copy. Choose the folder containing all eight files to repair the installation.");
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
    }
    if (!EnsurePrivateDirectory(error, error_size)) return false;
    SDL_Log("Android data: no complete WL6 installation; starting native SAF picker.");
    return StartTreePicker(error, error_size);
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
        if (error && error_size && !*error) (void)SDL_strlcpy(error,
            "Game-data selection was cancelled. Choose a different folder to try again.", error_size);
        SDL_Log("Android data: SAF picker was cancelled; awaiting retry.");
        return -2;
    }
    if (dialog_result == -1) {
        if (error && error_size && !*error)
            (void)SDL_snprintf(error, error_size, "Folder picker failed: %s",
                               *dialog_error ? dialog_error : "unknown error");
        SDL_Log("Android data: SAF picker error: %s",
                *dialog_error ? dialog_error : (*error ? error : "unknown error"));
        return -1;
    }
    if (dialog_result != 1 || selected_count != 1 || !selected[0][0])
        return Error(error, error_size, "Android returned no usable folder selection.");

    JNIEnv *env = (JNIEnv *)SDL_GetAndroidJNIEnv();
    SDL_Log("Android data: SAF result accepted; checking document tree URI.");
    int tree = SafIsTreeUri(env, selected[0], error, error_size);
    if (tree < 0) return -1;
    if (tree == 0)
        return Error(error, error_size,
            "The selected item is not a document tree. Choose a folder, not a file.");

    if (!SafCollectTree(env, selected[0], folder_documents, folder_sources,
                        folder_names, &folder_document_count, error, error_size)) {
        SDL_Log("Android data: SAF enumeration FAILED: %s",
                *error ? error : "unknown error");
        return -1;
    }
    SDL_Log("Android data: SAF enumeration found all eight required WL6 documents.");
    if (!EnsurePrivateDirectory(error, error_size)) return -1;
    if (!AndroidData_ImportDocuments(folder_documents, folder_document_count,
                                     private_dir, error, error_size)) {
        SDL_Log("Android data: import FAILED: %s", *error ? error : "unknown error");
        return -1;
    }
    if (!AndroidData_Resolve(NULL, out, out_size, error, error_size)) {
        SDL_Log("Android data: post-import resolution FAILED: %s",
                *error ? error : "unknown error");
        return -1;
    }
    SDL_Log("Android data: import complete; engine will start from %s", out);
    return 1;
#else
    (void)out; (void)out_size; (void)error; (void)error_size;
    return -1;
#endif
}
