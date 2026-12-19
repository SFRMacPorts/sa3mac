#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "global.h"
#include "platform/shared/c_extractor.h"
#include "platform/shared/notif_text_codec.h"
#include "platform/shared/platform_paths.h"

#define TABLES_MANIFEST_VERSION 2
#define TABLES_MANIFEST_FILE    ".tables_manifest"
#define ROM_BASE_ADDR           0x08000000U

#define ROM_SONG_NAMES_OFF   0x0D7748U /* 882504: 123 * 40 bytes */
#define ROM_SONG_NAMES_COUNT 123U
#define ROM_CREDITS_OFF      0x0DA428U /* 893992: 127 * 40 bytes */
#define ROM_CREDITS_COUNT    127U

#define ROM_NOTIF_FONT_OFF   0x6835B8U /* 337 * 8 bytes */
#define ROM_NOTIF_FONT_COUNT 337U
#define ROM_NOTIF_PTRS_OFF   0xE7D278U /* 6 langs * 256 u32 ptrs */

/* 4 ASCII UI strings in tables/menus.lua */
#define ROM_STR_SELECT_STAGE_OFF 0x0D6F24U /* 16 B */
#define ROM_STR_ZONE_N_ACT_N_OFF 0x0D6F34U /* 16 B */
#define ROM_STR_PRESS_A_BTN_OFF  0x0D6F44U /* 12 B */
#define ROM_STR_PLEASE_WAIT_OFF  0x0D6F50U /* 12 B */

typedef struct {
    const char *name;
    u32 off;
    u32 size;
} TableSpan;

static const TableSpan kBosses0[] = {
    { "kGemerlDashSpeeds", 0x0D56DCU, 20U },
    { "kGemerlJumpParams", 0x0D56F0U, 52U },
    { "kGemerlZone2AttackStates", 0x0D5724U, 8U },
    { "kGemerlZone4AttackStates", 0x0D572CU, 16U },
    { "kGemerlZone6AttackStates", 0x0D573CU, 16U },
    { "kGemerlFinalAttackStates", 0x0D574CU, 16U },
    { "kBoss1GroundPlateAnims", 0x0D575CU, 36U },
    { "kBoss2SpriteAnims", 0x0D5780U, 64U },
    { "kBoss2BounceSpeeds", 0x0D57C0U, 5U },
    { "kBoss2ExplosionDelays", 0x0D57C5U, 7U },
};

static const TableSpan kBosses[] = {
    { "kBoss5AttackDelay", 0x0D58CCU, 20U },
    { "kBoss6BallLaunchDelays", 0x0D58E0U, 20U },
    { "kBoss7CockpitAnimChoices", 0x0D58F4U, 16U },
    { "kBoss7AnimsEggman", 0x0D5904U, 40U },
    { "kBoss7AnimsGemerl", 0x0D592CU, 20U },
    { "kBoss7AttackIntervals", 0x0D5940U, 20U },
    { "kBoss7SwingSpeeds", 0x0D5954U, 36U },
    { "kBoss7AttackChances", 0x0D5978U, 32U },
    { "kBoss7ChainImpulses", 0x0D5998U, 84U },
    { "kBoss7TubePositions", 0x0D59ECU, 16U },
    { "kBoss7ExplosionTiles", 0x0D59FCU, 24U },
    { "kBoss7ShardTiles", 0x0D5A14U, 48U },
    { "kBoss7SmokeTiles", 0x0D5A44U, 32U },
    { "kBoss7BurstAngles", 0x0D5A64U, 8U },
    { "kBossParticleKinds", 0x0D5A6CU, 120U },
    { "kEggmanEscapeUnitScale", 0x0D5AE4U, 4U },
    { "kEggmanEscapeExitX", 0x0D5AE8U, 14U },
    { "kBossCommonPartnerRect", 0x0D5AF6U, 10U },
    { "kGemerlExplosionOffsets", 0x0D5B78U, 16U },
    { "kGemerlDropColumnX", 0x0D5B88U, 40U },
    { "kGemerlRiseOffsetX", 0x0D5BB0U, 40U },
    { "kGemerlSweepSpeeds", 0x0D5BD8U, 20U },
    { "kGemerlAccelTable", 0x0D5BECU, 28U },
    { "kBossFinalLeftHandAnimPairs", 0x0D5C08U, 24U },
    { "kBossFinalRightHandAnimPairs", 0x0D5C20U, 24U },
    { "kBossFinalEggmanAnims", 0x0D5C38U, 16U },
    { "kBossFinalDefeatDelays", 0x0D5C48U, 8U },
    { "kBossFinalOrbSpeeds", 0x0D5C50U, 20U },
    { "kBossFinalUnusedThresholdTable5C64", 0x0D5C64U, 12U },
    { "kBossFinalHandPauseFrames", 0x0D5C70U, 8U },
    { "kBossFinalHandPunchOrder", 0x0D5C78U, 8U },
    { "kBossFinalBodyShakeOffsets", 0x0D5C80U, 32U },
    { "kBossFinalAttackOrder", 0x0D5CA0U, 4U },
    { "kBossFinalOrbCollideStart", 0x0D5CA4U, 4U },
    { "kBossFinalEmeraldSpriteParams", 0x0D5CA8U, 44U },
    { "kBossFinalEmeraldLaunchVel", 0x0D5CD4U, 56U },
    { "kBossExtraSparkAnimPairs", 0x0D5D0CU, 12U },
    { "kBossExtraAttackPattern", 0x0D5D18U, 8U },
    { "kBossExtraSpinSteps", 0x0D5D20U, 16U },
    { "kBossExtraBeamAngles", 0x0D5D30U, 32U },
    { "kBossExtraMissileDelays", 0x0D5D50U, 20U },
    { "kBossExtraArmNodeOffsetX", 0x0D5D64U, 128U },
    { "kBossExtraArmNodeOffsetY", 0x0D5DE4U, 128U },
    { "kBossExtraArmRestOffsets", 0x0D5E64U, 32U },
    { "kBossExtraBeamWindowRows", 0x0D5E84U, 320U },
    { "kBossExtraBeamSlopes", 0x0D5FC4U, 336U },
};

