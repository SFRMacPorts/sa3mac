#include <math.h>
#include <stdio.h>
#include <string.h>

#include "global.h"
#include "core.h"
#include "flags.h"
#include "constants/characters.h"
#include "constants/move_states.h"
#include "constants/zones.h"
#include "game/save.h"
#include "game/sa3/stage/stage.h"
#include "game/shared/stage/camera.h"
#include "game/shared/stage/player.h"
#include "game/shared/stage/screen_shake.h"
#include "game/shared/stage/terrain_collision.h"
#include "platform/shared/mod_audio.h"
#include "platform/shared/mod_characters.h"
#include "platform/shared/mod_lua.h"
#include "platform/shared/mod_events.h"
#include "platform/shared/mod_player_states.h"
#include "game/shared/stage/player_callbacks.h"
#include "platform/shared/mod_lua_api_ext.h"
#include "platform/shared/mod_sprites.h"
#include "platform/shared/video_config.h"

/*
 * Second half of the player / stage / camera / save proxies: every engine field that has a
 * known meaning, and the actions that go through the engine's own routines (damage, death,
 * items, screen shake) so they behave exactly like the game doing it.
 */

extern void Player_HitWithoutRings(Player *p);
extern void ItemBox_GiveItem(Player *p, u8 kind);
extern void Player_BoostModeEngage(Player *p);
extern void Player_BoostModeDisengage(Player *p);

#define Q8_TO_NUM(q) ((lua_Number)(q) / 256.0)

/* Player::unk13C */
#define PLAYER_ITEM_SHIELD        0x10
#define PLAYER_ITEM_MAGNET_SHIELD 0x20
#define PLAYER_ITEM_INVINCIBLE    0x40

static int ClampArg(lua_State *L, int idx, int lo, int hi)
{
    lua_Number n = luaL_checknumber(L, idx);
    if (n < lo) {
        return lo;
    }
    if (n > hi) {
        return hi;
    }
    return (int)n;
}

static void SetFlag(u32 *flags, u32 mask, bool32 on)
{
    if (on) {
        *flags |= mask;
    } else {
        *flags &= ~mask;
    }
}

/* ============================== Player ============================== */

static int Player_Hurt(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "player:hurt");
    Player *p = ModLuaApi_CheckPlayer(L, 1);
    s16 before = p->framesInvulnerable;
    void (*stateBefore)(Player *) = p->callback;
    Call__Player_8014550(p);
    /* the hit landed if the engine put the player into a hurt / death state */
    lua_pushboolean(L, p->callback != stateBefore || p->framesInvulnerable != before);
    return 1;
}

static int Player_Kill(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "player:kill");
    Player *p = ModLuaApi_CheckPlayer(L, 1);
    if (!gInGameplayStage || (p->moveState & MOVESTATE_DEAD)) {
        lua_pushboolean(L, 0);
        return 1;
    }
    Player_HitWithoutRings(p);
    lua_pushboolean(L, (p->moveState & MOVESTATE_DEAD) != 0);
    return 1;
}

static int Player_GiveItem(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "player:give_item");
    Player *p = ModLuaApi_CheckPlayer(L, 1);
    int item = (int)luaL_checkinteger(L, 2);
    luaL_argcheck(L, item >= 0 && item <= 15, 2, "item must be one of sa3.constants.ITEM_* (0..15)");
    if (!gInGameplayStage) {
        return luaL_error(L, "give_item needs a running stage");
    }
    ItemBox_GiveItem(p, (u8)item);
    return 0;
}

static int Player_Teleport(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "player:teleport");
    Player *p = ModLuaApi_CheckPlayer(L, 1);
    lua_Number x = luaL_checknumber(L, 2);
    lua_Number y = luaL_checknumber(L, 3);
    bool32 moveCamera = lua_isnoneornil(L, 4) ? TRUE : lua_toboolean(L, 4);
    p->qWorldX = (s32)lround(x * 256.0);
    p->qWorldY = (s32)lround(y * 256.0);
    if (moveCamera && &gPlayers[gStageData.playerIndex] == p) {
        gCamera.x = I(p->qWorldX) - DISPLAY_CENTER_X;
        gCamera.SA2_LABEL(unk10) = gCamera.x;
        gCamera.y = I(p->qWorldY) - DISPLAY_CENTER_Y;
        gCamera.SA2_LABEL(unk14) = gCamera.y;
    }
    return 0;
}

static int Player_SetFlag(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "player:set_flag");
    Player *p = ModLuaApi_CheckPlayer(L, 1);
    u32 mask = (u32)luaL_checkinteger(L, 2);
    luaL_checktype(L, 3, LUA_TBOOLEAN);
    SetFlag(&p->moveState, mask, lua_toboolean(L, 3));
    return 0;
}

static int Player_SetBoost(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "player:set_boost");
    Player *p = ModLuaApi_CheckPlayer(L, 1);
    luaL_checktype(L, 2, LUA_TBOOLEAN);
    if (lua_toboolean(L, 2)) {
        Player_BoostModeEngage(p);
    } else {
        Player_BoostModeDisengage(p);
    }
    return 0;
}

/* ---- animation override ---- */

typedef struct {
    bool8 active;
    u16 anim;
    u8 variant;
    s32 framesLeft; /* < 0: until cleared */
    int mod;
} AnimOverride;

static AnimOverride sAnimOverride[ARRAY_COUNT(gPlayers)];

