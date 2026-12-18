#ifndef INC_GAME_SA3_BOSSES_GEMERL_H
#define INC_GAME_SA3_BOSSES_GEMERL_H

#include "game/shared/stage/player.h" // PlayerActor

struct GemerlActor;
struct GemerlAttackUnit;

typedef bool32 (*GemerlStepFn)(struct GemerlActor *);
typedef bool32 (*GemerlAttackStepFn)(struct GemerlAttackUnit *);

typedef struct GemerlActor {
    /* 0x00 */ GemerlStepFn stepFn;
    /* 0x04 */ u8 *tilePool; /* unused: was sprite video memory */
    /* 0x08 */ s32 qPosX;
    /* 0x0C */ s32 qPosY;
    /* 0x14 */ s32 qRestY;
    /* 0x14 */ s16 qVelX;
    /* 0x16 */ s16 qVelY;
    /* 0x18 */ s16 stateTimer;
    /* 0x1A */ u16 wavePhase;
    /* 0x1C */ u8 *controlFlagPtr;
    /* 0x20 */ s8 hitPoints;
    /* 0x21 */ s8 invincibilityTimer;
    /* 0x22 */ s8 hitStunFrames;
    /* 0x23 */ u8 zone;
    /* 0x24 */ u8 missileActive[10];
    /* 0x2E */ u8 attackIndex;
    /* 0x2F */ u8 missilesFired;
    /* 0x30 */ u8 missileSerial;
    /* 0x31 */ u8 releaseMissiles;
    /* 0x32 */ u8 effectTimer;
    /* 0x33 */ u8 spritesLoaded;
    /* 0x34 */ u8 pad34[0x6];
    /* 0x33 */ s16 baseY;
    /* 0x3C */ SpriteInstanceHb2 sprBody;
    /* 0x6C */ SpriteAffineParams tfBody;
    /* 0x78 */ SpriteInstance sprDashDust;
    /* 0xA0 */ SpriteInstance sprImpactFx;
    /* 0xA0 */ SpriteInstance sprExplosion;
} GemerlActor; /* 0xF0 */

typedef struct {
    /* 0x00 */ GemerlStepFn stepFn;
    /* 0x04 */ s16 timerByHp[4];
    /* 0x0C */ u8 refaceOnEnter;
    /* 0x0D */ s8 pad0D;
    /* 0x0E */ AnimIndex animId;
    /* 0x10 */ u8 animVariant;
} GemerlStateDef;

typedef struct GemerlAttackUnit {
    /* 0x00 */ GemerlAttackStepFn stepFn;
    /* 0x04 */ s32 qX; // x
    /* 0x08 */ s32 qY; // y
    /* 0x04 */ s32 qPrevX; // x
    /* 0x08 */ s32 qPrevY; // y
    /* 0x14 */ s16 accel;
    /* 0x16 */ s16 qVelX;
    /* 0x18 */ s16 qVelY;
    /* 0x1A */ s16 timer;
    /* 0x1C */ u8 *activeFlag;
    /* 0x20 */ u8 *releaseFlag;
    /* 0x24 */ u8 behaviorIndex;
    /* 0x25 */ u8 serialIndex;
    /* 0x26 */ u8 slotIndex;
    /* 0x27 */ u8 facingRight;
    /* 0x27 */ u8 launcherHitPoints;
    /* 0x2C */ PlayerActor *playerPair[2];
    /* 0x34 */ GemerlActor *gemerl;
    /* 0x38 */ SpriteInstance sprBody;
    /* 0x60 */ SpriteAffineParams tfBody;
    /* 0x6C */ SpriteInstance sprTrail[4];
} GemerlAttackUnit; /* 0x10C */

typedef struct {
    /* 0x00 */ GemerlAttackStepFn primaryStepFn;
    /* 0x04 */ GemerlAttackStepFn secondaryStepFn;
    /* 0x08 */ u8 missileCount;
} GemerlAttackSpec;

