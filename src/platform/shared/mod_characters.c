#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "global.h"
#include "core.h"
#include "constants/animations.h"
#include "constants/move_states.h"
#include "constants/songs.h"
#include "game/game.h"
#include "game/sa3/stage/stage.h"
#include "lib/m4a/m4a.h"
#include "platform/shared/json_lite.h"
#include "platform/shared/mod_characters.h"
#include "platform/shared/mod_loader.h"
#include "platform/shared/mod_player_states.h"
#include "platform/shared/mod_sprites.h"
#include "platform/shared/platform_paths.h"
#include "platform/shared/ui_draw.h"

#define PLAYER_BODY_VRAM_TILES 64

static ModCharDef sRoster[MOD_CHAR_MAX];
static int sRosterCount = 0;
static ModCharHookDispatcher sDispatch = NULL;
static bool8 sPlayerInitDone[NUM_MULTI_PLAYER_CHARS];
static bool32 sPhysicsHandledThisFrame[NUM_MULTI_PLAYER_CHARS];
static bool32 sAirHandledThisFrame[NUM_MULTI_PLAYER_CHARS];
static ModCharInteraction sInteractions[MOD_CHAR_INTERACTION_MAX];
static int sInteractionCount = 0;
static bool8 sInteractionsResolved = FALSE;

/* ECharacterAnimsSA3, lower case: the name of every animation slot. */
static const char *const kAnimSlotNames[SA3_CHARANIM_COUNT] = {
    "idle",
    "look_up",
    "look_down",
    "tag_action_hold",
    "tag_action_hold_look_up",
    "tag_action_hold_look_down",
    "await_input_a",
    "await_input_b",
    "run",
    "tag_action_run",
    "spin_dash",
    "spin_neutral",
    "turn",
    "ply_013",
    "ply_014",
    "ply_015",
    "brake",
    "brake_sliding",
    "brake_tag_action",
    "spin_jump_a",
    "spin_jump_b",
    "jump_tag_action",
    "landing",
    "landing_tag_action",
    "fall",
    "fly",
    "fly_exhausted",
    "fly_cancel",
    "null_28",
    "unnamed_29",
    "null_30",
    "null_31",
    "null_32",
    "push",
    "edge_forward",
    "edge_backward",
    "breathe",
    "atk_neutral_a",
    "atk_neutral_b",
    "null_39",
    "null_40",
    "null_41",
    "atk_piko_piko",
    "atk_air",
    "atk_piko_piko_air",
    "null_45",
    "null_46",
    "atk_air_2",
    "await_input_amy_hearts",
    "run_2",
    "idle_2",
    "null_51",
    "leap",
    "curl",
    "wall_spin_dash",
    "edge_hold",
    "spin_attack_2",
    "omochao_pick_up",
    "null_58",
    "null_59",
    "null_60",
    "null_61",
    "null_62",
    "null_63",
    "null_64",
    "null_65",
    "null_66",
    "swim",
    "fly_change_dir",
    "fly_exhausted_2",
    "swim_dash",
    "swim_turn",
    "null_72",
    "trip_dash",
    "null_74",
    "swim_float",
    "swim_float_turn",
    "swim_float_look_up",
    "swim_float_move",
    "null_79",
    "upper_dash",
    "bounce_attack",
    "null_82",
    "null_83",
    "null_84",
    "null_85",
    "null_86",
    "null_87",
    "null_88",
    "air_dash",
    "null_90",
    "piggy_back",
    "hanging",
    "hanging_turn",
    "gliding_atop",
    "gliding_atop_turn",
    "throw",
    "null_97",
    "command_cheese",
    "command_cheese_air",
    "command_cheese_air_2",
    "upper_spin",
    "hit",
    "died",
    "trick_up",
    "trick_side",
    "trick_neutral",
    "trick_down",
    "jump",
    "corkscrew_run",
    "null_110",
    "grinding_neutral",
    "null_112",
    "grinding_bail_jump",
    "null_114",
    "grinding_2",
    "grinding_2_dash",
    "grinding_2_spin",
    "null_118",
    "air_stream",
    "rotating_handle_a",
    "rotating_handle_b",
    "handle_hanging",
    "unused_123",
    "unused_124",
    "handle_ground",
    "unused_126",
    "bounce_capsule_top",
    "unused_128",
    "corkscrew_run_2",
    "corkscrew_run_y_axis",
    "spin_attack_3",
    "unused_132",
    "pole_dance",
    "unused_134",
    "unused_135",
    "ice_slide",
    "unknown_137",
    "fall_grip",
    "hit_2",
    "hanging_2",
    "idle_3",
    "barrel_hang",
    "frozen",
    "sp_stage_pilot",
    "unknown_145",
    "sp_stage_idle",
    "sp_stage_tripping",
    "sp_stage_walk",
    "sp_stage_jump",
    "sp_stage_tripping_2",
    "sp_stage_lap_1_success",
    "unknown_152",
    "sp_stage_lap_2_success",
    "sp_stage_chaos_emerald",
    "unknown_155",
    "sp_stage_failure",
    "stage_clear_neutral",
    "stage_clear_gold",
    "unknown_159",
    "unknown_160",
    "boss_clear",
    "snap",
};

/* Friendly state names covering the slots a simple character needs. */
static const struct {
    const char *name;
    s16 slots[6];
} kAnimAliases[] = {
    { "walk", { CHARANIM(SA3, RUN), CHARANIM(SA3, RUN_2), -1 } },
    { "run", { CHARANIM(SA3, RUN), CHARANIM(SA3, RUN_2), -1 } },
    { "jump", { CHARANIM(SA3, SPIN_JUMP_A), CHARANIM(SA3, SPIN_JUMP_B), CHARANIM(SA3, JUMP), -1 } },
    { "roll", { CHARANIM(SA3, SPIN_NEUTRAL), CHARANIM(SA3, CURL), -1 } },
    { "spindash", { CHARANIM(SA3, SPIN_DASH), -1 } },
    { "hurt", { CHARANIM(SA3, HIT), CHARANIM(SA3, HIT_2), -1 } },
    { "dead", { CHARANIM(SA3, DIED), -1 } },
    { "victory", { CHARANIM(SA3, STAGE_CLEAR_NEUTRAL), CHARANIM(SA3, STAGE_CLEAR_GOLD), CHARANIM(SA3, BOSS_CLEAR), -1 } },
    { "tag_action", { CHARANIM(SA3, TAG_ACTION_HOLD), CHARANIM(SA3, TAG_ACTION_RUN), CHARANIM(SA3, JUMP_TAG_ACTION), -1 } },
};

/* Temporary 5x5 vanilla matrices until Step 3D converts all pairs to data/lua/characters/interactions.lua. */
static const u32 kVanillaPairAbilityFlags[NUM_CHARACTERS][NUM_CHARACTERS] = {
    [SONIC] = {
        [SONIC] = 0x43u,
        [CREAM] = 0x40343u,
        [TAILS] = 0x800043u,
        [KNUCKLES] = 0x3804bu,
        [AMY] = 0x601bu,
    },
    [CREAM] = {
        [SONIC] = 0x8814bu,
        [CREAM] = 0x43u,
        [TAILS] = 0x40c2u,
        [KNUCKLES] = 0xc1d2u,
        [AMY] = 0x82611au,
    },
    [TAILS] = {
        [SONIC] = 0xa00043u,
        [CREAM] = 0x200342u,
        [TAILS] = 0x43u,
        [KNUCKLES] = 0x4080cau,
        [AMY] = 0x20619au,
    },
    [KNUCKLES] = {
        [SONIC] = 0x100943u,
        [CREAM] = 0x100cc2u,
        [TAILS] = 0x1009cau,
        [KNUCKLES] = 0x43u,
        [AMY] = 0x12709au,
    },
    [AMY] = {
        [SONIC] = 0x2615bu,
        [CREAM] = 0x80619cu,
        [TAILS] = 0xa19cu,
        [KNUCKLES] = 0x26026u,
        [AMY] = 0x43u,
    },
};

