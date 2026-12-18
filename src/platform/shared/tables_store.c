/*
 * The tables & text store (Phase 3T Step T6, plan/spec/assets.md).
 * Strictly OS-agnostic C99 (ZERO OS or SDL headers).
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "global.h"
#include "platform/shared/asset_files.h"
#include "platform/shared/grow_list.h"
#include "platform/shared/json_lite.h"
#include "platform/shared/lua_data.h"
#include "platform/shared/mod_events.h"
#include "platform/shared/mod_loader.h"
#include "platform/shared/notif_text_codec.h"
#include "platform/shared/platform_paths.h"
#include "platform/shared/tables_store.h"

/* ======================== Engine Symbols in RAM ======================== */

u8 kGemerlDashSpeeds[20] __attribute__((aligned(4)));
u8 kGemerlJumpParams[52] __attribute__((aligned(4)));
u8 kGemerlZone2AttackStates[8] __attribute__((aligned(4)));
u8 kGemerlZone4AttackStates[16] __attribute__((aligned(4)));
u8 kGemerlZone6AttackStates[16] __attribute__((aligned(4)));
u8 kGemerlFinalAttackStates[16] __attribute__((aligned(4)));
u8 kBoss1GroundPlateAnims[36] __attribute__((aligned(4)));
u8 kBoss2SpriteAnims[64] __attribute__((aligned(4)));
u8 kBoss2BounceSpeeds[5] __attribute__((aligned(4)));
u8 kBoss2ExplosionDelays[7] __attribute__((aligned(4)));
u8 kBoss5AttackDelay[20] __attribute__((aligned(4)));
u8 kBoss6BallLaunchDelays[20] __attribute__((aligned(4)));
u8 kBoss7CockpitAnimChoices[16] __attribute__((aligned(4)));
u8 kBoss7AnimsEggman[40] __attribute__((aligned(4)));
u8 kBoss7AnimsGemerl[20] __attribute__((aligned(4)));
u8 kBoss7AttackIntervals[20] __attribute__((aligned(4)));
u8 kBoss7SwingSpeeds[36] __attribute__((aligned(4)));
u8 kBoss7AttackChances[32] __attribute__((aligned(4)));
u8 kBoss7ChainImpulses[84] __attribute__((aligned(4)));
u8 kBoss7TubePositions[16] __attribute__((aligned(4)));
u8 kBoss7ExplosionTiles[24] __attribute__((aligned(4)));
u8 kBoss7ShardTiles[48] __attribute__((aligned(4)));
u8 kBoss7SmokeTiles[32] __attribute__((aligned(4)));
u8 kBoss7BurstAngles[8] __attribute__((aligned(4)));
u8 kBossParticleKinds[120] __attribute__((aligned(4)));
u8 kEggmanEscapeUnitScale[4] __attribute__((aligned(4)));
u8 kEggmanEscapeExitX[14] __attribute__((aligned(4)));
u8 kBossCommonPartnerRect[10] __attribute__((aligned(4)));
u8 kGemerlExplosionOffsets[16] __attribute__((aligned(4)));
u8 kGemerlDropColumnX[40] __attribute__((aligned(4)));
u8 kGemerlRiseOffsetX[40] __attribute__((aligned(4)));
u8 kGemerlSweepSpeeds[20] __attribute__((aligned(4)));
u8 kGemerlAccelTable[28] __attribute__((aligned(4)));
u8 kBossFinalLeftHandAnimPairs[24] __attribute__((aligned(2)));
u8 kBossFinalRightHandAnimPairs[24] __attribute__((aligned(2)));
u8 kBossFinalEggmanAnims[16] __attribute__((aligned(2)));
u8 kBossFinalDefeatDelays[8] __attribute__((aligned(4)));
u8 kBossFinalOrbSpeeds[20] __attribute__((aligned(4)));
u8 kBossFinalUnusedThresholdTable5C64[12] __attribute__((aligned(4)));
u8 kBossFinalHandPauseFrames[8] __attribute__((aligned(4)));
u8 kBossFinalHandPunchOrder[8] __attribute__((aligned(4)));
u8 kBossFinalBodyShakeOffsets[32] __attribute__((aligned(4)));
u8 kBossFinalAttackOrder[4] __attribute__((aligned(4)));
u8 kBossFinalOrbCollideStart[4] __attribute__((aligned(4)));
u8 kBossFinalEmeraldSpriteParams[44] __attribute__((aligned(4)));
u8 kBossFinalEmeraldLaunchVel[56] __attribute__((aligned(4)));
u8 kBossExtraSparkAnimPairs[12] __attribute__((aligned(2)));
u8 kBossExtraAttackPattern[8] __attribute__((aligned(4)));
u8 kBossExtraSpinSteps[16] __attribute__((aligned(4)));
u8 kBossExtraBeamAngles[32] __attribute__((aligned(4)));
u8 kBossExtraMissileDelays[20] __attribute__((aligned(4)));
u8 kBossExtraArmNodeOffsetX[128] __attribute__((aligned(4)));
u8 kBossExtraArmNodeOffsetY[128] __attribute__((aligned(4)));
u8 kBossExtraArmRestOffsets[32] __attribute__((aligned(4)));
u8 kBossExtraBeamWindowRows[320] __attribute__((aligned(4)));
u8 kBossExtraBeamSlopes[336] __attribute__((aligned(4)));
u8 kRampSurfaceHeights[80] __attribute__((aligned(4)));
u8 kRampLaunchSpeeds[24] __attribute__((aligned(4)));
u8 kBouncyBarCoilOffsets[12] __attribute__((aligned(4)));
u8 kBreakableWallSpriteInfo[72] __attribute__((aligned(4)));
u8 kBreakableWallDamageAnims[96] __attribute__((aligned(4)));
u8 kBreakableWallDebrisSprites[72] __attribute__((aligned(4)));
u8 kFlatSpringSpriteFlags[16] __attribute__((aligned(4)));
u8 kOmochaoPickupAnims[12] __attribute__((aligned(4)));
u8 kButtonPlatformZoneTileLoads[44] __attribute__((aligned(4)));
u8 kBonusCapsuleClockDigitTileLoads[168] __attribute__((aligned(4)));
u8 kBonusBannerTiles[56] __attribute__((aligned(4)));
u8 kBonusCapsuleZoneAnimalTileLoads[168] __attribute__((aligned(4)));
u8 kBonusCapsuleSwitchCoords[20] __attribute__((aligned(2)));
u8 kBonusCapsuleTargetScores[7] __attribute__((aligned(4)));
u8 kBonusLifeIconVariants[5];
u8 kBonusCapsuleGoalDigitPositions[48] __attribute__((aligned(4)));
u8 kBonusCapsuleDebrisTransform[4] __attribute__((aligned(4)));
u8 kBonusCapsuleUnusedTable[24] __attribute__((aligned(4)));
u8 kBonusTimerSecondDigits[122] __attribute__((aligned(4)));
u8 kBonusTimerFrameDigits[120] __attribute__((aligned(2)));
u8 kBonusGameFrameTotalsByCount[122] __attribute__((aligned(2)));
u8 kBonusTimerMinuteFrames[22] __attribute__((aligned(4)));
u8 kBonusCapsuleAnimalVelX[16] __attribute__((aligned(2)));
u8 kBonusCapsuleDirSigns[2] __attribute__((aligned(2)));
u8 kBonusEnemiesLifeIconVariants[8] __attribute__((aligned(4)));
u8 kBonusUfoActSlots[8] __attribute__((aligned(2)));
u8 kDeathCrusherSpeedups[12] __attribute__((aligned(4)));
u8 kPlatformPathZone0Path0[36] __attribute__((aligned(4)));
u8 kPlatformPathZone0Path1[18] __attribute__((aligned(4)));
u8 kPlatformPathZone1Path0[36] __attribute__((aligned(2)));
u8 kPlatformPathZone1Path1[18] __attribute__((aligned(2)));
u8 kPlatformPathZone2Path0[48] __attribute__((aligned(4)));
u8 kPlatformPathZone2Path1[30] __attribute__((aligned(4)));
u8 kPlatformPathZone2Path2[36] __attribute__((aligned(2)));
u8 kPlatformPathZone2Path3[30] __attribute__((aligned(2)));
u8 kPlatformPathZone2Path4[24] __attribute__((aligned(4)));
u8 kPlatformPathZone2Path5[30] __attribute__((aligned(4)));
u8 kPlatformPathZone2Path6[60] __attribute__((aligned(2)));
u8 kPlatformPathZone2Path7[30] __attribute__((aligned(2)));
u8 kPlatformPathZone2Path8[24] __attribute__((aligned(4)));
u8 kPlatformPathZone2Path9[66] __attribute__((aligned(4)));
u8 kPlatformPathZone3Path0[36] __attribute__((aligned(2)));
u8 kPlatformPathZone3Path1[18] __attribute__((aligned(2)));
u8 kPlatformPathZone4Path0[36] __attribute__((aligned(4)));
u8 kPlatformPathZone4Path1[18] __attribute__((aligned(4)));
u8 kPlatformPathZone5Path0[30] __attribute__((aligned(2)));
u8 kPlatformPathZone5Path1[18] __attribute__((aligned(4)));
u8 kPlatformPathZone5Path2[24] __attribute__((aligned(2)));
u8 kPlatformPathZone5Path3[30] __attribute__((aligned(2)));
u8 kPlatformPathZone5Path4[30] __attribute__((aligned(4)));
u8 kPlatformPathZone5Path5[30] __attribute__((aligned(2)));
u8 kPlatformPathZone5Path6[36] __attribute__((aligned(4)));
u8 kPlatformPathZone5Path7[30] __attribute__((aligned(4)));
u8 kPlatformPathZone5Path8[24] __attribute__((aligned(2)));
u8 kPlatformPathZone5Path9[36] __attribute__((aligned(2)));
u8 kPlatformPathZone5Path10[24] __attribute__((aligned(2)));
u8 kPlatformPathZone5Path11[30] __attribute__((aligned(2)));
u8 kPlatformPathZone5Path12[18] __attribute__((aligned(4)));
u8 kPlatformPathZone5Path13[30] __attribute__((aligned(2)));
u8 kPlatformPathZone5Path14[24] __attribute__((aligned(4)));
u8 kPlatformPathZone5Path15[18] __attribute__((aligned(4)));
u8 kPlatformPathZone5Path16[30] __attribute__((aligned(2)));
u8 kPlatformPathZone5Path17[18] __attribute__((aligned(4)));
u8 kPlatformPathZone5Path18[18] __attribute__((aligned(2)));
u8 kPlatformPathZone5Path19[18] __attribute__((aligned(4)));
u8 kPlatformPathZone5Path20[42] __attribute__((aligned(2)));
u8 kPlatformPathZone5Path21[30] __attribute__((aligned(4)));
u8 kPlatformPathZone5Path22[24] __attribute__((aligned(2)));
u8 kPlatformPathZone5Path23[42] __attribute__((aligned(2)));
u8 kPlatformPathZone5Path24[24] __attribute__((aligned(4)));
u8 kPlatformPathZone5Path25[18] __attribute__((aligned(4)));
u8 kPlatformPathZone5Path26[30] __attribute__((aligned(2)));
u8 kPlatformPathZone5Path27[18] __attribute__((aligned(4)));
u8 kPlatformPathZone6Path0[36] __attribute__((aligned(2)));
u8 kPlatformPathZone6Path1[18] __attribute__((aligned(2)));
u8 kIceSpikeTileOffsets[6] __attribute__((aligned(2)));
u8 kIceSpikeShardParams[448] __attribute__((aligned(4)));
u8 kIceSpikeShardSpriteIndices[28] __attribute__((aligned(4)));
u8 kGameMedalTimeThresholds[292] __attribute__((aligned(4)));
u8 kStageControllerWaterEntry0[12] __attribute__((aligned(4)));
u8 kStageControllerWaterEntry1[12] __attribute__((aligned(4)));
u8 kStageControllerWaterEntry2[12] __attribute__((aligned(4)));
u8 kStageControllerWaterEntry3[12] __attribute__((aligned(4)));
u8 kStageControllerWaterEntry4[12] __attribute__((aligned(4)));
u8 kStageControllerWaterEntry5[12] __attribute__((aligned(4)));
u8 kStageControllerWaterEntry6[12] __attribute__((aligned(4)));
u8 kStageControllerWaterEntry7[12] __attribute__((aligned(4)));
u8 kWaterUnderwaterPlayerPalettes[40] __attribute__((aligned(4)));
u8 kWaterUnderwaterSlot2Palettes[10] __attribute__((aligned(4)));
u8 kWaterUnderwaterObjPalettes[10] __attribute__((aligned(2)));
u8 kAkatentoSprites[16] __attribute__((aligned(4)));
u8 kAotentoSprites[32] __attribute__((aligned(4)));
u8 kAotentoRiseSpeeds[3] __attribute__((aligned(4)));
u8 kCondorSprites[48] __attribute__((aligned(4)));
u8 kCondorProjectileSprites[16] __attribute__((aligned(4)));
u8 kGekoGekoTileLoads[24] __attribute__((aligned(4)));
u8 kBuzzerSprites[24] __attribute__((aligned(4)));
u8 kBuzzerProjectileSprites[8] __attribute__((aligned(4)));
u8 kApeSprites[24] __attribute__((aligned(4)));
u8 kApeProjectileSprites[16] __attribute__((aligned(4)));
u8 kMinimoleSprites[24] __attribute__((aligned(4)));
u8 kTakkonSprites[16] __attribute__((aligned(4)));
u8 kTakkonProjectileSprites[16] __attribute__((aligned(4)));
u8 kJousunSprites[32] __attribute__((aligned(4)));
u8 kUutsuboSprites[16] __attribute__((aligned(4)));
u8 kGaoGaoSprites[16] __attribute__((aligned(4)));
u8 kJugglingSprites[16] __attribute__((aligned(4)));
u8 kJugglingPinSprites[16] __attribute__((aligned(4)));
u8 kBuBuSprites[32] __attribute__((aligned(4)));
u8 kBuBuRiseSpeeds[3] __attribute__((aligned(4)));
u8 kGuardSprites[16] __attribute__((aligned(4)));
u8 kGuardProjSprites[16] __attribute__((aligned(4)));
u8 kYadokkSprites[32] __attribute__((aligned(4)));
u8 kYadokkProjectileSprites[8] __attribute__((aligned(4)));
u8 kYadokkProjectileRiseSpeeds[12] __attribute__((aligned(4)));
u8 kGinpeSprites[16] __attribute__((aligned(4)));
u8 kGinpeProjectileSprites[16] __attribute__((aligned(4)));
u8 kYukigasenSprites[16] __attribute__((aligned(4)));
u8 kYukigasenSnowballSprites[16] __attribute__((aligned(4)));
u8 kHariisenSprites[40] __attribute__((aligned(4)));
u8 kHariisenVertNeedleAngles[4] __attribute__((aligned(4)));
u8 kHariisenDiagNeedleAngles[8] __attribute__((aligned(4)));
u8 kHariisenFlashIntervals[12] __attribute__((aligned(4)));
u8 kMuukadenSprites[72] __attribute__((aligned(4)));
u8 kMarunSprites[32] __attribute__((aligned(4)));
u8 kClamSprites[48] __attribute__((aligned(4)));
u8 kKamakiSprites[32] __attribute__((aligned(4)));
u8 kKamakiProjOffsetX[4] __attribute__((aligned(4)));
u8 kGuruGuruSprites[24] __attribute__((aligned(4)));
u8 kKyacchaaSprites[32] __attribute__((aligned(4)));
u8 kBgPaletteAnimSet0Frame0[68] __attribute__((aligned(4)));
u8 kBgPaletteAnimSet0Frame1[68] __attribute__((aligned(4)));
u8 kBgPaletteAnimSet0Frame2[68] __attribute__((aligned(4)));
u8 kBgPaletteAnimSet0Frame3[68] __attribute__((aligned(4)));
u8 kBgPaletteAnimSet1Frame0[240] __attribute__((aligned(4)));
u8 kBgPaletteAnimSet2Frame0[272] __attribute__((aligned(4)));
u8 kBgPaletteAnimSet2Frame1[272] __attribute__((aligned(4)));
u8 kBgPaletteAnimSet2Frame2[68] __attribute__((aligned(4)));
u8 kBgPaletteAnimSet2Frame3[68] __attribute__((aligned(4)));
u8 kBgPaletteAnimSet2Frame4[204] __attribute__((aligned(4)));
u8 kBgPaletteAnimSet2Frame5[204] __attribute__((aligned(4)));
u8 kBgPaletteAnimSet3Frame0[408] __attribute__((aligned(4)));
u8 kBgPaletteAnimSet3Frame1[408] __attribute__((aligned(4)));
u8 kBgPaletteAnimSet3Frame2[408] __attribute__((aligned(4)));
u8 kBgPaletteAnimSet4Frame0[544] __attribute__((aligned(4)));
u8 kBgPaletteAnimSet5Frame0[60] __attribute__((aligned(4)));
u8 kBgPaletteAnimSet5Frame1[12] __attribute__((aligned(4)));
u8 kBgPaletteAnimSet5Frame2[60] __attribute__((aligned(4)));
u8 kBgPaletteAnimSet5Frame3[8] __attribute__((aligned(4)));
u8 kBgPaletteAnimSet5Frame4[68] __attribute__((aligned(4)));
u8 kBgPaletteAnimSet5Frame5[20] __attribute__((aligned(4)));
u8 kBgPaletteAnimSet5Frame6[28] __attribute__((aligned(4)));
u8 kBgPaletteAnimSet5Frame7[8] __attribute__((aligned(4)));
u8 kBgPaletteAnimSet5Frame8[24] __attribute__((aligned(4)));
u8 kBgPaletteAnimSet5Frame9[144] __attribute__((aligned(4)));
u8 kBgPaletteAnimSet5Frame10[576] __attribute__((aligned(4)));
u8 kBgPaletteAnimSet5Frame11[576] __attribute__((aligned(4)));
u8 kBgPaletteAnimSet5Frame12[576] __attribute__((aligned(4)));
u8 kBgPaletteAnimSet6Frame0[144] __attribute__((aligned(4)));
u8 kBgPaletteAnimSet6Frame1[68] __attribute__((aligned(4)));
u8 kBgPaletteAnimSet6Frame2[68] __attribute__((aligned(4)));
u8 kBgPaletteAnimSet6Frame3[1056] __attribute__((aligned(4)));
u8 kBgPaletteAnimSet8Frame0[4508] __attribute__((aligned(4)));
u8 kBgPaletteAnimSet8Frame1[340] __attribute__((aligned(4)));
u8 kBgPaletteAnimSet11Frame0[144] __attribute__((aligned(4)));
u8 kBgPaletteAnimSet20Frame0[144] __attribute__((aligned(4)));
u8 kBgPaletteAnimDefCounts[52] __attribute__((aligned(2)));
u8 kMainMenuStoryButtonAnims[96] __attribute__((aligned(4)));
u8 kMainMenuMultiplayerButtonAnims[96] __attribute__((aligned(4)));
u8 kMainMenuTimeAttackButtonAnims[96] __attribute__((aligned(4)));
u8 kMainMenuOptionsButtonAnims[96] __attribute__((aligned(4)));
u8 kMainMenuStoryFirstOptionAnims[96] __attribute__((aligned(4)));
u8 kMainMenuStorySecondOptionAnims[96] __attribute__((aligned(4)));
u8 kMainMenuSpecialButtonAnims[96] __attribute__((aligned(4)));
u8 kMainMenuResultsButton0Anims[96] __attribute__((aligned(4)));
u8 kMainMenuResultsButton1Anims[96] __attribute__((aligned(4)));
u8 kMainMenuResultsTimeAttackButton2Anims[96] __attribute__((aligned(4)));
u8 kMainMenuResultsBossButton2Anims[96] __attribute__((aligned(4)));
u8 kMainMenuResultsButton3Anims[96] __attribute__((aligned(4)));
u8 kMainMenuMultiplayerFirstOptionAnims[96] __attribute__((aligned(4)));
u8 kMainMenuMultiplayerSecondOptionAnims[96] __attribute__((aligned(4)));
u8 kMainMenuTimeAttackFirstOptionAnims[32] __attribute__((aligned(4)));
u8 kMainMenuTimeAttackSecondOptionAnims[32] __attribute__((aligned(4)));
u8 kMainMenuChaoPoseAnims[32] __attribute__((aligned(4)));
u8 kMainMenuChaoTileLoads[16] __attribute__((aligned(4)));
u8 kMainMenuButtonBgTilemaps[8] __attribute__((aligned(4)));
u8 kMainMenuSecretCodeKeys[12] __attribute__((aligned(4)));
u8 kMainMenuObjPalette[128] __attribute__((aligned(4)));
u8 kMainMenuChaoAccessoryOffsets[16] __attribute__((aligned(4)));
u8 kMainMenuChaoMessageSprites[24] __attribute__((aligned(4)));
u8 kMainMenuTimeAttackMessageAnims[48] __attribute__((aligned(4)));
u8 kMainMenuTimeAttackMessageAltAnims[48] __attribute__((aligned(4)));
u8 kMainMenuMultiplayerMessageAnims[48] __attribute__((aligned(4)));
u8 kMainMenuMultiplayerMessageAltAnims[48] __attribute__((aligned(4)));
u8 kTitleScreenColorLabelTiles[64] __attribute__((aligned(4)));
u8 kConnectionStatusPressStartTileLoads[48] __attribute__((aligned(4)));
u8 kTitleScreenFooterTile[8] __attribute__((aligned(4)));
u8 kTitleScreenTilemapIds[16] __attribute__((aligned(4)));
u8 kTitleScreenAlphaRamp[34] __attribute__((aligned(4)));
u8 kTitleScreenContrastRgb[12] __attribute__((aligned(2)));
u8 kTitleScreenOffsetRgb[14] __attribute__((aligned(2)));
u8 kTitleScreenGammaRgb[48] __attribute__((aligned(4)));
u8 kTitleScreenShakeOffsetX[10] __attribute__((aligned(4)));
u8 kTitleScreenShakeOffsetY[10] __attribute__((aligned(2)));
u8 kOptionsMenuItemAnims[384] __attribute__((aligned(4)));
u8 kOptionsMenuPlayerDataIconAnim[8] __attribute__((aligned(4)));
u8 kDifficultySelectButtonTiles[96] __attribute__((aligned(4)));
u8 kTimeUpSettingButtonTiles[96] __attribute__((aligned(4)));
u8 kOptionsMenuLanguageValueAnims[48] __attribute__((aligned(4)));
u8 kOptionsMenuTitleAnims[48] __attribute__((aligned(4)));
u8 kOptionsMenuItemMaxValues[20] __attribute__((aligned(4)));
u8 kOptionsMenuRowBlendAlpha[128] __attribute__((aligned(4)));
u8 kNameEntryHeadlineSlideSpeeds[12] __attribute__((aligned(4)));
u8 kLinkLobbyCharacterDisplayIndex[8] __attribute__((aligned(4)));
u8 kLinkLobbyPlayerCountSprites[24] __attribute__((aligned(4)));
u8 kLinkLobbyPeerSlotOrder[12] __attribute__((aligned(4)));
u8 kLinkLobbyStageList[24] __attribute__((aligned(4)));
u8 kLinkLobbySelectStageText[16] __attribute__((aligned(4)));
u8 kLinkLobbyZoneActFormat[16] __attribute__((aligned(4)));
u8 kLinkLobbyPressAPrompt[12] __attribute__((aligned(4)));
u8 kLinkLobbyPleaseWaitText[12] __attribute__((aligned(4)));
u8 kPlayerDataButtonAnims[192] __attribute__((aligned(4)));
u8 kOptionsMenuCursorAnim[8] __attribute__((aligned(4)));
u8 kOptionsControlsHintTiles[48] __attribute__((aligned(4)));
u8 kPlayerDataTitleAnims[48] __attribute__((aligned(4)));
u8 kDifficultySelectHeadlineTiles[48] __attribute__((aligned(4)));
u8 kDifficultySelectOutlineTiles[8] __attribute__((aligned(4)));
u8 kLanguageSelectCaptionAnims[16] __attribute__((aligned(4)));
u8 kLanguageSelectButtonAnims[48] __attribute__((aligned(4)));
u8 kLanguageSelectLabelAnims[56] __attribute__((aligned(4)));
u8 kDeleteSaveButtonTiles[96] __attribute__((aligned(4)));
u8 kDeleteSaveHeadlineTiles[48] __attribute__((aligned(4)));
u8 kDeleteSaveConfirmHeadlineTiles[48] __attribute__((aligned(4)));
u8 kDeleteSaveOutlineTile[8] __attribute__((aligned(4)));
u8 kTimeUpSettingHeadlineTiles[48] __attribute__((aligned(4)));
u8 kTimeUpSettingOutlineTiles[8] __attribute__((aligned(4)));
u8 kButtonConfigResetHintTiles[48] __attribute__((aligned(4)));
u8 kButtonConfigActionLabelTiles[184] __attribute__((aligned(4)));
u8 kButtonConfigButtonIconTiles[24] __attribute__((aligned(4)));
u8 kButtonConfigHeadlineTiles[48] __attribute__((aligned(4)));
u8 kButtonConfigHighlightTile[8] __attribute__((aligned(4)));
u8 kButtonConfigCursorTiles[16] __attribute__((aligned(4)));
u8 kButtonConfigPaletteNormal[32] __attribute__((aligned(4)));
u8 kButtonConfigPaletteBlink[32] __attribute__((aligned(4)));
u8 kButtonConfigButtonMasks[8] __attribute__((aligned(4)));
u8 kNameEntryNameFrameTile[8] __attribute__((aligned(4)));
u8 kNameEntryHeadlineTiles[96] __attribute__((aligned(4)));
u8 kNameEntryArrowButtonTile[8] __attribute__((aligned(4)));
u8 kNameEntryOkButtonTile[8] __attribute__((aligned(4)));
u8 kNameEntryButtonSelectorTile[8] __attribute__((aligned(4)));
u8 kNameEntryCursorTile[8] __attribute__((aligned(4)));
u8 kNameEntryNameSlotTile[8] __attribute__((aligned(4)));
u8 kNameEntryCharTile[8] __attribute__((aligned(4)));
u8 kNameEntryAltCharTile[8] __attribute__((aligned(4)));
u8 kNameEntryScrollArrowTile[8] __attribute__((aligned(4)));
u8 kNameEntryBlockedCells[56] __attribute__((aligned(4)));
u8 kNameEntryCursorBlendAlphas[16] __attribute__((aligned(4)));
u8 kNameEntryColumnBaseChars[22] __attribute__((aligned(4)));
u8 kNameEntryWindowEdges[98] __attribute__((aligned(2)));
u8 kSoundTestTrackIds[248] __attribute__((aligned(4)));
u8 kSoundTestControlsHintTiles[48] __attribute__((aligned(4)));
u8 kSoundTestPlayStateTiles[96] __attribute__((aligned(4)));
u8 kSoundTestFrameTile[8] __attribute__((aligned(4)));
u8 kSoundTestHeadlineTiles[48] __attribute__((aligned(4)));
u8 kSoundTestDigitTiles[80] __attribute__((aligned(4)));
u8 kSoundTestSpeakerTile[8] __attribute__((aligned(4)));
u8 kSoundTestTrackTitles[4920] __attribute__((aligned(4)));
u8 kSoundTestSongNamePalette[32] __attribute__((aligned(4)));
u8 kVsCourseSelectLabelAnims[32] __attribute__((aligned(4)));
u8 kVsCourseSelectSeparatorAnims[16] __attribute__((aligned(4)));
u8 kTimeRecordDigitTileLoad[8] __attribute__((aligned(4)));
u8 kTimeRecordIndicatorTile[8] __attribute__((aligned(4)));
u8 kVsCourseSelectArrowAnim[8] __attribute__((aligned(4)));
u8 kTimeRecordCharacterTiles[80] __attribute__((aligned(4)));
u8 kTimeRecordDigitTile[8] __attribute__((aligned(4)));
u8 kTimeRecordFramesToCentiseconds[60] __attribute__((aligned(4)));
u8 kTimeRecordRowYPositions[20] __attribute__((aligned(4)));
u8 kTimeRecordRowSlideThresholds[40] __attribute__((aligned(4)));
u8 kTimeRecordRowSlideSpeeds[10] __attribute__((aligned(4)));
u8 kTimeRecordPlaceholderDigits[5] __attribute__((aligned(2)));
u8 kTimeRecordCharacterWidths[13];
u8 kVsRecordHeadlineTiles[48] __attribute__((aligned(4)));
u8 kVsRecordColumnHeaderTiles[48] __attribute__((aligned(4)));
u8 kVsRecordDigitTile[8] __attribute__((aligned(4)));
u8 kVsRecordNameCharTile[8] __attribute__((aligned(4)));
u8 kVsRecordAltNameCharTile[8] __attribute__((aligned(4)));
u8 kVsRecordScrollArrowTile[8] __attribute__((aligned(4)));
u8 kVsRecordWindowEdges[96] __attribute__((aligned(4)));
u8 kVsRecordDigitOffsetsX[8] __attribute__((aligned(4)));
u8 kVsPortraitAnimSlot0[40] __attribute__((aligned(4)));
u8 kVsPortraitAltAnimSlot0[40] __attribute__((aligned(4)));
u8 kVsPortraitAnimSlot2[72] __attribute__((aligned(4)));
u8 kVsPortraitAltAnimSlot2[56] __attribute__((aligned(4)));
u8 kVsPortraitAnimSlot3[56] __attribute__((aligned(4)));
u8 kVsPortraitAltAnimSlot3[48] __attribute__((aligned(4)));
u8 kVsPortraitAnimSlot1[72] __attribute__((aligned(4)));
u8 kVsPortraitAltAnimSlot1[32] __attribute__((aligned(4)));
u8 kVsPortraitAnimSlot4[80] __attribute__((aligned(4)));
u8 kVsPortraitAltAnimSlot4[48] __attribute__((aligned(4)));
u8 kVsPortraitAnimSlot5[24] __attribute__((aligned(4)));
u8 kVsPortraitAltAnimSlot5[24] __attribute__((aligned(4)));
u8 kVsPortraitPairAnimSlot0[48] __attribute__((aligned(4)));
u8 kVsPortraitPairAnimSlot1[40] __attribute__((aligned(4)));
u8 kVsPortraitPairAnimSlot2[56] __attribute__((aligned(4)));
u8 kVsPortraitPairAnimSlot3[24] __attribute__((aligned(4)));
u8 kVsPortraitPairAnimSlot4[24] __attribute__((aligned(4)));
u8 kVsPortraitPairAnimSlot5[40] __attribute__((aligned(4)));
u8 kVsPortraitPairAnimSlot6[48] __attribute__((aligned(4)));
u8 kVsPortraitPairAnimSlot7[24] __attribute__((aligned(4)));
u8 kVsPortraitPairAnimSlot8[40] __attribute__((aligned(4)));
u8 kCharPortraitUnusedTable9428[10] __attribute__((aligned(4)));
u8 kCharPortraitPartCounts[6] __attribute__((aligned(2)));
u8 kCharPortraitAltPartCounts[6] __attribute__((aligned(4)));
u8 kCharPortraitPairCountsA[3] __attribute__((aligned(2)));
u8 kCharPortraitPairCountsB[3];
u8 kCharPortraitPairCountsC[4] __attribute__((aligned(4)));
u8 kCharPortraitLockedPalette[32] __attribute__((aligned(4)));
u8 kCharPortraitLockedPalSlots[5] __attribute__((aligned(4)));
u8 kCharacterSelectUnlockBits[5];
u8 kVsMatchupPanelAnimSlot0[48] __attribute__((aligned(4)));
u8 kVsMatchupPanelAnimSlot1[64] __attribute__((aligned(4)));
u8 kVsMatchupPanelAnimSlot2[40] __attribute__((aligned(4)));
u8 kVsMatchupPanelAnimSlot3[48] __attribute__((aligned(4)));
u8 kVsMatchupPanelAnimSlot4[40] __attribute__((aligned(4)));
u8 kVsMatchupBgPaletteSlot0[32] __attribute__((aligned(4)));
u8 kVsMatchupBgPaletteSlot2[32] __attribute__((aligned(4)));
u8 kVsMatchupBgPaletteSlot3[32] __attribute__((aligned(4)));
u8 kVsMatchupBgPaletteSlot1[32] __attribute__((aligned(4)));
u8 kVsMatchupBgPaletteSlot4[32] __attribute__((aligned(4)));
u8 kVsMatchupPanelPartCounts[5] __attribute__((aligned(4)));
u8 kVsMatchupPanelSetByCharacter[7];
u8 kVsStartBannerAnims[16] __attribute__((aligned(4)));
u8 kVsStartBannerBounceY[12] __attribute__((aligned(4)));
u8 kVsSlotMarkerAnims[40] __attribute__((aligned(4)));
u8 kVsResultTitleAnims[16] __attribute__((aligned(4)));
u8 kVsResultBannerAnims[192] __attribute__((aligned(4)));
u8 kVsResultMenuAnims[192] __attribute__((aligned(4)));
u8 kVsResultMenuObjPalette[160] __attribute__((aligned(4)));
u8 kVsResultMenuObjPaletteExtra[64] __attribute__((aligned(4)));
u8 kVsCourseSelectHeaderAnims[24] __attribute__((aligned(4)));
u8 kCreditsUnusedIndexTable98F0[24] __attribute__((aligned(4)));
u8 kConnectionStatusTilemapIds[56] __attribute__((aligned(2)));
u8 kCreditsUnusedTable9940[64] __attribute__((aligned(4)));
u8 kOpeningEggmanTileLoads[40] __attribute__((aligned(4)));
u8 kOpeningNameTagTileLoads[40] __attribute__((aligned(4)));
u8 kCreditsCharTileCounts[12] __attribute__((aligned(4)));
u8 kCreditsRosterAnimsSonic[64] __attribute__((aligned(4)));
u8 kCreditsRosterAnimsTails[64] __attribute__((aligned(4)));
u8 kCreditsRosterAnimsKnuckles[64] __attribute__((aligned(4)));
u8 kCreditsRosterAnimsCream[64] __attribute__((aligned(4)));
u8 kCreditsRosterAnimsAmy[64] __attribute__((aligned(4)));
u8 kCreditsRosterAnimsCheese[64] __attribute__((aligned(4)));
u8 kCreditsCharacterSlotOrder[5] __attribute__((aligned(4)));
u8 kCreditsMarkX[5];
u8 kCreditsTrueEndingStartX[10] __attribute__((aligned(2)));
u8 kCreditsBlendAlphaRamp[34] __attribute__((aligned(4)));
u8 kCreditsRunOffSpeeds[8] __attribute__((aligned(2)));
u8 kCreditsRunOffPhaseFrames[14] __attribute__((aligned(2)));
u8 kCreditsPlayerAnimSequence[16] __attribute__((aligned(4)));
u8 kCreditsPlayerAnimSetSlot0[88] __attribute__((aligned(4)));
u8 kCreditsPlayerAnimSetSlot1[104] __attribute__((aligned(4)));
u8 kCreditsPlayerAnimsSonic[120] __attribute__((aligned(4)));
u8 kCreditsPlayerAnimsTails[104] __attribute__((aligned(4)));
u8 kCreditsPlayerAnimSetSlot4[104] __attribute__((aligned(4)));
u8 kCreditsPlayerAnimSetSlot5[104] __attribute__((aligned(4)));
u8 kCreditsTimelineDurations[16] __attribute__((aligned(4)));
u8 kCreditsPlayerTileCounts[24] __attribute__((aligned(4)));
u8 kCreditsSpawnDelays[16] __attribute__((aligned(4)));
u8 kCreditsSpawnPositions[120] __attribute__((aligned(4)));
u8 kCreditsAltarAnims[80] __attribute__((aligned(4)));
u8 kCreditsAltarStripOrigin[4] __attribute__((aligned(4)));
u8 kCreditsAltarRowPattern[33] __attribute__((aligned(4)));
u8 kCreditsSpotlightFlashFrames[6];
u8 kCreditsSpotlightPulseFrames[9];
u8 kCreditsSparkAnims[24] __attribute__((aligned(4)));
u8 kCreditsScrollBgTilemaps[24] __attribute__((aligned(4)));
u8 kCreditsScrollBgSectionLengths[7] __attribute__((aligned(4)));
u8 kCreditsScrollBgIndices[7];
u8 kCreditsWipeTargets[6] __attribute__((aligned(2)));
u8 kCreditsWipeSpeeds[20] __attribute__((aligned(4)));
u8 kCreditsEndingGemerlPlayTileLoads[40] __attribute__((aligned(4)));
u8 kCreditsEndingCreamPlayTileLoads[40] __attribute__((aligned(4)));
u8 kCreditsStageWarps[30] __attribute__((aligned(2)));
u8 kCreditsTimelineSteps[24] __attribute__((aligned(4)));
u8 kCreditsFlyerAnims[24] __attribute__((aligned(4)));
u8 kCreditsRosterPalette[512] __attribute__((aligned(4)));
u8 kCreditsFlyerBodyAnim[8] __attribute__((aligned(4)));
u8 kCreditsFlyerTargets[30] __attribute__((aligned(4)));
u8 kCreditsFlyerDelays[15] __attribute__((aligned(2)));
u8 kCreditsFlyerWaveSpeeds[15];
u8 kCreditsBannerAnims[32] __attribute__((aligned(4)));
u8 kCreditsTitleAnims[16] __attribute__((aligned(4)));
u8 kCreditsLanguageAnims[48] __attribute__((aligned(4)));
u8 kCreditsCaptionAnim[8] __attribute__((aligned(4)));
u8 kCreditsEndTilemaps[40] __attribute__((aligned(4)));
u8 kCreditsChaoAnim[8] __attribute__((aligned(4)));
u8 kCreditsEndPalette[192] __attribute__((aligned(4)));
u8 kCreditsRoleAnim[8] __attribute__((aligned(4)));
u8 kCreditsUnusedTableB800[4] __attribute__((aligned(4)));
u8 kCreditsObjPaletteA[32] __attribute__((aligned(4)));
u8 kCreditsObjPaletteB[32] __attribute__((aligned(4)));
u8 kCreditsRoleAnims[32] __attribute__((aligned(4)));
u8 kCreditsSpriteIndexMap[4] __attribute__((aligned(4)));
u8 kCreditsGlyphAdvances[200] __attribute__((aligned(4)));
u8 kCreditsHBlankAlphaRamp[32] __attribute__((aligned(4)));
u8 kCreditsLetterAnim[8] __attribute__((aligned(4)));
u8 kCreditsLetterPositions[38] __attribute__((aligned(4)));
u8 kCreditsLetterSpriteOrder[22] __attribute__((aligned(2)));
u8 kNewGameOpeningSpeakerVramTiles[8] __attribute__((aligned(4)));
u8 kNewGameOpeningPortraitTileSlot0[24] __attribute__((aligned(4)));
u8 kNewGameOpeningPortraitTileSlot1[32] __attribute__((aligned(4)));
u8 kNewGameOpeningPortraitTileSlot2[16] __attribute__((aligned(4)));
u8 kNewGameOpeningPortraitTileSlot3[8] __attribute__((aligned(4)));
u8 kNewGameOpeningSpeaker1Tile0[24] __attribute__((aligned(4)));
u8 kNewGameOpeningSpeaker1Tile1[32] __attribute__((aligned(4)));
u8 kNewGameOpeningSpeaker3Tile0[16] __attribute__((aligned(4)));
u8 kNewGameOpeningSpeaker3Tile1[16] __attribute__((aligned(4)));
u8 kNewGameOpeningSpeaker0Tile0[16] __attribute__((aligned(4)));
u8 kNewGameOpeningSpeaker0Tile1[16] __attribute__((aligned(4)));
u8 kNewGameOpeningSpeaker2Tile0[8] __attribute__((aligned(4)));
u8 kNewGameOpeningSpeaker2Tile1[8] __attribute__((aligned(4)));
u8 kNewGameOpeningUnusedAnimTableBA74[24] __attribute__((aligned(4)));
u8 kNewGameOpeningSpeakerAccentTile[8] __attribute__((aligned(4)));
u8 kCreditsLabelAnims[16] __attribute__((aligned(4)));
u8 kNewGameOpeningUnusedTableBAD8[160] __attribute__((aligned(4)));
u8 kVsMatchupBgPaletteSlot9[32] __attribute__((aligned(4)));
u8 kVsMatchupBgPaletteSlot5[32] __attribute__((aligned(4)));
u8 kVsMatchupBgPaletteSlot11[32] __attribute__((aligned(4)));
u8 kVsMatchupBgPaletteSlot7[32] __attribute__((aligned(4)));
u8 kVsMatchupBgPaletteSlot10[32] __attribute__((aligned(4)));
u8 kVsMatchupBgPaletteSlot6[32] __attribute__((aligned(4)));
u8 kVsMatchupBgPaletteSlot12[32] __attribute__((aligned(4)));
u8 kVsMatchupBgPaletteSlot8[32] __attribute__((aligned(4)));
u8 kNewGameOpeningDialogLines[27] __attribute__((aligned(4)));
u8 kNewGameOpeningDialogPoses[27];
u8 kNewGameOpeningPortraitSpriteCounts[4] __attribute__((aligned(2)));
u8 kNewGameOpeningSpeakerCountSlot0[3] __attribute__((aligned(2)));
u8 kNewGameOpeningSpeakerCountSlot1[2];
u8 kNewGameOpeningSpeakerCountSlot2[2];
u8 kNewGameOpeningSpeakerExtraCounts[2];
u8 kNewGameOpeningSpeakerInitialPoses[3];
u8 kNewGameOpeningReplyLines[27] __attribute__((aligned(2)));
u8 kNewGameOpeningReplyPoses[27];
u8 kNewGameOpeningIntroTextIds[5] __attribute__((aligned(4)));
u8 kNewGameOpeningEndingTextIds[3];
u8 kNewGameOpeningArrivalATiles[32] __attribute__((aligned(4)));
u8 kNewGameOpeningArrivalBTiles[24] __attribute__((aligned(4)));
u8 kNewGameOpeningArrivalBAccentTile[8] __attribute__((aligned(4)));
u8 kNewGameOpeningArrivalCTiles[24] __attribute__((aligned(4)));
u8 kNewGameOpeningArrivalCAccentTile[8] __attribute__((aligned(4)));
u8 kNewGameOpeningArrivalCSpeeds[8] __attribute__((aligned(4)));
u8 kNewGameOpeningResultTilemaps[36] __attribute__((aligned(4)));
u8 kNewGameOpeningResultStartY[8] __attribute__((aligned(4)));
u8 kNewGameOpeningResultCharacterIds[4] __attribute__((aligned(4)));

