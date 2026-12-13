#include "global.h"
#include "core.h"
#include "sprite.h"
#include "trig.h"
#include "malloc_vram.h"
#include "lib/m4a/m4a.h"
#include "game/game_over.h"
#include "game/shared/entities_manager.h"
#include "game/shared/stage/camera.h"
#include "game/shared/stage/entity.h"
#include "game/shared/stage/player.h"
#include "game/shared/stage/player_callbacks.h"
#include "game/sa3/stage/stage.h"

#include "constants/animations.h"
#include "constants/anim_sizes.h"
#include "constants/move_states.h"
#include "constants/songs.h"
#include "constants/zones.h"
#include "platform/shared/mod_characters.h"

typedef struct {
    /* 0x00 */ SpriteBase base;
    /* 0x0C */ Sprite s;
    /* 0x34 */ Sprite s2;
    /* 0x5C */ s16 worldX;
    /* 0x5E */ s16 worldY;

    /* 0x60 */ s16 unk60;
    /* 0x62 */ s16 unk62;
    /* 0x64 */ s16 unk64;
    /* 0x66 */ s16 unk66;
    /* 0x68 */ s16 unk68; // s2X
    /* 0x6A */ s16 unk6A; // s2Y
    /* 0x6C */ u8 unk6C_05 : 6;
    /* 0x6C */ u8 unk6C_67 : 2;
    /* 0x6D */ u8 unk6D;
    /* 0x6E */ u8 unk6E;
    /* 0x6F */ u8 unk6F;
} WindupBlock;

void Task_WindupBlock(void);
void TaskDestructor_WindupBlock(struct Task *t);
void sub_804783C(WindupBlock *block);
void sub_80479B0(void);

// TODO: Would "Charge Launcher" be a better name for this entity?

void CreateEntity_WindupBlock(MapEntity *me, u16 regionX, u16 regionY, u8 id)
{
    struct Task *t = TaskCreate(Task_WindupBlock, sizeof(WindupBlock), 0x2100, 0, TaskDestructor_WindupBlock);
    WindupBlock *block = TASK_DATA(t);
    s32 worldX, worldY;
    Sprite *s;

    block->base.regionX = regionX;
    block->base.regionY = regionY;
    block->base.me = me;
    block->base.meX = me->x;
    block->base.id = id;

    worldX = TO_WORLD_POS(me->x, regionX);
    block->worldX = worldX;
    block->unk64 = worldX;
    block->unk68 = worldX;

    worldY = TO_WORLD_POS(me->y, regionY);
    block->worldY = worldY;
    block->unk66 = worldY;
    block->unk6A = worldY;
    block->unk6C_05 = 0;
    block->unk6E = 0;
    block->unk6F = me->d.uData[4] & 0x3;
    block->unk6D = 0;

    if (block->unk6F & 0x1) {
        block->unk6A -= 0x60;
        block->unk66 -= 0x10;
    } else if (!(block->unk6F & 0x2)) {
        block->unk68 += 0x60;
        block->unk64 += 0x10;
    } else {
        block->unk68 -= 0x60;
        block->unk64 -= 0x10;
    }

    block->unk60 = block->unk68;
    block->unk62 = block->unk6A;

    s = &block->s;
    s->x = block->worldX - gCamera.x;
    s->y = block->worldY - gCamera.y;

    s = &block->s2;
    s->x = block->unk68 - gCamera.x;
    s->y = block->unk6A - gCamera.y;

    SET_MAP_ENTITY_INITIALIZED(me);

    sub_804783C(block);
}

