#include <stdio.h>

#include "global.h"
#include "game/game.h"
#include "lib/m4a/m4a.h"
#include "platform/shared/asset_files.h"
#include "platform/shared/color_store.h"
#include "platform/shared/mod_characters.h"
#include "platform/shared/mod_content.h"
#include "platform/shared/mod_lua.h"
#include "platform/shared/mod_lua_audio.h"
#include "mod_lua_content_internal.h"
#include "platform/shared/mod_lua_screens.h"
#include "platform/shared/mod_player_states.h"
#include "platform/shared/mod_save.h"
#include "platform/shared/mod_sprites.h"
#include "platform/shared/sprite_store.h"

/*
 * Post-load character asset resolution, sa3.characters.* runtime Lua API,
 * and top-level ModLuaContent_Install / RecordGame / Reset entry points.
 */

/* ---- once every folder has loaded: the animations, pictures, colours and looks each file names ---- */

static bool32 ResolveOptAnimRefOrNamed(lua_State *L, int idx, const char *where, int ownerMod, ModCharAnimRef *out);

static void ResolveLangAnimMap(lua_State *L, int idx, const char *where, int ownerMod, ModCharAnimRef *fallbackOut,
                               ModCharLangAnim **byLangOut, u32 *byLangCountOut)
{
    ModCharAnimRef firstRef = { -1, 0, FALSE };
    ModCharAnimRef enRef = { -1, 0, FALSE };
    bool32 haveFirst = FALSE;
    bool32 haveEn = FALSE;
    idx = lua_absindex(L, idx);
    ModChar_FreeLangAnim(byLangOut, byLangCountOut);
    if (!lua_istable(L, idx)) {
        return;
    }
    lua_pushnil(L);
    while (lua_next(L, idx) != 0) {
        if (lua_type(L, -2) == LUA_TSTRING) {
            const char *lang = lua_tostring(L, -2);
            char kw[256];
            ModCharAnimRef ref;
            snprintf(kw, sizeof(kw), "%s.%s", where, lang);
            ResolveOptAnimRefOrNamed(L, -1, kw, ownerMod, &ref);
            ModChar_SetLangAnim(byLangOut, byLangCountOut, lang, ref);
            if (ref.set && ref.anim >= 0) {
                if (!haveFirst) {
                    firstRef = ref;
                    haveFirst = TRUE;
                }
                if (strcmp(lang, "en") == 0) {
                    enRef = ref;
                    haveEn = TRUE;
                }
            }
        }
        lua_pop(L, 1);
    }
    if (fallbackOut != NULL && (!fallbackOut->set || fallbackOut->anim < 0)) {
        if (haveEn) {
            *fallbackOut = enRef;
        } else if (haveFirst) {
            *fallbackOut = firstRef;
        }
    }
}

static void ResolveInteractionRole(lua_State *L, int tblIdx, int interactionIdx, int roleCode, ModCharInteractionRole *role,
                                   const ModCharDef *c, const char *prefix)
{
    char where[192];
    tblIdx = lua_absindex(L, tblIdx);

    /* Resolve pair animation slot overrides */
    lua_getfield(L, tblIdx, "animations");
    if (lua_istable(L, -1)) {
        int aIdx = lua_gettop(L);
        lua_pushnil(L);
        while (lua_next(L, aIdx) != 0) {
            if (lua_type(L, -2) == LUA_TSTRING) {
                int slot = ModChar_FindSlot(lua_tostring(L, -2));
                if (slot >= 0) {
                    ModCharAnimRef ref;
                    snprintf(where, sizeof(where), "character '%s' %s.animations.%s", c->id, prefix, lua_tostring(L, -2));
                    ModLuaContent_ResolveAnimRef(L, -1, where, c->ownerMod, &ref);
                    ModChar_RoleSetAnimOverride(role, slot, ref);
                }
            }
            lua_pop(L, 1);
        }
    }
    lua_pop(L, 1);

    /* Resolve pair team_banner (single or locale map) */
    lua_getfield(L, tblIdx, "team_banner");
    if (!lua_isnil(L, -1)) {
        snprintf(where, sizeof(where), "character '%s' %s.team_banner", c->id, prefix);
        role->hasTeamBanner = TRUE;
        role->teamBanner.anim = -1;
        role->teamBanner.variant = 0;
        role->teamBanner.set = FALSE;
        if (ModLuaContent_IsLocaleAnimMap(L, -1)) {
            ResolveLangAnimMap(L, -1, where, c->ownerMod, &role->teamBanner, &role->teamBannerByLang, &role->teamBannerByLangCount);
        } else {
            ResolveOptAnimRefOrNamed(L, -1, where, c->ownerMod, &role->teamBanner);
        }
    }
    lua_pop(L, 1);

    /* Bind pair Lua hooks (on_pair_init, on_pair_update, tag_action.ground/air functions) */
    if (role->hookMask != 0) {
        ModLuaContent_BindPairHooks(L, tblIdx, interactionIdx, roleCode, c->ownerMod);
    }
}

