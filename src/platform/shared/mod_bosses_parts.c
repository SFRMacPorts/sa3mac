#include "mod_bosses_internal.h"
#include <stdlib.h>

/*
 * Lua Bosses — Active boss tracking, collision/arena helpers & BossPart methods.
 */

LuaBoss **gModBosses_ActiveBosses = NULL;
int gModBosses_ActiveBossCount = 0;
int gModBosses_ActiveBossCap = 0;

/* ============================== Active boss list & shared helpers ============================== */

void BossInt_ActiveBossAdd(LuaBoss *b)
{
    if (gModBosses_ActiveBossCount >= gModBosses_ActiveBossCap) {
        int newCap = (gModBosses_ActiveBossCap > 0) ? (gModBosses_ActiveBossCap * 2) : 16;
        LuaBoss **arr = (LuaBoss **)realloc(gModBosses_ActiveBosses, (size_t)newCap * sizeof(LuaBoss *));
        if (arr == NULL) {
            return;
        }
        gModBosses_ActiveBosses = arr;
        gModBosses_ActiveBossCap = newCap;
    }
    gModBosses_ActiveBosses[gModBosses_ActiveBossCount++] = b;
}

void BossInt_ActiveBossRemove(LuaBoss *b)
{
    for (int i = 0; i < gModBosses_ActiveBossCount; i++) {
        if (gModBosses_ActiveBosses[i] == b) {
            gModBosses_ActiveBosses[i] = gModBosses_ActiveBosses[gModBosses_ActiveBossCount - 1];
            gModBosses_ActiveBosses[gModBosses_ActiveBossCount - 1] = NULL;
            gModBosses_ActiveBossCount--;
            return;
        }
    }
}

bool32 BossInt_IsBossInActiveList(const LuaBoss *b, u32 gen, bool32 allowDestroying)
{
    if (b == NULL) {
        return FALSE;
    }
    for (int i = 0; i < gModBosses_ActiveBossCount; i++) {
        LuaBoss *cur = gModBosses_ActiveBosses[i];
        if (cur == b) {
            return (cur->gen == gen && (allowDestroying || !cur->destroying)) ? TRUE : FALSE;
        }
    }
    return FALSE;
}

LuaBoss *BossInt_CheckBossSelf(lua_State *L, int idx)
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
    if (ud == NULL || !BossInt_IsBossInActiveList(ud->boss, ud->gen, FALSE)) {
        luaL_error(L, "boss instance is no longer active");
        return NULL;
    }
    return ud->boss;
}

int BossInt_ResolveAnimArg(lua_State *L, int idx)
{
    if (lua_isnil(L, idx)) {
        return -1;
    }
    if (lua_type(L, idx) == LUA_TSTRING) {
        return SpriteStore_FindAnim(lua_tostring(L, idx));
    }
    if (lua_isinteger(L, idx)) {
        return (int)lua_tointeger(L, idx);
    }
    return -1;
}

static int ParseBoxKind(const char *name)
{
    if (name == NULL || strcmp(name, "hurtbox") == 0) {
        return BOSS_BOX_HURTBOX;
    }
    if (strcmp(name, "attack") == 0) {
        return BOSS_BOX_ATTACK;
    }
    if (strcmp(name, "solid") == 0) {
        return BOSS_BOX_SOLID;
    }
    {
        char *end = NULL;
        long idx = strtol(name, &end, 10);
        if (end != name && *end == '\0' && idx >= 0 && idx < (BOSS_BOX_SLOTS - BOSS_BOX_CUSTOM0)) {
            return BOSS_BOX_CUSTOM0 + (int)idx;
        }
    }
    return -1;
}

