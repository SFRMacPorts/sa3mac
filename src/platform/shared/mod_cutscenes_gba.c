#include <string.h>

#include "global.h"
#include "core.h"
#include "flags.h"
#include "malloc_ewram.h"
#include "sprite.h"
#include "stage_entry.h"
#include "palette_filter.h"
#include "lib/m4a/m4a.h"
#include "game/stage_clear_results.h"
#include "game/notification_text.h"
#include "game/save.h"
#include "game/special_stage.h"
#include "game/sa3/stage/stage.h"
#include "constants/animations.h"
#include "constants/characters.h"
#include "platform/shared/color_store.h"
#include "platform/shared/mod_characters.h"
#include "platform/shared/mod_cutscenes.h"
#include "platform/shared/mod_lua.h"
#include "platform/shared/tilemap_store.h"
#include "platform/shared/video_config.h"

#include "lauxlib.h"

/*
 * GBA-accurate Cutscene Hardware Bridge (`mod_cutscenes_gba.c`).
 *
 * Exposes authentic GBA PPU registers, HBlank affine perspective road DMA,
 * GBA NotifTextState sprite-font rendering, character portrait task control,
 * and raw GBA Sprite / m4a helpers onto `sa3.CutsceneCtx` so vanilla cutscenes
 * (`boot_intro`, `new_game_opening`, `unlock_knuckles`, `unlock_amy`, `unlock_cream`)
 * run 100% in Lua with 1:1 GBA timing and visual parity.
 *
 * Strictly OS-agnostic C99; all resources are deterministically torn down in
 * `ModCutscenesGba_Cleanup()` on completion, skip, or mod reload.
 */

#define MT_CUTSCENE_SPRITE "sa3.CutsceneGbaSprite"
#define CS_NOTIF_SLOTS     2

extern ColorBits PaletteFilter_MapColor(ColorBits color);
extern ColorBits kOpeningCharacterPalettes[16 * 16];
extern const ColorBits *kNewGameOpeningResultPalettes[3];
extern const u16 *(*kNotifStringsByLang[LANG_COUNT])[256];
extern void CharPortrait_Create(void *charListIndexPtr, void *selectStatePtr, void *qPosXPtr, void *qPosYPtr);
extern void Game_RecordVsResult(void);
extern void LinkInit_DisableMultiSio(void);
extern void StageController_DestroyPlayersAndCamera(void);
extern void StageEntry_WarpToLevel(s16 level, s16 warpId);

/* Active cutscene hardware state (singleton matching sActiveCutscene). */
static BossClearFloorAffine *sRoadDma = NULL;
static u32 *sRoadInvTable = NULL;
static bool8 sRoadHBlankActive = FALSE;
static bool8 sNativeViewportActive = FALSE;

static NotifTextState *sNotifs[CS_NOTIF_SLOTS] = { NULL, NULL };

/* Static backing for CharPortrait_Create so CharPortrait_TaskUpdate never reads freed memory. */
static u8 sPortraitTag = 0;
static u8 sPortraitMode = 0x1D;
static s32 sPortraitQX = 0x13600;
static s32 sPortraitQY = 0;
static bool8 sPortraitActive = FALSE;

static BgLayerState sCsBgPool[16];
static u32 sCsBgCursor = 0;

typedef struct {
    SpriteInstance spr;
    HitboxSlot extraHitboxes[15];
} CsGbaSprite;

void ModCutscenesGba_Cleanup(void)
{
    if (sRoadHBlankActive) {
        gCoreFlags &= ~SYS_FLAG_HBLANK_BUFFER_COPY;
        sRoadHBlankActive = FALSE;
    }
    if (sRoadDma != NULL) {
        EwramHeap_Release(sRoadDma);
        sRoadDma = NULL;
    }
    if (sRoadInvTable != NULL) {
        EwramHeap_Release(sRoadInvTable);
        sRoadInvTable = NULL;
    }
    if (sNativeViewportActive) {
        VideoConfig_SetForceNativeViewport(FALSE);
        sNativeViewportActive = FALSE;
    }
    for (int i = 0; i < CS_NOTIF_SLOTS; i++) {
        if (sNotifs[i] != NULL) {
            EwramHeap_Release(sNotifs[i]);
            sNotifs[i] = NULL;
        }
    }
    if (sPortraitActive) {
        sPortraitQX = 0x13600;
        sPortraitMode = 0x1D;
        sPortraitActive = FALSE;
    }
}

/* ============================== GBA Sprite Userdata ============================== */

static CsGbaSprite *CheckGbaSprite(lua_State *L, int idx)
{
    return (CsGbaSprite *)luaL_checkudata(L, idx, MT_CUTSCENE_SPRITE);
}

