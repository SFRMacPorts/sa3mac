#ifndef INC_GAME_SHARED_STAGE_PLAYER_CALLBACKS_H
#define INC_GAME_SHARED_STAGE_PLAYER_CALLBACKS_H

#include "game/shared/stage/player.h"
#include "platform/shared/mod_player_states.h"

static inline void Player_EnterStateNow(PlayerActor *p, const char *id)
{
    if (ModPlayerState_Enter(p, id) && p->stateFn != NULL) {
        p->stateFn(p);
    }
}

bool32 PlayerSfx_Start(PlayerActor *p, u16 song);
s32 PlayerSfx_StartOrKeep(PlayerActor *p, u16 song);
void PlayerSfx_Stop(PlayerActor *, u16 song);

/* R8: a player sound event (MOD_SND_*, mod_audio.h). gameCue is what the game plays there
 * (0: nothing); the cue that sounds is ModChar_SoundCue(p, event, gameCue), and 0 starts nothing.
 * Stopping resolves the same way, so it stops what the start started. */
bool32 Player_PlayEvent(PlayerActor *p, int event, u16 gameCue);
bool32 Player_PlayOrContinueEvent(PlayerActor *p, int event, u16 gameCue);
void Player_StopEvent(PlayerActor *p, int event, u16 gameCue);

// Some collision function
s32 Player_ProbeTerrainRaw(u16, PlayerActor *, u8 *, u32 *);
s32 Player_ProbeCrushCeiling(PlayerActor *);
s32 Player_ProbeCrushFloor(PlayerActor *);
s32 Player_ProbeCrushLeftWall(PlayerActor *);
s32 Player_ProbeCrushRightWall(PlayerActor *);
void Player_SetStandingHitbox(PlayerActor *);

void Player_AirCollideTerrain(PlayerActor *p);
void Player_InhaleAirBubble(PlayerActor *p); // Player_RestoreAir? (it's only called by Air Bubbles)
void PlayerTag_AbortCharge(PlayerActor *p);
void PlayerBoost_Activate(PlayerActor *p);
void PlayerBoost_Cancel(PlayerActor *p);