/* Helper: resolves an AnimRef that may be "id", { "id", variant }, false, or { anim = "id", variant = N, ... }. */
static bool32 ResolveOptAnimRefOrNamed(lua_State *L, int idx, const char *where, int ownerMod, ModCharAnimRef *out)
{
    idx = lua_absindex(L, idx);
    if (lua_isnil(L, idx)) {
        out->anim = -1;
        out->variant = 0;
        out->set = FALSE;
        return FALSE;
    }
    if (lua_istable(L, idx)) {
        lua_getfield(L, idx, "anim");
        if (!lua_isnil(L, -1)) {
            int animIdx = lua_gettop(L);
            bool32 ok = ModLuaContent_ResolveAnimRef(L, animIdx, where, ownerMod, out);
            lua_pop(L, 1);
            if (ok) {
                lua_getfield(L, idx, "variant");
                if (lua_isinteger(L, -1)) {
                    out->variant = (u16)lua_tointeger(L, -1);
                }
                lua_pop(L, 1);
            }
            return ok;
        }
        lua_pop(L, 1);
    }
    return ModLuaContent_ResolveAnimRef(L, idx, where, ownerMod, out);
}

static int ResolveOneCharacter(lua_State *L)
{
    ModCharDef *c = (ModCharDef *)lua_touserdata(L, 1);
    int phase = (int)lua_tointeger(L, 2);
    int defIdx = 3, aIdx, eIdx, uIdx, iIdx, lIdx, spIdx;
    const char *modId = (c->ownerMod >= 0 && ModLua_ModId(c->ownerMod) != NULL) ? ModLua_ModId(c->ownerMod) : "";
    char where[112];
    size_t uiCount = 0;
    const ModLuaCharField *uiFields = ModLuaContent_UiFields(&uiCount);
    if (phase == 1) {
        ModLuaContent_ApplyCharNormalColors(L, defIdx, c);
        return 0;
    }
    /* sized now, for the slots and effects every folder added (LIMITS_PLAN.md Section 2 item 3) */
    if (!ModChar_SizeAfterLoad(c)) {
        return luaL_error(L, "character '%s': out of memory for its animation slots", c->id);
    }
    aIdx = ModLuaContent_SubTable(L, defIdx, "animations");
    if (aIdx) {
        lua_pushnil(L);
        while (lua_next(L, aIdx) != 0) {
            int slot = (lua_type(L, -2) == LUA_TSTRING) ? ModChar_FindSlot(lua_tostring(L, -2)) : -1;
            if (slot >= 0 && (u32)slot < c->slotCount) {
                snprintf(where, sizeof(where), "character '%s' animations.%s", c->id, lua_tostring(L, -2));
                ModLuaContent_ResolveAnimRef(L, -1, where, c->ownerMod, &c->slots[slot]);
            }
            lua_pop(L, 1);
        }
        lua_pop(L, 1);
    }
    eIdx = ModLuaContent_SubTable(L, defIdx, "effects");
    if (eIdx) {
        lua_pushnil(L);
        while (lua_next(L, eIdx) != 0) {
            int effect = (lua_type(L, -2) == LUA_TSTRING) ? ModChar_FindEffect(lua_tostring(L, -2)) : -1;
            if (effect >= 0 && (u32)effect < c->effectCount) {
                snprintf(where, sizeof(where), "character '%s' effects.%s", c->id, lua_tostring(L, -2));
                ModLuaContent_ResolveAnimRef(L, -1, where, c->ownerMod, &c->effects[effect]);
            }
            lua_pop(L, 1);
        }
        lua_pop(L, 1);
    }
    uIdx = ModLuaContent_SubTable(L, defIdx, "ui");
    if (uIdx) {
        ModCharAnimRef *refs[4] = { &c->ui.lifeIcon, &c->ui.introName, &c->ui.itemBoxIcon, &c->ui.omochao };
        for (int u = 0; u < (int)uiCount && u < 4; u++) {
            lua_getfield(L, uIdx, uiFields[u].name);
            snprintf(where, sizeof(where), "character '%s' ui.%s", c->id, uiFields[u].name);
            ResolveOptAnimRefOrNamed(L, -1, where, c->ownerMod, refs[u]);
            if (u == 1 && lua_istable(L, -1)) {
                lua_getfield(L, -1, "width_left");
                if (lua_isinteger(L, -1)) c->ui.introNameWidthLeft = (s16)lua_tointeger(L, -1);
                lua_pop(L, 1);
                lua_getfield(L, -1, "width_right");
                if (lua_isinteger(L, -1)) c->ui.introNameWidthRight = (s16)lua_tointeger(L, -1);
                lua_pop(L, 1);
            }
            lua_pop(L, 1);
        }
        /* Step 3E: select art */
        lua_getfield(L, uIdx, "select_portrait");
        ResolveOptAnimRefOrNamed(L, -1, "ui.select_portrait", c->ownerMod, &c->ui.selectPortrait);
        lua_pop(L, 1);
        lua_getfield(L, uIdx, "select_name_tag");
        if (ModLuaContent_IsLocaleAnimMap(L, -1)) {
            snprintf(where, sizeof(where), "character '%s' ui.select_name_tag", c->id);
            c->ui.selectNameTag.anim = -1;
            c->ui.selectNameTag.variant = 0;
            c->ui.selectNameTag.set = FALSE;
            ResolveLangAnimMap(L, -1, where, c->ownerMod, &c->ui.selectNameTag, &c->ui.selectNameTagByLang,
                               &c->ui.selectNameTagByLangCount);
        } else {
            ResolveOptAnimRefOrNamed(L, -1, "ui.select_name_tag", c->ownerMod, &c->ui.selectNameTag);
        }
        lua_pop(L, 1);
        lua_getfield(L, uIdx, "select_name_tag_by_lang");
        if (lua_istable(L, -1)) {
            snprintf(where, sizeof(where), "character '%s' ui.select_name_tag_by_lang", c->id);
            ResolveLangAnimMap(L, -1, where, c->ownerMod, &c->ui.selectNameTag, &c->ui.selectNameTagByLang,
                               &c->ui.selectNameTagByLangCount);
        }
        lua_pop(L, 1);
        lua_getfield(L, uIdx, "select_wheel_icon");
        ResolveOptAnimRefOrNamed(L, -1, "ui.select_wheel_icon", c->ownerMod, &c->ui.selectWheelIcon);
        lua_pop(L, 1);
        lua_getfield(L, uIdx, "select_locked");
        ResolveOptAnimRefOrNamed(L, -1, "ui.select_locked", c->ownerMod, &c->ui.selectLocked);
        lua_pop(L, 1);
        lua_getfield(L, uIdx, "select_colors");
        if (lua_type(L, -1) == LUA_TSTRING) {
            c->ui.selectColors = Colors_Find(lua_tostring(L, -1));
        } else {
            c->ui.selectColors = COLORS_NONE;
        }
        lua_pop(L, 1);
        /* Step 3F: presentation art */
        lua_getfield(L, uIdx, "results_name");
        ResolveOptAnimRefOrNamed(L, -1, "ui.results_name", c->ownerMod, &c->ui.resultsName);
        if (lua_istable(L, -1)) {
            lua_getfield(L, -1, "width");
            if (lua_isinteger(L, -1)) c->ui.resultsNameWidth = (s16)lua_tointeger(L, -1);
            lua_pop(L, 1);
        }
        lua_pop(L, 1);
        lua_getfield(L, uIdx, "opening_name");
        ResolveOptAnimRefOrNamed(L, -1, "ui.opening_name", c->ownerMod, &c->ui.openingName);
        lua_pop(L, 1);
        lua_getfield(L, uIdx, "time_record_icon");
        ResolveOptAnimRefOrNamed(L, -1, "ui.time_record_icon", c->ownerMod, &c->ui.timeRecordIcon);
        if (lua_istable(L, -1)) {
            lua_getfield(L, -1, "width_jp");
            if (lua_isinteger(L, -1)) c->ui.timeRecordWidthJp = (s16)lua_tointeger(L, -1);
            lua_pop(L, 1);
            lua_getfield(L, -1, "width_en");
            if (lua_isinteger(L, -1)) c->ui.timeRecordWidthEn = (s16)lua_tointeger(L, -1);
            lua_pop(L, 1);
        }
        lua_pop(L, 1);
        lua_getfield(L, uIdx, "bonus_icon");
        ResolveOptAnimRefOrNamed(L, -1, "ui.bonus_icon", c->ownerMod, &c->ui.bonusIcon);
        lua_pop(L, 1);
        lua_getfield(L, uIdx, "mp_indicator");
        ResolveOptAnimRefOrNamed(L, -1, "ui.mp_indicator", c->ownerMod, &c->ui.mpIndicator);
        lua_pop(L, 1);
        lua_getfield(L, uIdx, "credits");
        if (lua_istable(L, -1)) {
            int crIdx = lua_gettop(L);
            c->ui.credits.set = TRUE;
            lua_getfield(L, crIdx, "color_row");
            if (lua_isinteger(L, -1)) c->ui.credits.colorRow = (u8)lua_tointeger(L, -1);
            lua_pop(L, 1);
            lua_getfield(L, crIdx, "normal_x");
            if (lua_isinteger(L, -1)) c->ui.credits.normalX = (s16)lua_tointeger(L, -1);
            lua_pop(L, 1);
            lua_getfield(L, crIdx, "true_x");
            if (lua_isinteger(L, -1)) c->ui.credits.trueX = (s16)lua_tointeger(L, -1);
            lua_pop(L, 1);
            lua_getfield(L, crIdx, "poses");
            if (lua_istable(L, -1)) {
                int pIdx = lua_gettop(L);
                for (int k = 0; k < MOD_CHAR_CREDITS_POSES; k++) {
                    lua_rawgeti(L, pIdx, k + 1);
                    ResolveOptAnimRefOrNamed(L, -1, "ui.credits.poses", c->ownerMod, &c->ui.credits.poses[k]);
                    lua_pop(L, 1);
                }
            }
            lua_pop(L, 1);
        }
        lua_pop(L, 1);
        lua_pop(L, 1);
    }
    /* Step 3G: resolve limbs[i].anim */
    lIdx = ModLuaContent_SubTable(L, defIdx, "limbs");
    if (lIdx) {
        for (u32 i = 0; i < c->limbCount; i++) {
            lua_rawgeti(L, lIdx, (lua_Integer)(i + 1));
            if (lua_istable(L, -1)) {
                lua_getfield(L, -1, "anim");
                snprintf(where, sizeof(where), "character '%s' limbs[%u].anim", c->id, (unsigned)(i + 1));
                ModLuaContent_ResolveAnimRef(L, -1, where, c->ownerMod, &c->limbs[i].anim);
                lua_pop(L, 1);
            }
            lua_pop(L, 1);
        }
        lua_pop(L, 1);
    }
    /* Step 3F: resolve special_stage */
    spIdx = ModLuaContent_SubTable(L, defIdx, "special_stage");
    if (spIdx) {
        c->specialStage.set = TRUE;
        lua_getfield(L, spIdx, "hud_icon");
        ResolveOptAnimRefOrNamed(L, -1, "special_stage.hud_icon", c->ownerMod, &c->specialStage.hudIcon);
        lua_pop(L, 1);
        lua_getfield(L, spIdx, "tornado_anims");
        if (lua_istable(L, -1)) {
            int tIdx = lua_gettop(L);
            for (int k = 0; k < MOD_CHAR_SP_TORNADO_ANIMS; k++) {
                lua_rawgeti(L, tIdx, k + 1);
                ResolveOptAnimRefOrNamed(L, -1, "special_stage.tornado_anims", c->ownerMod, &c->specialStage.tornadoAnims[k]);
                lua_pop(L, 1);
            }
        }
        lua_pop(L, 1);
        lua_pop(L, 1);
    }
    iIdx = ModLuaContent_SubTable(L, defIdx, "interactions");
    if (iIdx) {
        lua_pushnil(L);
        while (lua_next(L, iIdx) != 0) {
            if (lua_type(L, -2) == LUA_TSTRING && lua_istable(L, -1)) {
                const char *other = lua_tostring(L, -2);
                int interIdx = ModChar_FindInteractionIndex(c->id, other);
                ModCharInteraction *inter = ModChar_GetInteractionMutable(interIdx);
                if (inter != NULL) {
                    char prefix[128], sub[144];
                    int eTbl = lua_gettop(L);
                    snprintf(prefix, sizeof(prefix), "interactions.%s", other);
                    ResolveInteractionRole(L, eTbl, interIdx, 0, &inter->shared, c, prefix);
                    lua_getfield(L, eTbl, "as_leader");
                    if (lua_istable(L, -1)) {
                        snprintf(sub, sizeof(sub), "%s.as_leader", prefix);
                        ResolveInteractionRole(L, lua_gettop(L), interIdx, 1, &inter->leader, c, sub);
                    }
                    lua_pop(L, 1);
                    lua_getfield(L, eTbl, "as_partner");
                    if (lua_istable(L, -1)) {
                        snprintf(sub, sizeof(sub), "%s.as_partner", prefix);
                        ResolveInteractionRole(L, lua_gettop(L), interIdx, 2, &inter->partner, c, sub);
                    }
                    lua_pop(L, 1);
                }
            }
            lua_pop(L, 1);
        }
        lua_pop(L, 1);
    }
    ModLuaContent_ApplyCharColors(L, defIdx, c, modId);
    return 0;
}

