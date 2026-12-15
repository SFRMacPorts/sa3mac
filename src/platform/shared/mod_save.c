#include <ctype.h>
#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "global.h"
#include "core.h"
#include "gba/defines.h"
#include "constants/characters.h"
#include "constants/zones.h"
#include "game/save.h"
#include "game/sa3/stage/stage.h"
#include "lib/agb_flash/agb_flash.h"
#include "platform/shared/grow_list.h"
#include "platform/shared/json_lite.h"
#include "platform/shared/mod_characters.h"
#include "platform/shared/mod_events.h"
#include "platform/shared/mod_internal.h"
#include "platform/shared/mod_lua.h"
#include "platform/shared/mod_rules_api.h"
#include "platform/shared/mod_save.h"
#include "platform/shared/platform_paths.h"

#include "lauxlib.h"

/*
 * Unified Lua-Authoritative Save System C Bridge.
 *
 * All save schema, defaults, validation, completion, migration, ranking, and
 * serialization logic lives in `data/lua/save/` -> `vanilla/save/`.
 *
 * This C module provides ONLY:
 *   1. Sandboxed atomic disk I/O strictly inside `<prefDir>/saves/`.
 *   2. Sandboxed pure-data `.lua` save loader (isolated empty VM, text-only, step/mem capped).
 *   3. Read-only one-time importers for legacy `sa3.sav`, `sa3.modsave.json`,
 *      `mod_data/characters.json`, and legacy `saves/<campaign>/slot_<N>.json`.
 *   4. 3-way snapshot-diff C mirror (`LOADED_SAVE` <-> Lua active save).
 *   5. C bridge entrypoints for legacy gameplay code and `sa3.save` / `sa3.save_store`.
 */

#define MT_SAVE             "sa3.Save"
#define SAVE_SECTOR_SIZE    4096u
#define SAVE_SECTOR_COUNT   16u
#define SAVE_DATA_STEP_CAP  2000000
#define SAVE_DATA_MEM_CAP   (16u * 1024u * 1024u)
#define SAVE_DATA_MAX_DEPTH 32
#define MAX_TEMP_SAVE_SLOTS 8

typedef struct {
    int instId;     /* 0 = active save (LOADED_SAVE); >0 = temporary hook-scoped instance */
    u32 generation; /* checked when instId != 0 */
    bool8 isStoreAlias;
} SaveProxy;

typedef struct {
    int instId;
    SaveGame *target;
    bool8 active;
} TempSaveSlot;

static int sBridgeRef = LUA_NOREF;
static u32 sSaveGeneration = 1;
static SaveGame sLastProjectedMirror;
static bool8 sHasMirrorBaseline = FALSE;
static TempSaveSlot sTempSlots[MAX_TEMP_SAVE_SLOTS];
static int sActiveHookInstId = 0;
static SaveGame *sActiveHookTarget = NULL;
static char sCachedCampaign[MOD_SAVE_ID_LEN] = "vanilla";
static int sCachedSlot = 0;

/* ============================== Helpers ============================== */

static void CopyStr(char *dst, size_t dstSize, const char *src)
{
    if (dst == NULL || dstSize == 0) {
        return;
    }
    if (src == NULL) {
        dst[0] = '\0';
        return;
    }
    snprintf(dst, dstSize, "%s", src);
}

static bool32 SanitizeSegment(const char *in, char *out, size_t outSize)
{
    if (in == NULL || in[0] == '\0' || out == NULL || outSize < 2) {
        return FALSE;
    }
    if (strstr(in, "..") != NULL) {
        return FALSE;
    }
    size_t j = 0;
    for (size_t i = 0; in[i] != '\0' && j + 1 < outSize; i++) {
        unsigned char c = (unsigned char)in[i];
        if (isalnum(c) || c == '_' || c == '-' || c == '.') {
            out[j++] = (char)c;
        } else {
            out[j++] = '_';
        }
    }
    if (j == 0 || (j == 1 && out[0] == '.')) {
        return FALSE;
    }
    out[j] = '\0';
    return TRUE;
}

static bool32 IsSafeExt(const char *ext)
{
    if (ext == NULL || ext[0] != '.' || ext[1] == '\0') {
        return FALSE;
    }
    size_t n = strlen(ext);
    if (n > 12) {
        return FALSE;
    }
    for (size_t i = 1; i < n; i++) {
        unsigned char c = (unsigned char)ext[i];
        if (!(isalnum(c) || c == '_' || c == '-')) {
            return FALSE;
        }
    }
    return TRUE;
}

static bool32 BuildSaveSlotPath(const char *campaignId, int slot, const char *ext, char *dirOut, size_t dirSize, char *fileOut,
                                size_t fileSize)
{
    char safe[MOD_SAVE_ID_LEN];
    char savesRoot[1024];
    if (slot < 0 || slot > 999 || !IsSafeExt(ext)) {
        return FALSE;
    }
    if (!SanitizeSegment(campaignId, safe, sizeof(safe))) {
        return FALSE;
    }
    Platform_BuildPrefFilePath(savesRoot, sizeof(savesRoot), "saves");
    if (dirOut != NULL && dirSize > 0) {
        snprintf(dirOut, dirSize, "%s/%s", savesRoot, safe);
    }
    if (fileOut != NULL && fileSize > 0) {
        snprintf(fileOut, fileSize, "%s/%s/slot_%d%s", savesRoot, safe, slot, ext);
    }
    return TRUE;
}

static SaveGame *ResolveTargetForInstId(int instId)
{
    if (instId == 0) {
        return LOADED_SAVE;
    }
    for (int i = 0; i < MAX_TEMP_SAVE_SLOTS; i++) {
        if (sTempSlots[i].active && sTempSlots[i].instId == instId) {
            return sTempSlots[i].target;
        }
    }
    return NULL;
}

static int RegisterTempTarget(int instId, SaveGame *target)
{
    for (int i = 0; i < MAX_TEMP_SAVE_SLOTS; i++) {
        if (!sTempSlots[i].active) {
            sTempSlots[i].active = TRUE;
            sTempSlots[i].instId = instId;
            sTempSlots[i].target = target;
            return i;
        }
    }
    return -1;
}

static void UnregisterTempTarget(int slot)
{
    if (slot >= 0 && slot < MAX_TEMP_SAVE_SLOTS) {
        sTempSlots[slot].active = FALSE;
        sTempSlots[slot].instId = 0;
        sTempSlots[slot].target = NULL;
    }
}

static const char *RosterIdToString(u16 rosterId)
{
    static const char *const kVanilla[NUM_CHARACTERS] = { "sonic", "cream", "tails", "knuckles", "amy" };
    if (rosterId == PLAYERCHAR_NONE || rosterId == 0xFFFFu) {
        return "";
    }
    const ModCharDef *def = ModChar_Get((int)rosterId);
    if (def != NULL && def->id[0] != '\0') {
        return def->id;
    }
    if (rosterId < NUM_CHARACTERS) {
        return kVanilla[rosterId];
    }
    return "";
}

static bool32 PushBridgeFn(lua_State *L, const char *fnName)
{
    if (L == NULL || sBridgeRef == LUA_NOREF) {
        return FALSE;
    }
    lua_rawgeti(L, LUA_REGISTRYINDEX, sBridgeRef);
    if (!lua_istable(L, -1)) {
        lua_pop(L, 1);
        return FALSE;
    }
    lua_getfield(L, -1, fnName);
    lua_remove(L, -2);
    if (!lua_isfunction(L, -1)) {
        lua_pop(L, 1);
        return FALSE;
    }
    return TRUE;
}

/* ============================== Legacy GBA Read-Only Unpacker ============================== */

static u32 ComputeSectorChecksum(const SaveSectorData *sector)
{
    const u8 *ptr = (const u8 *)sector;
    u32 sum = 0;
    size_t size = offsetof(SaveSectorData, checksum);
    for (size_t i = 0; i + 4 <= size; i += 4) {
        u32 word = (u32)ptr[i] | ((u32)ptr[i + 1] << 8) | ((u32)ptr[i + 2] << 16) | ((u32)ptr[i + 3] << 24);
        sum += word;
    }
    return sum;
}

static void UnpackLegacySectorToSave(SaveGame *save, const SaveSectorData *sector)
{
    memset(save, 0, sizeof(*save));
    save->playerId = sector->playerId;
    for (int i = 0; i < (int)ARRAY_COUNT(save->playerName); i++) {
        save->playerName[i] = sector->playerName[i];
    }
    save->unk36 = 2;
    save->unlockedCharacters = sector->unlockedCharacters;
    save->unlockedZones = sector->unlockedZones;
    save->continueZone = sector->continueZone;
    for (int i = 0; i < (int)ARRAY_COUNT(save->chaoCount); i++) {
        save->chaoCount[i] = sector->chaoCount[i];
    }
    for (int i = 0; i < (int)ARRAY_COUNT(save->specialKeys); i++) {
        save->specialKeys[i] = sector->specialKeys[i];
    }
    for (int i = 0; i < (int)ARRAY_COUNT(save->unlockedStages); i++) {
        save->unlockedStages[i] = sector->unlockedStages[i];
    }
    for (int i = 0; i < (int)ARRAY_COUNT(save->collectedMedals); i++) {
        for (int j = 0; j < (int)ARRAY_COUNT(save->collectedMedals[0]); j++) {
            save->collectedMedals[i][j] = sector->collectedMedals[i][j];
        }
    }
    save->collectedEmeralds = sector->collectedEmeralds;
    save->unk34 = sector->unk62;
    save->unlockFlags = sector->unlockFlags;
    save->vsWins = sector->vsWins;
    save->vsDraws = sector->vsDraws;
    save->vsLosses = sector->vsLosses;
    for (int i = 0; i < (int)ARRAY_COUNT(save->vsRecords); i++) {
        save->vsRecords[i].slotFilled = sector->vsRecords[i].slotFilled;
        save->vsRecords[i].wins = sector->vsRecords[i].wins;
        save->vsRecords[i].draws = sector->vsRecords[i].draws;
        save->vsRecords[i].losses = sector->vsRecords[i].losses;
        save->vsRecords[i].playerId = sector->vsRecords[i].playerId;
        for (int j = 0; j < (int)ARRAY_COUNT(save->vsRecords[0].playerName); j++) {
            save->vsRecords[i].playerName[j] = sector->vsRecords[i].playerName[j];
        }
    }
    for (int z = 0; z < NUM_COURSE_ZONES; z++) {
        for (int a = 0; a < 4; a++) {
            for (int r = 0; r < TIME_RECORDS_PER_COURSE; r++) {
                save->timeRecords.table[z][a][r] = sector->timeRecords.table[z][a][r];
            }
        }
    }

    save->buttonConfig.jump = A_BUTTON;
    save->buttonConfig.attack = B_BUTTON;
    save->buttonConfig.trick = R_BUTTON;
    switch (sector->buttonConfig.jump) {
        case 1: save->buttonConfig.jump = A_BUTTON; break;
        case 2: save->buttonConfig.attack = A_BUTTON; break;
        case 4: save->buttonConfig.trick = A_BUTTON; break;
    }
    switch (sector->buttonConfig.attack) {
        case 1: save->buttonConfig.jump = B_BUTTON; break;
        case 2: save->buttonConfig.attack = B_BUTTON; break;
        case 4: save->buttonConfig.trick = B_BUTTON; break;
    }
    switch (sector->buttonConfig.trick) {
        case 1: save->buttonConfig.jump = R_BUTTON; break;
        case 2: save->buttonConfig.attack = R_BUTTON; break;
        case 4: save->buttonConfig.trick = R_BUTTON; break;
    }

    save->difficulty = sector->difficulty;
    save->disableTimeLimit = sector->disableTimeLimit;
    save->language = sector->language;
}

