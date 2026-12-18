/*
 * The tilemap & background store (Phase 3T Step T3, plan/spec/assets.md).
 * Strictly OS-agnostic C99 (ZERO OS or SDL headers).
 */
#include <ctype.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "global.h"
#include "core.h"
#include "tilemap.h"
#include "platform/shared/asset_files.h"
#include "platform/shared/grow_list.h"
#include "platform/shared/json_lite.h"
#include "platform/shared/lua_data.h"
#include "platform/shared/mod_events.h"
#include "platform/shared/mod_loader.h"
#include "platform/shared/platform_paths.h"
#include "platform/shared/tilemap_store.h"

/* ======================== Engine Symbols in RAM ======================== */

const TilemapAsset *kTilemapRegistry[TILEMAP_STORE_COUNT] __attribute__((aligned(4)));

TerrainCollisionData CollHeader_zone_1_act_hub_fg __attribute__((aligned(4)));
TerrainCollisionData kStageCollisionZone1Act1 __attribute__((aligned(4)));
TerrainCollisionData kStageCollisionZone1Act2 __attribute__((aligned(4)));
TerrainCollisionData CollHeader_zone_1_act_3_fg __attribute__((aligned(4)));
TerrainCollisionData CollHeader_zone_1_act_special_fg __attribute__((aligned(4)));
TerrainCollisionData CollHeader_zone_1_act_bonus_capsule_fg __attribute__((aligned(4)));
TerrainCollisionData CollHeader_zone_1_act_bonus_enemy_fg __attribute__((aligned(4)));
TerrainCollisionData CollHeader_zone_2_act_hub_fg __attribute__((aligned(4)));
TerrainCollisionData kStageCollisionZone2Act1 __attribute__((aligned(4)));
TerrainCollisionData kStageCollisionZone2Act2 __attribute__((aligned(4)));
TerrainCollisionData CollHeader_zone_2_act_3_fg __attribute__((aligned(4)));
TerrainCollisionData CollHeader_zone_2_act_special_fg __attribute__((aligned(4)));
TerrainCollisionData CollHeader_zone_2_act_bonus_enemy_fg __attribute__((aligned(4)));
TerrainCollisionData CollHeader_zone_3_act_hub_fg __attribute__((aligned(4)));
TerrainCollisionData kStageCollisionZone3Act1 __attribute__((aligned(4)));
TerrainCollisionData kStageCollisionZone3Act2 __attribute__((aligned(4)));
TerrainCollisionData CollHeader_zone_3_act_3_fg __attribute__((aligned(4)));
TerrainCollisionData CollHeader_zone_3_act_bonus_enemy_fg __attribute__((aligned(4)));
TerrainCollisionData CollHeader_zone_4_act_hub_fg __attribute__((aligned(4)));
TerrainCollisionData kStageCollisionZone4Act1 __attribute__((aligned(4)));
TerrainCollisionData kStageCollisionZone4Act2 __attribute__((aligned(4)));
TerrainCollisionData CollHeader_zone_4_act_3_fg __attribute__((aligned(4)));
TerrainCollisionData CollHeader_zone_4_act_bonus_enemy_fg __attribute__((aligned(4)));
TerrainCollisionData CollHeader_zone_5_act_hub_fg __attribute__((aligned(4)));
TerrainCollisionData kStageCollisionZone5Act1 __attribute__((aligned(4)));
TerrainCollisionData kStageCollisionZone5Act2 __attribute__((aligned(4)));
TerrainCollisionData CollHeader_zone_5_act_3_fg __attribute__((aligned(4)));
TerrainCollisionData CollHeader_zone_5_act_bonus_enemy_fg __attribute__((aligned(4)));
TerrainCollisionData CollHeader_zone_6_act_hub_fg __attribute__((aligned(4)));
TerrainCollisionData kStageCollisionZone6Act1 __attribute__((aligned(4)));
TerrainCollisionData kStageCollisionZone6Act2 __attribute__((aligned(4)));
TerrainCollisionData CollHeader_zone_6_act_3_fg __attribute__((aligned(4)));
TerrainCollisionData CollHeader_zone_6_act_bonus_enemy_fg __attribute__((aligned(4)));
TerrainCollisionData CollHeader_zone_7_act_hub_fg __attribute__((aligned(4)));
TerrainCollisionData kStageCollisionZone7Act1 __attribute__((aligned(4)));
TerrainCollisionData kStageCollisionZone7Act2 __attribute__((aligned(4)));
TerrainCollisionData CollHeader_zone_7_act_3_fg __attribute__((aligned(4)));
TerrainCollisionData CollHeader_zone_7_act_bonus_enemy_fg __attribute__((aligned(4)));
TerrainCollisionData CollHeader_zone_final_act_altar_emerald_fg __attribute__((aligned(4)));
TerrainCollisionData CollHeader_zone_final_act_nonaggression_fg __attribute__((aligned(4)));
TerrainCollisionData kStageCollisionZone1ActBoss __attribute__((aligned(4)));
TerrainCollisionData kStageCollisionZone2ActBoss __attribute__((aligned(4)));
TerrainCollisionData kStageCollisionZone3ActBoss __attribute__((aligned(4)));
TerrainCollisionData kStageCollisionZone4ActBoss __attribute__((aligned(4)));
TerrainCollisionData kStageCollisionZone5ActBoss __attribute__((aligned(4)));
TerrainCollisionData kStageCollisionZone6ActBoss __attribute__((aligned(4)));
TerrainCollisionData kStageCollisionZone7ActBoss __attribute__((aligned(4)));
TerrainCollisionData kStageCollisionSinglePak __attribute__((aligned(4)));

u16 kCreditsPaletteSetBFirst[256] __attribute__((aligned(4)));
u16 kCreditsPaletteSetBSecond[256] __attribute__((aligned(4)));
u16 kCreditsPaletteSetAFirst[256] __attribute__((aligned(4)));
u16 kCreditsPaletteSetASecond[256] __attribute__((aligned(4)));
u16 kIntroTilemapPalette[256] __attribute__((aligned(4)));
u16 kOpeningCharacterPalettes[256] __attribute__((aligned(4)));

u16 kGbPlayerLogoTilemap[0x280] __attribute__((aligned(4)));

struct StageMapHeader kSinglePakVsLobbyTilemapSlot0 __attribute__((aligned(4)));
struct StageMapHeader kSinglePakVsLobbyTilemapSlot1 __attribute__((aligned(4)));
TilemapAsset kSinglePakVsLobbyTilemapSlot2 __attribute__((aligned(4)));

typedef struct {
    const char *name;
    TerrainCollisionData *ptr;
} CollSymbol;

static const CollSymbol kCollSymbols[] = {
    { "CollHeader_zone_1_act_hub_fg", &CollHeader_zone_1_act_hub_fg },
    { "CollHeader_zone_1_act_1_fg", &kStageCollisionZone1Act1 },
    { "CollHeader_zone_1_act_2_fg", &kStageCollisionZone1Act2 },
    { "CollHeader_zone_1_act_3_fg", &CollHeader_zone_1_act_3_fg },
    { "CollHeader_zone_1_act_special_fg", &CollHeader_zone_1_act_special_fg },
    { "CollHeader_zone_1_act_bonus_capsule_fg", &CollHeader_zone_1_act_bonus_capsule_fg },
    { "CollHeader_zone_1_act_bonus_enemy_fg", &CollHeader_zone_1_act_bonus_enemy_fg },
    { "CollHeader_zone_2_act_hub_fg", &CollHeader_zone_2_act_hub_fg },
    { "CollHeader_zone_2_act_1_fg", &kStageCollisionZone2Act1 },
    { "CollHeader_zone_2_act_2_fg", &kStageCollisionZone2Act2 },
    { "CollHeader_zone_2_act_3_fg", &CollHeader_zone_2_act_3_fg },
    { "CollHeader_zone_2_act_special_fg", &CollHeader_zone_2_act_special_fg },
    { "CollHeader_zone_2_act_bonus_enemy_fg", &CollHeader_zone_2_act_bonus_enemy_fg },
    { "CollHeader_zone_3_act_hub_fg", &CollHeader_zone_3_act_hub_fg },
    { "CollHeader_zone_3_act_1_fg", &kStageCollisionZone3Act1 },
    { "CollHeader_zone_3_act_2_fg", &kStageCollisionZone3Act2 },
    { "CollHeader_zone_3_act_3_fg", &CollHeader_zone_3_act_3_fg },
    { "CollHeader_zone_3_act_bonus_enemy_fg", &CollHeader_zone_3_act_bonus_enemy_fg },
    { "CollHeader_zone_4_act_hub_fg", &CollHeader_zone_4_act_hub_fg },
    { "CollHeader_zone_4_act_1_fg", &kStageCollisionZone4Act1 },
    { "CollHeader_zone_4_act_2_fg", &kStageCollisionZone4Act2 },
    { "CollHeader_zone_4_act_3_fg", &CollHeader_zone_4_act_3_fg },
    { "CollHeader_zone_4_act_bonus_enemy_fg", &CollHeader_zone_4_act_bonus_enemy_fg },
    { "CollHeader_zone_5_act_hub_fg", &CollHeader_zone_5_act_hub_fg },
    { "CollHeader_zone_5_act_1_fg", &kStageCollisionZone5Act1 },
    { "CollHeader_zone_5_act_2_fg", &kStageCollisionZone5Act2 },
    { "CollHeader_zone_5_act_3_fg", &CollHeader_zone_5_act_3_fg },
    { "CollHeader_zone_5_act_bonus_enemy_fg", &CollHeader_zone_5_act_bonus_enemy_fg },
    { "CollHeader_zone_6_act_hub_fg", &CollHeader_zone_6_act_hub_fg },
    { "CollHeader_zone_6_act_1_fg", &kStageCollisionZone6Act1 },
    { "CollHeader_zone_6_act_2_fg", &kStageCollisionZone6Act2 },
    { "CollHeader_zone_6_act_3_fg", &CollHeader_zone_6_act_3_fg },
    { "CollHeader_zone_6_act_bonus_enemy_fg", &CollHeader_zone_6_act_bonus_enemy_fg },
    { "CollHeader_zone_7_act_hub_fg", &CollHeader_zone_7_act_hub_fg },
    { "CollHeader_zone_7_act_1_fg", &kStageCollisionZone7Act1 },
    { "CollHeader_zone_7_act_2_fg", &kStageCollisionZone7Act2 },
    { "CollHeader_zone_7_act_3_fg", &CollHeader_zone_7_act_3_fg },
    { "CollHeader_zone_7_act_bonus_enemy_fg", &CollHeader_zone_7_act_bonus_enemy_fg },
    { "CollHeader_zone_final_act_altar_emerald_fg", &CollHeader_zone_final_act_altar_emerald_fg },
    { "CollHeader_zone_final_act_nonaggression_fg", &CollHeader_zone_final_act_nonaggression_fg },
    { "CollHeader_zone_1_act_boss_fg", &kStageCollisionZone1ActBoss },
    { "CollHeader_zone_2_act_boss_fg", &kStageCollisionZone2ActBoss },
    { "CollHeader_zone_3_act_boss_fg", &kStageCollisionZone3ActBoss },
    { "CollHeader_zone_4_act_boss_fg", &kStageCollisionZone4ActBoss },
    { "CollHeader_zone_5_act_boss_fg", &kStageCollisionZone5ActBoss },
    { "CollHeader_zone_6_act_boss_fg", &kStageCollisionZone6ActBoss },
    { "CollHeader_zone_7_act_boss_fg", &kStageCollisionZone7ActBoss },
    { "CollHeader_85D8C64_fg", &kStageCollisionSinglePak },
};

typedef struct {
    const char *name;
    u16 *ptr;
} PalAliasSymbol;

static const PalAliasSymbol kPalAliases[] = {
    { "Palette_unknown_307", kCreditsPaletteSetBFirst },
    { "Palette_unknown_308", kCreditsPaletteSetBSecond },
    { "Palette_unknown_318", kCreditsPaletteSetAFirst },
    { "Palette_unknown_319", kCreditsPaletteSetASecond },
    { "Palette_unknown_354", kIntroTilemapPalette },
    { "Palette_unknown_424", kOpeningCharacterPalettes },
};

static TerrainCollisionData *FindCollSymbol(const char *name)
{
    if (name == NULL || name[0] == '\0') {
        return NULL;
    }
    for (size_t i = 0; i < ARRAY_COUNT(kCollSymbols); i++) {
        if (strcmp(kCollSymbols[i].name, name) == 0) {
            return kCollSymbols[i].ptr;
        }
    }
    return NULL;
}

static u16 *FindPalAlias(const char *name)
{
    if (name == NULL || name[0] == '\0') {
        return NULL;
    }
    for (size_t i = 0; i < ARRAY_COUNT(kPalAliases); i++) {
        if (strcmp(kPalAliases[i].name, name) == 0) {
            return kPalAliases[i].ptr;
        }
    }
    return NULL;
}

/* ======================== Internal Data Structures ======================== */

#define MAX_SLOTS_PER_ENTRY 16

