#ifndef INC_MP_LINK_SYNC_H
#define INC_MP_LINK_SYNC_H

#include "game/shared/stage/player.h" // PlayerActor

// TODO: This is for asm/mp_link_sync.s.
// Probably will have a different name over time.

// NOTE: x and y have different signedness, but it's correct according to a call in checkpoint.c?
void MpSync_QueueCheckpointEvent(u8, u16 x, s16 y);

// The implementation of MpSync_QueueWarpRingEvent makes it seem that 'level' is a u8,
// but that way the calling site in some instances will be wrong
// (src/game/interactables/warp.c -> Warp_TaskPerformWarp)
void MpSync_QueueWarpRingEvent(u32 level, u8, u8);

void MpSync_QueueOpponentChoiceEvent(u8 charId);
void MpSync_QueueItemBoxEvent(u16 somePlayerFlags, u16 playerIndex);
void VsMosaic_Start(u16 somePlayerFlags);

void MpSync_QueueBossEvent(u8 param0, u16 param1);

// Multiplayer-related (used in IA item_box_mp.c)
typedef struct {
    /* 0x00 */ u8 missedPollFrames[7];
    /* 0x07 */ u8 connectedMask;
    /* 0x08 */ u8 teleportSeenMask;
    /* 0x09 */ u8 teleportFlagBits;
    /* 0x0A */ u8 pad0A[0x2];
    /* 0x0C */ u32 opponentIds[4];
    /* 0x1C */ u16 opponentNames[4][6];
    /* 0x4C */ u8 slotCharacters[MULTI_ROSTER_SIZE];
    /* 0x52 */ u16 syncedLevelId;
    /* 0x52 */ u16 idleTicks;
    /* 0x54 */ u8 stageChoice;
    /* 0x55 */ u8 itemSetBit; // used to determine item type in MP itemboxes (15 + (itemSetBit & 0x1))
    /* 0x56 */ u8 characterChoice;
} MpLinkSession; /* size: ??? */
extern MpLinkSession gMpLinkSyncSession;

#endif // INC_MP_LINK_SYNC_H
