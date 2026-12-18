#include <stdio.h>
#include "global.h"
#include "core.h"
#include "lib/m4a/m4a.h"
#include "game/save.h"
#include "game/sa3/character_select.h"
#include "game/screen_fade.h"
#include "game/sa3/stage/stage.h" // gStageData
#include "animation_commands_bg.h" // BgText_DrawString
#include "mp_link_sync.h"
#include "constants/characters.h"
#include "constants/songs.h"
#include "platform/shared/mod_events.h"
#include "platform/shared/mod_characters.h"

typedef struct {
    /* 0x000 */ u8 pad00[0x10];
    /* 0x000 */ s16 selectedOption;
    /* 0x000 */ u8 pad12[0xFAE];
    /* 0xFC0 */ ScreenFadeState screenFader;
} LinkLobbyModeMenu; /* 0xFCC */

void LinkLobby_CreateConnectionCheck(u8);
void LinkLobby_TaskModeMenuInput(void);
void LinkLobby_TaskConnectFadeIn(void);
void LinkLobby_TaskWaitForPeers(void);
void LinkLobby_TaskLinkEstablishedWait(void);
void LinkLobby_DrawStatusText(CharSelectLinkData *strcEC, u8 statusIndex);
void LinkLobby_DrawPlayerCount(CharSelectLinkData *lobby, s8 linkedPeerCount);
void LinkLobby_DrawBackdrop(CharSelectLinkData *lobby, u8 backdropIndex);
void LinkLobby_DrawPressStart(CharSelectLinkData *lobby);
void LinkLobby_TaskStartCharacterSelect(void);
void LinkLobby_TaskSelectFirstCharacter(void);
void LinkLobby_TaskAwaitFirstPickReply(void);
void LinkLobby_TaskSyncFirstPicks(void);
void LinkLobby_TaskRetryFirstPick(void);
void LinkLobby_TaskAwaitPickedCharacters(void);
void LinkLobby_TaskAssignFirstPair(void);
void LinkLobby_TaskVerifySecondPair(void);
void LinkLobby_TaskSelectSecondCharacter(void);
void LinkLobby_TaskAwaitSecondPickReply(void);
void LinkLobby_TaskSyncSecondPicks(void);
void LinkLobby_TaskCommitCharacters(void);
void LinkLobby_TaskStageSelectCountdown(void);
void LinkLobby_TaskPrepareStageSelect(void);
void LinkLobby_TaskInitStageSelect(void);
void LinkLobby_TaskStageSelect(void);
void LinkLobby_TaskStageConfirmFadeOut(void);
void LinkLobby_TaskModeMenuFadeIn(void);
void LinkLobby_TaskModeMenuDispatch(void);
void LinkLobby_TaskAbortToChaoMenu(void);
void LinkLobby_TaskAwaitSecondPickAck(void);
void LinkLobby_TaskWaitForTeardown(void);
void LinkLobby_TaskStartCountdown(void);
void LinkLobby_TaskConfirmStage(void);
void LinkLobby_TaskStageFadeOut(void);
void LinkLobby_TaskLaunchStage(void);
void LinkLobby_DoNothingTick(void);
void LinkLobby_DoNothingHook(void);

s16 MpLobby_ClientTrackHostSlots(u8 cursorChar);
s16 MpLobby_SendSlotRequest(u8 cursorChar);

extern s16 MpLobby_PollHostNamesAck(void);
extern s16 MpLobby_PollClientNamesAck(void);
extern s16 MpLobby_ClientConfirmSlot(u16);
extern void MpLobby_BeginSlotSelect();
extern void MpLobby_BeginTeamSelect();
extern void MpLobby_ResetLink(void);
extern void LinkError_Show(void);
extern void MpLobby_Open(void);
extern void MpLobby_FillNamePacket(void); // 0x080256E0
extern s16 MpLobby_PollHostNames();
extern s16 MpLobby_PollClientNames();
extern void LinkInit_ResetMultiSio(void);

s16 MpLobby_ClientPollSlotResult(u8 cursorChar);
s16 MpLobby_ClientPollTeamSlots(u8 cursorChar);
s16 MpLobby_ClientConfirmTeamSlot(u8 cursorChar);
s16 MpLobby_SendTeamSelect(u8 cursorChar);
s16 MpLobby_SendSlotRelease(u8 cursorChar);
extern s32 MpLobby_PollReadyEcho();
extern s16 MpLobby_HostPollFinal();
extern s16 MpLobby_PollFinalAck();

extern void StageEntry_StartMultiplayerLevel(s16 level);

extern s16 MpLobby_PollTeamPartner(s16);
extern s16 MpLobby_SendTeamRelease(s16);
extern s16 MpLobby_PollTeamConfirm(s16);
extern s16 MpLobby_ClientPollTeamResult(s16);
extern s16 MpLobby_SendCharLock(void);
extern s16 MpLobby_ClientPollCharLock(void);
extern s16 MpLobby_HostConfirmStageChoice(void);
extern s16 MpLobby_ClientPollStageConfirm(void);
extern s16 MpLobby_PollCharLockReq(void);
extern void SinglePakTransfer_Create(void);
extern s16 MpLobby_HostPollCharLockDone(void);
extern s16 MpLobby_HostSendStageChoice(s16);
extern s16 MpLobby_ClientPollStageChoice(void);
extern s16 MpLobby_PollCharLockDoneAck(void);
extern void LinkLobby_DrawStageSelectText(void);
void Game_StartMainMenu(s16 highlitButton, u8 entryMode);

extern u8 gLinkLobbyPeerCharacters[4];
extern u8 kLinkLobbyPeerSlotOrder[3][4];
extern const char kLinkLobbySelectStageText[];
extern const char kLinkLobbyZoneActFormat[];
extern const char kLinkLobbyPressAPrompt[];
extern const char kLinkLobbyPleaseWaitText[];
extern const u8 kLinkLobbyStageList[0x15];
extern u8 kLinkDebugAsciiGlyphs[]; // NOTE: Not the actual pointer. Like SA1/SA2 the font was only included in debug builds.

extern const u16 kConnectionStatusTilemapIds[];

extern TileLoadEntryAnimFirst kConnectionStatusPressStartTileLoads[6];
extern TileLoadEntryAnimFirst kTitleScreenFooterTile;
extern TileLoadEntryAnimFirst kLinkLobbyPlayerCountSprites[3];

extern void CharSelectMp_Create(CharSelectLinkData *linkData);

extern s32 MpLobby_HostSelectCharacter(u8);
extern s32 MpLobby_PollSlotSelection(u8);

static u8 SioDebug_SelectOrder(int charId)
{
    const ModCharDef *def = ModChar_Get(charId);
    if (def != NULL && def->selectOrder >= 0 && def->selectOrder < 255) {
        return (u8)def->selectOrder;
    }
    return 0;
}

static void SioDebug_PlaySelectVoice(int charId)
{
    u16 cue = ModChar_SoundCueForPair(charId, -1, FALSE, MOD_SND_VOICE_SELECT, 0);
    if (cue != 0) {
        m4aSongNumStart(cue);
    }
}

static u16 SioDebug_CharAtOrder(int orderIdx)
{
    int count = ModChar_GetCount();
    int bestId = -1;
    int target = (orderIdx < 0) ? 0 : orderIdx;
    int step;
    int lastOrder = -32768;
    int lastId = -1;
    for (step = 0; step <= target; step++) {
        int i;
        int curOrder = 32767;
        int curId = -1;
        for (i = 0; i < count; i++) {
            const ModCharDef *d = ModChar_Get(i);
            if (d == NULL || !ModChar_IsPlayable(i)) {
                continue;
            }
            if (d->selectOrder > lastOrder || (d->selectOrder == lastOrder && i > lastId)) {
                if (d->selectOrder < curOrder || (d->selectOrder == curOrder && (curId < 0 || i < curId))) {
                    curOrder = d->selectOrder;
                    curId = i;
                }
            }
        }
        if (curId < 0) {
            break;
        }
        bestId = curId;
        lastOrder = curOrder;
        lastId = curId;
    }
    return (bestId >= 0) ? (u16)bestId : 0;
}

