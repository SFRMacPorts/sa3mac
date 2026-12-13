#include <math.h>
#include <string.h>

#include "global.h"
#include "core.h"
#include "platform/shared/video_config.h"
#include "platform/shared/mod_events.h"

extern void Camera_UpdateStageBgTargetTiles(void);

u16 gDisplayWidth = 426;
u16 gDisplayHeight = 240;
u16 gBaseDisplayWidth = 426;
u16 gBaseDisplayHeight = 240;
AspectRatioMode gAspectRatioMode = ASPECT_16_9;
bool8 gMenuPillarbox = TRUE;
bool8 gForceNativeViewport = FALSE;
bool8 gInGameplayStage = FALSE;
bool8 gInSpecialStage = FALSE;
bool8 gVideoConfigDirty = TRUE;

f32 gCameraZoomTarget = 1.00f;
f32 gCameraZoomCurrent = 1.00f;
HudScaleMode gHudScaleMode = HUD_SCALE_FIXED_1X;
bool8 gHudOamTaggingActive = FALSE;
u8 gParallaxBgMask = 0;
bool8 gIntroBg0Override = FALSE;
u8 gUiOverlayBgMask = 0;
bool8 gUiOverlayCenterY = FALSE;

static int sWindowWidth = 852;
static int sWindowHeight = 480;
static u16 sSavedDisplayWidth = 426;
static u16 sSavedDisplayHeight = 240;
static bool8 sInHudPass = FALSE;

u16 gExtendedStageMaps[2][EXTENDED_BG_MAP_TILES_W * EXTENDED_BG_MAP_TILES_H] = { 0 };
u8 gExtendedStageMapValid[2][EXTENDED_BG_MAP_TILES_W * EXTENDED_BG_MAP_TILES_H] = { 0 };

static const f32 sZoomPresets[] = { 0.50f, 0.65f, 0.75f, 1.00f, 1.25f, 1.50f, 2.00f };

static void UpdateBaseResolution(void)
{
    switch (gAspectRatioMode) {
        case ASPECT_3_2:
            gBaseDisplayWidth = 240;
            gBaseDisplayHeight = 160;
            break;
        case ASPECT_4_3:
            gBaseDisplayWidth = 320;
            gBaseDisplayHeight = 240;
            break;
        case ASPECT_16_10:
            gBaseDisplayWidth = 384;
            gBaseDisplayHeight = 240;
            break;
        case ASPECT_16_9:
            gBaseDisplayWidth = 426;
            gBaseDisplayHeight = 240;
            break;
        case ASPECT_21_9:
            gBaseDisplayWidth = 560;
            gBaseDisplayHeight = 240;
            break;
        case ASPECT_AUTO: {
            int w = 426;
            if (sWindowWidth > 0 && sWindowHeight > 0) {
                w = (int)lround(240.0 * (double)sWindowWidth / (double)sWindowHeight);
                w &= ~1;
                if (w < 240)
                    w = 240;
                if (w > 640)
                    w = 640;
            }
            gBaseDisplayWidth = (u16)w;
            gBaseDisplayHeight = 240;
            break;
        }
        default:
            gBaseDisplayWidth = 426;
            gBaseDisplayHeight = 240;
            break;
    }
}

void VideoConfig_Init(void)
{
    UpdateBaseResolution();
    VideoConfig_RecalculateViewport();
}

void VideoConfig_SetAspectRatio(AspectRatioMode mode)
{
    if (mode < 0 || mode >= ASPECT_COUNT) {
        mode = ASPECT_16_9;
    }
    gAspectRatioMode = mode;
    UpdateBaseResolution();
    VideoConfig_RecalculateViewport();
}

void VideoConfig_CycleAspectRatio(void)
{
    AspectRatioMode next = (AspectRatioMode)((gAspectRatioMode + 1) % ASPECT_COUNT);
    VideoConfig_SetAspectRatio(next);
}

