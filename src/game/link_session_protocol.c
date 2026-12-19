#include "global.h"
#include "core.h"
#include "mp_link_sync.h"
#include "game/game.h"
#include "game/save.h"
#include "game/screen_fade.h"
#include "game/sa3/stage/stage.h"
#include "game/shared/stage/tilemap_table.h"
#include "lib/m4a/m4a.h"

// TODO: Merge with "./src/sio_stuff_x.c"

// TODO: Improve names
// TODO: Unsure whether this is the same as SA1/SA2, but it is used the same way, kinda.
//       If it is the same, rename this module to mp_event_mgr.c (but it seems *very* different)
//       Maybe all the extra stuff is just for the Story Coop Mode?
#define LINK_PACKET_TAG(v) (0x6C00 | (v))

typedef struct {
    ScreenFadeState screenFader;
    BgLayerState bgBackdrop;
    BgLayerState bgMessage;
    u16 framesLeft;
} LinkErrorScreen; /* 0x90 */

typedef struct {
    s32 pad00;
    s32 pad04;
    s32 pad08;
    s32 pad0C;
    s32 pad10;
} MpLobbyRecord;

void CoopLink_SetPacketSync();
void CoopLink_SetPacketReady();
void CoopLink_SetPacketZoneChoice(u8 slotOffset, u8 value);
void CoopLink_SetPacketZoneConfirm(u8 slotOffset, u8 value);
void CoopLink_SetPacketZoneChoiceSlot1(u8 slotOffset, u8 value);
void CoopLink_SetPacketZoneAck(u8 slotOffset, u8 value);
void CoopLink_SetPacketStageChoice(u8 unlockedStagesZone2);
void CoopLink_SetPacketStageDone(u8 unlockedStagesZone2);
void CoopLink_ClearPacket(void);
void CoopLink_SetPacketZoneInit(void);
void CoopLink_SetPacketFinish(void);
void MpLobby_SetPacketSlotConfirm(u8);
void MpLobby_SetPacketReady(void);
void MpLobby_SetPacketTeamSelect(u8);
void MpLobby_SetPacketTeamRelay(u8);
void MpLobby_SetPacketTeamConfirm(u8);
void MpLobby_SetPacketNames(void);
void MpLobby_SetPacketNamesAck(void);
void MpLobby_SetPacketSlotRequest(u8);
void MpLobby_SetPacketSlotClaim(u8);
void MpLobby_SetPacketSlotRelease(u8);
void MpLobby_SetPacketTeamRelease(u8);
void MpLobby_SetPacketCharLockReq();
s16 MpLobby_InitLink(void);
void MpLobby_SetPacketCharLock(void);
void MpLobby_SetPacketCharLockDone(void);
void MpLobby_SetPacketStageChoice(u8);
void MpLobby_SetPacketStageConfirm(u8);
void MpLobby_SetPacketFinal(void);
void MpLobby_SetPacketSlotInit(void);
void MpLobby_ResetLink(void);
s16 MpLobby_CheckLink();
void LinkError_TaskWaitDismiss(void);
void LinkError_TaskFadeToTitle(void);

void LinkError_TaskSwitchScene(void);
void MpSync_BuildPausePacket(void);
void MpSync_QueueEvent(MpLobbyRecord *eventData);
extern s32 PlayerMp_IsInFreeState(PlayerActor *p);

extern void SceneSwitch_ResetToCallback(NoArgCallback sceneInitFn, u16 color);
extern s16 SaveGame_LoadFromFlash(void);
extern void Game_StartTitle(void);

extern u32 gLinkSessionPlayerIds[MULTI_SIO_PLAYERS_MAX];
extern u16 gLinkSessionHandshakePayloads[MULTI_SIO_PLAYERS_MAX][6];
extern u16 gMultiplayerUserNames[MULTI_SIO_PLAYERS_MAX][6]; // gMultiplayerUserNames
extern u8 gLinkLobbyPeerCharacters[];
extern u8 gMpLinkSyncEventQueue[8][5];

// Used in the Coop Multiplayer Connection-Waitscreen
s16 CoopLink_PollHostSync()
{
    s32 linkStatus;
    s16 clientSlot;
    s16 zoneId;

    gStageData.playerIndex = SIO_MULTI_CNT->id;
    if (gStageData.playerIndex != 0) {
        return 0U;
    }
    linkStatus = MpLobby_CheckLink();
    if (linkStatus >= 0) {
        if (gLinkSioStatus & 0xC0C) {
            linkStatus = -4;
        } else {
            union LinkPacketBlock *send = &gLinkSioOutbox;
            send->saveShare.connectedMask = 0;
            for (clientSlot = 0; clientSlot < 2; clientSlot++) {
                if (BIT_TEST_MASK(gLinkSioStatus, clientSlot)) {
                    union LinkPacketBlock *recv = &gLinkSioInbox[clientSlot];
                    if (recv->saveShare.packetId == LINK_PACKET_TAG(1)) {
                        send->saveShare.connectedMask |= 1 << clientSlot;
                        send->saveShare.charactersOpen = ACTIVE_SAVE_PTR->characterUnlockMask;
                        send->saveShare.zonesOpen = ACTIVE_SAVE_PTR->zoneUnlockCount;
                        send->saveShare.saveByte36 = ACTIVE_SAVE_PTR->startingLives;

                        for (zoneId = 0; zoneId < (s32)ARRAY_COUNT(send->saveShare.stagesOpen); zoneId++) {
                            send->saveShare.stagesOpen[zoneId] = ACTIVE_SAVE_PTR->stageClearBits[zoneId];
                        }

                        send->saveShare.progressValid = 1;
                        send->saveShare.difficulty = ACTIVE_SAVE_PTR->difficulty;
                        send->saveShare.disableTimeLimit = ACTIVE_SAVE_PTR->disableTimeLimit;
                        send->saveShare.emeraldMask = ACTIVE_SAVE_PTR->emeraldMask;
                        send->saveShare.saveByte34 = ACTIVE_SAVE_PTR->progressFlags;
                    }
                }
            }

            CoopLink_SetPacketSync();
            linkStatus = send->handshake.connectedMask;
        }
    }
    return linkStatus;
}

// Used in the Coop Multiplayer Connection-Waitscreen, upon successful connection.
// TODO: External func references this as s16, maybe it's the actual return type?
//       That does not match, though... but this does seem pretty hacked in the first place...
s32 CoopLink_PollHostReady(void)
{
    s32 shiftedMask;
    s16 discardedShort;
    s16 linkStatus;
    s16 clientSlot;
    u16 discardedHalf;
    s32 maskValue;
    s32 readyFlag;
    s32 fullMask;

    gStageData.playerIndex = SIO_MULTI_CNT->id;
    linkStatus = MpLobby_CheckLink();
    if (linkStatus < 0) {
        return linkStatus;
    }
    if (gLinkSioStatus & 0xC0C) {
        return -4;
    }
    {
        union LinkPacketBlock *send = &gLinkSioOutbox;
        MpLinkSession *tgt = &gMpLinkSyncSession;
        maskValue = send->saveShare.connectedMask;
        tgt->connectedMask = maskValue;
        maskValue <<= 24;
        maskValue = ((u32)maskValue) >> 24;
        CoopLink_SetPacketReady();
        maskValue <<= 16;
        shiftedMask = (s32)maskValue >> 16;
        if (shiftedMask != 3) {
            return shiftedMask;
        }

        for (clientSlot = 0, fullMask = 3; clientSlot < 2; clientSlot++) {
            if (BIT_EXTRACT(fullMask, clientSlot)) {
                union LinkPacketBlock *recv = &gLinkSioInbox[clientSlot];
                if (recv->saveShare.packetId != LINK_PACKET_TAG(2)) {
                    return fullMask;
                }
            }
        }
    }
    readyFlag = 0x10;
    return readyFlag | (maskValue >> 16);
}

s16 CoopLink_PollClientSync(void)
{
    s16 linkStatus;
    u8 i;
    u8 result;

    gStageData.playerIndex = SIO_MULTI_CNT->id;
    if (gStageData.playerIndex == 0) {
        return 0;
    } else {
        linkStatus = MpLobby_CheckLink();
        if (linkStatus < 0) {
            return linkStatus;
        } else {
            if (0xC0C & gLinkSioStatus) {
                return -4;
            }
            if (!(gLinkSioStatus & 1)) {
                return 0;
            }
            {
                union LinkPacketBlock *send = &gLinkSioOutbox;
                union LinkPacketBlock *recv = &gLinkSioInbox[0];
                if (((0xFF00 & recv->saveShare.packetId) != LINK_PACKET_TAG(0)) && (recv->saveShare.packetId != 0)) {
                    return -5;
                }
                result = send->saveShare.connectedMask = recv->saveShare.connectedMask;
                if (recv->saveShare.packetId == LINK_PACKET_TAG(2)) {
                    result |= 0x10;
                } else if (recv->saveShare.packetId == LINK_PACKET_TAG(1)) {
                    ACTIVE_SAVE_PTR->characterUnlockMask = recv->saveShare.charactersOpen;
                    ACTIVE_SAVE_PTR->zoneUnlockCount = recv->saveShare.zonesOpen;
                    ACTIVE_SAVE_PTR->startingLives = recv->saveShare.saveByte36;

                    for (i = 0; i < COURSE_ZONE_COUNT; i++) {
                        ACTIVE_SAVE_PTR->stageClearBits[i] = recv->saveShare.stagesOpen[i];
                    }

                    gStageData.zone = 1;
                    ACTIVE_SAVE_PTR->difficulty = recv->saveShare.difficulty;
                    ACTIVE_SAVE_PTR->disableTimeLimit = recv->saveShare.disableTimeLimit;
                    ACTIVE_SAVE_PTR->emeraldMask = recv->saveShare.emeraldMask;
                    ACTIVE_SAVE_PTR->progressFlags = recv->saveShare.saveByte34;
                }

                CoopLink_SetPacketSync();
            }
        }
    }

    return result;
}

