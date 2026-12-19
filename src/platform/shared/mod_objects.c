#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "global.h"
#include "core.h"
#include "flags.h"
#include "sprite.h"
#include "task.h"
#include "trig.h"
#include "stage_entry.h"
#include "palette_filter.h"
#include "mp_link_sync.h"
#include "constants/move_states.h"
#include "constants/songs.h"
#include "lib/m4a/m4a.h"
#include "game/bosses.h"
#include "game/game.h"
#include "game/game_over.h"
#include "game/interactables/bonus_game_ui.h"
#include "game/notification_text.h"
#include "game/sa3/multiplayer/singlepak/chao.h"
#include "game/sa3/stage/stage.h"
#include "game/shared/entities_manager.h"
#include "game/shared/stage/camera.h"
#include "game/shared/stage/entity.h"
#include "game/shared/stage/intro.h"
#include "game/shared/stage/music_manager.h"
#include "game/shared/stage/player.h"
#include "game/shared/stage/player_callbacks.h"
#include "game/shared/stage/terrain_collision.h"
#include "platform/shared/color_store.h"
#include "platform/shared/grow_list.h"
#include "platform/shared/misc_store.h"
#include "platform/shared/mod_bosses.h"
#include "platform/shared/mod_characters.h"
#include "platform/shared/mod_content.h"
#include "platform/shared/mod_events.h"
#include "platform/shared/mod_lua.h"
#include "platform/shared/mod_lua_audio.h"
#include "platform/shared/mod_objects.h"
#include "platform/shared/mod_player_states.h"
#include "platform/shared/mod_sprites.h"
#include "platform/shared/mod_stage_fx.h"
#include "platform/shared/sprite_store.h"
#include "platform/shared/video_config.h"
#include "mod_lua_content_internal.h"

#include "lauxlib.h"

/* Provided by mod_lua_api.c / game modules. */
extern struct PlayerActor *ModLuaApi_CheckPlayer(lua_State *L, int idx);
extern bool32 Badnik_IsHitByCheese(SpriteInstance *s);
extern void Player_OfferTarget(s32 qWorldX, s32 qWorldY);
extern void MpSync_QueueEntityRemovedEvent(s32 entityAddr);
extern void MpSync_QueueRegroupEvent(u32 camX, u32 camY);
extern void MpSync_QueueCoopSyncEvent(void);
extern void MpSync_QueueLivesSyncEvent(void);
extern u8 kBonusCapsuleDebrisLeftAnim[0x240];
extern u8 kBonusCapsuleDebrisLeftNodes[0x14C];
extern u8 kBonusCapsuleDebrisRightAnim[0x2D0];
extern u8 kBonusCapsuleDebrisRightNodes[0x14C];
extern u8 kBonusCapsuleDebrisTransform[4];

/* ============================== Constants & Types ============================== */

#define OBJECT_ID_MAX          256
#define MT_LUA_OBJECT_SELF     "sa3.LuaObject"
#define MT_OBJ_SPRITE          "sa3.ObjectSprite"
#define DEFAULT_OBJECT_PRIO    0x2100
#define LATE_UPDATE_PRIO_DELTA 0x1000
#define DEFAULT_CULL_MARGIN    128.0f

#define Q8_TO_F(q) ((double)(q) / 256.0)
#define F_TO_Q8(v) ((s32)lround((double)(v) * 256.0))

typedef struct LuaObjSprite {
    struct LuaObjSprite *next;
    GrowHandle handle;
    GrowHandle ownerHandle;
    SpriteInstance s;                  /* Heap-allocated so &spr->s is stable for PlayerActor::sprColliding */
    HitboxSlot extraHitboxes[15];  /* Immediately follows s.hitboxes[0] so s.hitboxes[0..15] is valid */
    f32 x;
    f32 y;
    f32 ox;
    f32 oy;
    f32 speed;
    f32 rotation;
    f32 scaleX;
    f32 scaleY;
    u16 rotationRaw;
    u16 anim;
    u16 colors;
    u16 look;
    u16 underwaterColors;
    u16 underwaterLook;
    u8 variant;
    u8 priority;
    u8 oamOrder;
    u8 palId;
    bool8 visible;
    bool8 worldSpace;
    bool8 flipH;
    bool8 flipV;
    bool8 mosaic;
    bool8 useRawRotation;
    bool8 autoUpdate;
    bool8 updatedThisFrame;
    bool8 displayedThisFrame;
    bool8 alive;
} LuaObjSprite;

typedef struct {
    LuaObjSprite *ptr;
} LuaObjSpriteSlot;

typedef struct {
    GrowHandle handle;
} LuaObjSpriteUd;

typedef struct {
    char id[OBJECT_ID_MAX];
    int ownerMod;
    int onSpawnRef;
    int onUpdateRef;
    int onLateUpdateRef;
    int onDrawRef;
    int onDespawnRef;
    int onEnemyDefeatedRef;
    f32 defaultCullMargin;
    u16 priority;
    bool8 defaultPersist;
    bool8 defaultAutoCull;
    bool8 hasExplicitAutoCull;
    bool8 used;
    bool8 disabled;
} LuaObjectDef;

typedef struct {
    GrowHandle handle;
    int defIdx;
    int ownerMod;
    int selfRef;    /* plain Lua `self` table */
    LuaObjSprite *spritesHead;
    LuaObjSprite *spritesTail;
    struct TaskNode *task;
    struct TaskNode *lateTask;
    struct EntityPlacement *me;
    u8 *meXSlot;    /* points to me->x for both EntityPlacement and EntityPlacementIndexed */
    u16 regionX;
    u16 regionY;
    u8 meX;
    u8 meY;
    u64 persistKey;
    f32 cullMargin;
    bool8 autoCull;
    bool8 restoreMeOnDespawn;
    bool8 despawning;
    bool8 destroyed;
} LuaObjectInst;

typedef struct {
    GrowHandle handle;
} LuaObjectTaskData;

/* ============================== Module State ============================== */

static GrowList sObjDefs;     /* LuaObjectDef (Kind A: frozen at play start) */
static NameIndex sObjDefIndex;
static GrowList sInstances;   /* LuaObjectInst (Kind C: generational GrowHandle) */
static GrowList sObjSprites;  /* LuaObjSpriteSlot (Kind C: generational GrowHandle) */
static bool8 sObjReady = FALSE;
static int sSa3TableRef = LUA_NOREF;
static int sPersistTableRef = LUA_NOREF;

#define OBJ_DEF_AT(i) GROW_LIST_AT(&sObjDefs, LuaObjectDef, (i))
#define OBJ_DEF_OK(i) ((i) >= 0 && (u32)(i) < sObjDefs.count && OBJ_DEF_AT(i)->used)

static const char *ObjDefNameOf(void *ud, u32 i)
{
    (void)ud;
    return (i < sObjDefs.count) ? OBJ_DEF_AT(i)->id : "";
}

static void FreezeObjDefs(void) { GrowList_Freeze(&sObjDefs); }
static void UnfreezeObjDefs(void) { sObjDefs.frozen = FALSE; }

static void EnsureObjects(void)
{
    if (sObjReady) {
        return;
    }
    sObjReady = TRUE;
    GrowList_Init(&sObjDefs, sizeof(LuaObjectDef), GROW_LIST_CEILING, "Lua objects");
    NameIndex_Init(&sObjDefIndex);
    GrowList_Init(&sInstances, sizeof(LuaObjectInst), GROW_LIST_CEILING, "Lua object instances");
    GrowList_Init(&sObjSprites, sizeof(LuaObjSpriteSlot), GROW_LIST_CEILING, "Lua object sprites");
    ModLimits_RegisterFreeze(FreezeObjDefs, UnfreezeObjDefs);
}

static int FindObjDef(const char *id)
{
    int idx;
    if (id == NULL || id[0] == '\0') {
        return -1;
    }
    EnsureObjects();
    idx = (int)NameIndex_Get(&sObjDefIndex, id, ObjDefNameOf, NULL);
    return OBJ_DEF_OK(idx) ? idx : -1;
}

static void UnrefObjDef(lua_State *L, LuaObjectDef *def)
{
    if (L == NULL || def == NULL) {
        return;
    }
    if (def->onSpawnRef != LUA_NOREF) luaL_unref(L, LUA_REGISTRYINDEX, def->onSpawnRef);
    if (def->onUpdateRef != LUA_NOREF) luaL_unref(L, LUA_REGISTRYINDEX, def->onUpdateRef);
    if (def->onLateUpdateRef != LUA_NOREF) luaL_unref(L, LUA_REGISTRYINDEX, def->onLateUpdateRef);
    if (def->onDrawRef != LUA_NOREF) luaL_unref(L, LUA_REGISTRYINDEX, def->onDrawRef);
    if (def->onDespawnRef != LUA_NOREF) luaL_unref(L, LUA_REGISTRYINDEX, def->onDespawnRef);
    if (def->onEnemyDefeatedRef != LUA_NOREF) luaL_unref(L, LUA_REGISTRYINDEX, def->onEnemyDefeatedRef);
    def->onSpawnRef = LUA_NOREF;
    def->onUpdateRef = LUA_NOREF;
    def->onLateUpdateRef = LUA_NOREF;
    def->onDrawRef = LUA_NOREF;
    def->onDespawnRef = LUA_NOREF;
    def->onEnemyDefeatedRef = LUA_NOREF;
}

static int RefOptFn(lua_State *L, int tblIdx, const char *field, char *err, size_t errSize, bool32 *ok)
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

/* ============================== Rule 13 ContentKind ============================== */

static bool32 ObjectsApply(lua_State *L, const char *id, int defIdx, ContentMode mode, const char *file, char *err, size_t errSize)
{
    int idx;
    LuaObjectDef *def;
    bool32 ok = TRUE;
    int onSpawn, onUpdate, onLateUpdate, onDraw, onDespawn, onEnemyDefeated;
    (void)mode;
    (void)file;

    EnsureObjects();

    if (id == NULL || id[0] == '\0' || strlen(id) >= OBJECT_ID_MAX) {
        snprintf(err, errSize, "invalid object id '%s'", id ? id : "");
        return FALSE;
    }
    if (!lua_istable(L, defIdx)) {
        snprintf(err, errSize, "object definition must be a table");
        return FALSE;
    }

    onSpawn = RefOptFn(L, defIdx, "on_spawn", err, errSize, &ok);
    onUpdate = ok ? RefOptFn(L, defIdx, "on_update", err, errSize, &ok) : LUA_NOREF;
    onLateUpdate = ok ? RefOptFn(L, defIdx, "on_late_update", err, errSize, &ok) : LUA_NOREF;
    onDraw = ok ? RefOptFn(L, defIdx, "on_draw", err, errSize, &ok) : LUA_NOREF;
    onDespawn = ok ? RefOptFn(L, defIdx, "on_despawn", err, errSize, &ok) : LUA_NOREF;
    onEnemyDefeated = ok ? RefOptFn(L, defIdx, "on_enemy_defeated", err, errSize, &ok) : LUA_NOREF;

    if (!ok) {
        if (onSpawn != LUA_NOREF) luaL_unref(L, LUA_REGISTRYINDEX, onSpawn);
        if (onUpdate != LUA_NOREF) luaL_unref(L, LUA_REGISTRYINDEX, onUpdate);
        if (onLateUpdate != LUA_NOREF) luaL_unref(L, LUA_REGISTRYINDEX, onLateUpdate);
        if (onDraw != LUA_NOREF) luaL_unref(L, LUA_REGISTRYINDEX, onDraw);
        if (onDespawn != LUA_NOREF) luaL_unref(L, LUA_REGISTRYINDEX, onDespawn);
        if (onEnemyDefeated != LUA_NOREF) luaL_unref(L, LUA_REGISTRYINDEX, onEnemyDefeated);
        return FALSE;
    }

    if (onSpawn == LUA_NOREF && onUpdate == LUA_NOREF && onLateUpdate == LUA_NOREF && onDraw == LUA_NOREF && onDespawn == LUA_NOREF
        && onEnemyDefeated == LUA_NOREF) {
        snprintf(err, errSize,
                 "object '%s' must define at least one hook (on_spawn, on_update, on_late_update, on_draw, on_despawn, or on_enemy_defeated)",
                 id);
        return FALSE;
    }

    idx = FindObjDef(id);
    if (idx < 0) {
        def = (LuaObjectDef *)GrowList_Add(&sObjDefs, err, errSize);
        if (def == NULL) {
            if (onSpawn != LUA_NOREF) luaL_unref(L, LUA_REGISTRYINDEX, onSpawn);
            if (onUpdate != LUA_NOREF) luaL_unref(L, LUA_REGISTRYINDEX, onUpdate);
            if (onLateUpdate != LUA_NOREF) luaL_unref(L, LUA_REGISTRYINDEX, onLateUpdate);
            if (onDraw != LUA_NOREF) luaL_unref(L, LUA_REGISTRYINDEX, onDraw);
            if (onDespawn != LUA_NOREF) luaL_unref(L, LUA_REGISTRYINDEX, onDespawn);
            if (onEnemyDefeated != LUA_NOREF) luaL_unref(L, LUA_REGISTRYINDEX, onEnemyDefeated);
            return FALSE;
        }
        idx = (int)(sObjDefs.count - 1);
        snprintf(def->id, sizeof(def->id), "%s", id);
        def->onSpawnRef = LUA_NOREF;
        def->onUpdateRef = LUA_NOREF;
        def->onLateUpdateRef = LUA_NOREF;
        def->onDrawRef = LUA_NOREF;
        def->onDespawnRef = LUA_NOREF;
        def->onEnemyDefeatedRef = LUA_NOREF;
        def->used = TRUE;
        NameIndex_Put(&sObjDefIndex, def->id, (u32)idx, ObjDefNameOf, NULL);
    } else {
        def = OBJ_DEF_AT(idx);
        UnrefObjDef(L, def);
    }

    def->ownerMod = ModLua_CurrentMod();
    def->onSpawnRef = onSpawn;
    def->onUpdateRef = onUpdate;
    def->onLateUpdateRef = onLateUpdate;
    def->onDrawRef = onDraw;
    def->onDespawnRef = onDespawn;
    def->onEnemyDefeatedRef = onEnemyDefeated;
    def->disabled = FALSE;

    /* Optional metadata fields on the definition table. */
    lua_getfield(L, defIdx, "persist");
    def->defaultPersist = lua_toboolean(L, -1) ? TRUE : FALSE;
    lua_pop(L, 1);

    lua_getfield(L, defIdx, "auto_cull");
    if (lua_isboolean(L, -1)) {
        def->hasExplicitAutoCull = TRUE;
        def->defaultAutoCull = lua_toboolean(L, -1) ? TRUE : FALSE;
    } else {
        def->hasExplicitAutoCull = FALSE;
        def->defaultAutoCull = TRUE;
    }
    lua_pop(L, 1);

    lua_getfield(L, defIdx, "cull_margin");
    def->defaultCullMargin = lua_isnumber(L, -1) ? (f32)lua_tonumber(L, -1) : DEFAULT_CULL_MARGIN;
    lua_pop(L, 1);

    lua_getfield(L, defIdx, "priority");
    if (lua_isinteger(L, -1)) {
        lua_Integer p = lua_tointeger(L, -1);
        if (p < 0) p = 0;
        if (p > 0xE000) p = 0xE000;
        def->priority = (u16)p;
    } else {
        def->priority = DEFAULT_OBJECT_PRIO;
    }
    lua_pop(L, 1);

    return TRUE;
}

static void ObjectsDisable(const char *id)
{
    int idx = FindObjDef(id);
    if (idx >= 0) {
        OBJ_DEF_AT(idx)->disabled = TRUE;
    }
}

const ContentKind gContentObjects = {
    "objects", "object", ObjectsApply, ObjectsDisable, NULL, NULL, FALSE, FALSE, NULL,
};

/* ============================== Helpers: Persistence & Sprites ============================== */

static u64 MakePersistKey(u8 meY, u16 regionX, u16 regionY, u8 meX, int defIdx)
{
    u64 k = ((u64)(regionX & 0xFFFFu) << 40) | ((u64)(regionY & 0xFFFFu) << 24) | ((u64)meX << 16) | ((u64)meY << 8)
        | ((u64)(defIdx & 0xFF));
    if (k == 0) {
        k = 1;
    }
    return k;
}

static bool32 IsReservedPersistKey(const char *k)
{
    return strcmp(k, "handle") == 0 || strcmp(k, "config") == 0 || strcmp(k, "props") == 0 || strcmp(k, "restored") == 0;
}

/* Deep-copies plain serializable Lua values (boolean, number, string, nested plain tables).
 * Returns TRUE if a value was pushed onto the stack; FALSE for functions/userdata/threads. */
static bool32 CopySerializableValue(lua_State *L, int idx, int depth)
{
    int t = lua_type(L, idx);
    if (depth > 8) {
        return FALSE;
    }
    idx = lua_absindex(L, idx);
    if (t == LUA_TBOOLEAN || t == LUA_TNUMBER || t == LUA_TSTRING) {
        lua_pushvalue(L, idx);
        return TRUE;
    }
    if (t == LUA_TTABLE) {
        /* Skip tables with metatables (likely handles or object references). */
        if (lua_getmetatable(L, idx)) {
            lua_pop(L, 1);
            return FALSE;
        }
        lua_newtable(L);
        int dst = lua_gettop(L);
        lua_pushnil(L);
        while (lua_next(L, idx) != 0) {
            int kt = lua_type(L, -2);
            if ((kt == LUA_TSTRING || kt == LUA_TNUMBER) && CopySerializableValue(L, -1, depth + 1)) {
                lua_pushvalue(L, -3);
                lua_insert(L, -2);
                lua_rawset(L, dst);
            }
            lua_pop(L, 1);
        }
        return TRUE;
    }
    return FALSE;
}

static void EnsurePersistTable(lua_State *L)
{
    if (sPersistTableRef == LUA_NOREF) {
        lua_newtable(L);
        sPersistTableRef = luaL_ref(L, LUA_REGISTRYINDEX);
    }
}

static void SavePersistentState(lua_State *L, LuaObjectInst *inst)
{
    if (L == NULL || inst == NULL || inst->persistKey == 0 || inst->selfRef == LUA_NOREF) {
        return;
    }
    lua_rawgeti(L, LUA_REGISTRYINDEX, inst->selfRef);
    if (!lua_istable(L, -1)) {
        lua_pop(L, 1);
        return;
    }
    int selfIdx = lua_gettop(L);
    lua_getfield(L, selfIdx, "persist");
    bool32 persist = lua_toboolean(L, -1) ? TRUE : FALSE;
    lua_pop(L, 1);
    if (!persist) {
        lua_pop(L, 1);
        return;
    }

    EnsurePersistTable(L);
    lua_rawgeti(L, LUA_REGISTRYINDEX, sPersistTableRef);
    int storeIdx = lua_gettop(L);

    lua_newtable(L);
    int snapIdx = lua_gettop(L);

    lua_pushnil(L);
    while (lua_next(L, selfIdx) != 0) {
        if (lua_type(L, -2) == LUA_TSTRING) {
            const char *k = lua_tostring(L, -2);
            if (!IsReservedPersistKey(k) && CopySerializableValue(L, -1, 0)) {
                lua_setfield(L, snapIdx, k);
            }
        }
        lua_pop(L, 1);
    }

    lua_rawseti(L, storeIdx, (lua_Integer)inst->persistKey);
    lua_pop(L, 2); /* store, self */
}

static bool32 RestorePersistentState(lua_State *L, LuaObjectInst *inst, int selfIdx)
{
    if (L == NULL || inst == NULL || inst->persistKey == 0 || sPersistTableRef == LUA_NOREF) {
        return FALSE;
    }
    selfIdx = lua_absindex(L, selfIdx);
    lua_rawgeti(L, LUA_REGISTRYINDEX, sPersistTableRef);
    if (!lua_istable(L, -1)) {
        lua_pop(L, 1);
        return FALSE;
    }
    lua_rawgeti(L, -1, (lua_Integer)inst->persistKey);
    if (!lua_istable(L, -1)) {
        lua_pop(L, 2);
        return FALSE;
    }
    int snapIdx = lua_gettop(L);
    lua_pushnil(L);
    while (lua_next(L, snapIdx) != 0) {
        if (lua_type(L, -2) == LUA_TSTRING && CopySerializableValue(L, -1, 0)) {
            lua_setfield(L, selfIdx, lua_tostring(L, -3));
        }
        lua_pop(L, 1);
    }
    lua_pop(L, 2); /* snap, store */
    return TRUE;
}

/* ============================== Object-Owned Sprites (In-Task OAM) ============================== */

static LuaObjSprite *ResolveObjSprite(GrowHandle h)
{
    if (!sObjReady || h == GROW_HANDLE_NONE) {
        return NULL;
    }
    LuaObjSpriteSlot *slot = (LuaObjSpriteSlot *)GrowList_FromHandle(&sObjSprites, h);
    if (slot == NULL || slot->ptr == NULL || !slot->ptr->alive) {
        return NULL;
    }
    return slot->ptr;
}

static LuaObjSprite *CheckObjSprite(lua_State *L, int idx)
{
    LuaObjSpriteUd *ud = (LuaObjSpriteUd *)luaL_checkudata(L, idx, MT_OBJ_SPRITE);
    LuaObjSprite *spr = ResolveObjSprite(ud->handle);
    if (spr == NULL) {
        luaL_error(L, "sprite instance has been destroyed");
    }
    return spr;
}

static void DetachSpriteFromPlayers(SpriteInstance *s)
{
    if (s == NULL) {
        return;
    }
    for (int i = 0; i < MULTI_ROSTER_SIZE; i++) {
        PlayerActor *p = &gPlayers[i];
        PlayerCollision_DetachFromSprite(s, p);
        if (p->touchedSprite == s) {
            if (!(p->moveState & MOVE_FLAG_DEAD) && (p->moveState & MOVE_FLAG_ON_ENTITY)) {
                p->moveState &= ~MOVE_FLAG_ON_ENTITY;
                p->moveState |= MOVE_FLAG_IN_AIR;
            }
            p->touchedSprite = NULL;
        }
    }
}

static void UnlinkObjSprite(LuaObjSprite *spr)
{
    if (spr == NULL || spr->ownerHandle == GROW_HANDLE_NONE) {
        return;
    }
    LuaObjectInst *owner = (LuaObjectInst *)GrowList_FromHandle(&sInstances, spr->ownerHandle);
    if (owner != NULL) {
        LuaObjSprite *prev = NULL;
        LuaObjSprite *cur = owner->spritesHead;
        while (cur != NULL) {
            if (cur == spr) {
                if (prev != NULL) {
                    prev->next = cur->next;
                } else {
                    owner->spritesHead = cur->next;
                }
                if (owner->spritesTail == cur) {
                    owner->spritesTail = prev;
                }
                break;
            }
            prev = cur;
            cur = cur->next;
        }
    }
    spr->ownerHandle = GROW_HANDLE_NONE;
    spr->next = NULL;
}

static void ObjSprite_Destroy(LuaObjSprite *spr)
{
    if (spr == NULL || !spr->alive) {
        return;
    }
    GrowHandle h = spr->handle;
    spr->alive = FALSE;
    UnlinkObjSprite(spr);
    DetachSpriteFromPlayers(&spr->s);

    LuaObjSpriteSlot *slot = (LuaObjSpriteSlot *)GrowList_FromHandle(&sObjSprites, h);
    if (slot != NULL) {
        slot->ptr = NULL;
    }
    GrowList_ReleaseHandle(&sObjSprites, h);
    free(spr);
}

