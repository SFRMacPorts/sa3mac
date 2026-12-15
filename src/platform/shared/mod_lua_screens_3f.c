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
 * Results / Act-Clear / Boss-Clear Banner (data/lua/screens/results.lua).
 *
 * Exposes:
 *   sa3.stage.hud_state()
 *   sa3.stage.results_state([paramA, paramB])
 *   sa3.stage.results_finish(action)
 *   sa3.ui.begin_hud_pass() / end_hud_pass()
 *   sa3.ui.hud_sprite(anim, variant [, opts])  -> sa3.HudSprite userdata
 *   sa3.ui.draw_sprite_hud(anim, variant, x, y [, opts])
 *   sa3.ui.fade_new(...)                       -> sa3.ScreenFade userdata
 *   sa3.ui.host_fade_update()
 *   sa3.ui.set_dispcnt_bits(set_mask, clear_mask)
 *   sa3.ui.set_win(win_idx, left, top, right, bottom [, winin, winout])
 *   sa3.ui.set_bld(cnt, alpha, y)
 *   sa3.ui.set_bg_palette0(color_raw)
 *   sa3.ui.play_sfx_id(song_id)
 */

#define MT_HUD_SPRITE  "sa3.HudSprite"
#define MT_SCREEN_FADE "sa3.ScreenFade"

extern const u8 gUnknown_080CF8BC[61][2];
extern const s16 sFrameCountPerSecond[61];
extern const u16 gUnknown_080CFA28[11];
extern const u8 gUnknown_080CF936[60][2];
extern const Vec2_u16 *gRespawnPositions[NUM_LEVEL_IDS];

typedef struct {
    u16 unk0;
    u16 unk2;
    u8 unk4;
} StageUiGoalInfo;

extern const StageUiGoalInfo *gUnknown_080D191C[NUM_LEVEL_IDS];

extern u8 gUnknown_080CE438[][2];
extern u8 gUnknown_080CE4B2[][2];
extern ColorRaw sub_80C4C0C(ColorRaw color);
extern void Code13_ResultsFinish(void);
extern void sub_8003D2C(void);
extern void sub_8053128(s16 character1, s16 character2);

/* ============================== sa3.HudSprite ============================== */

typedef struct {
    Sprite spr;
} LuaHudSprite;

static LuaHudSprite *CheckHudSprite(lua_State *L, int idx)
{
    return (LuaHudSprite *)luaL_checkudata(L, idx, MT_HUD_SPRITE);
}

static void InitHudSprite(Sprite *s, s16 anim, u16 variant)
{
    memset(s, 0, sizeof(*s));
    s->anim = anim;
    s->variant = variant;
    s->oamFlags = SPRITE_OAM_ORDER(6);
    s->animCursor = 0;
    s->qAnimDelay = 0;
    s->prevVariant = -1;
    s->animSpeed = 0x10;
    s->hitboxes[0].index = -1;
    s->frameFlags = 0;
    s->colors = COLORS_NONE;
}

static void ApplyHudSpriteOpts(lua_State *L, int idx, Sprite *s)
{
    if (!lua_istable(L, idx)) {
        return;
    }
    lua_getfield(L, idx, "oam_order");
    if (lua_isinteger(L, -1)) {
        s->oamFlags = SPRITE_OAM_ORDER((u16)lua_tointeger(L, -1));
    }
    lua_pop(L, 1);

    lua_getfield(L, idx, "oam_flags");
    if (lua_isinteger(L, -1)) {
        s->oamFlags = (u16)lua_tointeger(L, -1);
    }
    lua_pop(L, 1);

    lua_getfield(L, idx, "frame_flags");
    if (lua_isinteger(L, -1)) {
        s->frameFlags = (u32)lua_tointeger(L, -1);
    }
    lua_pop(L, 1);

    lua_getfield(L, idx, "speed");
    if (lua_isinteger(L, -1)) {
        s->animSpeed = (u8)lua_tointeger(L, -1);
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
    hs->spr.anim = (s16)luaL_checkinteger(L, 2);
    hs->spr.variant = (u16)luaL_optinteger(L, 3, 0);
    hs->spr.prevVariant = -1;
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
    hs->spr.animSpeed = (u8)luaL_checkinteger(L, 2);
    return 0;
}

static int HudSprite_GetSpeed(lua_State *L)
{
    LuaHudSprite *hs = CheckHudSprite(L, 1);
    lua_pushinteger(L, hs->spr.animSpeed);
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
    UpdateSpriteAnimation(&hs->spr);
    return 0;
}

static int HudSprite_Reset(lua_State *L)
{
    LuaHudSprite *hs = CheckHudSprite(L, 1);
    hs->spr.prevVariant = -1;
    return 0;
}

static void DrawSpriteWithOpts(lua_State *L, Sprite *s, int optsIdx)
{
    bool32 doUpdate = TRUE;
    bool32 hasTransform = FALSE;
    bool32 allocAffine = FALSE;
    u16 colorId = COLORS_NONE;
    SpriteTransform tf;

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
            s->frameFlags = gNextFreeAffineIndex | 0x40020;
            gNextFreeAffineIndex += 1;
        }
        TransformSprite(s, &tf);
    }

    if (doUpdate) {
        UpdateSpriteAnimation(s);
    }

    s->colors = colorId;
    DisplaySprite(s);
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
    Sprite s;

    InitHudSprite(&s, anim, variant);
    s.x = x;
    s.y = y;
    if (lua_istable(L, 5)) {
        ApplyHudSpriteOpts(L, 5, &s);
    }
    DrawSpriteWithOpts(L, &s, lua_istable(L, 5) ? 5 : 0);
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

