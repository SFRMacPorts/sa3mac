#include "global.h"
#include "core.h"
#include "game/screen_fade.h"

static inline void ScreenFade_LoadBlendRegs(ScreenFadeState *fade)
{
    if (fade->windowId != FADE_WINDOW_SLOT_0) {
        gDisplayControl |= DISPCNT_WIN1_ON;
        gWindowRegs[WINREG_WIN1H] = WIN_RANGE(0, DISPLAY_WIDTH);
        gWindowRegs[WINREG_WIN1V] = WIN_RANGE(0, DISPLAY_HEIGHT);
        gWindowRegs[WINREG_WININ] |= BLDCNT_TGT2_ALL;
        gWindowRegs[WINREG_WINOUT] |= (WINOUT_WIN01_OBJ | WINOUT_WIN01_BG_ALL);
    } else {
        gDisplayControl |= DISPCNT_WIN0_ON;
        gWindowRegs[WINREG_WIN0H] = WIN_RANGE(0, DISPLAY_WIDTH);
        gWindowRegs[WINREG_WIN0V] = WIN_RANGE(0, DISPLAY_HEIGHT);
        gWindowRegs[WINREG_WININ] |= BLDCNT_TGT1_ALL;
        gWindowRegs[WINREG_WINOUT] |= (WINOUT_WIN01_OBJ | WINOUT_WIN01_BG_ALL);
    }

    gBlendRegs.ctrlBits = fade->blendCtrlValue;
    gBlendRegs.alphaWeights = fade->blendAlphaValue;

    if (fade->flags & FADE_OPT_LIGHTEN) {
        gBlendRegs.fadeAmount = FIXED_8_8_TRUNC(fade->level);
    } else {
        gBlendRegs.fadeAmount = FADE_BRIGHTNESS_LIMIT - FIXED_8_8_TRUNC(fade->level);
    }

    if (gBlendRegs.fadeAmount >= FADE_BRIGHTNESS_LIMIT) {
        gBlendRegs.fadeAmount = FADE_BRIGHTNESS_LIMIT;
    }

    gBlendRegs.fadeAmount /= 2;
}

u8 ScreenFade_Advance(ScreenFadeState *fade)
{
    ScreenFade_LoadBlendRegs(fade);

    if (fade->level >= Q(32)) {
        fade->level = Q(32);

        if (fade->flags & FADE_OPT_LIGHTEN) {
            gBlendRegs.fadeAmount = 0x10;
        } else {
            gBlendRegs.fadeAmount = 0;
        }

        return FADE_STATE_DONE;
    } else {
        fade->level += fade->speed;

        if (fade->level >= Q_8_8(FADE_BRIGHTNESS_LIMIT)) {
            fade->level = Q_8_8(FADE_BRIGHTNESS_LIMIT);
        }

        return FADE_STATE_ACTIVE;
    }
}

// static
void ScreenFade_ApplyRegisters(ScreenFadeState *fade) { ScreenFade_LoadBlendRegs(fade); }
