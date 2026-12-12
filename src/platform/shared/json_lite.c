#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "platform/shared/json_lite.h"

typedef struct {
    const char *p;
} JsonCursor;

static void SkipWhitespace(JsonCursor *c)
{
    while (*c->p != '\0') {
        unsigned char ch = (unsigned char)*c->p;
        if (ch == ' ' || ch == '\t' || ch == '\n' || ch == '\r') {
            c->p++;
        } else {
            break;
        }
    }
}

static char *DupStringN(const char *s, size_t n)
{
    char *out = (char *)malloc(n + 1);
    if (out != NULL) {
        if (n > 0) {
            memcpy(out, s, n);
        }
        out[n] = '\0';
    }
    return out;
}

static JsonValue *AllocValue(JsonType type)
{
    JsonValue *v = (JsonValue *)calloc(1, sizeof(JsonValue));
    if (v != NULL) {
        v->type = type;
    }
    return v;
}

JsonValue *Json_NewNull(void) { return AllocValue(JSON_NULL); }

JsonValue *Json_NewBool(bool32 b)
{
    JsonValue *v = AllocValue(JSON_BOOL);
    if (v != NULL) {
        v->boolVal = b ? TRUE : FALSE;
    }
    return v;
}

JsonValue *Json_NewNumber(double n)
{
    JsonValue *v = AllocValue(JSON_NUMBER);
    if (v != NULL) {
        v->numVal = n;
    }
    return v;
}

JsonValue *Json_NewString(const char *s)
{
    JsonValue *v = AllocValue(JSON_STRING);
    if (v != NULL) {
        const char *src = (s != NULL) ? s : "";
        v->strVal = DupStringN(src, strlen(src));
        if (v->strVal == NULL) {
            free(v);
            return NULL;
        }
    }
    return v;
}

JsonValue *Json_NewArray(void) { return AllocValue(JSON_ARRAY); }

JsonValue *Json_NewObject(void) { return AllocValue(JSON_OBJECT); }

void Json_Free(JsonValue *val)
{
    if (val == NULL) {
        return;
    }

    if (val->type == JSON_STRING) {
        free(val->strVal);
    } else if (val->type == JSON_ARRAY || val->type == JSON_OBJECT) {
        for (size_t i = 0; i < val->count; i++) {
            if (val->keys != NULL) {
                free(val->keys[i]);
            }
            if (val->items != NULL) {
                Json_Free(val->items[i]);
            }
        }
        free(val->keys);
        free(val->items);
    }

    free(val);
}

bool32 Json_ArrayAppend(JsonValue *arr, JsonValue *item)
{
    if (arr == NULL || arr->type != JSON_ARRAY || item == NULL) {
        return FALSE;
    }
    if (arr->count == arr->capacity) {
        size_t newCap = (arr->capacity == 0) ? 8 : arr->capacity * 2;
        JsonValue **newItems = (JsonValue **)realloc(arr->items, newCap * sizeof(JsonValue *));
        if (newItems == NULL) {
            return FALSE;
        }
        arr->items = newItems;
        arr->capacity = newCap;
    }
    arr->items[arr->count++] = item;
    return TRUE;
}

bool32 Json_ObjectSet(JsonValue *obj, const char *key, JsonValue *val)
{
    if (obj == NULL || obj->type != JSON_OBJECT || key == NULL || val == NULL) {
        return FALSE;
    }
    for (size_t i = 0; i < obj->count; i++) {
        if (strcmp(obj->keys[i], key) == 0) {
            Json_Free(obj->items[i]);
            obj->items[i] = val;
            return TRUE;
        }
    }
    if (obj->count == obj->capacity) {
        size_t newCap = (obj->capacity == 0) ? 8 : obj->capacity * 2;
        char **newKeys = (char **)realloc(obj->keys, newCap * sizeof(char *));
        if (newKeys == NULL) {
            return FALSE;
        }
        obj->keys = newKeys;
        JsonValue **newItems = (JsonValue **)realloc(obj->items, newCap * sizeof(JsonValue *));
        if (newItems == NULL) {
            return FALSE;
        }
        obj->items = newItems;
        obj->capacity = newCap;
    }
    obj->keys[obj->count] = DupStringN(key, strlen(key));
    if (obj->keys[obj->count] == NULL) {
        return FALSE;
    }
    obj->items[obj->count] = val;
    obj->count++;
    return TRUE;
}

