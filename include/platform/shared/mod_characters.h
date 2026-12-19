#ifndef GUARD_PLATFORM_SHARED_MOD_CHARACTERS_H
#define GUARD_PLATFORM_SHARED_MOD_CHARACTERS_H

/*
 * Unified Character Registry & Descriptor.
 *
 * Every character in the engine — the five vanilla characters ("sonic", "cream", "tails",
 * "knuckles", "amy") and all modded characters — is loaded into this registry through the
 * exact same Lua registration API (data/lua/characters/ for vanilla, mods/ for user
 * mods). PlayerActor::charFlags.character stores the 16-bit roster index.
 *
 * Every list here is sized by the content that loads (LIMITS_PLAN.md; LUA_MOD_PLAN rule 14): the roster,
 * the team-up entries, the slot, effect and shape names and the moves' own lists grow while folders load
 * (up to 65,535 each) and are frozen when the game starts (ModLimits_FreezeAll); a character's own
 * tables are sized by what it names, its slot and effect tables once every folder has loaded.
 */

#include "global.h"
#include "core.h"
#include "constants/characters.h"
#include "game/shared/stage/player.h"
#include "platform/shared/mod_audio.h"

#define MOD_CHAR_ID_LEN          64
#define MOD_CHAR_NAME_LEN        24
#define MOD_CHAR_MOVE_ID_LEN     64
#define MOD_CHAR_TEAM_NAME_LEN   64
#define MOD_CHAR_TEAM_DESC_LEN   160
#define MOD_LANG_CODE_LEN        32
#define MOD_CHAR_RING_SPEED_CNT  5
#define MOD_CHAR_SPINDASH_LEVELS 9 /* spindash charge levels 0..8 */

typedef enum {
    MOD_CHAR_HOOK_INIT = 0,        /* (player) once per stage */
    MOD_CHAR_HOOK_UPDATE,          /* (player) every frame */
    MOD_CHAR_HOOK_HURT,            /* (player) when player takes damage (Step 3H) */
    MOD_CHAR_HOOK_DEATH,           /* (player) when player dies (Step 3H) */
    MOD_CHAR_HOOK_RING_GAIN,       /* (player, count, total) when rings are gained (Step 3H) */
    MOD_CHAR_HOOK_RING_LOSS,       /* (player, count) when rings are lost (Step 3H) */
    MOD_CHAR_HOOK_STAGE_CLEAR,     /* (player, level, timer, rings) when stage is cleared (Step 3H) */
    MOD_CHAR_HOOK_COUNT
} ModCharHook;

typedef struct {
    f32 maxSpeed;             /* px/frame (vanilla 7.5) */
    f32 boostSpeed;           /* px/frame (vanilla 10.0) */
    f32 topSpeedMargin;       /* px/frame added to max/boost for qMaxSpeed (vanilla 2.0) */
    f32 accel;                /* px/frame^2 (vanilla 0.046875) */
    f32 decel;                /* px/frame^2 (vanilla 0.25) */
    f32 airAccel;             /* px/frame^2 (default 2 * ground accel) */
    f32 jumpForce;            /* px/frame (vanilla 4.875) */
    f32 underwaterJumpForce;  /* px/frame (vanilla 2.625) */
    f32 gravity;              /* px/frame^2 (vanilla 0.1640625) */
    f32 underwaterGravity;    /* px/frame^2 (vanilla 0.046875) */
    f32 slopeFactor;          /* slope acceleration multiplier (vanilla 3.0 / 32.0 = 0.09375) */
    s16 knockbackX;           /* Q_24_8 */
    s16 knockbackY;           /* Q_24_8 */
    s16 ringAccel[MOD_CHAR_RING_SPEED_CNT]; /* Q_24_8 per ring speed factor 0..4 */
    f32 deathImpulse;         /* px/frame, death bounce in normal air (vanilla 4.875) */
    f32 underwaterDeathImpulse; /* px/frame, death bounce underwater (vanilla 2.625) */
    f32 spindashInitial;      /* px/frame charge on spindash start (vanilla 2.0) */
    f32 spindashTapBoost;     /* px/frame added per jump tap (vanilla 2.0) */
    f32 spindashMax;          /* px/frame charge cap (vanilla 8.0) */
    f32 rollFriction;         /* px/frame^2 lost each frame while rolling (vanilla 8/256) */
    f32 spindashRelease[MOD_CHAR_SPINDASH_LEVELS]; /* px/frame per charge level 0..8 */
    /* Step 3C2 item 10 (the fields 3C left out): */
    f32 friction;                 /* Lua `friction`: px/frame^2 lost each frame on the ground with no direction
                                   * held (vanilla 8 / 256 = 0.03125; Player_ApplyGroundFriction) */
    f32 jumpReleaseCap;           /* Lua `jump_release_cap`: px/frame, the upward speed a jump is cut to when the
                                   * jump button is let go (vanilla 3.0; PlayerState_UncurledJumpRise and the other jump states) */
    f32 underwaterJumpReleaseCap; /* Lua `underwater_jump_release_cap`: the same under water (vanilla 1.5) */
    bool8 hasCustomAccel;
    bool8 hasCustomAirAccel;
    bool8 hasCustomSlope;
} ModCharPhysics;

/* ---------- Animation slots (Step 3C3; CHARACTER_LUA_PLAN rules 9 and 12) ----------
 * A slot is a name ("idle", "run", "glide", "trick_up", a Lua move's "wave"); the engine keeps it as
 * an index. Every character fills its slots from its own file (`animations = { idle = "sonic.idle",
 * spin_neutral = { "sonic.spin_neutral", 1 } }`), and every animation state (PlayerActor.charFlags.anim0)
 * shows a slot of the player's own character. The built-in slots are MOD_CHAR_SLOT_LIST below; a Lua
 * move adds its own (ModChar_AddSlot). Effects are the same for sprites the engine spawns at a
 * player (`effects = { tag = "unnamed.1375", hearts = false }`). */
#define MOD_CHAR_SLOT_NAME_LEN 48
#define MOD_CHAR_SLOT_NONE     (-1)

/* The built-in slots, in index order: X(MOD_SLOT_<NAME>, "<name>"). Their states and who must fill
 * them: scratchpad list in CHARACTER_LUA_PLAN Step 3C3 / docs (ModChar_ForEachRequiredSlot). */
