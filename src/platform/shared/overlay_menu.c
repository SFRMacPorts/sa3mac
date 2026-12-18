#include <ctype.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include "platform/shared/mod_audio.h"
#include "global.h"
#include "constants/songs.h"
#include "game/save.h"
#include "game/sa3/stage/stage.h"
#include "lib/m4a/m4a.h"
#include "platform/shared/c_extractor.h"
#include "platform/shared/controls_bridge.h"
#include "platform/shared/input_config.h"
#include "platform/shared/mod_loader.h"
#include "platform/shared/mod_content.h"
#include "platform/shared/overlay_menu.h"
#include "platform/shared/sa3_ui_assets.h"
#include "platform/shared/settings.h"
#include "platform/shared/ui_draw.h"
#include "platform/shared/video_config.h"

extern s32 SaveGame_WriteIfChanged(void);

#define QUICK_W 240
#define QUICK_H 160

#define PARITY_TAB_COUNT  4 /* 0=Display, 1=Keyboard, 2=Gamepad, 3=Actions (NO Mods) */
#define BTN_TAB_COUNT     3 /* 0=Keyboard, 1=Controller, 2=In-Game Actions */
#define DISPLAY_TAB_COUNT 1 /* 0=Display / FOV (NO Mods) */
/* Rows of the Display tab: 0-5 display, then the sound buses, then the buttons. */
#define DISPLAY_ROW_BUS_FIRST 6
#define DISPLAY_ROW_SAVE      11
static const int kDisplayRowBus[5] = { MOD_AUDIO_BUS_MASTER, MOD_AUDIO_BUS_MUSIC, MOD_AUDIO_BUS_SFX, MOD_AUDIO_BUS_VOICE, MOD_AUDIO_BUS_JINGLE };
#define MODS_TAB_COUNT    1 /* 0=Mod Loader (Options ONLY) */

typedef enum {
    UI_MODE_NONE = 0,
    UI_MODE_QUICK,
    UI_MODE_PAUSE_CONFIG,
    UI_MODE_BTN_CONFIG,
    UI_MODE_DISPLAY_CONFIG,
    UI_MODE_MODS_CONFIG,
} ActiveUiMode;

typedef enum {
    TAB_KIND_DISPLAY = 0,
    TAB_KIND_KEYBOARD,
    TAB_KIND_GAMEPAD,
    TAB_KIND_ACTIONS,
    TAB_KIND_MODS,
} TabKind;

static bool8 sMenuOpen = FALSE;
static int sActiveTab = 0;
static int sCursor = 0;

static bool8 sPauseMenuActive = FALSE;
static bool8 sPauseConfigOpen = FALSE;
static int sPauseConfigTab = 0;
static int sPauseConfigCursor = 0;
static bool8 sPauseConfigExitRequested = FALSE;

static bool8 sEmbeddedButtonConfig = FALSE;
static int sEmbeddedTab = 0; /* 0=Keyboard, 1=Controller, 2=In-Game Actions */
static int sEmbeddedCursor = 0;
static bool8 sEmbeddedExitRequested = FALSE;

static bool8 sEmbeddedDisplayConfig = FALSE;
static int sDisplayCursor = 0;
static bool8 sDisplayExitRequested = FALSE;

static bool8 sEmbeddedModsConfig = FALSE;
static int sModsCursor = 0;
static bool8 sModsExitRequested = FALSE;

static s16 sEmbeddedSlideX = 0;

static int sListeningMode = 0;   /* 0=None, 1=KB/Mouse, 2=Gamepad */
static int sListeningAction = 0; /* InputAction index */
static char sToastMsg[64] = "";
static int sToastFrames = 0;
static int sAnimFrame = 0;
static u32 sPrevPadMask = 0;

/* Persistent 240x160 BGR555 + ABGR8888 surface for Pause / Quick UI */
static u16 sQuickBgr555[QUICK_W * QUICK_H];
static u32 sQuickRgba[QUICK_W * QUICK_H];
static SDL_Texture *sQuickTexture = NULL;
static SDL_Renderer *sQuickRenderer = NULL;

static const char *const sParityTabNames[PARITY_TAB_COUNT] = { "Display", "Keyboard", "Gamepad", "Actions" };
static const char *const sBtnTabNames[BTN_TAB_COUNT] = { "Keyboard", "Controller", "In-Game Actions" };
static const char *const sDisplayTabNames[DISPLAY_TAB_COUNT] = { "Display / FOV" };
static const char *const sModsTabNames[MODS_TAB_COUNT] = { "Mod Loader" };

/* ---------- Low-level BGR555 SA3 PPU Drawing Primitives ---------- */

static void FormatFittingUpper(const char *raw, int maxWidthPx, char *outBuf, size_t outSize)
{
    if (raw == NULL || outSize == 0) {
        return;
    }
    size_t len = 0;
    for (; raw[len] != '\0' && len + 1 < outSize; len++) {
        outBuf[len] = (char)toupper((unsigned char)raw[len]);
    }
    outBuf[len] = '\0';
    if (maxWidthPx <= 0 || UiDraw_MeasureText(outBuf) <= maxWidthPx) {
        return;
    }
    int dotsW = UiDraw_MeasureText("..");
    while (len > 0) {
        outBuf[len] = '\0';
        if (UiDraw_MeasureText(outBuf) + dotsW <= maxWidthPx && len + 2 < outSize) {
            outBuf[len] = '.';
            outBuf[len + 1] = '.';
            outBuf[len + 2] = '\0';
            return;
        }
        len--;
    }
    outBuf[0] = '\0';
}

static void DrawUpperFitted(u16 *fb, int fbW, int fbH, int x, int y, int maxRightX, const char *raw, u16 topC, u16 botC, bool outline,
                            u16 opaqueMask)
{
    char buf[96];
    FormatFittingUpper(raw, maxRightX - x, buf, sizeof(buf));
    UiDraw_Text(fb, fbW, fbH, x, y, maxRightX, buf, topC, botC, kSa3UiPal.black, outline, opaqueMask);
}

static void DrawSa3SlantedPill(u16 *fb, int fbW, int fbH, int x, int y, int w, int h, u16 fillCol, bool highlightBorder,
                               u16 opaqueMask)
{
    for (int ry = 0; ry < h; ry++) {
        int skew = (h - 1 - ry) / 3;
        int sx = x + skew;
        for (int rx = 0; rx < w; rx++) {
            if (highlightBorder && (ry == 0 || ry == h - 1 || rx == 0 || rx == w - 1)) {
                UiDraw_PutPx(fb, fbW, fbH, sx + rx, y + ry, (ry == 0 || rx == 0) ? kSa3UiPal.cyanOuter : kSa3UiPal.cyanInner, opaqueMask);
            } else {
                UiDraw_PutPx(fb, fbW, fbH, sx + rx, y + ry, fillCol, opaqueMask);
            }
        }
    }
}

static void DrawSa3CyanFrame(u16 *fb, int fbW, int fbH, int x, int y, int w, int h, u16 opaqueMask)
{
    for (int rx = 2; rx < w - 2; rx++) {
        UiDraw_PutPx(fb, fbW, fbH, x + rx, y, kSa3UiPal.cyanOuter, opaqueMask);
        UiDraw_PutPx(fb, fbW, fbH, x + rx, y + h - 1, kSa3UiPal.cyanInner, opaqueMask);
        UiDraw_PutPx(fb, fbW, fbH, x + rx, y + 1, kSa3UiPal.cyanInner, opaqueMask);
        UiDraw_PutPx(fb, fbW, fbH, x + rx, y + h - 2, kSa3UiPal.cyanOuter, opaqueMask);
    }
    for (int ry = 2; ry < h - 2; ry++) {
        UiDraw_PutPx(fb, fbW, fbH, x, y + ry, kSa3UiPal.cyanOuter, opaqueMask);
        UiDraw_PutPx(fb, fbW, fbH, x + 1, y + ry, kSa3UiPal.cyanInner, opaqueMask);
        UiDraw_PutPx(fb, fbW, fbH, x + w - 2, y + ry, kSa3UiPal.cyanOuter, opaqueMask);
        UiDraw_PutPx(fb, fbW, fbH, x + w - 1, y + ry, kSa3UiPal.cyanInner, opaqueMask);
    }
    UiDraw_PutPx(fb, fbW, fbH, x + 1, y + 1, kSa3UiPal.cyanOuter, opaqueMask);
    UiDraw_PutPx(fb, fbW, fbH, x + w - 2, y + 1, kSa3UiPal.cyanOuter, opaqueMask);
    UiDraw_PutPx(fb, fbW, fbH, x + 1, y + h - 2, kSa3UiPal.cyanInner, opaqueMask);
    UiDraw_PutPx(fb, fbW, fbH, x + w - 2, y + h - 2, kSa3UiPal.cyanInner, opaqueMask);
}

static void DrawSa3RedDots(u16 *fb, int fbW, int fbH, int x, int y, int count, u16 opaqueMask)
{
    static const u8 kDotRows[5] = { 0x0E, 0x11, 0x11, 0x11, 0x0E };
    static const u8 kFillRows[5] = { 0x00, 0x0E, 0x0E, 0x0E, 0x00 };
    for (int d = 0; d < count; d++) {
        int dx = x + d * 7;
        for (int ry = 0; ry < 5; ry++) {
            for (int rx = 0; rx < 5; rx++) {
                u8 bit = (u8)(1u << (4 - rx));
                if (kDotRows[ry] & bit) {
                    UiDraw_PutPx(fb, fbW, fbH, dx + rx, y + ry, kSa3UiPal.redDot, opaqueMask);
                } else if (kFillRows[ry] & bit) {
                    UiDraw_PutPx(fb, fbW, fbH, dx + rx, y + ry, kSa3UiPal.white, opaqueMask);
                }
            }
        }
    }
}

static void DrawSa3Arrow(u16 *fb, int fbW, int fbH, int x, int y, int dir, u16 fillCol, u16 opaqueMask)
{
    for (int ry = 0; ry < 7; ry++) {
        int half = 3 - ((ry > 3) ? (ry - 3) : (3 - ry));
        for (int s = 0; s <= half; s++) {
            int px = (dir < 0) ? (x + 3 - s) : (x + s);
            UiDraw_PutPx(fb, fbW, fbH, px, y + ry, (s == half) ? kSa3UiPal.black : fillCol, opaqueMask);
        }
        UiDraw_PutPx(fb, fbW, fbH, (dir < 0) ? (x + 4) : (x - 1), y + ry, kSa3UiPal.black, opaqueMask);
    }
}

