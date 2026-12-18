#include <png.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "global.h"
#include "platform/shared/c_extractor.h"
#include "platform/shared/platform_paths.h"

#define MISC_MANIFEST_VERSION 1
#define MISC_MANIFEST_FILE    ".misc_manifest"

/* ROM offsets & sizes for Step T5 assets */
#define ROM_GB_PLAYER_PAL_OFF    0x002B5344U
#define ROM_GB_PLAYER_PAL_SIZE   0x00000200U
#define ROM_GB_PLAYER_TILES_OFF  0x002B5544U
#define ROM_GB_PLAYER_TILES_SIZE 0x00004000U

#define ROM_BONUS_CAP_0_OFF  0x00E2DEF4U
#define ROM_BONUS_CAP_0_SIZE 0x00000240U
#define ROM_BONUS_CAP_1_OFF  0x00E2E134U
#define ROM_BONUS_CAP_1_SIZE 0x0000014CU
#define ROM_BONUS_CAP_2_OFF  0x00E2E280U
#define ROM_BONUS_CAP_2_SIZE 0x000002D0U
#define ROM_BONUS_CAP_3_OFF  0x00E2E550U
#define ROM_BONUS_CAP_3_SIZE 0x0000014CU

#define ROM_EXTRA_TILEINFO_OFF  0x00E2EAD0U /* 6 * 3 * u16 = 36 bytes */
#define ROM_SHIELD_TILEINFO_OFF 0x00E2EAF4U /* 4 * 2 * u16 = 16 bytes */
#define ROM_CHEESE_TILEINFO_OFF 0x00E2EB18U /* 33 * 2 * u16 = 132 bytes */

#define ROM_CHAR_SEL_PAL_OFF    0x00E2EE50U /* 5 * 16 * u16 = 160 bytes */
#define ROM_CHAR_SEL_LOCKED_OFF 0x00E2EEF0U /* 16 * u16 = 32 bytes */

#define ROM_SPSTAGE_ICONS_OFF   0x000E3074U /* 5 * 8B TileLoadEntryAnimFirst16 */
#define ROM_SPSTAGE_ITEMS_OFF   0x000E309CU /* 8 * 8B TileLoadEntryAnimFirst16 */
#define ROM_SPSTAGE_OFFX_OFF    0x000E30DCU /* 12 * s16 */
#define ROM_SPSTAGE_OFFY_OFF    0x000E30F4U /* 12 * s16 */

typedef struct {
    u32 off;
    u32 size;
} RomSpan;

static const RomSpan kSpecialStageCourses[7] = {
    { 0x000DC4B4U, 0x0CB0U },
    { 0x000DD164U, 0x0D90U },
    { 0x000DDEF4U, 0x0EE0U },
    { 0x000DEDD4U, 0x0E90U },
    { 0x000DFC64U, 0x1130U },
    { 0x000E0D94U, 0x1070U },
    { 0x000E1E04U, 0x1270U },
};

static const u32 kDemoRecordingOffs[6] = {
    0x00E7BC8CU,
    0x00E7BE90U,
    0x00E7C22CU,
    0x00E7C6F0U,
    0x00E7CC44U,
    0x00E7CE78U,
};

/* Parallel jobs:
 *   0..5   : demos/demo_0..5.lua
 *   6..12  : special_stage/zone_1..7.lua
 *   13     : special_stage/hud.lua
 *   14     : gb_player_gfx/{kGbPlayerLogoTiles.png, kGbPlayerLogoPalette.pal} + misc/debug_ascii.lua
 *   15     : misc/bonus_capsule.lua
 *   16     : misc/player_tile_info.lua
 *   17     : misc/char_select_pal_0..4.pal + misc/char_select_locked.pal
 */
#define MISC_TOTAL_JOBS 18U

/* ---------- Endian-explicit ROM readers & LZ77 decompressor ---------- */

static u16 ReadLe16(const u8 *p)
{
    return (u16)((u16)p[0] | ((u16)p[1] << 8));
}

