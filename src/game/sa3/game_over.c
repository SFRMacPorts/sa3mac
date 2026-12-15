#include "global.h"
#include "platform/shared/color_store.h"
#include "core.h"
#include "color.h"
#include "flags.h"
#include "lib/m4a/m4a.h"
#include "code_0_1.h"
#include "multi_sio_stuff.h"
#include "game/game_over.h"
#include "game/main_menu.h"
#include "game/sa3/stage/stage.h"
#include "game/save.h"
#include "game/shared/stage/player.h"
#include "game/shared/stage/music_manager.h"
#include "game/shared/stage/player_callbacks.h"
#include "game/screen_fade.h"
#include "game/shared/stage/camera.h" // TODO: for CamCoord used in entities_manager.h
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

typedef struct TimeOver {
    /* 0x00 */ u16 unk0;
    /* 0x04 */ Sprite s;
    /* 0x2C */ Sprite s2;
    /* 0x54 */ ScreenFade fade;
} TimeOver;

typedef struct RectU8 {
    u8 unk0;
    u8 unk1;
    u8 unk2;
    u8 unk3;
} RectU8;

extern RectU8 gUnknown_03000970[4];

void CreateStageWaterTask(s32, s32); /* extern */
extern ScreenFade gUnknown_030010C0;
extern u8 gUnknown_080CE548[4];
extern void *gUnknown_08E2EC78[8];

void sub_8001D58(VoidFn proc, ColorRaw color);
void Task_00_8002988();
void sub_8002618();
void sub_8002838(s16);
void Task_8002BBC();
void Task_8003084();
void sub_80031C8();
void Task_8003288();
void Task_80033B8();
void sub_800341C();
void sub_8003A14();
void Task_8003C38();
extern void sub_8003E44(s16);
void sub_8003F40();
void ClearPlayerDataAndSetSpawnPos(s16 level, s16 pid);
void Task_TimeOver_InitSprites(void);
void Task_TimeOver_Update(void);
void sub_80043B8();
void ClearCameraStruct();
void TaskDestructor_80040BC(Task *);
void sub_8026478();
s16 sub_80264F0();
void sub_8026720();
void sub_802789C();
void sub_8028850();
extern void Create_gTask_03001CFC();
extern void sub_8001E84();
extern void SetPlayerSpawnPosition(s16, s16);
extern void sub_8051140(void);
extern void sub_809BFE8(s32);
extern struct Task *sub_80215A0();
extern void CreateSinglePakStageUI();
extern bool16 sub_802610C();
extern void sub_80260F0();
extern void sub_802613C();
extern void sub_80261B0();
extern void sub_80275F0(u8, u8, u8);
extern void sub_8027878(u8 lives);
extern void InitCamera(u16, u8);
extern void SA2_LABEL(sub_801F044)();
extern void sub_8056090(s32, u8, s32);
extern void CreateStageIntroScreenFade();
extern void sub_8056AFC(u8);
extern void CreateStageIntro();
extern void sub_8057ECC();
extern void sub_806611C(u8);
extern void CreateUltimateGemerlBoss();
extern void sub_808ADF0(s32);
extern void DemoPlay_InitSprites();
extern void sub_8053030();
extern void LaunchGameIntro();

extern void sub_80299FC(void);
extern void sub_8053284(UNUSED u32, UNUSED u32, UNUSED s16, UNUSED s32);
extern void AddLives(u16 count);

// TODO: Put these into a parameters.h file
#define GAME_OVER_SCREEN_DURATION TIME(0, 7)
#define TIME_OVER_SCREEN_DURATION TIME(0, 5)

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

    TasksDestroyAll();
    PAUSE_BACKGROUNDS_QUEUE();
    gBgSpritesCount = 0;
    PAUSE_GRAPHICS_QUEUE();

    sub_8001E84();
    sub_80260F0();
    if (toTitle) {
        sub_808ADF0(1);
    } else if (toMainMenu) {
        CreateMainMenu(0, 0);
    } else if (toCharSelect) {
        CreateCharacterSelect(CSCI_STORY_SINGLE);
    } else {
        LaunchGameIntro();
    }
}

void sub_8002414(void)
{
    Player *p;
    s16 pid;

    gStageData.unk4 = 7;
    for (pid = 0; pid < MULTI_SIO_PLAYERS_MAX; pid++) {
        p = &gPlayers[pid];
        p->unk13C = 0;
        p->unk13D = 0;
    }
    sub_80299FC();
    if (ModLuaScreens_OpenSimple("game_over", "game_over", 0, 0x2000U, NULL) != NULL) {
        TaskCreate(Task_GameOverLuaBridge, 0U, 0x2001U, 0U, NULL);
    } else {
        TasksDestroyAll();
        PAUSE_BACKGROUNDS_QUEUE();
        gBgSpritesCount = 0;
        PAUSE_GRAPHICS_QUEUE();
        sub_8001E84();
        sub_80260F0();
        LaunchGameIntro();
    }
}

void sub_8002508(void)
{
    StageData *sd = &gStageData; // for matching...
    Player *p;
    s16 var_r2;
    u16 character, characterPartner;

    if (sd->unk4 != 6) {
        ModEvent_StageClear();
        p = GET_SP_PLAYER_V0(PLAYER_1);
        character = p->charFlags.character;
        characterPartner = GET_SP_PLAYER_V0(PLAYER_2)->charFlags.character;
        if (gStageData.act == ACT_1 || gStageData.act == ACT_2 || gStageData.act == ACT_3 || gStageData.act == ACT_4) {
            var_r2 = -2 + gStageData.act;
        } else {
            var_r2 = 4;
        }
        sd->unk4 = 6;

        if (gStageData.flagSpKey != 0) {
            if (LOADED_SAVE->specialKeys[gStageData.zone] < 9) {
                LOADED_SAVE->specialKeys[gStageData.zone]++;
            }
        }
        sub_8053284(character, characterPartner, var_r2, 0);
    }
}

