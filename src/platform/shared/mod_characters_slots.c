#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "global.h"
#include "core.h"
#include "constants/move_states.h"
#include "platform/shared/grow_list.h"
#include "mod_characters_internal.h"
#include "platform/shared/sprite_store.h"

/*
 * Animation slots, effect slots, collision shape names, per-move slot/shape requirements,
 * and state <-> slot mapping tables.
 */

enum { GATE_NONE, GATE_ALL, GATE_CHAR, GATE_NOT_CHAR, GATE_FLAGS };

typedef struct {
    bool8 used;
    s16 slot;           /* the slot this state shows */
    bool8 codeSetsAnim; /* the code that enters the state sets the animation and variant (the old table's -1) */
    u8 gameVariant;
    const char *game;   /* the game's animation of a character-specific state, NULL for a shared state */
    u8 gate;            /* which characters some C path can put in the state (ModChar_ForEachRequiredSlot) */
    u32 gateArg;
    u32 gateValue;
} ModCharStateInfo;

/* Every animation state (PlayerActor.charFlags.anim0, PlayerAnimStateId) and the slot it shows; replaces
 * kPlayerStateAnims. `game` is the game's animation of a character-specific state (the one it showed
 * before slots): ModChar_SlotState picks, among a slot's states, the one whose game animation the
 * character names, so a vanilla character gets exactly its old state number. Generated from the old
 * table by the Step 3C3 audit (scratchpad slots_final.json). */