static const TableSpan kInteractables[] = {
    { "kRampSurfaceHeights", 0x0CF51CU, 80U },
    { "kRampLaunchSpeeds", 0x0CF56CU, 24U },
    { "kBouncyBarCoilOffsets", 0x0CF584U, 12U },
    { "kBreakableWallSpriteInfo", 0x0CF590U, 72U },
    { "kBreakableWallDamageAnims", 0x0CF5D8U, 96U },
    { "kBreakableWallDebrisSprites", 0x0CF638U, 72U },
    { "kFlatSpringSpriteFlags", 0x0CF680U, 16U },
    { "kOmochaoPickupAnims", 0x0CF690U, 12U },
    { "kButtonPlatformZoneTileLoads", 0x0CF69CU, 44U },
    { "kBonusCapsuleClockDigitTileLoads", 0x0CF6C8U, 168U },
    { "kBonusBannerTiles", 0x0CF770U, 56U },
    { "kBonusCapsuleZoneAnimalTileLoads", 0x0CF7A8U, 168U },
    { "kBonusCapsuleSwitchCoords", 0x0CF850U, 20U },
    { "kBonusCapsuleTargetScores", 0x0CF864U, 7U },
    { "kBonusLifeIconVariants", 0x0CF86BU, 5U },
    { "kBonusCapsuleGoalDigitPositions", 0x0CF870U, 48U },
    { "kBonusCapsuleDebrisTransform", 0x0CF8A0U, 4U },
    { "kBonusCapsuleUnusedTable", 0x0CF8A4U, 24U },
    { "kBonusTimerSecondDigits", 0x0CF8BCU, 122U },
    { "kBonusTimerFrameDigits", 0x0CF936U, 120U },
    { "kBonusGameFrameTotalsByCount", 0x0CF9AEU, 122U },
    { "kBonusTimerMinuteFrames", 0x0CFA28U, 22U },
    { "kBonusCapsuleAnimalVelX", 0x0CFA3EU, 16U },
    { "kBonusCapsuleDirSigns", 0x0CFA4EU, 2U },
    { "kBonusEnemiesLifeIconVariants", 0x0CFA50U, 8U },
    { "kBonusUfoActSlots", 0x0CFBC0U, 8U },
    { "kDeathCrusherSpeedups", 0x0CFBC8U, 12U },
    { "kPlatformPathZone0Path0", 0x0CFBD4U, 36U },
    { "kPlatformPathZone0Path1", 0x0CFBF8U, 18U },
    { "kPlatformPathZone1Path0", 0x0CFC0AU, 36U },
    { "kPlatformPathZone1Path1", 0x0CFC2EU, 18U },
    { "kPlatformPathZone2Path0", 0x0CFC40U, 48U },
    { "kPlatformPathZone2Path1", 0x0CFC70U, 30U },
    { "kPlatformPathZone2Path2", 0x0CFC8EU, 36U },
    { "kPlatformPathZone2Path3", 0x0CFCB2U, 30U },
    { "kPlatformPathZone2Path4", 0x0CFCD0U, 24U },
    { "kPlatformPathZone2Path5", 0x0CFCE8U, 30U },
    { "kPlatformPathZone2Path6", 0x0CFD06U, 60U },
    { "kPlatformPathZone2Path7", 0x0CFD42U, 30U },
    { "kPlatformPathZone2Path8", 0x0CFD60U, 24U },
    { "kPlatformPathZone2Path9", 0x0CFD78U, 66U },
    { "kPlatformPathZone3Path0", 0x0CFDBAU, 36U },
    { "kPlatformPathZone3Path1", 0x0CFDDEU, 18U },
    { "kPlatformPathZone4Path0", 0x0CFDF0U, 36U },
    { "kPlatformPathZone4Path1", 0x0CFE14U, 18U },
    { "kPlatformPathZone5Path0", 0x0CFE26U, 30U },
    { "kPlatformPathZone5Path1", 0x0CFE44U, 18U },
    { "kPlatformPathZone5Path2", 0x0CFE56U, 24U },
    { "kPlatformPathZone5Path3", 0x0CFE6EU, 30U },
    { "kPlatformPathZone5Path4", 0x0CFE8CU, 30U },
    { "kPlatformPathZone5Path5", 0x0CFEAAU, 30U },
    { "kPlatformPathZone5Path6", 0x0CFEC8U, 36U },
    { "kPlatformPathZone5Path7", 0x0CFEECU, 30U },
    { "kPlatformPathZone5Path8", 0x0CFF0AU, 24U },
    { "kPlatformPathZone5Path9", 0x0CFF22U, 36U },
    { "kPlatformPathZone5Path10", 0x0CFF46U, 24U },
    { "kPlatformPathZone5Path11", 0x0CFF5EU, 30U },
    { "kPlatformPathZone5Path12", 0x0CFF7CU, 18U },
    { "kPlatformPathZone5Path13", 0x0CFF8EU, 30U },
    { "kPlatformPathZone5Path14", 0x0CFFACU, 24U },
    { "kPlatformPathZone5Path15", 0x0CFFC4U, 18U },
    { "kPlatformPathZone5Path16", 0x0CFFD6U, 30U },
    { "kPlatformPathZone5Path17", 0x0CFFF4U, 18U },
    { "kPlatformPathZone5Path18", 0x0D0006U, 18U },
    { "kPlatformPathZone5Path19", 0x0D0018U, 18U },
    { "kPlatformPathZone5Path20", 0x0D002AU, 42U },
    { "kPlatformPathZone5Path21", 0x0D0054U, 30U },
    { "kPlatformPathZone5Path22", 0x0D0072U, 24U },
    { "kPlatformPathZone5Path23", 0x0D008AU, 42U },
    { "kPlatformPathZone5Path24", 0x0D00B4U, 24U },
    { "kPlatformPathZone5Path25", 0x0D00CCU, 18U },
    { "kPlatformPathZone5Path26", 0x0D00DEU, 30U },
    { "kPlatformPathZone5Path27", 0x0D00FCU, 18U },
    { "kPlatformPathZone6Path0", 0x0D010EU, 36U },
    { "kPlatformPathZone6Path1", 0x0D0132U, 18U },
    { "kIceSpikeTileOffsets", 0x0D0144U, 6U },
    { "kIceSpikeShardParams", 0x0D014CU, 448U },
    { "kIceSpikeShardSpriteIndices", 0x0D030CU, 28U },
};

static const TableSpan kStageMisc[] = {
    { "kGameMedalTimeThresholds", 0x0D1A40U, 292U },
    { "kStageControllerWaterEntry0", 0x0D1B64U, 12U },
    { "kStageControllerWaterEntry1", 0x0D1B70U, 12U },
    { "kStageControllerWaterEntry2", 0x0D1B7CU, 12U },
    { "kStageControllerWaterEntry3", 0x0D1B88U, 12U },
    { "kStageControllerWaterEntry4", 0x0D1B94U, 12U },
    { "kStageControllerWaterEntry5", 0x0D1BA0U, 12U },
    { "kStageControllerWaterEntry6", 0x0D1BACU, 12U },
    { "kStageControllerWaterEntry7", 0x0D1BB8U, 12U },
    { "kWaterUnderwaterPlayerPalettes", 0x0D1BC4U, 40U },
    { "kWaterUnderwaterSlot2Palettes", 0x0D1BECU, 10U },
    { "kWaterUnderwaterObjPalettes", 0x0D1BF6U, 10U },
};

