#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "global.h"
#include "core.h"
#include "flags.h"
#include "malloc_ewram.h"
#include "sprite.h"
#include "task.h"
#include "trig.h"
#include "constants/move_states.h"
#include "constants/zones.h"
#include "game/stage_clear_results.h"
#include "game/save.h"
#include "game/screen_fade.h"
#include "game/special_stage.h"
#include "game/sa3/stage/stage.h"
#include "game/shared/stage/player.h"
#include "lib/m4a/m4a.h"
#include "platform/shared/color_store.h"
#include "platform/shared/grow_list.h"
#include "platform/shared/misc_store.h"
#include "platform/shared/mod_audio.h"
#include "platform/shared/mod_characters.h"
#include "platform/shared/mod_content.h"
#include "platform/shared/mod_lua.h"
#include "platform/shared/mod_special_stage.h"
#include "platform/shared/mod_worlds.h"
#include "platform/shared/sprite_store.h"
#include "platform/shared/video_config.h"

#include "lauxlib.h"

extern void StageEntry_WarpToLevel(s16 level, s16 warpId);
extern bool32 SaveGame_WriteIfChanged(void);
extern s16 MathInterp_SampleBSplineS16(s16 *controlPoints, u16 position);

#define MODE_ID_MAX       64
#define MT_SPSTAGE_CTX    "sa3.SpecialStageCtx"
#define MT_SPSTAGE_SPR    "sa3.SpSprite"
#define SPSTAGE_BG_POOL   8
#define SPSTAGE_PROJ_ROWS MAX_DISPLAY_HEIGHT

typedef struct {
    char id[MODE_ID_MAX];
    int defRef;
    int ownerMod;
    bool8 used;
    bool8 disabled;
    bool8 luaHooksModified;
} ModeEntry;

typedef struct {
    const char *name;
    const char *what;
    GrowList entries; /* ModeEntry */
    NameIndex index;
    int activeIdx;
    int activeStateRef;
    bool8 ready;
} ModeReg;

enum {
    MREG_SPECIAL = 0,
    MREG_BONUS,
    MREG_MP,
    MREG_COUNT
};

typedef enum {
    SP_FINISH_STOP = 0,
    SP_FINISH_HUB,
    SP_FINISH_EXTRA_UNLOCK,
    SP_FINISH_NEXT_ZONE,
    SP_FINISH_RETRY,
    SP_FINISH_TITLE,
} SpFinishAction;

typedef struct {
    SpFinishAction action;
    s16 zone;
    s16 character;
    s16 level;
    s16 warpId;
    u8 collectedEmeralds;
    bool8 hasZone;
    bool8 hasCharacter;
    bool8 hasCollectedEmeralds;
    bool8 hasLevel;
    bool8 hasWarpId;
    bool8 doSave;
} SpFinishReq;

typedef struct {
    int entryIdx;
    u32 gen;
    int stateRef;
    int paramsRef;
    struct TaskNode *task;
    s16 characterSlot;
    s16 zone;
    u8 collectedEmeralds;
    bool8 isSpecialSelect;
    bool8 exiting;
    bool8 closing;
    bool8 pendingFinish;
    SpFinishReq finishReq;

    /* Status flags for headless / engine inspection */
    bool8 mode2Active;
    bool8 canPause;
    bool8 inResults;

    /* Hardware fade state */
    ScreenFadeState fade;

    /* Mode-7 HBlank DMA & perspective projection state (allocated in EWRAM) */
    BossClearFloorAffine *hblankRows;
    s32 *projInvZ;
    PointS32 *projRowBounds;
    s16 layoutW;
    s16 layoutH;
    s16 layoutCenterX;
    s16 layoutPlayerY;
    s16 layoutScale;
    u8 layoutVanishY;
    u8 layoutHorizonY;
    u8 layoutBinStep;
    u8 layoutBinMid;
    bool8 floorActive;

    /* Background descriptor ring for BgLayer_RenderTilemap */
    BgLayerState bgPool[SPSTAGE_BG_POOL];
    u32 bgCursor;
} LuaSpStageHost;

typedef struct {
    LuaSpStageHost *host;
    u32 gen;
} SpStageCtxUd;

typedef struct {
    SpriteInstance spr;
    HitboxSlot extraHitboxes[15];
} SpSpriteUd;

static ModeReg sMRegs[MREG_COUNT] = {
    { "special_stage", "special stage", { 0 }, { 0 }, -1, LUA_NOREF, FALSE },
    { "bonus_games", "bonus game", { 0 }, { 0 }, -1, LUA_NOREF, FALSE },
    { "mp_modes", "multiplayer mode", { 0 }, { 0 }, -1, LUA_NOREF, FALSE },
};
static bool8 sMFreezeReg = FALSE;
static LuaSpStageHost *sActiveSpecialHost = NULL;
static u32 sSpecialGenCounter = 1;

/* Bonus-game C integration result mailbox */
static bool8 sBonusStartedFromC = FALSE;
static bool8 sBonusResultReady = FALSE;
static bool8 sBonusHasLives = FALSE;
static bool8 sBonusHasWarp = FALSE;
static s32 sBonusLives = 0;
static u8 sBonusWarpId = 0;
static bool8 sBonusSkipFade = FALSE;

#define MENTRY(r, i) GROW_LIST_AT(&(r)->entries, ModeEntry, (i))

static const char *ModeNameOf(void *ud, u32 i)
{
    ModeReg *r = (ModeReg *)ud;
    return (i < r->entries.count) ? MENTRY(r, i)->id : "";
}

static void FreezeMRegs(void)
{
    for (int k = 0; k < MREG_COUNT; k++) {
        if (sMRegs[k].ready) {
            GrowList_Freeze(&sMRegs[k].entries);
        }
    }
}

static void UnfreezeMRegs(void)
{
    for (int k = 0; k < MREG_COUNT; k++) {
        if (sMRegs[k].ready) {
            sMRegs[k].entries.frozen = FALSE;
        }
    }
}

static void EnsureMReg(int kind)
{
    ModeReg *r = &sMRegs[kind];
    if (!sMFreezeReg) {
        sMFreezeReg = TRUE;
        ModLimits_RegisterFreeze(FreezeMRegs, UnfreezeMRegs);
    }
    if (!r->ready) {
        r->ready = TRUE;
        r->activeIdx = -1;
        r->activeStateRef = LUA_NOREF;
        GrowList_Init(&r->entries, sizeof(ModeEntry), GROW_LIST_CEILING, r->name);
        NameIndex_Init(&r->index);
    }
}

static int FindMode(ModeReg *r, const char *id)
{
    int idx;
    if (id == NULL || id[0] == '\0') {
        return -1;
    }
    idx = (int)NameIndex_Get(&r->index, id, ModeNameOf, r);
    return (idx >= 0 && (u32)idx < r->entries.count && MENTRY(r, idx)->used) ? idx : -1;
}

static void DeepCopyM(lua_State *L, int idx, int depth)
{
    idx = lua_absindex(L, idx);
    if (!lua_istable(L, idx) || depth > 16) {
        lua_pushvalue(L, idx);
        return;
    }
    luaL_checkstack(L, 8, "DeepCopyM");
    lua_newtable(L);
    int dst = lua_gettop(L);
    lua_pushnil(L);
    while (lua_next(L, idx) != 0) {
        int valIdx = lua_gettop(L);
        lua_pushvalue(L, -2);
        DeepCopyM(L, valIdx, depth + 1);
        lua_settable(L, dst);
        lua_pop(L, 1);
    }
}

static void DeepMergeM(lua_State *L, int dstIdx, int srcIdx, int depth)
{
    dstIdx = lua_absindex(L, dstIdx);
    srcIdx = lua_absindex(L, srcIdx);
    if (!lua_istable(L, dstIdx) || !lua_istable(L, srcIdx) || depth > 16) {
        return;
    }
    luaL_checkstack(L, 8, "DeepMergeM");
    lua_pushnil(L);
    while (lua_next(L, srcIdx) != 0) {
        int valIdx = lua_gettop(L);
        if (Content_IsNone(L, valIdx)) {
            lua_pushvalue(L, -2);
            lua_pushnil(L);
            lua_settable(L, dstIdx);
        } else if (lua_istable(L, valIdx) && lua_rawlen(L, valIdx) == 0) {
            lua_pushvalue(L, -2);
            lua_gettable(L, dstIdx);
            if (lua_istable(L, -1)) {
                DeepMergeM(L, lua_gettop(L), valIdx, depth + 1);
                lua_pop(L, 1);
            } else {
                lua_pop(L, 1);
                lua_pushvalue(L, -2);
                DeepCopyM(L, valIdx, depth + 1);
                lua_settable(L, dstIdx);
            }
        } else {
            lua_pushvalue(L, -2);
            DeepCopyM(L, valIdx, depth + 1);
            lua_settable(L, dstIdx);
        }
        lua_pop(L, 1);
    }
}

static bool32 PushDefCallback(lua_State *L, int defIdx, const char *primary, const char *fallback)
{
    lua_getfield(L, defIdx, primary);
    if (lua_isfunction(L, -1)) {
        return TRUE;
    }
    lua_pop(L, 1);
    if (fallback != NULL) {
        lua_getfield(L, defIdx, fallback);
        if (lua_isfunction(L, -1)) {
            return TRUE;
        }
        lua_pop(L, 1);
    }
    return FALSE;
}

static int ResolveAnimArg(lua_State *L, int argIdx)
{
    if (lua_type(L, argIdx) == LUA_TSTRING) {
        return SpriteStore_FindAnim(lua_tostring(L, argIdx));
    }
    if (lua_isinteger(L, argIdx) || lua_isnumber(L, argIdx)) {
        return (int)lua_tointeger(L, argIdx);
    }
    return -1;
}

static int ResolveAudioArg(lua_State *L, int argIdx)
{
    if (lua_type(L, argIdx) == LUA_TSTRING) {
        return ModAudio_FindCue(lua_tostring(L, argIdx));
    }
    if (lua_isinteger(L, argIdx) || lua_isnumber(L, argIdx)) {
        return (int)lua_tointeger(L, argIdx);
    }
    return MOD_AUDIO_NO_CUE;
}

static s16 EvalSplineTable(lua_State *L, int tblIdx, u16 t)
{
    s16 buf[32];
    memset(buf, 0, sizeof(buf));
    tblIdx = lua_absindex(L, tblIdx);
    luaL_checktype(L, tblIdx, LUA_TTABLE);
    lua_Integer n = (lua_Integer)lua_rawlen(L, tblIdx);
    if (n > 32) {
        n = 32;
    }
    for (lua_Integer i = 1; i <= n; i++) {
        lua_rawgeti(L, tblIdx, i);
        buf[i - 1] = (s16)lua_tointeger(L, -1);
        lua_pop(L, 1);
    }
    return MathInterp_SampleBSplineS16(buf, t);
}

/* ============================== Hardware Helpers ============================== */

static inline void WriteDmaIoXY(BossClearFloorAffine *row, s32 x, s32 y)
{
    u32 ux = (u32)x;
    u32 uy = (u32)y;
    row->originXLow = (s16)(ux & 0xFFFFu);
    row->originXHigh = (s16)((ux >> 16) & 0xFFFFu);
    row->originYLow = (s16)(uy & 0xFFFFu);
    row->originYHigh = (s16)((uy >> 16) & 0xFFFFu);
}

static bool32 EnsureHostFloorBuffers(LuaSpStageHost *host)
{
    if (host->hblankRows == NULL) {
        host->hblankRows = (BossClearFloorAffine *)EwramHeap_Acquire((u32)(SPSTAGE_PROJ_ROWS * sizeof(BossClearFloorAffine)));
        if (host->hblankRows == NULL) {
            return FALSE;
        }
        for (int k = 0; k < SPSTAGE_PROJ_ROWS; k++) {
            host->hblankRows[k].affineA = 0x100;
            host->hblankRows[k].affineB = 0;
            host->hblankRows[k].affineC = 0;
            host->hblankRows[k].affineD = 0x100;
            WriteDmaIoXY(&host->hblankRows[k], 0, k << 8);
        }
    }
    if (host->projInvZ == NULL) {
        host->projInvZ = (s32 *)EwramHeap_Acquire((u32)(SPSTAGE_PROJ_ROWS * sizeof(s32)));
        if (host->projInvZ == NULL) {
            return FALSE;
        }
    }
    if (host->projRowBounds == NULL) {
        host->projRowBounds = (PointS32 *)EwramHeap_Acquire((u32)(SPSTAGE_PROJ_ROWS * sizeof(PointS32)));
        if (host->projRowBounds == NULL) {
            return FALSE;
        }
    }
    return TRUE;
}

static void UpdateHostProjectionLayout(LuaSpStageHost *host, s16 fovScale)
{
    if (!EnsureHostFloorBuffers(host)) {
        return;
    }
    if (fovScale <= 0) {
        fovScale = 64;
    }
    s16 w = (s16)DISPLAY_WIDTH;
    s16 h = (s16)DISPLAY_HEIGHT;
    if (h > SPSTAGE_PROJ_ROWS) {
        h = SPSTAGE_PROJ_ROWS;
    }
    if (host->layoutW == w && host->layoutH == h && host->layoutScale == fovScale) {
        return;
    }

    host->layoutW = w;
    host->layoutH = h;
    host->layoutScale = fovScale;
    host->layoutCenterX = (s16)(w / 2);
    host->layoutPlayerY = (s16)(h - 20);
    host->layoutVanishY = (u8)((40 * (s32)h) / 160);
    host->layoutHorizonY = (u8)((60 * (s32)h) / 160);

    s32 halfSpan = ((s32)(h - 1) - (s32)host->layoutHorizonY) >> 1;
    s16 step = 1;
    while (step < halfSpan && step < 128) {
        step *= 2;
    }
    host->layoutBinStep = (u8)step;
    host->layoutBinMid = (u8)((s32)host->layoutHorizonY + halfSpan);

    s32 num = (s32)((u32)(s32)(host->layoutPlayerY - (s16)host->layoutVanishY) << 16);
    for (int i = 0; i < SPSTAGE_PROJ_ROWS; i++) {
        s32 v = i - (s32)host->layoutVanishY;
        host->projInvZ[i] = (v == 0) ? 0 : (num / v);
    }
    for (int j = host->layoutHorizonY; j < SPSTAGE_PROJ_ROWS; j++) {
        s32 invScaled = (s32)(((s64)host->projInvZ[j] * (s64)fovScale) >> 8);
        s64 v0 = (s64)(-host->layoutCenterX) * (s64)invScaled;
        s64 v = (s64)(-(host->layoutPlayerY - j));
        s64 t2 = (s64)invScaled * v;
        host->projRowBounds[j].x = (s32)(((-v0 * 2) >> 8) * (s64)fovScale);
        host->projRowBounds[j].y = (s32)(((-t2 * 4) >> 8) * (s64)fovScale);
    }
}

static void SpStage_DisplayAffineSprite(SpriteInstance *s)
{
    const SpriteFrame *frame = SpriteGetFrame(s);
    if (frame == NULL) {
        return;
    }
    s->subFrameCount = 1;
    s32 x = s->x - (frame->width >> 1);
    s32 y = s->y - (frame->height >> 1);
    OamData *oam = SpriteOam_Claim(SPRITE_READ_OAM_ORDER(s));
    if (oam == iwram_end) {
        return;
    }
    s->oamFirstSlot = gOamNodeNext - 1;
    oam->all.attr0 = (u16)((y & 0xFF) | 0x300);
    oam->all.attr1 = (u16)(((s->frameFlags & 0x1F) << 9) | (x & 0x1FF));
    oam->all.attr2 = (u16)((s->frameFlags & 0x3000) >> 2);
    OamSetExtXY(oam, x, y);
    OamSetPicture(oam, frame->picture, SpriteColorsOf(s), s->look, s->underwaterColors, s->underwaterLook,
                  (s->colors != COLORS_NONE) ? OAM_PICTURE_CHOSEN_COLORS : 0);
}

