/* The picture store. See picture_store.h. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "global.h"
#include "platform/shared/asset_files.h"
#include "platform/shared/color_store.h"
#include "platform/shared/picture_store.h"

#define PIC_FLAG_PAL_INTERNED (1u << 0)
#define PIC_FLAG_PIXELS_SLAB  (1u << 1)

static Picture *sPictures; /* index 0 unused */
static u8 *sPicFlags;      /* per-id ownership flags (PIC_FLAG_*) */
static u32 sCount;         /* highest id */
static u32 sCapacity;
static u32 sGameCount;

/* Arena + open-addressing intern pool for immutable game picture palettes */
typedef struct PalChunk {
    struct PalChunk *next;
    size_t used;
    size_t cap;
    u8 data[];
} PalChunk;

typedef struct {
    u32 hash;
    u16 colorCount;
    u32 *palette;
    u16 *palette555;
} PalEntry;

static PalChunk *sPalChunks;
static PalEntry *sPalEntries;
static u32 *sPalHashSlots; /* entry index + 1; 0 = empty */
static u32 sPalCount;
static u32 sPalCap;
static u32 sPalHashCap;

/* Slab arena for small immutable game picture pixel buffers */
#define PIXEL_CHUNK_SIZE (256u * 1024u)
#define PIXEL_SLAB_MAX   16384u

typedef struct PixelChunk {
    struct PixelChunk *next;
    size_t used;
    size_t cap;
    u8 data[];
} PixelChunk;

static PixelChunk *sPixelChunks;

static u32 HashPalette(u16 colorCount, const u32 *pal, const u16 *pal555, int allocCount)
{
    u32 h = 2166136261u ^ (u32)colorCount;
    const u8 *b1 = (const u8 *)pal;
    const u8 *b2 = (const u8 *)pal555;
    size_t n1 = (size_t)allocCount * sizeof(u32);
    size_t n2 = (size_t)allocCount * sizeof(u16);
    for (size_t i = 0; i < n1; i++) {
        h ^= b1[i];
        h *= 16777619u;
    }
    for (size_t i = 0; i < n2; i++) {
        h ^= b2[i];
        h *= 16777619u;
    }
    return h ? h : 1u;
}

static void *PalArenaAlloc(size_t bytes)
{
    size_t aligned = (bytes + 3u) & ~(size_t)3u;
    if (sPalChunks == NULL || sPalChunks->used + aligned > sPalChunks->cap) {
        size_t cap = (aligned > 32768u) ? aligned : 32768u;
        PalChunk *c = (PalChunk *)malloc(sizeof(PalChunk) + cap);
        if (c == NULL) {
            return NULL;
        }
        c->used = 0;
        c->cap = cap;
        c->next = sPalChunks;
        sPalChunks = c;
    }
    void *ptr = sPalChunks->data + sPalChunks->used;
    sPalChunks->used += aligned;
    return ptr;
}

static bool32 RehashPalPool(u32 newCap)
{
    u32 *slots = (u32 *)calloc(newCap, sizeof(u32));
    if (slots == NULL) {
        return FALSE;
    }
    u32 mask = newCap - 1u;
    for (u32 i = 0; i < sPalCount; i++) {
        u32 pos = sPalEntries[i].hash & mask;
        while (slots[pos] != 0) {
            pos = (pos + 1u) & mask;
        }
        slots[pos] = i + 1u;
    }
    free(sPalHashSlots);
    sPalHashSlots = slots;
    sPalHashCap = newCap;
    return TRUE;
}

