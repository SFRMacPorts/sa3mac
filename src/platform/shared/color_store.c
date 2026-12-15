/* The colour store: colour lists and looks. See color_store.h. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#include "global.h"
#include "platform/shared/asset_files.h"
#include "platform/shared/color_store.h"
#include "platform/shared/grow_list.h"
#include "platform/shared/mod_events.h"
#include "platform/shared/mod_loader.h"
#include "platform/shared/json_lite.h"

#define PALETTE_NUMBERS 551
#define WATER_ZONES     COLORS_WATER_ZONES

/* The colour lists by id (id 0 is none): pointers, each list allocated on its own, so a list never
 * moves when more are added (lists are made during play too). Up to 65,535 ids. */
static GrowList sLists; /* of ColorList * */
#define LIST(id) (*GROW_LIST_AT(&sLists, ColorList *, (id)))
#define sCount   ((u16)sLists.count)
static NameIndex sListNames;
static u16 sGameCount;
static u16 sPaletteList[PALETTE_NUMBERS];
/* the looks by id (id 0 is none), each allocated on its own; a freed look's id is used again */
static GrowList sLooks; /* of Look * */
#define LOOK(id) (*GROW_LIST_AT(&sLooks, Look *, (id)))
static NameIndex sLookNames;
static u32 sLookDupNames;
static u32 sLookFreeHint = 1;
static char sFullReason[200];
static u16 sRowPastFrom[64], sRowPastRows[64], sRowPastTo[64];
static int sRowPastNext;

static const char *const kWaterZones[WATER_ZONES] = { "ocean_base", "toy_kingdom", "twinkle_snow", "cyber_track", "cyber_track_act9" };

const char *ColorStore_FullReason(void) { return sFullReason; }

static const char *ListNameOf(void *ud, u32 i)
{
    (void)ud;
    return (i > 0 && i < sLists.count) ? LIST(i)->name : "";
}

static const char *LookNameOf(void *ud, u32 i)
{
    (void)ud;
    return (i > 0 && i < sLooks.count && LOOK(i)->used) ? LOOK(i)->name : "";
}

/* The lists start with id 0 (none) and the looks with look 0 (none). */
static bool32 InitStore(void)
{
    if (sLists.itemSize != 0) {
        return TRUE;
    }
    GrowList_Init(&sLists, sizeof(ColorList *), GROW_LIST_CEILING, "colour lists");
    GrowList_Init(&sLooks, sizeof(Look *), GROW_LIST_CEILING, "looks");
    NameIndex_Init(&sListNames);
    NameIndex_Init(&sLookNames);
    if (GrowList_Add(&sLists, NULL, 0) == NULL || GrowList_Add(&sLooks, NULL, 0) == NULL) {
        return FALSE; /* the NULL entries of ids 0 */
    }
    return TRUE;
}

u16 Colors_Count(void) { return sCount; } /* ids 1 .. count - 1 */

u16 Colors_Find(const char *name)
{
    s32 id;
    if (name == NULL || name[0] == '\0' || sLists.count == 0) {
        return COLORS_NONE;
    }
    id = NameIndex_Get(&sListNames, name, ListNameOf, NULL);
    return (id > 0) ? (u16)id : COLORS_NONE;
}

ColorList *Colors_Get(u16 id) { return (id > 0 && id < sLists.count) ? LIST(id) : NULL; }

u16 Colors_ForPalette(int paletteNumber)
{
    return (paletteNumber >= 0 && paletteNumber < PALETTE_NUMBERS) ? sPaletteList[paletteNumber] : COLORS_NONE;
}

const u16 *Colors_PaletteColors(int paletteNumber)
{
    static const u16 kBlack[256] = { 0 };
    ColorList *l = Colors_Get(Colors_ForPalette(paletteNumber));
    return (l != NULL) ? l->c555 : kBlack;
}

/* ---------- parsing ---------- */

static int Clamp255(long v) { return (v < 0) ? 0 : (v > 255) ? 255 : (int)v; }