static const ModCharStateInfo kStates[PAS_TOTAL] = {
    [0] = { TRUE, MOD_SLOT_IDLE, FALSE, 0, NULL, GATE_ALL, 0, 0 },
    [1] = { TRUE, MOD_SLOT_LOOK_UP, FALSE, 0, NULL, GATE_ALL, 0, 0 },
    [2] = { TRUE, MOD_SLOT_LOOK_DOWN, FALSE, 0, NULL, GATE_ALL, 0, 0 },
    [3] = { TRUE, MOD_SLOT_TAG_ACTION_HOLD, FALSE, 0, NULL, GATE_ALL, 0, 0 },
    [4] = { TRUE, MOD_SLOT_TAG_ACTION_HOLD_LOOK_UP, FALSE, 0, NULL, GATE_ALL, 0, 0 },
    [5] = { TRUE, MOD_SLOT_TAG_ACTION_HOLD_LOOK_DOWN, FALSE, 0, NULL, GATE_ALL, 0, 0 },
    [6] = { TRUE, MOD_SLOT_AWAIT_INPUT_A, FALSE, 0, NULL, GATE_ALL, 0, 0 },
    [7] = { TRUE, MOD_SLOT_AWAIT_INPUT_B, FALSE, 0, NULL, GATE_ALL, 0, 0 },
    [8] = { TRUE, MOD_SLOT_RUN, FALSE, 0, NULL, GATE_ALL, 0, 0 },
    [9] = { TRUE, MOD_SLOT_TAG_ACTION_RUN, FALSE, 0, NULL, GATE_ALL, 0, 0 },
    [10] = { TRUE, MOD_SLOT_SPIN_DASH, FALSE, 0, NULL, GATE_ALL, 0, 0 },
    [11] = { TRUE, MOD_SLOT_SPIN_NEUTRAL, FALSE, 0, NULL, GATE_ALL, 0, 0 },
    [12] = { TRUE, MOD_SLOT_TURN, FALSE, 0, NULL, GATE_ALL, 0, 0 },
    [13] = { TRUE, MOD_SLOT_PLY_013, FALSE, 0, NULL, GATE_ALL, 0, 0 },
    [14] = { TRUE, MOD_SLOT_PLY_014, FALSE, 0, NULL, GATE_ALL, 0, 0 },
    [16] = { TRUE, MOD_SLOT_BRAKE, FALSE, 0, NULL, GATE_ALL, 0, 0 },
    [17] = { TRUE, MOD_SLOT_BRAKE_SLIDING, FALSE, 0, NULL, GATE_ALL, 0, 0 },
    [18] = { TRUE, MOD_SLOT_BRAKE_TAG_ACTION, FALSE, 0, NULL, GATE_ALL, 0, 0 },
    [19] = { TRUE, MOD_SLOT_SPIN_JUMP_A, FALSE, 0, NULL, GATE_ALL, 0, 0 },
    [20] = { TRUE, MOD_SLOT_SPIN_JUMP_B, FALSE, 0, NULL, GATE_ALL, 0, 0 },
    [21] = { TRUE, MOD_SLOT_JUMP_TAG_ACTION, FALSE, 0, NULL, GATE_ALL, 0, 0 },
    [24] = { TRUE, MOD_SLOT_FALL, FALSE, 0, NULL, GATE_ALL, 0, 0 },
    [33] = { TRUE, MOD_SLOT_PUSH, FALSE, 0, NULL, GATE_ALL, 0, 0 },
    [34] = { TRUE, MOD_SLOT_EDGE_FORWARD, FALSE, 0, NULL, GATE_ALL, 0, 0 },
    [35] = { TRUE, MOD_SLOT_EDGE_BACKWARD, FALSE, 0, NULL, GATE_ALL, 0, 0 },
    [36] = { TRUE, MOD_SLOT_BREATHE, FALSE, 0, NULL, GATE_ALL, 0, 0 },
    [91] = { TRUE, MOD_SLOT_PIGGY_BACK, FALSE, 0, NULL, GATE_ALL, 0, 0 },
    [92] = { TRUE, MOD_SLOT_HANGING, FALSE, 0, NULL, GATE_ALL, 0, 0 },
    [93] = { TRUE, MOD_SLOT_HANGING_TURN, FALSE, 0, NULL, GATE_ALL, 0, 0 },
    [98] = { TRUE, MOD_SLOT_COMMAND_CHEESE, FALSE, 0, NULL, GATE_NONE, 0, 0 },
    [99] = { TRUE, MOD_SLOT_COMMAND_CHEESE_AIR, FALSE, 0, NULL, GATE_NONE, 0, 0 },
    [100] = { TRUE, MOD_SLOT_COMMAND_CHEESE_AIR_2, FALSE, 0, NULL, GATE_NONE, 0, 0 },
    [101] = { TRUE, MOD_SLOT_UPPER_SPIN, FALSE, 0, NULL, GATE_ALL, 0, 0 },
    [102] = { TRUE, MOD_SLOT_HIT, FALSE, 0, NULL, GATE_ALL, 0, 0 },
    [103] = { TRUE, MOD_SLOT_DIED, FALSE, 0, NULL, GATE_ALL, 0, 0 },
    [108] = { TRUE, MOD_SLOT_JUMP, FALSE, 0, NULL, GATE_ALL, 0, 0 },
    [109] = { TRUE, MOD_SLOT_CORKSCREW_RUN, FALSE, 0, NULL, GATE_ALL, 0, 0 },
    [110] = { TRUE, MOD_SLOT_DASH_RING, FALSE, 0, NULL, GATE_ALL, 0, 0 },
    [111] = { TRUE, MOD_SLOT_GRINDING_NEUTRAL, FALSE, 0, NULL, GATE_ALL, 0, 0 },
    [120] = { TRUE, MOD_SLOT_ROTATING_HANDLE_A, FALSE, 0, NULL, GATE_ALL, 0, 0 },
    [121] = { TRUE, MOD_SLOT_ROTATING_HANDLE_B, FALSE, 0, NULL, GATE_ALL, 0, 0 },
    [122] = { TRUE, MOD_SLOT_HANDLE_HANGING, FALSE, 0, NULL, GATE_ALL, 0, 0 },
    [127] = { TRUE, MOD_SLOT_BOUNCE_CAPSULE_TOP, FALSE, 0, NULL, GATE_ALL, 0, 0 },
    [129] = { TRUE, MOD_SLOT_CORKSCREW_RUN_2, FALSE, 0, NULL, GATE_ALL, 0, 0 },
    [133] = { TRUE, MOD_SLOT_POLE_DANCE, FALSE, 0, NULL, GATE_ALL, 0, 0 },
    [136] = { TRUE, MOD_SLOT_ICE_SLIDE, FALSE, 0, NULL, GATE_ALL, 0, 0 },
    [137] = { TRUE, MOD_SLOT_UNKNOWN_137, FALSE, 0, NULL, GATE_ALL, 0, 0 },
    [138] = { TRUE, MOD_SLOT_FALL_GRIP, FALSE, 0, NULL, GATE_ALL, 0, 0 },
    [139] = { TRUE, MOD_SLOT_HIT_2, FALSE, 0, NULL, GATE_ALL, 0, 0 },
    [140] = { TRUE, MOD_SLOT_HANGING_2, FALSE, 0, NULL, GATE_ALL, 0, 0 },
    [141] = { TRUE, MOD_SLOT_IDLE_3, FALSE, 0, NULL, GATE_ALL, 0, 0 },
    [142] = { TRUE, MOD_SLOT_BARREL_HANG, FALSE, 0, NULL, GATE_ALL, 0, 0 },
    [143] = { TRUE, MOD_SLOT_FROZEN, FALSE, 0, NULL, GATE_ALL, 0, 0 },
    [144] = { TRUE, MOD_SLOT_SP_STAGE_PILOT, FALSE, 0, NULL, GATE_ALL, 0, 0 },
    [150] = { TRUE, MOD_SLOT_SP_STAGE_TRIPPING_2, FALSE, 0, NULL, GATE_ALL, 0, 0 },
    [157] = { TRUE, MOD_SLOT_STAGE_CLEAR_NEUTRAL, FALSE, 0, NULL, GATE_ALL, 0, 0 },
    [158] = { TRUE, MOD_SLOT_STAGE_CLEAR_GOLD, FALSE, 0, NULL, GATE_ALL, 0, 0 },
    [162] = { TRUE, MOD_SLOT_SNAP, FALSE, 0, NULL, GATE_ALL, 0, 0 },
    [163] = { TRUE, MOD_SLOT_OMOCHAO_PICK_UP, FALSE, 0, NULL, GATE_ALL, 0, 0 },
    [164] = { TRUE, MOD_SLOT_OMOCHAO_PICK_SIT_DOWN, FALSE, 0, NULL, GATE_ALL, 0, 0 },
    [165] = { TRUE, MOD_SLOT_ATK_NEUTRAL_A, FALSE, 0, "sonic.atk_neutral_a", GATE_NONE, 0, 0 },
    [166] = { TRUE, MOD_SLOT_ATK_NEUTRAL_B, FALSE, 0, "sonic.atk_neutral_b", GATE_NONE, 0, 0 },
    [167] = { TRUE, MOD_SLOT_ATK_AIR, FALSE, 0, "sonic.atk_air", GATE_NONE, 0, 0 },
    [168] = { TRUE, MOD_SLOT_ATK_PIKO_PIKO, FALSE, 0, "sonic.atk_piko_piko", GATE_NONE, 0, 0 },
    [169] = { TRUE, MOD_SLOT_TRICK_SIDE, FALSE, 0, "sonic.trick_side", GATE_NONE, 0, 0 },
    [170] = { TRUE, MOD_SLOT_TRICK_DOWN, FALSE, 0, "sonic.trick_down", GATE_NONE, 0, 0 },
    [171] = { TRUE, MOD_SLOT_JUMP_DASH, FALSE, 0, "sonic.jump_dash", GATE_NONE, 0, 0 },
    [172] = { TRUE, MOD_SLOT_UPPER_DASH, FALSE, 0, "sonic.upper_dash", GATE_NONE, 0, 0 },
    [173] = { TRUE, MOD_SLOT_TRICK_UP, FALSE, 0, "sonic.trick_up", GATE_NONE, 0, 0 },
    [174] = { TRUE, MOD_SLOT_THROW, FALSE, 0, "sonic.throw", GATE_NONE, 0, 0 },
    [175] = { TRUE, MOD_SLOT_GLIDING_ATOP, FALSE, 0, "sonic.gliding_atop", GATE_NONE, 0, 0 },
    [176] = { TRUE, MOD_SLOT_GLIDING_ATOP_TURN, TRUE, 0, "sonic.gliding_atop_turn", GATE_NONE, 0, 0 },
    [177] = { TRUE, MOD_SLOT_GRINDING_2, FALSE, 0, "sonic.grinding_2", GATE_CHAR, CHARACTER_SONIC, 0 },
    [179] = { TRUE, MOD_SLOT_GRINDING_2_SPIN, FALSE, 0, "sonic.grinding_2_spin", GATE_CHAR, CHARACTER_SONIC, 0 },
    [180] = { TRUE, MOD_SLOT_ATK_NEUTRAL_A, FALSE, 0, "cream.atk_neutral_a", GATE_NONE, 0, 0 },
    [181] = { TRUE, MOD_SLOT_ATK_NEUTRAL_B, FALSE, 0, "cream.atk_neutral_b", GATE_NONE, 0, 0 },
    [182] = { TRUE, MOD_SLOT_NULL_40, FALSE, 0, "cream.null_40", GATE_NONE, 0, 0 },
    [183] = { TRUE, MOD_SLOT_NULL_41, FALSE, 0, "cream.null_41", GATE_NONE, 0, 0 },
    [184] = { TRUE, MOD_SLOT_ATK_PIKO_PIKO, FALSE, 0, "cream.atk_piko_piko", GATE_NONE, 0, 0 },
    [185] = { TRUE, MOD_SLOT_ATK_AIR, FALSE, 0, "cream.atk_air", GATE_NONE, 0, 0 },
    [186] = { TRUE, MOD_SLOT_ATK_AIR_2, FALSE, 0, "cream.atk_air_2", GATE_NONE, 0, 0 },
    [187] = { TRUE, MOD_SLOT_GROUND_POUND, FALSE, 0, "cream.ground_pound", GATE_NONE, 0, 0 },
    [188] = { TRUE, MOD_SLOT_FLY, FALSE, 0, "cream.fly", GATE_NONE, 0, 0 },
    [189] = { TRUE, MOD_SLOT_FLY_1, FALSE, 1, "cream.fly", GATE_NONE, 0, 0 },
    [190] = { TRUE, MOD_SLOT_FLY_EXHAUSTED, FALSE, 0, "cream.fly_exhausted", GATE_NONE, 0, 0 },
    [191] = { TRUE, MOD_SLOT_FLY_CANCEL, FALSE, 0, "cream.fly_cancel", GATE_NONE, 0, 0 },
    [192] = { TRUE, MOD_SLOT_UMBRELLA_GLIDE, FALSE, 0, "cream.umbrella_glide", GATE_NONE, 0, 0 },
    [193] = { TRUE, MOD_SLOT_SWIM_FLOAT, FALSE, 0, "cream.swim_float", GATE_FLAGS, 0x80000, 0x80000 },
    [194] = { TRUE, MOD_SLOT_SWIM_FLOAT_TURN, FALSE, 0, "cream.swim_float_turn", GATE_FLAGS, 0x80000, 0x80000 },
    [195] = { TRUE, MOD_SLOT_SWIM_FLOAT_LOOK_UP, FALSE, 0, "cream.swim_float_look_up", GATE_FLAGS, 0x80000, 0x80000 },
    [196] = { TRUE, MOD_SLOT_SWIM_FLOAT_MOVE, FALSE, 0, "cream.swim_float_move", GATE_FLAGS, 0x80000, 0x80000 },
    [197] = { TRUE, MOD_SLOT_TRICK_UP, FALSE, 0, "cream.trick_up", GATE_NONE, 0, 0 },
    [198] = { TRUE, MOD_SLOT_TRICK_SIDE, FALSE, 0, "cream.trick_side", GATE_NONE, 0, 0 },
    [199] = { TRUE, MOD_SLOT_THROW, FALSE, 0, "cream.throw", GATE_NONE, 0, 0 },
    [200] = { TRUE, MOD_SLOT_GLIDING_ATOP, FALSE, 0, "cream.gliding_atop", GATE_NONE, 0, 0 },
    [201] = { TRUE, MOD_SLOT_GLIDING_ATOP_TURN, TRUE, 0, "cream.gliding_atop_turn", GATE_NONE, 0, 0 },
    [202] = { TRUE, MOD_SLOT_ATK_NEUTRAL_A, FALSE, 0, "tails.atk_neutral_a", GATE_NONE, 0, 0 },
    [203] = { TRUE, MOD_SLOT_ATK_NEUTRAL_B, FALSE, 0, "tails.atk_neutral_b", GATE_NONE, 0, 0 },
    [204] = { TRUE, MOD_SLOT_ATK_PIKO_PIKO, FALSE, 0, "tails.atk_piko_piko", GATE_NONE, 0, 0 },
    [205] = { TRUE, MOD_SLOT_ATK_AIR, FALSE, 0, "tails.atk_air", GATE_NONE, 0, 0 },
    [206] = { TRUE, MOD_SLOT_FLY, FALSE, 0, "tails.fly", GATE_CHAR, CHARACTER_TAILS, 0 },
    [207] = { TRUE, MOD_SLOT_FLY_TURN, FALSE, 0, "tails.fly_turn", GATE_CHAR, CHARACTER_TAILS, 0 },
    [208] = { TRUE, MOD_SLOT_FLY_EXHAUSTED, FALSE, 0, "tails.fly_exhausted", GATE_CHAR, CHARACTER_TAILS, 0 },
    [209] = { TRUE, MOD_SLOT_UNNAMED_29, FALSE, 0, "tails.unnamed_29", GATE_CHAR, CHARACTER_TAILS, 0 },
    [210] = { TRUE, MOD_SLOT_UNNAMED_29_1, FALSE, 1, "tails.unnamed_29", GATE_CHAR, CHARACTER_TAILS, 0 },
    [211] = { TRUE, MOD_SLOT_NULL_30, FALSE, 0, "tails.null_30", GATE_CHAR, CHARACTER_TAILS, 0 },
    [212] = { TRUE, MOD_SLOT_NULL_31, FALSE, 0, "tails.null_31", GATE_CHAR, CHARACTER_TAILS, 0 },
    [213] = { TRUE, MOD_SLOT_NULL_32, FALSE, 0, "tails.null_32", GATE_CHAR, CHARACTER_TAILS, 0 },
    [214] = { TRUE, MOD_SLOT_SWIM, FALSE, 0, "tails.swim", GATE_CHAR, CHARACTER_TAILS, 0 },
    [215] = { TRUE, MOD_SLOT_FLY_CHANGE_DIR, FALSE, 0, "tails.fly_change_dir", GATE_CHAR, CHARACTER_TAILS, 0 },
    [216] = { TRUE, MOD_SLOT_FLY_EXHAUSTED_2, FALSE, 0, "tails.fly_exhausted_2", GATE_CHAR, CHARACTER_TAILS, 0 },
    [217] = { TRUE, MOD_SLOT_SWIM_DASH, FALSE, 0, "tails.swim_dash", GATE_CHAR, CHARACTER_TAILS, 0 },
    [218] = { TRUE, MOD_SLOT_SWIM_TURN, FALSE, 0, "tails.swim_turn", GATE_CHAR, CHARACTER_TAILS, 0 },
    [219] = { TRUE, MOD_SLOT_TRICK_UP, FALSE, 0, "tails.trick_up", GATE_NONE, 0, 0 },
    [220] = { TRUE, MOD_SLOT_TRICK_SIDE, FALSE, 0, "tails.trick_side", GATE_NONE, 0, 0 },
    [221] = { TRUE, MOD_SLOT_TRICK_DOWN, FALSE, 0, "tails.trick_down", GATE_NONE, 0, 0 },
    [222] = { TRUE, MOD_SLOT_NULL_85, FALSE, 0, "tails.null_85", GATE_CHAR, CHARACTER_TAILS, 0 },
    [223] = { TRUE, MOD_SLOT_THROW, FALSE, 0, "tails.throw", GATE_NONE, 0, 0 },
    [224] = { TRUE, MOD_SLOT_GLIDING_ATOP, FALSE, 0, "tails.gliding_atop", GATE_NONE, 0, 0 },
    [225] = { TRUE, MOD_SLOT_GLIDING_ATOP_TURN, TRUE, 0, "tails.gliding_atop_turn", GATE_NONE, 0, 0 },
    [226] = { TRUE, MOD_SLOT_ATK_NEUTRAL_A, FALSE, 0, "knuckles.atk_neutral_a", GATE_NONE, 0, 0 },
    [227] = { TRUE, MOD_SLOT_ATK_NEUTRAL_B, FALSE, 0, "knuckles.atk_neutral_b", GATE_NONE, 0, 0 },
    [229] = { TRUE, MOD_SLOT_DRILL_CLAW, FALSE, 0, "knuckles.drill_claw", GATE_NONE, 0, 0 },
    [230] = { TRUE, MOD_SLOT_ATK_PIKO_PIKO, FALSE, 0, "knuckles.atk_piko_piko", GATE_NONE, 0, 0 },
    [231] = { TRUE, MOD_SLOT_GLIDE, FALSE, 0, "knuckles.glide", GATE_CHAR, CHARACTER_KNUCKLES, 0 },
    [232] = { TRUE, MOD_SLOT_GLIDE_TURN, TRUE, 0, "knuckles.glide_turn", GATE_CHAR, CHARACTER_KNUCKLES, 0 },
    [233] = { TRUE, MOD_SLOT_GLIDE_LAND, FALSE, 0, "knuckles.glide_land", GATE_CHAR, CHARACTER_KNUCKLES, 0 },
    [234] = { TRUE, MOD_SLOT_GLIDE_GROUND_SLIDE, FALSE, 0, "knuckles.glide_ground_slide", GATE_CHAR, CHARACTER_KNUCKLES, 0 },
    [235] = { TRUE, MOD_SLOT_ATK_AIR_PUNCH_1, FALSE, 1, "knuckles.atk_air_punch", GATE_NONE, 0, 0 },
    [236] = { TRUE, MOD_SLOT_ATK_AIR_PUNCH, FALSE, 0, "knuckles.atk_air_punch", GATE_NONE, 0, 0 },
    [237] = { TRUE, MOD_SLOT_KNUCKLEHEAD, FALSE, 0, "knuckles.knucklehead", GATE_NONE, 0, 0 },
    [238] = { TRUE, MOD_SLOT_WALL_ATTACH, FALSE, 0, "knuckles.wall_attach", GATE_CHAR, CHARACTER_KNUCKLES, 0 },
    [239] = { TRUE, MOD_SLOT_WALL_CLIMB_2, FALSE, 2, "knuckles.wall_climb", GATE_CHAR, CHARACTER_KNUCKLES, 0 },
    [240] = { TRUE, MOD_SLOT_SWIM_FLOAT, FALSE, 0, "knuckles.swim_float", GATE_FLAGS, 0x100000, 0x100000 },
    [241] = { TRUE, MOD_SLOT_SWIM_FLOAT_TURN, FALSE, 0, "knuckles.swim_float_turn", GATE_FLAGS, 0x100000, 0x100000 },
    [242] = { TRUE, MOD_SLOT_SWIM_FLOAT_LOOK_UP, FALSE, 0, "knuckles.swim_float_look_up", GATE_FLAGS, 0x100000, 0x100000 },
    [243] = { TRUE, MOD_SLOT_SWIM_MOVE, FALSE, 0, "knuckles.swim_move", GATE_NONE, 0, 0 },
    [244] = { TRUE, MOD_SLOT_WALL_SPIN_DASH, FALSE, 0, "knuckles.wall_spin_dash", GATE_CHAR, CHARACTER_KNUCKLES, 0 },
    [245] = { TRUE, MOD_SLOT_WALL_CLIMB_3, FALSE, 3, "knuckles.wall_climb", GATE_CHAR, CHARACTER_KNUCKLES, 0 },
    [246] = { TRUE, MOD_SLOT_OUTLIER_SPIN, FALSE, 0, "knuckles.outlier_spin", GATE_CHAR, CHARACTER_KNUCKLES, 0 },
    [247] = { TRUE, MOD_SLOT_SPIN_DASH_CHARGE, FALSE, 0, "amy.spin_dash_charge", GATE_FLAGS, 0x6, 0x6 },
    [248] = { TRUE, MOD_SLOT_LEAP, FALSE, 0, "amy.leap", GATE_FLAGS, 0x6, 0x4 },
    [249] = { TRUE, MOD_SLOT_AWAIT_INPUT_AMY_HEARTS, FALSE, 0, "amy.await_input_amy_hearts", GATE_CHAR, CHARACTER_AMY, 0 },
    [250] = { TRUE, MOD_SLOT_RUN_2, FALSE, 0, "amy.run_2", GATE_CHAR, CHARACTER_AMY, 0 },
    [251] = { TRUE, MOD_SLOT_IDLE_2, FALSE, 0, "amy.idle_2", GATE_CHAR, CHARACTER_AMY, 0 },
    [253] = { TRUE, MOD_SLOT_AIR_DASH, FALSE, 0, "amy.air_dash", GATE_NONE, 0, 0 },
    [254] = { TRUE, MOD_SLOT_ATK_PIKO_PIKO, FALSE, 0, "amy.atk_piko_piko", GATE_NONE, 0, 0 },
    [255] = { TRUE, MOD_SLOT_BIG_HAMMER_ATTACK, FALSE, 0, "amy.big_hammer_attack", GATE_NONE, 0, 0 },
    [256] = { TRUE, MOD_SLOT_TRICK_DOWN, FALSE, 0, "amy.trick_down", GATE_NONE, 0, 0 },
    [257] = { TRUE, MOD_SLOT_TRIP_DASH, FALSE, 0, "amy.trip_dash", GATE_FLAGS, 0x6, 0x4 },
    [258] = { TRUE, MOD_SLOT_NULL_74, FALSE, 0, "amy.null_74", GATE_NONE, 0, 0 },
    [259] = { TRUE, MOD_SLOT_ATK_AIR, FALSE, 0, "amy.atk_air", GATE_NONE, 0, 0 },
    [260] = { TRUE, MOD_SLOT_ATK_PIKO_PIKO_AIR, FALSE, 0, "amy.atk_piko_piko_air", GATE_NONE, 0, 0 },
    [261] = { TRUE, MOD_SLOT_UNNAMED_29, FALSE, 0, "amy.unnamed_29", GATE_NONE, 0, 0 },
    [262] = { TRUE, MOD_SLOT_NULL_31, FALSE, 0, "amy.null_31", GATE_NONE, 0, 0 },
    [263] = { TRUE, MOD_SLOT_TRICK_UP, FALSE, 0, "amy.trick_up", GATE_NONE, 0, 0 },
    [264] = { TRUE, MOD_SLOT_TRICK_SIDE, FALSE, 0, "amy.trick_side", GATE_NONE, 0, 0 },
    [265] = { TRUE, MOD_SLOT_THROW, FALSE, 0, "amy.throw", GATE_NONE, 0, 0 },
    [266] = { TRUE, MOD_SLOT_GLIDING_ATOP, FALSE, 0, "amy.gliding_atop", GATE_NONE, 0, 0 },
    [267] = { TRUE, MOD_SLOT_GLIDING_ATOP_TURN, TRUE, 0, "amy.gliding_atop_turn", GATE_NONE, 0, 0 },
    [268] = { TRUE, MOD_SLOT_ATK_PIKO_PIKO, FALSE, 0, "amy.atk_piko_piko", GATE_CHAR, CHARACTER_AMY, 0 },
    [269] = { TRUE, MOD_SLOT_NULL_86, FALSE, 0, "amy.null_86", GATE_CHAR, CHARACTER_AMY, 0 },
    [270] = { TRUE, MOD_SLOT_SUPER_SONIC_MOVE_0, FALSE, 2, "super_sonic_moves", GATE_CHAR, CHARACTER_SONIC, 0 },
    [271] = { TRUE, MOD_SLOT_SUPER_SONIC_MOVE_1, FALSE, 1, "super_sonic_moves", GATE_CHAR, CHARACTER_SONIC, 0 },
    [272] = { TRUE, MOD_SLOT_SUPER_SONIC_MOVE_2, FALSE, 3, "super_sonic_moves", GATE_CHAR, CHARACTER_SONIC, 0 },
    [273] = { TRUE, MOD_SLOT_SUPER_SONIC_MOVE_3, FALSE, 0, "super_sonic_moves", GATE_CHAR, CHARACTER_SONIC, 0 },
    [274] = { TRUE, MOD_SLOT_SUPER_SONIC_MOVE_4, FALSE, 6, "super_sonic_moves", GATE_CHAR, CHARACTER_SONIC, 0 },
    [275] = { TRUE, MOD_SLOT_SUPER_SONIC_MOVE_5, FALSE, 14, "super_sonic_moves", GATE_CHAR, CHARACTER_SONIC, 0 },
    [276] = { TRUE, MOD_SLOT_SUPER_SONIC_MOVE_6, FALSE, 18, "super_sonic_moves", GATE_CHAR, CHARACTER_SONIC, 0 },
    [277] = { TRUE, MOD_SLOT_SUPER_SONIC_MOVE_7, FALSE, 10, "super_sonic_moves", GATE_CHAR, CHARACTER_SONIC, 0 },
    [278] = { TRUE, MOD_SLOT_SUPER_SONIC_MOVE_8, FALSE, 4, "super_sonic_moves", GATE_CHAR, CHARACTER_SONIC, 0 },
    [279] = { TRUE, MOD_SLOT_SUPER_SONIC_MOVE_9, FALSE, 8, "super_sonic_moves", GATE_CHAR, CHARACTER_SONIC, 0 },
    [280] = { TRUE, MOD_SLOT_SUPER_SONIC_MOVE_10, FALSE, 16, "super_sonic_moves", GATE_CHAR, CHARACTER_SONIC, 0 },
    [281] = { TRUE, MOD_SLOT_SUPER_SONIC_MOVE_11, FALSE, 12, "super_sonic_moves", GATE_CHAR, CHARACTER_SONIC, 0 },
    [282] = { TRUE, MOD_SLOT_SUPER_SONIC_MOVE_12, FALSE, 7, "super_sonic_moves", GATE_CHAR, CHARACTER_SONIC, 0 },
    [283] = { TRUE, MOD_SLOT_SUPER_SONIC_MOVE_13, FALSE, 15, "super_sonic_moves", GATE_CHAR, CHARACTER_SONIC, 0 },
    [284] = { TRUE, MOD_SLOT_SUPER_SONIC_MOVE_14, FALSE, 19, "super_sonic_moves", GATE_CHAR, CHARACTER_SONIC, 0 },
    [285] = { TRUE, MOD_SLOT_SUPER_SONIC_MOVE_15, FALSE, 11, "super_sonic_moves", GATE_CHAR, CHARACTER_SONIC, 0 },
    [286] = { TRUE, MOD_SLOT_SUPER_SONIC_MOVE_16, FALSE, 5, "super_sonic_moves", GATE_CHAR, CHARACTER_SONIC, 0 },
    [287] = { TRUE, MOD_SLOT_SUPER_SONIC_MOVE_17, FALSE, 9, "super_sonic_moves", GATE_CHAR, CHARACTER_SONIC, 0 },
    [288] = { TRUE, MOD_SLOT_SUPER_SONIC_MOVE_18, FALSE, 17, "super_sonic_moves", GATE_CHAR, CHARACTER_SONIC, 0 },
    [289] = { TRUE, MOD_SLOT_SUPER_SONIC_MOVE_19, FALSE, 13, "super_sonic_moves", GATE_CHAR, CHARACTER_SONIC, 0 },
    [290] = { TRUE, MOD_SLOT_SUPER_SONIC_TAG_ACTION_0, FALSE, 0, "super_sonic_tag_action_hold", GATE_CHAR, CHARACTER_SONIC, 0 },
    [291] = { TRUE, MOD_SLOT_SUPER_SONIC_TAG_ACTION_1, FALSE, 1, "super_sonic_tag_action_hold", GATE_CHAR, CHARACTER_SONIC, 0 },
    [292] = { TRUE, MOD_SLOT_SUPER_SONIC_PARALYSED, FALSE, 0, "super_sonic_paralysed", GATE_CHAR, CHARACTER_SONIC, 0 },
    [293] = { TRUE, MOD_SLOT_SUPER_SONIC_TRANSFORMATION_0, FALSE, 0, "sonic_to_super_sonic", GATE_CHAR, CHARACTER_SONIC, 0 },
    [294] = { TRUE, MOD_SLOT_SUPER_SONIC_TRANSFORMATION_1, FALSE, 1, "sonic_to_super_sonic", GATE_CHAR, CHARACTER_SONIC, 0 },
    [295] = { TRUE, MOD_SLOT_SUPER_SONIC_TRANSFORMATION_2, FALSE, 2, "sonic_to_super_sonic", GATE_CHAR, CHARACTER_SONIC, 0 },
    [296] = { TRUE, MOD_SLOT_SUPER_SONIC_TRANSFORMATION_3, FALSE, 3, "sonic_to_super_sonic", GATE_CHAR, CHARACTER_SONIC, 0 },
    [297] = { TRUE, MOD_SLOT_SUPER_SONIC_TRANSFORMATION_4, FALSE, 4, "sonic_to_super_sonic", GATE_CHAR, CHARACTER_SONIC, 0 },
    [298] = { TRUE, MOD_SLOT_SUPER_SONIC_TRANSFORMATION_5, FALSE, 5, "sonic_to_super_sonic", GATE_CHAR, CHARACTER_SONIC, 0 },
    [299] = { TRUE, MOD_SLOT_SUPER_SONIC_TRANSFORMATION_6, FALSE, 6, "sonic_to_super_sonic", GATE_CHAR, CHARACTER_SONIC, 0 },
    [300] = { TRUE, MOD_SLOT_NEO_EGGMOBILE_A, FALSE, 0, "neo_eggmobile", GATE_CHAR, CHARACTER_TAILS, 0 },
    [301] = { TRUE, MOD_SLOT_NEO_EGGMOBILE_B, FALSE, 2, "neo_eggmobile", GATE_CHAR, CHARACTER_TAILS, 0 },
    [302] = { TRUE, MOD_SLOT_NEO_EGGMOBILE_C, FALSE, 3, "neo_eggmobile", GATE_CHAR, CHARACTER_TAILS, 0 },
    [304] = { TRUE, MOD_SLOT_NEO_EGGMOBILE_E, FALSE, 4, "neo_eggmobile", GATE_CHAR, CHARACTER_TAILS, 0 },
    [305] = { TRUE, MOD_SLOT_NEO_EGGMOBILE_F, FALSE, 0, "neo_eggmobile", GATE_CHAR, CHARACTER_TAILS, 0 },
    [307] = { TRUE, MOD_SLOT_NEO_EGGMOBILE_H, FALSE, 0, "neo_eggmobile", GATE_CHAR, CHARACTER_TAILS, 0 },
};

