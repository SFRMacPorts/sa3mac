#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

#include "global.h"
#include "core.h"
#include "platform/shared/json_lite.h"
#include "platform/shared/mod_audio.h"
#include "platform/shared/mod_characters.h"
#include "platform/shared/mod_content.h"
#include "platform/shared/mod_events.h"
#include "platform/shared/mod_lua.h"
#include "platform/shared/mod_lua_audio.h"
#include "platform/shared/mod_player_states.h"
#include "platform/shared/mod_validate.h"
#include "platform/shared/grow_list.h"
#include "platform/shared/platform_paths.h"

/*
 * Headless mod validator (--validate-mod <path>).
 *
 * Strictly OS-agnostic C99: uses platform_paths.h + zlib + json_lite.h.
 * Never opens SDL/audio, never touches sa3.sav or the user's live mods/ directory.
 */

static bool32 EndsWithIgnoreCase(const char *str, const char *suffix)
{
    if (str == NULL || suffix == NULL) {
        return FALSE;
    }
    size_t slen = strlen(str);
    size_t suflen = strlen(suffix);
    if (slen < suflen) {
        return FALSE;
    }
    const char *p = str + (slen - suflen);
    for (size_t i = 0; i < suflen; i++) {
        if (tolower((unsigned char)p[i]) != tolower((unsigned char)suffix[i])) {
            return FALSE;
        }
    }
    return TRUE;
}

static const char *PathBasename(const char *path)
{
    if (path == NULL) {
        return "";
    }
    const char *lastSlash = strrchr(path, '/');
    const char *lastBack = strrchr(path, '\\');
    const char *sep = (lastSlash > lastBack) ? lastSlash : lastBack;
    return (sep != NULL) ? (sep + 1) : path;
}

static u8 *ReadWholeFile(const char *path, size_t *outSize)
{
    FILE *fp = fopen(path, "rb");
    if (fp == NULL) {
        return NULL;
    }
    if (fseek(fp, 0, SEEK_END) != 0) {
        fclose(fp);
        return NULL;
    }
    long sz = ftell(fp);
    if (sz < 0) {
        fclose(fp);
        return NULL;
    }
    rewind(fp);
    u8 *buf = (u8 *)malloc((size_t)sz + 1);
    if (buf == NULL) {
        fclose(fp);
        return NULL;
    }
    size_t got = (sz > 0) ? fread(buf, 1, (size_t)sz, fp) : 0;
    fclose(fp);
    if (got != (size_t)sz) {
        free(buf);
        return NULL;
    }
    buf[sz] = 0;
    if (outSize != NULL) {
        *outSize = (size_t)sz;
    }
    return buf;
}

/* ---- Recursive directory removal (OS-agnostic via Platform_ListDir) ---- */

static void RemoveDirRecursive(const char *dirPath);

static void RemoveDirEntryCb(const char *name, bool32 isDir, void *user)
{
    const char *parent = (const char *)user;
    if (strcmp(name, ".") == 0 || strcmp(name, "..") == 0) {
        return;
    }
    char full[1536];
    snprintf(full, sizeof(full), "%s/%s", parent, name);
    if (isDir) {
        RemoveDirRecursive(full);
    } else {
        Platform_RemoveFile(full);
    }
}

static void RemoveDirRecursive(const char *dirPath)
{
    if (dirPath == NULL || !Platform_IsRealDir(dirPath)) {
        return;
    }
    Platform_ListDir(dirPath, RemoveDirEntryCb, (void *)dirPath);
    Platform_RemoveEmptyDir(dirPath);
}

/* ---- Portable minimal ZIP extraction (stored + deflate via zlib) ---- */

static u16 ReadLE16(const u8 *p) { return (u16)((u16)p[0] | ((u16)p[1] << 8)); }
static u32 ReadLE32(const u8 *p)
{
    return (u32)p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16) | ((u32)p[3] << 24);
}

static bool32 IsSafeEntryName(const char *raw, size_t len, char *out, size_t outSize)
{
    if (len == 0 || len + 1 >= outSize) {
        return FALSE;
    }
    size_t j = 0;
    for (size_t i = 0; i < len; i++) {
        char c = raw[i];
        if (c == '\\') {
            c = '/';
        }
        if (c == '\0') {
            return FALSE;
        }
        out[j++] = c;
    }
    out[j] = '\0';
    if (out[0] == '/' || strstr(out, "..") != NULL) {
        return FALSE;
    }
    return TRUE;
}

