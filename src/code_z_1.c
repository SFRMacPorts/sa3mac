#include <math.h> // powf
#include <limits.h> // UINT_MAX, USHRT_MAX
#include "global.h"
#include "flags.h"
#include "malloc_vram.h"
#include "core.h"
#include "trig.h"
#include "color.h"
#include "code_z_1.h"

extern void sub_80BE46C(Sprite *s);
extern void sub_80BECF8(Sprite *s, SpriteTransform *transform, BgAffineReg *affine);
extern AnimCmdResult sub_80BF540(Sprite *s, u16 param1);

// TODO: Merge code_z_2.c into this!

// Copy colors (srcPalette -> gObjPalette) and mask them using gRgbMap
void CopyObjPaletteMasked(const ColorRaw *srcPalette, u8 destObjPaletteColorOffset, u16 numColors)
{
    u16 i;

    for (i = 0; i < numColors; srcPalette++, i++) {
        gObjPalette[destObjPaletteColorOffset + i] = //
            gRgbMap[R_CHANNEL][R_GET(*srcPalette)] | //
            gRgbMap[G_CHANNEL][G_GET(*srcPalette)] | //
            gRgbMap[B_CHANNEL][B_GET(*srcPalette)]; //
    }

    if (gUnknown_03003C08 != NULL) {
        gUnknown_03003C08(gObjPalette, destObjPaletteColorOffset, numColors);
    }

    gFlags |= FLAGS_UPDATE_SPRITE_PALETTES;
}

// Copy colors (srcPalette -> gBgPalette) and mask them using gRgbMap
void CopyBgPaletteMasked(const ColorRaw *srcPalette, u8 destBgPaletteColorOffset, u16 numColors)
{
    u16 i;

    for (i = 0; i < numColors; srcPalette++, i++) {
        gBgPalette[destBgPaletteColorOffset + i] = //
            gRgbMap[0][(R_MASK & *srcPalette) >> R_SHIFT] | //
            gRgbMap[1][(G_MASK & *srcPalette) >> G_SHIFT] | //
            gRgbMap[2][(B_MASK & *srcPalette) >> B_SHIFT];
    }

    if (gUnknown_03003C08 != NULL) {
        gUnknown_03003C08(gBgPalette, destBgPaletteColorOffset, numColors);
    }

    gFlags |= FLAGS_UPDATE_BACKGROUND_PALETTES;
}

// Inverts the colors in gRgbMap
void InvertRgbMap(void)
{
    u8 i;

    for (i = 0; i < ARRAY_COUNT(gRgbMap[R_CHANNEL]); i++) {
        gRgbMap[R_CHANNEL][i] = R_MASK - gRgbMap[R_CHANNEL][i];
        gRgbMap[G_CHANNEL][i] = G_MASK - gRgbMap[G_CHANNEL][i];
        gRgbMap[B_CHANNEL][i] = B_MASK - gRgbMap[B_CHANNEL][i];
    }
}

void sub_80C470C(MaskingColors *arg0)
{
    u8 i;

    // NOTE(Jace): For 32bit RGBA, these could just simply be set without shifts + masking!
    for (i = 0; i < ARRAY_COUNT(gRgbMap[0]); i++) {
        s32 color = (gRgbMap[R_CHANNEL][i] >> R_SHIFT) + arg0->r;
        if (color < 0) {
            gRgbMap[R_CHANNEL][i] = 0;
        } else if (color > COLOR_MASK) {
            gRgbMap[R_CHANNEL][i] = R_MASK;
        } else {
#if USING_ABGR_1555_COLORS
            gRgbMap[R_CHANNEL][i] = color;
#else
            gRgbMap[R_CHANNEL][i] = (color << R_SHIFT) & R_MASK;
#endif
        }

        color = (gRgbMap[G_CHANNEL][i] >> G_SHIFT) + arg0->g;
        if (color < 0) {
            gRgbMap[G_CHANNEL][i] = 0;
        } else if (color > COLOR_MASK) {
            gRgbMap[G_CHANNEL][i] = G_MASK;
        } else {
            gRgbMap[G_CHANNEL][i] = (color << G_SHIFT) & G_MASK;
        }

        color = (gRgbMap[B_CHANNEL][i] >> B_SHIFT) + arg0->b;
        if (color < 0) {
            gRgbMap[B_CHANNEL][i] = 0;
        } else if (color > COLOR_MASK) {
            gRgbMap[B_CHANNEL][i] = B_MASK;
        } else {
            gRgbMap[B_CHANNEL][i] = (color << B_SHIFT) & B_MASK;
        }
    }
}

