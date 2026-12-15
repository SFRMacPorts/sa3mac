#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "global.h"
#include "core.h"
#include "code_0_1.h"
#include "flags.h"
#include "multi_sio.h"
#include "sprite.h"
#include "bg_triangles.h"
#include "game/game.h"
#include "game/main_menu.h"
#include "game/save.h"
#include "game/sa3/character_select.h"
#include "game/sa3/stage/stage.h"
#include "game/shared/entities_manager.h"
#include "game/shared/stage/player.h"
#include "lib/m4a/m4a.h"
#include "platform/shared/color_store.h"
#include "platform/shared/grow_list.h"
#include "platform/shared/mod_characters.h"
#include "platform/shared/mod_content.h"
#include "platform/shared/mod_lua.h"
#include "platform/shared/mod_lua_screens.h"
#include "platform/shared/mod_save.h"
#include "platform/shared/sprite_store.h"
#include "platform/shared/tilemap_store.h"
#include "platform/shared/video_config.h"

#include "lauxlib.h"

/* External screen transition entry points. */
extern void CreateNewGamesaveOpening(void);
extern void CreateTimeRecordScreen(u8 param0);
extern void LaunchOptionsMenu(u16 arg0);
extern void LaunchGameIntro(void);
extern void CreateMultiPakConnectionCheck(u8 param0);
extern void sub_8000340(u16 arg0);
extern void sub_80BE46C(Sprite *s);
extern void WarpToMap(s16 level, s16 warpId);
extern void sub_808ADF0(u8 param0);
extern void sub_8051140(void);
/* Step 3F HUD & Results screen primitives (defined in mod_lua_screens_3f.c). */
extern void ModLuaScreens3f_Install(lua_State *L);
extern void ModLuaScreens3f_Reset(void);
/* Options & Record screen primitives (defined in mod_lua_screens_opts.c). */
extern void ModLuaScreensOpts_Install(lua_State *L);

#define SCREEN_ID_MAX   64
#define MAX_ACTIVE_SCREENS 16
#define MT_SCREEN_CTX   "sa3.ScreenCtx"

typedef struct {
    char id[SCREEN_ID_MAX];
    int ownerMod;
    u32 gen;
    int initRef;
    int updateRef;
    int drawRef;
    int destroyRef;
    bool8 used;
    bool8 disabled;
    bool8 modModified;
} LuaScreenDef;

typedef struct {
    int screenIdx;
    u32 screenGen;
    int stateRef;
    int paramsRef;
    void *hostData;
    struct Task *task;
    int activeSlot;
    bool8 closing;
} LuaScreenHost;

typedef struct {
    LuaScreenHost *host;
    u32 gen;
} ScreenCtxUd;

static GrowList sScreens; /* LuaScreenDef */
static NameIndex sScreenIndex;
static bool8 sScreensReady = FALSE;
static u32 sScreenGenCounter = 1;
static LuaScreenHost *sActiveScreens[MAX_ACTIVE_SCREENS];
static int sSavedPriorTeam[2] = { 0, 1 };
static bool8 sHasSavedPriorTeam = FALSE;

void ModLuaScreens_SavePriorTeam(int leaderChar, int partnerChar)
{
    sSavedPriorTeam[0] = leaderChar;
    sSavedPriorTeam[1] = partnerChar;
    sHasSavedPriorTeam = TRUE;
}

static void RestorePriorTeam(void)
{
    if (!sHasSavedPriorTeam) {
        return;
    }
    u8 playerIndex = (u8)(gStageData.playerIndex & 1);
    u8 partnerIndex = (u8)((playerIndex + 1) & 1);
    gPlayers[playerIndex].charFlags.character = (u16)sSavedPriorTeam[0];
    gPlayers[partnerIndex].charFlags.character = (u16)sSavedPriorTeam[1];
    ModChar_SetPlayerChar(playerIndex, sSavedPriorTeam[0]);
    ModChar_SetPlayerChar(partnerIndex, sSavedPriorTeam[1]);
}

#define SCREEN_SPRITE_CACHE_MAX 128
typedef struct {
    bool8 inUse;
    u32 lastFrame;
    u32 keyHash;
    AnimId anim;
    u8 variant;
    Sprite spr;
} ScreenSpriteEntry;

typedef struct {
    u32 frameCounter;
    ScreenSpriteEntry entries[SCREEN_SPRITE_CACHE_MAX];
} ScreenSpriteCache;

static ScreenSpriteCache sScreenSpriteCaches[MAX_ACTIVE_SCREENS];

static u32 HashSpriteKey(const char *s)
{
    u32 h = 2166136261u;
    while (*s != '\0') {
        h ^= (u8)(*s++);
        h *= 16777619u;
    }
    return h ? h : 1u;
}

#define SCREEN_AT(i) GROW_LIST_AT(&sScreens, LuaScreenDef, (i))
#define SCREEN_OK(i) ((i) >= 0 && (u32)(i) < sScreens.count && SCREEN_AT(i)->used)

static const char *ScreenNameOf(void *ud, u32 i)
{
    (void)ud;
    return (i < sScreens.count) ? SCREEN_AT(i)->id : "";
}

static void FreezeScreens(void) { GrowList_Freeze(&sScreens); }
static void UnfreezeScreens(void) { sScreens.frozen = FALSE; }

static void EnsureScreens(void)
{
    if (sScreensReady) {
        return;
    }
    sScreensReady = TRUE;
    GrowList_Init(&sScreens, sizeof(LuaScreenDef), GROW_LIST_CEILING, "Lua screens");
    NameIndex_Init(&sScreenIndex);
    ModLimits_RegisterFreeze(FreezeScreens, UnfreezeScreens);
}

static int FindScreen(const char *id)
{
    int idx;
    if (id == NULL || id[0] == '\0') {
        return -1;
    }
    EnsureScreens();
    idx = (int)NameIndex_Get(&sScreenIndex, id, ScreenNameOf, NULL);
    return SCREEN_OK(idx) ? idx : -1;
}

static void UnrefScreenSlot(lua_State *L, LuaScreenDef *s)
{
    if (L == NULL || s == NULL) {
        return;
    }
    if (s->initRef != LUA_NOREF) luaL_unref(L, LUA_REGISTRYINDEX, s->initRef);
    if (s->updateRef != LUA_NOREF) luaL_unref(L, LUA_REGISTRYINDEX, s->updateRef);
    if (s->drawRef != LUA_NOREF) luaL_unref(L, LUA_REGISTRYINDEX, s->drawRef);
    if (s->destroyRef != LUA_NOREF) luaL_unref(L, LUA_REGISTRYINDEX, s->destroyRef);
    s->initRef = s->updateRef = s->drawRef = s->destroyRef = LUA_NOREF;
}

static int RefOptFn(lua_State *L, int tblIdx, const char *field, char *err, size_t errSize, bool32 *ok)
{
    lua_getfield(L, tblIdx, field);
    if (lua_isnil(L, -1)) {
        lua_pop(L, 1);
        return LUA_NOREF;
    }
    if (!lua_isfunction(L, -1)) {
        lua_pop(L, 1);
        if (err != NULL && errSize > 0) {
            snprintf(err, errSize, "%s: must be a function", field);
        }
        *ok = FALSE;
        return LUA_NOREF;
    }
    return luaL_ref(L, LUA_REGISTRYINDEX);
}