static const u8 kVanillaTeamType[NUM_CHARACTERS][NUM_CHARACTERS] = {
    [SONIC]    = { (u8)-1, 0, 0, 0, 0 },
    [CREAM]    = { 0, (u8)-1, 2, 1, 2 },
    [TAILS]    = { 0, 2, (u8)-1, 1, 2 },
    [KNUCKLES] = { 0, 1, 1, (u8)-1, 1 },
    [AMY]      = { 0, 2, 2, 1, (u8)-1 },
};

/* ------------------------------------------------------------------ */
/* Unlock persistence: <prefDir>/mod_data/characters.json              */
/* ------------------------------------------------------------------ */

static void UnlockFilePath(char *out, size_t outSize)
{
    char dir[1024];
    Platform_BuildPrefFilePath(dir, sizeof(dir), "mod_data");
    Platform_EnsureDir(dir);
    snprintf(out, outSize, "%s/characters.json", dir);
}

static bool32 IsPersistedUnlocked(const char *id)
{
    char path[1280];
    UnlockFilePath(path, sizeof(path));
    JsonValue *root = Json_ParseFile(path);
    const JsonValue *list = Json_Get(root, "unlocked");
    bool32 found = FALSE;
    if (list != NULL && list->type == JSON_ARRAY) {
        for (size_t i = 0; i < list->count && !found; i++) {
            const JsonValue *v = list->items[i];
            found = (v != NULL && v->type == JSON_STRING && v->strVal != NULL && strcmp(v->strVal, id) == 0);
        }
    }
    Json_Free(root);
    return found;
}

static void PersistUnlocked(const char *id)
{
    if (IsPersistedUnlocked(id)) {
        return;
    }
    char path[1280];
    UnlockFilePath(path, sizeof(path));
    JsonValue *root = Json_ParseFile(path);
    if (root == NULL || root->type != JSON_OBJECT) {
        Json_Free(root);
        root = Json_NewObject();
    }
    JsonValue *list = Json_Get(root, "unlocked");
    if (list == NULL || list->type != JSON_ARRAY) {
        list = Json_NewArray();
        Json_ObjectSet(root, "unlocked", list);
    }
    Json_ArrayAppend(list, Json_NewString(id));
    Json_WriteFile(root, path);
    Json_Free(root);
}

/* ------------------------------------------------------------------ */
/* Registry                                                            */
/* ------------------------------------------------------------------ */

static bool32 Fail(char *err, size_t errSize, const char *fmt, const char *arg)
{
    if (err != NULL && errSize > 0) {
        snprintf(err, errSize, fmt, arg);
    }
    return FALSE;
}

void ModChar_InitDefaultDef(ModCharDef *def, const ModCharDef *copyFrom)
{
    if (def == NULL) {
        return;
    }
    if (copyFrom != NULL) {
        *def = *copyFrom;
        def->used = FALSE;
        def->ownerMod = -1;
        def->loadedFromLua = TRUE;
        def->modified = FALSE;
        def->hookMask = 0;
        return;
    }

    memset(def, 0, sizeof(*def));
    ModSoundTable_Clear(&def->sounds);
    def->ownerMod = -1;
    def->loadedFromLua = TRUE;
    def->animBase = -1;
    def->unlocked = TRUE;
    def->defaultUnlocked = TRUE;
    def->selectOrder = -1;
    def->physics.maxSpeed = 7.5f;
    def->physics.boostSpeed = 10.0f;
    def->physics.topSpeedMargin = 2.0f;
    def->physics.accel = 12.0f / 256.0f;
    def->physics.decel = 0.25f;
    def->physics.jumpForce = 4.875f;
    def->physics.underwaterJumpForce = 2.625f;
    def->physics.gravity = 0.1640625f;
    def->physics.underwaterGravity = 0.046875f;
    def->physics.slopeFactor = 3.0f / 32.0f;
    def->physics.knockbackX = 0x0160;
    def->physics.knockbackY = 0x02C0;
    def->physics.ringAccel[0] = 8;
    def->physics.ringAccel[1] = 12;
    def->physics.ringAccel[2] = 14;
    def->physics.ringAccel[3] = 16;
    def->physics.ringAccel[4] = 18;
    def->physics.deathImpulse = 4.875f;
    def->physics.underwaterDeathImpulse = 2.625f;
    def->physics.spindashInitial = 2.0f;
    def->physics.spindashTapBoost = 2.0f;
    def->physics.spindashMax = 8.0f;
    def->physics.rollFriction = 8.0f / 256.0f;
    for (int i = 0; i < MOD_CHAR_SPINDASH_LEVELS; i++) {
        def->physics.spindashRelease[i] = 6.0f + (0.375f * (f32)i);
    }
    def->abilities.jumpAirAllowUnderwater = TRUE;
    def->abilities.tagStartAnim0 = 168;
    def->abilities.tagEffectAnim = 0x55F;
    def->abilities.tagEffectVariant = 0;
    def->abilities.partnerCarryAnim0[0] = 0x00AF;
    def->abilities.partnerCarryAnim0[1] = 0x00B0;
    def->abilities.partnerCarryAnim2[0] = 0x005E;
    def->abilities.partnerCarryAnim2[1] = 0x005F;
    def->ui.itemBoxAnim = ANIM_ITEM_BOX_TYPE;
    def->ui.omochaoAnim = 0x03D2;
    def->ui.waterPalettes[0] = 0x0557;
    def->ui.waterPalettes[1] = 0x0558;
    def->ui.waterPalettes[2] = 0x0559;
    def->ui.waterPalettes[3] = 0x055A;
    def->ui.waterSpecialPalette = 0x0087;
}

void ModChar_SetHookDispatcher(ModCharHookDispatcher fn) { sDispatch = fn; }

int ModChar_GetCount(void) { return sRosterCount; }

const ModCharDef *ModChar_Get(int rosterId)
{
    if (rosterId < 0 || rosterId >= sRosterCount || !sRoster[rosterId].used) {
        return NULL;
    }
    return &sRoster[rosterId];
}

int ModChar_Find(const char *id)
{
    if (id == NULL || id[0] == '\0') {
        return -1;
    }
    for (int i = 0; i < sRosterCount; i++) {
        if (sRoster[i].used && strcmp(sRoster[i].id, id) == 0) {
            return i;
        }
    }
    return -1;
}

/* Ensures a roster entry has its own writable anim block before per-slot overrides run. */
static bool32 EnsureOwnedAnimBlock(ModCharDef *c, int sourceAnimBase, char *err, size_t errSize)
{
    if (c->animBase >= MOD_SPRITE_ANIM_BASE) {
        return TRUE;
    }
    int base = ModSprite_AllocBlock(SA3_CHARANIM_COUNT);
    if (base < 0 || base + SA3_CHARANIM_COUNT > 0x7FFF) {
        return Fail(err, errSize, "out of runtime animation ids for character '%s'", c->id);
    }
    int src = (sourceAnimBase >= 0) ? sourceAnimBase : 0;
    for (int slot = 0; slot < SA3_CHARANIM_COUNT; slot++) {
        ModSprite_Alias(base + slot, src + slot);
    }
    c->animBase = (s16)base;
    return TRUE;
}