void Task_WindupBlock(void)
{
    WindupBlock *block = TASK_DATA(gCurTask);
    Sprite *s2 = &block->s2;
    Player *p;
    s16 i;

    for (i = 0; i < NUM_SINGLE_PLAYER_CHARS; i++) {
        s32 res;

        p = GET_SP_PLAYER_V0(i);
        if (sub_802C0D4(p)) {
            continue;
        }

        res = sub_8020950(s2, block->unk68, block->unk6A, p, 0);

        if (block->unk6F & 0x1) {
            if (block->unk6D != 2) {
                if ((p->moveState & MOVESTATE_COLLIDING_ENT) && (p->sprColliding == s2)) {
                    bool32 pushing = FALSE;

                    if (GAME_MODE_IS_SINGLE_PLAYER(CURRENT_GAME_MODE)) {
                        if ((p->charFlags.anim0 == 2) || (p->charFlags.anim0 == 5)) {
                            pushing = TRUE;
                        }
                    } else {
                        u16 r0 = p->charFlags.anim2 - ModChar_IdleAnim(p);

                        if ((r0 == 2) || (r0 == 5)) {
                            pushing = TRUE;
                        }
                    }

                    if (pushing) {
                        block->unk6C_67--;
                        if (block->unk6C_67 == 0) {
                            block->unk6A += 2;
                            block->unk6C_67 = 3;
                        }

                        p->qWorldY += Q(3);
                        block->unk6C_05 = 4;
                        block->unk6D = 1;

                        if (block->unk6A < block->unk66) {
                            sub_8003E0C(SE_WINDUP_BLOCK_PUSH);
                        }
                    }
                }

                if (res & 0x10000) {
                    p->qWorldY += Q_8_8(res);
                } else if (res & 0x20000) {
                    p->qWorldY += Q(1) + Q_8_8(res);
                    p->qSpeedAirY = Q(0);
                }

                if (res & 0xC0000) {
                    p->qSpeedAirX = Q(0);
                    p->qSpeedGround = Q(0);
                }
            } else if (sub_8020700(s2, block->unk68, block->unk6A, 0, p, 0)) {
                p->qSpeedAirY = -((block->unk6E + 8) * Q(0.4375));
                p->qWorldY -= Q(8);

                sub_8016F28(p);

                p->qCamOffsetY = 0;
                p->moveState &= ~MOVESTATE_40;
                p->moveState |= MOVESTATE_IN_AIR;

                SetPlayerCallback(p, Player_800DB30);
            }
        } else {
            if (res & 0x10000) {
                p->qWorldY += Q_8_8(res);
                p->qSpeedAirY = Q(0);
            } else if (res & 0x20000) {
                p->qWorldY += Q(1) + Q_8_8(res);
                p->qSpeedAirY = Q(0);
            }

            if (!(res & 0xC0000)) {
                continue;
            }

            if (block->unk6D != 2) {
                if (!(block->unk6F & 0x2)) {
                    if ((res & 0x40000) && (block->unk68 > block->unk64)) {
                        p->qWorldX += Q((s8)((u32)res >> 8));

                        if (!(p->moveState & MOVESTATE_IN_AIR)
                            && ((p->charFlags.anim0 == 0) || (p->charFlags.anim0 == 8) || (p->charFlags.anim0 == 0x21)
                                || (p->charFlags.anim0 == 9))) {
                            block->unk68 -= (s8)((u32)res >> 8) >> 1;

                            if ((p->keyInput & DPAD_LEFT) || (p->charFlags.someIndex == 3)) {
                                block->unk6C_05 = 15;
                                p->qWorldX -= Q(1);
                                p->moveState |= MOVESTATE_40;
                            }

                            block->unk6D = 1;
                            sub_8003E0C(SE_WINDUP_BLOCK_PUSH);
                        }
                    } else {
                        p->qWorldX += Q((s8)(res >> 8));
                    }
                } else {
                    if ((res & 0x80000) && (block->unk68 < block->unk64)) {
                        p->qWorldX += Q((s8)((u32)res >> 8));

                        if (!(p->moveState & MOVESTATE_IN_AIR)
                            && ((p->charFlags.anim0 == 0) || (p->charFlags.anim0 == 8) || (p->charFlags.anim0 == 0x21)
                                || (p->charFlags.anim0 == 9))) {
                            block->unk68 -= (s8)((u32)res >> 8) >> 1;

                            if ((p->keyInput & DPAD_RIGHT) || (p->charFlags.someIndex == 3)) {
                                block->unk6C_05 = 15;
                                p->qWorldX += Q(1);
                                p->moveState |= MOVESTATE_40;
                            }

                            block->unk6D = 1;
                            sub_8003E0C(SE_WINDUP_BLOCK_PUSH);
                        }
                    } else {
                        p->qWorldX += Q((s8)(res >> 8));
                    }
                }

                p->qSpeedAirX = Q(0);
                p->qSpeedGround = Q(0);

                if (!(p->moveState & MOVESTATE_IN_AIR)
                    && ((p->charFlags.anim0 == 0) || (p->charFlags.anim0 == 8) || (p->charFlags.anim0 == 0x21)
                        || (p->charFlags.anim0 == 9))) {
                    if (res & 0x40000) {
                        if ((p->keyInput & DPAD_LEFT) || (p->charFlags.someIndex == 3)) {
                            if (!(block->unk6F & 0x2)) {
                                block->unk6C_05 = 15;
                            }
                            p->qWorldX -= Q(1);
                            p->moveState |= MOVESTATE_40;
                        }
                    } else if (res & 0x80000) {
                        if ((p->keyInput & DPAD_RIGHT) || (p->charFlags.someIndex == 3)) {
                            if (block->unk6F & 0x2) {
                                block->unk6C_05 = 15;
                            }
                            p->qWorldX += Q(1);
                            p->moveState |= MOVESTATE_40;
                        }
                    }
                }
            } else if (sub_8020700(s2, block->unk68, block->unk6A, 0, p, 0)) {
                p->qSpeedGround = block->unk6E << 7;

                if (block->unk6F & 0x2) {
                    p->qSpeedGround *= -1;
                    p->moveState |= MOVESTATE_FACING_LEFT;
                } else {
                    p->moveState &= ~MOVESTATE_FACING_LEFT;
                }

                p->qWorldX += Q((s8)(res >> 8)) * 2;
                p->moveState &= ~MOVESTATE_40;

                SetPlayerCallback(p, Player_800891C);
            }
        }
    }

    if (block->unk6F & 0x1) {
        if (block->unk6A > block->unk66) {
            block->unk6A = block->unk66;
            sub_8003E28(SE_WINDUP_BLOCK_PUSH);
        }
    } else if (!(block->unk6F & 0x2)) {
        if (block->unk68 <= block->unk64) {
            block->unk68 = block->unk64;
            sub_8003E28(SE_WINDUP_BLOCK_PUSH);
        }
    } else {
        if (block->unk68 >= block->unk64) {
            block->unk68 = block->unk64;
            sub_8003E28(SE_WINDUP_BLOCK_PUSH);
        }
    }

    if (block->unk6C_05 != 0) {
        block->unk6C_05--;
    }

    if ((block->unk6C_05 == 0) && (block->unk6D == 1)) {
        s32 maxDiff;

        sub_8003E28(SE_WINDUP_BLOCK_PUSH);
        block->unk6D = 2;

        if (ABS(block->unk68 - block->unk60) > ABS(block->unk6A - block->unk62)) {
            maxDiff = ABS(block->unk68 - block->unk60);
        } else {
            maxDiff = ABS(block->unk6A - block->unk62);
        }

        block->unk6E = (maxDiff >> 2) + 1;
    }

    if (block->unk6D == 2) {
        if (*(s32 *)&block->unk68 == *(s32 *)&block->unk60) {
            block->unk6D = 0;
        } else {
            if (block->unk68 < block->unk60) {
                block->unk68 += 16;
                if (block->unk68 > block->unk60) {
                    block->unk68 = block->unk60;
                }
            } else if (block->unk68 > block->unk60) {
                block->unk68 -= 16;
                if (block->unk68 < block->unk60) {
                    block->unk68 = block->unk60;
                }
            }

            if (block->unk6A < block->unk62) {
                block->unk6A += 16;
                if (block->unk6A > block->unk62) {
                    block->unk6A = block->unk62;
                }
            } else if (block->unk6A > block->unk62) {
                block->unk6A -= 16;
                if (block->unk6A < block->unk62) {
                    block->unk6A = block->unk62;
                }
            }
        }
    }

    sub_80479B0();
}

