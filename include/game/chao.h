#ifndef INC_GAME_CHAO_H
#define INC_GAME_CHAO_H

#define ZONE_CHAO_SLOTS 10

extern u16 SaveGame_IsChaoCollected(u16 zoneIndex, u16 chaoIndex);
extern void SaveGame_MarkChaoCollected(u16 chaoIndex);
extern s16 SaveGame_CountZoneChao(u16 ZoneIndex);

#endif // INC_GAME_CHAO_H
