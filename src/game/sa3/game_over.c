#include "global.h"
#include "platform/shared/color_store.h"
#include "core.h"
#include "color.h"
#include "flags.h"
#include "lib/m4a/m4a.h"
#include "stage_entry.h"
#include "mp_link_sync.h"
#include "game/game_over.h"
#include "game/main_menu.h"
#include "game/sa3/stage/stage.h"
#include "game/save.h"
#include "game/shared/stage/player.h"
#include "game/shared/stage/music_manager.h"
#include "game/shared/stage/player_callbacks.h"
#include "game/screen_fade.h"
#include "game/shared/stage/camera.h" // TODO: for CameraPosInt used in entities_manager.h
#include "game/shared/entities_manager.h"
#include "game/shared/rings_manager.h"

#include "constants/animations.h"
#include "constants/move_states.h"
#include "constants/songs.h"
#include "constants/zones.h"
#include "platform/shared/controls_bridge.h"
#include "platform/shared/video_config.h"
#include "platform/shared/mod_events.h"
#include "platform/shared/mod_campaign.h"
#include "platform/shared/mod_characters.h"
#include "platform/shared/mod_lua.h"
#include "platform/shared/mod_lua_screens.h"
#include "platform/shared/mod_stage_fx.h"
#include "game/game.h"
#include "game/sa3/character_select.h"

#include "lauxlib.h"

typedef struct TimeOverScreen {
    /* 0x00 */ u16 frameCounter;
    /* 0x04 */ SpriteInstance s;
    /* 0x2C */ SpriteInstance sprCaption;
    /* 0x54 */ ScreenFadeState screenFader;
} TimeOverScreen;

typedef struct VsWinRecord {
    u8 pad00;
    u8 wins;
    u8 pad02;
    u8 pad03;
} VsWinRecord;

extern VsWinRecord gVsRivalWinTally[4];

void Water_StartStageTask(s32, s32); /* extern */
extern ScreenFadeState gGameOverFade;
extern void *kStageControllerWaterData[8];

void SceneSwitch_ResetToCallback(NoArgCallback proc, ColorBits color);
void StageController_TaskSetup();
void StageController_StartMusic();
void StageController_CreateWaterTask(s16);
void StageController_TaskUpdate();
void StageController_TaskVsSyncOutcome();
void StageController_TaskVsOutcomeFade();
void StageController_TaskVsRoundEndSync();
void StageController_TaskVsRoundEndFade();
void PauseMenu_Create();
void TimeOver_Create();
void TimeOver_TaskFinish();
extern void StageController_SetVramHeapForLevel(s16);
void StageController_PrepareStageEntry();
void StageController_ResetPlayer(s16 level, s16 pid);
void TimeOver_TaskInitSprites(void);
void TimeOver_TaskSlideIn(void);
void Player_ResetTargetCandidates();
void StageController_ResetCameraAndCreate();
void TimeOver_OnDestroy(TaskNode *);
void MpSync_UpdateStartBarrier();
s16 MpSync_HandleRemoteStageEvents();
void MpSync_BuildPausePacket();
void MpSync_QueueTimerSyncEvent();
void SinglePakVsLobby_CreateResultsTask();
extern void RingBurst_CreateTask();
extern void SaveGame_LoadFromFlash();
extern void PlayerSpawn_ApplyStartPoint(s16, s16);
extern void Camera_DestroyScrollTasks(void);
extern void VsMatchup_Create(s32);
extern struct TaskNode *StageUi_Create();
extern void SinglePakHud_Create();
extern bool16 MpLobby_CheckLink();
extern void MpLobby_ResetLink();
extern void LinkError_Show();
extern void MpLobby_ResetPacketState();
extern void MpSync_QueueMapWarpEvent(u8, u8, u8);
extern void MpSync_QueueSetLivesEvent(u8 lives);
extern void Camera_Setup(u16, u8);
extern void Terrain_ResetTileCaches();
extern void VsOutcomeText_Create(s32, u8, s32);
extern void StageIntroFade_CreateFromBlack();
extern void StageIntroBanner_Create(u8);
extern void StageIntro_Create();
extern void StageIntroFade_CreateFromWhite();
extern void BgPaletteAnim_Create(u8);
extern void BossExtra_Create();
extern void TitleScreen_Relaunch(s32);
extern void DemoPlay_SpawnOverlayTask();
extern void DemoPlay_InitCreditsFadeout();
extern void Game_StartOpening();

extern void MusManager_StopAndSuspend(void);
extern void StageResults_Create(UNUSED u32, UNUSED u32, UNUSED s16, UNUSED s32);
extern void StageStats_AddLives(u16 count);

// TODO: Put these into a parameters.h file
#define GAME_OVER_HOLD_FRAMES DURATION_FRAMES(0, 7)
#define TIME_OVER_HOLD_FRAMES DURATION_FRAMES(0, 5)

static void Task_GameOverLuaBridge(void)
{
    bool32 toTitle;
    bool32 toMainMenu;
    bool32 toCharSelect;
    if (ModLuaScreens_IsOpen("game_over")) {
        return;
    }
    toTitle = ModLuaScreens_IsOpen("title");
    toMainMenu = ModLuaScreens_IsOpen("main_menu");
    toCharSelect = ModLuaScreens_IsOpen("character_select");

    TASKS_DESTROY_EVERY();
    BG_UPDATE_QUEUE_STALL();
    gBgSpriteListCount = 0;
    VRAM_COPY_QUEUE_STALL();

    SaveGame_LoadFromFlash();
    MpLobby_ResetLink();
    if (toTitle) {
        TitleScreen_Relaunch(1);
    } else if (toMainMenu) {
        MainMenu_Create(0, 0);
    } else if (toCharSelect) {
        CharSelect_Create(CHARSEL_ENTRY_STORY_SOLO);
    } else {
        Game_StartOpening();
    }
}

void GameOver_Create(void)
{
    PlayerActor *p;
    s16 pid;

    gStageData.stageState = STAGE_STATE_GAME_OVER;
    for (pid = 0; pid < MULTI_SIO_PLAYERS_MAX; pid++) {
        p = &gPlayers[pid];
        p->shieldFlags = 0;
        p->displayedShield = 0;
    }
    MusManager_StopAndSuspend();
    if (ModLuaScreens_OpenSimple("game_over", "game_over", 0, 0x2000U, NULL) != NULL) {
        Tasks_Spawn(Task_GameOverLuaBridge, 0U, 0x2001U, 0U, NULL);
    } else {
        TASKS_DESTROY_EVERY();
        BG_UPDATE_QUEUE_STALL();
        gBgSpriteListCount = 0;
        VRAM_COPY_QUEUE_STALL();
        SaveGame_LoadFromFlash();
        MpLobby_ResetLink();
        Game_StartOpening();
    }
}