static void DrawSa3YellowCard(u16 *fb, int fbW, int fbH, int x, int y, int w, int h, u16 opaqueMask)
{
    for (int ry = 0; ry < h; ry++) {
        int inset = 0;
        if (ry == 0 || ry == h - 1)
            inset = 2;
        else if (ry == 1 || ry == h - 2)
            inset = 1;
        u16 rowCol = (ry & 1) ? kSa3UiPal.yellowStripeDark : kSa3UiPal.yellowStripeLight;
        for (int rx = inset; rx < w - inset; rx++) {
            bool isEdge = (ry == 0 || ry == h - 1 || rx == inset || rx == w - inset - 1);
            UiDraw_PutPx(fb, fbW, fbH, x + rx, y + ry, isEdge ? kSa3UiPal.cardBorderDark : rowCol, opaqueMask);
        }
    }
}

static void DrawPauseSelectBanner(u16 *fb, int fbW, int fbH, int y, const char *label)
{
    int tw = UiDraw_MeasureText(label);
    int w = tw + 16;
    int x = (fbW - w) / 2;
    u16 navyFill = RGB16(2, 5, 14);
    DrawSa3SlantedPill(fb, fbW, fbH, x, y, w, 13, navyFill, TRUE, 0x8000u);
    UiDraw_Text(fb, fbW, fbH, x + 8, y + 1, x + w - 4, label, kSa3UiPal.white, kSa3UiPal.yellowStripeLight, kSa3UiPal.black, TRUE,
                       0x8000u);
}

static void DrawPillText(u16 *fb, int fbW, int fbH, int x, int y, int maxRightX, const char *str, bool selected, u16 opaqueMask)
{
    if (selected) {
        UiDraw_Text(fb, fbW, fbH, x, y, maxRightX, str, kSa3UiPal.activePillTextTop, kSa3UiPal.activePillTextBot, kSa3UiPal.black,
                           TRUE, opaqueMask);
    } else {
        /* 2px bold dark-green stroke on unselected green pills matching SA3 button style */
        UiDraw_Text(fb, fbW, fbH, x, y, maxRightX, str, kSa3UiPal.darkGreenText, kSa3UiPal.darkGreenText, kSa3UiPal.black, FALSE,
                           opaqueMask);
        UiDraw_Text(fb, fbW, fbH, x + 1, y, maxRightX, str, kSa3UiPal.darkGreenText, kSa3UiPal.darkGreenText, kSa3UiPal.black,
                           FALSE, opaqueMask);
    }
}

/* ---------- In-Game PadBindings Helpers ---------- */

static const u16 kGbaButtons[3] = { A_BUTTON, B_BUTTON, R_BUTTON };
static const char *const kGbaButtonLabels[3] = { "A BUTTON", "B BUTTON", "R BUTTON" };
static const char *const kInGameActionNames[3] = { "JUMP", "ATTACK", "PARTNER" };

static void EnsureValidSaveButtonConfig(void)
{
    PadBindings *bc = &ACTIVE_SAVE_PTR->padBindings;
    u16 u = (u16)(bc->keyJump | bc->attack | bc->keyTrick);
    if (u != (A_BUTTON | B_BUTTON | R_BUTTON)
        || (bc->keyJump != A_BUTTON && bc->keyJump != B_BUTTON && bc->keyJump != R_BUTTON)
        || (bc->attack != A_BUTTON && bc->attack != B_BUTTON && bc->attack != R_BUTTON)
        || (bc->keyTrick != A_BUTTON && bc->keyTrick != B_BUTTON && bc->keyTrick != R_BUTTON)) {
        bc->keyJump = A_BUTTON;
        bc->attack = B_BUTTON;
        bc->keyTrick = R_BUTTON;
    }
}

static int GetInGameActionForButton(int btnIdx)
{
    EnsureValidSaveButtonConfig();
    u16 mask = kGbaButtons[btnIdx];
    const PadBindings *bc = &ACTIVE_SAVE_PTR->padBindings;
    if (bc->keyJump == mask)
        return 0;
    if (bc->attack == mask)
        return 1;
    return 2;
}

static void StepInGameButtonAction(int btnIdx, int dir)
{
    EnsureValidSaveButtonConfig();
    u16 mask = kGbaButtons[btnIdx];
    int curAct = GetInGameActionForButton(btnIdx);
    int nextAct = (curAct + ((dir < 0) ? 2 : 1)) % 3;

    u16 *fields[3] = {
        &ACTIVE_SAVE_PTR->padBindings.keyJump,
        &ACTIVE_SAVE_PTR->padBindings.attack,
        &ACTIVE_SAVE_PTR->padBindings.keyTrick,
    };
    u16 prevOwner = *fields[nextAct];
    *fields[nextAct] = mask;
    *fields[curAct] = prevOwner;

    gStageData.padLayout = ACTIVE_SAVE_PTR->padBindings;
    SaveGame_WriteIfChanged();
}

static void ResetInGameButtonDefaults(void)
{
    ACTIVE_SAVE_PTR->padBindings.keyJump = A_BUTTON;
    ACTIVE_SAVE_PTR->padBindings.attack = B_BUTTON;
    ACTIVE_SAVE_PTR->padBindings.keyTrick = R_BUTTON;
    gStageData.padLayout = ACTIVE_SAVE_PTR->padBindings;
    SaveGame_WriteIfChanged();
}

/* ---------- Generic Mode / State Helpers ---------- */

static void SetToast(const char *msg)
{
    snprintf(sToastMsg, sizeof(sToastMsg), "%s", msg);
    sToastFrames = 120;
}

static ActiveUiMode GetActiveUiMode(void)
{
    if (sMenuOpen)
        return UI_MODE_QUICK;
    if (sPauseConfigOpen)
        return UI_MODE_PAUSE_CONFIG;
    if (sEmbeddedButtonConfig)
        return UI_MODE_BTN_CONFIG;
    if (sEmbeddedDisplayConfig)
        return UI_MODE_DISPLAY_CONFIG;
    if (sEmbeddedModsConfig)
        return UI_MODE_MODS_CONFIG;
    return UI_MODE_NONE;
}

static int GetCurrentTabIndex(ActiveUiMode mode)
{
    switch (mode) {
        case UI_MODE_QUICK:
            return sActiveTab;
        case UI_MODE_PAUSE_CONFIG:
            return sPauseConfigTab;
        case UI_MODE_BTN_CONFIG:
            return sEmbeddedTab;
        default:
            return 0;
    }
}

static int GetTabCount(ActiveUiMode mode)
{
    switch (mode) {
        case UI_MODE_QUICK:
        case UI_MODE_PAUSE_CONFIG:
            return PARITY_TAB_COUNT;
        case UI_MODE_BTN_CONFIG:
            return BTN_TAB_COUNT;
        case UI_MODE_DISPLAY_CONFIG:
            return DISPLAY_TAB_COUNT;
        case UI_MODE_MODS_CONFIG:
            return MODS_TAB_COUNT;
        default:
            return 0;
    }
}

static const char *const *GetTabNames(ActiveUiMode mode)
{
    switch (mode) {
        case UI_MODE_QUICK:
        case UI_MODE_PAUSE_CONFIG:
            return sParityTabNames;
        case UI_MODE_BTN_CONFIG:
            return sBtnTabNames;
        case UI_MODE_DISPLAY_CONFIG:
            return sDisplayTabNames;
        case UI_MODE_MODS_CONFIG:
            return sModsTabNames;
        default:
            return NULL;
    }
}

static int *GetCursorPtr(ActiveUiMode mode)
{
    switch (mode) {
        case UI_MODE_QUICK:
            return &sCursor;
        case UI_MODE_PAUSE_CONFIG:
            return &sPauseConfigCursor;
        case UI_MODE_BTN_CONFIG:
            return &sEmbeddedCursor;
        case UI_MODE_DISPLAY_CONFIG:
            return &sDisplayCursor;
        case UI_MODE_MODS_CONFIG:
            return &sModsCursor;
        default:
            return NULL;
    }
}

static TabKind GetTabKind(ActiveUiMode mode, int tab)
{
    if (mode == UI_MODE_QUICK || mode == UI_MODE_PAUSE_CONFIG) {
        if (tab == 0)
            return TAB_KIND_DISPLAY;
        if (tab == 1)
            return TAB_KIND_KEYBOARD;
        if (tab == 2)
            return TAB_KIND_GAMEPAD;
        return TAB_KIND_ACTIONS;
    }
    if (mode == UI_MODE_BTN_CONFIG) {
        if (tab == 0)
            return TAB_KIND_KEYBOARD;
        if (tab == 1)
            return TAB_KIND_GAMEPAD;
        return TAB_KIND_ACTIONS;
    }
    if (mode == UI_MODE_DISPLAY_CONFIG) {
        return TAB_KIND_DISPLAY;
    }
    return TAB_KIND_MODS;
}

/* The Mods tab's row `row`: its words, and whether it is a mod (with ON / OFF / GONE in `right`),
 * a line of information or a button. Rows: the mods (or a notice that there are none), a line for
 * each field two mods both changed (the later one's value is in force; the console has the whole
 * line), then the buttons. */
const char *OverlayMenu_ModsRow(int row, int *kind, char *right, size_t rightSize)
{
    int count = ModLoader_GetModCount();
    int listEnd = (count == 0) ? 1 : count;
    int btnStart = listEnd + Content_ConflictCount();
    if (right != NULL && rightSize > 0) {
        right[0] = '\0';
    }
    *kind = OVERLAY_MODS_ROW_BUTTON;
    if (count == 0 && row == 0) {
        *kind = OVERLAY_MODS_ROW_INFO;
        return "NO .ZIP MODS FOUND";
    }
    if (count > 0 && row < count) {
        const ModInfo *m = ModLoader_GetMod(row);
        *kind = OVERLAY_MODS_ROW_MOD;
        if (right != NULL) {
            snprintf(right, rightSize, "%s", (m != NULL && m->missing) ? "GONE" : ((m != NULL && m->enabled) ? "ON" : "OFF"));
        }
        return (m != NULL) ? m->name : "MOD";
    }
    if (row >= listEnd && row < btnStart) {
        *kind = OVERLAY_MODS_ROW_INFO;
        return Content_Conflict(row - listEnd);
    }
    return (row == btnStart)       ? "OPEN MOD FOLDER"
           : (row == btnStart + 1) ? "RESET GAME TO APPLY"
           : (row == btnStart + 2) ? "RE-EXTRACT FROM ROM"
                                   : "BACK TO OPTIONS";
}

