#include "mod_bosses_internal.h"

/*
 * Lua Bosses — Boss instance methods (`sa3.boss_self` metatable).
 */

static LuaBoss *CheckBossSelfAllowDestroying(lua_State *L, int idx)
{
    BossHandleUD *ud;
    idx = lua_absindex(L, idx);
    if (!lua_istable(L, idx)) {
        luaL_error(L, "expected boss instance table");
        return NULL;
    }
    lua_getfield(L, idx, "_handle");
    ud = (BossHandleUD *)luaL_testudata(L, -1, BOSS_HANDLE_MT);
    lua_pop(L, 1);
    if (ud == NULL || ud->boss == NULL || ud->boss->gen != ud->gen) {
        luaL_error(L, "boss instance is no longer active");
        return NULL;
    }
    return ud->boss;
}

static int L_BossLockArena(lua_State *L)
{
    LuaBoss *b = BossInt_CheckBossSelf(L, 1);
    s32 minX = (s32)luaL_checkinteger(L, 2);
    s32 maxX = (s32)luaL_checkinteger(L, 3);
    bool32 hasY = (!lua_isnoneornil(L, 4) || !lua_isnoneornil(L, 5)) ? TRUE : FALSE;
    s32 minY = (s32)luaL_optinteger(L, 4, gCamera.minY);
    s32 maxY = (s32)luaL_optinteger(L, 5, gCamera.maxY);

    ModLua_DenyInAudioScope(L, "boss:lock_arena");
    b->arenaLocked = TRUE;
    b->arenaHasY = hasY;
    b->arenaMinX = minX;
    b->arenaMaxX = maxX;
    b->arenaMinY = minY;
    b->arenaMaxY = maxY;
    b->scrollActive = FALSE;
    b->scrollSpeed = 0.0f;
    b->scrollAccel = 0.0f;

    /* Respect TriggerBossOrGoal pan until trigger phase == 2 so arena/widescreen pan completes cleanly. */
    if (BossInt_GetTriggerPhase(b) == 2) {
        s32 effMinX = minX, effMaxX = maxX, effMinY = minY, effMaxY = maxY;
        BossInt_ExpandArenaForViewport(&effMinX, &effMaxX, &effMinY, &effMaxY, hasY);
        gCamera.minX = effMinX;
        gCamera.maxX = effMaxX;
        if (hasY && !b->vLoopActive) {
            gCamera.minY = effMinY;
            gCamera.maxY = effMaxY;
        }
    }
    return 0;
}

static int L_BossUnlockArena(lua_State *L)
{
    LuaBoss *b = BossInt_CheckBossSelf(L, 1);
    s32 addMaxX = (s32)luaL_optinteger(L, 2, 480);
    bool32 hasNewMaxY = !lua_isnoneornil(L, 3);
    s32 newMaxY = hasNewMaxY ? (s32)luaL_checkinteger(L, 3) : 0;
    bool32 hasNewMinY = !lua_isnoneornil(L, 4);
    s32 newMinY = hasNewMinY ? (s32)luaL_checkinteger(L, 4) : 0;
    s32 levelMaxX = (CURRENT_GAME_MODE != GAME_MODE_MP_SINGLE_PACK) ? (s32)gCameraMaxCoords[gStageData.currentLevel][0] : 0;
    s32 levelMaxY = (CURRENT_GAME_MODE != GAME_MODE_MP_SINGLE_PACK) ? (s32)gCameraMaxCoords[gStageData.currentLevel][1] : 0;
    int numP = BossInt_ActivePlayerCount();

    ModLua_DenyInAudioScope(L, "boss:unlock_arena");
    b->arenaLocked = FALSE;

    if (addMaxX != 0) {
        gCamera.maxX += addMaxX;
        if (levelMaxX > 0 && gCamera.maxX > levelMaxX) {
            gCamera.maxX = levelMaxX;
        }
    }
    if (hasNewMinY) {
        gCamera.minY = newMinY;
    }
    if (hasNewMaxY) {
        if (levelMaxY > 0 && newMaxY > levelMaxY) {
            newMaxY = levelMaxY;
        }
        gCamera.maxY = newMaxY;
        if (gCamera.maxY - gCamera.minY < (s32)gDisplayHeight) {
            gCamera.minY = gCamera.maxY - (s32)gDisplayHeight;
            if (gCamera.minY < 0) {
                gCamera.minY = 0;
            }
        }
    }
    for (int pi = 0; pi < numP; pi++) {
        gPlayers[pi].moveState &= ~MOVESTATE_IGNORE_INPUT;
    }
    return 0;
}

static int L_BossSetVerticalLoop(lua_State *L)
{
    LuaBoss *b = BossInt_CheckBossSelf(L, 1);
    ModLua_DenyInAudioScope(L, "boss:set_vertical_loop");
    if (lua_isnoneornil(L, 2) || (lua_isboolean(L, 2) && !lua_toboolean(L, 2))) {
        b->vLoopActive = FALSE;
        b->vLoopWrappedThisFrame = FALSE;
        b->vCamSpanActive = FALSE;
        return 0;
    }
    b->vLoopMinY = (s32)luaL_checkinteger(L, 2);
    b->vLoopDelta = (s32)luaL_checkinteger(L, 3);
    b->vLoopActive = (b->vLoopDelta > 0) ? TRUE : FALSE;
    b->vLoopWrappedThisFrame = FALSE;
    return 0;
}

static int L_BossSetVerticalCamSpan(lua_State *L)
{
    LuaBoss *b = BossInt_CheckBossSelf(L, 1);
    ModLua_DenyInAudioScope(L, "boss:set_vertical_cam_span");
    if (lua_isnoneornil(L, 2) || (lua_isboolean(L, 2) && !lua_toboolean(L, 2))) {
        b->vCamSpanActive = FALSE;
        return 0;
    }
    b->vCamThresholdY = (s32)luaL_checkinteger(L, 2);
    b->vCamSpanBelow = (s32)luaL_checkinteger(L, 3);
    b->vCamSpanAbove = (s32)luaL_optinteger(L, 4, b->vCamSpanBelow);
    b->vCamMaxYOffset = (s32)luaL_optinteger(L, 5, 20);
    b->vCamSpanActive = TRUE;
    return 0;
}

static int L_BossSetScroll(lua_State *L)
{
    LuaBoss *b = BossInt_CheckBossSelf(L, 1);
    f32 speed = (f32)luaL_checknumber(L, 2);
    f32 accel = (f32)luaL_optnumber(L, 3, 0.0);
    f32 maxSpeed = (f32)luaL_optnumber(L, 4, (lua_Number)speed);

    ModLua_DenyInAudioScope(L, "boss:set_scroll");
    b->scrollSpeed = speed;
    b->scrollAccel = accel;
    b->scrollMaxSpeed = maxSpeed;
    b->scrollActive = (speed != 0.0f || accel != 0.0f) ? TRUE : FALSE;
    if (!b->scrollActive) {
        b->arenaLocked = TRUE;
    } else {
        b->arenaLocked = FALSE;
    }
    BossInt_SyncToLua(L, b);
    return 0;
}