static const TableSpan kEnemiesPalAnims[] = {
    { "kAkatentoSprites", 0x0D1E20U, 16U },
    { "kAotentoSprites", 0x0D1E30U, 32U },
    { "kAotentoRiseSpeeds", 0x0D1E50U, 3U },
    { "kCondorSprites", 0x0D1E54U, 48U },
    { "kCondorProjectileSprites", 0x0D1E84U, 16U },
    { "kGekoGekoTileLoads", 0x0D1E94U, 24U },
    { "kBuzzerSprites", 0x0D1EACU, 24U },
    { "kBuzzerProjectileSprites", 0x0D1EC4U, 8U },
    { "kApeSprites", 0x0D1ECCU, 24U },
    { "kApeProjectileSprites", 0x0D1EE4U, 16U },
    { "kMinimoleSprites", 0x0D1EF4U, 24U },
    { "kTakkonSprites", 0x0D1F0CU, 16U },
    { "kTakkonProjectileSprites", 0x0D1F1CU, 16U },
    { "kJousunSprites", 0x0D1F2CU, 32U },
    { "kUutsuboSprites", 0x0D1F4CU, 16U },
    { "kGaoGaoSprites", 0x0D1F5CU, 16U },
    { "kJugglingSprites", 0x0D1F6CU, 16U },
    { "kJugglingPinSprites", 0x0D1F7CU, 16U },
    { "kBuBuSprites", 0x0D1F8CU, 32U },
    { "kBuBuRiseSpeeds", 0x0D1FACU, 3U },
    { "kGuardSprites", 0x0D1FB0U, 16U },
    { "kGuardProjSprites", 0x0D1FC0U, 16U },
    { "kYadokkSprites", 0x0D1FD0U, 32U },
    { "kYadokkProjectileSprites", 0x0D1FF0U, 8U },
    { "kYadokkProjectileRiseSpeeds", 0x0D1FF8U, 12U },
    { "kGinpeSprites", 0x0D2004U, 16U },
    { "kGinpeProjectileSprites", 0x0D2014U, 16U },
    { "kYukigasenSprites", 0x0D2024U, 16U },
    { "kYukigasenSnowballSprites", 0x0D2034U, 16U },
    { "kHariisenSprites", 0x0D2044U, 40U },
    { "kHariisenVertNeedleAngles", 0x0D20ACU, 4U },
    { "kHariisenDiagNeedleAngles", 0x0D20B0U, 8U },
    { "kHariisenFlashIntervals", 0x0D20B8U, 12U },
    { "kMuukadenSprites", 0x0D20C4U, 72U },
    { "kMarunSprites", 0x0D210CU, 32U },
    { "kClamSprites", 0x0D212CU, 48U },
    { "kKamakiSprites", 0x0D215CU, 32U },
    { "kKamakiProjOffsetX", 0x0D217CU, 4U },
    { "kGuruGuruSprites", 0x0D2180U, 24U },
    { "kKyacchaaSprites", 0x0D2198U, 32U },
    { "kBgPaletteAnimSet0Frame0", 0x0D21B8U, 68U },
    { "kBgPaletteAnimSet0Frame1", 0x0D21FCU, 68U },
    { "kBgPaletteAnimSet0Frame2", 0x0D2240U, 68U },
    { "kBgPaletteAnimSet0Frame3", 0x0D2284U, 68U },
    { "kBgPaletteAnimSet1Frame0", 0x0D22F8U, 240U },
    { "kBgPaletteAnimSet2Frame0", 0x0D23F4U, 272U },
    { "kBgPaletteAnimSet2Frame1", 0x0D2504U, 272U },
    { "kBgPaletteAnimSet2Frame2", 0x0D2614U, 68U },
    { "kBgPaletteAnimSet2Frame3", 0x0D2658U, 68U },
    { "kBgPaletteAnimSet2Frame4", 0x0D269CU, 204U },
    { "kBgPaletteAnimSet2Frame5", 0x0D2768U, 204U },
    { "kBgPaletteAnimSet3Frame0", 0x0D287CU, 408U },
    { "kBgPaletteAnimSet3Frame1", 0x0D2A14U, 408U },
    { "kBgPaletteAnimSet3Frame2", 0x0D2BACU, 408U },
    { "kBgPaletteAnimSet4Frame0", 0x0D2D68U, 544U },
    { "kBgPaletteAnimSet5Frame0", 0x0D2F94U, 60U },
    { "kBgPaletteAnimSet5Frame1", 0x0D2FD0U, 12U },
    { "kBgPaletteAnimSet5Frame2", 0x0D2FDCU, 60U },
    { "kBgPaletteAnimSet5Frame3", 0x0D3018U, 8U },
    { "kBgPaletteAnimSet5Frame4", 0x0D3020U, 68U },
    { "kBgPaletteAnimSet5Frame5", 0x0D3064U, 20U },
    { "kBgPaletteAnimSet5Frame6", 0x0D3078U, 28U },
    { "kBgPaletteAnimSet5Frame7", 0x0D3094U, 8U },
    { "kBgPaletteAnimSet5Frame8", 0x0D309CU, 24U },
    { "kBgPaletteAnimSet5Frame9", 0x0D30B4U, 144U },
    { "kBgPaletteAnimSet5Frame10", 0x0D3144U, 576U },
    { "kBgPaletteAnimSet5Frame11", 0x0D3384U, 576U },
    { "kBgPaletteAnimSet5Frame12", 0x0D35C4U, 576U },
    { "kBgPaletteAnimSet6Frame0", 0x0D38A0U, 144U },
    { "kBgPaletteAnimSet6Frame1", 0x0D3930U, 68U },
    { "kBgPaletteAnimSet6Frame2", 0x0D3974U, 68U },
    { "kBgPaletteAnimSet6Frame3", 0x0D39B8U, 1056U },
    { "kBgPaletteAnimSet8Frame0", 0x0D3E08U, 4508U },
    { "kBgPaletteAnimSet8Frame1", 0x0D4FA4U, 340U },
    { "kBgPaletteAnimSet11Frame0", 0x0D5110U, 144U },
    { "kBgPaletteAnimSet20Frame0", 0x0D51ACU, 144U },
    { "kBgPaletteAnimDefCounts", 0x0D5248U, 52U },
};

