#ifndef GUARD_ANIMATION_COMMANDS_H
#define GUARD_ANIMATION_COMMANDS_H

#include "global.h"
#include "sprite.h"

#define AnimCommandSizeInWords(_structType) ((sizeof(_structType)) / sizeof(s32))

typedef AnimCmdResult (*AnimationCommandFunc)(void *cursor, Sprite *sprite);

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
    /* 0x00 */ s32 cmdId; // -3

    /* 0x04 */ s32 offset;
} ACmd_JumpBack;

typedef struct {
    /* 0x00 */ s32 cmdId; // -4
} ACmd_4;

typedef struct {
    /* 0x00 */ s32 cmdId; // -5

    /* 0x04 */ u16 songId;
} ACmd_PlaySoundEffect;

/* (-6): box `hitbox.index` (0 the hurtbox, 1 the attack box, 2..15 the numbered ones) becomes
 * hitbox.b, 16-bit edges: [-6, index, left | top << 16, right | bottom << 16] (4 words). */
typedef struct {
    /* 0x00 */ s32 cmdId; // -6

    /* 0x04 */ Hitbox hitbox;
} ACmd_Hitbox;

typedef struct {
    /* 0x00 */ s32 cmdId; // -7

    /* 0x04 */ u16 x;
    /* 0x06 */ u16 y;
} ACmd_TranslateSprite;

typedef struct {
    /* 0x00 */ s32 cmdId; // -8

    /* 0x04 */ s32 unk4;
    /* 0x08 */ s32 unk8;
} ACmd_8;

typedef struct {
    /* 0x00 */ s32 cmdId; // -9

    /* 0x04 */ AnimId animId;
    /* 0x06 */ u16 variant;
} ACmd_SetIdAndVariant;

typedef struct {
    /* 0x00 */ s32 cmdId; // -10

    /* 0x04 */ s32 unk4;
    /* 0x08 */ s32 unk8;
    /* 0x0C */ s32 unkC;
} ACmd_10;

typedef struct {
    /* 0x00 */ s32 cmdId; // -11

    /* 0x04 */ s32 priority;
} ACmd_SetSpritePriority;

typedef struct {
    /* 0x00 */ s32 cmdId; // -12

    /* 0x04 */ s32 orderIndex;
} ACmd_SetOamOrder;

typedef struct {
    // number of frames this will be displayed
    s32 delay;

    // frameId of this animation that should be displayed
    s32 index;
} ACmd_ShowFrame;

typedef union {
    s32 id;

    ACmd_Colors colors;
    ACmd_Look look;
    ACmd_JumpBack jump;
    ACmd_4 end;
    ACmd_PlaySoundEffect sfx;
    ACmd_Hitbox _6;
    ACmd_TranslateSprite translate;
    ACmd_8 _8;
    ACmd_SetIdAndVariant setAnimId;
    ACmd_10 _10;
    ACmd_SetSpritePriority _11;
    ACmd_SetOamOrder setOamOrder;

    ACmd_ShowFrame show;
} ACmd;

u32 Base10DigitsToHexNibbles(u16 num);

#endif // GUARD_ANIMATION_COMMANDS_H