/* ============================== sa3.ScreenFade & GBA regs ============================== */

typedef struct {
    ScreenFade fade;
} LuaScreenFade;

static int Ui_FadeNew(lua_State *L)
{
    LuaScreenFade *lf = (LuaScreenFade *)lua_newuserdatauv(L, sizeof(LuaScreenFade), 0);
    memset(&lf->fade, 0, sizeof(lf->fade));
    lf->fade.window = (u8)luaL_optinteger(L, 1, 0);
    lf->fade.flags = (u16)luaL_optinteger(L, 2, 1);
    lf->fade.brightness = (s16)luaL_optinteger(L, 3, 0);
    lf->fade.speed = (u16)luaL_optinteger(L, 4, Q(4));
    lf->fade.bldCnt = (u16)luaL_optinteger(L, 5, 0xBF);
    lf->fade.bldAlpha = (u16)luaL_optinteger(L, 6, 0);
    luaL_setmetatable(L, MT_SCREEN_FADE);
    return 1;
}

static int ScreenFade_Update(lua_State *L)
{
    LuaScreenFade *lf = (LuaScreenFade *)luaL_checkudata(L, 1, MT_SCREEN_FADE);
    lua_pushboolean(L, UpdateScreenFade(&lf->fade) != SCREEN_FADE_RUNNING);
    return 1;
}

static int ScreenFade_Reset(lua_State *L)
{
    LuaScreenFade *lf = (LuaScreenFade *)luaL_checkudata(L, 1, MT_SCREEN_FADE);
    lf->fade.window = (u8)luaL_optinteger(L, 2, 0);
    lf->fade.flags = (u16)luaL_optinteger(L, 3, 1);
    lf->fade.brightness = (s16)luaL_optinteger(L, 4, 0);
    lf->fade.speed = (u16)luaL_optinteger(L, 5, Q(4));
    lf->fade.bldCnt = (u16)luaL_optinteger(L, 6, 0xBF);
    lf->fade.bldAlpha = (u16)luaL_optinteger(L, 7, 0);
    return 0;
}

static int Ui_HostFadeUpdate(lua_State *L)
{
    ScreenFade *fade = (ScreenFade *)ModLuaScreens_GetHostData(gCurTask);
    if (fade == NULL) {
        lua_pushboolean(L, 1);
        return 1;
    }
    lua_pushboolean(L, UpdateScreenFade(fade) != SCREEN_FADE_RUNNING);
    return 1;
}

static int Ui_SetDispCntBits(lua_State *L)
{
    u16 setMask = (u16)luaL_optinteger(L, 1, 0);
    u16 clearMask = (u16)luaL_optinteger(L, 2, 0);
    gDispCnt = (gDispCnt | setMask) & (u16)(~clearMask);
    return 0;
}

static int Ui_SetWin(lua_State *L)
{
    int winIdx = (int)luaL_checkinteger(L, 1);
    int left = (int)luaL_checkinteger(L, 2);
    int top = (int)luaL_checkinteger(L, 3);
    int right = (int)luaL_checkinteger(L, 4);
    int bottom = (int)luaL_checkinteger(L, 5);

    if (winIdx == 0) {
        gWinRegs[WINREG_WIN0H] = WIN_RANGE(left, right);
        gWinRegs[WINREG_WIN0V] = WIN_RANGE(top, bottom);
    } else if (winIdx == 1) {
        gWinRegs[WINREG_WIN1H] = WIN_RANGE(left, right);
        gWinRegs[WINREG_WIN1V] = WIN_RANGE(top, bottom);
    }
    if (!lua_isnoneornil(L, 6)) {
        gWinRegs[4] = (u16)luaL_checkinteger(L, 6);
    }
    if (!lua_isnoneornil(L, 7)) {
        gWinRegs[5] = (u16)luaL_checkinteger(L, 7);
    }
    return 0;
}