static int L_BossSetScreenPos(lua_State *L)
{
    LuaBoss *b = BossInt_CheckBossSelf(L, 1);
    f32 sx = (f32)luaL_checknumber(L, 2);
    f32 sy = (f32)luaL_checknumber(L, 3);

    ModLua_DenyInAudioScope(L, "boss:set_screen_pos");
    b->screenRelative = TRUE;
    b->screenX = sx;
    b->screenY = sy;
    b->worldX = (f32)gCamera.x + sx;
    b->worldY = (f32)gCamera.y + sy;
    BossInt_UpdatePartSprites(b);
    BossInt_SyncToLua(L, b);
    return 0;
}

static int L_BossSetWorldPos(lua_State *L)
{
    LuaBoss *b = BossInt_CheckBossSelf(L, 1);
    f32 wx = (f32)luaL_checknumber(L, 2);
    f32 wy = (f32)luaL_checknumber(L, 3);

    ModLua_DenyInAudioScope(L, "boss:set_world_pos");
    b->screenRelative = FALSE;
    b->worldX = wx;
    b->worldY = wy;
    BossInt_UpdatePartSprites(b);
    BossInt_SyncToLua(L, b);
    return 0;
}

static int L_BossAddPart(lua_State *L)
{
    LuaBoss *b = BossInt_CheckBossSelf(L, 1);
    const char *name = luaL_checkstring(L, 2);
    int slot = -1;
    BossPart *part;
    char err[128];

    ModLua_DenyInAudioScope(L, "boss:add_part");

    for (int i = 0; i < BOSS_MAX_PARTS; i++) {
        if (b->parts[i].inUse && strcmp(b->parts[i].name, name) == 0) {
            slot = i;
            break;
        }
        if (!b->parts[i].inUse && slot < 0) {
            slot = i;
        }
    }
    if (slot < 0) {
        return luaL_error(L, "boss:add_part: too many parts (max %d)", BOSS_MAX_PARTS);
    }

    part = &b->parts[slot];
    if (part->inUse && part->spriteIdx >= 0 && ModSprite_IsInstanceValid(part->spriteIdx, part->spriteGen)) {
        ModSprite_DestroyInstance(part->spriteIdx, part->spriteGen);
    }
    memset(part, 0, sizeof(*part));
    part->inUse = TRUE;
    part->visible = TRUE;
    part->priority = 2;
    part->oamOrder = 16;
    part->scaleX = 1.0f;
    part->scaleY = 1.0f;
    part->speed = 1.0f;
    part->animId = -1;
    part->spriteIdx = -1;
    snprintf(part->name, sizeof(part->name), "%s", name);

    if (lua_istable(L, 3)) {
        lua_getfield(L, 3, "anim");
        part->animId = BossInt_ResolveAnimArg(L, -1);
        lua_pop(L, 1);

        lua_getfield(L, 3, "variant");
        if (lua_isinteger(L, -1)) part->variant = (u8)lua_tointeger(L, -1);
        lua_pop(L, 1);

        lua_getfield(L, 3, "ox");
        if (lua_isnumber(L, -1)) part->ox = (f32)lua_tonumber(L, -1);
        lua_pop(L, 1);

        lua_getfield(L, 3, "oy");
        if (lua_isnumber(L, -1)) part->oy = (f32)lua_tonumber(L, -1);
        lua_pop(L, 1);

        lua_getfield(L, 3, "x");
        if (lua_isnumber(L, -1)) { part->x = (f32)lua_tonumber(L, -1); part->worldPos = TRUE; }
        lua_pop(L, 1);

        lua_getfield(L, 3, "y");
        if (lua_isnumber(L, -1)) { part->y = (f32)lua_tonumber(L, -1); part->worldPos = TRUE; }
        lua_pop(L, 1);

        lua_getfield(L, 3, "visible");
        if (!lua_isnil(L, -1)) part->visible = lua_toboolean(L, -1) ? TRUE : FALSE;
        lua_pop(L, 1);

        lua_getfield(L, 3, "flip_h");
        if (!lua_isnil(L, -1)) part->flipH = lua_toboolean(L, -1) ? TRUE : FALSE;
        lua_pop(L, 1);

        lua_getfield(L, 3, "flip_v");
        if (!lua_isnil(L, -1)) part->flipV = lua_toboolean(L, -1) ? TRUE : FALSE;
        lua_pop(L, 1);

        lua_getfield(L, 3, "priority");
        if (lua_isinteger(L, -1)) part->priority = (u8)lua_tointeger(L, -1);
        lua_pop(L, 1);

        lua_getfield(L, 3, "oam_order");
        if (lua_isinteger(L, -1)) {
            int ord = (int)lua_tointeger(L, -1);
            if (ord < 0) ord = 0;
            if (ord > 31) ord = 31;
            part->oamOrder = (u8)ord;
        }
        lua_pop(L, 1);

        lua_getfield(L, 3, "rotation");
        if (lua_isnumber(L, -1)) part->rotation = (f32)lua_tonumber(L, -1);
        lua_pop(L, 1);

        lua_getfield(L, 3, "scale_x");
        if (lua_isnumber(L, -1)) part->scaleX = (f32)lua_tonumber(L, -1);
        lua_pop(L, 1);

        lua_getfield(L, 3, "scale_y");
        if (lua_isnumber(L, -1)) part->scaleY = (f32)lua_tonumber(L, -1);
        lua_pop(L, 1);

        lua_getfield(L, 3, "speed");
        if (lua_isnumber(L, -1)) {
            f32 spd = (f32)lua_tonumber(L, -1);
            if (spd < 0.0f) spd = 0.0f;
            if (spd > 15.0f) spd = 15.0f;
            part->speed = spd;
        }
        lua_pop(L, 1);

        lua_getfield(L, 3, "colors");
        if (!lua_isnil(L, -1)) {
            if (lua_isboolean(L, -1) && !lua_toboolean(L, -1)) {
                part->colors = COLORS_NONE;
            } else {
                char cname[COLOR_NAME_MAX];
                snprintf(cname, sizeof(cname), "%s.boss_part_colors",
                         ModLuaContent_CurModId()[0] ? ModLuaContent_CurModId() : "vanilla");
                part->colors = ModLuaContent_ToColors(L, -1, "boss:add_part.colors", cname);
            }
        }
        lua_pop(L, 1);

        lua_getfield(L, 3, "look");
        if (!lua_isnil(L, -1)) {
            if (lua_isboolean(L, -1) && !lua_toboolean(L, -1)) {
                part->look = LOOK_NONE;
            } else {
                part->look = ModLuaContent_ToLook(L, -1, "boss:add_part.look");
            }
        }
        lua_pop(L, 1);

        lua_getfield(L, 3, "hurtbox");
        if (lua_istable(L, -1)) BossInt_ReadBoxTable(L, -1, &part->boxes[BOSS_BOX_HURTBOX]);
        lua_pop(L, 1);

        lua_getfield(L, 3, "attack");
        if (lua_istable(L, -1)) BossInt_ReadBoxTable(L, -1, &part->boxes[BOSS_BOX_ATTACK]);
        lua_pop(L, 1);

        lua_getfield(L, 3, "solid");
        if (lua_istable(L, -1)) BossInt_ReadBoxTable(L, -1, &part->boxes[BOSS_BOX_SOLID]);
        lua_pop(L, 1);
    }

    if (part->animId >= 0) {
        part->spriteIdx = ModSprite_SpawnInstance(part->animId, b->modIdx, &part->spriteGen, err, sizeof(err));
        BossInt_PartSyncSprite(b, part);
    }

    BossInt_PushPartUD(L, b, slot);
    return 1;
}

