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
#include "platform/shared/sprite_store.h"
#include "platform/shared/mod_events.h"
#include "platform/shared/mod_player_states.h"
#include "game/shared/stage/player_callbacks.h"
#include "platform/shared/mod_lua_api_ext.h"
#include "platform/shared/mod_lua_moves_api.h"
#include "platform/shared/mod_lua_audio.h"
#include "platform/shared/mod_objects.h"
#include "platform/shared/mod_bosses.h"
#include "platform/shared/mod_stage_fx.h"
#include "platform/shared/mod_sprites.h"
#include "platform/shared/video_config.h"

/*
 * Second half of the player / stage / camera / save proxies: every engine field that has a
 * known meaning, and the actions that go through the engine's own routines (damage, death,
 * items, screen shake) so they behave exactly like the game doing it.
 */

extern void PlayerDeath_EnterDying(PlayerActor *p);
extern void ItemBox_GiveItem(PlayerActor *p, u8 kind);
extern void PlayerBoost_Activate(PlayerActor *p);
extern void PlayerBoost_Cancel(PlayerActor *p);

#define Q8_TO_NUM(q) ((lua_Number)(q) / 256.0)

/* PlayerActor::shieldFlags */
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
    PlayerActor *p = ModLuaApi_CheckPlayer(L, 1);
    s16 before = p->hurtGraceFrames;
    void (*stateBefore)(PlayerActor *) = p->stateFn;
    Player_InflictDamage(p);
    /* the hit landed if the engine put the player into a hurt / death state */
    lua_pushboolean(L, p->stateFn != stateBefore || p->hurtGraceFrames != before);
    return 1;
}

static int Player_Kill(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "player:kill");
    PlayerActor *p = ModLuaApi_CheckPlayer(L, 1);
    if (!gInGameplayStage || (p->moveState & MOVE_FLAG_DEAD)) {
        lua_pushboolean(L, 0);
        return 1;
    }
    PlayerDeath_EnterDying(p);
    lua_pushboolean(L, (p->moveState & MOVE_FLAG_DEAD) != 0);
    return 1;
}

static int Player_GiveItem(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "player:give_item");
    PlayerActor *p = ModLuaApi_CheckPlayer(L, 1);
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
    PlayerActor *p = ModLuaApi_CheckPlayer(L, 1);
    lua_Number x = luaL_checknumber(L, 2);
    lua_Number y = luaL_checknumber(L, 3);
    bool32 moveCamera = lua_isnoneornil(L, 4) ? TRUE : lua_toboolean(L, 4);
    p->qWorldX = (s32)lround(x * 256.0);
    p->qWorldY = (s32)lround(y * 256.0);
    if (moveCamera && &gPlayers[gStageData.playerIndex] == p) {
        gCameraState.x = I(p->qWorldX) - DISPLAY_CENTER_X;
        gCameraState.targetX = gCameraState.x;
        gCameraState.y = I(p->qWorldY) - DISPLAY_CENTER_Y;
        gCameraState.targetY = gCameraState.y;
    }
    return 0;
}

static int Player_SetFlag(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "player:set_flag");
    PlayerActor *p = ModLuaApi_CheckPlayer(L, 1);
    u32 mask = (u32)luaL_checkinteger(L, 2);
    luaL_checktype(L, 3, LUA_TBOOLEAN);
    SetFlag(&p->moveState, mask, lua_toboolean(L, 3));
    return 0;
}

