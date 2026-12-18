#include "global.h"
#include "core.h"
#include "task.h"
#include "malloc_ewram.h"
#include "input_recorder.h"

#define INPUT_TAPE_CAPACITY 0x800

struct InputTapeState gInputTapeState ALIGNED(8) = { 0 };
u16 *gInputTapeBuffer = NULL;

static void InputTape_TaskIdle(void);
static void InputTape_OnDestroy(struct TaskNode *);

void InputTape_RewindRecord(void) { gInputTapeState.writePos = 0; }

void InputTape_RewindPlayback(void) { gInputTapeState.readPos = 0; }

void InputTape_LoadPlayback(void)
{
    gInputTapeState.mode = INPUT_TAPE_IDLE;
    gInputTapeBuffer = EwramHeap_Acquire(INPUT_TAPE_CAPACITY * sizeof(u16));

    // Load the playback tape into the recorder
    LZ77UnCompWram(gInputTapeSource, gInputTapeBuffer);

    Tasks_Spawn(InputTape_TaskIdle, 0, 0x2000, 0, InputTape_OnDestroy);

    gInputTapeState.writePos = 0;
    gInputTapeState.readPos = 0;
}

u16 InputTape_ReadNext(void)
{
    if (gInputTapeState.readPos < INPUT_TAPE_CAPACITY) {
        return gInputTapeBuffer[gInputTapeState.readPos++];
    }

    return 0;
}

void InputTape_Append(u16 input)
{
    if (gInputTapeState.writePos < INPUT_TAPE_CAPACITY) {
        gInputTapeBuffer[gInputTapeState.writePos++] = input;
    }
}

static void InputTape_TaskIdle(void)
{
    // Potentially generate input ??
}

static void InputTape_OnDestroy(struct TaskNode *_)
{
    EwramHeap_Release(gInputTapeBuffer);

    gInputTapeState.mode = INPUT_TAPE_IDLE;
    gInputTapeState.writePos = 0;
    gInputTapeState.readPos = 0;
}