bool32 BossInt_ReadBoxTable(lua_State *L, int idx, BossBox *out)
{
    idx = lua_absindex(L, idx);
    if (!lua_istable(L, idx)) {
        return FALSE;
    }
    lua_getfield(L, idx, "x1");
    if (lua_isnil(L, -1)) {
        lua_pop(L, 1);
        lua_rawgeti(L, idx, 1);
    }
    out->x1 = (s16)lua_tointeger(L, -1);
    lua_pop(L, 1);

    lua_getfield(L, idx, "y1");
    if (lua_isnil(L, -1)) {
        lua_pop(L, 1);
        lua_rawgeti(L, idx, 2);
    }
    out->y1 = (s16)lua_tointeger(L, -1);
    lua_pop(L, 1);

    lua_getfield(L, idx, "x2");
    if (lua_isnil(L, -1)) {
        lua_pop(L, 1);
        lua_rawgeti(L, idx, 3);
    }
    out->x2 = (s16)lua_tointeger(L, -1);
    lua_pop(L, 1);

    lua_getfield(L, idx, "y2");
    if (lua_isnil(L, -1)) {
        lua_pop(L, 1);
        lua_rawgeti(L, idx, 4);
    }
    out->y2 = (s16)lua_tointeger(L, -1);
    lua_pop(L, 1);

    lua_getfield(L, idx, "one_way");
    out->oneWay = lua_toboolean(L, -1) ? TRUE : FALSE;
    lua_pop(L, 1);

    out->valid = TRUE;
    return TRUE;
}

void BossInt_PartWorldOrigin(const LuaBoss *b, const BossPart *part, f32 *outX, f32 *outY)
{
    if (part->worldPos) {
        *outX = part->x;
        *outY = part->y;
    } else {
        *outX = b->worldX + part->ox;
        *outY = b->worldY + part->oy;
    }
}

/* Uses player's body hitbox (Player_HurtOnSpriteHitbox / Player_CheckBodyHitboxOverlap: hitboxes[0]). */
bool32 BossInt_PlayerOverlapsBox(const PlayerActor *p, f32 bx1, f32 by1, f32 bx2, f32 by2)
{
    s32 px, py;
    const Rect16 *hb;
    f32 px1, py1, px2, py2;
    if (p == NULL || (p->moveState & MOVE_FLAG_DEAD)) {
        return FALSE;
    }
    if (p->bodyDraw == NULL || p->bodyDraw->s.hitboxSlots[0].index == -1) {
        return FALSE;
    }
    px = I(p->qWorldX);
    py = I(p->qWorldY);
    if (LEVEL_IS_EXTRA(gStageData.mapId)) {
        px += gCameraState.wrapDeltaX;
    } else {
        int hangSlot = ModChar_StateSlot((int)p->identityBits.animState);
        if (hangSlot == MOD_SLOT_HANGING || hangSlot == MOD_SLOT_HANGING_TURN) {
            if (p->moveState & MOVE_FLAG_GRAVITY_FLIPPED) {
                py -= 32;
            } else {
                py += 32;
            }
        }
    }
    hb = &p->bodyDraw->s.hitboxSlots[0].bounds;
    px1 = (f32)(px + hb->xMin);
    py1 = (f32)(py + hb->yMin);
    px2 = (f32)(px + hb->xMax);
    py2 = (f32)(py + hb->yMax);
    if (px2 < bx1 || px1 > bx2) {
        return FALSE;
    }
    if (py2 < by1 || py1 > by2) {
        return FALSE;
    }
    return TRUE;
}

bool32 BossInt_IsPlayerAttacking(const PlayerActor *p)
{
    if (p == NULL || (p->moveState & MOVE_FLAG_DEAD)) {
        return FALSE;
    }
    if (p->bodyDraw == NULL || p->bodyDraw->s.hitboxSlots[1].index == -1) {
        return FALSE;
    }
    return TRUE;
}

bool32 BossInt_PlayerAttackOverlapsBox(const PlayerActor *p, f32 bx1, f32 by1, f32 bx2, f32 by2)
{
    s32 px, py;
    const Rect16 *hb;
    f32 ax1, ay1, ax2, ay2;
    if (!BossInt_IsPlayerAttacking(p)) {
        return FALSE;
    }
    px = I(p->qWorldX);
    py = I(p->qWorldY);
    if (LEVEL_IS_EXTRA(gStageData.mapId)) {
        px += gCameraState.wrapDeltaX;
    }
    hb = &p->bodyDraw->s.hitboxSlots[1].bounds;
    ax1 = (f32)(px + hb->xMin);
    ay1 = (f32)(py + hb->yMin);
    ax2 = (f32)(px + hb->xMax);
    ay2 = (f32)(py + hb->yMax);
    return (ax2 >= bx1 && ax1 <= bx2 && ay2 >= by1 && ay1 <= by2) ? TRUE : FALSE;
}

