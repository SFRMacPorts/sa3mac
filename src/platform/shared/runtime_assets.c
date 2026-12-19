/*
 * The Game Boy Player screen's 8-bit tiles (gb_player_gfx/kGbPlayerLogoTiles.png), read from the
 * game's files at start through the stores' reader layer (asset_files.h) into the buffer the
 * screen copies to VRAM. The sprite sheets are the sprite store's (sprite_store.h).
 */
#include <stdio.h>
#include <string.h>

#include "global.h"
#include "platform/shared/asset_files.h"
#include "platform/shared/runtime_assets.h"

u8 kGbPlayerLogoTiles[RUNTIME_GB_PLAYER_GFX_SIZE] __attribute__((aligned(4)));

bool32 RuntimeAssets_Init(void)
{
    static const char kPath[] = "gb_player_gfx/kGbPlayerLogoTiles.png";
    AssetTiles sheet;
    if (!AssetFiles_ReadPngTiles(kPath, 8, &sheet)) {
        return FALSE;
    }
    if (sheet.size != RUNTIME_GB_PLAYER_GFX_SIZE) {
        fprintf(stderr, "[ASSETS] %s: %ux%u pixels; this sheet has %u pixels (%u tiles)\n", kPath, (unsigned)sheet.width,
                (unsigned)sheet.height, (unsigned)RUNTIME_GB_PLAYER_GFX_SIZE, (unsigned)(RUNTIME_GB_PLAYER_GFX_SIZE / 64));
        AssetFiles_FreeTiles(&sheet);
        return FALSE;
    }
    memcpy(kGbPlayerLogoTiles, sheet.tiles, RUNTIME_GB_PLAYER_GFX_SIZE);
    AssetFiles_FreeTiles(&sheet);
    return TRUE;
}
