#include "global.h"
#include "platform/shared/color_store.h"
#include "core.h"
#include "flags.h"
#include "color.h"
#include "stage_entry.h" // StageEntry_InitSessionState
#include "palette_filter.h"
#include "mp_link_sync.h"
#include "lib/m4a/m4a.h"
#include "game/game.h"
#include "game/sa3/link_error_prompt.h"
#include "game/sa3/character_select.h"
#include "game/save.h"
#include "game/special_stage.h"
#include "game/sa3/stage/stage.h"
#include "constants/songs.h"
#include "constants/tilemaps.h"
#include "platform/shared/mod_characters.h"

typedef struct {
    /* 0x00 */ u8 *statePtr;
    /* 0x00 */ u8 variant;
    /* 0x00 */ u16 reserved6;
    /* 0x00 */ u8 *vramCursor; /* unused: was sprite video memory */
    /* 0x00 */ s32 qPosX;
    /* 0x00 */ s32 qPosY;
    /* 0x14 */ SpriteInstance sprTitle;
} VsResultTitle;

typedef struct {
    /* 0x00 */ u8 *statePtr;
    /* 0x04 */ u8 bounceIndex;
    /* 0x05 */ u8 pad05;
    /* 0x05 */ u16 holdTimer;
    /* 0x08 */ s32 qPosX;
    /* 0x05 */ s32 qPosY;
    /* 0x10 */ SpriteInstance sprBannerB;
    /* 0x38 */ SpriteInstance sprBannerA;
} VsStartBanner; /* 0x60 */

typedef struct {
    /* 0x00 */ u8 *statePtr;
    /* 0x04 */ u8 reserved4;
    /* 0x05 */ u8 pad05;
    /* 0x05 */ u16 holdFrames;
    /* 0x00 */ u8 *vramCursor; /* unused: was sprite video memory */
    /* 0x00 */ s32 qPosX;
    /* 0x00 */ s32 qPosY;
    /* 0x14 */ SpriteInstance sprTitle;
    /* 0x14 */ SpriteInstance sprBanner;
} VsResultBanner; /* 0x64 */

typedef struct {
    /* 0x00 */ u8 *statePtr;
    /* 0x00 */ u8 isPostMatch;
    /* 0x00 */ u8 pad05;
    /* 0x00 */ u16 reserved6;
    /* 0x00 */ u8 *vramCursor; /* unused: was sprite video memory */
    /* 0x00 */ PointS32 qMarkerPos[4];
    /* 0xCC */ SpriteInstance sprSlotMarkers[4];
    /* 0xCC */ SpriteInstance sprActiveMarker;
} VsSlotMarkers;

typedef struct {
    /* 0x000 */ u8 *charListIndexPtr;
    /* 0x004 */ u8 *selectStatePtr;
    /* 0x008 */ u8 reserved8;
    /* 0x009 */ u8 poseSet;
    /* 0x00C */ u8 *vramCursor; /* unused: was sprite video memory */
    /* 0x010 */ s32 *qPosXPtr;
    /* 0x014 */ s32 *qPosYPtr;
    /* 0x018 */ SpriteInstance sprPortraitParts[10];
    /* 0x1A8 */ SpriteInstance sprFrameParts[5];
} VsPortrait; /* 0x270 */

/* A locked character's sprites draw grey (the colours Colors_FillRows put in "code_2" row 5). */
static void Code2_GreyCharacter(VsPortrait *strc, u8 character, s32 count, s32 extraCount)
{
    u16 grey = Colors_Row("code_2", 5);
    for (s32 i = 0; i < count && i < (s32)ARRAY_COUNT(strc->sprPortraitParts); i++) {
        strc->sprPortraitParts[i].colors = grey;
    }
    for (s32 i = 0; character == 1 && i < extraCount && i < (s32)ARRAY_COUNT(strc->sprFrameParts); i++) {
        strc->sprFrameParts[i].colors = grey;
    }
}

typedef struct {
    /* 0x00 */ u8 panelSet[4];
    /* 0x04 */ u8 state;
    /* 0x04 */ u8 isPostMatch;
    /* 0x04 */ u16 fadeInitDone;
    /* 0x04 */ u16 qBlend;
    /* 0x04 */ s16 reserved0A;
    /* 0x0C */ u8 *vramCursor; /* unused: was sprite video memory */
    /* 0x10 */ PointS32 qPanelPos[4];
    /* 0x04 */ SpriteInstance sprPanelParts[4][8];
    /* 0x530 */ BgLayerState bgPanels;
} VsMatchupPanels; /* 0x570 */

typedef struct {
    /* 0x00 */ u8 *statePtr; // TODO: previously set as (VsResultBanner *), but changed for matching
    /* 0x04 */ u8 pad04;
    /* 0x05 */ u8 choice;
    /* 0x06 */ u16 reserved6;
    /* 0x08 */ u16 reserved8;
    /* 0x0A */ u16 windowInitDone;
    /* 0x0C */ u8 *vramCursor; /* unused: was sprite video memory */
    /* 0x0A */ s32 qWinBottom;
    /* 0x0A */ s32 pad14;
    /* 0x0A */ s32 qWinTop;
    /* 0x0A */ s32 qTitleX;
    /* 0x0A */ s32 qTitleY;
    /* 0x0A */ s32 qOptionX;
    /* 0x0A */ s32 qOptionY;
    /* 0x0A */ s32 qArrowX;
    /* 0x0A */ s32 qArrowY;
    /* 0x34 */ SpriteInstance sprChoiceA;
    /* 0x5C */ SpriteInstance sprChoiceB;
    /* 0x84 */ SpriteInstance sprChoiceC;
    /* 0xAC */ SpriteInstance sprCursor;
} VsResultMenu; /* 0xD4 */

typedef struct {
    /* 0x000 */ u8 levelId;
    /* 0x001 */ u8 syncedLevelId;
    /* 0x002 */ u8 useSaveProgress;
    /* 0x003 */ u8 zone;
    /* 0x003 */ u8 act;
    /* 0x005 */ u8 language;
    /* 0x006 */ u8 zonesUnlocked;
    /* 0x007 */ s8 actsAvailable[7];
    /* 0x00E */ u16 qBlend;
    /* 0x010 */ u16 fadeInitDone;
    /* 0x010 */ s16 reserved12;
    /* 0x014 */ s32 reserved14;
    /* 0x018 */ s32 reserved18;
    /* 0x01C */ s32 reserved1C;
    /* 0x020 */ s32 qLabelX;
    /* 0x024 */ s32 qLabelY;
    /* 0x028 */ s32 qWaitIconX;
    /* 0x02C */ s32 qWaitIconY;
    /* 0x030 */ s32 qHeaderX;
    /* 0x034 */ s32 qHeaderY;
    /* 0x034 */ s32 qArrowLeftX;
    /* 0x034 */ s32 qArrowLeftY;
    /* 0x034 */ s32 qArrowRightX;
    /* 0x034 */ s32 qArrowRightY;
    /* 0x048 */ SpriteInstance sprLabel;
    /* 0x070 */ SpriteInstance sprSeparator;
    /* 0x098 */ SpriteInstance sprZoneName;
    /* 0x0C0 */ SpriteInstance sprActName;
    /* 0x0E8 */ SpriteInstance sprHeaderFrame;
    /* 0x110 */ SpriteInstance sprHeader;
    /* 0x138 */ SpriteInstance sprArrow;
    /* 0x160 */ BgLayerState bgBackdrop;
    /* 0x1A0 */ BgLayerState bgForeground;
} VsCourseSelect; /* 0x1E0 */

void CharPortrait_Create(void *charListIndexPtr, void *selectStatePtr, void *qPosXPtr, void *qPosYPtr);
void CharPortrait_TaskUpdate(void);
void CharPortrait_PickPoseSet(VsPortrait *strc);
void CharPortrait_TaskRestart(void);
void CharPortrait_OnDestroy(TaskNode *t);
void VsStartBanner_Create(u8 *someData);
void VsStartBanner_TaskAwaitConfirm(void);
bool32 VsSlotMarkers_StepSlide(VsSlotMarkers *strc);
void VsSlotMarkers_Display(VsSlotMarkers *strc);
void VsResultTitle_Create(u8 *someData);
void VsResultBanner_Create(void *someStruct);
void VsResultMenu_Create(u8 *someData); // prev. void VsResultMenu_Create(VsResultBanner *someStruct);
void VsResultMenu_InitSprites(VsResultMenu *strc);
void VsSlotMarkers_TaskHold(void);
void VsResultMenu_TaskOpenWindow(void);
void VsResultMenu_TaskSlideIn(void);
void VsResultMenu_TaskChoose(void);
void VsResultMenu_TaskSyncChoice(void);
void VsResultMenu_TaskCloseWindow(void);
void VsResultMenu_TaskFinish(void);
void VsResultMenu_RecordResult(VsResultMenu *unused);
void VsResultMenu_DisplayArrows(VsResultMenu *strc);
void VsResultMenu_DisplayOptions(VsResultMenu *strc);
void VsMatchup_ResetState(VsMatchupPanels *strc);
void VsResultMenu_DisplayTitle(VsResultMenu *strc);
bool32 VsResultMenu_StepTitleSlide(VsResultMenu *strc);
void VsResultMenu_OnDestroy(TaskNode *t);
bool32 VsResultMenu_StepOptionsSlide(VsResultMenu *strc);
void VsMatchup_TaskWaitOverlay(void);
void VsStartBanner_TaskBounce(void);
bool32 VsStartBanner_StepDrop(VsStartBanner *strc);
void VsResultTitle_Display(VsResultTitle *strc);
bool32 VsResultTitle_StepSlide(VsResultTitle *strc);
void VsSlotMarkers_Create(u8 *param1, u8 param2);
void VsConfirmPrompt_Create(u8 *someData);
void VsConfirmPrompt_TaskSyncChoice(void);
void VsResultBanner_TaskSyncPeers(void);
void VsConfirmPrompt_TaskAwaitChoice(void);
void VsResultTitle_TaskHold(void);
void VsConfirmPrompt_Display(VsResultTitle *strc);
void VsResultBanner_Display(VsResultBanner *strc);
bool32 VsResultBanner_StepSlide(VsResultBanner *strc);
void VsResultBanner_TaskSlideIn(void);
void VsStartBanner_TaskFinish(void);
void VsStartBanner_TaskTimeout(void);
void VsSlotMarkers_TaskSlideIn(void);
void VsResultTitle_TaskSlideIn(void);
void VsMatchup_TaskFinish(void);
void VsResultTitle_OnDestroy(TaskNode *t);
bool32 VsConfirmPrompt_StepSlide(VsResultTitle *strc);
void VsConfirmPrompt_OnDestroy(TaskNode *t);
void VsResultBanner_TaskHold(void);
void VsResultBanner_OnDestroy(TaskNode *t);
void VsSlotMarkers_OnDestroy(TaskNode *t);
void VsStartBanner_TaskDropIn(void);
void VsStartBanner_OnDestroy(TaskNode *t);

void VsCourseSelect_Create(u8 useSaveProgress);

void VsCourseSelect_InitSprites(VsCourseSelect *strc);
void VsCourseSelect_InitListBg(VsCourseSelect *strc);
void VsCourseSelect_TaskInitBackground(void);
void VsCourseSelect_TaskSlideIn(void);
void VsCourseSelect_TaskFirstFrame(void);
void VsCourseSelect_TaskBrowse(void);
void VsCourseSelect_TaskZoneFadeOut(void);
void VsCourseSelect_TaskZoneFadeIn(void);
void VsCourseSelect_TaskAwaitStartSignal(void);
void VsCourseSelect_TaskFadeToStart(void);
s32 VsCourseSelect_HandleActInput(VsCourseSelect *strc);
s32 VsCourseSelect_HandleZoneInput(VsCourseSelect *strc);
void VsCourseSelect_DisplayLevelLabel(VsCourseSelect *strc);
void VsCourseSelect_DisplayArrows(VsCourseSelect *strc);
void VsCourseSelect_TaskAbort(void);
void VsCourseSelect_TaskReturnToStatus(void);
void VsCourseSelect_TaskAwaitStartAck(void);
void VsCourseSelect_TaskStartLevel(void);
void VsCourseSelect_DisplayWaitIcon(VsCourseSelect *strc);
void VsCourseSelect_DisplayHeader(VsCourseSelect *strc);
s32 VsCourseSelect_StepHeaderSlide(VsCourseSelect *strc);
bool32 VsCourseSelect_StepLabelSlide(VsCourseSelect *strc);
void VsCourseSelect_OnDestroy(TaskNode *t);

void CharPortrait_LoadSprites(VsPortrait *strc);
bool32 CharPortrait_UpdateAndDisplay(VsPortrait *strc);

void VsMatchup_InitBackdrop(VsMatchupPanels *strc);
void VsMatchup_InitPanelSprites(VsMatchupPanels *strc);
void VsMatchup_TaskAssignInputs(void);
void VsMatchup_TaskFadeIn(void);
void VsMatchup_TaskFadeOut(void);
bool32 VsMatchup_StepPanelSlide(VsMatchupPanels *strc);
void VsMatchup_DisplayPanels(VsMatchupPanels *strc);
void VsMatchup_TaskSlideIn(void);
void VsMatchup_OnDestroy(TaskNode *t);

extern void StageEntry_StartMultiplayerLevel(u16 level);
extern s16 MpLobby_HostSendStageChoice(u8);
extern s16 MpLobby_HostClearStageChoice();
extern s16 MpLobby_HostConfirmStageChoice();
extern s16 MpLobby_ClientPollStageChoice();
extern s16 MpLobby_ClientPollStageConfirm();
extern s16 MpLobby_HostPollCharLockDone();
extern s16 MpLobby_ClientPollCharLock();
extern s16 MpLobby_SendCharLock();
extern s16 MpLobby_PollCharLockDoneAck();
extern s16 MpLobby_PollStageChoiceAck();
extern void MpLobby_ResetLink();
extern s16 MpLobby_CheckLink();
extern VsOpponentRecord *SaveGame_FindOrAddVsRecord(u32 param0, u16 *param1);
extern void NewGameOpeningEnding_Create(void);
extern void LinkLobby_CreateConnectionCheck(u8 param0);
extern void VsStartBanner_Display(VsStartBanner *strc);
extern void LinkError_Show(void);

extern const u8 gLinkLobbyPeerCharacters[4];

extern u16 PaletteFilter_MapColor(s32);

extern const TileLoadEntryAnimFirst kVsCourseSelectLabelAnims[2][2];
extern const TileLoadEntryAnimFirst kVsCourseSelectSeparatorAnims[2];
extern const TileLoadEntryAnimFirst kVsCourseSelectArrowAnim;
extern const TileLoadEntryAnimFirst kVsCourseSelectHeaderAnims[3];
extern const TileLoadEntryAnimFirst kTimeRecordDigitTileLoad;

extern const u8 kCharPortraitPartCounts[6];
extern const u8 kCharPortraitAltPartCounts[6];
extern const u8 kCharPortraitPairCountsA[3];
extern const u8 kCharPortraitPairCountsB[3];
extern const u8 kCharPortraitPairCountsC[3];
extern const u8 kCharPortraitLockedPalSlots[PLAYABLE_COUNT];
extern ColorBits kCharPortraitLockedPalette[1 * PAL_BANK_COLORS];
extern const u8 kCharacterSelectUnlockBits[PLAYABLE_COUNT];
extern const TileLoadEntryAnimFirst *kVsMatchupPanelAnims[5];
extern const u8 kVsMatchupPanelPartCounts[5];
extern const u8 kVsMatchupPanelSetByCharacter[PLAYABLE_COUNT];
extern TileLoadEntryAnimFirst kVsStartBannerAnims[2];
extern const u8 kVsStartBannerBounceY[12];
extern const TileLoadEntryAnimFirst kVsSlotMarkerAnims[5];
extern TileLoadEntryAnimFirst kVsResultTitleAnims[2];
extern TileLoadEntryAnimFirst kVsResultBannerAnims[24];
extern const ColorBits kVsResultMenuObjPalette[10 * PAL_BANK_COLORS];
extern const ColorBits kVsResultMenuObjPaletteExtra[4 * PAL_BANK_COLORS];
extern const TileLoadEntryAnimFirst kVsResultMenuAnims[48];
extern const ColorBits *kVsMatchupBgPalettes[13];
extern const TileLoadEntryAnimFirst *kCharPortraitAnims[];
extern const TileLoadEntryAnimFirst *kCharPortraitAnimsAlt[];
extern const TileLoadEntryAnimFirst *kCharPortraitPairAnims[];