void sub_80C47C0(MaskingColors *arg0)
{
    s32 sp0;
    ColorRawSigned signedFullColor;
    float temp_r0;
#if USING_ABGR_1555_COLORS
    float color;
#else
    double color;
#endif
    float colorG;
    float colorB;
    s32 newColor;
    u8 i;

    for (i = 0; i < ARRAY_COUNT(gRgbMap[R_CHANNEL]); i++) {
        signedFullColor = gRgbMap[R_CHANNEL][i];
        color = signedFullColor;
        if (signedFullColor < 0) {
#if USING_ABGR_1555_COLORS
            color += (float)(USHRT_MAX + 1);
#else
            // TODO: This should only be run on platforms using 32bit RGBA colors, to prevent overflows.
            color = (float)((double)color + (double)(UINT_MAX + 1));
#endif
        }

        newColor = ((color * ((arg0->r + 16.0f) / 16.f)) - (float)arg0->r);
        if (newColor < 0) {
            gRgbMap[R_CHANNEL][i] = 0;
        } else if (newColor > COLOR_MASK) {
            gRgbMap[R_CHANNEL][i] = R_MASK;
        } else {
            gRgbMap[R_CHANNEL][i] = newColor;
        }

        colorG = (gRgbMap[G_CHANNEL][i] >> G_SHIFT);
        newColor = ((colorG * ((arg0->g + 16.0f) / 16.f)) - (float)arg0->g);
        if (newColor < 0) {
            gRgbMap[G_CHANNEL][i] = 0;
        } else if (newColor > COLOR_MASK) {
            gRgbMap[G_CHANNEL][i] = G_MASK;
        } else {
            gRgbMap[G_CHANNEL][i] = (newColor << G_SHIFT) & G_MASK;
        }

        colorB = (gRgbMap[B_CHANNEL][i] >> B_SHIFT);
        newColor = ((colorB * ((arg0->b + 16.0f) / 16.f)) - (float)arg0->b);
        if (newColor < 0) {
            gRgbMap[B_CHANNEL][i] = 0;
        } else if (newColor > COLOR_MASK) {
            gRgbMap[B_CHANNEL][i] = B_MASK;
        } else {
            gRgbMap[B_CHANNEL][i] = (newColor << B_SHIFT) & B_MASK;
        }
    }
}

void sub_80C492C(MaskingColorsFloat *arg0)
{
    s16 *temp_r6;
    s16 temp_r4;
    s32 temp_r0_2;
    s32 temp_r0_3;
    float color;
    s32 var_r0_2;
    u8 temp_r0;
    u8 i;
    const float chanMax = (float)COLOR_MASK;

    for (i = 0; i < ARRAY_COUNT(gRgbMap[R_CHANNEL]); i++) {
        temp_r4 = gRgbMap[R_CHANNEL][i];
        color = (temp_r4);
        if (temp_r4 < 0) {
#if USING_ABGR_1555_COLORS
            color += (float)(USHRT_MAX + 1);
#else
            // TODO: This should only be run on platforms using 32bit RGBA colors, to prevent overflows.
            color = (float)((double)color + (double)(UINT_MAX + 1));
#endif
        }

        var_r0_2 = powf((color / chanMax), arg0->r) * chanMax;
        if (var_r0_2 < 0) {
            gRgbMap[R_CHANNEL][i] = 0;
        } else if (var_r0_2 > COLOR_MASK) {
            gRgbMap[R_CHANNEL][i] = R_MASK;
        } else {
            gRgbMap[R_CHANNEL][i] = var_r0_2;
        }

        temp_r0_2 = powf((gRgbMap[G_CHANNEL][i] >> G_SHIFT) / chanMax, arg0->g) * chanMax;
        if (temp_r0_2 < 0) {
            gRgbMap[G_CHANNEL][i] = 0;
        } else if (temp_r0_2 > R_MASK) {
            gRgbMap[G_CHANNEL][i] = G_MASK;
        } else {
            gRgbMap[G_CHANNEL][i] = temp_r0_2 << G_SHIFT;
        }

        temp_r0_3 = (powf((gRgbMap[B_CHANNEL][i] >> B_SHIFT) / chanMax, arg0->b) * chanMax);
        if (temp_r0_3 < 0) {
            gRgbMap[B_CHANNEL][i] = 0;
        } else if (temp_r0_3 > COLOR_MASK) {
            gRgbMap[B_CHANNEL][i] = B_MASK;
        } else {
            gRgbMap[B_CHANNEL][i] = temp_r0_3 << B_SHIFT;
        }
    }
}

void sub_80C4A30(ColorRaw *palette, u8 colorOffset, u16 numColors)
{
    u16 i;

    for (i = 0; i < numColors; i++) {
        {
            ColorRaw color;
            color = I((77 * ((R_MASK & palette[colorOffset + i]) >> R_SHIFT)) //
                      + (150 * ((G_MASK & palette[colorOffset + i]) >> G_SHIFT)) //
                      + (29 * ((B_MASK & palette[colorOffset + i]) >> B_SHIFT)));
            if (color > COLOR_MASK) {
                palette[colorOffset + i] = RGB_WHITE;
            } else {
                palette[colorOffset + i] = (color << R_SHIFT) | (color << G_SHIFT) | (color << B_SHIFT);
            }
        }
    }
}

void sub_80C4AB8(ColorRaw *palette, u8 colorOffset, u16 numColors)
{
    u16 i;

    for (i = 0; i < numColors; i++) {
        {
            ColorRaw color;
            color = I((77 * ((R_MASK & palette[colorOffset + i]) >> R_SHIFT)) + (150 * ((G_MASK & palette[colorOffset + i]) >> G_SHIFT))
                      + (29 * ((B_MASK & palette[colorOffset + i]) >> B_SHIFT)));
            if (color > COLOR_MASK) {
                palette[colorOffset + i] = 0x1BF;
            } else {
                palette[colorOffset + i] = color | (((s32)(color * 109) / 255) << G_SHIFT);
            }
        }
    }
}

