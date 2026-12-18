#include "global.h"
#include "core.h"
#include "flags.h"
#include "malloc_ewram.h"
#include "mp_link_sync.h"
#include "game/ring_burst.h"
#include "data/sprite_tables.h"
#include "game/main_menu.h"
#include "game/save.h"
#include "game/sa3/character_select.h"
#include "game/sa3/cutscenes/opening.h"
#include "game/sa3/stage/stage.h"
#include "game/sa3/title_screen.h"
#include "game/shared/stage/tilemap_table.h"
#include "platform/shared/mod_loader.h"
#include "platform/shared/mod_save.h"
#include "platform/shared/mod_sprites.h"

void Game_InitAndLoadSave(void);
void Game_TaskLaunchIntro(void);
void Game_StartLanguageSelect(void);
void Game_ResetDisplayState(void);
void SaveGame_GrantFullCompletionLoaded(void);
void SaveGame_LoadFromFlash(void);
void DemoPlay_BeginAttractSession(void);
void OptionsMenu_Create(s16 param0);
void LinkLobby_StartSession(s16 param0);
void TitleScreen_Relaunch(u8 param0);
bool16 SaveGame_ExistsOnFlash(void);
s32 SaveGame_WriteToFlash(void);
bool16 SaveGame_HasUnsavedChanges(void);
VsOpponentRecord *SaveGame_FindOrAddVsRecord(u32 param0, u16 *param1);
void SaveGame_ResetToDefaults(s32 param0);
void InitSaveBuffersWithoutHooks(u32 playerId);
void ApplyNewGameSavePatches(void);
void MpLobby_SetLinkGraceFrames(u8 param0);

// ref to this inside kOptionsMenuSubScreenOpeners[]
void LanguageSelect_Open(u16 param0, s32 param2, s32 param3);

extern u16 kGameMedalTimeThresholds[][2];

void Game_BootInit(void)
{
    gTilemapTable = POINTER_HIGH_BIT_SENTINEL;
    gSpriteTableBase = POINTER_HIGH_BIT_SENTINEL;
    Game_InitAndLoadSave();
}

void Game_InitAndLoadSave(void)
{
    Game_ResetDisplayState();
    gStageData.openingSkippable = 0;
    gStageData.stageClock = 0;
    gStageData.timer = 0;
    gStageData.paletteMode = COLOR_MODE_GBA;
    gRingBurstTask = NULL;

    if (gCoreFlags & 0x100) {
        InitSaveBuffersWithoutHooks(0);
        SaveGame_GrantFullCompletionLoaded();
        Tasks_Spawn(Game_TaskLaunchIntro, 0U, 0x100U, 0U, NULL);
    } else if (SaveGame_ExistsOnFlash()) {
        SaveGame_LoadFromFlash();
        if (ModSave_RunBootHooks(ACTIVE_SAVE_PTR)) {
            SaveGame_WriteToFlash();
        }
        Tasks_Spawn(Game_TaskLaunchIntro, 0U, 0x100U, 0U, NULL);
    } else {
        InitSaveBuffersWithoutHooks(0);
        ApplyNewGameSavePatches();
        if (ModSave_RunBootHooks(ACTIVE_SAVE_PTR)) {
            SaveGame_WriteToFlash();
            Tasks_Spawn(Game_TaskLaunchIntro, 0U, 0x100U, 0U, NULL);
        } else {
            Game_StartLanguageSelect();
        }
    }
}

extern void AnimEd_Spawn(void);
void Game_TaskLaunchIntro(void)
{
    DmaFill32(3, 0, BG_CHAR_ADDR_FROM_BGCNT(2), 2 * TILE_SIZE_4BPP);
    gBgFillTiles[2] = 0;
    gBgFillRects[2][0] = 0;
    gBgFillRects[2][1] = 0;
    gBgFillRects[2][2] = 0xFF;
    gBgFillRects[2][3] = 0x40;
    gBgScrollShadow[2][0] = 0;
    gBgScrollShadow[2][1] = 0;
    gStageData.timer = 0;
    Game_ResetDisplayState();
    // REG_KEYINPUT = KEYS_MASK ^ input, so we need to invert here to create the editor on SELECT.
    if (!(REG_KEYINPUT & SELECT_BUTTON)) {
        AnimEd_Spawn();
    } else {
        OpeningRun_Create(1);
    }

    Tasks_Kill(gRunningTask);
}

void Game_StartOpening(void)
{
    Game_ResetDisplayState();
    OpeningRun_Create(1);
}

void Game_StartDemo(void) { DemoPlay_BeginAttractSession(); }

void Game_StartTitle(void)
{
    Game_ResetDisplayState();
    TitleScreen_Relaunch(1);
}

void Game_StartMainMenu(s16 highlitButton, u8 entryMode) { MainMenu_Create(highlitButton, entryMode); }