void StageController_EnterResults(void)
{
    StageSession *sd = &gStageData; // for matching...
    PlayerActor *p;
    s16 resultsActIndex;
    u16 character, characterPartner;

    if (sd->stageState != STAGE_STATE_RESULTS) {
        ModEvent_StageClear();
        p = PLAYER_FROM_SLOT_A(PLAYER_SLOT_A);
        character = p->identityBits.character;
        characterPartner = PLAYER_FROM_SLOT_A(PLAYER_SLOT_B)->identityBits.character;
        if (gStageData.act == ACT_SLOT_STAGE_1 || gStageData.act == ACT_SLOT_STAGE_2 || gStageData.act == ACT_SLOT_STAGE_3 || gStageData.act == ACT_SLOT_STAGE_4) {
            resultsActIndex = -2 + gStageData.act;
        } else {
            resultsActIndex = 4;
        }
        sd->stageState = STAGE_STATE_RESULTS;

        if (gStageData.actSpKeyTaken != 0) {
            if (ACTIVE_SAVE_PTR->keyCounts[gStageData.zone] < 9) {
                ACTIVE_SAVE_PTR->keyCounts[gStageData.zone]++;
            }
        }
        StageResults_Create(character, characterPartner, resultsActIndex, 0);
    }
}

void StageStats_AddRings(s16 count)
{
    s32 oldLives, newLives;
    u16 oldRings;

    if (count > 0) {
        count = ModEvent_RingGain(count);
        if (count == 0) {
            return; /* a mod cancelled the pickup */
        }
    }
    oldRings = PLAYER_RING_TOTAL;
    PLAYER_RING_TOTAL = oldRings + count;
    if (!(LEVEL_IS_EXTRA(ACTIVE_LEVEL_ID))) {
        newLives = Div(PLAYER_RING_TOTAL, 100);
        oldLives = Div(oldRings, 100);

        if ((newLives != oldLives) && ((ACTIVE_PLAY_MODE == PLAY_MODE_SOLO) || (ACTIVE_PLAY_MODE == GAME_MODE_MP_STORY_COOP))) {
            StageStats_AddLives(1);
        }
    }
    if (ACTIVE_PLAY_MODE == PLAY_MODE_MP_ONE_CART) {
        if (PLAYER_RING_TOTAL > 255) {
            PLAYER_RING_TOTAL = 255;
        }
    } else {
        if (PLAYER_RING_TOTAL > 999) {
            PLAYER_RING_TOTAL = 999;
        }
    }
}

const u8 kStageControllerZoneSongs[COURSE_ZONE_COUNT][4]
    = { { BGM_OVERWORLD_ROUTE_99, BGM_ROUTE_99_ACT_1, BGM_ROUTE_99_ACT_2, BGM_ROUTE_99_ACT_3 },
        { BGM_OVERWORLD_SUNSET_HILL, BGM_SUNSET_HILL_ACT_1, BGM_SUNSET_HILL_ACT_2, BGM_SUNSET_HILL_ACT_3 },
        { BGM_OVERWORLD_OCEAN_BASE, BGM_OCEAN_BASE_ACT_1, BGM_OCEAN_BASE_ACT_2, BGM_OCEAN_BASE_ACT_3 },
        { BGM_OVERWORLD_TOY_KINGDOM, BGM_TOY_KINGDOM_ACT_1, BGM_TOY_KINGDOM_ACT_2, BGM_TOY_KINGDOM_ACT_3 },
        { BGM_OVERWORLD_TWINKLE_SNOW, BGM_TWINKLE_SNOW_ACT_1, BGM_TWINKLE_SNOW_ACT_2, BGM_TWINKLE_SNOW_ACT_3 },
        { BGM_OVERWORLD_CYBER_TRACK, BGM_CYBER_TRACK_ACT_1, BGM_CYBER_TRACK_ACT_2, BGM_CYBER_TRACK_ACT_3 },
        { BGM_OVERWORLD_CHAOS_ANGEL, BGM_CHAOS_ANGEL_ACT_1, BGM_CHAOS_ANGEL_ACT_2, BGM_CHAOS_ANGEL_ACT_3 } };

void StageController_StartMusic(void)
{
    s16 act;
    u16 zone;
    u16 song;
    u8 actSongs[COURSE_ZONE_COUNT][4];
    memcpy(actSongs, kStageControllerZoneSongs, sizeof(actSongs));

    act = gStageData.act;
    zone = gStageData.zone;

    if (gStageData.zone == 8) {
        song = BGM_VS_EX_BOSS;
    } else if (gStageData.zone == 7) {
        song = BGM_OVERWORLD_ALTAR_EMERALD;
    } else {
        switch (act) {
            case ACT_SLOT_SPECIAL_AREA:
                song = (gStageData.mapId == LEVEL_ID_OF(ZONE_INDEX_1, ACT_SLOT_SPECIAL_AREA)) ? BGM_CHAO_PLAYGROUND : BGM_SONIC_FACTORY;
                break;
            case ACT_SLOT_WORLD_MAP:
            case ACT_SLOT_STAGE_1:
            case ACT_SLOT_STAGE_2:
            case ACT_SLOT_STAGE_3:
                song = (actSongs[zone][act - ACT_SLOT_WORLD_MAP]);
                break;
            case ACT_SLOT_BONUS_CAPSULE:
            case ACT_SLOT_BONUS_ENEMIES:
                song = (0x4C);
                break;
            case ACT_SLOT_BOSS:
                song = (actSongs[zone][1]);
                break;
            default:
                return;
        }
    }

    MusManager_StartStageTask(song);
}

void StageController_Create(void)
{
    s16 tid;
    s32 unusedValue;
    u16 unusedWord;
    u16 unusedWord2;
    StageSession *sd = &gStageData;

    if (sd->playMode == GAME_MODE_MP_MULTI_PACK) {
        sd->ringCount = 1;
    } else {
        sd->ringCount = 0;
    }

    sd->stageClock = (u16)sd->checkpointTime;
    sd->ringCollectFxCount = 0;
    sd->specialKeyVariant = LCG_NEXT_U32() % 8u;
    sd->actSpKeyTaken = 0;
    sd->hudHidden = 0;
    sd->stageState = STAGE_STATE_INTRO;
    sd->taskStageController = Tasks_Spawn(StageController_TaskSetup, 0, 0x100U, 0U, NULL);
    sd->entitiesTask = NULL;
    sd->cheeseTask = NULL;
    sd->afterImageTask = NULL;
    sd->taskPauseMenu = NULL;
    sd->taskStageUi = NULL;
    sd->stageStatusBits = 0;
    sd->reservedB2 = 0;
    sd->platformSlotMask = 0;
    sd->springSlotMask = 0;

    for (tid = 0; tid < STAGE_TIMER_SLOTS; tid++) {
        sd->platformCountdowns[tid] = 0;
        sd->springCountdowns[tid] = 0;
        sd->wheelRaiseLevels[tid] = 0;
        sd->wheelPlatformLevels[tid] = 0;
        sd->wheelDrainSpeeds[tid] = 0;
    }

    gMpLinkSyncSession.idleTicks = 0;
    StageController_SetVramHeapForLevel(gStageData.mapId);
    StageController_CreateWaterTask(sd->mapId);

    if (ACTIVE_PLAY_MODE != PLAY_MODE_MP_ONE_CART) {
        RingBurst_CreateTask();

        if (ACTIVE_PLAY_MODE == PLAY_MODE_ATTRACT_DEMO) {
            DemoPlay_SpawnOverlayTask();
            DemoPlay_LoadInputTape(gPlayers, gStageData.zone);
        } else if (ACTIVE_PLAY_MODE == GAME_MODE_CREDITS_DEMO) {
            DemoPlay_InitCreditsFadeout();
            DemoPlay_LoadInputTape(gPlayers, gStageData.zone);
            return;
        } else {
            gStageData.taskStageUi = StageUi_Create();
        }
        StageController_StartMusic();
    } else {
        SinglePakHud_Create();
        m4aSongNumStart(BGM_VS_BGM_7);
    }
}

