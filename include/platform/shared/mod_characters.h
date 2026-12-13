#ifndef GUARD_PLATFORM_SHARED_MOD_CHARACTERS_H
#define GUARD_PLATFORM_SHARED_MOD_CHARACTERS_H

/*
 * Unified Character Registry & Descriptor.
 *
 * Every character in the engine — the five vanilla characters ("sonic", "cream", "tails",
 * "knuckles", "amy") and all modded characters — is loaded into this registry through the
 * exact same Lua registration API (data/lua/characters/ for vanilla, mods/ for user
 * mods). Player::charFlags.character stores the real 8-bit roster index (0..MOD_CHAR_MAX-1).
 */

#include "global.h"
#include "core.h"
#include "constants/characters.h"
#include "game/shared/stage/player.h"
#include "platform/shared/mod_audio.h"

#define MOD_CHAR_MAX             64
#define MOD_CHAR_ID_LEN          64
#define MOD_CHAR_NAME_LEN        24
#define MOD_CHAR_MOVE_ID_LEN     64
#define MOD_CHAR_RING_SPEED_CNT  5
#define MOD_CHAR_SPINDASH_LEVELS 9 /* spindash charge levels 0..8 */

typedef enum {
    MOD_CHAR_HOOK_INIT = 0,        /* (player) once per stage */
    MOD_CHAR_HOOK_UPDATE,          /* (player) every frame */
    MOD_CHAR_HOOK_JUMP_ACTION,     /* (player) jump pressed in the air; true = handled */
    MOD_CHAR_HOOK_ATTACK,          /* (player) attack pressed; true = handled */
    MOD_CHAR_HOOK_TRICK,           /* (player) trick button pressed in the air; true = handled */
    MOD_CHAR_HOOK_TAG_ACTION,      /* (player, partner) trick button pressed on the ground; true = handled */
    MOD_CHAR_HOOK_GROUND_PHYSICS,  /* (player, input, dt) replace ground physics if true */
    MOD_CHAR_HOOK_AIR_PHYSICS,     /* (player, input, dt) replace air physics + gravity if true */
    MOD_CHAR_HOOK_SLOPE_PHYSICS,   /* (player, input, dt) replace slope physics if true */
    MOD_CHAR_HOOK_PHYSICS,         /* (player, input, dt) replace all movement/physics if true */
    MOD_CHAR_HOOK_COUNT
} ModCharHook;

typedef struct {
    f32 maxSpeed;             /* px/frame (vanilla 7.5) */
    f32 boostSpeed;           /* px/frame (vanilla 10.0) */
    f32 topSpeedMargin;       /* px/frame added to max/boost for unk88 (vanilla 2.0) */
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
    bool8 hasCustomAccel;
    bool8 hasCustomAirAccel;
    bool8 hasCustomSlope;
} ModCharPhysics;

typedef struct {
    u16 tagStartAnim0;
    u16 tagEffectAnim;
    u16 tagEffectVariant;
    u16 partnerCarryAnim0[2];
    u16 partnerCarryAnim2[2];
    u16 partnerBoostAnim0;     /* Player_8007368 */
    u16 partnerFlyLaunchAnim0; /* Player_80074B8 */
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
    char moveJumpAirVariants[4][MOD_CHAR_MOVE_ID_LEN];
    char moveUnderwater[MOD_CHAR_MOVE_ID_LEN];
    char moveUnderwaterAlt[MOD_CHAR_MOVE_ID_LEN];
    char moveAttackGround[MOD_CHAR_MOVE_ID_LEN];
    char moveAttackGroundDown[MOD_CHAR_MOVE_ID_LEN];
    char moveAttackGroundVariants[4][MOD_CHAR_MOVE_ID_LEN];
    char moveAttackAir[MOD_CHAR_MOVE_ID_LEN];
    char moveAttackAirUp[MOD_CHAR_MOVE_ID_LEN];
    char moveAttackAirDown[MOD_CHAR_MOVE_ID_LEN];
    char moveAttackAirVariants[4][MOD_CHAR_MOVE_ID_LEN];
    char moveTrickUp[MOD_CHAR_MOVE_ID_LEN];
    char moveTrickDown[MOD_CHAR_MOVE_ID_LEN];
    char moveTrickNeutral[MOD_CHAR_MOVE_ID_LEN];

    /* Per-character animations inside shared move states (vanilla anim IDs are
       absolute anim0 values; the vanilla numbers live in data/lua/characters/<name>.lua).
       0 means "keep current behavior / no animation for this character". */
    u16 tagCarryHoldAnim0;      /* leader while partner holds the tag-action (sub_800CF60 branch 1) */
    u16 tagCarryHoldAnim2;      /* matching anim2 override; 0 = none (Sonic sets 0x5F etc.) */
    u16 tagCarryStartAnim0;     /* leader when the tag action is charged (branch 2) */
    u16 trickNeutralAnim0;      /* shared air-trick neutral (sonic/amy side trick) */
    u8 trickNeutralEffect;      /* 0 = none, 1 = AMY_HEART effect (sub_8018034) */
    u16 trickUpFollowupAnim0;   /* cream/tails trick-up follow-up state (sub_801A3DC) */
    u16 trickDownFollowupAnim0; /* cream/tails trick-down follow-up state (sub_801A46C) */
    u16 landResetFrom[4];       /* landing anim-reset table (e.g. Knuckles glide land) */
    u8 landResetCount;
} ModCharAbilities;

