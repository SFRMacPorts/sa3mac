#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "global.h"
#include "core.h"
#include "sprite.h"
#include "stage_entry.h"
#include "constants/move_states.h"
#include "game/game_over.h"
#include "game/sa3/stage/stage.h"
#include "game/shared/entities_manager.h"
#include "game/shared/stage/camera.h"
#include "game/shared/stage/player.h"
#include "platform/shared/grow_list.h"
#include "platform/shared/mod_audio.h"
#include "platform/shared/mod_characters.h"
#include "platform/shared/mod_content.h"
#include "platform/shared/mod_cutscenes.h"
#include "platform/shared/mod_levels.h"
#include "platform/shared/mod_loader.h"
#include "platform/shared/mod_lua.h"
#include "platform/shared/mod_sprites.h"
#include "platform/shared/picture_store.h"
#include "platform/shared/sprite_store.h"
#include "platform/shared/tilemap_store.h"
#include "platform/shared/ui_draw.h"
#include "platform/shared/video_config.h"

#include "lauxlib.h"

/*
 * Cutscene Coroutine Sequencer & Registry (Phase 6A, plan/spec/game.md).
 * Strictly OS-agnostic C99 (Rule W7); zero GBA hardware caps (Rule 14).
 */

#define CUTSCENE_ID_MAX       96
#define CUTSCENE_FLAG_KEY_MAX 96
#define CUTSCENE_FLAG_VAL_MAX 256
#define CUTSCENE_SPEAKER_MAX  96
#define CUTSCENE_TEXT_MAX     2048
#define CUTSCENE_BG_LAYERS    4

#define MT_CUTSCENE_CTX   "sa3.CutsceneCtx"
#define MT_CUTSCENE_ACTOR "sa3.CutsceneActor"

typedef enum {
    CS_MODE_FULLSCREEN = 0,
    CS_MODE_IN_STAGE = 1,
} CutsceneMode;

typedef enum {
    CS_WAIT_NONE = 0,
    CS_WAIT_FRAMES,
    CS_WAIT_PRED,
    CS_WAIT_FADE,
    CS_WAIT_CAMERA_MOVE,
    CS_WAIT_CAMERA_ZOOM,
    CS_WAIT_CAMERA_SHAKE,
    CS_WAIT_ACTOR_MOVE,
    CS_WAIT_SAY,
    CS_WAIT_CHOICE,
} CutsceneWaitKind;

typedef enum {
    CS_PORTRAIT_NONE = 0,
    CS_PORTRAIT_PICTURE,
    CS_PORTRAIT_SPRITE,
} CutscenePortraitKind;

typedef struct {
    char id[CUTSCENE_ID_MAX];
    int ownerMod;
    u32 gen;
    int runRef;
    int onSkipRef;
    int onCompleteRef;
    bool8 defaultSkippable;
    bool8 used;
    bool8 disabled;
    bool8 modOverridden;
} CutsceneDef;

typedef struct {
    char key[CUTSCENE_FLAG_KEY_MAX];
    char val[CUTSCENE_FLAG_VAL_MAX];
    u8 valType; /* LUA_TSTRING, LUA_TBOOLEAN, LUA_TNUMBER, LUA_TNIL */
    bool8 used;
} CutsceneFlag;

typedef struct {
    bool8 active;
    bool8 isChar;
    int rosterId;
    int spriteIdx;
    u32 spriteGen;
    u32 actorGen;
    f32 x;
    f32 y;
    bool8 moving;
    f32 startX;
    f32 startY;
    f32 targetX;
    f32 targetY;
    int moveFrame;
    int moveDuration;
} CutsceneActor;

typedef struct {
    bool8 active;
    bool8 isPicture;
    u32 picId;
    s16 sx;
    s16 sy;
} CutsceneBgLayer;

typedef struct {
    int cutsceneIdx;
    u32 cutsceneGen;
    u32 runId;
    int ownerMod;
    CutsceneMode mode;
    struct TaskNode *task;

    /* Coroutine & Lua refs */
    int coRef;
    int optsRef;
    int overlayFnRef;
    int waitPredRef;

    /* Flow & skip */
    u32 frame;
    bool8 skipAllowed;
    bool8 skipped;
    bool8 finishing;
    bool8 destroyed;
    CutsceneWaitKind waitKind;
    int waitFrames;
    int waitActorIdx;
    u32 waitActorGen;

    /* In-stage restoration state */
    bool8 inputLocked;
    bool8 stagePaused;
    bool8 prevPlayerIgnored[MULTI_ROSTER_SIZE];
    u16 prevStageFlags;
    s16 prevShakeX;
    s16 prevShakeY;

    /* Fade overlay */
    bool8 fadeActive;
    bool8 fadeOut;
    u16 fadeColor; /* BGR555 */
    u8 fadeAlpha;  /* 0..255 */
    int fadeFrame;
    int fadeDuration;

    /* Camera move / zoom overlay / shake */
    bool8 camMoving;
    f32 camStartX;
    f32 camStartY;
    f32 camTargetX;
    f32 camTargetY;
    int camMoveFrame;
    int camMoveDuration;

    bool8 zoomMoving;
    f32 zoomStart;
    f32 zoomTarget;
    int zoomFrame;
    int zoomDuration;

    int shakeIntensity;
    int shakeFramesLeft;
    u32 shakeRng;

    /* Actors (growable list) */
    CutsceneActor *actors;
    int actorCount;
    int actorCap;
    u32 actorGenCounter;

    /* Backgrounds */
    CutsceneBgLayer bgLayers[CUTSCENE_BG_LAYERS];

    /* Dialogue (cs:say) */
    bool8 sayActive;
    bool8 sayTop;
    char saySpeaker[CUTSCENE_SPEAKER_MAX];
    char sayText[CUTSCENE_TEXT_MAX];
    int sayTextLen;
    int sayVisibleChars;
    int saySpeedNum;
    int saySpeedAcc;
    int sayAutoAdvance;
    u16 sayBgColor;
    u16 sayBorderColor;
    u16 sayTextColor;
    u16 saySpeakerColor;
    u8 sayAlpha;
    CutscenePortraitKind portraitKind;
    u32 portraitPicId;
    int portraitAnimId;
    int portraitVariant;

    /* Choice (cs:choice) */
    bool8 choiceActive;
    char **choiceLabels;
    int choiceCount;
    int choiceSelected;
    int choiceCancelIdx; /* 0 = disabled, 1..N = 1-based cancel return */
    int choiceDefaultIdx;

    /* Music handle started by cs:play_music */
    u32 musicHandle;
} LuaCutsceneState;

typedef struct {
    LuaCutsceneState *cs;
    u32 runId;
} CutsceneCtxUd;

typedef struct {
    LuaCutsceneState *cs;
    u32 runId;
    int actorIdx;
    u32 actorGen;
} CutsceneActorUd;

/* ============================== Static Registry State ============================== */

static GrowList sCutscenes;
static NameIndex sCutsceneIndex;
static bool8 sCutscenesReady = FALSE;
static u32 sCutsceneGenCounter = 1;
static u32 sCutsceneRunCounter = 1;

static GrowList sFlags;
static NameIndex sFlagIndex;
static bool8 sFlagsReady = FALSE;

static LuaCutsceneState *sActiveCutscene = NULL;
static f32 sCutsceneZoomScale = 1.0f;

#define CS_AT(i) GROW_LIST_AT(&sCutscenes, CutsceneDef, (i))
#define CS_OK(i) ((i) >= 0 && (u32)(i) < sCutscenes.count && CS_AT(i)->used)

#define FLAG_AT(i) GROW_LIST_AT(&sFlags, CutsceneFlag, (i))
#define FLAG_OK(i) ((i) >= 0 && (u32)(i) < sFlags.count && FLAG_AT(i)->used)

static const char *CutsceneNameOf(void *ud, u32 i)
{
    (void)ud;
    return (i < sCutscenes.count) ? CS_AT(i)->id : "";
}

static const char *FlagNameOf(void *ud, u32 i)
{
    (void)ud;
    return (i < sFlags.count) ? FLAG_AT(i)->key : "";
}

static void FreezeCutscenes(void) { GrowList_Freeze(&sCutscenes); }
static void UnfreezeCutscenes(void) { sCutscenes.frozen = FALSE; }

static void EnsureCutscenes(void)
{
    if (!sCutscenesReady) {
        sCutscenesReady = TRUE;
        GrowList_Init(&sCutscenes, sizeof(CutsceneDef), GROW_LIST_CEILING, "Lua cutscenes");
        NameIndex_Init(&sCutsceneIndex);
        ModLimits_RegisterFreeze(FreezeCutscenes, UnfreezeCutscenes);
    }
    if (!sFlagsReady) {
        sFlagsReady = TRUE;
        GrowList_Init(&sFlags, sizeof(CutsceneFlag), GROW_LIST_CEILING, "cutscene flags");
        NameIndex_Init(&sFlagIndex);
    }
}

static int FindCutscene(const char *id)
{
    if (id == NULL || id[0] == '\0') {
        return -1;
    }
    EnsureCutscenes();
    int idx = (int)NameIndex_Get(&sCutsceneIndex, id, CutsceneNameOf, NULL);
    return CS_OK(idx) ? idx : -1;
}

/* ============================== Flag Store ============================== */

static int FindFlag(const char *key)
{
    if (key == NULL || key[0] == '\0') {
        return -1;
    }
    EnsureCutscenes();
    int idx = (int)NameIndex_Get(&sFlagIndex, key, FlagNameOf, NULL);
    return FLAG_OK(idx) ? idx : -1;
}

static void SetFlagInternal(const char *key, const char *val, u8 valType)
{
    if (key == NULL || key[0] == '\0' || strlen(key) >= CUTSCENE_FLAG_KEY_MAX) {
        return;
    }
    EnsureCutscenes();
    int idx = FindFlag(key);
    if (idx < 0) {
        char why[128];
        if (GrowList_Add(&sFlags, why, sizeof(why)) == NULL) {
            return;
        }
        idx = (int)sFlags.count - 1;
        CutsceneFlag *f = FLAG_AT(idx);
        memset(f, 0, sizeof(*f));
        snprintf(f->key, sizeof(f->key), "%s", key);
        f->used = TRUE;
        NameIndex_Put(&sFlagIndex, f->key, (u32)idx, FlagNameOf, NULL);
    }
    CutsceneFlag *f = FLAG_AT(idx);
    f->valType = valType;
    if (val != NULL) {
        snprintf(f->val, sizeof(f->val), "%s", val);
    } else {
        f->val[0] = '\0';
    }
}

bool32 ModCutscenes_GetFlag(const char *key, char *outVal, size_t outSize)
{
    int idx = FindFlag(key);
    if (idx < 0 || FLAG_AT(idx)->valType == LUA_TNIL) {
        return FALSE;
    }
    if (outVal != NULL && outSize > 0) {
        snprintf(outVal, outSize, "%s", FLAG_AT(idx)->val);
    }
    return TRUE;
}

void ModCutscenes_SetFlag(const char *key, const char *val)
{
    if (val == NULL) {
        SetFlagInternal(key, "", LUA_TNIL);
    } else {
        SetFlagInternal(key, val, LUA_TSTRING);
    }
}

static void PushFlagLua(lua_State *L, const char *key)
{
    int idx = FindFlag(key);
    if (idx < 0 || FLAG_AT(idx)->valType == LUA_TNIL) {
        lua_pushnil(L);
        return;
    }
    const CutsceneFlag *f = FLAG_AT(idx);
    if (f->valType == LUA_TBOOLEAN) {
        lua_pushboolean(L, strcmp(f->val, "true") == 0 ? 1 : 0);
    } else if (f->valType == LUA_TNUMBER) {
        lua_pushnumber(L, (lua_Number)strtod(f->val, NULL));
    } else {
        lua_pushstring(L, f->val);
    }
}

static void SetFlagFromLua(lua_State *L, int keyIdx, int valIdx)
{
    const char *key = luaL_checkstring(L, keyIdx);
    int t = lua_type(L, valIdx);
    if (t == LUA_TNIL || t == LUA_TNONE) {
        SetFlagInternal(key, "", LUA_TNIL);
    } else if (t == LUA_TBOOLEAN) {
        SetFlagInternal(key, lua_toboolean(L, valIdx) ? "true" : "false", LUA_TBOOLEAN);
    } else if (t == LUA_TNUMBER) {
        char buf[64];
        snprintf(buf, sizeof(buf), "%.17g", (double)lua_tonumber(L, valIdx));
        SetFlagInternal(key, buf, LUA_TNUMBER);
    } else if (t == LUA_TSTRING) {
        SetFlagInternal(key, lua_tostring(L, valIdx), LUA_TSTRING);
    } else {
        luaL_error(L, "cutscene flag '%s': value must be nil, boolean, number, or string", key);
        return;
    }
    if (ModLua_HasHooks("cutscene_flag")) {
        const CutsceneFlag *f = (FindFlag(key) >= 0) ? FLAG_AT(FindFlag(key)) : NULL;
        ModLua_Fire("cutscene_flag", "ss", key, (f != NULL && f->valType != LUA_TNIL) ? f->val : "");
    }
}

/* ============================== Rule 13 Content Registry ============================== */