// NOTE: Stages with one or more water ranges in them
//       have an automated palette DMA applied in the task
//       that handles water.
// TODO: Better explanation!
void StageController_CreateWaterTask(s16 level)
{
    StageSession *sd = &gStageData;
    u16 *data = NULL;

    if (sd->playMode != PLAY_MODE_MP_ONE_CART) {
        if (ModStageFx_InitWater(level, ModStageFx_VanillaStageId(level))) {
            return;
        }
        switch (level) {
            case LEVEL_ID_OF(ZONE_INDEX_1, ACT_SLOT_STAGE_1):
                data = kStageControllerWaterData[0];
                break;
            case LEVEL_ID_OF(ZONE_INDEX_2, ACT_SLOT_STAGE_2):
                data = kStageControllerWaterData[1];
                break;
            case LEVEL_ID_OF(ZONE_INDEX_2, ACT_SLOT_STAGE_3):
                data = kStageControllerWaterData[2];
                break;
            case LEVEL_ID_OF(ZONE_INDEX_4, ACT_SLOT_STAGE_1):
                data = kStageControllerWaterData[4];
                break;
            case LEVEL_ID_OF(ZONE_INDEX_4, ACT_SLOT_STAGE_2):
                data = kStageControllerWaterData[5];
                break;
            case LEVEL_ID_OF(ZONE_INDEX_4, ACT_SLOT_BONUS_ENEMIES):
                data = kStageControllerWaterData[6];
                break;
            case LEVEL_ID_OF(ZONE_INDEX_4, ACT_SLOT_STAGE_3):
                data = kStageControllerWaterData[7];
                break;
        }

        if (data != NULL) {
            sd->waterBoxCount = data[0];
            sd->waterBoxes = (WaterBox *)&data[2];
            Water_StartStageTask(data[1] << 16 | data[1], 0);
            return;
        } else {
            sd->waterBoxCount = 0;
            sd->waterBoxes = NULL;
        }
    } else {
        sd->waterBoxCount = 0;
        sd->waterBoxes = NULL;
    }
}

void StageController_TaskSetup(void)
{
    PlayerActor *p;
    s16 pid;
    StageSession *sd = &gStageData;
    u16 characters[MULTI_SIO_PLAYERS_MAX];
    {
        int total = ModChar_GetCount();
        int nPlayable = 0;
        int idx;
        for (idx = 0; idx < total && nPlayable < MULTI_SIO_PLAYERS_MAX; idx++) {
            if (ModChar_IsPlayable(idx)) {
                characters[nPlayable++] = (u16)idx;
            }
        }
        if (nPlayable == 0) {
            characters[0] = 0;
            nPlayable = 1;
        }
        for (idx = nPlayable; idx < MULTI_SIO_PLAYERS_MAX; idx++) {
            characters[idx] = characters[idx % nPlayable];
        }
    }

    Terrain_ResetTileCaches();
    EntitiesManager_Spawn();

    if (sd->playMode != PLAY_MODE_MP_ONE_CART) {
        Rings_StartLayoutTask();
    }

    gCameraState.x = 0;
    gCameraState.y = 0;
    Camera_Setup(sd->mapId, sd->warpId);

    if (sd->playMode != PLAY_MODE_MP_ONE_CART) {
        if (sd->playMode < GAME_MODE_MP_MULTI_PACK) {
            u8 playerIndex = sd->playerIndex;
            Player_SetupSlot(playerIndex);
            Player_SetupSlot(gPlayers[playerIndex].identityBits.partnerIndex);
        } else if (sd->playMode == GAME_MODE_MP_MULTI_PACK) {
            for (pid = 0; pid < MULTI_SIO_PLAYERS_MAX; pid++) {
                Player_SetupSlot(pid);
            }
        }
        if (sd->playMode == GAME_MODE_CREDITS_DEMO) {
            BgPaletteAnim_Create(sd->zone);
            StageIntroFade_CreateFromBlack();
        } else {
            if (sd->zone < ZONE_INDEX_FINALE) {
                if (sd->act == ACT_SLOT_SPECIAL_AREA) {
                    if ((sd->mapId != LEVEL_ID_OF(ZONE_INDEX_1, ACT_SLOT_SPECIAL_AREA)) && (sd->warpId != 2)) {
                        StageIntroBanner_Create(sd->zone);
                    } else {
                        StageIntroFade_CreateFromWhite();
                    }
                } else if (sd->act == ACT_SLOT_HUB_AREA) {
                    BgPaletteAnim_Create(sd->zone + 9);
                    StageIntroFade_CreateFromWhite();
                } else if (sd->act >= ACT_SLOT_BONUS_CAPSULE) {
                    if (sd->act == ACT_SLOT_BONUS_CAPSULE) {
                        gStageData.bonusGamesPlayed[sd->zone] |= BONUS_PLAYED_CAPSULE;
                    } else {
                        gStageData.bonusGamesPlayed[sd->zone] |= BONUS_PLAYED_ENEMIES;
                    }

                    BgPaletteAnim_Create(sd->zone + 18);
                    StageIntroFade_CreateFromWhite();
                } else {
                    BgPaletteAnim_Create(sd->zone);
                    StageIntro_Create();
                }
            } else if (sd->zone == ZONE_INDEX_FINALE) {
                BgPaletteAnim_Create(sd->zone);
                StageIntro_Create();
            } else if (sd->zone == ZONE_INDEX_EXTRA) {
                BgPaletteAnim_Create(sd->zone);
                StageIntro_Create();
                BossExtra_Create();
            }
        }
    } else {
        for (pid = 0; pid < MULTI_SIO_PLAYERS_MAX; pid++) {
            if ((gMpLinkSyncSession.connectedMask >> pid) & 1) {
                s32 someIndex;
                Player_SetupSlot(pid);
                gPlayers[pid].identityBits.character = characters[pid];
                gPlayers[pid].identityBits.inputSource = (pid == gStageData.playerIndex) ? 1 : 3;
            }
        }
        StageIntroFade_CreateFromWhite();
        gStageData.stageClock = DURATION_FRAMES(3, 0);
    }
    REG_MOSAIC = 0;
    if (PLAY_MODE_IS_LINKED(ACTIVE_PLAY_MODE)) {
        MpLobby_ResetPacketState();

        if ((ACTIVE_PLAY_MODE == GAME_MODE_MP_STORY_COOP) && (gStageData.playerIndex == 0)) {
            MpSync_QueueMapWarpEvent(gStageData.mapId, gStageData.zone, gStageData.warpId);

            if (ACTIVE_PLAY_MODE == GAME_MODE_MP_STORY_COOP) {
                MpSync_QueueSetLivesEvent(gStageData.lives);
            }
        }

        gStageData.pauseOwnerMask = 0;
        gStageData.hudHidden = 0;
    }
    gRunningTask->entryFn = StageController_TaskUpdate;
}