/* The slots each named vanilla move shows (every state its C code and the states it hands on to set). */
static const int kMoveSlots_amy_air_dash[] = { MOD_SLOT_AIR_DASH };
static const int kMoveSlots_amy_air_hang_jump[] = { MOD_SLOT_UNNAMED_29 };
static const int kMoveSlots_amy_float_fall[] = { MOD_SLOT_NULL_31 };
static const int kMoveSlots_amy_hammer_attack[] = { MOD_SLOT_BIG_HAMMER_ATTACK };
static const int kMoveSlots_amy_hammer_attack_air[] = { MOD_SLOT_ATK_AIR };
static const int kMoveSlots_amy_hammer_dive[] = { MOD_SLOT_TRICK_DOWN };
static const int kMoveSlots_amy_hammer_jump[] = { MOD_SLOT_NULL_74 };
static const int kMoveSlots_amy_hammer_spin_air[] = { MOD_SLOT_ATK_PIKO_PIKO_AIR };
static const int kMoveSlots_cream_cheese_attack[] = { MOD_SLOT_ATK_NEUTRAL_A, MOD_SLOT_ATK_NEUTRAL_B, MOD_SLOT_NULL_40, MOD_SLOT_NULL_41 };
static const int kMoveSlots_cream_cheese_attack_air[] = { MOD_SLOT_ATK_AIR, MOD_SLOT_ATK_AIR_2 };
static const int kMoveSlots_cream_cheese_attack_air_alt[] = { MOD_SLOT_ATK_AIR, MOD_SLOT_ATK_AIR_2 };
static const int kMoveSlots_cream_cheese_attack_air_variant_c[] = { MOD_SLOT_ATK_AIR, MOD_SLOT_ATK_AIR_2 };
static const int kMoveSlots_cream_cheese_attack_alt[] = { MOD_SLOT_ATK_NEUTRAL_A, MOD_SLOT_ATK_NEUTRAL_B, MOD_SLOT_NULL_40, MOD_SLOT_NULL_41 };
static const int kMoveSlots_cream_cheese_attack_variant_c[] = { MOD_SLOT_ATK_NEUTRAL_A, MOD_SLOT_ATK_NEUTRAL_B, MOD_SLOT_NULL_40, MOD_SLOT_NULL_41 };
static const int kMoveSlots_cream_fly[] = { MOD_SLOT_FLY, MOD_SLOT_FLY_1, MOD_SLOT_FLY_EXHAUSTED, MOD_SLOT_FLY_CANCEL };
static const int kMoveSlots_cream_umbrella_glide[] = { MOD_SLOT_FLY_CANCEL, MOD_SLOT_UMBRELLA_GLIDE };
static const int kMoveSlots_knuckles_climb[] = { MOD_SLOT_SPIN_JUMP_B, MOD_SLOT_FALL, MOD_SLOT_JUMP, MOD_SLOT_GLIDE_LAND, MOD_SLOT_WALL_CLIMB_2, MOD_SLOT_WALL_SPIN_DASH, MOD_SLOT_WALL_CLIMB_3 };
static const int kMoveSlots_knuckles_drill_claw[] = { MOD_SLOT_DRILL_CLAW };
static const int kMoveSlots_knuckles_glide[] = { MOD_SLOT_IDLE, MOD_SLOT_SPIN_JUMP_B, MOD_SLOT_FALL, MOD_SLOT_JUMP, MOD_SLOT_GLIDE, MOD_SLOT_GLIDE_TURN, MOD_SLOT_GLIDE_LAND, MOD_SLOT_GLIDE_GROUND_SLIDE, MOD_SLOT_WALL_ATTACH, MOD_SLOT_WALL_CLIMB_2, MOD_SLOT_WALL_SPIN_DASH, MOD_SLOT_WALL_CLIMB_3 };
static const int kMoveSlots_knuckles_knucklehead[] = { MOD_SLOT_KNUCKLEHEAD };
static const int kMoveSlots_knuckles_punch[] = { MOD_SLOT_ATK_NEUTRAL_A };
static const int kMoveSlots_knuckles_rising_punch[] = { MOD_SLOT_IDLE, MOD_SLOT_SPIN_JUMP_B, MOD_SLOT_FALL, MOD_SLOT_JUMP, MOD_SLOT_GLIDE, MOD_SLOT_GLIDE_TURN, MOD_SLOT_GLIDE_LAND, MOD_SLOT_GLIDE_GROUND_SLIDE, MOD_SLOT_ATK_AIR_PUNCH_1, MOD_SLOT_ATK_AIR_PUNCH, MOD_SLOT_WALL_ATTACH, MOD_SLOT_WALL_CLIMB_2, MOD_SLOT_WALL_SPIN_DASH, MOD_SLOT_WALL_CLIMB_3 };
static const int kMoveSlots_knuckles_swim[] = { MOD_SLOT_IDLE, MOD_SLOT_SPIN_JUMP_B, MOD_SLOT_FALL, MOD_SLOT_JUMP, MOD_SLOT_GLIDE_TURN, MOD_SLOT_GLIDE_LAND, MOD_SLOT_GLIDE_GROUND_SLIDE, MOD_SLOT_WALL_ATTACH, MOD_SLOT_WALL_CLIMB_2, MOD_SLOT_SWIM_MOVE, MOD_SLOT_WALL_SPIN_DASH, MOD_SLOT_WALL_CLIMB_3 };
static const int kMoveSlots_knuckles_uppercut[] = { MOD_SLOT_ATK_NEUTRAL_B };
static const int kMoveSlots_shared_air_spin[] = { MOD_SLOT_SPIN_JUMP_A, MOD_SLOT_SPIN_JUMP_B };
static const int kMoveSlots_shared_cheese_lent_air[] = { MOD_SLOT_COMMAND_CHEESE_AIR_2 };
static const int kMoveSlots_shared_cheese_lent_ground[] = { MOD_SLOT_COMMAND_CHEESE, MOD_SLOT_COMMAND_CHEESE_AIR };
static const int kMoveSlots_shared_homing_attack[] = { MOD_SLOT_SPIN_JUMP_B };
static const int kMoveSlots_sonic_air_attack[] = { MOD_SLOT_ATK_AIR };
static const int kMoveSlots_sonic_air_dash[] = { MOD_SLOT_JUMP_DASH };
static const int kMoveSlots_sonic_bound_attack[] = { MOD_SLOT_TRICK_DOWN };
static const int kMoveSlots_sonic_skid_attack[] = { MOD_SLOT_ATK_NEUTRAL_A };
static const int kMoveSlots_sonic_skid_attack_strong[] = { MOD_SLOT_ATK_NEUTRAL_B };
static const int kMoveSlots_sonic_somersault[] = { MOD_SLOT_ATK_NEUTRAL_A };
static const int kMoveSlots_sonic_trick_up[] = { MOD_SLOT_UPPER_DASH };
static const int kMoveSlots_tails_air_attack[] = { MOD_SLOT_SPIN_JUMP_B, MOD_SLOT_ATK_AIR };
static const int kMoveSlots_tails_attack_fly[] = { MOD_SLOT_FALL, MOD_SLOT_FLY, MOD_SLOT_FLY_TURN, MOD_SLOT_FLY_EXHAUSTED, MOD_SLOT_UNNAMED_29, MOD_SLOT_UNNAMED_29_1, MOD_SLOT_NULL_30, MOD_SLOT_NULL_31, MOD_SLOT_NULL_32, MOD_SLOT_SWIM, MOD_SLOT_FLY_CHANGE_DIR, MOD_SLOT_FLY_EXHAUSTED_2, MOD_SLOT_SWIM_DASH, MOD_SLOT_SWIM_TURN };
static const int kMoveSlots_tails_fly[] = { MOD_SLOT_FALL, MOD_SLOT_FLY, MOD_SLOT_FLY_TURN, MOD_SLOT_FLY_EXHAUSTED, MOD_SLOT_UNNAMED_29, MOD_SLOT_UNNAMED_29_1, MOD_SLOT_NULL_30, MOD_SLOT_NULL_31, MOD_SLOT_NULL_32, MOD_SLOT_SWIM, MOD_SLOT_FLY_CHANGE_DIR, MOD_SLOT_FLY_EXHAUSTED_2, MOD_SLOT_SWIM_DASH, MOD_SLOT_SWIM_TURN };
static const int kMoveSlots_tails_high_fly[] = { MOD_SLOT_FALL, MOD_SLOT_FLY, MOD_SLOT_FLY_TURN, MOD_SLOT_FLY_EXHAUSTED, MOD_SLOT_UNNAMED_29, MOD_SLOT_UNNAMED_29_1, MOD_SLOT_NULL_30, MOD_SLOT_NULL_31, MOD_SLOT_NULL_32, MOD_SLOT_SWIM, MOD_SLOT_FLY_CHANGE_DIR, MOD_SLOT_FLY_EXHAUSTED_2, MOD_SLOT_SWIM_DASH, MOD_SLOT_SWIM_TURN };
static const int kMoveSlots_tails_hover[] = { MOD_SLOT_FALL, MOD_SLOT_FLY, MOD_SLOT_FLY_TURN, MOD_SLOT_FLY_EXHAUSTED, MOD_SLOT_UNNAMED_29, MOD_SLOT_UNNAMED_29_1, MOD_SLOT_NULL_30, MOD_SLOT_NULL_31, MOD_SLOT_NULL_32, MOD_SLOT_SWIM, MOD_SLOT_FLY_CHANGE_DIR, MOD_SLOT_FLY_EXHAUSTED_2, MOD_SLOT_SWIM_DASH, MOD_SLOT_SWIM_TURN };
static const int kMoveSlots_tails_swim[] = { MOD_SLOT_FALL, MOD_SLOT_FLY, MOD_SLOT_FLY_TURN, MOD_SLOT_FLY_EXHAUSTED, MOD_SLOT_UNNAMED_29, MOD_SLOT_UNNAMED_29_1, MOD_SLOT_NULL_30, MOD_SLOT_NULL_31, MOD_SLOT_NULL_32, MOD_SLOT_SWIM, MOD_SLOT_FLY_CHANGE_DIR, MOD_SLOT_FLY_EXHAUSTED_2, MOD_SLOT_SWIM_DASH, MOD_SLOT_SWIM_TURN };
static const int kMoveSlots_tails_swim_dash[] = { MOD_SLOT_FALL, MOD_SLOT_FLY, MOD_SLOT_FLY_TURN, MOD_SLOT_FLY_EXHAUSTED, MOD_SLOT_UNNAMED_29, MOD_SLOT_UNNAMED_29_1, MOD_SLOT_NULL_30, MOD_SLOT_NULL_31, MOD_SLOT_NULL_32, MOD_SLOT_SWIM, MOD_SLOT_FLY_CHANGE_DIR, MOD_SLOT_FLY_EXHAUSTED_2, MOD_SLOT_SWIM_DASH, MOD_SLOT_SWIM_TURN };
static const int kMoveSlots_tails_tail_spin[] = { MOD_SLOT_ATK_NEUTRAL_B };
static const int kMoveSlots_tails_tail_swipe[] = { MOD_SLOT_ATK_NEUTRAL_A };
static const struct { const char *move; const int *slots; int count; } kMoveSlots[] = {
    { "amy.air_dash", kMoveSlots_amy_air_dash, ARRAY_COUNT(kMoveSlots_amy_air_dash) },
    { "amy.air_hang_jump", kMoveSlots_amy_air_hang_jump, ARRAY_COUNT(kMoveSlots_amy_air_hang_jump) },
    { "amy.air_trick_up", NULL, 0 },
    { "amy.float_fall", kMoveSlots_amy_float_fall, ARRAY_COUNT(kMoveSlots_amy_float_fall) },
    { "amy.hammer_attack", kMoveSlots_amy_hammer_attack, ARRAY_COUNT(kMoveSlots_amy_hammer_attack) },
    { "amy.hammer_attack_air", kMoveSlots_amy_hammer_attack_air, ARRAY_COUNT(kMoveSlots_amy_hammer_attack_air) },
    { "amy.hammer_dive", kMoveSlots_amy_hammer_dive, ARRAY_COUNT(kMoveSlots_amy_hammer_dive) },
    { "amy.hammer_jump", kMoveSlots_amy_hammer_jump, ARRAY_COUNT(kMoveSlots_amy_hammer_jump) },
    { "amy.hammer_spin_air", kMoveSlots_amy_hammer_spin_air, ARRAY_COUNT(kMoveSlots_amy_hammer_spin_air) },
    { "amy.trick_neutral", NULL, 0 },
    { "cream.cheese_attack", kMoveSlots_cream_cheese_attack, ARRAY_COUNT(kMoveSlots_cream_cheese_attack) },
    { "cream.cheese_attack_air", kMoveSlots_cream_cheese_attack_air, ARRAY_COUNT(kMoveSlots_cream_cheese_attack_air) },
    { "cream.cheese_attack_air_alt", kMoveSlots_cream_cheese_attack_air_alt, ARRAY_COUNT(kMoveSlots_cream_cheese_attack_air_alt) },
    { "cream.cheese_attack_air_variant_c", kMoveSlots_cream_cheese_attack_air_variant_c, ARRAY_COUNT(kMoveSlots_cream_cheese_attack_air_variant_c) },
    { "cream.cheese_attack_alt", kMoveSlots_cream_cheese_attack_alt, ARRAY_COUNT(kMoveSlots_cream_cheese_attack_alt) },
    { "cream.cheese_attack_variant_c", kMoveSlots_cream_cheese_attack_variant_c, ARRAY_COUNT(kMoveSlots_cream_cheese_attack_variant_c) },
    { "cream.fly", kMoveSlots_cream_fly, ARRAY_COUNT(kMoveSlots_cream_fly) },
    { "cream.trick_down", NULL, 0 },
    { "cream.trick_forward", NULL, 0 },
    { "cream.trick_up", NULL, 0 },
    { "cream.umbrella_glide", kMoveSlots_cream_umbrella_glide, ARRAY_COUNT(kMoveSlots_cream_umbrella_glide) },
    { "knuckles.climb", kMoveSlots_knuckles_climb, ARRAY_COUNT(kMoveSlots_knuckles_climb) },
    { "knuckles.drill_claw", kMoveSlots_knuckles_drill_claw, ARRAY_COUNT(kMoveSlots_knuckles_drill_claw) },
    { "knuckles.glide", kMoveSlots_knuckles_glide, ARRAY_COUNT(kMoveSlots_knuckles_glide) },
    { "knuckles.knucklehead", kMoveSlots_knuckles_knucklehead, ARRAY_COUNT(kMoveSlots_knuckles_knucklehead) },
    { "knuckles.punch", kMoveSlots_knuckles_punch, ARRAY_COUNT(kMoveSlots_knuckles_punch) },
    { "knuckles.rising_punch", kMoveSlots_knuckles_rising_punch, ARRAY_COUNT(kMoveSlots_knuckles_rising_punch) },
    { "knuckles.swim", kMoveSlots_knuckles_swim, ARRAY_COUNT(kMoveSlots_knuckles_swim) },
    { "knuckles.uppercut", kMoveSlots_knuckles_uppercut, ARRAY_COUNT(kMoveSlots_knuckles_uppercut) },
    { "shared.air_spin", kMoveSlots_shared_air_spin, ARRAY_COUNT(kMoveSlots_shared_air_spin) },
    { "shared.cheese_lent_air", kMoveSlots_shared_cheese_lent_air, ARRAY_COUNT(kMoveSlots_shared_cheese_lent_air) },
    { "shared.cheese_lent_ground", kMoveSlots_shared_cheese_lent_ground, ARRAY_COUNT(kMoveSlots_shared_cheese_lent_ground) },
    { "shared.homing_attack", kMoveSlots_shared_homing_attack, ARRAY_COUNT(kMoveSlots_shared_homing_attack) },
    { "shared.tag_attack", NULL, 0 },
    { "sonic.air_attack", kMoveSlots_sonic_air_attack, ARRAY_COUNT(kMoveSlots_sonic_air_attack) },
    { "sonic.air_dash", kMoveSlots_sonic_air_dash, ARRAY_COUNT(kMoveSlots_sonic_air_dash) },
    { "sonic.air_trick_up", NULL, 0 },
    { "sonic.bound_attack", kMoveSlots_sonic_bound_attack, ARRAY_COUNT(kMoveSlots_sonic_bound_attack) },
    { "sonic.skid_attack", kMoveSlots_sonic_skid_attack, ARRAY_COUNT(kMoveSlots_sonic_skid_attack) },
    { "sonic.skid_attack_strong", kMoveSlots_sonic_skid_attack_strong, ARRAY_COUNT(kMoveSlots_sonic_skid_attack_strong) },
    { "sonic.somersault", kMoveSlots_sonic_somersault, ARRAY_COUNT(kMoveSlots_sonic_somersault) },
    { "sonic.trick_neutral", NULL, 0 },
    { "sonic.trick_up", kMoveSlots_sonic_trick_up, ARRAY_COUNT(kMoveSlots_sonic_trick_up) },
    { "tails.air_attack", kMoveSlots_tails_air_attack, ARRAY_COUNT(kMoveSlots_tails_air_attack) },
    { "tails.attack_fly", kMoveSlots_tails_attack_fly, ARRAY_COUNT(kMoveSlots_tails_attack_fly) },
    { "tails.fly", kMoveSlots_tails_fly, ARRAY_COUNT(kMoveSlots_tails_fly) },
    { "tails.high_fly", kMoveSlots_tails_high_fly, ARRAY_COUNT(kMoveSlots_tails_high_fly) },
    { "tails.hover", kMoveSlots_tails_hover, ARRAY_COUNT(kMoveSlots_tails_hover) },
    { "tails.swim", kMoveSlots_tails_swim, ARRAY_COUNT(kMoveSlots_tails_swim) },
    { "tails.swim_dash", kMoveSlots_tails_swim_dash, ARRAY_COUNT(kMoveSlots_tails_swim_dash) },
    { "tails.tail_spin", kMoveSlots_tails_tail_spin, ARRAY_COUNT(kMoveSlots_tails_tail_spin) },
    { "tails.tail_swipe", kMoveSlots_tails_tail_swipe, ARRAY_COUNT(kMoveSlots_tails_tail_swipe) },
    { "tails.trick_forward", NULL, 0 },
    { "tails.trick_up", NULL, 0 },
};