typedef struct {
    char name[96];
    char collName[96];
    u16 fg0Slots[MAX_SLOTS_PER_ENTRY];
    int fg0SlotCount;
    u16 fg1Slots[MAX_SLOTS_PER_ENTRY];
    int fg1SlotCount;
    bool8 singlepak;
    bool8 loadedOk;

    /* Engine headers (pointers stay stable across resets) */
    struct StageMapHeader fg0;
    struct StageMapHeader fg1;
    TerrainCollisionData *collTarget;

    /* Metadata from map.tmj */
    u16 xTiles, yTiles;
    u16 mapWidth, mapHeight;
    u32 tilesSize;
    u32 totalTilesBytes;
    u16 animTileSize;
    u8 animFrameCount;
    u8 animDelay;
    u16 palOffset, palLength;
    u16 levelX, levelY;
    u32 pxWidth, pxHeight;
    size_t chunkElemCount;

    /* Vanilla buffers */
    u8 *vTiles;
    u16 vPalette[256];
    u16 *vMetatiles;
    u16 *vFg0;
    u16 *vFg1;
    s8 *vHeightmaps;
    u8 *vRotations;
    u16 *vFlags;

    /* Mod override buffers (NULL when vanilla) */
    u8 *mTiles;
    u16 *mPalette;
    u16 *mMetatiles;
    u16 *mFg0;
    u16 *mFg1;
    s8 *mHeightmaps;
    u8 *mRotations;
    u16 *mFlags;
    u16 mMapWidth, mMapHeight;
    u16 mLevelX, mLevelY;
    u32 mPxWidth, mPxHeight;
} StageEntry;

typedef struct {
    char name[96];
    u16 slots[MAX_SLOTS_PER_ENTRY];
    int slotCount;
    bool8 singlepak;
    bool8 loadedOk;

    /* Engine header + active picture (pointers stay stable across resets) */
    TilemapAsset header;
    BgPicture activePic;

    /* Metadata */
    u16 xTiles, yTiles;
    u16 palOffset, palLength;

    /* Vanilla buffers */
    BgPicture vPic;
    u16 vPalette[256];

    /* Mod override buffers */
    u8 *mFrames[BG_PICTURE_MAX_FRAMES];
    u16 mFrameW[BG_PICTURE_MAX_FRAMES];
    u16 mFrameH[BG_PICTURE_MAX_FRAMES];
    u16 *mPalette;
    bool8 hasModMeta;
    u8 mNoWrapX;
    u8 mNoWrapY;
    u8 mScaleMode;
    bool8 mHasScrollScale;
    u16 mWrapWidth;
    u16 mWrapHeight;
    f32 mScrollScaleX;
    f32 mScrollScaleY;
    bool8 mHasAnimDelay;
    u8 mAnimDelay;
} BgEntry;

typedef struct {
    char name[96];
    char palAliasName[64];
    u16 slots[MAX_SLOTS_PER_ENTRY];
    int slotCount;
    s8 singlepakUi; /* 0..4 for kSinglePakVsLobbyTilemaps[4..8], -1 otherwise */
    bool8 gbPlayer;
    bool8 loadedOk;

    /* Engine header */
    TilemapAsset header;
    u16 *palAliasTarget;

    /* Metadata */
    u16 xTiles, yTiles;
    bool8 isAffine;
    u8 bpp;
    u32 tilesSize;
    u32 totalTilesBytes;
    u16 animTileSize;
    u8 animFrameCount;
    u8 animDelay;
    u16 palOffset, palLength;
    size_t mapBytes;

    /* Vanilla buffers */
    u8 *vTiles;
    u16 vPalette[256];
    void *vMap; /* u16* for text/gbPlayer, u8* for affine */

    /* Mod override buffers */
    u8 *mTiles;
    u16 *mPalette;
    void *mMap;
    u16 mXTiles, mYTiles;
} TilemapEntry;

typedef struct {
    char path[160];
    char key[160];
    TilemapFileKind kind;
    int ownerIdx;
    int subIdx; /* frame index for BG_PICTURE, or 1 for anim.png */
    char modId[128];
} TilemapFileEntry;

static StageEntry *sStages = NULL;
static int sStageCount = 0;

static BgEntry *sBgs = NULL;
static int sBgCount = 0;

static TilemapEntry *sTilemaps = NULL;
static int sTilemapCount = 0;

static const BgPicture *sSlotPicture[TILEMAP_STORE_COUNT];
static const BgPicture *sSinglePakPicture = NULL;
static const TilemapAsset *sSinglePakUi[5];

static TilemapFileEntry *sFiles = NULL;
static int sFileCount = 0;
static int sFileCap = 0;
static NameIndex sFileIndex;
static bool8 sFileIndexReady = FALSE;
static bool8 sInitialized = FALSE;

BgPictureRuntimeOpts gBgLayerRuntimeOpts[4];

void TilemapStore_ResetBgLayerRuntimeOpts(void) { memset(gBgLayerRuntimeOpts, 0, sizeof(gBgLayerRuntimeOpts)); }

static bool32 ParseBgLayerMeta(const JsonValue *meta, u8 *noWrapX, u8 *noWrapY, u8 *scaleMode, bool8 *hasScrollScale, u16 *wrapWidth,
                               u16 *wrapHeight, f32 *scrollScaleX, f32 *scrollScaleY, char *reason, size_t reasonSize)
{
    const JsonValue *v;

    v = Json_Get(meta, "wrap_x");
    if (v != NULL) {
        if (v->type != JSON_BOOL) {
            snprintf(reason, reasonSize, "layer.lua: wrap_x must be a boolean");
            return FALSE;
        }
        *noWrapX = v->boolVal ? 0 : 1;
    }

    v = Json_Get(meta, "wrap_y");
    if (v != NULL) {
        if (v->type != JSON_BOOL) {
            snprintf(reason, reasonSize, "layer.lua: wrap_y must be a boolean");
            return FALSE;
        }
        *noWrapY = v->boolVal ? 0 : 1;
    }

    v = Json_Get(meta, "wrap_width");
    if (v != NULL) {
        if (v->type != JSON_NUMBER || v->numVal < 0.0 || v->numVal > 65535.0) {
            snprintf(reason, reasonSize, "layer.lua: wrap_width must be 0..65535");
            return FALSE;
        }
        *wrapWidth = (u16)v->numVal;
    }

    v = Json_Get(meta, "wrap_height");
    if (v != NULL) {
        if (v->type != JSON_NUMBER || v->numVal < 0.0 || v->numVal > 65535.0) {
            snprintf(reason, reasonSize, "layer.lua: wrap_height must be 0..65535");
            return FALSE;
        }
        *wrapHeight = (u16)v->numVal;
    }

    v = Json_Get(meta, "scale_mode");
    if (v != NULL) {
        if (v->type != JSON_STRING || v->strVal == NULL) {
            snprintf(reason, reasonSize, "layer.lua: scale_mode must be a string");
            return FALSE;
        }
        if (strcmp(v->strVal, "gba_stretch") == 0) {
            *scaleMode = BG_SCALE_GBA_STRETCH;
        } else if (strcmp(v->strVal, "native") == 0 || strcmp(v->strVal, "pixel_1x") == 0) {
            *scaleMode = BG_SCALE_NATIVE;
        } else {
            snprintf(reason, reasonSize, "layer.lua: invalid scale_mode '%s'", v->strVal);
            return FALSE;
        }
    }

    v = Json_Get(meta, "scroll_scale_x");
    if (v != NULL) {
        if (v->type != JSON_NUMBER) {
            snprintf(reason, reasonSize, "layer.lua: scroll_scale_x must be a number");
            return FALSE;
        }
        *hasScrollScale = TRUE;
        *scrollScaleX = (f32)v->numVal;
    }

    v = Json_Get(meta, "scroll_scale_y");
    if (v != NULL) {
        if (v->type != JSON_NUMBER) {
            snprintf(reason, reasonSize, "layer.lua: scroll_scale_y must be a number");
            return FALSE;
        }
        *hasScrollScale = TRUE;
        *scrollScaleY = (f32)v->numVal;
    }

    return TRUE;
}

/* ======================== Fast Streaming .tmj Parser ======================== */

typedef struct {
    const char *p;
    const char *end;
} JScan;

static void JSkipWs(JScan *s)
{
    while (s->p < s->end) {
        unsigned char c = (unsigned char)*s->p;
        if (c == ' ' || c == '\t' || c == '\n' || c == '\r') {
            s->p++;
        } else {
            break;
        }
    }
}

static bool32 JParseString(JScan *s, char *out, size_t outSize)
{
    size_t n = 0;
    JSkipWs(s);
    if (s->p >= s->end || *s->p != '"') {
        return FALSE;
    }
    s->p++;
    while (s->p < s->end && *s->p != '"') {
        char c = *s->p++;
        if (c == '\\' && s->p < s->end) {
            char esc = *s->p++;
            switch (esc) {
                case 'n': c = '\n'; break;
                case 'r': c = '\r'; break;
                case 't': c = '\t'; break;
                default: c = esc; break;
            }
        }
        if (out != NULL && n + 1 < outSize) {
            out[n++] = c;
        }
    }
    if (s->p >= s->end || *s->p != '"') {
        return FALSE;
    }
    s->p++;
    if (out != NULL && outSize > 0) {
        out[n] = '\0';
    }
    return TRUE;
}

static bool32 JParseInt64(JScan *s, s64 *out)
{
    bool32 neg = FALSE;
    u64 acc = 0;
    bool32 any = FALSE;
    JSkipWs(s);
    if (s->p < s->end && *s->p == '-') {
        neg = TRUE;
        s->p++;
    }
    while (s->p < s->end && *s->p >= '0' && *s->p <= '9') {
        acc = acc * 10u + (u64)(*s->p - '0');
        s->p++;
        any = TRUE;
    }
    if (!any) {
        return FALSE;
    }
    /* Skip optional fractional/exponent part if present */
    if (s->p < s->end && *s->p == '.') {
        s->p++;
        while (s->p < s->end && *s->p >= '0' && *s->p <= '9') {
            s->p++;
        }
    }
    if (s->p < s->end && (*s->p == 'e' || *s->p == 'E')) {
        s->p++;
        if (s->p < s->end && (*s->p == '+' || *s->p == '-')) {
            s->p++;
        }
        while (s->p < s->end && *s->p >= '0' && *s->p <= '9') {
            s->p++;
        }
    }
    *out = neg ? -(s64)acc : (s64)acc;
    return TRUE;
}

static bool32 JParseBool(JScan *s, bool8 *out)
{
    JSkipWs(s);
    if (s->end - s->p >= 4 && memcmp(s->p, "true", 4) == 0) {
        s->p += 4;
        *out = TRUE;
        return TRUE;
    }
    if (s->end - s->p >= 5 && memcmp(s->p, "false", 5) == 0) {
        s->p += 5;
        *out = FALSE;
        return TRUE;
    }
    return FALSE;
}

static bool32 JSkipValue(JScan *s, int depth)
{
    if (depth > 64) {
        return FALSE;
    }
    JSkipWs(s);
    if (s->p >= s->end) {
        return FALSE;
    }
    char c = *s->p;
    if (c == '"') {
        return JParseString(s, NULL, 0);
    }
    if (c == '{') {
        s->p++;
        JSkipWs(s);
        if (s->p < s->end && *s->p == '}') {
            s->p++;
            return TRUE;
        }
        for (;;) {
            if (!JParseString(s, NULL, 0)) {
                return FALSE;
            }
            JSkipWs(s);
            if (s->p >= s->end || *s->p != ':') {
                return FALSE;
            }
            s->p++;
            if (!JSkipValue(s, depth + 1)) {
                return FALSE;
            }
            JSkipWs(s);
            if (s->p >= s->end) {
                return FALSE;
            }
            if (*s->p == ',') {
                s->p++;
                continue;
            }
            if (*s->p == '}') {
                s->p++;
                return TRUE;
            }
            return FALSE;
        }
    }
    if (c == '[') {
        s->p++;
        JSkipWs(s);
        if (s->p < s->end && *s->p == ']') {
            s->p++;
            return TRUE;
        }
        for (;;) {
            if (!JSkipValue(s, depth + 1)) {
                return FALSE;
            }
            JSkipWs(s);
            if (s->p >= s->end) {
                return FALSE;
            }
            if (*s->p == ',') {
                s->p++;
                continue;
            }
            if (*s->p == ']') {
                s->p++;
                return TRUE;
            }
            return FALSE;
        }
    }
    if (c == 't' && s->end - s->p >= 4 && memcmp(s->p, "true", 4) == 0) {
        s->p += 4;
        return TRUE;
    }
    if (c == 'f' && s->end - s->p >= 5 && memcmp(s->p, "false", 5) == 0) {
        s->p += 5;
        return TRUE;
    }
    if (c == 'n' && s->end - s->p >= 4 && memcmp(s->p, "null", 4) == 0) {
        s->p += 4;
        return TRUE;
    }
    {
        s64 dummy;
        return JParseInt64(s, &dummy);
    }
}

/* Parse a JSON array of integers directly into a contiguous buffer (elemBytes: 1, 2, or 4; isSigned for 1-byte s8). */
static bool32 JParseIntArray(JScan *s, void **outPtr, size_t *outCount, size_t elemBytes)
{
    size_t cap = 64, count = 0;
    u8 *buf = NULL;
    JSkipWs(s);
    if (s->p >= s->end || *s->p != '[') {
        return FALSE;
    }
    s->p++;
    JSkipWs(s);
    if (s->p < s->end && *s->p == ']') {
        s->p++;
        *outPtr = NULL;
        *outCount = 0;
        return TRUE;
    }
    buf = (u8 *)malloc(cap * elemBytes);
    if (buf == NULL) {
        return FALSE;
    }
    for (;;) {
        s64 v = 0;
        if (!JParseInt64(s, &v)) {
            free(buf);
            return FALSE;
        }
        if (count == cap) {
            size_t newCap = cap * 2;
            u8 *nb = (u8 *)realloc(buf, newCap * elemBytes);
            if (nb == NULL) {
                free(buf);
                return FALSE;
            }
            buf = nb;
            cap = newCap;
        }
        if (elemBytes == 1) {
            buf[count] = (u8)v;
        } else if (elemBytes == 2) {
            ((u16 *)buf)[count] = (u16)v;
        } else {
            ((u32 *)buf)[count] = (u32)v;
        }
        count++;
        JSkipWs(s);
        if (s->p >= s->end) {
            free(buf);
            return FALSE;
        }
        if (*s->p == ',') {
            s->p++;
            continue;
        }
        if (*s->p == ']') {
            s->p++;
            if (count < cap) {
                u8 *shrunk = (u8 *)realloc(buf, count * elemBytes);
                if (shrunk != NULL) {
                    buf = shrunk;
                }
            }
            *outPtr = buf;
            *outCount = count;
            return TRUE;
        }
        free(buf);
        return FALSE;
    }
}

