/* The game's own files and the readers the stores share. See asset_files.h. */
#include <png.h>
#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include <SDL.h>

#include "global.h"
#include "platform/shared/asset_files.h"
#include "platform/shared/json_lite.h"
#include "platform/shared/platform_paths.h"

#define LEGACY_ASSETS_DIR "extracted/assets"

static char sRoot[1024];

static bool32 IsDir(const char *path)
{
    struct stat st;
    return stat(path, &st) == 0 && S_ISDIR(st.st_mode);
}

static bool32 IsFile(const char *path)
{
    struct stat st;
    return stat(path, &st) == 0 && S_ISREG(st.st_mode);
}

bool32 AssetFiles_Init(void)
{
    char vanillaDir[1024];
    const char *given = getenv("SA3_ASSETS_DIR");
    char *base;

    sRoot[0] = '\0';
    Platform_GetVanillaDir(vanillaDir, sizeof(vanillaDir));
    if (vanillaDir[0] != '\0' && IsDir(vanillaDir)) {
        snprintf(sRoot, sizeof(sRoot), "%s", vanillaDir);
        return TRUE;
    }
    if (given != NULL && given[0] != '\0' && IsDir(given)) {
        snprintf(sRoot, sizeof(sRoot), "%s", given);
        return TRUE;
    }
    snprintf(sRoot, sizeof(sRoot), "%s", LEGACY_ASSETS_DIR);
    if (IsDir(sRoot)) {
        return TRUE;
    }
    base = SDL_GetBasePath();
    if (base != NULL) {
        bool32 found;
        snprintf(sRoot, sizeof(sRoot), "%s%s", base, LEGACY_ASSETS_DIR);
        found = IsDir(sRoot);
        if (!found) {
            snprintf(sRoot, sizeof(sRoot), "%s../../../%s", base, LEGACY_ASSETS_DIR);
            found = IsDir(sRoot);
        }
        SDL_free(base);
        if (found) {
            return TRUE;
        }
    }
    sRoot[0] = '\0';
    fprintf(stderr,
            "[ASSETS] The game's files were not found (expected '%s', or SA3_ASSETS_DIR / legacy '%s').\n"
            "         Launch with a valid Sonic Advance 3 ROM to extract them into vanilla/.\n",
            vanillaDir[0] != '\0' ? vanillaDir : "vanilla", LEGACY_ASSETS_DIR);
    return FALSE;
}

const char *AssetFiles_Root(void) { return sRoot; }

/* Forward slashes, relative, no "." / ".." part, no backslash or control character. */
static bool32 ValidPath(const char *path)
{
    const char *part = path;
    if (path == NULL || path[0] == '\0' || path[0] == '/') {
        return FALSE;
    }
    for (const char *p = path;; p++) {
        if (*p == '\\' || (*p != '\0' && (unsigned char)*p < 0x20)) {
            return FALSE;
        }
        if (*p == '/' || *p == '\0') {
            size_t n = (size_t)(p - part);
            if (n == 0 || (n == 1 && part[0] == '.') || (n == 2 && part[0] == '.' && part[1] == '.')) {
                return FALSE;
            }
            if (*p == '\0') {
                return TRUE;
            }
            part = p + 1;
        }
    }
}

bool32 AssetFiles_Locate(const char *path, char *out, size_t outSize)
{
    const char *given = getenv("SA3_ASSETS_DIR");
    char vanillaDir[1024];
    if (!ValidPath(path) || out == NULL || outSize == 0) {
        return FALSE;
    }
    if (given != NULL && given[0] != '\0') {
        snprintf(out, outSize, "%s/%s", given, path);
        if (IsFile(out)) {
            return TRUE;
        }
    }
    Platform_GetVanillaDir(vanillaDir, sizeof(vanillaDir));
    if (vanillaDir[0] != '\0') {
        snprintf(out, outSize, "%s/%s", vanillaDir, path);
        if (IsFile(out)) {
            return TRUE;
        }
    }
    if (sRoot[0] != '\0' && strcmp(sRoot, vanillaDir) != 0 && (given == NULL || strcmp(sRoot, given) != 0)) {
        snprintf(out, outSize, "%s/%s", sRoot, path);
        if (IsFile(out)) {
            return TRUE;
        }
    }
    return FALSE;
}