/* ============================== SpSprite Userdata ============================== */

static SpSpriteUd *CheckSpSprite(lua_State *L, int idx)
{
    return (SpSpriteUd *)luaL_checkudata(L, idx, MT_SPSTAGE_SPR);
}

static int SpSpr_SetAnim(lua_State *L)
{
    SpSpriteUd *ud = CheckSpSprite(L, 1);
    int anim = ResolveAnimArg(L, 2);
    if (anim < 0) {
        return 0;
    }
    SpriteInstance *s = &ud->spr;
    s->animId = (AnimIndex)anim;
    if (!lua_isnoneornil(L, 3)) {
        s->variant = (u8)luaL_checkinteger(L, 3);
    }
    if (!lua_isnoneornil(L, 4)) {
        s32 spd = (s32)luaL_checkinteger(L, 4);
        s->playbackRate = (spd < 0) ? (u8)SPRITE_PLAYBACK_RATE(1.0) : (u8)spd;
    }
    if (!lua_isnoneornil(L, 5)) {
        s->frameFlags = (u32)luaL_checkinteger(L, 5);
    }
    if (lua_toboolean(L, 6)) {
        s->lastAnimId = (u16)-1;
        s->lastVariantId = (u8)-1;
    }
    return 0;
}

static int SpSpr_ResetAnim(lua_State *L)
{
    SpSpriteUd *ud = CheckSpSprite(L, 1);
    ud->spr.lastAnimId = (u16)-1;
    ud->spr.lastVariantId = (u8)-1;
    return 0;
}

static int SpSpr_SetFlags(lua_State *L)
{
    SpSpriteUd *ud = CheckSpSprite(L, 1);
    ud->spr.frameFlags = (u32)luaL_checkinteger(L, 2);
    return 0;
}

static int SpSpr_GetFlags(lua_State *L)
{
    SpSpriteUd *ud = CheckSpSprite(L, 1);
    lua_pushinteger(L, (lua_Integer)ud->spr.frameFlags);
    return 1;
}

static int SpSpr_SetOamOrder(lua_State *L)
{
    SpSpriteUd *ud = CheckSpSprite(L, 1);
    s16 order = (s16)luaL_checkinteger(L, 2);
    ud->spr.oamOrderBits = (s16)SPRITE_OAM_ORDER_BITS(order);
    return 0;
}

static int SpSpr_SetOamFlags(lua_State *L)
{
    SpSpriteUd *ud = CheckSpSprite(L, 1);
    ud->spr.oamOrderBits = (s16)luaL_checkinteger(L, 2);
    return 0;
}

static int SpSpr_SetColors(lua_State *L)
{
    SpSpriteUd *ud = CheckSpSprite(L, 1);
    if (lua_isnoneornil(L, 2)) {
        ud->spr.colors = COLORS_NONE;
    } else {
        ud->spr.colors = Colors_Find(luaL_checkstring(L, 2));
    }
    return 0;
}

static int SpSpr_SetLook(lua_State *L)
{
    SpSpriteUd *ud = CheckSpSprite(L, 1);
    if (lua_isnoneornil(L, 2)) {
        ud->spr.look = LOOK_NONE;
    } else {
        ud->spr.look = Look_Find(luaL_checkstring(L, 2));
    }
    return 0;
}

static int SpSpr_Update(lua_State *L)
{
    SpSpriteUd *ud = CheckSpSprite(L, 1);
    SpriteAnim_Step(&ud->spr);
    lua_pushboolean(L, (ud->spr.frameFlags & FRAME_BIT_MASK_ANIM_OVER) != 0 ? 1 : 0);
    return 1;
}

static int SpSpr_Draw(lua_State *L)
{
    SpSpriteUd *ud = CheckSpSprite(L, 1);
    SpriteInstance *s = &ud->spr;
    s->x = (s16)luaL_checkinteger(L, 2);
    s->y = (s16)luaL_checkinteger(L, 3);
    if (!lua_isnoneornil(L, 4)) {
        s->oamOrderBits = (s16)SPRITE_OAM_ORDER_BITS((s16)luaL_checkinteger(L, 4));
    }
    SpriteDraw_Emit(s);
    return 0;
}

static int SpSpr_DrawTransform(lua_State *L)
{
    SpSpriteUd *ud = CheckSpSprite(L, 1);
    SpriteInstance *s = &ud->spr;
    s16 x = (s16)luaL_checkinteger(L, 2);
    s16 y = (s16)luaL_checkinteger(L, 3);
    u16 rot10 = (u16)(luaL_checkinteger(L, 4) & 0x3FF);
    s16 sx = (s16)luaL_checkinteger(L, 5);
    s16 sy = (s16)luaL_checkinteger(L, 6);
    if (!lua_isnoneornil(L, 7)) {
        s->frameFlags = (u32)luaL_checkinteger(L, 7);
    }
    if (!lua_isnoneornil(L, 8)) {
        s->oamOrderBits = (s16)SPRITE_OAM_ORDER_BITS((s16)luaL_checkinteger(L, 8));
    }
    s->x = x;
    s->y = y;
    SpriteAffineParams tf;
    tf.rotation = rot10;
    tf.qScaleX = sx;
    tf.qScaleY = sy;
    tf.x = x;
    tf.y = y;
    SpriteXform_Apply(s, &tf);
    SpriteDraw_Emit(s);
    return 0;
}

static int SpSpr_DrawAffine(lua_State *L)
{
    SpSpriteUd *ud = CheckSpSprite(L, 1);
    int slot = (int)luaL_checkinteger(L, 2) & 0x1F;
    s16 x = (s16)luaL_checkinteger(L, 3);
    s16 y = (s16)luaL_checkinteger(L, 4);
    s16 pa = (s16)luaL_checkinteger(L, 5);
    s16 pb = (s16)luaL_checkinteger(L, 6);
    s16 pc = (s16)luaL_checkinteger(L, 7);
    s16 pd = (s16)luaL_checkinteger(L, 8);

    SpriteInstance tmp = ud->spr;
    tmp.x = x;
    tmp.y = y;
    if (!lua_isnoneornil(L, 9)) {
        tmp.oamOrderBits = (s16)SPRITE_OAM_ORDER_BITS((s16)luaL_checkinteger(L, 9));
    }
    if (!lua_isnoneornil(L, 10)) {
        tmp.frameFlags = ((u32)luaL_checkinteger(L, 10) & ~0x1Fu) | (u32)slot;
    } else {
        tmp.frameFlags = 0xC1060u | (u32)slot;
    }

    SpStage_DisplayAffineSprite(&tmp);

    int base = slot * 4;
    gOamShadow[base + 0].all.affineParam = (u16)pa;
    gOamShadow[base + 1].all.affineParam = (u16)pb;
    gOamShadow[base + 2].all.affineParam = (u16)pc;
    gOamShadow[base + 3].all.affineParam = (u16)pd;
    return 0;
}

/* ============================== SpecialStageCtx Userdata ============================== */

static bool32 SpHostValid(const SpStageCtxUd *ud)
{
    return ud != NULL && ud->host != NULL && ud->host == sActiveSpecialHost && !ud->host->closing
           && ud->host->gen == ud->gen;
}

static SpStageCtxUd *CheckSpCtx(lua_State *L, int idx)
{
    return (SpStageCtxUd *)luaL_checkudata(L, idx, MT_SPSTAGE_CTX);
}

static LuaSpStageHost *RequireActiveSpHost(lua_State *L, int idx)
{
    SpStageCtxUd *ud = CheckSpCtx(L, idx);
    if (!SpHostValid(ud)) {
        luaL_error(L, "special stage context is no longer active");
    }
    return ud->host;
}

static void PushSpCtx(lua_State *L, LuaSpStageHost *host)
{
    SpStageCtxUd *ud = (SpStageCtxUd *)lua_newuserdatauv(L, sizeof(SpStageCtxUd), 0);
    ud->host = host;
    ud->gen = host ? host->gen : 0;
    luaL_setmetatable(L, MT_SPSTAGE_CTX);
}

static int SpCtx_Viewport(lua_State *L)
{
    (void)CheckSpCtx(L, 1);
    lua_pushinteger(L, (lua_Integer)DISPLAY_WIDTH);
    lua_pushinteger(L, (lua_Integer)DISPLAY_HEIGHT);
    lua_pushinteger(L, (lua_Integer)DISPLAY_CENTER_X);
    lua_pushinteger(L, (lua_Integer)DISPLAY_CENTER_Y);
    return 4;
}

static int SpCtx_SetStatus(lua_State *L)
{
    LuaSpStageHost *host = RequireActiveSpHost(L, 1);
    luaL_checktype(L, 2, LUA_TTABLE);

    lua_getfield(L, 2, "mode2_active");
    if (!lua_isnil(L, -1)) {
        host->mode2Active = lua_toboolean(L, -1) ? TRUE : FALSE;
    }
    lua_pop(L, 1);

    lua_getfield(L, 2, "can_pause");
    if (!lua_isnil(L, -1)) {
        host->canPause = lua_toboolean(L, -1) ? TRUE : FALSE;
    }
    lua_pop(L, 1);

    lua_getfield(L, 2, "in_results");
    if (!lua_isnil(L, -1)) {
        host->inResults = lua_toboolean(L, -1) ? TRUE : FALSE;
    }
    lua_pop(L, 1);

    lua_getfield(L, 2, "stage_state");
    if (lua_isinteger(L, -1) || lua_isnumber(L, -1)) {
        gStageData.stageState = (u8)lua_tointeger(L, -1);
    }
    lua_pop(L, 1);
    return 0;
}

static int SpCtx_GetStatus(lua_State *L)
{
    LuaSpStageHost *host = RequireActiveSpHost(L, 1);
    lua_createtable(L, 0, 4);
    lua_pushboolean(L, host->mode2Active ? 1 : 0);
    lua_setfield(L, -2, "mode2_active");
    lua_pushboolean(L, host->canPause ? 1 : 0);
    lua_setfield(L, -2, "can_pause");
    lua_pushboolean(L, host->inResults ? 1 : 0);
    lua_setfield(L, -2, "in_results");
    lua_pushinteger(L, (lua_Integer)gStageData.stageState);
    lua_setfield(L, -2, "stage_state");
    return 1;
}

static int SpCtx_SetStageState(lua_State *L)
{
    (void)RequireActiveSpHost(L, 1);
    gStageData.stageState = (u8)luaL_checkinteger(L, 2);
    return 0;
}

static int SpCtx_SetMode(lua_State *L)
{
    (void)RequireActiveSpHost(L, 1);
    gDisplayControl = (u16)luaL_checkinteger(L, 2);
    return 0;
}

static int SpCtx_GetMode(lua_State *L)
{
    (void)CheckSpCtx(L, 1);
    lua_pushinteger(L, (lua_Integer)gDisplayControl);
    return 1;
}

static int SpCtx_SetBgCnt(lua_State *L)
{
    (void)RequireActiveSpHost(L, 1);
    int layer = (int)luaL_checkinteger(L, 2);
    if (layer < 0 || layer >= BG_SLOT_COUNT) {
        return luaL_error(L, "ss:set_bgcnt: layer must be 0..3");
    }
    gBgControlRegs[layer] = (u16)luaL_checkinteger(L, 3);
    return 0;
}

static int SpCtx_SetBgScroll(lua_State *L)
{
    (void)RequireActiveSpHost(L, 1);
    int layer = (int)luaL_checkinteger(L, 2);
    if (layer < 0 || layer >= BG_SLOT_COUNT) {
        return luaL_error(L, "ss:set_bg_scroll: layer must be 0..3");
    }
    gBgScrollShadow[layer][0] = (s16)luaL_checkinteger(L, 3);
    gBgScrollShadow[layer][1] = (s16)luaL_checkinteger(L, 4);
    return 0;
}

static int SpCtx_ClearBgScreen(lua_State *L)
{
    (void)RequireActiveSpHost(L, 1);
    int screenBase = (int)luaL_checkinteger(L, 2);
    u32 sizeBytes = (u32)luaL_optinteger(L, 3, 0x800);
    if (screenBase < 0 || screenBase > 31) {
        return luaL_error(L, "ss:clear_bg_screen: screen_base must be 0..31");
    }
    u32 maxBytes = (u32)((32 - screenBase) * 0x800);
    if (sizeBytes > maxBytes) {
        sizeBytes = maxBytes;
    }
    DmaFill16(3, 0, BG_SCREEN_ADDR(screenBase), sizeBytes);
    return 0;
}

static int SpCtx_SetBgSpriteBounds(lua_State *L)
{
    (void)RequireActiveSpHost(L, 1);
    int layer = (int)luaL_checkinteger(L, 2);
    if (layer < 0 || layer >= BG_SLOT_COUNT) {
        return luaL_error(L, "ss:set_bg_sprite_bounds: layer must be 0..3");
    }
    gBgFillTiles[layer] = (u8)luaL_checkinteger(L, 3);
    gBgFillRects[layer][0] = (u8)luaL_checkinteger(L, 4);
    gBgFillRects[layer][1] = (u8)luaL_checkinteger(L, 5);
    gBgFillRects[layer][2] = (u8)luaL_checkinteger(L, 6);
    gBgFillRects[layer][3] = (u8)luaL_checkinteger(L, 7);
    return 0;
}

static int SpCtx_SetBg(lua_State *L)
{
    LuaSpStageHost *host = RequireActiveSpHost(L, 1);
    int layer = (int)luaL_checkinteger(L, 2);
    u16 tilemapId = (u16)luaL_checkinteger(L, 3);
    s32 charBase = (s32)luaL_checkinteger(L, 4);
    s32 screenBase = (s32)luaL_checkinteger(L, 5);
    u16 tilesX = (u16)luaL_checkinteger(L, 6);
    u16 tilesY = (u16)luaL_checkinteger(L, 7);
    u16 flags = (u16)luaL_optinteger(L, 8, (lua_Integer)BGLAYER_FLAGS_SLOT(layer));
    bool32 hasBgCnt = !lua_isnoneornil(L, 9);
    u16 bgCnt = hasBgCnt ? (u16)luaL_checkinteger(L, 9) : 0;
    u16 scrollX = (u16)luaL_optinteger(L, 10, 0);
    u16 scrollY = (u16)luaL_optinteger(L, 11, 0);
    u8 palOff = (u8)luaL_optinteger(L, 12, 0);

    if (layer < 0 || layer >= BG_SLOT_COUNT) {
        return luaL_error(L, "ss:set_bg: layer must be 0..3");
    }
    if (charBase < 0 || charBase > 3 || screenBase < 0 || screenBase > 31) {
        return luaL_error(L, "ss:set_bg: invalid char_base (%d) or screen_base (%d)", (int)charBase, (int)screenBase);
    }
    if (hasBgCnt) {
        gBgControlRegs[layer] = bgCnt;
    }
    if (!lua_isnoneornil(L, 10)) {
        gBgScrollShadow[layer][0] = (s16)scrollX;
    }
    if (!lua_isnoneornil(L, 11)) {
        gBgScrollShadow[layer][1] = (s16)scrollY;
    }

    BgLayerState *bg = &host->bgPool[host->bgCursor++ & (SPSTAGE_BG_POOL - 1)];
    memset(bg, 0, sizeof(*bg));
    bg->tileGfx.dstAddr = BG_CHAR_ADDR(charBase);
    bg->tileGfx.animId = 0;
    bg->vramMap = BG_SCREEN_ADDR(screenBase);
    bg->mapAssetId = tilemapId;
    bg->viewTilesX = tilesX;
    bg->viewTilesY = tilesY;
    bg->paletteOffset = palOff;
    bg->flags = (u16)((flags & ~BGLAYER_FLAGS_SLOT_MASK) | ((u16)layer & BGLAYER_FLAGS_SLOT_MASK));
    bg->scrollX = scrollX;
    bg->scrollY = scrollY;
    BgLayer_RenderTilemap(bg);
    return 0;
}