/* Slots some C shows outside the state table: { slot, gate, arg } (GATE_NONE: only compared). */
static const struct {
    s16 slot;
    u8 gate;
    u8 arg;
} kExtraSlots[] = {
    { MOD_SLOT_LANDING_TAG_ACTION, GATE_ALL, 0 },  /* the tag-action jump's landing (PlayerAnim_UpdateJumpPhase) */
    { MOD_SLOT_HANGING_TURN, GATE_ALL, 0 },        /* hanging turn while carried by flying partner */
    { MOD_SLOT_THROW, GATE_ALL, 0 },               /* thrown by a partner (Knuckles' tag action) */
    { MOD_SLOT_GLIDING_ATOP, GATE_ALL, 0 },        /* riding a gliding partner */
    { MOD_SLOT_GLIDING_ATOP_TURN, GATE_ALL, 0 },   /* riding a gliding partner as it turns */
    { MOD_SLOT_SPIN_ATTACK_3, GATE_NONE, 0 },      /* compared only */
    { MOD_SLOT_LIMBS, GATE_CHAR, CHARACTER_CREAM },          /* the limb sprite (Cream's ears, PlayerAnim_InitLimbsSprite) */
    { MOD_SLOT_LIMBS, GATE_CHAR, CHARACTER_TAILS },          /* the limb sprite (Tails' tails) */
    { MOD_SLOT_BOSS_CLEAR, GATE_ALL, 0 },          /* the boss-clear scene (stage_clear_results.c; it picks the variant) */
};

