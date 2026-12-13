#ifndef GUARD_PLATFORM_SHARED_MOD_LOADER_H
#define GUARD_PLATFORM_SHARED_MOD_LOADER_H

#include <stddef.h>

#include "gba/types.h"

#define MOD_MAX_MODS         64
#define MOD_MAX_DEPENDENCIES 8

typedef struct {
    char id[128];
    char name[128];
    char version[32];
    char author[64];
    char description[256];
    char dirPath[1024];
    char assetsDir[256];
    char nativeLib[256];
    char patchesFile[256];
    int apiVersion;
    char entry[256]; /* Lua entry script, relative to the mod root */
    char modType[32];
    char saveNamespace[64];
    char dependencies[MOD_MAX_DEPENDENCIES][128];
    int dependencyCount;
    /* loaded first when installed and enabled; their absence is not an error */
    char optionalDependencies[MOD_MAX_DEPENDENCIES][128];
    int optionalDependencyCount;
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
bool32 ModLoader_RegisterAssetOverride(const char *assetKey, const char *filePath);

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
const void *ModAsset_ResolveSpriteTiles(s32 tileIndex, bool32 is8bpp, u16 copySize, const void *vanillaPtr);
const u16 *ModAsset_ResolveSpritePalette(s32 paletteIndex, const u16 *vanillaPtr);
const u8 *ModAsset_ResolveBgTiles(u16 tilemapId, const u8 *vanillaPtr);
const u16 *ModAsset_ResolveBgPalette(u16 tilemapId, const u16 *vanillaPtr);
const u16 *ModAsset_ResolveBgMap(u16 tilemapId, const u16 *vanillaPtr);
struct WaveData;
struct WaveData *ModAsset_ResolveWaveData(struct WaveData *vanillaWave);
const void *ModAsset_ResolveRomOffset(u32 offset, const void *vanillaPtr);

#endif // GUARD_PLATFORM_SHARED_MOD_LOADER_H