// TODO: Fake-match!
s16 CoopLink_PollClientReady(void)
{
    s16 linkStatus;
    u8 discardedByte;
    s16 result;

    gStageData.playerIndex = (u8)(SIO_MULTI_CNT->id);
    linkStatus = MpLobby_CheckLink();
    if (linkStatus < 0) {
        return linkStatus;
    } else {
        if (0xC0C & gLinkSioStatus) {
            return -4;
        }
        if (!(gLinkSioStatus & 1)) {
            return 0;
        }

        {
            union LinkPacketBlock *send = &gLinkSioOutbox;
            union LinkPacketBlock *recv = &gLinkSioInbox[0];
            s16 discardedHalf;
            result = 0;

            if (recv->saveShare.packetId == LINK_PACKET_TAG(2) || recv->saveShare.packetId == LINK_PACKET_TAG(3)) {
                s32 lowByteMask;
                u32 recvMask;
                MpLinkSession *lobbyState = &gMpLinkSyncSession;
                send->saveShare.connectedMask = recvMask = gLinkSioInbox->saveShare.connectedMask;

                lowByteMask = 0xFF;
                result = lobbyState->connectedMask = lowByteMask & recvMask;
            }
            if (recv->saveShare.packetId == LINK_PACKET_TAG(3)) {
                result |= 0x10;
            }
            CoopLink_SetPacketReady();
        }
    }

    return result;
}

s16 CoopLink_PollZoneSyncSlot0(void)
{

    s16 linkStatus = MpLobby_CheckLink();
    if (linkStatus < 0) {
        return linkStatus;
    } else {
        s16 result;

        if (0xC0C & gLinkSioStatus) {
            return -4;
        }
        if (!(gLinkSioStatus & 1)) {
            return 0;
        }
        {
            union LinkPacketBlock *recv = &gLinkSioInbox[0];
            result = 0;
            if (recv->saveShare.packetId == LINK_PACKET_TAG(3) || recv->saveShare.packetId == LINK_PACKET_TAG(4)) {
                result = recv->saveShare.zonesOpen + 1;
            }

            if (recv->saveShare.packetId == LINK_PACKET_TAG(4)) {
                result |= 0x10;
            }
            CoopLink_SetPacketZoneChoice(1, 0xFF);
        }

        return result;
    }
}

s16 CoopLink_PollZoneSyncSlot1(void)
{

    s16 linkStatus = MpLobby_CheckLink();
    if (linkStatus < 0) {
        return linkStatus;
    } else {
        s16 result;

        if (0xC0C & gLinkSioStatus) {
            return -4;
        }
        if (!(gLinkSioStatus & 2)) {
            return 0;
        }
        {
            union LinkPacketBlock *recv = &gLinkSioInbox[1];
            result = 0;
            if (recv->saveShare.packetId == LINK_PACKET_TAG(7) || recv->saveShare.packetId == LINK_PACKET_TAG(8)) {
                result = recv->saveShare.zonesOpen + 1;
            }

            if (recv->saveShare.packetId == LINK_PACKET_TAG(8)) {
                result |= 0x10;
            }
            CoopLink_SetPacketZoneChoiceSlot1(0, 0xFF);
        }

        return result;
    }
}

s16 CoopLink_PollZoneDoneSlot1(void)
{

    s16 linkStatus = MpLobby_CheckLink();
    if (linkStatus < 0) {
        return linkStatus;
    } else {
        s16 result;

        if (0xC0C & gLinkSioStatus) {
            return -4;
        }
        if (!(gLinkSioStatus & 2)) {
            return 0;
        }
        {
            union LinkPacketBlock *recv = &gLinkSioInbox[1];
            result = 0;

            if (recv->saveShare.packetId == LINK_PACKET_TAG(8) || recv->saveShare.packetId == LINK_PACKET_TAG(10)) {
                result = 0x10;
            }
            CoopLink_SetPacketZoneAck(0, 0xFF);
        }

        return result;
    }
}

s16 CoopLink_PollStageSyncSlot0(void)
{
    s16 linkStatus = MpLobby_CheckLink();
    if (linkStatus < 0) {
        return linkStatus;
    } else {
        s16 result;

        if (0xC0C & gLinkSioStatus) {
            return -4;
        }
        if (!(gLinkSioStatus & 1)) {
            return 0;
        }
        {
            union LinkPacketBlock *recv = &gLinkSioInbox[0];
            result = 0;
            if (recv->saveShare.packetId == LINK_PACKET_TAG(11) || recv->saveShare.packetId == LINK_PACKET_TAG(12)) {
                result = recv->saveShare.stagesOpen[ZONE_INDEX_1];
            }
            CoopLink_SetPacketStageChoice(result);

            if (recv->saveShare.packetId == LINK_PACKET_TAG(12)) {
                result |= 0x1000;
            }
        }

        return result;
    }
}

s16 CoopLink_PollStageDoneSlot0(void)
{
    s16 linkStatus = MpLobby_CheckLink();
    if (linkStatus < 0) {
        return linkStatus;
    } else {
        s16 result;

        if (0xC0C & gLinkSioStatus) {
            return -4;
        }
        if (!(gLinkSioStatus & 1)) {
            return 0;
        }
        {
            union LinkPacketBlock *recv = &gLinkSioInbox[0];
            result = 0;

            if (recv->saveShare.packetId == LINK_PACKET_TAG(12)) {
                result |= recv->saveShare.stagesOpen[1];
                result |= 0x1000;
            }
            CoopLink_SetPacketStageDone(recv->saveShare.stagesOpen[1]);
        }

        return result;
    }
}

s16 CoopLink_Open(void)
{
    s16 playerIndex = MpLobby_InitLink();

    CoopLink_ClearPacket();
    gMpLinkSyncSession.connectedMask = 0;

    return playerIndex;
}

void CoopLink_StartZoneSync(void) { CoopLink_SetPacketZoneInit(); }

s16 CoopLink_SendZoneChoice(u8 zoneChoice)
{
    s16 linkStatus = MpLobby_CheckLink();
    if (linkStatus < 0) {
        return linkStatus;
    } else if (0xC0C & gLinkSioStatus) {
        return -4;
    } else {
        CoopLink_SetPacketZoneChoice(0, zoneChoice);
        return 0;
    }
}

s16 CoopLink_SendZoneConfirm(u8 zoneChoice)
{
    s16 linkStatus = MpLobby_CheckLink();
    if (linkStatus < 0) {
        return linkStatus;
    } else if (0xC0C & gLinkSioStatus) {
        return -4;
    } else {
        CoopLink_SetPacketZoneConfirm(0, zoneChoice);
        return 0;
    }
}

s16 CoopLink_SendZoneConfirmEcho(void)
{
    s16 linkStatus = MpLobby_CheckLink();
    if (linkStatus < 0) {
        return linkStatus;
    } else if (0xC0C & gLinkSioStatus) {
        return -4;
    } else if (gLinkSioStatus & 1) {
        CoopLink_SetPacketZoneConfirm(1, 0xFF);
    }
    return 0;
}

s16 CoopLink_PollFinishSlot1(void)
{
    s16 linkStatus;
    s16 result;

    linkStatus = MpLobby_CheckLink();
    if (linkStatus < 0) {
        return linkStatus;
    } else {
        if (0xC0C & gLinkSioStatus) {
            return -4;
        }
        if (!(gLinkSioStatus & 2)) {
            return 0;
        }

        {
            union LinkPacketBlock *recv = &gLinkSioInbox[1];
            result = 0;
            if (recv->saveShare.packetId == LINK_PACKET_TAG(10)) {
                result = 0x10;
            }
            CoopLink_SetPacketFinish();

            return result;
        }
    }
}

s16 CoopLink_SendZoneChoiceSlot1(u8 zoneChoice)
{
    s16 linkStatus = MpLobby_CheckLink();
    if (linkStatus < 0) {
        return linkStatus;
    } else {
        CoopLink_SetPacketZoneChoiceSlot1(1, zoneChoice);
        return 0;
    }
}

s16 CoopLink_SendZoneAckSlot1(u8 zoneChoice)
{
    s16 linkStatus = MpLobby_CheckLink();
    if (linkStatus < 0) {
        return linkStatus;
    } else {
        s16 result;

        if (0xC0C & gLinkSioStatus) {
            return -4;
        }

        result = 0;
        {
            union LinkPacketBlock *recv = &gLinkSioInbox[0];

            if (recv->saveShare.packetId == LINK_PACKET_TAG(8) || recv->saveShare.packetId == LINK_PACKET_TAG(11)) {
                result |= 0x10;
            }
            CoopLink_SetPacketZoneAck(1, zoneChoice);
        }

        return result;
    }
}

s16 CoopLink_PollFinishSlot0(void)
{
    s16 linkStatus = MpLobby_CheckLink();
    if (linkStatus < 0) {
        return linkStatus;
    } else {
        s16 result;

        if (0xC0C & gLinkSioStatus) {
            return -4;
        }

        result = 0;
        {
            union LinkPacketBlock *recv = &gLinkSioInbox[0];

            if (recv->saveShare.packetId == LINK_PACKET_TAG(10)) {
                result |= 0x10;
            }
            CoopLink_SetPacketFinish();
        }

        return result;
    }
}

s16 CoopLink_SendStageChoiceSlot1(u8 stageChoice)
{
    s16 linkStatus = MpLobby_CheckLink();
    if (linkStatus < 0) {
        return linkStatus;
    } else if (0xC0C & gLinkSioStatus) {
        return -4;
    } else if (gLinkSioStatus & 2) {
        CoopLink_SetPacketStageChoice(stageChoice);
    }
    return 0;
}