static const char *const kBuiltinSlotNames[MOD_CHAR_SLOT_BUILTIN_COUNT] = {
#define MOD_CHAR_SLOT_NAME_(e, n) n,
    MOD_CHAR_SLOT_LIST(MOD_CHAR_SLOT_NAME_)
#undef MOD_CHAR_SLOT_NAME_
};
static const char *const kBuiltinEffectNames[MOD_CHAR_EFFECT_BUILTIN_COUNT] = { "tag", "hearts", "air_attack", "bound_attack" };

/* The names the moves add (LIMITS_PLAN.md Kind A: lists that grow while folders load, up to 65,535 in
 * all, each with a name index; frozen when the game starts), and what each Lua move declared. */
typedef struct {
    char name[MOD_CHAR_SLOT_NAME_LEN];
} SlotName;
typedef struct {
    char name[MOD_CHAR_SHAPE_NAME_LEN];
} ShapeName;
typedef struct {
    char move[MOD_CHAR_MOVE_ID_LEN];
    int *slots; /* as many as the move lists (Kind B) */
    int count;
} LuaMoveSlots;
typedef struct {
    char move[MOD_CHAR_MOVE_ID_LEN];
    ShapeName *shapes; /* as many as the move lists (Kind B) */
    int count;
} LuaMoveShapes;