static bool32 ReadLegacyGbaSaveFile(SaveGame *out)
{
    char path[1088];
    Platform_BuildPrefFilePath(path, sizeof(path), "sa3.sav");
    FILE *f = fopen(path, "rb");
    if (f == NULL) {
        return FALSE;
    }

    u8 *buf = (u8 *)malloc(SAVE_SECTOR_SIZE * SAVE_SECTOR_COUNT);
    if (buf == NULL) {
        fclose(f);
        return FALSE;
    }
    memset(buf, 0xFF, SAVE_SECTOR_SIZE * SAVE_SECTOR_COUNT);
    size_t nread = fread(buf, 1, SAVE_SECTOR_SIZE * SAVE_SECTOR_COUNT, f);
    fclose(f);

    if (nread < sizeof(SaveSectorData)) {
        free(buf);
        return FALSE;
    }

    int bestSector = -1;
    u32 bestId = 0;
    bool32 foundAny = FALSE;
    for (int s = 0; s < (int)SAVE_SECTOR_COUNT; s++) {
        size_t off = (size_t)s * SAVE_SECTOR_SIZE;
        if (off + sizeof(SaveSectorData) > nread) {
            break;
        }
        SaveSectorData sec;
        memcpy(&sec, buf + off, sizeof(sec));
        if (sec.header.magicNumber != SAVEMAGIC_SA3) {
            continue;
        }
        if (sec.checksum != ComputeSectorChecksum(&sec)) {
            continue;
        }
        if (!foundAny || sec.header.sectorId >= bestId) {
            foundAny = TRUE;
            bestId = sec.header.sectorId;
            bestSector = s;
        }
    }

    if (foundAny && bestSector >= 0) {
        if (out != NULL) {
            SaveSectorData sec;
            memcpy(&sec, buf + ((size_t)bestSector * SAVE_SECTOR_SIZE), sizeof(sec));
            UnpackLegacySectorToSave(out, &sec);
        }
        free(buf);
        return TRUE;
    }

    free(buf);
    return FALSE;
}

/* ============================== C <-> Lua SaveGame Mirror ============================== */

static void PushGlyphName(lua_State *L, const u16 *name, int maxLen)
{
    lua_newtable(L);
    for (int i = 0; i < maxLen && name[i] != 0xFFFF; i++) {
        lua_pushinteger(L, name[i]);
        lua_rawseti(L, -2, i + 1);
    }
}

static void ReadGlyphName(lua_State *L, int tblIdx, u16 *out, int maxLen)
{
    for (int i = 0; i < maxLen; i++) {
        out[i] = 0xFFFF;
    }
    if (!lua_istable(L, tblIdx)) {
        return;
    }
    tblIdx = lua_absindex(L, tblIdx);
    lua_Integer n = luaL_len(L, tblIdx);
    if (n > maxLen) {
        n = maxLen;
    }
    for (lua_Integer i = 1; i <= n; i++) {
        lua_rawgeti(L, tblIdx, i);
        if (lua_isnumber(L, -1)) {
            lua_Integer v = lua_tointeger(L, -1);
            if (v >= 0 && v < 0xFFFF) {
                out[i - 1] = (u16)v;
            }
        }
        lua_pop(L, 1);
    }
}

static void PushCMirrorTable(lua_State *L, const SaveGame *s)
{
    lua_createtable(L, 0, 22);

    lua_pushinteger(L, (lua_Integer)s->playerId);
    lua_setfield(L, -2, "player_id");

    PushGlyphName(L, s->playerName, MAX_PLAYER_NAME_LENGTH);
    lua_setfield(L, -2, "player_name");

    lua_pushinteger(L, s->unlockedCharacters);
    lua_setfield(L, -2, "unlocked_characters");
    lua_pushinteger(L, s->unlockedZones);
    lua_setfield(L, -2, "unlocked_zones");
    lua_pushinteger(L, s->continueZone);
    lua_setfield(L, -2, "continue_zone");

    lua_createtable(L, NUM_COURSE_ZONES, 0);
    for (int z = 0; z < NUM_COURSE_ZONES; z++) {
        lua_pushinteger(L, s->chaoCount[z]);
        lua_rawseti(L, -2, z + 1);
    }
    lua_setfield(L, -2, "chao");

    lua_createtable(L, NUM_COURSE_ZONES, 0);
    for (int z = 0; z < NUM_COURSE_ZONES; z++) {
        lua_pushinteger(L, s->specialKeys[z]);
        lua_rawseti(L, -2, z + 1);
    }
    lua_setfield(L, -2, "special_keys");

    lua_createtable(L, (int)ARRAY_COUNT(s->unlockedStages), 0);
    for (int z = 0; z < (int)ARRAY_COUNT(s->unlockedStages); z++) {
        lua_pushinteger(L, s->unlockedStages[z]);
        lua_rawseti(L, -2, z + 1);
    }
    lua_setfield(L, -2, "unlocked_stages");

    lua_pushinteger(L, s->collectedEmeralds);
    lua_setfield(L, -2, "collected_emeralds");
    lua_pushinteger(L, s->unlockFlags);
    lua_setfield(L, -2, "unlock_flags");
    lua_pushinteger(L, s->unk34);
    lua_setfield(L, -2, "story_flags");
    lua_pushinteger(L, s->unk36);
    lua_setfield(L, -2, "lives");

    lua_createtable(L, (int)ARRAY_COUNT(s->collectedMedals), 0);
    for (int z = 0; z < (int)ARRAY_COUNT(s->collectedMedals); z++) {
        lua_createtable(L, 4, 0);
        for (int a = 0; a < 4; a++) {
            lua_pushinteger(L, s->collectedMedals[z][a]);
            lua_rawseti(L, -2, a + 1);
        }
        lua_rawseti(L, -2, z + 1);
    }
    lua_setfield(L, -2, "collected_medals");

    lua_pushinteger(L, s->vsWins);
    lua_setfield(L, -2, "vs_wins");
    lua_pushinteger(L, s->vsLosses);
    lua_setfield(L, -2, "vs_losses");
    lua_pushinteger(L, s->vsDraws);
    lua_setfield(L, -2, "vs_draws");

    lua_createtable(L, (int)ARRAY_COUNT(s->vsRecords), 0);
    for (int i = 0; i < (int)ARRAY_COUNT(s->vsRecords); i++) {
        const VsRecords *r = &s->vsRecords[i];
        lua_createtable(L, 0, 6);
        lua_pushboolean(L, r->slotFilled ? 1 : 0);
        lua_setfield(L, -2, "slot_filled");
        lua_pushinteger(L, (lua_Integer)r->playerId);
        lua_setfield(L, -2, "player_id");
        PushGlyphName(L, r->playerName, MAX_PLAYER_NAME_LENGTH);
        lua_setfield(L, -2, "name");
        lua_pushinteger(L, r->wins);
        lua_setfield(L, -2, "wins");
        lua_pushinteger(L, r->losses);
        lua_setfield(L, -2, "losses");
        lua_pushinteger(L, r->draws);
        lua_setfield(L, -2, "draws");
        lua_rawseti(L, -2, i + 1);
    }
    lua_setfield(L, -2, "vs_records");

    lua_createtable(L, NUM_COURSE_ZONES, 0);
    for (int z = 0; z < NUM_COURSE_ZONES; z++) {
        lua_createtable(L, 4, 0);
        for (int a = 0; a < 4; a++) {
            lua_createtable(L, TIME_RECORDS_PER_COURSE, 0);
            for (int r = 0; r < TIME_RECORDS_PER_COURSE; r++) {
                const TimeRecord *tr = &s->timeRecords.table[z][a][r];
                lua_createtable(L, 0, 3);
                lua_pushinteger(L, tr->time);
                lua_setfield(L, -2, "time");
                lua_pushinteger(L, tr->character1);
                lua_setfield(L, -2, "character1");
                lua_pushinteger(L, tr->character2);
                lua_setfield(L, -2, "character2");
                lua_rawseti(L, -2, r + 1);
            }
            lua_rawseti(L, -2, a + 1);
        }
        lua_rawseti(L, -2, z + 1);
    }
    lua_setfield(L, -2, "time_records");

    lua_createtable(L, 0, 3);
    lua_pushinteger(L, s->buttonConfig.jump);
    lua_setfield(L, -2, "jump");
    lua_pushinteger(L, s->buttonConfig.attack);
    lua_setfield(L, -2, "attack");
    lua_pushinteger(L, s->buttonConfig.trick);
    lua_setfield(L, -2, "trick");
    lua_setfield(L, -2, "buttons");

    lua_pushinteger(L, s->difficulty);
    lua_setfield(L, -2, "difficulty");
    lua_pushboolean(L, s->disableTimeLimit ? 1 : 0);
    lua_setfield(L, -2, "disable_time_limit");
    lua_pushinteger(L, s->language);
    lua_setfield(L, -2, "language");
}

static lua_Integer GetIntField(lua_State *L, int tblIdx, const char *key, lua_Integer fallback)
{
    lua_getfield(L, tblIdx, key);
    lua_Integer v = lua_isnumber(L, -1) ? lua_tointeger(L, -1) : fallback;
    lua_pop(L, 1);
    return v;
}

static bool32 GetBoolField(lua_State *L, int tblIdx, const char *key, bool32 fallback)
{
    lua_getfield(L, tblIdx, key);
    bool32 v = lua_isnil(L, -1) ? fallback : (lua_toboolean(L, -1) ? TRUE : FALSE);
    lua_pop(L, 1);
    return v;
}

