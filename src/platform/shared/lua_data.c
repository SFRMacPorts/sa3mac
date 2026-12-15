#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "platform/shared/lua_data.h"
#include "platform/shared/mod_internal.h"

#include "lua.h"
#include "lauxlib.h"

#define LUA_DATA_MAX_DEPTH 64
#define LUA_DATA_STEP_LIMIT 50000000

static void *DataAlloc(void *ud, void *ptr, size_t osize, size_t nsize)
{
    (void)ud;
    (void)osize;
    if (nsize == 0) {
        free(ptr);
        return NULL;
    }
    return realloc(ptr, nsize);
}

static void StepLimit(lua_State *L, lua_Debug *ar)
{
    (void)ar;
    luaL_error(L, "the file runs too long for a definition (a loop that does not end?)");
}

/* The value at `idx` as JSON; NULL with `err` for a value a definition cannot hold. */
static JsonValue *ToJson(lua_State *L, int idx, int depth, const char *where, char *err, size_t errSize)
{
    idx = lua_absindex(L, idx);
    switch (lua_type(L, idx)) {
        case LUA_TBOOLEAN:
            return Json_NewBool(lua_toboolean(L, idx));
        case LUA_TNUMBER:
            return Json_NewNumber((double)lua_tonumber(L, idx));
        case LUA_TSTRING:
            return Json_NewString(lua_tostring(L, idx));
        case LUA_TTABLE: {
            lua_Integer n;
            JsonValue *out;
            if (depth > LUA_DATA_MAX_DEPTH) {
                snprintf(err, errSize, "%s: tables nested too deep", where);
                return NULL;
            }
            n = (lua_Integer)lua_rawlen(L, idx);
            if (n > 0) {
                out = Json_NewArray();
                for (lua_Integer i = 1; i <= n; i++) {
                    JsonValue *item;
                    lua_rawgeti(L, idx, i);
                    item = ToJson(L, -1, depth + 1, where, err, errSize);
                    lua_pop(L, 1);
                    if (item == NULL) {
                        Json_Free(out);
                        return NULL;
                    }
                    Json_ArrayAppend(out, item);
                }
                return out;
            }
            out = Json_NewObject();
            lua_pushnil(L);
            while (lua_next(L, idx) != 0) {
                JsonValue *item;
                if (lua_type(L, -2) != LUA_TSTRING) {
                    snprintf(err, errSize, "%s: a table mixes a list with other keys, or has a key that is not a name", where);
                    lua_pop(L, 2);
                    Json_Free(out);
                    return NULL;
                }
                item = ToJson(L, -1, depth + 1, where, err, errSize);
                if (item == NULL) {
                    lua_pop(L, 2);
                    Json_Free(out);
                    return NULL;
                }
                Json_ObjectSet(out, lua_tostring(L, -2), item);
                lua_pop(L, 1);
            }
            return out;
        }
        default:
            snprintf(err, errSize, "%s: a %s cannot be part of a definition file", where, luaL_typename(L, idx));
            return NULL;
    }
}

JsonValue *LuaData_ParseBuffer(const char *text, size_t size, const char *chunkName, char *err, size_t errSize)
{
    lua_State *L = lua_newstate(DataAlloc, NULL);
    JsonValue *out = NULL;
    char chunk[600];
    if (err != NULL && errSize > 0) {
        err[0] = '\0';
    }
    if (L == NULL) {
        snprintf(err, errSize, "%s: out of memory", chunkName);
        return NULL;
    }
    snprintf(chunk, sizeof(chunk), "@%s", chunkName);
    if (luaL_loadbufferx(L, text, size, chunk, "t") != LUA_OK) {
        snprintf(err, errSize, "%s", lua_tostring(L, -1));
    } else {
        lua_sethook(L, StepLimit, LUA_MASKCOUNT, LUA_DATA_STEP_LIMIT);
        if (lua_pcall(L, 0, 1, 0) != LUA_OK) {
            snprintf(err, errSize, "%s", lua_tostring(L, -1) ? lua_tostring(L, -1) : "error");
        } else if (!lua_istable(L, -1)) {
            snprintf(err, errSize, "%s: a definition file returns a table (return { ... })", chunkName);
        } else {
            out = ToJson(L, -1, 0, chunkName, err, errSize);
            if (out != NULL && out->type != JSON_OBJECT && out->type != JSON_ARRAY) {
                Json_Free(out);
                out = NULL;
            }
        }
    }
    lua_close(L);
    return out;
}

JsonValue *LuaData_ParseFile(const char *path, char *err, size_t errSize)
{
    size_t size = 0;
    u8 *text = ModUtil_ReadFile(path, &size);
    JsonValue *out;
    if (text == NULL) {
        snprintf(err, errSize, "%s: cannot read the file", path);
        return NULL;
    }
    out = LuaData_ParseBuffer((const char *)text, size, path, err, errSize);
    free(text);
    return out;
}