static int Ui_SetBld(lua_State *L)
{
    gBldRegs.bldCnt = (u16)luaL_optinteger(L, 1, 0);
    gBldRegs.bldAlpha = (u16)luaL_optinteger(L, 2, 0);
    gBldRegs.bldY = (u16)luaL_optinteger(L, 3, 0);
    return 0;
}

static int Ui_SetBgPalette0(lua_State *L)
{
    ColorRaw col = (ColorRaw)luaL_checkinteger(L, 1);
    gBgPalette[0] = sub_80C4C0C(col);
    gFlags |= FLAGS_UPDATE_BACKGROUND_PALETTES;
    return 0;
}

static int Ui_PlaySfxId(lua_State *L)
{
    u16 songId = (u16)luaL_checkinteger(L, 1);
    m4aSongNumStart(songId);
    return 0;
}

/* ============================== sa3.stage.hud_state ============================== */

static bool32 MpPlayerIsOnScreen(s16 pid)
{
    Player *p = &gPlayers[pid];
    Sprite2 *s;
    if (p->spriteInfoBody == NULL) {
        return FALSE;
    }
    s = &p->spriteInfoBody->s;
    if ((u32)(u16)(s->x - 1) <= 0xEEU) {
        s16 y = s->y;
        if ((y > 0) && (s->y < DISPLAY_HEIGHT)) {
            return TRUE;
        }
    }
    return FALSE;
}

