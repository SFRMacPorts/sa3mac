#include "global.h"
#include "core.h"
#include "malloc_vram.h"

u32 gVramHeapEpoch = 1;

void *VramMalloc(u32 numTiles)
{
    u16 i, j;
    u32 count = numTiles;
    u32 maxSegments = gVramHeapMaxTileSlots / VRAM_TILE_SLOTS_PER_SEGMENT;
    count = (count + (VRAM_TILE_SLOTS_PER_SEGMENT - 1)) / VRAM_TILE_SLOTS_PER_SEGMENT; // round up

    if (maxSegments > ARRAY_COUNT(gVramHeapState)) {
        maxSegments = ARRAY_COUNT(gVramHeapState);
    }
    if (count == 0 || gVramHeapStartAddr == NULL) {
        return ewram_end;
    }

    for (i = 0; i < maxSegments; i++) {
        if (gVramHeapState[i] == 0) {
            for (j = 0; j < count; j++) {
                if (i + j >= maxSegments) {
                    return ewram_end;
                }
                if (gVramHeapState[i + j] != 0) {
                    break;
                }
            }

            if (j == count) {
                gVramHeapState[i] = count;
                return (void *)(gVramHeapStartAddr + i * VRAM_HEAP_SEGMENT_SIZE);
            }
        } else {
            i = (gVramHeapState[i] - 1) + i; // next slot to check, -1 because of ++i
        }
    }
    return ewram_end;
}

void VramResetHeapState(void)
{
    gVramHeapEpoch++;
    DmaFill16(3, 0, gVramHeapState, sizeof(gVramHeapState));
}

void VramFree(void *addr)
{
    if (addr == NULL || addr == ewram_end || gVramHeapStartAddr == NULL || (uintptr_t)addr < (uintptr_t)gVramHeapStartAddr) {
        return;
    }
    uintptr_t seg = ((uintptr_t)addr - (uintptr_t)gVramHeapStartAddr) / VRAM_HEAP_SEGMENT_SIZE;
    u32 maxSegments = gVramHeapMaxTileSlots / VRAM_TILE_SLOTS_PER_SEGMENT;
    if (maxSegments > ARRAY_COUNT(gVramHeapState)) {
        maxSegments = ARRAY_COUNT(gVramHeapState);
    }
    if (seg >= maxSegments || seg >= ARRAY_COUNT(gVramHeapState)) {
        return;
    }
    gVramHeapState[seg] = 0;
}

u16 VramGetTotalAllocatedTiles(void)
{
    u16 i;
    u16 count = 0;
    u32 maxSegments = gVramHeapMaxTileSlots / VRAM_TILE_SLOTS_PER_SEGMENT;
    if (maxSegments > ARRAY_COUNT(gVramHeapState)) {
        maxSegments = ARRAY_COUNT(gVramHeapState);
    }

    for (i = 0; i < maxSegments; ++i) {
        if (gVramHeapState[i]) {
            count += gVramHeapState[i];
            i = gVramHeapState[i] - 1 + i; // next slot to check, -1 because of ++i
        }
    }
    return count * VRAM_TILE_SLOTS_PER_SEGMENT;
}
