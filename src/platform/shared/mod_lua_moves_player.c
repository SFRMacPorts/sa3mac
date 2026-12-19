#include "mod_lua_moves_internal.h"
#include "game/shared/stage/player_callbacks.h"
#include "platform/shared/mod_player_states.h"
#include "platform/shared/mod_sprites.h"

/*
 * Step 3C4 / 3D — Player Move Methods & Built-in Effect Spawners.
 */

/* External player.c physics & effect helpers */
extern void Player_GroundSpeedToVelocity(PlayerActor *p);
extern void Player_MoveByVelocity(PlayerActor *p);
extern s16 Player_FollowGroundChecked(PlayerActor *p);
extern void Player_CollideGroundWalls(PlayerActor *p);
extern void Player_ApplySlopeGravity(PlayerActor *p);
extern s32 Player_ProbeTerrainTowardAngle(u8 angle, PlayerActor *p);
extern void Player_FlightCollideTerrain(PlayerActor *p);
extern void Player_RestoreStandingFromAir(PlayerActor *p);
extern u32 Player_HasFallenIntoPit(PlayerActor *p);
extern s32 PlayerSfx_StartOrKeep(PlayerActor *p, u16 song);
extern void Cheese_RequestAction(s16 requestedAction, PlayerActor *p);

extern void Player_AirCollideMovingDown(PlayerActor *p);
extern void Player_AirCollideMovingUp(PlayerActor *p);
extern void Player_AirCollideMovingLeft(PlayerActor *p);
extern void Player_AirCollideMovingRight(PlayerActor *p);
extern void PlayerAmy_SpawnTagAirHearts(PlayerActor *p);

/* 12 C effect spawners (player.c) */
extern void PlayerFx_SpawnSpindashDust(PlayerActor *p);
extern void PlayerFx_SpawnBrakeDust(PlayerActor *p);
extern void PlayerFx_StartWaterRunSpray(PlayerActor *p);
extern void PlayerFx_SpawnSlideDust(PlayerActor *p);
extern void PlayerFx_SpawnSonicAirAttackOverlay(PlayerActor *p);
extern void PlayerSonic_SpawnBoundEcho(PlayerActor *p);
extern void PlayerKnuckles_SpawnWaterFloatFx(PlayerActor *p);
extern void PlayerAmy_SpawnHammerHearts(PlayerActor *p);
extern void PlayerAmy_SpawnAirAttackHearts(PlayerActor *p);
extern void PlayerAmy_SpawnAirPikoHearts(PlayerActor *p);
extern void PlayerAmy_SpawnDownAttackHearts(PlayerActor *p);
extern void PlayerAmy_SpawnTrickHearts(PlayerActor *p);
extern void PlayerFx_SpawnWarpRingBurst(PlayerActor *p);

/* ============================== Player Move Methods ============================== */

static int Player_ClearColliding(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "player:clear_colliding");
    PlayerActor *p = ModLuaApi_CheckPlayer(L, 1);
    p->touchedSprite = NULL;
    return 0;
}

static int Player_GroundToAirSpeed(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "player:ground_to_air_speed");
    PlayerActor *p = ModLuaApi_CheckPlayer(L, 1);
    Player_GroundSpeedToVelocity(p);
    return 0;
}

static int Player_Move(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "player:move");
    PlayerActor *p = ModLuaApi_CheckPlayer(L, 1);
    Player_MoveByVelocity(p);
    return 0;
}

static int Player_CollideAir(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "player:collide_air");
    PlayerActor *p = ModLuaApi_CheckPlayer(L, 1);
    if (lua_type(L, 2) == LUA_TSTRING && strcmp(lua_tostring(L, 2), "all") == 0) {
        Player_AirCollideMovingDown(p);
        Player_AirCollideMovingUp(p);
        Player_AirCollideMovingLeft(p);
        Player_AirCollideMovingRight(p);
        lua_pushnil(L);
        return 1;
    }
    ModLuaMovesInt_PushPhysEvent(L, PlayerPhys_CollideAir(p));
    return 1;
}

static int Player_CollideAirAll(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "player:collide_air_all");
    PlayerActor *p = ModLuaApi_CheckPlayer(L, 1);
    Player_AirCollideMovingDown(p);
    Player_AirCollideMovingUp(p);
    Player_AirCollideMovingLeft(p);
    Player_AirCollideMovingRight(p);
    return 0;
}

static int Player_CollideGround(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "player:collide_ground");
    PlayerActor *p = ModLuaApi_CheckPlayer(L, 1);
    ModLuaMovesInt_PushPhysEvent(L, PlayerPhys_CollideGround(p));
    return 1;
}

static int Player_LuaFollowGround(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "player:follow_ground");
    PlayerActor *p = ModLuaApi_CheckPlayer(L, 1);
    lua_pushinteger(L, (lua_Integer)Player_FollowGroundChecked(p));
    return 1;
}

static int Player_CollideWalls(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "player:collide_walls");
    PlayerActor *p = ModLuaApi_CheckPlayer(L, 1);
    Player_CollideGroundWalls(p);
    return 0;
}

static int Player_ApplySlope(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "player:apply_slope");
    PlayerActor *p = ModLuaApi_CheckPlayer(L, 1);
    Player_ApplySlopeGravity(p);
    return 0;
}

