/*
 * The misc data & compressed leftovers store (Phase 3T Step T5, plan/spec/assets.md).
 * Strictly OS-agnostic C99 (ZERO OS or SDL headers).
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "global.h"
#include "platform/shared/asset_files.h"
#include "platform/shared/grow_list.h"
#include "platform/shared/json_lite.h"
#include "platform/shared/lua_data.h"
#include "platform/shared/misc_store.h"
#include "platform/shared/mod_events.h"
#include "platform/shared/mod_loader.h"
#include "platform/shared/platform_paths.h"

/* ======================== Engine Symbols in RAM ======================== */

typedef struct {
    u16 anim;
    u8 variant;
    u8 pad;
    u16 numTiles;
    u16 unk6;
} MiscTileInfo3; /* matches TileLoadEntryAnimFirst16 (8 bytes) */

typedef struct {
    s16 unk0;
    s16 unk2;
    s16 unk4;
    s16 unk6;
    s16 unk8;
    s16 unkA;
    s8 unkC;
    u8 unkD[3];
} MiscSpStageObj; /* matches SpecialStageObjectEntry (16 bytes) */

u8 kLinkDebugAsciiGlyphs[0x200] __attribute__((aligned(4)));

const void *kDemoPlayRecordings[MISC_STORE_DEMO_COUNT] __attribute__((aligned(4)));

u16 kPlayerFxDrownCountdownSprites[6][3] __attribute__((aligned(4)));
u16 kPlayerShieldTileLoads[4][2] __attribute__((aligned(2)));
u16 kCheeseSpriteAnimPairs[33][2] __attribute__((aligned(4)));

u16 kCharSelectCharacterPalettes[10][16] __attribute__((aligned(4)));
u16 kCharSelectLockedPalette[16] __attribute__((aligned(4)));

u8 kBonusCapsuleDebrisLeftAnim[0x240] __attribute__((aligned(4)));
u8 kBonusCapsuleDebrisLeftNodes[0x14C] __attribute__((aligned(4)));
u8 kBonusCapsuleDebrisRightAnim[0x2D0] __attribute__((aligned(4)));
u8 kBonusCapsuleDebrisRightNodes[0x14C] __attribute__((aligned(4)));

const void *kSpecialStageObjectTables[MISC_STORE_SPECIAL_STAGE_COUNT] __attribute__((aligned(4)));
MiscTileInfo3 kSpecialStageResultEmeraldTiles[5] __attribute__((aligned(4)));
MiscTileInfo3 kSpecialStageResultEmeraldSprites[8] __attribute__((aligned(4)));
s16 kSpecialStageResultOrbitXInit[12] __attribute__((aligned(2)));
s16 kSpecialStageResultOrbitYInit[12] __attribute__((aligned(2)));

/* ======================== Vanilla & Mod State ======================== */

typedef struct {
    u16 *frames;
    size_t frameCount;
} DemoBuf;

typedef struct {
    MiscSpStageObj *objects;
    size_t objectCount;
} SpCourseBuf;

typedef struct {
    MiscTileInfo3 icons[5];
    MiscTileInfo3 items[8];
    s16 offsetsX[12];
    s16 offsetsY[12];
} SpHudBuf;

typedef struct {
    u8 set0[0x240];
    u8 set1[0x14C];
    u8 set2[0x2D0];
    u8 set3[0x14C];
} BonusCapsuleBuf;

typedef struct {
    u16 extra[6][3];
    u16 shields[4][2];
    u16 cheese[33][2];
} PlayerTileInfoBuf;

typedef struct {
    char path[128];
    char key[128];
    MiscFileKind kind;
    int subIdx;
    char modId[128];
} MiscFileEntry;

static u8 sVanillaDebugAscii[0x200];
static DemoBuf sVanillaDemos[MISC_STORE_DEMO_COUNT];
static DemoBuf sModDemos[MISC_STORE_DEMO_COUNT];
static SpCourseBuf sVanillaCourses[MISC_STORE_SPECIAL_STAGE_COUNT];
static SpCourseBuf sModCourses[MISC_STORE_SPECIAL_STAGE_COUNT];
static SpHudBuf sVanillaHud;
static BonusCapsuleBuf sVanillaBonus;
static PlayerTileInfoBuf sVanillaPlayerTiles;
static u16 sVanillaCharPals[5][16];
static u16 sVanillaLockedPal[16];

