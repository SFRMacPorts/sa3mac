#include <ctype.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include "global.h"
#include "platform/shared/input_config.h"
#include "platform/shared/settings.h"

#define INPUT_MAX_CONTROLLERS 4
#define INPUT_WHEEL_HOLD_FRAMES 4
#define INPUT_TRIGGER_THRESHOLD 10000
#define INPUT_CAPTURE_TRIGGER_THRESHOLD 16000
#define INPUT_MAX_RAW_BUTTONS 32

typedef struct {
    const char *label;
    const char *jsonKey;
    u16 gbaMask;
    const char *defaultKbMouse;
    const char *defaultPad;
} InputActionInfo;

static const InputActionInfo sActionTable[INPUT_ACT_COUNT] = {
    { "Up",          "up",           DPAD_UP,       "W",           "dpup" },
    { "Down",        "down",         DPAD_DOWN,     "S",           "dpdown" },
    { "Left",        "left",         DPAD_LEFT,     "A",           "dpleft" },
    { "Right",       "right",        DPAD_RIGHT,    "D",           "dpright" },
    { "A (Jump)",    "a",            A_BUTTON,      "J",           "a" },
    { "B (Action)",  "b",            B_BUTTON,      "K",           "b" },
    { "L (Special)", "l",            L_BUTTON,      "Q",           "leftshoulder" },
    { "R (Partner)", "r",            R_BUTTON,      "E",           "rightshoulder" },
    { "Start",       "start",        START_BUTTON,  "Return",      "start" },
    { "Select",      "select",       SELECT_BUTTON, "Right Shift", "back" },
    { "Fast Fwd",    "fast_forward", 0,             "Space",       "None" },
};

static SDL_GameController *sControllers[INPUT_MAX_CONTROLLERS];
static SDL_JoystickID sControllerIds[INPUT_MAX_CONTROLLERS];
static SDL_Joystick *sRawJoysticks[INPUT_MAX_CONTROLLERS];
static SDL_JoystickID sRawJoystickIds[INPUT_MAX_CONTROLLERS];

#define MAX_HELD_KEYS 64
static SDL_Keycode sHeldKeys[MAX_HELD_KEYS];
static int sHeldKeyCount = 0;
static u16 sSuppressedGbaButtons = 0;
static u32 sMouseButtonMask = 0;
static int sWheelUpFrames = 0;
static int sWheelDownFrames = 0;
static u16 sLatchedGbaMask = 0;

/* Snapshot used by interactive gamepad capture so already-held buttons don't trigger immediately */
static u32 sCaptureBasePadBtns[INPUT_MAX_CONTROLLERS];
static u8 sCaptureBaseTriggers[INPUT_MAX_CONTROLLERS];
static u32 sCaptureBaseRawBtns[INPUT_MAX_CONTROLLERS];
static bool8 sLastInputWasGamepad = FALSE;

const char *InputConfig_GetActionLabel(InputAction act)
{
    if (act < 0 || act >= INPUT_ACT_COUNT) {
        return "";
    }
    return sActionTable[act].label;
}

const char *InputConfig_GetActionJsonKey(InputAction act)
{
    if (act < 0 || act >= INPUT_ACT_COUNT) {
        return "";
    }
    return sActionTable[act].jsonKey;
}

u16 InputConfig_GetActionGbaMask(InputAction act)
{
    if (act < 0 || act >= INPUT_ACT_COUNT) {
        return 0;
    }
    return sActionTable[act].gbaMask;
}

void InputConfig_ResetKbMouseDefaults(char binds[INPUT_ACT_COUNT][32])
{
    for (int i = 0; i < INPUT_ACT_COUNT; i++) {
        snprintf(binds[i], 32, "%s", sActionTable[i].defaultKbMouse);
    }
}

void InputConfig_ResetPadDefaults(char binds[INPUT_ACT_COUNT][32])
{
    for (int i = 0; i < INPUT_ACT_COUNT; i++) {
        snprintf(binds[i], 32, "%s", sActionTable[i].defaultPad);
    }
}

void InputConfig_FormatKey(SDL_Keycode key, char *outBuf, size_t outSize)
{
    if (key == SDLK_UNKNOWN) {
        snprintf(outBuf, outSize, "None");
        return;
    }
    const char *name = SDL_GetKeyName(key);
    if (name == NULL || name[0] == '\0') {
        snprintf(outBuf, outSize, "None");
        return;
    }
    snprintf(outBuf, outSize, "%s", name);
}

void InputConfig_FormatMouseButton(u8 button, char *outBuf, size_t outSize)
{
    switch (button) {
        case SDL_BUTTON_LEFT:
            snprintf(outBuf, outSize, "Mouse Left");
            break;
        case SDL_BUTTON_MIDDLE:
            snprintf(outBuf, outSize, "Mouse Middle");
            break;
        case SDL_BUTTON_RIGHT:
            snprintf(outBuf, outSize, "Mouse Right");
            break;
        case SDL_BUTTON_X1:
            snprintf(outBuf, outSize, "Mouse X1");
            break;
        case SDL_BUTTON_X2:
            snprintf(outBuf, outSize, "Mouse X2");
            break;
        default:
            snprintf(outBuf, outSize, "Mouse %u", (unsigned)button);
            break;
    }
}

