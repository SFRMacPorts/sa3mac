#include <ctype.h>
#include <dirent.h>
#include <dlfcn.h>
#include <errno.h>
#include <math.h>
#include <png.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#include <zlib.h>

#include "global.h"
#if PLATFORM_SDL
#include <SDL.h>
#endif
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
#include "platform/shared/mod_api.h"
#include "platform/shared/mod_loader.h"
#include "platform/shared/platform_paths.h"
#include "platform/shared/rom_loader.h"
#include "platform/shared/settings.h"
#include "platform/shared/video_config.h"

extern void CompleteSave(SaveGame *save);

#define MAX_ASSET_OVERRIDES 1024
#define MAX_MOD_HOOKS       64
#define MAX_CAMERA_PATCHES  128
#define MAX_SONG_REMAPS     128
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
    u16 origSong;
    u16 newSong;
} ModSongRemap;

typedef struct {
    bool8 isObj;
    u16 palId;
    u16 colors[16];
    u16 count;
} ModPaletteSwap;

typedef struct {
    SA3ModFrameUpdateFn fn;
    void *userData;
} FrameHook;

typedef struct {
    SA3ModStageLoadFn fn;
    void *userData;
} StageHook;

typedef struct {
    SA3ModPlayerUpdateFn fn;
    void *userData;
} PlayerHook;

typedef struct {
    SA3ModHUDRenderFn fn;
    void *userData;
} HudHook;

typedef struct {
    ModInfo info;
    void *dlHandle;
    SA3ModShutdownFn shutdownFn;
} LoadedModSlot;

static LoadedModSlot sMods[MOD_MAX_MODS];
static int sModCount = 0;

static ModAssetEntry sAssets[MAX_ASSET_OVERRIDES];
static int sAssetCount = 0;

static FrameHook sFrameHooks[MAX_MOD_HOOKS];
static int sFrameHookCount = 0;
static StageHook sStageHooks[MAX_MOD_HOOKS];
static int sStageHookCount = 0;
static PlayerHook sPlayerHooks[MAX_MOD_HOOKS];
static int sPlayerHookCount = 0;
static HudHook sHudHooks[MAX_MOD_HOOKS];
static int sHudHookCount = 0;

static ModPhysicsPatch sPhysicsPatch = { FALSE, 1.0f, 1.0f, 1.0f, 0 };
static ModCameraBoundPatch sCameraPatches[MAX_CAMERA_PATCHES];
static int sCameraPatchCount = 0;
static ModSongRemap sSongRemaps[MAX_SONG_REMAPS];
static int sSongRemapCount = 0;
static ModPaletteSwap sPaletteSwaps[MAX_PALETTE_SWAPS];
static int sPaletteSwapCount = 0;
static ModSavePatch sSavePatches[MAX_SAVE_PATCHES];
static int sSavePatchCount = 0;

static bool32 RegisterAssetOverrideInternal(const char *assetKey, const char *filePath, ModAssetKind kindHint);

static void Api_RegisterOnFrameUpdate(SA3ModFrameUpdateFn cb, void *userData)
{
    if (cb != NULL && sFrameHookCount < MAX_MOD_HOOKS) {
        sFrameHooks[sFrameHookCount].fn = cb;
        sFrameHooks[sFrameHookCount].userData = userData;
        sFrameHookCount++;
    }
}

static void Api_RegisterOnStageLoad(SA3ModStageLoadFn cb, void *userData)
{
    if (cb != NULL && sStageHookCount < MAX_MOD_HOOKS) {
        sStageHooks[sStageHookCount].fn = cb;
        sStageHooks[sStageHookCount].userData = userData;
        sStageHookCount++;
    }
}

static void Api_RegisterOnPlayerUpdate(SA3ModPlayerUpdateFn cb, void *userData)
{
    if (cb != NULL && sPlayerHookCount < MAX_MOD_HOOKS) {
        sPlayerHooks[sPlayerHookCount].fn = cb;
        sPlayerHooks[sPlayerHookCount].userData = userData;
        sPlayerHookCount++;
    }
}