static int Player_Sensor(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "player:sensor");
    PlayerActor *p = ModLuaApi_CheckPlayer(L, 1);
    lua_Integer dir = luaL_checkinteger(L, 2);
    luaL_argcheck(L, dir >= 0 && dir <= 3, 2, "sensor dir must be 0..3");
    u8 angle = 0;
    u32 extra = 0;
    PlayerPhysEvent ev = PLAYER_PHYS_EV_NONE;
    s32 dist = PlayerPhys_Sensor((s16)dir, p, &angle, &extra, &ev);
    lua_pushinteger(L, (lua_Integer)dist);
    lua_pushinteger(L, (lua_Integer)angle);
    lua_pushinteger(L, (lua_Integer)extra);
    ModLuaMovesInt_PushPhysEvent(L, ev);
    return 4;
}

static int Player_SensorRaw(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "player:sensor_raw");
    PlayerActor *p = ModLuaApi_CheckPlayer(L, 1);
    lua_Integer dir = luaL_checkinteger(L, 2);
    luaL_argcheck(L, dir >= 0 && dir <= 3, 2, "sensor dir must be 0..3");
    u8 angle = 0;
    u32 extra = 0;
    s32 dist = Player_ProbeTerrainRaw((u16)dir, p, &angle, &extra);
    lua_pushinteger(L, (lua_Integer)dist);
    lua_pushinteger(L, (lua_Integer)angle);
    lua_pushinteger(L, (lua_Integer)extra);
    return 3;
}

static int Player_SlotVariants(lua_State *L)
{
    PlayerActor *p = ModLuaApi_CheckPlayer(L, 1);
    const char *slotName = luaL_checkstring(L, 2);
    int slot = ModChar_FindSlot(slotName);
    if (slot < 0) {
        return luaL_error(L, "player:slot_variants: unknown animation slot '%s'", slotName);
    }
    s16 anim;
    if (!ModChar_PlayerSlot(p, slot, &anim, NULL)) {
        lua_pushinteger(L, 0);
        return 1;
    }
    lua_pushinteger(L, (lua_Integer)ModSprite_VariantCount(anim));
    return 1;
}

static int Player_Clearance(lua_State *L)
{
    PlayerActor *p = ModLuaApi_CheckPlayer(L, 1);
    u8 angle = (u8)(u32)luaL_checkinteger(L, 2);
    lua_pushinteger(L, (lua_Integer)Player_ProbeTerrainTowardAngle(angle, p));
    return 1;
}

static int Player_CollideGlide(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "player:collide_glide");
    PlayerActor *p = ModLuaApi_CheckPlayer(L, 1);
    Player_FlightCollideTerrain(p);
    return 0;
}

static int Player_GlideWallCheck(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "player:glide_wall_check");
    PlayerActor *p = ModLuaApi_CheckPlayer(L, 1);
    ModLuaMovesInt_PushPhysEvent(L, PlayerPhys_GlideCheck(p));
    return 1;
}

static int Player_Land(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "player:land");
    PlayerActor *p = ModLuaApi_CheckPlayer(L, 1);
    Player_RestoreStandingFromAir(p);
    return 0;
}

static int Player_RampContact(lua_State *L)
{
    PlayerActor *p = ModLuaApi_CheckPlayer(L, 1);
    lua_pushinteger(L, (lua_Integer)Ramp_GetRideDirection(p));
    return 1;
}

static int Player_BelowStage(lua_State *L)
{
    PlayerActor *p = ModLuaApi_CheckPlayer(L, 1);
    lua_pushboolean(L, Player_HasFallenIntoPit(p) != 0);
    return 1;
}

static int Player_RunState(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "player:run_state");
    PlayerActor *p = ModLuaApi_CheckPlayer(L, 1);
    if (p->stateFn != NULL) {
        p->stateFn(p);
    }
    return 0;
}

static int Player_InState(lua_State *L)
{
    PlayerActor *p = ModLuaApi_CheckPlayer(L, 1);
    const char *id = luaL_checkstring(L, 2);
    lua_pushboolean(L, ModPlayerState_IsActive(p, id) != 0);
    return 1;
}

static int Player_Tunable(lua_State *L)
{
    PlayerActor *p = ModLuaApi_CheckPlayer(L, 1);
    const char *path = luaL_checkstring(L, 2);
    if (!ModPlayerState_PushTunable(L, p, path)) {
        lua_pushnil(L);
    }
    return 1;
}