void sub_80C4B48(void)
{
    u8 i;

    for (i = 0; i < ARRAY_COUNT(gRgbMap[R_CHANNEL]); i++) {
        gRgbMap[R_CHANNEL][i] = i << R_SHIFT;
        gRgbMap[G_CHANNEL][i] = i << G_SHIFT;
        gRgbMap[B_CHANNEL][i] = i << B_SHIFT;
    }

    gUnknown_03003C08 = NULL;
}

void sub_80C4B88(ColorRaw *palette, u8 colorOffset, u16 numColors)
{
    u16 i;

    for (i = 0; i < numColors; i++) {
        {
            s8 color;
            color = I((77 * ((R_MASK & palette[colorOffset + i]) >> R_SHIFT)) //
                      + (150 * ((G_MASK & palette[colorOffset + i]) >> G_SHIFT)) //
                      + (29 * ((B_MASK & palette[colorOffset + i]) >> B_SHIFT)));
            if (color >= 0 && color < 16) {
                palette[colorOffset + i] = 0;
            } else {
                palette[colorOffset + i] = RGB_WHITE;
            }
        }
    }
}

ColorRaw sub_80C4C0C(ColorRaw color)
{
    ColorRaw outColor = color;
    if (gFlags & FLAGS_10000) {
        outColor = (gRgbMap[R_CHANNEL][(color & R_MASK) >> R_SHIFT] //
                    | gRgbMap[G_CHANNEL][(color & G_MASK) >> G_SHIFT] //
                    | gRgbMap[B_CHANNEL][(color & B_MASK) >> B_SHIFT]);
    }

    return outColor;
}

void *sub_80C4C60(const UnknownColorStruct **param0, u8 hitboxCount)
{
    const UnknownColorStruct *temp_r1_2;
    const UnknownColorStruct *temp_r5;
    s32 temp_r1_3;
    u32 var_sl;
    u8 var_r1_2;
    u8 var_r5_2;
    UnknownIwramData *iwramDat;
    UnknownIwramDataB *iwramB;

    temp_r1_2 = *param0;
    if (temp_r1_2->anim == 0 && temp_r1_2->variant == 0 && temp_r1_2->unk3 == 0) {
        var_sl = temp_r1_2->unk14;
    } else {
        var_sl = temp_r1_2->unk18;
    }
    iwramDat = IwramMalloc((sizeof(UnknownIwramData) + (var_sl * sizeof(uintptr_t))));
    iwramDat->unk8 = 0;
    iwramDat->unk2C = 0;
    temp_r5 = *param0;
    if (temp_r5->anim == 0 && temp_r5->variant == 0 && temp_r5->unk3 == 0) {
        iwramDat->unk24 = NULL;
        iwramDat->unk20 = NULL;
        iwramDat->spr14 = NULL;
        *param0 = (UnknownColorStruct *)&temp_r5->unk4;
    } else {
        iwramB = IwramMalloc((sizeof(Sprite) - sizeof(Hitbox)) + (hitboxCount * sizeof(Hitbox)));
        iwramDat->spr14 = (void *)iwramB;
        iwramDat->unk24 = (s32 *)temp_r5;
        iwramDat->unk20 = (s32 *)temp_r5;
        temp_r1_3 = temp_r5->unk4;

        {
            if (temp_r5->unk4 == 0) {
                iwramDat->spr14->tiles = VramMalloc(temp_r5->unk3);
                iwramDat->spr14->oamFlags = (s16)(((u32)(iwramDat->unk4 << 10) >> 0x17) << 6);

                iwramDat->spr14->anim = temp_r5->anim;
                iwramDat->spr14->variant = temp_r5->variant;
                iwramDat->spr14->qAnimDelay = 0;
                iwramDat->spr14->prevVariant = 0xFF;
                iwramDat->spr14->animSpeed = 0x10;
                iwramDat->spr14->palId = 0;
                iwramDat->spr14->x = 0;
                iwramDat->spr14->y = 0;
                iwramDat->spr14->frameFlags = (iwramDat->unk4 & 0xC00000) >> 10;
            } else {
                iwramDat->spr14->tiles = VramMalloc(temp_r5->unk3);
                iwramB->s.oamFlags = (s16)(((u32)(iwramDat->unk4 << 10) >> 0x17) << 6);

                // TODO: Is iwramDat actually the correct base poiter here?
                iwramDat->spr14->anim = temp_r5->anim;
                iwramDat->spr14->variant = temp_r5->variant;
                iwramDat->spr14->qAnimDelay = 0;
                iwramDat->spr14->prevVariant = 0xFF;
                iwramDat->spr14->animSpeed = 0x10;
                iwramDat->spr14->palId = 0;
                iwramDat->spr14->x = 0;
                iwramDat->spr14->y = 0;
                iwramDat->spr14->frameFlags = (iwramDat->unk4 & 0xC00000) >> 10;
            }
        }

        for (var_r1_2 = 0; var_r1_2 < hitboxCount; var_r1_2++) {
            iwramDat->spr14->hitboxes[var_r1_2].index = -1;
        }
        *param0 = (void *)(((u8 *)(*param0)) + 8);
    }

    iwramDat->unk18 = *param0;
    DmaCopy32(3, iwramDat->unk18, &iwramDat->unk4, 0x10);
    *param0 = (void *)(((u8 *)iwramDat->unk18) + 0x14);
    iwramDat->unk2 = var_sl;
    if (iwramDat->unk2 != 0) {
        for (var_r5_2 = 0; var_r5_2 < iwramDat->unk2; var_r5_2++) {
            iwramDat->unk30[var_r5_2] = sub_80C4C60(param0, hitboxCount);
        }
    }
    return iwramDat;
}

