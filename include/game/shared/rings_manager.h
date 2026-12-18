#ifndef INC_GAME_SHARED_RINGS_MANAGER_H
#define INC_GAME_SHARED_RINGS_MANAGER_H

#include "global.h"
#include "rect.h"
#include "constants/zones.h"

#define MP_RINGS_PACKED_LAYOUT_PTR ((u8 **)(EWRAM_START + 0x33008))
#define MP_RINGS_PACKED_SIZE_PTR   (u8 **)(EWRAM_START + 0x3300C)
#define MP_RINGS_UNPACK_BUFFER     (u8 *)(EWRAM_START + 0x3F000)

#define RING_HITS_RECT(posX, posY, ringIntX, ringIntY, rect)                                                                           \
    ((((ringIntX - TILE_WIDTH) <= BOX_EDGE_MIN_X((posX), rect) && (ringIntX + TILE_WIDTH) >= BOX_EDGE_MIN_X((posX), rect))                           \
      || ((ringIntX - TILE_WIDTH) >= BOX_EDGE_MIN_X((posX), rect) && BOX_EDGE_MAX_X((posX), rect) >= (ringIntX - TILE_WIDTH)))                      \
     && ((((ringIntY - (TILE_WIDTH * 2)) <= BOX_EDGE_MIN_Y((posY), rect) && ringIntY >= BOX_EDGE_MIN_Y((posY), rect))                                  \
          || ((ringIntY - (TILE_WIDTH * 2)) >= BOX_EDGE_MIN_Y((posY), rect) && BOX_EDGE_MAX_Y((posY), rect) >= (ringIntY - (TILE_WIDTH * 2))))))

#define RING_HITS_HITBOX(posX, posY, ringIntX, ringIntY, hb)                                                                               \
    ((((ringIntX - TILE_WIDTH) <= DBOX_EDGE_MIN_X((posX), hb) && (ringIntX + TILE_WIDTH) >= DBOX_EDGE_MIN_X((posX), hb))                                   \
      || ((ringIntX - TILE_WIDTH) >= DBOX_EDGE_MIN_X((posX), hb) && DBOX_EDGE_MAX_X((posX), hb) >= (ringIntX - TILE_WIDTH)))                              \
     && ((((ringIntY - (TILE_WIDTH * 2)) <= DBOX_EDGE_MIN_Y((posY), hb) && ringIntY >= DBOX_EDGE_MIN_Y((posY), hb))                                          \
          || ((ringIntY - (TILE_WIDTH * 2)) >= DBOX_EDGE_MIN_Y((posY), hb) && DBOX_EDGE_MAX_Y((posY), hb) >= (ringIntY - (TILE_WIDTH * 2))))))

extern const u8 *const kRingsLayoutByLevel[LEVEL_ID_COUNT];

void StageStats_AddRings(s16 count);
void Rings_StartLayoutTask(void);
void Rings_SpawnCollectFx(
    s32 param0, s32 param1); // NOTE: this *should* take s16 parameters, see comment inside Rings_SpawnCollectFx for more details!
void Rings_SpawnCollectFxSilent(s16 worldX, s16 worldY);

#endif // INC_GAME_SHARED_RINGS_MANAGER_H