s16 CoopLink_SendStageDoneSlot1(u8 stageChoice)
{
    s16 linkStatus = MpLobby_CheckLink();
    if (linkStatus < 0) {
        return linkStatus;
    } else {
        s16 result = 0;
        if (0xC0C & gLinkSioStatus) {
            return -4;
        }
        if (!(gLinkSioStatus & 2)) {
            return 0;
        }
        CoopLink_SetPacketStageDone(stageChoice);
        {
            union LinkPacketBlock *recv = &gLinkSioInbox[1];
            if (recv->saveShare.packetId == LINK_PACKET_TAG(12)) {
                result |= 0x1000;
            }
        }

        return result;
    }
}

void CoopLink_ClearPacket(void)
{
    union LinkPacketBlock *send = &gLinkSioOutbox;
    send->saveShare.packetId = 0;
    send->saveShare.connectedMask = 0;
}

void CoopLink_SetPacketSync(void)
{
    union LinkPacketBlock *send = &gLinkSioOutbox;
    send->saveShare.packetId = LINK_PACKET_TAG(1);
}

void CoopLink_SetPacketReady(void)
{
    union LinkPacketBlock *send = &gLinkSioOutbox;
    send->saveShare.packetId = LINK_PACKET_TAG(2);
}

void CoopLink_SetPacketZoneInit(void)
{
    union LinkPacketBlock *send = &gLinkSioOutbox;
    send->saveShare.packetId = LINK_PACKET_TAG(3);
    send->saveShare.zonesOpen = 0;
    send->saveShare.charactersOpen = 0;
    send->saveShare.saveByte36 = 0xFF;
    send->saveShare.stagesOpen[0] = 0xFF;
}

// TODO: VERY fake-matched!!!
void CoopLink_SetPacketZoneChoice(u8 slotOffset, u8 value)
{
    union LinkPacketBlock *send = &gLinkSioOutbox;
    u8 *dest;
    send->saveShareAlt.packetId = LINK_PACKET_TAG(3);
    send->saveShareAlt.zonesOpen = value;
    dest = (u8 *)&send->saveShareAlt;
    dest += slotOffset;
    dest[5] = value;
}

// TODO: VERY fake-matched!!!
void CoopLink_SetPacketZoneConfirm(u8 slotOffset, u8 value)
{
    union LinkPacketBlock *send = &gLinkSioOutbox;
    u8 *dest;

    send->saveShareAlt.packetId = LINK_PACKET_TAG(4);
    send->saveShareAlt.zonesOpen = value;
    dest = (u8 *)&send->saveShareAlt;
    dest += slotOffset;
    dest[5] = value;
}

// TODO: VERY fake-matched!!!
void CoopLink_SetPacketZoneChoiceSlot1(u8 slotOffset, u8 value)
{
    union LinkPacketBlock *send = &gLinkSioOutbox;
    u8 *dest;
    send->saveShare.packetId = LINK_PACKET_TAG(7);
    send->saveShare.zonesOpen = value;
    dest = (u8 *)&send->saveShareAlt;
    dest += slotOffset;
    dest[5] = value;
}

void CoopLink_SetPacketFinish(void)
{
    union LinkPacketBlock *send = &gLinkSioOutbox;
    send->saveShare.packetId = LINK_PACKET_TAG(10);
}

// TODO: VERY fake-matched!!!
void CoopLink_SetPacketZoneAck(u8 slotOffset, u8 value)
{
    union LinkPacketBlock *send = &gLinkSioOutbox;
    u8 *dest;

    send->saveShare.packetId = LINK_PACKET_TAG(8);
    send->saveShare.zonesOpen = value;
    dest = (u8 *)&send->saveShareAlt;
    dest += slotOffset;
    dest[5] = value;
}

void CoopLink_SetPacketStageChoice(u8 stageChoice)
{
    union LinkPacketBlock *send = &gLinkSioOutbox;
    send->saveShare.packetId = LINK_PACKET_TAG(11);
    send->saveShare.stagesOpen[1] = stageChoice;
}

void CoopLink_SetPacketStageDone(u8 stageChoice)
{
    union LinkPacketBlock *send = &gLinkSioOutbox;
    send->saveShare.packetId = LINK_PACKET_TAG(12);
    send->saveShare.stagesOpen[1] = stageChoice;
}

s16 MpLobby_PollHostNames(void)
{
    s16 linkStatus;
    s16 i;
    s16 j;
    u32 playerIndex = gStageData.playerIndex = SIO_MULTI_CNT->id;

    if (playerIndex != 0) {
        return 0;
    }
    linkStatus = MpLobby_CheckLink();
    if (linkStatus < 0) {
        return linkStatus;
    } else {
        union LinkPacketBlock *send = &gLinkSioOutbox;
        send->handshake.connectedMask = playerIndex;
        for (i = 0; i < 4; i++) {
            if (gLinkSioStatus & (1 << i)) {
                union LinkPacketBlock *recv = &gLinkSioInbox[i];
                if (recv->handshake.packetId == 0x6601) {
                    u32 *ptr300106C = gLinkSessionPlayerIds;
                    send->handshake.connectedMask |= 1 << i;
                    ptr300106C[i] = recv->handshake.playerId;
                    for (j = 0; j < 6; j++) {
                        *(u16 *)((u8 *)gLinkSessionHandshakePayloads + (i * 12 + j * 2)) = recv->handshake.payloadWords[j];
                    }
                }
            }
        }

        MpLobby_SetPacketNames();
        return send->handshake.connectedMask;
    }
}

s16 MpLobby_PollHostNamesAck(void)
{
    s16 linkStatus;
    s16 flags;
    s16 i;

    gStageData.playerIndex = SIO_MULTI_CNT->id;
    linkStatus = MpLobby_CheckLink();
    if (linkStatus < 0) {
        return linkStatus;
    } else {
        union LinkPacketBlock *send = &gLinkSioOutbox;
        MpLinkSession *lobbyState = &gMpLinkSyncSession;
        flags = lobbyState->connectedMask = send->handshake.connectedMask = gLinkSioStatus & 0xF;
        MpLobby_SetPacketNamesAck();
        if (flags != 3 && flags != 7 && flags != 0xF) {
            return flags;
        }
        for (i = 0; i < 4; i++) {
            if ((flags >> i) & 1) {
                union LinkPacketBlock *recv = &gLinkSioInbox[i];
                if (recv->handshake.packetId != 0x6602) {
                    return flags;
                }
            }
        }
        return flags | 0x10;
    }
}

s16 MpLobby_PollClientNames(void)
{
    s16 linkStatus;
    s16 i;
    s16 j;

    gStageData.playerIndex = SIO_MULTI_CNT->id;
    if (gStageData.playerIndex == 0) {
        return 0;
    }
    linkStatus = MpLobby_CheckLink();
    if (linkStatus < 0) {
        return linkStatus;
    }
    for (i = 0; i < 4; i++) {
        vu32 *statusPtr = &gLinkSioStatus;
        u32 *ptr300106C = gLinkSessionPlayerIds;
        if (*statusPtr & (1 << i)) {
            union LinkPacketBlock *recv = &gLinkSioInbox[i];
            if (recv->handshake.packetId == 0x6601 || recv->handshake.packetId == 0x6602) {
                ptr300106C[i] = recv->handshake.playerId;
                for (j = 0; j < 6; j++) {
                    *(u16 *)((u8 *)gLinkSessionHandshakePayloads + (i * 12 + j * 2)) = recv->handshake.payloadWords[j];
                }
            }
        }
    }
    if (!(gLinkSioStatus & 1)) {
        return 0;
    }
    {
        union LinkPacketBlock *send = &gLinkSioOutbox;
        union LinkPacketBlock *recv = &gLinkSioInbox[0];
        s16 result = 0;
        u16 rxPacketId = recv->handshake.packetId;
        if (((rxPacketId & 0xFF00) != 0x6600) && (rxPacketId != 0)) {
            return -5;
        }
        if (recv->handshake.packetId == 0x6601 || recv->handshake.packetId == 0x6602) {
            send->handshake.connectedMask = recv->handshake.connectedMask;
            result = recv->handshake.connectedMask;
        }
        if (recv->handshake.packetId == 0x6602) {
            result |= 0x10;
        }
        MpLobby_SetPacketNames();
        return result;
    }
}

s16 MpLobby_PollClientNamesAck(void)
{
    s16 linkStatus;
    s16 i;
    s16 j;
    s16 result;
    u32 flags;

    gStageData.playerIndex = SIO_MULTI_CNT->id;
    linkStatus = MpLobby_CheckLink();
    if (linkStatus < 0) {
        return linkStatus;
    }
    for (i = 0; i < 4; i++) {
        vu32 *statusPtr = &gLinkSioStatus;
        u32 *ptr300106C = gLinkSessionPlayerIds;
        if (*statusPtr & (1 << i)) {
            union LinkPacketBlock *recv = &gLinkSioInbox[i];
            if (recv->handshake.packetId == 0x6601 || recv->handshake.packetId == 0x6602) {
                ptr300106C[i] = recv->handshake.playerId;
                for (j = 0; j < 6; j++) {
                    *(u16 *)((u8 *)gLinkSessionHandshakePayloads + (i * 12 + j * 2)) = recv->handshake.payloadWords[j];
                }
            }
        }
    }
    flags = gLinkSioStatus;
    if (!(flags & 1)) {
        return 0;
    }
    {
        union LinkPacketBlock *send = &gLinkSioOutbox;
        union LinkPacketBlock *recv = &gLinkSioInbox[0];
        result = 0;
        if (recv->handshake.packetId == 0x6602 || recv->handshake.packetId == 0x6603) {
            result = gMpLinkSyncSession.connectedMask = send->handshake.connectedMask = recv->handshake.connectedMask = flags & 0xF;
        }
        if (recv->handshake.packetId == 0x6603) {
            result |= 0x10;
        }
        MpLobby_SetPacketNamesAck();
        return result;
    }
}