static bool32 ScreensApply(lua_State *L, const char *id, int defIdx, ContentMode mode, const char *file, char *err, size_t errSize)
{
    int idx;
    bool32 ok = TRUE;
    LuaScreenDef *s;
    (void)mode;
    (void)file;
    if (!lua_istable(L, defIdx)) {
        snprintf(err, errSize, "a screen is a table { update = fn, init = fn, draw = fn, destroy = fn, ... }");
        return FALSE;
    }
    if (strlen(id) >= SCREEN_ID_MAX) {
        snprintf(err, errSize, "a screen's id is at most %d characters", SCREEN_ID_MAX - 1);
        return FALSE;
    }
    lua_getfield(L, defIdx, "update");
    if (!lua_isfunction(L, -1)) {
        lua_pop(L, 1);
        snprintf(err, errSize, "a screen needs an update(ctx) function");
        return FALSE;
    }
    lua_pop(L, 1);

    EnsureScreens();
    int curMod = ModLua_CurrentMod();
    idx = FindScreen(id);
    if (idx < 0) {
        char why[160];
        if (GrowList_Add(&sScreens, why, sizeof(why)) == NULL) {
            snprintf(err, errSize, "'%s': %s", id, why);
            return FALSE;
        }
        idx = (int)sScreens.count - 1;
        s = SCREEN_AT(idx);
        memset(s, 0, sizeof(*s));
        s->initRef = s->updateRef = s->drawRef = s->destroyRef = LUA_NOREF;
        snprintf(s->id, sizeof(s->id), "%s", id);
        NameIndex_Put(&sScreenIndex, s->id, (u32)idx, ScreenNameOf, NULL);
    } else {
        s = SCREEN_AT(idx);
        UnrefScreenSlot(L, s);
    }

    s->initRef = RefOptFn(L, defIdx, "init", err, errSize, &ok);
    s->updateRef = RefOptFn(L, defIdx, "update", err, errSize, &ok);
    s->drawRef = RefOptFn(L, defIdx, "draw", err, errSize, &ok);
    s->destroyRef = RefOptFn(L, defIdx, "destroy", err, errSize, &ok);
    if (!ok) {
        UnrefScreenSlot(L, s);
        return FALSE;
    }
    s->ownerMod = curMod;
    if (curMod >= 0) {
        s->modModified = TRUE;
    }
    s->gen = ++sScreenGenCounter;
    s->used = TRUE;
    s->disabled = FALSE;
    return TRUE;
}

static void ScreensDisable(const char *id)
{
    int idx = FindScreen(id);
    if (idx >= 0) {
        SCREEN_AT(idx)->disabled = TRUE;
    }
}

const ContentKind gContentScreens = { "screens", "screen", ScreensApply, ScreensDisable, NULL, NULL, FALSE, FALSE, NULL };

/* ============================== ScreenCtx Userdata ============================== */

static bool32 HostValid(const ScreenCtxUd *ud)
{
    if (ud == NULL || ud->host == NULL || ud->host->closing) {
        return FALSE;
    }
    return ud->host->activeSlot >= 0 && ud->host->activeSlot < MAX_ACTIVE_SCREENS
           && sActiveScreens[ud->host->activeSlot] == ud->host
           && ud->host->screenGen == ud->gen;
}

static ScreenCtxUd *CheckScreenCtx(lua_State *L, int idx)
{
    return (ScreenCtxUd *)luaL_checkudata(L, idx, MT_SCREEN_CTX);
}

static void PushScreenCtx(lua_State *L, LuaScreenHost *host)
{
    ScreenCtxUd *ud = (ScreenCtxUd *)lua_newuserdatauv(L, sizeof(ScreenCtxUd), 0);
    ud->host = host;
    ud->gen = host ? host->screenGen : 0;
    luaL_setmetatable(L, MT_SCREEN_CTX);
}

static int Ctx_Close(lua_State *L)
{
    ScreenCtxUd *ud = CheckScreenCtx(L, 1);
    const char *transition = luaL_optstring(L, 2, "none");
    if (HostValid(ud) && ud->host->task != NULL) {
        ModLuaScreens_CloseTask(ud->host->task);
    }
    if (strcmp(transition, "factory_cancel") == 0) {
        RestorePriorTeam();
        SetDefaultDisplaySettings();
        WarpToMap(LEVEL_INDEX(ZONE_1, ACT_SONIC_FACTORY), 0);
    } else if (strcmp(transition, "time_attack_cancel") == 0) {
        RestorePriorTeam();
        MultiSioStop();
        MultiSioInit(0);
        gMultiSioEnabled = 0;
        SetDefaultDisplaySettings();
        CreateMainMenu((CURRENT_GAME_MODE == GAME_MODE_BOSS_TIME_ATTACK) ? 1 : 0, 5);
    } else if (strcmp(transition, "coop_cancel") == 0) {
        RestorePriorTeam();
        MultiSioStop();
        MultiSioInit(0);
        gMultiSioEnabled = 0;
        SetDefaultDisplaySettings();
        CreateMainMenu(1, 4);
    } else if (strcmp(transition, "story_cancel") == 0) {
        RestorePriorTeam();
        MultiSioStop();
        MultiSioInit(0);
        gMultiSioEnabled = 0;
        SetDefaultDisplaySettings();
        if (CURRENT_GAME_MODE == GAME_MODE_TIME_ATTACK) {
            CreateMainMenu(0, 5);
        } else if (CURRENT_GAME_MODE == GAME_MODE_BOSS_TIME_ATTACK) {
            CreateMainMenu(1, 5);
        } else {
            CreateMainMenu(0, 0);
        }
    } else if (strcmp(transition, "title") == 0) {
        u8 titleArg = (u8)luaL_optinteger(L, 3, 1);
        SetDefaultDisplaySettings();
        sub_808ADF0(titleArg);
    } else if (strcmp(transition, "main_menu") == 0) {
        s16 arg0 = (s16)luaL_optinteger(L, 3, 0);
        u8 arg1 = (u8)luaL_optinteger(L, 4, 0);
        SetDefaultDisplaySettings();
        CreateMainMenu(arg0, arg1);
    } else if (strcmp(transition, "hub_warp") == 0) {
        s16 zone = (s16)luaL_optinteger(L, 3, LOADED_SAVE->continueZone);
        s16 warpId = (s16)luaL_optinteger(L, 4, 4);
        bool32 act10SpecialExit = FALSE;
        if (gInGameplayStage) {
            if (gStageData.act == 10 && gStageData.unkD == 1) {
                act10SpecialExit = TRUE;
            } else if (gStageData.act != 10) {
                u8 pid = (u8)gStageData.playerIndex;
                u8 partnerId = gPlayers[pid].charFlags.partnerIndex;
                if (gPlayers[pid].unkC4[0] != NULL && gPlayers[pid].unkC4[1] != NULL && gPlayers[pid].unkC4[2] != NULL) {
                    sub_8004CC8((s16)pid);
                }
                if (partnerId < NUM_MULTI_PLAYER_CHARS && gPlayers[partnerId].unkC4[0] != NULL
                    && gPlayers[partnerId].unkC4[1] != NULL && gPlayers[partnerId].unkC4[2] != NULL) {
                    sub_8004CC8((s16)partnerId);
                }
                DestroyStageEntitiesManager();
                sub_8051140();
            }
            sub_8001E58();
        }
        TasksDestroyAll();
        PAUSE_BACKGROUNDS_QUEUE();
        gBgSpritesCount = 0;
        PAUSE_GRAPHICS_QUEUE();
        SetDefaultDisplaySettings();
        if (act10SpecialExit) {
            sub_808ADF0(1);
        } else {
            WarpToMap(LEVEL_INDEX(zone, ACT_HUB), warpId);
        }
    } else if (strcmp(transition, "options") == 0) {
        u16 arg0 = (u16)luaL_optinteger(L, 3, 0);
        LaunchOptionsMenu(arg0);
    } else if (strcmp(transition, "game_intro") == 0) {
        LaunchGameIntro();
    } else if (strcmp(transition, "time_attack_stage") == 0) {
        s16 zone = (s16)luaL_checkinteger(L, 3);
        s16 act = (s16)luaL_checkinteger(L, 4);
        bool32 isBoss = lua_toboolean(L, 5) ? TRUE : FALSE;
        CURRENT_GAME_MODE = isBoss ? GAME_MODE_BOSS_TIME_ATTACK : GAME_MODE_TIME_ATTACK;
        WarpToMap(isBoss ? LEVEL_INDEX(zone, 7) : (LEVEL_INDEX(zone, act) + 3), 0);
        gStageData.difficulty = 0;
    } else if (strcmp(transition, "character_select") == 0) {
        ECharSelectCreateIndex createIdx = (ECharSelectCreateIndex)luaL_optinteger(L, 3, CSCI_STORY_SINGLE);
        if (!lua_isnoneornil(L, 4)) {
            CURRENT_GAME_MODE = (u8)luaL_checkinteger(L, 4);
        }
        gStageData.playerIndex = PLAYER_1;
        SetDefaultDisplaySettings();
        CreateCharacterSelect(createIdx);
    } else if (strcmp(transition, "mp_multipak") == 0) {
        CURRENT_GAME_MODE = GAME_MODE_MP_MULTI_PACK;
        SetDefaultDisplaySettings();
        CreateMultiPakConnectionCheck(0);
    } else if (strcmp(transition, "mp_singlepak") == 0) {
        CURRENT_GAME_MODE = GAME_MODE_MP_SINGLE_PACK;
        SetDefaultDisplaySettings();
        sub_8000340(0);
    }
    return 0;
}