/* After every content folder has loaded (the mod loader calls it before the reference check): the
 * animations, effects, ui pictures, colour lists and looks each character's definition names. A
 * name that is missing or disabled leaves its slot empty and is reported by the reference check. */
void ModLuaContent_ResolveCharacters(void)
{
    lua_State *L = ModLua_State();
    if (L == NULL) {
        return;
    }
    for (int phase = 1; phase <= 2; phase++) {
        for (int r = 0; r < ModChar_GetCount(); r++) {
            ModCharDef *c = ModChar_GetMutable(r);
            int top = lua_gettop(L);
            char what[96];
            if (c == NULL || !c->used) {
                continue;
            }
            lua_pushcfunction(L, ResolveOneCharacter);
            lua_pushlightuserdata(L, c);
            lua_pushinteger(L, phase);
            Content_PushDef(L, &gContentCharacters, c->id);
            if (!lua_istable(L, -1)) {
                lua_settop(L, top);
                continue;
            }
            snprintf(what, sizeof(what), "character '%s'", c->id);
            ModLua_PCall(c->ownerMod, 3, 0, what);
            lua_settop(L, top);
        }
    }
    /* every Lua move's sound table, trimmed to what it sets (a character's: ModChar_SizeAfterLoad; the
     * team-ups': ModChar_ResolveInteractions) */
    ModLuaStates_FitAfterLoad();
}

