#ifndef SND_SOFIA_ACOUSTICS_MATH_H
#define SND_SOFIA_ACOUSTICS_MATH_H

#include <math.h>
#include <stdint.h>

typedef enum {
	SOFIA_SND_ROLE_LOCKED = 0, /* UI, music, cutscenes, unknown */
	SOFIA_SND_ROLE_GUNFIRE,
	SOFIA_SND_ROLE_IMPACT,
	SOFIA_SND_ROLE_FOLEY, /* Footsteps, reloads, shells, debris */
	SOFIA_SND_ROLE_EXPLOSION,
	SOFIA_SND_ROLE_AMBIENT, /* Fires, water, generators, wind loops */
	SOFIA_SND_ROLE_VOICE    /* Spatialized dialogue / AI callouts (pitch-locked) */
} sofiaSoundRole_t;

typedef struct {
	float intensity; /* [0.0, 1.0] current blast concussion level */
	float mixDuck;   /* [0.0, 1.0] lightweight sidechain duck for ambient beds */
} sofiaConcussionState_t;

/* ---- Core Safe Math ---- */

static inline int SofiaAudio_IsFinite( float v ) {
	return isfinite( v ) ? 1 : 0;
}

static inline float SofiaAudio_Clamp( float v, float lo, float hi ) {
	if ( !SofiaAudio_IsFinite( v ) ) {
		return lo;
	}
	if ( v < lo ) {
		return lo;
	}
	if ( v > hi ) {
		return hi;
	}
	return v;
}

static inline float SofiaAudio_Clamp01( float v ) {
	return SofiaAudio_Clamp( v, 0.0f, 1.0f );
}

static inline float SofiaAudio_SourceAudibility( float gain, float distance, float reference, float rolloff ) {
	if ( reference <= 0.0f || distance <= reference || rolloff <= 0.0f ) {
		return gain;
	}
	return gain * reference / ( reference + rolloff * ( distance - reference ) );
}

static inline float SofiaAudio_ExpAlpha( float dt, float tau ) {
	if ( !SofiaAudio_IsFinite( dt ) || dt <= 0.0f ) {
		return 0.0f;
	}
	if ( !SofiaAudio_IsFinite( tau ) || tau <= 0.0001f ) {
		return 1.0f;
	}
	return SofiaAudio_Clamp01( 1.0f - expf( -dt / tau ) );
}

/* ---- 1. Distance Air Absorption ---- */

static inline float SofiaAudio_AirAbsorptionGainHF( float dist, float startDist, float maxDist, float minGainHF ) {
	float t;
	float smooth;
	float floorHF = SofiaAudio_Clamp( minGainHF, 0.10f, 1.0f );

	if ( !SofiaAudio_IsFinite( dist ) || dist <= startDist || maxDist <= startDist ) {
		return 1.0f;
	}
	t = SofiaAudio_Clamp01( ( dist - startDist ) / ( maxDist - startDist ) );
	/* Smoothstep curve keeps mid-range clear and rolls off gracefully at long range */
	smooth = t * t * ( 3.0f - 2.0f * t );
	return SofiaAudio_Clamp( 1.0f - smooth * ( 1.0f - floorHF ), floorHF, 1.0f );
}

static inline float SofiaAudio_CombineGainHF( float occlusionHF, float airHF, float concussionHF ) {
	float o = SofiaAudio_Clamp( occlusionHF, 0.05f, 1.0f );
	float a = SofiaAudio_Clamp( airHF, 0.10f, 1.0f );
	float c = SofiaAudio_Clamp( concussionHF, 0.15f, 1.0f );
	return SofiaAudio_Clamp( o * a * c, 0.05f, 1.0f );
}

/* ---- 2. Doorway & Corner Diffraction ---- */

