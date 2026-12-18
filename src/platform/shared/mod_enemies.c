/*
 * Lua Enemies Runtime & Registry (sa3.enemies, sa3.projectiles, sa3.players.nearest — Step 4B-2a).
 *
 * Strictly OS-agnostic C99 (Rule W7).
 */

#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "global.h"
#include "core.h"
#include "sprite.h"
#include "task.h"
#include "trig.h"
#include "lua.h"
#include "lauxlib.h"

#include "game/badnik_common.h"
#include "game/ring_burst.h"
#include "game/sa3/stage/stage.h"
#include "game/shared/rings_manager.h"
#include "game/shared/stage/camera.h"
#include "game/shared/stage/entity.h"
#include "game/shared/stage/player.h"
#include "game/shared/stage/terrain_collision.h"
#include "constants/move_states.h"

#include "platform/shared/color_store.h"
#include "platform/shared/grow_list.h"
#include "platform/shared/mod_audio.h"
#include "platform/shared/mod_content.h"
#include "platform/shared/mod_enemies.h"
#include "platform/shared/mod_events.h"
#include "platform/shared/mod_lua.h"
#include "platform/shared/palette_store.h"
#include "platform/shared/sprite_store.h"

/* Shared helpers in src/game/sa3/enemies/badnik_common.c */
extern void BadnikExplosion_Create(s32 qWorldX, s32 qWorldY, u16 regionX, u16 regionY, u8 noReward, PlayerActor *p);
extern void BadnikRingDrop_Create(s32 qWorldX, s32 qWorldY, u16 regionX, u16 regionY, PlayerActor *p);
extern bool32 Badnik_IsInActiveRange(s32 worldX, s32 worldY, s32 spriteX, s32 spriteY);
extern void MpSync_QueueEntityClaimedEvent(EntityPlacement *entityAddr);
extern void Player_OfferEnemyTarget(s32 x, s32 y);
extern void Player_ReboundFromEnemyHit(PlayerActor *p);
extern void PlayerTag_AbortCharge(PlayerActor *p);
extern void Player_EnterSpinFall(PlayerActor *p);
extern void PlayerState_AssignHandler(PlayerActor *p, PlayerStateFn callback);
extern bool32 ModPlayerState_Enter(PlayerActor *p, const char *id);

#define MOD_ENEMY_ID_LEN     64
#define MT_LUA_ENEMY         "sa3.enemy"
#define MT_LUA_PROJ          "sa3.projectile"

/* ---- Enemy Definition Registry ---- */

typedef struct {
    char id[MOD_ENEMY_ID_LEN];
    char animName[SPRITE_NAME_MAX];
    int ownerMod;
    int defRef;             /* Full definition table (reflects overwrites) */
    int onSpawnRef;
    int onUpdateRef;
    int onPlayerCollideRef;
    int onDamageRef;
    int onDefeatRef;
    int onDespawnRef;
    u16 variant;
    u8 oamOrder;
    u8 priority;
    s32 hp;
    s32 score;
    bool8 vulnTop;
    bool8 vulnBottom;
    bool8 vulnLeft;
    bool8 vulnRight;
    bool8 vulnCheese;
    bool8 vulnInvincible;
    bool8 armored;
    bool8 hasAnim;
    bool8 used;
} LuaEnemyDef;

/* ---- Live Enemy Instance ---- */

typedef struct {
    SpriteInstance s;
    HitboxSlot extraHitboxes[15];
    SpriteAffineParams tf;
    bool8 used;
    bool8 useTransform;
    bool8 rotScaleDouble;
    u8 rotScaleSlot;
} LuaSubSprite;

typedef struct {
    GrowHandle handle;
    struct TaskNode *task;
    int defSlot;
    int stateRef;           /* Per-instance Lua table for arbitrary fields */
    EntityPlacement *me;
    u8 meX;
    u8 mapId;
    u16 region[2];
    PointS32 qSpawnPos;      /* Region-local Q24.8 spawn position (for culling / floor tracking) */
    PointS32 qPos;           /* Region-local Q24.8 current position */
    s32 qVelX;
    s32 qVelY;
    s32 hp;
    s32 maxHp;
    s8 floorState;
    s8 direction;
    s16 spriteOffsetX;
    s16 spriteOffsetY;
    s16 despawnOffsetX;
    s16 despawnOffsetY;
    bool8 visible;
    bool8 autoDraw;
    bool8 autoCollide;
    bool8 autoDespawn;
    bool8 armored;
    bool8 drewThisFrame;
    bool8 defeated;
    bool8 despawnCalled;
    bool8 destroyPending;
    bool8 useTransform;
    bool8 rotScaleDouble;
    u8 rotScaleSlot;
    AnimStepResult lastAnimResult;
    SpriteAffineParams tf;
    SpriteInstance s;
    HitboxSlot extraHitboxes[15];
    LuaSubSprite *subs;
    int subCap;
} LuaEnemy;

typedef struct {
    LuaEnemy *ptr;
} LuaEnemySlot;

typedef struct {
    GrowHandle handle;
} LuaEnemyProxy;

/* ---- Live Projectile Instance ---- */

typedef struct {
    GrowHandle handle;
    struct TaskNode *task;
    int ownerMod;
    int stateRef;
    int onUpdateRef;
    int onHitRef;
    int onDespawnRef;
    u16 region[2];
    PointS32 qPos;
    s32 qVelX;
    s32 qVelY;
    s32 qGravity;
    s32 lifetime;           /* 0 = unlimited (despawn offscreen only) */
    s32 age;
    s16 spriteOffsetX;
    s16 spriteOffsetY;
    s16 despawnOffsetX;
    s16 despawnOffsetY;
    bool8 hurtPlayers;
    bool8 destroyOnHit;
    bool8 destroyOffscreen;
    bool8 pauseOnStagePause;
    bool8 visible;
    bool8 destroyPending;
    bool8 despawnCalled;
    bool8 useTransform;
    bool8 rotScaleDouble;
    u8 rotScaleSlot;
    AnimStepResult lastAnimResult;
    SpriteAffineParams tf;
    SpriteInstance s;
    HitboxSlot extraHitboxes[15];
} LuaProjectile;

typedef struct {
    LuaProjectile *ptr;
} LuaProjSlot;

typedef struct {
    GrowHandle handle;
} LuaProjProxy;

/* ---- Module State ---- */

static GrowList sEnemies;
static NameIndex sEnemyIndex;
static bool8 sEnemiesReady = FALSE;

static GrowList sLiveEnemies;
static bool8 sLiveEnemiesReady = FALSE;

static GrowList sLiveProjs;
static bool8 sLiveProjsReady = FALSE;

#define ENEMY_DEF(i) GROW_LIST_AT(&sEnemies, LuaEnemyDef, (i))

static void EnsureStorage(void)
{
    if (!sEnemiesReady) {
        GrowList_Init(&sEnemies, sizeof(LuaEnemyDef), GROW_LIST_CEILING, "enemies");
        NameIndex_Init(&sEnemyIndex);
        sEnemiesReady = TRUE;
    }
    if (!sLiveEnemiesReady) {
        GrowList_Init(&sLiveEnemies, sizeof(LuaEnemySlot), GROW_LIST_CEILING, "live enemies");
        sLiveEnemiesReady = TRUE;
    }
    if (!sLiveProjsReady) {
        GrowList_Init(&sLiveProjs, sizeof(LuaProjSlot), GROW_LIST_CEILING, "live projectiles");
        sLiveProjsReady = TRUE;
    }
}

static const char *EnemyIdOf(void *ud, u32 i)
{
    (void)ud;
    if (i >= sEnemies.count || !ENEMY_DEF(i)->used) {
        return "";
    }
    return ENEMY_DEF(i)->id;
}

static int FindEnemyDef(const char *id)
{
    if (!sEnemiesReady || id == NULL || id[0] == '\0') {
        return -1;
    }
    return NameIndex_Get(&sEnemyIndex, id, EnemyIdOf, NULL);
}

static void UnrefIfSet(lua_State *L, int *ref)
{
    if (L != NULL && *ref != LUA_NOREF && *ref != LUA_REFNIL) {
        luaL_unref(L, LUA_REGISTRYINDEX, *ref);
    }
    *ref = LUA_NOREF;
}

static void FreeEnemyDefRefs(lua_State *L, LuaEnemyDef *d)
{
    UnrefIfSet(L, &d->defRef);
    UnrefIfSet(L, &d->onSpawnRef);
    UnrefIfSet(L, &d->onUpdateRef);
    UnrefIfSet(L, &d->onPlayerCollideRef);
    UnrefIfSet(L, &d->onDamageRef);
    UnrefIfSet(L, &d->onDefeatRef);
    UnrefIfSet(L, &d->onDespawnRef);
}

static int RefOptionalFunc(lua_State *L, int tblIdx, const char *field, char *err, size_t errSize, bool32 *ok)
{
    lua_getfield(L, tblIdx, field);
    if (lua_isnil(L, -1)) {
        lua_pop(L, 1);
        return LUA_NOREF;
    }
    if (!lua_isfunction(L, -1)) {
        snprintf(err, errSize, "field '%s' must be a function", field);
        lua_pop(L, 1);
        *ok = FALSE;
        return LUA_NOREF;
    }
    return luaL_ref(L, LUA_REGISTRYINDEX);
}

static bool8 ReadOptBool(lua_State *L, int tblIdx, const char *field, bool8 defVal)
{
    lua_getfield(L, tblIdx, field);
    bool8 res = defVal;
    if (!lua_isnil(L, -1)) {
        res = lua_toboolean(L, -1) ? TRUE : FALSE;
    }
    lua_pop(L, 1);
    return res;
}

/* ---- ContentKind: gContentEnemies ---- */

static bool32 EnemiesApply(lua_State *L, const char *id, int defIdx, ContentMode mode, const char *file, char *err, size_t errSize)
{
    (void)mode;
    (void)file;
    EnsureStorage();

    if (id == NULL || id[0] == '\0') {
        snprintf(err, errSize, "enemy id must be a non-empty string");
        return FALSE;
    }
    if (strlen(id) >= MOD_ENEMY_ID_LEN) {
        snprintf(err, errSize, "enemy id '%s' is too long (max %d)", id, MOD_ENEMY_ID_LEN - 1);
        return FALSE;
    }
    if (!lua_istable(L, defIdx)) {
        snprintf(err, errSize, "enemy '%s' definition must be a table", id);
        return FALSE;
    }

    LuaEnemyDef tmp;
    memset(&tmp, 0, sizeof(tmp));
    tmp.defRef = LUA_NOREF;
    tmp.onSpawnRef = LUA_NOREF;
    tmp.onUpdateRef = LUA_NOREF;
    tmp.onPlayerCollideRef = LUA_NOREF;
    tmp.onDamageRef = LUA_NOREF;
    tmp.onDefeatRef = LUA_NOREF;
    tmp.onDespawnRef = LUA_NOREF;
    tmp.variant = 0;
    tmp.oamOrder = 18;
    tmp.priority = 1;
    tmp.hp = 1;
    tmp.score = 100;
    tmp.vulnTop = TRUE;
    tmp.vulnBottom = TRUE;
    tmp.vulnLeft = TRUE;
    tmp.vulnRight = TRUE;
    tmp.vulnCheese = TRUE;
    tmp.vulnInvincible = TRUE;
    tmp.armored = ReadOptBool(L, defIdx, "armored", FALSE);

    bool32 ok = TRUE;
    tmp.onSpawnRef = RefOptionalFunc(L, defIdx, "on_spawn", err, errSize, &ok);
    if (ok) tmp.onUpdateRef = RefOptionalFunc(L, defIdx, "on_update", err, errSize, &ok);
    if (ok) tmp.onPlayerCollideRef = RefOptionalFunc(L, defIdx, "on_player_collide", err, errSize, &ok);
    if (ok) tmp.onDamageRef = RefOptionalFunc(L, defIdx, "on_damage", err, errSize, &ok);
    if (ok) tmp.onDefeatRef = RefOptionalFunc(L, defIdx, "on_defeat", err, errSize, &ok);
    if (ok) tmp.onDespawnRef = RefOptionalFunc(L, defIdx, "on_despawn", err, errSize, &ok);
    if (!ok) {
        FreeEnemyDefRefs(L, &tmp);
        return FALSE;
    }

    /* Optional anim string */
    lua_getfield(L, defIdx, "anim");
    if (!lua_isnil(L, -1)) {
        if (!lua_isstring(L, -1)) {
            snprintf(err, errSize, "enemy '%s': field 'anim' must be a string", id);
            lua_pop(L, 1);
            FreeEnemyDefRefs(L, &tmp);
            return FALSE;
        }
        const char *animStr = lua_tostring(L, -1);
        if (strlen(animStr) >= sizeof(tmp.animName)) {
            snprintf(err, errSize, "enemy '%s': field 'anim' is too long", id);
            lua_pop(L, 1);
            FreeEnemyDefRefs(L, &tmp);
            return FALSE;
        }
        snprintf(tmp.animName, sizeof(tmp.animName), "%s", animStr);
        tmp.hasAnim = (animStr[0] != '\0');
    }
    lua_pop(L, 1);

    if (!tmp.hasAnim && tmp.onUpdateRef == LUA_NOREF && tmp.onSpawnRef == LUA_NOREF) {
        snprintf(err, errSize, "enemy '%s' must define at least 'anim', 'on_spawn', or 'on_update'", id);
        FreeEnemyDefRefs(L, &tmp);
        return FALSE;
    }

    lua_getfield(L, defIdx, "variant");
    if (!lua_isnil(L, -1)) {
        if (!lua_isinteger(L, -1)) {
            snprintf(err, errSize, "enemy '%s': field 'variant' must be an integer", id);
            lua_pop(L, 1);
            FreeEnemyDefRefs(L, &tmp);
            return FALSE;
        }
        tmp.variant = (u16)lua_tointeger(L, -1);
    }
    lua_pop(L, 1);

    lua_getfield(L, defIdx, "oam_order");
    if (!lua_isnil(L, -1)) {
        if (!lua_isinteger(L, -1)) {
            snprintf(err, errSize, "enemy '%s': field 'oam_order' must be an integer", id);
            lua_pop(L, 1);
            FreeEnemyDefRefs(L, &tmp);
            return FALSE;
        }
        tmp.oamOrder = (u8)lua_tointeger(L, -1);
    }
    lua_pop(L, 1);

    lua_getfield(L, defIdx, "priority");
    if (!lua_isnil(L, -1)) {
        if (!lua_isinteger(L, -1)) {
            snprintf(err, errSize, "enemy '%s': field 'priority' must be an integer", id);
            lua_pop(L, 1);
            FreeEnemyDefRefs(L, &tmp);
            return FALSE;
        }
        tmp.priority = (u8)(lua_tointeger(L, -1) & 3);
    }
    lua_pop(L, 1);

    lua_getfield(L, defIdx, "hp");
    if (!lua_isnil(L, -1)) {
        if (!lua_isinteger(L, -1) || lua_tointeger(L, -1) < 1) {
            snprintf(err, errSize, "enemy '%s': field 'hp' must be an integer >= 1", id);
            lua_pop(L, 1);
            FreeEnemyDefRefs(L, &tmp);
            return FALSE;
        }
        tmp.hp = (s32)lua_tointeger(L, -1);
    }
    lua_pop(L, 1);

    lua_getfield(L, defIdx, "score");
    if (!lua_isnil(L, -1)) {
        if (!lua_isinteger(L, -1) || lua_tointeger(L, -1) < 0) {
            snprintf(err, errSize, "enemy '%s': field 'score' must be a non-negative integer", id);
            lua_pop(L, 1);
            FreeEnemyDefRefs(L, &tmp);
            return FALSE;
        }
        tmp.score = (s32)lua_tointeger(L, -1);
    }
    lua_pop(L, 1);

    lua_getfield(L, defIdx, "vulnerability");
    if (!lua_isnil(L, -1)) {
        if (!lua_istable(L, -1)) {
            snprintf(err, errSize, "enemy '%s': field 'vulnerability' must be a table", id);
            lua_pop(L, 1);
            FreeEnemyDefRefs(L, &tmp);
            return FALSE;
        }
        int vIdx = lua_gettop(L);
        tmp.vulnTop = ReadOptBool(L, vIdx, "top", TRUE);
        tmp.vulnBottom = ReadOptBool(L, vIdx, "bottom", TRUE);
        tmp.vulnLeft = ReadOptBool(L, vIdx, "left", TRUE);
        tmp.vulnRight = ReadOptBool(L, vIdx, "right", TRUE);
        tmp.vulnCheese = ReadOptBool(L, vIdx, "cheese", TRUE);
        tmp.vulnInvincible = ReadOptBool(L, vIdx, "invincible", TRUE);
    }
    lua_pop(L, 1);

    /* Keep a reference to the definition table so self.def reflects overwrites. */
    lua_pushvalue(L, defIdx);
    tmp.defRef = luaL_ref(L, LUA_REGISTRYINDEX);

    int slot = FindEnemyDef(id);
    if (slot >= 0) {
        FreeEnemyDefRefs(L, ENEMY_DEF(slot));
    } else {
        char why[160];
        if (GrowList_Add(&sEnemies, why, sizeof(why)) == NULL) {
            snprintf(err, errSize, "enemy '%s': %s", id, why);
            FreeEnemyDefRefs(L, &tmp);
            return FALSE;
        }
        slot = (int)sEnemies.count - 1;
    }

    LuaEnemyDef *d = ENEMY_DEF(slot);
    *d = tmp;
    snprintf(d->id, sizeof(d->id), "%s", id);
    d->ownerMod = ModLua_CurrentMod();
    d->used = TRUE;
    NameIndex_Put(&sEnemyIndex, d->id, (u32)slot, EnemyIdOf, NULL);
    return TRUE;
}