void CharPortrait_LoadSprites(VsPortrait *strc)
{
    const TileLoadEntryAnimFirst *altAnims;
    PlayableId character;
    u8 partIndex;
    u8 partCount;
    const TileLoadEntryAnimFirst *anims;
    const TileLoadEntryAnimFirst *unusedAnim;
    const TileLoadEntryAnimFirst *partAnim;

    character = kCharSelectSlotCharacters[*strc->charListIndexPtr];
    if (*strc->selectStatePtr > 0x15U) {
        partCount = kCharPortraitAltPartCounts[character];
        anims = kCharPortraitAnimsAlt[character];
    } else {
        partCount = kCharPortraitPartCounts[character];
        anims = kCharPortraitAnims[character];
    }
    for (partIndex = 0; partIndex < partCount; partIndex++) {
        SpriteInstance *s = &strc->sprPortraitParts[partIndex];
        s->animId = anims[partIndex].animId;
        s->variant = anims[partIndex].variant;
        s->lastVariantId = -1;
        s->x = I(*strc->qPosXPtr);
        s->y = I(*strc->qPosYPtr);
        s->oamOrderBits = 0x40;
        s->scriptPos = 0;
        s->qFrameTimer = 0;
        s->playbackRate = 0x10;
        s->frameFlags = 0;
        SpriteAnim_Step(s);
    }
    if ((u32)*strc->selectStatePtr > 0x15U) {
        partCount = kCharPortraitAltPartCounts[5];
        altAnims = kCharPortraitAnimsAlt[5];
    } else {
        partCount = kCharPortraitPartCounts[5];
        altAnims = kCharPortraitAnims[5];
    }

    for (partIndex = 0; partIndex < partCount; partIndex++) {
        SpriteInstance *s = &strc->sprFrameParts[partIndex];
        partAnim = &altAnims[partIndex];
        s->animId = partAnim->animId;
        s->variant = partAnim->variant;
        s->lastVariantId = -1;
        s->x = I(*strc->qPosXPtr);
        s->y = I(*strc->qPosYPtr);
        s->oamOrderBits = 0x40;
        s->scriptPos = 0;
        s->qFrameTimer = (s16)0;
        s->playbackRate = 0x10;
        s->frameFlags = (u32)0;
        SpriteAnim_Step(s);
    }
}

void CharPortrait_TaskUpdate(void)
{
    VsPortrait *strc = TASK_PAYLOAD(gRunningTask);
    u8 *out;

    if (CharPortrait_UpdateAndDisplay(strc) != 0) {
        u32 a, b;
        u32 *posXPtr;

        if (*strc->selectStatePtr >= 22 && *strc->selectStatePtr <= 28) {
            CharPortrait_PickPoseSet(strc);
        }

        a = (*strc->qPosXPtr + 0x3C00);
        b = 0x16800U;
        out = strc->selectStatePtr;
        posXPtr = (u32 *)strc->qPosXPtr;
        if (a > b) {
            if (*out == 29 || *out >= 36) {
                if (*out == 36) {
                    *out = 37;
                    Tasks_Kill(gRunningTask);
                    return;
                } else {
                    *out = 36;
                    Tasks_Kill(gRunningTask);
                    return;
                }
            }
            if (*out == 4) {
                gRunningTask->entryFn = CharPortrait_TaskRestart;
                return;
            }
        }
        if (*out == 0x1F) {
            if ((u32)(*posXPtr + 0x3C00) > 0x16800U) {
                Tasks_Kill(gRunningTask);
                return;
            }
            gRunningTask->entryFn = CharPortrait_TaskRestart;
        }
    }
}

void CharPortrait_PickPoseSet(VsPortrait *strc)
{
    u32 playerCharA;
    u8 *unusedPtr;
    u32 playerCharB;
    u8 poseSetValue;

    playerCharA = 0;
    playerCharB = 0;
    if (PLAY_MODE_IS_SOLO(ACTIVE_PLAY_MODE)) {
        playerCharA = gPlayers[PLAYER_SLOT_A].identityBits.character;
        playerCharB = gPlayers[PLAYER_SLOT_B].identityBits.character;
    } else if (ACTIVE_PLAY_MODE == GAME_MODE_MP_MULTI_PACK) {
        if ((gStageData.playerIndex == PLAYER_SLOT_A) || (gStageData.playerIndex == PLAYER_SLOT_C)) {
            playerCharA = (u32)gMpLinkSyncSession.slotCharacters[0];
            playerCharB = gMpLinkSyncSession.slotCharacters[2];
        } else {
            playerCharA = (u32)gMpLinkSyncSession.slotCharacters[1];
            playerCharB = gMpLinkSyncSession.slotCharacters[3];
        }
    } else if (ACTIVE_PLAY_MODE == GAME_MODE_MP_STORY_COOP) {
        s16 playerIndex = gStageData.playerIndex;
        s16 partnerIndex = (gStageData.playerIndex + 1) & 1;
        playerCharA = gPlayers[playerIndex].identityBits.character;
        playerCharB = gPlayers[partnerIndex].identityBits.character;
    }

    if ((playerCharA == 0) || (playerCharB == 0)) {
        if ((playerCharA == 2) || (playerCharB == 2)) {
            poseSetValue = 2;
        } else if ((playerCharA == 3) || (playerCharB == 3)) {
            poseSetValue = 3;
        } else if ((playerCharA == 4) || (playerCharB == 4)) {
            poseSetValue = 4;
        } else {
            poseSetValue = 1;
        }
    } else if (((playerCharA == 4) && (playerCharB == 1)) || ((playerCharA == 1) && (playerCharB == 4))) {
        poseSetValue = 5;
    } else {
        poseSetValue = 1;
    }
    strc->poseSet = poseSetValue;
}

bool32 CharPortrait_UpdateAndDisplay(VsPortrait *strc)
{
    SpriteInstance *s;
    s16 unusedS16A;
    s16 unusedS16B;
    s32 unusedS32;
    u8 unusedByteA;
    u8 unusedByteB;
    u8 stateByte;
    u8 unusedByteC;
    u8 unusedByteD;
    u8 partIndex;
    TileLoadEntryAnimFirst *unusedInfoA;
    TileLoadEntryAnimFirst *unusedInfoB;
    u8 charId = kCharSelectSlotCharacters[*strc->charListIndexPtr];

    u32 partCount = 0;
    u32 extraPartCount = 0;
    u32 isDimmed = 0;
    s16 playerIndex = gStageData.playerIndex;
    const TileLoadEntryAnimFirst *anims = 0;
    const TileLoadEntryAnimFirst *extraAnims = 0;
    if ((s32)playerIndex < 2) {
        if ((((u32)(u8)(*strc->selectStatePtr - 0xC) < 8) && (I(*strc->qPosXPtr) > 0x78))
            || (((u32)*strc->selectStatePtr > 0x13U) && (*strc->selectStatePtr != 0x1C) && ((charId != gPlayers[playerIndex].identityBits.character)))) {
            isDimmed = 1;
        }
    } else {
        if ((((u32)(u8)(*strc->selectStatePtr - 0xC) < 8) && (I(*strc->qPosXPtr) > 0x78))
            || (((u32)*strc->selectStatePtr > 0x13U) && (*strc->selectStatePtr != 0x1C) && (charId != (gPlayers[1 & playerIndex].identityBits.character)))) {
            isDimmed = 1;
        }
    }

    if ((*strc->selectStatePtr == 0x16 || *strc->selectStatePtr == 0x17 || *strc->selectStatePtr == 0x18 || *strc->selectStatePtr == 0x19 || *strc->selectStatePtr == 0x1A
         || *strc->selectStatePtr == 0x1B || *strc->selectStatePtr == 0x1C)) {
        if (!(*strc->selectStatePtr == 0x19 || *strc->selectStatePtr == 0x1A || *strc->selectStatePtr == 0x1B)) {
            if (strc->poseSet != 1) {
                s32 poseSetValue = *(vu8 *)&strc->poseSet;
                switch (poseSetValue) {
                    case 2: {
                        if (charId == 0) {
                            partCount = kCharPortraitPairCountsA[0];
                            anims = kCharPortraitPairAnims[0];
                        } else {
                            partCount = kCharPortraitPairCountsB[0];
                            anims = kCharPortraitPairAnims[1];
                        }

                        *strc->qPosXPtr = Q(DISPLAY_CENTER_X);
                        *strc->qPosYPtr = Q(DISPLAY_CENTER_Y);
                    } break;

                    case 3: {
                        if (charId == 0) {
                            partCount = kCharPortraitPairCountsA[1];
                            anims = kCharPortraitPairAnims[4];
                        } else {
                            partCount = kCharPortraitPairCountsB[1];
                            anims = kCharPortraitPairAnims[5];
                        }
                        *strc->qPosXPtr = Q(DISPLAY_CENTER_X);
                        *strc->qPosYPtr = Q(DISPLAY_CENTER_Y);
                    } break;

                    case 4: {
                        if (charId == 0) {
                            partCount = kCharPortraitPairCountsA[2];
                            anims = kCharPortraitPairAnims[2];
                        } else {
                            partCount = kCharPortraitPairCountsB[2];
                            anims = kCharPortraitPairAnims[3];
                        }
                        *strc->qPosXPtr = Q(DISPLAY_CENTER_X);
                        *strc->qPosYPtr = Q(DISPLAY_CENTER_Y);
                    } break;

                    case 5: {
                        if (charId == 1) {
                            partCount = (u32)kCharPortraitPairCountsC[0];
                            extraPartCount = (u32)kCharPortraitPairCountsC[2];
                            anims = kCharPortraitPairAnims[7];
                            extraAnims = kCharPortraitPairAnims[8];
                        } else {
                            partCount = (u32)kCharPortraitPairCountsC[1];
                            anims = kCharPortraitPairAnims[6];
                        }
                        *strc->qPosXPtr = Q(DISPLAY_CENTER_X);
                        *strc->qPosYPtr = Q(DISPLAY_CENTER_Y);
                    } break;
                }
            } else {
                goto block_46;
            }
        } else {
            goto block_41;
        }
    } else if (*strc->selectStatePtr == 0x19 || *strc->selectStatePtr == 0x1A || *strc->selectStatePtr == 0x1B) {
    block_41:
        strc->poseSet = 0;
        isDimmed = 0;
        {
            u32 stateValue = *strc->selectStatePtr;
            if (stateValue == 0x1B) {
                strc->poseSet = 1;
            }
        }
        goto block_46;
    } else {
        if (*strc->selectStatePtr == 0x1C) {
            isDimmed = 0;
            strc->poseSet = 1;
        }

    block_46:
        if (strc->poseSet == 1) {
            partCount = kCharPortraitAltPartCounts[charId];
            extraPartCount = kCharPortraitAltPartCounts[5];
            anims = kCharPortraitAnimsAlt[charId];
            extraAnims = kCharPortraitAnimsAlt[5];
        } else {
            partCount = kCharPortraitPartCounts[charId];
            extraPartCount = kCharPortraitPartCounts[5];
            anims = kCharPortraitAnims[charId];
            extraAnims = kCharPortraitAnims[5];
            strc->poseSet = 0;
        }
    }

    for (partIndex = 0; partIndex < partCount; partIndex++) {
        {
            s = &strc->sprPortraitParts[partIndex];
            s->animId = anims[partIndex].animId;
            s->variant = anims[partIndex].variant;
            s->lastVariantId = -1;
            s->colors = COLORS_NONE;
            s->x = (s16)((s32)*strc->qPosXPtr >> 8);
            s->y = (s16)((s32)*strc->qPosYPtr >> 8);
            if (charId != gPlayers[PLAYER_SLOT_A].identityBits.character) {
                s->oamOrderBits = SPRITE_OAM_ORDER_BITS(2);
            } else {
                s->oamOrderBits = SPRITE_OAM_ORDER_BITS(1);
            }
            s->scriptPos = 0;
            s->qFrameTimer = 0;
            s->playbackRate = 0x10;
            s->frameFlags = 0;
            if (isDimmed != 0) {
                s->frameFlags = 0x400;
            } else {
                s->frameFlags = 0;
            }
            SpriteAnim_Step(s);
            SpriteDraw_Emit(s);
        }
    }
    if (charId == 1) {
        for (partIndex = 0; partIndex < extraPartCount; partIndex++) {
            u16 chara;
            s = &strc->sprFrameParts[partIndex];
            s->animId = extraAnims[partIndex].animId;
            s->variant = extraAnims[partIndex].variant;
            s->lastVariantId = -1;
            s->colors = COLORS_NONE;
            s->x = I(*strc->qPosXPtr);
            s->y = I(*strc->qPosYPtr);
            chara = gPlayers[PLAYER_SLOT_A].identityBits.character;
            if (charId != chara) {
                s->oamOrderBits = SPRITE_OAM_ORDER_BITS(2);
            } else {
                s->oamOrderBits = SPRITE_OAM_ORDER_BITS(1);
            }
            s->scriptPos = 0;
            s->qFrameTimer = 0;
            s->playbackRate = 0x10;
            s->frameFlags = 0;
            if (isDimmed != 0) {
                s->frameFlags = 0x400;
            } else {
                s->frameFlags = 0;
            }
            SpriteAnim_Step(s);
            SpriteDraw_Emit(s);
        }
        if (PLAY_MODE_IS_SOLO_OR_COOP(ACTIVE_PLAY_MODE)) {
            if (!(ACTIVE_SAVE_PTR->characterUnlockMask & kCharacterSelectUnlockBits[charId]) && ((u32)(u8)(*strc->selectStatePtr - 0x19) > 2U)) {
                /* a locked character is drawn grey */
                Colors_FillRows("code_2", (const u16 *)(kCharPortraitLockedPalette), 0x50U, 0x10U);
                Code2_GreyCharacter(strc, charId, partCount, extraPartCount);
            }
        } else {
            goto ret_1;
        }
    }
    {
        u8 gameMode = ACTIVE_PLAY_MODE;
        if (((u32)gameMode <= 5U) && !(ACTIVE_SAVE_PTR->characterUnlockMask & kCharacterSelectUnlockBits[charId])) {
            stateByte = *strc->selectStatePtr;
            if ((u32)(u8)(stateByte - 25) > 2U) {
                if (((u32)stateByte > 19) && (gameMode == GAME_MODE_MP_STORY_COOP)) {
                    LinkError_Show();
                    return 0U;
                }
                Colors_FillRows("code_2", (const u16 *)(kCharPortraitLockedPalette), 0x50U, 0x10U);
                Code2_GreyCharacter(strc, charId, partCount, extraPartCount);
            }
        }
    }
ret_1:

    return 1U;
}

void CharPortrait_Create(void *charListIndexPtr, void *selectStatePtr, void *qPosXPtr, void *qPosYPtr)
{
    VsPortrait *portrait;

    portrait = TASK_PAYLOAD(Tasks_Spawn(CharPortrait_TaskUpdate, sizeof(VsPortrait), 0xFFU, 0U, CharPortrait_OnDestroy));
    portrait->poseSet = 0;
    portrait->selectStatePtr = selectStatePtr;
    portrait->charListIndexPtr = charListIndexPtr;
    portrait->reserved8 = 0;
    portrait->qPosXPtr = qPosXPtr;
    portrait->qPosYPtr = qPosYPtr;
    CharPortrait_LoadSprites(portrait);
}

void CharPortrait_TaskRestart(void)
{
    VsPortrait *strc = TASK_PAYLOAD(gRunningTask);

    if (*strc->selectStatePtr == 4) {
        strc->reserved8 = 0;
        *strc->selectStatePtr = 8;
    } else {
        strc->reserved8 = 1;
        *strc->selectStatePtr = 14;
    }

    CharPortrait_UpdateAndDisplay(strc);
    gRunningTask->entryFn = CharPortrait_TaskUpdate;
}

void CharPortrait_OnDestroy(TaskNode *t) { }

