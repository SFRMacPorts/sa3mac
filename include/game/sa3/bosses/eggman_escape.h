#ifndef INC_GAME_SA3_BOSSES_EGGMAN_ESCAPE_H
#define INC_GAME_SA3_BOSSES_EGGMAN_ESCAPE_H

// TODO: Might be identical to HyberEggRoboStrc194
typedef struct {
    /* 0x00 */ PointS32 qPos;
    /* 0x08 */ s32 qMotionX;
    /* 0x0C */ s32 qMotionY;
    /* 0x10 */ s32 reserved10;
    /* 0x14 */ s16 timer;
    /* 0x16 */ u16 counter;
    /* 0x18 */ u16 state;
    /* 0x1A */ s16 pad1A;
} EggmanEscapeActor; /* 0x1C */

// TODO: Probably identical to HyberEggRoboPlatform?
typedef struct {
    /* 0x00 */ u8 entryMode;
    /* 0x01 */ u8 pad01;
    /* 0x02 */ u16 tfRotation;
    /* 0x04 */ u16 reserved4;
    /* 0x06 */ u16 reserved6;
    /* 0x08 */ u8 *tilePoolBlastParticles; /* unused: was sprite video memory */
    /* 0x0C */ u8 *tilePoolEggman; /* unused: was sprite video memory */
    /* 0x10 */ u8 *tilePoolGemerl; /* unused: was sprite video memory */
    /* 0x14 */ EggmanEscapeActor actors[3];
    /* 0x68 */ SpriteInstanceHb3 sprites[3]; // 0 : Eggman, 1 : Neo Egg Mobile, 2 : GemerlActor
    /* 0x110 */ SpriteAffineParams tf;
} EggmanEscapeScene; /* 0x11C */

void BossPalAnim_Create(s16 anim, s8 pattern, s16 param2, bool8 param3);
void BossCommon_DispatchCoopEvent(u8 *param0, s16 param1);
void BossCommon_ResetCoopSync(void);

void BossCommon_SeedCoopRandom(void);

TaskNode *BossParticle_Create(u8 stateIndex, s16 x, s16 y, s16 speed, u16 angle, u8 lifetime, s16 gravity);

#endif // INC_GAME_SA3_BOSSES_EGGMAN_ESCAPE_H
