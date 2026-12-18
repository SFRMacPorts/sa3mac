#include <math.h> // powf
#include <limits.h> // UINT_MAX, USHRT_MAX
#include "global.h"
#include "flags.h"
#include "core.h"
#include "color.h"
#include "palette_filter.h"

// TODO: Merge this module with palette_filter.c!

bool32 SpriteRig_CheckRectOverlap(SpriteRigNode **nodes, u8 nodeCount, u8 hitboxIdx, HitRect8 *otherRect, s16 screenX, s16 screenY)
{
    s32 result = 0;
    s16 i;

    for (i = 0; i < nodeCount; i++) {
        SpriteRigNode *data = nodes[i];
        if (data->partSprite->hitboxSlots[hitboxIdx].index != HITBOX_SLOT_EMPTY) {
            if (DBOX_OVERLAP(screenX, screenY, (*otherRect), data->partSprite->x, data->partSprite->y, data->partSprite->hitboxSlots[hitboxIdx].bounds)) {
                result = 1;
            }
        }

        if ((data->childCount != 0) && (SpriteRig_CheckRectOverlap(&data->children[0], data->childCount, hitboxIdx, otherRect, screenX, screenY) != 0)) {
            result = 1;
        }
    }

    return result;
}

static inline s32 SpriteRig_ReadPosX(SpriteInstance *s) { return s->x; }

static inline s32 SpriteRig_ReadPosY(SpriteInstance *s) { return s->y; }

// TODO: Fake-match!
bool32 SpriteRig_CheckPointOverlap(SpriteRigNode **nodes, u8 nodeCount, u8 hitboxIdx, s16 pointX, s16 pointY)
{
    bool32 result = FALSE;
    s16 i;

    for (i = 0; i < nodeCount; i++) {
        SpriteRigNode *data = nodes[i];
        SpriteInstance *s = data->partSprite;
        if (s->hitboxSlots[hitboxIdx].index != -1) {
            HitboxSlot *hb = &s->hitboxSlots[hitboxIdx];
            if ((s->hitboxSlots[hitboxIdx].bounds.xMin <= SpriteRig_ReadPosX(s)) && (s->hitboxSlots[hitboxIdx].bounds.xMax >= s->x)
                && (s->hitboxSlots[hitboxIdx].bounds.yMin <= SpriteRig_ReadPosY(s)) && (s->hitboxSlots[hitboxIdx].bounds.yMax >= s->y)) {
                result = TRUE;
            }
        }
        if ((data->childCount != 0) && (SpriteRig_CheckPointOverlap(&data->children[0], data->childCount, hitboxIdx, pointX, pointY) != 0)) {
            result = TRUE;
        }
    }
    return result;
}

void SpriteRig_FreeNodes(SpriteRigNode **arr, u8 arrCount)
{
    s16 i;

    for (i = 0; i < arrCount; i++) {
        SpriteRigNode *data = arr[i];

        if (data->childCount != 0) {
            SpriteRig_FreeNodes(&data->children[0], data->childCount);
        }

        if (data->partSprite != NULL) {
            if (data->curSpriteEntry[1] == 0) {
            }
            IwramHeap_Release(data->partSprite);
        }

        IwramHeap_Release(data);
    }
}

void SpriteRig_UpdateSprites(SpriteRigNode **nodes, u8 nodeCount)
{
    s16 i;

    for (i = 0; i < nodeCount; i++) {
        SpriteRigNode *data = nodes[i];
        SpriteInstance *s = data->partSprite;

        if (s != NULL) {
            if (FRAME_BIT_GET(s, BG_ID) != 0) {
                BgAnim_StepSprite(s);
            } else {
                SpriteAnim_Step(s);
            }
        }

        if (data->childCount != 0) {
            SpriteRig_UpdateSprites(&data->children[0], data->childCount);
        }
    }
}