void VsMatchup_Create(u8 isPostMatch)
{
    VsMatchupPanels *strc;

    gDisplayControl = DISPCNT_OBJ_ON | DISPCNT_BG0_ON | DISPCNT_OBJ_1D_MAP | DISPCNT_MODE_1;
    strc = TASK_PAYLOAD(Tasks_Spawn(VsMatchup_TaskAssignInputs, sizeof(VsMatchupPanels), 0x2100U, 0U, VsMatchup_OnDestroy));
    DmaFill32(3, 0, BG_CHAR_ADDR_FROM_BGCNT(2), 0x40);

    gBgFillTiles[2] = 0;
    gBgFillRects[2][0] = 0;
    gBgFillRects[2][1] = 0;
    gBgFillRects[2][2] = -1;
    gBgFillRects[2][3] = 0x40;
    gBgFillTiles[1] = 0;
    gBgFillRects[1][0] = 0;
    gBgFillRects[1][1] = 0;
    gBgFillRects[1][2] = -1;
    gBgFillRects[1][3] = 0x40;
    gBgFillTiles[0] = 0;
    gBgFillRects[0][0] = 0;
    gBgFillRects[0][1] = 0;
    gBgFillRects[0][2] = -1;
    gBgFillRects[0][3] = 0x40;
    strc->isPostMatch = isPostMatch;

    VsMatchup_ResetState(strc);
    VsMatchup_InitPanelSprites(strc);
    VsMatchup_InitBackdrop(strc);

    {
        int pi;
        for (pi = 0; pi < MULTI_SIO_PLAYERS_MAX; pi++) {
            u16 mpBgId = ModChar_MpBgColors(gPlayers[pi].identityBits.character);
            const ColorList *cl = (mpBgId != COLORS_NONE) ? Colors_Get(mpBgId) : NULL;
            const ColorBits *src = (cl != NULL && cl->count >= 16) ? (const ColorBits *)cl->c555 : kVsMatchupBgPalettes[CHARACTER_SONIC];
            u16 offset = (u16)(pi * 0x10U);
            if (0x10000 & gCoreFlags) {
                PaletteFilter_UploadBgThroughMap(src, offset, 0x10U);
            } else {
                DmaCopy16(3, src, &gBgPaletteShadow[offset], 0x20);
                gCoreFlags |= SYS_FLAG_BG_PAL_DIRTY;
            }
        }
    }
    m4aMPlayAllStop();

    if (strc->isPostMatch == 0) {
        m4aSongNumStart(BGM_VS_MUSIC_2);
        return;
    }

    m4aSongNumStart(BGM_VS_MUSIC_3);
}

void VsMatchup_InitBackdrop(VsMatchupPanels *matchup)
{
    BgLayerState *bg;

    gBgControlRegs[0] = BGCNT_TXT256x512 | BGCNT_SCREENBASE(24) | BGCNT_CHARBASE(0) | BGCNT_PRIORITY(3);
    gBgScrollShadow[0][0] = 0;
    gBgScrollShadow[0][1] = 0;
    bg = &matchup->bgPanels;
    bg->tileGfx.dstAddr = BG_CHAR_ADDR(0);
    bg->tileGfx.animId = 0;
    bg->vramMap = BG_SCREEN_ADDR(24);
    bg->reserved18 = 0;
    bg->reserved1A = 0;
    bg->mapAssetId = TILEMAP_MULTI_VS_BACKDROP;
    bg->srcTileX = 0;
    bg->srcTileY = 0;
    bg->destTileX = 0;
    bg->destTileY = 0;
    bg->viewTilesX = 30;
    bg->viewTilesY = 40;
    bg->paletteOffset = 0;
    bg->flags = 0;
    BgLayer_RenderTilemap(bg);

    gBgControlRegs[1] = BGCNT_TXT256x512 | BGCNT_SCREENBASE(24) | BGCNT_CHARBASE(0) | BGCNT_PRIORITY(0);
    gBgScrollShadow[1][0] = 0;
    gBgScrollShadow[1][1] = DISPLAY_HEIGHT;
    bg->tileGfx.dstAddr = BG_CHAR_ADDR(0);
    bg->tileGfx.animId = 0;
    bg->vramMap = BG_SCREEN_ADDR(24);
    bg->reserved18 = 0;
    bg->reserved1A = 0;
    bg->mapAssetId = TILEMAP_MULTI_VS_BACKDROP;
    bg->srcTileX = 0;
    bg->srcTileY = 0;
    bg->destTileX = 0;
    bg->destTileY = 0;
    bg->viewTilesX = 30;
    bg->viewTilesY = 80;
    bg->paletteOffset = 0;
    bg->flags = 1;
    BgLayer_RenderTilemap(bg);

    CpuFill16(0xD, (void *)(VRAM + 0xC7FC), 4);
}

void VsMatchup_InitPanelSprites(VsMatchupPanels *strc)
{
    s32 unusedS32;
    u8 *unusedPtrA;
    SpriteInstance *s;
    u8 *unusedPtrB;
    u8 *unusedPtrC;
    u8 partIndex;
    u8 panelIndex;
    const TileLoadEntryAnimFirst *anims;

    for (panelIndex = 0; panelIndex < 4; panelIndex++) {
        for (partIndex = 0; partIndex < kVsMatchupPanelPartCounts[strc->panelSet[panelIndex]]; partIndex++) {
            s = &strc->sprPanelParts[panelIndex][partIndex];
            anims = kVsMatchupPanelAnims[strc->panelSet[panelIndex]];
            s->animId = anims[partIndex].animId;
            s->variant = anims[partIndex].variant;
            s->lastVariantId = -1;
            s->x = I(strc->qPanelPos[panelIndex].x);
            s->y = I(strc->qPanelPos[panelIndex].y);
            s->oamOrderBits = 0x280;
            s->scriptPos = 0;
            s->qFrameTimer = 0;
            s->playbackRate = 0x10;
            s->frameFlags = 0x1000;
            if (1 & panelIndex) {
                s->frameFlags = 0x400;
                s->frameFlags |= 0x1000;
            }
            s->hitboxSlots[0].index = -1;
            SpriteAnim_Step(s);
        }
    }

}

void VsMatchup_TaskAssignInputs(void)
{
    // NOTE: strc is unused in this function, but needs be to defined for the function to match!
    VsMatchupPanels *strc = TASK_PAYLOAD(gRunningTask);
    s16 playerIndex = gStageData.playerIndex;
    u8 i;

    if (MpLobby_CheckLink() < 0) {
        TASKS_DESTROY_EVERY();
        BG_UPDATE_QUEUE_STALL();
        gBgSpriteListCount = 0;
        VRAM_COPY_QUEUE_STALL();
        ConnectionStatus_Create(LINK_ERROR_VARIANT_3);
        return;
    }

    gPlayers[playerIndex].identityBits.inputSource = 1;

    for (i = 0; i < 4; i++) {
        if (playerIndex != i) {
            if (BIT_EXTRACT(gMpLinkSyncSession.connectedMask, i)) {
                gPlayers[i].identityBits.inputSource = 3;
            } else {
                gPlayers[i].identityBits.inputSource = 2;
            }
        }
    }

    gRunningTask->entryFn = VsMatchup_TaskFadeIn;
}

void VsMatchup_TaskFadeIn(void)
{
    VsMatchupPanels *strc = TASK_PAYLOAD(gRunningTask);
    if (MpLobby_CheckLink() < 0) {
        TASKS_DESTROY_EVERY();
        BG_UPDATE_QUEUE_STALL();
        gBgSpriteListCount = 0;
        VRAM_COPY_QUEUE_STALL();
        ConnectionStatus_Create(LINK_ERROR_VARIANT_3);
        return;
    }
    if (strc->fadeInitDone == 0) {
        gDisplayControl |= DISPCNT_WIN0_ON;
        gWindowRegs[0] = WIN_RANGE(0, DISPLAY_WIDTH);
        gWindowRegs[2] = WIN_RANGE(0, DISPLAY_HEIGHT);
        gWindowRegs[4] |= 0x3F;
        gWindowRegs[5] |= 0x1F;
        gBlendRegs.ctrlBits = 0x3FFF;
        gBlendRegs.fadeAmount = 0x10;
        strc->qBlend = 0x1000;
        strc->fadeInitDone = 1;
    }

    VsMatchup_StepPanelSlide(strc);
    VsMatchup_DisplayPanels(strc);

    if (gBlendRegs.fadeAmount != 0) {
        gBlendRegs.fadeAmount = (strc->qBlend >> 8);
        strc->qBlend -= Q(1);
    } else {
        strc->fadeInitDone = 0;
        gBlendRegs.fadeAmount = 0;
        gRunningTask->entryFn = VsMatchup_TaskSlideIn;
    }
}

void VsMatchup_TaskWaitOverlay(void)
{
    VsMatchupPanels *strc = TASK_PAYLOAD(gRunningTask);

    if (MpLobby_CheckLink() < 0) {
        TASKS_DESTROY_EVERY();
        BG_UPDATE_QUEUE_STALL();
        gBgSpriteListCount = 0;
        VRAM_COPY_QUEUE_STALL();
        ConnectionStatus_Create(LINK_ERROR_VARIANT_3);
        return;
    }

    VsMatchup_DisplayPanels(strc);

    if ((strc->state == 10) || (strc->state == 9 && strc->isPostMatch != 0) || ((strc->state == 11) && (strc->isPostMatch != 0))) {
        gRunningTask->entryFn = VsMatchup_TaskFadeOut;
    } else if (strc->state == 0) {
        TaskNode **matchingTaskRef;
        u8 slot;

        strc->reserved0A = 0;
        strc->fadeInitDone = 0;
        strc->qBlend = 0;
        strc->state = 0;

        slot = 0;
        matchingTaskRef = &gRunningTask;
        for (slot = 0; slot < 4; slot++) {
            s32 index = gLinkLobbyPeerCharacters[slot];
            strc->panelSet[slot] = kVsMatchupPanelSetByCharacter[index];
        }
        strc->qPanelPos[0].x = -0x8200;
        strc->qPanelPos[0].y = 0x5000;
        strc->qPanelPos[2].x = -0x8200;
        strc->qPanelPos[2].y = 0xA000;
        strc->qPanelPos[1].x = 0x17200;
        strc->qPanelPos[1].y = 0x5000;
        strc->qPanelPos[3].x = 0x17200;
        strc->qPanelPos[3].y = 0xA000;
        (*matchingTaskRef)->entryFn = VsMatchup_TaskSlideIn;
    }
}

void VsMatchup_TaskFadeOut(void)
{
    VsMatchupPanels *strc = TASK_PAYLOAD(gRunningTask);

    if (MpLobby_CheckLink() < 0) {
        TASKS_DESTROY_EVERY();
        BG_UPDATE_QUEUE_STALL();
        gBgSpriteListCount = 0;
        VRAM_COPY_QUEUE_STALL();
        ConnectionStatus_Create(LINK_ERROR_VARIANT_3);
        return;
    }

    if (strc->fadeInitDone == 0) {
        gDisplayControl |= DISPCNT_WIN0_ON;
        gWindowRegs[0] = WIN_RANGE(0, DISPLAY_WIDTH);
        gWindowRegs[2] = WIN_RANGE(0, DISPLAY_HEIGHT);
        gWindowRegs[4] |= 0x3F;
        gWindowRegs[5] |= 0x1F;
        gBlendRegs.ctrlBits = 0x3FFF;
        strc->qBlend = gBlendRegs.fadeAmount << 8;
        strc->fadeInitDone = 1;
    }
    VsMatchup_DisplayPanels(strc);
    if (gBlendRegs.fadeAmount < 0x10) {
        gBlendRegs.fadeAmount = (strc->qBlend >> 8);
        if (strc->state == 11) {
            strc->qBlend += 0x20;
        } else {
            strc->qBlend += 0x100;
        }
    } else {
        gBlendRegs.fadeAmount = 0x10;
        strc->state = 0xA;
        gRunningTask->entryFn = VsMatchup_TaskFinish;
    }
}

u32 VsMatchup_StepPanelSlide(VsMatchupPanels *strc)
{
    u8 count = 0;

    if (strc->qPanelPos[0].x < 0x7800) {
        strc->qPanelPos[0].x += 0xC00;
        if (strc->qPanelPos[0].x > 0x7800) {
            strc->qPanelPos[0].x = 0x7800;
            count = 1;
        }
    } else {
        strc->qPanelPos[0].x = 0x7800;
        count = 1;
    }

    if (strc->qPanelPos[2].x < 0x7800) {
        strc->qPanelPos[2].x += 0x780;
        if (strc->qPanelPos[2].x > 0x7800) {
            strc->qPanelPos[2].x = 0x7800;
            count += 1;
        }
    } else {
        strc->qPanelPos[2].x = 0x7800;
        count += 1;
    }

    if (strc->qPanelPos[1].x <= 0x7800) {
        strc->qPanelPos[1].x = 0x7800;
        count += 1;
    } else {
        strc->qPanelPos[1].x -= Q(9);
        if (strc->qPanelPos[1].x < 0x7800) {
            strc->qPanelPos[1].x = 0x7800;
            count += 1;
        }
    }

    if (strc->qPanelPos[3].x <= 0x7800) {
        strc->qPanelPos[3].x = 0x7800;
        count += 1;
    } else {
        strc->qPanelPos[3].x -= Q(7);
        if (strc->qPanelPos[3].x < 0x7800) {
            strc->qPanelPos[3].x = 0x7800;
            count += 1;
        }
    }

    if (count == 4) {
        return 1U;
    }
    return 0U;
}

void VsMatchup_DisplayPanels(VsMatchupPanels *strc)
{
    PointS32 *unusedPosA;
    SpriteInstance *s;
    PointS32 *unusedPosB;
    u8 partIndex;
    u8 panelIndex;

    for (panelIndex = 0; panelIndex < ARRAY_COUNT(strc->qPanelPos); panelIndex++) {
        for (partIndex = 0; partIndex < kVsMatchupPanelPartCounts[strc->panelSet[panelIndex]]; partIndex++) {
            s = &strc->sprPanelParts[panelIndex][partIndex];
            s->x = I(strc->qPanelPos[panelIndex].x);
            s->y = I(strc->qPanelPos[panelIndex].y);
            if (!(1 & panelIndex)) {
                s->x -= 120;
            } else {
                s->x += 120;
            }
            SpriteDraw_Emit(s);
        }
    }
}

void VsStartBanner_Create(u8 *someData)
{
    VsStartBanner *strc = TASK_PAYLOAD(Tasks_Spawn(VsStartBanner_TaskDropIn, sizeof(VsStartBanner), 0x2100U, 0U, VsStartBanner_OnDestroy));
    strc->holdTimer = 0;
    strc->bounceIndex = 0;
    strc->statePtr = someData;
    strc->qPosX = +Q(120);
    strc->qPosY = -Q(60);

    {
        SpriteInstance *s = &strc->sprBannerA;
        s->animId = kVsStartBannerAnims[0].animId;
        s->variant = kVsStartBannerAnims[0].variant;
        s->lastVariantId = -1;
        s->x = I(strc->qPosX);
        s->y = I(strc->qPosY);
        s->oamOrderBits = 0x200;
        s->scriptPos = 0;
        s->qFrameTimer = 0;
        s->playbackRate = 0x10;
        s->frameFlags = 0;
        s->hitboxSlots[0].index = -1;
        SpriteAnim_Step(s);
    }

    {
        SpriteInstance *s = &strc->sprBannerB;
        s->animId = kVsStartBannerAnims[1].animId;
        s->variant = kVsStartBannerAnims[1].variant;
        s->lastVariantId = -1;
        s->x = I(strc->qPosX);
        s->y = I(strc->qPosY);
        s->oamOrderBits = 0x200;
        s->scriptPos = 0;
        s->qFrameTimer = 0;
        s->playbackRate = 0x10;
        s->frameFlags = 0;
        s->hitboxSlots[0].index = -1;
        SpriteAnim_Step(s);
    }
}

void VsStartBanner_TaskBounce(void)
{
    s16 playerIndex = gStageData.playerIndex;
    VsStartBanner *strc = TASK_PAYLOAD(gRunningTask);
    s16 pollResult;

    VsStartBanner_Display(strc);

    if (playerIndex == PLAYER_SLOT_A) {
        pollResult = MpLobby_SendCharLock();
    } else {
        pollResult = MpLobby_ClientPollCharLock();
    }

    if (pollResult < 0) {
        TASKS_DESTROY_EVERY();
        BG_UPDATE_QUEUE_STALL();
        gBgSpriteListCount = 0;
        VRAM_COPY_QUEUE_STALL();
        ConnectionStatus_Create(LINK_ERROR_VARIANT_3);
        return;
    }

    if (strc->bounceIndex < 9) {
        strc->bounceIndex++;
    } else {
        strc->bounceIndex = 9;
    }

    strc->qPosY = Q(kVsStartBannerBounceY[strc->bounceIndex]);

    if (strc->bounceIndex == 9) {
        if (playerIndex == PLAYER_SLOT_A) {
            strc->holdTimer = 0;
            gRunningTask->entryFn = VsStartBanner_TaskAwaitConfirm;
        } else {
            gRunningTask->entryFn = VsStartBanner_TaskFinish;
        }
    }
}

