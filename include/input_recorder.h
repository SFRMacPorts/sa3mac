#ifndef INC_INPUT_RECORDER_H
#define INC_INPUT_RECORDER_H

#include "global.h"

#define INPUT_TAPE_IDLE    0
#define INPUT_TAPE_WRITING 1

// Maybe `RECORDER_PLAY`
#define INPUT_TAPE_READING 2

struct InputTapeState {
    /* 0x00 */ s32 readPos;
    /* 0x04 */ s32 writePos;
    /* 0x08 */ u8 mode;
};

void InputTape_RewindRecord(void);
void InputTape_RewindPlayback(void);
void InputTape_LoadPlayback(void);
u16 InputTape_ReadNext(void);
void InputTape_Append(u16);

#endif // INPUT_RECORDER_H