typedef struct {
    u16 width, height;
    /* sa3 metadata */
    u16 xTiles, yTiles;
    u16 mapWidth, mapHeight;
    u32 tilesSize;
    u16 animTileSize;
    u8 animFrameCount;
    u8 animDelay;
    u16 palOffset, palLength;
    bool8 affine;
    u8 bpp;

    /* Tilemap layer data */
    u32 *layerData;
    size_t layerDataCount;
    u8 *palrows;
    size_t palrowsCount;

    /* Stage data */
    u16 *fg0;
    size_t fg0Count;
    u16 *fg1;
    size_t fg1Count;
    u32 *chunkGids;
    size_t chunkGidsCount;
    u8 *chunkPalrows;
    size_t chunkPalrowsCount;

    /* Collision data */
    u16 levelX, levelY;
    u32 pxWidth, pxHeight;
    s8 *heightmaps;
    size_t heightmapsCount;
    u8 *rotations;
    size_t rotationsCount;
    u16 *flags;
    size_t flagsCount;
} ParsedTmj;

static void FreeParsedTmj(ParsedTmj *t)
{
    free(t->layerData);
    free(t->palrows);
    free(t->fg0);
    free(t->fg1);
    free(t->chunkGids);
    free(t->chunkPalrows);
    free(t->heightmaps);
    free(t->rotations);
    free(t->flags);
    memset(t, 0, sizeof(*t));
}

static bool32 ParseCollisionObj(JScan *s, ParsedTmj *out)
{
    JSkipWs(s);
    if (s->p >= s->end || *s->p != '{') {
        return FALSE;
    }
    s->p++;
    JSkipWs(s);
    if (s->p < s->end && *s->p == '}') {
        s->p++;
        return TRUE;
    }
    for (;;) {
        char key[64];
        if (!JParseString(s, key, sizeof(key))) {
            return FALSE;
        }
        JSkipWs(s);
        if (s->p >= s->end || *s->p != ':') {
            return FALSE;
        }
        s->p++;
        if (strcmp(key, "levelX") == 0) {
            s64 v;
            if (!JParseInt64(s, &v)) return FALSE;
            out->levelX = (u16)v;
        } else if (strcmp(key, "levelY") == 0) {
            s64 v;
            if (!JParseInt64(s, &v)) return FALSE;
            out->levelY = (u16)v;
        } else if (strcmp(key, "pxWidth") == 0) {
            s64 v;
            if (!JParseInt64(s, &v)) return FALSE;
            out->pxWidth = (u32)v;
        } else if (strcmp(key, "pxHeight") == 0) {
            s64 v;
            if (!JParseInt64(s, &v)) return FALSE;
            out->pxHeight = (u32)v;
        } else if (strcmp(key, "heightmaps") == 0) {
            void *ptr = NULL;
            if (!JParseIntArray(s, &ptr, &out->heightmapsCount, 1)) return FALSE;
            free(out->heightmaps);
            out->heightmaps = (s8 *)ptr;
        } else if (strcmp(key, "rotations") == 0) {
            void *ptr = NULL;
            if (!JParseIntArray(s, &ptr, &out->rotationsCount, 1)) return FALSE;
            free(out->rotations);
            out->rotations = (u8 *)ptr;
        } else if (strcmp(key, "flags") == 0) {
            void *ptr = NULL;
            if (!JParseIntArray(s, &ptr, &out->flagsCount, 2)) return FALSE;
            free(out->flags);
            out->flags = (u16 *)ptr;
        } else {
            if (!JSkipValue(s, 0)) return FALSE;
        }
        JSkipWs(s);
        if (s->p >= s->end) return FALSE;
        if (*s->p == ',') { s->p++; continue; }
        if (*s->p == '}') { s->p++; return TRUE; }
        return FALSE;
    }
}

static bool32 ParseSa3Obj(JScan *s, ParsedTmj *out)
{
    JSkipWs(s);
    if (s->p >= s->end || *s->p != '{') {
        return FALSE;
    }
    s->p++;
    JSkipWs(s);
    if (s->p < s->end && *s->p == '}') {
        s->p++;
        return TRUE;
    }
    for (;;) {
        char key[64];
        if (!JParseString(s, key, sizeof(key))) {
            return FALSE;
        }
        JSkipWs(s);
        if (s->p >= s->end || *s->p != ':') {
            return FALSE;
        }
        s->p++;
        if (strcmp(key, "xTiles") == 0) {
            s64 v; if (!JParseInt64(s, &v)) return FALSE; out->xTiles = (u16)v;
        } else if (strcmp(key, "yTiles") == 0) {
            s64 v; if (!JParseInt64(s, &v)) return FALSE; out->yTiles = (u16)v;
        } else if (strcmp(key, "mapWidth") == 0) {
            s64 v; if (!JParseInt64(s, &v)) return FALSE; out->mapWidth = (u16)v;
        } else if (strcmp(key, "mapHeight") == 0) {
            s64 v; if (!JParseInt64(s, &v)) return FALSE; out->mapHeight = (u16)v;
        } else if (strcmp(key, "tilesSize") == 0) {
            s64 v; if (!JParseInt64(s, &v)) return FALSE; out->tilesSize = (u32)v;
        } else if (strcmp(key, "animTileSize") == 0) {
            s64 v; if (!JParseInt64(s, &v)) return FALSE; out->animTileSize = (u16)v;
        } else if (strcmp(key, "animFrameCount") == 0) {
            s64 v; if (!JParseInt64(s, &v)) return FALSE; out->animFrameCount = (u8)v;
        } else if (strcmp(key, "animDelay") == 0) {
            s64 v; if (!JParseInt64(s, &v)) return FALSE; out->animDelay = (u8)v;
        } else if (strcmp(key, "palOffset") == 0) {
            s64 v; if (!JParseInt64(s, &v)) return FALSE; out->palOffset = (u16)v;
        } else if (strcmp(key, "palLength") == 0) {
            s64 v; if (!JParseInt64(s, &v)) return FALSE; out->palLength = (u16)v;
        } else if (strcmp(key, "affine") == 0) {
            if (!JParseBool(s, &out->affine)) return FALSE;
        } else if (strcmp(key, "bpp") == 0) {
            s64 v; if (!JParseInt64(s, &v)) return FALSE; out->bpp = (u8)v;
        } else if (strcmp(key, "palrows") == 0) {
            void *ptr = NULL;
            if (!JParseIntArray(s, &ptr, &out->palrowsCount, 1)) return FALSE;
            free(out->palrows);
            out->palrows = (u8 *)ptr;
        } else if (strcmp(key, "fg0") == 0) {
            void *ptr = NULL;
            if (!JParseIntArray(s, &ptr, &out->fg0Count, 2)) return FALSE;
            free(out->fg0);
            out->fg0 = (u16 *)ptr;
        } else if (strcmp(key, "fg1") == 0) {
            void *ptr = NULL;
            if (!JParseIntArray(s, &ptr, &out->fg1Count, 2)) return FALSE;
            free(out->fg1);
            out->fg1 = (u16 *)ptr;
        } else if (strcmp(key, "chunk_gids") == 0) {
            void *ptr = NULL;
            if (!JParseIntArray(s, &ptr, &out->chunkGidsCount, 4)) return FALSE;
            free(out->chunkGids);
            out->chunkGids = (u32 *)ptr;
        } else if (strcmp(key, "chunk_palrows") == 0) {
            void *ptr = NULL;
            if (!JParseIntArray(s, &ptr, &out->chunkPalrowsCount, 1)) return FALSE;
            free(out->chunkPalrows);
            out->chunkPalrows = (u8 *)ptr;
        } else if (strcmp(key, "collision") == 0) {
            if (!ParseCollisionObj(s, out)) return FALSE;
        } else {
            if (!JSkipValue(s, 0)) return FALSE;
        }
        JSkipWs(s);
        if (s->p >= s->end) return FALSE;
        if (*s->p == ',') { s->p++; continue; }
        if (*s->p == '}') { s->p++; return TRUE; }
        return FALSE;
    }
}

static bool32 ParseLayersArray(JScan *s, ParsedTmj *out)
{
    JSkipWs(s);
    if (s->p >= s->end || *s->p != '[') return FALSE;
    s->p++;
    JSkipWs(s);
    if (s->p < s->end && *s->p == ']') { s->p++; return TRUE; }
    for (;;) {
        JSkipWs(s);
        if (s->p >= s->end || *s->p != '{') return FALSE;
        s->p++;
        JSkipWs(s);
        if (s->p < s->end && *s->p == '}') {
            s->p++;
        } else {
            for (;;) {
                char key[64];
                if (!JParseString(s, key, sizeof(key))) return FALSE;
                JSkipWs(s);
                if (s->p >= s->end || *s->p != ':') return FALSE;
                s->p++;
                if (strcmp(key, "data") == 0 && out->layerData == NULL) {
                    void *ptr = NULL;
                    if (!JParseIntArray(s, &ptr, &out->layerDataCount, 4)) return FALSE;
                    out->layerData = (u32 *)ptr;
                } else {
                    if (!JSkipValue(s, 0)) return FALSE;
                }
                JSkipWs(s);
                if (s->p >= s->end) return FALSE;
                if (*s->p == ',') { s->p++; continue; }
                if (*s->p == '}') { s->p++; break; }
                return FALSE;
            }
        }
        JSkipWs(s);
        if (s->p >= s->end) return FALSE;
        if (*s->p == ',') { s->p++; continue; }
        if (*s->p == ']') { s->p++; return TRUE; }
        return FALSE;
    }
}

static bool32 ParseTmjBuffer(const u8 *data, size_t size, ParsedTmj *out)
{
    JScan scan;
    memset(out, 0, sizeof(*out));
    out->bpp = 4;
    scan.p = (const char *)data;
    scan.end = (const char *)data + size;
    JSkipWs(&scan);
    if (scan.p >= scan.end || *scan.p != '{') {
        return FALSE;
    }
    scan.p++;
    JSkipWs(&scan);
    if (scan.p < scan.end && *scan.p == '}') {
        return TRUE;
    }
    for (;;) {
        char key[64];
        if (!JParseString(&scan, key, sizeof(key))) {
            FreeParsedTmj(out);
            return FALSE;
        }
        JSkipWs(&scan);
        if (scan.p >= scan.end || *scan.p != ':') {
            FreeParsedTmj(out);
            return FALSE;
        }
        scan.p++;
        if (strcmp(key, "width") == 0) {
            s64 v; if (!JParseInt64(&scan, &v)) { FreeParsedTmj(out); return FALSE; }
            out->width = (u16)v;
        } else if (strcmp(key, "height") == 0) {
            s64 v; if (!JParseInt64(&scan, &v)) { FreeParsedTmj(out); return FALSE; }
            out->height = (u16)v;
        } else if (strcmp(key, "layers") == 0) {
            if (!ParseLayersArray(&scan, out)) { FreeParsedTmj(out); return FALSE; }
        } else if (strcmp(key, "sa3") == 0) {
            if (!ParseSa3Obj(&scan, out)) { FreeParsedTmj(out); return FALSE; }
        } else {
            if (!JSkipValue(&scan, 0)) { FreeParsedTmj(out); return FALSE; }
        }
        JSkipWs(&scan);
        if (scan.p >= scan.end) { FreeParsedTmj(out); return FALSE; }
        if (*scan.p == ',') { scan.p++; continue; }
        if (*scan.p == '}') { return TRUE; }
        FreeParsedTmj(out);
        return FALSE;
    }
}

static inline u16 PackGbaTileEntry(u32 gid, u8 palRow)
{
    u32 raw = gid & 0x1FFFFFFFu;
    u16 tileIdx = (raw > 0) ? (u16)((raw - 1u) & 0x03FFu) : 0u;
    u16 hflip = (gid & 0x80000000u) ? 0x0400u : 0u;
    u16 vflip = (gid & 0x40000000u) ? 0x0800u : 0u;
    u16 pal = (u16)((palRow & 0x0Fu) << 12);
    return (u16)(tileIdx | hflip | vflip | pal);
}

/* ======================== PNG Decoding Helpers ======================== */

