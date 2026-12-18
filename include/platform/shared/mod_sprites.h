#ifndef GUARD_PLATFORM_SHARED_MOD_SPRITES_H
#define GUARD_PLATFORM_SHARED_MOD_SPRITES_H

/*
 * Mods' sprites (LUA_MOD_PLAN.md Section 3.2; docs/MODDING_LUA.md section 12): animations a mod
 * loads from its own pictures (one PNG per pose, or a sheet cut into poses when loaded), recoloured
 * copies, replacements of the game's animations, and sprite instances Lua places on the screen.
 * Every animation is an ordinary entry of the sprite store (sprite_store.h): the game's and the
 * mods' are drawn by the same path, one picture per sprite, with a colour list or a look.
 */

#include "global.h"
#include "core.h"
#include "sprite.h"
#include "platform/shared/json_lite.h"
#include "platform/shared/sprite_store.h"

/* The content's animation numbers start after the game's; SpriteStore_Count() is one past the last. */
#define MOD_SPRITE_ANIM_BASE  SPRITE_STORE_ANIMATIONS

typedef struct {
    u16 animId;
    u16 frameCount;
    u16 variantCount;
    u16 colors;      /* the list its pictures are drawn in (0: their own colours) */
    bool8 custom;    /* a mod's animation (not one of the game's numbers) */
    bool8 replaced;  /* one of the game's numbers that a mod replaced */
    bool8 fullColor; /* some picture is full colour */
    const char *name;
} ModSpriteInfo;

typedef struct {
    int activeSlots;
    int activeInstances;
    int activeRomReplaces;
    size_t liveBytes;
} ModSpriteStats;

typedef struct {
    bool8 valid;
    bool8 visible;
    bool8 worldSpace;
    bool8 flipH;
    bool8 flipV;
    u8 priority;
    u8 oamOrder;
    u8 variant;
    u16 anim;
    u16 colors;     /* a colour list (0: the animation's) */
    u16 look;       /* a look (0: none) */
    u16 underwaterColors; /* below the water line: a colour list (0: none) */
    u16 underwaterLook;   /* and/or a look on top (0: none); with neither, the list's own, else the zone's */
    f32 x;
    f32 y;
    f32 speed;
    f32 rotation;
    f32 scaleX;
    f32 scaleY;
} ModSpriteInstanceState;

/* The sprite tables the engine draws from (the game's animations and the mods'). */
const SpriteAssetSet *ModSprite_GetTables(void);

/*
 * Builds the animation `id` from its definition (sa3.animations; docs/MODDING_LUA.md chapter 12):
 * the animation file's shape (sprite_store.h), plus `sheet` with `grid` or per-frame rectangles (cut
 * into pictures when loaded) and `frames` (a list of poses played in order). Its pictures are at
 * sprites/<id as a path>/ in the content folders. `isNew` gives it a new number; otherwise the
 * animation that has the id is rebuilt. Returns its number, or -1 with `err` (the animation that
 * was there stays).
 */
int ModSprite_Define(const char *id, const JsonValue *def, bool32 isNew, int ownerMod, char *err, size_t errSize);
/* Draws nothing in every variant from now on (sa3.animations.disable); the variant count stays. */
bool32 ModSprite_Disable(int number);
bool32 ModSprite_GetInfo(int animId, ModSpriteInfo *out);

/*
 * A colour list from a description: a list's name, a file inside the mod (.pal, .gpl, .hex), or a
 * JSON array of "#rrggbb" strings or [r, g, b] lists. Lists from a file or an array are registered
 * under `name`. COLORS_NONE with `err`.
 */
u16 ModSprite_ColorsFromJson(const JsonValue *v, const char *name, int ownerMod, const char *modRootDir, char *err, size_t errSize);
/*
 * A look from a description: a look's name, or a table of effects - replace = { ["#rrggbb"] =
 * "#rrggbb" }, tint = { "#rrggbb", amount }, lighten / darken / alpha = amount (0..1), flash =
 * "#rrggbb", name - applied in that order; or a list of one-effect tables, applied in the list's
 * order. (A Lua `map` function is added by the Lua layer.) LOOK_NONE with `err`.
 */
u16 ModSprite_LookFromJson(const JsonValue *v, int ownerMod, char *err, size_t errSize);
/* Parses "#rrggbb" / "rrggbb" / "#rgb" (alpha 255) or "#rrggbbaa"; FALSE if not a colour. */
bool32 ModSprite_ParseColor(const char *s, u32 *outRgba);

/* `count` animation numbers in a row for a character, aliases until filled; -1 when full. */
int ModSprite_AllocBlock(int count);
/* Makes animation number `dst` play `src` (the game's or a mod's). */
bool32 ModSprite_Alias(int dst, int src);
/* Variants of any animation, the game's or a mod's (0: no such animation). */
int ModSprite_VariantCount(int animId);

/*
 * Software-draws one frame of an animation into a 15-bit surface (menus, previews, hud:draw_sprite),
 * its origin at x/y, in `colors` (0: the animation's list, else the picture's own) through `look`.
 */
void ModSprite_BlitFrame(u16 *fb, int fbW, int fbH, int x, int y, int animId, int frame, u16 opaqueMask);
/* The first frame a variant shows; FALSE if it shows none. */
bool32 ModSprite_VariantFirstFrame(int animId, int variant, int *outFrame, const SpriteFrame **outFrameInfo);
void ModSprite_BlitFrameVariant(u16 *fb, int fbW, int fbH, int x, int y, int animId, int variant, int frame, u16 opaqueMask);
void ModSprite_BlitFrameEx(u16 *fb, int fbW, int fbH, int x, int y, int animId, int frame, u16 colors, u16 look, bool32 flipX,
                           u16 opaqueMask);

/* Sprite instances (Lua sa3.sprites.spawn): as many as play needs, up to 65,535 at once. A sprite is
 * named by its index and check number (`idx`, `gen`); once destroyed, its pair is refused (FALSE /
 * NULL), even after its slot holds a new sprite. */
int ModSprite_SpawnInstance(int animId, int ownerMod, u32 *outGen, char *err, size_t errSize);
bool32 ModSprite_IsInstanceValid(int idx, u32 gen);
bool32 ModSprite_GetInstanceState(int idx, u32 gen, ModSpriteInstanceState *out);
bool32 ModSprite_SetInstanceState(int idx, u32 gen, const ModSpriteInstanceState *in, char *err, size_t errSize);
bool32 ModSprite_ResetInstanceAnim(int idx, u32 gen);
bool32 ModSprite_DestroyInstance(int idx, u32 gen);
bool32 ModSprite_GetInstanceHitbox(int idx, u32 gen, int slot, HitboxSlot *out);
void ModSprite_UpdateInstances(void);
/* Colours a look's Lua `map` has met but not answered get their answer (once a frame). */
void ModSprite_AnswerLookMaps(void);

/* Lifecycle & diagnostics */
void ModSprite_ResetForReload(void);
void ModSprite_Shutdown(void);
void ModSprite_GetStats(ModSpriteStats *out);

#endif // GUARD_PLATFORM_SHARED_MOD_SPRITES_H