u16 MpLobby_ResolveSlotClaims(void)
{
    s32 activeMask = gMpLinkSyncSession.connectedMask;
    u8 claimedCharMask = 0;
    u16 conflictBits = 0;
    union LinkPacketBlock *send = &gLinkSioOutbox;
    s16 i;

    for (i = 0; i < 4; i++) {
        u8 *sendSlotCharacters = send->menuChoice.slotCharacters;
        u8 *ptr = &sendSlotCharacters[i];
        if (*ptr != 0xFF) {
            claimedCharMask |= 1 << *ptr;
        }
    }

    for (i = 0; i < 4; i++) {
        u8 *sendSlotCharacters = send->menuChoice.slotCharacters;
        u8 *peerCharacters = gLinkLobbyPeerCharacters;
        u32 mask = 0xFF;
        if ((activeMask >> i) & 1) {
            union LinkPacketBlock *recv;
            u8 slot;
            u16 rxPacketId;
            if (i == 0) {
                recv = send;
            } else {
                recv = &gLinkSioInbox[i];
            }
            slot = recv->handshake.slotIndex;
            rxPacketId = recv->handshake.packetId;
            if (rxPacketId == 0x6604 || rxPacketId == 0x6608) {
                u8 *dst = &peerCharacters[slot];
                u8 *dst2 = &sendSlotCharacters[slot];
                u8 *src = &recv->menuChoice.slotCharacters[slot];
                *dst2 = *src;
                *dst = mask & *src;
            } else {
                u8 *ptr = &recv->menuChoice.slotCharacters[slot];
                if (*ptr == 0xFF) {
                    u8 *dst2 = &sendSlotCharacters[slot];
                    *dst2 |= mask;
                } else {
                    u8 val = *ptr;
                    if (((s32)claimedCharMask >> val) & 1) {
                        conflictBits |= 0x10 << slot;
                    } else {
                        u8 *dst;
                        u8 *dst2;
                        conflictBits |= 1 << slot;
                        dst = &peerCharacters[slot];
                        dst2 = &sendSlotCharacters[slot];
                        *dst2 = val;
                        *dst = mask & *ptr;
                    }
                }
            }
        }
    }
    return conflictBits;
}

u16 MpLobby_ResolveSlotReleases(void)
{
    u16 releaseBits = 0;
    u8 slotMask = gMpLinkSyncSession.connectedMask;
    union LinkPacketBlock *send = &gLinkSioOutbox;
    s16 i;

    for (i = 0; i < 4; i++) {
        if ((slotMask >> i) & 1) {
            union LinkPacketBlock *recv = &gLinkSioInbox[i];
            s16 slot = recv->handshake.slotIndex;
            if (recv->handshake.packetId == 0x6605) {
                releaseBits |= 0x100 << slot;
                gMpLinkSyncSession.slotCharacters[slot] = (send->menuChoice.slotCharacters[slot] |= 0xFF, gMpLinkSyncSession.slotCharacters[slot] | 0xFF);
            }
        }
    }

    return releaseBits;
}

// TODO: Fake-match
s16 MpLobby_HostSelectCharacter(u8 cursorChar)
{
    u8 slotMask = gMpLinkSyncSession.connectedMask;
    u8 playerIndex = gStageData.playerIndex;
    s16 linkStatus = MpLobby_CheckLink();
    s16 i;

    if (linkStatus < 0) {
        return linkStatus;
    }
    gLinkSioOutbox.menuChoice.slotCharacters[playerIndex] = cursorChar;
    gMpLinkSyncSession.slotCharacters[0] = cursorChar;
    for (i = 0; i < 4; i++) {
        gLinkSioOutbox.menuChoice.slotCharacters[i] = gMpLinkSyncSession.slotCharacters[i];
    }
    gLinkSioOutbox.handshake.payloadWords[2] = 0;
    gLinkSioOutbox.handshake.payloadWords[2] |= MpLobby_ResolveSlotClaims();
    gLinkSioOutbox.handshake.payloadWords[2] |= MpLobby_ResolveSlotReleases();
    MpLobby_SetPacketSlotConfirm(cursorChar);
    if (slotMask != 3 && slotMask != 7 && slotMask != 0xF) {
        return 0;
    }
    for (i = 0; i < 4; i++) {
        if ((slotMask >> i) & 1) {
            union LinkPacketBlock *recv = &gLinkSioInbox[i];
            if (recv->handshake.packetId != 0x6604) {
                return 0;
            }
        }
    }
    return 2;
}

s16 MpLobby_ClientTrackHostSlots(u16 cursorChar)
{
    s16 linkStatus = MpLobby_CheckLink();
    s16 i;

    if (linkStatus < 0) {
        return linkStatus;
    } else {
        union LinkPacketBlock *send = &gLinkSioOutbox;
        if (gLinkSioStatus & 1) {
            union LinkPacketBlock *recv = &gLinkSioInbox[0];
            if (recv->handshake.packetId == 0x6603 || recv->handshake.packetId == 0x6604) {
                for (i = 0; i < 4; i++) {
                    send->menuChoice.slotCharacters[i] = recv->menuChoice.slotCharacters[i];
                }
            }
        }
        MpLobby_SetPacketSlotRequest((u8)cursorChar);
        return 0;
    }
}

s16 MpLobby_ClientConfirmSlot(u16 cursorChar)
{
    s16 result = 0;
    u32 playerIndex = gStageData.playerIndex = SIO_MULTI_CNT->id;
    s16 linkStatus;
    s16 i;

    linkStatus = MpLobby_CheckLink();
    if (linkStatus < 0) {
        return linkStatus;
    } else {
        union LinkPacketBlock *send = &gLinkSioOutbox;
        if (gLinkSioStatus & 1) {
            union LinkPacketBlock *recv = &gLinkSioInbox[0];
            if (recv->handshake.packetId == 0x6603 || recv->handshake.packetId == 0x6604 || recv->handshake.packetId == 0x6606) {
                for (i = 0; i < 4; i++) {
                    gLinkLobbyPeerCharacters[i] = recv->menuChoice.slotCharacters[i];
                }
                if (!((recv->handshake.payloadWords[2] >> playerIndex) & 1) && (recv->handshake.payloadWords[2] & (0x10 << playerIndex))) {
                    send->menuChoice.slotCharacters[playerIndex] = 0xFF;
                    return 2;
                }
                result = 1;
            }
        }
        MpLobby_SetPacketSlotClaim(cursorChar);
        return result;
    }
}

s16 MpLobby_ClientPollSlotResult(u16 cursorChar)
{
    s16 result = 0;
    u8 playerIndex = gStageData.playerIndex = SIO_MULTI_CNT->id;
    s16 linkStatus;
    s16 i;

    linkStatus = MpLobby_CheckLink();
    if (linkStatus < 0) {
        return linkStatus;
    } else {
        union LinkPacketBlock *send = &gLinkSioOutbox;
        if (gLinkSioStatus & 1) {
            union LinkPacketBlock *recv = &gLinkSioInbox[0];
            if (recv->handshake.packetId == 0x6603 || recv->handshake.packetId == 0x6604) {
                for (i = 0; i < 4; i++) {
                    u8 *peerCharacters = gLinkLobbyPeerCharacters;
                    u8 *sendSlotCharacters = send->menuChoice.slotCharacters;
                    u8 *recvUnkF = recv->menuChoice.slotCharacters;
                    u32 mask = 0xFF;
                    u8 *dst = &peerCharacters[i];
                    u8 *dst2 = &sendSlotCharacters[i];
                    u8 *src = &recvUnkF[i];
                    *dst2 = *src;
                    *dst = mask & *src;
                }
                if (recv->handshake.payloadWords[2] & (0x100 << playerIndex)) {
                    result = 1;
                } else if (recv->handshake.payloadWords[2] & (0x1000 << playerIndex)) {
                    result = 2;
                }
            }
        }
        MpLobby_SetPacketSlotRelease((u8)cursorChar);
        return result;
    }
}

s16 MpLobby_PollSlotSelection(u16 cursorChar)
{
    s16 result = 0;
    u32 playerIndex = gStageData.playerIndex = SIO_MULTI_CNT->id;
    s16 linkStatus = MpLobby_CheckLink();
    s16 i;

    if (linkStatus < 0) {
        return linkStatus;
    }
    {
        union LinkPacketBlock *send = &gLinkSioOutbox;
        u32 idx;
        if ((u8)(playerIndex - 2) <= 1U) {
            idx = (u8)(playerIndex - 2);
        } else {
            idx = playerIndex;
        }
        gMpLinkSyncSession.slotCharacters[idx] = (u8)cursorChar;
        for (i = 0; i < 4; i++) {
            send->menuChoice.slotCharacters[i] = gMpLinkSyncSession.slotCharacters[i];
        }
        if (gLinkSioStatus & 1) {
            union LinkPacketBlock *recv = &gLinkSioInbox[0];
            if (playerIndex <= 1U) {
                if (recv->handshake.packetId == 0x6603 || recv->handshake.packetId == 0x6604 || recv->handshake.packetId == 0x6606) {
                    if (recv->handshake.packetId == 0x6604) {
                        result = 1;
                    }
                    if (recv->handshake.packetId == 0x6606) {
                        result = 2;
                    }
                }
            } else if ((u8)(playerIndex - 2) <= 1U) {
                recv = &gLinkSioInbox[playerIndex & 1];
                if (recv->handshake.packetId == 0x6607 || recv->handshake.packetId == 0x6608 || recv->handshake.packetId == 0x660A) {
                    result = 2;
                } else {
                    result = 1;
                }
            }
        }
        if (playerIndex <= 1U) {
            MpLobby_SetPacketSlotConfirm((u8)cursorChar);
        } else {
            MpLobby_SetPacketSlotConfirm(0xFF);
        }
        if (playerIndex == 1) {
            return (result == 2) ? 2 : 0;
        } else if (playerIndex == 2) {
            return result;
        } else if (playerIndex == 3) {
            if (result == 2) {
                return 2;
            }
            {
                union LinkPacketBlock *recv1 = &gLinkSioInbox[1];
                if (recv1->handshake.packetId == 0x6604 || recv1->handshake.packetId == 0x6606) {
                    return 1;
                }
                return 0;
            }
        }
        return result;
    }
}