int ModChar_Register(const ModCharDef *init, int ownerMod, char *err, size_t errSize)
{
    if (init == NULL || init->id[0] == '\0') {
        Fail(err, errSize, "a character needs an id%s", "");
        return -1;
    }
    for (const char *ch = init->id; *ch != '\0'; ch++) {
        if (!((*ch >= 'a' && *ch <= 'z') || (*ch >= '0' && *ch <= '9') || *ch == '_' || *ch == '.' || *ch == '-')) {
            Fail(err, errSize, "character id '%s' may only use a-z, 0-9, '_', '.' and '-'", init->id);
            return -1;
        }
    }
    if (ModChar_Find(init->id) >= 0) {
        Fail(err, errSize, "a character with the id '%s' already exists", init->id);
        return -1;
    }
    if (sRosterCount >= MOD_CHAR_MAX) {
        Fail(err, errSize, "the roster is full; cannot add '%s'", init->id);
        return -1;
    }

    ModCharDef c = *init;
    c.ownerMod = ownerMod;
    c.used = TRUE;
    c.loadedFromLua = TRUE;
    c.modified = (ownerMod >= 0);
    if (c.name[0] == '\0') {
        snprintf(c.name, sizeof(c.name), "%s", c.id);
    }
    if (c.selectOrder < 0) {
        c.selectOrder = (s16)sRosterCount;
    }
    c.defaultUnlocked = c.unlocked;
    c.unlocked = c.unlocked || IsPersistedUnlocked(c.id);

    if (ownerMod < 0 && c.animBase >= 0 && c.animBase < MOD_SPRITE_ANIM_BASE) {
        /* Keep exact ROM anim_base for built-in scripts */
    } else {
        int sourceBase = (c.animBase >= 0) ? c.animBase : 0;
        c.animBase = -1;
        if (!EnsureOwnedAnimBlock(&c, sourceBase, err, errSize)) {
            return -1;
        }
    }

    sRoster[sRosterCount] = c;
    return sRosterCount++;
}

int ModChar_Replace(int rosterId, const ModCharDef *updated, int ownerMod, char *err, size_t errSize)
{
    if (rosterId < 0 || rosterId >= sRosterCount || !sRoster[rosterId].used || updated == NULL) {
        Fail(err, errSize, "replace() target character does not exist%s", "");
        return -1;
    }
    ModCharDef c = *updated;
    snprintf(c.id, sizeof(c.id), "%s", sRoster[rosterId].id);
    c.used = TRUE;
    c.loadedFromLua = TRUE;
    c.modified = TRUE;
    c.ownerMod = ownerMod;
    if (c.animBase < 0) {
        c.animBase = sRoster[rosterId].animBase;
    }
    sRoster[rosterId] = c;
    return rosterId;
}

bool32 ModChar_SetAnim(int rosterId, int slot, int animId, char *err, size_t errSize)
{
    if (rosterId < 0 || rosterId >= sRosterCount || !sRoster[rosterId].used) {
        return Fail(err, errSize, "unknown character%s", "");
    }
    if (slot < 0 || slot >= SA3_CHARANIM_COUNT) {
        return Fail(err, errSize, "animation slot out of range%s", "");
    }
    if (animId < 0 || animId >= MOD_SPRITE_ANIM_END) {
        return Fail(err, errSize, "'%s' is not given a valid animation id", kAnimSlotNames[slot]);
    }
    if (ModSprite_MaxTiles(animId) > PLAYER_BODY_VRAM_TILES) {
        return Fail(err, errSize, "the animation for '%s' has a frame larger than 64 tiles (64x64 pixels), the most a player sprite can hold",
                    kAnimSlotNames[slot]);
    }
    if (!EnsureOwnedAnimBlock(&sRoster[rosterId], sRoster[rosterId].animBase, err, errSize)) {
        return FALSE;
    }
    if (!ModSprite_Alias(sRoster[rosterId].animBase + slot, animId)) {
        return Fail(err, errSize, "cannot assign the animation for '%s'", kAnimSlotNames[slot]);
    }
    sRoster[rosterId].modified = TRUE;
    return TRUE;
}

int ModChar_AnimSlotsForName(const char *name, int *outSlots, int maxSlots)
{
    int n = 0;
    if (name == NULL || outSlots == NULL) {
        return 0;
    }
    for (size_t i = 0; i < ARRAY_COUNT(kAnimAliases); i++) {
        if (strcmp(name, kAnimAliases[i].name) == 0) {
            for (int k = 0; kAnimAliases[i].slots[k] >= 0 && n < maxSlots; k++) {
                outSlots[n++] = kAnimAliases[i].slots[k];
            }
            return n;
        }
    }
    for (int slot = 0; slot < SA3_CHARANIM_COUNT; slot++) {
        if (strcmp(name, kAnimSlotNames[slot]) == 0 && n < maxSlots) {
            outSlots[n++] = slot;
            break;
        }
    }
    return n;
}

void ModChar_Reset(void)
{
    memset(sRoster, 0, sizeof(sRoster));
    sRosterCount = 0;
    memset(sPlayerInitDone, 0, sizeof(sPlayerInitDone));
    memset(sPhysicsHandledThisFrame, 0, sizeof(sPhysicsHandledThisFrame));
    memset(sAirHandledThisFrame, 0, sizeof(sAirHandledThisFrame));
    memset(sInteractions, 0, sizeof(sInteractions));
    sInteractionCount = 0;
    sInteractionsResolved = FALSE;
}

void ModChar_SanitizeActivePlayers(void)
{
    for (int i = 0; i < NUM_MULTI_PLAYER_CHARS; i++) {
        u8 c = gPlayers[i].charFlags.character;
        if (c >= (u8)sRosterCount || !sRoster[c].used) {
            gPlayers[i].charFlags.character = SONIC;
            gPlayers[i].charFlags.someFlag1 = 1;
            sPlayerInitDone[i] = FALSE;
        }
    }
}

bool32 ModChar_IsUnlocked(int rosterId)
{
    const ModCharDef *c = ModChar_Get(rosterId);
    return (c != NULL) && c->unlocked;
}

bool32 ModChar_Unlock(const char *id)
{
    int rosterId = ModChar_Find(id);
    if (rosterId < NUM_CHARACTERS) {
        return FALSE;
    }
    sRoster[rosterId].unlocked = TRUE;
    PersistUnlocked(id);
    return TRUE;
}

/* ------------------------------------------------------------------ */
/* Player assignment                                                   */
/* ------------------------------------------------------------------ */

void ModChar_SetPlayerChar(int playerIndex, int rosterId)
{
    if (playerIndex < 0 || playerIndex >= NUM_MULTI_PLAYER_CHARS) {
        return;
    }
    if (rosterId < 0 || rosterId >= sRosterCount || !sRoster[rosterId].used) {
        gPlayers[playerIndex].charFlags.character = SONIC;
    } else {
        gPlayers[playerIndex].charFlags.character = (u8)rosterId;
    }
    gPlayers[playerIndex].charFlags.someFlag1 = 1;
    sPlayerInitDone[playerIndex] = FALSE;
    ModChar_RefreshPlayerInit(playerIndex);
}
void ModChar_ClearPlayerChars(void)
{
    memset(sPlayerInitDone, 0, sizeof(sPlayerInitDone));
    memset(sPhysicsHandledThisFrame, 0, sizeof(sPhysicsHandledThisFrame));
    memset(sAirHandledThisFrame, 0, sizeof(sAirHandledThisFrame));
}

static int PlayerIndex(const Player *p)
{
    if (p == NULL || p < &gPlayers[0] || p >= &gPlayers[NUM_MULTI_PLAYER_CHARS]) {
        return -1;
    }
    return (int)(p - &gPlayers[0]);
}

int ModChar_GetPlayerChar(const Player *p)
{
    if (p == NULL) {
        return -1;
    }
    int c = (int)p->charFlags.character;
    if (c < 0 || c >= sRosterCount || !sRoster[c].used) {
        return -1;
    }
    return c;
}

const ModCharDef *ModChar_GetForPlayer(const Player *p)
{
    return ModChar_Get(ModChar_GetPlayerChar(p));
}

