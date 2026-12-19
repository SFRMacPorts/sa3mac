#include <string.h>

#include "global.h"
#include "core.h"
#include "animation_commands.h"
#include "constants/move_states.h"
#include "game/shared/stage/camera.h"
#include "game/shared/stage/player.h"
#include "platform/shared/box_view.h"
#include "platform/shared/mod_characters.h"
#include "platform/shared/sprite_store.h"
#include "platform/shared/video_config.h"

/*
 * The box view (box_view.h; CHARACTER_LUA_PLAN.md Step 3C2 item 9). sprite.c notes each sprite it puts
 * on the screen while the view is on; the platform layer draws what BoxView_Collect gives over the world.
 */

#define BOX_VIEW_SPRITES 160
#define BOX_VIEW_SLOTS   16

typedef struct {
    const void *src; /* only to tell sprites apart (never read) */
    s16 x, y;        /* the sprite's position on the screen */
    u16 anim;
    u16 slots;       /* bit k: box k is on */
    Rect16 boxes[BOX_VIEW_SLOTS];
    bool8 hasCollision;
    u16 cw, ch;
} BoxViewSprite;

bool8 gBoxViewOn = FALSE;
static BoxViewSprite sNoted[BOX_VIEW_SPRITES];
static int sNotedCount;
static u32 sNotedFrame;

void BoxView_Set(bool32 on)
{
    gBoxViewOn = on ? TRUE : FALSE;
    sNotedCount = 0;
}

/* The highest box number the animation's steps set (its sprite keeps that many boxes): -1 for none. */
static int BoxView_AnimMaxSlot(u16 anim)
{
    SpriteStoreAnim a;
    int maxSlot = -1;
    if (anim == 0xFFFF || !SpriteStore_GetAnim(anim, &a)) {
        return -1;
    }
    for (int v = 0; v < a.variantCount; v++) {
        const s32 *w = (const s32 *)a.variants[v];
        for (int i = 0; w != NULL && i < 4096;) {
            s32 id = w[i];
            if (id >= 0) { /* a show: time, frame */
                i += 2;
                continue;
            }
            if (id == -6) {
                const AnimOpAddHitbox *cmd = (const AnimOpAddHitbox *)&w[i];
                int slot = (int)((u32)cmd->hitbox.index % 16u);
                maxSlot = MAX(maxSlot, slot);
            }
            if (id == -3 || id == -4 || id == -9) { /* loop, end, goto: the variant is over */
                break;
            }
            i += MAX(1, SpriteStore_CmdWords(id));
        }
    }
    return maxSlot;
}

void BoxView_NoteSprite(const SpriteInstance *s)
{
    BoxViewSprite *n;
    int maxSlot;
    const char *shapeName = NULL;
    if (!gBoxViewOn || s == NULL) {
        return;
    }
    if (sNotedFrame != gFrameCounter) {
        sNotedFrame = gFrameCounter;
        sNotedCount = 0;
    }
    /* a sprite put twice at one place is one; one sprite put at many places (the rings) is many */
    for (int i = 0; i < sNotedCount; i++) {
        if (sNoted[i].src == (const void *)s && sNoted[i].x == s->x && sNoted[i].y == s->y) {
            return;
        }
    }
    if (sNotedCount >= BOX_VIEW_SPRITES) {
        return;
    }
    n = &sNoted[sNotedCount++];
    memset(n, 0, sizeof(*n));
    n->src = s;
    n->x = s->x;
    n->y = s->y;
    n->anim = s->animId;
    /* only the boxes its animation sets: a sprite has room for those (and box 0 always) */
    maxSlot = MIN(BOX_VIEW_SLOTS - 1, BoxView_AnimMaxSlot(s->animId));
    for (int k = 0; k <= maxSlot; k++) {
        const HitboxSlot *hb = &s->hitboxSlots[k];
        if (HITBOX_SLOT_IN_USE(*hb)) {
            n->slots |= (u16)(1u << k);
            n->boxes[k].xMin = hb->bounds.xMin;
            n->boxes[k].yMin = hb->bounds.yMin;
            n->boxes[k].xMax = hb->bounds.xMax;
            n->boxes[k].yMax = hb->bounds.yMax;
        }
    }
    if (s->animId != 0xFFFF && SpriteStore_PoseCollision(s->animId, s->variant, s->scriptPos, &n->cw, &n->ch, &shapeName) && shapeName == NULL) {
        n->hasCollision = TRUE; /* a shape name belongs to a character: only players resolve one */
    }
}

int BoxView_NotedCount(void) { return sNotedCount; }