int OverlayMenu_ModsRowCount(void)
{
    int count = ModLoader_GetModCount();
    return ((count == 0) ? 5 : (count + 4)) + Content_ConflictCount();
}

int OverlayMenu_GetReturnToTitleRow(void) { return DISPLAY_ROW_SAVE + 1; }

static int GetRowCount(ActiveUiMode mode, TabKind kind)
{
    switch (kind) {
        case TAB_KIND_DISPLAY:
            /* 6 display/FOV settings + 5 sound buses + Save/Back (+ Return to Title in-game) */
            return (mode == UI_MODE_DISPLAY_CONFIG) ? DISPLAY_ROW_SAVE + 1 : DISPLAY_ROW_SAVE + 2;
        case TAB_KIND_KEYBOARD:
            return INPUT_ACT_COUNT + 2; /* 10 actions + Reset Defaults + Save/Back */
        case TAB_KIND_GAMEPAD:
            return INPUT_ACT_COUNT + 4; /* Stick + Deadzone + 10 actions + Reset Defaults + Save/Back */
        case TAB_KIND_ACTIONS:
            return 5; /* A, B, R + Reset Defaults + Save/Back */
        case TAB_KIND_MODS:
            return OverlayMenu_ModsRowCount();
        default:
            return 0;
    }
}

static void SetTabForMode(ActiveUiMode mode, int newTab)
{
    int count = GetTabCount(mode);
    if (count <= 1) {
        return;
    }
    int t = ((newTab % count) + count) % count;
    if (mode == UI_MODE_QUICK) {
        sActiveTab = t;
        sCursor = 0;
    } else if (mode == UI_MODE_PAUSE_CONFIG) {
        sPauseConfigTab = t;
        sPauseConfigCursor = 0;
    } else if (mode == UI_MODE_BTN_CONFIG) {
        sEmbeddedTab = t;
        sEmbeddedCursor = 0;
    }
    sListeningMode = 0;
    Input_ClearTransientState();
    m4aSongNumStart(SFX_DPAD_SELECT);
}

static void ClearGameInputEdges(void)
{
    gHeldKeys = 0;
    gHeldKeysPrev = 0;
    gHeldKeysRaw = 0;
    gKeysDown = 0;
    gKeysUp = 0;
    gKeysAutoRepeat = 0;
    REG_KEYINPUT = KEYS_MASK;
}

static void ClearQuickSurface(void)
{
    memset(sQuickBgr555, 0, sizeof(sQuickBgr555));
    memset(sQuickRgba, 0, sizeof(sQuickRgba));
}

static void RequestExitForMode(ActiveUiMode mode)
{
    if (mode == UI_MODE_QUICK) {
        OverlayMenu_Close();
    } else if (mode == UI_MODE_PAUSE_CONFIG) {
        sPauseConfigExitRequested = TRUE;
        sListeningMode = 0;
        Input_SuppressButtonsUntilReleased(SELECT_BUTTON | A_BUTTON | B_BUTTON | START_BUTTON);
        Input_ClearTransientState();
        ClearGameInputEdges();
        ClearQuickSurface();
    } else if (mode == UI_MODE_BTN_CONFIG) {
        sEmbeddedExitRequested = TRUE;
    } else if (mode == UI_MODE_DISPLAY_CONFIG) {
        sDisplayExitRequested = TRUE;
    } else if (mode == UI_MODE_MODS_CONFIG) {
        ModLoader_SaveOrder();
        Settings_Save();
        sModsExitRequested = TRUE;
    }
}

/* ---------- Public Lifecycle & Bridge APIs ---------- */

void OverlayMenu_Init(void)
{
    sMenuOpen = FALSE;
    sActiveTab = 0;
    sCursor = 0;
    sPauseMenuActive = FALSE;
    sPauseConfigOpen = FALSE;
    sPauseConfigTab = 0;
    sPauseConfigCursor = 0;
    sPauseConfigExitRequested = FALSE;
    sEmbeddedButtonConfig = FALSE;
    sEmbeddedTab = 0;
    sEmbeddedCursor = 0;
    sEmbeddedExitRequested = FALSE;
    sEmbeddedDisplayConfig = FALSE;
    sDisplayCursor = 0;
    sDisplayExitRequested = FALSE;
    sEmbeddedModsConfig = FALSE;
    sModsCursor = 0;
    sModsExitRequested = FALSE;
    sEmbeddedSlideX = 0;
    sListeningMode = 0;
    sListeningAction = 0;
    sToastMsg[0] = '\0';
    sToastFrames = 0;
    sAnimFrame = 0;
    sPrevPadMask = 0;
    ClearQuickSurface();
}

bool32 OverlayMenu_IsOpen(void) { return sMenuOpen ? TRUE : FALSE; }

void OverlayMenu_Toggle(void)
{
    if (sPauseConfigOpen && !sMenuOpen) {
        /* Close pause pop-up config cleanly instead of stacking quick menu on top */
        RequestExitForMode(UI_MODE_PAUSE_CONFIG);
        return;
    }
    sMenuOpen = !sMenuOpen;
    sCursor = 0;
    sListeningMode = 0;
    if (!sMenuOpen) {
        Input_SuppressButtonsUntilReleased(SELECT_BUTTON | A_BUTTON | B_BUTTON | START_BUTTON);
        ClearGameInputEdges();
        ClearQuickSurface();
    }
    Input_ClearTransientState();
}

void OverlayMenu_Close(void)
{
    sMenuOpen = FALSE;
    sListeningMode = 0;
    Input_SuppressButtonsUntilReleased(SELECT_BUTTON | A_BUTTON | B_BUTTON | START_BUTTON);
    Input_ClearTransientState();
    ClearGameInputEdges();
    ClearQuickSurface();
}

void OverlayMenu_OnButtonConfigEnter(void)
{
    sEmbeddedButtonConfig = TRUE;
    sEmbeddedExitRequested = FALSE;
    sListeningMode = 0;
    sEmbeddedTab = Input_WasLastInputGamepad() ? 1 : 0;
    sEmbeddedCursor = 0;
    sPrevPadMask = Input_GetMenuNavMask();
    Input_ClearTransientState();
}

void OverlayMenu_OnButtonConfigExit(void)
{
    sEmbeddedButtonConfig = FALSE;
    sEmbeddedExitRequested = FALSE;
    sListeningMode = 0;
}

bool32 OverlayMenu_IsEmbeddedButtonConfig(void) { return sEmbeddedButtonConfig ? TRUE : FALSE; }

bool32 OverlayMenu_IsEmbeddedCapturingInput(void)
{
    return (sEmbeddedButtonConfig || sEmbeddedDisplayConfig || sEmbeddedModsConfig) ? TRUE : FALSE;
}

bool32 OverlayMenu_ConsumeButtonConfigExitRequest(void)
{
    if (!sEmbeddedExitRequested) {
        return FALSE;
    }
    sEmbeddedExitRequested = FALSE;
    sEmbeddedButtonConfig = FALSE;
    sListeningMode = 0;
    Input_SuppressButtonsUntilReleased(SELECT_BUTTON | A_BUTTON | B_BUTTON | START_BUTTON);
    Input_ClearTransientState();
    return TRUE;
}

void OverlayMenu_SetEmbeddedTabForTest(int tab)
{
    if (sEmbeddedButtonConfig) {
        sEmbeddedTab = ((tab % BTN_TAB_COUNT) + BTN_TAB_COUNT) % BTN_TAB_COUNT;
        sEmbeddedCursor = 0;
        sListeningMode = 0;
        Input_ClearTransientState();
    }
}

void OverlayMenu_RequestEmbeddedExitForTest(void)
{
    if (sEmbeddedButtonConfig) {
        sEmbeddedExitRequested = TRUE;
    }
}

void OverlayMenu_SetEmbeddedSlideOffset(s16 slideX) { sEmbeddedSlideX = slideX; }

void OverlayMenu_OnDisplayConfigEnter(void)
{
    sEmbeddedDisplayConfig = TRUE;
    sDisplayExitRequested = FALSE;
    sDisplayCursor = 0;
    sListeningMode = 0;
    sPrevPadMask = Input_GetMenuNavMask();
    Input_ClearTransientState();
}

void OverlayMenu_OnDisplayConfigExit(void)
{
    sEmbeddedDisplayConfig = FALSE;
    sDisplayExitRequested = FALSE;
    sListeningMode = 0;
}

bool32 OverlayMenu_IsEmbeddedDisplayConfig(void) { return sEmbeddedDisplayConfig ? TRUE : FALSE; }

bool32 OverlayMenu_ConsumeDisplayConfigExitRequest(void)
{
    if (!sDisplayExitRequested) {
        return FALSE;
    }
    sDisplayExitRequested = FALSE;
    sEmbeddedDisplayConfig = FALSE;
    sListeningMode = 0;
    Input_SuppressButtonsUntilReleased(SELECT_BUTTON | A_BUTTON | B_BUTTON | START_BUTTON);
    Input_ClearTransientState();
    return TRUE;
}

void OverlayMenu_SetDisplayTabForTest(int tab)
{
    (void)tab;
    if (sEmbeddedDisplayConfig) {
        sDisplayCursor = 0;
        Input_ClearTransientState();
    }
}

void OverlayMenu_RequestDisplayExitForTest(void)
{
    if (sEmbeddedDisplayConfig) {
        sDisplayExitRequested = TRUE;
    }
}

void OverlayMenu_OnModsConfigEnter(void)
{
    ModLoader_RefreshDiscovery();
    sEmbeddedModsConfig = TRUE;
    sModsExitRequested = FALSE;
    sModsCursor = (ModLoader_GetModCount() == 0) ? 1 : 0;
    sListeningMode = 0;
    sPrevPadMask = Input_GetMenuNavMask();
    Input_ClearTransientState();
}

