/*
 * Minimal shared engine/physics helpers retained after retiring all C interactable
 * and itembox entity implementations to Lua ("vanilla is the first mod").
 */

#include "global.h"
#include "core.h"
#include "sprite.h"
#include "task.h"
#include "trig.h"
#include "multi_sio_stuff.h"

#include "game/game_over.h"
#include "game/shared/rings_manager.h"
#include "game/shared/stage/camera.h"
#include "game/shared/stage/player.h"
#include "game/shared/stage/player_callbacks.h"
#include "game/shared/stage/terrain_collision.h"
#include "game/sa3/stage/stage.h"

#include "game/interactables/bonus_game_enemies.h"
#include "game/interactables/bonus_game_ui.h"
#include "game/interactables/ice_launcher.h"
#include "game/interactables/ramp.h"

#include "constants/animations.h"
#include "constants/anim_sizes.h"
#include "constants/move_states.h"
#include "constants/songs.h"

#include "lauxlib.h"
#include "platform/shared/mod_objects.h"

/* ---------------- Spring physics tables (used by player.c) ---------------- */

const ALIGNED(4) u8 gUnknown_080CF468[] = { 120, 144, 168, 192, 216, 240, 255, 120 };

// NOTE: Mirrored along the x-axis,
//       because Camera coordinates are from top-left, not bottom-left
const s16 gQSpringDirectionNormals[10][2] = {
    { +Q(UNITVEC2_X(90)), -Q(UNITVEC2_Y(90)) },
    { +Q(UNITVEC2_X(270)), -Q(UNITVEC2_Y(270)) },
    { +Q(UNITVEC2_X(0)), -Q(UNITVEC2_Y(0)) },
    { +Q(UNITVEC2_X(180)), -Q(UNITVEC2_Y(180)) },
    { +Q(UNITVEC2_X(45)), -Q(UNITVEC2_Y(45)) },
    { +Q(UNITVEC2_X(315)), -Q(UNITVEC2_Y(315)) },
    { +Q(UNITVEC2_X(135)), -Q(UNITVEC2_Y(135)) },
    { +Q(UNITVEC2_X(225)), -Q(UNITVEC2_Y(225)) },
    { +Q(UNITVEC2_X(45)), -Q(UNITVEC2_Y(45)) },
    { +Q(UNITVEC2_X(135)), -Q(UNITVEC2_Y(135)) },
};

/* ---------------- Ramp facing helper (used by player.c & mod_lua_moves_player.c) ---------------- */

u8 sub_8031BAC(Player *p)
{
    if (!(p->moveState & MOVESTATE_COLLIDING_ENT) || (p->sprColliding == NULL) || (p->sprColliding->anim != ANIM_RAMP)
        || (p->sprColliding->variant > 1)) {
        return 0;
    } else if (p->charFlags.state0_subCount <= 1) {
        return 1;
    } else if (p->sprColliding->frameFlags & SPRITE_FLAG(X_FLIP, 1)) {
        if (p->qSpeedGround > 0) {
            return 1;
        } else {
            return 2;
        }
    } else {
        if (p->qSpeedGround >= 0) {
            return 2;
        } else {
            return 1;
        }
    }
}

/* ---------------- IceShiver particle (spawned by player.c after ice launcher) ---------------- */

typedef struct {
    /* 0x00 */ s32 qWorldX;
    /* 0x04 */ s32 qWorldY;
    /* 0x08 */ s16 unk8;
    /* 0x0A */ s16 unkA;
    /* 0x0C */ u16 unkC;
    /* 0x0E */ u8 unkE;
    /* 0x0F */ u8 unkF;
    /* 0x10 */ Sprite s;
} IceShiver;

static void Task_IceShiver(void)
{
    IceShiver *shiver = TASK_DATA(gCurTask);
    Sprite *s = &shiver->s;

    if (--shiver->unkE == 0) {
        TaskDestroy(gCurTask);
        return;
    }

    shiver->qWorldX += shiver->unk8;
    shiver->unkA += shiver->unkC;
    shiver->qWorldY += shiver->unkA;

    s->x = I(shiver->qWorldX) - gCamera.x;
    s->y = I(shiver->qWorldY) - gCamera.y;

    if (shiver->unkE & 0x1) {
        DisplaySprite(s);
    }
}

static void TaskDestructor_IceShiver(struct Task *t)
{
    (void)t;
}