void InputConfig_FormatMouseWheel(s32 wheelY, char *outBuf, size_t outSize)
{
    if (wheelY > 0) {
        snprintf(outBuf, outSize, "Mouse Wheel Up");
    } else if (wheelY < 0) {
        snprintf(outBuf, outSize, "Mouse Wheel Down");
    } else {
        snprintf(outBuf, outSize, "None");
    }
}

void InputConfig_FormatPadButton(SDL_GameControllerButton btn, char *outBuf, size_t outSize)
{
    const char *s = SDL_GameControllerGetStringForButton(btn);
    if (s == NULL || s[0] == '\0') {
        snprintf(outBuf, outSize, "None");
        return;
    }
    snprintf(outBuf, outSize, "%s", s);
}

void InputConfig_FormatPadTrigger(SDL_GameControllerAxis axis, char *outBuf, size_t outSize)
{
    if (axis == SDL_CONTROLLER_AXIS_TRIGGERLEFT) {
        snprintf(outBuf, outSize, "lefttrigger");
    } else if (axis == SDL_CONTROLLER_AXIS_TRIGGERRIGHT) {
        snprintf(outBuf, outSize, "righttrigger");
    } else {
        snprintf(outBuf, outSize, "None");
    }
}

void InputConfig_FormatJoyButton(int buttonIndex, char *outBuf, size_t outSize)
{
    if (buttonIndex < 0) {
        snprintf(outBuf, outSize, "None");
        return;
    }
    snprintf(outBuf, outSize, "joybtn:%d", buttonIndex);
}

static bool32 StrEqNoCase(const char *a, const char *b)
{
    if (a == NULL || b == NULL) {
        return FALSE;
    }
    while (*a && *b) {
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) {
            return FALSE;
        }
        a++;
        b++;
    }
    return (*a == '\0' && *b == '\0') ? TRUE : FALSE;
}

static bool32 IsKbMouseBindUnset(const char *bindStr)
{
    return (bindStr == NULL || bindStr[0] == '\0' || StrEqNoCase(bindStr, "None")) ? TRUE : FALSE;
}

static int ParseMouseButtonBind(const char *bindStr)
{
    if (StrEqNoCase(bindStr, "Mouse Left"))
        return SDL_BUTTON_LEFT;
    if (StrEqNoCase(bindStr, "Mouse Middle"))
        return SDL_BUTTON_MIDDLE;
    if (StrEqNoCase(bindStr, "Mouse Right"))
        return SDL_BUTTON_RIGHT;
    if (StrEqNoCase(bindStr, "Mouse X1"))
        return SDL_BUTTON_X1;
    if (StrEqNoCase(bindStr, "Mouse X2"))
        return SDL_BUTTON_X2;
    if (strncmp(bindStr, "Mouse ", 6) == 0 && isdigit((unsigned char)bindStr[6])) {
        int b = atoi(bindStr + 6);
        if (b >= 1 && b <= 31) {
            return b;
        }
    }
    return 0;
}

static int ParseMouseWheelBind(const char *bindStr)
{
    if (StrEqNoCase(bindStr, "Mouse Wheel Up"))
        return 1;
    if (StrEqNoCase(bindStr, "Mouse Wheel Down"))
        return -1;
    return 0;
}

static SDL_Keycode ParseKeyBind(const char *bindStr)
{
    if (IsKbMouseBindUnset(bindStr) || ParseMouseButtonBind(bindStr) != 0 || ParseMouseWheelBind(bindStr) != 0) {
        return SDLK_UNKNOWN;
    }
    return SDL_GetKeyFromName(bindStr);
}

static bool32 IsHeldKey(SDL_Keycode key)
{
    if (key == SDLK_UNKNOWN) {
        return FALSE;
    }
    for (int i = 0; i < sHeldKeyCount; i++) {
        if (sHeldKeys[i] == key) {
            return TRUE;
        }
    }
    return FALSE;
}

static bool32 IsKbMouseBindActive(const char *bindStr)
{
    if (IsKbMouseBindUnset(bindStr)) {
        return FALSE;
    }
    int mb = ParseMouseButtonBind(bindStr);
    if (mb > 0) {
        return (sMouseButtonMask & (1u << mb)) ? TRUE : FALSE;
    }
    int mw = ParseMouseWheelBind(bindStr);
    if (mw > 0) {
        return (sWheelUpFrames > 0) ? TRUE : FALSE;
    }
    if (mw < 0) {
        return (sWheelDownFrames > 0) ? TRUE : FALSE;
    }
    SDL_Keycode key = ParseKeyBind(bindStr);
    return IsHeldKey(key);
}

