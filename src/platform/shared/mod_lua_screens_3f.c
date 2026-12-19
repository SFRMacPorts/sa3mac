#include <math.h>
#include <string.h>

#include "global.h"
#include "core.h"
#include "flags.h"
#include "trig.h"
#include "lib/m4a/m4a.h"
#include "game/chao.h"
#include "game/save.h"
#include "game/screen_fade.h"
#include "game/shared/stage/camera.h"
#include "game/shared/stage/player.h"
#include "game/shared/stage/player_callbacks.h"
#include "game/sa3/stage/stage.h"
#include "constants/animations.h"
#include "constants/characters.h"
#include "constants/songs.h"
#include "constants/zones.h"
#include "platform/shared/color_store.h"
#include "platform/shared/mod_campaign.h"
#include "platform/shared/mod_characters.h"
#include "platform/shared/mod_lua.h"
#include "platform/shared/mod_lua_screens.h"
#include "platform/shared/video_config.h"

/*
 * Step 3F Lua screen primitives for HUD (data/lua/screens/hud.lua) and
 * Results / ACT_LOOP_VAR-Clear / Boss-Clear Banner (data/lua/screens/results.lua).
 *
 * Exposes:
 *   sa3.stage.hud_state()
 *   sa3.stage.results_state([paramA, paramB])
 *   sa3.stage.results_finish(action)
 *   sa3.ui.begin_hud_pass() / end_hud_pass()
 *   sa3.ui.hud_sprite(anim, variant [, opts])  -> sa3.HudSprite userdata
 *   sa3.ui.draw_sprite_hud(anim, variant, x, y [, opts])
 *   sa3.ui.fade_new(...)                       -> sa3.ScreenFadeState userdata
 *   sa3.ui.host_fade_update()
 *   sa3.ui.set_dispcnt_bits(set_mask, clear_mask)
 *   sa3.ui.set_win(win_idx, left, top, right, bottom [, winin, winout])
 *   sa3.ui.set_bld(cnt, alpha, y)
 *   sa3.ui.set_bg_palette0(color_raw)
 *   sa3.ui.play_sfx_id(song_id)
 */

#define MT_HUD_SPRITE  "sa3.HudSprite"
#define MT_SCREEN_FADE "sa3.ScreenFadeState"

extern const u8 kBonusTimerSecondDigits[61][2];
extern const s16 kBonusGameFrameTotalsByCount[61];
extern const u16 kBonusTimerMinuteFrames[11];
extern const u8 kBonusTimerFrameDigits[60][2];
extern const PointU16 *kStageRespawnPointsByLevel[LEVEL_ID_COUNT];

typedef struct {
    u16 goalX;
    u16 goalY;
    u8 progressAlongY;
} StageUiGoalInfo; /* StageUiCourseGoal */

extern const StageUiGoalInfo *kStageUiCourseGoalByLevel[LEVEL_ID_COUNT];

extern u8 kTimerDigitsSeconds[][2];
extern u8 kTimerDigitsCentiseconds[][2];
extern ColorBits PaletteFilter_MapColor(ColorBits color);
extern void Code13_ResultsFinish(void);
extern void StageController_DestroyPlayersAndCamera(void);
extern void BossClear_Create(s16 character1, s16 character2);

/* ============================== sa3.HudSprite ============================== */

typedef struct {
    SpriteInstance spr;
    HitboxSlot extraHitboxes[15];
} LuaHudSprite;

static LuaHudSprite *CheckHudSprite(lua_State *L, int idx)
{
    return (LuaHudSprite *)luaL_checkudata(L, idx, MT_HUD_SPRITE);
}

static void InitHudSprite(SpriteInstance *s, s16 anim, u16 variant)
{
    memset(s, 0, sizeof(*s));
    s->animId = anim;
    s->variant = variant;
    s->oamOrderBits = SPRITE_OAM_ORDER_BITS(6);
    s->scriptPos = 0;
    s->qFrameTimer = 0;
    s->lastVariantId = -1;
    s->playbackRate = 0x10;
    s->hitboxSlots[0].index = -1;
    s->frameFlags = 0;
    s->colors = COLORS_NONE;
}

static void ApplyHudSpriteOpts(lua_State *L, int idx, SpriteInstance *s)
{
    if (!lua_istable(L, idx)) {
        return;
    }
    lua_getfield(L, idx, "oam_order");
    if (lua_isinteger(L, -1)) {
        s->oamOrderBits = SPRITE_OAM_ORDER_BITS((u16)lua_tointeger(L, -1));
    }
    lua_pop(L, 1);

    lua_getfield(L, idx, "oam_flags");
    if (lua_isinteger(L, -1)) {
        s->oamOrderBits = (u16)lua_tointeger(L, -1);
    }
    lua_pop(L, 1);

    lua_getfield(L, idx, "frame_flags");
    if (lua_isinteger(L, -1)) {
        s->frameFlags = (u32)lua_tointeger(L, -1);
    }
    lua_pop(L, 1);

    lua_getfield(L, idx, "speed");
    if (lua_isinteger(L, -1)) {
        s->playbackRate = (u8)lua_tointeger(L, -1);
    }
    lua_pop(L, 1);

    lua_getfield(L, idx, "x");
    if (lua_isinteger(L, -1)) {
        s->x = (s16)lua_tointeger(L, -1);
    }
    lua_pop(L, 1);

    lua_getfield(L, idx, "y");
    if (lua_isinteger(L, -1)) {
        s->y = (s16)lua_tointeger(L, -1);
    }
    lua_pop(L, 1);
}