static void UnrefCutsceneDef(lua_State *L, CutsceneDef *def)
{
    if (L == NULL || def == NULL) {
        return;
    }
    if (def->runRef != LUA_NOREF) luaL_unref(L, LUA_REGISTRYINDEX, def->runRef);
    if (def->onSkipRef != LUA_NOREF) luaL_unref(L, LUA_REGISTRYINDEX, def->onSkipRef);
    if (def->onCompleteRef != LUA_NOREF) luaL_unref(L, LUA_REGISTRYINDEX, def->onCompleteRef);
    def->runRef = def->onSkipRef = def->onCompleteRef = LUA_NOREF;
}

static int RefOptionalFn(lua_State *L, int tblIdx, const char *field, char *err, size_t errSize, bool32 *ok)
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

static bool32 CutscenesApply(lua_State *L, const char *id, int defIdx, ContentMode mode, const char *file, char *err, size_t errSize)
{
    (void)mode;
    (void)file;
    if (!lua_istable(L, defIdx)) {
        snprintf(err, errSize, "a cutscene is a table { run = function(cs, opts) ... end, ... }");
        return FALSE;
    }
    if (strlen(id) >= CUTSCENE_ID_MAX) {
        snprintf(err, errSize, "a cutscene's id is at most %d characters", CUTSCENE_ID_MAX - 1);
        return FALSE;
    }
    lua_getfield(L, defIdx, "run");
    if (!lua_isfunction(L, -1)) {
        lua_pop(L, 1);
        snprintf(err, errSize, "run: a cutscene requires a run(cs, opts) function");
        return FALSE;
    }
    lua_pop(L, 1);

    bool8 skippable = TRUE;
    lua_getfield(L, defIdx, "skippable");
    if (!lua_isnil(L, -1)) {
        if (!lua_isboolean(L, -1)) {
            lua_pop(L, 1);
            snprintf(err, errSize, "skippable: must be a boolean");
            return FALSE;
        }
        skippable = lua_toboolean(L, -1) ? TRUE : FALSE;
    }
    lua_pop(L, 1);

    EnsureCutscenes();
    int idx = FindCutscene(id);
    CutsceneDef *def;
    if (idx < 0) {
        char why[160];
        if (GrowList_Add(&sCutscenes, why, sizeof(why)) == NULL) {
            snprintf(err, errSize, "'%s': %s", id, why);
            return FALSE;
        }
        idx = (int)sCutscenes.count - 1;
        def = CS_AT(idx);
        memset(def, 0, sizeof(*def));
        def->runRef = def->onSkipRef = def->onCompleteRef = LUA_NOREF;
        snprintf(def->id, sizeof(def->id), "%s", id);
        NameIndex_Put(&sCutsceneIndex, def->id, (u32)idx, CutsceneNameOf, NULL);
    } else {
        def = CS_AT(idx);
        UnrefCutsceneDef(L, def);
    }

    bool32 ok = TRUE;
    def->runRef = RefOptionalFn(L, defIdx, "run", err, errSize, &ok);
    def->onSkipRef = RefOptionalFn(L, defIdx, "on_skip", err, errSize, &ok);
    def->onCompleteRef = RefOptionalFn(L, defIdx, "on_complete", err, errSize, &ok);
    if (!ok) {
        UnrefCutsceneDef(L, def);
        return FALSE;
    }
    def->defaultSkippable = skippable;
    def->ownerMod = ModLua_CurrentMod();
    if (ModLua_CurrentMod() >= 0) {
        def->modOverridden = TRUE;
    }
    def->gen = ++sCutsceneGenCounter;
    def->used = TRUE;
    def->disabled = FALSE;
    return TRUE;
}

static void CutscenesDisable(const char *id)
{
    int idx = FindCutscene(id);
    if (idx >= 0) {
        CS_AT(idx)->disabled = TRUE;
    }
}

const ContentKind gContentCutscenes = {
    "cutscenes",
    "cutscene",
    CutscenesApply,
    CutscenesDisable,
    NULL,
    NULL,
    FALSE,
    FALSE,
    NULL,
};

/* ============================== Helpers ============================== */

static u16 ParseColorArg(lua_State *L, int idx, u16 defColor)
{
    if (lua_isnoneornil(L, idx)) {
        return defColor;
    }
    if (lua_isinteger(L, idx) || lua_isnumber(L, idx)) {
        return (u16)(lua_tointeger(L, idx) & 0x7FFFu);
    }
    if (lua_isstring(L, idx)) {
        const char *s = lua_tostring(L, idx);
        if (strcmp(s, "black") == 0) {
            return UI_DRAW_RGB(0, 0, 0);
        }
        if (strcmp(s, "white") == 0) {
            return UI_DRAW_RGB(255, 255, 255);
        }
        u32 rgba = 0;
        if (ModSprite_ParseColor(s, &rgba)) {
            u8 r = (u8)(rgba & 0xFFu);
            u8 g = (u8)((rgba >> 8) & 0xFFu);
            u8 b = (u8)((rgba >> 16) & 0xFFu);
            return UI_DRAW_RGB(r, g, b);
        }
    }
    if (lua_istable(L, idx)) {
        int r = 0, g = 0, b = 0;
        bool32 ok = FALSE;
        lua_rawgeti(L, idx, 1);
        if (lua_isnumber(L, -1)) {
            r = (int)llround(lua_tonumber(L, -1));
            lua_pop(L, 1);
            lua_rawgeti(L, idx, 2);
            g = lua_isnumber(L, -1) ? (int)llround(lua_tonumber(L, -1)) : 0;
            lua_pop(L, 1);
            lua_rawgeti(L, idx, 3);
            b = lua_isnumber(L, -1) ? (int)llround(lua_tonumber(L, -1)) : 0;
            lua_pop(L, 1);
            ok = TRUE;
        } else {
            lua_pop(L, 1);
            lua_getfield(L, idx, "r");
            if (lua_isnumber(L, -1)) {
                r = (int)llround(lua_tonumber(L, -1));
                lua_pop(L, 1);
                lua_getfield(L, idx, "g");
                g = lua_isnumber(L, -1) ? (int)llround(lua_tonumber(L, -1)) : 0;
                lua_pop(L, 1);
                lua_getfield(L, idx, "b");
                b = lua_isnumber(L, -1) ? (int)llround(lua_tonumber(L, -1)) : 0;
                lua_pop(L, 1);
                ok = TRUE;
            } else {
                lua_pop(L, 1);
            }
        }
        if (ok) {
            if (r < 0) {
                r = 0;
            } else if (r > 255) {
                r = 255;
            }
            if (g < 0) {
                g = 0;
            } else if (g > 255) {
                g = 255;
            }
            if (b < 0) {
                b = 0;
            } else if (b > 255) {
                b = 255;
            }
            return UI_DRAW_RGB((u8)r, (u8)g, (u8)b);
        }
    }
    return defColor;
}

static u32 LoadCutscenePicture(int ownerMod, const char *relPath)
{
    if (relPath == NULL || relPath[0] == '\0') {
        return PICTURE_NONE;
    }
    char reason[160];
    const char *modId = (ownerMod >= 0) ? ModLua_ModId(ownerMod) : NULL;
    if (modId != NULL && modId[0] != '\0') {
        size_t size = 0;
        u8 *data = ModLoader_ReadModFile(modId, relPath, &size);
        if (data != NULL) {
            u32 picId = Pictures_Decode(data, size, modId, reason, sizeof(reason));
            free(data);
            if (picId != PICTURE_NONE) {
                return picId;
            }
        }
    }
    return Pictures_Load(relPath, TRUE, (modId != NULL) ? modId : "", reason, sizeof(reason));
}

static bool32 CsValid(const CutsceneCtxUd *ud)
{
    return ud != NULL && ud->cs != NULL && sActiveCutscene == ud->cs && ud->cs->runId == ud->runId
           && !ud->cs->destroyed;
}

static LuaCutsceneState *CheckCs(lua_State *L, int idx)
{
    CutsceneCtxUd *ud = (CutsceneCtxUd *)luaL_checkudata(L, idx, MT_CUTSCENE_CTX);
    if (!CsValid(ud)) {
        luaL_error(L, "cutscene context is no longer active");
        return NULL;
    }
    return ud->cs;
}

static void PushCsCtx(lua_State *L, LuaCutsceneState *cs)
{
    CutsceneCtxUd *ud = (CutsceneCtxUd *)lua_newuserdatauv(L, sizeof(CutsceneCtxUd), 0);
    ud->cs = cs;
    ud->runId = cs ? cs->runId : 0;
    luaL_setmetatable(L, MT_CUTSCENE_CTX);
}

static CutsceneActor *GetValidActor(const CutsceneActorUd *ud)
{
    if (ud == NULL || ud->cs == NULL || sActiveCutscene != ud->cs || ud->cs->runId != ud->runId || ud->cs->destroyed) {
        return NULL;
    }
    if (ud->actorIdx < 0 || ud->actorIdx >= ud->cs->actorCount) {
        return NULL;
    }
    CutsceneActor *a = &ud->cs->actors[ud->actorIdx];
    if (!a->active || a->actorGen != ud->actorGen) {
        return NULL;
    }
    return a;
}

static void FreeChoices(LuaCutsceneState *cs)
{
    if (cs->choiceLabels != NULL) {
        for (int i = 0; i < cs->choiceCount; i++) {
            free(cs->choiceLabels[i]);
        }
        free(cs->choiceLabels);
        cs->choiceLabels = NULL;
    }
    cs->choiceCount = 0;
    cs->choiceActive = FALSE;
    cs->choiceSelected = 0;
    cs->choiceCancelIdx = 0;
    cs->choiceDefaultIdx = 1;
}

static void ApplyInStageInputLock(LuaCutsceneState *cs, bool32 lock)
{
    if (cs->mode != CS_MODE_IN_STAGE) {
        return;
    }
    if (lock && !cs->inputLocked) {
        for (int i = 0; i < MULTI_ROSTER_SIZE; i++) {
            cs->prevPlayerIgnored[i] = (gPlayers[i].moveState & MOVE_FLAG_IGNORE_INPUT) ? TRUE : FALSE;
            gPlayers[i].moveState |= MOVE_FLAG_IGNORE_INPUT;
        }
        cs->inputLocked = TRUE;
    } else if (!lock && cs->inputLocked) {
        for (int i = 0; i < MULTI_ROSTER_SIZE; i++) {
            if (!cs->prevPlayerIgnored[i]) {
                gPlayers[i].moveState &= ~MOVE_FLAG_IGNORE_INPUT;
            }
        }
        cs->inputLocked = FALSE;
    }
}

static void ApplyInStagePause(LuaCutsceneState *cs, bool32 pause)
{
    if (cs->mode != CS_MODE_IN_STAGE) {
        return;
    }
    if (pause && !cs->stagePaused) {
        cs->prevStageFlags = gStageData.stageStatusBits;
        gStageData.stageStatusBits |= 0x1u;
        cs->stagePaused = TRUE;
    } else if (!pause && cs->stagePaused) {
        if (!(cs->prevStageFlags & 0x1u)) {
            gStageData.stageStatusBits &= (u16)(~0x1u);
        }
        cs->stagePaused = FALSE;
    }
}

static void DestroyAllActors(LuaCutsceneState *cs)
{
    if (cs->actors == NULL) {
        return;
    }
    for (int i = 0; i < cs->actorCount; i++) {
        CutsceneActor *a = &cs->actors[i];
        if (a->active) {
            if (a->spriteIdx >= 0 && ModSprite_IsInstanceValid(a->spriteIdx, a->spriteGen)) {
                ModSprite_DestroyInstance(a->spriteIdx, a->spriteGen);
            }
            a->active = FALSE;
        }
    }
    free(cs->actors);
    cs->actors = NULL;
    cs->actorCount = 0;
    cs->actorCap = 0;
}

/* GBA hardware cutscene bridge (mod_cutscenes_gba.c). */
extern void ModCutscenesGba_InstallMethods(lua_State *L);
extern void ModCutscenesGba_Cleanup(void);

static void CleanupCutsceneResources(LuaCutsceneState *cs)
{
    if (cs == NULL || cs->destroyed) {
        return;
    }
    cs->destroyed = TRUE;

    DestroyAllActors(cs);
    FreeChoices(cs);
    ModCutscenesGba_Cleanup();

    if (cs->mode == CS_MODE_IN_STAGE) {
        ApplyInStageInputLock(cs, FALSE);
        ApplyInStagePause(cs, FALSE);
        gCameraState.rumbleOffsetX = cs->prevShakeX;
        gCameraState.shakeOffsetY = cs->prevShakeY;
    } else {
        gBlendRegs.ctrlBits = 0;
        gBlendRegs.fadeAmount = 0;
    }

    sCutsceneZoomScale = 1.0f;
    cs->fadeActive = FALSE;
    cs->sayActive = FALSE;

    lua_State *L = ModLua_State();
    if (L != NULL) {
        if (cs->coRef != LUA_NOREF) luaL_unref(L, LUA_REGISTRYINDEX, cs->coRef);
        if (cs->optsRef != LUA_NOREF) luaL_unref(L, LUA_REGISTRYINDEX, cs->optsRef);
        if (cs->overlayFnRef != LUA_NOREF) luaL_unref(L, LUA_REGISTRYINDEX, cs->overlayFnRef);
        if (cs->waitPredRef != LUA_NOREF) luaL_unref(L, LUA_REGISTRYINDEX, cs->waitPredRef);
    }
    cs->coRef = cs->optsRef = cs->overlayFnRef = cs->waitPredRef = LUA_NOREF;

    if (sActiveCutscene == cs) {
        ModCutscenesGba_Cleanup();
    sActiveCutscene = NULL;
    }
}

