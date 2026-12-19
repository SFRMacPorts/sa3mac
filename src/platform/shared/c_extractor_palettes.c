#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "global.h"
#include "platform/shared/c_extractor_sprites.h"
#include "platform/shared/platform_paths.h"

/*
 * Native C99 JASC-PAL Extractor (Phase 8B).
 *
 * Ports scripts/extractors/palettes.py and extract_stage_ui_singlepak_palettes into
 * pure parallel OS-agnostic C99. Writes CRLF JASC-PAL files with 8-bit channels
 * (c5 * 255 / 31) and verifies exact 5-bit read-back (c8 / 8 == c5).
 */

#define PALETTES_MANIFEST_VERSION 2
#define PALETTES_MANIFEST_FILE    ".palettes_manifest"

typedef struct {
    const char *relPath;
    u32 romOffset;
    u32 colorCount;
    bool8 mayLoseBit15;
} StandalonePalSpec;

static const StandalonePalSpec kStandalonePalettes[] = {
    /* kStageUiSinglePakRivalPalettes[4][16] (extract_stage_ui_singlepak_palettes) */
    { "stage_ui_singlepak_palettes/char_0.pal", 0x000CEE40U, 16U, FALSE },
    { "stage_ui_singlepak_palettes/char_1.pal", 0x000CEE60U, 16U, FALSE },
    { "stage_ui_singlepak_palettes/char_2.pal", 0x000CEE80U, 16U, FALSE },
    { "stage_ui_singlepak_palettes/char_3.pal", 0x000CEEA0U, 16U, FALSE },
    /* Standalone palettes read by palette_store.c */
    { "data_1_3/kOptionsMenuBackdropPalette.pal", 0x000D6C1CU, 256U, FALSE },
    { "data_1_2_2/kHariisenPalette.pal", 0x000D206CU, 16U, FALSE },
    { "data_1_2_2/kHariisenFlashPalette.pal", 0x000D208CU, 16U, FALSE },
    { "data_1_4/kNewGameOpeningResultPaletteSlot0.pal", 0x000DBD90U, 32U, FALSE },
    { "data_1_4/kNewGameOpeningResultPaletteSlot1.pal", 0x000DBDD0U, 32U, FALSE },
    { "data_1_4/kNewGameOpeningResultPaletteSlot2.pal", 0x000DBE10U, 32U, FALSE },
    { "gb_player_gfx/kGbPlayerLogoPalette.pal", 0x002B5344U, 256U, TRUE },
};

static u16 ReadLe16(const u8 *p)
{
    return (u16)((u16)p[0] | ((u16)p[1] << 8));
}

static u8 Rgb5To8(u16 c5)
{
    return (u8)((c5 * 255U) / 31U);
}

static void EnsureParentDir(const char *filePath)
{
    char dir[1536];
    snprintf(dir, sizeof(dir), "%s", filePath);
    char *slash = strrchr(dir, '/');
    if (slash != NULL && slash != dir) {
        *slash = '\0';
        Platform_EnsureDir(dir);
    }
}

bool32 CExtractorPalettes_WriteJascPal(const char *path, const u16 *colors, u32 colorCount, bool32 mayLoseBit15)
{
    if (path == NULL || colors == NULL || colorCount == 0 || colorCount > 256U) {
        return FALSE;
    }

    /* Verify bit-15 & exact 5-bit read-back before writing */
    for (u32 i = 0; i < colorCount; i++) {
        u16 w = colors[i];
        if ((w & 0x8000U) != 0 && !mayLoseBit15) {
            fprintf(stderr, "[EXTRACTOR] %s: colour %u has bit 15 set (0x%04X)\n", path, (unsigned)i, (unsigned)w);
            return FALSE;
        }
        u16 r5 = w & 31U;
        u16 g5 = (w >> 5) & 31U;
        u16 b5 = (w >> 10) & 31U;
        u8 r8 = Rgb5To8(r5);
        u8 g8 = Rgb5To8(g5);
        u8 b8 = Rgb5To8(b5);
        u16 back = (u16)((r8 / 8U) | ((g8 / 8U) << 5) | ((b8 / 8U) << 10));
        if (back != (w & 0x7FFFU)) {
            fprintf(stderr, "[EXTRACTOR] %s: colour %u failed read-back check\n", path, (unsigned)i);
            return FALSE;
        }
    }

    EnsureParentDir(path);
    FILE *fp = fopen(path, "wb");
    if (fp == NULL) {
        fprintf(stderr, "[EXTRACTOR] Failed to open '%s' for writing\n", path);
        return FALSE;
    }

    fprintf(fp, "JASC-PAL\r\n0100\r\n%u\r\n", (unsigned)colorCount);
    for (u32 i = 0; i < colorCount; i++) {
        u16 w = colors[i];
        u8 r8 = Rgb5To8(w & 31U);
        u8 g8 = Rgb5To8((w >> 5) & 31U);
        u8 b8 = Rgb5To8((w >> 10) & 31U);
        fprintf(fp, "%u %u %u\r\n", (unsigned)r8, (unsigned)g8, (unsigned)b8);
    }

    bool32 ok = (ferror(fp) == 0);
    fclose(fp);
    return ok;
}

