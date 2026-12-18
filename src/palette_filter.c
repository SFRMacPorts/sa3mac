#include <math.h> // powf
#include <limits.h> // UINT_MAX, USHRT_MAX
#include "global.h"
#include "flags.h"
#include "core.h"
#include "trig.h"
#include "color.h"
#include "palette_filter.h"

extern void BgLayer_QueueSprite(SpriteInstance *s);
extern void BgLayer_TransformSprite(SpriteInstance *s, SpriteAffineParams *transform, BgAffineParams *affine);
extern AnimStepResult Sprite_SeekAnimation(SpriteInstance *s, u16 elapsedFrames);

// TODO: Merge sprite_rig_util.c into this!

// Copy colors (srcPalette -> gBgPaletteShadow) and mask them using gColorChannelMap
void PaletteFilter_UploadBgThroughMap(const ColorBits *srcPalette, u8 destBgPaletteColorOffset, u16 numColors)
{
    u16 i;

    for (i = 0; i < numColors; srcPalette++, i++) {
        gBgPaletteShadow[destBgPaletteColorOffset + i] = //
            gColorChannelMap[0][(COLOR_RED_FIELD & *srcPalette) >> COLOR_RED_SHIFT] | //
            gColorChannelMap[1][(COLOR_GREEN_FIELD & *srcPalette) >> COLOR_GREEN_SHIFT] | //
            gColorChannelMap[2][(COLOR_BLUE_FIELD & *srcPalette) >> COLOR_BLUE_SHIFT];
    }

    if (gPalettePostCopyFilter != NULL) {
        gPalettePostCopyFilter(gBgPaletteShadow, destBgPaletteColorOffset, numColors);
    }

    gCoreFlags |= SYS_FLAG_BG_PAL_DIRTY;
}

// Inverts the colors in gColorChannelMap
void PaletteFilter_NegateRgbMap(void)
{
    u8 i;

#ifdef __clang__
#pragma clang loop vectorize(disable) unroll(disable)
#endif
    for (i = 0; i < ARRAY_COUNT(gColorChannelMap[CHANNEL_INDEX_RED]); i++) {
        gColorChannelMap[CHANNEL_INDEX_RED][i] = COLOR_RED_FIELD - gColorChannelMap[CHANNEL_INDEX_RED][i];
        gColorChannelMap[CHANNEL_INDEX_GREEN][i] = COLOR_GREEN_FIELD - gColorChannelMap[CHANNEL_INDEX_GREEN][i];
        gColorChannelMap[CHANNEL_INDEX_BLUE][i] = COLOR_BLUE_FIELD - gColorChannelMap[CHANNEL_INDEX_BLUE][i];
    }
}

void PaletteFilter_OffsetRgbMap(PaletteFilterChannelAdjust *offsets)
{
    u8 i;

    // NOTE(Jace): For 32bit RGBA, these could just simply be set without shifts + masking!
    for (i = 0; i < ARRAY_COUNT(gColorChannelMap[0]); i++) {
        s32 color = (gColorChannelMap[CHANNEL_INDEX_RED][i] >> COLOR_RED_SHIFT) + offsets->redAdjust;
        if (color < 0) {
            gColorChannelMap[CHANNEL_INDEX_RED][i] = 0;
        } else if (color > CHANNEL_VALUE_MASK) {
            gColorChannelMap[CHANNEL_INDEX_RED][i] = COLOR_RED_FIELD;
        } else {
#if COLOR_IS_RGB555_FORMAT
            gColorChannelMap[CHANNEL_INDEX_RED][i] = color;
#else
            gColorChannelMap[CHANNEL_INDEX_RED][i] = (color << COLOR_RED_SHIFT) & COLOR_RED_FIELD;
#endif
        }

        color = (gColorChannelMap[CHANNEL_INDEX_GREEN][i] >> COLOR_GREEN_SHIFT) + offsets->greenAdjust;
        if (color < 0) {
            gColorChannelMap[CHANNEL_INDEX_GREEN][i] = 0;
        } else if (color > CHANNEL_VALUE_MASK) {
            gColorChannelMap[CHANNEL_INDEX_GREEN][i] = COLOR_GREEN_FIELD;
        } else {
            gColorChannelMap[CHANNEL_INDEX_GREEN][i] = (color << COLOR_GREEN_SHIFT) & COLOR_GREEN_FIELD;
        }

        color = (gColorChannelMap[CHANNEL_INDEX_BLUE][i] >> COLOR_BLUE_SHIFT) + offsets->blueAdjust;
        if (color < 0) {
            gColorChannelMap[CHANNEL_INDEX_BLUE][i] = 0;
        } else if (color > CHANNEL_VALUE_MASK) {
            gColorChannelMap[CHANNEL_INDEX_BLUE][i] = COLOR_BLUE_FIELD;
        } else {
            gColorChannelMap[CHANNEL_INDEX_BLUE][i] = (color << COLOR_BLUE_SHIFT) & COLOR_BLUE_FIELD;
        }
    }
}