static inline void SofiaAudio_CalcDiffractionOffset(
	const float srcPos[3],
	int centerBlocked,
	const float probePos[4][3],
	const float probeClear[4],
	float maxShift,
	float outOffset[3] ) {
	float sumX = 0.0f, sumY = 0.0f, sumZ = 0.0f;
	float weightSum = 0.0f;
	float lenSq, len, scale;
	int i;

	if ( !outOffset ) {
		return;
	}
	outOffset[0] = 0.0f;
	outOffset[1] = 0.0f;
	outOffset[2] = 0.0f;

	if ( !centerBlocked || !srcPos || !probePos || !probeClear ||
		 !SofiaAudio_IsFinite( maxShift ) || maxShift <= 0.0f ) {
		return;
	}

	for ( i = 0; i < 4; i++ ) {
		float w = SofiaAudio_Clamp01( probeClear[i] );
		if ( w > 0.01f ) {
			float dx = probePos[i][0] - srcPos[0];
			float dy = probePos[i][1] - srcPos[1];
			float dz = probePos[i][2] - srcPos[2];
			if ( SofiaAudio_IsFinite( dx ) && SofiaAudio_IsFinite( dy ) && SofiaAudio_IsFinite( dz ) ) {
				sumX += dx * w;
				sumY += dy * w;
				sumZ += dz * w;
				weightSum += w;
			}
		}
	}

	if ( weightSum <= 0.01f ) {
		return;
	}

	sumX /= weightSum;
	sumY /= weightSum;
	sumZ /= weightSum;

	lenSq = sumX * sumX + sumY * sumY + sumZ * sumZ;
	if ( lenSq <= 0.0001f ) {
		return;
	}
	len = sqrtf( lenSq );
	scale = ( len > maxShift ) ? ( maxShift / len ) : 1.0f;

	outOffset[0] = sumX * scale;
	outOffset[1] = sumY * scale;
	outOffset[2] = sumZ * scale;
}

static inline void SofiaAudio_SmoothOffset3( float cur[3], const float target[3], float dt, float tau ) {
	float a;
	int i;
	if ( !cur || !target ) {
		return;
	}
	a = SofiaAudio_ExpAlpha( dt, tau );
	for ( i = 0; i < 3; i++ ) {
		float c = SofiaAudio_IsFinite( cur[i] ) ? cur[i] : 0.0f;
		float t = SofiaAudio_IsFinite( target[i] ) ? target[i] : 0.0f;
		cur[i] = c + ( t - c ) * a;
	}
}

/* ---- 3. Anti-Repetition Pitch & Gain Micro-Variation ---- */

static inline uint32_t SofiaAudio_Hash32( uint32_t x ) {
	x ^= x >> 16;
	x *= 0x7feb352du;
	x ^= x >> 15;
	x *= 0x846ca68bu;
	x ^= x >> 16;
	return x;
}

static inline float SofiaAudio_HashSigned( uint32_t seed ) {
	uint32_t h = SofiaAudio_Hash32( seed ) & 0x00FFFFFFu;
	return ( (float)h / 8388607.5f ) - 1.0f;
}

static inline void SofiaAudio_MicroVariation(
	sofiaSoundRole_t role,
	int isLooping,
	uint32_t seed,
	float strength,
	float *outPitch,
	float *outGain ) {
	float s = SofiaAudio_Clamp( strength, 0.0f, 1.5f );
	float pitchSpan = 0.0f;
	float gainSpan = 0.0f;
	float p = 1.0f;
	float g = 1.0f;

	if ( !isLooping && s > 0.0f ) {
		switch ( role ) {
		case SOFIA_SND_ROLE_GUNFIRE:
		case SOFIA_SND_ROLE_IMPACT:
			pitchSpan = 0.025f * s;
			gainSpan = 0.040f * s;
			break;
		case SOFIA_SND_ROLE_FOLEY:
			pitchSpan = 0.050f * s;
			gainSpan = 0.060f * s;
			break;
		case SOFIA_SND_ROLE_EXPLOSION:
			pitchSpan = 0.035f * s;
			gainSpan = 0.040f * s;
			break;
		case SOFIA_SND_ROLE_LOCKED:
		case SOFIA_SND_ROLE_AMBIENT:
		default:
			break;
		}
	}

	if ( pitchSpan > 0.0f ) {
		p = SofiaAudio_Clamp( 1.0f + SofiaAudio_HashSigned( seed ) * pitchSpan, 0.85f, 1.15f );
	}
	if ( gainSpan > 0.0f ) {
		g = SofiaAudio_Clamp( 1.0f + SofiaAudio_HashSigned( seed ^ 0x9E3779B9u ) * gainSpan, 0.85f, 1.10f );
	}

	if ( outPitch ) *outPitch = p;
	if ( outGain ) *outGain = g;
}

/* ---- 4. Volumetric Source Radius (Quake units) ---- */

static inline float SofiaAudio_SourceRadiusQuake( sofiaSoundRole_t role, int isLooping ) {
	if ( role == SOFIA_SND_ROLE_EXPLOSION ) {
		return 140.0f;
	}
	if ( role == SOFIA_SND_ROLE_AMBIENT && isLooping ) {
		return 64.0f;
	}
	return 0.0f;
}

