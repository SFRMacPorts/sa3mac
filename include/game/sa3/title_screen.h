#ifndef INC_GAME_SA3_TITLE_SCREEN_H
#define INC_GAME_SA3_TITLE_SCREEN_H

// TODO(Jace): I just found out that agbcc has -fshort-enums,
//             so once enabled, we should be able to use enums directly, instead of using u8's or u16's in their stead.
//             That way, assuming Dimps also used that option, we should be able to simplify code a tiny bit.
// NOTE: But those function calls would be binary INCOMPATIBLE with code expecting them to be word-sized.
//       TitleScreen_Create(TitleFadeKind fadeMode) matches using the compiler flag!
typedef enum {
    TFM_FAST_FADE = 0,
    TITLE_FADE_NONE = 1,
    TITLE_FADE_SLOW_IN = 2,
} TitleFadeKind;

typedef struct {
    u8 language;
    u8 shakeIndex;
    u8 reserved2;
    u8 pad03;
    u16 colorLabelTimer;
    u16 idleTimer;
    u16 holdTimer;
    u16 qFadeY;
    u16 fadeKind;
    u16 qFadeSpeed; // probably fade-value
    u16 qAlphaIndex;
    u16 qPressStartX;
    u16 qPressStartY;
    u16 qColorLabelX;
    u16 qColorLabelY;
    u16 qFooterX;
    u16 qFooterY;
    u16 blinkTimer;
    u8 *spriteTileBase; /* unused: was sprite video memory */
    s32 qLogoScale;
    SpriteInstance sprLogo;
    SpriteInstance sprPrompt;
    SpriteInstance sprFooter;
    BgLayerState bgBackdrop;
    BgLayerState bgLogoLayer;
    BgLayerState bgFrontLayer;
    u8 reserved160;
} TitleScreenScene; /* 0x164 */

void TitleScreen_Create(u8 fadeMode);

#endif // INC_GAME_SA3_TITLE_SCREEN_H