static int Ctx_Viewport(lua_State *L)
{
    (void)CheckScreenCtx(L, 1);
    lua_pushinteger(L, DISPLAY_WIDTH);
    lua_pushinteger(L, DISPLAY_HEIGHT);
    lua_pushinteger(L, DISPLAY_CENTER_X);
    lua_pushinteger(L, DISPLAY_CENTER_Y);
    return 4;
}

static int Ctx_SetWin(lua_State *L)
{
    (void)CheckScreenCtx(L, 1);
    int winIdx = (int)luaL_checkinteger(L, 2);
    int x0 = (int)luaL_checkinteger(L, 3);
    int x1 = (int)luaL_checkinteger(L, 4);
    int y0 = (int)luaL_checkinteger(L, 5);
    int y1 = (int)luaL_checkinteger(L, 6);
    if (winIdx != 0 && winIdx != 1) {
        return luaL_error(L, "ctx:set_win: win_idx must be 0 or 1");
    }
    if (x0 < 0) x0 = 0;
    if (x0 > 0xFFFF) x0 = 0xFFFF;
    if (x1 < 0) x1 = 0;
    if (x1 > 0xFFFF) x1 = 0xFFFF;
    if (y0 < 0) y0 = 0;
    if (y0 > 0xFFFF) y0 = 0xFFFF;
    if (y1 < 0) y1 = 0;
    if (y1 > 0xFFFF) y1 = 0xFFFF;
    if (winIdx == 0) {
        gWinRegs[WINREG_WIN0H] = WIN_RANGE((u16)x0, (u16)x1);
        gWinRegs[WINREG_WIN0V] = WIN_RANGE((u16)y0, (u16)y1);
    } else {
        gWinRegs[WINREG_WIN1H] = WIN_RANGE((u16)x0, (u16)x1);
        gWinRegs[WINREG_WIN1V] = WIN_RANGE((u16)y0, (u16)y1);
    }
    if (!lua_isnoneornil(L, 7)) {
        gWinRegs[WINREG_WININ] = (winreg_t)luaL_checkinteger(L, 7);
    }
    if (!lua_isnoneornil(L, 8)) {
        gWinRegs[WINREG_WINOUT] = (winreg_t)luaL_checkinteger(L, 8);
    }
    return 0;
}

static int Ctx_StopAllAudio(lua_State *L)
{
    (void)CheckScreenCtx(L, 1);
    m4aMPlayAllStop();
    return 0;
}

static int Ctx_TeamChars(lua_State *L)
{
    (void)CheckScreenCtx(L, 1);
    int slot0 = ModChar_GetPlayerChar(&gPlayers[PLAYER_1]);
    int slot1 = ModChar_GetPlayerChar(&gPlayers[PLAYER_2]);
    const ModCharDef *c0 = ModChar_Get(slot0);
    const ModCharDef *c1 = ModChar_Get(slot1);
    const char *id0 = "sonic";
    const char *id1 = "tails";
    if (c0 != NULL && c0->id[0] != '\0') {
        id0 = c0->id;
    } else {
        slot0 = 0;
    }
    if (c1 != NULL && c1->id[0] != '\0') {
        id1 = c1->id;
    } else {
        slot1 = 2;
    }
    lua_pushstring(L, id0);
    lua_pushstring(L, id1);
    lua_pushinteger(L, slot0);
    lua_pushinteger(L, slot1);
    return 4;
}

static int Ctx_SetDispCnt(lua_State *L)
{
    (void)CheckScreenCtx(L, 1);
    gDispCnt = (u16)luaL_checkinteger(L, 2);
    return 0;
}

static int Ctx_GetDispCnt(lua_State *L)
{
    (void)CheckScreenCtx(L, 1);
    lua_pushinteger(L, (lua_Integer)gDispCnt);
    return 1;
}

static int Ctx_SetBgCnt(lua_State *L)
{
    (void)CheckScreenCtx(L, 1);
    int bg = (int)luaL_checkinteger(L, 2);
    if (bg < 0 || bg >= NUM_BACKGROUNDS) {
        return luaL_error(L, "ctx:set_bgcnt: bg must be 0..3");
    }
    gBgCntRegs[bg] = (u16)luaL_checkinteger(L, 3);
    return 0;
}

static int Ctx_BgScroll(lua_State *L)
{
    (void)CheckScreenCtx(L, 1);
    int bg = (int)luaL_checkinteger(L, 2);
    if (bg < 0 || bg >= NUM_BACKGROUNDS) {
        return luaL_error(L, "ctx:bg_scroll: bg must be 0..3");
    }
    gBgScrollRegs[bg][0] = (s16)luaL_checkinteger(L, 3);
    gBgScrollRegs[bg][1] = (s16)luaL_checkinteger(L, 4);
    return 0;
}

static int Ctx_BgSetAffine(lua_State *L)
{
    (void)CheckScreenCtx(L, 1);
    int bg = (int)luaL_checkinteger(L, 2);
    if (bg != 2 && bg != 3) {
        return luaL_error(L, "ctx:bg_set_affine: bg must be 2 or 3");
    }
    int slot = bg - 2;
    gBgAffineRegs[slot].pa = (s16)luaL_checkinteger(L, 3);
    gBgAffineRegs[slot].pb = (s16)luaL_checkinteger(L, 4);
    gBgAffineRegs[slot].pc = (s16)luaL_checkinteger(L, 5);
    gBgAffineRegs[slot].pd = (s16)luaL_checkinteger(L, 6);
    gBgAffineRegs[slot].x = (s32)luaL_checkinteger(L, 7);
    gBgAffineRegs[slot].y = (s32)luaL_checkinteger(L, 8);
    return 0;
}

static int Ctx_BgSetAffineGba(lua_State *L)
{
    (void)CheckScreenCtx(L, 1);
    int bg = (int)luaL_checkinteger(L, 2);
    if (bg != 2 && bg != 3) {
        return luaL_error(L, "ctx:bg_set_affine_gba: bg must be 2 or 3");
    }
    u16 angle = (u16)luaL_checkinteger(L, 3);
    s16 scaleX = (s16)luaL_checkinteger(L, 4);
    s16 scaleY = (s16)luaL_checkinteger(L, 5);
    s16 cx = (s16)luaL_checkinteger(L, 6);
    s16 cy = (s16)luaL_checkinteger(L, 7);
    s16 sx = (s16)luaL_checkinteger(L, 8);
    s16 sy = (s16)luaL_checkinteger(L, 9);
    SA2_LABEL(sub_8003EE4)(angle, scaleX, scaleY, cx, cy, sx, sy, &gBgAffineRegs[bg - 2]);
    return 0;
}

static int Ctx_BgLoadTilemap(lua_State *L)
{
    (void)CheckScreenCtx(L, 1);
    int bg = (int)luaL_checkinteger(L, 2);
    u16 tilemapId = (u16)luaL_checkinteger(L, 3);
    u32 tilesOff = (u32)luaL_optinteger(L, 4, 0);
    u32 mapOff = (u32)luaL_optinteger(L, 5, 0);
    u16 flags = (u16)luaL_optinteger(L, 6, 0);
    u16 targetTilesX = (u16)luaL_optinteger(L, 7, 0x20);
    u16 targetTilesY = (u16)luaL_optinteger(L, 8, 0x20);
    if (bg < 0 || bg >= NUM_BACKGROUNDS) {
        return luaL_error(L, "ctx:bg_load_tilemap: bg must be 0..3");
    }
    static Background sLuaScreenBgPool[16];
    static u32 sLuaScreenBgCursor = 0;
    Background *b = &sLuaScreenBgPool[sLuaScreenBgCursor++ & 15u];
    memset(b, 0, sizeof(*b));
    b->graphics.dest = (void *)(BG_VRAM + tilesOff);
    b->layoutVram = (u16 *)(BG_VRAM + mapOff);
    b->tilemapId = tilemapId;
    b->flags = (u16)((flags & ~BACKGROUND_FLAGS_MASK_BG_ID) | ((u16)bg & BACKGROUND_FLAGS_MASK_BG_ID));
    b->unk18 = 0;
    b->unk1A = 0;
    b->unk1E = 0;
    b->unk20 = 0;
    b->unk22 = 0;
    b->unk24 = 0;
    b->targetTilesX = targetTilesX;
    b->targetTilesY = targetTilesY;
    DrawBackground(b);
    return 0;
}