bool32 BossInt_CheeseOverlapsBox(f32 wx, f32 wy, s16 x1, s16 y1, s16 x2, s16 y2)
{
    PlayerActor *p1;
    PlayerActor *p2;
    SpriteInstance tmp;
    if (gStageData.cheeseTask == NULL) {
        return FALSE;
    }
    p1 = &gPlayers[gStageData.playerIndex];
    p2 = &gPlayers[p1->identityBits.partnerIndex];
    if (!ModChar_HasAttackCompanion(p1) && !ModChar_HasAttackCompanion(p2)) {
        return FALSE;
    }
    memset(&tmp, 0, sizeof(tmp));
    tmp.x = (s16)((s32)wx - gCameraState.x);
    tmp.y = (s16)((s32)wy - gCameraState.y);
    tmp.hitboxSlots[0].index = 0;
    tmp.hitboxSlots[0].bounds.xMin = x1;
    tmp.hitboxSlots[0].bounds.yMin = y1;
    tmp.hitboxSlots[0].bounds.xMax = x2;
    tmp.hitboxSlots[0].bounds.yMax = y2;
    return BossCommon_IsCheeseColliding(&tmp) == 1;
}

bool32 BossInt_HurtPlayer(PlayerActor *p)
{
    if (p == NULL || (p->moveState & MOVE_FLAG_DEAD) || p->hurtGraceFrames > 0 || p->starPowerFrames > 0) {
        return FALSE;
    }
    if (LEVEL_IS_EXTRA(gStageData.mapId)) {
        if (p == &gPlayers[PLAYER_SLOT_B] && ACTIVE_PLAY_MODE != GAME_MODE_MP_STORY_COOP) {
            if (p->moveScratch.bossData == NULL || p->moveScratch.bossData->eggmobile.isAttacking == 0) {
                return FALSE;
            }
        }
        if (!ModEvent_PlayerHurt(p)) {
            return FALSE;
        }
        PlayerExtraBoss_EnterBounceBack(p);
        p->hurtGraceFrames = 60;
        return TRUE;
    }
    Player_TakeDamage(p);
    return (p->hurtGraceFrames > 0 || (p->moveState & MOVE_FLAG_DEAD)) ? TRUE : FALSE;
}

void BossInt_ClampArenaBounds(s32 *ioMinX, s32 *ioMaxX, s32 *ioMinY, s32 *ioMaxY, bool32 hasY)
{
    s32 levelMaxX = (ACTIVE_PLAY_MODE != PLAY_MODE_MP_ONE_CART) ? (s32)kCameraMapLimits[gStageData.mapId][0] : 0;
    s32 levelMaxY = (ACTIVE_PLAY_MODE != PLAY_MODE_MP_ONE_CART) ? (s32)kCameraMapLimits[gStageData.mapId][1] : 0;
    s32 minX = *ioMinX;
    s32 maxX = *ioMaxX;

    if (minX < 0) {
        minX = 0;
    }
    if (levelMaxX > 0 && maxX > levelMaxX) {
        maxX = levelMaxX;
    }
    if (minX > maxX) {
        minX = maxX;
    }
    *ioMinX = minX;
    *ioMaxX = maxX;

    if (hasY && ioMinY != NULL && ioMaxY != NULL) {
        s32 minY = *ioMinY;
        s32 maxY = *ioMaxY;
        if (minY < 0) {
            minY = 0;
        }
        if (levelMaxY > 0 && maxY > levelMaxY) {
            maxY = levelMaxY;
        }
        if (minY > maxY) {
            minY = maxY;
        }
        *ioMinY = minY;
        *ioMaxY = maxY;
    }
}

int BossInt_ActivePlayerCount(void)
{
    if (gStageData.playMode >= 4) {
        return MULTI_ROSTER_SIZE;
    }
    return SOLO_TEAM_SIZE;
}

/* ============================== Part methods ============================== */

static BossPart *CheckPartUD(lua_State *L, int idx, LuaBoss **outBoss)
{
    BossPartUD *ud = (BossPartUD *)luaL_checkudata(L, idx, BOSS_PART_MT);
    if (!BossInt_IsBossInActiveList(ud->boss, ud->gen, FALSE)
        || ud->partIdx < 0 || ud->partIdx >= ud->boss->partCount
        || ud->boss->parts[ud->partIdx] == NULL
        || !ud->boss->parts[ud->partIdx]->inUse) {
        luaL_error(L, "boss part is no longer valid");
        return NULL;
    }
    if (outBoss != NULL) {
        *outBoss = ud->boss;
    }
    return ud->boss->parts[ud->partIdx];
}