void ModPlayer_AnimOverride(struct Player *p, u16 *anim, u8 *variant)
{
    AnimOverride *o = &sAnimOverride[p - &gPlayers[0]];
    if (!o->active) {
        return;
    }
    if (!ModLua_IsModActive(o->mod) || (p->moveState & MOVESTATE_DEAD)) {
        o->active = FALSE; /* its mod's entry script failed after setting it, or the death animation takes over */
        return;
    }
    *anim = o->anim;
    *variant = o->variant;
    if (o->framesLeft > 0 && --o->framesLeft == 0) {
        o->active = FALSE;
    }
}

static void ResetCamTarget(void);

void ModLuaApiExt_Reset(void)
{
    memset(sAnimOverride, 0, sizeof(sAnimOverride));
    ResetCamTarget();
}

/* player:set_animation(anim [, variant = 0 [, frames]]): show this animation instead of the one
 * the player's state asks for, for `frames` frames or until clear_animation(). */
static int Player_SetAnimation(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "player:set_animation");
    Player *p = ModLuaApi_CheckPlayer(L, 1);
    lua_Integer anim = luaL_checkinteger(L, 2);
    lua_Integer variant = luaL_optinteger(L, 3, 0);
    luaL_argcheck(L, ModSprite_VariantCount((int)anim) > 0, 2, "unknown animation id");
    luaL_argcheck(L, variant >= 0 && variant < ModSprite_VariantCount((int)anim), 3, "the animation has no such variant");
    AnimOverride *o = &sAnimOverride[p - &gPlayers[0]];
    o->framesLeft = -1;
    if (!lua_isnoneornil(L, 4)) {
        lua_Integer frames = luaL_checkinteger(L, 4);
        luaL_argcheck(L, frames >= 1 && frames <= 0x7FFFFFFF, 4, "frames must be at least 1");
        o->framesLeft = (s32)frames;
    }
    o->anim = (u16)anim;
    o->variant = (u8)variant;
    o->mod = ModLua_CurrentMod();
    o->active = TRUE;
    return 0;
}

static int Player_ClearAnimation(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "player:clear_animation");
    Player *p = ModLuaApi_CheckPlayer(L, 1);
    sAnimOverride[p - &gPlayers[0]].active = FALSE;
    return 0;
}

/* player:hitbox([n = 1]) -> left, top, right, bottom in world pixels, or nil if that hitbox is off.
 * 1 is the body (what enemies hit), 2 the attack box. */
static int Player_Hitbox(lua_State *L)
{
    Player *p = ModLuaApi_CheckPlayer(L, 1);
    lua_Integer n = luaL_optinteger(L, 2, 1);
    luaL_argcheck(L, n == 1 || n == 2, 2, "hitbox must be 1 or 2");
    if (p->spriteInfoBody == NULL || p->spriteInfoBody->s.hitboxes[n - 1].index == -1) {
        lua_pushnil(L);
        return 1;
    }
    const Rect8 *b = &p->spriteInfoBody->s.hitboxes[n - 1].b;
    int x = I(p->qWorldX), y = I(p->qWorldY);
    lua_pushinteger(L, x + b->left);
    lua_pushinteger(L, y + b->top);
    lua_pushinteger(L, x + b->right);
    lua_pushinteger(L, y + b->bottom);
    return 4;
}

extern void Player_801479C(Player *p);
extern void sub_8016D30(Player *p);
extern void sub_8012EB8(Player *p);
extern void Player_80149E4(Player *p);
extern void sub_8014940(Player *p);

/* player:set_state(name): puts the player into an engine state, named move, or Lua state */
static int Player_SetState(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "player:set_state");
    Player *p = ModLuaApi_CheckPlayer(L, 1);
    const char *name = luaL_checkstring(L, 2);
    if (!ModPlayerState_Enter(p, name)) {
        return luaL_error(L, "unknown player state '%s' (see sa3.player_states())", name);
    }
    return 0;
}

static int Player_MoveAndCollide(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "player:move_and_collide");
    Player *p = ModLuaApi_CheckPlayer(L, 1);
    if (p->moveState & MOVESTATE_IN_AIR) {
        sub_8016D30(p);
        Player_80149E4(p);
    } else {
        Player_801479C(p);
        sub_8016D30(p);
        sub_8012EB8(p);
    }
    return 0;
}

static int Player_ApplyGravity(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "player:apply_gravity");
    Player *p = ModLuaApi_CheckPlayer(L, 1);
    ModChar_ApplyGravity(p);
    return 0;
}

static int Player_AirControl(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "player:air_control");
    Player *p = ModLuaApi_CheckPlayer(L, 1);
    sub_8014940(p);
    return 0;
}

static int Player_FloorDist(lua_State *L)
{
    Player *p = ModLuaApi_CheckPlayer(L, 1);
    s32 dx = (s32)luaL_optinteger(L, 2, 0);
    s32 dy = (s32)luaL_optinteger(L, 3, 0);
    u8 angle = 0;
    s32 x = I(p->qWorldX) + dx;
    s32 y = I(p->qWorldY) + p->spriteOffsetY + dy;
    s32 dist = SA2_LABEL(sub_801E6D4)(y, x, p->layer, 8, &angle, SA2_LABEL(sub_801EE64));
    lua_pushinteger(L, dist);
    lua_pushinteger(L, angle);
    return 2;
}

/* sa3.player_states() -> { { name =, symbol =, sources = }, ... }: every state the engine has */
int ModLuaApiExt_PlayerStates(lua_State *L)
{
    lua_createtable(L, gModPlayerStateCount, 0);
    for (int i = 0; i < gModPlayerStateCount; i++) {
        const ModPlayerState *st = &gModPlayerStates[i];
        lua_createtable(L, 0, 4);
        lua_pushstring(L, ModPlayerState_Name(st));
        lua_setfield(L, -2, "name");
        lua_pushstring(L, st->symbol);
        lua_setfield(L, -2, "symbol");
        lua_pushstring(L, st->sources);
        lua_setfield(L, -2, "sources");
        lua_pushstring(L, st->about);
        lua_setfield(L, -2, "about");
        lua_rawseti(L, -2, i + 1);
    }
    return 1;
}

