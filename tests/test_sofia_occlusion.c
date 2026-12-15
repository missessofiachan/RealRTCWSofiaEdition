#include <assert.h>
#include <math.h>
#include <stdio.h>
#include "../code/sofia/client/snd_sofia_occlusion_math.h"

static int approx( float a, float b, float eps ) {
	return fabsf( a - b ) <= eps;
}

int main( void ) {
	/* 1. Material transmission weights */
	assert( approx( SofiaOcc_MaterialWeight( SURF_GLASS ), 0.35f, 0.001f ) );
	assert( approx( SofiaOcc_MaterialWeight( SURF_WOOD ), 0.65f, 0.001f ) );
	assert( approx( SofiaOcc_MaterialWeight( SURF_METAL ), 0.85f, 0.001f ) );
	assert( approx( SofiaOcc_MaterialWeight( 0 ), 1.00f, 0.001f ) );

	/* 2. Multi-ray probe aggregation */
	{
		float clear[5] = { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };
		float fullStone[5] = { 1.0f, 1.0f, 1.0f, 1.0f, 1.0f };
		float centerOnly[5] = { 1.0f, 0.0f, 0.0f, 0.0f, 0.0f };
		float peekDoorway[5] = { 1.0f, 1.0f, 0.0f, 1.0f, 0.0f };
		float glassWall[5] = { 0.35f, 0.35f, 0.35f, 0.35f, 0.35f };

		assert( approx( SofiaOcc_AggregateProbes( clear ), 0.0f, 0.0001f ) );
		assert( approx( SofiaOcc_AggregateProbes( fullStone ), 1.0f, 0.0001f ) );
		assert( approx( SofiaOcc_AggregateProbes( centerOnly ), 0.40f, 0.0001f ) );
		assert( approx( SofiaOcc_AggregateProbes( peekDoorway ), 0.70f, 0.0001f ) );
		assert( approx( SofiaOcc_AggregateProbes( glassWall ), 0.35f, 0.0001f ) );
		assert( approx( SofiaOcc_AggregateProbes( NULL ), 0.0f, 0.0001f ) );
	}

	/* 3. Exponential smoothing: release faster than attack + edge-case safety */
	{
		float attack1 = SofiaOcc_StepSmooth( 0.0f, 1.0f, 0.05f );
		float release1 = SofiaOcc_StepSmooth( 1.0f, 0.0f, 0.05f );
		float attackDelta = attack1 - 0.0f;
		float releaseDelta = 1.0f - release1;

		assert( attack1 > 0.0f && attack1 < 1.0f );
		assert( release1 > 0.0f && release1 < 1.0f );
		assert( releaseDelta > attackDelta );

		/* Zero, negative, and NaN dt safety */
		assert( approx( SofiaOcc_StepSmooth( 0.42f, 1.0f, 0.0f ), 0.42f, 0.0001f ) );
		assert( approx( SofiaOcc_StepSmooth( 0.42f, 1.0f, -0.1f ), 0.42f, 0.0001f ) );
		assert( approx( SofiaOcc_StepSmooth( 0.42f, 1.0f, NAN ), 0.42f, 0.0001f ) );
		assert( approx( SofiaOcc_Clamp01( NAN ), 0.0f, 0.0001f ) );
		assert( approx( SofiaOcc_Clamp01( 2.5f ), 1.0f, 0.0001f ) );
	}

	/* 4. Perceptual low-pass mapping, strength clamping, underwater, and fallback */
	{
		float gain = 0.0f, gainHF = 0.0f;

		SofiaOcc_CalcLowpassParams( 0.0f, 1.0f, 0, &gain, &gainHF );
		assert( approx( gain, 1.0f, 0.001f ) );
		assert( approx( gainHF, 1.0f, 0.001f ) );

		SofiaOcc_CalcLowpassParams( 1.0f, 1.0f, 0, &gain, &gainHF );
		assert( approx( gain, SOFIA_OCC_MIN_GAIN, 0.001f ) );
		assert( approx( gainHF, SOFIA_OCC_MIN_GAINHF, 0.001f ) );

		/* Strength clamping (0.0..1.5) */
		SofiaOcc_CalcLowpassParams( 0.8f, 0.0f, 0, &gain, &gainHF );
		assert( approx( gain, 1.0f, 0.001f ) );
		assert( approx( gainHF, 1.0f, 0.001f ) );

		/* Underwater composition further attenuates without going out of bounds */
		SofiaOcc_CalcLowpassParams( 0.5f, 1.0f, 1, &gain, &gainHF );
		assert( gain >= 0.10f && gain <= 0.85f );
		assert( gainHF >= 0.05f && gainHF <= 0.35f );

		/* Fallback gain scale */
		assert( approx( SofiaOcc_CalcFallbackGainScale( 0.0f, 1.0f ), 1.0f, 0.001f ) );
		assert( approx( SofiaOcc_CalcFallbackGainScale( 1.0f, 1.0f ), SOFIA_OCC_FALLBACK_MIN_GAIN, 0.001f ) );
	}

	/* 6. Occlusion probe cache hit/miss, movement, TTL, and bmodel/entity invalidation */
	{
		float lpos[3] = { 100.0f, 200.0f, 0.0f };
		float spos[3] = { 300.0f, 200.0f, 0.0f };
		float lmoved[3] = { 120.0f, 200.0f, 0.0f };
		float smoved[3] = { 320.0f, 200.0f, 0.0f };

		/* Cache hit when stationary within TTL */
		assert( SofiaOcc_ShouldRetrace( 1, 5, 5, 1u, 1u, 1000, 900, 250, lpos, lpos, 144.0f, spos, spos, 144.0f ) == 0 );
		/* Cache miss on invalid cache, entity change, bmodel gen change, TTL expiry, or movement */
		assert( SofiaOcc_ShouldRetrace( 0, 5, 5, 1u, 1u, 1000, 900, 250, lpos, lpos, 144.0f, spos, spos, 144.0f ) == 1 );
		assert( SofiaOcc_ShouldRetrace( 1, 6, 5, 1u, 1u, 1000, 900, 250, lpos, lpos, 144.0f, spos, spos, 144.0f ) == 1 );
		assert( SofiaOcc_ShouldRetrace( 1, 5, 5, 2u, 1u, 1000, 900, 250, lpos, lpos, 144.0f, spos, spos, 144.0f ) == 1 );
		assert( SofiaOcc_ShouldRetrace( 1, 5, 5, 1u, 1u, 1200, 900, 250, lpos, lpos, 144.0f, spos, spos, 144.0f ) == 1 );
		assert( SofiaOcc_ShouldRetrace( 1, 5, 5, 1u, 1u, 1000, 900, 250, lmoved, lpos, 144.0f, spos, spos, 144.0f ) == 1 );
		assert( SofiaOcc_ShouldRetrace( 1, 5, 5, 1u, 1u, 1000, 900, 250, lpos, lpos, 144.0f, smoved, spos, 144.0f ) == 1 );
	}

	printf( "ALL OCCLUSION TESTS PASSED\n" );
	return 0;
}