static int Characters_Unlock(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.characters.unlock");
    lua_pushboolean(L, ModChar_Unlock(luaL_checkstring(L, 1)));
    return 1;
}

/* sa3.characters.is_unlocked(id) -> bool (authoritative via Lua save + custom default_unlocked). */
static int Characters_IsUnlocked(lua_State *L)
{
    const char *id = luaL_checkstring(L, 1);
    int r = ModChar_Find(id);
    if (r < 0 || ModChar_IsDisabled(r)) {
        lua_pushboolean(L, 0);
        return 1;
    }
    bool32 unlocked = ModSave_IsUnlocked(id);
    if (!unlocked && r >= NUM_CHARACTERS) {
        unlocked = ModChar_IsUnlocked(r);
    }
    lua_pushboolean(L, unlocked ? 1 : 0);
    return 1;
}

/* sa3.characters.localized_name(char_id [, lang]) -> string or nil. */
static int Characters_LocalizedName(lua_State *L)
{
    const char *id = luaL_checkstring(L, 1);
    const char *lang = luaL_optstring(L, 2, NULL);
    int r = ModChar_Find(id);
    const char *name = ModChar_LocalizedName(r, lang);
    if (name != NULL && name[0] != '\0') {
        lua_pushstring(L, name);
    } else {
        lua_pushnil(L);
    }
    return 1;
}

