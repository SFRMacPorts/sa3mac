#include <stdlib.h>
#include <malloc/malloc.h>
#include "global.h"
#include "core.h"
#include "malloc_ewram.h"
#include "flags.h"
#include "platform/shared/dma.h"

#define EWRAM_HEAP_SIZE 0x20080
u8 gEwramHeap[EWRAM_HEAP_SIZE] = { 0 };

/* At the very beginning, there's only one node. */
void EwramInitHeap(void)
{
    struct EwramNode *root = (struct EwramNode *)&gEwramHeap[0];
    root->next = NULL;
    root->state = sizeof(gEwramHeap);
}

void *EwramMalloc(u32 req)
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
    const u8 *primary = gBgOffsetsHBlankPrimary;
    bool32 dmaReadsBlock = (DMAList[0].control & DMA_ENABLE) && dmaSrc >= start && dmaSrc < end;
    bool32 primaryInBlock = primary >= start && primary < end;

    if (dmaReadsBlock || primaryInBlock) {
        DmaStop(0);
        DMAList[0].control &= ~DMA_ENABLE;
        gFlags &= ~FLAGS_EXECUTE_HBLANK_COPY;
        gFlagsPreVBlank &= ~FLAGS_EXECUTE_HBLANK_COPY;
    }
    if (primaryInBlock) {
        gBgOffsetsHBlankPrimary = gBgOffsetsBuffer[0];
    }
}

void EwramFree(void *p)
{
    if (p != NULL) {
        DetachHBlankCopyFrom(p, malloc_size(p));
        free(p);
    }
}