#define MOD_CHAR_SLOT_LIST(X) \
    X(MOD_SLOT_IDLE, "idle") \
    X(MOD_SLOT_LOOK_UP, "look_up") \
    X(MOD_SLOT_LOOK_DOWN, "look_down") \
    X(MOD_SLOT_TAG_ACTION_HOLD, "tag_action_hold") \
    X(MOD_SLOT_TAG_ACTION_HOLD_LOOK_UP, "tag_action_hold_look_up") \
    X(MOD_SLOT_TAG_ACTION_HOLD_LOOK_DOWN, "tag_action_hold_look_down") \
    X(MOD_SLOT_AWAIT_INPUT_A, "await_input_a") \
    X(MOD_SLOT_AWAIT_INPUT_B, "await_input_b") \
    X(MOD_SLOT_RUN, "run") \
    X(MOD_SLOT_TAG_ACTION_RUN, "tag_action_run") \
    X(MOD_SLOT_SPIN_DASH, "spin_dash") \
    X(MOD_SLOT_SPIN_NEUTRAL, "spin_neutral") \
    X(MOD_SLOT_TURN, "turn") \
    X(MOD_SLOT_PLY_013, "ply_013") \
    X(MOD_SLOT_PLY_014, "ply_014") \
    X(MOD_SLOT_BRAKE, "brake") \
    X(MOD_SLOT_BRAKE_SLIDING, "brake_sliding") \
    X(MOD_SLOT_BRAKE_TAG_ACTION, "brake_tag_action") \
    X(MOD_SLOT_SPIN_JUMP_A, "spin_jump_a") \
    X(MOD_SLOT_SPIN_JUMP_B, "spin_jump_b") \
    X(MOD_SLOT_JUMP_TAG_ACTION, "jump_tag_action") \
    X(MOD_SLOT_FALL, "fall") \
    X(MOD_SLOT_PUSH, "push") \
    X(MOD_SLOT_EDGE_FORWARD, "edge_forward") \
    X(MOD_SLOT_EDGE_BACKWARD, "edge_backward") \
    X(MOD_SLOT_BREATHE, "breathe") \
    X(MOD_SLOT_PIGGY_BACK, "piggy_back") \
    X(MOD_SLOT_HANGING, "hanging") \
    X(MOD_SLOT_COMMAND_CHEESE, "command_cheese") \
    X(MOD_SLOT_COMMAND_CHEESE_AIR, "command_cheese_air") \
    X(MOD_SLOT_COMMAND_CHEESE_AIR_2, "command_cheese_air_2") \
    X(MOD_SLOT_UPPER_SPIN, "upper_spin") \
    X(MOD_SLOT_HIT, "hit") \
    X(MOD_SLOT_DIED, "died") \
    X(MOD_SLOT_JUMP, "jump") \
    X(MOD_SLOT_CORKSCREW_RUN, "corkscrew_run") \
    X(MOD_SLOT_DASH_RING, "dash_ring") \
    X(MOD_SLOT_GRINDING_NEUTRAL, "grinding_neutral") \
    X(MOD_SLOT_ROTATING_HANDLE_A, "rotating_handle_a") \
    X(MOD_SLOT_ROTATING_HANDLE_B, "rotating_handle_b") \
    X(MOD_SLOT_HANDLE_HANGING, "handle_hanging") \
    X(MOD_SLOT_BOUNCE_CAPSULE_TOP, "bounce_capsule_top") \
    X(MOD_SLOT_CORKSCREW_RUN_2, "corkscrew_run_2") \
    X(MOD_SLOT_POLE_DANCE, "pole_dance") \
    X(MOD_SLOT_ICE_SLIDE, "ice_slide") \
    X(MOD_SLOT_UNKNOWN_137, "unknown_137") \
    X(MOD_SLOT_FALL_GRIP, "fall_grip") \
    X(MOD_SLOT_HIT_2, "hit_2") \
    X(MOD_SLOT_HANGING_2, "hanging_2") \
    X(MOD_SLOT_IDLE_3, "idle_3") \
    X(MOD_SLOT_BARREL_HANG, "barrel_hang") \
    X(MOD_SLOT_FROZEN, "frozen") \
    X(MOD_SLOT_SP_STAGE_PILOT, "sp_stage_pilot") \
    X(MOD_SLOT_SP_STAGE_TRIPPING_2, "sp_stage_tripping_2") \
    X(MOD_SLOT_STAGE_CLEAR_NEUTRAL, "stage_clear_neutral") \
    X(MOD_SLOT_STAGE_CLEAR_GOLD, "stage_clear_gold") \
    X(MOD_SLOT_SNAP, "snap") \
    X(MOD_SLOT_OMOCHAO_PICK_UP, "omochao_pick_up") \
    X(MOD_SLOT_OMOCHAO_PICK_SIT_DOWN, "omochao_pick_sit_down") \
    X(MOD_SLOT_ATK_NEUTRAL_A, "atk_neutral_a") \
    X(MOD_SLOT_ATK_NEUTRAL_B, "atk_neutral_b") \
    X(MOD_SLOT_ATK_AIR, "atk_air") \
    X(MOD_SLOT_ATK_PIKO_PIKO, "atk_piko_piko") \
    X(MOD_SLOT_TRICK_SIDE, "trick_side") \
    X(MOD_SLOT_TRICK_DOWN, "trick_down") \
    X(MOD_SLOT_JUMP_DASH, "jump_dash") \
    X(MOD_SLOT_UPPER_DASH, "upper_dash") \
    X(MOD_SLOT_TRICK_UP, "trick_up") \
    X(MOD_SLOT_THROW, "throw") \
    X(MOD_SLOT_GLIDING_ATOP, "gliding_atop") \
    X(MOD_SLOT_GLIDING_ATOP_TURN, "gliding_atop_turn") \
    X(MOD_SLOT_GRINDING_2, "grinding_2") \
    X(MOD_SLOT_GRINDING_2_SPIN, "grinding_2_spin") \
    X(MOD_SLOT_NULL_40, "null_40") \
    X(MOD_SLOT_NULL_41, "null_41") \
    X(MOD_SLOT_ATK_AIR_2, "atk_air_2") \
    X(MOD_SLOT_GROUND_POUND, "ground_pound") \
    X(MOD_SLOT_FLY, "fly") \
    X(MOD_SLOT_FLY_1, "fly_1") \
    X(MOD_SLOT_FLY_EXHAUSTED, "fly_exhausted") \
    X(MOD_SLOT_FLY_CANCEL, "fly_cancel") \
    X(MOD_SLOT_UMBRELLA_GLIDE, "umbrella_glide") \
    X(MOD_SLOT_SWIM_FLOAT, "swim_float") \
    X(MOD_SLOT_SWIM_FLOAT_TURN, "swim_float_turn") \
    X(MOD_SLOT_SWIM_FLOAT_LOOK_UP, "swim_float_look_up") \
    X(MOD_SLOT_SWIM_FLOAT_MOVE, "swim_float_move") \
    X(MOD_SLOT_FLY_TURN, "fly_turn") \
    X(MOD_SLOT_UNNAMED_29, "unnamed_29") \
    X(MOD_SLOT_UNNAMED_29_1, "unnamed_29_1") \
    X(MOD_SLOT_NULL_30, "null_30") \
    X(MOD_SLOT_NULL_31, "null_31") \
    X(MOD_SLOT_NULL_32, "null_32") \
    X(MOD_SLOT_SWIM, "swim") \
    X(MOD_SLOT_FLY_CHANGE_DIR, "fly_change_dir") \
    X(MOD_SLOT_FLY_EXHAUSTED_2, "fly_exhausted_2") \
    X(MOD_SLOT_SWIM_DASH, "swim_dash") \
    X(MOD_SLOT_SWIM_TURN, "swim_turn") \
    X(MOD_SLOT_NULL_85, "null_85") \
    X(MOD_SLOT_DRILL_CLAW, "drill_claw") \
    X(MOD_SLOT_GLIDE, "glide") \
    X(MOD_SLOT_GLIDE_TURN, "glide_turn") \
    X(MOD_SLOT_GLIDE_LAND, "glide_land") \
    X(MOD_SLOT_GLIDE_GROUND_SLIDE, "glide_ground_slide") \
    X(MOD_SLOT_ATK_AIR_PUNCH_1, "atk_air_punch_1") \
    X(MOD_SLOT_ATK_AIR_PUNCH, "atk_air_punch") \
    X(MOD_SLOT_KNUCKLEHEAD, "knucklehead") \
    X(MOD_SLOT_WALL_ATTACH, "wall_attach") \
    X(MOD_SLOT_WALL_CLIMB_2, "wall_climb_2") \
    X(MOD_SLOT_SWIM_MOVE, "swim_move") \
    X(MOD_SLOT_WALL_SPIN_DASH, "wall_spin_dash") \
    X(MOD_SLOT_WALL_CLIMB_3, "wall_climb_3") \
    X(MOD_SLOT_OUTLIER_SPIN, "outlier_spin") \
    X(MOD_SLOT_SPIN_DASH_CHARGE, "spin_dash_charge") \
    X(MOD_SLOT_LEAP, "leap") \
    X(MOD_SLOT_AWAIT_INPUT_AMY_HEARTS, "await_input_amy_hearts") \
    X(MOD_SLOT_RUN_2, "run_2") \
    X(MOD_SLOT_IDLE_2, "idle_2") \
    X(MOD_SLOT_AIR_DASH, "air_dash") \
    X(MOD_SLOT_BIG_HAMMER_ATTACK, "big_hammer_attack") \
    X(MOD_SLOT_TRIP_DASH, "trip_dash") \
    X(MOD_SLOT_NULL_74, "null_74") \
    X(MOD_SLOT_ATK_PIKO_PIKO_AIR, "atk_piko_piko_air") \
    X(MOD_SLOT_NULL_86, "null_86") \
    X(MOD_SLOT_SUPER_SONIC_MOVE_0, "super_sonic_move_0") \
    X(MOD_SLOT_SUPER_SONIC_MOVE_1, "super_sonic_move_1") \
    X(MOD_SLOT_SUPER_SONIC_MOVE_2, "super_sonic_move_2") \
    X(MOD_SLOT_SUPER_SONIC_MOVE_3, "super_sonic_move_3") \
    X(MOD_SLOT_SUPER_SONIC_MOVE_4, "super_sonic_move_4") \
    X(MOD_SLOT_SUPER_SONIC_MOVE_5, "super_sonic_move_5") \
    X(MOD_SLOT_SUPER_SONIC_MOVE_6, "super_sonic_move_6") \
    X(MOD_SLOT_SUPER_SONIC_MOVE_7, "super_sonic_move_7") \
    X(MOD_SLOT_SUPER_SONIC_MOVE_8, "super_sonic_move_8") \
    X(MOD_SLOT_SUPER_SONIC_MOVE_9, "super_sonic_move_9") \
    X(MOD_SLOT_SUPER_SONIC_MOVE_10, "super_sonic_move_10") \
    X(MOD_SLOT_SUPER_SONIC_MOVE_11, "super_sonic_move_11") \
    X(MOD_SLOT_SUPER_SONIC_MOVE_12, "super_sonic_move_12") \
    X(MOD_SLOT_SUPER_SONIC_MOVE_13, "super_sonic_move_13") \
    X(MOD_SLOT_SUPER_SONIC_MOVE_14, "super_sonic_move_14") \
    X(MOD_SLOT_SUPER_SONIC_MOVE_15, "super_sonic_move_15") \
    X(MOD_SLOT_SUPER_SONIC_MOVE_16, "super_sonic_move_16") \
    X(MOD_SLOT_SUPER_SONIC_MOVE_17, "super_sonic_move_17") \
    X(MOD_SLOT_SUPER_SONIC_MOVE_18, "super_sonic_move_18") \
    X(MOD_SLOT_SUPER_SONIC_MOVE_19, "super_sonic_move_19") \
    X(MOD_SLOT_SUPER_SONIC_TAG_ACTION_0, "super_sonic_tag_action_0") \
    X(MOD_SLOT_SUPER_SONIC_TAG_ACTION_1, "super_sonic_tag_action_1") \
    X(MOD_SLOT_SUPER_SONIC_PARALYSED, "super_sonic_paralysed") \
    X(MOD_SLOT_SUPER_SONIC_TRANSFORMATION_0, "super_sonic_transformation_0") \
    X(MOD_SLOT_SUPER_SONIC_TRANSFORMATION_1, "super_sonic_transformation_1") \
    X(MOD_SLOT_SUPER_SONIC_TRANSFORMATION_2, "super_sonic_transformation_2") \
    X(MOD_SLOT_SUPER_SONIC_TRANSFORMATION_3, "super_sonic_transformation_3") \
    X(MOD_SLOT_SUPER_SONIC_TRANSFORMATION_4, "super_sonic_transformation_4") \
    X(MOD_SLOT_SUPER_SONIC_TRANSFORMATION_5, "super_sonic_transformation_5") \
    X(MOD_SLOT_SUPER_SONIC_TRANSFORMATION_6, "super_sonic_transformation_6") \
    X(MOD_SLOT_NEO_EGGMOBILE_A, "neo_eggmobile_a") \
    X(MOD_SLOT_NEO_EGGMOBILE_B, "neo_eggmobile_b") \
    X(MOD_SLOT_NEO_EGGMOBILE_C, "neo_eggmobile_c") \
    X(MOD_SLOT_NEO_EGGMOBILE_E, "neo_eggmobile_e") \
    X(MOD_SLOT_NEO_EGGMOBILE_F, "neo_eggmobile_f") \
    X(MOD_SLOT_NEO_EGGMOBILE_H, "neo_eggmobile_h") \
    X(MOD_SLOT_LANDING_TAG_ACTION, "landing_tag_action") \
    X(MOD_SLOT_HANGING_TURN, "hanging_turn") \
    X(MOD_SLOT_SPIN_ATTACK_3, "spin_attack_3") \
    X(MOD_SLOT_LIMBS, "limbs") \
    X(MOD_SLOT_BOSS_CLEAR, "boss_clear")