static int Ui_HudSprite(lua_State *L)
{
    s16 anim = (s16)luaL_checkinteger(L, 1);
    u16 variant = (u16)luaL_optinteger(L, 2, 0);
    LuaHudSprite *hs = (LuaHudSprite *)lua_newuserdatauv(L, sizeof(LuaHudSprite), 0);
    InitHudSprite(&hs->spr, anim, variant);
    if (!lua_isnoneornil(L, 3)) {
        ApplyHudSpriteOpts(L, 3, &hs->spr);
    }
    luaL_setmetatable(L, MT_HUD_SPRITE);
    return 1;
}

static int HudSprite_Set(lua_State *L)
{
    LuaHudSprite *hs = CheckHudSprite(L, 1);
    hs->spr.animId = (s16)luaL_checkinteger(L, 2);
    hs->spr.variant = (u16)luaL_optinteger(L, 3, 0);
    hs->spr.lastVariantId = -1;
    return 0;
}

static int HudSprite_SetPos(lua_State *L)
{
    LuaHudSprite *hs = CheckHudSprite(L, 1);
    hs->spr.x = (s16)luaL_checkinteger(L, 2);
    hs->spr.y = (s16)luaL_checkinteger(L, 3);
    return 0;
}

static int HudSprite_SetSpeed(lua_State *L)
{
    LuaHudSprite *hs = CheckHudSprite(L, 1);
    hs->spr.playbackRate = (u8)luaL_checkinteger(L, 2);
    return 0;
}

static int HudSprite_GetSpeed(lua_State *L)
{
    LuaHudSprite *hs = CheckHudSprite(L, 1);
    lua_pushinteger(L, hs->spr.playbackRate);
    return 1;
}

static int HudSprite_SetFrameFlags(lua_State *L)
{
    LuaHudSprite *hs = CheckHudSprite(L, 1);
    hs->spr.frameFlags = (u32)luaL_checkinteger(L, 2);
    return 0;
}

static int HudSprite_Update(lua_State *L)
{
    LuaHudSprite *hs = CheckHudSprite(L, 1);
    SpriteAnim_Step(&hs->spr);
    return 0;
}

static int HudSprite_Reset(lua_State *L)
{
    LuaHudSprite *hs = CheckHudSprite(L, 1);
    hs->spr.lastVariantId = -1;
    return 0;
}

static void DrawSpriteWithOpts(lua_State *L, SpriteInstance *s, int optsIdx)
{
    bool32 doUpdate = TRUE;
    bool32 hasTransform = FALSE;
    bool32 allocAffine = FALSE;
    u16 colorId = COLORS_NONE;
    SpriteAffineParams tf;

    memset(&tf, 0, sizeof(tf));
    tf.x = s->x;
    tf.y = s->y;
    tf.qScaleX = Q(1);
    tf.qScaleY = Q(1);

    if (optsIdx > 0 && lua_istable(L, optsIdx)) {
        lua_getfield(L, optsIdx, "colors");
        if (lua_isstring(L, -1)) {
            colorId = Colors_Find(lua_tostring(L, -1));
        }
        lua_pop(L, 1);

        lua_getfield(L, optsIdx, "update");
        if (lua_isboolean(L, -1)) {
            doUpdate = lua_toboolean(L, -1);
        }
        lua_pop(L, 1);

        lua_getfield(L, optsIdx, "rotation");
        if (lua_isinteger(L, -1)) {
            tf.rotation = (u16)lua_tointeger(L, -1);
            hasTransform = TRUE;
        }
        lua_pop(L, 1);

        lua_getfield(L, optsIdx, "scale_x");
        if (lua_isinteger(L, -1)) {
            tf.qScaleX = (s16)lua_tointeger(L, -1);
            hasTransform = TRUE;
        }
        lua_pop(L, 1);

        lua_getfield(L, optsIdx, "scale_y");
        if (lua_isinteger(L, -1)) {
            tf.qScaleY = (s16)lua_tointeger(L, -1);
            hasTransform = TRUE;
        }
        lua_pop(L, 1);

        lua_getfield(L, optsIdx, "affine");
        if (lua_isboolean(L, -1)) {
            allocAffine = lua_toboolean(L, -1);
        }
        lua_pop(L, 1);
    }

    if (hasTransform) {
        if (allocAffine) {
            s->frameFlags = gAffineSlotNext | 0x40020;
            gAffineSlotNext += 1;
        }
        SpriteXform_Apply(s, &tf);
    }

    if (doUpdate) {
        SpriteAnim_Step(s);
    }

    s->colors = colorId;
    SpriteDraw_Emit(s);
    s->colors = COLORS_NONE;
}

static int HudSprite_Draw(lua_State *L)
{
    LuaHudSprite *hs = CheckHudSprite(L, 1);
    int optsIdx = 0;

    if (lua_isinteger(L, 2)) {
        hs->spr.x = (s16)lua_tointeger(L, 2);
    }
    if (lua_isinteger(L, 3)) {
        hs->spr.y = (s16)lua_tointeger(L, 3);
    }
    if (lua_istable(L, 4)) {
        optsIdx = 4;
    } else if (lua_istable(L, 2)) {
        optsIdx = 2;
    }

    DrawSpriteWithOpts(L, &hs->spr, optsIdx);
    return 0;
}