static GrowList sAddedSlots;      /* SlotName */
static GrowList sAddedEffects;    /* SlotName */
static GrowList sAddedShapeNames; /* ShapeName */
static GrowList sLuaMoveSlots;    /* LuaMoveSlots */
static GrowList sLuaMoveShapes;   /* LuaMoveShapes */
static NameIndex sSlotIndex, sEffectIndex, sShapeNameIndex, sMoveSlotsIndex, sMoveShapesIndex;
#define sAddedSlotCount      ((int)sAddedSlots.count)
#define sAddedEffectCount    ((int)sAddedEffects.count)
#define sAddedShapeNameCount ((int)sAddedShapeNames.count)
#define sLuaMoveSlotCount    ((int)sLuaMoveSlots.count)
#define sLuaMoveShapeCount   ((int)sLuaMoveShapes.count)
#define LUA_MOVE_SLOTS(i)    GROW_LIST_AT(&sLuaMoveSlots, LuaMoveSlots, (i))
#define LUA_MOVE_SHAPES(i)   GROW_LIST_AT(&sLuaMoveShapes, LuaMoveShapes, (i))
static s16 sStateGameAnim[PAS_TOTAL]; /* kStates[].game resolved; -2 not yet */
static bool8 sStateGameResolved = FALSE;

/* ---------- Collision shapes (Step 3C2) ---------- */
static const char *const kBuiltinShapeNames[MOD_CHAR_SHAPE_BUILTIN_COUNT] = {
#define MOD_CHAR_SHAPE_NAME_(e, n) n,
    MOD_CHAR_SHAPE_LIST(MOD_CHAR_SHAPE_NAME_)
#undef MOD_CHAR_SHAPE_NAME_
};

static const char *SlotNameOf(void *ud, u32 i)
{
    (void)ud;
    return ModChar_SlotName((int)i);
}
static const char *EffectNameOf(void *ud, u32 i)
{
    (void)ud;
    return ModChar_EffectName((int)i);
}
static const char *ShapeNameOf(void *ud, u32 i)
{
    (void)ud;
    return ModChar_ShapeName((int)i);
}
static const char *MoveSlotsNameOf(void *ud, u32 i)
{
    (void)ud;
    return (i < sLuaMoveSlots.count) ? LUA_MOVE_SLOTS(i)->move : "";
}
static const char *MoveShapesNameOf(void *ud, u32 i)
{
    (void)ud;
    return (i < sLuaMoveShapes.count) ? LUA_MOVE_SHAPES(i)->move : "";
}

/* The built-in names go into their indexes (at start and after every reset). */
static void IndexBuiltinNames(void)
{
    for (int i = 0; i < MOD_CHAR_SLOT_BUILTIN_COUNT; i++) {
        NameIndex_Put(&sSlotIndex, kBuiltinSlotNames[i], (u32)i, SlotNameOf, NULL);
    }
    for (int i = 0; i < MOD_CHAR_EFFECT_BUILTIN_COUNT; i++) {
        NameIndex_Put(&sEffectIndex, kBuiltinEffectNames[i], (u32)i, EffectNameOf, NULL);
    }
    for (int i = 0; i < MOD_CHAR_SHAPE_BUILTIN_COUNT; i++) {
        NameIndex_Put(&sShapeNameIndex, kBuiltinShapeNames[i], (u32)i, ShapeNameOf, NULL);
    }
}

void ModCharInternal_FreezeSlots(void)
{
    GrowList_Freeze(&sAddedSlots);
    GrowList_Freeze(&sAddedEffects);
    GrowList_Freeze(&sAddedShapeNames);
    GrowList_Freeze(&sLuaMoveSlots);
    GrowList_Freeze(&sLuaMoveShapes);
}

void ModCharInternal_UnfreezeSlots(void)
{
    sAddedSlots.frozen = sAddedEffects.frozen = sAddedShapeNames.frozen = FALSE;
    sLuaMoveSlots.frozen = sLuaMoveShapes.frozen = FALSE;
}

void ModCharInternal_InitSlots(void)
{
    GrowList_Init(&sAddedSlots, sizeof(SlotName), GROW_LIST_CEILING - MOD_CHAR_SLOT_BUILTIN_COUNT, "animation slots");
    GrowList_Init(&sAddedEffects, sizeof(SlotName), GROW_LIST_CEILING - MOD_CHAR_EFFECT_BUILTIN_COUNT, "effect slots");
    GrowList_Init(&sAddedShapeNames, sizeof(ShapeName), GROW_LIST_CEILING - MOD_CHAR_SHAPE_BUILTIN_COUNT, "collision shape names");
    GrowList_Init(&sLuaMoveSlots, sizeof(LuaMoveSlots), GROW_LIST_CEILING, "moves with their own slots");
    GrowList_Init(&sLuaMoveShapes, sizeof(LuaMoveShapes), GROW_LIST_CEILING, "moves with their own shapes");
    NameIndex_Init(&sSlotIndex);
    NameIndex_Init(&sEffectIndex);
    NameIndex_Init(&sShapeNameIndex);
    NameIndex_Init(&sMoveSlotsIndex);
    NameIndex_Init(&sMoveShapesIndex);
    IndexBuiltinNames();
}

void ModCharInternal_ResetSlots(void)
{
    for (int i = 0; i < sLuaMoveSlotCount; i++) {
        free(LUA_MOVE_SLOTS(i)->slots);
    }
    for (int i = 0; i < sLuaMoveShapeCount; i++) {
        free(LUA_MOVE_SHAPES(i)->shapes);
    }
    GrowList_Clear(&sAddedSlots);
    GrowList_Clear(&sAddedEffects);
    GrowList_Clear(&sAddedShapeNames);
    GrowList_Clear(&sLuaMoveSlots);
    GrowList_Clear(&sLuaMoveShapes);
    NameIndex_Clear(&sSlotIndex);
    NameIndex_Clear(&sEffectIndex);
    NameIndex_Clear(&sShapeNameIndex);
    NameIndex_Clear(&sMoveSlotsIndex);
    NameIndex_Clear(&sMoveShapesIndex);
    IndexBuiltinNames();
    sStateGameResolved = FALSE;
}