bool32 AssetFiles_Exists(const char *path)
{
    char full[1400];
    return AssetFiles_Locate(path, full, sizeof(full));
}

u8 *AssetFiles_Read(const char *path, size_t *size)
{
    char full[1400];
    *size = 0;
    if (!AssetFiles_Locate(path, full, sizeof(full))) {
        return NULL;
    }
    return AssetFiles_ReadFile(full, size);
}

u8 *AssetFiles_ReadFile(const char *full, size_t *size)
{
    FILE *fp;
    long length;
    u8 *data;
    *size = 0;
    if (full == NULL) {
        return NULL;
    }
    fp = fopen(full, "rb");
    if (fp == NULL) {
        return NULL;
    }
    if (fseek(fp, 0, SEEK_END) != 0 || (length = ftell(fp)) < 0 || fseek(fp, 0, SEEK_SET) != 0) {
        fclose(fp);
        return NULL;
    }
    data = (u8 *)malloc((size_t)length + 1);
    if (data == NULL || fread(data, 1, (size_t)length, fp) != (size_t)length) {
        free(data);
        fclose(fp);
        return NULL;
    }
    fclose(fp);
    data[length] = 0;
    *size = (size_t)length;
    return data;
}

/* ---------- .json ---------- */

JsonValue *AssetFiles_ReadJson(const char *path)
{
    size_t size;
    u8 *text = AssetFiles_Read(path, &size);
    JsonValue *v;
    if (text == NULL) {
        fprintf(stderr, "[ASSETS] %s: missing\n", path);
        return NULL;
    }
    v = Json_Parse((const char *)text);
    free(text);
    if (v == NULL) {
        fprintf(stderr, "[ASSETS] %s: not valid JSON\n", path);
    }
    return v;
}

/* ---------- .pal ---------- */

/* The next line of `text` (without its LF or CRLF); NULL at the end. */
static const char *NextLine(const char **cursor, const char *end, char *line, size_t lineSize)
{
    const char *p = *cursor;
    size_t n = 0;
    if (p >= end) {
        return NULL;
    }
    while (p < end && *p != '\n') {
        if (*p != '\r' && n + 1 < lineSize) {
            line[n++] = *p;
        }
        p++;
    }
    line[n] = '\0';
    *cursor = (p < end) ? p + 1 : end;
    return line;
}

/* A whole number 0..limit and nothing else but spaces around it; the parts of a line one by one. */
static bool32 ParseNumber(const char **p, int limit, int *out)
{
    long v = 0;
    const char *s = *p;
    while (*s == ' ' || *s == '\t') {
        s++;
    }
    if (*s < '0' || *s > '9') {
        return FALSE;
    }
    while (*s >= '0' && *s <= '9') {
        v = v * 10 + (*s - '0');
        if (v > limit) {
            return FALSE;
        }
        s++;
    }
    *out = (int)v;
    *p = s;
    return TRUE;
}

static bool32 LineEnds(const char *p)
{
    while (*p == ' ' || *p == '\t') {
        p++;
    }
    return *p == '\0';
}

