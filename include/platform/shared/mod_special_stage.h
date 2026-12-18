#ifndef GUARD_PLATFORM_SHARED_MOD_SPECIAL_STAGE_H
#define GUARD_PLATFORM_SHARED_MOD_SPECIAL_STAGE_H

/*
 * Special Stages, Bonus Games & Multiplayer Modes in Lua (sa3.special_stage, sa3.bonus_games, sa3.mp_modes).
 *
 * Each registry exposes all 7 Rule 13 verbs (add, overwrite, replace, disable, get, list, info)
 * plus runtime launch/lifecycle controls and general-purpose hardware/rendering primitives so
 * vanilla SA3 Special Stages AND arbitrary total-conversion Lua Special Stages / Bonus Games run
 * on the exact same C primitive bridge with zero hardcoded game rules in C.
 */

#include <stdbool.h>

#include "global.h"
#include "lua.h"

/* Installs `sa3.special_stage`, `sa3.bonus_games`, and `sa3.mp_modes` onto `sa3` at stack top. */
void ModSpecialStage_Install(lua_State *L);

/* Clears all registered special stages, bonus games, MP modes, and active runtime state on reset. */
void ModSpecialStage_Reset(void);

/* Per-frame update tick for non-task-hosted modes (bonus games, MP modes). */
void ModSpecialStage_Tick(void);

/* HUD overlay canvas pass: invokes `on_draw(st, ss, hud)` for active Lua special stage and
 * `on_draw(st, hud)` for active Lua bonus game. */
void ModSpecialStage_DrawOverlay(u16 *fb, int w, int h, bool *ioHas);

/* Active mode queries for C engine integration. */
bool32 ModSpecialStage_IsActive(void);
bool32 ModBonusGame_IsActive(void);
const char *ModMpMode_ActiveId(void);

/* C entry point called by SpecialStage_Create(character, zone, collectedEmeralds).
 * Resolves world override -> "vanilla_special" -> first enabled special stage and launches it
 * on a GBA Task host. */
bool32 ModSpecialStage_LaunchFromC(s16 character, s16 zone, u8 collectedEmeralds);

/* Headless test inspection & trigger hooks (used by special_stage.c for HEADLESS_TEST_SPECIAL). */
bool8 ModSpecialStage_GetTestStatus(bool8 *outMode2Active, bool8 *outCanPause,
                                    u16 *outBg2PaNonZeroRows, s16 *outSampleBg2Pa);
bool8 ModSpecialStage_TriggerTestCmd(const char *cmd);
bool8 ModSpecialStage_InResults(void);

/* ---- Bonus Game C integration helpers (bonus_game_capsule.c / bonus_game_enemies.c) ---- */

typedef struct {
    s16 timeLimitFrames;
    s16 targetScore;
    s16 livesTierFastFrames;
    s16 livesTierMidFrames;
    u8 livesTierFast;
    u8 livesTierMid;
    u8 livesTierBase;
    u8 returnWarpId;
    bool8 disabled;
} ModBonusGameTunables;

bool32 ModBonusGame_HasLuaOverride(const char *id);
bool32 ModBonusGame_GetTunables(const char *id, u8 zone, ModBonusGameTunables *ioTunables);
bool32 ModBonusGame_Start(const char *id, u8 zone, const char *leaderId, const char *partnerId,
                          s32 worldX, s32 worldY, u8 returnWarpId);
void ModBonusGame_Stop(void);
bool32 ModBonusGame_ConsumeResult(s32 *outLives, u8 *outWarpId, bool32 *outSkipFade);

#endif /* GUARD_PLATFORM_SHARED_MOD_SPECIAL_STAGE_H */
