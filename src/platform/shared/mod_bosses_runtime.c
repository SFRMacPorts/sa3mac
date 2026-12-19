#include "mod_bosses_internal.h"
#include <stdlib.h>

/*
 * Lua Bosses — Task_LuaBoss lifecycle, endless loop region (Step 4B-3e),
 * MP sync & inspection C API.
 */

/* Endless looping track region (Step 4B-3e) */
static bool8 sLoopActive = FALSE;
static s32 sLoopX0 = 0;
static s32 sLoopX1 = 0;
static u32 sLoopWrapCount = 0;
static u32 sLoopLastTickFrame = 0xFFFFFFFFU;
static struct TaskNode *sLoopTask = NULL;

/* ============================== Task_LuaBoss lifecycle ============================== */

u8 BossInt_GetTriggerPhase(const LuaBoss *b)
{
    if (b == NULL) {
        return 2;
    }
    return (b->phaseOut != NULL) ? *b->phaseOut : b->triggerPhase;
}

LuaBoss *BossInt_FindActiveHandle(lua_State *L, int idx)
{
    BossHandleUD *ud;
    idx = lua_absindex(L, idx);
    if (!lua_istable(L, idx)) {
        return NULL;
    }
    lua_getfield(L, idx, "_handle");
    ud = (BossHandleUD *)luaL_testudata(L, -1, BOSS_HANDLE_MT);
    lua_pop(L, 1);
    if (ud == NULL || !BossInt_IsBossInActiveList(ud->boss, ud->gen, FALSE)) {
        return NULL;
    }
    return ud->boss;
}

bool32 BossInt_SetTriggerPhase(lua_State *L, LuaBoss *b, u8 phase)
{
    if (b == NULL || b->destroying) {
        return FALSE;
    }
    if (b->phaseOut != NULL) {
        *b->phaseOut = phase;
    }
    b->triggerPhase = phase;
    if (L != NULL) {
        BossInt_SyncToLua(L, b);
    }
    if (phase == 3 && b->task != NULL && !b->destroying) {
        BossInt_CleanupResources(b);
        if (gRunningTask == b->task) {
            b->destroyPending = TRUE;
        } else {
            Tasks_Kill(b->task);
        }
    }
    return TRUE;
}

void BossInt_SyncToLua(lua_State *L, LuaBoss *b)
{
    if (L == NULL || b->selfRef == LUA_NOREF) {
        return;
    }
    lua_rawgeti(L, LUA_REGISTRYINDEX, b->selfRef);
    if (!lua_istable(L, -1)) {
        lua_pop(L, 1);
        return;
    }
    lua_pushnumber(L, b->worldX);
    lua_setfield(L, -2, "x");
    lua_pushnumber(L, b->worldY);
    lua_setfield(L, -2, "y");
    lua_pushnumber(L, b->screenX);
    lua_setfield(L, -2, "screen_x");
    lua_pushnumber(L, b->screenY);
    lua_setfield(L, -2, "screen_y");
    if (b->hasHp) {
        lua_pushinteger(L, b->hp);
        lua_setfield(L, -2, "hp");
        lua_pushinteger(L, b->maxHp);
        lua_setfield(L, -2, "max_hp");
    } else {
        lua_pushnil(L);
        lua_setfield(L, -2, "hp");
    }
    lua_pushinteger(L, b->invulnFrames);
    lua_setfield(L, -2, "invuln_frames");
    lua_pushinteger(L, b->phase);
    lua_setfield(L, -2, "phase");
    lua_pushboolean(L, b->defeated);
    lua_setfield(L, -2, "defeated");
    lua_pushnumber(L, b->scrollSpeed);
    lua_setfield(L, -2, "scroll_speed");
    lua_pushinteger(L, (lua_Integer)sLoopWrapCount);
    lua_setfield(L, -2, "wrap_count");
    lua_pushinteger(L, (lua_Integer)BossInt_GetTriggerPhase(b));
    lua_setfield(L, -2, "trigger_phase");
    lua_pop(L, 1);
}

void BossInt_SyncFromLua(lua_State *L, LuaBoss *b)
{
    if (L == NULL || b->selfRef == LUA_NOREF) {
        return;
    }
    lua_rawgeti(L, LUA_REGISTRYINDEX, b->selfRef);
    if (!lua_istable(L, -1)) {
        lua_pop(L, 1);
        return;
    }
    lua_getfield(L, -1, "x");
    if (lua_isnumber(L, -1)) b->worldX = (f32)lua_tonumber(L, -1);
    lua_pop(L, 1);
    lua_getfield(L, -1, "y");
    if (lua_isnumber(L, -1)) b->worldY = (f32)lua_tonumber(L, -1);
    lua_pop(L, 1);
    if (b->hasHp) {
        lua_getfield(L, -1, "hp");
        if (lua_isinteger(L, -1)) {
            s32 nhp = (s32)lua_tointeger(L, -1);
            b->hp = (nhp < 0) ? 0 : nhp;
        }
        lua_pop(L, 1);
        lua_getfield(L, -1, "max_hp");
        if (lua_isinteger(L, -1)) {
            s32 nm = (s32)lua_tointeger(L, -1);
            if (nm >= 1) b->maxHp = nm;
        }
        lua_pop(L, 1);
    }
    lua_getfield(L, -1, "invuln_frames");
    if (lua_isinteger(L, -1)) b->invulnFrames = (s32)lua_tointeger(L, -1);
    lua_pop(L, 1);
    lua_getfield(L, -1, "phase");
    if (lua_isinteger(L, -1)) {
        b->phase = (s32)lua_tointeger(L, -1);
    }
    lua_pop(L, 1);
    lua_pop(L, 1);
}

