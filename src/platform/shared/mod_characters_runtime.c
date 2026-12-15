#include <math.h>
#include <stddef.h>
#include <string.h>

#include "global.h"
#include "core.h"
#include "constants/move_states.h"
#include "game/game.h"
#include "game/save.h"
#include "game/sa3/stage/stage.h"
#include "game/shared/stage/camera.h"
#include "platform/shared/color_store.h"
#include "mod_characters_internal.h"

/*
 * Character runtime physics queries, move selectors, Lua hook dispatchers,
 * slot/effect animation playback, and UI asset queries.
 */

static ModCharHookDispatcher sDispatch = NULL;
static ModCharIntHookDispatcher sIntDispatch = NULL;
static ModCharPairHookDispatcher sPairDispatch = NULL;
static bool8 sPlayerInitDone[NUM_MULTI_PLAYER_CHARS];

/* player:play — a slot shown over the state's own until the state changes */
static struct {
    bool8 active;
    bool8 restart;
    s32 slot;
    s32 variant; /* -1: the slot's own; else 0..65535 */
    s16 speed;
    s16 anim0;
} sPlay[NUM_MULTI_PLAYER_CHARS];

void ModCharInternal_ResetPlayOverlay(void) { memset(sPlay, 0, sizeof(sPlay)); }
void ModCharInternal_ResetPlayerInitDone(void) { memset(sPlayerInitDone, 0, sizeof(sPlayerInitDone)); }

void ModCharInternal_ClearPlayerInitDone(int playerIndex)
{
    if (playerIndex >= 0 && playerIndex < NUM_MULTI_PLAYER_CHARS) {
        sPlayerInitDone[playerIndex] = FALSE;
    }
}

bool32 ModCharInternal_HasPairDispatch(void) { return sPairDispatch != NULL; }

bool32 ModCharInternal_InvokePairDispatch(int idx, int roleCode, int hookKind, Player *self, Player *other)
{
    if (sPairDispatch == NULL) {
        return FALSE;
    }
    return sPairDispatch(idx, roleCode, hookKind, self, other);
}

void ModChar_SetHookDispatcher(ModCharHookDispatcher fn) { sDispatch = fn; }
void ModChar_SetIntHookDispatcher(ModCharIntHookDispatcher fn) { sIntDispatch = fn; }
void ModChar_SetPairHookDispatcher(ModCharPairHookDispatcher fn) { sPairDispatch = fn; }

/* ------------------------------------------------------------------ */
/* Physics & sound queries                                             */
/* ------------------------------------------------------------------ */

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

s32 ModChar_OwnSound(int rosterId, int event)
{
    const ModCharDef *c = ModChar_Get(rosterId);
    return (c != NULL) ? ModSoundTable_Get(&c->sounds, event, 0) : MOD_SOUND_ABSENT;
}

/* ------------------------------------------------------------------ */
/* Step 3C: Ability & movement dispatch                                */
/* ------------------------------------------------------------------ */

const char *ModChar_SelectGroundAttack(const Player *p)
{
    const ModCharDef *c = ModChar_GetForPlayer(p);
    bool32 spec = FALSE;
    const char *pm;
    if (c == NULL) {
        return NULL;
    }
    if (p->unk54 != 0 && !c->abilities.hasAttackCompanion) {
        return "shared.cheese_lent_ground";
    }
    if ((p->keyInput & DPAD_ANY) == DPAD_DOWN) {
        pm = ModChar_ResolvePairMove(p, MOD_PAIR_MOVE_ATTACK_GROUND_DOWN, &spec);
        if (pm != NULL) {
            return pm;
        }
    }
    pm = ModChar_ResolvePairMove(p, MOD_PAIR_MOVE_ATTACK_GROUND, &spec);
    if (spec) {
        return pm;
    }
    if (((p->keyInput & DPAD_ANY) == DPAD_DOWN) && (p->unkC & 0x20) && c->abilities.moveAttackGroundDown[0] != '\0') {
        return c->abilities.moveAttackGroundDown;
    }
    if (c->abilities.moveAttackGround[0] != '\0') {
        return c->abilities.moveAttackGround;
    }
    return NULL;
}