static int Player_BoundMove(lua_State *L)
{
    PlayerActor *p = ModLuaApi_CheckPlayer(L, 1);
    const char *ctx = luaL_checkstring(L, 2);
    const char *moveId = NULL;
    if (strcmp(ctx, "attack_ground") == 0) {
        moveId = ModChar_SelectGroundAttack(p);
    } else if (strcmp(ctx, "attack_ground_down") == 0) {
        moveId = ModChar_ResolvePairMove(p, MOD_PAIR_MOVE_ATTACK_GROUND_DOWN, NULL);
        if (moveId == NULL) {
            const ModCharDef *c = ModChar_GetForPlayer(p);
            moveId = (c != NULL && c->abilities.moveAttackGroundDown[0] != '\0') ? c->abilities.moveAttackGroundDown : NULL;
        }
    } else if (strcmp(ctx, "attack_air") == 0) {
        moveId = ModChar_SelectAirAttack(p);
    } else if (strcmp(ctx, "attack_air_up") == 0) {
        moveId = ModChar_ResolvePairMove(p, MOD_PAIR_MOVE_ATTACK_AIR_UP, NULL);
        if (moveId == NULL) {
            const ModCharDef *c = ModChar_GetForPlayer(p);
            moveId = (c != NULL && c->abilities.moveAttackAirUp[0] != '\0') ? c->abilities.moveAttackAirUp : NULL;
        }
    } else if (strcmp(ctx, "attack_air_down") == 0) {
        moveId = ModChar_ResolvePairMove(p, MOD_PAIR_MOVE_ATTACK_AIR_DOWN, NULL);
        if (moveId == NULL) {
            const ModCharDef *c = ModChar_GetForPlayer(p);
            moveId = (c != NULL && c->abilities.moveAttackAirDown[0] != '\0') ? c->abilities.moveAttackAirDown : NULL;
        }
    } else if (strcmp(ctx, "jump_air") == 0) {
        moveId = ModChar_SelectAirJump(p);
    } else if (strcmp(ctx, "trick") == 0) {
        moveId = ModChar_SelectAirTrick(p);
    } else if (strcmp(ctx, "rail_action") == 0) {
        moveId = ModChar_SelectRailAction(p);
    } else if (strcmp(ctx, "underwater_action") == 0) {
        moveId = ModChar_ResolvePairMove(p, MOD_PAIR_MOVE_UNDERWATER_ACTION, NULL);
        if (moveId == NULL) {
            const ModCharDef *c = ModChar_GetForPlayer(p);
            moveId = (c != NULL && c->abilities.moveUnderwater[0] != '\0') ? c->abilities.moveUnderwater : NULL;
        }
    } else if (strcmp(ctx, "underwater_action_alt") == 0) {
        moveId = ModChar_ResolvePairMove(p, MOD_PAIR_MOVE_UNDERWATER_ACTION_ALT, NULL);
        if (moveId == NULL) {
            const ModCharDef *c = ModChar_GetForPlayer(p);
            moveId = (c != NULL && c->abilities.moveUnderwaterAlt[0] != '\0') ? c->abilities.moveUnderwaterAlt : NULL;
        }
    } else if (strcmp(ctx, "trick_up") == 0) {
        moveId = ModChar_ResolvePairMove(p, MOD_PAIR_MOVE_TRICK_UP, NULL);
        if (moveId == NULL) {
            const ModCharDef *c = ModChar_GetForPlayer(p);
            moveId = (c != NULL && c->abilities.moveTrickUp[0] != '\0') ? c->abilities.moveTrickUp : NULL;
        }
    } else if (strcmp(ctx, "trick_side") == 0) {
        moveId = ModChar_ResolvePairMove(p, MOD_PAIR_MOVE_TRICK_SIDE, NULL);
    } else if (strcmp(ctx, "trick_neutral") == 0) {
        moveId = ModChar_ResolvePairMove(p, MOD_PAIR_MOVE_TRICK_NEUTRAL, NULL);
        if (moveId == NULL) {
            const ModCharDef *c = ModChar_GetForPlayer(p);
            moveId = (c != NULL && c->abilities.moveTrickNeutral[0] != '\0') ? c->abilities.moveTrickNeutral : NULL;
        }
    } else if (strcmp(ctx, "trick_down") == 0) {
        moveId = ModChar_ResolvePairMove(p, MOD_PAIR_MOVE_TRICK_DOWN, NULL);
        if (moveId == NULL) {
            const ModCharDef *c = ModChar_GetForPlayer(p);
            moveId = (c != NULL && c->abilities.moveTrickDown[0] != '\0') ? c->abilities.moveTrickDown : NULL;
        }
    } else if (strcmp(ctx, "tag_ground") == 0) {
        moveId = ModChar_ResolvePairMove(p, MOD_PAIR_MOVE_TAG_GROUND, NULL);
    } else if (strcmp(ctx, "tag_air") == 0) {
        moveId = ModChar_ResolvePairMove(p, MOD_PAIR_MOVE_TAG_AIR, NULL);
    } else {
        return luaL_argerror(L, 2,
                             "unknown move context (expected attack_ground, attack_air, jump_air, trick, rail_action, "
                             "underwater_action, underwater_action_alt, trick_up, trick_side, trick_neutral, trick_down, "
                             "tag_ground, or tag_air)");
    }
    if (moveId != NULL && moveId[0] != '\0') {
        lua_pushstring(L, moveId);
    } else {
        lua_pushnil(L);
    }
    return 1;
}

static int Player_Button(lua_State *L)
{
    PlayerActor *p = ModLuaApi_CheckPlayer(L, 1);
    u16 mask = ModLuaMovesInt_ButtonMaskForName(L, 2);
    lua_pushboolean(L, (p->heldKeys & mask) != 0);
    return 1;
}

static int Player_Pressed(lua_State *L)
{
    PlayerActor *p = ModLuaApi_CheckPlayer(L, 1);
    u16 mask = ModLuaMovesInt_ButtonMaskForName(L, 2);
    lua_pushboolean(L, (p->newKeys & mask) != 0);
    return 1;
}

static int Player_SetAnim(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "player:set_anim");
    PlayerActor *p = ModLuaApi_CheckPlayer(L, 1);
    const char *slotName = luaL_checkstring(L, 2);
    int slot = ModChar_FindSlot(slotName);
    if (slot < 0) {
        return luaL_error(L, "player:set_anim: unknown animation slot '%s'", slotName);
    }
    s16 state = ModChar_PlayerSlotState(p, slot);
    if (state == PAS_RESET) {
        const ModCharDef *c = ModChar_GetForPlayer(p);
        return luaL_error(L, "player:set_anim: character '%s' has no state for slot '%s'", (c != NULL) ? c->id : "?", slotName);
    }
    p->identityBits.animState = (PlayerAnimStateId)state;
    return 0;
}

static int Player_AnimIs(lua_State *L)
{
    PlayerActor *p = ModLuaApi_CheckPlayer(L, 1);
    const char *slotName = luaL_checkstring(L, 2);
    int slot = ModChar_FindSlot(slotName);
    if (slot < 0) {
        return luaL_error(L, "player:anim_is: unknown animation slot '%s'", slotName);
    }
    lua_pushboolean(L, ModChar_StateSlot((int)p->identityBits.animState) == slot);
    return 1;
}

