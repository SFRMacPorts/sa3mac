#ifndef INC_CONSTANTS_ANIM_COMMANDS_H
#define INC_CONSTANTS_ANIM_COMMANDS_H

#define ANIMATION_CMD_TILES         -1
#define ANIMATION_CMD_PALETTE       -2
#define ANIMATION_CMD_JUMP_BACK     -3
#define ANIMATION_CMD_END           -4
#define ANIMATION_CMD_PLAY_SOUND    -5
#define ANIMATION_CMD_HITBOX        -6
#define ANIMATION_CMD_TRANSLATE     -7
#define ANIMATION_CMD_8             -8
#define ANIMATION_CMD_CHANGE_ANIM   -9
#define ANIMATION_CMD_SKIP3_WORDS   -10
#define ANIMATION_CMD_SET_PRIORITY  -11
#define ANIMATION_CMD_SET_OAM_ORDER -12
#define ANIMATION_CMD_SHOW_FRAME    -13

#define ANIM_TABLE_LENGTH 1133

#define ANIM_LOAD_TILES(index, count)         ANIMATION_CMD_TILES, index, count,
#define ANIM_LOAD_PALETTE(num, count, offset) ANIMATION_CMD_PALETTE, num, (((u16)count << 0) | ((u16)offset << 16)),
#define ANIM_LOOP_BACK(offset)           ANIMATION_CMD_JUMP_BACK, offset,
#define ANIM_FINISH()                       ANIMATION_CMD_END,
#define ANIM_SOUND(id)              ANIMATION_CMD_PLAY_SOUND, id,
#define ANIM_SET_HITBOX(index, left, top, right, bottom)                                                                                            \
    ANIMATION_CMD_HITBOX, index, (((left & 0xFFFF) << 0) | ((top & 0xFFFF) << 16)), (((right & 0xFFFF) << 0) | ((bottom & 0xFFFF) << 16)),
#define ANIM_NUDGE(x, y)               ANIMATION_CMD_TRANSLATE, (((u16)x << 0) | ((u16)y << 16)),
#define ANIM_SKIP2(a, b)                   ANIMATION_CMD_8, a, b,
#define ANIM_SWITCH(anim, variant)    ANIMATION_CMD_CHANGE_ANIM, (((u16)anim << 0) | ((u16)variant << 16)),
#define ANIM_SKIP3(a, b, c)               ANIMATION_CMD_SKIP3_WORDS, a, b, c,
#define ANIM_SET_PRIO(prio)            ANIMATION_CMD_SET_PRIORITY, prio,
#define ANIM_SET_OAM_ORDER(a)                     ANIMATION_CMD_SET_OAM_ORDER, a,
#define ANIM_FRAME(duration, frameId) duration, frameId,

#if (defined(__BYTE_ORDER__) && (__BYTE_ORDER__ == __ORDER_BIG_ENDIAN__))
#undef ANIM_LOAD_PALETTE
#undef ANIM_NUDGE
#undef ANIM_SWITCH
#define ANIM_LOAD_PALETTE(num, count, offset) ANIMATION_CMD_PALETTE, num, (((u16)count << 16) | ((u16)offset << 0)),
#define ANIM_NUDGE(x, y)            ANIMATION_CMD_TRANSLATE, (((u16)x << 16) | ((u16)y << 0)),
#define ANIM_SWITCH(anim, variant) ANIMATION_CMD_CHANGE_ANIM, (((u16)anim << 16) | ((u16)variant << 0)),
#endif

#endif
