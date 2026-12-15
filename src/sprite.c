#include <string.h> // memcpy
#include "global.h"
#include "core.h"
#include "flags.h"
#include "sprite.h"
#include "trig.h"
#include "code_z_1.h"
#include "lib/m4a/m4a.h"
#include "data/sprite_data.h"
#include "animation_commands.h"
#include "constants/anim_commands.h"
#include "constants/move_states.h"
#include "platform/shared/mod_characters.h"
#include "platform/shared/mod_loader.h"
#include "platform/shared/mod_sprites.h"
#include "platform/shared/color_store.h"
#include "platform/shared/picture_store.h"
#include "platform/shared/sprite_store.h"
#include "platform/shared/box_view.h"

extern const AnimationCommandFunc animCmdTable[];

#define ReadInstruction(script, cursor) ((void *)(script) + (cursor * sizeof(s32)))

static AnimCmdResult animCmd_Unused(void *cursor, Sprite *s);
static AnimCmdResult animCmd_Colors(void *cursor, Sprite *s);
static AnimCmdResult animCmd_Look(void *cursor, Sprite *s);
static AnimCmdResult animCmd_JumpBack(void *cursor, Sprite *s);
static AnimCmdResult animCmd_End(void *cursor, Sprite *s);
static AnimCmdResult animCmd_PlaySoundEffect(void *cursor, Sprite *s);
static AnimCmdResult animCmd_AddHitbox(void *cursor, Sprite *s);
static AnimCmdResult animCmd_TranslateSprite(void *cursor, Sprite *s);
static AnimCmdResult animCmd_8(void *cursor, Sprite *s);
static AnimCmdResult animCmd_SetIdAndVariant(void *cursor, Sprite *s);
static AnimCmdResult animCmd_10(void *cursor, Sprite *s);
static AnimCmdResult animCmd_SetSpritePriority(void *cursor, Sprite *s);
static AnimCmdResult animCmd_SetOamOrder(void *cursor, Sprite *s);

static const u8 unkFractions[8] = {
    /* 0x00 */ I(Q(0.5 * 2)),
    /* 0x01 */ I(Q(0.0 * 2)),
    /* 0x02 */ I(Q(1.0 * 2)),
    /* 0x03 */ I(Q(1.5 * 2)),
    /* 0x04 */ I(Q(3.0 * 2)),
    /* 0x05 */ I(Q(3.5 * 2)),
    /* 0x06 */ I(Q(2.5 * 2)),
    /* 0x07 */ I(Q(2.0 * 2)),
};

// TODO: Make static
const AnimationCommandFunc animCmdTable[] = {
    // SA3: 0x082B52BC
    animCmd_Unused,          animCmd_Colors, animCmd_JumpBack,        animCmd_End, animCmd_PlaySoundEffect,   animCmd_AddHitbox,
    animCmd_TranslateSprite, animCmd_8,      animCmd_SetIdAndVariant, animCmd_10,  animCmd_SetSpritePriority, animCmd_SetOamOrder,
    animCmd_Look,
};

const u8 gOamShapesSizes[12][2] = {
    // Square
    { 8, 8 },
    { 16, 16 },
    { 32, 32 },
    { 64, 64 },

    // Horizontal
    { 16, 8 },
    { 32, 8 },
    { 32, 16 },
    { 64, 32 },

    // Vertical
    { 8, 16 },
    { 8, 32 },
    { 16, 32 },
    { 32, 64 },
};

// This function gets called as long as an enemy is on-screen.
// Potentially something to do with collision/distance?
//
// Vector-to-rotation(0-1023) ?
s32 sa2__sub_8004418(s16 x, s16 y)
{
    s16 fraction;
    s32 result;
    u8 index = 0;
    u8 array[8];
    memcpy(array, unkFractions, sizeof(array));

    if ((x | y) == 0) {
        result = -1;
    } else {
        if (x <= 0) {
            x = -x;
            index = 4;
        }
        if (y <= 0) {
            y = -y;
            index += 2;
        }
        if (x >= y) {
            // fraction = y*0.5 / x
            y *= Q(0.5);

            if (x == 0) {
                fraction = y;
            } else {
                fraction = y / x;
            }
        } else {
            index += 1;

            x *= Q(0.5);

            if (y == 0) {
                fraction = x;
            } else {
                fraction = x / y;
            }
        }

        if (array[index] & 0x01) {
            fraction = Q(0.5) - fraction;
        }

        {
            s32 val = array[index] * Q(0.5);
            fraction += val;
            result = ((u32)(fraction << 22) >> 22);
        }
    }

    return result;
}

void numToASCII(u8 digits[5], u16 number)
{
    u8 i;

    for (i = 0; i < 4; number <<= 4, i++) {
        u16 value = ((number & 0xF000) >> 12);
        if (value > 9) {
            digits[i] = value + 87;
        } else {
            digits[i] = value + '0';
        }
    }

    digits[i] = 0;
}

// This function takes a 16bit decimal number
// and returns a 32bit number which, viewed as hex,
// will contain the input number's digits in the lower 5 nibbles.
// Base10DigitsToHexNibbles(12345) -> 0x00012345
u32 Base10DigitsToHexNibbles(u16 num)
{
    u8 i;
    u16 result;
    u8 lowDigit;
    u16 remainder = num;

    result = 0;
    for (i = 0; i < 4; i++) {
        s32 divisor = Div(remainder, 10);
        lowDigit = remainder - (divisor * 10);
        remainder = divisor;

        result |= lowDigit << (i * 4);
    }

    return result;
}