void BossInt_PartSyncSprite(const LuaBoss *b, BossPart *part)
{
    ModSpriteInstanceState st;
    f32 wx, wy;
    char err[128];

    if (!part->inUse || part->spriteIdx < 0 || !ModSprite_IsInstanceValid(part->spriteIdx, part->spriteGen)) {
        return;
    }
    if (!ModSprite_GetInstanceState(part->spriteIdx, part->spriteGen, &st)) {
        return;
    }
    BossInt_PartWorldOrigin(b, part, &wx, &wy);
    st.worldSpace = TRUE;
    st.x = wx;
    st.y = wy;
    st.visible = part->visible;
    st.flipH = part->flipH;
    st.flipV = part->flipV;
    st.priority = part->priority;
    st.oamOrder = part->oamOrder;
    st.variant = part->variant;
    st.rotation = part->rotation;
    st.scaleX = part->scaleX;
    st.scaleY = part->scaleY;
    st.speed = part->speed;
    st.colors = part->colors;
    st.look = part->look;
    if (!ModSprite_SetInstanceState(part->spriteIdx, part->spriteGen, &st, err, sizeof(err))) {
        int vc = ModSprite_VariantCount(part->animId);
        u8 clamped = (vc > 0) ? (u8)(vc - 1) : 0;
        if (!part->variantWarned) {
            ModLua_LogLevel(b->modIdx, MOD_LOG_WARN,
                            "boss '%s' part '%s': sprite sync failed (%s); clamping variant %u -> %u",
                            b->id, part->name, err[0] ? err : "invalid state", (unsigned)part->variant, (unsigned)clamped);
            part->variantWarned = TRUE;
        }
        part->variant = clamped;
        st.variant = clamped;
        (void)ModSprite_SetInstanceState(part->spriteIdx, part->spriteGen, &st, err, sizeof(err));
    }
}

static int L_PartSetAnim(lua_State *L)
{
    LuaBoss *b = NULL;
    BossPart *part = CheckPartUD(L, 1, &b);
    int animId = BossInt_ResolveAnimArg(L, 2);
    int variant = (int)luaL_optinteger(L, 3, (lua_Integer)part->variant);
    char err[128];

    if (animId != part->animId) {
        if (part->spriteIdx >= 0 && ModSprite_IsInstanceValid(part->spriteIdx, part->spriteGen)) {
            ModSprite_DestroyInstance(part->spriteIdx, part->spriteGen);
        }
        part->spriteIdx = -1;
        part->spriteGen = 0;
        part->animId = animId;
        if (animId >= 0) {
            part->spriteIdx = ModSprite_SpawnInstance(animId, b->modIdx, &part->spriteGen, err, sizeof(err));
        }
    }
    part->variant = (u8)(variant < 0 ? 0 : variant);
    part->variantWarned = FALSE;
    BossInt_PartSyncSprite(b, part);
    return 0;
}

static int L_PartSetOffset(lua_State *L)
{
    LuaBoss *b = NULL;
    BossPart *part = CheckPartUD(L, 1, &b);
    part->ox = (f32)luaL_checknumber(L, 2);
    part->oy = (f32)luaL_checknumber(L, 3);
    part->worldPos = FALSE;
    BossInt_PartSyncSprite(b, part);
    return 0;
}

static int L_PartSetPos(lua_State *L)
{
    LuaBoss *b = NULL;
    BossPart *part = CheckPartUD(L, 1, &b);
    part->x = (f32)luaL_checknumber(L, 2);
    part->y = (f32)luaL_checknumber(L, 3);
    part->worldPos = TRUE;
    BossInt_PartSyncSprite(b, part);
    return 0;
}

static int L_PartSetFlip(lua_State *L)
{
    LuaBoss *b = NULL;
    BossPart *part = CheckPartUD(L, 1, &b);
    part->flipH = lua_toboolean(L, 2) ? TRUE : FALSE;
    part->flipV = lua_toboolean(L, 3) ? TRUE : FALSE;
    BossInt_PartSyncSprite(b, part);
    return 0;
}