static int SpCtx_PadAffineTilemapEdges(lua_State *L)
{
    (void)RequireActiveSpHost(L, 1);
    int screenBase = (int)luaL_optinteger(L, 2, 16);
    if (screenBase < 0 || screenBase > 24) {
        return luaL_error(L, "ss:pad_affine_tilemap_edges: screen_base must be 0..24");
    }
    u8 *bgMap = (u8 *)BG_SCREEN_ADDR(screenBase);
    if (bgMap[64 * 128 + 16] != 9 && bgMap[64 * 128 + 0] == 9) {
        for (s32 r = 64; r < 128; r++) {
            u8 *row = &bgMap[r * 128];
            for (s32 c = 0; c < 16; c++) {
                row[c] = row[16 + (c & 7)];
            }
            for (s32 c = 88; c < 128; c++) {
                row[c] = row[16 + (c & 7)];
            }
        }
    }
    return 0;
}

static int ResolveBgAffineSlot(lua_State *L, int argIdx)
{
    int v = (int)luaL_checkinteger(L, argIdx);
    if (v == 0 || v == 2) {
        return 0;
    }
    if (v == 1 || v == 3) {
        return 1;
    }
    return luaL_error(L, "bg_slot must be 0/2 (BG2) or 1/3 (BG3)");
}

static int SpCtx_SetBgAffine(lua_State *L)
{
    (void)RequireActiveSpHost(L, 1);
    int slot = ResolveBgAffineSlot(L, 2);
    u16 rot10 = (u16)(luaL_checkinteger(L, 3) & 0x3FF);
    s16 sx = (s16)luaL_checkinteger(L, 4);
    s16 sy = (s16)luaL_checkinteger(L, 5);
    s16 texCx = (s16)luaL_checkinteger(L, 6);
    s16 texCy = (s16)luaL_checkinteger(L, 7);
    s16 scrX = (s16)luaL_checkinteger(L, 8);
    s16 scrY = (s16)luaL_checkinteger(L, 9);
    BgLayer_ComputeAffineReg(rot10, sx, sy, texCx, texCy, scrX, scrY, &gBgAffineParams[slot]);
    return 0;
}

static int SpCtx_SetBgAffineRaw(lua_State *L)
{
    (void)RequireActiveSpHost(L, 1);
    int slot = ResolveBgAffineSlot(L, 2);
    gBgAffineParams[slot].dxPerCol = (s16)luaL_checkinteger(L, 3);
    gBgAffineParams[slot].dxPerRow = (s16)luaL_checkinteger(L, 4);
    gBgAffineParams[slot].dyPerCol = (s16)luaL_checkinteger(L, 5);
    gBgAffineParams[slot].pd = (s16)luaL_checkinteger(L, 6);
    gBgAffineParams[slot].x = (s32)luaL_checkinteger(L, 7);
    gBgAffineParams[slot].y = (s32)luaL_checkinteger(L, 8);
    return 0;
}

static int SpCtx_UpdateFloorHBlank(lua_State *L)
{
    LuaSpStageHost *host = RequireActiveSpHost(L, 1);
    s32 camXQ16 = (s32)luaL_checkinteger(L, 2);
    s32 scrollZQ16 = (s32)luaL_checkinteger(L, 3);
    u16 angle10 = (u16)(luaL_checkinteger(L, 4) & 0x3FF);
    s32 camYQ8 = (s32)luaL_checkinteger(L, 5);
    s16 fovScale = (s16)luaL_optinteger(L, 6, 64);

    UpdateHostProjectionLayout(host, fovScale);
    if (host->hblankRows == NULL || host->projInvZ == NULL) {
        return 0;
    }

    s32 dispW = (s32)DISPLAY_WIDTH;
    s32 dispH = (s32)DISPLAY_HEIGHT;
    if (dispH > SPSTAGE_PROJ_ROWS) {
        dispH = SPSTAGE_PROJ_ROWS;
    }

    s16 camY = (s16)(camYQ8 >> 8);
    if (camY < 20) {
        camY = 20;
    } else if (camY > 120) {
        camY = 120;
    }

    s32 sinVal = (s32)SIN(angle10) * 4;
    s32 cosVal = (s32)COS(angle10) * 4;
    s16 gbaHorizon = (s16)(((120 - (s32)camY) >> 2) + 60);
    s16 horizonRow = (s16)(((s32)gbaHorizon * dispH) / 160);
    if (horizonRow < 1) {
        horizonRow = 1;
    }
    if (horizonRow > dispH) {
        horizonRow = (s16)dispH;
    }

    BossClearFloorAffine *rows = host->hblankRows;
    s32 y = 0;

    if (dispW == 240 && dispH == 160) {
        s32 skyRow = 90 - (s32)horizonRow;
        while (y < horizonRow) {
            rows[y].affineA = 0x100;
            rows[y].affineB = 0;
            rows[y].affineC = 0;
            rows[y].affineD = 0x100;
            WriteDmaIoXY(&rows[y], 0, (s32)((u32)(skyRow & 0xFF) << 8));
            y++;
            skyRow++;
        }
    } else {
        s32 stepW = (240 << 8) / dispW;
        s32 stepH = ((s32)gbaHorizon << 8) / (s32)horizonRow;
        s32 skyStep = (stepW < stepH) ? stepW : stepH;
        if (skyStep < 1) {
            skyStep = 1;
        }
        s32 xStartQ8 = (120 << 8) - ((s32)host->layoutCenterX * skyStep);
        if (xStartQ8 < 0) {
            xStartQ8 = 0;
        }
        while (y < horizonRow) {
            s32 yTexQ8 = (90 << 8) - (((s32)horizonRow - y) * skyStep);
            if (yTexQ8 < 0) {
                yTexQ8 = 0;
            }
            rows[y].affineA = (s16)skyStep;
            rows[y].affineB = 0;
            rows[y].affineC = 0;
            rows[y].affineD = (s16)skyStep;
            WriteDmaIoXY(&rows[y], xStartQ8, yTexQ8);
            y++;
        }
    }

    s32 lutRow = (s32)host->layoutHorizonY;
    s32 negSin = -sinVal;
    while (y < dispH) {
        s32 lutIdx = (lutRow < SPSTAGE_PROJ_ROWS) ? lutRow : (SPSTAGE_PROJ_ROWS - 1);
        s32 invMul = (s32)((s64)host->projInvZ[lutIdx] * (s64)host->layoutScale);
        s32 invShift8 = invMul >> 8;
        s32 invShift16 = invMul >> 16;
        s32 leftTerm = (s32)((s64)(-host->layoutCenterX) * (s64)invShift8);
        s32 depthTerm = (s32)((s64)(y - (s32)host->layoutPlayerY) * (s64)invShift8 * 2);

        s16 pa = (s16)(((s64)invShift16 * (s64)cosVal) >> 16);
        s16 pb = (s16)(((s64)sinVal * (s64)invShift16) >> 16);
        s16 pc = (s16)(((s64)invShift16 * (s64)negSin) >> 16);

        rows[y].affineA = pa;
        rows[y].affineB = pb;
        rows[y].affineC = pc;
        rows[y].affineD = pa;

        s32 d16 = depthTerm >> 16;
        s32 l16 = leftTerm >> 16;
        s32 vx = (s32)((s64)sinVal * (s64)d16 + (s64)l16 * (s64)cosVal + (s64)camXQ16);
        s32 vy = (s32)((s64)l16 * (s64)negSin + (s64)d16 * (s64)cosVal + (s64)scrollZQ16);

        s32 px = vx >> 8;
        s32 py = (s32)((((u32)vy << 8) >> 16) | 0x20000u);
        WriteDmaIoXY(&rows[y], px, py);

        y++;
        lutRow++;
    }

    gHBlankDmaBytes = sizeof(BossClearFloorAffine);
    gHBlankDmaDest = (void *)&REG_BG2PA;
    gHBlankScrollFront = host->hblankRows;
    gCoreFlags |= SYS_FLAG_HBLANK_BUFFER_COPY;
    host->floorActive = TRUE;
    return 0;
}

static int SpCtx_SetHBlankRow(lua_State *L)
{
    LuaSpStageHost *host = RequireActiveSpHost(L, 1);
    int y = (int)luaL_checkinteger(L, 2);
    if (y < 0 || y >= SPSTAGE_PROJ_ROWS) {
        return 0;
    }
    if (!EnsureHostFloorBuffers(host)) {
        return 0;
    }
    BossClearFloorAffine *row = &host->hblankRows[y];
    row->affineA = (s16)luaL_checkinteger(L, 3);
    row->affineB = (s16)luaL_checkinteger(L, 4);
    row->affineC = (s16)luaL_checkinteger(L, 5);
    row->affineD = (s16)luaL_checkinteger(L, 6);
    WriteDmaIoXY(row, (s32)luaL_checkinteger(L, 7), (s32)luaL_checkinteger(L, 8));
    return 0;
}

static int SpCtx_EnableHBlankAffine(lua_State *L)
{
    LuaSpStageHost *host = RequireActiveSpHost(L, 1);
    if (!EnsureHostFloorBuffers(host)) {
        return 0;
    }
    gHBlankDmaBytes = sizeof(BossClearFloorAffine);
    gHBlankDmaDest = (void *)&REG_BG2PA;
    gHBlankScrollFront = host->hblankRows;
    gCoreFlags |= SYS_FLAG_HBLANK_BUFFER_COPY;
    host->floorActive = TRUE;
    return 0;
}

static int SpCtx_ClearFloorHBlank(lua_State *L)
{
    LuaSpStageHost *host = RequireActiveSpHost(L, 1);
    gCoreFlags &= ~SYS_FLAG_HBLANK_BUFFER_COPY;
    if (host->hblankRows != NULL && gHBlankScrollFront == host->hblankRows) {
        gHBlankScrollFront = gHBlankScrollBuffers[0];
    }
    host->floorActive = FALSE;
    return 0;
}

static int SpCtx_Project3D(lua_State *L)
{
    LuaSpStageHost *host = RequireActiveSpHost(L, 1);
    s32 objXQ16 = (s32)luaL_checkinteger(L, 2);
    s32 objYQ16 = (s32)luaL_checkinteger(L, 3);
    s32 objZQ12 = (s32)luaL_checkinteger(L, 4);
    s32 camXQ16 = (s32)luaL_checkinteger(L, 5);
    s32 camYQ16 = (s32)luaL_checkinteger(L, 6);
    s32 angle10 = (s32)luaL_checkinteger(L, 7);
    s16 halfW = (s16)luaL_optinteger(L, 8, 8);
    s16 halfH = (s16)luaL_optinteger(L, 9, 8);
    s16 depthBias = (s16)luaL_optinteger(L, 10, 5);
    s32 horizonShiftY = (s32)luaL_optinteger(L, 11, 0);

    UpdateHostProjectionLayout(host, host->layoutScale > 0 ? host->layoutScale : 64);
    if (host->projInvZ == NULL || host->projRowBounds == NULL) {
        lua_pushnil(L);
        return 1;
    }

    s32 dispH = (s32)DISPLAY_HEIGHT;
    if (dispH > SPSTAGE_PROJ_ROWS) {
        dispH = SPSTAGE_PROJ_ROWS;
    }

    s32 negAng = TRIG_WRAP_ANGLE(-angle10);
    s32 s4 = (s32)SIN(negAng) * 4;
    s32 c6 = (s32)COS(negAng) >> 6;
    s32 dx = camXQ16 - objXQ16;
    s32 dy = camYQ16 - objYQ16;
    s32 rx = (s32)((((s64)(s4 >> 8) * (s64)(dy >> 8)) + ((s64)c6 * (s64)(dx >> 8))) >> 2);
    s32 ry = (s32)((((s64)((-s4) >> 8) * (s64)(dx >> 8)) + ((s64)c6 * (s64)(dy >> 8))) >> 1);

    s32 yMin = host->projRowBounds[dispH - 1].y;
    s32 yMax = host->projRowBounds[host->layoutHorizonY].y;
    if (ry <= yMin || ry >= yMax) {
        lua_pushnil(L);
        return 1;
    }

    s16 step = (s16)host->layoutBinStep;
    s16 row = (s16)host->layoutBinMid;
    while (step != 0) {
        if (row > (s16)(dispH - 1)) {
            row = (s16)(row - (step >> 1));
        } else if (row < (s16)host->layoutHorizonY) {
            row = (s16)(row + (step >> 1));
        } else if (host->projRowBounds[row].y > ry) {
            row = (s16)(row + (step >> 1));
        } else if (host->projRowBounds[row].y < ry) {
            row = (s16)(row - (step >> 1));
        } else {
            break;
        }
        step >>= 1;
    }

    if (row < (s16)host->layoutHorizonY) {
        row = (s16)host->layoutHorizonY;
    } else if (row >= (s16)dispH) {
        row = (s16)(dispH - 1);
    }

    s32 halfWidthBound = host->projRowBounds[row].x >> 1;
    s32 minX = (s32)(((s64)(-halfWidthBound) * 9) >> 3);
    s32 maxX = (s32)(((s64)halfWidthBound * 9) >> 3);
    if (maxX == 0 || rx <= minX || rx >= maxX) {
        lua_pushnil(L);
        return 1;
    }

    s32 invZ = host->projInvZ[row];
    if (invZ == 0) {
        lua_pushnil(L);
        return 1;
    }

    s32 centerX = (s32)DISPLAY_CENTER_X - (s32)(((s64)rx * (s64)(((s32)DISPLAY_CENTER_X * 9) >> 3)) / (s64)maxX);
    s16 sx = (s16)(centerX - (s32)halfW);
    s16 sy = (s16)(((s32)row - (s32)halfH - (s32)(((s64)depthBias * 65536) / (s64)invZ)) + horizonShiftY);
    s16 zOff = (objZQ12 != 0) ? (s16)(((((s64)objZQ12 * 8) / (s64)invZ) * 9) >> 2) : 0;
    s16 scale = (s16)(invZ >> 8);

    lua_pushinteger(L, sx);
    lua_pushinteger(L, sy);
    lua_pushinteger(L, zOff);
    lua_pushinteger(L, scale);
    lua_pushinteger(L, 0);
    lua_pushinteger(L, 0);
    lua_pushinteger(L, scale);
    lua_pushinteger(L, row);
    return 8;
}