void VsStartBanner_TaskAwaitConfirm(void)
{
    s16 playerIndex = gStageData.playerIndex;
    VsStartBanner *strc = TASK_PAYLOAD(gRunningTask);

    // TODO: Should this be initted to 0 ?
    s16 pollResult = -1;

    VsStartBanner_Display(strc);

    if (playerIndex == PLAYER_SLOT_A) {
        pollResult = MpLobby_SendCharLock();
    }

    if (pollResult < 0) {
        TASKS_DESTROY_EVERY();
        BG_UPDATE_QUEUE_STALL();
        gBgSpriteListCount = 0;
        VRAM_COPY_QUEUE_STALL();
        ConnectionStatus_Create(LINK_ERROR_VARIANT_3);
        return;
    }

    if (playerIndex == PLAYER_SLOT_A) {
        if (++strc->holdTimer > 60 && (1 & gKeysDown)) {
            m4aSongNumStart(SFX_SELECT);
            gRunningTask->entryFn = VsStartBanner_TaskFinish;
        } else if (strc->holdTimer > 120) {
            gRunningTask->entryFn = VsStartBanner_TaskFinish;
        }
    }
}

// Unused?
void VsStartBanner_TaskBeginTimeout(void)
{
    // TODO: type of strc only a guess
    VsStartBanner *strc = TASK_PAYLOAD(gRunningTask);

    MpLobby_ResetLink();

    gDisplayControl &= ~(DISPCNT_WIN0_ON | DISPCNT_WIN1_ON);
    gBlendRegs.ctrlBits = 0;
    gBlendRegs.alphaWeights = 0;
    gBlendRegs.fadeAmount = 0;
    DmaFill32(3, 0, BG_CHAR_ADDR_FROM_BGCNT(2), 0x40);
    gBgFillTiles[2] = 0;
    gBgFillRects[2][0] = 0;
    gBgFillRects[2][1] = 0;
    gBgFillRects[2][2] = 0xFF;
    gBgFillRects[2][3] = 0x40;
    strc->holdTimer = 300;

    gRunningTask->entryFn = VsStartBanner_TaskTimeout;
}

void VsSlotMarkers_Create(u8 *param1, u8 param2)
{
    u8 i;

    VsSlotMarkers *strc = TASK_PAYLOAD(Tasks_Spawn(VsSlotMarkers_TaskSlideIn, sizeof(VsSlotMarkers), 0x2100U, 0U, VsSlotMarkers_OnDestroy));

    strc->reserved6 = 0;
    strc->statePtr = param1;
    strc->isPostMatch = param2;
    strc->qMarkerPos[0].x = -Q(0x28);
    strc->qMarkerPos[0].y = +Q(0);
    strc->qMarkerPos[2].x = -Q(0x28);
    strc->qMarkerPos[2].y = +Q(0xA0);
    strc->qMarkerPos[1].x = +Q(0x118);
    strc->qMarkerPos[1].y = +Q(0);
    strc->qMarkerPos[3].x = Q(0x118);
    strc->qMarkerPos[3].y = Q(0xA0);

    for (i = 0; i < 4; i++) {
        SpriteInstance *s = &strc->sprSlotMarkers[i];
        s->animId = kVsSlotMarkerAnims[i].animId;
        s->variant = kVsSlotMarkerAnims[i].variant;
        s->lastVariantId = -1;
        s->x = I(strc->qMarkerPos[i].x);
        s->y = I(strc->qMarkerPos[i].y);
        s->oamOrderBits = 0x200;
        s->scriptPos = 0;
        s->qFrameTimer = 0;
        s->playbackRate = 0x10;
        s->frameFlags = 0x1000;
        s->hitboxSlots[0].index = -1;
        SpriteAnim_Step(s);
    }

    {
        SpriteInstance *s = &strc->sprActiveMarker;
        s->animId = kVsSlotMarkerAnims[4].animId;
        s->variant = kVsSlotMarkerAnims[4].variant;
        s->lastVariantId = -1;
        s->x = I(strc->qMarkerPos[0].x);
        s->y = I(strc->qMarkerPos[0].y);
        s->oamOrderBits = 0x200;
        s->scriptPos = 0;
        s->qFrameTimer = 0;
        s->playbackRate = 0x10;
        s->frameFlags = 0x1000;
        s->hitboxSlots[0].index = -1;
        SpriteAnim_Step(s);
    }
}

bool32 VsSlotMarkers_StepSlide(VsSlotMarkers *strc)
{
    u8 count = 0;

    if (strc->qMarkerPos[0].x < 0) {
        strc->qMarkerPos[0].x += Q(8);
        if (strc->qMarkerPos[0].x >= 0) {
            strc->qMarkerPos[0].x = 0;
            count += 1;
        }
    } else {
        count += 1;
    }

    if (strc->qMarkerPos[2].x < 0) {
        strc->qMarkerPos[2].x += Q(8);
        if (strc->qMarkerPos[2].x > 0) {
            strc->qMarkerPos[2].x = 0;
            count += 1;
        }
    } else {
        count += 1;
    }

    if (strc->qMarkerPos[1].x > Q(DISPLAY_WIDTH)) {
        strc->qMarkerPos[1].x -= Q(8);
        if (strc->qMarkerPos[1].x < Q(DISPLAY_WIDTH)) {
            strc->qMarkerPos[1].x = Q(DISPLAY_WIDTH);
            count += 1;
        }
    } else {
        count += 1;
    }

    if (strc->qMarkerPos[3].x > Q(DISPLAY_WIDTH)) {
        strc->qMarkerPos[3].x -= Q(8);
        if (strc->qMarkerPos[3].x < Q(DISPLAY_WIDTH)) {
            strc->qMarkerPos[3].x = 0;
            count += 1;
        }
    } else {
        count += 1;
    }

    if (count == 4) {
        return 1U;
    }

    return 0U;
}

void VsSlotMarkers_Display(VsSlotMarkers *strc)
{
    SpriteInstance *s = NULL;
    u8 i;

    for (i = 0; i < 4; i++) {
        if (gPlayers[i].identityBits.inputSource == 2) {
            s = &strc->sprActiveMarker;
            s->x = I(strc->qMarkerPos[i].x);
            s->y = I(strc->qMarkerPos[i].y);
            if (i == 1) {
                s->x -= 40;
            } else if (i == 2) {
                s->y -= 24;
            } else if (i == 3) {
                s->x -= 40;
                s->y -= 24;
            }
        } else if ((gPlayers[i].identityBits.inputSource == 1) || (gPlayers[i].identityBits.inputSource == 3)) {
            s = &strc->sprSlotMarkers[i];
            s->x = I(strc->qMarkerPos[i].x);
            s->y = I(strc->qMarkerPos[i].y);
        }

        SpriteDraw_Emit((SpriteInstance *)s);
    }
}

void VsResultTitle_Create(u8 *someData)
{
    VsResultTitle *strc = TASK_PAYLOAD(Tasks_Spawn(VsResultTitle_TaskSlideIn, sizeof(VsResultTitle), 0x2100U, 0U, VsResultTitle_OnDestroy));
    SpriteInstance *s;
    strc->reserved6 = 0;
    strc->variant = 0;
    strc->statePtr = someData;
    strc->qPosX = -0x7800;
    strc->qPosY = 0x5000;

    s = &strc->sprTitle;

    s->animId = kVsResultTitleAnims[0].animId;
    s->variant = kVsResultTitleAnims[0].variant;
    s->lastVariantId = -1;
    s->x = I(strc->qPosX);
    s->y = I(strc->qPosY);
    s->oamOrderBits = 0x200;
    s->scriptPos = 0;
    s->qFrameTimer = 0;
    s->playbackRate = 0x10;
    s->frameFlags = 0x1000;
    SpriteAnim_Step(s);
}

void VsConfirmPrompt_Create(u8 *someData)
{
    VsResultTitle *strc = TASK_PAYLOAD(Tasks_Spawn(VsConfirmPrompt_TaskAwaitChoice, sizeof(VsResultTitle), 0x2100U, 0U, VsConfirmPrompt_OnDestroy));
    SpriteInstance *s;
    strc->reserved6 = 0;
    strc->variant = 0;
    strc->statePtr = someData;
    strc->qPosX = -0x7800;
    strc->qPosY = 0x5000;

    s = &strc->sprTitle;

    s->animId = kVsResultBannerAnims[3].animId;
    s->variant = kVsResultBannerAnims[3].variant;
    s->lastVariantId = -1;
    s->x = I(strc->qPosX);
    s->y = I(strc->qPosY);
    s->oamOrderBits = 0x1C0;
    s->scriptPos = 0;
    s->qFrameTimer = 0;
    s->playbackRate = 0x10;
    s->frameFlags = 0x1000;
    SpriteAnim_Step(s);
}

void VsConfirmPrompt_TaskAwaitChoice(void)
{
    union LinkPacketBlock *send = &gLinkSioOutbox;
    s16 playerIndex = gStageData.playerIndex;
    VsResultTitle *strc = TASK_PAYLOAD(gRunningTask);

    if (MpLobby_CheckLink() < 0) {
        TASKS_DESTROY_EVERY();
        BG_UPDATE_QUEUE_STALL();
        gBgSpriteListCount = 0;
        VRAM_COPY_QUEUE_STALL();
        ConnectionStatus_Create(LINK_ERROR_VARIANT_3);
        return;
    }

    VsConfirmPrompt_Display(strc);

    if (VsConfirmPrompt_StepSlide(strc) == 1) {
        if (playerIndex == PLAYER_SLOT_A) {
            if (1 & gKeysDown) {
                send->handshake.packetId = 0x6613;
                gRunningTask->entryFn = VsConfirmPrompt_TaskSyncChoice;
            } else if (2 & gKeysDown) {
                send->handshake.packetId = 0x6614;
                gRunningTask->entryFn = VsConfirmPrompt_TaskSyncChoice;
            }
        } else {
            union LinkPacketBlock *recv = &gLinkSioInbox[0];
            send->handshake.packetId = 0x6615;
            if (recv->handshake.packetId == 0x6613) {
                send->handshake.packetId = 0x6613;
                *strc->statePtr = 0xA;
                Tasks_Kill(gRunningTask);
                return;
            } else if (recv->handshake.packetId == 0x6614) {
                send->handshake.packetId = 0x6614;
                *strc->statePtr = 0;
                strc->variant = 0;
                Tasks_Kill(gRunningTask);
                return;
            }
        }
    }
}

void VsConfirmPrompt_TaskSyncChoice(void)
{
    u8 *unusedPtr;
    u8 unusedByteA;
    u8 unusedByteB;
    u8 slot;
    u8 isRemote[3] = { 0 };
    u8 hasReplied[ARRAY_COUNT(isRemote)] = { 0 };
    u8 repliedCount = 0;
    u8 remoteCount = 0;
    VsResultTitle *strc = TASK_PAYLOAD(gRunningTask);

    if (MpLobby_CheckLink() < 0) {
        TASKS_DESTROY_EVERY();
        BG_UPDATE_QUEUE_STALL();
        gBgSpriteListCount = 0;
        VRAM_COPY_QUEUE_STALL();
        ConnectionStatus_Create(LINK_ERROR_VARIANT_3);
        return;
    }

    VsConfirmPrompt_Display(strc);

    for (slot = 0; slot < 3; slot++) {
        if (gPlayers[slot].identityBits.inputSource == 3) {
            isRemote[slot] = 1;
            remoteCount += 1;
        }
        if (isRemote[slot] == 1) {
            union LinkPacketBlock *recv = &gLinkSioInbox[slot];
            if (recv->handshake.packetId == 0x6613) {
                *strc->statePtr = 10;
            } else if (recv->handshake.packetId == 0x6614) {
                *strc->statePtr = 0;
                strc->variant = 0;
            }
        }
        if (isRemote[slot] != 0) {
            if ((hasReplied[slot] != 0) && (isRemote[slot] == hasReplied[slot])) {
                repliedCount += 1;
            }
        }
    }

    if (repliedCount == remoteCount) {
        Tasks_Kill(gRunningTask);
    }
}

void VsResultBanner_Create(void *someData)
{
    s32 rightBannerIndex = 0;
    s32 unusedZero;
    s32 leftBannerIndex;
    VsResultBanner *strc = TASK_PAYLOAD(Tasks_Spawn(VsResultBanner_TaskSlideIn, sizeof(VsResultBanner), 0x2100U, 0U, VsResultBanner_OnDestroy));
    s32 language = ACTIVE_SAVE_PTR->language;
    s32 index;

    strc->holdFrames = rightBannerIndex;
    strc->reserved4 = 0;
    strc->statePtr = someData;
    strc->qPosX = -Q(120);
    strc->qPosY = +Q(80);

    switch (gStageData.vsWinningTeam) {
        case VS_WINNER_TEAM_P1: {
            leftBannerIndex = 0;
            rightBannerIndex = 1;
        } break;

        case VS_WINNER_TEAM_P2: {
            leftBannerIndex = 1;
            rightBannerIndex = 0;
        } break;

        default: {
            leftBannerIndex = 2;
            rightBannerIndex = 2;
        } break;
    }

    {
        SpriteInstance *s = &strc->sprTitle;
        s->animId = kVsResultBannerAnims[leftBannerIndex + language * 4].animId;
        s->variant = kVsResultBannerAnims[leftBannerIndex + language * 4].variant;
        s->lastVariantId = -1;
        s->x = (s16)((s32)strc->qPosX >> 8);
        s->y = (s16)((s32)strc->qPosY >> 8);
        s->oamOrderBits = SPRITE_OAM_ORDER_BITS(7);
        s->scriptPos = 0;
        s->qFrameTimer = 0;
        s->playbackRate = 0x10;
        s->frameFlags = 0x1000;
        unusedZero = 0;
        SpriteAnim_Step(s);
    }
    {
        SpriteInstance *s = &strc->sprBanner;
        index = rightBannerIndex + language * 4;
        s->animId = kVsResultBannerAnims[index].animId;
        s->variant = kVsResultBannerAnims[index].variant;
        s->lastVariantId = -1;
        s->x = I(strc->qPosX);
        s->y = I(strc->qPosY);
        s->oamOrderBits = SPRITE_OAM_ORDER_BITS(7);
        s->scriptPos = 0;
        s->qFrameTimer = 0;
        s->playbackRate = 0x10;
        s->frameFlags = 0x1000;
        SpriteAnim_Step(s);
    }
}

void VsResultBanner_TaskSlideIn(void)
{
    union LinkPacketBlock *send = &gLinkSioOutbox;
    s16 playerIndex = gStageData.playerIndex;
    VsResultBanner *strc = TASK_PAYLOAD(gRunningTask);

    if (MpLobby_CheckLink() < 0) {
        TASKS_DESTROY_EVERY();
        BG_UPDATE_QUEUE_STALL();
        gBgSpriteListCount = 0;
        VRAM_COPY_QUEUE_STALL();
        ConnectionStatus_Create(LINK_ERROR_VARIANT_3);
        return;
    }

    VsResultBanner_Display(strc);

    if (VsResultBanner_StepSlide(strc) == 1) {
        if (playerIndex == PLAYER_SLOT_A) {
            if (++strc->holdFrames >= 90) {
                strc->holdFrames = 0;
                send->handshake.packetId = 0x6611;
                gRunningTask->entryFn = VsResultBanner_TaskSyncPeers;
            }
        } else {
            union LinkPacketBlock *recv = gLinkSioInbox;
            send->handshake.packetId = 0x6610;
            if (recv->handshake.packetId == 0x6611) {
                send->handshake.packetId = 0x6611;
                VsResultMenu_Create(strc->statePtr);
                gRunningTask->entryFn = VsResultBanner_TaskHold;
            }
        }
    }
}