void sub_80C4E24(UnknownIwramData **param0, u8 param1, s32 **param2)
{
    UnknownIwramData *iwramDat;
    s16 i;
    u16 temp_r0;
    u32 *temp_r1_2;

    for (i = 0; i < param1; i++) {
        s32 *ptr0;
        s32 *ptr;
        s32 val;
        iwramDat = param0[i];
        ptr0 = *param2;
        val = *ptr0;
        ptr = ptr0 + 1;
        *param2 += 1;
        ptr += val;
        iwramDat->unk0 = ptr0[1];
        iwramDat->unk1 = 0;
        *param2 += 1;
        iwramDat->unk1C = *param2;
        iwramDat->unk3 = iwramDat->unk1C[iwramDat->unk0 * 4];
        iwramDat->unk8 = 0xFFFF;
        DmaCopy32(3, iwramDat->unk1C, &iwramDat->unk4, 0x10);

        *param2 = ptr;
        if (iwramDat->unk2 != 0) {
            sub_80C4E24(iwramDat->unk30, iwramDat->unk2, param2);
        }
    }
}

s32 sub_80C4EB0(UnknownIwramData **param0, u8 param1, u32 mask)
{
    u8 flags = 0;
    s32 ret = 0;
    s16 i;

    for (i = 0; i < param1; i++) {
        UnknownIwramData *data = param0[i];
        AnimKeyframe *kfBase;
        AnimKeyframe *kf;
        u16 frame;
        u16 lastFrame;
        u8 j;
        s32 found = 0;

        if (data->unk2 != 0) {
            sub_80C4EB0(data->unk30, data->unk2, mask);
        }

        kf = (AnimKeyframe *)data->unk1C;
        frame = ++data->unk8;
        lastFrame = kf[data->unk0 - 1].frame;
        kfBase = kf;
        if (frame > lastFrame) {
            frame = 0;
            data->unk1 = 0;
        } else if (frame == lastFrame) {
            ret = -1;
        }

        kf += data->unk1;
        j = data->unk1;
        for (; j < data->unk0; kf++, j++) {
            if (kf->frame == frame) {
                DmaCopy32(3, kf, &data->unk4, 0x10);
                data->unk1 = j;
                data->unk28 = (intptr_t)((u32 *)((u8 *)kfBase + data->unk0 * 16) + j * data->unk3 + 1);
                if (data->spr14 != NULL) {
                    sub_80C5294(data);
                }
                goto nextIter;
            } else if (kf->frame > frame) {
                if (j != 0) {
                    DmaCopy32(3, --kf, &data->unk4, 0x10);
                    data->unk8 = frame;
                }
                break;
            }
        }

        if (!found) {
            u8 idx[2];
            s16 tmpScale[2];
            s32 startIdx = (u8)(j - 1);
            s16 prevAngle;
            Vec2_32 pos;
            Vec2_32 delta;
            u8 k;

            data->unk1 = startIdx;
            data->unk28 = (intptr_t)((u32 *)((u8 *)kfBase + data->unk0 * 16) + startIdx * data->unk3 + 1);

            for (idx[0] = startIdx + 1; (idx[0] < data->unk0) && ((s32)idx[0] < startIdx + 3); idx[0]++) {
                AnimKeyframe *cur = (AnimKeyframe *)((uintptr_t)data->unk1C + idx[0] * sizeof(AnimKeyframe));
                AnimKeyframe *prev = cur - 1;
                if (prev->pos.raw != cur->pos.raw) {
                    flags |= 2;
                }
                if (prev->scale.raw != cur->scale.raw) {
                    flags |= 4;
                }
                if (prev->rotation != cur->rotation) {
                    flags |= 1;
                }
            }

            if (flags != 0) {
                k = 0;
                if (flags & 4) {
                    data->unk12 = 0;
                    data->unk10 = 0;
                }
                if (flags & 2) {
                    pos.y = 0;
                    pos.x = 0;
                }
                if (flags & 1) {
                    data->unkA = 0;
                }

                idx[0] = startIdx;
                if ((u8)startIdx < data->unk0) {
                    do {
                        s16 weight = Q(1);
                        u8 l = 0;
                        idx[1] = startIdx;
                        if ((u8)startIdx < data->unk0) {
                            do {
                                if (idx[0] != idx[1]) {
                                    weight = (s16)((u32)((weight * (s16)Div(
                                        (data->unk8 - ((AnimKeyframe *)data->unk1C)[idx[1]].frame) << 16,
                                        (((AnimKeyframe *)data->unk1C)[idx[0]].frame - ((AnimKeyframe *)data->unk1C)[idx[1]].frame) << 8)) << 8) >> 16);
                                }
                                l++;
                            } while ((l != 3) && (++idx[1] < data->unk0));
                        }

                        if (flags & 1) {
                            s16 angle = ((AnimKeyframe *)data->unk1C)[idx[0]].rotation & 0x3FF;
                            if (k != 0) {
                                const s16 *tbl = gSineTable;
                                s16 diff = (angle - prevAngle) & 0x3FF;
                                if (tbl[diff] >= 0) {
                                    angle = prevAngle + diff;
                                } else {
                                    angle = prevAngle - ((prevAngle - angle) & 0x3FF);
                                }
                            }
                            data->unkA += ((s32)((u16)angle * weight) << 8) >> 16;
                            prevAngle = (u16)angle;
                        }

                        if (flags & 4) {
                            tmpScale[0] = (weight * ((AnimKeyframe *)data->unk1C)[idx[0]].scale.v.x) >> 8;
                            tmpScale[1] = (weight * ((AnimKeyframe *)data->unk1C)[idx[0]].scale.v.y) >> 8;
                            data->unk10 += tmpScale[0];
                            data->unk12 += tmpScale[1];
                        }

                        if (flags & 2) {
                            AnimKeyframe *kf2 = &((AnimKeyframe *)data->unk1C)[idx[0]];
                            delta.x = (weight * (kf2->pos.v.x << 8)) >> 8;
                            delta.y = (weight * (kf2->pos.v.y << 8)) >> 8;
                            pos.x += delta.x;
                            pos.y += delta.y;
                        }

                        k++;
                    } while ((k != 3) && (++idx[0] < data->unk0));
                }
            }

            if (flags & 2) {
                data->unkC = pos.x >> 8;
                data->unkE = pos.y >> 8;
            }

            if ((data->spr14 != NULL) && !(data->unk4 & 4) && !(mask & 1)) {
                if (data->spr14->frameFlags & 0x18000) {
                    UpdateSpriteAnimation_BG(data->spr14);
                } else {
                    UpdateSpriteAnimation(data->spr14);
                }
            }
        }
    nextIter:;
    }

    return ret;
}

