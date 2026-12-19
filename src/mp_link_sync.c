#include "global.h"
#include "core.h"
#include "flags.h"
#include "multi_boot.h"
#include "multi_sio.h"
#define MpSync_QueueWarpRingEvent MpSync_QueueWarpRingEvent_hdr
#include "mp_link_sync.h"
#undef MpSync_QueueWarpRingEvent
#include "sio32_multi_load.h"
#include "bg_triangles.h"
#include "stage_entry.h"
#include "trig.h"
#include "lib/m4a/m4a.h"
#include "lib/m4a/m4a_internal.h"
#include "data/sprite_tables.h"
#include "game/game.h"
#include "game/save.h"
#include "game/screen_fade.h"
#include "game/sa3/stage/stage.h"
#include "game/shared/stage/camera.h"
#include "game/shared/stage/entity.h"
#include "game/shared/stage/player_callbacks.h"
#include "game/sa3/bosses/eggman_escape.h"
#include "game/interactables/bonus_game_ui.h"
#include "game/game_over.h"
#include "constants/animations.h"
#include "constants/songs.h"
#include "constants/zones.h"
#include "platform/shared/mod_sprites.h"
#include "platform/shared/mod_characters.h"
#include "constants/move_states.h"
#include "game/shared/stage/player.h"

typedef struct {
    u8 reserved0;
    u8 wins;
    u8 reserved2;
    u8 reserved3;
} SinglePakVsTally;

PACKED(MpSyncPairEvent, {
    u8 cmd;
    u16 valueA;
    u16 valueB;
});

PACKED(MpSyncOffsetEvent, {
    u8 cmd;
    s32 tableIndex;
});

PACKED(MpSyncBossEvent, {
    u8 cmd;
    u8 subCmd;
    u8 bossEventId;
    u16 bossEventArg;
});

typedef struct {
    u8 pad00[4];
    s8 *removedStateTable;
    s8 *claimStateTable;
} MpSyncEntityTables;

typedef struct {
    /* 0x00 */ u16 cmd;
    /* 0x02 */ u16 timer;
    /* 0x04 */ u16 x;
    /* 0x06 */ u16 y;
    /* 0x08 */ u32 moveState;
    /* 0x0C */ u16 animCode : 11;
    /* 0x0D */ u16 stateCode : 5;
    /* 0x0E */ u16 ringTotal : 10;
    /* 0x0F */ u16 shieldBits : 5;
    /* 0x0F */ u16 layer : 1;
    /* 0x10 */ u8 pauseOwnerMask;
    /* 0x11 */ u8 groundAngle;
    /* 0x12 */ u8 eventHeader;
    /* 0x13 */ u8 eventPayload;
    /* 0x14 */ u8 tailBytes[4];
} MpSyncPlayerPacket;

/* A linked player's animation travels as the slot of its own character that shows it (Step 3C3): each
 * side shows that slot of the player's character from its own definitions. */
#define SIO_ANIM_NO_SLOT 0x7FF /* the 11-bit field's "none of its slots": the animation is kept */

static u16 Sio_AnimToPacket(const PlayerActor *p)
{
    int slot = ModChar_PlayerSlotOfAnim(p, p->identityBits.animIndex);
    return (slot >= 0 && slot < SIO_ANIM_NO_SLOT) ? (u16)slot : SIO_ANIM_NO_SLOT;
}

static void Sio_AnimFromPacket(PlayerActor *p, u16 slot)
{
    s16 anim;
    u16 variant;
    if (slot != SIO_ANIM_NO_SLOT && ModChar_PlayerSlot(p, slot, &anim, &variant)) {
        p->identityBits.animIndex = anim;
    }
}

typedef struct {
    u8 pad00;
    u8 pad01;
    u16 nextMapIndex;
} MpSyncNextMapParams;

typedef struct {
    /* 0x00 */ ScreenFadeState screenFade;
    /* 0x0C */ BgLayerState bgBackdropLayer;
    /* 0x4C */ BgLayerState bgCaption;
    /* 0x8C */ SpriteInstance captionSprite;
    /* 0xB4 */ SpriteInstance digitGlyphSprite;
    /* 0xDC */ u8 playerCount;
    /* 0xDD */ u8 transferStarted;
    /* 0xDE */ u8 payloadIndex;
    /* 0xDF */ u8 linkStarted;
    /* 0xE0 */ void *imageStart;
    /* 0xE4 */ u32 imageSize;
    /* 0xE8 */ u32 bytesSent;
    /* 0xEC */ u32 segmentProgress;
    /* 0xF0 */ u16 bobPhase;
    /* 0xF2 */ u16 padF2;
} SinglePakTransferScreen; /* size: 0xF4 */

typedef struct {
    /* 0x000 */ BgLayerState bgPrimary;
    /* 0x040 */ BgLayerState bgSecondary;
    /* 0x080 */ SpriteInstanceHb2 roleLabelSprites[4];
    /* 0x140 */ SpriteInstance winDigitSprites[4][5];
    /* 0x460 */ SpriteInstance pressStartSprite;
    /* 0x488 */ s16 animTimer;
    /* 0x48A */ u8 isResultsMode;
    /* 0x48B */ u8 stageChoice;
    /* 0x48C */ u8 itemSetBit;
    /* 0x48D */ u8 characterChoice;
    /* 0x48E */ u8 startWarpIds[4];
    /* 0x492 */ u8 roleMask;
} SinglePakVsLobbyData; /* size: 0x494 */

extern SinglePakVsTally gVsRivalWinTally[4];
extern const u16 kSinglePakTransferTextAnims[6][3];
extern const u16 kSinglePakVsLobbyRowAnims[4];
extern TilemapAsset *kSinglePakVsLobbyTilemaps[];
extern u8 gMultiBootAssetBlock[0xA000];
extern u8 gMpLinkSyncEventQueue[8][5];

extern void LinkInit_ResetMultiSio(void);
extern void Game_StartMainMenu(s16 highlitButton, u8 entryMode);
extern s16 MpLobby_InitLink(void);
extern void MpLobby_ResetLink(void);
extern s16 MpLobby_CheckLink(void);
extern void LinkError_Show(void);
extern void StageEntry_StartMultiplayerLevel(s16 level);
extern void PlayerMp_RequestCharacterSelect(void);
extern void PauseMenu_Create(void);
extern void GameOver_Create(void);
extern void StageController_TaskVsResolveWinner(void);
extern s32 PlayerMp_IsInFreeState(PlayerActor *p);
extern void Rings_PlayPickupSound(void);
extern void StageStats_AddLives(u16 count);
extern void PlayerFx_SpawnRingGainEffect(PlayerActor *p);
extern void PlayerFx_ShowMpItemStatusIcon(PlayerActor *p);
extern void PlayerMp_StartTeleport(PlayerActor *p);

void MpSync_BuildSendPacket(PlayerActor *p);
void MpSync_UpdateStartBarrier(void);
s32 MpSync_HandleRemoteStageEvents(void);
void MpSync_BuildPausePacket(void);
void MpSync_QueueTeleportReadyReset(void);
void MpSync_QueueTeleportReady(void);
u16 MpSync_ApplyRemotePlayerPacket(u16 playerIdx);
void MpSync_QueueEvent(void *eventData);
void MpSync_DispatchRemoteEvent(s16 playerIdx);
void MpSync_QueueRingScatterEvent(u16 count, u16 extra);
void MpSync_QueueEntityRemovedEvent(s32 entityAddr);
void MpSync_QueueEntityClaimedEvent(EntityPlacement *entityAddr);
void MpSync_QueueWarpRingEvent(u8 level, u8 zone, u8 warpId);
void MpSync_QueueMapWarpEvent(u8 level, s8 zone, u8 warpId);
void MpSync_QueueRegroupEvent(u32 camX, u32 camY);
void MpSync_QueueCoopSyncEvent(void);
void MpSync_QueueRingGainEvent(u16 playerIndex, u16 amount);
void MpSync_QueueSlowItemEvent(u16 userIndex, u16 targetOwnTeam);
void MpSync_QueueSpeedupItemEvent(u16 userIndex, u16 targetOpponents);
void MpSync_QueueConfusionItemEvent(u16 userIndex, u16 targetOwnTeam);
void MpSync_QueueLivesSyncEvent(void);
void MpSync_QueueTeleportGoEvent(void);
void MpSync_QueueSetLivesEvent(u8 lives);
void MpSync_QueueTimerSyncEvent(void);
void MpSync_FillFinishPacket(void);
void MpSync_QueuePartnerDeathEvent(void);
void MpSync_ApplyNextMapIndex(MpSyncNextMapParams *params);
void MpSync_NoOpA(void);
void MpSync_NoOpB(void);
void MpSync_ApplyItemBoxResult(u16 itemCode, u16 playerIndex);
void SinglePakTransfer_Create(void);
void SinglePakTransfer_TaskCancel(void);
void SinglePakTransfer_TaskMultiBoot(void);
void SinglePakTransfer_TaskStartSegment(void);
void SinglePakTransfer_TaskSendSegment(void);
void SinglePakTransfer_TaskWaitClients(void);
void SinglePakTransfer_InitWaitSprites(SinglePakTransferScreen *data);
void SinglePakTransfer_InitWaitBackgrounds(SinglePakTransferScreen *data);
void SinglePakTransfer_InitProgressScreen(SinglePakTransferScreen *data);
void SinglePakTransfer_AnimateSprites(void);
void SinglePakTransfer_TaskFadeIn(void);
void SinglePakTransfer_TaskExitToMenu(void);
void SinglePakTransfer_TaskStartLink(void);
void SinglePakTransfer_TaskFinishSegment(void);
void SinglePakTransfer_TaskResumeLink(void);
void SinglePakTransfer_ReinitMultiSio(SinglePakTransferScreen *data);
s16 SinglePakTransfer_PollMultiBoot(void);
s8 SinglePakTransfer_CountPlayers(void);
void SinglePakTransfer_DrawPlayerCount(s16 playerCount);
s32 SinglePakTransfer_CheckClientAlive(void *unused, u16 clientIdx);
void SinglePakTransfer_UpdateProgressWindow(SinglePakTransferScreen *data);
void SinglePakVsLobby_InitSession(void);
void SinglePakVsLobby_EnterFromRom(void);
void SinglePakVsLobby_EnterFromMultiBoot(void);
void SinglePakVsLobby_Begin(void);
void SinglePakVsLobby_CreateTask(void);
void SinglePakVsLobby_CreateResultsTask(void);
void SinglePakVsLobby_TaskIntro(void);
void SinglePakVsLobby_TaskWaitStart(void);
void SinglePakVsLobby_TaskLaunchMatch(void);
void SinglePakVsLobby_InitGraphics(SinglePakVsLobbyData *data);
void SinglePakVsLobby_DrawRows(u8 drawSprites, u8 playerMask, s16 slideOffset);
void SinglePakVsLobby_UpdateRoleLabels(SinglePakVsLobbyData *data);
void SinglePakVsLobby_BeginConfirm(void);
s16 SinglePakVsLobby_IsAbortRequested(void);
u8 SinglePakVsLobby_BuildRoleMask(void);
void VsMosaic_TaskUpdate(void);
void VsMosaic_OnDestroy(TaskNode *t);