/* A variant starting (or going round to its start) on a sprite drawn in one of a screen's colour
 * rows: its colours go into the rows the game's palette steps wrote, unless the sprite keeps the
 * row's colours (flag 18). */
static void WriteVariantRows(Sprite *s)
{
    u8 rows[16];
    u16 lists[16];
    int n;
    if (s->colors == COLORS_NONE || (s->frameFlags & SPRITE_FLAG_MASK_18)) {
        return;
    }
    n = SpriteStore_RowWrites(GET_SPRITE_ANIM(s), s->variant, rows, lists, 16);
    for (int i = 0; i < n; i++) {
        Colors_WriteIntoRow(Colors_RowPast(s->colors, rows[i]), lists[i]);
    }
}

AnimCmdResult UpdateSpriteAnimation(Sprite *s)
{
    /* flag 19: the sprite keeps the picture it shows (the game's "don't load new tiles"; the water
     * surface shows its first picture all along). A sprite starting an animation still gets its first. */
    bool32 keepPicture = (s->frameFlags & SPRITE_FLAG_MASK_19) && s->frameNum != (u32)-1 && !SpriteShouldUpdate(s);
    SPRITE_INIT_ANIM_IF_CHANGED(s);

    if (s->frameFlags & SPRITE_FLAG_MASK_ANIM_OVER)
        return ACMD_RESULT__ENDED;

    if (s->qAnimDelay > 0)
        s->qAnimDelay -= s->animSpeed * 16;
    else {
        /* Call all commands for the new frame */
        AnimCmdResult ret;
        const ACmd *cmd;
        const ACmd *script;
        const ACmd **variants;

        // Handle all the "regular" Animation commands with an ID < 0
        variants = gRefSpriteTables->animations[GET_SPRITE_ANIM(s)];
        script = variants[s->variant];
        bool32 fromStart = (s->animCursor == 0);
        cmd = ReadInstruction(script, s->animCursor);
        while (cmd->id < 0) {
            // TODO: make this const void*
            ret = animCmdTable[~cmd->id]((void *)cmd, s);
            fromStart |= (s->animCursor == 0);
            if (ret != ACMD_RESULT__RUNNING) {
                const ACmd *newScript;
                if (ret != ACMD_RESULT__ANIM_CHANGED) {
                    return ret;
                }

                // animation has changed
                variants = gRefSpriteTables->animations[GET_SPRITE_ANIM(s)];
                newScript = variants[s->variant];

                // reset cursor
                s->animCursor = 0;

                // load the new script
                script = newScript;
            }
            cmd = ReadInstruction(script, s->animCursor);
        }

        // Display the image 'index' for 'delay' frames
        s->qAnimDelay += Q_8_8(((ACmd_ShowFrame *)cmd)->delay);
        s->qAnimDelay -= s->animSpeed * 0x10;
        if (!keepPicture) {
            s->frameNum = cmd->show.index;
        }
        s->frameFlags |= SPRITE_FLAG_MASK_26;
        if (fromStart) {
            WriteVariantRows(s);
        }

        s->animCursor += 2;
    }
    return ACMD_RESULT__RUNNING;
}

AnimCmdResult sub_80BF540(Sprite *s, u16 param1)
{
    s32 r6 = param1;
    s32 delay = 0;
    s32 r9 = 0;

    s->prevVariant = s->variant;
    s->prevAnim = s->anim;
    s->animCursor = 0;
    s->qAnimDelay = 0;
    SPRITE_FLAG_CLEAR(s, ANIM_OVER);

    {
        const ACmd **variants = gRefSpriteTables->animations[s->anim];
        const ACmd *script;
        const ACmd *cursor;
        script = variants[s->variant];

        {
            s32 ret;

            while (r6 >= 0) {
                const ACmd *cmd = ReadInstruction(script, s->animCursor);

                while (cmd->id < 0) {
                    const AnimationCommandFunc *animCmds = &animCmdTable[0];

                    if (cmd->id == ANIM_CMD__JUMP_BACK) {
                        r9 = delay;
                    }

                    ret = animCmds[~cmd->id]((void *)cmd, s);
                    if (ret != ACMD_RESULT__RUNNING) {
                        const ACmd *newScript;

                        if (ret != ACMD_RESULT__ANIM_CHANGED) {
                            return ret;
                        }

                        // animation has changed
                        variants = gRefSpriteTables->animations[s->anim];
                        newScript = variants[s->variant];

                        // reset cursor
                        s->animCursor = 0;

                        // load the new script
                        script = newScript;
                    }
                    cmd = ReadInstruction(script, s->animCursor);
                }

                s->qAnimDelay = Q_8_8(((ACmd_ShowFrame *)cmd)->delay);
                r6 -= (((ACmd_ShowFrame *)cmd)->delay);
                s->qAnimDelay = -Q(r6);

                if ((r9 != 0) && (r6 > 0)) {
                    r6 = Mod(r6, r9);
                } else {
                    delay += cmd->show.delay;
                }

                s->frameNum = cmd->show.index;
                s->frameFlags |= SPRITE_FLAG_MASK_26;
                s->animCursor += 2;
            }
        }
    }

    return ACMD_RESULT__RUNNING;
}

// (-1): the game's "load tiles" step; animations no longer have it (a picture is drawn whole)
static AnimCmdResult animCmd_Unused(void *cursor, Sprite *s)
{
    s->animCursor += 1;
    return ACMD_RESULT__RUNNING;
}

// (-2): the colour list the following pictures are drawn with (COLORS_NONE: their own colours)
static AnimCmdResult animCmd_Colors(void *cursor, Sprite *s)
{
    ACmd_Colors *cmd = (ACmd_Colors *)cursor;
    s->animCursor += AnimCommandSizeInWords(*cmd);
    s->animColors = (u16)cmd->list;
    return ACMD_RESULT__RUNNING;
}