static s16 ReadLeS16(const u8 *p)
{
    return (s16)ReadLe16(p);
}

static u32 ReadLe32(const u8 *p)
{
    return (u32)p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16) | ((u32)p[3] << 24);
}

static u8 Rgb5To8(u16 c5)
{
    return (u8)((c5 * 255U) / 31U);
}

static bool32 DecompressLz77(const u8 *rom, size_t romSize, u32 off, u8 **outBuf, size_t *outSize)
{
    u32 hdr, dstLen;
    u8 *dst;
    size_t srcPos, dstPos = 0;

    if ((size_t)off + 4U > romSize) {
        return FALSE;
    }
    hdr = ReadLe32(rom + off);
    if ((hdr & 0xFFU) != 0x10U) {
        return FALSE;
    }
    dstLen = hdr >> 8;
    if (dstLen == 0U || dstLen > (4U * 1024U * 1024U)) {
        return FALSE;
    }

    dst = (u8 *)malloc(dstLen);
    if (dst == NULL) {
        return FALSE;
    }

    srcPos = (size_t)off + 4U;
    while (dstPos < dstLen) {
        u8 flags;
        if (srcPos >= romSize) {
            free(dst);
            return FALSE;
        }
        flags = rom[srcPos++];
        for (int bit = 7; bit >= 0 && dstPos < dstLen; bit--) {
            if (flags & (1U << bit)) {
                u8 b1, b2;
                u32 disp, len;
                if (srcPos + 2U > romSize) {
                    free(dst);
                    return FALSE;
                }
                b1 = rom[srcPos++];
                b2 = rom[srcPos++];
                disp = (((u32)(b1 & 0x0FU) << 8) | (u32)b2) + 1U;
                len = (u32)(b1 >> 4) + 3U;
                if (disp > dstPos) {
                    free(dst);
                    return FALSE;
                }
                for (u32 k = 0; k < len && dstPos < dstLen; k++) {
                    dst[dstPos] = dst[dstPos - disp];
                    dstPos++;
                }
            } else {
                if (srcPos >= romSize) {
                    free(dst);
                    return FALSE;
                }
                dst[dstPos++] = rom[srcPos++];
            }
        }
    }

    *outBuf = dst;
    *outSize = dstLen;
    return TRUE;
}

/* ---------- Palette & Indexed PNG writers ---------- */

static bool32 WritePalFile(const char *path, const u8 *romPal, u32 count)
{
    FILE *fp = fopen(path, "wb");
    if (fp == NULL) {
        fprintf(stderr, "[EXTRACTOR] Cannot open '%s' for writing\n", path);
        return FALSE;
    }
    fprintf(fp, "JASC-PAL\n0100\n%u\n", (unsigned)count);
    for (u32 i = 0; i < count; i++) {
        u16 c = ReadLe16(romPal + (size_t)i * 2U);
        u8 r = Rgb5To8(c & 0x1FU);
        u8 g = Rgb5To8((c >> 5) & 0x1FU);
        u8 b = Rgb5To8((c >> 10) & 0x1FU);
        fprintf(fp, "%u %u %u\n", (unsigned)r, (unsigned)g, (unsigned)b);
    }
    return (fclose(fp) == 0) ? TRUE : FALSE;
}

