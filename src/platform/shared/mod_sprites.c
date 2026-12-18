/*
 * Animations defined in Lua (sa3.animations, and the animation files of every content folder), and
 * sprite instances from Lua (mod_sprites.h). Pictures live in the picture store, animations in the
 * sprite store and colour lists and looks in the colour store; this file turns a definition into
 * those and keeps the instances. An animation's pictures are at sprites/<its id as a path>/ in any
 * content folder: the latest folder with a file at that path wins, the game's files coming first.
 */
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "global.h"
#include "core.h"
#include "flags.h"
#include "sprite.h"
#include "animation_commands.h"
#include "game/shared/stage/camera.h"
#include "platform/shared/asset_files.h"
#include "platform/shared/color_store.h"
#include "platform/shared/grow_list.h"
#include "platform/shared/mod_loader.h"
#include "platform/shared/mod_lua.h"
#include "platform/shared/mod_sprites.h"
#include "platform/shared/picture_store.h"

typedef struct {
    bool8 visible;
    bool8 worldSpace;
    bool8 flipH;
    bool8 flipV;
    u8 priority;
    u8 oamOrder;
    int ownerMod;
    f32 x;
    f32 y;
    f32 speed;
    f32 rotation;
    f32 scaleX;
    f32 scaleY;
    u16 anim;
    u8 variant;
    u16 colors, look, underwaterColors, underwaterLook;
    SpriteInstance s;
    HitboxSlot extraHitboxes[15];
} ModSpriteInstance;

/* The sprites Lua has spawned and not destroyed (LIMITS_PLAN.md Kind C): a list that grows during
 * play up to 65,535, reached by handle (index and check number), so a destroyed sprite's handle is
 * refused and never reaches the sprite that took its slot. */
static GrowList sInstances; /* of ModSpriteInstance */
static bool8 sReplaced[MOD_SPRITE_ANIM_BASE];
/* the content's animation numbers (past the game's) this file made, by number - MOD_SPRITE_ANIM_BASE */
static GrowList sOwned; /* of bool8 */

static void InitLists(void)
{
    if (sInstances.itemSize == 0) {
        GrowList_Init(&sInstances, sizeof(ModSpriteInstance), GROW_LIST_CEILING, "sprites spawned at once");
    }
    if (sOwned.itemSize == 0) {
        GrowList_Init(&sOwned, sizeof(bool8), GROW_LIST_CEILING_ANIMS, "animations");
    }
}

static bool8 IsOwned(int number)
{
    const bool8 *o = (number >= MOD_SPRITE_ANIM_BASE) ? (const bool8 *)GrowList_At(&sOwned, (u32)(number - MOD_SPRITE_ANIM_BASE)) : NULL;
    return o != NULL && *o;
}

static void SetOwned(int number)
{
    InitLists();
    while (number >= MOD_SPRITE_ANIM_BASE && sOwned.count <= (u32)(number - MOD_SPRITE_ANIM_BASE)) {
        if (GrowList_Add(&sOwned, NULL, 0) == NULL) {
            return; /* past the animations' ceiling: the sprite store refused the number already */
        }
    }
    if (number >= MOD_SPRITE_ANIM_BASE) {
        *GROW_LIST_AT(&sOwned, bool8, number - MOD_SPRITE_ANIM_BASE) = TRUE;
    }
}

/* A handle's parts as Lua keeps them: the index (low 16 bits) and the check number. */
static GrowHandle HandleOf(int idx, u32 gen) { return (idx >= 0 && idx <= 0xFFFF) ? (GrowHandle)((gen << 16) | (u32)idx) : GROW_HANDLE_NONE; }

static bool32 Fail(char *err, size_t errSize, const char *fmt, const char *a, const char *b)
{
    if (err != NULL && errSize > 0) {
        snprintf(err, errSize, fmt, a ? a : "", b ? b : "");
    }
    return FALSE;
}

static const char *ModIdOf(int ownerMod)
{
    const char *id = (ownerMod >= 0) ? ModLua_ModId(ownerMod) : NULL;
    return id ? id : "";
}

/* A path inside the mod's folder; FALSE for one that leaves it. */
static bool32 ModPath(const char *root, const char *rel, char *out, size_t outSize)
{
    if (rel == NULL || rel[0] == '\0' || rel[0] == '/' || strstr(rel, "..") != NULL || root == NULL) {
        return FALSE;
    }
    snprintf(out, outSize, "%s/%s", root, rel);
    return TRUE;
}

const SpriteAssetSet *ModSprite_GetTables(void) { return SpriteStore_Tables(); }

int ModSprite_VariantCount(int animId)
{
    SpriteStoreAnim a;
    return SpriteStore_GetAnim(animId, &a) ? a.variantCount : 0;
}

/* ------------------------------------------------------------------ */
/* Colours                                                             */
/* ------------------------------------------------------------------ */

static int HexDigit(char c)
{
    if (c >= '0' && c <= '9') {
        return c - '0';
    }
    c = (char)tolower((unsigned char)c);
    return (c >= 'a' && c <= 'f') ? c - 'a' + 10 : -1;
}

bool32 ModSprite_ParseColor(const char *s, u32 *outRgba)
{
    int d[8], n = 0;
    if (s == NULL) {
        return FALSE;
    }
    if (*s == '#') {
        s++;
    }
    for (; s[n] != '\0'; n++) {
        if (n >= 8 || (d[n] = HexDigit(s[n])) < 0) {
            return FALSE;
        }
    }
    if (n == 3) {
        *outRgba = RGBA(d[0] * 17, d[1] * 17, d[2] * 17, 255);
    } else if (n == 6 || n == 8) {
        *outRgba = RGBA(d[0] * 16 + d[1], d[2] * 16 + d[3], d[4] * 16 + d[5], (n == 8) ? d[6] * 16 + d[7] : 255);
    } else {
        return FALSE;
    }
    return TRUE;
}

static bool32 ColorFromJson(const JsonValue *v, u32 *out)
{
    if (v->type == JSON_STRING) {
        return ModSprite_ParseColor(v->strVal, out);
    }
    if (v->type == JSON_ARRAY && (v->count == 3 || v->count == 4)) {
        int c[4] = { 0, 0, 0, 255 };
        for (size_t i = 0; i < v->count; i++) {
            if (v->items[i]->type != JSON_NUMBER || v->items[i]->numVal < 0 || v->items[i]->numVal > 255) {
                return FALSE;
            }
            c[i] = (int)v->items[i]->numVal;
        }
        *out = RGBA(c[0], c[1], c[2], c[3]);
        return TRUE;
    }
    return FALSE;
}

u16 ModSprite_ColorsFromJson(const JsonValue *v, const char *name, int ownerMod, const char *modRootDir, char *err, size_t errSize)
{
    u32 rgba[256];
    u16 c555[256];
    bool32 exact = FALSE;
    int count = 0;
    char reason[200];
    if (v == NULL) {
        Fail(err, errSize, "no colour list given%s%s", NULL, NULL);
        return COLORS_NONE;
    }
    if (v->type == JSON_STRING) {
        const char *s = v->strVal;
        size_t len = strlen(s);
        bool32 isFile = len > 4 && (strcmp(s + len - 4, ".pal") == 0 || strcmp(s + len - 4, ".gpl") == 0 || strcmp(s + len - 4, ".hex") == 0);
        if (!isFile) {
            u16 id = Colors_Find(s);
            if (id == COLORS_NONE) {
                Fail(err, errSize, "there is no colour list named \"%s\"%s", s, NULL);
            }
            return id;
        }
        {
            char path[1536];
            size_t size = 0;
            u8 *data;
            if (!ModPath(modRootDir, s, path, sizeof(path)) || (data = AssetFiles_ReadFile(path, &size)) == NULL) {
                Fail(err, errSize, "cannot read the colour list file \"%s\"%s", s, NULL);
                return COLORS_NONE;
            }
            count = Colors_Parse(data, size, rgba, c555, &exact, reason, sizeof(reason));
            free(data);
            if (count <= 0) {
                Fail(err, errSize, "%s: %s", s, reason);
                return COLORS_NONE;
            }
        }
    } else if (v->type == JSON_ARRAY) {
        if (v->count == 0 || v->count > 256) {
            Fail(err, errSize, "a colour list has 1 to 256 colours%s%s", NULL, NULL);
            return COLORS_NONE;
        }
        for (size_t i = 0; i < v->count; i++) {
            if (!ColorFromJson(v->items[i], &rgba[i])) {
                char at[32];
                snprintf(at, sizeof(at), "%d", (int)i + 1);
                Fail(err, errSize, "colour %s of the list is not \"#rrggbb\" or {r, g, b}%s", at, NULL);
                return COLORS_NONE;
            }
        }
        count = (int)v->count;
    } else {
        Fail(err, errSize, "a colour list is a list's name, a .pal / .gpl / .hex file or a table of colours%s%s", NULL, NULL);
        return COLORS_NONE;
    }
    {
        u16 id = Colors_Set(name, rgba, exact ? c555 : NULL, count, ModIdOf(ownerMod));
        if (id == COLORS_NONE) {
            Fail(err, errSize, "%s%s", ColorStore_FullReason(), NULL);
        }
        return id;
    }
}

