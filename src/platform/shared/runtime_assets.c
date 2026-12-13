#include <png.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL.h>

#include "global.h"
#include "platform/shared/rom_loader.h"
#include "platform/shared/runtime_assets.h"

u8 gObjTiles_8bpp[RUNTIME_OBJ_TILES_8BPP_SIZE] __attribute__((aligned(4)));
u8 gUnknown_082B5544[RUNTIME_GB_PLAYER_GFX_SIZE] __attribute__((aligned(4)));

static bool8 sLoadedObjTiles8bppFromPng = FALSE;
static bool8 sLoadedGbPlayerGfxFromPng = FALSE;

static bool32 FileExistsReadable(const char *path)
{
    FILE *fp = fopen(path, "rb");
    if (fp != NULL) {
        fclose(fp);
        return TRUE;
    }
    return FALSE;
}

static bool32 ResolveAssetPath(const char *relPath, char *outBuf, size_t outSize)
{
    if (relPath == NULL || outBuf == NULL || outSize == 0) {
        return FALSE;
    }
    if (FileExistsReadable(relPath)) {
        snprintf(outBuf, outSize, "%s", relPath);
        return TRUE;
    }
    char *basePath = SDL_GetBasePath();
    if (basePath != NULL) {
        snprintf(outBuf, outSize, "%s%s", basePath, relPath);
        if (FileExistsReadable(outBuf)) {
            SDL_free(basePath);
            return TRUE;
        }
        snprintf(outBuf, outSize, "%s../../../%s", basePath, relPath);
        SDL_free(basePath);
        if (FileExistsReadable(outBuf)) {
            return TRUE;
        }
    }
    return FALSE;
}

static void PackLinear8bppToTiles(const u8 *indexed, u32 width, u32 height, u8 *dstBuf)
{
    u32 tilesX = width / 8u;
    u32 tilesY = height / 8u;
    for (u32 ty = 0; ty < tilesY; ty++) {
        for (u32 tx = 0; tx < tilesX; tx++) {
            u8 *dstTile = dstBuf + ((size_t)ty * tilesX + tx) * 64u;
            for (u32 py = 0; py < 8u; py++) {
                const u8 *srcRow = indexed + ((size_t)ty * 8u + py) * width + (size_t)tx * 8u;
                memcpy(dstTile + py * 8u, srcRow, 8u);
            }
        }
    }
}