static bool32 InternGamePalette(u16 colorCount, int allocCount, const u32 *pal, const u16 *pal555, u32 **outPal, u16 **outPal555)
{
    u32 h = HashPalette(colorCount, pal, pal555, allocCount);
    if (sPalHashCap == 0 && !RehashPalPool(512u)) {
        return FALSE;
    }
    u32 mask = sPalHashCap - 1u;
    u32 pos = h & mask;
    while (sPalHashSlots[pos] != 0) {
        const PalEntry *e = &sPalEntries[sPalHashSlots[pos] - 1u];
        if (e->hash == h && e->colorCount == colorCount
            && memcmp(e->palette, pal, (size_t)allocCount * sizeof(u32)) == 0
            && memcmp(e->palette555, pal555, (size_t)allocCount * sizeof(u16)) == 0) {
            *outPal = e->palette;
            *outPal555 = e->palette555;
            return TRUE;
        }
        pos = (pos + 1u) & mask;
    }
    if ((sPalCount + 1u) * 4u >= sPalHashCap * 3u) {
        if (!RehashPalPool(sPalHashCap * 2u)) {
            return FALSE;
        }
        mask = sPalHashCap - 1u;
        pos = h & mask;
        while (sPalHashSlots[pos] != 0) {
            pos = (pos + 1u) & mask;
        }
    }
    if (sPalCount == sPalCap) {
        u32 nc = sPalCap ? sPalCap * 2u : 256u;
        PalEntry *ne = (PalEntry *)realloc(sPalEntries, (size_t)nc * sizeof(PalEntry));
        if (ne == NULL) {
            return FALSE;
        }
        sPalEntries = ne;
        sPalCap = nc;
    }
    size_t palBytes = (size_t)allocCount * sizeof(u32);
    size_t pal555Bytes = (size_t)allocCount * sizeof(u16);
    u8 *mem = (u8 *)PalArenaAlloc(palBytes + pal555Bytes);
    if (mem == NULL) {
        return FALSE;
    }
    u32 *dstPal = (u32 *)mem;
    u16 *dstPal555 = (u16 *)(mem + palBytes);
    memcpy(dstPal, pal, palBytes);
    memcpy(dstPal555, pal555, pal555Bytes);
    sPalEntries[sPalCount].hash = h;
    sPalEntries[sPalCount].colorCount = colorCount;
    sPalEntries[sPalCount].palette = dstPal;
    sPalEntries[sPalCount].palette555 = dstPal555;
    sPalHashSlots[pos] = sPalCount + 1u;
    sPalCount++;
    *outPal = dstPal;
    *outPal555 = dstPal555;
    return TRUE;
}

static u8 *SlabAllocPixels(const u8 *src, size_t bytes)
{
    size_t aligned = (bytes + 3u) & ~(size_t)3u;
    if (sPixelChunks == NULL || sPixelChunks->used + aligned > sPixelChunks->cap) {
        size_t cap = (aligned > PIXEL_CHUNK_SIZE) ? aligned : PIXEL_CHUNK_SIZE;
        PixelChunk *c = (PixelChunk *)malloc(sizeof(PixelChunk) + cap);
        if (c == NULL) {
            return NULL;
        }
        c->used = 0;
        c->cap = cap;
        c->next = sPixelChunks;
        sPixelChunks = c;
    }
    u8 *dst = sPixelChunks->data + sPixelChunks->used;
    sPixelChunks->used += aligned;
    memcpy(dst, src, bytes);
    return dst;
}

u32 Pictures_Count(void) { return sCount; }

const Picture *Picture_Get(u32 id) { return (id > 0 && id <= sCount && (sPictures[id].pixels || sPictures[id].rgba)) ? &sPictures[id] : NULL; }

Picture *Picture_GetMutable(u32 id) { return (Picture *)Picture_Get(id); }

static u32 NewId(void)
{
    if (sCount + 1 >= sCapacity) {
        u32 cap = (sCapacity == 0) ? 4096u : (sCapacity < 16384u ? sCapacity * 2u : sCapacity + 2048u);
        Picture *p = (Picture *)realloc(sPictures, sizeof(Picture) * cap);
        u8 *f;
        if (p == NULL) {
            return PICTURE_NONE;
        }
        sPictures = p;
        f = (u8 *)realloc(sPicFlags, cap);
        if (f == NULL) {
            return PICTURE_NONE;
        }
        sPicFlags = f;
        memset(sPictures + sCapacity, 0, sizeof(Picture) * (cap - sCapacity));
        memset(sPicFlags + sCapacity, 0, cap - sCapacity);
        sCapacity = cap;
    }
    sCount++;
    memset(&sPictures[sCount], 0, sizeof(Picture));
    sPicFlags[sCount] = 0;
    return sCount;
}

