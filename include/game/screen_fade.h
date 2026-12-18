#ifndef INC_GAME_SCREEN_FADE_H
#define INC_GAME_SCREEN_FADE_H

#include "global.h"

#define FADE_WINDOW_SLOT_0 0
#define FADE_WINDOW_SLOT_1 1

#define FADE_OPT_DARKEN         (0 << 0)
#define FADE_OPT_LIGHTEN        (1 << 0)
#define FADE_OPT_BIT1           (1 << 1)
#define FADE_OPT_HIGH_BYTE_MASK 0xFF00

#define FADE_STATE_ACTIVE 0
#define FADE_STATE_DONE   1

// NOTE: The GBA's internal brightness coefficient (BLDY)
//       only has a range of 0 to 16,
//       representing 0/16 to 16/16 of brightness.
//       Any value above 16 will just cap out at 16/16.
#define FADE_BRIGHTNESS_LIMIT 32

typedef struct {
    // TODO: Is this a bool16?
    /* 0x00 */ s16 windowId;
    /* 0x02 */ s16 flags;

    // ((flags & 0x1) == TRANSITION_LIGHTEN) =>
    //   Q_8_8( 0) = Dark
    //   Q_8_8(32) = Light
    //
    // ((flags & 0x1) == TRANSITION_DARKEN) =>
    //   Q_8_8( 0) = Light
    //   Q_8_8(32) = Dark
    /* 0x04 */ s16 level;
    /* 0x06 */ s16 speed;
    /* 0x08 */ s16 blendCtrlValue;
    /* 0x0A */ s16 blendAlphaValue;
} ScreenFadeState;

// Some sort of fade transition function?
extern u8 ScreenFade_Advance(ScreenFadeState *);
void ScreenFade_ApplyRegisters(ScreenFadeState *fade);

#endif // INC_GAME_SCREEN_FADE_H