void StageController_TaskUpdate(void)
{
    PlayerActor *localPlayer;
    PlayerActor *partnerPlayer;
    s16 prevDrainSpeed;
    s16 tid;
    s16 unusedValue;
    s16 newPlatformLevel;
    s16 elapsedTicks;
    s16 *drainSpeedPtr;
    s16 *raiseLevelPtr;
    int zero;
    s16 *platformLevelPtr;
    StageSession *sd = &gStageData;

    elapsedTicks = 0;
    gAffineSlotNext = 6;
    ModStageFx_OnUpdate();
    if ((sd->playMode > 4U) && (sd->playerIndex != 0)) {
        elapsedTicks = (u16)gLinkSioInbox->playerState.x - sd->timer;
        sd->timer = (u16)gLinkSioInbox->playerState.x;
    } else if (sd->stageState != STAGE_STATE_FROZEN) {
        sd->timer += 1;
        elapsedTicks = 1;
    }
    if (ACTIVE_PLAY_MODE != PLAY_MODE_MP_ONE_CART) {
        if (sd->stageState == STAGE_STATE_PLAYING) {
            sd->stageClock += elapsedTicks;
            if (sd->stageClock > COURSE_TIME_LIMIT - 1) {
                sd->stageClock = COURSE_TIME_LIMIT - 1;
                if ((gStageData.disableTimeLimit == 0) || (ACTIVE_PLAY_MODE == GAME_MODE_MP_MULTI_PACK)) {
                    localPlayer = &gPlayers[gStageData.playerIndex];
                    partnerPlayer = &gPlayers[localPlayer->identityBits.partnerIndex];
                    if (!(localPlayer->moveState & MOVE_FLAG_DEAD)) {
                        TimeOver_Create();

                        if (ACTIVE_PLAY_MODE == GAME_MODE_MP_STORY_COOP) {
                            MpSync_QueueTimerSyncEvent();
                            MpSync_QueueSetLivesEvent(gStageData.lives);
                        }
                        if (gStageData.zone != 8) {
                            Player_EnterStateNow(localPlayer, "shared.death");
                            if (partnerPlayer->identityBits.inputSource == 2) {
                                Player_EnterStateNow(partnerPlayer, "shared.death");
                            }
                        } else if (gStageData.playerIndex == 0) {
                            Player_EnterStateNow(localPlayer, "shared.death");
                            if (partnerPlayer->identityBits.inputSource == 2) {
                                PlayerExtraBoss_StartDeath(partnerPlayer);
                            }
                        } else {
                            Player_EnterStateNow(partnerPlayer, "shared.death");
                            partnerPlayer->moveState |= MOVE_FLAG_DEAD;
                            localPlayer->moveState |= MOVE_FLAG_DEAD;
                            PlayerExtraBoss_StartDeath(localPlayer);
                        }
                    }
                }
            }
        }
    } else {
        if (sd->stageState == STAGE_STATE_PLAYING) {
            u16 *recv = &gLinkSioInbox->handshake.packetId;
            sd->stageClock -= elapsedTicks;

            if ((sd->stageClock == DURATION_FRAMES(0, 1)) || (sd->stageClock == DURATION_FRAMES(0, 2)) || (sd->stageClock == DURATION_FRAMES(0, 3))
                || (sd->stageClock == DURATION_FRAMES(0, 4)) || (sd->stageClock == DURATION_FRAMES(0, 5)) || (sd->stageClock == DURATION_FRAMES(0, 6))
                || (sd->stageClock == DURATION_FRAMES(0, 7)) || (sd->stageClock == DURATION_FRAMES(0, 8)) || (sd->stageClock == DURATION_FRAMES(0, 9))
                || (sd->stageClock == DURATION_FRAMES(0, 10))) {
                m4aSongNumStart(SFX_VS_DING_DONG);
            }
            if ((sd->stageClock > DURATION_FRAMES(3, 0)) || (*recv == 0x600E)) {
                sd->stageClock = 0;
                gRunningTask->entryFn = StageController_TaskVsRoundEndSync;
            }
        }
        gMpLinkSyncSession.idleTicks += elapsedTicks;
        if (gMpLinkSyncSession.idleTicks > 0x1FFU) {
            gStageData.itemBoxClaimed = 0;
            gMpLinkSyncSession.idleTicks = gMpLinkSyncSession.idleTicks & 0x1FF;
            gMpLinkSyncSession.stageChoice = (gMpLinkSyncSession.stageChoice + 1) & 7;
            gMpLinkSyncSession.itemSetBit = (gMpLinkSyncSession.itemSetBit + 1) & 1;
        }
    }
    if (ACTIVE_PLAY_MODE == PLAY_MODE_MP_ONE_CART) {

    } else {
        if (gStageData.platformSlotMask != 0) {
            for (tid = 0; tid < STAGE_TIMER_SLOTS; tid++) {
                if ((gStageData.platformSlotMask >> tid) & 1) {
                    if (gStageData.platformCountdowns[tid] - elapsedTicks < 0) {
                        gStageData.platformCountdowns[tid] = 0;
                    } else {
                        gStageData.platformCountdowns[tid] -= elapsedTicks;
                    }

                    if (!(0x1F & gStageData.platformCountdowns[tid])) {
                        m4aSongNumStart(SFX_BUTTON_TIMER);
                    }
                    if (gStageData.platformCountdowns[tid] == 0) {
                        BIT_LOWER(gStageData.platformSlotMask, tid);
                    }
                }
            }
        }
        if (gStageData.springSlotMask != 0) {
            for (tid = 0; tid < STAGE_TIMER_SLOTS; tid++) {
                if (BIT_EXTRACT(gStageData.springSlotMask, tid)) {
                    if (gStageData.springCountdowns[tid] - elapsedTicks < 0) {
                        gStageData.springCountdowns[tid] = 0;
                    } else {
                        gStageData.springCountdowns[tid] -= elapsedTicks;
                    }

                    if (!(0x1F & gStageData.springCountdowns[tid])) {
                        m4aSongNumStart(SFX_BUTTON_TIMER);
                    }
                    if (gStageData.springCountdowns[tid] == 0) {
                        BIT_LOWER(gStageData.springSlotMask, tid);
                    }
                }
            }
        }

        for (tid = 0; tid < STAGE_TIMER_SLOTS; tid++) {
            platformLevelPtr = &gStageData.wheelPlatformLevels[tid];
            raiseLevelPtr = &gStageData.wheelRaiseLevels[tid];
            drainSpeedPtr = &gStageData.wheelDrainSpeeds[tid];
            if (gStageData.wheelRaiseLevels[tid] != 0) {
                prevDrainSpeed = *drainSpeedPtr;
                if (gStageData.wheelDrainSpeeds[tid] == 0) {
                    s32 drainValue = -120;
                    gStageData.wheelDrainSpeeds[tid] = drainValue;
                } else if (gStageData.wheelDrainSpeeds[tid] < 0) {
                    gStageData.wheelDrainSpeeds[tid]++;
                    if (gStageData.wheelDrainSpeeds[tid] == 0) {
                        gStageData.wheelDrainSpeeds[tid] = 1;
                    }
                } else {
                    gStageData.wheelRaiseLevels[tid] -= gStageData.wheelDrainSpeeds[tid];
                    if (gStageData.wheelDrainSpeeds[tid] < STAGE_TIMER_SLOTS) {
                        gStageData.wheelDrainSpeeds[tid] += 1;
                    }
                    zero = 0;
                    if (gStageData.wheelRaiseLevels[tid] <= zero) {
                        gStageData.wheelRaiseLevels[tid] = 0;
                        gStageData.wheelDrainSpeeds[tid] = zero;
                    }
                }
            }

            if (*raiseLevelPtr > 0x3FF) {
                *raiseLevelPtr = 0x3FF;
            }

            if (*raiseLevelPtr > *platformLevelPtr) {
                newPlatformLevel = (*platformLevelPtr += 16);
                if (*raiseLevelPtr < newPlatformLevel) {
                    *platformLevelPtr = *raiseLevelPtr;
                }
            } else if (*raiseLevelPtr < *platformLevelPtr) {
                if (*raiseLevelPtr > (*platformLevelPtr -= 16)) {
                    *platformLevelPtr = *raiseLevelPtr;
                }
            }
        }

        Player_ResetTargetCandidates();

        if ((ACTIVE_PLAY_MODE != PLAY_MODE_MP_ONE_CART) && (START_BUTTON & gKeysDown) && (ACTIVE_PLAY_MODE != PLAY_MODE_ATTRACT_DEMO)
            && (ACTIVE_PLAY_MODE != GAME_MODE_CREDITS_DEMO)
            && ((gStageData.mapId != 1) || (ACTIVE_PLAY_MODE != GAME_MODE_MP_STORY_COOP))) {
            PauseMenu_Create();
        }
    }
    if (PLAY_MODE_IS_LINKED(ACTIVE_PLAY_MODE)) {
        MpSync_UpdateStartBarrier();
        MpSync_HandleRemoteStageEvents();
    }
    if (gStageData.ringSyncCooldown != zero) {
        gStageData.ringSyncCooldown -= 1;
    }
}

