#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <math.h>
#include <png.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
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
#include "platform/shared/json_lite.h"
#include "platform/shared/mod_characters.h"
#include "platform/shared/mod_internal.h"
#include "platform/shared/sprite_store.h"
#include "platform/shared/palette_store.h"
#include "platform/shared/tilemap_store.h"
#include "platform/shared/stage_content_store.h"
#include "platform/shared/misc_store.h"
#include "platform/shared/tables_store.h"
#include "platform/shared/color_store.h"
#include "platform/shared/picture_store.h"
#include "platform/shared/mod_loader.h"
#include "platform/shared/mod_hash.h"
#include "platform/shared/mod_lua.h"
#include "platform/shared/mod_player_states.h"
#include "platform/shared/mod_lua_audio.h"
#include "platform/shared/mod_content.h"
#include "platform/shared/platform_paths.h"
#include "platform/shared/settings.h"
#include "platform/shared/video_config.h"
#include "platform/shared/mod_characters.h"
#include "platform/shared/mod_events.h"
#include "platform/shared/mod_sprites.h"
#include "platform/shared/mod_audio.h"
#include "platform/shared/mod_save.h"

#define MAX_CAMERA_PATCHES  128
#define MAX_PALETTE_SWAPS   64

typedef enum {
    ASSET_KIND_RAW = 0,
    ASSET_KIND_TILES_4BPP,
    ASSET_KIND_TILES_8BPP,
    ASSET_KIND_PALETTE,
} ModAssetKind;