void VsResultBanner_TaskSyncPeers(void)
{
    u8 isRemote[3] = { 0 };
    u8 hasReplied[ARRAY_COUNT(isRemote)] = { 0 };
    u8 repliedCount = 0;
    u8 remoteCount = 0;
    VsResultBanner *strc = TASK_PAYLOAD(gRunningTask);
    u8 slot;

    if (MpLobby_CheckLink() < 0) {
        TASKS_DESTROY_EVERY();
        BG_UPDATE_QUEUE_STALL();
        gBgSpriteListCount = 0;
        VRAM_COPY_QUEUE_STALL();
        ConnectionStatus_Create(LINK_ERROR_VARIANT_3);
        return;
    }

    for (slot = 0; slot < ARRAY_COUNT(isRemote); slot++) {
        s32 unusedValue;
        if (gPlayers[slot].identityBits.inputSource == 3) {
            isRemote[slot] = 1;
            remoteCount += 1;
        }

        if (isRemote[slot] == 1) {
            union LinkPacketBlock *recv = &gLinkSioInbox[slot];
            if (recv->handshake.packetId == 0x6611) {
                hasReplied[slot] = 1;
            }
        }
        if (isRemote[slot] != 0) {
            if ((hasReplied[slot] != 0) && (isRemote[slot] == hasReplied[slot])) {
                repliedCount += 1;
            }
        }
    }

    if (repliedCount == remoteCount) {
        VsResultMenu_Create(strc->statePtr);
        gRunningTask->entryFn = VsResultBanner_TaskHold;
    }
}

void VsResultMenu_Create(u8 *someData)
{
    VsResultMenu *strc = TASK_PAYLOAD(Tasks_Spawn(VsResultMenu_TaskOpenWindow, sizeof(VsResultMenu), 0x2100U, 0U, VsResultMenu_OnDestroy));
    strc->statePtr = someData;
    strc->choice = 0;
    strc->reserved6 = 0;
    strc->reserved8 = 0;
    strc->windowInitDone = 0;
    strc->qWinBottom = Q(160);
    strc->qWinTop = 0;
    strc->qTitleX = +Q(120);
    strc->qTitleY = -Q(50);
    strc->qArrowX = -Q(120);
    strc->qArrowY = +Q(80);
    strc->qOptionX = -Q(50);
    strc->qOptionY = +Q(80);
    VsResultMenu_InitSprites(strc);

    gWindowRegs[2] = (I(strc->qWinTop) * WIN_RANGE(1, 1)) + WIN_RANGE(0, I(strc->qWinBottom));
    gDisplayControl |= DISPCNT_BG1_ON;
    gBgPaletteShadow[0] = 0;
    gCoreFlags |= SYS_FLAG_BG_PAL_DIRTY;

    /* CpuFastSet counts words: 80 colours from row 0, 16 from row 7 */
    Colors_FillRows("code_2_cast", kVsResultMenuObjPaletteExtra, 7 * PAL_BANK_COLORS, 16);
    Colors_FillRows("code_2_cast", kVsResultMenuObjPalette, 0 * PAL_BANK_COLORS, 80);

    gCoreFlags |= SYS_FLAG_OBJ_PAL_DIRTY;
}

void VsResultMenu_InitSprites(VsResultMenu *strc)
{
    u8 lang = ACTIVE_SAVE_PTR->language;
    s32 lang4;

    {
        SpriteInstance *s = &strc->sprChoiceA;
        lang4 = lang * 4;
        s->animId = kVsResultMenuAnims[lang * 4].animId;
        s->variant = kVsResultMenuAnims[lang * 4].variant;
        s->lastVariantId = -1;
        s->x = I(strc->qTitleX);
        s->y = I(strc->qTitleY);
        s->oamOrderBits = 0x180;
        s->scriptPos = 0;
        s->qFrameTimer = 0;
        s->playbackRate = 0x10;
        s->colors = Colors_Row("code_2_cast", 0);
        s->frameFlags = 0x80;
        SpriteAnim_Step(s);
    }

    {
        SpriteInstance *s = &strc->sprChoiceB;
        s->animId = kVsResultMenuAnims[lang4 + 1].animId;
        s->variant = kVsResultMenuAnims[lang4 + 1].variant;
        s->lastVariantId = -1;
        s->x = I(strc->qOptionX);
        s->y = I(strc->qOptionY);
        s->oamOrderBits = 0x180;
        s->scriptPos = 0;
        s->qFrameTimer = 0;
        s->playbackRate = 0x10;
        s->colors = Colors_Row("code_2_cast", 0);
        s->frameFlags = 0;
        SpriteAnim_Step(s);
    }

    {
        SpriteInstance *s = &strc->sprChoiceC;
        s->animId = kVsResultMenuAnims[lang4 + 2].animId;
        s->variant = kVsResultMenuAnims[lang4 + 2].variant;
        s->lastVariantId = -1;
        s->x = I(strc->qOptionX);
        s->y = I(strc->qOptionY);
        s->oamOrderBits = 0x180;
        s->scriptPos = 0;
        s->qFrameTimer = 0;
        s->playbackRate = 0x10;
        s->colors = Colors_Row("code_2_cast", 0);
        s->frameFlags = 0;
        SpriteAnim_Step(s);
    }

    {
        SpriteInstance *s = &strc->sprCursor;
        s->animId = kVsResultMenuAnims[3].animId;
        s->variant = kVsResultMenuAnims[3].variant;
        s->lastVariantId = -1;
        s->x = I(strc->qArrowX);
        s->y = I(strc->qArrowY);
        s->oamOrderBits = 0x180;
        s->scriptPos = 0;
        s->qFrameTimer = 0;
        s->playbackRate = 0x10;
        s->colors = Colors_Row("code_2_cast", 0);
        s->frameFlags = 0;
        SpriteAnim_Step(s);
    }
}

void VsResultMenu_TaskOpenWindow(void)
{
    s32 unusedA;
    s32 unusedB;
    s32 unusedC;
    s32 unusedD;
    u8 localIndex;
    u8 doneCount;
    VsResultMenu *strc;
    union LinkPacketBlock *send = &gLinkSioOutbox;

    localIndex = gStageData.playerIndex;
    doneCount = 0;
    if (MpLobby_CheckLink() < 0) {
        TASKS_DESTROY_EVERY();
        BG_UPDATE_QUEUE_STALL();
        gBgSpriteListCount = 0;
        VRAM_COPY_QUEUE_STALL();
        ConnectionStatus_Create(LINK_ERROR_VARIANT_3);
        return;
    }

    strc = TASK_PAYLOAD(gRunningTask);

    if (localIndex != 0) {
        send->handshake.packetId = 0x6611;
    }

    VsResultMenu_DisplayTitle(strc);

    if (strc->windowInitDone == 0) {
        gBlendRegs.ctrlBits = 0x3FFF;
        gDisplayControl |= DISPCNT_WIN0_ON | DISPCNT_WIN1_ON;
        gWindowRegs[WINREG_WIN0H] = WIN_RANGE(0, WIN_GET_HIGHER(-1));
        gWindowRegs[WINREG_WIN1H] = WIN_RANGE(0, WIN_GET_HIGHER(-1));
        gWindowRegs[WINREG_WIN1V] = WIN_RANGE(0, WIN_GET_HIGHER(-1));
        gWindowRegs[WINREG_WININ] = 0x3112;
        gWindowRegs[WINREG_WINOUT] = 0;
        gBlendRegs.alphaWeights = 0x1F;
        gBlendRegs.fadeAmount = 6;
        strc->reserved8 = 0x600;
        strc->windowInitDone = 1;
    }

    if (strc->qWinTop <= Q(68)) {
        strc->qWinTop += Q(4);
        if (strc->qWinTop >= Q(68)) {
            strc->qWinTop = Q(68);
            doneCount += 1;
        }
    }

    if (strc->qWinBottom >= Q(24)) {
        strc->qWinBottom -= Q(8);
        if (strc->qWinBottom <= Q(24)) {
            strc->qWinBottom = Q(24);
            doneCount += 1;
        }
    }

    gWindowRegs[WINREG_WIN0V] = (I(strc->qWinTop) * WIN_RANGE(1, 1)) + WIN_RANGE(0, I(strc->qWinBottom));

    if (doneCount == 2) {
        gBlendRegs.ctrlBits = 0x3FFF;
        gWindowRegs[WINREG_WININ] = 0x3112;
        gBlendRegs.alphaWeights = 0x1F;
        gBlendRegs.fadeAmount = 6;
        strc->windowInitDone = 0;
        gRunningTask->entryFn = VsResultMenu_TaskSlideIn;
    }
}

void VsResultMenu_TaskSlideIn(void)
{
    union LinkPacketBlock *send = &gLinkSioOutbox;
    u8 playerIndex = gStageData.playerIndex;
    u8 doneCount = 0;

    if (MpLobby_CheckLink() < 0) {
        TASKS_DESTROY_EVERY();
        BG_UPDATE_QUEUE_STALL();
        gBgSpriteListCount = 0;
        VRAM_COPY_QUEUE_STALL();
        ConnectionStatus_Create(LINK_ERROR_VARIANT_3);
        return;
    }

    if (playerIndex != 0) {
        send->handshake.packetId = 0x6611;
    }

    {
        VsResultMenu *strc = TASK_PAYLOAD(gRunningTask);
        VsResultMenu_DisplayTitle(strc);
        VsResultMenu_DisplayArrows(strc);
        VsResultMenu_DisplayOptions(strc);

        if (VsResultMenu_StepTitleSlide(strc) == 1) {
            doneCount += 1;
        }
        if (VsResultMenu_StepOptionsSlide(strc) == 1) {
            doneCount += 1;
        }
        if (doneCount == 2) {
            gRunningTask->entryFn = VsResultMenu_TaskChoose;
        }
    }
}

void VsResultMenu_TaskChoose(void)
{
    union LinkPacketBlock *send = &gLinkSioOutbox;
    s16 playerIndex = gStageData.playerIndex;

    if (MpLobby_CheckLink() < 0) {
        TASKS_DESTROY_EVERY();
        BG_UPDATE_QUEUE_STALL();
        gBgSpriteListCount = 0;
        VRAM_COPY_QUEUE_STALL();
        ConnectionStatus_Create(LINK_ERROR_VARIANT_3);
        return;
    }
    {
        VsResultMenu *strc = TASK_PAYLOAD(gRunningTask);
        VsResultMenu_DisplayTitle(strc);
        VsResultMenu_DisplayArrows(strc);
        VsResultMenu_DisplayOptions(strc);

        if (playerIndex != 0) {
            union LinkPacketBlock *recv = gLinkSioInbox;
            if (recv->handshake.packetId == 0x6612) {
                if (strc->choice == 1) {
                    m4aMPlayAllStop();
                    m4aSongNumStart(BGM_VS_BGM_5);
                }

                gRunningTask->entryFn = VsResultMenu_TaskCloseWindow;
            } else if (recv->handshake.packetId != 0x6611) {
                if ((u8)recv->handshake.packetId > 1U) {
                    strc->choice = 0;
                }
                strc->choice = (u8)recv->handshake.packetId;
                if (strc->choice > 1U) {
                    strc->choice = 0;
                }
                send->handshake.packetId = (u16)strc->choice;
            } else {
                send->handshake.packetId = 0x6611;
            }
        } else {
            if (DPAD_LEFT & gKeysAutoRepeat) {
                m4aSongNumStart(SFX_DPAD_SELECT);
                strc->choice = 0;
            }
            if (DPAD_RIGHT & gKeysAutoRepeat) {
                m4aSongNumStart(SFX_DPAD_SELECT);
                strc->choice = 1;
            }
            send->handshake.packetId = (u16)strc->choice;
            if (!(B_BUTTON & gKeysDown)) {
                if (!(A_BUTTON & gKeysDown))
                    return;
            } else {
                strc->choice = 1;
            }

            if (strc->choice == 1) {
                m4aMPlayAllStop();
                m4aSongNumStart(BGM_VS_BGM_5);
            } else {
                m4aSongNumStart(SFX_SELECT);
            }

            gRunningTask->entryFn = VsResultMenu_TaskSyncChoice;
        }
    }
}

void VsResultMenu_TaskSyncChoice(void)
{
    union LinkPacketBlock *send = &gLinkSioOutbox;
    u8 isRemote[3] = { 0 };
    u8 hasReplied[ARRAY_COUNT(isRemote)] = { 0 };
    u8 repliedCount = 0;
    u8 remoteCount = 0;
    VsResultMenu *strc = TASK_PAYLOAD(gRunningTask);
    u8 i;

    if (MpLobby_CheckLink() < 0) {
        TASKS_DESTROY_EVERY();
        BG_UPDATE_QUEUE_STALL();
        gBgSpriteListCount = 0;
        VRAM_COPY_QUEUE_STALL();
        ConnectionStatus_Create(LINK_ERROR_VARIANT_3);
        return;
    }
    send->handshake.packetId = strc->choice;

    for (i = 0; i < ARRAY_COUNT(isRemote); i++) {
        if (gPlayers[i].identityBits.inputSource == 3) {
            isRemote[i] = 1;
            remoteCount += 1;
        }

        if (isRemote[i] == 1) {
            union LinkPacketBlock *recv = &gLinkSioInbox[i];
            if (recv->handshake.packetId == strc->choice) {
                hasReplied[i] = 1;
            }
        }

        if (isRemote[i] != 0) {
            if ((hasReplied[i] != 0) && (isRemote[i] == hasReplied[i])) {
                repliedCount += 1;
            }
        }
    }

    if (repliedCount == remoteCount) {
        send->handshake.packetId = 0x6612;
        gRunningTask->entryFn = VsResultMenu_TaskCloseWindow;
    }
}

void VsResultMenu_TaskCloseWindow(void)
{
    union LinkPacketBlock *send = &gLinkSioOutbox;
    s16 localIndex = gStageData.playerIndex;
    u8 animDone = 0;
    u8 isRemote[3] = { 0 };
    u8 hasReplied[ARRAY_COUNT(isRemote)] = { 0 };
    u8 repliedCount = 0;
    u8 remoteCount = 0;
    VsResultMenu *strc = TASK_PAYLOAD(gRunningTask);
    union LinkPacketBlock *recv;
    u8 i;

    if (MpLobby_CheckLink() < 0) {
        TASKS_DESTROY_EVERY();
        BG_UPDATE_QUEUE_STALL();
        gBgSpriteListCount = 0;
        VRAM_COPY_QUEUE_STALL();
        ConnectionStatus_Create(LINK_ERROR_VARIANT_3);
        return;
    }
    if (localIndex == 0) {
        for (i = 0; i < ARRAY_COUNT(isRemote); i++) {
            if (gPlayers[i].identityBits.inputSource == 3) {
                isRemote[i] = 1;
                remoteCount += 1;
            }

            if (isRemote[i] == 1) {
                recv = &gLinkSioInbox[i];
                if (recv->handshake.packetId == 0x6612) {
                    hasReplied[i] = 1;
                }
            }

            if (isRemote[i] != 0) {
                if ((hasReplied[i] != 0) && (isRemote[i] == hasReplied[i])) {
                    repliedCount += 1;
                }
            }
        }

        if (repliedCount == remoteCount) {
            animDone = 1;
        }
    } else {
        send->handshake.packetId = 0x6612;
        recv = &gLinkSioInbox[0];
        if (recv->handshake.packetId == 0x6612) {
            animDone = 1;
        }
    }

    if (animDone != 0) {
        if (strc->qWinTop <= 0x5000) {
            if (strc->choice == 1) {
                strc->qWinTop += Q(0.25);
            } else {
                strc->qWinTop += Q(1.00);
            }
            if (strc->qWinTop >= 0x5000) {
                strc->qWinTop = 0x5000;
                animDone += 1;
            }
        }

        if (strc->qWinBottom >= 0) {
            if (strc->choice == 1) {
                strc->qWinBottom -= Q(0.5);
            } else {
                strc->qWinBottom -= Q(2);
            }
            if ((s32)strc->qWinBottom <= 0) {
                strc->qWinBottom = 0;
                animDone += 1;
            }
        }
        gWindowRegs[2] = (I(strc->qWinTop) * WIN_RANGE(1, 1)) + WIN_RANGE(0, I(strc->qWinBottom));
        if (animDone == 3) {
            if (strc->choice == 1) {
                *strc->statePtr = 0xB;
            } else {
                *strc->statePtr = 9;
            }
            gDisplayControl &= ~0x200;
            gRunningTask->entryFn = VsResultMenu_TaskFinish;
        }
    }
}