int Colors_Parse(const u8 *data, size_t size, u32 *rgba, u16 *exact555, bool32 *isExact, char *reason, size_t reasonSize)
{
    char *text = (char *)malloc(size + 1);
    char *line, *save = NULL;
    int count = 0, expected = -1, lineNo = 0;
    enum { FMT_UNKNOWN, FMT_JASC, FMT_GPL, FMT_HEX } fmt = FMT_UNKNOWN;
    bool32 exact = TRUE;
    if (text == NULL) {
        snprintf(reason, reasonSize, "out of memory");
        return -1;
    }
    memcpy(text, data, size);
    text[size] = '\0';
    for (line = strtok_r(text, "\r\n", &save); line != NULL; line = strtok_r(NULL, "\r\n", &save)) {
        int r, g, b;
        lineNo++;
        while (*line == ' ' || *line == '\t') {
            line++;
        }
        if (fmt == FMT_UNKNOWN) {
            if (strcmp(line, "JASC-PAL") == 0) {
                fmt = FMT_JASC;
                continue;
            }
            if (strncmp(line, "GIMP Palette", 12) == 0) {
                fmt = FMT_GPL;
                continue;
            }
            fmt = FMT_HEX;
        }
        if (*line == '\0') {
            continue;
        }
        if (fmt == FMT_JASC) {
            if (lineNo == 2) {
                continue; /* "0100" */
            }
            if (lineNo == 3) {
                expected = atoi(line);
                continue;
            }
            if (sscanf(line, "%d %d %d", &r, &g, &b) != 3) {
                snprintf(reason, reasonSize, "line %d is not \"r g b\"", lineNo);
                free(text);
                return -1;
            }
        } else if (fmt == FMT_GPL) {
            if (*line == '#' || strncmp(line, "Name:", 5) == 0 || strncmp(line, "Columns:", 8) == 0) {
                continue;
            }
            if (sscanf(line, "%d %d %d", &r, &g, &b) != 3) {
                snprintf(reason, reasonSize, "line %d is not \"r g b name\"", lineNo);
                free(text);
                return -1;
            }
        } else {
            unsigned v;
            if (*line == '#') {
                line++;
            }
            if (strlen(line) < 6 || sscanf(line, "%6x", &v) != 1) {
                snprintf(reason, reasonSize, "line %d is not a colour \"rrggbb\"", lineNo);
                free(text);
                return -1;
            }
            r = (v >> 16) & 0xFF, g = (v >> 8) & 0xFF, b = v & 0xFF;
        }
        if (count >= 256) {
            snprintf(reason, reasonSize, "more than 256 colours");
            free(text);
            return -1;
        }
        r = Clamp255(r), g = Clamp255(g), b = Clamp255(b);
        rgba[count] = RGBA(r, g, b, 255);
        if (exact555 != NULL) {
            exact555[count] = (u16)((r >> 3) | ((g >> 3) << 5) | ((b >> 3) << 10));
        }
        {
            /* the game's .pal files write a 5-bit channel c as c * 255 / 31; c << 3 | c >> 2 and
             * c << 3 are the other usual ways: any of them is a 15-bit colour */
            int ch[3] = { r, g, b };
            bool32 gameForm = TRUE;
            for (int k = 0; k < 3; k++) {
                int c = ch[k] >> 3;
                if (ch[k] != c * 255 / 31 && ch[k] != ((c << 3) | (c >> 2)) && ch[k] != (c << 3)) {
                    exact = FALSE;
                }
                gameForm &= Rgb_IsGameChannel(ch[k]);
            }
            /* only the game's own way (c * 255 / 31) is read back as the game's colour; a colour
             * written any other way stays exactly as written (looks match colours exactly) */
            if (gameForm) {
                /* a 15-bit colour is drawn as the renderer expands 15-bit colours, in every path */
                rgba[count] = Rgba_From555((u16)((r >> 3) | ((g >> 3) << 5) | ((b >> 3) << 10)));
            }
        }
        count++;
    }
    free(text);
    if (count == 0) {
        snprintf(reason, reasonSize, "no colours");
        return -1;
    }
    if (expected >= 0 && expected != count) {
        snprintf(reason, reasonSize, "%d colours announced, %d given", expected, count);
        return -1;
    }
    if (isExact != NULL) {
        *isExact = exact;
    }
    return count;
}

/* ---------- lists ---------- */

static u16 CapFor(u16 need)
{
    if (need <= 16) {
        return 16;
    }
    if (need <= 32) {
        return 32;
    }
    if (need <= 64) {
        return 64;
    }
    if (need <= 128) {
        return 128;
    }
    return 256;
}

static bool32 EnsureCap(ColorList *l, u16 need)
{
    u16 newCap;
    u32 *newRgba;
    u16 *new555;
    if (need <= l->cap && l->rgba != NULL) {
        return TRUE;
    }
    newCap = CapFor(need);
    /* Pack rgba (4-byte aligned) followed by c555 (2-byte aligned) in one allocation. */
    newRgba = (u32 *)malloc((size_t)newCap * (sizeof(u32) + sizeof(u16)));
    if (newRgba == NULL) {
        return FALSE;
    }
    new555 = (u16 *)(newRgba + newCap);
    if (l->count > 0 && l->rgba != NULL) {
        u16 copy = (l->count < newCap) ? l->count : newCap;
        memcpy(newRgba, l->rgba, sizeof(u32) * copy);
        memcpy(new555, l->c555, sizeof(u16) * copy);
    }
    for (u16 i = l->count; i < newCap; i++) {
        newRgba[i] = 0xFF000000u;
        new555[i] = 0;
    }
    free(l->rgba);
    l->rgba = newRgba;
    l->c555 = new555;
    l->cap = newCap;
    return TRUE;
}

static void FreeList(ColorList *l)
{
    if (l == NULL) {
        return;
    }
    free(l->rgba);
    free(l->game555);
    free(l);
}

static bool32 Fill(ColorList *l, const u32 *rgba, const u16 *exact555, int count)
{
    if (!EnsureCap(l, (u16)count)) {
        return FALSE;
    }
    l->count = (u16)count;
    l->trueColor = (exact555 == NULL);
    for (int i = 0; i < (int)l->cap; i++) {
        if (i < count) {
            l->c555[i] = (exact555 != NULL) ? (u16)(exact555[i] & 0x7FFF) : Rgba_To555(rgba[i]);
            l->rgba[i] = (exact555 != NULL) ? Rgba_From555(l->c555[i]) : (rgba[i] | 0xFF000000u);
        } else {
            l->c555[i] = 0;
            l->rgba[i] = 0xFF000000u;
        }
    }
    return TRUE;
}

