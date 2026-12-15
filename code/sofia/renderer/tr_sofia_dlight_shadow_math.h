#ifndef TR_SOFIA_DLIGHT_SHADOW_MATH_H
#define TR_SOFIA_DLIGHT_SHADOW_MATH_H

#include <math.h>

#define SOFIA_MAX_SHADOW_DLIGHTS 2
#define SOFIA_DLIGHT_SHADOW_FACE_SIZE 256
#define SOFIA_DLIGHT_SHADOW_ZNEAR 10.0f

static inline float SofiaDlight_ScoreCandidate( float radius, float intensity, float distSq, int isPersistent ) {
	float base;
	if ( !( radius > 16.0f ) || !( intensity > 0.01f ) || !( distSq >= 0.0f ) ) {
		return 0.0f;
	}
	base = ( radius * intensity ) / ( distSq + 4096.0f );
	if ( isPersistent ) {
		base *= 1.35f;
	}
	return base;
}

static inline int SofiaDlight_SelectSlots(
	int numCandidates,
	const float *scores,
	const int *prevActiveIndices,
	int numPrevActive,
	int outIndices[SOFIA_MAX_SHADOW_DLIGHTS] ) {
	int selected = 0;
	int s, i;
	if ( !outIndices || !scores || numCandidates <= 0 ) {
		return 0;
	}
	for ( s = 0; s < SOFIA_MAX_SHADOW_DLIGHTS; s++ ) {
		int bestIdx = -1;
		float bestScore = 0.0f;
		for ( i = 0; i < numCandidates; i++ ) {
			float sc = scores[i];
			int k, already = 0;
			for ( k = 0; k < selected; k++ ) {
				if ( outIndices[k] == i ) {
					already = 1;
					break;
				}
			}
			if ( already || sc <= 0.0f ) {
				continue;
			}
			/* 1.20x hysteresis bonus for previously active shadowed dlights */
			for ( k = 0; k < numPrevActive; k++ ) {
				if ( prevActiveIndices && prevActiveIndices[k] == i ) {
					sc *= 1.20f;
					break;
				}
			}
			if ( sc > bestScore ) {
				bestScore = sc;
				bestIdx = i;
			}
		}
		if ( bestIdx < 0 ) {
			break;
		}
		outIndices[selected++] = bestIdx;
	}
	return selected;
}

static inline int SofiaDlight_FaceVisible( const float lightPos[3], float radius, const float camPos[3], const float camFwd[3], int faceIdx ) {
	static const float faceDirs[6][3] = {
		{ 1.0f, 0.0f, 0.0f }, { -1.0f, 0.0f, 0.0f }, { 0.0f, 1.0f, 0.0f }, { 0.0f, -1.0f, 0.0f }, { 0.0f, 0.0f, 1.0f }, { 0.0f, 0.0f, -1.0f } };
	float toLight[3], d;
	if ( !lightPos || !camPos || !camFwd || faceIdx < 0 || faceIdx >= 6 || radius <= 0.0f ) {
		return 0;
	}
	toLight[0] = lightPos[0] - camPos[0];
	toLight[1] = lightPos[1] - camPos[1];
	toLight[2] = lightPos[2] - camPos[2];
	d = toLight[0] * camFwd[0] + toLight[1] * camFwd[1] + toLight[2] * camFwd[2];
	if ( d < -radius ) {
		return 0;
	}
	/* Keep faces that point toward or across the camera hemisphere */
	(void)faceDirs;
	return 1;
}

static inline float SofiaDlight_LinearDepthCompare( float fragDist, float lightRadius, float sampledDepth01, float bias ) {
	float normDist;
	if ( lightRadius <= 0.0f ) {
		return 1.0f;
	}
	normDist = fragDist / lightRadius;
	return ( normDist - bias <= sampledDepth01 ) ? 1.0f : 0.0f;
}

static inline float SofiaDlight_WindowedInvSqAtten( float dist, float radius, float k ) {
	float dNorm, d2, w;
	if ( radius <= 0.0f || dist >= radius ) {
		return 0.0f;
	}
	if ( dist <= 0.0f ) {
		return 1.0f;
	}
	dNorm = dist / radius;
	d2 = dNorm * dNorm;
	w = 1.0f - ( d2 * d2 );
	if ( w <= 0.0f ) {
		return 0.0f;
	}
	return ( w * w ) / ( d2 * k + 1.0f );
}

static inline float SofiaDlight_SmoothFlicker( float prevVal, float targetVal, float dt, int isTransient ) {
	float alpha;
	if ( isTransient || !( dt > 0.0f ) ) {
		return targetVal;
	}
	if ( dt > 0.1f ) {
		dt = 0.1f;
	}
	// shortcut: 80ms tau for persistent torch flicker smoothing, upgrade if per-light class is exposed
	alpha = 1.0f - expf( -dt / 0.08f );
	return prevVal + ( targetVal - prevVal ) * alpha;
}

static inline void SofiaDlight_ClampClearanceOffset( const float rawOffset[3], float maxOffset, float outOffset[3] ) {
	float lenSq, scale;
	if ( !outOffset ) {
		return;
	}
	if ( !rawOffset || maxOffset <= 0.0f ) {
		outOffset[0] = outOffset[1] = outOffset[2] = 0.0f;
		return;
	}
	lenSq = rawOffset[0] * rawOffset[0] + rawOffset[1] * rawOffset[1] + rawOffset[2] * rawOffset[2];
	if ( lenSq <= maxOffset * maxOffset ) {
		outOffset[0] = rawOffset[0];
		outOffset[1] = rawOffset[1];
		outOffset[2] = rawOffset[2];
		return;
	}
	scale = maxOffset / sqrtf( lenSq );
	outOffset[0] = rawOffset[0] * scale;
	outOffset[1] = rawOffset[1] * scale;
	outOffset[2] = rawOffset[2] * scale;
}

#endif /* TR_SOFIA_DLIGHT_SHADOW_MATH_H */
