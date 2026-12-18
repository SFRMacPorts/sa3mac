#ifndef INC_GAME_SHARED_STAGE_WATER_EFFECTS_H
#define INC_GAME_SHARED_STAGE_WATER_EFFECTS_H

#include "core.h"

#define WATER_RUN_SUPPORTED TRUE

// Additional "palette memory". Statically alloced in SA1!
typedef struct WaterPaletteStore {
    ColorBits shadowPals[32][16];
} WaterPaletteStore;

typedef struct {
    /* 0x00 */ bool8 isActive;
    /* 0x00 */ int_vcount latchedSurfaceScanline;
    /* 0x01 */ int_vcount surfaceScanline;
    /* 0x03 */ int_vcount pad03;
    /* 0x02|0x04 */ s16 surfaceY;
    /* 0x04|0x06 */ s16 goalSurfaceY;
    /* 0x08|0x08 */ u32 flags;
    /* 0x0C|0x0C */ u32 tintPair;
    /* 0x10 */ struct TaskNode *t; /* -> WaterPaletteStore |  size: SA1: 0x00, SA2: 0x400, SA3: *unused* */
    /* 0x14 */ SpriteInstance s;
    /* 0x3C */ WaterPaletteStore palStore;
} WaterEffectState;

extern WaterEffectState gWater;

#if (WATER_RUN_SUPPORTED)
void CreateRunOnWaterEffect(void);
#endif // WATER_RUN_SUPPORTED

struct TaskNode *CreateWaterfallSurfaceHitEffect(s32 x, s32 y);
void LoadPalette423Anim(void);

#endif // INC_GAME_SHARED_STAGE_WATER_EFFECTS_H