static void MaybeShrinkTable(u32 headroom)
{
    u32 target = sCount + 1u + headroom;
    if (target < sCapacity) {
        Picture *p = (Picture *)realloc(sPictures, sizeof(Picture) * target);
        if (p != NULL) {
            u8 *f = (u8 *)realloc(sPicFlags, target);
            sPictures = p;
            if (f != NULL) {
                sPicFlags = f;
            }
            sCapacity = target;
        }
    }
}

static u32 AddDecodedInternal(void *assetPicture, s16 originX, s16 originY, const char *modId, bool32 isCanvas)
{
    AssetPicture *a = (AssetPicture *)assetPicture;
    u32 id = NewId();
    Picture *p;
    bool32 isGameStatic;
    if (id == PICTURE_NONE) {
        AssetFiles_FreePicture(a);
        return PICTURE_NONE;
    }
    p = &sPictures[id];
    p->width = (u16)a->width;
    p->height = (u16)a->height;
    p->originX = originX;
    p->originY = originY;
    p->list = COLORS_NONE;
    snprintf(p->modId, sizeof(p->modId), "%s", modId ? modId : "");
    isGameStatic = (!isCanvas && sGameCount == 0 && p->modId[0] == '\0');
    if (a->pixels != NULL) {
        int palCount = a->paletteCount;
        int allocCount;
        u32 tmpPal[256];
        u16 tmpPal555[256];
        if (palCount < 0) {
            palCount = 0;
        } else if (palCount > 256) {
            palCount = 256;
        }
        allocCount = (palCount > 0) ? palCount : 1;
        memset(tmpPal, 0, (size_t)allocCount * sizeof(u32));
        memset(tmpPal555, 0, (size_t)allocCount * sizeof(u16));
        p->colorCount = (u16)palCount;
        for (int i = 0; i < palCount; i++) {
            u32 c = a->palette[i];
            u32 alpha = c >> 24;
            tmpPal[i] = c;
            tmpPal555[i] = Rgba_To555(c);
            if (i > 0) {
                /* the game's files write a 5-bit channel c as c * 255 / 31 */
                int ch[3] = { (int)(c & 0xFF), (int)((c >> 8) & 0xFF), (int)((c >> 16) & 0xFF) };
                bool32 gameForm = TRUE;
                for (int k = 0; k < 3; k++) {
                    int v = ch[k] >> 3;
                    if (ch[k] != v * 255 / 31 && ch[k] != ((v << 3) | (v >> 2)) && ch[k] != (v << 3)) {
                        p->trueColor = TRUE;
                    }
                    gameForm &= Rgb_IsGameChannel(ch[k]);
                }
                if (gameForm) {
                    /* written the game's way: drawn as the renderer expands 15-bit colours, in every
                     * path (a colour written any other way stays as written: looks match it exactly) */
                    tmpPal[i] = (Rgba_From555(tmpPal555[i]) & 0x00FFFFFFu) | (alpha << 24);
                }
                if (alpha != 255 && alpha != 0) {
                    p->softEdges = TRUE;
                }
            }
        }
        if (isGameStatic && InternGamePalette(p->colorCount, allocCount, tmpPal, tmpPal555, &p->palette, &p->palette555)) {
            sPicFlags[id] |= PIC_FLAG_PAL_INTERNED;
        } else {
            size_t palBytes = (size_t)allocCount * sizeof(u32);
            size_t pal555Bytes = (size_t)allocCount * sizeof(u16);
            u8 *block = (u8 *)malloc(palBytes + pal555Bytes);
            if (block == NULL) {
                memset(p, 0, sizeof(*p));
                sPicFlags[id] = 0;
                if (id == sCount) {
                    sCount--;
                }
                AssetFiles_FreePicture(a);
                return PICTURE_NONE;
            }
            p->palette = (u32 *)block;
            p->palette555 = (u16 *)(block + palBytes);
            memcpy(p->palette, tmpPal, palBytes);
            memcpy(p->palette555, tmpPal555, pal555Bytes);
        }
        if (isGameStatic) {
            size_t pxBytes = (size_t)p->width * (size_t)p->height;
            if (pxBytes > 0 && pxBytes <= PIXEL_SLAB_MAX) {
                u8 *slab = SlabAllocPixels(a->pixels, pxBytes);
                if (slab != NULL) {
                    free(a->pixels);
                    a->pixels = NULL;
                    p->pixels = slab;
                    sPicFlags[id] |= PIC_FLAG_PIXELS_SLAB;
                }
            }
        }
        if (p->pixels == NULL) {
            p->pixels = a->pixels;
        }
    } else {
        p->rgba = a->rgba;
        p->fullColor = TRUE;
        p->trueColor = TRUE;
        for (u32 k = 0; k < a->width * a->height; k++) {
            u32 alpha = p->rgba[k] >> 24;
            if (alpha != 0 && alpha != 255) {
                p->softEdges = TRUE;
                break;
            }
        }
    }
    a->pixels = NULL;
    a->rgba = NULL;
    return id;
}