static const TableSpan kMenus[] = {
    { "kMainMenuStoryButtonAnims", 0x0D6114U, 96U },
    { "kMainMenuMultiplayerButtonAnims", 0x0D6174U, 96U },
    { "kMainMenuTimeAttackButtonAnims", 0x0D61D4U, 96U },
    { "kMainMenuOptionsButtonAnims", 0x0D6234U, 96U },
    { "kMainMenuStoryFirstOptionAnims", 0x0D6294U, 96U },
    { "kMainMenuStorySecondOptionAnims", 0x0D62F4U, 96U },
    { "kMainMenuSpecialButtonAnims", 0x0D6354U, 96U },
    { "kMainMenuResultsButton0Anims", 0x0D63B4U, 96U },
    { "kMainMenuResultsButton1Anims", 0x0D6414U, 96U },
    { "kMainMenuResultsTimeAttackButton2Anims", 0x0D6474U, 96U },
    { "kMainMenuResultsBossButton2Anims", 0x0D64D4U, 96U },
    { "kMainMenuResultsButton3Anims", 0x0D6534U, 96U },
    { "kMainMenuMultiplayerFirstOptionAnims", 0x0D6594U, 96U },
    { "kMainMenuMultiplayerSecondOptionAnims", 0x0D65F4U, 96U },
    { "kMainMenuTimeAttackFirstOptionAnims", 0x0D6654U, 32U },
    { "kMainMenuTimeAttackSecondOptionAnims", 0x0D6674U, 32U },
    { "kMainMenuChaoPoseAnims", 0x0D6694U, 32U },
    { "kMainMenuChaoTileLoads", 0x0D66B4U, 16U },
    { "kMainMenuButtonBgTilemaps", 0x0D66C4U, 8U },
    { "kMainMenuSecretCodeKeys", 0x0D66CCU, 12U },
    { "kMainMenuObjPalette", 0x0D66D8U, 128U },
    { "kMainMenuChaoAccessoryOffsets", 0x0D6770U, 16U },
    { "kMainMenuChaoMessageSprites", 0x0D6780U, 24U },
    { "kMainMenuTimeAttackMessageAnims", 0x0D6798U, 48U },
    { "kMainMenuTimeAttackMessageAltAnims", 0x0D67C8U, 48U },
    { "kMainMenuMultiplayerMessageAnims", 0x0D67F8U, 48U },
    { "kMainMenuMultiplayerMessageAltAnims", 0x0D6828U, 48U },
    { "kTitleScreenColorLabelTiles", 0x0D6858U, 64U },
    { "kConnectionStatusPressStartTileLoads", 0x0D6898U, 48U },
    { "kTitleScreenFooterTile", 0x0D68C8U, 8U },
    { "kTitleScreenTilemapIds", 0x0D68D0U, 16U },
    { "kTitleScreenAlphaRamp", 0x0D68E0U, 34U },
    { "kTitleScreenContrastRgb", 0x0D6902U, 12U },
    { "kTitleScreenOffsetRgb", 0x0D690EU, 14U },
    { "kTitleScreenGammaRgb", 0x0D691CU, 48U },
    { "kTitleScreenShakeOffsetX", 0x0D694CU, 10U },
    { "kTitleScreenShakeOffsetY", 0x0D6956U, 10U },
    { "kOptionsMenuItemAnims", 0x0D6960U, 384U },
    { "kOptionsMenuPlayerDataIconAnim", 0x0D6AE0U, 8U },
    { "kDifficultySelectButtonTiles", 0x0D6AE8U, 96U },
    { "kTimeUpSettingButtonTiles", 0x0D6B48U, 96U },
    { "kOptionsMenuLanguageValueAnims", 0x0D6BA8U, 48U },
    { "kOptionsMenuTitleAnims", 0x0D6BD8U, 48U },
    { "kOptionsMenuItemMaxValues", 0x0D6C08U, 20U },
    { "kOptionsMenuRowBlendAlpha", 0x0D6E54U, 128U },
    { "kNameEntryHeadlineSlideSpeeds", 0x0D6ED4U, 12U },
    { "kLinkLobbyCharacterDisplayIndex", 0x0D6EE0U, 8U },
    { "kLinkLobbyPlayerCountSprites", 0x0D6EE8U, 24U },
    { "kLinkLobbyPeerSlotOrder", 0x0D6F00U, 12U },
    { "kLinkLobbyStageList", 0x0D6F0CU, 24U },
    { "kPlayerDataButtonAnims", 0x0D6F5CU, 192U },
    { "kOptionsMenuCursorAnim", 0x0D701CU, 8U },
    { "kOptionsControlsHintTiles", 0x0D7024U, 48U },
    { "kPlayerDataTitleAnims", 0x0D7054U, 48U },
    { "kDifficultySelectHeadlineTiles", 0x0D7084U, 48U },
    { "kDifficultySelectOutlineTiles", 0x0D70B4U, 8U },
    { "kLanguageSelectCaptionAnims", 0x0D70BCU, 16U },
    { "kLanguageSelectButtonAnims", 0x0D70CCU, 48U },
    { "kLanguageSelectLabelAnims", 0x0D70FCU, 56U },
    { "kDeleteSaveButtonTiles", 0x0D7134U, 96U },
    { "kDeleteSaveHeadlineTiles", 0x0D7194U, 48U },
    { "kDeleteSaveConfirmHeadlineTiles", 0x0D71C4U, 48U },
    { "kDeleteSaveOutlineTile", 0x0D71F4U, 8U },
    { "kTimeUpSettingHeadlineTiles", 0x0D71FCU, 48U },
    { "kTimeUpSettingOutlineTiles", 0x0D722CU, 8U },
    { "kButtonConfigResetHintTiles", 0x0D7234U, 48U },
    { "kButtonConfigActionLabelTiles", 0x0D7264U, 184U },
    { "kButtonConfigButtonIconTiles", 0x0D731CU, 24U },
    { "kButtonConfigHeadlineTiles", 0x0D7334U, 48U },
    { "kButtonConfigHighlightTile", 0x0D7364U, 8U },
    { "kButtonConfigCursorTiles", 0x0D736CU, 16U },
    { "kButtonConfigPaletteNormal", 0x0D737CU, 32U },
    { "kButtonConfigPaletteBlink", 0x0D739CU, 32U },
};

static const TableSpan kSoundTestTa[] = {
    { "kButtonConfigButtonMasks", 0x0D73C0U, 8U },
    { "kNameEntryNameFrameTile", 0x0D73C8U, 8U },
    { "kNameEntryHeadlineTiles", 0x0D73D0U, 96U },
    { "kNameEntryArrowButtonTile", 0x0D7430U, 8U },
    { "kNameEntryOkButtonTile", 0x0D7438U, 8U },
    { "kNameEntryButtonSelectorTile", 0x0D7440U, 8U },
    { "kNameEntryCursorTile", 0x0D7448U, 8U },
    { "kNameEntryNameSlotTile", 0x0D7450U, 8U },
    { "kNameEntryCharTile", 0x0D7458U, 8U },
    { "kNameEntryAltCharTile", 0x0D7460U, 8U },
    { "kNameEntryScrollArrowTile", 0x0D7468U, 8U },
    { "kNameEntryBlockedCells", 0x0D7470U, 56U },
    { "kNameEntryCursorBlendAlphas", 0x0D74A8U, 16U },
    { "kNameEntryColumnBaseChars", 0x0D74B8U, 22U },
    { "kNameEntryWindowEdges", 0x0D74CEU, 98U },
    { "kSoundTestTrackIds", 0x0D7530U, 248U },
    { "kSoundTestControlsHintTiles", 0x0D7628U, 48U },
    { "kSoundTestPlayStateTiles", 0x0D7658U, 96U },
    { "kSoundTestFrameTile", 0x0D76B8U, 8U },
    { "kSoundTestHeadlineTiles", 0x0D76C0U, 48U },
    { "kSoundTestDigitTiles", 0x0D76F0U, 80U },
    { "kSoundTestSpeakerTile", 0x0D7740U, 8U },
    { "kSoundTestSongNamePalette", 0x0D8A8CU, 32U },
    { "kVsCourseSelectLabelAnims", 0x0D8AACU, 32U },
    { "kVsCourseSelectSeparatorAnims", 0x0D8ACCU, 16U },
    { "kTimeRecordDigitTileLoad", 0x0D8ADCU, 8U },
    { "kTimeRecordIndicatorTile", 0x0D8AE4U, 8U },
    { "kVsCourseSelectArrowAnim", 0x0D8AECU, 8U },
    { "kTimeRecordCharacterTiles", 0x0D8AF4U, 80U },
    { "kTimeRecordDigitTile", 0x0D8B44U, 8U },
    { "kTimeRecordFramesToCentiseconds", 0x0D8B60U, 60U },
    { "kTimeRecordRowYPositions", 0x0D8B9CU, 20U },
    { "kTimeRecordRowSlideThresholds", 0x0D8BB0U, 40U },
    { "kTimeRecordRowSlideSpeeds", 0x0D8BD8U, 10U },
    { "kTimeRecordPlaceholderDigits", 0x0D8BE2U, 5U },
    { "kTimeRecordCharacterWidths", 0x0D8BE7U, 13U },
    { "kVsRecordHeadlineTiles", 0x0D8BF4U, 48U },
    { "kVsRecordColumnHeaderTiles", 0x0D8C24U, 48U },
    { "kVsRecordDigitTile", 0x0D8C54U, 8U },
    { "kVsRecordNameCharTile", 0x0D8C5CU, 8U },
    { "kVsRecordAltNameCharTile", 0x0D8C64U, 8U },
    { "kVsRecordScrollArrowTile", 0x0D8C6CU, 8U },
    { "kVsRecordWindowEdges", 0x0D8C74U, 96U },
    { "kVsRecordDigitOffsetsX", 0x0D8CD4U, 8U },
};

