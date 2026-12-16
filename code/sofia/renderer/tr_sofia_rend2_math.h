#ifndef TR_SOFIA_REND2_MATH_H
#define TR_SOFIA_REND2_MATH_H

#include <math.h>

static inline void SofiaRend2_SnapOrthoBounds( float minBounds[3], float maxBounds[3], int shadowMapSize ) {
	float extentX, extentY, texelX, texelY;
	if ( !minBounds || !maxBounds || shadowMapSize <= 0 ) {
		return;
	}
	extentX = maxBounds[1] - minBounds[1];
	extentY = maxBounds[2] - minBounds[2];
	if ( extentX <= 0.001f || extentY <= 0.001f ) {
		return;
	}
	texelX = extentX / (float)shadowMapSize;
	texelY = extentY / (float)shadowMapSize;
	minBounds[1] = floorf( minBounds[1] / texelX ) * texelX;
	maxBounds[1] = minBounds[1] + extentX;
	minBounds[2] = floorf( minBounds[2] / texelY ) * texelY;
	maxBounds[2] = minBounds[2] + extentY;
}

static inline float SofiaRend2_ClampAutoExposure( float ev, float minEv, float maxEv ) {
	if ( !( ev >= minEv ) ) {
		return minEv;
	}
	if ( ev > maxEv ) {
		return maxEv;
	}
	return ev;
}

static inline int SofiaRend2_ShouldCullShadowEntity( float radius, float distSq, int cascadeLevel ) {
	if ( cascadeLevel >= 2 && radius > 0.0f && radius < 20.0f ) {
		return 1;
	}
	if ( cascadeLevel >= 3 && distSq > ( 2400.0f * 2400.0f ) && radius < 36.0f ) {
		return 1;
	}
	return 0;
}

static inline float SofiaRend2_CalcPshadowFade( float dist, float maxDist ) {
	float t;
	if ( maxDist <= 0.0f || dist >= maxDist ) {
		return 0.0f;
	}
	if ( dist <= 0.0f ) {
		return 1.0f;
	}
	t = dist / maxDist;
	return 1.0f - ( t * t );
}

static inline int SofiaRend2_CalcBloomMipDim( int baseDim, int mipLevel ) {
	int dim = baseDim >> ( mipLevel + 1 );
	return ( dim < 1 ) ? 1 : dim;
}

static inline float SofiaRend2_CalcContactAO( float ambientLum, float directedLum, float lightDirZ ) {
	float total = ambientLum + directedLum;
	float crevice;
	float overhead;
	float occ;
	float ao;

	if ( !( total > 1e-4f ) ) {
		return 1.0f;
	}
	crevice = 1.0f - ( directedLum / total );
	if ( crevice < 0.0f ) {
		crevice = 0.0f;
	} else if ( crevice > 1.0f ) {
		crevice = 1.0f;
	}
	overhead = ( lightDirZ > 0.0f ) ? ( lightDirZ > 1.0f ? 1.0f : lightDirZ ) : 0.0f;
	occ = 0.12f * crevice + 0.06f * overhead;
	ao = 1.0f - occ;
	return ( ao < 0.82f ) ? 0.82f : ( ao > 1.0f ? 1.0f : ao );
}

static inline float SofiaRend2_SoftParticleFade( float sceneZ, float fragZ, float fadeRange ) {
	float dz, t;
	if ( fadeRange <= 0.0f ) {
		return 1.0f;
	}
	dz = sceneZ - fragZ;
	if ( dz <= 0.0f ) {
		return 0.0f;
	}
	if ( dz >= fadeRange ) {
		return 1.0f;
	}
	t = dz / fadeRange;
	return t * t * ( 3.0f - 2.0f * t );
}

static inline float SofiaRend2_SchlickFresnel( float f0, float cosTheta ) {
	float c = ( cosTheta < 0.0f ) ? 0.0f : ( ( cosTheta > 1.0f ) ? 1.0f : cosTheta );
	float omc = 1.0f - c;
	float omc2 = omc * omc;
	return f0 + ( 1.0f - f0 ) * ( omc2 * omc2 * omc );
}

static inline float SofiaRend2_FogSunInscatter( float viewDotSun, int hasSun ) {
	float d, d2;
	if ( !hasSun || viewDotSun <= 0.0f ) {
		return 0.0f;
	}
	d = ( viewDotSun > 1.0f ) ? 1.0f : viewDotSun;
	d2 = d * d;
	return d2 * d2 * d2;
}

#endif /* TR_SOFIA_REND2_MATH_H */
