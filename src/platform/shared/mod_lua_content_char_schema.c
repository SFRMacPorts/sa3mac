#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "global.h"
#include "platform/shared/grow_list.h"
#include "platform/shared/json_lite.h"
#include "platform/shared/lua_data.h"
#include "platform/shared/mod_characters.h"
#include "platform/shared/mod_content.h"
#include "platform/shared/mod_events.h"
#include "platform/shared/mod_lua.h"
#include "platform/shared/mod_lua_audio.h"
#include "mod_lua_content_internal.h"
#include "platform/shared/mod_player_states.h"
#include "platform/shared/mod_sprites.h"
#include "platform/shared/sprite_store.h"

/*
 * Character schema descriptors, missing-field report formatting,
 * validation helpers, and physics / ability / collision-shape readers.
 */

/* ---------- the character format (Step 3C3: one format, every field written) ----------
 *
 * A character is one complete table (characters/<id>.lua, or sa3.characters.add / replace): every
 * field below is required, an optional one is marked. A definition that lacks fields is refused
 * with one message that lists each missing field, what it is and Sonic's value (read from Sonic's
 * definition as it stands). Animations, effects, ui pictures, colour lists and looks are named by id
 * and found once every content folder has loaded (ModLuaContent_ResolveCharacters).
 */

static const ModLuaCharField kCharFields[] = {
    { "name", "the name the menus show, up to 23 characters" },
    { "unlocked", "true: playable from the start; false: once sa3.characters.unlock(id) runs" },
    { "select_order", "its place in select order; a new game starts with the first two playable characters" },
    { "limbs", "its limb/attachment sprites, a list of { anim =, follow =, offset_x =, offset_y =, show_on = } (may be empty)" },
    { "physics", "how it moves: every physics field" },
    { "animations", "the animation of every slot it needs, { idle = \"sonic.idle\", ... }" },
    { "effects", "the sprite the engine starts at it for each effect slot (an animation, or false)" },
    { "sounds", "the cue of every player sound event (or false for silence)" },
    { "abilities", "its moves and abilities" },
    { "ui", "its pictures outside its own sprite" },
    { "colors", "its colour lists, { normal =, underwater = }" },
    { "looks", "its look in each state, { normal, underwater, tag_flash, afterimage, super }" },
    { "interactions", "how it works with other characters, { anyone = {}, [id] = { as_leader =, as_partner = } }" },
    { "collision", "its collision boxes by shape, { standing = { width, height }, curled = { width, height }, ... } in pixels" },
    { "boxes_follow_collision",
      "true: hurt and attack boxes that come with another character's animations follow its collision box; false: used as written" },
};

/* optional: the engine's character slot, per-move tuning overrides, companion id, special_stage, name_by_lang, and the Lua hooks */
static const char *const kCharOptional[] = { "number", "tuning", "companion", "special_stage", "name_by_lang" };

static const ModLuaCharPhysField kPhysFields[] = {
    { "max_speed", PHYS_NUM, offsetof(ModCharPhysics, maxSpeed), 0, "top running speed, px/frame" },
    { "boost_speed", PHYS_NUM, offsetof(ModCharPhysics, boostSpeed), 0, "top speed in boost mode, px/frame" },
    { "top_speed_margin", PHYS_NUM, offsetof(ModCharPhysics, topSpeedMargin), 0, "px/frame a slope or spring may take it over the top speed" },
    { "ring_accel", PHYS_LIST, offsetof(ModCharPhysics, ringAccel), MOD_CHAR_RING_SPEED_CNT,
      "ground acceleration at ring-speed levels 0..4, five numbers, px/frame^2" },
    { "accel", PHYS_ACCEL, offsetof(ModCharPhysics, accel), 0, "ground acceleration, px/frame^2 (ring_accel is scaled by accel / (12/256))" },
    { "decel", PHYS_NUM, offsetof(ModCharPhysics, decel), 0, "braking, px/frame^2" },
    { "air_accel", PHYS_AIR_ACCEL, offsetof(ModCharPhysics, airAccel), 0,
      "acceleration in the air, px/frame^2, or \"twice_accel\": twice the ground acceleration in force (the game's rule)" },
    { "jump_force", PHYS_NUM, offsetof(ModCharPhysics, jumpForce), 0, "jump speed, px/frame" },
    { "underwater_jump_force", PHYS_NUM, offsetof(ModCharPhysics, underwaterJumpForce), 0, "jump speed under water, px/frame" },
    { "gravity", PHYS_NUM, offsetof(ModCharPhysics, gravity), 0, "gravity, px/frame^2" },
    { "underwater_gravity", PHYS_NUM, offsetof(ModCharPhysics, underwaterGravity), 0, "gravity under water, px/frame^2" },
    { "slope_factor", PHYS_SLOPE, offsetof(ModCharPhysics, slopeFactor), 0, "how much slopes speed it up and slow it down (0..16)" },
    { "knockback", PHYS_LIST, offsetof(ModCharPhysics, knockbackX), 2, "the speed a hit throws it back, { x, y } px/frame" },
    { "death_impulse", PHYS_NUM, offsetof(ModCharPhysics, deathImpulse), 0, "the bounce when it dies, px/frame" },
    { "underwater_death_impulse", PHYS_NUM, offsetof(ModCharPhysics, underwaterDeathImpulse), 0, "the bounce when it dies under water, px/frame" },
    { "spindash_initial", PHYS_NUM, offsetof(ModCharPhysics, spindashInitial), 0, "spin dash charge when it starts, px/frame" },
    { "spindash_tap_boost", PHYS_NUM, offsetof(ModCharPhysics, spindashTapBoost), 0, "spin dash charge added by each tap, px/frame" },
    { "spindash_max", PHYS_NUM, offsetof(ModCharPhysics, spindashMax), 0, "the most spin dash charge, px/frame" },
    { "roll_friction", PHYS_NUM, offsetof(ModCharPhysics, rollFriction), 0, "speed lost each frame while rolling, px/frame^2" },
    { "spindash_release", PHYS_LIST, offsetof(ModCharPhysics, spindashRelease), MOD_CHAR_SPINDASH_LEVELS,
      "the speed a spin dash lets go at, by charge level 0..8, nine numbers, px/frame" },
    { "friction", PHYS_NUM, offsetof(ModCharPhysics, friction), 0, "speed lost each frame on the ground with no direction held, px/frame^2" },
    { "jump_release_cap", PHYS_NUM, offsetof(ModCharPhysics, jumpReleaseCap), 0,
      "the upward speed a jump is cut to when the jump button is let go, px/frame" },
    { "underwater_jump_release_cap", PHYS_NUM, offsetof(ModCharPhysics, underwaterJumpReleaseCap), 0,
      "the same under water, px/frame" },
};