bool32 BoxView_NotedSprite(int i, u16 *anim, s16 *x, s16 *y)
{
    if (i < 0 || i >= sNotedCount) {
        return FALSE;
    }
    *anim = sNoted[i].anim;
    *x = sNoted[i].x;
    *y = sNoted[i].y;
    return TRUE;
}

int BoxView_FindNoted(u16 anim, s32 nearX, s32 nearY, s16 *x, s16 *y, Rect16 *hurtbox)
{
    int best = -1;
    s32 bestD = 0x7FFFFFFF;
    for (int i = 0; i < sNotedCount; i++) {
        s32 d;
        if (sNoted[i].anim != anim) {
            continue;
        }
        d = ABS(sNoted[i].x - nearX) + ABS(sNoted[i].y - nearY);
        if (d < bestD) {
            bestD = d;
            best = i;
        }
    }
    if (best >= 0) {
        *x = sNoted[best].x;
        *y = sNoted[best].y;
        if (hurtbox != NULL) {
            if (sNoted[best].slots & 1) {
                *hurtbox = sNoted[best].boxes[0];
            } else {
                memset(hurtbox, 0, sizeof(*hurtbox));
            }
        }
        return (sNoted[best].slots & 1) ? 2 : 1;
    }
    return 0;
}

static bool32 BoxView_PlayerInPlay(const PlayerActor *p) { return p->bodyDraw != NULL && p->identityBits.inputSource != 0; }

/* The ground quadrant the engine turns the player's sensors by: 0 floor below, 1 floor to the right,
 * 2 floor above, 3 floor to the left. In the air the sensors are not turned. */
static int BoxView_Quadrant(const PlayerActor *p)
{
    if (p->moveState & MOVE_FLAG_IN_AIR) {
        return 0;
    }
    return (((u8)(p->rotation + 0x20)) >> 6) & 3;
}

/* (dx, dy) in the player's own frame (floor below) to the world. */
static void BoxView_Turn(const PlayerActor *p, int q, s32 dx, s32 dy, s32 *wx, s32 *wy)
{
    s32 x = dx, y = dy;
    if (p->moveState & MOVE_FLAG_GRAVITY_FLIPPED) {
        y = -y;
    }
    switch (q) {
        case 1:
            *wx = y, *wy = -x;
            break;
        case 2:
            *wx = -x, *wy = -y;
            break;
        case 3:
            *wx = -y, *wy = x;
            break;
        default:
            *wx = x, *wy = y;
            break;
    }
}

int BoxView_PlayerTestPoints(const PlayerActor *p, s16 (*pts)[2], int max)
{
    const s32 hw = p->spriteOffsetX, hh = p->spriteOffsetY;
    const s32 px = I(p->qWorldX), py = I(p->qWorldY);
    const s32 side = hw + 2;
    const int q = BoxView_Quadrant(p);
    s32 local[160][2];
    int n = 0;

    /* the vanilla six: floor and ceiling sensors at the corners, the wall sensors at mid height */
    local[n][0] = -side, local[n++][1] = hh;
    local[n][0] = side, local[n++][1] = hh;
    local[n][0] = -side, local[n++][1] = -hh;
    local[n][0] = side, local[n++][1] = -hh;
    local[n][0] = -side, local[n++][1] = 0;
    local[n][0] = side, local[n++][1] = 0;
    /* a box wider than vanilla's: along the top and the bottom, no two points more than 8 px apart */
    if (hw > 6) {
        int segs = (2 * side + 7) / 8;
        for (int i = 1; i < segs && n + 2 <= (int)ARRAY_COUNT(local); i++) {
            s32 x = -side + (2 * side * i) / segs;
            local[n][0] = x, local[n++][1] = hh;
            local[n][0] = x, local[n++][1] = -hh;
        }
    }
    /* a box taller than vanilla's (player.c PlayerBox_TestSide): from the middle of each side toward each end, no
     * two points more than 8 px apart, stopping the step depth (MAX(14, hw + 8)) short of the ends */
    {
        s32 reach = hh - MAX(14, hw + 8);
        if (reach > 0) {
            int segs = (reach + 7) / 8;
            for (int i = 1; i <= segs && n + 4 <= (int)ARRAY_COUNT(local); i++) {
                s32 y = reach * i / segs;
                local[n][0] = -side, local[n++][1] = -y;
                local[n][0] = -side, local[n++][1] = y;
                local[n][0] = side, local[n++][1] = -y;
                local[n][0] = side, local[n++][1] = y;
            }
        }
    }
    for (int i = 0; i < n && i < max; i++) {
        s32 wx, wy;
        BoxView_Turn(p, q, local[i][0], local[i][1], &wx, &wy);
        pts[i][0] = (s16)(px + wx);
        pts[i][1] = (s16)(py + wy);
    }
    return MIN(n, max);
}

