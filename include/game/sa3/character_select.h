#ifndef INC_GAME_SA3_CHARACTER_SELECT_H
#define INC_GAME_SA3_CHARACTER_SELECT_H

#include "constants/characters.h"
#include "game/screen_fade.h"
#include "sprite.h"

typedef enum {
    CHARSEL_ENTRY_STORY_SOLO,
    CHARSEL_ENTRY_STORY_COOP,
    CHARSEL_ENTRY_VARIANT_2,
    CHARSEL_ENTRY_TA_RESULTS, /* Both after either ZONE_LOOP_VAR and Boss Time Attack */
    CHARSEL_ENTRY_FACTORY,

    CHARSEL_ENTRY_COUNT
} CharSelectEntryKind;

typedef struct {
    /* 0x00 */ ScreenFadeState screenFader;
    /* 0x0C */ s16 waitFrames;
    /* 0x0E */ s8 peerCharacters[4];
    /* 0x12 */ u8 displayIndex;
    /* 0x13 */ s8 cursorIndex;
    /* 0x14 */ s8 peerStatus;
    /* 0x15 */ u8 reserved15;
    /* 0x16 */ u8 readyFlag;
    /* 0x17 */ u8 linkPhase;
    /* 0x18 */ u8 language;
    /* 0x19 */ u8 entryMode;
    /* 0x1C */ BgLayerState bgBackdrop;
    /* 0x5C */ BgLayerState bgStatus;
    /* 0x9C */ SpriteInstance sprStatus;
    /* 0xC4 */ SpriteInstance sprPressStart;
} CharSelectLinkData; /* 0xEC */

void CharSelect_Create(CharSelectEntryKind createIndex);
void CharSelectMp_Create(CharSelectLinkData *linkData);

/* Retained for code_2.c and multiplayer_link_lobby.c until Steps 3F / 6B retire them. */
extern const PlayableId kCharSelectSlotCharacters[PLAYABLE_COUNT];
extern const u16 kCharSelectConfirmVoices[PLAYABLE_COUNT];

#endif /* INC_GAME_SA3_CHARACTER_SELECT_H */
