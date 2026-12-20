#ifndef G_SOFIA_ACOUSTIC_PATH_MATH_H
#define G_SOFIA_ACOUSTIC_PATH_MATH_H

#include "../client/snd_sofia_occlusion_math.h"
#include "../client/snd_sofia_acoustics_math.h"

#define SOFIA_ACOUSTIC_PROBE_OFFSET 40.0f
#define SOFIA_ACOUSTIC_MAX_SHIFT 96.0f

typedef enum {
	SOFIA_ACOUSTIC_CLEAR = 0,
	SOFIA_ACOUSTIC_DIFFRACTED = 1,
	SOFIA_ACOUSTIC_OCCLUDED = 2
} sofiaAcousticPathType_t;

typedef struct {
	sofiaAcousticPathType_t type;
	float occlusion;
	float apparentPos[3];
	float incomingDir[3];
} sofiaAcousticPath_t;

/* Caller-provided trace callback: returns 1 if hit (filling outFraction and outSurfFlags), 0 if clear. */
typedef int ( *sofiaAcousticTraceFn_t )( const float start[3], const float end[3], int passEntNum, float *outFraction, int *outSurfFlags, void *ctx );

static inline int SofiaAcoustic_Vec3IsFinite( const float v[3] ) {
	return ( v && SofiaAudio_IsFinite( v[0] ) && SofiaAudio_IsFinite( v[1] ) && SofiaAudio_IsFinite( v[2] ) ) ? 1 : 0;
}

static inline void SofiaAcoustic_EvalPath(
	const float sourcePos[3],
	const float listenerPos[3],
	int passEntNum,
	sofiaAcousticTraceFn_t traceFn,
	void *traceCtx,
	sofiaAcousticPath_t *outPath ) {
	float dir[3], right[3], up[3], target[3], diffOffset[3];
	float distSq, dist, offsetDist;
	float frac = 1.0f;
	int surfFlags = 0;
	float probeHits[SOFIA_OCC_NUM_PROBES];
	float probePos[4][3];
	float probeClear[4];
	int i;

	if ( !outPath ) {
		return;
	}
	outPath->type = SOFIA_ACOUSTIC_CLEAR;
	outPath->occlusion = 0.0f;
	outPath->apparentPos[0] = 0.0f;
	outPath->apparentPos[1] = 0.0f;
	outPath->apparentPos[2] = 0.0f;
	outPath->incomingDir[0] = 1.0f;
	outPath->incomingDir[1] = 0.0f;
	outPath->incomingDir[2] = 0.0f;

	if ( !SofiaAcoustic_Vec3IsFinite( sourcePos ) || !SofiaAcoustic_Vec3IsFinite( listenerPos ) ) {
		return;
	}

	outPath->apparentPos[0] = sourcePos[0];
	outPath->apparentPos[1] = sourcePos[1];
	outPath->apparentPos[2] = sourcePos[2];

	dir[0] = sourcePos[0] - listenerPos[0];
	dir[1] = sourcePos[1] - listenerPos[1];
	dir[2] = sourcePos[2] - listenerPos[2];
	distSq = dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2];
	if ( distSq <= 0.0001f ) {
		return;
	}
	dist = sqrtf( distSq );
	dir[0] /= dist;
	dir[1] /= dist;
	dir[2] /= dist;
	outPath->incomingDir[0] = dir[0];
	outPath->incomingDir[1] = dir[1];
	outPath->incomingDir[2] = dir[2];

	if ( !traceFn ) {
		return;
	}

	// shortcut: 1-ray early-out on clear LOS, upgrade to 5-ray if partial-cover grazing matters
	if ( !traceFn( listenerPos, sourcePos, passEntNum, &frac, &surfFlags, traceCtx ) || frac >= 1.0f ) {
		return;
	}

	probeHits[0] = SofiaOcc_MaterialWeight( surfFlags );

	/* Build orthonormal basis around listener->source direction */
	if ( fabsf( dir[2] ) < 0.9f ) {
		right[0] = -dir[1];
		right[1] = dir[0];
		right[2] = 0.0f;
	} else {
		right[0] = 1.0f;
		right[1] = 0.0f;
		right[2] = 0.0f;
	}
	{
		float rLen = sqrtf( right[0] * right[0] + right[1] * right[1] + right[2] * right[2] );
		if ( rLen > 0.0001f ) {
			right[0] /= rLen;
			right[1] /= rLen;
			right[2] /= rLen;
		}
	}
	up[0] = dir[1] * right[2] - dir[2] * right[1];
	up[1] = dir[2] * right[0] - dir[0] * right[2];
	up[2] = dir[0] * right[1] - dir[1] * right[0];

	offsetDist = ( dist < 64.0f ) ? ( SOFIA_ACOUSTIC_PROBE_OFFSET * ( dist / 64.0f ) ) : SOFIA_ACOUSTIC_PROBE_OFFSET;

	for ( i = 0; i < 4; i++ ) {
		float sign = ( i % 2 == 0 ) ? 1.0f : -1.0f;
		const float *axis = ( i < 2 ) ? right : up;
		float pFrac = 1.0f;
		int pSurf = 0;

		target[0] = sourcePos[0] + axis[0] * offsetDist * sign;
		target[1] = sourcePos[1] + axis[1] * offsetDist * sign;
		target[2] = sourcePos[2] + axis[2] * offsetDist * sign;

		probePos[i][0] = target[0];
		probePos[i][1] = target[1];
		probePos[i][2] = target[2];

		if ( traceFn( listenerPos, target, passEntNum, &pFrac, &pSurf, traceCtx ) && pFrac < 1.0f ) {
			probeHits[i + 1] = SofiaOcc_MaterialWeight( pSurf );
		} else {
			probeHits[i + 1] = 0.0f;
		}
		probeClear[i] = 1.0f - probeHits[i + 1];
	}

	outPath->occlusion = SofiaOcc_AggregateProbes( probeHits );
	SofiaAudio_CalcDiffractionOffset( sourcePos, 1, probePos, probeClear, SOFIA_ACOUSTIC_MAX_SHIFT, diffOffset );

	if ( diffOffset[0] * diffOffset[0] + diffOffset[1] * diffOffset[1] + diffOffset[2] * diffOffset[2] > 1.0f ) {
		float aDir[3], aLenSq;
		outPath->type = SOFIA_ACOUSTIC_DIFFRACTED;
		outPath->apparentPos[0] = sourcePos[0] + diffOffset[0];
		outPath->apparentPos[1] = sourcePos[1] + diffOffset[1];
		outPath->apparentPos[2] = sourcePos[2] + diffOffset[2];

		aDir[0] = outPath->apparentPos[0] - listenerPos[0];
		aDir[1] = outPath->apparentPos[1] - listenerPos[1];
		aDir[2] = outPath->apparentPos[2] - listenerPos[2];
		aLenSq = aDir[0] * aDir[0] + aDir[1] * aDir[1] + aDir[2] * aDir[2];
		if ( aLenSq > 0.0001f ) {
			float aLen = sqrtf( aLenSq );
			outPath->incomingDir[0] = aDir[0] / aLen;
			outPath->incomingDir[1] = aDir[1] / aLen;
			outPath->incomingDir[2] = aDir[2] / aLen;
		}
	} else {
		outPath->type = SOFIA_ACOUSTIC_OCCLUDED;
	}
}