void AddRings(s16 count)
{
    s32 oldLives, newLives;
    u16 oldRings;

    if (count > 0) {
        count = ModEvent_RingGain(count);
        if (count == 0) {
            return; /* a mod cancelled the pickup */
        }
    }
    oldRings = RING_COUNT;
    RING_COUNT = oldRings + count;
    if (!(IS_EXTRA_STAGE(CURRENT_LEVEL))) {
        newLives = Div(RING_COUNT, 100);
        oldLives = Div(oldRings, 100);

        if ((newLives != oldLives) && ((CURRENT_GAME_MODE == GAME_MODE_SINGLE_PLAYER) || (CURRENT_GAME_MODE == GAME_MODE_MP_STORY_COOP))) {
            AddLives(1);
        }
    }
    if (CURRENT_GAME_MODE == GAME_MODE_MP_SINGLE_PACK) {
        if (RING_COUNT > 255) {
            RING_COUNT = 255;
        }
    } else {
        if (RING_COUNT > 999) {
            RING_COUNT = 999;
        }
    }
}

const u8 gUnknown_080CE52C[NUM_COURSE_ZONES][4]
    = { { MUS_OVERWORLD__ROUTE_99, MUS_ROUTE_99__ACT_1, MUS_ROUTE_99__ACT_2, MUS_ROUTE_99__ACT_3 },
        { MUS_OVERWORLD__SUNSET_HILL, MUS_SUNSET_HILL__ACT_1, MUS_SUNSET_HILL__ACT_2, MUS_SUNSET_HILL__ACT_3 },
        { MUS_OVERWORLD__OCEAN_BASE, MUS_OCEAN_BASE__ACT_1, MUS_OCEAN_BASE__ACT_2, MUS_OCEAN_BASE__ACT_3 },
        { MUS_OVERWORLD__TOY_KINGDOM, MUS_TOY_KINGDOM__ACT_1, MUS_TOY_KINGDOM__ACT_2, MUS_TOY_KINGDOM__ACT_3 },
        { MUS_OVERWORLD__TWINKLE_SNOW, MUS_TWINKLE_SNOW__ACT_1, MUS_TWINKLE_SNOW__ACT_2, MUS_TWINKLE_SNOW__ACT_3 },
        { MUS_OVERWORLD__CYBER_TRACK, MUS_CYBER_TRACK__ACT_1, MUS_CYBER_TRACK__ACT_2, MUS_CYBER_TRACK__ACT_3 },
        { MUS_OVERWORLD__CHAOS_ANGEL, MUS_CHAOS_ANGEL__ACT_1, MUS_CHAOS_ANGEL__ACT_2, MUS_CHAOS_ANGEL__ACT_3 } };

void sub_8002618(void)
{
    s16 act;
    u16 zone;
    u16 song;
    u8 actSongs[NUM_COURSE_ZONES][4];
    memcpy(actSongs, gUnknown_080CE52C, sizeof(actSongs));

    act = gStageData.act;
    zone = gStageData.zone;

    if (gStageData.zone == 8) {
        song = MUS_VS__EX_BOSS;
    } else if (gStageData.zone == 7) {
        song = MUS_OVERWORLD__ALTAR_EMERALD;
    } else {
        switch (act) {
            case ACT_SPECIAL:
                song = (gStageData.currentLevel == LEVEL_INDEX(ZONE_2, ACT_SPECIAL)) ? MUS_CHAO_PLAYGROUND : MUS_SONIC_FACTORY;
                break;
            case ACT_OVERWORLD:
            case ACT_1:
            case ACT_2:
            case ACT_3:
                song = (actSongs[zone][act - ACT_OVERWORLD]);
                break;
            case ACT_BONUS_CAPSULE:
            case ACT_BONUS_ENEMIES:
                song = (0x4C);
                break;
            case ACT_BOSS:
                song = (actSongs[zone][1]);
                break;
            default:
                return;
        }
    }

    CreateStageMusicManager(song);
}

void sub_80026BC(void)
{
    s16 tid;
    s32 temp_r0;
    u16 temp_r2;
    u16 var_r0;
    StageData *sd = &gStageData;

    if (sd->gameMode == 6) {
        sd->rings = 1;
    } else {
        sd->rings = 0;
    }

    sd->levelTimer = (u16)sd->unk24;
    sd->unkB5 = 0;
    sd->unk86 = PseudoRandom32() % 8u;
    sd->flagSpKey = 0;
    sd->unk85 = 0;
    sd->unk4 = 1;
    sd->task90 = TaskCreate(Task_00_8002988, 0, 0x100U, 0U, NULL);
    sd->taskEntitiesManager = NULL;
    sd->taskCheese = NULL;
    sd->taskAfterImages = NULL;
    sd->taskA0 = NULL;
    sd->taskA4 = NULL;
    sd->stageFlags = 0;
    sd->unkB2 = 0;
    sd->platformTimerEnableBits = 0;
    sd->springTimerEnableBits = 0;

    for (tid = 0; tid < TIMER_ID_COUNT; tid++) {
        sd->platformTimers[tid] = 0;
        sd->springTimers[tid] = 0;
        sd->unk4E[tid] = 0;
        sd->unk5E[tid] = 0;
        sd->unk6E[tid] = 0;
    }

    gUnknown_03001060.unk52 = 0;
    sub_8003E44(gStageData.currentLevel);
    sub_8002838(sd->currentLevel);

    if (CURRENT_GAME_MODE != GAME_MODE_MP_SINGLE_PACK) {
        Create_gTask_03001CFC();

        if (CURRENT_GAME_MODE == GAME_MODE_DEMO) {
            DemoPlay_InitSprites();
            DemoPlayAlloc(gPlayers, gStageData.zone);
        } else if (CURRENT_GAME_MODE == GAME_MODE_CREDITS_DEMO) {
            sub_8053030();
            DemoPlayAlloc(gPlayers, gStageData.zone);
            return;
        } else {
            gStageData.taskA4 = sub_80215A0();
        }
        sub_8002618();
    } else {
        CreateSinglePakStageUI();
        m4aSongNumStart(MUS_VS_BGM_7);
    }
}

