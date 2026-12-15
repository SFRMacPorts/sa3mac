#ifndef GUARD_PLATFORM_SHARED_ASSET_FILES_H
#define GUARD_PLATFORM_SHARED_ASSET_FILES_H

#include <stddef.h>

#include "gba/types.h"
#include "platform/shared/json_lite.h"

/*
 * The game's own files, read by the stores that build the game's tables in RAM when the program
 * starts (LUA_MOD_PLAN.md Section 0.0 and Phase 3T). Nothing of the game is compiled in: a store
 * reads its portable files through this layer and builds the tables the engine uses. The sound
 * store (audio/sound_store.h) is the worked example; it predates this layer and keeps its own
 * folder lookup (SA3_SOUND_DIR).
 *
 * A store names a file by its path under the game's files, for example "obj_palettes/pal_012.pal":
 * forward slashes, not absolute, no "." or ".." parts, no backslash.
 *
 * Where the game's files are. At runtime, CExtractor populates the vanilla/ folder returned by
 * Platform_GetVanillaDir (which AssetFiles_Init uses as the primary asset root, falling back to
 * SA3_ASSETS_DIR or legacy extracted/assets if present). The environment variable SA3_ASSETS_DIR
 * names an override folder that is searched before vanilla/, file by file: checks put edited
 * copies of some files there to show that the files are what the game uses.
 *
 * Every reader that fails writes one line to stderr naming the file and what is wrong and returns
 * failure; the store decides whether the game can start without the file.
 */

/* Finds the game's files. FALSE with a message when no asset root folder is found. */
bool32 AssetFiles_Init(void);
const char *AssetFiles_Root(void); /* the folder found ("" before AssetFiles_Init) */

/* Where a file is on disk: SA3_ASSETS_DIR first, then the game's folder. FALSE (no message) when
 * neither has it or the path is not valid. */
bool32 AssetFiles_Locate(const char *path, char *out, size_t outSize);
bool32 AssetFiles_Exists(const char *path);

/* Content ids and paths: a definition's id is its path under its kind's folder, without the
 * extension, with '/' written as '.' (sprites/sonic/idle.lua is the animation "sonic.idle"). */
void AssetFiles_IdFromPath(const char *path, char *out, size_t outSize);
void AssetFiles_PathFromId(const char *id, char *out, size_t outSize);

/* The whole file in memory (malloc'd with one 0 byte after the content, which `size` does not
 * count; the caller frees it). NULL, with no message, when there is no such file. */
u8 *AssetFiles_Read(const char *path, size_t *size);

/* The same for a file anywhere on disk, by its full path: a mod's copy of one of the game's files,
 * which the store reads with the same reader as its own. NULL (no message) when it cannot be read. */
u8 *AssetFiles_ReadFile(const char *fullPath, size_t *size);

/* ---------- readers ---------- */

/* A .json file, parsed (Json_Free it). NULL with a message when missing or not valid JSON. */
JsonValue *AssetFiles_ReadJson(const char *path);

/* A .pal file (JASC-PAL: the lines "JASC-PAL", "0100", the number of colours, then one "r g b"
 * line per colour with values 0..255; LF or CRLF line ends). The colours are given as the game's
 * 15-bit colours (bits 0-4 red, 5-9 green, 10-14 blue), each 8-bit value divided by 8: a file the
 * extractor wrote from the ROM gives back the ROM's values exactly. Returns the number of colours
 * (1..max); -1 with a message when the file is missing, not JASC-PAL, or has more than `max`. */
int AssetFiles_ReadPal(const char *path, u16 *colors, int max);
/* The same from content already in memory; `name` names it in messages. */
int AssetFiles_ParsePal(const u8 *data, size_t size, const char *name, u16 *colors, int max);
/* The same without a message: on -1 `reason` says what is wrong (for a store that reports a mod's
 * file in the mod console instead). */
int AssetFiles_ParsePalReason(const u8 *data, size_t size, u16 *colors, int max, char *reason, size_t reasonSize);