static MiscFileEntry *sFiles = NULL;
static int sFileCount = 0;
static int sFileCap = 0;
static NameIndex sFileIndex;
static bool8 sFileIndexReady = FALSE;
static bool8 sInitialized = FALSE;

/* ======================== Parsers ======================== */

static bool32 ParseDebugAsciiFile(const char *fullPath, u8 out[0x200], char *err, size_t errSize)
{
    JsonValue *root = LuaData_ParseFile(fullPath, err, errSize);
    if (root == NULL) return FALSE;
    const JsonValue *arr = Json_Get(root, "bytes");
    if (arr == NULL || arr->type != JSON_ARRAY || arr->count != 0x200) {
        Json_Free(root);
        snprintf(err, errSize, "expected 512-byte 'bytes' array");
        return FALSE;
    }
    for (size_t i = 0; i < 0x200; i++) {
        out[i] = (u8)((int)arr->items[i]->numVal & 0xFF);
    }
    Json_Free(root);
    return TRUE;
}

static bool32 ParseDemoFile(const char *fullPath, DemoBuf *out, char *err, size_t errSize)
{
    JsonValue *root = LuaData_ParseFile(fullPath, err, errSize);
    if (root == NULL) return FALSE;
    const JsonValue *arr = Json_Get(root, "frames");
    if (arr == NULL || arr->type != JSON_ARRAY) {
        Json_Free(root);
        snprintf(err, errSize, "missing 'frames' array");
        return FALSE;
    }
    size_t n = arr->count;
    u16 *buf = (u16 *)calloc(n > 0 ? n : 1, sizeof(u16));
    if (buf == NULL) {
        Json_Free(root);
        snprintf(err, errSize, "out of memory");
        return FALSE;
    }
    for (size_t i = 0; i < n; i++) {
        buf[i] = (u16)((u32)arr->items[i]->numVal & 0xFFFFu);
    }
    Json_Free(root);
    out->frames = buf;
    out->frameCount = n;
    return TRUE;
}

static bool32 ParseSpCourseFile(const char *fullPath, SpCourseBuf *out, char *err, size_t errSize)
{
    JsonValue *root = LuaData_ParseFile(fullPath, err, errSize);
    if (root == NULL) return FALSE;
    const JsonValue *arr = Json_Get(root, "objects");
    if (arr == NULL || arr->type != JSON_ARRAY) {
        Json_Free(root);
        snprintf(err, errSize, "missing 'objects' array");
        return FALSE;
    }
    size_t n = arr->count;
    MiscSpStageObj *objs = (MiscSpStageObj *)calloc(n > 0 ? n : 1, sizeof(MiscSpStageObj));
    if (objs == NULL) {
        Json_Free(root);
        snprintf(err, errSize, "out of memory");
        return FALSE;
    }
    for (size_t i = 0; i < n; i++) {
        const JsonValue *o = arr->items[i];
        objs[i].unk0 = (s16)Json_GetInt(o, "unk0", 0);
        objs[i].unk2 = (s16)Json_GetInt(o, "unk2", 0);
        objs[i].unk4 = (s16)Json_GetInt(o, "unk4", 0);
        objs[i].unk6 = (s16)Json_GetInt(o, "unk6", 0);
        objs[i].unk8 = (s16)Json_GetInt(o, "unk8", 0);
        objs[i].unkA = (s16)Json_GetInt(o, "unkA", 0);
        objs[i].unkC = (s8)Json_GetInt(o, "unkC", 0);
        const JsonValue *d = Json_Get(o, "unkD");
        if (d != NULL && d->type == JSON_ARRAY) {
            for (size_t k = 0; k < 3 && k < d->count; k++) {
                objs[i].unkD[k] = (u8)((int)d->items[k]->numVal & 0xFF);
            }
        }
    }
    Json_Free(root);
    out->objects = objs;
    out->objectCount = n;
    return TRUE;
}