void PaletteFilter_ContrastRgbMap(PaletteFilterChannelAdjust *contrast)
{
    s32 unusedScratch;
    ColorBitsSigned signedFullColor;
    float unusedScaled;
#if COLOR_IS_RGB555_FORMAT
    float color;
#else
    double color;
#endif
    float colorG;
    float colorB;
    s32 newColor;
    u8 i;

#ifdef __clang__
#pragma clang loop vectorize(disable) unroll(disable)
#endif
    for (i = 0; i < ARRAY_COUNT(gColorChannelMap[CHANNEL_INDEX_RED]); i++) {
        signedFullColor = gColorChannelMap[CHANNEL_INDEX_RED][i];
        color = signedFullColor;
        if (signedFullColor < 0) {
#if COLOR_IS_RGB555_FORMAT
            color += (float)(USHRT_MAX + 1);
#else
            // TODO: This should only be run on platforms using 32bit RGBA colors, to prevent overflows.
            color = (float)((double)color + (double)(UINT_MAX + 1));
#endif
        }

        newColor = ((color * ((contrast->redAdjust + 16.0f) / 16.f)) - (float)contrast->redAdjust);
        if (newColor < 0) {
            gColorChannelMap[CHANNEL_INDEX_RED][i] = 0;
        } else if (newColor > CHANNEL_VALUE_MASK) {
            gColorChannelMap[CHANNEL_INDEX_RED][i] = COLOR_RED_FIELD;
        } else {
            gColorChannelMap[CHANNEL_INDEX_RED][i] = newColor;
        }

        colorG = (gColorChannelMap[CHANNEL_INDEX_GREEN][i] >> COLOR_GREEN_SHIFT);
        newColor = ((colorG * ((contrast->greenAdjust + 16.0f) / 16.f)) - (float)contrast->greenAdjust);
        if (newColor < 0) {
            gColorChannelMap[CHANNEL_INDEX_GREEN][i] = 0;
        } else if (newColor > CHANNEL_VALUE_MASK) {
            gColorChannelMap[CHANNEL_INDEX_GREEN][i] = COLOR_GREEN_FIELD;
        } else {
            gColorChannelMap[CHANNEL_INDEX_GREEN][i] = (newColor << COLOR_GREEN_SHIFT) & COLOR_GREEN_FIELD;
        }

        colorB = (gColorChannelMap[CHANNEL_INDEX_BLUE][i] >> COLOR_BLUE_SHIFT);
        newColor = ((colorB * ((contrast->blueAdjust + 16.0f) / 16.f)) - (float)contrast->blueAdjust);
        if (newColor < 0) {
            gColorChannelMap[CHANNEL_INDEX_BLUE][i] = 0;
        } else if (newColor > CHANNEL_VALUE_MASK) {
            gColorChannelMap[CHANNEL_INDEX_BLUE][i] = COLOR_BLUE_FIELD;
        } else {
            gColorChannelMap[CHANNEL_INDEX_BLUE][i] = (newColor << COLOR_BLUE_SHIFT) & COLOR_BLUE_FIELD;
        }
    }
}

void PaletteFilter_GammaRgbMap(PaletteFilterChannelGamma *exponents)
{
    s16 *unusedMapRow;
    s16 rawRed;
    s32 newGreen;
    s32 newBlue;
    float color;
    s32 newRed;
    u8 unusedIndex;
    u8 i;
    const float chanMax = (float)CHANNEL_VALUE_MASK;

#ifdef __clang__
#pragma clang loop vectorize(disable) unroll(disable)
#endif
    for (i = 0; i < ARRAY_COUNT(gColorChannelMap[CHANNEL_INDEX_RED]); i++) {
        rawRed = gColorChannelMap[CHANNEL_INDEX_RED][i];
        color = (rawRed);
        if (rawRed < 0) {
#if COLOR_IS_RGB555_FORMAT
            color += (float)(USHRT_MAX + 1);
#else
            // TODO: This should only be run on platforms using 32bit RGBA colors, to prevent overflows.
            color = (float)((double)color + (double)(UINT_MAX + 1));
#endif
        }

        newRed = powf((color / chanMax), exponents->redExponent) * chanMax;
        if (newRed < 0) {
            gColorChannelMap[CHANNEL_INDEX_RED][i] = 0;
        } else if (newRed > CHANNEL_VALUE_MASK) {
            gColorChannelMap[CHANNEL_INDEX_RED][i] = COLOR_RED_FIELD;
        } else {
            gColorChannelMap[CHANNEL_INDEX_RED][i] = newRed;
        }

        newGreen = powf((gColorChannelMap[CHANNEL_INDEX_GREEN][i] >> COLOR_GREEN_SHIFT) / chanMax, exponents->greenExponent) * chanMax;
        if (newGreen < 0) {
            gColorChannelMap[CHANNEL_INDEX_GREEN][i] = 0;
        } else if (newGreen > COLOR_RED_FIELD) {
            gColorChannelMap[CHANNEL_INDEX_GREEN][i] = COLOR_GREEN_FIELD;
        } else {
            gColorChannelMap[CHANNEL_INDEX_GREEN][i] = newGreen << COLOR_GREEN_SHIFT;
        }

        newBlue = (powf((gColorChannelMap[CHANNEL_INDEX_BLUE][i] >> COLOR_BLUE_SHIFT) / chanMax, exponents->blueExponent) * chanMax);
        if (newBlue < 0) {
            gColorChannelMap[CHANNEL_INDEX_BLUE][i] = 0;
        } else if (newBlue > CHANNEL_VALUE_MASK) {
            gColorChannelMap[CHANNEL_INDEX_BLUE][i] = COLOR_BLUE_FIELD;
        } else {
            gColorChannelMap[CHANNEL_INDEX_BLUE][i] = newBlue << COLOR_BLUE_SHIFT;
        }
    }
}