bool32 RuntimeAssets_LoadPng8bppTiles(const char *path, u8 *dstBuf, size_t expectedBytes)
{
    if (path == NULL || dstBuf == NULL || expectedBytes == 0) {
        return FALSE;
    }

    FILE *fp = fopen(path, "rb");
    if (fp == NULL) {
        fprintf(stderr, "[ASSETS] Could not open 8bpp PNG '%s'.\n", path);
        return FALSE;
    }

    u8 sig[8];
    if (fread(sig, 1, 8, fp) != 8 || png_sig_cmp(sig, 0, 8) != 0) {
        fprintf(stderr, "[ASSETS] File '%s' is not a valid PNG.\n", path);
        fclose(fp);
        return FALSE;
    }

    png_structp png = png_create_read_struct(PNG_LIBPNG_VER_STRING, NULL, NULL, NULL);
    if (png == NULL) {
        fclose(fp);
        return FALSE;
    }
    png_infop info = png_create_info_struct(png);
    if (info == NULL) {
        png_destroy_read_struct(&png, NULL, NULL);
        fclose(fp);
        return FALSE;
    }

    u8 *volatile indexed = NULL;
    png_bytep *volatile rows = NULL;
    volatile png_uint_32 rowsHeight = 0;

    if (setjmp(png_jmpbuf(png))) {
        fprintf(stderr, "[ASSETS] libpng error decoding '%s'.\n", path);
        if (rows != NULL) {
            for (png_uint_32 y = 0; y < rowsHeight; y++) {
                free(rows[y]);
            }
            free(rows);
        }
        free(indexed);
        png_destroy_read_struct(&png, &info, NULL);
        fclose(fp);
        return FALSE;
    }

    png_init_io(png, fp);
    png_set_sig_bytes(png, 8);
    png_read_info(png, info);

    png_uint_32 width = png_get_image_width(png, info);
    png_uint_32 height = png_get_image_height(png, info);
    png_byte colorType = png_get_color_type(png, info);
    png_byte bitDepth = png_get_bit_depth(png, info);

    if (width == 0 || height == 0 || width > 8192 || height > 8192 || (width % 8u) != 0 || (height % 8u) != 0) {
        fprintf(stderr, "[ASSETS] 8bpp PNG '%s' has invalid tile dimensions %ux%u.\n", path, (unsigned)width, (unsigned)height);
        png_destroy_read_struct(&png, &info, NULL);
        fclose(fp);
        return FALSE;
    }

    size_t pixelCount = (size_t)width * (size_t)height;
    if (pixelCount != expectedBytes) {
        fprintf(stderr, "[ASSETS] 8bpp PNG '%s' size mismatch (%zu bytes != expected %zu bytes).\n", path, pixelCount, expectedBytes);
        png_destroy_read_struct(&png, &info, NULL);
        fclose(fp);
        return FALSE;
    }

    indexed = (u8 *)calloc(pixelCount, 1);
    if (indexed == NULL) {
        png_destroy_read_struct(&png, &info, NULL);
        fclose(fp);
        return FALSE;
    }

    if (colorType == PNG_COLOR_TYPE_PALETTE) {
        if (bitDepth < 8) {
            png_set_packing(png);
        }
        png_read_update_info(png, info);
        png_size_t rowBytes = png_get_rowbytes(png, info);
        rows = (png_bytep *)calloc(height, sizeof(png_bytep));
        if (rows == NULL) {
            free(indexed);
            png_destroy_read_struct(&png, &info, NULL);
            fclose(fp);
            return FALSE;
        }
        rowsHeight = height;
        for (png_uint_32 y = 0; y < height; y++) {
            rows[y] = (png_bytep)malloc(rowBytes);
            if (rows[y] == NULL) {
                longjmp(png_jmpbuf(png), 1);
            }
        }
        png_read_image(png, rows);
        for (png_uint_32 y = 0; y < height; y++) {
            memcpy(indexed + (size_t)y * width, rows[y], width);
            free(rows[y]);
            rows[y] = NULL;
        }
        free(rows);
        rows = NULL;
        rowsHeight = 0;
    } else {
        if (bitDepth == 16) {
            png_set_strip_16(png);
        }
        if (colorType == PNG_COLOR_TYPE_GRAY || colorType == PNG_COLOR_TYPE_GRAY_ALPHA) {
            png_set_gray_to_rgb(png);
        }
        if (png_get_valid(png, info, PNG_INFO_tRNS)) {
            png_set_tRNS_to_alpha(png);
        }
        if (colorType == PNG_COLOR_TYPE_RGB || colorType == PNG_COLOR_TYPE_GRAY) {
            png_set_filler(png, 0xFF, PNG_FILLER_AFTER);
        }
        png_read_update_info(png, info);

        png_size_t rowBytes = png_get_rowbytes(png, info);
        rows = (png_bytep *)calloc(height, sizeof(png_bytep));
        if (rows == NULL) {
            free(indexed);
            png_destroy_read_struct(&png, &info, NULL);
            fclose(fp);
            return FALSE;
        }
        rowsHeight = height;
        for (png_uint_32 y = 0; y < height; y++) {
            rows[y] = (png_bytep)malloc(rowBytes);
            if (rows[y] == NULL) {
                longjmp(png_jmpbuf(png), 1);
            }
        }
        png_read_image(png, rows);

        u16 palColors[256];
        int usedColors = 1;
        palColors[0] = 0;
        bool32 overflowed = FALSE;

        for (png_uint_32 y = 0; y < height && !overflowed; y++) {
            for (png_uint_32 x = 0; x < width; x++) {
                u8 r = rows[y][x * 4u + 0u];
                u8 g = rows[y][x * 4u + 1u];
                u8 b = rows[y][x * 4u + 2u];
                u8 a = rows[y][x * 4u + 3u];
                if (a < 128) {
                    indexed[(size_t)y * width + x] = 0;
                    continue;
                }
                u16 c15 = (u16)(((r >> 3) & 0x1Fu) | (((g >> 3) & 0x1Fu) << 5) | (((b >> 3) & 0x1Fu) << 10));
                int found = -1;
                for (int p = 1; p < usedColors; p++) {
                    if (palColors[p] == c15) {
                        found = p;
                        break;
                    }
                }
                if (found < 0) {
                    if (usedColors >= 256) {
                        overflowed = TRUE;
                        break;
                    }
                    found = usedColors++;
                    palColors[found] = c15;
                }
                indexed[(size_t)y * width + x] = (u8)found;
            }
        }
        for (png_uint_32 y = 0; y < height; y++) {
            free(rows[y]);
            rows[y] = NULL;
        }
        free(rows);
        rows = NULL;
        rowsHeight = 0;

        if (overflowed) {
            fprintf(stderr, "[ASSETS] RGBA 8bpp PNG '%s' exceeds 255 opaque BGR555 colors.\n", path);
            free(indexed);
            png_destroy_read_struct(&png, &info, NULL);
            fclose(fp);
            return FALSE;
        }
    }

    png_destroy_read_struct(&png, &info, NULL);
    fclose(fp);

    PackLinear8bppToTiles(indexed, width, height, dstBuf);
    free(indexed);
    return TRUE;
}

static bool32 Load8bppAssetWithFallback(const char *relPngPath, u32 romOffset, u32 size, u8 *dstBuf, bool8 *outFromPng)
{
    char resolvedPath[1088];
    *outFromPng = FALSE;
    if (ResolveAssetPath(relPngPath, resolvedPath, sizeof(resolvedPath))) {
        if (!RuntimeAssets_LoadPng8bppTiles(resolvedPath, dstBuf, size)) {
            return FALSE;
        }
        *outFromPng = TRUE;
        return TRUE;
    }

    const u8 *rom = RomLoader_GetData();
    size_t romSize = RomLoader_GetSize();
    if (rom == NULL || (size_t)romOffset + size > romSize) {
        fprintf(stderr, "[ASSETS] Missing '%s' and ROM data unavailable for fallback.\n", relPngPath);
        return FALSE;
    }
    memcpy(dstBuf, rom + romOffset, size);
    return TRUE;
}

bool32 RuntimeAssets_Init(void)
{
    if (!Load8bppAssetWithFallback("extracted/assets/gfx_data_1/obj_tiles_8bpp.png", RUNTIME_OBJ_TILES_8BPP_ROM_OFFSET,
                                   RUNTIME_OBJ_TILES_8BPP_SIZE, gObjTiles_8bpp, &sLoadedObjTiles8bppFromPng)) {
        return FALSE;
    }
    if (!Load8bppAssetWithFallback("extracted/assets/gb_player_gfx/gUnknown_082B5544.png", RUNTIME_GB_PLAYER_GFX_ROM_OFFSET,
                                   RUNTIME_GB_PLAYER_GFX_SIZE, gUnknown_082B5544, &sLoadedGbPlayerGfxFromPng)) {
        return FALSE;
    }
    return TRUE;
}

bool32 RuntimeAssets_Loaded8bppFromPng(void)
{
    return sLoadedObjTiles8bppFromPng && sLoadedGbPlayerGfxFromPng;
}