static bool32 ParseTileInfo3Array(const JsonValue *arr, MiscTileInfo3 *out, size_t expected)
{
    if (arr == NULL || arr->type != JSON_ARRAY || arr->count < expected) {
        return FALSE;
    }
    for (size_t i = 0; i < expected; i++) {
        const JsonValue *o = arr->items[i];
        out[i].anim = (u16)Json_GetInt(o, "anim", 0);
        out[i].variant = (u8)Json_GetInt(o, "variant", 0);
        out[i].pad = 0;
        out[i].numTiles = (u16)Json_GetInt(o, "num_tiles", 0);
        out[i].unk6 = (u16)Json_GetInt(o, "unk6", 0);
    }
    return TRUE;
}

static bool32 ParseSpHudFile(const char *fullPath, SpHudBuf *out, char *err, size_t errSize)
{
    JsonValue *root = LuaData_ParseFile(fullPath, err, errSize);
    if (root == NULL) return FALSE;
    memset(out, 0, sizeof(*out));
    if (!ParseTileInfo3Array(Json_Get(root, "icons"), out->icons, 5)
        || !ParseTileInfo3Array(Json_Get(root, "items"), out->items, 8)) {
        Json_Free(root);
        snprintf(err, errSize, "missing or invalid 'icons'/'items'");
        return FALSE;
    }
    const JsonValue *ox = Json_Get(root, "offsets_x");
    const JsonValue *oy = Json_Get(root, "offsets_y");
    if (ox == NULL || ox->type != JSON_ARRAY || ox->count < 12 || oy == NULL || oy->type != JSON_ARRAY || oy->count < 12) {
        Json_Free(root);
        snprintf(err, errSize, "missing or invalid 'offsets_x'/'offsets_y'");
        return FALSE;
    }
    for (size_t i = 0; i < 12; i++) {
        out->offsetsX[i] = (s16)ox->items[i]->numVal;
        out->offsetsY[i] = (s16)oy->items[i]->numVal;
    }
    Json_Free(root);
    return TRUE;
}

static bool32 ReadByteList(const JsonValue *root, const char *key, u8 *out, size_t expected)
{
    const JsonValue *arr = Json_Get(root, key);
    if (arr == NULL || arr->type != JSON_ARRAY || arr->count != expected) {
        return FALSE;
    }
    for (size_t i = 0; i < expected; i++) {
        out[i] = (u8)((int)arr->items[i]->numVal & 0xFF);
    }
    return TRUE;
}

static bool32 ParseBonusCapsuleFile(const char *fullPath, BonusCapsuleBuf *out, char *err, size_t errSize)
{
    JsonValue *root = LuaData_ParseFile(fullPath, err, errSize);
    if (root == NULL) return FALSE;
    if (!ReadByteList(root, "set_0", out->set0, sizeof(out->set0)) || !ReadByteList(root, "set_1", out->set1, sizeof(out->set1))
        || !ReadByteList(root, "set_2", out->set2, sizeof(out->set2)) || !ReadByteList(root, "set_3", out->set3, sizeof(out->set3))) {
        Json_Free(root);
        snprintf(err, errSize, "missing or wrong-size set_0..set_3 arrays");
        return FALSE;
    }
    Json_Free(root);
    return TRUE;
}

static bool32 ParsePlayerTileInfoFile(const char *fullPath, PlayerTileInfoBuf *out, char *err, size_t errSize)
{
    JsonValue *root = LuaData_ParseFile(fullPath, err, errSize);
    if (root == NULL) return FALSE;
    memset(out, 0, sizeof(*out));
    const JsonValue *extra = Json_Get(root, "extra");
    const JsonValue *shields = Json_Get(root, "shields");
    const JsonValue *cheese = Json_Get(root, "cheese");
    if (extra == NULL || extra->type != JSON_ARRAY || extra->count < 6 || shields == NULL || shields->type != JSON_ARRAY
        || shields->count < 4 || cheese == NULL || cheese->type != JSON_ARRAY || cheese->count < 33) {
        Json_Free(root);
        snprintf(err, errSize, "missing or wrong-size extra/shields/cheese arrays");
        return FALSE;
    }
    for (size_t i = 0; i < 6; i++) {
        const JsonValue *row = extra->items[i];
        if (row != NULL && row->type == JSON_ARRAY && row->count >= 3) {
            out->extra[i][0] = (u16)row->items[0]->numVal;
            out->extra[i][1] = (u16)row->items[1]->numVal;
            out->extra[i][2] = (u16)row->items[2]->numVal;
        }
    }
    for (size_t i = 0; i < 4; i++) {
        const JsonValue *row = shields->items[i];
        if (row != NULL && row->type == JSON_ARRAY && row->count >= 2) {
            out->shields[i][0] = (u16)row->items[0]->numVal;
            out->shields[i][1] = (u16)row->items[1]->numVal;
        }
    }
    for (size_t i = 0; i < 33; i++) {
        const JsonValue *row = cheese->items[i];
        if (row != NULL && row->type == JSON_ARRAY && row->count >= 2) {
            out->cheese[i][0] = (u16)row->items[0]->numVal;
            out->cheese[i][1] = (u16)row->items[1]->numVal;
        }
    }
    Json_Free(root);
    return TRUE;
}