const ContentKind gContentEnemies = {
    "enemies",
    "enemy",
    EnemiesApply,
    NULL,
    NULL,
    NULL,
    FALSE,
    FALSE,
    NULL,
};

/* ---- Coordinate Helpers ---- */

static inline s32 EnemyWorldQX(const LuaEnemy *e)
{
    return e->qPos.x + Q((s32)e->region[0] * STAGE_REGION_PX);
}

static inline s32 EnemyWorldQY(const LuaEnemy *e)
{
    return e->qPos.y + Q((s32)e->region[1] * STAGE_REGION_PX);
}

static inline s32 EnemySpawnWorldQX(const LuaEnemy *e)
{
    return e->qSpawnPos.x + Q((s32)e->region[0] * STAGE_REGION_PX);
}

static inline s32 EnemySpawnWorldQY(const LuaEnemy *e)
{
    return e->qSpawnPos.y + Q((s32)e->region[1] * STAGE_REGION_PX);
}

static inline s32 ProjWorldQX(const LuaProjectile *p)
{
    return p->qPos.x + Q((s32)p->region[0] * STAGE_REGION_PX);
}

static inline s32 ProjWorldQY(const LuaProjectile *p)
{
    return p->qPos.y + Q((s32)p->region[1] * STAGE_REGION_PX);
}

static LuaEnemy *ResolveEnemy(GrowHandle h)
{
    if (!sLiveEnemiesReady || h == GROW_HANDLE_NONE) {
        return NULL;
    }
    LuaEnemySlot *slot = (LuaEnemySlot *)GrowList_FromHandle(&sLiveEnemies, h);
    return (slot != NULL) ? slot->ptr : NULL;
}

static LuaEnemy *CheckEnemy(lua_State *L, int idx)
{
    LuaEnemyProxy *pr = (LuaEnemyProxy *)luaL_checkudata(L, idx, MT_LUA_ENEMY);
    LuaEnemy *e = ResolveEnemy(pr->handle);
    if (e == NULL) {
        luaL_error(L, "enemy instance is no longer active");
    }
    return e;
}

static void PushEnemyProxy(lua_State *L, GrowHandle h)
{
    if (h == GROW_HANDLE_NONE) {
        lua_pushnil(L);
        return;
    }
    LuaEnemyProxy *pr = (LuaEnemyProxy *)lua_newuserdatauv(L, sizeof(LuaEnemyProxy), 0);
    pr->handle = h;
    luaL_setmetatable(L, MT_LUA_ENEMY);
}

static LuaProjectile *ResolveProj(GrowHandle h)
{
    if (!sLiveProjsReady || h == GROW_HANDLE_NONE) {
        return NULL;
    }
    LuaProjSlot *slot = (LuaProjSlot *)GrowList_FromHandle(&sLiveProjs, h);
    return (slot != NULL) ? slot->ptr : NULL;
}

static LuaProjectile *CheckProj(lua_State *L, int idx)
{
    LuaProjProxy *pr = (LuaProjProxy *)luaL_checkudata(L, idx, MT_LUA_PROJ);
    LuaProjectile *p = ResolveProj(pr->handle);
    if (p == NULL) {
        luaL_error(L, "projectile instance is no longer active");
    }
    return p;
}

static void PushProjProxy(lua_State *L, GrowHandle h)
{
    if (h == GROW_HANDLE_NONE) {
        lua_pushnil(L);
        return;
    }
    LuaProjProxy *pr = (LuaProjProxy *)lua_newuserdatauv(L, sizeof(LuaProjProxy), 0);
    pr->handle = h;
    luaL_setmetatable(L, MT_LUA_PROJ);
}

/* ---- Standard Badnik Defeat, Collision & Despawn ---- */

static void EnemySyncSpriteScreenPos(LuaEnemy *e)
{
    if (!e->drewThisFrame) {
        e->s.x = (s16)(WORLD_FROM_REGION_PX(I(e->qPos.x), e->region[0]) - gCameraState.x + e->spriteOffsetX);
        e->s.y = (s16)(WORLD_FROM_REGION_PX(I(e->qPos.y), e->region[1]) - gCameraState.y + e->spriteOffsetY);
    }
}

static void EnemyRunDefeat(LuaEnemy *e, PlayerActor *attacker, SpriteInstance *hitSprite)
{
    if (e->defeated) {
        return;
    }
    e->defeated = TRUE;

    lua_State *L = ModLua_State();
    LuaEnemyDef *def = (e->defSlot >= 0 && (u32)e->defSlot < sEnemies.count) ? ENEMY_DEF(e->defSlot) : NULL;

    bool32 runDefault = TRUE;
    if (L != NULL && def != NULL && def->onDefeatRef != LUA_NOREF) {
        lua_rawgeti(L, LUA_REGISTRYINDEX, def->onDefeatRef);
        PushEnemyProxy(L, e->handle);
        ModLuaApi_PushPlayer(L, attacker);
        if (ModLua_PCall(def->ownerMod, 2, 1, "enemy.on_defeat")) {
            if (lua_isboolean(L, -1) && !lua_toboolean(L, -1)) {
                runDefault = FALSE;
            }
            lua_pop(L, 1);
        }
    }

    if (runDefault) {
        s32 worldX;
        s32 worldY;
        if (hitSprite != NULL && hitSprite != &e->s) {
            worldX = (s16)(hitSprite->x + gCameraState.x);
            worldY = (s16)(hitSprite->y + gCameraState.y);
        } else {
            worldX = WORLD_FROM_REGION_PX(I(e->qPos.x), e->region[0]);
            worldY = WORLD_FROM_REGION_PX(I(e->qPos.y), e->region[1]);
        }
        ModEvent_EnemyDefeated(worldX, worldY, attacker);
        BadnikExplosion_Create(Q(worldX), Q(worldY), 0, 0, 0, attacker);
        if (PLAY_MODE_IS_LINKED(ACTIVE_PLAY_MODE) && e->me != NULL) {
            MpSync_QueueEntityClaimedEvent(e->me);
        }
    }

    e->destroyPending = TRUE;
}

static bool32 EnemyApplyDamage(LuaEnemy *e, s32 amount, PlayerActor *attacker, SpriteInstance *hitSprite)
{
    if (e->defeated || amount <= 0) {
        return FALSE;
    }

    lua_State *L = ModLua_State();
    LuaEnemyDef *def = (e->defSlot >= 0 && (u32)e->defSlot < sEnemies.count) ? ENEMY_DEF(e->defSlot) : NULL;

    if (L != NULL && def != NULL && def->onDamageRef != LUA_NOREF) {
        lua_rawgeti(L, LUA_REGISTRYINDEX, def->onDamageRef);
        PushEnemyProxy(L, e->handle);
        ModLuaApi_PushPlayer(L, attacker);
        lua_pushinteger(L, amount);
        if (ModLua_PCall(def->ownerMod, 3, 1, "enemy.on_damage")) {
            bool32 cancelled = (lua_isboolean(L, -1) && !lua_toboolean(L, -1));
            lua_pop(L, 1);
            if (cancelled) {
                return FALSE;
            }
        }
    }

    e->hp -= amount;
    if (e->hp <= 0) {
        e->hp = 0;
        EnemyRunDefeat(e, attacker, hitSprite);
        return TRUE;
    }
    return FALSE;
}

static bool32 EnemyIsDirectionVulnerable(const LuaEnemyDef *def, s32 enemyWorldX, s32 enemyWorldY, const PlayerActor *p)
{
    if (def == NULL) {
        return TRUE;
    }
    if (def->vulnTop && def->vulnBottom && def->vulnLeft && def->vulnRight) {
        return TRUE;
    }
    s32 dx = I(p->qWorldX) - enemyWorldX;
    s32 dy = I(p->qWorldY) - enemyWorldY;
    if (ABS(dy) >= ABS(dx)) {
        return (dy <= 0) ? def->vulnTop : def->vulnBottom;
    }
    return (dx <= 0) ? def->vulnLeft : def->vulnRight;
}

static bool32 EnemyCallPlayerCollideHook(LuaEnemy *e, PlayerActor *p, const char *boxName)
{
    lua_State *L = ModLua_State();
    LuaEnemyDef *def = (e->defSlot >= 0 && (u32)e->defSlot < sEnemies.count) ? ENEMY_DEF(e->defSlot) : NULL;
    if (L == NULL || def == NULL || def->onPlayerCollideRef == LUA_NOREF) {
        return FALSE;
    }
    lua_rawgeti(L, LUA_REGISTRYINDEX, def->onPlayerCollideRef);
    PushEnemyProxy(L, e->handle);
    ModLuaApi_PushPlayer(L, p);
    lua_pushstring(L, boxName);
    if (ModLua_PCall(def->ownerMod, 3, 1, "enemy.on_player_collide")) {
        bool32 handled = lua_toboolean(L, -1) ? TRUE : FALSE;
        lua_pop(L, 1);
        return handled;
    }
    return FALSE;
}

static void ApplySpriteTransformIfEnabled(SpriteInstance *s, SpriteAffineParams *tf, bool8 useTransform, u8 rotScaleSlot, bool8 rotScaleDouble)
{
    if (useTransform) {
        u32 slot = rotScaleSlot & 0x1Fu;
        s->frameFlags = (s->frameFlags & ~(FRAME_BIT_MASK_ROT_SCALE | FRAME_BIT_MASK_ROT_SCALE_ENABLE | FRAME_BIT_MASK_ROT_SCALE_DOUBLE_SIZE))
                      | FRAME_BIT_FIELD(ROT_SCALE_ENABLE, 1)
                      | (rotScaleDouble ? FRAME_BIT_FIELD(ROT_SCALE_DOUBLE_SIZE, 1) : 0u)
                      | FRAME_BIT_FIELD(ROT_SCALE, slot);
        tf->x = s->x;
        tf->y = s->y;
        SpriteXform_Apply(s, tf);
    } else {
        s->frameFlags &= ~(FRAME_BIT_MASK_ROT_SCALE_ENABLE | FRAME_BIT_MASK_ROT_SCALE_DOUBLE_SIZE);
    }
}

/* Armored spin-bounce helpers matching Badnik_HandleShieldedPlayerContact / Badnik_RepelGroundedPlayer / Badnik_RepelAirbornePlayerSideways / Badnik_RepelAirbornePlayerVertically */
static void ArmoredBounceAir(PlayerActor *p, s32 collision, u32 y, s8 dir)
{
    if (((0x10000 & collision) && (p->qSpeedAirY < 0)) || ((0x20000 & collision) && (p->qSpeedAirY > 0))) {
        p->qWorldY = Q((s32)y - 48);
        p->qSpeedAirY = -Q(3);

        if (((dir < 0) && (p->qSpeedAirX < 0)) || ((dir > 0) && (p->qSpeedAirX > 0))) {
            p->qSpeedAirX = (dir < 0) ? -Q(3) : +Q(3);
        }
    }
}

static void ArmoredBounceAirDiag(PlayerActor *p, SpriteInstance *s, s32 collision, s32 x, u32 y, s8 dir)
{
    if (((0x80000 & collision) && (p->qSpeedAirX < 0)) || ((0x40000 & collision) && (p->qSpeedAirY > 0))) {
        p->qWorldY = Q((s32)y - 48);
        p->qSpeedAirY = -Q(3);
        if (p->qWorldX < Q(x + s->hitboxSlots[1].bounds.xMin)) {
            p->qWorldX = Q(x - 16);
        } else if (p->qWorldX > Q(x + s->hitboxSlots[1].bounds.xMax)) {
            p->qWorldX = Q(x + 16);
        }

        if (((dir < 0) && (p->qSpeedAirX < 0)) || ((dir > 0) && (p->qSpeedAirX > 0))) {
            p->qSpeedAirX = (dir < 0) ? +Q(3) : -Q(3);
        }
    }
}

static void ArmoredBounceGround(PlayerActor *p, SpriteInstance *s, u32 collision, s32 x, s8 dir)
{
    if (0x30000 & collision) {
        p->qWorldY += Q_8_8(collision);
    } else if (0xC0000 & collision) {
        if (p->qWorldX < Q(DBOX_EDGE_MIN_X(x, s->hitboxSlots[1].bounds))) {
            p->qWorldX = Q(x - 16);
        } else if (p->qWorldX > Q(x + s->hitboxSlots[1].bounds.xMax)) {
            p->qWorldX = Q(x + 16);
        }
    }

    if (ABS(p->qSpeedAirX) < Q(2)) {
        if (dir < 0) {
            p->qSpeedAirX += (p->qSpeedAirX > 0) ? Q(2) : -Q(2);
        } else {
            p->qSpeedAirX += (p->qSpeedAirX >= 0) ? Q(2) : -Q(2);
        }
    }

    p->qSpeedGround = p->qSpeedAirX;
    p->qSpeedGround *= -1;
}

static bool32 EnemyCheckPlayersArmored(LuaEnemy *e, PlayerActor **outAttacker)
{
    SpriteInstance *s = &e->s;
    s32 worldX = WORLD_FROM_REGION_PX(I(e->qPos.x), e->region[0]);
    s32 worldY = WORLD_FROM_REGION_PX(I(e->qPos.y), e->region[1]);
    PlayerActor *attacker = NULL;
    bool32 result = FALSE;

    Player_OfferEnemyTarget(Q(worldX), Q(worldY));
    u8 numPlayers = PLAY_MODE_IS_LINKED(ACTIVE_PLAY_MODE) ? (u8)ARRAY_COUNT(gPlayers) : (u8)SOLO_TEAM_SIZE;
    for (u8 i = 0; i < numPlayers; i++) {
        PlayerActor *p = PLAY_MODE_IS_LINKED(ACTIVE_PLAY_MODE) ? &gPlayers[i] : Badnik_GetPlayer(i);
        if (p == NULL) {
            continue;
        }
        if (gStageData.cheeseTask != NULL) {
            CheeseFollower *cheese = TASK_PAYLOAD(gStageData.cheeseTask);
            if ((cheese->player == p) && (Badnik_IsHitByCheese(s) == 1)) {
                attacker = p;
                result = TRUE;
            }
        }
        if (!(p->moveState & MOVE_FLAG_DEAD)) {
            if (p->identityBits.inputSource == 1 || p->identityBits.inputSource == 2 || p->identityBits.inputSource == 4) {
                if (Player_HitboxOverlapsSprite(s, worldX, worldY, 1, p, 1) != 0) {
                    if (!(MOVE_FLAG_TAG_SUMMONED & p->moveState)) {
                        if ((p->moveState & MOVE_FLAG_SPINNING) && (p->starPowerFrames == 0) && (p->hurtGraceFrames == 0)) {
                            u32 coll = Player_GetSpriteHitboxContact(s, worldX, worldY, 1, p, 1, 0);
                            if (p->moveState & MOVE_FLAG_IN_AIR) {
                                ArmoredBounceAir(p, (s32)coll, (u32)worldY, e->direction);
                                ArmoredBounceAirDiag(p, s, (s32)coll, worldX, (u32)worldY, e->direction);
                                p->identityBits.animPattern = 0;
                                PlayerState_AssignHandler(p, Player_EnterSpinFall);
                            } else {
                                ArmoredBounceGround(p, s, coll, worldX, e->direction);
                                if (ModPlayerState_Enter(p, "shared.spin_roll") && p->stateFn != NULL) {
                                    p->stateFn(p);
                                }
                            }
                            if (p->moveState & MOVE_FLAG_FACING_LEFT) {
                                p->moveState &= ~MOVE_FLAG_FACING_LEFT;
                            } else {
                                p->moveState |= MOVE_FLAG_FACING_LEFT;
                            }
                        } else if (p->bodyDraw->s.hitboxSlots[1].index != -1) {
                            Player_ReboundFromEnemyHit(p);
                            attacker = p;
                            result = TRUE;
                        }
                    }
                } else if (Player_HitboxOverlapsSprite(s, worldX, worldY, 1, p, 0) != 0) {
                    if (!(p->moveState & MOVE_FLAG_TAG_SUMMONED) && (p->hurtGraceFrames == 0)) {
                        if (p->starPowerFrames == 0) {
                            Player_HurtOnSpriteHitbox(s, worldX, worldY, 0, p);
                            Player_HurtOnSpriteHitbox(s, worldX, worldY, 1, p);
                            if (gPlayers[p->identityBits.partnerIndex].moveState & MOVE_FLAG_TAG_SUMMONED) {
                                PlayerActor *innerPartner = PLAYER_FROM_SLOT_B(PLAYER_SLOT_B);
                                Player_HurtOnSpriteHitbox(s, worldX, worldY, 0, innerPartner);
                                Player_HurtOnSpriteHitbox(s, worldX, worldY, 1, innerPartner);
                            }
                        } else {
                            Player_ReboundFromEnemyHit(p);
                            attacker = p;
                            result = TRUE;
                        }
                    }
                } else if (Player_HitboxOverlapsSprite(s, worldX, worldY, 0, p, 1) != 0) {
                    if (!(p->moveState & MOVE_FLAG_TAG_SUMMONED)) {
                        if (p->moveState & MOVE_FLAG_TAG_ACTION_CHARGED) {
                            PlayerTag_AbortCharge(p);
                        }
                        Player_ReboundFromEnemyHit(p);
                        attacker = p;
                        result = TRUE;
                    }
                }
            }
        }
    }

    if (outAttacker != NULL) *outAttacker = attacker;
    return result;
}

