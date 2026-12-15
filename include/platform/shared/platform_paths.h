#ifndef GUARD_PLATFORM_SHARED_PATHS_H
#define GUARD_PLATFORM_SHARED_PATHS_H

#include <stddef.h>

#include "gba/types.h"

void Platform_SetPortableMode(bool32 portable);
bool32 Platform_IsPortableMode(void);
void Platform_GetPrefDir(char *outBuf, size_t outSize, bool32 portable);
void Platform_BuildPrefFilePath(char *outBuf, size_t outSize, const char *filename);
void Platform_GetVanillaDir(char *outBuf, size_t outSize);
bool32 Platform_EnsureDir(const char *dirPath);
/* TRUE only for a real directory (symlinks are never followed where the OS can tell). */
bool32 Platform_IsRealDir(const char *path);
bool32 Platform_RemoveEmptyDir(const char *path);
bool32 Platform_FileExists(const char *path);
bool32 Platform_CopyFile(const char *srcPath, const char *dstPath);
bool32 Platform_RemoveFile(const char *path);
bool32 Platform_GetExeDir(char *outBuf, size_t outSize);
bool32 Platform_ListDir(const char *dirPath, void (*cb)(const char *name, bool32 isDir, void *user), void *user);
bool32 Platform_FileIsNewer(const char *srcPath, const char *dstPath);
/* Opens a folder in the OS file manager. */
bool32 Platform_OpenFolder(const char *dirPath);

/* Opens a native file picker for a GBA ROM (.gba) and writes the chosen POSIX path
 * into outBuf. Returns TRUE if a file was selected, FALSE if cancelled or failed. */
bool32 Platform_PickRomFile(char *outBuf, size_t outSize);

/* Runs fn(index, user) for every index in [0, count) across a worker pool
 * sized to available CPU cores. Blocks until all items finish. */
void Platform_RunParallel(u32 count, void (*fn)(u32 index, void *user), void *user);

#endif // GUARD_PLATFORM_SHARED_PATHS_H