/* Contiguous credits table (127 * 40 = 5080 bytes: CreatedBy + SonicTeam + Producer + YN) */
u8 kCreditsStaffEntries[5080] __attribute__((aligned(4)));

/* Internal data-pointer tables pointing into the RAM arrays above */
struct Data122PtrEntry {
    u16 unk0;
    u16 unk2;
    u16 unk4;
    u16 unk6;
    const void *ptr;
};

const struct Data122PtrEntry kBgPaletteAnimSet0Entries[4] __attribute__((aligned(4))) = {
    { 0x0030, 0x0010, 0x0002, 0x0000, (const void *)kBgPaletteAnimSet0Frame0 },
    { 0x0090, 0x0010, 0x0002, 0x0000, (const void *)kBgPaletteAnimSet0Frame1 },
    { 0x00A0, 0x0010, 0x0002, 0x0000, (const void *)kBgPaletteAnimSet0Frame2 },
    { 0x00B0, 0x0010, 0x0002, 0x0000, (const void *)kBgPaletteAnimSet0Frame3 },
};

const struct Data122PtrEntry kBgPaletteAnimSet1Entries[1] __attribute__((aligned(4))) = {
    { 0x0060, 0x0010, 0x0007, 0x0000, (const void *)kBgPaletteAnimSet1Frame0 },
};