/* A new, empty list at the end; COLORS_NONE with sFullReason past the ceiling. */
static u16 NewList(const char *name, u16 initialCap)
{
    char err[160];
    ColorList **slot;
    ColorList *l;
    if (!InitStore()) {
        snprintf(sFullReason, sizeof(sFullReason), "out of memory for colour lists");
        return COLORS_NONE;
    }
    l = (ColorList *)calloc(1, sizeof(ColorList));
    if (l == NULL || !EnsureCap(l, initialCap)) {
        FreeList(l);
        snprintf(sFullReason, sizeof(sFullReason), "out of memory for another colour list");
        return COLORS_NONE;
    }
    slot = (ColorList **)GrowList_Add(&sLists, err, sizeof(err));
    if (slot == NULL) {
        FreeList(l);
        snprintf(sFullReason, sizeof(sFullReason), "%s (ids are 16-bit, 0 for none)", err);
        return COLORS_NONE;
    }
    *slot = l;
    snprintf(l->name, sizeof(l->name), "%s", name);
    NameIndex_Put(&sListNames, l->name, sLists.count - 1, ListNameOf, NULL);
    return (u16)(sLists.count - 1);
}

u16 Colors_Set(const char *name, const u32 *rgba, const u16 *exact555, int count, const char *modId)
{
    u16 id = Colors_Find(name);
    ColorList *l;
    if (count < 1 || count > 256 || name == NULL || name[0] == '\0' || strlen(name) >= COLOR_NAME_MAX) {
        snprintf(sFullReason, sizeof(sFullReason), "a colour list has 1 to 256 colours and an id of 1 to %d characters", COLOR_NAME_MAX - 1);
        return COLORS_NONE;
    }
    if (id == COLORS_NONE) {
        id = NewList(name, (u16)count);
        if (id == COLORS_NONE) {
            return COLORS_NONE;
        }
    }
    l = LIST(id);
    if (!Fill(l, rgba, exact555, count)) {
        snprintf(sFullReason, sizeof(sFullReason), "out of memory for colour list");
        return COLORS_NONE;
    }
    snprintf(l->modId, sizeof(l->modId), "%s", modId ? modId : "");
    return id;
}

void Colors_SetColor(u16 id, int index, u32 rgba)
{
    ColorList *l = Colors_Get(id);
    if (l == NULL || index < 0 || index > 255) {
        return;
    }
    if (!EnsureCap(l, (u16)(index + 1))) {
        return;
    }
    l->rgba[index] = rgba | 0xFF000000u;
    l->c555[index] = Rgba_To555(rgba);
    if (Rgba_From555(l->c555[index]) != l->rgba[index]) {
        l->trueColor = TRUE;
    }
    if (index >= l->count) {
        l->count = (u16)(index + 1);
    }
}

void Colors_SetColor555(u16 id, int index, u16 c)
{
    ColorList *l = Colors_Get(id);
    if (l == NULL || index < 0 || index > 255) {
        return;
    }
    if (!EnsureCap(l, (u16)(index + 1))) {
        return;
    }
    l->c555[index] = c & 0x7FFF;
    l->rgba[index] = Rgba_From555(c);
    if (index >= l->count) {
        l->count = (u16)(index + 1);
    }
}

int Colors_WaterZoneByName(const char *name)
{
    for (int z = 0; z < WATER_ZONES; z++) {
        if (name != NULL && strcmp(name, kWaterZones[z]) == 0) {
            return z;
        }
    }
    return -1;
}

const char *Colors_WaterZoneName(int zone) { return (zone >= 0 && zone < WATER_ZONES) ? kWaterZones[zone] : ""; }

u16 Colors_Underwater(u16 list, int zone)
{
    const ColorList *l = Colors_Get(list);
    if (l == NULL || zone < 0 || zone >= WATER_ZONES) {
        return COLORS_NONE;
    }
    return l->underwater[zone];
}

void Colors_SetUnderwater(u16 list, int zone, u16 underwaterList)
{
    ColorList *l = Colors_Get(list);
    if (l != NULL && zone >= 0 && zone < WATER_ZONES) {
        l->underwater[zone] = underwaterList;
    }
}