// NOTE: Stages with one or more water ranges in them
//       have an automated palette DMA applied in the task
//       that handles water.
// TODO: Better explanation!
void sub_8002838(s16 level)
{
    StageData *sd = &gStageData;
    u16 *data = NULL;

    if (sd->gameMode != GAME_MODE_MP_SINGLE_PACK) {
        if (ModStageFx_InitWater(level, ModStageFx_VanillaStageId(level))) {
            return;
        }
        switch (level) {
            case LEVEL_INDEX(ZONE_2, ACT_1):
                data = gUnknown_08E2EC78[0];
                break;
            case LEVEL_INDEX(ZONE_3, ACT_2):
                data = gUnknown_08E2EC78[1];
                break;
            case LEVEL_INDEX(ZONE_3, ACT_3):
                data = gUnknown_08E2EC78[2];
                break;
            case LEVEL_INDEX(ZONE_5, ACT_1):
                data = gUnknown_08E2EC78[4];
                break;
            case LEVEL_INDEX(ZONE_5, ACT_2):
                data = gUnknown_08E2EC78[5];
                break;
            case LEVEL_INDEX(ZONE_5, ACT_BONUS_ENEMIES):
                data = gUnknown_08E2EC78[6];
                break;
            case LEVEL_INDEX(ZONE_5, ACT_3):
                data = gUnknown_08E2EC78[7];
                break;
        }

        if (data != NULL) {
            sd->waterRangesCount = data[0];
            sd->waterRanges = (WaterRange *)&data[2];
            CreateStageWaterTask(data[1] << 16 | data[1], 0);
            return;
        } else {
            sd->waterRangesCount = 0;
            sd->waterRanges = NULL;
        }
    } else {
        sd->waterRangesCount = 0;
        sd->waterRanges = NULL;
    }
}

void Task_00_8002988(void)
{
    Player *p;
    s16 pid;
    StageData *sd = &gStageData;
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

    SA2_LABEL(sub_801F044)();
    CreateStageEntitiesManager();

    if (sd->gameMode != GAME_MODE_MP_SINGLE_PACK) {
        CreateStageRingsManager();
    }

    gCamera.x = 0;
    gCamera.y = 0;
    InitCamera(sd->currentLevel, sd->warpId);

    if (sd->gameMode != GAME_MODE_MP_SINGLE_PACK) {
        if (sd->gameMode < GAME_MODE_MP_MULTI_PACK) {
            u8 playerIndex = sd->playerIndex;
            InitializePlayer(playerIndex);
            InitializePlayer(gPlayers[playerIndex].charFlags.partnerIndex);
        } else if (sd->gameMode == GAME_MODE_MP_MULTI_PACK) {
            for (pid = 0; pid < MULTI_SIO_PLAYERS_MAX; pid++) {
                InitializePlayer(pid);
            }
        }
        if (sd->gameMode == 2) {
            sub_806611C(sd->zone);
            CreateStageIntroScreenFade();
        } else {
            if (sd->zone < ZONE_FINAL) {
                if (sd->act == ACT_SPECIAL) {
                    if ((sd->currentLevel != LEVEL_INDEX(ZONE_2, ACT_SPECIAL)) && (sd->warpId != 2)) {
                        sub_8056AFC(sd->zone);
                    } else {
                        sub_8057ECC();
                    }
                } else if (sd->act == ACT_HUB) {
                    sub_806611C(sd->zone + 9);
                    sub_8057ECC();
                } else if (sd->act >= ACT_BONUS_CAPSULE) {
                    if (sd->act == ACT_BONUS_CAPSULE) {
                        gStageData.unkBE[sd->zone] |= 1;
                    } else {
                        gStageData.unkBE[sd->zone] |= 2;
                    }

                    sub_806611C(sd->zone + 18);
                    sub_8057ECC();
                } else {
                    sub_806611C(sd->zone);
                    CreateStageIntro();
                }
            } else if (sd->zone == ZONE_FINAL) {
                sub_806611C(sd->zone);
                CreateStageIntro();
            } else if (sd->zone == ZONE_EXTRA) {
                sub_806611C(sd->zone);
                CreateStageIntro();
                CreateUltimateGemerlBoss();
            }
        }
    } else {
        for (pid = 0; pid < MULTI_SIO_PLAYERS_MAX; pid++) {
            if ((gUnknown_03001060.unk7 >> pid) & 1) {
                s32 someIndex;
                InitializePlayer(pid);
                gPlayers[pid].charFlags.character = characters[pid];
                gPlayers[pid].charFlags.someIndex = (pid == gStageData.playerIndex) ? 1 : 3;
            }
        }
        sub_8057ECC();
        gStageData.levelTimer = TIME(3, 0);
    }
    REG_MOSAIC = 0;
    if (GAME_MODE_IS_MULTI_PLAYER(CURRENT_GAME_MODE)) {
        sub_80261B0();

        if ((CURRENT_GAME_MODE == GAME_MODE_MP_STORY_COOP) && (gStageData.playerIndex == 0)) {
            sub_80275F0(gStageData.currentLevel, gStageData.zone, gStageData.warpId);

            if (CURRENT_GAME_MODE == GAME_MODE_MP_STORY_COOP) {
                sub_8027878(gStageData.lives);
            }
        }

        gStageData.unkB9 = 0;
        gStageData.unk85 = 0;
    }
    gCurTask->main = Task_8002BBC;
}