static int Ctx_BgClearTilemap(lua_State *L)
{
    (void)CheckScreenCtx(L, 1);
    int bg = (int)luaL_checkinteger(L, 2);
    if (bg < 0 || bg >= NUM_BACKGROUNDS) {
        return luaL_error(L, "ctx:bg_clear_tilemap: bg must be 0..3");
    }
    u8 fillTile = (u8)luaL_optinteger(L, 3, 0);
    u8 defaultRows = ((gBgCntRegs[bg] & BGCNT_TXT256x512) != 0) ? 0x40 : 0x20;
    u8 rows = (u8)luaL_optinteger(L, 4, defaultRows);
    gBgSprites_Unknown1[bg] = fillTile;
    gBgSprites_Unknown2[bg][0] = 0;
    gBgSprites_Unknown2[bg][1] = 0;
    gBgSprites_Unknown2[bg][2] = 0xFF;
    gBgSprites_Unknown2[bg][3] = rows;
    return 0;
}

static int Ctx_SetPaletteRow(lua_State *L)
{
    (void)CheckScreenCtx(L, 1);
    bool32 isObj = lua_toboolean(L, 2) ? TRUE : FALSE;
    int row = (int)luaL_checkinteger(L, 3);
    const char *colorName = luaL_checkstring(L, 4);
    if (row < 0 || row >= 16) {
        return luaL_error(L, "ctx:set_palette_row: row must be 0..15");
    }
    u16 id = Colors_Find(colorName);
    const ColorList *cl = (id != COLORS_NONE) ? Colors_Get(id) : NULL;
    if (cl == NULL) {
        return luaL_error(L, "ctx:set_palette_row: unknown colour list '%s'", colorName);
    }
    u16 *dst = isObj ? ((u16 *)OBJ_PLTT + row * 16) : &gBgPalette[row * 16];
    int n = cl->count < 16 ? cl->count : 16;
    for (int i = 0; i < n; i++) {
        dst[i] = cl->c555[i];
    }
    if (isObj) {
        Colors_FillRows("screen_obj", cl->c555, row * 16, n);
    }
    gFlags |= isObj ? FLAGS_UPDATE_SPRITE_PALETTES : FLAGS_UPDATE_BACKGROUND_PALETTES;
    return 0;
}

static int Ctx_SetBgColor(lua_State *L)
{
    (void)CheckScreenCtx(L, 1);
    int idx = (int)luaL_checkinteger(L, 2);
    u16 c555 = (u16)luaL_checkinteger(L, 3);
    if (idx < 0 || idx >= 256) {
        return luaL_error(L, "ctx:set_bg_color: index must be 0..255");
    }
    gBgPalette[idx] = c555;
    gFlags |= FLAGS_UPDATE_BACKGROUND_PALETTES;
    return 0;
}

static int Ctx_SetBlend(lua_State *L)
{
    (void)CheckScreenCtx(L, 1);
    gBldRegs.bldCnt = (u16)luaL_checkinteger(L, 2);
    gBldRegs.bldAlpha = (u16)luaL_optinteger(L, 3, gBldRegs.bldAlpha);
    gBldRegs.bldY = (u16)luaL_optinteger(L, 4, gBldRegs.bldY);
    return 0;
}

static int Ctx_SetHBlankCopy(lua_State *L)
{
    (void)CheckScreenCtx(L, 1);
    const char *target = luaL_checkstring(L, 2);
    luaL_checktype(L, 3, LUA_TTABLE);
    void *regTarget = NULL;
    if (strcmp(target, "bldalpha") == 0) {
        regTarget = (void *)&REG_BLDALPHA;
    } else if (strcmp(target, "win0h") == 0) {
        regTarget = (void *)&REG_WIN0H;
    } else if (strcmp(target, "bg2hofs") == 0) {
        regTarget = (void *)&REG_BG2HOFS;
    } else if (strcmp(target, "bg1hofs") == 0) {
        regTarget = (void *)&REG_BG1HOFS;
    } else if (strcmp(target, "bg0hofs") == 0) {
        regTarget = (void *)&REG_BG0HOFS;
    } else {
        return luaL_error(L, "ctx:set_hblank_copy: unknown target '%s'", target);
    }
    if (strcmp(target, "win0h") == 0) {
        winreg_t *dst = (winreg_t *)gBgOffsetsHBlankPrimary;
        winreg_t lastVal = 0;
        int len = (int)lua_rawlen(L, 3);
        for (int i = 0; i < DISPLAY_HEIGHT; i++) {
            if (i < len) {
                lua_rawgeti(L, 3, i + 1);
                u16 raw = (u16)lua_tointeger(L, -1);
                lastVal = WIN_RANGE((u16)((raw >> 8) & 0xFFu), (u16)(raw & 0xFFu));
                lua_pop(L, 1);
            }
            dst[i] = lastVal;
        }
        gFlags |= FLAGS_EXECUTE_HBLANK_COPY;
        gHBlankCopyTarget = (void *)&REG_WIN0H;
        gHBlankCopySize = sizeof(winreg_t);
        return 0;
    }
    u16 *dst = gBgOffsetsHBlankPrimary;
    u16 lastVal = 0;
    int len = (int)lua_rawlen(L, 3);
    for (int i = 0; i < DISPLAY_HEIGHT; i++) {
        if (i < len) {
            lua_rawgeti(L, 3, i + 1);
            lastVal = (u16)lua_tointeger(L, -1);
            lua_pop(L, 1);
        }
        dst[i] = lastVal;
    }
    gFlags |= FLAGS_EXECUTE_HBLANK_COPY;
    gHBlankCopyTarget = regTarget;
    gHBlankCopySize = sizeof(u16);
    return 0;
}

static int Ctx_ClearHBlankCopy(lua_State *L)
{
    (void)CheckScreenCtx(L, 1);
    gFlags &= ~FLAGS_EXECUTE_HBLANK_COPY;
    gHBlankCopyTarget = NULL;
    gHBlankCopySize = 0;
    return 0;
}

static int Ctx_DrawBgSprite(lua_State *L)
{
    (void)CheckScreenCtx(L, 1);
    int animId = -1;
    if (lua_type(L, 2) == LUA_TSTRING) {
        animId = SpriteStore_FindAnim(lua_tostring(L, 2));
    } else if (lua_isinteger(L, 2)) {
        animId = (int)lua_tointeger(L, 2);
    }
    if (animId < 0) {
        lua_pushboolean(L, 0);
        return 1;
    }
    u16 variant = (u16)luaL_optinteger(L, 3, 0);
    s16 x = (s16)luaL_checkinteger(L, 4);
    s16 y = (s16)luaL_checkinteger(L, 5);
    int bg = (int)luaL_optinteger(L, 6, 1);
    u32 vramOff = (u32)luaL_optinteger(L, 7, 0x4000);
    u32 frameFlags = (u32)luaL_optinteger(L, 8, 0x8000);

    static Sprite sLuaBgSprites[16];
    static u32 sLuaBgSpriteCursor = 0;
    Sprite *s = &sLuaBgSprites[sLuaBgSpriteCursor++ & 15u];
    memset(s, 0, sizeof(*s));
    Sprite_SetBgTarget(s, (u8 *)(BG_VRAM + vramOff), (u8)bg);
    s->anim = (AnimId)animId;
    s->variant = (u8)variant;
    s->prevVariant = -1;
    s->prevAnim = -1;
    s->x = x;
    s->y = y;
    s->oamFlags = 0;
    s->animCursor = 0;
    s->qAnimDelay = 0;
    s->animSpeed = 0x10;
    s->frameFlags = frameFlags;
    s->hitboxes[0].index = -1;
    UpdateSpriteAnimation_BG(s);
    sub_80BE46C(s);
    lua_pushboolean(L, 1);
    return 1;
}