void CreateIceShiver(s16 param0, s16 param1, s16 param2, u16 param3, u8 param4)
{
    struct Task *t = TaskCreate(Task_IceShiver, sizeof(IceShiver), 0x2100, 0, TaskDestructor_IceShiver);
    IceShiver *ice = TASK_DATA(t);
    Sprite *s = &ice->s;

    ice->unkE = param4;
    ice->unkC = 32;

    ice->unk8 = ((COS(param3 & ONE_CYCLE) * param2) >> 14);
    ice->unkA = ((SIN(param3 & ONE_CYCLE) * param2) >> 14);

    s->anim = ANIM_ICE_SHIVER;
    s->variant = 0;
    s->oamFlags = SPRITE_OAM_ORDER(8);
    s->animCursor = 0;
    s->qAnimDelay = 0;
    s->prevVariant = -1;
    s->animSpeed = SPRITE_ANIM_SPEED(1.0);
    s->hitboxes[0].index = HITBOX_STATE_INACTIVE;
    s->frameFlags = 0;

    ice->qWorldX = Q(param0);
    ice->qWorldY = Q(param1);
    UpdateSpriteAnimation(s);
}

/* ---------------- BonusFlower particle (spawned by enemy_unknown_code.c) ---------------- */

typedef struct {
    /* 0x00 */ Sprite s;
    /* 0x28 */ s32 qUnk28;
    /* 0x2C */ s32 qUnk2C;
    /* 0x30 */ s16 unk30;
    /* 0x32 */ s16 unk32;
    /* 0x34 */ u8 unk34;
} BonusFlower;

static void Task_BonusFlower_Settled(void)
{
    s32 res = 0;
    BonusFlower *flower = TASK_DATA(gCurTask);
    s8 r3;
    Sprite *s = &flower->s;

    if (flower->unk34 == 0) {
        SPRITE_FLAG_CLEAR(s, Y_FLIP);
        res = +sa2__sub_801F100(I(flower->qUnk2C), flower->unk30, 1, +8, sa2__sub_801EC3C);
    } else {
        SPRITE_FLAG_SET(s, Y_FLIP);
        res = -sa2__sub_801F100(I(flower->qUnk2C), flower->unk30, 1, -8, sa2__sub_801EC3C);
    }

    if (ABS(res) > 1) {
        flower->qUnk2C += Q(res);
        r3 = 0;
    } else {
        r3 = (s8)res;
    }

    s->x = flower->unk30 - gCamera.x;
    s->y = (I(flower->qUnk2C) - gCamera.y) + r3;
    UpdateSpriteAnimation(s);
    DisplaySprite(s);
}

static void Task_BonusFlower_Spawn(void)
{
    s32 r3 = 0;
    BonusFlower *flower = TASK_DATA(gCurTask);
    Sprite *s = &flower->s;
    s32 checkY;

    if (flower->unk34 == 0) {
        flower->qUnk28 += Q(0.1875);
        flower->qUnk2C += flower->qUnk28;
        SPRITE_FLAG_CLEAR(s, Y_FLIP);

        checkY = Q(flower->unk32 + 16);
        if (flower->qUnk2C >= checkY) {
            r3 = sa2__sub_801F100(I(flower->qUnk2C), flower->unk30, 1, +8, sa2__sub_801EC3C);
        }
    } else {
        flower->qUnk28 -= Q(0.1875);
        flower->qUnk2C += flower->qUnk28;
        SPRITE_FLAG_SET(s, Y_FLIP);

        checkY = Q(flower->unk32 - 16);
        if (flower->qUnk2C <= checkY) {
            r3 = sa2__sub_801F100(I(flower->qUnk2C), flower->unk30, 1, -8, sa2__sub_801EC3C);
        }
    }

    if (r3 < 0) {
        flower->qUnk2C += Q(r3 + 2);
        flower->qUnk28 = 0;
        s->variant = 1;
        s->prevVariant = -1;
        sub_8003DF0(SE_BONUS_DEFEATED_ENEMY);
        gCurTask->main = Task_BonusFlower_Settled;
    }

    s->x = flower->unk30 - gCamera.x;
    s->y = I(flower->qUnk2C) - gCamera.y;
    UpdateSpriteAnimation(s);
    DisplaySprite(s);
}

static void TaskDestructor_BonusFlower(struct Task *t)
{
    (void)t;
}

