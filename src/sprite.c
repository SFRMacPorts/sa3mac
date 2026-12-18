#include <string.h> // memcpy
#include "global.h"
#include "core.h"
#include "flags.h"
#include "sprite.h"
#include "trig.h"
#include "palette_filter.h"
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

extern const AnimOpHandler kSpriteAnimCmdHandlers[];

#define ANIM_SCRIPT_CMD_AT(script, cursor) ((void *)(script) + (cursor * sizeof(s32)))

static AnimStepResult animCmd_Unused(void *cursor, SpriteInstance *s);
static AnimStepResult animCmd_Colors(void *cursor, SpriteInstance *s);
static AnimStepResult animCmd_Look(void *cursor, SpriteInstance *s);
static AnimStepResult SpriteAnim_Rewind(void *cursor, SpriteInstance *s);
static AnimStepResult SpriteAnim_Finish(void *cursor, SpriteInstance *s);
static AnimStepResult SpriteAnim_TriggerSound(void *cursor, SpriteInstance *s);
static AnimStepResult SpriteAnim_StoreHitbox(void *cursor, SpriteInstance *s);
static AnimStepResult SpriteAnim_ShiftPosition(void *cursor, SpriteInstance *s);
static AnimStepResult SpriteAnim_SkipTwoWords(void *cursor, SpriteInstance *s);
static AnimStepResult SpriteAnim_SwitchAnim(void *cursor, SpriteInstance *s);
static AnimStepResult SpriteAnim_SkipThreeWords(void *cursor, SpriteInstance *s);
static AnimStepResult SpriteAnim_AssignPriority(void *cursor, SpriteInstance *s);
static AnimStepResult SpriteAnim_AssignOamOrder(void *cursor, SpriteInstance *s);