static int L_BossGetPart(lua_State *L)
{
    LuaBoss *b = BossInt_CheckBossSelf(L, 1);
    const char *name = luaL_checkstring(L, 2);
    for (int i = 0; i < BOSS_MAX_PARTS; i++) {
        if (b->parts[i].inUse && strcmp(b->parts[i].name, name) == 0) {
            BossInt_PushPartUD(L, b, i);
            return 1;
        }
    }
    lua_pushnil(L);
    return 1;
}

static int L_BossRemovePart(lua_State *L)
{
    LuaBoss *b = BossInt_CheckBossSelf(L, 1);
    const char *name = luaL_checkstring(L, 2);
    ModLua_DenyInAudioScope(L, "boss:remove_part");
    for (int i = 0; i < BOSS_MAX_PARTS; i++) {
        if (b->parts[i].inUse && strcmp(b->parts[i].name, name) == 0) {
            if (b->parts[i].spriteIdx >= 0 && ModSprite_IsInstanceValid(b->parts[i].spriteIdx, b->parts[i].spriteGen)) {
                ModSprite_DestroyInstance(b->parts[i].spriteIdx, b->parts[i].spriteGen);
            }
            memset(&b->parts[i], 0, sizeof(b->parts[i]));
            b->parts[i].spriteIdx = -1;
            b->parts[i].animId = -1;
            lua_pushboolean(L, 1);
            return 1;
        }
    }
    lua_pushboolean(L, 0);
    return 1;
}

static int L_BossDamage(lua_State *L)
{
    LuaBoss *b = BossInt_CheckBossSelf(L, 1);
    s32 amount = (s32)luaL_optinteger(L, 2, 1);
    const char *partName = luaL_optstring(L, 4, "body");
    bool32 hasPlayerArg = !lua_isnoneornil(L, 3);

    ModLua_DenyInAudioScope(L, "boss:damage");
    if (b->defeated || b->invulnFrames > 0 || amount <= 0) {
        lua_pushboolean(L, 0);
        return 1;
    }

    BossInt_SyncFromLua(L, b);
    if (b->hasHp) {
        b->hp -= amount;
        if (b->hp < 0) {
            b->hp = 0;
        }
    }
    b->invulnFrames = b->defaultInvuln;
    BossInt_SyncToLua(L, b);

    /* Call on_hit(self, player, part) */
    if (hasPlayerArg) {
        lua_pushvalue(L, 3);
    } else {
        ModLuaApi_PushPlayer(L, &gPlayers[gStageData.playerIndex]);
    }
    lua_pushstring(L, partName);
    BossInt_CallHook(L, b, "on_hit", 2);

    /* Fire boss_hit event (also fires boss_defeated when hitsLeft == 0) */
    ModEvent_BossHit(b->hasHp ? (int)b->hp : -1);

    if (b->hasHp && b->hp <= 0 && !b->defeated) {
        b->defeated = TRUE;
        BossInt_SyncToLua(L, b);
        BossInt_CallHook(L, b, "on_defeat", 0);
    }

    lua_pushboolean(L, 1);
    return 1;
}

static int L_BossDefeat(lua_State *L)
{
    LuaBoss *b = BossInt_CheckBossSelf(L, 1);
    ModLua_DenyInAudioScope(L, "boss:defeat");
    if (b->defeated) {
        return 0;
    }
    b->defeated = TRUE;
    if (b->hasHp) {
        b->hp = 0;
    }
    BossInt_SyncToLua(L, b);
    BossInt_CallHook(L, b, "on_defeat", 0);
    ModEvent_BossDefeated();
    return 0;
}

static int L_BossSetPhase(lua_State *L)
{
    LuaBoss *b = BossInt_CheckBossSelf(L, 1);
    s32 newPhase = (s32)luaL_checkinteger(L, 2);
    ModLua_DenyInAudioScope(L, "boss:set_phase");
    if (b->phase == newPhase) {
        return 0;
    }
    b->phase = newPhase;
    BossInt_SyncToLua(L, b);
    lua_pushinteger(L, newPhase);
    BossInt_CallHook(L, b, "on_phase_change", 1);
    return 0;
}

static int L_BossSetTriggerPhase(lua_State *L)
{
    LuaBoss *b = BossInt_CheckBossSelf(L, 1);
    s32 phase = (s32)luaL_checkinteger(L, 2);
    ModLua_DenyInAudioScope(L, "boss:set_trigger_phase");
    BossInt_SetTriggerPhase(L, b, (u8)(phase & 0xFF));
    return 0;
}

static int L_BossSetMusic(lua_State *L)
{
    const char *cue = luaL_checkstring(L, 2);
    int cueNum;
    ModAudioCueInfo info;
    BossInt_CheckBossSelf(L, 1);
    ModLua_DenyInAudioScope(L, "boss:set_music");
    cueNum = ModAudio_FindCue(cue);
    if (cueNum >= 0 && ModAudio_GetCueInfo(cueNum, &info)) {
        ModAudioSource prev = ModAudio_SetSource(MOD_AUDIO_SOURCE_LUA);
        if (info.bus == MOD_AUDIO_BUS_JINGLE) {
            u16 n = (u16)cueNum;
            ModAudio_MusicStop(0.0f);
            ModAudio_RouteOn(&n, 0, 0.0f, NULL);
        } else {
            ModAudio_MusicPlay(cueNum, FALSE, 0.0f);
        }
        ModAudio_SetSource(prev);
    }
    return 0;
}