const char *ModChar_SelectAirAttack(const Player *p)
{
    const ModCharDef *c = ModChar_GetForPlayer(p);
    bool32 spec = FALSE;
    const char *pm;
    if (c == NULL) {
        return NULL;
    }
    if (p->unk54 != 0 && !c->abilities.hasAttackCompanion) {
        return "shared.cheese_lent_air";
    }
    if ((p->keyInput & DPAD_ANY) == DPAD_UP) {
        pm = ModChar_ResolvePairMove(p, MOD_PAIR_MOVE_ATTACK_AIR_UP, &spec);
        if (pm != NULL) {
            return pm;
        }
    }
    if ((p->keyInput & DPAD_ANY) == DPAD_DOWN) {
        pm = ModChar_ResolvePairMove(p, MOD_PAIR_MOVE_ATTACK_AIR_DOWN, &spec);
        if (pm != NULL) {
            return pm;
        }
    }
    pm = ModChar_ResolvePairMove(p, MOD_PAIR_MOVE_ATTACK_AIR, &spec);
    if (spec) {
        if (pm != NULL && strcmp(pm, "shared.air_spin") == 0 && (p->moveState & MOVESTATE_2)) {
            return NULL;
        }
        return pm;
    }
    if ((p->keyInput & DPAD_ANY) == DPAD_UP && (p->unkC & 0x10000) && c->abilities.moveAttackAirUp[0] != '\0') {
        return c->abilities.moveAttackAirUp;
    }
    if ((p->keyInput & DPAD_ANY) == DPAD_DOWN && (p->unkC & 0x20000) && c->abilities.moveAttackAirDown[0] != '\0') {
        return c->abilities.moveAttackAirDown;
    }
    if (c->abilities.moveAttackAir[0] != '\0') {
        return c->abilities.moveAttackAir;
    }
    return NULL;
}

const char *ModChar_SelectAirJump(const Player *p)
{
    const ModCharDef *c = ModChar_GetForPlayer(p);
    bool32 spec = FALSE;
    const char *pm;
    if (c == NULL) {
        return NULL;
    }
    if (p->moveState & MOVESTATE_80) {
        pm = ModChar_ResolvePairMove(p, MOD_PAIR_MOVE_UNDERWATER_ACTION_ALT, &spec);
        if (spec && pm != NULL && (p->unkC & 0x400000)) {
            return pm;
        }
        pm = ModChar_ResolvePairMove(p, MOD_PAIR_MOVE_UNDERWATER_ACTION, &spec);
        if (spec) {
            return pm;
        }
        if (c->abilities.moveUnderwater[0] != '\0' || c->abilities.moveUnderwaterAlt[0] != '\0') {
            if (c->abilities.moveUnderwaterAlt[0] != '\0') {
                if (p->unkC & 0x200000) return c->abilities.moveUnderwater;
                if (p->unkC & 0x400000) return c->abilities.moveUnderwaterAlt;
                return NULL;
            }
            return c->abilities.moveUnderwater;
        }
        if (!c->abilities.jumpAirAllowUnderwater && ((p->unkC & 0x180) >> 7) != 1) {
            return NULL;
        }
    }
    pm = ModChar_ResolvePairMove(p, MOD_PAIR_MOVE_JUMP_AIR, &spec);
    if (spec) {
        return pm;
    }
    if (c->abilities.moveJumpAir[0] != '\0') {
        return c->abilities.moveJumpAir;
    }
    return NULL;
}

const char *ModChar_SelectAirTrick(const Player *p)
{
    const ModCharDef *c = ModChar_GetForPlayer(p);
    bool32 spec = FALSE;
    const char *pm;
    if (c == NULL) {
        return NULL;
    }
    if (p->keyInput & DPAD_UP) {
        pm = ModChar_ResolvePairMove(p, MOD_PAIR_MOVE_TRICK_UP, &spec);
        if (spec) {
            return pm;
        }
        return (c->abilities.canAirTrick && c->abilities.moveTrickUp[0] != '\0') ? c->abilities.moveTrickUp : NULL;
    }
    if (p->keyInput & DPAD_DOWN) {
        pm = ModChar_ResolvePairMove(p, MOD_PAIR_MOVE_TRICK_DOWN, &spec);
        if (spec) {
            return pm;
        }
        return (c->abilities.canAirTrick && c->abilities.moveTrickDown[0] != '\0') ? c->abilities.moveTrickDown : NULL;
    }
    if (p->keyInput & (DPAD_LEFT | DPAD_RIGHT)) {
        pm = ModChar_ResolvePairMove(p, MOD_PAIR_MOVE_TRICK_SIDE, &spec);
        if (spec) {
            return pm;
        }
    }
    pm = ModChar_ResolvePairMove(p, MOD_PAIR_MOVE_TRICK_NEUTRAL, &spec);
    if (spec) {
        return pm;
    }
    return (c->abilities.canAirTrick && c->abilities.moveTrickNeutral[0] != '\0') ? c->abilities.moveTrickNeutral : NULL;
}

