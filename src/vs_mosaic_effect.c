#include "global.h"
#include "core.h"
#include "game/sa3/stage/stage.h"
#include "game/game_over.h"
#include "constants/songs.h"

void VsMosaic_TaskUpdate(void);
void VsMosaic_OnDestroy(TaskNode *t);

void VsMosaic_TaskUpdate(void)
{
    VsMosaicEffect *strc = TASK_PAYLOAD(gRunningTask);
    s32 mosaicStep;
    s32 isTargeted;

    if ((0xF0 & strc->itemCode) != 0x20) {
        isTargeted = 0;
        strc->framesLeft = 0;
    } else {
        isTargeted = BIT_EXTRACT(strc->itemCode, gStageData.playerIndex);
    }

    if ((strc->framesLeft != 0) && (--strc->framesLeft != 0)) {
        if (isTargeted != 0) {
            if (strc->mosaicLevel < 60) {
                strc->mosaicLevel++;
            }
        } else {
            if (strc->mosaicLevel != 0) {
                strc->mosaicLevel--;
            }
        }
    } else if (strc->mosaicLevel == 0) {
        Tasks_Kill(gRunningTask);
        return;
    } else {
        strc->mosaicLevel--;
    }

    mosaicStep = (strc->mosaicLevel >> 2) & 0xF;
    REG_MOSAIC = mosaicStep | ((mosaicStep << 0xC) | (mosaicStep << 8) | (mosaicStep * 0x10));

    gBgControlRegs[0] |= BGCNT_MOSAIC;
    gBgControlRegs[1] |= BGCNT_MOSAIC;
    gBgControlRegs[2] |= BGCNT_MOSAIC;
    gBgControlRegs[3] |= BGCNT_MOSAIC;
}

void VsMosaic_Start(u8 itemId)
{
    if (PLAY_MODE_IS_ONE_CART(ACTIVE_PLAY_MODE)) {
        VsMosaicEffect *strc;
        if (gStageData.taskVsMosaic != NULL) {
            strc = TASK_PAYLOAD(gStageData.taskVsMosaic);
        } else {
            TaskNode *t = Tasks_Spawn(VsMosaic_TaskUpdate, sizeof(VsMosaicEffect), 0xE000, 0, VsMosaic_OnDestroy);
            gStageData.taskVsMosaic = t;
            strc = TASK_PAYLOAD(t);
            strc->mosaicLevel = 0;
        }
        strc->framesLeft = 600;
        strc->itemCode = itemId;

        if (BIT_EXTRACT(itemId, gStageData.playerIndex)) {
            StageAudio_PlaySong(SFX_VS_PLAYER_NOTIFY);
        }
    }
}

void VsMosaic_OnDestroy(TaskNode *t)
{
    gStageData.taskVsMosaic = NULL;

    gBgControlRegs[0] &= ~BGCNT_MOSAIC;
    gBgControlRegs[1] &= ~BGCNT_MOSAIC;
    gBgControlRegs[2] &= ~BGCNT_MOSAIC;
    gBgControlRegs[3] &= ~BGCNT_MOSAIC;

    REG_MOSAIC = 0;
}