static const TableSpan kUiEndings[] = {
    { "kVsPortraitAnimSlot0", 0x0D902CU, 40U },
    { "kVsPortraitAltAnimSlot0", 0x0D9054U, 40U },
    { "kVsPortraitAnimSlot2", 0x0D907CU, 72U },
    { "kVsPortraitAltAnimSlot2", 0x0D90C4U, 56U },
    { "kVsPortraitAnimSlot3", 0x0D90FCU, 56U },
    { "kVsPortraitAltAnimSlot3", 0x0D9134U, 48U },
    { "kVsPortraitAnimSlot1", 0x0D9164U, 72U },
    { "kVsPortraitAltAnimSlot1", 0x0D91ACU, 32U },
    { "kVsPortraitAnimSlot4", 0x0D91CCU, 80U },
    { "kVsPortraitAltAnimSlot4", 0x0D921CU, 48U },
    { "kVsPortraitAnimSlot5", 0x0D924CU, 24U },
    { "kVsPortraitAltAnimSlot5", 0x0D9264U, 24U },
    { "kVsPortraitPairAnimSlot0", 0x0D927CU, 48U },
    { "kVsPortraitPairAnimSlot1", 0x0D92ACU, 40U },
    { "kVsPortraitPairAnimSlot2", 0x0D92D4U, 56U },
    { "kVsPortraitPairAnimSlot3", 0x0D930CU, 24U },
    { "kVsPortraitPairAnimSlot4", 0x0D9324U, 24U },
    { "kVsPortraitPairAnimSlot5", 0x0D933CU, 40U },
    { "kVsPortraitPairAnimSlot6", 0x0D9364U, 48U },
    { "kVsPortraitPairAnimSlot7", 0x0D9394U, 24U },
    { "kVsPortraitPairAnimSlot8", 0x0D93ACU, 40U },
    { "kCharPortraitUnusedTable9428", 0x0D9428U, 10U },
    { "kCharPortraitPartCounts", 0x0D9432U, 6U },
    { "kCharPortraitAltPartCounts", 0x0D9438U, 6U },
    { "kCharPortraitPairCountsA", 0x0D943EU, 3U },
    { "kCharPortraitPairCountsB", 0x0D9441U, 3U },
    { "kCharPortraitPairCountsC", 0x0D9444U, 4U },
    { "kCharPortraitLockedPalette", 0x0D9448U, 32U },
    { "kCharPortraitLockedPalSlots", 0x0D9468U, 5U },
    { "kCharacterSelectUnlockBits", 0x0D946DU, 5U },
    { "kVsMatchupPanelAnimSlot0", 0x0D9474U, 48U },
    { "kVsMatchupPanelAnimSlot1", 0x0D94A4U, 64U },
    { "kVsMatchupPanelAnimSlot2", 0x0D94E4U, 40U },
    { "kVsMatchupPanelAnimSlot3", 0x0D950CU, 48U },
    { "kVsMatchupPanelAnimSlot4", 0x0D953CU, 40U },
    { "kVsMatchupBgPaletteSlot0", 0x0D9578U, 32U },
    { "kVsMatchupBgPaletteSlot2", 0x0D9598U, 32U },
    { "kVsMatchupBgPaletteSlot3", 0x0D95B8U, 32U },
    { "kVsMatchupBgPaletteSlot1", 0x0D95D8U, 32U },
    { "kVsMatchupBgPaletteSlot4", 0x0D95F8U, 32U },
    { "kVsMatchupPanelPartCounts", 0x0D9618U, 5U },
    { "kVsMatchupPanelSetByCharacter", 0x0D961DU, 7U },
    { "kVsStartBannerAnims", 0x0D9624U, 16U },
    { "kVsStartBannerBounceY", 0x0D9634U, 12U },
    { "kVsSlotMarkerAnims", 0x0D9640U, 40U },
    { "kVsResultTitleAnims", 0x0D9668U, 16U },
    { "kVsResultBannerAnims", 0x0D9678U, 192U },
    { "kVsResultMenuAnims", 0x0D9738U, 192U },
    { "kVsResultMenuObjPalette", 0x0D97F8U, 160U },
    { "kVsResultMenuObjPaletteExtra", 0x0D9898U, 64U },
    { "kVsCourseSelectHeaderAnims", 0x0D98D8U, 24U },
    { "kCreditsUnusedIndexTable98F0", 0x0D98F0U, 24U },
    { "kConnectionStatusTilemapIds", 0x0D9908U, 56U },
    { "kCreditsUnusedTable9940", 0x0D9940U, 64U },
    { "kOpeningEggmanTileLoads", 0x0D9980U, 40U },
    { "kOpeningNameTagTileLoads", 0x0D99A8U, 40U },
    { "kCreditsCharTileCounts", 0x0D99D0U, 12U },
    { "kCreditsRosterAnimsSonic", 0x0D99DCU, 64U },
    { "kCreditsRosterAnimsTails", 0x0D9A1CU, 64U },
    { "kCreditsRosterAnimsKnuckles", 0x0D9A5CU, 64U },
    { "kCreditsRosterAnimsCream", 0x0D9A9CU, 64U },
    { "kCreditsRosterAnimsAmy", 0x0D9ADCU, 64U },
    { "kCreditsRosterAnimsCheese", 0x0D9B1CU, 64U },
    { "kCreditsCharacterSlotOrder", 0x0D9B74U, 5U },
    { "kCreditsMarkX", 0x0D9B79U, 5U },
    { "kCreditsTrueEndingStartX", 0x0D9B7EU, 10U },
    { "kCreditsBlendAlphaRamp", 0x0D9B88U, 34U },
    { "kCreditsRunOffSpeeds", 0x0D9BAAU, 8U },
    { "kCreditsRunOffPhaseFrames", 0x0D9BB2U, 14U },
    { "kCreditsPlayerAnimSequence", 0x0D9BC0U, 16U },
    { "kCreditsPlayerAnimSetSlot0", 0x0D9BD0U, 88U },
    { "kCreditsPlayerAnimSetSlot1", 0x0D9C28U, 104U },
    { "kCreditsPlayerAnimsSonic", 0x0D9C90U, 120U },
    { "kCreditsPlayerAnimsTails", 0x0D9D08U, 104U },
    { "kCreditsPlayerAnimSetSlot4", 0x0D9D70U, 104U },
    { "kCreditsPlayerAnimSetSlot5", 0x0D9DD8U, 104U },
    { "kCreditsTimelineDurations", 0x0D9E58U, 16U },
    { "kCreditsPlayerTileCounts", 0x0D9E68U, 24U },
    { "kCreditsSpawnDelays", 0x0D9E80U, 16U },
    { "kCreditsSpawnPositions", 0x0D9E90U, 120U },
    { "kCreditsAltarAnims", 0x0D9F08U, 80U },
    { "kCreditsAltarStripOrigin", 0x0D9F58U, 4U },
    { "kCreditsAltarRowPattern", 0x0D9F5CU, 33U },
    { "kCreditsSpotlightFlashFrames", 0x0D9F7DU, 6U },
    { "kCreditsSpotlightPulseFrames", 0x0D9F83U, 9U },
    { "kCreditsSparkAnims", 0x0D9F8CU, 24U },
    { "kCreditsScrollBgTilemaps", 0x0D9FA4U, 24U },
    { "kCreditsScrollBgSectionLengths", 0x0D9FBCU, 7U },
    { "kCreditsScrollBgIndices", 0x0D9FC3U, 7U },
    { "kCreditsWipeTargets", 0x0D9FCAU, 6U },
    { "kCreditsWipeSpeeds", 0x0D9FD0U, 20U },
    { "kCreditsEndingGemerlPlayTileLoads", 0x0D9FE4U, 40U },
    { "kCreditsEndingCreamPlayTileLoads", 0x0DA00CU, 40U },
    { "kCreditsStageWarps", 0x0DA034U, 30U },
    { "kCreditsTimelineSteps", 0x0DA054U, 24U },
    { "kCreditsFlyerAnims", 0x0DA06CU, 24U },
    { "kCreditsRosterPalette", 0x0DA084U, 512U },
    { "kCreditsFlyerBodyAnim", 0x0DA284U, 8U },
    { "kCreditsFlyerTargets", 0x0DA28CU, 30U },
    { "kCreditsFlyerDelays", 0x0DA2AAU, 15U },
    { "kCreditsFlyerWaveSpeeds", 0x0DA2B9U, 15U },
    { "kCreditsBannerAnims", 0x0DA2C8U, 32U },
    { "kCreditsTitleAnims", 0x0DA2E8U, 16U },
    { "kCreditsLanguageAnims", 0x0DA2F8U, 48U },
    { "kCreditsCaptionAnim", 0x0DA328U, 8U },
    { "kCreditsEndTilemaps", 0x0DA330U, 40U },
    { "kCreditsChaoAnim", 0x0DA358U, 8U },
    { "kCreditsEndPalette", 0x0DA360U, 192U },
    { "kCreditsRoleAnim", 0x0DA420U, 8U },
    { "kCreditsUnusedTableB800", 0x0DB800U, 4U },
    { "kCreditsObjPaletteA", 0x0DB804U, 32U },
    { "kCreditsObjPaletteB", 0x0DB824U, 32U },
    { "kCreditsRoleAnims", 0x0DB844U, 32U },
    { "kCreditsSpriteIndexMap", 0x0DB864U, 4U },
    { "kCreditsGlyphAdvances", 0x0DB868U, 200U },
    { "kCreditsHBlankAlphaRamp", 0x0DB930U, 32U },
    { "kCreditsLetterAnim", 0x0DB950U, 8U },
    { "kCreditsLetterPositions", 0x0DB958U, 38U },
    { "kCreditsLetterSpriteOrder", 0x0DB97EU, 22U },
    { "kNewGameOpeningSpeakerVramTiles", 0x0DB994U, 8U },
    { "kNewGameOpeningPortraitTileSlot0", 0x0DB99CU, 24U },
    { "kNewGameOpeningPortraitTileSlot1", 0x0DB9B4U, 32U },
    { "kNewGameOpeningPortraitTileSlot2", 0x0DB9D4U, 16U },
    { "kNewGameOpeningPortraitTileSlot3", 0x0DB9E4U, 8U },
    { "kNewGameOpeningSpeaker1Tile0", 0x0DB9ECU, 24U },
    { "kNewGameOpeningSpeaker1Tile1", 0x0DBA04U, 32U },
    { "kNewGameOpeningSpeaker3Tile0", 0x0DBA24U, 16U },
    { "kNewGameOpeningSpeaker3Tile1", 0x0DBA34U, 16U },
    { "kNewGameOpeningSpeaker0Tile0", 0x0DBA44U, 16U },
    { "kNewGameOpeningSpeaker0Tile1", 0x0DBA54U, 16U },
    { "kNewGameOpeningSpeaker2Tile0", 0x0DBA64U, 8U },
    { "kNewGameOpeningSpeaker2Tile1", 0x0DBA6CU, 8U },
    { "kNewGameOpeningUnusedAnimTableBA74", 0x0DBA74U, 24U },
    { "kNewGameOpeningSpeakerAccentTile", 0x0DBA8CU, 8U },
    { "kCreditsLabelAnims", 0x0DBA94U, 16U },
    { "kNewGameOpeningUnusedTableBAD8", 0x0DBAD8U, 160U },
    { "kVsMatchupBgPaletteSlot9", 0x0DBB78U, 32U },
    { "kVsMatchupBgPaletteSlot5", 0x0DBB98U, 32U },
    { "kVsMatchupBgPaletteSlot11", 0x0DBBB8U, 32U },
    { "kVsMatchupBgPaletteSlot7", 0x0DBBD8U, 32U },
    { "kVsMatchupBgPaletteSlot10", 0x0DBBF8U, 32U },
    { "kVsMatchupBgPaletteSlot6", 0x0DBC18U, 32U },
    { "kVsMatchupBgPaletteSlot12", 0x0DBC38U, 32U },
    { "kVsMatchupBgPaletteSlot8", 0x0DBC58U, 32U },
    { "kNewGameOpeningDialogLines", 0x0DBC78U, 27U },
    { "kNewGameOpeningDialogPoses", 0x0DBC93U, 27U },
    { "kNewGameOpeningPortraitSpriteCounts", 0x0DBCAEU, 4U },
    { "kNewGameOpeningSpeakerCountSlot0", 0x0DBCB2U, 3U },
    { "kNewGameOpeningSpeakerCountSlot1", 0x0DBCB5U, 2U },
    { "kNewGameOpeningSpeakerCountSlot2", 0x0DBCB7U, 2U },
    { "kNewGameOpeningSpeakerExtraCounts", 0x0DBCB9U, 2U },
    { "kNewGameOpeningSpeakerInitialPoses", 0x0DBCBBU, 3U },
    { "kNewGameOpeningReplyLines", 0x0DBCBEU, 27U },
    { "kNewGameOpeningReplyPoses", 0x0DBCD9U, 27U },
    { "kNewGameOpeningIntroTextIds", 0x0DBCF4U, 5U },
    { "kNewGameOpeningEndingTextIds", 0x0DBCF9U, 3U },
    { "kNewGameOpeningArrivalATiles", 0x0DBCFCU, 32U },
    { "kNewGameOpeningArrivalBTiles", 0x0DBD1CU, 24U },
    { "kNewGameOpeningArrivalBAccentTile", 0x0DBD34U, 8U },
    { "kNewGameOpeningArrivalCTiles", 0x0DBD3CU, 24U },
    { "kNewGameOpeningArrivalCAccentTile", 0x0DBD54U, 8U },
    { "kNewGameOpeningArrivalCSpeeds", 0x0DBD5CU, 8U },
    { "kNewGameOpeningResultTilemaps", 0x0DBD64U, 36U },
    { "kNewGameOpeningResultStartY", 0x0DBD88U, 8U },
    { "kNewGameOpeningResultCharacterIds", 0x0DBE50U, 4U },
};

