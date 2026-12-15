#ifndef GUARD_PLATFORM_SHARED_MOD_LUA_CONTENT_INTERNAL_H
#define GUARD_PLATFORM_SHARED_MOD_LUA_CONTENT_INTERNAL_H

#include <stddef.h>

#include "global.h"
#include "platform/shared/mod_characters.h"
#include "platform/shared/mod_content.h"

/*
 * Internal declarations shared across the split mod_lua_content*.c modules.
 * Public callers should include only "platform/shared/mod_lua.h" / "platform/shared/mod_content.h".
 */

#define CHAR_MISSING_MAX 12288

typedef struct {
    const char *name;
    const char *what;
} ModLuaCharField;

typedef enum { PHYS_NUM, PHYS_ACCEL, PHYS_SLOPE, PHYS_AIR_ACCEL, PHYS_LIST } ModLuaPhysKind;

typedef struct {
    const char *name;
    ModLuaPhysKind kind;
    size_t offset;
    int count; /* PHYS_LIST: numbers in the list */
    const char *what;
} ModLuaCharPhysField;

typedef enum { AB_FLAG, AB_MOVE, AB_SLOT, AB_SLOT2, AB_SLOTS } ModLuaAbilityKind;

typedef struct {
    const char *name;
    ModLuaAbilityKind kind;
    size_t offset;
    const char *what;
} ModLuaCharAbilityField;

typedef struct {
    lua_State *L;
    int sonic; /* Sonic's definition on the stack (0: Sonic is not loaded yet) */
    char *buf;
    size_t len;
    int count, shown;
} ModLuaCharMissing;

typedef struct {
    lua_State *L;
    int anims; /* the animations table (0: none) */
    ModLuaCharMissing *m;
} ModLuaSlotCheck;

typedef struct {
    lua_State *L;
    int coll; /* the collision table (0: none) */
    ModLuaCharMissing *m;
} ModLuaShapeCheck;

/* mod_lua_content_sprites.c */
const char *ModLuaContent_CurModId(void);
u16 ModLuaContent_ToColors(lua_State *L, int idx, const char *what, const char *newName);
u16 ModLuaContent_ToLook(lua_State *L, int idx, const char *what);
void ModLuaContent_RefString(lua_State *L, int tbl, const char *key, const char *kind, const char *skip, const char *where,
                             ContentRefFn fn, void *ud);
void ModLuaContent_InstallSprites(lua_State *L);

/* mod_lua_content_char_schema.c */
const ModLuaCharField *ModLuaContent_CharFields(size_t *count);
const char *const *ModLuaContent_CharOptional(size_t *count);
const ModLuaCharPhysField *ModLuaContent_PhysFields(size_t *count);
const ModLuaCharAbilityField *ModLuaContent_AbilityFields(size_t *count);
const ModLuaCharField *ModLuaContent_UiFields(size_t *count);
const ModLuaCharField *ModLuaContent_ColorFields(size_t *count);
const char *const *ModLuaContent_LookNames(size_t *count);
const char *const *ModLuaContent_LookWhat(size_t *count);
void ModLuaContent_AppendF(char *out, size_t size, size_t *len, const char *fmt, ...);
bool32 ModLuaContent_PushSonicDef(lua_State *L);
void ModLuaContent_Miss(ModLuaCharMissing *m, const char *section, const char *key, const char *what);
bool32 ModLuaContent_HasField(lua_State *L, int tbl, const char *key);
int ModLuaContent_SubTable(lua_State *L, int tbl, const char *key);
void ModLuaContent_CheckKeys(lua_State *L, int idx, const char *where, const char *const *names, int count, const char *listed);
void ModLuaContent_CheckAnimRefShape(lua_State *L, int idx, const char *where, bool32 allowFalse);
bool32 ModLuaContent_IsLocaleAnimMap(lua_State *L, int idx);
void ModLuaContent_CheckOptAnimRefOrNamedShape(lua_State *L, int idx, const char *where, bool32 allowFalse);
void ModLuaContent_CheckLocaleAnimMapShape(lua_State *L, int idx, const char *where, bool32 allowFalse);
void ModLuaContent_ReadLangTextField(lua_State *L, int idx, const char *where, char *fallbackOut, size_t fallbackSize,
                                     ModCharLangText **byLangOut, u32 *byLangCountOut, bool32 allowFalse, size_t maxTextLen);
bool32 ModLuaContent_ResolveAnimRef(lua_State *L, int idx, const char *where, int ownerMod, ModCharAnimRef *out);
void ModLuaContent_ReadPhysics(lua_State *L, int physIdx, ModCharPhysics *ph);
void ModLuaContent_ReadMoveId(lua_State *L, int idx, const char *where, char *dst);
int ModLuaContent_CheckSlotName(lua_State *L, const char *name, const char *where);
void ModLuaContent_ReadAbilities(lua_State *L, int aIdx, ModCharAbilities *ab);
int ModLuaContent_BoundMoves(const ModCharAbilities *ab, const char **out, int max);
bool32 ModLuaContent_SoundEventRequired(int ev, const char *const *moves, int moveCount, const char **requiredBy);
bool32 ModLuaContent_EffectRequired(int effect, const char *const *moves, int moveCount, const char **requiredBy);
void ModLuaContent_MissingSlot(void *ud, int slot, const char *requiredBy);
void ModLuaContent_CheckShapeKeys(lua_State *L, int collIdx, const char *charId);
void ModLuaContent_MissingShape(void *ud, const char *shape, const char *moveId);
void ModLuaContent_ReadShapes(lua_State *L, int collIdx, const char *charId, int ownerMod, ModCharDef *def);

/* mod_lua_content_char_interactions.c */
const char *ModLuaContent_CharHookName(int hook);
void ModLuaContent_ClearCharHooks(void);
void ModLuaContent_ClearPairHooks(void);
void ModLuaContent_BindPairHooks(lua_State *L, int tblIdx, int interactionIdx, int roleCode, int ownerMod);
ModCharDef *ModLuaContent_NewOwnedDef(lua_State *L);
void ModLuaContent_ReadInteractions(lua_State *L, int iIdx, const char *selfId, bool32 apply);
void ModLuaContent_ReadHooks(lua_State *L, int defIdx, ModCharDef *def);
void ModLuaContent_ApplyCharHooks(lua_State *L, int defIdx, int rosterId);

/* mod_lua_content_char_apply.c */
void ModLuaContent_ApplyCharNormalColors(lua_State *L, int defIdx, ModCharDef *c);
void ModLuaContent_ApplyCharColors(lua_State *L, int defIdx, ModCharDef *c, const char *modId);

#endif /* GUARD_PLATFORM_SHARED_MOD_LUA_CONTENT_INTERNAL_H */
