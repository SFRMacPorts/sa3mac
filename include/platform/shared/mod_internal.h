#ifndef GUARD_PLATFORM_SHARED_MOD_INTERNAL_H
#define GUARD_PLATFORM_SHARED_MOD_INTERNAL_H

/* Helpers shared between the mod_* runtime modules (not for engine code). */

#include <stddef.h>

#include "gba/types.h"

/* Reads a whole file into a malloc'd, NUL-terminated buffer. */
u8 *ModUtil_ReadFile(const char *path, size_t *outSize);

/* Decoded indexed image: one palette index per pixel, palette in BGR555 (index 0 = transparent). */
typedef struct {
    u32 width;
    u32 height;
    u8 *pixels;
    u16 palette[256];
    int paletteCount;
} ModImage;

/* maxColors: 16 or 256. Any PNG size is accepted (no multiple-of-8 requirement). */
bool32 ModUtil_LoadPngIndexed(const char *path, int maxColors, ModImage *out);
/* Strict loader for mod sprite sheets: bpp is 4 or 8; errors on index/color overflow. */
bool32 ModUtil_LoadPngIndexedStrict(const char *path, int bpp, ModImage *out, char *err, size_t errSize);
bool32 ModUtil_LoadJascPal(const char *path, u16 *outColors, int maxColors, int *outCount);
void ModUtil_FreeImage(ModImage *img);

#endif // GUARD_PLATFORM_SHARED_MOD_INTERNAL_H