/* player:play_sound(event) / player:stop_sound(event) (R8): an engine event name
   (MOD_PLAYER_SOUND_EVENTS: resolved through the state, the pair and the character, with no game
   default) or one of the active Lua state's own events. TRUE when a cue was started / stopped. */
static int PlayerSoundCue(lua_State *L, Player *p, const char *name)
{
    int ev = ModAudio_FindPlayerEvent(name);
    if (ev == MOD_SND_ANIM_STEP) {
        return luaL_error(L, "player sound: anim_step is played by the animation, not by name");
    }
    if (ev >= 0) {
        return ModChar_SoundCue(p, ev, 0);
    }
    s32 v = ModPlayerState_NamedSound(p, name);
    return (v > 0) ? v : 0;
}

/* Starting or stopping a sound is not an answer: the `when` function of sa3.audio.replace may do
   neither (as for every sa3.audio call; mod_lua_audio.c). Audio event handlers may. */
static void DenyInReplaceCondition(lua_State *L, const char *what)
{
    if (ModLua_AudioScope() == MOD_LUA_SCOPE_AUDIO_CONDITION) {
        luaL_error(L, "%s cannot be used from the `when` function of sa3.audio.replace", what);
    }
}

static int Player_PlaySound(lua_State *L)
{
    DenyInReplaceCondition(L, "player:play_sound");
    Player *p = ModLuaApi_CheckPlayer(L, 1);
    int cue = PlayerSoundCue(L, p, luaL_checkstring(L, 2));
    lua_pushboolean(L, cue != 0 && Player_PlaySong(p, (u16)cue));
    return 1;
}

static int Player_StopSound(lua_State *L)
{
    DenyInReplaceCondition(L, "player:stop_sound");
    Player *p = ModLuaApi_CheckPlayer(L, 1);
    int cue = PlayerSoundCue(L, p, luaL_checkstring(L, 2));
    if (cue != 0) {
        Player_StopSong(p, (u16)cue);
    }
    lua_pushboolean(L, cue != 0);
    return 1;
}

static const luaL_Reg kPlayerMethods[] = {
    { "set_state", Player_SetState },         { "move_and_collide", Player_MoveAndCollide },
    { "apply_gravity", Player_ApplyGravity }, { "air_control", Player_AirControl },
    { "floor_dist", Player_FloorDist },
    { "set_animation", Player_SetAnimation }, { "clear_animation", Player_ClearAnimation }, { "hitbox", Player_Hitbox },
    { "hurt", Player_Hurt },                  { "kill", Player_Kill },                   { "give_item", Player_GiveItem },
    { "teleport", Player_Teleport },          { "set_flag", Player_SetFlag },            { "set_boost", Player_SetBoost },
    { "play_sound", Player_PlaySound },       { "stop_sound", Player_StopSound },
    { NULL, NULL },
};

static const char *ShieldName(const Player *p)
{
    if (p->unk13C & PLAYER_ITEM_MAGNET_SHIELD) {
        return "magnet";
    }
    if (p->unk13C & PLAYER_ITEM_SHIELD) {
        return "normal";
    }
    return "none";
}