extern bool32 Gemerl_StateIdleStart(GemerlActor *gemerl);
extern bool32 Gemerl_StateIdleHoverA(GemerlActor *gemerl);
extern bool32 Gemerl_StateIdleHoverB(GemerlActor *gemerl);
extern bool32 Gemerl_StateDashWindup(GemerlActor *gemerl);
extern bool32 Gemerl_StateHitPause(GemerlActor *gemerl);
extern bool32 Gemerl_StateDash(GemerlActor *gemerl);
extern bool32 Gemerl_StateDashBrake(GemerlActor *gemerl);
extern bool32 Gemerl_StateTurnAround(GemerlActor *gemerl);
extern bool32 Gemerl_StateFlyOffDefeated(GemerlActor *gemerl);
extern bool32 Gemerl_StateHitRecover(GemerlActor *gemerl);
extern bool32 Gemerl_StateIntroFall(GemerlActor *gemerl);
extern bool32 Gemerl_StateIntroLanded(GemerlActor *gemerl);
extern bool32 Gemerl_StateIntroPose(GemerlActor *gemerl);
extern bool32 Gemerl_StateIntroStartDash(GemerlActor *gemerl);
extern bool32 Gemerl_StateJumpCrouch(GemerlActor *gemerl);
extern bool32 Gemerl_StateJumpRise(GemerlActor *gemerl);
extern bool32 Gemerl_StateJumpAimAtPlayer(GemerlActor *gemerl);
extern bool32 Gemerl_StateJumpSpinFall(GemerlActor *gemerl);
extern bool32 Gemerl_StateJumpLand(GemerlActor *gemerl);
extern bool32 Gemerl_StateJumpSlide(GemerlActor *gemerl);
extern bool32 Gemerl_StateVolleyStart(GemerlActor *gemerl);
extern bool32 Gemerl_StateVolleyFire(GemerlActor *gemerl);
extern bool32 Gemerl_StateVolleyAwaitMissiles(GemerlActor *gemerl);
extern bool32 Gemerl_StateGrabApproach(GemerlActor *gemerl);
extern bool32 Gemerl_StateGrabLunge(GemerlActor *gemerl);
extern bool32 Gemerl_StateGrabCarry(GemerlActor *gemerl);
extern bool32 Gemerl_StateGrabRelease(GemerlActor *gemerl);
extern bool32 Gemerl_StatePickAttackAfterVolley(GemerlActor *gemerl);
extern bool32 Gemerl_StateSweepCrouch(GemerlActor *gemerl);
extern bool32 Gemerl_StateSweepRise(GemerlActor *gemerl);
extern bool32 Gemerl_StateSweepAim(GemerlActor *gemerl);
extern bool32 Gemerl_StateSweepFire(GemerlActor *gemerl);
extern bool32 Gemerl_StateSweepAwaitMissiles(GemerlActor *gemerl);
extern bool32 Gemerl_StateSweepDescend(GemerlActor *gemerl);
extern bool32 Gemerl_StateSweepRecover(GemerlActor *gemerl);
extern bool32 Gemerl_StateBarrageCrouch(GemerlActor *gemerl);
extern bool32 Gemerl_StateBarrageRise(GemerlActor *gemerl);
extern bool32 Gemerl_StateBarrageBrake(GemerlActor *gemerl);
extern bool32 Gemerl_StateBarrageHoldHigh(GemerlActor *gemerl);
extern bool32 Gemerl_StateBarrageSettleCenter(GemerlActor *gemerl);
extern bool32 Gemerl_StateBarrageSpinFire(GemerlActor *gemerl);
extern bool32 Gemerl_StateBarrageSnapToEdge(GemerlActor *gemerl);
extern bool32 Gemerl_StateBarrageDropIn(GemerlActor *gemerl);
extern bool32 Gemerl_StateBarrageDescend(GemerlActor *gemerl);
extern bool32 Gemerl_StateBarrageRecover(GemerlActor *gemerl);
extern bool32 Gemerl_StateIdleHoverC(GemerlActor *gemerl);
extern bool32 Gemerl_StatePickAttack(GemerlActor *gemerl);
extern bool32 Gemerl_StateDefeatedHover(GemerlActor *gemerl);
extern bool32 Gemerl_StateDefeatedStagger(GemerlActor *gemerl);
extern bool32 Gemerl_StateCoopDefeatedFall(GemerlActor *gemerl);
extern bool32 Gemerl_StateCoopIdle(GemerlActor *gemerl);

extern void Gemerl_SetDustDash(GemerlActor *gemerl);

extern void GemerlAttack_Create(GemerlActor *gemerl, u8 behaviorIndex, u8 slotIndex, u8 serialIndex);

extern const GemerlStateDef kGemerlStateTable[];

extern const GemerlAttackSpec kGemerlAttackBehaviors[10];

#endif // INC_GAME_SA3_BOSSES_GEMERL_H