static const char *const kNotifLangNames[6] = { "jp", "en", "de", "fr", "es", "it" };

/* 16 parallel jobs:
 *   0..7   : the 8 bundle files (+ 6 .pal files)
 *   8      : tables/credits.lua
 *   9      : tables/notifications/font.lua
 *   10..15 : tables/notifications/{jp,en,de,fr,es,it}.lua
 */
#define TABLES_TOTAL_JOBS 16U

/* ---------- Endian-explicit ROM readers & formatters ---------- */

static u16 ReadLe16(const u8 *p)
{
    return (u16)((u16)p[0] | ((u16)p[1] << 8));
}

static s16 ReadLeS16(const u8 *p)
{
    return (s16)ReadLe16(p);
}

static u32 ReadLe32(const u8 *p)
{
    return (u32)p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16) | ((u32)p[3] << 24);
}

static void WriteLuaEscapedString(FILE *fp, const char *s, size_t len)
{
    fputc('"', fp);
    for (size_t i = 0; i < len; i++) {
        unsigned char c = (unsigned char)s[i];
        if (c == '\\') {
            fputs("\\\\", fp);
        } else if (c == '"') {
            fputs("\\\"", fp);
        } else if (c == '\n') {
            fputs("\\n", fp);
        } else if (c == '\f') {
            fputs("\\f", fp);
        } else if (c == '\r') {
            fputs("\\r", fp);
        } else if (c >= 0x20U && c < 0x7FU) {
            fputc((int)c, fp);
        } else {
            fprintf(fp, "\\x%02X", (unsigned)c);
        }
    }
    fputc('"', fp);
}