static int SpCtx_SetBlend(lua_State *L)
{
    (void)RequireActiveSpHost(L, 1);
    gBlendRegs.ctrlBits = (u16)luaL_checkinteger(L, 2);
    if (!lua_isnoneornil(L, 3)) {
        gBlendRegs.alphaWeights = (u16)luaL_checkinteger(L, 3);
    }
    if (!lua_isnoneornil(L, 4)) {
        gBlendRegs.fadeAmount = (u16)luaL_checkinteger(L, 4);
    }
    return 0;
}

static int SpCtx_SetWin(lua_State *L)
{
    (void)RequireActiveSpHost(L, 1);
    int winIdx = (int)luaL_checkinteger(L, 2);
    int x0 = (int)luaL_checkinteger(L, 3);
    int x1 = (int)luaL_checkinteger(L, 4);
    int y0 = (int)luaL_checkinteger(L, 5);
    int y1 = (int)luaL_checkinteger(L, 6);
    if (winIdx != 0 && winIdx != 1) {
        return luaL_error(L, "ss:set_win: win_idx must be 0 or 1");
    }
    if (x0 < 0) x0 = 0;
    if (x0 > 0xFFFF) x0 = 0xFFFF;
    if (x1 < 0) x1 = 0;
    if (x1 > 0xFFFF) x1 = 0xFFFF;
    if (y0 < 0) y0 = 0;
    if (y0 > 0xFFFF) y0 = 0xFFFF;
    if (y1 < 0) y1 = 0;
    if (y1 > 0xFFFF) y1 = 0xFFFF;
    if (winIdx == 0) {
        gWindowRegs[WINREG_WIN0H] = WIN_RANGE((u16)x0, (u16)x1);
        gWindowRegs[WINREG_WIN0V] = WIN_RANGE((u16)y0, (u16)y1);
    } else {
        gWindowRegs[WINREG_WIN1H] = WIN_RANGE((u16)x0, (u16)x1);
        gWindowRegs[WINREG_WIN1V] = WIN_RANGE((u16)y0, (u16)y1);
    }
    if (!lua_isnoneornil(L, 7)) {
        gWindowRegs[WINREG_WININ] = (winreg_t)luaL_checkinteger(L, 7);
    }
    if (!lua_isnoneornil(L, 8)) {
        gWindowRegs[WINREG_WINOUT] = (winreg_t)luaL_checkinteger(L, 8);
    }
    return 0;
}

static int SpCtx_SetWinIn(lua_State *L)
{
    (void)RequireActiveSpHost(L, 1);
    int win0Mask = (int)luaL_checkinteger(L, 2) & 0xFF;
    int win1Mask = (int)luaL_optinteger(L, 3, 0) & 0xFF;
    gWindowRegs[WINREG_WININ] = (winreg_t)((win1Mask << 8) | win0Mask);
    return 0;
}

static int SpCtx_SetWinOut(lua_State *L)
{
    (void)RequireActiveSpHost(L, 1);
    gWindowRegs[WINREG_WINOUT] = (winreg_t)luaL_checkinteger(L, 2);
    return 0;
}

static int SpCtx_StartFade(lua_State *L)
{
    LuaSpStageHost *host = RequireActiveSpHost(L, 1);
    host->fade.windowId = (s16)luaL_checkinteger(L, 2);
    host->fade.flags = (s16)luaL_checkinteger(L, 3);
    host->fade.level = (s16)luaL_checkinteger(L, 4);
    host->fade.speed = (s16)luaL_checkinteger(L, 5);
    host->fade.blendCtrlValue = (s16)luaL_checkinteger(L, 6);
    host->fade.blendAlphaValue = (s16)luaL_optinteger(L, 7, 0);
    return 0;
}

static int SpCtx_UpdateFade(lua_State *L)
{
    LuaSpStageHost *host = RequireActiveSpHost(L, 1);
    u8 res = ScreenFade_Advance(&host->fade);
    lua_pushstring(L, (res == FADE_STATE_ACTIVE) ? "running" : "complete");
    return 1;
}

static int SpCtx_Sprite(lua_State *L)
{
    (void)RequireActiveSpHost(L, 1);
    int anim = ResolveAnimArg(L, 2);
    if (anim < 0) {
        return luaL_error(L, "ss:sprite: unknown animation");
    }
    u8 variant = (u8)luaL_optinteger(L, 3, 0);

    SpSpriteUd *ud = (SpSpriteUd *)lua_newuserdatauv(L, sizeof(SpSpriteUd), 0);
    memset(&ud->spr, 0, sizeof(ud->spr));
    SpriteInstance *s = &ud->spr;
    s->animId = (AnimIndex)anim;
    s->variant = variant;
    s->lastAnimId = (u16)-1;
    s->lastVariantId = (u8)-1;
    s->playbackRate = (u8)SPRITE_PLAYBACK_RATE(1.0);
    s->oamOrderBits = 0;
    s->frameFlags = 0;
    s->colors = COLORS_NONE;
    s->look = LOOK_NONE;
    s->hitboxSlots[0].index = -1;

    bool32 noInitUpdate = FALSE;
    if (lua_istable(L, 4)) {
        lua_getfield(L, 4, "frame_flags");
        if (lua_isinteger(L, -1)) s->frameFlags = (u32)lua_tointeger(L, -1);
        lua_pop(L, 1);

        lua_getfield(L, 4, "oam_order");
        if (lua_isinteger(L, -1)) s->oamOrderBits = (s16)SPRITE_OAM_ORDER_BITS((s16)lua_tointeger(L, -1));
        lua_pop(L, 1);

        lua_getfield(L, 4, "oam_flags");
        if (lua_isinteger(L, -1)) s->oamOrderBits = (s16)lua_tointeger(L, -1);
        lua_pop(L, 1);

        lua_getfield(L, 4, "anim_speed");
        if (lua_isinteger(L, -1)) s->playbackRate = (u8)lua_tointeger(L, -1);
        lua_pop(L, 1);

        lua_getfield(L, 4, "x");
        if (lua_isinteger(L, -1)) s->x = (s16)lua_tointeger(L, -1);
        lua_pop(L, 1);

        lua_getfield(L, 4, "y");
        if (lua_isinteger(L, -1)) s->y = (s16)lua_tointeger(L, -1);
        lua_pop(L, 1);

        lua_getfield(L, 4, "flip_h");
        if (lua_toboolean(L, -1)) s->frameFlags |= FRAME_BIT_MASK_X_FLIP;
        lua_pop(L, 1);

        lua_getfield(L, 4, "flip_v");
        if (lua_toboolean(L, -1)) s->frameFlags |= FRAME_BIT_MASK_Y_FLIP;
        lua_pop(L, 1);

        lua_getfield(L, 4, "priority");
        if (lua_isinteger(L, -1)) {
            s->frameFlags = (s->frameFlags & ~FRAME_BIT_MASK_PRIORITY)
                            | FRAME_BIT_FIELD(PRIORITY, (u32)lua_tointeger(L, -1) & 3u);
        }
        lua_pop(L, 1);

        lua_getfield(L, 4, "colors");
        if (lua_type(L, -1) == LUA_TSTRING) s->colors = Colors_Find(lua_tostring(L, -1));
        lua_pop(L, 1);

        lua_getfield(L, 4, "look");
        if (lua_type(L, -1) == LUA_TSTRING) s->look = Look_Find(lua_tostring(L, -1));
        lua_pop(L, 1);

        lua_getfield(L, 4, "no_init_update");
        if (lua_toboolean(L, -1)) noInitUpdate = TRUE;
        lua_pop(L, 1);
    }

    if (!noInitUpdate) {
        SpriteAnim_Step(s);
    }
    luaL_setmetatable(L, MT_SPSTAGE_SPR);
    return 1;
}

static int SpCtx_ApplyPaletteAnim(lua_State *L)
{
    (void)RequireActiveSpHost(L, 1);
    int anim = ResolveAnimArg(L, 2);
    if (anim < 0) {
        return 0;
    }
    struct {
        SpriteInstance s;
        HitboxSlot extraHitboxes[15];
    } buf;
    memset(&buf, 0, sizeof(buf));
    buf.s.oamOrderBits = 0;
    buf.s.animId = (AnimIndex)anim;
    buf.s.variant = 0;
    buf.s.lastAnimId = (u16)-1;
    buf.s.lastVariantId = (u8)-1;
    buf.s.playbackRate = (u8)SPRITE_PLAYBACK_RATE(1.0);
    buf.s.frameFlags = 0x80000u;
    buf.s.hitboxSlots[0].index = -1;
    SpriteAnim_Step(&buf.s);
    return 0;
}

static int SpCtx_CourseObjects(lua_State *L)
{
    (void)CheckSpCtx(L, 1);
    int zone = (int)luaL_checkinteger(L, 2);
    lua_newtable(L);
    if (zone < 0 || zone >= MISC_STORE_SPECIAL_STAGE_COUNT || kSpecialStageObjectTables[zone] == NULL) {
        return 1;
    }
    const SpecialStageObjectEntry *arr = kSpecialStageObjectTables[zone];
    int n = 0;
    for (int i = 0; i < 4096 && arr[i].id != -1; i++) {
        lua_createtable(L, 0, 7);
        lua_pushinteger(L, arr[i].id);
        lua_setfield(L, -2, "id");
        lua_pushinteger(L, arr[i].x);
        lua_setfield(L, -2, "x");
        lua_pushinteger(L, arr[i].depth);
        lua_setfield(L, -2, "y");
        lua_pushinteger(L, arr[i].height);
        lua_setfield(L, -2, "z");
        lua_pushinteger(L, arr[i].swayX);
        lua_setfield(L, -2, "amp_x");
        lua_pushinteger(L, arr[i].swayHeight);
        lua_setfield(L, -2, "amp_z");
        lua_pushinteger(L, arr[i].kind);
        lua_setfield(L, -2, "kind");
        lua_rawseti(L, -2, ++n);
    }
    return 1;
}

static int SpCtx_HudData(lua_State *L)
{
    (void)CheckSpCtx(L, 1);
    lua_createtable(L, 0, 4);

    lua_createtable(L, 5, 0);
    for (int i = 0; i < 5; i++) {
        lua_createtable(L, 0, 3);
        lua_pushinteger(L, kSpecialStageResultEmeraldTiles[i].animId);
        lua_setfield(L, -2, "anim");
        lua_pushinteger(L, kSpecialStageResultEmeraldTiles[i].variant);
        lua_setfield(L, -2, "variant");
        lua_pushinteger(L, kSpecialStageResultEmeraldTiles[i].tileCount);
        lua_setfield(L, -2, "num_tiles");
        lua_rawseti(L, -2, i + 1);
    }
    lua_setfield(L, -2, "icons");

    lua_createtable(L, 8, 0);
    for (int i = 0; i < 8; i++) {
        lua_createtable(L, 0, 3);
        lua_pushinteger(L, kSpecialStageResultEmeraldSprites[i].animId);
        lua_setfield(L, -2, "anim");
        lua_pushinteger(L, kSpecialStageResultEmeraldSprites[i].variant);
        lua_setfield(L, -2, "variant");
        lua_pushinteger(L, kSpecialStageResultEmeraldSprites[i].tileCount);
        lua_setfield(L, -2, "num_tiles");
        lua_rawseti(L, -2, i + 1);
    }
    lua_setfield(L, -2, "items");

    lua_createtable(L, 12, 0);
    for (int i = 0; i < 12; i++) {
        lua_pushinteger(L, kSpecialStageResultOrbitXInit[i]);
        lua_rawseti(L, -2, i + 1);
    }
    lua_setfield(L, -2, "offsets_x");

    lua_createtable(L, 12, 0);
    for (int i = 0; i < 12; i++) {
        lua_pushinteger(L, kSpecialStageResultOrbitYInit[i]);
        lua_rawseti(L, -2, i + 1);
    }
    lua_setfield(L, -2, "offsets_y");
    return 1;
}

static int SpCtx_CharacterInfo(lua_State *L)
{
    (void)CheckSpCtx(L, 1);
    int slot = -1;
    if (lua_type(L, 2) == LUA_TSTRING) {
        slot = ModChar_Find(lua_tostring(L, 2));
    } else if (lua_isinteger(L, 2) || lua_isnumber(L, 2)) {
        slot = (int)lua_tointeger(L, 2);
    }
    if (slot < 0 || slot >= ModChar_GetCount()) {
        slot = 0;
    }
    const ModCharDef *def = ModChar_Get(slot);
    const ModCharSpecialStage *sp = ModChar_SpecialStage(slot);

    lua_createtable(L, 0, 5);
    lua_pushinteger(L, slot);
    lua_setfield(L, -2, "index");
    lua_pushstring(L, (def != NULL && def->id[0] != '\0') ? def->id : "sonic");
    lua_setfield(L, -2, "id");

    if (sp != NULL && sp->set && sp->hudIcon.set && sp->hudIcon.anim >= 0) {
        lua_createtable(L, 0, 2);
        lua_pushinteger(L, sp->hudIcon.anim);
        lua_setfield(L, -2, "anim");
        lua_pushinteger(L, sp->hudIcon.variant);
        lua_setfield(L, -2, "variant");
        lua_setfield(L, -2, "hud_icon");
    }

    s16 resAnim = -1;
    u16 resVar = 0;
    if (ModChar_ResultsName(slot, &resAnim, &resVar, NULL) && resAnim >= 0) {
        lua_createtable(L, 0, 2);
        lua_pushinteger(L, resAnim);
        lua_setfield(L, -2, "anim");
        lua_pushinteger(L, resVar);
        lua_setfield(L, -2, "variant");
        lua_setfield(L, -2, "results_name");
    }

    lua_createtable(L, 21, 0);
    if (sp != NULL && sp->set) {
        for (int j = 0; j < 21; j++) {
            if (sp->tornadoAnims[j].set && sp->tornadoAnims[j].anim >= 0) {
                lua_createtable(L, 0, 2);
                lua_pushinteger(L, sp->tornadoAnims[j].anim);
                lua_setfield(L, -2, "anim");
                lua_pushinteger(L, sp->tornadoAnims[j].variant);
                lua_setfield(L, -2, "variant");
                lua_rawseti(L, -2, j + 1);
            }
        }
    }
    lua_setfield(L, -2, "tornado_anims");
    return 1;
}

static int SpCtx_Input(lua_State *L)
{
    (void)CheckSpCtx(L, 1);
    u16 held = gHeldKeys;
    u16 pressed = gKeysDown;
    u16 released = gKeysUp;
    u16 jumpMask = gStageData.padLayout.keyJump ? gStageData.padLayout.keyJump : A_BUTTON;

    lua_createtable(L, 0, 18);
    lua_pushinteger(L, held);
    lua_setfield(L, -2, "held");
    lua_pushinteger(L, pressed);
    lua_setfield(L, -2, "pressed");
    lua_pushinteger(L, released);
    lua_setfield(L, -2, "released");
    lua_pushboolean(L, (held & DPAD_LEFT) != 0);
    lua_setfield(L, -2, "left");
    lua_pushboolean(L, (held & DPAD_RIGHT) != 0);
    lua_setfield(L, -2, "right");
    lua_pushboolean(L, (held & DPAD_UP) != 0);
    lua_setfield(L, -2, "up");
    lua_pushboolean(L, (held & DPAD_DOWN) != 0);
    lua_setfield(L, -2, "down");
    lua_pushboolean(L, (pressed & DPAD_LEFT) != 0);
    lua_setfield(L, -2, "left_pressed");
    lua_pushboolean(L, (pressed & DPAD_RIGHT) != 0);
    lua_setfield(L, -2, "right_pressed");
    lua_pushboolean(L, (pressed & DPAD_UP) != 0);
    lua_setfield(L, -2, "up_pressed");
    lua_pushboolean(L, (pressed & DPAD_DOWN) != 0);
    lua_setfield(L, -2, "down_pressed");
    lua_pushboolean(L, (held & A_BUTTON) != 0);
    lua_setfield(L, -2, "a");
    lua_pushboolean(L, (pressed & A_BUTTON) != 0);
    lua_setfield(L, -2, "a_pressed");
    lua_pushboolean(L, (held & B_BUTTON) != 0);
    lua_setfield(L, -2, "b");
    lua_pushboolean(L, (pressed & B_BUTTON) != 0);
    lua_setfield(L, -2, "b_pressed");
    lua_pushboolean(L, (held & jumpMask) != 0);
    lua_setfield(L, -2, "jump_held");
    lua_pushboolean(L, (pressed & jumpMask) != 0);
    lua_setfield(L, -2, "jump_pressed");
    lua_pushboolean(L, (pressed & START_BUTTON) != 0);
    lua_setfield(L, -2, "start_pressed");
    return 1;
}

