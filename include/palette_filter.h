#ifndef INC_PALETTE_FILTER_H
#define INC_PALETTE_FILTER_H

#include "global.h"
#include "color.h"

// TODO: Better name
typedef struct {
    s8 redAdjust;
    s8 greenAdjust;
    s8 blueAdjust;
} PaletteFilterChannelAdjust;

// TODO: Better name
typedef struct {
    float redExponent;
    float greenExponent;
    float blueExponent;
} PaletteFilterChannelGamma;

typedef struct {
    u16 animId;
    u8 variant;
    u8 tileCount;
    u32 tiles;
    u8 restKeyframeData[0xC];
    s32 spritelessChildCount;
    s32 childCount;
} SpriteRigNodeDef;

typedef struct {
    /* 0x00 */ u16 animId;
    /* 0x02 */ u8 variant;
    /* 0x03 */ u8 tileCount;
    /* 0x04 */ u32 tiles;
} SpriteRigSpriteSlot;

typedef struct {
    /* 0x00 */ u32 flags;
    /* 0x04 */ u16 frame;
    /* 0x06 */ s16 rotation;
    /* 0x08 */ union {
        u32 packed;
        struct {
            s16 x;
            s16 y;
        } parts;
    } pos;
    /* 0x0C */ union {
        u32 packed;
        struct {
            s16 x;
            s16 y;
        } parts;
    } scale;
} SpriteRigKeyframe;

typedef struct SpriteRigNode {
    u8 keyframeCount;
    u8 keyframeIndex;
    u8 childCount;
    u8 extraWordsPerKeyframe;
    u32 flags;
    u16 frame;
    u16 rotation;
    s16 posX;
    s16 posY;
    s16 qScaleX;
    s16 qScaleY;
    SpriteInstance *partSprite;
    const SpriteRigNodeDef *restKeyframe;
    s32 *keyframes;
    s32 *curSpriteEntry;
    s32 *defaultSpriteEntry;
    intptr_t keyframeExtraData;
    u16 worldRotation;
    struct SpriteRigNode *children[0]; // array size either unk14 or unk18; allocated in SpriteRig_CreateNode
} SpriteRigNode;

typedef struct {
    SpriteInstance s;
} SpriteRigSprite;

// Copy colors (srcPalette -> gBgPaletteShadow) and mask them using gColorChannelMap
void PaletteFilter_UploadBgThroughMap(const ColorBits *srcPalette, u8 destBgPaletteOffset, u16 numColors);

void *SpriteRig_CreateNode(const SpriteRigNodeDef **defCursor, u8 hitboxCount);
void SpriteRig_BindAnimation(SpriteRigNode **nodes, u8 nodeCount, s32 **trackCursor);
s32 SpriteRig_AdvanceSmooth(SpriteRigNode **nodes, u8 nodeCount, u32 mask);
void SpriteRig_ApplyKeyframeSprite(SpriteRigNode *arg0);
s32 SpriteRig_SeekSmooth(SpriteRigNode **nodes, u8 nodeCount, u32 mask, u16 frame);
s32 SpriteRig_AdvanceLinear(SpriteRigNode **nodes, u8 nodeCount, u32 mask);
void SpriteRig_DrawTransformed(SpriteRigNode **nodes, u8 nodeCount, PointS32 *screenPos, s16 *scale, s16 rotation);
void SpriteRig_DrawTranslated(SpriteRigNode **nodes, u8 nodeCount, PointS32 *screenPos);
void SpriteRig_FreeNodes(SpriteRigNode **param0, u8 param1);
void SpriteRig_UpdateSprites(SpriteRigNode **nodes, u8 nodeCount);
#endif // INC_PALETTE_FILTER_H
