#ifndef INC_GAME_STAGE_CLEAR_RESULTS_H
#define INC_GAME_STAGE_CLEAR_RESULTS_H

#include "game/screen_fade.h"

typedef struct {
    /* 0x00 */ ScreenFadeState screenFader;
    /* 0x0C */ u16 character;
    /* 0x0E */ u8 fadeDone;
} SpecialStageEntryData;

typedef struct {
    /* 0x00 */ s16 affineA;
    /* 0x02 */ s16 affineB;
    /* 0x04 */ s16 affineC;
    /* 0x06 */ s16 affineD;
    /* 0x08 */ s16 originXLow;
    /* 0x0a */ s16 originXHigh;
    /* 0x0c */ s16 originYLow;
    /* 0x0e */ s16 originYHigh;
} BossClearFloorAffine;

typedef enum {
    CHEESE_ABSENT,
    CHEESE_FOR_LEAD,
    CHEESE_FOR_PARTNER,
} CheeseCompanionKind;

typedef struct {
    /* 0x000 */ SpriteInstance sprLead;
    HitboxSlot sprite0Extra[15];
    /* 0x028 */ SpriteInstanceHb2 sprPartner;
    HitboxSlot sprite28Extra[14];
    /* 0x058 */ u8 pad58[0x78];
    /* 0x0D0 */ SpriteAffineParams tf[2];
    /* 0x0E8 */ SpriteInstance sprCheeseCompanion;
    HitboxSlot sprCheeseExtra[15];
    /* 0x110 */ BgLayerState bgFloor;
    /* 0x150 */ ScreenFadeState screenFader;
    /* 0x15C */ BossClearFloorAffine *floorAffineRows;
    /* 0x15C */ s32 *rowScaleTable;
    /* 0x164 */ s16 floorSkewX;
    /* 0x166 */ s16 horizonY;
    /* 0x168 */ u16 floorOffsetX;
    /* 0x16A */ s16 floorOffsetY;
    /* 0x16C */ s16 phaseTimer;
    /* 0x16E */ s16 floorOffsetVelX;
    /* 0x170 */ s16 floorOffsetVelY;
    /* 0x172 */ s16 bgScrollVelX;
    /* 0x174 */ s16 bgScrollVelY;
    /* 0x176 */ s16 bgScrollX;
    /* 0x178 */ s16 bgScrollY;
    /* 0x17A */ u8 leadCharSlot;
    /* 0x17B */ u8 partnerCharSlot;
    /* 0x17C */ SpriteInstance sprDebugOverlay[4];
    // 0: None of the characters is Cream, so there's no CheeseFollower
    // 1: PlayerActor character is Cream
    // 2: Partner character is Cream
    /* 0x21C */ CheeseCompanionKind cheeseKind;
} BossClearScene;

typedef struct {
    /* 0x000 */ ScreenFadeState *screenFader;
    /* 0x006 */ u16 waitFrames;
    /* 0x006 */ int_vcount winMinX;
    /* 0x007 */ int_vcount winMinY;
    /* 0x008 */ int_vcount winMaxX;
    /* 0x009 */ int_vcount winMaxY;
    /* 0x00A */ s16 xValueSlide;
    /* 0x00C */ s16 xLabelSlide;
    /* 0x00E */ s16 xTitleSlide;
    /* 0x010 */ s16 slideStep;
    /* 0x012 */ s16 xLeftSlide;
    /* 0x014 */ s16 xRightSlide;
    /* 0x016 */ u8 reserved16;
    /* 0x017 */ u8 labelOffsetX;
    /* 0x018 */ u8 timeDigitsX;

    // Set during initialization, params of BossClearTally_Create()
    /* 0x019 */ u8 firstNameIndex;
    /* 0x01A */ u8 secondNameIndex;

    /* 0x01C */ SpriteInstance sprFirstName;
    /* 0x044 */ SpriteInstance sprFirstLabel;
    /* 0x06C */ SpriteInstance sprSecondName;
    /* 0x094 */ SpriteInstance sprSecondLabel;
    /* 0x0BC */ SpriteInstance sprTimeCaption;
    /* 0x0E4 */ SpriteInstance sprTimeColon;
    /* 0x10C */ SpriteInstance sprTimeDigits[7];
    /* 0x224 */ SpriteInstance sprBonusBadge;
    /* 0x24C */ SpriteInstance sprBonusValue;
} BossClearTally;

typedef struct {
    /* 0x000 */ ScreenFadeState screenFader;
    /* 0x00C */ SpriteInstance sprHeaderParts[3];
    /* 0x084 */ SpriteInstance sprNamePair[2];
    /* 0x0D4 */ SpriteInstance sprTimeCaption;
    /* 0x0FC */ SpriteInstance sprTimeDigits[7];
    /* 0x214 */ SpriteInstance sprMedalPrimary;
    /* 0x23C */ SpriteInstance sprMedalSecondary;
    /* 0x264 */ SpriteInstance sprFooter;
    /* 0x28C */ int_vcount winMinX;
    /* 0x28C */ int_vcount winMinY;
    /* 0x28C */ int_vcount winMaxX;
    /* 0x28C */ int_vcount winMaxY;
    /* 0x290 */ u16 waitFrames;
    /* 0x292 */ s16 namesX;
    /* 0x294 */ u16 namesY;
    /* 0x296 */ s16 xTitleSlide;
    /* 0x298 */ s16 slideStep;
    /* 0x29A */ s16 xLeftSlide;
    /* 0x29C */ s16 xRightSlide;
    /* 0x29E */ u8 reserved29E;
    /* 0x29F */ u8 labelOffsetX;
    /* 0x29F */ u8 timeDigitsX;
} StageResults;

void BossClear_Create(s16 character1, s16 character2);
void SpecialStageEntry_Create(u16 character); // related to Special Springs
void BossClear_InitCharacterSprites(BossClearScene *strc220, s16, s16);
void BossClear_InitFloorBuffers(BossClearScene *strc220);
void BossClear_InitDebugSprites(BossClearScene *strc220);
void BossClear_TaskZoomIn(void);

#endif // INC_GAME_STAGE_CLEAR_RESULTS_H