static int SpCtx_OpenPause(lua_State *L)
{
    (void)RequireActiveSpHost(L, 1);
    if (ACTIVE_PLAY_MODE != PLAY_MODE_ATTRACT_DEMO) {
        PauseMenu_Create();
    }
    return 0;
}

static int SpCtx_IsPaused(lua_State *L)
{
    (void)CheckSpCtx(L, 1);
    lua_pushboolean(L, (gStageData.taskPauseMenu != NULL || (gCoreFlags & SYS_FLAG_GAME_PAUSED) != 0) ? 1 : 0);
    return 1;
}

static int SpCtx_PlaySound(lua_State *L)
{
    (void)CheckSpCtx(L, 1);
    int cue = ResolveAudioArg(L, 2);
    if (cue >= 0) {
        m4aSongNumStart((u16)cue);
    }
    return 0;
}

static int SpCtx_StopSound(lua_State *L)
{
    (void)CheckSpCtx(L, 1);
    int cue = ResolveAudioArg(L, 2);
    if (cue >= 0) {
        m4aSongNumStop((u16)cue);
    }
    return 0;
}

static int SpCtx_Sin(lua_State *L)
{
    (void)CheckSpCtx(L, 1);
    u16 a = (u16)(luaL_checkinteger(L, 2) & 0x3FF);
    lua_pushinteger(L, SIN(a));
    return 1;
}

static int SpCtx_Cos(lua_State *L)
{
    (void)CheckSpCtx(L, 1);
    u16 a = (u16)(luaL_checkinteger(L, 2) & 0x3FF);
    lua_pushinteger(L, COS(a));
    return 1;
}

static int SpCtx_Spline(lua_State *L)
{
    (void)CheckSpCtx(L, 1);
    u16 t = (u16)(luaL_checkinteger(L, 3) & 0xFFFF);
    lua_pushinteger(L, EvalSplineTable(L, 2, t));
    return 1;
}

static SpFinishAction ParseFinishAction(const char *s, bool8 isSelectMode)
{
    if (s == NULL || s[0] == '\0') {
        return isSelectMode ? SP_FINISH_TITLE : SP_FINISH_HUB;
    }
    if (strcmp(s, "hub") == 0) return SP_FINISH_HUB;
    if (strcmp(s, "extra_unlock") == 0) return SP_FINISH_EXTRA_UNLOCK;
    if (strcmp(s, "next_zone") == 0) return SP_FINISH_NEXT_ZONE;
    if (strcmp(s, "retry") == 0) return SP_FINISH_RETRY;
    if (strcmp(s, "title") == 0) return SP_FINISH_TITLE;
    if (strcmp(s, "stop") == 0 || strcmp(s, "none") == 0) return SP_FINISH_STOP;
    return isSelectMode ? SP_FINISH_TITLE : SP_FINISH_HUB;
}

static int SpCtx_Finish(lua_State *L)
{
    LuaSpStageHost *host = RequireActiveSpHost(L, 1);
    if (host->pendingFinish || host->exiting) {
        return 0;
    }

    SpFinishReq req;
    memset(&req, 0, sizeof(req));
    req.action = host->isSpecialSelect ? SP_FINISH_TITLE : SP_FINISH_HUB;
    req.zone = (s16)gStageData.zone;
    req.character = host->characterSlot;
    req.collectedEmeralds = host->collectedEmeralds;

    if (lua_istable(L, 2)) {
        const char *act = NULL;
        lua_getfield(L, 2, "action");
        if (lua_type(L, -1) == LUA_TSTRING) {
            act = lua_tostring(L, -1);
        }
        lua_pop(L, 1);
        if (act == NULL) {
            lua_getfield(L, 2, "next_screen");
            if (lua_type(L, -1) == LUA_TSTRING) {
                act = lua_tostring(L, -1);
            }
            lua_pop(L, 1);
        }
        req.action = ParseFinishAction(act, host->isSpecialSelect);

        lua_getfield(L, 2, "zone");
        if (lua_isinteger(L, -1) || lua_isnumber(L, -1)) {
            req.zone = (s16)lua_tointeger(L, -1);
            req.hasZone = TRUE;
        }
        lua_pop(L, 1);

        lua_getfield(L, 2, "character");
        if (lua_type(L, -1) == LUA_TSTRING) {
            int cid = ModChar_Find(lua_tostring(L, -1));
            if (cid >= 0) {
                req.character = (s16)cid;
                req.hasCharacter = TRUE;
            }
        } else if (lua_isinteger(L, -1) || lua_isnumber(L, -1)) {
            req.character = (s16)lua_tointeger(L, -1);
            req.hasCharacter = TRUE;
        }
        lua_pop(L, 1);

        lua_getfield(L, 2, "collected_emeralds");
        if (lua_isinteger(L, -1) || lua_isnumber(L, -1)) {
            req.collectedEmeralds = (u8)lua_tointeger(L, -1);
            req.hasCollectedEmeralds = TRUE;
        }
        lua_pop(L, 1);

        lua_getfield(L, 2, "level");
        if (lua_isinteger(L, -1) || lua_isnumber(L, -1)) {
            req.level = (s16)lua_tointeger(L, -1);
            req.hasLevel = TRUE;
        }
        lua_pop(L, 1);

        lua_getfield(L, 2, "warp_id");
        if (lua_isinteger(L, -1) || lua_isnumber(L, -1)) {
            req.warpId = (s16)lua_tointeger(L, -1);
            req.hasWarpId = TRUE;
        }
        lua_pop(L, 1);

        lua_getfield(L, 2, "save");
        if (lua_toboolean(L, -1)) {
            req.doSave = TRUE;
        }
        lua_pop(L, 1);
    }

    host->finishReq = req;
    host->pendingFinish = TRUE;
    return 0;
}

static int SpCtx_Index(lua_State *L)
{
    SpStageCtxUd *ud = CheckSpCtx(L, 1);
    const char *k = luaL_checkstring(L, 2);
    if (strcmp(k, "valid") == 0) {
        lua_pushboolean(L, SpHostValid(ud) ? 1 : 0);
        return 1;
    }

    lua_getmetatable(L, 1);
    lua_pushvalue(L, 2);
    lua_rawget(L, -2);
    if (!lua_isnil(L, -1)) {
        return 1;
    }
    lua_pop(L, 2);

    if (!SpHostValid(ud)) {
        lua_pushnil(L);
        return 1;
    }

    LuaSpStageHost *h = ud->host;
    ModeReg *r = &sMRegs[MREG_SPECIAL];
    if (strcmp(k, "id") == 0) {
        if (h->entryIdx >= 0 && (u32)h->entryIdx < r->entries.count) {
            lua_pushstring(L, MENTRY(r, h->entryIdx)->id);
        } else {
            lua_pushstring(L, "");
        }
        return 1;
    }
    if (strcmp(k, "state") == 0) {
        if (h->stateRef != LUA_NOREF) {
            lua_rawgeti(L, LUA_REGISTRYINDEX, h->stateRef);
        } else {
            lua_pushnil(L);
        }
        return 1;
    }
    if (strcmp(k, "params") == 0) {
        if (h->paramsRef != LUA_NOREF) {
            lua_rawgeti(L, LUA_REGISTRYINDEX, h->paramsRef);
        } else {
            lua_newtable(L);
        }
        return 1;
    }
    if (strcmp(k, "config") == 0) {
        if (h->entryIdx >= 0 && (u32)h->entryIdx < r->entries.count) {
            lua_rawgeti(L, LUA_REGISTRYINDEX, MENTRY(r, h->entryIdx)->defRef);
            DeepCopyM(L, -1, 0);
            lua_remove(L, -2);
        } else {
            lua_pushnil(L);
        }
        return 1;
    }
    lua_pushnil(L);
    return 1;
}

/* ============================== Special Stage Task Host ============================== */

static void ExecuteFinishRequest(const SpFinishReq *req, struct TaskNode *selfTask)
{
    if (req->doSave) {
        SaveGame_WriteIfChanged();
    }

    switch (req->action) {
        case SP_FINISH_STOP:
            if (selfTask != NULL) {
                Tasks_Kill(selfTask);
            }
            break;

        case SP_FINISH_HUB: {
            s16 level = req->hasLevel ? req->level : (s16)LEVEL_ID_OF(req->zone, 2);
            s16 warp = req->hasWarpId ? req->warpId : 4;
            TASKS_DESTROY_EVERY();
            BG_UPDATE_QUEUE_STALL();
            gBgSpriteListCount = 0;
            VRAM_COPY_QUEUE_STALL();
            StageEntry_WarpToLevel(level, warp);
        } break;

        case SP_FINISH_EXTRA_UNLOCK:
            TASKS_DESTROY_EVERY();
            BG_UPDATE_QUEUE_STALL();
            gBgSpriteListCount = 0;
            VRAM_COPY_QUEUE_STALL();
            CreditsEndBg_Create(0);
            break;

        case SP_FINISH_TITLE:
            TASKS_DESTROY_EVERY();
            BG_UPDATE_QUEUE_STALL();
            gBgSpriteListCount = 0;
            VRAM_COPY_QUEUE_STALL();
            TitleScreen_Relaunch(1);
            break;

        case SP_FINISH_NEXT_ZONE: {
            s16 nextChar = req->hasCharacter ? req->character : 0;
            s16 nextZone = req->zone;
            u8 nextEmeralds = req->collectedEmeralds;
            TASKS_DESTROY_EVERY();
            BG_UPDATE_QUEUE_STALL();
            gBgSpriteListCount = 0;
            VRAM_COPY_QUEUE_STALL();
            gStageData.specialStageFromMenu = 1;
            SpecialStage_Create(nextChar, nextZone, nextEmeralds);
        } break;

        case SP_FINISH_RETRY: {
            s16 retryChar = req->hasCharacter ? req->character : 0;
            s16 retryZone = req->hasZone ? req->zone : 0;
            u8 retryEmeralds = req->hasCollectedEmeralds ? req->collectedEmeralds : 0;
            TASKS_DESTROY_EVERY();
            BG_UPDATE_QUEUE_STALL();
            gBgSpriteListCount = 0;
            VRAM_COPY_QUEUE_STALL();
            gStageData.specialStageFromMenu = 1;
            SpecialStage_Create(retryChar, retryZone, retryEmeralds);
        } break;
    }
}

static void Task_LuaSpecialStage(void)
{
    LuaSpStageHost *host = TASK_PAYLOAD(gRunningTask);
    lua_State *L = ModLua_State();
    ModeReg *r = &sMRegs[MREG_SPECIAL];

    if (host == NULL || host->closing || L == NULL || !r->ready || host->entryIdx < 0
        || (u32)host->entryIdx >= r->entries.count) {
        Tasks_Kill(gRunningTask);
        return;
    }

    ModeEntry *e = MENTRY(r, host->entryIdx);
    if (!e->used || e->disabled) {
        Tasks_Kill(gRunningTask);
        return;
    }

    lua_rawgeti(L, LUA_REGISTRYINDEX, e->defRef);
    int defIdx = lua_gettop(L);
    if (PushDefCallback(L, defIdx, "on_update", "update")) {
        lua_rawgeti(L, LUA_REGISTRYINDEX, host->stateRef);
        PushSpCtx(L, host);
        ModLua_PCall(e->ownerMod, 2, 0, "special_stage on_update");
    }
    lua_pop(L, 1);

    /* Re-validate: Lua may have called sa3.special_stage.stop() or ss:finish() */
    if (sActiveSpecialHost != host || host->closing) {
        return;
    }
    if (host->pendingFinish) {
        SpFinishReq req = host->finishReq;
        struct TaskNode *selfTask = host->task;
        ExecuteFinishRequest(&req, selfTask);
    }
}

static void TaskDestructor_LuaSpecialStage(struct TaskNode *t)
{
    LuaSpStageHost *host = TASK_PAYLOAD(t);
    if (host == NULL) {
        return;
    }

    lua_State *L = ModLua_State();
    ModeReg *r = &sMRegs[MREG_SPECIAL];
    bool32 wasActive = (sActiveSpecialHost == host);

    if (!host->exiting && !host->closing && L != NULL && r->ready && host->entryIdx >= 0
        && (u32)host->entryIdx < r->entries.count && host->stateRef != LUA_NOREF) {
        ModeEntry *e = MENTRY(r, host->entryIdx);
        host->exiting = TRUE;
        lua_rawgeti(L, LUA_REGISTRYINDEX, e->defRef);
        int defIdx = lua_gettop(L);
        if (PushDefCallback(L, defIdx, "on_exit", "destroy")) {
            lua_rawgeti(L, LUA_REGISTRYINDEX, host->stateRef);
            PushSpCtx(L, host);
            ModLua_PCall(e->ownerMod, 2, 0, "special_stage on_exit");
        }
        lua_pop(L, 1);
    }
    host->exiting = TRUE;
    host->closing = TRUE;

    gCoreFlags &= ~SYS_FLAG_HBLANK_BUFFER_COPY;
    if (host->hblankRows != NULL) {
        EwramHeap_Release(host->hblankRows);
        host->hblankRows = NULL;
    }
    if (host->projInvZ != NULL) {
        EwramHeap_Release(host->projInvZ);
        host->projInvZ = NULL;
    }
    if (host->projRowBounds != NULL) {
        EwramHeap_Release(host->projRowBounds);
        host->projRowBounds = NULL;
    }

    if (L != NULL) {
        if (host->stateRef != LUA_NOREF) {
            luaL_unref(L, LUA_REGISTRYINDEX, host->stateRef);
            host->stateRef = LUA_NOREF;
        }
        if (host->paramsRef != LUA_NOREF) {
            luaL_unref(L, LUA_REGISTRYINDEX, host->paramsRef);
            host->paramsRef = LUA_NOREF;
        }
    }

    if (wasActive) {
        sActiveSpecialHost = NULL;
        r->activeIdx = -1;
        r->activeStateRef = LUA_NOREF;
        VideoConfig_SetForceNativeViewport(FALSE);
        VideoConfig_SetInSpecialStage(FALSE);
    }
}