static void EnsureParentDirs(const char *filePath)
{
    char tmp[1536];
    snprintf(tmp, sizeof(tmp), "%s", filePath);
    char *slash = strrchr(tmp, '/');
    if (slash != NULL) {
        *slash = '\0';
        Platform_EnsureDir(tmp);
    }
}

static bool32 ExtractZipToDir(const char *zipPath, const char *destDir, char *errBuf, size_t errSize)
{
    size_t zipSize = 0;
    u8 *zipData = ReadWholeFile(zipPath, &zipSize);
    if (zipData == NULL || zipSize < 22) {
        free(zipData);
        snprintf(errBuf, errSize, "could not read zip archive '%s'", zipPath);
        return FALSE;
    }

    size_t minOff = (zipSize > 65557u) ? (zipSize - 65557u) : 0;
    size_t eocdOff = zipSize;
    for (size_t i = zipSize - 22;; i--) {
        if (zipData[i] == 0x50 && zipData[i + 1] == 0x4B && zipData[i + 2] == 0x05 && zipData[i + 3] == 0x06) {
            u16 commentLen = ReadLE16(zipData + i + 20);
            if (i + 22 + commentLen == zipSize) {
                eocdOff = i;
                break;
            }
        }
        if (i == minOff) {
            break;
        }
    }
    if (eocdOff == zipSize) {
        free(zipData);
        snprintf(errBuf, errSize, "invalid zip archive (missing end-of-central-directory)");
        return FALSE;
    }

    u16 totalEntries = ReadLE16(zipData + eocdOff + 10);
    u32 cdSize = ReadLE32(zipData + eocdOff + 12);
    u32 cdOffset = ReadLE32(zipData + eocdOff + 16);
    if ((u64)cdOffset + cdSize > zipSize || totalEntries == 0) {
        free(zipData);
        snprintf(errBuf, errSize, "corrupt or empty zip archive");
        return FALSE;
    }

    Platform_EnsureDir(destDir);

    size_t cur = cdOffset;
    for (u16 idx = 0; idx < totalEntries; idx++) {
        if (cur + 46 > zipSize || ReadLE32(zipData + cur) != 0x02014B50u) {
            free(zipData);
            snprintf(errBuf, errSize, "corrupt zip central directory entry %u", (unsigned)idx);
            return FALSE;
        }
        u16 method = ReadLE16(zipData + cur + 10);
        u32 compSize = ReadLE32(zipData + cur + 20);
        u32 uncompSize = ReadLE32(zipData + cur + 24);
        u16 nameLen = ReadLE16(zipData + cur + 28);
        u16 extraLen = ReadLE16(zipData + cur + 30);
        u16 commentLen = ReadLE16(zipData + cur + 32);
        u32 localOff = ReadLE32(zipData + cur + 42);

        char safeName[512];
        if (cur + 46 + nameLen <= zipSize && IsSafeEntryName((const char *)(zipData + cur + 46), nameLen, safeName, sizeof(safeName))) {
            size_t slen = strlen(safeName);
            char dstPath[1536];
            snprintf(dstPath, sizeof(dstPath), "%s/%s", destDir, safeName);
            if (safeName[slen - 1] == '/') {
                Platform_EnsureDir(dstPath);
            } else if ((u64)localOff + 30 <= zipSize && ReadLE32(zipData + localOff) == 0x04034B50u) {
                u16 lhNameLen = ReadLE16(zipData + localOff + 26);
                u16 lhExtraLen = ReadLE16(zipData + localOff + 28);
                u64 dataOff = (u64)localOff + 30 + lhNameLen + lhExtraLen;
                if (dataOff + compSize <= zipSize && uncompSize <= 64u * 1024u * 1024u) {
                    u8 *outBuf = (u8 *)malloc(uncompSize + 1);
                    bool32 ok = FALSE;
                    if (outBuf != NULL) {
                        if (method == 0 && compSize == uncompSize) {
                            if (uncompSize > 0) {
                                memcpy(outBuf, zipData + dataOff, uncompSize);
                            }
                            ok = TRUE;
                        } else if (method == 8) {
                            z_stream zs;
                            memset(&zs, 0, sizeof(zs));
                            zs.next_in = (Bytef *)(uintptr_t)(zipData + dataOff);
                            zs.avail_in = compSize;
                            zs.next_out = outBuf;
                            zs.avail_out = uncompSize;
                            if (inflateInit2(&zs, -MAX_WBITS) == Z_OK) {
                                int rc = inflate(&zs, Z_FINISH);
                                ok = (rc == Z_STREAM_END && zs.total_out == uncompSize);
                                inflateEnd(&zs);
                            }
                        }
                        if (ok) {
                            EnsureParentDirs(dstPath);
                            FILE *outFp = fopen(dstPath, "wb");
                            if (outFp != NULL) {
                                if (uncompSize > 0) {
                                    fwrite(outBuf, 1, uncompSize, outFp);
                                }
                                fclose(outFp);
                            }
                        }
                        free(outBuf);
                    }
                }
            }
        }
        cur += 46 + nameLen + extraLen + commentLen;
    }

    free(zipData);
    return TRUE;
}