static void DestroyAttachedSprites(lua_State *L, LuaObjectInst *inst)
{
    (void)L;
    if (inst == NULL) {
        return;
    }
    while (inst->spritesHead != NULL) {
        ObjSprite_Destroy(inst->spritesHead);
    }
    inst->spritesHead = NULL;
    inst->spritesTail = NULL;
}

static bool32 ObjSprite_UpdateAnim(LuaObjSprite *spr)
{
    if (spr == NULL || !spr->alive || ModSprite_VariantCount(spr->anim) <= 0) {
        return FALSE;
    }
    spr->s.oamOrderBits = SPRITE_OAM_ORDER_BITS(spr->oamOrder);
    FRAME_BIT_LOWER(&spr->s, PRIORITY);
    FRAME_BIT_ASSIGN(&spr->s, PRIORITY, spr->priority);
    if (spr->flipH) {
        FRAME_BIT_RAISE(&spr->s, X_FLIP);
    } else {
        FRAME_BIT_LOWER(&spr->s, X_FLIP);
    }
    if (spr->flipV) {
        FRAME_BIT_RAISE(&spr->s, Y_FLIP);
    } else {
        FRAME_BIT_LOWER(&spr->s, Y_FLIP);
    }
    if (spr->mosaic) {
        FRAME_BIT_RAISE(&spr->s, MOSAIC);
    } else {
        FRAME_BIT_LOWER(&spr->s, MOSAIC);
    }
    spr->s.playbackRate = (u8)SPRITE_PLAYBACK_RATE(spr->speed);

    if (spr->speed > 0.0f || spr->s.lastVariantId == 0xFF || spr->s.lastAnimId != spr->s.animId) {
        s16 preX = spr->s.x;
        s16 preY = spr->s.y;
        u32 prePrio = FRAME_BIT_GET(&spr->s, PRIORITY);
        u16 preOamOrder = SPRITE_READ_OAM_ORDER(&spr->s);
        SpriteAnim_Step(&spr->s);
        if (spr->s.x != preX || spr->s.y != preY) {
            spr->x += (f32)(spr->s.x - preX);
            spr->y += (f32)(spr->s.y - preY);
        }
        if (FRAME_BIT_GET(&spr->s, PRIORITY) != prePrio) {
            spr->priority = (u8)FRAME_BIT_GET(&spr->s, PRIORITY);
        }
        if (SPRITE_READ_OAM_ORDER(&spr->s) != preOamOrder) {
            spr->oamOrder = (u8)SPRITE_READ_OAM_ORDER(&spr->s);
        }
    }
    spr->anim = spr->s.animId;
    spr->variant = spr->s.variant;
    spr->s.colors = spr->colors;
    spr->s.look = spr->look;
    spr->s.underwaterColors = spr->underwaterColors;
    spr->s.underwaterLook = spr->underwaterLook;
    spr->updatedThisFrame = TRUE;
    return (spr->s.frameFlags & FRAME_BIT_MASK_ANIM_OVER) != 0;
}

static void ObjSprite_Display(LuaObjSprite *spr, f32 wx, f32 wy)
{
    if (spr == NULL || !spr->alive) {
        return;
    }
    spr->displayedThisFrame = TRUE;
    if (!spr->visible || spr->s.frameIdx == (u32)-1) {
        return;
    }
    spr->s.oamOrderBits = SPRITE_OAM_ORDER_BITS(spr->oamOrder);
    FRAME_BIT_LOWER(&spr->s, PRIORITY);
    FRAME_BIT_ASSIGN(&spr->s, PRIORITY, spr->priority);
    if (spr->mosaic) {
        FRAME_BIT_RAISE(&spr->s, MOSAIC);
    } else {
        FRAME_BIT_LOWER(&spr->s, MOSAIC);
    }
    spr->s.colors = spr->colors;
    spr->s.look = spr->look;
    spr->s.underwaterColors = spr->underwaterColors;
    spr->s.underwaterLook = spr->underwaterLook;

    s32 sx = (s32)lroundf(wx);
    s32 sy = (s32)lroundf(wy);
    if (spr->worldSpace) {
        sx -= gCameraState.x;
        sy -= gCameraState.y;
    }
    if (spr->useRawRotation || spr->rotation != 0.0f || spr->scaleX != 1.0f || spr->scaleY != 1.0f) {
        SpriteAffineParams tf;
        u16 affIdx;
        if (fabsf(spr->scaleX) < 0.05f || fabsf(spr->scaleY) < 0.05f || gAffineSlotNext >= 32) {
            return;
        }
        affIdx = gAffineSlotNext++;
        FRAME_BIT_LOWER(&spr->s, X_FLIP);
        FRAME_BIT_LOWER(&spr->s, Y_FLIP);
        FRAME_BIT_LOWER(&spr->s, ROT_SCALE);
        FRAME_BIT_ASSIGN(&spr->s, ROT_SCALE, affIdx);
        FRAME_BIT_RAISE(&spr->s, ROT_SCALE_ENABLE);
        FRAME_BIT_RAISE(&spr->s, ROT_SCALE_DOUBLE_SIZE);
        tf.rotation = spr->useRawRotation ? (u16)(spr->rotationRaw & 1023u)
                                          : (u16)(((int)lroundf(spr->rotation * 1024.0f / 360.0f)) & 1023);
        tf.qScaleX = (s16)lroundf((spr->flipH ? -spr->scaleX : spr->scaleX) * 256.0f);
        tf.qScaleY = (s16)lroundf((spr->flipV ? -spr->scaleY : spr->scaleY) * 256.0f);
        tf.x = (s16)sx;
        tf.y = (s16)sy;
        SpriteXform_Apply(&spr->s, &tf);
        SpriteDraw_Emit(&spr->s);
    } else {
        FRAME_BIT_LOWER(&spr->s, ROT_SCALE_ENABLE);
        FRAME_BIT_LOWER(&spr->s, ROT_SCALE_DOUBLE_SIZE);
        FRAME_BIT_LOWER(&spr->s, ROT_SCALE);
        if (spr->flipH) {
            FRAME_BIT_RAISE(&spr->s, X_FLIP);
        } else {
            FRAME_BIT_LOWER(&spr->s, X_FLIP);
        }
        if (spr->flipV) {
            FRAME_BIT_RAISE(&spr->s, Y_FLIP);
        } else {
            FRAME_BIT_LOWER(&spr->s, Y_FLIP);
        }
        spr->s.x = (s16)sx;
        spr->s.y = (s16)sy;
        SpriteDraw_Emit(&spr->s);
    }
}

static int ResolveObjAnimArg(lua_State *L, int idx, const char *what)
{
    int animId = -1;
    if (lua_type(L, idx) == LUA_TSTRING) {
        const char *name = lua_tostring(L, idx);
        animId = SpriteStore_FindAnim(name);
        if (animId < 0 || ModSprite_VariantCount(animId) <= 0) {
            return luaL_error(L, "%s: unknown animation '%s'", what, name);
        }
        return animId;
    }
    if (lua_isinteger(L, idx)) {
        lua_Integer n = lua_tointeger(L, idx);
        if (n >= 0 && n < SpriteStore_Count() && ModSprite_VariantCount((int)n) > 0) {
            return (int)n;
        }
        return luaL_error(L, "%s: unknown animation %lld", what, (long long)n);
    }
    return luaL_error(L, "%s: expected animation id string or integer", what);
}

static void PushObjSpriteColorList(lua_State *L, u16 id)
{
    const ColorList *l = (id != COLORS_NONE) ? Colors_Get(id) : NULL;
    if (l != NULL && l->name[0] != '\0') {
        lua_pushstring(L, l->name);
    } else {
        lua_pushnil(L);
    }
}

static void PushObjSpriteLook(lua_State *L, u16 id)
{
    const Look *lk = (id != LOOK_NONE) ? Look_Get(id) : NULL;
    if (lk != NULL && lk->name[0] != '\0') {
        lua_pushstring(L, lk->name);
    } else {
        lua_pushnil(L);
    }
}

static bool32 ObjSprite_SetField(lua_State *L, LuaObjSprite *spr, const char *k, int vi)
{
    if (strcmp(k, "x") == 0) {
        spr->x = (f32)luaL_checknumber(L, vi);
    } else if (strcmp(k, "y") == 0) {
        spr->y = (f32)luaL_checknumber(L, vi);
    } else if (strcmp(k, "offset_x") == 0) {
        spr->ox = (f32)luaL_checknumber(L, vi);
    } else if (strcmp(k, "offset_y") == 0) {
        spr->oy = (f32)luaL_checknumber(L, vi);
    } else if (strcmp(k, "world_space") == 0) {
        spr->worldSpace = lua_toboolean(L, vi) ? TRUE : FALSE;
    } else if (strcmp(k, "anim") == 0) {
        int nextAnim = ResolveObjAnimArg(L, vi, "sprite.anim");
        if (nextAnim != (int)spr->anim) {
            spr->anim = (u16)nextAnim;
            spr->s.animId = (u16)nextAnim;
            spr->s.lastAnimId = 0xFFFF;
            spr->s.lastVariantId = 0xFF;
            spr->s.scriptPos = 0;
            spr->s.qFrameTimer = 0;
            FRAME_BIT_LOWER(&spr->s, ANIM_OVER);
            if (spr->variant >= ModSprite_VariantCount(nextAnim)) {
                spr->variant = 0;
                spr->s.variant = 0;
            }
        }
    } else if (strcmp(k, "variant") == 0) {
        lua_Integer v = luaL_checkinteger(L, vi);
        int vc = ModSprite_VariantCount(spr->anim);
        if (v < 0 || v >= vc) {
            luaL_error(L, "sprite.variant: animation '%s' has variants 0..%d", SpriteStore_AnimName(spr->anim), vc - 1);
        }
        if ((u8)v != spr->variant) {
            spr->variant = (u8)v;
            spr->s.variant = (u8)v;
            spr->s.lastVariantId = 0xFF;
            spr->s.scriptPos = 0;
            spr->s.qFrameTimer = 0;
            FRAME_BIT_LOWER(&spr->s, ANIM_OVER);
        }
    } else if (strcmp(k, "speed") == 0) {
        f32 spd = (f32)luaL_checknumber(L, vi);
        if (spd < 0.0f) spd = 0.0f;
        if (spd > 15.0f) spd = 15.0f;
        spr->speed = spd;
    } else if (strcmp(k, "flip_h") == 0) {
        spr->flipH = lua_toboolean(L, vi) ? TRUE : FALSE;
        if (spr->flipH) {
            FRAME_BIT_RAISE(&spr->s, X_FLIP);
        } else {
            FRAME_BIT_LOWER(&spr->s, X_FLIP);
        }
    } else if (strcmp(k, "flip_v") == 0) {
        spr->flipV = lua_toboolean(L, vi) ? TRUE : FALSE;
        if (spr->flipV) {
            FRAME_BIT_RAISE(&spr->s, Y_FLIP);
        } else {
            FRAME_BIT_LOWER(&spr->s, Y_FLIP);
        }
    } else if (strcmp(k, "mosaic") == 0) {
        spr->mosaic = lua_toboolean(L, vi) ? TRUE : FALSE;
        if (spr->mosaic) {
            FRAME_BIT_RAISE(&spr->s, MOSAIC);
        } else {
            FRAME_BIT_LOWER(&spr->s, MOSAIC);
        }
    } else if (strcmp(k, "rotation") == 0) {
        spr->rotation = (f32)luaL_checknumber(L, vi);
        spr->useRawRotation = FALSE;
    } else if (strcmp(k, "rotation_q") == 0) {
        spr->rotationRaw = (u16)(luaL_checkinteger(L, vi) & 1023);
        spr->useRawRotation = TRUE;
    } else if (strcmp(k, "scale") == 0) {
        spr->scaleX = spr->scaleY = (f32)luaL_checknumber(L, vi);
    } else if (strcmp(k, "scale_x") == 0) {
        spr->scaleX = (f32)luaL_checknumber(L, vi);
    } else if (strcmp(k, "scale_y") == 0) {
        spr->scaleY = (f32)luaL_checknumber(L, vi);
    } else if (strcmp(k, "priority") == 0) {
        spr->priority = (u8)(luaL_checkinteger(L, vi) & 3);
    } else if (strcmp(k, "order") == 0 || strcmp(k, "oam_order") == 0) {
        spr->oamOrder = (u8)(luaL_checkinteger(L, vi) & 31);
    } else if (strcmp(k, "pal_id") == 0) {
        spr->palId = (u8)luaL_checkinteger(L, vi);
    } else if (strcmp(k, "colors") == 0) {
        char name[COLOR_NAME_MAX];
        snprintf(name, sizeof(name), "%s.obj_sprite_colors", ModLuaContent_CurModId()[0] ? ModLuaContent_CurModId() : "vanilla");
        u16 c = ModLuaContent_ToColors(L, vi, "sprite.colors", name);
        ModSpriteInfo info;
        if (c != COLORS_NONE && ModSprite_GetInfo(spr->anim, &info) && info.fullColor) {
            luaL_error(L, "sprite.colors: animation has full-colour pictures; use look instead");
        }
        spr->colors = c;
    } else if (strcmp(k, "look") == 0) {
        spr->look = ModLuaContent_ToLook(L, vi, "sprite.look");
    } else if (strcmp(k, "underwater") == 0) {
        spr->underwaterColors = COLORS_NONE;
        spr->underwaterLook = LOOK_NONE;
        if (!lua_isnoneornil(L, vi)) {
            if (lua_istable(L, vi) || (lua_type(L, vi) == LUA_TSTRING && Colors_Find(lua_tostring(L, vi)) == COLORS_NONE)) {
                spr->underwaterLook = ModLuaContent_ToLook(L, vi, "sprite.underwater");
            } else {
                spr->underwaterColors = ModLuaContent_ToColors(L, vi, "sprite.underwater", "underwater");
            }
        }
    } else if (strcmp(k, "visible") == 0) {
        spr->visible = lua_toboolean(L, vi) ? TRUE : FALSE;
    } else if (strcmp(k, "auto_update") == 0) {
        spr->autoUpdate = lua_toboolean(L, vi) ? TRUE : FALSE;
    } else if (strcmp(k, "frame_flags") == 0) {
        spr->s.frameFlags = (u32)luaL_checkinteger(L, vi);
        spr->flipH = (spr->s.frameFlags & FRAME_BIT_MASK_X_FLIP) != 0;
        spr->flipV = (spr->s.frameFlags & FRAME_BIT_MASK_Y_FLIP) != 0;
        spr->mosaic = (spr->s.frameFlags & FRAME_BIT_MASK_MOSAIC) != 0;
        spr->priority = (u8)FRAME_BIT_GET(&spr->s, PRIORITY);
    } else {
        return FALSE;
    }
    return TRUE;
}

static int ObjSprite_DestroyL(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sprite:destroy");
    LuaObjSpriteUd *ud = (LuaObjSpriteUd *)luaL_checkudata(L, 1, MT_OBJ_SPRITE);
    LuaObjSprite *spr = ResolveObjSprite(ud->handle);
    if (spr == NULL) {
        lua_pushboolean(L, 0);
        return 1;
    }
    ObjSprite_Destroy(spr);
    lua_pushboolean(L, 1);
    return 1;
}

static int ObjSprite_ResetL(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sprite:reset");
    LuaObjSprite *spr = CheckObjSprite(L, 1);
    spr->s.lastAnimId = 0xFFFF;
    spr->s.lastVariantId = 0xFF;
    spr->s.scriptPos = 0;
    spr->s.qFrameTimer = 0;
    FRAME_BIT_LOWER(&spr->s, ANIM_OVER);
    return 0;
}

static int ObjSprite_BoxL(lua_State *L)
{
    LuaObjSprite *spr = CheckObjSprite(L, 1);
    lua_Integer slot;
    if (lua_type(L, 2) == LUA_TSTRING) {
        const char *name = lua_tostring(L, 2);
        if (strcmp(name, "hurtbox") == 0) {
            slot = 0;
        } else if (strcmp(name, "attack") == 0) {
            slot = 1;
        } else {
            return luaL_error(L, "sprite:box: '%s' is not a box (\"hurtbox\", \"attack\", or 0..15)", name);
        }
    } else if (lua_isinteger(L, 2)) {
        slot = lua_tointeger(L, 2);
        if (slot < 0 || slot > 15) {
            return luaL_error(L, "sprite:box: box %d out of range 0..15", (int)slot);
        }
    } else {
        return luaL_error(L, "sprite:box(\"hurtbox\" | \"attack\" | n): which box");
    }
    const HitboxSlot *hb = &spr->s.hitboxSlots[slot];
    if (!HITBOX_SLOT_IN_USE(*hb)) {
        lua_pushnil(L);
        return 1;
    }
    lua_pushnumber(L, (lua_Number)spr->x + hb->bounds.xMin);
    lua_pushnumber(L, (lua_Number)spr->y + hb->bounds.yMin);
    lua_pushnumber(L, (lua_Number)spr->x + hb->bounds.xMax);
    lua_pushnumber(L, (lua_Number)spr->y + hb->bounds.yMax);
    return 4;
}

static int ObjSprite_SetHitboxL(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sprite:set_hitbox");
    LuaObjSprite *spr = CheckObjSprite(L, 1);
    lua_Integer slot = luaL_checkinteger(L, 2);
    if (slot < 0 || slot > 15) {
        return luaL_argerror(L, 2, "hitbox slot must be 0..15");
    }
    spr->s.hitboxSlots[slot].index = 0;
    spr->s.hitboxSlots[slot].bounds.xMin = (s8)luaL_checkinteger(L, 3);
    spr->s.hitboxSlots[slot].bounds.yMin = (s8)luaL_checkinteger(L, 4);
    spr->s.hitboxSlots[slot].bounds.xMax = (s8)luaL_checkinteger(L, 5);
    spr->s.hitboxSlots[slot].bounds.yMax = (s8)luaL_checkinteger(L, 6);
    return 0;
}

static int ObjSprite_ClearHitboxL(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sprite:clear_hitbox");
    LuaObjSprite *spr = CheckObjSprite(L, 1);
    lua_Integer slot = luaL_optinteger(L, 2, 0);
    if (slot < 0 || slot > 15) {
        return luaL_argerror(L, 2, "hitbox slot must be 0..15");
    }
    spr->s.hitboxSlots[slot].index = HITBOX_SLOT_EMPTY;
    return 0;
}

static int ObjSprite_UpdateL(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sprite:update");
    LuaObjSprite *spr = CheckObjSprite(L, 1);
    bool32 over = ObjSprite_UpdateAnim(spr);
    lua_pushboolean(L, over ? 1 : 0);
    return 1;
}

static int ObjSprite_DisplayL(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sprite:display");
    LuaObjSprite *spr = CheckObjSprite(L, 1);
    f32 wx = lua_isnumber(L, 2) ? (f32)lua_tonumber(L, 2) : spr->x;
    f32 wy = lua_isnumber(L, 3) ? (f32)lua_tonumber(L, 3) : spr->y;
    ObjSprite_Display(spr, wx, wy);
    return 0;
}

/* spr:collide_player(player [, hb_idx=0, player_hb_idx=0, wx, wy]) -> bool (exact GBA Player_HitboxOverlapsSprite) */
static int ObjSprite_CollidePlayerL(lua_State *L)
{
    LuaObjSprite *spr = CheckObjSprite(L, 1);
    PlayerActor *p = ModLuaApi_CheckPlayer(L, 2);
    s16 hbIdx = (s16)luaL_optinteger(L, 3, 0);
    s16 pHbIdx = (s16)luaL_optinteger(L, 4, 0);
    s32 wx = lua_isnumber(L, 5) ? (s32)lround((double)lua_tonumber(L, 5)) : (s32)lroundf(spr->x);
    s32 wy = lua_isnumber(L, 6) ? (s32)lround((double)lua_tonumber(L, 6)) : (s32)lroundf(spr->y);
    lua_pushboolean(L, Player_HitboxOverlapsSprite(&spr->s, wx, wy, hbIdx, p, pHbIdx) ? 1 : 0);
    return 1;
}

/* spr:collide_solid(player [, param4=0, wx, wy]) -> u32 mask (exact GBA Player_CollideSolidSprite) */
static int ObjSprite_CollideSolidL(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sprite:collide_solid");
    LuaObjSprite *spr = CheckObjSprite(L, 1);
    PlayerActor *p = ModLuaApi_CheckPlayer(L, 2);
    u8 param4 = (u8)luaL_optinteger(L, 3, 0);
    s32 wx = lua_isnumber(L, 4) ? (s32)lround((double)lua_tonumber(L, 4)) : (s32)lroundf(spr->x);
    s32 wy = lua_isnumber(L, 5) ? (s32)lround((double)lua_tonumber(L, 5)) : (s32)lroundf(spr->y);
    u32 res = Player_CollideSolidSprite(&spr->s, wx, wy, p, param4);
    lua_pushinteger(L, (lua_Integer)res);
    return 1;
}

/* spr:collide_rect(player [, hb_idx=0, player_hb_idx=0, param6=0, wx, wy]) -> u32 mask (exact GBA Player_GetSpriteHitboxContact) */
static int ObjSprite_CollideRectL(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sprite:collide_rect");
    LuaObjSprite *spr = CheckObjSprite(L, 1);
    PlayerActor *p = ModLuaApi_CheckPlayer(L, 2);
    s16 hbIdx = (s16)luaL_optinteger(L, 3, 0);
    s16 pHbIdx = (s16)luaL_optinteger(L, 4, 0);
    u8 param6 = (u8)luaL_optinteger(L, 5, 0);
    s32 wx = lua_isnumber(L, 6) ? (s32)lround((double)lua_tonumber(L, 6)) : (s32)lroundf(spr->x);
    s32 wy = lua_isnumber(L, 7) ? (s32)lround((double)lua_tonumber(L, 7)) : (s32)lroundf(spr->y);
    u32 res = Player_GetSpriteHitboxContact(&spr->s, wx, wy, hbIdx, p, pHbIdx, param6);
    lua_pushinteger(L, (lua_Integer)res);
    return 1;
}

/* spr:collide_hurt(player [, hb_idx=0, wx, wy]) -> bool (exact GBA Player_HurtOnSpriteHitbox) */
static int ObjSprite_CollideHurtL(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sprite:collide_hurt");
    LuaObjSprite *spr = CheckObjSprite(L, 1);
    PlayerActor *p = ModLuaApi_CheckPlayer(L, 2);
    s16 hbIdx = (s16)luaL_optinteger(L, 3, 0);
    s32 wx = lua_isnumber(L, 4) ? (s32)lround((double)lua_tonumber(L, 4)) : (s32)lroundf(spr->x);
    s32 wy = lua_isnumber(L, 5) ? (s32)lround((double)lua_tonumber(L, 5)) : (s32)lroundf(spr->y);
    lua_pushboolean(L, Player_HurtOnSpriteHitbox(&spr->s, wx, wy, hbIdx, p) ? 1 : 0);
    return 1;
}

static int ObjSprite_IsPlayerStandingL(lua_State *L)
{
    LuaObjSprite *spr = CheckObjSprite(L, 1);
    PlayerActor *p = ModLuaApi_CheckPlayer(L, 2);
    bool32 on = ((p->moveState & MOVE_FLAG_ON_ENTITY) != 0) && (p->touchedSprite == &spr->s);
    lua_pushboolean(L, on ? 1 : 0);
    return 1;
}

static int ObjSprite_DetachPlayerL(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sprite:detach_player");
    LuaObjSprite *spr = CheckObjSprite(L, 1);
    PlayerActor *p = ModLuaApi_CheckPlayer(L, 2);
    PlayerCollision_DetachFromSprite(&spr->s, p);
    if (p->touchedSprite == &spr->s) {
        if (!(p->moveState & MOVE_FLAG_DEAD) && (p->moveState & MOVE_FLAG_ON_ENTITY)) {
            p->moveState &= ~MOVE_FLAG_ON_ENTITY;
            p->moveState |= MOVE_FLAG_IN_AIR;
        }
        p->touchedSprite = NULL;
    }
    return 0;
}