static bool32 LoadGameList(const char *file)
{
    char path[COLOR_NAME_MAX + 16], name[COLOR_NAME_MAX];
    size_t size;
    u8 *data;
    u32 rgba[256];
    u16 c555[256];
    bool32 exact;
    char reason[128];
    int n;
    snprintf(path, sizeof(path), "colors/%s.pal", file);
    AssetFiles_IdFromPath(file, name, sizeof(name));
    data = AssetFiles_Read(path, &size);
    if (data == NULL) {
        fprintf(stderr, "[ASSETS] %s: missing\n", path);
        return FALSE;
    }
    n = Colors_Parse(data, size, rgba, c555, &exact, reason, sizeof(reason));
    free(data);
    if (n < 0) {
        fprintf(stderr, "[ASSETS] %s: %s\n", path, reason);
        return FALSE;
    }
    {
        u16 id = Colors_Set(name, rgba, exact ? c555 : NULL, n, "");
        ColorList *l = Colors_Get(id);
        u16 *saved;
        if (l == NULL) {
            fprintf(stderr, "[ASSETS] %s: %s\n", path, sFullReason);
            return FALSE;
        }
        saved = (u16 *)malloc(sizeof(u16) * l->count);
        if (saved == NULL) {
            fprintf(stderr, "[ASSETS] %s: out of memory for game colour backup\n", path);
            return FALSE;
        }
        memcpy(saved, l->c555, sizeof(u16) * l->count);
        free(l->game555);
        l->game555 = saved;
        l->game = TRUE;
        l->gameCount = l->count;
    }
    return TRUE;
}

bool32 ColorStore_Init(void)
{
    JsonValue *index = AssetFiles_ReadJson("colors/index.json");
    JsonValue *lists, *palettes, *under;
    bool32 ok = TRUE;
    if (index == NULL || !InitStore()) {
        Json_Free(index);
        return FALSE;
    }
    lists = Json_Get(index, "lists");
    palettes = Json_Get(index, "palettes");
    if (lists == NULL || lists->type != JSON_ARRAY || palettes == NULL || palettes->type != JSON_ARRAY
        || palettes->count != PALETTE_NUMBERS) {
        fprintf(stderr, "[ASSETS] colors/index.json: needs \"lists\" and \"palettes\" (%d names)\n", PALETTE_NUMBERS);
        Json_Free(index);
        return FALSE;
    }
    for (size_t i = 0; i < lists->count && ok; i++) {
        if (lists->items[i]->type != JSON_STRING) {
            fprintf(stderr, "[ASSETS] colors/index.json: list %zu is not a name\n", i);
            ok = FALSE;
        } else {
            ok = LoadGameList(lists->items[i]->strVal);
        }
    }
    for (int i = 0; i < PALETTE_NUMBERS && ok; i++) {
        const JsonValue *v = palettes->items[i];
        char id[COLOR_NAME_MAX];
        AssetFiles_IdFromPath(v->type == JSON_STRING ? v->strVal : "", id, sizeof(id));
        sPaletteList[i] = (v->type == JSON_STRING) ? Colors_Find(id) : COLORS_NONE;
        if (v->type == JSON_STRING && sPaletteList[i] == COLORS_NONE) {
            fprintf(stderr, "[ASSETS] colors/index.json: palette %d names \"%s\", which is not in \"lists\"\n", i, v->strVal);
            ok = FALSE;
        }
    }
    Json_Free(index);
    if (!ok) {
        return FALSE;
    }
    under = AssetFiles_ReadJson("colors/underwater.json");
    if (under == NULL) {
        fprintf(stderr, "[ASSETS] colors/underwater.json: missing; underwater color list swaps disabled\n");
    } else if (under->type != JSON_OBJECT) {
        Json_Free(under);
        return FALSE;
    } else {
        for (size_t z = 0; z < under->count && ok; z++) {
            int zone = Colors_WaterZoneByName(under->keys[z]);
            const JsonValue *m = under->items[z];
            if (zone < 0 || m->type != JSON_OBJECT) {
                fprintf(stderr, "[ASSETS] colors/underwater.json: \"%s\" is not a zone with water\n", under->keys[z]);
                ok = FALSE;
                break;
            }
            for (size_t k = 0; k < m->count; k++) {
                char fromId[COLOR_NAME_MAX], toId[COLOR_NAME_MAX];
                AssetFiles_IdFromPath(m->keys[k], fromId, sizeof(fromId));
                AssetFiles_IdFromPath(m->items[k]->type == JSON_STRING ? m->items[k]->strVal : "", toId, sizeof(toId));
                u16 from = Colors_Find(fromId);
                u16 to = (m->items[k]->type == JSON_STRING) ? Colors_Find(toId) : COLORS_NONE;
                if (from == COLORS_NONE || to == COLORS_NONE) {
                    fprintf(stderr, "[ASSETS] colors/underwater.json: %s: \"%s\" names a list that does not exist\n", under->keys[z],
                            m->keys[k]);
                    ok = FALSE;
                    break;
                }
                LIST(from)->underwater[zone] = LIST(from)->gameUnderwater[zone] = to;
            }
        }
        Json_Free(under);
    }
    sGameCount = sCount;
    return ok;
}