s16 MpLobby_PollReadySignal(void)
{
    s16 result = 0;
    s16 linkStatus;

    gStageData.playerIndex = SIO_MULTI_CNT->id;
    linkStatus = MpLobby_CheckLink();
    if (linkStatus < 0) {
        return linkStatus;
    }
    if ((gLinkSioStatus & 1) && (gLinkSioInbox[0].handshake.packetId == 0x6606)) {
        result = 1;
    }
    MpLobby_SetPacketReady();
    return result;
}

// TODO: Fake-match
s16 MpLobby_PollTeamPartner(u8 cursorChar)
{
    u8 slotMask = gMpLinkSyncSession.connectedMask;
    u8 playerIndex = gStageData.playerIndex;
    s16 linkStatus = MpLobby_CheckLink();

    if (linkStatus < 0) {
        return linkStatus;
    }
    {
        union LinkPacketBlock *send = &gLinkSioOutbox;
        u8 effectiveSlot;
        if (playerIndex <= 1 && !((4 << playerIndex) & slotMask)) {
            effectiveSlot = playerIndex + 2;
            send->menuChoice.slotCharacters[effectiveSlot] = cursorChar;
        } else {
            effectiveSlot = playerIndex;
        }
        send->handshake.payloadWords[2] = 0;
        send->handshake.payloadWords[2] |= MpLobby_ResolveSlotClaims();
        send->handshake.payloadWords[2] |= MpLobby_ResolveSlotReleases();
        MpLobby_SetPacketTeamConfirm(cursorChar);
        if (slotMask == 3 || slotMask == 7 || slotMask == 0xF) {
            if (playerIndex <= 1 && effectiveSlot != playerIndex) {
                s32 bit;
                union LinkPacketBlock *recv;
                if (effectiveSlot == 2) {
                    bit = (slotMask >> 3) & 1;
                    recv = &gLinkSioInbox[1];
                } else {
                    bit = (slotMask >> 2) & 1;
                    recv = &gLinkSioInbox[0];
                }
                if (bit != 0) {
                    recv += 2;
                }
                if (recv->handshake.packetId == 0x6608 || recv->handshake.packetId == 0x660B) {
                    return 1;
                }
            } else {
                union LinkPacketBlock *recv = &gLinkSioInbox[3];
                u16 rxPacketId;
                if (effectiveSlot == 0) {
                    recv -= 1;
                }
                rxPacketId = recv->handshake.packetId;
                if (rxPacketId == 0x660B) {
                    union LinkPacketBlock *recv2 = &gLinkSioInbox[1];
                    if ((slotMask >> 3) & 1) {
                        recv2 += 2;
                    }
                    if (recv2->handshake.packetId == rxPacketId) {
                        return 1;
                    }
                }
            }
        }
        return 0;
    }
}

s16 MpLobby_SendTeamRelease(u8 cursorChar)
{
    u32 playerIndex = gStageData.playerIndex = SIO_MULTI_CNT->id;
    s16 linkStatus;

    if (playerIndex <= 1) {
        playerIndex += 2;
    }
    linkStatus = MpLobby_CheckLink();
    if (linkStatus < 0) {
        return linkStatus;
    }
    {
        union LinkPacketBlock *send = &gLinkSioOutbox;
        send->menuChoice.slotCharacters[playerIndex] |= 0xFF;
        send->handshake.payloadWords[2] = 0;
        send->handshake.payloadWords[2] |= MpLobby_ResolveSlotClaims();
        send->handshake.payloadWords[2] |= MpLobby_ResolveSlotReleases();
        MpLobby_SetPacketTeamRelease(cursorChar);
        return 1;
    }
}

s16 MpLobby_ClientPollTeamSlots(u8 cursorChar)
{
    u8 playerIndex = gStageData.playerIndex;
    union LinkPacketBlock *send = &gLinkSioOutbox;
    s16 linkStatus = MpLobby_CheckLink();
    s16 i;

    if (linkStatus < 0) {
        return linkStatus;
    }
    if (gLinkSioStatus & 1) {
        union LinkPacketBlock *recv = &gLinkSioInbox[0];
        if (recv->handshake.packetId == 0x6607 || recv->handshake.packetId == 0x6608) {
            for (i = 0; i < 4; i++) {
                gLinkLobbyPeerCharacters[i] = recv->menuChoice.slotCharacters[i];
            }
            if (!((recv->handshake.payloadWords[2] >> playerIndex) & 1) && (recv->handshake.payloadWords[2] & (0x10 << playerIndex))) {
                send->menuChoice.slotCharacters[playerIndex] = 0xFF;
                return 2;
            }
        }
    }
    MpLobby_SetPacketTeamSelect(cursorChar);
    return 0;
}

s16 MpLobby_ClientConfirmTeamSlot(u16 cursorChar)
{
    s16 result = 0;
    u32 playerIndex = gStageData.playerIndex = SIO_MULTI_CNT->id;
    s16 linkStatus;
    s16 i;

    if (playerIndex <= 1) {
        playerIndex += 2;
    }
    linkStatus = MpLobby_CheckLink();
    if (linkStatus < 0) {
        return linkStatus;
    }
    {
        union LinkPacketBlock *send = &gLinkSioOutbox;
        if (gLinkSioStatus & 1) {
            union LinkPacketBlock *recv = &gLinkSioInbox[0];
            if (recv->handshake.packetId == 0x6607 || recv->handshake.packetId == 0x6608) {
                for (i = 0; i < 4; i++) {
                    send->menuChoice.slotCharacters[i] = gLinkLobbyPeerCharacters[i];
                }
                if (!((recv->handshake.payloadWords[2] >> playerIndex) & 1) && (recv->handshake.payloadWords[2] & (0x10 << playerIndex))) {
                    send->menuChoice.slotCharacters[playerIndex] = 0xFF;
                    return 2;
                }
                result = 1;
            }
        }
        MpLobby_SetPacketTeamRelay((u8)cursorChar);
        return result;
    }
}

// TODO: Fake-match
s16 MpLobby_PollTeamConfirm(u8 cursorChar)
{
    u8 slotMask = gMpLinkSyncSession.connectedMask;
    s16 result = 0;
    u32 playerIndex = gStageData.playerIndex = SIO_MULTI_CNT->id;
    s16 linkStatus = MpLobby_CheckLink();

    if (linkStatus < 0) {
        return linkStatus;
    }
    {
        u8 effectiveSlot;
        if (playerIndex <= 1 && !((4 << playerIndex) & slotMask)) {
            effectiveSlot = playerIndex + 2;
        } else {
            effectiveSlot = playerIndex;
        }
        if (gLinkSioStatus & 1) {
            if (effectiveSlot == 2 || effectiveSlot == 3) {
                union LinkPacketBlock *recv;
                u16 rxPacketId;
                if (effectiveSlot == 3) {
                    recv = &gLinkSioInbox[2];
                    if (playerIndex <= 1 && !(slotMask & (4 << playerIndex))) {
                        recv -= 2;
                    }
                } else if (playerIndex <= 1 && !((4 << playerIndex) & slotMask)) {
                    recv = &gLinkSioInbox[1];
                } else {
                    s32 bit = (slotMask >> 3) & 1;
                    recv = &gLinkSioInbox[3];
                    if (!bit) {
                        recv -= 2;
                    }
                }
                rxPacketId = recv->handshake.packetId;
                if (rxPacketId == 0x6607 || rxPacketId == 0x6608 || rxPacketId == 0x660B || rxPacketId == 0x660A) {
                    if (rxPacketId == 0x6608 || rxPacketId == 0x660B) {
                        result = 1;
                    }
                }
            } else {
                union LinkPacketBlock *recv2;
                if (playerIndex == 0) {
                    recv2 = &gLinkSioInbox[2];
                    if (recv2->handshake.packetId == 0x660B) {
                        result = 1;
                    }
                } else if (playerIndex == 1) {
                    recv2 = &gLinkSioInbox[3];
                    if (recv2->handshake.packetId == 0x660B) {
                        result = 1;
                    }
                }
            }
        }
        MpLobby_SetPacketTeamConfirm(cursorChar);
        return result;
    }
}

s16 MpLobby_ClientPollTeamResult(u16 cursorChar)
{
    s16 result = 0;
    u8 playerIndex = gStageData.playerIndex = SIO_MULTI_CNT->id;
    s16 linkStatus = MpLobby_CheckLink();
    s16 i;

    if (linkStatus < 0) {
        return linkStatus;
    }
    if (playerIndex <= 1) {
        playerIndex += 2;
    }
    {
        union LinkPacketBlock *send = &gLinkSioOutbox;
        if (gLinkSioStatus & 1) {
            union LinkPacketBlock *recv = &gLinkSioInbox[0];
            if (recv->handshake.packetId == 0x6607 || recv->handshake.packetId == 0x6608) {
                for (i = 0; i < 4; i++) {
                    u8 *peerCharacters = gLinkLobbyPeerCharacters;
                    u8 *sendSlotCharacters = send->menuChoice.slotCharacters;
                    u8 *recvUnkF = recv->menuChoice.slotCharacters;
                    u32 mask = 0xFF;
                    u8 *dst = &peerCharacters[i];
                    u8 *dst2 = &sendSlotCharacters[i];
                    u8 *src = &recvUnkF[i];
                    *dst2 = *src;
                    *dst = mask & *src;
                }
                if (recv->handshake.payloadWords[2] & (0x100 << playerIndex)) {
                    result = 1;
                } else if (recv->handshake.payloadWords[2] & (0x1000 << playerIndex)) {
                    result = 2;
                }
            }
        }
        MpLobby_SetPacketTeamRelease((u8)cursorChar);
        return result;
    }
}