/* ------------------------------------------------------------------ */
/* Temporary character select (L/R until Step 3E replaces the wheel)   */
/* ------------------------------------------------------------------ */

static char sSelectPickId[MOD_CHAR_SELECT_SLOTS][MOD_CHAR_ID_LEN];
static u32 sSelectStamp = 0;
static s8 sSelectSlot = -1;
static u8 sSelectHighlighted = 0;

static int SelectCandidates(int highlightedChar, int *out, int max)
{
    int n = 0;
    out[n++] = highlightedChar;
    for (int i = NUM_CHARACTERS; i < sRosterCount && n < max; i++) {
        if (sRoster[i].used && sRoster[i].unlocked && sRoster[i].selectGroup == (u8)highlightedChar) {
            out[n++] = i;
        }
    }
    return n;
}

void ModChar_ClearSelectPicks(void)
{
    memset(sSelectPickId, 0, sizeof(sSelectPickId));
    sSelectSlot = -1;
}

int ModChar_SelectGetPick(int slot)
{
    if (slot < 0 || slot >= MOD_CHAR_SELECT_SLOTS) {
        return -1;
    }
    int rosterId = ModChar_Find(sSelectPickId[slot]);
    return (rosterId >= NUM_CHARACTERS) ? rosterId : -1;
}

u8 ModChar_SelectResolveChar(int slot, u8 wheelChar)
{
    int pick = ModChar_SelectGetPick(slot);
    if (pick >= 0 && pick < sRosterCount && sRoster[pick].used) {
        return (u8)pick;
    }
    return wheelChar;
}

bool32 ModChar_SelectUpdate(int slot, int highlightedChar, bool32 allowInput)
{
    if (slot < 0 || slot >= MOD_CHAR_SELECT_SLOTS || highlightedChar < 0 || highlightedChar >= NUM_CHARACTERS) {
        return FALSE;
    }
    sSelectStamp = gFrameCount;
    sSelectSlot = (s8)slot;
    sSelectHighlighted = (u8)highlightedChar;

    int candidates[MOD_CHAR_MAX];
    int count = SelectCandidates(highlightedChar, candidates, MOD_CHAR_MAX);
    int current = 0;
    int pick = ModChar_SelectGetPick(slot);
    for (int i = 1; i < count; i++) {
        if (candidates[i] == pick) {
            current = i;
        }
    }
    if (current == 0 && sSelectPickId[slot][0] != '\0') {
        sSelectPickId[slot][0] = '\0';
    }
    if (!allowInput || count < 2) {
        return FALSE;
    }

    int next = current;
    if (gPressedKeys & R_BUTTON) {
        next = (current + 1) % count;
    } else if (gPressedKeys & L_BUTTON) {
        next = (current + count - 1) % count;
    }
    if (next == current) {
        return FALSE;
    }
    if (next == 0) {
        sSelectPickId[slot][0] = '\0';
    } else {
        snprintf(sSelectPickId[slot], MOD_CHAR_ID_LEN, "%s", sRoster[candidates[next]].id);
    }
    return TRUE;
}

int ModChar_SelectActiveSlot(int *outHighlighted)
{
    if (sSelectSlot < 0 || (u32)(gFrameCount - sSelectStamp) > 2) {
        return -1;
    }
    if (outHighlighted != NULL) {
        *outHighlighted = sSelectHighlighted;
    }
    return sSelectSlot;
}

bool32 ModChar_SelectDrawOverlay(u16 *fb, int fbW, int fbH)
{
    int highlighted = 0;
    int slot = ModChar_SelectActiveSlot(&highlighted);
    if (fb == NULL || slot < 0) {
        return FALSE;
    }
    int candidates[MOD_CHAR_MAX];
    int count = SelectCandidates(highlighted, candidates, MOD_CHAR_MAX);
    if (count < 2) {
        return FALSE;
    }
    int current = 0;
    int pick = ModChar_SelectGetPick(slot);
    for (int i = 1; i < count; i++) {
        if (candidates[i] == pick) {
            current = i;
        }
    }
    const ModCharDef *c = &sRoster[candidates[current]];

    const u16 panel = UI_DRAW_RGB(16, 24, 64);
    const u16 border = UI_DRAW_RGB(255, 208, 64);
    const u16 white = UI_DRAW_RGB(255, 255, 255);
    const u16 black = UI_DRAW_RGB(0, 0, 0);

    char text[64];
    snprintf(text, sizeof(text), "< L   %s  %d/%d   R >", c->name, current + 1, count);
    int textW = UiDraw_MeasureText(text);
    int boxW = textW + 12;
    int boxH = UI_DRAW_FONT_HEIGHT + 4;
    int boxX = (fbW - boxW) / 2;
    int boxY = fbH - boxH - 3;
    UiDraw_FillRect(fb, fbW, fbH, boxX, boxY, boxW, boxH, panel, UI_DRAW_OPAQUE);
    UiDraw_Rect(fb, fbW, fbH, boxX, boxY, boxW, boxH, border, UI_DRAW_OPAQUE);
    UiDraw_Text(fb, fbW, fbH, boxX + 6, boxY + 2, fbW, text, white, white, black, TRUE, UI_DRAW_OPAQUE);

    if (current > 0) {
        const int prevW = 52, prevH = 52;
        int prevX = (fbW - prevW) / 2;
        int prevY = boxY - prevH - 2;
        UiDraw_FillRect(fb, fbW, fbH, prevX, prevY, prevW, prevH, panel, UI_DRAW_OPAQUE);
        UiDraw_Rect(fb, fbW, fbH, prevX, prevY, prevW, prevH, border, UI_DRAW_OPAQUE);
        ModSprite_BlitFrame(fb, fbW, fbH, prevX + prevW / 2, prevY + prevH / 2 + 4, c->animBase + CHARANIM(SA3, IDLE), 0, UI_DRAW_OPAQUE);
    }
    return TRUE;
}

/* ------------------------------------------------------------------ */
/* Registry-driven engine queries                                      */
/* ------------------------------------------------------------------ */

s16 ModChar_IdleAnimById(int rosterId)
{
    const ModCharDef *c = ModChar_Get(rosterId);
    if (c != NULL && c->animBase >= 0) {
        return c->animBase;
    }
    if (rosterId >= 0 && rosterId < NUM_CHARACTERS) {
        return (s16)(rosterId * SA3_CHARANIM_COUNT);
    }
    return 0;
}

s16 ModChar_IdleAnim(const Player *p)
{
    return (p != NULL) ? ModChar_IdleAnimById((int)p->charFlags.character) : 0;
}

bool32 ModChar_HidesLimbs(const Player *p)
{
    const ModCharDef *c = ModChar_GetForPlayer(p);
    return (c != NULL) && c->hideLimbs;
}

void ModChar_ApplyPhysics(Player *p)
{
    const ModCharDef *c = ModChar_GetForPlayer(p);
    if (c == NULL) {
        return;
    }
    if (CURRENT_GAME_MODE == GAME_MODE_MP_SINGLE_PACK) {
        p->unk8C = Q(7.5);
        p->unk88 = Q(9.5);
        p->unk90 = 0xC;
        p->unk94 = 0x40;
        return;
    }

    bool32 boost = ((p->charFlags.boostIsActive && (p->unkC & 1) && !(p->moveState & MOVESTATE_TAG_ACTION_CHARGED))
                    || (p->moveState & MOVESTATE_2));
    f32 speedPx = boost ? c->physics.boostSpeed : c->physics.maxSpeed;
    s32 cap = (s32)lroundf(speedPx * 256.0f);
    s32 margin = (s32)lroundf(c->physics.topSpeedMargin * 256.0f);

    u8 rsf = p->charFlags.ringSpeedFactor;
    if (rsf >= MOD_CHAR_RING_SPEED_CNT) {
        rsf = MOD_CHAR_RING_SPEED_CNT - 1;
    }
    s32 acc = c->physics.ringAccel[rsf];
    if (c->physics.hasCustomAccel) {
        acc = (s32)lroundf((f32)acc * (c->physics.accel / (12.0f / 256.0f)));
    }
    s32 dec = (s32)lroundf(c->physics.decel * 256.0f);

    p->unk8C = cap;
    p->unk88 = cap + margin;
    p->unk90 = acc;
    p->unk94 = dec;

    if (p->timerSpeedup != 0) {
        p->unk90 *= 2;
        p->unk94 *= 2;
    } else if ((CURRENT_GAME_MODE == GAME_MODE_MP_MULTI_PACK) && (p->timerSlowItem != 0)) {
        p->unk8C >>= 2;
        p->unk88 >>= 2;
        p->unk90 >>= 1;
        p->unk94 >>= 1;
    }
}