void StageController_TaskVsResolveWinner(void)
{
    u8 playerOutcome = (gStageData.vsOutcomes >> (gStageData.playerIndex * 2)) & 3;
    if (playerOutcome == 2) {
        gStageData.vsWinningTeam = playerOutcome;
    } else if (playerOutcome == 0) {
        gStageData.vsWinningTeam = gStageData.playerIndex & 1;
    } else {
        gStageData.vsWinningTeam = (gStageData.playerIndex ^ 1) & 1;
    }

    gRunningTask->entryFn = StageController_TaskVsSyncOutcome;
}

void StageController_TaskVsSyncOutcome(void)
{
    s16 slot;
    s16 playerOutcome;
    u8 outcomeByte;

    if (MpLobby_CheckLink() != 0) {
        LinkError_Show();
        return;
    }
    gPlayers[gStageData.playerIndex].moveState |= MOVE_FLAG_IGNORE_INPUT;
    if (gStageData.playerIndex == PLAYER_SLOT_A) {
        gLinkSioOutbox.stageOutcome.packetId = 0x68E8;
        gLinkSioOutbox.stageOutcome.outcomeBits = gStageData.vsOutcomes;
        gLinkSioOutbox.stageOutcome.stageTimer = gStageData.stageClock;
    } else {
        struct MultiSioStageOutcomePacket *recv = &gLinkSioInbox->stageOutcome;
        struct MultiSioStageOutcomePacket *send;

        if (recv->packetId == 0x68E8) {
            gStageData.vsOutcomes = recv->outcomeBits;
            gStageData.stageClock = recv->stageTimer;
            send = &gLinkSioOutbox.stageOutcome;
            send->packetId = 0x68E8;
            send->outcomeBits = gStageData.vsOutcomes;
            send->stageTimer = gStageData.stageClock;
        }
    }

    for (slot = 0; slot < 4; slot++) {
        if (BIT_EXTRACT(gMpLinkSyncSession.connectedMask, slot)) {
            union LinkPacketBlock *recv = &gLinkSioInbox[slot];
            if (recv->stageOutcome.packetId != 0x68E8)
                return;
        }
    }

    // Similar to StageController_TaskVsResolveWinner (but without setting the task ptr), could be a macro?
    playerOutcome = (gStageData.vsOutcomes >> (gStageData.playerIndex * 2)) & 3;
    outcomeByte = playerOutcome;
    if (outcomeByte == 2) {
        gStageData.vsWinningTeam = outcomeByte;
    } else if (outcomeByte == 0) {
        gStageData.vsWinningTeam = gStageData.playerIndex & 1;
    } else {
        gStageData.vsWinningTeam = (gStageData.playerIndex ^ 1) & 1;
    }

    VsOutcomeText_Create(0, playerOutcome, 0);
    gGameOverFade.windowId = 0;
    gGameOverFade.flags = 1;
    gGameOverFade.level = 0;
    gGameOverFade.speed = Q(0.5);
    gGameOverFade.blendCtrlValue = 0xFF;
    gGameOverFade.blendAlphaValue = 0;
    ScreenFade_ApplyRegisters(&gGameOverFade);
    gStageData.platformCountdowns[7] = DURATION_FRAMES(0, 6);
    gRunningTask->entryFn = StageController_TaskVsOutcomeFade;
}

void StageController_TaskVsOutcomeFade(void)
{
    if (MpLobby_CheckLink() != 0) {
        LinkError_Show();
        return;
    }
    gPlayers[gStageData.playerIndex].moveState |= MOVE_FLAG_IGNORE_INPUT;
    if (gStageData.platformCountdowns[7]) {
        gStageData.platformCountdowns[7] -= 1;
    } else if (ScreenFade_Advance(&gGameOverFade) != FADE_STATE_ACTIVE) {
        PlayerActor *p = PLAYER_FROM_SLOT_A(PLAYER_SLOT_A);

        Player_DestroyTasks(gStageData.playerIndex);
        Player_DestroyTasks(p->identityBits.partnerIndex);
        EntitiesManager_Teardown();
        Camera_DestroyScrollTasks();
        TASKS_DESTROY_EVERY();
        BG_UPDATE_QUEUE_STALL();
        gBgSpriteListCount = 0;
        VRAM_COPY_QUEUE_STALL();
        VsMatchup_Create(1);
    }
}

