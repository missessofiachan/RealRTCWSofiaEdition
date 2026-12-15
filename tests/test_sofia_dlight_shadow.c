#include <assert.h>
#include <math.h>
#include <stdio.h>
#include "../code/sofia/renderer/tr_sofia_dlight_shadow_math.h"

int main( void ) {
	/* 1. Priority scoring */
	float sNear = SofiaDlight_ScoreCandidate( 300.0f, 1.0f, 100.0f * 100.0f, 1 );
	float sFar = SofiaDlight_ScoreCandidate( 300.0f, 1.0f, 800.0f * 800.0f, 0 );
	assert( sNear > sFar );
	assert( SofiaDlight_ScoreCandidate( 8.0f, 1.0f, 100.0f, 0 ) == 0.0f );

	/* 2. 2-slot selection with 1.20x hysteresis */
	{
		float scores[3] = { 1.0f, 1.10f, 0.5f };
		int prev[1] = { 0 };
		int out[2] = { -1, -1 };
		int n = SofiaDlight_SelectSlots( 3, scores, prev, 1, out );
		assert( n == 2 );
		assert( out[0] == 0 ); /* 1.0 * 1.20 > 1.10 */
		assert( out[1] == 1 );
	}

	/* 3. Face culling & linear depth compare */
	{
		float lpos[3] = { 0.0f, 0.0f, 0.0f };
		float cpos[3] = { 500.0f, 0.0f, 0.0f };
		float cfwd[3] = { 1.0f, 0.0f, 0.0f };
		assert( SofiaDlight_FaceVisible( lpos, 200.0f, cpos, cfwd, 0 ) == 0 );
		assert( SofiaDlight_FaceVisible( lpos, 600.0f, cpos, cfwd, 0 ) == 1 );
		assert( SofiaDlight_LinearDepthCompare( 100.0f, 200.0f, 0.6f, 0.01f ) == 1.0f );
		assert( SofiaDlight_LinearDepthCompare( 150.0f, 200.0f, 0.6f, 0.01f ) == 0.0f );
	}

	/* 4. Windowed inverse-square attenuation, flicker smoothing, & clearance clamp */
	{
		float a0 = SofiaDlight_WindowedInvSqAtten( 0.0f, 200.0f, 2.5f );
		float aMid = SofiaDlight_WindowedInvSqAtten( 100.0f, 200.0f, 2.5f );
		float aEnd = SofiaDlight_WindowedInvSqAtten( 200.0f, 200.0f, 2.5f );
		float raw[3] = { 12.0f, 0.0f, 0.0f };
		float clamped[3];

		assert( fabsf( a0 - 1.0f ) < 0.001f );
		assert( aMid > 0.0f && aMid < 1.0f );
		assert( aEnd == 0.0f );
		assert( fabsf( SofiaDlight_SmoothFlicker( 100.0f, 200.0f, 0.016f, 1 ) - 200.0f ) < 0.001f );
		assert( SofiaDlight_SmoothFlicker( 100.0f, 200.0f, 0.016f, 0 ) < 200.0f );
		SofiaDlight_ClampClearanceOffset( raw, 8.0f, clamped );
		assert( fabsf( clamped[0] - 8.0f ) < 0.001f );
	}

	printf( "ALL DLIGHT SHADOW TESTS PASSED\n" );
	return 0;
}