typedef struct {
    u8 lifeIconVariant;
    u8 introNameVariant;
    u16 itemBoxAnim;
    u16 itemBoxVariant;
    u16 omochaoAnim;
    u16 waterPalettes[4];      /* per-zone 4bpp underwater palettes */
    u16 waterSpecialPalette;   /* single-player/co-op partner tint */
} ModCharUi;

typedef struct {
    char id[MOD_CHAR_ID_LEN];
    char name[MOD_CHAR_NAME_LEN];
    int ownerMod;              /* -1 for built-in Lua characters */
    bool8 used;
    bool8 loadedFromLua;
    bool8 modified;            /* true if registered or replaced by a user mod */
    bool8 unlocked;
    bool8 defaultUnlocked;
    bool8 hideLimbs;
    s16 selectOrder;
    u8 selectGroup;            /* wheel slot 0..4 for temporary L/R select until Step 3E */
    u16 hookMask;              /* bit per ModCharHook */
    s16 animBase;              /* first of SA3_CHARANIM_COUNT anim ids */

    ModCharPhysics physics;
    ModSoundTable sounds;      /* the character's own sound entries (R8); voices, fly_sound and
                                  trick_down_followup_sound in Lua write entries of this table */
    ModCharAbilities abilities;
    ModCharUi ui;
} ModCharDef;

/* Calls a character's Lua hook; returns TRUE if the hook reported handled/replaced. */
typedef bool32 (*ModCharHookDispatcher)(int rosterId, int hook, Player *p, Player *partner);
void ModChar_SetHookDispatcher(ModCharHookDispatcher fn);

/* Roster queries */
int ModChar_GetCount(void);
const ModCharDef *ModChar_Get(int rosterId);
int ModChar_Find(const char *id);

/* Defaults populated for a new ModCharDef struct before parsing Lua overrides. */
void ModChar_InitDefaultDef(ModCharDef *def, const ModCharDef *copyFrom);

/* Registers a character (builtin or mod). Returns rosterId, or -1 on error. */
int ModChar_Register(const ModCharDef *init, int ownerMod, char *err, size_t errSize);
/* Replaces an existing character's definition in place; returns rosterId, or -1 on error. */
int ModChar_Replace(int rosterId, const ModCharDef *updated, int ownerMod, char *err, size_t errSize);
/* Overrides one animation slot (0..SA3_CHARANIM_COUNT-1) with any anim id. */
bool32 ModChar_SetAnim(int rosterId, int slot, int animId, char *err, size_t errSize);
/* Slots a friendly state name ("idle", "run", "jump", ... or an ECharacterAnimsSA3 name) covers. */
int ModChar_AnimSlotsForName(const char *name, int *outSlots, int maxSlots);
/* Clears all roster entries cleanly (repopulated immediately on ModLua_Init). */
void ModChar_Reset(void);
/* After a reload: any player or partner whose character is no longer registered goes back to slot 0. */
void ModChar_SanitizeActivePlayers(void);