static void Api_RegisterOnHUDRender(SA3ModHUDRenderFn cb, void *userData)
{
    if (cb != NULL && sHudHookCount < MAX_MOD_HOOKS) {
        sHudHooks[sHudHookCount].fn = cb;
        sHudHooks[sHudHookCount].userData = userData;
        sHudHookCount++;
    }
}

static bool32 Api_RegisterAssetOverride(const char *assetKey, const char *filePath)
{
    return RegisterAssetOverrideInternal(assetKey, filePath, ASSET_KIND_RAW);
}

static void Api_PlaySong(u16 songId, u16 UNUSED playerIndex) { m4aSongNumStart(songId); }

static void Api_SetCameraZoom(f32 zoom) { VideoConfig_SetCameraZoom(zoom); }

static void Api_SetAspectRatio(int aspectMode) { VideoConfig_SetAspectRatio((AspectRatioMode)aspectMode); }

static void Api_Log(const char *modId, const char *fmt, ...)
{
    va_list args;
    fprintf(stderr, "[MOD:%s] ", (modId != NULL) ? modId : "mod");
    va_start(args, fmt);
    vfprintf(stderr, fmt, args);
    va_end(args);
    fputc('\n', stderr);
}

static SA3ModAPI sModApi = {
    .apiVersion = SA3_MOD_API_VERSION,
    .players = (void *)gPlayers,
    .camera = (void *)&gCamera,
    .stageData = (void *)&gStageData,
    .saveGame = (void *)&gLoadedSaveGame,
    .RegisterOnFrameUpdate = Api_RegisterOnFrameUpdate,
    .RegisterOnStageLoad = Api_RegisterOnStageLoad,
    .RegisterOnPlayerUpdate = Api_RegisterOnPlayerUpdate,
    .RegisterOnHUDRender = Api_RegisterOnHUDRender,
    .RegisterAssetOverride = Api_RegisterAssetOverride,
    .PlaySong = Api_PlaySong,
    .SetCameraZoom = Api_SetCameraZoom,
    .SetAspectRatio = Api_SetAspectRatio,
    .Log = Api_Log,
};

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

static u8 *ReadEntireFile(const char *path, size_t *outSize)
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

static bool32 LoadJascPalFile(const char *path, void **outData, size_t *outSize)
{
    size_t rawSize = 0;
    u8 *raw = ReadEntireFile(path, &rawSize);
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

    u16 *pal = (u16 *)calloc((size_t)count, sizeof(u16));
    if (pal == NULL) {
        free(raw);
        return FALSE;
    }

    for (int i = 0; i < count; i++) {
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
        pal[i] = RGB16((u16)(r >> 3), (u16)(g >> 3), (u16)(b >> 3));
        nl = strchr(p, '\n');
        if (nl == NULL) {
            break;
        }
        p = nl + 1;
    }

    free(raw);
    *outData = pal;
    *outSize = (size_t)count * sizeof(u16);
    return TRUE;
}