void MpSync_BuildSendPacket(PlayerActor *p)
{
    s32 y;
    s16 i;
    union LinkPacketBlock *send = &gLinkSioOutbox;

    if (ACTIVE_PLAY_MODE == PLAY_MODE_MP_ONE_CART && send->handshake.packetId == 0x600E) {
        return;
    }
    if (gStageData.stageState == STAGE_STATE_FROZEN) {
        MpSync_BuildPausePacket();
        return;
    }
    if (send->handshake.packetId == 0x68FC) {
        return;
    }
    if (gStageData.stageState == STAGE_STATE_FINISHED) {
        if (send->handshake.packetId != 0x68E0 && send->handshake.packetId != 0x68E8) {
            send->handshake.packetId = 0x68E0;
        }
    } else if (gStageData.stageState == STAGE_STATE_WARPING) {
        send->handshake.packetId = 0x68FA;
    } else if (gStageData.stageState == STAGE_STATE_INTRO) {
        send->handshake.packetId = 0x6801;
    } else if (gStageData.stageState == STAGE_STATE_WAIT_START) {
        send->handshake.packetId = 0x6802;
    } else if (gStageData.stageState == STAGE_STATE_GAME_OVER) {
        send->handshake.packetId = 0x68FE;
    } else {
        send->handshake.packetId = 0x6810;
    }

    send->playerState.x = gStageData.timer;
    send->position.worldX = (s32)p->qWorldX >> 8;
    y = p->qWorldY;
    if (y < 0) {
        y = 0;
    } else {
        y >>= 8;
    }
    send->position.worldY = y;
    send->moveState.moveState = p->moveState;
    ((MpSyncPlayerPacket *)send)->animCode = Sio_AnimToPacket(p);
    ((MpSyncPlayerPacket *)send)->stateCode = p->identityBits.animPattern;
    if (ACTIVE_PLAY_MODE != PLAY_MODE_MP_ONE_CART) {
        if (ACTIVE_PLAY_MODE == GAME_MODE_MP_STORY_COOP && gStageData.act == ACT_SLOT_BONUS_CAPSULE) {
            ((MpSyncPlayerPacket *)send)->ringTotal = gStageData.bonusCapsuleScore;
        } else {
            ((MpSyncPlayerPacket *)send)->ringTotal = gStageData.ringCount;
        }
    } else {
        ((MpSyncPlayerPacket *)send)->ringTotal = p->identityBits.animState;
    }
    ((MpSyncPlayerPacket *)send)->shieldBits = p->shieldFlags >> 4;
    ((MpSyncPlayerPacket *)send)->layer = p->layer & 1;
    send->playerState.speedOrPauseOwner = (u16)p->qSpeedGround >> 8;
    send->playerState.groundAngle = p->rotation;

    if (send->handshake.packetId == 0x68E0 || send->handshake.packetId == 0x68E8) {
        MpSync_FillFinishPacket();
        return;
    }

    if (gMpLinkSyncEventQueue[0][1] == 0) {
        if (gMpLinkSyncEventQueue[0][2] != 0xFF) {
            u8 next = (gMpLinkSyncEventQueue[0][0] + 1) & 3;
            gMpLinkSyncEventQueue[0][0] = next;
            send->playerState.eventHeader = (next << 6) | gMpLinkSyncEventQueue[0][2];
            send->playerState.eventPayload = gMpLinkSyncEventQueue[0][3];
            send->bytes[0x14] = gMpLinkSyncEventQueue[0][4];
            send->bytes[0x15] = gMpLinkSyncEventQueue[1][0];
            send->bytes[0x16] = gMpLinkSyncEventQueue[1][1];
            gMpLinkSyncEventQueue[0][1] = 6;
            for (i = 0; i <= 6; i++) {
                if (gMpLinkSyncEventQueue[i + 1][2] == 0xFF) {
                    gMpLinkSyncEventQueue[i][2] = 0xFF;
                    break;
                }
                gMpLinkSyncEventQueue[i][2] = gMpLinkSyncEventQueue[i + 1][2];
                gMpLinkSyncEventQueue[i][3] = gMpLinkSyncEventQueue[i + 1][3];
                gMpLinkSyncEventQueue[i][4] = gMpLinkSyncEventQueue[i + 1][4];
                gMpLinkSyncEventQueue[i + 1][0] = gMpLinkSyncEventQueue[i + 2][0];
                gMpLinkSyncEventQueue[i + 1][1] = gMpLinkSyncEventQueue[i + 2][1];
            }
            gMpLinkSyncEventQueue[7][2] = 0xFF;
            return;
        }
        send->playerState.eventHeader = 0xFF;
        return;
    }
    gMpLinkSyncEventQueue[0][1]--;
}

void MpSync_UpdateStartBarrier(void)
{
    if (gStageData.stageState == STAGE_STATE_WAIT_START) {
        if (gStageData.playerIndex == 0) {
            s16 i;
            for (i = 1; i < 4; i++) {
                if ((gMpLinkSyncSession.connectedMask >> i) & 1) {
                    union LinkPacketBlock *recv = &gLinkSioInbox[i];
                    if (recv->handshake.packetId != 0x6802) {
                        return;
                    }
                }
            }
            gStageData.stageState = STAGE_STATE_PLAYING;
        } else if (gLinkSioInbox[0].handshake.packetId == 0x6810) {
            gStageData.stageState = STAGE_STATE_PLAYING;
        }
    }
}

s32 MpSync_HandleRemoteStageEvents(void)
{
    PlayerActor *p = &gPlayers[gStageData.playerIndex];
    s16 i;
    StageSession *taskBase;

    if (MpLobby_CheckLink() != 0) {
        LinkError_Show();
        return -1;
    }

    i = 0;
    do {
        PlayerActor *pl = &gPlayers[i];
        if ((((u8 *)pl)[0x2B] & 0x1C) == 0xC) {
            union LinkPacketBlock *recv = &gLinkSioInbox[i];

            switch (recv->handshake.packetId) {
                case 0x6801:
                case 0x6802:
                case 0x68FF:
                    return 1;
                case 0x68FC:
                    PlayerMp_RequestCharacterSelect();
                    return 1;
                case 0x68E0:
                    if (gStageData.stageState <= 1) {
                        return 0;
                    }
                    if (gStageData.stageState <= 4) {
                        gStageData.stageState = STAGE_STATE_FINISHED;
                        if (ACTIVE_PLAY_MODE == GAME_MODE_MP_MULTI_PACK) {
                            gStageData.vsOutcomes = recv->playerState.eventHeader;
                            gStageData.stageClock = recv->stageOutcome.stageTimer;
                            taskBase = &gStageData;
                            goto set_task90;
                        } else {
                            gStageData.stageClock = recv->stageOutcome.stageTimer;
                            p->qSpeedGround = 0;
                            if (gStageData.act == 7) {
                                Player_EnterGoalRunOffRight(p);
                            } else {
                                Player_EnterGoalReachedRemote(p);
                            }
                        }
                        return 1;
                    }
                    if (gStageData.stageState == STAGE_STATE_FINISHED) {
                        gStageData.stageClock = recv->stageOutcome.stageTimer;
                    }
                    break;
                case 0x6:
                    if (gStageData.stageState > 1) {
                        return 1;
                    }
                    return 0;
                case 0x68E8:
                    gStageData.vsOutcomes = recv->playerState.eventHeader;
                    taskBase = &gStageData;
set_task90:
                    taskBase->taskStageController->entryFn = StageController_TaskVsResolveWinner;
                    return 1;
                case 0x68D0:
                    if (gStageData.stageState == STAGE_STATE_PLAYING) {
                        if (gStageData.pauseOwnerMask == 0) {
                            gStageData.pauseOwnerMask = recv->playerState.speedOrPauseOwner;
                            PauseMenu_Create();
                        } else {
                            if (gStageData.pauseOwnerMask > recv->playerState.speedOrPauseOwner && recv->playerState.speedOrPauseOwner != 0) {
                                gStageData.pauseOwnerMask = recv->playerState.speedOrPauseOwner;
                            }
                        }
                    }
                    if (recv->playerState.eventHeader == 0xFF) {
                        gStageData.stageClock = recv->playerState.eventPayload | (recv->bytes[0x14] << 8);
                    }
                    break;
                case 0x68D1:
                    if (recv->playerState.eventHeader == 0xFF) {
                        gStageData.stageClock = recv->playerState.eventPayload | (recv->bytes[0x14] << 8);
                    }
                    break;
                case 0x68FE:
                    if (gStageData.stageState != STAGE_STATE_GAME_OVER) {
                        GameOver_Create();
                        PlayerState_AssignHandler(p, PlayerState_Halted);
                    }
                    return 1;
                case 0x68FA:
                    if ((u8)(gStageData.stageState - 3) <= 1) {
                        p->qSpeedGround = 0;
                        gStageData.stageState = STAGE_STATE_WARPING;
                        p->moveState &= ~MOVE_FLAG_OBJECT_CONTROLLED;
                        PlayerState_AssignHandler(p, PlayerState_AwaitStageExit);
                    }
                    return 1;
            }

            if (ACTIVE_PLAY_MODE == GAME_MODE_MP_STORY_COOP && (recv->moveState.moveState & 0x100)) {
                return 1;
            }
        }
    } while (++i <= 3);

    return 0;
}

void MpSync_BuildPausePacket(void)
{
    PlayerActor *p = &gPlayers[gStageData.playerIndex];
    MpSyncPlayerPacket *send = (MpSyncPlayerPacket *)&gLinkSioOutbox;

    if (gStageData.pauseOwnerMask == (1 << gStageData.playerIndex)) {
        send->cmd = 0x68D0;
    } else {
        send->cmd = 0x68D1;
    }
    send->timer = gStageData.timer;
    send->x = (s32)p->qWorldX >> 8;
    send->y = (s32)p->qWorldY >> 8;
    send->moveState = p->moveState;
    send->animCode = Sio_AnimToPacket(p);
    send->stateCode = p->identityBits.animPattern;
    send->ringTotal = gStageData.ringCount;
    send->shieldBits = 0;
    send->pauseOwnerMask = gStageData.pauseOwnerMask;
    send->groundAngle = p->rotation;
    if (send->eventHeader == 0xFF) {
        send->eventPayload = gStageData.stageClock;
        send->tailBytes[0] = (u16)gStageData.stageClock >> 8;
    }
}

void MpSync_QueueTeleportReadyReset(void)
{
    u8 event[4];
    PlayerActor *p = &gPlayers[gStageData.playerIndex];
    u8 res = PlayerMp_IsInFreeState(p);

    event[0] = 0x38;
    event[1] = 0x22;
    event[2] = res;
    event[3] = p->layer;
    gMpLinkSyncSession.teleportFlagBits &= ~(1 << (gStageData.playerIndex + 4));
    gMpLinkSyncSession.teleportFlagBits |= (res << (gStageData.playerIndex + 4));
    MpSync_QueueEvent(event);
}

void MpSync_QueueTeleportReady(void)
{
    u8 event[4];
    PlayerActor *p = &gPlayers[gStageData.playerIndex];
    u8 res = PlayerMp_IsInFreeState(p);

    event[0] = 0x38;
    event[1] = 0xB;
    event[2] = res;
    event[3] = p->layer;
    gMpLinkSyncSession.teleportFlagBits &= ~(1 << (gStageData.playerIndex + 4));
    gMpLinkSyncSession.teleportFlagBits |= (res << (gStageData.playerIndex + 4));
    MpSync_QueueEvent(event);
}