/* ======================== File Registry ======================== */

static void StripExtension(const char *path, char *key, size_t keySize)
{
    const char *dot = strrchr(path, '.');
    const char *slash = strrchr(path, '/');
    if (dot != NULL && (slash == NULL || dot > slash)) {
        size_t len = (size_t)(dot - path);
        if (len >= keySize) len = keySize - 1;
        memcpy(key, path, len);
        key[len] = '\0';
    } else {
        snprintf(key, keySize, "%s", path);
    }
}

static const char *FileKeyAt(void *ud, u32 index)
{
    (void)ud;
    return sFiles[index].key;
}

static void RegisterFile(const char *path, MiscFileKind kind, int subIdx)
{
    if (sFileCount >= sFileCap) {
        int newCap = (sFileCap == 0) ? 32 : sFileCap * 2;
        MiscFileEntry *nf = (MiscFileEntry *)realloc(sFiles, (size_t)newCap * sizeof(MiscFileEntry));
        if (nf == NULL) return;
        sFiles = nf;
        sFileCap = newCap;
    }
    MiscFileEntry *e = &sFiles[sFileCount];
    memset(e, 0, sizeof(*e));
    snprintf(e->path, sizeof(e->path), "%s", path);
    StripExtension(path, e->key, sizeof(e->key));
    e->kind = kind;
    e->subIdx = subIdx;
    NameIndex_Put(&sFileIndex, e->key, (u32)sFileCount, FileKeyAt, NULL);
    sFileCount++;
}

static void SetFileModId(const char *key, const char *modId)
{
    if (!sFileIndexReady || key == NULL) return;
    s32 idx = NameIndex_Get(&sFileIndex, key, FileKeyAt, NULL);
    if (idx >= 0 && idx < sFileCount) {
        snprintf(sFiles[idx].modId, sizeof(sFiles[idx].modId), "%s", (modId != NULL) ? modId : "");
    }
}

/* ======================== Public Lifecycle API ======================== */