static const ModLuaCharAbilityField kAbilityFields[] = {
    { "can_fly", AB_FLAG, offsetof(ModCharAbilities, canFly), "true: it flies (partner AI, bosses and objects ask)" },
    { "can_glide", AB_FLAG, offsetof(ModCharAbilities, canGlide), "true: it glides" },
    { "can_climb", AB_FLAG, offsetof(ModCharAbilities, canClimb), "true: it climbs walls" },
    { "can_air_dash", AB_FLAG, offsetof(ModCharAbilities, canAirDash), "true: it dashes in the air" },
    { "can_hammer_bounce", AB_FLAG, offsetof(ModCharAbilities, canHammerBounce), "true: it bounces on its hammer" },
    { "has_attack_companion", AB_FLAG, offsetof(ModCharAbilities, hasAttackCompanion), "true: a companion attacks for it (Cheese)" },
    { "is_super_capable", AB_FLAG, offsetof(ModCharAbilities, isSuperCapable), "true: it can turn super" },
    { "can_homing_scan", AB_FLAG, offsetof(ModCharAbilities, canHomingScan), "true: its air jump looks for a homing target" },
    { "can_glide_target_scan", AB_FLAG, offsetof(ModCharAbilities, canGlideTargetScan), "true: its glide looks for a target" },
    { "can_air_trick", AB_FLAG, offsetof(ModCharAbilities, canAirTrick), "true: the trick button does air tricks" },
    { "jump_air_allow_underwater", AB_FLAG, offsetof(ModCharAbilities, jumpAirAllowUnderwater), "true: its air jump works under water" },
    { "jump_air_cancels_tag_charge", AB_FLAG, offsetof(ModCharAbilities, jumpAirCancelsTagCharge),
      "true: jump in the air drops a tag charge even with no air move" },
    { "jump_air", AB_MOVE, offsetof(ModCharAbilities, moveJumpAir), "the move for jump in the air (a move id, or false)" },
    { "underwater_action", AB_MOVE, offsetof(ModCharAbilities, moveUnderwater), "the move for jump in the air under water (or false)" },
    { "underwater_action_alt", AB_MOVE, offsetof(ModCharAbilities, moveUnderwaterAlt), "the second underwater move (or false)" },
    { "attack_ground", AB_MOVE, offsetof(ModCharAbilities, moveAttackGround), "the attack on the ground (or false: from interactions)" },
    { "attack_ground_down", AB_MOVE, offsetof(ModCharAbilities, moveAttackGroundDown), "the attack on the ground holding down (or false)" },
    { "attack_air", AB_MOVE, offsetof(ModCharAbilities, moveAttackAir), "the attack in the air (or false: from interactions)" },
    { "attack_air_up", AB_MOVE, offsetof(ModCharAbilities, moveAttackAirUp), "the attack in the air holding up (or false)" },
    { "attack_air_down", AB_MOVE, offsetof(ModCharAbilities, moveAttackAirDown), "the attack in the air holding down (or false)" },
    { "trick_up", AB_MOVE, offsetof(ModCharAbilities, moveTrickUp), "the up air trick (or false)" },
    { "trick_down", AB_MOVE, offsetof(ModCharAbilities, moveTrickDown), "the down air trick (or false)" },
    { "trick_neutral", AB_MOVE, offsetof(ModCharAbilities, moveTrickNeutral), "the forward air trick (or false)" },
    { "tag_start", AB_SLOT, offsetof(ModCharAbilities, tagStart), "the slot shown when it starts a tag attack (or false)" },
    { "tag_carry_start", AB_SLOT, offsetof(ModCharAbilities, tagCarryStart),
      "the slot shown riding a partner who glides off in the tag action (or false)" },
    { "tag_carry_hold", AB_SLOT, offsetof(ModCharAbilities, tagCarryHold), "the same while the partner turns (or false)" },
    { "partner_carry", AB_SLOT2, offsetof(ModCharAbilities, partnerCarry),
      "the slots of riding a gliding partner, { gliding, turning } (or false)" },
    { "partner_boost", AB_SLOT, offsetof(ModCharAbilities, partnerBoost), "the slot of the up air trick's launch (or false)" },
    { "partner_fly_launch", AB_SLOT, offsetof(ModCharAbilities, partnerFlyLaunch), "the slot of the forward air trick's launch (or false)" },
    { "trick_neutral_slot", AB_SLOT, offsetof(ModCharAbilities, trickNeutralSlot), "the slot of the neutral air trick (or false)" },
    { "trick_up_followup", AB_SLOT, offsetof(ModCharAbilities, trickUpFollowup), "the slot after the up air trick (or false)" },
    { "trick_down_followup", AB_SLOT, offsetof(ModCharAbilities, trickDownFollowup), "the slot after the down air trick (or false)" },
    { "land_reset", AB_SLOTS, offsetof(ModCharAbilities, landReset),
      "the slots it lands from as a plain landing (a list, may be empty)" },
};

static const ModLuaCharField kUiFields[] = {
    { "life_icon", "the stage HUD's life icon (an animation, { id, variant }, or false)" },
    { "intro_name", "its name on the stage intro (an animation, { id, variant }, or false)" },
    { "itembox_icon", "its 1-UP item box icon (an animation, { id, variant }, or false)" },
    { "omochao", "Omochao's look when it picks him up (an animation, { id, variant }, or false)" },
};

static const ModLuaCharField kColorFields[] = {
    { "normal", "the colour list its poses are drawn in (an id)" },
    { "underwater", "its colours under water: a colour list, { [zone] = list } for the zones with water, or false (the zone's water look)" },
};

static const char *const kLookNames[MOD_CHAR_LOOK_COUNT] = { "normal", "underwater", "tag_flash", "afterimage", "super", "hit_flash" };
static const char *const kLookWhat[MOD_CHAR_LOOK_COUNT] = {
    "its look in its normal colours (a look id, a table of effects, or false)",
    "its look under water (a look, or false)",
    "its look in the tag action's flash (a look, or false: the game's derived look)",
    "the look of its afterimages (a look, or false)",
    "its look in super form (a look, or false: the game's derived look)",
    "its look during hit flash (a look, or false)",
};