void ColorStore_ResetMods(void)
{
    if (!InitStore()) {
        return;
    }
    /* drop the lists made after the game's (they come after them) and their names */
    while (sLists.count > sGameCount && sLists.count > 1) {
        FreeList(LIST(sLists.count - 1));
        GrowList_Pop(&sLists);
    }
    NameIndex_Clear(&sListNames);
    for (u16 i = 1; i < sCount; i++) {
        ColorList *l = LIST(i);
        NameIndex_Put(&sListNames, l->name, i, ListNameOf, NULL);
        l->standIn = l->stateBase = l->stateLook = COLORS_NONE;
        l->recolor = FALSE;
        memcpy(l->underwater, l->gameUnderwater, sizeof(l->underwater));
        if (l->game && l->game555 != NULL) {
            Fill(l, NULL, l->game555, l->gameCount);
            l->modId[0] = '\0';
        }
    }
    /* every look goes */
    for (u32 i = 1; i < sLooks.count; i++) {
        Look_Free((u16)i);
        free(LOOK(i));
    }
    while (sLooks.count > 1) {
        GrowList_Pop(&sLooks);
    }
    NameIndex_Clear(&sLookNames);
    sLookDupNames = 0;
    sLookFreeHint = 1;
    memset(sRowPastFrom, 0, sizeof(sRowPastFrom));
    memset(sRowPastRows, 0, sizeof(sRowPastRows));
    memset(sRowPastTo, 0, sizeof(sRowPastTo));
    sRowPastNext = 0;
}

bool32 Colors_IsGameFile(const char *key)
{
    u16 id;
    if (key == NULL || strncmp(key, "colors/", 7) != 0) {
        return FALSE;
    }
    char name[COLOR_NAME_MAX];
    AssetFiles_IdFromPath(key + 7, name, sizeof(name));
    size_t n = strlen(name);
    if (n > 4 && strcmp(name + n - 4, ".pal") == 0) {
        name[n - 4] = '\0';
    }
    id = Colors_Find(name);
    return id != COLORS_NONE && id < sGameCount && LIST(id)->game;
}

u16 Colors_GameListCount(void) { return sGameCount; }

/* ---------- looks ---------- */

u16 Look_Create(const char *modId)
{
    u32 id = 0;
    Look *l;
    if (!InitStore()) {
        snprintf(sFullReason, sizeof(sFullReason), "out of memory for looks");
        return LOOK_NONE;
    }
    /* a freed id first (sprites' own looks come and go during play), else one more */
    for (u32 i = sLookFreeHint; i < sLooks.count; i++) {
        if (!LOOK(i)->used) {
            id = i;
            break;
        }
    }
    if (id == 0) {
        char err[160];
        Look **slot;
        l = (Look *)calloc(1, sizeof(Look));
        if (l == NULL) {
            snprintf(sFullReason, sizeof(sFullReason), "out of memory for another look");
            return LOOK_NONE;
        }
        slot = (Look **)GrowList_Add(&sLooks, err, sizeof(err));
        if (slot == NULL) {
            free(l);
            snprintf(sFullReason, sizeof(sFullReason), "%s (ids are 16-bit, 0 for none)", err);
            return LOOK_NONE;
        }
        *slot = l;
        id = sLooks.count - 1;
    }
    sLookFreeHint = id + 1;
    l = LOOK(id);
    memset(l, 0, sizeof(*l));
    l->used = TRUE;
    l->luaRef = -1;
    l->luaMod = -1;
    snprintf(l->modId, sizeof(l->modId), "%s", modId ? modId : "");
    return (u16)id;
}

u16 Look_Count(void) { return (u16)sLooks.count; }

void Colors_SetState(u16 list, u16 base, u16 look)
{
    ColorList *l = Colors_Get(list);
    if (l != NULL) {
        l->stateBase = (base == list) ? COLORS_NONE : base;
        l->stateLook = look;
    }
}

u16 Colors_StateBase(u16 list)
{
    const ColorList *l = Colors_Get(list);
    return (l != NULL) ? l->stateBase : COLORS_NONE;
}

u16 Colors_StateLook(u16 list)
{
    const ColorList *l = Colors_Get(list);
    return (l != NULL) ? l->stateLook : LOOK_NONE;
}

void Colors_SetRecolor(u16 list)
{
    ColorList *l = Colors_Get(list);
    if (l != NULL) {
        l->recolor = TRUE;
    }
}

bool32 Colors_IsRecolor(u16 list)
{
    const ColorList *l = Colors_Get(list);
    return l != NULL && l->recolor;
}

void Colors_SetStandIn(u16 list, u16 standIn)
{
    ColorList *l = Colors_Get(list);
    if (l != NULL) {
        l->standIn = (standIn == list) ? COLORS_NONE : standIn;
    }
}

u16 Colors_Resolve(u16 list)
{
    const ColorList *l = Colors_Get(list);
    return (l != NULL && l->standIn != COLORS_NONE) ? l->standIn : list;
}

void Colors_ClearStandIns(void)
{
    for (u32 i = 1; i < sLists.count; i++) {
        LIST(i)->standIn = COLORS_NONE;
    }
}

u16 Look_Find(const char *name)
{
    s32 id;
    if (name == NULL || name[0] == '\0' || sLooks.count == 0) {
        return LOOK_NONE;
    }
    id = NameIndex_Get(&sLookNames, name, LookNameOf, NULL);
    return (id > 0) ? (u16)id : LOOK_NONE;
}

Look *Look_Get(u16 id) { return (id > 0 && id < sLooks.count && LOOK(id)->used) ? LOOK(id) : NULL; }

/* Before look `id`'s name or use changes: the name stops naming it (the next look with the name,
 * if any, takes it). */
