#ifndef GUARD_PLATFORM_SHARED_JSON_LITE_H
#define GUARD_PLATFORM_SHARED_JSON_LITE_H

#include <stddef.h>

#include "gba/types.h"

typedef enum {
    JSON_NULL = 0,
    JSON_BOOL,
    JSON_NUMBER,
    JSON_STRING,
    JSON_ARRAY,
    JSON_OBJECT,
} JsonType;

typedef struct JsonValue {
    JsonType type;
    bool8 boolVal;
    double numVal;
    char *strVal;
    char **keys;
    struct JsonValue **items;
    size_t count;
    size_t capacity;
} JsonValue;

JsonValue *Json_Parse(const char *text);
JsonValue *Json_ParseFile(const char *path);
void Json_Free(JsonValue *val);

JsonValue *Json_NewNull(void);
JsonValue *Json_NewBool(bool32 b);
JsonValue *Json_NewNumber(double n);
JsonValue *Json_NewString(const char *s);
JsonValue *Json_NewArray(void);
JsonValue *Json_NewObject(void);

bool32 Json_ArrayAppend(JsonValue *arr, JsonValue *item);
bool32 Json_ObjectSet(JsonValue *obj, const char *key, JsonValue *val);

JsonValue *Json_Get(const JsonValue *obj, const char *key);
const char *Json_GetString(const JsonValue *obj, const char *key, const char *fallback);
double Json_GetNumber(const JsonValue *obj, const char *key, double fallback);
int Json_GetInt(const JsonValue *obj, const char *key, int fallback);
bool32 Json_GetBool(const JsonValue *obj, const char *key, bool32 fallback);

bool32 Json_WriteFile(const JsonValue *val, const char *path);

#endif // GUARD_PLATFORM_SHARED_JSON_LITE_H