const struct Data122PtrEntry kBgPaletteAnimSet2Entries[6] __attribute__((aligned(4))) = {
    { 0x0070, 0x0010, 0x0008, 0x0000, (const void *)kBgPaletteAnimSet2Frame0 },
    { 0x0050, 0x0010, 0x0008, 0x0000, (const void *)kBgPaletteAnimSet2Frame1 },
    { 0x0060, 0x0010, 0x0002, 0x0000, (const void *)kBgPaletteAnimSet2Frame2 },
    { 0x0080, 0x0010, 0x0002, 0x0000, (const void *)kBgPaletteAnimSet2Frame3 },
    { 0x00A0, 0x0010, 0x0006, 0x0000, (const void *)kBgPaletteAnimSet2Frame4 },
    { 0x0090, 0x0010, 0x0006, 0x0000, (const void *)kBgPaletteAnimSet2Frame5 },
};

const struct Data122PtrEntry kBgPaletteAnimSet3Entries[3] __attribute__((aligned(4))) = {
    { 0x0060, 0x0010, 0x000C, 0x0000, (const void *)kBgPaletteAnimSet3Frame0 },
    { 0x0070, 0x0010, 0x000C, 0x0000, (const void *)kBgPaletteAnimSet3Frame1 },
    { 0x0050, 0x0010, 0x000C, 0x0000, (const void *)kBgPaletteAnimSet3Frame2 },
};

const struct Data122PtrEntry kBgPaletteAnimSet4Entries[1] __attribute__((aligned(4))) = {
    { 0x00E0, 0x0010, 0x0010, 0x0000, (const void *)kBgPaletteAnimSet4Frame0 },
};

const struct Data122PtrEntry kBgPaletteAnimSet5Entries[13] __attribute__((aligned(4))) = {
    { 0x0009, 0x0004, 0x0006, 0x0000, (const void *)kBgPaletteAnimSet5Frame0 },
    { 0x000D, 0x0002, 0x0002, 0x0000, (const void *)kBgPaletteAnimSet5Frame1 },
    { 0x002A, 0x0004, 0x0006, 0x0000, (const void *)kBgPaletteAnimSet5Frame2 },
    { 0x002E, 0x0001, 0x0002, 0x0000, (const void *)kBgPaletteAnimSet5Frame3 },
    { 0x0050, 0x0010, 0x0002, 0x0000, (const void *)kBgPaletteAnimSet5Frame4 },
    { 0x0061, 0x0004, 0x0002, 0x0000, (const void *)kBgPaletteAnimSet5Frame5 },
    { 0x0069, 0x0006, 0x0002, 0x0000, (const void *)kBgPaletteAnimSet5Frame6 },
    { 0x0075, 0x0001, 0x0002, 0x0000, (const void *)kBgPaletteAnimSet5Frame7 },
    { 0x0097, 0x0002, 0x0004, 0x0000, (const void *)kBgPaletteAnimSet5Frame8 },
    { 0x00A1, 0x0008, 0x0008, 0x0000, (const void *)kBgPaletteAnimSet5Frame9 },
    { 0x00D1, 0x0008, 0x0020, 0x0000, (const void *)kBgPaletteAnimSet5Frame10 },
    { 0x00E1, 0x0008, 0x0020, 0x0000, (const void *)kBgPaletteAnimSet5Frame11 },
    { 0x00F1, 0x0008, 0x0020, 0x0000, (const void *)kBgPaletteAnimSet5Frame12 },
};

const struct Data122PtrEntry kBgPaletteAnimSet6Entries[4] __attribute__((aligned(4))) = {
    { 0x0071, 0x0008, 0x0008, 0x0000, (const void *)kBgPaletteAnimSet6Frame0 },
    { 0x0090, 0x0010, 0x0002, 0x0000, (const void *)kBgPaletteAnimSet6Frame1 },
    { 0x00A0, 0x0010, 0x0002, 0x0000, (const void *)kBgPaletteAnimSet6Frame2 },
    { 0x00F0, 0x0010, 0x001F, 0x0000, (const void *)kBgPaletteAnimSet6Frame3 },
};

const struct Data122PtrEntry kBgPaletteAnimSet8Entries[2] __attribute__((aligned(4))) = {
    { 0x0000, 0x00A0, 0x000E, 0x0000, (const void *)kBgPaletteAnimSet8Frame0 },
    { 0x00F0, 0x0010, 0x000A, 0x0000, (const void *)kBgPaletteAnimSet8Frame1 },
};

const struct Data122PtrEntry kBgPaletteAnimSet11Entries[1] __attribute__((aligned(4))) = {
    { 0x0091, 0x0008, 0x0008, 0x0000, (const void *)kBgPaletteAnimSet11Frame0 },
};

const struct Data122PtrEntry kBgPaletteAnimSet20Entries[1] __attribute__((aligned(4))) = {
    { 0x0091, 0x0008, 0x0008, 0x0000, (const void *)kBgPaletteAnimSet20Frame0 },
};

struct Unk_080D8A84 {
    u16 unk0;
    u8 pad[2];
    const void *ptr;
};

const struct Unk_080D8A84 kSoundTestSongNameCharTile __attribute__((aligned(4))) = {
    0x0462, { 0, 0 }, NULL
};