// (-13): a look for the following pictures
static AnimCmdResult animCmd_Look(void *cursor, Sprite *s)
{
    ACmd_Look *cmd = (ACmd_Look *)cursor;
    s->animCursor += AnimCommandSizeInWords(*cmd);
    s->look = (u16)cmd->look;
    return ACMD_RESULT__RUNNING;
}

// (-6): sets box `index` (0 the hurtbox, 1 the attack box, 2..15 the numbered ones; 16-bit edges);
// a box with no width and no height is "none"
static AnimCmdResult animCmd_AddHitbox(void *cursor, Sprite *s)
{
    ACmd_Hitbox *cmd = (ACmd_Hitbox *)cursor;
    s32 hitboxId = cmd->hitbox.index % 16u;
    s->animCursor += AnimCommandSizeInWords(ACmd_Hitbox);

    DmaCopy32(3, &cmd->hitbox, &s->hitboxes[hitboxId].index, sizeof(Hitbox));
    SpriteStore_BoxWritten(s, hitboxId);
    if ((cmd->hitbox.b.left == cmd->hitbox.b.right) && (cmd->hitbox.b.top == cmd->hitbox.b.bottom)) {
        s->hitboxes[hitboxId].index = -1;
    } else {
        Rect16 *b = &s->hitboxes[hitboxId].b;
        if (s->frameFlags & SPRITE_FLAG_MASK_Y_FLIP) {
            s16 top = b->top;
            b->top = (s16)-b->bottom;
            b->bottom = (s16)-top;
        }

        if (s->frameFlags & SPRITE_FLAG_MASK_X_FLIP) {
            s16 left = b->left;
            b->left = (s16)-b->right;
            b->right = (s16)-left;
        }
    }

    return 1;
}

#define InvScale(qScale) (s16) Q_DIV(Q(1), (qScale))

void OAMWriteAffineTransformationMatrix(u16 angle, s16 qScaleX, s16 qScaleY, u16 affineIndex)
{
    u16 *affine = &gOamBuffer[affineIndex * OAM_DATA_COUNT_AFFINE].all.affineParam;

    affine[0 * OAM_DATA_COUNT_AFFINE] = Q_MUL(Q_2_14_TO_Q_24_8(+COS(angle)), InvScale(qScaleX));
    affine[1 * OAM_DATA_COUNT_AFFINE] = Q_MUL(Q_2_14_TO_Q_24_8(+SIN(angle)), InvScale(qScaleX));
    affine[2 * OAM_DATA_COUNT_AFFINE] = Q_MUL(Q_2_14_TO_Q_24_8(-SIN(angle)), InvScale(qScaleY));
    affine[3 * OAM_DATA_COUNT_AFFINE] = Q_MUL(Q_2_14_TO_Q_24_8(+COS(angle)), InvScale(qScaleY));
}

// Using strictly the parameters of a SpriteTransform, compute the screen position for a Sprite by applying this affine transformation:
// rotate the sprite around its reference point at transform->(x,y) by transform->rotation (clockwise when angle is positive), then apply
// scaling.
// Also write OAM affine parameters for this transformation.
// NOTE: this function can only work for a Sprite the size of an hardware sprite with a single subframe, with its OamDataShort's x and y
// both at zero.
void TransformSprite(Sprite *s, SpriteTransform *transform)
{
    u16 *affine;
    const SpriteFrame *dimensions;
    s16 offsetX, offsetY;
    u32 width, height;
    s32 qOffsetX, qOffsetY;

    // These local variables below are volatile, which is necessary for matching, but useless semantically.

    // A matrix to compute the rotated-then-scaled offset from the sprite's center to the reference point on screen.
    // It is the inverse of the affine OAM matrix in pa,pb,pc,pd (or P⁻¹ from the coronac link below)
    vs16 rotScaleOffsetMat00;
    vs16 rotScaleOffsetMat01;
    vs16 rotScaleOffsetMat10;
    vs16 rotScaleOffsetMat11;
    vs16 qDirX;
    vs16 qDirY;
    vs16 qScaleX;
    vs16 qScaleY;
    vs32 posX;
    vs32 posY;
    vs16 rotScaleRefPointMat00;
    vs16 rotScaleRefPointMat01;
    vs16 rotScaleRefPointMat10;
    vs16 rotScaleRefPointMat11;
    vu16 affineIndex;

    if (s->frameNum == -1) {
        return;
    }

    dimensions = SpriteGetFrame(s);
    if (dimensions == NULL) {
        return;
    }

    affineIndex = s->frameFlags & SPRITE_FLAG_MASK_ROT_SCALE;
    affine = &gOamBuffer[affineIndex * OAM_DATA_COUNT_AFFINE].all.affineParam;

    qDirX = COS_24_8(CLAMP_SIN_PERIOD(transform->rotation));
    qDirY = SIN_24_8(CLAMP_SIN_PERIOD(transform->rotation));

    qScaleX = transform->qScaleX;
    qScaleY = transform->qScaleY;

    affine[0 * OAM_DATA_COUNT_AFFINE] = Q_MUL(+qDirX, InvScale(qScaleX)); // pa
    affine[1 * OAM_DATA_COUNT_AFFINE] = Q_MUL(+qDirY, InvScale(qScaleX)); // pb
    affine[2 * OAM_DATA_COUNT_AFFINE] = Q_MUL(-qDirY, InvScale(qScaleY)); // pc
    affine[3 * OAM_DATA_COUNT_AFFINE] = Q_MUL(+qDirX, InvScale(qScaleY)); // pd

    if (transform->qScaleX < 0) {
        qScaleX = -transform->qScaleX;
    }
    if (transform->qScaleY < 0) {
        qScaleY = -transform->qScaleY;
    }

    rotScaleOffsetMat00 = Q_MUL(+qDirX, qScaleX);
    rotScaleOffsetMat01 = Q_MUL(-qDirY, qScaleX);
    rotScaleOffsetMat10 = Q_MUL(+qDirY, qScaleY);
    rotScaleOffsetMat11 = Q_MUL(+qDirX, qScaleY);

    rotScaleRefPointMat00 = Q(1);
    rotScaleRefPointMat01 = Q(0);
    rotScaleRefPointMat10 = Q(0);
    rotScaleRefPointMat11 = Q(1);

    posX = transform->x; // Implicitly: rotScaleRefPointMat00 * transform->x + rotScaleRefPointMat01 * transform->y + 0
    posY = transform->y;

    if (transform->qScaleX > 0) {
        offsetX = dimensions->originX;
        width = dimensions->width;
    } else {
        s32 w = dimensions->width;
        offsetX = w - dimensions->originX;
        width = w;
    }

    if (transform->qScaleY > 0) {
        offsetY = dimensions->originY;
        height = dimensions->height;
    } else {
        s32 h = dimensions->height;
        offsetY = h - dimensions->originY;
        height = h;
    }

    // Compute the offset from the sprite's top-left point to the reference point (or anchor), on screen.
    // Full rundown at [https://www.coranac.com/tonc/text/affobj.htm#sec-combo]: we apply most of formula (11.3) here
    // (the reference point q₀ is already written to posX/posY above, and -m*s, when m is equal to 1, is handled in DisplaySprite (when
    // the double size flag is enabled).
    qOffsetX = rotScaleOffsetMat00 * (offsetX - (width / 2)) + rotScaleOffsetMat01 * (offsetY - (height / 2)) + Q(width / 2);
    posX -= I(qOffsetX);

    qOffsetY = rotScaleOffsetMat10 * (offsetX - (width / 2)) + rotScaleOffsetMat11 * (offsetY - (height / 2)) + Q(height / 2);
    posY -= I(qOffsetY);

    s->x = posX;
    s->y = posY;
}