u16 MpSync_ApplyRemotePlayerPacket(u16 playerIdx)
{
    s16 idx = playerIdx;
    union LinkPacketBlock *recv = &gLinkSioInbox[idx];
    PlayerActor *p = &gPlayers[idx];
    PlayerActor *self = &gPlayers[gStageData.playerIndex];

    if ((recv->handshake.packetId & 0xFF00) == 0x6800) {
        s32 dx, dy;
        s32 absX, absY;
        s32 speed;

        if (idx == 0 && gStageData.playerIndex != 0) {
            gStageData.timer = (u16)recv->playerState.x;
        }
        dx = (recv->position.worldX << 8) - p->qWorldX;
        p->qSpeedAirX = dx;
        dy = (recv->position.worldY << 8) - p->qWorldY;
        p->qSpeedAirY = dy;
        absX = p->qSpeedAirX;
        if (absX < 0) {
            absX = -absX;
        }
        absY = p->qSpeedAirY;
        if (absY < 0) {
            absY = -absY;
        }
        speed = dx;
        if (absX < absY) {
            speed = dy;
        }
        p->qSpeedGround = speed;
        if ((s16)speed == 0) {
            p->qSpeedGround = 0x10;
        }
        p->qWorldX = recv->position.worldX << 8;
        p->qWorldY = recv->position.worldY << 8;
        p->identityBits.animState = PAS_RESET;
        Sio_AnimFromPacket(p, ((MpSyncPlayerPacket *)recv)->animCode);
        p->identityBits.animPattern = ((MpSyncPlayerPacket *)recv)->stateCode;
        p->rotation = recv->playerState.groundAngle;
        p->qSpeedGround = recv->playerState.speedOrPauseOwner << 8;
        p->moveState = recv->moveState.moveState;
        p->shieldFlags = (p->shieldFlags & 0xF) | (((MpSyncPlayerPacket *)recv)->shieldBits * 0x10);
        p->layer = ((MpSyncPlayerPacket *)recv)->layer;

        if (ACTIVE_PLAY_MODE != PLAY_MODE_MP_ONE_CART) {
            if (ACTIVE_PLAY_MODE == GAME_MODE_MP_STORY_COOP && gStageData.act == ACT_SLOT_BONUS_CAPSULE) {
                if (gStageData.bonusCapsuleScore < ((MpSyncPlayerPacket *)recv)->ringTotal) {
                    gStageData.bonusCapsuleScore = ((MpSyncPlayerPacket *)recv)->ringTotal;
                }
            } else if (gStageData.zone == 8) {
                s16 idx2 = playerIdx;
                if (idx2 == 0) {
                    if (gStageData.ringCount < ((MpSyncPlayerPacket *)recv)->ringTotal) {
                        Rings_PlayPickupSound();
                    }
                    gStageData.ringCount = ((MpSyncPlayerPacket *)recv)->ringTotal;
                }
            } else if (self == p || self == &gPlayers[p->identityBits.partnerIndex]) {
                if (gStageData.stageState != STAGE_STATE_INTRO && gStageData.ringCount < ((MpSyncPlayerPacket *)recv)->ringTotal && gStageData.ringSyncCooldown == 0) {
                    u16 oldRings = gStageData.ringCount;
                    Rings_PlayPickupSound();
                    gStageData.ringCount = ((MpSyncPlayerPacket *)recv)->ringTotal;
                    if (gStageData.mapId != 0x48) {
                        if (Div(gStageData.ringCount, 100) != Div(oldRings, 100) && ACTIVE_PLAY_MODE == GAME_MODE_MP_STORY_COOP) {
                            StageStats_AddLives(1);
                        }
                    }
                }
            }
        } else {
            p->identityBits.animState = ((MpSyncPlayerPacket *)recv)->ringTotal;
        }
        MpSync_DispatchRemoteEvent((s16)playerIdx);
    }

    return recv->handshake.packetId;
}

void MpSync_QueueEvent(void *eventData)
{
    u8 *src = eventData;
    s16 i = 0;

    do {
        if (gMpLinkSyncEventQueue[i][2] == 0xFF) {
            gMpLinkSyncEventQueue[i][2] = src[0];
            gMpLinkSyncEventQueue[i][3] = src[1];
            gMpLinkSyncEventQueue[i][4] = src[2];
            gMpLinkSyncEventQueue[i + 1][0] = src[3];
            gMpLinkSyncEventQueue[i + 1][1] = src[4];
            return;
        }
    } while (++i <= 7);
}

// TODO: Fake-match
void MpSync_DispatchRemoteEvent(s16 playerIdx)
{
    union {
        u8 eventBytes[5];
        MpSyncPairEvent pairView;
    } outEvent;
    u16 idx = playerIdx;
    union LinkPacketBlock *recv = &gLinkSioInbox[(s16)idx];
    PlayerActor *p = &gPlayers[(s16)idx];
    u8 eventByte = recv->playerState.eventHeader;
    u32 bits67;
    u32 cmd;
    u32 bits02;
    u8 subcmd;

    if (eventByte == 0xFF) {
        return;
    }

    bits67 = eventByte >> 6;
    cmd = eventByte & 0x38;
    bits02 = eventByte & 7;
    subcmd = recv->playerState.eventPayload;
    if (bits67 == (((u8)(((u8 *)p)[0x2C] << 2)) >> 5)) {
        return;
    }

    switch (cmd) {
        case 0:
            return;
        case 0x8:
            RingBurst_ScatterFromPlayer(p, (s16)(recv->playerState.eventPayload | (recv->bytes[0x14] << 8)));
            {
                u32 partner = p->identityBits.partnerIndex;
                if (partner == gStageData.playerIndex) {
                    PlayerActor *partnerP = &gPlayers[partner];
                    s16 inv = partnerP->hurtGraceFrames + 0x3C;
                    partnerP->hurtGraceFrames = inv;
                    if (inv > 0x78) {
                        partnerP->hurtGraceFrames = 0x78;
                    }
                }
            }
            break;
        case 0x18: {
            MpSyncEntityTables *mgr = TASK_PAYLOAD(gStageData.entitiesTask);
            s32 offset = recv->playerState.eventPayload | (recv->bytes[0x14] << 8) | (recv->bytes[0x15] << 16) | (recv->bytes[0x16] << 24);
            mgr->removedStateTable[offset] = -3;
        } break;
        case 0x20: {
            MpSyncEntityTables *mgr = TASK_PAYLOAD(gStageData.entitiesTask);
            if (gStageData.act == 9) {
                s32 offset = recv->playerState.eventPayload | (recv->bytes[0x14] << 8) | (recv->bytes[0x15] << 16) | (recv->bytes[0x16] << 24);
                if (mgr->claimStateTable[offset] != -2) {
                    gBonusGameDefeatedCount++;
                    m4aSongNumStart(SFX_POOF);
                }
            }
            {
                s32 offset = recv->playerState.eventPayload | (recv->bytes[0x14] << 8) | (recv->bytes[0x15] << 16) | (recv->bytes[0x16] << 24);
                mgr->claimStateTable[offset] = idx - 6;
            }
        } break;
        case 0x10:
            if (&gPlayers[gStageData.playerIndex] == &gPlayers[p->identityBits.partnerIndex]) {
                gStageData.lastCheckpointId = bits02;
                gStageData.checkpointTime = gStageData.stageClock;
                gStageData.spawnPosX = recv->playerState.eventPayload | (recv->bytes[0x14] << 8);
                gStageData.spawnPosY = recv->bytes[0x15] | (recv->bytes[0x16] << 8);
            }
            break;
        case 0x30: {
            PlayerActor *partnerP = &gPlayers[p->identityBits.partnerIndex];
            s32 camX = recv->playerState.eventPayload | (recv->bytes[0x14] << 8);
            s32 camY;
            u32 ms;
            gCameraState.x = camX;
            gCameraState.targetX = camX;
            camY = recv->bytes[0x15] | (recv->bytes[0x16] << 8);
            gCameraState.y = camY;
            gCameraState.targetY = camY;
            partnerP->qWorldX = ((recv->playerState.eventPayload | (recv->bytes[0x14] << 8)) + 0x78) << 8;
            partnerP->qWorldY = (((recv->bytes[0x15] | (recv->bytes[0x16] << 8)) - partnerP->spriteOffsetY) + 0x50) << 8;
            ms = partnerP->moveState & ~MOVE_FLAG_GRAVITY_FLIPPED;
            partnerP->moveState = ms;
            if ((ms & 0x100) == 0) {
                partnerP->layer = p->layer;
                partnerP->qSpeedAirX = 0x400;
                partnerP->qSpeedGround = 0x400;
                ms = partnerP->moveState & ~(MOVE_FLAG_OBJECT_CONTROLLED | MOVE_FLAG_ON_ENTITY);
                partnerP->moveState = ms;
                partnerP->touchedSprite = NULL;
                if (ms & 0x800000) {
                    PlayerTag_AbortCharge(partnerP);
                }
                if (!(partnerP->moveState & MOVE_FLAG_TAG_SUMMONED)) {
                    Player_EnterStateNow(partnerP, "shared.ground");
                }
            }
            gStageData.coopRegroupState = 2;
        } break;
        case 0x28:
            if (idx == 0 || gStageData.playerIndex == 0) {
                MpSync_ApplyItemBoxResult(recv->playerState.eventPayload | (recv->bytes[0x14] << 8), recv->bytes[0x15] | (recv->bytes[0x16] << 8));
                if (gStageData.playerIndex == 0) {
                    gStageData.itemBoxClaimed = 1;
                    outEvent.pairView.cmd = 0x28;
                    outEvent.pairView.valueA = recv->playerState.eventPayload | (recv->bytes[0x14] << 8);
                    outEvent.pairView.valueB = recv->bytes[0x15] | (recv->bytes[0x16] << 8);
                    MpSync_QueueEvent(&outEvent.pairView);
                }
            }
            break;
        case 0x38:
            switch (subcmd - 1) {
                case 0: {
                    PlayerActor *partnerP = &gPlayers[p->identityBits.partnerIndex];
                    PlayerStateFn cb;
                    gStageData.nextWarpId = recv->bytes[0x14];
                    gStageData.nextMapIndex = recv->bytes[0x15];
                    partnerP->moveState &= ~MOVE_FLAG_OBJECT_CONTROLLED;
                    if (recv->bytes[0x15] == 1) {
                        gStageData.zone = recv->bytes[0x16];
                        cb = PlayerGimmick_EnterFactoryRingWarp;
                    } else {
                        cb = PlayerGimmick_EnterWarpRing;
                    }
                    PlayerState_AssignHandler(partnerP, cb);
                    PlayerState_AssignHandler(p, cb);
                } break;
                case 31:
                    if (gStageData.warpId != recv->bytes[0x14] || gStageData.mapId != recv->bytes[0x15]
                        || gStageData.zone != recv->bytes[0x16]) {
                        gStageData.warpId = recv->bytes[0x14];
                        gStageData.mapId = recv->bytes[0x15];
                        gStageData.zone = recv->bytes[0x16];
                        StageController_DestroyPlayersAndCamera();
                        StageEntry_WarpToLevel(gStageData.mapId, gStageData.warpId);
                    }
                    break;
                case 4:
                    gStageData.coopSyncCounter = 1;
                    break;
                case 2: {
                    PlayerActor *partnerP = &gPlayers[p->identityBits.partnerIndex];
                    if (!(partnerP->moveState & MOVE_FLAG_DEAD)) {
                        Player_StartDeathWithLeader(partnerP);
                    }
                } break;
                case 6: {
                    s16 i;
                    if ((recv->bytes[0x14] >> gStageData.playerIndex) & 1) {
                        gStageData.ringCount += recv->bytes[0x15];
                    }
                    i = 0;
                    do {
                        if ((recv->bytes[0x14] >> (i & 1)) & 1) {
                            PlayerFx_SpawnRingGainEffect(&gPlayers[i]);
                        }
                    } while (++i <= 3);
                } break;
                case 7: {
                    s16 i = 0;
                    do {
                        if ((recv->bytes[0x14] >> i) & 1) {
                            PlayerActor *pl = &gPlayers[i];
                            pl->slowItemFrames = 0x258;
                            pl->speedShoesFrames = 0;
                            pl->timerConfusion = 0;
                            PlayerFx_ShowMpItemStatusIcon(pl);
                        }
                    } while (++i <= 3);
                } break;
                case 8: {
                    s16 i = 0;
                    do {
                        if ((recv->bytes[0x14] >> i) & 1) {
                            PlayerActor *pl = &gPlayers[i];
                            pl->speedShoesFrames = 0x4B0;
                            pl->slowItemFrames = 0;
                            pl->timerConfusion = 0;
                        }
                    } while (++i <= 3);
                } break;
                case 9: {
                    s16 i = 0;
                    do {
                        if ((recv->bytes[0x14] >> i) & 1) {
                            PlayerActor *pl = &gPlayers[i];
                            pl->timerConfusion = 0x258;
                            pl->speedShoesFrames = 0;
                            pl->slowItemFrames = 0;
                            PlayerFx_ShowMpItemStatusIcon(pl);
                        }
                    } while (++i <= 3);
                } break;
                case 34:
                    gStageData.lives = recv->bytes[0x15] - 1;
                    StageStats_AddLives(1);
                    break;
                case 33:
                    gMpLinkSyncSession.teleportSeenMask = 0;
                    gMpLinkSyncSession.teleportFlagBits = 0;
                    /* fallthrough */
                case 10: {
                    PlayerActor *self = &gPlayers[gStageData.playerIndex];
                    s32 flag = 1;
                    s32 bitSelf;
                    s32 bitHigh;
                    u8 flagBits;
                    PlayerStateFn cb;
                    if ((gMpLinkSyncSession.teleportSeenMask >> gStageData.playerIndex) & 1) {
                        flag = 0;
                    }
                    bitSelf = 1 << (s16)idx;
                    gMpLinkSyncSession.teleportSeenMask |= (1 << gStageData.playerIndex) | bitSelf;
                    bitHigh = 1 << ((s16)idx + 4);
                    gMpLinkSyncSession.teleportFlagBits &= ~(bitHigh | bitSelf);
                    flagBits = gMpLinkSyncSession.teleportFlagBits;
                    if (recv->bytes[0x14] != 0) {
                        flagBits |= bitHigh;
                    }
                    gMpLinkSyncSession.teleportFlagBits = flagBits;
                    flagBits = gMpLinkSyncSession.teleportFlagBits;
                    if (recv->bytes[0x15] != 0) {
                        flagBits |= bitSelf;
                    }
                    gMpLinkSyncSession.teleportFlagBits = flagBits;
                    cb = self->stateFn;
                    if (cb != PlayerMp_StateTeleportAwaitSync && cb != PlayerMp_StateTeleportCountdown && flag != 0) {
                        MpSync_QueueTeleportReady();
                        if ((gMpLinkSyncSession.teleportFlagBits >> (gStageData.playerIndex + 4)) & 1) {
                            PlayerActor *partnerP;
                            PlayerMp_StartTeleport(self);
                            partnerP = &gPlayers[self->identityBits.partnerIndex];
                            if ((((u8 *)partnerP)[0x2B] & 0x1C) == 8) {
                                PlayerMp_StartTeleport(partnerP);
                            }
                        }
                    }
                } break;
                case 32: {
                    PlayerActor *self = &gPlayers[gStageData.playerIndex];
                    if (self->stateFn == PlayerMp_StateTeleportCountdown) {
                        PlayerActor *partnerP;
                        PlayerMp_TeleportToDestination(self);
                        partnerP = &gPlayers[self->identityBits.partnerIndex];
                        if ((((u8 *)partnerP)[0x2B] & 0x1C) == 8) {
                            PlayerMp_TeleportToDestination(partnerP);
                        }
                        outEvent.eventBytes[0] = 0x38;
                        outEvent.eventBytes[1] = 0x21;
                        MpSync_QueueEvent(outEvent.eventBytes);
                    }
                } break;
                case 11:
                    BossCommon_DispatchCoopEvent(&recv->playerState.eventHeader, (s16)idx);
                    break;
                case 35:
                    gStageData.lives = recv->bytes[0x14];
                    break;
                case 36:
                    gStageData.stageClock = recv->bytes[0x14] | (recv->bytes[0x15] << 8);
                    break;
                case 5:
                    if (ACTIVE_PLAY_MODE == GAME_MODE_MP_MULTI_PACK) {
                        if (gStageData.cheeseTask != NULL) {
                            PlayerActor *pl = &gPlayers[recv->bytes[0x14]];
                            if ((((u8 *)pl)[0x2A] & 0xF) != 1) {
                                pl->cheeseLendTimer = 0x258;
                            }
                            Cheese_RequestAction(0, pl);
                        }
                    } else if (ACTIVE_PLAY_MODE == PLAY_MODE_MP_ONE_CART && (idx == 0 || gStageData.playerIndex == 0)) {
                        if (gStageData.playerIndex != 0 || gStageData.stageClock != 0) {
                            SinglePakChao_AttachToPlayer(&gPlayers[recv->bytes[0x14]]);
                            gStageData.vsRivalIndex = recv->bytes[0x14];
                        }
                        if (gStageData.playerIndex == 0) {
                            u8 ch = recv->bytes[0x14];
                            outEvent.eventBytes[0] = 0x38;
                            outEvent.eventBytes[1] = 6;
                            if (gStageData.stageClock == 0) {
                                outEvent.eventBytes[2] = gStageData.vsRivalIndex;
                            } else {
                                outEvent.eventBytes[2] = ch;
                                gStageData.vsRivalIndex = ch;
                            }
                            MpSync_QueueEvent(outEvent.eventBytes);
                        }
                    }
                    break;
            }
            break;
    }

    {
        PlayerActor *pl = &gPlayers[(s16)idx];
        ((u8 *)pl)[0x2C] = (((u8 *)pl)[0x2C] & -0x39) | (bits67 * 8);
    }
}

