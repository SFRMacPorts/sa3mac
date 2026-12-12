#ifndef GUARD_PLATFORM_SHARED_MOD_API_H
#define GUARD_PLATFORM_SHARED_MOD_API_H

#include "gba/types.h"

#define SA3_MOD_API_VERSION 1

typedef void (*SA3ModFrameUpdateFn)(void *userData);
typedef void (*SA3ModStageLoadFn)(u16 levelId, void *userData);
typedef void (*SA3ModPlayerUpdateFn)(void *player, void *userData);
typedef void (*SA3ModHUDRenderFn)(void *sdlRenderer, u16 w, u16 h, void *userData);

typedef struct SA3ModAPI {
    u32 apiVersion;

    void *players;
    void *camera;
    void *stageData;
    void *saveGame;

    void (*RegisterOnFrameUpdate)(SA3ModFrameUpdateFn cb, void *userData);
    void (*RegisterOnStageLoad)(SA3ModStageLoadFn cb, void *userData);
    void (*RegisterOnPlayerUpdate)(SA3ModPlayerUpdateFn cb, void *userData);
    void (*RegisterOnHUDRender)(SA3ModHUDRenderFn cb, void *userData);

    bool32 (*RegisterAssetOverride)(const char *assetKey, const char *filePath);
    void (*PlaySong)(u16 songId, u16 playerIndex);
    void (*SetCameraZoom)(f32 zoom);
    void (*SetAspectRatio)(int aspectMode);
    void (*Log)(const char *modId, const char *fmt, ...);
} SA3ModAPI;

typedef bool32 (*SA3ModInitFn)(const SA3ModAPI *api);
typedef void (*SA3ModShutdownFn)(void);

#endif // GUARD_PLATFORM_SHARED_MOD_API_H
