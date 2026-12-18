#include "global.h"

/*
 * Portable C data & cross-file pointer tables parked here until Step T6 moves
 * their target tables out of compiled C (extracted/data/data_*.c).
 * Dead GBA Single-Pak MultiBoot ARM slave binaries were removed in Step T5.
 */

const u16 kSinglePakTransferTextAnims[6][3] = {
    { 0x03EF, 0x0000, 0x2E }, // ANIMATION_TITLE_PRESS_START_JP
    { 0x03F1, 0x0000, 0x1E }, // ANIMATION_TITLE_PRESS_START_EN
    { 0x03F2, 0x0000, 0x22 }, // ANIMATION_TITLE_PRESS_START_DE
    { 0x03F3, 0x0000, 0x2E }, // ANIMATION_TITLE_PRESS_START_FR
    { 0x03F4, 0x0000, 0x1E }, // ANIMATION_TITLE_PRESS_START_ES
    { 0x03F5, 0x0000, 0x1E }, // ANIMATION_TITLE_PRESS_START_IT
};

const u16 kSinglePakVsLobbyRowAnims[4] = {
    0x0000,
    0x0146,
    0x01E9,
    0x028C,
};

const u32 kSpriteAssetSetAnchor[] = { 0 };

/* ---- Cross-file pointer tables into Step T6 files (moved from data3.c) ---- */

extern const u8 kPlatformPathZone0Path0[];
extern const u8 kPlatformPathZone0Path1[];
extern const u8 kPlatformPathZone1Path0[];
extern const u8 kPlatformPathZone1Path1[];
extern const u8 kPlatformPathZone2Path0[];
extern const u8 kPlatformPathZone2Path1[];
extern const u8 kPlatformPathZone2Path2[];
extern const u8 kPlatformPathZone2Path3[];
extern const u8 kPlatformPathZone2Path4[];
extern const u8 kPlatformPathZone2Path5[];
extern const u8 kPlatformPathZone2Path6[];
extern const u8 kPlatformPathZone2Path7[];
extern const u8 kPlatformPathZone2Path8[];
extern const u8 kPlatformPathZone2Path9[];
extern const u8 kPlatformPathZone3Path0[];
extern const u8 kPlatformPathZone3Path1[];
extern const u8 kPlatformPathZone4Path0[];
extern const u8 kPlatformPathZone4Path1[];
extern const u8 kPlatformPathZone5Path0[];
extern const u8 kPlatformPathZone5Path1[];
extern const u8 kPlatformPathZone5Path2[];
extern const u8 kPlatformPathZone5Path3[];
extern const u8 kPlatformPathZone5Path4[];
extern const u8 kPlatformPathZone5Path5[];
extern const u8 kPlatformPathZone5Path6[];
extern const u8 kPlatformPathZone5Path7[];
extern const u8 kPlatformPathZone5Path8[];
extern const u8 kPlatformPathZone5Path9[];
extern const u8 kPlatformPathZone5Path10[];
extern const u8 kPlatformPathZone5Path11[];
extern const u8 kPlatformPathZone5Path12[];
extern const u8 kPlatformPathZone5Path13[];
extern const u8 kPlatformPathZone5Path14[];
extern const u8 kPlatformPathZone5Path15[];
extern const u8 kPlatformPathZone5Path16[];
extern const u8 kPlatformPathZone5Path17[];
extern const u8 kPlatformPathZone5Path18[];
extern const u8 kPlatformPathZone5Path19[];
extern const u8 kPlatformPathZone5Path20[];
extern const u8 kPlatformPathZone5Path21[];
extern const u8 kPlatformPathZone5Path22[];
extern const u8 kPlatformPathZone5Path23[];
extern const u8 kPlatformPathZone5Path24[];
extern const u8 kPlatformPathZone5Path25[];
extern const u8 kPlatformPathZone5Path26[];
extern const u8 kPlatformPathZone5Path27[];
extern const u8 kPlatformPathZone6Path0[];
extern const u8 kPlatformPathZone6Path1[];

extern const u8 kStageControllerWaterEntry0[];
extern const u8 kStageControllerWaterEntry1[];
extern const u8 kStageControllerWaterEntry2[];
extern const u8 kStageControllerWaterEntry3[];
extern const u8 kStageControllerWaterEntry4[];
extern const u8 kStageControllerWaterEntry5[];
extern const u8 kStageControllerWaterEntry6[];
extern const u8 kStageControllerWaterEntry7[];

extern const u8 kBgPaletteAnimSet0Entries[];
extern const u8 kBgPaletteAnimSet1Entries[];
extern const u8 kBgPaletteAnimSet2Entries[];
extern const u8 kBgPaletteAnimSet3Entries[];
extern const u8 kBgPaletteAnimSet4Entries[];
extern const u8 kBgPaletteAnimSet5Entries[];
extern const u8 kBgPaletteAnimSet6Entries[];
extern const u8 kBgPaletteAnimSet8Entries[];
extern const u8 kBgPaletteAnimSet11Entries[];
extern const u8 kBgPaletteAnimSet20Entries[];

