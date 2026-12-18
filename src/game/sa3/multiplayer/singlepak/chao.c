#include "global.h"
#include "core.h"
#include "lib/m4a/m4a.h"
#include "game/shared/stage/player.h"
#include "game/sa3/multiplayer/singlepak/chao.h"
#include "game/sa3/stage/stage.h"
#include "constants/animations.h"
#include "constants/move_states.h"
#include "constants/songs.h"

void SinglePakChao_TaskFollowPlayer();
void SinglePakChao_InitSprite(SpriteInstance *s);
void SinglePakChao_DrawSprite();

static inline void SinglePakChao_SpawnInline(PlayerActor *p, s16 worldX, s16 worldY)
{
    SinglePakChaoData *chao;

    if (gStageData.cheeseTask == NULL) {
        m4aSongNumStart(SFX_VOICE_CHAO_COLLECTED);
        gStageData.cheeseTask = Tasks_Spawn(SinglePakChao_TaskFollowPlayer, sizeof(SinglePakChaoData), 0x3010U, 0U, NULL);
        chao = TASK_PAYLOAD(gStageData.cheeseTask);
        chao->qWorldX = Q(worldX);
        chao->qWorldY = Q(worldY);
        chao->player = p;
        SinglePakChao_InitSprite(&chao->s);
    }
}

void SinglePakChao_AttachToPlayer(PlayerActor *p)
{
    SinglePakChaoData *chao;
    s32 worldX;
    s32 worldY;

    if (gStageData.stageClock != 0) {
        if (gStageData.cheeseTask == NULL) {
            SinglePakChao_SpawnInline(p, I(p->qWorldX), I(p->qWorldY));
        } else {
            SinglePakChaoData *chao = TASK_PAYLOAD(gStageData.cheeseTask);
            chao->player = p;
        }
    }
}

void SinglePakChao_TaskFollowPlayer(void)
{
    PlayerActor *p;
    s32 qTargetX;
    u32 unusedValue;
    SinglePakChaoData *chao = TASK_PAYLOAD(gRunningTask);

    p = chao->player;
    qTargetX = p->qWorldX & 0xFFFFFF00;
    chao->qTargetX = qTargetX;
    if (p->moveState & MOVE_FLAG_FACING_LEFT) {
        qTargetX = qTargetX + Q(24);
    } else {
        qTargetX = qTargetX - Q(24);
    }
    chao->qTargetX = qTargetX;

    chao->qTargetY = (s32)((p->qWorldY & 0xFFFFFF00) - Q(24));
    if (chao->qWorldX > qTargetX) {
        chao->qWorldX -= Q(8);
        if (chao->qWorldX < qTargetX) {
            chao->qWorldX = qTargetX;
        }
        chao->s.frameFlags &= ~0x400;
    } else if (chao->qWorldX >= qTargetX) {
        if (p->moveState & MOVE_FLAG_FACING_LEFT) {
            chao->s.frameFlags &= ~0x400;
        } else {
            chao->s.frameFlags |= 0x400;
        }
    } else {
        chao->qWorldX += Q(8);
        if (chao->qWorldX > qTargetX) {
            chao->qWorldX = qTargetX;
        }
        chao->s.frameFlags |= 0x400;
    }
    if (chao->qWorldY > chao->qTargetY) {
        chao->qWorldY -= Q(8);
        if (chao->qWorldY < chao->qTargetY) {
            chao->qWorldY = chao->qTargetY;
        }
    } else if (chao->qWorldY < chao->qTargetY) {
        chao->qWorldY += Q(8);
        if (chao->qWorldY > chao->qTargetY) {
            chao->qWorldY = chao->qTargetY;
        }
    }
    SinglePakChao_DrawSprite();
}

void SinglePakChao_Spawn(PlayerActor *p, s16 worldX, s16 worldY)
{
    SinglePakChaoData *chao;

    if (gStageData.cheeseTask == NULL) {
        m4aSongNumStart(SFX_VOICE_CHAO_COLLECTED);
        gStageData.cheeseTask = Tasks_Spawn(SinglePakChao_TaskFollowPlayer, sizeof(SinglePakChaoData), 0x3010U, 0U, NULL);
        chao = TASK_PAYLOAD(gStageData.cheeseTask);
        chao->qWorldX = Q(worldX);
        chao->qWorldY = Q(worldY);
        chao->player = p;
        SinglePakChao_InitSprite(&chao->s);
    }
}

void SinglePakChao_InitSprite(SpriteInstance *s)
{
    s->animId = ANIMATION_CHEESE_IDLE;
    s->variant = 0;
    s->oamOrderBits = 0x280;
    s->scriptPos = 0;
    s->qFrameTimer = 0;
    s->lastVariantId = -1;
    s->playbackRate = 0x10;
    s->frameFlags = 0x1000;
    s->hitboxSlots[0].index = -1;
    SpriteAnim_Step(s);
}

void SinglePakChao_DrawSprite(void)
{
    SinglePakChaoData *chao = TASK_PAYLOAD(gRunningTask);
    SpriteInstance *s = &chao->s;
    s->x = I(chao->qWorldX) - gCameraState.x;
    s->y = I(chao->qWorldY) - gCameraState.y;
    SpriteAnim_Step(s);
    SpriteDraw_Emit(s);
}