void sub_804783C(WindupBlock *block)
{
    u32 mask = 0;
    Sprite *s = &block->s;

    if (block->unk6F & 0x1) {
        if (gStageData.zone == ZONE_7) {
            s->tiles = ALLOC_TILES_VARIANT(ANIM_WINDUP_BLOCK_7, 3);
            s->anim = ANIM_WINDUP_BLOCK_7;
            s->variant = 3;
        } else {
            s->tiles = ALLOC_TILES_VARIANT(ANIM_WINDUP_BLOCK, 1);
            s->anim = ANIM_WINDUP_BLOCK;
            s->variant = 3;
        }

        if (!(block->unk6F & 0x2)) {
            mask = SPRITE_FLAG(X_FLIP, 1);
        }

    } else {
        if (gStageData.zone == ZONE_7) {
            s->tiles = ALLOC_TILES_VARIANT(ANIM_WINDUP_BLOCK_7, 1);
            s->anim = ANIM_WINDUP_BLOCK_7;
            s->variant = 1;
        } else {
            s->tiles = ALLOC_TILES_VARIANT(ANIM_WINDUP_BLOCK, 1);
            s->anim = ANIM_WINDUP_BLOCK;
            s->variant = 1;
        }
    }

    s->oamFlags = SPRITE_OAM_ORDER(24);
    s->animCursor = 0;
    s->qAnimDelay = Q(0);
    s->prevVariant = -1;
    s->animSpeed = SPRITE_ANIM_SPEED(1.0);
    s->palId = 0;
    s->hitboxes[0].index = HITBOX_STATE_INACTIVE;
    s->frameFlags = SPRITE_FLAG(PRIORITY, 1) | mask;
    UpdateSpriteAnimation(s);

    s = &block->s2;

    if (block->unk6F & 0x1) {
        if ((gStageData.zone == ZONE_7) && (gStageData.act != ACT_BONUS_ENEMIES)) {
            s->tiles = ALLOC_TILES_VARIANT(ANIM_WINDUP_BLOCK_7, 2);
            s->anim = ANIM_WINDUP_BLOCK_7;
            s->variant = 2;

        } else {
            s->tiles = ALLOC_TILES_VARIANT(ANIM_WINDUP_BLOCK, 2);
            s->anim = ANIM_WINDUP_BLOCK;
            s->variant = 2;
        }
    } else {
        if ((gStageData.zone == ZONE_7) && (gStageData.act != ACT_BONUS_ENEMIES)) {
            s->tiles = ALLOC_TILES_VARIANT(ANIM_WINDUP_BLOCK_7, 0);
            s->anim = ANIM_WINDUP_BLOCK_7;
            s->variant = 0;
        } else {
            s->tiles = ALLOC_TILES_VARIANT(ANIM_WINDUP_BLOCK, 0);
            s->anim = ANIM_WINDUP_BLOCK;
            s->variant = 0;
        }
    }

    s->oamFlags = SPRITE_OAM_ORDER(24);
    s->animCursor = 0;
    s->qAnimDelay = Q(0);
    s->prevVariant = -1;
    s->animSpeed = SPRITE_ANIM_SPEED(1.0);
    s->palId = 0;
    s->hitboxes[0].index = HITBOX_STATE_INACTIVE;
    s->frameFlags = SPRITE_FLAG(PRIORITY, 1) | mask;
    UpdateSpriteAnimation(s);
}

