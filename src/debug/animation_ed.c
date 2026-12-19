#include "global.h"
#include "core.h"
#include "sprite.h"
#include "data/sprite_tables.h"
#include "constants/animations.h"
#include "constants/anim_commands.h"
#include "constants/tilemaps.h"
#include "animation_commands.h"

typedef struct {
    SpriteInstance previewSprite;
    SpriteInstance markerSprite;
    BgLayerState bg;
    s32 frameCount;
} AnimEdState;

void AnimEd_TaskPreview();
void AnimEd_PollAnimSwitch(AnimEdState *ed);
void AnimEd_RenderCmdMarkers(AnimEdState *ed);
void AnimEd_AdvanceCursor(const AnimOpRecord **pCursor);
s32 AnimEd_FindPlayingFrame(SpriteInstance *s);
void AnimEd_RenderTerminator(AnimEdState *ed);
void AnimEd_OnDestroy(struct TaskNode *t);
s32 AnimEd_CountFrames(AnimEdState *ed);

#define ANIMED_CMD_KIND_COUNT 13
#define ANIMED_CMD_ROW_HEIGHT 8
#define ANIMED_PANEL_TOP      (DISPLAY_HEIGHT - (ANIMED_CMD_KIND_COUNT * ANIMED_CMD_ROW_HEIGHT))
#define ANIMED_ROWS_TOP       (ANIMED_PANEL_TOP + ANIMED_CMD_ROW_HEIGHT)

s8 cmdSizes[ANIMED_CMD_KIND_COUNT] = {
    1,                                              ANIM_OP_WORD_COUNT(ACmd_Colors),
    ANIM_OP_WORD_COUNT(AnimOpRewind),          ANIM_OP_WORD_COUNT(AnimOpTerminate),
    ANIM_OP_WORD_COUNT(AnimOpPlaySound),   ANIM_OP_WORD_COUNT(AnimOpAddHitbox),
    ANIM_OP_WORD_COUNT(AnimOpShiftSprite),   ANIM_OP_WORD_COUNT(AnimOpNoopTwoOperands),
    ANIM_OP_WORD_COUNT(AnimOpSwitchAnim),   ANIM_OP_WORD_COUNT(AnimOpNoopThreeOperands),
    ANIM_OP_WORD_COUNT(AnimOpSetLayerPriority), ANIM_OP_WORD_COUNT(AnimOpSetDrawOrder),
    ANIM_OP_WORD_COUNT(ACmd_Look),
};

/* NOTE(Jace): This is still missing a lot of features, but right now it's more important to focus on removing ASM */

void AnimEd_Spawn(void)
{
    AnimEdState *ed = TASK_PAYLOAD(Tasks_Spawn(AnimEd_TaskPreview, sizeof(AnimEdState), 0x2000, 0, AnimEd_OnDestroy));
    SpriteInstance *s = &ed->previewSprite;
    SpriteInstance *sprIndicator = &ed->markerSprite;
    BgLayerState *bgA = &ed->bg;

    gDisplayControl |= DISPCNT_BG0_ON;
#if 0
    gBgControlRegs[0] = BGCNT_256COLOR | BGCNT_AFF256x256 | BGCNT_SCREENBASE(14) | BGCNT_CHARBASE(1) | BGCNT_PRIORITY(3);
    gBgScrollShadow[0][0] = 0;
    gBgScrollShadow[0][1] = 0;
    bgA->tileGfx.dstAddr = BG_CHAR_ADDR(1);
    bgA->tileGfx.animId = 0;
    bgA->vramMap = BG_SCREEN_ADDR(14);
    bgA->reserved18 = 0;
    bgA->reserved1A = 0;
    bgA->mapAssetId = 434;
    bgA->srcTileX = 0;
    bgA->srcTileY = 0;
    bgA->destTileX = 0;
    bgA->destTileY = 0;
    bgA->viewTilesX = 32;
    bgA->viewTilesY = 32;
    bgA->paletteOffset = 0;
    bgA->flags = 0;
    BgLayer_RenderTilemap(bgA);
#endif

    {
        AnimIndex anim = ANIMATION_ASCII;
        u8 pattern = 0;
        SPRITE_SETUP_NO_ALLOC(s, anim, pattern, 0, 2, 0);
        s->x = DISPLAY_CENTER_X + 32;
        s->y = 32;
        SpriteAnim_Step(s);
        SpriteDraw_Emit(s);

        ed->frameCount = AnimEd_CountFrames(ed);
    }

    {
        const s32 indicatorSize = 4;
        AnimIndex anim = ANIMATION_BUZZER_PROJ;
        u8 pattern = 0;
        SPRITE_SETUP_FULL(sprIndicator, anim, pattern, 3, 3);
        SpriteAnim_Step(sprIndicator);
    }
}

void AnimEd_TaskPreview()
{
    AnimEdState *ed = TASK_PAYLOAD(gRunningTask);
    SpriteInstance *s = &ed->previewSprite;
    SpriteInstance *sprIndicator = &ed->markerSprite;

    AnimEd_PollAnimSwitch(ed);

    if (gSpriteTableBase->animations[s->animId] == NULL) {
        // Render "EMPTY" string
    } else {
        SpriteAnim_Step(s);
        SpriteDraw_Emit(s);

        AnimEd_RenderCmdMarkers(ed);
    }
}

