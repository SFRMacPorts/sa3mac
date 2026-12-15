#ifndef GUARD_PLATFORM_SHARED_SETTINGS_H
#define GUARD_PLATFORM_SHARED_SETTINGS_H

#include "gba/types.h"
#include "platform/shared/input_config.h"
#include "platform/shared/video_config.h"

typedef struct {
    AspectRatioMode aspectRatio;
    f32 cameraZoom;
    HudScaleMode hudScaleMode;
    bool8 menuPillarbox;
    bool8 vsync;
    bool8 fullscreen;
    // Sound buses: music, sfx, voice, jingle, master (the order of ModAudioBus, master last).
    f32 audioBusVolume[5]; // 0 .. 1
    bool8 audioBusMuted[5];

    bool8 controllerLeftStick;
    s32 controllerDeadzone;
    char kbMouseBinds[INPUT_ACT_COUNT][32];
    char padBinds[INPUT_ACT_COUNT][32];

    s32 inputSchemaVersion;
} UserSettings;

extern UserSettings gUserSettings;

void Settings_InitDefaults(void);
bool32 Settings_Load(void);
bool32 Settings_Save(void);
void Settings_SyncFromVideoConfig(void);

/* The enabled mods the settings file lists (the fallback when mods_order.json is missing). The
 * list is sized by its entries, up to 65,535. It is kept outside UserSettings, so a copy of
 * gUserSettings (a check that puts the settings back) does not share or lose it; Settings_Load
 * reads it again, Settings_InitDefaults leaves it alone. */
int Settings_EnabledModCount(void);
const char *Settings_EnabledMod(int index); /* "" out of range */
void Settings_ClearEnabledMods(void);
bool32 Settings_AddEnabledMod(const char *id); /* FALSE past the ceiling (an error in the console) */

#endif // GUARD_PLATFORM_SHARED_SETTINGS_H
