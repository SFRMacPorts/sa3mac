#ifndef GUARD_PLATFORM_SHARED_CONTROLS_BRIDGE_H
#define GUARD_PLATFORM_SHARED_CONTROLS_BRIDGE_H

#include "gba/types.h"

void OverlayMenu_OnButtonConfigEnter(void);
void OverlayMenu_OnButtonConfigExit(void);
bool32 OverlayMenu_IsEmbeddedButtonConfig(void);
bool32 OverlayMenu_IsEmbeddedCapturingInput(void);
bool32 OverlayMenu_ConsumeButtonConfigExitRequest(void);
void OverlayMenu_SetEmbeddedTabForTest(int tab);
void OverlayMenu_RequestEmbeddedExitForTest(void);

void OverlayMenu_SetEmbeddedSlideOffset(s16 slideX);
void OverlayMenu_OnDisplayConfigEnter(void);
void OverlayMenu_OnDisplayConfigExit(void);
bool32 OverlayMenu_IsEmbeddedDisplayConfig(void);
bool32 OverlayMenu_ConsumeDisplayConfigExitRequest(void);
void OverlayMenu_SetDisplayTabForTest(int tab);
void OverlayMenu_RequestDisplayExitForTest(void);

void OverlayMenu_OnModsConfigEnter(void);
void OverlayMenu_OnModsConfigExit(void);
bool32 OverlayMenu_IsEmbeddedModsConfig(void);
bool32 OverlayMenu_ConsumeModsConfigExitRequest(void);
void OverlayMenu_RequestModsExitForTest(void);

void OverlayMenu_SetPauseMenuActive(bool32 active);
void OverlayMenu_OnPauseConfigEnter(void);
void OverlayMenu_OnPauseConfigExit(void);
bool32 OverlayMenu_IsPauseConfigOpen(void);
bool32 OverlayMenu_ConsumePauseConfigExitRequest(void);
void OverlayMenu_SetPauseConfigTabForTest(int tab);

void Platform_RequestSoftReset(void);
bool32 Platform_ConsumeSoftResetRequest(void);
/* Reset Game in the Mods menu: a soft reset that also applies the enabled mods (LUA_MOD_PLAN.md
 * 0.0 rule 10). The main loop asks for it once the stage's tasks and every sound are stopped. */
void Platform_RequestSoftResetApplyingMods(void);
bool32 Platform_ConsumeApplyModsRequest(void);
void Platform_RequestReturnToTitle(void);
bool32 Platform_ConsumeReturnToTitleRequest(void);

#endif // GUARD_PLATFORM_SHARED_CONTROLS_BRIDGE_H