static int Player_ShowSlot(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "player:show_slot");
    PlayerActor *p = ModLuaApi_CheckPlayer(L, 1);
    const char *slotName = luaL_checkstring(L, 2);
    int slot = ModChar_FindSlot(slotName);
    if (slot < 0) {
        return luaL_error(L, "player:show_slot: unknown animation slot '%s'", slotName);
    }
    s16 anim;
    if (ModChar_PlayerSlot(p, slot, &anim, NULL)) {
        p->identityBits.animIndex = anim;
    }
    return 0;
}

static int Player_AnimIndexIs(lua_State *L)
{
    PlayerActor *p = ModLuaApi_CheckPlayer(L, 1);
    const char *slotName = luaL_checkstring(L, 2);
    int slot = ModChar_FindSlot(slotName);
    if (slot < 0) {
        return luaL_error(L, "player:anim_index_is: unknown animation slot '%s'", slotName);
    }
    lua_pushboolean(L, ModChar_IsSlotAnim(p, slot, p->identityBits.animIndex) != 0);
    return 1;
}

static int Player_WallTest(lua_State *L)
{
    PlayerActor *p = ModLuaApi_CheckPlayer(L, 1);
    s32 at = (s32)luaL_checkinteger(L, 2);
    s32 along = (s32)luaL_checkinteger(L, 3);
    s32 dir = (s32)luaL_checkinteger(L, 4);
    s32 layer = lua_isnoneornil(L, 5) ? (s32)p->layer : (s32)luaL_checkinteger(L, 5);
    u8 angle = 0;
    s32 dist = PlayerPhys_WallTest(p, at, along, layer, dir, &angle);
    lua_pushinteger(L, (lua_Integer)dist);
    lua_pushinteger(L, (lua_Integer)angle);
    return 2;
}

static int Player_PartnerIsCarrying(lua_State *L)
{
    PlayerActor *p = ModLuaApi_CheckPlayer(L, 1);
    PlayerActor *partner = &gPlayers[p->identityBits.partnerIndex];
    const ModCharDef *def = ModChar_GetForPlayer(partner);
    if (def == NULL) {
        lua_pushboolean(L, 0);
        return 1;
    }
    const s32 *carry = def->abilities.partnerCarry;
    bool32 carrying;
    if (PLAY_MODE_IS_SOLO(ACTIVE_PLAY_MODE) || p->identityBits.inputSource == 2 || partner->identityBits.inputSource == 2) {
        int partnerChar = ModChar_GetPlayerChar(partner);
        carrying = (carry[0] >= 0 && partner->identityBits.animState == ModChar_SlotState(partnerChar, carry[0]))
                   || (carry[1] >= 0 && partner->identityBits.animState == ModChar_SlotState(partnerChar, carry[1]));
    } else {
        carrying = ModChar_IsSlotAnim(partner, carry[0], partner->identityBits.animIndex)
                   || ModChar_IsSlotAnim(partner, carry[1], partner->identityBits.animIndex);
    }
    lua_pushboolean(L, carrying != 0);
    return 1;
}

static int Player_SoundContinue(lua_State *L)
{
    PlayerActor *p = ModLuaApi_CheckPlayer(L, 1);
    const char *name = luaL_checkstring(L, 2);
    int ev = ModAudio_FindPlayerEvent(name);
    int cue = 0;
    if (ev == MOD_SND_ANIM_STEP) {
        return luaL_error(L, "player:sound_continue: anim_step is played by the animation, not by name");
    }
    if (ev >= 0) {
        cue = ModChar_SoundCue(p, ev, 0);
    } else {
        s32 v = ModPlayerState_NamedSound(p, name);
        if (v != MOD_SOUND_ABSENT) {
            cue = (v > 0) ? v : 0;
        } else if (!lua_isnoneornil(L, 3)) {
            s32 fb = ModLuaAudio_SoundValue(L, 3, "player:sound_continue");
            cue = (fb > 0) ? fb : 0;
        } else {
            return luaL_error(L, "player:sound_continue: '%s' is not a player sound event", name);
        }
    }
    lua_pushboolean(L, cue != 0 && PlayerSfx_StartOrKeep(p, (u16)cue) != 0);
    return 1;
}

