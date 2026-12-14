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
}

int main( void ) {
	test_clamping_and_identity();
	test_smoothstep_and_smootherstep();
	test_transition_blend_ms();
	printf( "ALL ANIM TESTS PASSED\n" );
	return 0;
}