int AssetFiles_ParsePalReason(const u8 *data, size_t size, u16 *colors, int max, char *reason, size_t reasonSize)
{
    const char *cursor = (const char *)data, *end = (const char *)data + size;
    char line[128];
    const char *p;
    int count;
    if (NextLine(&cursor, end, line, sizeof(line)) == NULL || strcmp(line, "JASC-PAL") != 0) {
        snprintf(reason, reasonSize, "not a JASC-PAL palette (the first line must be JASC-PAL)");
        return -1;
    }
    if (NextLine(&cursor, end, line, sizeof(line)) == NULL || strcmp(line, "0100") != 0) {
        snprintf(reason, reasonSize, "the second line must be 0100");
        return -1;
    }
    p = NextLine(&cursor, end, line, sizeof(line));
    if (p == NULL || !ParseNumber(&p, 256, &count) || !LineEnds(p) || count < 1) {
        snprintf(reason, reasonSize, "the third line must be the number of colours, 1 to 256");
        return -1;
    }
    if (count > max) {
        snprintf(reason, reasonSize, "%d colours; this palette has %d", count, max);
        return -1;
    }
    for (int i = 0; i < count; i++) {
        int r, g, b;
        p = NextLine(&cursor, end, line, sizeof(line));
        if (p == NULL) {
            snprintf(reason, reasonSize, "%d colours announced, %d given", count, i);
            return -1;
        }
        if (!ParseNumber(&p, 255, &r) || !ParseNumber(&p, 255, &g) || !ParseNumber(&p, 255, &b) || !LineEnds(p)) {
            snprintf(reason, reasonSize, "colour %d (line %d) must be three numbers 0..255: \"%.40s\"", i, i + 4, line);
            return -1;
        }
        colors[i] = (u16)((r >> 3) | ((g >> 3) << 5) | ((b >> 3) << 10));
    }
    while ((p = NextLine(&cursor, end, line, sizeof(line))) != NULL) {
        if (!LineEnds(p)) {
            snprintf(reason, reasonSize, "more lines than the %d colours announced", count);
            return -1;
        }
    }
    return count;
}

int AssetFiles_ParsePal(const u8 *data, size_t size, const char *name, u16 *colors, int max)
{
    char reason[200];
    int count = AssetFiles_ParsePalReason(data, size, colors, max, reason, sizeof(reason));
    if (count < 0) {
        fprintf(stderr, "[ASSETS] %s: %s\n", name, reason);
    }
    return count;
}

int AssetFiles_ReadPal(const char *path, u16 *colors, int max)
{
    size_t size;
    u8 *data = AssetFiles_Read(path, &size);
    int count;
    if (data == NULL) {
        fprintf(stderr, "[ASSETS] %s: missing\n", path);
        return -1;
    }
    count = AssetFiles_ParsePal(data, size, path, colors, max);
    free(data);
    return count;
}

/* ---------- .png ---------- */

typedef struct {
    const u8 *data;
    size_t size, pos;
} PngSource;

static void PngRead(png_structp png, png_bytep out, png_size_t n)
{
    PngSource *src = (PngSource *)png_get_io_ptr(png);
    if (n > src->size - src->pos) {
        png_error(png, "the file ends early");
    }
    memcpy(out, src->data + src->pos, n);
    src->pos += n;
}

typedef struct {
    char *reason;
    size_t size;
} PngReason;

static void PngError(png_structp png, png_const_charp message)
{
    PngReason *why = (PngReason *)png_get_error_ptr(png);
    snprintf(why->reason, why->size, "not a readable PNG (%s)", message);
    png_longjmp(png, 1);
}

static void PngWarning(png_structp png, png_const_charp message)
{
    (void)png;
    (void)message;
}

static void PackTiles(const u8 *indexed, u32 width, u32 height, int bpp, u8 *out)
{
    u32 tilesX = width / 8;
    size_t tileBytes = (bpp == 4) ? 32 : 64;
    for (u32 ty = 0; ty < height / 8; ty++) {
        for (u32 tx = 0; tx < tilesX; tx++) {
            u8 *tile = out + ((size_t)ty * tilesX + tx) * tileBytes;
            for (u32 y = 0; y < 8; y++) {
                const u8 *row = indexed + ((size_t)ty * 8 + y) * width + (size_t)tx * 8;
                if (bpp == 8) {
                    memcpy(tile + y * 8, row, 8);
                } else {
                    for (u32 x = 0; x < 8; x += 2) {
                        tile[y * 4 + x / 2] = (u8)((row[x] & 0xF) | ((row[x + 1] & 0xF) << 4));
                    }
                }
            }
        }
    }
}