static inline float SofiaAcoustic_ScaleHearingRadius( float clearRadius, const sofiaAcousticPath_t *path ) {
	float occ;
	if ( clearRadius <= 0.0f || !path ) {
		return clearRadius > 0.0f ? clearRadius : 0.0f;
	}
	if ( path->type == SOFIA_ACOUSTIC_CLEAR ) {
		return clearRadius;
	}
	occ = SofiaOcc_Clamp01( path->occlusion );
	if ( path->type == SOFIA_ACOUSTIC_DIFFRACTED ) {
		return clearRadius * SofiaOcc_Clamp( 1.0f - 0.30f * occ, 0.55f, 1.0f );
	}
	return clearRadius * SofiaOcc_Clamp( 1.0f - 0.55f * occ, 0.30f, 1.0f );
}

static inline float SofiaAcoustic_ScaleSuspicionBump( float baseBump, const sofiaAcousticPath_t *path ) {
	float occ;
	if ( baseBump <= 0.0f || !path ) {
		return baseBump > 0.0f ? baseBump : 0.0f;
	}
	if ( path->type == SOFIA_ACOUSTIC_CLEAR ) {
		return baseBump;
	}
	occ = SofiaOcc_Clamp01( path->occlusion );
	if ( path->type == SOFIA_ACOUSTIC_DIFFRACTED ) {
		return baseBump * SofiaOcc_Clamp( 1.0f - 0.35f * occ, 0.50f, 1.0f );
	}
	return baseBump * SofiaOcc_Clamp( 1.0f - 0.65f * occ, 0.25f, 1.0f );
}

static inline float SofiaAcoustic_LureRadiusForSurface( int surfFlags, float baseRadius ) {
	if ( baseRadius <= 0.0f ) {
		return 0.0f;
	}
	/* SURF_METAL (0x1000) rings loudest; stone/ceramic carry medium; soft surfaces dampen */
	if ( surfFlags & 0x1000 ) {
		return baseRadius * 1.35f;
	}
	if ( surfFlags & 0x2000 ) { /* SURF_FLESH / soft */
		return baseRadius * 0.45f;
	}
	return baseRadius;
}

#endif /* G_SOFIA_ACOUSTIC_PATH_MATH_H */