static bool32 LaunchSpecialStageInternal(lua_State *L, int entryIdx, int paramsRef, s16 characterSlot, s16 zone,
                                        u8 collectedEmeralds, bool8 isSelectMode)
{
    ModeReg *r = &sMRegs[MREG_SPECIAL];
    if (L == NULL || !r->ready || entryIdx < 0 || (u32)entryIdx >= r->entries.count) {
        if (L != NULL && paramsRef != LUA_NOREF) {
            luaL_unref(L, LUA_REGISTRYINDEX, paramsRef);
        }
        return FALSE;
    }
    ModeEntry *e = MENTRY(r, entryIdx);
    if (!e->used || e->disabled) {
        if (paramsRef != LUA_NOREF) {
            luaL_unref(L, LUA_REGISTRYINDEX, paramsRef);
        }
        return FALSE;
    }

    /* Tear down any previously active special stage task cleanly first. */
    if (sActiveSpecialHost != NULL && sActiveSpecialHost->task != NULL) {
        Tasks_Kill(sActiveSpecialHost->task);
    }

    VideoConfig_SetInGameplayStage(FALSE);
    VideoConfig_SetForceNativeViewport(FALSE);
    VideoConfig_SetInSpecialStage(TRUE);

    gStageData.taskPauseMenu = NULL;
    gStageData.act = 0xA;
    gStageData.zone = (u8)zone;
    gStageData.hudHidden = 0;
    gStageData.stageState = STAGE_STATE_PLAYING;
    gPlayers[gStageData.playerIndex].moveState &= ~MOVE_FLAG_DEAD;

    struct TaskNode *t = Tasks_Spawn(Task_LuaSpecialStage, sizeof(LuaSpStageHost), 0x2000U, 0U,
                                TaskDestructor_LuaSpecialStage);
    if (t == NULL) {
        if (paramsRef != LUA_NOREF) {
            luaL_unref(L, LUA_REGISTRYINDEX, paramsRef);
        }
        VideoConfig_SetInSpecialStage(FALSE);
        return FALSE;
    }

    LuaSpStageHost *host = TASK_PAYLOAD(t);
    memset(host, 0, sizeof(*host));
    host->entryIdx = entryIdx;
    host->gen = ++sSpecialGenCounter;
    lua_newtable(L);
    host->stateRef = luaL_ref(L, LUA_REGISTRYINDEX);
    host->paramsRef = paramsRef;
    host->task = t;
    host->characterSlot = characterSlot;
    host->zone = zone;
    host->collectedEmeralds = collectedEmeralds;
    host->isSpecialSelect = isSelectMode;
    host->layoutScale = 64;

    sActiveSpecialHost = host;
    r->activeIdx = entryIdx;
    r->activeStateRef = host->stateRef;

    lua_rawgeti(L, LUA_REGISTRYINDEX, e->defRef);
    int defIdx = lua_gettop(L);
    if (PushDefCallback(L, defIdx, "on_enter", "init")) {
        lua_rawgeti(L, LUA_REGISTRYINDEX, host->stateRef);
        PushSpCtx(L, host);
        if (host->paramsRef != LUA_NOREF) {
            lua_rawgeti(L, LUA_REGISTRYINDEX, host->paramsRef);
        } else {
            lua_newtable(L);
        }
        ModLua_PCall(e->ownerMod, 3, 0, "special_stage on_enter");
    }
    lua_pop(L, 1);

    if (sActiveSpecialHost == host && !host->closing && host->pendingFinish) {
        SpFinishReq req = host->finishReq;
        struct TaskNode *selfTask = host->task;
        ExecuteFinishRequest(&req, selfTask);
    }
    return TRUE;
}

/* ============================== Rule 13 Verbs ============================== */

static ModeReg *UpReg(lua_State *L)
{
    int kind = (int)lua_tointeger(L, lua_upvalueindex(1));
    EnsureMReg(kind);
    return &sMRegs[kind];
}

static int MVerb_Add(lua_State *L)
{
    ModeReg *r = UpReg(L);
    const char *id = luaL_checkstring(L, 1);
    luaL_checktype(L, 2, LUA_TTABLE);
    if (strlen(id) >= MODE_ID_MAX) {
        return luaL_error(L, "sa3.%s.add: id is at most %d characters", r->name, MODE_ID_MAX - 1);
    }
    if (FindMode(r, id) >= 0) {
        return luaL_error(L, "sa3.%s.add: '%s' already exists", r->name, id);
    }
    char why[160];
    ModeEntry *e = (ModeEntry *)GrowList_Add(&r->entries, why, sizeof(why));
    if (e == NULL) {
        return luaL_error(L, "sa3.%s.add('%s'): %s", r->name, id, why);
    }
    memset(e, 0, sizeof(*e));
    snprintf(e->id, sizeof(e->id), "%s", id);
    DeepCopyM(L, 2, 0);
    e->defRef = luaL_ref(L, LUA_REGISTRYINDEX);
    e->ownerMod = ModLua_CurrentMod();
    e->used = TRUE;
    e->disabled = FALSE;
    e->luaHooksModified = FALSE;
    NameIndex_Put(&r->index, e->id, r->entries.count - 1, ModeNameOf, r);
    return 0;
}

static int MVerb_Replace(lua_State *L)
{
    ModeReg *r = UpReg(L);
    const char *id = luaL_checkstring(L, 1);
    luaL_checktype(L, 2, LUA_TTABLE);
    int idx = FindMode(r, id);
    if (idx < 0) {
        return luaL_error(L, "sa3.%s.replace: there is no %s '%s'", r->name, r->what, id);
    }
    ModeEntry *e = MENTRY(r, idx);
    if (e->defRef != LUA_NOREF) {
        luaL_unref(L, LUA_REGISTRYINDEX, e->defRef);
    }
    DeepCopyM(L, 2, 0);
    e->defRef = luaL_ref(L, LUA_REGISTRYINDEX);
    e->ownerMod = ModLua_CurrentMod();
    e->luaHooksModified = (e->ownerMod >= 0) ? TRUE : FALSE;
    return 0;
}

static int MVerb_Overwrite(lua_State *L)
{
    ModeReg *r = UpReg(L);
    const char *id = luaL_checkstring(L, 1);
    luaL_checktype(L, 2, LUA_TTABLE);
    int idx = FindMode(r, id);
    if (idx < 0) {
        return luaL_error(L, "sa3.%s.overwrite: there is no %s '%s'", r->name, r->what, id);
    }
    ModeEntry *e = MENTRY(r, idx);
    if (ModLua_CurrentMod() >= 0) {
        static const char *const kHookFields[] = { "on_enter", "on_update", "on_draw", "init", "update", "draw" };
        for (size_t i = 0; i < ARRAY_COUNT(kHookFields); i++) {
            lua_getfield(L, 2, kHookFields[i]);
            if (lua_isfunction(L, -1)) {
                e->luaHooksModified = TRUE;
            }
            lua_pop(L, 1);
        }
    }
    lua_rawgeti(L, LUA_REGISTRYINDEX, e->defRef);
    DeepMergeM(L, lua_gettop(L), 2, 0);
    lua_pop(L, 1);
    return 0;
}

static int MVerb_Disable(lua_State *L)
{
    ModeReg *r = UpReg(L);
    const char *id = luaL_checkstring(L, 1);
    int idx = FindMode(r, id);
    if (idx < 0) {
        return luaL_error(L, "sa3.%s.disable: there is no %s '%s'", r->name, r->what, id);
    }
    MENTRY(r, idx)->disabled = TRUE;
    return 0;
}

static int MVerb_Get(lua_State *L)
{
    ModeReg *r = UpReg(L);
    const char *id = luaL_checkstring(L, 1);
    int idx = FindMode(r, id);
    if (idx < 0) {
        lua_pushnil(L);
        return 1;
    }
    lua_rawgeti(L, LUA_REGISTRYINDEX, MENTRY(r, idx)->defRef);
    DeepCopyM(L, -1, 0);
    lua_remove(L, -2);
    return 1;
}

static int MVerb_List(lua_State *L)
{
    ModeReg *r = UpReg(L);
    lua_newtable(L);
    int n = 0;
    for (u32 i = 0; i < r->entries.count; i++) {
        if (MENTRY(r, i)->used && !MENTRY(r, i)->disabled) {
            lua_pushstring(L, MENTRY(r, i)->id);
            lua_rawseti(L, -2, ++n);
        }
    }
    return 1;
}

static int MVerb_Info(lua_State *L)
{
    ModeReg *r = UpReg(L);
    const char *id = luaL_checkstring(L, 1);
    int idx = FindMode(r, id);
    if (idx < 0) {
        lua_pushnil(L);
        return 1;
    }
    ModeEntry *e = MENTRY(r, idx);
    lua_createtable(L, 0, 3);
    lua_pushstring(L, e->id);
    lua_setfield(L, -2, "id");
    lua_pushboolean(L, e->disabled ? 1 : 0);
    lua_setfield(L, -2, "disabled");
    const char *modId = (e->ownerMod >= 0 && ModLua_ModId(e->ownerMod) != NULL) ? ModLua_ModId(e->ownerMod) : "vanilla";
    lua_pushstring(L, modId);
    lua_setfield(L, -2, "added_by");
    return 1;
}

/* ============================== Lifecycle & Primitives ============================== */

static void StopReg(lua_State *L, ModeReg *r)
{
    if (r == &sMRegs[MREG_SPECIAL]) {
        if (sActiveSpecialHost != NULL && sActiveSpecialHost->task != NULL) {
            Tasks_Kill(sActiveSpecialHost->task);
        }
        r->activeIdx = -1;
        r->activeStateRef = LUA_NOREF;
        return;
    }
    if (r->activeIdx < 0) {
        return;
    }
    if (L != NULL && (u32)r->activeIdx < r->entries.count) {
        ModeEntry *e = MENTRY(r, r->activeIdx);
        lua_rawgeti(L, LUA_REGISTRYINDEX, e->defRef);
        int defIdx = lua_gettop(L);
        if (r->activeStateRef != LUA_NOREF && PushDefCallback(L, defIdx, "on_exit", "destroy")) {
            lua_rawgeti(L, LUA_REGISTRYINDEX, r->activeStateRef);
            ModLua_PCall(e->ownerMod, 1, 0, "mode on_exit");
        }
        lua_pop(L, 1);
    }
    if (L != NULL && r->activeStateRef != LUA_NOREF) {
        luaL_unref(L, LUA_REGISTRYINDEX, r->activeStateRef);
    }
    r->activeStateRef = LUA_NOREF;
    r->activeIdx = -1;
}

static int MRun_Start(lua_State *L)
{
    ModeReg *r = UpReg(L);
    ModLua_DenyInAudioScope(L, "mode.start");
    const char *id = luaL_checkstring(L, 1);
    int idx = FindMode(r, id);
    if (idx < 0 || MENTRY(r, idx)->disabled) {
        lua_pushboolean(L, 0);
        return 1;
    }

    if (r == &sMRegs[MREG_SPECIAL]) {
        int paramsRef = LUA_NOREF;
        s16 charSlot = 0;
        s16 zone = (s16)gStageData.zone;
        u8 emeralds = ACTIVE_SAVE_PTR->emeraldMask;
        bool8 selectMode = (gStageData.specialStageFromMenu != 0) ? TRUE : FALSE;

        if (lua_istable(L, 2)) {
            DeepCopyM(L, 2, 0);
            lua_getfield(L, -1, "zone");
            if (lua_isinteger(L, -1) || lua_isnumber(L, -1)) {
                zone = (s16)lua_tointeger(L, -1);
            }
            lua_pop(L, 1);
            lua_getfield(L, -1, "character_index");
            if (lua_isinteger(L, -1) || lua_isnumber(L, -1)) {
                charSlot = (s16)lua_tointeger(L, -1);
            } else {
                lua_pop(L, 1);
                lua_getfield(L, -1, "character");
                if (lua_type(L, -1) == LUA_TSTRING) {
                    int cid = ModChar_Find(lua_tostring(L, -1));
                    if (cid >= 0) charSlot = (s16)cid;
                }
            }
            lua_pop(L, 1);
            lua_getfield(L, -1, "collected_emeralds");
            if (lua_isinteger(L, -1) || lua_isnumber(L, -1)) {
                emeralds = (u8)lua_tointeger(L, -1);
            }
            lua_pop(L, 1);
            lua_getfield(L, -1, "select_mode");
            if (!lua_isnil(L, -1)) {
                selectMode = lua_toboolean(L, -1) ? TRUE : FALSE;
            }
            lua_pop(L, 1);
            paramsRef = luaL_ref(L, LUA_REGISTRYINDEX);
        } else {
            lua_newtable(L);
            paramsRef = luaL_ref(L, LUA_REGISTRYINDEX);
        }

        bool32 ok = LaunchSpecialStageInternal(L, idx, paramsRef, charSlot, zone, emeralds, selectMode);
        lua_pushboolean(L, ok ? 1 : 0);
        return 1;
    }

    StopReg(L, r);
    if (r == &sMRegs[MREG_BONUS]) {
        sBonusStartedFromC = TRUE;
        sBonusResultReady = FALSE;
        sBonusHasLives = FALSE;
        sBonusHasWarp = FALSE;
        sBonusLives = 0;
        sBonusWarpId = 0;
        sBonusSkipFade = FALSE;
        if (lua_istable(L, 2)) {
            lua_getfield(L, 2, "return_warp_id");
            if (lua_isinteger(L, -1) || lua_isnumber(L, -1)) {
                sBonusWarpId = (u8)lua_tointeger(L, -1);
                sBonusHasWarp = TRUE;
            }
            lua_pop(L, 1);
        }
    }
    r->activeIdx = idx;
    lua_newtable(L);
    r->activeStateRef = luaL_ref(L, LUA_REGISTRYINDEX);

    ModeEntry *e = MENTRY(r, idx);
    lua_rawgeti(L, LUA_REGISTRYINDEX, e->defRef);
    int defIdx = lua_gettop(L);
    if (PushDefCallback(L, defIdx, "on_enter", "init")) {
        lua_rawgeti(L, LUA_REGISTRYINDEX, r->activeStateRef);
        if (lua_istable(L, 2)) {
            lua_pushvalue(L, 2);
        } else {
            lua_newtable(L);
        }
        ModLua_PCall(e->ownerMod, 2, 0, "mode on_enter");
    }
    lua_pop(L, 1);
    lua_pushboolean(L, 1);
    return 1;
}

static int MRun_Stop(lua_State *L)
{
    ModeReg *r = UpReg(L);
    StopReg(L, r);
    return 0;
}

static int MRun_IsActive(lua_State *L)
{
    ModeReg *r = UpReg(L);
    if (r == &sMRegs[MREG_SPECIAL]) {
        lua_pushboolean(L, (sActiveSpecialHost != NULL && !sActiveSpecialHost->closing) ? 1 : 0);
    } else {
        lua_pushboolean(L, r->activeIdx >= 0 ? 1 : 0);
    }
    return 1;
}

static int MRun_ActiveId(lua_State *L)
{
    ModeReg *r = UpReg(L);
    if (r == &sMRegs[MREG_SPECIAL]) {
        if (sActiveSpecialHost != NULL && !sActiveSpecialHost->closing && sActiveSpecialHost->entryIdx >= 0
            && (u32)sActiveSpecialHost->entryIdx < r->entries.count) {
            lua_pushstring(L, MENTRY(r, sActiveSpecialHost->entryIdx)->id);
        } else {
            lua_pushnil(L);
        }
        return 1;
    }
    if (r->activeIdx >= 0 && (u32)r->activeIdx < r->entries.count) {
        lua_pushstring(L, MENTRY(r, r->activeIdx)->id);
    } else {
        lua_pushnil(L);
    }
    return 1;
}