static bool32 IsPadBindActiveOnDevices(const char *bindStr)
{
    if (bindStr == NULL || bindStr[0] == '\0' || StrEqNoCase(bindStr, "None")) {
        return FALSE;
    }

    if (StrEqNoCase(bindStr, "lefttrigger")) {
        for (int i = 0; i < INPUT_MAX_CONTROLLERS; i++) {
            if (sControllers[i] != NULL
                && SDL_GameControllerGetAxis(sControllers[i], SDL_CONTROLLER_AXIS_TRIGGERLEFT) > INPUT_TRIGGER_THRESHOLD) {
                return TRUE;
            }
        }
        return FALSE;
    }

    if (StrEqNoCase(bindStr, "righttrigger")) {
        for (int i = 0; i < INPUT_MAX_CONTROLLERS; i++) {
            if (sControllers[i] != NULL
                && SDL_GameControllerGetAxis(sControllers[i], SDL_CONTROLLER_AXIS_TRIGGERRIGHT) > INPUT_TRIGGER_THRESHOLD) {
                return TRUE;
            }
        }
        return FALSE;
    }

    if (strncmp(bindStr, "joybtn:", 7) == 0) {
        int btnIdx = atoi(bindStr + 7);
        if (btnIdx >= 0) {
            for (int i = 0; i < INPUT_MAX_CONTROLLERS; i++) {
                if (sRawJoysticks[i] != NULL && btnIdx < SDL_JoystickNumButtons(sRawJoysticks[i])
                    && SDL_JoystickGetButton(sRawJoysticks[i], btnIdx) != 0) {
                    return TRUE;
                }
            }
        }
        return FALSE;
    }

    SDL_GameControllerButton btn = SDL_GameControllerGetButtonFromString(bindStr);
    if (btn != SDL_CONTROLLER_BUTTON_INVALID) {
        for (int i = 0; i < INPUT_MAX_CONTROLLERS; i++) {
            if (sControllers[i] != NULL && SDL_GameControllerGetButton(sControllers[i], btn) != 0) {
                return TRUE;
            }
        }
    }
    return FALSE;
}

static void CloseControllerSlot(int slot)
{
    if (sControllers[slot] != NULL) {
        SDL_GameControllerClose(sControllers[slot]);
        sControllers[slot] = NULL;
    }
    sControllerIds[slot] = -1;
}

static void CloseRawJoystickSlot(int slot)
{
    if (sRawJoysticks[slot] != NULL) {
        SDL_JoystickClose(sRawJoysticks[slot]);
        sRawJoysticks[slot] = NULL;
    }
    sRawJoystickIds[slot] = -1;
}

static void TryOpenDeviceIndex(int deviceIndex)
{
    if (SDL_IsGameController(deviceIndex)) {
        SDL_GameController *ctrl = SDL_GameControllerOpen(deviceIndex);
        if (ctrl == NULL) {
            return;
        }
        SDL_JoystickID id = SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(ctrl));
        for (int i = 0; i < INPUT_MAX_CONTROLLERS; i++) {
            if (sControllers[i] != NULL && sControllerIds[i] == id) {
                SDL_GameControllerClose(ctrl);
                return;
            }
        }
        /* Remove from raw list if previously opened as raw joystick */
        for (int i = 0; i < INPUT_MAX_CONTROLLERS; i++) {
            if (sRawJoysticks[i] != NULL && sRawJoystickIds[i] == id) {
                CloseRawJoystickSlot(i);
            }
        }
        for (int i = 0; i < INPUT_MAX_CONTROLLERS; i++) {
            if (sControllers[i] == NULL) {
                sControllers[i] = ctrl;
                sControllerIds[i] = id;
                return;
            }
        }
        SDL_GameControllerClose(ctrl);
    } else {
        SDL_Joystick *joy = SDL_JoystickOpen(deviceIndex);
        if (joy == NULL) {
            return;
        }
        SDL_JoystickID id = SDL_JoystickInstanceID(joy);
        for (int i = 0; i < INPUT_MAX_CONTROLLERS; i++) {
            if (sControllers[i] != NULL && sControllerIds[i] == id) {
                SDL_JoystickClose(joy);
                return;
            }
            if (sRawJoysticks[i] != NULL && sRawJoystickIds[i] == id) {
                SDL_JoystickClose(joy);
                return;
            }
        }
        for (int i = 0; i < INPUT_MAX_CONTROLLERS; i++) {
            if (sRawJoysticks[i] == NULL) {
                sRawJoysticks[i] = joy;
                sRawJoystickIds[i] = id;
                return;
            }
        }
        SDL_JoystickClose(joy);
    }
}

void Input_Init(void)
{
    sSuppressedGbaButtons = 0;
    for (int i = 0; i < INPUT_MAX_CONTROLLERS; i++) {
        sControllers[i] = NULL;
        sControllerIds[i] = -1;
        sRawJoysticks[i] = NULL;
        sRawJoystickIds[i] = -1;
    }
    Input_ClearTransientState();

    SDL_GameControllerEventState(SDL_ENABLE);
    SDL_JoystickEventState(SDL_ENABLE);

    int count = SDL_NumJoysticks();
    for (int i = 0; i < count; i++) {
        TryOpenDeviceIndex(i);
    }
}

void Input_Shutdown(void)
{
    for (int i = 0; i < INPUT_MAX_CONTROLLERS; i++) {
        CloseControllerSlot(i);
        CloseRawJoystickSlot(i);
    }
    Input_ClearTransientState();
}

void Input_HandleDeviceEvent(const SDL_Event *ev)
{
    if (ev == NULL) {
        return;
    }

    switch (ev->type) {
        case SDL_CONTROLLERDEVICEADDED:
            TryOpenDeviceIndex(ev->cdevice.which);
            break;
        case SDL_CONTROLLERDEVICEREMOVED:
            for (int i = 0; i < INPUT_MAX_CONTROLLERS; i++) {
                if (sControllers[i] != NULL && sControllerIds[i] == ev->cdevice.which) {
                    CloseControllerSlot(i);
                }
            }
            break;
        case SDL_JOYDEVICEADDED:
            if (!SDL_IsGameController(ev->jdevice.which)) {
                TryOpenDeviceIndex(ev->jdevice.which);
            }
            break;
        case SDL_JOYDEVICEREMOVED:
            for (int i = 0; i < INPUT_MAX_CONTROLLERS; i++) {
                if (sRawJoysticks[i] != NULL && sRawJoystickIds[i] == ev->jdevice.which) {
                    CloseRawJoystickSlot(i);
                }
            }
            break;
    }
}