static int GbaSprite_SetAnim(lua_State *L)
{
    CsGbaSprite *ud = CheckGbaSprite(L, 1);
    ud->spr.animId = (AnimIndex)luaL_checkinteger(L, 2);
    ud->spr.variant = (u8)luaL_optinteger(L, 3, 0);
    if (lua_isnoneornil(L, 4) || lua_toboolean(L, 4)) {
        ud->spr.lastVariantId = -1;
    }
    return 0;
}

static int GbaSprite_SetPos(lua_State *L)
{
    CsGbaSprite *ud = CheckGbaSprite(L, 1);
    ud->spr.x = (s16)luaL_checkinteger(L, 2);
    ud->spr.y = (s16)luaL_checkinteger(L, 3);
    return 0;
}

static int GbaSprite_SetOamFlags(lua_State *L)
{
    CsGbaSprite *ud = CheckGbaSprite(L, 1);
    ud->spr.oamOrderBits = (u16)luaL_checkinteger(L, 2);
    return 0;
}

static int GbaSprite_SetFrameFlags(lua_State *L)
{
    CsGbaSprite *ud = CheckGbaSprite(L, 1);
    ud->spr.frameFlags = (u32)luaL_checkinteger(L, 2);
    return 0;
}

static int GbaSprite_OrFrameFlags(lua_State *L)
{
    CsGbaSprite *ud = CheckGbaSprite(L, 1);
    ud->spr.frameFlags |= (u32)luaL_checkinteger(L, 2);
    return 0;
}

static int GbaSprite_ClearFrameFlags(lua_State *L)
{
    CsGbaSprite *ud = CheckGbaSprite(L, 1);
    ud->spr.frameFlags &= ~(u32)luaL_checkinteger(L, 2);
    return 0;
}

static int GbaSprite_SetColorsRow(lua_State *L)
{
    CsGbaSprite *ud = CheckGbaSprite(L, 1);
    const char *group = luaL_checkstring(L, 2);
    int row = (int)luaL_optinteger(L, 3, 0);
    ud->spr.colors = Colors_Row(group, row);
    return 0;
}

static int GbaSprite_ResetAnim(lua_State *L)
{
    CsGbaSprite *ud = CheckGbaSprite(L, 1);
    ud->spr.lastVariantId = -1;
    return 0;
}

static int GbaSprite_Update(lua_State *L)
{
    CsGbaSprite *ud = CheckGbaSprite(L, 1);
    AnimStepResult res = SpriteAnim_Step(&ud->spr);
    lua_pushinteger(L, (lua_Integer)res);
    return 1;
}

static int GbaSprite_Transform(lua_State *L)
{
    CsGbaSprite *ud = CheckGbaSprite(L, 1);
    SpriteAffineParams tf;
    memset(&tf, 0, sizeof(tf));
    tf.rotation = (u16)luaL_checkinteger(L, 2);
    tf.qScaleX = (s16)luaL_checkinteger(L, 3);
    tf.qScaleY = (s16)luaL_checkinteger(L, 4);
    tf.x = (s16)luaL_optinteger(L, 5, ud->spr.x);
    tf.y = (s16)luaL_optinteger(L, 6, ud->spr.y);
    SpriteXform_Apply(&ud->spr, &tf);
    return 0;
}

static int GbaSprite_Display(lua_State *L)
{
    CsGbaSprite *ud = CheckGbaSprite(L, 1);
    SpriteDraw_Emit(&ud->spr);
    return 0;
}