static int Bonus_Finish(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.bonus_games.finish");
    sBonusResultReady = TRUE;
    sBonusHasLives = FALSE;
    sBonusHasWarp = FALSE;
    sBonusLives = 0;
    sBonusWarpId = 0;
    sBonusSkipFade = FALSE;

    if (lua_istable(L, 1)) {
        lua_getfield(L, 1, "lives");
        if (lua_isinteger(L, -1) || lua_isnumber(L, -1)) {
            sBonusLives = (s32)lua_tointeger(L, -1);
            sBonusHasLives = TRUE;
        }
        lua_pop(L, 1);

        lua_getfield(L, 1, "warp_id");
        if (lua_isinteger(L, -1) || lua_isnumber(L, -1)) {
            sBonusWarpId = (u8)lua_tointeger(L, -1);
            sBonusHasWarp = TRUE;
        }
        lua_pop(L, 1);

        lua_getfield(L, 1, "skip_fade");
        if (lua_toboolean(L, -1)) {
            sBonusSkipFade = TRUE;
        }
        lua_pop(L, 1);
    }

    StopReg(L, &sMRegs[MREG_BONUS]);
    return 0;
}

static int Bonus_HasOverride(lua_State *L)
{
    const char *id = luaL_checkstring(L, 1);
    lua_pushboolean(L, ModBonusGame_HasLuaOverride(id) ? 1 : 0);
    return 1;
}

static int Bonus_ConsumeResult(lua_State *L)
{
    bool32 hasLives = sBonusHasLives;
    bool32 hasWarp = sBonusHasWarp;
    s32 lives = 0;
    u8 warpId = 0;
    bool32 skipFade = FALSE;
    if (!ModBonusGame_ConsumeResult(&lives, &warpId, &skipFade)) {
        lua_pushboolean(L, 0);
        return 1;
    }
    lua_pushboolean(L, 1);
    if (hasLives) {
        lua_pushinteger(L, lives);
    } else {
        lua_pushnil(L);
    }
    if (hasWarp) {
        lua_pushinteger(L, warpId);
    } else {
        lua_pushnil(L);
    }
    lua_pushboolean(L, skipFade ? 1 : 0);
    return 4;
}

/* Perspective projection helper for rotating-floor special stages:
 * sa3.special_stage.project(x, y, z, cam_x, cam_y, cam_z, yaw_rad, fov) -> screen_x, screen_y, scale (or nil if behind camera). */
static int Special_Project(lua_State *L)
{
    double x = luaL_checknumber(L, 1);
    double y = luaL_checknumber(L, 2);
    double z = luaL_checknumber(L, 3);
    double cx = luaL_checknumber(L, 4);
    double cy = luaL_checknumber(L, 5);
    double cz = luaL_checknumber(L, 6);
    double yaw = luaL_checknumber(L, 7);
    double fov = luaL_optnumber(L, 8, 120.0);

    double dx = x - cx;
    double dy = y - cy;
    double dz = z - cz;
    double cs = cos(yaw);
    double sn = sin(yaw);
    double rx = dx * cs - dz * sn;
    double rz = dx * sn + dz * cs;
    if (rz <= 1.0) {
        lua_pushnil(L);
        return 1;
    }
    double scale = fov / rz;
    double sx = (double)DISPLAY_CENTER_X + rx * scale;
    double sy = (double)DISPLAY_CENTER_Y - dy * scale;
    lua_pushnumber(L, sx);
    lua_pushnumber(L, sy);
    lua_pushnumber(L, scale);
    return 3;
}

/* Mode-7 / GBA BG2 affine matrix helper:
 * sa3.special_stage.floor_affine(yaw_rad, scale_x, scale_y, ref_x, ref_y) -> pa, pb, pc, pd, rx, ry (Q8.8 / Q24.8 ints). */
static int Special_FloorAffine(lua_State *L)
{
    double yaw = luaL_checknumber(L, 1);
    double sx = luaL_optnumber(L, 2, 1.0);
    double sy = luaL_optnumber(L, 3, 1.0);
    double refX = luaL_optnumber(L, 4, 0.0);
    double refY = luaL_optnumber(L, 5, 0.0);
    double cs = cos(yaw);
    double sn = sin(yaw);
    lua_pushinteger(L, (lua_Integer)llround(cs * sx * 256.0));
    lua_pushinteger(L, (lua_Integer)llround(-sn * sx * 256.0));
    lua_pushinteger(L, (lua_Integer)llround(sn * sy * 256.0));
    lua_pushinteger(L, (lua_Integer)llround(cs * sy * 256.0));
    lua_pushinteger(L, (lua_Integer)llround(refX * 256.0));
    lua_pushinteger(L, (lua_Integer)llround(refY * 256.0));
    return 6;
}

static int Special_SplineEval(lua_State *L)
{
    u16 t = (u16)(luaL_checkinteger(L, 2) & 0xFFFF);
    lua_pushinteger(L, EvalSplineTable(L, 1, t));
    return 1;
}

/* ============================== Public C API ============================== */

bool32 ModSpecialStage_LaunchFromC(s16 character, s16 zone, u8 collectedEmeralds)
{
    lua_State *L = ModLua_State();
    EnsureMReg(MREG_SPECIAL);
    ModeReg *r = &sMRegs[MREG_SPECIAL];
    if (L == NULL || r->entries.count == 0) {
        fprintf(stderr, "[SPECIAL_STAGE] No Lua special stage registered for zone %d\n", (int)zone);
        return FALSE;
    }

    int charSlot = (character >= 0 && character < ModChar_GetCount()) ? (int)character : 0;
    const ModCharDef *cdef = ModChar_Get(charSlot);
    const char *charId = (cdef != NULL && cdef->id[0] != '\0') ? cdef->id : "sonic";

    int worldIdx = ModWorld_FindByZone((int)zone);
    const ModWorldDef *world = (worldIdx >= 0) ? ModWorld_Get(worldIdx) : NULL;
    const char *worldId = (world != NULL && world->id[0] != '\0') ? world->id : "route_99";

    /* Resolution priority:
     * 1. World's `special_stage` id (if registered & enabled)
     * 2. "vanilla_special" (if registered & enabled)
     * 3. First enabled entry in sa3.special_stage */
    int targetIdx = -1;
    if (world != NULL && world->specialStage[0] != '\0') {
        int wIdx = FindMode(r, world->specialStage);
        if (wIdx >= 0 && !MENTRY(r, wIdx)->disabled) {
            targetIdx = wIdx;
        }
    }
    if (targetIdx < 0) {
        int vIdx = FindMode(r, "vanilla_special");
        if (vIdx >= 0 && !MENTRY(r, vIdx)->disabled) {
            targetIdx = vIdx;
        }
    }
    if (targetIdx < 0) {
        for (u32 i = 0; i < r->entries.count; i++) {
            if (MENTRY(r, i)->used && !MENTRY(r, i)->disabled) {
                targetIdx = (int)i;
                break;
            }
        }
    }
    if (targetIdx < 0) {
        fprintf(stderr, "[SPECIAL_STAGE] All registered special stages are disabled\n");
        return FALSE;
    }

    bool8 selectMode = (gStageData.specialStageFromMenu != 0) ? TRUE : FALSE;
    lua_createtable(L, 0, 9);
    lua_pushinteger(L, charSlot);
    lua_setfield(L, -2, "character_index");
    lua_pushstring(L, charId);
    lua_setfield(L, -2, "character_id");
    lua_pushstring(L, charId);
    lua_setfield(L, -2, "character");
    lua_pushinteger(L, zone);
    lua_setfield(L, -2, "zone");
    lua_pushinteger(L, (lua_Integer)(zone + 1));
    lua_setfield(L, -2, "emerald_index");
    lua_pushstring(L, worldId);
    lua_setfield(L, -2, "world_id");
    lua_pushinteger(L, collectedEmeralds);
    lua_setfield(L, -2, "collected_emeralds");
    lua_pushboolean(L, selectMode ? 1 : 0);
    lua_setfield(L, -2, "select_mode");
    lua_pushboolean(L, (ACTIVE_PLAY_MODE == PLAY_MODE_ATTRACT_DEMO) ? 1 : 0);
    lua_setfield(L, -2, "demo_mode");
    int paramsRef = luaL_ref(L, LUA_REGISTRYINDEX);

    return LaunchSpecialStageInternal(L, targetIdx, paramsRef, (s16)charSlot, zone, collectedEmeralds, selectMode);
}

bool8 ModSpecialStage_GetTestStatus(bool8 *outMode2Active, bool8 *outCanPause,
                                    u16 *outBg2PaNonZeroRows, s16 *outSampleBg2Pa)
{
    bool8 mode2 = (sActiveSpecialHost != NULL && !sActiveSpecialHost->closing && sActiveSpecialHost->mode2Active) ? TRUE : FALSE;
    bool8 canPause = (sActiveSpecialHost != NULL && !sActiveSpecialHost->closing && sActiveSpecialHost->canPause) ? TRUE : FALSE;

    if (outMode2Active != NULL) {
        *outMode2Active = mode2;
    }
    if (outCanPause != NULL) {
        *outCanPause = canPause;
    }

    u16 nonZero = 0;
    s16 sample = 0;
    if (mode2 && gHBlankDmaDest == (void *)&REG_BG2PA && gHBlankDmaBytes == sizeof(BossClearFloorAffine)
        && gHBlankScrollFront != NULL) {
        const BossClearFloorAffine *rows = (const BossClearFloorAffine *)gHBlankScrollFront;
        for (int r = 0; r < DISPLAY_HEIGHT; r++) {
            if (rows[r].affineA != 0) {
                nonZero++;
                if (sample == 0) {
                    sample = rows[r].affineA;
                }
            }
        }
    }
    if (outBg2PaNonZeroRows != NULL) {
        *outBg2PaNonZeroRows = nonZero;
    }
    if (outSampleBg2Pa != NULL) {
        *outSampleBg2Pa = sample;
    }
    return TRUE;
}

bool8 ModSpecialStage_TriggerTestCmd(const char *cmd)
{
    lua_State *L = ModLua_State();
    ModeReg *r = &sMRegs[MREG_SPECIAL];
    if (L == NULL || cmd == NULL || sActiveSpecialHost == NULL || sActiveSpecialHost->closing
        || sActiveSpecialHost->entryIdx < 0 || (u32)sActiveSpecialHost->entryIdx >= r->entries.count) {
        return FALSE;
    }
    LuaSpStageHost *host = sActiveSpecialHost;
    ModeEntry *e = MENTRY(r, host->entryIdx);
    bool8 handled = FALSE;

    lua_rawgeti(L, LUA_REGISTRYINDEX, e->defRef);
    int defIdx = lua_gettop(L);
    if (PushDefCallback(L, defIdx, "on_test_trigger", NULL)) {
        lua_rawgeti(L, LUA_REGISTRYINDEX, host->stateRef);
        PushSpCtx(L, host);
        lua_pushstring(L, cmd);
        if (ModLua_PCall(e->ownerMod, 3, 1, "special_stage on_test_trigger")) {
            handled = lua_toboolean(L, -1) ? TRUE : FALSE;
            lua_pop(L, 1);
        }
    }
    lua_pop(L, 1);
    return handled;
}

bool8 ModSpecialStage_InResults(void)
{
    return (sActiveSpecialHost != NULL && !sActiveSpecialHost->closing && sActiveSpecialHost->inResults) ? TRUE : FALSE;
}

void ModSpecialStage_Tick(void)
{
    lua_State *L = ModLua_State();
    if (L == NULL) {
        return;
    }
    /* MREG_SPECIAL is ticked inside its GBA Task (Task_LuaSpecialStage) so Pause freezes it cleanly.
     * Tick non-task-hosted registries (bonus_games, mp_modes) here. */
    for (int k = MREG_BONUS; k < MREG_COUNT; k++) {
        ModeReg *r = &sMRegs[k];
        if (k == MREG_BONUS && (gCoreFlags & SYS_FLAG_GAME_PAUSED)) {
            continue;
        }
        if (!r->ready || r->activeIdx < 0 || (u32)r->activeIdx >= r->entries.count) {
            continue;
        }
        ModeEntry *e = MENTRY(r, r->activeIdx);
        lua_rawgeti(L, LUA_REGISTRYINDEX, e->defRef);
        int defIdx = lua_gettop(L);
        if (r->activeStateRef != LUA_NOREF && PushDefCallback(L, defIdx, "on_update", "update")) {
            lua_rawgeti(L, LUA_REGISTRYINDEX, r->activeStateRef);
            ModLua_PCall(e->ownerMod, 1, 0, "mode on_update");
        }
        lua_pop(L, 1);
    }
}

void ModSpecialStage_DrawOverlay(u16 *fb, int w, int h, bool *ioHas)
{
    lua_State *L = ModLua_State();
    if (L == NULL || fb == NULL || w <= 0 || h <= 0) {
        return;
    }

    bool32 pushedCanvas = FALSE;
    int canvasIdx = 0;

    /* 1. Active Lua Special Stage on_draw(st, ss, hud) */
    if (sActiveSpecialHost != NULL && !sActiveSpecialHost->closing && sActiveSpecialHost->entryIdx >= 0) {
        ModeReg *r = &sMRegs[MREG_SPECIAL];
        if (r->ready && (u32)sActiveSpecialHost->entryIdx < r->entries.count) {
            LuaSpStageHost *host = sActiveSpecialHost;
            ModeEntry *e = MENTRY(r, host->entryIdx);
            lua_rawgeti(L, LUA_REGISTRYINDEX, e->defRef);
            bool32 hasFn = PushDefCallback(L, -1, "on_draw", "draw");
            lua_remove(L, hasFn ? -2 : -1); /* drop def table; if hasFn, stack top is fn */
            if (hasFn) {
                if (!pushedCanvas) {
                    if (ioHas != NULL && !*ioHas) {
                        memset(fb, 0, (size_t)w * (size_t)h * sizeof(u16));
                    }
                    ModLuaApi_PushHud(L, fb, w, h);
                    lua_insert(L, -2); /* [..., hud, fn] */
                    canvasIdx = lua_gettop(L) - 1;
                    pushedCanvas = TRUE;
                }
                lua_rawgeti(L, LUA_REGISTRYINDEX, host->stateRef);
                PushSpCtx(L, host);
                lua_pushvalue(L, canvasIdx);
                ModLua_PCall(e->ownerMod, 3, 0, "special_stage on_draw");
                if (ioHas != NULL) {
                    *ioHas = true;
                }
            }
        }
    }

    /* 2. Active Lua Bonus Game on_draw(st, hud) */
    ModeReg *br = &sMRegs[MREG_BONUS];
    if (br->ready && br->activeIdx >= 0 && (u32)br->activeIdx < br->entries.count && br->activeStateRef != LUA_NOREF) {
        ModeEntry *e = MENTRY(br, br->activeIdx);
        lua_rawgeti(L, LUA_REGISTRYINDEX, e->defRef);
        bool32 hasFn = PushDefCallback(L, -1, "on_draw", "draw");
        lua_remove(L, hasFn ? -2 : -1); /* drop def table; if hasFn, stack top is fn */
        if (hasFn) {
            if (!pushedCanvas) {
                if (ioHas != NULL && !*ioHas) {
                    memset(fb, 0, (size_t)w * (size_t)h * sizeof(u16));
                }
                ModLuaApi_PushHud(L, fb, w, h);
                lua_insert(L, -2); /* [..., hud, fn] */
                canvasIdx = lua_gettop(L) - 1;
                pushedCanvas = TRUE;
            }
            lua_rawgeti(L, LUA_REGISTRYINDEX, br->activeStateRef);
            lua_pushvalue(L, canvasIdx);
            ModLua_PCall(e->ownerMod, 2, 0, "bonus_game on_draw");
            if (ioHas != NULL) {
                *ioHas = true;
            }
        }
    }

    if (pushedCanvas) {
        lua_pop(L, 1);
        ModLuaApi_EndHudScope();
    }
}