static int Player_SetBoost(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "player:set_boost");
    PlayerActor *p = ModLuaApi_CheckPlayer(L, 1);
    luaL_checktype(L, 2, LUA_TBOOLEAN);
    if (lua_toboolean(L, 2)) {
        PlayerBoost_Activate(p);
    } else {
        PlayerBoost_Cancel(p);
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

void ModPlayer_AnimOverride(struct PlayerActor *p, u16 *anim, u8 *variant)
{
    AnimOverride *o = &sAnimOverride[p - &gPlayers[0]];
    if (!o->active) {
        return;
    }
    if (!ModLua_IsModActive(o->mod) || (p->moveState & MOVE_FLAG_DEAD)) {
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

/* player:set_animation(id [, variant = 0 [, frames]]): show this animation instead of the one
 * the player's state asks for, for `frames` frames or until clear_animation(). */
static int Player_SetAnimation(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "player:set_animation");
    PlayerActor *p = ModLuaApi_CheckPlayer(L, 1);
    const char *id = luaL_checkstring(L, 2);
    lua_Integer anim = SpriteStore_FindAnim(id);
    lua_Integer variant = luaL_optinteger(L, 3, 0);
    if (anim < 0 || ModSprite_VariantCount((int)anim) <= 0) {
        return luaL_error(L, "player:set_animation: there is no animation '%s'", id);
    }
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
    PlayerActor *p = ModLuaApi_CheckPlayer(L, 1);
    sAnimOverride[p - &gPlayers[0]].active = FALSE;
    return 0;
}

/* ---- the three boxes (Step 3C2): collision box, hurtbox, attack box ---- */

static const char *CharIdOf(const PlayerActor *p);

#define PLAYER_BOX_SLOTS 16 /* the box numbers animation files use: 0 the hurtbox, 1 the attack box, up to 15 */

/* player:box("hurtbox" | "attack" | n) -> left, top, right, bottom in world pixels, or nil when the pose
 * shown has no such box. n is the box's number as animation files give it (0 the hurtbox, 1 the attack
 * box, 2..15 the numbered extra boxes; the player's sprite holds the first two). */
static int Player_Box(lua_State *L)
{
    PlayerActor *p = ModLuaApi_CheckPlayer(L, 1);
    lua_Integer n;
    if (lua_type(L, 2) == LUA_TSTRING) {
        const char *name = lua_tostring(L, 2);
        if (strcmp(name, "hurtbox") == 0) {
            n = 0;
        } else if (strcmp(name, "attack") == 0) {
            n = 1;
        } else if (strcmp(name, "collision") == 0) {
            return luaL_error(L, "player:box: the collision box is player.collision (width, height, shape)");
        } else {
            return luaL_error(L, "player:box: '%s' is not a box (\"hurtbox\", \"attack\", or a box number 0..%d)", name,
                              PLAYER_BOX_SLOTS - 1);
        }
    } else if (lua_isinteger(L, 2)) {
        n = lua_tointeger(L, 2);
        if (n < 0 || n >= PLAYER_BOX_SLOTS) {
            return luaL_error(L, "player:box: box %d: a box number is 0..%d (0 the hurtbox, 1 the attack box)", (int)n,
                              PLAYER_BOX_SLOTS - 1);
        }
    } else {
        return luaL_error(L, "player:box(\"hurtbox\" | \"attack\" | n): which box");
    }
    if (p->bodyDraw == NULL || n >= (lua_Integer)ARRAY_COUNT(p->bodyDraw->s.hitboxSlots)
        || !HITBOX_SLOT_IN_USE(p->bodyDraw->s.hitboxSlots[n])) {
        lua_pushnil(L);
        return 1;
    }
    {
        const HitboxSlot *hb = &p->bodyDraw->s.hitboxSlots[n];
        int x = I(p->qWorldX), y = I(p->qWorldY);
        lua_pushinteger(L, x + hb->bounds.xMin);
        lua_pushinteger(L, y + hb->bounds.yMin);
        lua_pushinteger(L, x + hb->bounds.xMax);
        lua_pushinteger(L, y + hb->bounds.yMax);
    }
    return 4;
}

/* Removed names (Step 3C2, no aliases): calling one is an error that gives the new name. */
static int Player_HitboxRemoved(lua_State *L)
{
    return luaL_error(L, "player:hitbox(n) was removed: use player:box(\"hurtbox\"), player:box(\"attack\") or player:box(n) "
                         "(n as animation files number the boxes: 0 the hurtbox, 1 the attack box)");
}

static const char *const kSpriteOffsetRemoved =
    "player.%s was removed: the collision box is player.collision ({ shape, width, height, from, waiting }) and "
    "player:set_collision(shape or { width, height } [, { anchor = \"feet\" | \"centre\" }])";

/* player.collision -> { shape = name | nil, width, height, from = "pose" | "move", waiting = { shape, width, height } | nil } */
static void PushShapeName(lua_State *L, const ModCharDef *c, int shapeIdx)
{
    const ModCharShape *shape = ModChar_ShapeAt(c, shapeIdx);
    if (shape != NULL) {
        lua_pushstring(L, shape->name);
    } else {
        lua_pushnil(L);
    }
}

static void PushPlayerCollision(lua_State *L, const PlayerActor *p)
{
    u16 w = 0, h = 0, ww = 0, wh = 0;
    int shapeIdx = -1, from = PLAYER_BOX_FROM_MOVE;
    bool32 waiting = FALSE;
    const ModCharDef *c = ModChar_GetForPlayer(p);
    Player_GetBox(p, &w, &h, &shapeIdx, &from, &waiting, &ww, &wh);
    lua_createtable(L, 0, 5);
    PushShapeName(L, c, shapeIdx);
    lua_setfield(L, -2, "shape");
    lua_pushinteger(L, w);
    lua_setfield(L, -2, "width");
    lua_pushinteger(L, h);
    lua_setfield(L, -2, "height");
    lua_pushstring(L, (from == PLAYER_BOX_FROM_POSE) ? "pose" : "move");
    lua_setfield(L, -2, "from");
    if (waiting) {
        lua_createtable(L, 0, 3);
        PushShapeName(L, c, p->box.waitShape); /* -1: a plain size */
        lua_setfield(L, -2, "shape");
        lua_pushinteger(L, ww);
        lua_setfield(L, -2, "width");
        lua_pushinteger(L, wh);
        lua_setfield(L, -2, "height");
        lua_setfield(L, -2, "waiting");
    }
}

/* A size of player:set_collision: whole pixels 2..1024; odd is rounded up (by the engine) with a warning. */
static u16 SetCollisionSize(lua_State *L, int idx, const char *which)
{
    lua_Number n;
    if (!lua_isnumber(L, idx)) {
        luaL_error(L, "player:set_collision: the %s is a whole number of pixels, %d to %d", which, MOD_CHAR_SHAPE_SIZE_MIN,
                   MOD_CHAR_SHAPE_SIZE_MAX);
    }
    n = lua_tonumber(L, idx);
    if (n != floor(n)) {
        luaL_error(L, "player:set_collision: the %s %f is not a whole number of pixels", which, n);
    }
    if (n < 1 || n > MOD_CHAR_SHAPE_SIZE_MAX) {
        char num[32];
        snprintf(num, sizeof(num), "%.14g", (double)n); /* lua_pushfstring has no %g */
        luaL_error(L, "player:set_collision: the %s %s is past the limit: a size is %d to %d pixels", which, num,
                   MOD_CHAR_SHAPE_SIZE_MIN, MOD_CHAR_SHAPE_SIZE_MAX);
    }
    return (u16)n;
}

/* player:set_collision(shape_or_size [, { anchor = "feet" | "centre" }]): the move's collision box, a shape
 * name of the player's own character ("curled", "glide", a move's "crawl") or { width, height } in pixels.
 * A pose that gives its own box overrides it while it shows. Anchored by the rule (the feet on the ground,
 * the centre in the air) unless anchor names one. When terrain would be inside the new box the old one stays
 * until the new one fits (player.collision.waiting). Returns true when the box is in force now, false when
 * it waits. For Lua player states and movement hooks. */
static int Player_SetCollision(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "player:set_collision");
    PlayerActor *p = ModLuaApi_CheckPlayer(L, 1);
    int anchor = PLAYER_BOX_ANCHOR_RULE;
    bool32 waiting = FALSE;
    if (!lua_isnoneornil(L, 3)) {
        luaL_checktype(L, 3, LUA_TTABLE);
        lua_pushnil(L);
        while (lua_next(L, 3) != 0) {
            const char *k = (lua_type(L, -2) == LUA_TSTRING) ? lua_tostring(L, -2) : "?";
            if (strcmp(k, "anchor") == 0) {
                const char *a = lua_tostring(L, -1);
                if (a != NULL && strcmp(a, "feet") == 0) {
                    anchor = PLAYER_BOX_ANCHOR_FEET;
                } else if (a != NULL && strcmp(a, "centre") == 0) {
                    anchor = PLAYER_BOX_ANCHOR_CENTRE;
                } else {
                    return luaL_error(L, "player:set_collision: anchor is \"feet\" or \"centre\" (left out: the feet on the ground, the "
                                         "centre in the air)");
                }
            } else {
                return luaL_error(L, "player:set_collision: '%s' is not an option (anchor)", k);
            }
            lua_pop(L, 1);
        }
    }
    if (lua_type(L, 2) == LUA_TSTRING) {
        const char *shape = lua_tostring(L, 2);
        if (!Player_SetShape(p, shape, anchor)) {
            const ModCharDef *c = ModChar_GetForPlayer(p);
            char names[400];
            size_t len = 0;
            names[0] = '\0';
            for (int i = 0; c != NULL && (u32)i < c->shapeCount; i++) {
                if (c->shapes[i].used && len + 32 < sizeof(names)) {
                    len += (size_t)snprintf(names + len, sizeof(names) - len, "%s%s", len ? ", " : "", c->shapes[i].name);
                }
            }
            return luaL_error(L, "player:set_collision: character '%s' has no collision shape '%s' (its shapes: %s)", CharIdOf(p), shape,
                              names);
        }
    } else if (lua_istable(L, 2)) {
        u16 w, h;
        lua_getfield(L, 2, "width");
        if (!lua_isnil(L, -1)) {
            lua_getfield(L, 2, "height");
        } else {
            lua_pop(L, 1);
            if (lua_rawlen(L, 2) != 2) {
                return luaL_error(L, "player:set_collision: a size is { width, height } in pixels (or { width = w, height = h })");
            }
            lua_rawgeti(L, 2, 1);
            lua_rawgeti(L, 2, 2);
        }
        w = SetCollisionSize(L, -2, "width");
        h = SetCollisionSize(L, -1, "height");
        lua_pop(L, 2);
        if ((w | h) & 1) {
            static u16 sWarnedW, sWarnedH; /* once per size, not every frame a state sets it */
            if (w != sWarnedW || h != sWarnedH) {
                sWarnedW = w;
                sWarnedH = h;
                ModLua_LogLevel(ModLua_CurrentMod(), MOD_LOG_WARN,
                                "player:set_collision: %d x %d has an odd side; rounded up to %d x %d (sizes are even: the box sits "
                                "centred on the position)",
                                w, h, w + (w & 1), h + (h & 1));
            }
            w = (u16)(w + (w & 1));
            h = (u16)(h + (h & 1));
        }
        if (!Player_SetBoxSize(p, w, h, anchor)) {
            return luaL_error(L, "player:set_collision: %d x %d is past the limit: a size is %d to %d pixels", w, h, MOD_CHAR_SHAPE_SIZE_MIN,
                              MOD_CHAR_SHAPE_SIZE_MAX);
        }
    } else {
        return luaL_error(L, "player:set_collision(shape or { width, height } [, { anchor = \"feet\" | \"centre\" }])");
    }
    Player_GetBox(p, NULL, NULL, NULL, NULL, &waiting, NULL, NULL);
    lua_pushboolean(L, !waiting);
    return 1;
}

extern void Player_GroundSpeedToVelocity(PlayerActor *p);
extern void Player_MoveByVelocity(PlayerActor *p);
extern void Player_KeepGroundedOrFall(PlayerActor *p);
extern void Player_AirCollideTerrain(PlayerActor *p);
extern void Player_ApplyAirSteering(PlayerActor *p);

/* player:set_state(name): puts the player into an engine state, named move, or Lua state */
static int Player_SetState(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "player:set_state");
    PlayerActor *p = ModLuaApi_CheckPlayer(L, 1);
    const char *name = luaL_checkstring(L, 2);
    if (!ModPlayerState_Enter(p, name)) {
        return luaL_error(L, "unknown player state '%s' (see sa3.moves())", name);
    }
    return 0;
}

