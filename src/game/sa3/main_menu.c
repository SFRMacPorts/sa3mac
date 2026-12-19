/*
 * Main Menu & Time Attack Results Menu — Thin C Host.
 *
 * All presentation, BG0 HBlank striped wipe, BG1 vertical scroll, BG2 affine rotation,
 * button slide/spin-flip animations, submenus (1P / Multiplayer / Time Attack),
 * Chao + emblem + speech bubbles, secret unlocks, and mod extra_entries live in
 * data/lua/screens/main_menu.lua via sa3.screens.
 */

#include "global.h"
#include "core.h"
#include "flags.h"
#include "stage_entry.h" // StageEntry_WarpToLevel
#include "palette_filter.h"
#include "game/game.h"
#include "game/main_menu.h"
#include "game/save.h"
#include "game/special_stage.h"
#include "game/sa3/character_select.h"
#include "game/sa3/stage/stage.h"
#include "game/sa3/title_screen.h"
#include "platform/shared/color_store.h"
#include "platform/shared/mod_campaign.h"
#include "platform/shared/mod_events.h"
#include "platform/shared/mod_lua.h"
#include "platform/shared/mod_lua_screens.h"
#include "platform/shared/video_config.h"

#include "lauxlib.h"

extern void NameEntry_Create(u8);
extern void ConnectionStatus_Create(u8 param0);
extern void LinkLobby_CreateConnectionCheck(u8 param0);
extern void Game_LaunchSinglePakTransfer(u16 ignoredArg);
extern void Game_StartOptions(u16 entryMode);
extern void TimeRecord_Create(u8 param0);
extern const ColorBits kMainMenuObjPalette[0x40];

/* Retained as link stubs for kMainMenuEntryTasks in src/platform/shared/data_portable.c. */
void MainMenu_TaskEntryStorySubmenu(void) { }
void MainMenu_TaskFadeIn(void) { }
void MainMenu_TaskEntryMultiplayerSubmenu(void) { }
void MainMenu_TaskEntryTimeAttackSubmenu(void) { }

static int MainMenuHost_SetBg0Stripes(lua_State *L)
{
    u16 offset = (u16)luaL_checkinteger(L, 1);
    u16 *dst = gHBlankScrollFront;
    u16 stripe = 0;
    u16 y;

    gCoreFlags |= SYS_FLAG_HBLANK_BUFFER_COPY;
    gHBlankDmaDest = (void *)&REG_BG0HOFS;
    gHBlankDmaBytes = 2;

    for (y = 0; y < DISPLAY_HEIGHT; y++) {
        dst[y] = (stripe & 1) ? (u16)(0 - offset) : offset;
        if ((y & 7) == 7) {
            stripe++;
        }
    }
    return 0;
}

static int MainMenuHost_ClearHBlank(lua_State *L)
{
    (void)L;
    gCoreFlags &= ~SYS_FLAG_HBLANK_BUFFER_COPY;
    return 0;
}

static int MainMenuHost_CanSpecialUnlock(lua_State *L)
{
    lua_pushboolean(L, ModCampaign_CheckSpecialStageSelectUnlock() ? 1 : 0);
    return 1;
}