/*
 * Standard badnik player + Cheese collision check (matches Badnik_HandlePlayerContact in badnik_common.c,
 * extended with directional vulnerability, multi-HP damage, and Lua on_player_collide hook).
 */
static bool32 EnemyCheckSpritePlayersInternal(LuaEnemy *e, SpriteInstance *s, s32 worldX, s32 worldY, PlayerActor **outAttacker, s8 *outDirX, s8 *outDirY)
{
    LuaEnemyDef *def = (e->defSlot >= 0 && (u32)e->defSlot < sEnemies.count) ? ENEMY_DEF(e->defSlot) : NULL;
    s32 qWorldX = Q(worldX);
    s32 qWorldY = Q(worldY);
    PlayerActor *attacker = NULL;
    s8 dirX = 0;
    s8 dirY = 0;
    bool32 hitEnemy = FALSE;

    {
        int marunAnim = SpriteStore_FindAnim("marrun");
        if (marunAnim >= 0 && s->animId == (AnimIndex)marunAnim) {
            qWorldY -= Q(16);
            qWorldX -= Q(16);
        }
    }
    Player_OfferEnemyTarget(qWorldX, qWorldY);

    u8 numPlayers = PLAY_MODE_IS_LINKED(ACTIVE_PLAY_MODE) ? (u8)ARRAY_COUNT(gPlayers) : (u8)SOLO_TEAM_SIZE;
    for (u8 i = 0; i < numPlayers; i++) {
        PlayerActor *p = PLAY_MODE_IS_LINKED(ACTIVE_PLAY_MODE) ? &gPlayers[i] : Badnik_GetPlayer(i);
        if (p == NULL) {
            continue;
        }
        if (EntitiesManager_IsPlayerOutOfLocalPlay(p) != 0) {
            continue;
        }

        /* Cheese attack companion check */
        if ((def == NULL || def->vulnCheese) && gStageData.cheeseTask != NULL) {
            CheeseFollower *cheese = TASK_PAYLOAD(gStageData.cheeseTask);
            if ((cheese->player == p) && (Badnik_IsHitByCheese(s) == 1)) {
                attacker = p;
                hitEnemy = TRUE;
                break;
            }
        }

        if (Player_HitboxOverlapsSprite(s, worldX, worldY, 1, p, 0)) {
            if (EnemyCallPlayerCollideHook(e, p, "attack")) {
                if (e->defeated || e->destroyPending) {
                    hitEnemy = TRUE;
                    attacker = p;
                    break;
                }
                continue;
            }
            if (p->starPowerFrames && (def == NULL || def->vulnInvincible)) {
                if (Player_HitboxOverlapsSprite(s, worldX, worldY, 0, p, 0)) {
                    attacker = p;
                    hitEnemy = TRUE;
                    break;
                }
            } else {
                Player_HurtOnSpriteHitbox(s, worldX, worldY, 0, p);
                Player_HurtOnSpriteHitbox(s, worldX, worldY, 1, p);
            }
        } else if (Player_HitboxOverlapsSprite(s, worldX, worldY, 0, p, 1)) {
            if (EnemyCallPlayerCollideHook(e, p, "hurtbox")) {
                if (e->defeated || e->destroyPending) {
                    hitEnemy = TRUE;
                    attacker = p;
                    break;
                }
                continue;
            }
            if (EnemyIsDirectionVulnerable(def, worldX, worldY, p)
                || (p->starPowerFrames != 0 && (def == NULL || def->vulnInvincible))) {
                dirX = (I(p->qWorldX) < worldX) ? +1 : -1;
                dirY = (I(p->qWorldY) < worldY) ? +1 : -1;
                Player_ReboundFromEnemyHit(p);
                attacker = p;
                hitEnemy = TRUE;
                break;
            } else if (p->starPowerFrames == 0) {
                Player_HurtOnSpriteHitbox(s, worldX, worldY, 0, p);
                Player_HurtOnSpriteHitbox(s, worldX, worldY, 1, p);
            }
        } else if (Player_HitboxOverlapsSprite(s, worldX, worldY, 0, p, 0)) {
            if (EnemyCallPlayerCollideHook(e, p, "hurtbox")) {
                if (e->defeated || e->destroyPending) {
                    hitEnemy = TRUE;
                    attacker = p;
                    break;
                }
                continue;
            }
            if (p->starPowerFrames == 0) {
                Player_HurtOnSpriteHitbox(s, worldX, worldY, 0, p);
                Player_HurtOnSpriteHitbox(s, worldX, worldY, 1, p);
            } else if (def == NULL || def->vulnInvincible) {
                dirX = (I(p->qWorldX) < worldX) ? +1 : -1;
                dirY = (I(p->qWorldY) < worldY) ? +1 : -1;
                Player_ReboundFromEnemyHit(p);
                attacker = p;
                hitEnemy = TRUE;
                break;
            }
        } else if (Player_HitboxOverlapsSprite(s, worldX, worldY, 1, p, 1) && (p->starPowerFrames == 0)) {
            if (EnemyCallPlayerCollideHook(e, p, "attack")) {
                if (e->defeated || e->destroyPending) {
                    hitEnemy = TRUE;
                    attacker = p;
                    break;
                }
                continue;
            }
            Player_HurtOnSpriteHitbox(s, worldX, worldY, 0, p);
            Player_HurtOnSpriteHitbox(s, worldX, worldY, 1, p);
        }
    }

    if (outAttacker != NULL) *outAttacker = attacker;
    if (outDirX != NULL) *outDirX = dirX;
    if (outDirY != NULL) *outDirY = dirY;
    return hitEnemy;
}

static bool32 EnemyCheckPlayersInternal(LuaEnemy *e, PlayerActor **outAttacker, s8 *outDirX, s8 *outDirY)
{
    if (e->armored) {
        if (outDirX != NULL) *outDirX = 0;
        if (outDirY != NULL) *outDirY = 0;
        return EnemyCheckPlayersArmored(e, outAttacker);
    }
    s32 worldX = WORLD_FROM_REGION_PX(I(e->qPos.x), e->region[0]);
    s32 worldY = WORLD_FROM_REGION_PX(I(e->qPos.y), e->region[1]);
    return EnemyCheckSpritePlayersInternal(e, &e->s, worldX, worldY, outAttacker, outDirX, outDirY);
}

static bool32 EnemyCheckDespawnInternal(LuaEnemy *e)
{
    if (e->me == NULL) {
        return FALSE;
    }

    s16 spawnWorldX = (s16)WORLD_FROM_REGION_PX(I(e->qSpawnPos.x), e->region[0]);
    s16 spawnWorldY = (s16)WORLD_FROM_REGION_PX(I(e->qSpawnPos.y), e->region[1]);
    s8 meX = (s8)e->me->x;

    if (PLAY_MODE_IS_LINKED(ACTIVE_PLAY_MODE) && !(meX < -6) && !(meX > -3)) {
        PlayerActor *p0 = Badnik_GetPlayer(PLAYER_SLOT_A);
        if (gStageData.act != 9) {
            BadnikExplosion_Create(e->qSpawnPos.x, e->qSpawnPos.y, e->region[0], e->region[1], 0, p0);
            BadnikRingDrop_Create(e->qSpawnPos.x, e->qSpawnPos.y, e->region[0], e->region[1], &gPlayers[6 + meX]);
        } else {
            BadnikExplosion_Create(e->qSpawnPos.x, e->qSpawnPos.y, e->region[0], e->region[1], 0, p0);
        }
        e->destroyPending = TRUE;
        return TRUE;
    }

    EnemySyncSpriteScreenPos(e);

    if (!Badnik_IsInActiveRange(spawnWorldX, spawnWorldY, e->s.x + e->despawnOffsetX, e->s.y + e->despawnOffsetY)) {
        MARK_PLACEMENT_PENDING(e->me, e->meX);
        e->destroyPending = TRUE;
        return TRUE;
    }

    return FALSE;
}

static AnimStepResult EnemyUpdateSpriteInternal(LuaEnemy *e)
{
    SpriteInstance *s = &e->s;
    s->x = (s16)(WORLD_FROM_REGION_PX(I(e->qPos.x), e->region[0]) - gCameraState.x + e->spriteOffsetX);
    s->y = (s16)(WORLD_FROM_REGION_PX(I(e->qPos.y), e->region[1]) - gCameraState.y + e->spriteOffsetY);
    ApplySpriteTransformIfEnabled(s, &e->tf, e->useTransform, e->rotScaleSlot, e->rotScaleDouble);
    e->lastAnimResult = SpriteAnim_Step(s);
    if (e->visible) {
        SpriteDraw_Emit(s);
    }
    e->drewThisFrame = TRUE;
    return e->lastAnimResult;
}

/* ---- Enemy Proxy Methods ---- */

static int Enemy_SetAnim(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "enemy:set_anim");
    LuaEnemy *e = CheckEnemy(L, 1);
    const char *animName = luaL_checkstring(L, 2);
    u16 variant = (u16)luaL_optinteger(L, 3, 0);
    bool32 reset = lua_isnoneornil(L, 4) ? TRUE : (lua_toboolean(L, 4) != 0);

    int animId = SpriteStore_FindAnim(animName);
    if (animId < 0) {
        return luaL_error(L, "enemy:set_anim: unknown animation '%s'", animName);
    }

    SpriteInstance *s = &e->s;
    s->animId = (AnimIndex)animId;
    s->variant = variant;
    if (reset) {
        s->lastVariantId = -1;
        s->scriptPos = 0;
        s->qFrameTimer = 0;
    }
    return 0;
}

static int Enemy_UpdateSprite(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "enemy:update_sprite");
    LuaEnemy *e = CheckEnemy(L, 1);
    AnimStepResult res = EnemyUpdateSpriteInternal(e);
    lua_pushboolean(L, res == ANIM_STEP_FINISHED);
    return 1;
}

static int Enemy_SnapToFloor(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "enemy:snap_to_floor");
    LuaEnemy *e = CheckEnemy(L, 1);
    bool32 updateSpawn = lua_toboolean(L, 2) ? TRUE : FALSE;
    Badnik_SnapToFloor(&e->qPos, updateSpawn ? &e->qSpawnPos : NULL, e->region, &e->floorState);
    lua_pushinteger(L, e->floorState);
    return 1;
}

static int Enemy_SnapToCeiling(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "enemy:snap_to_ceiling");
    LuaEnemy *e = CheckEnemy(L, 1);
    bool32 updateSpawn = lua_toboolean(L, 2) ? TRUE : FALSE;
    Badnik_SnapToCeiling(&e->qPos, updateSpawn ? &e->qSpawnPos : NULL, e->region, &e->floorState);
    lua_pushinteger(L, e->floorState);
    return 1;
}

static int Enemy_SnapToFloorAt(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "enemy:snap_to_floor_at");
    LuaEnemy *e = CheckEnemy(L, 1);
    s32 qx = (s32)luaL_checkinteger(L, 2) - Q((s32)e->region[0] * STAGE_REGION_PX);
    s32 qy = (s32)luaL_checkinteger(L, 3) - Q((s32)e->region[1] * STAGE_REGION_PX);
    s8 fs = (s8)luaL_optinteger(L, 4, 0);
    PointS32 qPos = { qx, qy };
    Badnik_SnapToFloor(&qPos, NULL, e->region, &fs);
    lua_pushinteger(L, qPos.x + Q((s32)e->region[0] * STAGE_REGION_PX));
    lua_pushinteger(L, qPos.y + Q((s32)e->region[1] * STAGE_REGION_PX));
    lua_pushinteger(L, fs);
    return 3;
}

static int Enemy_ProbeFloor(lua_State *L)
{
    LuaEnemy *e = CheckEnemy(L, 1);
    s32 dx = (s32)luaL_optinteger(L, 2, 0);
    s32 dy = (s32)luaL_optinteger(L, 3, 0);
    s32 layer = (s32)luaL_optinteger(L, 4, 1);
    s32 wx = WORLD_FROM_REGION_PX(I(e->qPos.x), e->region[0]) + dx;
    s32 wy = WORLD_FROM_REGION_PX(I(e->qPos.y), e->region[1]) + dy;
    u8 rot = 0;
    s8 dist = (s8)Terrain_MeasureTileDistanceAngle(wy, wx, layer, 8, &rot, Terrain_ProbeTileAngleAlongY);
    lua_pushinteger(L, dist);
    lua_pushinteger(L, rot);
    return 2;
}

static int Enemy_ProbeCeiling(lua_State *L)
{
    LuaEnemy *e = CheckEnemy(L, 1);
    s32 dx = (s32)luaL_optinteger(L, 2, 0);
    s32 dy = (s32)luaL_optinteger(L, 3, 0);
    s32 layer = (s32)luaL_optinteger(L, 4, 1);
    s32 wx = WORLD_FROM_REGION_PX(I(e->qPos.x), e->region[0]) + dx;
    s32 wy = WORLD_FROM_REGION_PX(I(e->qPos.y), e->region[1]) + dy;
    u8 rot = 0;
    s8 dist = (s8)Terrain_MeasureTileDistanceAngle(wy, wx, layer, -8, &rot, Terrain_ProbeTileAngleAlongY);
    lua_pushinteger(L, dist);
    lua_pushinteger(L, rot);
    return 2;
}

static int Enemy_ProbeLedge(lua_State *L)
{
    LuaEnemy *e = CheckEnemy(L, 1);
    s32 dx = (s32)luaL_optinteger(L, 2, (e->s.frameFlags & FRAME_BIT_MASK_X_FLIP) ? 8 : -8);
    s32 maxDrop = (s32)luaL_optinteger(L, 3, 8);
    s32 layer = (s32)luaL_optinteger(L, 4, 1);
    s32 wx = WORLD_FROM_REGION_PX(I(e->qPos.x), e->region[0]) + dx;
    s32 wy = WORLD_FROM_REGION_PX(I(e->qPos.y), e->region[1]);
    u8 rot = 0;
    s8 dist = (s8)Terrain_MeasureTileDistanceAngle(wy, wx, layer, 8, &rot, Terrain_ProbeTileAngleAlongY);
    lua_pushboolean(L, dist > maxDrop || dist < -maxDrop);
    lua_pushinteger(L, dist);
    return 2;
}

static int Enemy_ProbeWall(lua_State *L)
{
    LuaEnemy *e = CheckEnemy(L, 1);
    s32 dx = (s32)luaL_optinteger(L, 2, 0);
    s32 dy = (s32)luaL_optinteger(L, 3, 0);
    s32 layer = (s32)luaL_optinteger(L, 4, 1);
    s32 dir = (s32)luaL_optinteger(L, 5, 8);
    s32 wx = WORLD_FROM_REGION_PX(I(e->qPos.x), e->region[0]) + dx;
    s32 wy = WORLD_FROM_REGION_PX(I(e->qPos.y), e->region[1]) + dy;
    u8 rot = 0;
    s8 dist = (s8)Terrain_MeasureTileDistanceAngle(wx, wy, layer, dir, &rot, Terrain_ProbeTileAngleAlongX);
    lua_pushinteger(L, dist);
    lua_pushinteger(L, rot);
    return 2;
}

static int Enemy_HasRings(lua_State *L)
{
    (void)CheckEnemy(L, 1);
    bool32 found = FALSE;
    if (gRingBurstTask != NULL) {
        RingBurstContext *strc = TASK_PAYLOAD(gRingBurstTask);
        for (u8 i = 0; i < 32; i++) {
            if (strc->particles[i].framesLeft != 0) {
                found = TRUE;
                break;
            }
        }
    }
    lua_pushboolean(L, found);
    return 1;
}

