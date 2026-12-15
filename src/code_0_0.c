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

void ValidateSave(SaveGame *save);
void UnpackSaveSector(SaveGame *save, SaveSectorData *sector);
void sub_8001D58(VoidFn voidFn, u16 color);
void Task_8001FB0(void);
s32 sub_8001FD4(void);
s16 sub_8002024(void);
bool16 sub_80020F0(void);
u32 GetSaveSectorChecksum(SaveSectorData *sector);

extern void sub_802616C(u8 param0);

// TODO: Name likely inaccurate
typedef struct SaveManager {
    VoidFn func;
    u16 color;
    u8 unk6;
} SaveManager;

void Task_8000918(void)
{
    struct Task **pTask = &gCurTask;

    EwramInitHeap();

    gDispCnt = DISPCNT_OBJ_1D_MAP;

    gBgCntRegs[0] = BGCNT_CHARBASE(0) | BGCNT_SCREENBASE(7);
    gBgCntRegs[1] = BGCNT_CHARBASE(1) | BGCNT_SCREENBASE(15);
    gBgCntRegs[2] = BGCNT_CHARBASE(2) | BGCNT_SCREENBASE(23);
    gBgCntRegs[3] = BGCNT_CHARBASE(3) | BGCNT_SCREENBASE(31);

    gBldRegs.bldCnt = 0;
    gBldRegs.bldAlpha = 0;
    gBldRegs.bldY = 0;

    (*pTask)->main = Task_8001FB0;
}

void ClearSave(SaveGame *save, u32 playerId)
{
    ModSave_NewGame(save, playerId, save != &gUnknown_03000980);
}

void CompleteSave(SaveGame *save)
{
    ModSave_Complete(save, FALSE);
}

void ValidateSave(SaveGame *save)
{
    ModSave_Validate(save);
}

/* Read-only legacy GBA SaveSectorData unpacker (kept for compatibility/migration). */
void UnpackSaveSector(SaveGame *save, SaveSectorData *sector)
{
    s16 i;
    s16 j;
    s16 k;

    save->playerId = sector->playerId;

    for (i = 0; i < (s32)ARRAY_COUNT(save->playerName); i++) {
        save->playerName[i] = sector->playerName[i];
    }
    save->unk36 = 0;
    save->unlockedCharacters = sector->unlockedCharacters;
    save->unlockedZones = sector->unlockedZones;
    save->continueZone = sector->continueZone;
    save->unk5B = 0;
    save->unk5C = 0;
    save->unk5D = 0;

    for (i = 0; i < (s32)ARRAY_COUNT(save->chaoCount); i++) {
        save->chaoCount[i] = sector->chaoCount[i];
    }

    for (i = 0; i < (s32)ARRAY_COUNT(save->specialKeys); i++) {
        save->specialKeys[i] = sector->specialKeys[i];
    }

    for (i = 0; i < (s32)ARRAY_COUNT(save->unlockedStages); i++) {
        save->unlockedStages[i] = sector->unlockedStages[i];
    }

    for (i = 0; i < (s32)ARRAY_COUNT(save->collectedMedals); i++) {
        for (j = 0; j < (s32)ARRAY_COUNT(save->collectedMedals[0]); j++) {
            save->collectedMedals[i][j] = sector->collectedMedals[i][j];
        }
    }
    save->collectedEmeralds = sector->collectedEmeralds;
    save->unk34 = sector->unk62;
    save->unlockFlags = sector->unlockFlags;
    save->vsWins = sector->vsWins;
    save->vsDraws = sector->vsDraws;
    save->vsLosses = sector->vsLosses;
    save->unk63 = 0;

    for (i = 0; i < (s32)ARRAY_COUNT(save->vsRecords); i++) {
        save->vsRecords[i].slotFilled = sector->vsRecords[i].slotFilled;
        save->vsRecords[i].wins = sector->vsRecords[i].wins;
        save->vsRecords[i].draws = sector->vsRecords[i].draws;
        save->vsRecords[i].losses = sector->vsRecords[i].losses;
        save->vsRecords[i].playerId = sector->vsRecords[i].playerId;

        for (j = 0; j < (s32)ARRAY_COUNT(save->vsRecords->playerName); j++) {
            save->vsRecords[i].playerName[j] = sector->vsRecords[i].playerName[j];
        }
    }

#define Zone i
#define Act  j
#define Rank k
    for (Zone = 0; Zone < 7; Zone++) {
        for (Act = 0; Act < 4; Act++) {
            for (Rank = 0; Rank < 5; Rank++) {
                save->timeRecords.table[Zone][Act][Rank].character1 = sector->timeRecords.table[Zone][Act][Rank].character1;
                save->timeRecords.table[Zone][Act][Rank].character2 = sector->timeRecords.table[Zone][Act][Rank].character2;
                save->timeRecords.table[Zone][Act][Rank].time = sector->timeRecords.table[Zone][Act][Rank].time;
            }
        }
    }
#undef Rank
#undef Act
#undef Zone

    switch (sector->buttonConfig.jump) {
        case 1:
            save->buttonConfig.jump = A_BUTTON;
            break;
        case 2:
            save->buttonConfig.attack = A_BUTTON;
            break;
        case 4:
            save->buttonConfig.trick = A_BUTTON;
            break;
    }

    switch (sector->buttonConfig.attack) {
        case 1:
            save->buttonConfig.jump = B_BUTTON;
            break;
        case 2:
            save->buttonConfig.attack = B_BUTTON;
            break;
        case 4:
            save->buttonConfig.trick = B_BUTTON;
            break;
    }

    switch (sector->buttonConfig.trick) {
        case 1:
            save->buttonConfig.jump = R_BUTTON;
            break;
        case 2:
            save->buttonConfig.attack = R_BUTTON;
            break;
        case 4:
            save->buttonConfig.trick = R_BUTTON;
            break;
    }

    save->difficulty = sector->difficulty;
    save->disableTimeLimit = sector->disableTimeLimit;
    save->language = sector->language;
    save->unk367 = 0;
}

