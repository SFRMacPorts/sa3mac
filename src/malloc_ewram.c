#include <stdlib.h>
#include <malloc/malloc.h>
#include "global.h"
#include "core.h"
#include "malloc_ewram.h"
#include "flags.h"
#include "platform/shared/dma.h"

#define EWRAM_ARENA_BYTES 0x20080
u8 gEwramHeapArena[EWRAM_ARENA_BYTES] = { 0 };

/* At the very beginning, there's only one node. */
void EwramHeap_Setup(void)
{
    struct EwramBlockHeader *root = (struct EwramBlockHeader *)&gEwramHeapArena[0];
    root->nextBlock = NULL;
    root->state = sizeof(gEwramHeapArena);
}

void *EwramHeap_Acquire(u32 req)
{
    if (req == 0) {
        return NULL;
    }

    return calloc(req, 1);
}

/*
 * Screens with per-scanline effects point the HBlank copy (DMA 0) at a buffer from this heap
 * and free it when they close, while the copy is still armed for the rest of the frame. On
 * hardware the freed memory simply stayed readable; here the copy has to be disarmed first.
 */
static void DetachHBlankCopyFrom(const u8 *start, size_t size)
{
    const u8 *end = start + size;
    const u8 *dmaSrc = DMAList[0].src;
    const u8 *primary = gHBlankScrollFront;
    bool32 dmaReadsBlock = (DMAList[0].control & DMA_ENABLE) && dmaSrc >= start && dmaSrc < end;
    bool32 primaryInBlock = primary >= start && primary < end;

    if (dmaReadsBlock || primaryInBlock) {
        DmaStop(0);
        DMAList[0].control &= ~DMA_ENABLE;
        gCoreFlags &= ~SYS_FLAG_HBLANK_BUFFER_COPY;
        gCoreFlagsLatched &= ~SYS_FLAG_HBLANK_BUFFER_COPY;
    }
    if (primaryInBlock) {
        gHBlankScrollFront = gHBlankScrollBuffers[0];
    }
}

void EwramHeap_Release(void *p)
{
    if (p != NULL) {
        DetachHBlankCopyFrom(p, malloc_size(p));
        free(p);
    }
}