bool32 AssetFiles_DecodePngTilesReason(const u8 *data, size_t size, int bpp, AssetTiles *out, char *reason, size_t reasonSize)
{
    PngReason why = { reason, reasonSize };
    png_structp png;
    png_infop info;
    PngSource src = { data, size, 0 };
    u8 *volatile indexed = NULL;
    u8 *volatile pixels = NULL;
    png_bytep *volatile rows = NULL;
    png_uint_32 width, height;
    png_byte colorType, bitDepth;
    int maxIndex = (bpp == 4) ? 15 : 255;

    memset(out, 0, sizeof(*out));
    if (bpp != 4 && bpp != 8) {
        snprintf(reason, reasonSize, "%d bits a pixel asked for (4 or 8)", bpp);
        return FALSE;
    }
    if (size < 8 || png_sig_cmp((png_const_bytep)data, 0, 8) != 0) {
        snprintf(reason, reasonSize, "not a PNG");
        return FALSE;
    }
    png = png_create_read_struct(PNG_LIBPNG_VER_STRING, (png_voidp)&why, PngError, PngWarning);
    if (png == NULL) {
        snprintf(reason, reasonSize, "out of memory");
        return FALSE;
    }
    info = png_create_info_struct(png);
    if (info == NULL) {
        png_destroy_read_struct(&png, NULL, NULL);
        snprintf(reason, reasonSize, "out of memory");
        return FALSE;
    }
    if (setjmp(png_jmpbuf(png))) {
        free(rows);
        free(pixels);
        free(indexed);
        png_destroy_read_struct(&png, &info, NULL);
        return FALSE;
    }
    png_set_read_fn(png, &src, PngRead);
    png_read_info(png, info);
    width = png_get_image_width(png, info);
    height = png_get_image_height(png, info);
    colorType = png_get_color_type(png, info);
    bitDepth = png_get_bit_depth(png, info);
    if (width == 0 || height == 0 || width > 8192 || height > 8192 || (width % 8) != 0 || (height % 8) != 0) {
        snprintf(reason, reasonSize, "%ux%u pixels; a sheet of tiles is a multiple of 8 each way (at most 8192)", (unsigned)width,
                 (unsigned)height);
        png_destroy_read_struct(&png, &info, NULL);
        return FALSE;
    }
    png_set_interlace_handling(png);
    if (colorType == PNG_COLOR_TYPE_PALETTE) {
        png_colorp plte = NULL;
        int count = 0;
        if (bitDepth < 8) {
            png_set_packing(png);
        }
        if (png_get_PLTE(png, info, &plte, &count) == PNG_INFO_PLTE && plte != NULL) {
            out->paletteCount = (count > 256) ? 256 : count;
            for (int i = 0; i < out->paletteCount; i++) {
                out->palette[i] = (u16)((plte[i].red >> 3) | ((plte[i].green >> 3) << 5) | ((plte[i].blue >> 3) << 10));
            }
        }
    } else {
        png_set_expand(png);
        if (bitDepth == 16) {
            png_set_strip_16(png);
        }
        if (colorType == PNG_COLOR_TYPE_GRAY || colorType == PNG_COLOR_TYPE_GRAY_ALPHA) {
            png_set_gray_to_rgb(png);
        }
        if (!(colorType & PNG_COLOR_MASK_ALPHA) && !png_get_valid(png, info, PNG_INFO_tRNS)) {
            png_set_filler(png, 0xFF, PNG_FILLER_AFTER);
        }
    }
    png_read_update_info(png, info);
    {
        size_t rowBytes = png_get_rowbytes(png, info);
        size_t pixelBytes = (colorType == PNG_COLOR_TYPE_PALETTE) ? 1 : 4;
        if (rowBytes != (size_t)width * pixelBytes) {
            snprintf(reason, reasonSize, "unexpected row layout");
            png_destroy_read_struct(&png, &info, NULL);
            return FALSE;
        }
        pixels = (u8 *)malloc(rowBytes * height);
        rows = (png_bytep *)malloc(sizeof(png_bytep) * height);
        indexed = (u8 *)calloc((size_t)width * height, 1);
        if (pixels == NULL || rows == NULL || indexed == NULL) {
            snprintf(reason, reasonSize, "out of memory");
            png_longjmp(png, 1);
        }
        for (png_uint_32 y = 0; y < height; y++) {
            rows[y] = pixels + (size_t)y * rowBytes;
        }
        png_read_image(png, rows);
        png_read_end(png, NULL);
    }
    if (colorType == PNG_COLOR_TYPE_PALETTE) {
        for (png_uint_32 y = 0; y < height; y++) {
            for (png_uint_32 x = 0; x < width; x++) {
                u8 index = pixels[(size_t)y * width + x];
                if (index > maxIndex) {
                    snprintf(reason, reasonSize, "the pixel at (%u, %u) is colour %u; a sheet of %d bits a pixel has colours 0..%d", (unsigned)x,
                             (unsigned)y, (unsigned)index, bpp, maxIndex);
                    png_longjmp(png, 1);
                }
                indexed[(size_t)y * width + x] = index;
            }
        }
    } else {
        int used = 1; /* entry 0: transparent */
        out->palette[0] = 0;
        for (png_uint_32 y = 0; y < height; y++) {
            for (png_uint_32 x = 0; x < width; x++) {
                const u8 *px = pixels + ((size_t)y * width + x) * 4;
                u16 c;
                int found = -1;
                if (px[3] < 128) {
                    continue;
                }
                c = (u16)((px[0] >> 3) | ((px[1] >> 3) << 5) | ((px[2] >> 3) << 10));
                for (int i = 1; i < used; i++) {
                    if (out->palette[i] == c) {
                        found = i;
                        break;
                    }
                }
                if (found < 0) {
                    if (used > maxIndex) {
                        snprintf(reason, reasonSize, "more than %d colours (a new one at (%u, %u)); a sheet of %d bits a pixel has %d besides transparent",
                                 maxIndex, (unsigned)x, (unsigned)y, bpp, maxIndex);
                        png_longjmp(png, 1);
                    }
                    found = used++;
                    out->palette[found] = c;
                }
                indexed[(size_t)y * width + x] = (u8)found;
            }
        }
        out->paletteCount = used;
    }
    png_destroy_read_struct(&png, &info, NULL);
    free(rows);
    free(pixels);
    out->width = width;
    out->height = height;
    out->size = (size_t)width * height * (size_t)bpp / 8;
    out->tiles = (u8 *)malloc(out->size);
    if (out->tiles == NULL) {
        snprintf(reason, reasonSize, "out of memory");
        free(indexed);
        memset(out, 0, sizeof(*out));
        return FALSE;
    }
    PackTiles(indexed, width, height, bpp, out->tiles);
    free(indexed);
    return TRUE;
}