static int Ctx_DrawGbaSprite(lua_State *L)
{
    ScreenCtxUd *ud = CheckScreenCtx(L, 1);
    int animId = -1;
    if (lua_type(L, 2) == LUA_TSTRING) {
        animId = SpriteStore_FindAnim(lua_tostring(L, 2));
    } else if (lua_isinteger(L, 2)) {
        animId = (int)lua_tointeger(L, 2);
    }
    if (animId < 0) {
        lua_pushboolean(L, 0);
        return 1;
    }
    u16 variant = (u16)luaL_optinteger(L, 3, 0);
    s16 x = (s16)luaL_checkinteger(L, 4);
    s16 y = (s16)luaL_checkinteger(L, 5);
    u32 explicitKey = 0;
    if (lua_istable(L, 6)) {
        lua_getfield(L, 6, "key");
        if (lua_type(L, -1) == LUA_TSTRING) {
            explicitKey = HashSpriteKey(lua_tostring(L, -1));
        } else if (lua_isinteger(L, -1)) {
            explicitKey = ((u32)lua_tointeger(L, -1) * 2654435761u) | 1u;
        }
        lua_pop(L, 1);
    }

    Sprite fallback;
    Sprite *s = &fallback;
    bool32 reused = FALSE;
    if (HostValid(ud) && ud->host->activeSlot >= 0 && ud->host->activeSlot < MAX_ACTIVE_SCREENS) {
        ScreenSpriteCache *cache = &sScreenSpriteCaches[ud->host->activeSlot];
        u32 curFrame = cache->frameCounter;
        int matchIdx = -1;
        int freeIdx = -1;
        int oldestIdx = 0;
        u32 oldestFrame = 0xFFFFFFFFu;
        for (int i = 0; i < SCREEN_SPRITE_CACHE_MAX; i++) {
            ScreenSpriteEntry *e = &cache->entries[i];
            if (!e->inUse) {
                if (freeIdx < 0) freeIdx = i;
                continue;
            }
            if (e->lastFrame < oldestFrame) {
                oldestFrame = e->lastFrame;
                oldestIdx = i;
            }
            if (e->lastFrame != curFrame) {
                if (explicitKey != 0) {
                    if (e->keyHash == explicitKey) {
                        matchIdx = i;
                        break;
                    }
                } else if (e->keyHash == 0 && e->anim == (AnimId)animId && e->variant == (u8)variant) {
                    matchIdx = i;
                    break;
                }
            }
        }
        int slotIdx = (matchIdx >= 0) ? matchIdx : ((freeIdx >= 0) ? freeIdx : oldestIdx);
        ScreenSpriteEntry *e = &cache->entries[slotIdx];
        reused = (matchIdx >= 0) && e->inUse && (e->anim == (AnimId)animId) && (e->variant == (u8)variant);
        e->inUse = TRUE;
        e->lastFrame = curFrame;
        e->keyHash = explicitKey;
        e->anim = (AnimId)animId;
        e->variant = (u8)variant;
        s = &e->spr;
    }

    if (!reused) {
        memset(s, 0, sizeof(*s));
        s->anim = (AnimId)animId;
        s->variant = (u8)variant;
        s->prevVariant = -1;
        s->prevAnim = -1;
        s->animSpeed = SPRITE_ANIM_SPEED(1.0);
        s->hitboxes[0].index = -1;
        s->look = LOOK_NONE;
        s->colors = COLORS_NONE;
        s->animColors = COLORS_NONE;
    }
    s->x = x;
    s->y = y;
    s->oamFlags = SPRITE_OAM_ORDER(8);
    u32 preservedFlags = reused ? (s->frameFlags & (SPRITE_FLAG_MASK_ANIM_OVER | SPRITE_FLAG_MASK_26)) : 0;
    s->frameFlags = preservedFlags;
    u16 overrideColors = COLORS_NONE;
    bool32 clearColors = FALSE;
    bool32 clearLook = FALSE;
    bool32 useLockedGrey = FALSE;
    bool32 staticFrame = FALSE;
    if (lua_istable(L, 6)) {
        lua_getfield(L, 6, "oam_flags");
        if (lua_isinteger(L, -1)) s->oamFlags = (u16)lua_tointeger(L, -1);
        lua_pop(L, 1);
        lua_getfield(L, 6, "frame_flags");
        if (lua_isinteger(L, -1)) s->frameFlags = preservedFlags | (u32)lua_tointeger(L, -1);
        lua_pop(L, 1);
        lua_getfield(L, 6, "flip_h");
        if (lua_toboolean(L, -1)) s->frameFlags |= SPRITE_FLAG_MASK_X_FLIP;
        lua_pop(L, 1);
        lua_getfield(L, 6, "flip_v");
        if (lua_toboolean(L, -1)) s->frameFlags |= SPRITE_FLAG_MASK_Y_FLIP;
        lua_pop(L, 1);
        lua_getfield(L, 6, "priority");
        if (lua_isinteger(L, -1)) {
            s->frameFlags = (s->frameFlags & ~SPRITE_FLAG_MASK_PRIORITY)
                            | SPRITE_FLAG(PRIORITY, (u32)lua_tointeger(L, -1) & 3u);
        }
        lua_pop(L, 1);
        lua_getfield(L, 6, "colors");
        if (lua_type(L, -1) == LUA_TSTRING) {
            overrideColors = Colors_Find(lua_tostring(L, -1));
        } else if (lua_isboolean(L, -1) && !lua_toboolean(L, -1)) {
            clearColors = TRUE;
        }
        lua_pop(L, 1);
        lua_getfield(L, 6, "look");
        if (lua_type(L, -1) == LUA_TSTRING) {
            const char *lookName = lua_tostring(L, -1);
            s->look = Look_Find(lookName);
            if (s->look == LOOK_NONE && strcmp(lookName, "grey") == 0) {
                useLockedGrey = TRUE;
            }
        } else if (lua_isboolean(L, -1) && !lua_toboolean(L, -1)) {
            clearLook = TRUE;
        }
        lua_pop(L, 1);
        lua_getfield(L, 6, "anim_speed");
        if (lua_isinteger(L, -1)) s->animSpeed = (u8)lua_tointeger(L, -1);
        lua_pop(L, 1);
        lua_getfield(L, 6, "static_frame");
        if (lua_toboolean(L, -1)) staticFrame = TRUE;
        lua_pop(L, 1);
    }
    if (clearLook) {
        s->look = LOOK_NONE;
    }
    if (!staticFrame || !reused) {
        UpdateSpriteAnimation(s);
    }
    if (useLockedGrey) {
        extern u8 gUnknown_080D9448[32];
        Colors_FillRows("code_2", (const u16 *)gUnknown_080D9448, 0x50U, 0x10U);
        s->colors = Colors_Row("code_2", 5);
    } else if (overrideColors != COLORS_NONE) {
        s->colors = overrideColors;
    } else if (clearColors) {
        s->colors = COLORS_NONE;
    }
    {
        bool32 isHudScreen = HostValid(ud) && SCREEN_OK(ud->host->screenIdx)
                             && (strcmp(SCREEN_AT(ud->host->screenIdx)->id, "pause") == 0
                                 || strcmp(SCREEN_AT(ud->host->screenIdx)->id, "game_over") == 0);
        bool32 hudPass = (!gHudOamTaggingActive && VideoConfig_IsHudOverlayActive()
                          && ((gFlags & FLAGS_PAUSE_GAME) != 0 || isHudScreen));
        if (hudPass) {
            Platform_BeginHudPass();
        }
        DisplaySprite(s);
        if (hudPass) {
            Platform_EndHudPass();
        }
    }
    lua_pushboolean(L, 1);
    return 1;
}

