#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#if PLATFORM_SDL
#include <SDL.h>
#endif

#include "global.h"
#include "platform/shared/platform_paths.h"

static bool32 sPortableMode = FALSE;

void Platform_SetPortableMode(bool32 portable) { sPortableMode = portable ? TRUE : FALSE; }

bool32 Platform_IsPortableMode(void) { return sPortableMode; }

bool32 Platform_EnsureDir(const char *dirPath)
{
    char tmp[1024];
    size_t len;
    char *p;

    if (dirPath == NULL || dirPath[0] == '\0') {
        return FALSE;
    }

    snprintf(tmp, sizeof(tmp), "%s", dirPath);
    len = strlen(tmp);
    while (len > 1 && tmp[len - 1] == '/') {
        tmp[--len] = '\0';
    }

    for (p = tmp + 1; *p != '\0'; p++) {
        if (*p == '/') {
            *p = '\0';
            if (mkdir(tmp, 0755) != 0 && errno != EEXIST) {
                return FALSE;
            }
            *p = '/';
        }
    }

    if (mkdir(tmp, 0755) != 0 && errno != EEXIST) {
        return FALSE;
    }

    return TRUE;
}

void Platform_GetPrefDir(char *outBuf, size_t outSize, bool32 portable)
{
    const char *home;

    if (outBuf == NULL || outSize == 0) {
        return;
    }

    if (portable) {
        snprintf(outBuf, outSize, "./");
        return;
    }

#if PLATFORM_SDL
    {
        char *pref = SDL_GetPrefPath("sa3mac", "SonicAdvance3");
        if (pref != NULL) {
            snprintf(outBuf, outSize, "%s", pref);
            SDL_free(pref);
            return;
        }
    }
#endif

    home = getenv("HOME");
    if (home != NULL && home[0] != '\0') {
#ifdef __APPLE__
        snprintf(outBuf, outSize, "%s/Library/Application Support/sa3mac/SonicAdvance3/", home);
#else
        snprintf(outBuf, outSize, "%s/.local/share/sa3mac/SonicAdvance3/", home);
#endif
        Platform_EnsureDir(outBuf);
        return;
    }

    snprintf(outBuf, outSize, "./");
}

void Platform_BuildPrefFilePath(char *outBuf, size_t outSize, const char *filename)
{
    char dir[1024];
    size_t len;

    if (outBuf == NULL || outSize == 0) {
        return;
    }

    Platform_GetPrefDir(dir, sizeof(dir), sPortableMode);
    len = strlen(dir);
    if (len > 0 && dir[len - 1] == '/') {
        snprintf(outBuf, outSize, "%s%s", dir, filename);
    } else {
        snprintf(outBuf, outSize, "%s/%s", dir, filename);
    }
}
