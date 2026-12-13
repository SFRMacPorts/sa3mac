#ifndef GUARD_MALLOC_VRAM_H
#define GUARD_MALLOC_VRAM_H

#include "global.h"

extern u32 gVramHeapEpoch;

void *VramMalloc(u32);
void VramResetHeapState(void);
void VramFree(void *);

#endif // GUARD_MALLOC_VRAM_H