s32 ModChar_ScaleJumpImpulse(const Player *p, s32 impulse)
{
    const ModCharDef *c = ModChar_GetForPlayer(p);
    if (c == NULL) {
        return impulse;
    }
    if (p->moveState & MOVESTATE_80) {
        if (fabsf(c->physics.underwaterJumpForce - 2.625f) < 1e-5f) {
            return impulse;
        }
        return (s32)lroundf((f32)impulse * (c->physics.underwaterJumpForce / 2.625f));
    }
    if (fabsf(c->physics.jumpForce - 4.875f) < 1e-5f) {
        return impulse;
    }
    return (s32)lroundf((f32)impulse * (c->physics.jumpForce / 4.875f));
}

s16 ModChar_KnockbackX(int rosterId)
{
    const ModCharDef *c = ModChar_Get(rosterId);
    return (c != NULL) ? c->physics.knockbackX : 0x0160;
}

s16 ModChar_KnockbackY(int rosterId)
{
    const ModCharDef *c = ModChar_Get(rosterId);
    return (c != NULL) ? c->physics.knockbackY : 0x02C0;
}

/* ------------------------------------------------------------------ */
/* Sound (R8)                                                          */
/* ------------------------------------------------------------------ */

s32 ModChar_OwnSound(int rosterId, int event)
{
    const ModCharDef *c = ModChar_Get(rosterId);
    return (c != NULL) ? ModSoundTable_Get(&c->sounds, event, 0) : MOD_SOUND_ABSENT;
}

static int ResolvePairId(const char *id)
{
    if (strcmp(id, "*") == 0) {
        return MOD_CHAR_PAIR_ANY;
    }
    int r = ModChar_Find(id);
    return (r >= 0) ? r : MOD_CHAR_PAIR_UNRESOLVED;
}

static void ResolveInteraction(ModCharInteraction *e)
{
    e->leaderId = ResolvePairId(e->leader);
    e->partnerId = ResolvePairId(e->partner);
}

void ModChar_ResolveInteractions(void)
{
    for (int i = 0; i < sInteractionCount; i++) {
        if (sInteractions[i].used) {
            ResolveInteraction(&sInteractions[i]);
            if (sInteractions[i].leaderId == MOD_CHAR_PAIR_UNRESOLVED || sInteractions[i].partnerId == MOD_CHAR_PAIR_UNRESOLVED) {
                printf("[Characters] interaction (%s, %s): no such character is registered; the pair is not used\n",
                       sInteractions[i].leader, sInteractions[i].partner);
            }
        }
    }
    sInteractionsResolved = TRUE;
}

static bool32 ValidPairId(const char *id)
{
    return id != NULL && id[0] != '\0' && strlen(id) < MOD_CHAR_ID_LEN;
}

const ModCharInteraction *ModChar_FindInteraction(const char *leader, const char *partner)
{
    if (leader == NULL || partner == NULL) {
        return NULL;
    }
    for (int i = 0; i < sInteractionCount; i++) {
        if (sInteractions[i].used && strcmp(sInteractions[i].leader, leader) == 0 && strcmp(sInteractions[i].partner, partner) == 0) {
            return &sInteractions[i];
        }
    }
    return NULL;
}

int ModChar_RegisterInteraction(const char *leader, const char *partner, int ownerMod, const ModSoundTable *sounds,
                                const ModSoundTable *partnerSounds, char *err, size_t errSize)
{
    if (!ValidPairId(leader) || !ValidPairId(partner)) {
        snprintf(err, errSize, "a pair is two character ids (or \"*\"), each 1 to %d characters", MOD_CHAR_ID_LEN - 1);
        return -1;
    }
    ModCharInteraction *e = (ModCharInteraction *)ModChar_FindInteraction(leader, partner);
    if (e == NULL) {
        if (sInteractionCount >= MOD_CHAR_INTERACTION_MAX) {
            snprintf(err, errSize, "at most %d pairs can be registered", MOD_CHAR_INTERACTION_MAX);
            return -1;
        }
        e = &sInteractions[sInteractionCount++];
        memset(e, 0, sizeof(*e));
        snprintf(e->leader, sizeof(e->leader), "%s", leader);
        snprintf(e->partner, sizeof(e->partner), "%s", partner);
        e->ownerMod = ownerMod;
        e->leaderId = MOD_CHAR_PAIR_UNRESOLVED;
        e->partnerId = MOD_CHAR_PAIR_UNRESOLVED;
        ModSoundTable_Clear(&e->sounds);
        ModSoundTable_Clear(&e->partnerSounds);
        e->used = TRUE;
    }
    if ((sounds != NULL && !ModSoundTable_Merge(&e->sounds, sounds))
        || (partnerSounds != NULL && !ModSoundTable_Merge(&e->partnerSounds, partnerSounds))) {
        snprintf(err, errSize, "pair (%s, %s): more than %d anim_step sounds", leader, partner, MOD_SOUND_ANIM_MAX);
        return -1;
    }
    if (sInteractionsResolved) {
        /* registered after the mods finished loading (from an event): resolve it now */
        ResolveInteraction(e);
    }
    return (int)(e - sInteractions);
}

int ModChar_InteractionCount(void) { return sInteractionCount; }

const ModCharInteraction *ModChar_GetInteraction(int index)
{
    if (index < 0 || index >= sInteractionCount || !sInteractions[index].used) {
        return NULL;
    }
    return &sInteractions[index];
}

static bool32 PairSideMatches(int entryId, int id)
{
    return entryId == MOD_CHAR_PAIR_ANY || (entryId >= 0 && entryId == id);
}

/* The pair levels, most specific first: exact, (leader, *), (*, partner), (*, *). */
static s32 PairSound(int leaderId, int partnerId, bool32 asPartner, int event, u16 animCue)
{
    static const int kOrder[4][2] = { { 0, 0 }, { 0, 1 }, { 1, 0 }, { 1, 1 } }; /* 1 = wildcard side */
    if (leaderId < 0 || partnerId < 0) {
        return MOD_SOUND_ABSENT;
    }
    for (int k = 0; k < 4; k++) {
        for (int i = 0; i < sInteractionCount; i++) {
            const ModCharInteraction *e = &sInteractions[i];
            if (!e->used) {
                continue;
            }
            bool32 leaderOk = kOrder[k][0] ? (e->leaderId == MOD_CHAR_PAIR_ANY) : (e->leaderId == leaderId);
            bool32 partnerOk = kOrder[k][1] ? (e->partnerId == MOD_CHAR_PAIR_ANY) : (e->partnerId == partnerId);
            if (!leaderOk || !partnerOk || !PairSideMatches(e->leaderId, leaderId) || !PairSideMatches(e->partnerId, partnerId)) {
                continue;
            }
            s32 v = ModSoundTable_Get(asPartner ? &e->partnerSounds : &e->sounds, event, animCue);
            if (v != MOD_SOUND_ABSENT) {
                return v;
            }
        }
    }
    return MOD_SOUND_ABSENT;
}

