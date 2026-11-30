/* SPDX-License-Identifier: GPL-2.0-only */
/* Android game-data acquisition. Desktop keeps its existing --data contract. */
#ifndef W3R_ANDROID_DATA_H
#define W3R_ANDROID_DATA_H
#include <stdbool.h>
#include <stddef.h>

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
/* Shared validation: all eight non-empty WL6 archives present in one directory. */
bool AndroidData_ValidateDirectory(const char *directory);
/* Decode the final document name from an SAF content URI into uppercase DOS. */
void AndroidData_CanonicalName(const char *uri,char name[64]);
#endif