void Task_8002BBC(void)
{
    Player *temp_r4;
    Player *temp_r5;
    s16 temp_r3_4;
    s16 tid;
    s16 temp_r0_10;
    s16 temp_r0_9;
    s16 var_sl;
    s16 *temp_r1_4;
    s16 *temp_r4_4;
    int new_var;
    s16 *temp_r6;
    StageData *sd = &gStageData;

    var_sl = 0;
    gNextFreeAffineIndex = 6;
    ModStageFx_OnUpdate();
    if ((sd->gameMode > 4U) && (sd->playerIndex != 0)) {
        var_sl = (u16)gMultiSioRecv->pat4.x - sd->timer;
        sd->timer = (u16)gMultiSioRecv->pat4.x;
    } else if (sd->unk4 != 4) {
        sd->timer += 1;
        var_sl = 1;
    }
    if (CURRENT_GAME_MODE != GAME_MODE_MP_SINGLE_PACK) {
        if (sd->unk4 == 3) {
            sd->levelTimer += var_sl;
            if (sd->levelTimer > MAX_COURSE_TIME - 1) {
                sd->levelTimer = MAX_COURSE_TIME - 1;
                if ((gStageData.unk2 == 0) || (CURRENT_GAME_MODE == GAME_MODE_MP_MULTI_PACK)) {
                    temp_r4 = &gPlayers[gStageData.playerIndex];
                    temp_r5 = &gPlayers[temp_r4->charFlags.partnerIndex];
                    if (!(temp_r4->moveState & 0x100)) {
                        sub_8003A14();

                        if (CURRENT_GAME_MODE == GAME_MODE_MP_STORY_COOP) {
                            sub_802789C();
                            sub_8027878(gStageData.lives);
                        }
                        if (gStageData.zone != 8) {
                            Player_EnterStateNow(temp_r4, "shared.death");
                            if (temp_r5->charFlags.someIndex == 2) {
                                Player_EnterStateNow(temp_r5, "shared.death");
                            }
                        } else if (gStageData.playerIndex == 0) {
                            Player_EnterStateNow(temp_r4, "shared.death");
                            if (temp_r5->charFlags.someIndex == 2) {
                                sub_80105F0(temp_r5);
                            }
                        } else {
                            Player_EnterStateNow(temp_r5, "shared.death");
                            temp_r5->moveState |= 0x100;
                            temp_r4->moveState |= 0x100;
                            sub_80105F0(temp_r4);
                        }
                    }
                }
            }
        }
    } else {
        if (sd->unk4 == 3) {
            u16 *recv = &gMultiSioRecv->pat0.unk0;
            sd->levelTimer -= var_sl;

            if ((sd->levelTimer == TIME(0, 1)) || (sd->levelTimer == TIME(0, 2)) || (sd->levelTimer == TIME(0, 3))
                || (sd->levelTimer == TIME(0, 4)) || (sd->levelTimer == TIME(0, 5)) || (sd->levelTimer == TIME(0, 6))
                || (sd->levelTimer == TIME(0, 7)) || (sd->levelTimer == TIME(0, 8)) || (sd->levelTimer == TIME(0, 9))
                || (sd->levelTimer == TIME(0, 10))) {
                m4aSongNumStart(SE_VS__DING_DONG);
            }
            if ((sd->levelTimer > TIME(3, 0)) || (*recv == 0x600E)) {
                sd->levelTimer = 0;
                gCurTask->main = Task_8003288;
            }
        }
        gUnknown_03001060.unk52 += var_sl;
        if (gUnknown_03001060.unk52 > 0x1FFU) {
            gStageData.unk8F = 0;
            gUnknown_03001060.unk52 = gUnknown_03001060.unk52 & 0x1FF;
            gUnknown_03001060.unk54 = (gUnknown_03001060.unk54 + 1) & 7;
            gUnknown_03001060.unk55 = (gUnknown_03001060.unk55 + 1) & 1;
        }
    }
    if (CURRENT_GAME_MODE == GAME_MODE_MP_SINGLE_PACK) {

    } else {
        if (gStageData.platformTimerEnableBits != 0) {
            for (tid = 0; tid < TIMER_ID_COUNT; tid++) {
                if ((gStageData.platformTimerEnableBits >> tid) & 1) {
                    if (gStageData.platformTimers[tid] - var_sl < 0) {
                        gStageData.platformTimers[tid] = 0;
                    } else {
                        gStageData.platformTimers[tid] -= var_sl;
                    }

                    if (!(0x1F & gStageData.platformTimers[tid])) {
                        m4aSongNumStart(SE_BUTTON_TIMER);
                    }
                    if (gStageData.platformTimers[tid] == 0) {
                        ClearBit(gStageData.platformTimerEnableBits, tid);
                    }
                }
            }
        }
        if (gStageData.springTimerEnableBits != 0) {
            for (tid = 0; tid < TIMER_ID_COUNT; tid++) {
                if (GetBit(gStageData.springTimerEnableBits, tid)) {
                    if (gStageData.springTimers[tid] - var_sl < 0) {
                        gStageData.springTimers[tid] = 0;
                    } else {
                        gStageData.springTimers[tid] -= var_sl;
                    }

                    if (!(0x1F & gStageData.springTimers[tid])) {
                        m4aSongNumStart(SE_BUTTON_TIMER);
                    }
                    if (gStageData.springTimers[tid] == 0) {
                        ClearBit(gStageData.springTimerEnableBits, tid);
                    }
                }
            }
        }

        for (tid = 0; tid < TIMER_ID_COUNT; tid++) {
            temp_r6 = &gStageData.unk5E[tid];
            temp_r4_4 = &gStageData.unk4E[tid];
            temp_r1_4 = &gStageData.unk6E[tid];
            if (gStageData.unk4E[tid] != 0) {
                temp_r3_4 = *temp_r1_4;
                if (gStageData.unk6E[tid] == 0) {
                    s32 r0 = -120;
                    gStageData.unk6E[tid] = r0;
                } else if (gStageData.unk6E[tid] < 0) {
                    gStageData.unk6E[tid]++;
                    if (gStageData.unk6E[tid] == 0) {
                        gStageData.unk6E[tid] = 1;
                    }
                } else {
                    gStageData.unk4E[tid] -= gStageData.unk6E[tid];
                    if (gStageData.unk6E[tid] < TIMER_ID_COUNT) {
                        gStageData.unk6E[tid] += 1;
                    }
                    new_var = 0;
                    if (gStageData.unk4E[tid] <= new_var) {
                        gStageData.unk4E[tid] = 0;
                        gStageData.unk6E[tid] = new_var;
                    }
                }
            }

            if (*temp_r4_4 > 0x3FF) {
                *temp_r4_4 = 0x3FF;
            }

            if (*temp_r4_4 > *temp_r6) {
                temp_r0_9 = (*temp_r6 += 16);
                if (*temp_r4_4 < temp_r0_9) {
                    *temp_r6 = *temp_r4_4;
                }
            } else if (*temp_r4_4 < *temp_r6) {
                if (*temp_r4_4 > (*temp_r6 -= 16)) {
                    *temp_r6 = *temp_r4_4;
                }
            }
        }

        sub_80043B8();

        if ((CURRENT_GAME_MODE != GAME_MODE_MP_SINGLE_PACK) && (START_BUTTON & gPressedKeys) && (CURRENT_GAME_MODE != GAME_MODE_DEMO)
            && (CURRENT_GAME_MODE != GAME_MODE_CREDITS_DEMO)
            && ((gStageData.currentLevel != 1) || (CURRENT_GAME_MODE != GAME_MODE_MP_STORY_COOP))) {
            sub_800341C();
        }
    }
    if (GAME_MODE_IS_MULTI_PLAYER(CURRENT_GAME_MODE)) {
        sub_8026478();
        sub_80264F0();
    }
    if (gStageData.unkBB != new_var) {
        gStageData.unkBB -= 1;
    }
}

