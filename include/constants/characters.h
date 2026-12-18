#ifndef INC_CONSTANTS_CHARACTERS_H
#define INC_CONSTANTS_CHARACTERS_H

typedef enum {
    PLAYABLE_SONIC,
    PLAYABLE_CREAM,
    PLAYABLE_TAILS,
    PLAYABLE_KNUCKLES,
    PLAYABLE_AMY,

    PLAYABLE_COUNT
} PlayableId;

// NOTE: Put this after PLAYABLE_COUNT, to allow BriBaSA_ex to parse this file properly.
//       Naming it CHARACTER_<something> before PLAYABLE_COUNT confuses it.
#define PLAYABLE_ANIM_COMMON 0

#define PLAYABLE_BIT(character) (1 << (character))

#define PLAYABLE_SET_NO_AMY                                                                                                                    \
    (PLAYABLE_BIT(PLAYABLE_SONIC) | PLAYABLE_BIT(PLAYABLE_CREAM) | PLAYABLE_BIT(PLAYABLE_TAILS) | PLAYABLE_BIT(PLAYABLE_KNUCKLES))

#define PLAYABLE_SET_STARTER (PLAYABLE_BIT(PLAYABLE_SONIC) | PLAYABLE_BIT(PLAYABLE_TAILS))

#define PLAYABLE_SET_FULL                                                                                                                     \
    (PLAYABLE_BIT(PLAYABLE_SONIC) | PLAYABLE_BIT(PLAYABLE_CREAM) | PLAYABLE_BIT(PLAYABLE_TAILS) | PLAYABLE_BIT(PLAYABLE_KNUCKLES)  \
     | PLAYABLE_BIT(PLAYABLE_AMY))

#endif