static int L_BossPlaySound(lua_State *L)
{
    const char *cue = luaL_checkstring(L, 2);
    int cueNum;
    BossInt_CheckBossSelf(L, 1);
    ModLua_DenyInAudioScope(L, "boss:play_sound");
    cueNum = ModAudio_FindCue(cue);
    if (cueNum >= 0) {
        ModAudioPlayOpts opts;
        memset(&opts, 0, sizeof(opts));
        opts.volume = 1.0f;
        ModAudio_Play(cueNum, &opts);
    }
    return 0;
}

static int L_BossStopSound(lua_State *L)
{
    const char *cue = luaL_checkstring(L, 2);
    f32 fade = (f32)luaL_optnumber(L, 3, 0.0);
    int cueNum;
    CheckBossSelfAllowDestroying(L, 1);
    ModLua_DenyInAudioScope(L, "boss:stop_sound");
    cueNum = ModAudio_FindCue(cue);
    if (cueNum >= 0) {
        ModAudio_StopCue(cueNum, fade);
    }
    return 0;
}

static int L_BossScreenShake(lua_State *L)
{
    u32 amp = (u32)luaL_optinteger(L, 2, 0x800);
    u32 freq = (u32)luaL_optinteger(L, 3, 0x10);
    u32 dur = (u32)luaL_optinteger(L, 4, 0x40);
    u32 flags = (u32)luaL_optinteger(L, 5, SCREENSHAKE_RANDOM_VALUE | SCREENSHAKE_HORIZONTAL | SCREENSHAKE_VERTICAL);
    BossInt_CheckBossSelf(L, 1);
    ModLua_DenyInAudioScope(L, "boss:screen_shake");
    CreateScreenShake(amp, freq, dur, 0xFF, flags);
    return 0;
}