/* ---- 5. Subtle Blast Concussion Ducking ---- */

static inline void SofiaAudio_ConcussionReset( sofiaConcussionState_t *st ) {
	if ( st ) {
		st->intensity = 0.0f;
		st->mixDuck = 0.0f;
	}
}

static inline void SofiaAudio_MixDuckTrigger(
	sofiaConcussionState_t *st,
	float dist,
	float maxRadius,
	float strength ) {
	float s, norm, hit;
	if ( !st || !SofiaAudio_IsFinite( dist ) || !SofiaAudio_IsFinite( maxRadius ) ||
		 maxRadius <= 1.0f || dist < 0.0f || dist >= maxRadius ) {
		return;
	}
	s = SofiaAudio_Clamp( strength, 0.0f, 1.0f );
	if ( s <= 0.0f ) {
		return;
	}
	norm = 1.0f - ( dist / maxRadius );
	hit = SofiaAudio_Clamp01( norm * s );
	if ( hit > st->mixDuck ) {
		st->mixDuck = hit;
	}
}

static inline void SofiaAudio_ConcussionTrigger(
	sofiaConcussionState_t *st,
	float dist,
	float maxRadius,
	float strength ) {
	float s, norm, hit;
	if ( !st || !SofiaAudio_IsFinite( dist ) || !SofiaAudio_IsFinite( maxRadius ) ||
		 maxRadius <= 1.0f || dist < 0.0f || dist >= maxRadius ) {
		return;
	}
	s = SofiaAudio_Clamp( strength, 0.0f, 1.5f );
	if ( s <= 0.0f ) {
		return;
	}
	norm = 1.0f - ( dist / maxRadius );
	hit = SofiaAudio_Clamp01( ( norm * norm ) * s );
	if ( hit > st->intensity ) {
		st->intensity = hit;
	}
}

static inline void SofiaAudio_ConcussionStep( sofiaConcussionState_t *st, float dt ) {
	float alpha;
	if ( !st ) {
		return;
	}
	st->intensity = SofiaAudio_Clamp01( st->intensity );
	if ( st->intensity <= 0.001f ) {
		st->intensity = 0.0f;
	} else {
		alpha = SofiaAudio_ExpAlpha( dt, 0.75f );
		st->intensity *= ( 1.0f - alpha );
		if ( st->intensity < 0.001f ) {
			st->intensity = 0.0f;
		}
	}

	st->mixDuck = SofiaAudio_Clamp01( st->mixDuck );
	if ( st->mixDuck <= 0.001f ) {
		st->mixDuck = 0.0f;
	} else {
		alpha = SofiaAudio_ExpAlpha( dt, 0.45f );
		st->mixDuck *= ( 1.0f - alpha );
		if ( st->mixDuck < 0.001f ) {
			st->mixDuck = 0.0f;
		}
	}
}

static inline void SofiaAudio_ConcussionModulators(
	const sofiaConcussionState_t *st,
	sofiaSoundRole_t role,
	float *outGainMult,
	float *outGainHF ) {
	float i = st ? SofiaAudio_Clamp01( st->intensity ) : 0.0f;
	float d = st ? SofiaAudio_Clamp01( st->mixDuck ) : 0.0f;
	float g = 1.0f;
	float hf = 1.0f;

	if ( i > 0.0f && role != SOFIA_SND_ROLE_EXPLOSION && role != SOFIA_SND_ROLE_LOCKED && role != SOFIA_SND_ROLE_VOICE ) {
		g = SofiaAudio_Clamp( 1.0f - 0.42f * i, 0.58f, 1.0f );
		hf = SofiaAudio_Clamp( 1.0f - 0.75f * i, 0.25f, 1.0f );
	}

	/* Priority mix-bus ducking: dip ambient loops by up to ~6 dB (0.50x) on callouts/explosions */
	if ( d > 0.0f && role == SOFIA_SND_ROLE_AMBIENT ) {
		float duckGain = SofiaAudio_Clamp( 1.0f - 0.50f * d, 0.50f, 1.0f );
		if ( duckGain < g ) {
			g = duckGain;
		}
	}

	if ( outGainMult ) *outGainMult = g;
	if ( outGainHF ) *outGainHF = hf;
}

#endif /* SND_SOFIA_ACOUSTICS_MATH_H */