static bool32 LoadPngFileAsGba(const char *path, ModAssetKind kindHint, void **outTiles, size_t *outTileSize, u16 **outPal, size_t *outPalSize)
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

    if (width == 0 || height == 0 || (width % 8) != 0 || (height % 8) != 0) {
        fprintf(stderr, "[MOD] PNG '%s' dimensions (%ux%u) must be multiples of 8.\n", path, (unsigned)width, (unsigned)height);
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
    u8 *raw = ReadEntireFile(path, &rawSize);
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
    u8 *raw = ReadEntireFile(path, &rawSize);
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
        data = ReadEntireFile(filePath, &size);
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

static void ApplyPatchesJson(const char *patchesPath)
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

    JsonValue *songRemaps = Json_Get(root, "song_remaps");
    if (songRemaps != NULL && songRemaps->type == JSON_OBJECT) {
        for (size_t i = 0; i < songRemaps->count && sSongRemapCount < MAX_SONG_REMAPS; i++) {
            if (songRemaps->items[i] != NULL && songRemaps->items[i]->type == JSON_NUMBER) {
                sSongRemaps[sSongRemapCount].origSong = (u16)atoi(songRemaps->keys[i]);
                sSongRemaps[sSongRemapCount].newSong = (u16)songRemaps->items[i]->numVal;
                sSongRemapCount++;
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
    u8 *zipData = ReadEntireFile(zipPath, &zipSize);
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
        struct stat st;
        if (lstat(child, &st) == 0) {
            if (S_ISDIR(st.st_mode)) {
                RemoveDirRecursive(child);
            } else {
                unlink(child);
            }
        }
    }
    closedir(d);
    rmdir(dirPath);
}

static bool32 ZipExtractAll(const char *zipPath, const char *destDir)
{
    size_t zipSize = 0;
    u8 *zipData = ReadEntireFile(zipPath, &zipSize);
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
#if PLATFORM_SDL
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
#endif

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
    slot->info.apiVersion = Json_GetInt(manifest, "api_version", SA3_MOD_API_VERSION);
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

static void UnloadActiveMods(void)
{
    for (int i = sModCount - 1; i >= 0; i--) {
        if (sMods[i].shutdownFn != NULL) {
            sMods[i].shutdownFn();
            sMods[i].shutdownFn = NULL;
        }
        if (sMods[i].dlHandle != NULL) {
            dlclose(sMods[i].dlHandle);
            sMods[i].dlHandle = NULL;
        }
        sMods[i].info.loadedOk = FALSE;
    }

    for (int i = 0; i < sAssetCount; i++) {
        free(sAssets[i].data);
        free(sAssets[i].extraPalette);
    }
    memset(sAssets, 0, sizeof(sAssets));
    sAssetCount = 0;

    sFrameHookCount = 0;
    sStageHookCount = 0;
    sPlayerHookCount = 0;
    sHudHookCount = 0;
    sCameraPatchCount = 0;
    sSongRemapCount = 0;
    sPaletteSwapCount = 0;
    sSavePatchCount = 0;
    sPhysicsPatch.active = FALSE;
    sPhysicsPatch.speedScale = 1.0f;
    sPhysicsPatch.jumpScale = 1.0f;
    sPhysicsPatch.gravityScale = 1.0f;
    sPhysicsPatch.maxSpeedOverride = 0;
}

static void LoadEnabledMods(void)
{
    for (int i = 0; i < sModCount; i++) {
        LoadedModSlot *slot = &sMods[i];
        if (!slot->info.enabled) {
            snprintf(slot->info.statusMsg, sizeof(slot->info.statusMsg), "Disabled");
            continue;
        }

        if (slot->info.apiVersion != SA3_MOD_API_VERSION) {
            snprintf(slot->info.statusMsg, sizeof(slot->info.statusMsg), "API v%d != v%d", slot->info.apiVersion, SA3_MOD_API_VERSION);
            fprintf(stderr, "[MOD] Skipping '%s': API version mismatch (%d != %d).\n", slot->info.id, slot->info.apiVersion,
                    SA3_MOD_API_VERSION);
            continue;
        }

        if (slot->info.isZip) {
            if (!ZipExtractAll(slot->info.archivePath, slot->info.dirPath)) {
                snprintf(slot->info.statusMsg, sizeof(slot->info.statusMsg), "Zip extract err");
                fprintf(stderr, "[MOD] Failed to extract '%s' -> '%s'\n", slot->info.archivePath, slot->info.dirPath);
                continue;
            }
        }

        if (slot->info.assetsDir[0] != '\0') {
            char assetsPath[1536];
            snprintf(assetsPath, sizeof(assetsPath), "%s/%s", slot->info.dirPath, slot->info.assetsDir);
            ScanModAssetsRecursive(assetsPath, "");
        }

        if (slot->info.patchesFile[0] != '\0') {
            char patchesPath[1536];
            snprintf(patchesPath, sizeof(patchesPath), "%s/%s", slot->info.dirPath, slot->info.patchesFile);
            ApplyPatchesJson(patchesPath);
        }

        /* Explicit overrides map in mod.json if present */
        {
            char manifestPath[1536];
            snprintf(manifestPath, sizeof(manifestPath), "%s/mod.json", slot->info.dirPath);
            JsonValue *manifest = Json_ParseFile(manifestPath);
            JsonValue *overrides = Json_Get(manifest, "overrides");
            if (overrides != NULL && overrides->type == JSON_OBJECT) {
                for (size_t k = 0; k < overrides->count; k++) {
                    if (overrides->items[k] != NULL && overrides->items[k]->type == JSON_STRING) {
                        char targetPath[1536];
                        snprintf(targetPath, sizeof(targetPath), "%s/%s", slot->info.dirPath, overrides->items[k]->strVal);
                        RegisterAssetOverrideInternal(overrides->keys[k], targetPath, ASSET_KIND_RAW);
                    }
                }
            }
            Json_Free(manifest);
        }

        if (slot->info.nativeLib[0] != '\0') {
            char dylibPath[1536];
            snprintf(dylibPath, sizeof(dylibPath), "%s/%s", slot->info.dirPath, slot->info.nativeLib);
            void *handle = dlopen(dylibPath, RTLD_NOW | RTLD_LOCAL);
            if (handle == NULL) {
                const char *err = dlerror();
                snprintf(slot->info.statusMsg, sizeof(slot->info.statusMsg), "dlopen failed");
                fprintf(stderr, "[MOD] Failed to dlopen '%s': %s\n", dylibPath, err ? err : "unknown error");
                continue;
            }
            SA3ModInitFn initFn = (SA3ModInitFn)dlsym(handle, "SA3Mod_Init");
            if (initFn == NULL) {
                snprintf(slot->info.statusMsg, sizeof(slot->info.statusMsg), "No SA3Mod_Init");
                fprintf(stderr, "[MOD] Missing SA3Mod_Init in '%s': %s\n", dylibPath, dlerror());
                dlclose(handle);
                continue;
            }
            slot->shutdownFn = (SA3ModShutdownFn)dlsym(handle, "SA3Mod_Shutdown");
            if (!initFn(&sModApi)) {
                snprintf(slot->info.statusMsg, sizeof(slot->info.statusMsg), "Init returned FALSE");
                fprintf(stderr, "[MOD] SA3Mod_Init returned FALSE for '%s'\n", slot->info.id);
                dlclose(handle);
                slot->shutdownFn = NULL;
                continue;
            }
            slot->dlHandle = handle;
        }

        slot->info.loadedOk = TRUE;
        snprintf(slot->info.statusMsg, sizeof(slot->info.statusMsg), "Active");
        fprintf(stderr, "[MOD] Loaded '%s' (%s)\n", slot->info.name, slot->info.id);
    }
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
    UnloadActiveMods();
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
    UnloadActiveMods();
    sModCount = 0;
}

bool32 ModLoader_Reload(void)
{
    ModLoader_Init();
    return TRUE;
}

void ModLoader_RefreshDiscovery(void)
{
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

    /* Preserve user's in-memory order & toggle state plus active handles for existing entries */
    LoadedModSlot reordered[MOD_MAX_MODS];
    bool8 used[MOD_MAX_MODS];
    bool8 prevKept[MOD_MAX_MODS];
    int outCount = 0;
    memset(used, 0, sizeof(used));
    memset(prevKept, 0, sizeof(prevKept));

    for (int p = 0; p < prevCount; p++) {
        for (int j = 0; j < sModCount; j++) {
            if (!used[j] && strcmp(sMods[j].info.id, prev[p].info.id) == 0) {
                reordered[outCount] = sMods[j];
                reordered[outCount].info.enabled = prev[p].info.enabled;
                reordered[outCount].info.loadedOk = prev[p].info.loadedOk;
                reordered[outCount].dlHandle = prev[p].dlHandle;
                reordered[outCount].shutdownFn = prev[p].shutdownFn;
                snprintf(reordered[outCount].info.statusMsg, sizeof(reordered[outCount].info.statusMsg), "%s", prev[p].info.statusMsg);
                outCount++;
                used[j] = TRUE;
                prevKept[p] = TRUE;
                break;
            }
        }
    }
    for (int p = prevCount - 1; p >= 0; p--) {
        if (!prevKept[p]) {
            if (prev[p].shutdownFn != NULL) {
                prev[p].shutdownFn();
            }
            if (prev[p].dlHandle != NULL) {
                dlclose(prev[p].dlHandle);
            }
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

#if PLATFORM_SDL
    {
        char msg[1280];
        snprintf(msg, sizeof(msg),
                 "Place zipped (.zip) mod files in your mods folder, then choose Reset Game to apply them.\n\nFolder:\n%s", modsDir);

        static const SDL_MessageBoxButtonData kButtons[2] = {
            { SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, 0, "Cancel" },
            { SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT, 1, "Open in Finder" },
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
#ifdef __APPLE__
            pid_t pid = fork();
            if (pid == 0) {
                execlp("/usr/bin/open", "open", modsDir, (char *)NULL);
                _exit(127);
            } else if (pid > 0) {
                int status = 0;
                waitpid(pid, &status, 0);
            }
#endif
            ModLoader_RefreshDiscovery();
            return TRUE;
        }
    }
#else
    (void)sdlWindow;
#endif
    return FALSE;
}

static void ApplySavePatchStruct(SaveGame *save, const ModSavePatch *p)
{
    if (save == NULL || p == NULL) {
        return;
    }

    if (p->completeSave) {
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
    for (int i = 0; i < sFrameHookCount; i++) {
        if (sFrameHooks[i].fn != NULL) {
            sFrameHooks[i].fn(sFrameHooks[i].userData);
        }
    }
}

void ModLoader_FireOnStageLoad(u16 levelId)
{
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
    for (int i = 0; i < sStageHookCount; i++) {
        if (sStageHooks[i].fn != NULL) {
            sStageHooks[i].fn(levelId, sStageHooks[i].userData);
        }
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
    if (p != NULL && sPhysicsPatch.active) {
        if ((p->moveState & MOVESTATE_IN_AIR) && fabsf(sPhysicsPatch.gravityScale - 1.0f) > 0.001f) {
            p->qSpeedAirY = (s16)(p->qSpeedAirY + (s16)((s32)(32.0f * (sPhysicsPatch.gravityScale - 1.0f))));
        }
    }
    for (int i = 0; i < sPlayerHookCount; i++) {
        if (sPlayerHooks[i].fn != NULL) {
            sPlayerHooks[i].fn(playerPtr, sPlayerHooks[i].userData);
        }
    }
}

void ModLoader_FireOnHUDRender(void *sdlRenderer, u16 w, u16 h)
{
    for (int i = 0; i < sHudHookCount; i++) {
        if (sHudHooks[i].fn != NULL) {
            sHudHooks[i].fn(sdlRenderer, w, h, sHudHooks[i].userData);
        }
    }
}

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

struct WaveData *ModAsset_ResolveWaveData(struct WaveData *vanillaWave)
{
    if (vanillaWave == NULL || sAssetCount == 0) {
        return vanillaWave;
    }
    const u8 *rom = RomLoader_GetData();
    size_t romSize = RomLoader_GetSize();
    if (rom != NULL && (const u8 *)vanillaWave >= rom && (const u8 *)vanillaWave < rom + romSize) {
        u32 offset = (u32)((const u8 *)vanillaWave - rom);
        char key[128];
        snprintf(key, sizeof(key), "audio/sample_%06X", (unsigned)offset);
        const ModAssetEntry *e = FindAssetEntry(key);
        if (e != NULL && e->kind == ASSET_KIND_WAVEDATA && e->data != NULL) {
            return (struct WaveData *)e->data;
        }
        snprintf(key, sizeof(key), "audio/sample_0x%06X", (unsigned)offset);
        e = FindAssetEntry(key);
        if (e != NULL && e->kind == ASSET_KIND_WAVEDATA && e->data != NULL) {
            return (struct WaveData *)e->data;
        }
    }
    return vanillaWave;
}

u16 ModAsset_ResolveSongId(u16 songId)
{
    for (int i = 0; i < sSongRemapCount; i++) {
        if (sSongRemaps[i].origSong == songId) {
            return sSongRemaps[i].newSong;
        }
    }
    return songId;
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
