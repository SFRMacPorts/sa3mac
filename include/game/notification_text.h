#ifndef INC_GAME_NOTIFICATION_TEXT_H
#define INC_GAME_NOTIFICATION_TEXT_H

typedef struct {
    /* 0x00 */ SpriteInstance *s;
    /* 0x04 */ u8 pad04;
    /* 0x05 */ u8 textPos;
    /* 0x06 */ u8 glyphCount;
    /* 0x07 */ u8 pad07;
    /* 0x08 */ u16 charTimer;
    /* 0x0A */ u16 charDelay;
    /* 0x0C */ u8 glyphOffsetY;
    /* 0x0D */ s8 scrollSpeedX;
    /* 0x0E */ s8 scrollSpeedY;
    /* 0x0F */ u8 lineStartX;
    /* 0x10 */ u8 reserved10;
    /* 0x11 */ u8 pad11;
    /* 0x12 */ u16 cursorX;
    /* 0x14 */ u16 cursorY;
    /* 0x14 */ u16 lastGlyphX;
    /* 0x14 */ u16 lastGlyphY;
    /* 0x1A */ u16 reserved1A;
    /* 0x1C */ u8 waitingForInput;
    /* 0x1D */ u8 slideDirection;
    /* 0x1E */ u8 slideFramesLeft;
    /* 0x1F */ u8 ignoreInput;
    /* 0x20 */ u16 homeX;
    /* 0x24 */ u16 *messageChars;
    /* 0x24 */ void *nextGlyphTiles; /* unused: was sprite video memory */
    /* 0x28 */ void *glyphTilesBase; /* unused: was sprite video memory */
    /* 0x2C */ SpriteInstance glyphs[80];
} NotifTextState; /* 0xCAC */

void NotificationText_Init(SpriteInstance *s, u8 textId, NotifTextState *notifText);
bool32 NotificationText_Update(NotifTextState *notifText);
void NotificationText_Draw(NotifTextState *notifText);

typedef struct {
    /* 0x00 */ AnimIndex glyphAnimId;
    /* 0x02 */ u8 glyphVariant;
    /* 0x03 */ u8 advanceBefore;
    /* 0x04 */ u8 advanceAfter;
} NotifGlyphInfo;

// TODO: Replace array indices with #defined names
extern const NotifGlyphInfo kNotifGlyphMetrics[];

#endif // INC_GAME_NOTIFICATION_TEXT_H