void VideoConfig_OnWindowResized(int winW, int winH)
{
    if (winW > 0 && winH > 0) {
        sWindowWidth = winW;
        sWindowHeight = winH;
        if (gAspectRatioMode == ASPECT_AUTO) {
            UpdateBaseResolution();
            VideoConfig_RecalculateViewport();
        }
    }
}

void VideoConfig_SetInGameplayStage(bool8 inStage)
{
    bool8 normalized = inStage ? TRUE : FALSE;
    if (!normalized) {
        gParallaxBgMask = 0;
        gIntroBg0Override = FALSE;
        gUiOverlayBgMask = 0;
        gUiOverlayCenterY = FALSE;
    } else {
        gForceNativeViewport = FALSE;
        gInSpecialStage = FALSE;
    }
    if (gInGameplayStage != normalized) {
        if (normalized) {
            ModEvent_Screen("stage");
        } else {
            ModEvent_StageExit();
        }
        gInGameplayStage = normalized;
        VideoConfig_RecalculateViewport();
    }
}

void VideoConfig_SetInSpecialStage(bool8 inSpecial)
{
    bool8 normalized = inSpecial ? TRUE : FALSE;
    if (normalized) {
        gForceNativeViewport = FALSE;
    }
    if (normalized) {
        ModEvent_Screen("special_stage");
    }
    if (gInSpecialStage != normalized) {
        gInSpecialStage = normalized;
        VideoConfig_RecalculateViewport();
    }
}

void VideoConfig_SetMenuPillarbox(bool8 enable)
{
    bool8 normalized = enable ? TRUE : FALSE;
    if (gMenuPillarbox != normalized) {
        gMenuPillarbox = normalized;
        VideoConfig_RecalculateViewport();
    }
}

void VideoConfig_SetForceNativeViewport(bool8 force)
{
    bool8 normalized = force ? TRUE : FALSE;
    if (gForceNativeViewport != normalized) {
        gForceNativeViewport = normalized;
        VideoConfig_RecalculateViewport();
    }
}

void VideoConfig_RecalculateViewport(void)
{
    u16 newW;
    u16 newH;

    if (gForceNativeViewport || (!gInGameplayStage && !gInSpecialStage)) {
        newW = 240;
        newH = 160;
    } else if (gInSpecialStage) {
        newW = gBaseDisplayWidth;
        newH = gBaseDisplayHeight;
    } else {
        f32 zoom = gCameraZoomCurrent;
        int w;
        int h;

        if (zoom < 0.50f)
            zoom = 0.50f;
        if (zoom > 2.00f)
            zoom = 2.00f;

        w = (int)lroundf((f32)gBaseDisplayWidth / zoom);
        h = (int)lroundf((f32)gBaseDisplayHeight / zoom);
        w &= ~1;
        h &= ~1;

        if (w < 120)
            w = 120;
        if (w > MAX_DISPLAY_WIDTH)
            w = MAX_DISPLAY_WIDTH;
        if (h < 80)
            h = 80;
        if (h > MAX_DISPLAY_HEIGHT)
            h = MAX_DISPLAY_HEIGHT;

        newW = (u16)w;
        newH = (u16)h;
    }

    if (gDisplayWidth != newW || gDisplayHeight != newH) {
        gDisplayWidth = newW;
        gDisplayHeight = newH;
        gVideoConfigDirty = TRUE;
        if (gInGameplayStage) {
            Camera_UpdateStageBgTargetTiles();
        }
    }
}

const char *VideoConfig_GetAspectRatioName(AspectRatioMode mode)
{
    switch (mode) {
        case ASPECT_3_2:
            return "3:2 (240x160)";
        case ASPECT_4_3:
            return "4:3 (320x240)";
        case ASPECT_16_10:
            return "16:10 (384x240)";
        case ASPECT_16_9:
            return "16:9 (426x240)";
        case ASPECT_21_9:
            return "21:9 (560x240)";
        case ASPECT_AUTO:
            return "Auto (Window)";
        default:
            return "16:9 (426x240)";
    }
}