static int ObjSprite_AttachPlayerL(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sprite:attach_player");
    LuaObjSprite *spr = CheckObjSprite(L, 1);
    PlayerActor *p = ModLuaApi_CheckPlayer(L, 2);
    bool32 clearInAir = lua_toboolean(L, 3) ? TRUE : FALSE;
    p->moveState |= MOVE_FLAG_ON_ENTITY;
    if (clearInAir) {
        p->moveState &= ~MOVE_FLAG_IN_AIR;
    }
    p->touchedSprite = &spr->s;
    return 0;
}

static int ObjSprite_CollideCheeseL(lua_State *L)
{
    LuaObjSprite *spr = CheckObjSprite(L, 1);
    bool32 requireLent = lua_toboolean(L, 2) ? TRUE : FALSE;
    bool32 hasCustomXY = lua_isnumber(L, 3) && lua_isnumber(L, 4);
    s32 wx = hasCustomXY ? (s32)lround((double)lua_tonumber(L, 3)) : (s32)lroundf(spr->x);
    s32 wy = hasCustomXY ? (s32)lround((double)lua_tonumber(L, 4)) : (s32)lroundf(spr->y);
    bool32 hit = FALSE;

    if (gStageData.cheeseTask != NULL) {
        CheeseFollower *cheese = TASK_PAYLOAD(gStageData.cheeseTask);
        PlayerActor *p2 = cheese->player;
        if (p2 != NULL && ((p2->identityBits.inputSource == 1) || (p2->identityBits.inputSource == 4))) {
            if (requireLent) {
                spr->s.x = (s16)(wx - gCameraState.x);
                spr->s.y = (s16)(wy - gCameraState.y);
                if (((cheese->moveState & 0x6) == 0x6) && (Badnik_IsHitByCheese(&spr->s) == TRUE)) {
                    hit = TRUE;
                }
            } else if ((cheese->moveState & 0x2) != 0 && HITBOX_SLOT_IN_USE(spr->s.hitboxSlots[0]) && HITBOX_SLOT_IN_USE(cheese->s.hitboxSlots[1])) {
                HitboxSlot hbCheese;
                hbCheese.bounds.xMin = cheese->s.hitboxSlots[1].bounds.xMin;
                hbCheese.bounds.yMin = (s16)(cheese->s.hitboxSlots[1].bounds.yMin - 4);
                hbCheese.bounds.xMax = cheese->s.hitboxSlots[1].bounds.xMax;
                hbCheese.bounds.yMax = (s16)(cheese->s.hitboxSlots[1].bounds.yMax + 4);
                if (DBOX_OVERLAP(wx, wy, spr->s.hitboxSlots[0].bounds, I(cheese->qWorldX), I(cheese->qWorldY), hbCheese.bounds)) {
                    hit = TRUE;
                }
            }
        }
    }
    lua_pushboolean(L, hit ? 1 : 0);
    return 1;
}

static int ObjSprite_HitboxRemovedL(lua_State *L)
{
    return luaL_error(L, "sprite:hitbox(slot) was removed: use sprite:box(\"hurtbox\"), sprite:box(\"attack\") or sprite:box(n)");
}

static int ObjSprite_IndexL(lua_State *L)
{
    LuaObjSpriteUd *ud = (LuaObjSpriteUd *)luaL_checkudata(L, 1, MT_OBJ_SPRITE);
    const char *k = luaL_checkstring(L, 2);

    if (strcmp(k, "valid") == 0) {
        lua_pushboolean(L, ResolveObjSprite(ud->handle) != NULL ? 1 : 0);
        return 1;
    }

    lua_getmetatable(L, 1);
    lua_pushvalue(L, 2);
    lua_rawget(L, -2);
    if (!lua_isnil(L, -1)) {
        return 1;
    }
    lua_pop(L, 2);

    LuaObjSprite *spr = ResolveObjSprite(ud->handle);
    if (spr == NULL) {
        return luaL_error(L, "sprite instance has been destroyed");
    }

    if (strcmp(k, "x") == 0) {
        lua_pushnumber(L, spr->x);
    } else if (strcmp(k, "y") == 0) {
        lua_pushnumber(L, spr->y);
    } else if (strcmp(k, "offset_x") == 0) {
        lua_pushnumber(L, spr->ox);
    } else if (strcmp(k, "offset_y") == 0) {
        lua_pushnumber(L, spr->oy);
    } else if (strcmp(k, "world_space") == 0) {
        lua_pushboolean(L, spr->worldSpace);
    } else if (strcmp(k, "anim") == 0) {
        lua_pushstring(L, SpriteStore_AnimName(spr->anim));
    } else if (strcmp(k, "variant") == 0) {
        lua_pushinteger(L, spr->variant);
    } else if (strcmp(k, "speed") == 0) {
        lua_pushnumber(L, spr->speed);
    } else if (strcmp(k, "flip_h") == 0) {
        lua_pushboolean(L, spr->flipH);
    } else if (strcmp(k, "flip_v") == 0) {
        lua_pushboolean(L, spr->flipV);
    } else if (strcmp(k, "mosaic") == 0) {
        lua_pushboolean(L, spr->mosaic);
    } else if (strcmp(k, "rotation") == 0) {
        lua_pushnumber(L, spr->rotation);
    } else if (strcmp(k, "rotation_q") == 0) {
        lua_pushinteger(L, spr->useRawRotation ? spr->rotationRaw : (((int)lroundf(spr->rotation * 1024.0f / 360.0f)) & 1023));
    } else if (strcmp(k, "scale_x") == 0) {
        lua_pushnumber(L, spr->scaleX);
    } else if (strcmp(k, "scale_y") == 0) {
        lua_pushnumber(L, spr->scaleY);
    } else if (strcmp(k, "priority") == 0) {
        lua_pushinteger(L, spr->priority);
    } else if (strcmp(k, "order") == 0 || strcmp(k, "oam_order") == 0) {
        lua_pushinteger(L, spr->oamOrder);
    } else if (strcmp(k, "pal_id") == 0) {
        lua_pushinteger(L, spr->palId);
    } else if (strcmp(k, "colors") == 0) {
        PushObjSpriteColorList(L, spr->colors);
    } else if (strcmp(k, "look") == 0) {
        PushObjSpriteLook(L, spr->look);
    } else if (strcmp(k, "underwater") == 0) {
        if (spr->underwaterColors == COLORS_NONE && spr->underwaterLook != LOOK_NONE) {
            PushObjSpriteLook(L, spr->underwaterLook);
        } else {
            PushObjSpriteColorList(L, spr->underwaterColors);
        }
    } else if (strcmp(k, "visible") == 0) {
        lua_pushboolean(L, spr->visible);
    } else if (strcmp(k, "auto_update") == 0) {
        lua_pushboolean(L, spr->autoUpdate);
    } else if (strcmp(k, "anim_over") == 0) {
        lua_pushboolean(L, (spr->s.frameFlags & FRAME_BIT_MASK_ANIM_OVER) != 0);
    } else if (strcmp(k, "frame") == 0) {
        lua_pushinteger(L, (lua_Integer)spr->s.frameIdx);
    } else if (strcmp(k, "frame_flags") == 0) {
        lua_pushinteger(L, (lua_Integer)spr->s.frameFlags);
    } else {
        return luaL_error(L, "sa3.ObjectSprite has no field '%s'", k);
    }
    return 1;
}

static int ObjSprite_NewIndexL(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "a write to a sprite field");
    LuaObjSprite *spr = CheckObjSprite(L, 1);
    const char *k = luaL_checkstring(L, 2);
    if (!ObjSprite_SetField(L, spr, k, 3)) {
        return luaL_error(L, "sa3.ObjectSprite field '%s' is unknown or read-only", k);
    }
    return 0;
}

static int ObjSprite_EqL(lua_State *L)
{
    LuaObjSpriteUd *a = (LuaObjSpriteUd *)luaL_testudata(L, 1, MT_OBJ_SPRITE);
    LuaObjSpriteUd *b = (LuaObjSpriteUd *)luaL_testudata(L, 2, MT_OBJ_SPRITE);
    lua_pushboolean(L, (a != NULL && b != NULL && a->handle == b->handle) ? 1 : 0);
    return 1;
}

static void PushObjSpriteUd(lua_State *L, GrowHandle h)
{
    LuaObjSpriteUd *ud = (LuaObjSpriteUd *)lua_newuserdatauv(L, sizeof(LuaObjSpriteUd), 0);
    ud->handle = h;
    luaL_setmetatable(L, MT_OBJ_SPRITE);
}

/* Retrieves the LuaObjectInst from a `self` table at `idx`, or returns NULL. */
static LuaObjectInst *InstFromSelf(lua_State *L, int idx)
{
    GrowHandle h;
    if (!lua_istable(L, idx)) {
        return NULL;
    }
    lua_getfield(L, idx, "handle");
    if (!lua_isinteger(L, -1)) {
        lua_pop(L, 1);
        return NULL;
    }
    h = (GrowHandle)lua_tointeger(L, -1);
    lua_pop(L, 1);
    if (h == GROW_HANDLE_NONE) {
        return NULL;
    }
    return (LuaObjectInst *)GrowList_FromHandle(&sInstances, h);
}

static LuaObjectInst *CheckInstFromSelf(lua_State *L, int idx, const char *what)
{
    LuaObjectInst *inst = InstFromSelf(L, idx);
    if (inst == NULL || inst->destroyed) {
        luaL_error(L, "%s: object instance is no longer alive", what);
    }
    return inst;
}

static bool32 ReadObjXY(lua_State *L, int selfIdx, double *ox, double *oy)
{
    selfIdx = lua_absindex(L, selfIdx);
    lua_getfield(L, selfIdx, "x");
    *ox = lua_isnumber(L, -1) ? (double)lua_tonumber(L, -1) : 0.0;
    lua_pop(L, 1);
    lua_getfield(L, selfIdx, "y");
    *oy = lua_isnumber(L, -1) ? (double)lua_tonumber(L, -1) : 0.0;
    lua_pop(L, 1);
    return TRUE;
}

/* Reads an object's world AABB into (left, top, right, bottom). Falls back to point box. */
static void ReadObjBounds(lua_State *L, int selfIdx, double *left, double *top, double *right, double *bottom)
{
    double x = 0.0, y = 0.0;
    selfIdx = lua_absindex(L, selfIdx);
    ReadObjXY(L, selfIdx, &x, &y);

    /* Explicit left/top/right/bottom offsets or width/height. */
    lua_getfield(L, selfIdx, "width");
    lua_getfield(L, selfIdx, "height");
    if (lua_isnumber(L, -2) && lua_isnumber(L, -1)) {
        double hw = fabs((double)lua_tonumber(L, -2)) * 0.5;
        double hh = fabs((double)lua_tonumber(L, -1)) * 0.5;
        lua_pop(L, 2);
        *left = x - hw;
        *right = x + hw;
        *top = y - hh;
        *bottom = y + hh;
        return;
    }
    lua_pop(L, 2);

    *left = x;
    *right = x;
    *top = y;
    *bottom = y;
}

/* ============================== self:* Methods ============================== */

/* self:add_sprite(opts_table_or_anim_id [, offset_x, offset_y]) -> sa3.ObjectSprite handle */
static int Obj_AddSprite(lua_State *L)
{
    static const char *const kFields[] = {
        "x",         "y",       "offset_x",   "offset_y", "world_space", "variant",    "speed",       "flip_h",
        "flip_v",    "mosaic",  "rotation",   "rotation_q", "scale",     "scale_x",    "scale_y",     "priority",
        "order",     "oam_order", "pal_id",   "colors",   "look",     "underwater",  "visible",    "auto_update", "frame_flags",
    };
    ModLua_DenyInAudioScope(L, "object:add_sprite");
    LuaObjectInst *inst = CheckInstFromSelf(L, 1, "object:add_sprite");
    GrowHandle ownerHandle = inst->handle;
    double ox = 0.0, oy = 0.0;
    double objX = 0.0, objY = 0.0;
    int animId;
    bool32 updateNow = FALSE;
    char err[160];

    ReadObjXY(L, 1, &objX, &objY);

    if (lua_istable(L, 2)) {
        lua_getfield(L, 2, "anim");
        animId = ResolveObjAnimArg(L, -1, "object:add_sprite");
        lua_pop(L, 1);

        lua_getfield(L, 2, "offset_x");
        if (lua_isnumber(L, -1)) ox = (double)lua_tonumber(L, -1);
        lua_pop(L, 1);

        lua_getfield(L, 2, "offset_y");
        if (lua_isnumber(L, -1)) oy = (double)lua_tonumber(L, -1);
        lua_pop(L, 1);

        lua_getfield(L, 2, "update_on_spawn");
        if (lua_toboolean(L, -1)) updateNow = TRUE;
        lua_pop(L, 1);
    } else {
        animId = ResolveObjAnimArg(L, 2, "object:add_sprite");
        if (!lua_isnoneornil(L, 3)) ox = (double)luaL_checknumber(L, 3);
        if (!lua_isnoneornil(L, 4)) oy = (double)luaL_checknumber(L, 4);
    }

    LuaObjSprite *spr = (LuaObjSprite *)calloc(1, sizeof(LuaObjSprite));
    if (spr == NULL) {
        return luaL_error(L, "object:add_sprite: out of memory");
    }
    void *slotItem = NULL;
    GrowHandle sprHandle = GrowList_AddHandle(&sObjSprites, &slotItem, err, sizeof(err));
    if (sprHandle == GROW_HANDLE_NONE || slotItem == NULL) {
        free(spr);
        return luaL_error(L, "object:add_sprite: %s", err);
    }

    spr->handle = sprHandle;
    spr->ownerHandle = ownerHandle;
    spr->alive = TRUE;
    spr->visible = TRUE;
    spr->worldSpace = TRUE;
    spr->autoUpdate = TRUE;
    spr->priority = 2;
    spr->oamOrder = 16;
    spr->speed = 1.0f;
    spr->scaleX = 1.0f;
    spr->scaleY = 1.0f;
    spr->ox = (f32)ox;
    spr->oy = (f32)oy;
    spr->x = (f32)(objX + ox);
    spr->y = (f32)(objY + oy);
    spr->anim = (u16)animId;
    spr->s.animId = (u16)animId;
    spr->s.variant = 0;
    spr->s.lastAnimId = 0xFFFF;
    spr->s.lastVariantId = 0xFF;
    spr->s.playbackRate = SPRITE_PLAYBACK_RATE(1.0f);
    spr->s.oamOrderBits = SPRITE_OAM_ORDER_BITS(spr->oamOrder);
    spr->s.frameFlags = FRAME_BIT_FIELD(PRIORITY, spr->priority);
    for (int h = 0; h < 16; h++) {
        spr->s.hitboxSlots[h].index = HITBOX_SLOT_EMPTY;
    }

    ((LuaObjSpriteSlot *)slotItem)->ptr = spr;

    /* Link onto owner before applying fields so error unwinding cleans it up on despawn. */
    inst = (LuaObjectInst *)GrowList_FromHandle(&sInstances, ownerHandle);
    if (inst != NULL) {
        if (inst->spritesTail != NULL) {
            inst->spritesTail->next = spr;
            inst->spritesTail = spr;
        } else {
            inst->spritesHead = spr;
            inst->spritesTail = spr;
        }
    }

    if (lua_istable(L, 2)) {
        for (size_t i = 0; i < ARRAY_COUNT(kFields); i++) {
            lua_getfield(L, 2, kFields[i]);
            if (!lua_isnil(L, -1)) {
                ObjSprite_SetField(L, spr, kFields[i], lua_gettop(L));
            }
            lua_pop(L, 1);
        }
    }

    if (updateNow) {
        ObjSprite_UpdateAnim(spr);
    }

    PushObjSpriteUd(L, sprHandle);
    return 1;
}

static int Obj_RemoveSprite(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "object:remove_sprite");
    LuaObjectInst *inst = CheckInstFromSelf(L, 1, "object:remove_sprite");
    LuaObjSpriteUd *ud = (LuaObjSpriteUd *)luaL_testudata(L, 2, MT_OBJ_SPRITE);
    if (ud == NULL) {
        lua_pushboolean(L, 0);
        return 1;
    }
    LuaObjSprite *spr = ResolveObjSprite(ud->handle);
    if (spr == NULL || spr->ownerHandle != inst->handle) {
        lua_pushboolean(L, 0);
        return 1;
    }
    ObjSprite_Destroy(spr);
    lua_pushboolean(L, 1);
    return 1;
}

static int Obj_Sprites(lua_State *L)
{
    LuaObjectInst *inst = CheckInstFromSelf(L, 1, "object:sprites");
    lua_newtable(L);
    int outIdx = lua_gettop(L);
    lua_Integer outN = 0;
    for (LuaObjSprite *spr = inst->spritesHead; spr != NULL; spr = spr->next) {
        if (spr->alive) {
            PushObjSpriteUd(L, spr->handle);
            lua_rawseti(L, outIdx, ++outN);
        }
    }
    return 1;
}

/* Syncs all attached sprites' x, y to (self.x + ox, self.y + oy). */
static int Obj_SyncSprites(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "object:sync_sprites");
    LuaObjectInst *inst = CheckInstFromSelf(L, 1, "object:sync_sprites");
    double objX = 0.0, objY = 0.0;
    if (inst->spritesHead == NULL) {
        return 0;
    }
    ReadObjXY(L, 1, &objX, &objY);
    for (LuaObjSprite *spr = inst->spritesHead; spr != NULL; spr = spr->next) {
        if (spr->alive) {
            spr->x = (f32)(objX + (double)spr->ox);
            spr->y = (f32)(objY + (double)spr->oy);
        }
    }
    return 0;
}

/* self:get_map_entity_state(): returns raw s8 EntityPlacement.x state (or nil if not map-spawned). */
static int Obj_GetMapEntityState(lua_State *L)
{
    LuaObjectInst *inst = CheckInstFromSelf(L, 1, "object:get_map_entity_state");
    if (inst->meXSlot != NULL) {
        lua_pushinteger(L, (lua_Integer)(s8)*inst->meXSlot);
    } else {
        lua_pushnil(L);
    }
    return 1;
}

/* self:set_map_entity_state(val_s8): writes raw EntityPlacement.x state (e.g. -3 = permanently collected). */
static int Obj_SetMapEntityState(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "object:set_map_entity_state");
    LuaObjectInst *inst = CheckInstFromSelf(L, 1, "object:set_map_entity_state");
    s8 state = (s8)luaL_checkinteger(L, 2);
    if (inst->meXSlot != NULL) {
        *inst->meXSlot = (u8)state;
        inst->restoreMeOnDespawn = FALSE;
    }
    return 0;
}

/* self:despawn([respawn_bool_or_opts]) */
static int Obj_Despawn(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "object:despawn");
    LuaObjectInst *inst = InstFromSelf(L, 1);
    if (inst == NULL || inst->destroyed || inst->despawning) {
        return 0;
    }
    bool32 respawn = FALSE;
    if (lua_isboolean(L, 2)) {
        respawn = lua_toboolean(L, 2) ? TRUE : FALSE;
    } else if (lua_istable(L, 2)) {
        lua_getfield(L, 2, "respawn");
        respawn = lua_toboolean(L, -1) ? TRUE : FALSE;
        lua_pop(L, 1);
    }
    inst->restoreMeOnDespawn = respawn ? TRUE : FALSE;
    if (inst->task != NULL) {
        Tasks_Kill(inst->task);
    }
    return 0;
}

static int Obj_IsAlive(lua_State *L)
{
    LuaObjectInst *inst = InstFromSelf(L, 1);
    lua_pushboolean(L, (inst != NULL && !inst->destroyed) ? 1 : 0);
    return 1;
}

static int Obj_Bounds(lua_State *L)
{
    double l, t, r, b;
    CheckInstFromSelf(L, 1, "object:bounds");
    ReadObjBounds(L, 1, &l, &t, &r, &b);
    lua_pushnumber(L, l);
    lua_pushnumber(L, t);
    lua_pushnumber(L, r);
    lua_pushnumber(L, b);
    return 4;
}

static int Obj_DistanceTo(lua_State *L)
{
    double x1, y1, x2, y2;
    CheckInstFromSelf(L, 1, "object:distance_to");
    ReadObjXY(L, 1, &x1, &y1);
    if (lua_istable(L, 2) || lua_isuserdata(L, 2)) {
        lua_getfield(L, 2, "x");
        x2 = (double)luaL_checknumber(L, -1);
        lua_pop(L, 1);
        lua_getfield(L, 2, "y");
        y2 = (double)luaL_checknumber(L, -1);
        lua_pop(L, 1);
    } else {
        x2 = (double)luaL_checknumber(L, 2);
        y2 = (double)luaL_checknumber(L, 3);
    }
    double dx = x2 - x1;
    double dy = y2 - y1;
    lua_pushnumber(L, sqrt(dx * dx + dy * dy));
    return 1;
}

static const luaL_Reg kObjMethods[] = {
    { "add_sprite", Obj_AddSprite },
    { "remove_sprite", Obj_RemoveSprite },
    { "sprites", Obj_Sprites },
    { "sync_sprites", Obj_SyncSprites },
    { "get_map_entity_state", Obj_GetMapEntityState },
    { "set_map_entity_state", Obj_SetMapEntityState },
    { "despawn", Obj_Despawn },
    { "is_alive", Obj_IsAlive },
    { "bounds", Obj_Bounds },
    { "distance_to", Obj_DistanceTo },
    { NULL, NULL },
};

static int ObjSelf_IndexL(lua_State *L)
{
    /* Upvalue 1: kObjMethods table */
    lua_pushvalue(L, 2);
    lua_rawget(L, lua_upvalueindex(1));
    if (!lua_isnil(L, -1)) {
        return 1;
    }
    lua_pop(L, 1);

    /* Fall back to self.config[key] so custom methods/tunables on the object definition table are accessible on self */
    if (lua_istable(L, 1)) {
        lua_pushliteral(L, "config");
        lua_rawget(L, 1);
        if (lua_istable(L, -1)) {
            lua_pushvalue(L, 2);
            lua_rawget(L, -2);
            return 1;
        }
        lua_pop(L, 1);
    }
    lua_pushnil(L);
    return 1;
}

/* ============================== Task_LuaObject Lifecycle ============================== */

static bool32 IsOutOfCullRange(double x, double y, double margin)
{
    double minX = (double)gCameraState.x - margin;
    double maxX = (double)gCameraState.x + (double)DISPLAY_WIDTH + margin;
    double minY = (double)gCameraState.y - margin;
    double maxY = (double)gCameraState.y + (double)DISPLAY_HEIGHT + margin;
    return (x < minX || x > maxX || y < minY || y > maxY);
}

static void Task_LuaObjectLateMain(void)
{
    LuaObjectTaskData *td = (LuaObjectTaskData *)TASK_PAYLOAD(gRunningTask);
    LuaObjectInst *inst = (LuaObjectInst *)GrowList_FromHandle(&sInstances, td->handle);
    lua_State *L = ModLua_State();

    if (inst == NULL || inst->destroyed || inst->despawning || L == NULL) {
        Tasks_Kill(gRunningTask);
        return;
    }
    if (!OBJ_DEF_OK(inst->defIdx)) {
        return;
    }
    LuaObjectDef *def = OBJ_DEF_AT(inst->defIdx);
    if (def->onLateUpdateRef == LUA_NOREF || inst->selfRef == LUA_NOREF) {
        return;
    }

    lua_rawgeti(L, LUA_REGISTRYINDEX, def->onLateUpdateRef);
    lua_rawgeti(L, LUA_REGISTRYINDEX, inst->selfRef);
    ModLua_PCall(inst->ownerMod, 1, 0, "object.on_late_update");
}