const ModLuaCharField *ModLuaContent_CharFields(size_t *count)
{
    *count = ARRAY_COUNT(kCharFields);
    return kCharFields;
}

const char *const *ModLuaContent_CharOptional(size_t *count)
{
    *count = ARRAY_COUNT(kCharOptional);
    return kCharOptional;
}

const ModLuaCharPhysField *ModLuaContent_PhysFields(size_t *count)
{
    *count = ARRAY_COUNT(kPhysFields);
    return kPhysFields;
}

const ModLuaCharAbilityField *ModLuaContent_AbilityFields(size_t *count)
{
    *count = ARRAY_COUNT(kAbilityFields);
    return kAbilityFields;
}

const ModLuaCharField *ModLuaContent_UiFields(size_t *count)
{
    *count = ARRAY_COUNT(kUiFields);
    return kUiFields;
}

const ModLuaCharField *ModLuaContent_ColorFields(size_t *count)
{
    *count = ARRAY_COUNT(kColorFields);
    return kColorFields;
}

const char *const *ModLuaContent_LookNames(size_t *count)
{
    *count = ARRAY_COUNT(kLookNames);
    return kLookNames;
}

const char *const *ModLuaContent_LookWhat(size_t *count)
{
    *count = ARRAY_COUNT(kLookWhat);
    return kLookWhat;
}

/* ---- the one message that lists every missing field ---- */

void ModLuaContent_AppendF(char *out, size_t size, size_t *len, const char *fmt, ...)
{
    va_list ap;
    int n;
    if (*len + 1 >= size) {
        return;
    }
    va_start(ap, fmt);
    n = vsnprintf(out + *len, size - *len, fmt, ap);
    va_end(ap);
    if (n > 0) {
        *len = (*len + (size_t)n < size) ? *len + (size_t)n : size - 1;
    }
}

/* A Lua value written the way a file writes it, kept short. */
static void FormatValue(lua_State *L, int idx, char *out, size_t size, int depth)
{
    size_t len = 0;
    idx = lua_absindex(L, idx);
    out[0] = '\0';
    switch (lua_type(L, idx)) {
        case LUA_TNIL:
            ModLuaContent_AppendF(out, size, &len, "none");
            break;
        case LUA_TBOOLEAN:
            ModLuaContent_AppendF(out, size, &len, "%s", lua_toboolean(L, idx) ? "true" : "false");
            break;
        case LUA_TNUMBER:
            if (lua_isinteger(L, idx)) {
                ModLuaContent_AppendF(out, size, &len, "%lld", (long long)lua_tointeger(L, idx));
            } else {
                ModLuaContent_AppendF(out, size, &len, "%.10g", (double)lua_tonumber(L, idx));
            }
            break;
        case LUA_TSTRING:
            ModLuaContent_AppendF(out, size, &len, "\"%s\"", lua_tostring(L, idx));
            break;
        case LUA_TTABLE: {
            lua_Integer seq = (lua_Integer)lua_rawlen(L, idx);
            int items = 0;
            char item[160];
            if (depth >= 2) {
                ModLuaContent_AppendF(out, size, &len, "{ ... }");
                break;
            }
            ModLuaContent_AppendF(out, size, &len, "{");
            for (lua_Integer i = 1; i <= seq; i++) {
                if (items++ >= 6) {
                    ModLuaContent_AppendF(out, size, &len, " ...,");
                    break;
                }
                lua_rawgeti(L, idx, i);
                FormatValue(L, -1, item, sizeof(item), depth + 1);
                lua_pop(L, 1);
                ModLuaContent_AppendF(out, size, &len, " %s,", item);
            }
            lua_pushnil(L);
            while (lua_next(L, idx) != 0) {
                if (lua_isinteger(L, -2) && lua_tointeger(L, -2) >= 1 && lua_tointeger(L, -2) <= seq) {
                    lua_pop(L, 1);
                    continue;
                }
                if (items++ >= 6) {
                    ModLuaContent_AppendF(out, size, &len, " ...,");
                    lua_pop(L, 2);
                    break;
                }
                FormatValue(L, -1, item, sizeof(item), depth + 1);
                if (lua_type(L, -2) == LUA_TSTRING) {
                    ModLuaContent_AppendF(out, size, &len, " %s = %s,", lua_tostring(L, -2), item);
                } else {
                    ModLuaContent_AppendF(out, size, &len, " [%s] = %s,", lua_isinteger(L, -2) ? "n" : "?", item);
                }
                lua_pop(L, 1);
            }
            if (len > 1 && out[len - 1] == ',') {
                out[--len] = '\0';
            }
            ModLuaContent_AppendF(out, size, &len, items ? " }" : "}");
            break;
        }
        default:
            ModLuaContent_AppendF(out, size, &len, "a %s", luaL_typename(L, idx));
            break;
    }
}

/* Sonic's definition for the message: as it stands, or (before it has loaded: amy.lua loads before
 * sonic.lua) the game's file of it. FALSE (nothing pushed) when neither can be read. */
bool32 ModLuaContent_PushSonicDef(lua_State *L)
{
    char path[1024], err[300];
    JsonValue *v;
    Content_PushDef(L, &gContentCharacters, "sonic");
    if (lua_istable(L, -1)) {
        return TRUE;
    }
    lua_pop(L, 1);
    if (!ModLua_VanillaPath("characters/sonic.lua", path, sizeof(path)) || (v = LuaData_ParseFile(path, err, sizeof(err))) == NULL) {
        return FALSE;
    }
    ModLuaApi_PushJson(L, v);
    Json_Free(v);
    return TRUE;
}

/* Sonic's value of section.key (section NULL: a top-level field). */
static void SonicValue(ModLuaCharMissing *m, const char *section, const char *key, char *out, size_t size)
{
    lua_State *L = m->L;
    if (m->sonic == 0) {
        snprintf(out, size, "not loaded yet");
        return;
    }
    lua_pushvalue(L, m->sonic);
    if (section != NULL) {
        lua_getfield(L, -1, section);
        lua_remove(L, -2);
    }
    if (lua_istable(L, -1)) {
        lua_getfield(L, -1, key);
        FormatValue(L, -1, out, size, 0);
        lua_pop(L, 1);
    } else {
        snprintf(out, size, "none");
    }
    lua_pop(L, 1);
}