static char *ParseRawString(JsonCursor *c)
{
    if (*c->p != '"') {
        return NULL;
    }
    c->p++;

    size_t cap = 32;
    size_t len = 0;
    char *buf = (char *)malloc(cap);
    if (buf == NULL) {
        return NULL;
    }

    while (*c->p != '\0' && *c->p != '"') {
        unsigned char ch = (unsigned char)*c->p++;
        if (ch == '\\') {
            char esc = *c->p++;
            if (esc == '\0') {
                free(buf);
                return NULL;
            }
            switch (esc) {
                case '"':
                    ch = '"';
                    break;
                case '\\':
                    ch = '\\';
                    break;
                case '/':
                    ch = '/';
                    break;
                case 'b':
                    ch = '\b';
                    break;
                case 'f':
                    ch = '\f';
                    break;
                case 'n':
                    ch = '\n';
                    break;
                case 'r':
                    ch = '\r';
                    break;
                case 't':
                    ch = '\t';
                    break;
                case 'u': {
                    unsigned int code = 0;
                    for (int i = 0; i < 4; i++) {
                        char h = c->p[i];
                        if (!isxdigit((unsigned char)h)) {
                            free(buf);
                            return NULL;
                        }
                        code <<= 4;
                        if (h >= '0' && h <= '9')
                            code |= (unsigned int)(h - '0');
                        else if (h >= 'a' && h <= 'f')
                            code |= (unsigned int)(h - 'a' + 10);
                        else
                            code |= (unsigned int)(h - 'A' + 10);
                    }
                    c->p += 4;
                    ch = (unsigned char)(code & 0xFF);
                    break;
                }
                default:
                    ch = (unsigned char)esc;
                    break;
            }
        }
        if (len + 2 > cap) {
            cap *= 2;
            char *nb = (char *)realloc(buf, cap);
            if (nb == NULL) {
                free(buf);
                return NULL;
            }
            buf = nb;
        }
        buf[len++] = (char)ch;
    }

    if (*c->p != '"') {
        free(buf);
        return NULL;
    }
    c->p++;
    buf[len] = '\0';
    return buf;
}

static JsonValue *ParseValue(JsonCursor *c);

static JsonValue *ParseArray(JsonCursor *c)
{
    c->p++; /* '[' */
    JsonValue *arr = Json_NewArray();
    if (arr == NULL) {
        return NULL;
    }
    SkipWhitespace(c);
    if (*c->p == ']') {
        c->p++;
        return arr;
    }
    while (*c->p != '\0') {
        JsonValue *item = ParseValue(c);
        if (item == NULL || !Json_ArrayAppend(arr, item)) {
            Json_Free(item);
            Json_Free(arr);
            return NULL;
        }
        SkipWhitespace(c);
        if (*c->p == ',') {
            c->p++;
            continue;
        }
        if (*c->p == ']') {
            c->p++;
            return arr;
        }
        Json_Free(arr);
        return NULL;
    }
    Json_Free(arr);
    return NULL;
}

static JsonValue *ParseObject(JsonCursor *c)
{
    c->p++; /* '{' */
    JsonValue *obj = Json_NewObject();
    if (obj == NULL) {
        return NULL;
    }
    SkipWhitespace(c);
    if (*c->p == '}') {
        c->p++;
        return obj;
    }
    while (*c->p != '\0') {
        SkipWhitespace(c);
        char *key = ParseRawString(c);
        if (key == NULL) {
            Json_Free(obj);
            return NULL;
        }
        SkipWhitespace(c);
        if (*c->p != ':') {
            free(key);
            Json_Free(obj);
            return NULL;
        }
        c->p++;
        JsonValue *val = ParseValue(c);
        if (val == NULL || !Json_ObjectSet(obj, key, val)) {
            free(key);
            Json_Free(val);
            Json_Free(obj);
            return NULL;
        }
        free(key);
        SkipWhitespace(c);
        if (*c->p == ',') {
            c->p++;
            continue;
        }
        if (*c->p == '}') {
            c->p++;
            return obj;
        }
        Json_Free(obj);
        return NULL;
    }
    Json_Free(obj);
    return NULL;
}

static JsonValue *ParseValue(JsonCursor *c)
{
    SkipWhitespace(c);
    char ch = *c->p;
    if (ch == '{') {
        return ParseObject(c);
    }
    if (ch == '[') {
        return ParseArray(c);
    }
    if (ch == '"') {
        char *s = ParseRawString(c);
        if (s == NULL) {
            return NULL;
        }
        JsonValue *v = AllocValue(JSON_STRING);
        if (v == NULL) {
            free(s);
            return NULL;
        }
        v->strVal = s;
        return v;
    }
    if (strncmp(c->p, "true", 4) == 0) {
        c->p += 4;
        return Json_NewBool(TRUE);
    }
    if (strncmp(c->p, "false", 5) == 0) {
        c->p += 5;
        return Json_NewBool(FALSE);
    }
    if (strncmp(c->p, "null", 4) == 0) {
        c->p += 4;
        return Json_NewNull();
    }
    if (ch == '-' || isdigit((unsigned char)ch)) {
        char *endPtr = NULL;
        double n = strtod(c->p, &endPtr);
        if (endPtr == c->p) {
            return NULL;
        }
        c->p = endPtr;
        return Json_NewNumber(n);
    }
    return NULL;
}

JsonValue *Json_Parse(const char *text)
{
    if (text == NULL) {
        return NULL;
    }
    JsonCursor c;
    c.p = text;
    return ParseValue(&c);
}

