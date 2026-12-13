#ifndef GUARD_PLATFORM_SHARED_SA3_UI_ASSETS_H
#define GUARD_PLATFORM_SHARED_SA3_UI_ASSETS_H

#include "core.h"
#include "gba/types.h"

#define SA3_UI_FONT_FIRST          32
#define SA3_UI_FONT_LAST           126
#define SA3_UI_FONT_COUNT          (SA3_UI_FONT_LAST - SA3_UI_FONT_FIRST + 1)
#define SA3_UI_FONT_HEIGHT         12
#define SA3_OPTIONS_ROW_TILE_COUNT 50
#define SA3_OPTIONS_ROW_TILE_BYTES (SA3_OPTIONS_ROW_TILE_COUNT * 32)

typedef struct {
    u16 bodyRows[SA3_UI_FONT_HEIGHT];
    u16 outlineRows[SA3_UI_FONT_HEIGHT];
    u8 width;
    u8 advance;
} Sa3UiGlyph;

typedef struct {
    u16 yellowStripeLight;
    u16 yellowStripeDark;
    u16 cardBorder;
    u16 cardBorderDark;
    u16 goldBar;
    u16 goldBarText;
    u16 activePillFill;
    u16 activePillTextTop;
    u16 activePillTextBot;
    u16 flashPillFill;
    u16 greenPillFill;
    u16 greenPillText;
    u16 darkGreenBadge;
    u16 darkGreenText;
    u16 cyanOuter;
    u16 cyanInner;
    u16 redDot;
    u16 white;
    u16 black;
} Sa3UiPalette;

extern Sa3UiGlyph gSa3UiFont[SA3_UI_FONT_COUNT];
extern Sa3UiPalette gSa3UiPal;
extern u8 gSa3OptionsDisplayTiles[SA3_OPTIONS_ROW_TILE_BYTES];
extern u8 gSa3OptionsModsTiles[SA3_OPTIONS_ROW_TILE_BYTES];

#define kSa3UiFont              gSa3UiFont
#define kSa3UiPal               gSa3UiPal
#define kSa3OptionsDisplayTiles gSa3OptionsDisplayTiles
#define kSa3OptionsModsTiles    gSa3OptionsModsTiles

void Sa3UiAssets_InitFallback(void);
bool32 Sa3UiAssets_InitFromGameData(const SpriteTables *tables, const u8 *optionsPalBytes, const u8 *optionsBgPalBytes);
void Sa3UiAssets_EnsureInitialized(void);
bool32 Sa3UiAssets_IsUsingFallbackFont(void);
const Sa3UiGlyph *Sa3UiAssets_GetFallbackFont(void);

#endif // GUARD_PLATFORM_SHARED_SA3_UI_ASSETS_H