/* sa3.characters.get(id) wrapper: preserves Content get() copy and attaches name_by_lang when localized. */
static int Characters_Get(lua_State *L)
{
    const char *id = luaL_checkstring(L, 1);
    lua_pushvalue(L, lua_upvalueindex(1));
    lua_pushvalue(L, 1);
    lua_call(L, 1, 1);
    if (lua_istable(L, -1)) {
        const ModCharDef *def = ModChar_Get(ModChar_Find(id));
        if (def != NULL && def->nameByLangCount > 0) {
            lua_createtable(L, 0, (int)def->nameByLangCount);
            for (u32 i = 0; i < def->nameByLangCount; i++) {
                if (def->nameByLang[i].text != NULL) {
                    lua_pushstring(L, def->nameByLang[i].text);
                    lua_setfield(L, -2, def->nameByLang[i].lang);
                }
            }
            lua_setfield(L, -2, "name_by_lang");
        }
    }
    return 1;
}

/* sa3.characters.team_info(leader_id, partner_id [, lang]) -> { team_type, team_type_variant, team_name, team_description, team_banner }. */
static int Characters_TeamInfo(lua_State *L)
{
    int leaderId = ModChar_Find(luaL_checkstring(L, 1));
    int partnerId = ModChar_Find(luaL_checkstring(L, 2));
    const char *lang = luaL_optstring(L, 3, NULL);
    u8 variant = ModChar_TeamTypeVariant(leaderId, partnerId);
    const char *ttName = (variant == MOD_TEAM_TYPE_SPEED)   ? "speed"
                         : (variant == MOD_TEAM_TYPE_POWER) ? "power"
                         : (variant == MOD_TEAM_TYPE_FLY)   ? "fly"
                                                            : "none";
    const char *name = ModChar_TeamNameForLang(leaderId, partnerId, lang);
    const char *desc = ModChar_TeamDescriptionForLang(leaderId, partnerId, lang);
    s16 bannerAnim = -1;
    u16 bannerVar = 0;
    bool32 hasBanner = ModChar_TeamBannerForLang(leaderId, partnerId, lang, &bannerAnim, &bannerVar);
    lua_createtable(L, 0, 5);
    lua_pushstring(L, ttName);
    lua_setfield(L, -2, "team_type");
    lua_pushinteger(L, (lua_Integer)variant);
    lua_setfield(L, -2, "team_type_variant");
    if (name != NULL) {
        lua_pushstring(L, name);
        lua_setfield(L, -2, "team_name");
    }
    if (desc != NULL) {
        lua_pushstring(L, desc);
        lua_setfield(L, -2, "team_description");
    }
    if (hasBanner && bannerAnim >= 0) {
        const char *animName = SpriteStore_AnimName(bannerAnim);
        if (animName != NULL && animName[0] != '\0') {
            lua_createtable(L, 2, 0);
            lua_pushstring(L, animName);
            lua_rawseti(L, -2, 1);
            lua_pushinteger(L, (lua_Integer)bannerVar);
            lua_rawseti(L, -2, 2);
            lua_setfield(L, -2, "team_banner");
        }
    }
    return 1;
}