static int Ui_DrawSpriteHud(lua_State *L)
{
    s16 anim = (s16)luaL_checkinteger(L, 1);
    u16 variant = (u16)luaL_optinteger(L, 2, 0);
    s16 x = (s16)luaL_checkinteger(L, 3);
    s16 y = (s16)luaL_checkinteger(L, 4);
    struct {
        SpriteInstance s;
        HitboxSlot extraHitboxes[15];
    } buf;

    InitHudSprite(&buf.s, anim, variant);
    buf.s.x = x;
    buf.s.y = y;
    if (lua_istable(L, 5)) {
        ApplyHudSpriteOpts(L, 5, &buf.s);
    }
    DrawSpriteWithOpts(L, &buf.s, lua_istable(L, 5) ? 5 : 0);
    return 0;
}

static int Ui_BeginHudPass(lua_State *L)
{
    (void)L;
    Platform_BeginHudPass();
    return 0;
}

static int Ui_EndHudPass(lua_State *L)
{
    (void)L;
    Platform_EndHudPass();
    return 0;
}

/* ============================== sa3.ScreenFadeState & GBA regs ============================== */

typedef struct {
    ScreenFadeState fade;
} LuaScreenFade;

static int Ui_FadeNew(lua_State *L)
{
    LuaScreenFade *lf = (LuaScreenFade *)lua_newuserdatauv(L, sizeof(LuaScreenFade), 0);
    memset(&lf->fade, 0, sizeof(lf->fade));
    lf->fade.windowId = (u8)luaL_optinteger(L, 1, 0);
    lf->fade.flags = (u16)luaL_optinteger(L, 2, 1);
    lf->fade.level = (s16)luaL_optinteger(L, 3, 0);
    lf->fade.speed = (u16)luaL_optinteger(L, 4, Q(4));
    lf->fade.blendCtrlValue = (u16)luaL_optinteger(L, 5, 0xBF);
    lf->fade.blendAlphaValue = (u16)luaL_optinteger(L, 6, 0);
    luaL_setmetatable(L, MT_SCREEN_FADE);
    return 1;
}

static int ScreenFade_Update(lua_State *L)
{
    LuaScreenFade *lf = (LuaScreenFade *)luaL_checkudata(L, 1, MT_SCREEN_FADE);
    lua_pushboolean(L, ScreenFade_Advance(&lf->fade) != FADE_STATE_ACTIVE);
    return 1;
}

static int ScreenFade_Reset(lua_State *L)
{
    LuaScreenFade *lf = (LuaScreenFade *)luaL_checkudata(L, 1, MT_SCREEN_FADE);
    lf->fade.windowId = (u8)luaL_optinteger(L, 2, 0);
    lf->fade.flags = (u16)luaL_optinteger(L, 3, 1);
    lf->fade.level = (s16)luaL_optinteger(L, 4, 0);
    lf->fade.speed = (u16)luaL_optinteger(L, 5, Q(4));
    lf->fade.blendCtrlValue = (u16)luaL_optinteger(L, 6, 0xBF);
    lf->fade.blendAlphaValue = (u16)luaL_optinteger(L, 7, 0);
    return 0;
}

static int Ui_HostFadeUpdate(lua_State *L)
{
    ScreenFadeState *fade = (ScreenFadeState *)ModLuaScreens_GetHostData(gRunningTask);
    if (fade == NULL) {
        lua_pushboolean(L, 1);
        return 1;
    }
    lua_pushboolean(L, ScreenFade_Advance(fade) != FADE_STATE_ACTIVE);
    return 1;
}

static int Ui_SetDispCntBits(lua_State *L)
{
    u16 setMask = (u16)luaL_optinteger(L, 1, 0);
    u16 clearMask = (u16)luaL_optinteger(L, 2, 0);
    gDisplayControl = (gDisplayControl | setMask) & (u16)(~clearMask);
    return 0;
}

static u16 ClampWinCoord(lua_Integer v)
{
    if (v < 0) {
        return 0;
    }
    if (v > 0xFFFF) {
        return 0xFFFF;
    }
    return (u16)v;
}

static void GetHudWorldViewport(s32 *outW, s32 *outH);

static u16 ScaleHudWinCoord(u16 coord, s32 hudSpan, s32 worldSpan)
{
    if (hudSpan > 0 && worldSpan > 0 && hudSpan != worldSpan) {
        s32 scaled = ((s32)coord * worldSpan + (hudSpan / 2)) / hudSpan;
        if (scaled < 0) {
            return 0;
        }
        if (scaled > 0xFFFF) {
            return 0xFFFF;
        }
        return (u16)scaled;
    }
    return coord;
}

