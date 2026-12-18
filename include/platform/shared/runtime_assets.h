#ifndef GUARD_PLATFORM_SHARED_RUNTIME_ASSETS_H
#define GUARD_PLATFORM_SHARED_RUNTIME_ASSETS_H

#include <stddef.h>

#include "gba/types.h"

#define RUNTIME_GB_PLAYER_GFX_SIZE 0x00004000u

extern u8 kGbPlayerLogoTiles[RUNTIME_GB_PLAYER_GFX_SIZE];

/* Reads gb_player_gfx/kGbPlayerLogoTiles.png; FALSE, with a message, when it is missing or broken. */
bool32 RuntimeAssets_Init(void);

#endif // GUARD_PLATFORM_SHARED_RUNTIME_ASSETS_H