void ModLuaContent_Miss(ModLuaCharMissing *m, const char *section, const char *key, const char *what)
{
    char sonic[256];
    m->count++;
    if (m->len + 600 >= CHAR_MISSING_MAX) {
        return; /* counted in "and N more" */
    }
    m->shown++;
    SonicValue(m, section, key, sonic, sizeof(sonic));
    ModLuaContent_AppendF(m->buf, CHAR_MISSING_MAX, &m->len, "%s%s%s%s (%s; Sonic: %s)", m->shown > 1 ? "; " : "",
                          section ? section : "", section ? "." : "", key, what, sonic);
}

bool32 ModLuaContent_HasField(lua_State *L, int tbl, const char *key)
{
    bool32 has;
    if (tbl == 0) {
        return FALSE;
    }
    lua_getfield(L, tbl, key);
    has = !lua_isnil(L, -1);
    lua_pop(L, 1);
    return has;
}

/* The table field `key` of tbl on the stack (its index), or 0 when it is not a table (popped then). */
int ModLuaContent_SubTable(lua_State *L, int tbl, const char *key)
{
    lua_getfield(L, tbl, key);
    if (lua_istable(L, -1)) {
        return lua_gettop(L);
    }
    lua_pop(L, 1);
    return 0;
}

/* Every key of the table at idx is one of `names` (count of them), else a Lua error naming it. */
void ModLuaContent_CheckKeys(lua_State *L, int idx, const char *where, const char *const *names, int count, const char *listed)
{
    lua_pushnil(L);
    while (lua_next(L, idx) != 0) {
        bool32 known = FALSE;
        for (int i = 0; i < count && !known; i++) {
            known = lua_type(L, -2) == LUA_TSTRING && strcmp(lua_tostring(L, -2), names[i]) == 0;
        }
        if (!known) {
            luaL_error(L, "%s: '%s' is not a field of it (its fields: %s)", where, lua_type(L, -2) == LUA_TSTRING ? lua_tostring(L, -2) : "?",
                       listed);
        }
        lua_pop(L, 1);
    }
}

/* ---- values ---- */

/* An animation reference: "id" or { "id", variant }. Only its shape is checked here; the id is found
 * once every folder has loaded. false is allowed where allowFalse. */
void ModLuaContent_CheckAnimRefShape(lua_State *L, int idx, const char *where, bool32 allowFalse)
{
    idx = lua_absindex(L, idx);
    if (lua_type(L, idx) == LUA_TSTRING) {
        return;
    }
    if (allowFalse && lua_isboolean(L, idx) && !lua_toboolean(L, idx)) {
        return;
    }
    if (lua_istable(L, idx)) {
        bool32 ok;
        lua_rawgeti(L, idx, 1);
        lua_rawgeti(L, idx, 2);
        ok = lua_type(L, -2) == LUA_TSTRING && lua_isinteger(L, -1) && lua_tointeger(L, -1) >= 0 && lua_tointeger(L, -1) <= 65535
             && lua_rawlen(L, idx) == 2;
        lua_pop(L, 2);
        if (ok) {
            return;
        }
    }
    luaL_error(L, "%s: an animation is its id (\"sonic.idle\") or { id, variant } with a variant 0..65535%s", where,
               allowFalse ? ", or false for none" : "");
}

bool32 ModLuaContent_IsLocaleAnimMap(lua_State *L, int idx)
{
    idx = lua_absindex(L, idx);
    if (!lua_istable(L, idx) || lua_rawlen(L, idx) > 0) {
        return FALSE;
    }
    lua_getfield(L, idx, "anim");
    bool32 hasAnim = !lua_isnil(L, -1);
    lua_pop(L, 1);
    return !hasAnim;
}

void ModLuaContent_CheckOptAnimRefOrNamedShape(lua_State *L, int idx, const char *where, bool32 allowFalse)
{
    idx = lua_absindex(L, idx);
    if (lua_istable(L, idx)) {
        lua_getfield(L, idx, "anim");
        bool32 hasNamed = !lua_isnil(L, -1);
        if (hasNamed) {
            char aw[160];
            snprintf(aw, sizeof(aw), "%s.anim", where);
            ModLuaContent_CheckAnimRefShape(L, -1, aw, FALSE);
            lua_pop(L, 1);
            return;
        }
        lua_pop(L, 1);
    }
    ModLuaContent_CheckAnimRefShape(L, idx, where, allowFalse);
}

void ModLuaContent_CheckLocaleAnimMapShape(lua_State *L, int idx, const char *where, bool32 allowFalse)
{
    int count = 0;
    idx = lua_absindex(L, idx);
    if (!lua_istable(L, idx)) {
        luaL_error(L, "%s: a locale table { [lang] = \"anim_id\" | { \"anim_id\", variant } }", where);
    }
    lua_pushnil(L);
    while (lua_next(L, idx) != 0) {
        if (lua_type(L, -2) != LUA_TSTRING || lua_rawlen(L, -2) == 0 || lua_rawlen(L, -2) >= MOD_LANG_CODE_LEN) {
            luaL_error(L, "%s: locale keys must be language codes (1 to %d characters)", where, MOD_LANG_CODE_LEN - 1);
        }
        char kw[224];
        snprintf(kw, sizeof(kw), "%s.%s", where, lua_tostring(L, -2));
        ModLuaContent_CheckOptAnimRefOrNamedShape(L, -1, kw, allowFalse);
        count++;
        lua_pop(L, 1);
    }
    if (count == 0) {
        luaL_error(L, "%s: locale table must not be empty", where);
    }
}

static void CopyTruncatedUtf8(char *dst, size_t dstSize, const char *src)
{
    if (dst == NULL || dstSize == 0) {
        return;
    }
    if (src == NULL) {
        dst[0] = '\0';
        return;
    }
    size_t slen = strlen(src);
    if (slen < dstSize) {
        memcpy(dst, src, slen + 1);
        return;
    }
    size_t n = dstSize - 1;
    while (n > 0 && ((unsigned char)src[n] & 0xC0u) == 0x80u) {
        n--;
    }
    memcpy(dst, src, n);
    dst[n] = '\0';
}