void CreateBonusFlower(s16 worldX, s16 worldY, s32 UNUSED character)
{
    struct Task *t = TaskCreate(Task_BonusFlower_Spawn, sizeof(BonusFlower), 0x2100, 0, TaskDestructor_BonusFlower);
    BonusFlower *flower = TASK_DATA(t);
    Player *p = &gPlayers[gStageData.playerIndex];

    flower->unk30 = worldX;
    flower->unk32 = worldY;
    flower->qUnk2C = Q(worldY);

    if (p->moveState & MOVESTATE_GRAVITY_SWITCHED) {
        flower->unk34 = 1;
        flower->qUnk28 = +Q(3);
    } else {
        flower->unk34 = 0;
        flower->qUnk28 = -Q(3);
    }
    sub_8003DF0(SE_POOF);

    flower->s.oamFlags = SPRITE_OAM_ORDER(22);
    flower->s.anim = ANIM_BONUS_UI_FLOWER;
    flower->s.variant = 0;
    flower->s.qAnimDelay = Q(0);
    flower->s.prevVariant = -1;
    flower->s.animSpeed = SPRITE_ANIM_SPEED(1.0);
    flower->s.x = I(flower->unk30);
    flower->s.y = I(flower->unk32);
    flower->s.frameFlags = SPRITE_FLAG(PRIORITY, 1);

    if (!(p->moveState & MOVESTATE_IGNORE_INPUT)) {
        gUnknown_03001D00++;
    }
}

/* ---------------- ItemBox_GiveItem (used by mod_lua_api_ext.c) ---------------- */

extern void AddLives(u16 count);
extern void sub_800ED50(Player *);
extern void sub_80179BC(Player *);
extern void sub_8017A58(Player *);
extern void sub_80267E8(void);
extern void sub_802773C(u16, u16);
extern void sub_8027768(u16, u16);
extern void sub_80277AC(u16, u16);
extern void sub_80277F0(u16, u16);
extern void sub_8027834(void);

static const u8 sItemBoxRingAmountTable[16] = {
    1, 5, 10, 30, 50,
    1, 5, 10, 30, 50,
    1, 5, 10, 30, 50,
    1,
};

