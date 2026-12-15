#include <assert.h>
#include <stdio.h>
#include "../code/sofia/game/g_sofia_ai_math.h"

int main( void ) {
	// 1. Suppression buildup, spread multiplier & pinning
	float supp = 0.0f;
	supp = SofiaAI_AddSuppression( supp, 10.0f, 96.0f );
	assert( supp > 0.25f && SofiaAI_IsPinned( supp ) == 0 );
	assert( SofiaAI_SpreadMultiplier( supp ) > 1.3f );

	supp = SofiaAI_AddSuppression( supp, 5.0f, 96.0f );
	supp = SofiaAI_AddSuppression( supp, 5.0f, 96.0f );
	assert( supp >= 0.75f && SofiaAI_IsPinned( supp ) == 1 );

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
	assert( SofiaAI_ShouldBoundAdvance( 1, 0, 0 ) == 0 );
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

	printf( "ALL CAI TESTS PASSED\n" );
	return 0;
}
