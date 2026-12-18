#ifndef INC_GAME_SHARED_STAGE_SCREEN_SHAKE_H
#define INC_GAME_SHARED_STAGE_SCREEN_SHAKE_H

#include "global.h"
#include "task.h"

struct TaskNode *ScreenShake_Start(u32 qAmplitude, u32 qAmplitudeDecay, u32 phaseStep, u32 framesLeft, u32 flags);

#define SHAKE_SIGN_POS     0x1
#define SHAKE_SIGN_NEG     0x2
#define SHAKE_SIGN_MASK    0x3
#define SHAKE_SOURCE_NOISE 0x10
#define SHAKE_AXIS_X       0x40
#define SHAKE_AXIS_Y       0x80

#endif // INC_GAME_SHARED_STAGE_SCREEN_SHAKE_H