static int CsGba_NewSprite(lua_State *L)
{
    AnimIndex anim = (AnimIndex)luaL_checkinteger(L, 2);
    u8 variant = (u8)luaL_optinteger(L, 3, 0);

    CsGbaSprite *ud = (CsGbaSprite *)lua_newuserdatauv(L, sizeof(CsGbaSprite), 0);
    memset(&ud->spr, 0, sizeof(ud->spr));
    ud->spr.animId = anim;
    ud->spr.variant = variant;
    ud->spr.lastAnimId = -1;
    ud->spr.lastVariantId = -1;
    ud->spr.scriptPos = 0;
    ud->spr.qFrameTimer = 0;
    ud->spr.playbackRate = 0x10;
    ud->spr.oamOrderBits = 0;
    ud->spr.frameFlags = 0;
    ud->spr.hitboxSlots[0].index = -1;
    ud->spr.colors = COLORS_NONE;
    ud->spr.animColors = COLORS_NONE;
    ud->spr.look = LOOK_NONE;

    if (lua_istable(L, 4)) {
        lua_getfield(L, 4, "x");
        if (lua_isinteger(L, -1)) ud->spr.x = (s16)lua_tointeger(L, -1);
        lua_pop(L, 1);

        lua_getfield(L, 4, "y");
        if (lua_isinteger(L, -1)) ud->spr.y = (s16)lua_tointeger(L, -1);
        lua_pop(L, 1);

        lua_getfield(L, 4, "oam_flags");
        if (lua_isinteger(L, -1)) ud->spr.oamOrderBits = (u16)lua_tointeger(L, -1);
        lua_pop(L, 1);

        lua_getfield(L, 4, "frame_flags");
        if (lua_isinteger(L, -1)) ud->spr.frameFlags = (u32)lua_tointeger(L, -1);
        lua_pop(L, 1);

        lua_getfield(L, 4, "anim_speed");
        if (lua_isinteger(L, -1)) ud->spr.playbackRate = (u8)lua_tointeger(L, -1);
        lua_pop(L, 1);

        const char *cGroup = NULL;
        int cRow = 0;
        lua_getfield(L, 4, "colors_group");
        if (lua_isstring(L, -1)) cGroup = lua_tostring(L, -1);
        lua_pop(L, 1);
        lua_getfield(L, 4, "colors_row");
        if (lua_isinteger(L, -1)) cRow = (int)lua_tointeger(L, -1);
        lua_pop(L, 1);
        if (cGroup != NULL) {
            ud->spr.colors = Colors_Row(cGroup, cRow);
        }

        lua_getfield(L, 4, "update");
        if (lua_toboolean(L, -1)) {
            SpriteAnim_Step(&ud->spr);
        }
        lua_pop(L, 1);
    }

    luaL_setmetatable(L, MT_CUTSCENE_SPRITE);
    return 1;
}

/* ============================== PPU / BG / Palette / Blend ============================== */

static int CsGba_SetDispCnt(lua_State *L)
{
    gDisplayControl = (u16)luaL_checkinteger(L, 2);
    return 0;
}

static int CsGba_GetDispCnt(lua_State *L)
{
    lua_pushinteger(L, (lua_Integer)gDisplayControl);
    return 1;
}

static int CsGba_SetBgCnt(lua_State *L)
{
    int bg = (int)luaL_checkinteger(L, 2);
    if (bg < 0 || bg >= BG_SLOT_COUNT) {
        return luaL_error(L, "cs:set_bgcnt: bg must be 0..3");
    }
    gBgControlRegs[bg] = (u16)luaL_checkinteger(L, 3);
    return 0;
}

static int CsGba_BgScroll(lua_State *L)
{
    int bg = (int)luaL_checkinteger(L, 2);
    if (bg < 0 || bg >= BG_SLOT_COUNT) {
        return luaL_error(L, "cs:bg_scroll: bg must be 0..3");
    }
    gBgScrollShadow[bg][0] = (s16)luaL_checkinteger(L, 3);
    gBgScrollShadow[bg][1] = (s16)luaL_checkinteger(L, 4);
    return 0;
}

static int CsGba_BgLoadTilemap(lua_State *L)
{
    int bg = (int)luaL_checkinteger(L, 2);
    u16 tilemapId = (u16)luaL_checkinteger(L, 3);
    u32 tilesOff = (u32)luaL_optinteger(L, 4, 0);
    u32 mapOff = (u32)luaL_optinteger(L, 5, 0);
    u16 flags = (u16)luaL_optinteger(L, 6, 0);
    u16 targetX = (u16)luaL_optinteger(L, 7, 0x20);
    u16 targetY = (u16)luaL_optinteger(L, 8, 0x20);

    if (bg < 0 || bg >= BG_SLOT_COUNT) {
        return luaL_error(L, "cs:bg_load_tilemap: bg must be 0..3");
    }
    BgLayerState *b = &sCsBgPool[sCsBgCursor++ & 15u];
    memset(b, 0, sizeof(*b));
    b->tileGfx.dstAddr = (void *)(BG_VRAM + tilesOff);
    b->vramMap = (u16 *)(BG_VRAM + mapOff);
    b->mapAssetId = tilemapId;
    b->viewTilesX = targetX;
    b->viewTilesY = targetY;
    b->flags = (u16)((flags & ~BGLAYER_FLAGS_SLOT_MASK) | ((u16)bg & BGLAYER_FLAGS_SLOT_MASK));
    BgLayer_RenderTilemap(b);
    return 0;
}

static int CsGba_BgClearTilemap(lua_State *L)
{
    int bg = (int)luaL_checkinteger(L, 2);
    if (bg < 0 || bg >= BG_SLOT_COUNT) {
        return luaL_error(L, "cs:bg_clear_tilemap: bg must be 0..3");
    }
    gBgFillTiles[bg] = (u8)luaL_optinteger(L, 3, 0);
    gBgFillRects[bg][0] = (u8)luaL_optinteger(L, 4, 0);
    gBgFillRects[bg][1] = (u8)luaL_optinteger(L, 5, 0);
    gBgFillRects[bg][2] = (u8)luaL_optinteger(L, 6, 0xFF);
    gBgFillRects[bg][3] = (u8)luaL_optinteger(L, 7, 0x40);
    return 0;
}