void PaletteFilter_ConvertToGrayscale(ColorBits *palette, u8 colorOffset, u16 numColors)
{
    u16 i;

    for (i = 0; i < numColors; i++) {
        {
            ColorBits color;
            color = I((77 * ((COLOR_RED_FIELD & palette[colorOffset + i]) >> COLOR_RED_SHIFT)) //
                      + (150 * ((COLOR_GREEN_FIELD & palette[colorOffset + i]) >> COLOR_GREEN_SHIFT)) //
                      + (29 * ((COLOR_BLUE_FIELD & palette[colorOffset + i]) >> COLOR_BLUE_SHIFT)));
            if (color > CHANNEL_VALUE_MASK) {
                palette[colorOffset + i] = RGB_WHITE;
            } else {
                palette[colorOffset + i] = (color << COLOR_RED_SHIFT) | (color << COLOR_GREEN_SHIFT) | (color << COLOR_BLUE_SHIFT);
            }
        }
    }
}

void PaletteFilter_ConvertToAmber(ColorBits *palette, u8 colorOffset, u16 numColors)
{
    u16 i;

    for (i = 0; i < numColors; i++) {
        {
            ColorBits color;
            color = I((77 * ((COLOR_RED_FIELD & palette[colorOffset + i]) >> COLOR_RED_SHIFT)) + (150 * ((COLOR_GREEN_FIELD & palette[colorOffset + i]) >> COLOR_GREEN_SHIFT))
                      + (29 * ((COLOR_BLUE_FIELD & palette[colorOffset + i]) >> COLOR_BLUE_SHIFT)));
            if (color > CHANNEL_VALUE_MASK) {
                palette[colorOffset + i] = 0x1BF;
            } else {
                palette[colorOffset + i] = color | (((s32)(color * 109) / 255) << COLOR_GREEN_SHIFT);
            }
        }
    }
}

void PaletteFilter_ResetRgbMap(void)
{
    u8 i;

#ifdef __clang__
#pragma clang loop vectorize(disable) unroll(disable)
#endif
    for (i = 0; i < ARRAY_COUNT(gColorChannelMap[CHANNEL_INDEX_RED]); i++) {
        gColorChannelMap[CHANNEL_INDEX_RED][i] = i << COLOR_RED_SHIFT;
        gColorChannelMap[CHANNEL_INDEX_GREEN][i] = i << COLOR_GREEN_SHIFT;
        gColorChannelMap[CHANNEL_INDEX_BLUE][i] = i << COLOR_BLUE_SHIFT;
    }

    gPalettePostCopyFilter = NULL;
}

void PaletteFilter_ConvertToBlackWhite(ColorBits *palette, u8 colorOffset, u16 numColors)
{
    u16 i;

    for (i = 0; i < numColors; i++) {
        {
            s8 color;
            color = I((77 * ((COLOR_RED_FIELD & palette[colorOffset + i]) >> COLOR_RED_SHIFT)) //
                      + (150 * ((COLOR_GREEN_FIELD & palette[colorOffset + i]) >> COLOR_GREEN_SHIFT)) //
                      + (29 * ((COLOR_BLUE_FIELD & palette[colorOffset + i]) >> COLOR_BLUE_SHIFT)));
            if (color >= 0 && color < 16) {
                palette[colorOffset + i] = 0;
            } else {
                palette[colorOffset + i] = RGB_WHITE;
            }
        }
    }
}

ColorBits PaletteFilter_MapColor(ColorBits color)
{
    ColorBits outColor = color;
    if (gCoreFlags & FLAGS_PALETTE_FILTER_BG) {
        outColor = (gColorChannelMap[CHANNEL_INDEX_RED][(color & COLOR_RED_FIELD) >> COLOR_RED_SHIFT] //
                    | gColorChannelMap[CHANNEL_INDEX_GREEN][(color & COLOR_GREEN_FIELD) >> COLOR_GREEN_SHIFT] //
                    | gColorChannelMap[CHANNEL_INDEX_BLUE][(color & COLOR_BLUE_FIELD) >> COLOR_BLUE_SHIFT]);
    }

    return outColor;
}

void *SpriteRig_CreateNode(const SpriteRigNodeDef **defCursor, u8 hitboxCount)
{
    const SpriteRigNodeDef *peekedDef;
    const SpriteRigNodeDef *def;
    s32 tilesWord;
    u32 numChildren;
    u8 hitboxIdx;
    u8 childIdx;
    SpriteRigNode *node;
    SpriteRigSprite *rigSprite;

    peekedDef = *defCursor;
    if (peekedDef->animId == 0 && peekedDef->variant == 0 && peekedDef->tileCount == 0) {
        numChildren = peekedDef->spritelessChildCount;
    } else {
        numChildren = peekedDef->childCount;
    }
    node = IwramHeap_Reserve((sizeof(SpriteRigNode) + (numChildren * sizeof(uintptr_t))));
    node->frame = 0;
    node->worldRotation = 0;
    def = *defCursor;
    if (def->animId == 0 && def->variant == 0 && def->tileCount == 0) {
        node->defaultSpriteEntry = NULL;
        node->curSpriteEntry = NULL;
        node->partSprite = NULL;
        *defCursor = (SpriteRigNodeDef *)&def->tiles;
    } else {
        rigSprite = IwramHeap_Reserve((sizeof(SpriteInstance) - sizeof(HitboxSlot)) + (hitboxCount * sizeof(HitboxSlot)));
        node->partSprite = (void *)rigSprite;
        node->defaultSpriteEntry = (s32 *)def;
        node->curSpriteEntry = (s32 *)def;
        tilesWord = def->tiles;

        {
            if (def->tiles == 0) {
                node->partSprite->oamOrderBits = (s16)(((u32)(node->flags << 10) >> 0x17) << 6);

                node->partSprite->animId = def->animId;
                node->partSprite->variant = def->variant;
                node->partSprite->qFrameTimer = 0;
                node->partSprite->lastVariantId = 0xFF;
                node->partSprite->playbackRate = 0x10;
                node->partSprite->x = 0;
                node->partSprite->y = 0;
                node->partSprite->frameFlags = (node->flags & 0xC00000) >> 10;
            } else {
                rigSprite->s.oamOrderBits = (s16)(((u32)(node->flags << 10) >> 0x17) << 6);

                // TODO: Is iwramDat actually the correct base poiter here?
                node->partSprite->animId = def->animId;
                node->partSprite->variant = def->variant;
                node->partSprite->qFrameTimer = 0;
                node->partSprite->lastVariantId = 0xFF;
                node->partSprite->playbackRate = 0x10;
                node->partSprite->x = 0;
                node->partSprite->y = 0;
                node->partSprite->frameFlags = (node->flags & 0xC00000) >> 10;
            }
        }

        for (hitboxIdx = 0; hitboxIdx < hitboxCount; hitboxIdx++) {
            node->partSprite->hitboxSlots[hitboxIdx].index = -1;
        }
        *defCursor = (void *)(((u8 *)(*defCursor)) + 8);
    }

    node->restKeyframe = *defCursor;
    DmaCopy32(3, node->restKeyframe, &node->flags, 0x10);
    *defCursor = (void *)(((u8 *)node->restKeyframe) + 0x14);
    node->childCount = numChildren;
    if (node->childCount != 0) {
        for (childIdx = 0; childIdx < node->childCount; childIdx++) {
            node->children[childIdx] = SpriteRig_CreateNode(defCursor, hitboxCount);
        }
    }
    return node;
}