void BossInt_DetachPartSolid(BossPart *part)
{
    if (part == NULL) {
        return;
    }
    for (int i = 0; i < MULTI_ROSTER_SIZE; i++) {
        PlayerActor *p = &gPlayers[i];
        PlayerCollision_DetachFromSprite(&part->solidSpr, p);
        if (p->touchedSprite == &part->solidSpr) {
            if (!(p->moveState & MOVE_FLAG_DEAD) && (p->moveState & MOVE_FLAG_ON_ENTITY)) {
                p->moveState &= ~MOVE_FLAG_ON_ENTITY;
                p->moveState |= MOVE_FLAG_IN_AIR;
            }
            p->touchedSprite = NULL;
        }
    }
}

static int L_PartSetVisible(lua_State *L)
{
    LuaBoss *b = NULL;
    BossPart *part = CheckPartUD(L, 1, &b);
    part->visible = lua_toboolean(L, 2) ? TRUE : FALSE;
    if (!part->visible) {
        BossInt_DetachPartSolid(part);
    }
    BossInt_PartSyncSprite(b, part);
    return 0;
}

static int L_PartSetRotation(lua_State *L)
{
    LuaBoss *b = NULL;
    BossPart *part = CheckPartUD(L, 1, &b);
    part->rotation = (f32)luaL_checknumber(L, 2);
    BossInt_PartSyncSprite(b, part);
    return 0;
}

static int L_PartSetScale(lua_State *L)
{
    LuaBoss *b = NULL;
    BossPart *part = CheckPartUD(L, 1, &b);
    part->scaleX = (f32)luaL_checknumber(L, 2);
    part->scaleY = (f32)luaL_optnumber(L, 3, (lua_Number)part->scaleX);
    BossInt_PartSyncSprite(b, part);
    return 0;
}

static int L_PartSetPriority(lua_State *L)
{
    LuaBoss *b = NULL;
    BossPart *part = CheckPartUD(L, 1, &b);
    int prio = (int)luaL_checkinteger(L, 2);
    if (prio < 0) prio = 0;
    if (prio > 3) prio = 3;
    part->priority = (u8)prio;
    BossInt_PartSyncSprite(b, part);
    return 0;
}

static int L_PartSetOamOrder(lua_State *L)
{
    LuaBoss *b = NULL;
    BossPart *part = CheckPartUD(L, 1, &b);
    int ord = (int)luaL_checkinteger(L, 2);
    if (ord < 0) ord = 0;
    if (ord > 31) ord = 31;
    part->oamOrder = (u8)ord;
    BossInt_PartSyncSprite(b, part);
    return 0;
}

static int L_PartSetSpeed(lua_State *L)
{
    LuaBoss *b = NULL;
    BossPart *part = CheckPartUD(L, 1, &b);
    f32 spd = (f32)luaL_checknumber(L, 2);
    if (spd < 0.0f) spd = 0.0f;
    if (spd > 15.0f) spd = 15.0f;
    part->speed = spd;
    BossInt_PartSyncSprite(b, part);
    return 0;
}

static int L_PartSetColors(lua_State *L)
{
    LuaBoss *b = NULL;
    BossPart *part = CheckPartUD(L, 1, &b);
    u16 nextColors = COLORS_NONE;
    if (!lua_isnoneornil(L, 2) && !(lua_isboolean(L, 2) && !lua_toboolean(L, 2))) {
        char cname[COLOR_NAME_MAX];
        snprintf(cname, sizeof(cname), "%s.boss_part_colors",
                 ModLuaContent_CurModId()[0] ? ModLuaContent_CurModId() : "vanilla");
        nextColors = ModLuaContent_ToColors(L, 2, "part:set_colors", cname);
    }
    if (part->spriteIdx >= 0 && ModSprite_IsInstanceValid(part->spriteIdx, part->spriteGen)) {
        ModSpriteInstanceState st;
        char err[256];
        if (ModSprite_GetInstanceState(part->spriteIdx, part->spriteGen, &st)) {
            st.colors = nextColors;
            if (!ModSprite_SetInstanceState(part->spriteIdx, part->spriteGen, &st, err, sizeof(err))) {
                return luaL_error(L, "part:set_colors: %s", err);
            }
        }
    }
    part->colors = nextColors;
    BossInt_PartSyncSprite(b, part);
    return 0;
}