/* Expects `extraArgs` already pushed on stack; consumes them and calls def[hookName](self, ...). */
bool32 BossInt_CallHook(lua_State *L, LuaBoss *b, const char *hookName, int extraArgs)
{
    char what[128];
    if (L == NULL || b->defRef == LUA_NOREF || b->selfRef == LUA_NOREF) {
        if (extraArgs > 0) lua_pop(L, extraArgs);
        return FALSE;
    }
    lua_rawgeti(L, LUA_REGISTRYINDEX, b->defRef);
    if (!lua_istable(L, -1)) {
        lua_pop(L, 1 + extraArgs);
        return FALSE;
    }
    lua_getfield(L, -1, hookName);
    lua_remove(L, -2);
    if (lua_type(L, -1) != LUA_TFUNCTION) {
        lua_pop(L, 1 + extraArgs);
        return FALSE;
    }
    /* Move function below extraArgs, then push self right after function */
    if (extraArgs > 0) {
        lua_insert(L, -(extraArgs + 1));
    }
    lua_rawgeti(L, LUA_REGISTRYINDEX, b->selfRef);
    if (extraArgs > 0) {
        lua_insert(L, -(extraArgs + 1));
    }
    snprintf(what, sizeof(what), "boss '%s'.%s", b->id, hookName);
    return ModLua_PCall(b->modIdx, 1 + extraArgs, 0, what);
}

void BossInt_UpdatePartSprites(LuaBoss *b)
{
    for (int i = 0; i < b->partCount; i++) {
        if (b->parts[i] != NULL && b->parts[i]->inUse) {
            BossInt_PartSyncSprite(b, b->parts[i]);
        }
    }
}

void BossInt_DestroyAllParts(LuaBoss *b)
{
    for (int i = 0; i < b->partCount; i++) {
        BossPart *part = b->parts[i];
        if (part != NULL) {
            if (part->inUse) {
                BossInt_DetachPartSolid(part);
                if (part->spriteIdx >= 0 && ModSprite_IsInstanceValid(part->spriteIdx, part->spriteGen)) {
                    ModSprite_DestroyInstance(part->spriteIdx, part->spriteGen);
                }
                part->inUse = FALSE;
                part->spriteIdx = -1;
            }
            free(part);
            b->parts[i] = NULL;
        }
    }
    free(b->parts);
    b->parts = NULL;
    b->partCount = 0;
    b->partCap = 0;
}

void BossInt_DestroyAllProjs(LuaBoss *b)
{
    for (int i = 0; i < b->projCount; i++) {
        if (b->projs[i].inUse) {
            if (b->projs[i].spriteIdx >= 0 && ModSprite_IsInstanceValid(b->projs[i].spriteIdx, b->projs[i].spriteGen)) {
                ModSprite_DestroyInstance(b->projs[i].spriteIdx, b->projs[i].spriteGen);
            }
            b->projs[i].inUse = FALSE;
            b->projs[i].spriteIdx = -1;
        }
    }
}

void BossInt_DestroyAllRings(LuaBoss *b)
{
    for (int i = 0; i < b->ringCount; i++) {
        if (b->rings[i].inUse) {
            if (b->rings[i].spriteIdx >= 0 && ModSprite_IsInstanceValid(b->rings[i].spriteIdx, b->rings[i].spriteGen)) {
                ModSprite_DestroyInstance(b->rings[i].spriteIdx, b->rings[i].spriteGen);
            }
            b->rings[i].inUse = FALSE;
            b->rings[i].spriteIdx = -1;
        }
    }
}

static void Boss_TickProjectiles(LuaBoss *b)
{
    int numP = BossInt_ActivePlayerCount();
    char err[128];

    for (int i = 0; i < b->projCount; i++) {
        BossProjectile *pr = &b->projs[i];
        f32 wx, wy;
        if (!pr->inUse) {
            continue;
        }
        pr->vy += pr->gravity;
        pr->x += pr->vx;
        pr->y += pr->vy;
        pr->life--;
        if (pr->life <= 0) {
            if (pr->spriteIdx >= 0 && ModSprite_IsInstanceValid(pr->spriteIdx, pr->spriteGen)) {
                ModSprite_DestroyInstance(pr->spriteIdx, pr->spriteGen);
            }
            pr->inUse = FALSE;
            pr->spriteIdx = -1;
            continue;
        }
        wx = pr->screenRelative ? ((f32)gCameraState.x + pr->x) : pr->x;
        wy = pr->screenRelative ? ((f32)gCameraState.y + pr->y) : pr->y;

        if (pr->spriteIdx >= 0 && ModSprite_IsInstanceValid(pr->spriteIdx, pr->spriteGen)) {
            ModSpriteInstanceState st;
            if (ModSprite_GetInstanceState(pr->spriteIdx, pr->spriteGen, &st)) {
                st.worldSpace = TRUE;
                st.x = wx;
                st.y = wy;
                st.visible = TRUE;
                ModSprite_SetInstanceState(pr->spriteIdx, pr->spriteGen, &st, err, sizeof(err));
            }
        }

        if (pr->damagesPlayer) {
            f32 x1 = wx - (f32)pr->radius;
            f32 y1 = wy - (f32)pr->radius;
            f32 x2 = wx + (f32)pr->radius;
            f32 y2 = wy + (f32)pr->radius;
            for (int pi = 0; pi < numP; pi++) {
                PlayerActor *p = &gPlayers[pi];
                if (p->hurtGraceFrames == 0 && p->starPowerFrames == 0
                    && BossInt_PlayerOverlapsBox(p, x1, y1, x2, y2)) {
                    (void)BossInt_HurtPlayer(p);
                }
            }
        }
    }
}