static void WriteFlatTableToSave(lua_State *L, int tblIdx, SaveGame *dst)
{
    tblIdx = lua_absindex(L, tblIdx);
    memset(dst, 0, sizeof(*dst));

    dst->playerId = (u32)GetIntField(L, tblIdx, "player_id", 0);
    lua_getfield(L, tblIdx, "player_name");
    ReadGlyphName(L, -1, dst->playerName, MAX_PLAYER_NAME_LENGTH);
    lua_pop(L, 1);

    dst->unlockedCharacters = (u8)GetIntField(L, tblIdx, "unlocked_characters", NEWGAME_CHARACTERS);
    dst->unlockedZones = (u8)GetIntField(L, tblIdx, "unlocked_zones", 1);
    dst->continueZone = (u8)GetIntField(L, tblIdx, "continue_zone", 0);

    lua_getfield(L, tblIdx, "chao");
    if (lua_istable(L, -1)) {
        for (int z = 0; z < NUM_COURSE_ZONES; z++) {
            lua_rawgeti(L, -1, z + 1);
            dst->chaoCount[z] = (u16)(lua_isnumber(L, -1) ? lua_tointeger(L, -1) : 0);
            lua_pop(L, 1);
        }
    }
    lua_pop(L, 1);

    lua_getfield(L, tblIdx, "special_keys");
    if (lua_istable(L, -1)) {
        for (int z = 0; z < NUM_COURSE_ZONES; z++) {
            lua_rawgeti(L, -1, z + 1);
            dst->specialKeys[z] = (u8)(lua_isnumber(L, -1) ? lua_tointeger(L, -1) : 0);
            lua_pop(L, 1);
        }
    }
    lua_pop(L, 1);

    lua_getfield(L, tblIdx, "unlocked_stages");
    if (lua_istable(L, -1)) {
        for (int z = 0; z < (int)ARRAY_COUNT(dst->unlockedStages); z++) {
            lua_rawgeti(L, -1, z + 1);
            dst->unlockedStages[z] = (u8)(lua_isnumber(L, -1) ? lua_tointeger(L, -1) : 0);
            lua_pop(L, 1);
        }
    }
    lua_pop(L, 1);

    dst->collectedEmeralds = (u8)GetIntField(L, tblIdx, "collected_emeralds", 0);
    dst->unlockFlags = (u8)GetIntField(L, tblIdx, "unlock_flags", 0);
    dst->unk34 = (u16)GetIntField(L, tblIdx, "story_flags", 0);
    dst->unk36 = (u8)GetIntField(L, tblIdx, "lives", 2);

    lua_getfield(L, tblIdx, "collected_medals");
    if (lua_istable(L, -1)) {
        for (int z = 0; z < (int)ARRAY_COUNT(dst->collectedMedals); z++) {
            lua_rawgeti(L, -1, z + 1);
            if (lua_istable(L, -1)) {
                for (int a = 0; a < 4; a++) {
                    lua_rawgeti(L, -1, a + 1);
                    dst->collectedMedals[z][a] = (u8)(lua_isnumber(L, -1) ? lua_tointeger(L, -1) : 0);
                    lua_pop(L, 1);
                }
            }
            lua_pop(L, 1);
        }
    }
    lua_pop(L, 1);

    dst->vsWins = (u8)GetIntField(L, tblIdx, "vs_wins", 0);
    dst->vsLosses = (u8)GetIntField(L, tblIdx, "vs_losses", 0);
    dst->vsDraws = (u8)GetIntField(L, tblIdx, "vs_draws", 0);

    lua_getfield(L, tblIdx, "vs_records");
    if (lua_istable(L, -1)) {
        for (int i = 0; i < (int)ARRAY_COUNT(dst->vsRecords); i++) {
            lua_rawgeti(L, -1, i + 1);
            if (lua_istable(L, -1)) {
                VsRecords *r = &dst->vsRecords[i];
                r->slotFilled = GetBoolField(L, -1, "slot_filled", FALSE) ? TRUE : FALSE;
                r->playerId = (u32)GetIntField(L, -1, "player_id", 0);
                r->wins = (u8)GetIntField(L, -1, "wins", 0);
                r->losses = (u8)GetIntField(L, -1, "losses", 0);
                r->draws = (u8)GetIntField(L, -1, "draws", 0);
                lua_getfield(L, -1, "name");
                ReadGlyphName(L, -1, r->playerName, MAX_PLAYER_NAME_LENGTH);
                lua_pop(L, 1);
            }
            lua_pop(L, 1);
        }
    }
    lua_pop(L, 1);

    lua_getfield(L, tblIdx, "time_records");
    for (int z = 0; z < NUM_COURSE_ZONES; z++) {
        for (int a = 0; a < 4; a++) {
            for (int r = 0; r < TIME_RECORDS_PER_COURSE; r++) {
                dst->timeRecords.table[z][a][r].time = MAX_COURSE_TIME;
                dst->timeRecords.table[z][a][r].character1 = PLAYERCHAR_NONE;
                dst->timeRecords.table[z][a][r].character2 = PLAYERCHAR_NONE;
            }
        }
    }
    if (lua_istable(L, -1)) {
        for (int z = 0; z < NUM_COURSE_ZONES; z++) {
            lua_rawgeti(L, -1, z + 1);
            if (lua_istable(L, -1)) {
                for (int a = 0; a < 4; a++) {
                    lua_rawgeti(L, -1, a + 1);
                    if (lua_istable(L, -1)) {
                        for (int r = 0; r < TIME_RECORDS_PER_COURSE; r++) {
                            lua_rawgeti(L, -1, r + 1);
                            if (lua_istable(L, -1)) {
                                TimeRecord *tr = &dst->timeRecords.table[z][a][r];
                                tr->time = (u16)GetIntField(L, -1, "time", MAX_COURSE_TIME);
                                tr->character1 = (u8)GetIntField(L, -1, "character1", PLAYERCHAR_NONE);
                                tr->character2 = (u8)GetIntField(L, -1, "character2", PLAYERCHAR_NONE);
                            }
                            lua_pop(L, 1);
                        }
                    }
                    lua_pop(L, 1);
                }
            }
            lua_pop(L, 1);
        }
    }
    lua_pop(L, 1);

    dst->buttonConfig.jump = A_BUTTON;
    dst->buttonConfig.attack = B_BUTTON;
    dst->buttonConfig.trick = R_BUTTON;
    lua_getfield(L, tblIdx, "buttons");
    if (lua_istable(L, -1)) {
        dst->buttonConfig.jump = (u16)GetIntField(L, -1, "jump", A_BUTTON);
        dst->buttonConfig.attack = (u16)GetIntField(L, -1, "attack", B_BUTTON);
        dst->buttonConfig.trick = (u16)GetIntField(L, -1, "trick", R_BUTTON);
    }
    lua_pop(L, 1);

    dst->difficulty = (u8)GetIntField(L, tblIdx, "difficulty", DIFFICULTY_NORMAL);
    dst->disableTimeLimit = GetBoolField(L, tblIdx, "disable_time_limit", FALSE) ? TRUE : FALSE;
    dst->language = (u8)GetIntField(L, tblIdx, "language", 1);
}

/* Computes a sparse delta table of fields that differ between `sLastProjectedMirror` and `LOADED_SAVE`.
 * Returns TRUE and pushes the delta table on stack, or returns FALSE pushing nothing. */
static bool32 PushCDeltaTableIfChanged(lua_State *L)
{
    if (!sHasMirrorBaseline) {
        return FALSE;
    }
    const SaveGame *cur = LOADED_SAVE;
    const SaveGame *old = &sLastProjectedMirror;
    if (memcmp(cur, old, sizeof(SaveGame)) == 0) {
        return FALSE;
    }

    bool32 any = FALSE;
    lua_newtable(L);

    if (cur->playerId != old->playerId) {
        lua_pushinteger(L, (lua_Integer)cur->playerId);
        lua_setfield(L, -2, "player_id");
        any = TRUE;
    }
    if (memcmp(cur->playerName, old->playerName, sizeof(cur->playerName)) != 0) {
        PushGlyphName(L, cur->playerName, MAX_PLAYER_NAME_LENGTH);
        lua_setfield(L, -2, "player_name");
        any = TRUE;
    }
    if (cur->unlockedCharacters != old->unlockedCharacters) {
        lua_pushinteger(L, cur->unlockedCharacters);
        lua_setfield(L, -2, "unlocked_characters");
        any = TRUE;
    }
    if (cur->unlockedZones != old->unlockedZones) {
        lua_pushinteger(L, cur->unlockedZones);
        lua_setfield(L, -2, "unlocked_zones");
        any = TRUE;
    }
    if (cur->continueZone != old->continueZone) {
        lua_pushinteger(L, cur->continueZone);
        lua_setfield(L, -2, "continue_zone");
        any = TRUE;
    }

    if (memcmp(cur->chaoCount, old->chaoCount, sizeof(cur->chaoCount)) != 0) {
        lua_newtable(L);
        for (int z = 0; z < NUM_COURSE_ZONES; z++) {
            if (cur->chaoCount[z] != old->chaoCount[z]) {
                lua_pushinteger(L, cur->chaoCount[z]);
                lua_rawseti(L, -2, z);
            }
        }
        lua_setfield(L, -2, "chao");
        any = TRUE;
    }
    if (memcmp(cur->specialKeys, old->specialKeys, sizeof(cur->specialKeys)) != 0) {
        lua_newtable(L);
        for (int z = 0; z < NUM_COURSE_ZONES; z++) {
            if (cur->specialKeys[z] != old->specialKeys[z]) {
                lua_pushinteger(L, cur->specialKeys[z]);
                lua_rawseti(L, -2, z);
            }
        }
        lua_setfield(L, -2, "special_keys");
        any = TRUE;
    }
    if (memcmp(cur->unlockedStages, old->unlockedStages, sizeof(cur->unlockedStages)) != 0) {
        lua_newtable(L);
        for (int z = 0; z < (int)ARRAY_COUNT(cur->unlockedStages); z++) {
            if (cur->unlockedStages[z] != old->unlockedStages[z]) {
                lua_pushinteger(L, cur->unlockedStages[z]);
                lua_rawseti(L, -2, z);
            }
        }
        lua_setfield(L, -2, "unlocked_stages");
        any = TRUE;
    }
    if (memcmp(cur->collectedMedals, old->collectedMedals, sizeof(cur->collectedMedals)) != 0) {
        lua_newtable(L);
        for (int z = 0; z < (int)ARRAY_COUNT(cur->collectedMedals); z++) {
            for (int a = 0; a < 4; a++) {
                if (cur->collectedMedals[z][a] != old->collectedMedals[z][a]) {
                    char key[16];
                    snprintf(key, sizeof(key), "%d:%d", z, a);
                    lua_pushinteger(L, cur->collectedMedals[z][a]);
                    lua_setfield(L, -2, key);
                }
            }
        }
        lua_setfield(L, -2, "collected_medals");
        any = TRUE;
    }

    if (cur->collectedEmeralds != old->collectedEmeralds) {
        lua_pushinteger(L, cur->collectedEmeralds);
        lua_setfield(L, -2, "collected_emeralds");
        any = TRUE;
    }
    if (cur->unlockFlags != old->unlockFlags) {
        lua_pushinteger(L, cur->unlockFlags);
        lua_setfield(L, -2, "unlock_flags");
        any = TRUE;
    }
    if (cur->unk34 != old->unk34) {
        lua_pushinteger(L, cur->unk34);
        lua_setfield(L, -2, "story_flags");
        any = TRUE;
    }
    if (cur->unk36 != old->unk36) {
        lua_pushinteger(L, cur->unk36);
        lua_setfield(L, -2, "lives");
        any = TRUE;
    }
    if (cur->vsWins != old->vsWins) {
        lua_pushinteger(L, cur->vsWins);
        lua_setfield(L, -2, "vs_wins");
        any = TRUE;
    }
    if (cur->vsLosses != old->vsLosses) {
        lua_pushinteger(L, cur->vsLosses);
        lua_setfield(L, -2, "vs_losses");
        any = TRUE;
    }
    if (cur->vsDraws != old->vsDraws) {
        lua_pushinteger(L, cur->vsDraws);
        lua_setfield(L, -2, "vs_draws");
        any = TRUE;
    }

    if (memcmp(cur->vsRecords, old->vsRecords, sizeof(cur->vsRecords)) != 0) {
        lua_newtable(L);
        for (int i = 0; i < (int)ARRAY_COUNT(cur->vsRecords); i++) {
            if (memcmp(&cur->vsRecords[i], &old->vsRecords[i], sizeof(VsRecords)) != 0) {
                const VsRecords *r = &cur->vsRecords[i];
                lua_createtable(L, 0, 6);
                lua_pushboolean(L, r->slotFilled ? 1 : 0);
                lua_setfield(L, -2, "slot_filled");
                lua_pushinteger(L, (lua_Integer)r->playerId);
                lua_setfield(L, -2, "player_id");
                PushGlyphName(L, r->playerName, MAX_PLAYER_NAME_LENGTH);
                lua_setfield(L, -2, "name");
                lua_pushinteger(L, r->wins);
                lua_setfield(L, -2, "wins");
                lua_pushinteger(L, r->losses);
                lua_setfield(L, -2, "losses");
                lua_pushinteger(L, r->draws);
                lua_setfield(L, -2, "draws");
                lua_rawseti(L, -2, i + 1);
            }
        }
        lua_setfield(L, -2, "vs_records");
        any = TRUE;
    }

    if (memcmp(&cur->timeRecords, &old->timeRecords, sizeof(cur->timeRecords)) != 0) {
        lua_newtable(L);
        for (int z = 0; z < NUM_COURSE_ZONES; z++) {
            for (int a = 0; a < 4; a++) {
                for (int r = 0; r < TIME_RECORDS_PER_COURSE; r++) {
                    const TimeRecord *ct = &cur->timeRecords.table[z][a][r];
                    const TimeRecord *ot = &old->timeRecords.table[z][a][r];
                    if (ct->time != ot->time || ct->character1 != ot->character1 || ct->character2 != ot->character2) {
                        char key[24];
                        snprintf(key, sizeof(key), "%d:%d:%d", z, a, r);
                        lua_createtable(L, 0, 3);
                        lua_pushinteger(L, ct->time);
                        lua_setfield(L, -2, "time");
                        lua_pushinteger(L, ct->character1);
                        lua_setfield(L, -2, "character1");
                        lua_pushinteger(L, ct->character2);
                        lua_setfield(L, -2, "character2");
                        lua_setfield(L, -2, key);
                    }
                }
            }
        }
        lua_setfield(L, -2, "time_records");
        any = TRUE;
    }

    if (cur->buttonConfig.jump != old->buttonConfig.jump || cur->buttonConfig.attack != old->buttonConfig.attack
        || cur->buttonConfig.trick != old->buttonConfig.trick) {
        lua_createtable(L, 0, 3);
        lua_pushinteger(L, cur->buttonConfig.jump);
        lua_setfield(L, -2, "jump");
        lua_pushinteger(L, cur->buttonConfig.attack);
        lua_setfield(L, -2, "attack");
        lua_pushinteger(L, cur->buttonConfig.trick);
        lua_setfield(L, -2, "trick");
        lua_setfield(L, -2, "buttons");
        any = TRUE;
    }
    if (cur->difficulty != old->difficulty) {
        lua_pushinteger(L, cur->difficulty);
        lua_setfield(L, -2, "difficulty");
        any = TRUE;
    }
    if (cur->disableTimeLimit != old->disableTimeLimit) {
        lua_pushboolean(L, cur->disableTimeLimit ? 1 : 0);
        lua_setfield(L, -2, "disable_time_limit");
        any = TRUE;
    }
    if (cur->language != old->language) {
        lua_pushinteger(L, cur->language);
        lua_setfield(L, -2, "language");
        any = TRUE;
    }

    if (!any) {
        lua_pop(L, 1);
        return FALSE;
    }
    return TRUE;
}