static u16 ResolveChain(const ModSoundTable *stateTable, int leaderId, int partnerId, bool32 asPartner, int selfId, int event,
                        u16 gameCue)
{
    if (event < 0 || event >= MOD_SND_COUNT) {
        return gameCue;
    }
    u16 animCue = (event == MOD_SND_ANIM_STEP) ? gameCue : 0;
    s32 v = ModSoundTable_Get(stateTable, event, animCue);
    if (v == MOD_SOUND_ABSENT) {
        v = PairSound(leaderId, partnerId, asPartner, event, animCue);
    }
    if (v == MOD_SOUND_ABSENT) {
        const ModCharDef *c = ModChar_Get(selfId);
        v = (c != NULL) ? ModSoundTable_Get(&c->sounds, event, animCue) : MOD_SOUND_ABSENT;
    }
    if (v == MOD_SOUND_ABSENT) {
        return gameCue;
    }
    return (u16)v;
}

u16 ModChar_SoundCueForPair(int leaderId, int partnerId, bool32 asPartner, int event, u16 gameCue)
{
    return ResolveChain(NULL, leaderId, partnerId, asPartner, asPartner ? partnerId : leaderId, event, gameCue);
}

u16 ModChar_SoundCue(const Player *p, int event, u16 gameCue)
{
    int self = ModChar_GetPlayerChar(p);
    if (self < 0) {
        return gameCue;
    }
    const Player *local = &gPlayers[gStageData.playerIndex];
    const Player *mate = &gPlayers[p->charFlags.partnerIndex];
    int leaderId = self;
    int partnerId = (mate != p) ? ModChar_GetPlayerChar(mate) : -1;
    bool32 asPartner = FALSE;
    if (p != local && mate == local && &gPlayers[local->charFlags.partnerIndex] == p) {
        /* the local player's partner: the pair is (local player, this player) */
        leaderId = ModChar_GetPlayerChar(local);
        partnerId = self;
        asPartner = TRUE;
    }
    return ResolveChain(ModPlayerState_ActiveSounds(p), leaderId, partnerId, asPartner, self, event, gameCue);
}

u16 ModChar_AnimStepCue(const void *sprite, u16 cue)
{
    if (sprite == NULL) {
        return cue;
    }
    for (int i = 0; i < NUM_MULTI_PLAYER_CHARS; i++) {
        const Player *p = &gPlayers[i];
        if ((p->spriteInfoBody != NULL && sprite == (const void *)&p->spriteInfoBody->s)
            || (p->spriteInfoLimbs != NULL && sprite == (const void *)&p->spriteInfoLimbs->s)) {
            return ModChar_SoundCue(p, MOD_SND_ANIM_STEP, cue);
        }
    }
    return cue;
}

u16 ModChar_TagStartAnim0(int rosterId)
{
    const ModCharDef *c = ModChar_Get(rosterId);
    return (c != NULL && c->abilities.tagStartAnim0 != 0) ? c->abilities.tagStartAnim0 : 168;
}

void ModChar_TagEffectAnim(int rosterId, u16 *outAnim, u16 *outVariant)
{
    const ModCharDef *c = ModChar_Get(rosterId);
    if (outAnim != NULL) {
        *outAnim = (c != NULL && c->abilities.tagEffectAnim != 0) ? c->abilities.tagEffectAnim : 0x55F;
    }
    if (outVariant != NULL) {
        *outVariant = (c != NULL) ? c->abilities.tagEffectVariant : 0;
    }
}

void ModChar_PartnerCarryAnim0(int rosterId, u16 out[2])
{
    const ModCharDef *c = ModChar_Get(rosterId);
    if (c != NULL) {
        out[0] = c->abilities.partnerCarryAnim0[0];
        out[1] = c->abilities.partnerCarryAnim0[1];
    } else {
        out[0] = 0x00AF;
        out[1] = 0x00B0;
    }
}

void ModChar_PartnerCarryAnim2(int rosterId, u16 out[2])
{
    const ModCharDef *c = ModChar_Get(rosterId);
    if (c != NULL) {
        out[0] = c->abilities.partnerCarryAnim2[0];
        out[1] = c->abilities.partnerCarryAnim2[1];
    } else {
        out[0] = 0x005E;
        out[1] = 0x005F;
    }
}

u32 ModChar_GetPairAbilityFlags(int leaderId, int partnerId)
{
    if (CURRENT_GAME_MODE == GAME_MODE_MP_SINGLE_PACK) {
        return 0x42u;
    }
    int l = (leaderId >= 0 && leaderId < NUM_CHARACTERS) ? leaderId : SONIC;
    int p = (partnerId >= 0 && partnerId < NUM_CHARACTERS) ? partnerId : SONIC;
    if (leaderId >= 0 && leaderId < NUM_CHARACTERS && partnerId >= 0 && partnerId < NUM_CHARACTERS) {
        return kVanillaPairAbilityFlags[l][p];
    }
    return kVanillaPairAbilityFlags[l][p];
}

u8 ModChar_LifeIconVariant(int rosterId)
{
    const ModCharDef *c = ModChar_Get(rosterId);
    return (c != NULL) ? c->ui.lifeIconVariant : 0;
}

u8 ModChar_TeamTypeVariant(int leaderId, int partnerId)
{
    if (leaderId >= 0 && leaderId < NUM_CHARACTERS && partnerId >= 0 && partnerId < NUM_CHARACTERS) {
        return kVanillaTeamType[leaderId][partnerId];
    }
    if (leaderId >= 0 && leaderId < NUM_CHARACTERS) {
        u8 v = kVanillaTeamType[leaderId][SONIC];
        return (v == (u8)-1) ? 0 : v;
    }
    if (partnerId >= 0 && partnerId < NUM_CHARACTERS) {
        u8 v = kVanillaTeamType[SONIC][partnerId];
        return (v == (u8)-1) ? 0 : v;
    }
    return 0;
}

u8 ModChar_IntroNameVariant(int rosterId)
{
    const ModCharDef *c = ModChar_Get(rosterId);
    return (c != NULL) ? c->ui.introNameVariant : 0;
}

void ModChar_ItemBoxIcon(int rosterId, u16 *outAnim, u16 *outVariant)
{
    const ModCharDef *c = ModChar_Get(rosterId);
    if (outAnim != NULL) {
        *outAnim = (c != NULL && c->ui.itemBoxAnim != 0) ? c->ui.itemBoxAnim : ANIM_ITEM_BOX_TYPE;
    }
    if (outVariant != NULL) {
        *outVariant = (c != NULL) ? c->ui.itemBoxVariant : 0;
    }
}

u16 ModChar_OmochaoAnim(int rosterId)
{
    const ModCharDef *c = ModChar_Get(rosterId);
    return (c != NULL && c->ui.omochaoAnim != 0) ? c->ui.omochaoAnim : 0x03D2;
}

u16 ModChar_WaterPalette(int rosterId, int zoneIdx)
{
    const ModCharDef *c = ModChar_Get(rosterId);
    int z = (zoneIdx >= 0 && zoneIdx < 4) ? zoneIdx : 0;
    if (c != NULL && c->ui.waterPalettes[z] != 0) {
        return c->ui.waterPalettes[z];
    }
    return ModChar_Get(SONIC) ? ModChar_Get(SONIC)->ui.waterPalettes[z] : 0x0557;
}

u16 ModChar_WaterSpecialPalette(int rosterId)
{
    const ModCharDef *c = ModChar_Get(rosterId);
    return (c != NULL && c->ui.waterSpecialPalette != 0) ? c->ui.waterSpecialPalette : 0x0087;
}

/* ------------------------------------------------------------------ */
/* Step 3C: Ability & movement dispatch                                */
/* ------------------------------------------------------------------ */