static void Boss_TickRings(LuaBoss *b)
{
    int numP = BossInt_ActivePlayerCount();
    char err[128];

    if (b->ringFeed.enabled && b->ringFeed.every > 0) {
        b->ringFeed.timer--;
        if (b->ringFeed.timer <= 0) {
            b->ringFeed.timer = b->ringFeed.every;
            BossInt_SpawnRingGroup(b);
        }
    }

    for (int i = 0; i < b->ringCount; i++) {
        BossRing *r = &b->rings[i];
        if (!r->inUse) {
            continue;
        }
        /* Cull rings scrolled well behind camera */
        if (r->x < (f32)gCameraState.x - 128.0f) {
            if (r->spriteIdx >= 0 && ModSprite_IsInstanceValid(r->spriteIdx, r->spriteGen)) {
                ModSprite_DestroyInstance(r->spriteIdx, r->spriteGen);
            }
            r->inUse = FALSE;
            r->spriteIdx = -1;
            continue;
        }
        if (r->spriteIdx >= 0 && ModSprite_IsInstanceValid(r->spriteIdx, r->spriteGen)) {
            ModSpriteInstanceState st;
            if (ModSprite_GetInstanceState(r->spriteIdx, r->spriteGen, &st)) {
                st.worldSpace = TRUE;
                st.x = r->x;
                st.y = r->y;
                st.visible = TRUE;
                ModSprite_SetInstanceState(r->spriteIdx, r->spriteGen, &st, err, sizeof(err));
            }
        }
        for (int pi = 0; pi < numP; pi++) {
            PlayerActor *p = &gPlayers[pi];
            if (BossInt_PlayerOverlapsBox(p, r->x - 8.0f, r->y - 8.0f, r->x + 8.0f, r->y + 8.0f)) {
                s16 gain = ModEvent_RingGain(1);
                if (gain > 0) {
                    u16 oldRings = gStageData.ringCount;
                    u16 nextRings = (u16)(oldRings + (u16)gain);
                    if (nextRings > 999) {
                        nextRings = 999;
                    }
                    gStageData.ringCount = nextRings;
                    if (!LEVEL_IS_EXTRA(gStageData.mapId) && ACTIVE_PLAY_MODE == PLAY_MODE_SOLO
                        && (nextRings / 100) != (oldRings / 100)) {
                        if (gStageData.lives < 99) {
                            gStageData.lives++;
                        }
                        gMusManagerRequests.oneUpJingleRequest = 0x10;
                    }
                }
                Rings_PlayPickupSound();
                if (r->spriteIdx >= 0 && ModSprite_IsInstanceValid(r->spriteIdx, r->spriteGen)) {
                    ModSprite_DestroyInstance(r->spriteIdx, r->spriteGen);
                }
                r->inUse = FALSE;
                r->spriteIdx = -1;
                break;
            }
        }
    }
}

void BossInt_TaskLuaBoss(void)
{
    struct TaskNode *selfTask = gRunningTask;
    LuaBoss *b = (LuaBoss *)TASK_PAYLOAD(selfTask);
    lua_State *L = ModLua_State();
    u32 gen;

    if (b == NULL) {
        return;
    }
    if (b->destroyPending) {
        Tasks_Kill(selfTask);
        return;
    }
    if (b->destroying) {
        return;
    }
    gen = b->gen;

    /* BossGoalTrigger signals phase 3 when the player left the trigger before the fight began */
    if (BossInt_GetTriggerPhase(b) == 3) {
        Tasks_Kill(gRunningTask);
        return;
    }

    if (b->invulnFrames > 0) {
        b->invulnFrames--;
    }
    b->vLoopWrappedThisFrame = FALSE;

    /* Snapshot part world positions before Lua on_update so moving solid platforms carry players */
    for (int i = 0; i < b->partCount; i++) {
        if (b->parts[i] != NULL && b->parts[i]->inUse) {
            BossInt_PartWorldOrigin(b, b->parts[i], &b->parts[i]->prevX, &b->parts[i]->prevY);
            b->parts[i]->hasPrevPos = TRUE;
        }
    }

    /* Scroll-locked camera (autorunner) */
    if (b->scrollActive) {
        if (b->scrollAccel != 0.0f) {
            b->scrollSpeed += b->scrollAccel;
            if (b->scrollAccel > 0.0f && b->scrollSpeed > b->scrollMaxSpeed) {
                b->scrollSpeed = b->scrollMaxSpeed;
            } else if (b->scrollAccel < 0.0f && b->scrollSpeed < b->scrollMaxSpeed) {
                b->scrollSpeed = b->scrollMaxSpeed;
            }
        }
        b->scrollAccum += b->scrollSpeed;
        {
            s32 step = (s32)floorf(b->scrollAccum);
            if (step != 0) {
                b->scrollAccum -= (f32)step;
                gCameraState.x += step;
                gCameraState.dx = step;
                if (gCameraState.maxX < gCameraState.x + (s32)gDisplayWidth + 64) {
                    gCameraState.maxX = gCameraState.x + (s32)gDisplayWidth + 64;
                }
                if (gCameraState.limitLeft > gCameraState.x) {
                    gCameraState.limitLeft = gCameraState.x;
                }
            }
        }
    } else if (b->arenaLocked && BossInt_GetTriggerPhase(b) == 2) {
        s32 effMinX = b->arenaMinX;
        s32 effMaxX = b->arenaMaxX;
        s32 effMinY = b->arenaMinY;
        s32 effMaxY = b->arenaMaxY;
        BossInt_ClampArenaBounds(&effMinX, &effMaxX, &effMinY, &effMaxY, b->arenaHasY);
        gCameraState.limitLeft = effMinX;
        gCameraState.maxX = effMaxX;
        if (b->arenaHasY && !b->vLoopActive) {
            gCameraState.limitTop = effMinY;
            gCameraState.limitBottom = effMaxY;
        }
    }

    /* Endless track loop wrap check (Step 4B-3e) */
    ModBosses_TickLoopRegion();
    sLoopLastTickFrame = gFrameCounter;

    /* Screen-relative placement keeps boss locked to screen frame */
    if (b->screenRelative) {
        b->worldX = (f32)gCameraState.x + b->screenX;
        b->worldY = (f32)gCameraState.y + b->screenY;
    }

    if (L != NULL) {
        BossInt_SyncToLua(L, b);
        if (!b->introDone) {
            b->introDone = TRUE;
            BossInt_CallHook(L, b, "on_intro", 0);
        }
        if (BossInt_IsBossInActiveList(b, gen, FALSE)) {
            BossInt_CallHook(L, b, "on_update", 0);
        }
        if (BossInt_IsBossInActiveList(b, gen, FALSE)) {
            BossInt_SyncFromLua(L, b);
        }
    }

    if (!BossInt_IsBossInActiveList(b, gen, FALSE)) {
        if (gRunningTask == selfTask && TASK_PAYLOAD(selfTask) == (void *)b && b->destroyPending) {
            Tasks_Kill(selfTask);
        }
        return;
    }

    if (!b->destroying) {
        if (b->vLoopActive && b->vLoopDelta > 0) {
            if (b->worldY <= (f32)b->vLoopMinY) {
                s32 dy = b->vLoopDelta;
                s32 qDy = Q(dy);
                int numP = BossInt_ActivePlayerCount();
                b->vLoopWrappedThisFrame = TRUE;
                b->worldY += (f32)dy;
                gCameraState.y += dy;
                for (int pi = 0; pi < numP; pi++) {
                    gPlayers[pi].qWorldY += qDy;
                }
                for (int i = 0; i < b->partCount; i++) {
                    if (b->parts[i] != NULL && b->parts[i]->inUse && b->parts[i]->worldPos) {
                        b->parts[i]->y += (f32)dy;
                        b->parts[i]->prevY += (f32)dy;
                    }
                }
                for (int i = 0; i < b->projCount; i++) {
                    if (b->projs[i].inUse && !b->projs[i].screenRelative) {
                        b->projs[i].y += (f32)dy;
                    }
                }
                for (int i = 0; i < b->ringCount; i++) {
                    if (b->rings[i].inUse) {
                        b->rings[i].y += (f32)dy;
                    }
                }
                if (L != NULL) {
                    BossInt_SyncToLua(L, b);
                }
            }
            if (b->vCamSpanActive) {
                s32 bossY = (s32)b->worldY;
                s32 baseSpan = (bossY > b->vCamThresholdY) ? b->vCamSpanBelow : b->vCamSpanAbove;
                s32 span = (baseSpan > (s32)gDisplayHeight + 20) ? baseSpan : ((s32)gDisplayHeight + 20);
                s32 maxLevelY = kCameraMapLimits[gStageData.mapId][1];
                s32 maxY = bossY + b->vCamMaxYOffset;
                s32 minY;
                if (maxY > maxLevelY) {
                    maxY = maxLevelY;
                }
                minY = maxY - span;
                if (minY < 0) {
                    minY = 0;
                    maxY = (maxLevelY < span) ? maxLevelY : span;
                }
                gCameraState.limitTop = minY;
                gCameraState.limitBottom = maxY;
            }
        }
        if (b->screenRelative) {
            b->worldX = (f32)gCameraState.x + b->screenX;
            b->worldY = (f32)gCameraState.y + b->screenY;
        }
        BossInt_UpdatePartSprites(b);
        Boss_TickProjectiles(b);
        Boss_TickRings(b);
    }
    if (b->destroyPending) {
        Tasks_Kill(gRunningTask);
        return;
    }
}

