#ifndef INC_GAME_PLAYER_CONTROLS_H
#define INC_GAME_PLAYER_CONTROLS_H

#include "game/shared/stage/entity.h"

typedef struct {
    u16 keyJump;
    u16 attack;
    u16 keyTrick;
} PadBindings;

typedef struct {
    u8 keyJump;
    u8 attack;
    u8 keyTrick;
} PadBindingsPacked;

extern PadBindings gPlayerControls;

void SetPlayerControls(u16 jump, u16 attack, u16 trick);

#endif // INC_GAME_PLAYER_CONTROLS_H