JsonValue *Json_ParseFile(const char *path)
{
    if (path == NULL) {
        return NULL;
    }
    FILE *fp = fopen(path, "rb");
    if (fp == NULL) {
        return NULL;
    }
    if (fseek(fp, 0, SEEK_END) != 0) {
        fclose(fp);
        return NULL;
    }
    long sz = ftell(fp);
    if (sz < 0 || fseek(fp, 0, SEEK_SET) != 0) {
        fclose(fp);
        return NULL;
    }
    char *buf = (char *)malloc((size_t)sz + 1);
    if (buf == NULL) {
        fclose(fp);
        return NULL;
    }
    size_t got = fread(buf, 1, (size_t)sz, fp);
    fclose(fp);
    buf[got] = '\0';

    JsonValue *root = Json_Parse(buf);
    free(buf);
    return root;
}

JsonValue *Json_Get(const JsonValue *obj, const char *key)
{
    if (obj == NULL || obj->type != JSON_OBJECT || key == NULL) {
        return NULL;
    }
    for (size_t i = 0; i < obj->count; i++) {
        if (strcmp(obj->keys[i], key) == 0) {
            return obj->items[i];
        }
    }
    return NULL;
}

const char *Json_GetString(const JsonValue *obj, const char *key, const char *fallback)
{
    JsonValue *v = Json_Get(obj, key);
    if (v != NULL && v->type == JSON_STRING && v->strVal != NULL) {
        return v->strVal;
    }
    return fallback;
}

double Json_GetNumber(const JsonValue *obj, const char *key, double fallback)
{
    JsonValue *v = Json_Get(obj, key);
    if (v != NULL && v->type == JSON_NUMBER) {
        return v->numVal;
    }
    return fallback;
}

int Json_GetInt(const JsonValue *obj, const char *key, int fallback)
{
    JsonValue *v = Json_Get(obj, key);
    if (v != NULL && v->type == JSON_NUMBER) {
        return (int)v->numVal;
    }
    return fallback;
}

bool32 Json_GetBool(const JsonValue *obj, const char *key, bool32 fallback)
{
    JsonValue *v = Json_Get(obj, key);
    if (v != NULL && v->type == JSON_BOOL) {
        return v->boolVal ? TRUE : FALSE;
    }
    return fallback;
}

static void WriteIndent(FILE *fp, int indent)
{
    for (int i = 0; i < indent; i++) {
        fputs("  ", fp);
    }
}

static void WriteEscapedString(FILE *fp, const char *s)
{
    fputc('"', fp);
    if (s != NULL) {
        for (const unsigned char *p = (const unsigned char *)s; *p != '\0'; p++) {
            switch (*p) {
                case '"':
                    fputs("\\\"", fp);
                    break;
                case '\\':
                    fputs("\\\\", fp);
                    break;
                case '\n':
                    fputs("\\n", fp);
                    break;
                case '\r':
                    fputs("\\r", fp);
                    break;
                case '\t':
                    fputs("\\t", fp);
                    break;
                default:
                    if (*p < 0x20) {
                        fprintf(fp, "\\u%04x", *p);
                    } else {
                        fputc(*p, fp);
                    }
                    break;
            }
        }
    }
    fputc('"', fp);
}

static void WriteValue(FILE *fp, const JsonValue *v, int indent)
{
    if (v == NULL) {
        fputs("null", fp);
        return;
    }
    switch (v->type) {
        case JSON_NULL:
            fputs("null", fp);
            break;
        case JSON_BOOL:
            fputs(v->boolVal ? "true" : "false", fp);
            break;
        case JSON_NUMBER: {
            long long asInt = (long long)v->numVal;
            if ((double)asInt == v->numVal) {
                fprintf(fp, "%lld", asInt);
            } else {
                fprintf(fp, "%.6g", v->numVal);
            }
            break;
        }
        case JSON_STRING:
            WriteEscapedString(fp, v->strVal);
            break;
        case JSON_ARRAY:
            if (v->count == 0) {
                fputs("[]", fp);
                break;
            }
            fputs("[\n", fp);
            for (size_t i = 0; i < v->count; i++) {
                WriteIndent(fp, indent + 1);
                WriteValue(fp, v->items[i], indent + 1);
                if (i + 1 < v->count) {
                    fputc(',', fp);
                }
                fputc('\n', fp);
            }
            WriteIndent(fp, indent);
            fputc(']', fp);
            break;
        case JSON_OBJECT:
            if (v->count == 0) {
                fputs("{}", fp);
                break;
            }
            fputs("{\n", fp);
            for (size_t i = 0; i < v->count; i++) {
                WriteIndent(fp, indent + 1);
                WriteEscapedString(fp, v->keys[i]);
                fputs(": ", fp);
                WriteValue(fp, v->items[i], indent + 1);
                if (i + 1 < v->count) {
                    fputc(',', fp);
                }
                fputc('\n', fp);
            }
            WriteIndent(fp, indent);
            fputc('}', fp);
            break;
    }
}

bool32 Json_WriteFile(const JsonValue *val, const char *path)
{
    if (val == NULL || path == NULL) {
        return FALSE;
    }
    FILE *fp = fopen(path, "wb");
    if (fp == NULL) {
        return FALSE;
    }
    WriteValue(fp, val, 0);
    fputc('\n', fp);
    fclose(fp);
    return TRUE;
}