static int Ctx_ConfirmTeam(lua_State *L)
{
    ScreenCtxUd *ud = CheckScreenCtx(L, 1);
    const char *leaderStr = luaL_checkstring(L, 2);
    const char *partnerStr = luaL_checkstring(L, 3);
    const char *transition = luaL_optstring(L, 4, "none");
    int leaderId = ModChar_Find(leaderStr);
    int partnerId = ModChar_Find(partnerStr);
    if (leaderId < 0 || ModChar_IsDisabled(leaderId)) {
        return luaL_error(L, "ctx:confirm_team: unknown or disabled leader '%s'", leaderStr);
    }
    if (partnerId < 0 || ModChar_IsDisabled(partnerId)) {
        return luaL_error(L, "ctx:confirm_team: unknown or disabled partner '%s'", partnerStr);
    }
    bool32 isMpOnly = (strcmp(transition, "mp") == 0);
    bool32 isFactory = (strcmp(transition, "factory") == 0);
    bool32 isCoopMap = (strcmp(transition, "coop_map") == 0);
    bool32 isTimeRecords = (strcmp(transition, "time_records") == 0);

    if (isMpOnly) {
        gPlayers[PLAYER_1].charFlags.character = (u16)leaderId;
        gPlayers[PLAYER_2].charFlags.character = (u16)partnerId;
        ModChar_SetPlayerChar(PLAYER_1, leaderId);
        ModChar_SetPlayerChar(PLAYER_2, partnerId);
        ModSave_SetLastTeam(leaderStr, partnerStr);
        return 0;
    }

    if (isFactory) {
        if (CURRENT_GAME_MODE == GAME_MODE_MP_STORY_COOP) {
            u8 playerIndex = (u8)(gStageData.playerIndex & 1);
            u8 partnerIndex = (u8)((playerIndex + 1) & 1);
            int charPlayer = (playerIndex == PLAYER_1) ? leaderId : partnerId;
            int charPartner = (playerIndex == PLAYER_1) ? partnerId : leaderId;
            gPlayers[playerIndex].callback = NULL;
            gPlayers[playerIndex].charFlags.partnerIndex = partnerIndex;
            gPlayers[playerIndex].charFlags.character = (u16)charPlayer;
            gPlayers[playerIndex].charFlags.someIndex = 1;
            gPlayers[partnerIndex].callback = NULL;
            gPlayers[partnerIndex].charFlags.someIndex = 3;
            gPlayers[partnerIndex].charFlags.playerIndex = partnerIndex;
            gPlayers[partnerIndex].charFlags.partnerIndex = playerIndex;
            gPlayers[partnerIndex].charFlags.character = (u16)charPartner;
            gPlayers[PLAYER_3].callback = NULL;
            gPlayers[PLAYER_3].charFlags.someIndex = 0;
            gPlayers[PLAYER_4].callback = NULL;
            gPlayers[PLAYER_4].charFlags.someIndex = 0;
            ModChar_SetPlayerChar(playerIndex, charPlayer);
            ModChar_SetPlayerChar(partnerIndex, charPartner);
        } else {
            gStageData.playerIndex = PLAYER_1;
            gPlayers[PLAYER_1].callback = NULL;
            gPlayers[PLAYER_1].charFlags.character = (u16)leaderId;
            gPlayers[PLAYER_1].charFlags.partnerIndex = PLAYER_2;
            gPlayers[PLAYER_1].charFlags.someIndex = 1;
            gPlayers[PLAYER_2].callback = NULL;
            gPlayers[PLAYER_2].charFlags.character = (u16)partnerId;
            gPlayers[PLAYER_2].charFlags.partnerIndex = PLAYER_1;
            gPlayers[PLAYER_2].charFlags.someIndex = 2;
            gPlayers[PLAYER_3].callback = NULL;
            gPlayers[PLAYER_3].charFlags.someIndex = 0;
            gPlayers[PLAYER_4].callback = NULL;
            gPlayers[PLAYER_4].charFlags.someIndex = 0;
            ModChar_SetPlayerChar(PLAYER_1, leaderId);
            ModChar_SetPlayerChar(PLAYER_2, partnerId);
        }
        ModSave_SetLastTeam(leaderStr, partnerStr);
        if (HostValid(ud) && ud->host->task != NULL) {
            ModLuaScreens_CloseTask(ud->host->task);
        }
        SetDefaultDisplaySettings();
        WarpToMap(LEVEL_INDEX(ZONE_1, ACT_SONIC_FACTORY), 0);
        return 0;
    }

    if (isCoopMap) {
        u8 playerIndex = (u8)(gStageData.playerIndex & 1);
        u8 partnerIndex = (u8)((playerIndex + 1) & 1);
        int charPlayer = (playerIndex == PLAYER_1) ? leaderId : partnerId;
        int charPartner = (playerIndex == PLAYER_1) ? partnerId : leaderId;
        sub_800214C();
        gStageData.difficulty = LOADED_SAVE->difficulty;
        gPlayers[playerIndex].callback = NULL;
        gPlayers[playerIndex].charFlags.partnerIndex = partnerIndex;
        gPlayers[playerIndex].charFlags.character = (u16)charPlayer;
        gPlayers[playerIndex].charFlags.someIndex = 1;
        gPlayers[partnerIndex].callback = NULL;
        gPlayers[partnerIndex].charFlags.someIndex = 3;
        gPlayers[partnerIndex].charFlags.playerIndex = partnerIndex;
        gPlayers[partnerIndex].charFlags.partnerIndex = playerIndex;
        gPlayers[partnerIndex].charFlags.character = (u16)charPartner;
        gPlayers[PLAYER_3].callback = NULL;
        gPlayers[PLAYER_3].charFlags.someIndex = 0;
        gPlayers[PLAYER_4].callback = NULL;
        gPlayers[PLAYER_4].charFlags.someIndex = 0;
        ModChar_SetPlayerChar(playerIndex, charPlayer);
        ModChar_SetPlayerChar(partnerIndex, charPartner);
        ModSave_SetLastTeam(leaderStr, partnerStr);
        if (HostValid(ud) && ud->host->task != NULL) {
            ModLuaScreens_CloseTask(ud->host->task);
        }
        SetDefaultDisplaySettings();
        WarpToMap(LEVEL_INDEX(ZONE_1, ACT_HUB), 0);
        return 0;
    }

    gStageData.playerIndex = PLAYER_1;
    if (!(isTimeRecords && CURRENT_GAME_MODE == GAME_MODE_BOSS_TIME_ATTACK)) {
        sub_800214C();
    }
    if (!isTimeRecords) {
        gStageData.difficulty = LOADED_SAVE->difficulty;
    }

    gPlayers[PLAYER_1].callback = NULL;
    gPlayers[PLAYER_1].charFlags.character = (u16)leaderId;
    gPlayers[PLAYER_1].charFlags.partnerIndex = PLAYER_2;
    gPlayers[PLAYER_1].charFlags.someIndex = 1;
    gPlayers[PLAYER_2].callback = NULL;
    gPlayers[PLAYER_2].charFlags.character = (u16)partnerId;
    gPlayers[PLAYER_2].charFlags.partnerIndex = PLAYER_1;
    gPlayers[PLAYER_2].charFlags.someIndex = 2;
    gPlayers[PLAYER_3].callback = NULL;
    gPlayers[PLAYER_3].charFlags.someIndex = 0;
    gPlayers[PLAYER_4].callback = NULL;
    gPlayers[PLAYER_4].charFlags.someIndex = 0;
    ModChar_SetPlayerChar(PLAYER_1, leaderId);
    ModChar_SetPlayerChar(PLAYER_2, partnerId);
    ModSave_SetLastTeam(leaderStr, partnerStr);

    if (HostValid(ud) && ud->host->task != NULL && strcmp(transition, "none") != 0) {
        ModLuaScreens_CloseTask(ud->host->task);
    }
    if (strcmp(transition, "none") != 0) {
        SetDefaultDisplaySettings();
    }
    if (strcmp(transition, "opening") == 0) {
        if (LOADED_SAVE->unk34 & 1) {
            WarpToMap(LEVEL_INDEX(LOADED_SAVE->continueZone, ACT_HUB), 0);
        } else {
            CreateNewGamesaveOpening();
        }
    } else if (isTimeRecords) {
        CreateTimeRecordScreen((CURRENT_GAME_MODE == GAME_MODE_BOSS_TIME_ATTACK) ? 2 : 1);
    } else if (strcmp(transition, "main_menu") == 0) {
        CreateMainMenu(0, 0);
    } else if (strcmp(transition, "map") == 0) {
        WarpToMap(LEVEL_INDEX(LOADED_SAVE->continueZone, ACT_HUB), 0);
    }
    return 0;
}