void MpSync_QueueRingScatterEvent(u16 count, u16 extra)
{
    MpSyncPairEvent event;

    event.cmd = 8;
    event.valueA = count;
    event.valueB = extra;
    gStageData.ringSyncCooldown = 7;
    MpSync_QueueEvent(&event);
}

void MpSync_QueueCheckpointEvent(u8 checkpointId, u16 x, s16 y)
{
    MpSyncPairEvent event;

    event.cmd = (checkpointId & 7) | 0x10;
    event.valueA = x;
    event.valueB = y;
    MpSync_QueueEvent(&event);
}

void MpSync_QueueEntityRemovedEvent(s32 entityAddr)
{
    MpSyncOffsetEvent event;
    MpSyncEntityTables *mgr = TASK_PAYLOAD(gStageData.entitiesTask);
    s32 val = entityAddr - (s32)(intptr_t)mgr->removedStateTable;

    event.cmd = 0x18;
    event.tableIndex = val;
    MpSync_QueueEvent(&event);
}

void MpSync_QueueEntityClaimedEvent(EntityPlacement *entityAddr)
{
    MpSyncOffsetEvent event;
    MpSyncEntityTables *mgr = TASK_PAYLOAD(gStageData.entitiesTask);
    ptrdiff_t diff = (const s8 *)entityAddr - mgr->claimStateTable;
    s32 val = (s32)diff;

    event.cmd = 0x20;
    event.tableIndex = val;
    MpSync_QueueEvent(&event);
}

void MpSync_QueueWarpRingEvent(u8 level, u8 zone, u8 warpId)
{
    u8 event[5];

    event[0] = 0x38;
    event[1] = 1;
    event[2] = warpId;
    if (level == 1) {
        event[4] = zone;
    }
    event[3] = level;
    MpSync_QueueEvent(event);
}

void MpSync_QueueMapWarpEvent(u8 level, s8 zone, u8 warpId)
{
    u8 event[5];

    event[0] = 0x38;
    event[1] = 0x20;
    event[2] = warpId;
    event[4] = zone;
    event[3] = level;
    MpSync_QueueEvent(event);
}

void MpSync_QueueRegroupEvent(u32 camX, u32 camY)
{
    MpSyncPairEvent event;

    event.cmd = 0x30;
    event.valueA = camX;
    event.valueB = camY;
    MpSync_QueueEvent(&event);
}

void MpSync_QueueCoopSyncEvent(void)
{
    u8 event[4];

    event[0] = 0x38;
    event[1] = 5;
    MpSync_QueueEvent(event);
}

void MpSync_QueueBossEvent(u8 param0, u16 param1)
{
    MpSyncBossEvent event;

    event.cmd = 0x38;
    event.subCmd = 0xC;
    event.bossEventId = param0;
    event.bossEventArg = param1;
    MpSync_QueueEvent(&event);
}

void MpSync_QueueOpponentChoiceEvent(u8 charId)
{
    u8 event[4];

    event[0] = 0x38;
    event[1] = 6;
    if (gStageData.playerIndex == 0 && gStageData.stageClock == 0) {
        event[2] = gStageData.vsRivalIndex;
    } else {
        event[2] = charId;
        gStageData.vsRivalIndex = charId;
    }
    MpSync_QueueEvent(event);
}

void MpSync_QueueItemBoxEvent(u16 somePlayerFlags, u16 playerIndex)
{
    MpSyncPairEvent event;

    gStageData.itemBoxClaimed = 1;
    event.cmd = 0x28;
    event.valueA = somePlayerFlags;
    event.valueB = playerIndex;
    MpSync_QueueEvent(&event);
}

void MpSync_QueueRingGainEvent(u16 playerIndex, u16 amount)
{
    u8 event[4];

    event[0] = 0x38;
    event[1] = 7;
    event[2] = 1 << playerIndex;
    event[3] = amount;
    MpSync_QueueEvent(event);
}

void MpSync_QueueSlowItemEvent(u16 userIndex, u16 targetOwnTeam)
{
    u8 event[4];

    event[0] = 0x38;
    event[1] = 8;
    if (userIndex & 1) {
        if (targetOwnTeam == 0) {
            event[2] = 5;
        } else {
            event[2] = 0xA;
        }
    } else if (targetOwnTeam != 0) {
        event[2] = 5;
    } else {
        event[2] = 0xA;
    }
    MpSync_QueueEvent(event);
}

void MpSync_QueueSpeedupItemEvent(u16 userIndex, u16 targetOpponents)
{
    u8 event[4];

    event[0] = 0x38;
    event[1] = 9;
    if (userIndex & 1) {
        if (targetOpponents == 0) {
            event[2] = 0xA;
        } else {
            event[2] = 5;
        }
    } else if (targetOpponents != 0) {
        event[2] = 0xA;
    } else {
        event[2] = 5;
    }
    MpSync_QueueEvent(event);
}

void MpSync_QueueConfusionItemEvent(u16 userIndex, u16 targetOwnTeam)
{
    u8 event[4];

    event[0] = 0x38;
    event[1] = 0xA;
    if (userIndex & 1) {
        if (targetOwnTeam != 0) {
            event[2] = 0xA;
        } else {
            event[2] = 5;
        }
    } else if (targetOwnTeam != 0) {
        event[2] = 5;
    } else {
        event[2] = 0xA;
    }
    MpSync_QueueEvent(event);
}

void MpSync_QueueLivesSyncEvent(void)
{
    u8 event[4];

    event[0] = 0x38;
    event[1] = 0x23;
    event[3] = gStageData.lives;
    MpSync_QueueEvent(event);
}

void MpSync_QueueTeleportGoEvent(void)
{
    u8 event[4];

    event[0] = 0x38;
    event[1] = 0x21;
    MpSync_QueueEvent(event);
}

void MpSync_QueueSetLivesEvent(u8 lives)
{
    u8 event[4];

    event[0] = 0x38;
    event[1] = 0x24;
    event[2] = lives;
    MpSync_QueueEvent(event);
}

void MpSync_QueueTimerSyncEvent(void)
{
    u8 event[4];

    event[0] = 0x38;
    event[1] = 0x25;
    *(u16 *)&event[2] = gStageData.stageClock;
    MpSync_QueueEvent(event);
}

void MpSync_FillFinishPacket(void)
{
    gLinkSioOutbox.stageOutcome.outcomeBits = gStageData.vsOutcomes;
    gLinkSioOutbox.stageOutcome.stageTimer = gStageData.stageClock;
}

void MpSync_QueuePartnerDeathEvent(void)
{
    u8 event[4];

    event[0] = 0x38;
    event[1] = 3;
    MpSync_QueueEvent(event);
}

void MpSync_ApplyNextMapIndex(MpSyncNextMapParams *params)
{
    gStageData.nextMapIndex = params->nextMapIndex;
}

void MpSync_NoOpA(void) { }

void MpSync_NoOpB(void) { }

void MpSync_ApplyItemBoxResult(u16 itemCode, u16 playerIndex)
{
    PlayerActor *p = &gPlayers[playerIndex];
    u16 x = itemCode;
    p->reserved69 = x;
    gStageData.itemBoxClaimed = 1;
    switch (x & 0xF0) {
        case 0x10:
            p->timerInvisibility = 0x384;
            break;
        case 0x20:
            VsMosaic_Start((u8)x);
            break;
    }
}