static int L_PartSetLook(lua_State *L)
{
    LuaBoss *b = NULL;
    BossPart *part = CheckPartUD(L, 1, &b);
    u16 nextLook = LOOK_NONE;
    if (!lua_isnoneornil(L, 2) && !(lua_isboolean(L, 2) && !lua_toboolean(L, 2))) {
        nextLook = ModLuaContent_ToLook(L, 2, "part:set_look");
    }
    part->look = nextLook;
    BossInt_PartSyncSprite(b, part);
    return 0;
}

static int L_PartSetBox(lua_State *L)
{
    BossPart *part = CheckPartUD(L, 1, NULL);
    int kind = ParseBoxKind(luaL_checkstring(L, 2));
    if (kind < 0 || kind >= BOSS_BOX_SLOTS) {
        return luaL_error(L, "part:set_box: invalid box kind");
    }
    if (lua_isnil(L, 3)) {
        part->boxes[kind].valid = FALSE;
        part->boxes[kind].oneWay = FALSE;
        if (kind == BOSS_BOX_SOLID) {
            BossInt_DetachPartSolid(part);
        }
        return 0;
    }
    if (lua_istable(L, 3)) {
        BossInt_ReadBoxTable(L, 3, &part->boxes[kind]);
    } else {
        part->boxes[kind].x1 = (s16)luaL_checkinteger(L, 3);
        part->boxes[kind].y1 = (s16)luaL_checkinteger(L, 4);
        part->boxes[kind].x2 = (s16)luaL_checkinteger(L, 5);
        part->boxes[kind].y2 = (s16)luaL_checkinteger(L, 6);
        part->boxes[kind].oneWay = FALSE;
        part->boxes[kind].valid = TRUE;
    }
    return 0;
}

static int L_PartGetBox(lua_State *L)
{
    BossPart *part = CheckPartUD(L, 1, NULL);
    int kind = ParseBoxKind(luaL_checkstring(L, 2));
    if (kind < 0 || kind >= BOSS_BOX_SLOTS || !part->boxes[kind].valid) {
        lua_pushnil(L);
        return 1;
    }
    lua_createtable(L, 0, 5);
    lua_pushinteger(L, part->boxes[kind].x1);
    lua_setfield(L, -2, "x1");
    lua_pushinteger(L, part->boxes[kind].y1);
    lua_setfield(L, -2, "y1");
    lua_pushinteger(L, part->boxes[kind].x2);
    lua_setfield(L, -2, "x2");
    lua_pushinteger(L, part->boxes[kind].y2);
    lua_setfield(L, -2, "y2");
    lua_pushboolean(L, part->boxes[kind].oneWay ? 1 : 0);
    lua_setfield(L, -2, "one_way");
    return 1;
}

static int L_PartWorldBounds(lua_State *L)
{
    LuaBoss *b = NULL;
    BossPart *part = CheckPartUD(L, 1, &b);
    int kind = ParseBoxKind(luaL_optstring(L, 2, "hurtbox"));
    f32 wx, wy;
    if (kind < 0 || kind >= BOSS_BOX_SLOTS || !part->boxes[kind].valid) {
        lua_pushnil(L);
        return 1;
    }
    BossInt_PartWorldOrigin(b, part, &wx, &wy);
    lua_pushnumber(L, (lua_Number)(wx + part->boxes[kind].x1));
    lua_pushnumber(L, (lua_Number)(wy + part->boxes[kind].y1));
    lua_pushnumber(L, (lua_Number)(wx + part->boxes[kind].x2));
    lua_pushnumber(L, (lua_Number)(wy + part->boxes[kind].y2));
    return 4;
}

static int L_PartDestroy(lua_State *L)
{
    BossPart *part = CheckPartUD(L, 1, NULL);
    BossInt_DetachPartSolid(part);
    if (part->spriteIdx >= 0 && ModSprite_IsInstanceValid(part->spriteIdx, part->spriteGen)) {
        ModSprite_DestroyInstance(part->spriteIdx, part->spriteGen);
    }
    memset(part, 0, sizeof(*part));
    part->spriteIdx = -1;
    part->animId = -1;
    return 0;
}

