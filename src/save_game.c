#include "global.h"
#include "core.h"
#include "gba/defines.h"
#include "flags.h"
#include "lib/m4a/m4a.h"
#include "malloc_ewram.h"
#include "game/save.h"
#include "game/sa3/stage/stage.h"
#include "constants/characters.h"
#include "constants/zones.h"
#include "platform/shared/mod_save.h"

void SaveGame_ClampFields(SaveProfile *save);
void SaveGame_DecodeSector(SaveProfile *save, SaveSectorImage *sector);
void SceneSwitch_ResetToCallback(NoArgCallback sceneInitFn, u16 color);
void SceneSwitch_TaskRunCallback(void);
s32 SaveGame_WriteToFlash(void);
s16 SaveGame_LoadNewestSector(void);
bool16 SaveGame_HasUnsavedChanges(void);
u32 SaveGame_SumSectorWords(SaveSectorImage *sector);

extern void MpLobby_SetLinkGraceFrames(u8 param0);

// TODO: Name likely inaccurate
typedef struct SceneSwitchPending {
    NoArgCallback sceneInit;
    u16 backdropColor;
    u8 reserved;
} SceneSwitchPending;

void SceneSwitch_TaskResetHeaps(void)
{
    struct TaskNode **pTask = &gRunningTask;

    EwramHeap_Setup();

    gDisplayControl = DISPCNT_OBJ_1D_MAP;

    gBgControlRegs[0] = BGCNT_CHARBASE(0) | BGCNT_SCREENBASE(7);
    gBgControlRegs[1] = BGCNT_CHARBASE(1) | BGCNT_SCREENBASE(15);
    gBgControlRegs[2] = BGCNT_CHARBASE(2) | BGCNT_SCREENBASE(23);
    gBgControlRegs[3] = BGCNT_CHARBASE(3) | BGCNT_SCREENBASE(31);

    gBlendRegs.ctrlBits = 0;
    gBlendRegs.alphaWeights = 0;
    gBlendRegs.fadeAmount = 0;

    (*pTask)->entryFn = SceneSwitch_TaskRunCallback;
}

void SaveGame_FillNewGameDefaults(SaveProfile *save, u32 playerId)
{
    ModSave_NewGame(save, playerId, save != &gSaveGameShadow);
}

void SaveGame_GrantFullCompletion(SaveProfile *save)
{
    ModSave_Complete(save, FALSE);
}

void SaveGame_ClampFields(SaveProfile *save)
{
    ModSave_Validate(save);
}

