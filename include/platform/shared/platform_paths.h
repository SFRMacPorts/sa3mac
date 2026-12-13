#ifndef GUARD_PLATFORM_SHARED_PATHS_H
#define GUARD_PLATFORM_SHARED_PATHS_H

#include <stddef.h>

#include "gba/types.h"

void Platform_SetPortableMode(bool32 portable);
bool32 Platform_IsPortableMode(void);
void Platform_GetPrefDir(char *outBuf, size_t outSize, bool32 portable);
void Platform_BuildPrefFilePath(char *outBuf, size_t outSize, const char *filename);
bool32 Platform_EnsureDir(const char *dirPath);
/* TRUE only for a real directory (symlinks are never followed where the OS can tell). */
bool32 Platform_IsRealDir(const char *path);
bool32 Platform_RemoveEmptyDir(const char *path);
/* Opens a folder in the OS file manager. */
bool32 Platform_OpenFolder(const char *dirPath);

#endif // GUARD_PLATFORM_SHARED_PATHS_H