void SpriteRig_BindAnimation(SpriteRigNode **nodes, u8 nodeCount, s32 **trackCursor)
{
    SpriteRigNode *node;
    s16 i;
    u16 unusedFrame;
    u32 *unusedTrackWords;

    for (i = 0; i < nodeCount; i++) {
        s32 *trackHeader;
        s32 *nextTrack;
        s32 trackWordCount;
        node = nodes[i];
        trackHeader = *trackCursor;
        trackWordCount = *trackHeader;
        nextTrack = trackHeader + 1;
        *trackCursor += 1;
        nextTrack += trackWordCount;
        node->keyframeCount = trackHeader[1];
        node->keyframeIndex = 0;
        *trackCursor += 1;
        node->keyframes = *trackCursor;
        node->extraWordsPerKeyframe = node->keyframes[node->keyframeCount * 4];
        node->frame = 0xFFFF;
        DmaCopy32(3, node->keyframes, &node->flags, 0x10);

        *trackCursor = nextTrack;
        if (node->childCount != 0) {
            SpriteRig_BindAnimation(node->children, node->childCount, trackCursor);
        }
    }
}

s32 SpriteRig_AdvanceSmooth(SpriteRigNode **nodes, u8 nodeCount, u32 mask)
{
    u8 flags = 0;
    s32 ret = 0;
    s16 i;

    for (i = 0; i < nodeCount; i++) {
        SpriteRigNode *data = nodes[i];
        SpriteRigKeyframe *kfBase;
        SpriteRigKeyframe *kf;
        u16 frame;
        u16 lastFrame;
        u8 j;
        s32 found = 0;

        if (data->childCount != 0) {
            SpriteRig_AdvanceSmooth(data->children, data->childCount, mask);
        }

        kf = (SpriteRigKeyframe *)data->keyframes;
        frame = ++data->frame;
        lastFrame = kf[data->keyframeCount - 1].frame;
        kfBase = kf;
        if (frame > lastFrame) {
            frame = 0;
            data->keyframeIndex = 0;
        } else if (frame == lastFrame) {
            ret = -1;
        }

        kf += data->keyframeIndex;
        j = data->keyframeIndex;
        for (; j < data->keyframeCount; kf++, j++) {
            if (kf->frame == frame) {
                DmaCopy32(3, kf, &data->flags, 0x10);
                data->keyframeIndex = j;
                data->keyframeExtraData = (intptr_t)((u32 *)((u8 *)kfBase + data->keyframeCount * 16) + j * data->extraWordsPerKeyframe + 1);
                if (data->partSprite != NULL) {
                    SpriteRig_ApplyKeyframeSprite(data);
                }
                goto nextIter;
            } else if (kf->frame > frame) {
                if (j != 0) {
                    DmaCopy32(3, --kf, &data->flags, 0x10);
                    data->frame = frame;
                }
                break;
            }
        }

        if (!found) {
            u8 idx[2];
            s16 tmpScale[2];
            s32 startIdx = (u8)(j - 1);
            s16 prevAngle;
            PointS32 pos;
            PointS32 delta;
            u8 k;

            data->keyframeIndex = startIdx;
            data->keyframeExtraData = (intptr_t)((u32 *)((u8 *)kfBase + data->keyframeCount * 16) + startIdx * data->extraWordsPerKeyframe + 1);

            for (idx[0] = startIdx + 1; (idx[0] < data->keyframeCount) && ((s32)idx[0] < startIdx + 3); idx[0]++) {
                SpriteRigKeyframe *cur = (SpriteRigKeyframe *)((uintptr_t)data->keyframes + idx[0] * sizeof(SpriteRigKeyframe));
                SpriteRigKeyframe *prev = cur - 1;
                if (prev->pos.packed != cur->pos.packed) {
                    flags |= 2;
                }
                if (prev->scale.packed != cur->scale.packed) {
                    flags |= 4;
                }
                if (prev->rotation != cur->rotation) {
                    flags |= 1;
                }
            }

            if (flags != 0) {
                k = 0;
                if (flags & 4) {
                    data->qScaleY = 0;
                    data->qScaleX = 0;
                }
                if (flags & 2) {
                    pos.y = 0;
                    pos.x = 0;
                }
                if (flags & 1) {
                    data->rotation = 0;
                }

                idx[0] = startIdx;
                if ((u8)startIdx < data->keyframeCount) {
                    do {
                        s16 weight = Q(1);
                        u8 l = 0;
                        idx[1] = startIdx;
                        if ((u8)startIdx < data->keyframeCount) {
                            do {
                                if (idx[0] != idx[1]) {
                                    weight = (s16)((u32)((weight * (s16)Div(
                                        (data->frame - ((SpriteRigKeyframe *)data->keyframes)[idx[1]].frame) << 16,
                                        (((SpriteRigKeyframe *)data->keyframes)[idx[0]].frame - ((SpriteRigKeyframe *)data->keyframes)[idx[1]].frame) << 8)) << 8) >> 16);
                                }
                                l++;
                            } while ((l != 3) && (++idx[1] < data->keyframeCount));
                        }

                        if (flags & 1) {
                            s16 angle = ((SpriteRigKeyframe *)data->keyframes)[idx[0]].rotation & 0x3FF;
                            if (k != 0) {
                                const s16 *tbl = kTrigSineSamples;
                                s16 diff = (angle - prevAngle) & 0x3FF;
                                if (tbl[diff] >= 0) {
                                    angle = prevAngle + diff;
                                } else {
                                    angle = prevAngle - ((prevAngle - angle) & 0x3FF);
                                }
                            }
                            data->rotation += ((s32)((u16)angle * weight) << 8) >> 16;
                            prevAngle = (u16)angle;
                        }

                        if (flags & 4) {
                            tmpScale[0] = (weight * ((SpriteRigKeyframe *)data->keyframes)[idx[0]].scale.parts.x) >> 8;
                            tmpScale[1] = (weight * ((SpriteRigKeyframe *)data->keyframes)[idx[0]].scale.parts.y) >> 8;
                            data->qScaleX += tmpScale[0];
                            data->qScaleY += tmpScale[1];
                        }

                        if (flags & 2) {
                            SpriteRigKeyframe *kf2 = &((SpriteRigKeyframe *)data->keyframes)[idx[0]];
                            delta.x = (weight * (kf2->pos.parts.x << 8)) >> 8;
                            delta.y = (weight * (kf2->pos.parts.y << 8)) >> 8;
                            pos.x += delta.x;
                            pos.y += delta.y;
                        }

                        k++;
                    } while ((k != 3) && (++idx[0] < data->keyframeCount));
                }
            }

            if (flags & 2) {
                data->posX = pos.x >> 8;
                data->posY = pos.y >> 8;
            }

            if ((data->partSprite != NULL) && !(data->flags & 4) && !(mask & 1)) {
                if (data->partSprite->frameFlags & 0x18000) {
                    BgAnim_StepSprite(data->partSprite);
                } else {
                    SpriteAnim_Step(data->partSprite);
                }
            }
        }
    nextIter:;
    }

    return ret;
}