void OverlayMenu_OnModsConfigExit(void)
{
    sEmbeddedModsConfig = FALSE;
    sModsExitRequested = FALSE;
    sListeningMode = 0;
}

bool32 OverlayMenu_IsEmbeddedModsConfig(void) { return sEmbeddedModsConfig ? TRUE : FALSE; }

bool32 OverlayMenu_ConsumeModsConfigExitRequest(void)
{
    if (!sModsExitRequested) {
        return FALSE;
    }
    sModsExitRequested = FALSE;
    sEmbeddedModsConfig = FALSE;
    sListeningMode = 0;
    Input_SuppressButtonsUntilReleased(SELECT_BUTTON | A_BUTTON | B_BUTTON | START_BUTTON);
    Input_ClearTransientState();
    return TRUE;
}

void OverlayMenu_RequestModsExitForTest(void)
{
    if (sEmbeddedModsConfig) {
        sModsExitRequested = TRUE;
    }
}

void OverlayMenu_SetPauseMenuActive(bool32 active)
{
    sPauseMenuActive = active ? TRUE : FALSE;
    if (!active) {
        sPauseConfigOpen = FALSE;
        sPauseConfigExitRequested = FALSE;
        sListeningMode = 0;
        ClearQuickSurface();
    }
}

void OverlayMenu_OnPauseConfigEnter(void)
{
    sPauseConfigOpen = TRUE;
    sPauseConfigExitRequested = FALSE;
    sPauseConfigCursor = 0;
    sListeningMode = 0;
    sPrevPadMask = Input_GetMenuNavMask();
    Input_ClearTransientState();
}

void OverlayMenu_OnPauseConfigExit(void)
{
    bool32 wasOpen = (sPauseConfigOpen || sPauseConfigExitRequested);
    sPauseConfigOpen = FALSE;
    sPauseConfigExitRequested = FALSE;
    sListeningMode = 0;
    ClearQuickSurface();
    if (wasOpen) {
        Input_SuppressButtonsUntilReleased(SELECT_BUTTON | A_BUTTON | B_BUTTON | START_BUTTON);
        Input_ClearTransientState();
        ClearGameInputEdges();
    }
}

bool32 OverlayMenu_IsPauseConfigOpen(void) { return sPauseConfigOpen ? TRUE : FALSE; }

bool32 OverlayMenu_ConsumePauseConfigExitRequest(void)
{
    if (!sPauseConfigExitRequested) {
        return FALSE;
    }
    sPauseConfigExitRequested = FALSE;
    sPauseConfigOpen = FALSE;
    sListeningMode = 0;
    Input_SuppressButtonsUntilReleased(SELECT_BUTTON | A_BUTTON | B_BUTTON | START_BUTTON);
    Input_ClearTransientState();
    ClearGameInputEdges();
    ClearQuickSurface();
    return TRUE;
}

void OverlayMenu_SetPauseConfigTabForTest(int tab)
{
    if (sPauseConfigOpen) {
        sPauseConfigTab = ((tab % PARITY_TAB_COUNT) + PARITY_TAB_COUNT) % PARITY_TAB_COUNT;
        sPauseConfigCursor = 0;
        sListeningMode = 0;
        Input_ClearTransientState();
    }
}

/* ---------- Action Activation & Adjustment ---------- */

static void ActivateRow(ActiveUiMode mode, int dir, bool32 isConfirm, SDL_Window *window, SDL_Renderer *renderer, u32 *fullScreenFlags)
{
    int tab = GetCurrentTabIndex(mode);
    TabKind kind = GetTabKind(mode, tab);
    int cursor = *GetCursorPtr(mode);
    bool isEmbeddedInOptions = (mode == UI_MODE_BTN_CONFIG || mode == UI_MODE_DISPLAY_CONFIG || mode == UI_MODE_MODS_CONFIG);
    bool saveImmediately = (isEmbeddedInOptions || mode == UI_MODE_PAUSE_CONFIG);

    if (kind == TAB_KIND_DISPLAY) {
        switch (cursor) {
            case 0: {
                int m = (int)gAspectRatioMode + (dir != 0 ? dir : 1);
                if (m < 0)
                    m = ASPECT_COUNT - 1;
                if (m >= ASPECT_COUNT)
                    m = 0;
                VideoConfig_SetAspectRatio((AspectRatioMode)m);
                m4aSongNumStart(SFX_DPAD_SELECT);
                if (saveImmediately)
                    Settings_Save();
                break;
            }
            case 1:
                if (dir != 0) {
                    VideoConfig_StepCameraZoom(dir);
                    m4aSongNumStart(SFX_DPAD_SELECT);
                    if (saveImmediately)
                        Settings_Save();
                } else if (isConfirm) {
                    VideoConfig_ResetCameraZoom();
                    m4aSongNumStart(SFX_SELECT);
                    if (saveImmediately)
                        Settings_Save();
                }
                break;
            case 2:
                VideoConfig_SetHudScaleMode(gHudScaleMode == HUD_SCALE_FIXED_1X ? HUD_SCALE_WITH_ZOOM : HUD_SCALE_FIXED_1X);
                m4aSongNumStart(SFX_DPAD_SELECT);
                if (saveImmediately)
                    Settings_Save();
                break;
            case 3:
                VideoConfig_SetMenuPillarbox(!gMenuPillarbox);
                m4aSongNumStart(SFX_DPAD_SELECT);
                if (saveImmediately)
                    Settings_Save();
                break;
            case 4:
                gUserSettings.vsync = !gUserSettings.vsync;
#if SDL_VERSION_ATLEAST(2, 0, 18)
                if (renderer != NULL) {
                    SDL_RenderSetVSync(renderer, gUserSettings.vsync ? 1 : 0);
                }
#endif
                m4aSongNumStart(SFX_DPAD_SELECT);
                if (saveImmediately)
                    Settings_Save();
                break;
            case 5:
                gUserSettings.fullscreen = !gUserSettings.fullscreen;
                if (window != NULL && fullScreenFlags != NULL) {
                    if (gUserSettings.fullscreen) {
                        *fullScreenFlags |= SDL_WINDOW_FULLSCREEN_DESKTOP;
                    } else {
                        *fullScreenFlags &= ~SDL_WINDOW_FULLSCREEN_DESKTOP;
                    }
                    SDL_SetWindowFullscreen(window, *fullScreenFlags);
                }
                m4aSongNumStart(SFX_DPAD_SELECT);
                if (saveImmediately)
                    Settings_Save();
                break;
            case DISPLAY_ROW_BUS_FIRST:
            case DISPLAY_ROW_BUS_FIRST + 1:
            case DISPLAY_ROW_BUS_FIRST + 2:
            case DISPLAY_ROW_BUS_FIRST + 3:
            case DISPLAY_ROW_BUS_FIRST + 4: {
                /* left / right: volume in steps of 10%; confirm: mute on / off */
                int bus = kDisplayRowBus[cursor - DISPLAY_ROW_BUS_FIRST];
                if (dir != 0) {
                    int step = (int)(ModAudio_BusVolume(bus) * 10.0f + 0.5f) + dir;
                    ModAudio_SetBusVolume(bus, (float)((step < 0) ? 0 : (step > 10) ? 10 : step) / 10.0f);
                    ModAudio_SetBusMuted(bus, FALSE);
                } else if (isConfirm) {
                    ModAudio_SetBusMuted(bus, !ModAudio_BusMuted(bus));
                } else {
                    break;
                }
                m4aSongNumStart(SFX_DPAD_SELECT);
                if (saveImmediately)
                    Settings_Save();
                break;
            }
            case DISPLAY_ROW_SAVE:
                if (isConfirm) {
                    if (isEmbeddedInOptions) {
                        Settings_Save();
                        RequestExitForMode(mode);
                    } else {
                        m4aSongNumStart(SFX_SELECT);
                        SetToast(Settings_Save() ? "SAVED SETTINGS" : "SAVE FAILED");
                    }
                }
                break;
            case DISPLAY_ROW_SAVE + 1:
                if (isConfirm && !isEmbeddedInOptions) {
                    m4aSongNumStart(SFX_SELECT);
                    Settings_Save();
                    if (mode == UI_MODE_PAUSE_CONFIG) {
                        OverlayMenu_OnPauseConfigExit();
                    } else {
                        OverlayMenu_Close();
                    }
                    Platform_RequestReturnToTitle();
                }
                break;
        }
    } else if (kind == TAB_KIND_KEYBOARD) {
        if (cursor < INPUT_ACT_COUNT) {
            if (isConfirm) {
                m4aSongNumStart(SFX_SELECT);
                sListeningMode = 1;
                sListeningAction = cursor;
            }
        } else if (cursor == INPUT_ACT_COUNT) {
            if (isConfirm) {
                m4aSongNumStart(SFX_SELECT);
                InputConfig_ResetKbMouseDefaults(gUserSettings.kbMouseBinds);
                Settings_Save();
                SetToast("RESET DEFAULTS");
            }
        } else if (isConfirm) {
            if (isEmbeddedInOptions) {
                Settings_Save();
                RequestExitForMode(mode);
            } else {
                m4aSongNumStart(SFX_SELECT);
                SetToast(Settings_Save() ? "SAVED SETTINGS" : "SAVE FAILED");
            }
        }
    } else if (kind == TAB_KIND_GAMEPAD) {
        if (cursor == 0) {
            m4aSongNumStart(SFX_DPAD_SELECT);
            gUserSettings.controllerLeftStick = !gUserSettings.controllerLeftStick;
            Settings_Save();
        } else if (cursor == 1) {
            int step = (dir != 0) ? (dir * 1000) : 1000;
            m4aSongNumStart(SFX_DPAD_SELECT);
            gUserSettings.controllerDeadzone += step;
            if (gUserSettings.controllerDeadzone > 20000)
                gUserSettings.controllerDeadzone = 2000;
            if (gUserSettings.controllerDeadzone < 2000)
                gUserSettings.controllerDeadzone = 20000;
            Settings_Save();
        } else if (cursor < 2 + INPUT_ACT_COUNT) {
            if (isConfirm) {
                m4aSongNumStart(SFX_SELECT);
                sListeningMode = 2;
                sListeningAction = cursor - 2;
                Input_ResetPadCaptureState();
            }
        } else if (cursor == 2 + INPUT_ACT_COUNT) {
            if (isConfirm) {
                m4aSongNumStart(SFX_SELECT);
                InputConfig_ResetPadDefaults(gUserSettings.padBinds);
                gUserSettings.controllerLeftStick = TRUE;
                gUserSettings.controllerDeadzone = 8000;
                Settings_Save();
                SetToast("RESET DEFAULTS");
            }
        } else if (isConfirm) {
            if (isEmbeddedInOptions) {
                Settings_Save();
                RequestExitForMode(mode);
            } else {
                m4aSongNumStart(SFX_SELECT);
                SetToast(Settings_Save() ? "SAVED SETTINGS" : "SAVE FAILED");
            }
        }
    } else if (kind == TAB_KIND_ACTIONS) {
        if (cursor < 3) {
            if (isConfirm || dir != 0) {
                StepInGameButtonAction(cursor, (dir < 0) ? -1 : +1);
                m4aSongNumStart(SFX_DPAD_SELECT);
            }
        } else if (cursor == 3) {
            if (isConfirm) {
                ResetInGameButtonDefaults();
                m4aSongNumStart(SFX_SELECT);
                SetToast("RESET DEFAULTS");
            }
        } else if (isConfirm) {
            SaveGame_WriteIfChanged();
            if (isEmbeddedInOptions) {
                RequestExitForMode(mode);
            } else {
                m4aSongNumStart(SFX_SELECT);
                SetToast("SAVED ACTIONS");
            }
        }
    } else if (kind == TAB_KIND_MODS) {
        int count = ModLoader_GetModCount();
        int btnStart = ((count == 0) ? 1 : count) + Content_ConflictCount();
        if (count > 0 && cursor < count) {
            if (isConfirm || dir != 0) {
                const ModInfo *m = ModLoader_GetMod(cursor);
                if (m != NULL && m->missing) {
                    SetToast("FILE MISSING: GONE ON RESET");
                } else if (m != NULL) {
                    /* only recorded here; the mods in force change on Reset Game */
                    m4aSongNumStart(SFX_DPAD_SELECT);
                    ModLoader_SetModEnabled(cursor, !m->enabled);
                    ModLoader_SaveOrder();
                    SetToast("APPLIES ON RESET GAME");
                }
            }
        } else if (cursor == btnStart && isConfirm) {
            m4aSongNumStart(SFX_SELECT);
            if (ModLoader_PromptOpenModsFolder(window)) {
                SetToast("OPENED MOD FOLDER");
                int newCount = ModLoader_GetModCount();
                if (newCount == 0) {
                    sModsCursor = 0;
                } else if (sModsCursor >= newCount + 4) {
                    sModsCursor = newCount;
                }
            } else {
                SetToast("CANCELLED");
            }
        } else if (cursor == btnStart + 1 && isConfirm) {
            m4aSongNumStart(SFX_SELECT);
            /* the mods are applied by the reset itself, once nothing of the game is running */
            ModLoader_SaveOrder();
            Settings_Save();
            OverlayMenu_Init();
            Platform_RequestSoftResetApplyingMods();
        } else if (cursor == btnStart + 2 && isConfirm) {
            if (CExtractor_EnsureVanilla(TRUE)) {
                m4aSongNumStart(SFX_SELECT);
                /* re-extracted vanilla/ on disk: apply cleanly via soft reset + ModLoader_Reload() */
                ModLoader_SaveOrder();
                Settings_Save();
                OverlayMenu_Init();
                Platform_RequestSoftResetApplyingMods();
            } else {
                m4aSongNumStart(SFX_ABORT);
                SetToast("RE-EXTRACT FAILED");
            }
        } else if (cursor == btnStart + 3 && isConfirm) {
            RequestExitForMode(mode);
        }
    }
}