static int BoxView_Add(BoxViewItem *out, int n, int max, u8 kind, u16 color, s32 l, s32 t, s32 r, s32 b)
{
    if (n >= max) {
        return n;
    }
    out[n].kind = kind;
    out[n].color = color;
    out[n].l = (s16)CLAMP(l, -0x4000, 0x4000);
    out[n].t = (s16)CLAMP(t, -0x4000, 0x4000);
    out[n].r = (s16)CLAMP(r, -0x4000, 0x4000);
    out[n].b = (s16)CLAMP(b, -0x4000, 0x4000);
    return n + 1;
}

int BoxView_Collect(BoxViewItem *out, int max)
{
    int n = 0;
    if (!gBoxViewOn || !gInGameplayStage) {
        return 0;
    }
    /* other sprites first, so that the players' boxes are drawn over them */
    if (sNotedFrame == gFrameCounter || sNotedFrame + 1 == gFrameCounter) {
        for (int i = 0; i < sNotedCount; i++) {
            const BoxViewSprite *s = &sNoted[i];
            bool32 isBody = FALSE;
            for (int k = 0; k < (int)ARRAY_COUNT(gPlayers); k++) {
                isBody |= (gPlayers[k].bodyDraw != NULL && s->src == (const void *)&gPlayers[k].bodyDraw->s);
            }
            if (isBody) {
                continue; /* drawn with its player below */
            }
            if (s->hasCollision) {
                n = BoxView_Add(out, n, max, BOX_VIEW_RECT, BOX_VIEW_COLOR_COLLISION, s->x - s->cw / 2, s->y - s->ch / 2,
                                s->x + s->cw / 2 - 1, s->y + s->ch / 2 - 1);
            }
            for (int k = BOX_VIEW_SLOTS - 1; k >= 0; k--) {
                if (s->slots & (1u << k)) {
                    u16 c = (k == 0) ? BOX_VIEW_COLOR_HURTBOX : (k == 1) ? BOX_VIEW_COLOR_ATTACK : BOX_VIEW_COLOR_OTHER;
                    n = BoxView_Add(out, n, max, BOX_VIEW_RECT, c, s->x + s->boxes[k].xMin, s->y + s->boxes[k].yMin, s->x + s->boxes[k].xMax,
                                    s->y + s->boxes[k].yMax);
                }
            }
        }
    }
    for (int k = 0; k < (int)ARRAY_COUNT(gPlayers); k++) {
        const PlayerActor *p = &gPlayers[k];
        const SpriteInstanceHb2 *body;
        s32 x, y, hw, hh;
        s16 pts[160][2];
        int count;
        if (!BoxView_PlayerInPlay(p)) {
            continue;
        }
        body = &p->bodyDraw->s;
        x = I(p->qWorldX) - gCameraState.x;
        y = I(p->qWorldY) - gCameraState.y;
        hw = p->spriteOffsetX;
        hh = p->spriteOffsetY;
        if (BoxView_Quadrant(p) & 1) { /* on a wall: the box lies on its side */
            s32 t = hw;
            hw = hh;
            hh = t;
        }
        n = BoxView_Add(out, n, max, BOX_VIEW_RECT, BOX_VIEW_COLOR_COLLISION, x - hw, y - hh, x + hw - 1, y + hh - 1);
        /* the boxes as the game tests them (Player_CheckBodyHitboxOverlap, Player_CheckAttackHitboxOverlap): around the position shifted by the camera's wrapDeltaX */
        for (int b = (int)ARRAY_COUNT(body->hitboxSlots) - 1; b >= 0; b--) {
            const HitboxSlot *hb = &body->hitboxSlots[b];
            if (HITBOX_SLOT_IN_USE(*hb)) {
                u16 c = (b == 0) ? BOX_VIEW_COLOR_HURTBOX : (b == 1) ? BOX_VIEW_COLOR_ATTACK : BOX_VIEW_COLOR_OTHER;
                s32 bx = x + gCameraState.wrapDeltaX;
                n = BoxView_Add(out, n, max, BOX_VIEW_RECT, c, bx + hb->bounds.xMin, y + hb->bounds.yMin, bx + hb->bounds.xMax, y + hb->bounds.yMax);
            }
        }
        count = BoxView_PlayerTestPoints(p, pts, (int)ARRAY_COUNT(pts));
        for (int i = 0; i < count; i++) {
            n = BoxView_Add(out, n, max, BOX_VIEW_POINT, BOX_VIEW_COLOR_POINT, pts[i][0] - gCameraState.x, pts[i][1] - gCameraState.y, 0, 0);
        }
    }
    return n;
}
