#ifndef GUARD_PLATFORM_SHARED_MOD_EVENTS_H
#define GUARD_PLATFORM_SHARED_MOD_EVENTS_H

/*
 * Gameplay and screen events the engine reports to mods (sa3.on). Plain C, safe to call
 * from any game code; every function is a cheap no-op when no mod listens.
 *
 * Functions returning bool32 are cancelable: FALSE means a mod vetoed the action and the
 * caller must skip it.
 */

#include "gba/types.h"

struct PlayerActor;

/* "screen_change" (name, previous). Names: see MODDING_LUA.md, "Screens". */
void ModEvent_Screen(const char *name);
const char *ModEvent_CurrentScreen(void);

/* "ring_gain" (count, total_before) -> false cancels, a number replaces the count. */
s16 ModEvent_RingGain(s16 count);
/* "ring_loss" (player, count): the player was hit and dropped `count` rings. */
void ModEvent_RingLoss(struct PlayerActor *p, int count);
/* "life_gain" (count) -> false cancels, a number replaces the count. */
s16 ModEvent_LifeGain(s16 count);
/* "life_loss" (player, lives_left). */
void ModEvent_LifeLoss(struct PlayerActor *p);
/* "player_hurt" (player) -> false cancels the hit. Fired only when the hit would land. */
bool32 ModEvent_PlayerHurt(struct PlayerActor *p);
/* "player_death" (player) -> false cancels the death. */
bool32 ModEvent_PlayerDeath(struct PlayerActor *p);
/* "enemy_defeated" (x, y, player-or-nil): world position of the destroyed enemy. */
void ModEvent_EnemyDefeated(int worldX, int worldY, struct PlayerActor *p);
/* "item_box" (player, item) -> false cancels the item's effect. item: sa3.constants.ITEM_*. */
bool32 ModEvent_ItemBox(struct PlayerActor *p, int item);
/* "checkpoint" (player, x, y). */
void ModEvent_Checkpoint(struct PlayerActor *p, int worldX, int worldY);
/* "pause" / "unpause" (): call every frame with the pause flag; fires when it changes. */
void ModEvent_Pause(bool32 paused);
/* "stage_clear" (level, time_frames, rings). */
void ModEvent_StageClear(void);
/* Called before a player's state callback runs: fires "player_state_change" (player, new, old)
 * when the callback is not the one that ran last time. */
void ModEvent_PlayerStateTick(struct PlayerActor *p);

/* "boss_hit" (hits_left, level): a boss took a hit; hitsLeft < 0 for a boss without a hit count.
 * Reaching 0 also fires "boss_defeated". */
void ModEvent_BossHit(int hitsLeft);
/* "boss_defeated" (level): once per stage load. */
void ModEvent_BossDefeated(void);
/* A stage was (re)loaded: per-stage event state starts over. */
void ModEvent_StageLoaded(void);
/* "stage_exit" (level): the stage is being torn down (warp, quit, game over). */
void ModEvent_StageExit(void);

/* Runs timers and coroutines; once per game frame. */
void ModEvents_Tick(void);

/* sa3.camera.follow / set_target: replaces what the stage camera follows. Leaves the values
 * alone when no target is set. Returns TRUE when the target is a fixed point. */
bool32 ModCamera_GetTarget(s32 *x, s32 *y, s16 *qSpeedX);

/* player:set_animation(): replaces the animation / variant the player's body sprite shows. */
void ModPlayer_AnimOverride(struct PlayerActor *p, u16 *anim, u8 *variant);

/* ---- Mod console (messages and errors from mods, drawn over the game) ---- */
enum { MOD_LOG_DEBUG, MOD_LOG_INFO, MOD_LOG_WARN, MOD_LOG_ERROR };
void ModConsole_Add(int level, const char *modId, const char *text);
void ModConsole_Toggle(void);
bool32 ModConsole_IsOpen(void);
/* Number of messages at MOD_LOG_ERROR / MOD_LOG_WARN since the mods were last (re)loaded. */
int ModConsole_ErrorCount(void);
int ModConsole_WarningCount(void);
/* Entries currently in the console ring buffer (0 = oldest, Count-1 = newest). */
int ModConsole_Count(void);
bool32 ModConsole_Get(int idx, int *levelOut, const char **modOut, const char **textOut);
/* A message still in the console contains `needle` (for the checks). */
bool32 ModConsole_Has(const char *needle);
void ModConsole_Clear(void);
void ModConsole_InitLog(void);
void ModConsole_CloseLog(void);
const char *ModConsole_LogPath(void);
/* Draws the console (when open) or the unread-error badge; TRUE if anything was drawn. */
bool32 ModConsole_Draw(u16 *fb, int fbW, int fbH);
/* The console's command line (while it is open): typed text, backspace, return. ModConsole_Run runs one
 * command line ("boxes", "boxes off", "help", "clear"); FALSE for an unknown command. */
void ModConsole_TypeText(const char *text);
void ModConsole_Backspace(void);
void ModConsole_Submit(void);
bool32 ModConsole_Run(const char *line);

#endif // GUARD_PLATFORM_SHARED_MOD_EVENTS_H