const char *VideoConfig_GetAspectRatioId(AspectRatioMode mode)
{
    switch (mode) {
        case ASPECT_3_2:
            return "3:2";
        case ASPECT_4_3:
            return "4:3";
        case ASPECT_16_10:
            return "16:10";
        case ASPECT_16_9:
            return "16:9";
        case ASPECT_21_9:
            return "21:9";
        case ASPECT_AUTO:
            return "auto";
        default:
            return "16:9";
    }
}

AspectRatioMode VideoConfig_ParseAspectRatioId(const char *id)
{
    if (id == NULL) {
        return ASPECT_16_9;
    }
    if (strcmp(id, "3:2") == 0)
        return ASPECT_3_2;
    if (strcmp(id, "4:3") == 0)
        return ASPECT_4_3;
    if (strcmp(id, "16:10") == 0)
        return ASPECT_16_10;
    if (strcmp(id, "16:9") == 0)
        return ASPECT_16_9;
    if (strcmp(id, "21:9") == 0)
        return ASPECT_21_9;
    if (strcmp(id, "auto") == 0)
        return ASPECT_AUTO;
    return ASPECT_16_9;
}

void VideoConfig_SetCameraZoom(f32 zoom)
{
    if (zoom < 0.50f)
        zoom = 0.50f;
    if (zoom > 2.00f)
        zoom = 2.00f;
    gCameraZoomTarget = zoom;
    if (!gInGameplayStage) {
        gCameraZoomCurrent = zoom;
    }
}

void VideoConfig_StepCameraZoom(int dir)
{
    int count = (int)(sizeof(sZoomPresets) / sizeof(sZoomPresets[0]));
    if (dir > 0) {
        for (int i = 0; i < count; i++) {
            if (sZoomPresets[i] > gCameraZoomTarget + 0.01f) {
                VideoConfig_SetCameraZoom(sZoomPresets[i]);
                return;
            }
        }
        VideoConfig_SetCameraZoom(sZoomPresets[count - 1]);
    } else if (dir < 0) {
        for (int i = count - 1; i >= 0; i--) {
            if (sZoomPresets[i] < gCameraZoomTarget - 0.01f) {
                VideoConfig_SetCameraZoom(sZoomPresets[i]);
                return;
            }
        }
        VideoConfig_SetCameraZoom(sZoomPresets[0]);
    }
}

void VideoConfig_ResetCameraZoom(void) { VideoConfig_SetCameraZoom(1.00f); }

void VideoConfig_TickCameraZoom(void)
{
    if (!gInGameplayStage) {
        gCameraZoomCurrent = gCameraZoomTarget;
        return;
    }

    f32 diff = gCameraZoomTarget - gCameraZoomCurrent;
    if (fabsf(diff) < 0.002f) {
        if (gCameraZoomCurrent != gCameraZoomTarget) {
            gCameraZoomCurrent = gCameraZoomTarget;
            VideoConfig_RecalculateViewport();
        }
        return;
    }

    gCameraZoomCurrent += diff * 0.2f;
    VideoConfig_RecalculateViewport();
}

void VideoConfig_SetHudScaleMode(HudScaleMode mode)
{
    gHudScaleMode = (mode == HUD_SCALE_WITH_ZOOM) ? HUD_SCALE_WITH_ZOOM : HUD_SCALE_FIXED_1X;
}

bool32 VideoConfig_IsHudOverlayActive(void)
{
    return (gInGameplayStage && gHudScaleMode == HUD_SCALE_FIXED_1X
            && (gDisplayWidth != gBaseDisplayWidth || gDisplayHeight != gBaseDisplayHeight));
}

void Platform_BeginHudPass(void)
{
    if (sInHudPass) {
        return;
    }
    if (VideoConfig_IsHudOverlayActive()) {
        sSavedDisplayWidth = gDisplayWidth;
        sSavedDisplayHeight = gDisplayHeight;
        gDisplayWidth = gBaseDisplayWidth;
        gDisplayHeight = gBaseDisplayHeight;
        gHudOamTaggingActive = TRUE;
        sInHudPass = TRUE;
    }
}