/* sa3.characters.play_sound(id, event) -> bool (plays character's sound event; honors false = silence). */
static int Characters_PlaySound(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.characters.play_sound");
    int rosterId = ModChar_Find(luaL_checkstring(L, 1));
    const char *evName = luaL_checkstring(L, 2);
    int ev = ModAudio_FindPlayerEvent(evName);
    if (rosterId < 0 || ev < 0) {
        lua_pushboolean(L, 0);
        return 1;
    }
    u16 cue = ModChar_SoundCueForPair(rosterId, -1, FALSE, ev, 0);
    if (cue > 0) {
        m4aSongNumStart(cue);
        lua_pushboolean(L, 1);
        return 1;
    }
    lua_pushboolean(L, 0);
    return 1;
}

/* sa3.characters.set_player(player_index, id): the character player_index plays from now on (nil: Sonic). */
static int Characters_SetPlayer(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "sa3.characters.set_player");
    int playerIndex = (int)luaL_checkinteger(L, 1);
    if (playerIndex < 0 || playerIndex >= NUM_MULTI_PLAYER_CHARS) {
        return luaL_error(L, "sa3.characters.set_player: player index out of range");
    }
    int rosterId = -1;
    if (!lua_isnoneornil(L, 2)) {
        const char *id = luaL_checkstring(L, 2);
        rosterId = ModChar_Find(id);
        if (ModChar_Get(rosterId) == NULL) {
            return luaL_error(L, "sa3.characters.set_player: there is no character '%s'", id);
        }
        if (ModChar_IsDisabled(rosterId)) {
            return luaL_error(L, "sa3.characters.set_player: '%s' is disabled", id);
        }
    }
    ModChar_SetPlayerChar(playerIndex, rosterId);
    return 0;
}

