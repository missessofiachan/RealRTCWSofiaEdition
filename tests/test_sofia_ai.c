#include <assert.h>
#include <stdio.h>
#include "../code/sofia/game/g_sofia_ai_math.h"

int main( void ) {
	// 1. Suppression buildup, spread multiplier & pinning
	float supp = 0.0f;
	supp = SofiaAI_AddSuppression( supp, 10.0f, 96.0f );
	assert( supp > 0.15f && supp < 0.18f && SofiaAI_IsPinned( supp ) == 0 );
	assert( SofiaAI_SpreadMultiplier( supp ) > 1.11f && SofiaAI_SpreadMultiplier( supp ) < 1.14f );
	assert( SofiaAI_AddSuppression( 0.0f, 90.0f, 96.0f ) < supp );
	assert( SofiaAI_AddSuppression( 0.0f, 96.0f, 96.0f ) == 0.0f );

	supp = SofiaAI_AddSuppression( supp, 5.0f, 96.0f );
	supp = SofiaAI_AddSuppression( supp, 5.0f, 96.0f );
	assert( SofiaAI_IsPinned( supp ) == 0 );
	supp = SofiaAI_AddSuppression( supp, 5.0f, 96.0f );
	supp = SofiaAI_AddSuppression( supp, 5.0f, 96.0f );
	assert( supp >= 0.75f && SofiaAI_IsPinned( supp ) == 1 );
	assert( SofiaAI_IsPinnedHysteresis( 0.6f, 1 ) == 1 );
	assert( SofiaAI_IsPinnedHysteresis( 0.6f, 0 ) == 0 );
	assert( SofiaAI_IsPinnedHysteresis( 0.49f, 1 ) == 0 );

	// 2. Suppression decay
	float decayed = SofiaAI_DecaySuppression( supp, 2.0f );
	assert( decayed < supp );

	// 3. Radio alert delay (prevents hive-mind alert if killed within 2s)
	assert( SofiaAI_RadioAlertReady( 1000, 2500, 2000, 1 ) == 0 ); // too early
	assert( SofiaAI_RadioAlertReady( 1000, 3100, 2000, 0 ) == 0 ); // spotter killed
	assert( SofiaAI_RadioAlertReady( 1000, 3100, 2000, 1 ) == 1 ); // alive & >= 2000ms

	// 4. Tier 2: Adaptive Playstyle, Weapon Intel & Door Sense
	assert( SofiaAI_ClassifyPlaystyle( 250.0f, 0.7f ) == SOFIA_STYLE_RUSHER );
	assert( SofiaAI_ClassifyPlaystyle( 1050.0f, 0.1f ) == SOFIA_STYLE_SNIPER );
	assert( SofiaAI_ClassifyPlaystyle( 550.0f, 0.2f ) == SOFIA_STYLE_BALANCED );
	assert( SofiaAI_WeaponThreatRange( 0, 1, 0 ) > 900.0f ); // keep distance vs shotgun
	assert( SofiaAI_WeaponThreatRange( 1, 0, 0 ) < 350.0f ); // close gap vs sniper
	assert( SofiaAI_DoorChangedToOpen( 0, 1 ) == 1 );
	assert( SofiaAI_DoorChangedToOpen( 1, 1 ) == 0 );

	// 5. Grenade/Melee Dodge, Reload Cover & Squad Roles
	assert( SofiaAI_ShouldDodgeGrenade( 120.0f, 220.0f ) == 1 );
	assert( SofiaAI_ShouldDodgeGrenade( 300.0f, 220.0f ) == 0 );
	assert( SofiaAI_ShouldMeleeBackpedal( 90.0f, 1 ) == 1 );
	assert( SofiaAI_ShouldMeleeBackpedal( 90.0f, 0 ) == 0 );
	assert( SofiaAI_ShouldTakeReloadCover( 0 ) == 1 );
	assert( SofiaAI_ShouldTakeReloadCover( 5 ) == 0 );
	assert( SofiaAI_AssignSquadRole( 0 ) == SOFIA_ROLE_SUPPRESS );
	assert( SofiaAI_AssignSquadRole( 1 ) == SOFIA_ROLE_FLANK );

	// 6. Tactical Flushing Grenades & Cover-to-Cover Bounding
	assert( SofiaAI_ShouldFlushGrenade( 4000, 500.0f, 12000 ) == 1 );
	assert( SofiaAI_ShouldFlushGrenade( 2000, 500.0f, 12000 ) == 0 ); // not camping long enough
	assert( SofiaAI_ShouldFlushGrenade( 4000, 150.0f, 12000 ) == 0 ); // too close
	assert( SofiaAI_ShouldFlushGrenade( 4000, 500.0f, 5000 ) == 0 );  // squad cooldown active
	assert( SofiaAI_ShouldBoundAdvance( 0, 0, 0 ) == 1 );
	assert( SofiaAI_ShouldBoundAdvance( 1, 0, 0 ) == 1 );
	assert( SofiaAI_ShouldBoundAdvance( 2, 0, 0 ) == 0 );
	assert( SofiaAI_ShouldBoundAdvance( 2, 2500, 0 ) == 1 );
	assert( SofiaAI_ShouldBoundAdvance( 0, 0, 1 ) == 0 ); // pinned units don't bound

	// 7. Dynamic Squad Slots
	sofiaSquadSlots_t smallSquad, bigSquad;
	SofiaAI_InitSquadSlots( &smallSquad, 2 );
	assert( SofiaAI_TryClaimAdvance( &smallSquad ) == 1 );
	assert( SofiaAI_TryClaimAdvance( &smallSquad ) == 0 ); // capped at 1 for small squad
	assert( SofiaAI_TryClaimGrenade( &smallSquad ) == 1 );
	assert( SofiaAI_TryClaimGrenade( &smallSquad ) == 0 );

	SofiaAI_InitSquadSlots( &bigSquad, 5 );
	assert( SofiaAI_TryClaimAdvance( &bigSquad ) == 1 );
	assert( SofiaAI_TryClaimAdvance( &bigSquad ) == 1 );
	assert( SofiaAI_TryClaimAdvance( &bigSquad ) == 0 ); // capped at 2 for 5-man squad
	assert( SofiaAI_TryClaimFlank( &bigSquad ) == 1 );
	assert( SofiaAI_TryClaimFlank( &bigSquad ) == 1 );
	assert( SofiaAI_TryClaimFlank( &bigSquad ) == 0 );

	// 8. Survival Hide-and-Seek Search Offset
	float ox0, oy0, ox1, oy1;
	SofiaAI_SurvivalSearchOffset( 1, 0, &ox0, &oy0 );
	SofiaAI_SurvivalSearchOffset( 2, 0, &ox1, &oy1 );
	assert( ox0 != ox1 || oy0 != oy1 ); // different guards fan out

	// 9. Tiered AI bucketing & interrupt bypass
	assert( SofiaAI_ClassifyTier( 0, 0, 1, 0, 100.0f, 102400.0f, 1440000.0f ) == SOFIA_AI_TIER_SKIP );
	assert( SofiaAI_ClassifyTier( 1, 1, 1, 0, 100.0f, 102400.0f, 1440000.0f ) == SOFIA_AI_TIER_SKIP );
	assert( SofiaAI_ClassifyTier( 1, 0, 1, 1, 9000000.0f, 102400.0f, 1440000.0f ) == SOFIA_AI_TIER_FULL );
	assert( SofiaAI_ClassifyTier( 1, 0, 1, 0, 50000.0f, 102400.0f, 1440000.0f ) == SOFIA_AI_TIER_FULL );
	assert( SofiaAI_ClassifyTier( 1, 0, 1, 0, 500000.0f, 102400.0f, 1440000.0f ) == SOFIA_AI_TIER_MID );
	assert( SofiaAI_ClassifyTier( 1, 0, 1, 0, 2000000.0f, 102400.0f, 1440000.0f ) == SOFIA_AI_TIER_COARSE );

	assert( SofiaAI_ShouldRunTier( SOFIA_AI_TIER_SKIP, 1, 0 ) == 0 );
	assert( SofiaAI_ShouldRunTier( SOFIA_AI_TIER_FULL, 1, 0 ) == 1 );
	assert( SofiaAI_ShouldRunTier( SOFIA_AI_TIER_MID, 1, 1 ) == 1 );
	assert( SofiaAI_ShouldRunTier( SOFIA_AI_TIER_MID, 1, 2 ) == 0 );
	assert( SofiaAI_ShouldRunTier( SOFIA_AI_TIER_COARSE, 2, 2 ) == 1 );
	assert( SofiaAI_ShouldRunTier( SOFIA_AI_TIER_COARSE, 2, 3 ) == 0 );

	// 10. Turing Test Layer: Expectation-scaled reaction delay & flinch floor
	int rHold = SofiaAI_ReactionDelayMs( 15.0f, 10.0f, 1, 1.0f );
	int rPeriph = SofiaAI_ReactionDelayMs( 60.0f, 10.0f, 0, 1.0f );
	int rFlank = SofiaAI_ReactionDelayMs( 140.0f, 10.0f, 0, 1.0f );
	int rDrop = SofiaAI_ReactionDelayMs( 10.0f, -120.0f, 1, 1.0f );
	assert( rHold >= 200 && rHold <= 250 );
	assert( rPeriph >= 300 && rPeriph <= 400 );
	assert( rFlank >= 450 && rFlank <= 650 );
	assert( rDrop >= 450 && rDrop <= 650 );
	assert( SofiaAI_FlinchFloorMs( 1.0f ) >= 150 && SofiaAI_FlinchFloorMs( 1.0f ) <= 200 );

	// 11. Aim-tracking spring lag, reversal overshoot, burst tightening & maxLag clamp
	float aimPos[3] = { 0.0f, 0.0f, 0.0f };
	float aimVel[3] = { 0.0f, 0.0f, 0.0f };
	float target[3] = { 40.0f, 0.0f, 0.0f };
	for ( int step = 0; step < 5; step++ ) {
		SofiaAI_StepAimTrack( aimPos, aimVel, target, 0.05f, 28.0f, 7.5f, 64.0f );
	}
	assert( aimPos[0] > 0.0f && aimPos[0] < 40.0f ); // lags behind step strafe
	float farTarget[3] = { 500.0f, 0.0f, 0.0f };
	SofiaAI_StepAimTrack( aimPos, aimVel, farTarget, 0.05f, 28.0f, 7.5f, 64.0f );
	assert( fabsf( farTarget[0] - aimPos[0] ) <= 64.01f ); // maxLag clamped
	float tight = SofiaAI_BurstTighten( 0.0f, 1.0f, 1 );
	assert( tight > 0.5f && tight <= 1.0f );
	assert( SofiaAI_BurstTighten( tight, 1.0f, 0 ) < tight );

	// 12. LKP extrapolation & deterministic personality seed
	float lkpIn[3] = { 100.0f, 200.0f, 0.0f };
	float lkpVel[3] = { 300.0f, 0.0f, 100.0f };
	float lkpOut[3];
	SofiaAI_ExtrapolateLKP( lkpIn, lkpVel, 2.0f, 320.0f, lkpOut );
	float lkpDx = lkpOut[0] - lkpIn[0];
	float lkpDy = lkpOut[1] - lkpIn[1];
	float lkpDz = lkpOut[2] - lkpIn[2];
	assert( sqrtf( lkpDx * lkpDx + lkpDy * lkpDy + lkpDz * lkpDz ) <= 320.01f );

	sofiaPersona_t p1, p2;
	SofiaAI_ComputePersona( 7, 128, -256, 32, &p1 );
	SofiaAI_ComputePersona( 7, 128, -256, 32, &p2 );
	assert( p1.archetype == p2.archetype && p1.coverHoldMult == p2.coverHoldMult );
	assert( p1.coverHoldMult >= 0.80f && p1.coverHoldMult <= 1.25f );
	assert( p1.flankMult >= 0.80f && p1.flankMult <= 1.25f );
	assert( p1.reactionMult >= 0.80f && p1.reactionMult <= 1.25f );

	// 13. Anti-repeat peek memory & doorway pie-ing yaw sweep
	float hot[3] = { 10.0f, 20.0f, 0.0f };
	float nearHot[3] = { 30.0f, 20.0f, 0.0f };
	float farHot[3] = { 200.0f, 20.0f, 0.0f };
	assert( SofiaAI_IsHotSpotActive( nearHot, hot, 1000, 3000, 6000, 56.0f ) == 1 );
	assert( SofiaAI_IsHotSpotActive( farHot, hot, 1000, 3000, 6000, 56.0f ) == 0 );
	assert( SofiaAI_IsHotSpotActive( nearHot, hot, 1000, 8000, 6000, 56.0f ) == 0 );
	assert( fabsf( SofiaAI_DoorPieYawOffset( 0.25f, 40.0f ) - 40.0f ) < 0.01f );
	assert( fabsf( SofiaAI_DoorPieYawOffset( 0.75f, 40.0f ) + 40.0f ) < 0.01f );

	printf( "ALL CAI TESTS PASSED\n" );
	return 0;
}