bool32 MiscStore_Init(void)
{
    char rel[128], full[1400], err[256];

    if (sInitialized) {
        return TRUE;
    }

    /* 1. Debug ASCII */
    if (!AssetFiles_Locate("misc/debug_ascii.lua", full, sizeof(full))
        || !ParseDebugAsciiFile(full, sVanillaDebugAscii, err, sizeof(err))) {
        fprintf(stderr, "[MISC] misc/debug_ascii.lua: %s\n", err[0] ? err : "missing");
        return FALSE;
    }

    /* 2. 6 Demo recordings */
    for (int i = 0; i < MISC_STORE_DEMO_COUNT; i++) {
        snprintf(rel, sizeof(rel), "demos/demo_%d.lua", i);
        err[0] = '\0';
        if (!AssetFiles_Locate(rel, full, sizeof(full)) || !ParseDemoFile(full, &sVanillaDemos[i], err, sizeof(err))) {
            fprintf(stderr, "[MISC] %s: %s\n", rel, err[0] ? err : "missing");
            MiscStore_Shutdown();
            return FALSE;
        }
    }

    /* 3. 7 Special Stage courses */
    for (int i = 0; i < MISC_STORE_SPECIAL_STAGE_COUNT; i++) {
        snprintf(rel, sizeof(rel), "special_stage/zone_%d.lua", i + 1);
        err[0] = '\0';
        if (!AssetFiles_Locate(rel, full, sizeof(full)) || !ParseSpCourseFile(full, &sVanillaCourses[i], err, sizeof(err))) {
            fprintf(stderr, "[MISC] %s: %s\n", rel, err[0] ? err : "missing");
            MiscStore_Shutdown();
            return FALSE;
        }
    }

    /* 4. Special Stage HUD */
    err[0] = '\0';
    if (!AssetFiles_Locate("special_stage/hud.lua", full, sizeof(full)) || !ParseSpHudFile(full, &sVanillaHud, err, sizeof(err))) {
        fprintf(stderr, "[MISC] special_stage/hud.lua: %s\n", err[0] ? err : "missing");
        MiscStore_Shutdown();
        return FALSE;
    }

    /* 5. Bonus capsule */
    err[0] = '\0';
    if (!AssetFiles_Locate("misc/bonus_capsule.lua", full, sizeof(full))
        || !ParseBonusCapsuleFile(full, &sVanillaBonus, err, sizeof(err))) {
        fprintf(stderr, "[MISC] misc/bonus_capsule.lua: %s\n", err[0] ? err : "missing");
        MiscStore_Shutdown();
        return FALSE;
    }

    /* 6. Player tile info */
    err[0] = '\0';
    if (!AssetFiles_Locate("misc/player_tile_info.lua", full, sizeof(full))
        || !ParsePlayerTileInfoFile(full, &sVanillaPlayerTiles, err, sizeof(err))) {
        fprintf(stderr, "[MISC] misc/player_tile_info.lua: %s\n", err[0] ? err : "missing");
        MiscStore_Shutdown();
        return FALSE;
    }

    /* 7. Character select palettes */
    for (int i = 0; i < 5; i++) {
        snprintf(rel, sizeof(rel), "misc/char_select_pal_%d.pal", i);
        if (AssetFiles_ReadPal(rel, sVanillaCharPals[i], 16) != 16) {
            MiscStore_Shutdown();
            return FALSE;
        }
    }
    if (AssetFiles_ReadPal("misc/char_select_locked.pal", sVanillaLockedPal, 16) != 16) {
        MiscStore_Shutdown();
        return FALSE;
    }

    /* Register all 23 files */
    NameIndex_Init(&sFileIndex);
    sFileIndexReady = TRUE;
    RegisterFile("misc/debug_ascii.lua", MISC_FILE_DEBUG_ASCII, 0);
    for (int i = 0; i < MISC_STORE_DEMO_COUNT; i++) {
        snprintf(rel, sizeof(rel), "demos/demo_%d.lua", i);
        RegisterFile(rel, MISC_FILE_DEMO, i);
    }
    for (int i = 0; i < MISC_STORE_SPECIAL_STAGE_COUNT; i++) {
        snprintf(rel, sizeof(rel), "special_stage/zone_%d.lua", i + 1);
        RegisterFile(rel, MISC_FILE_SPECIAL_STAGE_COURSE, i);
    }
    RegisterFile("special_stage/hud.lua", MISC_FILE_SPECIAL_STAGE_HUD, 0);
    RegisterFile("misc/bonus_capsule.lua", MISC_FILE_BONUS_CAPSULE, 0);
    RegisterFile("misc/player_tile_info.lua", MISC_FILE_PLAYER_TILE_INFO, 0);
    for (int i = 0; i < 5; i++) {
        snprintf(rel, sizeof(rel), "misc/char_select_pal_%d.pal", i);
        RegisterFile(rel, MISC_FILE_CHAR_SELECT_PAL, i);
    }
    RegisterFile("misc/char_select_locked.pal", MISC_FILE_CHAR_SELECT_PAL, 5);

    sInitialized = TRUE;
    MiscStore_Reset();
    return TRUE;
}

