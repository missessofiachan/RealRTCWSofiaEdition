#include <assert.h>
#include <math.h>
#include <stdio.h>

#include "../code/sofia/bg_sofia_parkour_math.h"

static void test_sprint_flow_and_weights( void ) {
	sofiaParkourConfig_t cfg = SofiaParkour_DefaultConfig();
	float lightFlow = 0.0f, medFlow = 0.0f, heavyFlow = 0.0f;
	int i;

	for ( i = 0; i < 10; i++ ) {
		lightFlow = SofiaParkour_StepSprintFlow( lightFlow, 1, 10.0f, SOFIA_WEIGHT_LIGHT, 0.05f, &cfg );
		medFlow   = SofiaParkour_StepSprintFlow( medFlow, 1, 10.0f, SOFIA_WEIGHT_MEDIUM, 0.05f, &cfg );
		heavyFlow = SofiaParkour_StepSprintFlow( heavyFlow, 1, 10.0f, SOFIA_WEIGHT_HEAVY, 0.05f, &cfg );
	}

	assert( lightFlow > medFlow );
	assert( medFlow > heavyFlow );
	assert( SofiaParkour_SprintSpeedMult( 0.0f, 1.0f, 1.4f ) == 1.0f );
	assert( fabs( SofiaParkour_SprintSpeedMult( 1.0f, 1.0f, 1.4f ) - 1.4f ) < 1e-4f );

	/* Sharp turn (> 70 deg) bleeds flow */
	float bled = SofiaParkour_StepSprintFlow( 1.0f, 1, 120.0f, SOFIA_WEIGHT_LIGHT, 0.02f, &cfg );
	assert( bled < 1.0f );
}

static void test_vault_mantle_classification( void ) {
	sofiaParkourConfig_t cfg = SofiaParkour_DefaultConfig();

	/* Exact tier boundaries: 18u = none, 19-36u = vault, 37-56u = mantle, 57u+ = blocked */
	assert( SofiaParkour_ClassifyLedge( 1, 24.0f, 1, 18.0f, 0.95f, 1, SOFIA_WEIGHT_MEDIUM, &cfg ) == SOFIA_TRAV_NONE );
	assert( SofiaParkour_ClassifyLedge( 1, 24.0f, 1, 19.0f, 0.95f, 1, SOFIA_WEIGHT_MEDIUM, &cfg ) == SOFIA_TRAV_VAULT );
	assert( SofiaParkour_ClassifyLedge( 1, 24.0f, 1, 36.0f, 0.95f, 1, SOFIA_WEIGHT_MEDIUM, &cfg ) == SOFIA_TRAV_VAULT );
	assert( SofiaParkour_ClassifyLedge( 1, 24.0f, 1, 37.0f, 0.95f, 1, SOFIA_WEIGHT_MEDIUM, &cfg ) == SOFIA_TRAV_MANTLE );
	assert( SofiaParkour_ClassifyLedge( 1, 24.0f, 1, 56.0f, 0.95f, 1, SOFIA_WEIGHT_MEDIUM, &cfg ) == SOFIA_TRAV_MANTLE );
	assert( SofiaParkour_ClassifyLedge( 1, 24.0f, 1, 57.0f, 0.95f, 1, SOFIA_WEIGHT_LIGHT, &cfg ) == SOFIA_TRAV_NONE );

	/* Rejections: steep normal, no clearance, Heavy weapon */
	assert( SofiaParkour_ClassifyLedge( 1, 24.0f, 1, 45.0f, 0.50f, 1, SOFIA_WEIGHT_LIGHT, &cfg ) == SOFIA_TRAV_NONE );
	assert( SofiaParkour_ClassifyLedge( 1, 24.0f, 1, 45.0f, 0.95f, 0, SOFIA_WEIGHT_LIGHT, &cfg ) == SOFIA_TRAV_NONE );
	assert( SofiaParkour_ClassifyLedge( 1, 24.0f, 1, 28.0f, 0.95f, 1, SOFIA_WEIGHT_HEAVY, &cfg ) == SOFIA_TRAV_NONE );

	/* Stamina, cooldown, mid-air chain, and cancel-to-drop */
	assert( SofiaParkour_HasVaultStamina( SOFIA_TRAV_VAULT, 1999.0f, &cfg ) == 0 );
	assert( SofiaParkour_HasVaultStamina( SOFIA_TRAV_VAULT, 2000.0f, &cfg ) == 1 );
	assert( SofiaParkour_HasVaultStamina( SOFIA_TRAV_MANTLE, 3999.0f, &cfg ) == 0 );
	assert( SofiaParkour_HasVaultStamina( SOFIA_TRAV_MANTLE, 4000.0f, &cfg ) == 1 );
	assert( SofiaParkour_IsVaultCooldownReady( 1500, 1000, 0, &cfg ) == 0 );
	assert( SofiaParkour_IsVaultCooldownReady( 1600, 1000, 0, &cfg ) == 1 );
	assert( SofiaParkour_IsVaultCooldownReady( 2000, 1000, 1, &cfg ) == 0 );
	assert( SofiaParkour_CanCancelMantle( SOFIA_TRAV_MANTLE, 0.49f, 1, 0 ) == 1 );
	assert( SofiaParkour_CanCancelMantle( SOFIA_TRAV_MANTLE, 0.50f, 1, 0 ) == 0 );
}

