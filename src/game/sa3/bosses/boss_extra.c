#include "global.h"
#include "core.h"
#include "trig.h"
#include "flags.h"
#include "bg_triangles.h"
#include "lib/m4a/m4a.h"
#include "malloc_vram.h"
#include "game/bosses.h"
#include "game/shared/stage/music_manager.h"
#include "game/shared/stage/player.h"
#include "game/shared/stage/player_callbacks.h" // sub_80105F0
#include "game/save.h"
#include "multi_sio_stuff.h" // sub_8027674
#include "game/sa3/bosses/boss_extra.h"
#include "game/sa3/bosses/eggman_escape.h" // SetFixedRandomIfTimeAttackMode(), AltarEmeraldCutsceneEggmanEscape
#include "game/sa3/stage/stage.h"
#include "constants/animations.h"
#include "constants/songs.h"

#define WINDOW_INCREMENT(window, wordCount) ((int_vcount *)(((u8 *)(window)) + ((wordCount)*gHBlankCopySize)))

u8 sub_878_80863FC(UltimateGemerl *arg0, Player *arg1);
u8 sub_878_80865B0(UltimateGemerl *arg0, Player *arg1);
u8 sub_878_8086774(UltimateGemerl *arg0, Player *arg1);
void sub_8010C58(Player *p);

void sub_80870E4(winreg_t);
void sub_808717C(UltimateGemerl *boss);
void ExtraBoss_CreateMissile(UltimateGemerl *boss, u8 arg1);
bool8 sub_878_80867FC(UltimateGemerl *boss, u8 arg1);
void sub_8087188(UltimateGemerl *arg0, s16 arg1, s16 arg2, s16 arg3);
void BossExtra_CreateExplosion(s16 arg0, s16 arg1, s16 arg2, u16 arg3, u8 arg4, u8 *vram);
void Task_38_8086E58(void);
void TaskDestructor_38_8087234(Task *t);

extern const u16 gUnknown_080D5D50[10];
extern u8 gUnknown_080D5D64[0x80];
extern u8 gUnknown_080D5DE4[0x80];
extern const Vec2_32 gUnknown_080D5E64[4];
extern const s32 gUnknown_080D5D20[4];
#if PORTABLE
extern void sa2__sub_8005FB4(u8 bg, s16 param1, s16 param2, s16 param3, s16 param4);
extern void sa2__sub_8007A08(u8 bg, s16 param1, s16 param2, s16 param3, s16 param4);
#else
extern void sa2__sub_8005FB4(u8 bg, u8 param1, u8 param2, u8 param3, u8 param4);
extern void sa2__sub_8007A08(u8 bg, u8 param1, u8 param2, u8 param3, u8 param4);
#endif

extern void sub_805602C(void);

typedef void (*ExtraBossFunc0)(UltimateGemerl *boss);
extern bool32 sub_8010184(Sprite *s, s32 offsetX, s32 offsetY, s16 hbIndex, Player *p);
void sub_8010C88(Player *p);

extern const u16 gAnimPatternBossExtraElectricSpark[3][2]; // 0x080D5D0C
extern u8 gUnknown_080D5D18[5];
extern u8 gUnknown_080D5D30[0x20]; // TODO: Might be [0x1F]?
extern const s16 gUnknown_080D5FC4[0xA8];
extern const ExtraBossFunc0 gUnknown_08E2ED50[16];

#if PORTABLE
extern const s16 gUnknown_080D5E84[160];
#else
extern winreg_t gUnknown_080D5E84[DISPLAY_HEIGHT];
#endif

static inline void sub_808706C_inline(UltimateGemerl *boss, u8 handType)
{
    Sprite *s;
    u8 i;

    for (i = 0; i < ARRAY_COUNT(boss->spr3B4); i++) {
        s = &boss->spr3B4[i];
        if (handType == 0) {
            s->anim = ANIM_BOSS_EXTRA_CLAW;
            s->variant = 1;
        } else {
            s->anim = ANIM_BOSS_EXTRA_CLAW;
            s->variant = 0;
        }
    }
}

static inline void sub_8087038_inline(UltimateGemerl *boss, u8 value) { boss->unkEF = value; }

void CreateUltimateGemerlBoss(void)
{
    Task *t = TaskCreate(Task_878_8081E74, sizeof(UltimateGemerl), 0x3100U, 0U, TaskDestructor_878_8081D64);
    UltimateGemerl *boss = TASK_DATA(t);
    gStageData.taskBoss = t;

    if (gStageData.difficulty == DIFFICULTY_NORMAL) {
        boss->lives = 12;
    } else {
        boss->lives = 10;
    }

    boss->unk10 = 1;
    boss->unk12 = 0;
    boss->unk4 = 1;
    boss->unk8 = 0;
    boss->unk1[0] = 0;
    boss->unkA = 0;
    boss->unkC = 0;
    boss->unkD = 0;
#if PORTABLE
    boss->eggmanUnk148.c.tiles = NULL;
#else
    boss->vram6C = NULL;
#endif
    boss->unk17 = 0;
    boss->unk18 = 0;
    gBgScrollRegs[0][0] = 104;
    gBgScrollRegs[0][1] = 48;
    gDispCnt &= ~DISPCNT_BG0_ON;
    gCamera.SA2_LABEL(unk50) |= 1;
    boss->spr38C.tiles = NULL;
    boss->spr3B4[0].tiles = NULL;
    boss->spr454[0][0].tiles = NULL;
    boss->spr814.tiles = NULL;
    boss->vram1C = NULL;
    boss->vram20 = NULL;
    boss->vram24 = NULL;
#if PORTABLE
    boss->eggmanUnk148.c.tiles = NULL;
    boss->eggmanUnk148.d.s.tiles = NULL;
#else
    boss->vram6C = NULL;
    boss->spr74.tiles = NULL;
#endif
    SetFixedRandomIfTimeAttackMode();
    boss->players[NAP_SONIC] = &gPlayers[PLAYER_1];
    boss->players[NAP_EGGMAN] = &gPlayers[PLAYER_2];
#if PORTABLE
    boss->players[NAP_SONIC]->unk148.ptr = &boss->sonicUnk148;
    boss->players[NAP_EGGMAN]->unk148.ptr = &boss->eggmanUnk148;
    boss->eggmanUnk148.b.unk8 = 0;
#else
    boss->players[NAP_SONIC]->unk148.ptr = (PlayerUnk148 *)&boss->filler58[0];
    boss->players[NAP_EGGMAN]->unk148.ptr = (PlayerUnk148 *)&boss->filler68[0];
    boss->unk70 = 0;
#endif
    sub_878_80853D8(boss);
}

void TaskDestructor_878_8081D64(Task *t)
{
    UltimateGemerl *boss = TASK_DATA(t);

    if (boss->spr38C.tiles != NULL) {
        VramFree(boss->spr38C.tiles);
    }
    if (boss->spr3B4[0].tiles != NULL) {
        VramFree(boss->spr3B4[0].tiles);
    }
    if (boss->spr454[0][0].tiles != NULL) {
        VramFree(boss->spr454[0][0].tiles);
    }
    if (boss->spr814.tiles != NULL) {
        VramFree(boss->spr814.tiles);
    }

    if (boss->unk1[0] != 6) {
        if (boss->vram1C != NULL) {
            VramFree(boss->vram1C);
        }
        if (boss->vram20 != NULL) {
            VramFree(boss->vram20);
        }
        if (boss->vram24 != NULL) {
            VramFree(boss->vram24);
        }
#if PORTABLE
        if (boss->eggmanUnk148.c.tiles != NULL) {
            VramFree(boss->eggmanUnk148.c.tiles);
        }
        if (boss->eggmanUnk148.d.s.tiles != NULL) {
            VramFree(boss->eggmanUnk148.d.s.tiles);
        }
#else
        if (boss->vram6C != NULL) {
            VramFree(boss->vram6C);
        }
        if (boss->spr74.tiles != NULL) {
            VramFree(boss->spr74.tiles);
        }
#endif
    }
}

void CreateUltimateGemerlForCutscene(Task *taskCutscene)
{
    UltimateGemerl *boss;

    boss = TASK_DATA(TaskCreate(Task_878_8086FA4, sizeof(UltimateGemerl), 0x2100U, 0U, TaskDestructor_878_8086ED8));
    boss->taskCutscene = taskCutscene; // -> (AltarEmeraldCutsceneEggmanEscape *)
    boss->unk4 = 1;
    boss->unk8 = 0;
    boss->unk1[0] = 6;
    boss->unkA = 0;
    boss->unkC = 0;
    boss->unkD = 0;
    boss->unk17 = 0;
    boss->unk18 = 0;
#if PORTABLE
    boss->eggmanUnk148.c.tiles = NULL;
    boss->eggmanUnk148.d.s.tiles = NULL;
#else
    boss->vram6C = NULL;
#endif
    boss->players[NAP_SONIC] = &gPlayers[PLAYER_1];
    boss->players[NAP_EGGMAN] = &gPlayers[PLAYER_2];
    boss->spr38C.tiles = NULL;
    boss->spr454[0][0].tiles = NULL;
    sub_878_8081FBC(boss);
    sub_878_8082A4C(boss);
}

void Task_878_8081E74(void)
{
    UltimateGemerl *boss = TASK_DATA(gCurTask);
    if (gStageData.unk4 == 3) {
        gDispCnt &= ~(DISPCNT_WIN0_ON | DISPCNT_WIN1_ON);
        gDispCnt &= ~DISPCNT_BG0_ON;
        gCamera.SA2_LABEL(unk50) &= ~1;
        boss->unk4 = 1;
        boss->unk8 = 0;
        boss->ringCountdownDelay = TIME(0, 1);
        sub_878_8081FBC(boss);
        sub_878_80824F4(boss);
        boss->vram1C = VramMalloc(16);
        boss->vram20 = VramMalloc(16);
        boss->vram24 = NULL;
        gCurTask->main = Task_878_8086F08;
    }
}