static int CsGba_ZeroBgCharTile0(lua_State *L)
{
    int bg = (int)luaL_checkinteger(L, 2);
    if (bg < 0 || bg >= BG_SLOT_COUNT) {
        return luaL_error(L, "cs:zero_bg_char_tile0: bg must be 0..3");
    }
    DmaFill32(3, 0, BG_CHAR_ADDR_FROM_BGCNT(bg), 0x40);
    return 0;
}

static int CsGba_SetWinReg(lua_State *L)
{
    int idx = (int)luaL_checkinteger(L, 2);
    if (idx < 0 || idx > 5) {
        return luaL_error(L, "cs:set_win_reg: reg must be 0..5");
    }
    gWindowRegs[idx] = (winreg_t)luaL_checkinteger(L, 3);
    return 0;
}

static int CsGba_OrWinReg(lua_State *L)
{
    int idx = (int)luaL_checkinteger(L, 2);
    if (idx < 0 || idx > 5) {
        return luaL_error(L, "cs:or_win_reg: reg must be 0..5");
    }
    gWindowRegs[idx] |= (winreg_t)luaL_checkinteger(L, 3);
    return 0;
}

static int CsGba_SetBlend(lua_State *L)
{
    if (!lua_isnoneornil(L, 2)) {
        gBlendRegs.ctrlBits = (u16)luaL_checkinteger(L, 2);
    }
    if (!lua_isnoneornil(L, 3)) {
        gBlendRegs.alphaWeights = (u16)luaL_checkinteger(L, 3);
    }
    if (!lua_isnoneornil(L, 4)) {
        gBlendRegs.fadeAmount = (u16)luaL_checkinteger(L, 4);
    }
    return 0;
}

static int CsGba_GetBldY(lua_State *L)
{
    lua_pushinteger(L, (lua_Integer)gBlendRegs.fadeAmount);
    return 1;
}

static int CsGba_SetBgColor(lua_State *L)
{
    int idx = (int)luaL_checkinteger(L, 2);
    if (idx < 0 || idx >= 256) {
        return luaL_error(L, "cs:set_bg_color: index must be 0..255");
    }
    ColorBits col = (ColorBits)luaL_checkinteger(L, 3);
    bool32 rawDirect = lua_toboolean(L, 4) ? TRUE : FALSE;
    gBgPaletteShadow[idx] = rawDirect ? col : PaletteFilter_MapColor(col);
    gCoreFlags |= SYS_FLAG_BG_PAL_DIRTY;
    return 0;
}

static int CsGba_ClearBgPal01(lua_State *L)
{
    (void)L;
    ColorBits *bgPalette = BG_PLTT;
    bgPalette[0] = 0;
    bgPalette[1] = 0;
    return 0;
}

static int CsGba_ApplyRoadPalette(lua_State *L)
{
    s16 palId = (s16)luaL_checkinteger(L, 2);
    if (palId < 0) palId = 0;
    else if (palId > 7) palId = 7;

    ColorBits *palette = &kOpeningCharacterPalettes[palId * (PAL_BANK_COLORS * sizeof(ColorBits))];
    for (s16 i = 0; i < 32; i++) {
        gBgPaletteShadow[i] = PaletteFilter_MapColor(palette[i]);
    }
    gCoreFlags |= SYS_FLAG_BG_PAL_DIRTY;
    return 0;
}

static int CsGba_ApplyUnlockBgPalette(lua_State *L)
{
    int idx = (int)luaL_checkinteger(L, 2);
    if (idx < 0 || idx > 2) {
        return luaL_error(L, "cs:apply_unlock_bg_palette: index must be 0..2");
    }
    if (gCoreFlags & FLAGS_PALETTE_FILTER_BG) {
        PaletteFilter_UploadBgThroughMap(kNewGameOpeningResultPalettes[idx], 0x10U, 0x20U);
    } else {
        DmaCopy16(3, kNewGameOpeningResultPalettes[idx], &gBgPaletteShadow[0x10], 32 * sizeof(ColorBits));
        gCoreFlags |= SYS_FLAG_BG_PAL_DIRTY;
    }
    return 0;
}

static int CsGba_SetNativeViewport(lua_State *L)
{
    bool32 enable = lua_toboolean(L, 2) ? TRUE : FALSE;
    sNativeViewportActive = enable ? TRUE : FALSE;
    VideoConfig_SetForceNativeViewport(enable);
    return 0;
}

/* ============================== HBlank Perspective Road ============================== */