static void test_landing_cushion( void ) {
	sofiaParkourConfig_t cfg = SofiaParkour_DefaultConfig();

	assert( SofiaParkour_CanLandRoll( 1, 120, 22.0f, &cfg ) == 1 );
	assert( SofiaParkour_CanLandRoll( 1, 300, 22.0f, &cfg ) == 0 );
	assert( SofiaParkour_CanLandRoll( 0, 120, 22.0f, &cfg ) == 0 );

	/* 45% reduction on non-lethal fall damage; lethal untouched */
	assert( SofiaParkour_ScaleFallDamage( 20, 0, 1, &cfg ) == 11 );
	assert( SofiaParkour_ScaleFallDamage( 50, 1, 1, &cfg ) == 50 );
}

static void test_quick_turn( void ) {
	sofiaParkourConfig_t cfg = SofiaParkour_DefaultConfig();
	sofiaQuickTurnState_t qt = { 0, 0, 0, 0.0f };
	float totalYaw = 0.0f, dy = 0.0f;
	int t;

	assert( SofiaParkour_QuickTurnStart( &qt, 1000, &cfg ) == 1 );
	for ( t = 1020; t <= 1200; t += 20 ) {
		if ( SofiaParkour_QuickTurnStep( &qt, t, &cfg, &dy ) ) {
			totalYaw += dy;
		}
	}
	assert( fabs( totalYaw - 180.0f ) < 1e-3f );
	assert( qt.active == 0 );

	/* Cooldown blocks immediate re-trigger */
	assert( SofiaParkour_QuickTurnStart( &qt, 1300, &cfg ) == 0 );
	assert( SofiaParkour_QuickTurnStart( &qt, 1800, &cfg ) == 1 );

	/* Mouse flick cancels active quick-turn */
	SofiaParkour_QuickTurnCancelOnMouse( &qt, 25.0f, &cfg );
	assert( qt.active == 0 );
}

static void test_camera_and_viewmodel( void ) {
	sofiaParkourConfig_t cfg = SofiaParkour_DefaultConfig();
	float bx, bz, bank, fov;
	float pitch, roll, drop;

	SofiaParkour_CalcSprintCamera( 1.0f, 1.0f, -1.0f, &cfg, &bx, &bz, &bank, &fov );
	assert( fabsf( bank ) <= cfg.sprintMaxBankDeg + 1e-3f );
	assert( fov > 0.0f && fov <= cfg.sprintMaxFovDeg + 1e-3f );

	/* Firing snaps sprint weapon tuck back to 0 */
	SofiaParkour_CalcWeaponTuck( 1.0f, SOFIA_TRAV_NONE, 0.0f, 1, &pitch, &roll, &drop );
	assert( pitch == 0.0f && roll == 0.0f && drop == 0.0f );
}

int main( void ) {
	test_sprint_flow_and_weights();
	test_vault_mantle_classification();
	test_landing_cushion();
	test_quick_turn();
	test_camera_and_viewmodel();
	printf( "test_sofia_parkour: all tests passed!\n" );
	return 0;
}
