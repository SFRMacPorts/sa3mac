#include <stdio.h>
#include <string.h>

#include "global.h"
#include "platform/shared/json_lite.h"
#include "platform/shared/platform_paths.h"
#include "platform/shared/settings.h"

UserSettings gUserSettings;

static const char *const kAudioBusKeys[5] = { "music", "sfx", "voice", "jingle", "master" };

void Settings_InitDefaults(void)
{
    memset(&gUserSettings, 0, sizeof(gUserSettings));
    gUserSettings.aspectRatio = ASPECT_16_9;
    gUserSettings.cameraZoom = 1.00f;
    gUserSettings.hudScaleMode = HUD_SCALE_FIXED_1X;
    gUserSettings.menuPillarbox = TRUE;
    gUserSettings.vsync = TRUE;
    gUserSettings.audioSmoothing = FALSE;
    for (int i = 0; i < 5; i++) {
        gUserSettings.audioBusVolume[i] = 1.0f;
        gUserSettings.audioBusMuted[i] = FALSE;
    }
    gUserSettings.fullscreen = FALSE;
    gUserSettings.controllerLeftStick = TRUE;
    gUserSettings.controllerDeadzone = 8000;
    gUserSettings.inputSchemaVersion = 2;

    InputConfig_ResetKbMouseDefaults(gUserSettings.kbMouseBinds);
    InputConfig_ResetPadDefaults(gUserSettings.padBinds);
}

void Settings_SyncFromVideoConfig(void)
{
    gUserSettings.aspectRatio = gAspectRatioMode;
    gUserSettings.cameraZoom = gCameraZoomTarget;
    gUserSettings.hudScaleMode = gHudScaleMode;
    gUserSettings.menuPillarbox = gMenuPillarbox;
}

static void ApplySettingsToVideoConfig(void)
{
    VideoConfig_SetMenuPillarbox(gUserSettings.menuPillarbox);
    VideoConfig_SetHudScaleMode(gUserSettings.hudScaleMode);
    VideoConfig_SetCameraZoom(gUserSettings.cameraZoom);
    VideoConfig_SetAspectRatio(gUserSettings.aspectRatio);
}