typedef struct {
    int dirCount;
    int fileCount;
    char singleDir[256];
} RootScan;

static void RootScanCb(const char *name, bool32 isDir, void *user)
{
    RootScan *s = (RootScan *)user;
    if (name[0] == '.') {
        return;
    }
    if (isDir) {
        if (strcmp(name, "__MACOSX") == 0) {
            return;
        }
        s->dirCount++;
        if (s->dirCount == 1) {
            snprintf(s->singleDir, sizeof(s->singleDir), "%s", name);
        }
    } else {
        s->fileCount++;
    }
}

/* ---- Extra static checks for sprites/<id>/ directories ---- */

typedef struct {
    bool32 hasSpriteLua;
    bool32 hasPng;
    int fileCount;
} SpriteDirScan;

static void SpriteSubdirFileCb(const char *name, bool32 isDir, void *user)
{
    SpriteDirScan *s = (SpriteDirScan *)user;
    if (name[0] == '.') {
        return;
    }
    if (!isDir) {
        s->fileCount++;
        if (strcmp(name, "sprite.lua") == 0) {
            s->hasSpriteLua = TRUE;
        } else if (EndsWithIgnoreCase(name, ".png")) {
            s->hasPng = TRUE;
        }
    }
}

typedef struct {
    const char *spritesRoot;
    const char *modId;
} SpritesCheckCtx;

static void SpritesEntryCb(const char *name, bool32 isDir, void *user)
{
    const SpritesCheckCtx *ctx = (const SpritesCheckCtx *)user;
    if (name[0] == '.' || !isDir) {
        return;
    }
    char subPath[1536];
    snprintf(subPath, sizeof(subPath), "%s/%s", ctx->spritesRoot, name);
    SpriteDirScan scan;
    memset(&scan, 0, sizeof(scan));
    Platform_ListDir(subPath, SpriteSubdirFileCb, &scan);
    if (scan.fileCount == 0) {
        char msg[512];
        snprintf(msg, sizeof(msg), "sprites/%s/: directory is empty (add sprite.lua and PNG frames, or remove the empty folder)", name);
        ModConsole_Add(MOD_LOG_WARN, ctx->modId, msg);
    } else if (!scan.hasSpriteLua && !scan.hasPng) {
        char msg[512];
        snprintf(msg, sizeof(msg),
                 "sprites/%s/: no sprite.lua or .png frames found (a sprite folder needs sprite.lua or indexed/RGBA .png images)", name);
        ModConsole_Add(MOD_LOG_ERROR, ctx->modId, msg);
    }
}

static void CheckSpritesDirectory(const char *modRoot, const char *modId)
{
    char spritesDir[1536];
    snprintf(spritesDir, sizeof(spritesDir), "%s/sprites", modRoot);
    if (!Platform_IsRealDir(spritesDir)) {
        return;
    }
    SpritesCheckCtx ctx;
    ctx.spritesRoot = spritesDir;
    ctx.modId = modId;
    Platform_ListDir(spritesDir, SpritesEntryCb, &ctx);
}

/* ---- Extra character validation (box sizes, odd dimensions) ---- */