void StageController_TaskVsRoundEndSync(void)
{
    s16 slot;

    gPlayers[gStageData.playerIndex].moveState |= MOVE_FLAG_IGNORE_INPUT;
    gStageData.stageState = STAGE_STATE_FINISHED;
    if (gStageData.playerIndex == 0) {
        gLinkSioOutbox.handshake.packetId = 0x600E;
        gLinkSioOutbox.handshake.connectedMask = gMpLinkSyncSession.connectedMask;
        gLinkSioOutbox.handshake.slotIndex = gStageData.vsRivalIndex;
    } else if (gLinkSioInbox->handshake.packetId == 0x600E) {
        gMpLinkSyncSession.connectedMask = gLinkSioInbox->handshake.connectedMask;
        gStageData.vsRivalIndex = gLinkSioInbox->handshake.slotIndex;
        gLinkSioOutbox.handshake.packetId = gLinkSioInbox->handshake.packetId;
        gLinkSioOutbox.handshake.connectedMask = gMpLinkSyncSession.connectedMask;
        gLinkSioOutbox.handshake.slotIndex = gStageData.vsRivalIndex;
    }

    for (slot = 0; slot < 4; slot++) {
        if (BIT_EXTRACT(gMpLinkSyncSession.connectedMask, slot)) {
            union LinkPacketBlock *recv = &gLinkSioInbox[slot];
            if ((recv->handshake.packetId != 0x600E) && (recv->handshake.packetId != 0x6001)) {
                return;
            }
        }
    }

    if (gStageData.vsRivalIndex != 0xFF) {
        if (gVsRivalWinTally[gStageData.vsRivalIndex].wins < 99) {
            gVsRivalWinTally[gStageData.vsRivalIndex].wins++;
        }
    }
    m4aSongNumStart(BGM_VS_BGM_8);
    gGameOverFade.windowId = 0;
    gGameOverFade.flags = 1;
    gGameOverFade.level = 0;
    gGameOverFade.speed = Q(0.5);
    gGameOverFade.blendCtrlValue = 0xFF;
    gGameOverFade.blendAlphaValue = 0;
    ScreenFade_ApplyRegisters(&gGameOverFade);
    gStageData.platformCountdowns[0] = DURATION_FRAMES(0, 4);
    gRunningTask->entryFn = StageController_TaskVsRoundEndFade;
}

void StageController_TaskVsRoundEndFade(void)
{
    if (MpLobby_CheckLink()) {
        LinkError_Show();
    } else {
        gPlayers[gStageData.playerIndex].moveState |= MOVE_FLAG_IGNORE_INPUT;

        if (gStageData.platformCountdowns[0] != 0) {
            gStageData.platformCountdowns[0] -= 1;
        } else if (ScreenFade_Advance(&gGameOverFade) != FADE_STATE_ACTIVE) {
            SceneSwitch_ResetToCallback(SinglePakVsLobby_CreateResultsTask, RGB16(0, 0, 0));
        }
    }
}

static const u16 kPauseMenuAnims[3][LANG_COUNT][3] = { {
                                                                [LANG_JA] = { 40, ANIMATION_PAUSE_MENU, 2 },
                                                                [LANG_EN] = { 40, ANIMATION_PAUSE_MENU, 3 },
                                                                [LANG_DE] = { 40, ANIMATION_PAUSE_MENU, 4 },
                                                                [LANG_FR] = { 40, ANIMATION_PAUSE_MENU, 5 },
                                                                [LANG_ES] = { 40, ANIMATION_PAUSE_MENU, 6 },
                                                                [LANG_IT] = { 40, ANIMATION_PAUSE_MENU, 7 },
                                                            },
                                                            {
                                                                [LANG_JA] = { 40, ANIMATION_PAUSE_MENU_CONT, 0 },
                                                                [LANG_EN] = { 40, ANIMATION_PAUSE_MENU_CONT, 1 },
                                                                [LANG_DE] = { 40, ANIMATION_PAUSE_MENU_CONT, 2 },
                                                                [LANG_FR] = { 40, ANIMATION_PAUSE_MENU_CONT, 3 },
                                                                [LANG_ES] = { 40, ANIMATION_PAUSE_MENU_CONT, 4 },
                                                                [LANG_IT] = { 40, ANIMATION_PAUSE_MENU_CONT, 5 },
                                                            },
                                                            {
                                                                [LANG_JA] = { 16, ANIMATION_PAUSE_MENU, 0 },
                                                                [LANG_EN] = { 16, ANIMATION_PAUSE_MENU, 0 },
                                                                [LANG_DE] = { 16, ANIMATION_PAUSE_MENU, 0 },
                                                                [LANG_FR] = { 16, ANIMATION_PAUSE_MENU, 0 },
                                                                [LANG_ES] = { 16, ANIMATION_PAUSE_MENU, 1 },
                                                                [LANG_IT] = { 16, ANIMATION_PAUSE_MENU, 1 },
                                                            } };

extern bool32 OverlayMenu_IsOpen(void);

static int PauseHost_IsConfigOpen(lua_State *L)
{
    lua_pushboolean(L, (OverlayMenu_IsPauseConfigOpen() || OverlayMenu_IsOpen()) ? 1 : 0);
    return 1;
}

static void TaskDestructor_PauseLuaBridge(struct TaskNode *t)
{
    if (OverlayMenu_IsPauseConfigOpen()) {
        OverlayMenu_OnPauseConfigExit();
    }
    OverlayMenu_SetPauseMenuActive(FALSE);
    gCoreFlags &= ~SYS_FLAG_GAME_PAUSED;
    if (gStageData.taskPauseMenu == t) {
        gStageData.taskPauseMenu = NULL;
    }
    gStageData.pauseOwnerMask = 0;
}

static void Task_PauseLuaBridge(void)
{
    bool32 toTitle;
    bool32 toMainMenu;
    if (ModLuaScreens_IsOpen("pause")) {
        OverlayMenu_SetPauseMenuActive(TRUE);
        if (OverlayMenu_IsPauseConfigOpen() && OverlayMenu_ConsumePauseConfigExitRequest()) {
            m4aSongNumStart(SFX_SELECT);
        }
        if (PLAY_MODE_IS_LINKED(ACTIVE_PLAY_MODE)) {
            s16 mpRes;
            bool32 shouldUnpause = FALSE;
            MpSync_BuildPausePacket();
            mpRes = MpSync_HandleRemoteStageEvents();
            if (mpRes == -1) {
                return;
            }
            if ((mpRes == 1) || (gStageData.stageState != STAGE_STATE_PLAYING)) {
                shouldUnpause = TRUE;
            } else {
                if (gStageData.pauseOwnerMask != (1 << gStageData.playerIndex)) {
                    u8 idx;
                    for (idx = 0; idx < 4; idx++) {
                        if (gStageData.pauseOwnerMask == (1 << idx)) {
                            break;
                        }
                    }
                    if (idx < 4 && gLinkSioInbox[idx].handshake.packetId != 0x68D0) {
                        shouldUnpause = TRUE;
                    }
                }
                if (gPlayers[gStageData.playerIndex].moveState & MOVE_FLAG_DEAD) {
                    shouldUnpause = TRUE;
                }
            }
            if (shouldUnpause) {
                ModLuaScreens_Close("pause");
            } else {
                return;
            }
        } else {
            return;
        }
    }
    toTitle = ModLuaScreens_IsOpen("title");
    toMainMenu = ModLuaScreens_IsOpen("main_menu");
    if (toTitle || toMainMenu) {
        OverlayMenu_SetPauseMenuActive(FALSE);
        gCoreFlags &= ~SYS_FLAG_GAME_PAUSED;
        gStageData.taskPauseMenu = NULL;
        gStageData.pauseOwnerMask = 0;
        if (gStageData.act != 10) {
            PlayerActor *p = &gPlayers[gStageData.playerIndex];
            Player_DestroyTasks(gStageData.playerIndex);
            Player_DestroyTasks(p->identityBits.partnerIndex);
            EntitiesManager_Teardown();
            Camera_DestroyScrollTasks();
        }
        SaveGame_WriteIfChanged();
        TASKS_DESTROY_EVERY();
        BG_UPDATE_QUEUE_STALL();
        gBgSpriteListCount = 0;
        VRAM_COPY_QUEUE_STALL();
        if (toTitle) {
            TitleScreen_Relaunch(1);
        } else if (ACTIVE_PLAY_MODE == PLAY_MODE_TIME_TRIAL) {
            MainMenu_Create(0, 2U);
        } else if (ACTIVE_PLAY_MODE == PLAY_MODE_BOSS_TIME_TRIAL) {
            MainMenu_Create(0, 3U);
        } else {
            MainMenu_Create(0, 0);
        }
        return;
    }
    OverlayMenu_SetPauseMenuActive(FALSE);
    gCoreFlags &= ~SYS_FLAG_GAME_PAUSED;
    gStageData.taskPauseMenu = NULL;
    gStageData.pauseOwnerMask = 0;
    m4aMPlayContinue(gMPlayTable->info);
    m4aSongNumStop(SFX_PAUSE);
    Tasks_Kill(gRunningTask);
}