/* Forward declaration for FinishCutscene */
static void FinishCutscene(LuaCutsceneState *cs, bool32 skipped);

/* ============================== Actor Methods ============================== */

static int Actor_SetPos(lua_State *L)
{
    CutsceneActorUd *ud = (CutsceneActorUd *)luaL_checkudata(L, 1, MT_CUTSCENE_ACTOR);
    CutsceneActor *a = GetValidActor(ud);
    if (a == NULL) {
        return luaL_error(L, "actor:set_pos: actor is no longer valid");
    }
    a->x = (f32)luaL_checknumber(L, 2);
    a->y = (f32)luaL_checknumber(L, 3);
    a->moving = FALSE;
    ModSpriteInstanceState st;
    if (ModSprite_GetInstanceState(a->spriteIdx, a->spriteGen, &st)) {
        st.x = a->x;
        st.y = a->y;
        char err[128];
        ModSprite_SetInstanceState(a->spriteIdx, a->spriteGen, &st, err, sizeof(err));
    }
    return 0;
}

static int Actor_GetPos(lua_State *L)
{
    CutsceneActorUd *ud = (CutsceneActorUd *)luaL_checkudata(L, 1, MT_CUTSCENE_ACTOR);
    CutsceneActor *a = GetValidActor(ud);
    if (a == NULL) {
        lua_pushnil(L);
        lua_pushnil(L);
        return 2;
    }
    lua_pushnumber(L, (lua_Number)a->x);
    lua_pushnumber(L, (lua_Number)a->y);
    return 2;
}

static int Actor_MoveTo(lua_State *L)
{
    CutsceneActorUd *ud = (CutsceneActorUd *)luaL_checkudata(L, 1, MT_CUTSCENE_ACTOR);
    CutsceneActor *a = GetValidActor(ud);
    if (a == NULL) {
        return luaL_error(L, "actor:move_to: actor is no longer valid");
    }
    f32 tx = (f32)luaL_checknumber(L, 2);
    f32 ty = (f32)luaL_checknumber(L, 3);
    int frames = (int)luaL_optinteger(L, 4, 0);
    bool32 wait = lua_isnoneornil(L, 5) ? TRUE : (lua_toboolean(L, 5) ? TRUE : FALSE);

    if (frames <= 0) {
        a->x = tx;
        a->y = ty;
        a->moving = FALSE;
        ModSpriteInstanceState st;
        if (ModSprite_GetInstanceState(a->spriteIdx, a->spriteGen, &st)) {
            st.x = a->x;
            st.y = a->y;
            char err[128];
            ModSprite_SetInstanceState(a->spriteIdx, a->spriteGen, &st, err, sizeof(err));
        }
        return 0;
    }

    a->moving = TRUE;
    a->startX = a->x;
    a->startY = a->y;
    a->targetX = tx;
    a->targetY = ty;
    a->moveFrame = 0;
    a->moveDuration = frames;

    if (wait && lua_isyieldable(L)) {
        ud->cs->waitKind = CS_WAIT_ACTOR_MOVE;
        ud->cs->waitActorIdx = ud->actorIdx;
        ud->cs->waitActorGen = ud->actorGen;
        return lua_yield(L, 0);
    }
    return 0;
}

static int Actor_SetAnim(lua_State *L)
{
    CutsceneActorUd *ud = (CutsceneActorUd *)luaL_checkudata(L, 1, MT_CUTSCENE_ACTOR);
    CutsceneActor *a = GetValidActor(ud);
    if (a == NULL) {
        return luaL_error(L, "actor:set_anim: actor is no longer valid");
    }
    int animId = -1;
    u16 variant = 0;

    if (a->isChar) {
        /* Character actor: name is a character animation slot (Rule 12 item 3),
         * with optional 2nd arg naming the fallback format slot. */
        const char *slotName = luaL_checkstring(L, 2);
        const char *fallbackSlot = luaL_optstring(L, 3, NULL);
        int slot = ModChar_FindSlot(slotName);
        s16 resolvedAnim = -1;
        u16 resolvedVar = 0;
        bool32 found = (slot >= 0) ? ModChar_SlotAnim(a->rosterId, slot, &resolvedAnim, &resolvedVar) : FALSE;
        if (!found && fallbackSlot != NULL && fallbackSlot[0] != '\0') {
            int fbSlot = ModChar_FindSlot(fallbackSlot);
            if (fbSlot >= 0) {
                found = ModChar_SlotAnim(a->rosterId, fbSlot, &resolvedAnim, &resolvedVar);
            }
        }
        if (!found || resolvedAnim < 0) {
            return luaL_error(L, "actor:set_anim: character has no slot '%s'%s%s", slotName,
                              fallbackSlot ? " or fallback " : "", fallbackSlot ? fallbackSlot : "");
        }
        animId = (int)resolvedAnim;
        variant = resolvedVar;
    } else {
        if (lua_isinteger(L, 2)) {
            animId = (int)lua_tointeger(L, 2);
        } else {
            const char *animName = luaL_checkstring(L, 2);
            animId = SpriteStore_FindAnim(animName);
            if (animId < 0) {
                return luaL_error(L, "actor:set_anim: unknown sprite animation '%s'", animName);
            }
        }
        variant = (u16)luaL_optinteger(L, 3, 0);
    }

    ModSpriteInstanceState st;
    if (ModSprite_GetInstanceState(a->spriteIdx, a->spriteGen, &st)) {
        st.anim = (u16)animId;
        st.variant = (u8)variant;
        char err[128];
        if (!ModSprite_SetInstanceState(a->spriteIdx, a->spriteGen, &st, err, sizeof(err))) {
            return luaL_error(L, "actor:set_anim: %s", err);
        }
        ModSprite_ResetInstanceAnim(a->spriteIdx, a->spriteGen);
    }
    return 0;
}

static int Actor_SetFlip(lua_State *L)
{
    CutsceneActorUd *ud = (CutsceneActorUd *)luaL_checkudata(L, 1, MT_CUTSCENE_ACTOR);
    CutsceneActor *a = GetValidActor(ud);
    if (a == NULL) {
        return luaL_error(L, "actor:set_flip: actor is no longer valid");
    }
    bool8 flipH = lua_toboolean(L, 2) ? TRUE : FALSE;
    bool8 flipV = lua_toboolean(L, 3) ? TRUE : FALSE;
    ModSpriteInstanceState st;
    if (ModSprite_GetInstanceState(a->spriteIdx, a->spriteGen, &st)) {
        st.flipH = flipH;
        st.flipV = flipV;
        char err[128];
        ModSprite_SetInstanceState(a->spriteIdx, a->spriteGen, &st, err, sizeof(err));
    }
    return 0;
}

static int Actor_SetVisible(lua_State *L)
{
    CutsceneActorUd *ud = (CutsceneActorUd *)luaL_checkudata(L, 1, MT_CUTSCENE_ACTOR);
    CutsceneActor *a = GetValidActor(ud);
    if (a == NULL) {
        return luaL_error(L, "actor:set_visible: actor is no longer valid");
    }
    ModSpriteInstanceState st;
    if (ModSprite_GetInstanceState(a->spriteIdx, a->spriteGen, &st)) {
        st.visible = lua_toboolean(L, 2) ? TRUE : FALSE;
        char err[128];
        ModSprite_SetInstanceState(a->spriteIdx, a->spriteGen, &st, err, sizeof(err));
    }
    return 0;
}

static int Actor_Destroy(lua_State *L)
{
    CutsceneActorUd *ud = (CutsceneActorUd *)luaL_checkudata(L, 1, MT_CUTSCENE_ACTOR);
    CutsceneActor *a = GetValidActor(ud);
    if (a != NULL) {
        if (a->spriteIdx >= 0 && ModSprite_IsInstanceValid(a->spriteIdx, a->spriteGen)) {
            ModSprite_DestroyInstance(a->spriteIdx, a->spriteGen);
        }
        a->active = FALSE;
        a->moving = FALSE;
    }
    return 0;
}

/* ============================== cs:* Coroutine API ============================== */

static int Cs_Wait(lua_State *L)
{
    LuaCutsceneState *cs = CheckCs(L, 1);
    int frames = (int)luaL_optinteger(L, 2, 1);
    if (frames <= 0) {
        return 0;
    }
    if (!lua_isyieldable(L)) {
        return luaL_error(L, "cs:wait can only be called inside a cutscene coroutine");
    }
    cs->waitKind = CS_WAIT_FRAMES;
    cs->waitFrames = frames;
    return lua_yield(L, 0);
}

static int Cs_WaitUntil(lua_State *L)
{
    LuaCutsceneState *cs = CheckCs(L, 1);
    luaL_checktype(L, 2, LUA_TFUNCTION);
    if (!lua_isyieldable(L)) {
        return luaL_error(L, "cs:wait_until can only be called inside a cutscene coroutine");
    }
    if (cs->waitPredRef != LUA_NOREF) {
        luaL_unref(L, LUA_REGISTRYINDEX, cs->waitPredRef);
    }
    lua_pushvalue(L, 2);
    cs->waitPredRef = luaL_ref(L, LUA_REGISTRYINDEX);
    cs->waitKind = CS_WAIT_PRED;
    return lua_yield(L, 0);
}

static int Cs_SkipAllowed(lua_State *L)
{
    LuaCutsceneState *cs = CheckCs(L, 1);
    cs->skipAllowed = lua_toboolean(L, 2) ? TRUE : FALSE;
    return 0;
}

static int Cs_IsSkipAllowed(lua_State *L)
{
    LuaCutsceneState *cs = CheckCs(L, 1);
    lua_pushboolean(L, cs->skipAllowed ? 1 : 0);
    return 1;
}

static int Cs_WasSkipped(lua_State *L)
{
    LuaCutsceneState *cs = CheckCs(L, 1);
    lua_pushboolean(L, cs->skipped ? 1 : 0);
    return 1;
}

static int Cs_LockInput(lua_State *L)
{
    LuaCutsceneState *cs = CheckCs(L, 1);
    ApplyInStageInputLock(cs, lua_toboolean(L, 2) ? TRUE : FALSE);
    return 0;
}

static int Cs_PauseStage(lua_State *L)
{
    LuaCutsceneState *cs = CheckCs(L, 1);
    ApplyInStagePause(cs, lua_toboolean(L, 2) ? TRUE : FALSE);
    return 0;
}

static int Cs_FadeCommon(lua_State *L, bool32 fadeOut)
{
    LuaCutsceneState *cs = CheckCs(L, 1);
    int frames = (int)luaL_optinteger(L, 2, 16);
    u16 color = ParseColorArg(L, 3, UI_DRAW_RGB(0, 0, 0));

    cs->fadeColor = color;
    cs->fadeOut = fadeOut ? TRUE : FALSE;
    if (frames <= 0) {
        cs->fadeActive = fadeOut ? TRUE : FALSE;
        cs->fadeAlpha = fadeOut ? 255 : 0;
        cs->fadeFrame = 0;
        cs->fadeDuration = 0;
        return 0;
    }
    if (!lua_isyieldable(L)) {
        return luaL_error(L, "cs:fade_%s can only be called inside a cutscene coroutine", fadeOut ? "out" : "in");
    }
    cs->fadeActive = TRUE;
    cs->fadeAlpha = fadeOut ? 0 : 255;
    cs->fadeFrame = 0;
    cs->fadeDuration = frames;
    cs->waitKind = CS_WAIT_FADE;
    return lua_yield(L, 0);
}

static int Cs_FadeIn(lua_State *L) { return Cs_FadeCommon(L, FALSE); }
static int Cs_FadeOut(lua_State *L) { return Cs_FadeCommon(L, TRUE); }

static int Cs_CameraMove(lua_State *L)
{
    LuaCutsceneState *cs = CheckCs(L, 1);
    f32 tx = (f32)luaL_checknumber(L, 2);
    f32 ty = (f32)luaL_checknumber(L, 3);
    int frames = (int)luaL_optinteger(L, 4, 0);
    bool32 wait = lua_isnoneornil(L, 5) ? TRUE : (lua_toboolean(L, 5) ? TRUE : FALSE);

    if (frames <= 0) {
        gCameraState.x = (s32)tx;
        gCameraState.y = (s32)ty;
        cs->camMoving = FALSE;
        return 0;
    }
    cs->camMoving = TRUE;
    cs->camStartX = (f32)gCameraState.x;
    cs->camStartY = (f32)gCameraState.y;
    cs->camTargetX = tx;
    cs->camTargetY = ty;
    cs->camMoveFrame = 0;
    cs->camMoveDuration = frames;

    if (wait && lua_isyieldable(L)) {
        cs->waitKind = CS_WAIT_CAMERA_MOVE;
        return lua_yield(L, 0);
    }
    return 0;
}