static bool32 WriteTableSpans(FILE *fp, const u8 *rom, size_t romSize, const TableSpan *spans, size_t count)
{
    for (size_t i = 0; i < count; i++) {
        const TableSpan *sp = &spans[i];
        if ((size_t)sp->off + sp->size > romSize) {
            return FALSE;
        }
        fprintf(fp, "    %s = { ", sp->name);
        for (u32 b = 0; b < sp->size; b++) {
            if (b != 0U) {
                fputc(',', fp);
            }
            fprintf(fp, "%u", (unsigned)rom[sp->off + b]);
        }
        fputs(" },\n", fp);
    }
    return TRUE;
}

static bool32 WriteTextEntry40Array(FILE *fp, const char *fieldName, const u8 *rom, size_t romSize, u32 off, u32 count,
                                    bool32 zeroToSpace)
{
    if ((size_t)off + (size_t)count * 40U > romSize) {
        return FALSE;
    }
    fprintf(fp, "    %s = {\n", fieldName);
    for (u32 i = 0; i < count; i++) {
        const u8 *e = rom + off + (size_t)i * 40U;
        u8 len = e[0];
        char txt[33];
        if (len > 32U) {
            len = 32U;
        }
        for (u8 j = 0; j < len; j++) {
            char c = (char)e[1U + j];
            txt[j] = (zeroToSpace && c == '0') ? ' ' : c;
        }
        txt[len] = '\0';

        fputs("        { text = ", fp);
        WriteLuaEscapedString(fp, txt, len);
        fprintf(fp, ", start_x = %u, start_y = %d, style_data = { %u, %u } },\n", (unsigned)ReadLe16(e + 34U),
                (int)ReadLeS16(e + 36U), (unsigned)e[38], (unsigned)e[39]);
    }
    fputs("    },\n", fp);
    return TRUE;
}

/* ---------- Individual Jobs ---------- */

static bool32 ExtractBundleFile(const u8 *rom, size_t romSize, const char *vanillaDir, const char *relPath,
                               const TableSpan *spans, size_t count)
{
    char path[1600];
    FILE *fp;
    bool32 ok;

    snprintf(path, sizeof(path), "%s/%s", vanillaDir, relPath);
    fp = fopen(path, "wb");
    if (fp == NULL) {
        return FALSE;
    }
    fputs("return {\n", fp);
    ok = WriteTableSpans(fp, rom, romSize, spans, count);
    fputs("}\n", fp);
    if (fclose(fp) != 0) {
        ok = FALSE;
    }
    return ok;
}

static bool32 ExtractMenusBundle(const u8 *rom, size_t romSize, const char *vanillaDir)
{
    static const struct {
        const char *name;
        u32 off;
        u32 maxLen;
    } kMenuStrings[4] = {
        { "kLinkLobbySelectStageText", ROM_STR_SELECT_STAGE_OFF, 16U },
        { "kLinkLobbyZoneActFormat", ROM_STR_ZONE_N_ACT_N_OFF, 16U },
        { "kLinkLobbyPressAPrompt", ROM_STR_PRESS_A_BTN_OFF, 12U },
        { "kLinkLobbyPleaseWaitText", ROM_STR_PLEASE_WAIT_OFF, 12U },
    };
    char path[1600];
    FILE *fp;
    bool32 ok;

    snprintf(path, sizeof(path), "%s/tables/menus.lua", vanillaDir);
    fp = fopen(path, "wb");
    if (fp == NULL) {
        return FALSE;
    }
    fputs("return {\n", fp);
    ok = WriteTableSpans(fp, rom, romSize, kMenus, ARRAY_COUNT(kMenus));
    if (ok) {
        for (size_t i = 0; i < 4U; i++) {
            const char *s = (const char *)(rom + kMenuStrings[i].off);
            size_t len = 0;
            while (len < kMenuStrings[i].maxLen && s[len] != '\0') {
                len++;
            }
            fprintf(fp, "    %s = ", kMenuStrings[i].name);
            WriteLuaEscapedString(fp, s, len);
            fputs(",\n", fp);
        }
    }
    fputs("}\n", fp);
    if (fclose(fp) != 0) {
        ok = FALSE;
    }
    return ok;
}

static bool32 ExtractSoundTestTaBundle(const u8 *rom, size_t romSize, const char *vanillaDir)
{
    char path[1600];
    FILE *fp;
    bool32 ok;

    snprintf(path, sizeof(path), "%s/tables/sound_test_and_ta.lua", vanillaDir);
    fp = fopen(path, "wb");
    if (fp == NULL) {
        return FALSE;
    }
    fputs("return {\n", fp);
    ok = WriteTableSpans(fp, rom, romSize, kSoundTestTa, ARRAY_COUNT(kSoundTestTa));
    if (ok) {
        ok = WriteTextEntry40Array(fp, "kSoundTestTrackTitles", rom, romSize, ROM_SONG_NAMES_OFF, ROM_SONG_NAMES_COUNT, FALSE);
    }
    fputs("}\n", fp);
    if (fclose(fp) != 0) {
        ok = FALSE;
    }
    return ok;
}

static bool32 ExtractCreditsFile(const u8 *rom, size_t romSize, const char *vanillaDir)
{
    char path[1600];
    FILE *fp;
    bool32 ok;

    snprintf(path, sizeof(path), "%s/tables/credits.lua", vanillaDir);
    fp = fopen(path, "wb");
    if (fp == NULL) {
        return FALSE;
    }
    fputs("return {\n", fp);
    ok = WriteTextEntry40Array(fp, "entries", rom, romSize, ROM_CREDITS_OFF, ROM_CREDITS_COUNT, TRUE);
    fputs("}\n", fp);
    if (fclose(fp) != 0) {
        ok = FALSE;
    }
    return ok;
}

static bool32 ExtractNotifFont(const u8 *rom, size_t romSize, const char *vanillaDir)
{
    char path[1600];
    FILE *fp;

    if ((size_t)ROM_NOTIF_FONT_OFF + (size_t)ROM_NOTIF_FONT_COUNT * 8U > romSize) {
        return FALSE;
    }
    snprintf(path, sizeof(path), "%s/tables/notifications/font.lua", vanillaDir);
    fp = fopen(path, "wb");
    if (fp == NULL) {
        return FALSE;
    }
    fputs("return {\n    glyphs = {\n", fp);
    for (u32 i = 0; i < ROM_NOTIF_FONT_COUNT; i++) {
        const u8 *e = rom + ROM_NOTIF_FONT_OFF + (size_t)i * 8U;
        fprintf(fp, "        { anim = %u, pattern = %u, advance_before = %u, advance_after = %u },\n", (unsigned)ReadLe16(e + 0U),
                (unsigned)e[2], (unsigned)e[3], (unsigned)e[4]);
    }
    fputs("    },\n}\n", fp);
    return (fclose(fp) == 0) ? TRUE : FALSE;
}