void MiscStore_Reset(void)
{
    for (int i = 0; i < MISC_STORE_DEMO_COUNT; i++) {
        free(sModDemos[i].frames);
        sModDemos[i].frames = NULL;
        sModDemos[i].frameCount = 0;
        kDemoPlayRecordings[i] = sVanillaDemos[i].frames;
    }
    for (int i = 0; i < MISC_STORE_SPECIAL_STAGE_COUNT; i++) {
        free(sModCourses[i].objects);
        sModCourses[i].objects = NULL;
        sModCourses[i].objectCount = 0;
        kSpecialStageObjectTables[i] = sVanillaCourses[i].objects;
    }

    memcpy(kLinkDebugAsciiGlyphs, sVanillaDebugAscii, sizeof(kLinkDebugAsciiGlyphs));
    memcpy(kSpecialStageResultEmeraldTiles, sVanillaHud.icons, sizeof(kSpecialStageResultEmeraldTiles));
    memcpy(kSpecialStageResultEmeraldSprites, sVanillaHud.items, sizeof(kSpecialStageResultEmeraldSprites));
    memcpy(kSpecialStageResultOrbitXInit, sVanillaHud.offsetsX, sizeof(kSpecialStageResultOrbitXInit));
    memcpy(kSpecialStageResultOrbitYInit, sVanillaHud.offsetsY, sizeof(kSpecialStageResultOrbitYInit));

    memcpy(kBonusCapsuleDebrisLeftAnim, sVanillaBonus.set0, sizeof(kBonusCapsuleDebrisLeftAnim));
    memcpy(kBonusCapsuleDebrisLeftNodes, sVanillaBonus.set1, sizeof(kBonusCapsuleDebrisLeftNodes));
    memcpy(kBonusCapsuleDebrisRightAnim, sVanillaBonus.set2, sizeof(kBonusCapsuleDebrisRightAnim));
    memcpy(kBonusCapsuleDebrisRightNodes, sVanillaBonus.set3, sizeof(kBonusCapsuleDebrisRightNodes));

    memcpy(kPlayerFxDrownCountdownSprites, sVanillaPlayerTiles.extra, sizeof(kPlayerFxDrownCountdownSprites));
    memcpy(kPlayerShieldTileLoads, sVanillaPlayerTiles.shields, sizeof(kPlayerShieldTileLoads));
    memcpy(kCheeseSpriteAnimPairs, sVanillaPlayerTiles.cheese, sizeof(kCheeseSpriteAnimPairs));

    memset(kCharSelectCharacterPalettes, 0, sizeof(kCharSelectCharacterPalettes));
    for (int i = 0; i < 5; i++) {
        memcpy(kCharSelectCharacterPalettes[i], sVanillaCharPals[i], sizeof(sVanillaCharPals[i]));
    }
    memcpy(kCharSelectLockedPalette, sVanillaLockedPal, sizeof(kCharSelectLockedPalette));

    for (int i = 0; i < sFileCount; i++) {
        sFiles[i].modId[0] = '\0';
    }
}

static void LogModMiscError(const char *modId, const char *gamePath, const char *modPath, const char *reason)
{
    char msg[400];
    snprintf(msg, sizeof(msg), "%s: %s; the game's file is kept", gamePath, reason);
    fprintf(stderr, "[MOD] %s: %s (in place of %s): %s; the game's file is kept\n", (modId != NULL) ? modId : "?", modPath, gamePath,
            reason);
    ModConsole_Add(MOD_LOG_ERROR, modId, msg);
}

