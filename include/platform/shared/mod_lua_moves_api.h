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

struct PlayerActor;
struct PartnerAiState;

/* Events returned by decoupled physics kernel primitives (instead of calling PlayerState_AssignHandler directly). */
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
u16 PlayerPhys_CheckWaterSurface(struct PlayerActor *p, PlayerPhysEvent *outEvent);
s32 PlayerPhys_Sensor(s16 dir, struct PlayerActor *p, u8 *outAngle, u32 *outExtra, PlayerPhysEvent *outEvent);
PlayerPhysEvent PlayerPhys_LandFromAir(struct PlayerActor *p);
PlayerPhysEvent PlayerPhys_LandFloor(struct PlayerActor *p);
PlayerPhysEvent PlayerPhys_LandCeiling(struct PlayerActor *p);
PlayerPhysEvent PlayerPhys_CollideAir(struct PlayerActor *p);
PlayerPhysEvent PlayerPhys_CollideGround(struct PlayerActor *p);
PlayerPhysEvent PlayerPhys_GlideCheck(struct PlayerActor *p);
s32 PlayerPhys_WallTest(const struct PlayerActor *p, s32 at, s32 along, s32 layer, s32 dir, u8 *angle);
bool32 PlayerPhys_MoveShape(struct PlayerActor *p, const char *shapeName, int anchor);

/* Stage-flow death-tail & land-event helpers (defined in src/game/sa3/stage/player.c). */
void Player_LandEvent(struct PlayerActor *p);
void PlayerPhys_PlayerDeathDone(struct PlayerActor *p);
void PlayerPhys_PartnerDeathDone(struct PlayerActor *p);
void PlayerPhys_MpDeathSync(void);

/* Lua API installation, reset & proxy extension hooks (defined in src/platform/shared/mod_lua_moves_api.c). */
void ModLuaMoves_Install(lua_State *L);
void ModLuaMoves_Reset(void);
bool32 ModLuaMoves_PlayerGet(lua_State *L, struct PlayerActor *p, const char *k);
bool32 ModLuaMoves_PlayerSet(lua_State *L, struct PlayerActor *p, const char *k);
bool32 ModLuaMoves_TrySpawnBuiltinEffect(lua_State *L, struct PlayerActor *p, const char *name);
bool32 ModLuaMoves_StageGet(lua_State *L, const char *k);
bool32 ModLuaMoves_StageSet(lua_State *L, const char *k);
bool32 ModLuaMoves_CameraGet(lua_State *L, const char *k);
bool32 ModLuaMoves_CameraSet(lua_State *L, const char *k);

/* Step 3D: Generic tag-effect task helpers (replacing hardcoded player.c tag-effect tasks). */
void ModTagEffect_Spawn(struct PlayerActor *p, int partnerVariant);
void ModTagEffect_Advance(struct PlayerActor *p);
void ModTagEffect_Clear(struct PlayerActor *p);

/* Step 3D: Partner AI Lua C bridge (5 partner_ai.c entry points). */
bool32 ModPartnerAi_HasLua(const char *id);
bool32 ModPartnerAi_DispatchInit(struct PartnerAiState *ai, struct PlayerActor *partner, struct PlayerActor *leader);
bool32 ModPartnerAi_DispatchUpdate(struct PartnerAiState *ai, struct PlayerActor *partner, struct PlayerActor *leader, u16 *outKeys);
void ModPartnerAi_DispatchTeardown(struct PartnerAiState *ai, struct PlayerActor *partner, struct PlayerActor *leader);
bool32 ModPartnerAi_DispatchEnemyCue(struct PartnerAiState *ai, struct PlayerActor *partner, struct PlayerActor *leader, bool32 *outRes);
bool32 ModPartnerAi_DispatchTargetCue(struct PartnerAiState *ai, struct PlayerActor *partner, struct PlayerActor *leader, s32 xQ, s32 yQ);

/* Step 3D: Companion (CheeseFollower) Lua C bridge. */
bool32 ModCompanion_HasLua(const char *id);
bool32 ModCompanion_DispatchInit(const char *id, struct PlayerActor *owner);
bool32 ModCompanion_DispatchUpdate(const char *id);
bool32 ModCompanion_DispatchCommand(const char *id, s16 cmd, struct PlayerActor *p);
void ModCompanion_OnTaskDestroy(void);

#endif // GUARD_PLATFORM_SHARED_MOD_LUA_MOVES_API_H
