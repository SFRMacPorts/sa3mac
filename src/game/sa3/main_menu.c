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
#include "code_0_1.h" // WarpToMap
#include "code_z_1.h"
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

extern void CreateNameEntryScreen(u8);
extern void sub_80A1A4C(u8 param0);
extern void CreateMultiPakConnectionCheck(u8 param0);
extern void sub_8000340(u16 arg0);
extern void LaunchOptionsMenu(u16 arg0);
extern void CreateTimeRecordScreen(u8 param0);
extern const ColorRaw gUnknown_080D66D8[0x40];

/* Retained as link stubs for gUnknown_080D6758 in src/platform/shared/data_portable.c. */
void Task_3F0_8088770(void) { }
void Task_3F0_8087B80(void) { }
void Task_3F0_8088440(void) { }
void Task_3F0_80885CC(void) { }

static int MainMenuHost_SetBg0Stripes(lua_State *L)
{
    u16 offset = (u16)luaL_checkinteger(L, 1);
    u16 *dst = gBgOffsetsHBlankPrimary;
    u16 stripe = 0;
    u16 y;

    gFlags |= FLAGS_EXECUTE_HBLANK_COPY;
    gHBlankCopyTarget = (void *)&REG_BG0HOFS;
    gHBlankCopySize = 2;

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
    gFlags &= ~FLAGS_EXECUTE_HBLANK_COPY;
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

    gFlags &= ~FLAGS_EXECUTE_HBLANK_COPY;

    if (isTaResults) {
        switch (highlitButton) {
            case 0:
                SetDefaultDisplaySettings();
                WarpToMap((gStageData.zone * 0xA) + gStageData.act, 0);
                gStageData.difficulty = 0;
                break;
            case 1:
                gStageData.playerIndex = 0;
                CreateCharacterSelect(CSCI_TIME_ATTACK_RESULTS);
                break;
            case 2:
                if (CURRENT_GAME_MODE == GAME_MODE_TIME_ATTACK) {
                    SetDefaultDisplaySettings();
                    CreateTimeRecordScreen(3);
                } else if (CURRENT_GAME_MODE == GAME_MODE_BOSS_TIME_ATTACK) {
                    SetDefaultDisplaySettings();
                    CreateTimeRecordScreen(4);
                } else {
                    CreateTitleScreen(1);
                }
                break;
            default:
                CreateTitleScreen(1);
                break;
        }
        return 0;
    }

    switch (highlitButton) {
        case 0:
            if (subChoice == 0) {
                CURRENT_GAME_MODE = GAME_MODE_SINGLE_PLAYER;
                gStageData.playerIndex = PLAYER_1;
                CreateCharacterSelect(CSCI_STORY_SINGLE);
            } else {
                CURRENT_GAME_MODE = GAME_MODE_MP_STORY_COOP;
                sub_80A1A4C(0);
            }
            break;
        case 1:
            if (subChoice == 0) {
                if (LOADED_SAVE->playerName[0] == 0xFFFF) {
                    CreateNameEntryScreen(2);
                } else {
                    CURRENT_GAME_MODE = GAME_MODE_MP_MULTI_PACK;
                    CreateMultiPakConnectionCheck(0);
                }
            } else {
                CURRENT_GAME_MODE = GAME_MODE_MP_SINGLE_PACK;
                SetDefaultDisplaySettings();
                sub_8000340(0);
            }
            break;
        case 2:
            gStageData.gameMode = (subChoice == 0) ? GAME_MODE_TIME_ATTACK : GAME_MODE_BOSS_TIME_ATTACK;
            gStageData.playerIndex = PLAYER_1;
            gStageData.buttonConfig.jump = LOADED_SAVE->buttonConfig.jump;
            gStageData.buttonConfig.attack = LOADED_SAVE->buttonConfig.attack;
            gStageData.buttonConfig.trick = LOADED_SAVE->buttonConfig.trick;
            CreateCharacterSelect(CSCI_STORY_SINGLE);
            break;
        case 3:
            LaunchOptionsMenu(0);
            break;
        case 4:
            CreateTitleScreen(1);
            break;
        case 10:
            TasksDestroyAll();
            PAUSE_BACKGROUNDS_QUEUE();
            gBgSpritesCount = 0;
            PAUSE_GRAPHICS_QUEUE();
            gStageData.buttonConfig.jump = LOADED_SAVE->buttonConfig.jump;
            gStageData.buttonConfig.attack = LOADED_SAVE->buttonConfig.attack;
            gStageData.buttonConfig.trick = LOADED_SAVE->buttonConfig.trick;
            CURRENT_GAME_MODE = GAME_MODE_SINGLE_PLAYER;
            gStageData.unkD = 1;
            sub_80B1AF4(0, 0, 0);
            break;
        case 11:
            sub_80AB120(3);
            break;
        default:
            CreateTitleScreen(1);
            break;
    }
    return 0;
}

void CreateMainMenu(s16 highlitButton, u8 arg1)
{
    lua_State *L = ModLua_State();
    const char *mode = (arg1 == 2 || arg1 == 5) ? "time_attack"
                       : ((arg1 == 3) ? "boss_time_attack" : ((arg1 == 4) ? "coop" : "main_menu"));
    int paramsRef = LUA_NOREF;
    int i;

    ModEvent_Screen("main_menu");
    VideoConfig_SetInGameplayStage(FALSE);

    gDispCnt = DISPCNT_MODE_1 | DISPCNT_BG0_ON | DISPCNT_BG1_ON | DISPCNT_BG2_ON | DISPCNT_OBJ_ON | DISPCNT_OBJ_1D_MAP;
    gPseudoRandom = gFrameCount;

    DmaFill32(3, 0, BG_CHAR_ADDR_FROM_BGCNT(2), 0x40);
    for (i = 0; i < 3; i++) {
        gBgSprites_Unknown1[i] = 0;
        gBgSprites_Unknown2[i][0] = 0;
        gBgSprites_Unknown2[i][1] = 0;
        gBgSprites_Unknown2[i][2] = -1;
        gBgSprites_Unknown2[i][3] = 0x40;
    }

    gDispCnt |= DISPCNT_WIN0_ON;
    gWinRegs[0] = WIN_RANGE(0, DISPLAY_WIDTH);
    gWinRegs[2] = WIN_RANGE(0, DISPLAY_HEIGHT);
    gBldRegs.bldCnt = 0x3FFF;
    gBldRegs.bldY = 0x10;

    Colors_FillRows("main_menu", gUnknown_080D66D8, 0, ARRAY_COUNT(gUnknown_080D66D8));

    if (L != NULL) {
        lua_createtable(L, 0, 8);
        lua_pushstring(L, mode);
        lua_setfield(L, -2, "mode");
        lua_pushinteger(L, (lua_Integer)highlitButton);
        lua_setfield(L, -2, "mode_id");
        lua_pushinteger(L, (lua_Integer)highlitButton);
        lua_setfield(L, -2, "highlit_button");
        lua_pushinteger(L, (lua_Integer)arg1);
        lua_setfield(L, -2, "init_arg1");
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