void Input_HandleKeyEvent(SDL_Keycode key, bool32 pressed)
{
    if (key == SDLK_UNKNOWN) {
        return;
    }
    if (pressed) {
        sLastInputWasGamepad = FALSE;
        for (int i = 0; i < sHeldKeyCount; i++) {
            if (sHeldKeys[i] == key) {
                return;
            }
        }
        if (sHeldKeyCount < MAX_HELD_KEYS) {
            sHeldKeys[sHeldKeyCount++] = key;
        }
        for (int i = 0; i < INPUT_ACT_COUNT; i++) {
            if (sActionTable[i].gbaMask != 0 && ParseKeyBind(gUserSettings.kbMouseBinds[i]) == key) {
                sLatchedGbaMask |= sActionTable[i].gbaMask;
            }
        }
    } else {
        for (int i = 0; i < sHeldKeyCount; i++) {
            if (sHeldKeys[i] == key) {
                sHeldKeys[i] = sHeldKeys[--sHeldKeyCount];
                break;
            }
        }
    }
}

void Input_HandleMouseButtonEvent(u8 button, bool32 pressed)
{
    if (button >= 1 && button <= 31) {
        if (pressed) {
            sLastInputWasGamepad = FALSE;
            sMouseButtonMask |= (1u << button);
            for (int i = 0; i < INPUT_ACT_COUNT; i++) {
                if (sActionTable[i].gbaMask != 0 && ParseMouseButtonBind(gUserSettings.kbMouseBinds[i]) == (int)button) {
                    sLatchedGbaMask |= sActionTable[i].gbaMask;
                }
            }
        } else {
            sMouseButtonMask &= ~(1u << button);
        }
    }
}

bool32 Input_HandleMouseWheelEvent(s32 wheelY)
{
    bool32 bound = FALSE;
    int dir = (wheelY > 0) ? 1 : (wheelY < 0 ? -1 : 0);
    if (dir == 0) {
        return FALSE;
    }

    for (int i = 0; i < INPUT_ACT_COUNT; i++) {
        if (ParseMouseWheelBind(gUserSettings.kbMouseBinds[i]) == dir) {
            bound = TRUE;
            break;
        }
    }
    if (bound) {
        if (dir > 0) {
            sWheelUpFrames = INPUT_WHEEL_HOLD_FRAMES;
        } else {
            sWheelDownFrames = INPUT_WHEEL_HOLD_FRAMES;
        }
    }
    return bound;
}

bool32 Input_IsKeyBoundToAction(SDL_Keycode key)
{
    if (key == SDLK_UNKNOWN) {
        return FALSE;
    }
    for (int i = 0; i < INPUT_ACT_COUNT; i++) {
        if (ParseKeyBind(gUserSettings.kbMouseBinds[i]) == key) {
            return TRUE;
        }
    }
    return FALSE;
}

bool32 Input_IsKeyBoundToActionId(SDL_Keycode key, InputAction act)
{
    if (key == SDLK_UNKNOWN || act < 0 || act >= INPUT_ACT_COUNT) {
        return FALSE;
    }
    return (ParseKeyBind(gUserSettings.kbMouseBinds[act]) == key) ? TRUE : FALSE;
}

void Input_ClearTransientState(void)
{
    sHeldKeyCount = 0;
    sMouseButtonMask = 0;
    sWheelUpFrames = 0;
    sWheelDownFrames = 0;
    sLatchedGbaMask = 0;
}

void Input_SuppressButtonsUntilReleased(u16 gbaMask) { sSuppressedGbaButtons |= gbaMask; }

void Input_TickFrame(void)
{
    sLatchedGbaMask = 0;
    if (sWheelUpFrames > 0) {
        sWheelUpFrames--;
    }
    if (sWheelDownFrames > 0) {
        sWheelDownFrames--;
    }
}

static s32 GetEffectiveDeadzone(void)
{
    s32 dz = gUserSettings.controllerDeadzone;
    if (dz < 2000)
        dz = 2000;
    if (dz > 20000)
        dz = 20000;
    return dz;
}

