#ifndef GUARD_PLATFORM_SHARED_COLOR_STORE_H
#define GUARD_PLATFORM_SHARED_COLOR_STORE_H

#include "global.h"

/*
 * The colour store: colour lists and looks (LUA_MOD_PLAN.md Section 0.0 rule 11, Section 3.2,
 * Phase 3T Step T2R). Nothing of it is compiled in.
 *
 * ---- Colour lists ----
 * A colour list is a named list of up to 256 colours. Drawing an indexed picture with a list draws
 * its index i in the list's colour i (index 0 stays transparent). The game's own lists are files
 * the extractor writes (scripts/extractors/sprites.py):
 *
 *   colors/index.json     {"palettes": [...], "lists": [...]}: "lists" names every list file;
 *                         "palettes" names the list of each of the game's 551 palette numbers
 *                         (null where none), for game code that picks a palette by number
 *   colors/<name>.pal     one list, JASC-PAL (the format docs/MODDING_LUA.md section 12 shows);
 *                         a mod's list may also be .gpl (GIMP), .hex (one "rrggbb" a line) or a
 *                         Lua table of "#rrggbb" strings
 *   colors/underwater.json
 *                         {zone: {list: list}}: on each zone with water, the list a sprite drawn
 *                         with the first one is drawn with below the water line
 *
 * Lists are live: changing a colour changes every sprite drawn with the list in the same frame.
 * Each list keeps its colours twice: as the game's 15-bit colours (what the game's own drawing and
 * its lists use) and as 8 bits a channel; a list holds "true colour" when a colour was given that
 * 15 bits cannot hold, and the renderer then draws with the 8-bit values.
 *
 * ---- Looks ----
 * A look changes colours when the renderer reads them, per sprite (or per character state): a list
 * of effects applied in order — replace exact colours, tint toward a colour, lighten, darken, flash
 * to one colour, transparency, the zone's water tint, and a Lua function that maps each colour
 * (called once for each distinct colour, never per pixel: the mod layer fills the look's table and
 * the renderer only reads it).
 */

/*
 * ---- How many ----
 * Colour lists and looks are lists sized by what is made (LIMITS_PLAN.md Section 2): each grows as
 * lists and looks are added, up to 65,535 ids (id 0 is "none", so 65,534 of each), and a look has as
 * many effects as it is given. Each list and look is allocated on its own: one never moves in
 * memory when more are added. They are not frozen when the game starts, because the game's own
 * screens make row lists during play (Colors_GameRow) and a Lua sprite's look given as a table is
 * made while the game runs. A name is found through a name index, not by reading every entry.
 */
#define COLORS_NONE  0 /* no list: a picture's own colours (list ids start at 1) */
#define COLOR_NAME_MAX 256 /* an id: at most 255 characters (LIMITS_PLAN.md Kind E) */
#define LOOK_NONE    0
#define COLORS_WATER_ZONES 5

/* RGBA as the renderer uses it: red in the low byte, alpha in the high one */
#define RGBA(r, g, b, a) ((u32)(r) | ((u32)(g) << 8) | ((u32)(b) << 16) | ((u32)(a) << 24))
static inline u32 Rgba_From555(u16 c)
{
    u32 r = c & 31, g = (c >> 5) & 31, b = (c >> 10) & 31;
    return RGBA((r << 3) | (r >> 2), (g << 3) | (g >> 2), (b << 3) | (b >> 2), 255);
}
/* TRUE for an 8-bit channel the game's files write (a 5-bit channel c as c * 255 / 31) */
static inline bool32 Rgb_IsGameChannel(int v)
{
    int c = (v * 31 + 254) / 255;
    return (c * 255 / 31 == v) || (c > 0 && (c - 1) * 255 / 31 == v);
}
static inline u16 Rgba_To555(u32 c) { return (u16)(((c & 0xFF) >> 3) | (((c >> 8) & 0xFF) >> 3) << 5 | (((c >> 16) & 0xFF) >> 3) << 10); }

typedef struct {
    char name[COLOR_NAME_MAX];
    u16 count;          /* 1..256 */
    u16 cap;            /* allocated slots in rgba and c555 (16..256) */
    bool8 game;         /* one of the game's lists */
    bool8 trueColor;    /* some colour needs 8 bits a channel: draw with rgba */
    u16 *c555;          /* live (cap entries, packed after rgba in one allocation) */
    u32 *rgba;          /* live (cap entries) */
    u16 *game555;       /* the game's own colours (gameCount entries), to restore after a mod */
    u16 gameCount;
    char modId[64];     /* the mod whose list is in force; "" for the game's */
    /* per list (see the functions of each below) */
    u16 underwater[COLORS_WATER_ZONES];     /* Colors_Underwater */
    u16 gameUnderwater[COLORS_WATER_ZONES]; /* the game's, put back at a reset */
    u16 standIn;                            /* Colors_SetStandIn */
    u16 stateBase, stateLook;               /* Colors_SetState */
    bool8 recolor;                          /* Colors_SetRecolor */
} ColorList;

