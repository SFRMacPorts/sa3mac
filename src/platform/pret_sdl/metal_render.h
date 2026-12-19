#ifndef GUARD_METAL_RENDER_H
#define GUARD_METAL_RENDER_H

/* The Metal renderer (metal_render.m) and what it shares with sdl2.c. */

typedef struct {
    bool active;
    const uint8_t *src;
    uintptr_t dst;
    u32 size;
    u16 control;
} BgHdmaSnapshot;

/* The colours one OAM entry draws with (sdl2.c: SpriteColorsFor). */
typedef struct {
    u32 stamp;
    u32 picture;
    u16 list, look, stateLook, underwaterColors, underwaterLook;
    u8 water, masked;
    bool hasTrue;
    u16 c555[256];
    u32 rgba[256];
    u8 isTrue[256];
} SpriteColors;

/* sdl2.c */
extern const uint16_t bgMapSizes[4][2];
extern int sBgWidth, sBgHeight;
extern bool sBgNativeMode;
void StepBgHdmaLine(const BgHdmaSnapshot *snap, const uint8_t **srcPtr, uint16_t curHofs[4], uint16_t curVofs[4]);
void SpriteWaterChoice(u16 underwaterColors, u16 underwaterLook, u16 list, u16 *outList, u16 *outLook);
bool SpriteColorThrough(u32 rgba, u16 c555, bool exact555, const u16 looks[3], bool masked, u16 *out555, u32 *outRgba);
const SpriteColors *SpriteColorsFor(int i, const Picture *p, bool allowWater);
bool32 CharBoxes_SolidIn(s32 x, s32 y, u32 layer);

/* metal_render.m */
void GpuBeginFrame(bool separateBg, u8 parMask);
void GpuSetBlank(void);
void GpuRecordWorldLine(int line, s32 r2x, s32 r2y, s32 r3x, s32 r3y);
void GpuRecordBgPass(u8 parMask, const uint16_t *plttBefore, const uint16_t *plttAfter, int waterLine, const uint16_t initH[4],
                     const uint16_t initV[4], const BgHdmaSnapshot *hdma);
void GpuRenderFrame(void);
bool GpuReadbackWorld(uint32_t *out, int w, int h);
bool GpuReadbackHud(uint32_t *out, int w, int h);
bool GpuHudHasSprites(void);
uint16_t *GpuUiOverlay(void);
void GpuPresentWorld(const SDL_Rect *dst);
void GpuPresentHud(void);

#endif
