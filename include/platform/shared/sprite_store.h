#ifndef GUARD_PLATFORM_SHARED_SPRITE_STORE_H
#define GUARD_PLATFORM_SHARED_SPRITE_STORE_H

#include "global.h"
#include "core.h"
#include "sprite.h"
#include "animation_commands.h"
#include "platform/shared/json_lite.h"

/*
 * The sprite store: the game's sprite animations and their pictures (LUA_MOD_PLAN.md Section 0.0
 * rule 11, Section 3.2, Phase 3T Step T2R). None of it is compiled in. SpriteStore_Init reads these
 * files of the game (asset_files.h says where they are) and builds the animation tables the engine
 * uses (gSpriteTableBase); the pictures go to the picture store and the colour lists to the colour
 * store (color_store.h).
 *
 *   sprites/index.json        the engine's list of the game's 1524 animation numbers: the path of
 *                             each one's file (null for the 298 numbers the game leaves empty)
 *   sprites/<path>.lua        one animation, below; its id is the path with '/' written as '.'
 *                             (sprites/sonic/idle.lua is "sonic.idle")
 *   sprites/<path>/<n>.png    its pictures: one PNG per pose, the whole pose, in its real colours
 *                             (an indexed PNG; index 0 transparent)
 *
 * A content folder replaces a pose by having a PNG at that pose's path (sprites/sonic/idle/1.png):
 * only that pose changes. It may be any size and indexed or full colour; the frame's origin stays
 * the game's unless the folder also replaces the animation file. A folder replaces an animation by
 * having its .lua at the same path, and a colour list by having colors/<path>.pal (color_store.h).
 *
 * ---- An animation file (a Lua definition: data only, no functions) ----
 *
 *   return {
 *     name = "sonic.idle",           the animation's id (its path under sprites/, '/' as '.')
 *     number = 0,                    the game's number for it (an engine detail; a mod's has none)
 *     colors = "sonic.normal",       the colour list its pictures are drawn in (optional)
 *     origin = { 16, 24 },           the point of a picture that sits on the sprite's position, for
 *                                    every frame that does not give its own (optional; { x, y },
 *                                    "center" or "bottom" (bottom centre); without one a picture's
 *                                    centre, and a mod's pose shown by a player stands with its
 *                                    bottom centre on the bottom of the player's collision box)
 *     collision = { 12, 28 },        the boxes (Step 3C2), each optional, for every "show" step that
 *     hurtbox = { -6, -16, 6, 16 },  does not give its own (below)
 *     attack = { ... },
 *     hitboxes = { ["2"] = { ... } },
 *     variants = { { step, ... }, ... },
 *   }
 * A colour-only animation (one that shows no picture, such as a boss's hit flash) also has
 * recolors = { "<list>", ... }, the lists that are drawn in its colours while it plays, and row:
 * the row of a background's colours it writes when the game plays it on a background (0..15).
 * or { name = ..., number = ..., same_as = "<id>" } for a number that plays another animation.
 * The fields that are lists (replaced whole by sa3.animations.overwrite): variants, each variant,
 * origin, collision, hurtbox, attack, each box of hitboxes, recolors.
 *
 * A variant is a list of steps run in order. A "show" is the only step that takes time; the steps
 * before it run at once.
 *   { show = "1.png", time = 6 }     show picture 1.png of the animation's folder (or "none") for
 *                                    6 game frames (1..65535). Optional: origin (as above) and the
 *                                    boxes (each over the animation's):
 *       collision = { w, h }         the collision box while this pose shows (against terrain and
 *                                    solid objects): whole pixels, even, 2..1024 (an odd one is
 *                                    rounded up, with a warning), centred on the position; or the
 *                                    name of a shape of the character showing it ("curled"); or
 *                                    "none" (the move's shape). The game's files give none.
 *       hurtbox = { l, t, r, b }     box 0, where it is hit: edges around the position, each
 *                                    -1024..1024; "none" removes it
 *       attack = { l, t, r, b }      box 1, where it hits
 *       hitboxes = { ["2"] = { l, t, r, b }, ... }   the numbered boxes 2..15
 *   { colors = "<list>" }            draw the following pictures with that colour list; "own":
 *                                    with the pictures' own colours
 *   { look = "<look>" }              a look by its id ("none" for none)
 *   { hurtbox = ..., attack = ..., hitboxes = ... }   a step that only sets boxes (they stay set
 *                                    until a step sets them again)
 *   { sound = "<cue>" }              play a sound cue, by its id
 *   { move = { x, y } }              move the sprite by x, y
 *   { priority = P }                 the sprite's priority against the backgrounds (0..3)
 *   { order = O }                    its place among the sprites (0..31)
 *   { ["goto"] = "<animation>", variant = V }   go on with variant V of that animation (its id)
 *   { loop = K }                     go on from step K of this variant (a "show" lies between)
 *   { ["end"] = true }               the animation is over; the sprite keeps its picture
 * A variant ends with "end", "loop" or "goto".
 * "hitbox", the hurtbox's old name (and "attackbox"), is refused with a message giving the new names.
 * A value past its limit is refused with a message naming the step, the field, the value and the limit.
 *
 * A missing file of the game's, or one that breaks these rules, stops the program with a message
 * naming the file and what is wrong; a mod's is reported in the mod console and the game's kept.
 */