// A variant of TransformSprite that also makes use of global parameters (these cause the sprite to also be rotated around a point on
// screen, then scaled).
void UnusedTransform(Sprite *s, SpriteTransform *transform)
{
    const SpriteFrame *dimensions;
    u16 *affine;
    s32 qOffsetX, qOffsetY;
    u32 width, height;
    s16 offsetX, offsetY;

    vs16 rotScaleOffsetMat00;
    vs16 rotScaleOffsetMat01;
    vs16 rotScaleOffsetMat10;
    vs16 rotScaleOffsetMat11;
    vs16 qDirX;
    vs16 qDirY;
    vs16 qScaleX;
    vs16 qScaleY;
    vs32 posX;
    vs32 posY;
    vs16 rotScaleRefPointMat00;
    vs16 rotScaleRefPointMat01;
    vs16 rotScaleRefPointMat10;
    vs16 rotScaleRefPointMat11;
    vu16 affineIndex;

    if (s->frameNum == -1) {
        return;
    }

    dimensions = SpriteGetFrame(s);
    if (dimensions == NULL) {
        return;
    }

    affineIndex = s->frameFlags & SPRITE_FLAG_MASK_ROT_SCALE;
    affine = &gOamBuffer[affineIndex * OAM_DATA_COUNT_AFFINE].all.affineParam;

    qDirX = COS_24_8((transform->rotation + gSpriteTransformRotation) & ONE_CYCLE);
    qDirY = SIN_24_8((transform->rotation + gSpriteTransformRotation) & ONE_CYCLE);

    qScaleX = Q_MUL(transform->qScaleX, gSpriteTransformScaleX);
    qScaleY = Q_MUL(transform->qScaleY, gSpriteTransformScaleY);

    affine[0 * OAM_DATA_COUNT_AFFINE] = Q_MUL(+qDirX, InvScale(qScaleX));
    affine[1 * OAM_DATA_COUNT_AFFINE] = Q_MUL(+qDirY, InvScale(qScaleX));
    affine[2 * OAM_DATA_COUNT_AFFINE] = Q_MUL(-qDirY, InvScale(qScaleY));
    affine[3 * OAM_DATA_COUNT_AFFINE] = Q_MUL(+qDirX, InvScale(qScaleY));

    if (transform->qScaleX < 0) {
        qScaleX = Q_MUL(-transform->qScaleX, gSpriteTransformScaleX);
    }

    if (transform->qScaleY < 0) {
        qScaleY = Q_MUL(-transform->qScaleY, gSpriteTransformScaleY);
    }

    rotScaleOffsetMat00 = Q_MUL(+qDirX, qScaleX);
    rotScaleOffsetMat01 = Q_MUL(-qDirY, qScaleX);
    rotScaleOffsetMat10 = Q_MUL(+qDirY, qScaleY);
    rotScaleOffsetMat11 = Q_MUL(+qDirX, qScaleY);

    rotScaleRefPointMat00 = Q_MUL(Q_2_14_TO_Q_24_8(+COS(gSpriteTransformRotation)), gSpriteTransformScaleX);
    rotScaleRefPointMat01 = Q_MUL(Q_2_14_TO_Q_24_8(-SIN(gSpriteTransformRotation)), gSpriteTransformScaleX);
    rotScaleRefPointMat10 = Q_MUL(Q_2_14_TO_Q_24_8(+SIN(gSpriteTransformRotation)), gSpriteTransformScaleY);
    rotScaleRefPointMat11 = Q_MUL(Q_2_14_TO_Q_24_8(+COS(gSpriteTransformRotation)), gSpriteTransformScaleY);

    posX = I(rotScaleRefPointMat00 * transform->x + rotScaleRefPointMat01 * transform->y + Q(gSpriteTransformX));
    posY = I(rotScaleRefPointMat10 * transform->x + rotScaleRefPointMat11 * transform->y + Q(gSpriteTransformY));

    if (transform->qScaleX > 0) {
        offsetX = dimensions->originX;
        width = dimensions->width;
    } else {
        s32 w = dimensions->width;
        offsetX = w - dimensions->originX;
        width = w;
    }

    if (transform->qScaleY > 0) {
        offsetY = dimensions->originY;
        height = dimensions->height;
    } else {
        s32 h = dimensions->height;
        offsetY = h - dimensions->originY;
        height = h;
    }

    qOffsetX = rotScaleOffsetMat00 * (offsetX - (width / 2)) + rotScaleOffsetMat01 * (offsetY - (height / 2)) + Q(width / 2);
    posX -= I(qOffsetX);

    qOffsetY = rotScaleOffsetMat10 * (offsetX - (width / 2)) + rotScaleOffsetMat11 * (offsetY - (height / 2)) + Q(height / 2);
    posY -= I(qOffsetY);

    s->x = posX;
    s->y = posY;
}

