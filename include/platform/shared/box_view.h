#ifndef GUARD_PLATFORM_SHARED_BOX_VIEW_H
#define GUARD_PLATFORM_SHARED_BOX_VIEW_H

#include "global.h"
#include "sprite.h"

struct PlayerActor;

/*
 * The box view (CHARACTER_LUA_PLAN.md Step 3C2 item 9): every box drawn over the game, so that a
 * modder sees what they made and an agent can check it in a dumped frame. Turned on by the mod
 * console's `boxes` command (F3) or HEADLESS_SHOW_BOXES=1. It changes nothing in the game.
 *
 * What is drawn, in the world, each frame (outlines one pixel wide, in this order, later over earlier):
 *   - every other sprite on screen: the collision box its pose gives (`collision = { w, h }` in its
 *     animation) in BOX_VIEW_COLOR_COLLISION, then its boxes (0 the hurtbox colour, 1 the attack colour,
 *     2..15 BOX_VIEW_COLOR_OTHER) around the sprite's position;
 *   - then, for each player: its collision box (the box in force, Player_GetBox) in
 *     BOX_VIEW_COLOR_COLLISION. Its outline covers the columns x - w/2 .. x + w/2 - 1 and the rows
 *     y - h/2 .. y + h/2 - 1 around the player's position (x, y); on a wall or a ceiling of a loop the
 *     width and height change places;
 *   - its hurtbox and attack box (its body sprite's boxes 0 and 1, edges as the game tests them,
 *     left..right and top..bottom inclusive around the position): BOX_VIEW_COLOR_HURTBOX and
 *     BOX_VIEW_COLOR_ATTACK;
 *   - its terrain test points: a plus sign of five pixels in BOX_VIEW_COLOR_POINT, its centre on the
 *     point the engine tests (BoxView_PlayerTestPoints).
 */

/* Colours (RGB555, red in bits 0-4): each exactly representable, so a dumped frame holds them as written. */
#define BOX_VIEW_COLOR_COLLISION 0x03FF /* yellow  #f8f800 */
#define BOX_VIEW_COLOR_HURTBOX   0x7FE0 /* cyan    #00f8f8 */
#define BOX_VIEW_COLOR_ATTACK    0x001F /* red     #f80000 */
#define BOX_VIEW_COLOR_OTHER     0x021F /* orange  #f88000 */
#define BOX_VIEW_COLOR_POINT     0x7C1F /* magenta #f800f8 */

enum {
    BOX_VIEW_RECT, /* an outline: l, t, r, b inclusive */
    BOX_VIEW_POINT /* a test point at (l, t) */
};

typedef struct {
    u8 kind;    /* BOX_VIEW_RECT / BOX_VIEW_POINT */
    u16 color;  /* BOX_VIEW_COLOR_* */
    s16 l, t, r, b; /* screen pixels (world minus the camera) */
} BoxViewItem;

extern bool8 gBoxViewOn;

void BoxView_Set(bool32 on);

/* sprite.c: a sprite put on the screen this frame (called only while the view is on). Its boxes are
 * copied at once; nothing keeps the sprite. */
void BoxView_NoteSprite(const SpriteInstance *s);

/* For checks: the sprites noted this frame (put on the screen while the view is on): how many, and
 * one's animation and position on the screen. */
int BoxView_NotedCount(void);
bool32 BoxView_NotedSprite(int i, u16 *anim, s16 *x, s16 *y);

/* For checks: the sprite of animation anim noted this frame nearest the screen point (nearX, nearY):
 * 0 none; else its position on the screen in *x, *y, and 2 when it has a hurtbox (box 0, copied into
 * *hurtbox; NULL: not wanted), 1 when not. */
int BoxView_FindNoted(u16 anim, s32 nearX, s32 nearY, s16 *x, s16 *y, Rect16 *hurtbox);

/* Everything the view draws now, in drawing order; returns the count (at most max). */
int BoxView_Collect(BoxViewItem *out, int max);

/* The points the engine tests terrain with for player p's box in force, in world pixels: the vanilla
 * six (the floor and ceiling sensors at x -/+ (w/2 + 2), y -/+ h/2, and the wall sensors at mid height)
 * and, for a box bigger than vanilla's 12 x 28, the ones player.c adds: along the top and bottom of a
 * box wider than 12 so that no two are more than 8 pixels apart, and along the sides of a box taller
 * than the step depth allows, from the middle toward each end. Turned with the ground quadrant on the
 * ground and mirrored with switched gravity.
 * Returns the count (at most max). */
int BoxView_PlayerTestPoints(const struct PlayerActor *p, s16 (*pts)[2], int max);

#endif // GUARD_PLATFORM_SHARED_BOX_VIEW_H