enum {
#define MOD_CHAR_SLOT_ENUM_(e, n) e,
    MOD_CHAR_SLOT_LIST(MOD_CHAR_SLOT_ENUM_)
#undef MOD_CHAR_SLOT_ENUM_
    MOD_CHAR_SLOT_BUILTIN_COUNT
};
/* An animation and variant: what a slot, an effect or a ui picture of a character shows. */
typedef struct {
    s16 anim;      /* animation id (the sprite store's number of "sonic.idle" ...), -1 none */
    u16 variant;   /* 0..65535 (Lua { id, variant }), as SpriteInstance.variant */
    bool8 set;     /* the file named it (an effect written `false` is set with anim -1) */
} ModCharAnimRef;

/* The engine's own effects, in this order (ModChar_EffectName gives the Lua name). */
enum {
    MOD_CHAR_EFFECT_TAG,           /* "tag": the tag action's charge effect at the player (was tag_effect) */
    MOD_CHAR_EFFECT_HEARTS,        /* "hearts": the picture scattered by the tag action's hammer, the neutral air
                                    * trick and Amy's hammer moves (Amy's "heart"); a character without it
                                    * scatters none */
    MOD_CHAR_EFFECT_AIR_ATTACK,    /* "air_attack": the sprite sonic.air_attack shows beside the player */
    MOD_CHAR_EFFECT_BOUND_ATTACK,  /* "bound_attack": the trail sonic.bound_attack leaves */
    MOD_CHAR_EFFECT_BUILTIN_COUNT
};

typedef struct {
    bool8 canFly;
    bool8 canGlide;
    bool8 canClimb;
    bool8 canAirDash;
    bool8 canHammerBounce;
    bool8 hasAttackCompanion;
    bool8 isSuperCapable;
    bool8 canHomingScan;
    bool8 canGlideTargetScan;
    bool8 canAirTrick;
    bool8 jumpAirAllowUnderwater;
    bool8 jumpAirCancelsTagCharge; /* an air jump press drops the tag charge even with no air action */

    char moveJumpAir[MOD_CHAR_MOVE_ID_LEN];
    char moveUnderwater[MOD_CHAR_MOVE_ID_LEN];
    char moveUnderwaterAlt[MOD_CHAR_MOVE_ID_LEN];
    char moveAttackGround[MOD_CHAR_MOVE_ID_LEN];
    char moveAttackGroundDown[MOD_CHAR_MOVE_ID_LEN];
    char moveAttackAir[MOD_CHAR_MOVE_ID_LEN];
    char moveAttackAirUp[MOD_CHAR_MOVE_ID_LEN];
    char moveAttackAirDown[MOD_CHAR_MOVE_ID_LEN];
    char moveTrickUp[MOD_CHAR_MOVE_ID_LEN];
    char moveTrickDown[MOD_CHAR_MOVE_ID_LEN];
    char moveTrickNeutral[MOD_CHAR_MOVE_ID_LEN];

    /* The slots shared C moves show this character in (slot indices, MOD_CHAR_SLOT_NONE = the Lua
     * value false). The engine turns a slot into the animation state the move sets: the state of
     * that slot whose game animation is the one this character's slot names, else the slot's
     * shared state (ModChar_SlotState). Lua field names in the character file, under `abilities`: */
    s32 tagStart;               /* tag_start: starting a tag attack (shared.tag_attack) */
    s32 tagCarryStart;          /* tag_carry_start: riding a partner who glides off in the tag action (false: none) */
    s32 tagCarryHold;           /* tag_carry_hold: the same while the partner turns (false: none) */
    s32 partnerCarry[2];        /* partner_carry: riding a gliding partner, { gliding, turning } (false: none) */
    s32 partnerBoost;           /* partner_boost: the up air trick's launch (sonic.air_trick_up, amy.air_trick_up) */
    s32 partnerFlyLaunch;       /* partner_fly_launch: the forward air trick (cream/tails.trick_forward) */
    s32 trickNeutralSlot;       /* trick_neutral_slot: the neutral air trick (sonic/amy.trick_neutral) */
    s32 trickUpFollowup;        /* trick_up_followup: after the up trick (cream/tails.trick_up) */
    s32 trickDownFollowup;      /* trick_down_followup: after the down trick (cream.trick_down) */
    /* land_reset: states that land as a plain landing (Knuckles' swim float); as many as the file lists
     * (Kind B: malloc'd, owned by the definition) */
    s32 *landReset;
    u32 landResetCount;
} ModCharAbilities;