bool32 ModChar_IsUnlocked(int rosterId);
bool32 ModChar_Unlock(const char *id);

/* Which roster entry a player slot uses. */
void ModChar_SetPlayerChar(int playerIndex, int rosterId);
void ModChar_RefreshPlayerInit(int playerIndex);
void ModChar_ClearPlayerChars(void);
int ModChar_GetPlayerChar(const Player *p);
const ModCharDef *ModChar_GetForPlayer(const Player *p);

/* Temporary L/R character select helpers (replaced by real N-character wheel in Step 3E). */
#define MOD_CHAR_SELECT_SLOTS 2 /* player, partner */
bool32 ModChar_SelectUpdate(int slot, int highlightedChar, bool32 allowInput);
int ModChar_SelectGetPick(int slot);
void ModChar_ClearSelectPicks(void);
bool32 ModChar_SelectDrawOverlay(u16 *fb, int fbW, int fbH);
int ModChar_SelectActiveSlot(int *outHighlighted);
u8 ModChar_SelectResolveChar(int slot, u8 wheelChar);

/* Registry-driven engine queries */
s16 ModChar_IdleAnim(const Player *p);
s16 ModChar_IdleAnimById(int rosterId);
bool32 ModChar_HidesLimbs(const Player *p);
void ModChar_ApplyPhysics(Player *p);
s32 ModChar_ScaleJumpImpulse(const Player *p, s32 impulse);
s16 ModChar_KnockbackX(int rosterId);
s16 ModChar_KnockbackY(int rosterId);

/* ---------- Sound (R8) ----------
 * The one resolver: the cue to start for event on behalf of player p (0 = nothing), looking at
 * p's active Lua state, then the pair (leader, partner), then p's character, then gameCue (see
 * MOD_PLAYER_SOUND_EVENTS in mod_audio.h). For MOD_SND_ANIM_STEP gameCue is the cue the step plays.
 * The local player is the leader of its pair and its partner is the partner; any other player
 * leads its own pair with its partnerIndex. */
u16 ModChar_SoundCue(const Player *p, int event, u16 gameCue);
/* The same chain without a player (character select, results): pair (leaderId, partnerId) as
 * seen by the leader (asPartner FALSE) or the partner (TRUE), then the character whose sound it
 * is, then gameCue. partnerId / leaderId -1: no pair. */
u16 ModChar_SoundCueForPair(int leaderId, int partnerId, bool32 asPartner, int event, u16 gameCue);
/* An animation step of sprite plays cue: when sprite is a player's body or limbs, the answer
 * of ModChar_SoundCue(player, MOD_SND_ANIM_STEP, cue); else cue. */
u16 ModChar_AnimStepCue(const void *sprite, u16 cue);
/* A character's own entry only: MOD_SOUND_ABSENT, 0 or a cue. */
s32 ModChar_OwnSound(int rosterId, int event);

/* ---------- Interaction registry (Step 3D item 1; R8 stores only sounds in it) ----------
 * Pairs are kept by string id ("*" = any character) and resolved to roster slots after every
 * mod has loaded (ModChar_ResolveInteractions), so a mod may name a character another mod
 * registers later. Registering the same (leader, partner) again merges into the same entry,
 * later entries winning. Everything is gone after a reset (ModChar_Reset). Step 3D adds its
 * other fields (tag actions, pair flags, moves, anims, hooks) to ModCharInteraction. */
#define MOD_CHAR_INTERACTION_MAX 256
#define MOD_CHAR_PAIR_ANY        (-2) /* "*" */
#define MOD_CHAR_PAIR_UNRESOLVED (-3) /* names a character that is not registered */
typedef struct {
    char leader[MOD_CHAR_ID_LEN];
    char partner[MOD_CHAR_ID_LEN];
    int ownerMod;      /* the mod that registered it first; -1 built in */
    int leaderId;      /* roster slot, MOD_CHAR_PAIR_ANY or MOD_CHAR_PAIR_UNRESOLVED */
    int partnerId;
    ModSoundTable sounds;        /* the leader's sounds in this pair */
    ModSoundTable partnerSounds; /* the partner's sounds in this pair */
    bool8 used;
} ModCharInteraction;