void SinglePakTransfer_Create(void)
{
    s32 res;
    u8 lang;
    IwramDataRef dataOffset;
    SinglePakTransferScreen *data;
    const void *src;

    gDisplayControl = DISPCNT_OBJ_1D_MAP | DISPCNT_OBJ_ON | DISPCNT_BG1_ON | DISPCNT_BG0_ON;
    gBgScrollShadow[0][0] = 0;
    gBgScrollShadow[0][1] = 0;
    gBgScrollShadow[1][0] = 0;
    gBgScrollShadow[1][1] = 0;

    DmaFill32(3, 0, BG_CHAR_ADDR_FROM_BGCNT(2), 0x40);
    gBgFillTiles[2] = 0;
    gBgFillRects[2][0] = 0;
    gBgFillRects[2][1] = 0;
    gBgFillRects[2][2] = 0xFF;
    gBgFillRects[2][3] = 0x40;

    gBgFillTiles[1] = 0;
    gBgFillRects[1][0] = 0;
    gBgFillRects[1][1] = 0;
    gBgFillRects[1][2] = 0xFF;
    gBgFillRects[1][3] = 0x40;

    gBgFillTiles[0] = 0;
    gBgFillRects[0][0] = 0;
    gBgFillRects[0][1] = 0;
    gBgFillRects[0][2] = 0xFF;
    gBgFillRects[0][3] = 0x40;

    res = MpLobby_InitLink();
    if (res != 0) {
        LinkError_Show();
        return;
    }

    lang = ACTIVE_SAVE_PTR->language;
    dataOffset = Tasks_Spawn(SinglePakTransfer_TaskFadeIn, sizeof(SinglePakTransferScreen), 0x1000, 0, (TaskCleanupFn)(intptr_t)res)->data;
    data = (SinglePakTransferScreen *)TASK_REF_TO_ADDR(dataOffset);
    ((SinglePakTransferScreen *)TASK_REF_TO_ADDR(dataOffset))->bobPhase = res;
    ((SinglePakTransferScreen *)TASK_REF_TO_ADDR(dataOffset))->playerCount = 0;
    ((SinglePakTransferScreen *)TASK_REF_TO_ADDR(dataOffset))->transferStarted = 0;
    (void)lang;
    (void)src;
    ((SinglePakTransferScreen *)TASK_REF_TO_ADDR(dataOffset))->imageStart = NULL;
    ((SinglePakTransferScreen *)TASK_REF_TO_ADDR(dataOffset))->imageSize = 0;
    ((SinglePakTransferScreen *)TASK_REF_TO_ADDR(dataOffset))->bytesSent = res;
    ((SinglePakTransferScreen *)TASK_REF_TO_ADDR(dataOffset))->segmentProgress = res;

    m4aSongNumStart(BGM_VS_MUSIC_1);
    SinglePakTransfer_InitWaitBackgrounds(data);
    SinglePakTransfer_InitWaitSprites(data);

    data->screenFade.windowId = res;
    data->screenFade.flags = 2;
    data->screenFade.level = res;
    data->screenFade.speed = 0x200;
    data->screenFade.blendCtrlValue = 0xFF;
    data->screenFade.blendAlphaValue = res;
    ScreenFade_ApplyRegisters(&data->screenFade);

    *(s16 *)PLTT = res;
    gMpLinkSyncSession.missedPollFrames[3] = 0;
    gMpLinkSyncSession.missedPollFrames[2] = 0;
    gMpLinkSyncSession.missedPollFrames[1] = 0;
    gMpLinkSyncSession.missedPollFrames[0] = 0;
    LinkInit_ResetMultiSio();
}

void SinglePakTransfer_TaskCancel(void)
{
    SinglePakTransferScreen *data = TASK_PAYLOAD(gRunningTask);

    gMpLinkSyncSession.missedPollFrames[3] = 0;
    gMpLinkSyncSession.missedPollFrames[2] = 0;
    gMpLinkSyncSession.missedPollFrames[1] = 0;
    gMpLinkSyncSession.missedPollFrames[0] = 0;
    gLinkSioActive = FALSE;
    MpLobby_ResetLink();

    data->screenFade.windowId = 0;
    data->screenFade.flags = 1;
    data->screenFade.level = 0;
    data->screenFade.speed = 0x200;
    data->screenFade.blendCtrlValue = 0xFF;
    data->screenFade.blendAlphaValue = 0;
    ScreenFade_ApplyRegisters(&data->screenFade);
    gRunningTask->entryFn = SinglePakTransfer_TaskExitToMenu;
}

void SinglePakTransfer_TaskMultiBoot(void)
{
    IwramDataRef dataOffset = gRunningTask->data;
    SinglePakTransferScreen *data = (SinglePakTransferScreen *)TASK_REF_TO_ADDR(dataOffset);
    u16 count = SinglePakTransfer_CountPlayers();
    s8 clientBit;
    s32 res;

    ((SinglePakTransferScreen *)TASK_REF_TO_ADDR(dataOffset))->playerCount = count;
    if (SIO_MULTI_CNT->id != 0) {
        LinkError_Show();
        return;
    }

    clientBit = gMbLoaderParams.client_bit & 0xE;
    if (clientBit != 0) {
        if (gMbLoaderParams.probe_count == 0 && (s16)count > 1) {
            SinglePakTransfer_DrawPlayerCount((s16)count);
            if (gKeysDown & START_BUTTON) {
                ((SinglePakTransferScreen *)TASK_REF_TO_ADDR(dataOffset))->transferStarted = 1;
                gCoreFlags |= 0x8000;
                gCoreFlags |= 0x4000;
                m4aMPlayAllStop();
                gCoreFlags &= ~4;
                m4aSoundVSyncOff();
                DmaStop(0);
                DmaStop(1);
                DmaStop(2);
                DmaStop(3);
                if (((SinglePakTransferScreen *)TASK_REF_TO_ADDR(dataOffset))->imageStart != NULL && ((SinglePakTransferScreen *)TASK_REF_TO_ADDR(dataOffset))->imageSize > 0xC0) {
                    MbLoader_BeginUpload(&gMbLoaderParams, ((SinglePakTransferScreen *)TASK_REF_TO_ADDR(dataOffset))->imageStart + 0xC0,
                                         ((SinglePakTransferScreen *)TASK_REF_TO_ADDR(dataOffset))->imageSize - 0xC0, 4, 1);
                }
            }
        }
    } else {
        ((SinglePakTransferScreen *)TASK_REF_TO_ADDR(dataOffset))->transferStarted = clientBit;
        gCoreFlags &= ~0x4000;
        gCoreFlags &= ~0x8000;
        m4aSoundVSyncOn();
    }

    if (data->transferStarted == 0 && (gKeysDown & B_BUTTON)) {
        m4aSongNumStart(SFX_ABORT);
        gRunningTask->entryFn = SinglePakTransfer_TaskCancel;
        return;
    }

    res = SinglePakTransfer_PollMultiBoot();
    if (res == 0 && MbLoader_IsTransferDone(&gMbLoaderParams) != 0) {
        union LinkPacketBlock *recv0;
        union LinkPacketBlock *recv1;
        union LinkPacketBlock *recv2;
        union LinkPacketBlock *recv3;
        SinglePakTransfer_InitProgressScreen(data);
        data->payloadIndex = res;
        gLinkSioOutbox.idOnly.idLowByte = res;
        recv0 = &gLinkSioInbox[0];
        recv0->idOnly.idLowByte = res;
        recv0[1].idOnly.idLowByte = res;
        recv2 = &recv0[2];
        recv2->idOnly.idLowByte = res;
        recv3 = &recv0[3];
        recv3->idOnly.idLowByte = res;
        gLinkSioOutbox.handshake.connectedMask = res;
        gLinkSioOutbox.handshake.packetId = 0xF001;
        recv0->handshake.connectedMask = 0;
        recv1 = &recv0[1];
        recv1->handshake.connectedMask = 0;
        recv2->handshake.connectedMask = 0;
        recv3->handshake.connectedMask = 0;
        gRunningTask->entryFn = SinglePakTransfer_TaskStartLink;
    }
}

void SinglePakTransfer_TaskStartSegment(void)
{
    IwramDataRef dataOffset = gRunningTask->data;
    u8 *payloadIndex;

    LinkSio_Shutdown();
    REG_IME = 0;
    gIrqVectorTable[INTR_INDEX_SIO] = Sio32Load_HandleSerialIrq;
    REG_IME = 1;

    payloadIndex = &((SinglePakTransferScreen *)TASK_REF_TO_ADDR(dataOffset))->payloadIndex;
    (void)payloadIndex;
    /* GBA single-pak link-cable MultiBoot slave ARM binaries are not shipped on native port. */

    gRunningTask->entryFn = SinglePakTransfer_TaskSendSegment;
    SinglePakTransfer_AnimateSprites();
}

void SinglePakTransfer_TaskSendSegment(void)
{
    IwramDataRef dataOffset = gRunningTask->data;
    SinglePakTransferScreen *data = (SinglePakTransferScreen *)TASK_REF_TO_ADDR(dataOffset);
    u32 segmentBytes = 0;
    u32 *p;

    if (Sio32Load_Poll(&segmentBytes) != 0) {
        gRunningTask->entryFn = SinglePakTransfer_TaskFinishSegment;
    }

    p = &((SinglePakTransferScreen *)TASK_REF_TO_ADDR(dataOffset))->segmentProgress;
    if (segmentBytes > *p) {
        ((SinglePakTransferScreen *)TASK_REF_TO_ADDR(dataOffset))->bytesSent += segmentBytes - *p;
        *p = segmentBytes;
    } else if (segmentBytes < *p) {
        u32 v = ((SinglePakTransferScreen *)TASK_REF_TO_ADDR(dataOffset))->bytesSent + 0x2000;
        v -= *p;
        ((SinglePakTransferScreen *)TASK_REF_TO_ADDR(dataOffset))->bytesSent = v;
        ((SinglePakTransferScreen *)TASK_REF_TO_ADDR(dataOffset))->bytesSent = v + segmentBytes;
        *p = segmentBytes;
    }

    SinglePakTransfer_UpdateProgressWindow(data);
    SinglePakTransfer_AnimateSprites();
}

void SinglePakTransfer_TaskWaitClients(void)
{
    struct TaskNode *t = gRunningTask;
    IwramDataRef dataOffset = t->data;
    SinglePakTransferScreen *data = (SinglePakTransferScreen *)TASK_REF_TO_ADDR(dataOffset);
    u32 status;
    s16 i;

    if ((gLinkSioStatus & 0x20) && ((SinglePakTransferScreen *)TASK_REF_TO_ADDR(dataOffset))->payloadIndex <= 8) {
        t->entryFn = SinglePakTransfer_TaskStartSegment;
    }

    if (gLinkSioStatus & 0x10) {
        data->transferStarted = 1;
    }

    gLinkSioOutbox.idOnly.idLowByte = (ACTIVE_SAVE_PTR->language != 0) ? 1 : 0;
    gLinkSioStatus = LinkSio_Poll(&gLinkSioOutbox, gLinkSioInbox, data->transferStarted);

    if (data->linkStarted == 0) {
        LinkSio_ArmParentSend();
        data->linkStarted = 1;
    }

    status = (gLinkSioStatus & 0xF00) >> 8;
    for (i = 1; i <= 3; i++) {
        if (SinglePakTransfer_CheckClientAlive(data, i) == 0) {
            LinkError_Show();
            return;
        }
        if ((status << i) != 0) {
            union LinkPacketBlock *recv = &gLinkSioInbox[i];
            if (recv->handshake.packetId == 0x6001) {
                s16 j;
                for (j = 0; j <= 3; j++) {
                    SinglePakVsTally *r = &gVsRivalWinTally[j];
                    r->reserved0 = 0;
                    r->wins = 0;
                    r->reserved2 = j;
                    r->reserved3 = 0;
                }
                Tasks_KillByPriorityRange(0, 0xFFFF);
                gBgUploadQueueRead = gBgUploadQueueWrite;
                gBgSpriteListCount = 0;
                gGfxUploadQueueRead = gGfxUploadQueueWrite;
                SinglePakVsLobby_EnterFromRom();
                return;
            }
        }
    }

    SinglePakTransfer_UpdateProgressWindow(data);
    if (data->payloadIndex != gLinkSioInbox[0].handshake.connectedMask) {
        data->payloadIndex = gLinkSioInbox[0].handshake.connectedMask;
    }
    SinglePakTransfer_AnimateSprites();
}