void PauseMenu_Create(void)
{
    u8 zone, actType;
    s32 menuKind;
    const char *mode;
    struct TaskNode *bt;
    lua_State *L;
    int paramsRef = LUA_NOREF;
    u16 initInput;

    if (gStageData.taskPauseMenu != NULL) {
        return;
    }
    if (8 & gKeysDown) {
        if (gStageData.stageState != STAGE_STATE_PLAYING) {
            return;
        }
        if (gStageData.hudHidden != 0) {
            return;
        }
        if (gPlayers[gStageData.playerIndex].moveState & MOVE_FLAG_DEAD) {
            return;
        }
    }

    if (PLAY_MODE_IS_SOLO(ACTIVE_PLAY_MODE)) {
        if (gStageData.act == 0xA) {
            if (ModCampaign_HasWorldCollectible(gStageData.zone) || (gStageData.specialStageFromMenu == 1)) {
                menuKind = 0;
            } else {
                menuKind = 2;
            }
        } else if ((gStageData.zone > 6U) || (gStageData.act == 8) || (gStageData.act == 9) || (gStageData.act == 1)
                   || (gStageData.act == 2)) {
            menuKind = 2;
        } else {
            Game_DecodeStageId(gStageData.mapId, &zone, &actType);
            if (ACTIVE_PLAY_MODE == PLAY_MODE_TIME_TRIAL || ACTIVE_PLAY_MODE == PLAY_MODE_BOSS_TIME_TRIAL) {
                menuKind = 1;
            } else {
                if (ACTIVE_SAVE_PTR->stageClearBits[zone] & actType) {
                    menuKind = 0;
                } else {
                    menuKind = 2;
                }
            }
        }
    } else {
        menuKind = 2;
    }

    /* Pre-register GBA second-choice palette swap (colors 9-11 <-> 12-14) for pause.lua */
    if (menuKind != 2) {
        struct {
            SpriteInstance s;
            HitboxSlot extraHitboxes[15];
        } tmp;
        u8 lang = ACTIVE_SAVE_PTR->language;
        if (lang >= LANG_COUNT) {
            lang = LANG_EN;
        }
        memset(&tmp, 0, sizeof(tmp));
        tmp.s.animId = kPauseMenuAnims[menuKind][lang][1];
        tmp.s.variant = kPauseMenuAnims[menuKind][lang][2];
        tmp.s.lastAnimId = 0xFFFF;
        tmp.s.lastVariantId = -1;
        tmp.s.playbackRate = 0x10;
        tmp.s.hitboxSlots[0].index = -1;
        SpriteAnim_Step(&tmp.s);
        Sprite_SwappedColors(&tmp.s, "pause.second_choice", 9, 12, 3);
    }

    mode = (menuKind == 1) ? "time_attack" : ((menuKind == 2) ? "minimal" : "normal");
    initInput = (u16)(3 & gHeldKeys);
    /* Priority MUST be < 0xFFFFU (Tasks_IdleMainB->priority) so Tasks_Spawn links it,
     * and after pause screen (0xFFFCU) so unpause cleanup & config exit run same-frame. */
    bt = Tasks_Spawn(Task_PauseLuaBridge, 0U, 0xFFFDU, TASK_RUNS_WHILE_PAUSED, TaskDestructor_PauseLuaBridge);
    if (bt != NULL) {
        s16 i;
        gStageData.taskPauseMenu = bt;
        gCoreFlags |= SYS_FLAG_GAME_PAUSED;
        for (i = 0; i < 4; i++) {
            MPlayStop(gMPlayTable[i].info);
        }
        if (gStageData.pauseOwnerMask == 0) {
            BIT_ASSIGN_ONLY(gStageData.pauseOwnerMask, gStageData.playerIndex);
        }
        OverlayMenu_SetPauseMenuActive(TRUE);
        L = ModLua_State();
        if (L != NULL) {
            lua_createtable(L, 0, 5);
            lua_pushstring(L, mode);
            lua_setfield(L, -2, "mode");
            lua_pushinteger(L, (lua_Integer)menuKind);
            lua_setfield(L, -2, "mode_id");
            lua_pushinteger(L, (lua_Integer)initInput);
            lua_setfield(L, -2, "init_input");
            lua_pushboolean(L, PLAY_MODE_IS_LINKED(ACTIVE_PLAY_MODE) ? 1 : 0);
            lua_setfield(L, -2, "is_multiplayer");
            lua_pushcfunction(L, PauseHost_IsConfigOpen);
            lua_setfield(L, -2, "_is_config_open");
            paramsRef = luaL_ref(L, LUA_REGISTRYINDEX);
        }
        if (ModLuaScreens_Open("pause", paramsRef, 0xFFFCU, NULL) != NULL) {
            return;
        }
        Tasks_Kill(bt);
        m4aMPlayContinue(gMPlayTable->info);
    }
}

void TimeOver_Create(void)
{
    PlayerActor *p;
    s16 unusedSlot;
    s16 pid;
    u16 unusedWord;
    TimeOverScreen *timeOver;

    timeOver = TASK_PAYLOAD(Tasks_Spawn(TimeOver_TaskInitSprites, sizeof(TimeOverScreen), 0x2000U, 0U, TimeOver_OnDestroy));
    timeOver->frameCounter = 0;

    for (pid = 0; pid < 4; pid++) {
        p = &gPlayers[pid];
        p->shieldFlags = 0;
        p->displayedShield = 0;
        PlayerBoost_Cancel(p);
    }

    gStageData.checkpointTime = 0;
    gStageData.hadTimeOver = 1;
}

void TimeOver_TaskInitSprites()
{
    TimeOverScreen *timeOver = TASK_PAYLOAD(gRunningTask);
    SpriteInstance *s, *s2;

    if (gStageData.stageState == STAGE_STATE_FINISHED) {
        Tasks_Kill(gRunningTask);
        return;
    }

    Platform_BeginHudPass();
    s = &timeOver->s;
    s->animId = 1427;
    s->variant = 2;
    s->oamOrderBits = 0;
    s->x = 0;
    s->y = DISPLAY_CENTER_Y;
    s->scriptPos = 0;
    s->qFrameTimer = 0;
    s->lastVariantId = -1;
    s->playbackRate = SPRITE_PLAYBACK_RATE(1.0);
    s->hitboxSlots[0].index = -1;
    s->frameFlags = 0;

    s = &timeOver->sprCaption;
    s->animId = 1427;
    s->variant = 1;
    s->oamOrderBits = 0;
    s->x = 0;
    s->y = DISPLAY_CENTER_Y;
    s->scriptPos = 0;
    s->qFrameTimer = 0;
    s->lastVariantId = -1;
    s->playbackRate = SPRITE_PLAYBACK_RATE(1.0);
    s->hitboxSlots[0].index = -1;
    s->frameFlags = 0;
    Platform_EndHudPass();

    gRunningTask->entryFn = TimeOver_TaskSlideIn;
}