/* An amount: 0..1 as a fraction, more than 1 as 0..255. */
static bool32 AmountFromJson(const JsonValue *v, u8 *out)
{
    double a;
    if (v == NULL || v->type != JSON_NUMBER || v->numVal < 0) {
        return FALSE;
    }
    a = v->numVal;
    *out = (u8)((a <= 1.0) ? (a * 255.0 + 0.5) : (a > 255.0 ? 255.0 : a));
    return TRUE;
}

/* One effect of a look ("replace", "tint", "lighten", "darken", "flash", "alpha") into look `id`. */
static bool32 LookOpFromJson(u16 id, const char *key, const JsonValue *v, char *err, size_t errSize)
{
    u8 amount;
    u32 color;
    if (strcmp(key, "replace") == 0) {
        if (v->type != JSON_OBJECT) {
            return Fail(err, errSize, "a look's \"replace\" is a table of \"#rrggbb\" = \"#rrggbb\"%s%s", NULL, NULL);
        }
        for (size_t i = 0; i < v->count; i++) {
            u32 from, to;
            if (!ModSprite_ParseColor(v->keys[i], &from) || !ColorFromJson(v->items[i], &to)) {
                return Fail(err, errSize, "a look's \"replace\": \"%s\" is not a colour or has no colour to become%s", v->keys[i], NULL);
            }
            Look_AddReplace(id, from, to);
        }
        return Look_AddOp(id, LOOK_OP_REPLACE, 0, 0) ? TRUE : Fail(err, errSize, "a look has at most 65,535 effects%s%s", NULL, NULL);
    }
    if (strcmp(key, "tint") == 0) {
        const JsonValue *c = NULL, *a = NULL;
        if (v->type == JSON_ARRAY && v->count == 2) {
            c = v->items[0];
            a = v->items[1];
        } else if (v->type == JSON_OBJECT) {
            c = Json_Get(v, "color");
            a = Json_Get(v, "amount");
        }
        if (c == NULL || !ColorFromJson(c, &color) || !AmountFromJson(a, &amount)) {
            return Fail(err, errSize, "a look's \"tint\" is { \"#rrggbb\", amount } with amount 0..1%s%s", NULL, NULL);
        }
        return Look_AddOp(id, LOOK_OP_TINT, amount, color) ? TRUE : Fail(err, errSize, "a look has at most 65,535 effects%s%s", NULL, NULL);
    }
    if (strcmp(key, "lighten") == 0 || strcmp(key, "darken") == 0 || strcmp(key, "alpha") == 0) {
        if (!AmountFromJson(v, &amount)) {
            return Fail(err, errSize, "a look's \"%s\" is an amount 0..1%s", key, NULL);
        }
        return Look_AddOp(id, strcmp(key, "lighten") == 0 ? LOOK_OP_LIGHTEN : strcmp(key, "darken") == 0 ? LOOK_OP_DARKEN : LOOK_OP_ALPHA,
                          amount, 0)
                   ? TRUE
                   : Fail(err, errSize, "a look has at most 65,535 effects%s%s", NULL, NULL);
    }
    if (strcmp(key, "flash") == 0) {
        if (!ColorFromJson(v, &color)) {
            return Fail(err, errSize, "a look's \"flash\" is a colour \"#rrggbb\"%s%s", NULL, NULL);
        }
        return Look_AddOp(id, LOOK_OP_FLASH, 0, color) ? TRUE : Fail(err, errSize, "a look has at most 65,535 effects%s%s", NULL, NULL);
    }
    if (strcmp(key, "name") == 0 || strcmp(key, "map") == 0) {
        return TRUE; /* the name is set by the caller; a Lua map by the Lua layer */
    }
    return Fail(err, errSize, "a look has no effect \"%s\" (replace, tint, lighten, darken, flash, alpha, map)%s", key, NULL);
}

u16 ModSprite_LookFromJson(const JsonValue *v, int ownerMod, char *err, size_t errSize)
{
    static const char *const kOrder[] = { "replace", "tint", "lighten", "darken", "flash", "alpha" };
    const char *name;
    u16 id;
    if (v != NULL && v->type == JSON_STRING) {
        id = Look_Find(v->strVal);
        if (id == LOOK_NONE) {
            Fail(err, errSize, "there is no look named \"%s\"%s", v->strVal, NULL);
        }
        return id;
    }
    if (v == NULL || (v->type != JSON_OBJECT && v->type != JSON_ARRAY)) {
        Fail(err, errSize, "a look is a table of effects or a look's name%s%s", NULL, NULL);
        return LOOK_NONE;
    }
    id = Look_Create(ModIdOf(ownerMod));
    if (id == LOOK_NONE) {
        Fail(err, errSize, "%s%s", ColorStore_FullReason(), NULL);
        return LOOK_NONE;
    }
    if (v->type == JSON_ARRAY) {
        /* { {tint = ...}, {alpha = ...} }: effects in the order given */
        for (size_t i = 0; i < v->count; i++) {
            const JsonValue *e = v->items[i];
            for (size_t k = 0; e->type == JSON_OBJECT && k < e->count; k++) {
                if (!LookOpFromJson(id, e->keys[k], e->items[k], err, errSize)) {
                    Look_Free(id);
                    return LOOK_NONE;
                }
            }
        }
        return id;
    }
    for (size_t k = 0; k < v->count; k++) {
        bool32 known = strcmp(v->keys[k], "name") == 0 || strcmp(v->keys[k], "map") == 0;
        for (size_t o = 0; o < ARRAY_COUNT(kOrder); o++) {
            known |= strcmp(v->keys[k], kOrder[o]) == 0;
        }
        if (!known) {
            LookOpFromJson(id, v->keys[k], v->items[k], err, errSize);
            Look_Free(id);
            return LOOK_NONE;
        }
    }
    for (size_t o = 0; o < ARRAY_COUNT(kOrder); o++) {
        const JsonValue *e = Json_Get(v, kOrder[o]);
        if (e != NULL && !LookOpFromJson(id, kOrder[o], e, err, errSize)) {
            Look_Free(id);
            return LOOK_NONE;
        }
    }
    name = Json_GetString(v, "name", NULL);
    if (name != NULL) {
        Look_SetName(id, name);
    }
    return id;
}

/* ------------------------------------------------------------------ */
/* Loading                                                             */
/* ------------------------------------------------------------------ */