extern void Player_ReadDemoInput(PlayerActor *p); // unused
extern void PlayerFlight_StopLoopSfx(PlayerActor *p);
extern void Player_EnterSpawnWait(PlayerActor *p);
extern void PlayerState_SpawnWait(PlayerActor *p);
extern void Player_HandleGroundRunInput(PlayerActor *p);
extern void Player_EnterGoalReached(PlayerActor *p); // Goal Ring related
extern void PlayerState_GoalAutoWalk(PlayerActor *p);
extern void Player_EnterGoalReachedRemote(PlayerActor *p);
extern void Player_EnterGoalVictoryPose(PlayerActor *p); // Goal Ring related
extern void Player_EnterGoalRunOffRight(PlayerActor *p); // Goal Ring touch
extern void PlayerState_GoalRunOffRight(PlayerActor *p);
extern void PlayerGimmick_JumpOffGrindRail(PlayerActor *p);
extern void PlayerGimmick_JumpOffGrindRailWithAmy(PlayerActor *p);
extern void Player_EnterForcedSpinJump(PlayerActor *p);
extern void PlayerGimmick_LaunchFromIceSlide(PlayerActor *p);
extern void Player_EnterItemBoxRebound(PlayerActor *p);
extern void Player_EnterSpinAirborne(PlayerActor *p);
extern void PlayerGimmick_JumpInWaterfall(PlayerActor *p);
extern void PlayerGimmick_EnterBouncyBarLaunch(PlayerActor *p);
extern void PlayerGimmick_StateBouncyBarRise(PlayerActor *p);
extern void Player_EnterLaunchUp(PlayerActor *p); // ButtonSpring ver. of PlayerGimmick_EnterSpringLaunchBoosted
extern void Player_EnterLaunchDiagonal(PlayerActor *p); // ButtonSpring ver. of PlayerGimmick_SpringLaunchFastHammerBoost
extern void PlayerGimmick_EnterDashRingSideways(PlayerActor *p); // DashRing 3, 4, 7, 8
extern void PlayerGimmick_EnterDashRingUp(PlayerActor *p); // DashRing 0
extern void PlayerGimmick_EnterDashRingDown(PlayerActor *p); // DashRing 1, 9
extern void PlayerGimmick_EnterCapsuleSwitchBounce(PlayerActor *p);
extern void PlayerMp_StateTeleportAwaitSync(PlayerActor *p);
extern void PlayerMp_TeleportToDestination(PlayerActor *p);
extern void Player_StartDeathWithLeader(PlayerActor *p);
extern void PlayerGimmick_StateGrinding(PlayerActor *p);
extern void PlayerGimmick_StartGrinding(PlayerActor *p); // Grinding-related
extern void PlayerGimmick_SpringLaunchFast(PlayerActor *p);
extern void Player_FreezeInHitPose(PlayerActor *p);
extern void PlayerGimmick_SpringLaunchDownward(PlayerActor *p); // ButtonSpring ver. of PlayerGimmick_SpringLaunchDownwardHammerBoost
extern void PlayerGimmick_SpringLaunchFastHammerBoost(PlayerActor *p);
extern void PlayerGimmick_SpringLaunchDownwardHammerBoost(PlayerActor *p);
extern void PlayerGimmick_ApplySpringVelocity(PlayerActor *p);
extern void PlayerGimmick_StartSpringRise(PlayerActor *p);
extern void PlayerGimmick_LaunchFromRamp(PlayerActor *p, s16 qAddSpeedX, s16 qAddSpeedY);
extern void PlayerGimmick_JumpOffLiftHandle(PlayerActor *p);
extern void PlayerGimmick_GrabLiftHandle(PlayerActor *p);
extern void PlayerGimmick_EnterCorkscrew(PlayerActor *p);
extern void PlayerGimmick_StateCorkscrew(PlayerActor *p);
extern void PlayerGimmick_GrabBungeeCord(PlayerActor *p);
extern void PlayerGimmick_StateBungeeCord(PlayerActor *p);
extern void PlayerGimmick_GrabWaggleCoil(PlayerActor *p);
extern void PlayerGimmick_StateWaggleCoil(PlayerActor *p);
extern void PlayerGimmick_GrabPole(PlayerActor *p);
extern void PlayerGimmick_StatePoleSlide(PlayerActor *p);
extern void PlayerGimmick_StartBarSpinSlideRight(PlayerActor *p);
extern void PlayerGimmick_StateBarSpinSlideRight(PlayerActor *p);
extern void PlayerGimmick_StartBarSpinSlideLeft(PlayerActor *p);
extern void PlayerGimmick_StateBarSpinSlideLeft(PlayerActor *p);
extern void PlayerGimmick_StartBarSpin(PlayerActor *p);
extern void PlayerGimmick_StateBarSpin(PlayerActor *p);
extern void PlayerGimmick_EnterWaterCannon(PlayerActor *p);
extern void PlayerGimmick_StateWaterCannonLoad(PlayerActor *p);
extern void PlayerGimmick_StateSpecialSpringFlight(PlayerActor *p);
extern void PlayerGimmick_EnterSpecialSpringLaunch(PlayerActor *p);
extern void PlayerGimmick_EnterWarpRing(PlayerActor *p);
extern void PlayerGimmick_EnterFactoryRingWarp(PlayerActor *p);
extern void PlayerGimmick_EnterBonusUfoWarp(PlayerActor *p);
extern void PlayerGimmick_StateSuctionTravel(PlayerActor *p);
extern void PlayerGimmick_SuctionTravelPushOutOfWall(PlayerActor *);
extern void PlayerGimmick_StateSuctionExitApproach(PlayerActor *p);
extern void PlayerGimmick_MountWheelClockwise(PlayerActor *p);
extern void PlayerGimmick_StateWheelClockwise(PlayerActor *p);
extern void PlayerGimmick_MountWheelCounterClockwise(PlayerActor *p);
extern void PlayerGimmick_StateWheelCounterClockwise(PlayerActor *p);
extern void PlayerGimmick_StateMazeEntryVertical(PlayerActor *p);
extern void PlayerIceLauncher_EnterLaunch(PlayerActor *p);
extern void PlayerGimmick_StateMazeCornerTurn(PlayerActor *p);
extern void PlayerGimmick_StateMazeExitApproach(PlayerActor *p);
extern void PlayerGimmick_StateMazeExitPop(PlayerActor *p);
extern void PlayerGimmick_StateIceLauncherLoad(PlayerActor *p);
extern void PlayerGimmick_HangFromFerrisWheel(PlayerActor *p);
extern void PlayerGimmick_StateRideUfoPlatform(PlayerActor *p);
extern void PlayerGimmick_ReboundFromBreakableWall(PlayerActor *);
extern void PlayerIceLauncher_ResolveLanding(PlayerActor *p);
extern void PlayerGimmick_LaunchFromTrampoline(PlayerActor *p);
extern void PlayerGimmick_EnterForcedSlide(PlayerActor *p);
extern void PlayerGimmick_StateForcedSlide(PlayerActor *p);
extern void PlayerGimmick_GrabRocketHandle(PlayerActor *p);
extern void PlayerGimmick_GrabBouncyBar(PlayerActor *p);
extern void PlayerFx_UpdateBrakeDust(PlayerActor *p);
extern void PlayerState_GoalCoast(PlayerActor *p);
extern void Player_ClearTransientState(PlayerActor *p);
extern void PlayerState_GoalVictoryPose(PlayerActor *p);
extern void PlayerGimmick_LeaveGrindRail(PlayerActor *p); // GrindRail-related
extern void PlayerGimmick_LaunchOffGrindRailEnd(PlayerActor *p); // GrindRail-related
extern void PlayerState_AssignHandler(PlayerActor *p, PlayerStateFn callback);
extern void PlayerState_ScriptedRunRight(PlayerActor *p);
extern void Player_EnterSpinFall(PlayerActor *p);
extern void PlayerGimmick_EnterPandaCart(PlayerActor *p);
extern void PlayerGimmick_EnterMinecart(PlayerActor *p);
extern void PlayerGimmick_StatePandaCart(PlayerActor *p);
extern void PlayerGimmick_EnterMazeAimVertical(PlayerActor *p);
extern void PlayerGimmick_EnterMazeAimHorizontal(PlayerActor *p);
extern void PlayerGimmick_PrepareSuctionShot(PlayerActor *p);
extern void PlayerState_UncontrolledFall(PlayerActor *p);
extern void PlayerGimmick_EnterOmochaoPickUp(PlayerActor *p);
extern void PlayerGimmick_StateOmochaoHold(PlayerActor *p);
extern void PlayerState_ScriptedWalkDone(PlayerActor *p);
extern void PlayerFx_UpdateGrindSparks(PlayerActor *p);
extern void PlayerGimmick_StateMinecart(PlayerActor *p);
extern void PlayerGimmick_StateMazeAimHorizontal(PlayerActor *p);
extern void PlayerGimmick_EnterMazeCorner(PlayerActor *p); // Player_InMazeAccelerated(?)
extern void PlayerGimmick_StateMazeTravel(PlayerActor *p);
extern void PlayerGimmick_EnterMazeExit(PlayerActor *p);
extern void PlayerGimmick_EnterUfoPlatform(PlayerActor *p);
extern void PlayerGimmick_StateIceLauncherFlight(PlayerActor *p);
extern void PlayerState_Halted(PlayerActor *p);
extern void PlayerGimmick_EnterSuctionDashUp(PlayerActor *p);
extern void PlayerGimmick_EnterSuctionDashDown(PlayerActor *p);
extern void PlayerGimmick_EnterSuctionDashLeft(PlayerActor *p);
extern void PlayerGimmick_EnterSuctionDashRight(PlayerActor *p);
extern void PlayerGimmick_StateSuctionDashAlign(PlayerActor *p);
extern void PlayerGimmick_EnterSuctionShotUp(PlayerActor *p);
extern void PlayerGimmick_EnterSuctionShotDown(PlayerActor *p);
extern void PlayerGimmick_EnterSuctionShotLeft(PlayerActor *p);
extern void PlayerGimmick_EnterSuctionShotRight(PlayerActor *p);
extern void PlayerGimmick_StateSuctionShotFly(PlayerActor *p);
extern void PlayerGimmick_StateFerrisWheelHang(PlayerActor *p);
extern void PlayerGimmick_EnterIceSlideRight(PlayerActor *p);
extern void PlayerGimmick_EnterIceSlideLeft(PlayerActor *p);
extern void PlayerGimmick_StateIceSlide(PlayerActor *p);
extern void PlayerState_CurledBounce(PlayerActor *p);
extern void Player_EnterCurledBounce(PlayerActor *p);
extern void PlayerGimmick_EnterSpringPlatformLaunch(PlayerActor *p);
extern void PlayerGimmick_EnterSpringLaunch(PlayerActor *p);
extern void PlayerGimmick_StateBouncyBarHold(PlayerActor *p);
extern void PlayerGimmick_StateActRingWarp(PlayerActor *p);
extern void PlayerGimmick_StateFactoryRingWarp(PlayerActor *p);
extern void PlayerGimmick_EnterSpringLaunchBoosted(PlayerActor *p);
extern void PlayerGimmick_StateBonusUfoWarp(PlayerActor *p);
extern void PlayerState_AwaitStageExit(PlayerActor *p);
extern void PlayerState_HeldByObject(PlayerActor *p); // nullsub
extern void PlayerGimmick_StateWaterfallAirborne(PlayerActor *p);
extern void PlayerState_BreatheAirBubble(PlayerActor *p);
extern void Player_EnterUncontrolledFall(PlayerActor *p);
extern void PlayerGimmick_EnterOmochaoPickUp(PlayerActor *p);
extern void PlayerGimmick_EnterOmochaoSitDown(PlayerActor *p);
extern void PlayerMp_StateTeleportCountdown(PlayerActor *p);
extern void Player_UpdateAirMotion(PlayerActor *p);
extern void Player_EnterAirTrickUpSonicAmy(PlayerActor *);
extern void Player_EnterAirTrickUpCreamTails(PlayerActor *);
extern void Player_EnterAirTrickDownSonic(PlayerActor *);
extern void Player_EnterAirTrickDownCreamTails(PlayerActor *);
extern void Player_EnterAirTrickDownAmy(PlayerActor *);
extern void Player_EnterAirTrickForwardSonicAmy(PlayerActor *);
extern void Player_EnterAirTrickForwardCreamTails(PlayerActor *);
extern void Player_LandOnFloorOrCeiling(PlayerActor *);
extern void Player_TryLandOnFloor(PlayerActor *);
extern void Player_TryLandOnCeiling(PlayerActor *p);
extern void PlayerGimmick_MazeStepTowardNode(PlayerActor *p);
extern void PlayerSuperSonic_StateDashRebound(PlayerActor *p);
extern void PlayerGimmick_StartForcedSlide(PlayerActor *p);
extern void PlayerSuperSonic_StateDash(PlayerActor *p);
extern void PlayerSuperSonic_StateParalysed(PlayerActor *p);
extern void PlayerEggman_StartParalysis(PlayerActor *p);
extern void PlayerEggman_StateParalysed(PlayerActor *p);
extern void PlayerExtraBoss_ClampToScreen(PlayerActor *p);
extern void PlayerExtraBoss_ApplyChargeFlightInput(PlayerActor *p);
extern void PlayerEggman_UpdateSprite(PlayerActor *p);
extern void PlayerExtraBoss_StartDeath(PlayerActor *p);
extern void PlayerSuperSonic_StateDying(PlayerActor *p);
extern void PlayerEggman_StateDying(PlayerActor *p);
extern void PlayerSuperSonic_StateWaitForStart(PlayerActor *p);
extern void PlayerSuperSonic_StateFlying(PlayerActor *p);
extern void PlayerEggman_StateWaitForStart(PlayerActor *p);
extern void PlayerEggman_EnterFlying(PlayerActor *p);
extern void PlayerEggman_StateFlying(PlayerActor *p);
extern void PlayerSuperSonic_StartTagCharge(PlayerActor *p);
extern void PlayerSuperSonic_StartTagRelease(PlayerActor *p);
extern void PlayerEggman_StartTagAssist(PlayerActor *p);
extern void PlayerEggman_StateTagAssist(PlayerActor *p);
extern void PlayerEggman_StartRam(PlayerActor *p);
extern void PlayerEggman_StateRam(PlayerActor *p);
extern void PlayerEggman_StateBounceBack(PlayerActor *p);
extern void PlayerSuperSonic_StartHurt(PlayerActor *p);
extern void PlayerSuperSonic_StartParalysis(PlayerActor *p);
extern void PlayerSuperSonic_StartBounceBack(PlayerActor *p);
extern void PlayerSuperSonic_StateBounceBack(PlayerActor *p);
extern void PlayerEggman_StartHurt(PlayerActor *p);
extern void PlayerEggman_StateHurt(PlayerActor *p);
extern void PlayerEggman_StartTagCharge(PlayerActor *p);
extern void PlayerExtraBoss_FollowCameraWrap(PlayerActor *p);
extern void PlayerExtraBoss_FollowCameraWrapFast(PlayerActor *p);
extern void PlayerExtraBoss_MoveWithScroll(PlayerActor *p);
extern void PlayerExtraBoss_MoveWithFastScroll(PlayerActor *p);
extern void PlayerSuperSonic_StateFlyingRemote(PlayerActor *p);
extern void PlayerEggman_StateFlyingRemote(PlayerActor *p);
extern void PlayerEggman_StateRamRemote(PlayerActor *p);
extern s16 Player_FollowGround(PlayerActor *p);
extern s16 Player_ForceFollowGround(PlayerActor *p);
extern s32 Player_ProbeTerrain(s16 direction, PlayerActor *arg1, u8 *outAngle, u32 *outFarDist);
extern bool16 Player_TryRunOnWater(PlayerActor *p);
extern s16 Player_SnapToSurface(s16 surfaceMode, PlayerActor *p);
extern s16 Player_ForceSnapToSurface(s16 surfaceMode, PlayerActor *p);
extern void Player_AirCollideMovingDown(PlayerActor *p);
extern void Player_AirCollideMovingUp(PlayerActor *p);
extern void Player_AirCollideMovingLeft(PlayerActor *p);
extern void Player_AirCollideMovingRight(PlayerActor *p);
extern void Player_FlightCollideTerrain(PlayerActor *p);
extern void Player_FlightCollideDescending(PlayerActor *);
extern void Player_FlightCollideAscending(PlayerActor *);
extern void Player_FlightCollideLeftward(PlayerActor *);
extern void Player_FlightCollideRightward(PlayerActor *);
extern s32 Player_ProbeFloorOrCeiling(s32, PlayerActor *, u8 *, u32 *);
extern s32 Player_ProbeTerrainTowardAngle(u8, PlayerActor *);
extern s16 Player_FollowGroundChecked(PlayerActor *);
extern void Player_KeepGroundedOrFall(PlayerActor *p);
extern void Player_EnterGroundState(PlayerActor *p);
extern void Player_ResizeToStandingHitbox(PlayerActor *p);
extern void Player_ResizeToCurledHitbox(PlayerActor *p);
extern void Player_SetStandingHitbox(PlayerActor *p);
extern void Player_SetCurledHitbox(PlayerActor *p);
extern void PlayerAnim_UpdateJumpPhase(PlayerActor *p);
extern void PlayerAnim_StopLoopSfxOnAnimExit(PlayerActor *p);
extern void Player_UpdateDrowning(PlayerActor *p);
extern void PlayerAnim_ScaleRunAnimSpeed(PlayerActor *p, SpriteInstanceHb2 *s);
extern void Player_UpdateRingSpeedFactor(PlayerActor *);
extern void Player_UpdateSpeedLimits(PlayerActor *);
extern void Player_UpdateBoostMode(PlayerActor *);
extern void PlayerAnim_UpdateRunSpeedTier(PlayerActor *);
extern void Player_TakeDamage(PlayerActor *p);
extern void Player_TickStatusTimers(PlayerActor *p);
extern void Player_GroundSpeedToVelocity(PlayerActor *p);
extern void Player_ApplyAirSteering(PlayerActor *p);
extern void Player_AirCollideTerrain(PlayerActor *p);
extern bool32 PlayerAnim_TriggerIdleWait(PlayerActor *p);
extern s16 PlayerTag_HandleChargeInput(PlayerActor *p);
extern void Player_CollideGroundWalls(PlayerActor *p);
extern void Player_GrindBounceOffWall(PlayerActor *p);
extern s16 Player_EnforceStageBounds(PlayerActor *p);
extern void Player_ApplySlopeGravity(PlayerActor *p);
extern void Player_ApplyGrindSlopeAndInput(PlayerActor *p);
extern void Player_CheckLedgeBalance(PlayerActor *p);
extern void Player_UpdateWaterContact(PlayerActor *);
extern void PlayerMp_CollideWithPlayers(PlayerActor *);
extern void Player_MoveByVelocity(PlayerActor *p);
extern void Player_SlipOnSteepSlope(PlayerActor *p);
extern void Player_ApplyGravity(PlayerActor *p);
extern void Player_AirCollideFloorAndCeiling(PlayerActor *);
extern void Player_LevelAirRotation(PlayerActor *p);
extern bool32 Player_HasFallenIntoPit(PlayerActor *p);
extern void Player_LandOnObjectIfStanding(PlayerActor *p);
void PlayerFx_SpawnSpindashDust(PlayerActor *p);
extern void PlayerFx_SpawnWarpRingBurst(PlayerActor *p);
extern void PlayerShield_SetupSprite(PlayerActor *p);
extern void PlayerFx_UpdateShieldOverlay(PlayerActor *p);
void PlayerAmy_SpawnTagAirHearts(PlayerActor *);
extern void PlayerFx_SpawnBrakeDust(PlayerActor *p);
extern void PlayerFx_SpawnGrindSparks(PlayerActor *p);
extern void PlayerFx_SpawnGrindSparksAlt(PlayerActor *p);
extern void PlayerFx_SpawnWaterSplash(PlayerActor *, s16 newY);
extern void PlayerFx_StartWaterRunSpray(PlayerActor *p);
extern void PlayerFx_SpawnDrownCountdown(PlayerActor *, s16);
extern void PlayerFx_SpawnSlideSpray(PlayerActor *p);
extern void PlayerAmy_SpawnHammerHearts(PlayerActor *p);
extern void PlayerTag_StartPartnerPaletteFx(PlayerActor *);
extern void PlayerFxAfterImages_RecordPose(PlayerActor *);
extern void PlayerTag_StartTailsCarryFlight(PlayerActor *);
extern void Cheese_RequestAction(s16, PlayerActor *);
extern void Cheese_OnDestroy(struct TaskNode *t);
extern void Cheese_SpawnForCream(PlayerActor *p);
extern void MpSync_QueueRingScatterEvent(u16, u16);
extern void RingBurst_ScatterFromPlayer(PlayerActor *, s16);