/* Read-only legacy GBA SaveSectorImage unpacker (kept for compatibility/migration). */
void SaveGame_DecodeSector(SaveProfile *save, SaveSectorImage *sector)
{
    s16 i;
    s16 j;
    s16 k;

    save->playerId = sector->playerId;

    for (i = 0; i < (s32)ARRAY_COUNT(save->profileName); i++) {
        save->profileName[i] = sector->profileName[i];
    }
    save->startingLives = 0;
    save->characterUnlockMask = sector->characterUnlockMask;
    save->zoneUnlockCount = sector->zoneUnlockCount;
    save->resumeZone = sector->resumeZone;
    save->reserved5B = 0;
    save->reserved5C = 0;
    save->reserved5D = 0;

    for (i = 0; i < (s32)ARRAY_COUNT(save->chaoFoundMask); i++) {
        save->chaoFoundMask[i] = sector->chaoFoundMask[i];
    }

    for (i = 0; i < (s32)ARRAY_COUNT(save->keyCounts); i++) {
        save->keyCounts[i] = sector->keyCounts[i];
    }

    for (i = 0; i < (s32)ARRAY_COUNT(save->stageClearBits); i++) {
        save->stageClearBits[i] = sector->stageClearBits[i];
    }

    for (i = 0; i < (s32)ARRAY_COUNT(save->medalBits); i++) {
        for (j = 0; j < (s32)ARRAY_COUNT(save->medalBits[0]); j++) {
            save->medalBits[i][j] = sector->medalBits[i][j];
        }
    }
    save->emeraldMask = sector->emeraldMask;
    save->progressFlags = sector->progressFlags;
    save->featureUnlockBits = sector->featureUnlockBits;
    save->vsWinTotal = sector->vsWinTotal;
    save->vsDrawTotal = sector->vsDrawTotal;
    save->vsLossTotal = sector->vsLossTotal;
    save->reserved63 = 0;

    for (i = 0; i < (s32)ARRAY_COUNT(save->opponentRecords); i++) {
        save->opponentRecords[i].inUse = sector->opponentRecords[i].inUse;
        save->opponentRecords[i].wins = sector->opponentRecords[i].wins;
        save->opponentRecords[i].drawCount = sector->opponentRecords[i].drawCount;
        save->opponentRecords[i].lossCount = sector->opponentRecords[i].lossCount;
        save->opponentRecords[i].playerId = sector->opponentRecords[i].playerId;

        for (j = 0; j < (s32)ARRAY_COUNT(save->opponentRecords->opponentName); j++) {
            save->opponentRecords[i].opponentName[j] = sector->opponentRecords[i].opponentName[j];
        }
    }

#define ZONE_LOOP_VAR i
#define ACT_LOOP_VAR  j
#define RANK_LOOP_VAR k
    for (ZONE_LOOP_VAR = 0; ZONE_LOOP_VAR < 7; ZONE_LOOP_VAR++) {
        for (ACT_LOOP_VAR = 0; ACT_LOOP_VAR < 4; ACT_LOOP_VAR++) {
            for (RANK_LOOP_VAR = 0; RANK_LOOP_VAR < 5; RANK_LOOP_VAR++) {
                save->bestTimes.entries[ZONE_LOOP_VAR][ACT_LOOP_VAR][RANK_LOOP_VAR].mainCharacter = sector->bestTimes.entries[ZONE_LOOP_VAR][ACT_LOOP_VAR][RANK_LOOP_VAR].mainCharacter;
                save->bestTimes.entries[ZONE_LOOP_VAR][ACT_LOOP_VAR][RANK_LOOP_VAR].partnerCharacter = sector->bestTimes.entries[ZONE_LOOP_VAR][ACT_LOOP_VAR][RANK_LOOP_VAR].partnerCharacter;
                save->bestTimes.entries[ZONE_LOOP_VAR][ACT_LOOP_VAR][RANK_LOOP_VAR].time = sector->bestTimes.entries[ZONE_LOOP_VAR][ACT_LOOP_VAR][RANK_LOOP_VAR].time;
            }
        }
    }
#undef RANK_LOOP_VAR
#undef ACT_LOOP_VAR
#undef ZONE_LOOP_VAR

    switch (sector->padBindings.keyJump) {
        case 1:
            save->padBindings.keyJump = A_BUTTON;
            break;
        case 2:
            save->padBindings.attack = A_BUTTON;
            break;
        case 4:
            save->padBindings.keyTrick = A_BUTTON;
            break;
    }

    switch (sector->padBindings.attack) {
        case 1:
            save->padBindings.keyJump = B_BUTTON;
            break;
        case 2:
            save->padBindings.attack = B_BUTTON;
            break;
        case 4:
            save->padBindings.keyTrick = B_BUTTON;
            break;
    }

    switch (sector->padBindings.keyTrick) {
        case 1:
            save->padBindings.keyJump = R_BUTTON;
            break;
        case 2:
            save->padBindings.attack = R_BUTTON;
            break;
        case 4:
            save->padBindings.keyTrick = R_BUTTON;
            break;
    }

    save->difficulty = sector->difficulty;
    save->disableTimeLimit = sector->disableTimeLimit;
    save->language = sector->language;
    save->reserved367 = 0;
}

VsOpponentRecord *SaveGame_FindOrAddVsRecord(u32 playerId, u16 *playerName)
{
    VsOpponentRecord *nextRecord;
    VsOpponentRecord *currRecord;
    s8 i, j;

    for (i = 0; i < 10; i++) {
        currRecord = &ACTIVE_SAVE_PTR->opponentRecords[i];

        if (!currRecord->inUse) {
            break;
        }

        if (currRecord->playerId != playerId)
            continue;

        for (j = 0; j < 6 && currRecord->opponentName[j] == playerName[j]; j++) {
            ;
        }

        if (j == 6) {
            return currRecord;
        }
    }

    if (i == 10) {
        i = 9;
    }

    for (--i; i >= 0; --i) {
        nextRecord = &ACTIVE_SAVE_PTR->opponentRecords[i + 1];
        currRecord = &ACTIVE_SAVE_PTR->opponentRecords[i];
        nextRecord->playerId = currRecord->playerId;
        for (j = 0; j < (s32)ARRAY_COUNT(nextRecord->opponentName); j++) {
            nextRecord->opponentName[j] = currRecord->opponentName[j];
        }
        nextRecord->inUse = currRecord->inUse;
        nextRecord->wins = currRecord->wins;
        nextRecord->lossCount = currRecord->lossCount;
        nextRecord->drawCount = currRecord->drawCount;
    }

    currRecord = &ACTIVE_SAVE_PTR->opponentRecords[0];
    currRecord->playerId = playerId;
    for (i = 0; i < 6; i++) {
        currRecord[0].opponentName[i] = playerName[i];
    }

    currRecord->inUse = 1;
    currRecord->wins = 0;
    currRecord->lossCount = 0;
    currRecord->drawCount = 0;

    return currRecord;
}