/* Adds or merges one pair. sounds / partnerSounds may be NULL. Returns the entry index or -1. */
int ModChar_RegisterInteraction(const char *leader, const char *partner, int ownerMod, const ModSoundTable *sounds,
                                const ModSoundTable *partnerSounds, char *err, size_t errSize);
/* Resolves every entry's ids to roster slots; the mod loader calls it once all mods have loaded. */
void ModChar_ResolveInteractions(void);
int ModChar_InteractionCount(void);
const ModCharInteraction *ModChar_GetInteraction(int index);
/* The entry for exactly (leader, partner) by id strings, or NULL. */
const ModCharInteraction *ModChar_FindInteraction(const char *leader, const char *partner);

u16 ModChar_TagStartAnim0(int rosterId);
void ModChar_TagEffectAnim(int rosterId, u16 *outAnim, u16 *outVariant);
void ModChar_PartnerCarryAnim0(int rosterId, u16 out[2]);
void ModChar_PartnerCarryAnim2(int rosterId, u16 out[2]);
u32 ModChar_GetPairAbilityFlags(int leaderId, int partnerId);

u8 ModChar_LifeIconVariant(int rosterId);
u8 ModChar_TeamTypeVariant(int leaderId, int partnerId);
u8 ModChar_IntroNameVariant(int rosterId);
void ModChar_ItemBoxIcon(int rosterId, u16 *outAnim, u16 *outVariant);
u16 ModChar_OmochaoAnim(int rosterId);
u16 ModChar_WaterPalette(int rosterId, int zoneIdx);
u16 ModChar_WaterSpecialPalette(int rosterId);

/* Step 3C: ability & movement dispatch */
const char *ModChar_SelectGroundAttack(const Player *p);
const char *ModChar_SelectAirAttack(const Player *p);
const char *ModChar_SelectAirJump(const Player *p);
const char *ModChar_SelectAirTrick(const Player *p);
bool32 ModChar_CanAirTrick(const Player *p);
bool32 ModChar_JumpAirCancelsTagCharge(const Player *p);
bool32 ModChar_CanHomingScan(const Player *p);
bool32 ModChar_CanGlideTargetScan(const Player *p);
u16 ModChar_PartnerBoostAnim0(int rosterId);
u16 ModChar_PartnerFlyLaunchAnim0(int rosterId);

/* Per-character anims inside shared move states (Step 3C). */
u16 ModChar_TagCarryHoldAnim0(int rosterId, u16 *outAnim2, bool32 *hasAnim2);
u16 ModChar_TagCarryStartAnim0(int rosterId);
u16 ModChar_TrickNeutralAnim0(const Player *p, int *effect);
u16 ModChar_TrickUpFollowupAnim0(int rosterId);
u16 ModChar_TrickDownFollowupAnim0(int rosterId);
/* Returns the landing anim (0x18) reset when anim0 matches the character's reset table, else 0. */
bool32 ModChar_LandResetAnim0(const Player *p, u16 anim0);

void ModChar_ApplyGravity(Player *p);
void ModChar_ApplyAirAccel(Player *p, s32 *outAirAccelQ);
s32 ModChar_ScaleSlopeFactor(const Player *p, s32 qSlopeDelta);
bool32 ModChar_RunGroundMovement(Player *p);
bool32 ModChar_RunSlopeMovement(Player *p);
bool32 ModChar_RunAirMovement(Player *p);

/* Step 3C: remaining physics constants */
f32 ModChar_DeathImpulse(const Player *p, bool32 underwater);
f32 ModChar_SpindashInitial(const Player *p);
f32 ModChar_SpindashTapBoost(const Player *p);
f32 ModChar_SpindashMax(const Player *p);
s32 ModChar_RollFriction(const Player *p); /* Q24.8 */
f32 ModChar_SpindashRelease(const Player *p, int chargeLevel);

void ModChar_OnStageLoad(void);
void ModChar_OnPlayerUpdate(Player *p);
void ModChar_BeforePlayerState(Player *p);

#endif // GUARD_PLATFORM_SHARED_MOD_CHARACTERS_H