extern const u8 kVsMatchupBgPaletteSlot0[];
extern const u8 kVsMatchupBgPaletteSlot1[];
extern const u8 kVsMatchupBgPaletteSlot2[];
extern const u8 kVsMatchupBgPaletteSlot3[];
extern const u8 kVsMatchupBgPaletteSlot4[];
extern const u8 kVsMatchupBgPaletteSlot5[];
extern const u8 kVsMatchupBgPaletteSlot6[];
extern const u8 kVsMatchupBgPaletteSlot7[];
extern const u8 kVsMatchupBgPaletteSlot8[];
extern const u8 kVsMatchupBgPaletteSlot9[];
extern const u8 kVsMatchupBgPaletteSlot10[];
extern const u8 kVsMatchupBgPaletteSlot11[];
extern const u8 kVsMatchupBgPaletteSlot12[];
extern const u8 kNewGameOpeningSpeakerCountSlot0[];
extern const u8 kNewGameOpeningSpeakerCountSlot1[];
extern const u8 kNewGameOpeningSpeakerCountSlot2[];
extern const u8 kNewGameOpeningSpeakerExtraCounts[];
extern const u8 kNewGameOpeningSpeaker0TileList[];
extern const u8 kNewGameOpeningSpeaker1TileList[];
extern const u8 kNewGameOpeningSpeaker2TileList[];
extern const u8 kNewGameOpeningSpeaker3TileList[];
extern u16 kNewGameOpeningResultPaletteSlot0[0x20];
extern u16 kNewGameOpeningResultPaletteSlot1[0x20];
extern u16 kNewGameOpeningResultPaletteSlot2[0x20];
extern const u8 kSpecialStageFlashColors[];

const void *const kPlatformPathZone0Paths[2] __attribute__((aligned(4))) = {
    (const void *)kPlatformPathZone0Path0,
    (const void *)kPlatformPathZone0Path1,
};

const void *const kPlatformPathZone1Paths[2] __attribute__((aligned(4))) = {
    (const void *)kPlatformPathZone1Path0,
    (const void *)kPlatformPathZone1Path1,
};

const void *const kPlatformPathZone2Paths[10] __attribute__((aligned(4))) = {
    (const void *)kPlatformPathZone2Path0,
    (const void *)kPlatformPathZone2Path1,
    (const void *)kPlatformPathZone2Path2,
    (const void *)kPlatformPathZone2Path3,
    (const void *)kPlatformPathZone2Path4,
    (const void *)kPlatformPathZone2Path5,
    (const void *)kPlatformPathZone2Path6,
    (const void *)kPlatformPathZone2Path7,
    (const void *)kPlatformPathZone2Path8,
    (const void *)kPlatformPathZone2Path9,
};

const void *const kPlatformPathZone3Paths[2] __attribute__((aligned(4))) = {
    (const void *)kPlatformPathZone3Path0,
    (const void *)kPlatformPathZone3Path1,
};

const void *const kPlatformPathZone4Paths[2] __attribute__((aligned(4))) = {
    (const void *)kPlatformPathZone4Path0,
    (const void *)kPlatformPathZone4Path1,
};

const void *const kPlatformPathZone5Paths[28] __attribute__((aligned(4))) = {
    (const void *)kPlatformPathZone5Path0,
    (const void *)kPlatformPathZone5Path1,
    (const void *)kPlatformPathZone5Path2,
    (const void *)kPlatformPathZone5Path3,
    (const void *)kPlatformPathZone5Path4,
    (const void *)kPlatformPathZone5Path5,
    (const void *)kPlatformPathZone5Path6,
    (const void *)kPlatformPathZone5Path7,
    (const void *)kPlatformPathZone5Path8,
    (const void *)kPlatformPathZone5Path9,
    (const void *)kPlatformPathZone5Path10,
    (const void *)kPlatformPathZone5Path11,
    (const void *)kPlatformPathZone5Path12,
    (const void *)kPlatformPathZone5Path13,
    (const void *)kPlatformPathZone5Path14,
    (const void *)kPlatformPathZone5Path15,
    (const void *)kPlatformPathZone5Path16,
    (const void *)kPlatformPathZone5Path17,
    (const void *)kPlatformPathZone5Path18,
    (const void *)kPlatformPathZone5Path19,
    (const void *)kPlatformPathZone5Path20,
    (const void *)kPlatformPathZone5Path21,
    (const void *)kPlatformPathZone5Path22,
    (const void *)kPlatformPathZone5Path23,
    (const void *)kPlatformPathZone5Path24,
    (const void *)kPlatformPathZone5Path25,
    (const void *)kPlatformPathZone5Path26,
    (const void *)kPlatformPathZone5Path27,
};