void ModLuaContent_ReadLangTextField(lua_State *L, int idx, const char *where, char *fallbackOut, size_t fallbackSize,
                                     ModCharLangText **byLangOut, u32 *byLangCountOut, bool32 allowFalse, size_t maxTextLen)
{
    idx = lua_absindex(L, idx);
    ModChar_FreeLangText(byLangOut, byLangCountOut);
    fallbackOut[0] = '\0';
    if (allowFalse && lua_isboolean(L, idx) && !lua_toboolean(L, idx)) {
        return;
    }
    if (lua_type(L, idx) == LUA_TSTRING) {
        size_t len = lua_rawlen(L, idx);
        if (len == 0 || len >= fallbackSize) {
            luaL_error(L, "%s: a string of 1 to %d characters%s", where, (int)fallbackSize - 1, allowFalse ? ", or false" : "");
        }
        snprintf(fallbackOut, fallbackSize, "%s", lua_tostring(L, idx));
        return;
    }
    if (lua_istable(L, idx)) {
        const char *enText = NULL;
        const char *firstText = NULL;
        int count = 0;
        lua_pushnil(L);
        while (lua_next(L, idx) != 0) {
            if (lua_type(L, -2) != LUA_TSTRING || lua_rawlen(L, -2) == 0 || lua_rawlen(L, -2) >= MOD_LANG_CODE_LEN) {
                luaL_error(L, "%s: locale keys must be language codes (1 to %d characters)", where, MOD_LANG_CODE_LEN - 1);
            }
            const char *lang = lua_tostring(L, -2);
            if (lua_type(L, -1) != LUA_TSTRING || lua_rawlen(L, -1) == 0 || lua_rawlen(L, -1) >= maxTextLen) {
                luaL_error(L, "%s.%s: a string of 1 to %d characters", where, lang, (int)maxTextLen - 1);
            }
            const char *val = lua_tostring(L, -1);
            if (!ModChar_SetLangText(byLangOut, byLangCountOut, lang, val)) {
                luaL_error(L, "%s: out of memory", where);
            }
            if (firstText == NULL) {
                firstText = val;
            }
            if (strcmp(lang, "en") == 0) {
                enText = val;
            }
            count++;
            lua_pop(L, 1);
        }
        if (count == 0) {
            luaL_error(L, "%s: locale table must not be empty", where);
        }
        CopyTruncatedUtf8(fallbackOut, fallbackSize, (enText != NULL) ? enText : firstText);
        return;
    }
    luaL_error(L, "%s: a string of 1 to %d characters, a locale table { [lang] = string }%s", where, (int)fallbackSize - 1,
               allowFalse ? ", or false" : "");
}

/* The animation an animation reference names (-1 when there is none) and its variant. */
bool32 ModLuaContent_ResolveAnimRef(lua_State *L, int idx, const char *where, int ownerMod, ModCharAnimRef *out)
{
    const char *id;
    lua_Integer variant = 0;
    int anim;
    idx = lua_absindex(L, idx);
    out->anim = -1;
    out->variant = 0;
    out->set = TRUE;
    if (lua_isboolean(L, idx) && !lua_toboolean(L, idx)) {
        return TRUE; /* none */
    }
    if (lua_istable(L, idx)) {
        lua_rawgeti(L, idx, 1);
        lua_rawgeti(L, idx, 2);
        id = lua_tostring(L, -2);
        variant = lua_tointeger(L, -1);
        lua_pop(L, 2);
    } else {
        id = lua_tostring(L, idx);
    }
    if (id == NULL) {
        out->set = FALSE;
        return FALSE;
    }
    anim = SpriteStore_FindAnim(id);
    if (anim < 0 || anim >= SpriteStore_Count()) {
        /* named in the console by the reference check (Content_CheckReferences) */
        out->set = FALSE;
        return FALSE;
    }
    if (ModSprite_VariantCount(anim) > 0 && variant >= ModSprite_VariantCount(anim)) {
        ModLua_LogLevel(ownerMod, MOD_LOG_ERROR, "%s: the animation '%s' has no variant %d (it has %d)", where, id, (int)variant,
                        ModSprite_VariantCount(anim));
        out->set = FALSE;
        return FALSE;
    }
    out->anim = (s16)anim;
    out->variant = (u16)variant;
    return TRUE;
}

static f32 PhysNumber(lua_State *L, int idx, const char *where, lua_Number lo, bool32 loOpen, lua_Number hi)
{
    lua_Number n;
    if (!lua_isnumber(L, idx)) {
        luaL_error(L, "%s: a number", where);
    }
    n = lua_tonumber(L, idx);
    if (!((loOpen ? n > lo : n >= lo) && n < hi)) {
        luaL_error(L, "%s: a number in %s%f, %f)", where, loOpen ? "(" : "[", lo, hi);
    }
    return (f32)n;
}

void ModLuaContent_ReadPhysics(lua_State *L, int physIdx, ModCharPhysics *ph)
{
    char where[96];
    static const char *names[ARRAY_COUNT(kPhysFields)];
    for (size_t i = 0; i < ARRAY_COUNT(kPhysFields); i++) {
        names[i] = kPhysFields[i].name;
    }
    ModLuaContent_CheckKeys(L, physIdx, "physics", names, (int)ARRAY_COUNT(kPhysFields),
                            "max_speed, boost_speed, top_speed_margin, ring_accel, accel, decel, air_accel, jump_force, "
                            "underwater_jump_force, gravity, underwater_gravity, slope_factor, knockback, death_impulse, "
                            "underwater_death_impulse, spindash_initial, spindash_tap_boost, spindash_max, roll_friction, "
                            "spindash_release, friction, jump_release_cap, underwater_jump_release_cap");
    for (size_t i = 0; i < ARRAY_COUNT(kPhysFields); i++) {
        u8 *base = (u8 *)ph + kPhysFields[i].offset;
        snprintf(where, sizeof(where), "physics.%s", kPhysFields[i].name);
        lua_getfield(L, physIdx, kPhysFields[i].name);
        switch (kPhysFields[i].kind) {
            case PHYS_NUM:
                *(f32 *)base = PhysNumber(L, -1, where, 0.0, FALSE, 64.0);
                break;
            case PHYS_ACCEL:
                *(f32 *)base = PhysNumber(L, -1, where, 0.0, TRUE, 64.0);
                ph->hasCustomAccel = TRUE;
                break;
            case PHYS_SLOPE:
                *(f32 *)base = PhysNumber(L, -1, where, 0.0, FALSE, 16.0);
                ph->hasCustomSlope = TRUE;
                break;
            case PHYS_AIR_ACCEL:
                if (lua_type(L, -1) == LUA_TSTRING && strcmp(lua_tostring(L, -1), "twice_accel") == 0) {
                    ph->airAccel = 0.0f;
                    ph->hasCustomAirAccel = FALSE;
                } else if (lua_isnumber(L, -1)) {
                    ph->airAccel = PhysNumber(L, -1, where, 0.0, FALSE, 64.0);
                    ph->hasCustomAirAccel = TRUE;
                } else {
                    luaL_error(L, "%s: a number of px/frame^2, or \"twice_accel\" (twice the ground acceleration in force)", where);
                }
                break;
            case PHYS_LIST: {
                int count = kPhysFields[i].count;
                if (!lua_istable(L, -1) || (int)lua_rawlen(L, -1) != count) {
                    luaL_error(L, "%s: a list of %d numbers", where, count);
                }
                for (int k = 0; k < count; k++) {
                    char at[112];
                    lua_rawgeti(L, -1, k + 1);
                    snprintf(at, sizeof(at), "%s[%d]", where, k + 1);
                    if (kPhysFields[i].offset == offsetof(ModCharPhysics, spindashRelease)) {
                        ((f32 *)base)[k] = PhysNumber(L, -1, at, 0.0, FALSE, 64.0);
                    } else {
                        /* ring_accel and knockback are kept as 24.8 fixed point */
                        f32 v = PhysNumber(L, -1, at, (kPhysFields[i].offset == offsetof(ModCharPhysics, knockbackX)) ? -64.0 : 0.0,
                                           FALSE, 64.0);
                        ((s16 *)base)[k] = (s16)llround((double)v * 256.0);
                    }
                    lua_pop(L, 1);
                }
                break;
            }
        }
        lua_pop(L, 1);
    }
}