/* Convert an RGBA AssetPicture (at most 256 colours including transparent) to 8-bit indices. */
static bool32 QuantizeRgbaExact(const AssetPicture *pic, const u16 *refPal, int refPalCount, u8 *outIdx, char *reason, size_t reasonSize)
{
    u16 pal[256];
    int used = 1;
    size_t count = (size_t)pic->width * (size_t)pic->height;
    memset(pal, 0, sizeof(pal));

    if (refPal != NULL && refPalCount > 0) {
        int n = (refPalCount > 256) ? 256 : refPalCount;
        memcpy(pal, refPal, (size_t)n * sizeof(u16));
        used = n;
    }

    for (size_t i = 0; i < count; i++) {
        u32 rgba = pic->rgba[i];
        u8 a = (u8)((rgba >> 24) & 0xFFu);
        if (a < 128) {
            outIdx[i] = 0;
            continue;
        }
        u16 c = (u16)(((rgba & 0xFFu) >> 3) | (((rgba >> 8) & 0xFFu) >> 3 << 5) | (((rgba >> 16) & 0xFFu) >> 3 << 10));
        int found = -1;
        for (int k = 1; k < used; k++) {
            if (pal[k] == c) {
                found = k;
                break;
            }
        }
        if (found < 0) {
            if (used >= 256) {
                snprintf(reason, reasonSize, "RGBA PNG has more than 256 colours");
                return FALSE;
            }
            found = used++;
            pal[found] = c;
        }
        outIdx[i] = (u8)found;
    }
    return TRUE;
}

static bool32 DecodeTilesPngReason(const u8 *pngData, size_t pngSize, int bpp, u32 expectedBytes, const u16 *refPal, int refPalCount,
                                   u8 *outTiles, char *reason, size_t reasonSize)
{
    AssetPicture pic;
    u8 *tempIdx = NULL;
    const u8 *idxPixels;
    u32 tileBytes = (bpp == 8) ? 64u : 32u;
    u32 tileCount = expectedBytes / tileBytes;
    u32 tilesPerRow, totalSlots;

    if (!AssetFiles_DecodePicture(pngData, pngSize, &pic, reason, reasonSize)) {
        return FALSE;
    }
    if (pic.width == 0 || pic.height == 0 || (pic.width % 8) != 0 || (pic.height % 8) != 0) {
        snprintf(reason, reasonSize, "tileset PNG %ux%u is not a multiple of 8", (unsigned)pic.width, (unsigned)pic.height);
        AssetFiles_FreePicture(&pic);
        return FALSE;
    }
    tilesPerRow = pic.width / 8u;
    totalSlots = tilesPerRow * (pic.height / 8u);
    if (totalSlots < tileCount) {
        snprintf(reason, reasonSize, "tileset PNG has %u tiles, need %u", (unsigned)totalSlots, (unsigned)tileCount);
        AssetFiles_FreePicture(&pic);
        return FALSE;
    }
    if (pic.pixels != NULL) {
        idxPixels = pic.pixels;
    } else {
        tempIdx = (u8 *)malloc((size_t)pic.width * (size_t)pic.height);
        if (tempIdx == NULL) {
            snprintf(reason, reasonSize, "out of memory");
            AssetFiles_FreePicture(&pic);
            return FALSE;
        }
        if (!QuantizeRgbaExact(&pic, refPal, refPalCount, tempIdx, reason, reasonSize)) {
            free(tempIdx);
            AssetFiles_FreePicture(&pic);
            return FALSE;
        }
        idxPixels = tempIdx;
    }

    for (u32 t = 0; t < tileCount; t++) {
        u32 tx = t % tilesPerRow;
        u32 ty = t / tilesPerRow;
        u8 *dst = outTiles + (size_t)t * tileBytes;
        for (u32 y = 0; y < 8; y++) {
            const u8 *row = idxPixels + ((size_t)ty * 8u + y) * pic.width + (size_t)tx * 8u;
            if (bpp == 8) {
                memcpy(dst + y * 8u, row, 8u);
            } else {
                for (u32 x = 0; x < 8; x += 2) {
                    dst[y * 4u + x / 2u] = (u8)((row[x] & 0x0Fu) | ((row[x + 1] & 0x0Fu) << 4));
                }
            }
        }
    }

    free(tempIdx);
    AssetFiles_FreePicture(&pic);
    return TRUE;
}

static bool32 DecodeBgPicturePngReason(const u8 *pngData, size_t pngSize, const u16 *refPal, int refPalCount, u8 **outPixels, u16 *outW,
                                       u16 *outH, char *reason, size_t reasonSize)
{
    AssetPicture pic;
    u8 *pixels;
    size_t count;

    if (!AssetFiles_DecodePicture(pngData, pngSize, &pic, reason, reasonSize)) {
        return FALSE;
    }
    if (pic.width > 4096 || pic.height > 4096) {
        snprintf(reason, reasonSize, "BG picture %ux%u too large", (unsigned)pic.width, (unsigned)pic.height);
        AssetFiles_FreePicture(&pic);
        return FALSE;
    }
    count = (size_t)pic.width * (size_t)pic.height;
    pixels = (u8 *)malloc(count);
    if (pixels == NULL) {
        snprintf(reason, reasonSize, "out of memory");
        AssetFiles_FreePicture(&pic);
        return FALSE;
    }
    if (pic.pixels != NULL) {
        memcpy(pixels, pic.pixels, count);
    } else {
        if (!QuantizeRgbaExact(&pic, refPal, refPalCount, pixels, reason, reasonSize)) {
            free(pixels);
            AssetFiles_FreePicture(&pic);
            return FALSE;
        }
    }
    *outPixels = pixels;
    *outW = (u16)pic.width;
    *outH = (u16)pic.height;
    AssetFiles_FreePicture(&pic);
    return TRUE;
}

/* ======================== File Registry Helpers ======================== */