static JsonValue *CopyJson(const JsonValue *v)
{
    JsonValue *o;
    switch (v->type) {
        case JSON_BOOL:
            return Json_NewBool(v->boolVal);
        case JSON_NUMBER:
            return Json_NewNumber(v->numVal);
        case JSON_STRING:
            return Json_NewString(v->strVal);
        case JSON_ARRAY:
            o = Json_NewArray();
            for (size_t i = 0; i < v->count; i++) {
                Json_ArrayAppend(o, CopyJson(v->items[i]));
            }
            return o;
        case JSON_OBJECT:
            o = Json_NewObject();
            for (size_t i = 0; i < v->count; i++) {
                Json_ObjectSet(o, v->keys[i], CopyJson(v->items[i]));
            }
            return o;
        default:
            return Json_NewNull();
    }
}

static JsonValue *BoxJson(const JsonValue *box)
{
    /* { left, top, right, bottom } or [l, t, r, b] -> [l, t, r, b] */
    JsonValue *a;
    if (box->type != JSON_OBJECT) {
        return CopyJson(box);
    }
    a = Json_NewArray();
    Json_ArrayAppend(a, Json_NewNumber(Json_GetNumber(box, "left", 0)));
    Json_ArrayAppend(a, Json_NewNumber(Json_GetNumber(box, "top", 0)));
    Json_ArrayAppend(a, Json_NewNumber(Json_GetNumber(box, "right", 0)));
    Json_ArrayAppend(a, Json_NewNumber(Json_GetNumber(box, "bottom", 0)));
    return a;
}

/* One "show" step (and the steps before it) of a `frames` entry. */
static void AppendFrameSteps(JsonValue *variant, const JsonValue *fr, const char *pictureName, int defaultTime)
{
    JsonValue *show = Json_NewObject(), *v, *boxes = NULL;
    if ((v = Json_Get(fr, "sound")) != NULL) {
        JsonValue *step = Json_NewObject();
        Json_ObjectSet(step, "sound", CopyJson(v));
        Json_ArrayAppend(variant, step);
    }
    if ((v = Json_Get(fr, "move")) != NULL || (v = Json_Get(fr, "translate")) != NULL) {
        JsonValue *step = Json_NewObject(), *xy = Json_NewArray();
        Json_ArrayAppend(xy, Json_NewNumber(v->type == JSON_ARRAY && v->count > 0 ? v->items[0]->numVal : Json_GetNumber(v, "x", 0)));
        Json_ArrayAppend(xy, Json_NewNumber(v->type == JSON_ARRAY && v->count > 1 ? v->items[1]->numVal : Json_GetNumber(v, "y", 0)));
        Json_ObjectSet(step, "move", xy);
        Json_ArrayAppend(variant, step);
    }
    if ((v = Json_Get(fr, "colors")) != NULL && v->type == JSON_STRING) {
        JsonValue *step = Json_NewObject();
        Json_ObjectSet(step, "colors", CopyJson(v));
        Json_ArrayAppend(variant, step);
    }
    if ((v = Json_Get(fr, "look")) != NULL && v->type == JSON_STRING) {
        JsonValue *step = Json_NewObject();
        Json_ObjectSet(step, "look", CopyJson(v));
        Json_ArrayAppend(variant, step);
    }
    if ((v = Json_Get(fr, "priority")) != NULL) {
        JsonValue *step = Json_NewObject();
        Json_ObjectSet(step, "priority", CopyJson(v));
        Json_ArrayAppend(variant, step);
    }
    if ((v = Json_Get(fr, "order")) != NULL || (v = Json_Get(fr, "oam_order")) != NULL) {
        JsonValue *step = Json_NewObject();
        Json_ObjectSet(step, "order", CopyJson(v));
        Json_ArrayAppend(variant, step);
    }
    Json_ObjectSet(show, "show", Json_NewString(pictureName));
    Json_ObjectSet(show, "time", Json_NewNumber(Json_GetNumber(fr, "time", Json_GetNumber(fr, "duration", defaultTime))));
    if ((v = Json_Get(fr, "origin")) != NULL) {
        Json_ObjectSet(show, "origin", CopyJson(v));
    }
    /* the boxes (Step 3C2): the old names go on to the store, which refuses them with the new ones */
    static const char *const kBoxes[] = { "hurtbox", "attack", "hitbox", "attackbox" };
    for (size_t i = 0; i < ARRAY_COUNT(kBoxes); i++) {
        if ((v = Json_Get(fr, kBoxes[i])) != NULL) {
            Json_ObjectSet(show, kBoxes[i], BoxJson(v));
        }
    }
    if ((v = Json_Get(fr, "collision")) != NULL) {
        Json_ObjectSet(show, "collision", CopyJson(v));
    }
    if ((v = Json_Get(fr, "hitboxes")) != NULL) {
        if (v->type == JSON_OBJECT) {
            boxes = Json_NewObject();
            for (size_t i = 0; i < v->count; i++) {
                Json_ObjectSet(boxes, v->keys[i], BoxJson(v->items[i]));
            }
        } else {
            boxes = CopyJson(v); /* refused by the store, with what it should be */
        }
        Json_ObjectSet(show, "hitboxes", boxes);
    }
    Json_ArrayAppend(variant, show);
}

/* The pictures one load cuts from a sheet, by name: a list sized by the sheet (up to 65,535). */
typedef struct {
    GrowList named; /* of SpriteStoreNamedPicture; each name is allocated */
} LoadPictures;
#define PIC_COUNT(p)   ((int)(p)->named.count)
#define PIC_NAME(p, i) (GROW_LIST_AT(&(p)->named, SpriteStoreNamedPicture, (i))->name)

static bool32 AddPicture(LoadPictures *pics, int number, u32 picture, char *err, size_t errSize)
{
    char name[24], why[160];
    SpriteStoreNamedPicture *e;
    char *copy;
    snprintf(name, sizeof(name), "frame%d", number);
    copy = strdup(name);
    e = (copy != NULL) ? (SpriteStoreNamedPicture *)GrowList_Add(&pics->named, why, sizeof(why)) : NULL;
    if (e == NULL) {
        free(copy);
        return Fail(err, errSize, "\"sheet\": %s%s", copy != NULL ? why : "out of memory", NULL);
    }
    e->name = copy;
    e->picture = picture;
    return TRUE;
}

static void FreePictures(LoadPictures *pics)
{
    for (int i = 0; i < PIC_COUNT(pics); i++) {
        free((char *)PIC_NAME(pics, i));
    }
    GrowList_Free(&pics->named);
}

/* The file at `path` (a content path such as "sprites/author/bolt/sheet.png"): the latest content
 * folder's, else the game's. */
static bool32 LocateContentFile(const char *path, char *out, size_t outSize, bool32 *isGame)
{
    char key[512];
    const char *modPath;
    const char *dot = strrchr(path, '.'), *slash = strrchr(path, '/');
    snprintf(key, sizeof(key), "%s", path);
    if (dot != NULL && (slash == NULL || dot > slash)) {
        key[dot - path] = '\0';
    }
    modPath = ModAsset_FilePath(key, NULL);
    if (modPath != NULL) {
        snprintf(out, outSize, "%s", modPath);
        *isGame = FALSE;
        return TRUE;
    }
    *isGame = TRUE;
    return AssetFiles_Locate(path, out, outSize);
}