void BossInt_CleanupResources(LuaBoss *b)
{
    lua_State *L = ModLua_State();
    if (b == NULL || b->destroying) {
        return;
    }
    b->destroying = TRUE;
    if (L != NULL && b->selfRef != LUA_NOREF) {
        BossInt_CallHook(L, b, "on_despawn", 0);
    }
    if (b->bg0Active) {
        BossFinal_SetBg0Scroll(0, 0, FALSE);
        b->bg0Active = FALSE;
    }
    BossInt_DestroyAllParts(b);
    BossInt_DestroyAllProjs(b);
    free(b->projs);
    b->projs = NULL;
    b->projCount = 0;
    b->projCap = 0;
    BossInt_DestroyAllRings(b);
    free(b->rings);
    b->rings = NULL;
    b->ringCount = 0;
    b->ringCap = 0;
    BossInt_ActiveBossRemove(b);

    if (b->ownsLoopRegion || gModBosses_ActiveBossCount == 0) {
        b->ownsLoopRegion = FALSE;
        if (sLoopActive) {
            ModBosses_ClearLoopRegion();
        }
    }

    if (L != NULL) {
        if (b->selfRef != LUA_NOREF) {
            luaL_unref(L, LUA_REGISTRYINDEX, b->selfRef);
            b->selfRef = LUA_NOREF;
        }
        if (b->defRef != LUA_NOREF) {
            luaL_unref(L, LUA_REGISTRYINDEX, b->defRef);
            b->defRef = LUA_NOREF;
        }
    }
    if (gStageData.bossTask == b->task) {
        gStageData.bossTask = NULL;
    }
}

void BossInt_TaskDestructorLuaBoss(struct TaskNode *t)
{
    LuaBoss *b = (LuaBoss *)TASK_PAYLOAD(t);
    if (b == NULL) {
        return;
    }
    BossInt_CleanupResources(b);
    if (b->defeated && !b->awaitingTriggerDestroy) {
        b->triggerPhase = 0;
        if (b->phaseOut != NULL) {
            *b->phaseOut = 0;
        }
    }
    if (gStageData.bossTask == t) {
        gStageData.bossTask = NULL;
    }
}

/* ============================== Endless Loop Region (4B-3e) ============================== */

static void Task_ModBossesLoopRegion(void)
{
    if (!sLoopActive) {
        Tasks_Kill(gRunningTask);
        return;
    }
    if (sLoopLastTickFrame != gFrameCounter) {
        ModBosses_TickLoopRegion();
        sLoopLastTickFrame = gFrameCounter;
    }
}

static void TaskDestructor_ModBossesLoopRegion(struct TaskNode *t)
{
    if (sLoopTask == t) {
        sLoopTask = NULL;
    }
    sLoopActive = FALSE;
    sLoopX0 = 0;
    sLoopX1 = 0;
    sLoopWrapCount = 0;
    sLoopLastTickFrame = 0xFFFFFFFFU;
}