const char *ModChar_SelectGroundAttack(const Player *p)
{
    const ModCharDef *c = ModChar_GetForPlayer(p);
    if (c == NULL) {
        return NULL;
    }
    if (c->abilities.moveAttackGround[0] != '\0') {
        return c->abilities.moveAttackGround;
    }
    if (p->unk54 != 0 && !c->abilities.hasAttackCompanion) {
        return "shared.cheese_lent_ground";
    }
    if (((p->keyInput & DPAD_ANY) == DPAD_DOWN) && (p->unkC & 0x20) && c->abilities.moveAttackGroundDown[0] != '\0') {
        return c->abilities.moveAttackGroundDown;
    }
    int v = (int)((p->unkC & 0x18) >> 3);
    if (c->abilities.moveAttackGroundVariants[v][0] != '\0') {
        return c->abilities.moveAttackGroundVariants[v];
    }
    return NULL;
}

const char *ModChar_SelectAirAttack(const Player *p)
{
    const ModCharDef *c = ModChar_GetForPlayer(p);
    if (c == NULL) {
        return NULL;
    }
    if (c->abilities.moveAttackAir[0] != '\0') {
        return c->abilities.moveAttackAir;
    }
    if (p->unk54 != 0 && !c->abilities.hasAttackCompanion) {
        return "shared.cheese_lent_air";
    }
    if ((p->keyInput & DPAD_ANY) == DPAD_UP && (p->unkC & 0x10000) && c->abilities.moveAttackAirUp[0] != '\0') {
        return c->abilities.moveAttackAirUp;
    }
    if ((p->keyInput & DPAD_ANY) == DPAD_DOWN && (p->unkC & 0x20000) && c->abilities.moveAttackAirDown[0] != '\0') {
        return c->abilities.moveAttackAirDown;
    }
    int v = (int)((p->unkC & 0xC000) >> 14);
    const char *mv = c->abilities.moveAttackAirVariants[v];
    if (mv[0] == '\0') {
        return NULL;
    }
    if (strcmp(mv, "shared.air_spin") == 0 && (p->moveState & MOVESTATE_2)) {
        return NULL;
    }
    return mv;
}

const char *ModChar_SelectAirJump(const Player *p)
{
    const ModCharDef *c = ModChar_GetForPlayer(p);
    if (c == NULL) {
        return NULL;
    }
    int v = (int)((p->unkC & 0x180) >> 7);
    if (p->moveState & MOVESTATE_80) {
        if (c->abilities.moveUnderwater[0] != '\0' || c->abilities.moveUnderwaterAlt[0] != '\0') {
            if (c->abilities.moveUnderwaterAlt[0] != '\0') {
                if (p->unkC & 0x200000) return c->abilities.moveUnderwater;
                if (p->unkC & 0x400000) return c->abilities.moveUnderwaterAlt;
                return NULL;
            }
            return c->abilities.moveUnderwater;
        }
        if (!c->abilities.jumpAirAllowUnderwater && v != 1) {
            return NULL;
        }
    }
    if (c->abilities.moveJumpAir[0] != '\0') {
        return c->abilities.moveJumpAir;
    }
    if (c->abilities.moveJumpAirVariants[v][0] != '\0') {
        return c->abilities.moveJumpAirVariants[v];
    }
    return NULL;
}

const char *ModChar_SelectAirTrick(const Player *p)
{
    const ModCharDef *c = ModChar_GetForPlayer(p);
    if (c == NULL || !c->abilities.canAirTrick) {
        return NULL;
    }
    if (p->keyInput & DPAD_UP) {
        return (c->abilities.moveTrickUp[0] != '\0') ? c->abilities.moveTrickUp : NULL;
    }
    if (p->keyInput & DPAD_DOWN) {
        return (c->abilities.moveTrickDown[0] != '\0') ? c->abilities.moveTrickDown : NULL;
    }
    return (c->abilities.moveTrickNeutral[0] != '\0') ? c->abilities.moveTrickNeutral : NULL;
}

bool32 ModChar_CanAirTrick(const Player *p)
{
    const ModCharDef *c = ModChar_GetForPlayer(p);
    return (c != NULL) && c->abilities.canAirTrick;
}

bool32 ModChar_JumpAirCancelsTagCharge(const Player *p)
{
    const ModCharDef *c = ModChar_GetForPlayer(p);
    return (c != NULL) && c->abilities.jumpAirCancelsTagCharge;
}

bool32 ModChar_CanHomingScan(const Player *p)
{
    const ModCharDef *c = ModChar_GetForPlayer(p);
    return (c != NULL) && c->abilities.canHomingScan;
}

bool32 ModChar_CanGlideTargetScan(const Player *p)
{
    const ModCharDef *c = ModChar_GetForPlayer(p);
    return (c != NULL) && c->abilities.canGlideTargetScan;
}

u16 ModChar_PartnerBoostAnim0(int rosterId)
{
    const ModCharDef *c = ModChar_Get(rosterId);
    return (c != NULL) ? c->abilities.partnerBoostAnim0 : 0xAD;
}

u16 ModChar_PartnerFlyLaunchAnim0(int rosterId)
{
    const ModCharDef *c = ModChar_Get(rosterId);
    return (c != NULL) ? c->abilities.partnerFlyLaunchAnim0 : 0;
}

u16 ModChar_TagCarryHoldAnim0(int rosterId, u16 *outAnim2, bool32 *hasAnim2)
{
    const ModCharDef *c = ModChar_Get(rosterId);
    if (outAnim2 != NULL) {
        *outAnim2 = 0;
    }
    if (hasAnim2 != NULL) {
        *hasAnim2 = FALSE;
    }
    if (c == NULL) {
        return 0;
    }
    if (outAnim2 != NULL && c->abilities.tagCarryHoldAnim2 != 0) {
        *outAnim2 = c->abilities.tagCarryHoldAnim2;
        if (hasAnim2 != NULL) {
            *hasAnim2 = TRUE;
        }
    }
    return c->abilities.tagCarryHoldAnim0;
}

u16 ModChar_TagCarryStartAnim0(int rosterId)
{
    const ModCharDef *c = ModChar_Get(rosterId);
    return (c != NULL) ? c->abilities.tagCarryStartAnim0 : 0;
}

u16 ModChar_TrickNeutralAnim0(const Player *p, int *effect)
{
    const ModCharDef *c = ModChar_GetForPlayer(p);
    if (effect != NULL) {
        *effect = (c != NULL) ? c->abilities.trickNeutralEffect : 0;
    }
    return (c != NULL) ? c->abilities.trickNeutralAnim0 : 0;
}

u16 ModChar_TrickUpFollowupAnim0(int rosterId)
{
    const ModCharDef *c = ModChar_Get(rosterId);
    return (c != NULL) ? c->abilities.trickUpFollowupAnim0 : 0;
}

u16 ModChar_TrickDownFollowupAnim0(int rosterId)
{
    const ModCharDef *c = ModChar_Get(rosterId);
    return (c != NULL) ? c->abilities.trickDownFollowupAnim0 : 0;
}

bool32 ModChar_LandResetAnim0(const Player *p, u16 anim0)
{
    const ModCharDef *c = ModChar_GetForPlayer(p);
    if (c == NULL) {
        return FALSE;
    }
    for (int i = 0; i < c->abilities.landResetCount && i < 4; i++) {
        if (c->abilities.landResetFrom[i] == anim0) {
            return TRUE;
        }
    }
    return FALSE;
}

f32 ModChar_DeathImpulse(const Player *p, bool32 underwater)
{
    const ModCharDef *c = ModChar_GetForPlayer(p);
    if (c == NULL) {
        return underwater ? 2.625f : 4.875f;
    }
    return underwater ? c->physics.underwaterDeathImpulse : c->physics.deathImpulse;
}

