#include <assert.h>
#include <math.h>
#include <stdio.h>
#include "../code/sofia/game/g_sofia_acoustic_path_math.h"

typedef struct {
	int doorClosed;
	int surfFlags;
} testWorld_t;

static int TraceClear( const float start[3], const float end[3], int passEntNum, float *outFraction, int *outSurfFlags, void *ctx ) {
	(void)start;
	(void)end;
	(void)passEntNum;
	(void)ctx;
	*outFraction = 1.0f;
	*outSurfFlags = 0;
	return 0;
}

/* Wall at x=0; doorway open for y > 20 when doorClosed == 0 */
static int TraceDoorway( const float start[3], const float end[3], int passEntNum, float *outFraction, int *outSurfFlags, void *ctx ) {
	const testWorld_t *w = (const testWorld_t *)ctx;
	(void)start;
	(void)passEntNum;
	if ( !w->doorClosed && end[1] > 20.0f ) {
		*outFraction = 1.0f;
		*outSurfFlags = 0;
		return 0;
	}
	*outFraction = 0.5f;
	*outSurfFlags = w->surfFlags;
	return 1;
}

static int TraceSolidAll( const float start[3], const float end[3], int passEntNum, float *outFraction, int *outSurfFlags, void *ctx ) {
	const testWorld_t *w = (const testWorld_t *)ctx;
	(void)start;
	(void)end;
	(void)passEntNum;
	*outFraction = 0.5f;
	*outSurfFlags = w->surfFlags;
	return 1;
}

int main( void ) {
	float src[3] = { 100.0f, 0.0f, 0.0f };
	float dst[3] = { -100.0f, 0.0f, 0.0f };
	sofiaAcousticPath_t path;

	/* 1. Clear LOS */
	SofiaAcoustic_EvalPath( src, dst, 0, TraceClear, NULL, &path );
	assert( path.type == SOFIA_ACOUSTIC_CLEAR );
	assert( path.occlusion == 0.0f );
	assert( fabsf( path.apparentPos[0] - 100.0f ) < 0.01f );
	assert( fabsf( path.incomingDir[0] - 1.0f ) < 0.01f );
	assert( fabsf( SofiaAcoustic_ScaleHearingRadius( 900.0f, &path ) - 900.0f ) < 0.01f );
	assert( fabsf( SofiaAcoustic_ScaleSuspicionBump( 0.35f, &path ) - 0.35f ) < 0.001f );

	/* 2. Open doorway diffraction: apparentPos & incomingDir shift toward y > 0 doorway */
	{
		testWorld_t w = { 0, 0 };
		SofiaAcoustic_EvalPath( src, dst, 0, TraceDoorway, &w, &path );
		assert( path.type == SOFIA_ACOUSTIC_DIFFRACTED );
		assert( path.occlusion > 0.0f && path.occlusion < 1.0f );
		assert( path.apparentPos[1] > 10.0f );
		assert( path.incomingDir[1] > 0.05f );
		assert( SofiaAcoustic_ScaleHearingRadius( 900.0f, &path ) < 900.0f );
		assert( SofiaAcoustic_ScaleHearingRadius( 900.0f, &path ) >= 900.0f * 0.55f );

		/* 3. Closed door transitions from diffracted to occluded */
		w.doorClosed = 1;
		SofiaAcoustic_EvalPath( src, dst, 0, TraceDoorway, &w, &path );
		assert( path.type == SOFIA_ACOUSTIC_OCCLUDED );
		assert( fabsf( path.apparentPos[1] ) < 0.01f );
	}

	/* 4. Material-aware heavy occlusion (glass < stone) */
	{
		testWorld_t wGlass = { 1, SURF_GLASS };
		testWorld_t wStone = { 1, 0 };
		sofiaAcousticPath_t pGlass, pStone;

		SofiaAcoustic_EvalPath( src, dst, 0, TraceSolidAll, &wGlass, &pGlass );
		SofiaAcoustic_EvalPath( src, dst, 0, TraceSolidAll, &wStone, &pStone );
		assert( pGlass.type == SOFIA_ACOUSTIC_OCCLUDED );
		assert( pStone.type == SOFIA_ACOUSTIC_OCCLUDED );
		assert( pGlass.occlusion < pStone.occlusion );
		assert( SofiaAcoustic_ScaleHearingRadius( 900.0f, &pGlass ) > SofiaAcoustic_ScaleHearingRadius( 900.0f, &pStone ) );
		assert( SofiaAcoustic_ScaleSuspicionBump( 0.35f, &pStone ) < 0.20f );
	}

	/* 5. Degenerate zero-distance & NaN guards */
	{
		float nanPos[3] = { NAN, 0.0f, 0.0f };
		SofiaAcoustic_EvalPath( src, src, 0, TraceClear, NULL, &path );
		assert( path.type == SOFIA_ACOUSTIC_CLEAR );
		SofiaAcoustic_EvalPath( nanPos, dst, 0, TraceClear, NULL, &path );
		assert( path.type == SOFIA_ACOUSTIC_CLEAR );
		assert( SofiaAudio_IsFinite( path.incomingDir[0] ) );
	}

	printf( "ALL ACOUSTIC PATH TESTS PASSED\n" );
	return 0;
}
