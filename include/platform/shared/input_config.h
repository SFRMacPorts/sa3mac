#ifndef GUARD_PLATFORM_SHARED_INPUT_CONFIG_H
#define GUARD_PLATFORM_SHARED_INPUT_CONFIG_H

#include <SDL.h>
#include <stddef.h>

#include "gba/types.h"

typedef enum {
    INPUT_ACT_UP = 0,
    INPUT_ACT_DOWN,
    INPUT_ACT_LEFT,
    INPUT_ACT_RIGHT,
    INPUT_ACT_A,
    INPUT_ACT_B,
    INPUT_ACT_L,
    INPUT_ACT_R,
    INPUT_ACT_START,
    INPUT_ACT_SELECT,
    INPUT_ACT_FAST_FORWARD,
    INPUT_ACT_COUNT
} InputAction;

#define MENU_NAV_TOGGLE       (1u << 0)
#define MENU_NAV_UP           (1u << 1)
#define MENU_NAV_DOWN         (1u << 2)
#define MENU_NAV_LEFT         (1u << 3)
#define MENU_NAV_RIGHT        (1u << 4)
#define MENU_NAV_CONFIRM      (1u << 5)
#define MENU_NAV_BACK         (1u << 6)
#define MENU_NAV_PREV_TAB     (1u << 7)
#define MENU_NAV_NEXT_TAB     (1u << 8)
#define MENU_NAV_REORDER_UP   (1u << 9)
#define MENU_NAV_REORDER_DOWN (1u << 10)
#define MENU_NAV_SELECT       (1u << 11)

const char *InputConfig_GetActionLabel(InputAction act);
const char *InputConfig_GetActionJsonKey(InputAction act);
u16 InputConfig_GetActionGbaMask(InputAction act);

void InputConfig_ResetKbMouseDefaults(char binds[INPUT_ACT_COUNT][32]);
void InputConfig_ResetPadDefaults(char binds[INPUT_ACT_COUNT][32]);

void InputConfig_FormatKey(SDL_Keycode key, char *outBuf, size_t outSize);
void InputConfig_FormatMouseButton(u8 button, char *outBuf, size_t outSize);
void InputConfig_FormatMouseWheel(s32 wheelY, char *outBuf, size_t outSize);
void InputConfig_FormatPadButton(SDL_GameControllerButton btn, char *outBuf, size_t outSize);
void InputConfig_FormatPadTrigger(SDL_GameControllerAxis axis, char *outBuf, size_t outSize);
void InputConfig_FormatJoyButton(int buttonIndex, char *outBuf, size_t outSize);

void Input_Init(void);
void Input_Shutdown(void);
void Input_HandleDeviceEvent(const SDL_Event *ev);

void Input_HandleKeyEvent(SDL_Keycode key, bool32 pressed);
void Input_HandleMouseButtonEvent(u8 button, bool32 pressed);
bool32 Input_HandleMouseWheelEvent(s32 wheelY);
bool32 Input_IsKeyBoundToAction(SDL_Keycode key);
bool32 Input_IsKeyBoundToActionId(SDL_Keycode key, InputAction act);
void Input_ClearTransientState(void);
void Input_SuppressButtonsUntilReleased(u16 gbaMask);
void Input_TickFrame(void);

u16 Input_GetGbaKeyMask(void);
bool32 Input_IsFastForwardActive(void);

int Input_GetConnectedControllerCount(void);
SDL_GameController *Input_GetPrimaryController(void);
void Input_GetControllerSummary(char *outBuf, size_t outSize);

u32 Input_GetMenuNavMask(void);
void Input_ResetPadCaptureState(void);
bool32 Input_PollCapturePadBind(char *outBind, size_t outSize);
bool32 Input_WasLastInputGamepad(void);

bool32 InputConfig_RunSelfTest(void);

#endif // GUARD_PLATFORM_SHARED_INPUT_CONFIG_H