bool32 ModLuaApiExt_PlayerGet(lua_State *L, struct Player *p, const char *k)
{
    if (strcmp(k, "state") == 0) {
        const char *name = ModPlayerState_ActiveName(p);
        if (name == NULL) {
            lua_pushnil(L);
        } else {
            lua_pushstring(L, name);
        }
    } else if (strcmp(k, "rotation") == 0 || strcmp(k, "ground_angle") == 0) {
        lua_pushinteger(L, p->unk26); /* 0..255 = one full turn */
    } else if (strcmp(k, "on_ground") == 0) {
        lua_pushboolean(L, (p->moveState & MOVESTATE_IN_AIR) == 0);
    } else if (strcmp(k, "jumping") == 0) {
        lua_pushboolean(L, (p->moveState & MOVESTATE_JUMPING) == MOVESTATE_JUMPING);
    } else if (strcmp(k, "grinding") == 0) {
        lua_pushboolean(L, (p->moveState & MOVESTATE_GRINDING) != 0);
    } else if (strcmp(k, "gravity_flipped") == 0) {
        lua_pushboolean(L, (p->moveState & MOVESTATE_GRAVITY_SWITCHED) != 0);
    } else if (strcmp(k, "input_locked") == 0) {
        lua_pushboolean(L, (p->moveState & MOVESTATE_IGNORE_INPUT) != 0);
    } else if (strcmp(k, "tag_charging") == 0) {
        lua_pushboolean(L, (p->moveState & MOVESTATE_TAG_ACTION_CHARGING) != 0);
    } else if (strcmp(k, "tag_charged") == 0) {
        lua_pushboolean(L, (p->moveState & MOVESTATE_TAG_ACTION_CHARGED) != 0);
    } else if (strcmp(k, "underwater") == 0) {
        lua_pushboolean(L, gInGameplayStage && IsInWater(I(p->qWorldX), I(p->qWorldY), NULL));
    } else if (strcmp(k, "keys_pressed") == 0) {
        lua_pushinteger(L, p->keyInput2);
    } else if (strcmp(k, "partner") == 0) {
        ModLuaApi_PushPlayer(L, &gPlayers[p->charFlags.partnerIndex]);
    } else if (strcmp(k, "is_partner") == 0) {
        lua_pushboolean(L, p->charFlags.someIndex == 2); /* the computer-controlled team mate */
    } else if (strcmp(k, "role") == 0) {
        lua_pushinteger(L, p->charFlags.someIndex);
    } else if (strcmp(k, "shield") == 0) {
        lua_pushstring(L, ShieldName(p));
    } else if (strcmp(k, "invincible") == 0) {
        lua_pushboolean(L, p->framesInvincible > 0);
    } else if (strcmp(k, "slow_frames") == 0) {
        lua_pushinteger(L, p->timerSlowItem);
    } else if (strcmp(k, "spindash_charge") == 0) {
        lua_pushnumber(L, Q8_TO_NUM(p->Spindash_Velocity));
    } else if (strcmp(k, "idle_frames") == 0) {
        lua_pushinteger(L, p->idleAndCamCounter);
    } else if (strcmp(k, "ring_speed_factor") == 0) {
        lua_pushinteger(L, p->charFlags.ringSpeedFactor);
    } else if (strcmp(k, "sprite_offset_x") == 0) {
        lua_pushinteger(L, p->spriteOffsetX);
    } else if (strcmp(k, "sprite_offset_y") == 0) {
        lua_pushinteger(L, p->spriteOffsetY);
    } else if (strcmp(k, "cam_offset_x") == 0) {
        lua_pushnumber(L, Q8_TO_NUM(p->qCamOffsetX));
    } else if (strcmp(k, "cam_offset_y") == 0) {
        lua_pushnumber(L, Q8_TO_NUM(p->qCamOffsetY));
    } else if (strcmp(k, "anim_variant") == 0) {
        lua_pushinteger(L, p->charFlags.state1);
    } else if (strcmp(k, "sprite_anim") == 0) {
        lua_pushinteger(L, (p->spriteInfoBody != NULL) ? p->spriteInfoBody->s.anim : -1);
    } else if (strcmp(k, "sprite_variant") == 0) {
        lua_pushinteger(L, (p->spriteInfoBody != NULL) ? p->spriteInfoBody->s.variant : -1);
    } else if (strcmp(k, "animation_override") == 0) {
        const AnimOverride *o = &sAnimOverride[p - &gPlayers[0]];
        if (o->active) {
            lua_pushinteger(L, o->anim);
        } else {
            lua_pushnil(L);
        }
    } else if (strcmp(k, "screen_x") == 0) {
        lua_pushinteger(L, I(p->qWorldX) - gCamera.x);
    } else if (strcmp(k, "screen_y") == 0) {
        lua_pushinteger(L, I(p->qWorldY) - gCamera.y);
    } else {
        for (const luaL_Reg *r = kPlayerMethods; r->name != NULL; r++) {
            if (strcmp(k, r->name) == 0) {
                lua_pushcfunction(L, r->func);
                return TRUE;
            }
        }
        return FALSE;
    }
    return TRUE;
}

bool32 ModLuaApiExt_PlayerSet(lua_State *L, struct Player *p, const char *k)
{
    if (strcmp(k, "rotation") == 0 || strcmp(k, "ground_angle") == 0) {
        p->unk26 = (u8)(luaL_checkinteger(L, 3) & 0xFF);
    } else if (strcmp(k, "anim") == 0) {
        /* the engine's player animation state (what the character is doing); -1 = none */
        p->charFlags.anim0 = (s16)ClampArg(L, 3, -1, 0x7FFF);
    } else if (strcmp(k, "in_air") == 0) {
        SetFlag(&p->moveState, MOVESTATE_IN_AIR, lua_toboolean(L, 3));
    } else if (strcmp(k, "on_ground") == 0) {
        SetFlag(&p->moveState, MOVESTATE_IN_AIR, !lua_toboolean(L, 3));
    } else if (strcmp(k, "gravity_flipped") == 0) {
        SetFlag(&p->moveState, MOVESTATE_GRAVITY_SWITCHED, lua_toboolean(L, 3));
    } else if (strcmp(k, "input_locked") == 0) {
        SetFlag(&p->moveState, MOVESTATE_IGNORE_INPUT, lua_toboolean(L, 3));
    } else if (strcmp(k, "move_state2") == 0) {
        p->moveState2 = (u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "keys") == 0) {
        p->keyInput = (u16)(luaL_checkinteger(L, 3) & KEYS_MASK);
    } else if (strcmp(k, "keys_pressed") == 0) {
        p->keyInput2 = (u16)(luaL_checkinteger(L, 3) & KEYS_MASK);
    } else if (strcmp(k, "shield") == 0) {
        const char *name = luaL_checkstring(L, 3);
        p->unk13C &= ~(PLAYER_ITEM_SHIELD | PLAYER_ITEM_MAGNET_SHIELD);
        if (strcmp(name, "normal") == 0) {
            p->unk13C |= PLAYER_ITEM_SHIELD;
        } else if (strcmp(name, "magnet") == 0) {
            p->unk13C |= PLAYER_ITEM_MAGNET_SHIELD;
        } else if (strcmp(name, "none") != 0) {
            luaL_error(L, "shield must be \"none\", \"normal\" or \"magnet\"");
        }
    } else if (strcmp(k, "slow_frames") == 0) {
        p->timerSlowItem = (s16)ClampArg(L, 3, 0, 32767);
    } else if (strcmp(k, "sprite_offset_x") == 0) {
        p->spriteOffsetX = (s8)ClampArg(L, 3, -128, 127);
    } else if (strcmp(k, "sprite_offset_y") == 0) {
        p->spriteOffsetY = (s8)ClampArg(L, 3, -128, 127);
    } else if (strcmp(k, "cam_offset_x") == 0) {
        p->qCamOffsetX = (s16)ClampArg(L, 3, -127, 127) * 256;
    } else if (strcmp(k, "cam_offset_y") == 0) {
        p->qCamOffsetY = (s16)ClampArg(L, 3, -127, 127) * 256;
    } else {
        return FALSE;
    }
    return TRUE;
}