const void *const kCharPortraitAnims[6] __attribute__((aligned(4))) = {
    (const void *)kVsPortraitAnimSlot0, (const void *)kVsPortraitAnimSlot1, (const void *)kVsPortraitAnimSlot2,
    (const void *)kVsPortraitAnimSlot3, (const void *)kVsPortraitAnimSlot4, (const void *)kVsPortraitAnimSlot5,
};
const void *const kCharPortraitAnimsAlt[6] __attribute__((aligned(4))) = {
    (const void *)kVsPortraitAltAnimSlot0, (const void *)kVsPortraitAltAnimSlot1, (const void *)kVsPortraitAltAnimSlot2,
    (const void *)kVsPortraitAltAnimSlot3, (const void *)kVsPortraitAltAnimSlot4, (const void *)kVsPortraitAltAnimSlot5,
};
const void *const kCharPortraitPairAnims[9] __attribute__((aligned(4))) = {
    (const void *)kVsPortraitPairAnimSlot0, (const void *)kVsPortraitPairAnimSlot1, (const void *)kVsPortraitPairAnimSlot2,
    (const void *)kVsPortraitPairAnimSlot3, (const void *)kVsPortraitPairAnimSlot4, (const void *)kVsPortraitPairAnimSlot5,
    (const void *)kVsPortraitPairAnimSlot6, (const void *)kVsPortraitPairAnimSlot7, (const void *)kVsPortraitPairAnimSlot8,
};
const void *const kVsMatchupPanelAnims[5] __attribute__((aligned(4))) = {
    (const void *)kVsMatchupPanelAnimSlot0, (const void *)kVsMatchupPanelAnimSlot1, (const void *)kVsMatchupPanelAnimSlot2,
    (const void *)kVsMatchupPanelAnimSlot3, (const void *)kVsMatchupPanelAnimSlot4,
};
const void *const kCreditsRosterAnimSets[6] __attribute__((aligned(4))) = {
    (const void *)kCreditsRosterAnimsSonic, (const void *)kCreditsRosterAnimsTails, (const void *)kCreditsRosterAnimsKnuckles,
    (const void *)kCreditsRosterAnimsCream, (const void *)kCreditsRosterAnimsAmy, (const void *)kCreditsRosterAnimsCheese,
};
const void *const kCreditsPlayerAnimSets[6] __attribute__((aligned(4))) = {
    (const void *)kCreditsPlayerAnimSetSlot0, (const void *)kCreditsPlayerAnimSetSlot1, (const void *)kCreditsPlayerAnimsSonic,
    (const void *)kCreditsPlayerAnimsTails, (const void *)kCreditsPlayerAnimSetSlot4, (const void *)kCreditsPlayerAnimSetSlot5,
};
const void *const kNewGameOpeningPortraitTiles[4] __attribute__((aligned(4))) = {
    (const void *)kNewGameOpeningPortraitTileSlot0, (const void *)kNewGameOpeningPortraitTileSlot1,
    (const void *)kNewGameOpeningPortraitTileSlot2, (const void *)kNewGameOpeningPortraitTileSlot3,
};
const void *const kNewGameOpeningSpeaker0TileList[3] __attribute__((aligned(4))) = {
    (const void *)kNewGameOpeningSpeaker0Tile0, (const void *)kNewGameOpeningSpeaker0Tile1, (const void *)kNewGameOpeningSpeaker0Tile1,
};
const void *const kNewGameOpeningSpeaker1TileList[2] __attribute__((aligned(4))) = {
    (const void *)kNewGameOpeningSpeaker1Tile0, (const void *)kNewGameOpeningSpeaker1Tile1,
};
const void *const kNewGameOpeningSpeaker3TileList[2] __attribute__((aligned(4))) = {
    (const void *)kNewGameOpeningSpeaker3Tile0, (const void *)kNewGameOpeningSpeaker3Tile1,
};
const void *const kNewGameOpeningSpeaker2TileList[2] __attribute__((aligned(4))) = {
    (const void *)kNewGameOpeningSpeaker2Tile0, (const void *)kNewGameOpeningSpeaker2Tile1,
};

/* Stage notification font (337 entries = 0x151) and 6-language string pointer tables */
typedef struct {
    u16 anim;
    u8 pattern;
    u8 unk3;
    u8 unk4;
    u8 pad;
} StoreNotifChar; /* matches NotifGlyphInfo (6 bytes) */

#define NOTIF_FONT_COUNT 0x151
#define NOTIF_LANG_COUNT 6
#define NOTIF_STR_COUNT  256

StoreNotifChar kNotifGlyphMetrics[NOTIF_FONT_COUNT] __attribute__((aligned(4)));
static const u16 *sNotificationTexts[NOTIF_LANG_COUNT][NOTIF_STR_COUNT];
const u16 *(*kNotifStringsByLang[NOTIF_LANG_COUNT])[NOTIF_STR_COUNT] = {
    &sNotificationTexts[0], &sNotificationTexts[1], &sNotificationTexts[2],
    &sNotificationTexts[3], &sNotificationTexts[4], &sNotificationTexts[5],
};

/* ======================== Table Descriptor Registry ======================== */

typedef enum {
    TB_KIND_BYTES = 0,
    TB_KIND_ASCII,
    TB_KIND_SONG_NAMES,
} TableSymKind;

typedef struct {
    u8 bundle;
    const char *name;
    u8 *ram;
    u32 byteSize;
    TableSymKind kind;
} TableSymDesc;