/* Credits art & layout per character (Step 3F). Lua `ui.credits`. */
#define MOD_CHAR_CREDITS_POSES 8
typedef struct {
    ModCharAnimRef poses[MOD_CHAR_CREDITS_POSES];
    u8 colorRow;
    s16 normalX;
    s16 trueX;
    bool8 set;
} ModCharCreditsUi;

typedef struct {
    char lang[MOD_LANG_CODE_LEN];
    char *text; /* heap-allocated UTF-8 string */
} ModCharLangText;

typedef struct {
    char lang[MOD_LANG_CODE_LEN];
    ModCharAnimRef anim;
} ModCharLangAnim;

/* Pictures of the character outside its own sprite, each an animation and variant. Lua `ui`: */
typedef struct {
    ModCharAnimRef lifeIcon;         /* life_icon = { "life_counter", 0 }: the stage HUD's life icon */
    ModCharAnimRef introName;        /* intro_name = { "...", 0 } or { anim=, variant=, width_left=, width_right= } */
    s16 introNameWidthLeft;          /* 0 = auto-measure */
    s16 introNameWidthRight;         /* 0 = auto-measure */
    ModCharAnimRef itemBoxIcon;      /* itembox_icon = { "item_box_type", 0 }: the 1-UP item box icon */
    ModCharAnimRef omochao;          /* omochao = "omochao1": Omochao's look when this character picks him up */
    /* Step 3E: Character Select art */
    ModCharAnimRef selectPortrait;        /* select_portrait: portrait animation/picture */
    ModCharAnimRef selectNameTag;         /* select_name_tag: name tag sprite/picture */
    ModCharLangAnim *selectNameTagByLang; /* optional per-language select_name_tag overrides */
    u32 selectNameTagByLangCount;
    ModCharAnimRef selectWheelIcon;       /* select_wheel_icon: wheel icon sprite/picture */
    ModCharAnimRef selectLocked;     /* select_locked: locked silhouette/badge */
    u16 selectColors;                /* select_colors: colour list id (COLORS_NONE if false) */
    /* Step 3F: Presentation art everywhere else */
    ModCharAnimRef resultsName;      /* results_name: act-clear / results banner name */
    s16 resultsNameWidth;            /* width in pixels (0 = auto) */
    ModCharAnimRef openingName;      /* opening_name: opening cutscene name tag */
    ModCharAnimRef timeRecordIcon;   /* time_record_icon: time-attack mini-icon */
    s16 timeRecordWidthJp;
    s16 timeRecordWidthEn;
    ModCharAnimRef bonusIcon;        /* bonus_icon: bonus game capsule/enemy icon */
    ModCharAnimRef mpIndicator;      /* mp_indicator: multiplayer off-screen arrow indicator */
    ModCharCreditsUi credits;        /* credits: credits poses and layout */
} ModCharUi;

/* Special-stage Tornado sprite set (Step 3F). Lua `special_stage`. */
#define MOD_CHAR_SP_TORNADO_ANIMS 22
typedef struct {
    ModCharAnimRef tornadoAnims[MOD_CHAR_SP_TORNADO_ANIMS];
    ModCharAnimRef hudIcon;
    bool8 set;
} ModCharSpecialStage;

/* Limb attachment definition (Step 3G). Replaces `hide_limbs` with data-driven `limbs = { ... }`. */
typedef enum {
    MOD_LIMB_FOLLOW_FIXED = 0,
    MOD_LIMB_FOLLOW_VELOCITY,
    MOD_LIMB_FOLLOW_GROUND_ANGLE,
} ModLimbFollowMode;

typedef struct {
    s32 slot;   /* animation slot index (ModChar_FindSlot) */
    s16 state;  /* state1 value to match (-1 = any) */
} ModCharLimbShowCond;

typedef struct {
    ModCharAnimRef anim;
    u8 follow; /* ModLimbFollowMode */
    s16 offsetX;
    s16 offsetY;
    s8 oamOrderOffset;
    bool8 showAlways;
    ModCharLimbShowCond *showOn;
    u32 showOnCount;
} ModCharLimbDef;

/* The character's colours in the states where they change (LUA_MOD_PLAN.md Section 3.3 colors /
 * looks): colour lists for indexed art, looks for any art. */
enum {
    MOD_CHAR_LOOK_NORMAL,
    MOD_CHAR_LOOK_UNDERWATER,
    MOD_CHAR_LOOK_TAG_FLASH,
    MOD_CHAR_LOOK_AFTERIMAGE,
    MOD_CHAR_LOOK_SUPER,
    MOD_CHAR_LOOK_HIT_FLASH, /* Step 3F */
    MOD_CHAR_LOOK_COUNT
};
#define MOD_CHAR_WATER_ZONES 5 /* color_store.h's zones with water */

typedef struct {
    u16 normal;                            /* the list its poses are drawn in (COLORS_NONE: their own) */
    u16 gameNormal;                        /* the list of the game's poses it shows (its template's) */
    u16 underwater[MOD_CHAR_WATER_ZONES];  /* per zone with water (COLORS_NONE: the zone's water look) */
    u16 mpBg;                              /* Step 3F: multiplayer VS background colour list (COLORS_NONE: none) */
    u16 looks[MOD_CHAR_LOOK_COUNT];        /* LOOK_NONE: none / the default */
} ModCharColors;

/* ---------- Collision shapes (Step 3C2; LUA_MOD_PLAN Section 3.3 `collision`) ----------
 * A shape is a named collision box, { width, height } in whole pixels (even, 2..MOD_CHAR_SHAPE_SIZE_MAX),
 * centred on the player's position. Every character names `standing` and `curled` and each shape a move it
 * binds asks for (ModChar_ForEachRequiredShape). Shape names are kept in a registry like the slots: the
 * built-in ones (MOD_CHAR_SHAPE_LIST) and the ones Lua moves add (`shapes = { "crawl" }`, ModChar_AddShapeName). */
#define MOD_CHAR_SHAPE_NAME_LEN 24
#define MOD_CHAR_SHAPE_SIZE_MIN 2
#define MOD_CHAR_SHAPE_SIZE_MAX 1024
typedef struct {
    char name[MOD_CHAR_SHAPE_NAME_LEN]; /* "standing", "curled", "glide", ... */
    u16 w, h;                           /* whole pixels, even */
    bool8 used;
} ModCharShape;

/* The built-in shape names, X(MOD_SHAPE_<NAME>, "<name>"), and the vanilla sizes (in the five files, not
 * read by C): standing 12x28 and curled 12x18 for everyone; Knuckles' glide 12x12 and climb 12x20. */
#define MOD_CHAR_SHAPE_LIST(X)          \
    X(MOD_SHAPE_STANDING, "standing")   \
    X(MOD_SHAPE_CURLED, "curled")       \
    X(MOD_SHAPE_GLIDE, "glide")         \
    X(MOD_SHAPE_CLIMB, "climb")
enum {
#define MOD_CHAR_SHAPE_ENUM_(e, n) e,
    MOD_CHAR_SHAPE_LIST(MOD_CHAR_SHAPE_ENUM_)
#undef MOD_CHAR_SHAPE_ENUM_
    MOD_CHAR_SHAPE_BUILTIN_COUNT
};

#define MOD_TUNABLE_KEY_LEN 96

typedef enum {
    MOD_TUNABLE_NONE = 0,
    MOD_TUNABLE_INT,
    MOD_TUNABLE_FLOAT,
    MOD_TUNABLE_BOOL,
} ModTunableType;

typedef struct ModTunable {
    char key[MOD_TUNABLE_KEY_LEN]; /* "speed" on a move, or "knuckles.glide.speed" on a character */
    u8 type;                       /* ModTunableType */
    s64 intVal;
    double floatVal;
    bool8 boolVal;
} ModTunable;