/* ============================== Stage ============================== */

static int Stage_WaterRanges(lua_State *L)
{
    lua_newtable(L);
    for (int i = 0; gInGameplayStage && gStageData.waterRanges != NULL && i < gStageData.waterRangesCount; i++) {
        const WaterRange *range = &gStageData.waterRanges[i];
        lua_newtable(L);
        lua_pushinteger(L, range->minX);
        lua_setfield(L, -2, "min_x");
        lua_pushinteger(L, range->minY);
        lua_setfield(L, -2, "min_y");
        lua_pushinteger(L, range->maxX);
        lua_setfield(L, -2, "max_x");
        lua_pushinteger(L, range->maxY);
        lua_setfield(L, -2, "max_y");
        lua_rawseti(L, -2, i + 1);
    }
    return 1;
}

static int Stage_IsWater(lua_State *L)
{
    int x = (int)luaL_checknumber(L, 1);
    int y = (int)luaL_checknumber(L, 2);
    lua_pushboolean(L, gInGameplayStage && IsInWater(x, y, NULL));
    return 1;
}

static const luaL_Reg kStageMethods[] = {
    { "water_ranges", Stage_WaterRanges },
    { "is_water", Stage_IsWater },
    { NULL, NULL },
};

bool32 ModLuaApiExt_StageGet(lua_State *L, const char *k)
{
    if (strcmp(k, "warp_id") == 0) {
        lua_pushinteger(L, gStageData.warpId);
    } else if (strcmp(k, "paused") == 0) {
        lua_pushboolean(L, (gFlags & FLAGS_PAUSE_GAME) != 0);
    } else if (strcmp(k, "has_boss") == 0) {
        lua_pushboolean(L, gInGameplayStage && gStageData.taskBoss != NULL);
    } else if (strcmp(k, "is_boss_act") == 0) {
        lua_pushboolean(L, gStageData.act == ACT_BOSS);
    } else if (strcmp(k, "special_key") == 0) {
        lua_pushboolean(L, gStageData.flagSpKey != 0);
    } else if (strcmp(k, "checkpoint") == 0) {
        lua_pushinteger(L, gStageData.unk21); /* id of the last checkpoint touched, 0 = none */
    } else if (strcmp(k, "checkpoint_time") == 0) {
        lua_pushinteger(L, (lua_Integer)gStageData.unk24);
    } else if (strcmp(k, "jump_button") == 0) {
        lua_pushinteger(L, gStageData.buttonConfig.jump);
    } else if (strcmp(k, "attack_button") == 0) {
        lua_pushinteger(L, gStageData.buttonConfig.attack);
    } else if (strcmp(k, "trick_button") == 0) {
        lua_pushinteger(L, gStageData.buttonConfig.trick);
    } else if (strcmp(k, "state") == 0) {
        lua_pushinteger(L, gStageData.unk4); /* engine stage state: 3 = playing, 6 = cleared, 7 = game over */
    } else {
        for (const luaL_Reg *r = kStageMethods; r->name != NULL; r++) {
            if (strcmp(k, r->name) == 0) {
                lua_pushcfunction(L, r->func);
                return TRUE;
            }
        }
        return FALSE;
    }
    return TRUE;
}

bool32 ModLuaApiExt_StageSet(lua_State *L, const char *k)
{
    if (strcmp(k, "level_timer") == 0) {
        gStageData.levelTimer = (u16)ClampArg(L, 3, 0, 0xFFFF);
    } else if (strcmp(k, "special_key") == 0) {
        gStageData.flagSpKey = lua_toboolean(L, 3) ? 1 : 0;
    } else if (strcmp(k, "checkpoint_time") == 0) {
        gStageData.unk24 = (u32)ClampArg(L, 3, 0, 0xFFFF);
    } else {
        return FALSE;
    }
    return TRUE;
}

/* ============================== Camera ============================== */

static int Camera_Shake(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.camera.shake");
    lua_Number pixels = luaL_checknumber(L, 1);
    int frames = (int)luaL_checkinteger(L, 2);
    const char *axis = luaL_optstring(L, 3, "both");
    luaL_argcheck(L, pixels > 0 && pixels <= 64, 1, "strength must be between 0 and 64 pixels");
    luaL_argcheck(L, frames >= 1 && frames <= 3600, 2, "frames must be between 1 and 3600");
    u32 flags = SCREENSHAKE_RANDOM_VALUE;
    if (strcmp(axis, "x") == 0) {
        flags |= SCREENSHAKE_HORIZONTAL;
    } else if (strcmp(axis, "y") == 0) {
        flags |= SCREENSHAKE_VERTICAL;
    } else if (strcmp(axis, "both") == 0) {
        flags |= SCREENSHAKE_HORIZONTAL | SCREENSHAKE_VERTICAL;
    } else {
        return luaL_argerror(L, 3, "axis must be \"x\", \"y\" or \"both\"");
    }
    if (!gInGameplayStage) {
        return luaL_error(L, "camera.shake needs a running stage");
    }
    /* strength fades out linearly over the duration */
    u32 strength = (u32)lround(pixels * 256.0);
    u32 decay = strength / (u32)frames;
    CreateScreenShake(strength, decay, 0, (u32)frames, flags);
    return 0;
}

