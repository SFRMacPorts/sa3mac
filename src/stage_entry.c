#include "global.h"
#include "core.h"
#include "lib/m4a/m4a.h"
#include "game/sa3/stage/stage.h"
#include "game/save.h"
#include "platform/shared/mod_levels.h"

extern void SceneSwitch_ResetToCallback(NoArgCallback sceneInitFn, u16 color);
extern void StageController_PrepareStageEntry(void);
extern void StageController_PrepareAllPlayersEntry(void);
extern void StageController_ResetCameraAndCreate(void);
extern void VsMosaic_OnDestroy(struct TaskNode *t);

void StageEntry_InitSessionState(void)
{
    PlayerActor *players = &gPlayers[0];
    s16 i;

    if (ACTIVE_PLAY_MODE != PLAY_MODE_MP_ONE_CART) {
        gStageData.lives = 2;

        for (i = 0; i < (s32)ARRAY_COUNT(gStageData.bonusGamesPlayed); i++) {
            gStageData.bonusGamesPlayed[i] = 0;
        }
    } else {
        gStageData.lives = 0;
        gStageData.vsRivalIndex = -1;
        gStageData.cheeseTask = NULL;
        VsMosaic_OnDestroy(NULL);
    }

    {
        PlayerActor *p = &players[PLAYER_SLOT_A];
        for (i = 0; i < 4; i++, p++) {
            p->coreTasks[0] = NULL;
            p->coreTasks[1] = NULL;
            p->coreTasks[2] = NULL;
        }
    }

    if (ACTIVE_PLAY_MODE == PLAY_MODE_ATTRACT_DEMO || ACTIVE_PLAY_MODE == GAME_MODE_CREDITS_DEMO) {
        gStageData.padLayout.keyJump = A_BUTTON;
        gStageData.padLayout.attack = B_BUTTON;
        gStageData.padLayout.keyTrick = R_BUTTON;
    } else {
        gStageData.padLayout.keyJump = ACTIVE_SAVE_PTR->padBindings.keyJump;
        gStageData.padLayout.attack = ACTIVE_SAVE_PTR->padBindings.attack;
        gStageData.padLayout.keyTrick = ACTIVE_SAVE_PTR->padBindings.keyTrick;
    }
}

void StageEntry_WarpToLevel(s16 level, s16 warpId)
{
    StageSession *stageData = &gStageData;
    s16 zone = -1;
    u8 act = 0;
    bool8 disableTimeLimit = FALSE;

    if (ModLevel_ResolveWarpTarget(level, &zone, &act, &disableTimeLimit)) {
        if (zone >= 0) {
            stageData->zone = zone;
        }
        stageData->act = act;
        stageData->mapId = level;
    }

    stageData->warpId = warpId;
    stageData->difficulty = ACTIVE_SAVE_PTR->difficulty;
    stageData->language = ACTIVE_SAVE_PTR->language;
    if (ACTIVE_PLAY_MODE != PLAY_MODE_ATTRACT_DEMO && ACTIVE_PLAY_MODE != GAME_MODE_CREDITS_DEMO) {
        PadBindings *bc = &ACTIVE_SAVE_PTR->padBindings;
        if ((u16)(bc->keyJump | bc->attack | bc->keyTrick) != (A_BUTTON | B_BUTTON | R_BUTTON)
            || (bc->keyJump != A_BUTTON && bc->keyJump != B_BUTTON && bc->keyJump != R_BUTTON)
            || (bc->attack != A_BUTTON && bc->attack != B_BUTTON && bc->attack != R_BUTTON)
            || (bc->keyTrick != A_BUTTON && bc->keyTrick != B_BUTTON && bc->keyTrick != R_BUTTON)) {
            bc->keyJump = A_BUTTON;
            bc->attack = B_BUTTON;
            bc->keyTrick = R_BUTTON;
        }
        stageData->padLayout = *bc;
    }
    if (disableTimeLimit) {
        stageData->disableTimeLimit = 1;
    } else {
        stageData->disableTimeLimit = ACTIVE_SAVE_PTR->disableTimeLimit;
    }
    stageData->coopSyncCounter = 0;
    stageData->coopRegroupState = 0;
    stageData->vsWinningTeam = 0;
    stageData->pauseOwnerMask = 0;
    stageData->bonusCapsuleScore = 0;

    SceneSwitch_ResetToCallback(StageController_PrepareStageEntry, RGB_WHITE);
}

void StageEntry_StartMultiplayerLevel(s16 level)
{
    StageSession *stageData = &gStageData;

    if (stageData->playMode != PLAY_MODE_MP_ONE_CART) {
        if (ModLevels_IsValid(level)) {
            const ModStageMeta *meta = ModStage_GetMeta(level);
            if (level == LEVEL_ID_ALTAR_EMERALD || level == LEVEL_ID_EXTRA_STAGE) {
                stageData->zone = (u16)level - 63;
                stageData->act = 3;
                stageData->mapId = level;
            } else if (meta != NULL) {
                stageData->zone = (meta->zone >= 0) ? meta->zone : 0;
                stageData->act = meta->act;
                stageData->mapId = level;
            }
        }
        stageData->difficulty = ACTIVE_SAVE_PTR->difficulty;
        stageData->language = ACTIVE_SAVE_PTR->language;
        stageData->disableTimeLimit = 0;
        stageData->warpId = 0;
    } else {
        stageData->zone = 0;
        stageData->act = 0;
        stageData->mapId = 0;
    }
    stageData->coopSyncCounter = 0;
    stageData->coopRegroupState = 0;
    stageData->vsWinningTeam = 0;
    stageData->pauseOwnerMask = 0;

    SceneSwitch_ResetToCallback(&StageController_PrepareAllPlayersEntry, RGB_BLACK);
}

void StageEntry_RespawnPlayers(void)
{
    PlayerActor *p;
    s16 i;

    gStageData.coopRegroupState = 0;
    gStageData.coopSyncCounter = 0;

    for (i = 0; i < (s32)ARRAY_COUNT(gPlayers); i++) {
        p = &gPlayers[i];
        p->coreTasks[0] = NULL;
        p->coreTasks[1] = NULL;
        p->coreTasks[2] = NULL;
        p->tagChargeTask = NULL;
        p->taskTagGatheredFx = 0;
        p->taskWaterRunFx = 0;
        p->taskItemStatusFx = 0;
        p->qLookShiftX = 0;
        p->qLookShiftY = 0;
        p->qSpeedGround = 0;
        p->slowItemFrames = 0;
        p->speedShoesFrames = 0;
        p->qWorldX = Q(gStageData.spawnPosX);
        p->qWorldY = Q(gStageData.spawnPosY);
    }

    m4aMPlayAllStop();
    StageController_ResetCameraAndCreate();
}