void LinkLobby_TaskModeMenuInput(void)
{
    LinkLobbyModeMenu *strcFCC = TASK_PAYLOAD(gRunningTask);
    ScreenFadeState *fade;

    fade = &strcFCC->screenFader;
    if ((A_BUTTON | START_BUTTON) & gKeysDown) {
        fade->windowId = 0;
        fade->flags = 1;
        fade->level = 0;
        fade->speed = 0x200;
        fade->blendCtrlValue = 0xFF;
        fade->blendAlphaValue = 0;
        ScreenFade_ApplyRegisters(fade);

        gRunningTask->entryFn = LinkLobby_TaskModeMenuDispatch;
    } else if (B_BUTTON & gKeysDown) {
        m4aSongNumStart(SFX_ABORT);
        strcFCC->selectedOption = 2;
        fade->windowId = 0;
        fade->flags = 1;
        fade->level = 0;
        fade->speed = 0x200;
        fade->blendCtrlValue = 0xFF;
        fade->blendAlphaValue = 0;
        ScreenFade_ApplyRegisters(fade);

        gRunningTask->entryFn = LinkLobby_TaskModeMenuDispatch;
    } else if (0xC0 & gKeysAutoRepeat) {
        if (0x40 & gKeysAutoRepeat) {
            if (strcFCC->selectedOption == 0) {
                strcFCC->selectedOption = 2;
                return;
            }

            strcFCC->selectedOption -= 1;
        } else if (0x80 & gKeysAutoRepeat) {
            if (strcFCC->selectedOption == 2) {
                strcFCC->selectedOption = 0;
                return;
            }

            strcFCC->selectedOption += 1;
        }
    }
}

void LinkLobby_CreateConnectionCheck(u8 startMode)
{
    ModEvent_Screen("multiplayer_link");
    s32 unusedPad;
    s16 unusedHalfA;
    s16 peerIdx;
    u16 unusedHalfB;
    u8 *unusedPtr;
    u8 mode;
    CharSelectLinkData *strcEC;
    ScreenFadeState *fade;

    mode = startMode;
    gDisplayControl = 0x1340;
    strcEC = TASK_PAYLOAD(Tasks_Spawn(LinkLobby_TaskConnectFadeIn, sizeof(CharSelectLinkData), 0x1000U, 0U, NULL));
    fade = &strcEC->screenFader;
    fade->windowId = 0;
    fade->flags = 2;
    fade->level = 0;
    fade->speed = 0x200;
    fade->blendCtrlValue = 0xFF;
    fade->blendAlphaValue = 0;
    ScreenFade_ApplyRegisters(fade);
    for (peerIdx = 0; peerIdx < 4; peerIdx++) {
        strcEC->peerCharacters[peerIdx] = -1;
    }
    strcEC->cursorIndex = 0;
    strcEC->peerStatus = 0;
    strcEC->linkPhase = 0;
    strcEC->displayIndex = 0;
    strcEC->readyFlag = 1;
    strcEC->waitFrames = 0;
    strcEC->language = ACTIVE_SAVE_PTR->language;
    strcEC->entryMode = mode;
    if (mode != 0xFF) {
        LinkInit_ResetMultiSio();
        MpLobby_Open();
    } else {
        MpLobby_FillNamePacket();
    }

    DmaFill32(3, 0, BG_CHAR_ADDR_FROM_BGCNT(2), 0x40);

    gBgFillTiles[2] = 0;
    gBgFillRects[2][0] = 0;
    gBgFillRects[2][1] = 0;
    gBgFillRects[2][2] = 0xFF;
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
    LinkLobby_DrawStatusText(strcEC, 3);
    m4aMPlayAllStop();
    m4aSongNumStart(BGM_VS_MUSIC_1);
}

void LinkLobby_TaskConnectFadeIn(void)
{
    CharSelectLinkData *strcEC = TASK_PAYLOAD(gRunningTask);
    ScreenFadeState *fade = &strcEC->screenFader;

    LinkLobby_DrawBackdrop(strcEC, 0);

    if (strcEC->waitFrames == 0) {
        fade->windowId = 0;
        fade->flags = 2;
        fade->level = 0;
        fade->speed = 0x200;
        fade->blendCtrlValue = 0xFF;
        fade->blendAlphaValue = 0;
        strcEC->waitFrames = 1;
    }

    if (ScreenFade_Advance(fade) == FADE_STATE_DONE) {
        gRunningTask->entryFn = LinkLobby_TaskWaitForPeers;
    }
}

void LinkLobby_TaskWaitForPeers(void)
{
    CharSelectLinkData *strcEC = TASK_PAYLOAD(gRunningTask);
    s16 connectedMask;
    u16 connectedCount;
    u8 playerIndex;
    void (*unusedCallback)(CharSelectLinkData *);
    ScreenFadeState *fade = &strcEC->screenFader;
    s16 i;

    playerIndex = gStageData.playerIndex;
    connectedCount = 0;
    if (gStageData.playerIndex == 0) {
        connectedMask = MpLobby_PollHostNames();
    } else {
        connectedMask = MpLobby_PollClientNames();
    }
    if (connectedMask < 0) {
        LinkError_Show();
        return;
    }

    for (i = 0; i < 4; i++) {
        if (BIT_EXTRACT(connectedMask, i)) {
            connectedCount += 1;
        }
    }

    LinkLobby_DrawPlayerCount(strcEC, (s8)(connectedCount - 1));
    if (ScreenFade_Advance(fade) == 0) {
        return;
    }
    if (playerIndex == 0) {
        if ((connectedMask == 3 && connectedCount == 2) || (connectedMask == 7 && connectedCount == 3) || (connectedMask == 15 && connectedCount == 4)) {
            connectedCount = 0;
            for (i = 0; i < 4; i++) {
                if (!BIT_EXTRACT(connectedMask, i) && (((vu16 *)&REG_SIODATA32)[i] == 0)) {
                    connectedCount = 1;
                    // NOTE: Just a small performance bug, but a bug none-the-less
                    break;
                }
            }

            if (connectedCount == 0) {
                LinkLobby_DrawPressStart(strcEC);

                if (START_BUTTON & gKeysDown) {
                    MpLobby_PollHostNamesAck();
                    m4aSongNumStart(BGM_VS_SUCCESS);

                    fade->windowId = 0;
                    fade->flags = 1;
                    fade->level = 0;
                    fade->speed = 0x200;
                    fade->blendCtrlValue = 0xFF;
                    fade->blendAlphaValue = 0;
                    ScreenFade_ApplyRegisters(fade);

                    LinkLobby_DrawStatusText(strcEC, 4U);
                    LinkLobby_DrawBackdrop(strcEC, 2);
                    strcEC->waitFrames = 0;
                    gRunningTask->entryFn = LinkLobby_TaskLinkEstablishedWait;
                    return;
                }
            }
        }
    } else if (connectedMask & 0x10) {
        MpLobby_PollClientNamesAck();
        fade->windowId = 0;
        fade->flags = 1;
        fade->level = 0;
        fade->speed = 0x200;
        fade->blendCtrlValue = 0xFF;
        fade->blendAlphaValue = 0;
        ScreenFade_ApplyRegisters(fade);
        m4aSongNumStart(BGM_VS_SUCCESS);
        LinkLobby_DrawStatusText(strcEC, 4U);
        LinkLobby_DrawBackdrop(strcEC, 2);
        strcEC->waitFrames = 0;
        gRunningTask->entryFn = LinkLobby_TaskLinkEstablishedWait;
        return;
    }

    if ((B_BUTTON & gKeysDown) && (strcEC->entryMode != 0xFF)) {
        m4aSongNumStart(SFX_ABORT);
        MpLobby_ResetLink();
        fade->windowId = 0;
        fade->flags = 1;
        fade->level = 0;
        fade->speed = 0x200;
        fade->blendCtrlValue = 0xFF;
        fade->blendAlphaValue = 0;
        ScreenFade_ApplyRegisters(fade);
        strcEC->linkPhase = 0x26;
        gRunningTask->entryFn = LinkLobby_TaskAbortToChaoMenu;
    }
}