static int Ui_SetWin(lua_State *L)
{
    int winIdx = (int)luaL_checkinteger(L, 1);
    u16 left = ClampWinCoord(luaL_checkinteger(L, 2));
    u16 top = ClampWinCoord(luaL_checkinteger(L, 3));
    u16 right = ClampWinCoord(luaL_checkinteger(L, 4));
    u16 bottom = ClampWinCoord(luaL_checkinteger(L, 5));

    if (gHudOamTaggingActive) {
        s32 worldW = 0, worldH = 0;
        GetHudWorldViewport(&worldW, &worldH);
        left = ScaleHudWinCoord(left, (s32)DISPLAY_WIDTH, worldW);
        right = ScaleHudWinCoord(right, (s32)DISPLAY_WIDTH, worldW);
        top = ScaleHudWinCoord(top, (s32)DISPLAY_HEIGHT, worldH);
        bottom = ScaleHudWinCoord(bottom, (s32)DISPLAY_HEIGHT, worldH);
    }

    if (winIdx == 0) {
        gWindowRegs[WINREG_WIN0H] = WIN_RANGE(left, right);
        gWindowRegs[WINREG_WIN0V] = WIN_RANGE(top, bottom);
    } else if (winIdx == 1) {
        gWindowRegs[WINREG_WIN1H] = WIN_RANGE(left, right);
        gWindowRegs[WINREG_WIN1V] = WIN_RANGE(top, bottom);
    }
    if (!lua_isnoneornil(L, 6)) {
        gWindowRegs[WINREG_WININ] = (winreg_t)(u32)luaL_checkinteger(L, 6);
    }
    if (!lua_isnoneornil(L, 7)) {
        gWindowRegs[WINREG_WINOUT] = (winreg_t)(u32)luaL_checkinteger(L, 7);
    }
    return 0;
}

static int Ui_SetBld(lua_State *L)
{
    gBlendRegs.ctrlBits = (u16)luaL_optinteger(L, 1, 0);
    gBlendRegs.alphaWeights = (u16)luaL_optinteger(L, 2, 0);
    gBlendRegs.fadeAmount = (u16)luaL_optinteger(L, 3, 0);
    return 0;
}

static int Ui_SetBgPalette0(lua_State *L)
{
    ColorBits col = (ColorBits)luaL_checkinteger(L, 1);
    gBgPaletteShadow[0] = PaletteFilter_MapColor(col);
    gCoreFlags |= SYS_FLAG_BG_PAL_DIRTY;
    return 0;
}

static int Ui_PlaySfxId(lua_State *L)
{
    u16 songId = (u16)luaL_checkinteger(L, 1);
    m4aSongNumStart(songId);
    return 0;
}

/* ============================== sa3.stage.hud_state ============================== */

static void GetHudWorldViewport(s32 *outW, s32 *outH)
{
    if (gHudOamTaggingActive) {
        f32 zoom = gCameraZoomCurrent;
        s32 w;
        s32 h;
        if (zoom < 0.50f) {
            zoom = 0.50f;
        }
        if (zoom > 2.00f) {
            zoom = 2.00f;
        }
        w = (s32)lroundf((f32)gBaseDisplayWidth / zoom) & ~1;
        h = (s32)lroundf((f32)gBaseDisplayHeight / zoom) & ~1;
        if (w < 120) {
            w = 120;
        }
        if (w > MAX_DISPLAY_WIDTH) {
            w = MAX_DISPLAY_WIDTH;
        }
        if (h < 80) {
            h = 80;
        }
        if (h > MAX_DISPLAY_HEIGHT) {
            h = MAX_DISPLAY_HEIGHT;
        }
        *outW = w;
        *outH = h;
    } else {
        *outW = (s32)DISPLAY_WIDTH;
        *outH = (s32)DISPLAY_HEIGHT;
    }
}

static bool32 MpPlayerIsOnScreen(s16 pid, s32 worldW, s32 worldH)
{
    PlayerActor *p = &gPlayers[pid];
    SpriteInstanceHb2 *s;
    if (p->bodyDraw == NULL) {
        return FALSE;
    }
    s = &p->bodyDraw->s;
    if ((s32)s->x >= 1 && (s32)s->x <= worldW - 1) {
        s16 y = s->y;
        if ((y > 0) && (y < worldH)) {
            return TRUE;
        }
    }
    return FALSE;
}