bool32 Settings_Load(void)
{
    char path[1088];
    JsonValue *root;

    Settings_InitDefaults();
    Platform_BuildPrefFilePath(path, sizeof(path), "settings.json");
    root = Json_ParseFile(path);
    if (root == NULL) {
        ApplySettingsToVideoConfig();
        return FALSE;
    }

    gUserSettings.aspectRatio = VideoConfig_ParseAspectRatioId(Json_GetString(root, "aspect_ratio", "16:9"));
    gUserSettings.cameraZoom = (f32)Json_GetNumber(root, "camera_zoom", 1.00);
    if (gUserSettings.cameraZoom < 0.50f)
        gUserSettings.cameraZoom = 0.50f;
    if (gUserSettings.cameraZoom > 2.00f)
        gUserSettings.cameraZoom = 2.00f;

    {
        const char *hudStr = Json_GetString(root, "hud_scale_mode", "fixed_1x");
        gUserSettings.hudScaleMode = (strcmp(hudStr, "scale_with_zoom") == 0) ? HUD_SCALE_WITH_ZOOM : HUD_SCALE_FIXED_1X;
    }

    gUserSettings.menuPillarbox = Json_GetBool(root, "menu_pillarbox", TRUE) ? TRUE : FALSE;
    gUserSettings.vsync = Json_GetBool(root, "vsync", TRUE) ? TRUE : FALSE;
    gUserSettings.audioSmoothing = Json_GetBool(root, "audio_smoothing", FALSE) ? TRUE : FALSE;
    gUserSettings.fullscreen = Json_GetBool(root, "fullscreen", FALSE) ? TRUE : FALSE;
    {
        JsonValue *buses = Json_Get(root, "audio_buses");
        if (buses != NULL && buses->type == JSON_OBJECT) {
            for (int i = 0; i < 5; i++) {
                JsonValue *bus = Json_Get(buses, kAudioBusKeys[i]);
                if (bus != NULL && bus->type == JSON_OBJECT) {
                    double v = Json_GetNumber(bus, "volume", 1.0);
                    gUserSettings.audioBusVolume[i] = (v >= 0.0 && v <= 1.0) ? (f32)v : 1.0f;
                    gUserSettings.audioBusMuted[i] = Json_GetBool(bus, "muted", FALSE) ? TRUE : FALSE;
                }
            }
        }
    }
    gUserSettings.controllerLeftStick = Json_GetBool(root, "controller_left_stick", TRUE) ? TRUE : FALSE;
    gUserSettings.controllerDeadzone = Json_GetInt(root, "controller_deadzone", 8000);
    if (gUserSettings.controllerDeadzone < 2000)
        gUserSettings.controllerDeadzone = 2000;
    if (gUserSettings.controllerDeadzone > 20000)
        gUserSettings.controllerDeadzone = 20000;

    {
        static const char *const kLegacyV1KbDefaults[INPUT_ACT_COUNT] = {
            "Up", "Down", "Left", "Right", "C", "X", "S", "D", "Return", "\\", "Space",
        };
        s32 schemaVer = Json_GetInt(root, "input_schema_version", 1);
        JsonValue *kbBinds = Json_Get(root, "keyboard_mouse_bindings");
        if (kbBinds != NULL && kbBinds->type == JSON_OBJECT) {
            for (int i = 0; i < INPUT_ACT_COUNT; i++) {
                const char *key = InputConfig_GetActionJsonKey((InputAction)i);
                const char *val = Json_GetString(kbBinds, key, NULL);
                if (val != NULL && val[0] != '\0') {
                    snprintf(gUserSettings.kbMouseBinds[i], sizeof(gUserSettings.kbMouseBinds[i]), "%s", val);
                }
            }
        }
        gUserSettings.inputSchemaVersion = schemaVer;
        if (schemaVer < 2) {
            bool32 isLegacy = TRUE;
            for (int i = 0; i < INPUT_ACT_COUNT; i++) {
                if (strcmp(gUserSettings.kbMouseBinds[i], kLegacyV1KbDefaults[i]) != 0) {
                    isLegacy = FALSE;
                    break;
                }
            }
            if (isLegacy) {
                InputConfig_ResetKbMouseDefaults(gUserSettings.kbMouseBinds);
            }
            gUserSettings.inputSchemaVersion = 2;
            schemaVer = -1; /* flag to save migrated schema */
        }
        (void)schemaVer;
    }

    {
        JsonValue *binds = Json_Get(root, "controller_bindings");
        if (binds != NULL && binds->type == JSON_OBJECT) {
            for (int i = 0; i < INPUT_ACT_COUNT; i++) {
                const char *key = InputConfig_GetActionJsonKey((InputAction)i);
                const char *val = Json_GetString(binds, key, NULL);
                if (val != NULL && val[0] != '\0') {
                    snprintf(gUserSettings.padBinds[i], sizeof(gUserSettings.padBinds[i]), "%s", val);
                }
            }
        }
    }

    {
        JsonValue *mods = Json_Get(root, "enabled_mods");
        gUserSettings.enabledModsCount = 0;
        if (mods != NULL && mods->type == JSON_ARRAY) {
            for (size_t i = 0; i < mods->count && gUserSettings.enabledModsCount < SETTINGS_MAX_ENABLED_MODS; i++) {
                if (mods->items[i] != NULL && mods->items[i]->type == JSON_STRING && mods->items[i]->strVal != NULL) {
                    snprintf(gUserSettings.enabledMods[gUserSettings.enabledModsCount],
                             sizeof(gUserSettings.enabledMods[0]), "%s", mods->items[i]->strVal);
                    gUserSettings.enabledModsCount++;
                }
            }
        }
    }

    bool32 needsMigrateSave = (Json_GetInt(root, "input_schema_version", 1) < 2);
    Json_Free(root);
    ApplySettingsToVideoConfig();
    if (needsMigrateSave) {
        Settings_Save();
    }
    return TRUE;
}