s16 MpLobby_ClientPollCharLockReq(void)
{
    s16 result = 0;
    s16 linkStatus;
    s16 i;

    gStageData.playerIndex = SIO_MULTI_CNT->id;
    linkStatus = MpLobby_CheckLink();
    if (linkStatus < 0) {
        return linkStatus;
    }
    if (gLinkSioStatus & 1) {
        union LinkPacketBlock *recv = &gLinkSioInbox[0];
        if (recv->handshake.packetId == 0x660A) {
            for (i = 0; i < 4; i++) {
                gLinkLobbyPeerCharacters[i] = recv->menuChoice.slotCharacters[i];
            }
            result = 1;
        }
    }
    MpLobby_SetPacketCharLockReq();
    return result;
}

s16 MpLobby_HostPollCharLockDone(void)
{
    u8 slotMask = gMpLinkSyncSession.connectedMask;
    s16 linkStatus = MpLobby_CheckLink();
    s16 i;

    if (linkStatus < 0) {
        return linkStatus;
    }
    MpLobby_SetPacketCharLockDone();
    if (slotMask != 3 && slotMask != 7 && slotMask != 0xF) {
        return 0;
    }
    for (i = 0; i < 4; i++) {
        if ((slotMask >> i) & 1) {
            union LinkPacketBlock *recv = &gLinkSioInbox[i];
            if (recv->handshake.packetId != 0x660C) {
                return 0;
            }
        }
    }
    return 1;
}

s16 MpLobby_ClientPollCharLock(void)
{
    s16 linkStatus;
    u8 i;

    gStageData.playerIndex = SIO_MULTI_CNT->id;
    linkStatus = MpLobby_CheckLink();
    if (linkStatus < 0) {
        return linkStatus;
    }
    MpLobby_SetPacketCharLock();
    if (gLinkSioStatus & 1) {
        union LinkPacketBlock *recv = &gLinkSioInbox[0];
        if (recv->handshake.packetId == 0x660B || recv->handshake.packetId == 0x660C) {
            MpLinkSession *lobbyState = &gMpLinkSyncSession;
            lobbyState->slotCharacters[0] = recv->handshake.slot0Character;
            lobbyState->slotCharacters[1] = recv->playerState.speedOrPauseOwner;
            lobbyState->slotCharacters[2] = recv->playerState.groundAngle;
            lobbyState->slotCharacters[3] = recv->playerState.eventHeader;
            for (i = 0; i <= 3; i++) {
                if (gMpLinkSyncSession.slotCharacters[i] > 4) {
                    return 0;
                }
            }
            return 1;
        }
    }
    return 0;
}

s16 MpLobby_HostSendStageChoice(u8 stageChoice)
{
    MpLinkSession *lobbyState = &gMpLinkSyncSession;
    u8 slotMask = lobbyState->connectedMask;
    s16 linkStatus = MpLobby_CheckLink();
    s16 i;

    if (linkStatus < 0) {
        return linkStatus;
    }
    lobbyState->syncedLevelId = stageChoice;
    MpLobby_SetPacketStageChoice(stageChoice);
    for (i = 0; i < 4; i++) {
        if ((slotMask >> i) & 1) {
            union LinkPacketBlock *recv = &gLinkSioInbox[i];
            if (recv->handshake.packetId != 0x660E) {
                return 0;
            }
        }
    }
    return 1;
}

s16 MpLobby_HostClearStageChoice(void)
{
    MpLinkSession *lobbyState = &gMpLinkSyncSession;
    u8 slotMask = lobbyState->connectedMask;
    s16 linkStatus = MpLobby_CheckLink();
    s16 i;

    if (linkStatus < 0) {
        return linkStatus;
    }
    lobbyState->syncedLevelId = 0;
    MpLobby_SetPacketStageChoice(0);
    for (i = 0; i < 4; i++) {
        if ((slotMask >> i) & 1) {
            union LinkPacketBlock *recv = &gLinkSioInbox[i];
            if (recv->handshake.packetId != 0x660D) {
                return 0;
            }
        }
    }
    return 1;
}

s16 MpLobby_HostConfirmStageChoice(void)
{
    MpLinkSession *lobbyState = &gMpLinkSyncSession;
    u8 slotMask = lobbyState->connectedMask;
    s16 linkStatus = MpLobby_CheckLink();
    s16 i;

    if (linkStatus < 0) {
        return linkStatus;
    }
    MpLobby_SetPacketStageConfirm(lobbyState->syncedLevelId);
    if (slotMask != 3 && slotMask != 7 && slotMask != 0xF) {
        return 0;
    }
    for (i = 0; i < 4; i++) {
        if ((slotMask >> i) & 1) {
            union LinkPacketBlock *recv = &gLinkSioInbox[i];
            u16 rxPacketId = recv->handshake.packetId;
            if (rxPacketId != 0x660E && rxPacketId != 0x6810) {
                return 0;
            }
        }
    }
    return 1;
}

s16 MpLobby_ClientPollStageChoice(void)
{
    s16 linkStatus = MpLobby_CheckLink();

    if (linkStatus < 0) {
        return linkStatus;
    }
    {
        MpLobby_SetPacketStageChoice(gMpLinkSyncSession.syncedLevelId);
        if (gLinkSioStatus & 1) {
            union LinkPacketBlock *recv = &gLinkSioInbox[0];
            if (recv->handshake.packetId == 0x660D || recv->handshake.packetId == 0x660E) {
                gMpLinkSyncSession.syncedLevelId = recv->menuChoice.stageChoiceBytes[0];
                if (recv->handshake.packetId == 0x660E) {
                    return 1;
                }
            }
        }
        return 0;
    }
}

s16 MpLobby_ClientPollStageConfirm(void)
{
    s16 linkStatus = MpLobby_CheckLink();

    if (linkStatus < 0) {
        return linkStatus;
    }
    {
        MpLobby_SetPacketStageConfirm(gMpLinkSyncSession.syncedLevelId);
        if (gLinkSioStatus & 1) {
            union LinkPacketBlock *recv = &gLinkSioInbox[0];
            u16 rxPacketId = recv->handshake.packetId;
            if (rxPacketId == 0x660E || rxPacketId > 0x680FU) {
                gMpLinkSyncSession.syncedLevelId = recv->menuChoice.stageChoiceBytes[0];
                if (rxPacketId == 0x660E) {
                    return 1;
                }
            }
        }
        return 0;
    }
}

s16 MpLobby_HostPollFinal(void)
{
    u8 slotMask = gMpLinkSyncSession.connectedMask;
    s16 linkStatus = MpLobby_CheckLink();
    s16 i;

    if (linkStatus < 0) {
        return linkStatus;
    }
    MpLobby_SetPacketFinal();
    if (slotMask != 3 && slotMask != 7 && slotMask != 0xF) {
        return 0;
    }
    for (i = 0; i < 4; i++) {
        if ((slotMask >> i) & 1) {
            union LinkPacketBlock *recv = &gLinkSioInbox[i];
            if (recv->handshake.packetId != 0x660F) {
                return 0;
            }
        }
    }
    return 1;
}

void MpLobby_FillNamePacket(void)
{
    union LinkPacketBlock *send = &gLinkSioOutbox;
    send->handshake.packetId = 0;
    send->handshake.connectedMask = 0;
    send->handshake.playerId = ACTIVE_SAVE_PTR->playerId;
    memcpy(send->handshake.payloadWords, ACTIVE_SAVE_PTR->profileName, sizeof(ACTIVE_SAVE_PTR->profileName));
}

void MpLobby_SetPacketSlotConfirm(u8 cursorChar)
{
    union LinkPacketBlock *send = &gLinkSioOutbox;
    u32 playerIndex = gStageData.playerIndex = SIO_MULTI_CNT->id;

    send->handshake.packetId = 0x6604;
    send->handshake.slotIndex = playerIndex;
    if (playerIndex <= 1U) {
        send->menuChoice.slotCharacters[playerIndex] = gMpLinkSyncSession.slotCharacters[playerIndex];
    } else {
        send->menuChoice.slotCharacters[playerIndex] |= 0xFF;
    }
    send->menuChoice.cursorCharacter = cursorChar;
}

void MpLobby_SetPacketReady(void)
{
    union LinkPacketBlock *send = &gLinkSioOutbox;
    u32 playerIndex = gStageData.playerIndex = SIO_MULTI_CNT->id;

    send->handshake.slotIndex = playerIndex;
    send->handshake.packetId = 0x6606;
    send->handshake.slot0Character = gMpLinkSyncSession.slotCharacters[0];
    send->playerState.speedOrPauseOwner = gMpLinkSyncSession.slotCharacters[1];
}

void MpLobby_SetPacketTeamSelect(u8 cursorChar)
{
    union LinkPacketBlock *send = &gLinkSioOutbox;
    u32 playerIndex = gStageData.playerIndex = SIO_MULTI_CNT->id;

    send->handshake.slot0Character = gMpLinkSyncSession.slotCharacters[0];
    send->playerState.speedOrPauseOwner = gMpLinkSyncSession.slotCharacters[1];
    if (playerIndex <= 1U) {
        playerIndex += 2;
    }
    send->menuChoice.slotCharacters[playerIndex] |= 0xFF;
    send->handshake.packetId = 0x6607;
    send->handshake.slotIndex = playerIndex;
    send->menuChoice.cursorCharacter = cursorChar;
}

