#ifndef GUARD_PLATFORM_SHARED_PALETTE_STORE_H
#define GUARD_PLATFORM_SHARED_PALETTE_STORE_H

/*
 * The palette store (LUA_MOD_PLAN.md Phase 3T, Step T1): the game's palettes are files, read when
 * the program starts into the tables the game code uses. Nothing of them is compiled in.
 *
 * Files (under the game's files, extracted/assets/; asset_files.h says where those are found):
 *
 *   (The sprites' palettes are colour lists: colors/<name>.pal, color_store.h.)
 *   stage_ui_singlepak_palettes/char_0..3.pal     16 colours each -> kStageUiSinglePakRivalPalettes[4][16]: the
 *                                                 opponent's colours in the single-pak multiplayer
 *                                                 stage UI, by player
 *   data_1_3/kOptionsMenuBackdropPalette.pal                256 colours -> kOptionsMenuBackdropPalette: the sprites of the
 *                                                 language select, options and sound test screens
 *   data_1_2_2/kHariisenPalette.pal, _080D208C   16 colours each: the two colour sets the projectile
 *                                                 of the Hariisen enemy switches between
 *   data_1_4/kNewGameOpeningResultPaletteSlot0.pal, _080DBDD0,    32 colours each: background colours 16..47 of the
 *            _080DBE10.pal                        new-game opening, the one kNewGameOpeningResultPalettes[0..2] picks
 *   gb_player_gfx/kGbPlayerLogoPalette.pal           256 colours: the Game Boy Player screen
 *
 * Format: JASC-PAL, as gbagfx and most paint programs write it. Line 1 "JASC-PAL", line 2 "0100",
 * line 3 the number of colours, then one line "r g b" per colour, each 0..255; lines end in LF or
 * CRLF, blank lines after the last colour are allowed. A colour becomes the GBA's 15 bits as
 * r / 8, g / 8, b / 8 (the files the extractor writes hold c * 255 / 31, which reads back
 * exactly). A file must have exactly the number of colours listed above. Colour 0 of a 16-colour
 * sprite palette is transparent and is still read as given.
 *   The GBA ignores bit 15 of a colour word and a .pal cannot hold it: in the ROM, 29 colours of the
 *   Game Boy Player palette have it set. Their colours are the same; only that bit is not kept.
 *
 * A file that is missing or broken stops the program at start with a message that names it.
 *
 * Mods: a mod replaces any of these files by its path, through the asset store (mod_loader.c):
 * <assets_dir>/data_1_3/kOptionsMenuBackdropPalette.pal in the mod, or sa3.assets.override("data_1_3/kOptionsMenuBackdropPalette.pal",
 * file) from its main.lua. The store applies them once the mods have loaded (PaletteStore_ApplyMods,
 * at start and at every reset, LUA_MOD_PLAN.md 0.0 rule 10); when several mods replace the same
 * file, the last in load order is used, as for every asset. A mod's file is read with the rules
 * above; one that breaks them is reported in the mod console and the game's colours are kept.
 * The port's own menus take some colours from kOptionsMenuBackdropPalette when the program starts, before
 * any mod: mods do not recolour them.
 * Lua reads the colours in force through sa3.assets.list / sa3.assets.get (mod_lua_api.c).
 */

#include "gba/types.h"

extern u16 kStageUiSinglePakRivalPalettes[4][16];
extern u16 kOptionsMenuBackdropPalette[256];
extern u16 kHariisenPalette[16];
extern u16 kHariisenFlashPalette[16];
extern u16 kNewGameOpeningResultPaletteSlot0[32];
extern u16 kNewGameOpeningResultPaletteSlot1[32];
extern u16 kNewGameOpeningResultPaletteSlot2[32];
extern u16 kGbPlayerLogoPalette[256];

/* Reads every file into its table. FALSE (after a message naming the file) if one is missing or broken. */
bool32 PaletteStore_Init(void);

/* Every table back to the game's own colours (the mods are being torn down). */
void PaletteStore_Reset(void);

/* The game's own colours, then every file a loaded mod replaces (the mod loader, once its mods have loaded). */
void PaletteStore_ApplyMods(void);

/* The files, in the order listed above: path (as "data_1_3/kOptionsMenuBackdropPalette.pal"), colours. */
int PaletteStore_Count(void);
const char *PaletteStore_Path(int index);

/* The file a path names: with or without ".pal" (an asset key of the mod loader has no extension).
 * -1 if it is not one of the palette files. */
int PaletteStore_Find(const char *path);

/* The colours in force for a file, their number, and the id of the mod that supplied them (NULL:
 * the game's file). NULL for an index out of range. */
const u16 *PaletteStore_Colors(int index, int *count, const char **modId);

#endif // GUARD_PLATFORM_SHARED_PALETTE_STORE_H