void ModBosses_SetLoopRegion(s32 loopX0, s32 loopX1)
{
    if (loopX1 <= loopX0) {
        ModBosses_ClearLoopRegion();
        return;
    }
    sLoopActive = TRUE;
    sLoopX0 = loopX0;
    sLoopX1 = loopX1;
    sLoopWrapCount = 0;
    sLoopLastTickFrame = 0xFFFFFFFFU;
    if (gInGameplayStage && sLoopTask == NULL) {
        sLoopTask = Tasks_Spawn(Task_ModBossesLoopRegion, 0, 0x2010, 0, TaskDestructor_ModBossesLoopRegion);
    }
}

void ModBosses_ClearLoopRegion(void)
{
    sLoopActive = FALSE;
    sLoopX0 = 0;
    sLoopX1 = 0;
    sLoopWrapCount = 0;
    sLoopLastTickFrame = 0xFFFFFFFFU;
    if (sLoopTask != NULL) {
        struct TaskNode *t = sLoopTask;
        sLoopTask = NULL;
        Tasks_Kill(t);
    }
}

bool32 ModBosses_GetLoopRegion(s32 *outX0, s32 *outX1, u32 *outWrapCount)
{
    if (!sLoopActive) {
        return FALSE;
    }
    if (outX0 != NULL) *outX0 = sLoopX0;
    if (outX1 != NULL) *outX1 = sLoopX1;
    if (outWrapCount != NULL) *outWrapCount = sLoopWrapCount;
    return TRUE;
}

void ModBosses_TickLoopRegion(void)
{
    s32 loopLen;
    s32 qShift;
    int numP;

    if (!sLoopActive || sLoopX1 <= sLoopX0) {
        return;
    }
    if (gCameraState.x < sLoopX1) {
        return;
    }

    loopLen = sLoopX1 - sLoopX0;
    qShift = Q(loopLen);

    /* Shift camera */
    gCameraState.x -= loopLen;
    if (gCameraState.limitLeft >= sLoopX0 + loopLen) {
        gCameraState.limitLeft -= loopLen;
    }
    if (gCameraState.maxX >= sLoopX1) {
        gCameraState.maxX -= loopLen;
    }

    /* Shift all active players atomically */
    numP = BossInt_ActivePlayerCount();
    for (int pi = 0; pi < numP; pi++) {
        gPlayers[pi].qWorldX -= qShift;
    }

    /* Shift all active Lua bosses, parts, projectiles, and rings */
    for (int bi = 0; bi < gModBosses_ActiveBossCount; bi++) {
        LuaBoss *b = gModBosses_ActiveBosses[bi];
        if (b == NULL || b->destroying) {
            continue;
        }
        if (b->screenRelative) {
            b->worldX = (f32)gCameraState.x + b->screenX;
        } else {
            b->worldX -= (f32)loopLen;
        }
        for (int i = 0; i < b->partCount; i++) {
            if (b->parts[i] != NULL && b->parts[i]->inUse && b->parts[i]->worldPos) {
                b->parts[i]->x -= (f32)loopLen;
            }
        }
        for (int i = 0; i < b->projCount; i++) {
            if (b->projs[i].inUse && !b->projs[i].screenRelative) {
                b->projs[i].x -= (f32)loopLen;
            }
        }
        for (int i = 0; i < b->ringCount; i++) {
            if (b->rings[i].inUse) {
                b->rings[i].x -= (f32)loopLen;
            }
        }
        BossInt_UpdatePartSprites(b);
    }

    sLoopWrapCount++;
}

static int L_SetLoopRegion(lua_State *L)
{
    s32 x0 = (s32)luaL_checkinteger(L, 1);
    s32 x1 = (s32)luaL_checkinteger(L, 2);
    ModLua_DenyInAudioScope(L, "set_loop_region");
    if (x1 <= x0) {
        return luaL_error(L, "set_loop_region: loop_x1 (%d) must be greater than loop_x0 (%d)", x1, x0);
    }
    ModBosses_SetLoopRegion(x0, x1);
    return 0;
}

static int L_ClearLoopRegion(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "clear_loop_region");
    ModBosses_ClearLoopRegion();
    return 0;
}

static int L_GetLoopRegion(lua_State *L)
{
    if (!sLoopActive) {
        lua_pushnil(L);
        return 1;
    }
    lua_createtable(L, 0, 4);
    lua_pushinteger(L, sLoopX0);
    lua_setfield(L, -2, "loop_x0");
    lua_pushinteger(L, sLoopX1);
    lua_setfield(L, -2, "loop_x1");
    lua_pushinteger(L, sLoopX1 - sLoopX0);
    lua_setfield(L, -2, "length");
    lua_pushinteger(L, (lua_Integer)sLoopWrapCount);
    lua_setfield(L, -2, "wrap_count");
    return 1;
}

static int L_GetAutorunState(lua_State *L)
{
    for (int i = 0; i < gModBosses_ActiveBossCount; i++) {
        LuaBoss *b = gModBosses_ActiveBosses[i];
        if (b != NULL && !b->destroying && b->autorun.enabled) {
            lua_createtable(L, 0, 10);
            lua_pushboolean(L, 1);
            lua_setfield(L, -2, "active");
            lua_pushboolean(L, b->autorun.fly);
            lua_setfield(L, -2, "fly");
            lua_pushnumber(L, b->scrollSpeed);
            lua_setfield(L, -2, "scroll_speed");
            lua_pushnumber(L, b->autorun.minScreenX);
            lua_setfield(L, -2, "min_screen_x");
            f32 maxScreenX = b->autorun.hasMaxScreenX ? b->autorun.maxScreenX : (f32)(gDisplayWidth > 48 ? gDisplayWidth - 48 : 192);
            lua_pushnumber(L, maxScreenX);
            lua_setfield(L, -2, "max_screen_x");
            lua_pushnumber(L, b->autorun.fallBehindX);
            lua_setfield(L, -2, "fall_behind_x");
            lua_pushinteger(L, gDisplayWidth);
            lua_setfield(L, -2, "screen_w");
            lua_pushinteger(L, gDisplayHeight);
            lua_setfield(L, -2, "screen_h");
            lua_pushinteger(L, (lua_Integer)sLoopWrapCount);
            lua_setfield(L, -2, "wrap_count");
            if (b->selfRef != LUA_NOREF) {
                lua_rawgeti(L, LUA_REGISTRYINDEX, b->selfRef);
                lua_setfield(L, -2, "boss");
            }
            return 1;
        }
    }
    lua_pushnil(L);
    return 1;
}