static int Ctx_Index(lua_State *L)
{
    ScreenCtxUd *ud = CheckScreenCtx(L, 1);
    const char *k = luaL_checkstring(L, 2);
    if (strcmp(k, "valid") == 0) {
        lua_pushboolean(L, HostValid(ud) ? 1 : 0);
        return 1;
    }
    lua_getmetatable(L, 1);
    lua_pushvalue(L, 2);
    lua_rawget(L, -2);
    if (!lua_isnil(L, -1)) {
        return 1;
    }
    lua_pop(L, 2);

    if (!HostValid(ud)) {
        lua_pushnil(L);
        return 1;
    }
    LuaScreenHost *h = ud->host;
    if (strcmp(k, "id") == 0) {
        lua_pushstring(L, SCREEN_OK(h->screenIdx) ? SCREEN_AT(h->screenIdx)->id : "");
        return 1;
    }
    if (strcmp(k, "config") == 0) {
        if (SCREEN_OK(h->screenIdx)) {
            Content_PushDef(L, &gContentScreens, SCREEN_AT(h->screenIdx)->id);
        } else {
            lua_pushnil(L);
        }
        return 1;
    }
    if (strcmp(k, "state") == 0) {
        if (h->stateRef != LUA_NOREF) {
            lua_rawgeti(L, LUA_REGISTRYINDEX, h->stateRef);
        } else {
            lua_pushnil(L);
        }
        return 1;
    }
    if (strcmp(k, "params") == 0) {
        if (h->paramsRef != LUA_NOREF) {
            lua_rawgeti(L, LUA_REGISTRYINDEX, h->paramsRef);
        } else {
            lua_newtable(L);
        }
        return 1;
    }
    return luaL_error(L, "sa3.ScreenCtx has no field '%s'", k);
}

static int Ctx_NewIndex(lua_State *L)
{
    ScreenCtxUd *ud = CheckScreenCtx(L, 1);
    const char *k = luaL_checkstring(L, 2);
    if (strcmp(k, "state") == 0) {
        if (!HostValid(ud)) {
            return 0;
        }
        LuaScreenHost *h = ud->host;
        if (h->stateRef != LUA_NOREF) {
            luaL_unref(L, LUA_REGISTRYINDEX, h->stateRef);
            h->stateRef = LUA_NOREF;
        }
        if (!lua_isnil(L, 3)) {
            lua_pushvalue(L, 3);
            h->stateRef = luaL_ref(L, LUA_REGISTRYINDEX);
        }
        return 0;
    }
    return luaL_error(L, "sa3.ScreenCtx field '%s' is read-only or unknown", k);
}

/* ============================== Task Host ============================== */

static void Task_LuaScreenHost(void)
{
    LuaScreenHost *h = TASK_DATA(gCurTask);
    lua_State *L = ModLua_State();
    if (h == NULL || h->closing || L == NULL || !SCREEN_OK(h->screenIdx)
        || SCREEN_AT(h->screenIdx)->gen != h->screenGen || SCREEN_AT(h->screenIdx)->disabled) {
        TaskDestroy(gCurTask);
        return;
    }
    if (h->activeSlot >= 0 && h->activeSlot < MAX_ACTIVE_SCREENS) {
        sScreenSpriteCaches[h->activeSlot].frameCounter++;
    }
    LuaScreenDef *s = SCREEN_AT(h->screenIdx);
    if (s->updateRef != LUA_NOREF) {
        lua_rawgeti(L, LUA_REGISTRYINDEX, s->updateRef);
        PushScreenCtx(L, h);
        ModLua_PCall(s->ownerMod, 1, 0, "screen update");
    }
}

static void TaskDestructor_LuaScreenHost(struct Task *t)
{
    LuaScreenHost *h = TASK_DATA(t);
    lua_State *L = ModLua_State();
    if (h == NULL) {
        return;
    }
    if (L != NULL && SCREEN_OK(h->screenIdx) && SCREEN_AT(h->screenIdx)->gen == h->screenGen) {
        if (h->activeSlot >= 0 && h->activeSlot < MAX_ACTIVE_SCREENS) {
        sScreenSpriteCaches[h->activeSlot].frameCounter++;
    }
    LuaScreenDef *s = SCREEN_AT(h->screenIdx);
        if (s->destroyRef != LUA_NOREF) {
            lua_rawgeti(L, LUA_REGISTRYINDEX, s->destroyRef);
            PushScreenCtx(L, h);
            ModLua_PCall(s->ownerMod, 1, 0, "screen destroy");
        }
    }
    h->closing = TRUE;
    if (h->activeSlot >= 0 && h->activeSlot < MAX_ACTIVE_SCREENS && sActiveScreens[h->activeSlot] == h) {
        sActiveScreens[h->activeSlot] = NULL;
        memset(&sScreenSpriteCaches[h->activeSlot], 0, sizeof(sScreenSpriteCaches[h->activeSlot]));
    }
    if (L != NULL) {
        if (h->stateRef != LUA_NOREF) {
            luaL_unref(L, LUA_REGISTRYINDEX, h->stateRef);
            h->stateRef = LUA_NOREF;
        }
        if (h->paramsRef != LUA_NOREF) {
            luaL_unref(L, LUA_REGISTRYINDEX, h->paramsRef);
            h->paramsRef = LUA_NOREF;
        }
    }
}

/* ============================== Public C API ============================== */

bool32 ModLuaScreens_Has(const char *id)
{
    int idx = FindScreen(id);
    return idx >= 0 && !SCREEN_AT(idx)->disabled && !Content_IsDisabled(&gContentScreens, id);
}

bool32 ModLuaScreens_IsModOverridden(const char *id)
{
    int idx = FindScreen(id);
    if (idx < 0) {
        return FALSE;
    }
    LuaScreenDef *s = SCREEN_AT(idx);
    if (s->disabled || Content_IsDisabled(&gContentScreens, id)) {
        return FALSE;
    }
    if (s->ownerMod >= 0 || s->modModified) {
        return TRUE;
    }
    return (Content_AddedBy(&gContentScreens, id) > 0 || Content_ReplacedBy(&gContentScreens, id) > 0) ? TRUE : FALSE;
}

struct Task *ModLuaScreens_Open(const char *id, int paramsRef, u16 priority, void *hostData)
{
    lua_State *L = ModLua_State();
    int idx = FindScreen(id);
    int slot = -1;
    if (L == NULL || idx < 0 || SCREEN_AT(idx)->disabled || Content_IsDisabled(&gContentScreens, id)) {
        if (L != NULL && paramsRef != LUA_NOREF) {
            luaL_unref(L, LUA_REGISTRYINDEX, paramsRef);
        }
        return NULL;
    }
    for (int i = 0; i < MAX_ACTIVE_SCREENS; i++) {
        if (sActiveScreens[i] == NULL) {
            slot = i;
            break;
        }
    }
    if (slot < 0) {
        if (paramsRef != LUA_NOREF) {
            luaL_unref(L, LUA_REGISTRYINDEX, paramsRef);
        }
        return NULL;
    }
    u8 taskFlags = (strcmp(id, "pause") == 0 || (gFlags & FLAGS_PAUSE_GAME) != 0) ? TASK_x0004 : 0U;
    struct Task *t = TaskCreate(Task_LuaScreenHost, sizeof(LuaScreenHost), priority ? priority : 0x1000U, taskFlags,
                                TaskDestructor_LuaScreenHost);
    if (t == NULL) {
        if (paramsRef != LUA_NOREF) {
            luaL_unref(L, LUA_REGISTRYINDEX, paramsRef);
        }
        return NULL;
    }
    LuaScreenHost *h = TASK_DATA(t);
    memset(h, 0, sizeof(*h));
    h->screenIdx = idx;
    h->screenGen = SCREEN_AT(idx)->gen;
    lua_newtable(L);
    h->stateRef = luaL_ref(L, LUA_REGISTRYINDEX);
    h->paramsRef = paramsRef;
    h->hostData = hostData;
    h->task = t;
    h->activeSlot = slot;
    h->closing = FALSE;
    sActiveScreens[slot] = h;
    memset(&sScreenSpriteCaches[slot], 0, sizeof(sScreenSpriteCaches[slot]));
    sScreenSpriteCaches[slot].frameCounter = 1;