#define Q_MUL_16(q1, q2) (s16) Q_MUL((q1), (q2))

// A variant of UnusedTransform that applies extra scaling when transforming the reference point
void sa2__sub_8004E14(Sprite *s, SpriteTransform *transform)
{
    const SpriteFrame *dimensions;
    u16 *affine;
    s32 qOffsetX, qOffsetY;
    u32 width, height;
    s16 offsetX, offsetY;

    vs16 rotScaleOffsetMat00;
    vs16 rotScaleOffsetMat01;
    vs16 rotScaleOffsetMat10;
    vs16 rotScaleOffsetMat11;
    vs16 qDirX;
    vs16 qDirY;
    vs16 qScaleX;
    vs16 qScaleY;
    vs32 posX;
    vs32 posY;
    vs16 rotScaleRefPointMat00;
    vs16 rotScaleRefPointMat01;
    vs16 rotScaleRefPointMat10;
    vs16 rotScaleRefPointMat11;
    vu16 affineIndex;

    if (s->frameNum == -1) {
        return;
    }

    dimensions = SpriteGetFrame(s);
    if (dimensions == NULL) {
        return;
    }

    affineIndex = s->frameFlags & SPRITE_FLAG_MASK_ROT_SCALE;
    affine = &gOamBuffer[affineIndex * OAM_DATA_COUNT_AFFINE].all.affineParam;

    qDirX = COS_24_8((transform->rotation + gSpriteTransformRotation) & ONE_CYCLE);
    qDirY = SIN_24_8((transform->rotation + gSpriteTransformRotation) & ONE_CYCLE);

    qScaleX = Q_MUL(transform->qScaleX, gSpriteTransformScaleX);
    qScaleY = Q_MUL(transform->qScaleY, gSpriteTransformScaleY);

    affine[0 * OAM_DATA_COUNT_AFFINE] = Q_MUL(+qDirX, InvScale(qScaleX));
    affine[1 * OAM_DATA_COUNT_AFFINE] = Q_MUL(+qDirY, InvScale(qScaleX));
    affine[2 * OAM_DATA_COUNT_AFFINE] = Q_MUL(-qDirY, InvScale(qScaleY));
    affine[3 * OAM_DATA_COUNT_AFFINE] = Q_MUL(+qDirX, InvScale(qScaleY));

    if (transform->qScaleX < 0) {
        qScaleX = Q_MUL(-transform->qScaleX, gSpriteTransformScaleX);
    }

    if (transform->qScaleY < 0) {
        qScaleY = Q_MUL(-transform->qScaleY, gSpriteTransformScaleY);
    }

    rotScaleOffsetMat00 = Q_MUL(+qDirX, qScaleX);
    rotScaleOffsetMat01 = Q_MUL(-qDirY, qScaleX);
    rotScaleOffsetMat10 = Q_MUL(+qDirY, qScaleY);
    rotScaleOffsetMat11 = Q_MUL(+qDirX, qScaleY);

    rotScaleRefPointMat00 = Q_MUL(Q_MUL_16(Q_2_14_TO_Q_24_8(+COS(gSpriteTransformRotation)), gSpriteTransformScaleX),
                                  Q_MUL_16(qScaleX, gSpriteTransformScaleUnknown));
    rotScaleRefPointMat01 = Q_MUL(Q_MUL_16(Q_2_14_TO_Q_24_8(-SIN(gSpriteTransformRotation)), gSpriteTransformScaleX),
                                  Q_MUL_16(qScaleX, gSpriteTransformScaleUnknown));
    rotScaleRefPointMat10 = Q_MUL(Q_MUL_16(Q_2_14_TO_Q_24_8(+SIN(gSpriteTransformRotation)), gSpriteTransformScaleY),
                                  Q_MUL_16(qScaleY, gSpriteTransformScaleUnknown));
    rotScaleRefPointMat11 = Q_MUL(Q_MUL_16(Q_2_14_TO_Q_24_8(+COS(gSpriteTransformRotation)), gSpriteTransformScaleY),
                                  Q_MUL_16(qScaleY, gSpriteTransformScaleUnknown));

    posX = I(rotScaleRefPointMat00 * transform->x + rotScaleRefPointMat01 * transform->y + Q(gSpriteTransformX));
    posY = I(rotScaleRefPointMat10 * transform->x + rotScaleRefPointMat11 * transform->y + Q(gSpriteTransformY));

    if (transform->qScaleX > 0) {
        offsetX = dimensions->originX;
        width = dimensions->width;
    } else {
        s32 w = dimensions->width;
        offsetX = w - dimensions->originX;
        width = w;
    }

    if (transform->qScaleY > 0) {
        offsetY = dimensions->originY;
        height = dimensions->height;
    } else {
        s32 h = dimensions->height;
        offsetY = h - dimensions->originY;
        height = h;
    }

    qOffsetX = rotScaleOffsetMat00 * (offsetX - (width / 2)) + rotScaleOffsetMat01 * (offsetY - (height / 2)) + Q(width / 2);
    posX -= I(qOffsetX);

    qOffsetY = rotScaleOffsetMat10 * (offsetX - (width / 2)) + rotScaleOffsetMat11 * (offsetY - (height / 2)) + Q(height / 2);
    posY -= I(qOffsetY);

    s->x = posX;
    s->y = posY;
}