/* ---- camera target ---- */

enum { CAM_TARGET_NONE, CAM_TARGET_POINT, CAM_TARGET_PLAYER };

static struct {
    int kind;
    s32 x, y;
    int player;
    int mod;
} sCamTarget;

bool32 ModCamera_GetTarget(s32 *x, s32 *y, s16 *qSpeedX)
{
    if (sCamTarget.kind == CAM_TARGET_NONE) {
        return FALSE;
    }
    if (!ModLua_IsModActive(sCamTarget.mod)) {
        sCamTarget.kind = CAM_TARGET_NONE;
        return FALSE;
    }
    if (sCamTarget.kind == CAM_TARGET_PLAYER) {
        const Player *p = &gPlayers[sCamTarget.player];
        *x = I(p->qWorldX);
        *y = I(p->qWorldY);
        *qSpeedX = p->qSpeedAirX;
        return FALSE;
    }
    *x = sCamTarget.x;
    *y = sCamTarget.y;
    *qSpeedX = 0;
    return TRUE;
}

/* sa3.camera.set_target(x, y): the camera eases to this world point and stays on it */
static int Camera_SetTarget(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.camera.set_target");
    sCamTarget.x = (s32)luaL_checknumber(L, 1);
    sCamTarget.y = (s32)luaL_checknumber(L, 2);
    sCamTarget.kind = CAM_TARGET_POINT;
    sCamTarget.mod = ModLua_CurrentMod();
    return 0;
}

/* sa3.camera.follow(player): follow this player instead of the controlled one */
static int Camera_Follow(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.camera.follow");
    Player *p = ModLuaApi_CheckPlayer(L, 1);
    sCamTarget.player = (int)(p - &gPlayers[0]);
    sCamTarget.kind = CAM_TARGET_PLAYER;
    sCamTarget.mod = ModLua_CurrentMod();
    return 0;
}

static int Camera_ClearTarget(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.camera.clear_target");
    (void)L;
    sCamTarget.kind = CAM_TARGET_NONE;
    return 0;
}

/* sa3.camera.snap(): jump to where the camera is heading instead of easing there */
static int Camera_Snap(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.camera.snap");
    (void)L;
    s32 x = I(gPlayers[gStageData.playerIndex].qWorldX);
    s32 y = I(gPlayers[gStageData.playerIndex].qWorldY);
    s16 speed = 0;
    ModCamera_GetTarget(&x, &y, &speed);
    s32 maxX = MAX(gCamera.minX, gCamera.maxX - (s32)DISPLAY_WIDTH);
    s32 maxY = MAX(gCamera.minY, gCamera.maxY - (s32)DISPLAY_HEIGHT);
    x += gCamera.shiftX - DISPLAY_CENTER_X;
    y += gCamera.shiftY - DISPLAY_CENTER_Y;
    gCamera.x = CLAMP(x, gCamera.minX, maxX);
    gCamera.y = CLAMP(y, gCamera.minY, maxY);
    gCamera.SA2_LABEL(unk10) = gCamera.x;
    gCamera.SA2_LABEL(unk14) = gCamera.y;
    return 0;
}

static const luaL_Reg kCameraMethods[] = {
    { "shake", Camera_Shake },
    { "set_target", Camera_SetTarget },
    { "follow", Camera_Follow },
    { "clear_target", Camera_ClearTarget },
    { "snap", Camera_Snap },
    { NULL, NULL },
};

bool32 ModLuaApiExt_CameraGet(lua_State *L, const char *k)
{
    if (strcmp(k, "target") == 0) {
        /* "player" (the controlled one), "point", or the followed player object */
        if (sCamTarget.kind == CAM_TARGET_POINT) {
            lua_pushliteral(L, "point");
        } else if (sCamTarget.kind == CAM_TARGET_PLAYER) {
            ModLuaApi_PushPlayer(L, &gPlayers[sCamTarget.player]);
        } else {
            lua_pushliteral(L, "player");
        }
    } else if (strcmp(k, "lock_x") == 0) {
        lua_pushboolean(L, (gCamera.SA2_LABEL(unk50) & 1) != 0);
    } else if (strcmp(k, "lock_y") == 0) {
        lua_pushboolean(L, (gCamera.SA2_LABEL(unk50) & 2) != 0);
    } else if (strcmp(k, "shake_x") == 0) {
        lua_pushinteger(L, gCamera.shakeOffsetX);
    } else if (strcmp(k, "shake_y") == 0) {
        lua_pushinteger(L, gCamera.shakeOffsetY);
    } else if (strcmp(k, "shift_x") == 0) {
        lua_pushinteger(L, gCamera.shiftX);
    } else if (strcmp(k, "shift_y") == 0) {
        lua_pushinteger(L, gCamera.shiftY);
    } else if (strcmp(k, "dx") == 0) {
        lua_pushinteger(L, gCamera.dx);
    } else if (strcmp(k, "dy") == 0) {
        lua_pushinteger(L, gCamera.dy);
    } else if (strcmp(k, "center_x") == 0) {
        lua_pushinteger(L, gCamera.x + DISPLAY_CENTER_X);
    } else if (strcmp(k, "center_y") == 0) {
        lua_pushinteger(L, gCamera.y + DISPLAY_CENTER_Y);
    } else {
        for (const luaL_Reg *r = kCameraMethods; r->name != NULL; r++) {
            if (strcmp(k, r->name) == 0) {
                lua_pushcfunction(L, r->func);
                return TRUE;
            }
        }
        return FALSE;
    }
    return TRUE;
}

