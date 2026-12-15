#ifndef GUARD_PLATFORM_SHARED_LUA_DATA_H
#define GUARD_PLATFORM_SHARED_LUA_DATA_H

#include "global.h"
#include "platform/shared/json_lite.h"

/*
 * Lua definition files (LUA_MOD_PLAN.md Section 0.0 rule 13): a definition is a Lua file that
 * returns a table. The engine's stores read the game's own definition files (and a mod's at the
 * same paths) before any mod's Lua runs, so this reader evaluates a file on its own: a fresh Lua
 * state with no libraries, text chunks only and a step limit. The returned table comes back as the
 * JSON tree the stores already read (a table whose keys are 1..n is an array; any other table an
 * object with its string keys). Functions and other values a store cannot hold are an error.
 */

/* NULL with `err` (naming the file and, for a syntax error, its line) when the file cannot be read,
 * does not run, or does not return a table. */
JsonValue *LuaData_ParseFile(const char *path, char *err, size_t errSize);
JsonValue *LuaData_ParseBuffer(const char *text, size_t size, const char *chunkName, char *err, size_t errSize);

#endif