static int CsGba_InitHBlankRoad(lua_State *L)
{
    (void)L;
    if (sRoadDma == NULL) {
        sRoadDma = EwramHeap_Acquire(MAX_DISPLAY_HEIGHT * sizeof(BossClearFloorAffine));
    }
    if (sRoadInvTable == NULL) {
        sRoadInvTable = EwramHeap_Acquire(MAX_DISPLAY_HEIGHT * sizeof(u32));
    }
    BossClearFloorAffine affineSrc;
    memset(&affineSrc, 0, sizeof(affineSrc));
    affineSrc.affineA = 0x100;
    affineSrc.affineD = 0x100;
    for (s16 i = 0; i < MAX_DISPLAY_HEIGHT; i++) {
        sRoadDma[i] = affineSrc;
        sRoadInvTable[i] = 0x100000u / (u32)((s32)((i * 0x10) + 0x400));
    }
    return 0;
}

static int CsGba_UpdateHBlankRoad(lua_State *L)
{
    s16 horizonY = (s16)luaL_checkinteger(L, 2);
    s16 camX = (s16)luaL_checkinteger(L, 3);
    u16 scrollX = (u16)luaL_checkinteger(L, 4);
    u16 scrollY = (u16)luaL_checkinteger(L, 5);

    if (sRoadDma == NULL || sRoadInvTable == NULL) {
        CsGba_InitHBlankRoad(L);
    }

    gHBlankDmaBytes = sizeof(BossClearFloorAffine);
    gHBlankDmaDest = (void *)&REG_BG2PA;
    gHBlankScrollFront = sRoadDma;
    gCoreFlags |= SYS_FLAG_HBLANK_BUFFER_COPY;
    sRoadHBlankActive = TRUE;

    BossClearFloorAffine *bgAffine = sRoadDma;
    for (s16 scanline = 0; scanline < DISPLAY_HEIGHT; scanline++, bgAffine++) {
        s16 dist = ABS(scanline - horizonY);
        u32 inv = sRoadInvTable[dist];
        u16 var_r3 = (u16)((inv * (u32)dist * 2u) + ((u32)scrollY * 0x10u));
        if (scanline < horizonY) {
            if ((s16)var_r3 < 0) {
                s32 temp_r3 = (s32)var_r3 - Q(128);
                var_r3 = (u16)temp_r3;
            }
        } else if ((s16)var_r3 >= 0) {
            var_r3 = (u16)(var_r3 + Q(128));
        }
        bgAffine->affineA = (s16)(inv / 4u);
        bgAffine->originXLow = (s32)(((inv * camX) >> 2) + ((u32)scrollX * 0x10u));
        bgAffine->originYLow = (s32)var_r3;
    }
    return 0;
}

static int CsGba_ClearHBlank(lua_State *L)
{
    (void)L;
    gCoreFlags &= ~SYS_FLAG_HBLANK_BUFFER_COPY;
    sRoadHBlankActive = FALSE;
    return 0;
}

/* ============================== NotifTextState Bridge ============================== */

static NotifTextState *EnsureNotifSlot(lua_State *L, int slot)
{
    if (slot < 0 || slot >= CS_NOTIF_SLOTS) {
        luaL_error(L, "cutscene notification slot must be 0 or 1");
        return NULL;
    }
    if (sNotifs[slot] == NULL) {
        sNotifs[slot] = EwramHeap_Acquire(sizeof(NotifTextState));
        memset(sNotifs[slot], 0, sizeof(NotifTextState));
        sNotifs[slot]->glyphCount = 0;
        sNotifs[slot]->s = NULL;
    }
    return sNotifs[slot];
}

static int CsGba_NotifBegin(lua_State *L)
{
    int slot = (int)luaL_checkinteger(L, 2);
    u8 textId = (u8)luaL_checkinteger(L, 3);
    u16 x = (u16)luaL_checkinteger(L, 4);
    u16 y = (u16)luaL_checkinteger(L, 5);
    u8 autoAdvance = lua_isnoneornil(L, 6) ? 1u : (lua_toboolean(L, 6) ? 1u : 0u);

    NotifTextState *n = EnsureNotifSlot(L, slot);
    n->s = NULL;
    n->charDelay = 8;
    n->cursorX = x;
    n->cursorY = y;
    n->lineStartX = (u8)x;
    n->reserved10 = (u8)y;
    n->homeX = x;
    n->scrollSpeedX = 0;
    n->scrollSpeedY = 0;
    n->textPos = 0;
    n->glyphCount = 0;
    n->charTimer = 0;
    n->glyphOffsetY = 0;
    n->waitingForInput = 0;
    n->reserved1A = 0;
    n->slideDirection = 0;
    n->slideFramesLeft = 0;
    n->ignoreInput = autoAdvance;

    u8 lang = ACTIVE_SAVE_PTR->language;
    if ((u32)lang > 5U) {
        lang = 5;
    }
    n->messageChars = (u16 *)(*kNotifStringsByLang[lang])[textId];
    return 0;
}

