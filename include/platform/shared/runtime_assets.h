#ifndef GUARD_PLATFORM_SHARED_RUNTIME_ASSETS_H
#define GUARD_PLATFORM_SHARED_RUNTIME_ASSETS_H

#include <stddef.h>

#include "gba/types.h"

#define RUNTIME_OBJ_TILES_8BPP_ROM_OFFSET 0x00DFE6F8u
#define RUNTIME_OBJ_TILES_8BPP_SIZE       0x00011100u
#define RUNTIME_GB_PLAYER_GFX_ROM_OFFSET  0x002B5544u
#define RUNTIME_GB_PLAYER_GFX_SIZE        0x00004000u

extern u8 gObjTiles_8bpp[RUNTIME_OBJ_TILES_8BPP_SIZE];
extern u8 gUnknown_082B5544[RUNTIME_GB_PLAYER_GFX_SIZE];

bool32 RuntimeAssets_Init(void);
bool32 RuntimeAssets_LoadPng8bppTiles(const char *path, u8 *dstBuf, size_t expectedBytes);
bool32 RuntimeAssets_Loaded8bppFromPng(void);

#endif // GUARD_PLATFORM_SHARED_RUNTIME_ASSETS_H