void MpLobby_SetPacketTeamRelay(u8 cursorChar)
{
    union LinkPacketBlock *send = &gLinkSioOutbox;
    u32 playerIndex = gStageData.playerIndex = SIO_MULTI_CNT->id;
    u8 i;

    if (playerIndex <= 1U && !(gMpLinkSyncSession.connectedMask & (4 << playerIndex))) {
        playerIndex += 2;
    }
    send->handshake.packetId = 0x6607;
    send->handshake.slotIndex = playerIndex;
    for (i = 0; i <= 3; i++) {
        send->menuChoice.slotCharacters[i] = gLinkLobbyPeerCharacters[i];
    }
    send->menuChoice.cursorCharacter = cursorChar;
}

void MpLobby_SetPacketTeamConfirm(u8 cursorChar)
{
    union LinkPacketBlock *send = &gLinkSioOutbox;
    u32 playerIndex = gStageData.playerIndex = SIO_MULTI_CNT->id;

    if (playerIndex <= 1U && !(gMpLinkSyncSession.connectedMask & (4 << playerIndex))) {
        playerIndex += 2;
    }
    send->handshake.packetId = 0x6608;
    send->handshake.slotIndex = playerIndex;
    if (playerIndex > 1U) {
        send->menuChoice.slotCharacters[playerIndex] = gMpLinkSyncSession.slotCharacters[playerIndex];
    }
    send->menuChoice.cursorCharacter = cursorChar;
}

s16 MpLobby_Open(void)
{
    u16 res = MpLobby_InitLink();

    MpLobby_FillNamePacket();
    gMpLinkSyncSession.connectedMask = 0;
    return (s16)res;
}

void MpLobby_BeginSlotSelect(void)
{
    MpLobby_SetPacketSlotInit();
}

s16 MpLobby_SendSlotRequest(u8 cursorChar)
{
    s16 linkStatus = MpLobby_CheckLink();

    if (linkStatus < 0) {
        return linkStatus;
    }
    {
        union LinkPacketBlock *send = &gLinkSioOutbox;
        send->handshake.payloadWords[2] = 0;
        send->handshake.payloadWords[2] |= MpLobby_ResolveSlotClaims();
        send->handshake.payloadWords[2] |= MpLobby_ResolveSlotReleases();
        MpLobby_SetPacketSlotRequest(cursorChar);
        return 0;
    }
}

s16 MpLobby_SendSlotRelease(u8 cursorChar)
{
    u8 playerIndex = gStageData.playerIndex;
    s16 linkStatus = MpLobby_CheckLink();

    if (linkStatus < 0) {
        return linkStatus;
    }
    {
        union LinkPacketBlock *send = &gLinkSioOutbox;
        send->menuChoice.slotCharacters[playerIndex] = 0xFF;
        send->handshake.payloadWords[2] = 0;
        send->handshake.payloadWords[2] |= MpLobby_ResolveSlotClaims();
        send->handshake.payloadWords[2] |= MpLobby_ResolveSlotReleases();
        MpLobby_SetPacketSlotRelease(cursorChar);
        return 1;
    }
}

s16 MpLobby_PollReadyEcho(void)
{
    u8 slotMask = gMpLinkSyncSession.connectedMask;
    s16 linkStatus = MpLobby_CheckLink();

    if (linkStatus < 0) {
        return linkStatus;
    }
    MpLobby_SetPacketReady();
    if (slotMask != 3 && slotMask != 7 && slotMask != 0xF) {
        return 0;
    } else {
        union LinkPacketBlock *recv = &gLinkSioInbox[1];
        gMpLinkSyncSession.slotCharacters[1] = recv->menuChoice.cursorCharacter;
        if (recv->handshake.packetId == 0x6606 || recv->handshake.packetId == 0x6607) {
            return 1;
        }
    }
    return 0;
}

void MpLobby_BeginTeamSelect(void)
{
    MpLobby_SetPacketSlotInit();
}

s16 MpLobby_SendTeamSelect(u8 cursorChar)
{
    s16 linkStatus = MpLobby_CheckLink();

    if (linkStatus < 0) {
        return linkStatus;
    }
    {
        union LinkPacketBlock *send = &gLinkSioOutbox;
        send->handshake.payloadWords[2] = 0;
        send->handshake.payloadWords[2] |= MpLobby_ResolveSlotClaims();
        send->handshake.payloadWords[2] |= MpLobby_ResolveSlotReleases();
        MpLobby_SetPacketTeamSelect(cursorChar);
        return 0;
    }
}

s16 MpLobby_PollCharLockReq(void)
{
    u8 slotMask = gMpLinkSyncSession.connectedMask;
    s16 linkStatus = MpLobby_CheckLink();

    if (linkStatus < 0) {
        return linkStatus;
    }
    MpLobby_SetPacketCharLockReq();
    if (slotMask == 3 || slotMask == 7 || slotMask == 0xF) {
        s32 bit = (slotMask >> 3) & 1;
        union LinkPacketBlock *recv = &gLinkSioInbox[1];
        if (bit) {
            recv += 2;
        }
        if (recv->handshake.packetId == 0x660A || recv->handshake.packetId == 0x660B) {
            return 1;
        }
    }
    return 0;
}

s16 MpLobby_SendCharLock(void)
{
    s16 linkStatus = MpLobby_CheckLink();

    if (linkStatus < 0) {
        return linkStatus;
    }
    MpLobby_SetPacketCharLock();
    return 0;
}

s16 MpLobby_PollCharLockDoneAck(void)
{
    s16 linkStatus;

    gStageData.playerIndex = SIO_MULTI_CNT->id;
    linkStatus = MpLobby_CheckLink();
    if (linkStatus < 0) {
        return linkStatus;
    }
    MpLobby_SetPacketCharLockDone();
    if ((gLinkSioStatus & 1) && (gLinkSioInbox[0].handshake.packetId == 0x660D)) {
        return 1;
    }
    return 0;
}

s16 MpLobby_PollStageChoiceAck(void)
{
    s16 linkStatus = MpLobby_CheckLink();

    if (linkStatus < 0) {
        return linkStatus;
    }
    MpLobby_SetPacketStageChoice(gMpLinkSyncSession.syncedLevelId);
    if ((gLinkSioStatus & 1) && (gLinkSioInbox[0].handshake.packetId == 0x660D)) {
        return 1;
    }
    return 0;
}

s16 MpLobby_PollFinalAck(void)
{
    s16 linkStatus = MpLobby_CheckLink();

    if (linkStatus < 0) {
        return linkStatus;
    }
    MpLobby_SetPacketFinal();
    if (gLinkSioInbox[0].handshake.packetId > 0x660FU) {
        return 1;
    }
    return 0;
}

void MpLobby_UpdateSlotMasks(void)
{
    union LinkPacketBlock *send = &gLinkSioOutbox;
    send->handshake.payloadWords[2] = 0;
    send->handshake.payloadWords[2] |= MpLobby_ResolveSlotClaims();
    send->handshake.payloadWords[2] |= MpLobby_ResolveSlotReleases();
}

void MpLobby_SetPacketNames(void)
{
    gLinkSioOutbox.handshake.packetId = 0x6601;
}

void MpLobby_SetPacketNamesAck(void)
{
    gLinkSioOutbox.handshake.packetId = 0x6602;
}

void MpLobby_SetPacketSlotInit(void)
{
    union LinkPacketBlock *send = &gLinkSioOutbox;
    send->handshake.packetId = 0x6603;
    send->handshake.slotIndex = 0;
    send->menuChoice.cursorCharacter = 0;
    send->position.worldY = 0;
    send->moveState.moveState = 0;
    send->handshake.payloadWords[2] = 0;
    send->handshake.slot0Character = 0xFF;
    send->playerState.speedOrPauseOwner = -1;
    send->playerState.groundAngle = -1;
    send->playerState.eventHeader = -1;
}

void MpLobby_SetPacketSlotRequest(u8 cursorChar)
{
    union LinkPacketBlock *send = &gLinkSioOutbox;
    u32 playerIndex = gStageData.playerIndex = SIO_MULTI_CNT->id;

    send->handshake.packetId = 0x6603;
    send->handshake.slotIndex = playerIndex;
    send->menuChoice.slotCharacters[playerIndex] = 0xFF;
    send->menuChoice.cursorCharacter = cursorChar;
}

void MpLobby_SetPacketSlotClaim(u8 cursorChar)
{
    union LinkPacketBlock *send = &gLinkSioOutbox;
    u32 playerIndex = gStageData.playerIndex = SIO_MULTI_CNT->id;

    send->handshake.packetId = 0x6603;
    send->handshake.slotIndex = playerIndex;
    send->menuChoice.slotCharacters[playerIndex] = gMpLinkSyncSession.slotCharacters[playerIndex];
    send->menuChoice.cursorCharacter = cursorChar;
}

void MpLobby_SetPacketSlotRelease(u8 cursorChar)
{
    union LinkPacketBlock *send = &gLinkSioOutbox;
    u32 playerIndex = gStageData.playerIndex = SIO_MULTI_CNT->id;

    send->handshake.packetId = 0x6605;
    send->handshake.slotIndex = playerIndex;
    send->menuChoice.cursorCharacter = cursorChar;
}

void MpLobby_SetPacketTeamRelease(u8 cursorChar)
{
    union LinkPacketBlock *send = &gLinkSioOutbox;
    u32 playerIndex = gStageData.playerIndex = SIO_MULTI_CNT->id;

    if (playerIndex <= 1U && !(gMpLinkSyncSession.connectedMask & (4 << playerIndex))) {
        playerIndex += 2;
    }
    send->handshake.packetId = 0x6605;
    send->handshake.slotIndex = playerIndex;
    send->menuChoice.cursorCharacter = cursorChar;
}

