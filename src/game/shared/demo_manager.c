#include "global.h"
#include "core.h"
#include "lib/m4a/m4a.h"
#include "stage_entry.h" // StageEntry_WarpToLevel, StageEntry_InitSessionState
#include "game/game.h"
#include "game/game_over.h"
#include "game/shared/stage/player.h"
#include "game/save.h" // LANG_COUNT
#include "game/screen_fade.h"
#include "game/sa3/stage/stage.h"
#include "constants/animations.h"
#include "constants/zones.h"
#include "platform/shared/mod_characters.h"

#define DEMO_LABEL_POS_X DISPLAY_CENTER_X
#define DEMO_LABEL_POS_Y (DISPLAY_CENTER_Y + 16)

#define DEMO_PROMPT_POS_X DISPLAY_CENTER_X
#define DEMO_PROMPT_POS_Y (DISPLAY_CENTER_Y + 40)

#define DEMO_TOTAL_FRAMES         DURATION_FRAMES(0, 30)
#define DEMO_FADE_BEGIN_FRAMES    DURATION_FRAMES(0, 1.2)
#define DEMO_PROMPT_HIDDEN_FRAMES DURATION_FRAMES(0, 0.5)
#define DEMO_PROMPT_SHOWN_FRAMES  DURATION_FRAMES(0, 1.0)
#define DEMO_PROMPT_CYCLE_FRAMES  (DEMO_PROMPT_HIDDEN_FRAMES + DEMO_PROMPT_SHOWN_FRAMES)

typedef struct DemoPlayOverlay {
    /* 0x00 */ s16 framesLeft;
    /* 0x02 */ s16 blinkFrame;
    /* 0x04 */ SpriteInstance sprPressStart;
    /* 0x2C */ SpriteInstance labelSprite;
    /* 0x54 */ ScreenFadeState fadeCtl;
    /* 0x60 */ s16 reserved60;
    /* 0x62 */ s16 reserved62;
} DemoPlayOverlay;

typedef struct DemoPlayCreditsFade {
    /* 0x00 */ s16 tFadeDelay;
    /* 0x04 */ ScreenFadeState fadeCtl;
} DemoPlayCreditsFade;

typedef struct DemoPlayPromptSpec {
    AnimIndex animId;
    u8 variant;
    u8 tileCount;
} DemoPlayPromptSpec;

const DemoPlayPromptSpec kDemoPlayPromptAnims[LANG_COUNT] = {
    [LANG_JA] = { ANIMATION_TITLE_PRESS_START_JP, 0, 46 }, //
    [LANG_EN] = { ANIMATION_TITLE_PRESS_START_EN, 0, 30 }, //
    [LANG_DE] = { ANIMATION_TITLE_PRESS_START_DE, 0, 34 }, //
    [LANG_FR] = { ANIMATION_TITLE_PRESS_START_FR, 0, 46 }, //
    [LANG_ES] = { ANIMATION_TITLE_PRESS_START_ES, 0, 30 }, //
    [LANG_IT] = { ANIMATION_TITLE_PRESS_START_IT, 0, 30 }, //
};

void DemoPlay_TaskSplashTexts(void);
void DemoPlay_OnDestroy(struct TaskNode *t);
void DemoPlay_TaskCreditsFadeout(void);

extern void Game_StartOpening(void);
extern void Game_StartTitle(void);
extern void DemoPlay_ReleaseInputTape(PlayerActor *p);
extern void CreditsScrollBg_Create(u8);

void DemoPlay_BeginAttractSession(void)
{
    gStageData.playerIndex = PLAYER_SLOT_A;
    ACTIVE_PLAY_MODE = PLAY_MODE_ATTRACT_DEMO;
    gStageData.zone = ZONE_INDEX_0;
    gStageData.act = ACT_SLOT_STAGE_1;
    ACTIVE_LEVEL_ID = LEVEL_ID_OF(ZONE_INDEX_0, ACT_SLOT_STAGE_1);
    StageEntry_InitSessionState();

    {
        int demoLeader = ModChar_Find("sonic");
        int demoPartner = ModChar_Find("tails");
        if (demoLeader < 0 || !ModChar_IsPlayable(demoLeader) || demoPartner < 0 || !ModChar_IsPlayable(demoPartner)) {
            int fallbackLeader = 0;
            int fallbackPartner = 0;
            if (ModChar_StartingTeam(&fallbackLeader, &fallbackPartner)) {
                if (demoLeader < 0 || !ModChar_IsPlayable(demoLeader)) {
                    demoLeader = fallbackLeader;
                }
                if (demoPartner < 0 || !ModChar_IsPlayable(demoPartner)) {
                    demoPartner = fallbackPartner;
                }
            } else {
                if (demoLeader < 0) demoLeader = 0;
                if (demoPartner < 0) demoPartner = 0;
            }
        }
        ModChar_ClearPlayerChars();
        gPlayers[PLAYER_SLOT_A].identityBits.partnerIndex = PLAYER_SLOT_B;
        gPlayers[PLAYER_SLOT_A].identityBits.character = (u16)demoLeader;
        gPlayers[PLAYER_SLOT_A].identityBits.inputSource = 4;
        gPlayers[PLAYER_SLOT_B].identityBits.partnerIndex = PLAYER_SLOT_A;
        gPlayers[PLAYER_SLOT_B].identityBits.character = (u16)demoPartner;
        gPlayers[PLAYER_SLOT_B].identityBits.inputSource = 2;
        gPlayers[PLAYER_SLOT_C].identityBits.inputSource = 0;
        gPlayers[PLAYER_SLOT_D].identityBits.inputSource = 0;
    }

    StageEntry_WarpToLevel(ACTIVE_LEVEL_ID, 0);
}