/* Reads the game's lists. FALSE with a message when a file is missing or broken. */
bool32 ColorStore_Init(void);
/* Puts back the game's lists and drops every mod list and look (a reset before the mods load). */
void ColorStore_ResetMods(void);
/* "colors/<path>" (with or without ".pal") is one of the game's lists (a content folder's file at
 * that path is the list's new definition: sa3.colors). */
bool32 Colors_IsGameFile(const char *key);
u16 Colors_GameListCount(void); /* the game's lists are 1 .. count-1 */

u16 Colors_Count(void);
u16 Colors_Find(const char *name);              /* COLORS_NONE when there is no such list */
/* Why the last Colors_Set or Look_Create made nothing (past the ceiling, out of memory), for the
 * caller's error, which names the file. */
const char *ColorStore_FullReason(void);
ColorList *Colors_Get(u16 id);                  /* NULL for COLORS_NONE or a bad id */
u16 Colors_ForPalette(int paletteNumber);       /* the game's list for one of its palette numbers */
/* The colours of the game's palette number as 15-bit colours (what game code that used to copy a
 * palette by number reads): `count` colours from the list's first. */
const u16 *Colors_PaletteColors(int paletteNumber);

/* Adds or replaces a list. `rgba` gives 8-bit colours; `exact555` (or NULL) says they are the
 * game's 15-bit colours. Returns the id, COLORS_NONE when full. A list of the game's that a mod
 * replaces keeps its id, so every sprite drawn with it follows. */
u16 Colors_Set(const char *name, const u32 *rgba, const u16 *exact555, int count, const char *modId);
/* A list game code fills at run time (menus that pick colours per player or blink): sets `count`
 * 15-bit colours from index `first` of the list `name`, made on first use. Its id. */
u16 Colors_GameRow(const char *name, const u16 *c555, int first, int count);
/*
 * Screens whose code picks the colours of its sprites (menus, the character select, the credits)
 * keep them in lists "<screen>/row<N>", 16 colours each: Colors_Row gives a sprite its row's list
 * (made empty on first use; lists are live, so a later fill shows), Colors_FillRows writes
 * `count` colours from colour `firstColor` across the rows (colour 16 is row 1's first).
 */
u16 Colors_Row(const char *screen, int row);
/* A sprite drawn in a screen's row list ("<screen>/rowN") starting a variant (sprite.c): the
 * colours are written into that row (and the rows after it, for more than 16 colours), as
 * the game's palette step wrote into the sprite's palette row, so every sprite of the row shows
 * the colours written last. FALSE when `row` is not a row list. */
bool32 Colors_WriteIntoRow(u16 row, u16 list);
bool32 Colors_WriteIntoRow555(u16 row, const u16 *c555, int count);
/* The row list `rows` rows past a row list ("<screen>/rowN" -> "<screen>/row(N+rows)"); any other
 * list, or rows 0, is itself. */
u16 Colors_RowPast(u16 list, int rows);
/* For an 8-bit pose on the game's screens: the screen's 16 rows as one list of 256 ("<screen>/all"). */
u16 Colors_RowsAll(u16 list);
void Colors_FillRows(const char *screen, const u16 *c555, int firstColor, int count);
/* Changes one colour live. */
void Colors_SetColor(u16 id, int index, u32 rgba);
void Colors_SetColor555(u16 id, int index, u16 c);
/* Parses a list file (.pal, .gpl or .hex by its content). Returns the number of colours, -1 with
 * `reason` set. `exact555` (may be NULL) gets 15-bit colours and *isExact whether the file's values
 * are exactly the game's 15-bit colours. */
int Colors_Parse(const u8 *data, size_t size, u32 *rgba, u16 *exact555, bool32 *isExact, char *reason, size_t reasonSize);

/* The list a sprite drawn with `list` is drawn with below the water line on water zone `zone`
 * (0 Ocean Base, 1 Toy Kingdom, 2 Twinkle Snow, 3 Cyber Track, 4 Cyber Track act 9); COLORS_NONE
 * when the game has none for it (the sprite gets the zone's water look). */
u16 Colors_Underwater(u16 list, int zone);
void Colors_SetUnderwater(u16 list, int zone, u16 underwaterList);
int Colors_WaterZoneByName(const char *name);   /* -1 when not one of the zones above */
const char *Colors_WaterZoneName(int zone);

/*
 * The water line, as the renderer meets it: while gSpriteUnderwaterNow is set, sprite rows are drawn
 * with their underwater colours: the sprite's own (Sprite.underwaterColors and underwaterLook), else Colors_Underwater of its
 * list on zone gSpriteWaterZone, else the look gSpriteWaterLook (the zone's water tint). The stage's
 * water task sets it from its line interrupt (rows from the water line down) or for a whole frame
 * under water; the screen update clears it with the sprite colours (FLAGS_UPDATE_SPRITE_PALETTES).
 */
