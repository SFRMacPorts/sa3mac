#ifndef GUARD_CODE_Z_1_H
#define GUARD_CODE_Z_1_H

#include "global.h"
#include "color.h"

// TODO: Better name
typedef struct {
    s8 r;
    s8 g;
    s8 b;
} MaskingColors;

// TODO: Better name
typedef struct {
    float r;
    float g;
    float b;
} MaskingColorsFloat;

typedef struct {
    u16 anim;
    u8 variant;
    u8 unk3;
    u32 unk4;
    u8 filler8[0xC];
    s32 unk14;
    s32 unk18;
} UnknownColorStruct;

typedef struct {
    /* 0x00 */ u16 anim;
    /* 0x02 */ u8 variant;
    /* 0x03 */ u8 tileCount;
    /* 0x04 */ u32 tiles;
} AnimSpriteEntry;

typedef struct {
    /* 0x00 */ u32 flags;
    /* 0x04 */ u16 frame;
    /* 0x06 */ s16 rotation;
    /* 0x08 */ union {
        u32 raw;
        struct {
            s16 x;
            s16 y;
        } v;
    } pos;
    /* 0x0C */ union {
        u32 raw;
        struct {
            s16 x;
            s16 y;
        } v;
    } scale;
} AnimKeyframe;

typedef struct UnknownIwramData {
    u8 unk0;
    u8 unk1;
    u8 unk2;
    u8 unk3;
    u32 unk4;
    u16 unk8;
    u16 unkA;
    s16 unkC;
    s16 unkE;
    s16 unk10;
    s16 unk12;
    Sprite *spr14;
    const UnknownColorStruct *unk18;
    s32 *unk1C;
    s32 *unk20;
    s32 *unk24;
    intptr_t unk28;
    u16 unk2C;
    struct UnknownIwramData *unk30[0]; // array size either unk14 or unk18; allocated in sub_80C4C60
} UnknownIwramData;

typedef struct {
    Sprite s;
} UnknownIwramDataB;

// Copy colors (srcPalette -> gObjPalette) and mask them using gRgbMap
void CopyObjPaletteMasked(const ColorRaw *srcPalette, u8 destObjPaletteColorOffset, u16 numColors);
// Copy colors (srcPalette -> gBgPalette) and mask them using gRgbMap
void CopyBgPaletteMasked(const ColorRaw *srcPalette, u8 destBgPaletteOffset, u16 numColors);

void *sub_80C4C60(const UnknownColorStruct **param0, u8 hitboxCount);
void sub_80C4E24(UnknownIwramData **param0, u8 param1, s32 **param2);
s32 sub_80C4EB0(UnknownIwramData **param0, u8 param1, u32 mask);
void sub_80C5294(UnknownIwramData *arg0);
s32 sub_80C5334(UnknownIwramData **param0, u8 param1, u32 mask, u16 frame);
s32 sub_80C571C(UnknownIwramData **param0, u8 param1, u32 mask);
void sub_80C59E8(UnknownIwramData **param0, u8 param1, Vec2_32 *screenPos, s16 *scale, s16 rotation);
void sub_80C5D58(UnknownIwramData **param0, u8 param1, Vec2_32 *screenPos);
void FreeUnknownIwramDataArray(UnknownIwramData **param0, u8 param1);
void sub_80C610C(UnknownIwramData **param0, u8 param1);
#endif // GUARD_CODE_Z_1_H