f32 ModChar_SpindashInitial(const Player *p)
{
    const ModCharDef *c = ModChar_GetForPlayer(p);
    return (c != NULL) ? c->physics.spindashInitial : 2.0f;
}

f32 ModChar_SpindashTapBoost(const Player *p)
{
    const ModCharDef *c = ModChar_GetForPlayer(p);
    return (c != NULL) ? c->physics.spindashTapBoost : 2.0f;
}

f32 ModChar_SpindashMax(const Player *p)
{
    const ModCharDef *c = ModChar_GetForPlayer(p);
    return (c != NULL) ? c->physics.spindashMax : 8.0f;
}

s32 ModChar_RollFriction(const Player *p)
{
    const ModCharDef *c = ModChar_GetForPlayer(p);
    return (c != NULL) ? (s32)lroundf(c->physics.rollFriction * 256.0f) : 8;
}

f32 ModChar_SpindashRelease(const Player *p, int chargeLevel)
{
    const ModCharDef *c = ModChar_GetForPlayer(p);
    int level = chargeLevel;
    if (level < 0) {
        level = 0;
    }
    if (level > MOD_CHAR_SPINDASH_LEVELS - 1) {
        level = MOD_CHAR_SPINDASH_LEVELS - 1;
    }
    if (c == NULL) {
        return 6.0f + (0.375f * (f32)level);
    }
    return c->physics.spindashRelease[level];
}

void ModChar_ApplyGravity(Player *p)
{
    int idx = PlayerIndex(p);
    if (idx >= 0 && sAirHandledThisFrame[idx]) {
        return;
    }
    const ModCharDef *c = ModChar_GetForPlayer(p);
    if (p->moveState & MOVESTATE_80) {
        f32 uwg = (c != NULL) ? c->physics.underwaterGravity : 0.046875f;
        p->qSpeedAirY += (s16)lroundf(uwg * 256.0f);
    } else {
        f32 grav = (c != NULL) ? c->physics.gravity : 0.1640625f;
        p->qSpeedAirY += (s16)lroundf(grav * 256.0f);
    }
}

void ModChar_ApplyAirAccel(Player *p, s32 *outAirAccelQ)
{
    const ModCharDef *c = ModChar_GetForPlayer(p);
    if (c != NULL && c->physics.hasCustomAirAccel) {
        *outAirAccelQ = (s32)lroundf(c->physics.airAccel * 256.0f);
    } else {
        *outAirAccelQ = p->unk90 * 2;
    }
}

s32 ModChar_ScaleSlopeFactor(const Player *p, s32 qSlopeDelta)
{
    const ModCharDef *c = ModChar_GetForPlayer(p);
    if (c == NULL || !c->physics.hasCustomSlope) {
        return qSlopeDelta;
    }
    return (s32)lroundf((f32)qSlopeDelta * (c->physics.slopeFactor / (3.0f / 32.0f)));
}

static bool32 CallHook(const ModCharDef *c, int hook, Player *p, Player *partner)
{
    if (sDispatch == NULL || !(c->hookMask & (1u << hook))) {
        return FALSE;
    }
    return sDispatch((int)(c - sRoster), hook, p, partner);
}

bool32 ModChar_RunGroundMovement(Player *p)
{
    const ModCharDef *c = ModChar_GetForPlayer(p);
    int idx = PlayerIndex(p);
    if (c == NULL || idx < 0) {
        return FALSE;
    }
    if (CallHook(c, MOD_CHAR_HOOK_PHYSICS, p, NULL)) {
        sPhysicsHandledThisFrame[idx] = TRUE;
        sAirHandledThisFrame[idx] = TRUE;
        return TRUE;
    }
    return CallHook(c, MOD_CHAR_HOOK_GROUND_PHYSICS, p, NULL);
}

bool32 ModChar_RunSlopeMovement(Player *p)
{
    const ModCharDef *c = ModChar_GetForPlayer(p);
    int idx = PlayerIndex(p);
    if (c == NULL || idx < 0) {
        return FALSE;
    }
    if (sPhysicsHandledThisFrame[idx]) {
        return TRUE;
    }
    if (CallHook(c, MOD_CHAR_HOOK_PHYSICS, p, NULL)) {
        sPhysicsHandledThisFrame[idx] = TRUE;
        sAirHandledThisFrame[idx] = TRUE;
        return TRUE;
    }
    return CallHook(c, MOD_CHAR_HOOK_SLOPE_PHYSICS, p, NULL);
}

bool32 ModChar_RunAirMovement(Player *p)
{
    const ModCharDef *c = ModChar_GetForPlayer(p);
    int idx = PlayerIndex(p);
    if (c == NULL || idx < 0) {
        return FALSE;
    }
    if (CallHook(c, MOD_CHAR_HOOK_PHYSICS, p, NULL)) {
        sPhysicsHandledThisFrame[idx] = TRUE;
        sAirHandledThisFrame[idx] = TRUE;
        return TRUE;
    }
    if (CallHook(c, MOD_CHAR_HOOK_AIR_PHYSICS, p, NULL)) {
        sAirHandledThisFrame[idx] = TRUE;
        return TRUE;
    }
    return FALSE;
}

void ModChar_OnStageLoad(void)
{
    memset(sPlayerInitDone, 0, sizeof(sPlayerInitDone));
    memset(sPhysicsHandledThisFrame, 0, sizeof(sPhysicsHandledThisFrame));
    memset(sAirHandledThisFrame, 0, sizeof(sAirHandledThisFrame));
}

void ModChar_OnPlayerUpdate(Player *p)
{
    const ModCharDef *c = ModChar_GetForPlayer(p);
    if (c == NULL) {
        return;
    }
    int idx = PlayerIndex(p);
    if (idx >= 0 && !sPlayerInitDone[idx]) {
        sPlayerInitDone[idx] = TRUE;
        CallHook(c, MOD_CHAR_HOOK_INIT, p, NULL);
    }
    CallHook(c, MOD_CHAR_HOOK_UPDATE, p, NULL);
}

/* Re-arm the per-player init hook (used when the harness swaps a player to another
 * roster entry mid-stage without a full character select round-trip). */
void ModChar_RefreshPlayerInit(int playerIndex)
{
    if (playerIndex >= 0 && playerIndex < NUM_MULTI_PLAYER_CHARS) {
        sPlayerInitDone[playerIndex] = FALSE;
    }
}


void ModChar_BeforePlayerState(Player *p)
{
    int idx = PlayerIndex(p);
    if (idx >= 0) {
        sPhysicsHandledThisFrame[idx] = FALSE;
        sAirHandledThisFrame[idx] = FALSE;
    }
    const ModCharDef *c = ModChar_GetForPlayer(p);
    if (c == NULL || c->hookMask == 0 || p->keyInput2 == 0) {
        return;
    }
    const ButtonConfig *bc = &gStageData.buttonConfig;
    bool32 inAir = (p->moveState & MOVESTATE_IN_AIR) != 0;

    if ((p->keyInput2 & bc->jump) && inAir && CallHook(c, MOD_CHAR_HOOK_JUMP_ACTION, p, NULL)) {
        p->keyInput2 &= ~bc->jump;
    }
    if ((p->keyInput2 & bc->attack) && CallHook(c, MOD_CHAR_HOOK_ATTACK, p, NULL)) {
        p->keyInput2 &= ~bc->attack;
    }
    if (p->keyInput2 & bc->trick) {
        bool32 handled;
        if (inAir) {
            handled = CallHook(c, MOD_CHAR_HOOK_TRICK, p, NULL);
        } else {
            Player *partner = &gPlayers[p->charFlags.partnerIndex];
            handled = CallHook(c, MOD_CHAR_HOOK_TAG_ACTION, p, partner);
        }
        if (handled) {
            p->keyInput2 &= ~bc->trick;
        }
    }
}