static void Task_LuaObjectLateDtor(struct TaskNode *t)
{
    LuaObjectTaskData *td = (LuaObjectTaskData *)TASK_PAYLOAD(t);
    LuaObjectInst *inst = (LuaObjectInst *)GrowList_FromHandle(&sInstances, td->handle);
    if (inst != NULL && inst->lateTask == t) {
        inst->lateTask = NULL;
    }
}

static void Task_LuaObjectMain(void)
{
    LuaObjectTaskData *td = (LuaObjectTaskData *)TASK_PAYLOAD(gRunningTask);
    GrowHandle h = td->handle;
    LuaObjectInst *inst = (LuaObjectInst *)GrowList_FromHandle(&sInstances, h);
    lua_State *L = ModLua_State();

    if (inst == NULL || inst->destroyed || L == NULL) {
        Tasks_Kill(gRunningTask);
        return;
    }
    if (!OBJ_DEF_OK(inst->defIdx)) {
        Tasks_Kill(gRunningTask);
        return;
    }

    LuaObjectDef *def = OBJ_DEF_AT(inst->defIdx);

    /* Reset per-frame sprite update/display flags before on_update. */
    for (LuaObjSprite *spr = inst->spritesHead; spr != NULL; spr = spr->next) {
        spr->updatedThisFrame = FALSE;
        spr->displayedThisFrame = FALSE;
    }

    if (def->onUpdateRef != LUA_NOREF && inst->selfRef != LUA_NOREF) {
        lua_rawgeti(L, LUA_REGISTRYINDEX, def->onUpdateRef);
        lua_rawgeti(L, LUA_REGISTRYINDEX, inst->selfRef);
        ModLua_PCall(inst->ownerMod, 1, 0, "object.on_update");
    }

    /* Re-resolve after Lua callback (may have despawned or grown sInstances). */
    inst = (LuaObjectInst *)GrowList_FromHandle(&sInstances, h);
    if (inst == NULL || inst->destroyed || inst->despawning) {
        return;
    }

    /* Region / viewport culling (same order as the GBA objects' sprite updates: EntitiesManager_IsWorldPosInRange, then EntitiesManager_IsWorldOrScreenPtActive). */
    if (inst->selfRef != LUA_NOREF) {
        lua_rawgeti(L, LUA_REGISTRYINDEX, inst->selfRef);
        int selfIdx = lua_gettop(L);
        lua_getfield(L, selfIdx, "auto_cull");
        bool32 autoCull = lua_isboolean(L, -1) ? (lua_toboolean(L, -1) ? TRUE : FALSE) : inst->autoCull;
        lua_pop(L, 1);

        if (autoCull) {
            double x = 0.0, y = 0.0;
            double sx = 0.0, sy = 0.0;
            double margin = (double)inst->cullMargin;
            lua_getfield(L, selfIdx, "cull_margin");
            if (lua_isnumber(L, -1)) {
                margin = (double)lua_tonumber(L, -1);
            }
            lua_pop(L, 1);
            /* Map entities spawn within 128px of the viewport; never cull tighter than 128px. */
            if (inst->meXSlot != NULL && margin < 128.0) {
                margin = 128.0;
            }

            ReadObjXY(L, selfIdx, &x, &y);
            bool32 outOfRange = IsOutOfCullRange(x, y, margin);
            if (outOfRange && inst->meXSlot != NULL) {
                lua_getfield(L, selfIdx, "spawn_x");
                sx = lua_isnumber(L, -1) ? (double)lua_tonumber(L, -1) : x;
                lua_pop(L, 1);
                lua_getfield(L, selfIdx, "spawn_y");
                sy = lua_isnumber(L, -1) ? (double)lua_tonumber(L, -1) : y;
                lua_pop(L, 1);
                if (sx != x || sy != y) {
                    outOfRange = IsOutOfCullRange(sx, sy, margin);
                }
            }
            if (outOfRange) {
                lua_pop(L, 1); /* self */
                inst->restoreMeOnDespawn = TRUE;
                Tasks_Kill(gRunningTask);
                return;
            }
        }
        lua_pop(L, 1); /* self */
    }

    /* Update and submit attached sprites to OAM INSIDE this object's Task during Tasks_RunAll()! */
    if (!(gCoreFlags & SYS_FLAG_GAME_PAUSED)) {
        for (LuaObjSprite *spr = inst->spritesHead; spr != NULL; spr = spr->next) {
            if (!spr->alive || !spr->autoUpdate) {
                continue;
            }
            if (!spr->updatedThisFrame) {
                ObjSprite_UpdateAnim(spr);
            }
            if (!spr->displayedThisFrame) {
                ObjSprite_Display(spr, spr->x, spr->y);
            }
        }
    }
}

static void Task_LuaObjectDtor(struct TaskNode *t)
{
    LuaObjectTaskData *td = (LuaObjectTaskData *)TASK_PAYLOAD(t);
    LuaObjectInst *inst = (LuaObjectInst *)GrowList_FromHandle(&sInstances, td->handle);
    lua_State *L = ModLua_State();
    GrowHandle h = td->handle;

    if (inst == NULL || inst->destroyed) {
        return;
    }

    inst->despawning = TRUE;
    inst->task = NULL;

    /* Destroy paired late-update task if still alive. */
    if (inst->lateTask != NULL) {
        struct TaskNode *lt = inst->lateTask;
        inst->lateTask = NULL;
        Tasks_Kill(lt);
    }

    if (L != NULL) {
        /* Call on_despawn(self) before tearing down sprites/state. */
        if (OBJ_DEF_OK(inst->defIdx)) {
            LuaObjectDef *def = OBJ_DEF_AT(inst->defIdx);
            if (def->onDespawnRef != LUA_NOREF && inst->selfRef != LUA_NOREF) {
                lua_rawgeti(L, LUA_REGISTRYINDEX, def->onDespawnRef);
                lua_rawgeti(L, LUA_REGISTRYINDEX, inst->selfRef);
                ModLua_PCall(inst->ownerMod, 1, 0, "object.on_despawn");
            }
        }

        /* Save persistent state if culled / respawning and self.persist == true. */
        if (inst->restoreMeOnDespawn && inst->persistKey != 0) {
            SavePersistentState(L, inst);
        }

        if (inst->selfRef != LUA_NOREF) {
            luaL_unref(L, LUA_REGISTRYINDEX, inst->selfRef);
            inst->selfRef = LUA_NOREF;
        }
    }

    /* Always destroy attached sprites and clear PlayerActor::sprColliding even if L == NULL. */
    DestroyAttachedSprites(L, inst);

    /* Restore EntityPlacement slot if culled or explicitly requested to respawn. */
    if (inst->meXSlot != NULL && inst->restoreMeOnDespawn) {
        *inst->meXSlot = inst->meX;
    }

    inst->destroyed = TRUE;
    GrowList_ReleaseHandle(&sInstances, h);
}

/* ============================== Public C API ============================== */

bool32 ModObjects_Has(const char *id)
{
    int idx = FindObjDef(id);
    return idx >= 0 && !OBJ_DEF_AT(idx)->disabled && !Content_IsDisabled(&gContentObjects, id);
}

bool32 ModObjects_IsModOverridden(const char *id)
{
    int idx = FindObjDef(id);
    if (idx < 0) {
        return FALSE;
    }
    LuaObjectDef *def = OBJ_DEF_AT(idx);
    if (def->disabled || Content_IsDisabled(&gContentObjects, id)) {
        return FALSE;
    }
    if (def->ownerMod >= 0) {
        return TRUE;
    }
    return (Content_AddedBy(&gContentObjects, id) > 0 || Content_ReplacedBy(&gContentObjects, id) > 0) ? TRUE : FALSE;
}

/* Internal spawn helper; optionally leaves `self` table on top of Lua stack if pushSelf == TRUE. */
static struct TaskNode *SpawnObjectInternal(const char *id, f32 worldX, f32 worldY, int propsRef, struct EntityPlacement *me, u8 *meXSlot,
                                        u8 meY, u16 regionX, u16 regionY, u8 meX, bool32 pushSelf)
{
    lua_State *L = ModLua_State();
    int defIdx = FindObjDef(id);
    LuaObjectDef *def;
    LuaObjectInst *inst = NULL;
    GrowHandle handle;
    char err[160];

    if (L == NULL || defIdx < 0) {
        if (L != NULL && propsRef != LUA_NOREF) {
            luaL_unref(L, LUA_REGISTRYINDEX, propsRef);
        }
        return NULL;
    }

    def = OBJ_DEF_AT(defIdx);
    if (def->disabled || Content_IsDisabled(&gContentObjects, id)) {
        if (propsRef != LUA_NOREF) {
            luaL_unref(L, LUA_REGISTRYINDEX, propsRef);
        }
        return NULL;
    }

    handle = GrowList_AddHandle(&sInstances, (void **)&inst, err, sizeof(err));
    if (handle == GROW_HANDLE_NONE || inst == NULL) {
        if (propsRef != LUA_NOREF) {
            luaL_unref(L, LUA_REGISTRYINDEX, propsRef);
        }
        ModLua_Log(def->ownerMod, "sa3.objects.spawn('%s'): %s", id, err);
        return NULL;
    }

    inst->handle = handle;
    inst->defIdx = defIdx;
    inst->ownerMod = def->ownerMod;
    inst->selfRef = LUA_NOREF;
    inst->spritesHead = NULL;
    inst->spritesTail = NULL;
    inst->task = NULL;
    inst->lateTask = NULL;
    inst->me = me;
    inst->meXSlot = (meXSlot != NULL) ? meXSlot : (me != NULL ? &me->x : NULL);
    inst->regionX = regionX;
    inst->regionY = regionY;
    inst->meX = meX;
    inst->meY = (me != NULL) ? me->y : meY;
    inst->persistKey = (inst->meXSlot != NULL) ? MakePersistKey(inst->meY, regionX, regionY, meX, defIdx) : 0;
    inst->cullMargin = def->defaultCullMargin;
    inst->autoCull = def->hasExplicitAutoCull ? def->defaultAutoCull : (inst->meXSlot != NULL ? TRUE : FALSE);
    inst->restoreMeOnDespawn = FALSE;
    inst->despawning = FALSE;
    inst->destroyed = FALSE;

    if (inst->meXSlot != NULL) {
        *inst->meXSlot = (u8)PLACEMENT_MARK_SPAWNED;
    }

    /* Create Task_LuaObject */
    struct TaskNode *t = Tasks_Spawn(Task_LuaObjectMain, sizeof(LuaObjectTaskData), def->priority, 0, Task_LuaObjectDtor);
    if (t == NULL) {
        if (inst->meXSlot != NULL) {
            *inst->meXSlot = meX;
        }
        if (propsRef != LUA_NOREF) {
            luaL_unref(L, LUA_REGISTRYINDEX, propsRef);
        }
        GrowList_ReleaseHandle(&sInstances, handle);
        return NULL;
    }
    ((LuaObjectTaskData *)TASK_PAYLOAD(t))->handle = handle;
    inst->task = t;

    if (def->onLateUpdateRef != LUA_NOREF) {
        u16 latePrio = (u16)((u32)def->priority + LATE_UPDATE_PRIO_DELTA);
        struct TaskNode *lt = Tasks_Spawn(Task_LuaObjectLateMain, sizeof(LuaObjectTaskData), latePrio, 0, Task_LuaObjectLateDtor);
        if (lt != NULL) {
            ((LuaObjectTaskData *)TASK_PAYLOAD(lt))->handle = handle;
            inst->lateTask = lt;
        }
    }

    /* Build plain Lua `self` table with MT_LUA_OBJECT_SELF metatable. */
    lua_newtable(L);
    int selfIdx = lua_gettop(L);
    luaL_setmetatable(L, MT_LUA_OBJECT_SELF);

    lua_pushstring(L, def->id);
    lua_setfield(L, selfIdx, "id");
    lua_pushinteger(L, (lua_Integer)handle);
    lua_setfield(L, selfIdx, "handle");
    lua_pushnumber(L, (lua_Number)worldX);
    lua_setfield(L, selfIdx, "x");
    lua_pushnumber(L, (lua_Number)worldY);
    lua_setfield(L, selfIdx, "y");
    lua_pushnumber(L, (lua_Number)worldX);
    lua_setfield(L, selfIdx, "spawn_x");
    lua_pushnumber(L, (lua_Number)worldY);
    lua_setfield(L, selfIdx, "spawn_y");
    lua_pushnumber(L, 0.0);
    lua_setfield(L, selfIdx, "vx");
    lua_pushnumber(L, 0.0);
    lua_setfield(L, selfIdx, "vy");
    lua_pushboolean(L, def->defaultPersist ? 1 : 0);
    lua_setfield(L, selfIdx, "persist");
    lua_pushboolean(L, inst->autoCull ? 1 : 0);
    lua_setfield(L, selfIdx, "auto_cull");
    lua_pushnumber(L, (lua_Number)inst->cullMargin);
    lua_setfield(L, selfIdx, "cull_margin");
    lua_pushinteger(L, (lua_Integer)regionX);
    lua_setfield(L, selfIdx, "region_x");
    lua_pushinteger(L, (lua_Integer)regionY);
    lua_setfield(L, selfIdx, "region_y");

    /* Attach definition table as self.config so overwrites are readable. */
    Content_PushDef(L, &gContentObjects, def->id);
    lua_setfield(L, selfIdx, "config");

    /* Attach props table (empty table if none given). */
    if (propsRef != LUA_NOREF) {
        lua_rawgeti(L, LUA_REGISTRYINDEX, propsRef);
        luaL_unref(L, LUA_REGISTRYINDEX, propsRef);
        if (!lua_istable(L, -1)) {
            lua_pop(L, 1);
            lua_newtable(L);
        }
    } else {
        lua_newtable(L);
    }
    int propsIdx = lua_gettop(L);
    lua_pushvalue(L, propsIdx);
    lua_setfield(L, selfIdx, "props");

    /* Restore persisted state if this map placement persisted earlier. */
    bool32 restored = RestorePersistentState(L, inst, selfIdx);
    lua_pushboolean(L, restored ? 1 : 0);
    lua_setfield(L, selfIdx, "restored");

    /* Store selfRef in registry. */
    lua_pushvalue(L, selfIdx);
    inst->selfRef = luaL_ref(L, LUA_REGISTRYINDEX);

    /* Invoke on_spawn(self, props) synchronously. */
    if (def->onSpawnRef != LUA_NOREF) {
        lua_rawgeti(L, LUA_REGISTRYINDEX, def->onSpawnRef);
        lua_pushvalue(L, selfIdx);
        lua_pushvalue(L, propsIdx);
        ModLua_PCall(inst->ownerMod, 2, 0, "object.on_spawn");
    }

    lua_remove(L, propsIdx); /* pop props */
    if (!pushSelf) {
        lua_pop(L, 1); /* pop self */
    }
    return t;
}

struct TaskNode *ModObjects_Spawn(const char *id, f32 worldX, f32 worldY, int propsRef, struct EntityPlacement *me, u16 regionX, u16 regionY, u8 meX)
{
    return SpawnObjectInternal(id, worldX, worldY, propsRef, me, me ? &me->x : NULL, me ? me->y : 0, regionX, regionY, meX, FALSE);
}

struct TaskNode *ModObjects_SpawnFromMapEntityEx(const char *id, struct EntityPlacement *me, u16 regionX, u16 regionY, u8 meX, u8 entityId,
                                             const char *variantKey, const char *variantVal, bool32 isMp)
{
    lua_State *L = ModLua_State();
    int propsRef = LUA_NOREF;
    f32 worldX, worldY;

    if (me == NULL || L == NULL || !ModObjects_Has(id)) {
        return NULL;
    }

    worldX = (f32)WORLD_FROM_REGION_TILE(meX, regionX);
    worldY = (f32)WORLD_FROM_REGION_TILE(me->y, regionY);

    /* Build props table with sdata[1..5], udata[1..5], data0..4, s0..4, u0..4, uData0..4,
     * index, entity_id, region_x, region_y, me_x, from_map_entity, mp, and optional variant prop. */
    lua_newtable(L);
    lua_newtable(L);
    for (int i = 0; i < PLACEMENT_PARAM_BYTES; i++) {
        lua_pushinteger(L, (lua_Integer)me->params.signedParams[i]);
        lua_rawseti(L, -2, i + 1);
    }
    lua_setfield(L, -2, "sdata");

    lua_newtable(L);
    for (int i = 0; i < PLACEMENT_PARAM_BYTES; i++) {
        lua_pushinteger(L, (lua_Integer)me->params.rawParams[i]);
        lua_rawseti(L, -2, i + 1);
    }
    lua_setfield(L, -2, "udata");

    for (int i = 0; i < PLACEMENT_PARAM_BYTES; i++) {
        char key[16];
        snprintf(key, sizeof(key), "data%d", i);
        lua_pushinteger(L, (lua_Integer)me->params.signedParams[i]);
        lua_setfield(L, -2, key);

        snprintf(key, sizeof(key), "s%d", i);
        lua_pushinteger(L, (lua_Integer)me->params.signedParams[i]);
        lua_setfield(L, -2, key);

        snprintf(key, sizeof(key), "u%d", i);
        lua_pushinteger(L, (lua_Integer)me->params.rawParams[i]);
        lua_setfield(L, -2, key);

        snprintf(key, sizeof(key), "uData%d", i);
        lua_pushinteger(L, (lua_Integer)me->params.rawParams[i]);
        lua_setfield(L, -2, key);
    }

    lua_pushinteger(L, (lua_Integer)me->index);
    lua_setfield(L, -2, "index");
    lua_pushinteger(L, (lua_Integer)entityId);
    lua_setfield(L, -2, "entity_id");
    lua_pushinteger(L, (lua_Integer)regionX);
    lua_setfield(L, -2, "region_x");
    lua_pushinteger(L, (lua_Integer)regionY);
    lua_setfield(L, -2, "region_y");
    lua_pushinteger(L, (lua_Integer)meX);
    lua_setfield(L, -2, "me_x");
    lua_pushboolean(L, 1);
    lua_setfield(L, -2, "from_map_entity");
    lua_pushboolean(L, isMp ? 1 : 0);
    lua_setfield(L, -2, "mp");

    if (variantKey != NULL && variantVal != NULL) {
        lua_pushstring(L, variantVal);
        lua_setfield(L, -2, variantKey);
    }

    propsRef = luaL_ref(L, LUA_REGISTRYINDEX);
    return SpawnObjectInternal(id, worldX, worldY, propsRef, me, &me->x, me->y, regionX, regionY, meX, FALSE);
}

struct TaskNode *ModObjects_SpawnFromMapEntity(const char *id, struct EntityPlacement *me, u16 regionX, u16 regionY, u8 meX)
{
    return ModObjects_SpawnFromMapEntityEx(id, me, regionX, regionY, meX, 0, NULL, NULL, FALSE);
}

struct TaskNode *ModObjects_SpawnFromItemBox(const char *id, struct EntityPlacementIndexed *me, u16 regionX, u16 regionY, u8 meX, u8 entityId)
{
    lua_State *L = ModLua_State();
    int propsRef = LUA_NOREF;
    f32 worldX, worldY;

    if (me == NULL || L == NULL || !ModObjects_Has(id)) {
        return NULL;
    }

    worldX = (f32)WORLD_FROM_REGION_TILE(meX, regionX);
    worldY = (f32)WORLD_FROM_REGION_TILE(me->y, regionY);

    lua_newtable(L);
    lua_pushinteger(L, (lua_Integer)me->index);
    lua_setfield(L, -2, "index");
    lua_pushinteger(L, (lua_Integer)entityId);
    lua_setfield(L, -2, "entity_id");
    lua_pushinteger(L, (lua_Integer)regionX);
    lua_setfield(L, -2, "region_x");
    lua_pushinteger(L, (lua_Integer)regionY);
    lua_setfield(L, -2, "region_y");
    lua_pushinteger(L, (lua_Integer)meX);
    lua_setfield(L, -2, "me_x");
    lua_pushboolean(L, 1);
    lua_setfield(L, -2, "from_map_entity");
    lua_pushboolean(L, 1);
    lua_setfield(L, -2, "is_itembox");

    propsRef = luaL_ref(L, LUA_REGISTRYINDEX);
    return SpawnObjectInternal(id, worldX, worldY, propsRef, NULL, &me->x, me->y, regionX, regionY, meX, FALSE);
}

void ModObjects_DrawAll(u16 *fb, int w, int h, bool *ioHas)
{
    lua_State *L = ModLua_State();
    if (!sObjReady || L == NULL || fb == NULL || w <= 0 || h <= 0) {
        return;
    }
    bool32 pushedCanvas = FALSE;
    int canvasIdx = 0;

    for (u32 i = 0; i < sInstances.count; i++) {
        if (!GrowList_IsLive(&sInstances, i)) {
            continue;
        }
        LuaObjectInst *inst = GROW_LIST_AT(&sInstances, LuaObjectInst, i);
        if (inst->destroyed || inst->despawning || inst->selfRef == LUA_NOREF || !OBJ_DEF_OK(inst->defIdx)) {
            continue;
        }
        LuaObjectDef *def = OBJ_DEF_AT(inst->defIdx);
        if (def->onDrawRef == LUA_NOREF) {
            continue;
        }
        if (!pushedCanvas) {
            if (ioHas != NULL && !*ioHas) {
                memset(fb, 0, (size_t)w * (size_t)h * sizeof(u16));
                *ioHas = true;
            }
            ModLuaApi_PushHud(L, fb, w, h);
            canvasIdx = lua_gettop(L);
            pushedCanvas = TRUE;
        }
        lua_rawgeti(L, LUA_REGISTRYINDEX, def->onDrawRef);
        lua_rawgeti(L, LUA_REGISTRYINDEX, inst->selfRef);
        lua_pushvalue(L, canvasIdx);
        ModLua_PCall(inst->ownerMod, 2, 0, "object.on_draw");
    }

    if (pushedCanvas) {
        lua_pop(L, 1);
        ModLuaApi_EndHudScope();
    }
}

void ModObjects_NotifyEnemyDefeated(int worldX, int worldY, struct PlayerActor *p)
{
    lua_State *L = ModLua_State();
    u32 count;
    if (!sObjReady || L == NULL || sInstances.count == 0) {
        return;
    }
    count = sInstances.count;
    for (u32 i = 0; i < count && i < sInstances.count; i++) {
        if (!GrowList_IsLive(&sInstances, i)) {
            continue;
        }
        LuaObjectInst *inst = GROW_LIST_AT(&sInstances, LuaObjectInst, i);
        if (inst == NULL || inst->destroyed || inst->despawning || inst->selfRef == LUA_NOREF || !OBJ_DEF_OK(inst->defIdx)) {
            continue;
        }
        LuaObjectDef *def = OBJ_DEF_AT(inst->defIdx);
        if (def->disabled || def->onEnemyDefeatedRef == LUA_NOREF) {
            continue;
        }
        GrowHandle h = inst->handle;
        int ownerMod = inst->ownerMod;
        lua_rawgeti(L, LUA_REGISTRYINDEX, def->onEnemyDefeatedRef);
        lua_rawgeti(L, LUA_REGISTRYINDEX, inst->selfRef);
        lua_pushinteger(L, (lua_Integer)worldX);
        lua_pushinteger(L, (lua_Integer)worldY);
        if (p != NULL) {
            ModLuaApi_PushPlayer(L, p);
        } else {
            lua_pushnil(L);
        }
        (void)h;
        ModLua_PCall(ownerMod, 4, 0, "object.on_enemy_defeated");
    }
}

