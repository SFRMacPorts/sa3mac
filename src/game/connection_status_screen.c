#include "global.h"
#include "core.h"
#include "lib/m4a/m4a.h"
#include "game/main_menu.h"
#include "game/sa3/link_error_prompt.h"
#include "game/save.h"
#include "game/sa3/stage/stage.h"
#include "game/sa3/character_select.h"
#include "constants/songs.h"

typedef struct {
    u8 reserved0;
    u8 language;
    u8 promptKind;
    u8 outcome;
    u16 confirmTimer;
    u16 needsFadeSetup;
    u16 qBlend;
    s32 reserved0C;
    s32 reserved10;
    BgLayerState bgBackdrop;
    BgLayerState bgPanel;
    SpriteInstance sprPrompt;
} ConnectionStatusState;

void ConnectionStatus_InitPromptSprite(ConnectionStatusState *strc);
void ConnectionStatus_TaskFadeIn(void);
void ConnectionStatus_TaskFadeOut(void);
void ConnectionStatus_TaskAwaitInput(void);
void ConnectionStatus_TaskConfirmed(void);
void ConnectionStatus_DrawTextBg(ConnectionStatusState *strc, u8 param1);
void ConnectionStatus_DrawBackdropBg(ConnectionStatusState *strc, u8 param1);
void ConnectionStatus_DisplayPrompt(ConnectionStatusState *strc);
void ConnectionStatus_OnDestroy(TaskNode *t);

extern s16 CoopLink_PollHostSync(void);
extern s16 CoopLink_PollHostReady();
extern s16 CoopLink_PollClientSync(void);
extern void CoopLink_PollClientReady();
s16 MpLobby_PollHostNames(void);
s16 MpLobby_PollHostNamesAck(void);
s16 MpLobby_PollClientNames(void);

extern TileLoadEntryAnimFirst kConnectionStatusPressStartTileLoads[LANG_COUNT];
extern u16 kConnectionStatusTilemapIds[(LANG_COUNT + 1) * 4];

extern s16 CoopLink_Open(void);
extern void MpLobby_Open(void);
extern void MpLobby_ResetLink(void);
extern void LinkError_Show(void);

void ConnectionStatus_Create(u8 errorCode)
{
    TaskNode *t;
    ConnectionStatusState *strc;

    gDisplayControl = DISPCNT_OBJ_ON | DISPCNT_BG0_ON | DISPCNT_BG1_ON | DISPCNT_OBJ_1D_MAP | DISPCNT_MODE_0;

    t = Tasks_Spawn(ConnectionStatus_TaskFadeIn, sizeof(ConnectionStatusState), 0x100U, 0U, ConnectionStatus_OnDestroy);
    DmaFill32(3, 0, BG_CHAR_ADDR_FROM_BGCNT(2), 0x40);
    gBgFillTiles[2] = 0;
    gBgFillRects[2][0] = 0;
    gBgFillRects[2][1] = 0;
    gBgFillRects[2][2] = -1;
    gBgFillRects[2][3] = 0x40;
    gBgFillTiles[1] = 0;
    gBgFillRects[1][0] = 0;
    gBgFillRects[1][1] = 0;
    gBgFillRects[1][2] = -1;
    gBgFillRects[1][3] = 0x40;
    gBgFillTiles[0] = 0;
    gBgFillRects[0][0] = 0;
    gBgFillRects[0][1] = 0;
    gBgFillRects[0][2] = -1;
    gBgFillRects[0][3] = 0x40;

    strc = TASK_PAYLOAD(t);
    strc->language = ACTIVE_SAVE_PTR->language;
    strc->promptKind = errorCode;
    strc->outcome = 0;
    strc->reserved0 = 0;
    strc->reserved0C = 0;
    strc->reserved10 = 0;
    strc->needsFadeSetup = 1;
    strc->qBlend = 0;
    strc->confirmTimer = 0;
    ConnectionStatus_InitPromptSprite(strc);

    if (strc->promptKind == 2 || strc->promptKind == 3) {
        ConnectionStatus_DrawTextBg(strc, 5U);
        ConnectionStatus_DrawBackdropBg(strc, 1U);
        MpLobby_ResetLink();
        m4aMPlayAllStop();

        m4aSongNumStart(BGM_VS_MISS);
    } else {
        ConnectionStatus_DrawTextBg(strc, 3U);
        ConnectionStatus_DrawBackdropBg(strc, 0U);
        if (errorCode == 0) {
            CoopLink_Open();
        } else {
            MpLobby_Open();
        }

        m4aSongNumStart(BGM_VS_MUSIC_1);
    }
}

void ConnectionStatus_InitPromptSprite(ConnectionStatusState *strc)
{
    SpriteInstance *s;

    s = &strc->sprPrompt;
    s->animId = kConnectionStatusPressStartTileLoads[strc->language].animId;
    s->variant = kConnectionStatusPressStartTileLoads[strc->language].variant;
    s->lastVariantId = -1;
    s->x = 120;
    s->y = 140;
    s->oamOrderBits = 0;
    s->scriptPos = 0;
    s->qFrameTimer = 0;
    s->playbackRate = 0x10;
    s->frameFlags = 0;
    s->hitboxSlots[0].index = -1;
    SpriteAnim_Step(s);
}