void BossInt_RegisterLoopApi(lua_State *L)
{
    static const luaL_Reg kLoopApi[] = {
        { "set_loop_region",   L_SetLoopRegion },
        { "clear_loop_region", L_ClearLoopRegion },
        { "get_loop_region",   L_GetLoopRegion },
        { "get_autorun_state", L_GetAutorunState },
        { NULL, NULL },
    };
    luaL_setfuncs(L, kLoopApi, 0);
}

bool32 ModBosses_StageGet(lua_State *L, const char *k)
{
    if (strcmp(k, "set_loop_region") == 0) {
        lua_pushcfunction(L, L_SetLoopRegion);
        return TRUE;
    }
    if (strcmp(k, "clear_loop_region") == 0) {
        lua_pushcfunction(L, L_ClearLoopRegion);
        return TRUE;
    }
    if (strcmp(k, "get_loop_region") == 0) {
        lua_pushcfunction(L, L_GetLoopRegion);
        return TRUE;
    }
    return FALSE;
}

/* ============================== Runtime Query & MP Sync C API ============================== */

bool32 ModBosses_IsLuaTask(const struct TaskNode *t)
{
    return (t != NULL && t->entryFn == BossInt_TaskLuaBoss) ? TRUE : FALSE;
}

void ModBosses_OnMpSync(u8 *data, s16 param1)
{
    LuaBoss *b;
    lua_State *L;
    u32 cmd;
    u16 val;

    (void)param1;
    if (data == NULL || !ModBosses_IsLuaTask(gStageData.bossTask)) {
        return;
    }
    b = (LuaBoss *)TASK_PAYLOAD(gStageData.bossTask);
    if (b == NULL || b->destroying) {
        return;
    }
    L = ModLua_State();
    cmd = (u32)(data[2] & 0x7F);
    val = (u16)(data[3] | ((u16)data[4] << 8));

    switch (cmd) {
        case 1:
            if (!b->defeated) {
                b->defeated = TRUE;
                if (b->hasHp) {
                    b->hp = 0;
                }
                if (L != NULL) {
                    BossInt_SyncToLua(L, b);
                    BossInt_CallHook(L, b, "on_defeat", 0);
                }
                ModEvent_BossDefeated();
            }
            break;
        case 3:
        case 4:
            if (b->hasHp && !b->defeated && b->hp != (s32)(val & 0xFF)) {
                u32 gen = b->gen;
                int evtHp;
                b->hp = (s32)(val & 0xFF);
                evtHp = (int)b->hp;
                b->invulnFrames = b->defaultInvuln;
                if (L != NULL) {
                    BossInt_SyncToLua(L, b);
                    ModLuaApi_PushPlayer(L, &gPlayers[gStageData.playerIndex]);
                    lua_pushstring(L, "mp_sync");
                    BossInt_CallHook(L, b, "on_hit", 2);
                }
                ModEvent_BossHit(evtHp);
                if (BossInt_IsBossInActiveList(b, gen, FALSE) && b->hp <= 0 && !b->defeated) {
                    b->defeated = TRUE;
                    if (L != NULL) {
                        BossInt_SyncToLua(L, b);
                        BossInt_CallHook(L, b, "on_defeat", 0);
                    }
                    ModEvent_BossDefeated();
                }
            }
            break;
        case 5:
        case 6:
            if (L != NULL && !b->defeated) {
                lua_pushinteger(L, (lua_Integer)cmd);
                lua_pushinteger(L, (lua_Integer)val);
                BossInt_CallHook(L, b, "on_mp_sync", 2);
            }
            break;
        default:
            break;
    }
}

int ModBosses_ActiveCount(void)
{
    return gModBosses_ActiveBossCount;
}

bool32 ModBosses_InspectActivePart(const char *partName, s32 *outX, s32 *outY, bool32 *outVisible)
{
    for (int i = 0; i < gModBosses_ActiveBossCount; i++) {
        LuaBoss *b = gModBosses_ActiveBosses[i];
        if (b == NULL || b->destroying) {
            continue;
        }
        for (int p = 0; p < b->partCount; p++) {
            BossPart *part = b->parts[p];
            if (part != NULL && part->inUse && strcmp(part->name, partName) == 0) {
                f32 wx, wy;
                BossInt_PartWorldOrigin(b, part, &wx, &wy);
                if (outX) *outX = (s32)wx;
                if (outY) *outY = (s32)wy;
                if (outVisible) *outVisible = part->visible ? TRUE : FALSE;
                return TRUE;
            }
        }
        return FALSE;
    }
    return FALSE;
}

bool32 ModBosses_InspectActiveHitState(const char *partName, s32 *outHp, bool32 *outDefeated, bool32 *outPartOpen)
{
    for (int i = 0; i < gModBosses_ActiveBossCount; i++) {
        LuaBoss *b = gModBosses_ActiveBosses[i];
        if (b == NULL || b->destroying) {
            continue;
        }
        if (outHp) *outHp = b->hasHp ? (s32)b->hp : -1;
        if (outDefeated) *outDefeated = b->defeated ? TRUE : FALSE;
        if (outPartOpen) {
            *outPartOpen = FALSE;
            for (int p = 0; p < b->partCount; p++) {
                BossPart *part = b->parts[p];
                if (part != NULL && part->inUse && strcmp(part->name, partName) == 0) {
                    *outPartOpen = (part->visible && part->boxes[BOSS_BOX_HURTBOX].valid) ? TRUE : FALSE;
                    break;
                }
            }
        }
        return TRUE;
    }
    return FALSE;
}