/* Built-in 12 C effect spawners; returns TRUE if name matched a built-in spawner. */
bool32 ModLuaMoves_TrySpawnBuiltinEffect(lua_State *L, PlayerActor *p, const char *name)
{
    bool32 hasOffsets = (lua_gettop(L) >= 3 && (!lua_isnoneornil(L, 3) || !lua_isnoneornil(L, 4)));
    if (strcmp(name, "spindash_dust") == 0) {
        PlayerFx_SpawnSpindashDust(p);
        lua_pushboolean(L, 1);
        return TRUE;
    }
    if (strcmp(name, "skid_dust") == 0) {
        PlayerFx_SpawnBrakeDust(p);
        lua_pushboolean(L, 1);
        return TRUE;
    }
    if (strcmp(name, "water_run") == 0) {
        PlayerFx_StartWaterRunSpray(p);
        lua_pushboolean(L, 1);
        return TRUE;
    }
    if (strcmp(name, "run_dust") == 0) {
        PlayerFx_SpawnSlideDust(p);
        lua_pushboolean(L, 1);
        return TRUE;
    }
    if (!hasOffsets && strcmp(name, "air_attack") == 0) {
        PlayerFx_SpawnSonicAirAttackOverlay(p);
        lua_pushboolean(L, 1);
        return TRUE;
    }
    if (!hasOffsets && strcmp(name, "bound_attack") == 0) {
        PlayerSonic_SpawnBoundEcho(p);
        lua_pushboolean(L, 1);
        return TRUE;
    }
    if (strcmp(name, "water_splash") == 0) {
        PlayerKnuckles_SpawnWaterFloatFx(p);
        lua_pushboolean(L, 1);
        return TRUE;
    }
    if (strcmp(name, "hearts_tag") == 0) {
        PlayerAmy_SpawnHammerHearts(p);
        lua_pushboolean(L, 1);
        return TRUE;
    }
    if (strcmp(name, "hearts_tag_air") == 0) {
        PlayerAmy_SpawnTagAirHearts(p);
        lua_pushboolean(L, 1);
        return TRUE;
    }
    if (strcmp(name, "hearts_hammer_ground") == 0) {
        PlayerAmy_SpawnAirAttackHearts(p);
        lua_pushboolean(L, 1);
        return TRUE;
    }
    if (strcmp(name, "hearts_hammer_air") == 0) {
        PlayerAmy_SpawnAirPikoHearts(p);
        lua_pushboolean(L, 1);
        return TRUE;
    }
    if (strcmp(name, "hearts_hammer_spin") == 0) {
        PlayerAmy_SpawnDownAttackHearts(p);
        lua_pushboolean(L, 1);
        return TRUE;
    }
    if (strcmp(name, "hearts_hammer_swirl") == 0) {
        PlayerAmy_SpawnTrickHearts(p);
        lua_pushboolean(L, 1);
        return TRUE;
    }
    if (strcmp(name, "warp_sparkle") == 0) {
        PlayerFx_SpawnWarpRingBurst(p);
        lua_pushboolean(L, 1);
        return TRUE;
    }
    return FALSE;
}

static int Player_LandEventLua(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "player:land_event");
    PlayerActor *p = ModLuaApi_CheckPlayer(L, 1);
    Player_LandEvent(p);
    return 0;
}

static int Player_CommandCompanion(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "player:command_companion");
    PlayerActor *p = ModLuaApi_CheckPlayer(L, 1);
    s16 cmd = -1;
    if (lua_type(L, 2) == LUA_TSTRING) {
        const char *name = lua_tostring(L, 2);
        if (strcmp(name, "follow") == 0) {
            cmd = 0;
        } else if (strcmp(name, "return") == 0) {
            cmd = 1;
        } else if (strcmp(name, "hurt") == 0) {
            cmd = 4;
        } else if (strcmp(name, "fly_exhausted") == 0 || strcmp(name, "attack_return") == 0) {
            cmd = 5;
        } else if (strcmp(name, "act_clear") == 0 || strcmp(name, "lend") == 0) {
            cmd = 6;
        } else if (strcmp(name, "act_clear_gold") == 0 || strcmp(name, "lend_air") == 0) {
            cmd = 7;
        } else if (strcmp(name, "attack") == 0) {
            cmd = 9;
        } else if (strcmp(name, "attack_air") == 0) {
            cmd = 10;
        } else if (strcmp(name, "tag_hold") == 0) {
            cmd = 12;
        } else if (strcmp(name, "trick_attack") == 0) {
            cmd = 13;
        } else {
            return luaL_argerror(L, 2, "unknown companion command name");
        }
    } else {
        lua_Integer c = luaL_checkinteger(L, 2);
        luaL_argcheck(L, c >= 0 && c <= 15, 2, "companion command must be 0..15 or a named command");
        cmd = (s16)c;
    }
    Cheese_RequestAction(cmd, p);
    return 0;
}

static int Player_DeathEvent(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "player:death_event");
    PlayerActor *p = ModLuaApi_CheckPlayer(L, 1);
    lua_pushboolean(L, ModEvent_PlayerDeath(p) != 0);
    return 1;
}

static int Player_MoveShapeLua(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "player:move_shape");
    PlayerActor *p = ModLuaApi_CheckPlayer(L, 1);
    const char *shape = luaL_checkstring(L, 2);
    int anchor = PLAYER_BOX_ANCHOR_RULE;
    if (!lua_isnoneornil(L, 3)) {
        const char *a = luaL_checkstring(L, 3);
        if (strcmp(a, "feet") == 0) {
            anchor = PLAYER_BOX_ANCHOR_FEET;
        } else if (strcmp(a, "centre") == 0 || strcmp(a, "center") == 0) {
            anchor = PLAYER_BOX_ANCHOR_CENTRE;
        } else {
            return luaL_argerror(L, 3, "anchor must be \"feet\" or \"centre\"");
        }
    }
    lua_pushboolean(L, PlayerPhys_MoveShape(p, shape, anchor) != 0);
    return 1;
}

/* Character-defined physics & ability query helpers for Lua moves */
static int Player_ScaleJumpImpulse(lua_State *L)
{
    PlayerActor *p = ModLuaApi_CheckPlayer(L, 1);
    s32 imp = (s32)luaL_checkinteger(L, 2);
    imp = ModLoader_ScaleJumpImpulse(imp);
    lua_pushinteger(L, (lua_Integer)ModChar_ScaleJumpImpulse(p, imp));
    return 1;
}

static int Player_SpindashReleaseQ(lua_State *L)
{
    PlayerActor *p = ModLuaApi_CheckPlayer(L, 1);
    int level = (int)luaL_checkinteger(L, 2);
    lua_pushinteger(L, (lua_Integer)(s32)(ModChar_SpindashRelease(p, level) * 256.0f));
    return 1;
}

static int Player_JumpReleaseCapQ(lua_State *L)
{
    PlayerActor *p = ModLuaApi_CheckPlayer(L, 1);
    bool32 underwater = lua_toboolean(L, 2);
    lua_pushinteger(L, (lua_Integer)ModChar_JumpReleaseCap(p, underwater));
    return 1;
}