void DemoPlay_SpawnOverlayTask(void)
{
    DemoPlayOverlay *demo;
    SpriteInstance *s;
    ScreenFadeState *fade;

    demo = TASK_PAYLOAD(Tasks_Spawn(DemoPlay_TaskSplashTexts, sizeof(DemoPlayOverlay), 0x1000U, 0U, DemoPlay_OnDestroy));
    demo->framesLeft = DEMO_TOTAL_FRAMES;
    demo->reserved62 = 0;
    demo->reserved60 = 0;
    demo->blinkFrame = 0;

    s = &demo->sprPressStart;
    s->animId = kDemoPlayPromptAnims[gStageData.language].animId;
    s->x = DEMO_PROMPT_POS_X;
    s->y = DEMO_PROMPT_POS_Y;
    s->oamOrderBits = 0;
    s->qFrameTimer = 0;
    s->lastAnimId = -1;
    s->variant = kDemoPlayPromptAnims[gStageData.language].variant;
    s->lastVariantId = -1;
    s->playbackRate = SPRITE_PLAYBACK_RATE(1.0);
    s->frameFlags = 0;
    s->hitboxSlots[0].index = -1;
    SpriteAnim_Step(s);

    s = &demo->labelSprite;
    s->animId = ANIMATION_DEMO_PLAY;
    s->x = DEMO_LABEL_POS_X;
    s->y = DEMO_LABEL_POS_Y;
    s->oamOrderBits = 0;
    s->qFrameTimer = 0;
    s->lastAnimId = -1;
    s->variant = 0;
    s->lastVariantId = -1;
    s->playbackRate = SPRITE_PLAYBACK_RATE(1.0);
    s->frameFlags = 0;
    s->hitboxSlots[0].index = HITBOX_SLOT_EMPTY;
    SpriteAnim_Step(s);

    fade = &demo->fadeCtl;
    fade->windowId = 0;
    fade->flags = 1;
    fade->level = 0;
    fade->speed = Q(0.5);
    fade->blendCtrlValue = 0xBF;
    fade->blendAlphaValue = 0;
}

void DemoPlay_TaskSplashTexts(void)
{
    DemoPlayOverlay *demo = TASK_PAYLOAD(gRunningTask);
    SpriteInstance *s;

    if (demo->framesLeft < DEMO_FADE_BEGIN_FRAMES) {
        ScreenFade_Advance(&demo->fadeCtl);
    }

    if (demo->framesLeft <= 0) {
        TASKS_DESTROY_EVERY();
        BG_UPDATE_QUEUE_STALL();
        gBgSpriteListCount = 0;
        VRAM_COPY_QUEUE_STALL();
        m4aMPlayAllStop();
        Game_StartOpening();
    } else if (START_BUTTON & gKeysDown) {
        StageController_DestroyPlayersAndCamera();
        m4aMPlayAllStop();
        Game_StartTitle();
    } else {
        if (gStageData.stageState == STAGE_STATE_PLAYING) {
            if (demo->blinkFrame > DEMO_PROMPT_CYCLE_FRAMES) {
                demo->blinkFrame = 0;
            }

            if (demo->blinkFrame >= DEMO_PROMPT_HIDDEN_FRAMES) {
                s = &demo->sprPressStart;
                SpriteAnim_Step(s);
                SpriteDraw_Emit(s);
            }

            s = &demo->labelSprite;
            SpriteAnim_Step(s);
            SpriteDraw_Emit(s);
        }

        demo->framesLeft--;
        demo->blinkFrame++;
    }
}

void DemoPlay_InitCreditsFadeout(void)
{
    DemoPlayCreditsFade *fadeout;
    ScreenFadeState *fade;

    fadeout = TASK_PAYLOAD(Tasks_Spawn(DemoPlay_TaskCreditsFadeout, sizeof(DemoPlayCreditsFade), 0x1000U, 0U, NULL));
    fadeout->tFadeDelay = DURATION_FRAMES(0, 10);
    fade = &fadeout->fadeCtl;
    fade->windowId = 0;
    fade->flags = 1;
    fade->level = 0;
    fade->speed = Q(0.5);
    fade->blendCtrlValue = 0xFF;
    fade->blendAlphaValue = 0;
    ScreenFade_ApplyRegisters(fade);
}

void DemoPlay_OnDestroy(struct TaskNode *t)
{
    DemoPlayOverlay *demo = TASK_PAYLOAD(t);
}

void DemoPlay_TaskCreditsFadeout(void)
{
    DemoPlayCreditsFade *fadeout = TASK_PAYLOAD(gRunningTask);

    if (fadeout->tFadeDelay != 0) {
        fadeout->tFadeDelay--;
    } else if (ScreenFade_Advance(&fadeout->fadeCtl) != FADE_STATE_ACTIVE) {
        // BUG: It seems like DemoPlay_ReleaseInputTape() is never called, because
        //      DemoPlay_TaskSplashTexts() seems to always end before DemoPlay_TaskCreditsFadeout().
        //      And since it calls TASKS_DESTROY_EVERY(), that includes this task.
        DemoPlay_ReleaseInputTape(&gPlayers[PLAYER_SLOT_A]);
        StageController_DestroyPlayersAndCamera();
        TASKS_DESTROY_EVERY();
        BG_UPDATE_QUEUE_STALL();
        gBgSpriteListCount = 0;
        VRAM_COPY_QUEUE_STALL();
        CreditsScrollBg_Create(ZONE_INDEX_FINALE - gStageData.zone);
    }
}