static bool32 WriteIndexedPng(const char *path, const u8 *pixels, u32 width, u32 height, const u8 *romPal, u32 palCount)
{
    FILE *fp = NULL;
    png_structp png = NULL;
    png_infop info = NULL;
    png_bytep *rows = NULL;
    png_color plte[256];
    png_byte trans = 0;
    u32 nPal = (palCount > 256U) ? 256U : palCount;

    memset(plte, 0, sizeof(plte));
    for (u32 i = 0; i < nPal; i++) {
        u16 c = ReadLe16(romPal + (size_t)i * 2U);
        plte[i].red = Rgb5To8(c & 0x1FU);
        plte[i].green = Rgb5To8((c >> 5) & 0x1FU);
        plte[i].blue = Rgb5To8((c >> 10) & 0x1FU);
    }

    fp = fopen(path, "wb");
    if (fp == NULL) {
        fprintf(stderr, "[EXTRACTOR] Cannot open '%s' for writing\n", path);
        return FALSE;
    }
    png = png_create_write_struct(PNG_LIBPNG_VER_STRING, NULL, NULL, NULL);
    if (png == NULL) {
        fclose(fp);
        return FALSE;
    }
    info = png_create_info_struct(png);
    if (info == NULL) {
        png_destroy_write_struct(&png, NULL);
        fclose(fp);
        return FALSE;
    }
    rows = (png_bytep *)malloc((size_t)height * sizeof(png_bytep));
    if (rows == NULL) {
        png_destroy_write_struct(&png, &info);
        fclose(fp);
        return FALSE;
    }
    for (u32 y = 0; y < height; y++) {
        rows[y] = (png_bytep)(pixels + (size_t)y * (size_t)width);
    }

    if (setjmp(png_jmpbuf(png))) {
        free(rows);
        png_destroy_write_struct(&png, &info);
        fclose(fp);
        return FALSE;
    }

    png_init_io(png, fp);
    png_set_compression_level(png, 1);
    png_set_IHDR(png, info, width, height, 8, PNG_COLOR_TYPE_PALETTE, PNG_INTERLACE_NONE,
                 PNG_COMPRESSION_TYPE_DEFAULT, PNG_FILTER_TYPE_DEFAULT);
    png_set_PLTE(png, info, plte, 256);
    png_set_tRNS(png, info, &trans, 1, NULL);
    png_write_info(png, info);
    png_write_image(png, rows);
    png_write_end(png, NULL);

    free(rows);
    png_destroy_write_struct(&png, &info);
    return (fclose(fp) == 0) ? TRUE : FALSE;
}

/* ---------- Individual T5 Extractors ---------- */

static bool32 ExtractDemo(const u8 *rom, size_t romSize, const char *vanillaDir, u32 idx)
{
    u8 *dec = NULL;
    size_t decSize = 0;
    char path[1600];
    FILE *fp;

    if (!DecompressLz77(rom, romSize, kDemoRecordingOffs[idx], &dec, &decSize) || (decSize % 2U) != 0U) {
        free(dec);
        return FALSE;
    }

    snprintf(path, sizeof(path), "%s/demos/demo_%u.lua", vanillaDir, (unsigned)idx);
    fp = fopen(path, "wb");
    if (fp == NULL) {
        free(dec);
        return FALSE;
    }

    fputs("return {\n    frames = {\n        ", fp);
    u32 count = (u32)(decSize / 2U);
    for (u32 i = 0; i < count; i++) {
        fprintf(fp, "%u,", (unsigned)ReadLe16(dec + (size_t)i * 2U));
        if ((i & 15U) == 15U && i + 1U < count) {
            fputs("\n        ", fp);
        }
    }
    fputs("\n    },\n}\n", fp);

    free(dec);
    return (fclose(fp) == 0) ? TRUE : FALSE;
}