u32 Pictures_AddDecoded(void *assetPicture, s16 originX, s16 originY, const char *modId)
{
    return AddDecodedInternal(assetPicture, originX, originY, modId, FALSE);
}

u32 Pictures_Decode(const u8 *data, size_t size, const char *modId, char *reason, size_t reasonSize)
{
    AssetPicture a;
    if (!AssetFiles_DecodePicture(data, size, &a, reason, reasonSize)) {
        return PICTURE_NONE;
    }
    return Pictures_AddDecoded(&a, (s16)(a.width / 2), (s16)(a.height / 2), modId);
}

u32 Pictures_Load(const char *path, bool32 gameFile, const char *modId, char *reason, size_t reasonSize)
{
    size_t size;
    u8 *data = gameFile ? AssetFiles_Read(path, &size) : AssetFiles_ReadFile(path, &size);
    u32 id;
    if (data == NULL) {
        snprintf(reason, reasonSize, "missing");
        return PICTURE_NONE;
    }
    id = Pictures_Decode(data, size, modId, reason, reasonSize);
    free(data);
    return id;
}

u32 Pictures_CreateCanvas(u16 width, u16 height, const char *modId)
{
    AssetPicture a;
    u32 id;
    memset(&a, 0, sizeof(a));
    a.width = width ? width : 1;
    a.height = height ? height : 1;
    a.pixels = (u8 *)calloc((size_t)a.width * a.height, 1);
    a.paletteCount = 256;
    for (int i = 0; i < 256; i++) {
        a.palette[i] = (i == 0) ? 0 : 0xFF000000u;
    }
    if (a.pixels == NULL) {
        return PICTURE_NONE;
    }
    id = AddDecodedInternal(&a, 0, 0, modId, TRUE);
    if (id != PICTURE_NONE) {
        sPictures[id].canvas = TRUE;
    }
    return id;
}

u32 Pictures_Cut(u32 sheet, int x, int y, int w, int h, const char *modId)
{
    const Picture *s = Picture_Get(sheet);
    AssetPicture a;
    u32 id;
    if (s == NULL || w <= 0 || h <= 0 || x < 0 || y < 0 || x + w > s->width || y + h > s->height) {
        return PICTURE_NONE;
    }
    memset(&a, 0, sizeof(a));
    a.width = (u32)w;
    a.height = (u32)h;
    if (s->pixels != NULL) {
        int palCount = (s->colorCount <= 256) ? (int)s->colorCount : 256;
        a.pixels = (u8 *)malloc((size_t)w * h);
        if (a.pixels == NULL) {
            return PICTURE_NONE;
        }
        for (int r = 0; r < h; r++) {
            memcpy(a.pixels + (size_t)r * w, s->pixels + (size_t)(y + r) * s->width + x, (size_t)w);
        }
        a.paletteCount = palCount;
        if (palCount > 0 && s->palette != NULL) {
            memcpy(a.palette, s->palette, (size_t)palCount * sizeof(u32));
        }
    } else {
        a.rgba = (u32 *)malloc(sizeof(u32) * (size_t)w * h);
        if (a.rgba == NULL) {
            return PICTURE_NONE;
        }
        for (int r = 0; r < h; r++) {
            memcpy(a.rgba + (size_t)r * w, s->rgba + (size_t)(y + r) * s->width + x, sizeof(u32) * (size_t)w);
        }
    }
    id = Pictures_AddDecoded(&a, (s16)(w / 2), (s16)(h / 2), modId);
    return id;
}