void SpriteRig_ApplyKeyframeSprite(SpriteRigNode *data)
{
    SpriteRigSpriteSlot *entry;
    SpriteInstance *s;
    u8 idx = ((u8 *)&data->flags)[3];

    if (idx == 0) {
        entry = (SpriteRigSpriteSlot *)data->defaultSpriteEntry;
    } else {
        u8 count = data->keyframeCount;
        entry = (SpriteRigSpriteSlot *)(((u8 *)data->keyframes + count * 16) + (count * data->extraWordsPerKeyframe + 1) * 4) + (idx - 1);
    }

    s = data->partSprite;
    if (s->animId != entry->animId || s->variant != entry->variant) {
        SpriteRigSpriteSlot *prev;
        u32 prevTiles;

        s->animId = entry->animId;
        data->partSprite->variant = entry->variant;
        prev = (SpriteRigSpriteSlot *)data->curSpriteEntry;
        prevTiles = prev->tiles;
        if (prevTiles & 0xF0000000) {
            SpriteInstance *s2 = data->partSprite;
            s2->frameFlags &= ~0x18000;
            s2->frameFlags |= ((prev->tiles >> 28) - 1) << 15;
        } else {
            if (prevTiles == 0) {
            }
            if (entry->tiles == 0) {
            } else {
            }
        }
        data->curSpriteEntry = (s32 *)entry;
    }
}