// TODO: Fake-match! (sorta, just very confusingy done)
void sub_878_8081EFC(UltimateGemerl *boss)
{
    Player *temp_r2;
    Player *temp_r2_2;
    Player *temp_r2_3;
    u16 temp_r0;
    u16 temp_r0_2;
    u8 temp_r0_3;

    if (gStageData.rings != 0) {
        if (boss->lives != 0) {
            goto else_block;
        }
    } else {
        {
            if (gStageData.unk4 != 7) {
                if (!(boss->players[NAP_SONIC]->moveState & 0x100)) {
                    SetPlayerCallback(boss->players[NAP_SONIC], sub_80105F0);
                }
                if (!(boss->players[NAP_EGGMAN]->moveState & 0x100)) {
                    SetPlayerCallback(boss->players[NAP_EGGMAN], sub_80105F0);
                }
            }
#if PORTABLE
            if (boss->sonicUnk148.a.unk7 == 1) {
                boss->sonicUnk148.a.unk7++;
#else
            if (boss->unk5F == 1) {
                boss->unk5F++;
#endif
                boss->unk4 = 1;
                boss->unk8 = 0;
                boss->unk1[0] = 7;
                boss->unkD = boss->unkC;
            }
            return;
        }

    else_block:
        if (gStageData.unk4 == 7) {
            boss->unk1[0] = gStageData.unk4;
            return;
        }
        if (!(boss->players[NAP_SONIC]->moveState & 0x100)) {
            if (--boss->ringCountdownDelay == 0) {
                boss->ringCountdownDelay = TIME(0, 1);
                gStageData.rings--;
                if (gStageData.rings == 0) {
                    SetPlayerCallback(boss->players[NAP_SONIC], sub_80105F0);
                    SetPlayerCallback(boss->players[NAP_EGGMAN], sub_80105F0);
                }
            }
        }
    }
}

void sub_878_8081FBC(UltimateGemerl *boss)
{
    if (boss->unk1[0] != 6) {
        boss->qUnk9C = Q(gCamera.x + DISPLAY_WIDTH - 40);
        boss->qUnkA0 = Q(120);
        boss->qUnkF4 = Q(gCamera.x + DISPLAY_CENTER_X);
        boss->qUnkF8 = Q(120);
        boss->qUnkB0 = Q(120);
        boss->qUnkB4 = 0;
        boss->unk108 = 1;
    } else {
        boss->qUnk9C = Q(gCamera.x + DISPLAY_CENTER_X);
        boss->qUnkA0 = Q(gCamera.y + DISPLAY_CENTER_Y);
        boss->qUnkF4 = Q(gCamera.x + DISPLAY_CENTER_X);
        boss->qUnkF8 = Q(gCamera.y + DISPLAY_CENTER_Y);
        boss->qUnkB0 = 0;
        boss->qUnkB4 = 0;
        boss->unk108 = 2;
    }
    boss->unkFC = 0;
    boss->rotation = 0;
    boss->unkA4 = 0x400;
    boss->unkEE = 0;
    boss->unkEF = 0;
    boss->unkF0 = 0;
    sub_8086FF8(boss, 0U);
    {
        Sprite *s = &boss->spr38C;
        SpriteTransform *tf = &boss->tf83C;
        s->tiles = VramMalloc(0x80U);
        s->anim = ANIM_BOSS_EXTRA_BODY;
        s->variant = 0;
        s->oamFlags = SPRITE_OAM_ORDER(10);
        s->animCursor = 0;
        s->qAnimDelay = 0;
        s->prevVariant = -1;
        s->animSpeed = 0x10;
        s->palId = 0;
        s->hitboxes[0].index = -1;
        s->frameFlags = 0x1000;
        if (boss->unk1[0] != 6) {
            s->frameFlags |= 0x2A;
            s->frameFlags |= 0x1000;
        }
        s->x = I(boss->qUnk9C) - gCamera.x;
        s->y = I(boss->qUnkA0) - gCamera.y;
        tf->rotation = boss->rotation;
        tf->x = s->x;
        tf->y = s->y;
        tf->qScaleX = Q(1);
        tf->qScaleY = Q(1);
        UpdateSpriteAnimation(&boss->spr38C);
    }
}

// TODO: Fake-match!
void sub_878_808211C(UltimateGemerl *boss)
{
#ifndef NON_MATCHING
    register s32 x asm("r0") = I(boss->players[0]->qWorldX);
    register s32 var_r1 asm("r1");
#else
    s32 x = I(boss->players[0]->qWorldX);
    s32 var_r1;
#endif
    x = (((x + (gCamera.unk6A * 2)) - gCamera.x));
    var_r1 = x - (DISPLAY_WIDTH - 60);

    if (var_r1 <= 0) {
        var_r1 = 0;
    } else {
        var_r1 = -var_r1;
    }
    if ((CURRENT_GAME_MODE == GAME_MODE_MP_STORY_COOP) && (var_r1 == 0)) {
        s32 x = (I(boss->players[1]->qWorldX));
        var_r1 = (gCamera.unk6A * 2);
        var_r1 = (x + var_r1);
        x = (var_r1 - gCamera.x);
        var_r1 = x - (DISPLAY_WIDTH - 60);
        if (var_r1 <= 0) {
            var_r1 = 0;
        } else {
            var_r1 = -var_r1;
        }
    }
    if (boss->unk1[0] == 7) {
        var_r1 = 0;
    }
    if ((gCamera.unk6A != 0) || (boss->unk17 != 0)) {
        if (boss->unk17 != 0) {
            boss->unk17--;
        }
        if (gCamera.unk6A != 0) {
            boss->unk17 = 1;
        }
        var_r1 = boss->unk18;
    }
    boss->unk18 = var_r1;
    boss->qUnkF4 = Q(gCamera.x + (var_r1 += DISPLAY_CENTER_X));
    boss->unkEE = 0;
    switch (boss->unkED) {
        case 0:
            break;
        case 1:
            boss->qUnkB0 -= Q(2);
            if (boss->qUnkB0 <= 0) {
                boss->qUnkB0 = 0;
                boss->unkEE = 1;
            }
            break;
        case 2:
            boss->qUnkB0 += Q(2);
            if (boss->qUnkB0 >= Q(120)) {
                boss->qUnkB0 = Q(120);
                boss->unkEE = 1;
            }
            break;
        case 3:
            boss->qUnkB0 = ((COS(boss->unkE0) * boss->unkFC) / 0x40);
            boss->qUnkB4 = ((SIN(boss->unkE0) * boss->unkFC) / 0x40);
            break;
        case 4:
            if (boss->qUnkB4 < 0) {
                boss->qUnkB4 += Q(0.5);
                if (boss->qUnkB4 >= 0) {
                    boss->qUnkB4 = 0;
                    boss->unkEE = 1;
                }
            } else {
                boss->qUnkB4 -= Q(0.5);
                if (boss->qUnkB4 <= 0) {
                    boss->qUnkB4 = 0;
                    boss->unkEE = 1;
                }
            }
            break;
        case 5:
            boss->qUnkB4 -= 0x80;
            if (boss->qUnkB4 <= -Q(96)) {
                boss->qUnkB4 = -Q(96);
                boss->unkEE = 1;
            }
            break;
        case 6:
            boss->qUnkB4 += Q(0.5);
            if (boss->qUnkB4 >= Q(96)) {
                boss->qUnkB4 = Q(96);
                boss->unkEE = 1;
            }
            break;
        case 8:
            boss->unkA8 = (s32)(boss->unkA8 + 4);
            boss->qUnkB0 += boss->unkA4;
            boss->qUnkB4 += boss->unkA8;
            break;
    }
    boss->qUnk9C = boss->qUnkF4 + boss->qUnkB0;
    boss->qUnkA0 = boss->qUnkF8 + boss->qUnkB4;
    sub_878_8082E2C(boss, 0U);
}

void sub_878_8082388(UltimateGemerl *boss)
{
    Sprite *s = &boss->spr38C;
    SpriteTransform *tf = &boss->tf83C;

    switch (boss->unk108) {
        case 1:
            s->x = I(boss->qUnk9C) - gCamera.x;
            s->y = I(boss->qUnkA0) - gCamera.y;
            tf->rotation = boss->rotation;
            tf->x = s->x;
            tf->y = s->y;
            TransformSprite(s, &boss->tf83C);
            UpdateSpriteAnimation(s);
            DisplaySprite(s);
            break;
        case 2:
            s->x = I(boss->qUnk9C) - gCamera.x;
            s->y = I(boss->qUnkA0) - gCamera.y;
            UpdateSpriteAnimation(s);
            DisplaySprite(s);
            break;
    }
}

void sub_878_8082428(UltimateGemerl *boss)
{
    Sprite *s = &boss->spr38C;

    switch (boss->unkEF) {
        case 0:
            break;
        case 50:
            boss->unkF0 = 6;
            s->anim = ANIM_BOSS_EXTRA_BODY;
            s->variant = 1;
            boss->unkEF++;
            break;
        case 51:
            if (--boss->unkF0 == 0) {
                s->anim = ANIM_BOSS_EXTRA_BODY;
                s->variant = 2;
                boss->unkEF++;
                break;
            }
            break;
        case 52:
            break;
        case 100:
            boss->unkF0 = 6;
            s->anim = ANIM_BOSS_EXTRA_BODY;
            s->variant = 1;
            boss->unkEF++;
            break;
        case 101:
            if (--boss->unkF0 == 0) {
                s->anim = ANIM_BOSS_EXTRA_BODY;
                s->variant = 0;
                boss->unkEF++;
                break;
            }
            break;
        case 102:
            boss->unkEF = 0;
            break;
        case 150:
            boss->unk108 = 2;
            s->anim = ANIM_GEMERL_DEFEATED;
            s->variant = 0;
            s->oamFlags = 0x4C0;
            s->frameFlags = 0x1000;
            boss->unkEF++;
            break;
    }
}

void sub_878_80824F4(UltimateGemerl *boss)
{
    u16 sp0;
    u8 *vram;
    u8 *vram2;
    Sprite *s;
    SpriteTransform *tf;
    s32 var_r0;
    s32 var_r0_2;
    u8 var_r5;
    u8 var_r8;

    vram = VramMalloc(0x10U);
    vram2 = VramMalloc(1U);
    for (var_r8 = 0, sp0 = 0x80; var_r8 < 4; var_r8++, sp0 += 0x100) {
        var_r0 = (COS(sp0) * 0x1C) / 0x40;
        var_r0_2 = (SIN(sp0) * 0x1C) / 0x40;
        boss->strc10C[var_r8].qWorldX = boss->qUnk9C + (var_r0);
        boss->strc10C[var_r8].qWorldY = boss->qUnkA0 + (var_r0_2);
        boss->strc10C[var_r8].unk14 = sp0;
        s = &boss->spr3B4[var_r8];
        tf = &boss->tf848[var_r8];
        s->tiles = vram;
        s->anim = ANIM_BOSS_EXTRA_CLAW;
        s->variant = 1;
        s->oamFlags = SPRITE_OAM_ORDER(10);
        s->animCursor = 0;
        s->qAnimDelay = 0;
        s->prevVariant = -1;
        s->animSpeed = 0x10;
        s->palId = 0;
        s->hitboxes[0].index = -1;

        s->frameFlags = SPRITE_FLAG(PRIORITY, 1);
        s->frameFlags |= SPRITE_FLAG_MASK_ROT_SCALE_ENABLE | (11 + var_r8);
        if (var_r8 != 0) {
            SPRITE_FLAG_SET(s, 19);
        }
        s->x = I(boss->strc10C[var_r8].qWorldX) - gCamera.x;
        s->y = I(boss->strc10C[var_r8].qWorldY) - gCamera.y;
        tf->rotation = (boss->strc10C[var_r8].unk14 - 640) & 0x3FF;
        tf->x = s->x;
        tf->y = s->y;
        tf->qScaleX = Q(1);
        tf->qScaleY = Q(1);
        UpdateSpriteAnimation(s);

        for (var_r5 = 0; var_r5 < ARRAY_COUNT(boss->strc16C[0]); var_r5++) {
            boss->strc16C[var_r8][var_r5].qWorldX = boss->qUnk9C;
            boss->strc16C[var_r8][var_r5].qWorldY = boss->qUnkA0;
            s = &boss->spr454[var_r8][var_r5];
            s->tiles = vram2;
            s->anim = ANIM_BOSS_EXTRA_ARM_NODE;
            s->variant = 0;
            s->oamFlags = SPRITE_OAM_ORDER(19);
            s->animCursor = 0;
            s->qAnimDelay = 0;
            s->prevVariant = -1;
            s->animSpeed = 0x10;
            s->palId = 0;
            s->hitboxes[0].index = -1;
            s->frameFlags = SPRITE_FLAG(PRIORITY, 1);
            s->x = I(boss->strc16C[var_r8][var_r5].qWorldX) - gCamera.x;
            s->y = I(boss->strc16C[var_r8][var_r5].qWorldY) - gCamera.y;

            if ((var_r8 != 0) || (var_r5 != 0)) {
                SPRITE_FLAG_SET(s, 19);
            }
            UpdateSpriteAnimation(s);
        }
    }
    s = &boss->spr814;
    s->tiles = ALLOC_TILES(ANIM_BOSS_EXTRA_ELECTRIC_SPARK);
    s->anim = ANIM_BOSS_EXTRA_ELECTRIC_SPARK;
    s->variant = 0;
    s->oamFlags = SPRITE_OAM_ORDER(9);
    s->animCursor = 0;
    s->qAnimDelay = 0;
    s->prevVariant = -1;
    s->animSpeed = SPRITE_ANIM_SPEED(1.0);
    s->palId = 0;
    s->hitboxes[0].index = -1;
    s->frameFlags = 0x1000;
    s->x = I(boss->strc10C[0].qWorldX) - gCamera.x;
    s->y = I(boss->strc10C[0].qWorldY) - gCamera.y;
    boss->unkF = 0;
}

void sub_878_8082794(UltimateGemerl *boss)
{
    Sprite *s;
    SpriteTransform *tf;
    u8 i, j;

    if (boss->lives != 0) {
        for (j = 0; j < ARRAY_COUNT(boss->spr3B4); j++) {
            s = &boss->spr3B4[j];
            tf = &boss->tf848[j];
            s->x = I(boss->strc10C[j].qWorldX) - gCamera.x;
            s->y = I(boss->strc10C[j].qWorldY) - gCamera.y;
            tf->rotation = (boss->strc10C[j].unk14 - 0x280) & 0x3FF;
            tf->x = s->x;
            tf->y = s->y;
            TransformSprite(s, tf);
            UpdateSpriteAnimation(s);
            DisplaySprite(s);
            for (i = 0; i < ARRAY_COUNT(boss->spr454[j]); i++) {
                s = &boss->spr454[j][i];
                s->x = I(boss->strc16C[j][i].qWorldX) - gCamera.x;
                s->y = I(boss->strc16C[j][i].qWorldY) - gCamera.y;
                DisplaySprite(s);
            }
        }

        if (boss->unkF != 0) {
            s = &boss->spr814;
            UpdateSpriteAnimation(s);
            s->x = (I(boss->strc10C[3].qWorldX) - gCamera.x) - 0x10;
            s->y = (I(boss->strc10C[3].qWorldY) - gCamera.y) + 4;
            s->frameFlags &= ~0x800;
            DisplaySprite(s);
            s->x = (I(boss->strc10C[0].qWorldX) - gCamera.x) - 0x10;
            s->y = (I(boss->strc10C[0].qWorldY) - gCamera.y) - 4;
            s->frameFlags |= 0x800;
            DisplaySprite(s);
        }
    } else {
        for (j = 0; j < ARRAY_COUNT(boss->strc10C); j++) {
            if (boss->strc10C[j].unk10 != 0) {
                s = &boss->spr3B4[j];
                tf = &boss->tf848[j];
                s->x = I(boss->strc10C[j].qWorldX) - gCamera.x;
                s->y = I(boss->strc10C[j].qWorldY) - gCamera.y;
                tf->rotation = (boss->strc10C[j].unk14 - 0x280) & 0x3FF;
                tf->x = s->x;
                tf->y = s->y;
                TransformSprite(s, tf);
                UpdateSpriteAnimation(s);
                DisplaySprite(s);
            }
            for (i = 0; i < ARRAY_COUNT(boss->strc16C[j]); i++) {
                if (boss->strc16C[j][i].unk10 != 0) {
                    s = &boss->spr454[j][i];
                    s->x = I(boss->strc16C[j][i].qWorldX) - gCamera.x;
                    s->y = I(boss->strc16C[j][i].qWorldY) - gCamera.y;
                    DisplaySprite(s);
                }
            }
        }
    }
}

void sub_878_8082A4C(UltimateGemerl *boss)
{
    u16 angle;
    u8 *vram;
    u8 *vramTilesArmNode;
    Sprite *s;
    SpriteTransform *tf;
    s32 qVelX;
    s32 qVelY;
    u8 i, j;

    vram = (u8 *)OBJ_VRAM0 + 0x2800;
    vramTilesArmNode = VramMalloc(1);
    for (j = 0, angle = 0x80; j < ARRAY_COUNT(boss->strc10C); j++, angle += 0x100) {
        qVelX = (COS(angle) * 0x1C) / 0x40;
        qVelY = (SIN(angle) * 0x1C) / 0x40;
        boss->strc10C[j].qWorldX = boss->qUnk9C + (qVelX);
        boss->strc10C[j].qWorldY = boss->qUnkA0 + (qVelY);
        boss->strc10C[j].unk14 = angle;
        s = &boss->spr3B4[j];
        tf = &boss->tf848[j];
        s->tiles = vram;
        s->oamFlags = 0x280;
        s->animCursor = 0;
        s->qAnimDelay = 0;
        s->prevVariant = -1;
        s->animSpeed = SPRITE_ANIM_SPEED(1.0);
        s->palId = 0;
        s->hitboxes[0].index = -1;
        s->frameFlags = 0x1000;
        switch (j) {
            case 0:
                s->anim = ANIM_BOSS_EXTRA_CLAW;
                s->variant = 4;
                break;
            case 1:
                s->anim = ANIM_BOSS_EXTRA_CLAW;
                s->variant = 2;
                break;
            case 2:
                s->anim = ANIM_BOSS_EXTRA_CLAW;
                s->variant = 0;
                s->frameFlags |= 0x20;
                s->frameFlags |= 0xD;
                break;
            case 3:
                s->anim = ANIM_BOSS_EXTRA_CLAW;
                s->variant = 6;
                break;
        }
        s->x = I(boss->strc10C[j].qWorldX) - gCamera.x;
        s->y = I(boss->strc10C[j].qWorldY) - gCamera.y;
        tf->rotation = (boss->strc10C[j].unk14 - 0x280) & 0x3FF;
        tf->x = s->x;
        tf->y = s->y;
        tf->qScaleX = Q(1);
        tf->qScaleY = Q(1);
        UpdateSpriteAnimation(s);
        vram += 0x200;
        for (i = 0; i < ARRAY_COUNT(boss->strc16C[j]); i++) {
            boss->strc16C[j][i].qWorldX = boss->qUnk9C;
            boss->strc16C[j][i].qWorldY = boss->qUnkA0;
            s = &boss->spr454[j][i];
            s->tiles = vramTilesArmNode;
            s->anim = ANIM_BOSS_EXTRA_ARM_NODE;
            s->variant = 0;
            s->oamFlags = 0x4C0;
            s->animCursor = 0;
            s->qAnimDelay = 0;
            s->prevVariant = -1;
            s->animSpeed = 0x10;
            s->palId = 0;
            s->hitboxes[0].index = -1;
            s->frameFlags = 0x1000;
            if ((j != 0) || (i != 0)) {
                s->frameFlags |= 0x80000;
            }
            s->x = I(boss->strc16C[j][i].qWorldX) - gCamera.x;
            s->y = I(boss->strc16C[j][i].qWorldY) - gCamera.y;
            UpdateSpriteAnimation(s);
        }
    }

    s = &boss->spr814;
    s->tiles = NULL;
    boss->unkF = 0;
}

void sub_878_8082D08(UltimateGemerl *boss)
{
    Sprite *s;
    SpriteTransform *tf;
    u8 j;
    u8 i;

    for (j = 0; j < ARRAY_COUNT(boss->spr3B4); j++) {
        s = &boss->spr3B4[j];
        tf = &boss->tf848[j];
        s->x = I(boss->strc10C[j].qWorldX) - gCamera.x;
        s->y = I(boss->strc10C[j].qWorldY) - gCamera.y;

        if (j == 2) {
            tf->rotation = (boss->strc10C[j].unk14 - 0x280) & 0x3FF;
            tf->x = s->x;
            tf->y = s->y;
            TransformSprite(s, tf);
            UpdateSpriteAnimation(s);
            DisplaySprite(s);

            for (i = 0; i < ARRAY_COUNT(boss->spr454[2]); i++) {
                s = &boss->spr454[j][i];
                s->x = I(boss->strc16C[j][i].qWorldX) - gCamera.x;
                s->y = I(boss->strc16C[j][i].qWorldY) - gCamera.y;
                DisplaySprite(s);
            }
        } else {
            UpdateSpriteAnimation(s);
            DisplaySprite(s);
        }
    }
}

s32 sub_878_8082E2C(UltimateGemerl *boss, u8 param1)
{
    Vec2_32 sp0[4];
    u8 sp24;
    u8 sp28;
    u16 temp_r3;
    s32 temp_ip;
    s32 var_r4;
    s32 var_r5;
    u16 var_r7;
    u8 var_r6;
    s32 var_sb;
    s32 var_sl;

    // TODO: Inline the rodata!
    memcpy(sp0, gUnknown_080D5E64, sizeof(sp0));

    switch (param1) {
        case 0:
            for (sp24 = 0, var_r7 = 0x80; sp24 < 4; sp24++, var_r7 += 0x100) {
                boss->strc10C[sp24].qWorldX = boss->qUnk9C + Q(sp0[sp24].x);
                boss->strc10C[sp24].qWorldY = boss->qUnkA0 + Q(sp0[sp24].y);
                boss->strc10C[sp24].unk14 = var_r7;
                for (var_r6 = 0; var_r6 < 6; var_r6++) {
                    boss->strc16C[sp24][var_r6].qWorldX = boss->qUnk9C;
                    boss->strc16C[sp24][var_r6].qWorldY = boss->qUnkA0;
                }
            }
            break;
        case 3:
            for (sp24 = 0; sp24 < 4; sp24++) {
                sp28 = 0;
                var_r7 = (sp24 * 0x100) + 0x80;
                var_sl = (COS(var_r7) * 0x1C) / 0x40;
                var_sb = (SIN(var_r7) * 0x1C) / 0x40;
                switch (sp24) {
                    case 2:
                        if (boss->unkE2 == 0) {
                            var_r5 = gUnknown_080D5D64[boss->unkBC[0]];
                            var_r5 = -Q(var_r5);
                            var_r4 = gUnknown_080D5DE4[boss->unkBC[0]];
                            var_r4 = -Q(var_r4);
                            if (boss->unkBC[0] <= 0xCU) {
                                boss->strc10C[sp24].unk14 = 0x280;
                            } else {
                                boss->strc10C[sp24].unk14 = 0x200;
                            }
                        } else {
                            var_r5 = gUnknown_080D5D64[boss->unkC4[2]];
                            var_r5 = -Q(var_r5);
                            var_r4 = gUnknown_080D5DE4[boss->unkC4[2]];
                            var_r4 = -Q(var_r4);
                            boss->strc10C[sp24].unk14 = 0x100;
                        }
                        boss->strc10C[sp24].qWorldX = boss->qUnk9C + var_sl + var_r5;
                        boss->strc10C[sp24].qWorldY = boss->qUnkA0 + var_sb + var_r4;
                        sp28++;
                        for (var_r6 = 0; var_r6 < ARRAY_COUNT(boss->strc16C[sp24]); var_r6++, sp28++) {
                            if (boss->unkBC[sp28] != 0) {
                                var_r5 = gUnknown_080D5D64[boss->unkBC[sp28]];
                                temp_r3 = Q(var_r5);
                                var_r4 = gUnknown_080D5DE4[boss->unkBC[sp28]];
                                var_r4 = Q(var_r4);
                                boss->strc16C[sp24][var_r6].qWorldX = (boss->qUnk9C + var_sl) - temp_r3;
                                boss->strc16C[sp24][var_r6].qWorldY = (boss->qUnkA0 + var_sb) - var_r4;
                            } else {
                                boss->strc16C[sp24][var_r6].qWorldX = boss->qUnk9C;
                                boss->strc16C[sp24][var_r6].qWorldY = boss->qUnkA0;
                            }
                        }
                        break;

                    case 1:
                        if (boss->unkE2 == 0) {
                            var_r5 = gUnknown_080D5D64[boss->unkBC[0]];
                            var_r5 = -Q(var_r5);
                            var_r4 = gUnknown_080D5DE4[boss->unkBC[0]];
                            var_r4 = +Q(var_r4);
                            if (boss->unkBC[0] <= 12) {
                                boss->strc10C[sp24].unk14 = 0x180;
                            } else {
                                boss->strc10C[sp24].unk14 = 0x200;
                            }
                        } else {
                            var_r5 = gUnknown_080D5D64[boss->unkC4[1]];
                            var_r5 = -Q(var_r5);
                            var_r4 = gUnknown_080D5DE4[boss->unkC4[1]];
                            var_r4 = +Q(var_r4);
                            boss->strc10C[sp24].unk14 = 0x300;
                        }
                        boss->strc10C[sp24].qWorldX = boss->qUnk9C + var_sl + var_r5;
                        boss->strc10C[sp24].qWorldY = boss->qUnkA0 + var_sb + var_r4;
                        sp28++;
                        for (var_r6 = 0; var_r6 < 6; var_r6++, sp28++) {
                            if (boss->unkBC[sp28] != 0) {
                                var_r5 = gUnknown_080D5D64[boss->unkBC[sp28]];
                                temp_r3 = Q(var_r5);
                                var_r4 = gUnknown_080D5DE4[boss->unkBC[sp28]];
                                var_r4 = Q(var_r4);
                                boss->strc16C[sp24][var_r6].qWorldX = (boss->qUnk9C + var_sl) - temp_r3;
                                boss->strc16C[sp24][var_r6].qWorldY = (boss->qUnkA0 + var_sb) + var_r4;
                            } else {
                                boss->strc16C[sp24][var_r6].qWorldX = boss->qUnk9C;
                                boss->strc16C[sp24][var_r6].qWorldY = boss->qUnkA0;
                            }
                        }
                        break;
                }
            }
            break;
        case 4:
            for (sp24 = 0; sp24 < 4; sp24++) {
                var_r7 = (sp24 << 8) | 0x80;
                switch (sp24) {
                    case 3:
                        if (boss->unkD0[1] != 0) {
                            var_sl = (COS(var_r7) * 0x1C) / 0x40;
                            var_sb = (SIN(var_r7) * 0x1C) / 0x40;
                            var_sl = (var_sl) + boss->qUnk9C;
                            var_sb = (var_sb) + boss->qUnkA0;
                            temp_ip = boss->unkD0[1] / 6;
                            var_r7 = 0x2C0;
                            temp_r3 = I(boss->unkE4[0]);
                            for (var_r6 = 6; var_r6 != 0; var_r6--) {
                                boss->strc16C[sp24][var_r6 - 1].qWorldX = var_sl;
                                boss->strc16C[sp24][var_r6 - 1].qWorldY = var_sb;
                                var_r5 = (COS(var_r7) * temp_ip) / 0x4000;
                                var_r4 = (SIN(var_r7) * temp_ip) / 0x4000;
                                var_sl += var_r5;
                                var_sb += var_r4;
                                // if (var_r6 == 1) {
                                //     var_r7 = (var_r7 - (temp_r3 >> 2)) & 0x3FF;
                                // } else if ((var_r6 >= 1) && (var_r6 <= 3)) {
                                //     var_r7 = (var_r7 + (temp_r3 >> 2)) & 0x3FF;
                                // } else {
                                //     var_r7 = (var_r7 - (u16)temp_r3) & 0x3FF;
                                // }
                                switch (var_r6) {
                                    case 1:
                                        var_r7 = (var_r7 - (temp_r3 >> 2)) & 0x3FF;
                                        break;
                                    case 2:
                                    case 3:
                                        var_r7 = (var_r7 + (temp_r3 >> 2)) & 0x3FF;
                                        break;
                                    default:
                                        var_r7 = (var_r7 - (u16)temp_r3) & 0x3FF;
                                        break;
                                }
                            }

                            //                            boss->strc10C[sp24].unk14 = var_r7;
                            //                            boss->strc10C[sp24].qWorldX = var_sl;
                            //                            boss->strc10C[sp24].qWorldY = var_sb;
                            // goto set_strc10C;
                            boss->strc10C[sp24].unk14 = var_r7;
                            boss->strc10C[sp24].qWorldX = var_sl;
                            boss->strc10C[sp24].qWorldY = var_sb;
                        }
                        break;

                    case 0:
                        if (boss->unkD0[2] != 0) {
                            var_sl = (COS(var_r7) * 0x1C) / 0x40;
                            var_sb = (SIN(var_r7) * 0x1C) / 0x40;
                            var_sl = (var_sl) + boss->qUnk9C;
                            var_sb = (var_sb) + boss->qUnkA0;
                            temp_ip = boss->unkD0[2] / 6;
                            var_r7 = 0x140;
                            temp_r3 = I(boss->unkE4[1]);

                            for (var_r6 = 6; var_r6 != 0; var_r6--) {
                                boss->strc16C[sp24][var_r6 - 1].qWorldX = var_sl;
                                boss->strc16C[sp24][var_r6 - 1].qWorldY = var_sb;
                                var_r5 = (COS(var_r7) * temp_ip) / 0x4000;
                                var_r4 = (SIN(var_r7) * temp_ip) / 0x4000;
                                var_sl += var_r5;
                                var_sb += var_r4;
                                switch (var_r6) {
                                    case 1:
                                        var_r7 = (var_r7 + (temp_r3 >> 2)) & 0x3FF;
                                        break;
                                    case 2:
                                    case 3:
                                        var_r7 = (var_r7 - (temp_r3 >> 2)) & 0x3FF;
                                        break;
                                    default:
                                        var_r7 = (var_r7 + temp_r3) & 0x3FF;
                                        break;
                                }
                            }
                            {
                            set_strc10C:
                                boss->strc10C[sp24].unk14 = var_r7;
                                boss->strc10C[sp24].qWorldX = var_sl;
                                boss->strc10C[sp24].qWorldY = var_sb;
                            }
                        }
                        break;
                }
            }
            break;
        case 1:
            sp24 = (u32)boss->unkE3;
            var_sl = (COS((boss->unkE3 << 8) + 0x80) * 0x1C) / 0x40;
            var_sb = (SIN((boss->unkE3 << 8) + 0x80) * 0x1C) / 0x40;
            var_sl = (var_sl) + boss->qUnk9C;
            var_sb = (var_sb) + boss->qUnkA0;
            temp_ip = (s32)boss->unkD0[1] / 6;
            var_r5 = (COS(boss->unkCC) * temp_ip) / 0x4000;
            var_r4 = (SIN(boss->unkCC) * temp_ip) / 0x4000;
            for (var_r6 = 6; var_r6 != 0; var_r6--) {
                boss->strc16C[sp24][var_r6 - 1].qWorldX = var_sl;
                boss->strc16C[sp24][var_r6 - 1].qWorldY = var_sb;
                var_sl += var_r5;
                var_sb += var_r4;
            }

            boss->strc10C[sp24].unk14 = boss->unkCC;
            boss->strc10C[sp24].qWorldX = var_sl;
            boss->strc10C[sp24].qWorldY = var_sb;
            break;
        case 2:
            sp24 = (u32)boss->unkE3;
            var_sl = (COS((boss->unkE3 << 8) + 0x80) * 0x1C) / 0x40;
            var_sb = (SIN((boss->unkE3 << 8) + 0x80) * 0x1C) / 0x40;
            var_sl = (var_sl) + boss->qUnk9C;
            var_sb = (var_sb) + boss->qUnkA0;
            temp_ip = (s32)boss->unkD0[1] / 6;
            var_r5 = (COS(boss->unkCC) * temp_ip) / 0x4000;
            var_r4 = (SIN(boss->unkCC) * temp_ip) / 0x4000;
            for (var_r6 = 6; var_r6 != 0; var_r6--) {
                boss->strc16C[sp24][var_r6 - 1].qWorldX = var_sl;
                boss->strc16C[sp24][var_r6 - 1].qWorldY = var_sb;
                var_sl += var_r5;
                var_sb += var_r4;
            }

            boss->strc10C[sp24].unk14 = boss->unkCE;
            boss->strc10C[sp24].qWorldX = var_sl;
            boss->strc10C[sp24].qWorldY = var_sb;
            break;
        case 5: {
            var_r7 = boss->rotation;
            var_r7 = (var_r7 + 0x80) & 0x3FF;
            for (sp24 = 0; sp24 < 4; sp24++) {
                var_sl = (COS(var_r7) * 0x1C) / 0x40;
                var_sb = (SIN(var_r7) * 0x1C) / 0x40;
                var_sl += boss->qUnk9C;
                var_sb += boss->qUnkA0;

                for (var_r6 = 6, temp_r3 = var_r7; var_r6 != 0; var_r6--) {
                    if (boss->unkBC[var_r6] != 0) {
                        var_r5 = (COS(temp_r3) * boss->unkBC[var_r6]) / 0x40;
                        var_r4 = (SIN(temp_r3) * boss->unkBC[var_r6]) / 0x40;
                    } else {
                        var_r5 = 0;
                        var_r4 = 0;
                    }
                    var_sl += var_r5;
                    var_sb += var_r4;
                    boss->strc16C[sp24][var_r6 - 1].qWorldX = var_sl;
                    boss->strc16C[sp24][var_r6 - 1].qWorldY = var_sb;
                    temp_r3 = (temp_r3 + 0x20) & 0x3FF;
                }

                if (boss->unkBC[var_r6] != 0) {
                    var_r5 = (COS(temp_r3) * boss->unkBC[var_r6]) / 0x40;
                    var_r4 = (SIN(temp_r3) * boss->unkBC[var_r6]) / 0x40;
                } else {
                    var_r5 = 0;
                    var_r4 = 0;
                }
                if ((boss->unkBB == 0) && (boss->unkBC[0] == 0)) {
                    boss->strc10C[sp24].unk14 = var_r7;
                } else {
                    boss->strc10C[sp24].unk14 = temp_r3;
                }
                boss->strc10C[sp24].qWorldX = var_sl + var_r5;
                boss->strc10C[sp24].qWorldY = var_sb + var_r4;
                var_r7 = (var_r7 + 0x100) & 0x3FF;
            }
        } break;
        case 6: {
            sp24 = 2;
            var_r7 = (sp24 * 0x100) + 0x80;
            if (boss->unkD0[1] != 0) {
                var_sl = (COS(var_r7) * 0x1C) / 0x40;
                var_sb = (SIN(var_r7) * 0x1C) / 0x40;
                var_sl = (var_sl) + boss->qUnk9C;
                var_sb = (var_sb) + boss->qUnkA0;
                temp_ip = boss->unkD0[1] / 6;
                var_r7 = (u16)(boss->unkE4[1] >> 8);
                temp_r3 = boss->unkE4[0] / 0x100;
                for (var_r6 = 6; var_r6 != 0; var_r6--) {
                    s32 jIndex = 2;
                    boss->strc16C[jIndex][var_r6 - 1].qWorldX = var_sl;
                    boss->strc16C[jIndex][var_r6 - 1].qWorldY = var_sb;
                    var_r5 = (COS(var_r7) * temp_ip) / 0x4000;
                    var_r4 = (SIN(var_r7) * temp_ip) / 0x4000;
                    var_sl += var_r5;
                    var_sb += var_r4;
                    var_r7 = (var_r7 + temp_r3) & 0x3FF;
                }
                boss->strc10C[sp24].unk14 = var_r7;
                boss->strc10C[sp24].qWorldX = var_sl;
                boss->strc10C[sp24].qWorldY = var_sb;
            }
            break;
        }
    }
    boss->unkC = param1;
    return 0;
}

void sub_878_8083A44(UltimateGemerl *boss, u8 param1)
{
    s32 qWorldX, qWorldY;
    s16 var_r0_2;
    Player *p = boss->players[0];
    u32 len;
    s16 x, y;
    s32 var_sl;
    s32 r6;
    s32 r8;

    switch (param1) {
        case 0:
            qWorldX = p->qWorldX + Q(gCamera.unk6A);
            qWorldY = p->qWorldY;
            if (qWorldY <= boss->qUnkA0) {
                var_sl = 2;
            } else {
                var_sl = 1;
            }

            if (qWorldX <= (boss->qUnk9C - Q(168))) {
                x = I(boss->qUnk9C) - 168;
            } else {
                if (qWorldX >= boss->strc10C[var_sl].qWorldX) {
                    x = I(boss->strc10C[var_sl].qWorldX);
                } else {
                    x = I(qWorldX);
                }
            }

            if (qWorldY <= boss->qUnkA0 - Q(32)) {
                var_r0_2 = (I(boss->qUnkA0) - 32);
            } else if (qWorldY >= (s32)(boss->qUnkA0 + Q(32))) {
                var_r0_2 = (I(boss->qUnkA0) + 32);
            } else {
                var_r0_2 = I(qWorldY);
            }
            r8 = Q(x);
            {
                u32 r0 = var_r0_2;
                r6 = Q(var_r0_2);
                x -= I(boss->strc10C[var_sl].qWorldX);
                y = (var_r0_2 - I(boss->strc10C[var_sl].qWorldY));
                boss->unkCC = SA2_LABEL(sub_8004418)(y, x);
            }
            r8 -= boss->strc10C[var_sl].qWorldX;
            r6 = r6 - boss->strc10C[var_sl].qWorldY;
            len = Sqrt(SQUARE(r8) + SQUARE(r6));
            boss->unkD0[0] = len;
            boss->unkD0[1] = 0;
            boss->strc10C[2].unk8 = 0x800;
            boss->unkE3 = var_sl;
            break;
        case 1:
            var_sl = boss->unkE3;
            {
                x = I(p->qWorldX) + gCamera.unk6A;
                x -= I(boss->strc10C[var_sl].qWorldX);
                y = I(p->qWorldY) - I(boss->strc10C[var_sl].qWorldY);
                boss->unkCE = (u16)SA2_LABEL(sub_8004418)(y, x);
            }
            break;
    }
}

void sub_878_8083BE4(UltimateGemerl *boss)
{
    Sprite *s;

    switch (boss->unk8) {
        case 0:
            boss->unkE2 = 0;
            boss->unkE3 = 0;
            boss->unkF2 = PseudoRandom32();
            boss->unk1[1] = 0;
            /* fallthrough */
        case 1010:
            boss->unk8 = 1000;
            boss->unk4 = 0x3C;
            sub_808706C_inline(boss, 0);
            /* fallthrough */
        case 1000: {
            if (--boss->unk4 == 0) {
                u16 *pUnkF2 = &boss->unkF2;
                u32 flag = (1 << boss->unkE2) & *pUnkF2;
                if ((((u32)boss->unkE2 <= 4U) && flag) || (boss->unkE2 == 0)) {
                    boss->unkE2 += 1;
                    boss->unk4 = 0x3C;
                    sub_808706C_inline(boss, 1);
                    boss->unk8 = 10;
                } else {
                    boss->unk8 = 2000;
                }
            }
        } break;
        case 10:
            if (--boss->unk4 == 0) {
                boss->unk8 = 100;
                m4aSongNumStart(SE_576);
            } else if (boss->unk4 == 0xA) {
                sub_878_8083A44(boss, 0U);
            }
            sub_878_8082E2C(boss, 0U);
            break;
        case 100:
            if (boss->unkD0[0] > boss->unkD0[1]) {
                boss->unkD0[1] += boss->strc10C[2].unk8;
            } else {
                boss->unk4 = 60;
                boss->unk8 = 20;
            }

            sub_878_8082E2C(boss, 1U);
            break;
        case 20:
            sub_878_8082E2C(boss, 1U);
            if (--boss->unk4 == 0) {
                boss->unk8 = 200;
            } else if (boss->unk4 == 10) {
                sub_878_8083A44(boss, 1U);
            }
            break;
        case 200:
            boss->unk8 = 300;
            if (boss->lives > 2U) {
                boss->unk4 = 0x78;
                boss->unk1[1] = 0;
            } else {
                if (boss->unkCE < 0x200) {
                    boss->unkE4[0] = 1;
                } else {
                    boss->unkE4[0] = 0;
                }
                boss->unkE4[1] = 0;
                boss->unk1[1] = 1;
            }
            m4aSongNumStart(SE_577);
            sub_80870E4(0);
            sub_878_8082E2C(boss, 2U);
            break;
        case 300:
            gDispCnt |= DISPCNT_WIN0_ON;
            gWinRegs[0] = WIN_RANGE(0, DISPLAY_WIDTH);
            gWinRegs[2] = WIN_RANGE(0, DISPLAY_HEIGHT);
            gWinRegs[4] = 0x3F;
            gWinRegs[5] = 0x18;
            gBldRegs.bldCnt = 0x3FBF;
            gBldRegs.bldAlpha = 8;
            gBldRegs.bldY = 8;
            boss->unk8 = 310;
            /* fallthrough */
        case 310: {
            s32 x, y;
            sub_878_8082E2C(boss, 2U);
            x = I(boss->strc10C[boss->unkE3].qWorldX) - gCamera.x;
            y = I(boss->strc10C[boss->unkE3].qWorldY) - gCamera.y;
            sub_808587C(x, y, boss->unkCE);
            if (boss->unk1[1] == 0) {
                if (--boss->unk4 == 0) {
                    boss->unk8 = 320;
                }
            } else {
                if (boss->unkE4[0] != 0) {
                    boss->unkCE = (boss->unkCE + 8) & 0x3FF;
                } else {
                    boss->unkCE = (boss->unkCE - 8) & 0x3FF;
                }
                boss->unkE4[1] += 8;
                if (boss->unkE4[1] >= 0x600) {
                    boss->unk8 = 320;
                }
            }
            sub_808717C(boss);
        } break;

        case 320:
            gDispCnt &= ~DISPCNT_WIN0_ON;
            gWinRegs[4] = 0;
            gWinRegs[5] = 0;
            gBldRegs.bldCnt = 0;
            gBldRegs.bldAlpha = 0;
            gBldRegs.bldY = 0;
            gFlags &= ~4;
            boss->unk8 = 500;
            sub_878_8082E2C(boss, 1U);
            break;

        case 500:
            if (boss->unkD0[1] != 0) {
                boss->unkD0[1] -= boss->strc10C[2].unk8;
            } else {
                boss->unk8 = 1010;
            }
            sub_878_8082E2C(boss, 1U);
            break;
        case 2000:
            boss->unk1[0] = 0;
            break;

        case 6000:
            if (--boss->unk4 == 0) {
                boss->unk8 = 0;
            }
            break;
    }
}

void sub_878_8083F8C(UltimateGemerl *boss)
{
    u8 i;

    switch (boss->unk8) {
        case 0x0: {
            boss->unkBB = 0;

            for (i = 0; i < ARRAY_COUNT(boss->unkBC); i++) {
                boss->unkBC[i] = 0;
                boss->unkC4[i] = 0;
            }

            boss->unkE2 = 0;
            boss->unk1[2] = 0;
            boss->unk1[1] = 0;
            boss->unk4 = 1;
            boss->unk8 = 100;
            m4aSongNumStart(SE_576);

            sub_808706C_inline(boss, 1);

            sub_878_8082E2C(boss, 0U);
        } break;

        case 100: {
            if (--boss->unk4 == 0) {
                boss->unk4 = 0x14;
                if (boss->unkBB < ARRAY_COUNT(boss->unkBC)) {
                    if (++boss->unkBB == 6) {
                        boss->unk4 -= 4;
                    }
                }
            }
            for (i = 0; i < boss->unkBB; i++) {
                boss->unkBC[i] += 1;
            }
            if (boss->unkBC[0] >= 120) {
                boss->unk4 = 0x3C;
                boss->unk8 = 110;
            }
            sub_878_8082E2C(boss, 3U);
        } break;

        case 110: {
            if (--boss->unk4 == 0) {
                boss->unkE2 = 1;
                for (i = 1; i < 3; i++) {
                    u8 r3;
                    boss->unkC4[i] = 120;
                    boss->strc10C[i].unk10 = gUnknown_080D5D50[PseudoRandom32() % ARRAY_COUNT(gUnknown_080D5D50)];

                    if (i == 2) {
                        boss->strc10C[i].unk14 = 0x100;
                    } else {
                        boss->strc10C[i].unk14 = 0x300;
                    }
                    boss->strc10C[i].unk16 = 1;
                    boss->strc10C[i].unk12 = 0;
                }
                boss->unk4 = 0x258;
                boss->unk8 = 200;
            }
            sub_878_8082E2C(boss, 3U);
        } break;

        case 200: {
            sub_878_8082E2C(boss, 3U);
            for (i = 1; i < 3; i++) {
                switch (boss->strc10C[i].unk12) {
                    case 0:
                        if (--boss->strc10C[i].unk10 == 0) {
                            boss->strc10C[i].unk10 = 30;
                            boss->strc10C[i].unk12 = 10;
                        } else if (boss->strc10C[i].unk16 == 0) {
                            if (++boss->unkC4[i] > 105) {
                                boss->strc10C[i].unk16 ^= 1;
                            }
                        } else {
                            if (--boss->unkC4[i] < 21) {
                                boss->strc10C[i].unk16 ^= 1;
                            }
                        }
                        break;
                    case 10:
                        if (--boss->strc10C[i].unk10 == 0) {
                            u8 *unk1 = &((u8 *)boss)[i];
                            if (unk1[1] != 0) {
                                boss->strc10C[i].unk10 = 1;
                            } else {
                                ExtraBoss_CreateMissile(boss, i);
                                boss->strc10C[i].unk10 = 0x1E;
                                boss->strc10C[i].unk12 = 0x14;
                            }
                        }
                        break;
                    case 20:
                        if (--boss->strc10C[i].unk10 == 0) {
#ifndef NON_MATCHING
                            // TODO: Fake-match
                            register u32 r4 asm("r4") = gPseudoRandom * 0x196225;
                            register u32 c asm("r5") = 0x3C6EF35F;
                            u32 off;
                            r4 += c;
                            gPseudoRandom = r4;
                            off = (r4 % ARRAY_COUNT(gUnknown_080D5D50)) << 1;
                            {
                                const u16 *tbl = gUnknown_080D5D50;
                                asm("" : "+r"(tbl));
                                off += (u32)tbl;
                                boss->strc10C[i].unk10 = *(const u16 *)off;
                            }
                            {
                                register u32 r1 asm("r1") = r4 * 0x196225;
                                r1 += c;
                                gPseudoRandom = r1;
                                r1 &= 1;
                                boss->strc10C[i].unk16 = r1;
                            }
                            boss->strc10C[i].unk12 = 0;
#else
                            boss->strc10C[i].unk10 = gUnknown_080D5D50[PseudoRandom32() % ARRAY_COUNT(gUnknown_080D5D50)];
                            boss->strc10C[i].unk16 = PseudoRandom32() % 2u;
                            boss->strc10C[i].unk12 = 0;
#endif
                        }
                        break;
                }
            }
            if ((boss->unk4 == 0) || (--boss->unk4 == 0)) {
                if ((boss->unk1[1] == 0) && (boss->unk1[2] == 0)) {
                    boss->unk8 = 210;
                }
            }
        } break;

        case 210:
            for (i = 1; i < 3; i++) {
                if (boss->unkC4[i] < 120) {
                    boss->unkC4[i]++;
                }
            }

            if (boss->unkC4[1] == 120 && boss->unkC4[2] == 120) {
                boss->unkE2 = 0;
                boss->unk8 = 500;
            }
            sub_878_8082E2C(boss, 3U);
            break;

        case 500:
            for (i = 0; i < boss->unkBB; i++) {
                if (boss->unkBC[i] != 0) {
                    boss->unkBC[i]--;
                }
            }
            if (boss->unkBC[0] == 0) {
                boss->unk1[0] = 0;
                sub_808706C_inline(boss, 0);
            }

            sub_878_8082E2C(boss, 3U);
            break;
        case 510:
            if (--boss->unk4 == 0) {
                boss->unk8 = 0;
            }
            sub_878_8082E2C(boss, 3U);
            break;
    }
}

// TODO: Fake-match!
void sub_878_808439C(UltimateGemerl *boss)
{
    s32 temp_r6;
    u16 var_r1_5;
    s16 var_r8;
    s16 var_sb;
    s32 r4;
    Sprite *s;

    switch (boss->unk8) {
        case 0:
            boss->unkE2 = PseudoRandom32() & 1;
            boss->unkD0[0] = 0x7800;
            boss->unkD0[1] = 0;
            boss->unkD0[2] = 0;
            boss->strc10C[2].unk8 = 0x200;
            boss->unkE4[0] = 0;
            boss->unkE4[1] = 0;
            boss->unk4 = 0;
            boss->unk8 = 100;
            m4aSongNumStart(SE_569);

            sub_808706C_inline(boss, 1);
            break;
        case 10:
            if (--boss->unk4 == 0) {
                boss->unkE2 ^= 1;
                boss->unk8 = 100;
            }
            break;
        case 100: {
            if (boss->unkE2 != 0) {
                var_r1_5 = 2;
            } else {
                var_r1_5 = 1;
            }
            r4 = var_r1_5;
            if (boss->unkD0[0] > boss->unkD0[var_r1_5]) {
                boss->unkD0[var_r1_5] += boss->strc10C[2].unk8;
            } else {
                m4aSongNumStart(SE_569);
                boss->unk8 = 110;
            }
            boss->unkE4[r4 - 1] += 0x180;
            sub_878_8082E2C(boss, 4U);
        } break;
        case 110: {
            if (boss->unkE2 != 0) {
                var_r1_5 = 1;
            } else {
                var_r1_5 = 2;
            }
            r4 = var_r1_5;
            if (boss->unkD0[0] > boss->unkD0[r4]) {
                boss->unkD0[var_r1_5] += boss->strc10C[2].unk8;
            } else {
                boss->unk4 = 0x3C;
                boss->unk8 = 200;
            }
            boss->unkE4[r4 - 1] += 0x180;
            sub_878_8082E2C(boss, 4U);
        } break;
        case 200:
            if (--boss->unk4 == 0) {
                sub_8078DB0(0x505, 0, 0x21C, 1U);
                boss->unk8 = 300;
            }
            sub_878_8082E2C(boss, 4U);
            break;
        case 300: {
            Sprite *s;
            gDispCnt |= (DISPCNT_WIN0_ON | DISPCNT_BG0_ON);
            gWinRegs[0] = WIN_RANGE(0, DISPLAY_WIDTH);
            gWinRegs[2] = WIN_RANGE(0, DISPLAY_HEIGHT);
            gWinRegs[WINREG_WININ] = 0x3F;
            gWinRegs[WINREG_WINOUT] = 24;
            gBldRegs.bldCnt = 0x3841;
            gBldRegs.bldAlpha = 0xC0C;
            gBldRegs.bldY = 0xC;
            boss->unkF = 1;
            s = &boss->spr814;
            s->anim = gAnimPatternBossExtraElectricSpark[0][0];
            s->variant = gAnimPatternBossExtraElectricSpark[0][1];
            s->prevVariant = -1;
            boss->unkCC = 0;
            m4aSongNumStart(SE_574);
            boss->unk8 = 330;
        }
            /* fallthrough */
        case 330:
            boss->unkCC += 4;
            if (boss->unkCC >= 0x100) {
                s32 unkED;
                Sprite *s;
                if (boss->unkE2 == 0) {
                    u32 unkED_0 = 5;
                    boss->unkED = unkED_0;
                } else {
                    unkED = 6;
                    boss->unkED = unkED;
                }
                boss->unk4 = 0xB4;
                s = &boss->spr814;
                s->anim = gAnimPatternBossExtraElectricSpark[1][0];
                s->variant = (u8)gAnimPatternBossExtraElectricSpark[1][1];
                s->prevVariant = -1;
                boss->unk8 = 340;
            }
            var_r8 = I(boss->qUnk9C) - gCamera.x;
            var_sb = (I(boss->qUnkA0) - gCamera.y);
            temp_r6 = (SIN(boss->unkCC) * 24) / 0x4000;
            sub_8085618(var_r8 - 88, var_sb, temp_r6);
            sub_8087188(boss, var_r8 - 88, var_sb, temp_r6);
            sub_878_8082E2C(boss, 4U);
            gBgScrollRegs[0][0] = 344 - var_r8;
            gBgScrollRegs[0][1] = 24 - var_sb;
            break;
        case 340: {
            if (boss->unkEE != 0) {
                u32 unkED = 4;
                boss->unkED = unkED;
                {
#ifndef NON_MATCHING
                    u32 r0;
                    asm("mov %0, #0xAF\n"
                        "lsl %0, #1\n"
                        : "=r"(r0));
#else
                    u32 r0 = 350;
#endif
                    boss->unk8 = r0;
                }
            }
            var_r8 = I(boss->qUnk9C) - gCamera.x;
            var_sb = I(boss->qUnkA0) - gCamera.y;
            sub_8085618(var_r8 - 88, var_sb, 24);
            sub_8087188(boss, var_r8 - 88, var_sb, 24);
            sub_878_8082E2C(boss, 4U);
            gBgScrollRegs[0][0] = 344 - var_r8;
            gBgScrollRegs[0][1] = 24 - var_sb;
            break;
            case 350:
                if (boss->unkEE != 0) {
                    Sprite *s;
                    boss->unkED = 0;
                    s = &boss->spr814;
                    s->anim = gAnimPatternBossExtraElectricSpark[0][0];
                    s->variant = gAnimPatternBossExtraElectricSpark[0][1];
                    s->prevVariant = -1;
                    boss->unk8 = 360;
                }
                var_r8 = I(boss->qUnk9C) - gCamera.x;
                var_sb = I(boss->qUnkA0) - gCamera.y;
                sub_8085618(var_r8 - 88, var_sb, 24);
                sub_8087188(boss, var_r8 - 88, var_sb, 24);
                sub_878_8082E2C(boss, 4U);
                gBgScrollRegs[0][0] = 344 - var_r8;
                gBgScrollRegs[0][1] = 24 - var_sb;
        } break;

        case 360: {
            boss->unkCC -= 4;
            if (boss->unkCC == 0) {
                Sprite *s;
                gDispCnt &= ~(DISPCNT_WIN0_ON | DISPCNT_BG0_ON);
                gWinRegs[WINREG_WININ] = 0;
                gWinRegs[WINREG_WINOUT] = 0;
                gBldRegs.bldCnt = 0;
                gBldRegs.bldAlpha = 0;
                gBldRegs.bldY = 0;
                gFlags &= ~FLAGS_EXECUTE_HBLANK_COPY;
                s = &boss->spr814;
                s->anim = gAnimPatternBossExtraElectricSpark[2][0];
                s->variant = (u8)gAnimPatternBossExtraElectricSpark[2][1];
                s->prevVariant = -1;
                boss->unk8 = 500;
            }
#ifndef NON_MATCHING
            // TODO: Match without volatile pointer
            if (*(volatile u16 *)&boss->unkCC != 0)
#else
            if (boss->unkCC != 0)
#endif
            {
                var_r8 = I(boss->qUnk9C) - gCamera.x;
                var_sb = I(boss->qUnkA0) - gCamera.y;
                temp_r6 = (SIN(boss->unkCC) * 24) / 0x4000;
                sub_8085618(var_r8 - 88, var_sb, temp_r6);
                sub_8087188(boss, var_r8 - 88, var_sb, temp_r6);
            }
            sub_878_8082E2C(boss, 4U);
            gBgScrollRegs[0][0] = 344 - var_r8;
            gBgScrollRegs[0][1] = 24 - var_sb;
        } break;
        case 500: {
            if (boss->unkD0[1] != 0) {
                boss->unkD0[1] -= boss->strc10C[2].unk8;
                boss->unkD0[2] -= boss->strc10C[2].unk8;
            } else {
                boss->unkF = 0;
                boss->unk1[0] = 0;
                sub_808706C_inline(boss, 0);
            }
            boss->unkE4[0] -= 0x180;
            boss->unkE4[1] -= 0x180;
            sub_878_8082E2C(boss, 4U);
        } break;
    }
}

// (100.00%) https://decomp.me/scratch/YsDC7
// TODO: Fake-match!
void sub_878_808491C(UltimateGemerl *boss)
{
    u8 var_r0_2;
    u8 var_r1_2;
    s32 unk4, unkED;

    switch (boss->unk8) {
        case 0: {
            boss->rotation = 0;
            boss->unkBA = 0;
            boss->unkBB = 0;

            for (var_r1_2 = 0; var_r1_2 < ARRAY_COUNT(boss->unkBC); var_r1_2++) {
                boss->unkBC[var_r1_2] = 0;
            }

            boss->unkED = 1;
            boss->unk4 = boss->unkED - 1;
            boss->unk8 = 10;
        } break;

        case 10: {
            if (boss->unkEE != 0) {
                boss->unkED = 0;
                {
#ifndef NON_MATCHING
                    s32 *r0 = &boss->unk100;
                    s32 r1;
                    asm("mov %0, #0" : "=r"(r1));
                    *r0 = r1;
#else
                    boss->unk100 = 0;
#endif
                    boss->unk104 = boss->unk100;
                }
                m4aSongNumStart(SE_532);
                sub_808706C_inline(boss, 1);
                boss->unk8 = 100;
            }
        } break;

        case 100: {
            if (boss->unkBB < ARRAY_COUNT(boss->unkBC) - 1) {
                if (++boss->unkBC[boss->unkBB] > 0x17U) {
                    boss->unkBB += 1;
                }
            }
            boss->unk4++;
            var_r0_2 = I(boss->unk104) / 0x400;
            boss->unk100 = (boss->unk100 - gUnknown_080D5D20[var_r0_2]) % 0x40000u;
            boss->rotation = (boss->unk100 >> 8);
            boss->unk104 += gUnknown_080D5D20[var_r0_2];
            if (boss->unk104 >= 0xC0000) {
                boss->unk104 -= 0x80000;
                boss->unk8 = 0x6E;
            }
            sub_878_8082E2C(boss, 5U);
        } break;

        case 110: {
            if (boss->unkBB != 0) {
                if (--boss->unkBC[boss->unkBB - 1] == 0) {
                    boss->unkBB -= 1;
                }
            }
            boss->unk100 = (boss->unk100 - gUnknown_080D5D20[2]) % 0x40000u;
            boss->rotation = I(boss->unk100);
            boss->unk104 -= gUnknown_080D5D20[2];
            if (boss->unk104 <= 0) {
                boss->rotation = 0;
                m4aSongNumStop(SE_532);
                sub_808706C_inline(boss, 0);
                boss->unk8 = 200;
            }

            sub_878_8082E2C(boss, 5U);
        } break;

        case 200: {
            u32 unkED = 2;
            boss->unkED = unkED;
            boss->unk8 = 210;
        } break;

        case 210: {
            if (boss->unkEE != 0) {
                boss->unkED = 0;
                boss->unk1[0] = 0;
            }
        } break;
    }
}

void sub_878_8084B2C(UltimateGemerl *boss)
{
    switch (boss->unk8) {
        case 0x0:
            boss->unk4 = 240;
            boss->unk8 = 10;
            break;

        case 10:
            if (--boss->unk4 == 0) {
                boss->unk4 = 120;
                boss->unk8 = 100;
            }
            break;

        case 100:
            if (1 & (u16)boss->unk4) {
                boss->unk108 ^= 1;
            }
            if (--boss->unk4 == 0) {
                boss->unk4 = 180;
                {
                    s32 unk8 = 8;
                    boss->unkED = unk8;
                }
                boss->unkA4 = -Q(2);
                boss->unkA8 = -Q(1);
                sub_8087038_inline(boss, 150);
                boss->unk8 = 200;
            }
            break;

        case 200:
            if (--boss->unk4 == 0) {
                boss->unk108 = 0;
                boss->unkED = 0;
                boss->unk12 = 3000;
                boss->unk8 = 300;
            }
            break;

        case 300:
            break;
    }
    sub_878_8082E2C(boss, boss->unkD);
}

void sub_878_8084BEC(UltimateGemerl *boss)
{
    switch (boss->unk8) {
        case 0:
            boss->unk4 = 1;
            boss->unk8 = 1000;

            if (DISPCNT_WIN0_ON & gDispCnt) {
                gDispCnt &= ~(DISPCNT_WIN0_ON | DISPCNT_BG0_ON);
                gWinRegs[WINREG_WININ] = 0;
                gWinRegs[WINREG_WINOUT] = 0;
                gBldRegs.bldCnt = 0;
                gBldRegs.bldAlpha = 0;
                gBldRegs.bldY = 0;
                gFlags &= ~FLAGS_EXECUTE_HBLANK_COPY;
            }
            break;

        case 1000:
            break;
    }
    sub_878_8082E2C(boss, boss->unkD);
}

void sub_878_8084C50(UltimateGemerl *boss)
{
    AltarEmeraldCutsceneEggmanEscape *sceneEggman = TASK_DATA(boss->taskCutscene);

    switch (boss->unk8) {
        case 0: {
            boss->unk4 = 0x78;
            boss->unk8 = 10;
        } break;

        case 10: {
            if (--boss->unk4 == 0) {
                boss->unk8 = 100;
            }
        } break;

        case 100: {
            boss->unkD0[0] = 0x8C00;
            boss->unkD0[1] = 0;
            boss->strc10C[2].unk8 = 0x400;
            boss->unkE4[0] = 0;
            boss->unkE4[1] = 0x36000;
            m4aSongNumStart(SE_576);
            boss->unk8 = 110;
        } break;

        case 110: {
            if (boss->unkD0[0] > boss->unkD0[1]) {
                boss->unkD0[1] += boss->strc10C[2].unk8;
            } else {
                sceneEggman->unk14[0].unk18 = 0x42E;
                boss->unk4 = 0x3C;
                boss->unk8 = 120;
            }
            boss->unkE4[0] += 0x180;
            sub_878_8082E2C(boss, 6U);
        } break;

        case 120: {
            if (--boss->unk4 == 0) {
                boss->unk8 = 130;
            }
            sub_878_8082E2C(boss, 6U);
        } break;

        case 130: {
            boss->unkE4[1] -= Q(2);
            if (I(boss->unkE4[1]) <= 0x2E0) {
                sceneEggman->unk14[0].unk18 = 0x438;
                boss->unk8 = 140;
            }

            sub_878_8082E2C(boss, 6U);
            sceneEggman->unk14[0].qWorld.x = boss->strc10C[2].qWorldX;
            sceneEggman->unk14[0].qWorld.y = boss->strc10C[2].qWorldY;
            sceneEggman->unk14[1].qWorld.x = sceneEggman->unk14[0].qWorld.x;
            sceneEggman->unk14[1].qWorld.y = sceneEggman->unk14[0].qWorld.y;
        } break;

        case 140: {
            boss->unkE4[0] -= Q(8);
            if (boss->unkE4[0] <= -Q(106)) {
                sceneEggman->unk14[0].unk18 = 0x44C;
                boss->unk4 = 0x78;
                boss->unk8 = 150;
            }
            sub_878_8082E2C(boss, 6U);
            sceneEggman->unk14[0].qWorld.x = boss->strc10C[2].qWorldX;
            sceneEggman->unk14[0].qWorld.y = boss->strc10C[2].qWorldY;
            sceneEggman->unk14[1].qWorld.x = sceneEggman->unk14[0].qWorld.x;
            sceneEggman->unk14[1].qWorld.y = sceneEggman->unk14[0].qWorld.y;
        } break;

        case 150: {
            if (--boss->unk4 == 0) {
                boss->strc10C[2].unk8 = -Q(4);
                boss->unk8 = 160;
            }
            sub_878_8082E2C(boss, 6U);
        } break;

        case 160: {
            if (boss->unkE4[0] != 0) {
                boss->unkE4[0] += Q(4);
                if (boss->unkE4[0] >= 0) {
                    boss->unkE4[0] = 0;
                }
            }
            if (I(boss->unkE4[1]) != 0x2C0) {
                boss->unkE4[1] -= Q(1);
            }
            boss->unkD0[1] += boss->strc10C[2].unk8;
            if (boss->unkD0[1] <= 0) {
                boss->unkD0[1] = 0;
                boss->unk4 = 0x3C;
                boss->unk8 = 200;
            }
            sub_878_8082E2C(boss, 6U);
        } break;

        case 200: {
            if (--boss->unk4 == 0) {
                boss->unkE0 = SA2_LABEL(sub_8004418)(-80, 120);
                boss->unkFC = 0;
                boss->unkA4 = 0;
                {
                    s32 unkED = 3;
                    boss->unkED = unkED;
                }
                boss->unk8 = 210;
            }
        } break;

        case 210: {
            boss->unkA4 += 0x80;
            boss->unkFC += I(boss->unkA4);
            if (boss->unkFC >= 200) {
                boss->unk8 = 220;
            }
        } break;

        case 220: {
            gCurTask->main = Task_878_CallDestroy;
            boss->unk8 = 1000;
        } break;
    }
}

void sub_878_8084EB4(UltimateGemerl *boss)
{
    Player *temp_r1_3;
    Player *partner;
    s16 var_r0;
    u16 temp_r4_2;
    u32 temp_r0_7;
    u8 temp_r0_2;

    switch (boss->unk12) {
        case 0:
            if (sub_878_80867FC(boss, 0U)) {
                sub_878_80854B8(boss, 0U);
            }
            break;
        case 10:
            if (--boss->unk10 != 0) {
                if (sub_878_80867FC(boss, 1U)) {
                    sub_878_80854B8(boss, 1U);
                }
            } else {
                sub_8087038_inline(boss, 100);
                boss->unk12 = 0;
            }
            break;
        case 100:
            if (--boss->unk14 == 0) {
                if (boss->lives != 0) {
                    boss->unk10 -= 120;
                    if (boss->unk10 <= 0) {
                        boss->unk10 = 0;
                        boss->unk12 = 0;
                    } else {
                        boss->unk12 = 10;
                    }
                } else {
                    if (CURRENT_GAME_MODE == GAME_MODE_MP_STORY_COOP) {
                        if (gStageData.playerIndex != 0) {
                            boss->unk12 = 0x6E;
                        } else {
                            sub_8027674(1U, 0U);
                            sub_878_8085458(boss);
                            boss->unk10 = 120;
                            boss->unk12 = 1000;
                        }
                    } else {
                        sub_878_8085458(boss);
                        boss->unk10 = 120;
                        boss->unk12 = 1000;
                    }
                    boss->players[0]->unk48 = 1;
                    boss->players[1]->unk48 = 1;
                    temp_r1_3 = boss->players[0];
                    temp_r1_3->moveState |= 0x08000000;
                    partner = boss->players[1];
                    partner->moveState |= 0x08000000;
                }
                if (boss->unk12 == 10) {
                    return;
                }
                sub_8087038_inline(boss, 100);
            }
            break;
        case 110:
            break;
        case 1000:
            if (--boss->unk10 == 0) {
                VramFree(boss->vram1C);
                VramFree(boss->vram20);
                boss->vram1C = NULL;
                boss->vram20 = NULL;
                boss->vram24 = VramMalloc(0x74U);
                sub_878_80851FC(boss, 1U);
                m4aSongNumStart(SE_545);
                boss->unk10 = 0xF;
                boss->unk12 = 1010;
            }
            break;
        case 1010:
            if (--boss->unk10 == 0) {
                sub_878_80851FC(boss, (u8)(boss->unkE + 0xA));
                m4aSongNumStart(SE_545);
                if (++boss->unkE <= 5U) {
                    boss->unk10 = 0xF;
                    return;
                }
                boss->unk10 = 0x78;
                boss->unk12 = 1020;
            }
            break;
        case 1020:
            if (--boss->unk10 == 0) {
                m4aSongNumStart(SE_545);
                var_r0 = 0x7D0;
                boss->unk12 = 2000;
            }
            break;
        case 2000:
            if (gStageData.timer & 1) {
                s32 cosVal, sinVal;
                temp_r4_2 = PseudoRandom32() % 1024u;
                temp_r0_7 = PseudoRandom32() % 48U;
                cosVal = (COS(temp_r4_2) * temp_r0_7) >> 6;
                sinVal = (SIN(temp_r4_2) * temp_r0_7) >> 6;
                BossExtra_CreateExplosion(I((s32)(boss->qUnk9C + cosVal)), I(boss->qUnkA0 + sinVal), 0x300U, temp_r4_2, 0x1E, boss->vram24);
            }
            if (((++boss->unk10) & 0x3F) == 0) {
                m4aSongNumStart(SE_545);
            }
            break;
        case 3000:
            gBldRegs.bldCnt = 0x3FBF;
            gBldRegs.bldAlpha = 8;
            gBldRegs.bldY = 0;
            boss->unk10 = 8;
            boss->unk12 = 0xBC2;
            gPlayers[0].moveState |= 0x08000000;
            gPlayers[1].moveState |= 0x08000000;
            gMusicManagerState.fadeoutSpeed = 0x140;
            break;
        case 3010:
            if (--boss->unk10 == 0) {
                gBldRegs.bldY += 1;
                if (gBldRegs.bldY == 0x10) {
                    boss->unk12 = 5000;
                    boss->unk10 = 0x78;
                } else {
                    boss->unk10 = 8;
                }
                return;
            }
            break;
        case 5000:
            sub_805602C();
            boss->unk12 = 5010;
            break;
    }
}

void sub_878_80851FC(UltimateGemerl *boss, u8 param1)
{
    u16 angle;
    s32 cosVal, sinVal;
    u8 i, j;

    switch (param1) {
        case 0: {
            boss->unkD = boss->unkC;
            boss->unkE = 0;
            for (j = 0; j < ARRAY_COUNT(boss->strc10C); j++) {
                boss->strc10C[j].unk10 = 1;
                for (i = 0; i < ARRAY_COUNT(boss->strc16C[j]); i++) {
                    boss->strc16C[j][i].unk10 = 1;
                }
            }
        } break;

        case 1: {
            for (j = 0; j < 4; j++) {
                BossExtra_CreateExplosion(I(boss->strc10C[j].qWorldX), I(boss->strc10C[j].qWorldY), 0x200U, 0U, 30, boss->vram24);
                boss->strc10C[j].unk10 = 0;
            }
        } break;

        default: {
            for (j = 0, angle = 0x80; j < 4; j++, angle += 0x100) {
                i = param1 - 10;
                cosVal = (COS(angle) * 28) / 0x40;
                sinVal = (SIN(angle) * 28) / 0x40;
                if (boss->strc16C[j][i].qWorldX == boss->qUnk9C) {
                    if (boss->strc16C[j][i].qWorldY == boss->qUnkA0) {
                        boss->strc16C[j][i].qWorldX += cosVal;
                        boss->strc16C[j][i].qWorldY = boss->qUnkA0 + sinVal;
                    }
                }
                BossExtra_CreateExplosion(I(boss->strc16C[j][i].qWorldX), I(boss->strc16C[j][i].qWorldY), 0x200U, 0U, 0x1E, boss->vram24);
                boss->strc16C[j][i].unk10 = 0;
            }
        } break;
    }
}

void sub_878_80853D8(UltimateGemerl *boss)
{
    Player *partner = boss->players[NAP_EGGMAN];

#if PORTABLE
    boss->eggmanUnk148.c.tiles = VramMalloc(64);
    boss->eggmanUnk148.d.someAnim0 = 300;

    {
        Sprite *s = &boss->eggmanUnk148.d.s;
#else
    boss->vram6C = VramMalloc(64);
    boss->unk72 = 300;

    {
        Sprite *s = &boss->spr74;
#endif
        s->tiles = ALLOC_TILES(ANIM_EGGMAN_SIDE);
        s->anim = ANIM_EGGMAN_SIDE;
        s->variant = 0;
        s->oamFlags = SPRITE_OAM_ORDER(17);
        s->animCursor = 0;
        s->qAnimDelay = 0;
        s->prevVariant = -1;
        s->animSpeed = SPRITE_ANIM_SPEED(1.0);
        s->palId = 0;
        s->hitboxes[0].index = -1;
        s->frameFlags = 0x1400;
        s->x = I(partner->qWorldX) - gCamera.x;
        s->y = I(partner->qWorldY) - gCamera.y;
        UpdateSpriteAnimation(s);
    }
}

void sub_878_8085458(UltimateGemerl *boss)
{
    boss->unk1[0] = 5;
    boss->unk4 = 1;
    boss->unk8 = 0;
    if (0x2000 & gDispCnt) {
        gDispCnt &= 0xDEFF;
        gWinRegs[WINREG_WININ] = 0;
        gWinRegs[WINREG_WINOUT] = 0;
        gBldRegs.bldCnt = 0;
        gBldRegs.bldAlpha = 0;
        gBldRegs.bldY = 0;
        gFlags &= ~4;
    }
    gStageData.unk4 = 6;
}

void sub_878_80854B8(UltimateGemerl *boss, u8 param1)
{
    if (param1 == 0) {
#if PORTABLE
        boss->unk10 = boss->sonicUnk148.a.unk2;
#else
        boss->unk10 = boss->unk5A;
#endif
        sub_8087038_inline(boss, 50);
        boss->unk12 = 10;
        m4aSongNumStart(SE_EXTRA_BOSS_OPEN);

        if (CURRENT_GAME_MODE == GAME_MODE_MP_STORY_COOP) {
            if (gStageData.playerIndex == PLAYER_1) {
                sub_8027674(5, 0);
            } else {
                sub_8027674(6, 0);
            }
        }
    } else {
        boss->unk14 = 120;
        sub_8078DB0(ANIM_PALETTE_BOSS_EXTRA_A, 0, 120, 0U);
        boss->unk12 = 100;
        m4aSongNumStart(SE_235);

        if ((boss->lives == 0) || (--boss->lives == 0)) {
            sub_878_80851FC(boss, 0U);
        }
        if (gStageData.difficulty == 0) {
            if (boss->lives == 6) {
                sub_80299D4(0x39U);
            }
        } else if (boss->lives == 5) {
            sub_80299D4(0x39U);
        }
        if (CURRENT_GAME_MODE == GAME_MODE_MP_STORY_COOP) {
            if (gStageData.playerIndex == PLAYER_1) {
                sub_8027674(3U, boss->lives);
            } else {
                sub_8027674(4U, boss->lives);
            }
        }
    }
}

void sub_8085588(u8 *param0, s16 param1)
{
    UltimateGemerl *boss = TASK_DATA(gStageData.taskBoss);
    u32 temp_r0 = (0x7F & param0[2]);
    u16 lives = (param0[3] | (param0[4] << 8));

    switch (temp_r0) {
        case 1:
            boss->lives = 0;
            sub_878_8085458(boss);
            boss->unk10 = 0x78;
            boss->unk12 = 0x3E8;
            break;
        case 2:
            break;
        case 3:
        case 4:
            if (boss->lives != (u8)lives) {
                sub_878_80854B8(boss, 1U);
            }
            break;
        case 5:
        case 6:
            if ((u16)boss->unk12 == 0) {
                sub_878_80854B8(boss, 0U);
            }
            break;
        default:
            break;
    }
}

void sub_8085618(s16 param0, s16 param1, s16 param2)
{
    s32 var_r1;
    s32 var_r2;

    sub_80870E4(0);
    if (param2 == 0) {
        param2 = 1;
    }

    var_r2 = param1 - param2;
    if (var_r2 < 0) {
        var_r2 = 0;
    }
    var_r1 = param1 + param2;
    if (var_r1 > (s32)DISPLAY_HEIGHT) {
        var_r1 = DISPLAY_HEIGHT;
    }
    if ((var_r2 > (s32)DISPLAY_HEIGHT - 1) || (var_r1 <= 0)) {
        gFlags |= 4;
    } else {
        SA2_LABEL(sub_8007A08)(0, 0, (s16)var_r2, param0, (s16)var_r1);
    }
}

void unused_80856DC(s16 param0, s16 param1, s16 param2)
{
    s32 var_r1;
    s32 var_r2_2;

    sub_80870E4(0);
    if (param2 == 0) {
        param2 = 1;
    }

    var_r1 = param1 - param2;
    if (var_r1 < 0) {
        var_r1 = 0;
    }
    var_r2_2 = param1 + param2;
    if (var_r2_2 > (s32)DISPLAY_HEIGHT) {
        var_r2_2 = DISPLAY_HEIGHT;
    }
    SA2_LABEL(sub_80075D0)(0U, (s16)var_r1, (s16)var_r2_2, param0, param1, param2);
}

static inline void temp(s16 input) { asm("" ::"r"(input)); };

void sub_8085784(void)
{
    sub_80870E4(0);
    SA2_LABEL(sub_8005FB4)(0, 0, 0, 0x42, DISPLAY_HEIGHT);
    sub_80870E4(0);
    SA2_LABEL(sub_8005FB4)(0, 0, 0, 0xE, 6);
}

static inline s32 GetLaserTable5E84(s32 idx)
{
    return (idx < 114) ? gUnknown_080D5E84[idx] : (((idx - 14) * 239) / 99);
}

static inline s32 GetLaserTable5FC4(s32 idx)
{
    return (idx < 168) ? gUnknown_080D5FC4[idx] : (((idx - 7) * 66) / 160);
}

static inline void WriteLaserRow(s32 rowY, s32 left, s32 right)
{
    if (rowY >= 0 && rowY < (s32)DISPLAY_HEIGHT) {
        int_vcount *row = WINDOW_INCREMENT(gBgOffsetsHBlankPrimary, rowY);
        row[0] = (int_vcount)CLAMP(right, 0, (s32)DISPLAY_WIDTH);
        row[1] = (int_vcount)CLAMP(left, 0, (s32)DISPLAY_WIDTH);
    }
}

void sub_808587C(s16 screenX, s16 screenY, u16 unkCE)
{
#ifndef NON_MATCHING
    // TODO: Fake-match
    u8 flags[2];
    u16 x;
    int_vcount y;
    u8 i;
    s16 offset;
    u16 tu;
    u8 f;
    s16 t;
    u32 uY;
    u8 a, b;
    s16 top;
    int_vcount *pWin0H;
    u8 index;
    u8 shape;
    s16 bottom = 0;

    // Probably inline of sub_80870E4!
    if (gBgOffsetsHBlankPrimary == gBgOffsetsBuffer) {
        DmaFill16(3, bottom, gBgOffsetsBuffer[0], 0x280);
    } else {
        DmaFill16(3, bottom, gBgOffsetsBuffer[1], 0x280);
    }
    gFlags |= FLAGS_EXECUTE_HBLANK_COPY;
    asm("" : "+r"(screenY));

    if (screenX < 0 || screenX >= DISPLAY_WIDTH) {
        return;
    }
    if (screenY >= DISPLAY_HEIGHT) {
        return;
    }
    if (screenY < 0) {
        return;
    }

    { register u32 u asm("r1") = unkCE; register u32 s asm("r0") = (u >> 5) << 24; register u32 idx asm("r2") = s >> 24; register u32 tbl asm("r0") = (u32)gUnknown_080D5D30; register u32 ptr asm("r0") = idx + tbl; shape = *(u8 *)ptr; }
    if (3 & shape) {
        gHBlankCopySize = sizeof(winreg_t);
        pWin0H = gBgOffsetsHBlankPrimary;
        gHBlankCopyTarget = (void *)&REG_WIN0H;
    }

    asm("" :"=r"(offset));
    switch (shape) {
        case 0:
            top = screenY - 8;
            if (top < 0) {
                top = 0;
            }
            bottom = screenY + 8;
            if (bottom > DISPLAY_HEIGHT) {
                bottom = DISPLAY_HEIGHT;
            }
            sa2__sub_8007A08(0, screenX, top, DISPLAY_WIDTH, bottom);
            break;

        case 1:
            x = screenX + 3;
            uY = (winreg_t)(screenY - 7);
            y = uY;
            pWin0H = WINDOW_INCREMENT(pWin0H, y);
            flags[0] = flags[1] = 0;
            i = 0;
            offset = 0;
            if (y < DISPLAY_HEIGHT) {
                register u8 *pFlags asm("r4") = flags;
                register u8 w240 asm("r5") = DISPLAY_WIDTH;
                register const winreg_t *tbl asm("sl") = gUnknown_080D5E84;
                register s32 sx_in asm("r1") = x;
                register s32 sx_tmp asm("r0") = sx_in << 16;
                register s32 sx asm("r1") = sx_tmp >> 16;
                register u8 one asm("sb") = 1;
                do {
                    if (pFlags[0] != 0) {
                        *pWin0H = w240;
                    } else {
                        s32 k = i;
                        k += 14;
                        asm("" : "+r"(k));
                        t = sx + tbl[k];
                        if (t >= DISPLAY_WIDTH) {
                            pFlags[0] = one;
                        }
                        *pWin0H = t;
                    }
                    pWin0H++;
                    if (pFlags[1] != 0) {
                        *pWin0H = w240;
                        pWin0H++;
                    } else {
                        t = sx + tbl[i];
                        if (t >= DISPLAY_WIDTH) {
                            *pWin0H = w240;
                            pWin0H++;
                            pFlags[1] = one;
                        } else {
                            *pWin0H = t + offset;
                            pWin0H++;
                        }
                    }
                    if (i == 13) {
                        offset = -6;
                    }
                    y++;
                    i++;
                } while (y < DISPLAY_HEIGHT);
            }
            break;

        case 2:
            x = screenX + 6;
            uY = (winreg_t)(screenY - 6);
            y = uY;
            pWin0H = WINDOW_INCREMENT(pWin0H, y);
            b = x;
            a = b;
            flags[0] = flags[1] = 0;
            i = 0;
            for (; y < DISPLAY_HEIGHT; y++) {
                *pWin0H = a;
                pWin0H++;
                *pWin0H = b;
                pWin0H++;
                if (a < DISPLAY_WIDTH) {
                    a++;
                }
                if (flags[0] != 0) {
                    if (b < DISPLAY_WIDTH) {
                        b++;
                    }
                } else {
                    b--;
                    i++;
                    if (i > 10) {
                        flags[0] = 1;
                    }
                }
            }
            break;

        case 3:
            x = screenX + 7;
            uY = (winreg_t)(screenY - 3);
            y = uY;
            pWin0H = WINDOW_INCREMENT(pWin0H, y);
            flags[0] = flags[1] = 0;
            i = 0;
            offset = 0;
            if (y < DISPLAY_HEIGHT) {
                register u8 *pFlags asm("r4") = flags;
                register u8 w240 asm("r5") = DISPLAY_WIDTH;
                register const s16 *tbl asm("sl") = gUnknown_080D5FC4;
                register s32 sx_in asm("r1") = x;
                register s32 sx_tmp asm("r0") = sx_in << 16;
                register s32 sx asm("r1") = sx_tmp >> 16;
                register u8 one asm("sb") = 1;
                do {
                    if (pFlags[0] != 0) {
                        *pWin0H = w240;
                    } else {
                        s32 k = i;
                        k += 7;
                        asm("" : "+r"(k));
                        t = sx + ((const u16 *)tbl)[k];
                        if (t >= DISPLAY_WIDTH) {
                            pFlags[0] = one;
                        }
                        *pWin0H = t;
                    }
                    pWin0H++;
                    if (pFlags[1] != 0) {
                        *pWin0H = w240;
                        pWin0H++;
                    } else {
                        t = sx + ((const u16 *)tbl)[i];
                        if (t >= DISPLAY_WIDTH) {
                            *pWin0H = w240;
                            pWin0H++;
                            pFlags[1] = one;
                        } else {
                            *pWin0H = t + offset;
                            pWin0H++;
                        }
                    }
                    if (i == 6) {
                        offset = -14;
                    }
                    y++;
                    i++;
                } while (y < DISPLAY_HEIGHT);
            }
            break;

        case 4: {
            register s16 t4 asm("r2") = screenY;
            if (screenY < 0) {
                t4 = 0;
            }
            sa2__sub_8007A08(0, screenX - 8, (u8)t4, screenX + 8, DISPLAY_HEIGHT);
        } break;

        case 5:
            x = screenX - 7;
            uY = (winreg_t)(screenY - 3);
            y = uY;
            pWin0H = WINDOW_INCREMENT(pWin0H, y);
            flags[0] = flags[1] = 0;
            i = 0;
            offset = 0;
            if (y < DISPLAY_HEIGHT) {
                register u8 *pFlags asm("r5") = flags;
                register const s16 *tbl asm("sl") = gUnknown_080D5FC4;
                register s32 sx_in asm("r1") = x;
                register s32 sx_tmp asm("r0") = sx_in << 16;
                register s32 sx asm("ip") = sx_tmp >> 16;
                register u8 one asm("sb") = 1;
                do {
                    register u32 f0 asm("r0") = pFlags[1];
                    register u32 f asm("r4");
                    asm("" : "+r"(f0));
                    f = f0;
                    if (f != 0) {
                        f = 0;
                        *pWin0H = f;
                        pWin0H ++;
                    } else {
                        register u16 v asm("r1") = ((const u16 *)tbl)[i];
                        register s32 sx0 asm("r0") = sx;
                        register s32 diff1 asm("r1") = sx0 - v;
                        register s32 off_in asm("r2") = offset;
                        register s32 off_tmp asm("r0") = off_in << 16;
                        register s32 off_s asm("r0") = off_tmp >> 16;
                        register s32 sum1 asm("r0") = off_s + diff1;
                        register s32 s16_1 asm("r0") = sum1 << 16;
                        register u16 tu1 asm("r2") = (u32)s16_1 >> 16;
                        if (s16_1 < 0) {
                            *pWin0H = f;
                            pWin0H ++;
                            {
                                register u8 w1 asm("r4") = one;
                                pFlags[1] = w1;
                            }
                        } else {
                            *pWin0H = tu1;
                            pWin0H ++;
                        }
                    }
                    {
                        register u8 f2 asm("r1") = pFlags[0];
                        if (f2 != 0) {
                            *pWin0H = 0;
                            pWin0H ++;
                        } else {
                            s32 k = i;
                            k += 7;
                            asm("" : "+r"(k));
                            {
                                register u16 v2 asm("r0") = ((const u16 *)tbl)[k];
                                register s32 sx2 asm("r2") = sx;
                                register s32 diff2 asm("r0") = sx2 - v2;
                                register s32 s16_2 asm("r0") = diff2 << 16;
                                register u16 tu2 asm("r2") = (u32)s16_2 >> 16;
                                if (s16_2 < 0) {
                                    *pWin0H = f2;
                                    pWin0H ++;
                                    {
                                        register u8 w1 asm("r4") = one;
                                        pFlags[0] = w1;
                                    }
                                } else {
                                    *pWin0H = tu2;
                                    pWin0H ++;
                                }
                            }
                        }
                    }
                    if (i == 6) {
                        offset = 14;
                    }
                    y++;
                    i++;
                } while (y < DISPLAY_HEIGHT);
            }
            break;

        case 6:
            x = screenX - 6;
            uY = (winreg_t)(screenY - 6);
            y = uY;
            pWin0H = WINDOW_INCREMENT(pWin0H, y);
            b = x;
            a = b;
            flags[0] = flags[1] = 0;
            i = 0;
            for (; y < DISPLAY_HEIGHT; y++) {
                *pWin0H = a;
                pWin0H++;
                *pWin0H = b;
                pWin0H++;
                if (b != 0) {
                    b--;
                }
                if (flags[1] != 0) {
                    if (a != 0) {
                        a--;
                    }
                } else {
                    a++;
                    i++;
                    if (i > 10) {
                        flags[1] = 1;
                    }
                }
            }
            break;

        case 7:
            x = screenX - 3;
            uY = (winreg_t)(screenY - 7);
            y = uY;
            pWin0H = WINDOW_INCREMENT(pWin0H, y);
            flags[0] = flags[1] = 0;
            i = 0;
            offset = 0;
            if (y < DISPLAY_HEIGHT) {
                register u8 *pFlags asm("r5") = flags;
                register const winreg_t *tbl asm("sl") = gUnknown_080D5E84;
                register s32 sx_in asm("r1") = x;
                register s32 sx_tmp asm("r0") = sx_in << 16;
                register s32 sx asm("ip") = sx_tmp >> 16;
                register u8 one asm("sb") = 1;
                do {
                    register u32 f0 asm("r0") = pFlags[1];
                    register u32 f asm("r4");
                    asm("" : "+r"(f0));
                    f = f0;
                    if (f != 0) {
                        f = 0;
                        *pWin0H = f;
                        pWin0H ++;
                    } else {
                        register u16 v asm("r1") = ((const u16 *)tbl)[i];
                        register s32 sx0 asm("r0") = sx;
                        register s32 diff1 asm("r1") = sx0 - v;
                        register s32 off_in asm("r2") = offset;
                        register s32 off_tmp asm("r0") = off_in << 16;
                        register s32 off_s asm("r0") = off_tmp >> 16;
                        register s32 sum1 asm("r0") = off_s + diff1;
                        register s32 s16_1 asm("r0") = sum1 << 16;
                        register u16 tu1 asm("r2") = (u32)s16_1 >> 16;
                        if (s16_1 < 0) {
                            *pWin0H = f;
                            pWin0H ++;
                            {
                                register u8 w1 asm("r4") = one;
                                pFlags[1] = w1;
                            }
                        } else {
                            *pWin0H = tu1;
                            pWin0H ++;
                        }
                    }
                    {
                        register u8 f2 asm("r1") = pFlags[0];
                        if (f2 != 0) {
                            *pWin0H = 0;
                            pWin0H ++;
                        } else {
                            s32 k = i;
                            k += 14;
                            asm("" : "+r"(k));
                            {
                                register u16 v2 asm("r0") = ((const u16 *)tbl)[k];
                                register s32 sx2 asm("r2") = sx;
                                register s32 diff2 asm("r0") = sx2 - v2;
                                register s32 s16_2 asm("r0") = diff2 << 16;
                                register u16 tu2 asm("r2") = (u32)s16_2 >> 16;
                                if (s16_2 < 0) {
                                    *pWin0H = f2;
                                    pWin0H ++;
                                    {
                                        register u8 w1 asm("r4") = one;
                                        pFlags[0] = w1;
                                    }
                                } else {
                                    *pWin0H = tu2;
                                    pWin0H ++;
                                }
                            }
                        }
                    }
                    if (i == 13) {
                        offset = 6;
                    }
                    y++;
                    i++;
                } while (y < DISPLAY_HEIGHT);
            }
            break;

        case 8:
            top = screenY - 8;
            if (top < 0) {
                top = 0;
            }
            bottom = screenY + 8;
            if (bottom > DISPLAY_HEIGHT) {
                bottom = DISPLAY_HEIGHT;
            }
            sa2__sub_8007A08(0, 0, top, screenX, bottom);
            break;

        case 9:
            x = screenX - 3;
            uY = (winreg_t)(screenY + 7);
            y = uY;
            pWin0H = WINDOW_INCREMENT(pWin0H, y);
            pWin0H[1] = x;
            flags[0] = flags[1] = 0;
            i = 0;
            offset = 0;
            if (y != 0) {
                register u8 *pFlags asm("r5") = flags;
                register const winreg_t *tbl asm("sl") = gUnknown_080D5E84;
                register s32 sx_in asm("r1") = x;
                register s32 sx_tmp asm("r0") = sx_in << 16;
                register s32 sx asm("ip") = sx_tmp >> 16;
                register u8 one asm("sb") = 1;
                do {
                    register u32 f0 asm("r0") = pFlags[1];
                    register u32 f asm("r4");
                    asm("" : "+r"(f0));
                    f = f0;
                    if (f != 0) {
                        { register u32 z asm("r0") = 0; *pWin0H = z; }
                        pWin0H --;
                    } else {
                        register s32 diff1 asm("r1");
                        {
                            register u16 v asm("r1") = ((const u16 *)tbl)[i];
                            register s32 sx0 asm("r2") = sx;
                            asm("" : "+r"(sx0));
                            diff1 = sx0 - v;
                        }
                        {
                            register s32 off_in asm("r2") = offset;
                            register s32 off_tmp asm("r0") = off_in << 16;
                            register s32 off_s asm("r0") = off_tmp >> 16;
                            register s32 sum1 asm("r0") = off_s + diff1;
                            register s32 s16_1 asm("r0") = sum1 << 16;
                            register u16 tu1 asm("r2") = (u32)s16_1 >> 16;
                            if (s16_1 < 0) {
                                *pWin0H = f;
                                pWin0H--;
                                {
                                    register u8 w1 asm("r4") = one;
                                    pFlags[1] = w1;
                                }
                            } else {
                                *pWin0H = tu1;
                                pWin0H--;
                            }
                        }
                    }
                    {
                        register u8 f2 asm("r1") = pFlags[0];
                        if (f2 != 0) {
                            *pWin0H = 0;
                            pWin0H --;
                        } else {
                            s32 k = i;
                            k += 14;
                            asm("" : "+r"(k));
                            {
                                register u16 v2 asm("r0") = ((const u16 *)tbl)[k];
                                register s32 sx2 asm("r2") = sx;
                                register s32 diff2 asm("r0") = sx2 - v2;
                                register s32 s16_2 asm("r0") = diff2 << 16;
                                register u16 tu2 asm("r2") = (u32)s16_2 >> 16;
                                if (s16_2 < 0) {
                                    *pWin0H = f2;
                                    pWin0H --;
                                    {
                                        register u8 w1 asm("r4") = one;
                                        pFlags[0] = w1;
                                    }
                                } else {
                                    *pWin0H = tu2;
                                    pWin0H --;
                                }
                            }
                        }
                    }
                    if (i == 13) {
                        offset = 6;
                    }
                    y--;
                    i++;
                } while (y != 0);
            }
            pWin0H[1] = 0;
            break;

        case 10:
            x = screenX - 6;
            uY = (winreg_t)(screenY + 6);
            y = uY;
            pWin0H = WINDOW_INCREMENT(pWin0H, y);
            pWin0H[1] = x;
            b = x;
            a = b;
            flags[0] = flags[1] = 0;
            i = 0;
            for (; y != 0; y--) {
                *pWin0H = a;
                pWin0H--;
                *pWin0H = b;
                pWin0H--;
                if (b != 0) {
                    b--;
                }
                if (flags[1] != 0) {
                    if (a != 0) {
                        a--;
                    }
                } else {
                    a++;
                    i++;
                    if (i > 10) {
                        flags[1] = 1;
                    }
                }
            }
            pWin0H[1] = 0;
            break;

        case 11:
            x = screenX - 7;
            uY = (winreg_t)(screenY + 3);
            y = uY;
            pWin0H = WINDOW_INCREMENT(pWin0H, y);
            pWin0H[1] = x;
            flags[0] = flags[1] = 0;
            i = 0;
            offset = 0;
            if (y != 0) {
                register u8 *pFlags asm("r5") = flags;
                register const s16 *tbl asm("sl") = gUnknown_080D5FC4;
                register s32 sx_in asm("r1") = x;
                register s32 sx_tmp asm("r0") = sx_in << 16;
                register s32 sx asm("ip") = sx_tmp >> 16;
                register u8 one asm("sb") = 1;
                do {
                    register u32 f0 asm("r0") = pFlags[1];
                    register u32 f asm("r4");
                    asm("" : "+r"(f0));
                    f = f0;
                    if (f != 0) {
                        { register u32 z asm("r1") = 0; *pWin0H = z; }
                        pWin0H --;
                    } else {
                        register u16 v asm("r1") = ((const u16 *)tbl)[i];
                        register s32 sx0 asm("r0") = sx;
                        register s32 diff1 asm("r1") = sx0 - v;
                        {
                            register s32 off_in asm("r2") = offset;
                            register s32 off_tmp asm("r0") = off_in << 16;
                            register s32 off_s asm("r0") = off_tmp >> 16;
                            register s32 sum1 asm("r0") = off_s + diff1;
                            register s32 s16_1 asm("r0") = sum1 << 16;
                            register u16 tu1 asm("r2") = (u32)s16_1 >> 16;
                            if (s16_1 < 0) {
                                *pWin0H = f;
                                pWin0H--;
                                {
                                    register u8 w1 asm("r4") = one;
                                    pFlags[1] = w1;
                                }
                            } else {
                                *pWin0H = tu1;
                                pWin0H--;
                            }
                        }
                    }
                    {
                        register u8 f2 asm("r1") = pFlags[0];
                        if (f2 != 0) {
                            *pWin0H = 0;
                            pWin0H --;
                        } else {
                            s32 k = i;
                            k += 7;
                            asm("" : "+r"(k));
                            {
                                register u16 v2 asm("r0") = ((const u16 *)tbl)[k];
                                register s32 sx2 asm("r2") = sx;
                                register s32 diff2 asm("r0") = sx2 - v2;
                                register s32 s16_2 asm("r0") = diff2 << 16;
                                register u16 tu2 asm("r2") = (u32)s16_2 >> 16;
                                if (s16_2 < 0) {
                                    *pWin0H = f2;
                                    pWin0H --;
                                    {
                                        register u8 w1 asm("r4") = one;
                                        pFlags[0] = w1;
                                    }
                                } else {
                                    *pWin0H = tu2;
                                    pWin0H --;
                                }
                            }
                        }
                    }
                    if (i == 6) {
                        offset = 14;
                    }
                    y--;
                    i++;
                } while (y != 0);
            }
            pWin0H[1] = 0;
            break;

        case 12:
            sa2__sub_8007A08(0, screenX - 8, 0, screenX + 8, screenY);
            break;

        case 13:
            x = screenX + 7;
            uY = (winreg_t)(screenY + 3);
            y = uY;
            pWin0H = WINDOW_INCREMENT(pWin0H, y);
            pWin0H[1] = x;
            flags[0] = flags[1] = 0;
            i = 0;
            offset = 0;
            if (y != 0) {
                register u8 *pFlags asm("r4") = flags;
                register u8 w240 asm("sb") = DISPLAY_WIDTH;
                register const s16 *tbl asm("sl") = gUnknown_080D5FC4;
                register s32 sx_in asm("r1") = x;
                register s32 sx_tmp asm("r0") = sx_in << 16;
                register s32 sx asm("r5") = sx_tmp >> 16;
                register u8 one asm("ip") = 1;
                do {
                    if (pFlags[0] != 0) {
                        *pWin0H = w240;
                    } else {
                        s32 k = i;
                        k += 7;
                        asm("" : "+r"(k));
                        t = sx + ((const u16 *)tbl)[k];
                        if (t >= DISPLAY_WIDTH) {
                            pFlags[0] = one;
                        }
                        *pWin0H = t;
                    }
                    pWin0H--;
                    if (pFlags[1] == 0) {
                        { register u16 v asm("r1") = ((const u16 *)tbl)[i]; t = (s16)offset + (sx + v); }
                        if (t >= DISPLAY_WIDTH) {
                            *pWin0H = w240;
                            pWin0H--;
                            pFlags[1] = one;
                        } else {
                            *pWin0H = t;
                            pWin0H--;
                        }
                    } else {
                        *pWin0H = w240;
                        pWin0H--;
                    }
                    if (i == 6) {
                        register u32 d0 asm("r0");
                        register u32 d1 asm("r1");
                        asm("" : "=r"(d0), "=r"(d1));
                        offset = -14;
                        asm("" :: "r"(d0), "r"(d1));
                    }
                    y--;
                    i++;
                } while (y != 0);
            }
            pWin0H[1] = 0;
            break;

        case 14:
            x = screenX + 6;
            uY = (winreg_t)(screenY + 6);
            y = uY;
            pWin0H = WINDOW_INCREMENT(pWin0H, y);
            pWin0H[1] = x;
            b = x;
            a = b;
            flags[0] = flags[1] = 0;
            i = 0;
            for (; y != 0; y--) {
                *pWin0H = a;
                pWin0H--;
                *pWin0H = b;
                pWin0H--;
                if (a < DISPLAY_WIDTH) {
                    a++;
                }
                if (flags[0] != 0) {
                    if (b < DISPLAY_WIDTH) {
                        b++;
                    }
                } else {
                    b--;
                    i++;
                    if (i > 10) {
                        flags[0] = 1;
                    }
                }
            }
            pWin0H[1] = 0;
            break;

        case 15:
            x = screenX + 3;
            uY = (winreg_t)(screenY + 7);
            y = uY;
            pWin0H = WINDOW_INCREMENT(pWin0H, y);
            pWin0H[1] = x;
            flags[0] = flags[1] = 0;
            i = 0;
            offset = 0;
            if (y != 0) {
                register u8 *pFlags asm("r4") = flags;
                register u8 w240 asm("sb") = DISPLAY_WIDTH;
                register s32 sx_in asm("r2") = x;
                register s32 sx_tmp asm("r0") = sx_in << 16;
                register s32 sx asm("r5") = sx_tmp >> 16;
                register u8 one asm("sl") = 1;
                do {
                    if (pFlags[0] != 0) {
                        *pWin0H = w240;
                    } else {
                        s32 k = i;
                        k += 14;
                        asm("" : "+r"(k));
                        t = sx + gUnknown_080D5E84[k];
                        if (t >= DISPLAY_WIDTH) {
                            pFlags[0] = one;
                        }
                        *pWin0H = t;
                    }
                    pWin0H--;
                    if (pFlags[1] != 0) {
                        *pWin0H = w240;
                        pWin0H--;
                    } else {
                        register u16 v asm("r1") = gUnknown_080D5E84[i];
                        t = (s16)offset + (sx + v);
                        if (t >= DISPLAY_WIDTH) {
                            *pWin0H = w240;
                            pWin0H--;
                            pFlags[1] = one;
                        } else {
                            *pWin0H = t;
                            pWin0H--;
                        }
                    }
                    if (i == 13) {
                        offset = -6;
                    }
                    y--;
                    i++;
                } while (y != 0);
                asm("" ::"r"(x));
            }
            pWin0H[1] = 0;
            break;
      }
    asm("" ::"r"(offset));
#else
    u8 flags[2];
    s32 y;
    s32 i;
    s32 offset;
    s32 a, b;
    s16 top;
    s16 bottom = 0;
    u8 index;
    u8 shape;

    sub_80870E4(0);
    gHBlankCopySize = sizeof(winreg_t);
    gHBlankCopyTarget = (void *)&REG_WIN0H;
    gFlags |= FLAGS_EXECUTE_HBLANK_COPY;

    if (screenX < 0 || screenX >= DISPLAY_WIDTH) {
        return;
    }
    if (screenY >= DISPLAY_HEIGHT) {
        return;
    }
    if (screenY < 0) {
        return;
    }

    index = unkCE >> 5;
    shape = gUnknown_080D5D30[index];
    if (3 & shape) {
        gHBlankCopySize = sizeof(winreg_t);
        gHBlankCopyTarget = (void *)&REG_WIN0H;
    }

    switch (shape) {
        case 0:
            top = MAX(0, screenY - 8);
            bottom = MIN((s32)DISPLAY_HEIGHT, screenY + 8);
            sa2__sub_8007A08(0, screenX, top, DISPLAY_WIDTH, bottom);
            break;

        case 1: {
            s32 sx = screenX + 3;
            y = screenY - 7;
            flags[0] = flags[1] = 0;
            i = 0;
            offset = 0;
            for (; y < (s32)DISPLAY_HEIGHT; y++, i++) {
                s32 right, left;
                if (flags[0] != 0) {
                    right = DISPLAY_WIDTH;
                } else {
                    right = sx + GetLaserTable5E84(i + 14);
                    if (right >= (s32)DISPLAY_WIDTH) {
                        flags[0] = 1;
                    }
                }
                if (flags[1] != 0) {
                    left = DISPLAY_WIDTH;
                } else {
                    s32 t = sx + GetLaserTable5E84(i);
                    if (t >= (s32)DISPLAY_WIDTH) {
                        left = DISPLAY_WIDTH;
                        flags[1] = 1;
                    } else {
                        left = t + offset;
                    }
                }
                WriteLaserRow(y, left, right);
                if (i == 13) {
                    offset = -6;
                }
            }
            break;
        }

        case 2:
            a = screenX + 6;
            b = a;
            y = screenY - 6;
            flags[0] = flags[1] = 0;
            i = 0;
            for (; y < (s32)DISPLAY_HEIGHT; y++) {
                WriteLaserRow(y, b, a);
                if (a < (s32)DISPLAY_WIDTH) {
                    a++;
                }
                if (flags[0] != 0) {
                    if (b < (s32)DISPLAY_WIDTH) {
                        b++;
                    }
                } else {
                    b--;
                    i++;
                    if (i > 10) {
                        flags[0] = 1;
                    }
                }
            }
            break;

        case 3: {
            s32 sx = screenX + 7;
            y = screenY - 3;
            flags[0] = flags[1] = 0;
            i = 0;
            offset = 0;
            for (; y < (s32)DISPLAY_HEIGHT; y++, i++) {
                s32 right, left;
                if (flags[0] != 0) {
                    right = DISPLAY_WIDTH;
                } else {
                    right = sx + GetLaserTable5FC4(i + 7);
                    if (right >= (s32)DISPLAY_WIDTH) {
                        flags[0] = 1;
                    }
                }
                if (flags[1] != 0) {
                    left = DISPLAY_WIDTH;
                } else {
                    s32 t = sx + GetLaserTable5FC4(i);
                    if (t >= (s32)DISPLAY_WIDTH) {
                        left = DISPLAY_WIDTH;
                        flags[1] = 1;
                    } else {
                        left = t + offset;
                    }
                }
                WriteLaserRow(y, left, right);
                if (i == 6) {
                    offset = -14;
                }
            }
            break;
        }

        case 4:
            top = MAX(0, screenY);
            sa2__sub_8007A08(0, screenX - 8, top, screenX + 8, DISPLAY_HEIGHT);
            break;

        case 5: {
            s32 xs = screenX - 7;
            y = screenY - 3;
            flags[0] = flags[1] = 0;
            i = 0;
            offset = 0;
            for (; y < (s32)DISPLAY_HEIGHT; y++, i++) {
                s32 right, left;
                if (flags[1] != 0) {
                    right = 0;
                } else {
                    s32 t = offset + (xs - GetLaserTable5FC4(i));
                    if (t < 0) {
                        right = 0;
                        flags[1] = 1;
                    } else {
                        right = t;
                    }
                }
                if (flags[0] != 0) {
                    left = 0;
                } else {
                    s32 t = xs - GetLaserTable5FC4(i + 7);
                    if (t < 0) {
                        left = 0;
                        flags[0] = 1;
                    } else {
                        left = t;
                    }
                }
                WriteLaserRow(y, left, right);
                if (i == 6) {
                    offset = 14;
                }
            }
            break;
        }

        case 6:
            b = screenX - 6;
            a = b;
            y = screenY - 6;
            flags[0] = flags[1] = 0;
            i = 0;
            for (; y < (s32)DISPLAY_HEIGHT; y++) {
                WriteLaserRow(y, b, a);
                if (b > 0) {
                    b--;
                }
                if (flags[1] != 0) {
                    if (a > 0) {
                        a--;
                    }
                } else {
                    a++;
                    i++;
                    if (i > 10) {
                        flags[1] = 1;
                    }
                }
            }
            break;

        case 7: {
            s32 xs = screenX - 3;
            y = screenY - 7;
            flags[0] = flags[1] = 0;
            i = 0;
            offset = 0;
            for (; y < (s32)DISPLAY_HEIGHT; y++, i++) {
                s32 right, left;
                if (flags[1] != 0) {
                    right = 0;
                } else {
                    s32 t = offset + (xs - GetLaserTable5E84(i));
                    if (t < 0) {
                        right = 0;
                        flags[1] = 1;
                    } else {
                        right = t;
                    }
                }
                if (flags[0] != 0) {
                    left = 0;
                } else {
                    s32 t = xs - GetLaserTable5E84(i + 14);
                    if (t < 0) {
                        left = 0;
                        flags[0] = 1;
                    } else {
                        left = t;
                    }
                }
                WriteLaserRow(y, left, right);
                if (i == 13) {
                    offset = 6;
                }
            }
            break;
        }

        case 8:
            top = MAX(0, screenY - 8);
            bottom = MIN((s32)DISPLAY_HEIGHT, screenY + 8);
            sa2__sub_8007A08(0, 0, top, screenX, bottom);
            break;

        case 9: {
            s32 xs = screenX - 3;
            y = screenY + 7;
            if (y >= 0 && y < (s32)DISPLAY_HEIGHT) {
                WINDOW_INCREMENT(gBgOffsetsHBlankPrimary, y)[1] = (int_vcount)CLAMP(xs, 0, (s32)DISPLAY_WIDTH);
            }
            flags[0] = flags[1] = 0;
            i = 0;
            offset = 0;
            for (; y > 0; y--, i++) {
                s32 right, left;
                if (flags[1] != 0) {
                    right = 0;
                } else {
                    s32 t = offset + (xs - GetLaserTable5E84(i));
                    if (t < 0) {
                        right = 0;
                        flags[1] = 1;
                    } else {
                        right = t;
                    }
                }
                if (flags[0] != 0) {
                    left = 0;
                } else {
                    s32 t = xs - GetLaserTable5E84(i + 14);
                    if (t < 0) {
                        left = 0;
                        flags[0] = 1;
                    } else {
                        left = t;
                    }
                }
                if (y < (s32)DISPLAY_HEIGHT) {
                    WINDOW_INCREMENT(gBgOffsetsHBlankPrimary, y)[0] = (int_vcount)CLAMP(right, 0, (s32)DISPLAY_WIDTH);
                }
                if (y - 1 < (s32)DISPLAY_HEIGHT) {
                    WINDOW_INCREMENT(gBgOffsetsHBlankPrimary, y - 1)[1] = (int_vcount)CLAMP(left, 0, (s32)DISPLAY_WIDTH);
                }
                if (i == 13) {
                    offset = 6;
                }
            }
            WINDOW_INCREMENT(gBgOffsetsHBlankPrimary, 0)[1] = 0;
            break;
        }

        case 10:
            b = screenX - 6;
            a = b;
            y = screenY + 6;
            if (y >= 0 && y < (s32)DISPLAY_HEIGHT) {
                WINDOW_INCREMENT(gBgOffsetsHBlankPrimary, y)[1] = (int_vcount)CLAMP(b, 0, (s32)DISPLAY_WIDTH);
            }
            flags[0] = flags[1] = 0;
            i = 0;
            for (; y > 0; y--) {
                if (y < (s32)DISPLAY_HEIGHT) {
                    WINDOW_INCREMENT(gBgOffsetsHBlankPrimary, y)[0] = (int_vcount)CLAMP(a, 0, (s32)DISPLAY_WIDTH);
                }
                if (y - 1 < (s32)DISPLAY_HEIGHT) {
                    WINDOW_INCREMENT(gBgOffsetsHBlankPrimary, y - 1)[1] = (int_vcount)CLAMP(b, 0, (s32)DISPLAY_WIDTH);
                }
                if (b > 0) {
                    b--;
                }
                if (flags[1] != 0) {
                    if (a > 0) {
                        a--;
                    }
                } else {
                    a++;
                    i++;
                    if (i > 10) {
                        flags[1] = 1;
                    }
                }
            }
            WINDOW_INCREMENT(gBgOffsetsHBlankPrimary, 0)[1] = 0;
            break;

        case 11: {
            s32 xs = screenX - 7;
            y = screenY + 3;
            if (y >= 0 && y < (s32)DISPLAY_HEIGHT) {
                WINDOW_INCREMENT(gBgOffsetsHBlankPrimary, y)[1] = (int_vcount)CLAMP(xs, 0, (s32)DISPLAY_WIDTH);
            }
            flags[0] = flags[1] = 0;
            i = 0;
            offset = 0;
            for (; y > 0; y--, i++) {
                s32 right, left;
                if (flags[1] != 0) {
                    right = 0;
                } else {
                    s32 t = offset + (xs - GetLaserTable5FC4(i));
                    if (t < 0) {
                        right = 0;
                        flags[1] = 1;
                    } else {
                        right = t;
                    }
                }
                if (flags[0] != 0) {
                    left = 0;
                } else {
                    s32 t = xs - GetLaserTable5FC4(i + 7);
                    if (t < 0) {
                        left = 0;
                        flags[0] = 1;
                    } else {
                        left = t;
                    }
                }
                if (y < (s32)DISPLAY_HEIGHT) {
                    WINDOW_INCREMENT(gBgOffsetsHBlankPrimary, y)[0] = (int_vcount)CLAMP(right, 0, (s32)DISPLAY_WIDTH);
                }
                if (y - 1 < (s32)DISPLAY_HEIGHT) {
                    WINDOW_INCREMENT(gBgOffsetsHBlankPrimary, y - 1)[1] = (int_vcount)CLAMP(left, 0, (s32)DISPLAY_WIDTH);
                }
                if (i == 6) {
                    offset = 14;
                }
            }
            WINDOW_INCREMENT(gBgOffsetsHBlankPrimary, 0)[1] = 0;
            break;
        }

        case 12:
            sa2__sub_8007A08(0, screenX - 8, 0, screenX + 8, screenY);
            break;

        case 13: {
            s32 sx = screenX + 7;
            y = screenY + 3;
            if (y >= 0 && y < (s32)DISPLAY_HEIGHT) {
                WINDOW_INCREMENT(gBgOffsetsHBlankPrimary, y)[1] = (int_vcount)CLAMP(sx, 0, (s32)DISPLAY_WIDTH);
            }
            flags[0] = flags[1] = 0;
            i = 0;
            offset = 0;
            for (; y > 0; y--, i++) {
                s32 right, left;
                if (flags[0] != 0) {
                    right = DISPLAY_WIDTH;
                } else {
                    right = sx + GetLaserTable5FC4(i + 7);
                    if (right >= (s32)DISPLAY_WIDTH) {
                        flags[0] = 1;
                    }
                }
                if (flags[1] != 0) {
                    left = DISPLAY_WIDTH;
                } else {
                    s32 t = offset + (sx + GetLaserTable5FC4(i));
                    if (t >= (s32)DISPLAY_WIDTH) {
                        left = DISPLAY_WIDTH;
                        flags[1] = 1;
                    } else {
                        left = t;
                    }
                }
                if (y < (s32)DISPLAY_HEIGHT) {
                    WINDOW_INCREMENT(gBgOffsetsHBlankPrimary, y)[0] = (int_vcount)CLAMP(right, 0, (s32)DISPLAY_WIDTH);
                }
                if (y - 1 < (s32)DISPLAY_HEIGHT) {
                    WINDOW_INCREMENT(gBgOffsetsHBlankPrimary, y - 1)[1] = (int_vcount)CLAMP(left, 0, (s32)DISPLAY_WIDTH);
                }
                if (i == 6) {
                    offset = -14;
                }
            }
            WINDOW_INCREMENT(gBgOffsetsHBlankPrimary, 0)[1] = 0;
            break;
        }

        case 14:
            b = screenX + 6;
            a = b;
            y = screenY + 6;
            if (y >= 0 && y < (s32)DISPLAY_HEIGHT) {
                WINDOW_INCREMENT(gBgOffsetsHBlankPrimary, y)[1] = (int_vcount)CLAMP(b, 0, (s32)DISPLAY_WIDTH);
            }
            flags[0] = flags[1] = 0;
            i = 0;
            for (; y > 0; y--) {
                if (y < (s32)DISPLAY_HEIGHT) {
                    WINDOW_INCREMENT(gBgOffsetsHBlankPrimary, y)[0] = (int_vcount)CLAMP(a, 0, (s32)DISPLAY_WIDTH);
                }
                if (y - 1 < (s32)DISPLAY_HEIGHT) {
                    WINDOW_INCREMENT(gBgOffsetsHBlankPrimary, y - 1)[1] = (int_vcount)CLAMP(b, 0, (s32)DISPLAY_WIDTH);
                }
                if (a < (s32)DISPLAY_WIDTH) {
                    a++;
                }
                if (flags[0] != 0) {
                    if (b < (s32)DISPLAY_WIDTH) {
                        b++;
                    }
                } else {
                    b--;
                    i++;
                    if (i > 10) {
                        flags[0] = 1;
                    }
                }
            }
            WINDOW_INCREMENT(gBgOffsetsHBlankPrimary, 0)[1] = 0;
            break;

        case 15: {
            s32 sx = screenX + 3;
            y = screenY + 7;
            if (y >= 0 && y < (s32)DISPLAY_HEIGHT) {
                WINDOW_INCREMENT(gBgOffsetsHBlankPrimary, y)[1] = (int_vcount)CLAMP(sx, 0, (s32)DISPLAY_WIDTH);
            }
            flags[0] = flags[1] = 0;
            i = 0;
            offset = 0;
            for (; y > 0; y--, i++) {
                s32 right, left;
                if (flags[0] != 0) {
                    right = DISPLAY_WIDTH;
                } else {
                    right = sx + GetLaserTable5E84(i + 14);
                    if (right >= (s32)DISPLAY_WIDTH) {
                        flags[0] = 1;
                    }
                }
                if (flags[1] != 0) {
                    left = DISPLAY_WIDTH;
                } else {
                    s32 t = offset + (sx + GetLaserTable5E84(i));
                    if (t >= (s32)DISPLAY_WIDTH) {
                        left = DISPLAY_WIDTH;
                        flags[1] = 1;
                    } else {
                        left = t;
                    }
                }
                if (y < (s32)DISPLAY_HEIGHT) {
                    WINDOW_INCREMENT(gBgOffsetsHBlankPrimary, y)[0] = (int_vcount)CLAMP(right, 0, (s32)DISPLAY_WIDTH);
                }
                if (y - 1 < (s32)DISPLAY_HEIGHT) {
                    WINDOW_INCREMENT(gBgOffsetsHBlankPrimary, y - 1)[1] = (int_vcount)CLAMP(left, 0, (s32)DISPLAY_WIDTH);
                }
                if (i == 13) {
                    offset = -6;
                }
            }
            WINDOW_INCREMENT(gBgOffsetsHBlankPrimary, 0)[1] = 0;
            break;
        }
    }
#endif
}

void sub_878_80862D8(UltimateGemerl *boss)
{
    u8 param1;

    if (boss->lives == 0) {
        return;
    }

    if (!(boss->players[PLAYER_1]->moveState & 0x100) && !(boss->players[PLAYER_2]->moveState & 0x100)) {
        Player *p = boss->players[PLAYER_1];
        if (!(2 & p->unk14C.arr_u8[0])
            && ((param1 = sub_878_80863FC(boss, p)) || (param1 = sub_878_80865B0(boss, p)) || (param1 = sub_80871CC(boss, p))
                || (param1 = sub_878_8086774(boss, p)))) {
            sub_801038C(p, param1);
        }

        p = boss->players[PLAYER_2];
#if PORTABLE
        if (boss->eggmanUnk148.b.unk8 != 0) {
#else
        if (boss->unk70 != 0) {
#endif
            if ((param1 = sub_878_80865B0(boss, p)) || (param1 = sub_80871CC(boss, p)) || (param1 = sub_878_8086774(boss, p))) {
                sub_8010C58(p);
            }
        } else if ((CURRENT_GAME_MODE == GAME_MODE_MP_STORY_COOP) && !(2 & p->unk14C.arr_u8[0])
                   && ((param1 = sub_878_80863FC(boss, p)) || (param1 = sub_878_80865B0(boss, p)) || (param1 = sub_80871CC(boss, p))
                       || (param1 = sub_878_8086774(boss, p)))) {
            sub_801038C(p, param1);
        }
    }
}

// TODO: Fake-match!
u8 sub_878_80863FC(UltimateGemerl *boss, Player *player)
{
    s32 temp_r1;
    s32 temp_r2;
    s32 var_r3;
    s16 temp_r4;
    s16 temp_r5;
    s16 temp_r6_2;
#ifndef NON_MATCHING
    register s32 temp_r1_4 asm("r1");
    register s32 temp_r8 asm("r8");
#else
    s32 temp_r1_4;
    s32 temp_r8;
#endif
    u8 var_sb = 0;
    PlayerSpriteInfo *psi = player->spriteInfoBody;
    Sprite *sprPlayer = (Sprite *)&psi->s;

    if ((player->moveState & 0x100) || (sprPlayer->hitboxes[0].index == -1)) {
        return 0U;
    }
    if (1 & boss->unk34) {
        s32 twelve;
        temp_r5 = (I(player->qWorldX) + (u16)gCamera.unk6A) + 4 - I(boss->strc10C[boss->unkE3].qWorldX);
        temp_r4 = I(player->qWorldY) - I(boss->strc10C[boss->unkE3].qWorldY);
        temp_r6_2 = (u16)sa2__sub_8004418(temp_r4, temp_r5);
        temp_r8 = gUnknown_080D5D30[boss->unkCE >> 5];
        temp_r1_4 = temp_r8 << 6;
        temp_r8 = temp_r1_4;
        temp_r1_4 = SQUARE(temp_r5);
        temp_r1_4 += SQUARE(temp_r4);
        twelve = 12; // Without this, it does an unsigned div, which is non-matching
        temp_r1 = ((signed)Sqrt(temp_r1_4)) / twelve;
        temp_r1 = 32 - (temp_r1);
        var_r3 = temp_r8;
        temp_r2 = var_r3 - temp_r6_2;
        if (temp_r2 >= 0) {
            if (temp_r2 <= temp_r1) {
                goto blk;
            }
        } else if ((s32)(temp_r6_2 - var_r3) <= temp_r1) {
        blk:
            var_sb = 2;
        }
    } else if (boss->unk34 & 2) {
        s32 screenX = ((I(player->qWorldX) + gCamera.unk6A) - gCamera.x);
        s32 screenY = (I(player->qWorldY) - gCamera.y);

        if (HB_COLLISION(boss->unk48, boss->unk4C, boss->unk3C, screenX, screenY, sprPlayer->hitboxes[0].b)) {
            var_sb = 1;
        }
    }
    return var_sb;
}

u8 sub_878_80865B0(UltimateGemerl *boss, Player *player)
{
    u8 isColliding = 0;
    Sprite *sprBoss = &boss->spr38C;
    PlayerSpriteInfo *psi = player->spriteInfoBody;
    Sprite *sprPlayer = (Sprite *)&psi->s;

    if ((player->moveState & 0x100) || (sprBoss->hitboxes[0].index == -1)) {
        return 0U;
    }

    if (sprPlayer->hitboxes[0].index != -1) {
        if (HB_COLLISION(I(boss->qUnk9C), I(boss->qUnkA0), sprBoss->hitboxes[0].b, I(player->qWorldX) + gCamera.unk6A, I(player->qWorldY),
                         sprPlayer->hitboxes[0].b)) {
            isColliding = 1;
        }
    } else if (sprPlayer->hitboxes[1].index != -1) {
        if (HB_COLLISION(I(boss->qUnk9C), I(boss->qUnkA0), sprBoss->hitboxes[0].b, I(player->qWorldX) + gCamera.unk6A, I(player->qWorldY),
                         sprPlayer->hitboxes[1].b)) {
            isColliding = 1;
        }
    }

    return isColliding;
}

u8 sub_878_8086774(UltimateGemerl *boss, Player *player)
{
    u8 var_r8 = 0;
    u8 var_r4;
    u8 var_r5;

    for (var_r5 = 0; var_r5 < ARRAY_COUNT(boss->spr454); var_r5++) {
        for (var_r4 = 0; var_r4 < ARRAY_COUNT(boss->spr454[var_r5]); var_r4++) {
            if (sub_8010184(&boss->spr454[var_r5][var_r4], I(boss->strc16C[var_r5][var_r4].qWorldX),
                            I(boss->strc16C[var_r5][var_r4].qWorldY), 0, player)
                == 1) {
                var_r8 = 1;
                var_r5 = ARRAY_COUNT(boss->spr454);
                var_r4 = ARRAY_COUNT(boss->spr454[0]);
            }
        }
    }

    return var_r8;
}

bool8 sub_878_80867FC(UltimateGemerl *boss, u8 arg1)
{
    bool8 result = 0;
    Hitbox rec;
    PlayerSpriteInfo *sprPartner;
    PlayerSpriteInfo *temp_r3_3;
    s32 temp_r1_2;
    s32 temp_r2_2;
    s32 temp_sb;
    Sprite *s;
    Player *player = boss->players[0];
    Player *partner = boss->players[1];

    rec.b.left = -8;
    rec.b.top = -8;
    rec.b.right = +8;
    rec.b.bottom = +8;

    temp_r1_2 = CLAMP_SIN_PERIOD(boss->rotation + 0x200);
    temp_r2_2 = COS(temp_r1_2) / 2;
    temp_sb = SIN(temp_r1_2) / 2;
    temp_r2_2 += boss->qUnk9C;
    temp_sb += boss->qUnkA0;
    switch (arg1) {
        case 0:
    #if PORTABLE
        if (boss->eggmanUnk148.b.unk8 != 0) {
#else
        if (boss->unk70 != 0) {
#endif
                sprPartner = partner->spriteInfoBody;
                s = (Sprite *)&sprPartner->s;

                if (HB_COLLISION(I(temp_r2_2), I(temp_sb), rec.b, I(partner->qWorldX) + gCamera.unk6A, I(partner->qWorldY),
                                 s->hitboxes[1].b)) {
                    sub_8010C58(partner);
                    result = 1;
                }
            }
            break;
        case 1:
            temp_r3_3 = player->spriteInfoBody;
            s = (Sprite *)&temp_r3_3->s;
            if (s->hitboxes[1].index != -1) {
                if (HB_COLLISION(I(temp_r2_2), I(temp_sb), rec.b, I(player->qWorldX) + gCamera.unk6A, I(player->qWorldY),
                                 s->hitboxes[1].b)) {
                    sub_8010C88(player);
                    result = 1;
                }
            }
            break;
    }

    return result;
}

void TaskDestructor_50_80870AC(Task *t);
void ExtraBoss_CreateMissile(UltimateGemerl *boss, u8 arg1)
{
    s32 temp_r1_2;
    s32 var_r0;
    UltimateGemerlMissile *missile;
    u8 temp_r4;
    void *temp_r5;
    SpriteTransform *tf;
    Sprite *s;

    if (boss->unk4 == 0) {
        return;
    }
    missile = TASK_DATA(TaskCreate(Task_Missile_8086B94, sizeof(UltimateGemerlMissile), 0x2100U, 0U, TaskDestructor_50_80870AC));
    missile->boss = boss;
    missile->unk16 = arg1;
    if (PseudoRandom32() & 1) {
        missile->unkC = 0x200;
    } else {
        missile->unkC = 0x100;
    }
    if (missile->unk16 == 2) {
        missile->unk8 = (s32)boss->strc10C[1].qWorldY;
        missile->rotation = 0U;
        boss->unk1[2] = 1;
    } else {
        missile->unkC = (s32)(0 - missile->unkC);
        missile->unk8 = (s32)boss->strc10C[2].qWorldY;
        missile->rotation = 0U;
        boss->unk1[1] = 1;
    }
    missile->qWorldX = boss->strc10C[arg1].qWorldX;
    missile->qWorldY = boss->strc10C[arg1].qWorldY;
    missile->unk10 = 1;
    missile->unk12 = 0;
    m4aSongNumStart(SE_MINECART_DESTROYED);
    s = &missile->spr18;
    tf = &missile->tf40;
    s->anim = ANIM_BOSS_EXTRA_MISSILE;
    s->variant = 0;
    s->oamFlags = SPRITE_OAM_ORDER(11);
    s->animCursor = 0;
    s->qAnimDelay = 0;
    s->prevVariant = -1;
    s->animSpeed = 0x10;
    s->palId = 0;
    s->hitboxes[0].index = -1;
    s->frameFlags = 0x1000;
    if (missile->unk16 == 2) {
        s->tiles = boss->vram1C;
#ifndef NON_MATCHING
        asm("" : "=r"(s));
#endif
        s->frameFlags |= 0x800;
    } else {
        s->tiles = boss->vram20;
    }
    s->x = I(missile->qWorldX) - gCamera.x;
    s->y = I(missile->qWorldY) - gCamera.y;
    tf->rotation = missile->rotation;
    tf->x = s->x;
    tf->y = s->y;
    tf->qScaleX = Q(1);
    tf->qScaleY = Q(1);
}

void Task_Missile_8086B94(void)
{
    UltimateGemerlMissile *missile = TASK_DATA(gCurTask);
    Player *temp_r5;
    Player *temp_r5_2;
    s32 temp_r1;
    s32 temp_r2;
    s32 var_sb;
    u16 temp_r0_2;
    UltimateGemerl *boss = missile->boss;
    Sprite *s = &missile->spr18;
    SpriteTransform *tf = &missile->tf40;
    var_sb = 0;
    if ((boss->lives == 0) && (missile->unk12 == 0)) {
        missile->unk12 = 0x64;
    }
    switch (missile->unk12) { /* irregular */
        case 0x0:
            temp_r1 = missile->qWorldY + missile->unkC;
            missile->qWorldY = temp_r1;
            if (missile->unk16 == 2) {
                if (temp_r1 >= (s32)missile->unk8) {
                    missile->unk12 = 100;
                }
            } else if (temp_r1 <= (s32)missile->unk8) {
                missile->unk12 = 100;
            }
            break;
        case 100:
            s->anim = ANIM_BOSS_EXTRA_MISSILE_EXPLOSION;
            s->variant = 0;
            m4aSongNumStart(SE_CAPSULE_DESTROY);
            missile->unk10 = 0x15;
            missile->unk12 = 110;
            break;
        case 110:
            if (--missile->unk10 == 0) {
                var_sb = 1;
            }
            break;
    }
    temp_r2 = missile->qWorldX + (gCamera.unk6A << 8) + 0x400;
    missile->qWorldX = temp_r2;
    temp_r5 = boss->players[0];
    if (!(temp_r5->moveState & 0x100)) {
        if (sub_8010184(s, temp_r2 >> 8, (s32)missile->qWorldY >> 8, 0, temp_r5) != 0) {
            sub_801038C(temp_r5, 1);
        } else if (sub_8010288(s, I(missile->qWorldX), I(missile->qWorldY), 0, temp_r5) != 0) {
            if (missile->unk12 == 0) {
                missile->unk12 = 0x64;
            }
            sub_8010C88(temp_r5);
        }
    }
    temp_r5_2 = boss->players[1];
    if ((CURRENT_GAME_MODE == GAME_MODE_MP_STORY_COOP) && !(temp_r5_2->moveState & 0x100)
        && (sub_8010184(s, I(missile->qWorldX), I(missile->qWorldY), 0, temp_r5_2) != 0)) {
#if PORTABLE
        if (boss->eggmanUnk148.b.unk8 != 0) {
#else
        if (boss->unk70 != 0) {
#endif
            if (missile->unk12 == 0) {
                missile->unk12 = 0x64;
            }
            sub_8010C58(temp_r5_2);
        } else {
            sub_801038C(temp_r5_2, 1);
        }
    }
    if (var_sb != 0) {
        if (missile->unk16 == 2) {
            boss->unk1[2] = 0;
        } else {
            boss->unk1[1] = 0;
        }
        TaskDestroy(gCurTask);
        return;
    }
    s->x = I(missile->qWorldX) - gCamera.x;
    s->y = I(missile->qWorldY) - gCamera.y;
    tf->rotation = missile->rotation;
    tf->x = s->x;
    tf->y = s->y;
    UpdateSpriteAnimation(s);
    DisplaySprite(s);
}

void BossExtra_CreateExplosion(s16 arg0, s16 arg1, s16 arg2, u16 arg3, u8 arg4, u8 *vram)
{
    UltimateGemerlExplosion *expl
        = TASK_DATA(TaskCreate(Task_38_8086E58, sizeof(UltimateGemerlExplosion), 0x2100U, 0U, TaskDestructor_38_8087234));
    Sprite *s = &expl->s;

    expl->unkE = (u8)arg4;
    expl->unkC = 0;
    expl->unk8 = ((COS(arg3 & 0x3FF) * arg2) >> 0xE);
    expl->unkA = ((SIN(arg3 & 0x3FF) * arg2) >> 0xE);
    s->tiles = vram;
    s->anim = ANIM_EXPLOSION_1273;
    s->variant = 0;
    s->oamFlags = 0x200;
    s->animCursor = 0;
    s->qAnimDelay = 0;
    s->prevVariant = -1;
    s->animSpeed = 0x10;
    s->palId = 0;
    s->hitboxes[0].index = -1;
    s->frameFlags = 0x1000;
    expl->qWorldX = (s32)((s32)(arg0 << 0x10) >> 8);
    expl->qWorldY = (s32)((s32)(arg1 << 0x10) >> 8);
}

void Task_38_8086E58(void)
{
    UltimateGemerlExplosion *expl = TASK_DATA(gCurTask);
    Sprite *s = &expl->s;

    if (--expl->unkE == 0) {
        TaskDestroy(gCurTask);
        return;
    }

    expl->qWorldX += Q(gCamera.unk6A);
    expl->qWorldX += expl->unk8;
    expl->unkA += expl->unkC;
    expl->qWorldY += expl->unkA;
    s->x = I(expl->qWorldX) - gCamera.x;
    s->y = I(expl->qWorldY) - gCamera.y;
    UpdateSpriteAnimation(s);
    DisplaySprite(s);
}

void TaskDestructor_878_8086ED8(Task *t)
{
    void *temp_r0;
    void *temp_r0_2;
    UltimateGemerl *boss = TASK_DATA(t);

    if (boss->spr38C.tiles != NULL) {
        VramFree(boss->spr38C.tiles);
    }
    if (boss->spr454[0][0].tiles != NULL) {
        VramFree(boss->spr454[0][0].tiles);
    }
}

void Task_878_8086F08(void)
{
    UltimateGemerl *boss = TASK_DATA(gCurTask);
    m4aSongNumStart(0x23FU);
    sub_878_808211C(boss);
    sub_878_8082388(boss);
    sub_878_8082794(boss);
    gCurTask->main = Task_878_8086F48;
}

void sub_878_8087174(UltimateGemerl *boss);
void Task_878_8086F48(void)
{
    UltimateGemerl *boss = TASK_DATA(gCurTask);
    sub_878_8087174(boss);
    sub_878_808211C(boss);
    gUnknown_08E2ED50[boss->unk1[0]](boss);
    sub_878_80862D8(boss);
    sub_878_8084EB4(boss);
    sub_878_8082428(boss);
    sub_878_8082388(boss);
    sub_878_8082794(boss);
    sub_878_8081EFC(boss);
}

void Task_878_8086FA4(void)
{
    UltimateGemerl *boss = TASK_DATA(gCurTask);
    sub_878_808211C(boss);
    gUnknown_08E2ED50[boss->unk1[0]](boss);
    sub_878_8082388(boss);
    sub_878_8082D08(boss);
}

void Task_878_CallDestroy(void) { TaskDestroy(gCurTask); }

void sub_8086FF8(UltimateGemerl *boss, u8 param1)
{
    boss->unkED = param1;
    switch (boss->unkED) { /* irregular */
        case 7:
            boss->qUnkB0 = 0x7800;
            boss->qUnkB4 = 0;
            break;
        case 8:
            boss->unkA4 = -0x200;
            boss->unkA8 = -0x100;
            break;
    }
}

void sub_8087038(UltimateGemerl *boss, s8 arg1) { boss->unkEF = arg1; }

void sub_8087040(void) { }

void sub_8087044(UltimateGemerl *boss, u8 param1)
{
    Sprite *s = &boss->spr814;
    s->anim = gAnimPatternBossExtraElectricSpark[param1][0];
    s->variant = gAnimPatternBossExtraElectricSpark[param1][1];
    s->prevVariant = 0xFF;
}

void sub_808706C(UltimateGemerl *boss, u8 param1)
{
    Sprite *temp_r0;
    u8 var_r2;

    var_r2 = 0;
    do {
        temp_r0 = &boss->spr3B4[var_r2];
        if (param1 == 0) {
            temp_r0->anim = ANIM_BOSS_EXTRA_CLAW;
            temp_r0->variant = 1;
        } else {
            temp_r0->anim = ANIM_BOSS_EXTRA_CLAW;
            temp_r0->variant = 0;
        }
        var_r2 += 1;
    } while ((u32)var_r2 <= 3U);
}

void TaskDestructor_50_80870AC(Task *t) { }

void sub_878_80870B0(UltimateGemerl *boss)
{
    u8 temp_r0;

    boss->unk1[0] = gUnknown_080D5D18[boss->unkA];
    if (++boss->unkA > 4U) {
        boss->unkA = 0;
    }
    boss->unk4 = 1;
    boss->unk8 = 0;
}

s32 sub_80870E0(void) { return 0; }

void sub_80870E4(winreg_t arg0)
{
    if (gBgOffsetsHBlankPrimary == gBgOffsetsBuffer) {
        DmaFill32(3, arg0, gBgOffsetsBuffer[0], sizeof(gBgOffsetsBuffer[0]));
    } else {
        DmaFill32(3, arg0, gBgOffsetsBuffer[1], sizeof(gBgOffsetsBuffer[0]));
    }
}

void sub_8087140(winreg_t arg0, int_vcount minY, int_vcount maxY)
{
    winreg_t *pWin0H = (winreg_t *)gBgOffsetsHBlankPrimary;
    if (maxY > DISPLAY_HEIGHT) {
        maxY = DISPLAY_HEIGHT;
    }
    pWin0H += minY;

    for (; minY < maxY; pWin0H += 1, minY += 1) {
        {
            *pWin0H = arg0;
        }
    }
}

void sub_878_8087174(UltimateGemerl *boss) { boss->unk34 = 0; }

void sub_808717C(UltimateGemerl *boss) { boss->unk34 |= 1; }

void sub_8087188(UltimateGemerl *boss, s16 arg1, s16 arg2, s16 arg3)
{
    s32 temp_r4;
    u16 temp_r3;

    temp_r3 = arg3;
    boss->unk34 = (s32)(boss->unk34 | 2);
    temp_r4 = (s32)(arg1 + ((u32)(arg1 << 0x10) >> 0x1F)) >> 1;
    boss->unk48 = temp_r4;
    boss->unk4C = (s32)arg2;
    boss->unk3C.left = 0 - temp_r4;
    boss->unk3C.top = 0 - temp_r3;
    boss->unk3C.right = (u8)temp_r4;
    boss->unk3C.bottom = (s8)temp_r3;
}

u8 sub_80871CC(UltimateGemerl *boss, Player *p)
{
    u8 var_r4;
    u8 var_r6;

    var_r6 = 0;
    for (var_r4 = 0; var_r4 < 4; var_r4++) {
        if (sub_8010184(&boss->spr3B4[var_r4], I(boss->strc10C[var_r4].qWorldX), I(boss->strc10C[var_r4].qWorldY), 0, p) == 1) {
            var_r6 = 1;
            break;
        }
    }
    return var_r6;
}

void TaskDestructor_38_8087234(Task *t) { }

void sub_8087238(void) { }