static bool32 CutSheet(const JsonValue *def, const char *folder, const char *modId, LoadPictures *pics, JsonValue *frames,
                       char *err, size_t errSize)
{
    const char *sheetRel = Json_GetString(def, "sheet", NULL);
    const JsonValue *grid = Json_Get(def, "grid"), *fr = Json_Get(def, "frames");
    char path[1536], at[700], reason[200];
    bool32 isGame = FALSE;
    u32 sheet;
    const Picture *sp;
    int sheetW, sheetH;
    if (sheetRel == NULL || sheetRel[0] == '\0' || sheetRel[0] == '/' || strstr(sheetRel, "..") != NULL) {
        return Fail(err, errSize, "\"sheet\" is the name of a .png in the animation's folder (%s)%s", folder, NULL);
    }
    snprintf(at, sizeof(at), "%s/%s", folder, sheetRel);
    if (!LocateContentFile(at, path, sizeof(path), &isGame)) {
        return Fail(err, errSize, "\"sheet\": no file %s in any content folder%s", at, NULL);
    }
    sheet = Pictures_Load(path, isGame, isGame ? "" : modId, reason, sizeof(reason));
    if (sheet == PICTURE_NONE) {
        return Fail(err, errSize, "%s: %s", sheetRel, reason);
    }
    sp = Picture_Get(sheet);
    if (sp == NULL) {
        return Fail(err, errSize, "%s: missing sheet picture", sheetRel, NULL);
    }
    sheetW = sp->width;
    sheetH = sp->height;
    if (fr != NULL && fr->type == JSON_ARRAY) {
        for (size_t i = 0; i < fr->count; i++) {
            const JsonValue *f = fr->items[i];
            int x = Json_GetInt(f, "x", -1), y = Json_GetInt(f, "y", -1), w = Json_GetInt(f, "w", Json_GetInt(f, "width", 0)),
                h = Json_GetInt(f, "h", Json_GetInt(f, "height", 0));
            if (Json_Get(f, "picture") != NULL) {
                continue; /* a frame with its own file */
            }
            if (grid != NULL && x < 0) {
                /* a cell of the grid, counted left to right and top to bottom: the entry's number
                 * (or its "cell"), else the entry's place in the list */
                int gw = Json_GetInt(grid, "w", Json_GetInt(grid, "width", 0)), gh = Json_GetInt(grid, "h", Json_GetInt(grid, "height", 0));
                int across = (gw > 0) ? sheetW / gw : 0;
                int cell = (f->type == JSON_NUMBER) ? (int)f->numVal : Json_GetInt(f, "cell", (int)i);
                if (gw <= 0 || gh <= 0 || across == 0) {
                    return Fail(err, errSize, "\"grid\" needs w and h no larger than the sheet%s%s", NULL, NULL);
                }
                if (cell < 0) {
                    return Fail(err, errSize, "a grid cell is 0 or more%s%s", NULL, NULL);
                }
                x = (cell % across) * gw;
                y = (cell / across) * gh;
                w = gw;
                h = gh;
            }
            if (x < 0 || y < 0 || w <= 0 || h <= 0 || x + w > sheetW || y + h > sheetH) {
                char at[16];
                snprintf(at, sizeof(at), "%d", (int)i + 1);
                return Fail(err, errSize, "frame %s: its rectangle (x, y, w, h) is not inside the sheet%s", at, NULL);
            }
            if (!AddPicture(pics, (int)i + 1, Pictures_Cut(sheet, x, y, w, h, modId), err, errSize)) {
                return FALSE;
            }
        }
    } else if (grid != NULL) {
        /* no frames: every cell of the grid that is not empty, in order */
        int gw = Json_GetInt(grid, "w", Json_GetInt(grid, "width", 0)), gh = Json_GetInt(grid, "h", Json_GetInt(grid, "height", 0));
        bool32 sheetFullColor = sp->fullColor;
        const u32 *sheetRgba = sp->rgba;
        const u8 *sheetPixels = sp->pixels;
        if (gw <= 0 || gh <= 0 || gw > sheetW || gh > sheetH) {
            return Fail(err, errSize, "\"grid\" needs w and h no larger than the sheet%s%s", NULL, NULL);
        }
        for (int y = 0; y + gh <= sheetH; y += gh) {
            for (int x = 0; x + gw <= sheetW; x += gw) {
                bool32 empty = TRUE;
                for (int yy = y; empty && yy < y + gh; yy++) {
                    for (int xx = x; empty && xx < x + gw; xx++) {
                        empty = sheetFullColor ? ((sheetRgba[yy * sheetW + xx] >> 24) == 0) : (sheetPixels[yy * sheetW + xx] == 0);
                    }
                }
                if (empty) {
                    continue;
                }
                if (!AddPicture(pics, PIC_COUNT(pics) + 1, Pictures_Cut(sheet, x, y, gw, gh, modId), err, errSize)) {
                    return FALSE;
                }
                Json_ArrayAppend(frames, Json_NewObject());
            }
        }
    }
    return TRUE;
}

/* Step 3A's variant form: { frames = { { frame = k, duration, sound, ... }, ... }, loop_frame = n,
 * loop = false }, each entry one of the animation's "frames" (counted from 0) with its fields over
 * the frame's own. As steps; NULL with err filled when an entry names no frame. */
static JsonValue *VariantFromEntries(const JsonValue *v, const JsonValue *frames, const char *const *names, int defaultTime, char *err,
                                     size_t errSize)
{
    const JsonValue *entries = Json_Get(v, "frames"), *loopFrame = Json_Get(v, "loop_frame");
    JsonValue *variant = Json_NewArray(), *last = Json_NewObject();
    int loopStep = 0;
    for (size_t i = 0; entries != NULL && entries->type == JSON_ARRAY && i < entries->count; i++) {
        const JsonValue *e = entries->items[i];
        int k = Json_GetInt(e, "frame", -1);
        const JsonValue *fr;
        JsonValue *merged;
        if (frames == NULL || k < 0 || (size_t)k >= frames->count) {
            Json_Free(variant);
            Json_Free(last);
            Fail(err, errSize, "a variant's \"frame\" is one of the animation's frames, counted from 0%s%s", NULL, NULL);
            return NULL;
        }
        fr = frames->items[k];
        merged = CopyJson(fr);
        for (size_t j = 0; e->type == JSON_OBJECT && j < e->count; j++) {
            if (strcmp(e->keys[j], "frame") != 0) {
                Json_ObjectSet(merged, e->keys[j], CopyJson(e->items[j]));
            }
        }
        if (loopFrame != NULL && loopFrame->type == JSON_NUMBER && (int)loopFrame->numVal == (int)i) {
            loopStep = (int)variant->count;
        }
        if (Json_Get(fr, "sound") != NULL && Json_Get(e, "sound") != NULL) {
            /* the frame's sound and the step's both play */
            JsonValue *step = Json_NewObject();
            Json_ObjectSet(step, "sound", CopyJson(Json_Get(fr, "sound")));
            Json_ArrayAppend(variant, step);
        }
        AppendFrameSteps(variant, merged, names[k], Json_GetInt(e, "duration", Json_GetInt(e, "time", defaultTime)));
        Json_Free(merged);
    }
    if (Json_GetBool(v, "loop", TRUE) && !(loopFrame != NULL && loopFrame->type == JSON_BOOL && !loopFrame->boolVal)) {
        Json_ObjectSet(last, "loop", Json_NewNumber(loopStep));
    } else {
        Json_ObjectSet(last, "end", Json_NewBool(TRUE));
    }
    Json_ArrayAppend(variant, last);
    return variant;
}