static bool32 ExtractNotifLang(const u8 *rom, size_t romSize, const char *vanillaDir, u32 lang)
{
    char path[1600];
    u16 glyphs[1024];
    char utf8[4096];
    FILE *fp;
    u32 tblOff = ROM_NOTIF_PTRS_OFF + lang * 0x400U;

    if ((size_t)tblOff + 0x400U > romSize) {
        return FALSE;
    }
    snprintf(path, sizeof(path), "%s/tables/notifications/%s.lua", vanillaDir, kNotifLangNames[lang]);
    fp = fopen(path, "wb");
    if (fp == NULL) {
        return FALSE;
    }
    fputs("return {\n    strings = {\n", fp);
    for (u32 i = 0; i < 256U; i++) {
        u32 ptr = ReadLe32(rom + tblOff + i * 4U);
        u32 strOff;
        size_t gLen = 0;

        if (ptr < ROM_BASE_ADDR) {
            fclose(fp);
            return FALSE;
        }
        strOff = ptr - ROM_BASE_ADDR;
        while (gLen < ARRAY_COUNT(glyphs) - 1U) {
            u16 w;
            if ((size_t)strOff + gLen * 2U + 2U > romSize) {
                fclose(fp);
                return FALSE;
            }
            w = ReadLe16(rom + strOff + gLen * 2U);
            glyphs[gLen++] = w;
            if (w == NOTIF_CTRL_END) {
                break;
            }
        }
        if (gLen == 0 || glyphs[gLen - 1U] != NOTIF_CTRL_END) {
            fclose(fp);
            return FALSE;
        }
        if (!NotifText_EncodeUtf8(glyphs, utf8, sizeof(utf8))) {
            fclose(fp);
            return FALSE;
        }
        fputs("        ", fp);
        WriteLuaEscapedString(fp, utf8, strlen(utf8));
        fputs(",\n", fp);
    }
    fputs("    },\n}\n", fp);
    return (fclose(fp) == 0) ? TRUE : FALSE;
}

/* ---------- Manifest & Parallel Entry Point ---------- */

static bool32 WriteTablesManifest(const char *vanillaDir)
{
    char path[1600];
    FILE *fp;

    snprintf(path, sizeof(path), "%s/%s", vanillaDir, TABLES_MANIFEST_FILE);
    fp = fopen(path, "wb");
    if (fp == NULL) {
        return FALSE;
    }
    fprintf(fp, "version=%d\nrom_title=SONIC ADVANC\nrom_code=B3SP\n", TABLES_MANIFEST_VERSION);
    return (fclose(fp) == 0) ? TRUE : FALSE;
}

bool32 CExtractor_NeedsTablesExtract(void)
{
    char vanillaDir[1024];
    char path[1280];
    FILE *fp;
    char line[256];
    int version = -1;
    bool32 hasRomCode = FALSE;

    Platform_GetVanillaDir(vanillaDir, sizeof(vanillaDir));
    snprintf(path, sizeof(path), "%s/%s", vanillaDir, TABLES_MANIFEST_FILE);
    if (!Platform_FileExists(path)) {
        return TRUE;
    }
    snprintf(path, sizeof(path), "%s/tables/credits.lua", vanillaDir);
    if (!Platform_FileExists(path)) {
        return TRUE;
    }
    snprintf(path, sizeof(path), "%s/tables/notifications/en.lua", vanillaDir);
    if (!Platform_FileExists(path)) {
        return TRUE;
    }

    snprintf(path, sizeof(path), "%s/%s", vanillaDir, TABLES_MANIFEST_FILE);
    fp = fopen(path, "rb");
    if (fp == NULL) {
        return TRUE;
    }
    while (fgets(line, sizeof(line), fp) != NULL) {
        int val = 0;
        if (sscanf(line, "version=%d", &val) == 1) {
            version = val;
        } else if (strncmp(line, "rom_code=B3SP", 13) == 0) {
            hasRomCode = TRUE;
        }
    }
    fclose(fp);

    return (version == TABLES_MANIFEST_VERSION && hasRomCode) ? FALSE : TRUE;
}

typedef struct {
    const u8 *rom;
    size_t romSize;
    const char *vanillaDir;
    u8 failedFlags[TABLES_TOTAL_JOBS];
} TablesExtractCtx;

static void ExtractTablesJobWorker(u32 jobIdx, void *user)
{
    TablesExtractCtx *ctx = (TablesExtractCtx *)user;
    bool32 ok = FALSE;

    switch (jobIdx) {
        case 0:
            ok = ExtractBundleFile(ctx->rom, ctx->romSize, ctx->vanillaDir, "tables/bosses_0.lua", kBosses0,
                                   ARRAY_COUNT(kBosses0));
            break;
        case 1:
            ok = ExtractBundleFile(ctx->rom, ctx->romSize, ctx->vanillaDir, "tables/bosses.lua", kBosses,
                                   ARRAY_COUNT(kBosses));
            break;
        case 2:
            ok = ExtractBundleFile(ctx->rom, ctx->romSize, ctx->vanillaDir, "tables/interactables.lua", kInteractables,
                                   ARRAY_COUNT(kInteractables));
            break;
        case 3:
            ok = ExtractBundleFile(ctx->rom, ctx->romSize, ctx->vanillaDir, "tables/stage_misc.lua", kStageMisc,
                                   ARRAY_COUNT(kStageMisc));
            break;
        case 4:
            ok = ExtractBundleFile(ctx->rom, ctx->romSize, ctx->vanillaDir, "tables/enemies_and_pal_anims.lua",
                                   kEnemiesPalAnims, ARRAY_COUNT(kEnemiesPalAnims));
            break;
        case 5:
            ok = ExtractMenusBundle(ctx->rom, ctx->romSize, ctx->vanillaDir);
            break;
        case 6:
            ok = ExtractSoundTestTaBundle(ctx->rom, ctx->romSize, ctx->vanillaDir);
            break;
        case 7:
            ok = ExtractBundleFile(ctx->rom, ctx->romSize, ctx->vanillaDir, "tables/ui_and_endings.lua", kUiEndings,
                                   ARRAY_COUNT(kUiEndings));
            break;
        case 8:
            ok = ExtractCreditsFile(ctx->rom, ctx->romSize, ctx->vanillaDir);
            break;
        case 9:
            ok = ExtractNotifFont(ctx->rom, ctx->romSize, ctx->vanillaDir);
            break;
        default:
            ok = ExtractNotifLang(ctx->rom, ctx->romSize, ctx->vanillaDir, jobIdx - 10U);
            break;
    }

    if (!ok) {
        fprintf(stderr, "[EXTRACTOR] Failed tables job %u\n", (unsigned)jobIdx);
        ctx->failedFlags[jobIdx] = 1U;
    }
}

bool32 CExtractorTables_ExtractAll(const u8 *rom, size_t romSize, const char *vanillaDir)
{
    static const char *const kDirs[] = {
        "tables", "tables/notifications",
    };
    char subDir[1536];
    TablesExtractCtx *ctx;
    bool32 ok = TRUE;

    fprintf(stderr, "[EXTRACTOR] Extracting vanilla tables and text into '%s/tables/'...\n", vanillaDir);

    for (size_t i = 0; i < ARRAY_COUNT(kDirs); i++) {
        snprintf(subDir, sizeof(subDir), "%s/%s", vanillaDir, kDirs[i]);
        if (!Platform_EnsureDir(subDir)) {
            return FALSE;
        }
    }

    ctx = (TablesExtractCtx *)calloc(1, sizeof(TablesExtractCtx));
    if (ctx == NULL) {
        return FALSE;
    }
    ctx->rom = rom;
    ctx->romSize = romSize;
    ctx->vanillaDir = vanillaDir;

    Platform_RunParallel(TABLES_TOTAL_JOBS, ExtractTablesJobWorker, ctx);

    for (u32 i = 0; i < TABLES_TOTAL_JOBS; i++) {
        if (ctx->failedFlags[i]) {
            ok = FALSE;
        }
    }
    free(ctx);

    if (ok) {
        ok = WriteTablesManifest(vanillaDir);
        fprintf(stderr, "[EXTRACTOR] Extracted 16 vanilla table/text files into '%s/'\n", vanillaDir);
    }
    return ok;
}