static int Cs_CameraZoom(lua_State *L)
{
    LuaCutsceneState *cs = CheckCs(L, 1);
    f32 target = (f32)luaL_checknumber(L, 2);
    int frames = (int)luaL_optinteger(L, 3, 0);
    bool32 wait = lua_isnoneornil(L, 4) ? TRUE : (lua_toboolean(L, 4) ? TRUE : FALSE);

    if (target < 0.25f) target = 0.25f;
    if (target > 4.0f) target = 4.0f;

    /* Cutscene overlay zoom scale only — NEVER writes gCameraZoomTarget (Rule W12). */
    if (frames <= 0) {
        sCutsceneZoomScale = target;
        cs->zoomMoving = FALSE;
        return 0;
    }
    cs->zoomMoving = TRUE;
    cs->zoomStart = sCutsceneZoomScale;
    cs->zoomTarget = target;
    cs->zoomFrame = 0;
    cs->zoomDuration = frames;

    if (wait && lua_isyieldable(L)) {
        cs->waitKind = CS_WAIT_CAMERA_ZOOM;
        return lua_yield(L, 0);
    }
    return 0;
}

static int Cs_CameraShake(lua_State *L)
{
    LuaCutsceneState *cs = CheckCs(L, 1);
    int intensity = (int)luaL_checkinteger(L, 2);
    int frames = (int)luaL_optinteger(L, 3, 15);
    bool32 wait = lua_isnoneornil(L, 4) ? TRUE : (lua_toboolean(L, 4) ? TRUE : FALSE);

    if (intensity < 0) intensity = 0;
    if (intensity > 32) intensity = 32;
    if (frames <= 0 || intensity == 0) {
        cs->shakeIntensity = 0;
        cs->shakeFramesLeft = 0;
        gCameraState.rumbleOffsetX = 0;
        gCameraState.shakeOffsetY = 0;
        return 0;
    }
    cs->shakeIntensity = intensity;
    cs->shakeFramesLeft = frames;
    if (cs->shakeRng == 0) {
        cs->shakeRng = 0x5A3C1234u ^ (cs->frame + 1u);
    }
    if (wait && lua_isyieldable(L)) {
        cs->waitKind = CS_WAIT_CAMERA_SHAKE;
        return lua_yield(L, 0);
    }
    return 0;
}

static int Cs_SpawnActor(lua_State *L)
{
    LuaCutsceneState *cs = CheckCs(L, 1);
    f32 x = (f32)luaL_checknumber(L, 3);
    f32 y = (f32)luaL_checknumber(L, 4);

    bool8 isChar = FALSE;
    int rosterId = -1;
    int animId = -1;
    u16 variant = 0;

    if (lua_isinteger(L, 2)) {
        animId = (int)lua_tointeger(L, 2);
    } else {
        const char *name = luaL_checkstring(L, 2);
        rosterId = ModChar_Find(name);
        if (rosterId >= 0) {
            isChar = TRUE;
            s16 cAnim = -1;
            u16 cVar = 0;
            if (!ModChar_SlotAnim(rosterId, MOD_SLOT_IDLE, &cAnim, &cVar) || cAnim < 0) {
                return luaL_error(L, "cs:spawn_actor: character '%s' has no idle animation slot", name);
            }
            animId = (int)cAnim;
            variant = cVar;
        } else {
            animId = SpriteStore_FindAnim(name);
            if (animId < 0) {
                return luaL_error(L, "cs:spawn_actor: unknown character or sprite '%s'", name);
            }
        }
    }

    u32 spriteGen = 0;
    char err[160];
    int spriteIdx = ModSprite_SpawnInstance(animId, cs->ownerMod, &spriteGen, err, sizeof(err));
    if (spriteIdx < 0) {
        return luaL_error(L, "cs:spawn_actor: %s", err);
    }

    bool8 worldSpace = (cs->mode == CS_MODE_IN_STAGE) ? TRUE : FALSE;
    if (lua_istable(L, 5)) {
        lua_getfield(L, 5, "world_space");
        if (!lua_isnil(L, -1)) {
            worldSpace = lua_toboolean(L, -1) ? TRUE : FALSE;
        }
        lua_pop(L, 1);
    }

    ModSpriteInstanceState st;
    if (ModSprite_GetInstanceState(spriteIdx, spriteGen, &st)) {
        st.x = x;
        st.y = y;
        st.variant = (u8)variant;
        st.worldSpace = worldSpace;
        st.visible = TRUE;
        ModSprite_SetInstanceState(spriteIdx, spriteGen, &st, err, sizeof(err));
        ModSprite_ResetInstanceAnim(spriteIdx, spriteGen);
    }

    if (cs->actorCount >= cs->actorCap) {
        int newCap = (cs->actorCap == 0) ? 8 : (cs->actorCap * 2);
        CutsceneActor *grown = (CutsceneActor *)realloc(cs->actors, (size_t)newCap * sizeof(CutsceneActor));
        if (grown == NULL) {
            ModSprite_DestroyInstance(spriteIdx, spriteGen);
            return luaL_error(L, "cs:spawn_actor: out of memory");
        }
        cs->actors = grown;
        cs->actorCap = newCap;
    }

    int idx = cs->actorCount++;
    CutsceneActor *a = &cs->actors[idx];
    memset(a, 0, sizeof(*a));
    a->active = TRUE;
    a->isChar = isChar;
    a->rosterId = rosterId;
    a->spriteIdx = spriteIdx;
    a->spriteGen = spriteGen;
    a->actorGen = ++cs->actorGenCounter;
    a->x = x;
    a->y = y;

    CutsceneActorUd *ud = (CutsceneActorUd *)lua_newuserdatauv(L, sizeof(CutsceneActorUd), 0);
    ud->cs = cs;
    ud->runId = cs->runId;
    ud->actorIdx = idx;
    ud->actorGen = a->actorGen;
    luaL_setmetatable(L, MT_CUTSCENE_ACTOR);
    return 1;
}

static int Cs_SetBg(lua_State *L)
{
    LuaCutsceneState *cs = CheckCs(L, 1);
    int layer = (int)luaL_optinteger(L, 3, 0);
    s16 sx = (s16)luaL_optinteger(L, 4, 0);
    s16 sy = (s16)luaL_optinteger(L, 5, 0);
    if (layer < 0 || layer >= CUTSCENE_BG_LAYERS) {
        return luaL_error(L, "cs:set_bg: layer must be 0..3");
    }

    CutsceneBgLayer *bl = &cs->bgLayers[layer];
    if (lua_isnoneornil(L, 2) || (lua_isboolean(L, 2) && !lua_toboolean(L, 2))) {
        bl->active = FALSE;
        bl->isPicture = FALSE;
        bl->picId = PICTURE_NONE;
        if (cs->mode == CS_MODE_FULLSCREEN) {
            gDisplayControl &= (u16)(~(DISPCNT_BG0_ON << layer));
        }
        return 0;
    }

    if (lua_isinteger(L, 2)) {
        lua_Integer rawId = lua_tointeger(L, 2);
        if (rawId < 0 || rawId >= TILEMAP_STORE_COUNT || gTilemapTable == NULL || gTilemapTable[rawId] == NULL) {
            return luaL_error(L, "cs:set_bg: invalid tilemap id %lld", (long long)rawId);
        }
        u16 tilemapId = (u16)rawId;
        const struct StageMapHeader *mh = (const struct StageMapHeader *)gTilemapTable[tilemapId];
        const TilemapAsset *tm = &mh->baseTilemap;

        bool32 is256Color = FALSE;
        if (TilemapStore_GetPicture(tilemapId) == NULL && tm->mapEntries != NULL) {
            u32 nEntries = (u32)tm->widthTiles * (u32)tm->heightTiles;
            bool32 hasPalBits = FALSE;
            u16 maxTile = 0;
            for (u32 i = 0; i < nEntries; i++) {
                u16 entry = tm->mapEntries[i];
                if (entry & TILEENTRY_PALBANK_MASK) {
                    hasPalBits = TRUE;
                }
                u16 tid = entry & TILEENTRY_INDEX_MASK;
                if (tid > maxTile) {
                    maxTile = tid;
                }
            }
            if (!hasPalBits && tm->paletteCount > 16 && (u32)(maxTile + 1u) * 64u <= tm->tileBytes) {
                is256Color = TRUE;
            }
        }

        int charBase = layer;
        if (charBase == 3 && tm->tileBytes > 0x2000u) {
            /* Charbase 3 (0xC000) only has 8 KB before screenblock 28 (0xE000). */
            for (int cb = 0; cb < 3; cb++) {
                if (!cs->bgLayers[cb].active || cs->bgLayers[cb].isPicture) {
                    charBase = cb;
                    break;
                }
            }
            if (charBase == 3) {
                charBase = 2;
            }
        }

        u16 targetX = (tm->widthTiles > 0 && tm->widthTiles < 0x20u) ? tm->widthTiles : 0x20u;
        u16 targetY = (tm->heightTiles > 0 && tm->heightTiles < 0x20u) ? tm->heightTiles : 0x20u;

        static BgLayerState sCutsceneBgPool[16];
        static u32 sCutsceneBgCursor = 0;
        BgLayerState *b = &sCutsceneBgPool[sCutsceneBgCursor++ & 15u];
        memset(b, 0, sizeof(*b));
        b->tileGfx.dstAddr = (void *)(BG_VRAM + (u32)charBase * 0x4000u);
        b->vramMap = (u16 *)(BG_VRAM + 0xE000u + (u32)layer * 0x800u);
        memset(b->vramMap, 0, 0x800u);
        b->mapAssetId = tilemapId;
        b->flags = (u16)layer;
        b->viewTilesX = targetX;
        b->viewTilesY = targetY;

        gBgControlRegs[layer] = (u16)(BGCNT_PRIORITY(layer) | BGCNT_CHARBASE(charBase) | BGCNT_SCREENBASE(28 + layer)
                                  | BGCNT_TXT256x256 | (is256Color ? BGCNT_256COLOR : BGCNT_16COLOR));
        BgLayer_RenderTilemap(b);
        gBgScrollShadow[layer][0] = sx;
        gBgScrollShadow[layer][1] = sy;
        if (cs->mode == CS_MODE_FULLSCREEN) {
            gDisplayControl |= (u16)(DISPCNT_BG0_ON << layer);
        }
        bl->active = TRUE;
        bl->isPicture = FALSE;
        bl->picId = PICTURE_NONE;
        bl->sx = sx;
        bl->sy = sy;
        return 0;
    }

    const char *path = luaL_checkstring(L, 2);
    if (path[0] == '\0') {
        bl->active = FALSE;
        bl->isPicture = FALSE;
        bl->picId = PICTURE_NONE;
        return 0;
    }
    u32 picId = LoadCutscenePicture(cs->ownerMod, path);
    if (picId == PICTURE_NONE) {
        return luaL_error(L, "cs:set_bg: could not load background '%s'", path);
    }
    bl->active = TRUE;
    bl->isPicture = TRUE;
    bl->picId = picId;
    bl->sx = sx;
    bl->sy = sy;
    return 0;
}

static int Cs_ScrollBg(lua_State *L)
{
    LuaCutsceneState *cs = CheckCs(L, 1);
    int layer = (int)luaL_checkinteger(L, 2);
    s16 sx = (s16)luaL_checkinteger(L, 3);
    s16 sy = (s16)luaL_checkinteger(L, 4);
    if (layer < 0 || layer >= CUTSCENE_BG_LAYERS) {
        return luaL_error(L, "cs:scroll_bg: layer must be 0..3");
    }
    cs->bgLayers[layer].sx = sx;
    cs->bgLayers[layer].sy = sy;
    if (!cs->bgLayers[layer].isPicture) {
        gBgScrollShadow[layer][0] = sx;
        gBgScrollShadow[layer][1] = sy;
    }
    return 0;
}

static int Cs_DrawOverlay(lua_State *L)
{
    LuaCutsceneState *cs = CheckCs(L, 1);
    if (cs->overlayFnRef != LUA_NOREF) {
        luaL_unref(L, LUA_REGISTRYINDEX, cs->overlayFnRef);
        cs->overlayFnRef = LUA_NOREF;
    }
    if (!lua_isnoneornil(L, 2)) {
        luaL_checktype(L, 2, LUA_TFUNCTION);
        lua_pushvalue(L, 2);
        cs->overlayFnRef = luaL_ref(L, LUA_REGISTRYINDEX);
    }
    return 0;
}

static void SetupPortrait(LuaCutsceneState *cs, lua_State *L, int idx)
{
    cs->portraitKind = CS_PORTRAIT_NONE;
    cs->portraitPicId = PICTURE_NONE;
    cs->portraitAnimId = -1;
    cs->portraitVariant = 0;

    if (lua_isnoneornil(L, idx) || (lua_isboolean(L, idx) && !lua_toboolean(L, idx))) {
        return;
    }
    if (lua_isstring(L, idx)) {
        const char *s = lua_tostring(L, idx);
        if (s[0] == '\0') {
            return;
        }
        /* 1. Try character portrait by character ID */
        int rosterId = ModChar_Find(s);
        if (rosterId >= 0) {
            s16 anim = -1;
            u16 var = 0;
            if (ModChar_SelectPortrait(rosterId, &anim, &var) && anim >= 0) {
                cs->portraitKind = CS_PORTRAIT_SPRITE;
                cs->portraitAnimId = (int)anim;
                cs->portraitVariant = (int)var;
                return;
            }
        }
        /* 2. Try sprite animation ID */
        int animId = SpriteStore_FindAnim(s);
        if (animId >= 0) {
            cs->portraitKind = CS_PORTRAIT_SPRITE;
            cs->portraitAnimId = animId;
            cs->portraitVariant = 0;
            return;
        }
        /* 3. Try PNG picture path from mod or vanilla */
        u32 picId = LoadCutscenePicture(cs->ownerMod, s);
        if (picId != PICTURE_NONE) {
            cs->portraitKind = CS_PORTRAIT_PICTURE;
            cs->portraitPicId = picId;
        }
    }
}