void LinkLobby_TaskLinkEstablishedWait(void)
{
    CharSelectLinkData *strcEC = TASK_PAYLOAD(gRunningTask);
    ScreenFadeState *fade = &strcEC->screenFader;
    s16 linkStatus;
    u16 rawStatus;
    u8 localIndex;

    localIndex = gStageData.playerIndex;
    if (localIndex == 0) {
        rawStatus = MpLobby_PollHostNamesAck();
    } else {
        rawStatus = MpLobby_PollClientNamesAck();
    }
    linkStatus = (s16)rawStatus;
    if ((s32)linkStatus < 0) {
        LinkError_Show();
        return;
    }
    if ((s32)(s16)strcEC->waitFrames <= 0x77) {
        strcEC->waitFrames += 1;
        return;
    }
    if (((ScreenFade_Advance(fade) << 0x18) != 0) && (0x10 & linkStatus)) {
        if (localIndex == 0) {
            MpLobby_BeginSlotSelect();
        } else {
            MpLobby_BeginTeamSelect();
        }
        fade->windowId = 0;
        fade->flags = 2;
        fade->level = 0;
        fade->speed = 0x200;
        fade->blendCtrlValue = 0xFF;
        fade->blendAlphaValue = 0;

        ScreenFade_ApplyRegisters(fade);
        DmaFill32(3, 0, BG_CHAR_ADDR_FROM_BGCNT(2), 0x40);

        gBgFillTiles[2] = 0;
        gBgFillRects[2][0] = 0;
        gBgFillRects[2][1] = 0;
        gBgFillRects[2][2] = 0xFF;
        gBgFillRects[2][3] = 0x40;
        gRunningTask->entryFn = LinkLobby_TaskStartCharacterSelect;
    }
}

void LinkLobby_DrawStatusText(CharSelectLinkData *strcEC, u8 statusIndex)
{
    gBgControlRegs[1] = BGCNT_SCREENBASE(6) | BGCNT_CHARBASE(0) | BGCNT_PRIORITY(2);
    gDisplayControl |= 0x200;
    gBgScrollShadow[1][0] = 0;
    gBgScrollShadow[1][1] = 0;
    {
        BgLayerState *bg = &strcEC->bgStatus;
        bg->tileGfx.dstAddr = BG_CHAR_ADDR(0);
        bg->tileGfx.animId = 0;
        bg->vramMap = BG_SCREEN_ADDR(6);
        bg->reserved18 = 0;
        bg->reserved1A = 0;
        bg->mapAssetId = kConnectionStatusTilemapIds[statusIndex + (strcEC->language * 4)];
        bg->srcTileX = 0;
        bg->srcTileY = 0;
        bg->destTileX = 0;
        bg->destTileY = 0;
        bg->viewTilesX = 0x20;
        bg->viewTilesY = 0x20;
        bg->paletteOffset = 0;
        bg->flags = 1;
        BgLayer_RenderTilemap(bg);
    }
}