/* ============================== Sandboxed Pure-Data Lua Loader ============================== */

typedef struct {
    size_t used;
} SaveDataMem;

static void *SaveDataAlloc(void *ud, void *ptr, size_t osize, size_t nsize)
{
    SaveDataMem *m = (SaveDataMem *)ud;
    size_t oldSz = (ptr != NULL) ? osize : 0;
    if (nsize == 0) {
        if (m->used >= oldSz) {
            m->used -= oldSz;
        }
        free(ptr);
        return NULL;
    }
    if (nsize > oldSz && (m->used + (nsize - oldSz)) > SAVE_DATA_MEM_CAP) {
        return NULL;
    }
    void *next = realloc(ptr, nsize);
    if (next != NULL) {
        m->used = m->used - oldSz + nsize;
    }
    return next;
}

static void SaveDataStepLimit(lua_State *L, lua_Debug *ar)
{
    (void)ar;
    luaL_error(L, "save file exceeded instruction limit");
}

static bool32 CopyDataValue(lua_State *src, int srcIdx, lua_State *dst, int depth, char *err, size_t errSize)
{
    srcIdx = lua_absindex(src, srcIdx);
    switch (lua_type(src, srcIdx)) {
        case LUA_TNIL:
            lua_pushnil(dst);
            return TRUE;
        case LUA_TBOOLEAN:
            lua_pushboolean(dst, lua_toboolean(src, srcIdx));
            return TRUE;
        case LUA_TNUMBER: {
            if (lua_isinteger(src, srcIdx)) {
                lua_pushinteger(dst, lua_tointeger(src, srcIdx));
            } else {
                lua_Number n = lua_tonumber(src, srcIdx);
                if (!isfinite((double)n)) {
                    snprintf(err, errSize, "save data contains NaN or infinity");
                    return FALSE;
                }
                lua_pushnumber(dst, n);
            }
            return TRUE;
        }
        case LUA_TSTRING: {
            size_t len = 0;
            const char *s = lua_tolstring(src, srcIdx, &len);
            lua_pushlstring(dst, s, len);
            return TRUE;
        }
        case LUA_TTABLE: {
            if (depth > SAVE_DATA_MAX_DEPTH) {
                snprintf(err, errSize, "save table nested too deeply (max %d)", SAVE_DATA_MAX_DEPTH);
                return FALSE;
            }
            if (lua_getmetatable(src, srcIdx)) {
                lua_pop(src, 1);
                snprintf(err, errSize, "save data tables cannot carry metatables");
                return FALSE;
            }
            lua_newtable(dst);
            lua_pushnil(src);
            while (lua_next(src, srcIdx) != 0) {
                int kt = lua_type(src, -2);
                if (kt != LUA_TSTRING && kt != LUA_TNUMBER) {
                    lua_pop(src, 2);
                    lua_pop(dst, 1);
                    snprintf(err, errSize, "unsupported save key type '%s'", lua_typename(src, kt));
                    return FALSE;
                }
                if (!CopyDataValue(src, -2, dst, depth + 1, err, errSize)) {
                    lua_pop(src, 2);
                    lua_pop(dst, 1);
                    return FALSE;
                }
                if (!CopyDataValue(src, -1, dst, depth + 1, err, errSize)) {
                    lua_pop(src, 2);
                    lua_pop(dst, 2);
                    return FALSE;
                }
                lua_rawset(dst, -3);
                lua_pop(src, 1);
            }
            return TRUE;
        }
        default:
            snprintf(err, errSize, "unsupported value type '%s' in save file", lua_typename(src, lua_type(src, srcIdx)));
            return FALSE;
    }
}

/* ============================== Private _save_io C Primitives ============================== */

static int Io_ReadFile(lua_State *L)
{
    const char *campaign = luaL_checkstring(L, 1);
    int slot = (int)luaL_checkinteger(L, 2);
    const char *ext = luaL_optstring(L, 3, ".lua");
    char file[1280];
    if (!BuildSaveSlotPath(campaign, slot, ext, NULL, 0, file, sizeof(file))) {
        lua_pushnil(L);
        return 1;
    }
    size_t sz = 0;
    u8 *data = ModUtil_ReadFile(file, &sz);
    if (data == NULL) {
        lua_pushnil(L);
        return 1;
    }
    lua_pushlstring(L, (const char *)data, sz);
    free(data);
    return 1;
}

static int Io_WriteFile(lua_State *L)
{
    const char *campaign = luaL_checkstring(L, 1);
    int slot = (int)luaL_checkinteger(L, 2);
    const char *ext = luaL_optstring(L, 3, ".lua");
    size_t contentLen = 0;
    const char *content = luaL_checklstring(L, 4, &contentLen);
    char savesRoot[1024], dir[1200], file[1280], tmpFile[1300];
    if (!BuildSaveSlotPath(campaign, slot, ext, dir, sizeof(dir), file, sizeof(file))) {
        lua_pushboolean(L, 0);
        return 1;
    }
    Platform_BuildPrefFilePath(savesRoot, sizeof(savesRoot), "saves");
    Platform_EnsureDir(savesRoot);
    Platform_EnsureDir(dir);
    snprintf(tmpFile, sizeof(tmpFile), "%s.tmp", file);

    FILE *f = fopen(tmpFile, "wb");
    if (f == NULL) {
        lua_pushboolean(L, 0);
        return 1;
    }
    bool32 ok = (contentLen == 0 || fwrite(content, 1, contentLen, f) == contentLen);
    if (ok && fflush(f) != 0) {
        ok = FALSE;
    }
    if (fclose(f) != 0) {
        ok = FALSE;
    }
    if (!ok) {
        Platform_RemoveFile(tmpFile);
        lua_pushboolean(L, 0);
        return 1;
    }
    if (rename(tmpFile, file) != 0) {
        Platform_RemoveFile(tmpFile);
        lua_pushboolean(L, 0);
        return 1;
    }
    lua_pushboolean(L, 1);
    return 1;
}

static int Io_Exists(lua_State *L)
{
    const char *campaign = luaL_checkstring(L, 1);
    int slot = (int)luaL_checkinteger(L, 2);
    const char *ext = luaL_optstring(L, 3, ".lua");
    char file[1280];
    if (!BuildSaveSlotPath(campaign, slot, ext, NULL, 0, file, sizeof(file))) {
        lua_pushboolean(L, 0);
        return 1;
    }
    lua_pushboolean(L, Platform_FileExists(file) ? 1 : 0);
    return 1;
}

static int Io_RemoveFile(lua_State *L)
{
    const char *campaign = luaL_checkstring(L, 1);
    int slot = (int)luaL_checkinteger(L, 2);
    const char *ext = luaL_optstring(L, 3, ".lua");
    char file[1280];
    if (!BuildSaveSlotPath(campaign, slot, ext, NULL, 0, file, sizeof(file))) {
        lua_pushboolean(L, 0);
        return 1;
    }
    lua_pushboolean(L, Platform_RemoveFile(file) ? 1 : 0);
    return 1;
}

typedef struct {
    char **names;
    int count;
    int cap;
} StrListCtx;

static void AddStrToList(StrListCtx *ctx, const char *s)
{
    if (ctx->count == ctx->cap) {
        int nextCap = ctx->cap ? ctx->cap * 2 : 8;
        char **grown = (char **)realloc(ctx->names, (size_t)nextCap * sizeof(char *));
        if (grown == NULL) {
            return;
        }
        ctx->names = grown;
        ctx->cap = nextCap;
    }
    size_t n = strlen(s);
    char *copy = (char *)malloc(n + 1);
    if (copy == NULL) {
        return;
    }
    memcpy(copy, s, n + 1);
    ctx->names[ctx->count++] = copy;
}

static int CmpStrPtrs(const void *a, const void *b)
{
    return strcmp(*(const char *const *)a, *(const char *const *)b);
}

static void ListCampaignsCb(const char *name, bool32 isDir, void *user)
{
    if (isDir && name[0] != '.') {
        AddStrToList((StrListCtx *)user, name);
    }
}

static int Io_ListCampaigns(lua_State *L)
{
    char savesRoot[1024];
    Platform_BuildPrefFilePath(savesRoot, sizeof(savesRoot), "saves");
    StrListCtx ctx = { NULL, 0, 0 };
    Platform_ListDir(savesRoot, ListCampaignsCb, &ctx);
    if (ctx.count > 1) {
        qsort(ctx.names, (size_t)ctx.count, sizeof(char *), CmpStrPtrs);
    }
    lua_createtable(L, ctx.count, 0);
    for (int i = 0; i < ctx.count; i++) {
        lua_pushstring(L, ctx.names[i]);
        lua_rawseti(L, -2, i + 1);
        free(ctx.names[i]);
    }
    free(ctx.names);
    return 1;
}

typedef struct {
    const char *ext;
    int *slots;
    int count;
    int cap;
} SlotListCtx;

static int CmpInts(const void *a, const void *b)
{
    int ia = *(const int *)a;
    int ib = *(const int *)b;
    return (ia > ib) - (ia < ib);
}

static void ListSlotsCb(const char *name, bool32 isDir, void *user)
{
    SlotListCtx *ctx = (SlotListCtx *)user;
    if (isDir || strncmp(name, "slot_", 5) != 0) {
        return;
    }
    const char *numStart = name + 5;
    char *endPtr = NULL;
    long val = strtol(numStart, &endPtr, 10);
    if (endPtr == numStart || endPtr == NULL || strcmp(endPtr, ctx->ext) != 0 || val < 0 || val > 999) {
        return;
    }
    if (ctx->count == ctx->cap) {
        int nextCap = ctx->cap ? ctx->cap * 2 : 8;
        int *grown = (int *)realloc(ctx->slots, (size_t)nextCap * sizeof(int));
        if (grown == NULL) {
            return;
        }
        ctx->slots = grown;
        ctx->cap = nextCap;
    }
    ctx->slots[ctx->count++] = (int)val;
}