static void SetupDialogueStyle(LuaCutsceneState *cs, lua_State *L, int optsIdx)
{
    cs->sayTop = FALSE;
    cs->saySpeedNum = 1; /* 1 char per 2 frames by default (acc threshold = 2) */
    cs->sayAutoAdvance = 0;
    cs->sayBgColor = UI_DRAW_RGB(16, 24, 56);
    cs->sayBorderColor = UI_DRAW_RGB(220, 232, 255);
    cs->sayTextColor = UI_DRAW_RGB(255, 255, 255);
    cs->saySpeakerColor = UI_DRAW_RGB(255, 224, 96);
    cs->sayAlpha = 220;

    if (!lua_istable(L, optsIdx)) {
        return;
    }
    lua_getfield(L, optsIdx, "position");
    if (lua_isstring(L, -1) && strcmp(lua_tostring(L, -1), "top") == 0) {
        cs->sayTop = TRUE;
    }
    lua_pop(L, 1);

    lua_getfield(L, optsIdx, "speed");
    if (lua_isnumber(L, -1)) {
        int sp = (int)lua_tointeger(L, -1);
        if (sp >= 0) {
            cs->saySpeedNum = sp;
        }
    }
    lua_pop(L, 1);

    lua_getfield(L, optsIdx, "auto_advance");
    if (lua_isnumber(L, -1)) {
        cs->sayAutoAdvance = (int)lua_tointeger(L, -1);
    }
    lua_pop(L, 1);

    lua_getfield(L, optsIdx, "bg_color");
    if (!lua_isnil(L, -1)) cs->sayBgColor = ParseColorArg(L, -1, cs->sayBgColor);
    lua_pop(L, 1);

    lua_getfield(L, optsIdx, "border_color");
    if (!lua_isnil(L, -1)) cs->sayBorderColor = ParseColorArg(L, -1, cs->sayBorderColor);
    lua_pop(L, 1);

    lua_getfield(L, optsIdx, "text_color");
    if (!lua_isnil(L, -1)) cs->sayTextColor = ParseColorArg(L, -1, cs->sayTextColor);
    lua_pop(L, 1);

    lua_getfield(L, optsIdx, "speaker_color");
    if (!lua_isnil(L, -1)) cs->saySpeakerColor = ParseColorArg(L, -1, cs->saySpeakerColor);
    lua_pop(L, 1);

    lua_getfield(L, optsIdx, "alpha");
    if (lua_isnumber(L, -1)) {
        int a = (int)lua_tointeger(L, -1);
        cs->sayAlpha = (u8)((a < 0) ? 0 : (a > 255) ? 255 : a);
    }
    lua_pop(L, 1);

    lua_getfield(L, optsIdx, "voice");
    if (lua_isstring(L, -1)) {
        const char *cueName = lua_tostring(L, -1);
        int cue = ModAudio_FindCue(cueName);
        if (cue != MOD_AUDIO_NO_CUE) {
            ModAudioPlayOpts aopts;
            ModAudio_DefaultPlayOpts(&aopts);
            aopts.bus = MOD_AUDIO_BUS_VOICE;
            ModAudioSource prev = ModAudio_SetSource(MOD_AUDIO_SOURCE_LUA);
            ModAudio_Play(cue, &aopts);
            ModAudio_SetSource(prev);
        }
    }
    lua_pop(L, 1);
}

static int Cs_Say(lua_State *L)
{
    LuaCutsceneState *cs = CheckCs(L, 1);
    const char *speaker = luaL_optstring(L, 2, "");
    const char *text = luaL_checkstring(L, 4);
    if (!lua_isyieldable(L)) {
        return luaL_error(L, "cs:say can only be called inside a cutscene coroutine");
    }

    snprintf(cs->saySpeaker, sizeof(cs->saySpeaker), "%s", speaker);
    snprintf(cs->sayText, sizeof(cs->sayText), "%s", text);
    cs->sayTextLen = (int)strlen(cs->sayText);
    SetupPortrait(cs, L, 3);
    SetupDialogueStyle(cs, L, 5);
    cs->sayVisibleChars = (cs->saySpeedNum == 0) ? cs->sayTextLen : 0;
    cs->saySpeedAcc = 0;
    cs->sayActive = TRUE;
    cs->choiceActive = FALSE;
    cs->waitKind = CS_WAIT_SAY;
    return lua_yield(L, 0);
}

static int Cs_Choice(lua_State *L)
{
    LuaCutsceneState *cs = CheckCs(L, 1);
    const char *speaker = luaL_optstring(L, 2, "");
    const char *prompt = luaL_optstring(L, 3, "");
    luaL_checktype(L, 4, LUA_TTABLE);
    if (!lua_isyieldable(L)) {
        return luaL_error(L, "cs:choice can only be called inside a cutscene coroutine");
    }

    int count = (int)luaL_len(L, 4);
    if (count <= 0) {
        return luaL_error(L, "cs:choice: options table must contain at least one option");
    }

    FreeChoices(cs);
    cs->choiceLabels = (char **)calloc((size_t)count, sizeof(char *));
    if (cs->choiceLabels == NULL) {
        return luaL_error(L, "cs:choice: out of memory");
    }
    cs->choiceCount = count;
    for (int i = 0; i < count; i++) {
        lua_rawgeti(L, 4, i + 1);
        const char *opt = luaL_optstring(L, -1, "");
        size_t len = strlen(opt);
        cs->choiceLabels[i] = (char *)malloc(len + 1);
        if (cs->choiceLabels[i] != NULL) {
            memcpy(cs->choiceLabels[i], opt, len + 1);
        }
        lua_pop(L, 1);
    }

    snprintf(cs->saySpeaker, sizeof(cs->saySpeaker), "%s", speaker);
    snprintf(cs->sayText, sizeof(cs->sayText), "%s", prompt);
    cs->sayTextLen = (int)strlen(cs->sayText);
    cs->sayVisibleChars = cs->sayTextLen;
    cs->portraitKind = CS_PORTRAIT_NONE;
    SetupDialogueStyle(cs, L, 5);

    cs->choiceDefaultIdx = 1;
    cs->choiceCancelIdx = 0;
    if (lua_istable(L, 5)) {
        lua_getfield(L, 5, "default");
        if (lua_isinteger(L, -1)) {
            int d = (int)lua_tointeger(L, -1);
            if (d >= 1 && d <= count) cs->choiceDefaultIdx = d;
        }
        lua_pop(L, 1);
        lua_getfield(L, 5, "cancel_index");
        if (lua_isinteger(L, -1)) {
            int c = (int)lua_tointeger(L, -1);
            if (c >= 1 && c <= count) cs->choiceCancelIdx = c;
        }
        lua_pop(L, 1);
    }
    cs->choiceSelected = cs->choiceDefaultIdx - 1;
    cs->sayActive = TRUE;
    cs->choiceActive = TRUE;
    cs->waitKind = CS_WAIT_CHOICE;
    return lua_yield(L, 0);
}

static int Cs_PlayAudioCommon(lua_State *L, int defaultBus, bool32 isMusic)
{
    LuaCutsceneState *cs = CheckCs(L, 1);
    const char *cueName = luaL_checkstring(L, 2);
    int cue = ModAudio_FindCue(cueName);
    if (cue == MOD_AUDIO_NO_CUE) {
        lua_pushboolean(L, 0);
        return 1;
    }

    ModAudioPlayOpts opts;
    ModAudio_DefaultPlayOpts(&opts);
    opts.bus = defaultBus;
    if (isMusic) {
        opts.loop = TRUE;
    }

    if (lua_istable(L, 3)) {
        lua_getfield(L, 3, "volume");
        if (lua_isnumber(L, -1)) opts.volume = (float)lua_tonumber(L, -1);
        lua_pop(L, 1);
        lua_getfield(L, 3, "pan");
        if (lua_isnumber(L, -1)) opts.pan = (float)lua_tonumber(L, -1);
        lua_pop(L, 1);
        lua_getfield(L, 3, "pitch");
        if (lua_isnumber(L, -1)) opts.pitch = (float)lua_tonumber(L, -1);
        lua_pop(L, 1);
        lua_getfield(L, 3, "loop");
        if (!lua_isnil(L, -1)) {
            bool32 lp = lua_toboolean(L, -1) ? TRUE : FALSE;
            opts.loop = lp ? TRUE : FALSE;
            opts.noLoop = lp ? FALSE : TRUE;
        }
        lua_pop(L, 1);
        lua_getfield(L, 3, "fade_in");
        if (lua_isnumber(L, -1)) opts.fadeIn = (float)lua_tonumber(L, -1);
        lua_pop(L, 1);
        lua_getfield(L, 3, "bus");
        if (lua_isstring(L, -1)) {
            int b = ModAudio_FindBus(lua_tostring(L, -1));
            if (b >= 0) opts.bus = b;
        }
        lua_pop(L, 1);
    }

    if (isMusic && cs->musicHandle != 0) {
        ModAudio_HandleStop(cs->musicHandle, 0.0f);
        cs->musicHandle = 0;
    }

    ModAudioSource prev = ModAudio_SetSource(MOD_AUDIO_SOURCE_LUA);
    u32 handle = ModAudio_Play(cue, &opts);
    ModAudio_SetSource(prev);

    if (isMusic) {
        cs->musicHandle = handle;
    }
    lua_pushboolean(L, handle != 0 ? 1 : 0);
    return 1;
}

static int Cs_PlayMusic(lua_State *L) { return Cs_PlayAudioCommon(L, MOD_AUDIO_BUS_MUSIC, TRUE); }
static int Cs_PlaySound(lua_State *L) { return Cs_PlayAudioCommon(L, MOD_AUDIO_BUS_SFX, FALSE); }
static int Cs_PlayVoice(lua_State *L) { return Cs_PlayAudioCommon(L, MOD_AUDIO_BUS_VOICE, FALSE); }

static int Cs_FadeMusic(lua_State *L)
{
    LuaCutsceneState *cs = CheckCs(L, 1);
    int frames = (int)luaL_optinteger(L, 2, 30);
    if (frames < 0) frames = 0;
    float seconds = (float)frames / 60.0f;
    if (cs->musicHandle != 0) {
        ModAudio_HandleStop(cs->musicHandle, seconds);
        cs->musicHandle = 0;
    }
    ModAudio_StopBus(MOD_AUDIO_BUS_MUSIC, seconds);
    return 0;
}

static int Cs_UnlockCharacter(lua_State *L)
{
    (void)CheckCs(L, 1);
    const char *charId = luaL_checkstring(L, 2);
    lua_pushboolean(L, ModChar_Unlock(charId) ? 1 : 0);
    return 1;
}

static int Cs_SetFlag(lua_State *L)
{
    (void)CheckCs(L, 1);
    SetFlagFromLua(L, 2, 3);
    return 0;
}

static int Cs_GetFlag(lua_State *L)
{
    (void)CheckCs(L, 1);
    PushFlagLua(L, luaL_checkstring(L, 2));
    return 1;
}

static int Cs_Index(lua_State *L)
{
    CutsceneCtxUd *ud = (CutsceneCtxUd *)luaL_checkudata(L, 1, MT_CUTSCENE_CTX);
    const char *k = luaL_checkstring(L, 2);
    if (strcmp(k, "valid") == 0) {
        lua_pushboolean(L, CsValid(ud) ? 1 : 0);
        return 1;
    }
    lua_getmetatable(L, 1);
    lua_pushvalue(L, 2);
    lua_rawget(L, -2);
    if (!lua_isnil(L, -1)) {
        return 1;
    }
    lua_pop(L, 2);

    if (!CsValid(ud)) {
        lua_pushnil(L);
        return 1;
    }
    LuaCutsceneState *cs = ud->cs;
    if (strcmp(k, "id") == 0) {
        lua_pushstring(L, CS_OK(cs->cutsceneIdx) ? CS_AT(cs->cutsceneIdx)->id : "");
        return 1;
    }
    if (strcmp(k, "mode") == 0) {
        lua_pushstring(L, (cs->mode == CS_MODE_FULLSCREEN) ? "fullscreen" : "in_stage");
        return 1;
    }
    if (strcmp(k, "frame") == 0) {
        lua_pushinteger(L, (lua_Integer)cs->frame);
        return 1;
    }
    if (strcmp(k, "skipped") == 0) {
        lua_pushboolean(L, cs->skipped ? 1 : 0);
        return 1;
    }
    if (strcmp(k, "zoom") == 0) {
        lua_pushnumber(L, (lua_Number)sCutsceneZoomScale);
        return 1;
    }
    if (strcmp(k, "config") == 0) {
        if (CS_OK(cs->cutsceneIdx)) {
            Content_PushDef(L, &gContentCutscenes, CS_AT(cs->cutsceneIdx)->id);
        } else {
            lua_pushnil(L);
        }
        return 1;
    }
    lua_pushnil(L);
    return 1;
}