    LuaScreenDef *s = SCREEN_AT(idx);
    if (s->initRef != LUA_NOREF) {
        lua_rawgeti(L, LUA_REGISTRYINDEX, s->initRef);
        PushScreenCtx(L, h);
        if (h->paramsRef != LUA_NOREF) {
            lua_rawgeti(L, LUA_REGISTRYINDEX, h->paramsRef);
        } else {
            lua_newtable(L);
        }
        ModLua_PCall(s->ownerMod, 2, 0, "screen init");
    }
    return t;
}

struct Task *ModLuaScreens_OpenSimple(const char *id, const char *modeName, int modeInt, u16 priority, void *hostData)
{
    lua_State *L = ModLua_State();
    int paramsRef = LUA_NOREF;
    if (L != NULL) {
        lua_createtable(L, 0, 2);
        if (modeName != NULL) {
            lua_pushstring(L, modeName);
            lua_setfield(L, -2, "mode");
        }
        lua_pushinteger(L, modeInt);
        lua_setfield(L, -2, "mode_id");
        paramsRef = luaL_ref(L, LUA_REGISTRYINDEX);
    }
    return ModLuaScreens_Open(id, paramsRef, priority, hostData);
}

void ModLuaScreens_CloseTask(struct Task *t)
{
    if (t == NULL) {
        return;
    }
    LuaScreenHost *h = TASK_DATA(t);
    if (h != NULL) {
        h->closing = TRUE;
    }
    TaskDestroy(t);
}

void ModLuaScreens_Close(const char *id)
{
    if (id == NULL) {
        return;
    }
    for (int i = 0; i < MAX_ACTIVE_SCREENS; i++) {
        LuaScreenHost *h = sActiveScreens[i];
        if (h != NULL && SCREEN_OK(h->screenIdx) && strcmp(SCREEN_AT(h->screenIdx)->id, id) == 0) {
            ModLuaScreens_CloseTask(h->task);
        }
    }
}

bool32 ModLuaScreens_IsOpen(const char *id)
{
    if (id == NULL) {
        return FALSE;
    }
    for (int i = 0; i < MAX_ACTIVE_SCREENS; i++) {
        LuaScreenHost *h = sActiveScreens[i];
        if (h != NULL && !h->closing && SCREEN_OK(h->screenIdx) && strcmp(SCREEN_AT(h->screenIdx)->id, id) == 0) {
            return TRUE;
        }
    }
    return FALSE;
}

void *ModLuaScreens_GetHostData(struct Task *t)
{
    if (t == NULL) {
        return NULL;
    }
    LuaScreenHost *h = TASK_DATA(t);
    return h ? h->hostData : NULL;
}

void ModLuaScreens_DrawAll(u16 *fb, int w, int h, bool *ioHas)
{
    lua_State *L = ModLua_State();
    if (L == NULL || fb == NULL || w <= 0 || h <= 0) {
        return;
    }
    bool32 pushedCanvas = FALSE;
    int canvasIdx = 0;
    for (int i = 0; i < MAX_ACTIVE_SCREENS; i++) {
        LuaScreenHost *host = sActiveScreens[i];
        if (host == NULL || host->closing || !SCREEN_OK(host->screenIdx) || SCREEN_AT(host->screenIdx)->gen != host->screenGen) {
            continue;
        }
        LuaScreenDef *s = SCREEN_AT(host->screenIdx);
        if (s->drawRef == LUA_NOREF) {
            continue;
        }
        if (host->activeSlot >= 0 && host->activeSlot < MAX_ACTIVE_SCREENS) {
            sScreenSpriteCaches[host->activeSlot].frameCounter++;
        }
        if (!pushedCanvas) {
            if (ioHas != NULL && !*ioHas) {
                memset(fb, 0, (size_t)w * (size_t)h * sizeof(u16));
            }
            ModLuaApi_PushHud(L, fb, w, h);
            canvasIdx = lua_gettop(L);
            pushedCanvas = TRUE;
        }
        lua_rawgeti(L, LUA_REGISTRYINDEX, s->drawRef);
        PushScreenCtx(L, host);
        lua_pushvalue(L, canvasIdx);
        ModLua_PCall(s->ownerMod, 2, 0, "screen draw");
        if (ioHas != NULL) {
            *ioHas = true;
        }
    }
    if (pushedCanvas) {
        lua_pop(L, 1);
        ModLuaApi_EndHudScope();
    }
}

void ModLuaScreens_Reset(void)
{
    memset(sActiveScreens, 0, sizeof(sActiveScreens));
    memset(sScreenSpriteCaches, 0, sizeof(sScreenSpriteCaches));
    EnsureScreens();
    GrowList_Clear(&sScreens);
    NameIndex_Clear(&sScreenIndex);
    ModLuaScreens3f_Reset();
}

/* ============================== Lua Bindings ============================== */

static int Screens_OpenL(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.screens.open");
    const char *id = luaL_checkstring(L, 1);
    int paramsRef = LUA_NOREF;
    if (lua_istable(L, 2)) {
        lua_pushvalue(L, 2);
        paramsRef = luaL_ref(L, LUA_REGISTRYINDEX);
    }
    u16 prio = (u16)luaL_optinteger(L, 3, 0x1000);
    struct Task *t = ModLuaScreens_Open(id, paramsRef, prio, NULL);
    lua_pushboolean(L, t != NULL ? 1 : 0);
    return 1;
}

static int Screens_CloseL(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.screens.close");
    ModLuaScreens_Close(luaL_checkstring(L, 1));
    return 0;
}

static int Screens_IsOpenL(lua_State *L)
{
    lua_pushboolean(L, ModLuaScreens_IsOpen(luaL_checkstring(L, 1)) ? 1 : 0);
    return 1;
}

void ModLuaScreens_Install(lua_State *L)
{
    EnsureScreens();
    if (luaL_newmetatable(L, MT_SCREEN_CTX)) {
        static const luaL_Reg kCtxMethods[] = {
            { "close", Ctx_Close },
            { "viewport", Ctx_Viewport },
            { "set_win", Ctx_SetWin },
            { "stop_all_audio", Ctx_StopAllAudio },
            { "team_chars", Ctx_TeamChars },
            { "set_dispcnt", Ctx_SetDispCnt },
            { "get_dispcnt", Ctx_GetDispCnt },
            { "set_bgcnt", Ctx_SetBgCnt },
            { "bg_scroll", Ctx_BgScroll },
            { "bg_set_affine", Ctx_BgSetAffine },
            { "bg_set_affine_gba", Ctx_BgSetAffineGba },
            { "bg_load_tilemap", Ctx_BgLoadTilemap },
            { "bg_clear_tilemap", Ctx_BgClearTilemap },
            { "set_palette_row", Ctx_SetPaletteRow },
            { "set_bg_color", Ctx_SetBgColor },
            { "set_blend", Ctx_SetBlend },
            { "set_hblank_copy", Ctx_SetHBlankCopy },
            { "clear_hblank_copy", Ctx_ClearHBlankCopy },
            { "draw_bg_sprite", Ctx_DrawBgSprite },
            { "draw_gba_sprite", Ctx_DrawGbaSprite },
            { "confirm_team", Ctx_ConfirmTeam },
            { "__index", Ctx_Index },
            { "__newindex", Ctx_NewIndex },
            { NULL, NULL },
        };
        luaL_setfuncs(L, kCtxMethods, 0);
    }
    lua_pop(L, 1);

    /* stack top: sa3 table */
    static const luaL_Reg kScreens[] = {
        { "open", Screens_OpenL },
        { "close", Screens_CloseL },
        { "is_open", Screens_IsOpenL },
        { NULL, NULL },
    };
    luaL_newlib(L, kScreens);
    Content_InstallVerbs(L, -1, &gContentScreens);
    lua_setfield(L, -2, "screens");

    /* Step 3F HUD/Results helpers on sa3.stage / sa3.ui (stack top is still `sa3`). */
    ModLuaScreens3f_Install(L);
    /* Options & Record screens bridge helpers on sa3.ui (stack top is still `sa3`). */
    ModLuaScreensOpts_Install(L);
}