static void StripExtension(const char *path, char *key, size_t keySize)
{
    const char *dot = strrchr(path, '.');
    const char *slash = strrchr(path, '/');
    if (dot != NULL && (slash == NULL || dot > slash)) {
        size_t len = (size_t)(dot - path);
        if (len >= keySize) {
            len = keySize - 1;
        }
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

static void RegisterFile(const char *path, TilemapFileKind kind, int ownerIdx, int subIdx)
{
    if (sFileCount >= sFileCap) {
        int newCap = (sFileCap == 0) ? 512 : sFileCap * 2;
        TilemapFileEntry *nf = (TilemapFileEntry *)realloc(sFiles, (size_t)newCap * sizeof(TilemapFileEntry));
        if (nf == NULL) {
            return;
        }
        sFiles = nf;
        sFileCap = newCap;
    }
    TilemapFileEntry *e = &sFiles[sFileCount];
    memset(e, 0, sizeof(*e));
    snprintf(e->path, sizeof(e->path), "%s", path);
    StripExtension(path, e->key, sizeof(e->key));
    e->kind = kind;
    e->ownerIdx = ownerIdx;
    e->subIdx = subIdx;
    NameIndex_Put(&sFileIndex, e->key, (u32)sFileCount, FileKeyAt, NULL);
    sFileCount++;
}

static void SetFileModId(const char *key, const char *modId)
{
    if (!sFileIndexReady || key == NULL) {
        return;
    }
    s32 idx = NameIndex_Get(&sFileIndex, key, FileKeyAt, NULL);
    if (idx >= 0 && idx < sFileCount) {
        snprintf(sFiles[idx].modId, sizeof(sFiles[idx].modId), "%s", (modId != NULL) ? modId : "");
    }
}

/* ======================== Vanilla Loaders (Parallel Workers) ======================== */

static bool32 LoadStageVanilla(StageEntry *st)
{
    char relPath[256], reason[256];
    size_t sz = 0;
    u8 *buf;
    ParsedTmj tmj;

    snprintf(relPath, sizeof(relPath), "stages/%s/map.tmj", st->name);
    buf = AssetFiles_Read(relPath, &sz);
    if (buf == NULL) {
        fprintf(stderr, "[TILEMAPS] %s: missing\n", relPath);
        return FALSE;
    }
    if (!ParseTmjBuffer(buf, sz, &tmj)) {
        free(buf);
        fprintf(stderr, "[TILEMAPS] %s: invalid TMJ JSON\n", relPath);
        return FALSE;
    }
    free(buf);

    st->xTiles = tmj.xTiles ? tmj.xTiles : 12;
    st->yTiles = tmj.yTiles ? tmj.yTiles : 12;
    st->mapWidth = tmj.mapWidth;
    st->mapHeight = tmj.mapHeight;
    st->tilesSize = tmj.tilesSize;
    st->animTileSize = tmj.animTileSize;
    st->animFrameCount = tmj.animFrameCount;
    st->animDelay = tmj.animDelay;
    st->palOffset = tmj.palOffset;
    st->palLength = tmj.palLength;
    st->levelX = tmj.levelX;
    st->levelY = tmj.levelY;
    st->pxWidth = tmj.pxWidth;
    st->pxHeight = tmj.pxHeight;

    /* Reconstruct metatiles u16[] from chunk_gids + chunk_palrows */
    st->chunkElemCount = tmj.chunkGidsCount;
    if (tmj.chunkGidsCount > 0) {
        st->vMetatiles = (u16 *)malloc(tmj.chunkGidsCount * sizeof(u16));
        if (st->vMetatiles == NULL) {
            FreeParsedTmj(&tmj);
            return FALSE;
        }
        for (size_t i = 0; i < tmj.chunkGidsCount; i++) {
            u8 pr = (i < tmj.chunkPalrowsCount) ? tmj.chunkPalrows[i] : 0;
            st->vMetatiles[i] = PackGbaTileEntry(tmj.chunkGids[i], pr);
        }
    }

    /* Take ownership of fg0, fg1, heightmaps, rotations, flags */
    st->vFg0 = tmj.fg0; tmj.fg0 = NULL;
    st->vFg1 = tmj.fg1; tmj.fg1 = NULL;
    st->vHeightmaps = tmj.heightmaps; tmj.heightmaps = NULL;
    st->vRotations = tmj.rotations; tmj.rotations = NULL;
    st->vFlags = tmj.flags; tmj.flags = NULL;
    FreeParsedTmj(&tmj);

    /* Palette */
    if (st->palLength > 0) {
        snprintf(relPath, sizeof(relPath), "stages/%s/palette.pal", st->name);
        int got = AssetFiles_ReadPal(relPath, st->vPalette, 256);
        if (got < 0) {
            return FALSE;
        }
    }

    /* Tiles (+ optional anim.png) */
    {
        u32 animBytes = (st->animFrameCount > 1 && st->animTileSize > 0) ? (u32)(st->animFrameCount - 1) * (u32)st->animTileSize : 0u;
        st->totalTilesBytes = st->tilesSize + animBytes;
        if (st->totalTilesBytes > 0) {
            st->vTiles = (u8 *)calloc(1, st->totalTilesBytes);
            if (st->vTiles == NULL) {
                return FALSE;
            }
            if (st->tilesSize > 0) {
                snprintf(relPath, sizeof(relPath), "stages/%s/tiles.png", st->name);
                buf = AssetFiles_Read(relPath, &sz);
                if (buf == NULL) {
                    fprintf(stderr, "[TILEMAPS] %s: missing\n", relPath);
                    return FALSE;
                }
                if (!DecodeTilesPngReason(buf, sz, 4, st->tilesSize, st->vPalette, st->palLength, st->vTiles, reason, sizeof(reason))) {
                    free(buf);
                    fprintf(stderr, "[TILEMAPS] %s: %s\n", relPath, reason);
                    return FALSE;
                }
                free(buf);
            }
            if (animBytes > 0) {
                snprintf(relPath, sizeof(relPath), "stages/%s/anim.png", st->name);
                buf = AssetFiles_Read(relPath, &sz);
                if (buf == NULL) {
                    fprintf(stderr, "[TILEMAPS] %s: missing\n", relPath);
                    return FALSE;
                }
                if (!DecodeTilesPngReason(buf, sz, 4, animBytes, st->vPalette, st->palLength, st->vTiles + st->tilesSize, reason,
                                          sizeof(reason))) {
                    free(buf);
                    fprintf(stderr, "[TILEMAPS] %s: %s\n", relPath, reason);
                    return FALSE;
                }
                free(buf);
            }
        }
    }

    st->loadedOk = TRUE;
    return TRUE;
}

static bool32 LoadBgVanilla(BgEntry *bg)
{
    char relPath[256], fullPath[1400], err[256], reason[256];
    JsonValue *meta;
    int frames;

    snprintf(relPath, sizeof(relPath), "backgrounds/%s/layer.lua", bg->name);
    if (!AssetFiles_Locate(relPath, fullPath, sizeof(fullPath))) {
        fprintf(stderr, "[TILEMAPS] %s: missing\n", relPath);
        return FALSE;
    }
    meta = LuaData_ParseFile(fullPath, err, sizeof(err));
    if (meta == NULL) {
        fprintf(stderr, "[TILEMAPS] %s: %s\n", relPath, err);
        return FALSE;
    }

    bg->vPic.width = (u16)Json_GetInt(meta, "width", 256);
    bg->vPic.height = (u16)Json_GetInt(meta, "height", 256);
    bg->xTiles = (u16)Json_GetInt(meta, "x_tiles", bg->vPic.width / 8);
    bg->yTiles = (u16)Json_GetInt(meta, "y_tiles", bg->vPic.height / 8);
    frames = Json_GetInt(meta, "frames", 1);
    if (frames < 1) frames = 1;
    if (frames > BG_PICTURE_MAX_FRAMES) frames = BG_PICTURE_MAX_FRAMES;
    bg->vPic.frameCount = (u8)frames;
    bg->vPic.animDelay = (u8)Json_GetInt(meta, "anim_delay", 0);
    bg->palOffset = (u16)Json_GetInt(meta, "pal_offset", 0);
    bg->palLength = (u16)Json_GetInt(meta, "pal_length", 256);
    bg->vPic.noWrapX = 0;
    bg->vPic.noWrapY = 0;
    bg->vPic.scaleMode = BG_SCALE_GBA_STRETCH;
    bg->vPic.hasScrollScale = FALSE;
    bg->vPic.wrapWidth = 0;
    bg->vPic.wrapHeight = 0;
    bg->vPic.scrollScaleX = 1.0f;
    bg->vPic.scrollScaleY = 1.0f;
    if (!ParseBgLayerMeta(meta, &bg->vPic.noWrapX, &bg->vPic.noWrapY, &bg->vPic.scaleMode, &bg->vPic.hasScrollScale,
                          &bg->vPic.wrapWidth, &bg->vPic.wrapHeight, &bg->vPic.scrollScaleX, &bg->vPic.scrollScaleY, reason,
                          sizeof(reason))) {
        Json_Free(meta);
        fprintf(stderr, "[TILEMAPS] %s: %s\n", relPath, reason);
        return FALSE;
    }
    Json_Free(meta);

    if (bg->palLength > 0) {
        snprintf(relPath, sizeof(relPath), "backgrounds/%s/palette.pal", bg->name);
        if (AssetFiles_ReadPal(relPath, bg->vPalette, 256) < 0) {
            return FALSE;
        }
    }

    for (int f = 0; f < frames; f++) {
        size_t sz = 0;
        u8 *buf;
        u16 w = 0, h = 0;
        if (frames == 1) {
            snprintf(relPath, sizeof(relPath), "backgrounds/%s/layer.png", bg->name);
        } else {
            snprintf(relPath, sizeof(relPath), "backgrounds/%s/frame_%d.png", bg->name, f);
        }
        buf = AssetFiles_Read(relPath, &sz);
        if (buf == NULL) {
            fprintf(stderr, "[TILEMAPS] %s: missing\n", relPath);
            return FALSE;
        }
        if (!DecodeBgPicturePngReason(buf, sz, bg->vPalette, bg->palLength, &bg->vPic.frames[f], &w, &h, reason, sizeof(reason))) {
            free(buf);
            fprintf(stderr, "[TILEMAPS] %s: %s\n", relPath, reason);
            return FALSE;
        }
        free(buf);
        if (f == 0) {
            bg->vPic.width = w;
            bg->vPic.height = h;
        }
    }

    bg->loadedOk = TRUE;
    return TRUE;
}

static bool32 LoadTilemapVanilla(TilemapEntry *tm)
{
    char relPath[256], reason[256];
    size_t sz = 0;
    u8 *buf;
    ParsedTmj tmj;

    snprintf(relPath, sizeof(relPath), "tilemaps/%s/map.tmj", tm->name);
    buf = AssetFiles_Read(relPath, &sz);
    if (buf == NULL) {
        fprintf(stderr, "[TILEMAPS] %s: missing\n", relPath);
        return FALSE;
    }
    if (!ParseTmjBuffer(buf, sz, &tmj)) {
        free(buf);
        fprintf(stderr, "[TILEMAPS] %s: invalid TMJ JSON\n", relPath);
        return FALSE;
    }
    free(buf);

    tm->xTiles = tmj.width ? tmj.width : tmj.xTiles;
    tm->yTiles = tmj.height ? tmj.height : tmj.yTiles;
    tm->isAffine = tmj.affine;
    tm->bpp = (tmj.bpp == 8) ? 8 : 4;
    tm->tilesSize = tmj.tilesSize;
    tm->animTileSize = tmj.animTileSize;
    tm->animFrameCount = tmj.animFrameCount;
    tm->animDelay = tmj.animDelay;
    tm->palOffset = tmj.palOffset;
    tm->palLength = tmj.palLength;

    /* Reconstruct map data */
    if (tmj.layerDataCount > 0) {
        if (tm->isAffine) {
            u8 *m = (u8 *)malloc(tmj.layerDataCount);
            if (m == NULL) {
                FreeParsedTmj(&tmj);
                return FALSE;
            }
            for (size_t i = 0; i < tmj.layerDataCount; i++) {
                u32 g = tmj.layerData[i];
                m[i] = (g > 0) ? (u8)((g - 1u) & 0xFFu) : 0u;
            }
            tm->vMap = m;
            tm->mapBytes = tmj.layerDataCount;
        } else {
            u16 *m = (u16 *)malloc(tmj.layerDataCount * sizeof(u16));
            if (m == NULL) {
                FreeParsedTmj(&tmj);
                return FALSE;
            }
            for (size_t i = 0; i < tmj.layerDataCount; i++) {
                u8 pr = (i < tmj.palrowsCount) ? tmj.palrows[i] : 0;
                m[i] = PackGbaTileEntry(tmj.layerData[i], pr);
            }
            tm->vMap = m;
            tm->mapBytes = tmj.layerDataCount * sizeof(u16);
        }
    }
    FreeParsedTmj(&tmj);

    if (!tm->gbPlayer) {
        if (tm->palLength > 0) {
            snprintf(relPath, sizeof(relPath), "tilemaps/%s/palette.pal", tm->name);
            if (AssetFiles_ReadPal(relPath, tm->vPalette, 256) < 0) {
                return FALSE;
            }
        }
        u32 animBytes = (tm->animFrameCount > 1 && tm->animTileSize > 0) ? (u32)(tm->animFrameCount - 1) * (u32)tm->animTileSize : 0u;
        tm->totalTilesBytes = tm->tilesSize + animBytes;
        if (tm->totalTilesBytes > 0) {
            tm->vTiles = (u8 *)calloc(1, tm->totalTilesBytes);
            if (tm->vTiles == NULL) {
                return FALSE;
            }
            if (tm->tilesSize > 0) {
                snprintf(relPath, sizeof(relPath), "tilemaps/%s/tiles.png", tm->name);
                buf = AssetFiles_Read(relPath, &sz);
                if (buf == NULL) {
                    fprintf(stderr, "[TILEMAPS] %s: missing\n", relPath);
                    return FALSE;
                }
                if (!DecodeTilesPngReason(buf, sz, tm->bpp, tm->tilesSize, tm->vPalette, tm->palLength, tm->vTiles, reason,
                                          sizeof(reason))) {
                    free(buf);
                    fprintf(stderr, "[TILEMAPS] %s: %s\n", relPath, reason);
                    return FALSE;
                }
                free(buf);
            }
            if (animBytes > 0) {
                snprintf(relPath, sizeof(relPath), "tilemaps/%s/anim.png", tm->name);
                buf = AssetFiles_Read(relPath, &sz);
                if (buf == NULL) {
                    fprintf(stderr, "[TILEMAPS] %s: missing\n", relPath);
                    return FALSE;
                }
                if (!DecodeTilesPngReason(buf, sz, tm->bpp, animBytes, tm->vPalette, tm->palLength, tm->vTiles + tm->tilesSize, reason,
                                          sizeof(reason))) {
                    free(buf);
                    fprintf(stderr, "[TILEMAPS] %s: %s\n", relPath, reason);
                    return FALSE;
                }
                free(buf);
            }
        }
    }

    tm->loadedOk = TRUE;
    return TRUE;
}

static void LoadAllWorker(u32 index, void *user)
{
    (void)user;
    if ((int)index < sStageCount) {
        LoadStageVanilla(&sStages[index]);
    } else if ((int)index < sStageCount + sBgCount) {
        LoadBgVanilla(&sBgs[(int)index - sStageCount]);
    } else {
        LoadTilemapVanilla(&sTilemaps[(int)index - sStageCount - sBgCount]);
    }
}

/* ======================== Sync Active Pointers ======================== */

static void SyncStagePointers(StageEntry *st)
{
    const u8 *tiles = (st->mTiles != NULL) ? st->mTiles : st->vTiles;
    const u16 *pal = (st->mPalette != NULL) ? st->mPalette : st->vPalette;
    const u16 *meta = (st->mMetatiles != NULL) ? st->mMetatiles : st->vMetatiles;
    const u16 *fg0 = (st->mFg0 != NULL) ? st->mFg0 : st->vFg0;
    const u16 *fg1 = (st->mFg1 != NULL) ? st->mFg1 : st->vFg1;
    const s8 *hm = (st->mHeightmaps != NULL) ? st->mHeightmaps : st->vHeightmaps;
    const u8 *rot = (st->mRotations != NULL) ? st->mRotations : st->vRotations;
    const u16 *fl = (st->mFlags != NULL) ? st->mFlags : st->vFlags;
    u16 mw = (st->mFg0 != NULL) ? st->mMapWidth : st->mapWidth;
    u16 mh = (st->mFg0 != NULL) ? st->mMapHeight : st->mapHeight;
    u16 lx = (st->mHeightmaps != NULL) ? st->mLevelX : st->levelX;
    u16 ly = (st->mHeightmaps != NULL) ? st->mLevelY : st->levelY;
    u32 pw = (st->mHeightmaps != NULL) ? st->mPxWidth : st->pxWidth;
    u32 ph = (st->mHeightmaps != NULL) ? st->mPxHeight : st->pxHeight;

    st->fg0.baseTilemap.widthTiles = st->xTiles;
    st->fg0.baseTilemap.heightTiles = st->yTiles;
    st->fg0.baseTilemap.animFrameBytes = st->animTileSize;
    st->fg0.baseTilemap.animFrames = st->animFrameCount;
    st->fg0.baseTilemap.animDelay = st->animDelay;
    st->fg0.baseTilemap.tiles = tiles;
    st->fg0.baseTilemap.tileBytes = st->tilesSize;
    st->fg0.baseTilemap.paletteSrc = pal;
    st->fg0.baseTilemap.paletteStart = st->palOffset;
    st->fg0.baseTilemap.paletteCount = st->palLength;
    st->fg0.baseTilemap.mapEntries = meta;
    st->fg0.metatileGrid = fg0;
    st->fg0.widthMetatiles = mw;
    st->fg0.heightMetatiles = mh;

    st->fg1 = st->fg0;
    st->fg1.metatileGrid = fg1;

    if (st->singlepak) {
        kSinglePakVsLobbyTilemapSlot0 = st->fg0;
        kSinglePakVsLobbyTilemapSlot1 = st->fg1;
    }

    if (st->collTarget != NULL) {
        st->collTarget->heightProfiles = hm;
        st->collTarget->tileAngles = rot;
        st->collTarget->blockDefs = meta;
        st->collTarget->layerMaps[0] = fg0;
        st->collTarget->layerMaps[1] = fg1;
        st->collTarget->flags = fl;
        st->collTarget->mapColumns = lx;
        st->collTarget->mapRows = ly;
        st->collTarget->widthPx = pw;
        st->collTarget->heightPx = ph;
    }
}

static void SyncBgPointers(BgEntry *bg)
{
    const u16 *pal = (bg->mPalette != NULL) ? bg->mPalette : bg->vPalette;

    bg->header.widthTiles = (bg->mFrames[0] != NULL) ? (u16)((bg->mFrameW[0] + 7u) / 8u) : bg->xTiles;
    bg->header.heightTiles = (bg->mFrames[0] != NULL) ? (u16)((bg->mFrameH[0] + 7u) / 8u) : bg->yTiles;
    bg->header.animFrameBytes = 0;
    bg->header.animFrames = bg->vPic.frameCount;
    bg->header.animDelay = bg->mHasAnimDelay ? bg->mAnimDelay : bg->vPic.animDelay;
    bg->header.tiles = NULL;
    bg->header.tileBytes = 0;
    bg->header.paletteSrc = pal;
    bg->header.paletteStart = bg->palOffset;
    bg->header.paletteCount = bg->palLength;
    bg->header.mapEntries = NULL;

    bg->activePic.frameCount = bg->vPic.frameCount;
    bg->activePic.animDelay = bg->header.animDelay;
    bg->activePic.width = bg->vPic.width;
    bg->activePic.height = bg->vPic.height;
    bg->activePic.noWrapX = bg->hasModMeta ? bg->mNoWrapX : bg->vPic.noWrapX;
    bg->activePic.noWrapY = bg->hasModMeta ? bg->mNoWrapY : bg->vPic.noWrapY;
    bg->activePic.scaleMode = bg->hasModMeta ? bg->mScaleMode : bg->vPic.scaleMode;
    bg->activePic.hasScrollScale = bg->hasModMeta ? bg->mHasScrollScale : bg->vPic.hasScrollScale;
    bg->activePic.wrapWidth = bg->hasModMeta ? bg->mWrapWidth : bg->vPic.wrapWidth;
    bg->activePic.wrapHeight = bg->hasModMeta ? bg->mWrapHeight : bg->vPic.wrapHeight;
    bg->activePic.scrollScaleX = bg->hasModMeta ? bg->mScrollScaleX : bg->vPic.scrollScaleX;
    bg->activePic.scrollScaleY = bg->hasModMeta ? bg->mScrollScaleY : bg->vPic.scrollScaleY;
    for (int f = 0; f < bg->vPic.frameCount; f++) {
        if (bg->mFrames[f] != NULL) {
            bg->activePic.frames[f] = bg->mFrames[f];
            if (f == 0) {
                bg->activePic.width = bg->mFrameW[f];
                bg->activePic.height = bg->mFrameH[f];
            }
        } else {
            bg->activePic.frames[f] = bg->vPic.frames[f];
        }
    }

    if (bg->singlepak) {
        kSinglePakVsLobbyTilemapSlot2 = bg->header;
    }
}

static void SyncTilemapPointers(TilemapEntry *tm)
{
    const u8 *tiles = (tm->mTiles != NULL) ? tm->mTiles : tm->vTiles;
    const u16 *pal = (tm->mPalette != NULL) ? tm->mPalette : tm->vPalette;
    const void *map = (tm->mMap != NULL) ? tm->mMap : tm->vMap;

    if (tm->gbPlayer) {
        if (map != NULL) {
            size_t copyBytes = (tm->mapBytes < sizeof(kGbPlayerLogoTilemap)) ? tm->mapBytes : sizeof(kGbPlayerLogoTilemap);
            memcpy(kGbPlayerLogoTilemap, map, copyBytes);
        }
        return;
    }

    tm->header.widthTiles = (tm->mMap != NULL && tm->mXTiles > 0) ? tm->mXTiles : tm->xTiles;
    tm->header.heightTiles = (tm->mMap != NULL && tm->mYTiles > 0) ? tm->mYTiles : tm->yTiles;
    tm->header.animFrameBytes = tm->animTileSize;
    tm->header.animFrames = tm->animFrameCount;
    tm->header.animDelay = tm->animDelay;
    tm->header.tiles = tiles;
    tm->header.tileBytes = tm->tilesSize;
    tm->header.paletteSrc = pal;
    tm->header.paletteStart = tm->palOffset;
    tm->header.paletteCount = tm->palLength;
    tm->header.mapEntries = (const u16 *)map;

    if (tm->palAliasTarget != NULL) {
        memcpy(tm->palAliasTarget, pal, 256 * sizeof(u16));
    }
}

/* ======================== Index Parsing ======================== */

static int ParseSlotList(const JsonValue *arr, u16 *out, int maxSlots)
{
    int n = 0;
    if (arr == NULL || arr->type != JSON_ARRAY) {
        return 0;
    }
    for (size_t i = 0; i < arr->count && n < maxSlots; i++) {
        if (arr->items[i] != NULL && arr->items[i]->type == JSON_NUMBER) {
            int s = (int)arr->items[i]->numVal;
            if (s >= 0 && s < TILEMAP_STORE_COUNT) {
                out[n++] = (u16)s;
            }
        }
    }
    return n;
}

/* ======================== Public Lifecycle API ======================== */

bool32 TilemapStore_Init(void)
{
    char fullPath[1400], err[256];
    JsonValue *root, *stagesArr, *bgsArr, *tmsArr;
    u32 totalItems;

    if (sInitialized) {
        return TRUE;
    }
    TilemapStore_ResetBgLayerRuntimeOpts();

    if (!AssetFiles_Locate("tilemaps/index.lua", fullPath, sizeof(fullPath))) {
        fprintf(stderr, "[TILEMAPS] tilemaps/index.lua: missing\n");
        return FALSE;
    }
    root = LuaData_ParseFile(fullPath, err, sizeof(err));
    if (root == NULL) {
        fprintf(stderr, "[TILEMAPS] tilemaps/index.lua: %s\n", err);
        return FALSE;
    }

    stagesArr = Json_Get(root, "stages");
    bgsArr = Json_Get(root, "backgrounds");
    tmsArr = Json_Get(root, "tilemaps");
    if (stagesArr == NULL || stagesArr->type != JSON_ARRAY || bgsArr == NULL || bgsArr->type != JSON_ARRAY || tmsArr == NULL
        || tmsArr->type != JSON_ARRAY) {
        fprintf(stderr, "[TILEMAPS] tilemaps/index.lua: missing stages/backgrounds/tilemaps tables\n");
        Json_Free(root);
        return FALSE;
    }

    sStageCount = (int)stagesArr->count;
    sBgCount = (int)bgsArr->count;
    sTilemapCount = (int)tmsArr->count;

    sStages = (StageEntry *)calloc((size_t)(sStageCount > 0 ? sStageCount : 1), sizeof(StageEntry));
    sBgs = (BgEntry *)calloc((size_t)(sBgCount > 0 ? sBgCount : 1), sizeof(BgEntry));
    sTilemaps = (TilemapEntry *)calloc((size_t)(sTilemapCount > 0 ? sTilemapCount : 1), sizeof(TilemapEntry));
    if (sStages == NULL || sBgs == NULL || sTilemaps == NULL) {
        Json_Free(root);
        TilemapStore_Shutdown();
        return FALSE;
    }

    for (int i = 0; i < sStageCount; i++) {
        const JsonValue *item = stagesArr->items[i];
        StageEntry *st = &sStages[i];
        snprintf(st->name, sizeof(st->name), "%s", Json_GetString(item, "name", ""));
        snprintf(st->collName, sizeof(st->collName), "%s", Json_GetString(item, "coll", ""));
        st->fg0SlotCount = ParseSlotList(Json_Get(item, "fg0_slots"), st->fg0Slots, MAX_SLOTS_PER_ENTRY);
        st->fg1SlotCount = ParseSlotList(Json_Get(item, "fg1_slots"), st->fg1Slots, MAX_SLOTS_PER_ENTRY);
        st->singlepak = Json_GetBool(item, "singlepak", FALSE);
        st->collTarget = FindCollSymbol(st->collName);
    }

    for (int i = 0; i < sBgCount; i++) {
        const JsonValue *item = bgsArr->items[i];
        BgEntry *bg = &sBgs[i];
        snprintf(bg->name, sizeof(bg->name), "%s", Json_GetString(item, "name", ""));
        bg->slotCount = ParseSlotList(Json_Get(item, "slots"), bg->slots, MAX_SLOTS_PER_ENTRY);
        bg->singlepak = Json_GetBool(item, "singlepak", FALSE);
    }

    for (int i = 0; i < sTilemapCount; i++) {
        const JsonValue *item = tmsArr->items[i];
        TilemapEntry *tm = &sTilemaps[i];
        snprintf(tm->name, sizeof(tm->name), "%s", Json_GetString(item, "name", ""));
        snprintf(tm->palAliasName, sizeof(tm->palAliasName), "%s", Json_GetString(item, "pal_alias", ""));
        tm->slotCount = ParseSlotList(Json_Get(item, "slots"), tm->slots, MAX_SLOTS_PER_ENTRY);
        tm->singlepakUi = (s8)Json_GetInt(item, "singlepak_ui", -1);
        tm->gbPlayer = Json_GetBool(item, "gb_player", FALSE);
        tm->palAliasTarget = FindPalAlias(tm->palAliasName);
    }

    Json_Free(root);

    /* Load all stages, backgrounds, and tilemaps in parallel */
    totalItems = (u32)(sStageCount + sBgCount + sTilemapCount);
    Platform_RunParallel(totalItems, LoadAllWorker, NULL);

    for (int i = 0; i < sStageCount; i++) {
        if (!sStages[i].loadedOk) {
            TilemapStore_Shutdown();
            return FALSE;
        }
    }
    for (int i = 0; i < sBgCount; i++) {
        if (!sBgs[i].loadedOk) {
            TilemapStore_Shutdown();
            return FALSE;
        }
    }
    for (int i = 0; i < sTilemapCount; i++) {
        if (!sTilemaps[i].loadedOk) {
            TilemapStore_Shutdown();
            return FALSE;
        }
    }

    /* Wire up engine tables and file registry */
    memset((void *)kTilemapRegistry, 0, sizeof(kTilemapRegistry));
    memset(sSlotPicture, 0, sizeof(sSlotPicture));
    sSinglePakPicture = NULL;
    memset(sSinglePakUi, 0, sizeof(sSinglePakUi));

    NameIndex_Init(&sFileIndex);
    sFileIndexReady = TRUE;

    for (int i = 0; i < sStageCount; i++) {
        StageEntry *st = &sStages[i];
        char p[160];
        SyncStagePointers(st);
        for (int s = 0; s < st->fg0SlotCount; s++) {
            kTilemapRegistry[st->fg0Slots[s]] = (const TilemapAsset *)&st->fg0;
        }
        for (int s = 0; s < st->fg1SlotCount; s++) {
            kTilemapRegistry[st->fg1Slots[s]] = (const TilemapAsset *)&st->fg1;
        }
        if (st->tilesSize > 0) {
            snprintf(p, sizeof(p), "stages/%s/tiles.png", st->name);
            RegisterFile(p, TILEMAP_FILE_STAGE_TILES, i, 0);
        }
        if (st->animFrameCount > 1 && st->animTileSize > 0) {
            snprintf(p, sizeof(p), "stages/%s/anim.png", st->name);
            RegisterFile(p, TILEMAP_FILE_STAGE_TILES, i, 1);
        }
        if (st->palLength > 0) {
            snprintf(p, sizeof(p), "stages/%s/palette.pal", st->name);
            RegisterFile(p, TILEMAP_FILE_STAGE_PAL, i, 0);
        }
        snprintf(p, sizeof(p), "stages/%s/map.tmj", st->name);
        RegisterFile(p, TILEMAP_FILE_STAGE_MAP, i, 0);
    }

    for (int i = 0; i < sBgCount; i++) {
        BgEntry *bg = &sBgs[i];
        char p[160];
        SyncBgPointers(bg);
        for (int s = 0; s < bg->slotCount; s++) {
            kTilemapRegistry[bg->slots[s]] = &bg->header;
            sSlotPicture[bg->slots[s]] = &bg->activePic;
        }
        if (bg->singlepak) {
            sSinglePakPicture = &bg->activePic;
        }
        if (bg->vPic.frameCount == 1) {
            snprintf(p, sizeof(p), "backgrounds/%s/layer.png", bg->name);
            RegisterFile(p, TILEMAP_FILE_BG_PICTURE, i, 0);
        } else {
            for (int f = 0; f < bg->vPic.frameCount; f++) {
                snprintf(p, sizeof(p), "backgrounds/%s/frame_%d.png", bg->name, f);
                RegisterFile(p, TILEMAP_FILE_BG_PICTURE, i, f);
            }
        }
        if (bg->palLength > 0) {
            snprintf(p, sizeof(p), "backgrounds/%s/palette.pal", bg->name);
            RegisterFile(p, TILEMAP_FILE_BG_PAL, i, 0);
        }
    }

    for (int i = 0; i < sTilemapCount; i++) {
        TilemapEntry *tm = &sTilemaps[i];
        char p[160];
        SyncTilemapPointers(tm);
        for (int s = 0; s < tm->slotCount; s++) {
            kTilemapRegistry[tm->slots[s]] = &tm->header;
        }
        if (tm->singlepakUi >= 0 && tm->singlepakUi < 5) {
            sSinglePakUi[tm->singlepakUi] = &tm->header;
        }
        if (!tm->gbPlayer) {
            if (tm->tilesSize > 0) {
                snprintf(p, sizeof(p), "tilemaps/%s/tiles.png", tm->name);
                RegisterFile(p, TILEMAP_FILE_TILEMAP_TILES, i, 0);
            }
            if (tm->animFrameCount > 1 && tm->animTileSize > 0) {
                snprintf(p, sizeof(p), "tilemaps/%s/anim.png", tm->name);
                RegisterFile(p, TILEMAP_FILE_TILEMAP_TILES, i, 1);
            }
            if (tm->palLength > 0) {
                snprintf(p, sizeof(p), "tilemaps/%s/palette.pal", tm->name);
                RegisterFile(p, TILEMAP_FILE_TILEMAP_PAL, i, 0);
            }
        }
        snprintf(p, sizeof(p), "tilemaps/%s/map.tmj", tm->name);
        RegisterFile(p, TILEMAP_FILE_TILEMAP_MAP, i, 0);
    }

    sInitialized = TRUE;
    if (sFileCount > 0 && sFileCount < sFileCap) {
        TilemapFileEntry *shrunk = (TilemapFileEntry *)realloc(sFiles, (size_t)sFileCount * sizeof(TilemapFileEntry));
        if (shrunk != NULL) {
            sFiles = shrunk;
            sFileCap = sFileCount;
        }
    }
    return TRUE;
}

void TilemapStore_Reset(void)
{
    TilemapStore_ResetBgLayerRuntimeOpts();
    for (int i = 0; i < sStageCount; i++) {
        StageEntry *st = &sStages[i];
        free(st->mTiles); st->mTiles = NULL;
        free(st->mPalette); st->mPalette = NULL;
        free(st->mMetatiles); st->mMetatiles = NULL;
        free(st->mFg0); st->mFg0 = NULL;
        free(st->mFg1); st->mFg1 = NULL;
        free(st->mHeightmaps); st->mHeightmaps = NULL;
        free(st->mRotations); st->mRotations = NULL;
        free(st->mFlags); st->mFlags = NULL;
        SyncStagePointers(st);
    }
    for (int i = 0; i < sBgCount; i++) {
        BgEntry *bg = &sBgs[i];
        for (int f = 0; f < BG_PICTURE_MAX_FRAMES; f++) {
            free(bg->mFrames[f]);
            bg->mFrames[f] = NULL;
            bg->mFrameW[f] = 0;
            bg->mFrameH[f] = 0;
        }
        free(bg->mPalette); bg->mPalette = NULL;
        bg->hasModMeta = FALSE;
        bg->mNoWrapX = 0;
        bg->mNoWrapY = 0;
        bg->mScaleMode = BG_SCALE_GBA_STRETCH;
        bg->mHasScrollScale = FALSE;
        bg->mWrapWidth = 0;
        bg->mWrapHeight = 0;
        bg->mScrollScaleX = 1.0f;
        bg->mScrollScaleY = 1.0f;
        bg->mHasAnimDelay = FALSE;
        bg->mAnimDelay = 0;
        SyncBgPointers(bg);
    }
    for (int i = 0; i < sTilemapCount; i++) {
        TilemapEntry *tm = &sTilemaps[i];
        free(tm->mTiles); tm->mTiles = NULL;
        free(tm->mPalette); tm->mPalette = NULL;
        free(tm->mMap); tm->mMap = NULL;
        tm->mXTiles = 0;
        tm->mYTiles = 0;
        SyncTilemapPointers(tm);
    }
    for (int i = 0; i < sFileCount; i++) {
        sFiles[i].modId[0] = '\0';
    }
}

static void LogModTilemapError(const char *modId, const char *gamePath, const char *modPath, const char *reason)
{
    char msg[400];
    snprintf(msg, sizeof(msg), "%s: %s; the game's file is kept", gamePath, reason);
    fprintf(stderr, "[MOD] %s: %s (in place of %s): %s; the game's file is kept\n", (modId != NULL) ? modId : "?", modPath, gamePath,
            reason);
    ModConsole_Add(MOD_LOG_ERROR, modId, msg);
}

void TilemapStore_ApplyMods(void)
{
    if (!sInitialized) {
        return;
    }
    TilemapStore_Reset();

    /* 1. Stage overrides */
    for (int i = 0; i < sStageCount; i++) {
        StageEntry *st = &sStages[i];
        char key[160], reason[256];
        const char *modId = NULL;
        const char *path;
        bool8 changed = FALSE;

        /* palette.pal */
        if (st->palLength > 0) {
            snprintf(key, sizeof(key), "stages/%s/palette", st->name);
            path = ModAsset_FilePath(key, &modId);
            if (path != NULL) {
                size_t sz = 0;
                u8 *data = AssetFiles_ReadFile(path, &sz);
                u16 colors[256];
                memset(colors, 0, sizeof(colors));
                int got = (data != NULL) ? AssetFiles_ParsePalReason(data, sz, colors, 256, reason, sizeof(reason)) : -1;
                if (data == NULL) snprintf(reason, sizeof(reason), "cannot be read");
                free(data);
                if (got < 0) {
                    LogModTilemapError(modId, key, path, reason);
                } else {
                    st->mPalette = (u16 *)malloc(256 * sizeof(u16));
                    if (st->mPalette != NULL) {
                        memcpy(st->mPalette, st->vPalette, 256 * sizeof(u16));
                        memcpy(st->mPalette, colors, (size_t)got * sizeof(u16));
                        SetFileModId(key, modId);
                        changed = TRUE;
                    }
                }
            }
        }

        /* tiles.png & anim.png */
        if (st->totalTilesBytes > 0) {
            const u16 *refPal = (st->mPalette != NULL) ? st->mPalette : st->vPalette;
            snprintf(key, sizeof(key), "stages/%s/tiles", st->name);
            path = ModAsset_FilePath(key, &modId);
            if (path != NULL && st->tilesSize > 0) {
                size_t sz = 0;
                u8 *data = AssetFiles_ReadFile(path, &sz);
                u8 *buf = (u8 *)malloc(st->totalTilesBytes);
                bool32 ok = FALSE;
                if (data != NULL && buf != NULL) {
                    memcpy(buf, st->vTiles, st->totalTilesBytes);
                    ok = DecodeTilesPngReason(data, sz, 4, st->tilesSize, refPal, st->palLength, buf, reason, sizeof(reason));
                } else if (data == NULL) {
                    snprintf(reason, sizeof(reason), "cannot be read");
                }
                free(data);
                if (!ok) {
                    free(buf);
                    LogModTilemapError(modId, key, path, reason);
                } else {
                    st->mTiles = buf;
                    SetFileModId(key, modId);
                    changed = TRUE;
                }
            }
            if (st->animFrameCount > 1 && st->animTileSize > 0) {
                u32 animBytes = (u32)(st->animFrameCount - 1) * (u32)st->animTileSize;
                snprintf(key, sizeof(key), "stages/%s/anim", st->name);
                path = ModAsset_FilePath(key, &modId);
                if (path != NULL) {
                    size_t sz = 0;
                    u8 *data = AssetFiles_ReadFile(path, &sz);
                    u8 *buf = (st->mTiles != NULL) ? st->mTiles : (u8 *)malloc(st->totalTilesBytes);
                    bool32 allocNew = (st->mTiles == NULL);
                    bool32 ok = FALSE;
                    if (data != NULL && buf != NULL) {
                        if (allocNew) memcpy(buf, st->vTiles, st->totalTilesBytes);
                        ok = DecodeTilesPngReason(data, sz, 4, animBytes, refPal, st->palLength, buf + st->tilesSize, reason,
                                                  sizeof(reason));
                    } else if (data == NULL) {
                        snprintf(reason, sizeof(reason), "cannot be read");
                    }
                    free(data);
                    if (!ok) {
                        if (allocNew) free(buf);
                        LogModTilemapError(modId, key, path, reason);
                    } else {
                        st->mTiles = buf;
                        SetFileModId(key, modId);
                        changed = TRUE;
                    }
                }
            }
        }

        /* map.tmj */
        snprintf(key, sizeof(key), "stages/%s/map", st->name);
        path = ModAsset_FilePath(key, &modId);
        if (path != NULL) {
            size_t sz = 0;
            u8 *data = AssetFiles_ReadFile(path, &sz);
            ParsedTmj tmj;
            if (data == NULL || !ParseTmjBuffer(data, sz, &tmj)) {
                free(data);
                LogModTilemapError(modId, key, path, (data == NULL) ? "cannot be read" : "invalid TMJ JSON");
            } else {
                free(data);
                if (tmj.chunkGidsCount > 0) {
                    st->mMetatiles = (u16 *)malloc(tmj.chunkGidsCount * sizeof(u16));
                    if (st->mMetatiles != NULL) {
                        for (size_t k = 0; k < tmj.chunkGidsCount; k++) {
                            u8 pr = (k < tmj.chunkPalrowsCount) ? tmj.chunkPalrows[k] : 0;
                            st->mMetatiles[k] = PackGbaTileEntry(tmj.chunkGids[k], pr);
                        }
                    }
                }
                if (tmj.fg0 != NULL) { st->mFg0 = tmj.fg0; tmj.fg0 = NULL; st->mMapWidth = tmj.mapWidth; st->mMapHeight = tmj.mapHeight; }
                if (tmj.fg1 != NULL) { st->mFg1 = tmj.fg1; tmj.fg1 = NULL; }
                if (tmj.heightmaps != NULL) {
                    st->mHeightmaps = tmj.heightmaps; tmj.heightmaps = NULL;
                    st->mLevelX = tmj.levelX; st->mLevelY = tmj.levelY;
                    st->mPxWidth = tmj.pxWidth; st->mPxHeight = tmj.pxHeight;
                }
                if (tmj.rotations != NULL) { st->mRotations = tmj.rotations; tmj.rotations = NULL; }
                if (tmj.flags != NULL) { st->mFlags = tmj.flags; tmj.flags = NULL; }
                FreeParsedTmj(&tmj);
                SetFileModId(key, modId);
                changed = TRUE;
            }
        }

        if (changed) {
            SyncStagePointers(st);
        }
    }

    /* 2. Background picture overrides */
    for (int i = 0; i < sBgCount; i++) {
        BgEntry *bg = &sBgs[i];
        char key[160], reason[256];
        const char *modId = NULL;
        const char *path;
        bool8 changed = FALSE;

        if (bg->palLength > 0) {
            snprintf(key, sizeof(key), "backgrounds/%s/palette", bg->name);
            path = ModAsset_FilePath(key, &modId);
            if (path != NULL) {
                size_t sz = 0;
                u8 *data = AssetFiles_ReadFile(path, &sz);
                u16 colors[256];
                memset(colors, 0, sizeof(colors));
                int got = (data != NULL) ? AssetFiles_ParsePalReason(data, sz, colors, 256, reason, sizeof(reason)) : -1;
                if (data == NULL) snprintf(reason, sizeof(reason), "cannot be read");
                free(data);
                if (got < 0) {
                    LogModTilemapError(modId, key, path, reason);
                } else {
                    bg->mPalette = (u16 *)malloc(256 * sizeof(u16));
                    if (bg->mPalette != NULL) {
                        memcpy(bg->mPalette, bg->vPalette, 256 * sizeof(u16));
                        memcpy(bg->mPalette, colors, (size_t)got * sizeof(u16));
                        SetFileModId(key, modId);
                        changed = TRUE;
                    }
                }
            }
        }

        /* Optional backgrounds/<name>/layer.lua override (highest-priority enabled mod wins) */
        {
            char luaRel[160], err[256];
            snprintf(luaRel, sizeof(luaRel), "backgrounds/%s/layer.lua", bg->name);
            int modCount = ModLoader_GetModCount();
            for (int m = modCount - 1; m >= 0; m--) {
                const ModInfo *info = ModLoader_GetMod(m);
                if (info == NULL || !info->enabled || !info->loadedOk) {
                    continue;
                }
                size_t lsz = 0;
                u8 *ldata = ModLoader_ReadModFile(info->id, luaRel, &lsz);
                if (ldata == NULL) {
                    continue;
                }
                JsonValue *meta = LuaData_ParseBuffer((const char *)ldata, lsz, luaRel, err, sizeof(err));
                free(ldata);
                if (meta == NULL) {
                    LogModTilemapError(info->id, luaRel, luaRel, err);
                    continue;
                }
                u8 nwx = bg->vPic.noWrapX;
                u8 nwy = bg->vPic.noWrapY;
                u8 sm = bg->vPic.scaleMode;
                bool8 hss = bg->vPic.hasScrollScale;
                u16 ww = bg->vPic.wrapWidth;
                u16 wh = bg->vPic.wrapHeight;
                f32 ssx = bg->vPic.hasScrollScale ? bg->vPic.scrollScaleX : 1.0f;
                f32 ssy = bg->vPic.hasScrollScale ? bg->vPic.scrollScaleY : 1.0f;
                if (!ParseBgLayerMeta(meta, &nwx, &nwy, &sm, &hss, &ww, &wh, &ssx, &ssy, reason, sizeof(reason))) {
                    Json_Free(meta);
                    LogModTilemapError(info->id, luaRel, luaRel, reason);
                    continue;
                }
                bg->mNoWrapX = nwx;
                bg->mNoWrapY = nwy;
                bg->mScaleMode = sm;
                bg->mHasScrollScale = hss;
                bg->mWrapWidth = ww;
                bg->mWrapHeight = wh;
                bg->mScrollScaleX = ssx;
                bg->mScrollScaleY = ssy;
                const JsonValue *ad = Json_Get(meta, "anim_delay");
                if (ad != NULL) {
                    if (ad->type == JSON_NUMBER && ad->numVal >= 0.0 && ad->numVal <= 255.0) {
                        bg->mHasAnimDelay = TRUE;
                        bg->mAnimDelay = (u8)ad->numVal;
                    } else {
                        LogModTilemapError(info->id, luaRel, luaRel, "layer.lua: anim_delay must be 0..255");
                    }
                }
                Json_Free(meta);
                bg->hasModMeta = TRUE;
                changed = TRUE;
                break;
            }
        }

        {
            const u16 *refPal = (bg->mPalette != NULL) ? bg->mPalette : bg->vPalette;
            const char *frameModId[BG_PICTURE_MAX_FRAMES];
            const char *framePath[BG_PICTURE_MAX_FRAMES];
            memset(frameModId, 0, sizeof(frameModId));
            memset(framePath, 0, sizeof(framePath));
            for (int f = 0; f < bg->vPic.frameCount; f++) {
                if (bg->vPic.frameCount == 1) {
                    snprintf(key, sizeof(key), "backgrounds/%s/layer", bg->name);
                } else {
                    snprintf(key, sizeof(key), "backgrounds/%s/frame_%d", bg->name, f);
                }
                path = ModAsset_FilePath(key, &modId);
                if (path != NULL) {
                    size_t sz = 0;
                    u8 *data = AssetFiles_ReadFile(path, &sz);
                    u8 *pixels = NULL;
                    u16 w = 0, h = 0;
                    bool32 ok = (data != NULL) && DecodeBgPicturePngReason(data, sz, refPal, bg->palLength, &pixels, &w, &h, reason,
                                                                           sizeof(reason));
                    if (data == NULL) snprintf(reason, sizeof(reason), "cannot be read");
                    free(data);
                    if (!ok) {
                        LogModTilemapError(modId, key, path, reason);
                    } else {
                        bg->mFrames[f] = pixels;
                        bg->mFrameW[f] = w;
                        bg->mFrameH[f] = h;
                        frameModId[f] = modId;
                        framePath[f] = path;
                        SetFileModId(key, modId);
                        changed = TRUE;
                    }
                }
            }
            if (bg->vPic.frameCount > 1) {
                bool32 allMod = TRUE;
                bool32 allSame = TRUE;
                for (int f = 0; f < bg->vPic.frameCount; f++) {
                    if (bg->mFrames[f] == NULL) {
                        allMod = FALSE;
                    }
                }
                if (allMod) {
                    for (int f = 1; f < bg->vPic.frameCount; f++) {
                        if (bg->mFrameW[f] != bg->mFrameW[0] || bg->mFrameH[f] != bg->mFrameH[0]) {
                            allSame = FALSE;
                            break;
                        }
                    }
                }
                if (!allMod || !allSame) {
                    for (int f = 0; f < bg->vPic.frameCount; f++) {
                        if (bg->mFrames[f] != NULL
                            && (bg->mFrameW[f] != bg->vPic.width || bg->mFrameH[f] != bg->vPic.height)) {
                            snprintf(key, sizeof(key), "backgrounds/%s/frame_%d", bg->name, f);
                            snprintf(reason, sizeof(reason),
                                     "animated background frame size %ux%u does not match other frames (%ux%u)",
                                     (unsigned)bg->mFrameW[f], (unsigned)bg->mFrameH[f], (unsigned)bg->vPic.width,
                                     (unsigned)bg->vPic.height);
                            LogModTilemapError(frameModId[f], key, framePath[f] ? framePath[f] : key, reason);
                            free(bg->mFrames[f]);
                            bg->mFrames[f] = NULL;
                            bg->mFrameW[f] = 0;
                            bg->mFrameH[f] = 0;
                            SetFileModId(key, NULL);
                        }
                    }
                }
            }
        }

        if (changed) {
            SyncBgPointers(bg);
        }
    }

    /* 3. Menu / title / cutscene tilemap overrides */
    for (int i = 0; i < sTilemapCount; i++) {
        TilemapEntry *tm = &sTilemaps[i];
        char key[160], reason[256];
        const char *modId = NULL;
        const char *path;
        bool8 changed = FALSE;

        if (!tm->gbPlayer && tm->palLength > 0) {
            snprintf(key, sizeof(key), "tilemaps/%s/palette", tm->name);
            path = ModAsset_FilePath(key, &modId);
            if (path != NULL) {
                size_t sz = 0;
                u8 *data = AssetFiles_ReadFile(path, &sz);
                u16 colors[256];
                memset(colors, 0, sizeof(colors));
                int got = (data != NULL) ? AssetFiles_ParsePalReason(data, sz, colors, 256, reason, sizeof(reason)) : -1;
                if (data == NULL) snprintf(reason, sizeof(reason), "cannot be read");
                free(data);
                if (got < 0) {
                    LogModTilemapError(modId, key, path, reason);
                } else {
                    tm->mPalette = (u16 *)malloc(256 * sizeof(u16));
                    if (tm->mPalette != NULL) {
                        memcpy(tm->mPalette, tm->vPalette, 256 * sizeof(u16));
                        memcpy(tm->mPalette, colors, (size_t)got * sizeof(u16));
                        SetFileModId(key, modId);
                        changed = TRUE;
                    }
                }
            }
        }

        if (!tm->gbPlayer && tm->totalTilesBytes > 0) {
            const u16 *refPal = (tm->mPalette != NULL) ? tm->mPalette : tm->vPalette;
            snprintf(key, sizeof(key), "tilemaps/%s/tiles", tm->name);
            path = ModAsset_FilePath(key, &modId);
            if (path != NULL && tm->tilesSize > 0) {
                size_t sz = 0;
                u8 *data = AssetFiles_ReadFile(path, &sz);
                u8 *buf = (u8 *)malloc(tm->totalTilesBytes);
                bool32 ok = FALSE;
                if (data != NULL && buf != NULL) {
                    memcpy(buf, tm->vTiles, tm->totalTilesBytes);
                    ok = DecodeTilesPngReason(data, sz, tm->bpp, tm->tilesSize, refPal, tm->palLength, buf, reason, sizeof(reason));
                } else if (data == NULL) {
                    snprintf(reason, sizeof(reason), "cannot be read");
                }
                free(data);
                if (!ok) {
                    free(buf);
                    LogModTilemapError(modId, key, path, reason);
                } else {
                    tm->mTiles = buf;
                    SetFileModId(key, modId);
                    changed = TRUE;
                }
            }
            if (tm->animFrameCount > 1 && tm->animTileSize > 0) {
                u32 animBytes = (u32)(tm->animFrameCount - 1) * (u32)tm->animTileSize;
                snprintf(key, sizeof(key), "tilemaps/%s/anim", tm->name);
                path = ModAsset_FilePath(key, &modId);
                if (path != NULL) {
                    size_t sz = 0;
                    u8 *data = AssetFiles_ReadFile(path, &sz);
                    u8 *buf = (tm->mTiles != NULL) ? tm->mTiles : (u8 *)malloc(tm->totalTilesBytes);
                    bool32 allocNew = (tm->mTiles == NULL);
                    bool32 ok = FALSE;
                    if (data != NULL && buf != NULL) {
                        if (allocNew) memcpy(buf, tm->vTiles, tm->totalTilesBytes);
                        ok = DecodeTilesPngReason(data, sz, tm->bpp, animBytes, refPal, tm->palLength, buf + tm->tilesSize, reason,
                                                  sizeof(reason));
                    } else if (data == NULL) {
                        snprintf(reason, sizeof(reason), "cannot be read");
                    }
                    free(data);
                    if (!ok) {
                        if (allocNew) free(buf);
                        LogModTilemapError(modId, key, path, reason);
                    } else {
                        tm->mTiles = buf;
                        SetFileModId(key, modId);
                        changed = TRUE;
                    }
                }
            }
        }

        snprintf(key, sizeof(key), "tilemaps/%s/map", tm->name);
        path = ModAsset_FilePath(key, &modId);
        if (path != NULL) {
            size_t sz = 0;
            u8 *data = AssetFiles_ReadFile(path, &sz);
            ParsedTmj tmj;
            if (data == NULL || !ParseTmjBuffer(data, sz, &tmj)) {
                free(data);
                LogModTilemapError(modId, key, path, (data == NULL) ? "cannot be read" : "invalid TMJ JSON");
            } else {
                free(data);
                if (tmj.layerDataCount > 0) {
                    if (tm->isAffine) {
                        u8 *m = (u8 *)malloc(tmj.layerDataCount);
                        if (m != NULL) {
                            for (size_t k = 0; k < tmj.layerDataCount; k++) {
                                u32 g = tmj.layerData[k];
                                m[k] = (g > 0) ? (u8)((g - 1u) & 0xFFu) : 0u;
                            }
                            tm->mMap = m;
                            tm->mXTiles = tmj.width ? tmj.width : tmj.xTiles;
                            tm->mYTiles = tmj.height ? tmj.height : tmj.yTiles;
                            SetFileModId(key, modId);
                            changed = TRUE;
                        }
                    } else {
                        u16 *m = (u16 *)malloc(tmj.layerDataCount * sizeof(u16));
                        if (m != NULL) {
                            for (size_t k = 0; k < tmj.layerDataCount; k++) {
                                u8 pr = (k < tmj.palrowsCount) ? tmj.palrows[k] : 0;
                                m[k] = PackGbaTileEntry(tmj.layerData[k], pr);
                            }
                            tm->mMap = m;
                            tm->mXTiles = tmj.width ? tmj.width : tmj.xTiles;
                            tm->mYTiles = tmj.height ? tmj.height : tmj.yTiles;
                            SetFileModId(key, modId);
                            changed = TRUE;
                        }
                    }
                }
                FreeParsedTmj(&tmj);
            }
        }

        if (changed) {
            SyncTilemapPointers(tm);
        }
    }
}

void TilemapStore_Shutdown(void)
{
    TilemapStore_Reset();

    for (int i = 0; i < sStageCount; i++) {
        StageEntry *st = &sStages[i];
        free(st->vTiles);
        free(st->vMetatiles);
        free(st->vFg0);
        free(st->vFg1);
        free(st->vHeightmaps);
        free(st->vRotations);
        free(st->vFlags);
    }
    free(sStages);
    sStages = NULL;
    sStageCount = 0;

    for (int i = 0; i < sBgCount; i++) {
        BgEntry *bg = &sBgs[i];
        for (int f = 0; f < BG_PICTURE_MAX_FRAMES; f++) {
            free(bg->vPic.frames[f]);
        }
    }
    free(sBgs);
    sBgs = NULL;
    sBgCount = 0;

    for (int i = 0; i < sTilemapCount; i++) {
        TilemapEntry *tm = &sTilemaps[i];
        free(tm->vTiles);
        free(tm->vMap);
    }
    free(sTilemaps);
    sTilemaps = NULL;
    sTilemapCount = 0;

    if (sFileIndexReady) {
        NameIndex_Free(&sFileIndex);
        sFileIndexReady = FALSE;
    }
    free(sFiles);
    sFiles = NULL;
    sFileCount = 0;
    sFileCap = 0;

    memset((void *)kTilemapRegistry, 0, sizeof(kTilemapRegistry));
    memset(sSlotPicture, 0, sizeof(sSlotPicture));
    sSinglePakPicture = NULL;
    memset(sSinglePakUi, 0, sizeof(sSinglePakUi));
    sInitialized = FALSE;
}

/* ======================== Picture Lookup API ======================== */

const BgPicture *TilemapStore_GetPictureByMap(const TilemapAsset *tm)
{
    if (tm == NULL) {
        return NULL;
    }
    if (tm == &kSinglePakVsLobbyTilemapSlot2) {
        return sSinglePakPicture;
    }
    for (int i = 0; i < sBgCount; i++) {
        if (&sBgs[i].header == tm) {
            return &sBgs[i].activePic;
        }
    }
    return NULL;
}

const BgPicture *TilemapStore_GetPicture(u16 tilemapId)
{
    if (gTilemapTable != NULL && (const void *)gTilemapTable != (const void *)kTilemapRegistry) {
        const TilemapAsset *tm = gTilemapTable[tilemapId];
        return TilemapStore_GetPictureByMap(tm);
    }
    if (tilemapId < TILEMAP_STORE_COUNT) {
        return sSlotPicture[tilemapId];
    }
    return NULL;
}

const TilemapAsset *TilemapStore_GetSinglePakUi(int index)
{
    if (index < 0 || index >= 5) {
        return NULL;
    }
    return sSinglePakUi[index];
}

const void *TilemapStore_GetStageCollision(const char *stageName)
{
    if (stageName == NULL || stageName[0] == '\0') {
        return NULL;
    }
    for (int i = 0; i < sStageCount; i++) {
        if (strcmp(sStages[i].name, stageName) == 0) {
            return (const void *)sStages[i].collTarget;
        }
    }
    return NULL;
}

/* ======================== sa3.assets Inspection API ======================== */

int TilemapStore_FileCount(void) { return sFileCount; }

const char *TilemapStore_FilePath(int index)
{
    return (index >= 0 && index < sFileCount) ? sFiles[index].path : NULL;
}

int TilemapStore_Find(const char *path)
{
    char key[160];
    if (!sFileIndexReady || path == NULL || path[0] == '\0' || strlen(path) >= sizeof(key)) {
        return -1;
    }
    StripExtension(path, key, sizeof(key));
    return NameIndex_Get(&sFileIndex, key, FileKeyAt, NULL);
}

bool32 TilemapStore_Get(int index, TilemapFileInfo *out)
{
    if (index < 0 || index >= sFileCount || out == NULL) {
        return FALSE;
    }
    const TilemapFileEntry *f = &sFiles[index];
    memset(out, 0, sizeof(*out));
    out->kind = f->kind;
    out->path = f->path;
    out->modId = (f->modId[0] != '\0') ? f->modId : NULL;

    switch (f->kind) {
        case TILEMAP_FILE_STAGE_TILES: {
            const StageEntry *st = &sStages[f->ownerIdx];
            const u8 *base = (st->mTiles != NULL) ? st->mTiles : st->vTiles;
            out->bpp = 4;
            if (f->subIdx == 0) {
                out->tiles = base;
                out->tilesSize = st->tilesSize;
            } else {
                out->tiles = (base != NULL) ? base + st->tilesSize : NULL;
                out->tilesSize = (st->animFrameCount > 1) ? (u32)(st->animFrameCount - 1) * (u32)st->animTileSize : 0u;
            }
            return TRUE;
        }
        case TILEMAP_FILE_STAGE_PAL: {
            const StageEntry *st = &sStages[f->ownerIdx];
            out->colors = (st->mPalette != NULL) ? st->mPalette : st->vPalette;
            out->colorCount = st->palLength;
            return TRUE;
        }
        case TILEMAP_FILE_STAGE_MAP: {
            const StageEntry *st = &sStages[f->ownerIdx];
            out->mapWidth = st->fg0.widthMetatiles;
            out->mapHeight = st->fg0.heightMetatiles;
            out->isStage = TRUE;
            out->isAffine = FALSE;
            return TRUE;
        }
        case TILEMAP_FILE_BG_PICTURE: {
            const BgEntry *bg = &sBgs[f->ownerIdx];
            int fr = f->subIdx;
            if (fr < 0 || fr >= bg->activePic.frameCount) {
                return FALSE;
            }
            out->pixels = bg->activePic.frames[fr];
            out->width = bg->activePic.width;
            out->height = bg->activePic.height;
            return TRUE;
        }
        case TILEMAP_FILE_BG_PAL: {
            const BgEntry *bg = &sBgs[f->ownerIdx];
            out->colors = (bg->mPalette != NULL) ? bg->mPalette : bg->vPalette;
            out->colorCount = bg->palLength;
            return TRUE;
        }
        case TILEMAP_FILE_TILEMAP_TILES: {
            const TilemapEntry *tm = &sTilemaps[f->ownerIdx];
            const u8 *base = (tm->mTiles != NULL) ? tm->mTiles : tm->vTiles;
            out->bpp = tm->bpp;
            if (f->subIdx == 0) {
                out->tiles = base;
                out->tilesSize = tm->tilesSize;
            } else {
                out->tiles = (base != NULL) ? base + tm->tilesSize : NULL;
                out->tilesSize = (tm->animFrameCount > 1) ? (u32)(tm->animFrameCount - 1) * (u32)tm->animTileSize : 0u;
            }
            return TRUE;
        }
        case TILEMAP_FILE_TILEMAP_PAL: {
            const TilemapEntry *tm = &sTilemaps[f->ownerIdx];
            out->colors = (tm->mPalette != NULL) ? tm->mPalette : tm->vPalette;
            out->colorCount = tm->palLength;
            return TRUE;
        }
        case TILEMAP_FILE_TILEMAP_MAP: {
            const TilemapEntry *tm = &sTilemaps[f->ownerIdx];
            out->mapWidth = tm->gbPlayer ? 32 : tm->header.widthTiles;
            out->mapHeight = tm->gbPlayer ? 20 : tm->header.heightTiles;
            out->isStage = FALSE;
            out->isAffine = tm->isAffine;
            return TRUE;
        }
    }
    return FALSE;
}
