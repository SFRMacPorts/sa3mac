#ifndef GUARD_PLATFORM_SHARED_ROM_LOADER_H
#define GUARD_PLATFORM_SHARED_ROM_LOADER_H

#include <stddef.h>

#include "gba/types.h"

#define SA3_ROM_SIZE_BYTES 0x01000000U
#define SA3_GBA_ROM_BASE   0x08000000U

/*
 * Loads and validates the user-supplied Sonic Advance 3 ROM image for BYOR
 * (Bring Your Own ROM) builds on non-GBA platforms.
 * Resolution order: "--rom <path>" / "--rom=<path>", "SA3_ROM_PATH", then "baserom_sa3.gba".
 */
void RomLoader_SetArgs(int argc, char **argv);
bool32 RomLoader_Init(int argc, char **argv);
bool32 RomLoader_EnsureLoaded(void);
bool32 RomLoader_IsLoaded(void);
void RomLoader_Shutdown(void);
const u8 *RomLoader_GetData(void);
size_t RomLoader_GetSize(void);

#endif // GUARD_PLATFORM_SHARED_ROM_LOADER_H