static int L_BossCheckPlayerHits(lua_State *L)
{
    LuaBoss *b = BossInt_CheckBossSelf(L, 1);
    int numP = BossInt_ActivePlayerCount();
    bool32 didHit = FALSE;
    bool8 playerHitBoss[NUM_MULTI_PLAYER_CHARS];

    memset(playerHitBoss, 0, sizeof(playerHitBoss));
    ModLua_DenyInAudioScope(L, "boss:check_player_hits");
    BossInt_SyncFromLua(L, b);

    /* Pass 1: Dedicated hurtbox pass across ALL visible parts BEFORE solid/attack passes */
    if (!b->defeated && b->invulnFrames == 0) {
        for (int i = 0; i < BOSS_MAX_PARTS && !didHit; i++) {
            BossPart *part = &b->parts[i];
            BossBox *hb;
            f32 wx, wy;
            if (!part->inUse || !part->visible || !part->boxes[BOSS_BOX_HURTBOX].valid) {
                continue;
            }
            hb = &part->boxes[BOSS_BOX_HURTBOX];
            BossInt_PartWorldOrigin(b, part, &wx, &wy);

            for (int pi = 0; pi < numP; pi++) {
                Player *p = &gPlayers[pi];
                if (p->moveState & MOVESTATE_DEAD) {
                    continue;
                }
                /* In Nonaggression SP, only Super Sonic (PLAYER_1) directly damages the open core */
                if (IS_EXTRA_STAGE(gStageData.currentLevel) && pi == PLAYER_2 && CURRENT_GAME_MODE != GAME_MODE_MP_STORY_COOP) {
                    continue;
                }
                if (BossInt_IsPlayerAttacking(p)
                    && BossInt_PlayerAttackOverlapsBox(p, wx + hb->x1, wy + hb->y1, wx + hb->x2, wy + hb->y2)) {
                    if (IS_EXTRA_STAGE(gStageData.currentLevel)) {
                        if (p->charFlags.character == SONIC) {
                            sub_8010C88(p);
                        } else {
                            sub_8010C58(p);
                        }
                    } else {
                        /* Bounce player off boss */
                        p->qSpeedAirY = -Q(4.5);
                        if (I(p->qWorldX) < (s32)wx) {
                            p->qSpeedAirX = -Q(2.5);
                        } else {
                            p->qSpeedAirX = Q(2.5);
                        }
                    }
                    if (b->hasHp) {
                        b->hp--;
                        if (b->hp < 0) b->hp = 0;
                    }
                    b->invulnFrames = b->defaultInvuln;
                    BossInt_SyncToLua(L, b);

                    ModLuaApi_PushPlayer(L, p);
                    lua_pushstring(L, part->name);
                    BossInt_CallHook(L, b, "on_hit", 2);
                    ModEvent_BossHit(b->hasHp ? (int)b->hp : -1);
                    if (b->hasHp && b->hp <= 0 && !b->defeated) {
                        b->defeated = TRUE;
                        BossInt_SyncToLua(L, b);
                        BossInt_CallHook(L, b, "on_defeat", 0);
                    }
                    playerHitBoss[pi] = TRUE;
                    didHit = TRUE;
                    break;
                }
            }

            if (!didHit && BossInt_CheeseOverlapsBox(wx, wy, hb->x1, hb->y1, hb->x2, hb->y2)) {
                Player *pLead = &gPlayers[gStageData.playerIndex];
                if (b->hasHp) {
                    b->hp--;
                    if (b->hp < 0) b->hp = 0;
                }
                b->invulnFrames = b->defaultInvuln;
                BossInt_SyncToLua(L, b);

                ModLuaApi_PushPlayer(L, pLead);
                lua_pushstring(L, part->name);
                BossInt_CallHook(L, b, "on_hit", 2);
                ModEvent_BossHit(b->hasHp ? (int)b->hp : -1);
                if (b->hasHp && b->hp <= 0 && !b->defeated) {
                    b->defeated = TRUE;
                    BossInt_SyncToLua(L, b);
                    BossInt_CallHook(L, b, "on_defeat", 0);
                }
                didHit = TRUE;
                break;
            }
        }
    }

    /* Pass 2: Solid boxes across all visible parts */
    if (!b->destroying) {
        for (int pi = 0; pi < numP; pi++) {
            Player *p = &gPlayers[pi];
            if (p->moveState & MOVESTATE_DEAD) {
                continue;
            }
            for (int i = 0; i < BOSS_MAX_PARTS; i++) {
                BossPart *part = &b->parts[i];
                BossBox *sb;
                f32 wx, wy, sx1, sy1, sx2, sy2;
                if (!part->inUse || !part->visible || !part->boxes[BOSS_BOX_SOLID].valid) {
                    continue;
                }
                sb = &part->boxes[BOSS_BOX_SOLID];
                BossInt_PartWorldOrigin(b, part, &wx, &wy);
                sx1 = wx + sb->x1;
                sy1 = wy + sb->y1;
                sx2 = wx + sb->x2;
                sy2 = wy + sb->y2;
                if (BossInt_PlayerOverlapsBox(p, sx1, sy1, sx2, sy2)) {
                    f32 px = (f32)p->qWorldX / 256.0f;
                    f32 py = (f32)p->qWorldY / 256.0f;
                    f32 hw = (f32)(p->spriteOffsetX > 0 ? p->spriteOffsetX : 8);
                    f32 hh = (f32)(p->spriteOffsetY > 0 ? p->spriteOffsetY : 16);
                    f32 penTop = (py + hh) - sy1;
                    f32 penBot = sy2 - (py - hh);
                    f32 penLeft = (px + hw) - sx1;
                    f32 penRight = sx2 - (px - hw);
                    bool32 gravFlipped = (p->moveState & MOVESTATE_GRAVITY_SWITCHED) != 0;

                    if (sb->oneWay) {
                        /* One-way jump-through platform (e.g., Boss 5 climbing plats, Boss 6 outer plats):
                         * land on top surface only (or underside in inverted gravity); never push downward/sideways. */
                        if (!gravFlipped && p->qSpeedAirY >= 0 && penTop <= 14.0f && (py - hh) < sy1) {
                            p->qWorldY = Q((s32)floorf(sy1 - hh));
                            p->qSpeedAirY = 0;
                            p->moveState &= ~MOVESTATE_IN_AIR;
                            if (part->hasPrevPos) {
                                f32 dx = wx - part->prevX;
                                if (dx != 0.0f && fabsf(dx) < 32.0f) {
                                    p->qWorldX += (s32)(dx * 256.0f);
                                }
                            }
                        } else if (gravFlipped && p->qSpeedAirY <= 0 && penBot <= 14.0f && (py + hh) > sy2) {
                            p->qWorldY = Q((s32)ceilf(sy2 + hh));
                            p->qSpeedAirY = 0;
                            p->moveState &= ~MOVESTATE_IN_AIR;
                            if (part->hasPrevPos) {
                                f32 dx = wx - part->prevX;
                                if (dx != 0.0f && fabsf(dx) < 32.0f) {
                                    p->qWorldX += (s32)(dx * 256.0f);
                                }
                            }
                        }
                    } else if (!gravFlipped && p->qSpeedAirY >= 0 && penTop <= 14.0f && penTop <= penLeft && penTop <= penRight) {
                        p->qWorldY = Q((s32)floorf(sy1 - hh));
                        p->qSpeedAirY = 0;
                        p->moveState &= ~MOVESTATE_IN_AIR;
                        if (part->hasPrevPos) {
                            f32 dx = wx - part->prevX;
                            if (dx != 0.0f && fabsf(dx) < 32.0f) {
                                p->qWorldX += (s32)(dx * 256.0f);
                            }
                        }
                    } else if (gravFlipped && p->qSpeedAirY <= 0 && penBot <= 14.0f && penBot <= penLeft && penBot <= penRight) {
                        p->qWorldY = Q((s32)ceilf(sy2 + hh));
                        p->qSpeedAirY = 0;
                        p->moveState &= ~MOVESTATE_IN_AIR;
                        if (part->hasPrevPos) {
                            f32 dx = wx - part->prevX;
                            if (dx != 0.0f && fabsf(dx) < 32.0f) {
                                p->qWorldX += (s32)(dx * 256.0f);
                            }
                        }
                    } else if (penBot < penLeft && penBot < penRight && penBot < penTop) {
                        p->qWorldY = Q((s32)ceilf(sy2 + hh));
                        if (p->qSpeedAirY < 0) p->qSpeedAirY = 0;
                    } else if (penTop < penLeft && penTop < penRight) {
                        p->qWorldY = Q((s32)floorf(sy1 - hh));
                        if (p->qSpeedAirY > 0) p->qSpeedAirY = 0;
                    } else if (penLeft <= penRight) {
                        p->qWorldX = Q((s32)floorf(sx1 - hw));
                        if (p->qSpeedAirX > 0) p->qSpeedAirX = 0;
                        if (p->qSpeedGround > 0) p->qSpeedGround = 0;
                    } else {
                        p->qWorldX = Q((s32)ceilf(sx2 + hw));
                        if (p->qSpeedAirX < 0) p->qSpeedAirX = 0;
                        if (p->qSpeedGround < 0) p->qSpeedGround = 0;
                    }
                }
            }
        }
    }

    /* Pass 3: Attack boxes across all visible parts (skip players who just hit boss; break on hurt) */
    if (!b->defeated && !b->destroying) {
        for (int pi = 0; pi < numP; pi++) {
            Player *p = &gPlayers[pi];
            if (playerHitBoss[pi] || (p->moveState & MOVESTATE_DEAD) || p->framesInvulnerable > 0 || p->framesInvincible > 0) {
                continue;
            }
            for (int i = 0; i < BOSS_MAX_PARTS; i++) {
                BossPart *part = &b->parts[i];
                BossBox *ab;
                f32 wx, wy;
                if (!part->inUse || !part->visible || !part->boxes[BOSS_BOX_ATTACK].valid) {
                    continue;
                }
                ab = &part->boxes[BOSS_BOX_ATTACK];
                BossInt_PartWorldOrigin(b, part, &wx, &wy);
                if (BossInt_PlayerOverlapsBox(p, wx + ab->x1, wy + ab->y1, wx + ab->x2, wy + ab->y2)) {
                    if (BossInt_HurtPlayer(p)) {
                        break;
                    }
                }
            }
        }
    }

    lua_pushboolean(L, didHit);
    return 1;
}