s32 SpriteRig_SeekSmooth(SpriteRigNode **nodes, u8 nodeCount, u32 mask, u16 frame)
{
    u8 flags = 0;
    s32 ret = 0;
    s16 i;

    for (i = 0; i < nodeCount; i++) {
        SpriteRigNode *data = nodes[i];
        SpriteRigKeyframe *kfBase;
        SpriteRigKeyframe *kf;
        u16 lastFrame;
        u8 j;
        s32 found = 0;

        if (data->childCount != 0) {
            SpriteRig_SeekSmooth(data->children, data->childCount, mask, frame);
        }

        kf = (SpriteRigKeyframe *)data->keyframes;
        data->frame = frame;
        lastFrame = kf[data->keyframeCount - 1].frame;
        kfBase = kf;
        if (frame > lastFrame) {
            frame = 0;
            data->keyframeIndex = 0;
        } else if (frame == lastFrame) {
            ret = -1;
        }

        j = 0;
        for (; j < data->keyframeCount; kf++, j++) {
            if (kf->frame == frame) {
                DmaCopy32(3, kf, &data->flags, 0x10);
                data->keyframeIndex = j;
                data->keyframeExtraData = (intptr_t)((u32 *)((u8 *)kfBase + data->keyframeCount * 16) + j * data->extraWordsPerKeyframe + 1);
                if (data->partSprite != NULL) {
                    SpriteRig_ApplyKeyframeSprite(data);
                }
                goto nextIter;
            } else if (kf->frame > frame) {
                if (j != 0) {
                    DmaCopy32(3, --kf, &data->flags, 0x10);
                    data->frame = frame;
                }
                break;
            }
        }

        if (!found) {
            u8 idx[2];
            s16 tmpScale[2];
            s32 startIdx = (u8)(j - 1);
            s16 prevAngle;
            PointS32 pos;
            PointS32 delta;
            u8 k;

            data->keyframeIndex = startIdx;
            data->keyframeExtraData = (intptr_t)((u32 *)((u8 *)kfBase + data->keyframeCount * 16) + startIdx * data->extraWordsPerKeyframe + 1);

            for (idx[0] = startIdx + 1; (idx[0] < data->keyframeCount) && ((s32)idx[0] < startIdx + 3); idx[0]++) {
                SpriteRigKeyframe *cur = (SpriteRigKeyframe *)((uintptr_t)data->keyframes + idx[0] * sizeof(SpriteRigKeyframe));
                SpriteRigKeyframe *prev = cur - 1;
                if (prev->pos.packed != cur->pos.packed) {
                    flags |= 2;
                }
                if (prev->scale.packed != cur->scale.packed) {
                    flags |= 4;
                }
                if (prev->rotation != cur->rotation) {
                    flags |= 1;
                }
            }

            if (flags != 0) {
                k = 0;
                if (flags & 4) {
                    data->qScaleY = 0;
                    data->qScaleX = 0;
                }
                if (flags & 2) {
                    pos.y = 0;
                    pos.x = 0;
                }
                if (flags & 1) {
                    data->rotation = 0;
                }

                idx[0] = startIdx;
                if ((u8)startIdx < data->keyframeCount) {
                    do {
                        s16 weight = Q(1);
                        u8 l = 0;
                        idx[1] = startIdx;
                        if ((u8)startIdx < data->keyframeCount) {
                            do {
                                if (idx[0] != idx[1]) {
                                    weight = (s16)((u32)((weight * (s16)Div(
                                        (data->frame - ((SpriteRigKeyframe *)data->keyframes)[idx[1]].frame) << 16,
                                        (((SpriteRigKeyframe *)data->keyframes)[idx[0]].frame - ((SpriteRigKeyframe *)data->keyframes)[idx[1]].frame) << 8)) << 8) >> 16);
                                }
                                l++;
                            } while ((l != 3) && (++idx[1] < data->keyframeCount));
                        }

                        if (flags & 1) {
                            s16 angle = ((SpriteRigKeyframe *)data->keyframes)[idx[0]].rotation & 0x3FF;
                            if (k != 0) {
                                const s16 *tbl = kTrigSineSamples;
                                s16 diff = (angle - prevAngle) & 0x3FF;
                                if (tbl[diff] >= 0) {
                                    angle = prevAngle + diff;
                                } else {
                                    angle = prevAngle - ((prevAngle - angle) & 0x3FF);
                                }
                            }
                            data->rotation += ((s32)(angle * weight) << 8) >> 16;
                            prevAngle = (u16)angle;
                        }

                        if (flags & 4) {
                            tmpScale[0] = (weight * ((SpriteRigKeyframe *)data->keyframes)[idx[0]].scale.parts.x) >> 8;
                            tmpScale[1] = (weight * ((SpriteRigKeyframe *)data->keyframes)[idx[0]].scale.parts.y) >> 8;
                            data->qScaleX += tmpScale[0];
                            data->qScaleY += tmpScale[1];
                        }

                        if (flags & 2) {
                            SpriteRigKeyframe *kf2 = &((SpriteRigKeyframe *)data->keyframes)[idx[0]];
                            delta.x = (weight * (kf2->pos.parts.x << 8)) >> 8;
                            delta.y = (weight * (kf2->pos.parts.y << 8)) >> 8;
                            pos.x += delta.x;
                            pos.y += delta.y;
                        }

                        k++;
                    } while ((k != 3) && (++idx[0] < data->keyframeCount));
                }
            }

            if (flags & 2) {
                data->posX = pos.x >> 8;
                data->posY = pos.y >> 8;
            }

            if (data->partSprite != NULL) {
                SpriteRig_ApplyKeyframeSprite(data);
                if ((data->partSprite != NULL) && !((data->flags | mask) & 4) && !(mask & 1)) {
                    Sprite_SeekAnimation(data->partSprite, frame);
                }
            }
        }
    nextIter:;
    }

    return ret;
}

