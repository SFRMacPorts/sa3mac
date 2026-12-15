/*
 * Shared stage/entity helpers retained from enemy_unknown_code.c for external callers
 * (src/game/sa3/itembox.c, special_key.c, blue_red_button.c, and mod_enemies.c).
 * Legacy enemy-only collision helpers moved into src/platform/shared/mod_enemies.c.
 */

#include "global.h"
#include "core.h"
#include "trig.h"
#include "game/gTask_03001CFC.h" // gTask_03001CFC
#include "lib/m4a/m4a.h"
#include "game/enemy_unknown.h"
#include "game/sa3/stage/stage.h"
#include "game/shared/stage/camera.h"
#include "game/shared/stage/player.h"
#include "game/shared/stage/terrain_collision.h"
#include "game/interactables/bonus_game_enemies.h"
#include "constants/animations.h"
#include "constants/songs.h"

typedef struct EUC_Strc14 {
    /* 0x00 */ u8 unk0;
    /* 0x02 */ u16 regionX;
    /* 0x04 */ u16 regionY;
    /* 0x08 */ s32 qWorldX;
    /* 0x0C */ s32 qWorldY;
    /* 0x10 */ Player *p;
} EUC_Strc14;

typedef struct EUC_Strc40 {
    /* 0x00 */ u8 filler0[0x4];
    /* 0x04 */ u8 unk4;
    /* 0x05 */ u8 unk5;
    /* 0x06 */ u16 regionX;
    /* 0x08 */ u16 regionY;
    /* 0x0A */ s16 unkA;
    /* 0x0C */ s32 qWorldX;
    /* 0x10 */ s32 qWorldY;
    /* 0x14 */ Player *p;
    /* 0x18 */ Sprite s;
} EUC_Strc40;

static void Task_14_805C03C(void);
static void sub_805C138(EUC_Strc40 *arg0);
static void Task_40_805C198(void);
static void TaskDestructor_805C03C(struct Task *t);
bool32 sub_805CF90(s32 worldX, s32 worldY, s32 spriteX, s32 spriteY);
static AnimCmdResult sub_805D058(EUC_Strc40 *strc40);
static void TaskDestructor_805D09C(struct Task *t);

static inline void sub_805CF38__inline(s32 qWorldX, s32 qWorldY, u16 regionX, u16 regionY, Player *p)
{
    if (p != 0) {
        EUC_Strc14 *strc14 = TASK_DATA(TaskCreate(Task_14_805C03C, sizeof(EUC_Strc14), 0x4040U, 0U, TaskDestructor_805C03C));
        strc14->unk0 = 0;
        strc14->p = p;
        strc14->qWorldX = qWorldX;
        strc14->qWorldY = qWorldY;
        strc14->regionX = regionX;
        strc14->regionY = regionY;
    }
}

static void Task_14_805C03C(void)
{
    s32 temp_r0_4;
    s32 var_r2_2;
    Player *p;
    u8 i;
    s32 temp_r5 = 0;
    Strc_3001CFC *strc3001CFC = TASK_DATA(gTask_03001CFC);
    Strc_3001CFC_sub *strcSub = &strc3001CFC->unk28[0];
    EUC_Strc14 *strc14 = TASK_DATA(gCurTask);
    s32 someNum = 0x478;
    u8 var_ip = 0;

    for (i = 0; i < 32; i++, strcSub++) {
        if (strcSub->unkC != 0) {
            if (i == 0x1F) {
                var_ip = 0;
                break;
            }
        } else {
            var_ip = i;
            break;
        }
    }
    strc3001CFC->unk2B0 = ((strc14->p->moveState >> 16) & 0x1);
    p = strc14->p;

    if (p->layer > 1U) {
        strcSub->unkE = 1;
    } else {
        strcSub->unkE = p->layer;
    }

    strcSub->unkC = 0xB4U;
    strcSub->qWorldX = Q(TO_WORLD_POS_RAW(I(strc14->qWorldX), strc14->regionX));
    strcSub->qWorldY = Q(TO_WORLD_POS_RAW(I(strc14->qWorldY), strc14->regionY));

    if (someNum >= 0) {
        temp_r0_4 = I(someNum);
        if (temp_r0_4 > 5) {
            var_r2_2 = (-temp_r0_4) + 9;
        } else {
            var_r2_2 = temp_r0_4;
        }
        temp_r5 = COS((0xFF & someNum) * 4) >> var_r2_2;
        temp_r5 = temp_r5 - (temp_r5 >> 1);
    }

    strcSub->unk8 = 0;
    strcSub->unkA = temp_r5;
    if (strc14->p->moveState & 0x10000) {
        strcSub->unkA = -strcSub->unkA;
    }

    strcSub->unk10 = var_ip % 4u;
    TaskDestroy(gCurTask);
}