void PlayerCream_UpdateFlyingAnim(PlayerActor *p);
void PlayerCream_StartWaterFloatLookUp(PlayerActor *p);
void PlayerCream_EnterGroundCheeseAttack(PlayerActor *p, u16);
void PlayerCream_EnterAirCheeseAttack(PlayerActor *p, u16);
void PlayerTails_UpdateFlyingAnim(PlayerActor *p);
void PlayerTails_UpdateVerticalFlightAnim(PlayerActor *p);
void PlayerTails_UpdateGlideAnim(PlayerActor *p);
void PlayerTails_UpdateSwimmingAnim(PlayerActor *p);
void PlayerTails_UpdateDashSwimControl(PlayerActor *p);
void PlayerTails_UpdateDashSwimAnim(PlayerActor *p);
void PlayerTails_ApplyDampedAirControl(PlayerActor *p);
void PlayerTails_UpdateAttackFlightAnim(PlayerActor *p);
void PlayerTails_UpdateDashSwimCollision(PlayerActor *p);
void PlayerTails_SwitchToFlightOutOfWater(PlayerActor *p);
void PlayerTails_SwitchToSwimInWater(PlayerActor *p);
s32 PlayerKnuckles_ProbeClimbWall(PlayerActor *);
void PlayerKnuckles_HandleGlideInput(PlayerActor *p);
void PlayerKnuckles_UpdateGlideAnim(PlayerActor *p);
void PlayerKnuckles_UpdateAirPunchGlideAnim(PlayerActor *p);
void PlayerKnuckles_UpdateGlideMotion(PlayerActor *p);
bool16 PlayerKnuckles_UpdateGlideCollision(PlayerActor *p);
void PlayerKnuckles_SnapGlideToWall(PlayerActor *p);
void PlayerKnuckles_StartClimbOverLedge(PlayerActor *);
void PlayerKnuckles_StartWaterLookUp(PlayerActor *p);

