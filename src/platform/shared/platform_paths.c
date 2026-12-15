#include <dirent.h>
#include <errno.h>
#include <pthread.h>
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

void Platform_GetVanillaDir(char *outBuf, size_t outSize)
{
    char prefDir[1024];
    size_t len;

    if (outBuf == NULL || outSize == 0) {
        return;
    }

    if (sPortableMode) {
        snprintf(outBuf, outSize, "./vanilla");
        return;
    }

    Platform_GetPrefDir(prefDir, sizeof(prefDir), FALSE);
    len = strlen(prefDir);
    while (len > 1 && prefDir[len - 1] == '/') {
        prefDir[--len] = '\0';
    }
    if (len == 1 && prefDir[0] == '/') {
        snprintf(outBuf, outSize, "/vanilla");
    } else {
        snprintf(outBuf, outSize, "%s/vanilla", prefDir);
    }
}

bool32 Platform_FileExists(const char *path)
{
    struct stat st;
    if (path == NULL || path[0] == '\0') {
        return FALSE;
    }
    return (stat(path, &st) == 0 && S_ISREG(st.st_mode)) ? TRUE : FALSE;
}

bool32 Platform_CopyFile(const char *srcPath, const char *dstPath)
{
    FILE *src;
    FILE *dst;
    u8 buf[8192];
    size_t n;
    bool32 ok = TRUE;

    if (srcPath == NULL || dstPath == NULL) {
        return FALSE;
    }
    src = fopen(srcPath, "rb");
    if (src == NULL) {
        return FALSE;
    }
    dst = fopen(dstPath, "wb");
    if (dst == NULL) {
        fclose(src);
        return FALSE;
    }
    while ((n = fread(buf, 1, sizeof(buf), src)) > 0) {
        if (fwrite(buf, 1, n, dst) != n) {
            ok = FALSE;
            break;
        }
    }
    if (ferror(src)) {
        ok = FALSE;
    }
    if (fclose(dst) != 0) {
        ok = FALSE;
    }
    fclose(src);
    return ok;
}

bool32 Platform_RemoveFile(const char *path) { return (path != NULL && unlink(path) == 0) ? TRUE : FALSE; }

bool32 Platform_GetExeDir(char *outBuf, size_t outSize)
{
    char *base;
    size_t len;

    if (outBuf == NULL || outSize == 0) {
        return FALSE;
    }
    outBuf[0] = '\0';
    base = SDL_GetBasePath();
    if (base == NULL || base[0] == '\0') {
        if (base != NULL) {
            SDL_free(base);
        }
        return FALSE;
    }
    snprintf(outBuf, outSize, "%s", base);
    SDL_free(base);
    len = strlen(outBuf);
    while (len > 1 && outBuf[len - 1] == '/') {
        outBuf[--len] = '\0';
    }
    return TRUE;
}

bool32 Platform_ListDir(const char *dirPath, void (*cb)(const char *name, bool32 isDir, void *user), void *user)
{
    DIR *dir;
    struct dirent *ent;

    if (dirPath == NULL || cb == NULL) {
        return FALSE;
    }
    dir = opendir(dirPath);
    if (dir == NULL) {
        return FALSE;
    }
    while ((ent = readdir(dir)) != NULL) {
        char full[1536];
        struct stat st;
        bool32 isDir = FALSE;
        if (strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0) {
            continue;
        }
        snprintf(full, sizeof(full), "%s/%s", dirPath, ent->d_name);
        if (stat(full, &st) == 0) {
            isDir = S_ISDIR(st.st_mode) ? TRUE : FALSE;
        }
        cb(ent->d_name, isDir, user);
    }
    closedir(dir);
    return TRUE;
}

