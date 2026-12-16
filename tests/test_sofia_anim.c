#include <assert.h>
#include <math.h>
#include <stdio.h>

#include "../code/sofia/cgame/cg_sofia_anim_math.h"

static void test_clamping_and_identity( void ) {
	assert( SofiaAnim_SmoothBacklerp( -0.5f, 0 ) == 0.0f );
	assert( SofiaAnim_SmoothBacklerp( 1.5f, 0 ) == 1.0f );
	assert( fabsf( SofiaAnim_SmoothBacklerp( 0.25f, 0 ) - 0.25f ) < 1e-6f );
	assert( fabsf( SofiaAnim_SmoothBacklerp( 0.75f, 0 ) - 0.75f ) < 1e-6f );

	assert( SofiaAnim_SmoothBacklerp( -1.0f, 1 ) == 0.0f );
	assert( SofiaAnim_SmoothBacklerp( 2.0f, 1 ) == 1.0f );
	assert( SofiaAnim_SmoothBacklerp( -1.0f, 2 ) == 0.0f );
	assert( SofiaAnim_SmoothBacklerp( 2.0f, 2 ) == 1.0f );
}

static void test_smoothstep_and_smootherstep( void ) {
	int mode;
	for ( mode = 1; mode <= 2; mode++ ) {
		float prev = -1.0f;
		int i;
		assert( fabsf( SofiaAnim_SmoothBacklerp( 0.0f, mode ) - 0.0f ) < 1e-6f );
		assert( fabsf( SofiaAnim_SmoothBacklerp( 0.5f, mode ) - 0.5f ) < 1e-6f );
		assert( fabsf( SofiaAnim_SmoothBacklerp( 1.0f, mode ) - 1.0f ) < 1e-6f );

		assert( SofiaAnim_SmoothBacklerp( 0.25f, mode ) < 0.25f );
		assert( SofiaAnim_SmoothBacklerp( 0.75f, mode ) > 0.75f );

		for ( i = 0; i <= 100; i++ ) {
			float t = (float)i / 100.0f;
			float v = SofiaAnim_SmoothBacklerp( t, mode );
			assert( v >= prev );
			prev = v;
		}
	}
}

static void test_transition_blend_ms( void ) {
	assert( SofiaAnim_TransitionBlendMs( 20, 1, 75 ) == 20 );
	assert( SofiaAnim_TransitionBlendMs( 20, 0, 75 ) == 75 );
	assert( SofiaAnim_TransitionBlendMs( 120, 0, 75 ) == 120 );
	assert( SofiaAnim_TransitionBlendMs( 20, 0, 0 ) == 20 );

	assert( SofiaAnim_WeaponTransitionBlendMs( 20, SOFIA_WEAP_ANIM_FIRE ) == 20 );
	assert( SofiaAnim_WeaponTransitionBlendMs( 20, SOFIA_WEAP_ANIM_ADS ) == 60 );
	assert( SofiaAnim_WeaponTransitionBlendMs( 90, SOFIA_WEAP_ANIM_ADS ) == 90 );
	assert( SofiaAnim_WeaponTransitionBlendMs( 20, SOFIA_WEAP_ANIM_RELOAD_SWAP ) == 75 );
	assert( SofiaAnim_WeaponTransitionBlendMs( 100, SOFIA_WEAP_ANIM_RELOAD_SWAP ) == 100 );
	assert( SofiaAnim_WeaponTransitionBlendMs( 20, SOFIA_WEAP_ANIM_OTHER ) == 20 );
}