static int Stage_HudState(lua_State *L)
{
    PlayerActor *p = PLAYER_FROM_SLOT_A(PLAYER_SLOT_A);
    PlayerActor *p2 = PLAYER_FROM_SLOT_A(PLAYER_SLOT_B);
    s16 p1Char = p->identityBits.character;
    s16 p2Char = p2->identityBits.character;
    s16 lifeAnim1 = ANIMATION_LIFE_ICONS, lifeAnim2 = ANIMATION_LIFE_ICONS;
    u16 lifeVar1 = 0, lifeVar2 = 0;
    u8 teamType;
    u16 timerFrames = gStageData.stageClock;
    s32 timerSecsTotal = Div(timerFrames, 60);
    s32 timerMins = Div(timerSecsTotal, 60);
    s32 timerSecs;
    s32 remFrames;
    s8 specialKeys = 0;
    s16 chaoCount = 0;
    bool32 emeraldGot = FALSE;

    if (timerMins < 0) {
        timerMins = 0;
    } else if (timerMins > 10) {
        timerMins = 10;
    }
    timerSecs = timerSecsTotal - kBonusGameFrameTotalsByCount[timerMins];
    if (timerSecs < 0) {
        timerSecs = 0;
    } else if (timerSecs > 60) {
        timerSecs = 60;
    }
    remFrames = ((s32)timerFrames - kBonusGameFrameTotalsByCount[timerSecs]) - (s32)kBonusTimerMinuteFrames[timerMins];
    if (remFrames < 0) {
        remFrames = 0;
    } else if (remFrames > 59) {
        remFrames = 59;
    }

    ModChar_LifeIcon(p1Char, &lifeAnim1, &lifeVar1);
    ModChar_LifeIcon(p2Char, &lifeAnim2, &lifeVar2);
    if (gStageData.zone == ZONE_INDEX_EXTRA) {
        if (lifeAnim1 == ANIMATION_LIFE_ICONS) {
            lifeVar1 = 5;
        }
        if (lifeAnim2 == ANIMATION_LIFE_ICONS) {
            lifeVar2 = 6;
        }
    }

    teamType = ModChar_TeamTypeVariant(p1Char, p2Char);

    if (gStageData.zone < 7) {
        specialKeys = ACTIVE_SAVE_PTR->keyCounts[gStageData.zone];
        if (specialKeys < 0) {
            specialKeys = 0;
        } else if (specialKeys > 9) {
            specialKeys = 9;
        }
        chaoCount = SaveGame_CountZoneChao(gStageData.zone);
        if (chaoCount < 0) {
            chaoCount = 0;
        } else if (chaoCount > 10) {
            chaoCount = 10;
        }
        emeraldGot = ModCampaign_HasWorldCollectible(gStageData.zone) != 0;
    }

    lua_createtable(L, 0, 28);

    lua_pushinteger(L, ACTIVE_PLAY_MODE);
    lua_setfield(L, -2, "game_mode");
    lua_pushinteger(L, gStageData.zone);
    lua_setfield(L, -2, "zone");
    lua_pushinteger(L, gStageData.act);
    lua_setfield(L, -2, "act");
    lua_pushinteger(L, gStageData.mapId);
    lua_setfield(L, -2, "level");
    lua_pushinteger(L, DISPLAY_WIDTH);
    lua_setfield(L, -2, "display_width");
    lua_pushinteger(L, DISPLAY_HEIGHT);
    lua_setfield(L, -2, "display_height");

    lua_pushinteger(L, gStageData.ringCount);
    lua_setfield(L, -2, "rings");
    lua_pushinteger(L, gStageData.lives);
    lua_setfield(L, -2, "lives");
    lua_pushinteger(L, gStageData.stageClock);
    lua_setfield(L, -2, "level_timer");
    lua_pushinteger(L, gStageData.timer);
    lua_setfield(L, -2, "timer");
    lua_pushinteger(L, gStageData.disableTimeLimit);
    lua_setfield(L, -2, "disable_time_limit");
    lua_pushinteger(L, gStageData.actSpKeyTaken);
    lua_setfield(L, -2, "act_sp_key_taken");
    lua_pushinteger(L, gStageData.hudHidden);
    lua_setfield(L, -2, "hud_hidden");

    lua_pushinteger(L, specialKeys);
    lua_setfield(L, -2, "special_keys");
    lua_pushinteger(L, chaoCount);
    lua_setfield(L, -2, "chao_count");
    lua_pushboolean(L, emeraldGot);
    lua_setfield(L, -2, "emerald_collected");

    lua_pushinteger(L, timerMins);
    lua_setfield(L, -2, "timer_mins");
    lua_pushinteger(L, kBonusTimerSecondDigits[timerSecs][0]);
    lua_setfield(L, -2, "timer_secs_tens");
    lua_pushinteger(L, kBonusTimerSecondDigits[timerSecs][1]);
    lua_setfield(L, -2, "timer_secs_ones");
    lua_pushinteger(L, kBonusTimerFrameDigits[remFrames][0] - 10);
    lua_setfield(L, -2, "timer_cs_tens");
    lua_pushinteger(L, kBonusTimerFrameDigits[remFrames][1] - 10);
    lua_setfield(L, -2, "timer_cs_ones");
    lua_pushinteger(L, remFrames);
    lua_setfield(L, -2, "timer_rem_frames");

    lua_pushinteger(L, p1Char);
    lua_setfield(L, -2, "p1_char");
    lua_pushinteger(L, p2Char);
    lua_setfield(L, -2, "p2_char");
    lua_pushinteger(L, lifeAnim1);
    lua_setfield(L, -2, "p1_life_anim");
    lua_pushinteger(L, lifeVar1);
    lua_setfield(L, -2, "p1_life_variant");
    lua_pushinteger(L, lifeAnim2);
    lua_setfield(L, -2, "p2_life_anim");
    lua_pushinteger(L, lifeVar2);
    lua_setfield(L, -2, "p2_life_variant");
    lua_pushinteger(L, (teamType <= 2) ? (lua_Integer)teamType : -1);
    lua_setfield(L, -2, "team_type_variant");

    if (ACTIVE_PLAY_MODE == GAME_MODE_MP_MULTI_PACK && gStageData.mapId < LEVEL_ID_COUNT) {
        const PointU16 *respawn = kStageRespawnPointsByLevel[gStageData.mapId];
        const StageUiGoalInfo *goal = kStageUiCourseGoalByLevel[gStageData.mapId];
        s32 startX = respawn->x;
        s32 startY = respawn->y;
        s32 axis = goal->progressAlongY;
        s32 span = (axis == 0) ? ((s32)goal->goalX - startX) : ((s32)goal->goalY - startY);
        s32 barSpan = (s32)DISPLAY_WIDTH - 16;
        s32 worldW = (s32)DISPLAY_WIDTH;
        s32 worldH = (s32)DISPLAY_HEIGHT;
        PlayerActor *localP = &gPlayers[gStageData.playerIndex];

        GetHudWorldViewport(&worldW, &worldH);

        if (span == 0) {
            span = 1;
        }

        lua_createtable(L, MULTI_SIO_PLAYERS_MAX, 0);
        for (s16 i = 0; i < MULTI_SIO_PLAYERS_MAX; i++) {
            PlayerActor *mp = &gPlayers[i];
            s16 ch = mp->identityBits.character;
            s16 lAnim = ANIMATION_LIFE_ICONS;
            u16 lVar = 0;
            s16 indAnim = ANIMATION_INDICATOR_SONIC;
            u16 indVar = 0;
            bool32 showBar = (mp->identityBits.inputSource > 0) && (mp->identityBits.inputSource < 4);
            bool32 showArrow = (gStageData.playerIndex != i) && (mp->identityBits.inputSource == 3)
                               && !MpPlayerIsOnScreen(i, worldW, worldH);
            bool32 isPartner = (gStageData.playerIndex == mp->identityBits.partnerIndex);
            s32 barX = 8;
            s16 arrowX = 16, arrowY = 24;
            u16 arrowRot = 0;

            ModChar_LifeIcon(ch, &lAnim, &lVar);
            if (!ModChar_MpIndicator(ch, &indAnim, &indVar)) {
                indAnim = ANIMATION_INDICATOR_SONIC;
                indVar = 0;
            }

            if (showBar) {
                s32 delta = (axis == 0) ? ((mp->qWorldX >> 8) - startX) : ((mp->qWorldY >> 8) - startY);
                s32 pos = Div(delta * barSpan, span);
                if (pos < 0) {
                    pos = 0;
                } else if (pos > barSpan) {
                    pos = barSpan;
                }
                barX = pos + 8;
            }

            if (showArrow) {
                s16 dx = I(localP->qWorldX - mp->qWorldX);
                s16 dy = I(localP->qWorldY - mp->qWorldY);
                s32 screenX = (s32)(-dx + (I(localP->qWorldX) - gCameraState.x));
                s32 screenY = (s32)(-dy + (I(localP->qWorldY) - gCameraState.y));
                arrowRot = (u16)((Sprite_CalcVectorAngle(dy >> 2, dx >> 2) - Q(1)) & TRIG_INDEX_MASK);
                if (worldW > 0 && worldW != (s32)DISPLAY_WIDTH) {
                    screenX = (screenX * (s32)DISPLAY_WIDTH) / worldW;
                }
                if (worldH > 0 && worldH != (s32)DISPLAY_HEIGHT) {
                    screenY = (screenY * (s32)DISPLAY_HEIGHT) / worldH;
                }
                if (screenX < 16) {
                    screenX = 16;
                } else if (screenX > (s32)DISPLAY_WIDTH - 16) {
                    screenX = (s32)DISPLAY_WIDTH - 16;
                }
                if (screenY <= 0x17) {
                    screenY = 0x18;
                } else if (screenY > (s32)DISPLAY_HEIGHT - 32) {
                    screenY = (s32)DISPLAY_HEIGHT - 32;
                }
                arrowX = (s16)screenX;
                arrowY = (s16)screenY;
            }

            lua_createtable(L, 0, 12);
            lua_pushinteger(L, ch);
            lua_setfield(L, -2, "char_id");
            lua_pushinteger(L, lAnim);
            lua_setfield(L, -2, "life_anim");
            lua_pushinteger(L, lVar);
            lua_setfield(L, -2, "life_variant");
            lua_pushinteger(L, indAnim);
            lua_setfield(L, -2, "indicator_anim");
            lua_pushinteger(L, indVar);
            lua_setfield(L, -2, "indicator_variant");
            lua_pushboolean(L, showBar);
            lua_setfield(L, -2, "show_bar");
            lua_pushinteger(L, barX);
            lua_setfield(L, -2, "bar_x");
            lua_pushboolean(L, showArrow);
            lua_setfield(L, -2, "show_arrow");
            lua_pushboolean(L, isPartner);
            lua_setfield(L, -2, "is_partner");
            lua_pushinteger(L, arrowX);
            lua_setfield(L, -2, "arrow_x");
            lua_pushinteger(L, arrowY);
            lua_setfield(L, -2, "arrow_y");
            lua_pushinteger(L, arrowRot);
            lua_setfield(L, -2, "arrow_rot");
            lua_rawseti(L, -2, i + 1);
        }
        lua_setfield(L, -2, "mp_players");
    }

    return 1;
}

