#ifndef INC_MALLOC_EWRAM_H
#define INC_MALLOC_EWRAM_H

#include "global.h"

struct EwramBlockHeader {
    /* 0x0 */ struct EwramBlockHeader *nextBlock; // Heap is implemented as a forward list.
    /* 0x4 */ s32 state; // It records how much space is corresponding
                         // to this node. When you want to mark it as
                         // occupied/busy, negate it.
    /* 0x8 */ u8 ALIGNED(sizeof(void *)) payload[0]; // space for general purposes
};

void EwramHeap_Setup(void);
void *EwramHeap_Acquire(u32);
void EwramHeap_Release(void *);

extern u8 gEwramHeapArena[0x20080];

#endif // INC_MALLOC_EWRAM_H