u32 ModObjects_Count(const char *id)
{
    if (!sObjReady) {
        return 0;
    }
    if (id == NULL) {
        return GrowList_LiveCount(&sInstances);
    }
    int defIdx = FindObjDef(id);
    if (defIdx < 0) {
        return 0;
    }
    u32 n = 0;
    for (u32 i = 0; i < sInstances.count; i++) {
        if (!GrowList_IsLive(&sInstances, i)) {
            continue;
        }
        LuaObjectInst *inst = GROW_LIST_AT(&sInstances, LuaObjectInst, i);
        if (!inst->destroyed && inst->defIdx == defIdx) {
            n++;
        }
    }
    return n;
}

void ModObjects_OnStageUnload(void)
{
    lua_State *L = ModLua_State();
    if (!sObjReady) {
        return;
    }
    /* Destroy any still-live tasks cleanly. */
    for (u32 i = 0; i < sInstances.count; i++) {
        if (!GrowList_IsLive(&sInstances, i)) {
            continue;
        }
        LuaObjectInst *inst = GROW_LIST_AT(&sInstances, LuaObjectInst, i);
        inst->restoreMeOnDespawn = FALSE;
        if (inst->task != NULL) {
            Tasks_Kill(inst->task);
        } else if (!inst->destroyed) {
            DestroyAttachedSprites(L, inst);
            if (L != NULL && inst->selfRef != LUA_NOREF) {
                luaL_unref(L, LUA_REGISTRYINDEX, inst->selfRef);
                inst->selfRef = LUA_NOREF;
            }
            inst->destroyed = TRUE;
            GrowList_ReleaseHandle(&sInstances, inst->handle);
        }
    }
    GrowList_Clear(&sInstances);

    /* Free any orphaned object sprites defensively. */
    for (u32 i = 0; i < sObjSprites.count; i++) {
        if (!GrowList_IsLive(&sObjSprites, i)) {
            continue;
        }
        LuaObjSpriteSlot *slot = GROW_LIST_AT(&sObjSprites, LuaObjSpriteSlot, i);
        if (slot->ptr != NULL) {
            DetachSpriteFromPlayers(&slot->ptr->s);
            free(slot->ptr);
            slot->ptr = NULL;
        }
    }
    GrowList_Clear(&sObjSprites);

    if (L != NULL && sPersistTableRef != LUA_NOREF) {
        luaL_unref(L, LUA_REGISTRYINDEX, sPersistTableRef);
        sPersistTableRef = LUA_NOREF;
    }
}

void ModObjects_Reset(void)
{
    lua_State *L = ModLua_State();
    if (!sObjReady) {
        return;
    }
    ModObjects_OnStageUnload();

    if (L != NULL) {
        for (u32 i = 0; i < sObjDefs.count; i++) {
            UnrefObjDef(L, OBJ_DEF_AT(i));
        }
        if (sSa3TableRef != LUA_NOREF) {
            luaL_unref(L, LUA_REGISTRYINDEX, sSa3TableRef);
            sSa3TableRef = LUA_NOREF;
        }
    } else {
        sSa3TableRef = LUA_NOREF;
        sPersistTableRef = LUA_NOREF;
    }

    GrowList_Clear(&sObjDefs);
    NameIndex_Clear(&sObjDefIndex);
    GrowList_Clear(&sInstances);
    GrowList_Clear(&sObjSprites);
}

/* ============================== sa3.objects Runtime Lua API ============================== */

/* sa3.objects.spawn(id, x, y [, props]) -> self table or nil */
static int Objects_SpawnL(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.objects.spawn");
    const char *id = luaL_checkstring(L, 1);
    f32 x = (f32)luaL_checknumber(L, 2);
    f32 y = (f32)luaL_checknumber(L, 3);
    int propsRef = LUA_NOREF;

    int defIdx = FindObjDef(id);
    if (defIdx < 0) {
        return luaL_error(L, "sa3.objects.spawn: unknown object '%s'", id);
    }
    if (OBJ_DEF_AT(defIdx)->disabled || Content_IsDisabled(&gContentObjects, id)) {
        lua_pushnil(L);
        return 1;
    }

    if (!lua_isnoneornil(L, 4)) {
        luaL_checktype(L, 4, LUA_TTABLE);
        lua_pushvalue(L, 4);
        propsRef = luaL_ref(L, LUA_REGISTRYINDEX);
    }

    struct TaskNode *t = SpawnObjectInternal(id, x, y, propsRef, NULL, NULL, 0, 0, 0, 0, TRUE);
    if (t == NULL) {
        lua_pushnil(L);
        return 1;
    }
    return 1;
}

/* sa3.objects.find(id_or_predicate) -> self table or nil */
static int Objects_FindL(lua_State *L)
{
    EnsureObjects();
    if (lua_type(L, 1) == LUA_TSTRING) {
        const char *id = lua_tostring(L, 1);
        int defIdx = FindObjDef(id);
        if (defIdx < 0) {
            lua_pushnil(L);
            return 1;
        }
        for (u32 i = 0; i < sInstances.count; i++) {
            if (!GrowList_IsLive(&sInstances, i)) continue;
            LuaObjectInst *inst = GROW_LIST_AT(&sInstances, LuaObjectInst, i);
            if (!inst->destroyed && inst->defIdx == defIdx && inst->selfRef != LUA_NOREF) {
                lua_rawgeti(L, LUA_REGISTRYINDEX, inst->selfRef);
                return 1;
            }
        }
        lua_pushnil(L);
        return 1;
    }
    if (lua_isfunction(L, 1)) {
        for (u32 i = 0; i < sInstances.count; i++) {
            if (!GrowList_IsLive(&sInstances, i)) continue;
            LuaObjectInst *inst = GROW_LIST_AT(&sInstances, LuaObjectInst, i);
            if (inst->destroyed || inst->selfRef == LUA_NOREF) continue;
            lua_pushvalue(L, 1);
            lua_rawgeti(L, LUA_REGISTRYINDEX, inst->selfRef);
            lua_call(L, 1, 1);
            bool32 matched = lua_toboolean(L, -1) ? TRUE : FALSE;
            lua_pop(L, 1);
            if (matched) {
                lua_rawgeti(L, LUA_REGISTRYINDEX, inst->selfRef);
                return 1;
            }
        }
        lua_pushnil(L);
        return 1;
    }
    return luaL_argerror(L, 1, "expected object id string or predicate function");
}

/* Helper shared by sa3.objects.query_rect and sa3.collision.entities_in_rect */
static int QueryObjectsInRect(lua_State *L, double rx, double ry, double rw, double rh, const char *filterId)
{
    int filterDef = -1;
    double rLeft = rx;
    double rTop = ry;
    double rRight = rx + rw;
    double rBottom = ry + rh;

    if (rRight < rLeft) {
        double tmp = rLeft;
        rLeft = rRight;
        rRight = tmp;
    }
    if (rBottom < rTop) {
        double tmp = rTop;
        rTop = rBottom;
        rBottom = tmp;
    }

    EnsureObjects();
    lua_newtable(L);
    int outIdx = lua_gettop(L);

    if (filterId != NULL) {
        filterDef = FindObjDef(filterId);
        if (filterDef < 0) {
            return 1;
        }
    }

    lua_Integer n = 0;
    for (u32 i = 0; i < sInstances.count; i++) {
        if (!GrowList_IsLive(&sInstances, i)) continue;
        LuaObjectInst *inst = GROW_LIST_AT(&sInstances, LuaObjectInst, i);
        if (inst->destroyed || inst->selfRef == LUA_NOREF) continue;
        if (filterDef >= 0 && inst->defIdx != filterDef) continue;

        lua_rawgeti(L, LUA_REGISTRYINDEX, inst->selfRef);
        double ol, ot, or_, ob;
        ReadObjBounds(L, -1, &ol, &ot, &or_, &ob);
        if (ol <= rRight && or_ >= rLeft && ot <= rBottom && ob >= rTop) {
            lua_rawseti(L, outIdx, ++n);
        } else {
            lua_pop(L, 1);
        }
    }
    return 1;
}

/* sa3.objects.query_rect(x, y, w, h [, filter_id]) -> { obj1, ... } */
static int Objects_QueryRectL(lua_State *L)
{
    double x = (double)luaL_checknumber(L, 1);
    double y = (double)luaL_checknumber(L, 2);
    double w = (double)luaL_checknumber(L, 3);
    double h = (double)luaL_checknumber(L, 4);
    const char *filterId = luaL_optstring(L, 5, NULL);
    return QueryObjectsInRect(L, x, y, w, h, filterId);
}

/* sa3.objects.count([id]) -> integer */
static int Objects_CountL(lua_State *L)
{
    const char *id = luaL_optstring(L, 1, NULL);
    lua_pushinteger(L, (lua_Integer)ModObjects_Count(id));
    return 1;
}

/* sa3.objects.all([id]) -> { obj1, ... } */
static int Objects_AllL(lua_State *L)
{
    const char *id = luaL_optstring(L, 1, NULL);
    int filterDef = -1;
    EnsureObjects();
    lua_newtable(L);
    int outIdx = lua_gettop(L);

    if (id != NULL) {
        filterDef = FindObjDef(id);
        if (filterDef < 0) {
            return 1;
        }
    }

    lua_Integer n = 0;
    for (u32 i = 0; i < sInstances.count; i++) {
        if (!GrowList_IsLive(&sInstances, i)) continue;
        LuaObjectInst *inst = GROW_LIST_AT(&sInstances, LuaObjectInst, i);
        if (inst->destroyed || inst->selfRef == LUA_NOREF) continue;
        if (filterDef >= 0 && inst->defIdx != filterDef) continue;
        lua_rawgeti(L, LUA_REGISTRYINDEX, inst->selfRef);
        lua_rawseti(L, outIdx, ++n);
    }
    return 1;
}

/* ============================== sa3.collision ============================== */

static int ActivePlayerCount(void)
{
    if (PLAY_MODE_IS_LINKED(gStageData.playMode)) {
        return MULTI_ROSTER_SIZE;
    }
    return SOLO_TEAM_SIZE;
}

/* sa3.collision.floor_dist(x, y [, layer [, max_dist]]) -> dist, angle */
static int Coll_FloorDist(lua_State *L)
{
    s32 x = (s32)floor((double)luaL_checknumber(L, 1));
    s32 y = (s32)floor((double)luaL_checknumber(L, 2));
    s32 layer = (s32)luaL_optinteger(L, 3, 0) & 1;
    s32 maxDist = (s32)luaL_optinteger(L, 4, 32);
    u8 angle = 0;
    s32 dist;

    if (gTerrainActiveCollision == NULL) {
        lua_pushinteger(L, maxDist);
        lua_pushinteger(L, 0);
        return 2;
    }
    if (maxDist > 16) {
        dist = Terrain_ScanSurfaceDistanceFar(y, x, layer, 8, &angle, Terrain_ProbeTileAngleAlongY);
    } else {
        dist = Terrain_ScanSurfaceDistance(y, x, layer, 8, &angle, Terrain_ProbeTileAngleAlongY);
    }
    lua_pushinteger(L, (lua_Integer)dist);
    lua_pushinteger(L, (lua_Integer)angle);
    return 2;
}

/* sa3.collision.ceil_dist(x, y [, layer [, max_dist]]) -> dist, angle */
static int Coll_CeilDist(lua_State *L)
{
    s32 x = (s32)floor((double)luaL_checknumber(L, 1));
    s32 y = (s32)floor((double)luaL_checknumber(L, 2));
    s32 layer = (s32)luaL_optinteger(L, 3, 0) & 1;
    s32 maxDist = (s32)luaL_optinteger(L, 4, 32);
    u8 angle = 0;
    s32 dist;

    if (gTerrainActiveCollision == NULL) {
        lua_pushinteger(L, maxDist);
        lua_pushinteger(L, 0);
        return 2;
    }
    if (maxDist > 16) {
        dist = Terrain_ScanSurfaceDistanceFar(y, x, layer, -8, &angle, Terrain_ProbeTileAngleAlongY);
    } else {
        dist = Terrain_ScanSurfaceDistance(y, x, layer, -8, &angle, Terrain_ProbeTileAngleAlongY);
    }
    lua_pushinteger(L, (lua_Integer)dist);
    lua_pushinteger(L, (lua_Integer)angle);
    return 2;
}

/* sa3.collision.wall_dist(x, y, dir [, layer]) -> dist, angle
 * dir: +1 / "right" or -1 / "left" */
static int Coll_WallDist(lua_State *L)
{
    s32 x = (s32)floor((double)luaL_checknumber(L, 1));
    s32 y = (s32)floor((double)luaL_checknumber(L, 2));
    s32 step = 8;
    if (lua_type(L, 3) == LUA_TSTRING) {
        const char *s = lua_tostring(L, 3);
        if (strcmp(s, "left") == 0) {
            step = -8;
        } else if (strcmp(s, "right") == 0) {
            step = 8;
        } else {
            return luaL_argerror(L, 3, "dir must be \"left\", \"right\", -1, or +1");
        }
    } else {
        lua_Number d = luaL_checknumber(L, 3);
        step = (d < 0) ? -8 : 8;
    }
    s32 layer = (s32)luaL_optinteger(L, 4, 0) & 1;
    u8 angle = 0;
    s32 dist;

    if (gTerrainActiveCollision == NULL) {
        lua_pushinteger(L, 32);
        lua_pushinteger(L, 0);
        return 2;
    }
    dist = Terrain_ScanSurfaceDistance(x, y, layer, step, &angle, Terrain_ProbeTileAngleAlongX);
    lua_pushinteger(L, (lua_Integer)dist);
    lua_pushinteger(L, (lua_Integer)angle);
    return 2;
}

static bool32 IsTerrainPointSolid(s32 ix, s32 iy, s32 layer, u8 *outAngle)
{
    u8 angle = 0;
    s32 d = Terrain_ProbeTileAngleAlongY(iy, ix, layer, &angle);
    if (outAngle != NULL) {
        *outAngle = angle;
    }
    if (d == 0) {
        return FALSE;
    }
    s32 localY = iy & 7;
    if (d > 0) {
        /* Floor column: bottom `d` pixels of the 8px tile are solid (d == 8 -> full tile). */
        return (localY >= (8 - d)) ? TRUE : FALSE;
    }
    /* Ceiling column (d in -7..-1): top `-d` pixels of the 8px tile are solid. */
    return (localY < (-d)) ? TRUE : FALSE;
}

/* sa3.collision.raycast(x0, y0, x1, y1 [, layer [, step]]) -> hit, hx, hy, dist, angle */
static int Coll_Raycast(lua_State *L)
{
    double x0 = (double)luaL_checknumber(L, 1);
    double y0 = (double)luaL_checknumber(L, 2);
    double x1 = (double)luaL_checknumber(L, 3);
    double y1 = (double)luaL_checknumber(L, 4);
    s32 layer = (s32)luaL_optinteger(L, 5, 0) & 1;
    double step = (double)luaL_optnumber(L, 6, 4.0);
    if (step < 1.0) step = 1.0;

    if (gTerrainActiveCollision == NULL) {
        lua_pushboolean(L, 0);
        return 1;
    }

    double dx = x1 - x0;
    double dy = y1 - y0;
    double total = sqrt(dx * dx + dy * dy);
    if (total < 1e-6) {
        u8 angle = 0;
        if (IsTerrainPointSolid((s32)floor(x0), (s32)floor(y0), layer, &angle)) {
            lua_pushboolean(L, 1);
            lua_pushnumber(L, x0);
            lua_pushnumber(L, y0);
            lua_pushnumber(L, 0.0);
            lua_pushinteger(L, (lua_Integer)angle);
            return 5;
        }
        lua_pushboolean(L, 0);
        return 1;
    }

    int steps = (int)ceil(total / step);
    if (steps > 4096) steps = 4096;
    double ux = dx / total;
    double uy = dy / total;

    for (int i = 0; i <= steps; i++) {
        double dist = (double)i * step;
        if (dist > total) dist = total;
        double px = x0 + ux * dist;
        double py = y0 + uy * dist;
        u8 angle = 0;
        if (IsTerrainPointSolid((s32)floor(px), (s32)floor(py), layer, &angle)) {
            lua_pushboolean(L, 1);
            lua_pushnumber(L, px);
            lua_pushnumber(L, py);
            lua_pushnumber(L, dist);
            lua_pushinteger(L, (lua_Integer)angle);
            return 5;
        }
    }

    lua_pushboolean(L, 0);
    return 1;
}

/* sa3.collision.overlap_rect(ax, ay, aw, ah, bx, by, bw, bh) -> bool */
static int Coll_OverlapRect(lua_State *L)
{
    double ax = (double)luaL_checknumber(L, 1);
    double ay = (double)luaL_checknumber(L, 2);
    double aw = (double)luaL_checknumber(L, 3);
    double ah = (double)luaL_checknumber(L, 4);
    double bx = (double)luaL_checknumber(L, 5);
    double by = (double)luaL_checknumber(L, 6);
    double bw = (double)luaL_checknumber(L, 7);
    double bh = (double)luaL_checknumber(L, 8);

    double al = (aw >= 0) ? ax : ax + aw;
    double ar = (aw >= 0) ? ax + aw : ax;
    double at = (ah >= 0) ? ay : ay + ah;
    double ab = (ah >= 0) ? ay + ah : ay;

    double bl = (bw >= 0) ? bx : bx + bw;
    double br = (bw >= 0) ? bx + bw : bx;
    double bt = (bh >= 0) ? by : by + bh;
    double bb = (bh >= 0) ? by + bh : by;

    bool32 hit = (al <= br && ar >= bl && at <= bb && ab >= bt);
    lua_pushboolean(L, hit ? 1 : 0);
    return 1;
}

/* sa3.collision.overlap_circle(ax, ay, ar, bx, by, br) -> bool
 * Also accepts 7 args: (cx, cy, cr, rx, ry, rw, rh) for circle-vs-rect. */
static int Coll_OverlapCircle(lua_State *L)
{
    if (lua_gettop(L) >= 7) {
        double cx = (double)luaL_checknumber(L, 1);
        double cy = (double)luaL_checknumber(L, 2);
        double cr = (double)luaL_checknumber(L, 3);
        double rx = (double)luaL_checknumber(L, 4);
        double ry = (double)luaL_checknumber(L, 5);
        double rw = (double)luaL_checknumber(L, 6);
        double rh = (double)luaL_checknumber(L, 7);
        double rl = (rw >= 0) ? rx : rx + rw;
        double rr = (rw >= 0) ? rx + rw : rx;
        double rt = (rh >= 0) ? ry : ry + rh;
        double rb = (rh >= 0) ? ry + rh : ry;
        double nearX = (cx < rl) ? rl : ((cx > rr) ? rr : cx);
        double nearY = (cy < rt) ? rt : ((cy > rb) ? rb : cy);
        double dx = cx - nearX;
        double dy = cy - nearY;
        lua_pushboolean(L, (dx * dx + dy * dy <= cr * cr) ? 1 : 0);
        return 1;
    }

    double ax = (double)luaL_checknumber(L, 1);
    double ay = (double)luaL_checknumber(L, 2);
    double ar = (double)luaL_checknumber(L, 3);
    double bx = (double)luaL_checknumber(L, 4);
    double by = (double)luaL_checknumber(L, 5);
    double br = (double)luaL_checknumber(L, 6);
    double dx = ax - bx;
    double dy = ay - by;
    double sum = ar + br;
    lua_pushboolean(L, (dx * dx + dy * dy <= sum * sum) ? 1 : 0);
    return 1;
}

/* sa3.collision.overlap_line(x1, y1, x2, y2, x3, y3, x4, y4) -> hit [, ix, iy, t] */
static int Coll_OverlapLine(lua_State *L)
{
    double x1 = (double)luaL_checknumber(L, 1);
    double y1 = (double)luaL_checknumber(L, 2);
    double x2 = (double)luaL_checknumber(L, 3);
    double y2 = (double)luaL_checknumber(L, 4);
    double x3 = (double)luaL_checknumber(L, 5);
    double y3 = (double)luaL_checknumber(L, 6);
    double x4 = (double)luaL_checknumber(L, 7);
    double y4 = (double)luaL_checknumber(L, 8);

    double rX = x2 - x1;
    double rY = y2 - y1;
    double sX = x4 - x3;
    double sY = y4 - y3;
    double denom = rX * sY - rY * sX;
    if (fabs(denom) < 1e-9) {
        lua_pushboolean(L, 0);
        return 1;
    }
    double qpX = x3 - x1;
    double qpY = y3 - y1;
    double t = (qpX * sY - qpY * sX) / denom;
    double u = (qpX * rY - qpY * rX) / denom;

    if (t >= 0.0 && t <= 1.0 && u >= 0.0 && u <= 1.0) {
        lua_pushboolean(L, 1);
        lua_pushnumber(L, x1 + t * rX);
        lua_pushnumber(L, y1 + t * rY);
        lua_pushnumber(L, t);
        return 4;
    }
    lua_pushboolean(L, 0);
    return 1;
}

/* sa3.collision.players_in_rect(x, y, w, h) -> { player1, ... }
 * Always tests against each player's live collision box in force (player.collision). */
static int Coll_PlayersInRect(lua_State *L)
{
    double rx = (double)luaL_checknumber(L, 1);
    double ry = (double)luaL_checknumber(L, 2);
    double rw = (double)luaL_checknumber(L, 3);
    double rh = (double)luaL_checknumber(L, 4);
    double rLeft = (rw >= 0) ? rx : rx + rw;
    double rRight = (rw >= 0) ? rx + rw : rx;
    double rTop = (rh >= 0) ? ry : ry + rh;
    double rBottom = (rh >= 0) ? ry + rh : ry;

    int count = ActivePlayerCount();
    lua_newtable(L);
    int outIdx = lua_gettop(L);
    lua_Integer n = 0;

    for (int i = 0; i < count; i++) {
        PlayerActor *p = &gPlayers[i];
        double px = Q8_TO_F(p->qWorldX);
        double py = Q8_TO_F(p->qWorldY);
        double hw = (double)(p->spriteOffsetX > 0 ? p->spriteOffsetX : 8);
        double hh = (double)(p->spriteOffsetY > 0 ? p->spriteOffsetY : 16);
        if (px - hw <= rRight && px + hw >= rLeft && py - hh <= rBottom && py + hh >= rTop) {
            ModLuaApi_PushPlayer(L, p);
            lua_rawseti(L, outIdx, ++n);
        }
    }
    return 1;
}

/* sa3.collision.entities_in_rect(x, y, w, h [, filter_id]) -> { obj1, ... } */
static int Coll_EntitiesInRect(lua_State *L)
{
    double x = (double)luaL_checknumber(L, 1);
    double y = (double)luaL_checknumber(L, 2);
    double w = (double)luaL_checknumber(L, 3);
    double h = (double)luaL_checknumber(L, 4);
    const char *filterId = luaL_optstring(L, 5, NULL);
    return QueryObjectsInRect(L, x, y, w, h, filterId);
}

