#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include <SDL.h>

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

    {
        char *pref = SDL_GetPrefPath("sa3mac", "SonicAdvance3");
        if (pref != NULL) {
            snprintf(outBuf, outSize, "%s", pref);
            SDL_free(pref);
            return;
        }
    }

    home = getenv("HOME");
    if (home != NULL && home[0] != '\0') {
        snprintf(outBuf, outSize, "%s/Library/Application Support/sa3mac/SonicAdvance3/", home);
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

bool32 Platform_IsRealDir(const char *path)
{
    struct stat st;
    if (path == NULL) {
        return FALSE;
    }
    /* Do not follow symlinks: a link to a directory is reported as "not a directory". */
    if (lstat(path, &st) != 0) {
        return FALSE;
    }
    return S_ISDIR(st.st_mode) ? TRUE : FALSE;
}

bool32 Platform_RemoveEmptyDir(const char *path) { return (path != NULL && rmdir(path) == 0) ? TRUE : FALSE; }

bool32 Platform_OpenFolder(const char *dirPath)
{
    if (dirPath == NULL || dirPath[0] == '\0') {
        return FALSE;
    }
    {
        /* SDL hands the file:// URL to the OS file manager (Finder / Explorer / xdg-open). */
        char absPath[1024];
        char url[3200];
        size_t o = 0;
        const char *src = dirPath;
        if (dirPath[0] != '/' && realpath(dirPath, absPath) != NULL) {
            src = absPath;
        }
        o = (size_t)snprintf(url, sizeof(url), "file://");
        for (const unsigned char *p = (const unsigned char *)src; *p != '\0' && o + 4 < sizeof(url); p++) {
            if ((*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') || (*p >= '0' && *p <= '9') || *p == '/' || *p == '-' || *p == '_'
                || *p == '.' || *p == '~') {
                url[o++] = (char)*p;
            } else {
                o += (size_t)snprintf(url + o, sizeof(url) - o, "%%%02X", (unsigned)*p);
            }
        }
        url[o] = '\0';
        return (SDL_OpenURL(url) == 0) ? TRUE : FALSE;
    }
}
