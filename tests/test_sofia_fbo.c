#include <assert.h>
#include <math.h>
#include <stdio.h>
#include "../code/sofia/renderer/tr_sofia_fbo_math.h"

static int approx( float a, float b, float eps ) {
	return fabsf( a - b ) <= eps;
}

int main( void ) {
	/* 1. Clamping & NaN/Inf safety */
	assert( approx( SofiaFBO_Clamp01( NAN ), 0.0f, 0.0001f ) );
	assert( approx( SofiaFBO_Clamp01( INFINITY ), 0.0f, 0.0001f ) );
	assert( approx( SofiaFBO_Clamp01( -0.5f ), 0.0f, 0.0001f ) );
	assert( approx( SofiaFBO_Clamp01( 2.0f ), 1.0f, 0.0001f ) );

	/* 2. MSAA sample clamping */
	assert( SofiaFBO_ClampSamples( 0, 8 ) == 0 );
	assert( SofiaFBO_ClampSamples( 1, 8 ) == 0 );
	assert( SofiaFBO_ClampSamples( 3, 8 ) == 2 );
	assert( SofiaFBO_ClampSamples( 4, 8 ) == 4 );
	assert( SofiaFBO_ClampSamples( 16, 8 ) == 8 );
	assert( SofiaFBO_ClampSamples( 8, 1 ) == 0 );

	/* 3. Reinhard tone mapping & gamma */
	{
		sofiaRgb_t hdr = { 2.0f, 1.0f, 0.0f };
		sofiaRgb_t tm = SofiaFBO_TonemapReinhard( hdr, 1.0f );
		sofiaRgb_t pres = SofiaFBO_PresentRgb( hdr, 1.0f, 2.2f );

		assert( approx( tm.r, 2.0f / 3.0f, 0.001f ) );
		assert( approx( tm.g, 0.5f, 0.001f ) );
		assert( approx( tm.b, 0.0f, 0.001f ) );
		assert( pres.r > tm.r && pres.r <= 1.0f );
		assert( pres.g > tm.g && pres.g <= 1.0f );
		assert( approx( SofiaFBO_ApplyGamma( NAN, 2.2f ), 0.0f, 0.0001f ) );
	}

	/* 4. Bloom threshold extraction */
	assert( approx( SofiaFBO_BloomExtract( 0.5f, 1.0f, 0.2f ), 0.0f, 0.0001f ) );
	assert( SofiaFBO_BloomExtract( 1.0f, 1.0f, 0.2f ) > 0.0f );
	assert( approx( SofiaFBO_BloomExtract( 1.5f, 1.0f, 0.2f ), 0.5f, 0.0001f ) );
	assert( approx( SofiaFBO_BloomExtract( NAN, 1.0f, 0.2f ), 0.0f, 0.0001f ) );

	printf( "ALL FBO TESTS PASSED\n" );
	return 0;
}