static int Io_ListSlots(lua_State *L)
{
    const char *campaign = luaL_checkstring(L, 1);
    const char *ext = luaL_optstring(L, 2, ".lua");
    char dir[1200];
    if (!BuildSaveSlotPath(campaign, 0, ext, dir, sizeof(dir), NULL, 0)) {
        lua_newtable(L);
        return 1;
    }
    SlotListCtx ctx = { ext, NULL, 0, 0 };
    Platform_ListDir(dir, ListSlotsCb, &ctx);
    if (ctx.count > 1) {
        qsort(ctx.slots, (size_t)ctx.count, sizeof(int), CmpInts);
    }
    lua_createtable(L, ctx.count, 0);
    for (int i = 0; i < ctx.count; i++) {
        lua_pushinteger(L, ctx.slots[i]);
        lua_rawseti(L, -2, i + 1);
    }
    free(ctx.slots);
    return 1;
}

static int Io_LoadLuaData(lua_State *L)
{
    size_t len = 0;
    const char *text = luaL_checklstring(L, 1, &len);
    const char *chunkName = luaL_optstring(L, 2, "save.lua");

    SaveDataMem mem = { 0 };
    lua_State *tmp = lua_newstate(SaveDataAlloc, &mem);
    if (tmp == NULL) {
        lua_pushnil(L);
        lua_pushstring(L, "out of memory creating save loader VM");
        return 2;
    }

    char chunk[256];
    snprintf(chunk, sizeof(chunk), "@%s", chunkName);
    /* Strictly text-only ("t"): rejects binary bytecode chunks immediately. */
    if (luaL_loadbufferx(tmp, text, len, chunk, "t") != LUA_OK) {
        const char *msg = lua_tostring(tmp, -1);
        lua_pushnil(L);
        lua_pushstring(L, msg ? msg : "syntax error in save file");
        lua_close(tmp);
        return 2;
    }

    /* Empty _ENV with zero globals / zero stdlibs. */
    lua_newtable(tmp);
    lua_setupvalue(tmp, -2, 1);

    lua_sethook(tmp, SaveDataStepLimit, LUA_MASKCOUNT, SAVE_DATA_STEP_CAP);
    if (lua_pcall(tmp, 0, 1, 0) != LUA_OK) {
        const char *msg = lua_tostring(tmp, -1);
        lua_pushnil(L);
        lua_pushstring(L, msg ? msg : "runtime error evaluating save file");
        lua_close(tmp);
        return 2;
    }

    if (!lua_istable(tmp, -1)) {
        lua_pushnil(L);
        lua_pushstring(L, "save file must return a Lua table (return { ... })");
        lua_close(tmp);
        return 2;
    }

    char err[256];
    err[0] = '\0';
    if (!CopyDataValue(tmp, -1, L, 0, err, sizeof(err))) {
        lua_pushnil(L);
        lua_pushstring(L, err[0] ? err : "invalid save data");
        lua_close(tmp);
        return 2;
    }
    lua_close(tmp);
    return 1;
}

static int Io_HasLegacyGba(lua_State *L)
{
    lua_pushboolean(L, ReadLegacyGbaSaveFile(NULL) ? 1 : 0);
    return 1;
}

static int Io_ReadLegacyGba(lua_State *L)
{
    SaveGame tmp;
    if (!ReadLegacyGbaSaveFile(&tmp)) {
        lua_pushnil(L);
        return 1;
    }
    PushCMirrorTable(L, &tmp);
    return 1;
}

static int Io_ReadLegacyJson(lua_State *L)
{
    const char *which = luaL_checkstring(L, 1);
    char path[1280];
    if (strcmp(which, "modsave") == 0) {
        Platform_BuildPrefFilePath(path, sizeof(path), "sa3.modsave.json");
    } else if (strcmp(which, "characters") == 0) {
        char dir[1024];
        Platform_BuildPrefFilePath(dir, sizeof(dir), "mod_data");
        snprintf(path, sizeof(path), "%s/characters.json", dir);
    } else if (strcmp(which, "store") == 0) {
        const char *campaign = luaL_optstring(L, 2, "vanilla");
        int slot = (int)luaL_optinteger(L, 3, 0);
        if (!BuildSaveSlotPath(campaign, slot, ".json", NULL, 0, path, sizeof(path))) {
            lua_pushnil(L);
            return 1;
        }
    } else {
        lua_pushnil(L);
        return 1;
    }

    JsonValue *root = Json_ParseFile(path);
    if (root == NULL || root->type != JSON_OBJECT) {
        Json_Free(root);
        lua_pushnil(L);
        return 1;
    }
    ModLuaApi_PushJson(L, root);
    Json_Free(root);
    return 1;
}

static int Io_WriteCMirror(lua_State *L)
{
    int instId = (int)luaL_checkinteger(L, 1);
    luaL_checktype(L, 2, LUA_TTABLE);
    SaveGame *dst = ResolveTargetForInstId(instId);
    if (dst == NULL) {
        return 0;
    }
    WriteFlatTableToSave(L, 2, dst);
    if (dst == LOADED_SAVE) {
        sLastProjectedMirror = *LOADED_SAVE;
        sHasMirrorBaseline = TRUE;
    }
    return 0;
}

static int Io_SyncCDelta(lua_State *L)
{
    if (!PushCDeltaTableIfChanged(L)) {
        lua_pushnil(L);
    }
    return 1;
}

static int Io_SyncCharUnlocks(lua_State *L)
{
    luaL_checktype(L, 1, LUA_TTABLE);
    int count = ModChar_GetCount();
    lua_Integer n = luaL_len(L, 1);
    for (int i = 0; i < count; i++) {
        const ModCharDef *def = ModChar_Get(i);
        if (def == NULL || def->id[0] == '\0') {
            continue;
        }
        bool32 present = FALSE;
        for (lua_Integer k = 1; k <= n; k++) {
            lua_rawgeti(L, 1, k);
            const char *s = lua_tostring(L, -1);
            if (s != NULL && strcmp(s, def->id) == 0) {
                present = TRUE;
            }
            lua_pop(L, 1);
            if (present) {
                break;
            }
        }
        if (i < NUM_CHARACTERS) {
            ModChar_SetUnlockedState(i, present);
        } else {
            ModChar_SetUnlockedState(i, (def->defaultUnlocked || present) ? TRUE : FALSE);
        }
    }
    return 0;
}

static int Io_DenyInAudioScope(lua_State *L)
{
    const char *what = luaL_optstring(L, 1, "sa3.save");
    ModLua_DenyInAudioScope(L, what);
    return 0;
}

static int Io_IsLoadingMods(lua_State *L)
{
    lua_pushboolean(L, ModLimits_Frozen() ? 0 : 1);
    return 1;
}

static int Io_CurrentModId(lua_State *L)
{
    int m = ModLua_CurrentMod();
    lua_pushstring(L, (m >= 0) ? ModLua_ModId(m) : "vanilla");
    return 1;
}

static int Io_LogError(lua_State *L)
{
    const char *msg = luaL_checkstring(L, 1);
    ModLua_LogLevel(-1, MOD_LOG_ERROR, "[save] %s", msg);
    return 0;
}

static int Io_CharCount(lua_State *L)
{
    lua_pushinteger(L, ModChar_GetCount());
    return 1;
}

static int Io_CharIdFromIndex(lua_State *L)
{
    int idx = (int)luaL_checkinteger(L, 1);
    const char *s = RosterIdToString((u16)idx);
    if (s[0] == '\0') {
        lua_pushnil(L);
    } else {
        lua_pushstring(L, s);
    }
    return 1;
}

static int Io_CharIndexFromId(lua_State *L)
{
    const char *id = luaL_checkstring(L, 1);
    int idx = ModChar_Find(id);
    if (idx < 0) {
        lua_pushnil(L);
    } else {
        lua_pushinteger(L, idx);
    }
    return 1;
}

static int Io_SetStageDifficulty(lua_State *L)
{
    gStageData.difficulty = (u8)luaL_checkinteger(L, 1);
    return 0;
}

static int Io_SyncLanguage(lua_State *L)
{
    const char *code = lua_isstring(L, 1) ? lua_tostring(L, 1) : NULL;
    int slot = (int)luaL_optinteger(L, 2, 1);
    if (slot < 0 || slot > 5) {
        slot = 1;
    }
    if (code != NULL && code[0] != '\0' && ModLanguages_SetCurrent(code)) {
        return 0;
    }
    ModLanguages_SyncFromSlot((u8)slot);
    return 0;
}

static int Io_CheckSaveProxy(lua_State *L)
{
    SaveProxy *sp = (SaveProxy *)luaL_testudata(L, 1, MT_SAVE);
    if (sp == NULL) {
        lua_pushnil(L);
        return 1;
    }
    if (sp->instId != 0 && sp->generation != sSaveGeneration) {
        return luaL_error(L, "this save object is only valid inside the hook that received it; use sa3.save instead");
    }
    lua_pushinteger(L, sp->instId);
    return 1;
}

static int Io_FireEvent(lua_State *L)
{
    const char *event = luaL_checkstring(L, 1);
    bool32 hasInst = !lua_isnoneornil(L, 2);
    int instId = hasInst ? (int)luaL_checkinteger(L, 2) : 0;
    bool32 hasMeta = !lua_isnoneornil(L, 3);

    SaveGame *target = hasInst ? ResolveTargetForInstId(instId) : NULL;
    int prevInst = sActiveHookInstId;
    SaveGame *prevTarget = sActiveHookTarget;
    sActiveHookInstId = instId;
    sActiveHookTarget = target;

    bool32 result = FALSE;
    if (strcmp(event, "boot_save") == 0) {
        bool32 changed = FALSE;
        if (ModLua_HasHooks("boot_save") && ModLua_Fire("boot_save", "S>b", target, &changed) && changed) {
            result = TRUE;
        }
        ModSave_EndSaveScope();
    } else if (strcmp(event, "new_game") == 0) {
        if (ModLua_HasHooks("new_game")) {
            ModLua_Fire("new_game", "S", target);
            result = TRUE;
        }
        ModSave_EndSaveScope();
    } else if (strcmp(event, "save_delete") == 0) {
        if (ModLua_HasHooks("save_delete")) {
            if (hasMeta) {
                lua_pushvalue(L, 3);
                int metaRef = luaL_ref(L, LUA_REGISTRYINDEX);
                ModLua_Fire("save_delete", "R", metaRef);
                luaL_unref(L, LUA_REGISTRYINDEX, metaRef);
            } else {
                ModLua_Fire("save_delete", "");
            }
            result = TRUE;
        }
    } else {
        /* save_load / save_write: (save, meta) */
        if (ModLua_HasHooks(event)) {
            if (hasMeta) {
                lua_pushvalue(L, 3);
                int metaRef = luaL_ref(L, LUA_REGISTRYINDEX);
                ModLua_Fire(event, "SR", target, metaRef);
                luaL_unref(L, LUA_REGISTRYINDEX, metaRef);
            } else {
                ModLua_Fire(event, "S", target);
            }
            result = TRUE;
        }
        ModSave_EndSaveScope();
    }

    sActiveHookInstId = prevInst;
    sActiveHookTarget = prevTarget;
    lua_pushboolean(L, result ? 1 : 0);
    return 1;
}