void VsResultMenu_RecordResult(VsResultMenu *unused)
{
    s32 resultKind;
    s8 i;
    VsOpponentRecord *vsrec;
    s16 playerIndex = gStageData.playerIndex;

    switch (gStageData.vsWinningTeam) {
        case VS_WINNER_TEAM_P1:
            resultKind = playerIndex % 2u;
            break;
        case VS_WINNER_TEAM_P2:
            resultKind = gStageData.vsWinningTeam & ~playerIndex;
            break;
        case VS_WINNER_DRAW:
            resultKind = 2;
            break;
        default:
            return;
    }

    switch (resultKind) {
        case 0:
            if (ACTIVE_SAVE_PTR->vsWinTotal < VS_RECORD_COUNT_MAX) {
                ACTIVE_SAVE_PTR->vsWinTotal += 1;
            }
            break;
        case 1:
            if (ACTIVE_SAVE_PTR->vsLossTotal < VS_RECORD_COUNT_MAX) {
                ACTIVE_SAVE_PTR->vsLossTotal += 1;
            }
            break;
        case 2:
            if (ACTIVE_SAVE_PTR->vsDrawTotal < VS_RECORD_COUNT_MAX) {
                ACTIVE_SAVE_PTR->vsDrawTotal += 1;
            }
            break;
        default:
            return;
    }

    for (i = 3; i >= 0; i--) {
        if (BIT_EXTRACT(gMpLinkSyncSession.connectedMask, i) && ((playerIndex % 2u) != (i % 2u))) {
            vsrec = SaveGame_FindOrAddVsRecord(gMpLinkSyncSession.opponentIds[i], gMpLinkSyncSession.opponentNames[i]);
            switch (resultKind) {
                case 0:
                    if (vsrec->lossCount < VS_RECORD_COUNT_MAX) {
                        vsrec->lossCount += 1;
                    }
                    break;
                case 1:
                    if (vsrec->wins < VS_RECORD_COUNT_MAX) {
                        vsrec->wins += 1;
                    }
                    break;
                case 2:
                    if (vsrec->drawCount < VS_RECORD_COUNT_MAX) {
                        vsrec->drawCount += 1;
                    }
                    break;
            }
        }
    }
}

void VsResultMenu_DisplayArrows(VsResultMenu *strc)
{
    SpriteInstance *s = &strc->sprCursor;
    s->x = 100;
    s->y = 80;
    FRAME_BIT_LOWER(s, X_FLIP);
    if (strc->choice == 0) {
        s->colors = Colors_Row("code_2_cast", 4);
    } else {
        s->colors = Colors_Row("code_2_cast", 0);
    }
    SpriteAnim_Step(s);
    SpriteDraw_Emit(s);

    s->x = 140;
    s->y = 80;
    FRAME_BIT_RAISE(s, X_FLIP);
    if (strc->choice == 0) {
        s->colors = Colors_Row("code_2_cast", 0);
    } else {
        s->colors = Colors_Row("code_2_cast", 4);
    }
    SpriteAnim_Step(s);
    SpriteDraw_Emit(s);
}

void VsResultMenu_DisplayOptions(VsResultMenu *strc)
{
    {
        SpriteInstance *s = &strc->sprChoiceB;

        s->x = I(strc->qOptionX);
        s->y = I(strc->qOptionY);
        if (strc->choice == 0) {
            s->colors = Colors_Row("code_2_cast", 0);
        } else {
            s->colors = Colors_Row("code_2_cast", 2);
        }
        s->frameFlags = 0;
        SpriteDraw_Emit(s);
    }

    {
        SpriteInstance *s = &strc->sprChoiceC;
        s->x = DISPLAY_WIDTH - I(strc->qOptionX);
        s->y = I(strc->qOptionY);
        if (strc->choice == 0) {
            s->colors = Colors_Row("code_2_cast", 2);
        } else {
            s->colors = Colors_Row("code_2_cast", 0);
        }
        s->frameFlags = 0;
        SpriteDraw_Emit(s);
    }
}

void VsMatchup_ResetState(VsMatchupPanels *strc)
{
    u8 slot;

    strc->reserved0A = 0;
    strc->fadeInitDone = 0;
    strc->qBlend = 0;
    strc->state = 0;

    for (slot = 0; slot < ARRAY_COUNT(strc->panelSet); slot++) {
        s32 index = gLinkLobbyPeerCharacters[slot];
        strc->panelSet[slot] = kVsMatchupPanelSetByCharacter[index];
    }

    strc->qPanelPos[0].x = -Q(130);
    strc->qPanelPos[0].y = +Q(80);
    strc->qPanelPos[2].x = -Q(130);
    strc->qPanelPos[2].y = +Q(160);
    strc->qPanelPos[1].x = +Q(370); // TODO: Q(DISPLAY_WIDTH + 130) ?
    strc->qPanelPos[1].y = +Q(80);
    strc->qPanelPos[3].x = +Q(370);
    strc->qPanelPos[3].y = +Q(160); // TODO: Q(DISPLAY_HEIGHT) ?
}

void VsMatchup_TaskSlideIn(void)
{
    s8 unusedS8;
    u16 unusedU16;
    VsMatchupPanels *strc = TASK_PAYLOAD(gRunningTask);

    if (MpLobby_CheckLink() < 0) {
        TASKS_DESTROY_EVERY();
        BG_UPDATE_QUEUE_STALL();
        gBgSpriteListCount = 0;
        VRAM_COPY_QUEUE_STALL();
        ConnectionStatus_Create(LINK_ERROR_VARIANT_3);
        return;
    }
    VsMatchup_DisplayPanels(strc);

    if (VsMatchup_StepPanelSlide(strc) == 1) {
        strc->state = 1;
        VsSlotMarkers_Create(&strc->state, strc->isPostMatch);
        gRunningTask->entryFn = VsMatchup_TaskWaitOverlay;
    }
}

void VsMatchup_TaskFinish(void)
{
    VsMatchupPanels *strc = TASK_PAYLOAD(gRunningTask);
    if ((s32)(MpLobby_CheckLink() << 0x10) < 0) {
        TASKS_DESTROY_EVERY();
        BG_UPDATE_QUEUE_STALL();
        gBgSpriteListCount = 0;
        VRAM_COPY_QUEUE_STALL();
        ConnectionStatus_Create(LINK_ERROR_VARIANT_3);
        return;
    }
    if (strc->state == 10) {
        if (strc->isPostMatch != 0) {
            Tasks_Kill(gRunningTask);
            return;
        }

        VsCourseSelect_Create(0);
        Tasks_Kill(gRunningTask);
    }
}

void VsStartBanner_TaskFinish(void)
{
    s16 pollResult;
    u16 rawPoll;
    s16 localIndex = gStageData.playerIndex;
    VsStartBanner *strc = TASK_PAYLOAD(gRunningTask);
    VsStartBanner_Display(strc);
    if (localIndex == 0) {
        rawPoll = MpLobby_HostPollCharLockDone();
    } else {
        rawPoll = MpLobby_PollCharLockDoneAck();
    }
    pollResult = (s16)rawPoll;
    if ((s32)pollResult < 0) {
        TASKS_DESTROY_EVERY();
        BG_UPDATE_QUEUE_STALL();
        gBgSpriteListCount = 0;
        VRAM_COPY_QUEUE_STALL();
        ConnectionStatus_Create(LINK_ERROR_VARIANT_3);
        return;
    }
    if (pollResult == 1) {
        *strc->statePtr = 0xA;
        Tasks_Kill(gRunningTask);
    }
}

void VsMatchup_OnDestroy(TaskNode *t) { }

void VsStartBanner_TaskDropIn(void)
{
    u16 pollResult;
    s16 localIndex = gStageData.playerIndex;
    VsStartBanner *strc = TASK_PAYLOAD(gRunningTask);

    VsStartBanner_Display(strc);
    if (localIndex == 0) {
        pollResult = MpLobby_SendCharLock();
    } else {
        pollResult = MpLobby_ClientPollCharLock();
    }
    if ((s32)(pollResult << 0x10) < 0) {
        TASKS_DESTROY_EVERY();
        BG_UPDATE_QUEUE_STALL();
        gBgSpriteListCount = 0;
        VRAM_COPY_QUEUE_STALL();
        ConnectionStatus_Create(LINK_ERROR_VARIANT_3);
        return;
    }
    if (VsStartBanner_StepDrop(strc) == 1) {
        gRunningTask->entryFn = VsStartBanner_TaskBounce;
    }
}

void VsStartBanner_TaskTimeout(void)
{
    // TODO: type of strc only a guess
    VsStartBanner *banner = TASK_PAYLOAD(gRunningTask);
    if (--banner->holdTimer == 0) {
        *banner->statePtr = 0xA;
        TitleScreen_Relaunch(1U);
        Tasks_Kill(gRunningTask);
    }
}

bool32 VsStartBanner_StepDrop(VsStartBanner *strc)
{
    if (strc->qPosY >= Q(80) || (strc->qPosY += Q(16)) >= Q(80)) {
        strc->qPosY = Q(80);
        return 1;
    }

    return 0;
}

void VsStartBanner_Display(VsStartBanner *strc)
{
    {
        SpriteInstance *s = &strc->sprBannerB;
        s->x = I(strc->qPosX);
        s->y = I(strc->qPosY);
        SpriteDraw_Emit(s);
    }
    {
        SpriteInstance *s = &strc->sprBannerA;
        s->x = I(strc->qPosX);
        s->y = I(strc->qPosY);
        SpriteDraw_Emit(s);
    }
}

void VsStartBanner_OnDestroy(TaskNode *t) { }

void VsSlotMarkers_TaskSlideIn(void)
{
    u8 unusedByte;
    VsSlotMarkers *strc = TASK_PAYLOAD(gRunningTask);

    if (MpLobby_CheckLink() < 0) {
        TASKS_DESTROY_EVERY();
        BG_UPDATE_QUEUE_STALL();
        gBgSpriteListCount = 0;
        VRAM_COPY_QUEUE_STALL();
        ConnectionStatus_Create(LINK_ERROR_VARIANT_3);
        return;
    }

    VsSlotMarkers_Display(strc);

    if (VsSlotMarkers_StepSlide(strc) == 1) {
        if (strc->isPostMatch == 0) {
            VsStartBanner_Create(strc->statePtr);
        } else if (strc->isPostMatch == 1) {
            VsResultTitle_Create(strc->statePtr);
        }
        gRunningTask->entryFn = VsSlotMarkers_TaskHold;
    }
}

void VsSlotMarkers_TaskHold(void)
{
    VsSlotMarkers *strc = TASK_PAYLOAD(gRunningTask);
    u8 unusedByte;

    if (MpLobby_CheckLink() < 0) {
        TASKS_DESTROY_EVERY();
        BG_UPDATE_QUEUE_STALL();
        gBgSpriteListCount = 0;
        VRAM_COPY_QUEUE_STALL();
        ConnectionStatus_Create(LINK_ERROR_VARIANT_3);
        return;
    }
    VsSlotMarkers_Display(strc);

    if (*strc->statePtr == 10) {
        Tasks_Kill(gRunningTask);
        return;
    } else if (*strc->statePtr == 0) {
        Tasks_Kill(gRunningTask);
        return;
    }
}

void VsSlotMarkers_OnDestroy(TaskNode *t) { }

void VsResultTitle_TaskSlideIn(void)
{
    VsResultTitle *strc = TASK_PAYLOAD(gRunningTask);
    if ((s32)(MpLobby_CheckLink() << 0x10) < 0) {
        TASKS_DESTROY_EVERY();
        BG_UPDATE_QUEUE_STALL();
        gBgSpriteListCount = 0;
        VRAM_COPY_QUEUE_STALL();
        ConnectionStatus_Create(LINK_ERROR_VARIANT_3);
        return;
    }
    VsResultTitle_Display(strc);
    if (VsResultTitle_StepSlide(strc) == 1) {
        if (strc->variant == 1) {
            VsConfirmPrompt_Create(strc->statePtr);
            gRunningTask->entryFn = VsResultTitle_TaskHold;
        } else {
            VsResultBanner_Create(strc->statePtr);
            gRunningTask->entryFn = VsResultTitle_TaskHold;
        }
    }
}

void VsResultTitle_TaskHold(void)
{
    VsResultTitle *strc = TASK_PAYLOAD(gRunningTask);
    VsResultTitle_Display(strc);

    if (*strc->statePtr == 10) {
        Tasks_Kill(gRunningTask);
        return;
    } else if (*strc->statePtr == 0) {
        Tasks_Kill(gRunningTask);
        return;
    }
}

bool32 VsResultTitle_StepSlide(VsResultTitle *strc)
{
    if (strc->qPosX < Q(120)) {
        strc->qPosX += Q(16);
        if (strc->qPosX > Q(120)) {
            strc->qPosX = Q(120);
            return TRUE;
        }
    } else {
        strc->qPosX = Q(120);
        return TRUE;
    }

    return FALSE;
}

void VsResultTitle_Display(VsResultTitle *strc)
{
    SpriteInstance *s = &strc->sprTitle;
    s->x = I(strc->qPosX);
    s->y = I(strc->qPosY);
    s->frameFlags &= ~0x400;
    SpriteDraw_Emit(s);

    s->x = DISPLAY_WIDTH - I(strc->qPosX);
    s->y = I(strc->qPosY);
    s->frameFlags |= 0x400;
    SpriteDraw_Emit(s);
}

void VsResultTitle_OnDestroy(TaskNode *t) { }

bool32 VsConfirmPrompt_StepSlide(VsResultTitle *strc)
{
    if (strc->qPosX < Q(120)) {
        strc->qPosX += Q(8);
        if (strc->qPosX > Q(120)) {
            strc->qPosX = Q(120);
            return 1;
        }
    } else {
        strc->qPosX = Q(120);
        return 1;
    }

    return 0;
}

void VsConfirmPrompt_Display(VsResultTitle *strc)
{
    SpriteInstance *s = &strc->sprTitle;
    s->x = I(strc->qPosX);
    s->y = I(strc->qPosY);
    SpriteDraw_Emit(s);
}

void VsConfirmPrompt_OnDestroy(TaskNode *t) { }

void VsResultBanner_TaskHold(void)
{
    VsResultBanner *banner = TASK_PAYLOAD(gRunningTask);
    if ((s32)(MpLobby_CheckLink() << 0x10) < 0) {
        TASKS_DESTROY_EVERY();
        BG_UPDATE_QUEUE_STALL();
        gBgSpriteListCount = 0;
        VRAM_COPY_QUEUE_STALL();
        ConnectionStatus_Create(LINK_ERROR_VARIANT_3);
        return;
    }

    if (*banner->statePtr == 10) {
        Tasks_Kill(gRunningTask);
        return;
    } else if (*banner->statePtr == 0) {
        Tasks_Kill(gRunningTask);
        return;
    }
}

bool32 VsResultBanner_StepSlide(VsResultBanner *strc)
{
    if (strc->qPosX < 0x2800) {
        strc->qPosX += Q(8);
        if (strc->qPosX > 0x2800) {
            strc->qPosX = 0x2800;
            return 1;
        }
    } else {
        strc->qPosX = 0x2800;
        return 1;
    }

    return 0;
}

void VsResultBanner_Display(VsResultBanner *strc)
{
    {
        SpriteInstance *s = &strc->sprTitle;
        s->x = I(strc->qPosX);
        s->y = I(strc->qPosY);
        SpriteDraw_Emit(s);
    }
    {
        SpriteInstance *s = &strc->sprBanner;
        ;
        s->x = DISPLAY_WIDTH - I(strc->qPosX);
        s->y = I(strc->qPosY);
        SpriteDraw_Emit(s);
    }
}

void VsResultBanner_OnDestroy(TaskNode *t) { }

void VsResultMenu_TaskFinish(void)
{
    VsResultMenu *strc = TASK_PAYLOAD(gRunningTask);
    if (*strc->statePtr == 0xA) {
        if (strc->choice != 0) {
            gDisplayControl &= 0x9FFF;
            NewGameOpeningEnding_Create();
            Tasks_Kill(gRunningTask);
            return;
        }
        VsResultMenu_RecordResult(strc);
        ACTIVE_PLAY_MODE = GAME_MODE_MP_MULTI_PACK;
        LinkLobby_CreateConnectionCheck(0xFF);
        Tasks_Kill(gRunningTask);
    }
}

void VsResultMenu_DisplayTitle(VsResultMenu *strc)
{
    SpriteInstance *s = &strc->sprChoiceA;
    s->x = I(strc->qTitleX);
    s->y = I(strc->qTitleY);
    SpriteDraw_Emit(s);
}