bool32 ModBosses_InspectActiveNumber(const char *field, f64 *outValue)
{
    lua_State *L = ModLua_State();
    if (L == NULL) {
        return FALSE;
    }
    for (int i = 0; i < gModBosses_ActiveBossCount; i++) {
        LuaBoss *b = gModBosses_ActiveBosses[i];
        bool32 found = FALSE;
        if (b == NULL || b->destroying || b->selfRef == LUA_NOREF) {
            continue;
        }
        lua_rawgeti(L, LUA_REGISTRYINDEX, b->selfRef);
        if (lua_istable(L, -1)) {
            lua_getfield(L, -1, field);
            if (lua_isnumber(L, -1)) {
                if (outValue) *outValue = (f64)lua_tonumber(L, -1);
                found = TRUE;
            }
            lua_pop(L, 1);
        }
        lua_pop(L, 1);
        return found;
    }
    return FALSE;
}

bool32 ModBosses_InspectActive(s32 *outX, s32 *outY, s32 *outMaceY, u8 *outWrappedY)
{
    for (int i = 0; i < gModBosses_ActiveBossCount; i++) {
        LuaBoss *b = gModBosses_ActiveBosses[i];
        if (b != NULL && !b->destroying) {
            if (outX) *outX = (s32)b->worldX;
            if (outY) *outY = (s32)b->worldY;
            if (outWrappedY) *outWrappedY = b->vLoopWrappedThisFrame ? 1 : 0;
            if (outMaceY) {
                f32 my = b->worldY;
                for (int p = 0; p < b->partCount; p++) {
                    if (b->parts[p] != NULL && b->parts[p]->inUse && strcmp(b->parts[p]->name, "mace_head") == 0) {
                        f32 wx, wy;
                        BossInt_PartWorldOrigin(b, b->parts[p], &wx, &wy);
                        my = wy;
                        break;
                    }
                }
                *outMaceY = (s32)my;
            }
            return TRUE;
        }
    }
    return FALSE;
}

bool32 ModBosses_InspectEggChaser(s32 *outBossY, s32 *outMaceY, s32 outChainY[8], s32 *outPlatCount, s32 *outMinPlatY,
                                  s32 *outMaxPlatY, u8 *outWrappedY, bool8 *outInCombat)
{
    LuaBoss *b = NULL;
    f32 my;
    s32 platCount = 0;
    s32 minPlatY = 0x7FFFFFFF;
    s32 maxPlatY = -0x7FFFFFFF;

    if (ModBosses_IsLuaTask(gStageData.bossTask)) {
        b = (LuaBoss *)TASK_PAYLOAD(gStageData.bossTask);
    } else {
        for (int i = 0; i < gModBosses_ActiveBossCount; i++) {
            if (gModBosses_ActiveBosses[i] != NULL && !gModBosses_ActiveBosses[i]->destroying) {
                b = gModBosses_ActiveBosses[i];
                break;
            }
        }
    }
    if (b == NULL || b->destroying) {
        return FALSE;
    }

    my = b->worldY;
    for (int p = 0; p < b->partCount; p++) {
        BossPart *part = b->parts[p];
        f32 wx, wy;
        if (part == NULL || !part->inUse) {
            continue;
        }
        BossInt_PartWorldOrigin(b, part, &wx, &wy);
        if (strcmp(part->name, "mace_head") == 0) {
            my = wy;
        } else if (strncmp(part->name, "plat_", 5) == 0 && part->visible && part->boxes[BOSS_BOX_SOLID].valid) {
            s32 py = (s32)wy;
            platCount++;
            if (py < minPlatY) minPlatY = py;
            if (py > maxPlatY) maxPlatY = py;
        }
    }

    if (outBossY) *outBossY = (s32)b->worldY;
    if (outMaceY) *outMaceY = (s32)my;
    if (outChainY) {
        for (int k = 0; k < 8; k++) {
            char cname[32];
            bool32 found = FALSE;
            snprintf(cname, sizeof(cname), "mace_node_%d", k + 1);
            for (int p = 0; p < b->partCount; p++) {
                if (b->parts[p] != NULL && b->parts[p]->inUse && strcmp(b->parts[p]->name, cname) == 0) {
                    f32 wx, wy;
                    BossInt_PartWorldOrigin(b, b->parts[p], &wx, &wy);
                    outChainY[k] = (s32)wy;
                    found = TRUE;
                    break;
                }
            }
            if (!found) {
                outChainY[k] = (s32)b->worldY + (((s32)my - (s32)b->worldY) * (k + 1)) / 8;
            }
        }
    }
    if (outPlatCount) *outPlatCount = platCount;
    if (outMinPlatY) *outMinPlatY = (platCount > 0) ? minPlatY : 0;
    if (outMaxPlatY) *outMaxPlatY = (platCount > 0) ? maxPlatY : 0;
    if (outWrappedY) *outWrappedY = b->vLoopWrappedThisFrame ? 1 : 0;
    if (outInCombat) *outInCombat = (!b->defeated && b->introDone && b->vCamSpanActive && BossInt_GetTriggerPhase(b) == 2) ? TRUE : FALSE;
    return TRUE;
}

bool32 ModBosses_SetGemerlState35(struct TaskNode *t, s32 worldX, s32 worldY, s32 vxQ, bool8 facingRight)
{
    LuaBoss *b;
    lua_State *L = ModLua_State();
    if (L == NULL || !ModBosses_IsLuaTask(t)) {
        return FALSE;
    }
    b = (LuaBoss *)TASK_PAYLOAD(t);
    if (b == NULL || b->destroying || b->selfRef == LUA_NOREF) {
        return FALSE;
    }
    lua_rawgeti(L, LUA_REGISTRYINDEX, b->selfRef);
    if (!lua_istable(L, -1)) {
        lua_pop(L, 1);
        return FALSE;
    }
    lua_createtable(L, 0, 4);
    lua_pushinteger(L, worldX);
    lua_setfield(L, -2, "x");
    lua_pushinteger(L, worldY);
    lua_setfield(L, -2, "y");
    lua_pushinteger(L, vxQ);
    lua_setfield(L, -2, "vx_q");
    lua_pushboolean(L, facingRight ? 1 : 0);
    lua_setfield(L, -2, "facing_right");
    lua_setfield(L, -2, "_test_jump_state35");
    lua_pushinteger(L, 35);
    lua_setfield(L, -2, "state_id");
    lua_pushinteger(L, 0);
    lua_setfield(L, -2, "atk_slot");
    lua_pop(L, 1);
    return TRUE;
}