static bool32 ExtractSpecialStageCourse(const u8 *rom, size_t romSize, const char *vanillaDir, u32 idx)
{
    u32 off = kSpecialStageCourses[idx].off;
    u32 sz = kSpecialStageCourses[idx].size;
    u32 count = sz / 16U;
    char path[1600];
    FILE *fp;

    if ((size_t)off + sz > romSize || (sz % 16U) != 0U) {
        return FALSE;
    }

    snprintf(path, sizeof(path), "%s/special_stage/zone_%u.lua", vanillaDir, (unsigned)(idx + 1U));
    fp = fopen(path, "wb");
    if (fp == NULL) {
        return FALSE;
    }

    fputs("return {\n    objects = {\n", fp);
    for (u32 i = 0; i < count; i++) {
        const u8 *e = rom + off + (size_t)i * 16U;
        fprintf(fp,
                "        { unk0 = %d, unk2 = %d, unk4 = %d, unk6 = %d, unk8 = %d, unkA = %d, unkC = %d, unkD = { %u, %u, %u } },\n",
                (int)ReadLeS16(e + 0U), (int)ReadLeS16(e + 2U), (int)ReadLeS16(e + 4U), (int)ReadLeS16(e + 6U),
                (int)ReadLeS16(e + 8U), (int)ReadLeS16(e + 10U), (int)(s8)e[12], (unsigned)e[13], (unsigned)e[14],
                (unsigned)e[15]);
    }
    fputs("    },\n}\n", fp);

    return (fclose(fp) == 0) ? TRUE : FALSE;
}

static bool32 ExtractSpecialStageHud(const u8 *rom, size_t romSize, const char *vanillaDir)
{
    char path[1600];
    FILE *fp;

    if ((size_t)ROM_SPSTAGE_OFFY_OFF + 24U > romSize) {
        return FALSE;
    }

    snprintf(path, sizeof(path), "%s/special_stage/hud.lua", vanillaDir);
    fp = fopen(path, "wb");
    if (fp == NULL) {
        return FALSE;
    }

    fputs("return {\n    icons = {\n", fp);
    for (u32 i = 0; i < 5U; i++) {
        const u8 *e = rom + ROM_SPSTAGE_ICONS_OFF + (size_t)i * 8U;
        fprintf(fp, "        { anim = %u, variant = %u, num_tiles = %u, unk6 = %u },\n", (unsigned)ReadLe16(e + 0U),
                (unsigned)e[2], (unsigned)ReadLe16(e + 4U), (unsigned)ReadLe16(e + 6U));
    }
    fputs("    },\n    items = {\n", fp);
    for (u32 i = 0; i < 8U; i++) {
        const u8 *e = rom + ROM_SPSTAGE_ITEMS_OFF + (size_t)i * 8U;
        fprintf(fp, "        { anim = %u, variant = %u, num_tiles = %u, unk6 = %u },\n", (unsigned)ReadLe16(e + 0U),
                (unsigned)e[2], (unsigned)ReadLe16(e + 4U), (unsigned)ReadLe16(e + 6U));
    }
    fputs("    },\n    offsets_x = { ", fp);
    for (u32 i = 0; i < 12U; i++) {
        if (i != 0U) {
            fputs(", ", fp);
        }
        fprintf(fp, "%d", (int)ReadLeS16(rom + ROM_SPSTAGE_OFFX_OFF + (size_t)i * 2U));
    }
    fputs(" },\n    offsets_y = { ", fp);
    for (u32 i = 0; i < 12U; i++) {
        if (i != 0U) {
            fputs(", ", fp);
        }
        fprintf(fp, "%d", (int)ReadLeS16(rom + ROM_SPSTAGE_OFFY_OFF + (size_t)i * 2U));
    }
    fputs(" },\n}\n", fp);

    return (fclose(fp) == 0) ? TRUE : FALSE;
}