static int Player_DeathImpulseQ(lua_State *L)
{
    PlayerActor *p = ModLuaApi_CheckPlayer(L, 1);
    bool32 underwater = lua_toboolean(L, 2);
    lua_pushinteger(L, (lua_Integer)(s32)(ModChar_DeathImpulse(p, underwater) * 256.0f));
    return 1;
}

static int Player_CanAirTrick(lua_State *L)
{
    PlayerActor *p = ModLuaApi_CheckPlayer(L, 1);
    lua_pushboolean(L, ModChar_CanAirTrick(p) != 0);
    return 1;
}

static int Player_JumpAirCancelsTag(lua_State *L)
{
    PlayerActor *p = ModLuaApi_CheckPlayer(L, 1);
    lua_pushboolean(L, ModChar_JumpAirCancelsTagCharge(p) != 0);
    return 1;
}

static int Player_TagEffectSpawnLua(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "player:tag_effect_spawn");
    PlayerActor *p = ModLuaApi_CheckPlayer(L, 1);
    int variant = lua_isnoneornil(L, 2) ? -1 : (int)luaL_checkinteger(L, 2);
    ModTagEffect_Spawn(p, variant);
    return 0;
}

static int Player_TagEffectAdvanceLua(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "player:tag_effect_advance");
    PlayerActor *p = ModLuaApi_CheckPlayer(L, 1);
    ModTagEffect_Advance(p);
    return 0;
}

static int Player_TagEffectClearLua(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "player:tag_effect_clear");
    PlayerActor *p = ModLuaApi_CheckPlayer(L, 1);
    ModTagEffect_Clear(p);
    return 0;
}

static int Player_TagEffectActiveLua(lua_State *L)
{
    PlayerActor *p = ModLuaApi_CheckPlayer(L, 1);
    lua_pushboolean(L, p->tagChargeTask != NULL);
    return 1;
}

static int Player_TagAuraSpawnLua(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "player:tag_aura_spawn");
    PlayerActor *p = ModLuaApi_CheckPlayer(L, 1);
    ModLuaMovesInt_TagAuraSpawn(p);
    return 0;
}

static int Player_TagAuraClearLua(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "player:tag_aura_clear");
    PlayerActor *p = ModLuaApi_CheckPlayer(L, 1);
    ModLuaMovesInt_TagAuraClear(p);
    return 0;
}

/* Step 3D: Tag-action, team-up, capability & slot helpers */
static int Player_TagActionLua(lua_State *L)
{
    PlayerActor *p = ModLuaApi_CheckPlayer(L, 1);
    bool32 inAir = lua_isnoneornil(L, 2) ? ((p->moveState & MOVE_FLAG_IN_AIR) != 0) : (lua_toboolean(L, 2) != 0);
    PlayerActor *partner = &gPlayers[p->identityBits.partnerIndex];
    int leaderId = ModChar_GetPlayerChar(p);
    int partnerId = ModChar_GetPlayerChar(partner);
    if (ModChar_PairTagActionIsFn(leaderId, partnerId, inAir)) {
        lua_pushliteral(L, "function");
        return 1;
    }
    const char *moveId = ModChar_GetPairTagAction(leaderId, partnerId, inAir);
    if (moveId != NULL && moveId[0] != '\0') {
        lua_pushstring(L, moveId);
    } else {
        lua_pushnil(L);
    }
    return 1;
}

static int Player_InvokeTagActionLua(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "player:invoke_tag_action");
    PlayerActor *p = ModLuaApi_CheckPlayer(L, 1);
    bool32 inAir = lua_isnoneornil(L, 2) ? ((p->moveState & MOVE_FLAG_IN_AIR) != 0) : (lua_toboolean(L, 2) != 0);
    PlayerActor *partner = &gPlayers[p->identityBits.partnerIndex];
    int leaderId = ModChar_GetPlayerChar(p);
    int partnerId = ModChar_GetPlayerChar(partner);
    if (ModChar_PairTagActionIsFn(leaderId, partnerId, inAir)) {
        lua_pushboolean(L, ModChar_InvokePairTagActionFn(p, partner, inAir) != 0);
        return 1;
    }
    const char *moveId = ModChar_GetPairTagAction(leaderId, partnerId, inAir);
    if (moveId != NULL && moveId[0] != '\0') {
        lua_pushboolean(L, ModPlayerState_Enter(p, moveId) != 0);
        return 1;
    }
    lua_pushboolean(L, 0);
    return 1;
}

static int Player_TeamTypeLua(lua_State *L)
{
    PlayerActor *p = ModLuaApi_CheckPlayer(L, 1);
    PlayerActor *partner = &gPlayers[p->identityBits.partnerIndex];
    u8 v = ModChar_TeamTypeVariant(ModChar_GetPlayerChar(p), ModChar_GetPlayerChar(partner));
    if (v == MOD_TEAM_TYPE_SPEED) {
        lua_pushliteral(L, "speed");
    } else if (v == MOD_TEAM_TYPE_POWER) {
        lua_pushliteral(L, "power");
    } else if (v == MOD_TEAM_TYPE_FLY) {
        lua_pushliteral(L, "fly");
    } else {
        lua_pushnil(L);
    }
    return 1;
}

static int Player_TeamNameLua(lua_State *L)
{
    PlayerActor *p = ModLuaApi_CheckPlayer(L, 1);
    PlayerActor *partner = &gPlayers[p->identityBits.partnerIndex];
    const char *s = ModChar_TeamName(ModChar_GetPlayerChar(p), ModChar_GetPlayerChar(partner));
    if (s != NULL && s[0] != '\0') {
        lua_pushstring(L, s);
    } else {
        lua_pushnil(L);
    }
    return 1;
}

