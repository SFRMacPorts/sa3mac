#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <math.h>
#include <png.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <zlib.h>

#include "global.h"
#include <SDL.h>
#include "core.h"
#include "flags.h"
#include "constants/characters.h"
#include "constants/move_states.h"
#include "game/save.h"
#include "game/sa3/stage/stage.h"
#include "game/shared/stage/camera.h"
#include "game/shared/stage/player.h"
#include "lib/m4a/m4a.h"
#include "lib/m4a/m4a_internal.h"
#include "platform/shared/json_lite.h"
#include "platform/shared/mod_characters.h"
#include "platform/shared/mod_internal.h"
#include "platform/shared/mod_loader.h"
#include "platform/shared/mod_lua.h"
#include "platform/shared/platform_paths.h"
#include "platform/shared/rom_loader.h"
#include "platform/shared/audio/sound_store.h"
#include "platform/shared/settings.h"
#include "platform/shared/video_config.h"
#include "platform/shared/mod_characters.h"
#include "platform/shared/mod_events.h"
#include "platform/shared/mod_sprites.h"
#include "platform/shared/mod_audio.h"

extern void CompleteSave(SaveGame *save);

#define MAX_ASSET_OVERRIDES 1024
#define MAX_CAMERA_PATCHES  128
#define MAX_PALETTE_SWAPS   64
#define MAX_SAVE_PATCHES    64

typedef enum {
    SAVE_PATCH_TRIGGER_BOOT = 0,
    SAVE_PATCH_TRIGGER_NEW_GAME = 1,
} ModSavePatchTrigger;

typedef struct {
    ModSavePatchTrigger trigger;
    bool8 completeSave;
    bool8 unlockAllChao;
    bool8 hasUnlockedCharacters;
    u8 unlockedCharacters;
    bool8 hasUnlockedZones;
    u8 unlockedZones;
    bool8 hasChaoMask;
    u16 chaoMask;
    bool8 hasSpecialKeys;
    u8 specialKeys;
    bool8 hasUnlockedStagesMask;
    u8 unlockedStagesMask;
    bool8 hasCollectedEmeralds;
    u8 collectedEmeralds;
    bool8 hasUnlockFlags;
    u8 unlockFlags;
    bool8 hasCollectedMedalsMask;
    u8 collectedMedalsMask;
    bool8 hasLives;
    u8 lives;
} ModSavePatch;

typedef enum {
    ASSET_KIND_RAW = 0,
    ASSET_KIND_TILES_4BPP,
    ASSET_KIND_TILES_8BPP,
    ASSET_KIND_PALETTE,
    ASSET_KIND_WAVEDATA,
} ModAssetKind;

typedef struct {
    char key[256];
    char filePath[1024];
    ModAssetKind kind;
    void *data;
    size_t size;
    u16 *extraPalette;
    size_t extraPaletteSize;
} ModAssetEntry;

typedef struct {
    bool8 active;
    f32 speedScale;
    f32 jumpScale;
    f32 gravityScale;
    s32 maxSpeedOverride;
} ModPhysicsPatch;

typedef struct {
    u16 level;
    bool8 hasMinX;
    bool8 hasMaxX;
    bool8 hasMinY;
    bool8 hasMaxY;
    s32 minX;
    s32 maxX;
    s32 minY;
    s32 maxY;
} ModCameraBoundPatch;

typedef struct {
    bool8 isObj;
    u16 palId;
    u16 colors[16];
    u16 count;
} ModPaletteSwap;

typedef struct {
    ModInfo info;
    u8 loadState; /* LOAD_STATE_* while resolving dependencies */
} LoadedModSlot;

enum { LOAD_STATE_NONE = 0, LOAD_STATE_LOADING, LOAD_STATE_OK, LOAD_STATE_FAILED };

static LoadedModSlot sMods[MOD_MAX_MODS];
static int sModCount = 0;

static ModAssetEntry sAssets[MAX_ASSET_OVERRIDES];
static int sAssetCount = 0;

static ModPhysicsPatch sPhysicsPatch = { FALSE, 1.0f, 1.0f, 1.0f, 0 };
static ModCameraBoundPatch sCameraPatches[MAX_CAMERA_PATCHES];
static int sCameraPatchCount = 0;
static ModPaletteSwap sPaletteSwaps[MAX_PALETTE_SWAPS];
static int sPaletteSwapCount = 0;
static ModSavePatch sSavePatches[MAX_SAVE_PATCHES];
static int sSavePatchCount = 0;

static bool32 RegisterAssetOverrideInternal(const char *assetKey, const char *filePath, ModAssetKind kindHint);

static bool32 EndsWithCaseInsensitive(const char *str, const char *suffix)
{
    size_t slen = strlen(str);
    size_t xlen = strlen(suffix);
    if (slen < xlen) {
        return FALSE;
    }
    const char *a = str + slen - xlen;
    for (size_t i = 0; i < xlen; i++) {
        if (tolower((unsigned char)a[i]) != tolower((unsigned char)suffix[i])) {
            return FALSE;
        }
    }
    return TRUE;
}

u8 *ModUtil_ReadFile(const char *path, size_t *outSize)
{
    FILE *fp = fopen(path, "rb");
    if (fp == NULL) {
        return NULL;
    }
    if (fseek(fp, 0, SEEK_END) != 0) {
        fclose(fp);
        return NULL;
    }
    long sz = ftell(fp);
    if (sz < 0 || fseek(fp, 0, SEEK_SET) != 0) {
        fclose(fp);
        return NULL;
    }
    u8 *buf = (u8 *)malloc((size_t)sz + 1);
    if (buf == NULL) {
        fclose(fp);
        return NULL;
    }
    size_t got = fread(buf, 1, (size_t)sz, fp);
    fclose(fp);
    buf[got] = 0;
    if (outSize != NULL) {
        *outSize = got;
    }
    return buf;
}

bool32 ModUtil_LoadJascPal(const char *path, u16 *outColors, int maxColors, int *outCount)
{
    if (path == NULL || outColors == NULL || maxColors <= 0) {
        return FALSE;
    }
    size_t rawSize = 0;
    u8 *raw = ModUtil_ReadFile(path, &rawSize);
    if (raw == NULL) {
        return FALSE;
    }

    char *p = (char *)raw;
    char *line1 = p;
    char *nl = strchr(p, '\n');
    if (nl == NULL) {
        free(raw);
        return FALSE;
    }
    *nl = '\0';
    if (strncmp(line1, "JASC-PAL", 8) != 0) {
        free(raw);
        return FALSE;
    }

    p = nl + 1;
    nl = strchr(p, '\n');
    if (nl == NULL) {
        free(raw);
        return FALSE;
    }
    p = nl + 1; /* version line skipped */

    nl = strchr(p, '\n');
    int count = atoi(p);
    if (count <= 0 || count > 256 || nl == NULL) {
        free(raw);
        return FALSE;
    }
    p = nl + 1;

    int readCount = (count > maxColors) ? maxColors : count;
    int actual = 0;
    for (int i = 0; i < readCount; i++) {
        int r = 0, g = 0, b = 0;
        if (sscanf(p, "%d %d %d", &r, &g, &b) != 3) {
            break;
        }
        if (r < 0)
            r = 0;
        if (r > 255)
            r = 255;
        if (g < 0)
            g = 0;
        if (g > 255)
            g = 255;
        if (b < 0)
            b = 0;
        if (b > 255)
            b = 255;
        outColors[i] = RGB16((u16)(r >> 3), (u16)(g >> 3), (u16)(b >> 3));
        actual++;
        nl = strchr(p, '\n');
        if (nl == NULL) {
            break;
        }
        p = nl + 1;
    }

    free(raw);
    if (outCount != NULL) {
        *outCount = actual;
    }
    return actual > 0;
}

static bool32 LoadJascPalFile(const char *path, void **outData, size_t *outSize)
{
    u16 temp[256];
    int count = 0;
    if (!ModUtil_LoadJascPal(path, temp, 256, &count) || count <= 0) {
        return FALSE;
    }
    u16 *pal = (u16 *)calloc((size_t)count, sizeof(u16));
    if (pal == NULL) {
        return FALSE;
    }
    memcpy(pal, temp, (size_t)count * sizeof(u16));
    *outData = pal;
    *outSize = (size_t)count * sizeof(u16);
    return TRUE;
}