static bool32 ExtractGbPlayerAndDebugAscii(const u8 *rom, size_t romSize, const char *vanillaDir)
{
    char path[1600];
    u8 *pixels;
    FILE *fp;

    if ((size_t)ROM_GB_PLAYER_TILES_OFF + ROM_GB_PLAYER_TILES_SIZE > romSize) {
        return FALSE;
    }

    snprintf(path, sizeof(path), "%s/gb_player_gfx/sPalette_082B5344.pal", vanillaDir);
    if (!WritePalFile(path, rom + ROM_GB_PLAYER_PAL_OFF, 256U)) {
        return FALSE;
    }

    /* 256 8bpp tiles arranged 16x16 = 128x128 px */
    pixels = (u8 *)malloc(128U * 128U);
    if (pixels == NULL) {
        return FALSE;
    }
    for (u32 t = 0; t < 256U; t++) {
        u32 tx = (t % 16U) * 8U;
        u32 ty = (t / 16U) * 8U;
        const u8 *tile = rom + ROM_GB_PLAYER_TILES_OFF + (size_t)t * 64U;
        for (u32 py = 0; py < 8U; py++) {
            memcpy(pixels + (size_t)(ty + py) * 128U + tx, tile + py * 8U, 8U);
        }
    }
    snprintf(path, sizeof(path), "%s/gb_player_gfx/gUnknown_082B5544.png", vanillaDir);
    bool32 pngOk = WriteIndexedPng(path, pixels, 128U, 128U, rom + ROM_GB_PLAYER_PAL_OFF, 256U);
    free(pixels);
    if (!pngOk) {
        return FALSE;
    }

    snprintf(path, sizeof(path), "%s/misc/debug_ascii.lua", vanillaDir);
    fp = fopen(path, "wb");
    if (fp == NULL) {
        return FALSE;
    }
    fputs("return {\n    bytes = {\n        ", fp);
    for (u32 i = 0; i < ROM_GB_PLAYER_PAL_SIZE; i++) {
        fprintf(fp, "%u,", (unsigned)rom[ROM_GB_PLAYER_PAL_OFF + i]);
        if ((i & 15U) == 15U && i + 1U < ROM_GB_PLAYER_PAL_SIZE) {
            fputs("\n        ", fp);
        }
    }
    fputs("\n    },\n}\n", fp);
    return (fclose(fp) == 0) ? TRUE : FALSE;
}

static void WriteLuaByteArray(FILE *fp, const char *key, const u8 *bytes, u32 count)
{
    fprintf(fp, "    %s = {\n        ", key);
    for (u32 i = 0; i < count; i++) {
        fprintf(fp, "%u,", (unsigned)bytes[i]);
        if ((i & 15U) == 15U && i + 1U < count) {
            fputs("\n        ", fp);
        }
    }
    fputs("\n    },\n", fp);
}

static bool32 ExtractBonusCapsule(const u8 *rom, size_t romSize, const char *vanillaDir)
{
    char path[1600];
    FILE *fp;

    if ((size_t)ROM_BONUS_CAP_3_OFF + ROM_BONUS_CAP_3_SIZE > romSize) {
        return FALSE;
    }

    snprintf(path, sizeof(path), "%s/misc/bonus_capsule.lua", vanillaDir);
    fp = fopen(path, "wb");
    if (fp == NULL) {
        return FALSE;
    }
    fputs("return {\n", fp);
    WriteLuaByteArray(fp, "set_0", rom + ROM_BONUS_CAP_0_OFF, ROM_BONUS_CAP_0_SIZE);
    WriteLuaByteArray(fp, "set_1", rom + ROM_BONUS_CAP_1_OFF, ROM_BONUS_CAP_1_SIZE);
    WriteLuaByteArray(fp, "set_2", rom + ROM_BONUS_CAP_2_OFF, ROM_BONUS_CAP_2_SIZE);
    WriteLuaByteArray(fp, "set_3", rom + ROM_BONUS_CAP_3_OFF, ROM_BONUS_CAP_3_SIZE);
    fputs("}\n", fp);
    return (fclose(fp) == 0) ? TRUE : FALSE;
}

