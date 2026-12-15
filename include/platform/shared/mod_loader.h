#ifndef GUARD_PLATFORM_SHARED_MOD_LOADER_H
#define GUARD_PLATFORM_SHARED_MOD_LOADER_H

#include <stddef.h>

#include "gba/types.h"
#include "platform/shared/grow_list.h"

/* The mods folder's mods (the list the Mods menu shows) grow with what is installed, up to 65,535
 * (GROW_LIST_CEILING); a mod's dependencies grow with its mod.json, up to the same. */

typedef struct {
    char id[128];
} ModDependency;

typedef struct {
    char id[128];
    char name[128];
    char version[32];
    char author[64];
    char description[256];
    char dirPath[1024];
    char nativeLib[256];
    char patchesFile[256];
    int apiVersion;
    /* ids (ModDependency items), as many as mod.json lists; read through ModInfo_Dependency */
    GrowList dependencies;
    /* loaded first when installed and enabled; their absence is not an error */
    GrowList optionalDependencies;
    bool8 enabled;
    bool8 loadedOk;
    bool8 isZip;
    /* Loaded at start, but its file or folder is no longer in the mods folder. It stays loaded
     * until the next reset (mods apply only at start, LUA_MOD_PLAN.md 0.0 rule 10) and is gone
     * after it. */
    bool8 missing;
    char archivePath[1024];
    char statusMsg[128];
} ModInfo;

void ModLoader_Init(void);
void ModLoader_Shutdown(void);
bool32 ModLoader_Reload(void);
/* Mods apply only at start (LUA_MOD_PLAN.md 0.0 rule 10). ModLoader_Init / ModLoader_Reload is
 * the start path: everything a mod registered is torn down, the mods folder is read, and the
 * enabled mods are applied in load order. It runs at boot and on Reset Game, with no stage and
 * no sound running. ModLoader_RefreshDiscovery only rebuilds the list the Mods menu shows: it
 * loads, unloads and changes nothing a running mod registered. */
void ModLoader_RefreshDiscovery(void);
void ModLoader_GetModsDir(char *outBuf, size_t outSize);
bool32 ModLoader_PromptOpenModsFolder(void *sdlWindow);
bool32 ModLoader_ApplySavePatchesOnBoot(void *savePtr);
bool32 ModLoader_ApplySavePatchesOnNewGame(void *savePtr);
void ModLoader_CompleteSaveKeepingIdentity(void *savePtr);
/* sa3.assets.override: assetKey is a path under the assets, with or without its extension. */
bool32 ModLoader_RegisterAssetOverride(const char *assetKey, const char *filePath);
/* TRUE while the enabled mods are being loaded (their main scripts run): the time a mod may
 * replace one of the game's files. */
bool32 ModLoader_IsLoadingMods(void);
/* The file a loaded mod registered for an asset key (a path without extension, as
 * "obj_palettes/pal_012"), and the id of that mod; NULL when none did. The stores read the files
 * that replace their own with this (palette_store.c). */
const char *ModAsset_FilePath(const char *key, const char **modId);

/* A file of a mod, whole, in memory (malloc'd; the caller frees). For a mod that is a .zip the
 * entry is read from the archive itself, not from the folder the archive was unpacked to; for a
 * folder mod it is the file. relPath is relative to the mod's root and may not leave it. NULL
 * when there is no such mod or file. Sound files are loaded through this (mod_audio.c). */
u8 *ModLoader_ReadModFile(const char *modId, const char *relPath, size_t *outSize);

/* Headless check of the Lua runtime: sandbox, require(), zip + folder mods, error containment. */
bool32 ModLoader_RunLuaSelfTest(void);
/* Test support: install / remove a fixture mod folder in the mods directory. */
bool32 ModLoader_InstallFixtureMod(const char *srcDir, const char *dirName);
void ModLoader_RemoveFixtureMod(const char *dirName);

/* A mod's dependency number i (of info->dependencies or info->optionalDependencies); "" out of range. */
const char *ModInfo_Dependency(const GrowList *deps, int i);

/* Test support: every mod's enabled state by id, to put back once a check has changed it. */
typedef struct {
    GrowList mods; /* ModEnabledSaved */
} ModEnabledSnapshot;
typedef struct {
    char id[128];
    bool8 enabled;
} ModEnabledSaved;
/* Takes a new snapshot of the mods the loader lists (what `s` held before goes). */
void ModLoader_SnapshotEnabled(ModEnabledSnapshot *s);
/* The enabled state the snapshot holds for id; FALSE when the mod was not in it. */
bool32 ModLoader_SnapshotHas(const ModEnabledSnapshot *s, const char *id, bool8 *outEnabled);
/* Each listed mod that is in the snapshot gets its saved enabled state; the others keep theirs. */
void ModLoader_RestoreEnabled(const ModEnabledSnapshot *s);
void ModLoader_FreeSnapshot(ModEnabledSnapshot *s);

int ModLoader_GetModCount(void);
const ModInfo *ModLoader_GetMod(int index);
bool32 ModLoader_SetModEnabled(int index, bool32 enabled);
bool32 ModLoader_MoveMod(int index, int delta);
bool32 ModLoader_SaveOrder(void);

/* Hook dispatchers */
void ModLoader_FireOnFrameUpdate(void);
void ModLoader_FireOnStageLoad(u16 levelId);
void ModLoader_FireOnPlayerUpdate(void *player);
void ModLoader_ApplySpeedPatch(void *player);
s32 ModLoader_ScaleJumpImpulse(s32 baseImpulse);
void ModLoader_ApplyBgPaletteSwaps(u16 dstOffset, u16 count);
/* Draws mod HUD content into the engine's u16 ABGR1555 HUD overlay surface. */
void ModLoader_FireOnHUDRender(u16 *hudFb, u16 w, u16 h);
bool32 ModLoader_HasHUDHooks(void);

/* Runtime asset virtualization */
const u8 *ModAsset_ResolveBgTiles(u16 tilemapId, const u8 *vanillaPtr);
const u16 *ModAsset_ResolveBgPalette(u16 tilemapId, const u16 *vanillaPtr);
const u16 *ModAsset_ResolveBgMap(u16 tilemapId, const u16 *vanillaPtr);

#endif // GUARD_PLATFORM_SHARED_MOD_LOADER_H