const SpriteFrame *SpriteGetFrame(const Sprite *s)
{
    u32 anim = s->anim;
    if (s->frameNum == (u32)-1 || anim >= SpriteStore_Count() || gRefSpriteTables->frames[anim] == NULL
        || s->frameNum >= gRefSpriteTables->frameCounts[anim]) {
        return NULL;
    }
    /* a player's borrowed pose (or a mod's pose with no origin) stands on its collision box (Step 3C2) */
    return SpriteStore_SpriteFrame(s, &gRefSpriteTables->frames[anim][s->frameNum]);
}

/* The colour list a sprite is drawn with: game code's or Lua's choice, else its animation's. */

/*
 * Where a sprite's picture goes on screen. Fills x, y (top left of the drawn box), the box's size
 * and the OAM attribute bits. FALSE when the sprite shows nothing or lies off screen.
 */
typedef struct {
    const SpriteFrame *frame;
    s32 x, y, w, h;
    u16 attr0, attr1, attr2;
} SpritePlace;

static bool32 PlaceSprite(Sprite *s, SpritePlace *pl, bool32 mosaic)
{
    const SpriteFrame *f;
    if (s->frameNum == -1) {
        return FALSE;
    }
    f = SpriteGetFrame(s);
    if (f == NULL) {
        return FALSE;
    }
    s->numSubFrames = 1;
    pl->frame = f;
    pl->x = s->x;
    pl->y = s->y;
    pl->attr0 = pl->attr1 = pl->attr2 = 0;
    if (s->frameFlags & SPRITE_FLAG_MASK_17) {
        pl->x -= gSpriteOffset.x;
        pl->y -= gSpriteOffset.y;
    }
    pl->w = f->width;
    pl->h = f->height;
    if (mosaic && (s->frameFlags & SPRITE_FLAG_MASK_MOSAIC)) {
        pl->attr0 |= 0x1000;
    }
    if (s->frameFlags & SPRITE_FLAG_MASK_ROT_SCALE_ENABLE) {
        pl->attr0 |= 0x100;
        pl->attr1 |= (s->frameFlags & SPRITE_FLAG_MASK_ROT_SCALE) << 9;
        if (s->frameFlags & SPRITE_FLAG_MASK_ROT_SCALE_DOUBLE_SIZE) {
            pl->x -= pl->w / 2;
            pl->y -= pl->h / 2;
            pl->w *= 2;
            pl->h *= 2;
            pl->attr0 |= 0x200;
        }
    } else {
        if (s->frameFlags & SPRITE_FLAG_MASK_Y_FLIP) {
            pl->y -= pl->h - f->originY;
            pl->attr1 |= 0x2000;
        } else {
            pl->y -= f->originY;
        }
        if (s->frameFlags & SPRITE_FLAG_MASK_X_FLIP) {
            pl->x -= pl->w - f->originX;
            pl->attr1 |= 0x1000;
        } else {
            pl->x -= f->originX;
        }
    }
    pl->attr0 |= (SPRITE_FLAG_MASK_OBJ_MODE & s->frameFlags) << 3;
    pl->attr2 |= (SPRITE_FLAG_MASK_PRIORITY & s->frameFlags) >> 2;
    return (pl->w == 0) || (((pl->x + pl->w) >= 0) && (pl->x <= DISPLAY_WIDTH) && ((pl->y + pl->h) >= 0) && (pl->y <= DISPLAY_HEIGHT));
}

static OamData *PutSprite(Sprite *s, const SpritePlace *pl, s32 x, s32 y)
{
    OamData *oam = OamMalloc(GET_SPRITE_OAM_ORDER(s));
    if (iwram_end == oam) {
        return NULL;
    }
    oam->all.attr0 = pl->attr0 | (y & 0xFF);
    oam->all.attr1 = pl->attr1 | (x & 0x1FF);
    oam->all.attr2 = pl->attr2;
    OamSetExtXY(oam, x, y);
    OamSetPicture(oam, pl->frame->picture, SpriteColorsOf(s), s->look, s->underwaterColors, s->underwaterLook, (s->colors != COLORS_NONE) ? OAM_PICTURE_CHOSEN_COLORS : 0);
    if (gBoxViewOn) {
        BoxView_NoteSprite(s); /* the box view (box_view.h) draws its boxes */
    }
    return oam;
}