static int Player_MoveAndCollide(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "player:move_and_collide");
    PlayerActor *p = ModLuaApi_CheckPlayer(L, 1);
    if (p->moveState & MOVE_FLAG_IN_AIR) {
        Player_MoveByVelocity(p);
        Player_AirCollideTerrain(p);
    } else {
        Player_GroundSpeedToVelocity(p);
        Player_MoveByVelocity(p);
        Player_CollideGroundWalls(p); /* walls, as the game's ground moves test them (Step 3C2: a Lua move walked through walls) */
        Player_KeepGroundedOrFall(p);
    }
    return 0;
}

static int Player_LuaApplyGravity(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "player:apply_gravity");
    PlayerActor *p = ModLuaApi_CheckPlayer(L, 1);
    ModChar_ApplyGravity(p);
    return 0;
}

static int Player_AirControl(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "player:air_control");
    PlayerActor *p = ModLuaApi_CheckPlayer(L, 1);
    Player_ApplyAirSteering(p);
    return 0;
}

static int Player_FloorDist(lua_State *L)
{
    PlayerActor *p = ModLuaApi_CheckPlayer(L, 1);
    s32 dx = (s32)luaL_optinteger(L, 2, 0);
    s32 dy = (s32)luaL_optinteger(L, 3, 0);
    u8 angle = 0;
    s32 x = I(p->qWorldX) + dx;
    s32 y = I(p->qWorldY) + p->spriteOffsetY + dy;
    s32 dist = Terrain_ScanSurfaceDistanceFar(y, x, p->layer, 8, &angle, Terrain_ProbeTileAngleAlongY);
    lua_pushinteger(L, dist);
    lua_pushinteger(L, angle);
    return 2;
}