/* Helper: reads box table { x, y, w, h } or { left, top, right, bottom }. */
static bool32 ReadBoxTable(lua_State *L, int idx, double *left, double *top, double *right, double *bottom)
{
    idx = lua_absindex(L, idx);
    lua_getfield(L, idx, "left");
    if (lua_isnumber(L, -1)) {
        *left = (double)lua_tonumber(L, -1);
        lua_pop(L, 1);
        lua_getfield(L, idx, "top");
        *top = (double)luaL_checknumber(L, -1);
        lua_pop(L, 1);
        lua_getfield(L, idx, "right");
        *right = (double)luaL_checknumber(L, -1);
        lua_pop(L, 1);
        lua_getfield(L, idx, "bottom");
        *bottom = (double)luaL_checknumber(L, -1);
        lua_pop(L, 1);
        return TRUE;
    }
    lua_pop(L, 1);

    lua_getfield(L, idx, "x");
    if (!lua_isnumber(L, -1)) {
        lua_pop(L, 1);
        return FALSE;
    }
    double x = (double)lua_tonumber(L, -1);
    lua_pop(L, 1);
    lua_getfield(L, idx, "y");
    double y = (double)luaL_checknumber(L, -1);
    lua_pop(L, 1);
    lua_getfield(L, idx, "w");
    double w = lua_isnumber(L, -1) ? (double)lua_tonumber(L, -1) : 0.0;
    lua_pop(L, 1);
    if (w == 0.0) {
        lua_getfield(L, idx, "width");
        w = lua_isnumber(L, -1) ? (double)lua_tonumber(L, -1) : 0.0;
        lua_pop(L, 1);
    }
    lua_getfield(L, idx, "h");
    double h = lua_isnumber(L, -1) ? (double)lua_tonumber(L, -1) : 0.0;
    lua_pop(L, 1);
    if (h == 0.0) {
        lua_getfield(L, idx, "height");
        h = lua_isnumber(L, -1) ? (double)lua_tonumber(L, -1) : 0.0;
        lua_pop(L, 1);
    }

    *left = (w >= 0) ? x : x + w;
    *right = (w >= 0) ? x + w : x;
    *top = (h >= 0) ? y : y + h;
    *bottom = (h >= 0) ? y + h : y;
    return TRUE;
}

/*
 * sa3.collision.resolve_solid(player, box_or_height_fn [, opts])
 *
 * Uses player.collision (p->spriteOffsetX, p->spriteOffsetY) per owner requirement #9.
 * Opts:
 *   one_way (bool, default false): top-solid only
 *   carry_x, carry_y (numbers, default 0): moving platform delta for rider
 *   apply (bool, default true): whether to apply position/velocity/movestate updates
 * Returns contact table { side, riding, overlap_x, overlap_y, surface_y } or nil.
 */
static int Coll_ResolveSolid(lua_State *L)
{
    PlayerActor *p = ModLuaApi_CheckPlayer(L, 1);
    bool32 oneWay = FALSE;
    bool32 apply = TRUE;
    double carryX = 0.0;
    double carryY = 0.0;

    if (!lua_isnoneornil(L, 3)) {
        luaL_checktype(L, 3, LUA_TTABLE);
        lua_getfield(L, 3, "one_way");
        if (!lua_isnil(L, -1)) oneWay = lua_toboolean(L, -1) ? TRUE : FALSE;
        lua_pop(L, 1);

        lua_getfield(L, 3, "apply");
        if (!lua_isnil(L, -1)) apply = lua_toboolean(L, -1) ? TRUE : FALSE;
        lua_pop(L, 1);

        lua_getfield(L, 3, "carry_x");
        if (lua_isnumber(L, -1)) carryX = (double)lua_tonumber(L, -1);
        lua_pop(L, 1);

        lua_getfield(L, 3, "carry_y");
        if (lua_isnumber(L, -1)) carryY = (double)lua_tonumber(L, -1);
        lua_pop(L, 1);
    }

    if (apply) {
        ModLua_DenyInAudioScope(L, "sa3.collision.resolve_solid");
    }

    double px = Q8_TO_F(p->qWorldX);
    double py = Q8_TO_F(p->qWorldY);
    double vx = Q8_TO_F(p->qSpeedAirX);
    double vy = Q8_TO_F(p->qSpeedAirY);
    double hw = (double)(p->spriteOffsetX > 0 ? p->spriteOffsetX : 8);
    double hh = (double)(p->spriteOffsetY > 0 ? p->spriteOffsetY : 16);

    /* Case 1: height function fn(px) -> surface_y [, bottom_y] */
    if (lua_isfunction(L, 2)) {
        lua_pushvalue(L, 2);
        lua_pushnumber(L, px);
        lua_call(L, 1, 2);
        if (!lua_isnumber(L, -2)) {
            lua_pop(L, 2);
            lua_pushnil(L);
            return 1;
        }
        double surfY = (double)lua_tonumber(L, -2);
        bool32 hasBottom = lua_isnumber(L, -1);
        double botY = hasBottom ? (double)lua_tonumber(L, -1) : surfY + 16.0;
        lua_pop(L, 2);

        double feetY = py + hh;
        double prevFeetY = feetY - vy;
        /* Top landing check */
        if (vy >= 0.0 && feetY >= surfY && prevFeetY <= surfY + 8.0) {
            double ovY = feetY - surfY;
            if (apply) {
                p->qWorldX = F_TO_Q8(px + carryX);
                p->qWorldY = F_TO_Q8(surfY - hh + carryY);
                p->qSpeedAirY = 0;
                p->moveState &= ~MOVE_FLAG_IN_AIR;
                p->moveState |= MOVE_FLAG_ON_ENTITY;
            }
            lua_newtable(L);
            lua_pushstring(L, "top");
            lua_setfield(L, -2, "side");
            lua_pushboolean(L, 1);
            lua_setfield(L, -2, "riding");
            lua_pushnumber(L, 0.0);
            lua_setfield(L, -2, "overlap_x");
            lua_pushnumber(L, ovY);
            lua_setfield(L, -2, "overlap_y");
            lua_pushnumber(L, surfY);
            lua_setfield(L, -2, "surface_y");
            return 1;
        }
        /* Optional bottom bonk when not one_way and bottom_y provided */
        if (!oneWay && hasBottom && vy < 0.0) {
            double headY = py - hh;
            if (headY <= botY && feetY > botY) {
                double ovY = botY - headY;
                if (apply) {
                    p->qWorldY = F_TO_Q8(botY + hh);
                    p->qSpeedAirY = 0;
                }
                lua_newtable(L);
                lua_pushstring(L, "bottom");
                lua_setfield(L, -2, "side");
                lua_pushboolean(L, 0);
                lua_setfield(L, -2, "riding");
                lua_pushnumber(L, 0.0);
                lua_setfield(L, -2, "overlap_x");
                lua_pushnumber(L, ovY);
                lua_setfield(L, -2, "overlap_y");
                lua_pushnumber(L, botY);
                lua_setfield(L, -2, "surface_y");
                return 1;
            }
        }
        lua_pushnil(L);
        return 1;
    }

    /* Case 2: solid box table { x, y, w, h } or { left, top, right, bottom } */
    double bl, bt, br, bb;
    if (!lua_istable(L, 2) || !ReadBoxTable(L, 2, &bl, &bt, &br, &bb)) {
        return luaL_argerror(L, 2, "expected box table {x,y,w,h}/{left,top,right,bottom} or height function");
    }

    double pl = px - hw;
    double pr = px + hw;
    double pt = py - hh;
    double pb = py + hh;

    if (pr <= bl || pl >= br || pb <= bt || pt >= bb) {
        lua_pushnil(L);
        return 1;
    }

    double penLeft = pr - bl;   /* player pushing into left face */
    double penRight = br - pl;  /* player pushing into right face */
    double penTop = pb - bt;    /* player landing on top face */
    double penBottom = bb - pt; /* player hitting bottom face */

    if (oneWay) {
        double prevFeetY = pb - vy;
        if (vy >= 0.0 && prevFeetY <= bt + 8.0) {
            if (apply) {
                p->qWorldX = F_TO_Q8(px + carryX);
                p->qWorldY = F_TO_Q8(bt - hh + carryY);
                p->qSpeedAirY = 0;
                p->moveState &= ~MOVE_FLAG_IN_AIR;
                p->moveState |= MOVE_FLAG_ON_ENTITY;
            }
            lua_newtable(L);
            lua_pushstring(L, "top");
            lua_setfield(L, -2, "side");
            lua_pushboolean(L, 1);
            lua_setfield(L, -2, "riding");
            lua_pushnumber(L, 0.0);
            lua_setfield(L, -2, "overlap_x");
            lua_pushnumber(L, penTop);
            lua_setfield(L, -2, "overlap_y");
            lua_pushnumber(L, bt);
            lua_setfield(L, -2, "surface_y");
            return 1;
        }
        lua_pushnil(L);
        return 1;
    }

    /* Full 4-sided solid resolution: pick minimum penetration axis. */
    double minX = (penLeft < penRight) ? penLeft : penRight;
    double minY = (penTop < penBottom) ? penTop : penBottom;
    const char *side;
    bool32 riding = FALSE;
    double ovX = 0.0, ovY = 0.0, surfY = bt;

    if (minY <= minX) {
        if (penTop <= penBottom) {
            side = "top";
            riding = TRUE;
            ovY = penTop;
            surfY = bt;
            if (apply) {
                p->qWorldX = F_TO_Q8(px + carryX);
                p->qWorldY = F_TO_Q8(bt - hh + carryY);
                if (vy > 0.0) p->qSpeedAirY = 0;
                p->moveState &= ~MOVE_FLAG_IN_AIR;
                p->moveState |= MOVE_FLAG_ON_ENTITY;
            }
        } else {
            side = "bottom";
            ovY = penBottom;
            surfY = bb;
            if (apply) {
                p->qWorldY = F_TO_Q8(bb + hh);
                if (vy < 0.0) p->qSpeedAirY = 0;
            }
        }
    } else {
        if (penLeft <= penRight) {
            side = "left";
            ovX = penLeft;
            if (apply) {
                p->qWorldX = F_TO_Q8(bl - hw);
                if (vx > 0.0) {
                    p->qSpeedAirX = 0;
                    p->qSpeedGround = 0;
                }
            }
        } else {
            side = "right";
            ovX = penRight;
            if (apply) {
                p->qWorldX = F_TO_Q8(br + hw);
                if (vx < 0.0) {
                    p->qSpeedAirX = 0;
                    p->qSpeedGround = 0;
                }
            }
        }
    }

    lua_newtable(L);
    lua_pushstring(L, side);
    lua_setfield(L, -2, "side");
    lua_pushboolean(L, riding ? 1 : 0);
    lua_setfield(L, -2, "riding");
    lua_pushnumber(L, ovX);
    lua_setfield(L, -2, "overlap_x");
    lua_pushnumber(L, ovY);
    lua_setfield(L, -2, "overlap_y");
    lua_pushnumber(L, surfY);
    lua_setfield(L, -2, "surface_y");
    return 1;
}

/* ============================== sa3.rng ============================== */

static int Rng_Next(lua_State *L)
{
    u32 v = (u32)LCG_NEXT_U32();
    lua_pushinteger(L, (lua_Integer)v);
    return 1;
}

static int Rng_Range(lua_State *L)
{
    lua_Integer lo = luaL_checkinteger(L, 1);
    lua_Integer hi = luaL_checkinteger(L, 2);
    if (lo > hi) {
        return luaL_error(L, "sa3.rng.range: min (%lld) > max (%lld)", (long long)lo, (long long)hi);
    }
    if (lo == hi) {
        lua_pushinteger(L, lo);
        return 1;
    }
    u64 span = (u64)(hi - lo) + 1ULL;
    u32 r = (u32)LCG_NEXT_U32();
    lua_pushinteger(L, lo + (lua_Integer)((u64)r % span));
    return 1;
}

static int Rng_Float(lua_State *L)
{
    u32 r = (u32)LCG_NEXT_U32();
    lua_pushnumber(L, (lua_Number)((double)r / 4294967296.0));
    return 1;
}

static int Rng_State(lua_State *L)
{
    lua_pushinteger(L, (lua_Integer)gRngState);
    return 1;
}

static int Rng_Seed(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.rng.seed");
    gRngState = (u32)luaL_checkinteger(L, 1);
    return 0;
}

/* ============================== sa3.mp ============================== */

static int Mp_IsMultiplayer(lua_State *L)
{
    lua_pushboolean(L, PLAY_MODE_IS_LINKED(gStageData.playMode) ? 1 : 0);
    return 1;
}

static int Mp_Mode(lua_State *L)
{
    switch (gStageData.playMode) {
        case GAME_MODE_MP_STORY_COOP:
            lua_pushstring(L, "coop");
            break;
        case GAME_MODE_MP_MULTI_PACK:
            lua_pushstring(L, "vs");
            break;
        case PLAY_MODE_MP_ONE_CART:
            lua_pushstring(L, "single_pak");
            break;
        default:
            lua_pushstring(L, "single");
            break;
    }
    return 1;
}

static int Mp_PlayerCount(lua_State *L)
{
    lua_pushinteger(L, (lua_Integer)ActivePlayerCount());
    return 1;
}

static int Mp_LocalPlayerIndex(lua_State *L)
{
    lua_pushinteger(L, (lua_Integer)gStageData.playerIndex);
    return 1;
}

static int Mp_IsHost(lua_State *L)
{
    if (!PLAY_MODE_IS_LINKED(gStageData.playMode)) {
        lua_pushboolean(L, 1);
        return 1;
    }
    lua_pushboolean(L, (gStageData.playerIndex == 0) ? 1 : 0);
    return 1;
}

/* ============================== sa3.players ============================== */

static int Players_All(lua_State *L)
{
    int count = ActivePlayerCount();
    lua_newtable(L);
    for (int i = 0; i < count; i++) {
        ModLuaApi_PushPlayer(L, &gPlayers[i]);
        lua_rawseti(L, -2, i + 1);
    }
    return 1;
}

static int Players_Count(lua_State *L)
{
    lua_pushinteger(L, (lua_Integer)ActivePlayerCount());
    return 1;
}

static int Players_Get(lua_State *L)
{
    lua_Integer idx = luaL_checkinteger(L, 1);
    int count = ActivePlayerCount();
    if (idx < 0 || idx >= count) {
        lua_pushnil(L);
        return 1;
    }
    ModLuaApi_PushPlayer(L, &gPlayers[idx]);
    return 1;
}

static int Players_Nearest(lua_State *L)
{
    double x = (double)luaL_checknumber(L, 1);
    double y = (double)luaL_checknumber(L, 2);
    bool32 includeDead = lua_toboolean(L, 3) ? TRUE : FALSE;
    int count = ActivePlayerCount();
    PlayerActor *best = NULL;
    double bestDistSq = 0.0;

    for (int i = 0; i < count; i++) {
        PlayerActor *p = &gPlayers[i];
        if (!includeDead && (p->moveState & MOVE_FLAG_DEAD)) {
            continue;
        }
        double dx = Q8_TO_F(p->qWorldX) - x;
        double dy = Q8_TO_F(p->qWorldY) - y;
        double d2 = dx * dx + dy * dy;
        if (best == NULL || d2 < bestDistSq) {
            best = p;
            bestDistSq = d2;
        }
    }
    if (best == NULL) {
        lua_pushnil(L);
        return 1;
    }
    ModLuaApi_PushPlayer(L, best);
    lua_pushnumber(L, sqrt(bestDistSq));
    return 2;
}

/* ============================== GBA Stage / Math / Audio Object Helpers ============================== */

static int Objects_CosL(lua_State *L)
{
    s32 a = (s32)luaL_checkinteger(L, 1);
    lua_pushinteger(L, (lua_Integer)COS_AS_Q8(a));
    return 1;
}

static int Objects_SinL(lua_State *L)
{
    s32 a = (s32)luaL_checkinteger(L, 1);
    lua_pushinteger(L, (lua_Integer)SIN_AS_Q8(a));
    return 1;
}

static int Objects_FirstSetBitL(lua_State *L)
{
    u32 val = (u32)luaL_checkinteger(L, 1);
    s32 maxBits = (s32)luaL_optinteger(L, 2, 8);
    if (maxBits < 0) maxBits = 0;
    if (maxBits > 32) maxBits = 32;
    s32 i = FIRST_SET_BIT(val, maxBits);
    lua_pushinteger(L, (lua_Integer)i);
    return 1;
}

static int ResolveSongArg(lua_State *L, int idx, const char *what)
{
    if (lua_isinteger(L, idx)) {
        return (int)lua_tointeger(L, idx);
    }
    s32 cue = ModLuaAudio_SoundValue(L, idx, what);
    return (cue > 0) ? (int)cue : 0;
}

static int Objects_PlayerPlaySongL(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.objects.player_play_song");
    PlayerActor *p = ModLuaApi_CheckPlayer(L, 1);
    int song = ResolveSongArg(L, 2, "sa3.objects.player_play_song");
    lua_pushboolean(L, (song > 0 && PlayerSfx_Start(p, (u16)song)) ? 1 : 0);
    return 1;
}

static int Objects_PlayerStopSongL(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.objects.player_stop_song");
    PlayerActor *p = ModLuaApi_CheckPlayer(L, 1);
    int song = ResolveSongArg(L, 2, "sa3.objects.player_stop_song");
    if (song > 0) {
        PlayerSfx_Stop(p, (u16)song);
    }
    return 0;
}

static int Objects_PlaySeL(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.objects.play_se");
    int song = ResolveSongArg(L, 1, "sa3.objects.play_se");
    if (song > 0) {
        StageAudio_PlaySong((u16)song);
    }
    return 0;
}

static int Objects_StopSeL(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.objects.stop_se");
    int song = ResolveSongArg(L, 1, "sa3.objects.stop_se");
    if (song > 0) {
        StageAudio_StopSong((u16)song);
    }
    return 0;
}

static int Objects_PlaySeLoopL(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.objects.play_se_loop");
    int song = ResolveSongArg(L, 1, "sa3.objects.play_se_loop");
    if (song > 0) {
        StageAudio_PlaySongOrContinue((u16)song);
    }
    return 0;
}

static int Objects_StopAllSeL(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.objects.stop_all_se");
    m4aMPlayAllStop();
    return 0;
}

static int Objects_TeardownStageForWarpL(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.objects.teardown_stage_for_warp");
    StageController_DestroyPlayersAndCamera();
    TASKS_DESTROY_EVERY();
    ModBosses_OnStageUnload();
    ModStageFx_OnStageUnload();
    BG_UPDATE_QUEUE_STALL();
    gBgSpriteListCount = 0;
    VRAM_COPY_QUEUE_STALL();
    return 0;
}

static int Objects_ShowZoneNameL(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.objects.show_zone_name");
    u16 zone = (u16)luaL_checkinteger(L, 1);
    u16 act = (u16)luaL_checkinteger(L, 2);
    u8 unk = (u8)luaL_optinteger(L, 3, 0);
    if (lua_toboolean(L, 4)) {
        gStageData.zone = (u8)zone;
        gStageData.act = ACT_SLOT_HUB_AREA;
        gStageData.mapId = LEVEL_ID_OF(zone, ACT_SLOT_HUB_AREA);
    }
    StageIntro_PresentZoneBanner(zone, act, unk);
    return 0;
}

static int Objects_MpNotifyTask90L(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.objects.mp_notify_task90");
    if (gStageData.taskStageController != NULL) {
        gStageData.taskStageController->entryFn = StageController_TaskVsResolveWinner;
    }
    return 0;
}

bool8 BossCommon_BeginCoopRegroup(void)
{
    if (ACTIVE_PLAY_MODE == GAME_MODE_MP_STORY_COOP) {
        if (gStageData.coopRegroupState == 0) {
            PlayerActor *p = &gPlayers[gStageData.playerIndex];
            gStageData.coopSyncCounter = gStageData.coopRegroupState;
            gStageData.coopRegroupState = 1;
            MpSync_QueueRegroupEvent((u32)gCameraState.x, (u32)gCameraState.y);
            if (p->moveState & MOVE_FLAG_TAG_ACTION_CHARGED) {
                PlayerTag_AbortCharge(p);
                ModPlayerState_Enter(p, "shared.ground");
            }
        }
        gStageData.coopSyncCounter = 0;
        return 1U;
    }
    return 0U;
}

bool8 BossCommon_PollCoopRegroup(void)
{
    u8 ready = 0;

    if ((u8)(gStageData.stageState - 6) <= 2U) {
        return 0U;
    }
    if (gStageData.playerIndex == 0) {
        switch (gStageData.coopSyncCounter) {
            case 0: {
                MpSync_QueueCoopSyncEvent();
                gStageData.coopSyncCounter = 2;
            } break;

            case 1: {
                ready = 1;
                gStageData.coopSyncCounter = gStageData.playerIndex;
                gStageData.coopRegroupState = gStageData.playerIndex;
            } break;

            default: {
                gStageData.coopSyncCounter = (u8)((gStageData.coopSyncCounter + 1) & 7);
            } break;
        }
    } else if (gStageData.coopSyncCounter != 0) {
        ready = 1;
        gStageData.coopSyncCounter = 0;
        gStageData.coopRegroupState = 0;
        MpSync_QueueCoopSyncEvent();
    }
    return ready;
}

static int Objects_MpCoopGoalCheckL(lua_State *L)
{
    (void)L;
    lua_pushboolean(L, BossCommon_BeginCoopRegroup() ? 1 : 0);
    return 1;
}

static int Objects_MpCoopGoalReadyL(lua_State *L)
{
    (void)L;
    lua_pushboolean(L, BossCommon_PollCoopRegroup() ? 1 : 0);
    return 1;
}

static int Objects_MpNotifyStageWarpL(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.objects.mp_notify_stage_warp");
    u32 level = (u32)luaL_checkinteger(L, 1);
    u8 warpId = (u8)luaL_optinteger(L, 2, 0);
    u8 arg2 = (u8)luaL_optinteger(L, 3, 0);
    MpSync_QueueWarpRingEvent(level, warpId, arg2);
    return 0;
}

static int Objects_MpCoopWarpPlayerL(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.objects.mp_coop_warp_player");
    PlayerMp_RequestCharacterSelect();
    return 0;
}

static int Objects_MpNotifyCheckpointL(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.objects.mp_notify_checkpoint");
    u8 cpId = (u8)luaL_checkinteger(L, 1);
    u16 x = (u16)luaL_checkinteger(L, 2);
    s16 y = (s16)luaL_checkinteger(L, 3);
    MpSync_QueueCheckpointEvent(cpId, x, y);
    return 0;
}

static int Objects_MpNotifyItemboxBreakL(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.objects.mp_notify_itembox_break");
    LuaObjectInst *inst = CheckInstFromSelf(L, 1, "sa3.objects.mp_notify_itembox_break");
    if (inst->meXSlot != NULL) {
        MpSync_QueueEntityRemovedEvent((s32)(intptr_t)inst->meXSlot);
    }
    return 0;
}

static int Objects_MpNotifyItemboxEffectL(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.objects.mp_notify_itembox_effect");
    lua_Integer kind = luaL_checkinteger(L, 1);
    u16 playerIdx = (u16)luaL_checkinteger(L, 2);
    u16 flags = (u16)luaL_checkinteger(L, 3);
    MpSync_QueueItemBoxEvent(flags, playerIdx);
    if (kind == 2) {
        VsMosaic_Start(flags);
    }
    return 0;
}

static int Objects_MpItemboxTypeNextL(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.objects.mp_itembox_type_next");
    gMpLinkSyncSession.itemSetBit++;
    lua_pushinteger(L, gMpLinkSyncSession.itemSetBit);
    return 1;
}

static int Objects_MpNotifyChaoCollectL(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.objects.mp_notify_chao_collect");
    u8 playerIdx = (u8)luaL_checkinteger(L, 1);
    MpSync_QueueOpponentChoiceEvent(playerIdx);
    return 0;
}

static int Objects_MpNotifyExtraLifeL(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.objects.mp_notify_extra_life");
    MpSync_QueueLivesSyncEvent();
    return 0;
}

static int Objects_SpawnMpChaoL(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.objects.spawn_mp_chao");
    PlayerActor *p = ModLuaApi_CheckPlayer(L, 1);
    s16 wx = (s16)lround((double)luaL_checknumber(L, 2));
    s16 wy = (s16)lround((double)luaL_checknumber(L, 3));
    SinglePakChao_Spawn(p, wx, wy);
    return 0;
}