u16 Input_GetGbaKeyMask(void)
{
    u16 mask = sLatchedGbaMask;
    u16 padMask = 0;
    s32 deadzone = GetEffectiveDeadzone();

    for (int i = 0; i < INPUT_ACT_COUNT; i++) {
        u16 gbaBit = sActionTable[i].gbaMask;
        if (gbaBit == 0) {
            continue;
        }
        if (IsKbMouseBindActive(gUserSettings.kbMouseBinds[i])) {
            mask |= gbaBit;
        }
        if (IsPadBindActiveOnDevices(gUserSettings.padBinds[i])) {
            mask |= gbaBit;
            padMask |= gbaBit;
        }
    }

    if (gUserSettings.controllerLeftStick) {
        for (int i = 0; i < INPUT_MAX_CONTROLLERS; i++) {
            if (sControllers[i] != NULL) {
                Sint16 ax = SDL_GameControllerGetAxis(sControllers[i], SDL_CONTROLLER_AXIS_LEFTX);
                Sint16 ay = SDL_GameControllerGetAxis(sControllers[i], SDL_CONTROLLER_AXIS_LEFTY);
                if (ay < -deadzone)
                    padMask |= DPAD_UP;
                if (ay > deadzone)
                    padMask |= DPAD_DOWN;
                if (ax < -deadzone)
                    padMask |= DPAD_LEFT;
                if (ax > deadzone)
                    padMask |= DPAD_RIGHT;
            }
        }
    }

    /* Fallback D-pad hat + left stick for raw non-GameController joysticks */
    for (int i = 0; i < INPUT_MAX_CONTROLLERS; i++) {
        SDL_Joystick *joy = sRawJoysticks[i];
        if (joy == NULL) {
            continue;
        }
        if (SDL_JoystickNumHats(joy) > 0) {
            Uint8 hat = SDL_JoystickGetHat(joy, 0);
            if (hat & SDL_HAT_UP)
                padMask |= DPAD_UP;
            if (hat & SDL_HAT_DOWN)
                padMask |= DPAD_DOWN;
            if (hat & SDL_HAT_LEFT)
                padMask |= DPAD_LEFT;
            if (hat & SDL_HAT_RIGHT)
                padMask |= DPAD_RIGHT;
        }
        if (gUserSettings.controllerLeftStick && SDL_JoystickNumAxes(joy) >= 2) {
            Sint16 ax = SDL_JoystickGetAxis(joy, 0);
            Sint16 ay = SDL_JoystickGetAxis(joy, 1);
            if (ay < -deadzone)
                padMask |= DPAD_UP;
            if (ay > deadzone)
                padMask |= DPAD_DOWN;
            if (ax < -deadzone)
                padMask |= DPAD_LEFT;
            if (ax > deadzone)
                padMask |= DPAD_RIGHT;
        }
    }

    if (padMask != 0) {
        mask |= padMask;
        sLastInputWasGamepad = TRUE;
    }

    sSuppressedGbaButtons &= mask;
    return (u16)(mask & ~sSuppressedGbaButtons);
}

bool32 Input_IsFastForwardActive(void)
{
    if (IsKbMouseBindActive(gUserSettings.kbMouseBinds[INPUT_ACT_FAST_FORWARD])) {
        return TRUE;
    }
    if (IsPadBindActiveOnDevices(gUserSettings.padBinds[INPUT_ACT_FAST_FORWARD])) {
        return TRUE;
    }
    return FALSE;
}

int Input_GetConnectedControllerCount(void)
{
    int n = 0;
    for (int i = 0; i < INPUT_MAX_CONTROLLERS; i++) {
        if (sControllers[i] != NULL)
            n++;
        if (sRawJoysticks[i] != NULL)
            n++;
    }
    return n;
}

SDL_GameController *Input_GetPrimaryController(void)
{
    for (int i = 0; i < INPUT_MAX_CONTROLLERS; i++) {
        if (sControllers[i] != NULL) {
            return sControllers[i];
        }
    }
    return NULL;
}

void Input_GetControllerSummary(char *outBuf, size_t outSize)
{
    int count = Input_GetConnectedControllerCount();
    if (count == 0) {
        snprintf(outBuf, outSize, "None connected");
        return;
    }
    const char *name = NULL;
    for (int i = 0; i < INPUT_MAX_CONTROLLERS; i++) {
        if (sControllers[i] != NULL) {
            name = SDL_GameControllerName(sControllers[i]);
            break;
        }
    }
    if (name == NULL) {
        for (int i = 0; i < INPUT_MAX_CONTROLLERS; i++) {
            if (sRawJoysticks[i] != NULL) {
                name = SDL_JoystickName(sRawJoysticks[i]);
                break;
            }
        }
    }
    if (name == NULL || name[0] == '\0') {
        name = "Controller";
    }
    if (count > 1) {
        snprintf(outBuf, outSize, "%.22s (+%d)", name, count - 1);
    } else {
        snprintf(outBuf, outSize, "%.28s", name);
    }
}