bool32 ModLuaApiExt_CameraSet(lua_State *L, const char *k)
{
    if (strcmp(k, "lock_x") == 0) {
        /* the camera stops following horizontally (the engine uses this for boss arenas) */
        gCamera.SA2_LABEL(unk50) = (u16)((gCamera.SA2_LABEL(unk50) & ~1) | (lua_toboolean(L, 3) ? 1 : 0));
    } else if (strcmp(k, "lock_y") == 0) {
        gCamera.SA2_LABEL(unk50) = (u16)((gCamera.SA2_LABEL(unk50) & ~2) | (lua_toboolean(L, 3) ? 2 : 0));
    } else if (strcmp(k, "shift_x") == 0) {
        gCamera.shiftX = (s16)ClampArg(L, 3, -512, 512);
    } else if (strcmp(k, "shift_y") == 0) {
        gCamera.shiftY = (s16)ClampArg(L, 3, -512, 512);
    } else {
        return FALSE;
    }
    return TRUE;
}

/* ============================== Save ============================== */

static void CheckRecordIndex(lua_State *L, int *zone, int *act, int *rank)
{
    *zone = (int)luaL_checkinteger(L, 2);
    *act = (int)luaL_checkinteger(L, 3);
    *rank = (int)luaL_checkinteger(L, 4);
    luaL_argcheck(L, *zone >= 0 && *zone < NUM_COURSE_ZONES, 2, "zone out of range");
    luaL_argcheck(L, *act >= 0 && *act < 4, 3, "act must be 0..3 (Act 1, 2, 3, Boss)");
    luaL_argcheck(L, *rank >= 1 && *rank <= 5, 4, "rank must be 1..5");
}

/* save:get_time_record(zone, act, rank) -> { time = frames, character = n, partner = n } */
static int Save_GetTimeRecord(lua_State *L)
{
    SaveGame *save = ModLuaApi_CheckSave(L, 1);
    int zone, act, rank;
    CheckRecordIndex(L, &zone, &act, &rank);
    const TimeRecord *record = &save->timeRecords.table[zone][act][rank - 1];
    lua_newtable(L);
    lua_pushinteger(L, record->time);
    lua_setfield(L, -2, "time");
    lua_pushinteger(L, record->character1);
    lua_setfield(L, -2, "character");
    lua_pushinteger(L, record->character2);
    lua_setfield(L, -2, "partner");
    return 1;
}

/* save:set_time_record(zone, act, rank, { time =, character =, partner = }) */
static int Save_SetTimeRecord(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "save:set_time_record");
    SaveGame *save = ModLuaApi_CheckSave(L, 1);
    int zone, act, rank;
    CheckRecordIndex(L, &zone, &act, &rank);
    luaL_checktype(L, 5, LUA_TTABLE);
    TimeRecord *record = &save->timeRecords.table[zone][act][rank - 1];
    static const char *const kFields[] = { "time", "character", "partner" };
    for (int i = 0; i < 3; i++) {
        lua_getfield(L, 5, kFields[i]);
        if (!lua_isnil(L, -1)) {
            lua_Integer v = luaL_checkinteger(L, -1);
            if (i == 0) {
                luaL_argcheck(L, v >= 0 && v <= 0xFFFF, 5, "time must be 0..65535 frames");
                record->time = (u16)v;
            } else {
                /* an unused record slot holds a value outside the roster; it must be restorable */
                luaL_argcheck(L, v >= 0 && v <= 0xFF, 5, "character must be 0..255");
                if (i == 1) {
                    record->character1 = (u8)v;
                } else {
                    record->character2 = (u8)v;
                }
            }
        }
        lua_pop(L, 1);
    }
    return 0;
}

/* save:get_name() -> list of glyph codes (the game's own character set), empty when unset */
static int Save_GetName(lua_State *L)
{
    SaveGame *save = ModLuaApi_CheckSave(L, 1);
    lua_newtable(L);
    for (int i = 0; i < MAX_PLAYER_NAME_LENGTH && save->playerName[i] != 0xFFFF; i++) {
        lua_pushinteger(L, save->playerName[i]);
        lua_rawseti(L, -2, i + 1);
    }
    return 1;
}

static int Save_SetName(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "save:set_name");
    SaveGame *save = ModLuaApi_CheckSave(L, 1);
    luaL_checktype(L, 2, LUA_TTABLE);
    lua_Integer n = luaL_len(L, 2);
    luaL_argcheck(L, n <= MAX_PLAYER_NAME_LENGTH, 2, "name is too long");
    for (int i = 0; i < MAX_PLAYER_NAME_LENGTH; i++) {
        u16 code = 0xFFFF;
        if (i < n) {
            lua_rawgeti(L, 2, i + 1);
            lua_Integer v = luaL_checkinteger(L, -1);
            lua_pop(L, 1);
            luaL_argcheck(L, v >= 0 && v < 0xFFFF, 2, "glyph code out of range");
            code = (u16)v;
        }
        save->playerName[i] = code;
    }
    return 0;
}

static VsRecords *CheckVsRecord(lua_State *L, SaveGame *save)
{
    lua_Integer n = luaL_checkinteger(L, 2);
    luaL_argcheck(L, n >= 1 && n <= (lua_Integer)ARRAY_COUNT(save->vsRecords), 2, "record must be 1..10");
    return &save->vsRecords[n - 1];
}