#define SPRITE_STORE_ANIMATIONS 1524 /* ANIM_TABLE_COUNT */
#define SPRITE_NAME_MAX         256  /* an id or path: at most 255 characters (LIMITS_PLAN.md Kind E) */

/* Reads every file and builds the tables. FALSE, with a message, when a file is missing or broken. */
bool32 SpriteStore_Init(void);
const SpriteAssetSet *SpriteStore_Tables(void);
/*
 * The animation numbers in use are 0 .. SpriteStore_Count() - 1: the game's 1,524, then the ones
 * content adds. The list grows with the content up to 32,767 numbers in all (animation numbers are
 * signed 16-bit, -1 for none); an animation never moves in memory when it grows. A call that needs
 * a new number past the ceiling fails, and SpriteStore_FullReason() says why (for the caller's
 * error, which names the file).
 */
int SpriteStore_Count(void);
const char *SpriteStore_FullReason(void);
/* The game's own animations and pictures again; every mod animation gone. */
void SpriteStore_Reset(void);
/* The content folders' pictures at the game's pose paths (sprites/sonic/idle/1.png), once every
 * folder has loaded: each replaces that pose of an animation no folder rebuilt. */
void SpriteStore_ApplyMods(void);

/* An animation by id ("sonic.idle"), or by its number written as a string ("12"); -1 when none.
 * Found through a name index (the lowest number that has the id), not by reading the list. */
int SpriteStore_FindAnim(const char *name);
const char *SpriteStore_AnimName(int number); /* "" for an empty number */

/*
 * Builds animation `number` from a description (the file's JSON, or a mod's Lua table made into
 * JSON by the mod layer). `folder` is where its pictures are named from: a game path under the
 * game's files ("sprites/sonic/idle"), or a full path of a mod's folder. `gamePoses` (-1 for none)
 * is set when a mod describes one of the game's own animations: a picture the mod's folder does not
 * have is the game's picture of that name (the file at the game's path). Any other picture that is
 * missing is an error that names the file. `pictures`
 * (may be NULL) names pictures already in the picture store by file name ("1.png" -> id) and is
 * looked in first. FALSE with `reason` when the description breaks the rules above.
 */
typedef struct {
    const char *name;
    u32 picture;
} SpriteStoreNamedPicture;
bool32 SpriteStore_Build(int number, const char *name, const JsonValue *root, const char *folder, bool32 gameFolder, int gamePoses,
                         const SpriteStoreNamedPicture *pictures, int pictureCount, const char *modId, char *reason, size_t reasonSize);
/* An animation that shows one picture (a canvas the game draws, a mod's picture), made or
 * updated under `name`; its number, -1 when full. */
int SpriteStore_PictureAnim(const char *name, u32 picture, s16 originX, s16 originY, const char *modId);
/*
 * A copy of animation `src` as `dst` (-1: a new number), under `name` (NULL: the source's). With
 * `pairs` lists, each "colors" step of list recolorFrom[k] names recolorTo[k] instead, and the copy
 * is drawn in recolorTo[0] from its first step on. The number, -1 on failure.
 */
int SpriteStore_Clone(int src, int dst, const char *name, const u16 *recolorFrom, const u16 *recolorTo, int pairs, const char *modId);
/* The game's own animation `number` again (after a mod replaced it). */
bool32 SpriteStore_RestoreGame(int number);
/* A mod animation number not in use (SPRITE_STORE_ANIMATIONS..; the list grows when every one is
 * used), -1 past the ceiling. */
int SpriteStore_NewNumber(void);
/* The first of `count` numbers in a row not in use, -1 when there are none (they stay free until
 * filled). */
int SpriteStore_NewBlock(int count);
void SpriteStore_Free(int number);
/* Makes `number` play animation `target` (an alias). */
bool32 SpriteStore_Alias(int number, int target, const char *modId);
const char *SpriteStore_AnimMod(int number); /* the mod whose animation is in force, NULL for the game's */