void LinkLobby_DrawBackdrop(CharSelectLinkData *lobby, u8 backdropIndex)
{

    gBgControlRegs[0] = BGCNT_SCREENBASE(14) | BGCNT_CHARBASE(1) | BGCNT_PRIORITY(3) | BGCNT_TXT256x256;
    gDisplayControl |= DISPCNT_BG0_ON;
    gBgScrollShadow[0][0] = 0;
    gBgScrollShadow[0][1] = 0;
    {
        BgLayerState *bg = &lobby->bgBackdrop;
        bg->tileGfx.dstAddr = BG_CHAR_ADDR(1);
        bg->tileGfx.animId = 0;
        bg->vramMap = BG_SCREEN_ADDR(14);
        bg->reserved18 = 0;
        bg->reserved1A = 0;
        bg->mapAssetId = kConnectionStatusTilemapIds[backdropIndex];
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

void LinkLobby_DrawPlayerCount(CharSelectLinkData *lobby, s8 linkedPeerCount)
{
    SpriteInstance *s;
    void *unusedPtr;

    if (linkedPeerCount > 0) {
        s = &lobby->sprPressStart;
        s->animId = kLinkLobbyPlayerCountSprites[linkedPeerCount - 1].animId;
        s->variant = kLinkLobbyPlayerCountSprites[linkedPeerCount - 1].variant;
        s->lastVariantId = -1;
        s->x = 113;
        s->y = 103;
        s->oamOrderBits = 0;
        s->scriptPos = 0;
        s->qFrameTimer = 0;
        s->playbackRate = 0x10;
        s->frameFlags = 0;
        s->hitboxSlots[0].index = -1;
        SpriteAnim_Step(s);
        SpriteDraw_Emit(s);
    }
}

void LinkLobby_DrawPressStart(CharSelectLinkData *lobby)
{
    SpriteInstance *s = &lobby->sprStatus;
    s->animId = kConnectionStatusPressStartTileLoads[lobby->language].animId;
    s->variant = kConnectionStatusPressStartTileLoads[lobby->language].variant;
    s->lastVariantId = -1;
    s->x = 120;
    s->y = 0x8C;
    s->oamOrderBits = 0;
    s->scriptPos = 0;
    s->qFrameTimer = 0;
    s->playbackRate = 0x10;
    s->frameFlags = 0;
    s->hitboxSlots[0].index = -1;
    SpriteAnim_Step(s);
    SpriteDraw_Emit(s);
}

void LinkLobby_TaskStartCharacterSelect(void)
{
    CharSelectLinkData *strcEC = TASK_PAYLOAD(gRunningTask);
    u8 *unusedPtrA;
    u8 *unusedPtrB;
    u8 unusedByte;
    u16 localPlayerIndex;
    u8 recvIdx;
    u8 slotIdx;
    u8 recvSlotIdx;
    union LinkPacketBlock *recvPacket;
    void (*unusedCallback)(CharSelectLinkData *);
    union LinkPacketBlock *send = &gLinkSioOutbox;

    localPlayerIndex = gStageData.playerIndex;
    CharSelectMp_Create(strcEC);
    send->handshake.packetId = 0;
    send->handshake.connectedMask = 0;
    send->handshake.slotIndex = 0;
    send->bytes[4] = 0;
    send->bytes[5] = 0;
    send->position.worldY = 0;
    send->moveState.moveState = 0;
    send->handshake.payloadWords[2] = 0;
    send->handshake.reserved0E = 0;
    for (slotIdx = 0; slotIdx < 4; slotIdx++) {
        send->menuChoice.slotCharacters[slotIdx] = -1;
    }

    for (recvIdx = 0; recvIdx < 4; recvIdx++) {
        recvPacket = &gLinkSioInbox[recvIdx];
        recvPacket->handshake.packetId = 0;
        recvPacket->handshake.connectedMask = 0;
        recvPacket->handshake.slotIndex = 0;
        recvPacket->bytes[4] = 0;
        recvPacket->bytes[5] = 0;
        recvPacket->position.worldY = 0;
        recvPacket->moveState.moveState = 0;
        recvPacket->handshake.payloadWords[2] = 0;
        recvPacket->handshake.reserved0E = 0;
        for (slotIdx = 0; slotIdx < 4; slotIdx++) {
            recvPacket->menuChoice.slotCharacters[slotIdx] = -1;
        }
    }

    if ((s32)(s16)localPlayerIndex <= 1) {
        gRunningTask->entryFn = LinkLobby_TaskSelectFirstCharacter;
    } else {
        gRunningTask->entryFn = LinkLobby_TaskSyncFirstPicks;
    }
}

void LinkLobby_TaskSelectFirstCharacter(void)
{
    CharSelectLinkData *strcEC = TASK_PAYLOAD(gRunningTask);
    ScreenFadeState *fade = &strcEC->screenFader;
    s16 i;
    s16 linkResult;
    union LinkPacketBlock *recvPacket;
    s16 playerIndex = gStageData.playerIndex;
    if (playerIndex == 0) {
        linkResult = MpLobby_SendSlotRequest(SioDebug_CharAtOrder(strcEC->cursorIndex));
    } else {
        linkResult = MpLobby_ClientTrackHostSlots(SioDebug_CharAtOrder(strcEC->cursorIndex));
    }
    if (linkResult < 0) {
        LinkError_Show();
        return;
    }

    for (i = 0; i < MULTI_SIO_PLAYERS_MAX; i++) {
        recvPacket = &gLinkSioInbox[i];
        strcEC->peerCharacters[i] = recvPacket->bytes[4];
        gMpLinkSyncSession.slotCharacters[i] = recvPacket->menuChoice.slotCharacters[i];
    }

    if ((ScreenFade_Advance(fade) != 0) && (strcEC->readyFlag != 0)) {
        if (A_BUTTON & gKeysDown) {
            for (i = 0; i < MULTI_SIO_PLAYERS_MAX; i++) {
                if (gMpLinkSyncSession.slotCharacters[i] == SioDebug_CharAtOrder(strcEC->cursorIndex)) {
                    return;
                }
            }
            if (i >= MULTI_SIO_PLAYERS_MAX) {
                if (playerIndex == 0) {
                    gMpLinkSyncSession.slotCharacters[playerIndex] = SioDebug_CharAtOrder(strcEC->cursorIndex);
                    strcEC->linkPhase = 0xC;
                    gRunningTask->entryFn = LinkLobby_TaskSyncFirstPicks;
                } else {
                    gMpLinkSyncSession.slotCharacters[playerIndex] = SioDebug_CharAtOrder(strcEC->cursorIndex);
                    strcEC->linkPhase = 0xC;
                    gRunningTask->entryFn = LinkLobby_TaskAwaitFirstPickReply;
                }
                return;
            }
        } else if (DPAD_LEFT & gKeysDown) {
            m4aSongNumStart(SFX_CHARSELECT_SLIDE);
            if (strcEC->cursorIndex > 0) {
                strcEC->cursorIndex -= 1;
            } else {
                strcEC->cursorIndex = 4;
            }
        } else if (DPAD_RIGHT & gKeysDown) {
            m4aSongNumStart(SFX_CHARSELECT_SLIDE);
            if (strcEC->cursorIndex < 4) {
                strcEC->cursorIndex += 1;
            } else {
                strcEC->cursorIndex = 0;
            }
        }
        strcEC->displayIndex = (u8)strcEC->cursorIndex;
    }
}

void LinkLobby_TaskAwaitFirstPickReply(void)
{
    CharSelectLinkData *strcEC = TASK_PAYLOAD(gRunningTask);
    s32 confirmResult;
    s16 unusedHalfA;
    s16 peerIdx;
    u16 unusedHalfB;
    s16 localIndex = gStageData.playerIndex;
    confirmResult = MpLobby_ClientConfirmSlot(SioDebug_CharAtOrder(strcEC->cursorIndex));
    if (confirmResult < 0) {
        LinkError_Show();
        return;
    }
    if (confirmResult == 1) {
        gMpLinkSyncSession.slotCharacters[localIndex] = SioDebug_CharAtOrder(strcEC->cursorIndex);
        gRunningTask->entryFn = LinkLobby_TaskSyncFirstPicks;
    } else if (confirmResult == 2) {
        strcEC->linkPhase = 2;
        gMpLinkSyncSession.slotCharacters[localIndex] = 0xFF;
        gRunningTask->entryFn = LinkLobby_TaskSelectFirstCharacter;
    }
    for (peerIdx = 0; peerIdx < 4; peerIdx++) {
        union LinkPacketBlock *recv = gLinkSioInbox;
        u8 *src = &recv[peerIdx].bytes[4];
        strcEC->peerCharacters[peerIdx] = *src;
    }
}

// (77.57%) https://decomp.me/scratch/jdWlT
void LinkLobby_TaskSyncFirstPicks(void)
{
    CharSelectLinkData *strcEC = TASK_PAYLOAD(gRunningTask);
    ScreenFadeState *fade = &strcEC->screenFader;
    s16 i;
    s16 linkResult;
    const u16 *voice;
    s16 playerIndex = gStageData.playerIndex;

    if (playerIndex == 0) {
        linkResult = MpLobby_HostSelectCharacter(SioDebug_CharAtOrder(strcEC->cursorIndex));
    } else {
        linkResult = MpLobby_PollSlotSelection(SioDebug_CharAtOrder(strcEC->cursorIndex));
    }
    for (i = 0; i < 4; i++) {
        union LinkPacketBlock *recv = gLinkSioInbox;
        u8 *src = &recv[i].bytes[4];
        u8 *dst = (u8 *)strcEC->peerCharacters;
        dst[i] = *src;
    }

    if (linkResult < 0) {
        LinkError_Show();
        return;
    }
    if (linkResult == 2) {
        strcEC->waitFrames = 0x3C;
        if (playerIndex == 0) {
            u8 index = gMpLinkSyncSession.slotCharacters[0];
            SioDebug_PlaySelectVoice(index);
            gRunningTask->entryFn = LinkLobby_TaskAwaitPickedCharacters;
            return;
        }
        if (playerIndex == 1) {
            if (gMpLinkSyncSession.slotCharacters[1] == gLinkSioInbox[0].menuChoice.cursorCharacter) {
                strcEC->linkPhase = 2;
                gMpLinkSyncSession.slotCharacters[1] = 0xFF;
                gRunningTask->entryFn = LinkLobby_TaskSelectFirstCharacter;
                return;
            }
            gMpLinkSyncSession.slotCharacters[1] = (u8)SioDebug_CharAtOrder(strcEC->cursorIndex);
            gMpLinkSyncSession.slotCharacters[0] = strcEC->peerCharacters[0];
            SioDebug_PlaySelectVoice(gMpLinkSyncSession.slotCharacters[1]);
        } else {
            for (i = 0; i < 4; i++) {
                gMpLinkSyncSession.slotCharacters[i] = strcEC->peerCharacters[i];
            }
            SioDebug_PlaySelectVoice(gMpLinkSyncSession.slotCharacters[playerIndex - 2]);
        }
        (void)voice;
        strcEC->linkPhase = 0xC;
        gRunningTask->entryFn = LinkLobby_TaskAssignFirstPair;
    } else {
        if (playerIndex == 2) {
            strcEC->displayIndex = SioDebug_SelectOrder(gLinkSioInbox[0].menuChoice.cursorCharacter);
        } else if (playerIndex == 3) {
            strcEC->displayIndex = SioDebug_SelectOrder(gLinkSioInbox[1].menuChoice.cursorCharacter);
        }
        if (playerIndex > 1) {
            ScreenFade_Advance(fade);
        }
    }
}

void LinkLobby_TaskRetryFirstPick(void)
{
    CharSelectLinkData *strcEC = TASK_PAYLOAD(gRunningTask);
    s16 unusedResult;
    s16 unusedHalfA;
    s16 peerIdx;
    u16 unusedHalfB;
    s16 linkResult;
    s16 playerIndex = gStageData.playerIndex;

    if (playerIndex == 0) {
        linkResult = MpLobby_SendSlotRelease(SioDebug_CharAtOrder(strcEC->cursorIndex));
    } else {
        linkResult = MpLobby_ClientPollSlotResult(SioDebug_CharAtOrder(strcEC->cursorIndex));
    }

    if (linkResult < 0) {
        LinkError_Show();
        return;
    }
    if (linkResult == 1) {
        strcEC->linkPhase = 2;
        gMpLinkSyncSession.slotCharacters[playerIndex] = 0xFF;
        gRunningTask->entryFn = LinkLobby_TaskSelectFirstCharacter;
    } else if (linkResult == 2) {
        gRunningTask->entryFn = LinkLobby_TaskSyncFirstPicks;
    }

    for (peerIdx = 0; peerIdx < 4; peerIdx++) {
        union LinkPacketBlock *recv = gLinkSioInbox;
        u8 *src = &recv[peerIdx].bytes[4];
        u8 *dst = (u8 *)strcEC->peerCharacters;
        dst[peerIdx] = *src;
    }
}

void LinkLobby_TaskAwaitPickedCharacters(void)
{
    CharSelectLinkData *strcEC = TASK_PAYLOAD(gRunningTask);
    s16 i;
    s16 linkResult;

    linkResult = MpLobby_PollReadyEcho();
    for (i = 0; i < 4; i++) {
        strcEC->peerCharacters[i] = gLinkLobbyPeerCharacters[i];
    }

    if (linkResult < 0) {
        LinkError_Show();
        return;
    }
    if (linkResult == 1) {
        strcEC->waitFrames = 0;
        gRunningTask->entryFn = LinkLobby_TaskAssignFirstPair;
    }
}

void LinkLobby_TaskAssignFirstPair(void)
{
    CharSelectLinkData *strcEC = TASK_PAYLOAD(gRunningTask);
    PlayerActor *p;
    s16 unusedHalf;
    s16 charIdx;
    s32 unusedWord;
    s16 linkResult;
    s16 slotIdx;
    s16 playerIndex = gStageData.playerIndex;
    if (playerIndex == 0) {
        linkResult = MpLobby_SendTeamSelect(SioDebug_CharAtOrder(strcEC->cursorIndex));
    } else {
        linkResult = MpLobby_ClientPollTeamSlots(SioDebug_CharAtOrder(strcEC->cursorIndex));
    }
    if (linkResult < 0) {
        LinkError_Show();
        return;
    }

    if (++strcEC->waitFrames > 0x3B) {
        if (playerIndex < 2) {
            gPlayers[playerIndex].identityBits.character = SioDebug_CharAtOrder(strcEC->cursorIndex);
            ;
        } else {
            gPlayers[playerIndex % 2u].identityBits.character = SioDebug_CharAtOrder(strcEC->cursorIndex);
            ;
        }

        for (charIdx = 0; charIdx < 5; charIdx++) {
            for (slotIdx = 0; slotIdx < 2; slotIdx++) {
                if (gMpLinkSyncSession.slotCharacters[slotIdx] == SioDebug_CharAtOrder(charIdx)) {
                    break;
                }
            }
            if (slotIdx == 2) {
                strcEC->cursorIndex = charIdx;
                break;
            }
        }
        gMpLinkSyncSession.slotCharacters[2] = strcEC->cursorIndex;
        strcEC->displayIndex = strcEC->cursorIndex;
        gRunningTask->entryFn = LinkLobby_TaskVerifySecondPair;
    }
}

// (78.77%) https://decomp.me/scratch/OqzVF
void LinkLobby_TaskVerifySecondPair(void)
{
    CharSelectLinkData *strcEC = TASK_PAYLOAD(gRunningTask);
    s16 i;
    s32 tableIdx;
    s32 needsSecondPick;
    s16 linkResult;
    u8 recvChar;
    u8 slot;
    s8 resultStatus;
    s8 targetChar;
    s16 playerIndex = gStageData.playerIndex;
    u8 count = 0;
    MpLinkSession *s;

    if (playerIndex == 0) {
        linkResult = MpLobby_SendTeamSelect(SioDebug_CharAtOrder(strcEC->cursorIndex));
    } else {
        linkResult = MpLobby_ClientPollTeamSlots(SioDebug_CharAtOrder(strcEC->cursorIndex));
    }
    if (linkResult < 0) {
        LinkError_Show();
        return;
    }

    if ((playerIndex << 0x10) == 0) {
        targetChar = SioDebug_CharAtOrder(strcEC->cursorIndex);
    } else {
        targetChar = gLinkSioInbox->bytes[4];
    }
    s = &gMpLinkSyncSession;
    switch (s->connectedMask) { /* irregular */
        case 3:
            tableIdx = 0;
            break;
        case 7:
            tableIdx = 1;
            break;
        case 15:
            tableIdx = 2;
            break;
        default:
            LinkError_Show();
            return;
    }

    for (i = 0; i < 4; i++) {
        slot = kLinkLobbyPeerSlotOrder[tableIdx][i];
        if (slot == playerIndex) {
            count += 1;
        } else {
            union LinkPacketBlock *recv = &gLinkSioInbox[slot];
            recvChar = recv->bytes[4];
            if ((recvChar == targetChar) && (recvChar != gLinkLobbyPeerCharacters[0]) && (recvChar != s->slotCharacters[1])) {
                count += 1;
            }
        }
    }

    if (count == 4) {
        if (strcEC->linkPhase < 0xD) {
            strcEC->linkPhase = 0xD;
        }
        if ((u32)strcEC->linkPhase > 0xDU) {
            if ((playerIndex == 0) || (playerIndex == 2)) {
                if ((count & s->connectedMask) && (playerIndex == 0)) {
                    needsSecondPick = 0;
                    resultStatus = -1;
                } else {
                    needsSecondPick = 1;
                    resultStatus = 2;
                }
            } else if ((8 & s->connectedMask) && (playerIndex == 1)) {
                needsSecondPick = 0;
                resultStatus = -1;
            } else {
                needsSecondPick = 1;
                resultStatus = 3;
            }
            strcEC->peerStatus = resultStatus;
            s->slotCharacters[2] = strcEC->peerCharacters[2];
            s->slotCharacters[3] = strcEC->peerCharacters[3];
            if (needsSecondPick != 0) {
                strcEC->displayIndex = 0xFF;
                gRunningTask->entryFn = LinkLobby_TaskSelectSecondCharacter;
            } else {
                gRunningTask->entryFn = LinkLobby_TaskSyncSecondPicks;
            }
        }
    }
}

void LinkLobby_TaskSelectSecondCharacter(void)
{
    CharSelectLinkData *strcEC = TASK_PAYLOAD(gRunningTask);
    s16 i;
    s16 linkResult;
    s16 found;
    s16 playerIndex = gStageData.playerIndex;
    s32 connectedMask = gMpLinkSyncSession.connectedMask;
    union LinkPacketBlock *recv;

    if (playerIndex == 0) {
        linkResult = MpLobby_SendTeamSelect(SioDebug_CharAtOrder(strcEC->cursorIndex));
    } else {
        linkResult = MpLobby_ClientPollTeamSlots(SioDebug_CharAtOrder(strcEC->cursorIndex));
    }
    if (linkResult < 0) {
        LinkError_Show();
        return;
    }
    for (i = 0; i < 2; i++) {
        if ((4 << i) & connectedMask) {
            recv = &gLinkSioInbox[i + 2];
        } else {
            recv = &gLinkSioInbox[i + 0];
        }
        strcEC->peerCharacters[i + 2] = recv->menuChoice.cursorCharacter;
    }
    if (strcEC->peerStatus == -1) {
        return;
    }
    if (strcEC->readyFlag == 0) {
        return;
    }
    if (A_BUTTON & gKeysDown) {
        for (i = 0; i < 4; i++) {
            if (gMpLinkSyncSession.slotCharacters[i] == SioDebug_CharAtOrder(strcEC->cursorIndex)) {
                return;
            }
        }

        if ((u16)playerIndex <= 1U) {
            playerIndex += 2;
        }
        gMpLinkSyncSession.slotCharacters[playerIndex] = SioDebug_CharAtOrder(strcEC->cursorIndex);
        if (!(1 & playerIndex)) {
            strcEC->linkPhase = 0x15;
            gRunningTask->entryFn = LinkLobby_TaskSyncSecondPicks;
        } else {
            strcEC->linkPhase = 0x15;
            gRunningTask->entryFn = LinkLobby_TaskAwaitSecondPickReply;
        }
        if ((playerIndex <= 1) && !(gMpLinkSyncSession.connectedMask & (4 << playerIndex))) {
            playerIndex += 2;
        }
        gMpLinkSyncSession.slotCharacters[playerIndex] = SioDebug_CharAtOrder(strcEC->cursorIndex);
        return;
    } else if (DPAD_LEFT & gKeysDown) {
        m4aSongNumStart(SFX_CHARSELECT_SLIDE);
        do {
            found = 0;
            if (strcEC->cursorIndex > 0) {
                strcEC->cursorIndex = (u8)strcEC->cursorIndex - 1;
            } else {
                strcEC->cursorIndex = 4;
            }
            for (i = 0; i < 2; i++) {
                if (gLinkLobbyPeerCharacters[i] == SioDebug_CharAtOrder(strcEC->cursorIndex)) {
                    found = 1;
                    break;
                }
            }
        } while (found != 0);
    } else if (DPAD_RIGHT & gKeysDown) {
        m4aSongNumStart(SFX_CHARSELECT_SLIDE);
        do {
            found = 0;
            if (strcEC->cursorIndex < 4) {
                strcEC->cursorIndex = (u8)strcEC->cursorIndex + 1;
            } else {
                strcEC->cursorIndex = 0;
            }
            for (i = 0; i < 2; i++) {
                if (gLinkLobbyPeerCharacters[i] == SioDebug_CharAtOrder(strcEC->cursorIndex)) {
                    found = 1;
                    break;
                }
            }
        } while (found != 0);
    }
    strcEC->displayIndex = (u8)strcEC->cursorIndex;
}

void LinkLobby_TaskAwaitSecondPickReply(void)
{
    CharSelectLinkData *strcEC = TASK_PAYLOAD(gRunningTask);
    s16 i;
    s16 linkResult;
    union LinkPacketBlock *unusedRecv;
    void (*unusedCallback)(CharSelectLinkData *);
    union LinkPacketBlock *recv;
    s16 connectedMask = gMpLinkSyncSession.connectedMask;
    s16 playerIdx = gStageData.playerIndex;

    linkResult = MpLobby_ClientConfirmTeamSlot(SioDebug_CharAtOrder(strcEC->cursorIndex));
    for (i = 0; i < 2; i++) {
        if ((4 << i) & connectedMask) {
            recv = &gLinkSioInbox[i + 2];
        } else {
            recv = &gLinkSioInbox[i + 0];
        }
        strcEC->peerCharacters[i + 2] = (u8)recv->menuChoice.cursorCharacter;
        if (gMpLinkSyncSession.slotCharacters[i + 2] == 0xFF) {
            if (recv->menuChoice.cursorCharacter == recv->menuChoice.slotCharacters[i + 2]) {
                gMpLinkSyncSession.slotCharacters[i + 2] = recv->menuChoice.cursorCharacter;
            } else {
                gMpLinkSyncSession.slotCharacters[i + 2] = recv->menuChoice.slotCharacters[i + 2];
            }
        }
    }

    if (linkResult < 0) {
        LinkError_Show();
    } else {
        if (linkResult == 1) {
            if (playerIdx == 0 || playerIdx == 1) {
                playerIdx += 2;
            }
            if (playerIdx == 3) {
                if ((gMpLinkSyncSession.slotCharacters[2] != 0xFF) && (gMpLinkSyncSession.slotCharacters[2] == gMpLinkSyncSession.slotCharacters[3])) {
                    strcEC->linkPhase = 0x13;
                    gMpLinkSyncSession.slotCharacters[3] = 0xFF;
                    gRunningTask->entryFn = LinkLobby_TaskSelectSecondCharacter;
                } else {
                    gRunningTask->entryFn = LinkLobby_TaskSyncSecondPicks;
                }
            } else {
                gRunningTask->entryFn = LinkLobby_TaskSyncSecondPicks;
            }
            return;
        } else if (linkResult == 2) {
            gRunningTask->entryFn = LinkLobby_TaskSelectSecondCharacter;
        }
    }
}

void LinkLobby_TaskSyncSecondPicks(void)
{
    CharSelectLinkData *strcEC = TASK_PAYLOAD(gRunningTask);
    s16 linkResult;
    s16 i;
    s16 j;
    u16 effectiveSlot;
    s16 playerIndex = gStageData.playerIndex;
    u8 connectedMask = gMpLinkSyncSession.connectedMask;
    union LinkPacketBlock *recv;

    if (playerIndex == 0) {
        linkResult = MpLobby_PollTeamPartner(SioDebug_CharAtOrder(strcEC->cursorIndex));
    } else {
        linkResult = MpLobby_PollTeamConfirm(SioDebug_CharAtOrder(strcEC->cursorIndex));
    }
    if (linkResult < 0) {
        LinkError_Show();
        return;
    }
    if (linkResult == 1) {
        for (i = 0; i < 4; i++) {
            gMpLinkSyncSession.slotCharacters[i] = strcEC->peerCharacters[i];
        }
        if ((playerIndex < 2) && !(connectedMask & (4 << playerIndex))) {
            effectiveSlot = playerIndex + 2;
        } else {
            effectiveSlot = (u16)playerIndex;
        }
        if (((s16)effectiveSlot == 2) || (playerIndex == 2)) {
            if ((gMpLinkSyncSession.slotCharacters[3] != 0xFF) && (gMpLinkSyncSession.slotCharacters[2] == gMpLinkSyncSession.slotCharacters[3])) {
                strcEC->linkPhase = 0x13;
                gMpLinkSyncSession.slotCharacters[2] = 0xFF;
                gRunningTask->entryFn = LinkLobby_TaskSelectSecondCharacter;
                return;
            }

            for (i = 0; i < 4; i++) {
                if (gLinkLobbyPeerCharacters[i] > 4U) {
                    return;
                }
            }
            if ((strcEC->peerStatus == -1) && ((u16)playerIndex <= 1U)) {
                u8 c;
                for (j = 0; j < 4; j++) {
                    gLinkLobbyPeerCharacters[j] = strcEC->peerCharacters[j];
                }

                c = gMpLinkSyncSession.slotCharacters[playerIndex + 2];
                if ((s16)effectiveSlot != 2) {
                    SioDebug_PlaySelectVoice(c);
                }
            } else {
                u8 c = gMpLinkSyncSession.slotCharacters[(s16)effectiveSlot];
                SioDebug_PlaySelectVoice(c);
            }
            gRunningTask->entryFn = LinkLobby_TaskAwaitSecondPickAck;
        } else {
            for (i = 0; i < 4; i++) {
                if (gLinkLobbyPeerCharacters[i] > 4U) {
                    return;
                }
            }
            if (playerIndex == 3) {
                u8 c = gMpLinkSyncSession.slotCharacters[(s16)effectiveSlot];
                SioDebug_PlaySelectVoice(c);
            }
            strcEC->waitFrames = 0;
            gRunningTask->entryFn = LinkLobby_TaskCommitCharacters;
        }
    } else {
        for (i = 0; i < 2; i++) {
            if ((4 << i) & connectedMask) {
                recv = &gLinkSioInbox[i + 2];
            } else {
                recv = &gLinkSioInbox[i + 0];
            }
            strcEC->peerCharacters[i + 2] = recv->menuChoice.cursorCharacter;
        }

        if (playerIndex == 0) {
            strcEC->displayIndex = SioDebug_SelectOrder(strcEC->peerCharacters[2]);
        } else if (playerIndex == 1) {
            strcEC->displayIndex = SioDebug_SelectOrder(strcEC->peerCharacters[3]);
        }
    }
}

// Unused?
void LinkLobby_TaskRetrySecondPick(void)
{
    CharSelectLinkData *strcEC = TASK_PAYLOAD(gRunningTask);
    s16 unusedResultA;
    s16 unusedResultB;
    s16 unusedHalf;
    s16 peerIdx;
    u16 unusedHalfB;
    s16 linkResult;
    s16 playerIdx = gStageData.playerIndex;
    s16 connectedMask = gMpLinkSyncSession.connectedMask;
    if (playerIdx == 0) {
        linkResult = MpLobby_SendTeamRelease(SioDebug_CharAtOrder(strcEC->cursorIndex));
    } else {
        linkResult = MpLobby_ClientPollTeamResult(SioDebug_CharAtOrder(strcEC->cursorIndex));
    }
    if (linkResult < 0) {
        LinkError_Show();
        return;
    }
    if (linkResult == 1) {
        strcEC->linkPhase = 0x13;
        if ((u32)(u16)playerIdx <= 1U) {
            playerIdx += 2;
        }
        gMpLinkSyncSession.slotCharacters[playerIdx] = 0xFF;
        gRunningTask->entryFn = LinkLobby_TaskSelectSecondCharacter;
    } else if (linkResult == 2) {
        gRunningTask->entryFn = LinkLobby_TaskSyncSecondPicks;
    }

    for (peerIdx = 0; peerIdx < 2; peerIdx++) {
        union LinkPacketBlock *recv;
        if ((4 << peerIdx) & connectedMask) {
            recv = &gLinkSioInbox[peerIdx + 2];
        } else {
            recv = &gLinkSioInbox[peerIdx + 0];
        }
        strcEC->peerCharacters[peerIdx + 2] = recv->menuChoice.cursorCharacter;
    }
}

void LinkLobby_TaskCommitCharacters(void)
{
    CharSelectLinkData *strcEC = TASK_PAYLOAD(gRunningTask);
    s16 playerIndex = gStageData.playerIndex;
    PlayerActor *p;
    s16 unusedResult;
    s16 linkResult;
    u8 slot;

    for (slot = 0; slot < 4; slot++) {
        PlayerActor *players = gPlayers;
        u8 *src = gLinkLobbyPeerCharacters;
        players[slot].identityBits.character = src[slot];
    }

    if (playerIndex == 0) {
        linkResult = MpLobby_SendCharLock();
    } else {
        linkResult = MpLobby_ClientPollCharLock();
    }
    if ((s32)linkResult < 0) {
        LinkError_Show();
        return;
    }
    if ((linkResult == 1) || (playerIndex == 0)) {
        strcEC->linkPhase = 0x14;
        gRunningTask->entryFn = LinkLobby_TaskWaitForTeardown;
    }
}

void LinkLobby_TaskStageSelectCountdown(void)
{
    CharSelectLinkData *strcEC = TASK_PAYLOAD(gRunningTask);
    ScreenFadeState *fade = &strcEC->screenFader;
    s16 linkStatus;
    u16 unusedStatus;
    u16 rawStatus;
    u8 playerIndex = gStageData.playerIndex;
    if (playerIndex == 0) {
        rawStatus = MpLobby_SendCharLock();
    } else {
        rawStatus = MpLobby_ClientPollCharLock();
    }
    linkStatus = (s16)rawStatus;
    if ((s32)linkStatus < 0) {
        LinkError_Show();
        return;
    }
    LinkLobby_DoNothingTick();
    if ((ScreenFade_Advance(fade) << 0x18) != 0) {
        if (--strcEC->waitFrames <= 60) {
            if (playerIndex == 0) {
                if (A_BUTTON & gKeysDown) {
                    strcEC->waitFrames = 0;
                }
            } else if (linkStatus == 1) {
                strcEC->waitFrames = 0;
            }
            if ((s32)(s16)strcEC->waitFrames <= 0) {
                gRunningTask->entryFn = LinkLobby_TaskPrepareStageSelect;
            }
        }
    }
}

void LinkLobby_TaskPrepareStageSelect(void)
{
    CharSelectLinkData *strcEC = TASK_PAYLOAD(gRunningTask);
    s16 linkStatus;
    u16 rawStatus;

    if (gStageData.playerIndex == 0) {
        rawStatus = MpLobby_HostPollCharLockDone();
    } else {
        rawStatus = MpLobby_PollCharLockDoneAck();
    }
    linkStatus = (s16)rawStatus;
    if ((s32)linkStatus < 0) {
        LinkError_Show();
        return;
    }
    if (((ScreenFade_Advance(&strcEC->screenFader) << 0x18) != 0) && (linkStatus == 1)) {
        DmaFill32(3, 0, BG_CHAR_ADDR_FROM_BGCNT(2), 0x40);
        gBgFillTiles[2] = 0;
        gBgFillRects[2][0] = 0;
        gBgFillRects[2][1] = 0;
        gBgFillRects[2][2] = 0xFF;
        gBgFillRects[2][3] = 0x40;
        gRunningTask->entryFn = LinkLobby_TaskInitStageSelect;
    }
}

void LinkLobby_TaskInitStageSelect(void)
{
    CharSelectLinkData *strcEC = TASK_PAYLOAD(gRunningTask);
    u16 linkResult;
    u8 playerIndex = gStageData.playerIndex;

    strcEC->cursorIndex = 0;
    strcEC->reserved15 = 0;
    gDisplayControl = 0x1640;
    gBgFillTiles[0] = 0;
    gBgFillRects[0][0] = 0;
    gBgFillRects[0][1] = 0;
    gBgFillRects[0][2] = 0xFF;
    gBgFillRects[0][3] = 0x20;
    gBgFillTiles[1] = 0;
    gBgFillRects[1][0] = 0;
    gBgFillRects[1][1] = 0;
    gBgFillRects[1][2] = -1;
    gBgFillRects[1][3] = 0x20;
    gBgFillTiles[2] = 0;
    gBgFillRects[2][0] = 0;
    gBgFillRects[2][1] = 0;
    gBgFillRects[2][2] = -1;
    gBgFillRects[2][3] = 0x20;
    gBgFillTiles[3] = 0;
    gBgFillRects[3][0] = 0;
    gBgFillRects[3][1] = 0;
    gBgFillRects[3][2] = -1;
    gBgFillRects[3][3] = 0x20;
    if (playerIndex == 0) {
        linkResult = MpLobby_HostSendStageChoice(strcEC->reserved15);
    } else {
        linkResult = MpLobby_PollCharLockDoneAck();
    }
    if ((s32)(linkResult << 0x10) < 0) {
        LinkError_Show();
        return;
    }
    {
        ScreenFadeState *fade = &strcEC->screenFader;
        fade->windowId = 0;
        fade->flags = 2;
        fade->level = 0;
        fade->speed = 0x200;
        fade->blendCtrlValue = 0xFF;
        fade->blendAlphaValue = 0;
        ScreenFade_ApplyRegisters(fade);
    }
    gRunningTask->entryFn = LinkLobby_TaskStageSelect;
}

void LinkLobby_TaskStageSelect(void)
{
    u8 sp[0x15];
    CharSelectLinkData *strcEC = TASK_PAYLOAD(gRunningTask);
    ScreenFadeState *fade = &strcEC->screenFader;
    s16 unusedHalf;
    s16 linkResult;
    u8 playerIndex = gStageData.playerIndex;
    memcpy(sp, &kLinkLobbyStageList, sizeof(sp));
    strcEC->reserved15 = *(strcEC->cursorIndex + sp);
    if (playerIndex == 0) {
        linkResult = MpLobby_HostSendStageChoice(strcEC->reserved15);
    } else {
        linkResult = MpLobby_ClientPollStageChoice();
    }
    if (linkResult < 0) {
        LinkError_Show();
        return;
    }
    LinkLobby_DrawStageSelectText();
    if ((ScreenFade_Advance(fade) << 0x18) != 0) {
        if (linkResult == 1) {
            gRunningTask->entryFn = LinkLobby_TaskStageConfirmFadeOut;
            return;
        }
        if (playerIndex == 0) {
            if (A_BUTTON & gKeysDown) {
                gRunningTask->entryFn = LinkLobby_TaskConfirmStage;
                return;
            } else if (DPAD_RIGHT & gKeysDown) {
                if (strcEC->cursorIndex > 0x13) {
                    strcEC->cursorIndex = 0;
                } else {
                    strcEC->cursorIndex += 1;
                }
            } else if (DPAD_LEFT & gKeysDown) {
                if (strcEC->cursorIndex <= 0) {
                    strcEC->cursorIndex = 0x14;
                } else {
                    strcEC->cursorIndex -= 1;
                }
            }
        }
    }
}
void LinkLobby_TaskStageConfirmFadeOut(void)
{
    CharSelectLinkData *strcEC = TASK_PAYLOAD(gRunningTask);
    s16 linkResult;

    if (gStageData.playerIndex == 0) {
        linkResult = MpLobby_HostConfirmStageChoice();
    } else {
        linkResult = MpLobby_ClientPollStageConfirm();
    }
    if (linkResult < 0) {
        LinkError_Show();
        return;
    }
    {
        ScreenFadeState *fade = &strcEC->screenFader;
        fade->windowId = 0;
        fade->flags = 1;
        fade->level = 0;
        fade->speed = 0x200;
        fade->blendCtrlValue = 0xFF;
        fade->blendAlphaValue = 0;
        ScreenFade_ApplyRegisters(fade);
    }
    gRunningTask->entryFn = LinkLobby_TaskStageFadeOut;
}

void LinkLobby_DrawStageSelectText(void)
{
    char buffer[0x20];
    s16 stageIndex;
    u16 actNumber;
    u16 zoneNumber;
    u8 localPlayerIndex = gStageData.playerIndex;
    u8 *vram = (void *)BG_VRAM + 0x40;
    stageIndex = gMpLinkSyncSession.syncedLevelId;
    zoneNumber = Div((s32)stageIndex, 10) + 1;
    actNumber = Mod((s32)stageIndex, 10) - 1;
    sprintf(buffer, "%s", kLinkLobbySelectStageText);
    BgText_DrawString(vram, kLinkDebugAsciiGlyphs, 0xAU, 6U, 2U, buffer, 0U);
    vram += 12 * TILE_SIZE_4BPP;
    sprintf(buffer, kLinkLobbyZoneActFormat, (s16)zoneNumber, (s16)actNumber);
    BgText_DrawString(vram, kLinkDebugAsciiGlyphs, 0xAU, 8U, 2U, buffer, 0U);
    vram += 13 * TILE_SIZE_4BPP;
    if (localPlayerIndex == 0) {
        sprintf(buffer, "%s", kLinkLobbyPressAPrompt);
    } else {
        sprintf(buffer, "%s", kLinkLobbyPleaseWaitText);
    }
    BgText_DrawString(vram, kLinkDebugAsciiGlyphs, 0xAU, 0x10U, 2U, buffer, 0U);
}

void LinkLobby_StartSession(void) { SinglePakTransfer_Create(); }

void LinkLobby_TaskModeMenuFadeIn(void)
{
    LinkLobbyModeMenu *strcFCC = TASK_PAYLOAD(gRunningTask);
    if (ScreenFade_Advance(&strcFCC->screenFader) != 0) {
        gRunningTask->entryFn = LinkLobby_TaskModeMenuInput;
    }
}

void LinkLobby_TaskModeMenuDispatch(void)
{
    LinkLobbyModeMenu *strcFCC = TASK_PAYLOAD(gRunningTask);
    s16 unusedResult;

    if (ScreenFade_Advance(&strcFCC->screenFader) != 0) {
        switch (strcFCC->selectedOption) {
            case 0:
                LinkLobby_CreateConnectionCheck(0U);
                break;
            case 1:
                SinglePakTransfer_Create();
                break;
            case 2:
                Game_StartMainMenu(0, 0);
                break;
        }
        Tasks_Kill(gRunningTask);
    }
}

void LinkLobby_DoNothing(void) { }

void LinkLobby_TaskAbortToChaoMenu(void)
{
    CharSelectLinkData *strcEC = TASK_PAYLOAD(gRunningTask);
    if (ScreenFade_Advance(&strcEC->screenFader) != 0) {
        if ((u32)strcEC->linkPhase <= 0x22U) {
            strcEC->linkPhase = 0x23;
        }
        if (strcEC->linkPhase == 0x26) {
            MpLobby_ResetLink();
            Game_StartMainMenu(0, 4);
            Tasks_Kill(gRunningTask);
        }
    }
}

void LinkLobby_TaskAwaitSecondPickAck(void)
{
    CharSelectLinkData *strcEC = TASK_PAYLOAD(gRunningTask);
    s16 linkResult = MpLobby_PollCharLockReq();
    if (linkResult < 0) {
        LinkError_Show();
    } else if (linkResult == 1) {
        strcEC->waitFrames = 0;
        gRunningTask->entryFn = LinkLobby_TaskCommitCharacters;
    }
}

void LinkLobby_TaskWaitForTeardown(void)
{
    CharSelectLinkData *strcEC = TASK_PAYLOAD(gRunningTask);
    s16 linkResult;

    if (gStageData.playerIndex == 0) {
        linkResult = MpLobby_SendCharLock();
    } else {
        linkResult = MpLobby_ClientPollCharLock();
    }
    if (linkResult < 0) {
        LinkError_Show();
        return;
    }
    if (strcEC->linkPhase == 0x26) {
        Tasks_Kill(gRunningTask);
    }
}

void LinkLobby_TaskStartCountdown(void)
{
    CharSelectLinkData *strcEC = TASK_PAYLOAD(gRunningTask);
    u16 linkResult;

    if (gStageData.playerIndex == 0) {
        linkResult = MpLobby_SendCharLock();
    } else {
        linkResult = MpLobby_ClientPollCharLock();
    }
    if ((s32)(linkResult << 0x10) < 0) {
        LinkError_Show();
        return;
    }
    LinkLobby_DoNothingTick();
    strcEC->waitFrames = 0x78;
    gRunningTask->entryFn = LinkLobby_TaskStageSelectCountdown;
}

void LinkLobby_TaskConfirmStage(void)
{
    s16 linkResult = MpLobby_HostConfirmStageChoice();
    if (linkResult < 0) {
        LinkError_Show();
    } else if (linkResult == 1) {
        gRunningTask->entryFn = LinkLobby_TaskStageConfirmFadeOut;
    }
}

void LinkLobby_TaskStageFadeOut(void)
{
    CharSelectLinkData *strcEC = TASK_PAYLOAD(gRunningTask);
    s16 linkResult;
    u8 playerIndex = gStageData.playerIndex;

    if (playerIndex == 0) {
        linkResult = MpLobby_HostConfirmStageChoice();
    } else {
        linkResult = MpLobby_ClientPollStageConfirm();
    }
    if (linkResult < 0) {
        LinkError_Show();
        return;
    }
    if (ScreenFade_Advance(&strcEC->screenFader) != 0) {
        gRunningTask->entryFn = LinkLobby_TaskLaunchStage;
    }
}

void LinkLobby_TaskLaunchStage(void)
{
    CharSelectLinkData *strcEC = TASK_PAYLOAD(gRunningTask);
    s16 unusedResult;
    s16 linkResult;

    if (gStageData.playerIndex == 0) {
        linkResult = MpLobby_HostPollFinal();
    } else {
        linkResult = MpLobby_PollFinalAck();
    }
    if (linkResult < 0) {
        LinkError_Show();
    } else if (linkResult == 1) {
        TASKS_DESTROY_EVERY();
        BG_UPDATE_QUEUE_STALL();
        gBgSpriteListCount = 0;
        VRAM_COPY_QUEUE_STALL();
        StageEntry_StartMultiplayerLevel(strcEC->reserved15);
    }
}

void LinkLobby_DoNothingHook(void) { }

void LinkLobby_DoNothingTick(void) { }