/* The description in the animation file's shape, with every picture named. */
static JsonValue *Canonical(const JsonValue *def, const char *folder, const char *modId, LoadPictures *pics, char *err, size_t errSize)
{
    JsonValue *out = Json_NewObject(), *v, *gridFrames = Json_NewArray();
    const JsonValue *frames = Json_Get(def, "frames");
    static const char *const kCopy[] = { "origin", "same_as", "colors", "recolors", "row", "collision", "hitboxes" };
    static const char *const kBoxes[] = { "hurtbox", "attack", "hitbox", "attackbox" }; /* the old names are refused by the store */
    for (size_t i = 0; i < ARRAY_COUNT(kCopy); i++) {
        if ((v = Json_Get(def, kCopy[i])) != NULL) {
            Json_ObjectSet(out, kCopy[i], CopyJson(v));
        }
    }
    for (size_t i = 0; i < ARRAY_COUNT(kBoxes); i++) {
        if ((v = Json_Get(def, kBoxes[i])) != NULL) {
            Json_ObjectSet(out, kBoxes[i], BoxJson(v));
        }
    }
    if (Json_Get(def, "sheet") != NULL) {
        if (!CutSheet(def, folder, modId, pics, gridFrames, err, errSize)) {
            Json_Free(out);
            Json_Free(gridFrames);
            return NULL;
        }
        if (frames == NULL) {
            frames = gridFrames;
        }
    }
    {
        /* a grid's anchor and duration are the defaults of every frame */
        const JsonValue *grid = Json_Get(def, "grid");
        if (Json_Get(out, "origin") == NULL && Json_Get(grid, "anchor_x") != NULL) {
            JsonValue *o = Json_NewArray();
            Json_ArrayAppend(o, Json_NewNumber(Json_GetNumber(grid, "anchor_x", 0)));
            Json_ArrayAppend(o, Json_NewNumber(Json_GetNumber(grid, "anchor_y", 0)));
            Json_ObjectSet(out, "origin", o);
        }
    }
    if ((v = Json_Get(def, "variants")) != NULL && v->type == JSON_ARRAY && v->count > 0 && v->items[0]->type == JSON_OBJECT) {
        /* Step 3A's form: variants that play the animation's frames by number */
        /* each frame's picture name, as many as the frames (the names stay in `def` and `pics`) */
        size_t frameCount = (frames != NULL && frames->type == JSON_ARRAY) ? frames->count : 0;
        const char **names = (const char **)calloc(frameCount ? frameCount : 1, sizeof(const char *));
        const JsonValue *grid = Json_Get(def, "grid");
        int defaultTime = Json_GetInt(def, "time", Json_GetInt(def, "duration", Json_GetInt(grid, "duration", Json_GetInt(grid, "time", 6))));
        int sheetIndex = 0;
        JsonValue *variants = Json_NewArray();
        if (names == NULL) {
            Json_Free(variants);
            Json_Free(out);
            Json_Free(gridFrames);
            Fail(err, errSize, "out of memory%s%s", NULL, NULL);
            return NULL;
        }
        for (size_t i = 0; i < frameCount; i++) {
            const char *picture = Json_GetString(frames->items[i], "picture", NULL);
            if (picture == NULL && sheetIndex < PIC_COUNT(pics)) {
                picture = PIC_NAME(pics, sheetIndex++);
            }
            names[i] = picture ? picture : "";
        }
        for (size_t vi = 0; vi < v->count; vi++) {
            JsonValue *variant = VariantFromEntries(v->items[vi], frames, names, defaultTime, err, errSize);
            if (variant == NULL) {
                free(names);
                Json_Free(variants);
                Json_Free(out);
                Json_Free(gridFrames);
                return NULL;
            }
            Json_ArrayAppend(variants, variant);
        }
        free(names);
        Json_ObjectSet(out, "variants", variants);
    } else if (v != NULL) {
        Json_ObjectSet(out, "variants", CopyJson(v));
    } else if (frames != NULL && frames->type == JSON_ARRAY && frames->count > 0) {
        /* one variant: the frames in order, then round again from "loop_frame" (default the first;
         * false, or "loop": false, stops on the last) */
        JsonValue *variants = Json_NewArray(), *variant = Json_NewArray(), *last = Json_NewObject();
        const JsonValue *grid = Json_Get(def, "grid"), *loopFrame = Json_Get(def, "loop_frame");
        int defaultTime = Json_GetInt(def, "time", Json_GetInt(def, "duration", Json_GetInt(grid, "duration", Json_GetInt(grid, "time", 6))));
        int sheetIndex = 0, loopStep = 0;
        for (size_t i = 0; i < frames->count; i++) {
            const JsonValue *fr = frames->items[i];
            const char *picture = Json_GetString(fr, "picture", NULL);
            if (picture == NULL) {
                if (sheetIndex >= PIC_COUNT(pics)) {
                    Json_Free(out);
                    Json_Free(gridFrames);
                    Json_Free(variants);
                    Json_Free(variant);
                    Json_Free(last);
                    Fail(err, errSize, "a frame names no \"picture\" and there is no \"sheet\" to cut it from%s%s", NULL, NULL);
                    return NULL;
                }
                picture = PIC_NAME(pics, sheetIndex++);
            }
            if (loopFrame != NULL && loopFrame->type == JSON_NUMBER && (int)loopFrame->numVal == (int)i) {
                loopStep = (int)variant->count;
            }
            AppendFrameSteps(variant, fr, picture, defaultTime);
        }
        if (loopFrame != NULL && loopFrame->type == JSON_NUMBER && (loopFrame->numVal < 0 || loopFrame->numVal >= frames->count)) {
            Json_Free(out);
            Json_Free(gridFrames);
            Json_Free(variants);
            Json_Free(variant);
            Json_Free(last);
            Fail(err, errSize, "\"loop_frame\" is one of the frames, counted from 0%s%s", NULL, NULL);
            return NULL;
        }
        if (Json_GetBool(def, "loop", TRUE) && !(loopFrame != NULL && loopFrame->type == JSON_BOOL && !loopFrame->boolVal)) {
            Json_ObjectSet(last, "loop", Json_NewNumber(loopStep));
        } else {
            Json_ObjectSet(last, "end", Json_NewBool(TRUE));
        }
        Json_ArrayAppend(variant, last);
        Json_ArrayAppend(variants, variant);
        Json_ObjectSet(out, "variants", variants);
    } else if (Json_Get(def, "same_as") == NULL) {
        Json_Free(out);
        Json_Free(gridFrames);
        Fail(err, errSize, "an animation needs \"frames\" or \"variants\"%s%s", NULL, NULL);
        return NULL;
    }
    Json_Free(gridFrames);
    return out;
}

/* Whether any picture of the animation is full colour. */
static bool32 HasFullColor(int number)
{
    SpriteStoreAnim a;
    if (!SpriteStore_GetAnim(number, &a)) {
        return FALSE;
    }
    for (int f = 0; f < a.frameCount; f++) {
        const Picture *p = Picture_Get(a.frames[f].picture);
        if (p != NULL && p->fullColor) {
            return TRUE;
        }
    }
    return FALSE;
}

/* Builds `number` from a definition (sa3.animations). Its pictures are at sprites/<id as a path>/. */
static bool32 BuildFromDef(int number, const char *id, const JsonValue *def, int ownerMod, char *err, size_t errSize)
{
    LoadPictures pics;
    const char *modId = ModIdOf(ownerMod);
    char folder[SPRITE_NAME_MAX + 16], file[SPRITE_NAME_MAX], reason[256];
    JsonValue *canon;
    bool32 ok;

    GrowList_Init(&pics.named, sizeof(SpriteStoreNamedPicture), GROW_LIST_CEILING, "pictures in one sheet");
    if (Json_Get(def, "folder") != NULL) {
        return Fail(err, errSize, "\"folder\": an animation's pictures are at sprites/<its id as a path>/ in a content folder%s%s", NULL,
                    NULL);
    }
    {
        /* `pictures`: the animation whose folder holds the pictures (default: this one) */
        const JsonValue *pv = Json_Get(def, "pictures");
        if (pv != NULL && (pv->type != JSON_STRING || pv->strVal[0] == '\0')) {
            return Fail(err, errSize, "\"pictures\" is the id of the animation whose pictures this one shows%s%s", NULL, NULL);
        }
        AssetFiles_PathFromId(pv != NULL ? pv->strVal : id, file, sizeof(file));
    }
    snprintf(folder, sizeof(folder), "sprites/%s", file);
    canon = Canonical(def, folder, modId, &pics, err, errSize);
    if (canon == NULL) {
        FreePictures(&pics);
        return FALSE;
    }
    ok = SpriteStore_Build(number, id, canon, folder, TRUE, -1, (const SpriteStoreNamedPicture *)pics.named.items, PIC_COUNT(&pics), modId,
                           reason, sizeof(reason));
    Json_Free(canon);
    FreePictures(&pics);
    if (!ok) {
        return Fail(err, errSize, "%s%s", reason, NULL);
    }
    {
        /* a colour list cannot be used on a full-colour picture */
        SpriteStoreAnim a;
        SpriteStore_GetAnim(number, &a);
        for (int f = 0; f < a.frameCount; f++) {
            const Picture *p = Picture_Get(a.frames[f].picture);
            if (p != NULL && p->fullColor && a.colors != COLORS_NONE) {
                Fail(err, errSize,
                     "%s is a full-colour picture and cannot be drawn with a colour list; give it a look instead, or save it as "
                     "an indexed PNG%s",
                     a.frameFiles[f], NULL); /* before the names go with the animation */
                if (number >= MOD_SPRITE_ANIM_BASE) {
                    SpriteStore_Free(number);
                } else {
                    SpriteStore_RestoreGame(number);
                }
                return FALSE;
            }
        }
    }
    return TRUE;
}

