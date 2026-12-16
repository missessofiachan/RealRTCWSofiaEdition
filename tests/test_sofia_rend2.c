#include <assert.h>
#include <math.h>
#include <stdio.h>
#include "../code/sofia/renderer/tr_sofia_rend2_math.h"
#include "../code/sofia/renderer/tr_sofia_vbo_math.h"

int main( void ) {
	/* 1. CSM light-space texel snapping preserves extent and aligns minBounds */
	{
		float minB[3] = { 0.0f, -123.45f, 67.89f };
		float maxB[3] = { 100.0f, 388.55f, 579.89f };
		float origW = maxB[1] - minB[1];
		float origH = maxB[2] - minB[2];

		SofiaRend2_SnapOrthoBounds( minB, maxB, 1024 );
		assert( fabsf( ( maxB[1] - minB[1] ) - origW ) < 0.01f );
		assert( fabsf( ( maxB[2] - minB[2] ) - origH ) < 0.01f );
		assert( fabsf( fmodf( minB[1], origW / 1024.0f ) ) < 0.001f );
	}

	/* 2. Auto-exposure clamping */
	assert( fabsf( SofiaRend2_ClampAutoExposure( -5.0f, -1.5f, 2.0f ) - ( -1.5f ) ) < 0.001f );
	assert( fabsf( SofiaRend2_ClampAutoExposure( 4.0f, -1.5f, 2.0f ) - 2.0f ) < 0.001f );
	assert( fabsf( SofiaRend2_ClampAutoExposure( 0.5f, -1.5f, 2.0f ) - 0.5f ) < 0.001f );
	assert( fabsf( SofiaRend2_ClampAutoExposure( NAN, -1.5f, 2.0f ) - ( -1.5f ) ) < 0.001f );

	/* 3. CSM entity culling & pshadow fade */
	assert( SofiaRend2_ShouldCullShadowEntity( 12.0f, 100.0f, 0 ) == 0 );
	assert( SofiaRend2_ShouldCullShadowEntity( 12.0f, 100.0f, 2 ) == 1 );
	assert( SofiaRend2_ShouldCullShadowEntity( 40.0f, 100.0f, 2 ) == 0 );
	assert( SofiaRend2_ShouldCullShadowEntity( 30.0f, 2500.0f * 2500.0f, 3 ) == 1 );
	assert( fabsf( SofiaRend2_CalcPshadowFade( 0.0f, 256.0f ) - 1.0f ) < 0.001f );
	assert( fabsf( SofiaRend2_CalcPshadowFade( 256.0f, 256.0f ) - 0.0f ) < 0.001f );

	/* 4. Bloom mip dims, soft particles, Schlick Fresnel, & fog sun inscatter */
	assert( SofiaRend2_CalcBloomMipDim( 1920, 0 ) == 960 );
	assert( SofiaRend2_CalcBloomMipDim( 1920, 3 ) == 120 );
	assert( SofiaRend2_CalcBloomMipDim( 8, 5 ) == 1 );
	assert( SofiaRend2_SoftParticleFade( 100.0f, 100.0f, 20.0f ) == 0.0f );
	assert( fabsf( SofiaRend2_SoftParticleFade( 120.0f, 100.0f, 20.0f ) - 1.0f ) < 0.001f );
	assert( fabsf( SofiaRend2_SchlickFresnel( 0.02f, 1.0f ) - 0.02f ) < 0.001f );
	assert( fabsf( SofiaRend2_SchlickFresnel( 0.02f, 0.0f ) - 1.0f ) < 0.001f );
	assert( SofiaRend2_FogSunInscatter( 1.0f, 0 ) == 0.0f );
	assert( fabsf( SofiaRend2_FogSunInscatter( 1.0f, 1 ) - 1.0f ) < 0.001f );

	/* 6. Distance-scaled detail culling */
	assert( SofiaVBO_ShouldCullDetailEntity( 10.0f, 1000.0f * 1000.0f, 24.0f, 90.0f ) == 1 );
	assert( SofiaVBO_ShouldCullDetailEntity( 10.0f, 500.0f * 500.0f, 24.0f, 90.0f ) == 0 );
	assert( SofiaVBO_ShouldCullDetailEntity( 40.0f, 5000.0f * 5000.0f, 24.0f, 90.0f ) == 0 );

	/* 7. Per-surface contact AO / shadow grounding */
	assert( fabsf( SofiaRend2_CalcContactAO( 0.0f, 0.0f, 1.0f ) - 1.0f ) < 1e-6f );
	{
		float aoCrevice = SofiaRend2_CalcContactAO( 1.0f, 0.0f, 1.0f );
		float aoLit = SofiaRend2_CalcContactAO( 0.2f, 0.8f, 0.0f );
		assert( aoCrevice >= 0.82f && aoCrevice < aoLit );
		assert( aoLit <= 1.0f );
	}

	printf( "ALL REND2 MATH TESTS PASSED\n" );
	return 0;
}