/* sa3.moves() -> { { name =, symbol =, sources = }, ... }: every state the engine has */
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

/* ---- slots (Step 3C3): a player shows, sounds and spawns by slot; its character fills them ---- */

static int CheckSlot(lua_State *L, int idx, const char *what)
{
    const char *name = luaL_checkstring(L, idx);
    int slot = ModChar_FindSlot(name);
    if (slot < 0) {
        luaL_error(L, "%s: there is no animation slot '%s' (a slot is a state's name, such as \"idle\", \"run\" or \"glide\", or one "
                      "a move names in its slots)",
                   what, name);
    }
    return slot;
}

static const char *CharIdOf(const PlayerActor *p)
{
    const ModCharDef *c = ModChar_GetForPlayer(p);
    return (c != NULL) ? c->id : "?";
}

/* player:play(slot [, { variant =, speed =, restart = }]): show the character's animation for the
 * slot. variant: the slot's own when left out; speed: 1 is normal; restart: start it again when the
 * slot is already showing (default false). */
static int Player_Play(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "player:play");
    PlayerActor *p = ModLuaApi_CheckPlayer(L, 1);
    int slot = CheckSlot(L, 2, "player:play");
    lua_Integer variant = -1;
    lua_Number speed = 1.0;
    bool32 restart = FALSE;
    s16 anim;
    u16 slotVariant;
    if (!lua_isnoneornil(L, 3)) {
        luaL_checktype(L, 3, LUA_TTABLE);
        lua_pushnil(L);
        while (lua_next(L, 3) != 0) {
            const char *k = (lua_type(L, -2) == LUA_TSTRING) ? lua_tostring(L, -2) : "?";
            if (strcmp(k, "variant") == 0) {
                variant = luaL_checkinteger(L, -1);
            } else if (strcmp(k, "speed") == 0) {
                speed = luaL_checknumber(L, -1);
            } else if (strcmp(k, "restart") == 0) {
                restart = lua_toboolean(L, -1);
            } else {
                return luaL_error(L, "player:play: '%s' is not an option (variant, speed, restart)", k);
            }
            lua_pop(L, 1);
        }
    }
    if (!ModChar_PlayerSlot(p, slot, &anim, &slotVariant)) {
        return luaL_error(L, "player:play: character '%s' has no animation in slot '%s'", CharIdOf(p), ModChar_SlotName(slot));
    }
    if (variant >= 0) {
        luaL_argcheck(L, variant < ModSprite_VariantCount(anim), 3, "the slot's animation has no such variant");
    }
    luaL_argcheck(L, speed > 0.0 && speed * 16.0 <= 255.0, 3, "speed is more than 0 and at most 15.9 (1 is normal)");
    ModChar_PlaySlot(p, slot, (int)variant, (int)lround(speed * 16.0), restart);
    return 0;
}

/* player:effect(slot [, dx, dy]): start the character's effect for the slot at the player (moved
 * by dx, dy pixels, dx toward where it faces). Returns whether one was started (false: the
 * character's file gives none). */
static int Player_Effect(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "player:effect");
    PlayerActor *p = ModLuaApi_CheckPlayer(L, 1);
    const char *name = luaL_checkstring(L, 2);
    if (ModLuaMoves_TrySpawnBuiltinEffect(L, p, name)) {
        return 1;
    }
    int effect = ModChar_FindEffect(name);
    s32 dx = (s32)luaL_optinteger(L, 3, 0), dy = (s32)luaL_optinteger(L, 4, 0);
    if (effect < 0) {
        return luaL_error(L, "player:effect: there is no effect slot '%s'", name);
    }
    lua_pushboolean(L, ModChar_SpawnEffect(p, effect, dx, dy));
    return 1;
}

/* player:sound(name [, cue]) / player:stop_sound(name [, cue]) (R8; Step 3C3): a player sound
 * event (MOD_PLAYER_SOUND_EVENTS and the moves' own `sound_events`), resolved through the active
 * move, the pair and the character, who names every event; or one of the active Lua move's own
 * sounds (enter, exit, loop, or a name in its `sounds`). A name that is neither gives, in the same
 * call, the cue to use when there is no answer. TRUE when a cue was started / stopped. */
