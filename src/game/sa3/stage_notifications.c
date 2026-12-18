#include "global.h"
#include "core.h"
#include "constants/animations.h"
#include "game/notification_text.h"
#include "game/save.h" // LANG_COUNT

extern u16 **kNotifStringsByLang[LANG_COUNT];

void NotificationText_Init(SpriteInstance *s, u8 textId, NotifTextState *notifText)
{
    u8 lang;
    u16 **text;

    notifText->s = s;
    notifText->charDelay = 8;
    notifText->cursorX = 40;
    notifText->cursorY = 40;
    notifText->lineStartX = 40;
    notifText->reserved10 = 40;
    notifText->homeX = 40;
    notifText->scrollSpeedX = 0;
    notifText->scrollSpeedY = 0;
    notifText->textPos = 0;
    notifText->glyphCount = 0;
    notifText->charTimer = 0;
    notifText->glyphOffsetY = 0;
    notifText->waitingForInput = 0;
    notifText->reserved1A = 0;
    notifText->slideDirection = 0;
    notifText->slideFramesLeft = 0;
    notifText->ignoreInput = 0;

    lang = MIN(ACTIVE_SAVE_PTR->language, LANG_COUNT - 1);
    text = kNotifStringsByLang[lang];
    notifText->messageChars = text[textId];
}

// Result: TRUE if reached end of text
bool32 NotificationText_Update(NotifTextState *notifText)
{
    SpriteInstance *s;
    const NotifGlyphInfo *charData;
    u32 textChar;
    s32 index;

    notifText->waitingForInput = 0;
    if (notifText->textPos != 0) {
        textChar = notifText->messageChars[notifText->textPos - 1];
        if (textChar == 0x154 || textChar == 0x155) {
            if (!(1 & gKeysDown) && !(1 & notifText->ignoreInput)) {
                notifText->waitingForInput = 1;
                return FALSE;
            }
            if (textChar != 0x154) {
                return TRUE;
            }
            notifText->charTimer = notifText->charDelay - 2;
            notifText->glyphCount = 0;
            notifText->glyphOffsetY = 0;
            notifText->cursorX = 0x28;
            notifText->cursorY = 0x28;
        }
    }

    notifText->charTimer += 2;
    if ((A_BUTTON & gHeldKeys) && !(1 & notifText->ignoreInput)) {
        notifText->charTimer += 2;
    }

    if (notifText->charTimer >= (u32)notifText->charDelay) {
        notifText->charTimer -= notifText->charDelay;
        notifText->textPos += 1;
        textChar = notifText->messageChars[notifText->textPos - 1];
        if (textChar < 0x151) {
            if (notifText->glyphCount != 0) {
                s = &notifText->glyphs[notifText->glyphCount - 1];
                s->x = (u16)notifText->lastGlyphX;
                s->y = (u16)notifText->lastGlyphY;
            }
            if (notifText->glyphCount >= ARRAY_COUNT(notifText->glyphs)) {
                return FALSE;
            }
            charData = &kNotifGlyphMetrics[textChar];
            s = &notifText->glyphs[notifText->glyphCount];
            if ((s16)notifText->cursorX != 0x28) {
                notifText->cursorX += charData->advanceBefore;
            }
            notifText->slideFramesLeft = 4;
            s->animId = charData->glyphAnimId;
            s->variant = charData->glyphVariant;
            s->x = notifText->cursorX;
            s->y = (s8)notifText->glyphOffsetY + notifText->cursorY;
            notifText->lastGlyphX = s->x;
            notifText->lastGlyphY = s->y;

            switch (notifText->slideDirection) {
                case 0:
                    break;
                case 1:
                    s->y -= 8;
                    break;
                case 2:
                    s->y += 8;
                    break;
                case 3:
                    s->x -= 8;
                    break;
            }

            s->oamOrderBits = 0;
            s->scriptPos = 0;
            s->qFrameTimer = 0;
            s->lastVariantId = -1;
            s->playbackRate = 0x10;
            s->hitboxSlots[0].index = -1;
            s->frameFlags = 0;
            SpriteAnim_Step(s);
            notifText->cursorX += kNotifGlyphMetrics[textChar].advanceAfter;
            notifText->glyphCount += 1;
        } else {
            notifText->charTimer += (notifText->charDelay - 2);

            switch (textChar) {
                case 0x151:
                    notifText->textPos += 1;
                    textChar = notifText->messageChars[notifText->textPos - 1];
                    notifText->cursorX += textChar;
                    break;
                case 0x152:
                    notifText->textPos += 1;
                    textChar = notifText->messageChars[notifText->textPos - 1];
                    if (textChar <= 2U) {
                        textChar = 2;
                    }
                    notifText->charTimer = 0;
                    notifText->charDelay = textChar;
                    break;
                case 0x153:
                    notifText->cursorX = notifText->homeX;
                    notifText->cursorY += 0x10;
                    break;
                case 0x154:
                    break;
                case 0x156:
                    notifText->textPos += 1;
                    textChar = notifText->messageChars[notifText->textPos - 1];
                    notifText->glyphOffsetY = textChar;
                    break;
                case 0x157:
                    notifText->textPos += 1;
                    textChar = notifText->messageChars[notifText->textPos - 1];
                    notifText->reserved1A = textChar;
                    break;
                case 0x159:
                    notifText->slideDirection = 0;
                    break;
                case 0x15A:
                    notifText->slideDirection = 1;
                    break;
                case 0x15B:
                    notifText->slideDirection = 2;
                    break;
                case 0x15C:
                    notifText->slideDirection = 3;
                    break;
            }
        }
    }

    return FALSE;
}

void NotificationText_Draw(NotifTextState *notifText)
{
    SpriteInstance *promptSprite = notifText->s;
    u8 settledGlyphs = notifText->glyphCount;
    SpriteInstance *s;
    u8 i;

    if (settledGlyphs != 0) {
        if (notifText->slideFramesLeft != 0) {
            settledGlyphs -= 1;
        }

        for (i = 0; i < settledGlyphs; i++) {
            s = &notifText->glyphs[i];
            s->x += notifText->scrollSpeedX;
            s->y += notifText->scrollSpeedY;
            SpriteDraw_Emit(s);
        }

        if (notifText->slideFramesLeft > 0) {
            notifText->slideFramesLeft--;

            switch (notifText->slideDirection) {
                case 0:
                    s = &notifText->glyphs[i];
                    SpriteDraw_Emit(s);
                    break;
                case 1:
                    s = &notifText->glyphs[i];
                    s->y += 2;
                    SpriteDraw_Emit(s);
                    break;
                case 2:
                    s = &notifText->glyphs[i];
                    s->y -= 2;
                    SpriteDraw_Emit(s);
                    break;
                case 3:
                    s = &notifText->glyphs[i];
                    s->x += 2;
                    SpriteDraw_Emit(s);
                    break;
            }
        }
    }

    if ((notifText->waitingForInput != 0) && (promptSprite != NULL)) {
        promptSprite->x = notifText->cursorX + 0xA;
        promptSprite->y = notifText->cursorY;
        SpriteAnim_Step(promptSprite);
        SpriteDraw_Emit(promptSprite);
    }
}