bool32 ModSpecialStage_IsActive(void)
{
    return (sActiveSpecialHost != NULL && !sActiveSpecialHost->closing) ? TRUE : FALSE;
}

bool32 ModBonusGame_IsActive(void)
{
    return sMRegs[MREG_BONUS].ready && sMRegs[MREG_BONUS].activeIdx >= 0;
}

const char *ModMpMode_ActiveId(void)
{
    ModeReg *r = &sMRegs[MREG_MP];
    if (r->ready && r->activeIdx >= 0 && (u32)r->activeIdx < r->entries.count) {
        return MENTRY(r, r->activeIdx)->id;
    }
    return NULL;
}

/* ============================== Bonus Game C Integration ============================== */

bool32 ModBonusGame_HasLuaOverride(const char *id)
{
    lua_State *L = ModLua_State();
    EnsureMReg(MREG_BONUS);
    ModeReg *r = &sMRegs[MREG_BONUS];
    int idx = FindMode(r, id);
    if (L == NULL || idx < 0) {
        return FALSE;
    }
    ModeEntry *e = MENTRY(r, idx);
    if (!e->used || e->disabled) {
        return FALSE;
    }

    bool32 result = FALSE;
    bool32 explicitChoice = FALSE;
    lua_rawgeti(L, LUA_REGISTRYINDEX, e->defRef);

    lua_getfield(L, -1, "mode");
    if (lua_type(L, -1) == LUA_TSTRING) {
        const char *m = lua_tostring(L, -1);
        if (strcmp(m, "lua") == 0) {
            result = TRUE;
            explicitChoice = TRUE;
        } else if (strcmp(m, "c") == 0) {
            result = FALSE;
            explicitChoice = TRUE;
        }
    }
    lua_pop(L, 1);

    if (!explicitChoice && e->luaHooksModified) {
        result = TRUE;
        explicitChoice = TRUE;
    }

    if (!explicitChoice) {
        lua_getfield(L, -1, "use_vanilla_c");
        if (lua_isboolean(L, -1)) {
            result = lua_toboolean(L, -1) ? FALSE : TRUE;
            explicitChoice = TRUE;
        }
        lua_pop(L, 1);
    }

    lua_pop(L, 1);

    if (!explicitChoice) {
        result = (e->ownerMod >= 0 || e->luaHooksModified) ? TRUE : FALSE;
    }
    return result;
}

bool32 ModBonusGame_GetTunables(const char *id, u8 zone, ModBonusGameTunables *ioTunables)
{
    lua_State *L = ModLua_State();
    EnsureMReg(MREG_BONUS);
    ModeReg *r = &sMRegs[MREG_BONUS];
    int idx = FindMode(r, id);
    if (L == NULL || idx < 0 || ioTunables == NULL) {
        return FALSE;
    }
    ModeEntry *e = MENTRY(r, idx);
    ioTunables->disabled = e->disabled;

    lua_rawgeti(L, LUA_REGISTRYINDEX, e->defRef);
    lua_getfield(L, -1, "tunables");
    if (lua_istable(L, -1)) {
        int tIdx = lua_gettop(L);

        lua_getfield(L, tIdx, "time_limit_frames");
        if (lua_isnumber(L, -1)) ioTunables->timeLimitFrames = (s16)lua_tointeger(L, -1);
        lua_pop(L, 1);

        bool32 gotTarget = FALSE;
        lua_getfield(L, tIdx, "target_scores");
        if (lua_istable(L, -1)) {
            lua_rawgeti(L, -1, (lua_Integer)zone + 1);
            if (lua_isnumber(L, -1)) {
                ioTunables->targetScore = (s16)lua_tointeger(L, -1);
                gotTarget = TRUE;
            }
            lua_pop(L, 1);
        }
        lua_pop(L, 1);
        if (!gotTarget) {
            lua_getfield(L, tIdx, "target_score");
            if (lua_isnumber(L, -1)) {
                ioTunables->targetScore = (s16)lua_tointeger(L, -1);
                gotTarget = TRUE;
            }
            lua_pop(L, 1);
        }
        if (!gotTarget) {
            lua_getfield(L, tIdx, "target_enemies");
            if (lua_isnumber(L, -1)) {
                ioTunables->targetScore = (s16)lua_tointeger(L, -1);
            }
            lua_pop(L, 1);
        }

        lua_getfield(L, tIdx, "lives_tier_fast_frames");
        if (lua_isnumber(L, -1)) ioTunables->livesTierFastFrames = (s16)lua_tointeger(L, -1);
        lua_pop(L, 1);

        lua_getfield(L, tIdx, "lives_tier_mid_frames");
        if (lua_isnumber(L, -1)) ioTunables->livesTierMidFrames = (s16)lua_tointeger(L, -1);
        lua_pop(L, 1);

        lua_getfield(L, tIdx, "lives_tier_fast");
        if (lua_isnumber(L, -1)) ioTunables->livesTierFast = (u8)lua_tointeger(L, -1);
        lua_pop(L, 1);

        lua_getfield(L, tIdx, "lives_tier_mid");
        if (lua_isnumber(L, -1)) ioTunables->livesTierMid = (u8)lua_tointeger(L, -1);
        lua_pop(L, 1);

        lua_getfield(L, tIdx, "lives_tier_base");
        if (lua_isnumber(L, -1)) ioTunables->livesTierBase = (u8)lua_tointeger(L, -1);
        lua_pop(L, 1);

        lua_getfield(L, tIdx, "return_warp_id");
        if (lua_isnumber(L, -1)) ioTunables->returnWarpId = (u8)lua_tointeger(L, -1);
        lua_pop(L, 1);
    }
    lua_pop(L, 2);
    return TRUE;
}

bool32 ModBonusGame_Start(const char *id, u8 zone, const char *leaderId, const char *partnerId,
                          s32 worldX, s32 worldY, u8 returnWarpId)
{
    lua_State *L = ModLua_State();
    EnsureMReg(MREG_BONUS);
    ModeReg *r = &sMRegs[MREG_BONUS];
    int idx = FindMode(r, id);
    if (L == NULL || idx < 0 || MENTRY(r, idx)->disabled) {
        return FALSE;
    }

    StopReg(L, r);
    sBonusStartedFromC = TRUE;
    sBonusResultReady = FALSE;
    sBonusHasLives = FALSE;
    sBonusHasWarp = FALSE;
    sBonusLives = 0;
    sBonusWarpId = returnWarpId;
    sBonusSkipFade = FALSE;

    r->activeIdx = idx;
    lua_newtable(L);
    r->activeStateRef = luaL_ref(L, LUA_REGISTRYINDEX);

    ModeEntry *e = MENTRY(r, idx);
    lua_rawgeti(L, LUA_REGISTRYINDEX, e->defRef);
    int defIdx = lua_gettop(L);
    if (PushDefCallback(L, defIdx, "on_enter", "init")) {
        lua_rawgeti(L, LUA_REGISTRYINDEX, r->activeStateRef);
        lua_createtable(L, 0, 7);
        lua_pushstring(L, id);
        lua_setfield(L, -2, "id");
        lua_pushinteger(L, zone);
        lua_setfield(L, -2, "zone");
        lua_pushstring(L, (leaderId != NULL && leaderId[0] != '\0') ? leaderId : "sonic");
        lua_setfield(L, -2, "character");
        lua_pushstring(L, (partnerId != NULL && partnerId[0] != '\0') ? partnerId : "tails");
        lua_setfield(L, -2, "partner");
        lua_pushinteger(L, worldX);
        lua_setfield(L, -2, "x");
        lua_pushinteger(L, worldY);
        lua_setfield(L, -2, "y");
        lua_pushinteger(L, returnWarpId);
        lua_setfield(L, -2, "return_warp_id");
        ModLua_PCall(e->ownerMod, 2, 0, "bonus_game on_enter");
    }
    lua_pop(L, 1);
    return TRUE;
}

void ModBonusGame_Stop(void)
{
    sBonusStartedFromC = FALSE;
    sBonusResultReady = FALSE;
    StopReg(ModLua_State(), &sMRegs[MREG_BONUS]);
}

bool32 ModBonusGame_ConsumeResult(s32 *outLives, u8 *outWarpId, bool32 *outSkipFade)
{
    if (sBonusResultReady) {
        if (outLives != NULL && sBonusHasLives) {
            *outLives = sBonusLives;
        }
        if (outWarpId != NULL && sBonusHasWarp) {
            *outWarpId = sBonusWarpId;
        }
        if (outSkipFade != NULL) {
            *outSkipFade = sBonusSkipFade ? TRUE : FALSE;
        }
        sBonusResultReady = FALSE;
        sBonusStartedFromC = FALSE;
        return TRUE;
    }
    if (sBonusStartedFromC && !ModBonusGame_IsActive()) {
        sBonusStartedFromC = FALSE;
        return TRUE;
    }
    return FALSE;
}

/* ============================== Reset & Install ============================== */

void ModSpecialStage_Reset(void)
{
    if (sActiveSpecialHost != NULL) {
        sActiveSpecialHost->closing = TRUE;
        sActiveSpecialHost->stateRef = LUA_NOREF;
        sActiveSpecialHost->paramsRef = LUA_NOREF;
        sActiveSpecialHost = NULL;
    }
    sBonusStartedFromC = FALSE;
    sBonusResultReady = FALSE;
    for (int k = 0; k < MREG_COUNT; k++) {
        if (sMRegs[k].ready) {
            GrowList_Clear(&sMRegs[k].entries);
            NameIndex_Clear(&sMRegs[k].index);
            sMRegs[k].activeIdx = -1;
            sMRegs[k].activeStateRef = LUA_NOREF;
        }
    }
}

void ModSpecialStage_Install(lua_State *L)
{
    if (luaL_newmetatable(L, MT_SPSTAGE_SPR)) {
        static const luaL_Reg kSprMethods[] = {
            { "set_anim", SpSpr_SetAnim },
            { "reset_anim", SpSpr_ResetAnim },
            { "set_flags", SpSpr_SetFlags },
            { "get_flags", SpSpr_GetFlags },
            { "set_oam_order", SpSpr_SetOamOrder },
            { "set_oam_flags", SpSpr_SetOamFlags },
            { "set_colors", SpSpr_SetColors },
            { "set_look", SpSpr_SetLook },
            { "update", SpSpr_Update },
            { "draw", SpSpr_Draw },
            { "draw_transform", SpSpr_DrawTransform },
            { "draw_affine", SpSpr_DrawAffine },
            { NULL, NULL },
        };
        lua_newtable(L);
        luaL_setfuncs(L, kSprMethods, 0);
        lua_setfield(L, -2, "__index");
    }
    lua_pop(L, 1);

    if (luaL_newmetatable(L, MT_SPSTAGE_CTX)) {
        static const luaL_Reg kCtxMethods[] = {
            { "viewport", SpCtx_Viewport },
            { "set_status", SpCtx_SetStatus },
            { "get_status", SpCtx_GetStatus },
            { "set_stage_state", SpCtx_SetStageState },
            { "set_mode", SpCtx_SetMode },
            { "get_mode", SpCtx_GetMode },
            { "set_bgcnt", SpCtx_SetBgCnt },
            { "set_bg_scroll", SpCtx_SetBgScroll },
            { "clear_bg_screen", SpCtx_ClearBgScreen },
            { "set_bg_sprite_bounds", SpCtx_SetBgSpriteBounds },
            { "set_bg", SpCtx_SetBg },
            { "pad_affine_tilemap_edges", SpCtx_PadAffineTilemapEdges },
            { "set_bg_affine", SpCtx_SetBgAffine },
            { "set_bg_affine_raw", SpCtx_SetBgAffineRaw },
            { "update_floor_hblank", SpCtx_UpdateFloorHBlank },
            { "set_hblank_row", SpCtx_SetHBlankRow },
            { "enable_hblank_affine", SpCtx_EnableHBlankAffine },
            { "clear_floor_hblank", SpCtx_ClearFloorHBlank },
            { "project_3d", SpCtx_Project3D },
            { "set_blend", SpCtx_SetBlend },
            { "set_win", SpCtx_SetWin },
            { "set_winin", SpCtx_SetWinIn },
            { "set_winout", SpCtx_SetWinOut },
            { "start_fade", SpCtx_StartFade },
            { "update_fade", SpCtx_UpdateFade },
            { "sprite", SpCtx_Sprite },
            { "apply_palette_anim", SpCtx_ApplyPaletteAnim },
            { "course_objects", SpCtx_CourseObjects },
            { "hud_data", SpCtx_HudData },
            { "character_info", SpCtx_CharacterInfo },
            { "input", SpCtx_Input },
            { "open_pause", SpCtx_OpenPause },
            { "is_paused", SpCtx_IsPaused },
            { "play_sound", SpCtx_PlaySound },
            { "play_music", SpCtx_PlaySound },
            { "stop_sound", SpCtx_StopSound },
            { "sin", SpCtx_Sin },
            { "cos", SpCtx_Cos },
            { "spline", SpCtx_Spline },
            { "finish", SpCtx_Finish },
            { "__index", SpCtx_Index },
            { NULL, NULL },
        };
        luaL_setfuncs(L, kCtxMethods, 0);
    }
    lua_pop(L, 1);

    static const struct {
        const char *name;
        lua_CFunction fn;
    } kVerbs[] = {
        { "add", MVerb_Add },       { "overwrite", MVerb_Overwrite }, { "replace", MVerb_Replace },
        { "disable", MVerb_Disable }, { "get", MVerb_Get },           { "list", MVerb_List },
        { "info", MVerb_Info },     { "start", MRun_Start },          { "launch", MRun_Start },
        { "stop", MRun_Stop },      { "is_active", MRun_IsActive },   { "active_id", MRun_ActiveId },
    };

    for (int k = 0; k < MREG_COUNT; k++) {
        EnsureMReg(k);
        lua_newtable(L);
        int tbl = lua_gettop(L);
        for (size_t i = 0; i < ARRAY_COUNT(kVerbs); i++) {
            lua_pushinteger(L, k);
            lua_pushcclosure(L, kVerbs[i].fn, 1);
            lua_setfield(L, tbl, kVerbs[i].name);
        }
        if (k == MREG_SPECIAL) {
            lua_pushcfunction(L, Special_Project);
            lua_setfield(L, tbl, "project");
            lua_pushcfunction(L, Special_FloorAffine);
            lua_setfield(L, tbl, "floor_affine");
            lua_pushcfunction(L, Special_SplineEval);
            lua_setfield(L, tbl, "spline_eval");
        } else if (k == MREG_BONUS) {
            lua_pushcfunction(L, Bonus_Finish);
            lua_setfield(L, tbl, "finish");
            lua_pushcfunction(L, Bonus_HasOverride);
            lua_setfield(L, tbl, "has_override");
            lua_pushcfunction(L, Bonus_ConsumeResult);
            lua_setfield(L, tbl, "consume_result");
        }
        lua_setfield(L, -2, sMRegs[k].name);
    }
}