/* ============================== sa3.stage.results_state & results_finish ============================== */

static void ResolveResultsName(int rosterId, s16 *anim, u16 *variant, s16 *width)
{
    *anim = ANIMATION_MP_TXT_CHARS_AND_ACTS;
    *variant = 0;
    *width = 48;
    if (ModChar_ResultsName(rosterId, anim, variant, width)) {
        if (*width <= 0) {
            *width = 48;
        }
    }
}

static int Stage_ResultsState(lua_State *L)
{
    PlayerActor *p = &gPlayers[gStageData.playerIndex];
    int char1 = p->identityBits.character;
    int char2 = gPlayers[p->identityBits.partnerIndex].identityBits.character;
    int widthChar1 = char1;
    int widthChar2 = char2;
    s16 anim1, anim2;
    u16 var1, var2;
    s16 w1, w2;
    u32 levelTimer = gStageData.stageClock;
    u8 remFrames = (u8)Mod((s32)levelTimer, 60);
    u16 totalSecs = (u16)Div((s32)levelTimer, 60);
    u8 mins = (u8)Div((s32)totalSecs, 60);
    u16 secs = (u16)(totalSecs - (mins * 60));
    u16 level = ACTIVE_LEVEL_ID;
    u8 medalNoUnk20 = 2;
    u8 medal = 2;
    u8 taRank = 5;

    if (ACTIVE_PLAY_MODE == GAME_MODE_MP_STORY_COOP) {
        char1 = gPlayers[PLAYER_SLOT_A].identityBits.character;
        char2 = gPlayers[PLAYER_SLOT_B].identityBits.character;
        widthChar1 = char1;
        widthChar2 = char2;
    }

    /* Optional explicit character overrides (used by boss-clear overlay banner BossClearTally_Create). */
    if (!lua_isnoneornil(L, 1)) {
        char1 = (int)luaL_checkinteger(L, 1);
    }
    if (!lua_isnoneornil(L, 2)) {
        char2 = (int)luaL_checkinteger(L, 2);
    }

    ResolveResultsName(char1, &anim1, &var1, &w1);
    ResolveResultsName(char2, &anim2, &var2, &w2);
    if (widthChar1 != char1) {
        s16 tmpA;
        u16 tmpV;
        ResolveResultsName(widthChar1, &tmpA, &tmpV, &w1);
    }
    if (widthChar2 != char2) {
        s16 tmpA;
        u16 tmpV;
        ResolveResultsName(widthChar2, &tmpA, &tmpV, &w2);
    }

    if (level < LEVEL_ID_COUNT) {
        if (levelTimer <= kGameMedalTimeThresholds[level][0]) {
            medalNoUnk20 = 0;
        } else if (levelTimer <= kGameMedalTimeThresholds[level][1]) {
            medalNoUnk20 = 1;
        } else {
            medalNoUnk20 = 2;
        }
    }
    medal = (gStageData.hadTimeOver != 0) ? 2 : medalNoUnk20;

    if (ACTIVE_PLAY_MODE == PLAY_MODE_TIME_TRIAL || ACTIVE_PLAY_MODE == PLAY_MODE_BOSS_TIME_TRIAL) {
        u8 zone = gStageData.zone;
        u8 act = gStageData.act;
        u8 actIdx = (act == 7) ? 3 : (u8)(act - 3);
        if (zone < 7 && actIdx < 4) {
            for (taRank = 0; taRank < 5; taRank++) {
                if (ACTIVE_SAVE_PTR->bestTimes.entries[zone][actIdx][taRank].time > levelTimer) {
                    break;
                }
            }
        }
    }

    lua_createtable(L, 0, 22);
    lua_pushinteger(L, ACTIVE_PLAY_MODE);
    lua_setfield(L, -2, "game_mode");
    lua_pushinteger(L, gStageData.zone);
    lua_setfield(L, -2, "zone");
    lua_pushinteger(L, gStageData.act);
    lua_setfield(L, -2, "act");
    lua_pushinteger(L, gStageData.mapId);
    lua_setfield(L, -2, "level");
    lua_pushinteger(L, gStageData.language);
    lua_setfield(L, -2, "language");
    lua_pushinteger(L, DISPLAY_WIDTH);
    lua_setfield(L, -2, "display_width");
    lua_pushinteger(L, DISPLAY_HEIGHT);
    lua_setfield(L, -2, "display_height");
    lua_pushinteger(L, levelTimer);
    lua_setfield(L, -2, "level_timer");

    lua_pushinteger(L, char1);
    lua_setfield(L, -2, "p1_char");
    lua_pushinteger(L, char2);
    lua_setfield(L, -2, "p2_char");
    lua_pushinteger(L, anim1);
    lua_setfield(L, -2, "p1_name_anim");
    lua_pushinteger(L, var1);
    lua_setfield(L, -2, "p1_name_variant");
    lua_pushinteger(L, w1);
    lua_setfield(L, -2, "p1_name_width");
    lua_pushinteger(L, anim2);
    lua_setfield(L, -2, "p2_name_anim");
    lua_pushinteger(L, var2);
    lua_setfield(L, -2, "p2_name_variant");
    lua_pushinteger(L, w2);
    lua_setfield(L, -2, "p2_name_width");

    lua_pushinteger(L, medal);
    lua_setfield(L, -2, "medal");
    lua_pushinteger(L, medalNoUnk20);
    lua_setfield(L, -2, "medal_no_unk20");
    lua_pushinteger(L, taRank);
    lua_setfield(L, -2, "ta_rank");

    /* 7 time digit variants in ANIMATION_MP_TXT_CHARS_AND_ACTS (right-to-left: ff1, ff0, :, ss1, ss0, :, m). */
    lua_createtable(L, 7, 0);
    lua_pushinteger(L, kTimerDigitsCentiseconds[remFrames][1] + 0xD);
    lua_rawseti(L, -2, 1);
    lua_pushinteger(L, kTimerDigitsCentiseconds[remFrames][0] + 0xD);
    lua_rawseti(L, -2, 2);
    lua_pushinteger(L, 0xC);
    lua_rawseti(L, -2, 3);
    lua_pushinteger(L, kTimerDigitsSeconds[secs][1] + 0xD);
    lua_rawseti(L, -2, 4);
    lua_pushinteger(L, kTimerDigitsSeconds[secs][0] + 0xD);
    lua_rawseti(L, -2, 5);
    lua_pushinteger(L, 0xC);
    lua_rawseti(L, -2, 6);
    lua_pushinteger(L, mins + 0xD);
    lua_rawseti(L, -2, 7);
    lua_setfield(L, -2, "time_variants");

    return 1;
}

