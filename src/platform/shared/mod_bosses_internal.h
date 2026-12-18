#ifndef GUARD_PLATFORM_SHARED_MOD_BOSSES_INTERNAL_H
#define GUARD_PLATFORM_SHARED_MOD_BOSSES_INTERNAL_H

#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "global.h"
#include "core.h"
#include "sprite.h"
#include "task.h"
#include "trig.h"
#include "constants/move_states.h"
#include "constants/songs.h"
#include "constants/zones.h"
#include "lib/m4a/m4a.h"
#include "game/sa3/stage/stage.h"
#include "game/shared/stage/camera.h"
#include "game/shared/stage/music_manager.h"
#include "game/shared/stage/player.h"
#include "game/shared/stage/player_callbacks.h"
#include "game/shared/stage/screen_shake.h"
#include "platform/shared/grow_list.h"
#include "platform/shared/mod_audio.h"
#include "platform/shared/mod_bosses.h"
#include "platform/shared/mod_characters.h"
#include "platform/shared/mod_content.h"
#include "platform/shared/mod_events.h"
#include "platform/shared/mod_lua.h"
#include "platform/shared/mod_lua_api_ext.h"
#include "platform/shared/mod_lua_moves_api.h"
#include "platform/shared/mod_player_states.h"
#include "platform/shared/color_store.h"
#include "mod_lua_content_internal.h"
#include "platform/shared/mod_sprites.h"
#include "platform/shared/sprite_store.h"
#include "platform/shared/video_config.h"

#include "lua.h"
#include "lauxlib.h"

/* External boss / stage C helpers */
extern bool32 BossCommon_IsCheeseColliding(SpriteInstance *s);
extern void PlayerExtraBoss_EnterBounceBack(PlayerActor *p);
extern void PlayerSuperSonic_EnterDashRebound(PlayerActor *p);
extern void BossFinal_InitBg0(void);
extern void BossFinal_SetBg0Scroll(s32 worldX, s32 worldY, bool32 visible);
extern void BossFinal_TriggerEnding(void);
extern void BossExtra_TriggerEnding(void);
extern void BossExtra_KillZeroRings(void);
extern bool32 BossExtra_CheckEggmanShellHit(f32 coreX, f32 coreY, s16 x1, s16 y1, s16 x2, s16 y2);
extern void Player_OfferEnemyTarget(s32 x, s32 y);
extern void Rings_PlayPickupSound(void);

#define BOSS_ID_MAX         256
#define BOSS_PATH_MAX       256
#define BOSS_MERGE_DEPTH    32
#define BOSS_PART_NAME_MAX  64
#define BOSS_DEFAULT_INVULN 30

#define BOSS_BOX_HURTBOX    0
#define BOSS_BOX_ATTACK     1
#define BOSS_BOX_SOLID      2
#define BOSS_BOX_CUSTOM0    3
#define BOSS_BOX_SLOTS      16

#define BOSS_HANDLE_MT      "sa3.boss_handle"
#define BOSS_PART_MT        "sa3.boss_part"

typedef struct {
    char path[BOSS_PATH_MAX];
    s32 folder;
} BossChange;

typedef struct {
    char id[BOSS_ID_MAX];
    int defRef;
    s32 addedBy;
    s32 replacedBy;
    s32 disabledBy;
    BossChange *changes;
    int changeCount;
    int changeCap;
} BossEntry;

typedef struct {
    bool8 valid;
    bool8 oneWay;
    s16 x1, y1, x2, y2;
} BossBox;

typedef struct {
    bool8 inUse;
    bool8 worldPos;
    bool8 visible;
    bool8 flipH;
    bool8 flipV;
    bool8 variantWarned;
    bool8 hasPrevPos;
    u8 priority;
    u8 oamOrder;
    char name[BOSS_PART_NAME_MAX];
    f32 x, y;
    f32 ox, oy;
    f32 prevX, prevY;
    f32 rotation;
    f32 scaleX, scaleY;
    f32 speed;
    int animId;
    u8 variant;
    u16 colors;
    u16 look;
    int spriteIdx;
    u32 spriteGen;
    SpriteInstance solidSpr;
    BossBox boxes[BOSS_BOX_SLOTS];
} BossPart;

typedef struct {
    bool8 inUse;
    bool8 screenRelative;
    bool8 damagesPlayer;
    f32 x, y;
    f32 vx, vy;
    f32 gravity;
    s16 radius;
    s32 life;
    int spriteIdx;
    u32 spriteGen;
} BossProjectile;

typedef struct {
    bool8 inUse;
    f32 x, y;
    int spriteIdx;
    u32 spriteGen;
} BossRing;

typedef struct {
    bool8 enabled;
    s32 every;
    s32 timer;
    s32 count;
    f32 spacing;
    f32 baseY;
    f32 aheadX;
    int pattern; /* 0 = line, 1 = arc, 2 = wave */
    int animId;
} BossRingFeed;

typedef struct {
    bool8 enabled;
    bool8 fly;
    bool8 hasMaxScreenX;
    f32 minScreenX;
    f32 maxScreenX;
    f32 fallBehindX;
} BossAutorunCfg;