static int PlayerSoundCue(lua_State *L, PlayerActor *p, const char *what)
{
    const char *name = luaL_checkstring(L, 2);
    int ev = ModAudio_FindPlayerEvent(name);
    s32 v;
    if (ev == MOD_SND_ANIM_STEP) {
        return luaL_error(L, "%s: anim_step is played by the animation, not by name", what);
    }
    if (ev >= 0) {
        return ModChar_SoundCue(p, ev, 0);
    }
    v = ModPlayerState_NamedSound(p, name);
    if (v != MOD_SOUND_ABSENT) {
        return (v > 0) ? v : 0;
    }
    if (lua_isnoneornil(L, 3)) {
        return luaL_error(L, "%s: '%s' is not a player sound event (see sa3.audio's player events, or a move's sound_events); "
                             "give the cue to play when no one answers it: %s(\"%s\", cue)",
                          what, name, what, name);
    }
    v = ModLuaAudio_SoundValue(L, 3, what);
    return (v > 0) ? v : 0;
}

static int Player_Sound(lua_State *L)
{
    PlayerActor *p = ModLuaApi_CheckPlayer(L, 1);
    int cue = PlayerSoundCue(L, p, "player:sound");
    lua_pushboolean(L, cue != 0 && PlayerSfx_Start(p, (u16)cue));
    return 1;
}

static int Player_StopSound(lua_State *L)
{
    PlayerActor *p = ModLuaApi_CheckPlayer(L, 1);
    int cue = PlayerSoundCue(L, p, "player:stop_sound");
    if (cue != 0) {
        PlayerSfx_Stop(p, (u16)cue);
    }
    lua_pushboolean(L, cue != 0);
    return 1;
}

static const luaL_Reg kPlayerMethods[] = {
    { "set_state", Player_SetState },         { "move_and_collide", Player_MoveAndCollide },
    { "apply_gravity", Player_LuaApplyGravity }, { "air_control", Player_AirControl },
    { "floor_dist", Player_FloorDist },
    { "set_animation", Player_SetAnimation }, { "clear_animation", Player_ClearAnimation },
    { "box", Player_Box },                    { "set_collision", Player_SetCollision },  { "hitbox", Player_HitboxRemoved },
    { "hurt", Player_Hurt },                  { "kill", Player_Kill },                   { "give_item", Player_GiveItem },
    { "teleport", Player_Teleport },          { "set_flag", Player_SetFlag },            { "set_boost", Player_SetBoost },
    { "play", Player_Play },                  { "effect", Player_Effect },
    { "sound", Player_Sound },                { "stop_sound", Player_StopSound },
    { NULL, NULL },
};

static const char *ShieldName(const PlayerActor *p)
{
    if (p->shieldFlags & PLAYER_ITEM_MAGNET_SHIELD) {
        return "magnet";
    }
    if (p->shieldFlags & PLAYER_ITEM_SHIELD) {
        return "normal";
    }
    return "none";
}