static int Stage_ResultsFinish(lua_State *L)
{
    const char *action = luaL_optstring(L, 1, "act_clear");
    ModLua_DenyInAudioScope(L, "sa3.stage.results_finish");
    if (strcmp(action, "set_hud_hidden") == 0) {
        gStageData.hudHidden = (u8)luaL_optinteger(L, 2, 1);
        return 0;
    }
    if (strcmp(action, "boss_clear") == 0) {
        PlayerActor *p = PLAYER_FROM_SLOT_A(0);
        PlayerActor *p2 = PLAYER_FROM_SLOT_A(1);
        s16 character1 = p->identityBits.character;
        s16 character2 = p2->identityBits.character;

        StageController_DestroyPlayersAndCamera();
        TASKS_DESTROY_EVERY();

        BG_UPDATE_QUEUE_STALL();
        gBgSpriteListCount = 0;
        VRAM_COPY_QUEUE_STALL();

        if (gStageData.playerIndex > p->identityBits.partnerIndex) {
            s16 characterTemp = character1;
            character1 = character2;
            character2 = characterTemp;
        }

        BossClear_Create(character1, character2);
        return 0;
    }
    Code13_ResultsFinish();
    return 0;
}

/* Wraps sa3.Stage.__index to add hud_state, results_state, results_finish without touching mod_lua_api.c. */
static int Stage3f_Index(lua_State *L)
{
    const char *k = luaL_checkstring(L, 2);
    if (strcmp(k, "hud_state") == 0) {
        lua_pushcfunction(L, Stage_HudState);
        return 1;
    }
    if (strcmp(k, "results_state") == 0) {
        lua_pushcfunction(L, Stage_ResultsState);
        return 1;
    }
    if (strcmp(k, "results_finish") == 0) {
        lua_pushcfunction(L, Stage_ResultsFinish);
        return 1;
    }
    lua_pushvalue(L, lua_upvalueindex(1));
    lua_pushvalue(L, 1);
    lua_pushvalue(L, 2);
    lua_call(L, 2, 1);
    return 1;
}

