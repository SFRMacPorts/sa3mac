#ifndef GUARD_PLATFORM_SHARED_TABLES_STORE_H
#define GUARD_PLATFORM_SHARED_TABLES_STORE_H

#include <stddef.h>

#include "gba/types.h"

/*
 * The tables & text store (Phase 3T Step T6, plan/spec/assets.md).
 *
 * Reads all remaining ROM tables and notification text from vanilla/tables/
 * (and mod overrides) into RAM, eliminating all remaining compiled C data
 * under extracted/data/ and src/data/sa3/stage_notifications_*.c.
 *
 * File layout under vanilla/tables/ (16 Lua definition files):
 *   tables/bosses_0.lua
 *   tables/bosses.lua
 *   tables/interactables.lua
 *   tables/stage_misc.lua
 *   tables/enemies_and_pal_anims.lua
 *   tables/menus.lua
 *   tables/sound_test_and_ta.lua
 *   tables/ui_and_endings.lua
 *   tables/credits.lua
 *   tables/notifications/font.lua
 *   tables/notifications/{jp,en,de,fr,es,it}.lua
 */

#define TABLES_STORE_FILE_COUNT 16

/* Loads all 16 table Lua files from vanilla/ into RAM. Call right after MiscStore_Init(). */
bool32 TablesStore_Init(void);

/* Restores vanilla state, then applies any enabled mod overrides in load order. */
void TablesStore_ApplyMods(void);

/* Restores all tables and notification strings back to vanilla state (frees mod overrides). */
void TablesStore_Reset(void);

/* Releases all heap memory allocated by the tables store (called on exit). */
void TablesStore_Shutdown(void);

/* ---------- sa3.assets inspection API ---------- */

typedef enum {
    TABLES_FILE_BUNDLE = 0,       /* 8 table bundle .lua files */
    TABLES_FILE_CREDITS,          /* tables/credits.lua */
    TABLES_FILE_NOTIF_FONT,       /* tables/notifications/font.lua */
    TABLES_FILE_NOTIF_STRINGS,    /* tables/notifications/{jp,en,de,fr,es,it}.lua */
} TablesFileKind;

typedef struct {
    TablesFileKind kind;
    const char *path;
    const char *modId; /* NULL if vanilla */
    u32 tableCount;
    u32 byteSize;
} TablesFileInfo;

int TablesStore_FileCount(void);
const char *TablesStore_FilePath(int index);
int TablesStore_Find(const char *path);
bool32 TablesStore_Get(int index, TablesFileInfo *out);

#endif // GUARD_PLATFORM_SHARED_TABLES_STORE_H