static int CsGba_NotifStep(lua_State *L)
{
    int slot = (int)luaL_optinteger(L, 2, 0);
    NotifTextState *n = EnsureNotifSlot(L, slot);
    bool32 done = NotificationText_Update(n);
    lua_pushboolean(L, done ? 1 : 0);
    return 1;
}

static int CsGba_NotifDraw(lua_State *L)
{
    int slot = (int)luaL_optinteger(L, 2, 0);
    NotifTextState *n = EnsureNotifSlot(L, slot);
    NotificationText_Draw(n);
    return 0;
}

static int CsGba_NotifHasChars(lua_State *L)
{
    int slot = (int)luaL_optinteger(L, 2, 0);
    NotifTextState *n = EnsureNotifSlot(L, slot);
    lua_pushboolean(L, n->glyphCount != 0 ? 1 : 0);
    return 1;
}

static int CsGba_NotifClear(lua_State *L)
{
    int slot = (int)luaL_optinteger(L, 2, 0);
    NotifTextState *n = EnsureNotifSlot(L, slot);
    n->glyphCount = 0;
    return 0;
}

/* ============================== Big Portrait Task Bridge ============================== */

static int CsGba_PortraitSpawn(lua_State *L)
{
    sPortraitTag = (u8)luaL_checkinteger(L, 2);
    sPortraitMode = (u8)luaL_checkinteger(L, 3);
    sPortraitQX = (s32)luaL_checkinteger(L, 4);
    sPortraitQY = (s32)luaL_checkinteger(L, 5);
    sPortraitActive = TRUE;
    CharPortrait_Create(&sPortraitTag, &sPortraitMode, &sPortraitQX, &sPortraitQY);
    return 0;
}

static int CsGba_PortraitUpdate(lua_State *L)
{
    if (!lua_isnoneornil(L, 2)) sPortraitTag = (u8)luaL_checkinteger(L, 2);
    if (!lua_isnoneornil(L, 3)) sPortraitMode = (u8)luaL_checkinteger(L, 3);
    if (!lua_isnoneornil(L, 4)) sPortraitQX = (s32)luaL_checkinteger(L, 4);
    if (!lua_isnoneornil(L, 5)) sPortraitQY = (s32)luaL_checkinteger(L, 5);
    return 0;
}

static int CsGba_PortraitClose(lua_State *L)
{
    (void)L;
    sPortraitQX = 0x13600;
    sPortraitMode = 0x1D;
    sPortraitActive = FALSE;
    return 0;
}

/* ============================== Audio / Roster / Stage Helpers ============================== */

static int CsGba_StopAllAudio(lua_State *L)
{
    (void)L;
    m4aMPlayAllStop();
    return 0;
}

static int CsGba_PlayM4a(lua_State *L)
{
    u16 songId = (u16)luaL_checkinteger(L, 2);
    m4aSongNumStart(songId);
    return 0;
}

static int CsGba_FadeM4a(lua_State *L)
{
    u16 speed = (u16)luaL_optinteger(L, 2, 5);
    m4aMPlayFadeOut(&gMPlayInfo_BGM, speed);
    m4aMPlayFadeOut(&gMPlayInfo_SE1, speed);
    m4aMPlayFadeOut(&gMPlayInfo_SE2, speed);
    m4aMPlayFadeOut(&gMPlayInfo_SE3, speed);
    return 0;
}

static int CsGba_SetOpeningSkippable(lua_State *L)
{
    gStageData.openingSkippable = (u8)luaL_checkinteger(L, 2);
    return 0;
}

static int CsGba_GetStageInfo(lua_State *L)
{
    lua_createtable(L, 0, 6);
    lua_pushinteger(L, gStageData.zone);
    lua_setfield(L, -2, "zone");
    lua_pushinteger(L, gStageData.act);
    lua_setfield(L, -2, "act");
    lua_pushinteger(L, gStageData.playerIndex);
    lua_setfield(L, -2, "player_index");
    lua_pushinteger(L, ACTIVE_SAVE_PTR->language);
    lua_setfield(L, -2, "language");
    lua_pushinteger(L, DISPLAY_WIDTH);
    lua_setfield(L, -2, "display_width");
    lua_pushinteger(L, DISPLAY_HEIGHT);
    lua_setfield(L, -2, "display_height");
    return 1;
}

static int CsGba_PressedA(lua_State *L)
{
    lua_pushboolean(L, (gKeysDown & A_BUTTON) != 0 ? 1 : 0);
    return 1;
}

static int CsGba_PressedStart(lua_State *L)
{
    lua_pushboolean(L, (gKeysDown & START_BUTTON) != 0 ? 1 : 0);
    return 1;
}