/* ---------- Layout & In-Engine / Pause Menu Rendering ---------- */

typedef struct {
    int cardX;
    int cardY;
    int cardW;
    int cardH;
    int tabY;
    int statusY;
    int listY;
    int step;
    int visibleRows;
    int footerY;
    bool drawCardBg;
    u16 opaqueMask;
} Sa3UiLayout;

static Sa3UiLayout GetLayoutForMode(ActiveUiMode mode)
{
    Sa3UiLayout l;
    if (mode == UI_MODE_PAUSE_CONFIG) {
        l.cardX = 10;
        l.cardY = 17;
        l.cardW = 220;
        l.cardH = 140;
        l.tabY = 22;
        l.drawCardBg = TRUE;
        l.opaqueMask = 0x8000u;
    } else if (mode == UI_MODE_QUICK) {
        l.cardX = 10;
        l.cardY = 8;
        l.cardW = 220;
        l.cardH = 144;
        l.tabY = 14;
        l.drawCardBg = TRUE;
        l.opaqueMask = 0x8000u;
    } else {
        /* Aligned directly inside real TILEMAP_OPTIONS_BG1 yellow card (x=22..222, y=20..153) */
        l.cardX = 24 + sEmbeddedSlideX;
        l.cardY = 22;
        l.cardW = 196;
        l.cardH = 128;
        l.tabY = 23;
        l.drawCardBg = FALSE;
        l.opaqueMask = 0;
    }

    TabKind kind = GetTabKind(mode, GetCurrentTabIndex(mode));
    bool hasStatus = (kind == TAB_KIND_GAMEPAD || kind == TAB_KIND_MODS);
    l.statusY = l.tabY + 13;

    if (kind == TAB_KIND_DISPLAY) {
        l.listY = l.tabY + 15;
        l.step = 13;
        l.visibleRows = (mode == UI_MODE_DISPLAY_CONFIG) ? 7 : 8;
    } else if (hasStatus) {
        l.listY = l.statusY + 12;
        l.step = 15;
        l.visibleRows = (l.cardY + l.cardH - 16 - l.listY) / l.step;
        if (l.visibleRows < 5)
            l.visibleRows = 5;
    } else {
        l.listY = l.tabY + 16;
        l.step = 15;
        l.visibleRows = (l.cardY + l.cardH - 16 - l.listY) / l.step;
        if (l.visibleRows < 6)
            l.visibleRows = 6;
    }
    l.footerY = l.cardY + l.cardH - 12;
    return l;
}

static void ComputeTabStripRects(const Sa3UiLayout *l, ActiveUiMode mode, int outX[4], int outW[4])
{
    int count = GetTabCount(mode);
    const char *const *names = GetTabNames(mode);
    int padX = (mode == UI_MODE_BTN_CONFIG) ? 6 : 8;
    int gap = (mode == UI_MODE_BTN_CONFIG) ? 3 : 4;
    int totalW = 0;
    for (int i = 0; i < count; i++) {
        outW[i] = UiDraw_MeasureText(names[i]) + padX;
        totalW += outW[i];
        if (i + 1 < count)
            totalW += gap;
    }
    int tx = l->cardX + (l->cardW - totalW) / 2;
    for (int i = 0; i < count; i++) {
        outX[i] = tx;
        tx += outW[i] + gap;
    }
}

