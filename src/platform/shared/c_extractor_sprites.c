#include <png.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "global.h"
#include "platform/shared/c_extractor_sprites.h"
#include "platform/shared/mod_audio.h"
#include "platform/shared/platform_paths.h"
#include "platform/shared/sprite_names_data.h"

/*
 * Native C99 Sprite & Color-List Extractor (Phase 8B).
 *
 * Faithful C99 + libpng port of scripts/extractors/animations.py,
 * sprite_poses.py, and sprites.py, parallelized via Platform_RunParallel.
 *
 * Reads ROM SpriteAssetSet (0x0033186C), resolves all 551 ROM palettes + extra
 * 256-color palettes + named lists + underwater zone variants, composes every
 * GBA OAM multi-piece frame into a tightly-bounded whole-pose 8-bit indexed
 * PNG (index 0 transparent via tRNS), and emits:
 *   colors/<list>.pal
 *   colors/index.json
 *   colors/underwater.json
 *   sprites/<name>.lua
 *   sprites/<name>/<n>.png
 *   sprites/index.json
 *   sprites/rows.json
 * matching color_store.c and sprite_store.c with zero external Python/JSON
 * runtime dependencies.
 */

#define SPRITES_MANIFEST_VERSION 3
#define SPRITES_MANIFEST_FILE    ".sprites_manifest"

#define ROM_BASE            0x08000000U
#define SPRITE_TABLES_OFF   0x0033186CU
#define NUM_ANIMATIONS      1524U
#define EXPECTED_PALETTES   0x08354048U
#define EXPECTED_TILES_4BPP 0x0876CE98U
#define EXPECTED_TILES_8BPP 0x08DFE6F8U
#define PALETTES_OFF        0x00354048U
#define PALETTE_COUNT       551U
#define TILES_4BPP_OFF      0x0076CE98U
#define TILES_4BPP_COUNT    (0x691860U / 32U)
#define TILES_8BPP_OFF      0x00DFE6F8U
#define TILES_8BPP_COUNT    (0x11100U / 64U)

#define WATER_ZONE_COUNT 5U
#define NAME_BUF_LEN     160U

#define CMD_TILES       (-1)
#define CMD_PALETTE     (-2)
#define CMD_JUMP_BACK   (-3)
#define CMD_END         (-4)
#define CMD_SOUND       (-5)
#define CMD_HITBOX      (-6)
#define CMD_TRANSLATE   (-7)
#define ANIM_SKIP2      (-8)
#define CMD_CHANGE_ANIM (-9)
#define ANIM_SKIP3      (-10)
#define CMD_PRIORITY    (-11)
#define CMD_OAM_ORDER   (-12)

static const u8 kOamWidths[3][4] = {
    { 8, 16, 32, 64 },
    { 16, 32, 32, 64 },
    { 8, 8, 16, 32 },
};

static const u8 kOamHeights[3][4] = {
    { 8, 16, 32, 64 },
    { 8, 8, 16, 32 },
    { 16, 32, 32, 64 },
};

static const char *const kCharacters[5] = { "sonic", "cream", "tails", "knuckles", "amy" };
static const char *const kHandWaterChars[5] = { "amy", "cream", "knuckles", "sonic", "tails" };
static const char *const kWaterZones[WATER_ZONE_COUNT] = {
    "ocean_base", "toy_kingdom", "twinkle_snow", "cyber_track", "cyber_track_act9",
};
static const u16 kWaterAnims[WATER_ZONE_COUNT] = { 1350U, 1351U, 1352U, 1353U, 1354U };

/* ---------- Endian-explicit ROM & string helpers ---------- */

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

static s32 ReadLeS32(const u8 *p)
{
    return (s32)ReadLe32(p);
}

static u8 Rgb5To8(u16 c5)
{
    return (u8)((c5 * 255U) / 31U);
}

static bool32 IsRomPtr(u32 v, size_t romSize)
{
    return (v >= ROM_BASE && (size_t)(v - ROM_BASE) < romSize);
}

static bool32 StartsWith(const char *s, const char *prefix)
{
    return strncmp(s, prefix, strlen(prefix)) == 0;
}

static bool32 IsAllAsciiDigits(const char *s)
{
    if (s == NULL || s[0] == '\0') {
        return FALSE;
    }
    for (const char *p = s; *p != '\0'; p++) {
        if (*p < '0' || *p > '9') {
            return FALSE;
        }
    }
    return TRUE;
}