void sub_80C5294(UnknownIwramData *data)
{
    AnimSpriteEntry *entry;
    Sprite *s;
    u8 idx = ((u8 *)&data->unk4)[3];

    if (idx == 0) {
        entry = (AnimSpriteEntry *)data->unk24;
    } else {
        u8 count = data->unk0;
        entry = (AnimSpriteEntry *)(((u8 *)data->unk1C + count * 16) + (count * data->unk3 + 1) * 4) + (idx - 1);
    }

    s = data->spr14;
    if (s->anim != entry->anim || s->variant != entry->variant) {
        AnimSpriteEntry *prev;
        u32 prevTiles;

        s->anim = entry->anim;
        data->spr14->variant = entry->variant;
        prev = (AnimSpriteEntry *)data->unk20;
        prevTiles = prev->tiles;
        if (prevTiles & 0xF0000000) {
            Sprite *s2 = data->spr14;
            s2->tiles = (void *)(uintptr_t)(prevTiles & 0x0FFFFFFF);
            s2->frameFlags &= ~0x18000;
            s2->frameFlags |= ((prev->tiles >> 28) - 1) << 15;
        } else {
            if (prevTiles == 0) {
                VramFree(data->spr14->tiles);
            }
            if (entry->tiles == 0) {
                data->spr14->tiles = VramMalloc(entry->tileCount);
            } else {
                data->spr14->tiles = (void *)(uintptr_t)entry->tiles;
            }
        }
        data->unk20 = (s32 *)entry;
    }
}