u32 Input_GetMenuNavMask(void)
{
    u32 mask = 0;
    s32 deadzone = 14000;

    for (int i = 0; i < INPUT_MAX_CONTROLLERS; i++) {
        SDL_GameController *ctrl = sControllers[i];
        if (ctrl == NULL) {
            continue;
        }
        bool back = SDL_GameControllerGetButton(ctrl, SDL_CONTROLLER_BUTTON_BACK) != 0;
        bool start = SDL_GameControllerGetButton(ctrl, SDL_CONTROLLER_BUTTON_START) != 0;
        bool guide = SDL_GameControllerGetButton(ctrl, SDL_CONTROLLER_BUTTON_GUIDE) != 0;
        if ((back && start) || guide)
            mask |= MENU_NAV_TOGGLE;
        if (back && !start)
            mask |= MENU_NAV_SELECT;
        if (!(back && start) && IsPadBindActiveOnDevices(gUserSettings.padBinds[INPUT_ACT_SELECT]))
            mask |= MENU_NAV_SELECT;

        Sint16 ax = SDL_GameControllerGetAxis(ctrl, SDL_CONTROLLER_AXIS_LEFTX);
        Sint16 ay = SDL_GameControllerGetAxis(ctrl, SDL_CONTROLLER_AXIS_LEFTY);
        if (SDL_GameControllerGetButton(ctrl, SDL_CONTROLLER_BUTTON_DPAD_UP) || ay < -deadzone)
            mask |= MENU_NAV_UP;
        if (SDL_GameControllerGetButton(ctrl, SDL_CONTROLLER_BUTTON_DPAD_DOWN) || ay > deadzone)
            mask |= MENU_NAV_DOWN;
        if (SDL_GameControllerGetButton(ctrl, SDL_CONTROLLER_BUTTON_DPAD_LEFT) || ax < -deadzone)
            mask |= MENU_NAV_LEFT;
        if (SDL_GameControllerGetButton(ctrl, SDL_CONTROLLER_BUTTON_DPAD_RIGHT) || ax > deadzone)
            mask |= MENU_NAV_RIGHT;

        if (SDL_GameControllerGetButton(ctrl, SDL_CONTROLLER_BUTTON_A))
            mask |= MENU_NAV_CONFIRM;
        if (SDL_GameControllerGetButton(ctrl, SDL_CONTROLLER_BUTTON_B))
            mask |= MENU_NAV_BACK;
        if (SDL_GameControllerGetButton(ctrl, SDL_CONTROLLER_BUTTON_LEFTSHOULDER))
            mask |= MENU_NAV_PREV_TAB;
        if (SDL_GameControllerGetButton(ctrl, SDL_CONTROLLER_BUTTON_RIGHTSHOULDER))
            mask |= MENU_NAV_NEXT_TAB;
        if (SDL_GameControllerGetButton(ctrl, SDL_CONTROLLER_BUTTON_Y))
            mask |= MENU_NAV_REORDER_UP;
        if (SDL_GameControllerGetButton(ctrl, SDL_CONTROLLER_BUTTON_X))
            mask |= MENU_NAV_REORDER_DOWN;
    }

    for (int i = 0; i < INPUT_MAX_CONTROLLERS; i++) {
        SDL_Joystick *joy = sRawJoysticks[i];
        if (joy == NULL) {
            continue;
        }
        if (SDL_JoystickNumHats(joy) > 0) {
            Uint8 hat = SDL_JoystickGetHat(joy, 0);
            if (hat & SDL_HAT_UP)
                mask |= MENU_NAV_UP;
            if (hat & SDL_HAT_DOWN)
                mask |= MENU_NAV_DOWN;
            if (hat & SDL_HAT_LEFT)
                mask |= MENU_NAV_LEFT;
            if (hat & SDL_HAT_RIGHT)
                mask |= MENU_NAV_RIGHT;
        }
        if (SDL_JoystickNumAxes(joy) >= 2) {
            Sint16 ax = SDL_JoystickGetAxis(joy, 0);
            Sint16 ay = SDL_JoystickGetAxis(joy, 1);
            if (ay < -deadzone)
                mask |= MENU_NAV_UP;
            if (ay > deadzone)
                mask |= MENU_NAV_DOWN;
            if (ax < -deadzone)
                mask |= MENU_NAV_LEFT;
            if (ax > deadzone)
                mask |= MENU_NAV_RIGHT;
        }
        if (SDL_JoystickNumButtons(joy) >= 2) {
            if (SDL_JoystickGetButton(joy, 0))
                mask |= MENU_NAV_CONFIRM;
            if (SDL_JoystickGetButton(joy, 1))
                mask |= MENU_NAV_BACK;
        }
    }

    if (mask != 0) {
        sLastInputWasGamepad = TRUE;
    }

    return mask;
}

bool32 Input_WasLastInputGamepad(void) { return sLastInputWasGamepad ? TRUE : FALSE; }

static void ReadSlotPadSnapshot(int slot, u32 *outBtns, u8 *outTrig)
{
    u32 bmask = 0;
    u8 tmask = 0;
    SDL_GameController *ctrl = sControllers[slot];
    if (ctrl != NULL) {
        for (int b = 0; b < SDL_CONTROLLER_BUTTON_MAX && b < 32; b++) {
            if (SDL_GameControllerGetButton(ctrl, (SDL_GameControllerButton)b) != 0) {
                bmask |= (1u << b);
            }
        }
        if (SDL_GameControllerGetAxis(ctrl, SDL_CONTROLLER_AXIS_TRIGGERLEFT) > INPUT_CAPTURE_TRIGGER_THRESHOLD) {
            tmask |= 1u;
        }
        if (SDL_GameControllerGetAxis(ctrl, SDL_CONTROLLER_AXIS_TRIGGERRIGHT) > INPUT_CAPTURE_TRIGGER_THRESHOLD) {
            tmask |= 2u;
        }
    }
    *outBtns = bmask;
    *outTrig = tmask;
}

static u32 ReadSlotRawSnapshot(int slot)
{
    u32 mask = 0;
    SDL_Joystick *joy = sRawJoysticks[slot];
    if (joy != NULL) {
        int nb = SDL_JoystickNumButtons(joy);
        if (nb > INPUT_MAX_RAW_BUTTONS) {
            nb = INPUT_MAX_RAW_BUTTONS;
        }
        for (int b = 0; b < nb; b++) {
            if (SDL_JoystickGetButton(joy, b) != 0) {
                mask |= (1u << b);
            }
        }
    }
    return mask;
}

