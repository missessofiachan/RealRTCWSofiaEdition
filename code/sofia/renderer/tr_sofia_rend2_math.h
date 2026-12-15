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

#endif /* TR_SOFIA_REND2_MATH_H */