const void *const kPlatformPathZone6Paths[2] __attribute__((aligned(4))) = {
    (const void *)kPlatformPathZone6Path0,
    (const void *)kPlatformPathZone6Path1,
};

const void *const kPlatformPathZoneTable[7] __attribute__((aligned(4))) = {
    (const void *)kPlatformPathZone0Paths,
    (const void *)kPlatformPathZone1Paths,
    (const void *)kPlatformPathZone2Paths,
    (const void *)kPlatformPathZone3Paths,
    (const void *)kPlatformPathZone4Paths,
    (const void *)kPlatformPathZone5Paths,
    (const void *)kPlatformPathZone6Paths,
};

const void *const kStageControllerWaterData[8] __attribute__((aligned(4))) = {
    (const void *)kStageControllerWaterEntry0,
    (const void *)kStageControllerWaterEntry1,
    (const void *)kStageControllerWaterEntry2,
    (const void *)kStageControllerWaterEntry3,
    (const void *)kStageControllerWaterEntry4,
    (const void *)kStageControllerWaterEntry5,
    (const void *)kStageControllerWaterEntry6,
    (const void *)kStageControllerWaterEntry7,
};

const void *const kBgPaletteAnimSets[26] __attribute__((aligned(4))) = {
    (const void *)kBgPaletteAnimSet0Entries,
    (const void *)kBgPaletteAnimSet1Entries,
    (const void *)kBgPaletteAnimSet2Entries,
    (const void *)kBgPaletteAnimSet3Entries,
    (const void *)kBgPaletteAnimSet4Entries,
    (const void *)kBgPaletteAnimSet5Entries,
    (const void *)kBgPaletteAnimSet6Entries,
    NULL,
    (const void *)kBgPaletteAnimSet8Entries,
    NULL,
    NULL,
    (const void *)kBgPaletteAnimSet11Entries,
    NULL,
    NULL,
    NULL,
    NULL,
    NULL,
    NULL,
    NULL,
    NULL,
    (const void *)kBgPaletteAnimSet20Entries,
    NULL,
    NULL,
    NULL,
    NULL,
    NULL,
};

const void *const kVsMatchupBgPalettes[13] __attribute__((aligned(4))) = {
    (const void *)kVsMatchupBgPaletteSlot0,
    (const void *)kVsMatchupBgPaletteSlot1,
    (const void *)kVsMatchupBgPaletteSlot2,
    (const void *)kVsMatchupBgPaletteSlot3,
    (const void *)kVsMatchupBgPaletteSlot4,
    (const void *)kVsMatchupBgPaletteSlot5,
    (const void *)kVsMatchupBgPaletteSlot6,
    (const void *)kVsMatchupBgPaletteSlot7,
    (const void *)kVsMatchupBgPaletteSlot8,
    (const void *)kVsMatchupBgPaletteSlot9,
    (const void *)kVsMatchupBgPaletteSlot10,
    (const void *)kVsMatchupBgPaletteSlot11,
    (const void *)kVsMatchupBgPaletteSlot12,
};

const void *const kNewGameOpeningSpeakerSpriteCounts[4] __attribute__((aligned(4))) = {
    (const void *)kNewGameOpeningSpeakerCountSlot0,
    (const void *)kNewGameOpeningSpeakerCountSlot1,
    (const void *)kNewGameOpeningSpeakerCountSlot2,
    (const void *)kNewGameOpeningSpeakerExtraCounts,
};

const void *const kNewGameOpeningSpeakerTiles[4] __attribute__((aligned(4))) = {
    (const void *)kNewGameOpeningSpeaker0TileList,
    (const void *)kNewGameOpeningSpeaker1TileList,
    (const void *)kNewGameOpeningSpeaker2TileList,
    (const void *)kNewGameOpeningSpeaker3TileList,
};

const void *const kNewGameOpeningResultPalettes[10] __attribute__((aligned(4))) = {
    (const void *)kNewGameOpeningResultPaletteSlot0,
    (const void *)kNewGameOpeningResultPaletteSlot1,
    (const void *)kNewGameOpeningResultPaletteSlot2,
    (const void *)kSpecialStageFlashColors,
    (const void *)kSpecialStageFlashColors,
    (const void *)kSpecialStageFlashColors,
    (const void *)kSpecialStageFlashColors,
    (const void *)kSpecialStageFlashColors,
    (const void *)kSpecialStageFlashColors,
    (const void *)kSpecialStageFlashColors,
};

/* ---- C function-pointer tables (moved out of extracted/data/ in Step T6) ---- */