bool32 Settings_Save(void)
{
    char path[1088];
    JsonValue *root;
    JsonValue *binds;
    JsonValue *mods;
    bool32 ok;

    Settings_SyncFromVideoConfig();
    Platform_BuildPrefFilePath(path, sizeof(path), "settings.json");

    root = Json_NewObject();
    if (root == NULL) {
        return FALSE;
    }

    Json_ObjectSet(root, "aspect_ratio", Json_NewString(VideoConfig_GetAspectRatioId(gUserSettings.aspectRatio)));
    Json_ObjectSet(root, "camera_zoom", Json_NewNumber((double)gUserSettings.cameraZoom));
    Json_ObjectSet(root, "hud_scale_mode",
                   Json_NewString((gUserSettings.hudScaleMode == HUD_SCALE_WITH_ZOOM) ? "scale_with_zoom" : "fixed_1x"));
    Json_ObjectSet(root, "menu_pillarbox", Json_NewBool(gUserSettings.menuPillarbox));
    Json_ObjectSet(root, "vsync", Json_NewBool(gUserSettings.vsync));
    Json_ObjectSet(root, "audio_smoothing", Json_NewBool(gUserSettings.audioSmoothing));
    Json_ObjectSet(root, "fullscreen", Json_NewBool(gUserSettings.fullscreen));
    {
        JsonValue *buses = Json_NewObject();
        if (buses != NULL) {
            for (int i = 0; i < 5; i++) {
                JsonValue *bus = Json_NewObject();
                if (bus != NULL) {
                    Json_ObjectSet(bus, "volume", Json_NewNumber((double)gUserSettings.audioBusVolume[i]));
                    Json_ObjectSet(bus, "muted", Json_NewBool(gUserSettings.audioBusMuted[i]));
                    Json_ObjectSet(buses, kAudioBusKeys[i], bus);
                }
            }
            Json_ObjectSet(root, "audio_buses", buses);
        }
    }
    Json_ObjectSet(root, "controller_left_stick", Json_NewBool(gUserSettings.controllerLeftStick));
    Json_ObjectSet(root, "controller_deadzone", Json_NewNumber((double)gUserSettings.controllerDeadzone));
    Json_ObjectSet(root, "input_schema_version",
                   Json_NewNumber((double)(gUserSettings.inputSchemaVersion >= 2 ? gUserSettings.inputSchemaVersion : 2)));

    {
        JsonValue *kbBinds = Json_NewObject();
        if (kbBinds != NULL) {
            for (int i = 0; i < INPUT_ACT_COUNT; i++) {
                Json_ObjectSet(kbBinds, InputConfig_GetActionJsonKey((InputAction)i),
                               Json_NewString(gUserSettings.kbMouseBinds[i]));
            }
            Json_ObjectSet(root, "keyboard_mouse_bindings", kbBinds);
        }
    }

    binds = Json_NewObject();
    if (binds != NULL) {
        for (int i = 0; i < INPUT_ACT_COUNT; i++) {
            Json_ObjectSet(binds, InputConfig_GetActionJsonKey((InputAction)i), Json_NewString(gUserSettings.padBinds[i]));
        }
        Json_ObjectSet(root, "controller_bindings", binds);
    }

    mods = Json_NewArray();
    if (mods != NULL) {
        for (int i = 0; i < gUserSettings.enabledModsCount; i++) {
            Json_ArrayAppend(mods, Json_NewString(gUserSettings.enabledMods[i]));
        }
        Json_ObjectSet(root, "enabled_mods", mods);
    }

    ok = Json_WriteFile(root, path);
    Json_Free(root);
    return ok;
}