static const TableSymDesc kTableSyms[] = {

    { 0, "gUnknown_080D56DC", kGemerlDashSpeeds, 20u, TB_KIND_BYTES },
    { 0, "gUnknown_080D56F0", kGemerlJumpParams, 52u, TB_KIND_BYTES },
    { 0, "gUnknown_080D5724", kGemerlZone2AttackStates, 8u, TB_KIND_BYTES },
    { 0, "gUnknown_080D572C", kGemerlZone4AttackStates, 16u, TB_KIND_BYTES },
    { 0, "gUnknown_080D573C", kGemerlZone6AttackStates, 16u, TB_KIND_BYTES },
    { 0, "gUnknown_080D574C", kGemerlFinalAttackStates, 16u, TB_KIND_BYTES },
    { 0, "gUnknown_080D575C", kBoss1GroundPlateAnims, 36u, TB_KIND_BYTES },
    { 0, "gUnknown_080D5780", kBoss2SpriteAnims, 64u, TB_KIND_BYTES },
    { 0, "gUnknown_080D57C0", kBoss2BounceSpeeds, 5u, TB_KIND_BYTES },
    { 0, "gUnknown_080D57C5", kBoss2ExplosionDelays, 7u, TB_KIND_BYTES },
    { 1, "gUnknown_080D58CC", kBoss5AttackDelay, 20u, TB_KIND_BYTES },
    { 1, "gUnknown_080D58E0", kBoss6BallLaunchDelays, 20u, TB_KIND_BYTES },
    { 1, "sBoss7AnimsCockpit", kBoss7CockpitAnimChoices, 16u, TB_KIND_BYTES },
    { 1, "gUnknown_080D5904", kBoss7AnimsEggman, 40u, TB_KIND_BYTES },
    { 1, "gUnknown_080D592C", kBoss7AnimsGemerl, 20u, TB_KIND_BYTES },
    { 1, "gUnknown_080D5940", kBoss7AttackIntervals, 20u, TB_KIND_BYTES },
    { 1, "gUnknown_080D5954", kBoss7SwingSpeeds, 36u, TB_KIND_BYTES },
    { 1, "gUnknown_080D5978", kBoss7AttackChances, 32u, TB_KIND_BYTES },
    { 1, "gUnknown_080D5998", kBoss7ChainImpulses, 84u, TB_KIND_BYTES },
    { 1, "gUnknown_080D59EC", kBoss7TubePositions, 16u, TB_KIND_BYTES },
    { 1, "gUnknown_080D59FC", kBoss7ExplosionTiles, 24u, TB_KIND_BYTES },
    { 1, "gUnknown_080D5A14", kBoss7ShardTiles, 48u, TB_KIND_BYTES },
    { 1, "gUnknown_080D5A44", kBoss7SmokeTiles, 32u, TB_KIND_BYTES },
    { 1, "gUnknown_080D5A64", kBoss7BurstAngles, 8u, TB_KIND_BYTES },
    { 1, "gUnknown_080D5A6C", kBossParticleKinds, 120u, TB_KIND_BYTES },
    { 1, "gUnknown_080D5AE4", kEggmanEscapeUnitScale, 4u, TB_KIND_BYTES },
    { 1, "gUnknown_080D5AE8", kEggmanEscapeExitX, 14u, TB_KIND_BYTES },
    { 1, "gUnknown_080D5AF6", kBossCommonPartnerRect, 10u, TB_KIND_BYTES },
    { 1, "gUnknown_080D5B78", kGemerlExplosionOffsets, 16u, TB_KIND_BYTES },
    { 1, "gUnknown_080D5B88", kGemerlDropColumnX, 40u, TB_KIND_BYTES },
    { 1, "gUnknown_080D5BB0", kGemerlRiseOffsetX, 40u, TB_KIND_BYTES },
    { 1, "gUnknown_080D5BD8", kGemerlSweepSpeeds, 20u, TB_KIND_BYTES },
    { 1, "gUnknown_080D5BEC", kGemerlAccelTable, 28u, TB_KIND_BYTES },
    { 1, "sBossFinalAnimsHandsLeft", kBossFinalLeftHandAnimPairs, 24u, TB_KIND_BYTES },
    { 1, "sBossFinalAnimsHandsRight", kBossFinalRightHandAnimPairs, 24u, TB_KIND_BYTES },
    { 1, "gUnknown_080D5C38", kBossFinalEggmanAnims, 16u, TB_KIND_BYTES },
    { 1, "gUnknown_080D5C48", kBossFinalDefeatDelays, 8u, TB_KIND_BYTES },
    { 1, "gUnknown_080D5C50", kBossFinalOrbSpeeds, 20u, TB_KIND_BYTES },
    { 1, "gUnknown_080D5C64", kBossFinalUnusedThresholdTable5C64, 12u, TB_KIND_BYTES },
    { 1, "gUnknown_080D5C70", kBossFinalHandPauseFrames, 8u, TB_KIND_BYTES },
    { 1, "gUnknown_080D5C78", kBossFinalHandPunchOrder, 8u, TB_KIND_BYTES },
    { 1, "gUnknown_080D5C80", kBossFinalBodyShakeOffsets, 32u, TB_KIND_BYTES },
    { 1, "gUnknown_080D5CA0", kBossFinalAttackOrder, 4u, TB_KIND_BYTES },
    { 1, "gUnknown_080D5CA4", kBossFinalOrbCollideStart, 4u, TB_KIND_BYTES },
    { 1, "sBossExtraAnimsChaosEmeralds", kBossFinalEmeraldSpriteParams, 44u, TB_KIND_BYTES },
    { 1, "gUnknown_080D5CD4", kBossFinalEmeraldLaunchVel, 56u, TB_KIND_BYTES },
    { 1, "gAnimPatternBossExtraElectricSpark", kBossExtraSparkAnimPairs, 12u, TB_KIND_BYTES },
    { 1, "gUnknown_080D5D18", kBossExtraAttackPattern, 8u, TB_KIND_BYTES },
    { 1, "gUnknown_080D5D20", kBossExtraSpinSteps, 16u, TB_KIND_BYTES },
    { 1, "gUnknown_080D5D30", kBossExtraBeamAngles, 32u, TB_KIND_BYTES },
    { 1, "gUnknown_080D5D50", kBossExtraMissileDelays, 20u, TB_KIND_BYTES },
    { 1, "gUnknown_080D5D64", kBossExtraArmNodeOffsetX, 128u, TB_KIND_BYTES },
    { 1, "gUnknown_080D5DE4", kBossExtraArmNodeOffsetY, 128u, TB_KIND_BYTES },
    { 1, "gUnknown_080D5E64", kBossExtraArmRestOffsets, 32u, TB_KIND_BYTES },
    { 1, "gUnknown_080D5E84", kBossExtraBeamWindowRows, 320u, TB_KIND_BYTES },
    { 1, "gUnknown_080D5FC4", kBossExtraBeamSlopes, 336u, TB_KIND_BYTES },
    { 2, "gUnknown_080CF51C", kRampSurfaceHeights, 80u, TB_KIND_BYTES },
    { 2, "gUnknown_080CF56C", kRampLaunchSpeeds, 24u, TB_KIND_BYTES },
    { 2, "sWindupOffsets", kBouncyBarCoilOffsets, 12u, TB_KIND_BYTES },
    { 2, "gUnknown_080CF590", kBreakableWallSpriteInfo, 72u, TB_KIND_BYTES },
    { 2, "gUnknown_080CF5D8", kBreakableWallDamageAnims, 96u, TB_KIND_BYTES },
    { 2, "gUnknown_080CF638", kBreakableWallDebrisSprites, 72u, TB_KIND_BYTES },
    { 2, "sOamFlags", kFlatSpringSpriteFlags, 16u, TB_KIND_BYTES },
    { 2, "gUnknown_080CF690", kOmochaoPickupAnims, 12u, TB_KIND_BYTES },
    { 2, "sTileInfoBtnPlatforms", kButtonPlatformZoneTileLoads, 44u, TB_KIND_BYTES },
    { 2, "sTileInfoTimerDigits", kBonusCapsuleClockDigitTileLoads, 168u, TB_KIND_BYTES },
    { 2, "gUnknown_080CF770", kBonusBannerTiles, 56u, TB_KIND_BYTES },
    { 2, "gTileInfoAnimals", kBonusCapsuleZoneAnimalTileLoads, 168u, TB_KIND_BYTES },
    { 2, "sSwitchesPositions", kBonusCapsuleSwitchCoords, 20u, TB_KIND_BYTES },
    { 2, "gUnknown_080CF864", kBonusCapsuleTargetScores, 7u, TB_KIND_BYTES },
    { 2, "gUnknown_080CF86B", kBonusLifeIconVariants, 5u, TB_KIND_BYTES },
    { 2, "gUnknown_080CF870", kBonusCapsuleGoalDigitPositions, 48u, TB_KIND_BYTES },
    { 2, "gUnknown_080CF8A0", kBonusCapsuleDebrisTransform, 4u, TB_KIND_BYTES },
    { 2, "gUnknown_080CF8A4", kBonusCapsuleUnusedTable, 24u, TB_KIND_BYTES },
    { 2, "gUnknown_080CF8BC", kBonusTimerSecondDigits, 122u, TB_KIND_BYTES },
    { 2, "gUnknown_080CF936", kBonusTimerFrameDigits, 120u, TB_KIND_BYTES },
    { 2, "sFrameCountPerSecond", kBonusGameFrameTotalsByCount, 122u, TB_KIND_BYTES },
    { 2, "gUnknown_080CFA28", kBonusTimerMinuteFrames, 22u, TB_KIND_BYTES },
    { 2, "gUnknown_080CFA3E", kBonusCapsuleAnimalVelX, 16u, TB_KIND_BYTES },
    { 2, "gUnknown_080CFA4E", kBonusCapsuleDirSigns, 2u, TB_KIND_BYTES },
    { 2, "sBonusLifeIconVariants", kBonusEnemiesLifeIconVariants, 8u, TB_KIND_BYTES },
    { 2, "sUfoActs", kBonusUfoActSlots, 8u, TB_KIND_BYTES },
    { 2, "gUnknown_080CFBC8", kDeathCrusherSpeedups, 12u, TB_KIND_BYTES },
    { 2, "gUnknown_080CFBD4", kPlatformPathZone0Path0, 36u, TB_KIND_BYTES },
    { 2, "gUnknown_080CFBF8", kPlatformPathZone0Path1, 18u, TB_KIND_BYTES },
    { 2, "gUnknown_080CFC0A", kPlatformPathZone1Path0, 36u, TB_KIND_BYTES },
    { 2, "gUnknown_080CFC2E", kPlatformPathZone1Path1, 18u, TB_KIND_BYTES },
    { 2, "gUnknown_080CFC40", kPlatformPathZone2Path0, 48u, TB_KIND_BYTES },
    { 2, "gUnknown_080CFC70", kPlatformPathZone2Path1, 30u, TB_KIND_BYTES },
    { 2, "gUnknown_080CFC8E", kPlatformPathZone2Path2, 36u, TB_KIND_BYTES },
    { 2, "gUnknown_080CFCB2", kPlatformPathZone2Path3, 30u, TB_KIND_BYTES },
    { 2, "gUnknown_080CFCD0", kPlatformPathZone2Path4, 24u, TB_KIND_BYTES },
    { 2, "gUnknown_080CFCE8", kPlatformPathZone2Path5, 30u, TB_KIND_BYTES },
    { 2, "gUnknown_080CFD06", kPlatformPathZone2Path6, 60u, TB_KIND_BYTES },
    { 2, "gUnknown_080CFD42", kPlatformPathZone2Path7, 30u, TB_KIND_BYTES },
    { 2, "gUnknown_080CFD60", kPlatformPathZone2Path8, 24u, TB_KIND_BYTES },
    { 2, "gUnknown_080CFD78", kPlatformPathZone2Path9, 66u, TB_KIND_BYTES },
    { 2, "gUnknown_080CFDBA", kPlatformPathZone3Path0, 36u, TB_KIND_BYTES },
    { 2, "gUnknown_080CFDDE", kPlatformPathZone3Path1, 18u, TB_KIND_BYTES },
    { 2, "gUnknown_080CFDF0", kPlatformPathZone4Path0, 36u, TB_KIND_BYTES },
    { 2, "gUnknown_080CFE14", kPlatformPathZone4Path1, 18u, TB_KIND_BYTES },
    { 2, "gUnknown_080CFE26", kPlatformPathZone5Path0, 30u, TB_KIND_BYTES },
    { 2, "gUnknown_080CFE44", kPlatformPathZone5Path1, 18u, TB_KIND_BYTES },
    { 2, "gUnknown_080CFE56", kPlatformPathZone5Path2, 24u, TB_KIND_BYTES },
    { 2, "gUnknown_080CFE6E", kPlatformPathZone5Path3, 30u, TB_KIND_BYTES },
    { 2, "gUnknown_080CFE8C", kPlatformPathZone5Path4, 30u, TB_KIND_BYTES },
    { 2, "gUnknown_080CFEAA", kPlatformPathZone5Path5, 30u, TB_KIND_BYTES },
    { 2, "gUnknown_080CFEC8", kPlatformPathZone5Path6, 36u, TB_KIND_BYTES },
    { 2, "gUnknown_080CFEEC", kPlatformPathZone5Path7, 30u, TB_KIND_BYTES },
    { 2, "gUnknown_080CFF0A", kPlatformPathZone5Path8, 24u, TB_KIND_BYTES },
    { 2, "gUnknown_080CFF22", kPlatformPathZone5Path9, 36u, TB_KIND_BYTES },
    { 2, "gUnknown_080CFF46", kPlatformPathZone5Path10, 24u, TB_KIND_BYTES },
    { 2, "gUnknown_080CFF5E", kPlatformPathZone5Path11, 30u, TB_KIND_BYTES },
    { 2, "gUnknown_080CFF7C", kPlatformPathZone5Path12, 18u, TB_KIND_BYTES },
    { 2, "gUnknown_080CFF8E", kPlatformPathZone5Path13, 30u, TB_KIND_BYTES },
    { 2, "gUnknown_080CFFAC", kPlatformPathZone5Path14, 24u, TB_KIND_BYTES },
    { 2, "gUnknown_080CFFC4", kPlatformPathZone5Path15, 18u, TB_KIND_BYTES },
    { 2, "gUnknown_080CFFD6", kPlatformPathZone5Path16, 30u, TB_KIND_BYTES },
    { 2, "gUnknown_080CFFF4", kPlatformPathZone5Path17, 18u, TB_KIND_BYTES },
    { 2, "gUnknown_080D0006", kPlatformPathZone5Path18, 18u, TB_KIND_BYTES },
    { 2, "gUnknown_080D0018", kPlatformPathZone5Path19, 18u, TB_KIND_BYTES },
    { 2, "gUnknown_080D002A", kPlatformPathZone5Path20, 42u, TB_KIND_BYTES },
    { 2, "gUnknown_080D0054", kPlatformPathZone5Path21, 30u, TB_KIND_BYTES },
    { 2, "gUnknown_080D0072", kPlatformPathZone5Path22, 24u, TB_KIND_BYTES },
    { 2, "gUnknown_080D008A", kPlatformPathZone5Path23, 42u, TB_KIND_BYTES },
    { 2, "gUnknown_080D00B4", kPlatformPathZone5Path24, 24u, TB_KIND_BYTES },
    { 2, "gUnknown_080D00CC", kPlatformPathZone5Path25, 18u, TB_KIND_BYTES },
    { 2, "gUnknown_080D00DE", kPlatformPathZone5Path26, 30u, TB_KIND_BYTES },
    { 2, "gUnknown_080D00FC", kPlatformPathZone5Path27, 18u, TB_KIND_BYTES },
    { 2, "gUnknown_080D010E", kPlatformPathZone6Path0, 36u, TB_KIND_BYTES },
    { 2, "gUnknown_080D0132", kPlatformPathZone6Path1, 18u, TB_KIND_BYTES },
    { 2, "gUnknown_080D0144", kIceSpikeTileOffsets, 6u, TB_KIND_BYTES },
    { 2, "gUnknown_080D014C", kIceSpikeShardParams, 448u, TB_KIND_BYTES },
    { 2, "gUnknown_080D030C", kIceSpikeShardSpriteIndices, 28u, TB_KIND_BYTES },
    { 3, "gMedalTimes", kGameMedalTimeThresholds, 292u, TB_KIND_BYTES },
    { 3, "gUnknown_080D1B64", kStageControllerWaterEntry0, 12u, TB_KIND_BYTES },
    { 3, "gUnknown_080D1B70", kStageControllerWaterEntry1, 12u, TB_KIND_BYTES },
    { 3, "gUnknown_080D1B7C", kStageControllerWaterEntry2, 12u, TB_KIND_BYTES },
    { 3, "gUnknown_080D1B88", kStageControllerWaterEntry3, 12u, TB_KIND_BYTES },
    { 3, "gUnknown_080D1B94", kStageControllerWaterEntry4, 12u, TB_KIND_BYTES },
    { 3, "gUnknown_080D1BA0", kStageControllerWaterEntry5, 12u, TB_KIND_BYTES },
    { 3, "gUnknown_080D1BAC", kStageControllerWaterEntry6, 12u, TB_KIND_BYTES },
    { 3, "gUnknown_080D1BB8", kStageControllerWaterEntry7, 12u, TB_KIND_BYTES },
    { 3, "gUnknown_080D1BC4", kWaterUnderwaterPlayerPalettes, 40u, TB_KIND_BYTES },
    { 3, "gUnknown_080D1BEC", kWaterUnderwaterSlot2Palettes, 10u, TB_KIND_BYTES },
    { 3, "gUnknown_080D1BF6", kWaterUnderwaterObjPalettes, 10u, TB_KIND_BYTES },
    { 4, "gUnknown_080D1E20", kAkatentoSprites, 16u, TB_KIND_BYTES },
    { 4, "gUnknown_080D1E30", kAotentoSprites, 32u, TB_KIND_BYTES },
    { 4, "gUnknown_080D1E50", kAotentoRiseSpeeds, 3u, TB_KIND_BYTES },
    { 4, "gUnknown_080D1E54", kCondorSprites, 48u, TB_KIND_BYTES },
    { 4, "gUnknown_080D1E84", kCondorProjectileSprites, 16u, TB_KIND_BYTES },
    { 4, "sTileInfoGekoGeko", kGekoGekoTileLoads, 24u, TB_KIND_BYTES },
    { 4, "gUnknown_080D1EAC", kBuzzerSprites, 24u, TB_KIND_BYTES },
    { 4, "gUnknown_080D1EC4", kBuzzerProjectileSprites, 8u, TB_KIND_BYTES },
    { 4, "gUnknown_080D1ECC", kApeSprites, 24u, TB_KIND_BYTES },
    { 4, "gUnknown_080D1EE4", kApeProjectileSprites, 16u, TB_KIND_BYTES },
    { 4, "gUnknown_080D1EF4", kMinimoleSprites, 24u, TB_KIND_BYTES },
    { 4, "gUnknown_080D1F0C", kTakkonSprites, 16u, TB_KIND_BYTES },
    { 4, "gUnknown_080D1F1C", kTakkonProjectileSprites, 16u, TB_KIND_BYTES },
    { 4, "gUnknown_080D1F2C", kJousunSprites, 32u, TB_KIND_BYTES },
    { 4, "gUnknown_080D1F4C", kUutsuboSprites, 16u, TB_KIND_BYTES },
    { 4, "gUnknown_080D1F5C", kGaoGaoSprites, 16u, TB_KIND_BYTES },
    { 4, "gUnknown_080D1F6C", kJugglingSprites, 16u, TB_KIND_BYTES },
    { 4, "gUnknown_080D1F7C", kJugglingPinSprites, 16u, TB_KIND_BYTES },
    { 4, "gUnknown_080D1F8C", kBuBuSprites, 32u, TB_KIND_BYTES },
    { 4, "gUnknown_080D1FAC", kBuBuRiseSpeeds, 3u, TB_KIND_BYTES },
    { 4, "gUnknown_080D1FB0", kGuardSprites, 16u, TB_KIND_BYTES },
    { 4, "gUnknown_080D1FC0", kGuardProjSprites, 16u, TB_KIND_BYTES },
    { 4, "gUnknown_080D1FD0", kYadokkSprites, 32u, TB_KIND_BYTES },
    { 4, "gUnknown_080D1FF0", kYadokkProjectileSprites, 8u, TB_KIND_BYTES },
    { 4, "gUnknown_080D1FF8", kYadokkProjectileRiseSpeeds, 12u, TB_KIND_BYTES },
    { 4, "gUnknown_080D2004", kGinpeSprites, 16u, TB_KIND_BYTES },
    { 4, "gUnknown_080D2014", kGinpeProjectileSprites, 16u, TB_KIND_BYTES },
    { 4, "gUnknown_080D2024", kYukigasenSprites, 16u, TB_KIND_BYTES },
    { 4, "gUnknown_080D2034", kYukigasenSnowballSprites, 16u, TB_KIND_BYTES },
    { 4, "gUnknown_080D2044", kHariisenSprites, 40u, TB_KIND_BYTES },
    { 4, "gUnknown_080D20AC", kHariisenVertNeedleAngles, 4u, TB_KIND_BYTES },
    { 4, "gUnknown_080D20B0", kHariisenDiagNeedleAngles, 8u, TB_KIND_BYTES },
    { 4, "gUnknown_080D20B8", kHariisenFlashIntervals, 12u, TB_KIND_BYTES },
    { 4, "gUnknown_080D20C4", kMuukadenSprites, 72u, TB_KIND_BYTES },
    { 4, "gUnknown_080D210C", kMarunSprites, 32u, TB_KIND_BYTES },
    { 4, "gUnknown_080D212C", kClamSprites, 48u, TB_KIND_BYTES },
    { 4, "gUnknown_080D215C", kKamakiSprites, 32u, TB_KIND_BYTES },
    { 4, "gUnknown_080D217C", kKamakiProjOffsetX, 4u, TB_KIND_BYTES },
    { 4, "gUnknown_080D2180", kGuruGuruSprites, 24u, TB_KIND_BYTES },
    { 4, "gUnknown_080D2198", kKyacchaaSprites, 32u, TB_KIND_BYTES },
    { 4, "gUnknown_080D21B8", kBgPaletteAnimSet0Frame0, 68u, TB_KIND_BYTES },
    { 4, "gUnknown_080D21FC", kBgPaletteAnimSet0Frame1, 68u, TB_KIND_BYTES },
    { 4, "gUnknown_080D2240", kBgPaletteAnimSet0Frame2, 68u, TB_KIND_BYTES },
    { 4, "gUnknown_080D2284", kBgPaletteAnimSet0Frame3, 68u, TB_KIND_BYTES },
    { 4, "gUnknown_080D22F8", kBgPaletteAnimSet1Frame0, 240u, TB_KIND_BYTES },
    { 4, "gUnknown_080D23F4", kBgPaletteAnimSet2Frame0, 272u, TB_KIND_BYTES },
    { 4, "gUnknown_080D2504", kBgPaletteAnimSet2Frame1, 272u, TB_KIND_BYTES },
    { 4, "gUnknown_080D2614", kBgPaletteAnimSet2Frame2, 68u, TB_KIND_BYTES },
    { 4, "gUnknown_080D2658", kBgPaletteAnimSet2Frame3, 68u, TB_KIND_BYTES },
    { 4, "gUnknown_080D269C", kBgPaletteAnimSet2Frame4, 204u, TB_KIND_BYTES },
    { 4, "gUnknown_080D2768", kBgPaletteAnimSet2Frame5, 204u, TB_KIND_BYTES },
    { 4, "gUnknown_080D287C", kBgPaletteAnimSet3Frame0, 408u, TB_KIND_BYTES },
    { 4, "gUnknown_080D2A14", kBgPaletteAnimSet3Frame1, 408u, TB_KIND_BYTES },
    { 4, "gUnknown_080D2BAC", kBgPaletteAnimSet3Frame2, 408u, TB_KIND_BYTES },
    { 4, "gUnknown_080D2D68", kBgPaletteAnimSet4Frame0, 544u, TB_KIND_BYTES },
    { 4, "gUnknown_080D2F94", kBgPaletteAnimSet5Frame0, 60u, TB_KIND_BYTES },
    { 4, "gUnknown_080D2FD0", kBgPaletteAnimSet5Frame1, 12u, TB_KIND_BYTES },
    { 4, "gUnknown_080D2FDC", kBgPaletteAnimSet5Frame2, 60u, TB_KIND_BYTES },
    { 4, "gUnknown_080D3018", kBgPaletteAnimSet5Frame3, 8u, TB_KIND_BYTES },
    { 4, "gUnknown_080D3020", kBgPaletteAnimSet5Frame4, 68u, TB_KIND_BYTES },
    { 4, "gUnknown_080D3064", kBgPaletteAnimSet5Frame5, 20u, TB_KIND_BYTES },
    { 4, "gUnknown_080D3078", kBgPaletteAnimSet5Frame6, 28u, TB_KIND_BYTES },
    { 4, "gUnknown_080D3094", kBgPaletteAnimSet5Frame7, 8u, TB_KIND_BYTES },
    { 4, "gUnknown_080D309C", kBgPaletteAnimSet5Frame8, 24u, TB_KIND_BYTES },
    { 4, "gUnknown_080D30B4", kBgPaletteAnimSet5Frame9, 144u, TB_KIND_BYTES },
    { 4, "gUnknown_080D3144", kBgPaletteAnimSet5Frame10, 576u, TB_KIND_BYTES },
    { 4, "gUnknown_080D3384", kBgPaletteAnimSet5Frame11, 576u, TB_KIND_BYTES },
    { 4, "gUnknown_080D35C4", kBgPaletteAnimSet5Frame12, 576u, TB_KIND_BYTES },
    { 4, "gUnknown_080D38A0", kBgPaletteAnimSet6Frame0, 144u, TB_KIND_BYTES },
    { 4, "gUnknown_080D3930", kBgPaletteAnimSet6Frame1, 68u, TB_KIND_BYTES },
    { 4, "gUnknown_080D3974", kBgPaletteAnimSet6Frame2, 68u, TB_KIND_BYTES },
    { 4, "gUnknown_080D39B8", kBgPaletteAnimSet6Frame3, 1056u, TB_KIND_BYTES },
    { 4, "gUnknown_080D3E08", kBgPaletteAnimSet8Frame0, 4508u, TB_KIND_BYTES },
    { 4, "gUnknown_080D4FA4", kBgPaletteAnimSet8Frame1, 340u, TB_KIND_BYTES },
    { 4, "gUnknown_080D5110", kBgPaletteAnimSet11Frame0, 144u, TB_KIND_BYTES },
    { 4, "gUnknown_080D51AC", kBgPaletteAnimSet20Frame0, 144u, TB_KIND_BYTES },
    { 4, "gUnknown_080D5248", kBgPaletteAnimDefCounts, 52u, TB_KIND_BYTES },
    { 5, "gUnknown_080D6114", kMainMenuStoryButtonAnims, 96u, TB_KIND_BYTES },
    { 5, "gUnknown_080D6174", kMainMenuMultiplayerButtonAnims, 96u, TB_KIND_BYTES },
    { 5, "gUnknown_080D61D4", kMainMenuTimeAttackButtonAnims, 96u, TB_KIND_BYTES },
    { 5, "gUnknown_080D6234", kMainMenuOptionsButtonAnims, 96u, TB_KIND_BYTES },
    { 5, "gUnknown_080D6294", kMainMenuStoryFirstOptionAnims, 96u, TB_KIND_BYTES },
    { 5, "gUnknown_080D62F4", kMainMenuStorySecondOptionAnims, 96u, TB_KIND_BYTES },
    { 5, "gUnknown_080D6354", kMainMenuSpecialButtonAnims, 96u, TB_KIND_BYTES },
    { 5, "gUnknown_080D63B4", kMainMenuResultsButton0Anims, 96u, TB_KIND_BYTES },
    { 5, "gUnknown_080D6414", kMainMenuResultsButton1Anims, 96u, TB_KIND_BYTES },
    { 5, "gUnknown_080D6474", kMainMenuResultsTimeAttackButton2Anims, 96u, TB_KIND_BYTES },
    { 5, "gUnknown_080D64D4", kMainMenuResultsBossButton2Anims, 96u, TB_KIND_BYTES },
    { 5, "gUnknown_080D6534", kMainMenuResultsButton3Anims, 96u, TB_KIND_BYTES },
    { 5, "gUnknown_080D6594", kMainMenuMultiplayerFirstOptionAnims, 96u, TB_KIND_BYTES },
    { 5, "gUnknown_080D65F4", kMainMenuMultiplayerSecondOptionAnims, 96u, TB_KIND_BYTES },
    { 5, "gUnknown_080D6654", kMainMenuTimeAttackFirstOptionAnims, 32u, TB_KIND_BYTES },
    { 5, "gUnknown_080D6674", kMainMenuTimeAttackSecondOptionAnims, 32u, TB_KIND_BYTES },
    { 5, "gUnknown_080D6694", kMainMenuChaoPoseAnims, 32u, TB_KIND_BYTES },
    { 5, "sAnimsMenuChao", kMainMenuChaoTileLoads, 16u, TB_KIND_BYTES },
    { 5, "gUnknown_080D66C4", kMainMenuButtonBgTilemaps, 8u, TB_KIND_BYTES },
    { 5, "gUnknown_080D66CC", kMainMenuSecretCodeKeys, 12u, TB_KIND_BYTES },
    { 5, "gUnknown_080D66D8", kMainMenuObjPalette, 128u, TB_KIND_BYTES },
    { 5, "gUnknown_080D6770", kMainMenuChaoAccessoryOffsets, 16u, TB_KIND_BYTES },
    { 5, "gUnknown_080D6780", kMainMenuChaoMessageSprites, 24u, TB_KIND_BYTES },
    { 5, "gUnknown_080D6798", kMainMenuTimeAttackMessageAnims, 48u, TB_KIND_BYTES },
    { 5, "gUnknown_080D67C8", kMainMenuTimeAttackMessageAltAnims, 48u, TB_KIND_BYTES },
    { 5, "gUnknown_080D67F8", kMainMenuMultiplayerMessageAnims, 48u, TB_KIND_BYTES },
    { 5, "gUnknown_080D6828", kMainMenuMultiplayerMessageAltAnims, 48u, TB_KIND_BYTES },
    { 5, "gUnknown_080D6858", kTitleScreenColorLabelTiles, 64u, TB_KIND_BYTES },
    { 5, "gTileInfo_PressStart", kConnectionStatusPressStartTileLoads, 48u, TB_KIND_BYTES },
    { 5, "gUnknown_080D68C8", kTitleScreenFooterTile, 8u, TB_KIND_BYTES },
    { 5, "gUnknown_080D68D0", kTitleScreenTilemapIds, 16u, TB_KIND_BYTES },
    { 5, "gUnknown_080D68E0", kTitleScreenAlphaRamp, 34u, TB_KIND_BYTES },
    { 5, "gUnknown_080D6902", kTitleScreenContrastRgb, 12u, TB_KIND_BYTES },
    { 5, "gUnknown_080D690E", kTitleScreenOffsetRgb, 14u, TB_KIND_BYTES },
    { 5, "gUnknown_080D691C", kTitleScreenGammaRgb, 48u, TB_KIND_BYTES },
    { 5, "gUnknown_080D694C", kTitleScreenShakeOffsetX, 10u, TB_KIND_BYTES },
    { 5, "gUnknown_080D6956", kTitleScreenShakeOffsetY, 10u, TB_KIND_BYTES },
    { 5, "gUnknown_080D6960", kOptionsMenuItemAnims, 384u, TB_KIND_BYTES },
    { 5, "gUnknown_080D6AE0", kOptionsMenuPlayerDataIconAnim, 8u, TB_KIND_BYTES },
    { 5, "gUnknown_080D6AE8", kDifficultySelectButtonTiles, 96u, TB_KIND_BYTES },
    { 5, "gUnknown_080D6B48", kTimeUpSettingButtonTiles, 96u, TB_KIND_BYTES },
    { 5, "gUnknown_080D6BA8", kOptionsMenuLanguageValueAnims, 48u, TB_KIND_BYTES },
    { 5, "gUnknown_080D6BD8", kOptionsMenuTitleAnims, 48u, TB_KIND_BYTES },
    { 5, "gUnknown_080D6C08", kOptionsMenuItemMaxValues, 20u, TB_KIND_BYTES },
    { 5, "gUnknown_080D6E54", kOptionsMenuRowBlendAlpha, 128u, TB_KIND_BYTES },
    { 5, "gUnknown_080D6ED4", kNameEntryHeadlineSlideSpeeds, 12u, TB_KIND_BYTES },
    { 5, "gUnknown_080D6EE0", kLinkLobbyCharacterDisplayIndex, 8u, TB_KIND_BYTES },
    { 5, "gUnknown_080D6EE8", kLinkLobbyPlayerCountSprites, 24u, TB_KIND_BYTES },
    { 5, "gUnknown_080D6F00", kLinkLobbyPeerSlotOrder, 12u, TB_KIND_BYTES },
    { 5, "gUnknown_080D6F0C", kLinkLobbyStageList, 24u, TB_KIND_BYTES },
    { 5, "gStringSelectStage", kLinkLobbySelectStageText, 16u, TB_KIND_ASCII },
    { 5, "gStringZoneNActN", kLinkLobbyZoneActFormat, 16u, TB_KIND_ASCII },
    { 5, "gStringPressABtn", kLinkLobbyPressAPrompt, 12u, TB_KIND_ASCII },
    { 5, "gStringPleaseWait", kLinkLobbyPleaseWaitText, 12u, TB_KIND_ASCII },
    { 5, "gUnknown_080D6F5C", kPlayerDataButtonAnims, 192u, TB_KIND_BYTES },
    { 5, "gUnknown_080D701C", kOptionsMenuCursorAnim, 8u, TB_KIND_BYTES },
    { 5, "gUnknown_080D7024", kOptionsControlsHintTiles, 48u, TB_KIND_BYTES },
    { 5, "gUnknown_080D7054", kPlayerDataTitleAnims, 48u, TB_KIND_BYTES },
    { 5, "gUnknown_080D7084", kDifficultySelectHeadlineTiles, 48u, TB_KIND_BYTES },
    { 5, "gUnknown_080D70B4", kDifficultySelectOutlineTiles, 8u, TB_KIND_BYTES },
    { 5, "gUnknown_080D70BC", kLanguageSelectCaptionAnims, 16u, TB_KIND_BYTES },
    { 5, "gUnknown_080D70CC", kLanguageSelectButtonAnims, 48u, TB_KIND_BYTES },
    { 5, "gUnknown_080D70FC", kLanguageSelectLabelAnims, 56u, TB_KIND_BYTES },
    { 5, "gUnknown_080D7134", kDeleteSaveButtonTiles, 96u, TB_KIND_BYTES },
    { 5, "gUnknown_080D7194", kDeleteSaveHeadlineTiles, 48u, TB_KIND_BYTES },
    { 5, "gUnknown_080D71C4", kDeleteSaveConfirmHeadlineTiles, 48u, TB_KIND_BYTES },
    { 5, "gUnknown_080D71F4", kDeleteSaveOutlineTile, 8u, TB_KIND_BYTES },
    { 5, "gUnknown_080D71FC", kTimeUpSettingHeadlineTiles, 48u, TB_KIND_BYTES },
    { 5, "gUnknown_080D722C", kTimeUpSettingOutlineTiles, 8u, TB_KIND_BYTES },
    { 5, "gUnknown_080D7234", kButtonConfigResetHintTiles, 48u, TB_KIND_BYTES },
    { 5, "gUnknown_080D7264", kButtonConfigActionLabelTiles, 184u, TB_KIND_BYTES },
    { 5, "gUnknown_080D731C", kButtonConfigButtonIconTiles, 24u, TB_KIND_BYTES },
    { 5, "gUnknown_080D7334", kButtonConfigHeadlineTiles, 48u, TB_KIND_BYTES },
    { 5, "gUnknown_080D7364", kButtonConfigHighlightTile, 8u, TB_KIND_BYTES },
    { 5, "gUnknown_080D736C", kButtonConfigCursorTiles, 16u, TB_KIND_BYTES },
    { 5, "gUnknown_080D737C", kButtonConfigPaletteNormal, 32u, TB_KIND_BYTES },
    { 5, "gUnknown_080D739C", kButtonConfigPaletteBlink, 32u, TB_KIND_BYTES },
    { 6, "gUnknown_080D73C0", kButtonConfigButtonMasks, 8u, TB_KIND_BYTES },
    { 6, "gUnknown_080D73C8", kNameEntryNameFrameTile, 8u, TB_KIND_BYTES },
    { 6, "gUnknown_080D73D0", kNameEntryHeadlineTiles, 96u, TB_KIND_BYTES },
    { 6, "gUnknown_080D7430", kNameEntryArrowButtonTile, 8u, TB_KIND_BYTES },
    { 6, "gUnknown_080D7438", kNameEntryOkButtonTile, 8u, TB_KIND_BYTES },
    { 6, "gUnknown_080D7440", kNameEntryButtonSelectorTile, 8u, TB_KIND_BYTES },
    { 6, "gUnknown_080D7448", kNameEntryCursorTile, 8u, TB_KIND_BYTES },
    { 6, "gUnknown_080D7450", kNameEntryNameSlotTile, 8u, TB_KIND_BYTES },
    { 6, "gUnknown_080D7458", kNameEntryCharTile, 8u, TB_KIND_BYTES },
    { 6, "gUnknown_080D7460", kNameEntryAltCharTile, 8u, TB_KIND_BYTES },
    { 6, "gUnknown_080D7468", kNameEntryScrollArrowTile, 8u, TB_KIND_BYTES },
    { 6, "gUnknown_080D7470", kNameEntryBlockedCells, 56u, TB_KIND_BYTES },
    { 6, "gUnknown_080D74A8", kNameEntryCursorBlendAlphas, 16u, TB_KIND_BYTES },
    { 6, "gUnknown_080D74B8", kNameEntryColumnBaseChars, 22u, TB_KIND_BYTES },
    { 6, "gUnknown_080D74CE", kNameEntryWindowEdges, 98u, TB_KIND_BYTES },
    { 6, "sSoundTestSongIds", kSoundTestTrackIds, 248u, TB_KIND_BYTES },
    { 6, "gUnknown_080D7628", kSoundTestControlsHintTiles, 48u, TB_KIND_BYTES },
    { 6, "gUnknown_080D7658", kSoundTestPlayStateTiles, 96u, TB_KIND_BYTES },
    { 6, "gUnknown_080D76B8", kSoundTestFrameTile, 8u, TB_KIND_BYTES },
    { 6, "gUnknown_080D76C0", kSoundTestHeadlineTiles, 48u, TB_KIND_BYTES },
    { 6, "gUnknown_080D76F0", kSoundTestDigitTiles, 80u, TB_KIND_BYTES },
    { 6, "gUnknown_080D7740", kSoundTestSpeakerTile, 8u, TB_KIND_BYTES },
    { 6, "sSongNames", kSoundTestTrackTitles, 4920u, TB_KIND_SONG_NAMES },
    { 6, "gUnknown_080D8A8C", kSoundTestSongNamePalette, 32u, TB_KIND_BYTES },
    { 6, "gUnknown_080D8AAC", kVsCourseSelectLabelAnims, 32u, TB_KIND_BYTES },
    { 6, "gUnknown_080D8ACC", kVsCourseSelectSeparatorAnims, 16u, TB_KIND_BYTES },
    { 6, "sAnimsTimeAttackDigits", kTimeRecordDigitTileLoad, 8u, TB_KIND_BYTES },
    { 6, "gUnknown_080D8AE4", kTimeRecordIndicatorTile, 8u, TB_KIND_BYTES },
    { 6, "gUnknown_080D8AEC", kVsCourseSelectArrowAnim, 8u, TB_KIND_BYTES },
    { 6, "gUnknown_080D8AF4", kTimeRecordCharacterTiles, 80u, TB_KIND_BYTES },
    { 6, "gUnknown_080D8B44", kTimeRecordDigitTile, 8u, TB_KIND_BYTES },
    { 6, "gUnknown_080D8B60", kTimeRecordFramesToCentiseconds, 60u, TB_KIND_BYTES },
    { 6, "gUnknown_080D8B9C", kTimeRecordRowYPositions, 20u, TB_KIND_BYTES },
    { 6, "gUnknown_080D8BB0", kTimeRecordRowSlideThresholds, 40u, TB_KIND_BYTES },
    { 6, "gUnknown_080D8BD8", kTimeRecordRowSlideSpeeds, 10u, TB_KIND_BYTES },
    { 6, "gUnknown_080D8BE2", kTimeRecordPlaceholderDigits, 5u, TB_KIND_BYTES },
    { 6, "gUnknown_080D8BE7", kTimeRecordCharacterWidths, 13u, TB_KIND_BYTES },
    { 6, "gUnknown_080D8BF4", kVsRecordHeadlineTiles, 48u, TB_KIND_BYTES },
    { 6, "gUnknown_080D8C24", kVsRecordColumnHeaderTiles, 48u, TB_KIND_BYTES },
    { 6, "gUnknown_080D8C54", kVsRecordDigitTile, 8u, TB_KIND_BYTES },
    { 6, "gUnknown_080D8C5C", kVsRecordNameCharTile, 8u, TB_KIND_BYTES },
    { 6, "gUnknown_080D8C64", kVsRecordAltNameCharTile, 8u, TB_KIND_BYTES },
    { 6, "gUnknown_080D8C6C", kVsRecordScrollArrowTile, 8u, TB_KIND_BYTES },
    { 6, "gUnknown_080D8C74", kVsRecordWindowEdges, 96u, TB_KIND_BYTES },
    { 6, "gUnknown_080D8CD4", kVsRecordDigitOffsetsX, 8u, TB_KIND_BYTES },
    { 7, "gUnknown_080D902C", kVsPortraitAnimSlot0, 40u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9054", kVsPortraitAltAnimSlot0, 40u, TB_KIND_BYTES },
    { 7, "gUnknown_080D907C", kVsPortraitAnimSlot2, 72u, TB_KIND_BYTES },
    { 7, "gUnknown_080D90C4", kVsPortraitAltAnimSlot2, 56u, TB_KIND_BYTES },
    { 7, "gUnknown_080D90FC", kVsPortraitAnimSlot3, 56u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9134", kVsPortraitAltAnimSlot3, 48u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9164", kVsPortraitAnimSlot1, 72u, TB_KIND_BYTES },
    { 7, "gUnknown_080D91AC", kVsPortraitAltAnimSlot1, 32u, TB_KIND_BYTES },
    { 7, "gUnknown_080D91CC", kVsPortraitAnimSlot4, 80u, TB_KIND_BYTES },
    { 7, "gUnknown_080D921C", kVsPortraitAltAnimSlot4, 48u, TB_KIND_BYTES },
    { 7, "gUnknown_080D924C", kVsPortraitAnimSlot5, 24u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9264", kVsPortraitAltAnimSlot5, 24u, TB_KIND_BYTES },
    { 7, "gUnknown_080D927C", kVsPortraitPairAnimSlot0, 48u, TB_KIND_BYTES },
    { 7, "gUnknown_080D92AC", kVsPortraitPairAnimSlot1, 40u, TB_KIND_BYTES },
    { 7, "gUnknown_080D92D4", kVsPortraitPairAnimSlot2, 56u, TB_KIND_BYTES },
    { 7, "gUnknown_080D930C", kVsPortraitPairAnimSlot3, 24u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9324", kVsPortraitPairAnimSlot4, 24u, TB_KIND_BYTES },
    { 7, "gUnknown_080D933C", kVsPortraitPairAnimSlot5, 40u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9364", kVsPortraitPairAnimSlot6, 48u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9394", kVsPortraitPairAnimSlot7, 24u, TB_KIND_BYTES },
    { 7, "gUnknown_080D93AC", kVsPortraitPairAnimSlot8, 40u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9428", kCharPortraitUnusedTable9428, 10u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9432", kCharPortraitPartCounts, 6u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9438", kCharPortraitAltPartCounts, 6u, TB_KIND_BYTES },
    { 7, "gUnknown_080D943E", kCharPortraitPairCountsA, 3u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9441", kCharPortraitPairCountsB, 3u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9444", kCharPortraitPairCountsC, 4u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9448", kCharPortraitLockedPalette, 32u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9468", kCharPortraitLockedPalSlots, 5u, TB_KIND_BYTES },
    { 7, "gPlayerUnlockedMasks", kCharacterSelectUnlockBits, 5u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9474", kVsMatchupPanelAnimSlot0, 48u, TB_KIND_BYTES },
    { 7, "gUnknown_080D94A4", kVsMatchupPanelAnimSlot1, 64u, TB_KIND_BYTES },
    { 7, "gUnknown_080D94E4", kVsMatchupPanelAnimSlot2, 40u, TB_KIND_BYTES },
    { 7, "gUnknown_080D950C", kVsMatchupPanelAnimSlot3, 48u, TB_KIND_BYTES },
    { 7, "gUnknown_080D953C", kVsMatchupPanelAnimSlot4, 40u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9578", kVsMatchupBgPaletteSlot0, 32u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9598", kVsMatchupBgPaletteSlot2, 32u, TB_KIND_BYTES },
    { 7, "gUnknown_080D95B8", kVsMatchupBgPaletteSlot3, 32u, TB_KIND_BYTES },
    { 7, "gUnknown_080D95D8", kVsMatchupBgPaletteSlot1, 32u, TB_KIND_BYTES },
    { 7, "gUnknown_080D95F8", kVsMatchupBgPaletteSlot4, 32u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9618", kVsMatchupPanelPartCounts, 5u, TB_KIND_BYTES },
    { 7, "gUnknown_080D961D", kVsMatchupPanelSetByCharacter, 7u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9624", kVsStartBannerAnims, 16u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9634", kVsStartBannerBounceY, 12u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9640", kVsSlotMarkerAnims, 40u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9668", kVsResultTitleAnims, 16u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9678", kVsResultBannerAnims, 192u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9738", kVsResultMenuAnims, 192u, TB_KIND_BYTES },
    { 7, "gUnknown_080D97F8", kVsResultMenuObjPalette, 160u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9898", kVsResultMenuObjPaletteExtra, 64u, TB_KIND_BYTES },
    { 7, "gUnknown_080D98D8", kVsCourseSelectHeaderAnims, 24u, TB_KIND_BYTES },
    { 7, "gUnknown_080D98F0", kCreditsUnusedIndexTable98F0, 24u, TB_KIND_BYTES },
    { 7, "gTilemapIdsConnectionStatus", kConnectionStatusTilemapIds, 56u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9940", kCreditsUnusedTable9940, 64u, TB_KIND_BYTES },
    { 7, "sTileInfoOpeningEggman", kOpeningEggmanTileLoads, 40u, TB_KIND_BYTES },
    { 7, "sTileInfoOpeningCharacterNameTags", kOpeningNameTagTileLoads, 40u, TB_KIND_BYTES },
    { 7, "gUnknown_080D99D0", kCreditsCharTileCounts, 12u, TB_KIND_BYTES },
    { 7, "gUnknown_080D99DC", kCreditsRosterAnimsSonic, 64u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9A1C", kCreditsRosterAnimsTails, 64u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9A5C", kCreditsRosterAnimsKnuckles, 64u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9A9C", kCreditsRosterAnimsCream, 64u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9ADC", kCreditsRosterAnimsAmy, 64u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9B1C", kCreditsRosterAnimsCheese, 64u, TB_KIND_BYTES },
    { 7, "gCharacterSelectOrderLUT", kCreditsCharacterSlotOrder, 5u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9B79", kCreditsMarkX, 5u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9B7E", kCreditsTrueEndingStartX, 10u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9B88", kCreditsBlendAlphaRamp, 34u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9BAA", kCreditsRunOffSpeeds, 8u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9BB2", kCreditsRunOffPhaseFrames, 14u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9BC0", kCreditsPlayerAnimSequence, 16u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9BD0", kCreditsPlayerAnimSetSlot0, 88u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9C28", kCreditsPlayerAnimSetSlot1, 104u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9C90", kCreditsPlayerAnimsSonic, 120u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9D08", kCreditsPlayerAnimsTails, 104u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9D70", kCreditsPlayerAnimSetSlot4, 104u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9DD8", kCreditsPlayerAnimSetSlot5, 104u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9E58", kCreditsTimelineDurations, 16u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9E68", kCreditsPlayerTileCounts, 24u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9E80", kCreditsSpawnDelays, 16u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9E90", kCreditsSpawnPositions, 120u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9F08", kCreditsAltarAnims, 80u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9F58", kCreditsAltarStripOrigin, 4u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9F5C", kCreditsAltarRowPattern, 33u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9F7D", kCreditsSpotlightFlashFrames, 6u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9F83", kCreditsSpotlightPulseFrames, 9u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9F8C", kCreditsSparkAnims, 24u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9FA4", kCreditsScrollBgTilemaps, 24u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9FBC", kCreditsScrollBgSectionLengths, 7u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9FC3", kCreditsScrollBgIndices, 7u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9FCA", kCreditsWipeTargets, 6u, TB_KIND_BYTES },
    { 7, "gUnknown_080D9FD0", kCreditsWipeSpeeds, 20u, TB_KIND_BYTES },
    { 7, "sTrueEndingPlayingGemerl", kCreditsEndingGemerlPlayTileLoads, 40u, TB_KIND_BYTES },
    { 7, "sTrueEndingPlayingCream", kCreditsEndingCreamPlayTileLoads, 40u, TB_KIND_BYTES },
    { 7, "gUnknown_080DA034", kCreditsStageWarps, 30u, TB_KIND_BYTES },
    { 7, "gUnknown_080DA054", kCreditsTimelineSteps, 24u, TB_KIND_BYTES },
    { 7, "gUnknown_080DA06C", kCreditsFlyerAnims, 24u, TB_KIND_BYTES },
    { 7, "gUnknown_080DA084", kCreditsRosterPalette, 512u, TB_KIND_BYTES },
    { 7, "gUnknown_080DA284", kCreditsFlyerBodyAnim, 8u, TB_KIND_BYTES },
    { 7, "gUnknown_080DA28C", kCreditsFlyerTargets, 30u, TB_KIND_BYTES },
    { 7, "gUnknown_080DA2AA", kCreditsFlyerDelays, 15u, TB_KIND_BYTES },
    { 7, "gUnknown_080DA2B9", kCreditsFlyerWaveSpeeds, 15u, TB_KIND_BYTES },
    { 7, "gUnknown_080DA2C8", kCreditsBannerAnims, 32u, TB_KIND_BYTES },
    { 7, "gUnknown_080DA2E8", kCreditsTitleAnims, 16u, TB_KIND_BYTES },
    { 7, "gUnknown_080DA2F8", kCreditsLanguageAnims, 48u, TB_KIND_BYTES },
    { 7, "gUnknown_080DA328", kCreditsCaptionAnim, 8u, TB_KIND_BYTES },
    { 7, "gUnknown_080DA330", kCreditsEndTilemaps, 40u, TB_KIND_BYTES },
    { 7, "gUnknown_080DA358", kCreditsChaoAnim, 8u, TB_KIND_BYTES },
    { 7, "gUnknown_080DA360", kCreditsEndPalette, 192u, TB_KIND_BYTES },
    { 7, "gUnknown_080DA420", kCreditsRoleAnim, 8u, TB_KIND_BYTES },
    { 7, "gUnknown_080DB800", kCreditsUnusedTableB800, 4u, TB_KIND_BYTES },
    { 7, "gUnknown_080DB804", kCreditsObjPaletteA, 32u, TB_KIND_BYTES },
    { 7, "gUnknown_080DB824", kCreditsObjPaletteB, 32u, TB_KIND_BYTES },
    { 7, "gUnknown_080DB844", kCreditsRoleAnims, 32u, TB_KIND_BYTES },
    { 7, "gUnknown_080DB864", kCreditsSpriteIndexMap, 4u, TB_KIND_BYTES },
    { 7, "gUnknown_080DB868", kCreditsGlyphAdvances, 200u, TB_KIND_BYTES },
    { 7, "gUnknown_080DB930", kCreditsHBlankAlphaRamp, 32u, TB_KIND_BYTES },
    { 7, "gUnknown_080DB950", kCreditsLetterAnim, 8u, TB_KIND_BYTES },
    { 7, "gUnknown_080DB958", kCreditsLetterPositions, 38u, TB_KIND_BYTES },
    { 7, "gUnknown_080DB97E", kCreditsLetterSpriteOrder, 22u, TB_KIND_BYTES },
    { 7, "gUnknown_080DB994", kNewGameOpeningSpeakerVramTiles, 8u, TB_KIND_BYTES },
    { 7, "gUnknown_080DB99C", kNewGameOpeningPortraitTileSlot0, 24u, TB_KIND_BYTES },
    { 7, "gUnknown_080DB9B4", kNewGameOpeningPortraitTileSlot1, 32u, TB_KIND_BYTES },
    { 7, "gUnknown_080DB9D4", kNewGameOpeningPortraitTileSlot2, 16u, TB_KIND_BYTES },
    { 7, "gUnknown_080DB9E4", kNewGameOpeningPortraitTileSlot3, 8u, TB_KIND_BYTES },
    { 7, "gUnknown_080DB9EC", kNewGameOpeningSpeaker1Tile0, 24u, TB_KIND_BYTES },
    { 7, "gUnknown_080DBA04", kNewGameOpeningSpeaker1Tile1, 32u, TB_KIND_BYTES },
    { 7, "gUnknown_080DBA24", kNewGameOpeningSpeaker3Tile0, 16u, TB_KIND_BYTES },
    { 7, "gUnknown_080DBA34", kNewGameOpeningSpeaker3Tile1, 16u, TB_KIND_BYTES },
    { 7, "gUnknown_080DBA44", kNewGameOpeningSpeaker0Tile0, 16u, TB_KIND_BYTES },
    { 7, "gUnknown_080DBA54", kNewGameOpeningSpeaker0Tile1, 16u, TB_KIND_BYTES },
    { 7, "gUnknown_080DBA64", kNewGameOpeningSpeaker2Tile0, 8u, TB_KIND_BYTES },
    { 7, "gUnknown_080DBA6C", kNewGameOpeningSpeaker2Tile1, 8u, TB_KIND_BYTES },
    { 7, "gUnknown_080DBA74", kNewGameOpeningUnusedAnimTableBA74, 24u, TB_KIND_BYTES },
    { 7, "gUnknown_080DBA8C", kNewGameOpeningSpeakerAccentTile, 8u, TB_KIND_BYTES },
    { 7, "gUnknown_080DBA94", kCreditsLabelAnims, 16u, TB_KIND_BYTES },
    { 7, "gUnknown_080DBAD8", kNewGameOpeningUnusedTableBAD8, 160u, TB_KIND_BYTES },
    { 7, "gUnknown_080DBB78", kVsMatchupBgPaletteSlot9, 32u, TB_KIND_BYTES },
    { 7, "gUnknown_080DBB98", kVsMatchupBgPaletteSlot5, 32u, TB_KIND_BYTES },
    { 7, "gUnknown_080DBBB8", kVsMatchupBgPaletteSlot11, 32u, TB_KIND_BYTES },
    { 7, "gUnknown_080DBBD8", kVsMatchupBgPaletteSlot7, 32u, TB_KIND_BYTES },
    { 7, "gUnknown_080DBBF8", kVsMatchupBgPaletteSlot10, 32u, TB_KIND_BYTES },
    { 7, "gUnknown_080DBC18", kVsMatchupBgPaletteSlot6, 32u, TB_KIND_BYTES },
    { 7, "gUnknown_080DBC38", kVsMatchupBgPaletteSlot12, 32u, TB_KIND_BYTES },
    { 7, "gUnknown_080DBC58", kVsMatchupBgPaletteSlot8, 32u, TB_KIND_BYTES },
    { 7, "gUnknown_080DBC78", kNewGameOpeningDialogLines, 27u, TB_KIND_BYTES },
    { 7, "gUnknown_080DBC93", kNewGameOpeningDialogPoses, 27u, TB_KIND_BYTES },
    { 7, "gUnknown_080DBCAE", kNewGameOpeningPortraitSpriteCounts, 4u, TB_KIND_BYTES },
    { 7, "gUnknown_080DBCB2", kNewGameOpeningSpeakerCountSlot0, 3u, TB_KIND_BYTES },
    { 7, "gUnknown_080DBCB5", kNewGameOpeningSpeakerCountSlot1, 2u, TB_KIND_BYTES },
    { 7, "gUnknown_080DBCB7", kNewGameOpeningSpeakerCountSlot2, 2u, TB_KIND_BYTES },
    { 7, "gUnknown_080DBCB9", kNewGameOpeningSpeakerExtraCounts, 2u, TB_KIND_BYTES },
    { 7, "gUnknown_080DBCBB", kNewGameOpeningSpeakerInitialPoses, 3u, TB_KIND_BYTES },
    { 7, "gUnknown_080DBCBE", kNewGameOpeningReplyLines, 27u, TB_KIND_BYTES },
    { 7, "gUnknown_080DBCD9", kNewGameOpeningReplyPoses, 27u, TB_KIND_BYTES },
    { 7, "gUnknown_080DBCF4", kNewGameOpeningIntroTextIds, 5u, TB_KIND_BYTES },
    { 7, "gUnknown_080DBCF9", kNewGameOpeningEndingTextIds, 3u, TB_KIND_BYTES },
    { 7, "gUnknown_080DBCFC", kNewGameOpeningArrivalATiles, 32u, TB_KIND_BYTES },
    { 7, "gUnknown_080DBD1C", kNewGameOpeningArrivalBTiles, 24u, TB_KIND_BYTES },
    { 7, "gUnknown_080DBD34", kNewGameOpeningArrivalBAccentTile, 8u, TB_KIND_BYTES },
    { 7, "gUnknown_080DBD3C", kNewGameOpeningArrivalCTiles, 24u, TB_KIND_BYTES },
    { 7, "gUnknown_080DBD54", kNewGameOpeningArrivalCAccentTile, 8u, TB_KIND_BYTES },
    { 7, "gUnknown_080DBD5C", kNewGameOpeningArrivalCSpeeds, 8u, TB_KIND_BYTES },
    { 7, "gUnknown_080DBD64", kNewGameOpeningResultTilemaps, 36u, TB_KIND_BYTES },
    { 7, "gUnknown_080DBD88", kNewGameOpeningResultStartY, 8u, TB_KIND_BYTES },
    { 7, "gUnknown_080DBE50", kNewGameOpeningResultCharacterIds, 4u, TB_KIND_BYTES },
};

#define TABLE_SYM_COUNT ((int)ARRAY_COUNT(kTableSyms))

static const char *const kFilePaths[TABLES_STORE_FILE_COUNT] = {
    "tables/bosses_0.lua",
    "tables/bosses.lua",
    "tables/interactables.lua",
    "tables/stage_misc.lua",
    "tables/enemies_and_pal_anims.lua",
    "tables/menus.lua",
    "tables/sound_test_and_ta.lua",
    "tables/ui_and_endings.lua",
    "tables/credits.lua",
    "tables/notifications/font.lua",
    "tables/notifications/jp.lua",
    "tables/notifications/en.lua",
    "tables/notifications/de.lua",
    "tables/notifications/fr.lua",
    "tables/notifications/es.lua",
    "tables/notifications/it.lua",
};

static const TablesFileKind kFileKinds[TABLES_STORE_FILE_COUNT] = {
    TABLES_FILE_BUNDLE, TABLES_FILE_BUNDLE, TABLES_FILE_BUNDLE, TABLES_FILE_BUNDLE,
    TABLES_FILE_BUNDLE, TABLES_FILE_BUNDLE, TABLES_FILE_BUNDLE, TABLES_FILE_BUNDLE,
    TABLES_FILE_CREDITS,
    TABLES_FILE_NOTIF_FONT,
    TABLES_FILE_NOTIF_STRINGS, TABLES_FILE_NOTIF_STRINGS, TABLES_FILE_NOTIF_STRINGS,
    TABLES_FILE_NOTIF_STRINGS, TABLES_FILE_NOTIF_STRINGS, TABLES_FILE_NOTIF_STRINGS,
};

/* ======================== Vanilla & Mod Snapshots ======================== */

static u8 *sVanillaBundleBuf = NULL;
static u32 *sSymVanillaOffsets = NULL;
static u32 sTotalBundleBytes = 0;

static u8 sVanillaCredits[sizeof(kCreditsStaffEntries)];
static StoreNotifChar sVanillaFont[NOTIF_FONT_COUNT];

static u16 *sVanillaNotifBufs[NOTIF_LANG_COUNT][NOTIF_STR_COUNT];
static u16 *sModNotifBufs[NOTIF_LANG_COUNT][NOTIF_STR_COUNT];
static const u16 sEmptyNotif[1] = { 0x0155u };

static char sFileKeys[TABLES_STORE_FILE_COUNT][64];
static char sFileModIds[TABLES_STORE_FILE_COUNT][128];
static u32 sFileTableCounts[TABLES_STORE_FILE_COUNT];
static u32 sFileByteSizes[TABLES_STORE_FILE_COUNT];
static NameIndex sFileIndex;
static bool8 sFileIndexReady = FALSE;
static bool8 sInitialized = FALSE;

/* ======================== Packing Helpers ======================== */

static void PackEntry40(const JsonValue *obj, u8 dst[40], bool32 spaceToZero)
{
    const char *text = Json_GetString(obj, "text", "");
    size_t len = strlen(text);
    u16 unk22 = (u16)Json_GetInt(obj, "unk22", 0);
    s16 unk24 = (s16)Json_GetInt(obj, "unk24", 0);
    const JsonValue *d26 = Json_Get(obj, "data26");

    memset(dst, 0, 40);
    if (len > 32) {
        len = 32;
    }
    dst[0] = (u8)len;
    for (size_t i = 0; i < len; i++) {
        u8 ch = (u8)text[i];
        if (spaceToZero && ch == ' ') {
            ch = '0';
        }
        dst[1 + i] = ch;
    }
    dst[0x22] = (u8)(unk22 & 0xFFu);
    dst[0x23] = (u8)((unk22 >> 8) & 0xFFu);
    dst[0x24] = (u8)((u16)unk24 & 0xFFu);
    dst[0x25] = (u8)(((u16)unk24 >> 8) & 0xFFu);
    if (d26 != NULL && d26->type == JSON_ARRAY) {
        if (d26->count >= 1) dst[0x26] = (u8)((int)d26->items[0]->numVal & 0xFF);
        if (d26->count >= 2) dst[0x27] = (u8)((int)d26->items[1]->numVal & 0xFF);
    }
}

static bool32 ApplyBundleJson(int bidx, const JsonValue *root, bool32 strict, char *err, size_t errSize)
{
    if (root == NULL || root->type != JSON_OBJECT) {
        snprintf(err, errSize, "expected Lua table");
        return FALSE;
    }
    for (int i = 0; i < TABLE_SYM_COUNT; i++) {
        const TableSymDesc *d = &kTableSyms[i];
        if (d->bundle != (u8)bidx) {
            continue;
        }
        const JsonValue *v = Json_Get(root, d->name);
        if (v == NULL) {
            if (strict) {
                snprintf(err, errSize, "missing symbol '%s'", d->name);
                return FALSE;
            }
            continue;
        }
        if (d->kind == TB_KIND_ASCII) {
            if (v->type != JSON_STRING) {
                snprintf(err, errSize, "'%s' must be a string", d->name);
                return FALSE;
            }
            memset(d->ram, 0, d->byteSize);
            size_t len = strlen(v->strVal);
            if (d->byteSize > 0) {
                if (len >= d->byteSize) len = d->byteSize - 1;
                memcpy(d->ram, v->strVal, len);
            }
        } else if (d->kind == TB_KIND_SONG_NAMES) {
            if (v->type != JSON_ARRAY || v->count * 40u != d->byteSize) {
                snprintf(err, errSize, "'%s' must have %u entries", d->name, (unsigned)(d->byteSize / 40u));
                return FALSE;
            }
            for (size_t k = 0; k < v->count; k++) {
                PackEntry40(v->items[k], d->ram + k * 40u, FALSE);
            }
        } else {
            if (v->type != JSON_ARRAY || v->count != d->byteSize) {
                snprintf(err, errSize, "'%s' has %zu bytes, expected %u", d->name, v->type == JSON_ARRAY ? v->count : 0u,
                         (unsigned)d->byteSize);
                return FALSE;
            }
            for (size_t k = 0; k < d->byteSize; k++) {
                d->ram[k] = (u8)((int)v->items[k]->numVal & 0xFF);
            }
        }
    }
    return TRUE;
}

static bool32 ApplyCreditsJson(const JsonValue *root, char *err, size_t errSize)
{
    const JsonValue *entries = (root != NULL) ? Json_Get(root, "entries") : NULL;
    if (entries == NULL || entries->type != JSON_ARRAY || entries->count * 40u != sizeof(kCreditsStaffEntries)) {
        snprintf(err, errSize, "expected %u credit entries", (unsigned)(sizeof(kCreditsStaffEntries) / 40u));
        return FALSE;
    }
    for (size_t i = 0; i < entries->count; i++) {
        PackEntry40(entries->items[i], kCreditsStaffEntries + i * 40u, TRUE);
    }
    return TRUE;
}

static bool32 ApplyNotifFontJson(const JsonValue *root, char *err, size_t errSize)
{
    const JsonValue *glyphs = (root != NULL) ? Json_Get(root, "glyphs") : NULL;
    if (glyphs == NULL || glyphs->type != JSON_ARRAY || glyphs->count != NOTIF_FONT_COUNT) {
        snprintf(err, errSize, "expected %d font glyphs", NOTIF_FONT_COUNT);
        return FALSE;
    }
    for (size_t i = 0; i < NOTIF_FONT_COUNT; i++) {
        const JsonValue *g = glyphs->items[i];
        kNotifGlyphMetrics[i].anim = (u16)Json_GetInt(g, "anim", 0);
        kNotifGlyphMetrics[i].pattern = (u8)Json_GetInt(g, "pattern", 0);
        kNotifGlyphMetrics[i].unk3 = (u8)Json_GetInt(g, "unk3", 0);
        kNotifGlyphMetrics[i].unk4 = (u8)Json_GetInt(g, "unk4", 0);
        kNotifGlyphMetrics[i].pad = 0;
    }
    return TRUE;
}

static bool32 ApplyNotifStringsJson(int lang, const JsonValue *root, u16 *dstBufs[NOTIF_STR_COUNT], char *err, size_t errSize)
{
    const JsonValue *strs = (root != NULL) ? Json_Get(root, "strings") : NULL;
    u16 tmp[512];
    if (strs == NULL || strs->type != JSON_ARRAY) {
        snprintf(err, errSize, "missing 'strings' array");
        return FALSE;
    }
    for (int i = 0; i < NOTIF_STR_COUNT; i++) {
        free(dstBufs[i]);
        dstBufs[i] = NULL;
        sNotificationTexts[lang][i] = sEmptyNotif;
    }
    for (size_t i = 0; i < strs->count && i < NOTIF_STR_COUNT; i++) {
        const JsonValue *v = strs->items[i];
        if (v == NULL || v->type != JSON_STRING || v->strVal[0] == '\0') {
            continue;
        }
        size_t n = NotifText_DecodeUtf8(v->strVal, tmp, ARRAY_COUNT(tmp));
        if (n > 0) {
            u16 *buf = (u16 *)malloc(n * sizeof(u16));
            if (buf == NULL) {
                snprintf(err, errSize, "out of memory");
                return FALSE;
            }
            memcpy(buf, tmp, n * sizeof(u16));
            dstBufs[i] = buf;
            sNotificationTexts[lang][i] = buf;
        }
    }
    return TRUE;
}

/* ======================== File Registry ======================== */

static void StripExtension(const char *path, char *key, size_t keySize)
{
    const char *dot = strrchr(path, '.');
    const char *slash = strrchr(path, '/');
    if (dot != NULL && (slash == NULL || dot > slash)) {
        size_t len = (size_t)(dot - path);
        if (len >= keySize) len = keySize - 1;
        memcpy(key, path, len);
        key[len] = '\0';
    } else {
        snprintf(key, keySize, "%s", path);
    }
}

static const char *FileKeyAt(void *ud, u32 index)
{
    (void)ud;
    return sFileKeys[index];
}

/* ======================== Parallel Init Worker ======================== */

typedef struct {
    bool8 ok[TABLES_STORE_FILE_COUNT];
} LoadCtx;

static void LoadFileWorker(u32 index, void *user)
{
    LoadCtx *ctx = (LoadCtx *)user;
    char full[1400], err[256];
    JsonValue *root;

    err[0] = '\0';
    if (!AssetFiles_Locate(kFilePaths[index], full, sizeof(full))) {
        fprintf(stderr, "[TABLES] %s: missing\n", kFilePaths[index]);
        return;
    }
    root = LuaData_ParseFile(full, err, sizeof(err));
    if (root == NULL) {
        fprintf(stderr, "[TABLES] %s: %s\n", kFilePaths[index], err);
        return;
    }

    bool32 ok = FALSE;
    if (index < 8u) {
        ok = ApplyBundleJson((int)index, root, TRUE, err, sizeof(err));
    } else if (index == 8u) {
        ok = ApplyCreditsJson(root, err, sizeof(err));
    } else if (index == 9u) {
        ok = ApplyNotifFontJson(root, err, sizeof(err));
    } else {
        ok = ApplyNotifStringsJson((int)(index - 10u), root, sVanillaNotifBufs[index - 10u], err, sizeof(err));
    }
    Json_Free(root);
    if (!ok) {
        fprintf(stderr, "[TABLES] %s: %s\n", kFilePaths[index], err);
        return;
    }
    ctx->ok[index] = TRUE;
}

/* ======================== Public Lifecycle API ======================== */

bool32 TablesStore_Init(void)
{
    LoadCtx ctx;
    u32 offset = 0;

    if (sInitialized) {
        return TRUE;
    }

    memset(&ctx, 0, sizeof(ctx));
    memset(sFileTableCounts, 0, sizeof(sFileTableCounts));
    memset(sFileByteSizes, 0, sizeof(sFileByteSizes));

    sSymVanillaOffsets = (u32 *)calloc((size_t)TABLE_SYM_COUNT, sizeof(u32));
    if (sSymVanillaOffsets == NULL) {
        return FALSE;
    }
    for (int i = 0; i < TABLE_SYM_COUNT; i++) {
        sSymVanillaOffsets[i] = offset;
        offset += kTableSyms[i].byteSize;
        sFileTableCounts[kTableSyms[i].bundle]++;
        sFileByteSizes[kTableSyms[i].bundle] += kTableSyms[i].byteSize;
    }
    sTotalBundleBytes = offset;
    sVanillaBundleBuf = (u8 *)calloc(1, sTotalBundleBytes > 0 ? sTotalBundleBytes : 1u);
    if (sVanillaBundleBuf == NULL) {
        TablesStore_Shutdown();
        return FALSE;
    }

    sFileTableCounts[8] = 127u;
    sFileByteSizes[8] = (u32)sizeof(kCreditsStaffEntries);
    sFileTableCounts[9] = NOTIF_FONT_COUNT;
    sFileByteSizes[9] = (u32)sizeof(kNotifGlyphMetrics);
    for (int l = 0; l < NOTIF_LANG_COUNT; l++) {
        sFileTableCounts[10 + l] = NOTIF_STR_COUNT;
        sFileByteSizes[10 + l] = 0;
    }

    Platform_RunParallel(TABLES_STORE_FILE_COUNT, LoadFileWorker, &ctx);

    for (int i = 0; i < TABLES_STORE_FILE_COUNT; i++) {
        if (!ctx.ok[i]) {
            TablesStore_Shutdown();
            return FALSE;
        }
    }

    /* Snapshot vanilla RAM state for fast zero-leak reset */
    for (int i = 0; i < TABLE_SYM_COUNT; i++) {
        memcpy(sVanillaBundleBuf + sSymVanillaOffsets[i], kTableSyms[i].ram, kTableSyms[i].byteSize);
    }
    memcpy(sVanillaCredits, kCreditsStaffEntries, sizeof(kCreditsStaffEntries));
    memcpy(sVanillaFont, kNotifGlyphMetrics, sizeof(kNotifGlyphMetrics));

    NameIndex_Init(&sFileIndex);
    sFileIndexReady = TRUE;
    for (int i = 0; i < TABLES_STORE_FILE_COUNT; i++) {
        StripExtension(kFilePaths[i], sFileKeys[i], sizeof(sFileKeys[i]));
        sFileModIds[i][0] = '\0';
        NameIndex_Put(&sFileIndex, sFileKeys[i], (u32)i, FileKeyAt, NULL);
    }

    sInitialized = TRUE;
    return TRUE;
}

void TablesStore_Reset(void)
{
    if (!sInitialized) {
        return;
    }
    for (int i = 0; i < TABLE_SYM_COUNT; i++) {
        memcpy(kTableSyms[i].ram, sVanillaBundleBuf + sSymVanillaOffsets[i], kTableSyms[i].byteSize);
    }
    memcpy(kCreditsStaffEntries, sVanillaCredits, sizeof(kCreditsStaffEntries));
    memcpy(kNotifGlyphMetrics, sVanillaFont, sizeof(kNotifGlyphMetrics));
    for (int l = 0; l < NOTIF_LANG_COUNT; l++) {
        for (int s = 0; s < NOTIF_STR_COUNT; s++) {
            free(sModNotifBufs[l][s]);
            sModNotifBufs[l][s] = NULL;
            sNotificationTexts[l][s] = (sVanillaNotifBufs[l][s] != NULL) ? sVanillaNotifBufs[l][s] : sEmptyNotif;
        }
    }
    for (int i = 0; i < TABLES_STORE_FILE_COUNT; i++) {
        sFileModIds[i][0] = '\0';
    }
}

static void LogModTablesError(const char *modId, const char *gamePath, const char *modPath, const char *reason)
{
    char msg[400];
    snprintf(msg, sizeof(msg), "%s: %s; the game's file is kept", gamePath, reason);
    fprintf(stderr, "[MOD] %s: %s (in place of %s): %s; the game's file is kept\n", (modId != NULL) ? modId : "?", modPath, gamePath,
            reason);
    ModConsole_Add(MOD_LOG_ERROR, modId, msg);
}

void TablesStore_ApplyMods(void)
{
    if (!sInitialized) {
        return;
    }
    TablesStore_Reset();

    for (int i = 0; i < TABLES_STORE_FILE_COUNT; i++) {
        const char *modId = NULL;
        const char *path = ModAsset_FilePath(sFileKeys[i], &modId);
        char err[256];
        JsonValue *root;
        bool32 ok = FALSE;
        if (path == NULL) {
            continue;
        }
        err[0] = '\0';
        root = LuaData_ParseFile(path, err, sizeof(err));
        if (root == NULL) {
            LogModTablesError(modId, kFilePaths[i], path, err);
            continue;
        }
        if (i < 8) {
            ok = ApplyBundleJson(i, root, FALSE, err, sizeof(err));
        } else if (i == 8) {
            ok = ApplyCreditsJson(root, err, sizeof(err));
        } else if (i == 9) {
            ok = ApplyNotifFontJson(root, err, sizeof(err));
        } else {
            ok = ApplyNotifStringsJson(i - 10, root, sModNotifBufs[i - 10], err, sizeof(err));
        }
        Json_Free(root);
        if (!ok) {
            if (i < 8) {
                for (int s = 0; s < TABLE_SYM_COUNT; s++) {
                    if (kTableSyms[s].bundle == (u8)i) {
                        memcpy(kTableSyms[s].ram, sVanillaBundleBuf + sSymVanillaOffsets[s], kTableSyms[s].byteSize);
                    }
                }
            } else if (i >= 10) {
                int lang = i - 10;
                for (int s = 0; s < NOTIF_STR_COUNT; s++) {
                    free(sModNotifBufs[lang][s]);
                    sModNotifBufs[lang][s] = NULL;
                    sNotificationTexts[lang][s] = (sVanillaNotifBufs[lang][s] != NULL) ? sVanillaNotifBufs[lang][s] : sEmptyNotif;
                }
            }
            LogModTablesError(modId, kFilePaths[i], path, err);
        } else {
            snprintf(sFileModIds[i], sizeof(sFileModIds[i]), "%s", (modId != NULL) ? modId : "");
        }
    }
}

void TablesStore_Shutdown(void)
{
    for (int l = 0; l < NOTIF_LANG_COUNT; l++) {
        for (int s = 0; s < NOTIF_STR_COUNT; s++) {
            free(sModNotifBufs[l][s]);
            sModNotifBufs[l][s] = NULL;
            free(sVanillaNotifBufs[l][s]);
            sVanillaNotifBufs[l][s] = NULL;
            sNotificationTexts[l][s] = sEmptyNotif;
        }
    }
    free(sVanillaBundleBuf);
    sVanillaBundleBuf = NULL;
    free(sSymVanillaOffsets);
    sSymVanillaOffsets = NULL;
    sTotalBundleBytes = 0;

    if (sFileIndexReady) {
        NameIndex_Free(&sFileIndex);
        sFileIndexReady = FALSE;
    }
    sInitialized = FALSE;
}

/* ======================== sa3.assets Inspection API ======================== */

int TablesStore_FileCount(void) { return sInitialized ? TABLES_STORE_FILE_COUNT : 0; }

const char *TablesStore_FilePath(int index)
{
    return (index >= 0 && index < TABLES_STORE_FILE_COUNT) ? kFilePaths[index] : NULL;
}

int TablesStore_Find(const char *path)
{
    char key[64];
    if (!sFileIndexReady || path == NULL || path[0] == '\0' || strlen(path) >= sizeof(key)) {
        return -1;
    }
    StripExtension(path, key, sizeof(key));
    return NameIndex_Get(&sFileIndex, key, FileKeyAt, NULL);
}

bool32 TablesStore_Get(int index, TablesFileInfo *out)
{
    if (index < 0 || index >= TABLES_STORE_FILE_COUNT || out == NULL) {
        return FALSE;
    }
    memset(out, 0, sizeof(*out));
    out->kind = kFileKinds[index];
    out->path = kFilePaths[index];
    out->modId = (sFileModIds[index][0] != '\0') ? sFileModIds[index] : NULL;
    out->tableCount = sFileTableCounts[index];
    out->byteSize = sFileByteSizes[index];
    return TRUE;
}