/* ============================== Sequencer Task ============================== */

static void TickBackgroundTweens(LuaCutsceneState *cs)
{
    /* Tick actor tweens */
    for (int i = 0; i < cs->actorCount; i++) {
        CutsceneActor *a = &cs->actors[i];
        if (!a->active || !a->moving) {
            continue;
        }
        a->moveFrame++;
        f32 t = (a->moveDuration > 0) ? ((f32)a->moveFrame / (f32)a->moveDuration) : 1.0f;
        if (t >= 1.0f) {
            t = 1.0f;
            a->moving = FALSE;
        }
        a->x = a->startX + (a->targetX - a->startX) * t;
        a->y = a->startY + (a->targetY - a->startY) * t;
        ModSpriteInstanceState st;
        if (ModSprite_GetInstanceState(a->spriteIdx, a->spriteGen, &st)) {
            st.x = a->x;
            st.y = a->y;
            char err[128];
            ModSprite_SetInstanceState(a->spriteIdx, a->spriteGen, &st, err, sizeof(err));
        }
    }

    /* Tick camera move */
    if (cs->camMoving) {
        cs->camMoveFrame++;
        f32 t = (cs->camMoveDuration > 0) ? ((f32)cs->camMoveFrame / (f32)cs->camMoveDuration) : 1.0f;
        if (t >= 1.0f) {
            t = 1.0f;
            cs->camMoving = FALSE;
        }
        gCameraState.x = (s32)(cs->camStartX + (cs->camTargetX - cs->camStartX) * t);
        gCameraState.y = (s32)(cs->camStartY + (cs->camTargetY - cs->camStartY) * t);
    }

    /* Tick cutscene zoom overlay */
    if (cs->zoomMoving) {
        cs->zoomFrame++;
        f32 t = (cs->zoomDuration > 0) ? ((f32)cs->zoomFrame / (f32)cs->zoomDuration) : 1.0f;
        if (t >= 1.0f) {
            t = 1.0f;
            cs->zoomMoving = FALSE;
        }
        sCutsceneZoomScale = cs->zoomStart + (cs->zoomTarget - cs->zoomStart) * t;
    }

    /* Tick camera shake (deterministic xorshift32) */
    if (cs->shakeFramesLeft > 0) {
        cs->shakeFramesLeft--;
        if (cs->shakeFramesLeft <= 0) {
            cs->shakeIntensity = 0;
            gCameraState.rumbleOffsetX = 0;
            gCameraState.shakeOffsetY = 0;
        } else {
            u32 r = cs->shakeRng;
            r ^= r << 13;
            r ^= r >> 17;
            r ^= r << 5;
            cs->shakeRng = r;
            int span = cs->shakeIntensity * 2 + 1;
            gCameraState.rumbleOffsetX = (s16)((int)(r % (u32)span) - cs->shakeIntensity);
            gCameraState.shakeOffsetY = (s16)((int)((r >> 16) % (u32)span) - cs->shakeIntensity);
        }
    }
}

static void ResumeCutsceneCoroutine(LuaCutsceneState *cs, int nargs)
{
    lua_State *L = ModLua_State();
    if (L == NULL || cs->coRef == LUA_NOREF) {
        FinishCutscene(cs, FALSE);
        return;
    }
    lua_rawgeti(L, LUA_REGISTRYINDEX, cs->coRef);
    lua_State *co = lua_tothread(L, -1);
    lua_pop(L, 1);
    if (co == NULL) {
        FinishCutscene(cs, FALSE);
        return;
    }

    cs->waitKind = CS_WAIT_NONE;
    int nres = 0;
    int status = ModLua_Resume(cs->ownerMod, co, nargs, &nres, "cutscene");
    if (nres > 0) {
        lua_pop(co, nres);
    }
    if (cs->destroyed || cs->finishing) {
        return;
    }
    if (status != LUA_YIELD) {
        FinishCutscene(cs, FALSE);
    }
}

static void FinishCutscene(LuaCutsceneState *cs, bool32 skipped)
{
    if (cs == NULL || cs->finishing || cs->destroyed) {
        return;
    }
    cs->finishing = TRUE;
    cs->skipped = skipped ? TRUE : FALSE;

    lua_State *L = ModLua_State();
    int defIdx = cs->cutsceneIdx;
    u32 defGen = cs->cutsceneGen;
    int ownerMod = cs->ownerMod;
    int optsRef = cs->optsRef;
    CutsceneMode mode = cs->mode;
    struct TaskNode *task = cs->task;

    /* 1. Run on_skip cleanup callbacks while cs context is still alive if skipped */
    if (skipped && L != NULL) {
        if (CS_OK(defIdx) && CS_AT(defIdx)->gen == defGen && CS_AT(defIdx)->onSkipRef != LUA_NOREF) {
            lua_rawgeti(L, LUA_REGISTRYINDEX, CS_AT(defIdx)->onSkipRef);
            PushCsCtx(L, cs);
            if (optsRef != LUA_NOREF) {
                lua_rawgeti(L, LUA_REGISTRYINDEX, optsRef);
            } else {
                lua_newtable(L);
            }
            ModLua_PCall(ownerMod, 2, 0, "cutscene on_skip");
        }
        if (optsRef != LUA_NOREF) {
            lua_rawgeti(L, LUA_REGISTRYINDEX, optsRef);
            lua_getfield(L, -1, "on_skip");
            if (lua_isfunction(L, -1)) {
                PushCsCtx(L, cs);
                lua_pushvalue(L, -3);
                ModLua_PCall(ownerMod, 2, 0, "cutscene opts.on_skip");
            } else {
                lua_pop(L, 1);
            }
            lua_pop(L, 1);
        }
    }

    /* Pull on_complete and next_level out of opts BEFORE tearing down resources */
    int optsCompleteRef = LUA_NOREF;
    bool8 hasNextLevelInt = FALSE;
    s16 nextLevelInt = 0;
    s16 nextWarpId = 0;
    char nextLevelStr[CUTSCENE_ID_MAX];
    nextLevelStr[0] = '\0';

    if (L != NULL && optsRef != LUA_NOREF) {
        lua_rawgeti(L, LUA_REGISTRYINDEX, optsRef);
        lua_getfield(L, -1, "on_complete");
        if (lua_isfunction(L, -1)) {
            optsCompleteRef = luaL_ref(L, LUA_REGISTRYINDEX);
        } else {
            lua_pop(L, 1);
        }
        lua_getfield(L, -1, "warp_id");
        if (lua_isinteger(L, -1)) {
            nextWarpId = (s16)lua_tointeger(L, -1);
        }
        lua_pop(L, 1);
        lua_getfield(L, -1, "next_level");
        if (lua_isinteger(L, -1)) {
            hasNextLevelInt = TRUE;
            nextLevelInt = (s16)lua_tointeger(L, -1);
        } else if (lua_isstring(L, -1)) {
            snprintf(nextLevelStr, sizeof(nextLevelStr), "%s", lua_tostring(L, -1));
        }
        lua_pop(L, 1);
        lua_pop(L, 1);
    }

    char csIdCopy[CUTSCENE_ID_MAX];
    snprintf(csIdCopy, sizeof(csIdCopy), "%s", CS_OK(defIdx) ? CS_AT(defIdx)->id : "");

    /* 2. Destroy cutscene actors, buffers, zoom, input/stage locks, and task cleanly */
    CleanupCutsceneResources(cs);
    if (task != NULL) {
        Tasks_Kill(task);
    }

    /* 3. Invoke on_complete callbacks AFTER clean teardown so they may start a new stage/screen/cutscene */
    if (L != NULL) {
        if (CS_OK(defIdx) && CS_AT(defIdx)->gen == defGen && CS_AT(defIdx)->onCompleteRef != LUA_NOREF) {
            lua_rawgeti(L, LUA_REGISTRYINDEX, CS_AT(defIdx)->onCompleteRef);
            lua_pushboolean(L, skipped ? 1 : 0);
            ModLua_PCall(ownerMod, 1, 0, "cutscene on_complete");
        }
        if (optsCompleteRef != LUA_NOREF) {
            lua_rawgeti(L, LUA_REGISTRYINDEX, optsCompleteRef);
            lua_pushboolean(L, skipped ? 1 : 0);
            ModLua_PCall(ownerMod, 1, 0, "cutscene opts.on_complete");
            luaL_unref(L, LUA_REGISTRYINDEX, optsCompleteRef);
        }
        if (ModLua_HasHooks("cutscene_complete")) {
            ModLua_Fire("cutscene_complete", "sb", csIdCopy, skipped ? TRUE : FALSE);
        }
    }

    /* 4. Optional next_level transition for fullscreen cutscenes */
    if (mode == CS_MODE_FULLSCREEN) {
        if (hasNextLevelInt) {
            StageEntry_WarpToLevel(nextLevelInt, nextWarpId);
        } else if (nextLevelStr[0] != '\0') {
            if (!ModLevels_WarpById(nextLevelStr, nextWarpId)) {
                char *endp = NULL;
                long parsed = strtol(nextLevelStr, &endp, 10);
                if (endp != nextLevelStr && *endp == '\0' && parsed >= 0 && parsed <= 0x7FFF) {
                    StageEntry_WarpToLevel((s16)parsed, nextWarpId);
                } else {
                    fprintf(stderr, "[sa3-cutscene] unknown or disabled next_level '%s'\n", nextLevelStr);
                }
            }
        }
    }
}

