#ifndef GUARD_SA3_BOSS_EXTRA_H
#define GUARD_SA3_BOSS_EXTRA_H

#include "game/shared/stage/player.h" // Player

typedef enum {
    NAP_SONIC,
    NAP_EGGMAN,

    NAP_COUNT
} ENonAggressionPlayers;

typedef struct {
    /* 0x00 */ s32 qWorldX;
    /* 0x04 */ s32 qWorldY;
    /* 0x08 */ s32 unk8;
    /* 0x0C */ s32 unkC;
    /* 0x10 */ s16 unk10;
    /* 0x12 */ u16 unk12;
    /* 0x14 */ u16 unk14;
    /* 0x16 */ u8 unk16;
} UltimateGemerlSub10C; /* 0x18 */

typedef struct {
    /* 0x00 */ s32 qWorldX;
    /* 0x04 */ s32 qWorldY;
    /* 0x08 */ u8 filler8[0x8];
    /* 0x10 */ s16 unk10;
} UltimateGemerlSub16C; /* 0x14 */

typedef struct {
    /* 0x000 */ u8 lives;
    /* 0x001 */ u8 unk1[3];
    /* 0x004 */ s16 unk4;
    /* 0x006 */ s16 ringCountdownDelay;
    /* 0x008 */ u16 unk8;
    /* 0x00A */ u8 unkA;
    /* 0x00B */ u8 unkB;
    /* 0x00C */ u8 unkC;
    /* 0x00D */ u8 unkD;
    /* 0x00E */ u8 unkE;
    /* 0x00F */ u8 unkF;
    /* 0x010 */ s16 unk10;
    /* 0x012 */ u16 unk12;
    /* 0x014 */ s16 unk14;
    /* 0x016 */ u8 unk16;
    /* 0x017 */ u8 unk17;
    /* 0x018 */ s32 unk18;
    /* 0x01C */ u8 *vram1C; /* unused: was sprite video memory */
    /* 0x020 */ u8 *vram20; /* unused: was sprite video memory */
    /* 0x024 */ u8 *vram24; /* unused: was sprite video memory */
    /* 0x028 */ Player *players[NAP_COUNT]; // 0 : Sonic, 1 : Eggman
    /* 0x030 */ Task *taskCutscene; // -> (AltarEmeraldCutsceneEggmanEscape *)
    /* 0x034 */ u32 unk34;
    /* 0x038 */ u8 filler38[0x4];
    /* 0x03C */ Rect8 unk3C;
    /* 0x040 */ u8 filler40[0x8];
    /* 0x048 */ s32 unk48;
    /* 0x04C */ s32 unk4C;
    /* 0x050 */ u8 filler50[0x8];
    PlayerUnk148 sonicUnk148;
    PlayerUnk148 eggmanUnk148;
    /* 0x09C */ s32 qUnk9C;
    /* 0x0A0 */ s32 qUnkA0;
    /* 0x0A4 */ s32 unkA4;
    /* 0x0A8 */ s32 unkA8;
    /* 0x0AC */ u8 fillerAC[0x4];
    /* 0x0B0 */ s32 qUnkB0;
    /* 0x0B4 */ s32 qUnkB4;
    /* 0x0B8 */ u16 rotation;
    /* 0x0BA */ u8 unkBA;
    /* 0x0BB */ u8 unkBB;
    /* 0x0BC */ u8 unkBC[7];
    /* 0x0C3 */ u8 unkC3;
    /* 0x0C4 */ u8 unkC4[7];
    /* 0x0CC */ u16 unkCC;
    /* 0x0CE */ u16 unkCE;
    /* 0x0D0 */ s32 unkD0[3];
    /* 0x0DC */ u8 fillerDC[0x4];
    /* 0x0E0 */ u16 unkE0;
    /* 0x0E2 */ u8 unkE2;
    /* 0x0E3 */ u8 unkE3;
    /* 0x0E4 */ s32 unkE4[2];
    /* 0x0EC */ u8 unkEC;
    /* 0x0ED */ u8 unkED;
    /* 0x0EE */ u8 unkEE;
    /* 0x0EF */ u8 unkEF;
    /* 0x0F0 */ u16 unkF0;
    /* 0x0F2 */ u16 unkF2;
    /* 0x0F4 */ s32 qUnkF4;
    /* 0x0F8 */ s32 qUnkF8;
    /* 0x0FC */ s32 unkFC;
    /* 0x100 */ s32 unk100;
    /* 0x104 */ s32 unk104;
    /* 0x108 */ u8 unk108;
    /* 0x10C */ UltimateGemerlSub10C strc10C[4];
    /* 0x16C */ UltimateGemerlSub16C strc16C[4][6];
    /* 0x34C */ u8 filler34C[0x40];
    /* 0x38C */ Sprite spr38C;
    /* 0x3B4 */ Sprite spr3B4[4];
    /* 0x454 */ Sprite spr454[4][6];
    /* 0x814 */ Sprite spr814;
    /* 0x83C */ SpriteTransform tf83C;
    /* 0x848 */ SpriteTransform tf848[4];
} UltimateGemerl; /* 0x878 */

typedef struct {
    /* 0x00 */ s32 qWorldX;
    /* 0x04 */ s32 qWorldY;
    /* 0x08 */ s16 unk8;
    /* 0x0A */ s16 unkA;
    /* 0x0C */ s16 unkC;
    /* 0x0E */ u8 unkE;
    /* 0x10 */ Sprite s;
} UltimateGemerlExplosion; /* 0x38 */

// -> (AltarEmeraldCutsceneEggmanEscape *)
void CreateUltimateGemerlForCutscene(Task *taskCutscene);
void CreateUltimateGemerlBoss(void);
void BossExtra_CreateExplosion(s16 arg0, s16 arg1, s16 arg2, u16 arg3, u8 arg4);

#endif // GUARD_SA3_BOSS_EXTRA_H