void MiscStore_ApplyMods(void)
{
    const char *modId = NULL;
    const char *path;
    char key[128], err[256];

    if (!sInitialized) {
        return;
    }
    MiscStore_Reset();

    /* Debug ASCII */
    path = ModAsset_FilePath("misc/debug_ascii", &modId);
    if (path != NULL) {
        u8 tmp[0x200];
        if (ParseDebugAsciiFile(path, tmp, err, sizeof(err))) {
            memcpy(kLinkDebugAsciiGlyphs, tmp, sizeof(kLinkDebugAsciiGlyphs));
            SetFileModId("misc/debug_ascii", modId);
        } else {
            LogModMiscError(modId, "misc/debug_ascii.lua", path, err);
        }
    }

    /* Demos */
    for (int i = 0; i < MISC_STORE_DEMO_COUNT; i++) {
        snprintf(key, sizeof(key), "demos/demo_%d", i);
        path = ModAsset_FilePath(key, &modId);
        if (path != NULL) {
            if (ParseDemoFile(path, &sModDemos[i], err, sizeof(err))) {
                kDemoPlayRecordings[i] = sModDemos[i].frames;
                SetFileModId(key, modId);
            } else {
                LogModMiscError(modId, key, path, err);
            }
        }
    }

    /* Special Stage courses */
    for (int i = 0; i < MISC_STORE_SPECIAL_STAGE_COUNT; i++) {
        snprintf(key, sizeof(key), "special_stage/zone_%d", i + 1);
        path = ModAsset_FilePath(key, &modId);
        if (path != NULL) {
            if (ParseSpCourseFile(path, &sModCourses[i], err, sizeof(err))) {
                kSpecialStageObjectTables[i] = sModCourses[i].objects;
                SetFileModId(key, modId);
            } else {
                LogModMiscError(modId, key, path, err);
            }
        }
    }

    /* Special Stage HUD */
    path = ModAsset_FilePath("special_stage/hud", &modId);
    if (path != NULL) {
        SpHudBuf tmp;
        if (ParseSpHudFile(path, &tmp, err, sizeof(err))) {
            memcpy(kSpecialStageResultEmeraldTiles, tmp.icons, sizeof(kSpecialStageResultEmeraldTiles));
            memcpy(kSpecialStageResultEmeraldSprites, tmp.items, sizeof(kSpecialStageResultEmeraldSprites));
            memcpy(kSpecialStageResultOrbitXInit, tmp.offsetsX, sizeof(kSpecialStageResultOrbitXInit));
            memcpy(kSpecialStageResultOrbitYInit, tmp.offsetsY, sizeof(kSpecialStageResultOrbitYInit));
            SetFileModId("special_stage/hud", modId);
        } else {
            LogModMiscError(modId, "special_stage/hud.lua", path, err);
        }
    }

    /* Bonus capsule */
    path = ModAsset_FilePath("misc/bonus_capsule", &modId);
    if (path != NULL) {
        BonusCapsuleBuf tmp;
        if (ParseBonusCapsuleFile(path, &tmp, err, sizeof(err))) {
            memcpy(kBonusCapsuleDebrisLeftAnim, tmp.set0, sizeof(kBonusCapsuleDebrisLeftAnim));
            memcpy(kBonusCapsuleDebrisLeftNodes, tmp.set1, sizeof(kBonusCapsuleDebrisLeftNodes));
            memcpy(kBonusCapsuleDebrisRightAnim, tmp.set2, sizeof(kBonusCapsuleDebrisRightAnim));
            memcpy(kBonusCapsuleDebrisRightNodes, tmp.set3, sizeof(kBonusCapsuleDebrisRightNodes));
            SetFileModId("misc/bonus_capsule", modId);
        } else {
            LogModMiscError(modId, "misc/bonus_capsule.lua", path, err);
        }
    }

    /* Player tile info */
    path = ModAsset_FilePath("misc/player_tile_info", &modId);
    if (path != NULL) {
        PlayerTileInfoBuf tmp;
        if (ParsePlayerTileInfoFile(path, &tmp, err, sizeof(err))) {
            memcpy(kPlayerFxDrownCountdownSprites, tmp.extra, sizeof(kPlayerFxDrownCountdownSprites));
            memcpy(kPlayerShieldTileLoads, tmp.shields, sizeof(kPlayerShieldTileLoads));
            memcpy(kCheeseSpriteAnimPairs, tmp.cheese, sizeof(kCheeseSpriteAnimPairs));
            SetFileModId("misc/player_tile_info", modId);
        } else {
            LogModMiscError(modId, "misc/player_tile_info.lua", path, err);
        }
    }

    /* Character select palettes */
    for (int i = 0; i < 6; i++) {
        if (i < 5) {
            snprintf(key, sizeof(key), "misc/char_select_pal_%d", i);
        } else {
            snprintf(key, sizeof(key), "misc/char_select_locked");
        }
        path = ModAsset_FilePath(key, &modId);
        if (path != NULL) {
            size_t sz = 0;
            u8 *data = AssetFiles_ReadFile(path, &sz);
            u16 cols[16];
            int got = (data != NULL) ? AssetFiles_ParsePalReason(data, sz, cols, 16, err, sizeof(err)) : -1;
            if (data == NULL) snprintf(err, sizeof(err), "cannot be read");
            free(data);
            if (got == 16) {
                if (i < 5) {
                    memcpy(kCharSelectCharacterPalettes[i], cols, sizeof(cols));
                } else {
                    memcpy(kCharSelectLockedPalette, cols, sizeof(cols));
                }
                SetFileModId(key, modId);
            } else {
                if (got >= 0) snprintf(err, sizeof(err), "%d colours; expected 16", got);
                LogModMiscError(modId, key, path, err);
            }
        }
    }
}