static u8 OpeningDisplayOrderTag(int charId, int playablePos)
{
    static const u8 kCharToDisplayOrder[PLAYABLE_COUNT] = { 0, 3, 1, 2, 4 };
    if (charId >= 0 && charId < PLAYABLE_COUNT) {
        return kCharToDisplayOrder[charId];
    }
    return (u8)(playablePos % PLAYABLE_COUNT);
}

static void OpeningResolveRunAnim(int charId, u16 defaultVariant, s16 *outAnim, u16 *outVariant)
{
    int pSlot = ModChar_FindSlot("perspective_run");
    if (pSlot >= 0 && ModChar_SlotAnim(charId, pSlot, outAnim, outVariant) && *outAnim >= 0) {
        return;
    }
    if (charId >= 0 && charId < PLAYABLE_COUNT) {
        *outAnim = (s16)(charId * 163 + CHAR_ANIM_DEPTH_RUN);
        *outVariant = defaultVariant;
        return;
    }
    if (ModChar_SlotAnim(charId, MOD_SLOT_RUN, outAnim, outVariant) && *outAnim >= 0) {
        return;
    }
    *outAnim = (s16)(CHARACTER_SONIC * 163 + CHAR_ANIM_DEPTH_RUN);
    *outVariant = defaultVariant;
}

static int CsGba_OpeningRoster(lua_State *L)
{
    int leader = ModChar_Find("sonic");
    int partner = ModChar_Find("tails");
    if (leader < 0 || !ModChar_IsPlayable(leader) || partner < 0 || !ModChar_IsPlayable(partner)) {
        int fl = 0, fp = 0;
        if (ModChar_StartingTeam(&fl, &fp)) {
            if (leader < 0 || !ModChar_IsPlayable(leader)) leader = fl;
            if (partner < 0 || !ModChar_IsPlayable(partner)) partner = fp;
        } else {
            if (leader < 0) leader = 0;
            if (partner < 0) partner = 0;
        }
    }

    s16 lAnim = 0, pAnim = 0;
    u16 lVar = 3, pVar = 4;
    OpeningResolveRunAnim(leader, 3, &lAnim, &lVar);
    OpeningResolveRunAnim(partner, 4, &pAnim, &pVar);

    /* Collect playable characters sorted by selectOrder (vanilla: CHARACTER_SONIC, CHARACTER_TAILS, CHARACTER_KNUCKLES, CHARACTER_CREAM, CHARACTER_AMY). */
    int total = ModChar_GetCount();
    int bestIds[64];
    int n = 0;
    for (int i = 0; i < total; i++) {
        if (ModChar_IsPlayable(i) && n < 64) {
            const ModCharDef *defI = ModChar_Get(i);
            s16 ordI = (defI != NULL) ? defI->selectOrder : 32767;
            int pos = n;
            while (pos > 0) {
                const ModCharDef *defP = ModChar_Get(bestIds[pos - 1]);
                s16 ordP = (defP != NULL) ? defP->selectOrder : 32767;
                if (ordP <= ordI) {
                    break;
                }
                bestIds[pos] = bestIds[pos - 1];
                pos--;
            }
            bestIds[pos] = i;
            n++;
        }
    }
    if (n == 0) {
        bestIds[0] = 0;
        n = 1;
    }

    lua_createtable(L, 0, 5);
    lua_pushinteger(L, lAnim);
    lua_setfield(L, -2, "leader_run_anim");
    lua_pushinteger(L, lVar);
    lua_setfield(L, -2, "leader_run_variant");
    lua_pushinteger(L, pAnim);
    lua_setfield(L, -2, "partner_run_anim");
    lua_pushinteger(L, pVar);
    lua_setfield(L, -2, "partner_run_variant");

    lua_createtable(L, n, 0);
    for (int i = 0; i < n; i++) {
        int charId = bestIds[i];
        s16 nameAnim = 0;
        u16 nameVar = 0;
        ModChar_OpeningName(charId, &nameAnim, &nameVar);

        lua_createtable(L, 0, 4);
        lua_pushinteger(L, charId);
        lua_setfield(L, -2, "char_id");
        lua_pushinteger(L, OpeningDisplayOrderTag(charId, i));
        lua_setfield(L, -2, "tag_index");
        lua_pushinteger(L, nameAnim);
        lua_setfield(L, -2, "name_anim");
        lua_pushinteger(L, nameVar);
        lua_setfield(L, -2, "name_variant");
        lua_rawseti(L, -2, i + 1);
    }
    lua_setfield(L, -2, "playable");
    return 1;
}