void TimeOver_TaskSlideIn()
{
    SpriteInstance *s;
    u16 unusedWord;
    u16 unusedWord2;
    u16 timeTxtX;

    TimeOverScreen *timeOver = TASK_PAYLOAD(gRunningTask);

    if (gStageData.stageState == STAGE_STATE_FINISHED) {
        Tasks_Kill(gRunningTask);
        return;
    }
    if (timeOver->frameCounter == 4) {
        m4aSongNumStart(SFX_TIME_OVER);
    }
    if (++timeOver->frameCounter >= TIME_OVER_HOLD_FRAMES) {
        gRunningTask->entryFn = TimeOver_TaskFinish;
        return;
    }
    Platform_BeginHudPass();
    if (DISPLAY_WIDTH == 240) {
        timeTxtX = timeOver->frameCounter;
        if (timeTxtX > DISPLAY_CENTER_X) {
            timeTxtX = DISPLAY_CENTER_X;
        }
    } else {
        u32 scaledX = ((u32)timeOver->frameCounter * (u32)DISPLAY_CENTER_X) / 120u;
        timeTxtX = (scaledX > (u32)DISPLAY_CENTER_X) ? DISPLAY_CENTER_X : (u16)scaledX;
    }
    if (timeOver->frameCounter > 3U) {
        s = &timeOver->s;
        s->x = timeTxtX;
        s->y = DISPLAY_CENTER_Y;
        SpriteAnim_Step(s);
        SpriteDraw_Emit(s);
        s = &timeOver->sprCaption;
        s->x = DISPLAY_WIDTH - timeTxtX;
        s->y = DISPLAY_CENTER_Y;
        SpriteAnim_Step(s);
        SpriteDraw_Emit(s);
    }
    Platform_EndHudPass();
}

void TimeOver_TaskFinish(void)
{
    PlayerActor *p, *partner;

    p = PLAYER_FROM_SLOT_A(PLAYER_SLOT_A);
    partner = PLAYER_FROM_SLOT_A(PLAYER_SLOT_B);
    p->hurtGraceFrames = 0;
    partner->hurtGraceFrames = 0;
    if (ACTIVE_PLAY_MODE == GAME_MODE_MP_MULTI_PACK) {
        gStageData.stageState = STAGE_STATE_FINISHED;
        gStageData.vsOutcomes = 0xAA;
        gStageData.taskStageController->entryFn = StageController_TaskVsResolveWinner;
    }
    Tasks_Kill(gRunningTask);
}

void StageController_WarpToZoneAct1(u8 zone)
{
    gStageData.zone = zone;
    gStageData.act = 1;
    ACTIVE_LEVEL_ID = 1;
    SceneSwitch_ResetToCallback(StageController_PrepareStageEntry, 0x7FFF);
}

void StageController_DestroyPlayersAndCamera(void)
{
    PlayerActor *p;

    p = &gPlayers[gStageData.playerIndex];
    Player_DestroyTasks(gStageData.playerIndex);
    if (p->identityBits.partnerIndex != gStageData.playerIndex) {
        Player_DestroyTasks(p->identityBits.partnerIndex);
    }
    EntitiesManager_Teardown();
    Camera_DestroyScrollTasks();
}

void StageController_NoopA(void) { }

void StageController_NoopB(void) { }

void StageController_NoopC(void) { }

void StageStats_AddLives(u16 count)
{
    count = (u16)ModEvent_LifeGain((s16)count);
    if (count == 0) {
        return; /* a mod cancelled the extra life */
    }
    if ((u16)(count += gStageData.lives) > 255) {
        gStageData.lives = 255;
    } else {
        gStageData.lives = count;
    }

    // Music manager reset (plays the 1-Up fanfare)
    gMusManagerRequests.oneUpJingleRequest = 0x10;
}

void StageStats_AddLivesSilently(u16 count)
{
    if ((u16)(count += gStageData.lives) > 255) {
        gStageData.lives = 255;
    } else {
        gStageData.lives = count;
    }
}

void StageAudio_PlaySong(u16 song)
{
    if (ACTIVE_PLAY_MODE != GAME_MODE_CREDITS_DEMO) {
        m4aSongNumStart(song);
    }
}

void StageAudio_PlaySongOrContinue(u16 song)
{
    if (ACTIVE_PLAY_MODE != GAME_MODE_CREDITS_DEMO) {
        m4aSongNumStartOrContinue(song);
    }
}

void StageAudio_StopSong(u16 song)
{
    if (ACTIVE_PLAY_MODE != GAME_MODE_CREDITS_DEMO) {
        m4aSongNumStop(song);
    }
}

void StageController_SetVramHeapForLevel(s16 level) { }

void StageController_PrepareStageEntry(void)
{
    s16 level = ACTIVE_LEVEL_ID;

    gStageData.timer = 0;
    gStageData.lastCheckpointId = 0;
    StageController_ResetPlayer(level, PLAYER_SLOT_A);
    StageController_ResetPlayer(level, PLAYER_SLOT_B);
    StageController_ResetPlayer(level, PLAYER_SLOT_C);
    StageController_ResetPlayer(level, PLAYER_SLOT_D);

    if (ACTIVE_PLAY_MODE != GAME_MODE_CREDITS_DEMO) {
        m4aMPlayAllStop();
    }

    StageController_ResetCameraAndCreate();
}

void StageController_PrepareAllPlayersEntry(void)
{
    s16 unusedSlot;
    s16 pid;
    s32 unusedValue;
    u16 unusedWord;
    s16 level = ACTIVE_LEVEL_ID;

    gStageData.timer = 0;
    gStageData.lastCheckpointId = 0;
    for (pid = 0; pid < 4; pid++) {
        StageController_ResetPlayer(level, pid);
    }

    m4aMPlayAllStop();
    StageController_ResetCameraAndCreate();
}

void StageController_ResetCameraAndCreate(void)
{
    CpuFill32(0, &gCameraState, sizeof(gCameraState));
    StageController_Create();
}

void TimeOver_OnDestroy(TaskNode *t)
{
    TimeOverScreen *timeOver = TASK_PAYLOAD(t);

}

void StageController_ResetPlayer(s16 level, s16 pid)
{
    PlayerActor *p = &gPlayers[pid];

    // Save important indices
    u32 partnerIndex = p->identityBits.partnerIndex;
    u32 character = p->identityBits.character;
    u32 someIndex = p->identityBits.inputSource;

    // Clear PlayerActor struct
    CpuFill32(0, p, sizeof(PlayerActor));

    // Restore important indices
    p->identityBits.partnerIndex = partnerIndex;
    p->identityBits.character = character;
    p->identityBits.inputSource = someIndex;

    PlayerSpawn_ApplyStartPoint(level, pid);
}
