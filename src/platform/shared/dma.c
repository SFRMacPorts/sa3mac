#include <stdio.h>
#include "global.h"
#include "platform/shared/dma.h"

struct DMATransfer DMAList[DMA_COUNT] = { 0 };

void RunDMAs(u32 type)
{
    for (int dmaNum = 0; dmaNum < DMA_COUNT; dmaNum++) {
        struct DMATransfer *dma = &DMAList[dmaNum];
        // "64 bit" order
        u32 dmaCntReg = (&REG_DMA0CNT)[dmaNum];
        if (!((dmaCntReg >> 16) & DMA_ENABLE)) {
            dma->control &= ~DMA_ENABLE;
        }

        if ((dma->control & DMA_ENABLE) && (((dma->control & DMA_START_MASK) >> 12) == type)) {
            // printf("DMA%d src=%p, dest=%p, control=%d\n", dmaNum, dma->src, dma->dst, dma->control);
            for (u32 i = 0; i < dma->size; i++) {
                if ((dma->control) & DMA_32BIT)
                    *dma->dst32 = *dma->src32;
                else
                    *dma->dst16 = *dma->src16;

                // process destination pointer changes
                if (((dma->control) & DMA_DEST_MASK) == DMA_DEST_INC) {
                    if ((dma->control) & DMA_32BIT)
                        dma->dst32++;
                    else
                        dma->dst16++;
                } else if (((dma->control) & DMA_DEST_MASK) == DMA_DEST_DEC) {
                    if ((dma->control) & DMA_32BIT)
                        dma->dst32--;
                    else
                        dma->dst16--;
                } else if (((dma->control) & DMA_DEST_MASK) == DMA_DEST_RELOAD) // TODO
                {
                    if ((dma->control) & DMA_32BIT)
                        dma->dst32++;
                    else
                        dma->dst16++;
                }

                // process source pointer changes
                if (((dma->control) & DMA_SRC_MASK) == DMA_SRC_INC) {
                    if ((dma->control) & DMA_32BIT)
                        dma->src32++;
                    else
                        dma->src16++;
                } else if (((dma->control) & DMA_SRC_MASK) == DMA_SRC_DEC) {
                    if ((dma->control) & DMA_32BIT)
                        dma->src32--;
                    else
                        dma->src16--;
                }
            }

            if (dma->control & DMA_REPEAT) {
                // NOTE: If we change dma->size anywhere above, we need to reset its value here.

                if (((dma->control) & DMA_DEST_MASK) == DMA_DEST_RELOAD) {
                    dma->dst = (void *)(uintptr_t)(&REG_DMA0DAD)[dmaNum];
                }
            } else {
                dma->control &= ~DMA_ENABLE;
            }
        }
    }
}

#ifdef DmaSet
#undef DmaSet
#endif
void DmaSet(int dmaNum, const void *src, void *dest, u32 control)
{
    if (dmaNum >= DMA_COUNT) {
        fprintf(stderr, "DmaSet with invalid DMA number: dmaNum=%d, src=%p, dest=%p, control=%d\n", dmaNum, src, dest, control);
        return;
    }

    // "64 bit" order
    (&REG_DMA0SAD)[dmaNum] = (uintptr_t)src;
    (&REG_DMA0DAD)[dmaNum] = (uintptr_t)dest;
    (&REG_DMA0CNT)[dmaNum] = (size_t)control;

    struct DMATransfer *dma = &DMAList[dmaNum];
    dma->src = src;
    dma->dst = dest;
    dma->size = control & 0x1ffff;
    dma->control = control >> 16;

    // printf("\nDMA%d: S:%p %p -> %p\n", dmaNum, src, dest, dest + dma->size);

    RunDMAs(DMA_NOW);
}

void DmaStop(int dmaNum)
{
    (&REG_DMA0CNT)[dmaNum] &= ~((DMA_ENABLE | DMA_START_MASK | DMA_DREQ_ON | DMA_REPEAT) << 16);

    struct DMATransfer *dma = &DMAList[dmaNum];
    dma->control &= ~(DMA_ENABLE | DMA_START_MASK | DMA_DREQ_ON | DMA_REPEAT);
}

void DmaWait(int dmaNum)
{
    (void)dmaNum;
//    vu32 *ctrlRegs = &REG_DMA0CNT;
//    while (ctrlRegs[dmaNum] & (DMA_ENABLE << 16))
//        ;
}