/* save:get_vs_record(n) -> { player_id, name = {glyph codes}, wins, losses, draws }, or nil for an empty slot */
static int Save_GetVsRecord(lua_State *L)
{
    SaveGame *save = ModLuaApi_CheckSave(L, 1);
    const VsRecords *rec = CheckVsRecord(L, save);
    if (!rec->slotFilled) {
        lua_pushnil(L);
        return 1;
    }
    lua_newtable(L);
    lua_pushinteger(L, (lua_Integer)rec->playerId);
    lua_setfield(L, -2, "player_id");
    lua_pushinteger(L, rec->wins);
    lua_setfield(L, -2, "wins");
    lua_pushinteger(L, rec->losses);
    lua_setfield(L, -2, "losses");
    lua_pushinteger(L, rec->draws);
    lua_setfield(L, -2, "draws");
    lua_newtable(L);
    for (int i = 0; i < MAX_PLAYER_NAME_LENGTH && rec->playerName[i] != 0xFFFF; i++) {
        lua_pushinteger(L, rec->playerName[i]);
        lua_rawseti(L, -2, i + 1);
    }
    lua_setfield(L, -2, "name");
    return 1;
}

/* save:set_vs_record(n, record | nil): nil empties the slot; missing keys keep their value */
static int Save_SetVsRecord(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "save:set_vs_record");
    SaveGame *save = ModLuaApi_CheckSave(L, 1);
    VsRecords *rec = CheckVsRecord(L, save);
    if (lua_isnoneornil(L, 3)) {
        memset(rec, 0, sizeof(*rec));
        for (int i = 0; i < MAX_PLAYER_NAME_LENGTH; i++) {
            rec->playerName[i] = 0xFFFF;
        }
        return 0;
    }
    luaL_checktype(L, 3, LUA_TTABLE);
    static const char *const kCounts[] = { "wins", "losses", "draws" };
    u8 *counts[] = { &rec->wins, &rec->losses, &rec->draws };
    for (int i = 0; i < 3; i++) {
        lua_getfield(L, 3, kCounts[i]);
        if (!lua_isnil(L, -1)) {
            lua_Integer v = luaL_checkinteger(L, -1);
            luaL_argcheck(L, v >= 0 && v <= 255, 3, "wins / losses / draws must be 0..255");
            *counts[i] = (u8)v;
        }
        lua_pop(L, 1);
    }
    lua_getfield(L, 3, "player_id");
    if (!lua_isnil(L, -1)) {
        rec->playerId = (u32)luaL_checkinteger(L, -1);
    }
    lua_pop(L, 1);
    lua_getfield(L, 3, "name");
    if (!lua_isnil(L, -1)) {
        luaL_checktype(L, -1, LUA_TTABLE);
        lua_Integer n = luaL_len(L, -1);
        luaL_argcheck(L, n <= MAX_PLAYER_NAME_LENGTH, 3, "name is too long");
        for (int i = 0; i < MAX_PLAYER_NAME_LENGTH; i++) {
            u16 code = 0xFFFF;
            if (i < n) {
                lua_rawgeti(L, -1, i + 1);
                lua_Integer v = luaL_checkinteger(L, -1);
                lua_pop(L, 1);
                luaL_argcheck(L, v >= 0 && v < 0xFFFF, 3, "glyph code out of range");
                code = (u16)v;
            }
            rec->playerName[i] = code;
        }
    }
    lua_pop(L, 1);
    rec->slotFilled = TRUE;
    return 0;
}

static const luaL_Reg kSaveMethods[] = {
    { "get_vs_record", Save_GetVsRecord },     { "set_vs_record", Save_SetVsRecord },
    { "get_time_record", Save_GetTimeRecord }, { "set_time_record", Save_SetTimeRecord },
    { "get_name", Save_GetName },              { "set_name", Save_SetName },
    { NULL, NULL },
};

bool32 ModLuaApiExt_SaveGet(lua_State *L, struct SaveGame_ *saveOpaque, const char *k)
{
    SaveGame *save = (SaveGame *)saveOpaque;
    if (strcmp(k, "player_id") == 0) {
        lua_pushinteger(L, (lua_Integer)save->playerId);
    } else if (strcmp(k, "vs_wins") == 0) {
        lua_pushinteger(L, save->vsWins);
    } else if (strcmp(k, "vs_losses") == 0) {
        lua_pushinteger(L, save->vsLosses);
    } else if (strcmp(k, "vs_draws") == 0) {
        lua_pushinteger(L, save->vsDraws);
    } else if (strcmp(k, "jump_button") == 0) {
        lua_pushinteger(L, save->buttonConfig.jump);
    } else if (strcmp(k, "attack_button") == 0) {
        lua_pushinteger(L, save->buttonConfig.attack);
    } else if (strcmp(k, "trick_button") == 0) {
        lua_pushinteger(L, save->buttonConfig.trick);
    } else {
        for (const luaL_Reg *r = kSaveMethods; r->name != NULL; r++) {
            if (strcmp(k, r->name) == 0) {
                lua_pushcfunction(L, r->func);
                return TRUE;
            }
        }
        return FALSE;
    }
    return TRUE;
}

bool32 ModLuaApiExt_SaveSet(lua_State *L, struct SaveGame_ *saveOpaque, const char *k)
{
    SaveGame *save = (SaveGame *)saveOpaque;
    if (strcmp(k, "vs_wins") == 0) {
        save->vsWins = (u8)ClampArg(L, 3, 0, 255);
    } else if (strcmp(k, "vs_losses") == 0) {
        save->vsLosses = (u8)ClampArg(L, 3, 0, 255);
    } else if (strcmp(k, "vs_draws") == 0) {
        save->vsDraws = (u8)ClampArg(L, 3, 0, 255);
    } else {
        return FALSE;
    }
    return TRUE;
}

static void ResetCamTarget(void) { sCamTarget.kind = CAM_TARGET_NONE; }