// Draws the sprite's current picture: one OAM entry, the whole picture.
void DisplaySprite(Sprite *s)
{
    SpritePlace pl;
    if (!PlaceSprite(s, &pl, TRUE)) {
        return;
    }
    s->oamBaseIndex = gOamFreeIndex;
    PutSprite(s, &pl, pl.x, pl.y);
}

// DisplaySprite without mosaic (the game's version culled each piece on its own).
void sub_80C07E0(Sprite *s)
{
    SpritePlace pl;
    if (!PlaceSprite(s, &pl, FALSE)) {
        return;
    }
    s->oamBaseIndex = gOamFreeIndex;
    PutSprite(s, &pl, pl.x, pl.y);
}

// Draws the sprite at its own position and at each of `positions` (offset as its own).
u16 Sprite_SwappedColors(const Sprite *s, const char *name, int a, int b, int n)
{
    const SpriteFrame *frame = SpriteGetFrame(s);
    const Picture *p = (frame != NULL) ? Picture_Get(frame->picture) : NULL;
    const ColorList *l = Colors_Get(Colors_Resolve(SpriteColorsOf(s)));
    u16 c[256];
    int count;
    if (l == NULL && p != NULL && p->list != COLORS_NONE) {
        l = Colors_Get(p->list);
    }
    if (l != NULL) {
        count = l->count;
        memcpy(c, l->c555, sizeof(u16) * count);
    } else if (p != NULL && p->palette555 != NULL) {
        count = p->colorCount;
        memcpy(c, p->palette555, sizeof(u16) * count);
    } else {
        return COLORS_NONE;
    }
    for (int i = 0; i < n && a + i < count && b + i < count; i++) {
        u16 t = c[a + i];
        c[a + i] = c[b + i];
        c[b + i] = t;
    }
    return Colors_GameRow(name, c, 0, count);
}

void DisplaySprites(Sprite *sprite, Vec2_16 *positions, u8 numPositions)
{
    SpritePlace pl;
    s32 centerOffsetX, centerOffsetY;
    u8 i;
    if (!PlaceSprite(sprite, &pl, FALSE)) {
        return;
    }
    pl.attr0 &= ~0x1000;
    centerOffsetX = pl.x - sprite->x;
    centerOffsetY = pl.y - sprite->y;
    if (PutSprite(sprite, &pl, pl.x, pl.y) == NULL) {
        return;
    }
    for (i = 0; i < numPositions; ++i) {
        if (PutSprite(sprite, &pl, positions[i].x + centerOffsetX, positions[i].y + centerOffsetY) == NULL) {
            return;
        }
    }
}

// The parameter to this determines the order this sprite is expected to be drawn at.
//
// If you have created n Sprite instances, and you want them to be drawn in a certain
// order, you'd set their OAM order value (inside Sprite.oamFlags) accordingly.
// A higher value gets drawn first
// (Higher order value == Higher Priority -> Drawn first).
//  This only applies if these sprites all have the same priority value (0-3) in OAM.
//  For OAM priority values the same rule (Higher value == Higher Priority) applies.
//
// This behavior is used by the Pause Menu, whereby all existing OAM values get put to
// the end of the OAM buffer, while the pause menu itself gets put to the beginning.
OamData *OamMalloc(u8 order)
{
    OamData *result;

    if (order > 31) {
        order = 31;
    }

    if (gOamFreeIndex > OAM_ENTRY_COUNT - 1) {
        result = (OamData *)iwram_end;
    } else {
        oam_index_t slot = gOamFreeIndex;
        gOamMallocExtFlags[slot] = 0;
        if (gOamMallocOrders_StartIndex[order] == OAM_INDEX_NONE) {
            gOamMallocNext[slot] = OAM_INDEX_NONE;
            gOamMallocOrders_StartIndex[order] = slot;
            gOamMallocOrders_EndIndex[order] = slot;
        } else {
            gOamMallocNext[slot] = OAM_INDEX_NONE;
            gOamMallocNext[gOamMallocOrders_EndIndex[order]] = slot;
            gOamMallocOrders_EndIndex[order] = slot;
        }

        gOamFreeIndex++;
        result = &gOamMallocBuffer[gOamFreeIndex - 1];
    }

    return result;
}