void Input_ResetPadCaptureState(void)
{
    for (int i = 0; i < INPUT_MAX_CONTROLLERS; i++) {
        ReadSlotPadSnapshot(i, &sCaptureBasePadBtns[i], &sCaptureBaseTriggers[i]);
        sCaptureBaseRawBtns[i] = ReadSlotRawSnapshot(i);
    }
}

bool32 Input_PollCapturePadBind(char *outBind, size_t outSize)
{
    for (int i = 0; i < INPUT_MAX_CONTROLLERS; i++) {
        if (sControllers[i] == NULL) {
            sCaptureBasePadBtns[i] = 0;
            sCaptureBaseTriggers[i] = 0;
            continue;
        }
        u32 curBtns = 0;
        u8 curTrig = 0;
        ReadSlotPadSnapshot(i, &curBtns, &curTrig);
        u32 newlyPressedBtns = curBtns & ~sCaptureBasePadBtns[i];
        u8 newlyPressedTrig = (u8)(curTrig & ~sCaptureBaseTriggers[i]);
        sCaptureBasePadBtns[i] &= curBtns;
        sCaptureBaseTriggers[i] &= curTrig;

        if (newlyPressedBtns != 0) {
            for (int b = 0; b < SDL_CONTROLLER_BUTTON_MAX && b < 32; b++) {
                if (newlyPressedBtns & (1u << b)) {
                    InputConfig_FormatPadButton((SDL_GameControllerButton)b, outBind, outSize);
                    return TRUE;
                }
            }
        }
        if (newlyPressedTrig & 1u) {
            InputConfig_FormatPadTrigger(SDL_CONTROLLER_AXIS_TRIGGERLEFT, outBind, outSize);
            return TRUE;
        }
        if (newlyPressedTrig & 2u) {
            InputConfig_FormatPadTrigger(SDL_CONTROLLER_AXIS_TRIGGERRIGHT, outBind, outSize);
            return TRUE;
        }
    }

    for (int i = 0; i < INPUT_MAX_CONTROLLERS; i++) {
        if (sRawJoysticks[i] == NULL) {
            sCaptureBaseRawBtns[i] = 0;
            continue;
        }
        u32 curRaw = ReadSlotRawSnapshot(i);
        u32 newlyPressed = curRaw & ~sCaptureBaseRawBtns[i];
        sCaptureBaseRawBtns[i] &= curRaw;
        if (newlyPressed != 0) {
            for (int b = 0; b < INPUT_MAX_RAW_BUTTONS; b++) {
                if (newlyPressed & (1u << b)) {
                    InputConfig_FormatJoyButton(b, outBind, outSize);
                    return TRUE;
                }
            }
        }
    }

    return FALSE;
}