s32 SpriteRig_AdvanceLinear(SpriteRigNode **nodes, u8 nodeCount, u32 mask)
{
    u8 flags = 0;
    s32 ret = 0;
    s16 i;
    s32 found = 0;

    for (i = 0; i < nodeCount; i++) {
        SpriteRigNode *data = nodes[i];
        SpriteRigKeyframe *kf;
        u16 frame;
        u16 lastFrame;
        u8 j;

        SpriteRig_AdvanceLinear(data->children, i, mask);

        kf = (SpriteRigKeyframe *)data->keyframes;
        frame = ++data->frame;
        lastFrame = kf[data->keyframeCount - 1].frame;
        if (frame > lastFrame) {
            frame = 0;
            data->keyframeIndex = 0;
        } else if (frame == lastFrame) {
            ret = -1;
        }

        kf += data->keyframeIndex;
        j = data->keyframeIndex;
        for (; j < data->keyframeCount; kf++, j++) {
            if (kf->frame == frame) {
                DmaCopy32(3, kf, &data->flags, 0x10);
                data->keyframeIndex = j;
                data->keyframeExtraData = (intptr_t)((u32 *)((u8 *)data->keyframes + data->keyframeCount * 16) + j * data->extraWordsPerKeyframe + 1);
                if (data->partSprite != NULL) {
                    SpriteRig_ApplyKeyframeSprite(data);
                }
                goto nextIter;
            } else if (kf->frame > frame) {
                if (j != 0) {
                    DmaCopy32(3, --kf, &data->flags, 0x10);
                    data->frame = frame;
                }
                break;
            }
        }

        if (!found) {
            u8 prevIdx = j - 1;
            SpriteRigKeyframe *base;
            SpriteRigKeyframe *cur;
            SpriteRigKeyframe *prev;

            data->keyframeIndex = prevIdx;
            data->keyframeExtraData = (intptr_t)((u32 *)((u8 *)data->keyframes + data->keyframeCount * 16) + prevIdx * data->extraWordsPerKeyframe + 1);
            base = (SpriteRigKeyframe *)data->keyframes;

            cur = (SpriteRigKeyframe *)((j * sizeof(SpriteRigKeyframe)) + (uintptr_t)base);
            prev = cur - 1;
            if (prev->pos.packed != cur->pos.packed) {
                flags |= 2;
            }
            if (prev->scale.packed != cur->scale.packed) {
                flags |= 4;
            }
            if (prev->rotation != cur->rotation) {
                flags |= 1;
            }

            if (flags != 0) {
                u16 t = Div((data->frame - ((SpriteRigKeyframe *)((prevIdx * sizeof(SpriteRigKeyframe)) + (uintptr_t)base))->frame) << 16,
                            (((SpriteRigKeyframe *)((prevIdx * sizeof(SpriteRigKeyframe)) + (uintptr_t)base))[1].frame - ((SpriteRigKeyframe *)((prevIdx * sizeof(SpriteRigKeyframe)) + (uintptr_t)base))->frame) << 8);

                if (flags & 4) {
                    SpriteRigKeyframe *p0 = (SpriteRigKeyframe *)((prevIdx * sizeof(SpriteRigKeyframe)) + (uintptr_t)data->keyframes);
                    SpriteRigKeyframe *p1 = p0 + 1;
                    data->qScaleX = (((p1->scale.parts.x - p0->scale.parts.x) * t) >> 8) + (u16)p0->scale.parts.x;
                    data->qScaleY = (((p1->scale.parts.y - p0->scale.parts.y) * t) >> 8) + (u16)p0->scale.parts.y;
                }
                if (flags & 2) {
                    SpriteRigKeyframe *p0 = (SpriteRigKeyframe *)((prevIdx * sizeof(SpriteRigKeyframe)) + (uintptr_t)data->keyframes);
                    SpriteRigKeyframe *p1 = p0 + 1;
                    data->posX = (((p1->pos.parts.x - p0->pos.parts.x) * t) >> 8) + (u16)p0->pos.parts.x;
                    data->posY = (((p1->pos.parts.y - p0->pos.parts.y) * t) >> 8) + (u16)p0->pos.parts.y;
                }
                if (flags & 1) {
                    SpriteRigKeyframe *p0 = (SpriteRigKeyframe *)((prevIdx * sizeof(SpriteRigKeyframe)) + (uintptr_t)data->keyframes);
                    u16 a0 = p0->rotation & 0x3FF;
                    u16 a1 = p0[1].rotation & 0x3FF;
                    u16 target;
                    if (kTrigSineSamples[(a1 - a0) & 0x3FF] >= 0) {
                        target = a0 + ((a1 - a0) & 0x3FF);
                    } else {
                        target = a0 - ((a0 - a1) & 0x3FF);
                    }
                    data->rotation = (a0 + ((((s16)target - (s16)a0) * t) >> 8)) & 0x3FF;
                }
            }

            if ((data->partSprite != NULL) && !((data->flags | mask) & 4) && !(mask & 1)) {
                if (data->partSprite->frameFlags & 0x18000) {
                    BgAnim_StepSprite(data->partSprite);
                } else {
                    SpriteAnim_Step(data->partSprite);
                }
            }
        }
    nextIter:;
    }

    return ret;
}