s32 sub_80C5334(UnknownIwramData **param0, u8 param1, u32 mask, u16 frame)
{
    u8 flags = 0;
    s32 ret = 0;
    s16 i;

    for (i = 0; i < param1; i++) {
        UnknownIwramData *data = param0[i];
        AnimKeyframe *kfBase;
        AnimKeyframe *kf;
        u16 lastFrame;
        u8 j;
        s32 found = 0;

        if (data->unk2 != 0) {
            sub_80C5334(data->unk30, data->unk2, mask, frame);
        }

        kf = (AnimKeyframe *)data->unk1C;
        data->unk8 = frame;
        lastFrame = kf[data->unk0 - 1].frame;
        kfBase = kf;
        if (frame > lastFrame) {
            frame = 0;
            data->unk1 = 0;
        } else if (frame == lastFrame) {
            ret = -1;
        }

        j = 0;
        for (; j < data->unk0; kf++, j++) {
            if (kf->frame == frame) {
                DmaCopy32(3, kf, &data->unk4, 0x10);
                data->unk1 = j;
                data->unk28 = (intptr_t)((u32 *)((u8 *)kfBase + data->unk0 * 16) + j * data->unk3 + 1);
                if (data->spr14 != NULL) {
                    sub_80C5294(data);
                }
                goto nextIter;
            } else if (kf->frame > frame) {
                if (j != 0) {
                    DmaCopy32(3, --kf, &data->unk4, 0x10);
                    data->unk8 = frame;
                }
                break;
            }
        }

        if (!found) {
            u8 idx[2];
            s16 tmpScale[2];
            s32 startIdx = (u8)(j - 1);
            s16 prevAngle;
            Vec2_32 pos;
            Vec2_32 delta;
            u8 k;

            data->unk1 = startIdx;
            data->unk28 = (intptr_t)((u32 *)((u8 *)kfBase + data->unk0 * 16) + startIdx * data->unk3 + 1);

            for (idx[0] = startIdx + 1; (idx[0] < data->unk0) && ((s32)idx[0] < startIdx + 3); idx[0]++) {
                AnimKeyframe *cur = (AnimKeyframe *)((uintptr_t)data->unk1C + idx[0] * sizeof(AnimKeyframe));
                AnimKeyframe *prev = cur - 1;
                if (prev->pos.raw != cur->pos.raw) {
                    flags |= 2;
                }
                if (prev->scale.raw != cur->scale.raw) {
                    flags |= 4;
                }
                if (prev->rotation != cur->rotation) {
                    flags |= 1;
                }
            }

            if (flags != 0) {
                k = 0;
                if (flags & 4) {
                    data->unk12 = 0;
                    data->unk10 = 0;
                }
                if (flags & 2) {
                    pos.y = 0;
                    pos.x = 0;
                }
                if (flags & 1) {
                    data->unkA = 0;
                }

                idx[0] = startIdx;
                if ((u8)startIdx < data->unk0) {
                    do {
                        s16 weight = Q(1);
                        u8 l = 0;
                        idx[1] = startIdx;
                        if ((u8)startIdx < data->unk0) {
                            do {
                                if (idx[0] != idx[1]) {
                                    weight = (s16)((u32)((weight * (s16)Div(
                                        (data->unk8 - ((AnimKeyframe *)data->unk1C)[idx[1]].frame) << 16,
                                        (((AnimKeyframe *)data->unk1C)[idx[0]].frame - ((AnimKeyframe *)data->unk1C)[idx[1]].frame) << 8)) << 8) >> 16);
                                }
                                l++;
                            } while ((l != 3) && (++idx[1] < data->unk0));
                        }

                        if (flags & 1) {
                            s16 angle = ((AnimKeyframe *)data->unk1C)[idx[0]].rotation & 0x3FF;
                            if (k != 0) {
                                const s16 *tbl = gSineTable;
                                s16 diff = (angle - prevAngle) & 0x3FF;
                                if (tbl[diff] >= 0) {
                                    angle = prevAngle + diff;
                                } else {
                                    angle = prevAngle - ((prevAngle - angle) & 0x3FF);
                                }
                            }
                            data->unkA += ((s32)(angle * weight) << 8) >> 16;
                            prevAngle = (u16)angle;
                        }

                        if (flags & 4) {
                            tmpScale[0] = (weight * ((AnimKeyframe *)data->unk1C)[idx[0]].scale.v.x) >> 8;
                            tmpScale[1] = (weight * ((AnimKeyframe *)data->unk1C)[idx[0]].scale.v.y) >> 8;
                            data->unk10 += tmpScale[0];
                            data->unk12 += tmpScale[1];
                        }

                        if (flags & 2) {
                            AnimKeyframe *kf2 = &((AnimKeyframe *)data->unk1C)[idx[0]];
                            delta.x = (weight * (kf2->pos.v.x << 8)) >> 8;
                            delta.y = (weight * (kf2->pos.v.y << 8)) >> 8;
                            pos.x += delta.x;
                            pos.y += delta.y;
                        }

                        k++;
                    } while ((k != 3) && (++idx[0] < data->unk0));
                }
            }

            if (flags & 2) {
                data->unkC = pos.x >> 8;
                data->unkE = pos.y >> 8;
            }

            if (data->spr14 != NULL) {
                sub_80C5294(data);
                if ((data->spr14 != NULL) && !((data->unk4 | mask) & 4) && !(mask & 1)) {
                    sub_80BF540(data->spr14, frame);
                }
            }
        }
    nextIter:;
    }

    return ret;
}