/* ---- The files, for sa3.assets: the animations by number, then their pictures ---- */
int SpriteStore_FileCount(void);
const char *SpriteStore_FilePath(int index);
int SpriteStore_FindFile(const char *path);    /* with or without its extension; -1 if not one */
const char *SpriteStore_FileMod(int index);    /* NULL for the game's own */
/* The picture a file index names; PICTURE_NONE for an animation file. */
u32 SpriteStore_FilePicture(int index);
int SpriteStore_FileAnim(int index); /* the animation a file belongs to */
/* One of the game's pose pictures ("sprites/sonic/idle/1.png") becomes the PNG at `pngPath`, in every
 * frame that shows it (sa3.sprites.replace_pose). FALSE with `reason`. */
bool32 SpriteStore_ReplacePose(const char *posePath, const char *pngPath, const char *modId, char *reason, size_t reasonSize);

/* For sa3.sprites: the steps of an animation as the engine runs them. */
typedef struct {
    u16 variantCount;
    u16 frameCount;
    const AnimOpRecord *const *variants;
    const SpriteFrame *frames;
    u16 colors;
    const char *const *frameFiles; /* the file name each frame's picture came from */
} SpriteStoreAnim;
bool32 SpriteStore_GetAnim(int number, SpriteStoreAnim *out);
/*
 * A colour-only animation (the game's hit flashes: it shows no picture and has "colors" steps):
 * the lists it recolours ("recolors": while it plays each is drawn as the list of its latest
 * "colors" step) and the row of a background's colours it writes when played on a background
 * ("row"). FALSE for an animation without them.
 */
bool32 SpriteStore_Recolors(int number, const u16 **lists, int *count, int *row);

/*
 * Collision boxes per pose (Step 3C2, item 3). The collision box the step showing at `step` (the
 * index of the variant's command, as Sprite's animCursor counts) gives, or the animation's own when
 * the step gives none: TRUE when there is one. When the file names one of the character's shapes
 * ("curled") *shapeName is that name (w/h untouched), else *shapeName is NULL and w/h the size in
 * pixels. FALSE for "none" or no box.
 */
bool32 SpriteStore_PoseCollision(u16 anim, u8 variant, int step, u16 *w, u16 *h, const char **shapeName);
/*
 * The collision box the animation was made for (Step 3C2, item 7): the standing box of the
 * character whose animation it is (the character whose folder holds it). FALSE when no character
 * owns it.
 */
bool32 SpriteStore_AnimMadeForBox(u16 anim, u16 *w, u16 *h);

/*
 * Hurt and attack boxes and pictures follow the collision box (Step 3C2, item 7). Called for each
 * player every frame once its body (and limb) animations have run, before the sprites are placed
 * and drawn, so that the box tests later in the frame see the result. For each of the player's body
 * and limb sprites showing another character's pose (a borrowed animation):
 *   - boxes 0 (hurtbox) and 1 (attack) are scaled about the centre of the collision box (the
 *     player's position), per axis, by the player's box in force (Player_GetBox) against the box
 *     the pose was made for, unless the character has boxes_follow_collision = false;
 *   - the pose (the picture) moves so the bottom of the box it was made for sits on the bottom of
 *     the box in force (in the sprite's own frame: gravity and rotation included). Pictures are
 *     never scaled.
 * The box a pose was made for: the collision box the pose gives (a size as written; a shape name as
 * the owner's shape of that name), else the owner's shape of the name in force ("curled" for a
 * rolling pose), else the owner's "standing" box. A character's own poses and boxes are used as
 * written. A mod's pose with no origin stands with its bottom centre on the bottom of the box in
 * force. The five vanilla characters show their own animations, so nothing changes for them.
 */
struct PlayerActor;
void SpriteStore_FollowCollision(struct PlayerActor *p);
/* For sprite.c: animation step `slot` set a box of sprite `s` (it is taken as written, then scaled). */
void SpriteStore_BoxWritten(const SpriteInstance *s, int slot);
/* For SpriteGetFrame: frame `f` as sprite `s` draws it (moved for a borrowed pose; `f` itself mostly). */
const SpriteFrame *SpriteStore_SpriteFrame(const SpriteInstance *s, const SpriteFrame *f);

/* The words a command takes in a variant (a "show" takes 2). */
int SpriteStore_CmdWords(s32 cmdId);
/* For the game's own screens (sprites/rows.json): the colour rows a game animation's variant
 * writes when it starts, as rows past the sprite's and lists; 0 for a mod's or replaced one. */
int SpriteStore_RowWrites(int number, int variant, u8 *rows, u16 *lists, int max);

#endif // GUARD_PLATFORM_SHARED_SPRITE_STORE_H
