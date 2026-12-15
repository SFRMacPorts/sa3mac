#ifndef GUARD_PLATFORM_SHARED_MOD_LUA_MOVES_API_H
#define GUARD_PLATFORM_SHARED_MOD_LUA_MOVES_API_H

/*
 * Step 3C4 — Physics Kernel & Move Primitives Lua API.
 *
 * Exposes:
 *  - sa3.int.*          exact GBA/C integer & fixed-point math
 *  - sa3.terrain.*      terrain probes (probe, probe_far)
 *  - sa3.stage.*        move-level stage helpers (water_at, mode, player_death_done, partner_death_done, mp_death_sync)
 *  - sa3.camera.*       move-level camera helpers (bounds, look_x_q)
 *  - Player Q24.8 / raw integer fields and move primitives (via ModLuaMoves_PlayerGet / Set)
 *  - Event-returning physics kernel functions implemented in player.c
 */

#include "global.h"
#include "lua.h"

struct Player;
struct Struc_3001150;

/* Events returned by decoupled physics kernel primitives (instead of calling SetPlayerCallback directly). */
typedef enum {
    PLAYER_PHYS_EV_NONE = 0,
    PLAYER_PHYS_EV_LAND,             /* "land" */
    PLAYER_PHYS_EV_LAND_TAG_CHARGED, /* "land_tag_charged" */
    PLAYER_PHYS_EV_LAND_ROLLING,     /* "land_rolling" */
    PLAYER_PHYS_EV_LEFT_GROUND,      /* "left_ground" */
    PLAYER_PHYS_EV_WATER_FLOAT,      /* "water_float" */
    PLAYER_PHYS_EV_WATER_FLOAT_ALT,  /* "water_float_alt" */
    PLAYER_PHYS_EV_GLIDE_DROP,       /* "glide_drop" */
} PlayerPhysEvent;

const char *PlayerPhys_EventName(PlayerPhysEvent ev);

/* Event-returning physics kernel functions (defined in src/game/sa3/stage/player.c). */
u16 PlayerPhys_CheckWaterSurface(struct Player *p, PlayerPhysEvent *outEvent);
s32 PlayerPhys_Sensor(s16 dir, struct Player *p, u8 *outAngle, u32 *outExtra, PlayerPhysEvent *outEvent);
PlayerPhysEvent PlayerPhys_LandFromAir(struct Player *p);
PlayerPhysEvent PlayerPhys_LandFloor(struct Player *p);
PlayerPhysEvent PlayerPhys_LandCeiling(struct Player *p);
PlayerPhysEvent PlayerPhys_CollideAir(struct Player *p);
PlayerPhysEvent PlayerPhys_CollideGround(struct Player *p);
PlayerPhysEvent PlayerPhys_GlideCheck(struct Player *p);
s32 PlayerPhys_WallTest(const struct Player *p, s32 at, s32 along, s32 layer, s32 dir, u8 *angle);
bool32 PlayerPhys_MoveShape(struct Player *p, const char *shapeName, int anchor);

/* Stage-flow death-tail & land-event helpers (defined in src/game/sa3/stage/player.c). */
void Player_LandEvent(struct Player *p);
void PlayerPhys_PlayerDeathDone(struct Player *p);
void PlayerPhys_PartnerDeathDone(struct Player *p);
void PlayerPhys_MpDeathSync(void);

/* Lua API installation, reset & proxy extension hooks (defined in src/platform/shared/mod_lua_moves_api.c). */
void ModLuaMoves_Install(lua_State *L);
void ModLuaMoves_Reset(void);
bool32 ModLuaMoves_PlayerGet(lua_State *L, struct Player *p, const char *k);
bool32 ModLuaMoves_PlayerSet(lua_State *L, struct Player *p, const char *k);
bool32 ModLuaMoves_TrySpawnBuiltinEffect(lua_State *L, struct Player *p, const char *name);
bool32 ModLuaMoves_StageGet(lua_State *L, const char *k);
bool32 ModLuaMoves_StageSet(lua_State *L, const char *k);
bool32 ModLuaMoves_CameraGet(lua_State *L, const char *k);
bool32 ModLuaMoves_CameraSet(lua_State *L, const char *k);

/* Step 3D: Generic tag-effect task helpers (replacing hardcoded player.c tag-effect tasks). */
void ModTagEffect_Spawn(struct Player *p, int partnerVariant);
void ModTagEffect_Advance(struct Player *p);
void ModTagEffect_Clear(struct Player *p);

/* Step 3D: Partner AI Lua C bridge (5 partner_ai.c entry points). */
bool32 ModPartnerAi_HasLua(const char *id);
bool32 ModPartnerAi_DispatchInit(struct Struc_3001150 *ai, struct Player *partner, struct Player *leader);
bool32 ModPartnerAi_DispatchUpdate(struct Struc_3001150 *ai, struct Player *partner, struct Player *leader, u16 *outKeys);
void ModPartnerAi_DispatchTeardown(struct Struc_3001150 *ai, struct Player *partner, struct Player *leader);
bool32 ModPartnerAi_DispatchEnemyCue(struct Struc_3001150 *ai, struct Player *partner, struct Player *leader, bool32 *outRes);
bool32 ModPartnerAi_DispatchTargetCue(struct Struc_3001150 *ai, struct Player *partner, struct Player *leader, s32 xQ, s32 yQ);

/* Step 3D: Companion (Cheese) Lua C bridge. */
bool32 ModCompanion_HasLua(const char *id);
bool32 ModCompanion_DispatchInit(const char *id, struct Player *owner);
bool32 ModCompanion_DispatchUpdate(const char *id);
bool32 ModCompanion_DispatchCommand(const char *id, s16 cmd, struct Player *p);
void ModCompanion_OnTaskDestroy(void);

#endif // GUARD_PLATFORM_SHARED_MOD_LUA_MOVES_API_H