void SceneSwitch_ResetToCallback(NoArgCallback sceneInitFn, u16 color)
{
    struct TaskNode *t;
    SceneSwitchPending *mgr;

    gDisplayControl &= ~(DISPCNT_OBJ_ON | DISPCNT_WIN0_ON | DISPCNT_WIN1_ON | DISPCNT_OBJWIN_ON | //
                  DISPCNT_BG0_ON | DISPCNT_BG1_ON | DISPCNT_BG2_ON | DISPCNT_BG3_ON);

    REG_DISPCNT = gDisplayControl;
    BG_PLTT[0] = color;

    TASKS_DESTROY_EVERY();
    BG_UPDATE_QUEUE_STALL();
    gBgSpriteListCount = 0;
    VRAM_COPY_QUEUE_STALL();

    t = Tasks_Spawn(SceneSwitch_TaskResetHeaps, sizeof(SceneSwitchPending), 0x1000, 0, NULL);
    mgr = TASK_PAYLOAD(t);
    mgr->sceneInit = sceneInitFn;
    mgr->backdropColor = color;
    mgr->reserved = 0;
}

void SaveGame_ResetToDefaults(u32 playerId)
{
    ModSave_DeleteActive(playerId);
    CpuCopy32(ACTIVE_SAVE_PTR, &gSaveGameShadow, sizeof(SaveProfile));
}

void InitSaveBuffersWithoutHooks(u32 playerId)
{
    ModSave_NewGame(ACTIVE_SAVE_PTR, playerId, FALSE);
    CpuCopy32(ACTIVE_SAVE_PTR, &gSaveGameShadow, sizeof(SaveProfile));
}

void ApplyNewGameSavePatches(void)
{
    ModSave_RunNewGameHooks(ACTIVE_SAVE_PTR);
}

void SaveGame_WipeFlashAndRewrite(void)
{
    if (!(gCoreFlags & SYS_FLAG_SAVE_UNAVAILABLE)) {
        ModSave_SaveIfDirty();
    }
}

void SaveGame_GrantFullCompletionLoaded(void) { ModSave_Complete(ACTIVE_SAVE_PTR, FALSE); }

s32 SaveGame_WriteIfChanged(void)
{
    if (ACTIVE_PLAY_MODE != GAME_MODE_MP_STORY_COOP || gStageData.playerIndex == PLAYER_SLOT_A) {
        return ModSave_SaveIfDirty() ? 0 : -1;
    }

    return 0;
}

s16 SaveGame_LoadFromFlash(void) { return SaveGame_LoadNewestSector(); }

bool16 SaveGame_ExistsOnFlash(void)
{
    if (gCoreFlags & SYS_FLAG_SAVE_UNAVAILABLE) {
        return FALSE;
    }

    return ModSave_Exists() ? TRUE : FALSE;
}

void SaveGame_UnlockCharacters(u8 characterMask)
{
    ModSave_UnlockCharacterBits(characterMask);

    MpLobby_SetLinkGraceFrames(60);

    if ((ACTIVE_PLAY_MODE == GAME_MODE_MP_STORY_COOP) && (gStageData.playerIndex != PLAYER_SLOT_A)) {
        return;
    }

    ModSave_SaveIfDirty();
}

/* Sets a "Chao-Bit", which represents it being collected in the current zone. */
void SaveGame_MarkChaoCollected(u16 chaoIndex) { ModSave_SetChao((u16)gStageData.zone, chaoIndex); }

/* Gets a "Chao-Bit", which represents it (not) being collected. */
u16 SaveGame_IsChaoCollected(u16 ZoneIndex, u16 chaoIndex) { return ModSave_GetChao(ZoneIndex, chaoIndex); }

/* Gets the number of Chao collected in ZONE_LOOP_VAR 'zoneIndex'. */
s16 SaveGame_CountZoneChao(u16 zoneIndex) { return ModSave_GetChaoCount(zoneIndex); }

void SceneSwitch_TaskRunCallback(void)
{
    SceneSwitchPending *mgr = TASK_PAYLOAD(gRunningTask);

    NoArgCallback func = mgr->sceneInit;

    Tasks_Kill(gRunningTask);

    func();
}

s32 SaveGame_WriteToFlash(void)
{
    bool32 ok = ModSave_Save();
    CpuCopy32(ACTIVE_SAVE_PTR, &gSaveGameShadow, sizeof(SaveProfile));
    return ok ? 0 : -1;
}

s16 SaveGame_LoadNewestSector(void)
{
    bool32 ok = ModSave_Load();
    CpuCopy32(ACTIVE_SAVE_PTR, &gSaveGameShadow, sizeof(SaveProfile));
    return ok ? 0 : -1;
}

bool16 SaveGame_HasUnsavedChanges(void) { return ModSave_IsDirty() ? TRUE : FALSE; }

u32 SaveGame_SumSectorWords(SaveSectorImage *sector)
{
    u8 *ptr = (u8 *)sector;

    u32 checkSum = 0;
    u32 i = 0;

    u32 size = (sizeof(SaveSectorImage) - sizeof(sector->checksum));

    for (; i < size; i += sizeof(u32)) {
        checkSum += *((u32 *)(ptr + i));
    }

    return checkSum;
}
