#ifndef GUARD_PLATFORM_SHARED_MOD_LOADER_H
#define GUARD_PLATFORM_SHARED_MOD_LOADER_H

#include <stddef.h>

#include "gba/types.h"

#define MOD_MAX_MODS 64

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
    bool8 enabled;
    bool8 loadedOk;
    bool8 isZip;
    char archivePath[1024];
    char statusMsg[128];
} ModInfo;

void ModLoader_Init(void);
void ModLoader_Shutdown(void);
bool32 ModLoader_Reload(void);
void ModLoader_RefreshDiscovery(void);
void ModLoader_GetModsDir(char *outBuf, size_t outSize);
bool32 ModLoader_PromptOpenModsFolder(void *sdlWindow);
bool32 ModLoader_ApplySavePatchesOnBoot(void *savePtr);
bool32 ModLoader_ApplySavePatchesOnNewGame(void *savePtr);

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
void ModLoader_FireOnHUDRender(void *sdlRenderer, u16 w, u16 h);

/* Runtime asset virtualization */
const void *ModAsset_ResolveSpriteTiles(s32 tileIndex, bool32 is8bpp, u16 copySize, const void *vanillaPtr);
const u16 *ModAsset_ResolveSpritePalette(s32 paletteIndex, const u16 *vanillaPtr);
const u8 *ModAsset_ResolveBgTiles(u16 tilemapId, const u8 *vanillaPtr);
const u16 *ModAsset_ResolveBgPalette(u16 tilemapId, const u16 *vanillaPtr);
const u16 *ModAsset_ResolveBgMap(u16 tilemapId, const u16 *vanillaPtr);
struct WaveData;
struct WaveData *ModAsset_ResolveWaveData(struct WaveData *vanillaWave);
u16 ModAsset_ResolveSongId(u16 songId);
const void *ModAsset_ResolveRomOffset(u32 offset, const void *vanillaPtr);

#endif // GUARD_PLATFORM_SHARED_MOD_LOADER_H