typedef struct {
    char id[MOD_CHAR_ID_LEN];
    char name[MOD_CHAR_NAME_LEN];
    ModCharLangText *nameByLang;
    u32 nameByLangCount;
    int ownerMod;             /* -1 for built-in Lua characters */
    bool8 used;
    bool8 loadedFromLua;
    bool8 modified;            /* true if registered or replaced by a user mod */
    bool8 unlocked;
    bool8 defaultUnlocked;
    bool8 disabled;            /* sa3.characters.disable: not offered, not set as a player */
    s16 selectOrder;
    u16 hookMask;              /* bit per ModCharHook */

    ModCharPhysics physics;
    ModSoundTable sounds;      /* the character's own sound entries (R8; Lua `sounds`) */
    ModCharAbilities abilities;
    ModCharUi ui;
    ModCharColors colors;
    ModCharSpecialStage specialStage; /* Step 3F: special-stage Tornado animations & HUD icon */
    /* Step 3G: Lua `limbs = { { anim = ..., follow = ..., offset_x = ..., show_on = ... }, ... }` (Kind B). */
    ModCharLimbDef *limbs;
    u32 limbCount;
    /* Lua `animations`, by slot index (ModChar_FindSlot), and Lua `effects`, by effect index
     * (ModChar_FindEffect). Sized once every folder has loaded (ModLuaContent_ResolveCharacters), to the
     * slots and effects there are then (Kind B); NULL / 0 before. A slot past slotCount is not filled. */
    ModCharAnimRef *slots;
    u32 slotCount;
    ModCharAnimRef *effects;
    u32 effectCount;
    /* Lua `collision = { standing = { 12, 28 }, curled = { 12, 18 }, glide = { 12, 12 }, ... }`: the named
     * collision shapes (Step 3C2), as many as the file names (Kind B), in no particular order;
     * ModChar_FindShape finds one by name, ModChar_ShapeAt by index. */
    ModCharShape *shapes;
    u32 shapeCount;
    bool8 boxesFollowCollision; /* Lua `boxes_follow_collision` (required): borrowed hurt and attack boxes scale
                                 * with the collision box in force (Step 3C2 item 7) */
    /* Lua `tuning = { knuckles = { glide = { speed = ... } } }` (optional, Step 3C4): flattened
     * per-move tunable overrides, owned by the definition (freed in ModChar_FreeDef). */
    ModTunable *tunings;
    u32 tuningCount;
    /* Lua `companion = "cheese"` (optional, Step 3D): companion script id in sa3.companions (empty = none). */
    char companion[MOD_CHAR_ID_LEN];
} ModCharDef;

/* Calls a character's Lua hook; returns TRUE if the hook reported handled/replaced. */
typedef bool32 (*ModCharHookDispatcher)(int rosterId, int hook, PlayerActor *p, PlayerActor *partner);
void ModChar_SetHookDispatcher(ModCharHookDispatcher fn);

/* Calls a character's Lua hook with integer arguments (on_ring_gain, on_ring_loss, on_stage_clear). */
typedef void (*ModCharIntHookDispatcher)(int rosterId, int hook, PlayerActor *p, int argc, int a0, int a1, int a2);
void ModChar_SetIntHookDispatcher(ModCharIntHookDispatcher fn);

/* Calls an interaction's Lua hook (on_pair_init / on_pair_update / tag_action function).
 * hookKind: MOD_PAIR_HOOK_*; role: 0 = top-level, 1 = as_leader, 2 = as_partner. */
typedef enum {
    MOD_PAIR_HOOK_INIT = 0,
    MOD_PAIR_HOOK_UPDATE,
    MOD_PAIR_HOOK_TAG_GROUND,
    MOD_PAIR_HOOK_TAG_AIR,
    MOD_PAIR_HOOK_COUNT
} ModPairHookKind;

typedef bool32 (*ModCharPairHookDispatcher)(int interactionIndex, int role, int hookKind, PlayerActor *self, PlayerActor *other);
void ModChar_SetPairHookDispatcher(ModCharPairHookDispatcher fn);

/* Localized character name & per-language map helpers (Phase 6D / Multi-language). */
bool32 ModChar_SetLangText(ModCharLangText **list, u32 *count, const char *lang, const char *text);
bool32 ModChar_SetLangAnim(ModCharLangAnim **list, u32 *count, const char *lang, ModCharAnimRef ref);
void ModChar_FreeLangText(ModCharLangText **list, u32 *count);
void ModChar_FreeLangAnim(ModCharLangAnim **list, u32 *count);
const char *ModChar_LocalizedName(int rosterId, const char *lang);

/* Roster queries */
int ModChar_GetCount(void);
const ModCharDef *ModChar_Get(int rosterId);
int ModChar_Find(const char *id);

/* Defaults populated for a new ModCharDef struct before parsing Lua overrides. A definition owns the
 * memory of its lists (shapes, landReset, sounds, slots, effects): ModChar_FreeDef releases it; never
 * copy a definition by assignment (copyFrom makes a deep copy). */
void ModChar_InitDefaultDef(ModCharDef *def, const ModCharDef *copyFrom);
void ModChar_FreeDef(ModCharDef *def);
/* The pass after every folder has loaded (ModLuaContent_ResolveCharacters, LIMITS_PLAN.md Section 2 item 3):
 * def's slot and effect tables are made for the slots and effects there are now, every one empty (the
 * caller fills them), and its sound table is trimmed to what it sets. FALSE: out of memory. */
bool32 ModChar_SizeAfterLoad(ModCharDef *def);

/* Adds a character (sa3.characters.add). `slot` is the engine's character slot for the game's five
 * (0..PLAYABLE_COUNT-1, free), or -1 for the next roster entry. Returns rosterId, or -1 on error. On
 * success the roster takes over init's lists (init is left empty); on error init keeps them. */
int ModChar_Register(ModCharDef *init, int slot, int ownerMod, char *err, size_t errSize);
/* Builds an existing character anew from `updated` in its roster entry (sa3.characters.replace and
 * overwrite): one of the game's five keeps its own animation numbers; another keeps its animation
 * block, which plays `updated`'s source animations again. Returns rosterId, or -1 on error. Takes over
 * updated's lists as ModChar_Register does (the entry's old ones are freed). */
int ModChar_Replace(int rosterId, ModCharDef *updated, int ownerMod, char *err, size_t errSize);
/* sa3.characters.disable: the character is not offered on the select screens nor set as a player. */
void ModChar_Disable(int rosterId);
bool32 ModChar_IsDisabled(int rosterId);
/* ---------- Slots and effects (Step 3C3) ---------- */
int ModChar_SlotCount(void);                  /* built-in slots + the ones Lua moves added */
const char *ModChar_SlotName(int slot);       /* NULL when not a slot */
int ModChar_FindSlot(const char *name);       /* -1: not a slot */
/* A Lua move's own slot (sa3.moves `slots = { "wave" }`): its index, the existing one when the name
 * is a slot already, or -1 (a bad name, 65,535 slots reached, or the game has started). Gone after
 * ModChar_Reset. */
int ModChar_AddSlot(const char *name);
/* The slots Lua moves declared: every character that binds the move must fill them. */
void ModChar_SetMoveSlots(const char *moveId, const int *slots, int count);
int ModChar_EffectCount(void);
const char *ModChar_EffectName(int effect);
int ModChar_FindEffect(const char *name);
int ModChar_AddEffect(const char *name);      /* a Lua move's own effect; as ModChar_AddSlot */
/* Every slot `def` must fill, once each: fn(ud, slot, requiredBy) with requiredBy NULL for a shared
 * slot (any character can be shown it), else the move id ("knuckles.glide") or the field
 * ("abilities.tag_start") that needs it. `number` is the engine character slot the definition takes
 * (0..PLAYABLE_COUNT-1, the game's five) or -1: until Steps 3C4 and 3D some C still shows states only
 * to the player whose character slot it tests (Tails' flight in his tag action, ...). */
void ModChar_ForEachRequiredSlot(const ModCharDef *def, int number, void (*fn)(void *ud, int slot, const char *requiredBy),
                                 void *ud);
