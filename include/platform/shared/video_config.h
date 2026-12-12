#ifndef GUARD_PLATFORM_SHARED_VIDEO_CONFIG_H
#define GUARD_PLATFORM_SHARED_VIDEO_CONFIG_H

#include "gba/types.h"

typedef enum {
    ASPECT_3_2 = 0,
    ASPECT_4_3,
    ASPECT_16_10,
    ASPECT_16_9,
    ASPECT_21_9,
    ASPECT_AUTO,
    ASPECT_COUNT,
} AspectRatioMode;

typedef enum {
    HUD_SCALE_FIXED_1X = 0,
    HUD_SCALE_WITH_ZOOM = 1,
} HudScaleMode;

extern u16 gDisplayWidth;
extern u16 gDisplayHeight;
extern u16 gBaseDisplayWidth;
extern u16 gBaseDisplayHeight;
extern AspectRatioMode gAspectRatioMode;
extern bool8 gMenuPillarbox;
extern bool8 gForceNativeViewport;
extern bool8 gInGameplayStage;
extern bool8 gInSpecialStage;
extern bool8 gVideoConfigDirty;
extern f32 gCameraZoomTarget;
extern f32 gCameraZoomCurrent;
extern HudScaleMode gHudScaleMode;

void VideoConfig_Init(void);
void VideoConfig_SetAspectRatio(AspectRatioMode mode);
void VideoConfig_CycleAspectRatio(void);
void VideoConfig_OnWindowResized(int winW, int winH);
void VideoConfig_SetInGameplayStage(bool8 inStage);
void VideoConfig_SetInSpecialStage(bool8 inSpecial);
void VideoConfig_SetMenuPillarbox(bool8 enable);
void VideoConfig_SetForceNativeViewport(bool8 force);
void VideoConfig_RecalculateViewport(void);
const char *VideoConfig_GetAspectRatioName(AspectRatioMode mode);
const char *VideoConfig_GetAspectRatioId(AspectRatioMode mode);
AspectRatioMode VideoConfig_ParseAspectRatioId(const char *id);

void VideoConfig_SetCameraZoom(f32 zoom);
void VideoConfig_StepCameraZoom(int dir);
void VideoConfig_ResetCameraZoom(void);
void VideoConfig_TickCameraZoom(void);
void VideoConfig_SetHudScaleMode(HudScaleMode mode);
bool32 VideoConfig_IsHudOverlayActive(void);
void Platform_BeginHudPass(void);
void Platform_EndHudPass(void);

#define BG_NATIVE_WIDTH  240
#define BG_NATIVE_HEIGHT 160

extern u8 gParallaxBgMask;
extern bool8 gIntroBg0Override;
extern u8 gUiOverlayBgMask;
extern bool8 gUiOverlayCenterY;

void VideoConfig_GetBgSrcRect(int dstW, int dstH, int *outX, int *outY, int *outW, int *outH);
s32 VideoConfig_WorldYToBgY(s32 worldY);
void VideoConfig_GetUiOverlayOffset(int *outX, int *outY);

#define EXTENDED_BG_MAP_TILES_W      256
#define EXTENDED_BG_MAP_TILES_H      128
#define EXTENDED_BG_SCREENBASE_FRONT 52
#define EXTENDED_BG_SCREENBASE_BACK  56

extern u16 gExtendedStageMaps[2][EXTENDED_BG_MAP_TILES_W * EXTENDED_BG_MAP_TILES_H];
extern u8 gExtendedStageMapValid[2][EXTENDED_BG_MAP_TILES_W * EXTENDED_BG_MAP_TILES_H];
bool32 Platform_IsExtendedStageMap(const void *layoutVram);
u16 *Platform_GetExtendedStageMapByScreenBase(unsigned int screenBaseBlock);
const u8 *Platform_GetExtendedStageMapValidByScreenBase(unsigned int screenBaseBlock);

#endif // GUARD_PLATFORM_SHARED_VIDEO_CONFIG_H