static int Enemy_InhaleRings(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "enemy:inhale_rings");
    LuaEnemy *e = CheckEnemy(L, 1);
    if (gRingBurstTask == NULL) {
        lua_pushboolean(L, FALSE);
        return 1;
    }
    if (gStageData.stageState == STAGE_STATE_INTRO || gStageData.stageState == STAGE_STATE_WAIT_START || gStageData.stageState == STAGE_STATE_FROZEN) {
        lua_pushboolean(L, FALSE);
        return 1;
    }

    s32 ex = WORLD_FROM_REGION_PX(I(e->qPos.x), e->region[0]);
    s32 ey = WORLD_FROM_REGION_PX(I(e->qPos.y), e->region[1]);
    RingBurstContext *strc = TASK_PAYLOAD(gRingBurstTask);
    bool32 anyActive = FALSE;
    s32 mat1 = 0;
    s32 mat2 = 0;

    for (u8 i = 0; i < 32; i++) {
        if (strc->particles[i].framesLeft != 0) {
            anyActive = TRUE;
            if (ex - 8 >= I(strc->particles[i].qWorldX)) {
                strc->particles[i].qVelX += Q(0.25);
                if (strc->particles[i].qVelX > Q(3)) strc->particles[i].qVelX = Q(3);
            } else if (ex + 8 <= I(strc->particles[i].qWorldX)) {
                strc->particles[i].qVelX -= Q(0.25);
                if (strc->particles[i].qVelX < -Q(3)) strc->particles[i].qVelX = -Q(3);
            } else {
                mat1 = 1;
            }

            if (ey - 8 >= I(strc->particles[i].qWorldY)) {
                strc->particles[i].qVelY += Q(0.25);
                if (strc->particles[i].qVelY > Q(3)) strc->particles[i].qVelY = Q(3);
            } else if (ey + 8 <= I(strc->particles[i].qWorldY)) {
                strc->particles[i].qVelY -= Q(0.25);
                if (strc->particles[i].qVelY < -Q(3)) strc->particles[i].qVelY = -Q(3);
            } else {
                mat2 = 1;
            }

            if (mat1 == 1 && mat2 == 1) {
                Rings_SpawnCollectFx(I(strc->particles[i].qWorldX), I(strc->particles[i].qWorldY));
                strc->particles[i].framesLeft = 0;
            }
        }
    }

    lua_pushboolean(L, !anyActive);
    return 1;
}

static int Enemy_SetFlashPalette(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "enemy:set_flash_palette");
    LuaEnemy *e = CheckEnemy(L, 1);
    bool32 enable = lua_toboolean(L, 2) ? TRUE : FALSE;
    bool32 alt = lua_toboolean(L, 3) ? TRUE : FALSE;

    if (enable) {
        Colors_FillRows("hariisen", alt ? kHariisenFlashPalette : kHariisenPalette, 12 * PAL_BANK_COLORS, PAL_BANK_COLORS);
        u16 row = Colors_Row("hariisen", 12);
        e->s.colors = row;
        e->s.frameFlags |= FRAME_BIT_MASK_SKIP_PALETTE_LOAD;
        for (int i = 0; i < e->subCap; i++) {
            if (e->subs[i].used) {
                e->subs[i].s.colors = row;
                e->subs[i].s.frameFlags |= FRAME_BIT_MASK_SKIP_PALETTE_LOAD;
            }
        }
    } else {
        e->s.colors = COLORS_NONE;
        e->s.frameFlags &= ~FRAME_BIT_MASK_SKIP_PALETTE_LOAD;
        for (int i = 0; i < e->subCap; i++) {
            if (e->subs[i].used) {
                e->subs[i].s.colors = COLORS_NONE;
                e->subs[i].s.frameFlags &= ~FRAME_BIT_MASK_SKIP_PALETTE_LOAD;
            }
        }
    }
    return 0;
}

static LuaSubSprite *CheckSubSprite(lua_State *L, LuaEnemy *e, int argIdx)
{
    int slot = (int)luaL_checkinteger(L, argIdx);
    if (slot < 1 || slot > (int)GROW_LIST_CEILING) {
        luaL_error(L, "sub-sprite slot must be >= 1");
    }
    if (slot > e->subCap) {
        int newCap = (e->subCap > 0) ? e->subCap : 8;
        while (newCap < slot) {
            newCap *= 2;
        }
        LuaSubSprite *arr = (LuaSubSprite *)realloc(e->subs, (size_t)newCap * sizeof(LuaSubSprite));
        if (arr == NULL) {
            luaL_error(L, "sub-sprite allocation failed (out of memory)");
        }
        memset(arr + e->subCap, 0, (size_t)(newCap - e->subCap) * sizeof(LuaSubSprite));
        e->subs = arr;
        e->subCap = newCap;
    }
    return &e->subs[slot - 1];
}

static int Enemy_SubInit(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "enemy:sub_init");
    LuaEnemy *e = CheckEnemy(L, 1);
    LuaSubSprite *sub = CheckSubSprite(L, e, 2);
    const char *animName = luaL_checkstring(L, 3);
    u16 variant = (u16)luaL_optinteger(L, 4, 0);
    u8 oamOrder = (u8)luaL_optinteger(L, 5, 18);
    u8 priority = (u8)(luaL_optinteger(L, 6, 1) & 3);

    int animId = SpriteStore_FindAnim(animName);
    if (animId < 0) {
        return luaL_error(L, "enemy:sub_init: unknown animation '%s'", animName);
    }

    memset(sub, 0, sizeof(*sub));
    sub->used = TRUE;
    sub->rotScaleSlot = 10;
    sub->rotScaleDouble = TRUE;
    sub->tf.qScaleX = Q(1);
    sub->tf.qScaleY = Q(1);

    SpriteInstance *s = &sub->s;
    s->animId = (AnimIndex)animId;
    s->variant = variant;
    s->lastVariantId = -1;
    s->x = (s16)(WORLD_FROM_REGION_PX(I(e->qPos.x), e->region[0]) - gCameraState.x);
    s->y = (s16)(WORLD_FROM_REGION_PX(I(e->qPos.y), e->region[1]) - gCameraState.y);
    s->oamOrderBits = SPRITE_OAM_ORDER_BITS(oamOrder);
    s->scriptPos = 0;
    s->qFrameTimer = 0;
    s->playbackRate = SPRITE_PLAYBACK_RATE(1.0);
    s->frameFlags = FRAME_BIT_FIELD(PRIORITY, priority);
    s->hitboxSlots[0].index = HITBOX_SLOT_EMPTY;
    for (int hi = 0; hi < 15; hi++) {
        sub->extraHitboxes[hi].index = HITBOX_SLOT_EMPTY;
    }
    SpriteAnim_Step(s);
    return 0;
}

static int Enemy_SubSetAnim(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "enemy:sub_set_anim");
    LuaEnemy *e = CheckEnemy(L, 1);
    LuaSubSprite *sub = CheckSubSprite(L, e, 2);
    if (!sub->used) {
        return luaL_error(L, "enemy:sub_set_anim: slot is not initialized");
    }
    const char *animName = luaL_checkstring(L, 3);
    u16 variant = (u16)luaL_optinteger(L, 4, 0);
    bool32 reset = lua_isnoneornil(L, 5) ? TRUE : (lua_toboolean(L, 5) != 0);

    int animId = SpriteStore_FindAnim(animName);
    if (animId < 0) {
        return luaL_error(L, "enemy:sub_set_anim: unknown animation '%s'", animName);
    }
    sub->s.animId = (AnimIndex)animId;
    sub->s.variant = variant;
    if (reset) {
        sub->s.lastVariantId = -1;
        sub->s.scriptPos = 0;
        sub->s.qFrameTimer = 0;
    }
    return 0;
}

static int Enemy_SubDraw(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "enemy:sub_draw");
    LuaEnemy *e = CheckEnemy(L, 1);
    LuaSubSprite *sub = CheckSubSprite(L, e, 2);
    if (!sub->used) {
        return luaL_error(L, "enemy:sub_draw: slot is not initialized");
    }

    s32 qWorldX = (s32)luaL_checkinteger(L, 3);
    s32 qWorldY = (s32)luaL_checkinteger(L, 4);
    s32 worldX = I(qWorldX);
    s32 worldY = I(qWorldY);

    s32 offX = 0, offY = 0;
    bool32 updateAnim = TRUE;
    bool32 display = TRUE;
    bool32 bounceOnly = FALSE;
    int checkMode = 0; /* 0 = none, 1 = badnik, 2 = hurt */

    SpriteInstance *s = &sub->s;
    if (lua_istable(L, 5)) {
        int opts = 5;
        lua_getfield(L, opts, "offset_x");
        if (!lua_isnil(L, -1)) offX = (s32)lua_tointeger(L, -1);
        lua_pop(L, 1);

        lua_getfield(L, opts, "offset_y");
        if (!lua_isnil(L, -1)) offY = (s32)lua_tointeger(L, -1);
        lua_pop(L, 1);

        lua_getfield(L, opts, "flip_x");
        if (!lua_isnil(L, -1)) {
            if (lua_toboolean(L, -1)) s->frameFlags |= FRAME_BIT_MASK_X_FLIP;
            else s->frameFlags &= ~FRAME_BIT_MASK_X_FLIP;
        }
        lua_pop(L, 1);

        lua_getfield(L, opts, "flip_y");
        if (!lua_isnil(L, -1)) {
            if (lua_toboolean(L, -1)) s->frameFlags |= FRAME_BIT_MASK_Y_FLIP;
            else s->frameFlags &= ~FRAME_BIT_MASK_Y_FLIP;
        }
        lua_pop(L, 1);

        lua_getfield(L, opts, "rotation");
        if (!lua_isnil(L, -1)) {
            sub->useTransform = TRUE;
            sub->tf.rotation = (s16)lua_tointeger(L, -1);
        } else {
            sub->useTransform = FALSE;
        }
        lua_pop(L, 1);

        lua_getfield(L, opts, "rot_slot");
        if (!lua_isnil(L, -1)) {
            sub->rotScaleSlot = (u8)lua_tointeger(L, -1);
        }
        lua_pop(L, 1);

        lua_getfield(L, opts, "rot_double");
        if (!lua_isnil(L, -1)) {
            sub->rotScaleDouble = lua_toboolean(L, -1) ? TRUE : FALSE;
        }
        lua_pop(L, 1);

        lua_getfield(L, opts, "update_anim");
        if (!lua_isnil(L, -1)) updateAnim = lua_toboolean(L, -1) ? TRUE : FALSE;
        lua_pop(L, 1);

        lua_getfield(L, opts, "display");
        if (!lua_isnil(L, -1)) display = lua_toboolean(L, -1) ? TRUE : FALSE;
        lua_pop(L, 1);

        lua_getfield(L, opts, "hitbox1");
        if (lua_istable(L, -1)) {
            s->hitboxSlots[1].index = 1;
            lua_rawgeti(L, -1, 1); s->hitboxSlots[1].bounds.xMin = (s16)luaL_optinteger(L, -1, 0); lua_pop(L, 1);
            lua_rawgeti(L, -1, 2); s->hitboxSlots[1].bounds.yMin = (s16)luaL_optinteger(L, -1, 0); lua_pop(L, 1);
            lua_rawgeti(L, -1, 3); s->hitboxSlots[1].bounds.xMax = (s16)luaL_optinteger(L, -1, 0); lua_pop(L, 1);
            lua_rawgeti(L, -1, 4); s->hitboxSlots[1].bounds.yMax = (s16)luaL_optinteger(L, -1, 0); lua_pop(L, 1);
        } else if (lua_isboolean(L, -1) && !lua_toboolean(L, -1)) {
            memset(&s->hitboxSlots[1], 0, sizeof(s->hitboxSlots[1]));
            s->hitboxSlots[1].index = HITBOX_SLOT_EMPTY;
        }
        lua_pop(L, 1);

        lua_getfield(L, opts, "check_players");
        if (lua_isstring(L, -1) && strcmp(lua_tostring(L, -1), "hurt") == 0) {
            checkMode = 2;
        } else if (lua_toboolean(L, -1)) {
            checkMode = 1;
        }
        lua_pop(L, 1);

        lua_getfield(L, opts, "bounce_only");
        if (!lua_isnil(L, -1)) {
            bounceOnly = lua_toboolean(L, -1) ? TRUE : FALSE;
        }
        lua_pop(L, 1);
    }

    s->x = (s16)(worldX - gCameraState.x + offX);
    s->y = (s16)(worldY - gCameraState.y + offY);
    ApplySpriteTransformIfEnabled(s, &sub->tf, sub->useTransform, sub->rotScaleSlot, sub->rotScaleDouble);

    AnimStepResult res = ANIM_STEP_CONTINUE;
    if (updateAnim) {
        res = SpriteAnim_Step(s);
    }
    if (display && e->visible) {
        SpriteDraw_Emit(s);
    }

    if (checkMode == 1 && !e->defeated && !e->destroyPending) {
        PlayerActor *attacker = NULL;
        if (EnemyCheckSpritePlayersInternal(e, s, worldX, worldY, &attacker, NULL, NULL) && !bounceOnly) {
            EnemyApplyDamage(e, 1, attacker, s);
        }
    } else if (checkMode == 2 && !e->defeated && !e->destroyPending) {
        u8 numPlayers = PLAY_MODE_IS_LINKED(ACTIVE_PLAY_MODE) ? (u8)ARRAY_COUNT(gPlayers) : (u8)SOLO_TEAM_SIZE;
        for (u8 i = 0; i < numPlayers; i++) {
            PlayerActor *pl = PLAY_MODE_IS_LINKED(ACTIVE_PLAY_MODE) ? &gPlayers[i] : Badnik_GetPlayer(i);
            if (pl != NULL && !EntitiesManager_IsPlayerOutOfLocalPlay(pl) && Player_HitboxOverlapsSprite(s, worldX, worldY, 1, pl, 0)) {
                if (pl->starPowerFrames == 0) {
                    Player_HurtOnSpriteHitbox(s, worldX, worldY, 1, pl);
                }
                break;
            }
        }
    }

    lua_pushboolean(L, res == ANIM_STEP_FINISHED);
    return 1;
}

static int Enemy_CheckPlayers(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "enemy:check_players");
    LuaEnemy *e = CheckEnemy(L, 1);
    EnemySyncSpriteScreenPos(e);
    PlayerActor *attacker = NULL;
    s8 dirX = 0, dirY = 0;
    bool32 hit = EnemyCheckPlayersInternal(e, &attacker, &dirX, &dirY);
    if (hit && !e->defeated) {
        EnemyApplyDamage(e, 1, attacker, &e->s);
    }
    lua_pushboolean(L, hit);
    ModLuaApi_PushPlayer(L, attacker);
    lua_pushinteger(L, dirX);
    lua_pushinteger(L, dirY);
    return 4;
}

static int Enemy_CheckDespawn(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "enemy:check_despawn");
    LuaEnemy *e = CheckEnemy(L, 1);
    bool32 despawned = EnemyCheckDespawnInternal(e);
    lua_pushboolean(L, despawned);
    return 1;
}

static int Enemy_CheckCamRange(lua_State *L)
{
    LuaEnemy *e = CheckEnemy(L, 1);
    EnemySyncSpriteScreenPos(e);
    s32 wx = lua_isnumber(L, 2) ? ((s32)llround(lua_tonumber(L, 2) * 256.0)) >> 8
                                : WORLD_FROM_REGION_PX(I(e->qSpawnPos.x), e->region[0]);
    s32 wy = lua_isnumber(L, 3) ? ((s32)llround(lua_tonumber(L, 3) * 256.0)) >> 8
                                : WORLD_FROM_REGION_PX(I(e->qSpawnPos.y), e->region[1]);
    lua_pushboolean(L, !Badnik_IsInActiveRange(wx, wy, e->s.x + e->despawnOffsetX, e->s.y + e->despawnOffsetY));
    return 1;
}

static int Enemy_SetMapFlags(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "enemy:set_map_flags");
    LuaEnemy *e = CheckEnemy(L, 1);
    u8 flags = (u8)luaL_checkinteger(L, 2);
    if (e->me != NULL) {
        e->me->params.rawParams[4] = flags;
    }
    return 0;
}

static int Enemy_Damage(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "enemy:damage");
    LuaEnemy *e = CheckEnemy(L, 1);
    EnemySyncSpriteScreenPos(e);
    s32 amount = (s32)luaL_optinteger(L, 2, 1);
    PlayerActor *attacker = Badnik_GetPlayer(PLAYER_SLOT_A);
    bool32 defeated = EnemyApplyDamage(e, amount, attacker, &e->s);
    lua_pushboolean(L, defeated);
    return 1;
}

static int Enemy_Defeat(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "enemy:defeat");
    LuaEnemy *e = CheckEnemy(L, 1);
    EnemySyncSpriteScreenPos(e);
    PlayerActor *attacker = Badnik_GetPlayer(PLAYER_SLOT_A);
    EnemyRunDefeat(e, attacker, &e->s);
    return 0;
}

static int Enemy_Destroy(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "enemy:destroy");
    LuaEnemy *e = CheckEnemy(L, 1);
    bool32 allowRespawn = lua_toboolean(L, 2) ? TRUE : FALSE;
    if (allowRespawn && e->me != NULL) {
        MARK_PLACEMENT_PENDING(e->me, e->meX);
    }
    e->destroyPending = TRUE;
    return 0;
}

static int Enemy_PlaySound(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "enemy:play_sound");
    (void)CheckEnemy(L, 1);
    const char *cueName = luaL_checkstring(L, 2);
    int cue = ModAudio_FindCue(cueName);
    if (cue < 0) {
        return luaL_error(L, "enemy:play_sound: unknown cue '%s'", cueName);
    }
    ModAudioPlayOpts opts;
    ModAudio_DefaultPlayOpts(&opts);
    ModAudio_Play(cue, &opts);
    return 0;
}

