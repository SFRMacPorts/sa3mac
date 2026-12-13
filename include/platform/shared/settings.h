#ifndef GUARD_PLATFORM_SHARED_SETTINGS_H
#define GUARD_PLATFORM_SHARED_SETTINGS_H

#include "gba/types.h"
#include "platform/shared/input_config.h"
#include "platform/shared/video_config.h"

#define SETTINGS_MAX_ENABLED_MODS 64

typedef struct {
    AspectRatioMode aspectRatio;
    f32 cameraZoom;
    HudScaleMode hudScaleMode;
    bool8 menuPillarbox;
    bool8 vsync;
    bool8 fullscreen;
    // Sampled sound: FALSE plays each stored sample as it is, like the original hardware (default);
    // TRUE interpolates between samples, which is smoother and duller.
    bool8 audioSmoothing;
    // Sound buses: music, sfx, voice, jingle, master (the order of ModAudioBus, master last).
    f32 audioBusVolume[5]; // 0 .. 1
    bool8 audioBusMuted[5];

    bool8 controllerLeftStick;
    s32 controllerDeadzone;
    char kbMouseBinds[INPUT_ACT_COUNT][32];
    char padBinds[INPUT_ACT_COUNT][32];

    char enabledMods[SETTINGS_MAX_ENABLED_MODS][128];
    int enabledModsCount;
    s32 inputSchemaVersion;
} UserSettings;

extern UserSettings gUserSettings;

void Settings_InitDefaults(void);
bool32 Settings_Load(void);
bool32 Settings_Save(void);
void Settings_SyncFromVideoConfig(void);

#endif // GUARD_PLATFORM_SHARED_SETTINGS_H