static int Stage_HudState(lua_State *L)
{
    Player *p = GET_SP_PLAYER_V0(PLAYER_1);
    Player *p2 = GET_SP_PLAYER_V0(PLAYER_2);
    s16 p1Char = p->charFlags.character;
    s16 p2Char = p2->charFlags.character;
    s16 lifeAnim1 = ANIM_LIFE_ICONS, lifeAnim2 = ANIM_LIFE_ICONS;
    u16 lifeVar1 = 0, lifeVar2 = 0;
    u8 teamType;
    u16 timerFrames = gStageData.levelTimer;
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
    timerSecs = timerSecsTotal - sFrameCountPerSecond[timerMins];
    if (timerSecs < 0) {
        timerSecs = 0;
    } else if (timerSecs > 60) {
        timerSecs = 60;
    }
    remFrames = ((s32)timerFrames - sFrameCountPerSecond[timerSecs]) - (s32)gUnknown_080CFA28[timerMins];
    if (remFrames < 0) {
        remFrames = 0;
    } else if (remFrames > 59) {
        remFrames = 59;
    }

    ModChar_LifeIcon(p1Char, &lifeAnim1, &lifeVar1);
    ModChar_LifeIcon(p2Char, &lifeAnim2, &lifeVar2);
    if (gStageData.zone == ZONE_EXTRA) {
        if (lifeAnim1 == ANIM_LIFE_ICONS) {
            lifeVar1 = 5;
        }
        if (lifeAnim2 == ANIM_LIFE_ICONS) {
            lifeVar2 = 6;
        }
    }

    teamType = ModChar_TeamTypeVariant(p1Char, p2Char);

    if (gStageData.zone < 7) {
        specialKeys = LOADED_SAVE->specialKeys[gStageData.zone];
        if (specialKeys < 0) {
            specialKeys = 0;
        } else if (specialKeys > 9) {
            specialKeys = 9;
        }
        chaoCount = GetChaoCount(gStageData.zone);
        if (chaoCount < 0) {
            chaoCount = 0;
        } else if (chaoCount > 10) {
            chaoCount = 10;
        }
        emeraldGot = ModCampaign_HasWorldCollectible(gStageData.zone) != 0;
    }

    lua_createtable(L, 0, 28);

    lua_pushinteger(L, CURRENT_GAME_MODE);
    lua_setfield(L, -2, "game_mode");
    lua_pushinteger(L, gStageData.zone);
    lua_setfield(L, -2, "zone");
    lua_pushinteger(L, gStageData.act);
    lua_setfield(L, -2, "act");
    lua_pushinteger(L, gStageData.currentLevel);
    lua_setfield(L, -2, "level");
    lua_pushinteger(L, DISPLAY_WIDTH);
    lua_setfield(L, -2, "display_width");
    lua_pushinteger(L, DISPLAY_HEIGHT);
    lua_setfield(L, -2, "display_height");

    lua_pushinteger(L, gStageData.rings);
    lua_setfield(L, -2, "rings");
    lua_pushinteger(L, gStageData.lives);
    lua_setfield(L, -2, "lives");
    lua_pushinteger(L, gStageData.levelTimer);
    lua_setfield(L, -2, "level_timer");
    lua_pushinteger(L, gStageData.timer);
    lua_setfield(L, -2, "timer");
    lua_pushinteger(L, gStageData.unk2);
    lua_setfield(L, -2, "unk2");
    lua_pushinteger(L, gStageData.flagSpKey);
    lua_setfield(L, -2, "flag_sp_key");
    lua_pushinteger(L, gStageData.unk85);
    lua_setfield(L, -2, "unk85");

    lua_pushinteger(L, specialKeys);
    lua_setfield(L, -2, "special_keys");
    lua_pushinteger(L, chaoCount);
    lua_setfield(L, -2, "chao_count");
    lua_pushboolean(L, emeraldGot);
    lua_setfield(L, -2, "emerald_collected");

    lua_pushinteger(L, timerMins);
    lua_setfield(L, -2, "timer_mins");
    lua_pushinteger(L, gUnknown_080CF8BC[timerSecs][0]);
    lua_setfield(L, -2, "timer_secs_tens");
    lua_pushinteger(L, gUnknown_080CF8BC[timerSecs][1]);
    lua_setfield(L, -2, "timer_secs_ones");
    lua_pushinteger(L, gUnknown_080CF936[remFrames][0] - 10);
    lua_setfield(L, -2, "timer_cs_tens");
    lua_pushinteger(L, gUnknown_080CF936[remFrames][1] - 10);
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

    if (CURRENT_GAME_MODE == GAME_MODE_MP_MULTI_PACK && gStageData.currentLevel < NUM_LEVEL_IDS) {
        const Vec2_u16 *respawn = gRespawnPositions[gStageData.currentLevel];
        const StageUiGoalInfo *goal = gUnknown_080D191C[gStageData.currentLevel];
        s32 startX = respawn->x;
        s32 startY = respawn->y;
        s32 axis = goal->unk4;
        s32 span = (axis == 0) ? ((s32)goal->unk0 - startX) : ((s32)goal->unk2 - startY);
        s32 barSpan = (s32)DISPLAY_WIDTH - 16;
        Player *localP = &gPlayers[gStageData.playerIndex];

        if (span == 0) {
            span = 1;
        }

        lua_createtable(L, MULTI_SIO_PLAYERS_MAX, 0);
        for (s16 i = 0; i < MULTI_SIO_PLAYERS_MAX; i++) {
            Player *mp = &gPlayers[i];
            s16 ch = mp->charFlags.character;
            s16 lAnim = ANIM_LIFE_ICONS;
            u16 lVar = 0;
            s16 indAnim = ANIM_INDICATOR_SONIC;
            u16 indVar = 0;
            bool32 showBar = (mp->charFlags.someIndex > 0) && (mp->charFlags.someIndex < 4);
            bool32 showArrow = (gStageData.playerIndex != i) && (mp->charFlags.someIndex == 3) && !MpPlayerIsOnScreen(i);
            bool32 isPartner = (gStageData.playerIndex == mp->charFlags.partnerIndex);
            s32 barX = 8;
            s16 arrowX = 16, arrowY = 24;
            u16 arrowRot = 0;

            ModChar_LifeIcon(ch, &lAnim, &lVar);
            if (!ModChar_MpIndicator(ch, &indAnim, &indVar)) {
                indAnim = ANIM_INDICATOR_SONIC;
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
                arrowRot = (u16)((sa2__sub_8004418(dy >> 2, dx >> 2) - Q(1)) & ONE_CYCLE);
                dx = (s16)(-dx + (I(localP->qWorldX) - gCamera.x));
                dy = (s16)(-dy + (I(localP->qWorldY) - gCamera.y));
                if (dx < 16) {
                    dx = 16;
                } else if ((s32)dx > (s32)DISPLAY_WIDTH - 16) {
                    dx = (s16)(DISPLAY_WIDTH - 16);
                }
                if ((s32)dy <= 0x17) {
                    dy = 0x18;
                } else if ((s32)dy > (s32)DISPLAY_HEIGHT - 32) {
                    dy = (s16)(DISPLAY_HEIGHT - 32);
                }
                arrowX = dx;
                arrowY = dy;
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
    *anim = ANIM_MP_TXT_CHARS_AND_ACTS;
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
    Player *p = &gPlayers[gStageData.playerIndex];
    int char1 = p->charFlags.character;
    int char2 = gPlayers[p->charFlags.partnerIndex].charFlags.character;
    int widthChar1 = char1;
    int widthChar2 = char2;
    s16 anim1, anim2;
    u16 var1, var2;
    s16 w1, w2;
    u32 levelTimer = gStageData.levelTimer;
    u8 remFrames = (u8)Mod((s32)levelTimer, 60);
    u16 totalSecs = (u16)Div((s32)levelTimer, 60);
    u8 mins = (u8)Div((s32)totalSecs, 60);
    u16 secs = (u16)(totalSecs - (mins * 60));
    u16 level = CURRENT_LEVEL;
    u8 medalNoUnk20 = 2;
    u8 medal = 2;
    u8 taRank = 5;

    if (CURRENT_GAME_MODE == GAME_MODE_MP_STORY_COOP) {
        char1 = gPlayers[PLAYER_1].charFlags.character;
        char2 = gPlayers[PLAYER_2].charFlags.character;
        widthChar1 = char1;
        widthChar2 = char2;
    }

    /* Optional explicit character overrides (used by boss-clear overlay banner sub_80545E0). */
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

    if (level < NUM_LEVEL_IDS) {
        if (levelTimer <= gMedalTimes[level][0]) {
            medalNoUnk20 = 0;
        } else if (levelTimer <= gMedalTimes[level][1]) {
            medalNoUnk20 = 1;
        } else {
            medalNoUnk20 = 2;
        }
    }
    medal = (gStageData.unk20 != 0) ? 2 : medalNoUnk20;

    if (CURRENT_GAME_MODE == GAME_MODE_TIME_ATTACK || CURRENT_GAME_MODE == GAME_MODE_BOSS_TIME_ATTACK) {
        u8 zone = gStageData.zone;
        u8 act = gStageData.act;
        u8 actIdx = (act == 7) ? 3 : (u8)(act - 3);
        if (zone < 7 && actIdx < 4) {
            for (taRank = 0; taRank < 5; taRank++) {
                if (LOADED_SAVE->timeRecords.table[zone][actIdx][taRank].time > levelTimer) {
                    break;
                }
            }
        }
    }

    lua_createtable(L, 0, 22);
    lua_pushinteger(L, CURRENT_GAME_MODE);
    lua_setfield(L, -2, "game_mode");
    lua_pushinteger(L, gStageData.zone);
    lua_setfield(L, -2, "zone");
    lua_pushinteger(L, gStageData.act);
    lua_setfield(L, -2, "act");
    lua_pushinteger(L, gStageData.currentLevel);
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

    /* 7 time digit variants in ANIM_MP_TXT_CHARS_AND_ACTS (right-to-left: ff1, ff0, :, ss1, ss0, :, m). */
    lua_createtable(L, 7, 0);
    lua_pushinteger(L, gUnknown_080CE4B2[remFrames][1] + 0xD);
    lua_rawseti(L, -2, 1);
    lua_pushinteger(L, gUnknown_080CE4B2[remFrames][0] + 0xD);
    lua_rawseti(L, -2, 2);
    lua_pushinteger(L, 0xC);
    lua_rawseti(L, -2, 3);
    lua_pushinteger(L, gUnknown_080CE438[secs][1] + 0xD);
    lua_rawseti(L, -2, 4);
    lua_pushinteger(L, gUnknown_080CE438[secs][0] + 0xD);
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
    if (strcmp(action, "set_unk85") == 0) {
        gStageData.unk85 = (u8)luaL_optinteger(L, 2, 1);
        return 0;
    }
    if (strcmp(action, "boss_clear") == 0) {
        Player *p = GET_SP_PLAYER_V0(0);
        Player *p2 = GET_SP_PLAYER_V0(1);
        s16 character1 = p->charFlags.character;
        s16 character2 = p2->charFlags.character;

        sub_8003D2C();
        TasksDestroyAll();

        PAUSE_BACKGROUNDS_QUEUE();
        gBgSpritesCount = 0;
        PAUSE_GRAPHICS_QUEUE();

        if (gStageData.playerIndex > p->charFlags.partnerIndex) {
            s16 characterTemp = character1;
            character1 = character2;
            character2 = characterTemp;
        }

        sub_8053128(character1, character2);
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