static int L_BossSpawnProjectile(lua_State *L)
{
    LuaBoss *b = BossInt_CheckBossSelf(L, 1);
    int slot = -1;
    BossProjectile *pr;
    int animId = -1;
    int variant = 0;
    bool8 flipH = FALSE;
    bool8 flipV = FALSE;
    f32 speed = 1.0f;
    char err[128];

    ModLua_DenyInAudioScope(L, "boss:spawn_projectile");
    luaL_checktype(L, 2, LUA_TTABLE);

    for (int i = 0; i < BOSS_MAX_PROJS; i++) {
        if (!b->projs[i].inUse) {
            slot = i;
            break;
        }
    }
    if (slot < 0) {
        lua_pushboolean(L, 0);
        return 1;
    }

    pr = &b->projs[slot];
    memset(pr, 0, sizeof(*pr));
    pr->inUse = TRUE;
    pr->damagesPlayer = TRUE;
    pr->radius = 8;
    pr->life = 240;
    pr->spriteIdx = -1;

    lua_getfield(L, 2, "screen_relative");
    pr->screenRelative = lua_toboolean(L, -1) ? TRUE : FALSE;
    lua_pop(L, 1);

    lua_getfield(L, 2, "x");
    pr->x = lua_isnumber(L, -1) ? (f32)lua_tonumber(L, -1) : (pr->screenRelative ? b->screenX : b->worldX);
    lua_pop(L, 1);

    lua_getfield(L, 2, "y");
    pr->y = lua_isnumber(L, -1) ? (f32)lua_tonumber(L, -1) : (pr->screenRelative ? b->screenY : b->worldY);
    lua_pop(L, 1);

    lua_getfield(L, 2, "vx");
    if (lua_isnumber(L, -1)) pr->vx = (f32)lua_tonumber(L, -1);
    lua_pop(L, 1);

    lua_getfield(L, 2, "vy");
    if (lua_isnumber(L, -1)) pr->vy = (f32)lua_tonumber(L, -1);
    lua_pop(L, 1);

    lua_getfield(L, 2, "gravity");
    if (lua_isnumber(L, -1)) pr->gravity = (f32)lua_tonumber(L, -1);
    lua_pop(L, 1);

    lua_getfield(L, 2, "radius");
    if (lua_isinteger(L, -1)) pr->radius = (s16)lua_tointeger(L, -1);
    lua_pop(L, 1);

    lua_getfield(L, 2, "life");
    if (lua_isinteger(L, -1)) pr->life = (s32)lua_tointeger(L, -1);
    lua_pop(L, 1);

    lua_getfield(L, 2, "damage");
    if (!lua_isnil(L, -1)) pr->damagesPlayer = lua_toboolean(L, -1) ? TRUE : FALSE;
    lua_pop(L, 1);

    lua_getfield(L, 2, "anim");
    animId = BossInt_ResolveAnimArg(L, -1);
    lua_pop(L, 1);

    lua_getfield(L, 2, "variant");
    if (lua_isinteger(L, -1)) {
        lua_Integer v = lua_tointeger(L, -1);
        variant = (v < 0) ? 0 : (v > 255) ? 255 : (int)v;
    }
    lua_pop(L, 1);

    lua_getfield(L, 2, "flip_h");
    if (!lua_isnil(L, -1)) flipH = lua_toboolean(L, -1) ? TRUE : FALSE;
    lua_pop(L, 1);

    lua_getfield(L, 2, "flip_v");
    if (!lua_isnil(L, -1)) flipV = lua_toboolean(L, -1) ? TRUE : FALSE;
    lua_pop(L, 1);

    lua_getfield(L, 2, "speed");
    if (lua_isnumber(L, -1)) {
        speed = (f32)lua_tonumber(L, -1);
        if (speed < 0.0f) speed = 0.0f;
        if (speed > 15.0f) speed = 15.0f;
    }
    lua_pop(L, 1);

    if (animId >= 0) {
        pr->spriteIdx = ModSprite_SpawnInstance(animId, b->modIdx, &pr->spriteGen, err, sizeof(err));
        if (pr->spriteIdx >= 0) {
            ModSpriteInstanceState st;
            if (ModSprite_GetInstanceState(pr->spriteIdx, pr->spriteGen, &st)) {
                int vc = ModSprite_VariantCount(animId);
                u8 clampedVar = (vc > 0 && variant >= vc) ? (u8)(vc - 1) : (u8)variant;
                st.worldSpace = TRUE;
                st.x = pr->screenRelative ? ((f32)gCamera.x + pr->x) : pr->x;
                st.y = pr->screenRelative ? ((f32)gCamera.y + pr->y) : pr->y;
                st.visible = TRUE;
                st.variant = clampedVar;
                st.flipH = flipH;
                st.flipV = flipV;
                st.speed = speed;
                (void)ModSprite_SetInstanceState(pr->spriteIdx, pr->spriteGen, &st, err, sizeof(err));
            }
        }
    }

    lua_pushboolean(L, 1);
    return 1;
}

void BossInt_SpawnRingGroup(LuaBoss *b)
{
    f32 startX = (f32)gCamera.x + (f32)gDisplayWidth + b->ringFeed.aheadX;
    char err[128];

    for (int k = 0; k < b->ringFeed.count; k++) {
        int slot = -1;
        for (int i = 0; i < BOSS_MAX_RINGS; i++) {
            if (!b->rings[i].inUse) {
                slot = i;
                break;
            }
        }
        if (slot < 0) {
            break;
        }
        {
            BossRing *r = &b->rings[slot];
            f32 rx = startX + (f32)k * b->ringFeed.spacing;
            f32 ry = b->ringFeed.baseY;
            if (b->ringFeed.pattern == 1) {
                /* arc */
                f32 t = (b->ringFeed.count > 1) ? ((f32)k / (f32)(b->ringFeed.count - 1) - 0.5f) * 2.0f : 0.0f;
                ry -= (1.0f - t * t) * 28.0f;
            } else if (b->ringFeed.pattern == 2) {
                /* wave */
                ry += sinf((f32)k * 1.1f) * 20.0f;
            }
            memset(r, 0, sizeof(*r));
            r->inUse = TRUE;
            r->x = rx;
            r->y = ry;
            r->spriteIdx = -1;
            if (b->ringFeed.animId >= 0) {
                r->spriteIdx = ModSprite_SpawnInstance(b->ringFeed.animId, b->modIdx, &r->spriteGen, err, sizeof(err));
                if (r->spriteIdx >= 0) {
                    ModSpriteInstanceState st;
                    if (ModSprite_GetInstanceState(r->spriteIdx, r->spriteGen, &st)) {
                        st.worldSpace = TRUE;
                        st.x = r->x;
                        st.y = r->y;
                        st.visible = TRUE;
                        ModSprite_SetInstanceState(r->spriteIdx, r->spriteGen, &st, err, sizeof(err));
                    }
                }
            }
        }
    }
}