bool32 InputConfig_RunSelfTest(void)
{
    UserSettings savedBackup = gUserSettings;
    char buf[32];
    bool32 ok = TRUE;

    Settings_InitDefaults();
    Input_ClearTransientState();

    /* 1. Default keyboard press -> GBA mask (WASD + J/K/Q/E + Right Shift + Return) */
    Input_HandleKeyEvent(SDLK_w, TRUE);
    Input_HandleKeyEvent(SDLK_j, TRUE);
    Input_HandleKeyEvent(SDLK_k, TRUE);
    Input_HandleKeyEvent(SDLK_q, TRUE);
    Input_HandleKeyEvent(SDLK_e, TRUE);
    Input_HandleKeyEvent(SDLK_RSHIFT, TRUE);
    Input_HandleKeyEvent(SDLK_RETURN, TRUE);
    {
        u16 mask = Input_GetGbaKeyMask();
        u16 want = DPAD_UP | A_BUTTON | B_BUTTON | L_BUTTON | R_BUTTON | SELECT_BUTTON | START_BUTTON;
        if ((mask & want) != want) {
            fprintf(stderr, "[INPUT_TEST] FAIL: Default KB mask=0x%04X want=0x%04X\n", (unsigned)mask, (unsigned)want);
            ok = FALSE;
        }
    }
    Input_HandleKeyEvent(SDLK_w, FALSE);
    Input_HandleKeyEvent(SDLK_j, FALSE);
    Input_HandleKeyEvent(SDLK_k, FALSE);
    Input_HandleKeyEvent(SDLK_q, FALSE);
    Input_HandleKeyEvent(SDLK_e, FALSE);
    Input_HandleKeyEvent(SDLK_RSHIFT, FALSE);
    Input_HandleKeyEvent(SDLK_RETURN, FALSE);
    Input_TickFrame();

    /* 2. Remap Jump -> Mouse Left, Action -> Mouse Wheel Up, Fast Fwd -> Mouse Right */
    InputConfig_FormatMouseButton(SDL_BUTTON_LEFT, gUserSettings.kbMouseBinds[INPUT_ACT_A], 32);
    InputConfig_FormatMouseWheel(+1, gUserSettings.kbMouseBinds[INPUT_ACT_B], 32);
    InputConfig_FormatMouseButton(SDL_BUTTON_RIGHT, gUserSettings.kbMouseBinds[INPUT_ACT_FAST_FORWARD], 32);

    Input_HandleMouseButtonEvent(SDL_BUTTON_LEFT, TRUE);
    if ((Input_GetGbaKeyMask() & A_BUTTON) == 0) {
        fprintf(stderr, "[INPUT_TEST] FAIL: Remapped Mouse Left did not set A_BUTTON\n");
        ok = FALSE;
    }
    Input_HandleMouseButtonEvent(SDL_BUTTON_LEFT, FALSE);

    if (!Input_HandleMouseWheelEvent(+1) || (Input_GetGbaKeyMask() & B_BUTTON) == 0) {
        fprintf(stderr, "[INPUT_TEST] FAIL: Remapped Mouse Wheel Up did not set B_BUTTON\n");
        ok = FALSE;
    }
    if (Input_HandleMouseWheelEvent(-1)) {
        fprintf(stderr, "[INPUT_TEST] FAIL: Unbound Mouse Wheel Down falsely reported bound\n");
        ok = FALSE;
    }
    for (int f = 0; f < INPUT_WHEEL_HOLD_FRAMES; f++) {
        Input_TickFrame();
    }
    if ((Input_GetGbaKeyMask() & B_BUTTON) != 0) {
        fprintf(stderr, "[INPUT_TEST] FAIL: Mouse Wheel Up pulse failed to expire\n");
        ok = FALSE;
    }

    Input_HandleMouseButtonEvent(SDL_BUTTON_RIGHT, TRUE);
    if (!Input_IsFastForwardActive()) {
        fprintf(stderr, "[INPUT_TEST] FAIL: Remapped Mouse Right did not activate Fast Fwd\n");
        ok = FALSE;
    }
    Input_HandleMouseButtonEvent(SDL_BUTTON_RIGHT, FALSE);

    /* 3. Controller bind formatters & deadzone clamping + settings.json round-trip */
    InputConfig_FormatPadTrigger(SDL_CONTROLLER_AXIS_TRIGGERRIGHT, gUserSettings.padBinds[INPUT_ACT_A], 32);
    InputConfig_FormatJoyButton(2, gUserSettings.padBinds[INPUT_ACT_SELECT], 32);
    gUserSettings.controllerLeftStick = FALSE;
    gUserSettings.controllerDeadzone = 12000;

    if (!Settings_Save() || !Settings_Load()) {
        fprintf(stderr, "[INPUT_TEST] FAIL: Settings_Save/Load failed\n");
        ok = FALSE;
    }

    if (strcmp(gUserSettings.kbMouseBinds[INPUT_ACT_A], "Mouse Left") != 0
        || strcmp(gUserSettings.kbMouseBinds[INPUT_ACT_B], "Mouse Wheel Up") != 0
        || strcmp(gUserSettings.kbMouseBinds[INPUT_ACT_FAST_FORWARD], "Mouse Right") != 0
        || strcmp(gUserSettings.padBinds[INPUT_ACT_A], "righttrigger") != 0
        || strcmp(gUserSettings.padBinds[INPUT_ACT_SELECT], "joybtn:2") != 0
        || gUserSettings.controllerLeftStick != FALSE || gUserSettings.controllerDeadzone != 12000) {
        fprintf(stderr, "[INPUT_TEST] FAIL: settings.json round-trip mismatch\n");
        ok = FALSE;
    }

    InputConfig_FormatKey(SDLK_SPACE, buf, sizeof(buf));
    if (strcmp(buf, "Space") != 0) {
        fprintf(stderr, "[INPUT_TEST] FAIL: FormatKey(SDLK_SPACE)='%s'\n", buf);
        ok = FALSE;
    }

    /* 4. Button suppression until physical release (prevents Pause Config Select bounce-back) */
    InputConfig_ResetKbMouseDefaults(gUserSettings.kbMouseBinds);
    Input_ClearTransientState();
    Input_HandleKeyEvent(SDLK_RSHIFT, TRUE);
    Input_SuppressButtonsUntilReleased(SELECT_BUTTON | B_BUTTON);
    if ((Input_GetGbaKeyMask() & SELECT_BUTTON) != 0) {
        fprintf(stderr, "[INPUT_TEST] FAIL: Held SELECT was not suppressed after Input_SuppressButtonsUntilReleased\n");
        ok = FALSE;
    }
    Input_TickFrame();
    Input_HandleKeyEvent(SDLK_RSHIFT, FALSE);
    if ((Input_GetGbaKeyMask() & SELECT_BUTTON) != 0) {
        fprintf(stderr, "[INPUT_TEST] FAIL: Released SELECT reported active\n");
        ok = FALSE;
    }
    Input_TickFrame();
    Input_HandleKeyEvent(SDLK_RSHIFT, TRUE);
    if ((Input_GetGbaKeyMask() & SELECT_BUTTON) == 0) {
        fprintf(stderr, "[INPUT_TEST] FAIL: Fresh SELECT press after release remained suppressed\n");
        ok = FALSE;
    }
    Input_HandleKeyEvent(SDLK_RSHIFT, FALSE);

    Input_ClearTransientState();
    sSuppressedGbaButtons = 0;
    gUserSettings = savedBackup;
    if (ok) {
        fprintf(stderr, "[INPUT_TEST] Controller + KB/Mouse remapping & settings round-trip PASSED\n");
    }
    return ok;
}