void ConnectionStatus_TaskFadeIn(void)
{
    ConnectionStatusState *strc = TASK_PAYLOAD(gRunningTask);

    if (strc->needsFadeSetup != 0) {
        gDisplayControl |= DISPCNT_WIN0_ON;
        gWindowRegs[0] = WIN_RANGE(0, DISPLAY_WIDTH);
        gWindowRegs[2] = WIN_RANGE(0, DISPLAY_HEIGHT);
        gWindowRegs[4] |= 0x3F;
        gWindowRegs[5] |= 0x1F;
        gBlendRegs.ctrlBits = 0x3FFF;
        gBlendRegs.fadeAmount = 0x10;
        strc->qBlend = 0x1000;
        strc->needsFadeSetup = 0;
    }

    if (strc->promptKind == 0 || strc->promptKind == 1) {
        s16 linkPoll;
        if (strc->promptKind == 0) {
            if (gStageData.playerIndex == PLAYER_SLOT_A) {
                linkPoll = CoopLink_PollHostSync();
            } else {
                linkPoll = CoopLink_PollClientSync();
            }
        } else {
            if (gStageData.playerIndex == PLAYER_SLOT_A) {
                linkPoll = MpLobby_PollHostNames();
            } else {
                linkPoll = MpLobby_PollClientNames();
            }
        }

        if (linkPoll < 0) {
            LinkError_Show();
            return;
        }
    }

    if (gBlendRegs.fadeAmount != 0) {
        gBlendRegs.fadeAmount = (strc->qBlend >> 8);
        strc->qBlend -= Q(1);
    } else {
        strc->needsFadeSetup = 1;
        gBlendRegs.fadeAmount = 0;

        if (strc->promptKind == 2 || strc->promptKind == 3) {
            LinkError_Show();
        } else {
            gRunningTask->entryFn = ConnectionStatus_TaskAwaitInput;
        }
    }
}

void ConnectionStatus_TaskFadeOut(void)
{
    ConnectionStatusState *strc = TASK_PAYLOAD(gRunningTask);

    if (strc->needsFadeSetup != 0) {
        gDisplayControl |= DISPCNT_WIN0_ON;
        gWindowRegs[0] = WIN_RANGE(0, DISPLAY_WIDTH);
        gWindowRegs[2] = WIN_RANGE(0, DISPLAY_HEIGHT);
        gWindowRegs[4] |= 0x3F;
        gWindowRegs[5] |= 0x1F;
        gBlendRegs.ctrlBits = 0x3FFF;
        strc->needsFadeSetup = 0;
        strc->qBlend = 0;
    }
    if (strc->outcome != 1) {
        if (gStageData.playerIndex == PLAYER_SLOT_A) {
            CoopLink_PollHostReady();
        } else {
            CoopLink_PollClientReady();
        }
    }

    if (gBlendRegs.fadeAmount < 0x10) {
        gBlendRegs.fadeAmount = (strc->qBlend >> 8);
        strc->qBlend += Q(1);
        return;
    }

    gBlendRegs.fadeAmount = 0x10;

    if (strc->outcome == 2) {
        CharSelect_Create(CHARSEL_ENTRY_STORY_COOP);
    } else {
        if (strc->promptKind == 2) {
            MainMenu_Create(1, 0U);
        } else if (strc->promptKind == 3) {
            MainMenu_Create(0, 4U);
        } else {
            MainMenu_Create(0, 0U);
        }
    }
    Tasks_Kill(gRunningTask);
}

void ConnectionStatus_TaskAwaitInput(void)
{
    ConnectionStatusState *strc = TASK_PAYLOAD(gRunningTask);
    s16 linkStatus;
    s16 linkPoll;
    u8 unusedByte;

    if (strc->promptKind == 0) {
        if (gStageData.playerIndex == PLAYER_SLOT_A) {
            if (strc->outcome == 2) {
                linkPoll = CoopLink_PollHostReady();
            } else {
                linkPoll = CoopLink_PollHostSync();
            }
        } else {
            linkPoll = CoopLink_PollClientSync();
        }
    } else if (gStageData.playerIndex == PLAYER_SLOT_A) {
        if (strc->outcome == 2) {
            linkPoll = MpLobby_PollHostNamesAck();
        } else {
            linkPoll = MpLobby_PollHostNames();
        }
    } else {
        linkPoll = MpLobby_PollClientNames();
    }
    linkStatus = (s16)linkPoll;
    if (linkStatus < 0) {
        LinkError_Show();
        return;
    }

    if (((strc->promptKind == 0) && ((linkStatus & 0xF) == 3))
        || ((strc->promptKind == 1) && ((((linkStatus & 0xF) == 3)) || ((linkStatus & 0xF) == 7) || ((linkStatus & 0xF) == 0xF)))) {
        if (gStageData.playerIndex == PLAYER_SLOT_A) {
            ConnectionStatus_DisplayPrompt(strc);
            if (8 & gKeysDown) {
                ConnectionStatus_DrawTextBg(strc, 4U);
                ConnectionStatus_DrawBackdropBg(strc, 2U);
                strc->reserved0 = 1;
                strc->outcome = 2;
                strc->confirmTimer = 0;
                gRunningTask->entryFn = ConnectionStatus_TaskConfirmed;
                return;
            }
        }
        if (linkPoll & 0x10) {
            strc->outcome = 2;
            ConnectionStatus_DrawTextBg(strc, 4U);
            ConnectionStatus_DrawBackdropBg(strc, 2U);
            strc->confirmTimer = 0;
            gRunningTask->entryFn = ConnectionStatus_TaskConfirmed;
            return;
        }
    }
    if (B_BUTTON & gKeysDown) {
        MpLobby_ResetLink();
        m4aSongNumStart(0x6BU);
        strc->outcome = 1;
        gRunningTask->entryFn = ConnectionStatus_TaskFadeOut;
    }
}