static int Enemy_AngleTo(lua_State *L)
{
    LuaEnemy *e = CheckEnemy(L, 1);
    s32 tx = ((s32)llround(luaL_checknumber(L, 2) * 256.0)) >> 8;
    s32 ty = ((s32)llround(luaL_checknumber(L, 3) * 256.0)) >> 8;
    s32 wx = WORLD_FROM_REGION_PX(I(e->qPos.x), e->region[0]);
    s32 wy = WORLD_FROM_REGION_PX(I(e->qPos.y), e->region[1]);
    u16 angle = (u16)Sprite_CalcVectorAngle((s16)(ty - wy), (s16)(tx - wx));
    lua_pushinteger(L, angle);
    return 1;
}

static int Enemy_ClearHitbox(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "enemy:clear_hitbox");
    LuaEnemy *e = CheckEnemy(L, 1);
    int slot = (int)luaL_checkinteger(L, 2);
    if (slot < 0 || slot > 1) {
        return luaL_error(L, "enemy:clear_hitbox: slot must be 0 (hurtbox) or 1 (attack)");
    }
    memset(&e->s.hitboxSlots[slot], 0, sizeof(e->s.hitboxSlots[slot]));
    e->s.hitboxSlots[slot].index = HITBOX_SLOT_EMPTY;
    return 0;
}

static int Enemy_SetHitbox(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "enemy:set_hitbox");
    LuaEnemy *e = CheckEnemy(L, 1);
    int slot = (int)luaL_checkinteger(L, 2);
    if (slot < 0 || slot > 1) {
        return luaL_error(L, "enemy:set_hitbox: slot must be 0 (hurtbox) or 1 (attack)");
    }
    if (lua_isnoneornil(L, 3)) {
        memset(&e->s.hitboxSlots[slot], 0, sizeof(e->s.hitboxSlots[slot]));
        e->s.hitboxSlots[slot].index = HITBOX_SLOT_EMPTY;
        return 0;
    }
    e->s.hitboxSlots[slot].index = (s8)slot;
    e->s.hitboxSlots[slot].bounds.xMin = (s16)luaL_checkinteger(L, 3);
    e->s.hitboxSlots[slot].bounds.yMin = (s16)luaL_checkinteger(L, 4);
    e->s.hitboxSlots[slot].bounds.xMax = (s16)luaL_checkinteger(L, 5);
    e->s.hitboxSlots[slot].bounds.yMax = (s16)luaL_checkinteger(L, 6);
    return 0;
}

static int Enemy_GetHitbox(lua_State *L)
{
    LuaEnemy *e = CheckEnemy(L, 1);
    int slot = (int)luaL_checkinteger(L, 2);
    if (slot < 0 || slot > 1) {
        return luaL_error(L, "enemy:get_hitbox: slot must be 0 or 1");
    }
    if (e->s.hitboxSlots[slot].index == HITBOX_SLOT_EMPTY) {
        lua_pushnil(L);
        return 1;
    }
    lua_createtable(L, 0, 4);
    lua_pushinteger(L, e->s.hitboxSlots[slot].bounds.xMin);
    lua_setfield(L, -2, "left");
    lua_pushinteger(L, e->s.hitboxSlots[slot].bounds.yMin);
    lua_setfield(L, -2, "top");
    lua_pushinteger(L, e->s.hitboxSlots[slot].bounds.xMax);
    lua_setfield(L, -2, "right");
    lua_pushinteger(L, e->s.hitboxSlots[slot].bounds.yMax);
    lua_setfield(L, -2, "bottom");
    return 1;
}

static int Enemy_Index(lua_State *L)
{
    LuaEnemyProxy *pr = (LuaEnemyProxy *)luaL_checkudata(L, 1, MT_LUA_ENEMY);
    const char *k = luaL_checkstring(L, 2);

    if (strcmp(k, "alive") == 0) {
        LuaEnemy *e = ResolveEnemy(pr->handle);
        lua_pushboolean(L, e != NULL && !e->defeated && !e->destroyPending);
        return 1;
    }

    LuaEnemy *e = ResolveEnemy(pr->handle);
    if (e == NULL) {
        return luaL_error(L, "enemy instance is no longer active");
    }

    /* Methods */
    if (strcmp(k, "set_anim") == 0)          { lua_pushcfunction(L, Enemy_SetAnim); return 1; }
    if (strcmp(k, "update_sprite") == 0)     { lua_pushcfunction(L, Enemy_UpdateSprite); return 1; }
    if (strcmp(k, "snap_to_floor") == 0)     { lua_pushcfunction(L, Enemy_SnapToFloor); return 1; }
    if (strcmp(k, "snap_to_floor_at") == 0)  { lua_pushcfunction(L, Enemy_SnapToFloorAt); return 1; }
    if (strcmp(k, "snap_to_ceiling") == 0)   { lua_pushcfunction(L, Enemy_SnapToCeiling); return 1; }
    if (strcmp(k, "probe_floor") == 0)       { lua_pushcfunction(L, Enemy_ProbeFloor); return 1; }
    if (strcmp(k, "probe_ceiling") == 0)     { lua_pushcfunction(L, Enemy_ProbeCeiling); return 1; }
    if (strcmp(k, "probe_ledge") == 0)       { lua_pushcfunction(L, Enemy_ProbeLedge); return 1; }
    if (strcmp(k, "probe_wall") == 0)        { lua_pushcfunction(L, Enemy_ProbeWall); return 1; }
    if (strcmp(k, "has_rings") == 0)         { lua_pushcfunction(L, Enemy_HasRings); return 1; }
    if (strcmp(k, "inhale_rings") == 0)      { lua_pushcfunction(L, Enemy_InhaleRings); return 1; }
    if (strcmp(k, "set_flash_palette") == 0) { lua_pushcfunction(L, Enemy_SetFlashPalette); return 1; }
    if (strcmp(k, "sub_init") == 0)          { lua_pushcfunction(L, Enemy_SubInit); return 1; }
    if (strcmp(k, "sub_set_anim") == 0)      { lua_pushcfunction(L, Enemy_SubSetAnim); return 1; }
    if (strcmp(k, "sub_draw") == 0)          { lua_pushcfunction(L, Enemy_SubDraw); return 1; }
    if (strcmp(k, "check_players") == 0)     { lua_pushcfunction(L, Enemy_CheckPlayers); return 1; }
    if (strcmp(k, "check_despawn") == 0)     { lua_pushcfunction(L, Enemy_CheckDespawn); return 1; }
    if (strcmp(k, "check_cam_range") == 0)   { lua_pushcfunction(L, Enemy_CheckCamRange); return 1; }
    if (strcmp(k, "set_map_flags") == 0)     { lua_pushcfunction(L, Enemy_SetMapFlags); return 1; }
    if (strcmp(k, "damage") == 0)            { lua_pushcfunction(L, Enemy_Damage); return 1; }
    if (strcmp(k, "defeat") == 0)            { lua_pushcfunction(L, Enemy_Defeat); return 1; }
    if (strcmp(k, "destroy") == 0)           { lua_pushcfunction(L, Enemy_Destroy); return 1; }
    if (strcmp(k, "play_sound") == 0)        { lua_pushcfunction(L, Enemy_PlaySound); return 1; }
    if (strcmp(k, "angle_to") == 0)          { lua_pushcfunction(L, Enemy_AngleTo); return 1; }
    if (strcmp(k, "set_hitbox") == 0)        { lua_pushcfunction(L, Enemy_SetHitbox); return 1; }
    if (strcmp(k, "clear_hitbox") == 0)      { lua_pushcfunction(L, Enemy_ClearHitbox); return 1; }
    if (strcmp(k, "get_hitbox") == 0)        { lua_pushcfunction(L, Enemy_GetHitbox); return 1; }

    /* Built-in properties */
    LuaEnemyDef *def = (e->defSlot >= 0 && (u32)e->defSlot < sEnemies.count) ? ENEMY_DEF(e->defSlot) : NULL;
    if (strcmp(k, "id") == 0)           { lua_pushstring(L, def ? def->id : ""); return 1; }
    if (strcmp(k, "def") == 0) {
        if (def != NULL && def->defRef != LUA_NOREF) {
            lua_rawgeti(L, LUA_REGISTRYINDEX, def->defRef);
        } else {
            lua_pushnil(L);
        }
        return 1;
    }
    if (strcmp(k, "x") == 0)            { lua_pushnumber(L, (double)EnemyWorldQX(e) / 256.0); return 1; }
    if (strcmp(k, "y") == 0)            { lua_pushnumber(L, (double)EnemyWorldQY(e) / 256.0); return 1; }
    if (strcmp(k, "qx") == 0)           { lua_pushinteger(L, EnemyWorldQX(e)); return 1; }
    if (strcmp(k, "qy") == 0)           { lua_pushinteger(L, EnemyWorldQY(e)); return 1; }
    if (strcmp(k, "spawn_x") == 0)      { lua_pushnumber(L, (double)EnemySpawnWorldQX(e) / 256.0); return 1; }
    if (strcmp(k, "spawn_y") == 0)      { lua_pushnumber(L, (double)EnemySpawnWorldQY(e) / 256.0); return 1; }
    if (strcmp(k, "qspawn_x") == 0)     { lua_pushinteger(L, EnemySpawnWorldQX(e)); return 1; }
    if (strcmp(k, "qspawn_y") == 0)     { lua_pushinteger(L, EnemySpawnWorldQY(e)); return 1; }
    if (strcmp(k, "vx") == 0)           { lua_pushnumber(L, (double)e->qVelX / 256.0); return 1; }
    if (strcmp(k, "vy") == 0)           { lua_pushnumber(L, (double)e->qVelY / 256.0); return 1; }
    if (strcmp(k, "qvx") == 0)          { lua_pushinteger(L, e->qVelX); return 1; }
    if (strcmp(k, "qvy") == 0)          { lua_pushinteger(L, e->qVelY); return 1; }
    if (strcmp(k, "hp") == 0)           { lua_pushinteger(L, e->hp); return 1; }
    if (strcmp(k, "max_hp") == 0)       { lua_pushinteger(L, e->maxHp); return 1; }
    if (strcmp(k, "flip_x") == 0)       { lua_pushboolean(L, (e->s.frameFlags & FRAME_BIT_MASK_X_FLIP) != 0); return 1; }
    if (strcmp(k, "flip_y") == 0)       { lua_pushboolean(L, (e->s.frameFlags & FRAME_BIT_MASK_Y_FLIP) != 0); return 1; }
    if (strcmp(k, "direction") == 0)    { lua_pushinteger(L, e->direction); return 1; }
    if (strcmp(k, "anim") == 0)         { lua_pushstring(L, SpriteStore_AnimName(e->s.animId)); return 1; }
    if (strcmp(k, "variant") == 0)      { lua_pushinteger(L, e->s.variant); return 1; }
    if (strcmp(k, "anim_speed") == 0)   { lua_pushnumber(L, (double)e->s.playbackRate / 16.0); return 1; }
    if (strcmp(k, "anim_ended") == 0)   { lua_pushboolean(L, e->lastAnimResult == ANIM_STEP_FINISHED); return 1; }
    if (strcmp(k, "oam_order") == 0)    { lua_pushinteger(L, e->s.oamOrderBits >> 6); return 1; }
    if (strcmp(k, "priority") == 0)     { lua_pushinteger(L, (e->s.frameFlags & FRAME_BIT_MASK_PRIORITY) >> 12); return 1; }
    if (strcmp(k, "visible") == 0)         { lua_pushboolean(L, e->visible); return 1; }
    if (strcmp(k, "auto_draw") == 0)       { lua_pushboolean(L, e->autoDraw); return 1; }
    if (strcmp(k, "auto_collide") == 0)    { lua_pushboolean(L, e->autoCollide); return 1; }
    if (strcmp(k, "auto_despawn") == 0)    { lua_pushboolean(L, e->autoDespawn); return 1; }
    if (strcmp(k, "armored") == 0)         { lua_pushboolean(L, e->armored); return 1; }
    if (strcmp(k, "keep_palette") == 0)    { lua_pushboolean(L, (e->s.frameFlags & FRAME_BIT_MASK_SKIP_PALETTE_LOAD) != 0); return 1; }
    if (strcmp(k, "sprite_offset_x") == 0)  { lua_pushinteger(L, e->spriteOffsetX); return 1; }
    if (strcmp(k, "sprite_offset_y") == 0)  { lua_pushinteger(L, e->spriteOffsetY); return 1; }
    if (strcmp(k, "despawn_offset_x") == 0) { lua_pushinteger(L, e->despawnOffsetX); return 1; }
    if (strcmp(k, "despawn_offset_y") == 0) { lua_pushinteger(L, e->despawnOffsetY); return 1; }
    if (strcmp(k, "rotation") == 0)        { lua_pushinteger(L, e->tf.rotation); return 1; }
    if (strcmp(k, "rot_scale") == 0)       { lua_pushboolean(L, e->useTransform); return 1; }
    if (strcmp(k, "rot_scale_slot") == 0)  { lua_pushinteger(L, e->rotScaleSlot); return 1; }
    if (strcmp(k, "rot_scale_double") == 0){ lua_pushboolean(L, e->rotScaleDouble); return 1; }
    if (strcmp(k, "region_x") == 0)        { lua_pushinteger(L, e->region[0]); return 1; }
    if (strcmp(k, "region_y") == 0)        { lua_pushinteger(L, e->region[1]); return 1; }
    if (strcmp(k, "defeated") == 0)        { lua_pushboolean(L, e->defeated); return 1; }
    if (strcmp(k, "stage_timer") == 0)     { lua_pushinteger(L, (lua_Integer)gStageData.timer); return 1; }
    if (strcmp(k, "stage_paused") == 0) {
        lua_pushboolean(L, gStageData.stageState == STAGE_STATE_INTRO || gStageData.stageState == STAGE_STATE_WAIT_START || gStageData.stageState == STAGE_STATE_FROZEN);
        return 1;
    }

    /* Fall back to per-instance Lua state table, then definition table */
    if (e->stateRef != LUA_NOREF) {
        lua_rawgeti(L, LUA_REGISTRYINDEX, e->stateRef);
        lua_pushvalue(L, 2);
        lua_rawget(L, -2);
        if (!lua_isnil(L, -1)) {
            return 1;
        }
        lua_pop(L, 2);
    }
    if (e->defSlot >= 0 && (u32)e->defSlot < sEnemies.count) {
        LuaEnemyDef *def = ENEMY_DEF(e->defSlot);
        if (def->defRef != LUA_NOREF) {
            lua_rawgeti(L, LUA_REGISTRYINDEX, def->defRef);
            if (lua_istable(L, -1)) {
                lua_pushvalue(L, 2);
                lua_rawget(L, -2);
                return 1;
            }
            lua_pop(L, 1);
        }
    }
    lua_pushnil(L);
    return 1;
}

static u8 ClampAnimSpeedQ4(double speed)
{
    double scaled;
    long v;
    if (!(speed > 0.0)) {
        return 0;
    }
    scaled = speed * 16.0;
    if (scaled >= 255.0) {
        return 255;
    }
    v = llround(scaled);
    if (v < 0) {
        v = 0;
    } else if (v > 255) {
        v = 255;
    }
    return (u8)v;
}