static void RenderSa3UiView(u16 *fb, int fbW, int fbH, ActiveUiMode mode)
{
    if (mode == UI_MODE_NONE) {
        return;
    }

    Sa3UiLayout l = GetLayoutForMode(mode);
    if (l.drawCardBg) {
        DrawSa3YellowCard(fb, fbW, fbH, l.cardX, l.cardY, l.cardW, l.cardH, l.opaqueMask);
    }

    /* Slanted SA3 Pill Tabs */
    int tabCount = GetTabCount(mode);
    int curTab = GetCurrentTabIndex(mode);
    const char *const *tabNames = GetTabNames(mode);
    int tx[4], tw[4];
    ComputeTabStripRects(&l, mode, tx, tw);
    for (int t = 0; t < tabCount; t++) {
        bool active = (t == curTab);
        DrawSa3SlantedPill(fb, fbW, fbH, tx[t], l.tabY, tw[t], 12, active ? kSa3UiPal.activePillFill : kSa3UiPal.greenPillFill, active,
                           l.opaqueMask);
        int textW = UiDraw_MeasureText(tabNames[t]);
        int textX = tx[t] + (tw[t] - textW) / 2 + 1;
        DrawPillText(fb, fbW, fbH, textX, l.tabY, tx[t] + tw[t] - 1, tabNames[t], active, l.opaqueMask);
    }

    TabKind kind = GetTabKind(mode, curTab);
    int cursor = *GetCursorPtr(mode);
    int totalRows = GetRowCount(mode, kind);
    bool isEmbeddedInOptions = (mode == UI_MODE_BTN_CONFIG || mode == UI_MODE_DISPLAY_CONFIG || mode == UI_MODE_MODS_CONFIG);
    int cardRightMax = l.cardX + l.cardW - 6;

    if (kind == TAB_KIND_GAMEPAD) {
        char ctrl[48];
        Input_GetControllerSummary(ctrl, sizeof(ctrl));
        DrawUpperFitted(fb, fbW, fbH, l.cardX + 8, l.statusY - 1, cardRightMax, ctrl, kSa3UiPal.white, kSa3UiPal.yellowStripeLight, TRUE,
                        l.opaqueMask);
    } else if (kind == TAB_KIND_MODS) {
        int activeCount = 0;
        int count = ModLoader_GetModCount();
        for (int m = 0; m < count; m++) {
            const ModInfo *info = ModLoader_GetMod(m);
            if (info != NULL && info->enabled) {
                activeCount++;
            }
        }
        char modSummary[48];
        snprintf(modSummary, sizeof(modSummary), "%d .ZIP MODS  (%d ENABLED)", count, activeCount);
        DrawUpperFitted(fb, fbW, fbH, l.cardX + 8, l.statusY - 1, cardRightMax, modSummary, kSa3UiPal.white, kSa3UiPal.yellowStripeLight,
                        TRUE, l.opaqueMask);
    }

    int start = (cursor >= l.visibleRows) ? (cursor - l.visibleRows + 1) : 0;
    if (start > 0) {
        UiDraw_Text(fb, fbW, fbH, l.cardX + l.cardW - 10, l.listY - 2, l.cardX + l.cardW - 2, "^", kSa3UiPal.white, kSa3UiPal.goldBar,
                           kSa3UiPal.black, TRUE, l.opaqueMask);
    }
    if (start + l.visibleRows < totalRows) {
        UiDraw_Text(fb, fbW, fbH, l.cardX + l.cardW - 10, l.listY + l.visibleRows * l.step - 10, l.cardX + l.cardW - 2, "v",
                           kSa3UiPal.white, kSa3UiPal.goldBar, kSa3UiPal.black, TRUE, l.opaqueMask);
    }

    for (int i = start; i < totalRows && (i - start) < l.visibleRows; i++) {
        int ry = l.listY + (i - start) * l.step;
        bool sel = (cursor == i);
        int pillH = (l.step <= 13) ? 11 : 12;

        if (sel) {
            DrawSa3CyanFrame(fb, fbW, fbH, l.cardX + 4, ry - 1, l.cardW - 14, pillH + 2, l.opaqueMask);
        }

        const char *leftLabel = "";
        char rightVal[40] = "";
        bool hasArrows = FALSE;
        bool listening = FALSE;
        bool isFullActionBtn = FALSE;
        bool isInfoOnly = FALSE;

        if (kind == TAB_KIND_DISPLAY) {
            static const char *const kDispLabels[DISPLAY_ROW_SAVE] = { "ASPECT RATIO", "FIELD OF VIEW", "HUD SCALE",     "PILLARBOX",
                                                                      "VSYNC",        "FULLSCREEN",    "MASTER VOLUME", "MUSIC VOLUME",
                                                                      "SFX VOLUME",   "VOICE VOLUME",  "JINGLE VOLUME" };
            if (i < DISPLAY_ROW_SAVE) {
                leftLabel = kDispLabels[i];
                hasArrows = TRUE;
                switch (i) {
                    case 0:
                        snprintf(rightVal, sizeof(rightVal), "%s", VideoConfig_GetAspectRatioId(gAspectRatioMode));
                        break;
                    case 1:
                        snprintf(rightVal, sizeof(rightVal), "%.2fX", gCameraZoomTarget);
                        break;
                    case 2:
                        snprintf(rightVal, sizeof(rightVal), "%s", (gHudScaleMode == HUD_SCALE_FIXED_1X) ? "FIXED 1.0X" : "WITH FOV");
                        break;
                    case 3:
                        snprintf(rightVal, sizeof(rightVal), "%s", gMenuPillarbox ? "ON" : "OFF");
                        break;
                    case 4:
                        snprintf(rightVal, sizeof(rightVal), "%s", gUserSettings.vsync ? "ON" : "OFF");
                        break;
                    case 5:
                        snprintf(rightVal, sizeof(rightVal), "%s", gUserSettings.fullscreen ? "ON" : "OFF");
                        break;
                    default: {
                        int bus = kDisplayRowBus[i - DISPLAY_ROW_BUS_FIRST];
                        if (ModAudio_BusMuted(bus)) {
                            snprintf(rightVal, sizeof(rightVal), "MUTED");
                        } else {
                            snprintf(rightVal, sizeof(rightVal), "%d%%", (int)(ModAudio_BusVolume(bus) * 100.0f + 0.5f));
                        }
                        break;
                    }
                }
            } else if (i == DISPLAY_ROW_SAVE) {
                isFullActionBtn = TRUE;
                leftLabel = isEmbeddedInOptions ? "BACK TO OPTIONS" : "SAVE SETTINGS";
            } else {
                isFullActionBtn = TRUE;
                leftLabel = "RETURN TO TITLE";
            }
        } else if (kind == TAB_KIND_KEYBOARD) {
            if (i < INPUT_ACT_COUNT) {
                leftLabel = InputConfig_GetActionLabel((InputAction)i);
                listening = (sListeningMode == 1 && sListeningAction == i);
                snprintf(rightVal, sizeof(rightVal), "%.14s", gUserSettings.kbMouseBinds[i]);
            } else if (i == INPUT_ACT_COUNT) {
                isFullActionBtn = TRUE;
                leftLabel = "RESET DEFAULTS";
            } else {
                isFullActionBtn = TRUE;
                leftLabel = isEmbeddedInOptions ? "BACK TO OPTIONS" : "SAVE SETTINGS";
            }
        } else if (kind == TAB_KIND_GAMEPAD) {
            if (i == 0) {
                leftLabel = "LEFT STICK";
                hasArrows = TRUE;
                snprintf(rightVal, sizeof(rightVal), "%s", gUserSettings.controllerLeftStick ? "ON" : "OFF");
            } else if (i == 1) {
                int pct = (gUserSettings.controllerDeadzone * 100 + 16383) / 32767;
                leftLabel = "DEADZONE";
                hasArrows = TRUE;
                snprintf(rightVal, sizeof(rightVal), "%d%%", pct);
            } else if (i < 2 + INPUT_ACT_COUNT) {
                int actIdx = i - 2;
                leftLabel = InputConfig_GetActionLabel((InputAction)actIdx);
                listening = (sListeningMode == 2 && sListeningAction == actIdx);
                snprintf(rightVal, sizeof(rightVal), "%.14s", gUserSettings.padBinds[actIdx]);
            } else if (i == 2 + INPUT_ACT_COUNT) {
                isFullActionBtn = TRUE;
                leftLabel = "RESET DEFAULTS";
            } else {
                isFullActionBtn = TRUE;
                leftLabel = isEmbeddedInOptions ? "BACK TO OPTIONS" : "SAVE SETTINGS";
            }
        } else if (kind == TAB_KIND_ACTIONS) {
            if (i < 3) {
                leftLabel = kGbaButtonLabels[i];
                hasArrows = TRUE;
                snprintf(rightVal, sizeof(rightVal), "%s", kInGameActionNames[GetInGameActionForButton(i)]);
            } else if (i == 3) {
                isFullActionBtn = TRUE;
                leftLabel = "RESET DEFAULTS";
            } else {
                isFullActionBtn = TRUE;
                leftLabel = isEmbeddedInOptions ? "BACK TO OPTIONS" : "SAVE SETTINGS";
            }
        } else {
            int rowKind;
            leftLabel = OverlayMenu_ModsRow(i, &rowKind, rightVal, sizeof(rightVal));
            isInfoOnly = (rowKind == OVERLAY_MODS_ROW_INFO);
            isFullActionBtn = (rowKind == OVERLAY_MODS_ROW_BUTTON);
        }

        if (isInfoOnly) {
            DrawUpperFitted(fb, fbW, fbH, l.cardX + 9, ry, cardRightMax, leftLabel, kSa3UiPal.white, kSa3UiPal.yellowStripeLight, TRUE,
                            l.opaqueMask);
        } else if (isFullActionBtn) {
            int btnW = l.cardW - 26;
            int btnX = l.cardX + 12;
            DrawSa3SlantedPill(fb, fbW, fbH, btnX, ry, btnW, pillH, sel ? kSa3UiPal.activePillFill : kSa3UiPal.greenPillFill, FALSE,
                               l.opaqueMask);
            char fitted[48];
            FormatFittingUpper(leftLabel, btnW - 8, fitted, sizeof(fitted));
            int tw = UiDraw_MeasureText(fitted);
            DrawPillText(fb, fbW, fbH, btnX + (btnW - tw) / 2 + 1, ry, btnX + btnW - 2, fitted, sel, l.opaqueMask);
        } else {
            int pillW = (kind == TAB_KIND_MODS) ? 42
                        : ((kind == TAB_KIND_ACTIONS) ? 66 : ((kind == TAB_KIND_DISPLAY) ? 72 : 68));
            int pillX = l.cardX + l.cardW - pillW - 14;
            int maxLabelRight = pillX - 22;
            DrawUpperFitted(fb, fbW, fbH, l.cardX + 8, ry, maxLabelRight, leftLabel,
                            sel ? kSa3UiPal.activePillTextTop : kSa3UiPal.white,
                            sel ? kSa3UiPal.activePillTextBot : kSa3UiPal.yellowStripeLight, TRUE, l.opaqueMask);
            DrawSa3RedDots(fb, fbW, fbH, pillX - 19, ry + 3, 2, l.opaqueMask);

            u16 pFill = sel ? kSa3UiPal.activePillFill : kSa3UiPal.greenPillFill;
            if (listening && ((sAnimFrame >> 3) & 1)) {
                pFill = kSa3UiPal.flashPillFill;
            }
            DrawSa3SlantedPill(fb, fbW, fbH, pillX, ry, pillW, pillH, pFill, FALSE, l.opaqueMask);

            const char *dispVal = listening ? "PRESS..." : rightVal;
            char upVal[40];
            FormatFittingUpper(dispVal, pillW - 6, upVal, sizeof(upVal));
            int vw = UiDraw_MeasureText(upVal);
            DrawPillText(fb, fbW, fbH, pillX + (pillW - vw) / 2 + 1, ry, pillX + pillW - 1, upVal, sel, l.opaqueMask);

            if (sel && hasArrows) {
                DrawSa3Arrow(fb, fbW, fbH, pillX - 6, ry + 2, -1, kSa3UiPal.yellowStripeLight, l.opaqueMask);
                DrawSa3Arrow(fb, fbW, fbH, pillX + pillW + 2, ry + 2, +1, kSa3UiPal.yellowStripeLight, l.opaqueMask);
            }
        }
    }

    if (sListeningMode != 0) {
        const char *msg = (sListeningMode == 1) ? "KEY/MOUSE (ESC:CNCL DEL:CLR)" : "PAD BTN (ESC:CNCL DEL:CLR)";
        DrawUpperFitted(fb, fbW, fbH, l.cardX + 8, l.footerY, cardRightMax, msg, kSa3UiPal.white, kSa3UiPal.yellowStripeLight, TRUE,
                        l.opaqueMask);
    } else if (sToastFrames > 0) {
        sToastFrames--;
        DrawUpperFitted(fb, fbW, fbH, l.cardX + 8, l.footerY, cardRightMax, sToastMsg, kSa3UiPal.greenPillFill, kSa3UiPal.white, TRUE,
                        l.opaqueMask);
    } else {
        const char *footer;
        if (mode == UI_MODE_MODS_CONFIG) {
            footer = "A:SEL  [/]:ORDER  B:BACK";
        } else if (mode == UI_MODE_DISPLAY_CONFIG) {
            footer = "L/R:CHG  A:RST  B:BACK";
        } else if (mode == UI_MODE_PAUSE_CONFIG) {
            footer = (kind == TAB_KIND_DISPLAY || kind == TAB_KIND_ACTIONS) ? "L/R:CHG  Q/E:TAB  SEL:GAME" : "A:SET  Q/E:TAB  SEL:GAME";
        } else if (isEmbeddedInOptions) {
            footer = (kind == TAB_KIND_ACTIONS) ? "L/R:CHG  Q/E:TAB  B:BACK" : "A:SET  Q/E:TAB  B:BACK";
        } else {
            footer = (kind == TAB_KIND_DISPLAY || kind == TAB_KIND_ACTIONS) ? "L/R:CHG  Q/E:TAB  F1:CLOSE" : "A:SET  Q/E:TAB  F1:CLOSE";
        }
        DrawUpperFitted(fb, fbW, fbH, l.cardX + 8, l.footerY, cardRightMax, footer, kSa3UiPal.white, kSa3UiPal.yellowStripeLight, TRUE,
                        l.opaqueMask);
    }
}

