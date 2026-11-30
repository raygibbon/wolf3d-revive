/* SPDX-License-Identifier: GPL-2.0-only */
/* Android game-data acquisition. Desktop keeps its existing --data contract. */
#ifndef W3R_ANDROID_DATA_H
#define W3R_ANDROID_DATA_H
#include <stdbool.h>
#include <stddef.h>

#define ANDROID_DATA_MAX_DOCUMENTS 32
#define ANDROID_DATA_NAME_MAX 64
/* One asset matches the engine loader bound; the total bounds app storage. */
#define ANDROID_DATA_MAX_FILE_BYTES ((size_t)32 * 1024 * 1024)
#define ANDROID_DATA_MAX_TOTAL_BYTES ((size_t)96 * 1024 * 1024)

/* A selected document. `source` is an SDL-readable path or Android content
   URI; `display_name` is optional and lets tests/models supply the SAF name
   directly instead of relying on URI-name decoding. */
typedef struct {
    const char *source;
    const char *display_name;
} android_data_document_t;

/* Resolve the directory passed to CA_Startup. On Android an absent request is
   satisfied from the app-private WL6 import directory when it is complete. */
bool AndroidData_Resolve(const char *requested, char *out, size_t out_size,
                         char *error, size_t error_size);
/* Android only: start SAF multi-file selection. Returns false on desktop. */
bool AndroidData_BeginImport(char *error, size_t error_size);
/* Android only: consume the asynchronous dialog result.
   1 imported, 0 still pending, -1 failed, -2 cancelled by the user. */
int AndroidData_PollImport(char *out, size_t out_size, char *error, size_t error_size);
/* True while a SAF dialog is awaiting a result. */
bool AndroidData_ImportPending(void);
/* App-private imported data directory, or an empty string when unavailable. */
const char *AndroidData_PrivateDirectory(void);
/* Fast presence/non-empty check used before starting gameplay. */
bool AndroidData_ValidateDirectory(const char *directory);
/* Decode a document name to an uppercase WL6 resource name. */
void AndroidData_CanonicalName(const char *uri, char name[ANDROID_DATA_NAME_MAX]);
/* Match a discovered name against the eight required archives without regard
   to case; writes the canonical uppercase form and returns its index or -1. */
int AndroidData_MatchRequiredName(const char *name, char canonical[ANDROID_DATA_NAME_MAX]);
/* Best-effort SAF display name: explicit name, Android DocumentsContract,
   then URI tail. False only when no usable name can be found. */
bool AndroidData_ResolveDocumentName(const char *uri, const char *display_name,
                                     char name[ANDROID_DATA_NAME_MAX]);
/* Stage, validate and atomically commit a whole WL6 dataset. The previous
   dataset is preserved on every failure. `destination` is the final wl6/
   directory; staging and backup directories are created beside it. */
bool AndroidData_ImportDocuments(const android_data_document_t *documents,
                                 unsigned count, const char *destination,
                                 char *error, size_t error_size);
/* Clean stale staging data and restore a backup interrupted during commit. */
bool AndroidData_Recover(const char *destination, char *error, size_t error_size);
#endif