bool32 ModLuaApiExt_PlayerGet(lua_State *L, struct PlayerActor *p, const char *k)
{
    if (strcmp(k, "state") == 0) {
        const char *name = ModPlayerState_ActiveName(p);
        if (name == NULL) {
            lua_pushnil(L);
        } else {
            lua_pushstring(L, name);
        }
    } else if (strcmp(k, "rotation") == 0 || strcmp(k, "ground_angle") == 0) {
        lua_pushinteger(L, p->rotation); /* 0..255 = one full turn */
    } else if (strcmp(k, "on_ground") == 0) {
        lua_pushboolean(L, (p->moveState & MOVE_FLAG_IN_AIR) == 0);
    } else if (strcmp(k, "jumping") == 0) {
        lua_pushboolean(L, (p->moveState & MOVE_FLAGS_JUMPING) == MOVE_FLAGS_JUMPING);
    } else if (strcmp(k, "grinding") == 0) {
        lua_pushboolean(L, (p->moveState & MOVE_FLAG_GRINDING) != 0);
    } else if (strcmp(k, "gravity_flipped") == 0) {
        lua_pushboolean(L, (p->moveState & MOVE_FLAG_GRAVITY_FLIPPED) != 0);
    } else if (strcmp(k, "input_locked") == 0) {
        lua_pushboolean(L, (p->moveState & MOVE_FLAG_IGNORE_INPUT) != 0);
    } else if (strcmp(k, "tag_charging") == 0) {
        lua_pushboolean(L, (p->moveState & MOVE_FLAG_TAG_ACTION_CHARGING) != 0);
    } else if (strcmp(k, "tag_charged") == 0) {
        lua_pushboolean(L, (p->moveState & MOVE_FLAG_TAG_ACTION_CHARGED) != 0);
    } else if (strcmp(k, "underwater") == 0) {
        lua_pushboolean(L, gInGameplayStage && Water_ContainsPoint(I(p->qWorldX), I(p->qWorldY), NULL));
    } else if (strcmp(k, "keys_pressed") == 0) {
        lua_pushinteger(L, p->newKeys);
    } else if (strcmp(k, "partner") == 0) {
        ModLuaApi_PushPlayer(L, &gPlayers[p->identityBits.partnerIndex]);
    } else if (strcmp(k, "is_partner") == 0) {
        lua_pushboolean(L, p->identityBits.inputSource == 2); /* the computer-controlled team mate */
    } else if (strcmp(k, "role") == 0) {
        lua_pushinteger(L, p->identityBits.inputSource);
    } else if (strcmp(k, "shield") == 0) {
        lua_pushstring(L, ShieldName(p));
    } else if (strcmp(k, "invincible") == 0) {
        lua_pushboolean(L, p->starPowerFrames > 0);
    } else if (strcmp(k, "slow_frames") == 0) {
        lua_pushinteger(L, p->slowItemFrames);
    } else if (strcmp(k, "spindash_charge") == 0) {
        lua_pushnumber(L, Q8_TO_NUM(p->qSpinRevSpeed));
    } else if (strcmp(k, "idle_frames") == 0) {
        lua_pushinteger(L, p->idleLookTimer);
    } else if (strcmp(k, "ring_speed_factor") == 0) {
        lua_pushinteger(L, p->identityBits.ringSpeedTier);
    } else if (strcmp(k, "collision") == 0) {
        PushPlayerCollision(L, p);
    } else if (strcmp(k, "sprite_offset_x") == 0 || strcmp(k, "sprite_offset_y") == 0) {
        luaL_error(L, kSpriteOffsetRemoved, k);
    } else if (strcmp(k, "cam_offset_x") == 0) {
        lua_pushnumber(L, Q8_TO_NUM(p->qLookShiftX));
    } else if (strcmp(k, "cam_offset_y") == 0) {
        lua_pushnumber(L, Q8_TO_NUM(p->qLookShiftY));
    } else if (strcmp(k, "anim_variant") == 0) {
        lua_pushinteger(L, p->identityBits.animPattern);
    } else if (strcmp(k, "sprite_anim") == 0) {
        if (p->bodyDraw != NULL) {
            lua_pushstring(L, SpriteStore_AnimName(p->bodyDraw->s.animId));
        } else {
            lua_pushnil(L);
        }
    } else if (strcmp(k, "sprite_variant") == 0) {
        lua_pushinteger(L, (p->bodyDraw != NULL) ? p->bodyDraw->s.variant : -1);
    } else if (strcmp(k, "animation") == 0) {
        /* the slot the player's character shows now (nil: none of its slots) */
        int slot = ModChar_PlayerCurrentSlot(p);
        if (slot >= 0) {
            lua_pushstring(L, ModChar_SlotName(slot));
        } else {
            lua_pushnil(L);
        }
    } else if (strcmp(k, "animation_override") == 0) {
        const AnimOverride *o = &sAnimOverride[p - &gPlayers[0]];
        if (o->active) {
            lua_pushstring(L, SpriteStore_AnimName(o->anim));
        } else {
            lua_pushnil(L);
        }
    } else if (strcmp(k, "screen_x") == 0) {
        lua_pushinteger(L, I(p->qWorldX) - gCameraState.x);
    } else if (strcmp(k, "screen_y") == 0) {
        lua_pushinteger(L, I(p->qWorldY) - gCameraState.y);
    } else {
        if (ModLuaMoves_PlayerGet(L, p, k)) {
            return TRUE;
        }
        for (const luaL_Reg *r = kPlayerMethods; r->name != NULL; r++) {
            if (strcmp(k, r->name) == 0) {
                lua_pushcfunction(L, r->func);
                return TRUE;
            }
        }
        return ModObjects_PlayerGet(L, p, k);
    }
    return TRUE;
}

bool32 ModLuaApiExt_PlayerSet(lua_State *L, struct PlayerActor *p, const char *k)
{
    if (strcmp(k, "rotation") == 0 || strcmp(k, "ground_angle") == 0) {
        p->rotation = (u8)(luaL_checkinteger(L, 3) & 0xFF);
    } else if (strcmp(k, "animation") == 0) {
        /* player.animation = slot: as player:play(slot) */
        int slot = CheckSlot(L, 3, "player.animation");
        s16 anim;
        u16 variant;
        if (!ModChar_PlayerSlot(p, slot, &anim, &variant)) {
            luaL_error(L, "player.animation: character '%s' has no animation in slot '%s'", CharIdOf(p), ModChar_SlotName(slot));
        }
        ModChar_PlaySlot(p, slot, -1, 0x10, FALSE);
    } else if (strcmp(k, "in_air") == 0) {
        SetFlag(&p->moveState, MOVE_FLAG_IN_AIR, lua_toboolean(L, 3));
    } else if (strcmp(k, "on_ground") == 0) {
        SetFlag(&p->moveState, MOVE_FLAG_IN_AIR, !lua_toboolean(L, 3));
    } else if (strcmp(k, "gravity_flipped") == 0) {
        SetFlag(&p->moveState, MOVE_FLAG_GRAVITY_FLIPPED, lua_toboolean(L, 3));
    } else if (strcmp(k, "input_locked") == 0) {
        SetFlag(&p->moveState, MOVE_FLAG_IGNORE_INPUT, lua_toboolean(L, 3));
    } else if (strcmp(k, "move_state2") == 0) {
        p->moveStateSnapshot = (u32)luaL_checkinteger(L, 3);
    } else if (strcmp(k, "keys") == 0) {
        p->heldKeys = (u16)(luaL_checkinteger(L, 3) & KEYS_MASK);
    } else if (strcmp(k, "keys_pressed") == 0) {
        p->newKeys = (u16)(luaL_checkinteger(L, 3) & KEYS_MASK);
    } else if (strcmp(k, "shield") == 0) {
        const char *name = luaL_checkstring(L, 3);
        p->shieldFlags &= ~(PLAYER_ITEM_SHIELD | PLAYER_ITEM_MAGNET_SHIELD);
        if (strcmp(name, "normal") == 0) {
            p->shieldFlags |= PLAYER_ITEM_SHIELD;
        } else if (strcmp(name, "magnet") == 0) {
            p->shieldFlags |= PLAYER_ITEM_MAGNET_SHIELD;
        } else if (strcmp(name, "none") != 0) {
            luaL_error(L, "shield must be \"none\", \"normal\" or \"magnet\"");
        }
    } else if (strcmp(k, "slow_frames") == 0) {
        p->slowItemFrames = (s16)ClampArg(L, 3, 0, 32767);
    } else if (strcmp(k, "collision") == 0) {
        luaL_error(L, "player.collision is read only: player:set_collision(shape or { width, height } [, { anchor = \"feet\" | "
                      "\"centre\" }]) sets the move's collision box");
    } else if (strcmp(k, "sprite_offset_x") == 0 || strcmp(k, "sprite_offset_y") == 0) {
        luaL_error(L, kSpriteOffsetRemoved, k);
    } else if (strcmp(k, "cam_offset_x") == 0) {
        p->qLookShiftX = (s16)ClampArg(L, 3, -127, 127) * 256;
    } else if (strcmp(k, "cam_offset_y") == 0) {
        p->qLookShiftY = (s16)ClampArg(L, 3, -127, 127) * 256;
    } else {
        if (ModLuaMoves_PlayerSet(L, p, k)) {
            return TRUE;
        }
        return ModObjects_PlayerSet(L, p, k);
    }
    return TRUE;
}