/* Decodes any PNG into palette indices. kindHint steers 4bpp/8bpp selection exactly as for tile assets. */
static bool32 DecodePngIndexed(const char *path, ModAssetKind kindHint, bool32 requireTileMultiple, u8 **outIndexed, u16 **outPalBuf, int *outPalColors,
                               u32 *outWidth, u32 *outHeight, bool32 *outIs8bpp)
{
    FILE *fp = fopen(path, "rb");
    if (fp == NULL) {
        return FALSE;
    }

    u8 sig[8];
    if (fread(sig, 1, 8, fp) != 8 || png_sig_cmp(sig, 0, 8) != 0) {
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
    u8 * volatile indexed = NULL;
    u16 * volatile palBuf = NULL;
    png_bytep * volatile rows = NULL;
    volatile png_uint_32 rowsHeight = 0;

    if (setjmp(png_jmpbuf(png))) {
        if (rows != NULL) {
            for (png_uint_32 y = 0; y < rowsHeight; y++) {
                free(rows[y]);
            }
            free(rows);
        }
        free(indexed);
        free(palBuf);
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

    if (width == 0 || height == 0 || width > 8192 || height > 8192
        || (requireTileMultiple && ((width % 8) != 0 || (height % 8) != 0))) {
        fprintf(stderr, "[MOD] PNG '%s' dimensions (%ux%u) are unsupported (tile assets must be multiples of 8).\n", path, (unsigned)width, (unsigned)height);
        png_destroy_read_struct(&png, &info, NULL);
        fclose(fp);
        return FALSE;
    }

    indexed = (u8 *)calloc((size_t)width * height, 1);
    palBuf = (u16 *)calloc(256, sizeof(u16));
    int palColors = 16;

    if (indexed == NULL || palBuf == NULL) {
        free(indexed);
        free(palBuf);
        png_destroy_read_struct(&png, &info, NULL);
        fclose(fp);
        return FALSE;
    }

    bool32 is8bpp = (kindHint == ASSET_KIND_TILES_8BPP);

    if (colorType == PNG_COLOR_TYPE_PALETTE) {
        if (bitDepth < 8) {
            png_set_packing(png);
        }
        png_colorp pngPal = NULL;
        int numPal = 0;
        if (png_get_PLTE(png, info, &pngPal, &numPal) == PNG_INFO_PLTE && pngPal != NULL) {
            palColors = (numPal > 256) ? 256 : numPal;
            for (int i = 0; i < palColors; i++) {
                palBuf[i] = RGB16((u16)(pngPal[i].red >> 3), (u16)(pngPal[i].green >> 3), (u16)(pngPal[i].blue >> 3));
            }
            if (palColors > 16 && kindHint != ASSET_KIND_TILES_4BPP) {
                is8bpp = TRUE;
            }
        }
        png_read_update_info(png, info);
        png_size_t rowBytes = png_get_rowbytes(png, info);
        rows = (png_bytep *)calloc(height, sizeof(png_bytep));
        rowsHeight = (rows != NULL) ? height : 0;
        for (png_uint_32 y = 0; y < rowsHeight; y++) {
            rows[y] = (png_bytep)malloc(rowBytes);
        }
        png_read_image(png, rows);
        for (png_uint_32 y = 0; y < rowsHeight; y++) {
            for (png_uint_32 x = 0; x < width; x++) {
                indexed[y * width + x] = rows[y][x];
            }
            free(rows[y]);
            rows[y] = NULL;
        }
        free(rows);
        rows = NULL;
        rowsHeight = 0;
    } else {
        if (bitDepth == 16)
            png_set_strip_16(png);
        if (colorType == PNG_COLOR_TYPE_GRAY || colorType == PNG_COLOR_TYPE_GRAY_ALPHA)
            png_set_gray_to_rgb(png);
        if (png_get_valid(png, info, PNG_INFO_tRNS))
            png_set_tRNS_to_alpha(png);
        if (colorType == PNG_COLOR_TYPE_RGB || colorType == PNG_COLOR_TYPE_GRAY)
            png_set_filler(png, 0xFF, PNG_FILLER_AFTER);
        png_read_update_info(png, info);

        png_size_t rowBytes = png_get_rowbytes(png, info);
        rows = (png_bytep *)calloc(height, sizeof(png_bytep));
        rowsHeight = (rows != NULL) ? height : 0;
        for (png_uint_32 y = 0; y < rowsHeight; y++) {
            rows[y] = (png_bytep)malloc(rowBytes);
        }
        png_read_image(png, rows);

        int maxPal = is8bpp ? 256 : 16;
        int usedColors = 1; /* index 0 reserved for transparent */
        palBuf[0] = 0;

        for (png_uint_32 y = 0; y < height; y++) {
            for (png_uint_32 x = 0; x < width; x++) {
                u8 r = rows[y][x * 4 + 0];
                u8 g = rows[y][x * 4 + 1];
                u8 b = rows[y][x * 4 + 2];
                u8 a = rows[y][x * 4 + 3];
                if (a < 128) {
                    indexed[y * width + x] = 0;
                    continue;
                }
                u16 c15 = RGB16((u16)(r >> 3), (u16)(g >> 3), (u16)(b >> 3));
                int found = -1;
                for (int p = 1; p < usedColors; p++) {
                    if (palBuf[p] == c15) {
                        found = p;
                        break;
                    }
                }
                if (found < 0) {
                    if (usedColors < maxPal) {
                        found = usedColors++;
                        palBuf[found] = c15;
                    } else if (!is8bpp && kindHint != ASSET_KIND_TILES_4BPP && usedColors < 256) {
                        is8bpp = TRUE;
                        maxPal = 256;
                        found = usedColors++;
                        palBuf[found] = c15;
                    } else {
                        /* Nearest color fallback */
                        int bestIdx = 1;
                        int bestDist = 0x7FFFFFFF;
                        for (int p = 1; p < usedColors; p++) {
                            int pr = (palBuf[p] & 0x1F) << 3;
                            int pg = ((palBuf[p] >> 5) & 0x1F) << 3;
                            int pb = ((palBuf[p] >> 10) & 0x1F) << 3;
                            int d = (r - pr) * (r - pr) + (g - pg) * (g - pg) + (b - pb) * (b - pb);
                            if (d < bestDist) {
                                bestDist = d;
                                bestIdx = p;
                            }
                        }
                        found = bestIdx;
                    }
                }
                indexed[y * width + x] = (u8)found;
            }
            free(rows[y]);
            rows[y] = NULL;
        }
        free(rows);
        rows = NULL;
        rowsHeight = 0;
        palColors = is8bpp ? 256 : 16;
    }

    png_destroy_read_struct(&png, &info, NULL);
    fclose(fp);

    *outIndexed = indexed;
    *outPalBuf = palBuf;
    *outPalColors = palColors;
    *outWidth = (u32)width;
    *outHeight = (u32)height;
    *outIs8bpp = is8bpp;
    return TRUE;
}

bool32 ModUtil_LoadPngIndexedStrict(const char *path, int bpp, ModImage *out, char *err, size_t errSize)
{
    if (err != NULL && errSize > 0) {
        err[0] = '\0';
    }
    if (path == NULL || out == NULL || (bpp != 4 && bpp != 8)) {
        if (err != NULL && errSize > 0) {
            snprintf(err, errSize, "bpp must be 4 or 8 (got %d)", bpp);
        }
        return FALSE;
    }
    memset(out, 0, sizeof(*out));

    FILE *fp = fopen(path, "rb");
    if (fp == NULL) {
        if (err != NULL && errSize > 0) {
            snprintf(err, errSize, "cannot open PNG '%s'", path);
        }
        return FALSE;
    }

    u8 sig[8];
    if (fread(sig, 1, 8, fp) != 8 || png_sig_cmp(sig, 0, 8) != 0) {
        if (err != NULL && errSize > 0) {
            snprintf(err, errSize, "'%s' is not a valid PNG", path);
        }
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
        if (err != NULL && errSize > 0 && err[0] == '\0') {
            snprintf(err, errSize, "libpng failed while decoding '%s'", path);
        }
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

    if (width == 0 || height == 0 || width > 8192 || height > 8192) {
        if (err != NULL && errSize > 0) {
            snprintf(err, errSize, "PNG '%s' dimensions %ux%u out of range (1..8192)", path, (unsigned)width, (unsigned)height);
        }
        png_destroy_read_struct(&png, &info, NULL);
        fclose(fp);
        return FALSE;
    }

    int maxColors = (bpp == 8) ? 256 : 16;
    indexed = (u8 *)calloc((size_t)width * height, 1);
    if (indexed == NULL) {
        png_destroy_read_struct(&png, &info, NULL);
        fclose(fp);
        return FALSE;
    }

    if (colorType == PNG_COLOR_TYPE_PALETTE) {
        if (bitDepth < 8) {
            png_set_packing(png);
        }
        png_colorp pngPal = NULL;
        int numPal = 0;
        int palCount = maxColors;
        if (png_get_PLTE(png, info, &pngPal, &numPal) == PNG_INFO_PLTE && pngPal != NULL) {
            palCount = (numPal > maxColors) ? maxColors : numPal;
            for (int i = 0; i < palCount; i++) {
                out->palette[i] = RGB16((u16)(pngPal[i].red >> 3), (u16)(pngPal[i].green >> 3), (u16)(pngPal[i].blue >> 3));
            }
        }
        out->paletteCount = palCount;
        png_read_update_info(png, info);
        png_size_t rowBytes = png_get_rowbytes(png, info);
        rows = (png_bytep *)calloc(height, sizeof(png_bytep));
        rowsHeight = (rows != NULL) ? height : 0;
        for (png_uint_32 y = 0; y < rowsHeight; y++) {
            rows[y] = (png_bytep)malloc(rowBytes);
            if (rows[y] == NULL) {
                longjmp(png_jmpbuf(png), 1);
            }
        }
        png_read_image(png, rows);
        int badIdx = -1;
        for (png_uint_32 y = 0; y < rowsHeight; y++) {
            for (png_uint_32 x = 0; x < width; x++) {
                u8 px = rows[y][x];
                if (bpp == 4 && px >= 16 && badIdx < 0) {
                    badIdx = (int)px;
                }
                indexed[(size_t)y * width + x] = px;
            }
            free(rows[y]);
            rows[y] = NULL;
        }
        free(rows);
        rows = NULL;
        rowsHeight = 0;
        if (badIdx >= 0) {
            if (err != NULL && errSize > 0) {
                snprintf(err, errSize, "indexed PNG '%s' uses palette index %d, exceeding %dbpp limit (0..%d)", path, badIdx, bpp,
                         maxColors - 1);
            }
            free(indexed);
            png_destroy_read_struct(&png, &info, NULL);
            fclose(fp);
            return FALSE;
        }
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
        rowsHeight = (rows != NULL) ? height : 0;
        for (png_uint_32 y = 0; y < rowsHeight; y++) {
            rows[y] = (png_bytep)malloc(rowBytes);
            if (rows[y] == NULL) {
                longjmp(png_jmpbuf(png), 1);
            }
        }
        png_read_image(png, rows);

        int usedColors = 1; /* index 0 = transparent */
        out->palette[0] = 0;
        bool32 overflowed = FALSE;
        for (png_uint_32 y = 0; y < rowsHeight; y++) {
            for (png_uint_32 x = 0; x < width && !overflowed; x++) {
                u8 r = rows[y][x * 4 + 0];
                u8 g = rows[y][x * 4 + 1];
                u8 b = rows[y][x * 4 + 2];
                u8 a = rows[y][x * 4 + 3];
                if (a < 128) {
                    indexed[(size_t)y * width + x] = 0;
                    continue;
                }
                u16 c15 = RGB16((u16)(r >> 3), (u16)(g >> 3), (u16)(b >> 3));
                int found = -1;
                for (int p = 1; p < usedColors; p++) {
                    if (out->palette[p] == c15) {
                        found = p;
                        break;
                    }
                }
                if (found < 0) {
                    if (usedColors >= maxColors) {
                        overflowed = TRUE;
                        break;
                    }
                    found = usedColors++;
                    out->palette[found] = c15;
                }
                indexed[(size_t)y * width + x] = (u8)found;
            }
            free(rows[y]);
            rows[y] = NULL;
        }
        free(rows);
        rows = NULL;
        rowsHeight = 0;
        if (overflowed) {
            if (err != NULL && errSize > 0) {
                snprintf(err, errSize, "PNG '%s' has more than %d opaque colours for bpp=%d (use bpp=8 or fewer colours)", path,
                         maxColors - 1, bpp);
            }
            free(indexed);
            png_destroy_read_struct(&png, &info, NULL);
            fclose(fp);
            return FALSE;
        }
        out->paletteCount = maxColors;
    }

    png_destroy_read_struct(&png, &info, NULL);
    fclose(fp);

    out->width = (u32)width;
    out->height = (u32)height;
    out->pixels = indexed;
    return TRUE;
}

bool32 ModUtil_LoadPngIndexed(const char *path, int maxColors, ModImage *out)
{
    u8 *indexed = NULL;
    u16 *palBuf = NULL;
    int palColors = 0;
    bool32 is8bpp = FALSE;
    if (out == NULL) {
        return FALSE;
    }
    memset(out, 0, sizeof(*out));
    if (!DecodePngIndexed(path, (maxColors > 16) ? ASSET_KIND_TILES_8BPP : ASSET_KIND_TILES_4BPP, FALSE, &indexed, &palBuf, &palColors,
                          &out->width, &out->height, &is8bpp)) {
        return FALSE;
    }
    if (maxColors <= 16) {
        size_t n = (size_t)out->width * out->height;
        for (size_t i = 0; i < n; i++) {
            indexed[i] &= 0xF;
        }
        if (palColors > 16) {
            palColors = 16;
        }
    }
    out->pixels = indexed;
    out->paletteCount = palColors;
    memcpy(out->palette, palBuf, (size_t)palColors * sizeof(u16));
    free(palBuf);
    return TRUE;
}

void ModUtil_FreeImage(ModImage *img)
{
    if (img != NULL) {
        free(img->pixels);
        memset(img, 0, sizeof(*img));
    }
}

static bool32 LoadPngFileAsGba(const char *path, ModAssetKind kindHint, void **outTiles, size_t *outTileSize, u16 **outPal, size_t *outPalSize)
{
    u8 *indexed = NULL;
    u16 *palBuf = NULL;
    int palColors = 16;
    u32 width = 0;
    u32 height = 0;
    bool32 is8bpp = FALSE;
    if (!DecodePngIndexed(path, kindHint, TRUE, &indexed, &palBuf, &palColors, &width, &height, &is8bpp)) {
        return FALSE;
    }

    /* Convert linear indexed pixels into GBA 8x8 tiled layout */
    u32 tilesX = width / 8;
    u32 tilesY = height / 8;
    u32 totalTiles = tilesX * tilesY;
    size_t tileSize = is8bpp ? TILE_SIZE_8BPP : TILE_SIZE_4BPP;
    size_t outBytes = totalTiles * tileSize;
    u8 *tiled = (u8 *)calloc(outBytes, 1);
    if (tiled == NULL) {
        free(indexed);
        free(palBuf);
        return FALSE;
    }

    for (u32 ty = 0; ty < tilesY; ty++) {
        for (u32 tx = 0; tx < tilesX; tx++) {
            u32 tileIdx = ty * tilesX + tx;
            u8 *dstTile = tiled + tileIdx * tileSize;
            for (u32 py = 0; py < 8; py++) {
                for (u32 px = 0; px < 8; px++) {
                    u8 idx = indexed[(ty * 8 + py) * width + (tx * 8 + px)];
                    if (is8bpp) {
                        dstTile[py * 8 + px] = idx;
                    } else {
                        u32 byteOff = py * 4 + (px / 2);
                        if (px & 1) {
                            dstTile[byteOff] |= (u8)((idx & 0xF) << 4);
                        } else {
                            dstTile[byteOff] |= (u8)(idx & 0xF);
                        }
                    }
                }
            }
        }
    }

    free(indexed);
    *outTiles = tiled;
    *outTileSize = outBytes;
    if (outPal != NULL && outPalSize != NULL) {
        *outPal = palBuf;
        *outPalSize = (size_t)palColors * sizeof(u16);
    } else {
        free(palBuf);
    }
    return TRUE;
}

static u16 ReadLE16(const u8 *p) { return (u16)(p[0] | (p[1] << 8)); }
static u32 ReadLE32(const u8 *p) { return (u32)(p[0] | (p[1] << 8) | (p[2] << 16) | (p[3] << 24)); }
static u16 ReadBE16(const u8 *p) { return (u16)((p[0] << 8) | p[1]); }
static u32 ReadBE32(const u8 *p) { return (u32)((p[0] << 24) | (p[1] << 16) | (p[2] << 8) | p[3]); }

static struct WaveData *CreateWaveDataFromSamples(u32 sampleRate, const s8 *samples, u32 numSamples)
{
    struct WaveData *wd = (struct WaveData *)malloc(sizeof(struct WaveData) + numSamples);
    if (wd == NULL) {
        return NULL;
    }
    wd->type = 0;
    wd->status = 0;
    wd->freq = sampleRate * 1024u;
    wd->loopStart = 0;
    wd->size = numSamples;
    memcpy(wd->data, samples, numSamples);
    wd->data[numSamples] = 0;
    return wd;
}

static bool32 LoadWavAsWaveData(const char *path, void **outData, size_t *outSize)
{
    size_t rawSize = 0;
    u8 *raw = ModUtil_ReadFile(path, &rawSize);
    if (raw == NULL || rawSize < 44) {
        free(raw);
        return FALSE;
    }
    if (memcmp(raw, "RIFF", 4) != 0 || memcmp(raw + 8, "WAVE", 4) != 0) {
        free(raw);
        return FALSE;
    }

    u16 channels = 1;
    u32 sampleRate = 13379;
    u16 bitsPerSample = 8;
    const u8 *pcmPtr = NULL;
    u32 pcmBytes = 0;

    size_t off = 12;
    while (off + 8 <= rawSize) {
        const u8 *chunk = raw + off;
        u32 chunkSize = ReadLE32(chunk + 4);
        if (off + 8 + chunkSize > rawSize) {
            break;
        }
        if (memcmp(chunk, "fmt ", 4) == 0 && chunkSize >= 16) {
            channels = ReadLE16(chunk + 10);
            sampleRate = ReadLE32(chunk + 12);
            bitsPerSample = ReadLE16(chunk + 22);
        } else if (memcmp(chunk, "data", 4) == 0) {
            pcmPtr = chunk + 8;
            pcmBytes = chunkSize;
        }
        off += 8 + ((chunkSize + 1) & ~1u);
    }

    if (pcmPtr == NULL || channels == 0 || (bitsPerSample != 8 && bitsPerSample != 16)) {
        free(raw);
        return FALSE;
    }

    u32 bytesPerFrame = (u32)channels * (bitsPerSample / 8);
    u32 numSamples = pcmBytes / bytesPerFrame;
    s8 *samples = (s8 *)malloc(numSamples + 1);
    if (samples == NULL) {
        free(raw);
        return FALSE;
    }

    for (u32 i = 0; i < numSamples; i++) {
        const u8 *frame = pcmPtr + i * bytesPerFrame;
        if (bitsPerSample == 8) {
            samples[i] = (s8)((int)frame[0] - 128);
        } else {
            s16 s = (s16)ReadLE16(frame);
            samples[i] = (s8)(s >> 8);
        }
    }

    struct WaveData *wd = CreateWaveDataFromSamples(sampleRate, samples, numSamples);
    free(samples);
    free(raw);
    if (wd == NULL) {
        return FALSE;
    }
    *outData = wd;
    *outSize = sizeof(struct WaveData) + numSamples;
    return TRUE;
}

static bool32 LoadAifAsWaveData(const char *path, void **outData, size_t *outSize)
{
    size_t rawSize = 0;
    u8 *raw = ModUtil_ReadFile(path, &rawSize);
    if (raw == NULL || rawSize < 54) {
        free(raw);
        return FALSE;
    }
    if (memcmp(raw, "FORM", 4) != 0 || memcmp(raw + 8, "AIFF", 4) != 0) {
        free(raw);
        return FALSE;
    }

    u16 channels = 1;
    u32 numFrames = 0;
    u16 bitsPerSample = 8;
    u32 sampleRate = 13379;
    const u8 *ssndPtr = NULL;
    u32 ssndBytes = 0;

    size_t off = 12;
    while (off + 8 <= rawSize) {
        const u8 *chunk = raw + off;
        u32 chunkSize = ReadBE32(chunk + 4);
        if (off + 8 + chunkSize > rawSize) {
            break;
        }
        if (memcmp(chunk, "COMM", 4) == 0 && chunkSize >= 18) {
            channels = ReadBE16(chunk + 8);
            numFrames = ReadBE32(chunk + 10);
            bitsPerSample = ReadBE16(chunk + 14);
            /* Parse 80-bit IEEE 754 extended float sample rate */
            u16 exp = (u16)(ReadBE16(chunk + 16) & 0x7FFF);
            u64 mant = ((u64)ReadBE32(chunk + 18) << 32) | ReadBE32(chunk + 22);
            if (exp >= 16383 && exp < 16415) {
                sampleRate = (u32)(mant >> (63 - (exp - 16383)));
            }
        } else if (memcmp(chunk, "SSND", 4) == 0 && chunkSize >= 8) {
            u32 dataOffset = ReadBE32(chunk + 8);
            if (8 + dataOffset <= chunkSize) {
                ssndPtr = chunk + 16 + dataOffset;
                ssndBytes = chunkSize - 8 - dataOffset;
            }
        }
        off += 8 + ((chunkSize + 1) & ~1u);
    }

    if (ssndPtr == NULL || channels == 0 || (bitsPerSample != 8 && bitsPerSample != 16)) {
        free(raw);
        return FALSE;
    }

    u32 bytesPerFrame = (u32)channels * (bitsPerSample / 8);
    u32 maxFrames = ssndBytes / bytesPerFrame;
    if (numFrames == 0 || numFrames > maxFrames) {
        numFrames = maxFrames;
    }

    s8 *samples = (s8 *)malloc(numFrames + 1);
    if (samples == NULL) {
        free(raw);
        return FALSE;
    }

    for (u32 i = 0; i < numFrames; i++) {
        const u8 *frame = ssndPtr + i * bytesPerFrame;
        if (bitsPerSample == 8) {
            samples[i] = (s8)frame[0];
        } else {
            s16 s = (s16)ReadBE16(frame);
            samples[i] = (s8)(s >> 8);
        }
    }

    struct WaveData *wd = CreateWaveDataFromSamples(sampleRate, samples, numFrames);
    free(samples);
    free(raw);
    if (wd == NULL) {
        return FALSE;
    }
    *outData = wd;
    *outSize = sizeof(struct WaveData) + numFrames;
    return TRUE;
}

static bool32 LoadAssetBuffer(const char *filePath, ModAssetKind kindHint, ModAssetEntry *entry)
{
    void *data = NULL;
    size_t size = 0;
    u16 *extraPal = NULL;
    size_t extraPalSize = 0;
    ModAssetKind resolvedKind = kindHint;

    if (EndsWithCaseInsensitive(filePath, ".png")) {
        if (!LoadPngFileAsGba(filePath, kindHint, &data, &size, &extraPal, &extraPalSize)) {
            return FALSE;
        }
        if (kindHint == ASSET_KIND_PALETTE) {
            free(data);
            data = extraPal;
            size = extraPalSize;
            extraPal = NULL;
            extraPalSize = 0;
            resolvedKind = ASSET_KIND_PALETTE;
        } else {
            resolvedKind = (kindHint == ASSET_KIND_TILES_8BPP) ? ASSET_KIND_TILES_8BPP : ASSET_KIND_TILES_4BPP;
        }
    } else if (EndsWithCaseInsensitive(filePath, ".pal")) {
        if (!LoadJascPalFile(filePath, &data, &size)) {
            return FALSE;
        }
        resolvedKind = ASSET_KIND_PALETTE;
    } else if (EndsWithCaseInsensitive(filePath, ".wav")) {
        if (!LoadWavAsWaveData(filePath, &data, &size)) {
            return FALSE;
        }
        resolvedKind = ASSET_KIND_WAVEDATA;
    } else if (EndsWithCaseInsensitive(filePath, ".aif") || EndsWithCaseInsensitive(filePath, ".aiff")) {
        if (!LoadAifAsWaveData(filePath, &data, &size)) {
            return FALSE;
        }
        resolvedKind = ASSET_KIND_WAVEDATA;
    } else {
        data = ModUtil_ReadFile(filePath, &size);
        if (data == NULL) {
            return FALSE;
        }
        if (EndsWithCaseInsensitive(filePath, ".gbapal"))
            resolvedKind = ASSET_KIND_PALETTE;
        else if (EndsWithCaseInsensitive(filePath, ".4bpp"))
            resolvedKind = ASSET_KIND_TILES_4BPP;
        else if (EndsWithCaseInsensitive(filePath, ".8bpp"))
            resolvedKind = ASSET_KIND_TILES_8BPP;
    }

    entry->data = data;
    entry->size = size;
    entry->extraPalette = extraPal;
    entry->extraPaletteSize = extraPalSize;
    entry->kind = resolvedKind;
    return TRUE;
}

static bool32 RegisterAssetOverrideInternal(const char *assetKey, const char *filePath, ModAssetKind kindHint)
{
    if (assetKey == NULL || filePath == NULL) {
        return FALSE;
    }

    ModAssetEntry temp;
    memset(&temp, 0, sizeof(temp));
    if (!LoadAssetBuffer(filePath, kindHint, &temp)) {
        fprintf(stderr, "[MOD] Failed to load asset override '%s' from '%s'\n", assetKey, filePath);
        return FALSE;
    }

    /* Update existing key if higher-priority mod overrides earlier mod */
    for (int i = 0; i < sAssetCount; i++) {
        if (strcmp(sAssets[i].key, assetKey) == 0) {
            free(sAssets[i].data);
            free(sAssets[i].extraPalette);
            snprintf(sAssets[i].filePath, sizeof(sAssets[i].filePath), "%s", filePath);
            sAssets[i].data = temp.data;
            sAssets[i].size = temp.size;
            sAssets[i].extraPalette = temp.extraPalette;
            sAssets[i].extraPaletteSize = temp.extraPaletteSize;
            sAssets[i].kind = temp.kind;
            return TRUE;
        }
    }

    if (sAssetCount >= MAX_ASSET_OVERRIDES) {
        free(temp.data);
        free(temp.extraPalette);
        return FALSE;
    }

    snprintf(sAssets[sAssetCount].key, sizeof(sAssets[sAssetCount].key), "%s", assetKey);
    snprintf(sAssets[sAssetCount].filePath, sizeof(sAssets[sAssetCount].filePath), "%s", filePath);
    sAssets[sAssetCount].data = temp.data;
    sAssets[sAssetCount].size = temp.size;
    sAssets[sAssetCount].extraPalette = temp.extraPalette;
    sAssets[sAssetCount].extraPaletteSize = temp.extraPaletteSize;
    sAssets[sAssetCount].kind = temp.kind;
    sAssetCount++;
    return TRUE;
}

static const ModAssetEntry *FindAssetEntry(const char *key)
{
    for (int i = 0; i < sAssetCount; i++) {
        if (strcmp(sAssets[i].key, key) == 0) {
            return &sAssets[i];
        }
    }
    return NULL;
}

static void StripExtension(const char *in, char *out, size_t outSize)
{
    snprintf(out, outSize, "%s", in);
    char *dot = strrchr(out, '.');
    if (dot != NULL) {
        *dot = '\0';
    }
}

static void ScanModAssetsRecursive(const char *rootAssetsDir, const char *relSubDir)
{
    char fullDir[1024];
    if (relSubDir[0] != '\0') {
        snprintf(fullDir, sizeof(fullDir), "%s/%s", rootAssetsDir, relSubDir);
    } else {
        snprintf(fullDir, sizeof(fullDir), "%s", rootAssetsDir);
    }

    DIR *dir = opendir(fullDir);
    if (dir == NULL) {
        return;
    }

    struct dirent *ent;
    while ((ent = readdir(dir)) != NULL) {
        if (ent->d_name[0] == '.') {
            continue;
        }
        char childRel[512];
        char childFull[1024];
        if (relSubDir[0] != '\0') {
            snprintf(childRel, sizeof(childRel), "%s/%s", relSubDir, ent->d_name);
        } else {
            snprintf(childRel, sizeof(childRel), "%s", ent->d_name);
        }
        snprintf(childFull, sizeof(childFull), "%s/%s", rootAssetsDir, childRel);

        struct stat st;
        if (stat(childFull, &st) != 0) {
            continue;
        }
        if (S_ISDIR(st.st_mode)) {
            ScanModAssetsRecursive(rootAssetsDir, childRel);
        } else if (S_ISREG(st.st_mode)) {
            char key[256];
            StripExtension(childRel, key, sizeof(key));
            ModAssetKind hint = ASSET_KIND_RAW;
            if (strncmp(key, "sprites/palettes/", 17) == 0 || strstr(key, "_pal") != NULL) {
                hint = ASSET_KIND_PALETTE;
            } else if (strncmp(key, "sprites/tiles_8bpp/", 19) == 0) {
                hint = ASSET_KIND_TILES_8BPP;
            } else if (strncmp(key, "sprites/tiles_4bpp/", 19) == 0) {
                hint = ASSET_KIND_TILES_4BPP;
            }
            RegisterAssetOverrideInternal(key, childFull, hint);
        }
    }
    closedir(dir);
}

/* One side of a "song_remaps" entry: a cue name, or a number (as a JSON number, or as digits in a key). */
static int SongRemapCue(const char *key, const JsonValue *value)
{
    double number = -1;
    if (value != NULL && value->type == JSON_NUMBER) {
        number = value->numVal;
    } else {
        const char *text = (key != NULL) ? key : (value != NULL && value->type == JSON_STRING) ? value->strVal : NULL;
        char *end = NULL;
        if (text == NULL || text[0] == '\0') {
            return MOD_AUDIO_NO_CUE;
        }
        number = strtod(text, &end);
        if (end == text || *end != '\0') {
            /* the cue that plays instead may be one a mod registers later: its name is reserved */
            return (key != NULL) ? ModAudio_FindCue(text) : ModAudio_ReserveCue(text, -1, "\"song_remaps\"");
        }
    }
    if (number < 0 || number >= ModAudio_CueCount() || number != (double)(int)number || !ModAudio_GetCueInfo((int)number, NULL)) {
        return MOD_AUDIO_NO_CUE;
    }
    return (int)number;
}

static void ApplyPatchesJson(const char *patchesPath, const char *modId)
{
    JsonValue *root = Json_ParseFile(patchesPath);
    if (root == NULL) {
        return;
    }

    JsonValue *phys = Json_Get(root, "physics");
    if (phys != NULL && phys->type == JSON_OBJECT) {
        sPhysicsPatch.speedScale = (f32)Json_GetNumber(phys, "speed_scale", (double)sPhysicsPatch.speedScale);
        sPhysicsPatch.jumpScale = (f32)Json_GetNumber(phys, "jump_scale", (double)sPhysicsPatch.jumpScale);
        sPhysicsPatch.gravityScale = (f32)Json_GetNumber(phys, "gravity_scale", (double)sPhysicsPatch.gravityScale);
        sPhysicsPatch.maxSpeedOverride = Json_GetInt(phys, "max_speed_override", sPhysicsPatch.maxSpeedOverride);
        if (fabsf(sPhysicsPatch.speedScale - 1.0f) > 0.001f || fabsf(sPhysicsPatch.jumpScale - 1.0f) > 0.001f
            || fabsf(sPhysicsPatch.gravityScale - 1.0f) > 0.001f || sPhysicsPatch.maxSpeedOverride != 0) {
            sPhysicsPatch.active = TRUE;
        }
    }

    JsonValue *camBounds = Json_Get(root, "camera_bounds");
    if (camBounds != NULL && camBounds->type == JSON_ARRAY) {
        for (size_t i = 0; i < camBounds->count && sCameraPatchCount < MAX_CAMERA_PATCHES; i++) {
            JsonValue *item = camBounds->items[i];
            if (item != NULL && item->type == JSON_OBJECT) {
                ModCameraBoundPatch *p = &sCameraPatches[sCameraPatchCount++];
                memset(p, 0, sizeof(*p));
                p->level = (u16)Json_GetInt(item, "level", 0);
                if (Json_Get(item, "min_x") != NULL) {
                    p->hasMinX = TRUE;
                    p->minX = Json_GetInt(item, "min_x", 0);
                }
                if (Json_Get(item, "max_x") != NULL) {
                    p->hasMaxX = TRUE;
                    p->maxX = Json_GetInt(item, "max_x", 0);
                }
                if (Json_Get(item, "min_y") != NULL) {
                    p->hasMinY = TRUE;
                    p->minY = Json_GetInt(item, "min_y", 0);
                }
                if (Json_Get(item, "max_y") != NULL) {
                    p->hasMaxY = TRUE;
                    p->maxY = Json_GetInt(item, "max_y", 0);
                }
            }
        }
    }

    /* "song_remaps": { "<cue>": <cue>, ... } - each side is a cue name or a number. The way to
     * replace a sound without a script: the entries belong to this mod, the first mod to remap
     * a cue keeps it, and a scripted sa3.audio.replace comes before any of them (mod_audio.h,
     * "replacement"). */
    JsonValue *songRemaps = Json_Get(root, "song_remaps");
    if (songRemaps != NULL && songRemaps->type == JSON_OBJECT) {
        for (size_t i = 0; i < songRemaps->count; i++) {
            const JsonValue *to = songRemaps->items[i];
            int fromCue = SongRemapCue(songRemaps->keys[i], NULL);
            int toCue = SongRemapCue(NULL, to);
            if (fromCue == MOD_AUDIO_NO_CUE || toCue == MOD_AUDIO_NO_CUE) {
                fprintf(stderr, "[MOD] %s: song_remaps \"%s\": the %s is not a sound cue (a cue name or a number); entry ignored\n", patchesPath,
                        songRemaps->keys[i], (fromCue == MOD_AUDIO_NO_CUE) ? "key" : "value");
                continue;
            }
            if (fromCue == toCue || !ModAudio_AddRemap(modId, fromCue, toCue)) {
                fprintf(stderr, "[MOD] %s: song_remaps \"%s\": a cue cannot be remapped to itself; entry ignored\n", patchesPath,
                        songRemaps->keys[i]);
            }
        }
    }

    JsonValue *palSwaps = Json_Get(root, "palette_swaps");
    if (palSwaps != NULL && palSwaps->type == JSON_OBJECT) {
        for (size_t i = 0; i < palSwaps->count && sPaletteSwapCount < MAX_PALETTE_SWAPS; i++) {
            const char *k = palSwaps->keys[i];
            JsonValue *arr = palSwaps->items[i];
            if (arr != NULL && arr->type == JSON_ARRAY) {
                bool8 isObj = (strncmp(k, "obj_pal_", 8) == 0);
                bool8 isBg = (strncmp(k, "bg_pal_", 7) == 0);
                if (isObj || isBg) {
                    ModPaletteSwap *sw = &sPaletteSwaps[sPaletteSwapCount++];
                    sw->isObj = isObj;
                    sw->palId = (u16)atoi(k + (isObj ? 8 : 7));
                    sw->count = (u16)((arr->count > 16) ? 16 : arr->count);
                    for (u16 c = 0; c < sw->count; c++) {
                        if (arr->items[c] != NULL && arr->items[c]->type == JSON_NUMBER) {
                            sw->colors[c] = (u16)arr->items[c]->numVal;
                        } else {
                            sw->colors[c] = 0;
                        }
                    }
                }
            }
        }
    }

    JsonValue *savePatches = Json_Get(root, "save_patches");
    if (savePatches != NULL && savePatches->type == JSON_ARRAY) {
        for (size_t i = 0; i < savePatches->count && sSavePatchCount < MAX_SAVE_PATCHES; i++) {
            JsonValue *item = savePatches->items[i];
            if (item == NULL || item->type != JSON_OBJECT) {
                continue;
            }
            ModSavePatch *sp = &sSavePatches[sSavePatchCount++];
            memset(sp, 0, sizeof(*sp));
            const char *trig = Json_GetString(item, "trigger", "on_boot_or_load");
            if (strcmp(trig, "on_new_game") == 0 || strcmp(trig, "new_game") == 0) {
                sp->trigger = SAVE_PATCH_TRIGGER_NEW_GAME;
            } else {
                sp->trigger = SAVE_PATCH_TRIGGER_BOOT;
            }
            sp->completeSave = Json_GetBool(item, "complete_save", FALSE) ? TRUE : FALSE;
            sp->unlockAllChao = Json_GetBool(item, "unlock_all_chao", FALSE) ? TRUE : FALSE;
            if (Json_Get(item, "unlocked_characters") != NULL) {
                sp->hasUnlockedCharacters = TRUE;
                sp->unlockedCharacters = (u8)Json_GetInt(item, "unlocked_characters", 0);
            }
            if (Json_Get(item, "unlocked_zones") != NULL) {
                sp->hasUnlockedZones = TRUE;
                sp->unlockedZones = (u8)Json_GetInt(item, "unlocked_zones", 1);
            }
            if (Json_Get(item, "chao_mask") != NULL) {
                sp->hasChaoMask = TRUE;
                sp->chaoMask = (u16)Json_GetInt(item, "chao_mask", 0);
            }
            if (Json_Get(item, "special_keys") != NULL) {
                sp->hasSpecialKeys = TRUE;
                sp->specialKeys = (u8)Json_GetInt(item, "special_keys", 0);
            }
            if (Json_Get(item, "unlocked_stages_mask") != NULL) {
                sp->hasUnlockedStagesMask = TRUE;
                sp->unlockedStagesMask = (u8)Json_GetInt(item, "unlocked_stages_mask", 0);
            }
            if (Json_Get(item, "collected_emeralds") != NULL) {
                sp->hasCollectedEmeralds = TRUE;
                sp->collectedEmeralds = (u8)Json_GetInt(item, "collected_emeralds", 0);
            }
            if (Json_Get(item, "unlock_flags") != NULL) {
                sp->hasUnlockFlags = TRUE;
                sp->unlockFlags = (u8)Json_GetInt(item, "unlock_flags", 0);
            }
            if (Json_Get(item, "collected_medals_mask") != NULL) {
                sp->hasCollectedMedalsMask = TRUE;
                sp->collectedMedalsMask = (u8)Json_GetInt(item, "collected_medals_mask", 0);
            }
            if (Json_Get(item, "lives") != NULL) {
                sp->hasLives = TRUE;
                sp->lives = (u8)Json_GetInt(item, "lives", 2);
            }
        }
    }

    Json_Free(root);
}

/* ---------- Minimal Zero-Dependency ZIP Reader (uses system libz) ---------- */

typedef struct {
    char name[512];
    u16 method;
    u32 compSize;
    u32 uncompSize;
    u32 localHeaderOffset;
} ZipEntryMeta;

static bool32 IsSafeZipPath(const char *rawName, size_t len, char *outName, size_t outSize)
{
    if (rawName == NULL || len == 0 || len >= outSize) {
        return FALSE;
    }
    memcpy(outName, rawName, len);
    outName[len] = '\0';
    for (size_t i = 0; i < len; i++) {
        if (outName[i] == '\\') {
            outName[i] = '/';
        }
    }
    while (outName[0] == '/') {
        memmove(outName, outName + 1, strlen(outName));
    }
    if (outName[0] == '\0' || outName[strlen(outName) - 1] == '/') {
        return FALSE;
    }
    if (strncmp(outName, "__MACOSX/", 9) == 0 || strcmp(outName, ".DS_Store") == 0
        || strstr(outName, "/.DS_Store") != NULL) {
        return FALSE;
    }
    {
        const char *segStart = outName;
        for (const char *p = outName;; p++) {
            if (*p == '/' || *p == '\0') {
                size_t segLen = (size_t)(p - segStart);
                if (segLen == 0 || (segLen == 1 && segStart[0] == '.')
                    || (segLen == 2 && segStart[0] == '.' && segStart[1] == '.')) {
                    return FALSE;
                }
                if (*p == '\0') {
                    break;
                }
                segStart = p + 1;
            } else if ((unsigned char)*p < 0x20u) {
                return FALSE;
            }
        }
    }
    return TRUE;
}

static bool32 ZipParseDirectory(const u8 *zipData, size_t zipSize, ZipEntryMeta **outEntries, int *outCount)
{
    *outEntries = NULL;
    *outCount = 0;
    if (zipData == NULL || zipSize < 22) {
        return FALSE;
    }

    size_t minOff = (zipSize > 65557u) ? (zipSize - 65557u) : 0;
    size_t eocdOff = (size_t)-1;
    for (size_t i = zipSize - 22;; i--) {
        if (zipData[i] == 0x50 && zipData[i + 1] == 0x4B && zipData[i + 2] == 0x05 && zipData[i + 3] == 0x06) {
            u16 commentLen = ReadLE16(zipData + i + 20);
            if (i + 22 + commentLen == zipSize) {
                eocdOff = i;
                break;
            }
        }
        if (i == minOff) {
            break;
        }
    }
    if (eocdOff == (size_t)-1) {
        return FALSE;
    }

    u16 totalEntries = ReadLE16(zipData + eocdOff + 10);
    u32 cdSize = ReadLE32(zipData + eocdOff + 12);
    u32 cdOffset = ReadLE32(zipData + eocdOff + 16);
    if ((u64)cdOffset + cdSize > zipSize || totalEntries == 0) {
        return (totalEntries == 0);
    }

    ZipEntryMeta *entries = (ZipEntryMeta *)calloc(totalEntries, sizeof(ZipEntryMeta));
    if (entries == NULL) {
        return FALSE;
    }

    int count = 0;
    size_t cur = cdOffset;
    size_t cdEnd = (size_t)cdOffset + cdSize;
    for (u32 i = 0; i < (u32)totalEntries && cur + 46 <= cdEnd; i++) {
        if (ReadLE32(zipData + cur) != 0x02014B50u) {
            break;
        }
        u16 method = ReadLE16(zipData + cur + 10);
        u32 compSize = ReadLE32(zipData + cur + 20);
        u32 uncompSize = ReadLE32(zipData + cur + 24);
        u16 nameLen = ReadLE16(zipData + cur + 28);
        u16 extraLen = ReadLE16(zipData + cur + 30);
        u16 commentLen = ReadLE16(zipData + cur + 32);
        u32 localOff = ReadLE32(zipData + cur + 42);
        if (cur + 46 + nameLen + extraLen + commentLen > cdEnd) {
            break;
        }
        char safeName[512];
        if (IsSafeZipPath((const char *)(zipData + cur + 46), nameLen, safeName, sizeof(safeName))) {
            snprintf(entries[count].name, sizeof(entries[count].name), "%s", safeName);
            entries[count].method = method;
            entries[count].compSize = compSize;
            entries[count].uncompSize = uncompSize;
            entries[count].localHeaderOffset = localOff;
            count++;
        }
        cur += 46 + nameLen + extraLen + commentLen;
    }

    /* Normalize single top-level wrapper folder if present (e.g. my_mod/mod.json -> mod.json) */
    if (count > 0) {
        const char *slash0 = strchr(entries[0].name, '/');
        if (slash0 != NULL && slash0 > entries[0].name) {
            size_t prefixLen = (size_t)(slash0 - entries[0].name) + 1;
            bool32 allShare = TRUE;
            for (int i = 0; i < count; i++) {
                if (strncmp(entries[i].name, entries[0].name, prefixLen) != 0 || entries[i].name[prefixLen] == '\0') {
                    allShare = FALSE;
                    break;
                }
            }
            if (allShare) {
                for (int i = 0; i < count; i++) {
                    memmove(entries[i].name, entries[i].name + prefixLen, strlen(entries[i].name + prefixLen) + 1);
                }
            }
        }
    }

    *outEntries = entries;
    *outCount = count;
    return TRUE;
}

static u8 *ZipDecompressEntry(const u8 *zipData, size_t zipSize, const ZipEntryMeta *e, size_t *outSize)
{
    if (e->localHeaderOffset + 30u > zipSize) {
        return NULL;
    }
    const u8 *lh = zipData + e->localHeaderOffset;
    if (ReadLE32(lh) != 0x04034B50u) {
        return NULL;
    }
    u16 lhNameLen = ReadLE16(lh + 26);
    u16 lhExtraLen = ReadLE16(lh + 28);
    size_t dataOff = (size_t)e->localHeaderOffset + 30u + lhNameLen + lhExtraLen;
    if (dataOff + e->compSize > zipSize) {
        return NULL;
    }
    /* Guard against absurdly large uncompressed claims (>64 MiB) */
    if (e->uncompSize > (64u * 1024u * 1024u)) {
        return NULL;
    }

    u8 *out = (u8 *)malloc((size_t)e->uncompSize + 1u);
    if (out == NULL) {
        return NULL;
    }

    if (e->method == 0) {
        if (e->compSize != e->uncompSize) {
            free(out);
            return NULL;
        }
        memcpy(out, zipData + dataOff, e->uncompSize);
    } else if (e->method == 8) {
        z_stream zs;
        memset(&zs, 0, sizeof(zs));
        zs.next_in = (Bytef *)(uintptr_t)(zipData + dataOff);
        zs.avail_in = (uInt)e->compSize;
        zs.next_out = (Bytef *)out;
        zs.avail_out = (uInt)e->uncompSize;
        if (inflateInit2(&zs, -MAX_WBITS) != Z_OK) {
            free(out);
            return NULL;
        }
        int zret = inflate(&zs, Z_FINISH);
        uLong produced = zs.total_out;
        inflateEnd(&zs);
        if ((zret != Z_STREAM_END && zret != Z_OK) || produced != e->uncompSize) {
            free(out);
            return NULL;
        }
    } else {
        free(out);
        return NULL;
    }

    out[e->uncompSize] = '\0';
    if (outSize != NULL) {
        *outSize = e->uncompSize;
    }
    return out;
}

static u8 *ZipReadEntry(const char *zipPath, const char *relPath, size_t *outSize)
{
    size_t zipSize = 0;
    u8 *zipData = ModUtil_ReadFile(zipPath, &zipSize);
    if (zipData == NULL) {
        return NULL;
    }
    ZipEntryMeta *entries = NULL;
    int count = 0;
    u8 *result = NULL;
    if (ZipParseDirectory(zipData, zipSize, &entries, &count)) {
        for (int i = 0; i < count; i++) {
            if (strcmp(entries[i].name, relPath) == 0) {
                result = ZipDecompressEntry(zipData, zipSize, &entries[i], outSize);
                break;
            }
        }
    }
    free(entries);
    free(zipData);
    return result;
}

static void RemoveDirRecursive(const char *dirPath)
{
    DIR *d = opendir(dirPath);
    if (d == NULL) {
        return;
    }
    struct dirent *ent;
    while ((ent = readdir(d)) != NULL) {
        if (strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0) {
            continue;
        }
        char child[1536];
        snprintf(child, sizeof(child), "%s/%s", dirPath, ent->d_name);
        /* Never follows symlinks out of the cache directory. */
        if (Platform_IsRealDir(child)) {
            RemoveDirRecursive(child);
        } else {
            remove(child);
        }
    }
    closedir(d);
    Platform_RemoveEmptyDir(dirPath);
}

static bool32 ZipExtractAll(const char *zipPath, const char *destDir)
{
    size_t zipSize = 0;
    u8 *zipData = ModUtil_ReadFile(zipPath, &zipSize);
    if (zipData == NULL) {
        return FALSE;
    }
    ZipEntryMeta *entries = NULL;
    int count = 0;
    if (!ZipParseDirectory(zipData, zipSize, &entries, &count)) {
        free(entries);
        free(zipData);
        return FALSE;
    }
    RemoveDirRecursive(destDir);
    Platform_EnsureDir(destDir);

    bool32 ok = TRUE;
    for (int i = 0; i < count; i++) {
        size_t sz = 0;
        u8 *buf = ZipDecompressEntry(zipData, zipSize, &entries[i], &sz);
        if (buf == NULL) {
            ok = FALSE;
            continue;
        }
        char outPath[1536];
        snprintf(outPath, sizeof(outPath), "%s/%s", destDir, entries[i].name);
        char parentDir[1536];
        snprintf(parentDir, sizeof(parentDir), "%s", outPath);
        char *slash = strrchr(parentDir, '/');
        if (slash != NULL) {
            *slash = '\0';
            Platform_EnsureDir(parentDir);
        }
        FILE *fp = fopen(outPath, "wb");
        if (fp != NULL) {
            if (sz > 0) {
                fwrite(buf, 1, sz, fp);
            }
            fclose(fp);
        } else {
            ok = FALSE;
        }
        free(buf);
    }

    free(entries);
    free(zipData);
    return ok;
}

static bool32 CopyBinaryFile(const char *srcPath, const char *dstPath)
{
    FILE *src = fopen(srcPath, "rb");
    if (src == NULL) {
        return FALSE;
    }
    FILE *dst = fopen(dstPath, "wb");
    if (dst == NULL) {
        fclose(src);
        return FALSE;
    }
    u8 buf[8192];
    size_t n;
    bool32 ok = TRUE;
    while ((n = fread(buf, 1, sizeof(buf), src)) > 0) {
        if (fwrite(buf, 1, n, dst) != n) {
            ok = FALSE;
            break;
        }
    }
    fclose(src);
    fclose(dst);
    return ok;
}

static void SeedDefaultModsIfNeeded(const char *prefModsDir)
{
    char markerPath[1280];
    snprintf(markerPath, sizeof(markerPath), "%s/.sa3mac_seeded", prefModsDir);
    struct stat st;
    if (stat(markerPath, &st) == 0) {
        return;
    }

    static const char *const kSampleZips[] = { "100_percent_save.zip", "all_chao.zip" };
    const char *srcDirs[4] = { NULL, NULL, "./mods", NULL };
    char baseBuf1[1088] = "";
    char baseBuf2[1088] = "";
    char *basePath = SDL_GetBasePath();
    if (basePath != NULL) {
        snprintf(baseBuf1, sizeof(baseBuf1), "%smods", basePath);
        snprintf(baseBuf2, sizeof(baseBuf2), "%s../Resources/mods", basePath);
        srcDirs[0] = baseBuf1;
        srcDirs[1] = baseBuf2;
        SDL_free(basePath);
    }

    for (size_t z = 0; z < sizeof(kSampleZips) / sizeof(kSampleZips[0]); z++) {
        char dstZip[1280];
        snprintf(dstZip, sizeof(dstZip), "%s/%s", prefModsDir, kSampleZips[z]);
        if (stat(dstZip, &st) == 0) {
            continue;
        }
        for (int d = 0; srcDirs[d] != NULL; d++) {
            char srcZip[1280];
            snprintf(srcZip, sizeof(srcZip), "%s/%s", srcDirs[d], kSampleZips[z]);
            if (stat(srcZip, &st) == 0 && S_ISREG(st.st_mode)) {
                if (CopyBinaryFile(srcZip, dstZip)) {
                    fprintf(stderr, "[MOD] Seeded default mod '%s'\n", dstZip);
                }
                break;
            }
        }
    }

    FILE *fp = fopen(markerPath, "w");
    if (fp != NULL) {
        fputs("seeded\n", fp);
        fclose(fp);
    }
}

static int CmpDirentNames(const void *a, const void *b)
{
    const char *sa = *(const char *const *)a;
    const char *sb = *(const char *const *)b;
    return strcmp(sa, sb);
}

static bool32 IsSafeModId(const char *id)
{
    if (id == NULL || id[0] == '\0' || strcmp(id, ".") == 0 || strcmp(id, "..") == 0) {
        return FALSE;
    }
    size_t len = 0;
    for (const unsigned char *p = (const unsigned char *)id; *p != '\0'; p++) {
        if (++len > 64) {
            return FALSE;
        }
        if (!(isalnum(*p) || *p == '.' || *p == '_' || *p == '-')) {
            return FALSE;
        }
    }
    return TRUE;
}

static void SanitizeModId(const char *raw, char *out, size_t outSize)
{
    if (outSize == 0) {
        return;
    }
    if (IsSafeModId(raw)) {
        snprintf(out, outSize, "%s", raw);
        return;
    }
    size_t j = 0;
    if (raw != NULL) {
        for (const unsigned char *p = (const unsigned char *)raw; *p != '\0' && j + 1 < outSize && j < 64; p++) {
            out[j++] = (isalnum(*p) || *p == '.' || *p == '_' || *p == '-') ? (char)*p : '_';
        }
    }
    out[j] = '\0';
    if (!IsSafeModId(out)) {
        snprintf(out, outSize, "invalid_mod");
    }
}

static void RegisterDiscoveredMod(const char *fallbackId, const JsonValue *manifest, const char *dirPath, bool8 isZip,
                                  const char *archivePath)
{
    char safeFallback[128];
    char safeId[128];
    SanitizeModId(fallbackId, safeFallback, sizeof(safeFallback));
    const char *rawId = Json_GetString(manifest, "id", safeFallback);
    if (!IsSafeModId(rawId)) {
        SanitizeModId(safeFallback, safeId, sizeof(safeId));
    } else {
        snprintf(safeId, sizeof(safeId), "%s", rawId);
    }
    const char *id = safeId;
    int existingIdx = -1;
    for (int i = 0; i < sModCount; i++) {
        if (strcmp(sMods[i].info.id, id) == 0) {
            existingIdx = i;
            break;
        }
    }
    if (existingIdx < 0 && sModCount >= MOD_MAX_MODS) {
        return;
    }

    LoadedModSlot *slot = (existingIdx >= 0) ? &sMods[existingIdx] : &sMods[sModCount++];
    memset(slot, 0, sizeof(*slot));
    snprintf(slot->info.id, sizeof(slot->info.id), "%s", id);
    snprintf(slot->info.name, sizeof(slot->info.name), "%s", Json_GetString(manifest, "name", id));
    snprintf(slot->info.version, sizeof(slot->info.version), "%s", Json_GetString(manifest, "version", "1.0.0"));
    snprintf(slot->info.author, sizeof(slot->info.author), "%s", Json_GetString(manifest, "author", "Unknown"));
    snprintf(slot->info.description, sizeof(slot->info.description), "%s", Json_GetString(manifest, "description", ""));
    snprintf(slot->info.dirPath, sizeof(slot->info.dirPath), "%s", dirPath);
    snprintf(slot->info.assetsDir, sizeof(slot->info.assetsDir), "%s", Json_GetString(manifest, "assets_dir", "assets"));
    snprintf(slot->info.nativeLib, sizeof(slot->info.nativeLib), "%s", Json_GetString(manifest, "native_lib", ""));
    snprintf(slot->info.patchesFile, sizeof(slot->info.patchesFile), "%s", Json_GetString(manifest, "patches_file", "patches.json"));
    slot->info.apiVersion = Json_GetInt(manifest, "api_version", 1);
    snprintf(slot->info.entry, sizeof(slot->info.entry), "%s", Json_GetString(manifest, "entry", ""));
    snprintf(slot->info.modType, sizeof(slot->info.modType), "%s", Json_GetString(manifest, "mod_type", "mod"));
    {
        const char *ns = Json_GetString(manifest, "save_namespace", "");
        if (ns[0] != '\0' && IsSafeModId(ns)) {
            snprintf(slot->info.saveNamespace, sizeof(slot->info.saveNamespace), "%s", ns);
        }
        JsonValue *deps = Json_Get(manifest, "dependencies");
        if (deps != NULL && deps->type == JSON_ARRAY) {
            for (size_t d = 0; d < deps->count && slot->info.dependencyCount < MOD_MAX_DEPENDENCIES; d++) {
                if (deps->items[d] != NULL && deps->items[d]->type == JSON_STRING) {
                    snprintf(slot->info.dependencies[slot->info.dependencyCount], sizeof(slot->info.dependencies[0]), "%s",
                             deps->items[d]->strVal);
                    slot->info.dependencyCount++;
                }
            }
        }
        JsonValue *optDeps = Json_Get(manifest, "optional_dependencies");
        if (optDeps != NULL && optDeps->type == JSON_ARRAY) {
            for (size_t d = 0; d < optDeps->count && slot->info.optionalDependencyCount < MOD_MAX_DEPENDENCIES; d++) {
                if (optDeps->items[d] != NULL && optDeps->items[d]->type == JSON_STRING) {
                    snprintf(slot->info.optionalDependencies[slot->info.optionalDependencyCount], sizeof(slot->info.optionalDependencies[0]),
                             "%s", optDeps->items[d]->strVal);
                    slot->info.optionalDependencyCount++;
                }
            }
        }
    }
    slot->info.enabled = FALSE;
    slot->info.isZip = isZip;
    if (archivePath != NULL) {
        snprintf(slot->info.archivePath, sizeof(slot->info.archivePath), "%s", archivePath);
    }
    snprintf(slot->info.statusMsg, sizeof(slot->info.statusMsg), "Disabled");
}

static void DiscoverModsInDirectory(const char *baseDir)
{
    DIR *dir = opendir(baseDir);
    if (dir == NULL) {
        return;
    }

    char *names[256];
    int nameCount = 0;
    struct dirent *ent;
    while ((ent = readdir(dir)) != NULL && nameCount < 256) {
        if (ent->d_name[0] == '.') {
            continue;
        }
        names[nameCount++] = strdup(ent->d_name);
    }
    closedir(dir);

    if (nameCount > 1) {
        qsort(names, (size_t)nameCount, sizeof(char *), CmpDirentNames);
    }

    char cacheRoot[1024];
    Platform_BuildPrefFilePath(cacheRoot, sizeof(cacheRoot), "mod_cache");

    for (int i = 0; i < nameCount && sModCount < MOD_MAX_MODS; i++) {
        char fullEntry[1280];
        snprintf(fullEntry, sizeof(fullEntry), "%s/%s", baseDir, names[i]);
        struct stat st;
        if (stat(fullEntry, &st) != 0) {
            free(names[i]);
            continue;
        }

        if (S_ISREG(st.st_mode) && EndsWithCaseInsensitive(names[i], ".zip")) {
            size_t jsonSize = 0;
            u8 *raw = ZipReadEntry(fullEntry, "mod.json", &jsonSize);
            if (raw != NULL) {
                JsonValue *manifest = Json_Parse((const char *)raw);
                free(raw);
                if (manifest != NULL && manifest->type == JSON_OBJECT) {
                    char fallbackId[128];
                    StripExtension(names[i], fallbackId, sizeof(fallbackId));
                    const char *rawId = Json_GetString(manifest, "id", fallbackId);
                    char safeCacheId[128];
                    SanitizeModId(IsSafeModId(rawId) ? rawId : fallbackId, safeCacheId, sizeof(safeCacheId));
                    char cacheDir[1024];
                    snprintf(cacheDir, sizeof(cacheDir), "%s/%s", cacheRoot, safeCacheId);
                    RegisterDiscoveredMod(fallbackId, manifest, cacheDir, TRUE, fullEntry);
                }
                Json_Free(manifest);
            }
        } else if (S_ISDIR(st.st_mode)) {
            char manifestPath[1536];
            snprintf(manifestPath, sizeof(manifestPath), "%s/mod.json", fullEntry);
            JsonValue *manifest = Json_ParseFile(manifestPath);
            if (manifest != NULL && manifest->type == JSON_OBJECT) {
                RegisterDiscoveredMod(names[i], manifest, fullEntry, FALSE, NULL);
            }
            Json_Free(manifest);
        }
        free(names[i]);
    }
}

static void ApplySavedModOrder(void)
{
    char orderPath[1088];
    Platform_BuildPrefFilePath(orderPath, sizeof(orderPath), "mods_order.json");
    JsonValue *root = Json_ParseFile(orderPath);
    if (root == NULL || root->type != JSON_ARRAY) {
        Json_Free(root);
        /* Fallback to settings.json enabled_mods list if mods_order.json doesn't exist yet */
        for (int i = 0; i < gUserSettings.enabledModsCount; i++) {
            for (int j = 0; j < sModCount; j++) {
                if (strcmp(sMods[j].info.id, gUserSettings.enabledMods[i]) == 0) {
                    sMods[j].info.enabled = TRUE;
                }
            }
        }
        return;
    }

    LoadedModSlot reordered[MOD_MAX_MODS];
    bool8 used[MOD_MAX_MODS];
    int outCount = 0;
    memset(used, 0, sizeof(used));

    for (size_t i = 0; i < root->count; i++) {
        JsonValue *item = root->items[i];
        if (item == NULL || item->type != JSON_OBJECT) {
            continue;
        }
        const char *id = Json_GetString(item, "id", "");
        bool32 enabled = Json_GetBool(item, "enabled", FALSE);
        for (int j = 0; j < sModCount; j++) {
            if (!used[j] && strcmp(sMods[j].info.id, id) == 0) {
                reordered[outCount] = sMods[j];
                reordered[outCount].info.enabled = enabled ? TRUE : FALSE;
                outCount++;
                used[j] = TRUE;
                break;
            }
        }
    }

    for (int j = 0; j < sModCount; j++) {
        if (!used[j]) {
            reordered[outCount++] = sMods[j];
        }
    }

    memcpy(sMods, reordered, (size_t)outCount * sizeof(LoadedModSlot));
    sModCount = outCount;
    Json_Free(root);
}

static void TearDownModsForReload(void)
{
    /* Fires every mod's "shutdown" hook and closes the Lua VM. */
    ModLua_Shutdown();
    for (int i = sModCount - 1; i >= 0; i--) {
        sMods[i].info.loadedOk = FALSE;
        sMods[i].loadState = LOAD_STATE_NONE;
    }

    for (int i = 0; i < sAssetCount; i++) {
        if (sAssets[i].kind == ASSET_KIND_WAVEDATA && sAssets[i].data != NULL) {
            m4aSoundReleaseWave(sAssets[i].data, sAssets[i].size); /* a note may still be reading it */
        }
        free(sAssets[i].data);
        free(sAssets[i].extraPalette);
    }
    memset(sAssets, 0, sizeof(sAssets));
    sAssetCount = 0;

    sCameraPatchCount = 0;
    ModAudio_Reset(); /* mod cues, their sounds and every replacement */
    sPaletteSwapCount = 0;
    sSavePatchCount = 0;
    sPhysicsPatch.active = FALSE;
    sPhysicsPatch.speedScale = 1.0f;
    sPhysicsPatch.jumpScale = 1.0f;
    sPhysicsPatch.gravityScale = 1.0f;
    sPhysicsPatch.maxSpeedOverride = 0;
}

static bool32 FileExists(const char *path)
{
    struct stat st;
    return (stat(path, &st) == 0 && S_ISREG(st.st_mode));
}

static int FindModIndexById(const char *id)
{
    for (int i = 0; i < sModCount; i++) {
        if (strcmp(sMods[i].info.id, id) == 0) {
            return i;
        }
    }
    return -1;
}

/* See mod_loader.h. */
u8 *ModLoader_ReadModFile(const char *modId, const char *relPath, size_t *outSize)
{
    int index = (modId != NULL) ? FindModIndexById(modId) : -1;
    char path[2100];
    if (outSize != NULL) {
        *outSize = 0;
    }
    if (index < 0 || !ModLua_IsSafeRelPath(relPath)) {
        return NULL;
    }
    if (sMods[index].info.isZip) {
        return ZipReadEntry(sMods[index].info.archivePath, relPath, outSize);
    }
    snprintf(path, sizeof(path), "%s/%s", sMods[index].info.dirPath, relPath);
    return ModUtil_ReadFile(path, outSize);
}

static bool32 LoadModSlot(int index)
{
    LoadedModSlot *slot = &sMods[index];
    if (slot->loadState == LOAD_STATE_OK) {
        return TRUE;
    }
    if (slot->loadState == LOAD_STATE_FAILED || slot->loadState == LOAD_STATE_LOADING) {
        return FALSE; /* failed earlier, or a dependency cycle */
    }
    slot->loadState = LOAD_STATE_LOADING;

    if (slot->info.apiVersion != 1 && slot->info.apiVersion != SA3_LUA_API_VERSION) {
        snprintf(slot->info.statusMsg, sizeof(slot->info.statusMsg), "API v%d unsupported", slot->info.apiVersion);
        fprintf(stderr, "[MOD] Skipping '%s': unsupported api_version %d (supported: 1, %d).\n", slot->info.id, slot->info.apiVersion,
                SA3_LUA_API_VERSION);
        slot->loadState = LOAD_STATE_FAILED;
        return FALSE;
    }

    /* Dependencies must be present, enabled and load cleanly before this mod runs. */
    for (int d = 0; d < slot->info.dependencyCount; d++) {
        int depIdx = FindModIndexById(slot->info.dependencies[d]);
        if (depIdx < 0 || !sMods[depIdx].info.enabled || !LoadModSlot(depIdx)) {
            snprintf(slot->info.statusMsg, sizeof(slot->info.statusMsg), "Missing dep");
            fprintf(stderr, "[MOD] Skipping '%s': dependency '%s' is %s.\n", slot->info.id, slot->info.dependencies[d],
                    (depIdx < 0) ? "not installed" : (!sMods[depIdx].info.enabled ? "disabled" : "not loadable"));
            slot->loadState = LOAD_STATE_FAILED;
            return FALSE;
        }
    }

    /* Optional dependencies load first when they are there; this mod runs either way. */
    for (int d = 0; d < slot->info.optionalDependencyCount; d++) {
        int depIdx = FindModIndexById(slot->info.optionalDependencies[d]);
        if (depIdx >= 0 && depIdx != index && sMods[depIdx].info.enabled) {
            (void)LoadModSlot(depIdx);
        }
    }

    if (slot->info.isZip) {
        if (!ZipExtractAll(slot->info.archivePath, slot->info.dirPath)) {
            snprintf(slot->info.statusMsg, sizeof(slot->info.statusMsg), "Zip extract err");
            fprintf(stderr, "[MOD] Failed to extract '%s' -> '%s'\n", slot->info.archivePath, slot->info.dirPath);
            slot->loadState = LOAD_STATE_FAILED;
            return FALSE;
        }
    }

    if (slot->info.assetsDir[0] != '\0' && ModLua_IsSafeRelPath(slot->info.assetsDir)) {
        char assetsPath[1536];
        snprintf(assetsPath, sizeof(assetsPath), "%s/%s", slot->info.dirPath, slot->info.assetsDir);
        ScanModAssetsRecursive(assetsPath, "");
    }

    if (slot->info.patchesFile[0] != '\0' && ModLua_IsSafeRelPath(slot->info.patchesFile)) {
        char patchesPath[1536];
        snprintf(patchesPath, sizeof(patchesPath), "%s/%s", slot->info.dirPath, slot->info.patchesFile);
        ApplyPatchesJson(patchesPath, slot->info.id);
    }

    /* Explicit overrides map in mod.json if present */
    {
        char manifestPath[1536];
        snprintf(manifestPath, sizeof(manifestPath), "%s/mod.json", slot->info.dirPath);
        JsonValue *manifest = Json_ParseFile(manifestPath);
        JsonValue *overrides = Json_Get(manifest, "overrides");
        if (overrides != NULL && overrides->type == JSON_OBJECT) {
            for (size_t k = 0; k < overrides->count; k++) {
                if (overrides->items[k] != NULL && overrides->items[k]->type == JSON_STRING
                    && ModLua_IsSafeRelPath(overrides->items[k]->strVal)) {
                    char targetPath[1536];
                    snprintf(targetPath, sizeof(targetPath), "%s/%s", slot->info.dirPath, overrides->items[k]->strVal);
                    RegisterAssetOverrideInternal(overrides->keys[k], targetPath, ASSET_KIND_RAW);
                }
            }
        }
        Json_Free(manifest);
    }

    const char *status = "Active";

    /* Lua entry script: explicit "entry", or main.lua by convention for api_version 2 mods. */
    char entry[256];
    snprintf(entry, sizeof(entry), "%s", slot->info.entry);
    if (entry[0] == '\0' && slot->info.apiVersion >= SA3_LUA_API_VERSION) {
        char probe[1536];
        snprintf(probe, sizeof(probe), "%s/main.lua", slot->info.dirPath);
        if (FileExists(probe)) {
            snprintf(entry, sizeof(entry), "main.lua");
        }
    }
    if (entry[0] != '\0') {
        int luaIdx = ModLua_LoadMod(slot->info.id, slot->info.dirPath, entry);
        if (luaIdx < 0) {
            snprintf(slot->info.statusMsg, sizeof(slot->info.statusMsg), "Lua error");
            fprintf(stderr, "[MOD] '%s': entry script '%s' failed; its Lua hooks are disabled.\n", slot->info.id, entry);
            slot->loadState = LOAD_STATE_FAILED;
            return FALSE;
        }
    }

    if (slot->info.nativeLib[0] != '\0') {
        /* Native code mods are gone for good: mods are data + Lua only. */
        status = "Legacy dylib unsupported";
        fprintf(stderr, "[MOD] '%s': native_lib '%s' ignored (native dylib mods are no longer supported; port it to Lua).\n",
                slot->info.id, slot->info.nativeLib);
    }

    /* "song_remaps" and animation sounds that name a cue nothing has registered */
    ModAudio_ReportReserved(-1, slot->info.id);

    slot->info.loadedOk = TRUE;
    slot->loadState = LOAD_STATE_OK;
    snprintf(slot->info.statusMsg, sizeof(slot->info.statusMsg), "%s", status);
    fprintf(stderr, "[MOD] Loaded '%s' (%s)\n", slot->info.name, slot->info.id);
    return TRUE;
}

static void LoadEnabledMods(void)
{
    if (!ModLua_Init()) {
        fprintf(stderr, "[MOD] Failed to create the Lua VM; Lua mods are unavailable.\n");
    }
    for (int i = 0; i < sModCount; i++) {
        sMods[i].loadState = LOAD_STATE_NONE;
    }
    for (int i = 0; i < sModCount; i++) {
        if (!sMods[i].info.enabled) {
            snprintf(sMods[i].info.statusMsg, sizeof(sMods[i].info.statusMsg), "Disabled");
            continue;
        }
        LoadModSlot(i);
    }
    /* every mod has registered its characters: pairs may now name any of them */
    ModChar_ResolveInteractions();
    ModChar_SanitizeActivePlayers();
}

void ModLoader_GetModsDir(char *outBuf, size_t outSize)
{
    if (outBuf == NULL || outSize == 0) {
        return;
    }
    Platform_BuildPrefFilePath(outBuf, outSize, "mods");
    Platform_EnsureDir(outBuf);
}

void ModLoader_Init(void)
{
    char prefModsDir[1024];
    TearDownModsForReload();
    memset(sMods, 0, sizeof(sMods));
    sModCount = 0;

    ModLoader_GetModsDir(prefModsDir, sizeof(prefModsDir));
    SeedDefaultModsIfNeeded(prefModsDir);
    DiscoverModsInDirectory(prefModsDir);
    ApplySavedModOrder();
    LoadEnabledMods();
    ModLoader_SaveOrder();
}

void ModLoader_Shutdown(void)
{
    TearDownModsForReload();
    ModSprite_Shutdown();
    sModCount = 0;
}

bool32 ModLoader_Reload(void)
{
    ModLoader_Init();
    return TRUE;
}

void ModLoader_RefreshDiscovery(void)
{
    /* Only the list the Mods menu shows is rebuilt. Nothing is loaded or unloaded here: the set of
     * mods in force changes at the next reset (LUA_MOD_PLAN.md 0.0 rule 10). */
    LoadedModSlot prev[MOD_MAX_MODS];
    int prevCount = sModCount;
    if (prevCount > 0) {
        memcpy(prev, sMods, (size_t)prevCount * sizeof(LoadedModSlot));
    }

    char prefModsDir[1024];
    ModLoader_GetModsDir(prefModsDir, sizeof(prefModsDir));
    SeedDefaultModsIfNeeded(prefModsDir);

    memset(sMods, 0, sizeof(sMods));
    sModCount = 0;
    DiscoverModsInDirectory(prefModsDir);

    /* Keep the user's in-memory order and toggles and what was loaded at start */
    LoadedModSlot reordered[MOD_MAX_MODS];
    bool8 used[MOD_MAX_MODS];
    int outCount = 0;
    memset(used, 0, sizeof(used));

    for (int p = 0; p < prevCount; p++) {
        bool32 kept = FALSE;
        for (int j = 0; j < sModCount; j++) {
            if (!used[j] && strcmp(sMods[j].info.id, prev[p].info.id) == 0) {
                reordered[outCount] = sMods[j];
                reordered[outCount].info.enabled = prev[p].info.enabled;
                reordered[outCount].info.loadedOk = prev[p].info.loadedOk;
                reordered[outCount].loadState = prev[p].loadState;
                snprintf(reordered[outCount].info.statusMsg, sizeof(reordered[outCount].info.statusMsg), "%s", prev[p].info.statusMsg);
                outCount++;
                used[j] = TRUE;
                kept = TRUE;
                break;
            }
        }
        if (!kept && prev[p].info.loadedOk && outCount < MOD_MAX_MODS) {
            /* Loaded at start and its file is gone: it stays loaded until the reset, listed as missing. */
            reordered[outCount] = prev[p];
            reordered[outCount].info.missing = TRUE;
            snprintf(reordered[outCount].info.statusMsg, sizeof(reordered[outCount].info.statusMsg), "Missing (gone at reset)");
            outCount++;
        }
    }
    for (int j = 0; j < sModCount; j++) {
        if (!used[j] && outCount < MOD_MAX_MODS) {
            reordered[outCount++] = sMods[j];
        }
    }
    memcpy(sMods, reordered, (size_t)outCount * sizeof(LoadedModSlot));
    sModCount = outCount;
}

bool32 ModLoader_PromptOpenModsFolder(void *sdlWindow)
{
    char modsDir[1024];
    ModLoader_GetModsDir(modsDir, sizeof(modsDir));
    SeedDefaultModsIfNeeded(modsDir);

    const char *headlessEnv = getenv("HEADLESS");
    if (headlessEnv != NULL && strcmp(headlessEnv, "true") == 0) {
        fprintf(stderr, "[MOD] Headless prompt skipped. Mods folder: %s\n", modsDir);
        ModLoader_RefreshDiscovery();
        return TRUE;
    }

    {
        char msg[1280];
        snprintf(msg, sizeof(msg),
                 "Place zipped (.zip) mod files in your mods folder, then choose Reset Game to apply them.\n\nFolder:\n%s", modsDir);

        static const SDL_MessageBoxButtonData kButtons[2] = {
            { SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, 0, "Cancel" },
            { SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT, 1, "Open Folder" },
        };
        SDL_MessageBoxData mbd;
        memset(&mbd, 0, sizeof(mbd));
        mbd.flags = SDL_MESSAGEBOX_INFORMATION;
        mbd.window = (SDL_Window *)sdlWindow;
        mbd.title = "Open Mod Folder";
        mbd.message = msg;
        mbd.numbuttons = 2;
        mbd.buttons = kButtons;

        int btnId = 0;
        if (SDL_ShowMessageBox(&mbd, &btnId) == 0 && btnId == 1) {
            Platform_OpenFolder(modsDir);
            ModLoader_RefreshDiscovery();
            return TRUE;
        }
    }
    return FALSE;
}

/* Marks everything as completed but keeps the player's name, id, language and button config. */
void ModLoader_CompleteSaveKeepingIdentity(void *savePtr)
{
    SaveGame *save = (SaveGame *)savePtr;
    if (save == NULL) {
        return;
    }
    bool32 hadName = (save->playerName[0] != 0xFFFF);
    u32 savedPlayerId = save->playerId;
    u16 savedName[6];
    u8 savedLanguage = save->language;
    ButtonConfig savedButtons = save->buttonConfig;
    if (hadName) {
        memcpy(savedName, save->playerName, sizeof(savedName));
    }

    CompleteSave(save);

    if (hadName) {
        save->playerId = savedPlayerId;
        memcpy(save->playerName, savedName, sizeof(savedName));
        save->language = savedLanguage;
        save->buttonConfig = savedButtons;
    }
}

bool32 ModLoader_RegisterAssetOverride(const char *assetKey, const char *filePath)
{
    return RegisterAssetOverrideInternal(assetKey, filePath, ASSET_KIND_RAW);
}

static void ApplySavePatchStruct(SaveGame *save, const ModSavePatch *p)
{
    if (save == NULL || p == NULL) {
        return;
    }

    if (p->completeSave) {
        ModLoader_CompleteSaveKeepingIdentity(save);
    }

    if (p->unlockAllChao) {
        for (size_t i = 0; i < ARRAY_COUNT(save->chaoCount); i++) {
            save->chaoCount[i] = 0x3FF;
        }
    }

    if (p->hasUnlockedCharacters) {
        save->unlockedCharacters = p->unlockedCharacters;
    }
    if (p->hasUnlockedZones) {
        save->unlockedZones = p->unlockedZones;
    }
    if (p->hasChaoMask) {
        for (size_t i = 0; i < ARRAY_COUNT(save->chaoCount); i++) {
            save->chaoCount[i] = p->chaoMask;
        }
    }
    if (p->hasSpecialKeys) {
        for (size_t i = 0; i < ARRAY_COUNT(save->specialKeys); i++) {
            save->specialKeys[i] = p->specialKeys;
        }
    }
    if (p->hasUnlockedStagesMask) {
        for (size_t i = 0; i < ARRAY_COUNT(save->unlockedStages); i++) {
            save->unlockedStages[i] = p->unlockedStagesMask;
        }
    }
    if (p->hasCollectedEmeralds) {
        save->collectedEmeralds = p->collectedEmeralds;
    }
    if (p->hasUnlockFlags) {
        save->unlockFlags = p->unlockFlags;
    }
    if (p->hasCollectedMedalsMask) {
        for (size_t i = 0; i < ARRAY_COUNT(save->collectedMedals); i++) {
            for (size_t j = 0; j < ARRAY_COUNT(save->collectedMedals[0]); j++) {
                save->collectedMedals[i][j] = p->collectedMedalsMask;
            }
        }
    }
    if (p->hasLives) {
        save->unk36 = p->lives;
    }
}

bool32 ModLoader_ApplySavePatchesOnBoot(void *savePtr)
{
    SaveGame *save = (SaveGame *)savePtr;
    if (save == NULL) {
        return FALSE;
    }
    bool32 applied = FALSE;
    for (int i = 0; i < sSavePatchCount; i++) {
        if (sSavePatches[i].trigger == SAVE_PATCH_TRIGGER_BOOT) {
            ApplySavePatchStruct(save, &sSavePatches[i]);
            applied = TRUE;
        }
    }
    /* Lua: sa3.on("boot_save", function(save) ... return true end) - return true if the save was changed. */
    if (ModLua_HasHooks("boot_save")) {
        bool32 changed = FALSE;
        if (ModLua_Fire("boot_save", "S>b", savePtr, &changed) && changed) {
            applied = TRUE;
        }
        ModLuaApi_EndSaveScope();
    }
    return applied;
}

bool32 ModLoader_ApplySavePatchesOnNewGame(void *savePtr)
{
    SaveGame *save = (SaveGame *)savePtr;
    if (save == NULL) {
        return FALSE;
    }
    bool32 applied = FALSE;
    for (int i = 0; i < sSavePatchCount; i++) {
        if (sSavePatches[i].trigger == SAVE_PATCH_TRIGGER_NEW_GAME) {
            ApplySavePatchStruct(save, &sSavePatches[i]);
            applied = TRUE;
        }
    }
    if (ModLua_HasHooks("new_game")) {
        ModLua_Fire("new_game", "S", savePtr);
        ModLuaApi_EndSaveScope();
        applied = TRUE;
    }
    return applied;
}

int ModLoader_GetModCount(void) { return sModCount; }

const ModInfo *ModLoader_GetMod(int index)
{
    if (index < 0 || index >= sModCount) {
        return NULL;
    }
    return &sMods[index].info;
}

bool32 ModLoader_SetModEnabled(int index, bool32 enabled)
{
    if (index < 0 || index >= sModCount) {
        return FALSE;
    }
    sMods[index].info.enabled = enabled ? TRUE : FALSE;
    return TRUE;
}

bool32 ModLoader_MoveMod(int index, int delta)
{
    int target = index + delta;
    if (index < 0 || index >= sModCount || target < 0 || target >= sModCount || index == target) {
        return FALSE;
    }
    LoadedModSlot tmp = sMods[index];
    sMods[index] = sMods[target];
    sMods[target] = tmp;
    return TRUE;
}

bool32 ModLoader_SaveOrder(void)
{
    char orderPath[1088];
    JsonValue *arr = Json_NewArray();
    if (arr == NULL) {
        return FALSE;
    }

    gUserSettings.enabledModsCount = 0;
    for (int i = 0; i < sModCount; i++) {
        JsonValue *item = Json_NewObject();
        if (item != NULL) {
            Json_ObjectSet(item, "id", Json_NewString(sMods[i].info.id));
            Json_ObjectSet(item, "enabled", Json_NewBool(sMods[i].info.enabled));
            Json_ArrayAppend(arr, item);
        }
        if (sMods[i].info.enabled && gUserSettings.enabledModsCount < SETTINGS_MAX_ENABLED_MODS) {
            snprintf(gUserSettings.enabledMods[gUserSettings.enabledModsCount], sizeof(gUserSettings.enabledMods[0]), "%s",
                     sMods[i].info.id);
            gUserSettings.enabledModsCount++;
        }
    }

    Platform_BuildPrefFilePath(orderPath, sizeof(orderPath), "mods_order.json");
    bool32 ok = Json_WriteFile(arr, orderPath);
    Json_Free(arr);
    return ok;
}

void ModLoader_FireOnFrameUpdate(void)
{
    /* timers and tasks first: one set N frames ago runs before this frame's frame_update hooks */
    ModEvents_Tick();
    if (ModLua_AnyHooks()) {
        ModLua_Fire("frame_update", "");
    }
}

void ModLoader_FireOnStageLoad(u16 levelId)
{
    ModEvent_StageLoaded();
    for (int i = 0; i < sCameraPatchCount; i++) {
        if (sCameraPatches[i].level == levelId) {
            if (sCameraPatches[i].hasMinX)
                gCamera.minX = sCameraPatches[i].minX;
            if (sCameraPatches[i].hasMaxX)
                gCamera.maxX = sCameraPatches[i].maxX;
            if (sCameraPatches[i].hasMinY)
                gCamera.minY = sCameraPatches[i].minY;
            if (sCameraPatches[i].hasMaxY)
                gCamera.maxY = sCameraPatches[i].maxY;
        }
    }
    ModChar_OnStageLoad();
    if (ModLua_AnyHooks()) {
        ModLua_Fire("stage_load", "i", (int)levelId);
    }
    ModLoader_ApplyBgPaletteSwaps(0, 256);
}

void ModLoader_ApplyBgPaletteSwaps(u16 dstOffset, u16 count)
{
    u16 endOffset = (u16)(dstOffset + count);
    bool8 changed = FALSE;
    for (int i = 0; i < sPaletteSwapCount; i++) {
        if (sPaletteSwaps[i].isObj) {
            continue;
        }
        u16 base = (u16)(sPaletteSwaps[i].palId * PALETTE_LEN_4BPP);
        for (u16 c = 0; c < sPaletteSwaps[i].count; c++) {
            u16 idx = (u16)(base + c);
            if (idx < 256 && idx >= dstOffset && idx < endOffset) {
                gBgPalette[idx] = sPaletteSwaps[i].colors[c];
                changed = TRUE;
            }
        }
    }
    if (changed) {
        gFlags |= FLAGS_UPDATE_BACKGROUND_PALETTES;
    }
}

void ModLoader_ApplySpeedPatch(void *playerPtr)
{
    Player *p = (Player *)playerPtr;
    if (p == NULL || !sPhysicsPatch.active) {
        return;
    }
    if (sPhysicsPatch.maxSpeedOverride > 0) {
        p->unk8C = sPhysicsPatch.maxSpeedOverride;
    } else if (fabsf(sPhysicsPatch.speedScale - 1.0f) > 0.001f) {
        p->unk8C = (s32)((f32)p->unk8C * sPhysicsPatch.speedScale);
        p->unk90 = (s32)((f32)p->unk90 * sPhysicsPatch.speedScale);
    }
}

s32 ModLoader_ScaleJumpImpulse(s32 baseImpulse)
{
    if (!sPhysicsPatch.active || fabsf(sPhysicsPatch.jumpScale - 1.0f) <= 0.001f) {
        return baseImpulse;
    }
    return (s32)((f32)baseImpulse * sPhysicsPatch.jumpScale);
}

void ModLoader_FireOnPlayerUpdate(void *playerPtr)
{
    Player *p = (Player *)playerPtr;
    if (p != NULL) {
        ModChar_OnPlayerUpdate(p);
    }
    if (p != NULL && sPhysicsPatch.active) {
        if ((p->moveState & MOVESTATE_IN_AIR) && fabsf(sPhysicsPatch.gravityScale - 1.0f) > 0.001f) {
            p->qSpeedAirY = (s16)(p->qSpeedAirY + (s16)((s32)(32.0f * (sPhysicsPatch.gravityScale - 1.0f))));
        }
    }
    if (p != NULL && ModLua_AnyHooks()) {
        ModLua_Fire("player_update", "P", playerPtr);
    }
}

void ModLoader_FireOnHUDRender(u16 *hudFb, u16 w, u16 h)
{
    if (hudFb != NULL && ModLua_AnyHooks()) {
        ModLua_Fire("hud_render", "H", hudFb, (int)w, (int)h);
        ModLuaApi_EndHudScope();
    }
}

bool32 ModLoader_HasHUDHooks(void) { return ModLua_HasHooks("hud_render"); }

const void *ModAsset_ResolveSpriteTiles(s32 tileIndex, bool32 is8bpp, u16 copySize, const void *vanillaPtr)
{
    if (sAssetCount == 0) {
        return vanillaPtr;
    }
    char key[128];
    snprintf(key, sizeof(key), "%s/%d", is8bpp ? "sprites/tiles_8bpp" : "sprites/tiles_4bpp", (int)tileIndex);
    const ModAssetEntry *e = FindAssetEntry(key);
    if (e != NULL && e->data != NULL && e->size >= copySize) {
        return e->data;
    }
    return vanillaPtr;
}

const u16 *ModAsset_ResolveSpritePalette(s32 paletteIndex, const u16 *vanillaPtr)
{
    if (sAssetCount > 0) {
        char key[128];
        snprintf(key, sizeof(key), "sprites/palettes/%d", (int)paletteIndex);
        const ModAssetEntry *e = FindAssetEntry(key);
        if (e != NULL && e->data != NULL) {
            return (const u16 *)e->data;
        }
    }
    for (int i = 0; i < sPaletteSwapCount; i++) {
        if (sPaletteSwaps[i].isObj && sPaletteSwaps[i].palId == (u16)paletteIndex) {
            return sPaletteSwaps[i].colors;
        }
    }
    return vanillaPtr;
}

const u8 *ModAsset_ResolveBgTiles(u16 tilemapId, const u8 *vanillaPtr)
{
    if (sAssetCount == 0) {
        return vanillaPtr;
    }
    char key[128];
    snprintf(key, sizeof(key), "backgrounds/tilemap_%u_tiles", (unsigned)tilemapId);
    const ModAssetEntry *e = FindAssetEntry(key);
    if (e != NULL && e->data != NULL) {
        return (const u8 *)e->data;
    }
    return vanillaPtr;
}

const u16 *ModAsset_ResolveBgPalette(u16 tilemapId, const u16 *vanillaPtr)
{
    if (sAssetCount > 0) {
        char key[128];
        snprintf(key, sizeof(key), "backgrounds/tilemap_%u_pal", (unsigned)tilemapId);
        const ModAssetEntry *e = FindAssetEntry(key);
        if (e != NULL && e->data != NULL) {
            return (const u16 *)e->data;
        }
        /* Also check if tilemap_<id>_tiles was a PNG with an embedded palette */
        snprintf(key, sizeof(key), "backgrounds/tilemap_%u_tiles", (unsigned)tilemapId);
        e = FindAssetEntry(key);
        if (e != NULL && e->extraPalette != NULL) {
            return e->extraPalette;
        }
    }
    return vanillaPtr;
}

const u16 *ModAsset_ResolveBgMap(u16 tilemapId, const u16 *vanillaPtr)
{
    if (sAssetCount == 0) {
        return vanillaPtr;
    }
    char key[128];
    snprintf(key, sizeof(key), "backgrounds/tilemap_%u_map", (unsigned)tilemapId);
    const ModAssetEntry *e = FindAssetEntry(key);
    if (e != NULL && e->data != NULL) {
        return (const u16 *)e->data;
    }
    return vanillaPtr;
}

/*
 * Replacing one sample of the game (the instrument or voice clip a song plays), by file alone:
 * a mod puts  <assets_dir>/audio/sample_NNN.wav  (or .aif / .aiff) in its folder, under the
 * name the sample has among the game's own sound files (extracted/assets/sound/samples/, listed
 * in samples.json; see audio/sound_store.h). The sound mixer asks here for every sampled note,
 * so every song that uses the sample plays the file instead. This is below the cue registry: it changes what a song is
 * made of, not which cue plays (for that: sa3.audio.replace, or "song_remaps").
 *
 * What the file may be and what becomes of it (LoadWavAsWaveData / LoadAifAsWaveData):
 *  - uncompressed PCM, 8 or 16 bits. It is stored as the game stores samples, 8-bit signed mono:
 *    of a file with several channels the first is kept, and 16 bits are cut to the upper 8.
 *  - The note's pitch is worked out from the ORIGINAL sample's rate, so a file plays at the
 *    right pitch when it has the rate of the sample it replaces; its own rate is not used.
 *  - It does not loop, also where the original did: a held note ends with the file.
 *  - The first mod (in load order) with a file for a sample supplies it.
 * A note that is sounding when the mods are torn down at a reset is cut off (m4aSoundReleaseWave).
 * Checked by AUDIOSFX with a generated tone.
 */
struct WaveData *ModAsset_ResolveWaveData(struct WaveData *vanillaWave)
{
    const ModAssetEntry *e;
    const char *name;
    char key[128];
    if (vanillaWave == NULL || sAssetCount == 0) {
        return vanillaWave;
    }
    name = SoundStore_SampleName(SoundStore_SampleIndex(vanillaWave));
    if (name == NULL) {
        return vanillaWave; /* not one of the game's samples (a wave of a square / wave voice, or already an override) */
    }
    snprintf(key, sizeof(key), "audio/%s", name);
    e = FindAssetEntry(key);
    if (e != NULL && e->kind == ASSET_KIND_WAVEDATA && e->data != NULL) {
        return (struct WaveData *)e->data;
    }
    return vanillaWave;
}

const void *ModAsset_ResolveRomOffset(u32 offset, const void *vanillaPtr)
{
    if (sAssetCount == 0) {
        return vanillaPtr;
    }
    char key[128];
    snprintf(key, sizeof(key), "rom/%06X", (unsigned)offset);
    const ModAssetEntry *e = FindAssetEntry(key);
    if (e != NULL && e->data != NULL) {
        return e->data;
    }
    return vanillaPtr;
}

/* ---------- Headless self-test for the Lua runtime (HEADLESS_TEST_MODS=1) ---------- */

static bool32 WriteTextFile(const char *path, const char *text)
{
    FILE *fp = fopen(path, "wb");
    if (fp == NULL) {
        return FALSE;
    }
    size_t len = strlen(text);
    bool32 ok = (fwrite(text, 1, len, fp) == len);
    fclose(fp);
    return ok;
}

static void PutLE16(u8 *p, u16 v)
{
    p[0] = (u8)v;
    p[1] = (u8)(v >> 8);
}

static void PutLE32(u8 *p, u32 v)
{
    p[0] = (u8)v;
    p[1] = (u8)(v >> 8);
    p[2] = (u8)(v >> 16);
    p[3] = (u8)(v >> 24);
}

/* Writes an uncompressed ("stored") .zip holding the given text files. */
static bool32 WriteStoredZip(const char *zipPath, const char *const *names, const char *const *texts, int count)
{
    FILE *fp = fopen(zipPath, "wb");
    if (fp == NULL) {
        return FALSE;
    }
    u8 central[4096];
    size_t centralLen = 0;
    u32 offset = 0;
    for (int i = 0; i < count; i++) {
        u32 size = (u32)strlen(texts[i]);
        u16 nameLen = (u16)strlen(names[i]);
        u32 crc = (u32)crc32(0L, (const Bytef *)texts[i], (uInt)size);
        u8 lh[30];
        memset(lh, 0, sizeof(lh));
        PutLE32(lh, 0x04034B50u);
        PutLE16(lh + 4, 20);
        PutLE32(lh + 14, crc);
        PutLE32(lh + 18, size);
        PutLE32(lh + 22, size);
        PutLE16(lh + 26, nameLen);
        fwrite(lh, 1, sizeof(lh), fp);
        fwrite(names[i], 1, nameLen, fp);
        fwrite(texts[i], 1, size, fp);

        if (centralLen + 46 + nameLen > sizeof(central)) {
            fclose(fp);
            return FALSE;
        }
        u8 *ch = central + centralLen;
        memset(ch, 0, 46);
        PutLE32(ch, 0x02014B50u);
        PutLE16(ch + 4, 20);
        PutLE16(ch + 6, 20);
        PutLE32(ch + 16, crc);
        PutLE32(ch + 20, size);
        PutLE32(ch + 24, size);
        PutLE16(ch + 28, nameLen);
        PutLE32(ch + 42, offset);
        memcpy(ch + 46, names[i], nameLen);
        centralLen += 46u + nameLen;
        offset += 30u + nameLen + size;
    }
    fwrite(central, 1, centralLen, fp);
    u8 eocd[22];
    memset(eocd, 0, sizeof(eocd));
    PutLE32(eocd, 0x06054B50u);
    PutLE16(eocd + 8, (u16)count);
    PutLE16(eocd + 10, (u16)count);
    PutLE32(eocd + 12, (u32)centralLen);
    PutLE32(eocd + 16, offset);
    bool32 ok = (fwrite(eocd, 1, sizeof(eocd), fp) == sizeof(eocd));
    fclose(fp);
    return ok;
}

static const char kSelfTestMainLua[] =
    "local util = require('lib.util')\n"
    "local function blocked(f) local ok = pcall(f); return not ok end\n"
    "assert(util.add(2, 3) == 5, 'require failed')\n"
    "assert(require('lib.util') == util, 'require cache failed')\n"
    "assert(io == nil and debug == nil and package == nil, 'io/debug/package must be absent')\n"
    "assert(dofile == nil and loadfile == nil and collectgarbage == nil, 'unsafe base functions exposed')\n"
    "assert(os.execute == nil and os.exit == nil and os.remove == nil and os.rename == nil and os.getenv == nil, 'unsafe os')\n"
    "assert(type(os.clock()) == 'number' and type(os.time()) == 'number', 'safe os subset missing')\n"
    "assert(blocked(function() require('../escape') end), 'require .. must be rejected')\n"
    "assert(blocked(function() require('lib/../../escape') end), 'require nested .. must be rejected')\n"
    "assert(blocked(function() require('/etc/passwd') end), 'absolute require must be rejected')\n"
    "assert(blocked(function() require('lib\\\\util') end), 'backslash require must be rejected')\n"
    "assert(blocked(function() string.format = nil end), 'stdlib must be read-only')\n"
    "assert(blocked(function() rawset(string, 'format', nil) end), 'rawset on stdlib must be rejected')\n"
    "assert(blocked(function() sa3.on = nil end), 'sa3 must be read-only')\n"
    "assert(getmetatable('') == false and getmetatable(_G) == false, 'metatables must be locked')\n"
    "assert(load('return 1 + 1')() == 2, 'text load failed')\n"
    "assert(load('\\27Lua') == nil, 'binary chunks must be rejected')\n"
    "selftest_global = 'private'\n"
    "sa3.on('selftest', function(n) return n * 2 end)\n"
    "sa3.on('selftest_error', function() error('boom') end)\n"
    "sa3.on('selftest_loop', function() while true do end end)\n"
    "sa3.on('selftest_loop_pcall', function() while true do pcall(function() while true do end end) end end)\n";

static const char kSelfTestUtilLua[] = "local M = {}\nfunction M.add(a, b) return a + b end\nreturn M\n";

static const char kSelfTestZipMainLua[] =
    "local util = require('lib.util')\n"
    "assert(selftest_global == nil, 'mod environments must be isolated')\n"
    "sa3.on('selftest_zip', function(n) return util.add(n, 1) end)\n";

static bool32 SelfTestFail(const char *what)
{
    fprintf(stderr, "[MOD_TEST] FAIL (lua): %s\n", what);
    return FALSE;
}

static const ModInfo *FindModInfoById(const char *id)
{
    int idx = FindModIndexById(id);
    return (idx >= 0) ? &sMods[idx].info : NULL;
}

static bool32 RunLuaSelfTestChecks(void)
{
    static const char *const kIds[] = { "selftest.lua_dir", "selftest.lua_zip", "selftest.lua_bad", "selftest.lua_dep",
                                        "selftest.lua_legacy" };
    ModLoader_Reload();
    for (size_t i = 0; i < ARRAY_COUNT(kIds); i++) {
        int idx = FindModIndexById(kIds[i]);
        if (idx < 0) {
            return SelfTestFail("fixture mod was not discovered");
        }
        ModLoader_SetModEnabled(idx, TRUE);
    }
    ModLoader_SaveOrder();
    ModLoader_Reload();

    const ModInfo *dirMod = FindModInfoById("selftest.lua_dir");
    const ModInfo *zipMod = FindModInfoById("selftest.lua_zip");
    const ModInfo *badMod = FindModInfoById("selftest.lua_bad");
    const ModInfo *depMod = FindModInfoById("selftest.lua_dep");
    const ModInfo *legacyMod = FindModInfoById("selftest.lua_legacy");
    if (dirMod == NULL || !dirMod->loadedOk) {
        return SelfTestFail("folder Lua mod did not load (sandbox assertions failed?)");
    }
    if (zipMod == NULL || !zipMod->loadedOk || !zipMod->isZip) {
        return SelfTestFail(".zip Lua mod did not load");
    }
    if (badMod == NULL || badMod->loadedOk || strcmp(badMod->statusMsg, "Lua error") != 0) {
        return SelfTestFail("syntax-error mod must be contained with status 'Lua error'");
    }
    if (depMod == NULL || depMod->loadedOk || strcmp(depMod->statusMsg, "Missing dep") != 0) {
        return SelfTestFail("mod with a missing dependency must report 'Missing dep'");
    }
    if (legacyMod == NULL || !legacyMod->loadedOk || strcmp(legacyMod->statusMsg, "Legacy dylib unsupported") != 0) {
        return SelfTestFail("native_lib mod must load its data and report 'Legacy dylib unsupported'");
    }

    int out = 0;
    if (!ModLua_Fire("selftest", "i>i", 21, &out) || out != 42) {
        return SelfTestFail("hook dispatch with result");
    }
    out = 0;
    if (!ModLua_Fire("selftest_zip", "i>i", 41, &out) || out != 42) {
        return SelfTestFail("zip mod hook + scoped require");
    }
    ModLua_Fire("selftest_error", "");
    if (ModLua_HasHooks("selftest_error")) {
        return SelfTestFail("failing hook must be disabled");
    }
    ModLua_Fire("selftest_loop", "");
    ModLua_Fire("selftest_loop_pcall", "");
    if (ModLua_HasHooks("selftest_loop") || ModLua_HasHooks("selftest_loop_pcall")) {
        return SelfTestFail("infinite-loop hooks must be stopped by the watchdog and disabled");
    }
    out = 0;
    if (!ModLua_Fire("selftest", "i>i", 4, &out) || out != 8) {
        return SelfTestFail("healthy hook must keep working after other hooks failed");
    }
    return TRUE;
}

/* Test support: copies the files of srcDir (not its sub-folders) into <mods>/<dirName>. */
bool32 ModLoader_InstallFixtureMod(const char *srcDir, const char *dirName)
{
    char modsDir[1024];
    char path[1536];
    ModLoader_GetModsDir(modsDir, sizeof(modsDir));
    snprintf(path, sizeof(path), "%s/%s", modsDir, dirName);
    RemoveDirRecursive(path);
    Platform_EnsureDir(path);
    DIR *d = opendir(srcDir);
    if (d == NULL) {
        return FALSE;
    }
    bool32 ok = TRUE;
    struct dirent *ent;
    while ((ent = readdir(d)) != NULL) {
        if (ent->d_name[0] == '.') {
            continue;
        }
        char src[1536];
        snprintf(src, sizeof(src), "%s/%s", srcDir, ent->d_name);
        size_t size = 0;
        u8 *data = ModUtil_ReadFile(src, &size);
        if (data == NULL) {
            continue; /* a folder */
        }
        snprintf(path, sizeof(path), "%s/%s/%s", modsDir, dirName, ent->d_name);
        FILE *fp = fopen(path, "wb");
        if (fp == NULL || fwrite(data, 1, size, fp) != size) {
            ok = FALSE;
        }
        if (fp != NULL) {
            fclose(fp);
        }
        free(data);
    }
    closedir(d);
    return ok;
}

void ModLoader_RemoveFixtureMod(const char *dirName)
{
    char modsDir[1024];
    char path[1536];
    ModLoader_GetModsDir(modsDir, sizeof(modsDir));
    snprintf(path, sizeof(path), "%s/%s", modsDir, dirName);
    RemoveDirRecursive(path);
}

bool32 ModLoader_RunLuaSelfTest(void)
{
    char modsDir[1024];
    char cacheRoot[1024];
    char path[1536];
    ModLoader_GetModsDir(modsDir, sizeof(modsDir));
    Platform_BuildPrefFilePath(cacheRoot, sizeof(cacheRoot), "mod_cache");

    static const char *const kDirs[] = { "zz_selftest_lua_dir", "zz_selftest_lua_bad", "zz_selftest_lua_dep", "zz_selftest_lua_legacy" };

    /* Fixtures are generated here and removed again: nothing is shipped in mods/. */
    snprintf(path, sizeof(path), "%s/zz_selftest_lua_dir/lib", modsDir);
    Platform_EnsureDir(path);
    snprintf(path, sizeof(path), "%s/zz_selftest_lua_dir/mod.json", modsDir);
    WriteTextFile(path, "{\"id\":\"selftest.lua_dir\",\"name\":\"Lua dir\",\"api_version\":2,\"entry\":\"main.lua\"}");
    snprintf(path, sizeof(path), "%s/zz_selftest_lua_dir/main.lua", modsDir);
    WriteTextFile(path, kSelfTestMainLua);
    snprintf(path, sizeof(path), "%s/zz_selftest_lua_dir/lib/util.lua", modsDir);
    WriteTextFile(path, kSelfTestUtilLua);

    snprintf(path, sizeof(path), "%s/zz_selftest_lua_bad", modsDir);
    Platform_EnsureDir(path);
    snprintf(path, sizeof(path), "%s/zz_selftest_lua_bad/mod.json", modsDir);
    WriteTextFile(path, "{\"id\":\"selftest.lua_bad\",\"name\":\"Lua bad\",\"api_version\":2}");
    snprintf(path, sizeof(path), "%s/zz_selftest_lua_bad/main.lua", modsDir);
    WriteTextFile(path, "this is not ( valid lua\n");

    snprintf(path, sizeof(path), "%s/zz_selftest_lua_dep", modsDir);
    Platform_EnsureDir(path);
    snprintf(path, sizeof(path), "%s/zz_selftest_lua_dep/mod.json", modsDir);
    WriteTextFile(path, "{\"id\":\"selftest.lua_dep\",\"name\":\"Lua dep\",\"api_version\":2,\"dependencies\":[\"selftest.not_installed\"]}");
    snprintf(path, sizeof(path), "%s/zz_selftest_lua_dep/main.lua", modsDir);
    WriteTextFile(path, "error('must never run')\n");

    snprintf(path, sizeof(path), "%s/zz_selftest_lua_legacy", modsDir);
    Platform_EnsureDir(path);
    snprintf(path, sizeof(path), "%s/zz_selftest_lua_legacy/mod.json", modsDir);
    WriteTextFile(path, "{\"id\":\"selftest.lua_legacy\",\"name\":\"Legacy\",\"api_version\":1,\"native_lib\":\"libold.dylib\"}");

    static const char *const kZipNames[] = { "mod.json", "main.lua", "lib/util.lua" };
    static const char *const kZipTexts[] = { "{\"id\":\"selftest.lua_zip\",\"name\":\"Lua zip\",\"api_version\":2,\"entry\":\"main.lua\"}",
                                             kSelfTestZipMainLua, kSelfTestUtilLua };
    char zipPath[1536];
    snprintf(zipPath, sizeof(zipPath), "%s/zz_selftest_lua_zip.zip", modsDir);
    bool32 ok = WriteStoredZip(zipPath, kZipNames, kZipTexts, 3);

    ok = ok && RunLuaSelfTestChecks();

    for (size_t i = 0; i < ARRAY_COUNT(kDirs); i++) {
        snprintf(path, sizeof(path), "%s/%s", modsDir, kDirs[i]);
        RemoveDirRecursive(path);
    }
    remove(zipPath);
    snprintf(path, sizeof(path), "%s/selftest.lua_zip", cacheRoot);
    RemoveDirRecursive(path);
    ModLoader_Reload();
    return ok;
}
