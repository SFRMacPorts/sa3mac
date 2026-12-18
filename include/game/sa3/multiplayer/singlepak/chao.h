#ifndef INC_GAME_SA3_MULTIPLAYER_SINGLEPAK_CHAO_H
#define INC_GAME_SA3_MULTIPLAYER_SINGLEPAK_CHAO_H

#include "game/shared/stage/player.h" // for PlayerActor

void SinglePakChao_Spawn(PlayerActor *p, s16 worldX, s16 worldY);

typedef struct {
    /* 0x00 */ s32 qWorldX;
    /* 0x04 */ s32 qWorldY;
    /* 0x04 */ s32 qTargetX;
    /* 0x04 */ s32 qTargetY;
    /* 0x04 */ u8 pad10[0x4];
    /* 0x14 */ SpriteInstance s;
    /* 0x3C */ PlayerActor *player;
} SinglePakChaoData; /* 0x40 */

#endif // INC_GAME_SA3_MULTIPLAYER_SINGLEPAK_CHAO_H