static void LookNameDrop(u16 id)
{
    const Look *l = Look_Get(id);
    if (l == NULL || l->name[0] == '\0' || NameIndex_Get(&sLookNames, l->name, LookNameOf, NULL) != (s32)id) {
        return;
    }
    NameIndex_Remove(&sLookNames, l->name, LookNameOf, NULL);
    for (u32 i = 1; sLookDupNames > 0 && i < sLooks.count; i++) {
        if (i != id && LOOK(i)->used && strcmp(LOOK(i)->name, l->name) == 0) {
            NameIndex_Put(&sLookNames, l->name, i, LookNameOf, NULL);
            break;
        }
    }
}

/* After look `id` got its name: it names the look unless a lower id has it. */
static void LookNameAdd(u16 id)
{
    const Look *l = Look_Get(id);
    s32 cur;
    if (l == NULL || l->name[0] == '\0') {
        return;
    }
    cur = NameIndex_Get(&sLookNames, l->name, LookNameOf, NULL);
    if (cur == (s32)id) {
        return;
    }
    if (cur >= 0) {
        sLookDupNames++;
    }
    if (cur < 0 || (s32)id < cur) {
        NameIndex_Put(&sLookNames, l->name, id, LookNameOf, NULL);
    }
}

void Look_SetName(u16 id, const char *name)
{
    Look *l = Look_Get(id);
    if (l == NULL) {
        return;
    }
    LookNameDrop(id);
    snprintf(l->name, sizeof(l->name), "%s", name ? name : "");
    LookNameAdd(id);
}

static void LookFreeData(Look *l)
{
    free(l->ops);
    free(l->replaceFrom);
    free(l->replaceTo);
    free(l->mapKeys);
    free(l->mapValues);
}

void Look_Free(u16 id)
{
    Look *l = Look_Get(id);
    if (l == NULL) {
        return;
    }
    LookNameDrop(id);
    LookFreeData(l);
    memset(l, 0, sizeof(*l));
    if (id < sLookFreeHint) {
        sLookFreeHint = id;
    }
}

void Look_Move(u16 dst, u16 src)
{
    Look *d = Look_Get(dst), *from = Look_Get(src);
    char name[sizeof(d->name)];
    if (d == NULL || from == NULL || d == from) {
        return;
    }
    LookNameDrop(src);
    snprintf(name, sizeof(name), "%s", d->name);
    LookFreeData(d);
    *d = *from;
    snprintf(d->name, sizeof(d->name), "%s", name); /* the same name: the index still names dst */
    memset(from, 0, sizeof(*from));
    if (src < sLookFreeHint) {
        sLookFreeHint = src;
    }
}

bool32 Look_AddOp(u16 id, u8 kind, u8 amount, u32 color)
{
    Look *l = Look_Get(id);
    if (l == NULL || l->opCount >= GROW_LIST_CEILING) {
        return FALSE;
    }
    if (l->opCount == l->opCap) {
        u32 cap = (l->opCap == 0) ? 4 : (u32)l->opCap * 2;
        LookOp *ops;
        if (cap > GROW_LIST_CEILING) {
            cap = GROW_LIST_CEILING;
        }
        ops = (LookOp *)realloc(l->ops, sizeof(LookOp) * cap);
        if (ops == NULL) {
            return FALSE;
        }
        l->ops = ops;
        l->opCap = (u16)cap;
    }
    l->ops[l->opCount].kind = kind;
    l->ops[l->opCount].amount = amount;
    l->ops[l->opCount].color = color;
    l->opCount++;
    if (kind == LOOK_OP_MAP) {
        l->hasMap = TRUE;
    }
    return TRUE;
}

bool32 Look_AddReplace(u16 id, u32 from, u32 to)
{
    Look *l = Look_Get(id);
    int at;
    if (l == NULL) {
        return FALSE;
    }
    from &= 0xFFFFFF;
    for (at = 0; at < l->replaceCount && l->replaceFrom[at] < from; at++) {
    }
    if (at < l->replaceCount && l->replaceFrom[at] == from) {
        l->replaceTo[at] = to;
        return TRUE;
    }
    l->replaceFrom = (u32 *)realloc(l->replaceFrom, sizeof(u32) * (l->replaceCount + 1));
    l->replaceTo = (u32 *)realloc(l->replaceTo, sizeof(u32) * (l->replaceCount + 1));
    memmove(&l->replaceFrom[at + 1], &l->replaceFrom[at], sizeof(u32) * (l->replaceCount - at));
    memmove(&l->replaceTo[at + 1], &l->replaceTo[at], sizeof(u32) * (l->replaceCount - at));
    l->replaceFrom[at] = from;
    l->replaceTo[at] = to;
    l->replaceCount++;
    return TRUE;
}

static void MapGrow(Look *l)
{
    int size = (l->mapSize == 0) ? 256 : l->mapSize * 2;
    u32 *keys = (u32 *)calloc(size, sizeof(u32)), *values = (u32 *)calloc(size, sizeof(u32));
    for (int i = 0; i < l->mapSize; i++) {
        if (l->mapKeys[i] != 0) {
            u32 h = (l->mapKeys[i] * 2654435761u) & (size - 1);
            while (keys[h] != 0) {
                h = (h + 1) & (size - 1);
            }
            keys[h] = l->mapKeys[i];
            values[h] = l->mapValues[i];
        }
    }
    free(l->mapKeys);
    free(l->mapValues);
    l->mapKeys = keys, l->mapValues = values, l->mapSize = size;
}