void Task_800303C(void)
{
    u8 temp_r3 = (gStageData.unk5 >> (gStageData.playerIndex * 2)) & 3;
    if (temp_r3 == 2) {
        gStageData.unkB8 = temp_r3;
    } else if (temp_r3 == 0) {
        gStageData.unkB8 = gStageData.playerIndex & 1;
    } else {
        gStageData.unkB8 = (gStageData.playerIndex ^ 1) & 1;
    }

    gCurTask->main = Task_8003084;
}

void Task_8003084(void)
{
    s16 var_r1;
    s16 temp_r3;
    u8 var_r2;

    if (sub_802610C() != 0) {
        sub_802613C();
        return;
    }
    gPlayers[gStageData.playerIndex].moveState |= 0x08000000;
    if (gStageData.playerIndex == PLAYER_1) {
        gMultiSioSend.patU.unk0 = 0x68E8;
        gMultiSioSend.patU.unk12 = gStageData.unk5;
        gMultiSioSend.patU.levelTimer = gStageData.levelTimer;
    } else {
        struct MultiSioData_Unknown *recv = &gMultiSioRecv->patU;
        struct MultiSioData_Unknown *send;

        if (recv->unk0 == 0x68E8) {
            gStageData.unk5 = recv->unk12;
            gStageData.levelTimer = recv->levelTimer;
            send = &gMultiSioSend.patU;
            send->unk0 = 0x68E8;
            send->unk12 = gStageData.unk5;
            send->levelTimer = gStageData.levelTimer;
        }
    }

    for (var_r1 = 0; var_r1 < 4; var_r1++) {
        if (GetBit(gUnknown_03001060.unk7, var_r1)) {
            union MultiSioData *recv = &gMultiSioRecv[var_r1];
            if (recv->patU.unk0 != 0x68E8)
                return;
        }
    }

    // Similar to Task_800303C (but without setting the task ptr), could be a macro?
    temp_r3 = (gStageData.unk5 >> (gStageData.playerIndex * 2)) & 3;
    var_r2 = temp_r3;
    if (var_r2 == 2) {
        gStageData.unkB8 = var_r2;
    } else if (var_r2 == 0) {
        gStageData.unkB8 = gStageData.playerIndex & 1;
    } else {
        gStageData.unkB8 = (gStageData.playerIndex ^ 1) & 1;
    }

    sub_8056090(0, temp_r3, 0);
    gUnknown_030010C0.window = 0;
    gUnknown_030010C0.flags = 1;
    gUnknown_030010C0.brightness = 0;
    gUnknown_030010C0.speed = Q(0.5);
    gUnknown_030010C0.bldCnt = 0xFF;
    gUnknown_030010C0.bldAlpha = 0;
    ScreenFadeUpdateValues(&gUnknown_030010C0);
    gStageData.platformTimers[7] = TIME(0, 6);
    gCurTask->main = sub_80031C8;
}

void sub_80031C8(void)
{
    if (sub_802610C() != 0) {
        sub_802613C();
        return;
    }
    gPlayers[gStageData.playerIndex].moveState |= MOVESTATE_IGNORE_INPUT;
    if (gStageData.platformTimers[7]) {
        gStageData.platformTimers[7] -= 1;
    } else if (UpdateScreenFade(&gUnknown_030010C0) != SCREEN_FADE_RUNNING) {
        Player *p = GET_SP_PLAYER_V0(PLAYER_1);

        sub_8004CC8(gStageData.playerIndex);
        sub_8004CC8(p->charFlags.partnerIndex);
        DestroyStageEntitiesManager();
        sub_8051140();
        TasksDestroyAll();
        PAUSE_BACKGROUNDS_QUEUE();
        gBgSpritesCount = 0;
        PAUSE_GRAPHICS_QUEUE();
        sub_809BFE8(1);
    }
}

void Task_8003288(void)
{
    s16 var_r2;

    gPlayers[gStageData.playerIndex].moveState |= 0x08000000;
    gStageData.unk4 = 5;
    if (gStageData.playerIndex == 0) {
        gMultiSioSend.pat0.unk0 = 0x600E;
        gMultiSioSend.pat0.unk2 = gUnknown_03001060.unk7;
        gMultiSioSend.pat0.unk3 = gStageData.mpOpponentPlayerIndex;
    } else if (gMultiSioRecv->pat0.unk0 == 0x600E) {
        gUnknown_03001060.unk7 = gMultiSioRecv->pat0.unk2;
        gStageData.mpOpponentPlayerIndex = gMultiSioRecv->pat0.unk3;
        gMultiSioSend.pat0.unk0 = gMultiSioRecv->pat0.unk0;
        gMultiSioSend.pat0.unk2 = gUnknown_03001060.unk7;
        gMultiSioSend.pat0.unk3 = gStageData.mpOpponentPlayerIndex;
    }

    for (var_r2 = 0; var_r2 < 4; var_r2++) {
        if (GetBit(gUnknown_03001060.unk7, var_r2)) {
            union MultiSioData *recv = &gMultiSioRecv[var_r2];
            if ((recv->pat0.unk0 != 0x600E) && (recv->pat0.unk0 != 0x6001)) {
                return;
            }
        }
    }

    if (gStageData.mpOpponentPlayerIndex != 0xFF) {
        if (gUnknown_03000970[gStageData.mpOpponentPlayerIndex].unk1 < 99) {
            gUnknown_03000970[gStageData.mpOpponentPlayerIndex].unk1++;
        }
    }
    m4aSongNumStart(MUS_VS_BGM_8);
    gUnknown_030010C0.window = 0;
    gUnknown_030010C0.flags = 1;
    gUnknown_030010C0.brightness = 0;
    gUnknown_030010C0.speed = Q(0.5);
    gUnknown_030010C0.bldCnt = 0xFF;
    gUnknown_030010C0.bldAlpha = 0;
    ScreenFadeUpdateValues(&gUnknown_030010C0);
    gStageData.platformTimers[0] = TIME(0, 4);
    gCurTask->main = Task_80033B8;
}