void SinglePakTransfer_InitWaitSprites(SinglePakTransferScreen *data)
{
    u16 table[6][3];
    s32 lang;
    SpriteInstance *s;

    memcpy(table, kSinglePakTransferTextAnims, sizeof(table));
    lang = ACTIVE_SAVE_PTR->language;

    s = &data->captionSprite;
    s->animId = table[lang][0];
    s->variant = table[lang][1];
    s->lastVariantId = -1;
    s->x = 120;
    s->y = 140;
    s->oamOrderBits = 0;
    s->scriptPos = 0;
    s->qFrameTimer = 0;
    s->playbackRate = SPRITE_PLAYBACK_RATE(1.0);
    s->frameFlags = 0;
    s->hitboxSlots[0].index = -1;
    SpriteAnim_Step(s);

    s = &data->digitGlyphSprite;
    s->animId = ANIMATION_MP_TXT_CHARS_AND_ACTS;
    s->variant = 15;
    s->lastVariantId = -1;
    s->x = 112;
    s->y = 104;
    s->oamOrderBits = 0;
    s->scriptPos = 0;
    s->qFrameTimer = 0;
    s->playbackRate = SPRITE_PLAYBACK_RATE(1.0);
    s->frameFlags = 0;
    s->hitboxSlots[0].index = -1;
    SpriteAnim_Step(s);
}

void SinglePakTransfer_InitWaitBackgrounds(SinglePakTransferScreen *data)
{
    BgLayerState *bg;

    gBgControlRegs[0] = 0x1E0F;
    gBgControlRegs[1] = 0x1C0A;

    bg = &data->bgBackdropLayer;
    bg->tileGfx.dstAddr = (void *)BG_CHAR_ADDR(3);
    bg->tileGfx.animId = 0;
    bg->vramMap = (u16 *)BG_SCREEN_ADDR(30);
    bg->reserved18 = 0;
    bg->reserved1A = 0;
    bg->mapAssetId = 0x189;
    bg->srcTileX = 0;
    bg->srcTileY = 0;
    bg->destTileX = 0;
    bg->destTileY = 0;
    bg->viewTilesX = 32;
    bg->viewTilesY = 32;
    bg->paletteOffset = 0;
    bg->flags = 0;
    BgLayer_RenderTilemap(bg);

    bg = &data->bgCaption;
    bg->tileGfx.dstAddr = (void *)BG_CHAR_ADDR(2);
    bg->tileGfx.animId = 0;
    bg->vramMap = (u16 *)BG_SCREEN_ADDR(28);
    bg->reserved18 = 0;
    bg->reserved1A = 0;
    bg->mapAssetId = ACTIVE_SAVE_PTR->language + 0x177;
    bg->srcTileX = 0;
    bg->srcTileY = 0;
    bg->destTileX = 0;
    bg->destTileY = 0;
    bg->viewTilesX = 32;
    bg->viewTilesY = 32;
    bg->paletteOffset = 0;
    bg->flags = 0x11;
    BgLayer_RenderTilemap(bg);
}

void SinglePakTransfer_InitProgressScreen(SinglePakTransferScreen *data)
{
    BgLayerState *bg;
    SpriteInstance *s;

    gDisplayControl |= DISPCNT_WIN0_ON;
    gBgControlRegs[0] = 0x1E0F;
    gBgControlRegs[1] = 0x1C0A;
    gBgScrollShadow[0][0] = 0;
    gBgScrollShadow[0][1] = 0;
    gBgScrollShadow[1][0] = -0x20;
    gBgScrollShadow[1][1] = -0x10;

    DmaFill32(3, 0, (void *)(VRAM + 0x9FE0), 0x20);
    gBgFillTiles[1] = 0xFF;
    gBgFillRects[1][0] = 0;
    gBgFillRects[1][1] = 0;
    gBgFillRects[1][2] = 0xFF;
    gBgFillRects[1][3] = 0x20;

    bg = &data->bgBackdropLayer;
    bg->tileGfx.dstAddr = (void *)BG_CHAR_ADDR(3);
    bg->tileGfx.animId = 0;
    bg->vramMap = (u16 *)BG_SCREEN_ADDR(30);
    bg->reserved18 = 0;
    bg->reserved1A = 0;
    bg->mapAssetId = 0x18C;
    bg->srcTileX = 0;
    bg->srcTileY = 0;
    bg->destTileX = 0;
    bg->destTileY = 0;
    bg->viewTilesX = 30;
    bg->viewTilesY = 20;
    bg->paletteOffset = 0;
    bg->flags = 0;
    BgLayer_RenderTilemap(bg);

    bg = &data->bgCaption;
    bg->tileGfx.dstAddr = (void *)BG_CHAR_ADDR(2);
    bg->tileGfx.animId = 0;
    bg->vramMap = (u16 *)BG_SCREEN_ADDR(28);
    bg->reserved18 = 0;
    bg->reserved1A = 0;
    bg->mapAssetId = ACTIVE_SAVE_PTR->language + 0x18D;
    bg->srcTileX = 0;
    bg->srcTileY = 0;
    bg->destTileX = 0;
    bg->destTileY = 0;
    bg->viewTilesX = 14;
    bg->viewTilesY = 3;
    bg->paletteOffset = 0;
    bg->flags = 1;
    BgLayer_RenderTilemap(bg);

    gWindowRegs[WINREG_WIN0H] = WIN_RANGE(0xB8, 0xD0);
    gWindowRegs[WINREG_WIN0V] = WIN_RANGE(0x08, 0x98);
    gWindowRegs[WINREG_WININ] = 0;
    gWindowRegs[WINREG_WINOUT] = 0x13;

    s = &data->captionSprite;
    s->animId = ANIMATION_MP_SINGLEPAK_TRANSFER_SCREEN_CHAO;
    s->variant = 0;
    s->lastVariantId = -1;
    s->x = 80;
    s->y = 108;
    s->oamOrderBits = 0;
    s->scriptPos = 0;
    s->qFrameTimer = 0;
    s->playbackRate = SPRITE_PLAYBACK_RATE(1.0);
    s->frameFlags = 0;
    s->hitboxSlots[0].index = -1;
    SpriteAnim_Step(s);

    s = &data->digitGlyphSprite;
    s->animId = ANIMATION_MP_SINGLEPAK_TRANSFER_SCREEN_CHAO;
    s->variant = 1;
    s->lastVariantId = -1;
    s->x = 112;
    s->y = 88;
    s->oamOrderBits = 0;
    s->scriptPos = 0;
    s->qFrameTimer = 0;
    s->playbackRate = SPRITE_PLAYBACK_RATE(1.0);
    s->frameFlags = 0;
    s->hitboxSlots[0].index = -1;
    SpriteAnim_Step(s);
}

void SinglePakTransfer_AnimateSprites(void)
{
    IwramDataRef dataOffset = gRunningTask->data;
    u16 *bobPhase = &((SinglePakTransferScreen *)TASK_REF_TO_ADDR(dataOffset))->bobPhase;
    SpriteInstance *s;
    u16 idx;
    s32 mask = TRIG_INDEX_MASK;
    *bobPhase = (*bobPhase + 1) & mask;

    idx = (*bobPhase * 8) & mask;
    s = &((SinglePakTransferScreen *)TASK_REF_TO_ADDR(dataOffset))->captionSprite;
    s->y = (((kTrigSineSamples[idx] >> 10) + 8) >> 1) + 0x67;
    SpriteAnim_Step(s);
    SpriteDraw_Emit(s);

    idx = ((*bobPhase * 8) + 0x20) & mask;
    s = &((SinglePakTransferScreen *)TASK_REF_TO_ADDR(dataOffset))->digitGlyphSprite;
    s->y = (((kTrigSineSamples[idx] >> 10) + 8) >> 1) + 0x5D;
    SpriteAnim_Step(s);
    SpriteDraw_Emit(s);
}

void SinglePakTransfer_TaskFadeIn(void)
{
    IwramDataRef dataOffset = gRunningTask->data;

    if (ScreenFade_Advance((ScreenFadeState *)TASK_REF_TO_ADDR(dataOffset)) != FADE_STATE_ACTIVE) {
        gMbLoaderParams.masterp = ((SinglePakTransferScreen *)TASK_REF_TO_ADDR(dataOffset))->imageStart;
        gMbLoaderParams.server_type = 0;
        MbLoader_Reset(&gMbLoaderParams);
        gRunningTask->entryFn = SinglePakTransfer_TaskMultiBoot;
    }
}

void SinglePakTransfer_TaskExitToMenu(void)
{
    if (ScreenFade_Advance((ScreenFadeState *)TASK_PAYLOAD(gRunningTask)) != FADE_STATE_ACTIVE) {
        Game_StartMainMenu(1, 4);
        Tasks_Kill(gRunningTask);
    }
}

void SinglePakTransfer_TaskStartLink(void)
{
    SinglePakTransfer_ReinitMultiSio(TASK_PAYLOAD(gRunningTask));
    gRunningTask->entryFn = SinglePakTransfer_TaskWaitClients;
    LinkSio_ArmParentSend();
    SinglePakTransfer_AnimateSprites();
}

void SinglePakTransfer_TaskFinishSegment(void)
{
    SinglePakTransfer_ReinitMultiSio(TASK_PAYLOAD(gRunningTask));
    gRunningTask->entryFn = SinglePakTransfer_TaskResumeLink;
    SinglePakTransfer_AnimateSprites();
}

void SinglePakTransfer_TaskResumeLink(void)
{
    if (gLinkSioStatus & 0x10) {
        if (gLinkSioStatus & 0x40) {
            gLinkSioOutbox.handshake.connectedMask++;
        }
        gRunningTask->entryFn = SinglePakTransfer_TaskWaitClients;
    }
    SinglePakTransfer_TaskWaitClients();
    SinglePakTransfer_AnimateSprites();
}

void SinglePakTransfer_ReinitMultiSio(SinglePakTransferScreen *data)
{
    REG_IME = 0;
    gIrqVectorTable[INTR_INDEX_SIO] = (IrqHandler)gLinkSioIrqRamCopy;
    REG_IME = 1;
    LinkSio_Setup((gLinkSioStatus & 0xF00) >> 8);
    data->transferStarted = 0;
    data->linkStarted = 0;
    gLinkSioStatus = 0;
}

s16 SinglePakTransfer_PollMultiBoot(void)
{
    s32 res = MbLoader_Step(&gMbLoaderParams);

    if (res == 0x50 || res == 0x60 || res == 0x70 || res == 0x71) {
        LinkError_Show();
        return 1;
    }

    return 0;
}

s8 SinglePakTransfer_CountPlayers(void)
{
    s8 count = 1;
    u8 i = 1;

    do {
        if (BIT_EXTRACT(gMbLoaderParams.response_bit, i) && BIT_EXTRACT(gMbLoaderParams.client_bit, i)) {
            count++;
        }
        i++;
    } while (i <= 3);

    return count;
}

void SinglePakTransfer_DrawPlayerCount(s16 playerCount)
{
    IwramDataRef dataOffset = gRunningTask->data;
    SpriteInstance *s = &((SinglePakTransferScreen *)TASK_REF_TO_ADDR(dataOffset))->captionSprite;

    SpriteAnim_Step(s);
    SpriteDraw_Emit(s);

    s = &((SinglePakTransferScreen *)TASK_REF_TO_ADDR(dataOffset))->digitGlyphSprite;
    s->animId = ANIMATION_MP_TXT_CHARS_AND_ACTS;
    s->variant = playerCount + 0xD;
    SpriteAnim_Step(s);
    SpriteDraw_Emit(s);
}

s32 SinglePakTransfer_CheckClientAlive(void *unused, u16 clientIdx)
{
    if ((1 << (clientIdx + 8)) & gLinkSioStatus) {
        if (!((1 << clientIdx) & gLinkSioStatus)) {
            u8 *ptr = &gMpLinkSyncSession.missedPollFrames[clientIdx];
            u8 val = (*ptr)++;
            if (val > 0xB4) {
                return 0;
            }
        } else {
            gMpLinkSyncSession.missedPollFrames[clientIdx] = 0;
        }
    }

    return 1;
}

