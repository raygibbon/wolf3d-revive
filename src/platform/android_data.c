/* SPDX-License-Identifier: GPL-2.0-only */
/* Android-only game-data acquisition. The engine keeps its directory-based
   loader: user-owned WL6 files are copied into app-private storage through
   SDL streams, then validated by the unchanged CA_Startup path. */
#include "android_data.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <SDL3/SDL.h>

static const char *const required_files[] = {
    "AUDIOHED.WL6", "AUDIOT.WL6", "GAMEMAPS.WL6", "MAPHEAD.WL6",
    "VGADICT.WL6", "VGAGRAPH.WL6", "VGAHEAD.WL6", "VSWAP.WL6"
};
#define REQUIRED_COUNT (sizeof(required_files) / sizeof(required_files[0]))
static char private_dir[4096];

static bool CopyText(char *dst, size_t size, const char *src)
{
    if (!dst || !size || !src) return false;
    int written = snprintf(dst, size, "%s", src);
    return written >= 0 && (size_t)written < size;
}

/* Shared validation for the app-private import and headless storage tests. */
bool AndroidData_ValidateDirectory(const char *directory)
{
    if (!directory || !*directory) return false;
    for (size_t i = 0; i < REQUIRED_COUNT; ++i) {
        char path[4096];
        int written = SDL_snprintf(path, sizeof(path), "%s%s", directory, required_files[i]);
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

/* Content URIs encode the document id: content://authority/document/abc%3AAUDIOHED.WL6.
   Only the final name matters; copies are written under canonical DOS names. */
void AndroidData_CanonicalName(const char *uri, char name[64])
{
    const char *tail = strrchr(uri, '/');
    tail = tail ? tail + 1 : uri;
    const char *colon = strrchr(tail, ':');
    const char *encoded = strstr(tail, "%3A");
    if (!encoded || (colon && colon > encoded)) encoded = NULL;
    const char *start = encoded ? encoded + 3 : (colon ? colon + 1 : tail);
    size_t n = 0;
    for (const char *p = start; *p && n + 1 < 64; ++p) {
        unsigned char c = (unsigned char)*p;
        if (c == '?' || c == '#') break;
        if (c == '%' && p[1] && p[2]) {
            char digits[3] = {p[1], p[2], 0};
            char *end = NULL;
            long value = strtol(digits, &end, 16);
            if (end && *end == 0 && value >= 32 && value < 127) { name[n++] = (char)value; p += 2; continue; }
        }
        name[n++] = (char)c;
    }
    name[n] = 0;
    for (size_t i = 0; i < n; ++i)
        if (name[i] >= 'a' && name[i] <= 'z') name[i] = (char)(name[i] - 'a' + 'A');
}

#ifdef __ANDROID__
#include <SDL3/SDL_atomic.h>
#include <SDL3/SDL_dialog.h>
#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_iostream.h>

enum { MAX_SELECTED = 32, MAX_URI = 1024 };
static char selected[MAX_SELECTED][MAX_URI];
static unsigned selected_count;
static SDL_AtomicInt dialog_done;
static int dialog_result; /* 1 ok, -1 dialog error, -2 cancelled */
static char dialog_error[256];

static bool Error(char *error, size_t size, const char *message)
{
    if (error && size) (void)SDL_strlcpy(error, message, size);
    SDL_Log("Wolf3D data: %s", message);
    return false;
}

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
        /* An existing directory is a valid outcome; SDL sets an error either way. */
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

static bool KnownName(const char *name)
{
    for (size_t i = 0; i < REQUIRED_COUNT; ++i)
        if (!strcmp(name, required_files[i])) return true;
    return false;
}

static bool CopyOne(const char *uri, const char *name, char *error, size_t error_size)
{
    char dest[4096], temporary[4096], message[512];
    int written = SDL_snprintf(temporary, sizeof(temporary), "%s%s.tmp", private_dir, name);
    if (written <= 0 || (size_t)written >= sizeof(temporary)) return Error(error, error_size, "Game-data path is too long.");
    written = SDL_snprintf(dest, sizeof(dest), "%s%s", private_dir, name);
    if (written <= 0 || (size_t)written >= sizeof(dest)) return Error(error, error_size, "Game-data path is too long.");

    SDL_IOStream *source = SDL_IOFromFile(uri, "rb");
    if (!source) {
        (void)SDL_snprintf(message, sizeof(message), "Cannot read selected %s: %s", name, SDL_GetError());
        return Error(error, error_size, message);
    }
    FILE *target = fopen(temporary, "wb");
    if (!target) {
        SDL_CloseIO(source);
        (void)SDL_snprintf(message, sizeof(message), "Cannot write %s: %s", name, SDL_GetError());
        return Error(error, error_size, message);
    }
    unsigned char buffer[65536];
    bool ok = true;
    for (;;) {
        size_t read = SDL_ReadIO(source, buffer, sizeof(buffer));
        if (read) {
            if (fwrite(buffer, 1, read, target) != read) { ok = false; break; }
        }
        if (read < sizeof(buffer)) {
            if (SDL_GetIOStatus(source) == SDL_IO_STATUS_ERROR) ok = false;
            break;
        }
    }
    if (fclose(target) != 0) ok = false;
    SDL_CloseIO(source);
    if (!ok || !SDL_RenamePath(temporary, dest)) {
        (void)SDL_RemovePath(temporary);
        (void)SDL_snprintf(message, sizeof(message), "Cannot store %s; previous data was kept.", name);
        return Error(error, error_size, message);
    }
    return true;
}

static bool RecordSources(void)
{
    char path[4096];
    int written = SDL_snprintf(path, sizeof(path), "%ssources.txt", private_dir);
    if (written <= 0 || (size_t)written >= sizeof(path)) return false;
    FILE *file = fopen(path, "wb");
    if (!file) return false;
    for (unsigned i = 0; i < selected_count; ++i) {
        if (fputs(selected[i], file) < 0 || fputc('\n', file) == EOF) { (void)fclose(file); return false; }
    }
    return fclose(file) == 0;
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
    if (AndroidData_ValidateDirectory(private_dir)) return CopyText(out, out_size, private_dir);
    return Error(error, error_size,
                 "Wolf3D Revive needs your own WL6 game files. Choose all eight WL6 files when prompted.");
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
    bool saw_known = false;
    for (unsigned i = 0; i < selected_count; ++i) {
        char name[64];
        AndroidData_CanonicalName(selected[i], name);
        if (!KnownName(name)) continue;
        saw_known = true;
        if (!CopyOne(selected[i], name, error, error_size)) return -1;
    }
    if (!saw_known) {
        if (error && error_size)
            (void)SDL_strlcpy(error, "No WL6 game files were selected. Nothing was imported.", error_size);
        return -1;
    }
    if (!AndroidData_ValidateDirectory(private_dir)) {
        if (error && error_size)
            (void)SDL_strlcpy(error, "The selection was incomplete. Select all eight WL6 files from one folder.", error_size);
        return -1;
    }
    (void)RecordSources();
    if (!AndroidData_Resolve(NULL, out, out_size, error, error_size)) return -1;
    return 1;
#else
    (void)out; (void)out_size; (void)error; (void)error_size;
    return -1;
#endif
}