bool32 AssetFiles_DecodePicture(const u8 *data, size_t size, AssetPicture *out, char *reason, size_t reasonSize)
{
    PngReason why = { reason, reasonSize };
    png_structp png;
    png_infop info;
    PngSource src = { data, size, 0 };
    u8 *volatile pixels = NULL;
    png_bytep *volatile rows = NULL;
    png_uint_32 width, height;
    png_byte colorType, bitDepth;
    bool32 indexed;

    memset(out, 0, sizeof(*out));
    if (size < 8 || png_sig_cmp((png_const_bytep)data, 0, 8) != 0) {
        snprintf(reason, reasonSize, "not a PNG");
        return FALSE;
    }
    png = png_create_read_struct(PNG_LIBPNG_VER_STRING, (png_voidp)&why, PngError, PngWarning);
    info = (png != NULL) ? png_create_info_struct(png) : NULL;
    if (info == NULL) {
        if (png != NULL) {
            png_destroy_read_struct(&png, NULL, NULL);
        }
        snprintf(reason, reasonSize, "out of memory");
        return FALSE;
    }
    if (setjmp(png_jmpbuf(png))) {
        free(rows);
        free(pixels);
        png_destroy_read_struct(&png, &info, NULL);
        return FALSE;
    }
    png_set_read_fn(png, &src, PngRead);
    png_read_info(png, info);
    width = png_get_image_width(png, info);
    height = png_get_image_height(png, info);
    colorType = png_get_color_type(png, info);
    bitDepth = png_get_bit_depth(png, info);
    if (width == 0 || height == 0 || width > 4096 || height > 4096) {
        snprintf(reason, reasonSize, "%ux%u pixels; a picture is 1 to 4096 pixels each way", (unsigned)width, (unsigned)height);
        png_destroy_read_struct(&png, &info, NULL);
        return FALSE;
    }
    png_set_interlace_handling(png);
    indexed = (colorType == PNG_COLOR_TYPE_PALETTE);
    if (indexed) {
        png_colorp plte = NULL;
        png_bytep trns = NULL;
        int count = 0, trnsCount = 0;
        if (bitDepth < 8) {
            png_set_packing(png);
        }
        if (png_get_PLTE(png, info, &plte, &count) == PNG_INFO_PLTE && plte != NULL) {
            out->paletteCount = (count > 256) ? 256 : count;
            if (png_get_tRNS(png, info, &trns, &trnsCount, NULL) != PNG_INFO_tRNS) {
                trns = NULL;
                trnsCount = 0;
            }
            for (int i = 0; i < out->paletteCount; i++) {
                u32 a = (i == 0) ? 0 : (trns != NULL && i < trnsCount) ? trns[i] : 255;
                out->palette[i] = plte[i].red | ((u32)plte[i].green << 8) | ((u32)plte[i].blue << 16) | (a << 24);
            }
        }
    } else {
        png_set_expand(png);
        if (bitDepth == 16) {
            png_set_strip_16(png);
        }
        if (colorType == PNG_COLOR_TYPE_GRAY || colorType == PNG_COLOR_TYPE_GRAY_ALPHA) {
            png_set_gray_to_rgb(png);
        }
        if (!(colorType & PNG_COLOR_MASK_ALPHA) && !png_get_valid(png, info, PNG_INFO_tRNS)) {
            png_set_filler(png, 0xFF, PNG_FILLER_AFTER);
        }
    }
    png_read_update_info(png, info);
    {
        size_t rowBytes = png_get_rowbytes(png, info);
        size_t pixelBytes = indexed ? 1 : 4;
        if (rowBytes != (size_t)width * pixelBytes) {
            snprintf(reason, reasonSize, "unexpected row layout");
            png_destroy_read_struct(&png, &info, NULL);
            return FALSE;
        }
        pixels = (u8 *)malloc(rowBytes * height);
        rows = (png_bytep *)malloc(sizeof(png_bytep) * height);
        if (pixels == NULL || rows == NULL) {
            snprintf(reason, reasonSize, "out of memory");
            png_longjmp(png, 1);
        }
        for (png_uint_32 y = 0; y < height; y++) {
            rows[y] = pixels + (size_t)y * rowBytes;
        }
        png_read_image(png, rows);
        png_read_end(png, NULL);
    }
    if (indexed) {
        for (size_t k = 0; k < (size_t)width * height; k++) {
            if (pixels[k] >= out->paletteCount && pixels[k] != 0) {
                snprintf(reason, reasonSize, "the pixel at (%u, %u) is colour %u; the picture's palette has %d", (unsigned)(k % width),
                         (unsigned)(k / width), (unsigned)pixels[k], out->paletteCount);
                png_longjmp(png, 1);
            }
        }
        out->pixels = pixels;
    } else {
        out->rgba = (u32 *)pixels;
        for (size_t k = 0; k < (size_t)width * height; k++) {
            const u8 *px = pixels + k * 4;
            out->rgba[k] = px[0] | ((u32)px[1] << 8) | ((u32)px[2] << 16) | ((u32)px[3] << 24);
        }
    }
    free(rows);
    png_destroy_read_struct(&png, &info, NULL);
    out->width = width;
    out->height = height;
    return TRUE;
}