static void sub_805C138(EUC_Strc40 *arg0)
{
    Sprite *s = &arg0->s;
    s->anim = ANIM_ITEM_BOX_CLOUD_EFFECT;
    s->variant = 0;
    s->prevVariant = -1;
    s->x = I(arg0->qWorldX) - gCamera.x;
    s->y = I(arg0->qWorldY) - gCamera.y;
    s->oamFlags = SPRITE_OAM_ORDER(18);
    s->animCursor = 0;
    s->qAnimDelay = 0;
    s->animSpeed = SPRITE_ANIM_SPEED(1.0);
    s->frameFlags = 0;
    s->hitboxes[0].index = -1;
    UpdateSpriteAnimation(s);
}

static void Task_40_805C198(void)
{
    EUC_Strc40 *strc40 = TASK_DATA(gCurTask);
    s16 worldX = I(strc40->qWorldX);
    s16 worldY = I(strc40->qWorldY);
    s16 qWorldX = TO_WORLD_POS_RAW(worldX, strc40->regionX);
    s16 qWorldY = TO_WORLD_POS_RAW(worldY, strc40->regionY);

    if ((gStageData.act != 7) && (gStageData.act != 9) && (strc40->unk4 == 0 && strc40->unk5 == 0)) {
        u16 regionX = *((vu16 *)&strc40->regionX);
        u16 regionY = *((vu16 *)&strc40->regionY);

        if (strc40->p != NULL) {
            sub_805CF38__inline(strc40->qWorldX, strc40->qWorldY, regionX, regionY, strc40->p);
        }

        strc40->unk5 = 1;
    } else if ((gStageData.act == 9) && (strc40->unk4 == 0 && strc40->unk5 == 0)) {
        CreateBonusFlower(qWorldX, qWorldY, strc40->p->charFlags.character);
        strc40->unk5 = 1;
    }

    if (sub_805D058(strc40) == ACMD_RESULT__ENDED) {
        TaskDestroy(gCurTask);
    }
}

bool32 sub_805C510(Sprite *s)
{
    u16 absWidth0;
    u16 absHeight0;
    u16 absWidth1;
    u16 absHeight1;
    Cheese *cheese;
    bool32 result;
    Sprite2 *sprCheese;

    cheese = TASK_DATA(gStageData.taskCheese);
    sprCheese = &cheese->s;
    result = 0;
    if (!(CMS_2 & cheese->moveState)) {
        return FALSE;
    }

    absWidth0 = ABS(s->hitboxes[0].b.left - s->hitboxes[0].b.right);
    absHeight0 = ABS(s->hitboxes[0].b.top - s->hitboxes[0].b.bottom);
    absWidth1 = ABS(sprCheese->hitboxes[1].b.left - sprCheese->hitboxes[1].b.right);
    absHeight1 = ABS(sprCheese->hitboxes[1].b.top - sprCheese->hitboxes[1].b.bottom);

    if ((absWidth0 != 0) || (absHeight0 != 0)) {
        if (((s->x <= sprCheese->x && (s->x + absWidth0) >= sprCheese->x)
             || (s->x >= sprCheese->x && (sprCheese->x + absWidth1) >= s->x))
            && ((s->y <= sprCheese->y && (s->y + absHeight0) >= sprCheese->y)
                || (s->y >= sprCheese->y && (sprCheese->y + absHeight1) >= s->y))) {
            result = 1;
        }
    }
    return result;
}

Player *EUC_GetPlayer(u8 pid)
{
    Player *p = NULL;

    if (pid == PLAYER_1) {
        p = GET_SP_PLAYER_V0(pid);
    } else {
        p = GET_SP_PLAYER_V0(PLAYER_1);
        if (p->charFlags.someIndex == 1) {
            p = &gPlayers[p->charFlags.partnerIndex];
        }
    }
    return p;
}