static bool32 ExtractPlayerTileInfo(const u8 *rom, size_t romSize, const char *vanillaDir)
{
    char path[1600];
    FILE *fp;

    if ((size_t)ROM_CHEESE_TILEINFO_OFF + 132U > romSize) {
        return FALSE;
    }

    snprintf(path, sizeof(path), "%s/misc/player_tile_info.lua", vanillaDir);
    fp = fopen(path, "wb");
    if (fp == NULL) {
        return FALSE;
    }

    fputs("return {\n    extra = {\n", fp);
    for (u32 i = 0; i < 6U; i++) {
        const u8 *e = rom + ROM_EXTRA_TILEINFO_OFF + (size_t)i * 6U;
        fprintf(fp, "        { %u, %u, %u },\n", (unsigned)ReadLe16(e + 0U), (unsigned)ReadLe16(e + 2U),
                (unsigned)ReadLe16(e + 4U));
    }
    fputs("    },\n    shields = {\n", fp);
    for (u32 i = 0; i < 4U; i++) {
        const u8 *e = rom + ROM_SHIELD_TILEINFO_OFF + (size_t)i * 4U;
        fprintf(fp, "        { %u, %u },\n", (unsigned)ReadLe16(e + 0U), (unsigned)ReadLe16(e + 2U));
    }
    fputs("    },\n    cheese = {\n", fp);
    for (u32 i = 0; i < 33U; i++) {
        const u8 *e = rom + ROM_CHEESE_TILEINFO_OFF + (size_t)i * 4U;
        fprintf(fp, "        { %u, %u },\n", (unsigned)ReadLe16(e + 0U), (unsigned)ReadLe16(e + 2U));
    }
    fputs("    },\n}\n", fp);
    return (fclose(fp) == 0) ? TRUE : FALSE;
}

static bool32 ExtractCharSelectPalettes(const u8 *rom, size_t romSize, const char *vanillaDir)
{
    char path[1600];

    if ((size_t)ROM_CHAR_SEL_LOCKED_OFF + 32U > romSize) {
        return FALSE;
    }

    for (u32 i = 0; i < 5U; i++) {
        snprintf(path, sizeof(path), "%s/misc/char_select_pal_%u.pal", vanillaDir, (unsigned)i);
        if (!WritePalFile(path, rom + ROM_CHAR_SEL_PAL_OFF + (size_t)i * 32U, 16U)) {
            return FALSE;
        }
    }
    snprintf(path, sizeof(path), "%s/misc/char_select_locked.pal", vanillaDir);
    return WritePalFile(path, rom + ROM_CHAR_SEL_LOCKED_OFF, 16U);
}

/* ---------- Manifest & Parallel Entry Point ---------- */

static bool32 WriteMiscManifest(const char *vanillaDir)
{
    char path[1600];
    FILE *fp;

    snprintf(path, sizeof(path), "%s/%s", vanillaDir, MISC_MANIFEST_FILE);
    fp = fopen(path, "wb");
    if (fp == NULL) {
        return FALSE;
    }
    fprintf(fp, "version=%d\nrom_title=SONIC ADVANC\nrom_code=B3SP\n", MISC_MANIFEST_VERSION);
    return (fclose(fp) == 0) ? TRUE : FALSE;
}

bool32 CExtractor_NeedsMiscExtract(void)
{
    char vanillaDir[1024];
    char path[1280];
    FILE *fp;
    char line[256];
    int version = -1;
    bool32 hasRomCode = FALSE;

    Platform_GetVanillaDir(vanillaDir, sizeof(vanillaDir));
    snprintf(path, sizeof(path), "%s/%s", vanillaDir, MISC_MANIFEST_FILE);
    if (!Platform_FileExists(path)) {
        return TRUE;
    }
    snprintf(path, sizeof(path), "%s/demos/demo_0.lua", vanillaDir);
    if (!Platform_FileExists(path)) {
        return TRUE;
    }
    snprintf(path, sizeof(path), "%s/special_stage/hud.lua", vanillaDir);
    if (!Platform_FileExists(path)) {
        return TRUE;
    }
    snprintf(path, sizeof(path), "%s/gb_player_gfx/gUnknown_082B5544.png", vanillaDir);
    if (!Platform_FileExists(path)) {
        return TRUE;
    }

    snprintf(path, sizeof(path), "%s/%s", vanillaDir, MISC_MANIFEST_FILE);
    fp = fopen(path, "rb");
    if (fp == NULL) {
        return TRUE;
    }
    while (fgets(line, sizeof(line), fp) != NULL) {
        int val = 0;
        if (sscanf(line, "version=%d", &val) == 1) {
            version = val;
        } else if (strncmp(line, "rom_code=B3SP", 13) == 0) {
            hasRomCode = TRUE;
        }
    }
    fclose(fp);

    return (version == MISC_MANIFEST_VERSION && hasRomCode) ? FALSE : TRUE;
}