/* The slots a named vanilla move shows (the audit of mod_player_states.c); count, or -1 for no such move. */
int ModChar_MoveSlots(const char *moveId, const int **slots);
/* The slot an animation state (PlayerActor.charFlags.anim0) shows; -1 for none. */
int ModChar_StateSlot(int state);
/* TRUE for a state whose animation the code that enters it sets (it keeps anim2 / state1 as set). */
bool32 ModChar_StateCodeSetsAnim(int state);
/* What player p's character shows for slot: FALSE when the slot is not filled. */
bool32 ModChar_PlayerSlot(const PlayerActor *p, int slot, s16 *anim, u16 *variant);
bool32 ModChar_SlotAnim(int rosterId, int slot, s16 *anim, u16 *variant);
/* TRUE when anim is what p's character shows for slot (a filled slot). */
bool32 ModChar_IsSlotAnim(const PlayerActor *p, int slot, s16 anim);
/* Which of p's slots shows animation anim (the first, by slot order); -1: none of its slots. */
int ModChar_PlayerSlotOfAnim(const PlayerActor *p, s16 anim);
/* The slot shown now: the slot of the player's animation state, else the slot whose animation the
 * sprite shows; -1 none. */
int ModChar_PlayerCurrentSlot(const PlayerActor *p);
/* The animation state a shared C move sets to show slot for character rosterId: the slot's state
 * whose game animation is the one the character's slot names, else the slot's shared state, else its
 * first state; PAS_RESET (-1) for MOD_CHAR_SLOT_NONE or a slot no state shows. */
s16 ModChar_SlotState(int rosterId, int slot);
/* Same as ModChar_SlotState, resolving pair animation overrides for player p's current partner. */
s16 ModChar_PlayerSlotState(const PlayerActor *p, int slot);
/* Shows slot on p now (player:play): variant -1 = the slot's, speed in SPRITE_PLAYBACK_RATE units
 * (0x10 normal); restart plays it from its first frame even when it is shown already. The player's
 * animation state is left as it is; the sprite shows the slot until the state changes. */
void ModChar_PlaySlot(PlayerActor *p, int slot, int variant, int speed, bool32 restart);
/* The animation update (PlayerAnim_UpdateBodyAnim): what player:play shows over the state's own animation, if any. */
void ModChar_ApplyPlay(PlayerActor *p, SpriteInstanceHb2 *s, AnimIndex *anim, u16 *variant);
/* The effect a character names: FALSE when it is false (none) or not named. */
bool32 ModChar_EffectAnim(int rosterId, int effect, s16 *anim, u16 *variant);
/* Spawns p's character's effect at the player, offset (dx, dy) pixels in its facing; FALSE for none. */
bool32 ModChar_SpawnEffect(PlayerActor *p, int effect, s32 dx, s32 dy);
/* ---------- Collision shapes (Step 3C2) ---------- */
/* The index in def->shapes of the shape called name, or -1. */
int ModChar_FindShape(const ModCharDef *def, const char *name);
/* def's shape number idx, NULL when def has none of that number. */
const ModCharShape *ModChar_ShapeAt(const ModCharDef *def, int idx);
/* The shape-name registry: built-in names (MOD_CHAR_SHAPE_LIST) then the ones Lua moves added. */
int ModChar_ShapeNameCount(void);
const char *ModChar_ShapeName(int i); /* NULL when out of range */
int ModChar_FindShapeName(const char *name); /* registry index, -1: not a shape name */
/* A Lua move's `shapes = { ... }` (sa3.moves.add): the name's registry index (the existing one when known),
 * or -1 (a bad name: empty or too long; 65,535 names reached; or the game has started). Gone after
 * ModChar_Reset. */
int ModChar_AddShapeName(const char *name);
/* The shapes a Lua move asks for (sa3.moves.add `shapes`): every character that binds the move must have them. */
void ModChar_SetMoveShapes(const char *moveId, const char *const *shapes, int count);
/* Every shape `def` must have, once per (shape, move): fn(ud, shape, moveId) with moveId NULL for the
 * shared shapes (standing, curled: every character uses them), else the move id that asks for it
 * ("knuckles.glide"). */
void ModChar_ForEachRequiredShape(const ModCharDef *def, void (*fn)(void *ud, const char *shape, const char *moveId), void *ud);
/* The shape p's character calls name: FALSE when it has none (then w/h untouched). */
bool32 ModChar_PlayerShape(const PlayerActor *p, const char *name, u16 *w, u16 *h);

/* ---------- The collision box in force (Step 3C2 item 4) ----------
 * Each player keeps the box in force (PlayerActor.spriteOffsetX/Y are its half-sizes), the shape its move set
 * (PlayerActor.box) and any box waiting to fit. A pose that gives its own box (SpriteStore_PoseCollision)
 * overrides the move's shape while it shows. Anchors: */
typedef enum { PLAYER_BOX_FROM_MOVE, PLAYER_BOX_FROM_POSE } PlayerBoxFrom;
enum {
    PLAYER_BOX_ANCHOR_RULE = 0, /* the feet on the ground, the centre in the air */
    PLAYER_BOX_ANCHOR_FEET = 1,
    PLAYER_BOX_ANCHOR_CENTRE = 2,
};
/* The move asks for shape (a name of p's own character's shapes): FALSE (nothing changed) when p's
 * character has no such shape. When terrain would be inside the new box the old one stays and the new
 * one waits (Player_GetBox reports it) until it fits. */
bool32 Player_SetShape(PlayerActor *p, const char *shape, int anchor);
/* The move asks for a box of w x h pixels (even, 2..1024; odd rounded up); FALSE for a size out of range. */
bool32 Player_SetBoxSize(PlayerActor *p, u16 w, u16 h, int anchor);
/* The box in force (w, h: whole pixels), the shape it is (index into p's character's shapes, or -1 for a
 * plain size), where it comes from (PlayerBoxFrom), and the box waiting to fit (ww, wh) if any. Any
 * output may be NULL. */
void Player_GetBox(const PlayerActor *p, u16 *w, u16 *h, int *shapeIdx, int *from, bool32 *waiting, u16 *ww, u16 *wh);

/* Clears all roster entries cleanly (repopulated immediately on ModLua_Init). */
void ModChar_Reset(void);
/* After a reload: any player or partner whose character is no longer registered goes back to slot 0. */
void ModChar_SanitizeActivePlayers(void);

bool32 ModChar_IsUnlocked(int rosterId);
/* Updates a roster entry's in-memory unlocked flag (used by ModSave when syncing Lua save state). */
void ModChar_SetUnlockedState(int rosterId, bool32 unlocked);
/* The select screens: one of the game's five is offered when the save has unlocked it and no
 * content folder disabled it. */
bool32 ModChar_IsOffered(int character, u32 unlockedBits, u32 mask);
bool32 ModChar_Unlock(const char *id);

/* Which roster entry a player slot uses. */
void ModChar_SetPlayerChar(int playerIndex, int rosterId);
void ModChar_RefreshPlayerInit(int playerIndex);
void ModChar_ClearPlayerChars(void);
int ModChar_GetPlayerChar(const PlayerActor *p);
const ModCharDef *ModChar_GetForPlayer(const PlayerActor *p);

/* Registry-driven engine queries */
void ModChar_ApplyPhysics(PlayerActor *p);
s32 ModChar_ScaleJumpImpulse(const PlayerActor *p, s32 impulse);
s16 ModChar_KnockbackX(int rosterId);
s16 ModChar_KnockbackY(int rosterId);

/* ---------- Sound (R8) ----------
 * The one resolver: the cue to start for event on behalf of player p (0 = nothing), looking at
 * p's active Lua state, then the pair (leader, partner), then p's character, then gameCue (see
 * MOD_PLAYER_SOUND_EVENTS in mod_audio.h). For MOD_SND_ANIM_STEP gameCue is the cue the step plays.
 * The local player is the leader of its pair and its partner is the partner; any other player
 * leads its own pair with its partnerIndex. */
u16 ModChar_SoundCue(const PlayerActor *p, int event, u16 gameCue);
/* The same chain without a player (character select, results): pair (leaderId, partnerId) as
 * seen by the leader (asPartner FALSE) or the partner (TRUE), then the character whose sound it
 * is, then gameCue. partnerId / leaderId -1: no pair. */
