#ifndef GUARD_PLATFORM_SHARED_PICTURE_STORE_H
#define GUARD_PLATFORM_SHARED_PICTURE_STORE_H

#include "global.h"

/*
 * The picture store: every sprite pose as one picture in RAM (LUA_MOD_PLAN.md Section 0.0 rule 11,
 * Section 3.2, Step T2R). A picture is indexed (up to 256 colours; its own palette is its normal
 * colours; index 0 transparent) or full colour (8 bits a channel plus alpha). The game's pictures
 * are the files sprite_store.c reads; a mod's come from its own PNGs. A canvas is a picture that
 * code writes at run time (text, digits, number strips: what the game used to draw into sprite
 * video memory); it is indexed so colour lists apply.
 *
 * Picture ids are 1..count; 0 is no picture.
 */

#define PICTURE_NONE 0

typedef struct {
    u16 width, height;
    s16 originX, originY; /* the point that sits on the sprite's position when nothing else says */
    bool8 fullColor;
    bool8 canvas;
    bool8 softEdges;      /* some pixel is neither clear nor opaque */
    bool8 trueColor;      /* its own colours need 8 bits a channel */
    u16 colorCount;       /* indexed: entries of its palette */
    u16 list;             /* the colour list its own colours are (COLORS_NONE: none of the lists) */
    u8 gameRow;           /* the game's own screens only: drawn this many colour rows past its sprite's
                           * ("<screen>/rowN" lists; sprites/rows.json). 0 for a mod's */
    u8 *pixels;           /* indexed: width * height */
    u32 *rgba;            /* full colour: width * height */
    u16 *palette555;      /* indexed: its own colours as 15-bit colours (colorCount entries, at most 256) */
    u32 *palette;         /* indexed: its own colours as RGBA (colorCount entries, at most 256) */
    char modId[64];       /* the mod it belongs to; "" for the game's */
} Picture;

u32 Pictures_Count(void); /* the highest id */
const Picture *Picture_Get(u32 id);
Picture *Picture_GetMutable(u32 id);

/* Adds a decoded picture (AssetPicture of asset_files.h; the store takes its buffers). */
struct AssetPictureTag;
u32 Pictures_AddDecoded(void *assetPicture, s16 originX, s16 originY, const char *modId);
/* Reads a PNG file (a full path, or a path under the game's files when gameFile is TRUE).
 * PICTURE_NONE with `reason` set when it cannot be read. */
u32 Pictures_Load(const char *path, bool32 gameFile, const char *modId, char *reason, size_t reasonSize);
/* A picture from PNG content in memory. */
u32 Pictures_Decode(const u8 *data, size_t size, const char *modId, char *reason, size_t reasonSize);
/* A canvas: an indexed picture of w x h, all clear, with 256 black colours. */
u32 Pictures_CreateCanvas(u16 width, u16 height, const char *modId);
/* Cuts a rectangle out of a picture as a new picture (a sheet's pose). */
u32 Pictures_Cut(u32 sheet, int x, int y, int w, int h, const char *modId);

/* Frees every picture of a mod ("" frees none of the game's; NULL frees every mod's). */
void Pictures_FreeMod(const char *modId);
/* The pictures that exist when the game's files are read stay; everything after goes. */
void Pictures_MarkGame(void);
void Pictures_ResetMods(void);

/* Canvas helpers */
static inline void Canvas_Put(Picture *p, int x, int y, u8 index)
{
    if (p != NULL && p->pixels != NULL && x >= 0 && y >= 0 && x < p->width && y < p->height) {
        p->pixels[y * p->width + x] = index;
    }
}
void Canvas_Clear(u32 canvas);
/* Draws a GBA 4-bit tile (32 bytes) at (x, y), with colour index offset `paletteBase` (0 keeps
 * the indices 1..15; 16 * row puts them in that row of a 256-colour list). */
void Canvas_DrawTile4(u32 canvas, int x, int y, const u8 *tile, u8 paletteBase);
void Canvas_DrawTile8(u32 canvas, int x, int y, const u8 *tile);
/* Draws a run of 4-bit tiles laid out as the GBA's 1-D sprite tiles of a w x h (pixels) block. */
void Canvas_DrawTiles4(u32 canvas, int x, int y, int w, int h, const u8 *tiles, u8 paletteBase);
void Canvas_SetColors555(u32 canvas, const u16 *colors, int first, int count);

#endif // GUARD_PLATFORM_SHARED_PICTURE_STORE_H
