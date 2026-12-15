#ifndef GUARD_PLATFORM_SHARED_MOD_RULES_API_H
#define GUARD_PLATFORM_SHARED_MOD_RULES_API_H

/*
 * Gameplay Rules, Items, Collectibles, Special-Stage Campaign Hooks,
 * UTF-8 Notifications, Languages & Localized Strings (Step 6D; RULES.md Rule 13).
 *
 * Installs the seven Lua registries on `sa3`:
 *   - sa3.rules          (named gameplay rule sets / tunables)
 *   - sa3.items          (item-box reward kinds)
 *   - sa3.collectibles   (Chao, Special Keys, Emeralds, custom collectibles)
 *   - sa3.special_stage  (campaign-side special-stage entry & reward definitions)
 *   - sa3.notifications  (UTF-8 stage/hub notifications)
 *   - sa3.strings        (UTF-8 localized string tables)
 *   - sa3.languages      (registered vanilla + mod language definitions)
 *
 * Each supports the standard Rule 13 verbs (add, overwrite, replace, disable,
 * get, list, info) plus runtime query/dispatch functions.
 */

#include "global.h"
#include "lua.h"

/* Installs all 7 namespaces onto the `sa3` table at stack top. */
void ModRulesApi_Install(lua_State *L);

/* Clears all in-memory registry tables and active notifications on reset/shutdown. */
void ModRulesApi_Reset(void);

/* Advances active notification timers by one frame. */
void ModRulesApi_TickNotifications(void);

/* Returns the currently active UTF-8 notification text (or NULL if none). */
const char *ModRulesApi_ActiveNotification(void);

/* Looks up a UTF-8 localized string by key (for current language; walks fallback -> "en" -> key). */
const char *ModRulesApi_GetString(const char *key);

/* ---- Language Registry & Localization Helpers (`sa3.languages` + `sa3.strings`) ---- */

/* Returns the currently active language code (never NULL; defaults to "en"). */
const char *ModLanguages_CurrentCode(void);

/* Sets the active language to `code` if registered & enabled in `sa3.languages`.
 * Keeps `sa3.strings` active language in sync. Returns TRUE on success. */
bool32 ModLanguages_SetCurrent(const char *code);

/* Syncs the active language from a legacy GBA numeric slot (0..5 -> "jp".."it"). */
void ModLanguages_SyncFromSlot(u8 slot);

/* Returns the fallback GBA numeric slot (0..5) for `code` (resolving its fallback chain; defaults to 1 = "en"). */
u8 ModLanguages_FallbackSlot(const char *code);

/* Returns the direct fallback language code for `code` (e.g. "es" or "en"; never NULL). */
const char *ModLanguages_FallbackCode(const char *code);

/* Returns TRUE if any custom/modded language was added, or a vanilla language was disabled/modified. */
bool32 ModLanguages_HasCustom(void);

#endif /* GUARD_PLATFORM_SHARED_MOD_RULES_API_H */