void SinglePakTransfer_UpdateProgressWindow(SinglePakTransferScreen *data)
{
    u32 width = 0x90;
    u8 val = (width * data->bytesSent) / 0x12000;
    if (val > 0x90) {
        val = 0x90;
    }
    *(u16 *)PLTT = 0;
    gWindowRegs[WINREG_WIN0H] = WIN_RANGE(0xB8, 0xD0);
    gWindowRegs[WINREG_WIN0V] = WIN_RANGE(0x08, 0x98 - val);
}

void SinglePakVsLobby_InitSession(void)
{
    u8 i;

    CpuFill32(0, gVsRivalWinTally, sizeof(gVsRivalWinTally));
    CpuFill32(0, &gStageData, 0xC8);
    ACTIVE_PLAY_MODE = PLAY_MODE_MP_ONE_CART;
    gStageData.difficulty = DIFFICULTY_LEVEL_STANDARD;
    gStageData.playerIndex = SIO_MULTI_CNT->id;
    CpuFill32(0, &gMpLinkSyncSession, 0x58);

    for (i = 0; i < MULTI_SIO_PLAYERS_MAX; i++) {
        gMpLinkSyncSession.opponentIds[i] = i;
        gMpLinkSyncSession.slotCharacters[i] = i;
    }
}

void SinglePakVsLobby_EnterFromRom(void)
{
    gTilemapTable = kSinglePakVsLobbyTilemaps;
    gSpriteTableBase = ModSprite_GetTables();
    gLinkSioActive = TRUE;
    gCoreFlags &= ~FLAGS_NO_DMA_NO_SOUND;
    m4aSoundVSyncOn();
    SinglePakVsLobby_InitSession();
    gStageData.language = (ACTIVE_SAVE_PTR->language != 0) ? 1 : 0;
    SinglePakVsLobby_Begin();
}

void SinglePakVsLobby_EnterFromMultiBoot(void)
{
    gLinkSioActive = TRUE;
    gCoreFlags &= ~FLAGS_NO_DMA_NO_SOUND;
    gTilemapTable = *(TilemapAsset ***)gMultiBootAssetBlock;
    gSpriteTableBase = (SpriteAssetSet *)0x02022000;
    MpLobby_InitLink();
    SinglePakVsLobby_Begin();
}

void SinglePakVsLobby_Begin(void)
{
    gMpLinkSyncSession.connectedMask = 0;
    SinglePakVsLobby_CreateTask();
}

void SinglePakVsLobby_CreateTask(void)
{
    IwramDataRef dataOffset = Tasks_Spawn(SinglePakVsLobby_TaskIntro, sizeof(SinglePakVsLobbyData), 0x1000, 0, NULL)->data;
    SinglePakVsLobbyData *data = (SinglePakVsLobbyData *)TASK_REF_TO_ADDR(dataOffset);

    ((SinglePakVsLobbyData *)TASK_REF_TO_ADDR(dataOffset))->animTimer = 0;
    ((SinglePakVsLobbyData *)TASK_REF_TO_ADDR(dataOffset))->isResultsMode = 0;
    ((SinglePakVsLobbyData *)TASK_REF_TO_ADDR(dataOffset))->stageChoice = 0;
    ((SinglePakVsLobbyData *)TASK_REF_TO_ADDR(dataOffset))->itemSetBit = 0;
    ((SinglePakVsLobbyData *)TASK_REF_TO_ADDR(dataOffset))->characterChoice = 0;
    ((SinglePakVsLobbyData *)TASK_REF_TO_ADDR(dataOffset))->roleMask = 0;

    SinglePakVsLobby_InitGraphics(data);
    m4aMPlayAllStop();
    m4aSongNumStart(BGM_VS_BGM_6);
    gDisplayControl &= ~DISPCNT_BG0_ON;
}

void SinglePakVsLobby_CreateResultsTask(void)
{
    IwramDataRef dataOffset = Tasks_Spawn(SinglePakVsLobby_TaskIntro, sizeof(SinglePakVsLobbyData), 0x1000, 0, NULL)->data;
    SinglePakVsLobbyData *data = (SinglePakVsLobbyData *)TASK_REF_TO_ADDR(dataOffset);

    ((SinglePakVsLobbyData *)TASK_REF_TO_ADDR(dataOffset))->animTimer = 0;
    ((SinglePakVsLobbyData *)TASK_REF_TO_ADDR(dataOffset))->isResultsMode = 1;
    ((SinglePakVsLobbyData *)TASK_REF_TO_ADDR(dataOffset))->stageChoice = 0;
    ((SinglePakVsLobbyData *)TASK_REF_TO_ADDR(dataOffset))->itemSetBit = 0;
    ((SinglePakVsLobbyData *)TASK_REF_TO_ADDR(dataOffset))->characterChoice = 0;
    ((SinglePakVsLobbyData *)TASK_REF_TO_ADDR(dataOffset))->roleMask = SinglePakVsLobby_BuildRoleMask();

    SinglePakVsLobby_InitGraphics(data);
    m4aMPlayAllStop();
    m4aSongNumStart(BGM_VS_BGM_9);
    *(u16 *)PLTT = 0;
    gBgPaletteShadow[0] = 0;
    gDisplayControl &= ~DISPCNT_BG0_ON;
}

void SinglePakVsLobby_TaskIntro(void)
{
    IwramDataRef dataOffset = gRunningTask->data;
    SinglePakVsLobbyData *data = (SinglePakVsLobbyData *)TASK_REF_TO_ADDR(dataOffset);
    s32 res;
    union LinkPacketBlock *send;
    union LinkPacketBlock *recv;
    MpLinkSession *session;

    if (MpLobby_CheckLink() < 0 || (res = SinglePakVsLobby_IsAbortRequested()) != 0) {
        LinkError_Show();
        return;
    }

    gBlendRegs.ctrlBits = res;
    gBlendRegs.fadeAmount = res;
    gDisplayControl = DISPCNT_OBJ_1D_MAP | DISPCNT_OBJ_ON | DISPCNT_BG3_ON;
    session = &gMpLinkSyncSession;
    session->connectedMask = ((gLinkSioStatus & 0xF00) >> 8) | (1 << SIO_MULTI_CNT->id);

    send = &gLinkSioOutbox;
    send->handshake.packetId = 0x6001;
    send->handshake.connectedMask = session->connectedMask;
    send->handshake.slotIndex = gStageData.language;
    send->menuChoice.stageChoiceBytes[0]
        = (((SinglePakVsLobbyData *)TASK_REF_TO_ADDR(dataOffset))->itemSetBit * 16)
        | ((SinglePakVsLobbyData *)TASK_REF_TO_ADDR(dataOffset))->stageChoice;
    send->matchSetup.matchSetupBytes[1] = gStageData.vsRivalIndex;

    SinglePakVsLobby_DrawRows(0, session->connectedMask, ((SinglePakVsLobbyData *)TASK_REF_TO_ADDR(dataOffset))->animTimer);
    *(u16 *)PLTT = res;

    recv = &gLinkSioInbox[0];
    if (gStageData.playerIndex != 0) {
        gStageData.vsRivalIndex = recv->matchSetup.matchSetupBytes[1];
        if (gStageData.language != recv->handshake.slotIndex) {
            SpriteInstance *s;
            gStageData.language = recv->handshake.slotIndex;
            s = &((SinglePakVsLobbyData *)TASK_REF_TO_ADDR(dataOffset))->pressStartSprite;
            s->variant = (recv->handshake.slotIndex != 0) ? 1 : 0;
            SpriteAnim_Step(s);
        }
    }

    if (recv->handshake.packetId == 0x6001 || gStageData.playerIndex == 0) {
        data->animTimer += 5;
        if (data->animTimer > 390) {
            if (gStageData.playerIndex == 0) {
                vu32 rnd = LCG_NEXT_U32();
                s16 i = rnd & 0xF;
                while (i != 0) {
                    rnd = LCG_NEXT_U32();
                    i--;
                }
                gRngState = rnd;
            }
            data->roleMask = SinglePakVsLobby_BuildRoleMask();
            SinglePakVsLobby_UpdateRoleLabels(data);
            data->animTimer = 300;
            gRunningTask->entryFn = SinglePakVsLobby_TaskWaitStart;
        }
    }
}

void SinglePakVsLobby_TaskWaitStart(void)
{
    IwramDataRef dataOffset = gRunningTask->data;
    SinglePakVsLobbyData *data = (SinglePakVsLobbyData *)TASK_REF_TO_ADDR(dataOffset);
    u32 status;
    union LinkPacketBlock *send;

    if (MpLobby_CheckLink() < 0 || SinglePakVsLobby_IsAbortRequested() != 0) {
        LinkError_Show();
        return;
    }

    {
        MpLinkSession *session = &gMpLinkSyncSession;
        status = (gLinkSioStatus & 0xF00) >> 8;
        session->connectedMask = (1 << SIO_MULTI_CNT->id) | status;
    }
    send = &gLinkSioOutbox;
    send->handshake.packetId = 0x6001;
    send->handshake.connectedMask = gMpLinkSyncSession.connectedMask;
    send->menuChoice.stageChoiceBytes[0]
        = (((SinglePakVsLobbyData *)TASK_REF_TO_ADDR(dataOffset))->itemSetBit * 16)
        | ((SinglePakVsLobbyData *)TASK_REF_TO_ADDR(dataOffset))->stageChoice;
    send->matchSetup.matchSetupBytes[1] = gStageData.vsRivalIndex;

    if (gStageData.playerIndex == 0) {
        u32 rnd = LCG_NEXT_U32();
        u8 v0, v1, v2;
        ((SinglePakVsLobbyData *)TASK_REF_TO_ADDR(dataOffset))->stageChoice = rnd & 7;
        ((SinglePakVsLobbyData *)TASK_REF_TO_ADDR(dataOffset))->itemSetBit = (rnd >> 3) & 1;
        ((SinglePakVsLobbyData *)TASK_REF_TO_ADDR(dataOffset))->characterChoice = (rnd >> 6) & 7;
        v0 = (rnd >> 9) & 3;
        ((SinglePakVsLobbyData *)TASK_REF_TO_ADDR(dataOffset))->startWarpIds[0] = v0;
        v1 = (v0 + 1) & 3;
        ((SinglePakVsLobbyData *)TASK_REF_TO_ADDR(dataOffset))->startWarpIds[1] = v1;
        v2 = (v1 + 1) & 3;
        ((SinglePakVsLobbyData *)TASK_REF_TO_ADDR(dataOffset))->startWarpIds[2] = v2;
        ((SinglePakVsLobbyData *)TASK_REF_TO_ADDR(dataOffset))->startWarpIds[3] = (v2 + 1) & 3;
    }

    if (((SinglePakVsLobbyData *)TASK_REF_TO_ADDR(dataOffset))->isResultsMode == 0) {
        if (status == 3 || status == 7 || status == 0xF) {
            SpriteDraw_Emit(&data->pressStartSprite);
            if (gStageData.playerIndex == 0) {
                if (gKeysDown & START_BUTTON) {
                    SinglePakVsLobby_BeginConfirm();
                }
            } else {
                union LinkPacketBlock *recv = &gLinkSioInbox[0];
                if (recv->handshake.packetId == 0x6002) {
                    data->itemSetBit = recv->matchSetup.matchSetupBytes[0];
                    data->stageChoice = recv->menuChoice.stageChoiceBytes[0];
                    data->characterChoice = recv->menuChoice.cursorCharacter;
                    data->startWarpIds[0] = recv->matchSetup.matchSetupBytes[2];
                    data->startWarpIds[1] = recv->matchSetup.matchSetupBytes[3];
                    data->startWarpIds[2] = recv->playerState.thirdPlayerWarpId;
                    data->startWarpIds[3] = recv->playerState.fourthPlayerWarpId;
                    SinglePakVsLobby_BeginConfirm();
                }
            }
        } else {
            gDisplayControl &= ~DISPCNT_BG0_ON;
        }
    } else {
        if (--((SinglePakVsLobbyData *)TASK_REF_TO_ADDR(dataOffset))->animTimer == 0) {
            ((SinglePakVsLobbyData *)TASK_REF_TO_ADDR(dataOffset))->isResultsMode = 0;
            m4aSongNumStart(BGM_VS_BGM_6);
        }
    }

    SinglePakVsLobby_DrawRows(1, gMpLinkSyncSession.connectedMask, -1);
}