void SpriteRig_DrawTransformed(SpriteRigNode **nodes, u8 nodeCount, PointS32 *screenPos, s16 *scale, s16 rotation)
{
    s16 localScale[2];
    SpriteAffineParams transform;
    s16 localRot;
    PointS32 localPos;
    s16 i;

    for (i = nodeCount - 1; i >= 0; i--) {
        SpriteRigNode *data = nodes[i];
        SpriteInstance *s;
        u8 j;

        DmaCopy32(3, &data->qScaleX, localScale, 4);

        if (rotation != 0) {
            localPos.x = ((COS(rotation) * data->posX) >> 6) - ((SIN(rotation) * data->posY) >> 6);
            localPos.y = ((SIN(rotation) * data->posX) >> 6) + ((COS(rotation) * data->posY) >> 6);
        } else {
            localPos.x = Q(data->posX);
            localPos.y = Q(data->posY);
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
            s32 t = rotation + data->rotation;
            u16 t2 = t & 0x3FF;
            *(u16 *)&localRot = t2;
            {
                s32 v = localRot;
                data->worldRotation = v;
            }
            if (data->childCount != 0) {
                SpriteRig_DrawTransformed(data->children, data->childCount, &localPos, localScale, t2);
            }
        }

        s = data->partSprite;
        if ((s != NULL) && !(data->flags & 4) && (!(*(const u32 *)data->restKeyframe & 4) || !(s->frameFlags & FRAME_BIT_MASK_ANIM_OVER))) {
            const u32 *restFlags = (const u32 *)data->restKeyframe;
            u32 flags = s->frameFlags & ~FRAME_BIT_MASK_PRIORITY;
            s->frameFlags = flags;
            s->frameFlags = flags | ((((data->flags & 0xC00000) >> 22) + ((*restFlags & 0xC00000) >> 22)) << 12);
            s->oamOrderBits = ((((data->flags & 0x3FE000) >> 13) + ((*restFlags & 0x3FE000) >> 13)) << 6);

            if ((*(const u32 *)data->restKeyframe & 8)
                && ((localRot != 0) || (scale[0] != Q(1)) || (scale[1] != Q(1))
                    || ((FRAME_BIT_GET(data->partSprite, BG_ID) > 1) && (gDisplayControl & 3)))) {
                SpriteInstance *s2 = data->partSprite;
                u32 ff = s2->frameFlags & ~FRAME_BIT_MASK_ROT_SCALE;
                s2->frameFlags = ff;
                s2->frameFlags = ff | (FRAME_BIT_MASK_ROT_SCALE_ENABLE | gAffineSlotNext);

                if ((localRot != 0) || (localScale[0] != Q(1)) || (localScale[1] != localScale[0])) {
                    gAffineSlotNext++;
                }

                transform.rotation = localRot;
                if ((localScale[0] > (s16)Q(1)) || (localScale[1] > (s16)Q(1))) {
                    data->partSprite->frameFlags |= FRAME_BIT_MASK_ROT_SCALE_DOUBLE_SIZE;
                } else {
                    data->partSprite->frameFlags &= ~FRAME_BIT_MASK_ROT_SCALE_DOUBLE_SIZE;
                }

                transform.qScaleX = localScale[0];
                transform.qScaleY = localScale[1];
                transform.x = I(localPos.x);
                transform.y = I(localPos.y);

                if (((SpriteRigSpriteSlot *)data->curSpriteEntry)->tiles & 0xF0000000) {
                    SpriteInstance *spr = data->partSprite;
                    BgLayer_TransformSprite(spr, &transform, &gBgAffineParams[(spr->frameFlags >> 15) - 2]);
                } else {
                    SpriteXform_Apply(data->partSprite, &transform);
                }
            } else {
                SpriteInstance *s2;
                data->partSprite->x = I(localPos.x);
                data->partSprite->y = I(localPos.y);
                s2 = data->partSprite;
                s2->frameFlags &= ~FRAME_BIT_MASK_ROT_SCALE_ENABLE;
                if (data->flags & 1) {
                    s2->frameFlags |= FRAME_BIT_MASK_X_FLIP;
                }
                if (data->flags & 2) {
                    data->partSprite->frameFlags |= FRAME_BIT_MASK_Y_FLIP;
                }
            }

            if (data->partSprite->frameFlags & FRAME_BIT_MASK_BG_ID) {
                BgLayer_QueueSprite(data->partSprite);
            } else {
                SpriteDraw_Emit(data->partSprite);
            }
        }
    }
}

void SpriteRig_DrawTranslated(SpriteRigNode **nodes, u8 nodeCount, PointS32 *screenPos)
{
    PointS32 pos;
    s16 i;

    for (i = nodeCount - 1; i >= 0; i--) {
        SpriteRigNode *data = nodes[i];
        SpriteInstance *s;
        pos.x = screenPos->x + Q(data->posX);
        pos.y = screenPos->y + Q(data->posY);

        s = data->partSprite;
        if ((s != NULL) && !(data->flags & 4) && (!(*(u32 *)data->restKeyframe & 4) || !(s->frameFlags & FRAME_BIT_MASK_ANIM_OVER))) {
            SpriteInstance *s2;

            s->x = I(pos.x);
            data->partSprite->y = I(pos.y);

            s2 = data->partSprite;
            s2->frameFlags &= ~FRAME_BIT_MASK_ROT_SCALE_ENABLE;
            s2->frameFlags &= ~FRAME_BIT_MASK_PRIORITY;
            s2->frameFlags |= ((((data->flags & 0xC00000) >> 22) + ((*(const u32 *)data->restKeyframe & 0xC00000) >> 22)) << 12);
            s2->oamOrderBits = ((((data->flags & 0x3FE000) >> 13) + ((*(const u32 *)data->restKeyframe & 0x3FE000) >> 13)) << 6);

            if (data->flags & 1) {
                data->partSprite->frameFlags |= FRAME_BIT_MASK_X_FLIP;
            }
            if (data->flags & 2) {
                data->partSprite->frameFlags |= FRAME_BIT_MASK_Y_FLIP;
            }
            s2 = data->partSprite;

            if (s2->frameFlags & FRAME_BIT_MASK_BG_ID) {
                BgLayer_QueueSprite(s2);
            } else {
                SpriteDraw_Emit(s2);
            }
        }

        if (data->childCount != 0) {
            SpriteRig_DrawTranslated(data->children, data->childCount, &pos);
        }
    }
}