static void FreeOne(u32 id)
{
    Picture *p = &sPictures[id];
    u8 flags = sPicFlags[id];
    if (!(flags & PIC_FLAG_PIXELS_SLAB)) {
        free(p->pixels);
    }
    free(p->rgba);
    if (!(flags & PIC_FLAG_PAL_INTERNED)) {
        free(p->palette);
    }
    memset(p, 0, sizeof(*p));
    sPicFlags[id] = 0;
}

void Pictures_FreeMod(const char *modId)
{
    for (u32 i = sGameCount + 1; i <= sCount; i++) {
        if (modId == NULL || strcmp(sPictures[i].modId, modId) == 0) {
            FreeOne(i);
        }
    }
    while (sCount > sGameCount && sPictures[sCount].pixels == NULL && sPictures[sCount].rgba == NULL) {
        sCount--;
    }
    if (sCapacity > sCount + 1024u) {
        MaybeShrinkTable(128u);
    }
}

void Pictures_MarkGame(void)
{
    sGameCount = sCount;
    MaybeShrinkTable(128u);
}

/* Every mod's picture goes; the game's, and canvases the game made after its files were read, stay. */
void Pictures_ResetMods(void)
{
    for (u32 i = sGameCount + 1; i <= sCount; i++) {
        if (sPictures[i].modId[0] != '\0') {
            FreeOne(i);
        }
    }
    while (sCount > sGameCount && sPictures[sCount].pixels == NULL && sPictures[sCount].rgba == NULL) {
        sCount--;
    }
    if (sCapacity > sCount + 1024u) {
        MaybeShrinkTable(128u);
    }
}

void Canvas_Clear(u32 canvas)
{
    Picture *p = Picture_GetMutable(canvas);
    if (p != NULL && p->pixels != NULL) {
        memset(p->pixels, 0, (size_t)p->width * p->height);
    }
}

void Canvas_DrawTile4(u32 canvas, int x, int y, const u8 *tile, u8 paletteBase)
{
    Picture *p = Picture_GetMutable(canvas);
    if (p == NULL || tile == NULL) {
        return;
    }
    for (int r = 0; r < 8; r++) {
        for (int c = 0; c < 8; c++) {
            u8 v = tile[r * 4 + c / 2];
            v = (c & 1) ? (v >> 4) : (v & 15);
            Canvas_Put(p, x + c, y + r, v ? (u8)(v + paletteBase) : 0);
        }
    }
}

void Canvas_DrawTile8(u32 canvas, int x, int y, const u8 *tile)
{
    Picture *p = Picture_GetMutable(canvas);
    if (p == NULL || tile == NULL) {
        return;
    }
    for (int r = 0; r < 8; r++) {
        for (int c = 0; c < 8; c++) {
            Canvas_Put(p, x + c, y + r, tile[r * 8 + c]);
        }
    }
}

void Canvas_DrawTiles4(u32 canvas, int x, int y, int w, int h, const u8 *tiles, u8 paletteBase)
{
    int tw = w / 8;
    for (int ty = 0; ty < h / 8; ty++) {
        for (int tx = 0; tx < tw; tx++) {
            Canvas_DrawTile4(canvas, x + tx * 8, y + ty * 8, tiles + (size_t)(ty * tw + tx) * 32, paletteBase);
        }
    }
}

void Canvas_SetColors555(u32 canvas, const u16 *colors, int first, int count)
{
    Picture *p = Picture_GetMutable(canvas);
    if (p == NULL || !p->canvas || p->palette == NULL || p->palette555 == NULL || colors == NULL || first < 0) {
        return;
    }
    for (int i = 0; i < count && first + i < (int)p->colorCount; i++) {
        if (first + i == 0) {
            continue;
        }
        p->palette555[first + i] = colors[i] & 0x7FFF;
        p->palette[first + i] = Rgba_From555(colors[i]);
    }
}