extern void Boss5_Create(void);
extern void Boss4_Create(void);
extern void Boss3_Create(void);
extern void Boss7_Create(void);
extern void Boss1_Create(void);
extern void Boss6_Create(void);
extern void Boss2_Create(void);
extern void Gemerl_Create(void);
extern void GoalRingImpl_Create(void);
extern void BossFinal_StartWithWatcher(void);

struct TriggerBossEntry {
    NoArgCallback fn;
    s32 minX;
    s32 maxX;
    s32 minY;
    s32 maxY;
};

const struct TriggerBossEntry kTriggerBossOrGoalConfigs[18] __attribute__((aligned(4))) = {
    { Gemerl_Create, -1, 7488, 0, 3168 },
    { Gemerl_Create, -1, 8160, 0, 2880 },
    { Gemerl_Create, -1, 12960, 0, 1632 },
    { Gemerl_Create, -1, 2400, -1, -1 },
    { Boss1_Create, -1, 2400, -1, -1 },
    { Boss2_Create, -1, -1, -1, -1 },
    { Boss3_Create, -1, -1, -1, -1 },
    { Boss4_Create, -1, 2208, -1, -1 },
    { Boss5_Create, -1, 2016, -1, -1 },
    { Boss6_Create, -1, 2496, 0, 480 },
    { Boss7_Create, -1, 1728, -1, -1 },
    { BossFinal_StartWithWatcher, -1, -1, -1, -1 },
    { NULL, 0, 0, 0, 0 },
    { NULL, 0, 0, 0, 0 },
    { NULL, 0, 0, 0, 0 },
    { NULL, 0, 0, 0, 0 },
    { NULL, 0, 0, 0, 0 },
    { GoalRingImpl_Create, -1, -1, -1, -1 },
};

extern void MainMenu_TaskEntryStorySubmenu(void);
extern void MainMenu_TaskFadeIn(void);
extern void MainMenu_TaskEntryMultiplayerSubmenu(void);
extern void MainMenu_TaskEntryTimeAttackSubmenu(void);

const void *const kMainMenuEntryTasks[6] __attribute__((aligned(4))) = {
    (const void *)MainMenu_TaskEntryStorySubmenu,
    (const void *)MainMenu_TaskFadeIn,
    (const void *)MainMenu_TaskFadeIn,
    (const void *)MainMenu_TaskFadeIn,
    (const void *)MainMenu_TaskEntryMultiplayerSubmenu,
    (const void *)MainMenu_TaskEntryTimeAttackSubmenu,
};

extern void PlayerData_Open(void);
extern void DifficultySelect_Open(void);
extern void TimeUpSetting_Open(void);
extern void LanguageSelect_Open(void);
extern void ButtonConfig_Open(void);
extern void SoundTest_Open(void);
extern void DeleteSave_Open(void);

const void *const kOptionsMenuSubScreenOpeners[7] __attribute__((aligned(4))) = {
    (const void *)PlayerData_Open,
    (const void *)DifficultySelect_Open,
    (const void *)TimeUpSetting_Open,
    (const void *)LanguageSelect_Open,
    (const void *)ButtonConfig_Open,
    (const void *)SoundTest_Open,
    (const void *)DeleteSave_Open,
};

extern void OptionsMenu_HandlePlayerDataItem(void);
extern void OptionsMenu_HandleHorizontalValueItem(void);
extern void OptionsMenu_HandleLanguageItem(void);
extern void OptionsMenu_HandleVerticalValueItem(void);
extern void OptionsMenu_WaitForSubScreenExit(void);
extern void OptionsMenu_HandleDeleteSaveItem(void);

const void *const kOptionsMenuItemHandlers[7] __attribute__((aligned(4))) = {
    (const void *)OptionsMenu_HandlePlayerDataItem,
    (const void *)OptionsMenu_HandleHorizontalValueItem,
    (const void *)OptionsMenu_HandleHorizontalValueItem,
    (const void *)OptionsMenu_HandleLanguageItem,
    (const void *)OptionsMenu_HandleVerticalValueItem,
    (const void *)OptionsMenu_WaitForSubScreenExit,
    (const void *)OptionsMenu_HandleDeleteSaveItem,
};

extern void TimeRecord_TaskFadeInTitle(void);
extern void TimeRecord_TaskInitActList(void);
extern void TimeRecord_TaskInitBossList(void);

const void *const kTimeRecordEntryTasks[5] __attribute__((aligned(4))) = {
    (const void *)TimeRecord_TaskFadeInTitle,
    (const void *)TimeRecord_TaskInitActList,
    (const void *)TimeRecord_TaskInitBossList,
    (const void *)TimeRecord_TaskInitActList,
    (const void *)TimeRecord_TaskInitBossList,
};