/* A picture as the GBA's 8x8 tiles. */
typedef struct {
    u8 *tiles;         /* malloc'd: tiles left to right, then top to bottom */
    size_t size;       /* bytes: 32 a tile at 4 bits a pixel (the left pixel in the low half of a byte), 64 at 8 */
    u32 width, height; /* pixels, multiples of 8 */
    u16 palette[256];  /* the picture's colours as 15-bit colours (see AssetFiles_ReadPal) */
    int paletteCount;
} AssetTiles;

/*
 * A .png as tiles of `bpp` bits a pixel (4 or 8). Width and height must be multiples of 8.
 *  - An indexed (palette) PNG gives its colour indices as they are: index 0 is transparent, and at
 *    4 bits a pixel no index may be above 15. `palette` is the file's palette.
 *  - Any other PNG (RGB, RGBA, grey) is brought to indices: a pixel with alpha below 128 is index 0,
 *    every other colour (reduced to 15 bits) gets the next free index in the order of first use, at
 *    most 15 colours at 4 bits a pixel and 255 at 8. `palette` lists them (entry 0 is 0).
 * FALSE with a message when the file is missing or cannot be read this way (the message names the
 * pixel and index for an index that does not fit).
 */
bool32 AssetFiles_ReadPngTiles(const char *path, int bpp, AssetTiles *out);
/* The same from content already in memory; `name` names it in messages. */
bool32 AssetFiles_DecodePngTiles(const u8 *data, size_t size, const char *name, int bpp, AssetTiles *out);
/* The same without a message: on FALSE `reason` says what is wrong (for a mod's file, which a store
 * reports in the mod console). */
bool32 AssetFiles_DecodePngTilesReason(const u8 *data, size_t size, int bpp, AssetTiles *out, char *reason, size_t reasonSize);
void AssetFiles_FreeTiles(AssetTiles *tiles);

/*
 * A .png as one picture (a sprite pose; LUA_MOD_PLAN.md Section 0.0 rule 11), any size up to
 * 4096 x 4096.
 *  - An indexed (palette) PNG of up to 256 colours stays indexed: `pixels` holds one index a pixel
 *    and `palette` the file's colours as RGBA (8 bits a channel, red in the low byte). Index 0 is
 *    transparent; so is any colour the file's tRNS chunk makes transparent, and a tRNS alpha
 *    between 0 and 255 is kept (soft edges).
 *  - Any other PNG (RGB, RGBA, grey, 16 bits a channel) is full colour: `rgba` holds one RGBA value
 *    a pixel, with the file's own alpha (none: opaque).
 * Exactly one of `pixels` and `rgba` is set (malloc'd; AssetFiles_FreePicture frees them).
 */
typedef struct {
    u32 width, height;
    u8 *pixels;
    u32 *rgba;
    u32 palette[256];
    int paletteCount;
} AssetPicture;

bool32 AssetFiles_DecodePicture(const u8 *data, size_t size, AssetPicture *out, char *reason, size_t reasonSize);
void AssetFiles_FreePicture(AssetPicture *picture);

/* ---------- JSON tables ----------
 * `file` and `where` name the place in messages: "<file>: <where>: <what is wrong>". */

/* An integer (a JSON number with no fraction) in [min, max]. */
bool32 AssetJson_Int(const JsonValue *v, const char *file, const char *where, s64 min, s64 max, s64 *out);
/* The integer field `key` of an object, as AssetJson_Int; `where` names the object. */
bool32 AssetJson_IntField(const JsonValue *obj, const char *key, const char *file, const char *where, s64 min, s64 max, s64 *out);
/* An array of integers in [min, max], stored into `out` as `elemSize`-byte integers (1, 2 or 4)
 * with room for `maxCount`. Returns how many there were; -1 with a message when it is not an
 * array, has more than maxCount entries or an entry is not an integer in range. */
int AssetJson_IntArray(const JsonValue *arr, const char *file, const char *where, s64 min, s64 max, void *out, int elemSize, int maxCount);

#endif // GUARD_PLATFORM_SHARED_ASSET_FILES_H