void AnimEd_PollAnimSwitch(AnimEdState *ed)
{
    SpriteInstance *s = &ed->previewSprite;

    if (gHeldKeys & L_BUTTON) {
        AnimIndex newAnim = (s->animId - 1);

        if (newAnim == (AnimIndex)-1) {
            newAnim = ANIMATION_COUNT - 1;
        }

        s->animId = newAnim;
    } else if (gHeldKeys & R_BUTTON) {
        AnimIndex newAnim = (s->animId + 1) % ANIMATION_COUNT;

        s->animId = newAnim;
    }

    if (gHeldKeys & (L_BUTTON | R_BUTTON)) {
        ed->frameCount = AnimEd_CountFrames(ed);
    }
}

#define ANIMED_IS_TERMINAL_CMD(_cmd)    (((_cmd)->id == ANIMATION_CMD_END) || ((_cmd)->id == ANIMATION_CMD_JUMP_BACK))
#define ANIMED_IS_FRAME_CMD(_cmd) ((_cmd)->id >= 0)

// TODO: Only call this when sprPreview anim changed.
s32 AnimEd_CountFrames(AnimEdState *ed)
{
    SpriteInstance *sprPreview = &ed->previewSprite;
    const AnimOpRecord **patterns = gSpriteTableBase->animations[sprPreview->animId];
    s32 frameCount = 0;

    if (patterns != NULL) {
        const AnimOpRecord *cursor = patterns[sprPreview->variant];

        while (!ANIMED_IS_TERMINAL_CMD(cursor)) {
            if (ANIMED_IS_FRAME_CMD(cursor)) {
                frameCount++;
            }

            AnimEd_AdvanceCursor(&cursor);
        }
    }

    return frameCount;
}

void AnimEd_AdvanceCursor(const AnimOpRecord **pCursor)
{
    s32 *cmd = (s32 *)(*pCursor);
    s32 dummy;

    if ((*pCursor)->id < 0) {
        cmd += cmdSizes[~((*pCursor)->id)];
    } else {
        cmd += cmdSizes[~ANIMATION_CMD_SHOW_FRAME];
    }

    *pCursor = (const AnimOpRecord *)cmd;
}

void AnimEd_RenderCmdMarkers(AnimEdState *ed)
{
    SpriteInstance *sprPreview = &ed->previewSprite;
    SpriteInstance *sprIndicator = &ed->markerSprite;
    const AnimOpRecord **patterns = gSpriteTableBase->animations[sprPreview->animId];

    if (patterns != NULL) {
        const AnimOpRecord *cursorFirst = patterns[sprPreview->variant];
        const AnimOpRecord *cursor = cursorFirst;

        s32 frame = 0;
        s32 currentFrame = AnimEd_FindPlayingFrame(sprPreview);
        s32 frameCount = ed->frameCount;
        s32 margin = 10;
        float invFrame = 1. / (float)frameCount;

        while (!ANIMED_IS_TERMINAL_CMD(cursor)) {
            float normalizedX = ((float)frame) * invFrame;
            sprIndicator->x = margin + (s32)((float)(DISPLAY_WIDTH - 2 * margin) * normalizedX);

            while (!ANIMED_IS_FRAME_CMD(cursor)) {
                sprIndicator->y = ANIMED_ROWS_TOP + (~cursor->id) * (2 * ANIMED_CMD_ROW_HEIGHT);
                SpriteDraw_Emit(sprIndicator);
                AnimEd_AdvanceCursor(&cursor);
            }

            if (frame == currentFrame) {
                sprIndicator->y = ANIMED_ROWS_TOP - ANIMED_CMD_ROW_HEIGHT;
                SpriteDraw_Emit(sprIndicator);
            }

            frame++;
            // Skip DISPLAY command
            AnimEd_AdvanceCursor(&cursor);
        }

        AnimEd_RenderTerminator(ed);
    }
}

s32 AnimEd_FindPlayingFrame(SpriteInstance *s)
{
    s32 frameIndex = 0;
    const AnimOpRecord **patterns = gSpriteTableBase->animations[s->animId];

    if (patterns != NULL) {
        const AnimOpRecord *cursorFirst = patterns[s->variant];
        const AnimOpRecord *cursor = cursorFirst;
        s32 i;

        for (i = 0; i < s->scriptPos;) {
            if (cursor->id < 0) {
                AnimEd_AdvanceCursor(&cursor);
            } else {
                frameIndex++;
                AnimEd_AdvanceCursor(&cursor);
            }

            if (cursor->id < 0) {
                i += cmdSizes[~cursor->id];
            } else {
                i += cmdSizes[~ANIMATION_CMD_SHOW_FRAME];
            }
        }

        if (frameIndex > 0) // this *should* always be true.
        {
            frameIndex--;
        }
    }

    return frameIndex;
}

void AnimEd_RenderTerminator(AnimEdState *ed) { }

void AnimEd_OnDestroy(struct TaskNode *t) { }
