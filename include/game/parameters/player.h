#ifndef INC_GAME_PARAMETERS_PLAYER_H
#define INC_GAME_PARAMETERS_PLAYER_H

#include "constants/zones.h" // for DURATION_FRAMES()

// NOTE: While you can lower the delay down to 0,
//       that makes it impossible to execute tricks.
//       The lower the Tag Action delay value,
//       the quicker the player has to tap the trick button for successful tricks.
#define TAG_ACTION_INPUT_WINDOW         DURATION_FRAMES(0, 0.5)
#define TAG_ACTION_CHARGE_DURATION      DURATION_FRAMES(0, 1.0)
#define TAG_ACTION_PARTNER_LAUNCH_FRAME DURATION_FRAMES(0, 0.5)

#endif // INC_GAME_PARAMETERS_PLAYER_H