void Task_80033B8(void)
{
    if (sub_802610C()) {
        sub_802613C();
    } else {
        gPlayers[gStageData.playerIndex].moveState |= MOVESTATE_IGNORE_INPUT;

        if (gStageData.platformTimers[0] != 0) {
            gStageData.platformTimers[0] -= 1;
        } else if (UpdateScreenFade(&gUnknown_030010C0) != SCREEN_FADE_RUNNING) {
            sub_8001D58(sub_8028850, RGB16(0, 0, 0));
        }
    }
}

static const u16 gUnknown_080CE54C[3][NUM_LANGUAGES][3] = { {
                                                                [JAPANESE] = { 40, ANIM_PAUSE_MENU, 2 },
                                                                [ENGLISH] = { 40, ANIM_PAUSE_MENU, 3 },
                                                                [GERMAN] = { 40, ANIM_PAUSE_MENU, 4 },
                                                                [FRENCH] = { 40, ANIM_PAUSE_MENU, 5 },
                                                                [SPANISH] = { 40, ANIM_PAUSE_MENU, 6 },
                                                                [ITALIAN] = { 40, ANIM_PAUSE_MENU, 7 },
                                                            },
                                                            {
                                                                [JAPANESE] = { 40, ANIM_PAUSE_MENU_CONT, 0 },
                                                                [ENGLISH] = { 40, ANIM_PAUSE_MENU_CONT, 1 },
                                                                [GERMAN] = { 40, ANIM_PAUSE_MENU_CONT, 2 },
                                                                [FRENCH] = { 40, ANIM_PAUSE_MENU_CONT, 3 },
                                                                [SPANISH] = { 40, ANIM_PAUSE_MENU_CONT, 4 },
                                                                [ITALIAN] = { 40, ANIM_PAUSE_MENU_CONT, 5 },
                                                            },
                                                            {
                                                                [JAPANESE] = { 16, ANIM_PAUSE_MENU, 0 },
                                                                [ENGLISH] = { 16, ANIM_PAUSE_MENU, 0 },
                                                                [GERMAN] = { 16, ANIM_PAUSE_MENU, 0 },
                                                                [FRENCH] = { 16, ANIM_PAUSE_MENU, 0 },
                                                                [SPANISH] = { 16, ANIM_PAUSE_MENU, 1 },
                                                                [ITALIAN] = { 16, ANIM_PAUSE_MENU, 1 },
                                                            } };

extern bool32 OverlayMenu_IsOpen(void);

static int PauseHost_IsConfigOpen(lua_State *L)
{
    lua_pushboolean(L, (OverlayMenu_IsPauseConfigOpen() || OverlayMenu_IsOpen()) ? 1 : 0);
    return 1;
}

static void TaskDestructor_PauseLuaBridge(struct Task *t)
{
    if (OverlayMenu_IsPauseConfigOpen()) {
        OverlayMenu_OnPauseConfigExit();
    }
    OverlayMenu_SetPauseMenuActive(FALSE);
    gFlags &= ~FLAGS_PAUSE_GAME;
    if (gStageData.taskA0 == t) {
        gStageData.taskA0 = NULL;
    }
    gStageData.unkB9 = 0;
}