bool32 VsResultMenu_StepTitleSlide(VsResultMenu *strc)
{
    s32 unusedA;
    s32 unusedB;

    unusedA = strc->qTitleY;
    if ((strc->qTitleY >= Q(50)) || ((strc->qTitleY += Q(16)) >= Q(50))) {
        strc->qTitleY = Q(50);
        return 1;
    }
    return 0;
}

bool32 VsResultMenu_StepOptionsSlide(VsResultMenu *strc)
{
    if ((strc->qOptionX >= Q(60)) || (strc->qOptionX += Q(16)) >= Q(60)) {
        strc->qOptionX = Q(60);
        return 1;
    }

    return 0;
}

void VsResultMenu_OnDestroy(TaskNode *t) { }

void VsCourseSelect_Create(u8 useSaveProgress)
{
    u8 i;
    VsCourseSelect *strc;
    struct TaskNode *t;

    gDisplayControl = DISPCNT_OBJ_ON | DISPCNT_OBJ_1D_MAP | DISPCNT_MODE_1;
    t = Tasks_Spawn(VsCourseSelect_TaskInitBackground, sizeof(VsCourseSelect), 0x2100U, 0U, VsCourseSelect_OnDestroy);
    strc = TASK_PAYLOAD(t);
    strc->useSaveProgress = useSaveProgress;
    strc->language = ACTIVE_SAVE_PTR->language;
    strc->zone = 0;
    strc->act = 0;
    strc->reserved12 = 0;
    strc->reserved14 = 0;
    strc->reserved18 = 0;
    strc->reserved1C = 0;
    strc->qBlend = 0;
    strc->fadeInitDone = 0;
    strc->qLabelX = 0;
    strc->qLabelY = 0;
    strc->qWaitIconX = 0;
    strc->qWaitIconY = 0;
    strc->qHeaderX = 0;
    strc->qHeaderY = 0;
    strc->syncedLevelId = (u8)gMpLinkSyncSession.syncedLevelId;
    strc->qArrowLeftX = Q(132);
    strc->qArrowLeftY = Q(132);
    strc->qArrowRightX = Q(124);
    strc->qArrowRightY = Q(132);

    if ((useSaveProgress == 0) || (ACTIVE_SAVE_PTR->zoneUnlockCount > ZONE_INDEX_FINALE)) {
        strc->zonesUnlocked = ZONE_INDEX_FINALE;
    } else {
        strc->zonesUnlocked = ACTIVE_SAVE_PTR->zoneUnlockCount;
    }

    for (i = 0; i < ARRAY_COUNT(strc->actsAvailable); i++) {
        if (strc->useSaveProgress == 0) {
            strc->actsAvailable[i] = 3;
        } else {
            if (ACTIVE_SAVE_PTR->stageClearBits[i] != 0) {
                strc->actsAvailable[i] = (ACTIVE_SAVE_PTR->stageClearBits[i] >> 1) + 1;
                if (strc->actsAvailable[i] > 3) {
                    strc->actsAvailable[i] = 3;
                }
            } else {
                strc->actsAvailable[i] = 0;
            }
        }
    }

    VsCourseSelect_InitSprites(strc);
    VsCourseSelect_InitListBg(strc);
    gBgPaletteShadow[0] = PaletteFilter_MapColor(0xFFFF);
    gCoreFlags |= SYS_FLAG_BG_PAL_DIRTY;
}

// TODO: asm-fakematch
void VsCourseSelect_InitSprites(VsCourseSelect *strc)
{
    SpriteInstance *s;
    s32 unusedS32A;
    s32 unusedS32B;
    u32 langVariant;
    u8 *unusedPtrA;
    u8 *unusedPtrB;
    u8 langId;
    void *unusedVoidA;
    void *unusedVoidB;
    const TileLoadEntryAnimFirst *tileInfo;

    langId = strc->language;
    langVariant = (u32)((0 - langId) | langId) >> 0x1F;
    s = &strc->sprHeader;
    s->animId = kVsCourseSelectHeaderAnims[langVariant].animId;
    s->variant = kVsCourseSelectHeaderAnims[langVariant].variant;
    s->lastVariantId = -1;
    s->x = I(strc->qLabelX);
    s->y = I(strc->qLabelY);
    s->oamOrderBits = 0;
    s->scriptPos = 0;
    s->qFrameTimer = 0;
    s->playbackRate = 0x10;
    s->frameFlags = 0;
    SpriteAnim_Step(s);

    s = &strc->sprHeaderFrame;
    s->animId = kVsCourseSelectHeaderAnims[2].animId;
    s->variant = kVsCourseSelectHeaderAnims[2].variant;
    s->lastVariantId = -1;
    s->x = I(strc->qWaitIconX);
    s->y = I(strc->qWaitIconY);
    s->oamOrderBits = 0;
    s->scriptPos = 0;
    s->qFrameTimer = 0;
    s->playbackRate = 0x10;
    s->frameFlags = 0;
    SpriteAnim_Step(s);

    s = &strc->sprLabel;
    s->animId = kVsCourseSelectLabelAnims[langVariant][0].animId;
    s->variant = kVsCourseSelectLabelAnims[langVariant][0].variant;
    s->lastVariantId = -1;
    s->x = I(strc->qLabelX);
    s->y = I(strc->qLabelY);
    s->oamOrderBits = 0;
    s->scriptPos = 0;
    s->qFrameTimer = 0;
    s->playbackRate = 0x10;
    s->frameFlags = 0;
    SpriteAnim_Step(s);

    s = &strc->sprSeparator;
    s->animId = kVsCourseSelectSeparatorAnims[langVariant].animId;
    s->variant = kVsCourseSelectSeparatorAnims[langVariant].variant;
    s->lastVariantId = -1;
    s->x = I(strc->qLabelX);
    s->y = I(strc->qLabelY);
    s->oamOrderBits = 0;
    s->scriptPos = 0;
    s->qFrameTimer = 0;
    s->playbackRate = 0x10;
    s->frameFlags = 0;
    SpriteAnim_Step(s);

    s = &strc->sprZoneName;
    tileInfo = &kTimeRecordDigitTileLoad;
    s->animId = tileInfo->animId;
    s->variant = tileInfo->variant;
    s->lastVariantId = -1;
    s->x = I(strc->qLabelX);
    s->y = I(strc->qLabelY);
    s->oamOrderBits = 0;
    s->scriptPos = 0;
    s->qFrameTimer = 0;
    s->playbackRate = 0x10;
    s->frameFlags = 0;
    SpriteAnim_Step(s);

    s = &strc->sprActName;
    s->animId = tileInfo->animId;
    s->variant = tileInfo->variant;
    s->lastVariantId = -1;
    s->x = I(strc->qLabelX);
    s->y = I(strc->qLabelY);
    s->oamOrderBits = 0;
    s->scriptPos = 0;
    s->qFrameTimer = 0;
    s->playbackRate = 0x10;
    s->frameFlags = 0;
    SpriteAnim_Step(s);

    s = &strc->sprArrow;
    s->animId = kVsCourseSelectArrowAnim.animId;
    s->variant = kVsCourseSelectArrowAnim.variant;
    s->lastVariantId = -1;
    s->x = I(strc->qLabelX);
    s->y = I(strc->qLabelY);
    s->oamOrderBits = 0;
    s->scriptPos = 0;
    s->qFrameTimer = 0;
    s->playbackRate = 0x10;
    s->frameFlags = 0;
    SpriteAnim_Step(s);
}

void VsCourseSelect_InitListBg(VsCourseSelect *strc)
{
    BgLayerState *bg;
    gDisplayControl |= DISPCNT_BG1_ON;
    gBgControlRegs[1] = BGCNT_TXT256x256 | BGCNT_SCREENBASE(24) | BGCNT_CHARBASE(2) | BGCNT_16COLOR | BGCNT_PRIORITY(0);
    gBgScrollShadow[1][0] = 0;
    gBgScrollShadow[1][1] = -0x78;
    bg = &strc->bgForeground;
    bg->tileGfx.dstAddr = BG_CHAR_ADDR(2);
    bg->tileGfx.animId = 0;
    bg->vramMap = BG_SCREEN_ADDR(24);
    bg->reserved18 = 0;
    bg->reserved1A = 0;
    bg->mapAssetId = TILEMAP_TIME_RECORD_BG1;
    bg->srcTileX = 0;
    bg->srcTileY = 0;
    bg->destTileX = 0;
    bg->destTileY = 0;
    bg->viewTilesX = 240 / TILE_WIDTH;
    bg->viewTilesY = 320 / TILE_WIDTH;
    bg->paletteOffset = 0;
    bg->flags = 1;
    BgLayer_RenderTilemap(bg);
}

void VsCourseSelect_TaskInitBackground()
{
    BgLayerState *bg;
    VsCourseSelect *strc;

    strc = TASK_PAYLOAD(gRunningTask);
    gDisplayControl |= DISPCNT_BG0_ON;
    gBgControlRegs[0] = BGCNT_TXT256x256 | BGCNT_SCREENBASE(14) | BGCNT_CHARBASE(0) | BGCNT_256COLOR | BGCNT_PRIORITY(3);
    gBgScrollShadow[0][0] = 0;
    gBgScrollShadow[0][1] = 0;
    bg = &strc->bgBackdrop;
    bg->tileGfx.dstAddr = BG_CHAR_ADDR(0);
    bg->tileGfx.animId = 0;
    bg->vramMap = BG_SCREEN_ADDR(14);
    bg->reserved18 = 0;
    bg->reserved1A = 0;
    bg->mapAssetId = TILEMAP_TIME_RECORD_DETAIL_BG;
    bg->srcTileX = 0;
    bg->srcTileY = 0;
    bg->destTileX = 0;
    bg->destTileY = 0;
    bg->viewTilesX = 240 / TILE_WIDTH;
    bg->viewTilesY = 160 / TILE_WIDTH;
    bg->paletteOffset = 0;
    bg->flags = 4;
    BgLayer_RenderTilemap(bg);
    gRunningTask->entryFn = VsCourseSelect_TaskSlideIn;
}

void VsCourseSelect_TaskSlideIn()
{
    s16 pollResult;
    u16 unusedU16A;
    u16 unusedU16B;
    VsCourseSelect *strc;
    u16 rawPoll;
    u8 doneCount;
    s32 min;
    StageSession *stageData = &gStageData;

    doneCount = 0;
    strc = TASK_PAYLOAD(gRunningTask);
    if (stageData->playerIndex == 0) {
        rawPoll = MpLobby_HostClearStageChoice();
    } else {
        rawPoll = MpLobby_PollStageChoiceAck();
    }
    pollResult = (s16)rawPoll;
    if ((s32)pollResult < 0) {
        gRunningTask->entryFn = VsCourseSelect_TaskAbort;
    } else if (pollResult != 0) {
        if (strc->fadeInitDone == 0) {
            gBlendRegs.ctrlBits = 0x3FFF;
            gDisplayControl |= 0x6000;
            gWindowRegs[0] = 0xFF;
            gWindowRegs[1] = 0xFF;
            gWindowRegs[3] = 0xFF;
            gWindowRegs[4] = 0x3132;
            gWindowRegs[5] = 0;
            gBlendRegs.fadeAmount = 0x10;
            strc->qBlend = 0x1000U;
            strc->fadeInitDone = 1U;
        }
        if (gBlendRegs.fadeAmount != 0) {
            gBlendRegs.fadeAmount = I(strc->qBlend);
            strc->qBlend -= Q(2);
            if (strc->qBlend > 0x0FFF) {
                strc->qBlend = 0U;
            }
        } else {
            doneCount++;
        }
        if (VsCourseSelect_StepHeaderSlide(strc) == 1) {
            doneCount++;
        }
        if (VsCourseSelect_StepLabelSlide(strc) == 1) {
            doneCount++;
        }
        min = WIN_RANGE(120, 0);
        strc->reserved1C = Q(120);
        strc->reserved14 = Q(24);
        gWindowRegs[WINREG_WIN0V] = WIN_RANGE(120, 120 + 24);

        VsCourseSelect_DisplayLevelLabel(strc);
        VsCourseSelect_DisplayHeader(strc);

        if (doneCount == 3) {
            strc->fadeInitDone = 0U;
            gRunningTask->entryFn = VsCourseSelect_TaskFirstFrame;
        }
    }
}

void VsCourseSelect_TaskFirstFrame(void)
{
    s16 playerIndex = gStageData.playerIndex;
    VsCourseSelect *strc = TASK_PAYLOAD(gRunningTask);
    s16 pollResult;

    if (strc->levelId != (gMpLinkSyncSession.syncedLevelId + 2)) {
        strc->levelId = LEVEL_ID_OF(strc->zone, strc->act) + 2;
    }
    if (playerIndex == 0) {
        pollResult = MpLobby_HostSendStageChoice(strc->levelId);
    } else {
        pollResult = MpLobby_PollCharLockDoneAck();
    }
    if (pollResult < 0) {
        gRunningTask->entryFn = VsCourseSelect_TaskAbort;
    } else {
        if (playerIndex != 0) {
            VsCourseSelect_DisplayWaitIcon(strc);
        }
        VsCourseSelect_DisplayLevelLabel(strc);
        VsCourseSelect_DisplayHeader(strc);
        VsCourseSelect_DisplayArrows(strc);
        gRunningTask->entryFn = VsCourseSelect_TaskBrowse;
    }
}

void VsCourseSelect_TaskBrowse(void)
{
    s16 unusedS16;
    s16 pollResult;
    u16 rawPoll;
    void (*unusedCallback)(VsCourseSelect *);
    s16 playerIndex = gStageData.playerIndex;
    VsCourseSelect *strc = TASK_PAYLOAD(gRunningTask);

    VsCourseSelect_DisplayLevelLabel(strc);
    VsCourseSelect_DisplayHeader(strc);
    VsCourseSelect_DisplayArrows(strc);
    if (strc->levelId != (gMpLinkSyncSession.syncedLevelId + 2)) {
        strc->levelId = LEVEL_ID_OF(strc->zone, strc->act) + 2;
    }
    if (playerIndex == 0) {
        rawPoll = MpLobby_HostSendStageChoice(strc->levelId);
    } else {
        rawPoll = MpLobby_ClientPollStageChoice();
    }
    pollResult = (s16)rawPoll;
    if ((s32)pollResult < 0) {
        gRunningTask->entryFn = VsCourseSelect_TaskAbort;
        return;
    }
    if (playerIndex != 0) {
        VsCourseSelect_DisplayWaitIcon(strc);
    }
    if (pollResult == 1) {
        gRunningTask->entryFn = VsCourseSelect_TaskAwaitStartSignal;
        return;
    }
    if ((playerIndex == 0) && (1 & gKeysDown)) {
        m4aSongNumStart(SFX_SELECT);
        if (strc->levelId != gMpLinkSyncSession.syncedLevelId) {
            strc->levelId = (u8)((strc->zone * 0xA) + strc->act + 2);
        }
        gRunningTask->entryFn = VsCourseSelect_TaskAwaitStartAck;
        return;
    }
    if ((VsCourseSelect_HandleActInput(strc) == 1) || (VsCourseSelect_HandleZoneInput(strc) == 1)) {
        gRunningTask->entryFn = VsCourseSelect_TaskZoneFadeOut;
    }
}

void VsCourseSelect_TaskZoneFadeOut(void)
{
    s32 unusedS32;
    u16 unusedU16A;
    u16 unusedU16B;
    s16 pollResult;
    void (*unusedCallback)(VsCourseSelect *);
    s16 playerIndex = gStageData.playerIndex;
    VsCourseSelect *strc = TASK_PAYLOAD(gRunningTask);
    VsCourseSelect_DisplayLevelLabel(strc);
    VsCourseSelect_DisplayHeader(strc);
    VsCourseSelect_DisplayArrows(strc);

    if (strc->levelId != (gMpLinkSyncSession.syncedLevelId + 2)) {
        strc->levelId = (u8)((strc->zone * 0xA) + strc->act + 2);
    }
    if (playerIndex == 0) {
        pollResult = MpLobby_HostSendStageChoice(strc->levelId);
    } else {
        pollResult = MpLobby_ClientPollStageConfirm();
    }
    if (pollResult < 0) {
        gRunningTask->entryFn = VsCourseSelect_TaskAbort;
        return;
    }
    if (playerIndex != 0) {
        VsCourseSelect_DisplayWaitIcon(strc);
    }

    if (strc->fadeInitDone == 0) {
        gBlendRegs.ctrlBits = 0x3F8F;
        gWindowRegs[4] = 0x1132;
        gBlendRegs.fadeAmount = 0;
        strc->qBlend = 0;
        strc->fadeInitDone = 1;
    }
    if ((u32)gBlendRegs.fadeAmount <= 0xFU) {
        gBlendRegs.fadeAmount = (u16)((u16)strc->qBlend >> 8);
        strc->qBlend = (u16)(strc->qBlend + 0x200);
        return;
    }
    gBlendRegs.fadeAmount = 0x10;
    gBgScrollShadow[1][1] = -120;
    gBgScrollShadow[1][1] += (strc->zone << 3) + (strc->zone << 4);
    strc->fadeInitDone = 0U;
    gRunningTask->entryFn = VsCourseSelect_TaskZoneFadeIn;
}

