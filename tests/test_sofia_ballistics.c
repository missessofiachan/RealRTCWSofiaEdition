#include <assert.h>
#include <math.h>
#include <stdio.h>
#include "../code/sofia/game/g_sofia_ballistics_math.h"

int main( void ) {
	/* 1. Weapon profile split */
	sofiaBallisticProfile_t pSmg = SofiaBallistics_GetProfile( 0, 0, 0, 0, 0 );
	sofiaBallisticProfile_t pRifle = SofiaBallistics_GetProfile( 0, 0, 1, 0, 0 );
	sofiaBallisticProfile_t pHeavy = SofiaBallistics_GetProfile( 0, 1, 0, 0, 0 );
	sofiaBallisticProfile_t pPump = SofiaBallistics_GetProfile( 0, 0, 0, 1, 1 );
	sofiaBallisticProfile_t pAuto = SofiaBallistics_GetProfile( 0, 0, 0, 1, 0 );
	assert( pSmg.isBallistic == 0 );
	assert( pRifle.isBallistic == 1 && pRifle.muzzleSpeed > pHeavy.muzzleSpeed );
	assert( pHeavy.isBallistic == 1 && pHeavy.gravityScale > pRifle.gravityScale );
	assert( pPump.isBallistic == 1 && pPump.muzzleSpeed > pAuto.muzzleSpeed );
	assert( pAuto.isBallistic == 1 && pAuto.dragCoeff > pRifle.dragCoeff );

	/* 2. Gravity drop & drag integration */
	{
		float pos[3] = { 0.0f, 0.0f, 100.0f };
		float vel[3] = { 10000.0f, 0.0f, 0.0f };
		float next[3];
		SofiaBallistics_Step( pos, vel, 0.05f, 800.0f, 0.5f, 0.10f, next );
		assert( next[0] > 0.0f );
		assert( next[2] < 100.0f );
		assert( vel[0] < 10000.0f );
		assert( vel[2] < 0.0f );
	}

	/* 3. Muzzle-to-sightline convergence & close-range fallback */
	{
		float muzzle[3] = { 10.0f, -5.0f, 50.0f };
		float aimFar[3] = { 1000.0f, 0.0f, 50.0f };
		float aimClose[3] = { 11.0f, -5.0f, 50.0f };
		float fwd[3] = { 1.0f, 0.0f, 0.0f };
		float dir[3];

		SofiaBallistics_ConvergeDir( muzzle, aimFar, fwd, dir );
		assert( dir[0] > 0.99f && dir[1] > 0.0f );
		SofiaBallistics_ConvergeDir( muzzle, aimClose, fwd, dir );
		assert( fabsf( dir[0] - 1.0f ) < 0.001f && fabsf( dir[1] ) < 0.001f );
	}

	/* 4. Shotgun pellet spread & NaN guard */
	{
		float fwd[3] = { 1.0f, 0.0f, 0.0f };
		float right[3] = { 0.0f, 1.0f, 0.0f };
		float up[3] = { 0.0f, 0.0f, 1.0f };
		float out[3];
		SofiaBallistics_ApplyPelletSpread( fwd, right, up, 0.08f, 0.5f, -0.5f, out );
		assert( out[0] > 0.99f && out[1] > 0.0f && out[2] < 0.0f );
		SofiaBallistics_ApplyPelletSpread( fwd, right, up, NAN, 0.5f, 0.5f, out );
		assert( fabsf( out[0] - 1.0f ) < 0.001f );
	}

	printf( "ALL BALLISTICS TESTS PASSED\n" );
	return 0;
}