static int L_BossSpawnRings(lua_State *L)
{
    LuaBoss *b = BossInt_CheckBossSelf(L, 1);
    ModLua_DenyInAudioScope(L, "boss:spawn_rings");
    luaL_checktype(L, 2, LUA_TTABLE);

    b->ringFeed.enabled = TRUE;
    b->ringFeed.every = 90;
    b->ringFeed.count = 5;
    b->ringFeed.spacing = 24.0f;
    b->ringFeed.baseY = b->worldY;
    b->ringFeed.aheadX = 32.0f;
    b->ringFeed.pattern = 0;
    b->ringFeed.animId = SpriteStore_FindAnim("ring");

    lua_getfield(L, 2, "every");
    if (lua_isinteger(L, -1)) b->ringFeed.every = (s32)lua_tointeger(L, -1);
    lua_pop(L, 1);

    lua_getfield(L, 2, "count");
    if (lua_isinteger(L, -1)) b->ringFeed.count = (s32)lua_tointeger(L, -1);
    lua_pop(L, 1);

    lua_getfield(L, 2, "spacing");
    if (lua_isnumber(L, -1)) b->ringFeed.spacing = (f32)lua_tonumber(L, -1);
    lua_pop(L, 1);

    lua_getfield(L, 2, "y");
    if (lua_isnumber(L, -1)) b->ringFeed.baseY = (f32)lua_tonumber(L, -1);
    lua_pop(L, 1);

    lua_getfield(L, 2, "ahead");
    if (lua_isnumber(L, -1)) b->ringFeed.aheadX = (f32)lua_tonumber(L, -1);
    lua_pop(L, 1);

    lua_getfield(L, 2, "pattern");
    if (lua_type(L, -1) == LUA_TSTRING) {
        const char *pat = lua_tostring(L, -1);
        if (strcmp(pat, "arc") == 0) b->ringFeed.pattern = 1;
        else if (strcmp(pat, "wave") == 0) b->ringFeed.pattern = 2;
        else b->ringFeed.pattern = 0;
    }
    lua_pop(L, 1);

    lua_getfield(L, 2, "anim");
    if (!lua_isnil(L, -1)) {
        b->ringFeed.animId = BossInt_ResolveAnimArg(L, -1);
    }
    lua_pop(L, 1);

    if (b->ringFeed.every <= 0) {
        /* Immediate one-shot spawn */
        b->ringFeed.enabled = FALSE;
        BossInt_SpawnRingGroup(b);
    } else {
        b->ringFeed.timer = b->ringFeed.every;
    }
    return 0;
}

static int L_BossSetAutorun(lua_State *L)
{
    LuaBoss *b = BossInt_CheckBossSelf(L, 1);
    ModLua_DenyInAudioScope(L, "boss:set_autorun");
    if (lua_isboolean(L, 2) && !lua_toboolean(L, 2)) {
        b->autorun.enabled = FALSE;
        return 0;
    }
    luaL_checktype(L, 2, LUA_TTABLE);
    b->autorun.enabled = TRUE;
    b->autorun.minScreenX = 24.0f;
    b->autorun.maxScreenX = (f32)(gDisplayWidth > 48 ? gDisplayWidth - 48 : 192);
    b->autorun.fallBehindX = -16.0f;
    b->autorun.fly = FALSE;

    lua_getfield(L, 2, "min_screen_x");
    if (lua_isnumber(L, -1)) b->autorun.minScreenX = (f32)lua_tonumber(L, -1);
    lua_pop(L, 1);

    lua_getfield(L, 2, "max_screen_x");
    if (lua_isnumber(L, -1)) b->autorun.maxScreenX = (f32)lua_tonumber(L, -1);
    lua_pop(L, 1);

    lua_getfield(L, 2, "fall_behind_x");
    if (lua_isnumber(L, -1)) b->autorun.fallBehindX = (f32)lua_tonumber(L, -1);
    lua_pop(L, 1);

    lua_getfield(L, 2, "fly");
    if (!lua_isnil(L, -1)) b->autorun.fly = lua_toboolean(L, -1) ? TRUE : FALSE;
    lua_pop(L, 1);

    lua_getfield(L, 2, "scroll_speed");
    if (lua_isnumber(L, -1)) {
        b->scrollSpeed = (f32)lua_tonumber(L, -1);
        b->scrollActive = (b->scrollSpeed != 0.0f);
    }
    lua_pop(L, 1);
    return 0;
}

static int L_BossNotifyFallBehind(lua_State *L)
{
    LuaBoss *b = BossInt_CheckBossSelf(L, 1);
    ModLua_DenyInAudioScope(L, "boss:notify_fall_behind");
    if (!lua_isnoneornil(L, 2)) {
        lua_pushvalue(L, 2);
    } else {
        ModLuaApi_PushPlayer(L, &gPlayers[gStageData.playerIndex]);
    }
    BossInt_CallHook(L, b, "on_fall_behind", 1);
    return 0;
}

static int L_BossDestroy(lua_State *L)
{
    LuaBoss *b = BossInt_CheckBossSelf(L, 1);
    ModLua_DenyInAudioScope(L, "boss:destroy");
    if (b->phaseOut != NULL) {
        /* Stay alive as an inert task until Task_803E7DC / TriggerBossOrGoal destroys trig->bossTask,
         * preventing dangling bossTask double-destroy of a recycled task slot (P0 #6). */
        BossInt_CleanupResources(b);
        b->awaitingTriggerDestroy = TRUE;
        *b->phaseOut = 0;
        return 0;
    }
    if (b->task != NULL) {
        TaskDestroy(b->task);
    }
    return 0;
}

static int L_BossHideAllParts(lua_State *L)
{
    LuaBoss *b = BossInt_CheckBossSelf(L, 1);
    ModLua_DenyInAudioScope(L, "boss:hide_all_parts");
    for (int i = 0; i < BOSS_MAX_PARTS; i++) {
        BossPart *part = &b->parts[i];
        if (!part->inUse) {
            continue;
        }
        part->visible = FALSE;
        for (int k = 0; k < BOSS_BOX_SLOTS; k++) {
            part->boxes[k].valid = FALSE;
        }
        BossInt_PartSyncSprite(b, part);
    }
    return 0;
}

static int L_BossClearProjectiles(lua_State *L)
{
    LuaBoss *b = BossInt_CheckBossSelf(L, 1);
    ModLua_DenyInAudioScope(L, "boss:clear_projectiles");
    BossInt_DestroyAllProjs(b);
    return 0;
}

static int L_BossCheckAttackOverlap(lua_State *L)
{
    f32 x1, y1, x2, y2;
    int numP = BossInt_ActivePlayerCount();
    BossInt_CheckBossSelf(L, 1);
    x1 = (f32)luaL_checknumber(L, 2);
    y1 = (f32)luaL_checknumber(L, 3);
    x2 = (f32)luaL_checknumber(L, 4);
    y2 = (f32)luaL_checknumber(L, 5);

    for (int pi = 0; pi < numP; pi++) {
        Player *p = &gPlayers[pi];
        if (BossInt_IsPlayerAttacking(p) && BossInt_PlayerAttackOverlapsBox(p, x1, y1, x2, y2)) {
            ModLuaApi_PushPlayer(L, p);
            lua_pushboolean(L, 0);
            return 2;
        }
    }
    {
        f32 cx = (x1 + x2) * 0.5f;
        f32 cy = (y1 + y2) * 0.5f;
        s16 hx = (s16)((x2 - x1) * 0.5f);
        s16 hy = (s16)((y2 - y1) * 0.5f);
        if (BossInt_CheeseOverlapsBox(cx, cy, (s16)(-hx), (s16)(-hy), hx, hy)) {
            ModLuaApi_PushPlayer(L, &gPlayers[gStageData.playerIndex]);
            lua_pushboolean(L, 1);
            return 2;
        }
    }
    lua_pushnil(L);
    lua_pushboolean(L, 0);
    return 2;
}