void ProcessOamBuffers(void)
{
    OamData *dstOam = &gOamBuffer[0];
    oam_index_t i = 0;
    s32 r3;

    for (r3 = 0; r3 < 32; r3++) {
        oam_index_t index = gOamMallocOrders_StartIndex[r3];

        while (index != OAM_INDEX_NONE) {
            oam_index_t newI;
            oam_index_t *byteArray = gOamMallocCopiedOrder;
            DmaCopy16(3, &gOamMallocBuffer[index], dstOam, sizeof(OamDataShort));
            gOamBufferExtX[i] = gOamMallocExtX[index];
            gOamBufferExtY[i] = gOamMallocExtY[index];
            gOamBufferExtFlags[i] = gOamMallocExtFlags[index];
            gOamBufferExtPic[i] = gOamMallocExtPic[index];
            dstOam++;

            byteArray += index;
            newI = i++;
            *byteArray = newI;
            index = gOamMallocNext[index];
        };
    }

    if (gFlags & FLAGS_800) {
        r3 = gOamFreeIndex;
        dstOam = &gOamBuffer[r3];

        while (r3 < gOamFirstPausedIndex) {
            DmaFill16(3, 0x200, dstOam, sizeof(OamDataShort));
            gOamBufferExtFlags[r3] = 0;
            memset(&gOamBufferExtPic[r3], 0, sizeof(gOamBufferExtPic[r3]));
            dstOam++;
            r3++;
        }
    } else if (gFlags & FLAGS_PAUSE_GAME) {
        /* Push all active OAM entries to te end of OAM temporarily while
         * the game is paused */
        s32 k, l;
        r3 = gOamFreeIndex - 1;
        dstOam = &gOamBuffer[r3];

        for (k = l = 0; r3 >= 0;) {
            s32 size = sizeof(OamDataShort);
            DmaCopy16(3, dstOam - k, &gOamBuffer[OAM_ENTRY_COUNT - 1 - l], size);
            gOamBufferExtX[OAM_ENTRY_COUNT - 1 - l] = gOamBufferExtX[r3];
            gOamBufferExtY[OAM_ENTRY_COUNT - 1 - l] = gOamBufferExtY[r3];
            gOamBufferExtFlags[OAM_ENTRY_COUNT - 1 - l] = gOamBufferExtFlags[r3];
            gOamBufferExtPic[OAM_ENTRY_COUNT - 1 - l] = gOamBufferExtPic[r3];
            k++, r3--, l++;
        }

        // _08005A5E

        gOamFirstPausedIndex = OAM_ENTRY_COUNT - gOamFreeIndex;

        for (r3 = 0; r3 < gOamFirstPausedIndex; r3++) {
            DmaFill16(3, 0x200, &gOamBuffer[r3], sizeof(OamDataShort));
            gOamBufferExtFlags[r3] = 0;
            memset(&gOamBufferExtPic[r3], 0, sizeof(gOamBufferExtPic[r3]));
        }

    } else {
        gOamFirstPausedIndex = 0;
    }

    gOamFreeIndex = 0;
    if (gFlags & FLAGS_4000) {
        CpuFill32(-1, gOamMallocOrders_StartIndex, sizeof(gOamMallocOrders_StartIndex));
        CpuFill32(-1, gOamMallocOrders_EndIndex, sizeof(gOamMallocOrders_EndIndex));
    } else {
        DmaFill32(3, -1, gOamMallocOrders_StartIndex, sizeof(gOamMallocOrders_StartIndex));
        DmaFill32(3, -1, gOamMallocOrders_EndIndex, sizeof(gOamMallocOrders_EndIndex));
    }
}

// Reordered in SA3

// (-3)
static AnimCmdResult animCmd_JumpBack(void *cursor, Sprite *s)
{
    ACmd_JumpBack *cmd = cursor;
    s->animCursor -= cmd->offset;

    return ACMD_RESULT__RUNNING;
}

// (-4)
static AnimCmdResult animCmd_End(void *cursor, Sprite *s)
{
    SPRITE_FLAG_SET(s, ANIM_OVER);

    return ACMD_RESULT__ENDED;
}

// (-5)
static AnimCmdResult animCmd_PlaySoundEffect(void *cursor, Sprite *s)
{
    ACmd_PlaySoundEffect *cmd = cursor;
    s->animCursor += AnimCommandSizeInWords(*cmd);

    {
        /* R8: a step of a player's animation plays that player's anim_step entry for this cue */
        u16 cue = ModChar_AnimStepCue(s, cmd->songId);
        if (cue != 0 || cmd->songId == 0) { /* 0 from an override is silence; a step that names 0 plays it as before */
            m4aSongNumStart(cue);
        }
    }

    return ACMD_RESULT__RUNNING;
}

// (-7)
static AnimCmdResult animCmd_TranslateSprite(void *cursor, Sprite *s)
{
    ACmd_TranslateSprite *cmd = cursor;
    s->animCursor += AnimCommandSizeInWords(*cmd);

    s->x += cmd->x;
    s->y += cmd->y;

    return ACMD_RESULT__RUNNING;
}

// (-8)
static AnimCmdResult animCmd_8(void *cursor, Sprite *s)
{
    ACmd_8 *cmd = cursor;
    s->animCursor += AnimCommandSizeInWords(*cmd);

    return ACMD_RESULT__RUNNING;
}

// (-9)
static AnimCmdResult animCmd_SetIdAndVariant(void *cursor, Sprite *s)
{
    ACmd_SetIdAndVariant *cmd = cursor;
    s->animCursor += AnimCommandSizeInWords(*cmd);

    s->anim = cmd->animId;
    s->prevVariant = -1;
    s->variant = cmd->variant;

    return ACMD_RESULT__ANIM_CHANGED;
}

// (-10)
static AnimCmdResult animCmd_10(void *cursor, Sprite *s)
{
    ACmd_10 *cmd = cursor;
    s->animCursor += AnimCommandSizeInWords(*cmd);

    return ACMD_RESULT__RUNNING; // I think this should be the correct behavior?
}

// (-11)
// Sets the priority the sprite has in OAM (0 - 3)
static AnimCmdResult animCmd_SetSpritePriority(void *cursor, Sprite *s)
{
    ACmd_SetSpritePriority *cmd = cursor;
    s->animCursor += AnimCommandSizeInWords(*cmd);

    SPRITE_FLAG_CLEAR(s, PRIORITY);
    SPRITE_FLAG_SET_VALUE(s, PRIORITY, cmd->priority);

    return ACMD_RESULT__RUNNING;
}

// (-12)
// Sets the index 's' is expected to be put at in OAM
// compared to sprites with a lower/higher value (0 - 31)
static AnimCmdResult animCmd_SetOamOrder(void *cursor, Sprite *s)
{
    ACmd_SetOamOrder *cmd = cursor;

    s->animCursor += AnimCommandSizeInWords(*cmd);
    s->oamFlags = SPRITE_OAM_ORDER(cmd->orderIndex);

    return ACMD_RESULT__RUNNING;
}