void sub_805CD70(Vec2_32 *qVal, Vec2_32 *param1, u16 region[2], s8 *param3)
{
    s8 temp_r7 = 0;

    s32 worldX = I(qVal->x);
    s32 worldY = I(qVal->y);

    if (region != NULL) {
        worldX += TO_WORLD_POS_RAW(0, region[0]);
        worldY += TO_WORLD_POS_RAW(0, region[1]);
    }

    temp_r7 = sa2__sub_801F07C(worldY, worldX, 1, 8, NULL, sa2__sub_801EE64);
    if ((*param3 != 1) || (temp_r7 != -1) || ((s8)sa2__sub_801F07C(worldY - 1, worldX, 1, 8, NULL, sa2__sub_801EE64) != 1)) {
        *param3 = temp_r7;
        qVal->y += Q(temp_r7);

        if (param1 != NULL) {
            param1->y += Q(temp_r7);
        }
    }
}

void sub_805CE14(Vec2_32 *qVal, Vec2_32 *param1, u16 region[2], s8 *param3)
{
    s8 temp_r7 = 0;

    s32 worldX = I(qVal->x);
    s32 worldY = I(qVal->y);

    if (region != NULL) {
        worldX += TO_WORLD_POS_RAW(0, region[0]);
        worldY += TO_WORLD_POS_RAW(0, region[1]);
    }

    temp_r7 = sa2__sub_801F07C(worldY, worldX, 1, -8, NULL, sa2__sub_801EE64);
    if ((*param3 != 1) || (temp_r7 != -1) || ((s8)sa2__sub_801F07C(worldY + 1, worldX, 1, -8, NULL, sa2__sub_801EE64) != 1)) {
        *param3 = temp_r7;
        qVal->y -= Q(temp_r7);

        if (param1 != NULL) {
            param1->y -= Q(temp_r7);
        }
    }
}

void sub_805CEBC(s32 qWorldX, s32 qWorldY, u16 regionX, u16 regionY, u8 arg4, Player *p)
{
    EUC_Strc40 *strc = TASK_DATA(TaskCreate(Task_40_805C198, sizeof(EUC_Strc40), 0x4040U, 0U, TaskDestructor_805D09C));
    strc->unkA = 60;
    strc->qWorldX = qWorldX;
    strc->qWorldY = qWorldY;
    strc->regionX = regionX;
    strc->regionY = regionY;
    strc->p = p;
    strc->unk4 = arg4;
    strc->unk5 = 0;
    sub_805C138(strc);
    if (arg4 == 0) {
        m4aSongNumStart(SE_POOF);
    }
}

void sub_805CF38(s32 qWorldX, s32 qWorldY, u16 regionX, u16 regionY, Player *p)
{
    if (p != 0) {
        EUC_Strc14 *strc14 = TASK_DATA(TaskCreate(Task_14_805C03C, sizeof(EUC_Strc14), 0x4040U, 0U, TaskDestructor_805C03C));
        strc14->unk0 = 0;
        strc14->p = p;
        strc14->qWorldX = qWorldX;
        strc14->qWorldY = qWorldY;
        strc14->regionX = regionX;
        strc14->regionY = regionY;
    }
}

static void TaskDestructor_805C03C(Task *arg0) { }

bool32 sub_805CF90(s32 worldX, s32 worldY, s32 spriteX, s32 spriteY)
{
    worldX -= gCamera.x;
    worldY -= gCamera.y;

    // TODO: Cam-range macro
    if ((((u32)(worldX + (CAM_REGION_WIDTH / 2)) > (DISPLAY_WIDTH + 256)) || ((s32)(worldY + (CAM_REGION_WIDTH / 2)) < 0)
         || (worldY > (DISPLAY_HEIGHT + 128)))
        && (((u32)(spriteX + (CAM_REGION_WIDTH / 2)) > (DISPLAY_WIDTH + 256)) || ((s32)(spriteY + (CAM_REGION_WIDTH / 2)) < 0)
            || ((s32)spriteY > (DISPLAY_HEIGHT + 128)))) {
        return FALSE;
    }
    return TRUE;
}

static AnimCmdResult sub_805D058(EUC_Strc40 *strc40)
{
    Sprite *s;
    s32 acmdRes;

    s = &strc40->s;
    s->x = TO_WORLD_POS_RAW(I(strc40->qWorldX), strc40->regionX) - gCamera.x;
    s->y = TO_WORLD_POS_RAW(I(strc40->qWorldY), strc40->regionY) - gCamera.y;
    acmdRes = UpdateSpriteAnimation(s);
    DisplaySprite(s);
    return acmdRes;
}

static void TaskDestructor_805D09C(Task *t) { }