static void PathToDot(const char *path, char *out, size_t outSize)
{
    size_t i = 0;
    for (; path[i] != '\0' && i + 1 < outSize; i++) {
        out[i] = (path[i] == '/') ? '.' : path[i];
    }
    out[i] = '\0';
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

static int CompareU32(const void *a, const void *b)
{
    u32 va = *(const u32 *)a;
    u32 vb = *(const u32 *)b;
    return (va < vb) ? -1 : (va > vb) ? 1 : 0;
}

static bool32 HasU32(const u32 *sorted, u32 count, u32 val)
{
    u32 lo = 0;
    u32 hi = count;
    while (lo < hi) {
        u32 mid = lo + (hi - lo) / 2U;
        if (sorted[mid] == val) {
            return TRUE;
        }
        if (sorted[mid] < val) {
            lo = mid + 1U;
        } else {
            hi = mid;
        }
    }
    return FALSE;
}

static u32 FindRunEnd(const u32 *sortedStarts, u32 count, u32 start, u32 fallbackEnd)
{
    u32 lo = 0;
    u32 hi = count;
    while (lo < hi) {
        u32 mid = lo + (hi - lo) / 2U;
        if (sortedStarts[mid] <= start) {
            lo = mid + 1U;
        } else {
            hi = mid;
        }
    }
    return (lo < count) ? sortedStarts[lo] : fallbackEnd;
}

static int CompareStrPtr(const void *a, const void *b)
{
    const char *sa = *(const char *const *)a;
    const char *sb = *(const char *const *)b;
    return strcmp(sa, sb);
}

static int CmdArgWords(s32 cmd)
{
    switch (cmd) {
        case CMD_TILES:
        case CMD_PALETTE:
        case CMD_HITBOX:
        case ANIM_SKIP2:
            return 2;
        case CMD_JUMP_BACK:
        case CMD_SOUND:
        case CMD_TRANSLATE:
        case CMD_CHANGE_ANIM:
        case CMD_PRIORITY:
        case CMD_OAM_ORDER:
            return 1;
        case CMD_END:
            return 0;
        case ANIM_SKIP3:
            return 3;
        default:
            return -1;
    }
}

/* ---------- libpng 8-bit indexed PNG writer (index 0 transparent) ---------- */

static bool32 WriteIndexedPng(const char *path, u32 width, u32 height, const u8 *pixels, const u16 *palette, u32 colorCount)
{
    if (width == 0 || height == 0 || pixels == NULL || palette == NULL || colorCount == 0) {
        return FALSE;
    }
    if (colorCount > 256U) {
        colorCount = 256U;
    }

    FILE *fp = fopen(path, "wb");
    if (fp == NULL) {
        EnsureParentDir(path);
        fp = fopen(path, "wb");
        if (fp == NULL) {
            return FALSE;
        }
    }

    png_structp pngPtr = png_create_write_struct(PNG_LIBPNG_VER_STRING, NULL, NULL, NULL);
    if (pngPtr == NULL) {
        fclose(fp);
        return FALSE;
    }
    png_infop infoPtr = png_create_info_struct(pngPtr);
    if (infoPtr == NULL) {
        png_destroy_write_struct(&pngPtr, NULL);
        fclose(fp);
        return FALSE;
    }
    png_bytep *volatile rows = NULL;
    if (setjmp(png_jmpbuf(pngPtr))) {
        free(rows);
        png_destroy_write_struct(&pngPtr, &infoPtr);
        fclose(fp);
        return FALSE;
    }

    png_init_io(pngPtr, fp);
    png_set_IHDR(pngPtr, infoPtr, width, height, 8, PNG_COLOR_TYPE_PALETTE, PNG_INTERLACE_NONE, PNG_COMPRESSION_TYPE_DEFAULT,
                 PNG_FILTER_TYPE_DEFAULT);

    png_color plte[256];
    for (u32 i = 0; i < colorCount; i++) {
        u16 w = palette[i];
        plte[i].red = Rgb5To8(w & 31U);
        plte[i].green = Rgb5To8((w >> 5) & 31U);
        plte[i].blue = Rgb5To8((w >> 10) & 31U);
    }
    png_set_PLTE(pngPtr, infoPtr, plte, (int)colorCount);

    png_byte trans = 0;
    png_set_tRNS(pngPtr, infoPtr, &trans, 1, NULL);

    png_write_info(pngPtr, infoPtr);

    rows = (png_bytep *)malloc(height * sizeof(png_bytep));
    if (rows == NULL) {
        png_destroy_write_struct(&pngPtr, &infoPtr);
        fclose(fp);
        return FALSE;
    }
    for (u32 y = 0; y < height; y++) {
        rows[y] = (png_bytep)(uintptr_t)(pixels + (size_t)y * width);
    }
    png_write_image(pngPtr, rows);
    png_write_end(pngPtr, NULL);
    free(rows);
    rows = NULL;

    png_destroy_write_struct(&pngPtr, &infoPtr);
    bool32 ok = (ferror(fp) == 0);
    if (fclose(fp) != 0) {
        ok = FALSE;
    }
    return ok;
}

/* ---------- Frame, OAM, script, and pose structures ---------- */

typedef struct {
    u16 oamIdx;
    u16 parts;
    u16 width;
    u16 height;
    s16 originX;
    s16 originY;
    bool8 flipX;
    bool8 flipY;
} RomFrame;

typedef struct {
    s16 x;
    s16 y;
    u8 shape;
    u8 size;
    u16 tile;
    u8 palette;
    u8 matrix;
    bool8 bpp8;
} RomOam;

typedef struct {
    s32 op; /* >= 0: show (duration=op, frame=a0); < 0: CMD_* */
    s32 a0; /* CMD_JUMP_BACK stores resolved target command index */
    s32 a1;
    s32 a2;
} RomCmd;

typedef struct {
    RomCmd *cmds;
    u32 cmdCount;
    u32 *visitSi;
    s32 *visitColorKey; /* color key for show(frame>=0) visits, else -1 */
    u8 *visitRow;       /* palette row for show(frame>=0) visits */
    u32 visitCount;
} RomVariant;

typedef struct {
    u32 w;
    u32 h;
    s32 originX;
    s32 originY;
    bool8 bpp8;
    u8 *pixels;
} ComposedPose;

typedef struct {
    u32 picIdx;
    u8 row;
} AnimPoseRow;

typedef struct {
    bool8 empty;
    s32 sameAs;
    u32 entryOff;
    u32 entryCount;
    u32 dimsOff;
    u32 frameCount;
    u32 oamsOff;
    u32 oamCount;
    RomVariant *variants;
    RomFrame *frames;
    RomOam *oams;
    char pathName[NAME_BUF_LEN];
    char dotName[NAME_BUF_LEN];
    AnimPoseRow *poseRows;
    u32 poseRowCount;
} AnimMeta;

typedef struct {
    u16 animId;
    bool8 isCensus;
    char sortKey[32];
    char listName[NAME_BUF_LEN];
    u16 colors[256];
} ExtraColor;

typedef struct {
    char fromName[NAME_BUF_LEN];
    char toName[NAME_BUF_LEN];
} UnderwaterPair;

typedef struct {
    UnderwaterPair *pairs;
    u32 count;
    u32 cap;
} UnderwaterZoneMap;

typedef struct {
    char relPath[NAME_BUF_LEN];
    u16 colors[256];
    u32 colorCount;
} PalWriteJob;

typedef struct {
    u16 (*palettes)[16];
    char numbered[PALETTE_COUNT][NAME_BUF_LEN];
    bool8 bigPal[PALETTE_COUNT];
    u16 stepRowMask[PALETTE_COUNT];
    u32 (*userCounts)[NUM_ANIMATIONS];
    bool8 pidHasUser[PALETTE_COUNT];
    u16 pidOrder[PALETTE_COUNT];
    u32 pidOrderCount;
    ExtraColor *extras;
    u32 extraCount;
    u32 extraCap;
    char (*taken)[NAME_BUF_LEN];
    u32 takenCount;
    u32 takenCap;
    UnderwaterZoneMap uwZones[WATER_ZONE_COUNT];
} ColorTable;

static RomFrame DecodeFrame(const u8 *p)
{
    RomFrame f;
    u16 rawOam = ReadLe16(p + 0);
    f.oamIdx = (u16)(rawOam & 0x3FFFU);
    f.flipX = (rawOam & 0x4000U) ? TRUE : FALSE;
    f.flipY = (rawOam & 0x8000U) ? TRUE : FALSE;
    f.parts = ReadLe16(p + 2);
    f.width = ReadLe16(p + 4);
    f.height = ReadLe16(p + 6);
    f.originX = ReadLeS16(p + 8);
    f.originY = ReadLeS16(p + 10);
    return f;
}

static RomOam DecodeOam(const u8 *p)
{
    RomOam o;
    u16 a0 = ReadLe16(p + 0);
    u16 a1 = ReadLe16(p + 2);
    u16 a2 = ReadLe16(p + 4);
    int y = (int)(a0 & 0xFFU);
    int x = (int)(a1 & 0x1FFU);
    o.y = (s16)((y > 0x7F) ? (y - 0x100) : y);
    o.x = (s16)((x > 0xFF) ? (x - 0x200) : x);
    o.shape = (u8)((a0 >> 14) & 3U);
    o.size = (u8)((a1 >> 14) & 3U);
    o.tile = (u16)(a2 & 0x3FFU);
    o.palette = (u8)((a2 >> 12) & 15U);
    o.matrix = (u8)((a1 >> 9) & 31U);
    o.bpp8 = ((a0 >> 13) & 1U) ? TRUE : FALSE;
    return o;
}

/* ---------- Pose composition (exact port of sprite_poses.py:compose) ---------- */

static u8 SamplePiecePixel(const u8 *rom, size_t romSize, const RomOam *o, u32 tileIdx, u32 tileCount, bool32 tiles8, u32 tilesW,
                           s32 tx, s32 ty)
{
    u32 t = (u32)o->tile + (u32)(ty / 8) * tilesW + (u32)(tx / 8);
    if (t >= tileCount) {
        return 0;
    }
    u32 gt = tileIdx + t;
    if (tiles8) {
        size_t off = (size_t)TILES_8BPP_OFF + (size_t)gt * 64U + (size_t)(ty % 8) * 8U + (size_t)(tx % 8);
        if (gt < TILES_8BPP_COUNT && off < romSize) {
            return rom[off];
        }
        return 0;
    } else {
        size_t off = (size_t)TILES_4BPP_OFF + (size_t)gt * 32U + (size_t)(ty % 8) * 4U + (size_t)((tx % 8) / 2);
        if (gt < TILES_4BPP_COUNT && off < romSize) {
            u8 b = rom[off];
            return (tx & 1) ? (u8)(b >> 4) : (u8)(b & 0x0FU);
        }
        return 0;
    }
}

static bool32 ComposePose(const u8 *rom, size_t romSize, const RomFrame *frame, const RomOam *oams, u32 oamCount, u32 tileIdx,
                          u32 tileCount, bool32 tiles8, ComposedPose *out)
{
    memset(out, 0, sizeof(*out));
    if (frame->oamIdx + frame->parts > oamCount) {
        return FALSE;
    }

    s32 x0 = 0;
    s32 y0 = 0;
    s32 x1 = (s32)frame->width;
    s32 y1 = (s32)frame->height;

    /* Pass 1: grow bounding box from frame box only for non-transparent painted pixels
     * (matching sprite_poses.py:129-131 so empty tile borders don't pad pose dimensions). */
    for (int pi = (int)frame->parts - 1; pi >= 0; pi--) {
        const RomOam *o = &oams[frame->oamIdx + (u32)pi];
        if (o->shape >= 3 || o->size >= 4) {
            continue;
        }
        s32 pw = kOamWidths[o->shape][o->size];
        s32 ph = kOamHeights[o->shape][o->size];
        bool32 mirrorX = (o->matrix & 8U) != 0;
        bool32 mirrorY = (o->matrix & 16U) != 0;
        s32 px0 = o->x;
        s32 py0 = o->y;
        if (frame->flipX) {
            px0 = (s32)frame->width - pw - px0;
            mirrorX = !mirrorX;
        }
        if (frame->flipY) {
            py0 = (s32)frame->height - ph - py0;
            mirrorY = !mirrorY;
        }
        u32 tilesW = (u32)(pw / 8);
        for (s32 y = 0; y < ph; y++) {
            s32 ty = mirrorY ? (ph - 1 - y) : y;
            for (s32 x = 0; x < pw; x++) {
                s32 tx = mirrorX ? (pw - 1 - x) : x;
                u8 v = SamplePiecePixel(rom, romSize, o, tileIdx, tileCount, tiles8, tilesW, tx, ty);
                if (v != 0) {
                    s32 px = px0 + x;
                    s32 py = py0 + y;
                    if (px < x0) {
                        x0 = px;
                    }
                    if (py < y0) {
                        y0 = py;
                    }
                    if (px + 1 > x1) {
                        x1 = px + 1;
                    }
                    if (py + 1 > y1) {
                        y1 = py + 1;
                    }
                }
            }
        }
    }

    s32 fullW = x1 - x0;
    s32 fullH = y1 - y0;
    if (fullW <= 0) {
        fullW = 1;
    }
    if (fullH <= 0) {
        fullH = 1;
    }
    if (fullW > 1024 || fullH > 1024) {
        return FALSE;
    }

    u8 *buf = (u8 *)calloc((size_t)fullW * (size_t)fullH, 1);
    if (buf == NULL) {
        return FALSE;
    }

    /* Pass 2: paint pieces back-to-front so lower piece indices lie on top (GBA OAM order). */
    for (int pi = (int)frame->parts - 1; pi >= 0; pi--) {
        const RomOam *o = &oams[frame->oamIdx + (u32)pi];
        if (o->shape >= 3 || o->size >= 4) {
            continue;
        }
        s32 pw = kOamWidths[o->shape][o->size];
        s32 ph = kOamHeights[o->shape][o->size];
        bool32 mirrorX = (o->matrix & 8U) != 0;
        bool32 mirrorY = (o->matrix & 16U) != 0;
        s32 px0 = o->x;
        s32 py0 = o->y;
        if (frame->flipX) {
            px0 = (s32)frame->width - pw - px0;
            mirrorX = !mirrorX;
        }
        if (frame->flipY) {
            py0 = (s32)frame->height - ph - py0;
            mirrorY = !mirrorY;
        }
        u32 tilesW = (u32)(pw / 8);
        for (s32 y = 0; y < ph; y++) {
            s32 ty = mirrorY ? (ph - 1 - y) : y;
            for (s32 x = 0; x < pw; x++) {
                s32 tx = mirrorX ? (pw - 1 - x) : x;
                u8 v = SamplePiecePixel(rom, romSize, o, tileIdx, tileCount, tiles8, tilesW, tx, ty);
                if (v != 0) {
                    s32 dx = px0 + x - x0;
                    s32 dy = py0 + y - y0;
                    if (dx >= 0 && dx < fullW && dy >= 0 && dy < fullH) {
                        buf[(size_t)dy * (size_t)fullW + (size_t)dx] = v;
                    }
                }
            }
        }
    }

    out->w = (u32)fullW;
    out->h = (u32)fullH;
    out->originX = (s32)frame->originX - x0;
    out->originY = (s32)frame->originY - y0;
    out->bpp8 = tiles8 ? TRUE : FALSE;
    out->pixels = buf;
    return TRUE;
}

/* ---------- Animation name loading (embedded table + digit-only mapping) ---------- */

static void LoadAnimNames(AnimMeta *anims)
{
    char (*rawNames)[NAME_BUF_LEN] = (char (*)[NAME_BUF_LEN])calloc(NUM_ANIMATIONS, sizeof(*rawNames));
    for (u32 i = 0; i < NUM_ANIMATIONS; i++) {
        const char *nm = (i < SPRITE_NAMES_COUNT) ? kSpriteRawNames[i] : NULL;
        if (nm == NULL || nm[0] == '\0' || IsAllAsciiDigits(nm)) {
            snprintf(anims[i].pathName, sizeof(anims[i].pathName), "unnamed/%04u", (unsigned)i);
        } else {
            snprintf(anims[i].pathName, sizeof(anims[i].pathName), "%s", nm);
        }
        if (rawNames != NULL) {
            snprintf(rawNames[i], sizeof(rawNames[i]), "%s", anims[i].pathName);
        }
    }
    /* Disambiguate any duplicate names matching sprites.py:103-107. */
    if (rawNames != NULL) {
        for (u32 i = 0; i < NUM_ANIMATIONS; i++) {
            u32 count = 0;
            for (u32 j = 0; j < NUM_ANIMATIONS; j++) {
                if (strcmp(rawNames[i], rawNames[j]) == 0) {
                    count++;
                    if (count > 1U) {
                        break;
                    }
                }
            }
            if (count > 1U) {
                snprintf(anims[i].pathName, sizeof(anims[i].pathName), "%s_%04u", rawNames[i], (unsigned)i);
            }
        }
        free(rawNames);
    }
    for (u32 i = 0; i < NUM_ANIMATIONS; i++) {
        PathToDot(anims[i].pathName, anims[i].dotName, sizeof(anims[i].dotName));
    }
}

/* ---------- ROM script decoder & 2-pass variant walker ---------- */

static bool32 DecodeVariantScript(const u8 *rom, size_t romSize, size_t off, RomVariant *out)
{
    u32 cap = 16U;
    u32 count = 0;
    RomCmd *cmds = (RomCmd *)malloc(cap * sizeof(RomCmd));
    u32 *wordStarts = (u32 *)malloc(cap * sizeof(u32));
    if (cmds == NULL || wordStarts == NULL) {
        free(cmds);
        free(wordStarts);
        return FALSE;
    }

    size_t scan = off;
    u32 wordPos = 0;
    while (scan + 4U <= romSize) {
        if (count == cap) {
            u32 newCap = cap * 2U;
            RomCmd *nc = (RomCmd *)realloc(cmds, newCap * sizeof(RomCmd));
            u32 *nw = (u32 *)realloc(wordStarts, newCap * sizeof(u32));
            if (nc == NULL || nw == NULL) {
                free(nc != NULL ? nc : cmds);
                free(nw != NULL ? nw : wordStarts);
                return FALSE;
            }
            cmds = nc;
            wordStarts = nw;
            cap = newCap;
        }

        s32 w = ReadLeS32(rom + scan);
        scan += 4U;
        wordStarts[count] = wordPos;

        RomCmd c;
        memset(&c, 0, sizeof(c));
        c.op = w;

        if (w >= 0) {
            if (scan + 4U > romSize) {
                break;
            }
            c.a0 = ReadLeS32(rom + scan);
            scan += 4U;
            wordPos += 2U;
            cmds[count++] = c;
        } else {
            int nArgs = CmdArgWords(w);
            if (nArgs < 0 || scan + (size_t)nArgs * 4U > romSize) {
                c.op = CMD_END;
                cmds[count++] = c;
                break;
            }
            if (nArgs >= 1) {
                c.a0 = ReadLeS32(rom + scan);
            }
            if (nArgs >= 2) {
                c.a1 = ReadLeS32(rom + scan + 4U);
            }
            if (nArgs >= 3) {
                c.a2 = ReadLeS32(rom + scan + 8U);
            }
            scan += (size_t)nArgs * 4U;
            if (w == CMD_JUMP_BACK) {
                /* Store raw target word offset temporarily; resolve to cmd index below. */
                u32 back = (u32)c.a0;
                c.a0 = (s32)((wordPos >= back) ? (wordPos - back) : 0U);
            }
            wordPos += 1U + (u32)nArgs;
            cmds[count++] = c;
            if (w == CMD_END || w == CMD_JUMP_BACK || w == CMD_CHANGE_ANIM) {
                break;
            }
        }
    }

    for (u32 i = 0; i < count; i++) {
        if (cmds[i].op == CMD_JUMP_BACK) {
            u32 targetWord = (u32)cmds[i].a0;
            u32 targetIdx = 0;
            for (u32 k = 0; k < count; k++) {
                if (wordStarts[k] == targetWord) {
                    targetIdx = k;
                    break;
                }
                if (wordStarts[k] > targetWord) {
                    targetIdx = k;
                    break;
                }
            }
            cmds[i].a0 = (s32)targetIdx;
        }
    }

    free(wordStarts);
    out->cmds = cmds;
    out->cmdCount = count;
    return TRUE;
}

static bool32 WalkVariant2Pass(RomVariant *v)
{
    u32 cap = (v->cmdCount > 0) ? (v->cmdCount * 2U + 4U) : 4U;
    u32 count = 0;
    u32 *visitSi = (u32 *)malloc(cap * sizeof(u32));
    if (visitSi == NULL) {
        return FALSE;
    }

    u32 i = 0;
    u32 loops = 0;
    u32 guard = 0;
    while (i < v->cmdCount && guard < 100000U) {
        guard++;
        if (count == cap) {
            u32 newCap = cap * 2U;
            u32 *nv = (u32 *)realloc(visitSi, newCap * sizeof(u32));
            if (nv == NULL) {
                free(visitSi);
                return FALSE;
            }
            visitSi = nv;
            cap = newCap;
        }
        visitSi[count++] = i;
        s32 op = v->cmds[i].op;
        if (op == CMD_END || op == CMD_CHANGE_ANIM) {
            break;
        }
        if (op == CMD_JUMP_BACK) {
            loops++;
            if (loops >= 2U) {
                break;
            }
            i = (u32)v->cmds[i].a0;
            continue;
        }
        i++;
    }

    v->visitSi = visitSi;
    v->visitCount = count;
    v->visitColorKey = (s32 *)malloc((count > 0 ? count : 1U) * sizeof(s32));
    v->visitRow = (u8 *)calloc(count > 0 ? count : 1U, sizeof(u8));
    if (v->visitColorKey == NULL || v->visitRow == NULL) {
        free(v->visitSi);
        free(v->visitColorKey);
        free(v->visitRow);
        v->visitSi = NULL;
        v->visitColorKey = NULL;
        v->visitRow = NULL;
        v->visitCount = 0;
        return FALSE;
    }
    for (u32 k = 0; k < count; k++) {
        v->visitColorKey[k] = -1;
    }
    return TRUE;
}

/* ---------- Palette state & color table helpers ---------- */

typedef struct {
    bool8 set;
    u16 pid;
    u16 colors;
    u32 order;
} PalSlot;

typedef struct {
    PalSlot slots[16];
    u32 nextOrder;
} PalState;

static void PalState_Set(PalState *st, u32 row, u16 pid, u16 colors)
{
    if (row >= 16U) {
        return;
    }
    if (!st->slots[row].set) {
        st->slots[row].order = st->nextOrder++;
    }
    st->slots[row].set = TRUE;
    st->slots[row].pid = pid;
    st->slots[row].colors = colors;
}

static s32 PaletteOf(const PalState *st, u32 row, bool32 bpp8)
{
    if (bpp8) {
        s32 found = -1;
        u32 bestOrder = 0xFFFFFFFFU;
        for (u32 at = 0; at < 16U; at++) {
            if (st->slots[at].set && st->slots[at].colors == 256U && st->slots[at].order < bestOrder) {
                bestOrder = st->slots[at].order;
                found = (s32)st->slots[at].pid;
            }
        }
        return found;
    }
    if (row < 16U && st->slots[row].set && st->slots[row].colors == 16U) {
        return (s32)st->slots[row].pid;
    }
    s32 found = -1;
    u32 bestOrder = 0xFFFFFFFFU;
    for (u32 at = 0; at < 16U; at++) {
        if (st->slots[at].set && st->slots[at].colors == 256U && at <= row && st->slots[at].order < bestOrder) {
            bestOrder = st->slots[at].order;
            found = (s32)st->slots[at].pid + (s32)(row - at);
        }
    }
    return found;
}

static s32 PalState_FirstPid(const PalState *st)
{
    s32 found = -1;
    u32 bestOrder = 0xFFFFFFFFU;
    for (u32 at = 0; at < 16U; at++) {
        if (st->slots[at].set && st->slots[at].order < bestOrder) {
            bestOrder = st->slots[at].order;
            found = (s32)st->slots[at].pid;
        }
    }
    return (found >= 0) ? found : 0;
}

static s32 FindOrAddExtraColor(ColorTable *ct, u16 animId, bool32 isCensus, const u16 colors[256])
{
    for (u32 i = 0; i < ct->extraCount; i++) {
        if (ct->extras[i].animId == animId && ct->extras[i].isCensus == (isCensus ? TRUE : FALSE)) {
            return (s32)(PALETTE_COUNT + i);
        }
    }
    if (ct->extraCount == ct->extraCap) {
        u32 newCap = (ct->extraCap == 0) ? 16U : ct->extraCap * 2U;
        ExtraColor *grown = (ExtraColor *)realloc(ct->extras, newCap * sizeof(ExtraColor));
        if (grown == NULL) {
            return -1;
        }
        ct->extras = grown;
        ct->extraCap = newCap;
    }
    u32 idx = ct->extraCount++;
    ExtraColor *e = &ct->extras[idx];
    memset(e, 0, sizeof(*e));
    e->animId = animId;
    e->isCensus = isCensus ? TRUE : FALSE;
    snprintf(e->sortKey, sizeof(e->sortKey), "%s:%u", isCensus ? "census" : "made", (unsigned)animId);
    for (u32 k = 0; k < 256U; k++) {
        e->colors[k] = (u16)(colors[k] & 0x7FFFU);
    }
    return (s32)(PALETTE_COUNT + idx);
}

static bool32 IsTaken(const ColorTable *ct, const char *name)
{
    for (u32 i = 0; i < ct->takenCount; i++) {
        if (strcmp(ct->taken[i], name) == 0) {
            return TRUE;
        }
    }
    return FALSE;
}

static bool32 ClaimName(ColorTable *ct, const char *base, char *out, size_t outSize)
{
    char cand[NAME_BUF_LEN];
    snprintf(cand, sizeof(cand), "%s", base);
    u32 k = 2U;
    while (IsTaken(ct, cand)) {
        snprintf(cand, sizeof(cand), "%s_%u", base, (unsigned)k);
        k++;
    }
    if (ct->takenCount == ct->takenCap) {
        u32 newCap = (ct->takenCap == 0) ? 640U : ct->takenCap * 2U;
        char (*grown)[NAME_BUF_LEN] = (char (*)[NAME_BUF_LEN])realloc(ct->taken, newCap * sizeof(*ct->taken));
        if (grown == NULL) {
            return FALSE;
        }
        ct->taken = grown;
        ct->takenCap = newCap;
    }
    snprintf(ct->taken[ct->takenCount++], NAME_BUF_LEN, "%s", cand);
    snprintf(out, outSize, "%s", cand);
    return TRUE;
}

static const char *ColorKeyName(const ColorTable *ct, s32 colorKey)
{
    if (colorKey >= 0 && (u32)colorKey < PALETTE_COUNT) {
        return (ct->numbered[colorKey][0] != '\0') ? ct->numbered[colorKey] : NULL;
    }
    if (colorKey >= (s32)PALETTE_COUNT) {
        u32 idx = (u32)colorKey - PALETTE_COUNT;
        if (idx < ct->extraCount && ct->extras[idx].listName[0] != '\0') {
            return ct->extras[idx].listName;
        }
    }
    return NULL;
}

static u32 ColorsOfKey(const ColorTable *ct, s32 colorKey, u16 outWords[256])
{
    if (colorKey >= (s32)PALETTE_COUNT) {
        u32 idx = (u32)colorKey - PALETTE_COUNT;
        if (idx < ct->extraCount) {
            memcpy(outWords, ct->extras[idx].colors, 256U * sizeof(u16));
            return 256U;
        }
    }
    u32 pid = (colorKey >= 0 && (u32)colorKey < PALETTE_COUNT) ? (u32)colorKey : 0U;
    if (ct->bigPal[pid]) {
        u32 rows = (PALETTE_COUNT - pid < 16U) ? (PALETTE_COUNT - pid) : 16U;
        for (u32 r = 0; r < rows; r++) {
            for (u32 c = 0; c < 16U; c++) {
                outWords[r * 16U + c] = (u16)(ct->palettes[pid + r][c] & 0x7FFFU);
            }
        }
        return rows * 16U;
    }
    for (u32 c = 0; c < 16U; c++) {
        outWords[c] = (u16)(ct->palettes[pid][c] & 0x7FFFU);
    }
    return 16U;
}

/* ---------- Phase 1: Walk scripts to gather palette users, extra colors & visit palettes ---------- */

static bool32 WalkAllAnimations(const u8 *rom, size_t romSize, AnimMeta *anims, ColorTable *ct)
{
    for (u32 n = 0; n < NUM_ANIMATIONS; n++) {
        AnimMeta *a = &anims[n];
        if (a->empty || a->sameAs >= 0) {
            continue;
        }

        /* Collect big_palettes and step_rows from raw commands (sprites.py:333, 515). */
        for (u32 vi = 0; vi < a->entryCount; vi++) {
            const RomVariant *v = &a->variants[vi];
            for (u32 si = 0; si < v->cmdCount; si++) {
                const RomCmd *c = &v->cmds[si];
                if (c->op == CMD_PALETTE) {
                    u32 pid = (u32)c->a0 & 0xFFFFU;
                    u32 colors = (u32)c->a1 & 0xFFFFU;
                    u32 at = ((u32)c->a1 >> 16) & 0xFFFFU;
                    if (pid < PALETTE_COUNT) {
                        if (colors == 256U) {
                            ct->bigPal[pid] = TRUE;
                        } else if (colors == 16U) {
                            u32 row = at / 16U;
                            if (row < 16U) {
                                ct->stepRowMask[pid] |= (u16)(1U << row);
                            }
                        }
                    }
                }
            }
        }

        /* Walk each variant with 2-pass loop walk matching sprites.py:163-222. */
        for (u32 vi = 0; vi < a->entryCount; vi++) {
            RomVariant *v = &a->variants[vi];
            if (!WalkVariant2Pass(v)) {
                return FALSE;
            }
            bool32 hasTiles = FALSE;
            bool32 tiles8 = FALSE;
            PalState palState;
            memset(&palState, 0, sizeof(palState));

            for (u32 k = 0; k < v->visitCount; k++) {
                const RomCmd *c = &v->cmds[v->visitSi[k]];
                if (c->op == CMD_TILES) {
                    hasTiles = TRUE;
                    tiles8 = (((u32)c->a0 & 0x80000000U) != 0);
                } else if (c->op == CMD_PALETTE) {
                    u16 pid = (u16)((u32)c->a0 & 0xFFFFU);
                    u16 colors = (u16)((u32)c->a1 & 0xFFFFU);
                    u32 row = (((u32)c->a1 >> 16) & 0xFFFFU) / 16U;
                    PalState_Set(&palState, row, pid, colors);
                    if (pid < PALETTE_COUNT) {
                        if (!ct->pidHasUser[pid]) {
                            ct->pidHasUser[pid] = TRUE;
                            ct->pidOrder[ct->pidOrderCount++] = pid;
                        }
                        ct->userCounts[pid][n]++;
                    }
                } else if (c->op >= 0 && c->a0 >= 0 && (u32)c->a0 < a->frameCount && hasTiles) {
                    const RomFrame *f = &a->frames[c->a0];
                    u8 row = (f->parts > 0 && f->oamIdx < a->oamCount) ? a->oams[f->oamIdx].palette : 0U;
                    v->visitRow[k] = row;

                    s32 pid = PaletteOf(&palState, row, tiles8);
                    if (pid < 0) {
                        /* Fallback 1: check palettes loaded by other variants of this animation. */
                        s32 otherPids[256];
                        u32 otherCounts[256];
                        u32 otherLen = 0;
                        for (u32 v2i = 0; v2i < a->entryCount; v2i++) {
                            const RomVariant *v2 = &a->variants[v2i];
                            PalState st2;
                            memset(&st2, 0, sizeof(st2));
                            for (u32 s2 = 0; s2 < v2->cmdCount; s2++) {
                                const RomCmd *c2 = &v2->cmds[s2];
                                if (c2->op == CMD_PALETTE) {
                                    PalState_Set(&st2, (((u32)c2->a1 >> 16) & 0xFFFFU) / 16U, (u16)((u32)c2->a0 & 0xFFFFU),
                                                 (u16)((u32)c2->a1 & 0xFFFFU));
                                }
                            }
                            s32 p2 = PaletteOf(&st2, row, tiles8);
                            if (p2 >= 0) {
                                bool32 found = FALSE;
                                for (u32 m = 0; m < otherLen; m++) {
                                    if (otherPids[m] == p2) {
                                        otherCounts[m]++;
                                        found = TRUE;
                                        break;
                                    }
                                }
                                if (!found && otherLen < 256U) {
                                    otherPids[otherLen] = p2;
                                    otherCounts[otherLen] = 1U;
                                    otherLen++;
                                }
                            }
                        }
                        if (otherLen > 0) {
                            u32 bestCount = 0;
                            for (u32 m = 0; m < otherLen; m++) {
                                if (otherCounts[m] > bestCount) {
                                    bestCount = otherCounts[m];
                                    pid = otherPids[m];
                                }
                            }
                        }
                    }

                    if (pid < 0 && tiles8) {
                        /* Fallback 2: 8bpp pose using census 256-color palette (read from ROM) or synthesized from 16-color steps. */
                        const SpriteCensusPal256Spec *c256 = NULL;
                        for (u32 ci = 0; ci < SPRITE_CENSUS_COLORS256_COUNT; ci++) {
                            if (kSpriteCensusColors256[ci].animId == n) {
                                c256 = &kSpriteCensusColors256[ci];
                                break;
                            }
                        }
                        if (c256 != NULL) {
                            u16 words[256];
                            memset(words, 0, sizeof(words));
                            for (u32 r = 0; r < 16U; r++) {
                                u32 off = c256->rowRomOffsets[r];
                                if (off != 0U && (size_t)off + 32U <= romSize) {
                                    for (u32 j = 0; j < 16U; j++) {
                                        words[r * 16U + j] = (u16)(ReadLe16(rom + off + j * 2U) & 0x7FFFU);
                                    }
                                }
                            }
                            if (c256->color0Override != 0U) {
                                words[0] = (u16)(c256->color0Override & 0x7FFFU);
                            }
                            pid = FindOrAddExtraColor(ct, (u16)n, TRUE, words);
                        } else {
                            u16 words[256];
                            memset(words, 0, sizeof(words));
                            for (u32 v2i = 0; v2i < a->entryCount; v2i++) {
                                const RomVariant *v2 = &a->variants[v2i];
                                for (u32 s2 = 0; s2 < v2->cmdCount; s2++) {
                                    const RomCmd *c2 = &v2->cmds[s2];
                                    if (c2->op == CMD_PALETTE && (((u32)c2->a1 & 0xFFFFU) == 16U)) {
                                        u32 cid = (u32)c2->a0 & 0xFFFFU;
                                        u32 at = ((u32)c2->a1 >> 16) & 0xFFFFU;
                                        if (cid < PALETTE_COUNT && at + 16U <= 256U) {
                                            for (u32 j = 0; j < 16U; j++) {
                                                words[at + j] = (u16)(ct->palettes[cid][j] & 0x7FFFU);
                                            }
                                        }
                                    }
                                }
                            }
                            pid = FindOrAddExtraColor(ct, (u16)n, FALSE, words);
                        }
                        if (pid < 0) {
                            return FALSE;
                        }
                    }

                    if (pid < 0) {
                        /* Fallback 3: first palette in palState or 0 (sprites.py:208). */
                        pid = PalState_FirstPid(&palState);
                    }

                    v->visitColorKey[k] = pid;
                }
            }
        }
    }
    return TRUE;
}

/* ---------- Phase 2: Color list naming, underwater tables & .pal emission ---------- */

static int CompareExtraIdx(const void *a, const void *b, void *user)
{
    const ExtraColor *extras = (const ExtraColor *)user;
    u32 ia = *(const u32 *)a;
    u32 ib = *(const u32 *)b;
    return strcmp(extras[ia].sortKey, extras[ib].sortKey);
}

static void SortExtraIndices(u32 *indices, u32 count, const ExtraColor *extras)
{
    for (u32 i = 1; i < count; i++) {
        u32 key = indices[i];
        u32 j = i;
        while (j > 0 && CompareExtraIdx(&indices[j - 1], &key, (void *)(uintptr_t)extras) > 0) {
            indices[j] = indices[j - 1];
            j--;
        }
        indices[j] = key;
    }
}

static int CompareUnderwaterPair(const void *a, const void *b)
{
    const UnderwaterPair *pa = (const UnderwaterPair *)a;
    const UnderwaterPair *pb = (const UnderwaterPair *)b;
    return strcmp(pa->fromName, pb->fromName);
}

static bool32 AppendPalJob(PalWriteJob **jobs, u32 *count, u32 *cap, const char *relPath, const u16 *colors, u32 colorCount)
{
    if (*count == *cap) {
        u32 newCap = (*cap == 0) ? 1024U : (*cap * 2U);
        PalWriteJob *grown = (PalWriteJob *)realloc(*jobs, newCap * sizeof(PalWriteJob));
        if (grown == NULL) {
            return FALSE;
        }
        *jobs = grown;
        *cap = newCap;
    }
    PalWriteJob *j = &(*jobs)[(*count)++];
    snprintf(j->relPath, sizeof(j->relPath), "%s", relPath);
    j->colorCount = (colorCount <= 256U) ? colorCount : 256U;
    memcpy(j->colors, colors, j->colorCount * sizeof(u16));
    return TRUE;
}

typedef struct {
    const char *vanillaDir;
    const PalWriteJob *jobs;
    u8 *jobOk;
} PalBatchCtx;

static void WritePalJobWorker(u32 idx, void *user)
{
    PalBatchCtx *ctx = (PalBatchCtx *)user;
    const PalWriteJob *j = &ctx->jobs[idx];
    char palPath[1536];
    snprintf(palPath, sizeof(palPath), "%s/colors/%s.pal", ctx->vanillaDir, j->relPath);
    ctx->jobOk[idx] = CExtractorPalettes_WriteJascPal(palPath, j->colors, j->colorCount, TRUE) ? TRUE : FALSE;
}

static bool32 BuildAndWriteColors(const AnimMeta *anims, ColorTable *ct, const char *vanillaDir)
{
    /* 1. Hand-named character underwater palettes 464..483 (sprites.py:59-61). */
    for (u32 ci = 0; ci < 5U; ci++) {
        for (u32 z = 0; z < 4U; z++) {
            u32 pid = 464U + 4U * ci + z;
            char base[NAME_BUF_LEN];
            snprintf(base, sizeof(base), "%s/underwater/%s", kHandWaterChars[ci], kWaterZones[z]);
            if (!ClaimName(ct, base, ct->numbered[pid], sizeof(ct->numbered[pid]))) {
                return FALSE;
            }
        }
    }

    /* 2. Each character's most-used palette is "<ch>/normal" (sprites.py:472-481). */
    for (u32 ci = 0; ci < 5U; ci++) {
        char prefix[32];
        snprintf(prefix, sizeof(prefix), "%s/", kCharacters[ci]);
        u32 bestPid = PALETTE_COUNT;
        u32 bestCount = 0;
        for (u32 oi = 0; oi < ct->pidOrderCount; oi++) {
            u32 pid = ct->pidOrder[oi];
            u32 sum = 0;
            for (u32 n = 0; n < NUM_ANIMATIONS; n++) {
                if (ct->userCounts[pid][n] > 0 && StartsWith(anims[n].pathName, prefix)) {
                    sum += ct->userCounts[pid][n];
                }
            }
            if (sum > bestCount) {
                bestCount = sum;
                bestPid = pid;
            }
        }
        if (bestPid < PALETTE_COUNT && ct->numbered[bestPid][0] == '\0') {
            char base[NAME_BUF_LEN];
            snprintf(base, sizeof(base), "%s/normal", kCharacters[ci]);
            if (!ClaimName(ct, base, ct->numbered[bestPid], sizeof(ct->numbered[bestPid]))) {
                return FALSE;
            }
        }
    }

    /* 3. Water zone 256-color palettes (sprites.py:482-485). */
    for (u32 zi = 0; zi < WATER_ZONE_COUNT; zi++) {
        u16 wAnim = kWaterAnims[zi];
        for (u32 oi = 0; oi < ct->pidOrderCount; oi++) {
            u32 pid = ct->pidOrder[oi];
            if (ct->userCounts[pid][wAnim] > 0 && ct->numbered[pid][0] == '\0') {
                char base[NAME_BUF_LEN];
                snprintf(base, sizeof(base), "water/%s", kWaterZones[zi]);
                if (!ClaimName(ct, base, ct->numbered[pid], sizeof(ct->numbered[pid]))) {
                    return FALSE;
                }
            }
        }
    }

    /* 4. Remaining used palettes in ascending pid order (sprites.py:486-492). */
    for (u32 pid = 0; pid < PALETTE_COUNT; pid++) {
        if (!ct->pidHasUser[pid] || ct->numbered[pid][0] != '\0') {
            continue;
        }
        u32 firstDrawn = NUM_ANIMATIONS;
        u32 firstAny = NUM_ANIMATIONS;
        for (u32 n = 0; n < NUM_ANIMATIONS; n++) {
            if (ct->userCounts[pid][n] > 0) {
                if (firstAny == NUM_ANIMATIONS) {
                    firstAny = n;
                }
                if (firstDrawn == NUM_ANIMATIONS && !StartsWith(anims[n].pathName, "palette_")) {
                    firstDrawn = n;
                }
            }
        }
        u32 first = (firstDrawn < NUM_ANIMATIONS) ? firstDrawn : firstAny;
        char base[NAME_BUF_LEN];
        if (first < NUM_ANIMATIONS && !StartsWith(anims[first].pathName, "unnamed/")) {
            snprintf(base, sizeof(base), "%s", anims[first].pathName);
        } else {
            snprintf(base, sizeof(base), "unnamed/%03u", (unsigned)pid);
        }
        if (!ClaimName(ct, base, ct->numbered[pid], sizeof(ct->numbered[pid]))) {
            return FALSE;
        }
    }

    /* 5. Clear unused tail slots of 256-color blocks & name remaining unused palettes (sprites.py:493-501). */
    for (u32 pid = 0; pid < PALETTE_COUNT; pid++) {
        if (!ct->bigPal[pid]) {
            continue;
        }
        for (u32 k = 1U; k < 16U && pid + k < PALETTE_COUNT; k++) {
            if (ct->numbered[pid + k][0] != '\0' && !ct->pidHasUser[pid + k]) {
                ct->numbered[pid + k][0] = '\0';
            }
        }
    }
    for (u32 pid = 0; pid < PALETTE_COUNT; pid++) {
        if (ct->numbered[pid][0] != '\0') {
            continue;
        }
        bool32 inBigTail = FALSE;
        for (u32 b = 0; b < PALETTE_COUNT; b++) {
            if (ct->bigPal[b] && pid > b && pid < b + 16U) {
                inBigTail = TRUE;
                break;
            }
        }
        if (!inBigTail) {
            char base[NAME_BUF_LEN];
            snprintf(base, sizeof(base), "unused/%03u", (unsigned)pid);
            if (!ClaimName(ct, base, ct->numbered[pid], sizeof(ct->numbered[pid]))) {
                return FALSE;
            }
        }
    }

    /* 6. Name extra 256-color lists in sorted key order (sprites.py:228-229). */
    if (ct->extraCount > 0) {
        u32 *order = (u32 *)malloc(ct->extraCount * sizeof(u32));
        if (order == NULL) {
            return FALSE;
        }
        for (u32 i = 0; i < ct->extraCount; i++) {
            order[i] = i;
        }
        SortExtraIndices(order, ct->extraCount, ct->extras);
        for (u32 i = 0; i < ct->extraCount; i++) {
            ExtraColor *e = &ct->extras[order[i]];
            if (!ClaimName(ct, anims[e->animId].pathName, e->listName, sizeof(e->listName))) {
                free(order);
                return FALSE;
            }
        }
        free(order);
    }

    /* 7. Build list of all .pal files to write. */
    PalWriteJob *jobs = NULL;
    u32 jobCount = 0;
    u32 jobCap = 0;

    for (u32 pid = 0; pid < PALETTE_COUNT; pid++) {
        if (ct->numbered[pid][0] == '\0') {
            continue;
        }
        u16 words[256];
        u32 count = ColorsOfKey(ct, (s32)pid, words);
        if (!AppendPalJob(&jobs, &jobCount, &jobCap, ct->numbered[pid], words, count)) {
            free(jobs);
            return FALSE;
        }
    }
    for (u32 i = 0; i < ct->extraCount; i++) {
        if (!AppendPalJob(&jobs, &jobCount, &jobCap, ct->extras[i].listName, ct->extras[i].colors, 256U)) {
            free(jobs);
            return FALSE;
        }
    }

    /* State-named list: hud/warning (copy of "spring", sprites.py:249-252). */
    bool32 hasHudWarning = FALSE;
    for (u32 pid = 0; pid < PALETTE_COUNT; pid++) {
        if (strcmp(ct->numbered[pid], "spring") == 0) {
            u16 words[256];
            u32 count = ColorsOfKey(ct, (s32)pid, words);
            if (!AppendPalJob(&jobs, &jobCount, &jobCap, "hud/warning", words, count)) {
                free(jobs);
                return FALSE;
            }
            hasHudWarning = TRUE;
            break;
        }
    }

    /* 8. Underwater zone mappings and underwater .pal files (sprites.py:504-547). */
    u32 waterPid[WATER_ZONE_COUNT];
    for (u32 zi = 0; zi < WATER_ZONE_COUNT; zi++) {
        waterPid[zi] = PALETTE_COUNT;
        const AnimMeta *wa = &anims[kWaterAnims[zi]];
        if (!wa->empty && wa->sameAs < 0) {
            for (u32 vi = 0; vi < wa->entryCount; vi++) {
                const RomVariant *v = &wa->variants[vi];
                for (u32 si = 0; si < v->cmdCount; si++) {
                    const RomCmd *c = &v->cmds[si];
                    if (c->op == CMD_PALETTE && (((u32)c->a1 & 0xFFFFU) == 256U)) {
                        waterPid[zi] = (u32)c->a0 & 0xFFFFU;
                    }
                }
            }
        }
    }

    for (u32 cz = 0; cz < SPRITE_CENSUS_WATER_ZONE_COUNT; cz++) {
        /* Base rows from single-row 16-color palette steps, overridden by census rows. */
        s8 pidRow[PALETTE_COUNT];
        for (u32 pid = 0; pid < PALETTE_COUNT; pid++) {
            pidRow[pid] = -1;
            u16 mask = ct->stepRowMask[pid];
            if (mask != 0 && (mask & (mask - 1U)) == 0) {
                for (u32 r = 0; r < 16U; r++) {
                    if (mask & (1U << r)) {
                        pidRow[pid] = (s8)r;
                        break;
                    }
                }
            }
        }
        const SpriteCensusZoneRows *zr = &kSpriteCensusZoneRows[cz];
        for (u32 ri = 0; ri < zr->count; ri++) {
            if (zr->rows[ri].pid < PALETTE_COUNT) {
                pidRow[zr->rows[ri].pid] = (s8)zr->rows[ri].row;
            }
        }

        u32 zoneIndices[2];
        u32 zoneLen = 1U;
        zoneIndices[0] = cz;
        if (cz == 3U) {
            zoneIndices[1] = 4U; /* cyber_track_act9 */
            zoneLen = 2U;
        }

        for (u32 zj = 0; zj < zoneLen; zj++) {
            u32 zi = zoneIndices[zj];
            u32 basePid = waterPid[zi];
            if (basePid >= PALETTE_COUNT) {
                continue;
            }
            UnderwaterZoneMap *zm = &ct->uwZones[zi];
            for (u32 pid = 0; pid < PALETTE_COUNT; pid++) {
                s8 row = pidRow[pid];
                const char *lname = ct->numbered[pid];
                if (lname[0] == '\0' || row < 3 || row == 8 || basePid + (u32)row >= PALETTE_COUNT) {
                    continue;
                }
                u16 words[16];
                for (u32 c = 0; c < 16U; c++) {
                    words[c] = (u16)(ct->palettes[basePid + (u32)row][c] & 0x7FFFU);
                }
                if (row == 15) {
                    for (u32 c = 9U; c < 15U; c++) {
                        words[c] = (u16)(ct->palettes[pid][c] & 0x7FFFU);
                    }
                }
                bool32 identical = TRUE;
                for (u32 c = 0; c < 16U; c++) {
                    if (words[c] != (u16)(ct->palettes[pid][c] & 0x7FFFU)) {
                        identical = FALSE;
                        break;
                    }
                }
                if (identical) {
                    continue;
                }

                char uname[NAME_BUF_LEN];
                snprintf(uname, sizeof(uname), "%s/underwater/%s", lname, kWaterZones[zi]);
                if (!AppendPalJob(&jobs, &jobCount, &jobCap, uname, words, 16U)) {
                    free(jobs);
                    return FALSE;
                }
                if (zm->count == zm->cap) {
                    u32 newCap = (zm->cap == 0) ? 256U : (zm->cap * 2U);
                    UnderwaterPair *grown = (UnderwaterPair *)realloc(zm->pairs, newCap * sizeof(UnderwaterPair));
                    if (grown == NULL) {
                        free(jobs);
                        return FALSE;
                    }
                    zm->pairs = grown;
                    zm->cap = newCap;
                }
                snprintf(zm->pairs[zm->count].fromName, NAME_BUF_LEN, "%s", lname);
                snprintf(zm->pairs[zm->count].toName, NAME_BUF_LEN, "%s", uname);
                zm->count++;
            }
            if (zm->count > 1U) {
                qsort(zm->pairs, zm->count, sizeof(UnderwaterPair), CompareUnderwaterPair);
            }
        }
    }

    /* Pre-create colors/ and all parent dirs on the main thread, then write .pal files in parallel. */
    {
        char colorsDir[1536];
        snprintf(colorsDir, sizeof(colorsDir), "%s/colors", vanillaDir);
        Platform_EnsureDir(colorsDir);
        for (u32 i = 0; i < jobCount; i++) {
            char palPath[1536];
            snprintf(palPath, sizeof(palPath), "%s/colors/%s.pal", vanillaDir, jobs[i].relPath);
            EnsureParentDir(palPath);
        }
    }

    u8 *jobOk = (u8 *)calloc(jobCount > 0 ? jobCount : 1U, 1);
    if (jobOk == NULL) {
        free(jobs);
        return FALSE;
    }
    PalBatchCtx pctx;
    pctx.vanillaDir = vanillaDir;
    pctx.jobs = jobs;
    pctx.jobOk = jobOk;
    Platform_RunParallel(jobCount, WritePalJobWorker, &pctx);

    bool32 ok = TRUE;
    for (u32 i = 0; i < jobCount; i++) {
        if (!jobOk[i]) {
            ok = FALSE;
            break;
        }
    }
    free(jobOk);

    /* 9. Write colors/underwater.json (sorted zone keys matching sprites.py:546). */
    if (ok) {
        static const u32 kSortedZones[WATER_ZONE_COUNT] = { 3U, 4U, 0U, 1U, 2U };
        char uwPath[1536];
        snprintf(uwPath, sizeof(uwPath), "%s/colors/underwater.json", vanillaDir);
        FILE *ufp = fopen(uwPath, "wb");
        if (ufp == NULL) {
            ok = FALSE;
        } else {
            fprintf(ufp, "{\n");
            for (u32 zi = 0; zi < WATER_ZONE_COUNT; zi++) {
                u32 z = kSortedZones[zi];
                const UnderwaterZoneMap *zm = &ct->uwZones[z];
                fprintf(ufp, " \"%s\": {\n", kWaterZones[z]);
                for (u32 k = 0; k < zm->count; k++) {
                    fprintf(ufp, "  \"%s\": \"%s\"%s\n", zm->pairs[k].fromName, zm->pairs[k].toName,
                            (k + 1U < zm->count) ? "," : "");
                }
                fprintf(ufp, " }%s\n", (zi + 1U < WATER_ZONE_COUNT) ? "," : "");
            }
            fprintf(ufp, "}\n");
            if (ferror(ufp) != 0) {
                ok = FALSE;
            }
            if (fclose(ufp) != 0) {
                ok = FALSE;
            }
        }
    }

    /* 10. Write colors/index.json (sprites.py:255). */
    if (ok) {
        u32 totalListCap = PALETTE_COUNT + ct->extraCount + (hasHudWarning ? 1U : 0U);
        for (u32 z = 0; z < WATER_ZONE_COUNT; z++) {
            totalListCap += ct->uwZones[z].count;
        }
        const char **allLists = (const char **)malloc((totalListCap > 0 ? totalListCap : 1U) * sizeof(const char *));
        if (allLists == NULL) {
            ok = FALSE;
        } else {
            u32 listCount = 0;
            for (u32 pid = 0; pid < PALETTE_COUNT; pid++) {
                if (ct->numbered[pid][0] != '\0') {
                    allLists[listCount++] = ct->numbered[pid];
                }
            }
            for (u32 i = 0; i < ct->extraCount; i++) {
                allLists[listCount++] = ct->extras[i].listName;
            }
            if (hasHudWarning) {
                allLists[listCount++] = "hud/warning";
            }
            for (u32 z = 0; z < WATER_ZONE_COUNT; z++) {
                for (u32 k = 0; k < ct->uwZones[z].count; k++) {
                    allLists[listCount++] = ct->uwZones[z].pairs[k].toName;
                }
            }
            qsort(allLists, listCount, sizeof(const char *), CompareStrPtr);
            /* Deduplicate sorted list names. */
            u32 uniqCount = 0;
            for (u32 i = 0; i < listCount; i++) {
                if (uniqCount == 0 || strcmp(allLists[i], allLists[uniqCount - 1U]) != 0) {
                    allLists[uniqCount++] = allLists[i];
                }
            }

            char cIdxPath[1536];
            snprintf(cIdxPath, sizeof(cIdxPath), "%s/colors/index.json", vanillaDir);
            FILE *cfp = fopen(cIdxPath, "wb");
            if (cfp == NULL) {
                ok = FALSE;
            } else {
                fprintf(cfp, "{\n\"palettes\": [\n");
                for (u32 pid = 0; pid < PALETTE_COUNT; pid++) {
                    if (ct->numbered[pid][0] != '\0') {
                        fprintf(cfp, "\"%s\"%s\n", ct->numbered[pid], (pid + 1U < PALETTE_COUNT) ? "," : "");
                    } else {
                        fprintf(cfp, "null%s\n", (pid + 1U < PALETTE_COUNT) ? "," : "");
                    }
                }
                fprintf(cfp, "],\n\"lists\": [\n");
                for (u32 i = 0; i < uniqCount; i++) {
                    fprintf(cfp, "\"%s\"%s\n", allLists[i], (i + 1U < uniqCount) ? "," : "");
                }
                fprintf(cfp, "]\n}\n");
                if (ferror(cfp) != 0) {
                    ok = FALSE;
                }
                if (fclose(cfp) != 0) {
                    ok = FALSE;
                }
            }
            free(allLists);
        }
    }

    free(jobs);
    return ok;
}

/* ---------- Phase 3: Per-animation pose composition & Lua generation ---------- */

typedef struct {
    s32 frameIdx;
    u32 tileIdx;
    u32 tileCount;
    bool8 tiles8;
    u32 picIdx;
} PoseCacheEntry;

typedef struct {
    ComposedPose pose;
    s32 ownColorKey;
} AnimPic;

typedef struct {
    u8 slot;
    bool8 isNone;
    s8 l;
    s8 t;
    s8 r;
    s8 b;
} PendingHitbox;

typedef struct {
    const u8 *rom;
    size_t romSize;
    const char *vanillaDir;
    AnimMeta *anims;
    const ColorTable *ct;
    u8 jobOk[NUM_ANIMATIONS];
} SpriteExtractCtx;

static u32 ComputeRecoloredLists(const AnimMeta *anims, const ColorTable *ct, u32 animId, u32 row, const char **outNames, u32 maxOut)
{
    const char *nm = anims[animId].pathName;
    if (!StartsWith(nm, "palette_")) {
        return 0;
    }
    const char *rest = nm + 8;
    const char *u1 = strchr(rest, '_');
    char prefix[NAME_BUF_LEN];
    if (u1 == NULL) {
        snprintf(prefix, sizeof(prefix), "%s_", rest);
    } else if ((size_t)(u1 - rest) == 4U && strncmp(rest, "boss", 4U) == 0) {
        const char *u2 = strchr(u1 + 1, '_');
        size_t len = (u2 != NULL) ? (size_t)(u2 - rest) : strlen(rest);
        if (len + 2U >= sizeof(prefix)) {
            len = sizeof(prefix) - 2U;
        }
        memcpy(prefix, rest, len);
        prefix[len] = '_';
        prefix[len + 1U] = '\0';
    } else {
        size_t len = (size_t)(u1 - rest);
        if (len + 2U >= sizeof(prefix)) {
            len = sizeof(prefix) - 2U;
        }
        memcpy(prefix, rest, len);
        prefix[len] = '_';
        prefix[len + 1U] = '\0';
    }

    u32 count = 0;
    for (u32 m = 0; m < NUM_ANIMATIONS; m++) {
        if (m == animId || anims[m].empty || anims[m].sameAs >= 0 || !StartsWith(anims[m].pathName, prefix)) {
            continue;
        }
        for (u32 vi = 0; vi < anims[m].entryCount; vi++) {
            const RomVariant *v = &anims[m].variants[vi];
            for (u32 si = 0; si < v->cmdCount; si++) {
                const RomCmd *c = &v->cmds[si];
                if (c->op == CMD_PALETTE) {
                    u32 cRow = (((u32)c->a1 >> 16) & 0xFFFFU) / 16U;
                    u32 cid = (u32)c->a0 & 0xFFFFU;
                    if (cRow == row && cid < PALETTE_COUNT && ct->numbered[cid][0] != '\0') {
                        const char *lname = ct->numbered[cid];
                        bool32 dup = FALSE;
                        for (u32 k = 0; k < count; k++) {
                            if (strcmp(outNames[k], lname) == 0) {
                                dup = TRUE;
                                break;
                            }
                        }
                        if (!dup && count < maxOut) {
                            outNames[count++] = lname;
                        }
                    }
                }
            }
        }
    }
    return count;
}

static void PrintBoxVal(FILE *fp, const PendingHitbox *hb)
{
    if (hb->isNone) {
        fprintf(fp, "\"none\"");
    } else {
        fprintf(fp, "{ %d, %d, %d, %d }", (int)hb->l, (int)hb->t, (int)hb->r, (int)hb->b);
    }
}

static void EmitBoxStep(FILE *fp, const PendingHitbox *hb, u32 *stepCount)
{
    if (hb->slot == 0) {
        fprintf(fp, "      { hurtbox = ");
        PrintBoxVal(fp, hb);
        fprintf(fp, " },\n");
    } else if (hb->slot == 1) {
        fprintf(fp, "      { attack = ");
        PrintBoxVal(fp, hb);
        fprintf(fp, " },\n");
    } else {
        fprintf(fp, "      { hitboxes = { [\"%u\"] = ", (unsigned)hb->slot);
        PrintBoxVal(fp, hb);
        fprintf(fp, " } },\n");
    }
    (*stepCount)++;
}

typedef struct {
    FILE *fp;
    const SpriteExtractCtx *ctx;
    const RomVariant *v;
    const s32 *visitPic;
    const AnimPic *pics;
    bool32 hasAnimOrigin;
    s32 animOriginX;
    s32 animOriginY;
    bool32 recolour;
    bool32 changesColors;
    u32 stepCount;
    u32 showCount;
} VariantEmitState;

static void EmitVisitRange(VariantEmitState *es, u32 kStart, u32 kEnd)
{
    PendingHitbox pending[64];
    u32 pendingCount = 0;

    for (u32 k = kStart; k < kEnd; k++) {
        const RomCmd *c = &es->v->cmds[es->v->visitSi[k]];

        if (c->op == CMD_PALETTE) {
            if (es->recolour) {
                const char *lname = ColorKeyName(es->ctx->ct, (s32)((u32)c->a0 & 0xFFFFU));
                if (lname != NULL) {
                    char dot[NAME_BUF_LEN];
                    PathToDot(lname, dot, sizeof(dot));
                    fprintf(es->fp, "      { colors = \"%s\" },\n", dot);
                    es->stepCount++;
                }
            }
            continue;
        }
        if (c->op == CMD_TILES) {
            continue;
        }
        if (c->op == CMD_HITBOX) {
            if (pendingCount < ARRAY_COUNT(pending)) {
                PendingHitbox hb;
                u32 b = (u32)c->a1;
                hb.slot = (u8)((u32)c->a0 & 0x0FU);
                hb.l = (s8)(b & 0xFFU);
                hb.t = (s8)((b >> 8) & 0xFFU);
                hb.r = (s8)((b >> 16) & 0xFFU);
                hb.b = (s8)((b >> 24) & 0xFFU);
                hb.isNone = (hb.l == hb.r && hb.t == hb.b) ? TRUE : FALSE;
                pending[pendingCount++] = hb;
            }
            continue;
        }
        if (c->op >= 0) {
            int dur = (c->op > 0) ? (int)c->op : 1;
            s32 picIdx = es->visitPic[k];
            bool32 isRealShow = (c->a0 >= 0 && picIdx >= 0);

            if (isRealShow && es->changesColors) {
                const char *lname = ColorKeyName(es->ctx->ct, es->v->visitColorKey[k]);
                if (lname != NULL) {
                    char dot[NAME_BUF_LEN];
                    PathToDot(lname, dot, sizeof(dot));
                    fprintf(es->fp, "      { colors = \"%s\" },\n", dot);
                    es->stepCount++;
                }
            }

            /* Flush any superseded duplicate-slot pending hitboxes before this show. */
            bool8 skip[64];
            memset(skip, 0, sizeof(skip));
            for (u32 i = 0; i < pendingCount; i++) {
                for (u32 j = i + 1U; j < pendingCount; j++) {
                    if (pending[j].slot == pending[i].slot) {
                        EmitBoxStep(es->fp, &pending[i], &es->stepCount);
                        skip[i] = TRUE;
                        break;
                    }
                }
            }

            if (isRealShow) {
                const AnimPic *ap = &es->pics[picIdx];
                fprintf(es->fp, "      { show = \"%u.png\", time = %d", (unsigned)(picIdx + 1), dur);
                if (!es->hasAnimOrigin || ap->pose.originX != es->animOriginX || ap->pose.originY != es->animOriginY) {
                    fprintf(es->fp, ", origin = { %d, %d }", (int)ap->pose.originX, (int)ap->pose.originY);
                }
            } else {
                fprintf(es->fp, "      { show = \"none\", time = %d", dur);
            }

            /* Attach remaining pending hitboxes directly onto this show step. */
            bool32 hasNumbered = FALSE;
            for (u32 i = 0; i < pendingCount; i++) {
                if (skip[i]) {
                    continue;
                }
                if (pending[i].slot == 0) {
                    fprintf(es->fp, ", hurtbox = ");
                    PrintBoxVal(es->fp, &pending[i]);
                } else if (pending[i].slot == 1) {
                    fprintf(es->fp, ", attack = ");
                    PrintBoxVal(es->fp, &pending[i]);
                } else {
                    hasNumbered = TRUE;
                }
            }
            if (hasNumbered) {
                bool32 first = TRUE;
                fprintf(es->fp, ", hitboxes = { ");
                for (u32 i = 0; i < pendingCount; i++) {
                    if (skip[i] || pending[i].slot < 2) {
                        continue;
                    }
                    if (!first) {
                        fprintf(es->fp, ", ");
                    }
                    fprintf(es->fp, "[\"%u\"] = ", (unsigned)pending[i].slot);
                    PrintBoxVal(es->fp, &pending[i]);
                    first = FALSE;
                }
                fprintf(es->fp, " }");
            }
            fprintf(es->fp, " },\n");
            pendingCount = 0;
            es->stepCount++;
            es->showCount++;
            continue;
        }

        /* Non-show step: flush any pending hitboxes first. */
        for (u32 i = 0; i < pendingCount; i++) {
            EmitBoxStep(es->fp, &pending[i], &es->stepCount);
        }
        pendingCount = 0;

        if (c->op == CMD_JUMP_BACK) {
            continue; /* emitted by caller */
        } else if (c->op == CMD_END) {
            if (es->showCount == 0) {
                /* Defensive synthesis for palette-only variants with 0 show steps ending with end. */
                fprintf(es->fp, "      { show = \"none\", time = 1 },\n");
                es->stepCount++;
                es->showCount++;
            }
            fprintf(es->fp, "      { [\"end\"] = true },\n");
            es->stepCount++;
        } else if (c->op == CMD_SOUND) {
            u16 cue = (u16)((u32)c->a0 & 0xFFFFU);
            const char *cueName = ModAudio_RomIndexCueName(cue);
            if (cueName != NULL && cueName[0] != '\0') {
                fprintf(es->fp, "      { sound = \"%s\" },\n", cueName);
            } else {
                fprintf(es->fp, "      { sound = \"se.%u\" },\n", (unsigned)cue);
            }
            es->stepCount++;
        } else if (c->op == CMD_TRANSLATE) {
            s16 tx = (s16)((u32)c->a0 & 0xFFFFU);
            s16 ty = (s16)(((u32)c->a0 >> 16) & 0xFFFFU);
            fprintf(es->fp, "      { move = { %d, %d } },\n", (int)tx, (int)ty);
            es->stepCount++;
        } else if (c->op == CMD_PRIORITY) {
            fprintf(es->fp, "      { priority = %u },\n", (unsigned)((u32)c->a0 & 3U));
            es->stepCount++;
        } else if (c->op == CMD_OAM_ORDER) {
            fprintf(es->fp, "      { order = %u },\n", (unsigned)((u32)c->a0 & 31U));
            es->stepCount++;
        } else if (c->op == CMD_CHANGE_ANIM) {
            u16 nextAnim = (u16)((u32)c->a0 & 0xFFFFU);
            u16 nextVar = (u16)(((u32)c->a0 >> 16) & 0xFFFFU);
            if (nextAnim < NUM_ANIMATIONS && !es->ctx->anims[nextAnim].empty) {
                fprintf(es->fp, "      { [\"goto\"] = \"%s\", variant = %u },\n", es->ctx->anims[nextAnim].dotName, (unsigned)nextVar);
            } else {
                fprintf(es->fp, "      { [\"end\"] = true },\n");
            }
            es->stepCount++;
        }
    }

    for (u32 i = 0; i < pendingCount; i++) {
        EmitBoxStep(es->fp, &pending[i], &es->stepCount);
    }
}

static void ExtractOneAnimationJob(u32 animId, void *user)
{
    SpriteExtractCtx *ctx = (SpriteExtractCtx *)user;
    AnimMeta *m = &ctx->anims[animId];
    ctx->jobOk[animId] = TRUE;

    if (m->empty) {
        return;
    }

    char luaPath[1536];
    snprintf(luaPath, sizeof(luaPath), "%s/sprites/%s.lua", ctx->vanillaDir, m->pathName);

    if (m->sameAs >= 0) {
        FILE *fp = fopen(luaPath, "wb");
        if (fp == NULL) {
            ctx->jobOk[animId] = FALSE;
            return;
        }
        fprintf(fp, "-- %s.lua: written by c_extractor_sprites\nreturn {\n", m->pathName);
        fprintf(fp, "  name = \"%s\",\n  number = %u,\n  same_as = \"%s\",\n}\n", m->dotName, (unsigned)animId,
                ctx->anims[m->sameAs].dotName);
        if (ferror(fp) != 0 || fclose(fp) != 0) {
            ctx->jobOk[animId] = FALSE;
        }
        return;
    }

    /* Per-variant visit -> picIdx arrays. */
    s32 **visitPics = (s32 **)calloc(m->entryCount > 0 ? m->entryCount : 1U, sizeof(s32 *));
    if (visitPics == NULL) {
        ctx->jobOk[animId] = FALSE;
        return;
    }

    PoseCacheEntry *cache = NULL;
    u32 cacheCount = 0;
    u32 cacheCap = 0;

    AnimPic *pics = NULL;
    u32 picCount = 0;
    u32 picCap = 0;

    AnimPoseRow *poseRows = NULL;
    u32 poseRowCount = 0;
    u32 poseRowCap = 0;

    bool32 ok = TRUE;
    for (u32 vi = 0; vi < m->entryCount && ok; vi++) {
        const RomVariant *v = &m->variants[vi];
        visitPics[vi] = (s32 *)malloc((v->visitCount > 0 ? v->visitCount : 1U) * sizeof(s32));
        if (visitPics[vi] == NULL) {
            ok = FALSE;
            break;
        }
        for (u32 k = 0; k < v->visitCount; k++) {
            visitPics[vi][k] = -1;
        }

        u32 tileIdx = 0;
        u32 tileCount = 0;
        bool32 tiles8 = FALSE;
        bool32 hasTiles = FALSE;

        for (u32 k = 0; k < v->visitCount; k++) {
            const RomCmd *c = &v->cmds[v->visitSi[k]];
            if (c->op == CMD_TILES) {
                tiles8 = (((u32)c->a0 & 0x80000000U) != 0);
                tileIdx = (u32)c->a0 & 0x7FFFFFFFU;
                tileCount = (u32)c->a1;
                hasTiles = TRUE;
            } else if (c->op >= 0 && c->a0 >= 0 && (u32)c->a0 < m->frameCount && hasTiles) {
                s32 frameIdx = c->a0;
                s32 foundPic = -1;
                for (u32 ci = 0; ci < cacheCount; ci++) {
                    if (cache[ci].frameIdx == frameIdx && cache[ci].tileIdx == tileIdx && cache[ci].tileCount == tileCount
                        && cache[ci].tiles8 == (tiles8 ? TRUE : FALSE)) {
                        foundPic = (s32)cache[ci].picIdx;
                        break;
                    }
                }

                if (foundPic < 0) {
                    ComposedPose pose;
                    if (!ComposePose(ctx->rom, ctx->romSize, &m->frames[frameIdx], m->oams, m->oamCount, tileIdx, tileCount, tiles8,
                                     &pose)) {
                        ok = FALSE;
                        break;
                    }

                    /* Deduplicate identical composed poses by (w, h, origin, bpp8, pixels) (sprites.py:213-219). */
                    for (u32 pi = 0; pi < picCount; pi++) {
                        const ComposedPose *ep = &pics[pi].pose;
                        if (ep->w == pose.w && ep->h == pose.h && ep->originX == pose.originX && ep->originY == pose.originY
                            && ep->bpp8 == pose.bpp8 && memcmp(ep->pixels, pose.pixels, (size_t)pose.w * (size_t)pose.h) == 0) {
                            foundPic = (s32)pi;
                            break;
                        }
                    }

                    if (foundPic >= 0) {
                        free(pose.pixels);
                    } else {
                        if (picCount == picCap) {
                            u32 newCap = (picCap == 0) ? 16U : (picCap * 2U);
                            AnimPic *grown = (AnimPic *)realloc(pics, newCap * sizeof(AnimPic));
                            if (grown == NULL) {
                                free(pose.pixels);
                                ok = FALSE;
                                break;
                            }
                            pics = grown;
                            picCap = newCap;
                        }
                        foundPic = (s32)picCount;
                        pics[picCount].pose = pose;
                        pics[picCount].ownColorKey = v->visitColorKey[k];

                        if (v->visitRow[k] != 0) {
                            if (poseRowCount == poseRowCap) {
                                u32 newCap = (poseRowCap == 0) ? 16U : (poseRowCap * 2U);
                                AnimPoseRow *grown = (AnimPoseRow *)realloc(poseRows, newCap * sizeof(AnimPoseRow));
                                if (grown == NULL) {
                                    ok = FALSE;
                                    break;
                                }
                                poseRows = grown;
                                poseRowCap = newCap;
                            }
                            poseRows[poseRowCount].picIdx = picCount;
                            poseRows[poseRowCount].row = v->visitRow[k];
                            poseRowCount++;
                        }
                        picCount++;
                    }

                    if (cacheCount == cacheCap) {
                        u32 newCap = (cacheCap == 0) ? 16U : (cacheCap * 2U);
                        PoseCacheEntry *grown = (PoseCacheEntry *)realloc(cache, newCap * sizeof(PoseCacheEntry));
                        if (grown == NULL) {
                            ok = FALSE;
                            break;
                        }
                        cache = grown;
                        cacheCap = newCap;
                    }
                    cache[cacheCount].frameIdx = frameIdx;
                    cache[cacheCount].tileIdx = tileIdx;
                    cache[cacheCount].tileCount = tileCount;
                    cache[cacheCount].tiles8 = tiles8 ? TRUE : FALSE;
                    cache[cacheCount].picIdx = (u32)foundPic;
                    cacheCount++;
                }

                visitPics[vi][k] = foundPic;
            }
        }
    }

    /* Write PNGs for all unique poses of this animation. */
    if (ok && picCount > 0) {
        char animDir[1536];
        snprintf(animDir, sizeof(animDir), "%s/sprites/%s", ctx->vanillaDir, m->pathName);
        Platform_EnsureDir(animDir);
        for (u32 pi = 0; pi < picCount && ok; pi++) {
            u16 palWords[256];
            u32 palColors = ColorsOfKey(ctx->ct, pics[pi].ownColorKey, palWords);
            char pngPath[1536];
            snprintf(pngPath, sizeof(pngPath), "%s/sprites/%s/%u.png", ctx->vanillaDir, m->pathName, (unsigned)(pi + 1U));
            if (!WriteIndexedPng(pngPath, pics[pi].pose.w, pics[pi].pose.h, pics[pi].pose.pixels, palWords, palColors)) {
                ok = FALSE;
            }
        }
    }

    /* Compute top-level colors, row, recolors, origin (sprites.py:272-295). */
    s32 defaultColorKey = -1;
    if (ok && picCount > 0) {
        s32 *keys = (s32 *)malloc(picCount * sizeof(s32));
        u32 *counts = (u32 *)malloc(picCount * sizeof(u32));
        if (keys == NULL || counts == NULL) {
            free(keys);
            free(counts);
            ok = FALSE;
        } else {
            u32 uniq = 0;
            for (u32 pi = 0; pi < picCount; pi++) {
                s32 ck = pics[pi].ownColorKey;
                bool32 found = FALSE;
                for (u32 u = 0; u < uniq; u++) {
                    if (keys[u] == ck) {
                        counts[u]++;
                        found = TRUE;
                        break;
                    }
                }
                if (!found) {
                    keys[uniq] = ck;
                    counts[uniq] = 1U;
                    uniq++;
                }
            }
            u32 bestCount = 0;
            for (u32 u = 0; u < uniq; u++) {
                if (counts[u] > bestCount) {
                    bestCount = counts[u];
                    defaultColorKey = keys[u];
                }
            }
            free(keys);
            free(counts);
        }
    }

    bool32 hasPalStep = FALSE;
    u16 firstPalId = 0;
    u32 firstPalRow = 0;
    for (u32 vi = 0; vi < m->entryCount && !hasPalStep; vi++) {
        const RomVariant *v = &m->variants[vi];
        for (u32 si = 0; si < v->cmdCount; si++) {
            if (v->cmds[si].op == CMD_PALETTE) {
                hasPalStep = TRUE;
                firstPalId = (u16)((u32)v->cmds[si].a0 & 0xFFFFU);
                firstPalRow = (((u32)v->cmds[si].a1 >> 16) & 0xFFFFU) / 16U;
                break;
            }
        }
    }
    bool32 recolour = (picCount == 0 && hasPalStep);

    bool32 hasAnimOrigin = FALSE;
    s32 animOriginX = 0;
    s32 animOriginY = 0;
    if (ok && picCount > 0) {
        s32 *oxs = (s32 *)malloc(picCount * sizeof(s32));
        s32 *oys = (s32 *)malloc(picCount * sizeof(s32));
        u32 *counts = (u32 *)malloc(picCount * sizeof(u32));
        if (oxs == NULL || oys == NULL || counts == NULL) {
            free(oxs);
            free(oys);
            free(counts);
            ok = FALSE;
        } else {
            u32 uniq = 0;
            for (u32 pi = 0; pi < picCount; pi++) {
                s32 ox = pics[pi].pose.originX;
                s32 oy = pics[pi].pose.originY;
                bool32 found = FALSE;
                for (u32 u = 0; u < uniq; u++) {
                    if (oxs[u] == ox && oys[u] == oy) {
                        counts[u]++;
                        found = TRUE;
                        break;
                    }
                }
                if (!found) {
                    oxs[uniq] = ox;
                    oys[uniq] = oy;
                    counts[uniq] = 1U;
                    uniq++;
                }
            }
            u32 bestCount = 0;
            for (u32 u = 0; u < uniq; u++) {
                if (counts[u] > bestCount) {
                    bestCount = counts[u];
                    animOriginX = oxs[u];
                    animOriginY = oys[u];
                    hasAnimOrigin = TRUE;
                }
            }
            free(oxs);
            free(oys);
            free(counts);
        }
    }

    /* Emit sprites/<name>.lua. */
    if (ok) {
        FILE *fp = fopen(luaPath, "wb");
        if (fp == NULL) {
            ok = FALSE;
        } else {
            fprintf(fp, "-- %s.lua: written by c_extractor_sprites\nreturn {\n", m->pathName);
            fprintf(fp, "  name = \"%s\",\n  number = %u,\n", m->dotName, (unsigned)animId);

            if (recolour) {
                const char *lname = ColorKeyName(ctx->ct, (s32)firstPalId);
                if (lname != NULL) {
                    char dot[NAME_BUF_LEN];
                    PathToDot(lname, dot, sizeof(dot));
                    fprintf(fp, "  colors = \"%s\",\n", dot);
                }
                fprintf(fp, "  row = %u,\n", (unsigned)firstPalRow);
                const char *recolors[64];
                u32 rcCount = ComputeRecoloredLists(ctx->anims, ctx->ct, animId, firstPalRow, recolors, ARRAY_COUNT(recolors));
                if (rcCount > 0) {
                    fprintf(fp, "  recolors = { ");
                    for (u32 r = 0; r < rcCount; r++) {
                        char dot[NAME_BUF_LEN];
                        PathToDot(recolors[r], dot, sizeof(dot));
                        fprintf(fp, "%s\"%s\"", (r > 0) ? ", " : "", dot);
                    }
                    fprintf(fp, " },\n");
                }
            } else if (defaultColorKey >= 0) {
                const char *lname = ColorKeyName(ctx->ct, defaultColorKey);
                if (lname != NULL) {
                    char dot[NAME_BUF_LEN];
                    PathToDot(lname, dot, sizeof(dot));
                    fprintf(fp, "  colors = \"%s\",\n", dot);
                }
            }

            if (hasAnimOrigin) {
                fprintf(fp, "  origin = { %d, %d },\n", (int)animOriginX, (int)animOriginY);
            }

            fprintf(fp, "  variants = {\n");
            for (u32 vi = 0; vi < m->entryCount; vi++) {
                const RomVariant *v = &m->variants[vi];
                const s32 *vp = visitPics[vi];

                /* changes_colors = any(pid != pics[num][1] or pid != default_pid for num, pid in shows.values()) */
                bool32 changesColors = FALSE;
                for (u32 k = 0; k < v->visitCount; k++) {
                    if (vp[k] >= 0) {
                        s32 ck = v->visitColorKey[k];
                        if (ck != pics[vp[k]].ownColorKey || ck != defaultColorKey) {
                            changesColors = TRUE;
                            break;
                        }
                    }
                }

                /* Locate loop visits for 2-pass unrolling (sprites.py:622-639). */
                u32 loopPos[4];
                u32 loopCount = 0;
                for (u32 k = 0; k < v->visitCount && loopCount < 4U; k++) {
                    if (v->cmds[v->visitSi[k]].op == CMD_JUMP_BACK) {
                        loopPos[loopCount++] = k;
                    }
                }

                VariantEmitState es;
                memset(&es, 0, sizeof(es));
                es.fp = fp;
                es.ctx = ctx;
                es.v = v;
                es.visitPic = vp;
                es.pics = pics;
                es.hasAnimOrigin = hasAnimOrigin;
                es.animOriginX = animOriginX;
                es.animOriginY = animOriginY;
                es.recolour = recolour;
                es.changesColors = changesColors;

                fprintf(fp, "    {\n");
                if (loopCount == 0) {
                    EmitVisitRange(&es, 0, v->visitCount);
                } else {
                    u32 firstLoop = loopPos[0];
                    u32 firstLoopSi = v->visitSi[firstLoop];
                    u32 targetSi = (u32)v->cmds[firstLoopSi].a0;
                    u32 start = firstLoop;
                    if (targetSi < firstLoopSi) {
                        for (u32 k = 0; k < firstLoop; k++) {
                            if (v->visitSi[k] >= targetSi) {
                                start = k;
                                break;
                            }
                        }
                    }
                    u32 secondStart = firstLoop + 1U;
                    u32 secondEnd = (loopCount > 1U) ? loopPos[1] : v->visitCount;
                    u32 bodyLen = firstLoop - start;
                    u32 secondLen = (secondEnd >= secondStart) ? (secondEnd - secondStart) : 0U;

                    bool32 same = (secondLen == bodyLen);
                    for (u32 j = 0; same && j < bodyLen; j++) {
                        u32 ka = start + j;
                        u32 kb = secondStart + j;
                        if (vp[ka] != vp[kb] || (vp[ka] >= 0 && v->visitColorKey[ka] != v->visitColorKey[kb])) {
                            same = FALSE;
                        }
                    }

                    EmitVisitRange(&es, 0, start);
                    u32 at = es.stepCount;
                    EmitVisitRange(&es, start, firstLoop);
                    if (!same) {
                        at = es.stepCount;
                        EmitVisitRange(&es, secondStart, secondEnd);
                    }
                    fprintf(fp, "      { loop = %u },\n", (unsigned)at);
                }
                fprintf(fp, "    },\n");
            }
            fprintf(fp, "  },\n}\n");
            if (ferror(fp) != 0) {
                ok = FALSE;
            }
            if (fclose(fp) != 0) {
                ok = FALSE;
            }
        }
    }

    if (ok) {
        m->poseRows = poseRows;
        m->poseRowCount = poseRowCount;
    } else {
        free(poseRows);
    }

    for (u32 pi = 0; pi < picCount; pi++) {
        free(pics[pi].pose.pixels);
    }
    free(pics);
    free(cache);
    for (u32 vi = 0; vi < m->entryCount; vi++) {
        free(visitPics[vi]);
    }
    free(visitPics);
    ctx->jobOk[animId] = ok ? TRUE : FALSE;
}

/* ---------- Phase 4: sprites/rows.json writer ---------- */

typedef struct {
    char key[NAME_BUF_LEN + 24U];
    u8 row;
} PoseRowItem;

static int ComparePoseRowItem(const void *a, const void *b)
{
    const PoseRowItem *pa = (const PoseRowItem *)a;
    const PoseRowItem *pb = (const PoseRowItem *)b;
    return strcmp(pa->key, pb->key);
}

typedef struct {
    u32 animId;
    const char *pathName;
} WriteAnimItem;

static int CompareWriteAnimItem(const void *a, const void *b)
{
    const WriteAnimItem *wa = (const WriteAnimItem *)a;
    const WriteAnimItem *wb = (const WriteAnimItem *)b;
    return strcmp(wa->pathName, wb->pathName);
}

typedef struct {
    u32 vi;
    char key[16];
} WriteVarItem;

static int CompareWriteVarItem(const void *a, const void *b)
{
    const WriteVarItem *va = (const WriteVarItem *)a;
    const WriteVarItem *vb = (const WriteVarItem *)b;
    return strcmp(va->key, vb->key);
}

static bool32 VariantHasPaletteWrite(const RomVariant *v, const ColorTable *ct)
{
    for (u32 si = 0; si < v->cmdCount; si++) {
        if (v->cmds[si].op == CMD_PALETTE) {
            u32 pid = (u32)v->cmds[si].a0 & 0xFFFFU;
            if (pid < PALETTE_COUNT && ct->numbered[pid][0] != '\0') {
                return TRUE;
            }
        }
    }
    return FALSE;
}

static bool32 WriteSpritesRowsJson(const AnimMeta *anims, const ColorTable *ct, const char *vanillaDir)
{
    u32 totalPoseRows = 0;
    for (u32 n = 0; n < NUM_ANIMATIONS; n++) {
        if (!anims[n].empty && anims[n].sameAs < 0) {
            totalPoseRows += anims[n].poseRowCount;
        }
    }

    PoseRowItem *poses = (PoseRowItem *)malloc((totalPoseRows > 0 ? totalPoseRows : 1U) * sizeof(PoseRowItem));
    WriteAnimItem *writeAnims = (WriteAnimItem *)malloc(NUM_ANIMATIONS * sizeof(WriteAnimItem));
    if (poses == NULL || writeAnims == NULL) {
        free(poses);
        free(writeAnims);
        return FALSE;
    }

    u32 poseCount = 0;
    u32 writeAnimCount = 0;
    for (u32 n = 0; n < NUM_ANIMATIONS; n++) {
        if (anims[n].empty || anims[n].sameAs >= 0) {
            continue;
        }
        for (u32 i = 0; i < anims[n].poseRowCount; i++) {
            snprintf(poses[poseCount].key, sizeof(poses[poseCount].key), "%s/%u.png", anims[n].pathName,
                     (unsigned)(anims[n].poseRows[i].picIdx + 1U));
            poses[poseCount].row = anims[n].poseRows[i].row;
            poseCount++;
        }
        bool32 anyWrite = FALSE;
        for (u32 vi = 0; vi < anims[n].entryCount; vi++) {
            if (VariantHasPaletteWrite(&anims[n].variants[vi], ct)) {
                anyWrite = TRUE;
                break;
            }
        }
        if (anyWrite) {
            writeAnims[writeAnimCount].animId = n;
            writeAnims[writeAnimCount].pathName = anims[n].pathName;
            writeAnimCount++;
        }
    }

    qsort(poses, poseCount, sizeof(PoseRowItem), ComparePoseRowItem);
    qsort(writeAnims, writeAnimCount, sizeof(WriteAnimItem), CompareWriteAnimItem);

    char rowsPath[1536];
    snprintf(rowsPath, sizeof(rowsPath), "%s/sprites/rows.json", vanillaDir);
    FILE *fp = fopen(rowsPath, "wb");
    if (fp == NULL) {
        free(poses);
        free(writeAnims);
        return FALSE;
    }

    fprintf(fp, "{\n\"poses\": {\n");
    for (u32 i = 0; i < poseCount; i++) {
        fprintf(fp, "\"%s\": %u%s\n", poses[i].key, (unsigned)poses[i].row, (i + 1U < poseCount) ? "," : "");
    }
    fprintf(fp, "},\n\"writes\": {\n");

    for (u32 ai = 0; ai < writeAnimCount; ai++) {
        const AnimMeta *a = &anims[writeAnims[ai].animId];
        WriteVarItem *vars = (WriteVarItem *)malloc((a->entryCount > 0 ? a->entryCount : 1U) * sizeof(WriteVarItem));
        if (vars == NULL) {
            fclose(fp);
            free(poses);
            free(writeAnims);
            return FALSE;
        }
        u32 varCount = 0;
        for (u32 vi = 0; vi < a->entryCount; vi++) {
            if (VariantHasPaletteWrite(&a->variants[vi], ct)) {
                vars[varCount].vi = vi;
                snprintf(vars[varCount].key, sizeof(vars[varCount].key), "%u", (unsigned)vi);
                varCount++;
            }
        }
        qsort(vars, varCount, sizeof(WriteVarItem), CompareWriteVarItem);

        fprintf(fp, "\"%s\": {\n", a->pathName);
        for (u32 vIdx = 0; vIdx < varCount; vIdx++) {
            const RomVariant *v = &a->variants[vars[vIdx].vi];
            fprintf(fp, "\"%s\": [\n", vars[vIdx].key);
            bool32 first = TRUE;
            for (u32 si = 0; si < v->cmdCount; si++) {
                const RomCmd *c = &v->cmds[si];
                if (c->op == CMD_PALETTE) {
                    u32 pid = (u32)c->a0 & 0xFFFFU;
                    u32 row = (((u32)c->a1 >> 16) & 0xFFFFU) / 16U;
                    if (pid < PALETTE_COUNT && ct->numbered[pid][0] != '\0') {
                        if (!first) {
                            fprintf(fp, ",\n");
                        }
                        fprintf(fp, "[\n%u,\n\"%s\"\n]", (unsigned)row, ct->numbered[pid]);
                        first = FALSE;
                    }
                }
            }
            fprintf(fp, "\n]%s\n", (vIdx + 1U < varCount) ? "," : "");
        }
        fprintf(fp, "}%s\n", (ai + 1U < writeAnimCount) ? "," : "");
        free(vars);
    }

    fprintf(fp, "}\n}\n");
    bool32 ok = (ferror(fp) == 0);
    if (fclose(fp) != 0) {
        ok = FALSE;
    }

    free(poses);
    free(writeAnims);
    return ok;
}

/* ---------- Cleanup & public entry points ---------- */

static void FreeAnimMeta(AnimMeta *anims)
{
    if (anims == NULL) {
        return;
    }
    for (u32 i = 0; i < NUM_ANIMATIONS; i++) {
        if (anims[i].variants != NULL) {
            for (u32 vi = 0; vi < anims[i].entryCount; vi++) {
                free(anims[i].variants[vi].cmds);
                free(anims[i].variants[vi].visitSi);
                free(anims[i].variants[vi].visitColorKey);
                free(anims[i].variants[vi].visitRow);
            }
            free(anims[i].variants);
        }
        free(anims[i].frames);
        free(anims[i].oams);
        free(anims[i].poseRows);
    }
    free(anims);
}

static void FreeColorTable(ColorTable *ct)
{
    if (ct == NULL) {
        return;
    }
    free(ct->palettes);
    free(ct->userCounts);
    free(ct->extras);
    free(ct->taken);
    for (u32 z = 0; z < WATER_ZONE_COUNT; z++) {
        free(ct->uwZones[z].pairs);
    }
    free(ct);
}

bool32 CExtractor_NeedsSpritesExtract(void)
{
    char vanillaDir[1024];
    char path[1280];

    Platform_GetVanillaDir(vanillaDir, sizeof(vanillaDir));
    if (vanillaDir[0] == '\0') {
        return TRUE;
    }

    snprintf(path, sizeof(path), "%s/sprites/index.json", vanillaDir);
    if (!Platform_FileExists(path)) {
        return TRUE;
    }
    snprintf(path, sizeof(path), "%s/sprites/rows.json", vanillaDir);
    if (!Platform_FileExists(path)) {
        return TRUE;
    }
    snprintf(path, sizeof(path), "%s/colors/index.json", vanillaDir);
    if (!Platform_FileExists(path)) {
        return TRUE;
    }
    snprintf(path, sizeof(path), "%s/colors/underwater.json", vanillaDir);
    if (!Platform_FileExists(path)) {
        return TRUE;
    }

    snprintf(path, sizeof(path), "%s/%s", vanillaDir, SPRITES_MANIFEST_FILE);
    FILE *fp = fopen(path, "rb");
    if (fp == NULL) {
        return TRUE;
    }
    int ver = 0;
    bool32 ok = (fscanf(fp, "version=%d", &ver) == 1 && ver == SPRITES_MANIFEST_VERSION);
    fclose(fp);
    return !ok;
}

bool32 CExtractorSprites_ExtractAll(const u8 *rom, size_t romSize, const char *vanillaDir)
{
    if (rom == NULL || romSize < SPRITE_TABLES_OFF + 28U || vanillaDir == NULL || vanillaDir[0] == '\0') {
        return FALSE;
    }

    u32 animTPtr = ReadLe32(rom + SPRITE_TABLES_OFF + 0);
    u32 dimsTPtr = ReadLe32(rom + SPRITE_TABLES_OFF + 4);
    u32 oamTPtr = ReadLe32(rom + SPRITE_TABLES_OFF + 8);
    u32 palPtr = ReadLe32(rom + SPRITE_TABLES_OFF + 12);
    u32 t4Ptr = ReadLe32(rom + SPRITE_TABLES_OFF + 16);
    u32 t8Ptr = ReadLe32(rom + SPRITE_TABLES_OFF + 20);

    if (palPtr != EXPECTED_PALETTES || t4Ptr != EXPECTED_TILES_4BPP || t8Ptr != EXPECTED_TILES_8BPP) {
        fprintf(stderr, "[EXTRACTOR] SpriteAssetSet header mismatch (pal=0x%X, t4=0x%X, t8=0x%X)\n", (unsigned)palPtr, (unsigned)t4Ptr,
                (unsigned)t8Ptr);
        return FALSE;
    }
    if (!IsRomPtr(animTPtr, romSize) || !IsRomPtr(dimsTPtr, romSize) || !IsRomPtr(oamTPtr, romSize)) {
        return FALSE;
    }

    u32 animTOff = animTPtr - ROM_BASE;
    u32 dimsTOff = dimsTPtr - ROM_BASE;
    u32 oamTOff = oamTPtr - ROM_BASE;
    if ((size_t)animTOff + (size_t)NUM_ANIMATIONS * 4U > romSize || (size_t)dimsTOff + (size_t)NUM_ANIMATIONS * 4U > romSize
        || (size_t)oamTOff + (size_t)NUM_ANIMATIONS * 4U > romSize) {
        return FALSE;
    }

    ColorTable *ct = (ColorTable *)calloc(1, sizeof(ColorTable));
    AnimMeta *anims = (AnimMeta *)calloc(NUM_ANIMATIONS, sizeof(AnimMeta));
    u32 *arrayStarts = (u32 *)malloc(NUM_ANIMATIONS * sizeof(u32));
    u32 *dimStarts = (u32 *)malloc(NUM_ANIMATIONS * sizeof(u32));
    u32 *oamStarts = (u32 *)malloc(NUM_ANIMATIONS * sizeof(u32));
    if (ct == NULL || anims == NULL || arrayStarts == NULL || dimStarts == NULL || oamStarts == NULL) {
        FreeColorTable(ct);
        FreeAnimMeta(anims);
        free(arrayStarts);
        free(dimStarts);
        free(oamStarts);
        return FALSE;
    }

    ct->palettes = (u16 (*)[16])malloc(PALETTE_COUNT * sizeof(*ct->palettes));
    ct->userCounts = (u32 (*)[NUM_ANIMATIONS])calloc(PALETTE_COUNT, sizeof(*ct->userCounts));
    if (ct->palettes == NULL || ct->userCounts == NULL) {
        FreeColorTable(ct);
        FreeAnimMeta(anims);
        free(arrayStarts);
        free(dimStarts);
        free(oamStarts);
        return FALSE;
    }

    for (u32 p = 0; p < PALETTE_COUNT; p++) {
        size_t pOff = (size_t)PALETTES_OFF + (size_t)p * 32U;
        for (u32 c = 0; c < 16U; c++) {
            ct->palettes[p][c] = (pOff + c * 2U + 2U <= romSize) ? ReadLe16(rom + pOff + c * 2U) : 0U;
        }
    }

    LoadAnimNames(anims);

    u32 arrayStartCount = 0;
    u32 dimStartCount = 0;
    u32 oamStartCount = 0;
    for (u32 i = 0; i < NUM_ANIMATIONS; i++) {
        u32 e = ReadLe32(rom + animTOff + (size_t)i * 4U);
        u32 d = ReadLe32(rom + dimsTOff + (size_t)i * 4U);
        u32 o = ReadLe32(rom + oamTOff + (size_t)i * 4U);
        anims[i].sameAs = -1;
        if (e == 0 || d == 0 || o == 0 || !IsRomPtr(e, romSize) || !IsRomPtr(d, romSize) || !IsRomPtr(o, romSize)) {
            anims[i].empty = TRUE;
            continue;
        }
        anims[i].entryOff = e - ROM_BASE;
        anims[i].dimsOff = d - ROM_BASE;
        anims[i].oamsOff = o - ROM_BASE;
        arrayStarts[arrayStartCount++] = anims[i].entryOff;
        dimStarts[dimStartCount++] = anims[i].dimsOff;
        oamStarts[oamStartCount++] = anims[i].oamsOff;
    }

    qsort(arrayStarts, arrayStartCount, sizeof(u32), CompareU32);
    qsort(dimStarts, dimStartCount, sizeof(u32), CompareU32);
    qsort(oamStarts, oamStartCount, sizeof(u32), CompareU32);

    /* Decode aliases, bounded variant pointer tables, scripts, frames, and OAMs. */
    bool32 allOk = TRUE;
    for (u32 i = 0; i < NUM_ANIMATIONS && allOk; i++) {
        if (anims[i].empty) {
            continue;
        }
        for (u32 prev = 0; prev < i; prev++) {
            if (!anims[prev].empty && anims[prev].entryOff == anims[i].entryOff && anims[prev].dimsOff == anims[i].dimsOff
                && anims[prev].oamsOff == anims[i].oamsOff) {
                anims[i].sameAs = (s32)prev;
                break;
            }
        }
        if (anims[i].sameAs >= 0) {
            continue;
        }

        /* Bound variant pointer table by sorted arrayStarts + animTOff (animations.py:276-288). */
        u32 va = anims[i].entryOff;
        u32 vCount = 0;
        for (;;) {
            u32 at = va + vCount * 4U;
            if ((va < animTOff && at >= animTOff) || (size_t)at + 4U > romSize) {
                break;
            }
            if (vCount > 0 && HasU32(arrayStarts, arrayStartCount, at)) {
                break;
            }
            u32 ptr = ReadLe32(rom + at);
            if (!IsRomPtr(ptr, romSize)) {
                break;
            }
            vCount++;
        }
        anims[i].entryCount = vCount;
        anims[i].variants = (RomVariant *)calloc(vCount > 0 ? vCount : 1U, sizeof(RomVariant));
        if (anims[i].variants == NULL) {
            allOk = FALSE;
            break;
        }
        for (u32 vi = 0; vi < vCount; vi++) {
            u32 scriptPtr = ReadLe32(rom + va + (size_t)vi * 4U);
            if (!DecodeVariantScript(rom, romSize, (size_t)(scriptPtr - ROM_BASE), &anims[i].variants[vi])) {
                allOk = FALSE;
                break;
            }
        }
        if (!allOk) {
            break;
        }

        u32 dimEnd = FindRunEnd(dimStarts, dimStartCount, anims[i].dimsOff, dimsTOff);
        u32 oamEnd = FindRunEnd(oamStarts, oamStartCount, anims[i].oamsOff, oamTOff);
        anims[i].frameCount = (dimEnd > anims[i].dimsOff) ? ((dimEnd - anims[i].dimsOff) / 12U) : 0U;
        anims[i].oamCount = (oamEnd > anims[i].oamsOff) ? ((oamEnd - anims[i].oamsOff) / 6U) : 0U;

        if (anims[i].frameCount > 0) {
            anims[i].frames = (RomFrame *)malloc(anims[i].frameCount * sizeof(RomFrame));
            if (anims[i].frames == NULL) {
                allOk = FALSE;
                break;
            }
            for (u32 f = 0; f < anims[i].frameCount; f++) {
                anims[i].frames[f] = DecodeFrame(rom + anims[i].dimsOff + (size_t)f * 12U);
            }
        }
        if (anims[i].oamCount > 0) {
            anims[i].oams = (RomOam *)malloc(anims[i].oamCount * sizeof(RomOam));
            if (anims[i].oams == NULL) {
                allOk = FALSE;
                break;
            }
            for (u32 o = 0; o < anims[i].oamCount; o++) {
                anims[i].oams[o] = DecodeOam(rom + anims[i].oamsOff + (size_t)o * 6U);
            }
        }
    }

    free(arrayStarts);
    free(dimStarts);
    free(oamStarts);

    /* Phase 1: Walk scripts to gather palette usage, extra 256-color lists, and visit palettes. */
    if (allOk) {
        allOk = WalkAllAnimations(rom, romSize, anims, ct);
    }

    /* Phase 2: Name color lists, generate underwater tables, write colors/ .pal + JSON indices. */
    if (allOk) {
        allOk = BuildAndWriteColors(anims, ct, vanillaDir);
    }

    /* Phase 3: Pre-create sprites/ parent dirs on main thread, then extract all 1,524 anims in parallel. */
    if (allOk) {
        char spritesDir[1536];
        snprintf(spritesDir, sizeof(spritesDir), "%s/sprites", vanillaDir);
        Platform_EnsureDir(spritesDir);
        for (u32 i = 0; i < NUM_ANIMATIONS; i++) {
            if (!anims[i].empty) {
                char luaPath[1536];
                snprintf(luaPath, sizeof(luaPath), "%s/sprites/%s.lua", vanillaDir, anims[i].pathName);
                EnsureParentDir(luaPath);
            }
        }

        SpriteExtractCtx *ctx = (SpriteExtractCtx *)calloc(1, sizeof(SpriteExtractCtx));
        if (ctx == NULL) {
            allOk = FALSE;
        } else {
            ctx->rom = rom;
            ctx->romSize = romSize;
            ctx->vanillaDir = vanillaDir;
            ctx->anims = anims;
            ctx->ct = ct;

            Platform_RunParallel(NUM_ANIMATIONS, ExtractOneAnimationJob, ctx);

            for (u32 i = 0; i < NUM_ANIMATIONS; i++) {
                if (!ctx->jobOk[i]) {
                    allOk = FALSE;
                    break;
                }
            }
            free(ctx);
        }
    }

    /* Phase 4: Write sprites/index.json, sprites/rows.json, and .sprites_manifest. */
    if (allOk) {
        char indexPath[1536];
        snprintf(indexPath, sizeof(indexPath), "%s/sprites/index.json", vanillaDir);
        FILE *ifp = fopen(indexPath, "wb");
        if (ifp == NULL) {
            allOk = FALSE;
        } else {
            fprintf(ifp, "[");
            for (u32 i = 0; i < NUM_ANIMATIONS; i++) {
                if (i > 0) {
                    fprintf(ifp, ", ");
                }
                if (anims[i].empty) {
                    fprintf(ifp, "null");
                } else {
                    fprintf(ifp, "\"%s\"", anims[i].pathName);
                }
            }
            fprintf(ifp, "]\n");
            if (ferror(ifp) != 0) {
                allOk = FALSE;
            }
            if (fclose(ifp) != 0) {
                allOk = FALSE;
            }
        }
    }

    if (allOk) {
        allOk = WriteSpritesRowsJson(anims, ct, vanillaDir);
    }

    if (allOk) {
        char manifestPath[1280];
        snprintf(manifestPath, sizeof(manifestPath), "%s/%s", vanillaDir, SPRITES_MANIFEST_FILE);
        FILE *mfp = fopen(manifestPath, "wb");
        if (mfp == NULL) {
            allOk = FALSE;
        } else {
            fprintf(mfp, "version=%d\nanimations=%u\n", SPRITES_MANIFEST_VERSION, (unsigned)NUM_ANIMATIONS);
            if (ferror(mfp) != 0 || fclose(mfp) != 0) {
                allOk = FALSE;
            }
        }
    }

    FreeColorTable(ct);
    FreeAnimMeta(anims);
    return allOk;
}