void AssetFiles_FreePicture(AssetPicture *picture)
{
    free(picture->pixels);
    free(picture->rgba);
    picture->pixels = NULL;
    picture->rgba = NULL;
}

bool32 AssetFiles_DecodePngTiles(const u8 *data, size_t size, const char *name, int bpp, AssetTiles *out)
{
    char reason[256] = "";
    if (!AssetFiles_DecodePngTilesReason(data, size, bpp, out, reason, sizeof(reason))) {
        fprintf(stderr, "[ASSETS] %s: %s\n", name, reason);
        return FALSE;
    }
    return TRUE;
}

bool32 AssetFiles_ReadPngTiles(const char *path, int bpp, AssetTiles *out)
{
    size_t size;
    u8 *data = AssetFiles_Read(path, &size);
    bool32 ok;
    if (data == NULL) {
        memset(out, 0, sizeof(*out));
        fprintf(stderr, "[ASSETS] %s: missing\n", path);
        return FALSE;
    }
    ok = AssetFiles_DecodePngTiles(data, size, path, bpp, out);
    free(data);
    return ok;
}

void AssetFiles_FreeTiles(AssetTiles *tiles)
{
    if (tiles != NULL) {
        free(tiles->tiles);
        memset(tiles, 0, sizeof(*tiles));
    }
}