bool32 ModChar_CanAirTrick(const Player *p)
{
    const ModCharDef *c = ModChar_GetForPlayer(p);
    if (c == NULL) {
        return FALSE;
    }
    if (c->abilities.canAirTrick) {
        return TRUE;
    }
    /* A pair may grant air tricks even when the character's own can_air_trick is false (e.g., Knuckles + mod X). */
    static const ModCharPairMoveCtx kTrickCtxs[] = {
        MOD_PAIR_MOVE_TRICK_UP,
        MOD_PAIR_MOVE_TRICK_DOWN,
        MOD_PAIR_MOVE_TRICK_SIDE,
        MOD_PAIR_MOVE_TRICK_NEUTRAL,
    };
    for (size_t i = 0; i < ARRAY_COUNT(kTrickCtxs); i++) {
        bool32 spec = FALSE;
        const char *mv = ModChar_ResolvePairMove(p, kTrickCtxs[i], &spec);
        if (spec && mv != NULL) {
            return TRUE;
        }
    }
    return FALSE;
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

s32 ModChar_Friction(const Player *p)
{
    const ModCharDef *c = ModChar_GetForPlayer(p);
    return (c != NULL) ? (s32)lroundf(c->physics.friction * 256.0f) : 8;
}

s32 ModChar_JumpReleaseCap(const Player *p, bool32 underwater)
{
    const ModCharDef *c = ModChar_GetForPlayer(p);
    if (c == NULL) {
        return underwater ? Q(1.5) : Q(3);
    }
    return (s32)lroundf((underwater ? c->physics.underwaterJumpReleaseCap : c->physics.jumpReleaseCap) * 256.0f);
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

/* ------------------------------------------------------------------ */
/* Hook dispatchers                                                    */
/* ------------------------------------------------------------------ */

static bool32 CallHook(int rosterId, const ModCharDef *c, int hook, Player *p, Player *partner)
{
    if (sDispatch == NULL || !(c->hookMask & (1u << hook))) {
        return FALSE;
    }
    return sDispatch(rosterId, hook, p, partner);
}

static void DispatchPairHook(Player *p, int hookKind)
{
    const ModCharInteractionRole *roles[4];
    int idxs[4], codes[4];
    int selfId, otherId, n;
    bool32 asPartner;
    Player *mate;
    if (sPairDispatch == NULL || p == NULL) {
        return;
    }
    ModCharInternal_PlayerPairContext(p, &selfId, &otherId, &asPartner);
    if (selfId < 0 || otherId < 0) {
        return;
    }
    mate = &gPlayers[p->charFlags.partnerIndex];
    n = ModCharInternal_CollectPairRoles(selfId, otherId, asPartner, roles, idxs, codes);
    for (int i = 0; i < n; i++) {
        if (roles[i]->hookMask & (1u << hookKind)) {
            sPairDispatch(idxs[i], codes[i], hookKind, p, mate);
            return;
        }
    }
}

void ModChar_OnStageLoad(void) { memset(sPlayerInitDone, 0, sizeof(sPlayerInitDone)); }

void ModChar_OnPlayerUpdate(Player *p)
{
    int rosterId = ModChar_GetPlayerChar(p);
    const ModCharDef *c = ModChar_Get(rosterId);
    if (c == NULL) {
        return;
    }
    int idx = ModCharInternal_PlayerIndex(p);
    if (idx >= 0 && !sPlayerInitDone[idx]) {
        sPlayerInitDone[idx] = TRUE;
        CallHook(rosterId, c, MOD_CHAR_HOOK_INIT, p, NULL);
        DispatchPairHook(p, MOD_PAIR_HOOK_INIT);
    }
    CallHook(rosterId, c, MOD_CHAR_HOOK_UPDATE, p, NULL);
    DispatchPairHook(p, MOD_PAIR_HOOK_UPDATE);
}

static void CallIntHook(int rosterId, const ModCharDef *c, int hook, Player *p, int argc, int a0, int a1, int a2)
{
    if (sIntDispatch == NULL || c == NULL || !(c->hookMask & (1u << hook))) {
        return;
    }
    sIntDispatch(rosterId, hook, p, argc, a0, a1, a2);
}

void ModChar_OnHurt(Player *p)
{
    int rosterId = ModChar_GetPlayerChar(p);
    const ModCharDef *c = ModChar_Get(rosterId);
    if (c != NULL) {
        CallHook(rosterId, c, MOD_CHAR_HOOK_HURT, p, NULL);
    }
}

void ModChar_OnDeath(Player *p)
{
    int rosterId = ModChar_GetPlayerChar(p);
    const ModCharDef *c = ModChar_Get(rosterId);
    if (c != NULL) {
        CallHook(rosterId, c, MOD_CHAR_HOOK_DEATH, p, NULL);
    }
}

void ModChar_OnRingGain(Player *p, int count, int total)
{
    int rosterId = ModChar_GetPlayerChar(p);
    const ModCharDef *c = ModChar_Get(rosterId);
    if (c != NULL) {
        CallIntHook(rosterId, c, MOD_CHAR_HOOK_RING_GAIN, p, 2, count, total, 0);
    }
}

void ModChar_OnRingLoss(Player *p, int count)
{
    int rosterId = ModChar_GetPlayerChar(p);
    const ModCharDef *c = ModChar_Get(rosterId);
    if (c != NULL) {
        CallIntHook(rosterId, c, MOD_CHAR_HOOK_RING_LOSS, p, 1, count, 0, 0);
    }
}

void ModChar_OnStageClear(Player *p, int level, int timer, int rings)
{
    int rosterId = ModChar_GetPlayerChar(p);
    const ModCharDef *c = ModChar_Get(rosterId);
    if (c != NULL) {
        CallIntHook(rosterId, c, MOD_CHAR_HOOK_STAGE_CLEAR, p, 3, level, timer, rings);
    }
}

/* Re-arm the per-player init hook (used when the harness swaps a player to another
 * roster entry mid-stage without a full character select round-trip). */
void ModChar_RefreshPlayerInit(int playerIndex)
{
    if (playerIndex >= 0 && playerIndex < NUM_MULTI_PLAYER_CHARS) {
        sPlayerInitDone[playerIndex] = FALSE;
    }
}

/* ------------------------------------------------------------------ */
/* Slot & effect animation playback                                    */
/* ------------------------------------------------------------------ */

static const ModCharAnimRef *SlotRef(const ModCharDef *c, int slot)
{
    if (c == NULL || slot < 0 || (u32)slot >= c->slotCount || !c->slots[slot].set || c->slots[slot].anim < 0) {
        return NULL;
    }
    return &c->slots[slot];
}

bool32 ModChar_SlotAnim(int rosterId, int slot, s16 *anim, u16 *variant)
{
    const ModCharAnimRef *r = SlotRef(ModChar_Get(rosterId), slot);
    if (r == NULL) {
        return FALSE;
    }
    if (anim != NULL) {
        *anim = r->anim;
    }
    if (variant != NULL) {
        *variant = r->variant;
    }
    return TRUE;
}

bool32 ModChar_PlayerSlot(const Player *p, int slot, s16 *anim, u16 *variant)
{
    int selfId, otherId;
    bool32 asPartner;
    ModCharInternal_PlayerPairContext(p, &selfId, &otherId, &asPartner);
    if (selfId < 0) {
        return FALSE;
    }
    if (otherId >= 0 && ModChar_ResolvePairSlot(selfId, otherId, asPartner, slot, anim, variant)) {
        return TRUE;
    }
    return ModChar_SlotAnim(selfId, slot, anim, variant);
}

bool32 ModChar_IsSlotAnim(const Player *p, int slot, s16 anim)
{
    s16 resolved;
    return ModChar_PlayerSlot(p, slot, &resolved, NULL) && resolved == anim;
}

int ModChar_PlayerSlotOfAnim(const Player *p, s16 anim)
{
    const ModCharDef *c = ModChar_GetForPlayer(p);
    int selfId, otherId;
    bool32 asPartner;
    if (c == NULL || anim < 0) {
        return -1;
    }
    ModCharInternal_PlayerPairContext(p, &selfId, &otherId, &asPartner);
    if (otherId >= 0) {
        const ModCharInteractionRole *roles[4];
        int n = ModCharInternal_CollectPairRoles(selfId, otherId, asPartner, roles, NULL, NULL);
        for (int i = 0; i < n; i++) {
            for (u32 k = 0; k < roles[i]->animOverrideCount; k++) {
                if (roles[i]->animOverrides[k].ref.set && roles[i]->animOverrides[k].ref.anim == anim) {
                    return roles[i]->animOverrides[k].slot;
                }
            }
        }
    }
    for (u32 i = 0; i < c->slotCount; i++) {
        if (c->slots[i].set && c->slots[i].anim == anim) {
            return (int)i;
        }
    }
    return -1;
}

int ModChar_PlayerCurrentSlot(const Player *p)
{
    int idx = ModCharInternal_PlayerIndex(p);
    int slot;
    if (idx < 0) {
        return -1;
    }
    if (sPlay[idx].active) {
        return sPlay[idx].slot;
    }
    slot = ModChar_StateSlot(p->charFlags.anim0);
    if (slot >= 0 && ModChar_IsSlotAnim(p, slot, p->charFlags.anim2)) {
        return slot;
    }
    return ModChar_PlayerSlotOfAnim(p, p->charFlags.anim2);
}

void ModChar_PlaySlot(Player *p, int slot, int variant, int speed, bool32 restart)
{
    int idx = ModCharInternal_PlayerIndex(p);
    if (idx < 0 || slot < 0 || slot >= ModChar_SlotCount()) {
        return;
    }
    if (sPlay[idx].active && sPlay[idx].slot == slot && !restart) {
        sPlay[idx].variant = variant;
        sPlay[idx].speed = (s16)speed;
        return;
    }
    sPlay[idx].active = TRUE;
    sPlay[idx].restart = TRUE;
    sPlay[idx].slot = slot;
    sPlay[idx].variant = variant;
    sPlay[idx].speed = (s16)speed;
    sPlay[idx].anim0 = (s16)p->charFlags.anim0;
}

void ModChar_ApplyPlay(Player *p, Sprite2 *s, AnimId *anim, u16 *variant)
{
    int idx = ModCharInternal_PlayerIndex(p);
    s16 a;
    u16 v;
    if (idx < 0 || !sPlay[idx].active) {
        return;
    }
    if (p->charFlags.anim0 != sPlay[idx].anim0 || !ModChar_PlayerSlot(p, sPlay[idx].slot, &a, &v)) {
        sPlay[idx].active = FALSE; /* the state changed: its own animation again */
        return;
    }
    *anim = a;
    *variant = (sPlay[idx].variant >= 0) ? (u16)sPlay[idx].variant : v;
    if (sPlay[idx].speed > 0) {
        s->animSpeed = (u8)sPlay[idx].speed;
    }
    if (sPlay[idx].restart) {
        sPlay[idx].restart = FALSE;
        p->charFlags.someFlag1 = 1; /* the sprite starts the animation again */
    }
}

bool32 ModChar_EffectAnim(int rosterId, int effect, s16 *anim, u16 *variant)
{
    const ModCharDef *c = ModChar_Get(rosterId);
    if (c == NULL || effect < 0 || (u32)effect >= c->effectCount || !c->effects[effect].set || c->effects[effect].anim < 0) {
        return FALSE;
    }
    if (anim != NULL) {
        *anim = c->effects[effect].anim;
    }
    if (variant != NULL) {
        *variant = c->effects[effect].variant;
    }
    return TRUE;
}

typedef struct {
    Sprite s;
    Player *p;
    s32 dx;
    s32 dy;
} ModCharEffectTask;

/* An effect plays once at the player (following it) and is gone when its animation ends. */
static void Task_ModCharEffect(void)
{
    ModCharEffectTask *e = TASK_DATA(gCurTask);
    Player *p = e->p;
    s32 dx = (p->moveState & MOVESTATE_FACING_LEFT) ? -e->dx : e->dx;
    e->s.x = I(p->qWorldX) + dx - gCamera.x;
    e->s.y = I(p->qWorldY) + e->dy - gCamera.y;
    if (p->moveState & MOVESTATE_FACING_LEFT) {
        e->s.frameFlags &= ~SPRITE_FLAG_MASK_X_FLIP;
    } else {
        e->s.frameFlags |= SPRITE_FLAG_MASK_X_FLIP;
    }
    if (UpdateSpriteAnimation(&e->s) == ACMD_RESULT__ENDED) {
        TaskDestroy(gCurTask);
        return;
    }
    DisplaySprite(&e->s);
}

bool32 ModChar_SpawnEffect(Player *p, int effect, s32 dx, s32 dy)
{
    s16 anim;
    u16 variant;
    struct Task *t;
    ModCharEffectTask *e;
    if (p == NULL || !ModChar_EffectAnim(ModChar_GetPlayerChar(p), effect, &anim, &variant)) {
        return FALSE;
    }
    t = TaskCreate(Task_ModCharEffect, sizeof(ModCharEffectTask), 0x3100U, 0U, NULL);
    if (t == NULL) {
        return FALSE;
    }
    e = TASK_DATA(t);
    memset(e, 0, sizeof(*e));
    e->p = p;
    e->dx = dx;
    e->dy = dy;
    e->s.anim = anim;
    e->s.variant = variant;
    e->s.prevVariant = -1;
    e->s.prevAnim = -1;
    e->s.frameFlags = 0x1000;
    e->s.oamFlags = SPRITE_OAM_ORDER(15);
    e->s.animSpeed = SPRITE_ANIM_SPEED(1.0);
    e->s.hitboxes[0].index = -1;
    e->s.look = ModChar_Look(ModChar_GetPlayerChar(p), MOD_CHAR_LOOK_NORMAL);
    return TRUE;
}

/* ------------------------------------------------------------------ */
/* UI queries                                                          */
/* ------------------------------------------------------------------ */

static bool32 UiRef(int rosterId, size_t offset, s16 *anim, u16 *variant)
{
    const ModCharDef *c = ModChar_Get(rosterId);
    const ModCharAnimRef *r;
    if (c == NULL) {
        return FALSE;
    }
    r = (const ModCharAnimRef *)((const u8 *)&c->ui + offset);
    if (!r->set || r->anim < 0) {
        return FALSE;
    }
    if (anim != NULL) {
        *anim = r->anim;
    }
    if (variant != NULL) {
        *variant = r->variant;
    }
    return TRUE;
}

bool32 ModChar_LifeIcon(int rosterId, s16 *anim, u16 *variant) { return UiRef(rosterId, offsetof(ModCharUi, lifeIcon), anim, variant); }
bool32 ModChar_IntroName(int rosterId, s16 *anim, u16 *variant) { return UiRef(rosterId, offsetof(ModCharUi, introName), anim, variant); }
bool32 ModChar_IntroNameWidths(int rosterId, s16 *wLeft, s16 *wRight)
{
    const ModCharDef *c = ModChar_Get(rosterId);
    if (c == NULL || (c->ui.introNameWidthLeft == 0 && c->ui.introNameWidthRight == 0)) {
        return FALSE;
    }
    if (wLeft != NULL) *wLeft = c->ui.introNameWidthLeft;
    if (wRight != NULL) *wRight = c->ui.introNameWidthRight;
    return TRUE;
}
bool32 ModChar_ItemBoxIcon(int rosterId, s16 *anim, u16 *variant) { return UiRef(rosterId, offsetof(ModCharUi, itemBoxIcon), anim, variant); }
bool32 ModChar_OmochaoAnim(int rosterId, s16 *anim, u16 *variant) { return UiRef(rosterId, offsetof(ModCharUi, omochao), anim, variant); }

bool32 ModChar_SelectPortrait(int rosterId, s16 *anim, u16 *variant) { return UiRef(rosterId, offsetof(ModCharUi, selectPortrait), anim, variant); }
bool32 ModChar_SelectNameTagForLang(int rosterId, const char *lang, s16 *anim, u16 *variant)
{
    const ModCharDef *c = ModChar_Get(rosterId);
    if (c == NULL) {
        return FALSE;
    }
    return ModCharInternal_ResolveLangAnim(c->ui.selectNameTagByLang, c->ui.selectNameTagByLangCount, lang, &c->ui.selectNameTag, anim,
                                           variant);
}
bool32 ModChar_SelectNameTag(int rosterId, s16 *anim, u16 *variant) { return ModChar_SelectNameTagForLang(rosterId, NULL, anim, variant); }
bool32 ModChar_SelectWheelIcon(int rosterId, s16 *anim, u16 *variant) { return UiRef(rosterId, offsetof(ModCharUi, selectWheelIcon), anim, variant); }
bool32 ModChar_SelectLocked(int rosterId, s16 *anim, u16 *variant) { return UiRef(rosterId, offsetof(ModCharUi, selectLocked), anim, variant); }
u16 ModChar_SelectColors(int rosterId)
{
    const ModCharDef *c = ModChar_Get(rosterId);
    return (c != NULL) ? c->ui.selectColors : COLORS_NONE;
}

bool32 ModChar_ResultsName(int rosterId, s16 *anim, u16 *variant, s16 *width)
{
    const ModCharDef *c = ModChar_Get(rosterId);
    if (!UiRef(rosterId, offsetof(ModCharUi, resultsName), anim, variant)) {
        return FALSE;
    }
    if (width != NULL) *width = c->ui.resultsNameWidth;
    return TRUE;
}
bool32 ModChar_OpeningName(int rosterId, s16 *anim, u16 *variant) { return UiRef(rosterId, offsetof(ModCharUi, openingName), anim, variant); }
bool32 ModChar_TimeRecordIcon(int rosterId, s16 *anim, u16 *variant, s16 *wJp, s16 *wEn)
{
    static const u16 kVanillaJpVar[NUM_CHARACTERS] = { 10, 14, 11, 12, 13 };
    static const u16 kVanillaEnVar[NUM_CHARACTERS] = { 3, 7, 4, 5, 6 };
    static const s16 kVanillaWJp[NUM_CHARACTERS] = { 40, 40, 40, 48, 32 };
    static const s16 kVanillaWEn[NUM_CHARACTERS] = { 40, 40, 40, 52, 32 };
    bool32 isJp = (LOADED_SAVE->language == 0);
    const ModCharDef *c = ModChar_Get(rosterId);

    if (UiRef(rosterId, offsetof(ModCharUi, timeRecordIcon), anim, variant)) {
        if (isJp && anim != NULL && variant != NULL && *anim == 1105 && *variant >= 3 && *variant <= 7) {
            *anim = 1036;
            *variant = (u16)(*variant + 7);
        }
        if (wJp != NULL) {
            *wJp = (c != NULL && c->ui.timeRecordWidthJp > 0) ? c->ui.timeRecordWidthJp
                 : ((rosterId >= 0 && rosterId < NUM_CHARACTERS) ? kVanillaWJp[rosterId] : 32);
        }
        if (wEn != NULL) {
            *wEn = (c != NULL && c->ui.timeRecordWidthEn > 0) ? c->ui.timeRecordWidthEn
                 : ((rosterId >= 0 && rosterId < NUM_CHARACTERS) ? kVanillaWEn[rosterId] : 32);
        }
        return TRUE;
    }
    if (rosterId >= 0 && rosterId < NUM_CHARACTERS) {
        if (anim != NULL) *anim = isJp ? 1036 : 1105;
        if (variant != NULL) *variant = isJp ? kVanillaJpVar[rosterId] : kVanillaEnVar[rosterId];
        if (wJp != NULL) *wJp = kVanillaWJp[rosterId];
        if (wEn != NULL) *wEn = kVanillaWEn[rosterId];
        return TRUE;
    }
    if (ModChar_IntroName(rosterId, anim, variant) || ModChar_LifeIcon(rosterId, anim, variant)) {
        if (wJp != NULL) *wJp = 32;
        if (wEn != NULL) *wEn = 32;
        return TRUE;
    }
    return FALSE;
}
bool32 ModChar_BonusIcon(int rosterId, s16 *anim, u16 *variant)
{
    if (UiRef(rosterId, offsetof(ModCharUi, bonusIcon), anim, variant)) {
        return TRUE;
    }
    return ModChar_LifeIcon(rosterId, anim, variant);
}
bool32 ModChar_MpIndicator(int rosterId, s16 *anim, u16 *variant) { return UiRef(rosterId, offsetof(ModCharUi, mpIndicator), anim, variant); }
const ModCharCreditsUi *ModChar_CreditsUi(int rosterId)
{
    const ModCharDef *c = ModChar_Get(rosterId);
    return (c != NULL && c->ui.credits.set) ? &c->ui.credits : NULL;
}
const ModCharSpecialStage *ModChar_SpecialStage(int rosterId)
{
    const ModCharDef *c = ModChar_Get(rosterId);
    return (c != NULL && c->specialStage.set) ? &c->specialStage : NULL;
}
u16 ModChar_MpBgColors(int rosterId)
{
    const ModCharDef *c = ModChar_Get(rosterId);
    return (c != NULL) ? c->colors.mpBg : COLORS_NONE;
}