static void PushIoBridgeTable(lua_State *L)
{
    static const luaL_Reg kIoFuncs[] = {
        { "read_file", Io_ReadFile },
        { "write_file", Io_WriteFile },
        { "exists", Io_Exists },
        { "remove_file", Io_RemoveFile },
        { "list_campaigns", Io_ListCampaigns },
        { "list_slots", Io_ListSlots },
        { "load_lua_data", Io_LoadLuaData },
        { "has_legacy_gba", Io_HasLegacyGba },
        { "read_legacy_gba", Io_ReadLegacyGba },
        { "read_legacy_json", Io_ReadLegacyJson },
        { "write_c_mirror", Io_WriteCMirror },
        { "sync_c_delta", Io_SyncCDelta },
        { "sync_char_unlocks", Io_SyncCharUnlocks },
        { "deny_in_audio_scope", Io_DenyInAudioScope },
        { "is_loading_mods", Io_IsLoadingMods },
        { "current_mod_id", Io_CurrentModId },
        { "log_error", Io_LogError },
        { "char_count", Io_CharCount },
        { "char_id_from_index", Io_CharIdFromIndex },
        { "char_index_from_id", Io_CharIndexFromId },
        { "set_stage_difficulty", Io_SetStageDifficulty },
        { "sync_language", Io_SyncLanguage },
        { "check_save_proxy", Io_CheckSaveProxy },
        { "fire_event", Io_FireEvent },
        { NULL, NULL },
    };
    luaL_newlib(L, kIoFuncs);
}

/* ============================== MT_SAVE Proxy Metamethods ============================== */

static SaveProxy *CheckProxy(lua_State *L, int idx)
{
    SaveProxy *sp = (SaveProxy *)luaL_checkudata(L, idx, MT_SAVE);
    if (sp->instId != 0 && sp->generation != sSaveGeneration) {
        luaL_error(L, "this save object is only valid inside the hook that received it; use sa3.save instead");
    }
    return sp;
}

static int SaveProxy_Index(lua_State *L)
{
    SaveProxy *sp = CheckProxy(L, 1);
    const char *key = luaL_checkstring(L, 2);
    if (!PushBridgeFn(L, "proxy_get")) {
        lua_pushnil(L);
        return 1;
    }
    lua_pushinteger(L, sp->instId);
    lua_pushstring(L, key);
    lua_call(L, 2, 1);
    return 1;
}

static int SaveProxy_NewIndex(lua_State *L)
{
    ModLua_DenyInAudioScope(L, "a write to a save field");
    SaveProxy *sp = CheckProxy(L, 1);
    const char *key = luaL_checkstring(L, 2);
    if (!PushBridgeFn(L, "proxy_set")) {
        return luaL_error(L, "save runtime not initialized");
    }
    lua_pushinteger(L, sp->instId);
    lua_pushstring(L, key);
    lua_pushvalue(L, 3);
    lua_call(L, 3, 0);
    return 0;
}

static int SaveProxy_Eq(lua_State *L)
{
    SaveProxy *a = (SaveProxy *)luaL_testudata(L, 1, MT_SAVE);
    SaveProxy *b = (SaveProxy *)luaL_testudata(L, 2, MT_SAVE);
    lua_pushboolean(
        L, (a != NULL && b != NULL && a->instId == b->instId && a->generation == b->generation && a->isStoreAlias == b->isStoreAlias) ? 1 : 0);
    return 1;
}

/* ============================== Public Lua VM Lifecycle ============================== */

void ModSave_Install(struct lua_State *L)
{
    /* stack top: plain `sa3` table */
    luaL_newmetatable(L, MT_SAVE);
    lua_pushcfunction(L, SaveProxy_Index);
    lua_setfield(L, -2, "__index");
    lua_pushcfunction(L, SaveProxy_NewIndex);
    lua_setfield(L, -2, "__newindex");
    lua_pushcfunction(L, SaveProxy_Eq);
    lua_setfield(L, -2, "__eq");
    lua_pushboolean(L, 0);
    lua_setfield(L, -2, "__metatable");
    lua_pop(L, 1);

    SaveProxy *sp = (SaveProxy *)lua_newuserdatauv(L, sizeof(SaveProxy), 0);
    sp->instId = 0;
    sp->generation = 0;
    sp->isStoreAlias = FALSE;
    luaL_setmetatable(L, MT_SAVE);
    lua_setfield(L, -2, "save");

    SaveProxy *alias = (SaveProxy *)lua_newuserdatauv(L, sizeof(SaveProxy), 0);
    alias->instId = 0;
    alias->generation = 0;
    alias->isStoreAlias = TRUE;
    luaL_setmetatable(L, MT_SAVE);
    lua_setfield(L, -2, "save_store");
}

bool32 ModSave_LoadRuntime(struct lua_State *L, const char *vanillaRoot, int envRef)
{
    if (L == NULL || vanillaRoot == NULL) {
        return FALSE;
    }
    char path[1536];
    snprintf(path, sizeof(path), "%s/save/init.lua", vanillaRoot);
    size_t sz = 0;
    u8 *src = ModUtil_ReadFile(path, &sz);
    if (src == NULL) {
        fprintf(stderr, "[MOD] vanilla/save/init.lua not found at '%s'\n", path);
        ModConsole_Add(MOD_LOG_ERROR, "vanilla", "save/init.lua not found");
        return FALSE;
    }

    int status = luaL_loadbufferx(L, (const char *)src, sz, "@vanilla/save/init.lua", "t");
    free(src);
    if (status != LUA_OK) {
        const char *msg = lua_tostring(L, -1);
        fprintf(stderr, "[MOD] vanilla/save/init.lua: %s\n", msg ? msg : "syntax error");
        ModConsole_Add(MOD_LOG_ERROR, "vanilla", msg ? msg : "save/init.lua syntax error");
        lua_pop(L, 1);
        return FALSE;
    }

    lua_rawgeti(L, LUA_REGISTRYINDEX, envRef);
    lua_setupvalue(L, -2, 1);
    PushIoBridgeTable(L);
    if (!ModLua_PCall(-1, 1, 1, "save/init.lua")) {
        return FALSE;
    }

    if (!lua_istable(L, -1)) {
        lua_pop(L, 1);
        ModConsole_Add(MOD_LOG_ERROR, "vanilla", "save/init.lua did not return a table");
        return FALSE;
    }
    lua_getfield(L, -1, "bridge");
    if (!lua_istable(L, -1)) {
        lua_pop(L, 2);
        ModConsole_Add(MOD_LOG_ERROR, "vanilla", "save/init.lua missing bridge table");
        return FALSE;
    }
    if (sBridgeRef != LUA_NOREF) {
        luaL_unref(L, LUA_REGISTRYINDEX, sBridgeRef);
    }
    sBridgeRef = luaL_ref(L, LUA_REGISTRYINDEX);
    lua_pop(L, 1);
    return TRUE;
}

void ModSave_Reset(void)
{
    lua_State *L = ModLua_State();
    if (L != NULL && sBridgeRef != LUA_NOREF) {
        luaL_unref(L, LUA_REGISTRYINDEX, sBridgeRef);
    }
    sBridgeRef = LUA_NOREF;
    sHasMirrorBaseline = FALSE;
    memset(sTempSlots, 0, sizeof(sTempSlots));
    sActiveHookInstId = 0;
    sActiveHookTarget = NULL;
    CopyStr(sCachedCampaign, sizeof(sCachedCampaign), "vanilla");
    sCachedSlot = 0;
    sSaveGeneration++;
}

void ModSave_PushSaveHandle(struct lua_State *L, SaveGame *target)
{
    SaveProxy *sp = (SaveProxy *)lua_newuserdatauv(L, sizeof(SaveProxy), 0);
    if (target == NULL || target == LOADED_SAVE) {
        sp->instId = 0;
        sp->generation = 0;
    } else if (target == sActiveHookTarget && sActiveHookInstId != 0) {
        sp->instId = sActiveHookInstId;
        sp->generation = sSaveGeneration;
    } else {
        sp->instId = 0;
        sp->generation = sSaveGeneration;
    }
    sp->isStoreAlias = FALSE;
    luaL_setmetatable(L, MT_SAVE);
}

void ModSave_EndSaveScope(void) { sSaveGeneration++; }

/* ============================== Temp Instance Helper ============================== */

static int BeginTempInstance(lua_State *L, SaveGame *target, bool32 seedFromTarget, int *slotOut)
{
    if (!PushBridgeFn(L, "create_temp")) {
        return 0;
    }
    if (seedFromTarget && target != NULL) {
        PushCMirrorTable(L, target);
    } else {
        lua_pushnil(L);
    }
    if (!ModLua_PCall(-1, 1, 1, "save.create_temp")) {
        return 0;
    }
    int instId = (int)lua_tointeger(L, -1);
    lua_pop(L, 1);
    int slot = RegisterTempTarget(instId, target);
    if (slot < 0) {
        if (PushBridgeFn(L, "destroy_temp")) {
            lua_pushinteger(L, instId);
            ModLua_PCall(-1, 1, 0, "save.destroy_temp");
        }
        return 0;
    }
    *slotOut = slot;
    return instId;
}

static void EndTempInstance(lua_State *L, int instId, int slot)
{
    UnregisterTempTarget(slot);
    if (instId != 0 && PushBridgeFn(L, "destroy_temp")) {
        lua_pushinteger(L, instId);
        ModLua_PCall(-1, 1, 0, "save.destroy_temp");
    }
}

/* ============================== Public C Save Operations ============================== */

void ModSave_BootInit(void)
{
    lua_State *L = ModLua_State();
    if (!PushBridgeFn(L, "boot_init")) {
        return;
    }
    ModLua_PCall(-1, 0, 0, "save.boot_init");
    CopyStr(sCachedCampaign, sizeof(sCachedCampaign), "vanilla");
    sCachedSlot = 0;
}

bool32 ModSave_Exists(void)
{
    lua_State *L = ModLua_State();
    if (!PushBridgeFn(L, "exists")) {
        return FALSE;
    }
    if (!ModLua_PCall(-1, 0, 1, "save.exists")) {
        return FALSE;
    }
    bool32 res = lua_toboolean(L, -1) ? TRUE : FALSE;
    lua_pop(L, 1);
    return res;
}

bool32 ModSave_Load(void)
{
    lua_State *L = ModLua_State();
    if (!PushBridgeFn(L, "load")) {
        return FALSE;
    }
    if (!ModLua_PCall(-1, 0, 1, "save.load")) {
        return FALSE;
    }
    bool32 res = lua_toboolean(L, -1) ? TRUE : FALSE;
    lua_pop(L, 1);
    return res;
}

bool32 ModSave_Save(void)
{
    lua_State *L = ModLua_State();
    if (!PushBridgeFn(L, "save")) {
        return FALSE;
    }
    if (!ModLua_PCall(-1, 0, 1, "save.save")) {
        return FALSE;
    }
    bool32 res = lua_toboolean(L, -1) ? TRUE : FALSE;
    lua_pop(L, 1);
    return res;
}

bool32 ModSave_IsDirty(void)
{
    lua_State *L = ModLua_State();
    if (!PushBridgeFn(L, "is_dirty")) {
        return FALSE;
    }
    if (!ModLua_PCall(-1, 0, 1, "save.is_dirty")) {
        return FALSE;
    }
    bool32 res = lua_toboolean(L, -1) ? TRUE : FALSE;
    lua_pop(L, 1);
    return res;
}

bool32 ModSave_SaveIfDirty(void)
{
    lua_State *L = ModLua_State();
    if (!PushBridgeFn(L, "save_if_dirty")) {
        return FALSE;
    }
    if (!ModLua_PCall(-1, 0, 1, "save.save_if_dirty")) {
        return FALSE;
    }
    bool32 res = lua_toboolean(L, -1) ? TRUE : FALSE;
    lua_pop(L, 1);
    return res;
}