static void ValidateModCharacters(int modIdx, const char *modId)
{
    int count = ModChar_GetCount();
    for (int i = 0; i < count; i++) {
        const ModCharDef *def = ModChar_Get(i);
        if (def == NULL || !def->used) {
            continue;
        }
        if (modIdx >= 0 && def->ownerMod != modIdx) {
            continue;
        }
        for (u32 s = 0; s < def->shapeCount; s++) {
            const ModCharShape *sh = &def->shapes[s];
            if (!sh->used) {
                continue;
            }
            if (sh->w < MOD_CHAR_SHAPE_SIZE_MIN || sh->w > MOD_CHAR_SHAPE_SIZE_MAX || sh->h < MOD_CHAR_SHAPE_SIZE_MIN
                || sh->h > MOD_CHAR_SHAPE_SIZE_MAX) {
                char msg[512];
                snprintf(msg, sizeof(msg),
                         "characters/%s.lua: collision.%s: size %ux%u is out of range (must be between %u and %u pixels)",
                         def->id, sh->name, (unsigned)sh->w, (unsigned)sh->h, (unsigned)MOD_CHAR_SHAPE_SIZE_MIN,
                         (unsigned)MOD_CHAR_SHAPE_SIZE_MAX);
                ModConsole_Add(MOD_LOG_ERROR, modId, msg);
            } else if ((sh->w & 1u) != 0 || (sh->h & 1u) != 0) {
                char msg[512];
                snprintf(msg, sizeof(msg),
                         "characters/%s.lua: collision.%s: odd box size %ux%u will be rounded up to even (use even width and height)",
                         def->id, sh->name, (unsigned)sh->w, (unsigned)sh->h);
                ModConsole_Add(MOD_LOG_WARN, modId, msg);
            }
        }
    }
}

static const char *LevelTag(int level)
{
    switch (level) {
        case MOD_LOG_ERROR:
            return "ERROR";
        case MOD_LOG_WARN:
            return "WARN";
        case MOD_LOG_DEBUG:
            return "DEBUG";
        default:
            return "INFO";
    }
}