static int Objects_PauseDrowningBgmL(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.objects.pause_drowning_bgm");
    MusManager_StopAndSuspend();
    return 0;
}

static int Objects_ResumeDrowningBgmL(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.objects.resume_drowning_bgm");
    MusManager_ResumeWithSong(BGM_DROWNING);
    return 0;
}

static int Objects_SaveIfDirtyL(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.objects.save_if_dirty");
    lua_pushboolean(L, SaveGame_WriteIfChanged() ? 1 : 0);
    return 1;
}

/* ---- NotifTextState userdata wrapper (Chao / Omochao localized sprite-font) ---- */

#define MT_NOTIF_TEXT "sa3.NotifTextState"

typedef struct {
    NotifTextState nt;
    GrowHandle promptSprHandle;
    bool8 valid;
} LuaNotifText;

static LuaNotifText *CheckNotifText(lua_State *L, int idx)
{
    LuaNotifText *u = (LuaNotifText *)luaL_checkudata(L, idx, MT_NOTIF_TEXT);
    if (!u->valid) {
        luaL_error(L, "NotifTextState has been destroyed");
    }
    return u;
}

static int Objects_NotifNewL(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.objects.notif_new");
    LuaObjSpriteUd *sprUd = (LuaObjSpriteUd *)luaL_testudata(L, 1, MT_OBJ_SPRITE);
    LuaObjSprite *spr = (sprUd != NULL) ? ResolveObjSprite(sprUd->handle) : NULL;
    u8 textId = (u8)luaL_checkinteger(L, 2);

    LuaNotifText *u = (LuaNotifText *)lua_newuserdata(L, sizeof(LuaNotifText));
    memset(u, 0, sizeof(*u));
    u->promptSprHandle = (spr != NULL) ? spr->handle : GROW_HANDLE_NONE;
    u->valid = TRUE;
    NotificationText_Init(spr != NULL ? &spr->s : NULL, textId, &u->nt);
    luaL_setmetatable(L, MT_NOTIF_TEXT);
    return 1;
}

static int Notif_StepL(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "notif:step");
    LuaNotifText *u = CheckNotifText(L, 1);
    LuaObjSprite *spr = (u->promptSprHandle != GROW_HANDLE_NONE) ? ResolveObjSprite(u->promptSprHandle) : NULL;
    u->nt.s = (spr != NULL && spr->alive) ? &spr->s : NULL;
    lua_pushboolean(L, NotificationText_Update(&u->nt) ? 1 : 0);
    return 1;
}

static int Notif_DrawL(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "notif:draw");
    LuaNotifText *u = CheckNotifText(L, 1);
    LuaObjSprite *spr = (u->promptSprHandle != GROW_HANDLE_NONE) ? ResolveObjSprite(u->promptSprHandle) : NULL;
    int uiOffX = 0;
    int uiOffY = 0;
    u8 count;
    u16 savedUnk12;
    u16 savedUnk14;

    u->nt.s = (spr != NULL && spr->alive) ? &spr->s : NULL;
    VideoConfig_GetUiOverlayOffset(&uiOffX, &uiOffY);
    if (gDisplayWidth < 240 && uiOffX < -36) {
        uiOffX = -36;
    }
    if (gDisplayHeight < 96) {
        uiOffY = (int)gDisplayHeight - 96;
        if (uiOffY < -32) {
            uiOffY = -32;
        }
    }
    if (uiOffX == 0 && uiOffY == 0) {
        NotificationText_Draw(&u->nt);
        return 0;
    }

    count = u->nt.glyphCount;
    if (count > (u8)ARRAY_COUNT(u->nt.glyphs)) {
        count = (u8)ARRAY_COUNT(u->nt.glyphs);
    }
    for (u8 i = 0; i < count; i++) {
        u->nt.glyphs[i].x += (s16)uiOffX;
        u->nt.glyphs[i].y += (s16)uiOffY;
    }
    savedUnk12 = u->nt.cursorX;
    savedUnk14 = u->nt.cursorY;
    u->nt.cursorX = (u16)((s16)savedUnk12 + (s16)uiOffX);
    u->nt.cursorY = (u16)((s16)savedUnk14 + (s16)uiOffY);

    NotificationText_Draw(&u->nt);

    u->nt.cursorX = savedUnk12;
    u->nt.cursorY = savedUnk14;
    for (u8 i = 0; i < count; i++) {
        u->nt.glyphs[i].x -= (s16)uiOffX;
        u->nt.glyphs[i].y -= (s16)uiOffY;
    }
    return 0;
}

static int Notif_IsWaitingL(lua_State *L)
{
    LuaNotifText *u = CheckNotifText(L, 1);
    lua_pushboolean(L, (u->nt.waitingForInput != 0) ? 1 : 0);
    return 1;
}

static int Notif_DestroyL(lua_State *L)
{
    LuaNotifText *u = (LuaNotifText *)luaL_checkudata(L, 1, MT_NOTIF_TEXT);
    u->nt.s = NULL;
    u->valid = FALSE;
    return 0;
}

/* ---- BonusCapsule broken halves (SpriteRigNode) userdata wrapper ---- */

#define MT_BONUS_HALVES "sa3.BonusCapsuleHalves"

typedef struct {
    SpriteRigNode *leftHalf;
    SpriteRigNode *rightHalf;
    bool8 hasLeft;
    bool8 hasRight;
} LuaBonusHalves;

static int Objects_BonusHalvesNewL(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.objects.bonus_capsule_halves_new");
    const SpriteRigNodeDef *sp08 = (const SpriteRigNodeDef *)(const void *)kBonusCapsuleDebrisLeftNodes;
    const SpriteRigNodeDef *sp0C = (const SpriteRigNodeDef *)(const void *)kBonusCapsuleDebrisLeftAnim;
    const SpriteRigNodeDef *sp10 = (const SpriteRigNodeDef *)(const void *)kBonusCapsuleDebrisRightNodes;
    const SpriteRigNodeDef *sp14 = (const SpriteRigNodeDef *)(const void *)kBonusCapsuleDebrisRightAnim;

    LuaBonusHalves *u = (LuaBonusHalves *)lua_newuserdata(L, sizeof(LuaBonusHalves));
    memset(u, 0, sizeof(*u));

    u->leftHalf = (SpriteRigNode *)SpriteRig_CreateNode(&sp08, 1);
    SpriteRig_BindAnimation(&u->leftHalf, 1, (s32 **)&sp0C);
    SpriteRig_UpdateSprites(&u->leftHalf, 1);
    u->hasLeft = (u->leftHalf != NULL);

    u->rightHalf = (SpriteRigNode *)SpriteRig_CreateNode(&sp10, 1);
    SpriteRig_BindAnimation(&u->rightHalf, 1, (s32 **)&sp14);
    SpriteRig_UpdateSprites(&u->rightHalf, 1);
    u->hasRight = (u->rightHalf != NULL);

    luaL_setmetatable(L, MT_BONUS_HALVES);
    return 1;
}

static int BonusHalves_StepAndDrawL(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "bonus_halves:step_and_draw");
    LuaBonusHalves *u = (LuaBonusHalves *)luaL_checkudata(L, 1, MT_BONUS_HALVES);
    int halfIdx = (int)luaL_checkinteger(L, 2);
    s32 sx = (s32)lround((double)luaL_checknumber(L, 3));
    s32 sy = (s32)lround((double)luaL_checknumber(L, 4));
    PointS32 screenPos;
    s16 scale[2];

    memcpy(scale, kBonusCapsuleDebrisTransform, sizeof(scale));
    screenPos.x = Q(sx);
    screenPos.y = Q(sy);

    if (halfIdx == 0 && u->hasLeft && u->leftHalf != NULL) {
        SpriteRig_AdvanceSmooth(&u->leftHalf, 1, 0);
        SpriteRig_DrawTransformed(&u->leftHalf, 1, &screenPos, scale, 0);
    } else if (halfIdx == 1 && u->hasRight && u->rightHalf != NULL) {
        SpriteRig_AdvanceSmooth(&u->rightHalf, 1, 0);
        SpriteRig_DrawTransformed(&u->rightHalf, 1, &screenPos, scale, 0);
    }
    return 0;
}

static int BonusHalves_DestroyL(lua_State *L)
{
    LuaBonusHalves *u = (LuaBonusHalves *)luaL_checkudata(L, 1, MT_BONUS_HALVES);
    if (u->hasLeft && u->leftHalf != NULL) {
        SpriteRig_FreeNodes(&u->leftHalf, 1);
        u->leftHalf = NULL;
    }
    u->hasLeft = FALSE;
    if (u->hasRight && u->rightHalf != NULL) {
        SpriteRig_FreeNodes(&u->rightHalf, 1);
        u->rightHalf = NULL;
    }
    u->hasRight = FALSE;
    return 0;
}

static int Objects_UiOverlayOffsetL(lua_State *L)
{
    int ox = 0;
    int oy = 0;
    VideoConfig_GetUiOverlayOffset(&ox, &oy);
    lua_pushinteger(L, ox);
    lua_pushinteger(L, oy);
    return 2;
}

static int Objects_PlayerResetMoveFxL(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.objects.player_reset_move_fx");
    PlayerActor *p = ModLuaApi_CheckPlayer(L, 1);
    PlayerTag_AbortCharge(p);
    return 0;
}

/* Direct C player entry helpers called by stage interactables that are not plain callbacks. */
static int Objects_PlayerEnterActionL(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.objects.player_enter_action");
    PlayerActor *p = ModLuaApi_CheckPlayer(L, 1);
    const char *name = luaL_checkstring(L, 2);

    if (strcmp(name, "ramp_launch") == 0) {
        s16 a = (s16)luaL_optinteger(L, 3, 0);
        s16 b = (s16)luaL_optinteger(L, 4, 0);
        PlayerGimmick_LaunchFromRamp(p, a, b);
    } else if (strcmp(name, "spring_box_launch") == 0) {
        PlayerGimmick_StartSpringRise(p);
    } else if (strcmp(name, "curved_dip_enter") == 0) {
        PlayerGimmick_EnterCorkscrew(p);
    } else if (strcmp(name, "barrel_spin_enter") == 0) {
        PlayerGimmick_StartBarSpin(p);
    } else if (strcmp(name, "ice_slide_exit") == 0) {
        PlayerGimmick_LaunchFromIceSlide(p);
    } else if (strcmp(name, "waterfall_jump") == 0) {
        PlayerGimmick_JumpInWaterfall(p);
    } else if (strcmp(name, "ferris_grab") == 0) {
        PlayerGimmick_HangFromFerrisWheel(p);
    } else if (strcmp(name, "breakable_wall_bounce") == 0) {
        PlayerGimmick_ReboundFromBreakableWall(p);
    } else if (strcmp(name, "rocket_grab") == 0) {
        PlayerGimmick_GrabRocketHandle(p);
    } else if (strcmp(name, "reset_anim_state") == 0) {
        Player_ClearTransientState(p);
    } else if (strcmp(name, "grind_rail_launch") == 0) {
        PlayerGimmick_LaunchOffGrindRailEnd(p);
    } else if (strcmp(name, "restore_air_bubble") == 0) {
        Player_InhaleAirBubble(p);
    } else {
        return luaL_error(L, "sa3.objects.player_enter_action: unknown action '%s'", name);
    }
    return 0;
}

static int Objects_PlayerIsStateL(lua_State *L)
{
    PlayerActor *p = ModLuaApi_CheckPlayer(L, 1);
    const char *name = luaL_checkstring(L, 2);
    lua_pushboolean(L, ModPlayerState_IsActive(p, name) ? 1 : 0);
    return 1;
}

static int Objects_ItemboxIconL(lua_State *L)
{
    u8 charId = (u8)luaL_checkinteger(L, 1);
    s16 anim = 0;
    u16 variant = 0;
    ModChar_ItemBoxIcon(charId, &anim, &variant);
    lua_pushstring(L, SpriteStore_AnimName(anim));
    lua_pushinteger(L, (lua_Integer)variant);
    return 2;
}

/* sa3.objects.get_stage_field(name [, idx]) -> integer */
static int Objects_GetStageFieldL(lua_State *L)
{
    const char *k = luaL_checkstring(L, 1);
    lua_Integer idx = luaL_optinteger(L, 2, 0);

    if (strcmp(k, "stage_state") == 0) {
        lua_pushinteger(L, gStageData.stageState);
    } else if (strcmp(k, "vs_outcomes") == 0) {
        lua_pushinteger(L, gStageData.vsOutcomes);
    } else if (strcmp(k, "next_warp_id") == 0) {
        lua_pushinteger(L, gStageData.nextWarpId);
    } else if (strcmp(k, "last_checkpoint_id") == 0) {
        lua_pushinteger(L, gStageData.lastCheckpointId);
    } else if (strcmp(k, "hud_hidden") == 0) {
        lua_pushinteger(L, gStageData.hudHidden);
    } else if (strcmp(k, "special_key_variant") == 0) {
        lua_pushinteger(L, gStageData.specialKeyVariant);
    } else if (strcmp(k, "bonus_capsule_score") == 0) {
        lua_pushinteger(L, gStageData.bonusCapsuleScore);
    } else if (strcmp(k, "item_box_claimed") == 0) {
        lua_pushinteger(L, gStageData.itemBoxClaimed);
    } else if (strcmp(k, "bonus_enemies_defeated") == 0) {
        lua_pushinteger(L, gBonusGameDefeatedCount);
    } else if (strcmp(k, "mp_itembox_group") == 0) {
        lua_pushinteger(L, gMpLinkSyncSession.stageChoice);
    } else if (strcmp(k, "mp_itembox_timer") == 0) {
        lua_pushinteger(L, gMpLinkSyncSession.idleTicks);
    } else if (strcmp(k, "mp_itembox_kind") == 0) {
        lua_pushinteger(L, gMpLinkSyncSession.itemSetBit);
    } else if (strcmp(k, "mp_chao_group") == 0) {
        lua_pushinteger(L, gMpLinkSyncSession.characterChoice);
    } else if (strcmp(k, "pause_owner_mask") == 0) {
        lua_pushinteger(L, gStageData.pauseOwnerMask);
    } else if (strcmp(k, "intro_obj_flags") == 0) {
        lua_pushinteger(L, gStageData.introObjFlags);
    } else if (strcmp(k, "arena_recheck_pending") == 0) {
        lua_pushinteger(L, gStageData.arenaRecheckPending);
    } else if (strcmp(k, "bonus_games_played") == 0) {
        if (idx < 0 || idx >= (lua_Integer)ARRAY_COUNT(gStageData.bonusGamesPlayed)) return luaL_argerror(L, 2, "index out of range 0..6");
        lua_pushinteger(L, gStageData.bonusGamesPlayed[idx]);
    } else if (strcmp(k, "spring_timer_bits") == 0) {
        lua_pushinteger(L, gStageData.springSlotMask);
    } else if (strcmp(k, "platform_timer_bits") == 0) {
        lua_pushinteger(L, gStageData.platformSlotMask);
    } else if (strcmp(k, "spring_timer") == 0) {
        if (idx < 0 || idx >= STAGE_TIMER_SLOTS) return luaL_argerror(L, 2, "timer index out of range 0..7");
        lua_pushinteger(L, gStageData.springCountdowns[idx]);
    } else if (strcmp(k, "platform_timer") == 0) {
        if (idx < 0 || idx >= STAGE_TIMER_SLOTS) return luaL_argerror(L, 2, "timer index out of range 0..7");
        lua_pushinteger(L, gStageData.platformCountdowns[idx]);
    } else if (strcmp(k, "wheel_raise_levels") == 0) {
        if (idx < 0 || idx >= STAGE_TIMER_SLOTS) return luaL_argerror(L, 2, "index out of range 0..7");
        lua_pushinteger(L, gStageData.wheelRaiseLevels[idx]);
    } else if (strcmp(k, "wheel_platform_levels") == 0) {
        if (idx < 0 || idx >= STAGE_TIMER_SLOTS) return luaL_argerror(L, 2, "index out of range 0..7");
        lua_pushinteger(L, gStageData.wheelPlatformLevels[idx]);
    } else if (strcmp(k, "wheel_drain_speeds") == 0) {
        if (idx < 0 || idx >= STAGE_TIMER_SLOTS) return luaL_argerror(L, 2, "index out of range 0..7");
        lua_pushinteger(L, gStageData.wheelDrainSpeeds[idx]);
    } else if (strcmp(k, "act_sp_key_taken") == 0) {
        lua_pushinteger(L, gStageData.actSpKeyTaken);
    } else if (strcmp(k, "next_map_index") == 0) {
        lua_pushinteger(L, gStageData.nextMapIndex);
    } else if (strcmp(k, "warp_id") == 0) {
        lua_pushinteger(L, gStageData.warpId);
    } else if (strcmp(k, "mp_opponent_index") == 0) {
        lua_pushinteger(L, gStageData.vsRivalIndex);
    } else if (strcmp(k, "language") == 0) {
        lua_pushinteger(L, gStageData.language);
    } else if (strcmp(k, "timer") == 0) {
        lua_pushinteger(L, (lua_Integer)gStageData.timer);
    } else {
        return luaL_error(L, "sa3.objects.get_stage_field: unknown field '%s'", k);
    }
    return 1;
}

/* sa3.objects.set_stage_field(name, val [, idx]) */
static int Objects_SetStageFieldL(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.objects.set_stage_field");
    const char *k = luaL_checkstring(L, 1);
    lua_Integer val = luaL_checkinteger(L, 2);
    lua_Integer idx = luaL_optinteger(L, 3, 0);

    if (strcmp(k, "stage_state") == 0) {
        gStageData.stageState = (u8)val;
    } else if (strcmp(k, "vs_outcomes") == 0) {
        gStageData.vsOutcomes = (u8)val;
    } else if (strcmp(k, "next_warp_id") == 0) {
        gStageData.nextWarpId = (u8)val;
    } else if (strcmp(k, "last_checkpoint_id") == 0) {
        gStageData.lastCheckpointId = (u8)val;
    } else if (strcmp(k, "hud_hidden") == 0) {
        gStageData.hudHidden = (u8)val;
    } else if (strcmp(k, "special_key_variant") == 0) {
        gStageData.specialKeyVariant = (u8)val;
    } else if (strcmp(k, "bonus_capsule_score") == 0) {
        gStageData.bonusCapsuleScore = (u16)val;
    } else if (strcmp(k, "bonus_enemies_defeated") == 0) {
        gBonusGameDefeatedCount = (u8)val;
    } else if (strcmp(k, "pause_owner_mask") == 0) {
        gStageData.pauseOwnerMask = (u8)val;
    } else if (strcmp(k, "intro_obj_flags") == 0) {
        gStageData.introObjFlags = (u8)val;
    } else if (strcmp(k, "arena_recheck_pending") == 0) {
        gStageData.arenaRecheckPending = (u8)val;
    } else if (strcmp(k, "bonus_games_played") == 0) {
        if (idx < 0 || idx >= (lua_Integer)ARRAY_COUNT(gStageData.bonusGamesPlayed)) return luaL_argerror(L, 3, "index out of range 0..6");
        gStageData.bonusGamesPlayed[idx] = (u8)val;
    } else if (strcmp(k, "spring_timer_bits") == 0) {
        gStageData.springSlotMask = (u8)val;
    } else if (strcmp(k, "platform_timer_bits") == 0) {
        gStageData.platformSlotMask = (u8)val;
    } else if (strcmp(k, "spring_timer") == 0) {
        if (idx < 0 || idx >= STAGE_TIMER_SLOTS) return luaL_argerror(L, 3, "timer index out of range 0..7");
        gStageData.springCountdowns[idx] = (u16)val;
    } else if (strcmp(k, "platform_timer") == 0) {
        if (idx < 0 || idx >= STAGE_TIMER_SLOTS) return luaL_argerror(L, 3, "timer index out of range 0..7");
        gStageData.platformCountdowns[idx] = (u16)val;
    } else if (strcmp(k, "wheel_raise_levels") == 0) {
        if (idx < 0 || idx >= STAGE_TIMER_SLOTS) return luaL_argerror(L, 3, "index out of range 0..7");
        gStageData.wheelRaiseLevels[idx] = (s16)val;
    } else if (strcmp(k, "wheel_platform_levels") == 0) {
        if (idx < 0 || idx >= STAGE_TIMER_SLOTS) return luaL_argerror(L, 3, "index out of range 0..7");
        gStageData.wheelPlatformLevels[idx] = (s16)val;
    } else if (strcmp(k, "wheel_drain_speeds") == 0) {
        if (idx < 0 || idx >= STAGE_TIMER_SLOTS) return luaL_argerror(L, 3, "index out of range 0..7");
        gStageData.wheelDrainSpeeds[idx] = (s16)val;
    } else if (strcmp(k, "act_sp_key_taken") == 0) {
        gStageData.actSpKeyTaken = (u8)val;
    } else if (strcmp(k, "next_map_index") == 0) {
        gStageData.nextMapIndex = (u16)val;
    } else if (strcmp(k, "warp_id") == 0) {
        gStageData.warpId = (u8)val;
    } else {
        return luaL_error(L, "sa3.objects.set_stage_field: unknown field '%s'", k);
    }
    return 0;
}

static int Objects_CheeseRegisterTargetL(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.objects.cheese_register_target");
    s32 wx = (s32)lround((double)luaL_checknumber(L, 1));
    s32 wy = (s32)lround((double)luaL_checknumber(L, 2));
    if (gStageData.cheeseTask != NULL) {
        CheeseFollower *cheese = TASK_PAYLOAD(gStageData.cheeseTask);
        if (cheese->moveState & 0x4) {
            Player_OfferCheeseFetchTarget(Q(wx), Q(wy));
        }
    }
    return 0;
}

static int Objects_RegisterHomingTargetL(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.objects.register_homing_target");
    s32 wx = (s32)lround((double)luaL_checknumber(L, 1));
    s32 wy = (s32)lround((double)luaL_checknumber(L, 2));
    Player_OfferTarget(Q(wx), Q(wy));
    return 0;
}

static int Objects_FireItemBoxEventL(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.objects.fire_item_box_event");
    PlayerActor *p = ModLuaApi_CheckPlayer(L, 1);
    int kind = (int)luaL_checkinteger(L, 2);
    lua_pushboolean(L, ModEvent_ItemBox(p, kind) ? 1 : 0);
    return 1;
}

static int Objects_FireCheckpointEventL(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.objects.fire_checkpoint_event");
    PlayerActor *p = ModLuaApi_CheckPlayer(L, 1);
    int wx = (int)lround((double)luaL_checknumber(L, 2));
    int wy = (int)lround((double)luaL_checknumber(L, 3));
    ModEvent_Checkpoint(p, wx, wy);
    return 0;
}

/* ============================== sa3.collision GBA Primitives ============================== */

static int Coll_IsWorldPtActive(lua_State *L)
{
    s32 x = (s32)lround((double)luaL_checknumber(L, 1));
    s32 y = (s32)lround((double)luaL_checknumber(L, 2));
    lua_pushboolean(L, EntitiesManager_IsWorldPosInRange(x, y) ? 1 : 0);
    return 1;
}

static int Coll_IsPtOrScreenActive(lua_State *L)
{
    s32 wx = (s32)lround((double)luaL_checknumber(L, 1));
    s32 wy = (s32)lround((double)luaL_checknumber(L, 2));
    s32 sx = (s32)lround((double)luaL_checknumber(L, 3));
    s32 sy = (s32)lround((double)luaL_checknumber(L, 4));
    lua_pushboolean(L, EntitiesManager_IsWorldOrScreenPtActive(wx, wy, sx, sy) ? 1 : 0);
    return 1;
}