static int CsGba_TeardownStageKeepCutscene(lua_State *L)
{
    (void)L;
    StageController_DestroyPlayersAndCamera();

    struct TaskNode *cur = gTaskSlotOrder[0];
    if (cur != NULL) {
        cur = TASK_FOLLOWING(cur);
    }
    while (cur != NULL && cur != gTaskSlotOrder[1] && TASK_REF_IS_SET(cur)) {
        struct TaskNode *next = TASK_FOLLOWING(cur);
        if (cur != gRunningTask && !(cur->flags & TASK_FLAG_PROTECTED)) {
            Tasks_Kill(cur);
        }
        cur = next;
    }

    BG_UPDATE_QUEUE_STALL();
    gBgSpriteListCount = 0;
    VRAM_COPY_QUEUE_STALL();
    VideoConfig_SetInGameplayStage(FALSE);
    return 0;
}

static int CsGba_SaveResetStep(lua_State *L)
{
    (void)L;
    Game_RecordVsResult();
    SaveGame_WriteIfChanged();
    return 0;
}

static int CsGba_FinishSaveResetToTitle(lua_State *L)
{
    (void)L;
    LinkInit_DisableMultiSio();
    TitleScreen_Relaunch(1U);
    return 0;
}

void ModCutscenesGba_InstallMethods(lua_State *L)
{
    /* Stack top: MT_CUTSCENE_CTX metatable */
    static const luaL_Reg kCsGbaMethods[] = {
        { "gba_sprite", CsGba_NewSprite },
        { "set_dispcnt", CsGba_SetDispCnt },
        { "get_dispcnt", CsGba_GetDispCnt },
        { "set_bgcnt", CsGba_SetBgCnt },
        { "bg_scroll", CsGba_BgScroll },
        { "bg_load_tilemap", CsGba_BgLoadTilemap },
        { "bg_clear_tilemap", CsGba_BgClearTilemap },
        { "zero_bg_char_tile0", CsGba_ZeroBgCharTile0 },
        { "set_win_reg", CsGba_SetWinReg },
        { "or_win_reg", CsGba_OrWinReg },
        { "set_blend", CsGba_SetBlend },
        { "get_bld_y", CsGba_GetBldY },
        { "set_bg_color", CsGba_SetBgColor },
        { "clear_bg_pal01", CsGba_ClearBgPal01 },
        { "apply_road_palette", CsGba_ApplyRoadPalette },
        { "apply_unlock_bg_palette", CsGba_ApplyUnlockBgPalette },
        { "set_native_viewport", CsGba_SetNativeViewport },
        { "init_hblank_road", CsGba_InitHBlankRoad },
        { "update_hblank_road", CsGba_UpdateHBlankRoad },
        { "clear_hblank", CsGba_ClearHBlank },
        { "notif_begin", CsGba_NotifBegin },
        { "notif_step", CsGba_NotifStep },
        { "notif_draw", CsGba_NotifDraw },
        { "notif_has_chars", CsGba_NotifHasChars },
        { "notif_clear", CsGba_NotifClear },
        { "portrait_spawn", CsGba_PortraitSpawn },
        { "portrait_update", CsGba_PortraitUpdate },
        { "portrait_close", CsGba_PortraitClose },
        { "stop_all_audio", CsGba_StopAllAudio },
        { "play_m4a", CsGba_PlayM4a },
        { "fade_m4a", CsGba_FadeM4a },
        { "set_opening_skippable", CsGba_SetOpeningSkippable },
        { "get_stage_info", CsGba_GetStageInfo },
        { "pressed_a", CsGba_PressedA },
        { "pressed_start", CsGba_PressedStart },
        { "opening_roster", CsGba_OpeningRoster },
        { "teardown_stage_keep_cutscene", CsGba_TeardownStageKeepCutscene },
        { "save_reset_step", CsGba_SaveResetStep },
        { "finish_save_reset_to_title", CsGba_FinishSaveResetToTitle },
        { NULL, NULL },
    };
    luaL_setfuncs(L, kCsGbaMethods, 0);

    if (luaL_newmetatable(L, MT_CUTSCENE_SPRITE)) {
        static const luaL_Reg kSprMethods[] = {
            { "set_anim", GbaSprite_SetAnim },
            { "set_pos", GbaSprite_SetPos },
            { "set_oam_flags", GbaSprite_SetOamFlags },
            { "set_frame_flags", GbaSprite_SetFrameFlags },
            { "or_frame_flags", GbaSprite_OrFrameFlags },
            { "clear_frame_flags", GbaSprite_ClearFrameFlags },
            { "set_colors_row", GbaSprite_SetColorsRow },
            { "reset_anim", GbaSprite_ResetAnim },
            { "update", GbaSprite_Update },
            { "transform", GbaSprite_Transform },
            { "display", GbaSprite_Display },
            { NULL, NULL },
        };
        luaL_newlib(L, kSprMethods);
        lua_setfield(L, -2, "__index");
        lua_pushboolean(L, 0);
        lua_setfield(L, -2, "__metatable");
    }
    lua_pop(L, 1);
}