void MiscStore_Shutdown(void)
{
    MiscStore_Reset();
    for (int i = 0; i < MISC_STORE_DEMO_COUNT; i++) {
        free(sVanillaDemos[i].frames);
        sVanillaDemos[i].frames = NULL;
        sVanillaDemos[i].frameCount = 0;
        kDemoPlayRecordings[i] = NULL;
    }
    for (int i = 0; i < MISC_STORE_SPECIAL_STAGE_COUNT; i++) {
        free(sVanillaCourses[i].objects);
        sVanillaCourses[i].objects = NULL;
        sVanillaCourses[i].objectCount = 0;
        kSpecialStageObjectTables[i] = NULL;
    }
    if (sFileIndexReady) {
        NameIndex_Free(&sFileIndex);
        sFileIndexReady = FALSE;
    }
    free(sFiles);
    sFiles = NULL;
    sFileCount = 0;
    sFileCap = 0;
    sInitialized = FALSE;
}

size_t MiscStore_GetDemoSize(int zoneIndex)
{
    if (zoneIndex < 0 || zoneIndex >= MISC_STORE_DEMO_COUNT) {
        return 0;
    }
    const DemoBuf *b = (sModDemos[zoneIndex].frames != NULL) ? &sModDemos[zoneIndex] : &sVanillaDemos[zoneIndex];
    return b->frameCount * sizeof(u16);
}

/* ======================== sa3.assets Inspection API ======================== */

int MiscStore_FileCount(void) { return sFileCount; }

const char *MiscStore_FilePath(int index)
{
    return (index >= 0 && index < sFileCount) ? sFiles[index].path : NULL;
}

int MiscStore_Find(const char *path)
{
    char key[128];
    if (!sFileIndexReady || path == NULL || path[0] == '\0' || strlen(path) >= sizeof(key)) {
        return -1;
    }
    StripExtension(path, key, sizeof(key));
    return NameIndex_Get(&sFileIndex, key, FileKeyAt, NULL);
}

bool32 MiscStore_Get(int index, MiscFileInfo *out)
{
    if (index < 0 || index >= sFileCount || out == NULL) {
        return FALSE;
    }
    const MiscFileEntry *f = &sFiles[index];
    memset(out, 0, sizeof(*out));
    out->kind = f->kind;
    out->path = f->path;
    out->modId = (f->modId[0] != '\0') ? f->modId : NULL;

    switch (f->kind) {
        case MISC_FILE_DEBUG_ASCII:
            out->byteSize = sizeof(kLinkDebugAsciiGlyphs);
            return TRUE;
        case MISC_FILE_DEMO: {
            const DemoBuf *b = (sModDemos[f->subIdx].frames != NULL) ? &sModDemos[f->subIdx] : &sVanillaDemos[f->subIdx];
            out->frameCount = (u32)b->frameCount;
            out->byteSize = (u32)(b->frameCount * sizeof(u16));
            return TRUE;
        }
        case MISC_FILE_SPECIAL_STAGE_COURSE: {
            const SpCourseBuf *c = (sModCourses[f->subIdx].objects != NULL) ? &sModCourses[f->subIdx] : &sVanillaCourses[f->subIdx];
            out->objectCount = (u32)c->objectCount;
            out->byteSize = (u32)(c->objectCount * sizeof(MiscSpStageObj));
            return TRUE;
        }
        case MISC_FILE_SPECIAL_STAGE_HUD:
            out->byteSize = sizeof(SpHudBuf);
            return TRUE;
        case MISC_FILE_BONUS_CAPSULE:
            out->byteSize = sizeof(BonusCapsuleBuf);
            return TRUE;
        case MISC_FILE_PLAYER_TILE_INFO:
            out->byteSize = sizeof(PlayerTileInfoBuf);
            return TRUE;
        case MISC_FILE_CHAR_SELECT_PAL:
            out->colors = (f->subIdx < 5) ? kCharSelectCharacterPalettes[f->subIdx] : kCharSelectLockedPalette;
            out->colorCount = 16;
            out->byteSize = 16 * sizeof(u16);
            return TRUE;
    }
    return FALSE;
}