void sub_80479B0(void)
{
    WindupBlock *block = TASK_DATA(gCurTask);
    MapEntity *me = block->base.me;
    Sprite *s2 = &block->s2;
    s16 i;

    s2->x = block->unk68 - gCamera.x;
    s2->y = block->unk6A - gCamera.y;

    if (!sub_802C140(block->worldX, block->worldY, s2->x, s2->y)) {
        sub_8003E28(SE_WINDUP_BLOCK_PUSH);

        for (i = 0; i < NUM_SINGLE_PLAYER_CHARS; i++) {
            Player *p = GET_SP_PLAYER_V1(i);
            ResolvePlayerSpriteCollision(s2, p);
        }

        SET_MAP_ENTITY_NOT_INITIALIZED(me, block->base.meX);
        TaskDestroy(gCurTask);
        return;
    } else {
        Sprite *s;

        UpdateSpriteAnimation(s2);
        DisplaySprite(s2);

        s = &block->s;
        s->x = block->worldX - gCamera.x;
        s->y = block->worldY - gCamera.y;
        UpdateSpriteAnimation(s);
        DisplaySprite(s);
    }
}

void TaskDestructor_WindupBlock(struct Task *t)
{
    WindupBlock *block = TASK_DATA(t);
    VramFree(block->s.tiles);
    VramFree(block->s2.tiles);
}