void Game_LaunchSinglePakTransfer(u16 ignoredArg)
{
    Game_ResetDisplayState();
    LinkLobby_StartSession(ignoredArg);
}

void Game_StartOptions(u16 entryMode)
{
    Game_ResetDisplayState();
    OptionsMenu_Create(entryMode);
}

void Game_LaunchStubA(void) { Game_ResetDisplayState(); }

void Game_LaunchStubB(void) { Game_ResetDisplayState(); }

void Game_StartLanguageSelect(void)
{
    Game_ResetDisplayState();
    LanguageSelect_Open(0, 0, 0);
}

void Game_LaunchStubC(void) { Game_ResetDisplayState(); }

/*
 * - Set Display Mode 0
 * - Enable BG2, OBJ (as 1D map)
 * - BG2-Screenbase-Address : BG_SCREEN_ADDR(30) (&BG_VRAM[0xF000])
 * - BG2-Charbase-Address   : BG_CHAR_ADDR(0)    (&BG_VRAM[0])
 * - Set gTilemapTable to &kTilemapRegistry (default)
 * - Set gSpriteTableBase to &kSpriteTableBundle (default)
 */
void Game_ResetDisplayState(void)
{
    gDisplayControl = DISPCNT_BG2_ON | DISPCNT_OBJ_ON | DISPCNT_OBJ_1D_MAP | DISPCNT_MODE_0;
    gBgControlRegs[2] = BGCNT_SCREENBASE(30) | BGCNT_CHARBASE(0) | BGCNT_TXT256x256 | BGCNT_16COLOR | BGCNT_PRIORITY(1);
    gTilemapTable = (TilemapAsset **)&kTilemapRegistry;
    gSpriteTableBase = ModSprite_GetTables();
    gBgPaletteShadow[1] = RGB16(31, 31, 31);
    gBgPaletteShadow[(1 * 16) + 1] = RGB16(0, 31, 0);
    gCoreFlags |= SYS_FLAG_BG_PAL_DIRTY;
}

void Game_RecordStageClear(u16 stageId)
{
    u8 zone;
    u8 actType;
    s32 zoneAcc;
    u32 medalTier;
    // TODO: Fake-match
    u8 actSlot;
    u32 levelTimer;
    s32 contZone;

    levelTimer = gStageData.stageClock;

    if (Game_DecodeStageId(stageId, &zone, &actType)) {
        ACTIVE_SAVE_PTR->stageClearBits[zone] |= actType;

        if (actType == 8) {
            if (ACTIVE_SAVE_PTR->zoneUnlockCount < zone + 2) {
                ACTIVE_SAVE_PTR->zoneUnlockCount = zone + 2;

                if (ACTIVE_SAVE_PTR->zoneUnlockCount > 9) {
                    ACTIVE_SAVE_PTR->zoneUnlockCount = 9;
                }

                contZone = ACTIVE_SAVE_PTR->resumeZone;
                zoneAcc = ACTIVE_SAVE_PTR->zoneUnlockCount;
                if ((zoneAcc - 2) > 6) {
                    zoneAcc = ZONE_INDEX_0;
                    ACTIVE_SAVE_PTR->resumeZone = zoneAcc;
                } else if ((zoneAcc - 2) > 5) {
                    zoneAcc = ZONE_INDEX_6;
                    ACTIVE_SAVE_PTR->resumeZone = zoneAcc;
                } else if ((zoneAcc - 2) >= (s32)contZone) {
                    zoneAcc += (u8)-1;
                    ACTIVE_SAVE_PTR->resumeZone = zoneAcc;
                }
            }
        }

        switch (actType) {
            case 1:
                actSlot = 0;
                break;
            case 2:
                actSlot = 1;
                break;
            case 4:
                actSlot = 2;
                break;
            case 8:
                actSlot = 3;
                break;
            default:
                actSlot = -1;
                break;
        }
        if (actSlot != (u8)-1) {
            if (levelTimer <= kGameMedalTimeThresholds[stageId][0]) {
                medalTier = 0;
            } else {
                if (levelTimer <= kGameMedalTimeThresholds[stageId][1]) {
                    medalTier = 1;
                } else {
                    medalTier = 2;
                }
            }
            if (gStageData.hadTimeOver != 0) {
                medalTier = 2;
            }
            ACTIVE_SAVE_PTR->medalBits[zone][actSlot] |= 1 << (2 - medalTier);
        }
        MpLobby_SetLinkGraceFrames(60);

        if ((ACTIVE_PLAY_MODE != GAME_MODE_MP_STORY_COOP) || (gStageData.playerIndex == 0)) {
            if (SaveGame_HasUnsavedChanges()) {
                SaveGame_WriteToFlash();
            }
        }
    }
}