static void Task_LuaCutscene(void)
{
    LuaCutsceneState *cs = TASK_PAYLOAD(gRunningTask);
    if (cs == NULL || cs->destroyed || cs->finishing) {
        return;
    }

    /* Check START skip (skip on frame > 0 so a START press that triggered the scene does not instant-skip) */
    if (cs->skipAllowed && cs->frame > 0 && (gKeysDown & START_BUTTON)) {
        FinishCutscene(cs, TRUE);
        return;
    }

    cs->frame++;
    TickBackgroundTweens(cs);

    switch (cs->waitKind) {
        case CS_WAIT_NONE:
            ResumeCutsceneCoroutine(cs, 0);
            break;

        case CS_WAIT_FRAMES:
            cs->waitFrames--;
            if (cs->waitFrames <= 0) {
                ResumeCutsceneCoroutine(cs, 0);
            }
            break;

        case CS_WAIT_PRED: {
            lua_State *L = ModLua_State();
            bool32 done = TRUE;
            if (L != NULL && cs->waitPredRef != LUA_NOREF) {
                lua_rawgeti(L, LUA_REGISTRYINDEX, cs->waitPredRef);
                if (ModLua_PCall(cs->ownerMod, 0, 1, "cutscene wait_until")) {
                    done = lua_toboolean(L, -1) ? TRUE : FALSE;
                    lua_pop(L, 1);
                }
            }
            if (done) {
                if (L != NULL && cs->waitPredRef != LUA_NOREF) {
                    luaL_unref(L, LUA_REGISTRYINDEX, cs->waitPredRef);
                    cs->waitPredRef = LUA_NOREF;
                }
                ResumeCutsceneCoroutine(cs, 0);
            }
            break;
        }

        case CS_WAIT_FADE: {
            cs->fadeFrame++;
            f32 t = (cs->fadeDuration > 0) ? ((f32)cs->fadeFrame / (f32)cs->fadeDuration) : 1.0f;
            if (t > 1.0f) t = 1.0f;
            if (cs->fadeOut) {
                cs->fadeAlpha = (u8)(t * 255.0f + 0.5f);
            } else {
                cs->fadeAlpha = (u8)((1.0f - t) * 255.0f + 0.5f);
            }
            if (cs->fadeFrame >= cs->fadeDuration) {
                if (!cs->fadeOut) {
                    cs->fadeActive = FALSE;
                    cs->fadeAlpha = 0;
                }
                ResumeCutsceneCoroutine(cs, 0);
            }
            break;
        }

        case CS_WAIT_CAMERA_MOVE:
            if (!cs->camMoving) {
                ResumeCutsceneCoroutine(cs, 0);
            }
            break;

        case CS_WAIT_CAMERA_ZOOM:
            if (!cs->zoomMoving) {
                ResumeCutsceneCoroutine(cs, 0);
            }
            break;

        case CS_WAIT_CAMERA_SHAKE:
            if (cs->shakeFramesLeft <= 0) {
                ResumeCutsceneCoroutine(cs, 0);
            }
            break;

        case CS_WAIT_ACTOR_MOVE: {
            bool32 stillMoving = FALSE;
            if (cs->waitActorIdx >= 0 && cs->waitActorIdx < cs->actorCount) {
                CutsceneActor *a = &cs->actors[cs->waitActorIdx];
                if (a->active && a->actorGen == cs->waitActorGen && a->moving) {
                    stillMoving = TRUE;
                }
            }
            if (!stillMoving) {
                ResumeCutsceneCoroutine(cs, 0);
            }
            break;
        }

        case CS_WAIT_SAY: {
            if (cs->sayVisibleChars < cs->sayTextLen) {
                if (gKeysDown & A_BUTTON) {
                    cs->sayVisibleChars = cs->sayTextLen;
                } else {
                    cs->saySpeedAcc += (cs->saySpeedNum > 0) ? cs->saySpeedNum : 1;
                    if (cs->saySpeedAcc >= 2) {
                        int step = cs->saySpeedAcc / 2;
                        cs->saySpeedAcc %= 2;
                        cs->sayVisibleChars += step;
                        if (cs->sayVisibleChars > cs->sayTextLen) {
                            cs->sayVisibleChars = cs->sayTextLen;
                        }
                    }
                }
            } else {
                bool32 advance = (gKeysDown & A_BUTTON) ? TRUE : FALSE;
                if (!advance && cs->sayAutoAdvance > 0) {
                    cs->sayAutoAdvance--;
                    if (cs->sayAutoAdvance <= 0) {
                        advance = TRUE;
                    }
                }
                if (advance) {
                    cs->sayActive = FALSE;
                    ResumeCutsceneCoroutine(cs, 0);
                }
            }
            break;
        }

        case CS_WAIT_CHOICE: {
            if (cs->choiceCount > 0) {
                if (gKeysDown & DPAD_UP) {
                    cs->choiceSelected = (cs->choiceSelected + cs->choiceCount - 1) % cs->choiceCount;
                } else if (gKeysDown & DPAD_DOWN) {
                    cs->choiceSelected = (cs->choiceSelected + 1) % cs->choiceCount;
                } else if (gKeysDown & A_BUTTON) {
                    int idx1 = cs->choiceSelected + 1;
                    char labelCopy[256];
                    snprintf(labelCopy, sizeof(labelCopy), "%s",
                             cs->choiceLabels[cs->choiceSelected] ? cs->choiceLabels[cs->choiceSelected] : "");
                    cs->sayActive = FALSE;
                    FreeChoices(cs);
                    lua_State *L = ModLua_State();
                    if (L != NULL && cs->coRef != LUA_NOREF) {
                        lua_rawgeti(L, LUA_REGISTRYINDEX, cs->coRef);
                        lua_State *co = lua_tothread(L, -1);
                        lua_pop(L, 1);
                        if (co != NULL) {
                            lua_pushinteger(co, idx1);
                            lua_pushstring(co, labelCopy);
                            ResumeCutsceneCoroutine(cs, 2);
                        }
                    }
                } else if (cs->choiceCancelIdx > 0 && (gKeysDown & B_BUTTON)) {
                    int idx1 = cs->choiceCancelIdx;
                    char labelCopy[256];
                    snprintf(labelCopy, sizeof(labelCopy), "%s",
                             (idx1 - 1 < cs->choiceCount && cs->choiceLabels[idx1 - 1]) ? cs->choiceLabels[idx1 - 1] : "");
                    cs->sayActive = FALSE;
                    FreeChoices(cs);
                    lua_State *L = ModLua_State();
                    if (L != NULL && cs->coRef != LUA_NOREF) {
                        lua_rawgeti(L, LUA_REGISTRYINDEX, cs->coRef);
                        lua_State *co = lua_tothread(L, -1);
                        lua_pop(L, 1);
                        if (co != NULL) {
                            lua_pushinteger(co, idx1);
                            lua_pushstring(co, labelCopy);
                            ResumeCutsceneCoroutine(cs, 2);
                        }
                    }
                }
            }
            break;
        }
    }
}

static void TaskDestructor_LuaCutscene(struct TaskNode *t)
{
    LuaCutsceneState *cs = TASK_PAYLOAD(t);
    CleanupCutsceneResources(cs);
}

/* ============================== Overlay Renderer ============================== */

static void BlitPictureToFb(u16 *fb, int fbW, int fbH, const Picture *p, int dstX, int dstY)
{
    if (p == NULL || fb == NULL) {
        return;
    }
    int pw = (int)p->width;
    int ph = (int)p->height;
    for (int y = 0; y < ph; y++) {
        int dy = dstY + y;
        if (dy < 0 || dy >= fbH) {
            continue;
        }
        for (int x = 0; x < pw; x++) {
            int dx = dstX + x;
            if (dx < 0 || dx >= fbW) {
                continue;
            }
            if (p->fullColor && p->rgba != NULL) {
                u32 rgba = p->rgba[y * pw + x];
                u32 a = (rgba >> 24) & 0xFFu;
                if (a > 0) {
                    u16 col = UI_DRAW_RGB(rgba & 0xFFu, (rgba >> 8) & 0xFFu, (rgba >> 16) & 0xFFu);
                    UiDraw_PutPxAlpha(fb, fbW, fbH, dx, dy, col, a);
                }
            } else if (p->pixels != NULL && p->palette555 != NULL) {
                u8 idx = p->pixels[y * pw + x];
                if (idx != 0 && p->palette555 != NULL && idx < p->colorCount) {
                    UiDraw_PutPx(fb, fbW, fbH, dx, dy, p->palette555[idx], UI_DRAW_OPAQUE);
                }
            }
        }
    }
}

static void DrawWrappedText(u16 *fb, int fbW, int fbH, int x, int y, int maxW, int maxLines,
                            const char *text, int visibleLen, u16 color)
{
    if (text == NULL || visibleLen <= 0 || maxW <= 8) {
        return;
    }
    int lineY = y;
    int linesDrawn = 0;
    int pos = 0;

    while (pos < visibleLen && linesDrawn < maxLines) {
        if (text[pos] == '\n') {
            pos++;
            lineY += UI_DRAW_FONT_HEIGHT + 2;
            linesDrawn++;
            continue;
        }
        char lineBuf[256];
        int len = 0;
        int lastSpacePos = -1;
        int lastSpaceLen = 0;

        while (pos + len < visibleLen && len < (int)sizeof(lineBuf) - 1 && text[pos + len] != '\n') {
            lineBuf[len] = text[pos + len];
            lineBuf[len + 1] = '\0';
            if (text[pos + len] == ' ') {
                lastSpacePos = pos + len;
                lastSpaceLen = len;
            }
            if (UiDraw_MeasureText(lineBuf) > maxW && len > 0) {
                if (lastSpaceLen > 0) {
                    lineBuf[lastSpaceLen] = '\0';
                    pos = lastSpacePos + 1;
                } else {
                    lineBuf[len] = '\0';
                    pos += len;
                }
                goto draw_line;
            }
            len++;
        }
        lineBuf[len] = '\0';
        pos += len;
        if (pos < visibleLen && text[pos] == '\n') {
            pos++;
        }

    draw_line:
        UiDraw_Text(fb, fbW, fbH, x, lineY, x + maxW, lineBuf, color, color, UI_DRAW_RGB(0, 0, 0), true, UI_DRAW_OPAQUE);
        lineY += UI_DRAW_FONT_HEIGHT + 2;
        linesDrawn++;
    }
}

void ModCutscenes_DrawOverlay(u16 *fb, int w, int h)
{
    LuaCutsceneState *cs = sActiveCutscene;
    if (cs == NULL || cs->destroyed || fb == NULL || w <= 0 || h <= 0) {
        return;
    }

    /* 1. PNG cutscene backgrounds (back to front: layer 3 -> 0) */
    for (int layer = CUTSCENE_BG_LAYERS - 1; layer >= 0; layer--) {
        const CutsceneBgLayer *bl = &cs->bgLayers[layer];
        if (bl->active && bl->isPicture && bl->picId != PICTURE_NONE) {
            const Picture *p = Picture_Get(bl->picId);
            if (p != NULL) {
                BlitPictureToFb(fb, w, h, p, -(int)bl->sx + (int)gCameraState.rumbleOffsetX,
                                -(int)bl->sy + (int)gCameraState.shakeOffsetY);
            }
        }
    }

    /* 2. Lua draw_overlay(hud, w, h) callback */
    if (cs->overlayFnRef != LUA_NOREF) {
        lua_State *L = ModLua_State();
        if (L != NULL) {
            ModLuaUi_BeginCanvas(fb, w, h);
            lua_rawgeti(L, LUA_REGISTRYINDEX, cs->overlayFnRef);
            ModLuaApi_PushHud(L, fb, w, h);
            lua_pushinteger(L, w);
            lua_pushinteger(L, h);
            ModLua_PCall(cs->ownerMod, 3, 0, "cutscene draw_overlay");
            ModLuaApi_EndHudScope();
        }
    }

    /* 3. Dialogue box (cs:say / cs:choice) */
    if (cs->sayActive) {
        int margin = 8;
        int boxW = w - margin * 2;
        int boxH = cs->choiceActive ? (28 + cs->choiceCount * (UI_DRAW_FONT_HEIGHT + 3)) : 52;
        if (boxH > h - margin * 2) boxH = h - margin * 2;
        int boxX = margin;
        int boxY = cs->sayTop ? margin : (h - boxH - margin);

        UiDraw_FillRectAlpha(fb, w, h, boxX, boxY, boxW, boxH, cs->sayBgColor, cs->sayAlpha);
        UiDraw_Rect(fb, w, h, boxX, boxY, boxW, boxH, cs->sayBorderColor, UI_DRAW_OPAQUE);

        int textX = boxX + 8;
        int textY = boxY + 6;
        int textMaxW = boxW - 16;

        /* Portrait */
        if (cs->portraitKind == CS_PORTRAIT_PICTURE && cs->portraitPicId != PICTURE_NONE) {
            const Picture *p = Picture_Get(cs->portraitPicId);
            if (p != NULL) {
                BlitPictureToFb(fb, w, h, p, boxX + 6, boxY + (boxH - (int)p->height) / 2);
                textX = boxX + 12 + (int)p->width;
                textMaxW = (boxX + boxW - 8) - textX;
            }
        } else if (cs->portraitKind == CS_PORTRAIT_SPRITE && cs->portraitAnimId >= 0) {
            ModSprite_BlitFrameVariant(fb, w, h, boxX + 24, boxY + boxH / 2, cs->portraitAnimId, cs->portraitVariant,
                                       0, UI_DRAW_OPAQUE);
            textX = boxX + 46;
            textMaxW = (boxX + boxW - 8) - textX;
        }

        /* Speaker name */
        if (cs->saySpeaker[0] != '\0') {
            UiDraw_Text(fb, w, h, textX, textY, textX + textMaxW, cs->saySpeaker, cs->saySpeakerColor,
                        cs->saySpeakerColor, UI_DRAW_RGB(0, 0, 0), true, UI_DRAW_OPAQUE);
            textY += UI_DRAW_FONT_HEIGHT + 2;
        }

        /* Body text / prompt */
        if (cs->sayTextLen > 0) {
            DrawWrappedText(fb, w, h, textX, textY, textMaxW, cs->choiceActive ? 1 : 3, cs->sayText,
                            cs->sayVisibleChars, cs->sayTextColor);
            if (cs->choiceActive) {
                textY += UI_DRAW_FONT_HEIGHT + 3;
            }
        }

        /* Choice list */
        if (cs->choiceActive) {
            for (int i = 0; i < cs->choiceCount; i++) {
                const char *lbl = cs->choiceLabels[i] ? cs->choiceLabels[i] : "";
                bool32 sel = (i == cs->choiceSelected);
                u16 col = sel ? UI_DRAW_RGB(255, 240, 96) : cs->sayTextColor;
                char rowBuf[280];
                snprintf(rowBuf, sizeof(rowBuf), "%s %s", sel ? ">" : " ", lbl);
                UiDraw_Text(fb, w, h, textX, textY, textX + textMaxW, rowBuf, col, col, UI_DRAW_RGB(0, 0, 0), true,
                            UI_DRAW_OPAQUE);
                textY += UI_DRAW_FONT_HEIGHT + 3;
            }
        }
    }

    /* 4. Screen fade overlay (drawn last so it covers backgrounds, dialogue, and custom overlays) */
    if (cs->fadeActive && cs->fadeAlpha > 0) {
        UiDraw_FillRectAlpha(fb, w, h, 0, 0, w, h, cs->fadeColor, cs->fadeAlpha);
    }
}

/* ============================== Public C API ============================== */

extern void Camera_DestroyScrollTasks(void);

static void SafeDestroyPlayerTasks(s16 playerId)
{
    if (playerId < 0 || playerId >= MULTI_ROSTER_SIZE) {
        return;
    }
    PlayerActor *p = &gPlayers[playerId];
    if (p->coreTasks[0] != NULL && p->coreTasks[1] != NULL && p->coreTasks[2] != NULL) {
        Player_DestroyTasks(playerId);
        return;
    }
    for (int k = 0; k < 3; k++) {
        if (p->coreTasks[k] != NULL) {
            Tasks_Kill(p->coreTasks[k]);
            p->coreTasks[k] = NULL;
        }
    }
    p->tagChargeTask = NULL;
    p->taskTagGatheredFx = 0;
    p->taskWaterRunFx = 0;
    p->taskItemStatusFx = 0;
}