s32 sub_80C571C(UnknownIwramData **param0, u8 param1, u32 mask)
{
    u8 flags = 0;
    s32 ret = 0;
    s16 i;
    s32 found = 0;

    for (i = 0; i < param1; i++) {
        UnknownIwramData *data = param0[i];
        AnimKeyframe *kf;
        u16 frame;
        u16 lastFrame;
        u8 j;

        sub_80C571C(data->unk30, i, mask);

        kf = (AnimKeyframe *)data->unk1C;
        frame = ++data->unk8;
        lastFrame = kf[data->unk0 - 1].frame;
        if (frame > lastFrame) {
            frame = 0;
            data->unk1 = 0;
        } else if (frame == lastFrame) {
            ret = -1;
        }

        kf += data->unk1;
        j = data->unk1;
        for (; j < data->unk0; kf++, j++) {
            if (kf->frame == frame) {
                DmaCopy32(3, kf, &data->unk4, 0x10);
                data->unk1 = j;
                data->unk28 = (intptr_t)((u32 *)((u8 *)data->unk1C + data->unk0 * 16) + j * data->unk3 + 1);
                if (data->spr14 != NULL) {
                    sub_80C5294(data);
                }
                goto nextIter;
            } else if (kf->frame > frame) {
                if (j != 0) {
                    DmaCopy32(3, --kf, &data->unk4, 0x10);
                    data->unk8 = frame;
                }
                break;
            }
        }

        if (!found) {
            u8 prevIdx = j - 1;
            AnimKeyframe *base;
            AnimKeyframe *cur;
            AnimKeyframe *prev;

            data->unk1 = prevIdx;
            data->unk28 = (intptr_t)((u32 *)((u8 *)data->unk1C + data->unk0 * 16) + prevIdx * data->unk3 + 1);
            base = (AnimKeyframe *)data->unk1C;

            cur = (AnimKeyframe *)((j * sizeof(AnimKeyframe)) + (uintptr_t)base);
            prev = cur - 1;
            if (prev->pos.raw != cur->pos.raw) {
                flags |= 2;
            }
            if (prev->scale.raw != cur->scale.raw) {
                flags |= 4;
            }
            if (prev->rotation != cur->rotation) {
                flags |= 1;
            }

            if (flags != 0) {
                u16 t = Div((data->unk8 - ((AnimKeyframe *)((prevIdx * sizeof(AnimKeyframe)) + (uintptr_t)base))->frame) << 16,
                            (((AnimKeyframe *)((prevIdx * sizeof(AnimKeyframe)) + (uintptr_t)base))[1].frame - ((AnimKeyframe *)((prevIdx * sizeof(AnimKeyframe)) + (uintptr_t)base))->frame) << 8);

                if (flags & 4) {
                    AnimKeyframe *p0 = (AnimKeyframe *)((prevIdx * sizeof(AnimKeyframe)) + (uintptr_t)data->unk1C);
                    AnimKeyframe *p1 = p0 + 1;
                    data->unk10 = (((p1->scale.v.x - p0->scale.v.x) * t) >> 8) + (u16)p0->scale.v.x;
                    data->unk12 = (((p1->scale.v.y - p0->scale.v.y) * t) >> 8) + (u16)p0->scale.v.y;
                }
                if (flags & 2) {
                    AnimKeyframe *p0 = (AnimKeyframe *)((prevIdx * sizeof(AnimKeyframe)) + (uintptr_t)data->unk1C);
                    AnimKeyframe *p1 = p0 + 1;
                    data->unkC = (((p1->pos.v.x - p0->pos.v.x) * t) >> 8) + (u16)p0->pos.v.x;
                    data->unkE = (((p1->pos.v.y - p0->pos.v.y) * t) >> 8) + (u16)p0->pos.v.y;
                }
                if (flags & 1) {
                    AnimKeyframe *p0 = (AnimKeyframe *)((prevIdx * sizeof(AnimKeyframe)) + (uintptr_t)data->unk1C);
                    u16 a0 = p0->rotation & 0x3FF;
                    u16 a1 = p0[1].rotation & 0x3FF;
                    u16 target;
                    if (gSineTable[(a1 - a0) & 0x3FF] >= 0) {
                        target = a0 + ((a1 - a0) & 0x3FF);
                    } else {
                        target = a0 - ((a0 - a1) & 0x3FF);
                    }
                    data->unkA = (a0 + ((((s16)target - (s16)a0) * t) >> 8)) & 0x3FF;
                }
            }

            if ((data->spr14 != NULL) && !((data->unk4 | mask) & 4) && !(mask & 1)) {
                if (data->spr14->frameFlags & 0x18000) {
                    UpdateSpriteAnimation_BG(data->spr14);
                } else {
                    UpdateSpriteAnimation(data->spr14);
                }
            }
        }
    nextIter:;
    }

    return ret;
}