void Game_RecordTimeAttackResult(u16 stageId)
{
    u8 zone;
    u8 actType;
    u16 levelTimer;
    s32 medalTier;
    s32 actSlot;

    levelTimer = (u32)gStageData.stageClock;
    if (!Game_DecodeStageId(stageId, &zone, &actType)) {
        return;
    }
    switch (actType) {
        case 1:
            actSlot = 0;
            break;
        case 2:
            actSlot = 1;
            break;
        case 4:
            actSlot = 2;
            break;
        case 8:
            actSlot = 3;
            break;
        default:
            actSlot = 0xFF;
            break;
    }
    if (actSlot != 0xFF) {
        if (levelTimer <= kGameMedalTimeThresholds[stageId][0]) {
            medalTier = 0;
        } else {
            if (levelTimer <= kGameMedalTimeThresholds[stageId][1]) {
                medalTier = 1;
            } else {
                medalTier = 2;
            }
        }

        ACTIVE_SAVE_PTR->medalBits[zone][actSlot] |= 1 << (2 - medalTier);
    }

    if (actSlot != 0xFF) {
        ModSave_InsertTimeRecord(zone, (u8)actSlot, levelTimer, gPlayers[PLAYER_SLOT_A].identityBits.character,
                                 gPlayers[PLAYER_SLOT_B].identityBits.character);
    }

    MpLobby_SetLinkGraceFrames(60);

    if (((ACTIVE_PLAY_MODE != GAME_MODE_MP_STORY_COOP) || (gStageData.playerIndex == 0))) {
        if (SaveGame_HasUnsavedChanges()) {
            SaveGame_WriteToFlash();
        }
    }
}

bool16 Game_DecodeStageId(s16 stageID, u8 *zone, u8 *actType)
{
    u8 dummyZone, dummyAct;
    if (zone == NULL) {
        zone = &dummyZone;
    }
    if (actType == NULL) {
        actType = &dummyAct;
    }
    if (stageID == LEVEL_ID_ALTAR_EMERALD) {
        *zone = 7;
        *actType = ACT_KIND_BOSS;
        return TRUE;
    } else if (stageID == LEVEL_ID_EXTRA_STAGE) {
        *zone = 8;
        *actType = ACT_KIND_BOSS;
        return TRUE;
    } else {
        *zone = (stageID - 1) / 10;

        switch ((u8)((stageID - 1) % 10)) {
            case 2: {
                *actType = ACT_KIND_ACT1;
                return TRUE;
            }
            case 3: {
                *actType = ACT_KIND_ACT2;
                return TRUE;
            }
            case 4: {
                *actType = ACT_KIND_ACT3;
                return TRUE;
            }
            case 6: {
                *actType = ACT_KIND_BOSS;
                return TRUE;
            }
            case 7: {
                *actType = ACT_KIND_CAPSULE_GAME;
                return TRUE;
            }
            case 8: {
                *actType = ACT_KIND_ENEMY_GAME;
                return TRUE;
            }
            case 9: {
                *actType = ACT_TYPE_SPECIAL_STAGE;
                return TRUE;
            }

            default:
            case 0:
            case 1:
            case 5: {
                return FALSE;
            }
        }
    }
    return FALSE;
}

void Game_RecordVsResult(void)
{
    s32 outcome;
    s8 i;
    u8 *medal;
    VsOpponentRecord *records;

    switch (gStageData.vsWinningTeam) {
        case VS_WINNER_TEAM_P1: {
            outcome = gStageData.playerIndex & 1;
        } break;

        case VS_WINNER_TEAM_P2: {
            outcome = ~gStageData.playerIndex & 1;
        } break;

        case VS_WINNER_DRAW: {
            outcome = 2;
        } break;

        default: {
        }
            return;
    }

    switch (outcome) {
        case 0: {
            if (ACTIVE_SAVE_PTR->vsWinTotal < 99) {
                ACTIVE_SAVE_PTR->vsWinTotal++;
            }
        } break;

        case 1: {
            if (ACTIVE_SAVE_PTR->vsLossTotal < 99) {
                ACTIVE_SAVE_PTR->vsLossTotal++;
            }
        } break;

        case 2: {
            if (ACTIVE_SAVE_PTR->vsDrawTotal < 99) {
                ACTIVE_SAVE_PTR->vsDrawTotal++;
            }
        } break;

        default: {
            return;
        }
    }

    for (i = 3; i >= 0; i--) {
        if (BIT_EXTRACT(gMpLinkSyncSession.connectedMask, i) && ((gStageData.playerIndex & 1) != (i & 1))) {
            records = SaveGame_FindOrAddVsRecord(gMpLinkSyncSession.opponentIds[i], gMpLinkSyncSession.opponentNames[i]);
            switch (outcome) {
                case 0: {
                    if (records->lossCount < 99) {
                        records->lossCount++;
                    }
                } break;

                case 1: {
                    if (records->wins < 99) {
                        records->wins++;
                    }
                } break;

                case 2: {
                    if (records->drawCount < 99) {
                        records->drawCount++;
                    }
                } break;
            }
        }
    }
}