static int Player_TeamDescriptionLua(lua_State *L)
{
    PlayerActor *p = ModLuaApi_CheckPlayer(L, 1);
    PlayerActor *partner = &gPlayers[p->identityBits.partnerIndex];
    const char *s = ModChar_TeamDescription(ModChar_GetPlayerChar(p), ModChar_GetPlayerChar(partner));
    if (s != NULL && s[0] != '\0') {
        lua_pushstring(L, s);
    } else {
        lua_pushnil(L);
    }
    return 1;
}

static int Player_PartnerAiIdLua(lua_State *L)
{
    PlayerActor *p = ModLuaApi_CheckPlayer(L, 1);
    PlayerActor *leader = &gPlayers[p->identityBits.partnerIndex];
    const char *s = ModChar_GetPartnerAI(ModChar_GetPlayerChar(leader), ModChar_GetPlayerChar(p));
    if (s != NULL && s[0] != '\0') {
        lua_pushstring(L, s);
    } else {
        lua_pushnil(L);
    }
    return 1;
}

static int Player_CompanionIdLua(lua_State *L)
{
    PlayerActor *p = ModLuaApi_CheckPlayer(L, 1);
    const char *s = ModChar_GetPlayerCompanion(p);
    if (s != NULL && s[0] != '\0') {
        lua_pushstring(L, s);
    } else {
        lua_pushnil(L);
    }
    return 1;
}

static int Player_HasCapability(lua_State *L)
{
    PlayerActor *p = ModLuaApi_CheckPlayer(L, 1);
    const char *name = luaL_checkstring(L, 2);
    const ModCharDef *def = ModChar_GetForPlayer(p);
    if (def == NULL) {
        lua_pushboolean(L, 0);
        return 1;
    }
    const ModCharAbilities *a = &def->abilities;
    bool32 val = FALSE;
    if (strcmp(name, "can_fly") == 0) {
        val = a->canFly;
    } else if (strcmp(name, "can_glide") == 0) {
        val = a->canGlide;
    } else if (strcmp(name, "can_climb") == 0) {
        val = a->canClimb;
    } else if (strcmp(name, "can_air_dash") == 0) {
        val = a->canAirDash;
    } else if (strcmp(name, "can_hammer_bounce") == 0) {
        val = a->canHammerBounce;
    } else if (strcmp(name, "has_attack_companion") == 0) {
        val = ModChar_HasAttackCompanion(p);
    } else if (strcmp(name, "is_super_capable") == 0) {
        val = a->isSuperCapable;
    } else if (strcmp(name, "can_homing_scan") == 0) {
        val = a->canHomingScan;
    } else if (strcmp(name, "can_glide_target_scan") == 0) {
        val = a->canGlideTargetScan;
    } else if (strcmp(name, "can_air_trick") == 0) {
        val = a->canAirTrick;
    } else if (strcmp(name, "jump_air_allow_underwater") == 0) {
        val = a->jumpAirAllowUnderwater;
    } else if (strcmp(name, "jump_air_cancels_tag_charge") == 0) {
        val = a->jumpAirCancelsTagCharge;
    } else {
        return luaL_argerror(L, 2, "unknown capability name");
    }
    lua_pushboolean(L, val != 0);
    return 1;
}

static int Player_Capabilities(lua_State *L)
{
    PlayerActor *p = ModLuaApi_CheckPlayer(L, 1);
    const ModCharDef *def = ModChar_GetForPlayer(p);
    lua_createtable(L, 0, 12);
    if (def == NULL) {
        return 1;
    }
    const ModCharAbilities *a = &def->abilities;
    lua_pushboolean(L, a->canFly != 0);
    lua_setfield(L, -2, "can_fly");
    lua_pushboolean(L, a->canGlide != 0);
    lua_setfield(L, -2, "can_glide");
    lua_pushboolean(L, a->canClimb != 0);
    lua_setfield(L, -2, "can_climb");
    lua_pushboolean(L, a->canAirDash != 0);
    lua_setfield(L, -2, "can_air_dash");
    lua_pushboolean(L, a->canHammerBounce != 0);
    lua_setfield(L, -2, "can_hammer_bounce");
    lua_pushboolean(L, ModChar_HasAttackCompanion(p) != 0);
    lua_setfield(L, -2, "has_attack_companion");
    lua_pushboolean(L, a->isSuperCapable != 0);
    lua_setfield(L, -2, "is_super_capable");
    lua_pushboolean(L, a->canHomingScan != 0);
    lua_setfield(L, -2, "can_homing_scan");
    lua_pushboolean(L, a->canGlideTargetScan != 0);
    lua_setfield(L, -2, "can_glide_target_scan");
    lua_pushboolean(L, a->canAirTrick != 0);
    lua_setfield(L, -2, "can_air_trick");
    lua_pushboolean(L, a->jumpAirAllowUnderwater != 0);
    lua_setfield(L, -2, "jump_air_allow_underwater");
    lua_pushboolean(L, a->jumpAirCancelsTagCharge != 0);
    lua_setfield(L, -2, "jump_air_cancels_tag_charge");
    return 1;
}