void MpLobby_SetPacketCharLockReq(void)
{
    union LinkPacketBlock *send = &gLinkSioOutbox;
    u32 playerIndex = gStageData.playerIndex = SIO_MULTI_CNT->id;

    send->handshake.slotIndex = playerIndex;
    send->handshake.packetId = 0x660A;
}

void MpLobby_SetPacketCharLock(void)
{
    gLinkSioOutbox.handshake.packetId = 0x660B;
}

void MpLobby_SetPacketCharLockDone(void)
{
    gLinkSioOutbox.handshake.packetId = 0x660C;
}

void MpLobby_SetPacketStageChoice(u8 stageChoice)
{
    union LinkPacketBlock *send = &gLinkSioOutbox;
    send->handshake.packetId = 0x660D;
    send->menuChoice.stageChoiceBytes[0] = stageChoice;
}

void MpLobby_SetPacketStageConfirm(u8 stageChoice)
{
    union LinkPacketBlock *send = &gLinkSioOutbox;
    send->handshake.packetId = 0x660E;
    send->menuChoice.stageChoiceBytes[0] = stageChoice;
}

void MpLobby_SetPacketFinal(void)
{
    gLinkSioOutbox.handshake.packetId = 0x660F;
}

s16 MpLobby_InitLink(void)
{
    s16 i;
    u32 flags;

    MpLobby_ResetLink();
    DmaFill32(3, 0, &gLinkSioOutbox, sizeof(gLinkSioOutbox));
    DmaFill32(3, 0, gLinkSioInbox, sizeof(gLinkSioInbox));
    DmaFill32(3, 0, &gMpLinkSyncSession, 4);

    for (i = 0; i < 4; i++) {
        gMpLinkSyncSession.slotCharacters[i] |= 0xFF;
        gMpLinkSyncSession.missedPollFrames[i] = 0;
    }
    LinkSio_Setup(0);
    flags = LinkSio_Poll(&gLinkSioOutbox, gLinkSioInbox, 0);
    gLinkSioStatus = flags;
    gStageData.playerIndex = SIO_MULTI_CNT->id;
    gLinkSioActive = 1;
    if (flags & 0x80) {
        LinkSio_ArmParentSend();
    }
    return gStageData.playerIndex;
}

s16 MpLobby_UpdateLinkTimeouts(u8 playerIndex)
{
    MpLinkSession *strc = &gMpLinkSyncSession;
    s32 statusBit8 = 0;
    u8 slotMask;
    union LinkPacketBlock *recv;

    if (0x81 & gLinkSioStatus) {
        if (!(gLinkSioStatus & (1 << playerIndex))) {
            u8 val = ++strc->missedPollFrames[playerIndex];
            if (val > 0xB4U) {
                return -2;
            }
        } else {
            strc->missedPollFrames[playerIndex] = 0;
        }
    }
    if (0x100 & gLinkSioStatus) {
        statusBit8 = 1;
    }
    recv = gLinkSioInbox;
    slotMask = gMpLinkSyncSession.connectedMask;
    if ((0x1000 & gLinkSioStatus) || (statusBit8 != 0 && !(gLinkSioStatus & 1) && recv->handshake.packetId != 0)
        || (slotMask != 0 && slotMask != (gLinkSioStatus & 0xF))) {
        strc->missedPollFrames[6] += 1;
        if (strc->missedPollFrames[6] >= ((s8)strc->missedPollFrames[4] + 8)) {
            return -1;
        }
    } else {
        strc->missedPollFrames[6] = 0;
    }
    if ((s8)strc->missedPollFrames[4] > 0) {
        strc->missedPollFrames[4]--;
    } else if ((s8)strc->missedPollFrames[4] < 0) {
        strc->missedPollFrames[4]++;
    }
    return 0;
}

void LinkError_InitScene(void)
{
    LinkErrorScreen *strc90;
    BgLayerState *bg;

    gTilemapTable = (void *)kTilemapRegistry;
    gStageData.language = ACTIVE_SAVE_PTR->language;
    strc90 = TASK_PAYLOAD(Tasks_Spawn(LinkError_TaskWaitDismiss, sizeof(LinkErrorScreen), 0x2000U, 0U, NULL));
    strc90->framesLeft = 0x12C;
    gDisplayControl = 0x340;
    strc90->screenFader.windowId = 0;
    strc90->screenFader.flags = 2;
    strc90->screenFader.level = 0;
    strc90->screenFader.speed = 0x400;
    strc90->screenFader.blendCtrlValue = 0xFF;
    strc90->screenFader.blendAlphaValue = 0;
    ScreenFade_ApplyRegisters(&strc90->screenFader);
    gBgControlRegs[0] = 0x1F0D;
    gBgControlRegs[1] = 0x1708;
    gBgScrollShadow[0][0] = 0;
    gBgScrollShadow[0][1] = 0;
    gBgScrollShadow[1][0] = 0;
    gBgScrollShadow[1][1] = 0;
    bg = &strc90->bgMessage;
    bg->tileGfx.dstAddr = (void *)0x0600C000;
    bg->tileGfx.animId = 0;
    bg->vramMap = (u16 *)0x0600F800;
    bg->reserved18 = 0;
    bg->reserved1A = 0;
    bg->mapAssetId = 0x18A;
    bg->srcTileX = 0;
    bg->srcTileY = 0;
    bg->destTileX = 0;
    bg->destTileY = 0;
    bg->viewTilesX = 0x20;
    bg->viewTilesY = 0x20;
    bg->paletteOffset = 0;
    bg->flags = 0;
    BgLayer_RenderTilemap(bg);
    bg = &strc90->bgBackdrop;
    bg->tileGfx.dstAddr = (void *)0x06008000;
    bg->tileGfx.animId = 0;
    bg->vramMap = (u16 *)0x0600B800;
    bg->reserved18 = 0;
    bg->reserved1A = 0;
    bg->mapAssetId = gStageData.language + 0x183;
    bg->srcTileX = 0;
    bg->srcTileY = 0;
    bg->destTileX = 0;
    bg->destTileY = 0;
    bg->viewTilesX = 0x20;
    bg->viewTilesY = 0x20;
    bg->paletteOffset = 0;
    bg->flags = 0x11;
    BgLayer_RenderTilemap(bg);
    m4aMPlayAllStop();
    m4aSongNumStart(0x64U);
    gCoreFlags &= ~0x4000;
    gCoreFlags &= ~0x8000;
    m4aSoundVSyncOn();
    SaveGame_LoadFromFlash();
    gLinkSioActive = 0;
    LinkSio_Shutdown();
    LinkSio_Setup(0U);
}

void LinkError_TaskWaitDismiss(void)
{
    LinkErrorScreen *strc90 = TASK_PAYLOAD(gRunningTask);
    ScreenFadeState *fade = &strc90->screenFader;
    s32 framesLeft;

    if ((ScreenFade_Advance(fade) << 0x18) != 0) {
        framesLeft = strc90->framesLeft - 1;
        strc90->framesLeft = framesLeft;
        if (((3 & gKeysDown) != 0) || ((framesLeft << 0x10) == 0)) {
            fade->windowId = 0;
            fade->flags = 1;
            fade->level = 0;
            fade->speed = 0x400;
            fade->blendCtrlValue = 0xFF;
            fade->blendAlphaValue = 0;
            ScreenFade_ApplyRegisters(fade);
            gRunningTask->entryFn = LinkError_TaskFadeToTitle;
        }
    }
}

void MpLobby_ResetLink(void)
{
    gLinkSioActive = 0;
    LinkSio_Shutdown();
    LinkSio_Setup(0U);
}

s16 MpLobby_CheckLink(void)
{
    u32 id = SIO_MULTI_CNT->id;

    if (gStageData.playerIndex != id) {
        return -1;
    }
    return MpLobby_UpdateLinkTimeouts(gStageData.playerIndex);
}

void LinkError_Show(void)
{
    gCoreFlags &= 0xFFFFFBFF;
    Tasks_Spawn(LinkError_TaskSwitchScene, 0U, 0x2000U, 0U, NULL);
}

void MpLobby_SetLinkGraceFrames(u8 graceFrames)
{
    gMpLinkSyncSession.missedPollFrames[4] = graceFrames;
}

void LinkError_TaskSwitchScene(void)
{
    SceneSwitch_ResetToCallback(LinkError_InitScene, 0);
}

void LinkError_TaskFadeToTitle(void)
{
    LinkErrorScreen *strc90 = TASK_PAYLOAD(gRunningTask);
    if ((ScreenFade_Advance(&strc90->screenFader) << 0x18) != 0) {
        Game_StartTitle();
    }
}

// TODO: Fake-match
void MpLobby_ResetPacketState(void)
{
    s16 i;

    gMpLinkSyncEventQueue[0][0] = (gMpLinkSyncEventQueue[0][0] + 1) & 3;
    gMpLinkSyncEventQueue[0][1] = 0;
    for (i = 0; i < 8; i++) {
        gMpLinkSyncEventQueue[i][2] |= 0xFF;
    }
    for (i = 0; i < 4; i++) {
        gPlayers[i].identityBits.reserved2CBit3 = 0;
        gPlayers[i].identityBits.reserved2CBit4 = 0;
        gPlayers[i].identityBits.reserved2CBit5 = 1;
    }
    gLinkSioOutbox.playerState.eventHeader = 0xFF;
    for (i = 0; i < 4; i++) {
        union LinkPacketBlock *recv = &gLinkSioInbox[i];
        recv->playerState.eventHeader |= 0xFF;
    }
}