static int L_BossHurtPlayer(lua_State *L)
{
    Player *p;
    BossInt_CheckBossSelf(L, 1);
    ModLua_DenyInAudioScope(L, "boss:hurt_player");
    p = ModLuaApi_CheckPlayer(L, 2);
    lua_pushboolean(L, BossInt_HurtPlayer(p) ? 1 : 0);
    return 1;
}

static int L_BossTriggerFinalEnding(lua_State *L)
{
    LuaBoss *b = BossInt_CheckBossSelf(L, 1);
    ModLua_DenyInAudioScope(L, "boss:trigger_final_ending");
    b->bg0Active = FALSE;
    BossFinal_TriggerEnding();
    return 0;
}

static int L_BossTriggerExtraEnding(lua_State *L)
{
    LuaBoss *b = BossInt_CheckBossSelf(L, 1);
    ModLua_DenyInAudioScope(L, "boss:trigger_extra_ending");
    b->ownsLoopRegion = FALSE;
    ModBosses_ClearLoopRegion();
    BossExtra_TriggerEnding();
    return 0;
}

static int L_BossInitBg0HyperEggRobo(lua_State *L)
{
    LuaBoss *b = BossInt_CheckBossSelf(L, 1);
    ModLua_DenyInAudioScope(L, "boss:init_bg0_hyper_eggrobo");
    BossFinal_InitBg0();
    b->bg0Active = TRUE;
    return 0;
}

static int L_BossSetBg0Scroll(lua_State *L)
{
    LuaBoss *b = CheckBossSelfAllowDestroying(L, 1);
    s32 wx = (s32)luaL_checknumber(L, 2);
    s32 wy = (s32)luaL_checknumber(L, 3);
    bool32 visible = lua_isnoneornil(L, 4) ? TRUE : (lua_toboolean(L, 4) ? TRUE : FALSE);
    ModLua_DenyInAudioScope(L, "boss:set_bg0_scroll");
    BossFinal_SetBg0Scroll(wx, wy, visible);
    b->bg0Active = visible;
    return 0;
}

static int L_BossClearCameraFreeze(lua_State *L)
{
    BossInt_CheckBossSelf(L, 1);
    ModLua_DenyInAudioScope(L, "boss:clear_camera_freeze");
    gCamera.SA2_LABEL(unk50) &= ~1;
    gDispCnt &= ~(DISPCNT_WIN0_ON | DISPCNT_WIN1_ON | DISPCNT_BG0_ON);
    return 0;
}

static int L_BossKillNonaggressionPlayers(lua_State *L)
{
    BossInt_CheckBossSelf(L, 1);
    ModLua_DenyInAudioScope(L, "boss:kill_nonaggression_players");
    BossExtra_KillZeroRings();
    return 0;
}

static int L_BossCheckExtraEggmanHit(lua_State *L)
{
    LuaBoss *b = BossInt_CheckBossSelf(L, 1);
    const char *partName = luaL_optstring(L, 2, "core");
    f32 wx = b->worldX;
    f32 wy = b->worldY;
    for (int i = 0; i < BOSS_MAX_PARTS; i++) {
        if (b->parts[i].inUse && strcmp(b->parts[i].name, partName) == 0) {
            BossInt_PartWorldOrigin(b, &b->parts[i], &wx, &wy);
            break;
        }
    }
    lua_pushboolean(L, BossExtra_CheckEggmanShellHit(wx, wy, -22, -22, 22, 22) ? 1 : 0);
    return 1;
}

static int L_BossRegisterHomingTarget(lua_State *L)
{
    BossInt_CheckBossSelf(L, 1);
    ModLua_DenyInAudioScope(L, "boss:register_homing_target");
    s32 qx = (s32)lround((double)luaL_checknumber(L, 2) * 256.0);
    s32 qy = (s32)lround((double)luaL_checknumber(L, 3) * 256.0);
    sub_8004D68(qx, qy);
    return 0;
}

void BossInt_RegisterBossMetatable(lua_State *L)
{
    static const luaL_Reg kBossMethods[] = {
        { "lock_arena",               L_BossLockArena },
        { "unlock_arena",             L_BossUnlockArena },
        { "set_vertical_loop",        L_BossSetVerticalLoop },
        { "set_vertical_cam_span",    L_BossSetVerticalCamSpan },
        { "set_scroll",               L_BossSetScroll },
        { "set_screen_pos",           L_BossSetScreenPos },
        { "set_world_pos",            L_BossSetWorldPos },
        { "add_part",                 L_BossAddPart },
        { "get_part",                 L_BossGetPart },
        { "remove_part",              L_BossRemovePart },
        { "hide_all_parts",           L_BossHideAllParts },
        { "clear_projectiles",        L_BossClearProjectiles },
        { "check_player_hits",        L_BossCheckPlayerHits },
        { "check_attack_overlap",     L_BossCheckAttackOverlap },
        { "hurt_player",              L_BossHurtPlayer },
        { "damage",                   L_BossDamage },
        { "defeat",                   L_BossDefeat },
        { "set_phase",                L_BossSetPhase },
        { "set_trigger_phase",        L_BossSetTriggerPhase },
        { "set_music",                L_BossSetMusic },
        { "play_sound",               L_BossPlaySound },
        { "stop_sound",               L_BossStopSound },
        { "screen_shake",             L_BossScreenShake },
        { "spawn_projectile",         L_BossSpawnProjectile },
        { "spawn_rings",              L_BossSpawnRings },
        { "set_autorun",              L_BossSetAutorun },
        { "notify_fall_behind",       L_BossNotifyFallBehind },
        { "trigger_final_ending",     L_BossTriggerFinalEnding },
        { "trigger_extra_ending",     L_BossTriggerExtraEnding },
        { "init_bg0_hyper_eggrobo",   L_BossInitBg0HyperEggRobo },
        { "set_bg0_scroll",           L_BossSetBg0Scroll },
        { "clear_camera_freeze",      L_BossClearCameraFreeze },
        { "kill_nonaggression_players", L_BossKillNonaggressionPlayers },
        { "check_extra_eggman_hit",   L_BossCheckExtraEggmanHit },
        { "register_homing_target",   L_BossRegisterHomingTarget },
        { "destroy",                  L_BossDestroy },
        { NULL, NULL },
    };

    luaL_newmetatable(L, "sa3.boss_self");
    luaL_newlib(L, kBossMethods);
    lua_setfield(L, -2, "__index");
    lua_pop(L, 1);
}
