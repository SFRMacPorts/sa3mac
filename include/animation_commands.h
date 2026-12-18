#ifndef INC_ANIMATION_COMMANDS_H
#define INC_ANIMATION_COMMANDS_H

#include "global.h"
#include "sprite.h"

#define ANIM_OP_WORD_COUNT(_structType) ((sizeof(_structType)) / sizeof(s32))

typedef AnimStepResult (*AnimOpHandler)(void *cursor, SpriteInstance *sprite);

/*
 * The animation commands, as the sprite store builds them from the animation files
 * (sprite_store.h). A "show" is [time, frame]; every other command starts with its negative id.
 * The GBA's "copy tiles" (-1) command is gone: a frame is a picture (LUA_MOD_PLAN.md Step T2R).
 */
#define ACMD_COLORS   -2  /* the sprite's colour list (COLORS_NONE: its pictures' own colours) */
#define ACMD_LOOK     -13 /* the sprite's look (LOOK_NONE: none) */

typedef struct {
    /* 0x00 */ s32 cmdId; // -2
    /* 0x04 */ s32 list;
} ACmd_Colors;

typedef struct {
    /* 0x00 */ s32 cmdId; // -13
    /* 0x04 */ s32 look;
} ACmd_Look;

typedef struct {
    /* 0x00 */ s32 opcode; // -3

    /* 0x04 */ s32 offset;
} AnimOpRewind;

typedef struct {
    /* 0x00 */ s32 opcode; // -4
} AnimOpTerminate;

typedef struct {
    /* 0x00 */ s32 opcode; // -5

    /* 0x04 */ u16 songNumber;
} AnimOpPlaySound;

/* (-6): box `hitbox.index` (0 the hurtbox, 1 the attack box, 2..15 the numbered ones) becomes
 * hitbox.b, 16-bit edges: [-6, index, left | top << 16, right | bottom << 16] (4 words). */
typedef struct {
    /* 0x00 */ s32 opcode; // -6

    /* 0x04 */ HitboxSlot hitbox;
} AnimOpAddHitbox;

typedef struct {
    /* 0x00 */ s32 opcode; // -7

    /* 0x04 */ u16 x;
    /* 0x06 */ u16 y;
} AnimOpShiftSprite;

typedef struct {
    /* 0x00 */ s32 opcode; // -8

    /* 0x04 */ s32 ignoredOperandA;
    /* 0x08 */ s32 ignoredOperandB;
} AnimOpNoopTwoOperands;

typedef struct {
    /* 0x00 */ s32 opcode; // -9

    /* 0x04 */ AnimIndex animId;
    /* 0x06 */ u16 variant;
} AnimOpSwitchAnim;

typedef struct {
    /* 0x00 */ s32 opcode; // -10

    /* 0x04 */ s32 ignoredOperandA;
    /* 0x08 */ s32 ignoredOperandB;
    /* 0x0C */ s32 ignoredOperandC;
} AnimOpNoopThreeOperands;

typedef struct {
    /* 0x00 */ s32 opcode; // -11

    /* 0x04 */ s32 priority;
} AnimOpSetLayerPriority;

typedef struct {
    /* 0x00 */ s32 opcode; // -12

    /* 0x04 */ s32 drawRank;
} AnimOpSetDrawOrder;

typedef struct {
    // number of frames this will be displayed
    s32 holdFrames;

    // frameId of this animation that should be displayed
    s32 index;
} AnimOpHoldFrame;

typedef union {
    s32 id;

    ACmd_Colors colors;
    ACmd_Look look;
    AnimOpRewind rewind;
    AnimOpTerminate terminate;
    AnimOpPlaySound playSound;
    AnimOpAddHitbox addHitbox;
    AnimOpShiftSprite shiftSprite;
    AnimOpNoopTwoOperands noopTwo;
    AnimOpSwitchAnim switchAnim;
    AnimOpNoopThreeOperands noopThree;
    AnimOpSetLayerPriority setPriority;
    AnimOpSetDrawOrder setDrawOrder;

    AnimOpHoldFrame holdFrame;
} AnimOpRecord;

u32 NumFmt_DecimalToBcd(u16 num);

#endif // INC_ANIMATION_COMMANDS_H