static int MainMenuHost_Transition(lua_State *L)
{
    bool32 isTaResults = lua_toboolean(L, 1) ? TRUE : FALSE;
    s16 highlitButton = (s16)luaL_checkinteger(L, 2);
    u8 subChoice = (u8)luaL_optinteger(L, 3, 0);

    gCoreFlags &= ~SYS_FLAG_HBLANK_BUFFER_COPY;

    if (isTaResults) {
        switch (highlitButton) {
            case 0:
                Game_ResetDisplayState();
                StageEntry_WarpToLevel((gStageData.zone * 0xA) + gStageData.act, 0);
                gStageData.difficulty = 0;
                break;
            case 1:
                gStageData.playerIndex = 0;
                CharSelect_Create(CHARSEL_ENTRY_TA_RESULTS);
                break;
            case 2:
                if (ACTIVE_PLAY_MODE == PLAY_MODE_TIME_TRIAL) {
                    Game_ResetDisplayState();
                    TimeRecord_Create(3);
                } else if (ACTIVE_PLAY_MODE == PLAY_MODE_BOSS_TIME_TRIAL) {
                    Game_ResetDisplayState();
                    TimeRecord_Create(4);
                } else {
                    TitleScreen_Create(1);
                }
                break;
            default:
                TitleScreen_Create(1);
                break;
        }
        return 0;
    }

    switch (highlitButton) {
        case 0:
            if (subChoice == 0) {
                ACTIVE_PLAY_MODE = PLAY_MODE_SOLO;
                gStageData.playerIndex = PLAYER_SLOT_A;
                CharSelect_Create(CHARSEL_ENTRY_STORY_SOLO);
            } else {
                ACTIVE_PLAY_MODE = GAME_MODE_MP_STORY_COOP;
                ConnectionStatus_Create(0);
            }
            break;
        case 1:
            if (subChoice == 0) {
                if (ACTIVE_SAVE_PTR->profileName[0] == 0xFFFF) {
                    NameEntry_Create(2);
                } else {
                    ACTIVE_PLAY_MODE = GAME_MODE_MP_MULTI_PACK;
                    LinkLobby_CreateConnectionCheck(0);
                }
            } else {
                ACTIVE_PLAY_MODE = PLAY_MODE_MP_ONE_CART;
                Game_ResetDisplayState();
                Game_LaunchSinglePakTransfer(0);
            }
            break;
        case 2:
            gStageData.playMode = (subChoice == 0) ? PLAY_MODE_TIME_TRIAL : PLAY_MODE_BOSS_TIME_TRIAL;
            gStageData.playerIndex = PLAYER_SLOT_A;
            gStageData.padLayout.keyJump = ACTIVE_SAVE_PTR->padBindings.keyJump;
            gStageData.padLayout.attack = ACTIVE_SAVE_PTR->padBindings.attack;
            gStageData.padLayout.keyTrick = ACTIVE_SAVE_PTR->padBindings.keyTrick;
            CharSelect_Create(CHARSEL_ENTRY_STORY_SOLO);
            break;
        case 3:
            Game_StartOptions(0);
            break;
        case 4:
            TitleScreen_Create(1);
            break;
        case 10:
            TASKS_DESTROY_EVERY();
            BG_UPDATE_QUEUE_STALL();
            gBgSpriteListCount = 0;
            VRAM_COPY_QUEUE_STALL();
            gStageData.padLayout.keyJump = ACTIVE_SAVE_PTR->padBindings.keyJump;
            gStageData.padLayout.attack = ACTIVE_SAVE_PTR->padBindings.attack;
            gStageData.padLayout.keyTrick = ACTIVE_SAVE_PTR->padBindings.keyTrick;
            ACTIVE_PLAY_MODE = PLAY_MODE_SOLO;
            gStageData.specialStageFromMenu = 1;
            SpecialStage_Create(0, 0, 0);
            break;
        case 11:
            CreditsEndBg_Create(3);
            break;
        default:
            TitleScreen_Create(1);
            break;
    }
    return 0;
}

void MainMenu_Create(s16 highlitButton, u8 entryMode)
{
    lua_State *L = ModLua_State();
    const char *mode = (entryMode == 2 || entryMode == 5) ? "time_attack"
                       : ((entryMode == 3) ? "boss_time_attack" : ((entryMode == 4) ? "coop" : "main_menu"));
    int paramsRef = LUA_NOREF;
    int i;

    ModEvent_Screen("main_menu");
    VideoConfig_SetInGameplayStage(FALSE);

    gDisplayControl = DISPCNT_MODE_1 | DISPCNT_BG0_ON | DISPCNT_BG1_ON | DISPCNT_BG2_ON | DISPCNT_OBJ_ON | DISPCNT_OBJ_1D_MAP;
    gRngState = gFrameCounter;

    DmaFill32(3, 0, BG_CHAR_ADDR_FROM_BGCNT(2), 0x40);
    for (i = 0; i < 3; i++) {
        gBgFillTiles[i] = 0;
        gBgFillRects[i][0] = 0;
        gBgFillRects[i][1] = 0;
        gBgFillRects[i][2] = -1;
        gBgFillRects[i][3] = 0x40;
    }

    gDisplayControl |= DISPCNT_WIN0_ON;
    gWindowRegs[0] = WIN_RANGE(0, DISPLAY_WIDTH);
    gWindowRegs[2] = WIN_RANGE(0, DISPLAY_HEIGHT);
    gBlendRegs.ctrlBits = 0x3FFF;
    gBlendRegs.fadeAmount = 0x10;

    Colors_FillRows("main_menu", kMainMenuObjPalette, 0, ARRAY_COUNT(kMainMenuObjPalette));

    if (L != NULL) {
        lua_createtable(L, 0, 8);
        lua_pushstring(L, mode);
        lua_setfield(L, -2, "mode");
        lua_pushinteger(L, (lua_Integer)highlitButton);
        lua_setfield(L, -2, "mode_id");
        lua_pushinteger(L, (lua_Integer)highlitButton);
        lua_setfield(L, -2, "highlit_button");
        lua_pushinteger(L, (lua_Integer)entryMode);
        lua_setfield(L, -2, "entry_mode");
        lua_pushcfunction(L, MainMenuHost_SetBg0Stripes);
        lua_setfield(L, -2, "_set_bg0_stripes");
        lua_pushcfunction(L, MainMenuHost_ClearHBlank);
        lua_setfield(L, -2, "_clear_hblank");
        lua_pushcfunction(L, MainMenuHost_CanSpecialUnlock);
        lua_setfield(L, -2, "_can_special_unlock");
        lua_pushcfunction(L, MainMenuHost_Transition);
        lua_setfield(L, -2, "_transition");
        paramsRef = luaL_ref(L, LUA_REGISTRYINDEX);
    }

    ModLuaScreens_Open("main_menu", paramsRef, 0x100U, NULL);
}
