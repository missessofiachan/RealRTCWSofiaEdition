#include <assert.h>
#include <math.h>
#include <stdio.h>
#include "../code/sofia/client/snd_sofia_reverb_math.h"

static int approx( float a, float b, float eps ) {
	return fabsf( a - b ) <= eps;
}

int main( void ) {
	/* 1. Surface absorption weights */
	assert( SofiaRev_SurfaceAbsorption( SURF_CARPET ) > 0.80f );
	assert( SofiaRev_SurfaceAbsorption( SURF_SNOW ) > 0.80f );
	assert( SofiaRev_SurfaceAbsorption( SURF_GRASS ) > 0.70f );
	assert( SofiaRev_SurfaceAbsorption( SURF_WOOD ) >= 0.45f && SofiaRev_SurfaceAbsorption( SURF_WOOD ) <= 0.55f );
	assert( SofiaRev_SurfaceAbsorption( SURF_METAL ) < 0.25f );
	assert( SofiaRev_SurfaceAbsorption( 0 ) < 0.25f );

	/* 2. Dome probe reduction: outdoor vs bunker vs stone crypt */
	{
		sofiaRevProbe_t outdoor[SOFIA_REV_NUM_RAYS];
		sofiaRevProbe_t bunker[SOFIA_REV_NUM_RAYS];
		sofiaRevProbe_t crypt[SOFIA_REV_NUM_RAYS];
		int i;

		for ( i = 0; i < SOFIA_REV_NUM_RAYS; i++ ) {
			outdoor[i].hit = ( i < 2 );
			outdoor[i].isSky = ( i >= 2 );
			outdoor[i].dist = 1200.0f;
			outdoor[i].surfaceFlags = ( i < 2 ) ? SURF_GRASS : SURF_SKY;

			bunker[i].hit = 1;
			bunker[i].isSky = 0;
			bunker[i].dist = 120.0f;
			bunker[i].surfaceFlags = 0;

			crypt[i].hit = 1;
			crypt[i].isSky = 0;
			crypt[i].dist = 650.0f;
			crypt[i].surfaceFlags = 0;
		}

		sofiaRevEnv_t envOut = SofiaRev_ReduceDomeProbes( outdoor );
		sofiaRevEnv_t envBunk = SofiaRev_ReduceDomeProbes( bunker );
		sofiaRevEnv_t envCrypt = SofiaRev_ReduceDomeProbes( crypt );

		assert( envOut.skyRatio > 0.80f );
		assert( envBunk.skyRatio == 0.0f && envBunk.roomSize < 0.15f );
		assert( envCrypt.skyRatio == 0.0f && envCrypt.roomSize > 0.70f );

		sofiaRevParams_t pOut = SofiaRev_CalcParams( envOut, 0, 1.0f );
		sofiaRevParams_t pBunk = SofiaRev_CalcParams( envBunk, 0, 1.0f );
		sofiaRevParams_t pCrypt = SofiaRev_CalcParams( envCrypt, 0, 1.0f );

		assert( pOut.gain <= 0.06f );
		assert( pBunk.gain >= 0.14f && pBunk.gain <= 0.22f );
		assert( pCrypt.gain >= 0.22f && pCrypt.gain <= SOFIA_REV_MAX_WET_GAIN );
		assert( pCrypt.decayTime <= SOFIA_REV_MAX_DECAY );
		assert( pCrypt.gainHF <= SOFIA_REV_MAX_GAINHF );
		assert( pCrypt.decayHFRatio <= SOFIA_REV_MAX_DECAY_HFRATIO );
		assert( pCrypt.modulationDepth == 0.0f && pCrypt.echoDepth == 0.0f );
	}

	/* 3. Underwater override */
	{
		sofiaRevEnv_t any = { 0.5f, 0.5f, 0.5f };
		sofiaRevParams_t pWater = SofiaRev_CalcParams( any, 1, 1.0f );
		assert( approx( pWater.gainHF, 0.12f, 0.001f ) );
		assert( approx( pWater.decayTime, 0.45f, 0.001f ) );
	}

	/* 4. Slow exponential smoothing & NaN/zero-dt safety */
	{
		sofiaRevEnv_t a = { 0.0f, 0.0f, 0.2f };
		sofiaRevEnv_t b = { 1.0f, 1.0f, 0.8f };
		sofiaRevEnv_t step = SofiaRev_StepSmoothEnv( a, b, 0.10f );
		assert( step.skyRatio > 0.0f && step.skyRatio < 0.20f );
		assert( approx( SofiaRev_StepSmoothScalar( 0.5f, 1.0f, 0.0f ), 0.5f, 0.0001f ) );
		assert( approx( SofiaRev_StepSmoothScalar( 0.5f, 1.0f, NAN ), 0.5f, 0.0001f ) );
	}

	/* 5. Epsilon gating & occluded send-filter mapping */
	{
		sofiaRevEnv_t env = { 0.0f, 0.5f, 0.22f };
		sofiaRevParams_t p1 = SofiaRev_CalcParams( env, 0, 1.0f );
		sofiaRevParams_t p2 = p1;
		float sg = 0.0f, sghf = 0.0f;

		assert( SofiaRev_ParamsChanged( &p1, &p2, 0.004f ) == 0 );
		p2.gain += 0.01f;
		assert( SofiaRev_ParamsChanged( &p1, &p2, 0.004f ) == 1 );

		SofiaRev_CalcSendFilterParams( 0.25f, 0.0f, &sg, &sghf );
		assert( approx( sg, 0.25f, 0.001f ) );
		assert( approx( sghf, 1.0f, 0.001f ) );

		SofiaRev_CalcSendFilterParams( 1.0f, 1.0f, &sg, &sghf );
		assert( approx( sg, 0.55f, 0.001f ) );
		assert( approx( sghf, 0.10f, 0.001f ) );
	}

	/* 5. Reverb dome probe gating: stationary skip, subset on move/TTL, full on init/water/teleport */
	{
		float p0[3] = { 0.0f, 0.0f, 0.0f };
		float pSmall[3] = { 24.0f, 0.0f, 0.0f };
		float pTele[3] = { 512.0f, 0.0f, 0.0f };

		assert( SofiaRev_ShouldProbe( 1, 0, 0, 1000, 900, 500, p0, p0, 256.0f, 65536.0f ) == 0 );
		assert( SofiaRev_ShouldProbe( 1, 0, 0, 1000, 900, 500, pSmall, p0, 256.0f, 65536.0f ) == 1 );
		assert( SofiaRev_ShouldProbe( 1, 0, 0, 1500, 900, 500, p0, p0, 256.0f, 65536.0f ) == 1 );
		assert( SofiaRev_ShouldProbe( 0, 0, 0, 1000, 900, 500, p0, p0, 256.0f, 65536.0f ) == 2 );
		assert( SofiaRev_ShouldProbe( 1, 1, 0, 1000, 900, 500, p0, p0, 256.0f, 65536.0f ) == 2 );
		assert( SofiaRev_ShouldProbe( 1, 0, 0, 1000, 900, 500, pTele, p0, 256.0f, 65536.0f ) == 2 );
	}

	printf( "ALL REVERB TESTS PASSED\n" );
	return 0;
}