/* A move binding: a move id, or false / "" for none. */
void ModLuaContent_ReadMoveId(lua_State *L, int idx, const char *where, char *dst)
{
    idx = lua_absindex(L, idx);
    dst[0] = '\0';
    if (lua_isboolean(L, idx) && !lua_toboolean(L, idx)) {
        return;
    }
    if (lua_type(L, idx) != LUA_TSTRING) {
        luaL_error(L, "%s: a move's id (\"sonic.air_dash\"), or false for none", where);
    }
    /* Step 3C4 item 8: do NOT eagerly reject unknown move ids here; a later content folder may add
     * the move. All character move references are validated in Content_CheckReferences() once every
     * folder has loaded (naming both the character + its folder and the missing/disabled move). */
    if (strlen(lua_tostring(L, idx)) >= MOD_CHAR_MOVE_ID_LEN) {
        luaL_error(L, "%s: a move's id is at most %d characters", where, MOD_CHAR_MOVE_ID_LEN - 1);
    }
    snprintf(dst, MOD_CHAR_MOVE_ID_LEN, "%s", lua_tostring(L, idx));
}

/* The nearest slot name to a misspelt one (for the message), or NULL. */
static const char *NearestSlot(const char *name)
{
    const char *best = NULL;
    int bestDist = 4;
    size_t n = strlen(name);
    if (n > 47) {
        return NULL;
    }
    for (int s = 0; s < ModChar_SlotCount(); s++) {
        const char *cand = ModChar_SlotName(s);
        size_t m = cand ? strlen(cand) : 99;
        int row[49], d;
        if (cand == NULL || m > 47 || (m > n ? m - n : n - m) >= (size_t)bestDist) {
            continue;
        }
        /* edit distance */
        for (size_t j = 0; j <= m; j++) {
            row[j] = (int)j;
        }
        for (size_t i = 1; i <= n; i++) {
            int prev = row[0];
            row[0] = (int)i;
            for (size_t j = 1; j <= m; j++) {
                int cur = row[j];
                int sub = prev + (name[i - 1] != cand[j - 1]);
                int del = row[j] + 1, ins = row[j - 1] + 1;
                row[j] = sub < del ? (sub < ins ? sub : ins) : (del < ins ? del : ins);
                prev = cur;
            }
        }
        d = row[m];
        if (d < bestDist) {
            bestDist = d;
            best = cand;
        }
    }
    return best;
}

/* A slot by name (luaL_error naming it when there is none: a misspelling, the documented message). */
int ModLuaContent_CheckSlotName(lua_State *L, const char *name, const char *where)
{
    int slot = ModChar_FindSlot(name);
    if (slot < 0) {
        const char *near = NearestSlot(name);
        char hint[96] = "";
        if (near != NULL) {
            snprintf(hint, sizeof(hint), "; did you mean '%s'?", near);
        }
        luaL_error(L,
                   "%s: there is no slot '%s'%s (a slot is an animation state's name, such as idle, run, spin_jump_a or glide, or a "
                   "name a move lists in its `slots`; docs/MODDING_LUA.md lists them all)",
                   where, name, hint);
    }
    return slot;
}

/* A slot field of abilities: a slot's name, or false (MOD_CHAR_SLOT_NONE). */
static s32 ReadSlotField(lua_State *L, int idx, const char *where)
{
    idx = lua_absindex(L, idx);
    if (lua_isboolean(L, idx) && !lua_toboolean(L, idx)) {
        return MOD_CHAR_SLOT_NONE;
    }
    if (lua_type(L, idx) != LUA_TSTRING) {
        luaL_error(L, "%s: a slot's name (\"glide\"), or false for none", where);
    }
    return (s32)ModLuaContent_CheckSlotName(L, lua_tostring(L, idx), where);
}