typedef struct LuaBoss {
    u32 gen;
    struct TaskNode *task;
    char id[BOSS_ID_MAX];
    char style[32];
    int modIdx;
    int selfRef;
    int defRef;
    u8 *phaseOut;
    u8 triggerPhase;

    f32 worldX, worldY;
    f32 screenX, screenY;
    bool8 screenRelative;

    bool8 hasHp;
    s32 hp;
    s32 maxHp;
    s32 invulnFrames;
    s32 defaultInvuln;
    s32 phase;
    bool8 defeated;
    bool8 introDone;
    bool8 destroying;
    bool8 destroyPending;
    bool8 awaitingTriggerDestroy;
    bool8 ownsLoopRegion;
    bool8 bg0Active;

    bool8 arenaLocked;
    bool8 arenaHasY;
    s32 arenaMinX, arenaMaxX, arenaMinY, arenaMaxY;

    bool8 vLoopActive;
    bool8 vLoopWrappedThisFrame;
    s32 vLoopMinY;
    s32 vLoopDelta;

    bool8 vCamSpanActive;
    s32 vCamThresholdY;
    s32 vCamSpanBelow;
    s32 vCamSpanAbove;
    s32 vCamMaxYOffset;

    bool8 scrollActive;
    f32 scrollSpeed;
    f32 scrollAccel;
    f32 scrollMaxSpeed;
    f32 scrollAccum;

    BossPart **parts;
    int partCount;
    int partCap;

    BossProjectile *projs;
    int projCount;
    int projCap;

    BossRing *rings;
    int ringCount;
    int ringCap;

    BossRingFeed ringFeed;
    BossAutorunCfg autorun;
} LuaBoss;

typedef struct {
    LuaBoss *boss;
    u32 gen;
} BossHandleUD;

typedef struct {
    LuaBoss *boss;
    u32 gen;
    int partIdx;
} BossPartUD;

/* Shared active boss tracking (defined in mod_bosses_parts.c) */
extern LuaBoss **gModBosses_ActiveBosses;
extern int gModBosses_ActiveBossCount;
extern int gModBosses_ActiveBossCap;

/* Active boss list, collision/arena helpers & part userdata (mod_bosses_parts.c) */
void BossInt_ActiveBossAdd(LuaBoss *b);
void BossInt_ActiveBossRemove(LuaBoss *b);
bool32 BossInt_IsBossInActiveList(const LuaBoss *b, u32 gen, bool32 allowDestroying);
LuaBoss *BossInt_CheckBossSelf(lua_State *L, int idx);
int BossInt_ResolveAnimArg(lua_State *L, int idx);
bool32 BossInt_ReadBoxTable(lua_State *L, int idx, BossBox *out);
void BossInt_PartWorldOrigin(const LuaBoss *b, const BossPart *part, f32 *outX, f32 *outY);
bool32 BossInt_PlayerOverlapsBox(const PlayerActor *p, f32 bx1, f32 by1, f32 bx2, f32 by2);
bool32 BossInt_IsPlayerAttacking(const PlayerActor *p);
bool32 BossInt_PlayerAttackOverlapsBox(const PlayerActor *p, f32 bx1, f32 by1, f32 bx2, f32 by2);
bool32 BossInt_CheeseOverlapsBox(f32 wx, f32 wy, s16 x1, s16 y1, s16 x2, s16 y2);
bool32 BossInt_HurtPlayer(PlayerActor *p);
void BossInt_ClampArenaBounds(s32 *ioMinX, s32 *ioMaxX, s32 *ioMinY, s32 *ioMaxY, bool32 hasY);
int BossInt_ActivePlayerCount(void);
void BossInt_PartSyncSprite(const LuaBoss *b, BossPart *part);
void BossInt_DetachPartSolid(BossPart *part);
void BossInt_PushPartUD(lua_State *L, LuaBoss *b, int partIdx);
void BossInt_RegisterPartMetatable(lua_State *L);

/* Boss instance methods (mod_bosses_methods.c) */
void BossInt_SpawnRingGroup(LuaBoss *b);
void BossInt_RegisterBossMetatable(lua_State *L);

/* Task_LuaBoss lifecycle, loop region & runtime queries (mod_bosses_runtime.c) */
u8 BossInt_GetTriggerPhase(const LuaBoss *b);
LuaBoss *BossInt_FindActiveHandle(lua_State *L, int idx);
bool32 BossInt_SetTriggerPhase(lua_State *L, LuaBoss *b, u8 phase);
void BossInt_SyncToLua(lua_State *L, LuaBoss *b);
void BossInt_SyncFromLua(lua_State *L, LuaBoss *b);
bool32 BossInt_CallHook(lua_State *L, LuaBoss *b, const char *hookName, int extraArgs);
void BossInt_UpdatePartSprites(LuaBoss *b);
void BossInt_DestroyAllParts(LuaBoss *b);
void BossInt_DestroyAllProjs(LuaBoss *b);
void BossInt_DestroyAllRings(LuaBoss *b);
void BossInt_CleanupResources(LuaBoss *b);
void BossInt_TaskLuaBoss(void);
void BossInt_TaskDestructorLuaBoss(struct TaskNode *t);
void BossInt_RegisterLoopApi(lua_State *L);

#endif /* GUARD_PLATFORM_SHARED_MOD_BOSSES_INTERNAL_H */