/* ============================== Stage ============================== */

static int Stage_WaterRanges(lua_State *L)
{
    lua_newtable(L);
    for (int i = 0; gInGameplayStage && gStageData.waterBoxes != NULL && i < gStageData.waterBoxCount; i++) {
        const WaterBox *range = &gStageData.waterBoxes[i];
        lua_newtable(L);
        lua_pushinteger(L, range->leftEdge);
        lua_setfield(L, -2, "min_x");
        lua_pushinteger(L, range->topEdge);
        lua_setfield(L, -2, "min_y");
        lua_pushinteger(L, range->maxX);
        lua_setfield(L, -2, "max_x");
        lua_pushinteger(L, range->bottomEdge);
        lua_setfield(L, -2, "max_y");
        lua_rawseti(L, -2, i + 1);
    }
    return 1;
}

static int Stage_IsWater(lua_State *L)
{
    int x = (int)luaL_checknumber(L, 1);
    int y = (int)luaL_checknumber(L, 2);
    lua_pushboolean(L, gInGameplayStage && Water_ContainsPoint(x, y, NULL));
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
        lua_pushboolean(L, (gCoreFlags & SYS_FLAG_GAME_PAUSED) != 0);
    } else if (strcmp(k, "has_boss") == 0) {
        lua_pushboolean(L, gInGameplayStage && gStageData.bossTask != NULL);
    } else if (strcmp(k, "is_boss_act") == 0) {
        lua_pushboolean(L, gStageData.act == ACT_SLOT_BOSS);
    } else if (strcmp(k, "special_key") == 0) {
        lua_pushboolean(L, gStageData.actSpKeyTaken != 0);
    } else if (strcmp(k, "checkpoint") == 0) {
        lua_pushinteger(L, gStageData.lastCheckpointId); /* id of the last checkpoint touched, 0 = none */
    } else if (strcmp(k, "checkpoint_time") == 0) {
        lua_pushinteger(L, (lua_Integer)gStageData.checkpointTime);
    } else if (strcmp(k, "jump_button") == 0) {
        lua_pushinteger(L, gStageData.padLayout.keyJump);
    } else if (strcmp(k, "attack_button") == 0) {
        lua_pushinteger(L, gStageData.padLayout.attack);
    } else if (strcmp(k, "trick_button") == 0) {
        lua_pushinteger(L, gStageData.padLayout.keyTrick);
    } else if (strcmp(k, "state") == 0) {
        lua_pushinteger(L, gStageData.stageState); /* engine stage state: 3 = playing, 6 = cleared, 7 = game over */
    } else {
        if (ModLuaMoves_StageGet(L, k)) {
            return TRUE;
        }
        for (const luaL_Reg *r = kStageMethods; r->name != NULL; r++) {
            if (strcmp(k, r->name) == 0) {
                lua_pushcfunction(L, r->func);
                return TRUE;
            }
        }
        if (ModBosses_StageGet(L, k)) {
            return TRUE;
        }
        return ModStageFx_StageGet(L, k);
    }
    return TRUE;
}