static int L_PartIndex(lua_State *L)
{
    LuaBoss *b = NULL;
    BossPart *part = CheckPartUD(L, 1, &b);
    const char *k = luaL_checkstring(L, 2);

    if (strcmp(k, "name") == 0) { lua_pushstring(L, part->name); return 1; }
    if (strcmp(k, "ox") == 0) { lua_pushnumber(L, part->ox); return 1; }
    if (strcmp(k, "oy") == 0) { lua_pushnumber(L, part->oy); return 1; }
    if (strcmp(k, "x") == 0) { f32 wx, wy; BossInt_PartWorldOrigin(b, part, &wx, &wy); lua_pushnumber(L, wx); return 1; }
    if (strcmp(k, "y") == 0) { f32 wx, wy; BossInt_PartWorldOrigin(b, part, &wx, &wy); lua_pushnumber(L, wy); return 1; }
    if (strcmp(k, "visible") == 0) { lua_pushboolean(L, part->visible); return 1; }
    if (strcmp(k, "flip_h") == 0) { lua_pushboolean(L, part->flipH); return 1; }
    if (strcmp(k, "flip_v") == 0) { lua_pushboolean(L, part->flipV); return 1; }
    if (strcmp(k, "rotation") == 0) { lua_pushnumber(L, part->rotation); return 1; }
    if (strcmp(k, "scale_x") == 0) { lua_pushnumber(L, part->scaleX); return 1; }
    if (strcmp(k, "scale_y") == 0) { lua_pushnumber(L, part->scaleY); return 1; }
    if (strcmp(k, "priority") == 0) { lua_pushinteger(L, part->priority); return 1; }
    if (strcmp(k, "oam_order") == 0) { lua_pushinteger(L, part->oamOrder); return 1; }
    if (strcmp(k, "speed") == 0) { lua_pushnumber(L, part->speed); return 1; }
    if (strcmp(k, "variant") == 0) { lua_pushinteger(L, part->variant); return 1; }

    luaL_getmetatable(L, BOSS_PART_MT);
    lua_getfield(L, -1, "_methods");
    lua_getfield(L, -1, k);
    return 1;
}

void BossInt_PushPartUD(lua_State *L, LuaBoss *b, int partIdx)
{
    BossPartUD *ud = (BossPartUD *)lua_newuserdata(L, sizeof(BossPartUD));
    ud->boss = b;
    ud->gen = b->gen;
    ud->partIdx = partIdx;
    luaL_getmetatable(L, BOSS_PART_MT);
    lua_setmetatable(L, -2);
}

static int L_PartEq(lua_State *L)
{
    BossPartUD *a = (BossPartUD *)luaL_testudata(L, 1, BOSS_PART_MT);
    BossPartUD *b = (BossPartUD *)luaL_testudata(L, 2, BOSS_PART_MT);
    lua_pushboolean(L, (a != NULL && b != NULL && a->boss == b->boss && a->gen == b->gen && a->partIdx == b->partIdx) ? 1 : 0);
    return 1;
}

void BossInt_RegisterPartMetatable(lua_State *L)
{
    static const luaL_Reg kPartMethods[] = {
        { "set_anim",      L_PartSetAnim },
        { "set_offset",    L_PartSetOffset },
        { "set_pos",       L_PartSetPos },
        { "set_flip",      L_PartSetFlip },
        { "set_visible",   L_PartSetVisible },
        { "set_rotation",  L_PartSetRotation },
        { "set_scale",     L_PartSetScale },
        { "set_priority",  L_PartSetPriority },
        { "set_oam_order", L_PartSetOamOrder },
        { "set_speed",     L_PartSetSpeed },
        { "set_colors",    L_PartSetColors },
        { "set_look",      L_PartSetLook },
        { "set_box",       L_PartSetBox },
        { "get_box",       L_PartGetBox },
        { "world_bounds",  L_PartWorldBounds },
        { "destroy",       L_PartDestroy },
        { NULL, NULL },
    };

    luaL_newmetatable(L, BOSS_PART_MT);
    luaL_newlib(L, kPartMethods);
    lua_setfield(L, -2, "_methods");
    lua_pushcfunction(L, L_PartIndex);
    lua_setfield(L, -2, "__index");
    lua_pushcfunction(L, L_PartEq);
    lua_setfield(L, -2, "__eq");
    lua_pop(L, 1);
}