int ModSprite_Define(const char *id, const JsonValue *def, bool32 isNew, int ownerMod, char *err, size_t errSize)
{
    int number;
    const JsonValue *v;
    if (err != NULL && errSize > 0) {
        err[0] = '\0';
    }
    if (def == NULL || def->type != JSON_OBJECT) {
        Fail(err, errSize, "an animation is a table of fields%s%s", NULL, NULL);
        return -1;
    }
    if ((v = Json_Get(def, "name")) != NULL && (v->type != JSON_STRING || strcmp(v->strVal, id) != 0)) {
        Fail(err, errSize, "name: an animation's name is its id ('%s')%s", id, NULL);
        return -1;
    }
    number = isNew ? SpriteStore_NewNumber() : SpriteStore_FindAnim(id);
    if (number < 0) {
        if (isNew) {
            Fail(err, errSize, "'%s': %s", id, SpriteStore_FullReason());
        } else {
            Fail(err, errSize, "there is no animation '%s'%s", id, NULL);
        }
        return -1;
    }
    if ((v = Json_Get(def, "number")) != NULL && (isNew || v->type != JSON_NUMBER || (int)v->numVal != number)) {
        Fail(err, errSize, "number: only the game's animations have a number (an engine detail), and it cannot change%s%s", NULL, NULL);
        return -1;
    }
    if (!BuildFromDef(number, id, def, ownerMod, err, errSize)) {
        return -1;
    }
    if (number >= MOD_SPRITE_ANIM_BASE) {
        SetOwned(number);
    } else {
        sReplaced[number] = TRUE;
    }
    return number;
}

bool32 ModSprite_Disable(int number)
{
    SpriteStoreAnim a;
    JsonValue *def, *variants;
    char reason[200], name[SPRITE_NAME_MAX];
    bool32 ok;
    if (!SpriteStore_GetAnim(number, &a) || a.variantCount <= 0) {
        return FALSE;
    }
    snprintf(name, sizeof(name), "%s", SpriteStore_AnimName(number));
    /* every variant shows nothing (the count stays, for the code that picks a variant by number) */
    def = Json_NewObject();
    variants = Json_NewArray();
    for (int vi = 0; vi < a.variantCount; vi++) {
        JsonValue *steps = Json_NewArray(), *show = Json_NewObject(), *loop = Json_NewObject();
        Json_ObjectSet(show, "show", Json_NewString("none"));
        Json_ObjectSet(show, "time", Json_NewNumber(1));
        Json_ObjectSet(loop, "loop", Json_NewNumber(0));
        Json_ArrayAppend(steps, show);
        Json_ArrayAppend(steps, loop);
        Json_ArrayAppend(variants, steps);
    }
    Json_ObjectSet(def, "variants", variants);
    ok = SpriteStore_Build(number, name, def, NULL, FALSE, -1, NULL, 0, "", reason, sizeof(reason));
    Json_Free(def);
    return ok;
}

bool32 ModSprite_GetInfo(int animId, ModSpriteInfo *out)
{
    SpriteStoreAnim a;
    if (out == NULL || !SpriteStore_GetAnim(animId, &a) || a.variantCount == 0) {
        return FALSE;
    }
    memset(out, 0, sizeof(*out));
    out->animId = (u16)animId;
    out->frameCount = a.frameCount;
    out->variantCount = a.variantCount;
    out->colors = a.colors;
    out->custom = animId >= MOD_SPRITE_ANIM_BASE;
    out->replaced = animId < MOD_SPRITE_ANIM_BASE && sReplaced[animId];
    out->fullColor = HasFullColor(animId);
    out->name = SpriteStore_AnimName(animId);
    return TRUE;
}

int ModSprite_AllocBlock(int count)
{
    int base = SpriteStore_NewBlock(count);
    if (base >= 0) {
        for (int i = 0; i < count; i++) {
            SetOwned(base + i);
        }
    }
    return base;
}

bool32 ModSprite_Alias(int dst, int src) { return SpriteStore_Alias(dst, src, ""); }

/* ------------------------------------------------------------------ */
/* Software drawing                                                    */
/* ------------------------------------------------------------------ */

bool32 ModSprite_VariantFirstFrame(int animId, int variant, int *outFrame, const SpriteFrame **outFrameInfo)
{
    SpriteStoreAnim a;
    const s32 *cmd;
    if (!SpriteStore_GetAnim(animId, &a) || variant < 0 || variant >= a.variantCount || a.variants[variant] == NULL) {
        return FALSE;
    }
    cmd = (const s32 *)a.variants[variant];
    for (int guard = 0; guard < 512; guard++) {
        if (cmd[0] >= 0) {
            if (cmd[1] < 0 || cmd[1] >= a.frameCount) {
                return FALSE;
            }
            if (outFrame != NULL) {
                *outFrame = cmd[1];
            }
            if (outFrameInfo != NULL) {
                *outFrameInfo = &a.frames[cmd[1]];
            }
            return TRUE;
        }
        if (cmd[0] == -3 || cmd[0] == -4 || cmd[0] == -9) {
            return FALSE;
        }
        cmd += SpriteStore_CmdWords(cmd[0]);
    }
    return FALSE;
}

void ModSprite_BlitFrameEx(u16 *fb, int fbW, int fbH, int x, int y, int animId, int frame, u16 colors, u16 look, bool32 flipX,
                           u16 opaqueMask)
{
    SpriteStoreAnim a;
    const SpriteFrame *f;
    const Picture *p;
    const ColorList *list;
    if (fb == NULL || !SpriteStore_GetAnim(animId, &a) || frame < 0 || frame >= a.frameCount) {
        return;
    }
    f = &a.frames[frame];
    p = Picture_Get(f->picture);
    if (p == NULL) {
        return;
    }
    if (colors == COLORS_NONE) {
        colors = (a.colors != COLORS_NONE) ? a.colors : p->list;
    }
    list = p->fullColor ? NULL : Colors_Get(Colors_Resolve(colors));
    for (int py = 0; py < p->height; py++) {
        int dy = y - f->originY + py;
        if (dy < 0 || dy >= fbH) {
            continue;
        }
        for (int px = 0; px < p->width; px++) {
            int sx = flipX ? (p->width - 1 - px) : px;
            int dx = flipX ? (x - (p->width - 1 - f->originX) + px) : (x - f->originX + px);
            u32 c;
            if (dx < 0 || dx >= fbW) {
                continue;
            }
            if (p->fullColor) {
                c = p->rgba[py * p->width + sx];
            } else {
                u8 i = p->pixels[py * p->width + sx];
                if (i == 0) {
                    continue;
                }
                c = (list != NULL && i < list->count) ? list->rgba[i] : ((p->palette != NULL && i < p->colorCount) ? p->palette[i] : 0u);
            }
            if (look != LOOK_NONE) {
                c = Look_Apply(look, c);
            }
            if ((c >> 24) < 128) {
                continue;
            }
            fb[dy * fbW + dx] = Rgba_To555(c) | opaqueMask;
        }
    }
}

void ModSprite_BlitFrame(u16 *fb, int fbW, int fbH, int x, int y, int animId, int frame, u16 opaqueMask)
{
    ModSprite_BlitFrameEx(fb, fbW, fbH, x, y, animId, frame, COLORS_NONE, LOOK_NONE, FALSE, opaqueMask);
}