void sub_80C59E8(UnknownIwramData **param0, u8 param1, Vec2_32 *screenPos, s16 *scale, s16 rotation)
{
    s16 localScale[2];
    SpriteTransform transform;
    s16 localRot;
    Vec2_32 localPos;
    s16 i;

    for (i = param1 - 1; i >= 0; i--) {
        UnknownIwramData *data = param0[i];
        Sprite *s;
        u8 j;

        DmaCopy32(3, &data->unk10, localScale, 4);

        if (rotation != 0) {
            localPos.x = ((COS(rotation) * data->unkC) >> 6) - ((SIN(rotation) * data->unkE) >> 6);
            localPos.y = ((SIN(rotation) * data->unkC) >> 6) + ((COS(rotation) * data->unkE) >> 6);
        } else {
            localPos.x = Q(data->unkC);
            localPos.y = Q(data->unkE);
        }

        if ((scale[0] != Q(1)) || (scale[1] != Q(1))) {
            localPos.x = (scale[0] * localPos.x) >> 8;
            localPos.y = (scale[1] * localPos.y) >> 8;
            j = 0;
            do {
                localScale[j] = (scale[j] * localScale[j]) >> 8;
                j++;
            } while (j <= 1);
        }

        localPos.x += screenPos->x;
        localPos.y += screenPos->y;
        {
            s32 t = rotation + data->unkA;
            u16 t2 = t & 0x3FF;
            *(u16 *)&localRot = t2;
            {
                s32 v = localRot;
                data->unk2C = v;
            }
            if (data->unk2 != 0) {
                sub_80C59E8(data->unk30, data->unk2, &localPos, localScale, t2);
            }
        }

        s = data->spr14;
        if ((s != NULL) && !(data->unk4 & 4) && (!(*(const u32 *)data->unk18 & 4) || !(s->frameFlags & SPRITE_FLAG_MASK_ANIM_OVER))) {
            const u32 *unk18 = (const u32 *)data->unk18;
            u32 flags = s->frameFlags & ~SPRITE_FLAG_MASK_PRIORITY;
            s->frameFlags = flags;
            s->frameFlags = flags | ((((data->unk4 & 0xC00000) >> 22) + ((*unk18 & 0xC00000) >> 22)) << 12);
            s->oamFlags = ((((data->unk4 & 0x3FE000) >> 13) + ((*unk18 & 0x3FE000) >> 13)) << 6);

            if ((*(const u32 *)data->unk18 & 8)
                && ((localRot != 0) || (scale[0] != Q(1)) || (scale[1] != Q(1))
                    || ((SPRITE_FLAG_GET(data->spr14, BG_ID) > 1) && (gDispCnt & 3)))) {
                Sprite *s2 = data->spr14;
                u32 ff = s2->frameFlags & ~SPRITE_FLAG_MASK_ROT_SCALE;
                s2->frameFlags = ff;
                s2->frameFlags = ff | (SPRITE_FLAG_MASK_ROT_SCALE_ENABLE | gNextFreeAffineIndex);

                if ((localRot != 0) || (localScale[0] != Q(1)) || (localScale[1] != localScale[0])) {
                    gNextFreeAffineIndex++;
                }

                transform.rotation = localRot;
                if ((localScale[0] > (s16)Q(1)) || (localScale[1] > (s16)Q(1))) {
                    data->spr14->frameFlags |= SPRITE_FLAG_MASK_ROT_SCALE_DOUBLE_SIZE;
                } else {
                    data->spr14->frameFlags &= ~SPRITE_FLAG_MASK_ROT_SCALE_DOUBLE_SIZE;
                }

                transform.qScaleX = localScale[0];
                transform.qScaleY = localScale[1];
                transform.x = I(localPos.x);
                transform.y = I(localPos.y);

                if (((AnimSpriteEntry *)data->unk20)->tiles & 0xF0000000) {
                    Sprite *spr = data->spr14;
                    sub_80BECF8(spr, &transform, &gBgAffineRegs[(spr->frameFlags >> 15) - 2]);
                } else {
                    TransformSprite(data->spr14, &transform);
                }
            } else {
                Sprite *s2;
                data->spr14->x = I(localPos.x);
                data->spr14->y = I(localPos.y);
                s2 = data->spr14;
                s2->frameFlags &= ~SPRITE_FLAG_MASK_ROT_SCALE_ENABLE;
                if (data->unk4 & 1) {
                    s2->frameFlags |= SPRITE_FLAG_MASK_X_FLIP;
                }
                if (data->unk4 & 2) {
                    data->spr14->frameFlags |= SPRITE_FLAG_MASK_Y_FLIP;
                }
            }

            if (data->spr14->frameFlags & SPRITE_FLAG_MASK_BG_ID) {
                sub_80BE46C(data->spr14);
            } else {
                DisplaySprite(data->spr14);
            }
        }
    }
}

void sub_80C5D58(UnknownIwramData **param0, u8 param1, Vec2_32 *screenPos)
{
    Vec2_32 pos;
    s16 i;

    for (i = param1 - 1; i >= 0; i--) {
        UnknownIwramData *data = param0[i];
        Sprite *s;
        pos.x = screenPos->x + Q(data->unkC);
        pos.y = screenPos->y + Q(data->unkE);

        s = data->spr14;
        if ((s != NULL) && !(data->unk4 & 4) && (!(*(u32 *)data->unk18 & 4) || !(s->frameFlags & SPRITE_FLAG_MASK_ANIM_OVER))) {
            Sprite *s2;

            s->x = I(pos.x);
            data->spr14->y = I(pos.y);

            s2 = data->spr14;
            s2->frameFlags &= ~SPRITE_FLAG_MASK_ROT_SCALE_ENABLE;
            s2->frameFlags &= ~SPRITE_FLAG_MASK_PRIORITY;
            s2->frameFlags |= ((((data->unk4 & 0xC00000) >> 22) + ((*(const u32 *)data->unk18 & 0xC00000) >> 22)) << 12);
            s2->oamFlags = ((((data->unk4 & 0x3FE000) >> 13) + ((*(const u32 *)data->unk18 & 0x3FE000) >> 13)) << 6);

            if (data->unk4 & 1) {
                data->spr14->frameFlags |= SPRITE_FLAG_MASK_X_FLIP;
            }
            if (data->unk4 & 2) {
                data->spr14->frameFlags |= SPRITE_FLAG_MASK_Y_FLIP;
            }
            s2 = data->spr14;

            if (s2->frameFlags & SPRITE_FLAG_MASK_BG_ID) {
                sub_80BE46C(s2);
            } else {
                DisplaySprite(s2);
            }
        }

        if (data->unk2 != 0) {
            sub_80C5D58(data->unk30, data->unk2, &pos);
        }
    }
}