extern bool8 gSpriteUnderwaterNow;
extern u8 gSpriteWaterZone;
extern u16 gSpriteWaterLook;
/* The water look of a zone: the game's underwater tint toward `blend` (15-bit), made once. */
u16 Colors_WaterLook(int zone, u16 blend);

/*
 * Stand-ins: while a list has one, everything drawn with the list is drawn with the stand-in (the
 * bosses' hit flashes; Lua's sa3.colors.flash). COLORS_NONE clears it.
 */
void Colors_SetStandIn(u16 list, u16 standIn);
void Colors_ClearStandIns(void);
/*
 * States (LUA_MOD_PLAN.md Section 0.0 rule 11, Section 3.3 colors / looks): list `list` is a state
 * of the colours `base` (a character's tag flash of its normal colours, ...). It is drawn on a pose
 * only when the pose is drawn in `base` (or in `list` itself); any other pose keeps its own colours
 * and takes `look` instead (LOOK_NONE: none). Set by character registration, cleared at a reset.
 */
void Colors_SetState(u16 list, u16 base, u16 look);
u16 Colors_StateBase(u16 list);
u16 Colors_StateLook(u16 list);
/* A recolour (sa3.sprites.recolor): the list is drawn on a mod's pictures that have colours of
 * their own as well, not only on pictures of a list. Cleared at a reset. */
void Colors_SetRecolor(u16 list);
bool32 Colors_IsRecolor(u16 list);
/* The list drawn for `list`: its stand-in, else itself. */
u16 Colors_Resolve(u16 list);

/* ---------- looks ---------- */

typedef enum {
    LOOK_OP_REPLACE, /* exact colour -> colour (the look's replace table) */
    LOOK_OP_TINT,    /* toward `color` by `amount` (0..255) */
    LOOK_OP_LIGHTEN, /* toward white by `amount` */
    LOOK_OP_DARKEN,  /* toward black by `amount` */
    LOOK_OP_FLASH,   /* every colour becomes `color` (its alpha kept) */
    LOOK_OP_ALPHA,   /* alpha times amount / 255 */
    LOOK_OP_MAP,     /* the look's map table (a Lua function's answers) */
    LOOK_OP_WATER,   /* the game's underwater tint toward `color` (15-bit exact on 15-bit colours) */
} LookOpKind;

typedef struct {
    u8 kind;
    u8 amount;
    u32 color;
} LookOp;

typedef struct {
    bool8 used;
    bool8 hasMap;
    u16 opCount;
    u16 opCap;
    LookOp *ops;       /* its effects, in order: as many as it is given (up to 65,535) */
    /* replace: sorted by `from` (RGB, alpha ignored) */
    u32 *replaceFrom, *replaceTo;
    int replaceCount;
    /* map: open addressing, key RGB | 0x01000000 (0 is empty) */
    u32 *mapKeys, *mapValues;
    int mapSize, mapUsed;
    /* colours the renderer met that the map has no answer for yet (the mod layer answers them) */
    u32 missing[64];
    int missingCount;
    int luaRef;        /* the Lua function (the mod layer's reference), -1 for none */
    int luaMod;        /* the mod whose Lua `map` answers its colours, -1 for none */
    char name[COLOR_NAME_MAX]; /* "" or its id (sa3.looks), which animation files use: set with Look_SetName */
    char modId[64];
} Look;

/* A new look with no effects (LOOK_NONE past the ceiling: ColorStore_FullReason). */
u16 Look_Create(const char *modId);
Look *Look_Get(u16 id);
u16 Look_Count(void);             /* ids are 1 .. count - 1 (some may be free) */
u16 Look_Find(const char *name);  /* LOOK_NONE when no look has that name (the lowest id that has it) */
void Look_SetName(u16 id, const char *name); /* through the name index; "" for none */
void Look_Free(u16 id);
/* Look `src` takes the place of look `dst` (which keeps its number and name); `src` is free after. */
void Look_Move(u16 dst, u16 src);
bool32 Look_AddOp(u16 id, u8 kind, u8 amount, u32 color);
bool32 Look_AddReplace(u16 id, u32 from, u32 to);
void Look_MapSet(u16 id, u32 from, u32 to);
/* The colour `c` (RGBA) through the look. */
u32 Look_Apply(u16 id, u32 c);
/* Whether a 15-bit colour comes out of the look as a 15-bit colour, and which (the game's own
 * underwater tint is the only look that does): lets the renderer keep the game's exact colours. */
bool32 Look_Apply555(u16 id, u16 c, u16 *out);

/* The game's underwater tint of a 15-bit colour toward `mask` (MaskPaletteWithUnderwaterColor). */
static inline u16 Color_Water555(u16 in, u16 mask)
{
    u32 t = (in & 0x7BDE) + (((in & 0x739C) + (mask & 0x739C)) >> 1);
    return (u16)(t >> 1);
}

#endif // GUARD_PLATFORM_SHARED_COLOR_STORE_H