bool32 ModLuaApiExt_StageSet(lua_State *L, const char *k)
{
    if (strcmp(k, "level_timer") == 0) {
        gStageData.stageClock = (u16)ClampArg(L, 3, 0, 0xFFFF);
    } else if (strcmp(k, "special_key") == 0) {
        gStageData.actSpKeyTaken = lua_toboolean(L, 3) ? 1 : 0;
    } else if (strcmp(k, "checkpoint_time") == 0) {
        gStageData.checkpointTime = (u32)ClampArg(L, 3, 0, 0xFFFF);
    } else if (strcmp(k, "state") == 0) {
        gStageData.stageState = (u8)ClampArg(L, 3, 0, 255);
    } else if (strcmp(k, "act") == 0) {
        /* The act slot the running stage counts as (e.g. the Altar Emerald's Gemerl turns act 1, where hits cost
         * no rings, into act 3); the loaded level does not change. */
        gStageData.act = (u8)ClampArg(L, 3, 0, ZONE_ACT_COUNT - 1);
    } else {
        if (ModLuaMoves_StageSet(L, k)) {
            return TRUE;
        }
        return ModStageFx_StageSet(L, k);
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
    u32 flags = SHAKE_SOURCE_NOISE;
    if (strcmp(axis, "x") == 0) {
        flags |= SHAKE_AXIS_X;
    } else if (strcmp(axis, "y") == 0) {
        flags |= SHAKE_AXIS_Y;
    } else if (strcmp(axis, "both") == 0) {
        flags |= SHAKE_AXIS_X | SHAKE_AXIS_Y;
    } else {
        return luaL_argerror(L, 3, "axis must be \"x\", \"y\" or \"both\"");
    }
    if (!gInGameplayStage) {
        return luaL_error(L, "camera.shake needs a running stage");
    }
    /* strength fades out linearly over the duration */
    u32 strength = (u32)lround(pixels * 256.0);
    u32 decay = strength / (u32)frames;
    ScreenShake_Start(strength, decay, 0, (u32)frames, flags);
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
        const PlayerActor *p = &gPlayers[sCamTarget.player];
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
    PlayerActor *p = ModLuaApi_CheckPlayer(L, 1);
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
    s32 lvlMaxX = 0;
    s32 lvlMaxY = 0;
    s32 loX, hiX, loY, hiY;
    ModCamera_GetTarget(&x, &y, &speed);
    if (ACTIVE_PLAY_MODE != PLAY_MODE_MP_ONE_CART) {
        u16 mx = 0, my = 0;
        StageCamera_ResolveMaxCoords(gStageData.mapId, &mx, &my);
        lvlMaxX = mx;
        lvlMaxY = my;
    }
    Camera_ResolveViewClamp(gCameraState.limitLeft, gCameraState.maxX, (s32)DISPLAY_WIDTH, lvlMaxX, TRUE, FALSE, &loX, &hiX);
    Camera_ResolveViewClamp(gCameraState.limitTop, gCameraState.limitBottom, (s32)DISPLAY_HEIGHT, lvlMaxY, FALSE, FALSE, &loY, &hiY);
    x += gCameraState.lookOffsetX - DISPLAY_CENTER_X;
    y += gCameraState.lookOffsetY - DISPLAY_CENTER_Y;
    gCameraState.x = CLAMP(x, loX, hiX);
    gCameraState.y = CLAMP(y, loY, hiY);
    gCameraState.targetX = gCameraState.x;
    gCameraState.targetY = gCameraState.y;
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
        lua_pushboolean(L, (gCameraState.targetLockFlags & 1) != 0);
    } else if (strcmp(k, "lock_y") == 0) {
        lua_pushboolean(L, (gCameraState.targetLockFlags & 2) != 0);
    } else if (strcmp(k, "shake_x") == 0) {
        lua_pushinteger(L, gCameraState.rumbleOffsetX);
    } else if (strcmp(k, "shake_y") == 0) {
        lua_pushinteger(L, gCameraState.shakeOffsetY);
    } else if (strcmp(k, "shift_x") == 0) {
        lua_pushinteger(L, gCameraState.lookOffsetX);
    } else if (strcmp(k, "shift_y") == 0) {
        lua_pushinteger(L, gCameraState.lookOffsetY);
    } else if (strcmp(k, "dx") == 0) {
        lua_pushinteger(L, gCameraState.dx);
    } else if (strcmp(k, "dy") == 0) {
        lua_pushinteger(L, gCameraState.dy);
    } else if (strcmp(k, "center_x") == 0) {
        lua_pushinteger(L, gCameraState.x + DISPLAY_CENTER_X);
    } else if (strcmp(k, "center_y") == 0) {
        lua_pushinteger(L, gCameraState.y + DISPLAY_CENTER_Y);
    } else {
        if (ModLuaMoves_CameraGet(L, k)) {
            return TRUE;
        }
        for (const luaL_Reg *r = kCameraMethods; r->name != NULL; r++) {
            if (strcmp(k, r->name) == 0) {
                lua_pushcfunction(L, r->func);
                return TRUE;
            }
        }
        return ModStageFx_CameraGet(L, k);
    }
    return TRUE;
}

bool32 ModLuaApiExt_CameraSet(lua_State *L, const char *k)
{
    if (strcmp(k, "lock_x") == 0) {
        /* the camera stops following horizontally (the engine uses this for boss arenas) */
        gCameraState.targetLockFlags = (u16)((gCameraState.targetLockFlags & ~1) | (lua_toboolean(L, 3) ? 1 : 0));
    } else if (strcmp(k, "lock_y") == 0) {
        gCameraState.targetLockFlags = (u16)((gCameraState.targetLockFlags & ~2) | (lua_toboolean(L, 3) ? 2 : 0));
    } else if (strcmp(k, "shift_x") == 0) {
        gCameraState.lookOffsetX = (s16)ClampArg(L, 3, -512, 512);
    } else if (strcmp(k, "shift_y") == 0) {
        gCameraState.lookOffsetY = (s16)ClampArg(L, 3, -512, 512);
    } else {
        if (ModLuaMoves_CameraSet(L, k)) {
            return TRUE;
        }
        return ModStageFx_CameraSet(L, k);
    }
    return TRUE;
}

/* ============================== Save ============================== */
/* Save fields and methods are owned by the Lua-authoritative save runtime (data/lua/save/). */

static void ResetCamTarget(void) { sCamTarget.kind = CAM_TARGET_NONE; }