void ModSprite_BlitFrameVariant(u16 *fb, int fbW, int fbH, int x, int y, int animId, int variant, int frame, u16 opaqueMask)
{
    /* the variant's colour list: its first "colors" step, else the animation's */
    SpriteStoreAnim a;
    u16 colors = COLORS_NONE;
    if (SpriteStore_GetAnim(animId, &a) && variant >= 0 && variant < a.variantCount && a.variants[variant] != NULL) {
        const s32 *cmd = (const s32 *)a.variants[variant];
        for (int guard = 0; guard < 512 && cmd[0] < 0 && cmd[0] != -3 && cmd[0] != -4 && cmd[0] != -9; guard++) {
            if (cmd[0] == -2) {
                colors = (u16)cmd[1];
            }
            cmd += SpriteStore_CmdWords(cmd[0]);
        }
    }
    ModSprite_BlitFrameEx(fb, fbW, fbH, x, y, animId, frame, colors, LOOK_NONE, FALSE, opaqueMask);
}

/* ------------------------------------------------------------------ */
/* Instances                                                           */
/* ------------------------------------------------------------------ */

int ModSprite_SpawnInstance(int animId, int ownerMod, u32 *outGen, char *err, size_t errSize)
{
    ModSpriteInstance *inst;
    void *item;
    char why[160];
    GrowHandle h;
    if (err != NULL && errSize > 0) {
        err[0] = '\0';
    }
    if (animId < 0 || animId >= SpriteStore_Count() || ModSprite_VariantCount(animId) <= 0) {
        Fail(err, errSize, "sa3.sprites.spawn: unknown animation%s%s", NULL, NULL);
        return -1;
    }
    InitLists();
    h = GrowList_AddHandle(&sInstances, &item, why, sizeof(why));
    if (h == GROW_HANDLE_NONE) {
        Fail(err, errSize, "sa3.sprites.spawn: %s%s", why, NULL);
        return -1;
    }
    inst = (ModSpriteInstance *)item;
    memset(inst, 0, sizeof(*inst));
    inst->visible = TRUE;
    inst->worldSpace = TRUE;
    inst->priority = 2;
    inst->oamOrder = 16;
    inst->ownerMod = ownerMod;
    inst->speed = 1.0f;
    inst->scaleX = 1.0f;
    inst->scaleY = 1.0f;
    inst->anim = (u16)animId;
    inst->s.animId = (u16)animId;
    inst->s.lastAnimId = 0xFFFF;
    inst->s.lastVariantId = 0xFF;
    inst->s.playbackRate = SPRITE_PLAYBACK_RATE(1.0f);
    inst->s.oamOrderBits = SPRITE_OAM_ORDER_BITS(inst->oamOrder);
    inst->s.frameFlags = FRAME_BIT_FIELD(PRIORITY, inst->priority);
    for (int h = 0; h < 16; h++) {
        inst->s.hitboxSlots[h].index = -1;
    }
    if (outGen != NULL) {
        *outGen = h >> 16;
    }
    return (int)(h & 0xFFFF);
}

/* The sprite a handle names; NULL for a destroyed one (its slot may hold another sprite now). The
 * pointer is good until the next spawn. */
static ModSpriteInstance *ResolveInstance(int idx, u32 gen)
{
    GrowHandle h = HandleOf(idx, gen);
    return (h != GROW_HANDLE_NONE) ? (ModSpriteInstance *)GrowList_FromHandle(&sInstances, h) : NULL;
}

bool32 ModSprite_IsInstanceValid(int idx, u32 gen) { return ResolveInstance(idx, gen) != NULL; }

bool32 ModSprite_GetInstanceState(int idx, u32 gen, ModSpriteInstanceState *out)
{
    const ModSpriteInstance *inst = ResolveInstance(idx, gen);
    if (inst == NULL || out == NULL) {
        return FALSE;
    }
    out->valid = TRUE;
    out->visible = inst->visible;
    out->worldSpace = inst->worldSpace;
    out->flipH = inst->flipH;
    out->flipV = inst->flipV;
    out->priority = inst->priority;
    out->oamOrder = inst->oamOrder;
    out->variant = inst->variant;
    out->anim = inst->anim;
    out->colors = inst->colors;
    out->look = inst->look;
    out->underwaterColors = inst->underwaterColors;
    out->underwaterLook = inst->underwaterLook;
    out->x = inst->x;
    out->y = inst->y;
    out->speed = inst->speed;
    out->rotation = inst->rotation;
    out->scaleX = inst->scaleX;
    out->scaleY = inst->scaleY;
    return TRUE;
}

bool32 ModSprite_SetInstanceState(int idx, u32 gen, const ModSpriteInstanceState *in, char *err, size_t errSize)
{
    ModSpriteInstance *inst = ResolveInstance(idx, gen);
    if (inst == NULL || in == NULL) {
        return Fail(err, errSize, "the sprite has been destroyed%s%s", NULL, NULL);
    }
    if (in->anim != inst->anim) {
        if (ModSprite_VariantCount(in->anim) <= 0) {
            return Fail(err, errSize, "unknown animation%s%s", NULL, NULL);
        }
        inst->anim = in->anim;
        inst->s.animId = in->anim;
        inst->s.lastAnimId = 0xFFFF;
        inst->s.lastVariantId = 0xFF;
        inst->s.scriptPos = 0;
        inst->s.qFrameTimer = 0;
    }
    if (in->variant != inst->variant) {
        if (in->variant >= ModSprite_VariantCount(inst->anim)) {
            return Fail(err, errSize, "the animation has no such variant%s%s", NULL, NULL);
        }
        inst->variant = in->variant;
        inst->s.variant = in->variant;
        inst->s.lastVariantId = 0xFF;
        inst->s.scriptPos = 0;
        inst->s.qFrameTimer = 0;
    }
    if (in->colors != COLORS_NONE && in->colors != inst->colors && HasFullColor(inst->anim)) {
        return Fail(err, errSize, "the sprite's animation has full-colour pictures, which cannot be drawn with a colour list; give it a "
                                  "look instead%s%s",
                    NULL, NULL);
    }
    inst->colors = in->colors;
    inst->look = in->look;
    inst->underwaterColors = in->underwaterColors;
    inst->underwaterLook = in->underwaterLook;
    inst->visible = in->visible;
    inst->worldSpace = in->worldSpace;
    inst->flipH = in->flipH;
    inst->flipV = in->flipV;
    inst->priority = (u8)(in->priority & 3u);
    inst->oamOrder = (u8)(in->oamOrder & 31u);
    inst->x = in->x;
    inst->y = in->y;
    inst->speed = (in->speed < 0.0f) ? 0.0f : (in->speed > 15.0f) ? 15.0f : in->speed;
    inst->rotation = in->rotation;
    inst->scaleX = in->scaleX;
    inst->scaleY = in->scaleY;
    return TRUE;
}

bool32 ModSprite_ResetInstanceAnim(int idx, u32 gen)
{
    ModSpriteInstance *inst = ResolveInstance(idx, gen);
    if (inst == NULL) {
        return FALSE;
    }
    inst->s.lastAnimId = 0xFFFF;
    inst->s.lastVariantId = 0xFF;
    inst->s.scriptPos = 0;
    inst->s.qFrameTimer = 0;
    FRAME_BIT_LOWER(&inst->s, ANIM_OVER);
    return TRUE;
}

bool32 ModSprite_DestroyInstance(int idx, u32 gen)
{
    ModSpriteInstance *inst = ResolveInstance(idx, gen);
    if (inst == NULL) {
        return FALSE;
    }
    memset(inst, 0, sizeof(*inst));
    GrowList_ReleaseHandle(&sInstances, HandleOf(idx, gen));
    return TRUE;
}