void ConnectionStatus_TaskConfirmed(void)
{
    ConnectionStatusState *strc = TASK_PAYLOAD(gRunningTask);
    s16 linkPoll = 0;

    if (strc->promptKind == 0) {
        if (gStageData.playerIndex == PLAYER_SLOT_A) {
            if (strc->outcome == 2) {
                linkPoll = CoopLink_PollHostReady();
            } else {
                linkPoll = CoopLink_PollHostSync();
            }
        } else {
            linkPoll = CoopLink_PollClientSync();
        }
    } else {
        if (gStageData.playerIndex == PLAYER_SLOT_A) {
            if (strc->outcome == 2) {
                linkPoll = MpLobby_PollHostNamesAck();
            } else {
                linkPoll = MpLobby_PollHostNames();
            }
        } else {
            linkPoll = MpLobby_PollClientNames();
        }
    }
    if (linkPoll < 0) {
        LinkError_Show();
    } else {
        if (strc->confirmTimer == 0) {
            m4aSongNumStart(BGM_VS_SUCCESS);
        }

        if (++strc->confirmTimer >= 120) {
            gRunningTask->entryFn = ConnectionStatus_TaskFadeOut;
        }
    }
}

void ConnectionStatus_DrawTextBg(ConnectionStatusState *strc, u8 param1)
{
    gBgControlRegs[1] = BGCNT_SCREENBASE(14) | BGCNT_CHARBASE(1) | BGCNT_TXT256x256 | BGCNT_16COLOR | BGCNT_PRIORITY(0);
    gBgScrollShadow[1][0] = 0;
    gBgScrollShadow[1][1] = 0;
    {
        BgLayerState *bg = &strc->bgPanel;
        bg->tileGfx.dstAddr = BG_CHAR_ADDR(1);
        bg->tileGfx.animId = 0;
        bg->vramMap = BG_SCREEN_ADDR(14);
        bg->reserved18 = 0;
        bg->reserved1A = 0;
        bg->mapAssetId = kConnectionStatusTilemapIds[param1 + (strc->language * 4)];
        bg->srcTileX = 0;
        bg->srcTileY = 0;
        bg->destTileX = 0;
        bg->destTileY = 0;
        bg->viewTilesX = 256 / TILE_WIDTH;
        bg->viewTilesY = 256 / TILE_WIDTH;
        bg->paletteOffset = 0;
        bg->flags = 1;
        BgLayer_RenderTilemap(bg);
    }
}

void ConnectionStatus_DrawBackdropBg(ConnectionStatusState *strc, u8 param1)
{
    gBgControlRegs[0] = BGCNT_SCREENBASE(6) | BGCNT_CHARBASE(0) | BGCNT_TXT256x256 | BGCNT_16COLOR | BGCNT_PRIORITY(1);
    gBgScrollShadow[0][0] = 0;
    gBgScrollShadow[0][1] = 0;
    {
        BgLayerState *bg = &strc->bgBackdrop;
        bg->tileGfx.dstAddr = BG_CHAR_ADDR(0);
        bg->tileGfx.animId = 0;
        bg->vramMap = BG_SCREEN_ADDR(6);
        bg->reserved18 = 0;
        bg->reserved1A = 0;
        bg->mapAssetId = kConnectionStatusTilemapIds[param1];
        bg->srcTileX = 0;
        bg->srcTileY = 0;
        bg->destTileX = 0;
        bg->destTileY = 0;
        bg->viewTilesX = 256 / TILE_WIDTH;
        bg->viewTilesY = 256 / TILE_WIDTH;
        bg->paletteOffset = 0;
        bg->flags = 0;
        BgLayer_RenderTilemap(bg);
    }
}

void ConnectionStatus_DisplayPrompt(ConnectionStatusState *strc) { SpriteDraw_Emit(&strc->sprPrompt); }

void ConnectionStatus_OnDestroy(TaskNode *t) { }