VsRecords *sub_8001C30(u32 playerId, u16 *playerName)
{
    VsRecords *nextRecord;
    VsRecords *currRecord;
    s8 i, j;

    for (i = 0; i < 10; i++) {
        currRecord = &LOADED_SAVE->vsRecords[i];

        if (!currRecord->slotFilled) {
            break;
        }

        if (currRecord->playerId != playerId)
            continue;

        for (j = 0; j < 6 && currRecord->playerName[j] == playerName[j]; j++) {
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
        nextRecord = &LOADED_SAVE->vsRecords[i + 1];
        currRecord = &LOADED_SAVE->vsRecords[i];
        nextRecord->playerId = currRecord->playerId;
        for (j = 0; j < (s32)ARRAY_COUNT(nextRecord->playerName); j++) {
            nextRecord->playerName[j] = currRecord->playerName[j];
        }
        nextRecord->slotFilled = currRecord->slotFilled;
        nextRecord->wins = currRecord->wins;
        nextRecord->losses = currRecord->losses;
        nextRecord->draws = currRecord->draws;
    }

    currRecord = &LOADED_SAVE->vsRecords[0];
    currRecord->playerId = playerId;
    for (i = 0; i < 6; i++) {
        currRecord[0].playerName[i] = playerName[i];
    }

    currRecord->slotFilled = 1;
    currRecord->wins = 0;
    currRecord->losses = 0;
    currRecord->draws = 0;

    return currRecord;
}

void sub_8001D58(VoidFn voidFn, u16 color)
{
    struct Task *t;
    SaveManager *mgr;

    gDispCnt &= ~(DISPCNT_OBJ_ON | DISPCNT_WIN0_ON | DISPCNT_WIN1_ON | DISPCNT_OBJWIN_ON | //
                  DISPCNT_BG0_ON | DISPCNT_BG1_ON | DISPCNT_BG2_ON | DISPCNT_BG3_ON);

    REG_DISPCNT = gDispCnt;
    BG_PLTT[0] = color;

    TasksDestroyAll();
    PAUSE_BACKGROUNDS_QUEUE();
    gBgSpritesCount = 0;
    PAUSE_GRAPHICS_QUEUE();

    t = TaskCreate(Task_8000918, sizeof(SaveManager), 0x1000, 0, NULL);
    mgr = TASK_DATA(t);
    mgr->func = voidFn;
    mgr->color = color;
    mgr->unk6 = 0;
}

void sub_8001DDC(u32 playerId)
{
    ModSave_DeleteActive(playerId);
    CpuCopy32(LOADED_SAVE, &gUnknown_03000980, sizeof(SaveGame));
}

void InitSaveBuffersWithoutHooks(u32 playerId)
{
    ModSave_NewGame(LOADED_SAVE, playerId, FALSE);
    CpuCopy32(LOADED_SAVE, &gUnknown_03000980, sizeof(SaveGame));
}

void ApplyNewGameSavePatches(void)
{
    ModSave_RunNewGameHooks(LOADED_SAVE);
}

void sub_8001E0C(void)
{
    if (!(gFlags & FLAGS_NO_FLASH_MEMORY)) {
        ModSave_SaveIfDirty();
    }
}

void CallCompleteSave(void) { ModSave_Complete(LOADED_SAVE, FALSE); }

s32 sub_8001E58(void)
{
    if (CURRENT_GAME_MODE != GAME_MODE_MP_STORY_COOP || gStageData.playerIndex == PLAYER_1) {
        return ModSave_SaveIfDirty() ? 0 : -1;
    }

    return 0;
}

s16 sub_8001E84(void) { return sub_8002024(); }

bool16 sub_8001E94(void)
{
    if (gFlags & FLAGS_NO_FLASH_MEMORY) {
        return FALSE;
    }

    return ModSave_Exists() ? TRUE : FALSE;
}

void sub_8001EEC(u8 param0)
{
    ModSave_UnlockCharacterBits(param0);

    sub_802616C(60);

    if ((CURRENT_GAME_MODE == GAME_MODE_MP_STORY_COOP) && (gStageData.playerIndex != PLAYER_1)) {
        return;
    }

    ModSave_SaveIfDirty();
}

/* Sets a "Chao-Bit", which represents it being collected in the current zone. */
void SetChaoFlag(u16 chaoIndex) { ModSave_SetChao((u16)gStageData.zone, chaoIndex); }

/* Gets a "Chao-Bit", which represents it (not) being collected. */
u16 GetChaoFlag(u16 ZoneIndex, u16 chaoIndex) { return ModSave_GetChao(ZoneIndex, chaoIndex); }

/* Gets the number of Chao collected in Zone 'zoneIndex'. */
s16 GetChaoCount(u16 zoneIndex) { return ModSave_GetChaoCount(zoneIndex); }

void Task_8001FB0(void)
{
    SaveManager *mgr = TASK_DATA(gCurTask);

    VoidFn func = mgr->func;

    TaskDestroy(gCurTask);

    func();
}

s32 sub_8001FD4(void)
{
    bool32 ok = ModSave_Save();
    CpuCopy32(LOADED_SAVE, &gUnknown_03000980, sizeof(SaveGame));
    return ok ? 0 : -1;
}

s16 sub_8002024(void)
{
    bool32 ok = ModSave_Load();
    CpuCopy32(LOADED_SAVE, &gUnknown_03000980, sizeof(SaveGame));
    return ok ? 0 : -1;
}

bool16 sub_80020F0(void) { return ModSave_IsDirty() ? TRUE : FALSE; }

u32 GetSaveSectorChecksum(SaveSectorData *sector)
{
    u8 *ptr = (u8 *)sector;

    u32 checkSum = 0;
    u32 i = 0;

    u32 size = (sizeof(SaveSectorData) - sizeof(sector->checksum));

    for (; i < size; i += sizeof(u32)) {
        checkSum += *((u32 *)(ptr + i));
    }

    return checkSum;
}