static int Enemy_NewIndex(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "enemy write");
    LuaEnemy *e = CheckEnemy(L, 1);
    const char *k = luaL_checkstring(L, 2);

    if (strcmp(k, "x") == 0) {
        e->qPos.x = (s32)llround(luaL_checknumber(L, 3) * 256.0) - Q((s32)e->region[0] * STAGE_REGION_PX);
        return 0;
    }
    if (strcmp(k, "y") == 0) {
        e->qPos.y = (s32)llround(luaL_checknumber(L, 3) * 256.0) - Q((s32)e->region[1] * STAGE_REGION_PX);
        return 0;
    }
    if (strcmp(k, "qx") == 0) {
        e->qPos.x = (s32)luaL_checkinteger(L, 3) - Q((s32)e->region[0] * STAGE_REGION_PX);
        return 0;
    }
    if (strcmp(k, "qy") == 0) {
        e->qPos.y = (s32)luaL_checkinteger(L, 3) - Q((s32)e->region[1] * STAGE_REGION_PX);
        return 0;
    }
    if (strcmp(k, "qspawn_x") == 0) {
        e->qSpawnPos.x = (s32)luaL_checkinteger(L, 3) - Q((s32)e->region[0] * STAGE_REGION_PX);
        return 0;
    }
    if (strcmp(k, "qspawn_y") == 0) {
        e->qSpawnPos.y = (s32)luaL_checkinteger(L, 3) - Q((s32)e->region[1] * STAGE_REGION_PX);
        return 0;
    }
    if (strcmp(k, "vx") == 0)       { e->qVelX = (s32)llround(luaL_checknumber(L, 3) * 256.0); return 0; }
    if (strcmp(k, "vy") == 0)       { e->qVelY = (s32)llround(luaL_checknumber(L, 3) * 256.0); return 0; }
    if (strcmp(k, "qvx") == 0)      { e->qVelX = (s32)luaL_checkinteger(L, 3); return 0; }
    if (strcmp(k, "qvy") == 0)      { e->qVelY = (s32)luaL_checkinteger(L, 3); return 0; }
    if (strcmp(k, "hp") == 0)       { e->hp = (s32)luaL_checkinteger(L, 3); return 0; }
    if (strcmp(k, "max_hp") == 0)   { e->maxHp = (s32)luaL_checkinteger(L, 3); return 0; }
    if (strcmp(k, "flip_x") == 0) {
        if (lua_toboolean(L, 3)) {
            e->s.frameFlags |= FRAME_BIT_MASK_X_FLIP;
        } else {
            e->s.frameFlags &= ~FRAME_BIT_MASK_X_FLIP;
        }
        return 0;
    }
    if (strcmp(k, "flip_y") == 0) {
        if (lua_toboolean(L, 3)) {
            e->s.frameFlags |= FRAME_BIT_MASK_Y_FLIP;
        } else {
            e->s.frameFlags &= ~FRAME_BIT_MASK_Y_FLIP;
        }
        return 0;
    }
    if (strcmp(k, "direction") == 0) { e->direction = (s8)luaL_checkinteger(L, 3); return 0; }
    if (strcmp(k, "variant") == 0) {
        e->s.variant = (u16)luaL_checkinteger(L, 3);
        return 0;
    }
    if (strcmp(k, "anim_speed") == 0) {
        e->s.playbackRate = ClampAnimSpeedQ4(luaL_checknumber(L, 3));
        return 0;
    }
    if (strcmp(k, "oam_order") == 0) {
        e->s.oamOrderBits = SPRITE_OAM_ORDER_BITS((u16)luaL_checkinteger(L, 3));
        return 0;
    }
    if (strcmp(k, "priority") == 0) {
        u32 p = ((u32)luaL_checkinteger(L, 3)) & 3u;
        e->s.frameFlags = (e->s.frameFlags & ~FRAME_BIT_MASK_PRIORITY) | FRAME_BIT_FIELD(PRIORITY, p);
        return 0;
    }
    if (strcmp(k, "visible") == 0)         { e->visible = lua_toboolean(L, 3) ? TRUE : FALSE; return 0; }
    if (strcmp(k, "auto_draw") == 0)       { e->autoDraw = lua_toboolean(L, 3) ? TRUE : FALSE; return 0; }
    if (strcmp(k, "auto_collide") == 0)    { e->autoCollide = lua_toboolean(L, 3) ? TRUE : FALSE; return 0; }
    if (strcmp(k, "auto_despawn") == 0)    { e->autoDespawn = lua_toboolean(L, 3) ? TRUE : FALSE; return 0; }
    if (strcmp(k, "armored") == 0)         { e->armored = lua_toboolean(L, 3) ? TRUE : FALSE; return 0; }
    if (strcmp(k, "keep_palette") == 0) {
        if (lua_toboolean(L, 3)) e->s.frameFlags |= FRAME_BIT_MASK_SKIP_PALETTE_LOAD;
        else e->s.frameFlags &= ~FRAME_BIT_MASK_SKIP_PALETTE_LOAD;
        return 0;
    }
    if (strcmp(k, "sprite_offset_x") == 0)  { e->spriteOffsetX = (s16)luaL_checkinteger(L, 3); return 0; }
    if (strcmp(k, "sprite_offset_y") == 0)  { e->spriteOffsetY = (s16)luaL_checkinteger(L, 3); return 0; }
    if (strcmp(k, "despawn_offset_x") == 0) { e->despawnOffsetX = (s16)luaL_checkinteger(L, 3); return 0; }
    if (strcmp(k, "despawn_offset_y") == 0) { e->despawnOffsetY = (s16)luaL_checkinteger(L, 3); return 0; }
    if (strcmp(k, "rotation") == 0)        { e->tf.rotation = (s16)luaL_checkinteger(L, 3); return 0; }
    if (strcmp(k, "rot_scale") == 0)       { e->useTransform = lua_toboolean(L, 3) ? TRUE : FALSE; return 0; }
    if (strcmp(k, "rot_scale_slot") == 0)  { e->rotScaleSlot = (u8)luaL_checkinteger(L, 3); return 0; }
    if (strcmp(k, "rot_scale_double") == 0){ e->rotScaleDouble = lua_toboolean(L, 3) ? TRUE : FALSE; return 0; }

    /* Read-only fields */
    if (strcmp(k, "id") == 0 || strcmp(k, "def") == 0 || strcmp(k, "alive") == 0
        || strcmp(k, "defeated") == 0 || strcmp(k, "anim_ended") == 0 || strcmp(k, "stage_paused") == 0
        || strcmp(k, "stage_timer") == 0 || strcmp(k, "region_x") == 0 || strcmp(k, "region_y") == 0) {
        return luaL_error(L, "enemy.%s is read-only", k);
    }

    /* Store custom field in per-instance Lua state table */
    if (e->stateRef != LUA_NOREF) {
        lua_rawgeti(L, LUA_REGISTRYINDEX, e->stateRef);
        lua_pushvalue(L, 2);
        lua_pushvalue(L, 3);
        lua_rawset(L, -3);
        lua_pop(L, 1);
    }
    return 0;
}

/* ---- Task_LuaEnemy Lifecycle ---- */

static void Task_LuaEnemy(void)
{
    LuaEnemy *e = TASK_PAYLOAD(gRunningTask);
    lua_State *L = ModLua_State();
    LuaEnemyDef *def = (e->defSlot >= 0 && (u32)e->defSlot < sEnemies.count) ? ENEMY_DEF(e->defSlot) : NULL;

    e->drewThisFrame = FALSE;

    if (e->destroyPending) {
        Tasks_Kill(gRunningTask);
        return;
    }

    /* Call Lua on_update(self) */
    if (L != NULL && def != NULL && def->onUpdateRef != LUA_NOREF) {
        lua_rawgeti(L, LUA_REGISTRYINDEX, def->onUpdateRef);
        PushEnemyProxy(L, e->handle);
        ModLua_PCall(def->ownerMod, 1, 0, "enemy.on_update");
    }

    if (e->destroyPending) {
        Tasks_Kill(gRunningTask);
        return;
    }

    /* Sync screen position before collision / Cheese check / region despawn */
    if (e->autoCollide || e->autoDespawn) {
        EnemySyncSpriteScreenPos(e);
    }

    /* Automatic standard badnik collision & region despawn */
    if (e->autoCollide) {
        PlayerActor *attacker = NULL;
        if (EnemyCheckPlayersInternal(e, &attacker, NULL, NULL)) {
            EnemyApplyDamage(e, 1, attacker, &e->s);
        }
        if (e->destroyPending) {
            Tasks_Kill(gRunningTask);
            return;
        }
        if (e->autoDespawn && EnemyCheckDespawnInternal(e)) {
            Tasks_Kill(gRunningTask);
            return;
        }
    } else if (e->autoDespawn) {
        if (EnemyCheckDespawnInternal(e)) {
            Tasks_Kill(gRunningTask);
            return;
        }
    }

    /* Automatic sprite update & draw if Lua did not call self:update_sprite() */
    if (e->autoDraw && !e->drewThisFrame) {
        EnemyUpdateSpriteInternal(e);
    }
}

static void TaskDestructor_LuaEnemy(struct TaskNode *t)
{
    LuaEnemy *e = TASK_PAYLOAD(t);
    lua_State *L = ModLua_State();

    if (!e->despawnCalled && L != NULL && e->defSlot >= 0 && (u32)e->defSlot < sEnemies.count) {
        e->despawnCalled = TRUE;
        LuaEnemyDef *def = ENEMY_DEF(e->defSlot);
        if (def->onDespawnRef != LUA_NOREF) {
            lua_rawgeti(L, LUA_REGISTRYINDEX, def->onDespawnRef);
            PushEnemyProxy(L, e->handle);
            ModLua_PCall(def->ownerMod, 1, 0, "enemy.on_despawn");
        }
    }

    UnrefIfSet(L, &e->stateRef);
    free(e->subs);
    e->subs = NULL;
    e->subCap = 0;

    if (sLiveEnemiesReady && e->handle != GROW_HANDLE_NONE) {
        GrowList_ReleaseHandle(&sLiveEnemies, e->handle);
        e->handle = GROW_HANDLE_NONE;
    }
}

static struct TaskNode *SpawnEnemyInternal(const char *id, EntityPlacement *me, u16 regionX, u16 regionY, u8 mapId,
                                       s32 qLocalX, s32 qLocalY, int dataTableRef, GrowHandle *outHandle)
{
    if (outHandle != NULL) {
        *outHandle = GROW_HANDLE_NONE;
    }
    if (!ModEnemies_Has(id)) {
        return NULL;
    }
    EnsureStorage();

    int defSlot = FindEnemyDef(id);
    if (defSlot < 0) {
        return NULL;
    }
    LuaEnemyDef *def = ENEMY_DEF(defSlot);

    struct TaskNode *t = Tasks_Spawn(Task_LuaEnemy, sizeof(LuaEnemy), 0x2100, 0, TaskDestructor_LuaEnemy);
    if (t == NULL) {
        return NULL;
    }
    LuaEnemy *e = TASK_PAYLOAD(t);
    memset(e, 0, sizeof(*e));
    e->task = t;
    e->defSlot = defSlot;
    e->stateRef = LUA_NOREF;
    e->me = me;
    e->meX = (me != NULL) ? me->x : 0;
    e->mapId = mapId;
    e->region[0] = regionX;
    e->region[1] = regionY;
    e->qPos.x = qLocalX;
    e->qPos.y = qLocalY;
    e->qSpawnPos.x = qLocalX;
    e->qSpawnPos.y = qLocalY;
    e->hp = def->hp;
    e->maxHp = def->hp;
    e->direction = (me != NULL && (me->params.rawParams[4] & 0x8)) ? -1 : +1;
    e->visible = TRUE;
    e->autoDraw = TRUE;
    e->autoCollide = TRUE;
    e->autoDespawn = TRUE;
    e->armored = def->armored;
    e->rotScaleSlot = 10;
    e->rotScaleDouble = TRUE;
    e->tf.qScaleX = Q(1);
    e->tf.qScaleY = Q(1);

    /* Register handle */
    void *slotMem = NULL;
    e->handle = GrowList_AddHandle(&sLiveEnemies, &slotMem, NULL, 0);
    if (e->handle == GROW_HANDLE_NONE) {
        Tasks_Kill(t);
        return NULL;
    }
    ((LuaEnemySlot *)slotMem)->ptr = e;

    /* Initialize SpriteInstance */
    SpriteInstance *s = &e->s;
    int animId = def->hasAnim ? SpriteStore_FindAnim(def->animName) : -1;
    s->animId = (animId >= 0) ? (AnimIndex)animId : 0;
    s->variant = def->variant;
    s->lastVariantId = -1;
    s->x = (s16)(WORLD_FROM_REGION_PX(I(e->qPos.x), e->region[0]) - gCameraState.x);
    s->y = (s16)(WORLD_FROM_REGION_PX(I(e->qPos.y), e->region[1]) - gCameraState.y);
    s->oamOrderBits = SPRITE_OAM_ORDER_BITS(def->oamOrder);
    s->scriptPos = 0;
    s->qFrameTimer = 0;
    s->playbackRate = SPRITE_PLAYBACK_RATE(1.0);
    s->frameFlags = FRAME_BIT_FIELD(PRIORITY, def->priority);
    if (e->direction < 0) {
        s->frameFlags |= FRAME_BIT_MASK_X_FLIP;
    }
    s->hitboxSlots[0].index = HITBOX_SLOT_EMPTY;
    for (int hi = 0; hi < 15; hi++) {
        e->extraHitboxes[hi].index = HITBOX_SLOT_EMPTY;
    }
    if (animId >= 0) {
        SpriteAnim_Step(s);
    }

    lua_State *L = ModLua_State();
    if (L != NULL) {
        lua_newtable(L);
        e->stateRef = luaL_ref(L, LUA_REGISTRYINDEX);

        if (def->onSpawnRef != LUA_NOREF) {
            lua_rawgeti(L, LUA_REGISTRYINDEX, def->onSpawnRef);
            PushEnemyProxy(L, e->handle);
            if (me != NULL) {
                lua_createtable(L, 0, 11);
                lua_pushinteger(L, (lua_Integer)me->params.signedParams[0] * TILE_WIDTH);
                lua_setfield(L, -2, "offset_x");
                lua_pushinteger(L, (lua_Integer)me->params.signedParams[1] * TILE_WIDTH);
                lua_setfield(L, -2, "offset_y");
                lua_pushinteger(L, (lua_Integer)me->params.rawParams[2] * TILE_WIDTH);
                lua_setfield(L, -2, "width");
                lua_pushinteger(L, (lua_Integer)me->params.rawParams[3] * TILE_WIDTH);
                lua_setfield(L, -2, "height");
                lua_pushinteger(L, me->params.rawParams[4]);
                lua_setfield(L, -2, "flags");
                lua_pushboolean(L, (me->params.rawParams[4] & 0x8) != 0);
                lua_setfield(L, -2, "facing_right");
                lua_pushinteger(L, regionX);
                lua_setfield(L, -2, "region_x");
                lua_pushinteger(L, regionY);
                lua_setfield(L, -2, "region_y");
                lua_pushinteger(L, me->index);
                lua_setfield(L, -2, "map_id");
                lua_pushinteger(L, mapId);
                lua_setfield(L, -2, "region_entity_id");

                lua_createtable(L, PLACEMENT_PARAM_BYTES, 0);
                for (int k = 0; k < PLACEMENT_PARAM_BYTES; k++) {
                    lua_pushinteger(L, me->params.signedParams[k]);
                    lua_rawseti(L, -2, k + 1);
                }
                lua_setfield(L, -2, "sdata");

                lua_createtable(L, PLACEMENT_PARAM_BYTES, 0);
                for (int k = 0; k < PLACEMENT_PARAM_BYTES; k++) {
                    lua_pushinteger(L, me->params.rawParams[k]);
                    lua_rawseti(L, -2, k + 1);
                }
                lua_setfield(L, -2, "udata");
            } else if (dataTableRef != LUA_NOREF) {
                lua_rawgeti(L, LUA_REGISTRYINDEX, dataTableRef);
            } else {
                lua_newtable(L);
            }
            ModLua_PCall(def->ownerMod, 2, 0, "enemy.on_spawn");
        }
    }

    if (me != NULL) {
        MARK_PLACEMENT_SPAWNED(me);
    }

    if (outHandle != NULL) {
        *outHandle = e->handle;
    }
    return t;
}

/* ---- Projectiles (sa3.projectiles.spawn) ---- */

static int Proj_SetAnim(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "projectile:set_anim");
    LuaProjectile *p = CheckProj(L, 1);
    const char *animName = luaL_checkstring(L, 2);
    u16 variant = (u16)luaL_optinteger(L, 3, 0);
    bool32 reset = lua_isnoneornil(L, 4) ? TRUE : (lua_toboolean(L, 4) != 0);

    int animId = SpriteStore_FindAnim(animName);
    if (animId < 0) {
        return luaL_error(L, "projectile:set_anim: unknown animation '%s'", animName);
    }

    p->s.animId = (AnimIndex)animId;
    p->s.variant = variant;
    if (reset) {
        p->s.lastVariantId = -1;
        p->s.scriptPos = 0;
        p->s.qFrameTimer = 0;
    }
    return 0;
}

static int Proj_ProbeFloor(lua_State *L)
{
    LuaProjectile *p = CheckProj(L, 1);
    s32 dx = (s32)luaL_optinteger(L, 2, 0);
    s32 dy = (s32)luaL_optinteger(L, 3, 0);
    s32 layer = (s32)luaL_optinteger(L, 4, 1);
    s32 wx = WORLD_FROM_REGION_PX(I(p->qPos.x), p->region[0]) + dx;
    s32 wy = WORLD_FROM_REGION_PX(I(p->qPos.y), p->region[1]) + dy;
    u8 rot = 0;
    s8 dist = (s8)Terrain_MeasureTileDistanceAngle(wy, wx, layer, 8, &rot, Terrain_ProbeTileAngleAlongY);
    lua_pushinteger(L, dist);
    lua_pushinteger(L, rot);
    return 2;
}

static int Proj_SetHitbox(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "projectile:set_hitbox");
    LuaProjectile *p = CheckProj(L, 1);
    int slot = (int)luaL_checkinteger(L, 2);
    if (slot < 0 || slot > 1) {
        return luaL_error(L, "projectile:set_hitbox: slot must be 0 or 1");
    }
    if (lua_isnoneornil(L, 3)) {
        memset(&p->s.hitboxSlots[slot], 0, sizeof(p->s.hitboxSlots[slot]));
        p->s.hitboxSlots[slot].index = HITBOX_SLOT_EMPTY;
        return 0;
    }
    p->s.hitboxSlots[slot].index = (s8)slot;
    p->s.hitboxSlots[slot].bounds.xMin = (s16)luaL_checkinteger(L, 3);
    p->s.hitboxSlots[slot].bounds.yMin = (s16)luaL_checkinteger(L, 4);
    p->s.hitboxSlots[slot].bounds.xMax = (s16)luaL_checkinteger(L, 5);
    p->s.hitboxSlots[slot].bounds.yMax = (s16)luaL_checkinteger(L, 6);
    return 0;
}

static int Proj_CheckCamRange(lua_State *L)
{
    LuaProjectile *p = CheckProj(L, 1);
    s32 wx = WORLD_FROM_REGION_PX(I(p->qPos.x), p->region[0]);
    s32 wy = WORLD_FROM_REGION_PX(I(p->qPos.y), p->region[1]);
    lua_pushboolean(L, !Badnik_IsInActiveRange(wx, wy, p->s.x, p->s.y));
    return 1;
}