static void SafeStageTeardown(void)
{
    u8 leaderIdx = gStageData.playerIndex;
    if (leaderIdx < MULTI_ROSTER_SIZE) {
        u8 partnerIdx = gPlayers[leaderIdx].identityBits.partnerIndex;
        bool32 leaderFull = (gPlayers[leaderIdx].coreTasks[0] != NULL && gPlayers[leaderIdx].coreTasks[1] != NULL
                             && gPlayers[leaderIdx].coreTasks[2] != NULL);
        bool32 partnerFull = (partnerIdx != leaderIdx && partnerIdx < MULTI_ROSTER_SIZE
                              && gPlayers[partnerIdx].coreTasks[0] != NULL && gPlayers[partnerIdx].coreTasks[1] != NULL
                              && gPlayers[partnerIdx].coreTasks[2] != NULL);
        if (leaderFull && partnerFull) {
            StageController_DestroyPlayersAndCamera();
            return;
        }
        SafeDestroyPlayerTasks((s16)leaderIdx);
        if (partnerIdx != leaderIdx) {
            SafeDestroyPlayerTasks((s16)partnerIdx);
        }
    }
    EntitiesManager_Teardown();
    Camera_DestroyScrollTasks();
}

static bool32 StartCutscene(const char *id, int optsRef, CutsceneMode mode)
{
    lua_State *L = ModLua_State();
    int idx = FindCutscene(id);
    if (L == NULL || idx < 0 || CS_AT(idx)->disabled) {
        if (L != NULL && optsRef != LUA_NOREF) {
            luaL_unref(L, LUA_REGISTRYINDEX, optsRef);
        }
        return FALSE;
    }

    /* Cleanly stop any already-running cutscene before starting a new one */
    if (sActiveCutscene != NULL) {
        ModCutscenes_Stop(FALSE);
    }

    struct TaskNode *prevCur = gRunningTask;

    /* Full-screen mode performs the required SA3 task/VRAM/display teardown (plan/spec/game.md),
     * guarding against NULL player/stage tasks when started from boot/menus (no active stage). */
    if (mode == CS_MODE_FULLSCREEN) {
        SafeStageTeardown();
        TASKS_DESTROY_EVERY();
        BG_UPDATE_QUEUE_STALL();
        gBgSpriteListCount = 0;
        VRAM_COPY_QUEUE_STALL();
        gDisplayControl = DISPCNT_OBJ_ON | DISPCNT_OBJ_1D_MAP;
        memset(&gBlendRegs, 0, sizeof(gBlendRegs));
        memset(gWindowRegs, 0, sizeof(gWindowRegs));
        memset(gBgScrollShadow, 0, sizeof(gBgScrollShadow));
        memset(gBgPictureLayers, 0, sizeof(gBgPictureLayers));
        VideoConfig_SetInGameplayStage(FALSE);
    }

    struct TaskNode *t = Tasks_Spawn(Task_LuaCutscene, sizeof(LuaCutsceneState), 0x1000u, 0u, TaskDestructor_LuaCutscene);
    if (mode == CS_MODE_FULLSCREEN && prevCur != NULL && t == prevCur) {
        /* If the caller (e.g. game.c Game_TaskLaunchIntro) calls Tasks_Kill(gRunningTask) right after we return,
         * ensure our cutscene task uses a distinct Task slot so gRunningTask remains an unlinked dead slot. */
        struct TaskNode *t2 = Tasks_Spawn(Task_LuaCutscene, sizeof(LuaCutsceneState), 0x1000u, 0u, TaskDestructor_LuaCutscene);
        Tasks_Kill(t);
        t = t2;
    }
    if (t == NULL) {
        if (optsRef != LUA_NOREF) {
            luaL_unref(L, LUA_REGISTRYINDEX, optsRef);
        }
        return FALSE;
    }

    CutsceneDef *def = CS_AT(idx);
    LuaCutsceneState *cs = TASK_PAYLOAD(t);
    memset(cs, 0, sizeof(*cs));
    cs->cutsceneIdx = idx;
    cs->cutsceneGen = def->gen;
    cs->runId = ++sCutsceneRunCounter;
    cs->ownerMod = def->ownerMod;
    cs->mode = mode;
    cs->task = t;
    cs->coRef = LUA_NOREF;
    cs->optsRef = optsRef;
    cs->overlayFnRef = LUA_NOREF;
    cs->waitPredRef = LUA_NOREF;
    cs->skipAllowed = def->defaultSkippable;
    cs->prevShakeX = gCameraState.rumbleOffsetX;
    cs->prevShakeY = gCameraState.shakeOffsetY;
    sCutsceneZoomScale = 1.0f;
    sActiveCutscene = cs;

    /* Parse optional opts flags for in-stage mode */
    if (mode == CS_MODE_IN_STAGE) {
        bool32 lockInput = TRUE;
        bool32 pauseStage = FALSE;
        if (optsRef != LUA_NOREF) {
            lua_rawgeti(L, LUA_REGISTRYINDEX, optsRef);
            lua_getfield(L, -1, "lock_input");
            if (!lua_isnil(L, -1)) lockInput = lua_toboolean(L, -1) ? TRUE : FALSE;
            lua_pop(L, 1);
            lua_getfield(L, -1, "pause_stage");
            if (!lua_isnil(L, -1)) pauseStage = lua_toboolean(L, -1) ? TRUE : FALSE;
            lua_pop(L, 1);
            lua_pop(L, 1);
        }
        ApplyInStageInputLock(cs, lockInput);
        ApplyInStagePause(cs, pauseStage);
    }

    /* Create coroutine thread and push (runFn, csCtx, opts) onto it */
    lua_State *co = lua_newthread(L);
    cs->coRef = luaL_ref(L, LUA_REGISTRYINDEX);

    lua_rawgeti(L, LUA_REGISTRYINDEX, def->runRef);
    PushCsCtx(L, cs);
    if (optsRef != LUA_NOREF) {
        lua_rawgeti(L, LUA_REGISTRYINDEX, optsRef);
    } else {
        lua_newtable(L);
    }
    lua_xmove(L, co, 3);

    /* Kick off coroutine immediately up to its first yield (or completion) */
    ResumeCutsceneCoroutine(cs, 2);
    return TRUE;
}

bool32 ModCutscenes_Has(const char *id)
{
    int idx = FindCutscene(id);
    return (idx >= 0 && !CS_AT(idx)->disabled) ? TRUE : FALSE;
}

bool32 ModCutscenes_IsModOverridden(const char *id)
{
    int idx = FindCutscene(id);
    if (idx < 0) {
        return FALSE;
    }
    const CutsceneDef *def = CS_AT(idx);
    return (!def->disabled && (def->modOverridden || def->ownerMod >= 0)) ? TRUE : FALSE;
}

bool32 ModCutscenes_PlayFullscreen(const char *id, int optsRef)
{
    return StartCutscene(id, optsRef, CS_MODE_FULLSCREEN);
}

bool32 ModCutscenes_PlayInStage(const char *id, int optsRef)
{
    return StartCutscene(id, optsRef, CS_MODE_IN_STAGE);
}

bool32 ModCutscenes_IsPlaying(void)
{
    return (sActiveCutscene != NULL && !sActiveCutscene->destroyed) ? TRUE : FALSE;
}

bool32 ModCutscenes_IsPlayingId(const char *id)
{
    if (id == NULL || sActiveCutscene == NULL || sActiveCutscene->destroyed) {
        return FALSE;
    }
    int idx = sActiveCutscene->cutsceneIdx;
    return (CS_OK(idx) && strcmp(CS_AT(idx)->id, id) == 0) ? TRUE : FALSE;
}

void ModCutscenes_Stop(bool32 asSkip)
{
    if (sActiveCutscene != NULL && !sActiveCutscene->destroyed) {
        FinishCutscene(sActiveCutscene, asSkip);
    }
}

f32 ModCutscenes_GetZoomScale(void)
{
    return (sActiveCutscene != NULL && !sActiveCutscene->destroyed) ? sCutsceneZoomScale : 1.0f;
}

void ModCutscenes_Reset(void)
{
    if (sActiveCutscene != NULL) {
        LuaCutsceneState *cs = sActiveCutscene;
        struct TaskNode *task = cs->task;
        CleanupCutsceneResources(cs);
        if (task != NULL) {
            Tasks_Kill(task);
        }
    }
    ModCutscenesGba_Cleanup();
    sActiveCutscene = NULL;
    sCutsceneZoomScale = 1.0f;
    EnsureCutscenes();
    GrowList_Clear(&sCutscenes);
    NameIndex_Clear(&sCutsceneIndex);
    GrowList_Clear(&sFlags);
    NameIndex_Clear(&sFlagIndex);
}

/* ============================== Lua Bindings ============================== */

static int Cutscenes_PlayFullscreenL(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.cutscenes.play_fullscreen");
    const char *id = luaL_checkstring(L, 1);
    int optsRef = LUA_NOREF;
    if (lua_istable(L, 2)) {
        lua_pushvalue(L, 2);
        optsRef = luaL_ref(L, LUA_REGISTRYINDEX);
    }
    lua_pushboolean(L, ModCutscenes_PlayFullscreen(id, optsRef) ? 1 : 0);
    return 1;
}

static int Cutscenes_PlayInStageL(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.cutscenes.play_in_stage");
    const char *id = luaL_checkstring(L, 1);
    int optsRef = LUA_NOREF;
    if (lua_istable(L, 2)) {
        lua_pushvalue(L, 2);
        optsRef = luaL_ref(L, LUA_REGISTRYINDEX);
    }
    lua_pushboolean(L, ModCutscenes_PlayInStage(id, optsRef) ? 1 : 0);
    return 1;
}

static int Cutscenes_IsPlayingL(lua_State *L)
{
    if (lua_isnoneornil(L, 1)) {
        lua_pushboolean(L, ModCutscenes_IsPlaying() ? 1 : 0);
    } else {
        lua_pushboolean(L, ModCutscenes_IsPlayingId(luaL_checkstring(L, 1)) ? 1 : 0);
    }
    return 1;
}

static int Cutscenes_StopL(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.cutscenes.stop");
    bool32 asSkip = lua_toboolean(L, 1) ? TRUE : FALSE;
    ModCutscenes_Stop(asSkip);
    return 0;
}

static int Cutscenes_GetFlagL(lua_State *L)
{
    PushFlagLua(L, luaL_checkstring(L, 1));
    return 1;
}

static int Cutscenes_SetFlagL(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.cutscenes.set_flag");
    SetFlagFromLua(L, 1, 2);
    return 0;
}

void ModCutscenes_Install(lua_State *L)
{
    EnsureCutscenes();

    if (luaL_newmetatable(L, MT_CUTSCENE_ACTOR)) {
        static const luaL_Reg kActorMethods[] = {
            { "move_to", Actor_MoveTo },
            { "set_pos", Actor_SetPos },
            { "get_pos", Actor_GetPos },
            { "set_anim", Actor_SetAnim },
            { "set_flip", Actor_SetFlip },
            { "set_visible", Actor_SetVisible },
            { "destroy", Actor_Destroy },
            { NULL, NULL },
        };
        luaL_newlib(L, kActorMethods);
        lua_setfield(L, -2, "__index");
    }
    lua_pop(L, 1);

    if (luaL_newmetatable(L, MT_CUTSCENE_CTX)) {
        static const luaL_Reg kCsMethods[] = {
            { "wait", Cs_Wait },
            { "wait_until", Cs_WaitUntil },
            { "skip_allowed", Cs_SkipAllowed },
            { "is_skip_allowed", Cs_IsSkipAllowed },
            { "was_skipped", Cs_WasSkipped },
            { "lock_input", Cs_LockInput },
            { "pause_stage", Cs_PauseStage },
            { "fade_in", Cs_FadeIn },
            { "fade_out", Cs_FadeOut },
            { "camera_move", Cs_CameraMove },
            { "camera_zoom", Cs_CameraZoom },
            { "camera_shake", Cs_CameraShake },
            { "spawn_actor", Cs_SpawnActor },
            { "set_bg", Cs_SetBg },
            { "scroll_bg", Cs_ScrollBg },
            { "draw_overlay", Cs_DrawOverlay },
            { "say", Cs_Say },
            { "choice", Cs_Choice },
            { "play_music", Cs_PlayMusic },
            { "fade_music", Cs_FadeMusic },
            { "play_sound", Cs_PlaySound },
            { "play_voice", Cs_PlayVoice },
            { "unlock_character", Cs_UnlockCharacter },
            { "set_flag", Cs_SetFlag },
            { "get_flag", Cs_GetFlag },
            { "__index", Cs_Index },
            { NULL, NULL },
        };
        luaL_setfuncs(L, kCsMethods, 0);
        ModCutscenesGba_InstallMethods(L);
    }
    lua_pop(L, 1);

    /* Stack top: `sa3` table */
    static const luaL_Reg kCutscenes[] = {
        { "play_fullscreen", Cutscenes_PlayFullscreenL },
        { "play_in_stage", Cutscenes_PlayInStageL },
        { "is_playing", Cutscenes_IsPlayingL },
        { "stop", Cutscenes_StopL },
        { "get_flag", Cutscenes_GetFlagL },
        { "set_flag", Cutscenes_SetFlagL },
        { NULL, NULL },
    };
    luaL_newlib(L, kCutscenes);
    Content_InstallVerbs(L, -1, &gContentCutscenes);
    lua_setfield(L, -2, "cutscenes");
}