static const u8 kOctantToEighthTurn[8] = {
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
const AnimOpHandler kSpriteAnimCmdHandlers[] = {
    // SA3: 0x082B52BC
    animCmd_Unused,          animCmd_Colors, SpriteAnim_Rewind,        SpriteAnim_Finish, SpriteAnim_TriggerSound,   SpriteAnim_StoreHitbox,
    SpriteAnim_ShiftPosition, SpriteAnim_SkipTwoWords,      SpriteAnim_SwitchAnim, SpriteAnim_SkipThreeWords,  SpriteAnim_AssignPriority, SpriteAnim_AssignOamOrder,
    animCmd_Look,
};

const u8 kSpriteOamShapeDims[12][2] = {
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
s32 Sprite_CalcVectorAngle(s16 x, s16 y)
{
    s16 fraction;
    s32 result;
    u8 octant = 0;
    u8 eighthTurns[8];
    memcpy(eighthTurns, kOctantToEighthTurn, sizeof(eighthTurns));

    if ((x | y) == 0) {
        result = -1;
    } else {
        if (x <= 0) {
            x = -x;
            octant = 4;
        }
        if (y <= 0) {
            y = -y;
            octant += 2;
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
            octant += 1;

            x *= Q(0.5);

            if (y == 0) {
                fraction = x;
            } else {
                fraction = x / y;
            }
        }

        if (eighthTurns[octant] & 0x01) {
            fraction = Q(0.5) - fraction;
        }

        {
            s32 val = eighthTurns[octant] * Q(0.5);
            fraction += val;
            result = ((u32)(fraction << 22) >> 22);
        }
    }

    return result;
}

void NumFmt_WriteHexChars(u8 digits[5], u16 number)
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
// NumFmt_DecimalToBcd(12345) -> 0x00012345
u32 NumFmt_DecimalToBcd(u16 num)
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
static void WriteVariantRows(SpriteInstance *s)
{
    u8 rows[16];
    u16 lists[16];
    int n;
    if (s->colors == COLORS_NONE || (s->frameFlags & FRAME_BIT_MASK_SKIP_PALETTE_LOAD)) {
        return;
    }
    n = SpriteStore_RowWrites(SPRITE_READ_ANIM_ID(s), s->variant, rows, lists, 16);
    for (int i = 0; i < n; i++) {
        Colors_WriteIntoRow(Colors_RowPast(s->colors, rows[i]), lists[i]);
    }
}

AnimStepResult SpriteAnim_Step(SpriteInstance *s)
{
    /* flag 19: the sprite keeps the picture it shows (the game's "don't load new tiles"; the water
     * surface shows its first picture all along). A sprite starting an animation still gets its first. */
    bool32 keepPicture = (s->frameFlags & FRAME_BIT_MASK_SKIP_TILE_LOAD) && s->frameIdx != (u32)-1 && !SPRITE_ANIM_CHANGED(s);
    SPRITE_RESTART_IF_ANIM_CHANGED(s);

    if (s->frameFlags & FRAME_BIT_MASK_ANIM_OVER)
        return ANIM_STEP_FINISHED;

    if (s->qFrameTimer > 0)
        s->qFrameTimer -= s->playbackRate * 16;
    else {
        /* Call all commands for the new frame */
        AnimStepResult ret;
        const AnimOpRecord *cmd;
        const AnimOpRecord *script;
        const AnimOpRecord **variants;

        // Handle all the "regular" Animation commands with an ID < 0
        variants = gSpriteTableBase->animations[SPRITE_READ_ANIM_ID(s)];
        script = variants[s->variant];
        bool32 fromStart = (s->scriptPos == 0);
        cmd = ANIM_SCRIPT_CMD_AT(script, s->scriptPos);
        while (cmd->id < 0) {
            // TODO: make this const void*
            ret = kSpriteAnimCmdHandlers[~cmd->id]((void *)cmd, s);
            fromStart |= (s->scriptPos == 0);
            if (ret != ANIM_STEP_CONTINUE) {
                const AnimOpRecord *newScript;
                if (ret != ANIM_STEP_SWITCHED) {
                    return ret;
                }

                // animation has changed
                variants = gSpriteTableBase->animations[SPRITE_READ_ANIM_ID(s)];
                newScript = variants[s->variant];

                // reset cursor
                s->scriptPos = 0;

                // load the new script
                script = newScript;
            }
            cmd = ANIM_SCRIPT_CMD_AT(script, s->scriptPos);
        }

        // Display the image 'index' for 'delay' frames
        s->qFrameTimer += Q_8_8(((AnimOpHoldFrame *)cmd)->holdFrames);
        s->qFrameTimer -= s->playbackRate * 0x10;
        if (!keepPicture) {
            s->frameIdx = cmd->holdFrame.index;
        }
        s->frameFlags |= FRAME_BIT_MASK_FRAME_TILES_PENDING;
        if (fromStart) {
            WriteVariantRows(s);
        }

        s->scriptPos += 2;
    }
    return ANIM_STEP_CONTINUE;
}

AnimStepResult Sprite_SeekAnimation(SpriteInstance *s, u16 elapsedFrames)
{
    s32 framesLeft = elapsedFrames;
    s32 delay = 0;
    s32 loopDuration = 0;

    s->lastVariantId = s->variant;
    s->lastAnimId = s->animId;
    s->scriptPos = 0;
    s->qFrameTimer = 0;
    FRAME_BIT_LOWER(s, ANIM_OVER);

    {
        const AnimOpRecord **variants = gSpriteTableBase->animations[s->animId];
        const AnimOpRecord *script;
        const AnimOpRecord *cursor;
        script = variants[s->variant];

        {
            s32 ret;

            while (framesLeft >= 0) {
                const AnimOpRecord *cmd = ANIM_SCRIPT_CMD_AT(script, s->scriptPos);

                while (cmd->id < 0) {
                    const AnimOpHandler *animCmds = &kSpriteAnimCmdHandlers[0];

                    if (cmd->id == ANIMATION_CMD_JUMP_BACK) {
                        loopDuration = delay;
                    }

                    ret = animCmds[~cmd->id]((void *)cmd, s);
                    if (ret != ANIM_STEP_CONTINUE) {
                        const AnimOpRecord *newScript;

                        if (ret != ANIM_STEP_SWITCHED) {
                            return ret;
                        }

                        // animation has changed
                        variants = gSpriteTableBase->animations[s->animId];
                        newScript = variants[s->variant];

                        // reset cursor
                        s->scriptPos = 0;

                        // load the new script
                        script = newScript;
                    }
                    cmd = ANIM_SCRIPT_CMD_AT(script, s->scriptPos);
                }

                s->qFrameTimer = Q_8_8(((AnimOpHoldFrame *)cmd)->holdFrames);
                framesLeft -= (((AnimOpHoldFrame *)cmd)->holdFrames);
                s->qFrameTimer = -Q(framesLeft);

                if ((loopDuration != 0) && (framesLeft > 0)) {
                    framesLeft = Mod(framesLeft, loopDuration);
                } else {
                    delay += cmd->holdFrame.holdFrames;
                }

                s->frameIdx = cmd->holdFrame.index;
                s->frameFlags |= FRAME_BIT_MASK_FRAME_TILES_PENDING;
                s->scriptPos += 2;
            }
        }
    }

    return ANIM_STEP_CONTINUE;
}

// (-1): the game's "load tiles" step; animations no longer have it (a picture is drawn whole)
static AnimStepResult animCmd_Unused(void *cursor, SpriteInstance *s)
{
    s->scriptPos += 1;
    return ANIM_STEP_CONTINUE;
}

// (-2): the colour list the following pictures are drawn with (COLORS_NONE: their own colours)
static AnimStepResult animCmd_Colors(void *cursor, SpriteInstance *s)
{
    ACmd_Colors *cmd = (ACmd_Colors *)cursor;
    s->scriptPos += ANIM_OP_WORD_COUNT(*cmd);
    s->animColors = (u16)cmd->list;
    return ANIM_STEP_CONTINUE;
}

// (-13): a look for the following pictures
static AnimStepResult animCmd_Look(void *cursor, SpriteInstance *s)
{
    ACmd_Look *cmd = (ACmd_Look *)cursor;
    s->scriptPos += ANIM_OP_WORD_COUNT(*cmd);
    s->look = (u16)cmd->look;
    return ANIM_STEP_CONTINUE;
}

// (-6): sets box `index` (0 the hurtbox, 1 the attack box, 2..15 the numbered ones; 16-bit edges);
// a box with no width and no height is "none"
static AnimStepResult SpriteAnim_StoreHitbox(void *cursor, SpriteInstance *s)
{
    AnimOpAddHitbox *cmd = (AnimOpAddHitbox *)cursor;
    s32 hitboxId = cmd->hitbox.index % 16u;
    s->scriptPos += ANIM_OP_WORD_COUNT(AnimOpAddHitbox);

    DmaCopy32(3, &cmd->hitbox, &s->hitboxSlots[hitboxId].index, sizeof(HitboxSlot));
    SpriteStore_BoxWritten(s, hitboxId);
    if ((cmd->hitbox.bounds.xMin == cmd->hitbox.bounds.xMax) && (cmd->hitbox.bounds.yMin == cmd->hitbox.bounds.yMax)) {
        s->hitboxSlots[hitboxId].index = -1;
    } else {
        Rect16 *b = &s->hitboxSlots[hitboxId].bounds;
        if (s->frameFlags & FRAME_BIT_MASK_Y_FLIP) {
            s16 top = b->yMin;
            b->yMin = (s16)-b->yMax;
            b->yMax = (s16)-top;
        }

        if (s->frameFlags & FRAME_BIT_MASK_X_FLIP) {
            s16 left = b->xMin;
            b->xMin = (s16)-b->xMax;
            b->xMax = (s16)-left;
        }
    }

    return 1;
}

#define RECIPROCAL_SCALE(qScale) (s16) FIXED_DIV_8(Q(1), (qScale))

void SpriteOam_StoreAffine(u16 angle, s16 qScaleX, s16 qScaleY, u16 affineIndex)
{
    u16 *affine = &gOamShadow[affineIndex * OAM_DATA_COUNT_AFFINE].all.affineParam;

    affine[0 * OAM_DATA_COUNT_AFFINE] = FIXED_MUL_8(FIXED_2_14_RESCALE_24_8(+COS(angle)), RECIPROCAL_SCALE(qScaleX));
    affine[1 * OAM_DATA_COUNT_AFFINE] = FIXED_MUL_8(FIXED_2_14_RESCALE_24_8(+SIN(angle)), RECIPROCAL_SCALE(qScaleX));
    affine[2 * OAM_DATA_COUNT_AFFINE] = FIXED_MUL_8(FIXED_2_14_RESCALE_24_8(-SIN(angle)), RECIPROCAL_SCALE(qScaleY));
    affine[3 * OAM_DATA_COUNT_AFFINE] = FIXED_MUL_8(FIXED_2_14_RESCALE_24_8(+COS(angle)), RECIPROCAL_SCALE(qScaleY));
}

// Using strictly the parameters of a SpriteAffineParams, compute the screen position for a SpriteInstance by applying this affine transformation:
// rotate the sprite around its reference point at transform->(x,y) by transform->rotation (clockwise when angle is positive), then apply
// scaling.
// Also write OAM affine parameters for this transformation.
// NOTE: this function can only work for a SpriteInstance the size of an hardware sprite with a single subframe, with its OamDataShort's x and y
// both at zero.
void SpriteXform_Apply(SpriteInstance *s, SpriteAffineParams *transform)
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

    if (s->frameIdx == -1) {
        return;
    }

    dimensions = SpriteGetFrame(s);
    if (dimensions == NULL) {
        return;
    }

    affineIndex = s->frameFlags & FRAME_BIT_MASK_ROT_SCALE;
    affine = &gOamShadow[affineIndex * OAM_DATA_COUNT_AFFINE].all.affineParam;

    qDirX = COS_AS_Q8(TRIG_WRAP_ANGLE(transform->rotation));
    qDirY = SIN_AS_Q8(TRIG_WRAP_ANGLE(transform->rotation));

    qScaleX = transform->qScaleX;
    qScaleY = transform->qScaleY;

    affine[0 * OAM_DATA_COUNT_AFFINE] = FIXED_MUL_8(+qDirX, RECIPROCAL_SCALE(qScaleX)); // pa
    affine[1 * OAM_DATA_COUNT_AFFINE] = FIXED_MUL_8(+qDirY, RECIPROCAL_SCALE(qScaleX)); // pb
    affine[2 * OAM_DATA_COUNT_AFFINE] = FIXED_MUL_8(-qDirY, RECIPROCAL_SCALE(qScaleY)); // pc
    affine[3 * OAM_DATA_COUNT_AFFINE] = FIXED_MUL_8(+qDirX, RECIPROCAL_SCALE(qScaleY)); // pd

    if (transform->qScaleX < 0) {
        qScaleX = -transform->qScaleX;
    }
    if (transform->qScaleY < 0) {
        qScaleY = -transform->qScaleY;
    }

    rotScaleOffsetMat00 = FIXED_MUL_8(+qDirX, qScaleX);
    rotScaleOffsetMat01 = FIXED_MUL_8(-qDirY, qScaleX);
    rotScaleOffsetMat10 = FIXED_MUL_8(+qDirY, qScaleY);
    rotScaleOffsetMat11 = FIXED_MUL_8(+qDirX, qScaleY);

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
    // (the reference point q₀ is already written to posX/posY above, and -m*s, when m is equal to 1, is handled in SpriteDraw_Emit (when
    // the double size flag is enabled).
    qOffsetX = rotScaleOffsetMat00 * (offsetX - (width / 2)) + rotScaleOffsetMat01 * (offsetY - (height / 2)) + Q(width / 2);
    posX -= I(qOffsetX);

    qOffsetY = rotScaleOffsetMat10 * (offsetX - (width / 2)) + rotScaleOffsetMat11 * (offsetY - (height / 2)) + Q(height / 2);
    posY -= I(qOffsetY);

    s->x = posX;
    s->y = posY;
}

// A variant of SpriteXform_Apply that also makes use of global parameters (these cause the sprite to also be rotated around a point on
// screen, then scaled).
void SpriteXform_ApplyWithGlobals(SpriteInstance *s, SpriteAffineParams *transform)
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

    if (s->frameIdx == -1) {
        return;
    }

    dimensions = SpriteGetFrame(s);
    if (dimensions == NULL) {
        return;
    }

    affineIndex = s->frameFlags & FRAME_BIT_MASK_ROT_SCALE;
    affine = &gOamShadow[affineIndex * OAM_DATA_COUNT_AFFINE].all.affineParam;

    qDirX = COS_AS_Q8((transform->rotation + gSpriteAffineRotation) & TRIG_INDEX_MASK);
    qDirY = SIN_AS_Q8((transform->rotation + gSpriteAffineRotation) & TRIG_INDEX_MASK);

    qScaleX = FIXED_MUL_8(transform->qScaleX, gSpriteAffineScaleX);
    qScaleY = FIXED_MUL_8(transform->qScaleY, gSpriteAffineScaleY);

    affine[0 * OAM_DATA_COUNT_AFFINE] = FIXED_MUL_8(+qDirX, RECIPROCAL_SCALE(qScaleX));
    affine[1 * OAM_DATA_COUNT_AFFINE] = FIXED_MUL_8(+qDirY, RECIPROCAL_SCALE(qScaleX));
    affine[2 * OAM_DATA_COUNT_AFFINE] = FIXED_MUL_8(-qDirY, RECIPROCAL_SCALE(qScaleY));
    affine[3 * OAM_DATA_COUNT_AFFINE] = FIXED_MUL_8(+qDirX, RECIPROCAL_SCALE(qScaleY));

    if (transform->qScaleX < 0) {
        qScaleX = FIXED_MUL_8(-transform->qScaleX, gSpriteAffineScaleX);
    }

    if (transform->qScaleY < 0) {
        qScaleY = FIXED_MUL_8(-transform->qScaleY, gSpriteAffineScaleY);
    }

    rotScaleOffsetMat00 = FIXED_MUL_8(+qDirX, qScaleX);
    rotScaleOffsetMat01 = FIXED_MUL_8(-qDirY, qScaleX);
    rotScaleOffsetMat10 = FIXED_MUL_8(+qDirY, qScaleY);
    rotScaleOffsetMat11 = FIXED_MUL_8(+qDirX, qScaleY);

    rotScaleRefPointMat00 = FIXED_MUL_8(FIXED_2_14_RESCALE_24_8(+COS(gSpriteAffineRotation)), gSpriteAffineScaleX);
    rotScaleRefPointMat01 = FIXED_MUL_8(FIXED_2_14_RESCALE_24_8(-SIN(gSpriteAffineRotation)), gSpriteAffineScaleX);
    rotScaleRefPointMat10 = FIXED_MUL_8(FIXED_2_14_RESCALE_24_8(+SIN(gSpriteAffineRotation)), gSpriteAffineScaleY);
    rotScaleRefPointMat11 = FIXED_MUL_8(FIXED_2_14_RESCALE_24_8(+COS(gSpriteAffineRotation)), gSpriteAffineScaleY);

    posX = I(rotScaleRefPointMat00 * transform->x + rotScaleRefPointMat01 * transform->y + Q(gSpriteAffineOriginX));
    posY = I(rotScaleRefPointMat10 * transform->x + rotScaleRefPointMat11 * transform->y + Q(gSpriteAffineOriginY));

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

#define Q_MUL_S16(q1, q2) (s16) FIXED_MUL_8((q1), (q2))

// A variant of SpriteXform_ApplyWithGlobals that applies extra scaling when transforming the reference point
void Sprite_TransformWithAnchorScale(SpriteInstance *s, SpriteAffineParams *transform)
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

    if (s->frameIdx == -1) {
        return;
    }

    dimensions = SpriteGetFrame(s);
    if (dimensions == NULL) {
        return;
    }

    affineIndex = s->frameFlags & FRAME_BIT_MASK_ROT_SCALE;
    affine = &gOamShadow[affineIndex * OAM_DATA_COUNT_AFFINE].all.affineParam;

    qDirX = COS_AS_Q8((transform->rotation + gSpriteAffineRotation) & TRIG_INDEX_MASK);
    qDirY = SIN_AS_Q8((transform->rotation + gSpriteAffineRotation) & TRIG_INDEX_MASK);

    qScaleX = FIXED_MUL_8(transform->qScaleX, gSpriteAffineScaleX);
    qScaleY = FIXED_MUL_8(transform->qScaleY, gSpriteAffineScaleY);

    affine[0 * OAM_DATA_COUNT_AFFINE] = FIXED_MUL_8(+qDirX, RECIPROCAL_SCALE(qScaleX));
    affine[1 * OAM_DATA_COUNT_AFFINE] = FIXED_MUL_8(+qDirY, RECIPROCAL_SCALE(qScaleX));
    affine[2 * OAM_DATA_COUNT_AFFINE] = FIXED_MUL_8(-qDirY, RECIPROCAL_SCALE(qScaleY));
    affine[3 * OAM_DATA_COUNT_AFFINE] = FIXED_MUL_8(+qDirX, RECIPROCAL_SCALE(qScaleY));

    if (transform->qScaleX < 0) {
        qScaleX = FIXED_MUL_8(-transform->qScaleX, gSpriteAffineScaleX);
    }

    if (transform->qScaleY < 0) {
        qScaleY = FIXED_MUL_8(-transform->qScaleY, gSpriteAffineScaleY);
    }

    rotScaleOffsetMat00 = FIXED_MUL_8(+qDirX, qScaleX);
    rotScaleOffsetMat01 = FIXED_MUL_8(-qDirY, qScaleX);
    rotScaleOffsetMat10 = FIXED_MUL_8(+qDirY, qScaleY);
    rotScaleOffsetMat11 = FIXED_MUL_8(+qDirX, qScaleY);

    rotScaleRefPointMat00 = FIXED_MUL_8(Q_MUL_S16(FIXED_2_14_RESCALE_24_8(+COS(gSpriteAffineRotation)), gSpriteAffineScaleX),
                                  Q_MUL_S16(qScaleX, gSpriteTransformPositionScale));
    rotScaleRefPointMat01 = FIXED_MUL_8(Q_MUL_S16(FIXED_2_14_RESCALE_24_8(-SIN(gSpriteAffineRotation)), gSpriteAffineScaleX),
                                  Q_MUL_S16(qScaleX, gSpriteTransformPositionScale));
    rotScaleRefPointMat10 = FIXED_MUL_8(Q_MUL_S16(FIXED_2_14_RESCALE_24_8(+SIN(gSpriteAffineRotation)), gSpriteAffineScaleY),
                                  Q_MUL_S16(qScaleY, gSpriteTransformPositionScale));
    rotScaleRefPointMat11 = FIXED_MUL_8(Q_MUL_S16(FIXED_2_14_RESCALE_24_8(+COS(gSpriteAffineRotation)), gSpriteAffineScaleY),
                                  Q_MUL_S16(qScaleY, gSpriteTransformPositionScale));

    posX = I(rotScaleRefPointMat00 * transform->x + rotScaleRefPointMat01 * transform->y + Q(gSpriteAffineOriginX));
    posY = I(rotScaleRefPointMat10 * transform->x + rotScaleRefPointMat11 * transform->y + Q(gSpriteAffineOriginY));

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

const SpriteFrame *SpriteGetFrame(const SpriteInstance *s)
{
    u32 anim = s->animId;
    if (s->frameIdx == (u32)-1 || anim >= SpriteStore_Count() || gSpriteTableBase->frames[anim] == NULL
        || s->frameIdx >= gSpriteTableBase->frameCounts[anim]) {
        return NULL;
    }
    /* a player's borrowed pose (or a mod's pose with no origin) stands on its collision box (Step 3C2) */
    return SpriteStore_SpriteFrame(s, &gSpriteTableBase->frames[anim][s->frameIdx]);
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

static bool32 PlaceSprite(SpriteInstance *s, SpritePlace *pl, bool32 mosaic)
{
    const SpriteFrame *f;
    if (s->frameIdx == -1) {
        return FALSE;
    }
    f = SpriteGetFrame(s);
    if (f == NULL) {
        return FALSE;
    }
    s->subFrameCount = 1;
    pl->frame = f;
    pl->x = s->x;
    pl->y = s->y;
    pl->attr0 = pl->attr1 = pl->attr2 = 0;
    if (s->frameFlags & FRAME_BIT_MASK_GLOBAL_OFFSET) {
        pl->x -= gSpriteViewShift.x;
        pl->y -= gSpriteViewShift.y;
    }
    pl->w = f->width;
    pl->h = f->height;
    if (mosaic && (s->frameFlags & FRAME_BIT_MASK_MOSAIC)) {
        pl->attr0 |= 0x1000;
    }
    if (s->frameFlags & FRAME_BIT_MASK_ROT_SCALE_ENABLE) {
        pl->attr0 |= 0x100;
        pl->attr1 |= (s->frameFlags & FRAME_BIT_MASK_ROT_SCALE) << 9;
        if (s->frameFlags & FRAME_BIT_MASK_ROT_SCALE_DOUBLE_SIZE) {
            pl->x -= pl->w / 2;
            pl->y -= pl->h / 2;
            pl->w *= 2;
            pl->h *= 2;
            pl->attr0 |= 0x200;
        }
    } else {
        if (s->frameFlags & FRAME_BIT_MASK_Y_FLIP) {
            pl->y -= pl->h - f->originY;
            pl->attr1 |= 0x2000;
        } else {
            pl->y -= f->originY;
        }
        if (s->frameFlags & FRAME_BIT_MASK_X_FLIP) {
            pl->x -= pl->w - f->originX;
            pl->attr1 |= 0x1000;
        } else {
            pl->x -= f->originX;
        }
    }
    pl->attr0 |= (FRAME_BIT_MASK_OBJ_MODE & s->frameFlags) << 3;
    pl->attr2 |= (FRAME_BIT_MASK_PRIORITY & s->frameFlags) >> 2;
    return (pl->w == 0) || (((pl->x + pl->w) >= 0) && (pl->x <= DISPLAY_WIDTH) && ((pl->y + pl->h) >= 0) && (pl->y <= DISPLAY_HEIGHT));
}

static OamData *PutSprite(SpriteInstance *s, const SpritePlace *pl, s32 x, s32 y)
{
    OamData *oam = SpriteOam_Claim(SPRITE_READ_OAM_ORDER(s));
    if (iwram_end == oam) {
        return NULL;
    }
    oam->all.attr0 = pl->attr0 | (y & 0xFF);
    oam->all.attr1 = pl->attr1 | (x & 0x1FF);
    oam->all.attr2 = pl->attr2;
    OamSetExtXY(oam, x, y);
    OamSetPicture(oam, pl->frame->picture, SpriteColorsOf(s), s->look, s->underwaterColors, s->underwaterLook, (s->colors != COLORS_NONE) ? OAM_PICTURE_CHOSEN_COLORS : 0);
    if (s->frameFlags & FRAME_BIT_MASK_WATER_SURFACE) {
        ptrdiff_t idx = oam - gOamNodePool;
        if (idx >= 0 && idx < OAM_ENTRY_COUNT) {
            gOamMallocExtFlags[idx] |= OAM_EXT_FLAG_WATER_SURFACE;
        }
    }
    if (gBoxViewOn) {
        BoxView_NoteSprite(s); /* the box view (box_view.h) draws its boxes */
    }
    return oam;
}

// Draws the sprite's current picture: one OAM entry, the whole picture.
void SpriteDraw_Emit(SpriteInstance *s)
{
    SpritePlace pl;
    if (!PlaceSprite(s, &pl, TRUE)) {
        return;
    }
    s->oamFirstSlot = gOamNodeNext;
    PutSprite(s, &pl, pl.x, pl.y);
}

// SpriteDraw_Emit without mosaic (the game's version culled each piece on its own).
void Sprite_DisplayCulledSubframes(SpriteInstance *s)
{
    SpritePlace pl;
    if (!PlaceSprite(s, &pl, FALSE)) {
        return;
    }
    s->oamFirstSlot = gOamNodeNext;
    PutSprite(s, &pl, pl.x, pl.y);
}

// Draws the sprite at its own position and at each of `positions` (offset as its own).
u16 Sprite_SwappedColors(const SpriteInstance *s, const char *name, int a, int b, int n)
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

void SpriteDraw_EmitAtOffsets(SpriteInstance *sprite, PointS16 *positions, u8 numPositions)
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
// If you have created n SpriteInstance instances, and you want them to be drawn in a certain
// order, you'd set their OAM order value (inside SpriteInstance.oamFlags) accordingly.
// A higher value gets drawn first
// (Higher order value == Higher Priority -> Drawn first).
//  This only applies if these sprites all have the same priority value (0-3) in OAM.
//  For OAM priority values the same rule (Higher value == Higher Priority) applies.
//
// This behavior is used by the Pause Menu, whereby all existing OAM values get put to
// the end of the OAM buffer, while the pause menu itself gets put to the beginning.
OamData *SpriteOam_Claim(u8 order)
{
    OamData *result;

    if (order > 31) {
        order = 31;
    }

    if (gOamNodeNext > OAM_ENTRY_COUNT - 1) {
        result = (OamData *)iwram_end;
    } else {
        oam_index_t slot = gOamNodeNext;
        gOamMallocExtFlags[slot] = 0;
        if (gOamOrderHeads[order] == OAM_INDEX_NONE) {
            gOamMallocNext[slot] = OAM_INDEX_NONE;
            gOamOrderHeads[order] = slot;
            gOamOrderTails[order] = slot;
        } else {
            gOamMallocNext[slot] = OAM_INDEX_NONE;
            gOamMallocNext[gOamOrderTails[order]] = slot;
            gOamOrderTails[order] = slot;
        }

        gOamNodeNext++;
        result = &gOamNodePool[gOamNodeNext - 1];
    }

    return result;
}

void SpriteOam_FlushOrdered(void)
{
    OamData *dstOam = &gOamShadow[0];
    oam_index_t i = 0;
    s32 orderOrOamIndex;

    for (orderOrOamIndex = 0; orderOrOamIndex < 32; orderOrOamIndex++) {
        oam_index_t index = gOamOrderHeads[orderOrOamIndex];

        while (index != OAM_INDEX_NONE) {
            oam_index_t newI;
            oam_index_t *byteArray = gOamOrderScratch;
            DmaCopy16(3, &gOamNodePool[index], dstOam, sizeof(OamDataShort));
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

    if (gCoreFlags & FLAGS_PAUSE_LATCHED) {
        orderOrOamIndex = gOamNodeNext;
        dstOam = &gOamShadow[orderOrOamIndex];

        while (orderOrOamIndex < gOamPausedCount) {
            DmaFill16(3, 0x200, dstOam, sizeof(OamDataShort));
            gOamBufferExtFlags[orderOrOamIndex] = 0;
            memset(&gOamBufferExtPic[orderOrOamIndex], 0, sizeof(gOamBufferExtPic[orderOrOamIndex]));
            dstOam++;
            orderOrOamIndex++;
        }
    } else if (gCoreFlags & SYS_FLAG_GAME_PAUSED) {
        /* Push all active OAM entries to te end of OAM temporarily while
         * the game is paused */
        s32 k, l;
        orderOrOamIndex = gOamNodeNext - 1;
        dstOam = &gOamShadow[orderOrOamIndex];

        for (k = l = 0; orderOrOamIndex >= 0;) {
            s32 size = sizeof(OamDataShort);
            DmaCopy16(3, dstOam - k, &gOamShadow[OAM_ENTRY_COUNT - 1 - l], size);
            gOamBufferExtX[OAM_ENTRY_COUNT - 1 - l] = gOamBufferExtX[orderOrOamIndex];
            gOamBufferExtY[OAM_ENTRY_COUNT - 1 - l] = gOamBufferExtY[orderOrOamIndex];
            gOamBufferExtFlags[OAM_ENTRY_COUNT - 1 - l] = gOamBufferExtFlags[orderOrOamIndex];
            gOamBufferExtPic[OAM_ENTRY_COUNT - 1 - l] = gOamBufferExtPic[orderOrOamIndex];
            k++, orderOrOamIndex--, l++;
        }

        // _08005A5E

        gOamPausedCount = OAM_ENTRY_COUNT - gOamNodeNext;

        for (orderOrOamIndex = 0; orderOrOamIndex < gOamPausedCount; orderOrOamIndex++) {
            DmaFill16(3, 0x200, &gOamShadow[orderOrOamIndex], sizeof(OamDataShort));
            gOamBufferExtFlags[orderOrOamIndex] = 0;
            memset(&gOamBufferExtPic[orderOrOamIndex], 0, sizeof(gOamBufferExtPic[orderOrOamIndex]));
        }

    } else {
        gOamPausedCount = 0;
    }

    gOamNodeNext = 0;
    if (gCoreFlags & FLAGS_NO_DMA_NO_SOUND) {
        CpuFill32(-1, gOamOrderHeads, sizeof(gOamOrderHeads));
        CpuFill32(-1, gOamOrderTails, sizeof(gOamOrderTails));
    } else {
        DmaFill32(3, -1, gOamOrderHeads, sizeof(gOamOrderHeads));
        DmaFill32(3, -1, gOamOrderTails, sizeof(gOamOrderTails));
    }
}

// Reordered in SA3

// (-3)
static AnimStepResult SpriteAnim_Rewind(void *cursor, SpriteInstance *s)
{
    AnimOpRewind *cmd = cursor;
    s->scriptPos -= cmd->offset;

    return ANIM_STEP_CONTINUE;
}

// (-4)
static AnimStepResult SpriteAnim_Finish(void *cursor, SpriteInstance *s)
{
    FRAME_BIT_RAISE(s, ANIM_OVER);

    return ANIM_STEP_FINISHED;
}

// (-5)
static AnimStepResult SpriteAnim_TriggerSound(void *cursor, SpriteInstance *s)
{
    AnimOpPlaySound *cmd = cursor;
    s->scriptPos += ANIM_OP_WORD_COUNT(*cmd);

    {
        /* R8: a step of a player's animation plays that player's anim_step entry for this cue */
        u16 cue = ModChar_AnimStepCue(s, cmd->songNumber);
        if (cue != 0 || cmd->songNumber == 0) { /* 0 from an override is silence; a step that names 0 plays it as before */
            m4aSongNumStart(cue);
        }
    }

    return ANIM_STEP_CONTINUE;
}

// (-7)
static AnimStepResult SpriteAnim_ShiftPosition(void *cursor, SpriteInstance *s)
{
    AnimOpShiftSprite *cmd = cursor;
    s->scriptPos += ANIM_OP_WORD_COUNT(*cmd);

    s->x += cmd->x;
    s->y += cmd->y;

    return ANIM_STEP_CONTINUE;
}

// (-8)
static AnimStepResult SpriteAnim_SkipTwoWords(void *cursor, SpriteInstance *s)
{
    AnimOpNoopTwoOperands *cmd = cursor;
    s->scriptPos += ANIM_OP_WORD_COUNT(*cmd);

    return ANIM_STEP_CONTINUE;
}

// (-9)
static AnimStepResult SpriteAnim_SwitchAnim(void *cursor, SpriteInstance *s)
{
    AnimOpSwitchAnim *cmd = cursor;
    s->scriptPos += ANIM_OP_WORD_COUNT(*cmd);

    s->animId = cmd->animId;
    s->lastVariantId = -1;
    s->variant = cmd->variant;

    return ANIM_STEP_SWITCHED;
}

// (-10)
static AnimStepResult SpriteAnim_SkipThreeWords(void *cursor, SpriteInstance *s)
{
    AnimOpNoopThreeOperands *cmd = cursor;
    s->scriptPos += ANIM_OP_WORD_COUNT(*cmd);

    return ANIM_STEP_CONTINUE; // I think this should be the correct behavior?
}

// (-11)
// Sets the priority the sprite has in OAM (0 - 3)
static AnimStepResult SpriteAnim_AssignPriority(void *cursor, SpriteInstance *s)
{
    AnimOpSetLayerPriority *cmd = cursor;
    s->scriptPos += ANIM_OP_WORD_COUNT(*cmd);

    FRAME_BIT_LOWER(s, PRIORITY);
    FRAME_BIT_ASSIGN(s, PRIORITY, cmd->priority);

    return ANIM_STEP_CONTINUE;
}

// (-12)
// Sets the index 's' is expected to be put at in OAM
// compared to sprites with a lower/higher value (0 - 31)
static AnimStepResult SpriteAnim_AssignOamOrder(void *cursor, SpriteInstance *s)
{
    AnimOpSetDrawOrder *cmd = cursor;

    s->scriptPos += ANIM_OP_WORD_COUNT(*cmd);
    s->oamOrderBits = SPRITE_OAM_ORDER_BITS(cmd->drawRank);

    return ANIM_STEP_CONTINUE;
}