void OverlayMenu_RenderInEngine(u16 *fb, int fbW, int fbH)
{
    if (fb == NULL || fbW <= 0 || fbH <= 0) {
        return;
    }
    sAnimFrame++;
    if (!sMenuOpen && !sPauseConfigOpen && (sEmbeddedButtonConfig || sEmbeddedDisplayConfig || sEmbeddedModsConfig)) {
        ActiveUiMode mode = sEmbeddedButtonConfig ? UI_MODE_BTN_CONFIG
                                                  : (sEmbeddedDisplayConfig ? UI_MODE_DISPLAY_CONFIG : UI_MODE_MODS_CONFIG);
        if (sEmbeddedSlideX < 210) {
            RenderSa3UiView(fb, fbW, fbH, mode);
        }
    }
}

void OverlayMenu_Render(SDL_Renderer *renderer, int logicalW, int logicalH, const SDL_Rect *worldDstRect)
{
    bool32 drawPauseCfg = (sPauseConfigOpen && !sPauseConfigExitRequested && !sMenuOpen);
    bool32 drawPauseBanner = (!drawPauseCfg && sPauseMenuActive && !sMenuOpen);
    bool32 drawQuick = sMenuOpen;
    if (renderer == NULL || (!drawPauseCfg && !drawPauseBanner && !drawQuick)) {
        return;
    }
    sAnimFrame++;
    memset(sQuickBgr555, 0, sizeof(sQuickBgr555));

    if (drawPauseCfg) {
        DrawPauseSelectBanner(sQuickBgr555, QUICK_W, QUICK_H, 2, "SELECT FOR GAME");
        RenderSa3UiView(sQuickBgr555, QUICK_W, QUICK_H, UI_MODE_PAUSE_CONFIG);
    } else if (drawPauseBanner) {
        DrawPauseSelectBanner(sQuickBgr555, QUICK_W, QUICK_H, 4, "SELECT FOR CONFIG");
    } else if (drawQuick) {
        RenderSa3UiView(sQuickBgr555, QUICK_W, QUICK_H, UI_MODE_QUICK);
    }

    if (sQuickTexture == NULL || sQuickRenderer != renderer) {
        if (sQuickTexture != NULL) {
            SDL_DestroyTexture(sQuickTexture);
        }
        sQuickTexture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STREAMING, QUICK_W, QUICK_H);
        if (sQuickTexture == NULL) {
            return;
        }
        sQuickRenderer = renderer;
        SDL_SetTextureBlendMode(sQuickTexture, SDL_BLENDMODE_BLEND);
#if SDL_VERSION_ATLEAST(2, 0, 12)
        SDL_SetTextureScaleMode(sQuickTexture, SDL_ScaleModeNearest);
#endif
    }

    for (int i = 0; i < QUICK_W * QUICK_H; i++) {
        u16 c = sQuickBgr555[i];
        if (c & 0x8000u) {
            u32 r5 = c & 0x1Fu;
            u32 g5 = (c >> 5) & 0x1Fu;
            u32 b5 = (c >> 10) & 0x1Fu;
            u32 r8 = (r5 << 3) | (r5 >> 2);
            u32 g8 = (g5 << 3) | (g5 >> 2);
            u32 b8 = (b5 << 3) | (b5 >> 2);
            sQuickRgba[i] = 0xFF000000u | (b8 << 16) | (g8 << 8) | r8;
        } else {
            sQuickRgba[i] = 0;
        }
    }
    SDL_UpdateTexture(sQuickTexture, NULL, sQuickRgba, QUICK_W * sizeof(u32));

    int bx = (worldDstRect != NULL && worldDstRect->w > 0) ? worldDstRect->x : 0;
    int by = (worldDstRect != NULL && worldDstRect->w > 0) ? worldDstRect->y : 0;
    int bw = (worldDstRect != NULL && worldDstRect->w > 0) ? worldDstRect->w : logicalW;
    int bh = (worldDstRect != NULL && worldDstRect->w > 0) ? worldDstRect->h : logicalH;
    int dstH = bh;
    int dstW = (int)(((long long)dstH * QUICK_W + QUICK_H / 2) / QUICK_H);
    if (dstW > bw) {
        dstW = bw;
        dstH = (int)(((long long)dstW * QUICK_H + QUICK_W / 2) / QUICK_W);
    }
    SDL_Rect dst = { bx + (bw - dstW) / 2, by + (bh - dstH) / 2, dstW, dstH };
    SDL_RenderCopy(renderer, sQuickTexture, NULL, &dst);
}

/* ---------- Input Handling (Keyboard, Mouse, Gamepad) ---------- */

static bool32 HandleListeningKey(SDL_Keycode key, bool32 isRepeat)
{
    if (isRepeat) {
        return TRUE;
    }
    if (key == SDLK_ESCAPE) {
        sListeningMode = 0;
        SetToast("REMAP CANCELLED");
        m4aSongNumStart(SFX_ABORT);
        return TRUE;
    }
    if (key == SDLK_BACKSPACE || key == SDLK_DELETE) {
        if (sListeningMode == 1) {
            snprintf(gUserSettings.kbMouseBinds[sListeningAction], 32, "None");
        } else {
            snprintf(gUserSettings.padBinds[sListeningAction], 32, "None");
        }
        sListeningMode = 0;
        Settings_Save();
        SetToast("CLEARED BIND");
        m4aSongNumStart(SFX_SELECT);
        return TRUE;
    }
    if (sListeningMode == 1) {
        InputConfig_FormatKey(key, gUserSettings.kbMouseBinds[sListeningAction], 32);
        sListeningMode = 0;
        Settings_Save();
        SetToast("UPDATED KEY BIND");
        m4aSongNumStart(SFX_SELECT);
    }
    return TRUE;
}

bool32 OverlayMenu_HandleKeyDown(SDL_Keycode key, bool32 isRepeat, SDL_Window *window, SDL_Renderer *renderer, u32 *fullScreenFlags)
{
    ActiveUiMode mode = GetActiveUiMode();
    if (mode != UI_MODE_NONE && sListeningMode != 0) {
        return HandleListeningKey(key, isRepeat);
    }

    if (mode == UI_MODE_QUICK) {
        if (!isRepeat && (key == SDLK_F1 || key == SDLK_ESCAPE)) {
            OverlayMenu_Toggle();
            return TRUE;
        }
    } else if (mode == UI_MODE_PAUSE_CONFIG) {
        if (sPauseConfigExitRequested) {
            return TRUE;
        }
        if (!isRepeat && key == SDLK_F1) {
            OverlayMenu_Toggle();
            return TRUE;
        }
        if (!isRepeat && Input_IsKeyBoundToActionId(key, INPUT_ACT_SELECT)) {
            RequestExitForMode(mode);
            return TRUE;
        }
    } else if (mode != UI_MODE_NONE) {
        if (key == SDLK_F1 && !isRepeat) {
            OverlayMenu_Toggle();
            return TRUE;
        }
    } else {
        if (!isRepeat && key == SDLK_F1) {
            OverlayMenu_Toggle();
            return TRUE;
        }
        return FALSE;
    }

    TabKind kind = GetTabKind(mode, GetCurrentTabIndex(mode));
    int rows = GetRowCount(mode, kind);
    int *cursorPtr = GetCursorPtr(mode);

    switch (key) {
        case SDLK_q:
            if (!isRepeat)
                SetTabForMode(mode, GetCurrentTabIndex(mode) - 1);
            break;
        case SDLK_e:
        case SDLK_TAB:
            if (!isRepeat)
                SetTabForMode(mode, GetCurrentTabIndex(mode) + 1);
            break;
        case SDLK_w:
        case SDLK_UP:
            *cursorPtr = (*cursorPtr - 1 + rows) % rows;
            m4aSongNumStart(SFX_DPAD_SELECT);
            break;
        case SDLK_s:
        case SDLK_DOWN:
            *cursorPtr = (*cursorPtr + 1) % rows;
            m4aSongNumStart(SFX_DPAD_SELECT);
            break;
        case SDLK_a:
        case SDLK_LEFT:
            if (!isRepeat || (kind == TAB_KIND_DISPLAY && (*cursorPtr == 1 || (*cursorPtr >= DISPLAY_ROW_BUS_FIRST && *cursorPtr < DISPLAY_ROW_SAVE))) || (kind == TAB_KIND_GAMEPAD && *cursorPtr == 1)) {
                ActivateRow(mode, -1, FALSE, window, renderer, fullScreenFlags);
            }
            break;
        case SDLK_d:
        case SDLK_RIGHT:
            if (!isRepeat || (kind == TAB_KIND_DISPLAY && (*cursorPtr == 1 || (*cursorPtr >= DISPLAY_ROW_BUS_FIRST && *cursorPtr < DISPLAY_ROW_SAVE))) || (kind == TAB_KIND_GAMEPAD && *cursorPtr == 1)) {
                ActivateRow(mode, +1, FALSE, window, renderer, fullScreenFlags);
            }
            break;
        case SDLK_j:
        case SDLK_RETURN:
        case SDLK_SPACE:
        case SDLK_c:
            if (!isRepeat)
                ActivateRow(mode, 0, TRUE, window, renderer, fullScreenFlags);
            break;
        case SDLK_LEFTBRACKET:
            if (kind == TAB_KIND_MODS && *cursorPtr > 0 && *cursorPtr < ModLoader_GetModCount()) {
                if (ModLoader_MoveMod(*cursorPtr, -1)) {
                    (*cursorPtr)--;
                    SetToast("APPLIES ON RESET GAME");
                }
            }
            break;
        case SDLK_RIGHTBRACKET:
            if (kind == TAB_KIND_MODS && *cursorPtr + 1 < ModLoader_GetModCount()) {
                if (ModLoader_MoveMod(*cursorPtr, +1)) {
                    (*cursorPtr)++;
                    SetToast("APPLIES ON RESET GAME");
                }
            }
            break;
        case SDLK_k:
        case SDLK_x:
        case SDLK_ESCAPE:
        case SDLK_BACKSPACE:
            if (!isRepeat)
                RequestExitForMode(mode);
            break;
    }
    return TRUE;
}