/* ---------- JSON tables ---------- */

bool32 AssetJson_Int(const JsonValue *v, const char *file, const char *where, s64 min, s64 max, s64 *out)
{
    if (v == NULL || v->type != JSON_NUMBER) {
        fprintf(stderr, "[ASSETS] %s: %s: must be a whole number\n", file, where);
        return FALSE;
    }
    if (!(v->numVal >= (double)min && v->numVal <= (double)max)) {
        fprintf(stderr, "[ASSETS] %s: %s: %g is outside %lld..%lld\n", file, where, v->numVal, (long long)min, (long long)max);
        return FALSE;
    }
    if (v->numVal != (double)(s64)v->numVal) {
        fprintf(stderr, "[ASSETS] %s: %s: %g must be a whole number\n", file, where, v->numVal);
        return FALSE;
    }
    *out = (s64)v->numVal;
    return TRUE;
}

bool32 AssetJson_IntField(const JsonValue *obj, const char *key, const char *file, const char *where, s64 min, s64 max, s64 *out)
{
    char place[256];
    if (obj == NULL || obj->type != JSON_OBJECT) {
        fprintf(stderr, "[ASSETS] %s: %s: must be an object\n", file, where);
        return FALSE;
    }
    snprintf(place, sizeof(place), "%s.%s", where, key);
    if (Json_Get(obj, key) == NULL) {
        fprintf(stderr, "[ASSETS] %s: %s: missing\n", file, place);
        return FALSE;
    }
    return AssetJson_Int(Json_Get(obj, key), file, place, min, max, out);
}

int AssetJson_IntArray(const JsonValue *arr, const char *file, const char *where, s64 min, s64 max, void *out, int elemSize, int maxCount)
{
    if (arr == NULL || arr->type != JSON_ARRAY) {
        fprintf(stderr, "[ASSETS] %s: %s: must be a list of numbers\n", file, where);
        return -1;
    }
    if (arr->count > (size_t)maxCount) {
        fprintf(stderr, "[ASSETS] %s: %s: %zu entries, at most %d\n", file, where, arr->count, maxCount);
        return -1;
    }
    for (size_t i = 0; i < arr->count; i++) {
        char place[256];
        s64 v;
        snprintf(place, sizeof(place), "%s[%zu]", where, i);
        if (!AssetJson_Int(arr->items[i], file, place, min, max, &v)) {
            return -1;
        }
        switch (elemSize) {
            case 1:
                ((u8 *)out)[i] = (u8)v;
                break;
            case 2:
                ((u16 *)out)[i] = (u16)v;
                break;
            default:
                ((u32 *)out)[i] = (u32)v;
                break;
        }
    }
    return (int)arr->count;
}

void AssetFiles_IdFromPath(const char *path, char *out, size_t outSize)
{
    size_t i = 0;
    if (outSize == 0) {
        return;
    }
    for (; path != NULL && path[i] != '\0' && i + 1 < outSize; i++) {
        out[i] = (path[i] == '/') ? '.' : path[i];
    }
    out[i] = '\0';
}

void AssetFiles_PathFromId(const char *id, char *out, size_t outSize)
{
    size_t i = 0;
    if (outSize == 0) {
        return;
    }
    for (; id != NULL && id[i] != '\0' && i + 1 < outSize; i++) {
        out[i] = (id[i] == '.') ? '/' : id[i];
    }
    out[i] = '\0';
}