void SinglePakVsLobby_TaskLaunchMatch(void)
{
    IwramDataRef dataOffset = gRunningTask->data;
    SinglePakVsLobbyData *data = (SinglePakVsLobbyData *)TASK_REF_TO_ADDR(dataOffset);
    u8 mask = 0;
    u8 i;
    union LinkPacketBlock *send;
    u32 cmd;

    if (MpLobby_CheckLink() < 0 || SinglePakVsLobby_IsAbortRequested() != 0) {
        LinkError_Show();
        return;
    }

    SinglePakVsLobby_DrawRows(1, gMpLinkSyncSession.connectedMask, -1);

    send = &gLinkSioOutbox;
    cmd = 0x6002;
    send->handshake.packetId = cmd;
    send->handshake.connectedMask = gMpLinkSyncSession.connectedMask;
    send->menuChoice.cursorCharacter = ((SinglePakVsLobbyData *)TASK_REF_TO_ADDR(dataOffset))->characterChoice;
    send->menuChoice.stageChoiceBytes[0] = ((SinglePakVsLobbyData *)TASK_REF_TO_ADDR(dataOffset))->stageChoice;
    send->matchSetup.matchSetupBytes[0] = ((SinglePakVsLobbyData *)TASK_REF_TO_ADDR(dataOffset))->itemSetBit;
    send->matchSetup.matchSetupBytes[2] = ((SinglePakVsLobbyData *)TASK_REF_TO_ADDR(dataOffset))->startWarpIds[0];
    send->matchSetup.matchSetupBytes[3] = ((SinglePakVsLobbyData *)TASK_REF_TO_ADDR(dataOffset))->startWarpIds[1];
    send->playerState.thirdPlayerWarpId = ((SinglePakVsLobbyData *)TASK_REF_TO_ADDR(dataOffset))->startWarpIds[2];
    send->playerState.fourthPlayerWarpId = ((SinglePakVsLobbyData *)TASK_REF_TO_ADDR(dataOffset))->startWarpIds[3];

    for (i = 0; i < MULTI_SIO_PLAYERS_MAX; i++) {
        if (BIT_EXTRACT(gMpLinkSyncSession.connectedMask, i)) {
            union LinkPacketBlock *recv = &gLinkSioInbox[i];
            if (recv->handshake.packetId == cmd) {
                mask |= (1 << i);
            }
        }
    }

    if (data->animTimer != 0) {
        data->animTimer--;
        return;
    }

    if (gMpLinkSyncSession.connectedMask == mask) {
        gMpLinkSyncSession.stageChoice = data->stageChoice;
        gMpLinkSyncSession.itemSetBit = data->itemSetBit;
        gMpLinkSyncSession.characterChoice = data->characterChoice;
        gStageData.vsRivalIndex = 0xFF;
        gStageData.itemBoxClaimed = 0;
        gStageData.warpId = data->startWarpIds[gStageData.playerIndex];
        StageEntry_InitSessionState();
        StageEntry_StartMultiplayerLevel(0);
    }
}

void SinglePakVsLobby_InitGraphics(SinglePakVsLobbyData *data)
{
    SpriteInstance spr;
    u16 anims[4];
    BgLayerState *bg40 = &data->bgSecondary;
    s16 i;
    SpriteInstance *s;
    s32 y;

    memcpy(anims, kSinglePakVsLobbyRowAnims, sizeof(anims));
    gDisplayControl = DISPCNT_OBJ_1D_MAP | DISPCNT_OBJ_ON;
    gBgControlRegs[0] = 0x1E08;
    gBgControlRegs[3] = 0x5C0F;

    DmaFill32(3, 0, BG_CHAR_ADDR_FROM_BGCNT(3) + 0x4C0, 0x20);
    gBgFillTiles[3] = 0x26;
    gBgFillRects[3][0] = 0;
    gBgFillRects[3][1] = 0;
    gBgFillRects[3][2] = 0xFF;
    gBgFillRects[3][3] = 0x40;

    CpuFill32(0, &data->bgPrimary, sizeof(data->bgPrimary));
    data->bgPrimary.tileGfx.dstAddr = (void *)BG_CHAR_ADDR(3);
    data->bgPrimary.vramMap = (u16 *)BG_SCREEN_ADDR(28);
    data->bgPrimary.mapAssetId = 4;
    data->bgPrimary.viewTilesX = 30;
    data->bgPrimary.viewTilesY = 25;
    data->bgPrimary.flags = 3;
    BgLayer_RenderTilemap(&data->bgPrimary);

    CpuFill32(0, bg40, sizeof(*bg40));
    bg40->tileGfx.dstAddr = (void *)BG_CHAR_ADDR(2);
    bg40->vramMap = (u16 *)BG_SCREEN_ADDR(30);
    bg40->mapAssetId = gStageData.language * 2 + 5;
    bg40->viewTilesX = 18;
    bg40->viewTilesY = 4;
    bg40->flags = 0;
    BgLayer_RenderTilemap(bg40);

    gBgScrollShadow[0][0] = -0x30;
    gBgScrollShadow[0][1] = -0x40;

    DmaFill32(3, 0, BG_CHAR_ADDR_FROM_BGCNT(0) + 0x480, 0x20);
    gBgFillTiles[0] = 0x24;
    gBgFillRects[0][0] = 0;
    gBgFillRects[0][1] = 0;
    gBgFillRects[0][2] = 0xFF;
    gBgFillRects[0][3] = 0x20;

    for (i = 0; i < 4; i++) {
        s = (SpriteInstance *)&data->roleLabelSprites[i];
        s->frameFlags = FRAME_BIT_FIELD(PRIORITY, 1);
        s->animId = anims[i];
        s->variant = 0;
        s->x = 120;
        s->y = i * 40 + 20;
        s->oamOrderBits = SPRITE_OAM_ORDER_BITS(10);
        s->qFrameTimer = 0;
        s->lastAnimId = -1;
        s->lastVariantId = -1;
        s->playbackRate = SPRITE_PLAYBACK_RATE(1.0);
        s->hitboxSlots[0].index = -1;
        ((SpriteInstanceHb2 *)s)->hitboxSlots[1].index = -1;
        SpriteAnim_Step(s);
    }

    CpuFill32(0, &spr, sizeof(spr));
    spr.frameFlags = FRAME_BIT_FIELD(PRIORITY, 1);
    spr.lastAnimId |= -1;
    spr.lastVariantId |= -1;
    spr.playbackRate = SPRITE_PLAYBACK_RATE(1.0);
    spr.hitboxSlots[0].index = -1;
    s = &data->winDigitSprites[0][0];
    CpuCopy32(&spr, s, sizeof(spr));

    s = &data->winDigitSprites[0][1];
    spr.frameFlags |= FRAME_BIT_FIELD(SKIP_PALETTE_LOAD, 1) | FRAME_BIT_FIELD(SKIP_TILE_LOAD, 1);
    for (i = 1; i <= 20; i++, s++) {
        CpuCopy32(&spr, s, sizeof(spr));
    }

    s = &data->winDigitSprites[0][0];
    for (i = 0; i < 4; i++, s++) {
        u8 wins = gVsRivalWinTally[i].wins;
        s32 divRes = Div(wins, 10);
        u8 ones = wins - divRes * 10;
        u8 tens = divRes;

        s->animId = ANIMATION_VS_WINS_DIGITS;
        s->variant = i;
        s->x = 40;
        y = i * 40 + 20;
        s->y = y;
        s++;

        s->animId = ANIMATION_VS_WINS_DIGITS;
        s->variant = tens + 11;
        s->x = 170;
        s->y = y;
        s++;

        s->animId = ANIMATION_VS_WINS_DIGITS;
        s->variant = ones + 11;
        s->x = 180;
        s->y = y;
        s++;

        s->animId = ANIMATION_VS_WINS_DIGITS;
        s->variant = 10;
        s->x = 200;
        s->y = y;
        s++;

        s->animId = ANIMATION_VS_WINS_DIGITS;
        s->variant = (gStageData.language * 3) + 4 + ((data->roleMask >> (i * 2)) & 3);
        s->x = 80;
        s->y = y;
    }

    s = &data->pressStartSprite;
    s->animId = ANIMATION_PRESS_START;
    s->variant = (gStageData.language != 0) ? 1 : 0;
    s->frameFlags = FRAME_BIT_FIELD(PRIORITY, 1);
    s->x = 120;
    s->y = 80;

    s = &data->winDigitSprites[0][0];
    for (i = 0; i <= 20; i++, s++) {
        SpriteAnim_Step(s);
    }
}

void SinglePakVsLobby_DrawRows(u8 drawSprites, u8 playerMask, s16 slideOffset)
{
    SinglePakVsLobbyData *data = TASK_PAYLOAD(gRunningTask);
    s16 offsetEven = 0;
    s32 x = ~slideOffset;
    u32 cond = (u32)(-x | x) >> 31;
    s16 i;

    for (i = 0; i < 4; i++) {
        u16 offsetOdd;

        if (cond) {
            s16 v = slideOffset - i * 50;
            if (v < 0) {
                v = 0;
            } else if (v > DISPLAY_WIDTH) {
                v = DISPLAY_WIDTH;
            }
            offsetEven = (i & 1) ? (u16)(DISPLAY_WIDTH - v) : (u16)(v - DISPLAY_WIDTH);
        }

        if (!BIT_EXTRACT(gMpLinkSyncSession.connectedMask, i)) {
            offsetOdd = (4 - i) * 40;
        } else {
            offsetOdd = 0;
        }

        HBlankFx_FillBgScroll(3, i * 40, (i + 1) * 40, offsetEven, offsetOdd);
    }

    if (drawSprites != 0) {
        s16 j;
        SpriteInstance *s;
        for (i = 0; i < 4; i++) {
            if (BIT_EXTRACT(playerMask, i)) {
                s = (SpriteInstance *)&data->roleLabelSprites[i];
                SpriteAnim_Step(s);
                SpriteDraw_Emit(s);
                for (j = 0; j < data->isResultsMode + 4; j++) {
                    s = &data->winDigitSprites[i][j];
                    SpriteAnim_Step(s);
                    SpriteDraw_Emit(s);
                }
            }
        }
    }
}

void SinglePakVsLobby_UpdateRoleLabels(SinglePakVsLobbyData *data)
{
    s16 i;

    for (i = 0; i < 4; i++) {
        SpriteInstance *s = &data->winDigitSprites[i][4];
        s->animId = ANIMATION_VS_WINS_DIGITS;
        s->variant = (gStageData.language * 3) + 4 + ((data->roleMask >> (i * 2)) & 3);
        s->lastVariantId = -1;
        SpriteAnim_Step(s);
    }
}

void SinglePakVsLobby_BeginConfirm(void)
{
    IwramDataRef dataOffset = gRunningTask->data;
    gDisplayControl |= DISPCNT_BG0_ON;
    ((SinglePakVsLobbyData *)TASK_REF_TO_ADDR(dataOffset))->animTimer = 0x78;
    m4aSongNumStart(SFX_VS_SELECT);
    gRunningTask->entryFn = SinglePakVsLobby_TaskLaunchMatch;
}

s16 SinglePakVsLobby_IsAbortRequested(void)
{
    s16 i;

    for (i = 0; i < MULTI_SIO_PLAYERS_MAX; i++) {
        if (BIT_EXTRACT(gMpLinkSyncSession.connectedMask, i)) {
            union LinkPacketBlock *recv = &gLinkSioInbox[i];
            if (recv->handshake.packetId == 0x60FF) {
                return 1;
            }
        }
    }

    return 0;
}

// TODO: Fake-match
u8 SinglePakVsLobby_BuildRoleMask(void)
{
    StageSession *stageData = &gStageData;
    u8 *ptrOpponentIndex = &stageData->vsRivalIndex;
    u8 opponentIndex = *ptrOpponentIndex;
    u8 result = 0xAA;
    if (opponentIndex != 0xFF) {
        result = 0x55;
        result -= (1 << (*ptrOpponentIndex * 2));
    }

    return result;
}