void ModSave_FlushIfDirty(void)
{
    if (ModLua_State() == NULL || sBridgeRef == LUA_NOREF) {
        return;
    }
    (void)ModSave_SaveIfDirty();
}

void ModSave_NewGame(SaveGame *target, u32 playerId, bool32 fireHooks)
{
    lua_State *L = ModLua_State();
    if (L == NULL || sBridgeRef == LUA_NOREF) {
        return;
    }
    if (target == NULL || target == LOADED_SAVE) {
        if (PushBridgeFn(L, "new_game")) {
            lua_pushinteger(L, 0);
            lua_pushinteger(L, (lua_Integer)playerId);
            lua_pushboolean(L, fireHooks ? 1 : 0);
            ModLua_PCall(-1, 3, 0, "save.new_game");
        }
        return;
    }
    int slot = -1;
    int instId = BeginTempInstance(L, target, FALSE, &slot);
    if (instId == 0) {
        return;
    }
    if (PushBridgeFn(L, "new_game")) {
        lua_pushinteger(L, instId);
        lua_pushinteger(L, (lua_Integer)playerId);
        lua_pushboolean(L, fireHooks ? 1 : 0);
        ModLua_PCall(-1, 3, 0, "save.new_game");
    }
    EndTempInstance(L, instId, slot);
}

bool32 ModSave_RunBootHooks(SaveGame *target)
{
    lua_State *L = ModLua_State();
    if (L == NULL || sBridgeRef == LUA_NOREF) {
        return FALSE;
    }
    if (target == NULL || target == LOADED_SAVE) {
        if (!PushBridgeFn(L, "run_boot_hooks")) {
            return FALSE;
        }
        lua_pushinteger(L, 0);
        if (!ModLua_PCall(-1, 1, 1, "save.run_boot_hooks")) {
            return FALSE;
        }
        bool32 modified = lua_toboolean(L, -1) ? TRUE : FALSE;
        lua_pop(L, 1);
        return modified;
    }
    int slot = -1;
    int instId = BeginTempInstance(L, target, TRUE, &slot);
    if (instId == 0) {
        return FALSE;
    }
    bool32 modified = FALSE;
    if (PushBridgeFn(L, "run_boot_hooks")) {
        lua_pushinteger(L, instId);
        if (ModLua_PCall(-1, 1, 1, "save.run_boot_hooks")) {
            modified = lua_toboolean(L, -1) ? TRUE : FALSE;
            lua_pop(L, 1);
        }
    }
    EndTempInstance(L, instId, slot);
    return modified;
}

bool32 ModSave_RunNewGameHooks(SaveGame *target)
{
    lua_State *L = ModLua_State();
    if (L == NULL || sBridgeRef == LUA_NOREF) {
        return FALSE;
    }
    if (target == NULL || target == LOADED_SAVE) {
        if (!PushBridgeFn(L, "run_new_game_hooks")) {
            return FALSE;
        }
        lua_pushinteger(L, 0);
        if (!ModLua_PCall(-1, 1, 1, "save.run_new_game_hooks")) {
            return FALSE;
        }
        bool32 ran = lua_toboolean(L, -1) ? TRUE : FALSE;
        lua_pop(L, 1);
        return ran;
    }
    int slot = -1;
    int instId = BeginTempInstance(L, target, TRUE, &slot);
    if (instId == 0) {
        return FALSE;
    }
    bool32 ran = FALSE;
    if (PushBridgeFn(L, "run_new_game_hooks")) {
        lua_pushinteger(L, instId);
        if (ModLua_PCall(-1, 1, 1, "save.run_new_game_hooks")) {
            ran = lua_toboolean(L, -1) ? TRUE : FALSE;
            lua_pop(L, 1);
        }
    }
    EndTempInstance(L, instId, slot);
    return ran;
}

void ModSave_Complete(SaveGame *target, bool32 keepIdentity)
{
    lua_State *L = ModLua_State();
    if (L == NULL || sBridgeRef == LUA_NOREF) {
        return;
    }
    if (target == NULL || target == LOADED_SAVE) {
        if (PushBridgeFn(L, "complete")) {
            lua_pushinteger(L, 0);
            lua_pushboolean(L, keepIdentity ? 1 : 0);
            ModLua_PCall(-1, 2, 0, "save.complete");
        }
        return;
    }
    int slot = -1;
    int instId = BeginTempInstance(L, target, TRUE, &slot);
    if (instId == 0) {
        return;
    }
    if (PushBridgeFn(L, "complete")) {
        lua_pushinteger(L, instId);
        lua_pushboolean(L, keepIdentity ? 1 : 0);
        ModLua_PCall(-1, 2, 0, "save.complete");
    }
    EndTempInstance(L, instId, slot);
}

void ModSave_Validate(SaveGame *target)
{
    lua_State *L = ModLua_State();
    if (L == NULL || sBridgeRef == LUA_NOREF) {
        return;
    }
    if (target == NULL || target == LOADED_SAVE) {
        if (PushBridgeFn(L, "validate")) {
            lua_pushinteger(L, 0);
            ModLua_PCall(-1, 1, 0, "save.validate");
        }
        return;
    }
    int slot = -1;
    int instId = BeginTempInstance(L, target, TRUE, &slot);
    if (instId == 0) {
        return;
    }
    if (PushBridgeFn(L, "validate")) {
        lua_pushinteger(L, instId);
        ModLua_PCall(-1, 1, 0, "save.validate");
    }
    EndTempInstance(L, instId, slot);
}

void ModSave_DeleteActive(u32 keepPlayerId)
{
    lua_State *L = ModLua_State();
    if (!PushBridgeFn(L, "delete_active")) {
        return;
    }
    lua_pushinteger(L, (lua_Integer)keepPlayerId);
    ModLua_PCall(-1, 1, 0, "save.delete_active");
}

void ModSave_Clear(void) { ModSave_DeleteActive(0); }

void ModSave_SyncCChangesToLua(void)
{
    lua_State *L = ModLua_State();
    if (!PushBridgeFn(L, "sync_c_changes")) {
        return;
    }
    ModLua_PCall(-1, 0, 0, "save.sync_c_changes");
}

void ModSave_SyncLuaToC(SaveGame *target)
{
    lua_State *L = ModLua_State();
    if (L == NULL || sBridgeRef == LUA_NOREF) {
        return;
    }
    if (target == NULL || target == LOADED_SAVE) {
        if (PushBridgeFn(L, "sync_lua_to_c")) {
            ModLua_PCall(-1, 0, 0, "save.sync_lua_to_c");
        }
    } else {
        if (PushBridgeFn(L, "sync_lua_to_c")) {
            ModLua_PCall(-1, 0, 0, "save.sync_lua_to_c");
        }
        *target = *LOADED_SAVE;
    }
}

/* ============================== Campaign & Slot ============================== */

bool32 ModSave_Select(const char *campaignId, int slot)
{
    lua_State *L = ModLua_State();
    const char *cid = (campaignId != NULL && campaignId[0] != '\0') ? campaignId : "vanilla";
    if (slot < 0) {
        slot = 0;
    }
    CopyStr(sCachedCampaign, sizeof(sCachedCampaign), cid);
    sCachedSlot = slot;
    if (!PushBridgeFn(L, "select")) {
        return FALSE;
    }
    lua_pushstring(L, cid);
    lua_pushinteger(L, slot);
    if (!ModLua_PCall(-1, 2, 1, "save.select")) {
        return FALSE;
    }
    bool32 existed = lua_toboolean(L, -1) ? TRUE : FALSE;
    lua_pop(L, 1);
    return existed;
}

const char *ModSave_CurrentCampaign(void)
{
    lua_State *L = ModLua_State();
    if (PushBridgeFn(L, "current_campaign")) {
        if (ModLua_PCall(-1, 0, 2, "save.current_campaign")) {
            const char *cid = lua_tostring(L, -2);
            if (cid != NULL && cid[0] != '\0') {
                CopyStr(sCachedCampaign, sizeof(sCachedCampaign), cid);
            }
            sCachedSlot = (int)lua_tointeger(L, -1);
            lua_pop(L, 2);
        }
    }
    return sCachedCampaign;
}

int ModSave_CurrentSlot(void)
{
    (void)ModSave_CurrentCampaign();
    return sCachedSlot;
}

bool32 ModSave_GetBookmark(ModSaveBookmark *out)
{
    if (out == NULL) {
        return FALSE;
    }
    memset(out, 0, sizeof(*out));
    lua_State *L = ModLua_State();
    if (!PushBridgeFn(L, "get_bookmark")) {
        return FALSE;
    }
    if (!ModLua_PCall(-1, 0, 1, "save.get_bookmark")) {
        return FALSE;
    }
    if (lua_istable(L, -1)) {
        lua_getfield(L, -1, "chapter");
        if (lua_type(L, -1) == LUA_TSTRING) CopyStr(out->chapter, sizeof(out->chapter), lua_tostring(L, -1));
        lua_pop(L, 1);
        lua_getfield(L, -1, "world");
        if (lua_type(L, -1) == LUA_TSTRING) CopyStr(out->world, sizeof(out->world), lua_tostring(L, -1));
        lua_pop(L, 1);
        lua_getfield(L, -1, "hub");
        if (lua_type(L, -1) == LUA_TSTRING) CopyStr(out->hub, sizeof(out->hub), lua_tostring(L, -1));
        lua_pop(L, 1);
        lua_getfield(L, -1, "leader");
        if (lua_type(L, -1) == LUA_TSTRING) CopyStr(out->leader, sizeof(out->leader), lua_tostring(L, -1));
        lua_pop(L, 1);
        lua_getfield(L, -1, "partner");
        if (lua_type(L, -1) == LUA_TSTRING) CopyStr(out->partner, sizeof(out->partner), lua_tostring(L, -1));
        lua_pop(L, 1);
        lua_pop(L, 1);
        return TRUE;
    }
    lua_pop(L, 1);
    return FALSE;
}

void ModSave_SetBookmark(const ModSaveBookmark *bm)
{
    if (bm == NULL) {
        return;
    }
    lua_State *L = ModLua_State();
    if (!PushBridgeFn(L, "set_bookmark")) {
        return;
    }
    lua_createtable(L, 0, 5);
    if (bm->chapter[0] != '\0') { lua_pushstring(L, bm->chapter); lua_setfield(L, -2, "chapter"); }
    if (bm->world[0] != '\0') { lua_pushstring(L, bm->world); lua_setfield(L, -2, "world"); }
    if (bm->hub[0] != '\0') { lua_pushstring(L, bm->hub); lua_setfield(L, -2, "hub"); }
    if (bm->leader[0] != '\0') { lua_pushstring(L, bm->leader); lua_setfield(L, -2, "leader"); }
    if (bm->partner[0] != '\0') { lua_pushstring(L, bm->partner); lua_setfield(L, -2, "partner"); }
    ModLua_PCall(-1, 1, 0, "save.set_bookmark");
}

/* ============================== Gameplay Helpers ============================== */

bool32 ModSave_IsUnlocked(const char *charId)
{
    if (charId == NULL || charId[0] == '\0') {
        return FALSE;
    }
    lua_State *L = ModLua_State();
    if (!PushBridgeFn(L, "is_unlocked")) {
        return FALSE;
    }
    lua_pushstring(L, charId);
    if (!ModLua_PCall(-1, 1, 1, "save.is_unlocked")) {
        return FALSE;
    }
    bool32 unlocked = lua_toboolean(L, -1) ? TRUE : FALSE;
    lua_pop(L, 1);
    return unlocked;
}