static void test_blast_punch( void ) {
	float pitch = 0.0f, roll = 0.0f, back = 0.0f;

	SofiaAnim_CalcBlastPunch( 0.0f, 0.035f, &pitch, &roll, &back );
	assert( pitch == 0.0f && roll == 0.0f && back == 0.0f );

	SofiaAnim_CalcBlastPunch( 1.0f, 0.035f, &pitch, &roll, &back );
	assert( fabsf( pitch - ( -1.6f ) ) < 1e-4f );
	assert( fabsf( roll - 0.6f ) < 1e-4f );
	assert( fabsf( back - ( -2.5f ) ) < 1e-4f );

	SofiaAnim_CalcBlastPunch( 1.0f, 0.40f, &pitch, &roll, &back );
	assert( pitch == 0.0f && roll == 0.0f && back == 0.0f );

	assert( fabsf( SofiaAnim_BlastDistanceIntensity( 0.0f, 384.0f ) - 1.0f ) < 1e-6f );
	assert( fabsf( SofiaAnim_BlastDistanceIntensity( 192.0f, 384.0f ) - 0.25f ) < 1e-6f );
	assert( SofiaAnim_BlastDistanceIntensity( 384.0f, 384.0f ) == 0.0f );
}

static void test_delta_clamping_and_safe_backlerp( void ) {
	assert( SofiaAnim_ClampFrameDeltaSec( -0.01f, 0.0005f, 0.05f ) == 0.0f );
	assert( SofiaAnim_ClampFrameDeltaSec( 0.0001f, 0.0005f, 0.05f ) == 0.0005f );
	assert( SofiaAnim_ClampFrameDeltaSec( 0.15f, 0.0005f, 0.05f ) == 0.05f );
	assert( fabsf( SofiaAnim_ClampFrameDeltaSec( 0.016f, 0.0005f, 0.05f ) - 0.016f ) < 1e-6f );

	assert( SofiaAnim_SafeBacklerp( 100, 100, 100, 200 ) == 0.0f );
	assert( SofiaAnim_SafeBacklerp( 100, 120, 100, 200 ) == 0.0f );
	assert( fabsf( SofiaAnim_SafeBacklerp( 150, 100, 200, 200 ) - 0.5f ) < 1e-6f );
	/* Hitch span 1000ms clamped to 200ms */
	assert( fabsf( SofiaAnim_SafeBacklerp( 200, 100, 1100, 200 ) - 0.5f ) < 1e-6f );
}

static void test_scaled_smooth_backlerp( void ) {
	float ads = SofiaAnim_ScaledSmoothBacklerp( 0.25f, 1, 0.0f, SOFIA_STANCE_ADS );
	float sprint = SofiaAnim_ScaledSmoothBacklerp( 0.25f, 1, 320.0f, SOFIA_STANCE_SPRINT );
	float air = SofiaAnim_ScaledSmoothBacklerp( 0.25f, 1, 200.0f, SOFIA_STANCE_AIR );
	float identity = SofiaAnim_ScaledSmoothBacklerp( 0.25f, 0, 320.0f, SOFIA_STANCE_SPRINT );

	assert( fabsf( identity - 0.25f ) < 1e-6f );
	/* ADS uses full easing (furthest from linear 0.25), sprint is closer to linear */
	assert( ads < sprint );
	assert( ads < air );
	assert( sprint < 0.25f );
}

static void test_interrupt_handoff_blend( void ) {
	assert( SofiaAnim_InterruptHandoffBlendMs( 15, SOFIA_WEAP_ANIM_RELOAD_SWAP, SOFIA_WEAP_ANIM_OTHER ) == 55 );
	assert( SofiaAnim_InterruptHandoffBlendMs( 15, SOFIA_WEAP_ANIM_RELOAD_SWAP, SOFIA_WEAP_ANIM_ADS ) == 55 );
	assert( SofiaAnim_InterruptHandoffBlendMs( 15, SOFIA_WEAP_ANIM_RELOAD_SWAP, SOFIA_WEAP_ANIM_FIRE ) == 15 );
	assert( SofiaAnim_InterruptHandoffBlendMs( 80, SOFIA_WEAP_ANIM_RELOAD_SWAP, SOFIA_WEAP_ANIM_OTHER ) == 80 );
}

int main( void ) {
	test_clamping_and_identity();
	test_smoothstep_and_smootherstep();
	test_transition_blend_ms();
	test_blast_punch();
	test_delta_clamping_and_safe_backlerp();
	test_scaled_smooth_backlerp();
	test_interrupt_handoff_blend();
	printf( "ALL ANIM TESTS PASSED\n" );
	return 0;
}