typedef struct {
    char key[256];
    char filePath[1024];
    char modId[128]; /* the mod that supplied the file */
    ModAssetKind kind;
    void *data; /* NULL for one of the game's files: the store that owns it reads filePath itself */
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

/* The mods folder's mods, in load order (the Mods menu's list): grows with what is installed, up to
 * 65,535. It is not frozen at start: the Mods menu rebuilds it during play (RefreshDiscovery), and
 * nothing the game runs holds an entry of it. */
static GrowList sMods; /* LoadedModSlot */
static NameIndex sModIndex; /* id -> index in sMods */
static bool8 sModsReady;
#define SLOT(i)   (*GROW_LIST_AT(&sMods, LoadedModSlot, (i)))
#define sModCount ((int)sMods.count)

static void ModsListInit(void)
{
    if (!sModsReady) {
        GrowList_Init(&sMods, sizeof(LoadedModSlot), GROW_LIST_CEILING, "mods");
        NameIndex_Init(&sModIndex);
        sModsReady = TRUE;
    }
}

static const char *ModIdOf(void *ud, u32 i)
{
    const GrowList *list = (const GrowList *)ud;
    const LoadedModSlot *slot = (const LoadedModSlot *)GrowList_At(list, i);
    return (slot != NULL) ? slot->info.id : "";
}

static void RebuildModIndex(void)
{
    NameIndex_Clear(&sModIndex);
    for (u32 i = 0; i < sMods.count; i++) {
        NameIndex_Put(&sModIndex, SLOT(i).info.id, i, ModIdOf, &sMods);
    }
}

static void FreeSlotDeps(LoadedModSlot *slot)
{
    GrowList_Free(&slot->info.dependencies);
    GrowList_Free(&slot->info.optionalDependencies);
}

/* Every listed mod goes (their dependency lists with them); the list keeps its memory. */
static void ClearMods(void)
{
    ModsListInit();
    for (u32 i = 0; i < sMods.count; i++) {
        FreeSlotDeps(&SLOT(i));
    }
    GrowList_Clear(&sMods);
    NameIndex_Clear(&sModIndex);
}

/* Moves a slot (and the dependency lists it owns) to the end of `to`; FALSE when it cannot grow. */
static bool32 MoveSlotInto(GrowList *to, const LoadedModSlot *slot)
{
    char err[160];
    LoadedModSlot *dst = (LoadedModSlot *)GrowList_Add(to, err, sizeof(err));
    if (dst == NULL) {
        fprintf(stderr, "[MOD] '%s' is left out of the mods list: %s\n", slot->info.id, err);
        return FALSE;
    }
    *dst = *slot;
    return TRUE;
}

const char *ModInfo_Dependency(const GrowList *deps, int i)
{
    const ModDependency *d = (deps != NULL && i >= 0) ? (const ModDependency *)GrowList_At(deps, (u32)i) : NULL;
    return (d != NULL) ? d->id : "";
}

static ModAssetEntry *sAssets = NULL; /* grows as mods register files: no limit on their number */
static int sAssetCount = 0;
static int sAssetCap = 0;
static NameIndex sAssetIndex; /* key -> index in sAssets: the mixer and the stage loader ask by key during play */
static bool8 sAssetIndexReady;

static const char *AssetKeyAt(void *ud, u32 i)
{
    (void)ud;
    return ((int)i < sAssetCount) ? sAssets[i].key : "";
}
static bool8 sLoadingMods = FALSE; /* LoadEnabledMods is running */

static ModPhysicsPatch sPhysicsPatch = { FALSE, 1.0f, 1.0f, 1.0f, 0 };
static ModCameraBoundPatch sCameraPatches[MAX_CAMERA_PATCHES];
static int sCameraPatchCount = 0;
static ModPaletteSwap sPaletteSwaps[MAX_PALETTE_SWAPS];
static int sPaletteSwapCount = 0;

static bool32 RegisterAssetOverrideInternal(const char *assetKey, const char *filePath, ModAssetKind kindHint, const char *modId);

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

/* An asset key is a path under the assets without its extension ("obj_palettes/pal_012"); a key
 * given with one ("obj_palettes/pal_012.pal", as sa3.assets.replace may name a file) loses it. */
static void AssetKeyOf(const char *path, char *out, size_t outSize)
{
    const char *slash = strrchr(path, '/');
    const char *dot = strrchr(path, '.');
    snprintf(out, outSize, "%s", path);
    if (dot != NULL && (slash == NULL || dot > slash) && dot != path && dot[-1] != '/' && (size_t)(dot - path) < outSize) {
        out[dot - path] = '\0';
    }
}

static bool32 RegisterAssetOverrideInternal(const char *assetKey, const char *filePath, ModAssetKind kindHint, const char *modId)
{
    if (assetKey == NULL || filePath == NULL) {
        return FALSE;
    }

    ModAssetEntry temp;
    memset(&temp, 0, sizeof(temp));
    if (PaletteStore_Find(assetKey) >= 0 || SpriteStore_FindFile(assetKey) >= 0 || TilemapStore_Find(assetKey) >= 0
        || StageContentStore_Find(assetKey) >= 0 || MiscStore_Find(assetKey) >= 0 || TablesStore_Find(assetKey) >= 0
        || Colors_IsGameFile(assetKey)) {
        /* one of the game's palette, picture or colour list files: its store reads it, with its
         * own rules, once every folder has loaded (PaletteStore_ApplyMods, SpriteStore_ApplyMods;
         * a colour list file is a definition the content loader reads) */
    } else if (strncmp(assetKey, "sprites/", 8) == 0 && EndsWithCaseInsensitive(filePath, ".png")) {
        /* a pose picture of a folder's own animation (sprites/<id>/<n>.png): a picture of any size,
         * read by the picture store when its animation is built (LUA_MOD_PLAN Section 0.0 rule 11),
         * never as 8x8 tiles. Only its path is kept here. */
    } else if (!LoadAssetBuffer(filePath, kindHint, &temp)) {
        fprintf(stderr, "[MOD] Failed to load asset override '%s' from '%s'\n", assetKey, filePath);
        return FALSE;
    }

    /* Update existing key if higher-priority mod overrides earlier mod */
    if (!sAssetIndexReady) {
        NameIndex_Init(&sAssetIndex);
        sAssetIndexReady = TRUE;
    }
    {
        int i = NameIndex_Get(&sAssetIndex, assetKey, AssetKeyAt, NULL);
        if (i >= 0) {
            free(sAssets[i].data);
            free(sAssets[i].extraPalette);
            snprintf(sAssets[i].filePath, sizeof(sAssets[i].filePath), "%s", filePath);
            snprintf(sAssets[i].modId, sizeof(sAssets[i].modId), "%s", (modId != NULL) ? modId : "");
            sAssets[i].data = temp.data;
            sAssets[i].size = temp.size;
            sAssets[i].extraPalette = temp.extraPalette;
            sAssets[i].extraPaletteSize = temp.extraPaletteSize;
            sAssets[i].kind = temp.kind;
            return TRUE;
        }
    }

    if (sAssetCount >= sAssetCap) {
        int cap = (sAssetCap == 0) ? 256 : sAssetCap * 2;
        ModAssetEntry *grown = (ModAssetEntry *)realloc(sAssets, (size_t)cap * sizeof(ModAssetEntry));
        if (grown == NULL) {
            fprintf(stderr, "[MOD] Out of memory registering asset override '%s'\n", assetKey);
            free(temp.data);
            free(temp.extraPalette);
            return FALSE;
        }
        memset(grown + sAssetCap, 0, (size_t)(cap - sAssetCap) * sizeof(ModAssetEntry));
        sAssets = grown;
        sAssetCap = cap;
    }

    snprintf(sAssets[sAssetCount].key, sizeof(sAssets[sAssetCount].key), "%s", assetKey);
    snprintf(sAssets[sAssetCount].filePath, sizeof(sAssets[sAssetCount].filePath), "%s", filePath);
    snprintf(sAssets[sAssetCount].modId, sizeof(sAssets[sAssetCount].modId), "%s", (modId != NULL) ? modId : "");
    sAssets[sAssetCount].data = temp.data;
    sAssets[sAssetCount].size = temp.size;
    sAssets[sAssetCount].extraPalette = temp.extraPalette;
    sAssets[sAssetCount].extraPaletteSize = temp.extraPaletteSize;
    sAssets[sAssetCount].kind = temp.kind;
    sAssetCount++;
    NameIndex_Put(&sAssetIndex, sAssets[sAssetCount - 1].key, (u32)(sAssetCount - 1), AssetKeyAt, NULL);
    return TRUE;
}

static const ModAssetEntry *FindAssetEntry(const char *key)
{
    int i = (sAssetIndexReady && key != NULL) ? NameIndex_Get(&sAssetIndex, key, AssetKeyAt, NULL) : -1;
    return (i >= 0) ? &sAssets[i] : NULL;
}

static void StripExtension(const char *in, char *out, size_t outSize)
{
    snprintf(out, outSize, "%s", in);
    char *dot = strrchr(out, '.');
    if (dot != NULL) {
        *dot = '\0';
    }
}

/* Files the folder's definitions are, not files the game reads at a path: its Lua, its colour
 * lists (.pal, .gpl and .hex files under colors/) and its sound cues (cues/). */
static bool32 IsDefinitionOrText(const char *rel)
{
    const char *dot = strrchr(rel, '.');
    if (strchr(rel, '/') == NULL) {
        return TRUE; /* mod.json, patches.json, main.lua, a readme: nothing at the root is a game file */
    }
    if (strncmp(rel, "cues/", 5) == 0) {
        return TRUE;
    }
    if (dot == NULL) {
        return FALSE;
    }
    if (strcasecmp(dot, ".lua") == 0 || strcasecmp(dot, ".md") == 0 || strcasecmp(dot, ".txt") == 0) {
        if (strcmp(rel, "stages/contents.lua") == 0 || MiscStore_Find(rel) >= 0 || TablesStore_Find(rel) >= 0) {
            return FALSE;
        }
        return TRUE;
    }
    return strncmp(rel, "colors/", 7) == 0 && (strcasecmp(dot, ".pal") == 0 || strcasecmp(dot, ".gpl") == 0 || strcasecmp(dot, ".hex") == 0);
}

/* The folder's files at the game's paths (sprites/sonic/idle/1.png): each stands for the file at
 * that path, for whatever reads it. */
static void ScanModAssetsRecursive(const char *root, const char *relSubDir, const char *modId)
{
    char fullDir[1024];
    if (relSubDir[0] != '\0') {
        snprintf(fullDir, sizeof(fullDir), "%s/%s", root, relSubDir);
    } else {
        snprintf(fullDir, sizeof(fullDir), "%s", root);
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
        snprintf(childFull, sizeof(childFull), "%s/%s", root, childRel);

        struct stat st;
        if (stat(childFull, &st) != 0) {
            continue;
        }
        if (S_ISDIR(st.st_mode)) {
            ScanModAssetsRecursive(root, childRel, modId);
        } else if (S_ISREG(st.st_mode) && !IsDefinitionOrText(childRel)) {
            char key[256];
            StripExtension(childRel, key, sizeof(key));
            ModAssetKind hint = ASSET_KIND_RAW;
            if (strstr(key, "_pal") != NULL) {
                hint = ASSET_KIND_PALETTE;
            }
            RegisterAssetOverrideInternal(key, childFull, hint, modId);
        }
    }
    closedir(dir);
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

    JsonValue *palSwaps = Json_Get(root, "palette_swaps");
    if (palSwaps != NULL && palSwaps->type == JSON_OBJECT) {
        for (size_t i = 0; i < palSwaps->count && sPaletteSwapCount < MAX_PALETTE_SWAPS; i++) {
            const char *k = palSwaps->keys[i];
            JsonValue *arr = palSwaps->items[i];
            if (arr != NULL && arr->type == JSON_ARRAY) {
                bool8 isObj = FALSE; /* sprite colours are colour lists now (sa3.colors, colors/<name>.pal) */
                bool8 isBg = (strncmp(k, "bg_pal_", 7) == 0);
                if (isBg) {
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

static bool32 IsSafeModId(const char *id);
static void SanitizeModId(const char *raw, char *out, size_t outSize);

typedef struct {
    bool32 valid;
    int apiVersion;
    char version[64];
    char id[128];
    bool32 hasMainLua;
} SeedZipMeta;

static int CompareDottedVersions(const char *a, const char *b)
{
    const char *pa = (a != NULL) ? a : "";
    const char *pb = (b != NULL) ? b : "";
    while (*pa != '\0' || *pb != '\0') {
        while (*pa == '.') {
            pa++;
        }
        while (*pb == '.') {
            pb++;
        }
        if (*pa == '\0' && *pb == '\0') {
            return 0;
        }
        if (isdigit((unsigned char)*pa) || isdigit((unsigned char)*pb)) {
            char *ea = NULL;
            char *eb = NULL;
            long va = isdigit((unsigned char)*pa) ? strtol(pa, &ea, 10) : 0;
            long vb = isdigit((unsigned char)*pb) ? strtol(pb, &eb, 10) : 0;
            if (va != vb) {
                return (va < vb) ? -1 : 1;
            }
            pa = (ea != NULL && ea != pa) ? ea : ((*pa != '\0') ? pa + 1 : pa);
            pb = (eb != NULL && eb != pb) ? eb : ((*pb != '\0') ? pb + 1 : pb);
        } else {
            if (*pa != *pb) {
                return ((unsigned char)*pa < (unsigned char)*pb) ? -1 : 1;
            }
            if (*pa != '\0') {
                pa++;
            }
            if (*pb != '\0') {
                pb++;
            }
        }
    }
    return 0;
}

static SeedZipMeta InspectSeedZip(const char *zipPath)
{
    SeedZipMeta meta;
    memset(&meta, 0, sizeof(meta));
    size_t jsonSize = 0;
    u8 *raw = ZipReadEntry(zipPath, "mod.json", &jsonSize);
    if (raw != NULL) {
        JsonValue *manifest = Json_Parse((const char *)raw);
        free(raw);
        if (manifest != NULL && manifest->type == JSON_OBJECT) {
            meta.valid = TRUE;
            meta.apiVersion = Json_GetInt(manifest, "api_version", 1);
            snprintf(meta.version, sizeof(meta.version), "%s", Json_GetString(manifest, "version", ""));
            snprintf(meta.id, sizeof(meta.id), "%s", Json_GetString(manifest, "id", ""));
        }
        Json_Free(manifest);
    }
    size_t luaSize = 0;
    u8 *luaRaw = ZipReadEntry(zipPath, "main.lua", &luaSize);
    if (luaRaw != NULL) {
        meta.hasMainLua = TRUE;
        free(luaRaw);
    }
    return meta;
}

static bool32 DefaultZipNeedsUpgrade(const SeedZipMeta *dst, const SeedZipMeta *src)
{
    if (!src->valid) {
        return FALSE;
    }
    if (!dst->valid) {
        return TRUE;
    }
    if (dst->apiVersion < SA3_LUA_API_VERSION && src->apiVersion >= SA3_LUA_API_VERSION) {
        return TRUE;
    }
    if (dst->apiVersion < src->apiVersion) {
        return TRUE;
    }
    if (!dst->hasMainLua && src->hasMainLua) {
        return TRUE;
    }
    if (dst->apiVersion == src->apiVersion && src->version[0] != '\0' && CompareDottedVersions(dst->version, src->version) < 0) {
        return TRUE;
    }
    return FALSE;
}

static void InvalidateSeedModCache(const char *cacheRoot, const char *zipFileName, const char *oldId, const char *newId)
{
    char stem[128];
    char safeId[128];
    char cacheDir[1280];
    StripExtension(zipFileName, stem, sizeof(stem));
    SanitizeModId(stem, safeId, sizeof(safeId));
    snprintf(cacheDir, sizeof(cacheDir), "%s/%s", cacheRoot, safeId);
    RemoveDirRecursive(cacheDir);
    if (oldId != NULL && oldId[0] != '\0' && IsSafeModId(oldId) && strcmp(oldId, safeId) != 0) {
        snprintf(cacheDir, sizeof(cacheDir), "%s/%s", cacheRoot, oldId);
        RemoveDirRecursive(cacheDir);
    }
    if (newId != NULL && newId[0] != '\0' && IsSafeModId(newId) && strcmp(newId, safeId) != 0) {
        snprintf(cacheDir, sizeof(cacheDir), "%s/%s", cacheRoot, newId);
        RemoveDirRecursive(cacheDir);
    }
}

static void SeedDefaultModsIfNeeded(const char *prefModsDir)
{
    char markerPath[1280];
    snprintf(markerPath, sizeof(markerPath), "%s/.sa3mac_seeded", prefModsDir);
    struct stat st;
    bool32 alreadySeeded = (stat(markerPath, &st) == 0);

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

    char cacheRoot[1024];
    Platform_BuildPrefFilePath(cacheRoot, sizeof(cacheRoot), "mod_cache");

    for (size_t z = 0; z < sizeof(kSampleZips) / sizeof(kSampleZips[0]); z++) {
        char dstZip[1280];
        struct stat dstSt;
        snprintf(dstZip, sizeof(dstZip), "%s/%s", prefModsDir, kSampleZips[z]);
        bool32 dstExists = (stat(dstZip, &dstSt) == 0);
        if (alreadySeeded && !dstExists) {
            continue;
        }
        for (int d = 0; srcDirs[d] != NULL; d++) {
            char srcZip[1280];
            struct stat srcSt;
            snprintf(srcZip, sizeof(srcZip), "%s/%s", srcDirs[d], kSampleZips[z]);
            if (stat(srcZip, &srcSt) != 0 || !S_ISREG(srcSt.st_mode)) {
                continue;
            }
            if (dstExists && (strcmp(srcZip, dstZip) == 0 || (srcSt.st_dev == dstSt.st_dev && srcSt.st_ino == dstSt.st_ino))) {
                break;
            }
            if (!dstExists) {
                if (CopyBinaryFile(srcZip, dstZip)) {
                    fprintf(stderr, "[MOD] Seeded default mod '%s'\n", dstZip);
                }
            } else {
                SeedZipMeta dstMeta = InspectSeedZip(dstZip);
                SeedZipMeta srcMeta = InspectSeedZip(srcZip);
                if (DefaultZipNeedsUpgrade(&dstMeta, &srcMeta)) {
                    if (CopyBinaryFile(srcZip, dstZip)) {
                        InvalidateSeedModCache(cacheRoot, kSampleZips[z], dstMeta.id, srcMeta.id);
                        fprintf(stderr, "[MOD] Upgraded default mod '%s' (API v%d -> v%d, %s -> %s)\n", dstZip, dstMeta.apiVersion,
                                srcMeta.apiVersion, dstMeta.version[0] ? dstMeta.version : "?",
                                srcMeta.version[0] ? srcMeta.version : "?");
                    }
                }
            }
            break;
        }
    }

    if (!alreadySeeded) {
        FILE *fp = fopen(markerPath, "w");
        if (fp != NULL) {
            fputs("seeded\n", fp);
            fclose(fp);
        }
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
    const char *where = (isZip && archivePath != NULL) ? archivePath : dirPath; /* names the mod in errors */
    char err[200];
    ModsListInit();
    int existingIdx = NameIndex_Get(&sModIndex, id, ModIdOf, &sMods);
    LoadedModSlot *slot;
    if (existingIdx >= 0) {
        slot = &SLOT(existingIdx);
        FreeSlotDeps(slot);
    } else {
        slot = (LoadedModSlot *)GrowList_Add(&sMods, err, sizeof(err));
        if (slot == NULL) {
            char msg[1400];
            snprintf(msg, sizeof(msg), "%s: the mod '%s' is left out: %s", where, id, err);
            fprintf(stderr, "[MOD] %s\n", msg);
            ModConsole_Add(MOD_LOG_ERROR, id, msg);
            return;
        }
        NameIndex_Put(&sModIndex, id, sMods.count - 1, ModIdOf, &sMods);
    }
    memset(slot, 0, sizeof(*slot));
    GrowList_Init(&slot->info.dependencies, sizeof(ModDependency), GROW_LIST_CEILING, "dependencies");
    GrowList_Init(&slot->info.optionalDependencies, sizeof(ModDependency), GROW_LIST_CEILING, "optional dependencies");
    snprintf(slot->info.id, sizeof(slot->info.id), "%s", id);
    snprintf(slot->info.name, sizeof(slot->info.name), "%s", Json_GetString(manifest, "name", id));
    snprintf(slot->info.version, sizeof(slot->info.version), "%s", Json_GetString(manifest, "version", "1.0.0"));
    snprintf(slot->info.author, sizeof(slot->info.author), "%s", Json_GetString(manifest, "author", "Unknown"));
    snprintf(slot->info.description, sizeof(slot->info.description), "%s", Json_GetString(manifest, "description", ""));
    snprintf(slot->info.dirPath, sizeof(slot->info.dirPath), "%s", dirPath);
    snprintf(slot->info.nativeLib, sizeof(slot->info.nativeLib), "%s", Json_GetString(manifest, "native_lib", ""));
    slot->info.patchesFile[0] = '\0';
    slot->info.apiVersion = Json_GetInt(manifest, "api_version", SA3_LUA_API_VERSION);
    {
        /* mod.json says who the mod is; what it changes is in its files (LUA_MOD_PLAN.md 0.0 rule 13) */
        static const char *const kKnown[] = { "id",           "name",         "version",      "author",
                                              "description",  "api_version",  "dependencies", "optional_dependencies",
                                              "native_lib" };
        for (size_t k = 0; manifest != NULL && manifest->type == JSON_OBJECT && k < manifest->count; k++) {
            bool32 known = FALSE;
            for (size_t i = 0; i < ARRAY_COUNT(kKnown); i++) {
                known |= strcmp(manifest->keys[k], kKnown[i]) == 0;
            }
            if (!known) {
                char msg[300];
                snprintf(msg, sizeof(msg), "mod.json: \"%s\" is not read (mod.json holds the mod's id, name, version, author, "
                         "description, api_version and dependencies; its content is its files)", manifest->keys[k]);
                fprintf(stderr, "[MOD] %s: %s\n", id, msg);
                ModConsole_Add(MOD_LOG_WARN, id, msg);
            }
        }
        /* each list is sized by what mod.json lists (LIMITS_PLAN.md Kind B) */
        static const char *const kDepKeys[2] = { "dependencies", "optional_dependencies" };
        GrowList *const depLists[2] = { &slot->info.dependencies, &slot->info.optionalDependencies };
        for (int k = 0; k < 2; k++) {
            JsonValue *deps = Json_Get(manifest, kDepKeys[k]);
            if (deps == NULL || deps->type != JSON_ARRAY) {
                continue;
            }
            for (size_t d = 0; d < deps->count; d++) {
                ModDependency *dep;
                if (deps->items[d] == NULL || deps->items[d]->type != JSON_STRING) {
                    continue;
                }
                dep = (ModDependency *)GrowList_Add(depLists[k], err, sizeof(err));
                if (dep == NULL) {
                    char msg[1400];
                    snprintf(msg, sizeof(msg), "%s: mod.json: \"%s\" from '%s' on are left out: %s", where, kDepKeys[k],
                             deps->items[d]->strVal, err);
                    fprintf(stderr, "[MOD] %s: %s\n", id, msg);
                    ModConsole_Add(MOD_LOG_ERROR, id, msg);
                    break;
                }
                snprintf(dep->id, sizeof(dep->id), "%s", deps->items[d]->strVal);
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

    /* every entry of the folder (a scratch list, sized by the folder) */
    char **names = NULL;
    int nameCount = 0, nameCap = 0;
    struct dirent *ent;
    while ((ent = readdir(dir)) != NULL) {
        if (ent->d_name[0] == '.') {
            continue;
        }
        if (nameCount == nameCap) {
            char **grown;
            nameCap = nameCap ? nameCap * 2 : 64;
            grown = (char **)realloc(names, sizeof(char *) * (size_t)nameCap);
            if (grown == NULL) {
                break;
            }
            names = grown;
        }
        names[nameCount++] = strdup(ent->d_name);
    }
    closedir(dir);

    if (nameCount > 1) {
        qsort(names, (size_t)nameCount, sizeof(char *), CmpDirentNames);
    }

    char cacheRoot[1024];
    Platform_BuildPrefFilePath(cacheRoot, sizeof(cacheRoot), "mod_cache");

    for (int i = 0; i < nameCount; i++) {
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
    free(names);
}

static void ApplySavedModOrder(void)
{
    char orderPath[1088];
    Platform_BuildPrefFilePath(orderPath, sizeof(orderPath), "mods_order.json");
    JsonValue *root = Json_ParseFile(orderPath);
    if (root == NULL || root->type != JSON_ARRAY) {
        Json_Free(root);
        /* Fallback to settings.json enabled_mods list if mods_order.json doesn't exist yet */
        for (int i = 0; i < Settings_EnabledModCount(); i++) {
            int j = NameIndex_Get(&sModIndex, Settings_EnabledMod(i), ModIdOf, &sMods);
            if (j >= 0) {
                SLOT(j).info.enabled = TRUE;
            }
        }
        return;
    }

    /* the order file's mods first, in its order; then the rest as found. Each slot moves once. */
    GrowList reordered;
    bool8 *used = (bool8 *)calloc((size_t)sModCount + 1, sizeof(bool8));
    GrowList_Init(&reordered, sizeof(LoadedModSlot), GROW_LIST_CEILING, "mods");
    if (used == NULL || !GrowList_Reserve(&reordered, sMods.count, NULL, 0)) {
        free(used);
        GrowList_Free(&reordered);
        Json_Free(root);
        return;
    }

    for (size_t i = 0; i < root->count; i++) {
        JsonValue *item = root->items[i];
        if (item == NULL || item->type != JSON_OBJECT) {
            continue;
        }
        const char *id = Json_GetString(item, "id", "");
        bool32 enabled = Json_GetBool(item, "enabled", FALSE);
        int j = NameIndex_Get(&sModIndex, id, ModIdOf, &sMods);
        if (j >= 0 && !used[j]) {
            SLOT(j).info.enabled = enabled ? TRUE : FALSE;
            MoveSlotInto(&reordered, &SLOT(j));
            used[j] = TRUE;
        }
    }

    for (int j = 0; j < sModCount; j++) {
        if (!used[j]) {
            MoveSlotInto(&reordered, &SLOT(j));
        }
    }

    free(used);
    GrowList_Free(&sMods); /* the slots (and their dependency lists) are in `reordered` now */
    sMods = reordered;
    RebuildModIndex();
    Json_Free(root);
}

static void TearDownModsForReload(void)
{
    /* Fires every mod's "shutdown" hook and closes the Lua VM. */
    ModLua_Shutdown();
    for (int i = sModCount - 1; i >= 0; i--) {
        SLOT(i).info.loadedOk = FALSE;
        SLOT(i).loadState = LOAD_STATE_NONE;
    }

    for (int i = 0; i < sAssetCount; i++) {
        free(sAssets[i].data);
        free(sAssets[i].extraPalette);
    }
    if (sAssets != NULL) {
        memset(sAssets, 0, (size_t)sAssetCap * sizeof(ModAssetEntry));
    }
    sAssetCount = 0;
    if (sAssetIndexReady) {
        NameIndex_Clear(&sAssetIndex);
    }
    PaletteStore_Reset(); /* the game's own colours until the next mods are applied */
    SpriteStore_Reset();  /* the game's own animations and pictures */
    TilemapStore_Reset(); /* the game's own stage/BG/menu tilemaps and pictures */
    StageContentStore_Reset(); /* the game's own stage entity/ring placements */
    MiscStore_Reset();         /* the game's own demos, special stage courses, and misc tables */
    TablesStore_Reset();       /* the game's own tables and notification text */
    Pictures_ResetMods(); /* the mods' pictures go */
    ColorStore_ResetMods(); /* the game's own colour lists, no mod's list or look */

    sCameraPatchCount = 0;
    ModAudio_Reset(); /* mod cues, their sounds and every replacement */
    sPaletteSwapCount = 0;
    sPhysicsPatch.active = FALSE;
    sPhysicsPatch.speedScale = 1.0f;
    sPhysicsPatch.jumpScale = 1.0f;
    sPhysicsPatch.gravityScale = 1.0f;
    sPhysicsPatch.maxSpeedOverride = 0;
}

static int FindModIndexById(const char *id) { return (id != NULL && sModsReady) ? NameIndex_Get(&sModIndex, id, ModIdOf, &sMods) : -1; }

/* See mod_loader.h. */
u8 *ModLoader_ReadModFile(const char *modId, const char *relPath, size_t *outSize)
{
    int index;
    char path[2100];
    if (outSize != NULL) {
        *outSize = 0;
    }
    if (!ModLua_IsSafeRelPath(relPath)) {
        return NULL;
    }
    if (modId != NULL && strcmp(modId, "vanilla") == 0) {
        char vanillaDir[1024];
        Platform_GetVanillaDir(vanillaDir, sizeof(vanillaDir));
        if (vanillaDir[0] == '\0') {
            return NULL;
        }
        snprintf(path, sizeof(path), "%s/%s", vanillaDir, relPath);
        return ModUtil_ReadFile(path, outSize);
    }
    index = (modId != NULL) ? FindModIndexById(modId) : -1;
    if (index < 0) {
        return NULL;
    }
    if (SLOT(index).info.isZip) {
        return ZipReadEntry(SLOT(index).info.archivePath, relPath, outSize);
    }
    snprintf(path, sizeof(path), "%s/%s", SLOT(index).info.dirPath, relPath);
    return ModUtil_ReadFile(path, outSize);
}

static bool32 LoadModSlot(int index)
{
    LoadedModSlot *slot = &SLOT(index);
    if (slot->loadState == LOAD_STATE_OK) {
        return TRUE;
    }
    if (slot->loadState == LOAD_STATE_FAILED || slot->loadState == LOAD_STATE_LOADING) {
        return FALSE; /* failed earlier, or a dependency cycle */
    }
    slot->loadState = LOAD_STATE_LOADING;

    if (slot->info.apiVersion != SA3_LUA_API_VERSION) {
        snprintf(slot->info.statusMsg, sizeof(slot->info.statusMsg), "API v%d unsupported", slot->info.apiVersion);
        fprintf(stderr, "[MOD] Skipping '%s': unsupported api_version %d (supported: %d).\n", slot->info.id, slot->info.apiVersion,
                SA3_LUA_API_VERSION);
        slot->loadState = LOAD_STATE_FAILED;
        return FALSE;
    }

    /* Dependencies must be present, enabled and load cleanly before this mod runs. */
    for (int d = 0; d < (int)slot->info.dependencies.count; d++) {
        const char *depId = ModInfo_Dependency(&slot->info.dependencies, d);
        int depIdx = FindModIndexById(depId);
        if (depIdx < 0 || !SLOT(depIdx).info.enabled || !LoadModSlot(depIdx)) {
            snprintf(slot->info.statusMsg, sizeof(slot->info.statusMsg), "Missing dep");
            fprintf(stderr, "[MOD] Skipping '%s': dependency '%s' is %s.\n", slot->info.id, depId,
                    (depIdx < 0) ? "not installed" : (!SLOT(depIdx).info.enabled ? "disabled" : "not loadable"));
            slot->loadState = LOAD_STATE_FAILED;
            return FALSE;
        }
    }

    /* Optional dependencies load first when they are there; this mod runs either way. */
    for (int d = 0; d < (int)slot->info.optionalDependencies.count; d++) {
        int depIdx = FindModIndexById(ModInfo_Dependency(&slot->info.optionalDependencies, d));
        if (depIdx >= 0 && depIdx != index && SLOT(depIdx).info.enabled) {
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

    ScanModAssetsRecursive(slot->info.dirPath, "", slot->info.id);

    if (slot->info.patchesFile[0] != '\0' && ModLua_IsSafeRelPath(slot->info.patchesFile)) {
        char patchesPath[1536];
        snprintf(patchesPath, sizeof(patchesPath), "%s/%s", slot->info.dirPath, slot->info.patchesFile);
        ApplyPatchesJson(patchesPath, slot->info.id);
    }

    const char *status = "Active";

    /* the folder's definition files, then its main.lua (ModLua_LoadFolder) */
    if (ModLua_LoadFolder(slot->info.id, slot->info.dirPath) < 0) {
        snprintf(slot->info.statusMsg, sizeof(slot->info.statusMsg), "Lua error");
        fprintf(stderr, "[MOD] '%s': its main.lua failed; its Lua hooks are disabled.\n", slot->info.id);
        slot->loadState = LOAD_STATE_FAILED;
        return FALSE;
    }

    if (slot->info.nativeLib[0] != '\0') {
        /* Native code mods are gone for good: mods are data + Lua only. */
        status = "Legacy dylib unsupported";
        fprintf(stderr, "[MOD] '%s': native_lib '%s' ignored (native dylib mods are no longer supported; port it to Lua).\n",
                slot->info.id, slot->info.nativeLib);
    }

    slot->info.loadedOk = TRUE;
    slot->loadState = LOAD_STATE_OK;
    snprintf(slot->info.statusMsg, sizeof(slot->info.statusMsg), "%s", status);
    fprintf(stderr, "[MOD] Loaded '%s' (%s)\n", slot->info.name, slot->info.id);
    return TRUE;
}

static void LoadEnabledMods(void)
{
    sLoadingMods = TRUE;
    Content_Reset();
    if (!ModLua_Init()) {
        fprintf(stderr, "[MOD] Failed to create the Lua VM; Lua mods are unavailable.\n");
    } else {
        /* the game's content: what the stores read from the game's files, then data/lua/ */
        ModLuaContent_RecordGame();
        ModLuaAudio_RecordGame();
        ModLuaStates_RecordGame();
        ModLua_LoadVanilla();
    }
    for (int i = 0; i < sModCount; i++) {
        SLOT(i).loadState = LOAD_STATE_NONE;
    }
    for (int i = 0; i < sModCount; i++) {
        if (!SLOT(i).info.enabled) {
            snprintf(SLOT(i).info.statusMsg, sizeof(SLOT(i).info.statusMsg), "Disabled");
            continue;
        }
        LoadModSlot(i);
    }
    /* every mod has registered its files: the game's files they replace go into the game's tables */
    PaletteStore_ApplyMods();
    SpriteStore_ApplyMods();
    TilemapStore_ApplyMods();
    StageContentStore_ApplyMods();
    MiscStore_ApplyMods();
    TablesStore_ApplyMods();
    /* every folder has loaded: the animations, colours and looks the characters name by id, and
     * the characters their interactions name */
    ModLuaContent_ResolveCharacters();
    if (ModChar_CheckPlayable() != 0) {
        ModLua_LogLevel(-1, MOD_LOG_ERROR,
                        "the content folders disable every character: none would be playable, so none is disabled (keep at least "
                        "one character that sa3.characters.disable does not take off the roster)");
    }
    ModChar_ResolveInteractions();
    ModChar_SanitizeActivePlayers();
    for (int m = -1; m < ModLua_ModCount(); m++) {
        ModAudio_ReportReserved(m, m < 0 ? "vanilla" : ModLua_ModId(m)); /* sound fields naming a cue no folder added */
    }
    Content_CheckReferences();
    sLoadingMods = FALSE;
    /* Every folder has loaded and the resolve pass has run: the game starts. The lists of loaded
     * content (characters, moves, animations, colours, mods, events, hooks, ...) are frozen, so
     * nothing that holds an entry sees it move during play (LIMITS_PLAN.md Section 2 item 1). */
    ModLimits_FreezeAll();
}

bool32 ModLoader_IsLoadingMods(void) { return sLoadingMods; }

const char *ModAsset_FilePath(const char *key, const char **modId)
{
    const ModAssetEntry *e = (key != NULL) ? FindAssetEntry(key) : NULL;
    if (modId != NULL) {
        *modId = (e != NULL) ? e->modId : NULL;
    }
    return (e != NULL) ? e->filePath : NULL;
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
    /* the start path: the lists of loaded content may grow again until the next FreezeAll */
    ModLimits_UnfreezeAll();
    TearDownModsForReload();
    ClearMods();
    ModConsole_InitLog();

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
    ClearMods();
    ModConsole_CloseLog();
}

bool32 ModLoader_Reload(void)
{
    ModHash_Reset();
    ModLoader_Init();
    ModSave_BootInit();
    return TRUE;
}

void ModLoader_RefreshDiscovery(void)
{
    /* Only the list the Mods menu shows is rebuilt. Nothing is loaded or unloaded here: the set of
     * mods in force changes at the next reset (LUA_MOD_PLAN.md 0.0 rule 10). */
    ModsListInit();
    GrowList prev = sMods; /* the old list, with the slots (and dependency lists) it owns */

    char prefModsDir[1024];
    ModLoader_GetModsDir(prefModsDir, sizeof(prefModsDir));
    SeedDefaultModsIfNeeded(prefModsDir);

    memset(&sMods, 0, sizeof(sMods));
    GrowList_Init(&sMods, sizeof(LoadedModSlot), GROW_LIST_CEILING, "mods");
    NameIndex_Clear(&sModIndex);
    DiscoverModsInDirectory(prefModsDir);

    /* Keep the user's in-memory order and toggles and what was loaded at start. Each slot of the
     * new list moves into `reordered` once; an old slot moves only when its mod is gone. */
    GrowList reordered;
    bool8 *used = (bool8 *)calloc((size_t)sModCount + 1, sizeof(bool8));
    bool8 *prevMoved = (bool8 *)calloc((size_t)prev.count + 1, sizeof(bool8));
    GrowList_Init(&reordered, sizeof(LoadedModSlot), GROW_LIST_CEILING, "mods");

    for (u32 p = 0; used != NULL && prevMoved != NULL && p < prev.count; p++) {
        LoadedModSlot *old = GROW_LIST_AT(&prev, LoadedModSlot, p);
        int j = NameIndex_Get(&sModIndex, old->info.id, ModIdOf, &sMods);
        if (j >= 0 && !used[j]) {
            LoadedModSlot *now = &SLOT(j);
            now->info.enabled = old->info.enabled;
            now->info.loadedOk = old->info.loadedOk;
            now->loadState = old->loadState;
            snprintf(now->info.statusMsg, sizeof(now->info.statusMsg), "%s", old->info.statusMsg);
            used[j] = MoveSlotInto(&reordered, now);
        } else if (j < 0 && old->info.loadedOk) {
            /* Loaded at start and its file is gone: it stays loaded until the reset, listed as missing. */
            old->info.missing = TRUE;
            snprintf(old->info.statusMsg, sizeof(old->info.statusMsg), "Missing (gone at reset)");
            prevMoved[p] = MoveSlotInto(&reordered, old);
        }
    }
    for (int j = 0; j < sModCount; j++) {
        if (used == NULL || !used[j]) {
            if (!MoveSlotInto(&reordered, &SLOT(j))) {
                FreeSlotDeps(&SLOT(j));
            }
        }
    }
    for (u32 p = 0; p < prev.count; p++) {
        if (prevMoved == NULL || !prevMoved[p]) {
            FreeSlotDeps(GROW_LIST_AT(&prev, LoadedModSlot, p));
        }
    }
    free(used);
    free(prevMoved);
    GrowList_Free(&prev);
    GrowList_Free(&sMods);
    sMods = reordered;
    RebuildModIndex();
}

bool32 ModLoader_PromptOpenModsFolder(void *sdlWindow)
{
    char modsDir[1024];
    ModLoader_GetModsDir(modsDir, sizeof(modsDir));
    SeedDefaultModsIfNeeded(modsDir);

    const char *headlessEnv = getenv("HEADLESS");
    if (headlessEnv != NULL && (strcmp(headlessEnv, "true") == 0 || strcmp(headlessEnv, "1") == 0)) {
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

/* Marks everything as completed via the Lua save runtime, keeping player identity. */
void ModLoader_CompleteSaveKeepingIdentity(void *savePtr)
{
    ModSave_Complete((SaveProfile *)savePtr, TRUE);
}

bool32 ModLoader_RegisterAssetOverride(const char *assetKey, const char *filePath)
{
    char key[256];
    if (assetKey == NULL) {
        return FALSE;
    }
    AssetKeyOf(assetKey, key, sizeof(key));
    return RegisterAssetOverrideInternal(key, filePath, ASSET_KIND_RAW, ModLua_ModId(ModLua_CurrentMod()));
}

bool32 ModLoader_ApplySavePatchesOnBoot(void *savePtr)
{
    return ModSave_RunBootHooks((SaveProfile *)savePtr);
}

bool32 ModLoader_ApplySavePatchesOnNewGame(void *savePtr)
{
    return ModSave_RunNewGameHooks((SaveProfile *)savePtr);
}

int ModLoader_GetModCount(void) { return sModCount; }

/* ---- test support: the enabled state of every mod, to put back (mod_loader.h) ---- */

void ModLoader_FreeSnapshot(ModEnabledSnapshot *s)
{
    if (s != NULL) {
        GrowList_Free(&s->mods);
    }
}

void ModLoader_SnapshotEnabled(ModEnabledSnapshot *s)
{
    if (s == NULL) {
        return;
    }
    if (s->mods.itemSize == 0) {
        GrowList_Init(&s->mods, sizeof(ModEnabledSaved), GROW_LIST_CEILING, "saved mods");
    }
    GrowList_Clear(&s->mods);
    for (int i = 0; i < sModCount; i++) {
        ModEnabledSaved *saved = (ModEnabledSaved *)GrowList_Add(&s->mods, NULL, 0);
        if (saved == NULL) {
            break;
        }
        snprintf(saved->id, sizeof(saved->id), "%s", SLOT(i).info.id);
        saved->enabled = SLOT(i).info.enabled;
    }
}

bool32 ModLoader_SnapshotHas(const ModEnabledSnapshot *s, const char *id, bool8 *outEnabled)
{
    for (u32 k = 0; s != NULL && id != NULL && k < s->mods.count; k++) {
        const ModEnabledSaved *saved = GROW_LIST_AT(&s->mods, ModEnabledSaved, k);
        if (strcmp(saved->id, id) == 0) {
            if (outEnabled != NULL) {
                *outEnabled = saved->enabled;
            }
            return TRUE;
        }
    }
    return FALSE;
}

void ModLoader_RestoreEnabled(const ModEnabledSnapshot *s)
{
    for (u32 k = 0; s != NULL && k < s->mods.count; k++) {
        const ModEnabledSaved *saved = GROW_LIST_AT(&s->mods, ModEnabledSaved, k);
        int i = FindModIndexById(saved->id);
        if (i >= 0) {
            SLOT(i).info.enabled = saved->enabled;
        }
    }
}

const ModInfo *ModLoader_GetMod(int index)
{
    if (index < 0 || index >= sModCount) {
        return NULL;
    }
    return &SLOT(index).info;
}

bool32 ModLoader_SetModEnabled(int index, bool32 enabled)
{
    if (index < 0 || index >= sModCount) {
        return FALSE;
    }
    SLOT(index).info.enabled = enabled ? TRUE : FALSE;
    return TRUE;
}

bool32 ModLoader_MoveMod(int index, int delta)
{
    int target = index + delta;
    if (index < 0 || index >= sModCount || target < 0 || target >= sModCount || index == target) {
        return FALSE;
    }
    LoadedModSlot tmp = SLOT(index);
    SLOT(index) = SLOT(target);
    SLOT(target) = tmp;
    NameIndex_Put(&sModIndex, SLOT(index).info.id, (u32)index, ModIdOf, &sMods);
    NameIndex_Put(&sModIndex, SLOT(target).info.id, (u32)target, ModIdOf, &sMods);
    return TRUE;
}

bool32 ModLoader_SaveOrder(void)
{
    char orderPath[1088];
    JsonValue *arr = Json_NewArray();
    if (arr == NULL) {
        return FALSE;
    }

    Settings_ClearEnabledMods();
    for (int i = 0; i < sModCount; i++) {
        JsonValue *item = Json_NewObject();
        if (item != NULL) {
            Json_ObjectSet(item, "id", Json_NewString(SLOT(i).info.id));
            Json_ObjectSet(item, "enabled", Json_NewBool(SLOT(i).info.enabled));
            Json_ArrayAppend(arr, item);
        }
        if (SLOT(i).info.enabled) {
            Settings_AddEnabledMod(SLOT(i).info.id);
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
                gCameraState.limitLeft = sCameraPatches[i].minX;
            if (sCameraPatches[i].hasMaxX)
                gCameraState.maxX = sCameraPatches[i].maxX;
            if (sCameraPatches[i].hasMinY)
                gCameraState.limitTop = sCameraPatches[i].minY;
            if (sCameraPatches[i].hasMaxY)
                gCameraState.limitBottom = sCameraPatches[i].maxY;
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
        u16 base = (u16)(sPaletteSwaps[i].palId * PAL_BANK_COLORS);
        for (u16 c = 0; c < sPaletteSwaps[i].count; c++) {
            u16 idx = (u16)(base + c);
            if (idx < 256 && idx >= dstOffset && idx < endOffset) {
                gBgPaletteShadow[idx] = sPaletteSwaps[i].colors[c];
                changed = TRUE;
            }
        }
    }
    if (changed) {
        gCoreFlags |= SYS_FLAG_BG_PAL_DIRTY;
    }
}

void ModLoader_ApplySpeedPatch(void *playerPtr)
{
    PlayerActor *p = (PlayerActor *)playerPtr;
    if (p == NULL || !sPhysicsPatch.active) {
        return;
    }
    if (sPhysicsPatch.maxSpeedOverride > 0) {
        p->qTopSpeed = sPhysicsPatch.maxSpeedOverride;
    } else if (fabsf(sPhysicsPatch.speedScale - 1.0f) > 0.001f) {
        p->qTopSpeed = (s32)((f32)p->qTopSpeed * sPhysicsPatch.speedScale);
        p->qAcceleration = (s32)((f32)p->qAcceleration * sPhysicsPatch.speedScale);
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
    PlayerActor *p = (PlayerActor *)playerPtr;
    if (p != NULL) {
        ModChar_OnPlayerUpdate(p);
    }
    if (p != NULL && sPhysicsPatch.active) {
        if ((p->moveState & MOVE_FLAG_IN_AIR) && fabsf(sPhysicsPatch.gravityScale - 1.0f) > 0.001f) {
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
    return (idx >= 0) ? &SLOT(idx).info : NULL;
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

/* Copies the files and folders of srcDir into dstDir (which exists). */
static bool32 CopyFolderInto(const char *srcDir, const char *dstDir)
{
    DIR *d = opendir(srcDir);
    if (d == NULL) {
        return FALSE;
    }
    bool32 ok = TRUE;
    struct dirent *ent;
    while ((ent = readdir(d)) != NULL) {
        char src[1536];
        char dst[1536];
        struct stat st;
        if (ent->d_name[0] == '.') {
            continue;
        }
        snprintf(src, sizeof(src), "%s/%s", srcDir, ent->d_name);
        snprintf(dst, sizeof(dst), "%s/%s", dstDir, ent->d_name);
        if (stat(src, &st) != 0) {
            ok = FALSE;
            continue;
        }
        if (S_ISDIR(st.st_mode)) {
            Platform_EnsureDir(dst);
            ok = CopyFolderInto(src, dst) && ok;
            continue;
        }
        size_t size = 0;
        u8 *data = ModUtil_ReadFile(src, &size);
        FILE *fp = (data != NULL) ? fopen(dst, "wb") : NULL;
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

/* Test support: copies srcDir, with its sub-folders, into <mods>/<dirName>. */
bool32 ModLoader_InstallFixtureMod(const char *srcDir, const char *dirName)
{
    char modsDir[1024];
    char path[1536];
    ModLoader_GetModsDir(modsDir, sizeof(modsDir));
    snprintf(path, sizeof(path), "%s/%s", modsDir, dirName);
    RemoveDirRecursive(path);
    Platform_EnsureDir(path);
    return CopyFolderInto(srcDir, path);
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
    WriteTextFile(path, "{\"id\":\"selftest.lua_dir\",\"name\":\"Lua dir\",\"api_version\":2}");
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
    WriteTextFile(path, "{\"id\":\"selftest.lua_legacy\",\"name\":\"Legacy\",\"api_version\":2,\"native_lib\":\"libold.dylib\"}");

    static const char *const kZipNames[] = { "mod.json", "main.lua", "lib/util.lua" };
    static const char *const kZipTexts[] = { "{\"id\":\"selftest.lua_zip\",\"name\":\"Lua zip\",\"api_version\":2}",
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