static int Player_AbilitySlot(lua_State *L)
{
    PlayerActor *p = ModLuaApi_CheckPlayer(L, 1);
    const char *name = luaL_checkstring(L, 2);
    const ModCharDef *def = ModChar_GetForPlayer(p);
    if (def == NULL) {
        lua_pushnil(L);
        return 1;
    }
    const ModCharAbilities *a = &def->abilities;
    s32 slot = MOD_CHAR_SLOT_NONE;
    if (strcmp(name, "tag_start") == 0) {
        slot = a->tagStart;
    } else if (strcmp(name, "tag_carry_start") == 0) {
        slot = a->tagCarryStart;
    } else if (strcmp(name, "tag_carry_hold") == 0) {
        slot = a->tagCarryHold;
    } else if (strcmp(name, "partner_carry_1") == 0) {
        slot = a->partnerCarry[0];
    } else if (strcmp(name, "partner_carry_2") == 0) {
        slot = a->partnerCarry[1];
    } else if (strcmp(name, "partner_boost") == 0) {
        slot = a->partnerBoost;
    } else if (strcmp(name, "partner_fly_launch") == 0) {
        slot = a->partnerFlyLaunch;
    } else if (strcmp(name, "trick_neutral") == 0) {
        slot = a->trickNeutralSlot;
    } else if (strcmp(name, "trick_up_followup") == 0) {
        slot = a->trickUpFollowup;
    } else if (strcmp(name, "trick_down_followup") == 0) {
        slot = a->trickDownFollowup;
    } else {
        return luaL_argerror(L, 2, "unknown ability slot name");
    }
    const char *slotName = (slot >= 0) ? ModChar_SlotName(slot) : NULL;
    if (slotName != NULL) {
        lua_pushstring(L, slotName);
    } else {
        lua_pushnil(L);
    }
    return 1;
}

static int Player_HasSlot(lua_State *L)
{
    PlayerActor *p = ModLuaApi_CheckPlayer(L, 1);
    const char *slotName = luaL_checkstring(L, 2);
    int slot = ModChar_FindSlot(slotName);
    lua_pushboolean(L, slot >= 0 && ModChar_PlayerSlot(p, slot, NULL, NULL) != 0);
    return 1;
}

static int Player_LandResets(lua_State *L)
{
    PlayerActor *p = ModLuaApi_CheckPlayer(L, 1);
    lua_pushboolean(L, ModChar_LandResets(p, (s16)p->identityBits.animState) != 0);
    return 1;
}

static const luaL_Reg kPlayerMoveMethods[] = {
    { "clear_colliding", Player_ClearColliding },
    { "ground_to_air_speed", Player_GroundToAirSpeed },
    { "move", Player_Move },
    { "collide_air", Player_CollideAir },
    { "collide_air_all", Player_CollideAirAll },
    { "collide_ground", Player_CollideGround },
    { "follow_ground", Player_LuaFollowGround },
    { "collide_walls", Player_CollideWalls },
    { "apply_slope", Player_ApplySlope },
    { "sensor", Player_Sensor },
    { "sensor_raw", Player_SensorRaw },
    { "slot_variants", Player_SlotVariants },
    { "clearance", Player_Clearance },
    { "collide_glide", Player_CollideGlide },
    { "glide_wall_check", Player_GlideWallCheck },
    { "land", Player_Land },
    { "ramp_contact", Player_RampContact },
    { "below_stage", Player_BelowStage },
    { "run_state", Player_RunState },
    { "in_state", Player_InState },
    { "tunable", Player_Tunable },
    { "bound_move", Player_BoundMove },
    { "button", Player_Button },
    { "pressed", Player_Pressed },
    { "set_anim", Player_SetAnim },
    { "anim_is", Player_AnimIs },
    { "show_slot", Player_ShowSlot },
    { "anim_index_is", Player_AnimIndexIs },
    { "wall_test", Player_WallTest },
    { "partner_is_carrying", Player_PartnerIsCarrying },
    { "sound_continue", Player_SoundContinue },
    { "land_event", Player_LandEventLua },
    { "command_companion", Player_CommandCompanion },
    { "death_event", Player_DeathEvent },
    { "tag_effect_spawn", Player_TagEffectSpawnLua },
    { "tag_effect_advance", Player_TagEffectAdvanceLua },
    { "tag_effect_clear", Player_TagEffectClearLua },
    { "tag_effect_active", Player_TagEffectActiveLua },
    { "tag_aura_spawn", Player_TagAuraSpawnLua },
    { "tag_aura_clear", Player_TagAuraClearLua },
    { "tag_action", Player_TagActionLua },
    { "invoke_tag_action", Player_InvokeTagActionLua },
    { "team_type", Player_TeamTypeLua },
    { "team_name", Player_TeamNameLua },
    { "team_description", Player_TeamDescriptionLua },
    { "partner_ai_id", Player_PartnerAiIdLua },
    { "companion_id", Player_CompanionIdLua },
    { "has_capability", Player_HasCapability },
    { "capabilities", Player_Capabilities },
    { "ability_slot", Player_AbilitySlot },
    { "has_slot", Player_HasSlot },
    { "move_shape", Player_MoveShapeLua },
    { "scale_jump_impulse", Player_ScaleJumpImpulse },
    { "spindash_release_q", Player_SpindashReleaseQ },
    { "jump_release_cap_q", Player_JumpReleaseCapQ },
    { "death_impulse_q", Player_DeathImpulseQ },
    { "can_air_trick", Player_CanAirTrick },
    { "jump_air_cancels_tag", Player_JumpAirCancelsTag },
    { "land_resets", Player_LandResets },
    { NULL, NULL },
};

bool32 ModLuaMovesInt_PushPlayerMethod(lua_State *L, const char *k)
{
    for (const luaL_Reg *r = kPlayerMoveMethods; r->name != NULL; r++) {
        if (strcmp(k, r->name) == 0) {
            lua_pushcfunction(L, r->func);
            return TRUE;
        }
    }
    return FALSE;
}