void Look_MapSet(u16 id, u32 from, u32 to)
{
    Look *l = Look_Get(id);
    u32 key = (from & 0xFFFFFF) | 0x01000000u;
    u32 h;
    if (l == NULL) {
        return;
    }
    if ((l->mapUsed + 1) * 2 > l->mapSize) {
        MapGrow(l);
    }
    for (h = (key * 2654435761u) & (l->mapSize - 1); l->mapKeys[h] != 0 && l->mapKeys[h] != key; h = (h + 1) & (l->mapSize - 1)) {
    }
    if (l->mapKeys[h] == 0) {
        l->mapUsed++;
    }
    l->mapKeys[h] = key;
    l->mapValues[h] = to;
}

static u32 Mix(u32 c, u32 to, u32 amount)
{
    u32 out = c & 0xFF000000u;
    for (int s = 0; s < 24; s += 8) {
        u32 a = (c >> s) & 0xFF, b = (to >> s) & 0xFF;
        out |= ((a * (255 - amount) + b * amount + 127) / 255) << s;
    }
    return out;
}

u32 Look_Apply(u16 id, u32 c)
{
    Look *l = Look_Get(id);
    if (l == NULL) {
        return c;
    }
    for (int i = 0; i < l->opCount; i++) {
        const LookOp *op = &l->ops[i];
        switch (op->kind) {
            case LOOK_OP_REPLACE: {
                int lo = 0, hi = l->replaceCount - 1;
                u32 key = c & 0xFFFFFF;
                while (lo <= hi) {
                    int mid = (lo + hi) / 2;
                    if (l->replaceFrom[mid] == key) {
                        c = (l->replaceTo[mid] & 0xFFFFFF) | (c & 0xFF000000u);
                        break;
                    }
                    if (l->replaceFrom[mid] < key) {
                        lo = mid + 1;
                    } else {
                        hi = mid - 1;
                    }
                }
            } break;
            case LOOK_OP_TINT:
                c = Mix(c, op->color, op->amount);
                break;
            case LOOK_OP_LIGHTEN:
                c = Mix(c, 0xFFFFFF, op->amount);
                break;
            case LOOK_OP_DARKEN:
                c = Mix(c, 0, op->amount);
                break;
            case LOOK_OP_FLASH:
                c = (op->color & 0xFFFFFF) | (c & 0xFF000000u);
                break;
            case LOOK_OP_ALPHA:
                c = (c & 0xFFFFFF) | ((((c >> 24) * op->amount + 127) / 255) << 24);
                break;
            case LOOK_OP_WATER:
                /* 3/4 of the colour and 1/4 of the water colour, as the game's 15-bit tint */
                c = Mix(c, op->color, 64);
                break;
            case LOOK_OP_MAP:
                if (l->mapSize > 0) {
                    u32 key = (c & 0xFFFFFF) | 0x01000000u;
                    u32 h = (key * 2654435761u) & (l->mapSize - 1);
                    while (l->mapKeys[h] != 0 && l->mapKeys[h] != key) {
                        h = (h + 1) & (l->mapSize - 1);
                    }
                    if (l->mapKeys[h] == key) {
                        c = (l->mapValues[h] & 0xFFFFFF) | (c & 0xFF000000u);
                        break;
                    }
                }
                if (l->missingCount < (int)ARRAY_COUNT(l->missing)) {
                    bool32 seen = FALSE;
                    for (int k = 0; k < l->missingCount; k++) {
                        seen |= (l->missing[k] == (c & 0xFFFFFF));
                    }
                    if (!seen) {
                        l->missing[l->missingCount++] = c & 0xFFFFFF;
                    }
                }
                break;
        }
    }
    return c;
}

bool32 Look_Apply555(u16 id, u16 c, u16 *out)
{
    Look *l = Look_Get(id);
    if (l == NULL) {
        *out = c;
        return TRUE;
    }
    if (l->opCount == 1 && l->ops[0].kind == LOOK_OP_WATER) {
        *out = Color_Water555(c, Rgba_To555(l->ops[0].color));
        return TRUE;
    }
    return FALSE;
}

bool8 gSpriteUnderwaterNow;
u8 gSpriteWaterZone;
u16 gSpriteWaterLook;

u16 Colors_WaterLook(int zone, u16 blend)
{
    char name[48];
    u16 id;
    Look *l;
    snprintf(name, sizeof(name), "water.%s", Colors_WaterZoneName(zone) ? Colors_WaterZoneName(zone) : "zone");
    id = Look_Find(name);
    if (id != LOOK_NONE && (l = Look_Get(id)) != NULL && l->opCount == 1 && l->ops[0].color == Rgba_From555(blend)) {
        return id;
    }
    if (id == LOOK_NONE) {
        id = Look_Create("");
        if (id == LOOK_NONE) {
            return LOOK_NONE;
        }
        Look_SetName(id, name);
    }
    l = Look_Get(id);
    l->opCount = 0;
    Look_AddOp(id, LOOK_OP_WATER, 255, Rgba_From555(blend));
    return id;
}