void Platform_EndHudPass(void)
{
    if (!sInHudPass) {
        return;
    }
    gDisplayWidth = sSavedDisplayWidth;
    gDisplayHeight = sSavedDisplayHeight;
    gHudOamTaggingActive = FALSE;
    sInHudPass = FALSE;
}

void VideoConfig_GetBgSrcRect(int dstW, int dstH, int *outX, int *outY, int *outW, int *outH)
{
    int w;
    int h;
    int x;
    int y;

    if (dstW <= 0 || dstH <= 0) {
        dstW = gBaseDisplayWidth;
        dstH = gBaseDisplayHeight;
    }
    if (dstW <= 0 || dstH <= 0) {
        dstW = BG_NATIVE_WIDTH;
        dstH = BG_NATIVE_HEIGHT;
    }

    if ((long long)dstW * BG_NATIVE_HEIGHT > (long long)dstH * BG_NATIVE_WIDTH) {
        w = BG_NATIVE_WIDTH;
        h = (int)lround((double)BG_NATIVE_WIDTH * (double)dstH / (double)dstW);
    } else if ((long long)dstW * BG_NATIVE_HEIGHT < (long long)dstH * BG_NATIVE_WIDTH) {
        h = BG_NATIVE_HEIGHT;
        w = (int)lround((double)BG_NATIVE_HEIGHT * (double)dstW / (double)dstH);
    } else {
        w = BG_NATIVE_WIDTH;
        h = BG_NATIVE_HEIGHT;
    }

    if (w < 1)
        w = 1;
    if (w > BG_NATIVE_WIDTH)
        w = BG_NATIVE_WIDTH;
    if (h < 1)
        h = 1;
    if (h > BG_NATIVE_HEIGHT)
        h = BG_NATIVE_HEIGHT;

    x = (BG_NATIVE_WIDTH - w) / 2;
    y = (BG_NATIVE_HEIGHT - h) / 2;

    if (outX != NULL)
        *outX = x;
    if (outY != NULL)
        *outY = y;
    if (outW != NULL)
        *outW = w;
    if (outH != NULL)
        *outH = h;
}

s32 VideoConfig_WorldYToBgY(s32 worldY)
{
    int bx, by, bw, bh;
    VideoConfig_GetBgSrcRect(gBaseDisplayWidth, gBaseDisplayHeight, &bx, &by, &bw, &bh);
    if (gDisplayHeight == 0) {
        return by;
    }
    return by + (s32)(((long long)worldY * (long long)bh) / (long long)gDisplayHeight);
}

void VideoConfig_GetUiOverlayOffset(int *outX, int *outY)
{
    int ox = ((int)gDisplayWidth - BG_NATIVE_WIDTH) / 2;
    int oy = gUiOverlayCenterY ? (((int)gDisplayHeight - BG_NATIVE_HEIGHT) / 2) : 0;
    if (outX != NULL)
        *outX = ox;
    if (outY != NULL)
        *outY = oy;
}

bool32 Platform_IsExtendedStageMap(const void *layoutVram)
{
    return (layoutVram == (const void *)gExtendedStageMaps[0] || layoutVram == (const void *)gExtendedStageMaps[1]);
}

u16 *Platform_GetExtendedStageMapByScreenBase(unsigned int screenBaseBlock)
{
    if (!gInGameplayStage) {
        return NULL;
    }
    if (screenBaseBlock == EXTENDED_BG_SCREENBASE_FRONT) {
        return gExtendedStageMaps[0];
    }
    if (screenBaseBlock == EXTENDED_BG_SCREENBASE_BACK) {
        return gExtendedStageMaps[1];
    }
    return NULL;
}

const u8 *Platform_GetExtendedStageMapValidByScreenBase(unsigned int screenBaseBlock)
{
    if (!gInGameplayStage) {
        return NULL;
    }
    if (screenBaseBlock == EXTENDED_BG_SCREENBASE_FRONT) {
        return gExtendedStageMapValid[0];
    }
    if (screenBaseBlock == EXTENDED_BG_SCREENBASE_BACK) {
        return gExtendedStageMapValid[1];
    }
    return NULL;
}
