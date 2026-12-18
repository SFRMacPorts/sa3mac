#ifndef INC_GAME_INTERACTABLES_PLATFORM_SHARED_H
#define INC_GAME_INTERACTABLES_PLATFORM_SHARED_H

#include "game/shared/stage/entity.h"

typedef struct {
    /* 0x00 */ EntitySpawnRef base;
    /* 0x0C */ s32 qWorldX;
    /* 0x10 */ s32 qWorldY;
    /* 0x14 */ s32 qExtentY;
    /* 0x18 */ s32 qExtentX;
    /* 0x1C */ s32 qCenterX;
    /* 0x20 */ s32 qCenterY;
    /* 0x24 */ s16 reserved24;
    /* 0x26 */ s16 reserved26;
    /* 0x28 */ u16 phase;
    /* 0x2A */ u8 speedMultiplier;
    /* 0x2B */ u8 kind;
} PlatformMover;

extern u16 PlatformShared_ComputePhase(u8 kind, s32 worldX, s32 worldY, EntityPlacement *me);
extern void PlatformShared_UpdatePosition(PlatformMover *platform);
extern void PlatformShared_Draw(PlatformMover *platform, SpriteInstance *);

#endif // INC_GAME_INTERACTABLES_PLATFORM_SHARED_H