int ModValidate_Run(const char *path)
{
    if (path == NULL || path[0] == '\0') {
        fprintf(stderr, "ERROR: validate-mod: path: missing mod path (pass --validate-mod <dir-or-zip>)\n");
        return 1;
    }

    char modRoot[1536];
    char tempDir[1536];
    tempDir[0] = '\0';
    bool32 createdTemp = FALSE;

    if (Platform_IsRealDir(path)) {
        snprintf(modRoot, sizeof(modRoot), "%s", path);
    } else if (Platform_FileExists(path) && EndsWithIgnoreCase(path, ".zip")) {
        Platform_BuildPrefFilePath(tempDir, sizeof(tempDir), "validate_tmp");
        RemoveDirRecursive(tempDir);
        char zipErr[256];
        if (!ExtractZipToDir(path, tempDir, zipErr, sizeof(zipErr))) {
            fprintf(stderr, "ERROR: validate-mod: archive: %s (check the .zip file)\n", zipErr);
            RemoveDirRecursive(tempDir);
            return 1;
        }
        createdTemp = TRUE;
        snprintf(modRoot, sizeof(modRoot), "%s", tempDir);

        /* Unwrap single top-level folder inside zip if mod.json lives inside it */
        char topManifest[1600];
        snprintf(topManifest, sizeof(topManifest), "%s/mod.json", modRoot);
        if (!Platform_FileExists(topManifest)) {
            RootScan scan;
            memset(&scan, 0, sizeof(scan));
            Platform_ListDir(modRoot, RootScanCb, &scan);
            if (scan.dirCount == 1 && scan.fileCount == 0) {
                char nested[1536];
                snprintf(nested, sizeof(nested), "%s/%s", tempDir, scan.singleDir);
                snprintf(modRoot, sizeof(modRoot), "%s", nested);
            }
        }
    } else {
        fprintf(stderr, "ERROR: validate-mod: path: '%s' does not exist or is not a mod folder or .zip (pass a valid mod path)\n", path);
        return 1;
    }

    /* Inspect mod.json if present */
    char modId[128];
    snprintf(modId, sizeof(modId), "%s", PathBasename(path));
    if (EndsWithIgnoreCase(modId, ".zip")) {
        size_t len = strlen(modId);
        if (len > 4) {
            modId[len - 4] = '\0';
        }
    }
    if (modId[0] == '\0') {
        snprintf(modId, sizeof(modId), "mod");
    }

    int preErrors = 0;
    int preWarnings = 0;
    char manifestPath[1600];
    snprintf(manifestPath, sizeof(manifestPath), "%s/mod.json", modRoot);
    if (Platform_FileExists(manifestPath)) {
        JsonValue *manifest = Json_ParseFile(manifestPath);
        if (manifest == NULL || manifest->type != JSON_OBJECT) {
            fprintf(stderr, "ERROR: %s: mod.json: invalid JSON object (fix JSON syntax in mod.json)\n", modId);
            preErrors++;
        } else {
            const char *id = Json_GetString(manifest, "id", "");
            if (id[0] != '\0') {
                snprintf(modId, sizeof(modId), "%s", id);
            } else {
                fprintf(stderr, "WARN: %s: mod.json: missing \"id\" field (add \"id\": \"author.mod_name\")\n", modId);
                preWarnings++;
            }
            int apiVer = Json_GetInt(manifest, "api_version", 0);
            if (apiVer != 0 && apiVer != SA3_LUA_API_VERSION) {
                fprintf(stderr, "WARN: %s: mod.json: api_version %d does not match current %d (update \"api_version\": %d)\n", modId,
                        apiVer, SA3_LUA_API_VERSION, SA3_LUA_API_VERSION);
                preWarnings++;
            }
        }
        Json_Free(manifest);
    }

    /* Boot a clean headless Lua VM with vanilla + only this target mod */
    if (ModLua_State() != NULL) {
        ModLua_Shutdown();
    }
    ModLimits_UnfreezeAll();
    ModConsole_Clear();
    Content_Reset();
    if (!ModLua_Init()) {
        fprintf(stderr, "ERROR: %s: runtime: failed to initialize Lua VM\n", modId);
        if (createdTemp) {
            RemoveDirRecursive(tempDir);
        }
        return 1;
    }

    ModLuaContent_RecordGame();
    ModLuaAudio_RecordGame();
    ModLuaStates_RecordGame();
    ModLua_LoadVanilla();

    int vanillaErrors = ModConsole_ErrorCount();
    int vanillaWarnings = ModConsole_WarningCount();
    int vanillaConsoleCount = ModConsole_Count();

    int modIdx = ModLua_LoadFolder(modId, modRoot);

    /* Full resolve pass (identical to LoadEnabledMods) */
    ModLuaContent_ResolveCharacters();
    if (ModChar_CheckPlayable() != 0) {
        ModConsole_Add(MOD_LOG_ERROR, modId,
                       "characters: all playable characters were disabled (keep at least one character enabled)");
    }
    ModChar_ResolveInteractions();
    if (modIdx >= 0) {
        ModAudio_ReportReserved(modIdx, modId);
    }
    Content_CheckReferences();

    /* Extra static checks */
    CheckSpritesDirectory(modRoot, modId);
    ValidateModCharacters(modIdx, modId);

    /* Emit every diagnostic logged for the target mod, untruncated */
    int totalConsole = ModConsole_Count();
    for (int i = vanillaConsoleCount; i < totalConsole; i++) {
        int lvl = MOD_LOG_INFO;
        const char *entryMod = NULL;
        const char *entryText = NULL;
        if (ModConsole_Get(i, &lvl, &entryMod, &entryText)) {
            FILE *stream = (lvl == MOD_LOG_ERROR || lvl == MOD_LOG_WARN) ? stderr : stdout;
            fprintf(stream, "%s: [%s] %s\n", LevelTag(lvl), (entryMod != NULL) ? entryMod : modId,
                    (entryText != NULL) ? entryText : "");
        }
    }

    int modErrors = (ModConsole_ErrorCount() - vanillaErrors) + preErrors;
    int modWarnings = (ModConsole_WarningCount() - vanillaWarnings) + preWarnings;
    if (modIdx < 0 && modErrors == 0) {
        fprintf(stderr, "ERROR: [%s] mod failed to load (check main.lua and content folder files)\n", modId);
        modErrors++;
    }

    fprintf(stdout, "validate-mod: %s: %d error(s), %d warning(s)\n", modId, modErrors, modWarnings);

    ModLua_Shutdown();
    if (createdTemp) {
        RemoveDirRecursive(tempDir);
    }
    return (modErrors == 0) ? 0 : 1;
}