static bool ScreenToGbaCoords(int logicalX, int logicalY, int logicalW, int logicalH, const SDL_Rect *worldDstRect, int *outGx,
                              int *outGy)
{
    bool validRect = (worldDstRect != NULL && worldDstRect->w > 0 && worldDstRect->h > 0);
    int bx = validRect ? worldDstRect->x : 0;
    int by = validRect ? worldDstRect->y : 0;
    int bw = validRect ? worldDstRect->w : logicalW;
    int bh = validRect ? worldDstRect->h : logicalH;
    int rx = bx;
    int ry = by;
    int rw = bw;
    int rh = bh;
    int targetW = (sMenuOpen || sPauseConfigOpen) ? QUICK_W : (int)DISPLAY_WIDTH;
    int targetH = (sMenuOpen || sPauseConfigOpen) ? QUICK_H : (int)DISPLAY_HEIGHT;
    if (sMenuOpen || sPauseConfigOpen) {
        rh = bh;
        rw = (int)(((long long)rh * QUICK_W + QUICK_H / 2) / QUICK_H);
        if (rw > bw) {
            rw = bw;
            rh = (int)(((long long)rw * QUICK_H + QUICK_W / 2) / QUICK_W);
        }
        rx = bx + (bw - rw) / 2;
        ry = by + (bh - rh) / 2;
    }
    if (rw <= 0 || rh <= 0 || targetW <= 0 || targetH <= 0) {
        return false;
    }
    *outGx = ((logicalX - rx) * targetW) / rw;
    *outGy = ((logicalY - ry) * targetH) / rh;
    return (*outGx >= 0 && *outGx < targetW && *outGy >= 0 && *outGy < targetH);
}

bool32 OverlayMenu_HandleMouseButtonDown(u8 button, int logicalX, int logicalY, int logicalW, int logicalH, const SDL_Rect *worldDstRect,
                                         SDL_Window *window, SDL_Renderer *renderer, u32 *fullScreenFlags)
{
    ActiveUiMode mode = GetActiveUiMode();
    if (mode == UI_MODE_NONE) {
        return FALSE;
    }
    if (mode == UI_MODE_PAUSE_CONFIG && sPauseConfigExitRequested) {
        return TRUE;
    }
    if (sListeningMode == 1) {
        InputConfig_FormatMouseButton(button, gUserSettings.kbMouseBinds[sListeningAction], 32);
        sListeningMode = 0;
        Settings_Save();
        SetToast("UPDATED MOUSE BIND");
        m4aSongNumStart(SFX_SELECT);
        return TRUE;
    }
    if (sListeningMode == 2) {
        return TRUE;
    }
    if (button != SDL_BUTTON_LEFT) {
        return TRUE;
    }

    int gx = 0, gy = 0;
    if (!ScreenToGbaCoords(logicalX, logicalY, logicalW, logicalH, worldDstRect, &gx, &gy)) {
        RequestExitForMode(mode);
        return TRUE;
    }

    Sa3UiLayout l = GetLayoutForMode(mode);
    if (gx < l.cardX || gx >= l.cardX + l.cardW || gy < l.cardY || gy >= l.cardY + l.cardH) {
        RequestExitForMode(mode);
        return TRUE;
    }

    if (gy >= l.tabY && gy < l.tabY + 13) {
        int tx[4], tw[4];
        ComputeTabStripRects(&l, mode, tx, tw);
        int count = GetTabCount(mode);
        for (int t = 0; t < count; t++) {
            if (gx >= tx[t] && gx < tx[t] + tw[t]) {
                SetTabForMode(mode, t);
                return TRUE;
            }
        }
        return TRUE;
    }

    TabKind kind = GetTabKind(mode, GetCurrentTabIndex(mode));
    int totalRows = GetRowCount(mode, kind);
    int *cursorPtr = GetCursorPtr(mode);
    int start = (*cursorPtr >= l.visibleRows) ? (*cursorPtr - l.visibleRows + 1) : 0;
    for (int i = start; i < totalRows && (i - start) < l.visibleRows; i++) {
        int ry = l.listY + (i - start) * l.step;
        if (gy >= ry - 1 && gy < ry + l.step - 1) {
            *cursorPtr = i;
            int pillW = (kind == TAB_KIND_MODS) ? 42
                        : ((kind == TAB_KIND_ACTIONS) ? 66 : ((kind == TAB_KIND_DISPLAY) ? 72 : 68));
            int pillX = l.cardX + l.cardW - pillW - 14;
            int dir = (gx < pillX + pillW / 2) ? -1 : +1;
            ActivateRow(mode, dir, TRUE, window, renderer, fullScreenFlags);
            return TRUE;
        }
    }
    return TRUE;
}

bool32 OverlayMenu_HandleMouseWheel(s32 wheelY)
{
    ActiveUiMode mode = GetActiveUiMode();
    if (mode == UI_MODE_NONE) {
        return FALSE;
    }
    if (mode == UI_MODE_PAUSE_CONFIG && sPauseConfigExitRequested) {
        return TRUE;
    }
    if (wheelY == 0) {
        return TRUE;
    }
    if (sListeningMode == 1) {
        InputConfig_FormatMouseWheel(wheelY, gUserSettings.kbMouseBinds[sListeningAction], 32);
        sListeningMode = 0;
        Settings_Save();
        SetToast("UPDATED WHEEL BIND");
        m4aSongNumStart(SFX_SELECT);
    } else {
        TabKind kind = GetTabKind(mode, GetCurrentTabIndex(mode));
        int rows = GetRowCount(mode, kind);
        int *cursorPtr = GetCursorPtr(mode);
        int dir = (wheelY > 0) ? -1 : +1;
        *cursorPtr = (*cursorPtr + dir + rows) % rows;
        m4aSongNumStart(SFX_DPAD_SELECT);
    }
    return TRUE;
}

void OverlayMenu_PollGamepad(SDL_Window *window, SDL_Renderer *renderer, u32 *fullScreenFlags)
{
    u32 mask = Input_GetMenuNavMask();
    u32 pressed = mask & ~sPrevPadMask;
    sPrevPadMask = mask;

    ActiveUiMode mode = GetActiveUiMode();
    if (mode != UI_MODE_NONE && sListeningMode == 2) {
        char captured[32];
        if (Input_PollCapturePadBind(captured, sizeof(captured))) {
            snprintf(gUserSettings.padBinds[sListeningAction], 32, "%s", captured);
            sListeningMode = 0;
            Settings_Save();
            SetToast("UPDATED PAD BIND");
            m4aSongNumStart(SFX_SELECT);
            sPrevPadMask = Input_GetMenuNavMask();
        }
        return;
    }

    if (pressed & MENU_NAV_TOGGLE) {
        OverlayMenu_Toggle();
        return;
    }
    if (mode == UI_MODE_NONE) {
        return;
    }
    if (mode == UI_MODE_PAUSE_CONFIG) {
        if (sPauseConfigExitRequested) {
            return;
        }
        if (pressed & MENU_NAV_SELECT) {
            RequestExitForMode(mode);
            return;
        }
    }

    TabKind kind = GetTabKind(mode, GetCurrentTabIndex(mode));
    int rows = GetRowCount(mode, kind);
    int *cursorPtr = GetCursorPtr(mode);

    if (pressed & MENU_NAV_UP) {
        *cursorPtr = (*cursorPtr - 1 + rows) % rows;
        m4aSongNumStart(SFX_DPAD_SELECT);
    }
    if (pressed & MENU_NAV_DOWN) {
        *cursorPtr = (*cursorPtr + 1) % rows;
        m4aSongNumStart(SFX_DPAD_SELECT);
    }
    if (pressed & MENU_NAV_LEFT)
        ActivateRow(mode, -1, FALSE, window, renderer, fullScreenFlags);
    if (pressed & MENU_NAV_RIGHT)
        ActivateRow(mode, +1, FALSE, window, renderer, fullScreenFlags);
    if (pressed & MENU_NAV_CONFIRM)
        ActivateRow(mode, 0, TRUE, window, renderer, fullScreenFlags);
    if (pressed & MENU_NAV_BACK)
        RequestExitForMode(mode);
    if (pressed & MENU_NAV_PREV_TAB)
        SetTabForMode(mode, GetCurrentTabIndex(mode) - 1);
    if (pressed & MENU_NAV_NEXT_TAB)
        SetTabForMode(mode, GetCurrentTabIndex(mode) + 1);
    if (kind == TAB_KIND_MODS && *cursorPtr < ModLoader_GetModCount()) {
        if ((pressed & MENU_NAV_REORDER_UP) && *cursorPtr > 0) {
            if (ModLoader_MoveMod(*cursorPtr, -1)) {
                (*cursorPtr)--;
                SetToast("APPLIES ON RESET GAME");
            }
        }
        if ((pressed & MENU_NAV_REORDER_DOWN) && *cursorPtr + 1 < ModLoader_GetModCount()) {
            if (ModLoader_MoveMod(*cursorPtr, +1)) {
                (*cursorPtr)++;
                SetToast("APPLIES ON RESET GAME");
            }
        }
    }
}