u16 Colors_GameRow(const char *name, const u16 *c555, int first, int count)
{
    u16 id = Colors_Find(name);
    if (id == COLORS_NONE) {
        static const u16 kBlack[1];
        id = Colors_Set(name, NULL, kBlack, 1, "");
        if (id == COLORS_NONE) {
            return COLORS_NONE;
        }
    }
    for (int i = 0; i < count && first + i < 256; i++) {
        Colors_SetColor555(id, first + i, c555[i]);
    }
    return id;
}

u16 Colors_Row(const char *screen, int row)
{
    char name[COLOR_NAME_MAX];
    snprintf(name, sizeof(name), "%s.row%d", screen, row);
    return Colors_GameRow(name, NULL, 0, 0);
}

u16 Colors_RowPast(u16 list, int rows)
{
    const ColorList *l;
    const char *slash;
    int n = -1;
    char name[COLOR_NAME_MAX];
    if (rows <= 0 || list == COLORS_NONE) {
        return list;
    }
    for (int i = 0; i < 64; i++) {
        if (sRowPastFrom[i] == list && sRowPastRows[i] == (u16)rows && Colors_Get(sRowPastTo[i]) != NULL) {
            return sRowPastTo[i];
        }
    }
    l = Colors_Get(list);
    if (l == NULL || l->modId[0] != '\0' || (slash = strrchr(l->name, '.')) == NULL || sscanf(slash, ".row%d", &n) != 1 || n + rows < 0
        || n + rows > 15) {
        return list;
    }
    snprintf(name, sizeof(name), "%.*s.row%d", (int)(slash - l->name), l->name, n + rows);
    {
        u16 to = Colors_GameRow(name, NULL, 0, 0);
        int k = sRowPastNext++ & 63;
        sRowPastFrom[k] = list;
        sRowPastRows[k] = (u16)rows;
        sRowPastTo[k] = to;
        return to;
    }
}

u16 Colors_RowsAll(u16 list)
{
    const ColorList *l = Colors_Get(list);
    const char *slash;
    int n = -1;
    char screen[COLOR_NAME_MAX], name[COLOR_NAME_MAX];
    u16 all, c[256];
    if (l == NULL || l->modId[0] != '\0' || (slash = strrchr(l->name, '.')) == NULL || sscanf(slash, ".row%d", &n) != 1) {
        return list;
    }
    snprintf(screen, sizeof(screen), "%.*s", (int)(slash - l->name), l->name);
    for (int r = 0; r < 16; r++) {
        const ColorList *row;
        snprintf(name, sizeof(name), "%s.row%d", screen, r);
        row = Colors_Get(Colors_Find(name));
        for (int i = 0; i < 16; i++) {
            c[r * 16 + i] = (row != NULL && i < row->count) ? row->c555[i] : 0;
        }
    }
    snprintf(name, sizeof(name), "%s.all", screen);
    all = Colors_GameRow(name, NULL, 0, 0);
    {
        const ColorList *a = Colors_Get(all);
        if (a != NULL && a->count == 256 && memcmp(a->c555, c, sizeof(c)) == 0) {
            return all;
        }
    }
    return Colors_GameRow(name, c, 0, 256);
}

bool32 Colors_WriteIntoRow555(u16 row, const u16 *c555, int count)
{
    const ColorList *r = Colors_Get(row);
    char screen[COLOR_NAME_MAX];
    const char *slash;
    int n = -1;
    u16 c[256];
    if (r == NULL || c555 == NULL || count <= 0 || r->modId[0] != '\0') {
        return FALSE;
    }
    slash = strrchr(r->name, '.');
    if (slash == NULL || sscanf(slash, ".row%d", &n) != 1 || n < 0 || n > 15 || (size_t)(slash - r->name) >= sizeof(screen)) {
        return FALSE;
    }
    memcpy(screen, r->name, (size_t)(slash - r->name));
    screen[slash - r->name] = '\0';
    if (count > 256) {
        count = 256;
    }
    memcpy(c, c555, sizeof(u16) * count);
    /* the row list holds them all (an 8-bit sprite reads past colour 15); the rows after it their 16 each */
    for (int i = 0; i < count; i++) {
        Colors_SetColor555(row, i, c[i]);
    }
    if (count > 16 && n < 15) {
        int more = count - 16;
        if ((n + 1) * 16 + more > 256) {
            more = 256 - (n + 1) * 16;
        }
        Colors_FillRows(screen, c + 16, (n + 1) * 16, more);
    }
    return TRUE;
}

bool32 Colors_WriteIntoRow(u16 row, u16 list)
{
    const ColorList *l = Colors_Get(list);
    if (l == NULL || row == list) {
        return FALSE;
    }
    return Colors_WriteIntoRow555(row, l->c555, l->count);
}

void Colors_FillRows(const char *screen, const u16 *c555, int firstColor, int count)
{
    for (int i = 0; i < count;) {
        int idx = firstColor + i, row = idx / 16, n = 16 - idx % 16;
        char name[COLOR_NAME_MAX];
        if (n > count - i) {
            n = count - i;
        }
        snprintf(name, sizeof(name), "%s.row%d", screen, row);
        Colors_GameRow(name, &c555[i], idx % 16, n);
        i += n;
    }
}
