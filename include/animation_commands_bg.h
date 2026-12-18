#ifndef INC_ANIMATION_COMMANDS_BG_H
#define INC_ANIMATION_COMMANDS_BG_H

#include "gba/types.h"
#include "sprite.h"

void BgLayer_StreamAnimFrames(BgLayerState *);

s32 BgText_DrawString(void *dest, const void *font, u16 x, u16 y, u8 bg, const char *text, u8 palette);

void NumFmt_WriteHexChars(u8 digits[5], u16 number);

#endif // INC_ANIMATION_COMMANDS_BG_H
