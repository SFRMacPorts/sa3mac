#ifndef GUARD_SA3_CHARACTER_SELECT_H
#define GUARD_SA3_CHARACTER_SELECT_H

#include "constants/characters.h"
#include "game/screen_fade.h"
#include "sprite.h"

typedef enum {
    CSCI_STORY_SINGLE,
    CSCI_STORY_COOP,
    CSCI_2,
    CSCI_TIME_ATTACK_RESULTS, /* Both after either Zone and Boss Time Attack */
    CSCI_SONIC_FACTORY,

    CSCI_COUNT
} ECharSelectCreateIndex;

typedef struct {
    /* 0x00 */ ScreenFade fade;
    /* 0x0C */ s16 unkC;
    /* 0x0E */ s8 unkE[4];
    /* 0x12 */ u8 unk12;
    /* 0x13 */ s8 unk13;
    /* 0x14 */ s8 unk14;
    /* 0x15 */ u8 unk15;
    /* 0x16 */ u8 unk16;
    /* 0x17 */ u8 unk17;
    /* 0x18 */ u8 unk18;
    /* 0x19 */ u8 unk19;
    /* 0x1C */ Background bg1C;
    /* 0x5C */ Background bg5C;
    /* 0x9C */ Sprite spr9C;
    /* 0xC4 */ Sprite sprC4;
} SDC_EC; /* 0xEC */

void CreateCharacterSelect(ECharSelectCreateIndex createIndex);
void CreateCharacterSelectMultiplayer(SDC_EC *strcEC);

/* Retained for code_2.c and sio_debug_code_maybe.c until Steps 3F / 6B retire them. */
extern const ECharacters gCharSelect_DisplayOrder[NUM_CHARACTERS];
extern const u16 gCharacterSelectedVoices[NUM_CHARACTERS];

#endif /* GUARD_SA3_CHARACTER_SELECT_H */