void ModSave_SetUnlocked(const char *charId, bool32 unlocked)
{
    if (charId == NULL || charId[0] == '\0') {
        return;
    }
    lua_State *L = ModLua_State();
    if (!PushBridgeFn(L, "set_unlocked")) {
        return;
    }
    lua_pushstring(L, charId);
    lua_pushboolean(L, unlocked ? 1 : 0);
    ModLua_PCall(-1, 2, 0, "save.set_unlocked");
}

void ModSave_UnlockCharacterBits(u8 bits)
{
    lua_State *L = ModLua_State();
    if (!PushBridgeFn(L, "unlock_char_bits")) {
        LOADED_SAVE->unlockedCharacters |= bits;
        return;
    }
    lua_pushinteger(L, bits);
    ModLua_PCall(-1, 1, 0, "save.unlock_char_bits");
}

void ModSave_SetChao(u16 zone, u16 chaoIndex)
{
    lua_State *L = ModLua_State();
    if (!PushBridgeFn(L, "set_chao_bit")) {
        if (zone < NUM_COURSE_ZONES && chaoIndex < 16) {
            LOADED_SAVE->chaoCount[zone] |= (u16)(1u << chaoIndex);
        }
        return;
    }
    lua_pushinteger(L, zone);
    lua_pushinteger(L, chaoIndex);
    ModLua_PCall(-1, 2, 0, "save.set_chao_bit");
}

u16 ModSave_GetChao(u16 zone, u16 chaoIndex)
{
    lua_State *L = ModLua_State();
    if (!PushBridgeFn(L, "get_chao_bit")) {
        return (zone < NUM_COURSE_ZONES && chaoIndex < 16) ? (u16)((LOADED_SAVE->chaoCount[zone] >> chaoIndex) & 1u) : 0;
    }
    lua_pushinteger(L, zone);
    lua_pushinteger(L, chaoIndex);
    if (!ModLua_PCall(-1, 2, 1, "save.get_chao_bit")) {
        return 0;
    }
    u16 res = lua_toboolean(L, -1) ? 1 : 0;
    lua_pop(L, 1);
    return res;
}

s16 ModSave_GetChaoCount(u16 zone)
{
    lua_State *L = ModLua_State();
    if (!PushBridgeFn(L, "get_chao_count")) {
        if (zone >= NUM_COURSE_ZONES) {
            return 0;
        }
        s16 c = 0;
        for (int i = 0; i < CHAO_COUNT_PER_ZONE; i++) {
            if ((LOADED_SAVE->chaoCount[zone] & (1u << i)) != 0) {
                c++;
            }
        }
        return c;
    }
    lua_pushinteger(L, zone);
    if (!ModLua_PCall(-1, 1, 1, "save.get_chao_count")) {
        return 0;
    }
    s16 count = (s16)lua_tointeger(L, -1);
    lua_pop(L, 1);
    return count;
}

void ModSave_InsertTimeRecord(u8 zone, u8 act, u16 levelTimer, u16 char1Id, u16 char2Id)
{
    lua_State *L = ModLua_State();
    if (!PushBridgeFn(L, "insert_time_record_zone")) {
        return;
    }
    lua_pushinteger(L, zone);
    lua_pushinteger(L, act);
    lua_pushinteger(L, levelTimer);
    lua_pushstring(L, RosterIdToString(char1Id));
    lua_pushstring(L, RosterIdToString(char2Id));
    ModLua_PCall(-1, 5, 0, "save.insert_time_record_zone");
}

bool32 ModSave_GetTimeRecord(const SaveGame *save, int zone, int act, int rank0, ModSaveTimeRecord *out)
{
    if (out == NULL || zone < 0 || zone >= NUM_COURSE_ZONES || act < 0 || act >= 4 || rank0 < 0 || rank0 >= TIME_RECORDS_PER_COURSE) {
        return FALSE;
    }
    lua_State *L = ModLua_State();
    if ((save == NULL || save == LOADED_SAVE) && PushBridgeFn(L, "get_time_record_raw")) {
        lua_pushinteger(L, zone);
        lua_pushinteger(L, act);
        lua_pushinteger(L, rank0);
        if (ModLua_PCall(-1, 3, 3, "save.get_time_record_raw")) {
            out->time = (u16)lua_tointeger(L, -3);
            CopyStr(out->character1, sizeof(out->character1), lua_tostring(L, -2));
            CopyStr(out->character2, sizeof(out->character2), lua_tostring(L, -1));
            lua_pop(L, 3);
            return TRUE;
        }
    }
    if (save != NULL) {
        const TimeRecord *tr = &save->timeRecords.table[zone][act][rank0];
        out->time = tr->time;
        CopyStr(out->character1, sizeof(out->character1), RosterIdToString(tr->character1));
        CopyStr(out->character2, sizeof(out->character2), RosterIdToString(tr->character2));
        return TRUE;
    }
    memset(out, 0, sizeof(*out));
    out->time = MAX_COURSE_TIME;
    return FALSE;
}

void ModSave_SetTimeRecord(SaveGame *save, int zone, int act, int rank0, u16 time, const char *char1Id, const char *char2Id)
{
    if (zone < 0 || zone >= NUM_COURSE_ZONES || act < 0 || act >= 4 || rank0 < 0 || rank0 >= TIME_RECORDS_PER_COURSE) {
        return;
    }
    lua_State *L = ModLua_State();
    if ((save == NULL || save == LOADED_SAVE) && PushBridgeFn(L, "set_time_record_raw")) {
        lua_pushinteger(L, zone);
        lua_pushinteger(L, act);
        lua_pushinteger(L, rank0);
        lua_pushinteger(L, time);
        lua_pushstring(L, (char1Id != NULL) ? char1Id : "");
        lua_pushstring(L, (char2Id != NULL) ? char2Id : "");
        ModLua_PCall(-1, 6, 0, "save.set_time_record_raw");
        return;
    }
    if (save != NULL) {
        TimeRecord *tr = &save->timeRecords.table[zone][act][rank0];
        tr->time = time;
        int id1 = (char1Id != NULL && char1Id[0] != '\0') ? ModChar_Find(char1Id) : -1;
        int id2 = (char2Id != NULL && char2Id[0] != '\0') ? ModChar_Find(char2Id) : -1;
        tr->character1 = (id1 >= 0 && id1 < NUM_CHARACTERS) ? (u8)id1 : PLAYERCHAR_NONE;
        tr->character2 = (id2 >= 0 && id2 < NUM_CHARACTERS) ? (u8)id2 : PLAYERCHAR_NONE;
    }
}

bool32 ModSave_GetLastTeam(char *leaderOut, size_t leaderSize, char *partnerOut, size_t partnerSize)
{
    lua_State *L = ModLua_State();
    if (!PushBridgeFn(L, "get_last_team")) {
        return FALSE;
    }
    if (!ModLua_PCall(-1, 0, 2, "save.get_last_team")) {
        return FALSE;
    }
    const char *l = lua_tostring(L, -2);
    const char *p = lua_tostring(L, -1);
    bool32 ok = (l != NULL && l[0] != '\0');
    if (ok) {
        if (leaderOut != NULL && leaderSize > 0) CopyStr(leaderOut, leaderSize, l);
        if (partnerOut != NULL && partnerSize > 0) CopyStr(partnerOut, partnerSize, (p != NULL) ? p : "");
    }
    lua_pop(L, 2);
    return ok;
}

void ModSave_SetLastTeam(const char *leaderId, const char *partnerId)
{
    if (leaderId == NULL || leaderId[0] == '\0') {
        return;
    }
    lua_State *L = ModLua_State();
    if (!PushBridgeFn(L, "set_last_team")) {
        return;
    }
    lua_pushstring(L, leaderId);
    lua_pushstring(L, (partnerId != NULL) ? partnerId : "");
    ModLua_PCall(-1, 2, 0, "save.set_last_team");
}

void ModSave_SetLastTeamIds(u16 leaderRosterId, u16 partnerRosterId)
{
    const char *leader = RosterIdToString(leaderRosterId);
    const char *partner = RosterIdToString(partnerRosterId);
    if (leader[0] != '\0') {
        ModSave_SetLastTeam(leader, partner);
    }
}

/* ============================== Emeralds & Collectibles ============================== */

bool32 ModSave_HasEmerald(int index)
{
    lua_State *L = ModLua_State();
    if (!PushBridgeFn(L, "has_emerald")) {
        return (index >= 0 && index < 7) && ((LOADED_SAVE->collectedEmeralds & (1u << (unsigned)index)) != 0);
    }
    lua_pushinteger(L, index);
    if (!ModLua_PCall(-1, 1, 1, "save.has_emerald")) {
        return FALSE;
    }
    bool32 has = lua_toboolean(L, -1) ? TRUE : FALSE;
    lua_pop(L, 1);
    return has;
}

bool32 ModSave_CollectEmerald(int index)
{
    lua_State *L = ModLua_State();
    if (!PushBridgeFn(L, "collect_emerald")) {
        if (index >= 0 && index < 7) {
            u8 bit = (u8)(1u << (unsigned)index);
            bool32 newly = (LOADED_SAVE->collectedEmeralds & bit) == 0;
            LOADED_SAVE->collectedEmeralds |= bit;
            return newly;
        }
        return TRUE;
    }
    lua_pushinteger(L, index);
    if (!ModLua_PCall(-1, 1, 1, "save.collect_emerald")) {
        return FALSE;
    }
    bool32 newly = lua_toboolean(L, -1) ? TRUE : FALSE;
    lua_pop(L, 1);
    return newly;
}

u8 ModSave_EmeraldMask(void)
{
    lua_State *L = ModLua_State();
    if (!PushBridgeFn(L, "emerald_mask")) {
        return LOADED_SAVE->collectedEmeralds & EMERALD_COLLECTED_ALL;
    }
    if (!ModLua_PCall(-1, 0, 1, "save.emerald_mask")) {
        return LOADED_SAVE->collectedEmeralds & EMERALD_COLLECTED_ALL;
    }
    u8 mask = (u8)(lua_tointeger(L, -1) & EMERALD_COLLECTED_ALL);
    lua_pop(L, 1);
    return mask;
}

int ModSave_EmeraldCount(void)
{
    u8 mask = ModSave_EmeraldMask();
    int count = 0;
    for (int i = 0; i < 7; i++) {
        if ((mask & (1u << i)) != 0) {
            count++;
        }
    }
    return count;
}

bool32 ModSave_CollectItem(const char *kind, const char *worldOrKey, int indexOrDelta)
{
    lua_State *L = ModLua_State();
    if (!PushBridgeFn(L, "collect_item")) {
        return FALSE;
    }
    lua_pushstring(L, (kind != NULL) ? kind : "");
    lua_pushstring(L, (worldOrKey != NULL) ? worldOrKey : "");
    lua_pushinteger(L, indexOrDelta);
    if (!ModLua_PCall(-1, 3, 1, "save.collect_item")) {
        return FALSE;
    }
    bool32 ok = lua_toboolean(L, -1) ? TRUE : FALSE;
    lua_pop(L, 1);
    return ok;
}

bool32 ModSave_HasItem(const char *ns, const char *key, int subIndex, bool32 hasSubIndex)
{
    lua_State *L = ModLua_State();
    if (!PushBridgeFn(L, "has_item")) {
        return FALSE;
    }
    lua_pushstring(L, (ns != NULL) ? ns : "");
    lua_pushstring(L, (key != NULL) ? key : "");
    lua_pushinteger(L, subIndex);
    lua_pushboolean(L, hasSubIndex ? 1 : 0);
    if (!ModLua_PCall(-1, 4, 1, "save.has_item")) {
        return FALSE;
    }
    bool32 has = lua_toboolean(L, -1) ? TRUE : FALSE;
    lua_pop(L, 1);
    return has;
}