static int Coll_IsPlayerActive(lua_State *L)
{
    PlayerActor *p = ModLuaApi_CheckPlayer(L, 1);
    lua_pushboolean(L, !EntitiesManager_IsPlayerIntangible(p) ? 1 : 0);
    return 1;
}

static int Coll_IsPlayerInteractive(lua_State *L)
{
    PlayerActor *p = ModLuaApi_CheckPlayer(L, 1);
    lua_pushboolean(L, !EntitiesManager_IsPlayerOutOfLocalPlay(p) ? 1 : 0);
    return 1;
}

static int Coll_IsPlayerValidRole(lua_State *L)
{
    PlayerActor *p = ModLuaApi_CheckPlayer(L, 1);
    u8 idx = p->identityBits.inputSource;
    lua_pushboolean(L, (idx == 1 || idx == 2 || idx == 4) ? 1 : 0);
    return 1;
}

static int Coll_TerrainCol(lua_State *L)
{
    s32 y = (s32)floor((double)luaL_checknumber(L, 1));
    s32 x = (s32)floor((double)luaL_checknumber(L, 2));
    s32 layer = (s32)luaL_optinteger(L, 3, 0) & 1;
    u8 angle = 0;
    s32 d = (gTerrainActiveCollision != NULL) ? Terrain_ProbeTileAngleAlongY(y, x, layer, &angle) : 0;
    lua_pushinteger(L, (lua_Integer)d);
    lua_pushinteger(L, (lua_Integer)angle);
    return 2;
}

static int Coll_TerrainRow(lua_State *L)
{
    s32 x = (s32)floor((double)luaL_checknumber(L, 1));
    s32 y = (s32)floor((double)luaL_checknumber(L, 2));
    s32 layer = (s32)luaL_optinteger(L, 3, 0) & 1;
    u8 angle = 0;
    s32 d = (gTerrainActiveCollision != NULL) ? Terrain_ProbeTileAngleAlongX(x, y, layer, &angle) : 0;
    lua_pushinteger(L, (lua_Integer)d);
    lua_pushinteger(L, (lua_Integer)angle);
    return 2;
}

static int Coll_TerrainScanV(lua_State *L)
{
    s32 y = (s32)floor((double)luaL_checknumber(L, 1));
    s32 x = (s32)floor((double)luaL_checknumber(L, 2));
    s32 layer = (s32)luaL_optinteger(L, 3, 0) & 1;
    s32 step = (s32)luaL_optinteger(L, 4, 8);
    u8 angle = 0;
    s32 d = (gTerrainActiveCollision != NULL) ? Terrain_ScanSurfaceDistance(y, x, layer, step, &angle, Terrain_ProbeTileAngleAlongY) : 16;
    lua_pushinteger(L, (lua_Integer)d);
    lua_pushinteger(L, (lua_Integer)angle);
    return 2;
}

static int Coll_TerrainScanH(lua_State *L)
{
    s32 x = (s32)floor((double)luaL_checknumber(L, 1));
    s32 y = (s32)floor((double)luaL_checknumber(L, 2));
    s32 layer = (s32)luaL_optinteger(L, 3, 0) & 1;
    s32 step = (s32)luaL_optinteger(L, 4, 8);
    u8 angle = 0;
    s32 d = (gTerrainActiveCollision != NULL) ? Terrain_ScanSurfaceDistance(x, y, layer, step, &angle, Terrain_ProbeTileAngleAlongX) : 16;
    lua_pushinteger(L, (lua_Integer)d);
    lua_pushinteger(L, (lua_Integer)angle);
    return 2;
}

static int Coll_IsInWater(lua_State *L)
{
    s32 x = (s32)lround((double)luaL_checknumber(L, 1));
    s32 y = (s32)lround((double)luaL_checknumber(L, 2));
    s16 surfaceY = 0;
    bool16 inW = Water_ContainsPoint((CameraPosInt)x, (CameraPosInt)y, &surfaceY);
    lua_pushboolean(L, inW ? 1 : 0);
    lua_pushinteger(L, (lua_Integer)surfaceY);
    return 2;
}

static int Coll_IsScreenPtActive128(lua_State *L)
{
    s32 sx = (s32)lround((double)luaL_checknumber(L, 1));
    s32 sy = (s32)lround((double)luaL_checknumber(L, 2));
    lua_pushboolean(L, EntitiesManager_IsScreenPosInWideMargin(sx, sy) ? 1 : 0);
    return 1;
}

static int Coll_IsScreenPtActive32(lua_State *L)
{
    s32 sx = (s32)lround((double)luaL_checknumber(L, 1));
    s32 sy = (s32)lround((double)luaL_checknumber(L, 2));
    lua_pushboolean(L, EntitiesManager_IsScreenPosInNarrowMargin(sx, sy) ? 1 : 0);
    return 1;
}

static int Coll_PlayerCrushUp(lua_State *L)
{
    PlayerActor *p = ModLuaApi_CheckPlayer(L, 1);
    lua_pushinteger(L, (lua_Integer)Player_ProbeCrushCeiling(p));
    return 1;
}

static int Coll_PlayerCrushDown(lua_State *L)
{
    PlayerActor *p = ModLuaApi_CheckPlayer(L, 1);
    lua_pushinteger(L, (lua_Integer)Player_ProbeCrushFloor(p));
    return 1;
}

static int Coll_PlayerCrushLeft(lua_State *L)
{
    PlayerActor *p = ModLuaApi_CheckPlayer(L, 1);
    lua_pushinteger(L, (lua_Integer)Player_ProbeCrushLeftWall(p));
    return 1;
}

static int Coll_PlayerCrushRight(lua_State *L)
{
    PlayerActor *p = ModLuaApi_CheckPlayer(L, 1);
    lua_pushinteger(L, (lua_Integer)Player_ProbeCrushRightWall(p));
    return 1;
}

static int Coll_PlayerTerrainSnap(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.collision.player_terrain_snap");
    PlayerActor *p = ModLuaApi_CheckPlayer(L, 1);
    Player_SetStandingHitbox(p);
    return 0;
}

static int Coll_PlayerSensor(lua_State *L)
{
    u16 dir = (u16)luaL_checkinteger(L, 1);
    PlayerActor *p = ModLuaApi_CheckPlayer(L, 2);
    u8 angle = 0;
    u32 flags = 0;
    s32 dist = Player_ProbeTerrainRaw(dir, p, &angle, &flags);
    lua_pushinteger(L, (lua_Integer)dist);
    lua_pushinteger(L, (lua_Integer)angle);
    lua_pushinteger(L, (lua_Integer)flags);
    return 3;
}

/* ============================== Additional Player Fields ============================== */

bool32 ModObjects_PlayerGet(lua_State *L, struct PlayerActor *p, const char *k)
{
    if (strcmp(k, "visible") == 0) {
        lua_pushboolean(L, (p->moveState & MOVE_FLAG_OBJECT_CONTROLLED) == 0);
        return TRUE;
    }
    if (strcmp(k, "frame") == 0) {
        lua_pushinteger(L, (p->bodyDraw != NULL) ? (lua_Integer)p->bodyDraw->s.frameIdx : 0);
        return TRUE;
    }
    if (strcmp(k, "sprite_rotation") == 0) {
        lua_pushinteger(L, (p->bodyDraw != NULL) ? (lua_Integer)p->bodyDraw->tf.rotation : 0);
        return TRUE;
    }
    if (strcmp(k, "sprite_scale_x") == 0) {
        lua_pushnumber(L, (p->bodyDraw != NULL) ? ((lua_Number)p->bodyDraw->tf.qScaleX / 256.0) : 1.0);
        return TRUE;
    }
    if (strcmp(k, "sprite_scale_y") == 0) {
        lua_pushnumber(L, (p->bodyDraw != NULL) ? ((lua_Number)p->bodyDraw->tf.qScaleY / 256.0) : 1.0);
        return TRUE;
    }
    if (strcmp(k, "standing_on_object") == 0) {
        lua_pushboolean(L, (p->moveState & MOVE_FLAG_ON_ENTITY) != 0);
        return TRUE;
    }
    if (strcmp(k, "has_colliding_ent") == 0) {
        lua_pushboolean(L, ((p->moveState & MOVE_FLAG_ON_ENTITY) != 0 && p->touchedSprite != NULL) ? 1 : 0);
        return TRUE;
    }
    if (strcmp(k, "rolling") == 0) {
        lua_pushboolean(L, (p->moveState & MOVE_FLAG_SPINNING) != 0);
        return TRUE;
    }
    if (strcmp(k, "attacking") == 0) {
        bool32 atk = ((p->moveState & MOVE_FLAG_SPINNING) != 0) || p->identityBits.boostEngaged || (p->starPowerFrames > 0)
            || (p->bodyDraw != NULL && p->bodyDraw->s.hitboxSlots[1].index != HITBOX_SLOT_EMPTY);
        lua_pushboolean(L, atk ? 1 : 0);
        return TRUE;
    }
    if (strcmp(k, "interactable_immune") == 0) {
        lua_pushboolean(L, EntitiesManager_IsPlayerIntangible(p) ? 1 : 0);
        return TRUE;
    }
    if (strcmp(k, "interactive") == 0) {
        lua_pushboolean(L, !EntitiesManager_IsPlayerOutOfLocalPlay(p) ? 1 : 0);
        return TRUE;
    }
    if (strcmp(k, "slide_zone_contact") == 0) {
        lua_pushinteger(L, (lua_Integer)p->identityBits.slideZoneContact);
        return TRUE;
    }
    if (strcmp(k, "hide_limbs_once") == 0) {
        lua_pushinteger(L, (lua_Integer)p->identityBits.hideLimbsOnce);
        return TRUE;
    }
    if (strcmp(k, "anim_index") == 0) {
        lua_pushinteger(L, (lua_Integer)p->identityBits.animIndex);
        return TRUE;
    }
    if (strcmp(k, "state_mode") == 0) {
        lua_pushinteger(L, (lua_Integer)p->identityBits.stateMode);
        return TRUE;
    }
    if (strcmp(k, "state_extra_bit") == 0) {
        lua_pushinteger(L, (lua_Integer)p->identityBits.stateExtraBit);
        return TRUE;
    }
    if (strcmp(k, "partner_thrown") == 0) {
        const PlayerActor *partner = &gPlayers[p->identityBits.partnerIndex];
        lua_pushboolean(L, ModChar_IsSlotAnim(partner, MOD_SLOT_THROW, partner->identityBits.animIndex) ? 1 : 0);
        return TRUE;
    }
    if (strcmp(k, "no_itembox_bounce") == 0) {
        lua_pushboolean(L, ModPlayerState_NoItemBoxBounce(p) ? 1 : 0);
        return TRUE;
    }
    if (strcmp(k, "break_tier") == 0) {
        lua_pushinteger(L, (lua_Integer)ModPlayerState_BreakTier(p));
        return TRUE;
    }
    if (strcmp(k, "drown_timer") == 0) {
        lua_pushinteger(L, (lua_Integer)p->airLeft);
        return TRUE;
    }
    return FALSE;
}

bool32 ModObjects_PlayerSet(lua_State *L, struct PlayerActor *p, const char *k)
{
    if (strcmp(k, "visible") == 0) {
        if (lua_toboolean(L, 3)) {
            p->moveState &= ~MOVE_FLAG_OBJECT_CONTROLLED;
        } else {
            p->moveState |= MOVE_FLAG_OBJECT_CONTROLLED;
        }
        return TRUE;
    }
    if (strcmp(k, "frame") == 0) {
        if (p->bodyDraw != NULL) {
            lua_Integer f = luaL_checkinteger(L, 3);
            if (f < 0) f = 0;
            p->bodyDraw->s.frameIdx = (u32)f;
        }
        return TRUE;
    }
    if (strcmp(k, "sprite_rotation") == 0) {
        if (p->bodyDraw != NULL) {
            p->bodyDraw->tf.rotation = (u16)(luaL_checkinteger(L, 3) & 0x3FF);
        }
        return TRUE;
    }
    if (strcmp(k, "sprite_scale_x") == 0) {
        if (p->bodyDraw != NULL) {
            p->bodyDraw->tf.qScaleX = (s16)F_TO_Q8(luaL_checknumber(L, 3));
        }
        return TRUE;
    }
    if (strcmp(k, "sprite_scale_y") == 0) {
        if (p->bodyDraw != NULL) {
            p->bodyDraw->tf.qScaleY = (s16)F_TO_Q8(luaL_checknumber(L, 3));
        }
        return TRUE;
    }
    if (strcmp(k, "standing_on_object") == 0) {
        if (lua_toboolean(L, 3)) {
            p->moveState |= MOVE_FLAG_ON_ENTITY;
        } else {
            p->moveState &= ~MOVE_FLAG_ON_ENTITY;
            p->touchedSprite = NULL;
        }
        return TRUE;
    }
    if (strcmp(k, "slide_zone_contact") == 0) {
        p->identityBits.slideZoneContact = (u8)(luaL_checkinteger(L, 3) & 1);
        return TRUE;
    }
    if (strcmp(k, "hide_limbs_once") == 0) {
        p->identityBits.hideLimbsOnce = (u8)(luaL_checkinteger(L, 3) & 1);
        return TRUE;
    }
    if (strcmp(k, "anim_index") == 0) {
        p->identityBits.animIndex = (s16)luaL_checkinteger(L, 3);
        return TRUE;
    }
    if (strcmp(k, "state_mode") == 0) {
        p->identityBits.stateMode = (u8)(luaL_checkinteger(L, 3) & 7);
        return TRUE;
    }
    if (strcmp(k, "state_extra_bit") == 0) {
        p->identityBits.stateExtraBit = (u8)(luaL_checkinteger(L, 3) & 1);
        return TRUE;
    }
    if (strcmp(k, "drown_timer") == 0) {
        p->airLeft = (s8)luaL_checkinteger(L, 3);
        return TRUE;
    }
    return FALSE;
}

/* ============================== Module Installation ============================== */

void ModObjects_Install(lua_State *L)
{
    EnsureObjects();

    /* Stack top is the `sa3` table. */
    if (sSa3TableRef != LUA_NOREF) {
        luaL_unref(L, LUA_REGISTRYINDEX, sSa3TableRef);
    }
    lua_pushvalue(L, -1);
    sSa3TableRef = luaL_ref(L, LUA_REGISTRYINDEX);

    /* Metatable for object-owned sprites (sa3.ObjectSprite). */
    if (luaL_newmetatable(L, MT_OBJ_SPRITE)) {
        static const luaL_Reg kObjSpriteMethods[] = {
            { "destroy", ObjSprite_DestroyL },
            { "reset", ObjSprite_ResetL },
            { "box", ObjSprite_BoxL },
            { "hitbox", ObjSprite_HitboxRemovedL },
            { "set_hitbox", ObjSprite_SetHitboxL },
            { "clear_hitbox", ObjSprite_ClearHitboxL },
            { "update", ObjSprite_UpdateL },
            { "display", ObjSprite_DisplayL },
            { "collide_player", ObjSprite_CollidePlayerL },
            { "collide_solid", ObjSprite_CollideSolidL },
            { "collide_rect", ObjSprite_CollideRectL },
            { "collide_hurt", ObjSprite_CollideHurtL },
            { "is_player_standing", ObjSprite_IsPlayerStandingL },
            { "detach_player", ObjSprite_DetachPlayerL },
            { "attach_player", ObjSprite_AttachPlayerL },
            { "collide_cheese", ObjSprite_CollideCheeseL },
            { "__index", ObjSprite_IndexL },
            { "__newindex", ObjSprite_NewIndexL },
            { "__eq", ObjSprite_EqL },
            { NULL, NULL },
        };
        luaL_setfuncs(L, kObjSpriteMethods, 0);
    }
    lua_pop(L, 1);

    /* Metatable for Lua object `self` tables: __index -> kObjMethods, then self.config */
    if (luaL_newmetatable(L, MT_LUA_OBJECT_SELF)) {
        luaL_newlib(L, kObjMethods);
        lua_pushcclosure(L, ObjSelf_IndexL, 1);
        lua_setfield(L, -2, "__index");
    }
    lua_pop(L, 1);

    if (luaL_newmetatable(L, MT_NOTIF_TEXT)) {
        static const luaL_Reg kNotifMethods[] = {
            { "step", Notif_StepL },
            { "draw", Notif_DrawL },
            { "is_waiting", Notif_IsWaitingL },
            { "destroy", Notif_DestroyL },
            { "__gc", Notif_DestroyL },
            { NULL, NULL },
        };
        lua_newtable(L);
        luaL_setfuncs(L, kNotifMethods, 0);
        lua_setfield(L, -2, "__index");
        lua_pushcfunction(L, Notif_DestroyL);
        lua_setfield(L, -2, "__gc");
    }
    lua_pop(L, 1);

    if (luaL_newmetatable(L, MT_BONUS_HALVES)) {
        static const luaL_Reg kHalvesMethods[] = {
            { "step_and_draw", BonusHalves_StepAndDrawL },
            { "destroy", BonusHalves_DestroyL },
            { NULL, NULL },
        };
        lua_newtable(L);
        luaL_setfuncs(L, kHalvesMethods, 0);
        lua_setfield(L, -2, "__index");
        lua_pushcfunction(L, BonusHalves_DestroyL);
        lua_setfield(L, -2, "__gc");
    }
    lua_pop(L, 1);

    /* sa3.objects: 7 Rule 13 verbs + runtime spawn/find/query_rect/count/all + GBA helpers */
    static const luaL_Reg kObjectsFuncs[] = {
        { "spawn", Objects_SpawnL },
        { "find", Objects_FindL },
        { "query_rect", Objects_QueryRectL },
        { "count", Objects_CountL },
        { "all", Objects_AllL },
        { "cos", Objects_CosL },
        { "sin", Objects_SinL },
        { "first_set_bit", Objects_FirstSetBitL },
        { "player_play_song", Objects_PlayerPlaySongL },
        { "player_stop_song", Objects_PlayerStopSongL },
        { "play_se", Objects_PlaySeL },
        { "stop_se", Objects_StopSeL },
        { "play_se_loop", Objects_PlaySeLoopL },
        { "stop_all_se", Objects_StopAllSeL },
        { "teardown_stage_for_warp", Objects_TeardownStageForWarpL },
        { "show_zone_name", Objects_ShowZoneNameL },
        { "mp_notify_task90", Objects_MpNotifyTask90L },
        { "mp_coop_goal_check", Objects_MpCoopGoalCheckL },
        { "mp_coop_goal_ready", Objects_MpCoopGoalReadyL },
        { "mp_notify_stage_warp", Objects_MpNotifyStageWarpL },
        { "mp_coop_warp_player", Objects_MpCoopWarpPlayerL },
        { "mp_notify_checkpoint", Objects_MpNotifyCheckpointL },
        { "mp_notify_itembox_break", Objects_MpNotifyItemboxBreakL },
        { "mp_notify_itembox_effect", Objects_MpNotifyItemboxEffectL },
        { "mp_itembox_type_next", Objects_MpItemboxTypeNextL },
        { "mp_notify_chao_collect", Objects_MpNotifyChaoCollectL },
        { "mp_notify_extra_life", Objects_MpNotifyExtraLifeL },
        { "spawn_mp_chao", Objects_SpawnMpChaoL },
        { "pause_drowning_bgm", Objects_PauseDrowningBgmL },
        { "resume_drowning_bgm", Objects_ResumeDrowningBgmL },
        { "save_if_dirty", Objects_SaveIfDirtyL },
        { "notif_new", Objects_NotifNewL },
        { "bonus_capsule_halves_new", Objects_BonusHalvesNewL },
        { "ui_overlay_offset", Objects_UiOverlayOffsetL },
        { "player_reset_move_fx", Objects_PlayerResetMoveFxL },
        { "player_enter_action", Objects_PlayerEnterActionL },
        { "player_is_state", Objects_PlayerIsStateL },
        { "itembox_icon", Objects_ItemboxIconL },
        { "get_stage_field", Objects_GetStageFieldL },
        { "set_stage_field", Objects_SetStageFieldL },
        { "cheese_register_target", Objects_CheeseRegisterTargetL },
        { "register_homing_target", Objects_RegisterHomingTargetL },
        { "fire_item_box_event", Objects_FireItemBoxEventL },
        { "fire_checkpoint_event", Objects_FireCheckpointEventL },
        { NULL, NULL },
    };
    luaL_newlib(L, kObjectsFuncs);
    Content_InstallVerbs(L, -1, &gContentObjects);
    lua_setfield(L, -2, "objects");

    /* sa3.collision */
    static const luaL_Reg kCollisionFuncs[] = {
        { "floor_dist", Coll_FloorDist },
        { "ceil_dist", Coll_CeilDist },
        { "wall_dist", Coll_WallDist },
        { "raycast", Coll_Raycast },
        { "overlap_rect", Coll_OverlapRect },
        { "overlap_circle", Coll_OverlapCircle },
        { "overlap_line", Coll_OverlapLine },
        { "players_in_rect", Coll_PlayersInRect },
        { "entities_in_rect", Coll_EntitiesInRect },
        { "resolve_solid", Coll_ResolveSolid },
        { "is_world_pt_active", Coll_IsWorldPtActive },
        { "is_pt_or_screen_active", Coll_IsPtOrScreenActive },
        { "is_player_active", Coll_IsPlayerActive },
        { "is_player_interactive", Coll_IsPlayerInteractive },
        { "is_player_valid_role", Coll_IsPlayerValidRole },
        { "terrain_col", Coll_TerrainCol },
        { "terrain_row", Coll_TerrainRow },
        { "terrain_scan_v", Coll_TerrainScanV },
        { "terrain_scan_h", Coll_TerrainScanH },
        { "is_in_water", Coll_IsInWater },
        { "is_screen_pt_active_128", Coll_IsScreenPtActive128 },
        { "is_screen_pt_active_32", Coll_IsScreenPtActive32 },
        { "player_crush_up", Coll_PlayerCrushUp },
        { "player_crush_down", Coll_PlayerCrushDown },
        { "player_crush_left", Coll_PlayerCrushLeft },
        { "player_crush_right", Coll_PlayerCrushRight },
        { "player_terrain_snap", Coll_PlayerTerrainSnap },
        { "player_sensor", Coll_PlayerSensor },
        { NULL, NULL },
    };
    luaL_newlib(L, kCollisionFuncs);
    lua_setfield(L, -2, "collision");

    /* sa3.rng */
    static const luaL_Reg kRngFuncs[] = {
        { "next", Rng_Next },
        { "range", Rng_Range },
        { "float", Rng_Float },
        { "state", Rng_State },
        { "seed", Rng_Seed },
        { NULL, NULL },
    };
    luaL_newlib(L, kRngFuncs);
    lua_setfield(L, -2, "rng");

    /* sa3.mp */
    static const luaL_Reg kMpFuncs[] = {
        { "is_multiplayer", Mp_IsMultiplayer },
        { "mode", Mp_Mode },
        { "player_count", Mp_PlayerCount },
        { "local_player_index", Mp_LocalPlayerIndex },
        { "is_host", Mp_IsHost },
        { NULL, NULL },
    };
    luaL_newlib(L, kMpFuncs);
    lua_setfield(L, -2, "mp");

    /* sa3.players: merge cleanly if another module already created sa3.players */
    static const luaL_Reg kPlayersFuncs[] = {
        { "all", Players_All },
        { "count", Players_Count },
        { "get", Players_Get },
        { "nearest", Players_Nearest },
        { NULL, NULL },
    };
    lua_getfield(L, -1, "players");
    if (!lua_istable(L, -1)) {
        lua_pop(L, 1);
        lua_newtable(L);
        luaL_setfuncs(L, kPlayersFuncs, 0);
        lua_setfield(L, -2, "players");
    } else {
        luaL_setfuncs(L, kPlayersFuncs, 0);
        lua_pop(L, 1);
    }
}