static void Task_PauseLuaBridge(void)
{
    bool32 toTitle;
    bool32 toMainMenu;
    if (ModLuaScreens_IsOpen("pause")) {
        OverlayMenu_SetPauseMenuActive(TRUE);
        if (OverlayMenu_IsPauseConfigOpen() && OverlayMenu_ConsumePauseConfigExitRequest()) {
            m4aSongNumStart(SE_SELECT);
        }
        if (GAME_MODE_IS_MULTI_PLAYER(CURRENT_GAME_MODE)) {
            s16 mpRes;
            bool32 shouldUnpause = FALSE;
            sub_8026720();
            mpRes = sub_80264F0();
            if (mpRes == -1) {
                return;
            }
            if ((mpRes == 1) || (gStageData.unk4 != 3)) {
                shouldUnpause = TRUE;
            } else {
                if (gStageData.unkB9 != (1 << gStageData.playerIndex)) {
                    u8 idx;
                    for (idx = 0; idx < 4; idx++) {
                        if (gStageData.unkB9 == (1 << idx)) {
                            break;
                        }
                    }
                    if (idx < 4 && gMultiSioRecv[idx].pat0.unk0 != 0x68D0) {
                        shouldUnpause = TRUE;
                    }
                }
                if (gPlayers[gStageData.playerIndex].moveState & MOVESTATE_DEAD) {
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
        gFlags &= ~FLAGS_PAUSE_GAME;
        gStageData.taskA0 = NULL;
        gStageData.unkB9 = 0;
        if (gStageData.act != 10) {
            Player *p = &gPlayers[gStageData.playerIndex];
            sub_8004CC8(gStageData.playerIndex);
            sub_8004CC8(p->charFlags.partnerIndex);
            DestroyStageEntitiesManager();
            sub_8051140();
        }
        sub_8001E58();
        TasksDestroyAll();
        PAUSE_BACKGROUNDS_QUEUE();
        gBgSpritesCount = 0;
        PAUSE_GRAPHICS_QUEUE();
        if (toTitle) {
            sub_808ADF0(1);
        } else if (CURRENT_GAME_MODE == GAME_MODE_TIME_ATTACK) {
            CreateMainMenu(0, 2U);
        } else if (CURRENT_GAME_MODE == GAME_MODE_BOSS_TIME_ATTACK) {
            CreateMainMenu(0, 3U);
        } else {
            CreateMainMenu(0, 0);
        }
        return;
    }
    OverlayMenu_SetPauseMenuActive(FALSE);
    gFlags &= ~FLAGS_PAUSE_GAME;
    gStageData.taskA0 = NULL;
    gStageData.unkB9 = 0;
    m4aMPlayContinue(gMPlayTable->info);
    m4aSongNumStop(SE_PAUSE);
    TaskDestroy(gCurTask);
}

void sub_800341C(void)
{
    u8 zone, actType;
    s32 var_r7;
    const char *mode;
    struct Task *bt;
    lua_State *L;
    int paramsRef = LUA_NOREF;
    u16 initInput;

    if (gStageData.taskA0 != NULL) {
        return;
    }
    if (8 & gPressedKeys) {
        if (gStageData.unk4 != 3) {
            return;
        }
        if (gStageData.unk85 != 0) {
            return;
        }
        if (gPlayers[gStageData.playerIndex].moveState & MOVESTATE_DEAD) {
            return;
        }
    }

    if (GAME_MODE_IS_SINGLE_PLAYER(CURRENT_GAME_MODE)) {
        if (gStageData.act == 0xA) {
            if (ModCampaign_HasWorldCollectible(gStageData.zone) || (gStageData.unkD == 1)) {
                var_r7 = 0;
            } else {
                var_r7 = 2;
            }
        } else if ((gStageData.zone > 6U) || (gStageData.act == 8) || (gStageData.act == 9) || (gStageData.act == 1)
                   || (gStageData.act == 2)) {
            var_r7 = 2;
        } else {
            GetZoneAndActTypeFromStageID(gStageData.currentLevel, &zone, &actType);
            if (CURRENT_GAME_MODE == GAME_MODE_TIME_ATTACK || CURRENT_GAME_MODE == GAME_MODE_BOSS_TIME_ATTACK) {
                var_r7 = 1;
            } else {
                if (LOADED_SAVE->unlockedStages[zone] & actType) {
                    var_r7 = 0;
                } else {
                    var_r7 = 2;
                }
            }
        }
    } else {
        var_r7 = 2;
    }

    /* Pre-register GBA second-choice palette swap (colors 9-11 <-> 12-14) for pause.lua */
    if (var_r7 != 2) {
        Sprite tmp;
        u8 lang = LOADED_SAVE->language;
        if (lang >= NUM_LANGUAGES) {
            lang = ENGLISH;
        }
        memset(&tmp, 0, sizeof(tmp));
        tmp.anim = gUnknown_080CE54C[var_r7][lang][1];
        tmp.variant = gUnknown_080CE54C[var_r7][lang][2];
        tmp.prevAnim = 0xFFFF;
        tmp.prevVariant = -1;
        tmp.animSpeed = 0x10;
        tmp.hitboxes[0].index = -1;
        UpdateSpriteAnimation(&tmp);
        Sprite_SwappedColors(&tmp, "pause.second_choice", 9, 12, 3);
    }

    mode = (var_r7 == 1) ? "time_attack" : ((var_r7 == 2) ? "minimal" : "normal");
    initInput = (u16)(3 & gInput);
    /* Priority MUST be < 0xFFFFU (TaskMainDummy2->priority) so TaskCreate links it,
     * and after pause screen (0xFFFCU) so unpause cleanup & config exit run same-frame. */
    bt = TaskCreate(Task_PauseLuaBridge, 0U, 0xFFFDU, TASK_x0004, TaskDestructor_PauseLuaBridge);
    if (bt != NULL) {
        s16 i;
        gStageData.taskA0 = bt;
        gFlags |= FLAGS_PAUSE_GAME;
        for (i = 0; i < 4; i++) {
            MPlayStop(gMPlayTable[i].info);
        }
        if (gStageData.unkB9 == 0) {
            SetSoleBit(gStageData.unkB9, gStageData.playerIndex);
        }
        OverlayMenu_SetPauseMenuActive(TRUE);
        L = ModLua_State();
        if (L != NULL) {
            lua_createtable(L, 0, 5);
            lua_pushstring(L, mode);
            lua_setfield(L, -2, "mode");
            lua_pushinteger(L, (lua_Integer)var_r7);
            lua_setfield(L, -2, "mode_id");
            lua_pushinteger(L, (lua_Integer)initInput);
            lua_setfield(L, -2, "init_input");
            lua_pushboolean(L, GAME_MODE_IS_MULTI_PLAYER(CURRENT_GAME_MODE) ? 1 : 0);
            lua_setfield(L, -2, "is_multiplayer");
            lua_pushcfunction(L, PauseHost_IsConfigOpen);
            lua_setfield(L, -2, "_is_config_open");
            paramsRef = luaL_ref(L, LUA_REGISTRYINDEX);
        }
        if (ModLuaScreens_Open("pause", paramsRef, 0xFFFCU, NULL) != NULL) {
            return;
        }
        TaskDestroy(bt);
        m4aMPlayContinue(gMPlayTable->info);
    }
}

void sub_8003A14(void)
{
    Player *p;
    s16 temp_r4_2;
    s16 pid;
    u16 temp_r4;
    TimeOver *timeOver;

    timeOver = TASK_DATA(TaskCreate(Task_TimeOver_InitSprites, sizeof(TimeOver), 0x2000U, 0U, TaskDestructor_80040BC));
    timeOver->unk0 = 0;

    for (pid = 0; pid < 4; pid++) {
        p = &gPlayers[pid];
        p->unk13C = 0;
        p->unk13D = 0;
        Player_BoostModeDisengage(p);
    }

    gStageData.unk24 = 0;
    gStageData.unk20 = 1;
}

void Task_TimeOver_InitSprites()
{
    TimeOver *timeOver = TASK_DATA(gCurTask);
    Sprite *s, *s2;

    if (gStageData.unk4 == 5) {
        TaskDestroy(gCurTask);
        return;
    }

    s = &timeOver->s;
    s->anim = 1427;
    s->variant = 2;
    s->oamFlags = 0;
    s->x = 0;
    s->y = DISPLAY_CENTER_Y;
    s->animCursor = 0;
    s->qAnimDelay = 0;
    s->prevVariant = -1;
    s->animSpeed = SPRITE_ANIM_SPEED(1.0);
    s->hitboxes[0].index = -1;
    s->frameFlags = 0;

    s = &timeOver->s2;
    s->anim = 1427;
    s->variant = 1;
    s->oamFlags = 0;
    s->x = 0;
    s->y = DISPLAY_CENTER_Y;
    s->animCursor = 0;
    s->qAnimDelay = 0;
    s->prevVariant = -1;
    s->animSpeed = SPRITE_ANIM_SPEED(1.0);
    s->hitboxes[0].index = -1;
    s->frameFlags = 0;

    gCurTask->main = Task_TimeOver_Update;
}

void Task_TimeOver_Update()
{
    Sprite *s;
    u16 temp_r0;
    u16 temp_r0_2;
    u16 timeTxtX;

    TimeOver *timeOver = TASK_DATA(gCurTask);

    if (gStageData.unk4 == 5) {
        TaskDestroy(gCurTask);
        return;
    }
    if (timeOver->unk0 == 4) {
        m4aSongNumStart(SE_149);
    }
    if (++timeOver->unk0 >= TIME_OVER_SCREEN_DURATION) {
        gCurTask->main = Task_8003C38;
        return;
    }
    timeTxtX = timeOver->unk0;
    if (timeTxtX > DISPLAY_CENTER_X) {
        timeTxtX = DISPLAY_CENTER_X;
    }
    if (timeOver->unk0 > 3U) {
        s = &timeOver->s;
        s->x = timeTxtX;
        UpdateSpriteAnimation(s);
        DisplaySprite(s);
        s = &timeOver->s2;
        s->x = DISPLAY_WIDTH - timeTxtX;
        UpdateSpriteAnimation(s);
        DisplaySprite(s);
    }
}

void Task_8003C38(void)
{
    Player *p, *partner;

    p = GET_SP_PLAYER_V0(PLAYER_1);
    partner = GET_SP_PLAYER_V0(PLAYER_2);
    p->framesInvulnerable = 0;
    partner->framesInvulnerable = 0;
    if (CURRENT_GAME_MODE == GAME_MODE_MP_MULTI_PACK) {
        gStageData.unk4 = 5;
        gStageData.unk5 = 0xAA;
        gStageData.task90->main = Task_800303C;
    }
    TaskDestroy(gCurTask);
}

void sub_8003D04(u8 zone)
{
    gStageData.zone = zone;
    gStageData.act = 1;
    CURRENT_LEVEL = 1;
    sub_8001D58(sub_8003F40, 0x7FFF);
}

void sub_8003D2C(void)
{
    Player *p;

    p = &gPlayers[gStageData.playerIndex];
    sub_8004CC8(gStageData.playerIndex);
    sub_8004CC8(p->charFlags.partnerIndex);
    DestroyStageEntitiesManager();
    sub_8051140();
}

void sub_8003D84(void) { }

void sub_8003D88(void) { }

void sub_8003D8C(void) { }

void AddLives(u16 count)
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
    gMusicManagerState.unk3 = 0x10;
}

void sub_8003DC4(u16 count)
{
    if ((u16)(count += gStageData.lives) > 255) {
        gStageData.lives = 255;
    } else {
        gStageData.lives = count;
    }
}

void sub_8003DF0(u16 song)
{
    if (CURRENT_GAME_MODE != GAME_MODE_CREDITS_DEMO) {
        m4aSongNumStart(song);
    }
}

void sub_8003E0C(u16 song)
{
    if (CURRENT_GAME_MODE != GAME_MODE_CREDITS_DEMO) {
        m4aSongNumStartOrContinue(song);
    }
}

void sub_8003E28(u16 song)
{
    if (CURRENT_GAME_MODE != GAME_MODE_CREDITS_DEMO) {
        m4aSongNumStop(song);
    }
}

void sub_8003E44(s16 level) { }

void sub_8003F40(void)
{
    s16 level = CURRENT_LEVEL;

    gStageData.timer = 0;
    gStageData.unk21 = 0;
    ClearPlayerDataAndSetSpawnPos(level, PLAYER_1);
    ClearPlayerDataAndSetSpawnPos(level, PLAYER_2);
    ClearPlayerDataAndSetSpawnPos(level, PLAYER_3);
    ClearPlayerDataAndSetSpawnPos(level, PLAYER_4);

    if (CURRENT_GAME_MODE != GAME_MODE_CREDITS_DEMO) {
        m4aMPlayAllStop();
    }

    ClearCameraStruct();
}

void sub_8003F8C(void)
{
    s16 temp_r4_2;
    s16 var_r0;
    s32 temp_r5;
    u16 temp_r4;
    s16 level = CURRENT_LEVEL;

    gStageData.timer = 0;
    gStageData.unk21 = 0;
    for (var_r0 = 0; var_r0 < 4; var_r0++) {
        ClearPlayerDataAndSetSpawnPos(level, var_r0);
    }

    m4aMPlayAllStop();
    ClearCameraStruct();
}

void ClearCameraStruct(void)
{
    CpuFill32(0, &gCamera, sizeof(gCamera));
    sub_80026BC();
}

void TaskDestructor_80040BC(Task *t)
{
    TimeOver *timeOver = TASK_DATA(t);

}

void ClearPlayerDataAndSetSpawnPos(s16 level, s16 pid)
{
    Player *p = &gPlayers[pid];

    // Save important indices
    u32 partnerIndex = p->charFlags.partnerIndex;
    u32 character = p->charFlags.character;
    u32 someIndex = p->charFlags.someIndex;

    // Clear Player struct
    CpuFill32(0, p, sizeof(Player));

    // Restore important indices
    p->charFlags.partnerIndex = partnerIndex;
    p->charFlags.character = character;
    p->charFlags.someIndex = someIndex;

    SetPlayerSpawnPosition(level, pid);
}
