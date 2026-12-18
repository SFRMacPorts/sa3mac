#ifndef GUARD_PLATFORM_SHARED_C_EXTRACTOR_SPRITES_H
#define GUARD_PLATFORM_SHARED_C_EXTRACTOR_SPRITES_H

/*
 * Native C99 Palette & Sprite Extractors (Phase 8B).
 *
 * Ports scripts/extractors/palettes.py, animations.py, sprite_poses.py, and sprites.py
 * into pure parallel OS-agnostic C99 + libpng via Platform_RunParallel, writing into
 * <vanilla>/ so runtime extraction needs no Python dependencies.
 */

#include <stddef.h>

#include "gba/types.h"

/* TRUE if <vanilla>/.palettes_manifest is missing or out of date. */
bool32 CExtractor_NeedsPalettesExtract(void);

/* Extracts all standalone JASC-PAL palettes (stage_ui_singlepak_palettes/char_0..3.pal,
 * kOptionsMenuBackdropPalette, Hariisen palettes, opening palettes, GB Player palette) from raw
 * ROM bytes into <vanillaDir>. Parallelized via Platform_RunParallel. */
bool32 CExtractorPalettes_ExtractAll(const u8 *rom, size_t romSize, const char *vanillaDir);

/* Writes a JASC-PAL file (CRLF, c * 255 / 31) with read-back verification matching
 * scripts/extractors/palettes.py. Returns TRUE on success. */
bool32 CExtractorPalettes_WriteJascPal(const char *path, const u16 *colors, u32 colorCount, bool32 mayLoseBit15);

/* TRUE if <vanilla>/.sprites_manifest is missing or out of date. */
bool32 CExtractor_NeedsSpritesExtract(void);

/* Extracts all 1,524 ROM sprite animations (whole-pose 8-bit indexed PNGs, animation
 * Lua definition files, sprites/index.json, sprites/rows.json, and colors/ .pal +
 * colors/index.json) from raw ROM bytes into <vanillaDir> matching sprite_store.c.
 * Parallelized via Platform_RunParallel. */
bool32 CExtractorSprites_ExtractAll(const u8 *rom, size_t romSize, const char *vanillaDir);

#endif /* GUARD_PLATFORM_SHARED_C_EXTRACTOR_SPRITES_H */