bool32 Platform_FileIsNewer(const char *srcPath, const char *dstPath)
{
    struct stat srcSt;
    struct stat dstSt;

    if (srcPath == NULL || dstPath == NULL || stat(srcPath, &srcSt) != 0) {
        return FALSE;
    }
    if (stat(dstPath, &dstSt) != 0) {
        return TRUE;
    }
    if (srcSt.st_mtimespec.tv_sec != dstSt.st_mtimespec.tv_sec) {
        return (srcSt.st_mtimespec.tv_sec > dstSt.st_mtimespec.tv_sec) ? TRUE : FALSE;
    }
    return (srcSt.st_mtimespec.tv_nsec > dstSt.st_mtimespec.tv_nsec) ? TRUE : FALSE;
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

bool32 Platform_PickRomFile(char *outBuf, size_t outSize)
{
    FILE *fp;
    size_t len;
    int status;

    if (outBuf == NULL || outSize < 2) {
        return FALSE;
    }
    outBuf[0] = '\0';

    fp = popen("/usr/bin/osascript -e 'POSIX path of (choose file with prompt "
               "\"Select Sonic Advance 3 ROM (baserom_sa3.gba)\" of type {\"gba\", \"GBA\"})' 2>/dev/null",
               "r");
    if (fp == NULL) {
        return FALSE;
    }
    if (fgets(outBuf, (int)outSize, fp) == NULL) {
        pclose(fp);
        outBuf[0] = '\0';
        return FALSE;
    }
    status = pclose(fp);
    if (status != 0) {
        outBuf[0] = '\0';
        return FALSE;
    }
    len = strlen(outBuf);
    while (len > 0 && (outBuf[len - 1] == '\n' || outBuf[len - 1] == '\r')) {
        outBuf[--len] = '\0';
    }
    return (len > 0) ? TRUE : FALSE;
}

typedef struct {
    u32 count;
    u32 nextIndex;
    pthread_mutex_t lock;
    void (*fn)(u32 index, void *user);
    void *user;
} ParallelPool;

static void *ParallelWorkerMain(void *arg)
{
    ParallelPool *pool = (ParallelPool *)arg;

    for (;;) {
        u32 idx;
        pthread_mutex_lock(&pool->lock);
        idx = pool->nextIndex;
        if (idx < pool->count) {
            pool->nextIndex = idx + 1U;
        }
        pthread_mutex_unlock(&pool->lock);
        if (idx >= pool->count) {
            break;
        }
        pool->fn(idx, pool->user);
    }
    return NULL;
}

void Platform_RunParallel(u32 count, void (*fn)(u32 index, void *user), void *user)
{
    long ncpu;
    u32 workers;
    u32 spawned = 0;
    pthread_t *threads = NULL;
    ParallelPool pool;

    if (count == 0 || fn == NULL) {
        return;
    }

    ncpu = sysconf(_SC_NPROCESSORS_ONLN);
    workers = (ncpu > 1) ? (u32)ncpu : 1U;
    if (workers > count) {
        workers = count;
    }

    if (workers <= 1U) {
        for (u32 i = 0; i < count; i++) {
            fn(i, user);
        }
        return;
    }

    pool.count = count;
    pool.nextIndex = 0;
    pool.fn = fn;
    pool.user = user;
    if (pthread_mutex_init(&pool.lock, NULL) != 0) {
        for (u32 i = 0; i < count; i++) {
            fn(i, user);
        }
        return;
    }

    threads = (pthread_t *)malloc((size_t)(workers - 1U) * sizeof(pthread_t));
    if (threads != NULL) {
        pthread_attr_t attr;
        bool32 hasAttr = (pthread_attr_init(&attr) == 0);
        if (hasAttr) {
            pthread_attr_set_qos_class_np(&attr, QOS_CLASS_USER_INITIATED, 0);
        }
        for (u32 i = 0; i < workers - 1U; i++) {
            if (pthread_create(&threads[spawned], hasAttr ? &attr : NULL, ParallelWorkerMain, &pool) == 0) {
                spawned++;
            }
        }
        if (hasAttr) {
            pthread_attr_destroy(&attr);
        }
    }

    ParallelWorkerMain(&pool);

    for (u32 i = 0; i < spawned; i++) {
        pthread_join(threads[i], NULL);
    }
    free(threads);
    pthread_mutex_destroy(&pool.lock);
}