void ModLuaContent_Install(lua_State *L)
{
    ModLuaContent_InstallSprites(L);

    static const luaL_Reg kCharacters[] = {
        { "unlock", Characters_Unlock },
        { "set_player", Characters_SetPlayer },
        { "is_unlocked", Characters_IsUnlocked },
        { "localized_name", Characters_LocalizedName },
        { "team_info", Characters_TeamInfo },
        { "play_sound", Characters_PlaySound },
        { NULL, NULL },
    };
    luaL_newlib(L, kCharacters);
    Content_InstallVerbs(L, -1, &gContentCharacters);
    lua_getfield(L, -1, "get");
    lua_pushcclosure(L, Characters_Get, 1);
    lua_setfield(L, -2, "get");
    lua_setfield(L, -2, "characters");

    ModLuaScreens_Install(L);
}

/* The game's own animations and colour lists, read by their stores, are the vanilla folder's. */
void ModLuaContent_RecordGame(void)
{
    char file[SPRITE_NAME_MAX + 16], path[SPRITE_NAME_MAX];
    for (int n = 0; n < MOD_SPRITE_ANIM_BASE; n++) {
        const char *name = SpriteStore_AnimName(n);
        if (name[0] != '\0') {
            AssetFiles_PathFromId(name, path, sizeof(path));
            snprintf(file, sizeof(file), "sprites/%s.lua", path);
            Content_Record(&gContentAnimations, name, 0, file);
        }
    }
    for (u16 i = 1; i < Colors_GameListCount(); i++) {
        const ColorList *l = Colors_Get(i);
        if (l != NULL && l->game) {
            AssetFiles_PathFromId(l->name, path, sizeof(path));
            snprintf(file, sizeof(file), "colors/%s.pal", path);
            Content_Record(&gContentColors, l->name, 0, file);
        }
    }
}

void ModLuaContent_Reset(void)
{
    /* The VM is going away: its function references die with it. */
    ModPlayerState_Reset();
    ModLuaContent_ClearCharHooks();
    ModLuaContent_ClearPairHooks();
    ModChar_SetHookDispatcher(NULL);
    ModChar_SetIntHookDispatcher(NULL);
    ModChar_SetPairHookDispatcher(NULL);
    ModChar_Reset();
    ModAudio_ResetPlayerEvents();
    ModSprite_ResetForReload();
}