static int Proj_Destroy(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "projectile:destroy");
    LuaProjectile *p = CheckProj(L, 1);
    p->destroyPending = TRUE;
    return 0;
}

static int Proj_Index(lua_State *L)
{
    LuaProjProxy *pr = (LuaProjProxy *)luaL_checkudata(L, 1, MT_LUA_PROJ);
    const char *k = luaL_checkstring(L, 2);

    if (strcmp(k, "alive") == 0) {
        LuaProjectile *p = ResolveProj(pr->handle);
        lua_pushboolean(L, p != NULL && !p->destroyPending);
        return 1;
    }

    LuaProjectile *p = ResolveProj(pr->handle);
    if (p == NULL) {
        return luaL_error(L, "projectile instance is no longer active");
    }

    if (strcmp(k, "destroy") == 0)         { lua_pushcfunction(L, Proj_Destroy); return 1; }
    if (strcmp(k, "set_anim") == 0)        { lua_pushcfunction(L, Proj_SetAnim); return 1; }
    if (strcmp(k, "probe_floor") == 0)     { lua_pushcfunction(L, Proj_ProbeFloor); return 1; }
    if (strcmp(k, "set_hitbox") == 0)      { lua_pushcfunction(L, Proj_SetHitbox); return 1; }
    if (strcmp(k, "check_cam_range") == 0) { lua_pushcfunction(L, Proj_CheckCamRange); return 1; }
    if (strcmp(k, "x") == 0)               { lua_pushnumber(L, (double)ProjWorldQX(p) / 256.0); return 1; }
    if (strcmp(k, "y") == 0)               { lua_pushnumber(L, (double)ProjWorldQY(p) / 256.0); return 1; }
    if (strcmp(k, "qx") == 0)              { lua_pushinteger(L, ProjWorldQX(p)); return 1; }
    if (strcmp(k, "qy") == 0)              { lua_pushinteger(L, ProjWorldQY(p)); return 1; }
    if (strcmp(k, "vx") == 0)              { lua_pushnumber(L, (double)p->qVelX / 256.0); return 1; }
    if (strcmp(k, "vy") == 0)              { lua_pushnumber(L, (double)p->qVelY / 256.0); return 1; }
    if (strcmp(k, "qvx") == 0)             { lua_pushinteger(L, p->qVelX); return 1; }
    if (strcmp(k, "qvy") == 0)             { lua_pushinteger(L, p->qVelY); return 1; }
    if (strcmp(k, "gravity") == 0)         { lua_pushnumber(L, (double)p->qGravity / 256.0); return 1; }
    if (strcmp(k, "qgravity") == 0)        { lua_pushinteger(L, p->qGravity); return 1; }
    if (strcmp(k, "age") == 0)             { lua_pushinteger(L, p->age); return 1; }
    if (strcmp(k, "flip_x") == 0)          { lua_pushboolean(L, (p->s.frameFlags & FRAME_BIT_MASK_X_FLIP) != 0); return 1; }
    if (strcmp(k, "flip_y") == 0)          { lua_pushboolean(L, (p->s.frameFlags & FRAME_BIT_MASK_Y_FLIP) != 0); return 1; }
    if (strcmp(k, "variant") == 0)         { lua_pushinteger(L, p->s.variant); return 1; }
    if (strcmp(k, "anim_speed") == 0)      { lua_pushnumber(L, (double)p->s.playbackRate / 16.0); return 1; }
    if (strcmp(k, "anim_ended") == 0)      { lua_pushboolean(L, p->lastAnimResult == ANIM_STEP_FINISHED); return 1; }
    if (strcmp(k, "oam_order") == 0)       { lua_pushinteger(L, p->s.oamOrderBits >> 6); return 1; }
    if (strcmp(k, "priority") == 0)        { lua_pushinteger(L, (p->s.frameFlags & FRAME_BIT_MASK_PRIORITY) >> 12); return 1; }
    if (strcmp(k, "visible") == 0)         { lua_pushboolean(L, p->visible); return 1; }
    if (strcmp(k, "hurt_players") == 0)    { lua_pushboolean(L, p->hurtPlayers); return 1; }
    if (strcmp(k, "destroy_on_hit") == 0)  { lua_pushboolean(L, p->destroyOnHit); return 1; }
    if (strcmp(k, "destroy_offscreen") == 0){ lua_pushboolean(L, p->destroyOffscreen); return 1; }
    if (strcmp(k, "pause_on_stage_pause") == 0){ lua_pushboolean(L, p->pauseOnStagePause); return 1; }
    if (strcmp(k, "sprite_offset_x") == 0) { lua_pushinteger(L, p->spriteOffsetX); return 1; }
    if (strcmp(k, "sprite_offset_y") == 0) { lua_pushinteger(L, p->spriteOffsetY); return 1; }
    if (strcmp(k, "rotation") == 0)        { lua_pushinteger(L, p->tf.rotation); return 1; }
    if (strcmp(k, "rot_scale") == 0)       { lua_pushboolean(L, p->useTransform); return 1; }
    if (strcmp(k, "rot_scale_slot") == 0)  { lua_pushinteger(L, p->rotScaleSlot); return 1; }
    if (strcmp(k, "rot_scale_double") == 0){ lua_pushboolean(L, p->rotScaleDouble); return 1; }
    if (strcmp(k, "stage_paused") == 0) {
        lua_pushboolean(L, gStageData.stageState == STAGE_STATE_INTRO || gStageData.stageState == STAGE_STATE_WAIT_START || gStageData.stageState == STAGE_STATE_FROZEN);
        return 1;
    }

    if (p->stateRef != LUA_NOREF) {
        lua_rawgeti(L, LUA_REGISTRYINDEX, p->stateRef);
        lua_pushvalue(L, 2);
        lua_rawget(L, -2);
        return 1;
    }
    lua_pushnil(L);
    return 1;
}

static int Proj_NewIndex(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "projectile write");
    LuaProjectile *p = CheckProj(L, 1);
    const char *k = luaL_checkstring(L, 2);

    if (strcmp(k, "x") == 0) {
        p->qPos.x = (s32)llround(luaL_checknumber(L, 3) * 256.0) - Q((s32)p->region[0] * STAGE_REGION_PX);
        return 0;
    }
    if (strcmp(k, "y") == 0) {
        p->qPos.y = (s32)llround(luaL_checknumber(L, 3) * 256.0) - Q((s32)p->region[1] * STAGE_REGION_PX);
        return 0;
    }
    if (strcmp(k, "qx") == 0) {
        p->qPos.x = (s32)luaL_checkinteger(L, 3) - Q((s32)p->region[0] * STAGE_REGION_PX);
        return 0;
    }
    if (strcmp(k, "qy") == 0) {
        p->qPos.y = (s32)luaL_checkinteger(L, 3) - Q((s32)p->region[1] * STAGE_REGION_PX);
        return 0;
    }
    if (strcmp(k, "vx") == 0)       { p->qVelX = (s32)llround(luaL_checknumber(L, 3) * 256.0); return 0; }
    if (strcmp(k, "vy") == 0)       { p->qVelY = (s32)llround(luaL_checknumber(L, 3) * 256.0); return 0; }
    if (strcmp(k, "qvx") == 0)      { p->qVelX = (s32)luaL_checkinteger(L, 3); return 0; }
    if (strcmp(k, "qvy") == 0)      { p->qVelY = (s32)luaL_checkinteger(L, 3); return 0; }
    if (strcmp(k, "gravity") == 0)  { p->qGravity = (s32)llround(luaL_checknumber(L, 3) * 256.0); return 0; }
    if (strcmp(k, "qgravity") == 0) { p->qGravity = (s32)luaL_checkinteger(L, 3); return 0; }
    if (strcmp(k, "variant") == 0)  { p->s.variant = (u16)luaL_checkinteger(L, 3); return 0; }
    if (strcmp(k, "anim_speed") == 0) {
        p->s.playbackRate = ClampAnimSpeedQ4(luaL_checknumber(L, 3));
        return 0;
    }
    if (strcmp(k, "oam_order") == 0) {
        p->s.oamOrderBits = SPRITE_OAM_ORDER_BITS((u16)luaL_checkinteger(L, 3));
        return 0;
    }
    if (strcmp(k, "priority") == 0) {
        u32 pri = ((u32)luaL_checkinteger(L, 3)) & 3u;
        p->s.frameFlags = (p->s.frameFlags & ~FRAME_BIT_MASK_PRIORITY) | FRAME_BIT_FIELD(PRIORITY, pri);
        return 0;
    }
    if (strcmp(k, "visible") == 0)              { p->visible = lua_toboolean(L, 3) ? TRUE : FALSE; return 0; }
    if (strcmp(k, "hurt_players") == 0)         { p->hurtPlayers = lua_toboolean(L, 3) ? TRUE : FALSE; return 0; }
    if (strcmp(k, "destroy_on_hit") == 0)       { p->destroyOnHit = lua_toboolean(L, 3) ? TRUE : FALSE; return 0; }
    if (strcmp(k, "destroy_offscreen") == 0)    { p->destroyOffscreen = lua_toboolean(L, 3) ? TRUE : FALSE; return 0; }
    if (strcmp(k, "pause_on_stage_pause") == 0) { p->pauseOnStagePause = lua_toboolean(L, 3) ? TRUE : FALSE; return 0; }
    if (strcmp(k, "sprite_offset_x") == 0)      { p->spriteOffsetX = (s16)luaL_checkinteger(L, 3); return 0; }
    if (strcmp(k, "sprite_offset_y") == 0)      { p->spriteOffsetY = (s16)luaL_checkinteger(L, 3); return 0; }
    if (strcmp(k, "rotation") == 0)             { p->tf.rotation = (s16)luaL_checkinteger(L, 3); return 0; }
    if (strcmp(k, "rot_scale") == 0)            { p->useTransform = lua_toboolean(L, 3) ? TRUE : FALSE; return 0; }
    if (strcmp(k, "rot_scale_slot") == 0)       { p->rotScaleSlot = (u8)luaL_checkinteger(L, 3); return 0; }
    if (strcmp(k, "rot_scale_double") == 0)     { p->rotScaleDouble = lua_toboolean(L, 3) ? TRUE : FALSE; return 0; }
    if (strcmp(k, "flip_x") == 0) {
        if (lua_toboolean(L, 3)) p->s.frameFlags |= FRAME_BIT_MASK_X_FLIP;
        else p->s.frameFlags &= ~FRAME_BIT_MASK_X_FLIP;
        return 0;
    }
    if (strcmp(k, "flip_y") == 0) {
        if (lua_toboolean(L, 3)) p->s.frameFlags |= FRAME_BIT_MASK_Y_FLIP;
        else p->s.frameFlags &= ~FRAME_BIT_MASK_Y_FLIP;
        return 0;
    }

    if (p->stateRef != LUA_NOREF) {
        lua_rawgeti(L, LUA_REGISTRYINDEX, p->stateRef);
        lua_pushvalue(L, 2);
        lua_pushvalue(L, 3);
        lua_rawset(L, -3);
        lua_pop(L, 1);
    }
    return 0;
}

static void Task_LuaProjectile(void)
{
    LuaProjectile *proj = TASK_PAYLOAD(gRunningTask);
    lua_State *L = ModLua_State();

    if (proj->destroyPending) {
        Tasks_Kill(gRunningTask);
        return;
    }

    /* Integrate velocity & gravity */
    bool32 stagePaused = (gStageData.stageState == STAGE_STATE_INTRO || gStageData.stageState == STAGE_STATE_WAIT_START || gStageData.stageState == STAGE_STATE_FROZEN);
    if (!proj->pauseOnStagePause || !stagePaused) {
        proj->qVelY += proj->qGravity;
        proj->qPos.x += proj->qVelX;
        proj->qPos.y += proj->qVelY;
        proj->age++;
    }

    /* Optional Lua update */
    if (L != NULL && proj->onUpdateRef != LUA_NOREF) {
        lua_rawgeti(L, LUA_REGISTRYINDEX, proj->onUpdateRef);
        PushProjProxy(L, proj->handle);
        ModLua_PCall(proj->ownerMod, 1, 0, "projectile.on_update");
        if (proj->destroyPending) {
            Tasks_Kill(gRunningTask);
            return;
        }
    }

    /* Update & draw sprite */
    s32 worldX = WORLD_FROM_REGION_PX(I(proj->qPos.x), proj->region[0]);
    s32 worldY = WORLD_FROM_REGION_PX(I(proj->qPos.y), proj->region[1]);
    s32 screenX = worldX - gCameraState.x;
    s32 screenY = worldY - gCameraState.y;

    proj->s.x = (s16)(screenX + proj->spriteOffsetX);
    proj->s.y = (s16)(screenY + proj->spriteOffsetY);
    ApplySpriteTransformIfEnabled(&proj->s, &proj->tf, proj->useTransform, proj->rotScaleSlot, proj->rotScaleDouble);
    proj->lastAnimResult = SpriteAnim_Step(&proj->s);
    if (proj->visible) {
        SpriteDraw_Emit(&proj->s);
    }

    /* Player hazard check */
    if (proj->hurtPlayers) {
        u8 numPlayers = PLAY_MODE_IS_LINKED(ACTIVE_PLAY_MODE) ? (u8)ARRAY_COUNT(gPlayers) : (u8)SOLO_TEAM_SIZE;
        for (u8 i = 0; i < numPlayers; i++) {
            PlayerActor *pl = PLAY_MODE_IS_LINKED(ACTIVE_PLAY_MODE) ? &gPlayers[i] : Badnik_GetPlayer(i);
            if (pl == NULL || EntitiesManager_IsPlayerOutOfLocalPlay(pl)) {
                continue;
            }
            if (Player_HitboxOverlapsSprite(&proj->s, worldX, worldY, 1, pl, 0)) {
                bool32 handled = FALSE;
                if (L != NULL && proj->onHitRef != LUA_NOREF) {
                    lua_rawgeti(L, LUA_REGISTRYINDEX, proj->onHitRef);
                    PushProjProxy(L, proj->handle);
                    ModLuaApi_PushPlayer(L, pl);
                    if (ModLua_PCall(proj->ownerMod, 2, 1, "projectile.on_hit")) {
                        handled = lua_toboolean(L, -1) ? TRUE : FALSE;
                        lua_pop(L, 1);
                    }
                }
                if (!handled && pl->starPowerFrames == 0) {
                    Player_HurtOnSpriteHitbox(&proj->s, worldX, worldY, 1, pl);
                }
                if (proj->destroyOnHit || proj->destroyPending) {
                    Tasks_Kill(gRunningTask);
                    return;
                }
                break;
            }
        }
    }

    /* Lifetime & offscreen culling (uses port's DISPLAY_WIDTH / DISPLAY_HEIGHT per Rule 14) */
    if (proj->lifetime > 0 && proj->age >= proj->lifetime) {
        Tasks_Kill(gRunningTask);
        return;
    }
    if (proj->destroyOffscreen) {
        if (screenX < 0 || screenX > DISPLAY_WIDTH || screenY < 0 || screenY > DISPLAY_HEIGHT) {
            Tasks_Kill(gRunningTask);
            return;
        }
    }
}

static void TaskDestructor_LuaProjectile(struct TaskNode *t)
{
    LuaProjectile *proj = TASK_PAYLOAD(t);
    lua_State *L = ModLua_State();

    if (!proj->despawnCalled && L != NULL && proj->onDespawnRef != LUA_NOREF) {
        proj->despawnCalled = TRUE;
        lua_rawgeti(L, LUA_REGISTRYINDEX, proj->onDespawnRef);
        PushProjProxy(L, proj->handle);
        ModLua_PCall(proj->ownerMod, 1, 0, "projectile.on_despawn");
    }

    UnrefIfSet(L, &proj->stateRef);
    UnrefIfSet(L, &proj->onUpdateRef);
    UnrefIfSet(L, &proj->onHitRef);
    UnrefIfSet(L, &proj->onDespawnRef);

    if (sLiveProjsReady && proj->handle != GROW_HANDLE_NONE) {
        GrowList_ReleaseHandle(&sLiveProjs, proj->handle);
        proj->handle = GROW_HANDLE_NONE;
    }
}