bool32 ModSprite_GetInstanceHitbox(int idx, u32 gen, int slot, HitboxSlot *out)
{
    const ModSpriteInstance *inst = ResolveInstance(idx, gen);
    if (inst == NULL || out == NULL || slot < 0 || slot >= 16) {
        return FALSE;
    }
    *out = inst->s.hitboxSlots[slot];
    return HITBOX_SLOT_IN_USE(*out);
}

void ModSprite_UpdateInstances(void)
{
    if (gCoreFlags & SYS_FLAG_GAME_PAUSED) {
        return;
    }
    for (u32 i = 0; i < sInstances.count; i++) {
        /* by index: the list may move if something below spawns a sprite (the pointer is taken again) */
        ModSpriteInstance *inst = GROW_LIST_AT(&sInstances, ModSpriteInstance, i);
        s32 sx, sy;
        if (!GrowList_IsLive(&sInstances, i) || ModSprite_VariantCount(inst->anim) <= 0) {
            continue;
        }
        inst->s.oamOrderBits = SPRITE_OAM_ORDER_BITS(inst->oamOrder);
        FRAME_BIT_LOWER(&inst->s, PRIORITY);
        FRAME_BIT_ASSIGN(&inst->s, PRIORITY, inst->priority);
        inst->s.playbackRate = (u8)SPRITE_PLAYBACK_RATE(inst->speed);

        if (inst->speed > 0.0f || inst->s.lastVariantId == 0xFF || inst->s.lastAnimId != inst->s.animId) {
            s16 preX = inst->s.x;
            s16 preY = inst->s.y;
            u32 prePrio = FRAME_BIT_GET(&inst->s, PRIORITY);
            u16 preOamOrder = SPRITE_READ_OAM_ORDER(&inst->s);
            SpriteAnim_Step(&inst->s);
            inst = GROW_LIST_AT(&sInstances, ModSpriteInstance, i);
            if (inst->s.x != preX || inst->s.y != preY) {
                inst->x += (f32)(inst->s.x - preX);
                inst->y += (f32)(inst->s.y - preY);
            }
            if (FRAME_BIT_GET(&inst->s, PRIORITY) != prePrio) {
                inst->priority = (u8)FRAME_BIT_GET(&inst->s, PRIORITY);
            }
            if (SPRITE_READ_OAM_ORDER(&inst->s) != preOamOrder) {
                inst->oamOrder = (u8)SPRITE_READ_OAM_ORDER(&inst->s);
            }
        }
        inst->anim = inst->s.animId;
        inst->variant = inst->s.variant;
        inst->s.colors = inst->colors;
        inst->s.look = inst->look;
        inst->s.underwaterColors = inst->underwaterColors;
        inst->s.underwaterLook = inst->underwaterLook;

        if (!inst->visible || inst->s.frameIdx == (u32)-1) {
            continue;
        }
        sx = (s32)lroundf(inst->x);
        sy = (s32)lroundf(inst->y);
        if (inst->worldSpace) {
            sx -= gCameraState.x;
            sy -= gCameraState.y;
        }
        if (inst->rotation != 0.0f || inst->scaleX != 1.0f || inst->scaleY != 1.0f) {
            SpriteAffineParams tf;
            u16 affIdx;
            if (fabsf(inst->scaleX) < 0.05f || fabsf(inst->scaleY) < 0.05f || gAffineSlotNext >= 32) {
                continue;
            }
            affIdx = gAffineSlotNext++;
            FRAME_BIT_LOWER(&inst->s, X_FLIP);
            FRAME_BIT_LOWER(&inst->s, Y_FLIP);
            FRAME_BIT_LOWER(&inst->s, ROT_SCALE);
            FRAME_BIT_ASSIGN(&inst->s, ROT_SCALE, affIdx);
            FRAME_BIT_RAISE(&inst->s, ROT_SCALE_ENABLE);
            FRAME_BIT_RAISE(&inst->s, ROT_SCALE_DOUBLE_SIZE);
            tf.rotation = (u16)(((int)lroundf(inst->rotation * 1024.0f / 360.0f)) & 1023);
            tf.qScaleX = (s16)lroundf((inst->flipH ? -inst->scaleX : inst->scaleX) * 256.0f);
            tf.qScaleY = (s16)lroundf((inst->flipV ? -inst->scaleY : inst->scaleY) * 256.0f);
            tf.x = (s16)sx;
            tf.y = (s16)sy;
            SpriteXform_Apply(&inst->s, &tf);
            SpriteDraw_Emit(&inst->s);
        } else {
            FRAME_BIT_LOWER(&inst->s, ROT_SCALE_ENABLE);
            FRAME_BIT_LOWER(&inst->s, ROT_SCALE_DOUBLE_SIZE);
            FRAME_BIT_LOWER(&inst->s, ROT_SCALE);
            if (inst->flipH) {
                FRAME_BIT_RAISE(&inst->s, X_FLIP);
            } else {
                FRAME_BIT_LOWER(&inst->s, X_FLIP);
            }
            if (inst->flipV) {
                FRAME_BIT_RAISE(&inst->s, Y_FLIP);
            } else {
                FRAME_BIT_LOWER(&inst->s, Y_FLIP);
            }
            inst->s.x = (s16)sx;
            inst->s.y = (s16)sy;
            SpriteDraw_Emit(&inst->s);
        }
    }
}

/* ------------------------------------------------------------------ */
/* Lifecycle & diagnostics                                             */
/* ------------------------------------------------------------------ */

/* Every instance, replacement and mod animation goes (a reset; the sprite store's own reset puts
 * back the game's animations and pictures). */
void ModSprite_ResetForReload(void)
{
    InitLists();
    for (u32 i = 0; i < sInstances.count; i++) {
        if (GrowList_IsLive(&sInstances, i)) {
            GrowHandle h = GrowList_HandleOf(&sInstances, i);
            memset(GROW_LIST_AT(&sInstances, ModSpriteInstance, i), 0, sizeof(ModSpriteInstance));
            GrowList_ReleaseHandle(&sInstances, h);
        }
    }
    for (int i = 0; i < MOD_SPRITE_ANIM_BASE; i++) {
        if (sReplaced[i]) {
            SpriteStore_RestoreGame(i);
            sReplaced[i] = FALSE;
        }
    }
    for (u32 i = 0; i < sOwned.count; i++) {
        if (*GROW_LIST_AT(&sOwned, bool8, i)) {
            SpriteStore_Free(MOD_SPRITE_ANIM_BASE + (int)i);
        }
    }
    GrowList_Clear(&sOwned);
}

void ModSprite_Shutdown(void) { ModSprite_ResetForReload(); }

void ModSprite_GetStats(ModSpriteStats *out)
{
    if (out == NULL) {
        return;
    }
    memset(out, 0, sizeof(*out));
    for (u32 i = 0; i < sOwned.count; i++) {
        out->activeSlots += *GROW_LIST_AT(&sOwned, bool8, i) ? 1 : 0;
    }
    out->activeInstances = (int)GrowList_LiveCount(&sInstances);
    for (int i = 0; i < MOD_SPRITE_ANIM_BASE; i++) {
        out->activeRomReplaces += sReplaced[i] ? 1 : 0;
    }
    /* the memory the mods' own pictures hold, in every animation they made or replaced */
    for (int n = 0; n < SpriteStore_Count(); n++) {
        SpriteStoreAnim a;
        bool32 mine = (n >= MOD_SPRITE_ANIM_BASE) ? IsOwned(n) : sReplaced[n];
        if (!mine || !SpriteStore_GetAnim(n, &a)) {
            continue;
        }
        for (int f = 0; f < a.frameCount; f++) {
            const Picture *p = Picture_Get(a.frames[f].picture);
            if (p == NULL || p->modId[0] == '\0') {
                continue;
            }
            out->liveBytes += (size_t)p->width * p->height * (p->rgba != NULL ? 4u : 1u);
            out->liveBytes += (p->palette != NULL) ? (size_t)(p->colorCount ? p->colorCount : 1u) * (sizeof(u32) + sizeof(u16)) : 0u;
        }
    }
}