bool32 ModBosses_InspectGemerl(struct TaskNode *t, s32 *outStateId, u8 *outAtkSlot)
{
    LuaBoss *b;
    lua_State *L = ModLua_State();
    if (L == NULL || !ModBosses_IsLuaTask(t)) {
        return FALSE;
    }
    b = (LuaBoss *)TASK_PAYLOAD(t);
    if (b == NULL || b->destroying || b->selfRef == LUA_NOREF) {
        return FALSE;
    }
    lua_rawgeti(L, LUA_REGISTRYINDEX, b->selfRef);
    if (!lua_istable(L, -1)) {
        lua_pop(L, 1);
        return FALSE;
    }
    if (outStateId != NULL) {
        lua_getfield(L, -1, "state_id");
        *outStateId = lua_isinteger(L, -1) ? (s32)lua_tointeger(L, -1) : -1;
        lua_pop(L, 1);
    }
    if (outAtkSlot != NULL) {
        lua_getfield(L, -1, "atk_slot");
        *outAtkSlot = lua_isinteger(L, -1) ? (u8)lua_tointeger(L, -1) : 0;
        lua_pop(L, 1);
    }
    lua_pop(L, 1);
    return TRUE;
}

void ModBosses_OnStageUnload(void)
{
    ModBosses_ClearLoopRegion();
    if (gTaskCount == 0) {
        gModBosses_ActiveBossCount = 0;
    }
}

bool32 ModBosses_RunActiveTestChunk(const char *bossId, const char *chunk, f64 *outValue)
{
    lua_State *L = ModLua_State();
    if (L == NULL || bossId == NULL || chunk == NULL) {
        return FALSE;
    }
    for (int i = 0; i < gModBosses_ActiveBossCount; i++) {
        LuaBoss *b = gModBosses_ActiveBosses[i];
        if (b == NULL || b->destroying || b->selfRef == LUA_NOREF || strcmp(b->id, bossId) != 0) {
            continue;
        }
        if (luaL_loadbufferx(L, chunk, strlen(chunk), "=boss_test", "t") != LUA_OK) {
            fprintf(stderr, "[MOD] boss test chunk: %s\n", lua_tostring(L, -1));
            lua_pop(L, 1);
            return FALSE;
        }
        lua_rawgeti(L, LUA_REGISTRYINDEX, b->selfRef);
        if (lua_pcall(L, 1, 1, 0) != LUA_OK) {
            fprintf(stderr, "[MOD] boss test chunk: %s\n", lua_tostring(L, -1));
            lua_pop(L, 1);
            return FALSE;
        }
        if (outValue != NULL) {
            *outValue = lua_isnumber(L, -1) ? (f64)lua_tonumber(L, -1) : 0.0;
        }
        lua_pop(L, 1);
        return TRUE;
    }
    return FALSE;
}

bool32 ModBosses_DefeatActiveForTest(void)
{
    lua_State *L = ModLua_State();
    if (L == NULL) {
        return FALSE;
    }
    for (int i = 0; i < gModBosses_ActiveBossCount; i++) {
        LuaBoss *b = gModBosses_ActiveBosses[i];
        if (b != NULL && !b->destroying && !b->defeated) {
            if (strcmp(b->id, "gemerl") == 0) {
                /* Gemerl mini-boss is hp=nil and defeats via state_id == 54 -> self:defeat() + self:destroy() */
                if (b->selfRef != LUA_NOREF) {
                    lua_rawgeti(L, LUA_REGISTRYINDEX, b->selfRef);
                    if (lua_istable(L, -1)) {
                        lua_pushstring(L, "combat");
                        lua_setfield(L, -2, "phase_mode");
                        lua_pushinteger(L, 0);
                        lua_setfield(L, -2, "g_hp");
                        lua_pushinteger(L, 0);
                        lua_setfield(L, -2, "hitstop");
                        lua_pushinteger(L, 8);
                        lua_setfield(L, -2, "state_id");
                        lua_pushinteger(L, 5);
                        lua_setfield(L, -2, "state_timer");
                    }
                    lua_pop(L, 1);
                }
                return TRUE;
            }
            if (strcmp(b->id, "boss_extra") == 0 && b->selfRef != LUA_NOREF && b->hasHp && b->hp > 0) {
                /* Land every remaining hit at once: the boss then runs its own defeat sequence, the fade to white
                 * and the Extra Clear hand-off. */
                b->invulnFrames = 0;
                lua_rawgeti(L, LUA_REGISTRYINDEX, b->selfRef);
                lua_getfield(L, -1, "damage");
                lua_pushvalue(L, -2);
                lua_pushinteger(L, b->hp);
                if (lua_pcall(L, 2, 0, 0) != LUA_OK) {
                    fprintf(stderr, "[MOD] boss_extra test defeat: %s\n", lua_tostring(L, -1));
                    lua_pop(L, 1);
                }
                lua_pop(L, 1);
                return TRUE;
            }
            if (strcmp(b->id, "boss_4") == 0 && b->selfRef != LUA_NOREF) {
                /* Exercise Boss 4's full cliff-fall -> pit explosions -> self:defeat() -> escape path! */
                lua_rawgeti(L, LUA_REGISTRYINDEX, b->selfRef);
                if (lua_istable(L, -1)) {
                    lua_pushstring(L, "active");
                    lua_setfield(L, -2, "state");
                    lua_pushinteger(L, 0x678 * 256);
                    lua_setfield(L, -2, "qx");
                }
                lua_pop(L, 1);
                return TRUE;
            }
            b->defeated = TRUE;
            if (b->hasHp) {
                b->hp = 0;
            }
            BossInt_SyncToLua(L, b);
            BossInt_CallHook(L, b, "on_defeat", 0);
            ModEvent_BossDefeated();
            return TRUE;
        }
    }
    return FALSE;
}