u16 ModChar_SoundCueForPair(int leaderId, int partnerId, bool32 asPartner, int event, u16 gameCue);
/* An animation step of sprite plays cue: when sprite is a player's body or limbs, the answer
 * of ModChar_SoundCue(player, MOD_SND_ANIM_STEP, cue); else cue. */
u16 ModChar_AnimStepCue(const void *sprite, u16 cue);
/* A character's own entry only: MOD_SOUND_ABSENT, 0 or a cue. */
s32 ModChar_OwnSound(int rosterId, int event);

/* ---------- Interactions (Step 3C3 sounds + Step 3D full team-up schema) ----------
 * A character's file names its interactions:
 *   interactions = {
 *       anyone = { ... },
 *       [other_id] = {
 *           ability_bits = { "boost", ... } | bitmask,
 *           sounds = { ... },
 *           animations = { slot = "anim_id" | { "anim_id", variant } },
 *           moves = { trick_up = ..., attack_air = ..., ... },
 *           tag_action = { ground = "move_id" | fn | false, air = "move_id" | fn | false },
 *           team_type = "speed" | "power" | "fly" | "normal" | "none" | false,
 *           team_name = "...",
 *           team_description = "...",
 *           partner_ai = "vanilla" | false,
 *           on_pair_init = fn,
 *           on_pair_update = fn,
 *           as_leader = { ... same role fields ... },
 *           as_partner = { ... same role fields ... },
 *       }
 *   }
 * Unified lookup order: interactions[other].<role> -> interactions[other] ->
 * interactions.anyone.<role> -> interactions.anyone -> character's own slot/sound/binding. */
#define MOD_CHAR_ANYONE          "anyone" /* the entry for every character the file does not name */
#define MOD_CHAR_PAIR_ANY        (-2)     /* otherId of the anyone entry */
#define MOD_CHAR_PAIR_UNRESOLVED (-3)     /* names a character that is not loaded, or is disabled */

#define MOD_TEAM_TYPE_SPEED      0u
#define MOD_TEAM_TYPE_POWER      1u
#define MOD_TEAM_TYPE_FLY        2u
#define MOD_TEAM_TYPE_UNSET      0xFEu
#define MOD_TEAM_TYPE_NONE       0xFFu

typedef enum {
    MOD_PAIR_MOVE_JUMP_AIR = 0,
    MOD_PAIR_MOVE_UNDERWATER_ACTION,
    MOD_PAIR_MOVE_UNDERWATER_ACTION_ALT,
    MOD_PAIR_MOVE_ATTACK_GROUND,
    MOD_PAIR_MOVE_ATTACK_GROUND_DOWN,
    MOD_PAIR_MOVE_ATTACK_AIR,
    MOD_PAIR_MOVE_ATTACK_AIR_UP,
    MOD_PAIR_MOVE_ATTACK_AIR_DOWN,
    MOD_PAIR_MOVE_TRICK_UP,
    MOD_PAIR_MOVE_TRICK_SIDE,
    MOD_PAIR_MOVE_TRICK_NEUTRAL,
    MOD_PAIR_MOVE_TRICK_DOWN,
    MOD_PAIR_MOVE_TAG_GROUND,
    MOD_PAIR_MOVE_TAG_AIR,
    MOD_PAIR_MOVE_RAIL_ACTION,
    MOD_PAIR_MOVE_COUNT
} ModCharPairMoveCtx;

typedef struct {
    s32 slot;
    ModCharAnimRef ref;
} ModCharSlotOverride;

typedef struct {
    ModSoundTable sounds;
    ModCharSlotOverride *animOverrides;
    u32 animOverrideCount;
    char moves[MOD_PAIR_MOVE_COUNT][MOD_CHAR_MOVE_ID_LEN];
    bool8 hasMove[MOD_PAIR_MOVE_COUNT];
    char tagGroundMove[MOD_CHAR_MOVE_ID_LEN];
    char tagAirMove[MOD_CHAR_MOVE_ID_LEN];
    bool8 hasTagGround;
    bool8 hasTagAir;
    bool8 tagGroundIsFn;
    bool8 tagAirIsFn;
    u32 abilityBits;
    bool8 hasAbilityBits;
    u8 teamType; /* MOD_TEAM_TYPE_* */
    char teamName[MOD_CHAR_TEAM_NAME_LEN];
    bool8 hasTeamName;
    ModCharLangText *teamNameByLang;
    u32 teamNameByLangCount;
    char teamDescription[MOD_CHAR_TEAM_DESC_LEN];
    bool8 hasTeamDescription;
    ModCharLangText *teamDescByLang;
    u32 teamDescByLangCount;
    ModCharAnimRef teamBanner;
    bool8 hasTeamBanner;
    ModCharLangAnim *teamBannerByLang;
    u32 teamBannerByLangCount;
    char partnerAi[MOD_CHAR_ID_LEN];
    bool8 hasPartnerAi;
    u8 hookMask; /* bitmask of ModPairHookKind */
} ModCharInteractionRole;

typedef struct {
    char owner[MOD_CHAR_ID_LEN]; /* the character whose file it is in */
    char other[MOD_CHAR_ID_LEN]; /* the other character's id, or MOD_CHAR_ANYONE */
    int ownerId;                 /* roster slots (MOD_CHAR_PAIR_UNRESOLVED until resolved) */
    int otherId;                 /* roster slot, MOD_CHAR_PAIR_ANY or MOD_CHAR_PAIR_UNRESOLVED */
    ModCharInteractionRole shared;  /* entry top-level (either role) */
    ModCharInteractionRole leader;  /* as_leader */
    ModCharInteractionRole partner; /* as_partner */
    bool8 used;
} ModCharInteraction;
/* The entries are a list that grows while folders load (up to 65,535), found by (owner, other) through a
 * name index; frozen when the game starts. */

void ModChar_InitInteractionRole(ModCharInteractionRole *r);
void ModChar_FreeInteractionRole(ModCharInteractionRole *r);
bool32 ModChar_CopyInteractionRole(ModCharInteractionRole *dst, const ModCharInteractionRole *src);
bool32 ModChar_RoleSetAnimOverride(ModCharInteractionRole *r, s32 slot, ModCharAnimRef ref);

/* Drops every entry of owner's (its definition is being set anew). */
void ModChar_ClearInteractions(const char *owner);
/* Sets owner's entry for other (an id or MOD_CHAR_ANYONE) to copies of the role data; NULL roles are
 * empty. Returns the entry index, or -1 with err. */
int ModChar_SetInteractionFull(const char *owner, const char *other, const ModCharInteractionRole *shared,
                               const ModCharInteractionRole *leader, const ModCharInteractionRole *partner, char *err,
                               size_t errSize);
/* Legacy sound-only wrapper around ModChar_SetInteractionFull. */
int ModChar_SetInteraction(const char *owner, const char *other, const ModSoundTable *sounds, const ModSoundTable *leaderSounds,
                           const ModSoundTable *partnerSounds, char *err, size_t errSize);
/* Resolves every entry's ids to roster slots, and trims every entry's sound tables to what they set
 * (LIMITS_PLAN.md Section 2 item 3); the mod loader calls it once all folders have loaded. */
void ModChar_ResolveInteractions(void);
int ModChar_InteractionCount(void);
const ModCharInteraction *ModChar_GetInteraction(int index);
ModCharInteraction *ModChar_GetInteractionMutable(int index);
/* owner's entry for exactly other (an id or MOD_CHAR_ANYONE), or NULL. */
const ModCharInteraction *ModChar_FindInteraction(const char *owner, const char *other);
int ModChar_FindInteractionIndex(const char *owner, const char *other);