void PlayerKnuckles_UpdateWallClimb(PlayerActor *p);
void PlayerKnuckles_UpdateSwimGlideAnim(PlayerActor *p);
void PlayerKnuckles_HandleAirPunchGlideInput(PlayerActor *p);
void PlayerKnuckles_UpdateGlideSlide(PlayerActor *p);

void PlayerKnuckles_UpdateGlideMotion(PlayerActor *p); /* extern */
void Player_RestoreStandingFromAir(PlayerActor *); /* extern */
void PlayerKnuckles_InitGlideMotion(PlayerActor *); /* extern */
void PlayerKnuckles_HandleSwimGlideInput(PlayerActor *); /* extern */
void PlayerKnuckles_GlideSlideFollowFloor(PlayerActor *); /* extern */



extern void PlayerMp_BounceOffPlayer(PlayerActor *p, u32 hitFlags);
s32 Player_CalcPlayerContact(PlayerActor *playerA, s16 hbIndexA, PlayerActor *playerB, s16 hbIndexB);
extern void SinglePakChao_AttachToPlayer(PlayerActor *p);

extern u16 kGameMedalTimeThresholds[][2];
extern u16 kCameraMapLimits[][2];

#endif // INC_GAME_SHARED_STAGE_PLAYER_CALLBACKS_H