typedef struct {
    const u8 *rom;
    size_t romSize;
    const char *vanillaDir;
    u8 failedFlags[MISC_TOTAL_JOBS];
} MiscExtractCtx;

static void ExtractMiscJobWorker(u32 jobIdx, void *user)
{
    MiscExtractCtx *ctx = (MiscExtractCtx *)user;
    bool32 ok = FALSE;

    if (jobIdx < 6U) {
        ok = ExtractDemo(ctx->rom, ctx->romSize, ctx->vanillaDir, jobIdx);
    } else if (jobIdx < 13U) {
        ok = ExtractSpecialStageCourse(ctx->rom, ctx->romSize, ctx->vanillaDir, jobIdx - 6U);
    } else if (jobIdx == 13U) {
        ok = ExtractSpecialStageHud(ctx->rom, ctx->romSize, ctx->vanillaDir);
    } else if (jobIdx == 14U) {
        ok = ExtractGbPlayerAndDebugAscii(ctx->rom, ctx->romSize, ctx->vanillaDir);
    } else if (jobIdx == 15U) {
        ok = ExtractBonusCapsule(ctx->rom, ctx->romSize, ctx->vanillaDir);
    } else if (jobIdx == 16U) {
        ok = ExtractPlayerTileInfo(ctx->rom, ctx->romSize, ctx->vanillaDir);
    } else {
        ok = ExtractCharSelectPalettes(ctx->rom, ctx->romSize, ctx->vanillaDir);
    }

    if (!ok) {
        fprintf(stderr, "[EXTRACTOR] Failed misc job %u\n", (unsigned)jobIdx);
        ctx->failedFlags[jobIdx] = 1U;
    }
}

bool32 CExtractorMisc_ExtractAll(const u8 *rom, size_t romSize, const char *vanillaDir)
{
    char subDir[1536];
    MiscExtractCtx *ctx;
    bool32 ok = TRUE;

    fprintf(stderr, "[EXTRACTOR] Extracting vanilla misc/demo/special-stage assets into '%s/'...\n", vanillaDir);

    snprintf(subDir, sizeof(subDir), "%s/demos", vanillaDir);
    if (!Platform_EnsureDir(subDir)) {
        return FALSE;
    }
    snprintf(subDir, sizeof(subDir), "%s/special_stage", vanillaDir);
    if (!Platform_EnsureDir(subDir)) {
        return FALSE;
    }
    snprintf(subDir, sizeof(subDir), "%s/misc", vanillaDir);
    if (!Platform_EnsureDir(subDir)) {
        return FALSE;
    }
    snprintf(subDir, sizeof(subDir), "%s/gb_player_gfx", vanillaDir);
    if (!Platform_EnsureDir(subDir)) {
        return FALSE;
    }

    ctx = (MiscExtractCtx *)calloc(1, sizeof(MiscExtractCtx));
    if (ctx == NULL) {
        return FALSE;
    }
    ctx->rom = rom;
    ctx->romSize = romSize;
    ctx->vanillaDir = vanillaDir;

    Platform_RunParallel(MISC_TOTAL_JOBS, ExtractMiscJobWorker, ctx);

    for (u32 i = 0; i < MISC_TOTAL_JOBS; i++) {
        if (ctx->failedFlags[i]) {
            ok = FALSE;
        }
    }
    free(ctx);

    if (ok) {
        ok = WriteMiscManifest(vanillaDir);
        fprintf(stderr, "[EXTRACTOR] Extracted vanilla misc/demo/special-stage assets into '%s/'\n", vanillaDir);
    }
    return ok;
}