bool32 CExtractor_NeedsPalettesExtract(void)
{
    char vanillaDir[1024];
    char manifestPath[1280];
    char probePath[1280];
    Platform_GetVanillaDir(vanillaDir, sizeof(vanillaDir));
    snprintf(manifestPath, sizeof(manifestPath), "%s/%s", vanillaDir, PALETTES_MANIFEST_FILE);
    snprintf(probePath, sizeof(probePath), "%s/stage_ui_singlepak_palettes/char_0.pal", vanillaDir);

    if (!Platform_FileExists(probePath)) {
        return TRUE;
    }
    FILE *fp = fopen(manifestPath, "rb");
    if (fp == NULL) {
        return TRUE;
    }
    int ver = 0;
    bool32 ok = (fscanf(fp, "version=%d", &ver) == 1 && ver == PALETTES_MANIFEST_VERSION);
    fclose(fp);
    return !ok;
}

typedef struct {
    const u8 *rom;
    size_t romSize;
    const char *vanillaDir;
    u8 jobOk[ARRAY_COUNT(kStandalonePalettes)];
} PalExtractCtx;

static void ExtractPaletteJob(u32 idx, void *user)
{
    PalExtractCtx *ctx = (PalExtractCtx *)user;
    const StandalonePalSpec *spec = &kStandalonePalettes[idx];
    size_t byteSize = (size_t)spec->colorCount * 2U;
    if ((size_t)spec->romOffset + byteSize > ctx->romSize) {
        fprintf(stderr, "[EXTRACTOR] %s: ROM offset 0x%X out of range\n", spec->relPath, (unsigned)spec->romOffset);
        ctx->jobOk[idx] = FALSE;
        return;
    }

    u16 words[256];
    for (u32 i = 0; i < spec->colorCount; i++) {
        words[i] = ReadLe16(ctx->rom + spec->romOffset + i * 2U);
    }

    char outPath[1536];
    snprintf(outPath, sizeof(outPath), "%s/%s", ctx->vanillaDir, spec->relPath);
    ctx->jobOk[idx] = CExtractorPalettes_WriteJascPal(outPath, words, spec->colorCount, spec->mayLoseBit15) ? TRUE : FALSE;
}

bool32 CExtractorPalettes_ExtractAll(const u8 *rom, size_t romSize, const char *vanillaDir)
{
    if (rom == NULL || romSize == 0 || vanillaDir == NULL || vanillaDir[0] == '\0') {
        return FALSE;
    }

    /* Pre-create target subdirectories on the main thread before parallel writes. */
    static const char *const kDirs[] = {
        "stage_ui_singlepak_palettes",
        "data_1_3",
        "data_1_2_2",
        "data_1_4",
        "gb_player_gfx",
    };
    for (size_t i = 0; i < ARRAY_COUNT(kDirs); i++) {
        char d[1536];
        snprintf(d, sizeof(d), "%s/%s", vanillaDir, kDirs[i]);
        Platform_EnsureDir(d);
    }

    PalExtractCtx ctx;
    memset(&ctx, 0, sizeof(ctx));
    ctx.rom = rom;
    ctx.romSize = romSize;
    ctx.vanillaDir = vanillaDir;

    Platform_RunParallel((u32)ARRAY_COUNT(kStandalonePalettes), ExtractPaletteJob, &ctx);

    for (size_t i = 0; i < ARRAY_COUNT(kStandalonePalettes); i++) {
        if (!ctx.jobOk[i]) {
            return FALSE;
        }
    }

    char manifestPath[1280];
    snprintf(manifestPath, sizeof(manifestPath), "%s/%s", vanillaDir, PALETTES_MANIFEST_FILE);
    FILE *fp = fopen(manifestPath, "wb");
    if (fp != NULL) {
        fprintf(fp, "version=%d\ncount=%u\n", PALETTES_MANIFEST_VERSION, (unsigned)ARRAY_COUNT(kStandalonePalettes));
        fclose(fp);
    }
    return TRUE;
}
