#include "global.h"
#include "core.h"
#include "trig.h"

// TODO: Consistency!
#include "game/game.h"
#include "game/sa3/stage/stage.h"

#include "game/shared/stage/player.h"
#include "game/shared/stage/camera.h"
#include "game/shared/stage/screen_shake.h"

typedef struct {
    /* 0x00 */ s32 qAmplitude;
    /* 0x04 */ s32 qAmplitudeDecay;
    /* 0x08 */ s32 phaseStep;
    /* 0x0C */ s32 framesLeft;
    /* 0x10 */ u32 flags;
    /* 0x14 */ s32 phase;
} ScreenShakeState; /* size: 0x18 */

void ScreenShake_TaskOscillate(void);
static void ScreenShake_OnDestroy(struct TaskNode *);

void ScreenShake_TaskOscillate(void)
{
    ScreenShakeState *shake = TASK_PAYLOAD(gRunningTask);

    s32 factor;
    s32 shakeOffset;

    if (shake->framesLeft == 0 || shake->qAmplitude <= 0) {
        Tasks_Kill(gRunningTask);
        return;
    } else {
        struct CameraState *cam = &gCameraState;

        if (shake->flags & SHAKE_SOURCE_NOISE) {
            factor = ((u32)(LCG_NEXT_U32() << 15) >> 23) - 0xFF;
        } else {
            factor = SIN_AS_Q8(shake->phase);
        }

        shakeOffset = (shake->qAmplitude * factor) >> 16;

        switch (shake->flags & SHAKE_SIGN_MASK) {
            case SHAKE_SIGN_POS: {
                shakeOffset = +ABS(shakeOffset);
            } break;

            case SHAKE_SIGN_NEG: {
                shakeOffset = -ABS(shakeOffset);
            } break;
        }

        if (!(shake->flags & 0x20) || ((STAGE_ELAPSED_FRAMES & 0x1) == 0)) {
            if (shake->flags & SHAKE_AXIS_X) {
                cam->rumbleOffsetX = shakeOffset;
            }
            if (shake->flags & SHAKE_AXIS_Y) {
                cam->shakeOffsetY = shakeOffset;
            }
        }

        if (shake->framesLeft > 0)
            shake->framesLeft--;

        if (shake->qAmplitude > 0)
            shake->qAmplitude -= shake->qAmplitudeDecay;

        shake->phase = (shake->phase + shake->phaseStep) & TRIG_INDEX_MASK;
    }
}

struct TaskNode *ScreenShake_Start(u32 qAmplitude, u32 qAmplitudeDecay, u32 phaseStep, u32 framesLeft, u32 flags)
{
    struct TaskNode *t = Tasks_Spawn(ScreenShake_TaskOscillate, sizeof(ScreenShakeState), 0xEFF, 0, ScreenShake_OnDestroy);

    ScreenShakeState *shake = TASK_PAYLOAD(t);
    shake->qAmplitude = qAmplitude;
    shake->qAmplitudeDecay = qAmplitudeDecay;
    shake->phaseStep = phaseStep;
    shake->phase = 0;
    shake->framesLeft = framesLeft;
    shake->flags = flags;

    return t;
}

static void ScreenShake_OnDestroy(struct TaskNode *t)
{
    ScreenShakeState *shake = TASK_PAYLOAD(t);

    struct CameraState *cam = &gCameraState;

    if (shake->flags & SHAKE_AXIS_X) {
        cam->rumbleOffsetX = 0;
    }

    if (shake->flags & SHAKE_AXIS_Y) {
        cam->shakeOffsetY = 0;
    }
}