void ItemBox_GiveItem(Player *p, u8 kind)
{
    Player *player;
    Player *partner;
    s16 var_r1_2;
    u8 pid;
    s16 var_r6;
    s16 rings;

    if ((p == NULL) || (p->moveState & MOVESTATE_DEAD)) {
        return;
    }

    switch (kind) {
        case 0:
            AddLives(1);
            if (CURRENT_GAME_MODE == GAME_MODE_MP_STORY_COOP) {
                sub_8027834();
            }
            break;
        case 6:
            p->unk13C &= ~0x20;
            p->unk13C |= 0x10;
            break;
        case 7:
            p->unk13C &= ~0x10;
            p->unk13C |= 0x20;
            break;
        case 5:
            p->framesInvincible = 0x4B0;
            p->unk13C |= 0x40;
            break;
        case 4:
            p->timerSpeedup = 0x4B0;
            p->timerSlowItem = 0;
            p->unk62 = 0;
            if (CURRENT_GAME_MODE == GAME_MODE_MP_MULTI_PACK) {
                for (var_r6 = 0; var_r6 < NUM_MULTI_PLAYER_CHARS; var_r6++) {
                    if (&gPlayers[var_r6] == p) {
                        break;
                    }
                }
                sub_80277AC(var_r6, 0);
            }
            break;
        case 2:
            AddRings(10);
            sub_8003DF0(SE_RING_OLD_2);
            break;
        case 15:
            gUnknown_03001060.unk8 = 0;
            gUnknown_03001060.unk9 = 0;
            sub_80267E8();
            player = &gPlayers[0];
            for (pid = 0; pid < 4; pid++) {
                player = &gPlayers[pid];
                if (&gPlayers[pid] == p) {
                    break;
                }
            }
            if (GetBit(gUnknown_03001060.unk9, (pid + 4))) {
                if (!(player->moveState & 0x01000000)) {
                    sub_800ED50(p);
                }
            }
            break;
        case 11:
            for (var_r6 = 0; var_r6 < 4; var_r6++) {
                if ((&gPlayers[var_r6] != p) && (var_r6 != p->charFlags.partnerIndex)) {
                    player = &gPlayers[var_r6];
                    player->unk62 = 600;
                    player->timerSlowItem = 0;
                    player->timerSpeedup = 0;
                    sub_80179BC(player);
                }
            }
            for (var_r6 = 0; var_r6 < 4; var_r6++) {
                if (&gPlayers[var_r6] == p) {
                    break;
                }
            }
            sub_80277F0(var_r6, 0);
            break;
        case 12:
            p->unk62 = 600;
            p->timerSlowItem = 0;
            p->timerSpeedup = 0;
            sub_80179BC(p);
            partner = &gPlayers[p->charFlags.partnerIndex];
            partner->unk62 = 600;
            partner->timerSlowItem = 0;
            partner->timerSpeedup = 0;
            sub_80179BC(partner);
            for (var_r6 = 0; var_r6 < 4; var_r6++) {
                if (&gPlayers[var_r6] == p) {
                    break;
                }
            }
            sub_80277F0(var_r6, 1);
            break;
        case 13:
            for (var_r6 = 0; var_r6 < 4; var_r6++) {
                if ((&gPlayers[var_r6] != p) && (var_r6 != p->charFlags.partnerIndex)) {
                    player = &gPlayers[var_r6];
                    player->timerSlowItem = 600;
                    player->unk62 = 0;
                    player->timerSpeedup = 0;
                    sub_80179BC(player);
                }
            }
            for (var_r6 = 0; var_r6 < 4; var_r6++) {
                if (&gPlayers[var_r6] == p) {
                    break;
                }
            }
            sub_8027768(var_r6, 0);
            break;
        case 14:
            p->timerSlowItem = 600;
            p->unk62 = 0;
            p->timerSpeedup = 0;
            sub_80179BC(p);
            partner = &gPlayers[p->charFlags.partnerIndex];
            partner->timerSlowItem = 600;
            partner->unk62 = 0;
            partner->timerSpeedup = 0;
            sub_80179BC(partner);
            for (var_r6 = 0; var_r6 < 4; var_r6++) {
                if (&gPlayers[var_r6] == p) {
                    break;
                }
            }
            sub_8027768(var_r6, 1);
            break;
        case 10:
            for (var_r6 = 0; var_r6 < 4; var_r6++) {
                if (&gPlayers[var_r6] == p) {
                    break;
                }
            }
            sub_80277AC(var_r6, 1);
            break;
        case 1:
            if (CURRENT_GAME_MODE == GAME_MODE_MP_MULTI_PACK) {
                for (var_r6 = 0; var_r6 < 4; var_r6++) {
                    Player *pl = &gPlayers[var_r6];
                    if (pl == p) {
                        sub_8017A58(pl);
                        break;
                    }
                }
                sub_802773C(1 & var_r6, 5);
                for (var_r1_2 = 0; var_r1_2 < 4; var_r1_2++) {
                    if ((var_r1_2 & 1) == (1 & var_r6)) {
                        sub_8017A58(&gPlayers[var_r1_2]);
                    }
                }
            }
            AddRings(5);
            sub_8003DF0(SE_RING_OLD_2);
            break;
        case 8:
            for (var_r6 = 0; var_r6 < 4; var_r6++) {
                if (&gPlayers[var_r6] == p) {
                    break;
                }
            }
            sub_802773C(~var_r6 & 1, 5);
            for (var_r1_2 = 0; var_r1_2 < 4; var_r1_2++) {
                if ((var_r1_2 & 1) != (var_r6 & 1)) {
                    sub_8017A58(&gPlayers[var_r1_2]);
                }
            }
            break;
        case 3:
            if (CURRENT_GAME_MODE == GAME_MODE_TIME_ATTACK) {
                rings = 10;
            } else {
                rings = sItemBoxRingAmountTable[PseudoRandom32() % ARRAY_COUNT(sItemBoxRingAmountTable)];
            }
            if (CURRENT_GAME_MODE == GAME_MODE_MP_MULTI_PACK) {
                for (var_r6 = 0; var_r6 < 4; var_r6++) {
                    if (&gPlayers[var_r6] == p) {
                        break;
                    }
                }
                sub_802773C(var_r6 & 1, (u16)rings);
                for (var_r1_2 = 0; var_r1_2 < 4; var_r1_2++) {
                    if ((var_r1_2 & 1) == (var_r6 & 1)) {
                        sub_8017A58(&gPlayers[var_r1_2]);
                    }
                }
            }
            AddRings(rings);
            sub_8003DF0(SE_RING_OLD_2);
            break;
        case 9:
            rings = sItemBoxRingAmountTable[PseudoRandom32() % ARRAY_COUNT(sItemBoxRingAmountTable)];
            for (var_r6 = 0; var_r6 < 4; var_r6++) {
                if (&gPlayers[var_r6] == p) {
                    break;
                }
            }
            sub_802773C(~var_r6 & 1, (u16)rings);
            for (var_r1_2 = 0; var_r1_2 < 4; var_r1_2++) {
                if ((var_r1_2 & 1) != (var_r6 & 1)) {
                    sub_8017A58(&gPlayers[var_r1_2]);
                }
            }
            sub_8003DF0(SE_RING_OLD_2);
            break;
        default:
            break;
    }
}

/* ---------------- CreateGoalRing forwarder (referenced by data_portable.c) ---------------- */

struct Task *CreateGoalRing(u8 *param0, s32 worldX, s32 worldY)
{
    (void)param0;
    return ModObjects_Spawn("goal_ring", (f32)worldX, (f32)worldY, LUA_NOREF, NULL, 0, 0, 0);
}