static int Sa3Projectiles_Spawn(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.projectiles.spawn");
    luaL_checktype(L, 1, LUA_TTABLE);
    EnsureStorage();

    /* Required: anim */
    lua_getfield(L, 1, "anim");
    const char *animName = luaL_checkstring(L, -1);
    int animId = SpriteStore_FindAnim(animName);
    lua_pop(L, 1);
    if (animId < 0) {
        return luaL_error(L, "sa3.projectiles.spawn: unknown animation '%s'", animName);
    }

    /* World position */
    s32 qWorldX = 0, qWorldY = 0;
    lua_getfield(L, 1, "qx");
    if (lua_isinteger(L, -1)) {
        qWorldX = (s32)lua_tointeger(L, -1);
    } else {
        lua_pop(L, 1);
        lua_getfield(L, 1, "x");
        qWorldX = (s32)llround(luaL_checknumber(L, -1) * 256.0);
    }
    lua_pop(L, 1);

    lua_getfield(L, 1, "qy");
    if (lua_isinteger(L, -1)) {
        qWorldY = (s32)lua_tointeger(L, -1);
    } else {
        lua_pop(L, 1);
        lua_getfield(L, 1, "y");
        qWorldY = (s32)llround(luaL_checknumber(L, -1) * 256.0);
    }
    lua_pop(L, 1);

    /* Velocity: either (angle, speed) or (vx/qvx, vy/qvy) */
    s32 qVelX = 0, qVelY = 0;
    lua_getfield(L, 1, "angle");
    if (!lua_isnil(L, -1)) {
        u16 theta = (u16)luaL_checkinteger(L, -1);
        lua_pop(L, 1);
        lua_getfield(L, 1, "speed");
        double speed = luaL_optnumber(L, -1, 2.0);
        lua_pop(L, 1);
        u16 idx = (u16)(((theta >> 2) & 0xFF) * 4);
        qVelX = (s32)llround((double)COS_AS_Q8(idx) * speed);
        qVelY = (s32)llround((double)SIN_AS_Q8(idx) * speed);
    } else {
        lua_pop(L, 1);
        lua_getfield(L, 1, "qvx");
        if (lua_isinteger(L, -1)) {
            qVelX = (s32)lua_tointeger(L, -1);
        } else {
            lua_pop(L, 1);
            lua_getfield(L, 1, "vx");
            qVelX = lua_isnumber(L, -1) ? (s32)llround(lua_tonumber(L, -1) * 256.0) : 0;
        }
        lua_pop(L, 1);

        lua_getfield(L, 1, "qvy");
        if (lua_isinteger(L, -1)) {
            qVelY = (s32)lua_tointeger(L, -1);
        } else {
            lua_pop(L, 1);
            lua_getfield(L, 1, "vy");
            qVelY = lua_isnumber(L, -1) ? (s32)llround(lua_tonumber(L, -1) * 256.0) : 0;
        }
        lua_pop(L, 1);
    }

    lua_getfield(L, 1, "gravity");
    s32 qGravity = lua_isnumber(L, -1) ? (s32)llround(lua_tonumber(L, -1) * 256.0) : 0;
    lua_pop(L, 1);

    lua_getfield(L, 1, "variant");
    u16 variant = (u16)luaL_optinteger(L, -1, 0);
    lua_pop(L, 1);

    lua_getfield(L, 1, "oam_order");
    u8 oamOrder = (u8)luaL_optinteger(L, -1, 19);
    lua_pop(L, 1);

    lua_getfield(L, 1, "priority");
    u8 priority = (u8)(luaL_optinteger(L, -1, 1) & 3);
    lua_pop(L, 1);

    lua_getfield(L, 1, "lifetime");
    s32 lifetime = (s32)luaL_optinteger(L, -1, 0);
    lua_pop(L, 1);

    bool8 flipX = ReadOptBool(L, 1, "flip_x", FALSE);
    bool8 flipY = ReadOptBool(L, 1, "flip_y", FALSE);
    bool8 hurtPlayers = ReadOptBool(L, 1, "hurt_players", TRUE);
    bool8 destroyOnHit = ReadOptBool(L, 1, "destroy_on_hit", FALSE);
    bool8 destroyOffscreen = ReadOptBool(L, 1, "destroy_offscreen", TRUE);
    bool8 pauseOnStagePause = ReadOptBool(L, 1, "pause_on_stage_pause", FALSE);
    bool8 useTransform = ReadOptBool(L, 1, "rot_scale", FALSE);
    bool8 rotScaleDouble = ReadOptBool(L, 1, "rot_scale_double", TRUE);

    lua_getfield(L, 1, "rotation");
    s16 rotation = 0;
    if (!lua_isnil(L, -1)) {
        rotation = (s16)luaL_checkinteger(L, -1);
        useTransform = TRUE;
    }
    lua_pop(L, 1);

    lua_getfield(L, 1, "rot_scale_slot");
    u8 rotScaleSlot = (u8)luaL_optinteger(L, -1, 10);
    lua_pop(L, 1);

    lua_getfield(L, 1, "anim_speed");
    double animSpeed = luaL_optnumber(L, -1, 1.0);
    lua_pop(L, 1);

    lua_getfield(L, 1, "sprite_offset_x");
    s16 spriteOffsetX = (s16)luaL_optinteger(L, -1, 0);
    lua_pop(L, 1);

    lua_getfield(L, 1, "sprite_offset_y");
    s16 spriteOffsetY = (s16)luaL_optinteger(L, -1, 0);
    lua_pop(L, 1);

    char err[128];
    bool32 ok = TRUE;
    int onUpdateRef = RefOptionalFunc(L, 1, "on_update", err, sizeof(err), &ok);
    int onHitRef = ok ? RefOptionalFunc(L, 1, "on_hit", err, sizeof(err), &ok) : LUA_NOREF;
    int onDespawnRef = ok ? RefOptionalFunc(L, 1, "on_despawn", err, sizeof(err), &ok) : LUA_NOREF;
    if (!ok) {
        UnrefIfSet(L, &onUpdateRef);
        UnrefIfSet(L, &onHitRef);
        UnrefIfSet(L, &onDespawnRef);
        return luaL_error(L, "sa3.projectiles.spawn: %s", err);
    }

    struct TaskNode *t = Tasks_Spawn(Task_LuaProjectile, sizeof(LuaProjectile), 0x4040, 0, TaskDestructor_LuaProjectile);
    if (t == NULL) {
        UnrefIfSet(L, &onUpdateRef);
        UnrefIfSet(L, &onHitRef);
        UnrefIfSet(L, &onDespawnRef);
        lua_pushnil(L);
        return 1;
    }

    LuaProjectile *proj = TASK_PAYLOAD(t);
    memset(proj, 0, sizeof(*proj));
    proj->task = t;
    proj->ownerMod = ModLua_CurrentMod();
    proj->stateRef = LUA_NOREF;
    proj->onUpdateRef = onUpdateRef;
    proj->onHitRef = onHitRef;
    proj->onDespawnRef = onDespawnRef;
    proj->region[0] = 0;
    proj->region[1] = 0;
    proj->qPos.x = qWorldX;
    proj->qPos.y = qWorldY;
    proj->qVelX = qVelX;
    proj->qVelY = qVelY;
    proj->qGravity = qGravity;
    proj->lifetime = lifetime;
    proj->hurtPlayers = hurtPlayers;
    proj->destroyOnHit = destroyOnHit;
    proj->destroyOffscreen = destroyOffscreen;
    proj->pauseOnStagePause = pauseOnStagePause;
    proj->spriteOffsetX = spriteOffsetX;
    proj->spriteOffsetY = spriteOffsetY;
    proj->useTransform = useTransform;
    proj->rotScaleSlot = rotScaleSlot;
    proj->rotScaleDouble = rotScaleDouble;
    proj->tf.rotation = rotation;
    proj->tf.qScaleX = Q(1);
    proj->tf.qScaleY = Q(1);
    proj->visible = TRUE;

    void *slotMem = NULL;
    proj->handle = GrowList_AddHandle(&sLiveProjs, &slotMem, NULL, 0);
    if (proj->handle == GROW_HANDLE_NONE) {
        Tasks_Kill(t);
        lua_pushnil(L);
        return 1;
    }
    ((LuaProjSlot *)slotMem)->ptr = proj;

    lua_newtable(L);
    proj->stateRef = luaL_ref(L, LUA_REGISTRYINDEX);

    SpriteInstance *s = &proj->s;
    s->animId = (AnimIndex)animId;
    s->variant = variant;
    s->lastVariantId = -1;
    s->x = (s16)(I(qWorldX) - gCameraState.x + spriteOffsetX);
    s->y = (s16)(I(qWorldY) - gCameraState.y + spriteOffsetY);
    s->oamOrderBits = SPRITE_OAM_ORDER_BITS(oamOrder);
    s->scriptPos = 0;
    s->qFrameTimer = 0;
    s->playbackRate = ClampAnimSpeedQ4(animSpeed);
    s->frameFlags = FRAME_BIT_FIELD(PRIORITY, priority);
    if (flipX) s->frameFlags |= FRAME_BIT_MASK_X_FLIP;
    if (flipY) s->frameFlags |= FRAME_BIT_MASK_Y_FLIP;
    s->hitboxSlots[0].index = HITBOX_SLOT_EMPTY;
    for (int hi = 0; hi < 15; hi++) {
        proj->extraHitboxes[hi].index = HITBOX_SLOT_EMPTY;
    }
    ApplySpriteTransformIfEnabled(s, &proj->tf, proj->useTransform, proj->rotScaleSlot, proj->rotScaleDouble);
    SpriteAnim_Step(s);

    PushProjProxy(L, proj->handle);
    return 1;
}

/* ---- sa3.enemies.spawn ---- */

static int Sa3Enemies_Spawn(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.enemies.spawn");
    const char *id = luaL_checkstring(L, 1);
    double x = luaL_checknumber(L, 2);
    double y = luaL_checknumber(L, 3);
    int dataRef = LUA_NOREF;
    if (!lua_isnoneornil(L, 4)) {
        luaL_checktype(L, 4, LUA_TTABLE);
        lua_pushvalue(L, 4);
        dataRef = luaL_ref(L, LUA_REGISTRYINDEX);
    }

    s32 qWorldX = (s32)llround(x * 256.0);
    s32 qWorldY = (s32)llround(y * 256.0);
    GrowHandle h = GROW_HANDLE_NONE;
    SpawnEnemyInternal(id, NULL, 0, 0, 0, qWorldX, qWorldY, dataRef, &h);
    UnrefIfSet(L, &dataRef);

    PushEnemyProxy(L, h);
    return 1;
}

/* ---- sa3.players.nearest & sa3.players.list ---- */

static int Sa3Players_Nearest(lua_State *L)
{
    double x = luaL_checknumber(L, 1);
    double y = luaL_checknumber(L, 2);
    bool32 includeDead = lua_toboolean(L, 3) ? TRUE : FALSE;

    PlayerActor *best = NULL;
    double bestDistSq = 0.0;
    double bestDx = 0.0;
    double bestDy = 0.0;

    u8 numPlayers = PLAY_MODE_IS_LINKED(ACTIVE_PLAY_MODE) ? (u8)ARRAY_COUNT(gPlayers) : (u8)SOLO_TEAM_SIZE;
    for (u8 i = 0; i < numPlayers; i++) {
        PlayerActor *p = PLAY_MODE_IS_LINKED(ACTIVE_PLAY_MODE) ? &gPlayers[i] : Badnik_GetPlayer(i);
        if (p == NULL) {
            continue;
        }
        if (!includeDead && (p->moveState & MOVE_FLAG_DEAD)) {
            continue;
        }
        double px = (double)p->qWorldX / 256.0;
        double py = (double)p->qWorldY / 256.0;
        double dx = px - x;
        double dy = py - y;
        double distSq = dx * dx + dy * dy;
        if (best == NULL || distSq < bestDistSq) {
            best = p;
            bestDistSq = distSq;
            bestDx = dx;
            bestDy = dy;
        }
    }

    if (best == NULL) {
        lua_pushnil(L);
        return 1;
    }

    ModLuaApi_PushPlayer(L, best);
    lua_pushnumber(L, sqrt(bestDistSq));
    lua_pushnumber(L, bestDx);
    lua_pushnumber(L, bestDy);
    return 4;
}

static int Sa3Players_List(lua_State *L)
{
    bool32 includeDead = lua_toboolean(L, 1) ? TRUE : FALSE;
    lua_newtable(L);
    int outIdx = 1;

    u8 numPlayers = PLAY_MODE_IS_LINKED(ACTIVE_PLAY_MODE) ? (u8)ARRAY_COUNT(gPlayers) : (u8)SOLO_TEAM_SIZE;
    for (u8 i = 0; i < numPlayers; i++) {
        PlayerActor *p = PLAY_MODE_IS_LINKED(ACTIVE_PLAY_MODE) ? &gPlayers[i] : Badnik_GetPlayer(i);
        if (p == NULL) {
            continue;
        }
        if (!includeDead && (p->moveState & MOVE_FLAG_DEAD)) {
            continue;
        }
        ModLuaApi_PushPlayer(L, p);
        lua_rawseti(L, -2, outIdx++);
    }
    return 1;
}

/* ---- Public C API ---- */

static int Enemy_Eq(lua_State *L)
{
    LuaEnemyProxy *a = (LuaEnemyProxy *)luaL_testudata(L, 1, MT_LUA_ENEMY);
    LuaEnemyProxy *b = (LuaEnemyProxy *)luaL_testudata(L, 2, MT_LUA_ENEMY);
    lua_pushboolean(L, (a != NULL && b != NULL && a->handle == b->handle) ? 1 : 0);
    return 1;
}

static int Proj_Eq(lua_State *L)
{
    LuaProjProxy *a = (LuaProjProxy *)luaL_testudata(L, 1, MT_LUA_PROJ);
    LuaProjProxy *b = (LuaProjProxy *)luaL_testudata(L, 2, MT_LUA_PROJ);
    lua_pushboolean(L, (a != NULL && b != NULL && a->handle == b->handle) ? 1 : 0);
    return 1;
}

void ModEnemies_Install(lua_State *L)
{
    EnsureStorage();

    /* Metatable: sa3.enemy */
    luaL_newmetatable(L, MT_LUA_ENEMY);
    lua_pushcfunction(L, Enemy_Index);
    lua_setfield(L, -2, "__index");
    lua_pushcfunction(L, Enemy_NewIndex);
    lua_setfield(L, -2, "__newindex");
    lua_pushcfunction(L, Enemy_Eq);
    lua_setfield(L, -2, "__eq");
    lua_pushboolean(L, 0);
    lua_setfield(L, -2, "__metatable");
    lua_pop(L, 1);

    /* Metatable: sa3.projectile */
    luaL_newmetatable(L, MT_LUA_PROJ);
    lua_pushcfunction(L, Proj_Index);
    lua_setfield(L, -2, "__index");
    lua_pushcfunction(L, Proj_NewIndex);
    lua_setfield(L, -2, "__newindex");
    lua_pushcfunction(L, Proj_Eq);
    lua_setfield(L, -2, "__eq");
    lua_pushboolean(L, 0);
    lua_setfield(L, -2, "__metatable");
    lua_pop(L, 1);

    /* sa3.enemies (7 Rule 13 verbs + spawn) */
    lua_newtable(L);
    Content_InstallVerbs(L, -1, &gContentEnemies);
    lua_pushcfunction(L, Sa3Enemies_Spawn);
    lua_setfield(L, -2, "spawn");
    lua_setfield(L, -2, "enemies");

    /* sa3.projectiles (spawn) */
    lua_newtable(L);
    lua_pushcfunction(L, Sa3Projectiles_Spawn);
    lua_setfield(L, -2, "spawn");
    lua_setfield(L, -2, "projectiles");

    /* sa3.players (merge if already created by another module) */
    lua_getfield(L, -1, "players");
    if (!lua_istable(L, -1)) {
        lua_pop(L, 1);
        lua_newtable(L);
        lua_pushvalue(L, -1);
        lua_setfield(L, -3, "players");
    }
    lua_pushcfunction(L, Sa3Players_Nearest);
    lua_setfield(L, -2, "nearest");
    lua_pushcfunction(L, Sa3Players_List);
    lua_setfield(L, -2, "list");
    lua_pop(L, 1);
}

void ModEnemies_Reset(void)
{
    lua_State *L = ModLua_State();
    if (sEnemiesReady) {
        for (u32 i = 0; i < sEnemies.count; i++) {
            LuaEnemyDef *d = ENEMY_DEF(i);
            if (d->used) {
                FreeEnemyDefRefs(L, d);
            }
        }
        GrowList_Clear(&sEnemies);
        NameIndex_Clear(&sEnemyIndex);
    }
    if (sLiveEnemiesReady) {
        GrowList_Clear(&sLiveEnemies);
    }
    if (sLiveProjsReady) {
        GrowList_Clear(&sLiveProjs);
    }
}

bool32 ModEnemies_Has(const char *id)
{
    if (id == NULL || id[0] == '\0') {
        return FALSE;
    }
    if (Content_IsDisabled(&gContentEnemies, id)) {
        return FALSE;
    }
    return FindEnemyDef(id) >= 0;
}

struct TaskNode *ModEnemies_Spawn(const char *id, EntityPlacement *me, u16 regionX, u16 regionY, u8 mapId)
{
    if (me == NULL) {
        return NULL;
    }
    s32 qLocalX = Q((s32)me->x * TILE_WIDTH);
    s32 qLocalY = Q((s32)me->y * TILE_WIDTH);
    return SpawnEnemyInternal(id, me, regionX, regionY, mapId, qLocalX, qLocalY, LUA_NOREF, NULL);
}

struct TaskNode *ModEnemies_SpawnAt(const char *id, s32 qWorldX, s32 qWorldY, int dataTableRef)
{
    return SpawnEnemyInternal(id, NULL, 0, 0, 0, qWorldX, qWorldY, dataTableRef, NULL);
}

u32 ModEnemies_ActiveCount(void)
{
    return sLiveEnemiesReady ? GrowList_LiveCount(&sLiveEnemies) : 0u;
}