/* ============================== Install & Reset ============================== */

void ModLuaScreens3f_Install(lua_State *L)
{
    /* Stack top: plain `sa3` table (before sealing). */
    static const luaL_Reg kHudSpriteMethods[] = {
        { "set", HudSprite_Set },
        { "set_pos", HudSprite_SetPos },
        { "set_speed", HudSprite_SetSpeed },
        { "get_speed", HudSprite_GetSpeed },
        { "set_frame_flags", HudSprite_SetFrameFlags },
        { "update", HudSprite_Update },
        { "reset", HudSprite_Reset },
        { "draw", HudSprite_Draw },
        { NULL, NULL },
    };
    static const luaL_Reg kScreenFadeMethods[] = {
        { "update", ScreenFade_Update },
        { "reset", ScreenFade_Reset },
        { NULL, NULL },
    };

    if (luaL_newmetatable(L, MT_HUD_SPRITE)) {
        luaL_newlib(L, kHudSpriteMethods);
        lua_setfield(L, -2, "__index");
        lua_pushboolean(L, 0);
        lua_setfield(L, -2, "__metatable");
    }
    lua_pop(L, 1);

    if (luaL_newmetatable(L, MT_SCREEN_FADE)) {
        luaL_newlib(L, kScreenFadeMethods);
        lua_setfield(L, -2, "__index");
        lua_pushboolean(L, 0);
        lua_setfield(L, -2, "__metatable");
    }
    lua_pop(L, 1);

    /* Add HUD & results drawing helpers onto `sa3.ui`. */
    lua_getfield(L, -1, "ui");
    if (lua_istable(L, -1)) {
        static const luaL_Reg kUi3f[] = {
            { "begin_hud_pass", Ui_BeginHudPass },
            { "end_hud_pass", Ui_EndHudPass },
            { "hud_sprite", Ui_HudSprite },
            { "draw_sprite_hud", Ui_DrawSpriteHud },
            { "fade_new", Ui_FadeNew },
            { "host_fade_update", Ui_HostFadeUpdate },
            { "set_dispcnt_bits", Ui_SetDispCntBits },
            { "set_win", Ui_SetWin },
            { "set_bld", Ui_SetBld },
            { "set_bg_palette0", Ui_SetBgPalette0 },
            { "play_sfx_id", Ui_PlaySfxId },
            { NULL, NULL },
        };
        luaL_setfuncs(L, kUi3f, 0);
    }
    lua_pop(L, 1);

    /* Chain `sa3.Stage` __index so `sa3.stage.hud_state`, `results_state`, `results_finish` resolve. */
    if (luaL_getmetatable(L, "sa3.Stage") == LUA_TTABLE) {
        lua_getfield(L, -1, "__index");
        if (lua_isfunction(L, -1)) {
            lua_pushcclosure(L, Stage3f_Index, 1);
            lua_setfield(L, -2, "__index");
        } else {
            lua_pop(L, 1);
        }
    }
    lua_pop(L, 1);
}

void ModLuaScreens3f_Reset(void)
{
    /* No static heap state to release. */
}