static bool32 ValidSlotName(const char *name)
{
    size_t n = (name != NULL) ? strlen(name) : 0;
    if (n == 0 || n >= MOD_CHAR_SLOT_NAME_LEN) {
        return FALSE;
    }
    for (size_t i = 0; i < n; i++) {
        char ch = name[i];
        if (!((ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') || ch == '_')) {
            return FALSE;
        }
    }
    return TRUE;
}

int ModChar_SlotCount(void) { return MOD_CHAR_SLOT_BUILTIN_COUNT + sAddedSlotCount; }

const char *ModChar_SlotName(int slot)
{
    if (slot >= 0 && slot < MOD_CHAR_SLOT_BUILTIN_COUNT) {
        return kBuiltinSlotNames[slot];
    }
    if (slot >= MOD_CHAR_SLOT_BUILTIN_COUNT && slot < ModChar_SlotCount()) {
        return GROW_LIST_AT(&sAddedSlots, SlotName, slot - MOD_CHAR_SLOT_BUILTIN_COUNT)->name;
    }
    return NULL;
}

int ModChar_FindSlot(const char *name)
{
    if (name == NULL) {
        return -1;
    }
    ModCharInternal_EnsureLists();
    return (int)NameIndex_Get(&sSlotIndex, name, SlotNameOf, NULL);
}

int ModChar_AddSlot(const char *name)
{
    int slot = ModChar_FindSlot(name);
    SlotName *n;
    if (slot >= 0) {
        return slot;
    }
    if (!ValidSlotName(name) || (n = (SlotName *)GrowList_Add(&sAddedSlots, NULL, 0)) == NULL) {
        return -1;
    }
    snprintf(n->name, sizeof(n->name), "%s", name);
    slot = ModChar_SlotCount() - 1;
    NameIndex_Put(&sSlotIndex, n->name, (u32)slot, SlotNameOf, NULL);
    return slot;
}

void ModChar_SetMoveSlots(const char *moveId, const int *slots, int count)
{
    LuaMoveSlots *m;
    int i;
    if (moveId == NULL || moveId[0] == '\0' || strlen(moveId) >= MOD_CHAR_MOVE_ID_LEN) {
        return;
    }
    ModCharInternal_EnsureLists();
    i = (int)NameIndex_Get(&sMoveSlotsIndex, moveId, MoveSlotsNameOf, NULL);
    if (i < 0) {
        if ((m = (LuaMoveSlots *)GrowList_Add(&sLuaMoveSlots, NULL, 0)) == NULL) {
            return;
        }
        i = sLuaMoveSlotCount - 1;
        snprintf(m->move, sizeof(m->move), "%s", moveId);
        NameIndex_Put(&sMoveSlotsIndex, m->move, (u32)i, MoveSlotsNameOf, NULL);
    }
    m = LUA_MOVE_SLOTS(i);
    free(m->slots);
    m->slots = (count > 0) ? (int *)malloc(sizeof(int) * (size_t)count) : NULL;
    m->count = 0;
    for (int k = 0; m->slots != NULL && k < count; k++) {
        if (slots[k] >= 0 && slots[k] < ModChar_SlotCount()) {
            m->slots[m->count++] = slots[k];
        }
    }
}

int ModChar_EffectCount(void) { return MOD_CHAR_EFFECT_BUILTIN_COUNT + sAddedEffectCount; }

const char *ModChar_EffectName(int effect)
{
    if (effect >= 0 && effect < MOD_CHAR_EFFECT_BUILTIN_COUNT) {
        return kBuiltinEffectNames[effect];
    }
    if (effect >= MOD_CHAR_EFFECT_BUILTIN_COUNT && effect < ModChar_EffectCount()) {
        return GROW_LIST_AT(&sAddedEffects, SlotName, effect - MOD_CHAR_EFFECT_BUILTIN_COUNT)->name;
    }
    return NULL;
}

int ModChar_FindEffect(const char *name)
{
    if (name == NULL) {
        return -1;
    }
    ModCharInternal_EnsureLists();
    return (int)NameIndex_Get(&sEffectIndex, name, EffectNameOf, NULL);
}

int ModChar_AddEffect(const char *name)
{
    int effect = ModChar_FindEffect(name);
    SlotName *n;
    if (effect >= 0) {
        return effect;
    }
    if (!ValidSlotName(name) || (n = (SlotName *)GrowList_Add(&sAddedEffects, NULL, 0)) == NULL) {
        return -1;
    }
    snprintf(n->name, sizeof(n->name), "%s", name);
    effect = ModChar_EffectCount() - 1;
    NameIndex_Put(&sEffectIndex, n->name, (u32)effect, EffectNameOf, NULL);
    return effect;
}

int ModChar_FindShape(const ModCharDef *def, const char *name)
{
    if (def == NULL || name == NULL) {
        return -1;
    }
    for (u32 i = 0; i < def->shapeCount; i++) {
        if (def->shapes[i].used && strcmp(def->shapes[i].name, name) == 0) {
            return (int)i;
        }
    }
    return -1;
}

const ModCharShape *ModChar_ShapeAt(const ModCharDef *def, int idx)
{
    if (def == NULL || idx < 0 || (u32)idx >= def->shapeCount || !def->shapes[idx].used) {
        return NULL;
    }
    return &def->shapes[idx];
}

int ModChar_ShapeNameCount(void) { return MOD_CHAR_SHAPE_BUILTIN_COUNT + sAddedShapeNameCount; }

const char *ModChar_ShapeName(int i)
{
    if (i >= 0 && i < MOD_CHAR_SHAPE_BUILTIN_COUNT) {
        return kBuiltinShapeNames[i];
    }
    if (i >= MOD_CHAR_SHAPE_BUILTIN_COUNT && i < ModChar_ShapeNameCount()) {
        return GROW_LIST_AT(&sAddedShapeNames, ShapeName, i - MOD_CHAR_SHAPE_BUILTIN_COUNT)->name;
    }
    return NULL;
}

int ModChar_FindShapeName(const char *name)
{
    if (name == NULL) {
        return -1;
    }
    ModCharInternal_EnsureLists();
    return (int)NameIndex_Get(&sShapeNameIndex, name, ShapeNameOf, NULL);
}

int ModChar_AddShapeName(const char *name)
{
    int i = ModChar_FindShapeName(name);
    ShapeName *n;
    if (i >= 0) {
        return i;
    }
    if (!ValidSlotName(name) || strlen(name) >= MOD_CHAR_SHAPE_NAME_LEN
        || (n = (ShapeName *)GrowList_Add(&sAddedShapeNames, NULL, 0)) == NULL) {
        return -1;
    }
    snprintf(n->name, sizeof(n->name), "%s", name);
    i = ModChar_ShapeNameCount() - 1;
    NameIndex_Put(&sShapeNameIndex, n->name, (u32)i, ShapeNameOf, NULL);
    return i;
}

void ModChar_SetMoveShapes(const char *moveId, const char *const *shapes, int count)
{
    LuaMoveShapes *m;
    int i;
    if (moveId == NULL || moveId[0] == '\0' || strlen(moveId) >= MOD_CHAR_MOVE_ID_LEN) {
        return;
    }
    ModCharInternal_EnsureLists();
    i = (int)NameIndex_Get(&sMoveShapesIndex, moveId, MoveShapesNameOf, NULL);
    if (i < 0) {
        if ((m = (LuaMoveShapes *)GrowList_Add(&sLuaMoveShapes, NULL, 0)) == NULL) {
            return;
        }
        i = sLuaMoveShapeCount - 1;
        snprintf(m->move, sizeof(m->move), "%s", moveId);
        NameIndex_Put(&sMoveShapesIndex, m->move, (u32)i, MoveShapesNameOf, NULL);
    }
    m = LUA_MOVE_SHAPES(i);
    free(m->shapes);
    m->shapes = (count > 0) ? (ShapeName *)malloc(sizeof(ShapeName) * (size_t)count) : NULL;
    m->count = 0;
    for (int k = 0; m->shapes != NULL && k < count; k++) {
        if (shapes[k] != NULL && ModChar_FindShapeName(shapes[k]) >= 0) {
            snprintf(m->shapes[m->count++].name, MOD_CHAR_SHAPE_NAME_LEN, "%s", shapes[k]);
        }
    }
}

/* The shapes each of the game's moves asks for (the audit of player.c, CHARACTER_LUA_PLAN Step 3C2 item 1):
 * a move lists every shape the code it runs, and the moves it leads into, asks for. The shared moves (every
 * character's) ask only for standing and curled, which every character has. */
static const struct {
    const char *move;
    const char *shapes[2];
} kMoveShapes[] = {
    { "knuckles.glide", { "glide", "climb" } },        /* PlayerKnuckles_InitGlideMotion glide 12x12, wall attach 12x20, ground slide */
    { "knuckles.rising_punch", { "glide", "climb" } }, /* PlayerKnuckles_StateAirPunchRise rises in glide, leads into the glide */
    { "knuckles.swim", { "glide", "climb" } },         /* PlayerKnuckles_StartSwimGlide starts with the glide set-up PlayerKnuckles_InitGlideMotion */
    { "knuckles.climb", { "climb", NULL } },           /* PlayerKnuckles_StateWallClimb climbs and pulls up by the climb box */
};

static void RequireShapesOf(const char *move, void (*fn)(void *ud, const char *shape, const char *moveId), void *ud,
                            const char **done, int *doneCount, int doneMax)
{
    if (move == NULL || move[0] == '\0') {
        return;
    }
    for (int i = 0; i < *doneCount; i++) {
        if (strcmp(done[i], move) == 0) {
            return; /* each move once */
        }
    }
    if (*doneCount < doneMax) {
        done[(*doneCount)++] = move;
    }
    for (size_t i = 0; i < ARRAY_COUNT(kMoveShapes); i++) {
        if (strcmp(kMoveShapes[i].move, move) == 0) {
            for (int k = 0; k < 2; k++) {
                if (kMoveShapes[i].shapes[k] != NULL) {
                    fn(ud, kMoveShapes[i].shapes[k], move);
                }
            }
        }
    }
    {
        int i = (int)NameIndex_Get(&sMoveShapesIndex, move, MoveShapesNameOf, NULL);
        for (int k = 0; i >= 0 && k < LUA_MOVE_SHAPES(i)->count; k++) {
            fn(ud, LUA_MOVE_SHAPES(i)->shapes[k].name, move);
        }
    }
}

void ModChar_ForEachRequiredShape(const ModCharDef *def, void (*fn)(void *ud, const char *shape, const char *moveId), void *ud)
{
    const char *done[64];
    int doneCount = 0;
    const ModCharAbilities *a;
    if (def == NULL || fn == NULL) {
        return;
    }
    ModCharInternal_EnsureLists();
    a = &def->abilities;
    fn(ud, kBuiltinShapeNames[MOD_SHAPE_STANDING], NULL);
    fn(ud, kBuiltinShapeNames[MOD_SHAPE_CURLED], NULL);
    RequireShapesOf(a->moveJumpAir, fn, ud, done, &doneCount, 64);
    RequireShapesOf(a->moveUnderwater, fn, ud, done, &doneCount, 64);
    RequireShapesOf(a->moveUnderwaterAlt, fn, ud, done, &doneCount, 64);
    RequireShapesOf(a->moveAttackGround, fn, ud, done, &doneCount, 64);
    RequireShapesOf(a->moveAttackGroundDown, fn, ud, done, &doneCount, 64);
    RequireShapesOf(a->moveAttackAir, fn, ud, done, &doneCount, 64);
    RequireShapesOf(a->moveAttackAirUp, fn, ud, done, &doneCount, 64);
    RequireShapesOf(a->moveAttackAirDown, fn, ud, done, &doneCount, 64);
    RequireShapesOf(a->moveTrickUp, fn, ud, done, &doneCount, 64);
    RequireShapesOf(a->moveTrickDown, fn, ud, done, &doneCount, 64);
    RequireShapesOf(a->moveTrickNeutral, fn, ud, done, &doneCount, 64);
    for (int i = 0; i < ModChar_InteractionCount(); i++) {
        const ModCharInteraction *e = ModChar_GetInteraction(i);
        if (e == NULL || strcmp(e->owner, def->id) != 0) {
            continue;
        }
        const ModCharInteractionRole *rs[3] = { &e->shared, &e->leader, &e->partner };
        for (int r = 0; r < 3; r++) {
            for (int m = 0; m < MOD_PAIR_MOVE_COUNT; m++) {
                if (rs[r]->hasMove[m]) {
                    RequireShapesOf(rs[r]->moves[m], fn, ud, done, &doneCount, 64);
                }
            }
        }
    }
}

bool32 ModChar_PlayerShape(const PlayerActor *p, const char *name, u16 *w, u16 *h)
{
    const ModCharDef *def = ModChar_GetForPlayer(p);
    int idx = ModChar_FindShape(def, name);
    if (idx < 0) {
        return FALSE;
    }
    if (w != NULL) {
        *w = def->shapes[idx].w;
    }
    if (h != NULL) {
        *h = def->shapes[idx].h;
    }
    return TRUE;
}

int ModChar_StateSlot(int state)
{
    return (state >= 0 && state < PAS_TOTAL && kStates[state].used) ? kStates[state].slot : -1;
}

bool32 ModChar_StateCodeSetsAnim(int state)
{
    return state >= 0 && state < PAS_TOTAL && kStates[state].used && kStates[state].codeSetsAnim;
}

int ModChar_MoveSlots(const char *moveId, const int **slots)
{
    if (moveId == NULL) {
        return -1;
    }
    ModCharInternal_EnsureLists();
    for (size_t i = 0; i < ARRAY_COUNT(kMoveSlots); i++) {
        if (strcmp(kMoveSlots[i].move, moveId) == 0) {
            if (slots != NULL) {
                *slots = kMoveSlots[i].slots;
            }
            return kMoveSlots[i].count;
        }
    }
    {
        int i = (int)NameIndex_Get(&sMoveSlotsIndex, moveId, MoveSlotsNameOf, NULL);
        if (i >= 0) {
            if (slots != NULL) {
                *slots = LUA_MOVE_SLOTS(i)->slots;
            }
            return LUA_MOVE_SLOTS(i)->count;
        }
    }
    return -1;
}

/* Could a C path put a character in engine slot `number` (-1: none of the game's five) in a state of
 * this gate? GATE_FLAGS reads the pair-ability bits declared in the character's own interactions. */
static bool32 GateAllows(const ModCharDef *def, u8 gate, u32 arg, u32 value, int number)
{
    switch (gate) {
        case GATE_ALL:
            return TRUE;
        case GATE_CHAR:
            return number == (int)arg;
        case GATE_NOT_CHAR:
            return number != (int)arg;
        case GATE_FLAGS: {
            if (def == NULL) {
                return FALSE;
            }
            for (int i = 0; i < ModChar_InteractionCount(); i++) {
                const ModCharInteraction *e = ModChar_GetInteraction(i);
                if (e == NULL || strcmp(e->owner, def->id) != 0) {
                    continue;
                }
                const ModCharInteractionRole *rs[3] = { &e->shared, &e->leader, &e->partner };
                for (int r = 0; r < 3; r++) {
                    if (rs[r]->hasAbilityBits && (rs[r]->abilityBits & arg) == value) {
                        return TRUE;
                    }
                }
            }
            return FALSE;
        }
        default:
            return FALSE;
    }
}

typedef struct {
    u8 *seen; /* a bit per slot there is */
    int slotCount;
    void (*fn)(void *ud, int slot, const char *requiredBy);
    void *ud;
} RequiredWalk;

static void Require(RequiredWalk *w, int slot, const char *by)
{
    if (slot < 0 || slot >= w->slotCount || (w->seen[slot >> 3] & (1 << (slot & 7)))) {
        return;
    }
    w->seen[slot >> 3] |= (u8)(1 << (slot & 7));
    w->fn(w->ud, slot, by);
}

static void RequireMove(RequiredWalk *w, const char *move)
{
    const int *slots = NULL;
    int n = (move != NULL && move[0] != '\0') ? ModChar_MoveSlots(move, &slots) : -1;
    for (int i = 0; i < n; i++) {
        Require(w, slots[i], move);
    }
}

void ModChar_ForEachRequiredSlot(const ModCharDef *def, int number, void (*fn)(void *ud, int slot, const char *requiredBy),
                                 void *ud)
{
    RequiredWalk w;
    const ModCharAbilities *a;
    if (def == NULL || fn == NULL) {
        return;
    }
    memset(&w, 0, sizeof(w));
    w.slotCount = ModChar_SlotCount();
    w.seen = (u8 *)calloc((size_t)(w.slotCount + 7) / 8, 1);
    if (w.seen == NULL) {
        return;
    }
    w.fn = fn;
    w.ud = ud;
    a = &def->abilities;
    for (int s = 0; s < PAS_TOTAL; s++) {
        if (kStates[s].used && GateAllows(def, kStates[s].gate, kStates[s].gateArg, kStates[s].gateValue, number)) {
            Require(&w, kStates[s].slot, NULL);
        }
    }
    for (size_t i = 0; i < ARRAY_COUNT(kExtraSlots); i++) {
        if (GateAllows(def, kExtraSlots[i].gate, kExtraSlots[i].arg, 0, number)) {
            Require(&w, kExtraSlots[i].slot, NULL);
        }
    }
    /* the moves its abilities bind (and the moves those enter, listed with them) */
    RequireMove(&w, a->moveJumpAir);
    RequireMove(&w, a->moveUnderwater);
    RequireMove(&w, a->moveUnderwaterAlt);
    RequireMove(&w, a->moveAttackGround);
    RequireMove(&w, a->moveAttackGroundDown);
    RequireMove(&w, a->moveAttackAir);
    RequireMove(&w, a->moveAttackAirUp);
    RequireMove(&w, a->moveAttackAirDown);
    RequireMove(&w, a->moveTrickUp);
    RequireMove(&w, a->moveTrickDown);
    RequireMove(&w, a->moveTrickNeutral);
    for (int i = 0; i < ModChar_InteractionCount(); i++) {
        const ModCharInteraction *e = ModChar_GetInteraction(i);
        if (e == NULL || strcmp(e->owner, def->id) != 0) {
            continue;
        }
        const ModCharInteractionRole *rs[3] = { &e->shared, &e->leader, &e->partner };
        for (int r = 0; r < 3; r++) {
            for (int m = 0; m < MOD_PAIR_MOVE_COUNT; m++) {
                if (rs[r]->hasMove[m]) {
                    RequireMove(&w, rs[r]->moves[m]);
                }
            }
        }
    }
    if (!a->hasAttackCompanion) {
        /* the moves ModChar_SelectGround/AirAttack give a character a Cheese is lent to */
        RequireMove(&w, "shared.cheese_lent_ground");
        RequireMove(&w, "shared.cheese_lent_air");
    }
    /* the slots its ability fields name */
    Require(&w, a->tagStart, "abilities.tag_start");
    Require(&w, a->tagCarryStart, "abilities.tag_carry_start");
    Require(&w, a->tagCarryHold, "abilities.tag_carry_hold");
    Require(&w, a->partnerCarry[0], "abilities.partner_carry");
    Require(&w, a->partnerCarry[1], "abilities.partner_carry");
    Require(&w, a->partnerBoost, "abilities.partner_boost");
    Require(&w, a->partnerFlyLaunch, "abilities.partner_fly_launch");
    Require(&w, a->trickNeutralSlot, "abilities.trick_neutral_slot");
    Require(&w, a->trickUpFollowup, "abilities.trick_up_followup");
    Require(&w, a->trickDownFollowup, "abilities.trick_down_followup");
    for (u32 i = 0; i < a->landResetCount; i++) {
        Require(&w, a->landReset[i], "abilities.land_reset");
    }
    free(w.seen);
}

static void ResolveStateGameAnims(void)
{
    if (sStateGameResolved) {
        return;
    }
    for (int s = 0; s < PAS_TOTAL; s++) {
        sStateGameAnim[s] = (kStates[s].used && kStates[s].game != NULL) ? (s16)SpriteStore_FindAnim(kStates[s].game) : -1;
    }
    sStateGameResolved = TRUE;
}

static s16 SlotStateForRef(int slot, bool32 hasRef, s16 anim, u16 variant)
{
    int shared = -1, first = -1;
    if (slot < 0) {
        return PAS_RESET;
    }
    ResolveStateGameAnims();
    for (int s = 0; s < PAS_TOTAL; s++) {
        if (!kStates[s].used || kStates[s].slot != slot) {
            continue;
        }
        if (hasRef && sStateGameAnim[s] >= 0 && sStateGameAnim[s] == anim
            && (kStates[s].codeSetsAnim || kStates[s].gameVariant == variant)) {
            return (s16)s;
        }
        if (first < 0) {
            first = s;
        }
        if (shared < 0 && s < PAS_SHARED_TOTAL) {
            shared = s;
        }
    }
    return (s16)((shared >= 0) ? shared : first);
}

s16 ModChar_SlotState(int rosterId, int slot)
{
    s16 anim = -1;
    u16 variant = 0;
    bool32 hasRef = ModChar_SlotAnim(rosterId, slot, &anim, &variant);
    return SlotStateForRef(slot, hasRef, anim, variant);
}

s16 ModChar_PlayerSlotState(const PlayerActor *p, int slot)
{
    s16 anim = -1;
    u16 variant = 0;
    bool32 hasRef = ModChar_PlayerSlot(p, slot, &anim, &variant);
    return SlotStateForRef(slot, hasRef, anim, variant);
}

bool32 ModChar_LandResets(const PlayerActor *p, s16 anim0)
{
    const ModCharDef *c = ModChar_GetForPlayer(p);
    if (c == NULL || anim0 < 0) {
        return FALSE;
    }
    for (u32 i = 0; i < c->abilities.landResetCount; i++) {
        if (c->abilities.landReset[i] >= 0 && ModChar_SlotState(ModChar_GetPlayerChar(p), c->abilities.landReset[i]) == anim0) {
            return TRUE;
        }
    }
    return FALSE;
}
