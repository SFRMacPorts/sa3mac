#ifndef GUARD_PLATFORM_SHARED_OVERLAY_MENU_H
#define GUARD_PLATFORM_SHARED_OVERLAY_MENU_H

#include <SDL.h>

#include "gba/types.h"
#include "platform/shared/controls_bridge.h"

void OverlayMenu_Init(void);
bool32 OverlayMenu_IsOpen(void);
void OverlayMenu_Toggle(void);
void OverlayMenu_Close(void);

bool32 OverlayMenu_HandleKeyDown(SDL_Keycode key, bool32 isRepeat, SDL_Window *window, SDL_Renderer *renderer, u32 *fullScreenFlags);
bool32 OverlayMenu_HandleMouseButtonDown(u8 button, int logicalX, int logicalY, int logicalW, int logicalH, const SDL_Rect *worldDstRect,
                                         SDL_Window *window, SDL_Renderer *renderer, u32 *fullScreenFlags);
bool32 OverlayMenu_HandleMouseWheel(s32 wheelY);
void OverlayMenu_PollGamepad(SDL_Window *window, SDL_Renderer *renderer, u32 *fullScreenFlags);
void OverlayMenu_RenderInEngine(u16 *fb, int fbW, int fbH);
void OverlayMenu_Render(SDL_Renderer *renderer, int logicalW, int logicalH, const SDL_Rect *worldDstRect);

#endif // GUARD_PLATFORM_SHARED_OVERLAY_MENU_H