void ModLuaContent_ReadAbilities(lua_State *L, int aIdx, ModCharAbilities *ab)
{
    char where[96];
    static const char *names[ARRAY_COUNT(kAbilityFields)];
    char listed[1200];
    size_t len = 0;
    for (size_t i = 0; i < ARRAY_COUNT(kAbilityFields); i++) {
        names[i] = kAbilityFields[i].name;
        ModLuaContent_AppendF(listed, sizeof(listed), &len, "%s%s", i ? ", " : "", names[i]);
    }
    ModLuaContent_CheckKeys(L, aIdx, "abilities", names, (int)ARRAY_COUNT(kAbilityFields), listed);
    for (size_t i = 0; i < ARRAY_COUNT(kAbilityFields); i++) {
        u8 *base = (u8 *)ab + kAbilityFields[i].offset;
        snprintf(where, sizeof(where), "abilities.%s", kAbilityFields[i].name);
        lua_getfield(L, aIdx, kAbilityFields[i].name);
        int v = lua_gettop(L);
        switch (kAbilityFields[i].kind) {
            case AB_FLAG:
                if (!lua_isboolean(L, v)) {
                    luaL_error(L, "%s: true or false", where);
                }
                *(bool8 *)base = lua_toboolean(L, v) ? TRUE : FALSE;
                break;
            case AB_MOVE:
                ModLuaContent_ReadMoveId(L, v, where, (char *)base);
                break;
            case AB_SLOT:
                *(s32 *)base = ReadSlotField(L, v, where);
                break;
            case AB_SLOT2:
                if (lua_isboolean(L, v) && !lua_toboolean(L, v)) {
                    ((s32 *)base)[0] = ((s32 *)base)[1] = MOD_CHAR_SLOT_NONE;
                } else if (lua_istable(L, v) && lua_rawlen(L, v) == 2) {
                    for (int k = 0; k < 2; k++) {
                        char at[112];
                        snprintf(at, sizeof(at), "%s[%d]", where, k + 1);
                        lua_rawgeti(L, v, k + 1);
                        ((s32 *)base)[k] = ReadSlotField(L, -1, at);
                        lua_pop(L, 1);
                    }
                } else {
                    luaL_error(L, "%s: two slots' names { \"glide\", \"glide_turn\" }, or false for none", where);
                }
                break;
            case AB_SLOTS: {
                /* as many as the file lists (Kind B); the definition owns the list */
                int count = 0;
                s32 **list = (s32 **)base;
                if (!lua_istable(L, v) || (count = (int)lua_rawlen(L, v)) > (int)GROW_LIST_CEILING) {
                    luaL_error(L, "%s: a list of slots' names (may be empty)", where);
                }
                free(*list);
                *list = NULL;
                ab->landResetCount = 0;
                if (count > 0 && (*list = (s32 *)malloc(sizeof(s32) * (size_t)count)) == NULL) {
                    luaL_error(L, "%s: out of memory", where);
                }
                for (int k = 0; k < count; k++) {
                    char at[112];
                    snprintf(at, sizeof(at), "%s[%d]", where, k + 1);
                    lua_rawgeti(L, v, k + 1);
                    if (lua_type(L, -1) != LUA_TSTRING) {
                        luaL_error(L, "%s: a slot's name", at);
                    }
                    (*list)[k] = (s32)ModLuaContent_CheckSlotName(L, lua_tostring(L, -1), at);
                    ab->landResetCount = (u32)k + 1;
                    lua_pop(L, 1);
                }
                break;
            }
        }
        lua_pop(L, 1);
    }
}

/* The moves the abilities bind (for the slots, sound events and effects they need). */
int ModLuaContent_BoundMoves(const ModCharAbilities *ab, const char **out, int max)
{
    const char *all[32];
    int n = 0, count = 0;
    all[n++] = ab->moveJumpAir;
    all[n++] = ab->moveUnderwater;
    all[n++] = ab->moveUnderwaterAlt;
    all[n++] = ab->moveAttackGround;
    all[n++] = ab->moveAttackGroundDown;
    all[n++] = ab->moveAttackAir;
    all[n++] = ab->moveAttackAirUp;
    all[n++] = ab->moveAttackAirDown;
    all[n++] = ab->moveTrickUp;
    all[n++] = ab->moveTrickDown;
    all[n++] = ab->moveTrickNeutral;
    for (int i = 0; i < n; i++) {
        bool32 seen = all[i][0] == '\0';
        for (int k = 0; k < count && !seen; k++) {
            seen = strcmp(out[k], all[i]) == 0;
        }
        if (!seen && count < max) {
            out[count++] = all[i];
        }
    }
    return count;
}

/* Is the sound event / effect one the character must name: the engine's own, or one a move it
 * binds adds? requiredBy gets the move (NULL: the engine's). */
bool32 ModLuaContent_SoundEventRequired(int ev, const char *const *moves, int moveCount, const char **requiredBy)
{
    *requiredBy = NULL;
    if (ev < MOD_SND_COUNT) {
        return TRUE;
    }
    for (int i = 0; i < moveCount; i++) {
        if (ModAudio_PlayerEventOfMove(ev, moves[i])) {
            *requiredBy = moves[i];
            return TRUE;
        }
    }
    return FALSE;
}

bool32 ModLuaContent_EffectRequired(int effect, const char *const *moves, int moveCount, const char **requiredBy)
{
    *requiredBy = NULL;
    if (effect < MOD_CHAR_EFFECT_BUILTIN_COUNT) {
        return TRUE;
    }
    for (int i = 0; i < moveCount; i++) {
        const int *effects;
        int n = ModPlayerState_MoveEffects(moves[i], &effects);
        for (int k = 0; k < n; k++) {
            if (effects[k] == effect) {
                *requiredBy = moves[i];
                return TRUE;
            }
        }
    }
    return FALSE;
}

void ModLuaContent_MissingSlot(void *ud, int slot, const char *requiredBy)
{
    ModLuaSlotCheck *sc = (ModLuaSlotCheck *)ud;
    const char *name = ModChar_SlotName(slot);
    char what[200];
    if (name == NULL || (sc->anims != 0 && ModLuaContent_HasField(sc->L, sc->anims, name))) {
        return;
    }
    if (requiredBy != NULL) {
        snprintf(what, sizeof(what), "the animation of the slot '%s', which %s needs", name, requiredBy);
    } else {
        snprintf(what, sizeof(what), "the animation of the slot '%s', which every character needs", name);
    }
    ModLuaContent_Miss(sc->m, "animations", name, what);
}

/* ---- collision shapes (Step 3C2; LUA_MOD_PLAN Section 3.3 `collision`) ----
 * collision = { standing = { 12, 28 }, curled = { 12, 18 }, glide = { width = 12, height = 12 }, ... }: each key a
 * shape name (the engine's, or one a move lists in its `shapes`), each value { width, height } in whole pixels,
 * even, 2..1024 (an odd size is rounded up, with a warning). */

/* Every shape name known, "standing, curled, glide, climb, ..." (for messages). */
static void ShapeNameList(char *out, size_t size)
{
    size_t len = 0;
    out[0] = '\0';
    for (int i = 0; i < ModChar_ShapeNameCount(); i++) {
        const char *n = ModChar_ShapeName(i);
        if (n != NULL) {
            ModLuaContent_AppendF(out, size, &len, "%s%s", len ? ", " : "", n);
        }
    }
}