/* ---------- Step 3D: Pair & Companion Lookups (for Lua primitives, tag actions, partner AI, CheeseFollower) ---------- */
/* Ability bitmask for selfId paired with partnerId (from self's interactions[partner] -> anyone; 0x42 in MP single-pak). */
u32 ModChar_GetPairAbilityFlags(int selfId, int partnerId);
u32 ModChar_GetPairAbilityFlagsForRole(int selfId, int partnerId, bool32 asPartner);
/* HUD team-type icon variant (0=speed, 1=power, 2=fly, 0xFF=none) from leader's interactions[partner] -> anyone. */
u8 ModChar_TeamTypeVariant(int leaderId, int partnerId);
/* Team name / description / banner from leader's interactions[partner] -> anyone (NULL if unset or false). */
const char *ModChar_TeamName(int leaderId, int partnerId);
const char *ModChar_TeamDescription(int leaderId, int partnerId);
const char *ModChar_TeamNameForLang(int leaderId, int partnerId, const char *lang);
const char *ModChar_TeamDescriptionForLang(int leaderId, int partnerId, const char *lang);
bool32 ModChar_TeamBannerForLang(int leaderId, int partnerId, const char *lang, s16 *anim, u16 *variant);
/* Partner's tag action move ID (from partner's interactions[leader].as_partner -> ... -> anyone), or NULL if none/Lua-fn. */
const char *ModChar_GetPairTagAction(int leaderId, int partnerId, bool32 inAir);
/* TRUE if the resolved tag action for (leaderId, partnerId, inAir) is a Lua function (call ModChar_InvokePairTagActionFn). */
bool32 ModChar_PairTagActionIsFn(int leaderId, int partnerId, bool32 inAir);
/* Invokes the partner's resolved Lua tag_action function(leader, partner); returns TRUE if a Lua fn existed and ran. */
bool32 ModChar_InvokePairTagActionFn(PlayerActor *leader, PlayerActor *partner, bool32 inAir);
/* Partner AI script ID from partner's interactions[leader].as_partner -> ... -> anyone (NULL if unset/false). */
const char *ModChar_GetPartnerAI(int leaderId, int partnerId);
/* Companion script ID from character def (`companion`), or NULL if none. */
const char *ModChar_GetCompanion(int rosterId);
const char *ModChar_GetPlayerCompanion(const PlayerActor *p);
/* Attack companion capability (`abilities.has_attack_companion`). */
bool32 ModChar_HasAttackCompanion(const PlayerActor *p);
bool32 ModChar_HasAttackCompanionById(int rosterId);
/* Pair move override for player p and context ctx; sets *outSpecified = TRUE if the pair explicitly bound (or disabled) it. */
const char *ModChar_ResolvePairMove(const PlayerActor *p, ModCharPairMoveCtx ctx, bool32 *outSpecified);
/* Rail action move override for player p, or NULL. */
const char *ModChar_SelectRailAction(const PlayerActor *p);
/* Pair animation slot override for (selfId, otherId, asPartner, slot); FALSE if not overridden. */
bool32 ModChar_ResolvePairSlot(int selfId, int otherId, bool32 asPartner, int slot, s16 *anim, u16 *variant);

/* ---------- The roster and the starting team (Step 3C3 item 8) ---------- */
/* Loaded and not disabled. */
bool32 ModChar_IsPlayable(int rosterId);
/* A new game's team: the first two playable characters in select order (select_order, then roster
 * order); one playable character partners itself. FALSE (outputs untouched) when none is playable. */
bool32 ModChar_StartingTeam(int *leader, int *partner);
/* After loading: 0 when a character is playable; else 1, having enabled every character again
 * (the mod loader reports it as a load error). */
int ModChar_CheckPlayable(void);
/* The character's ui pictures (ModCharUi): FALSE when the character has none (no roster entry). */
bool32 ModChar_LifeIcon(int rosterId, s16 *anim, u16 *variant);
bool32 ModChar_IntroName(int rosterId, s16 *anim, u16 *variant);
bool32 ModChar_IntroNameWidths(int rosterId, s16 *wLeft, s16 *wRight);
bool32 ModChar_ItemBoxIcon(int rosterId, s16 *anim, u16 *variant);
bool32 ModChar_OmochaoAnim(int rosterId, s16 *anim, u16 *variant);
/* Step 3E: Select screen UI lookups */
bool32 ModChar_SelectPortrait(int rosterId, s16 *anim, u16 *variant);
bool32 ModChar_SelectNameTag(int rosterId, s16 *anim, u16 *variant);
bool32 ModChar_SelectNameTagForLang(int rosterId, const char *lang, s16 *anim, u16 *variant);
bool32 ModChar_SelectWheelIcon(int rosterId, s16 *anim, u16 *variant);
bool32 ModChar_SelectLocked(int rosterId, s16 *anim, u16 *variant);
u16 ModChar_SelectColors(int rosterId);
/* Step 3F: Presentation UI, MP BG colour list, and special-stage lookups */
bool32 ModChar_ResultsName(int rosterId, s16 *anim, u16 *variant, s16 *width);
bool32 ModChar_OpeningName(int rosterId, s16 *anim, u16 *variant);
bool32 ModChar_TimeRecordIcon(int rosterId, s16 *anim, u16 *variant, s16 *wJp, s16 *wEn);
bool32 ModChar_BonusIcon(int rosterId, s16 *anim, u16 *variant);
bool32 ModChar_MpIndicator(int rosterId, s16 *anim, u16 *variant);
const ModCharCreditsUi *ModChar_CreditsUi(int rosterId);
const ModCharSpecialStage *ModChar_SpecialStage(int rosterId);
u16 ModChar_MpBgColors(int rosterId);
/* The character's underwater colour list on a zone with water (color_store.h's zone numbers). */
u16 ModChar_UnderwaterColors(int rosterId, int waterZone);
u16 ModChar_Look(int rosterId, int kind);
ModCharDef *ModChar_GetMutable(int rosterId);

/* Step 3C: ability & movement dispatch */
const char *ModChar_SelectGroundAttack(const PlayerActor *p);
const char *ModChar_SelectAirAttack(const PlayerActor *p);
const char *ModChar_SelectAirJump(const PlayerActor *p);
const char *ModChar_SelectAirTrick(const PlayerActor *p);
bool32 ModChar_CanAirTrick(const PlayerActor *p);
bool32 ModChar_JumpAirCancelsTagCharge(const PlayerActor *p);
bool32 ModChar_CanHomingScan(const PlayerActor *p);
bool32 ModChar_CanGlideTargetScan(const PlayerActor *p);
/* TRUE when the animation state anim0 is one of p's character's land_reset slots: landing from it is
 * a plain landing. */
bool32 ModChar_LandResets(const PlayerActor *p, s16 anim0);

void ModChar_ApplyGravity(PlayerActor *p);
void ModChar_ApplyAirAccel(PlayerActor *p, s32 *outAirAccelQ);
s32 ModChar_ScaleSlopeFactor(const PlayerActor *p, s32 qSlopeDelta);

/* Step 3C: remaining physics constants */
f32 ModChar_DeathImpulse(const PlayerActor *p, bool32 underwater);
f32 ModChar_SpindashInitial(const PlayerActor *p);
f32 ModChar_SpindashTapBoost(const PlayerActor *p);
f32 ModChar_SpindashMax(const PlayerActor *p);
s32 ModChar_RollFriction(const PlayerActor *p); /* Q24.8 */
s32 ModChar_Friction(const PlayerActor *p);     /* Q24.8, physics.friction (Step 3C2) */
s32 ModChar_JumpReleaseCap(const PlayerActor *p, bool32 underwater); /* Q24.8 (positive), physics.(underwater_)jump_release_cap */
f32 ModChar_SpindashRelease(const PlayerActor *p, int chargeLevel);

/* Looks up a flattened tunable override path ("knuckles.glide.speed") on def, or NULL. */
const ModTunable *ModChar_FindTunable(const ModCharDef *def, const char *path);

void ModChar_OnStageLoad(void);
void ModChar_OnPlayerUpdate(PlayerActor *p);
/* Step 3H: additional per-character gameplay hooks (dispatched from mod_lua_events.c). */
void ModChar_OnHurt(PlayerActor *p);
void ModChar_OnDeath(PlayerActor *p);
void ModChar_OnRingGain(PlayerActor *p, int count, int total);
void ModChar_OnRingLoss(PlayerActor *p, int count);
void ModChar_OnStageClear(PlayerActor *p, int level, int timer, int rings);

#endif // GUARD_PLATFORM_SHARED_MOD_CHARACTERS_H
