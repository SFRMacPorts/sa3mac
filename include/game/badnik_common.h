#ifndef GUARD_SA3_BADNIK_COMMON_H
#define GUARD_SA3_BADNIK_COMMON_H

#include "game/shared/stage/entity.h"
#include "game/shared/stage/player.h"

typedef struct {
    /* 0x00 */ EntityPlacement *mapEntity;
    /* 0x04 */ bool32 defeated;
    /* 0x08 */ s8 mapEntityX;
    /* 0x09 */ u8 playerIndex;
    /* 0x0A */ s8 dirX;
    /* 0x0B */ s8 dirY;

    // TODO: Make this PointU16
    /* 0x0C */ u16 regionX;
    /* 0x0E */ u16 regionY;

    // TODO: Make this PointS32
    /* 0x10 */ s32 posX;
    /* 0x14 */ s32 posY;

    /* 0x18 */ PlayerActor *p;
    /* 0x1C */ SpriteInstance *spr; // TODO: might be (SpriteInstanceHb2 *)?
    /* 0x20 */ u8 pad20[0x8];
} BadnikHitContext; /* size: 0x28 */

bool32 Badnik_CheckDefeatOrDespawn(BadnikHitContext *);
bool32 Badnik_IsHitByCheese(SpriteInstance *s);
bool32 Badnik_HandlePlayerContact(BadnikHitContext *);
bool32 Badnik_HandleShieldedPlayerContact(BadnikHitContext *param0, s8 param1);

PlayerActor *Badnik_GetPlayer(u8);

void Badnik_SnapToFloor(PointS32 *qPos, PointS32 *qLinkedPos, u16 region[2], s8 *lastFloorDist);
void Badnik_SnapToCeiling(PointS32 *qPos, PointS32 *qLinkedPos, u16 region[2], s8 *lastCeilDist);

#endif // GUARD_SA3_BADNIK_COMMON_H