void VsCourseSelect_TaskZoneFadeIn(void)
{
    s16 pollResult;
    s32 unusedS32;
    u16 unusedU16;
    s16 rawPoll;
    void (*unusedCallback)(VsCourseSelect *);
    StageSession *stageData = &gStageData;
    s16 localIndex = stageData->playerIndex;
    VsCourseSelect *strc = TASK_PAYLOAD(gRunningTask);

    VsCourseSelect_DisplayLevelLabel(strc);
    VsCourseSelect_DisplayHeader(strc);
    VsCourseSelect_DisplayArrows(strc);
    if (strc->levelId != (gMpLinkSyncSession.syncedLevelId + 2)) {
        strc->levelId = (u8)((strc->zone * 0xA) + strc->act + 2);
    }
    if (localIndex == 0) {
        rawPoll = MpLobby_HostSendStageChoice(strc->levelId);
    } else {
        rawPoll = MpLobby_ClientPollStageChoice();
    }
    pollResult = (s16)rawPoll;
    if ((s32)pollResult < 0) {
        gRunningTask->entryFn = VsCourseSelect_TaskAbort;
        return;
    }
    if (pollResult == 1) {
        gRunningTask->entryFn = VsCourseSelect_TaskAwaitStartSignal;
        return;
    }
    if (localIndex != 0) {
        VsCourseSelect_DisplayWaitIcon(strc);
    }
    if ((VsCourseSelect_HandleActInput(strc) == 1) || (VsCourseSelect_HandleZoneInput(strc) == 1)) {
        gRunningTask->entryFn = VsCourseSelect_TaskZoneFadeOut;
        return;
    }
    if (gBlendRegs.fadeAmount != 0) {
        gBlendRegs.fadeAmount = (u16)((u16)strc->qBlend >> 8);
        strc->qBlend -= Q(2);
        return;
    }
    gBlendRegs.fadeAmount = gBlendRegs.fadeAmount;
    gRunningTask->entryFn = VsCourseSelect_TaskBrowse;
}

void VsCourseSelect_TaskAwaitStartSignal(void)
{
    s16 unusedS16;
    s32 unusedS32;
    s16 pollResult;
    s16 localIndex = gStageData.playerIndex;
    VsCourseSelect *strc = TASK_PAYLOAD(gRunningTask);

    VsCourseSelect_DisplayLevelLabel(strc);
    VsCourseSelect_DisplayHeader(strc);
    VsCourseSelect_DisplayArrows(strc);
    if (strc->levelId != (gMpLinkSyncSession.syncedLevelId + 2)) {
        strc->levelId = (u8)((strc->zone * 0xA) + strc->act + 2);
    }
    if (localIndex == 0) {
        pollResult = MpLobby_HostConfirmStageChoice();
    } else {
        pollResult = MpLobby_ClientPollStageConfirm();
    }
    if (pollResult < 0) {
        gRunningTask->entryFn = VsCourseSelect_TaskAbort;
        return;
    }
    if (localIndex != 0) {
        VsCourseSelect_DisplayWaitIcon(strc);
    }
    if (pollResult == 1) {
        gRunningTask->entryFn = VsCourseSelect_TaskFadeToStart;
    }
}

void VsCourseSelect_TaskFadeToStart(void)
{
    s16 pollResult;
    s32 unusedS32;
    u16 unusedU16;
    u16 fadeInitFlag;
    u16 rawPoll;
    s16 playerIndex = gStageData.playerIndex;
    VsCourseSelect *strc = TASK_PAYLOAD(gRunningTask);
    VsCourseSelect_DisplayLevelLabel(strc);
    VsCourseSelect_DisplayHeader(strc);
    VsCourseSelect_DisplayArrows(strc);
    if (strc->levelId != (gMpLinkSyncSession.syncedLevelId + 2)) {
        strc->levelId = LEVEL_ID_OF(strc->zone, strc->act) + 2;
    }
    if (playerIndex == PLAYER_SLOT_A) {
        rawPoll = MpLobby_HostConfirmStageChoice();
    } else {
        rawPoll = MpLobby_ClientPollStageConfirm();
    }
    pollResult = (s16)rawPoll;
    if ((s32)pollResult < 0) {
        gRunningTask->entryFn = VsCourseSelect_TaskAbort;
        return;
    }
    if (playerIndex != 0) {
        VsCourseSelect_DisplayWaitIcon(strc);
    }
    fadeInitFlag = strc->fadeInitDone;
    if (fadeInitFlag == 0) {
        gDisplayControl |= 0x2000;
        gWindowRegs[5] |= 0x1F;
        gWindowRegs[4] = 0x3132;
        gBlendRegs.ctrlBits = 0x3FFF;
        gBlendRegs.fadeAmount = fadeInitFlag;
        strc->qBlend = fadeInitFlag;
        strc->fadeInitDone = 1U;
    }
    if ((u32)gBlendRegs.fadeAmount <= 0xFU) {
        gBlendRegs.fadeAmount = (u16)((u16)strc->qBlend >> 8);
        strc->qBlend = (u16)(strc->qBlend + 0x100);
        return;
    }
    if (pollResult == 1) {
        gRunningTask->entryFn = VsCourseSelect_TaskStartLevel;
    }
}

s32 VsCourseSelect_HandleActInput(VsCourseSelect *strc)
{
    s32 unusedS32A;
    s32 unusedS32B;
    u8 *unusedPtr;
    u8 zoneBefore;
    u8 unusedByteA;
    u8 unusedByteB;
    u8 prevAct;
    u16 prevZone;
    s32 syncedLevelId;
    s32 syncedZone;
    s32 unusedS32C;
    s16 playerIndex = gStageData.playerIndex;

    strc->qArrowLeftX -= 0x20;
    if (strc->qArrowLeftX < 0x8000) {
        strc->qArrowLeftX = 0x8400;
    }
    strc->qArrowRightX += 0x20;
    if (strc->qArrowRightX > 0x8000) {
        strc->qArrowRightX = 0x7C00;
    }
    if (playerIndex == 0) {
        if (!(0x30 & gKeysAutoRepeat)) {
            goto block_23;
        }
        m4aSongNumStart(SFX_DPAD_SELECT);
        if (DPAD_LEFT & gKeysAutoRepeat) {
            strc->act -= 1;
            if (strc->act > (strc->actsAvailable[strc->zone] - 1)) {
                strc->act = strc->actsAvailable[strc->zone] - 1;
                strc->zone = strc->zone - 1;
                if ((s32)strc->zone > (s32)((s8)strc->zonesUnlocked - 1)) {
                    strc->zone = strc->zonesUnlocked - 1;
                }
                return 1;
            }
        }
        zoneBefore = strc->zone;
        if (DPAD_RIGHT & gKeysAutoRepeat) {
            strc->act += 1;
            if (strc->act > (strc->actsAvailable[strc->zone] - 1)) {
                strc->act = 0;
                strc->zone += 1;
                if ((s32)strc->zone > (s32)((s8)strc->zonesUnlocked - 1)) {
                    strc->zone = 0;
                }
                return 1;
            }
        }
        strc->levelId = (strc->zone * 0xA) + strc->act + 2;
        gMpLinkSyncSession.syncedLevelId = (u16)strc->levelId;
        goto block_23;
    }

    if (strc->syncedLevelId == gMpLinkSyncSession.syncedLevelId) {
        return 0;
    }

    prevAct = strc->act;
    prevZone = strc->zone;
    syncedLevelId = gMpLinkSyncSession.syncedLevelId;
    syncedZone = syncedLevelId / 10u;
    strc->zone = gMpLinkSyncSession.syncedLevelId / 10;
    strc->act = (gMpLinkSyncSession.syncedLevelId - (strc->zone * 10)) - 2;
    strc->syncedLevelId = (u8)gMpLinkSyncSession.syncedLevelId;
    if (((prevAct == 2) && (strc->act == 0)) || ((prevAct == 0) && (strc->act == 2))) {
        return 1;
    }

    if ((u8)syncedZone != prevZone) {
        return 1;
    }
block_23:
    return 0;
}

s32 VsCourseSelect_HandleZoneInput(VsCourseSelect *strc)
{
    s16 playerIndex = gStageData.playerIndex;
    strc->qArrowLeftX -= 0x20;
    if (strc->qArrowLeftX <= 0x7FFF) {
        strc->qArrowLeftX = 0x8400;
    }
    strc->qArrowRightX += 0x20;
    if (strc->qArrowRightX > 0x8000) {
        strc->qArrowRightX = 0x7C00;
    }
    if (playerIndex == 0) {
        if (0xC0 & gKeysAutoRepeat) {
            u8 prevZone = strc->zone;
            if (0x80 & gKeysAutoRepeat) {
                strc->zone = prevZone - 1;
                if ((s32)strc->zone > (s32)((s8)strc->zonesUnlocked - 1)) {
                    strc->zone = strc->zonesUnlocked - 1;
                }
            }
            if (0x40 & gKeysAutoRepeat) {
                strc->zone += 1;
                if ((s32)strc->zone > (s32)((s8)strc->zonesUnlocked - 1)) {
                    strc->zone = 0;
                }
            }
            strc->levelId = LEVEL_ID_OF(strc->zone, strc->act) + ACT_SLOT_HUB_AREA;
            gMpLinkSyncSession.syncedLevelId = (u16)strc->levelId;
            if (prevZone != strc->zone) {
                m4aSongNumStart(SFX_DPAD_SELECT);
            }
            goto block_17;
        }
        goto block_19;
    }
    if (strc->syncedLevelId != gMpLinkSyncSession.syncedLevelId) {
        u8 syncedZone = (u8)((u16)gMpLinkSyncSession.syncedLevelId / 10U);
        if (strc->zone != syncedZone) {
            strc->zone = syncedZone;
        block_17:
            return 1;
        }
        strc->syncedLevelId = (u8)gMpLinkSyncSession.syncedLevelId;
        goto block_19;
    }
block_19:
    return 0;
}

void VsCourseSelect_DisplayLevelLabel(VsCourseSelect *strc)
{
    {
        SpriteInstance *s = &strc->sprLabel;
        s->x = I(strc->qLabelX);
        s->y = I(strc->qLabelY);
        SpriteDraw_Emit(s);
    }

    {
        SpriteInstance *s = &strc->sprZoneName;
        const TileLoadEntryAnimFirst *tileInfo = &kTimeRecordDigitTileLoad;
        s->animId = tileInfo->animId;
        s->variant = tileInfo->variant + strc->zone;
        s->lastVariantId = -1;
        s->x = I(strc->qLabelX) + 25;
        s->y = I(strc->qLabelY);
        SpriteAnim_Step(s);
        SpriteDraw_Emit(s);
    }

    {
        SpriteInstance *s = &strc->sprSeparator;
        s->x = I(strc->qLabelX) + 42;
        s->y = I(strc->qLabelY);
        SpriteDraw_Emit(s);
    }

    {
        SpriteInstance *s = &strc->sprActName;
        const TileLoadEntryAnimFirst *tileInfo = &kTimeRecordDigitTileLoad;
        s->animId = tileInfo->animId;
        s->variant = tileInfo->variant + strc->act;
        s->lastVariantId = -1;
        s->x = I(strc->qLabelX) + 87;
        s->y = I(strc->qLabelY);
        SpriteAnim_Step(s);
        SpriteDraw_Emit(s);
    }
}

void VsCourseSelect_DisplayArrows(VsCourseSelect *strc)
{
    SpriteInstance *s = &strc->sprArrow;
    s->x = I(strc->qArrowLeftX) - 32;
    s->y = I(strc->qArrowLeftY);
    s->frameFlags &= ~0x400;
    SpriteDraw_Emit(s);

    s->x = I(strc->qArrowRightX) + 0x69;
    s->y = I(strc->qArrowRightY);
    s->frameFlags |= 0x400;
    SpriteDraw_Emit(s);
    SpriteAnim_Step(s);
}

void VsCourseSelect_TaskAbort(void)
{
    VsCourseSelect *strc = TASK_PAYLOAD(gRunningTask);

    MpLobby_ResetLink();
    gDisplayControl &= ~0x6000;
    gBlendRegs.ctrlBits = 0;
    gBlendRegs.alphaWeights = 0;
    gBlendRegs.fadeAmount = 0;
    DmaFill32(3, 0, BG_CHAR_ADDR_FROM_BGCNT(2), 0x40);
    gBgFillTiles[2] = 0;
    gBgFillRects[2][0] = 0;
    gBgFillRects[2][1] = 0;
    gBgFillRects[2][2] = 0xFF;
    gBgFillRects[2][3] = 0x40;
    strc->reserved12 = 0x12C;
    gRunningTask->entryFn = (void (*)())VsCourseSelect_TaskReturnToStatus;
}

void VsCourseSelect_TaskReturnToStatus(void)
{
    VsCourseSelect *strc = TASK_PAYLOAD(gRunningTask);

    TASKS_DESTROY_EVERY();
    BG_UPDATE_QUEUE_STALL();
    gBgSpriteListCount = 0;
    VRAM_COPY_QUEUE_STALL();
    ConnectionStatus_Create(LINK_ERROR_VARIANT_3);
}

void VsCourseSelect_TaskAwaitStartAck(void)
{
    VsCourseSelect *strc = TASK_PAYLOAD(gRunningTask);
    s16 pollResult;

    VsCourseSelect_DisplayLevelLabel(strc);
    VsCourseSelect_DisplayHeader(strc);
    VsCourseSelect_DisplayArrows(strc);

    pollResult = (s16)MpLobby_HostConfirmStageChoice();
    if (pollResult < 0) {
        gRunningTask->entryFn = VsCourseSelect_TaskAbort;
    } else if (pollResult == 1) {
        gRunningTask->entryFn = VsCourseSelect_TaskFadeToStart;
    }
}

void VsCourseSelect_TaskStartLevel(void)
{
    VsCourseSelect *strc = TASK_PAYLOAD(gRunningTask);

    StageEntry_InitSessionState();
    gMpLinkSyncSession.syncedLevelId = LEVEL_ID_OF(strc->zone, strc->act) + ACT_SLOT_STAGE_1;
    StageEntry_StartMultiplayerLevel(gMpLinkSyncSession.syncedLevelId);
}

void VsCourseSelect_DisplayWaitIcon(VsCourseSelect *strc)
{
    SpriteInstance *s = &strc->sprHeaderFrame;
    s->x = 0x78;
    s->y = 0x46;
    SpriteDraw_Emit(s);
}

void VsCourseSelect_DisplayHeader(VsCourseSelect *strc)
{
    SpriteInstance *s = &strc->sprHeader;
    s->x = I(strc->qHeaderX);
    s->y = I(strc->qHeaderY);
    SpriteDraw_Emit(s);
}

s32 VsCourseSelect_StepHeaderSlide(VsCourseSelect *strc)
{
    strc->qHeaderY = Q(20);
    if (strc->qHeaderX > Q(118)) {
        strc->qHeaderX -= Q(16);

        if (strc->qHeaderX < Q(118)) {
            strc->qHeaderX = Q(118);
            return 1;
        }
    } else {
        strc->qHeaderX = Q(118);
        return 1;
    }
    return 0;
}

bool32 VsCourseSelect_StepLabelSlide(VsCourseSelect *strc)
{
    strc->qLabelY = Q(132);

    if (strc->qLabelX < Q(125)) {
        strc->qLabelX += Q(16);
        if (strc->qLabelX > Q(125)) {
            strc->qLabelX = Q(125);
            return TRUE;
        }
    } else {
        strc->qLabelX = Q(125);
        return TRUE;
    }

    return FALSE;
}

void VsCourseSelect_OnDestroy(TaskNode *t) { }