/* Every key of collision is a shape name (luaL_error naming the character and the shape when not). */
void ModLuaContent_CheckShapeKeys(lua_State *L, int collIdx, const char *charId)
{
    lua_pushnil(L);
    while (lua_next(L, collIdx) != 0) {
        const char *key = (lua_type(L, -2) == LUA_TSTRING) ? lua_tostring(L, -2) : NULL;
        if (key == NULL || ModChar_FindShapeName(key) < 0) {
            char names[512];
            ShapeNameList(names, sizeof(names));
            luaL_error(L,
                       "character '%s': collision: there is no shape called '%s' (the shapes: %s; a move adds its own with "
                       "`shapes = { ... }`)",
                       charId, key ? key : "?", names);
        }
        lua_pop(L, 1);
    }
}

void ModLuaContent_MissingShape(void *ud, const char *shape, const char *moveId)
{
    ModLuaShapeCheck *sc = (ModLuaShapeCheck *)ud;
    char what[200];
    if (shape == NULL || (sc->coll != 0 && ModLuaContent_HasField(sc->L, sc->coll, shape))) {
        return;
    }
    if (moveId != NULL) {
        snprintf(what, sizeof(what), "the collision box of the shape '%s', { width, height } in pixels, which the move %s asks for",
                 shape, moveId);
    } else {
        snprintf(what, sizeof(what), "the collision box of the shape '%s', { width, height } in pixels, which every character needs",
                 shape);
    }
    ModLuaContent_Miss(sc->m, "collision", shape, what);
}

/* One size of a shape: a whole number of pixels, 2..1024; odd is rounded up with a warning. */
static u16 ReadShapeSize(lua_State *L, int idx, const char *charId, const char *shape, const char *which, int ownerMod)
{
    lua_Number n;
    lua_Integer v;
    if (!lua_isnumber(L, idx)) {
        luaL_error(L, "character '%s': collision.%s: the %s is a whole number of pixels, %d to %d", charId, shape, which,
                   MOD_CHAR_SHAPE_SIZE_MIN, MOD_CHAR_SHAPE_SIZE_MAX);
    }
    n = lua_tonumber(L, idx);
    if (n != floor(n)) {
        luaL_error(L, "character '%s': collision.%s: the %s %f is not a whole number of pixels", charId, shape, which, n);
    }
    if (n < 1 || n > MOD_CHAR_SHAPE_SIZE_MAX) {
        char num[32];
        snprintf(num, sizeof(num), "%.14g", (double)n); /* lua_pushfstring has no %g */
        luaL_error(L, "character '%s': collision.%s: the %s %s is past the limit: a size is %d to %d pixels", charId, shape, which,
                   num, MOD_CHAR_SHAPE_SIZE_MIN, MOD_CHAR_SHAPE_SIZE_MAX);
    }
    v = (lua_Integer)n;
    if (v & 1) {
        ModLua_LogLevel(ownerMod, MOD_LOG_WARN,
                        "character '%s': collision.%s: the %s %d is odd; rounded up to %d (sizes are even: the box sits centred on the "
                        "character's position)",
                        charId, shape, which, (int)v, (int)v + 1);
        v++;
    }
    return (u16)v;
}

/* The shapes into def->shapes (CheckShapeKeys has run). */
void ModLuaContent_ReadShapes(lua_State *L, int collIdx, const char *charId, int ownerMod, ModCharDef *def)
{
    int count = 0, keys = 0;
    /* as many shapes as the file names (Kind B); the definition owns the list */
    free(def->shapes);
    def->shapes = NULL;
    def->shapeCount = 0;
    lua_pushnil(L);
    while (lua_next(L, collIdx) != 0) {
        keys++;
        lua_pop(L, 1);
    }
    if (keys > (int)GROW_LIST_CEILING) {
        luaL_error(L, "character '%s': collision: at most %d shapes", charId, (int)GROW_LIST_CEILING);
    }
    if (keys > 0 && (def->shapes = (ModCharShape *)calloc((size_t)keys, sizeof(ModCharShape))) == NULL) {
        luaL_error(L, "character '%s': collision: out of memory", charId);
    }
    lua_pushnil(L);
    while (lua_next(L, collIdx) != 0) {
        const char *shape = lua_tostring(L, -2);
        int val = lua_gettop(L);
        u16 w, h;
        bool32 named;
        if (!lua_istable(L, val)) {
            luaL_error(L, "character '%s': collision.%s: a shape is { width, height } in pixels (or { width = w, height = h })", charId,
                       shape);
        }
        lua_getfield(L, val, "width");
        named = !lua_isnil(L, -1);
        lua_pop(L, 1);
        if (named) {
            static const char *const kShapeKeys[] = { "width", "height" };
            char where[96];
            snprintf(where, sizeof(where), "character '%s': collision.%s", charId, shape);
            ModLuaContent_CheckKeys(L, val, where, kShapeKeys, 2, "width, height");
            lua_getfield(L, val, "width");
            lua_getfield(L, val, "height");
        } else {
            if (lua_rawlen(L, val) != 2) {
                luaL_error(L, "character '%s': collision.%s: a shape is { width, height }, two numbers of pixels", charId, shape);
            }
            lua_rawgeti(L, val, 1);
            lua_rawgeti(L, val, 2);
        }
        w = ReadShapeSize(L, -2, charId, shape, "width", ownerMod);
        h = ReadShapeSize(L, -1, charId, shape, "height", ownerMod);
        lua_pop(L, 2);
        /* the definition as stored (what get returns) holds the sizes as used: an odd one rounded up */
        lua_pushinteger(L, w);
        lua_pushinteger(L, h);
        if (named) {
            lua_setfield(L, val, "height");
            lua_setfield(L, val, "width");
        } else {
            lua_rawseti(L, val, 2);
            lua_rawseti(L, val, 1);
        }
        if (count >= keys) {
            luaL_error(L, "character '%s': collision: the table changed while it was read", charId);
        }
        snprintf(def->shapes[count].name, sizeof(def->shapes[count].name), "%s", shape);
        def->shapes[count].w = w;
        def->shapes[count].h = h;
        def->shapes[count].used = TRUE;
        count++;
        def->shapeCount = (u32)count;
        lua_pop(L, 1);
    }
}
