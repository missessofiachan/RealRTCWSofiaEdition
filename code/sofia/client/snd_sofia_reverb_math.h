#ifndef SND_SOFIA_REVERB_MATH_H
#define SND_SOFIA_REVERB_MATH_H

#include <math.h>

/* Guard surface flags so this header can be unit-tested standalone */
#ifndef SURF_SKY
#define SURF_SKY 0x4
#endif
#ifndef SURF_METAL
#define SURF_METAL 0x1000
#endif
#ifndef SURF_WOOD
#define SURF_WOOD 0x40000
#endif
#ifndef SURF_GRASS
#define SURF_GRASS 0x80000
#endif
#ifndef SURF_GRAVEL
#define SURF_GRAVEL 0x100000
#endif
#ifndef SURF_GLASS
#define SURF_GLASS 0x200000
#endif
#ifndef SURF_SNOW
#define SURF_SNOW 0x400000
#endif
#ifndef SURF_CARPET
#define SURF_CARPET 0x2000000
#endif

#define SOFIA_REV_NUM_RAYS 14
#define SOFIA_REV_MAX_DIST 1600.0f
#define SOFIA_REV_SMOOTH_TAU 0.70f
#define SOFIA_REV_MAX_WET_GAIN 0.34f
#define SOFIA_REV_MAX_DECAY 1.95f
#define SOFIA_REV_MAX_GAINHF 0.60f
#define SOFIA_REV_MAX_DECAY_HFRATIO 0.70f

typedef struct {
	float dist;
	int hit;
	int isSky;
	int surfaceFlags;
} sofiaRevProbe_t;

typedef struct {
	float skyRatio;
	float roomSize;
	float absorption;
} sofiaRevEnv_t;

typedef struct {
	float density;
	float diffusion;
	float gain;
	float gainHF;
	float gainLF;
	float decayTime;
	float decayHFRatio;
	float reflectionsGain;
	float reflectionsDelay;
	float lateReverbGain;
	float lateReverbDelay;
	float airAbsorptionGainHF;
	float roomRolloffFactor;
	float modulationDepth;
	float echoDepth;
} sofiaRevParams_t;

static inline float SofiaRev_Clamp( float v, float lo, float hi ) {
	if ( !( v >= lo ) ) {
		return lo;
	}
	if ( v > hi ) {
		return hi;
	}
	return v;
}

static inline float SofiaRev_Clamp01( float v ) {
	return SofiaRev_Clamp( v, 0.0f, 1.0f );
}

static inline float SofiaRev_ClampStrength( float s ) {
	return SofiaRev_Clamp( s, 0.0f, 1.5f );
}

static inline float SofiaRev_SurfaceAbsorption( int surfaceFlags ) {
	if ( surfaceFlags & SURF_CARPET ) {
		return 0.88f;
	}
#ifdef SURF_SNOW
	if ( surfaceFlags & SURF_SNOW ) {
		return 0.85f;
	}
#endif
	if ( surfaceFlags & SURF_GRASS ) {
		return 0.78f;
	}
	if ( surfaceFlags & SURF_GRAVEL ) {
		return 0.62f;
	}
	if ( surfaceFlags & SURF_WOOD ) {
		return 0.50f;
	}
	if ( surfaceFlags & SURF_GLASS ) {
		return 0.45f;
	}
	if ( surfaceFlags & SURF_METAL ) {
		return 0.18f;
	}
	return 0.22f; /* stone / concrete */
}

static inline sofiaRevEnv_t SofiaRev_ReduceDomeProbes( const sofiaRevProbe_t probes[SOFIA_REV_NUM_RAYS] ) {
	sofiaRevEnv_t env;
	int i;
	int skyCount = 0;
	int solidCount = 0;
	float distSum = 0.0f;
	float absSum = 0.0f;

	env.skyRatio = 0.0f;
	env.roomSize = 0.0f;
	env.absorption = 0.80f;

	if ( !probes ) {
		return env;
	}

	for ( i = 0; i < SOFIA_REV_NUM_RAYS; i++ ) {
		if ( !probes[i].hit || probes[i].isSky || ( probes[i].surfaceFlags & SURF_SKY ) ) {
			skyCount++;
		} else {
			float d = SofiaRev_Clamp( probes[i].dist, 0.0f, SOFIA_REV_MAX_DIST );
			distSum += d;
			absSum += SofiaRev_SurfaceAbsorption( probes[i].surfaceFlags );
			solidCount++;
		}
	}

	env.skyRatio = SofiaRev_Clamp01( (float)skyCount / (float)SOFIA_REV_NUM_RAYS );
	if ( solidCount > 0 ) {
		float meanDist = distSum / (float)solidCount;
		env.roomSize = SofiaRev_Clamp01( ( meanDist - 64.0f ) / 736.0f );
		env.absorption = SofiaRev_Clamp01( absSum / (float)solidCount );
	}
	return env;
}

static inline float SofiaRev_StepSmoothScalar( float current, float target, float dt ) {
	float cur = SofiaRev_Clamp01( current );
	float tgt = SofiaRev_Clamp01( target );
	float alpha;

	if ( !( dt > 0.0f ) ) {
		return cur;
	}
	if ( dt > 0.5f ) {
		dt = 0.5f;
	}
	alpha = 1.0f - expf( -dt / SOFIA_REV_SMOOTH_TAU );
	return SofiaRev_Clamp01( cur + ( tgt - cur ) * alpha );
}

static inline sofiaRevEnv_t SofiaRev_StepSmoothEnv( sofiaRevEnv_t current, sofiaRevEnv_t target, float dt ) {
	sofiaRevEnv_t out;
	out.skyRatio = SofiaRev_StepSmoothScalar( current.skyRatio, target.skyRatio, dt );
	out.roomSize = SofiaRev_StepSmoothScalar( current.roomSize, target.roomSize, dt );
	out.absorption = SofiaRev_StepSmoothScalar( current.absorption, target.absorption, dt );
	return out;
}

static inline sofiaRevParams_t SofiaRev_CalcParams( sofiaRevEnv_t env, int isUnderwater, float strength ) {
	sofiaRevParams_t p;
	float str = SofiaRev_ClampStrength( strength );
	float sky = SofiaRev_Clamp01( env.skyRatio );
	float size = SofiaRev_Clamp01( env.roomSize );
	float absb = SofiaRev_Clamp01( env.absorption );

	if ( isUnderwater ) {
		p.density = 0.90f;
		p.diffusion = 0.90f;
		p.gain = SofiaRev_Clamp( 0.24f * str, 0.0f, 0.55f );
		p.gainHF = 0.12f;
		p.gainLF = 0.72f;
		p.decayTime = 0.45f;
		p.decayHFRatio = 0.25f;
		p.reflectionsGain = 0.35f;
		p.reflectionsDelay = 0.006f;
		p.lateReverbGain = 0.65f;
		p.lateReverbDelay = 0.012f;
		p.airAbsorptionGainHF = 0.985f;
		p.roomRolloffFactor = 0.0f;
		p.modulationDepth = 0.0f;
		p.echoDepth = 0.0f;
		return p;
	}

	/* Aggressive sky suppression once skyRatio > 0.45 */
	{
		float skyKeep = 1.0f;
		float refl = 1.0f - absb;
		float baseGain;

		if ( sky > 0.45f ) {
			float t = SofiaRev_Clamp01( ( sky - 0.45f ) / 0.45f );
			skyKeep = 1.0f - t * 0.92f;
		} else if ( sky > 0.15f ) {
			float t = ( sky - 0.15f ) / 0.30f;
			skyKeep = 1.0f - t * 0.15f;
		}

		/* Indoor gain: bunker ~0.16, stone crypt ~0.26, cavern <= 0.34 */
		baseGain = ( 0.14f + 0.14f * size + 0.06f * refl ) * skyKeep;
		baseGain = SofiaRev_Clamp( baseGain, 0.0f, SOFIA_REV_MAX_WET_GAIN );

		p.density = SofiaRev_Clamp( 0.85f + 0.15f * size, 0.85f, 1.0f );
		p.diffusion = SofiaRev_Clamp( 0.88f + 0.12f * refl, 0.85f, 1.0f );
		p.gain = SofiaRev_Clamp( baseGain * str, 0.0f, 0.55f );
		p.gainHF = SofiaRev_Clamp( 0.32f + 0.26f * refl, 0.15f, SOFIA_REV_MAX_GAINHF );
		p.gainLF = SofiaRev_Clamp( 0.50f + 0.22f * size, 0.50f, 0.75f );
		p.decayTime = SofiaRev_Clamp( ( 0.35f + 1.25f * size + 0.35f * refl ) * ( 0.45f + 0.55f * skyKeep ), 0.18f, SOFIA_REV_MAX_DECAY );
		p.decayHFRatio = SofiaRev_Clamp( 0.35f + 0.35f * refl, 0.20f, SOFIA_REV_MAX_DECAY_HFRATIO );
		p.reflectionsGain = SofiaRev_Clamp( 0.40f + 0.35f * refl, 0.10f, 1.0f );
		p.reflectionsDelay = SofiaRev_Clamp( 0.005f + 0.015f * size, 0.005f, 0.025f );
		p.lateReverbGain = SofiaRev_Clamp( 0.65f + 0.45f * size, 0.20f, 1.40f );
		p.lateReverbDelay = SofiaRev_Clamp( 0.010f + 0.015f * size, 0.005f, 0.025f );
		p.airAbsorptionGainHF = 0.992f;
		p.roomRolloffFactor = 0.0f;
		p.modulationDepth = 0.0f;
		p.echoDepth = 0.0f;
	}

	return p;
}

static inline int SofiaRev_ParamsChanged( const sofiaRevParams_t *a, const sofiaRevParams_t *b, float eps ) {
	if ( !a || !b ) {
		return 1;
	}
	if ( fabsf( a->gain - b->gain ) > eps ) return 1;
	if ( fabsf( a->gainHF - b->gainHF ) > eps ) return 1;
	if ( fabsf( a->gainLF - b->gainLF ) > eps ) return 1;
	if ( fabsf( a->decayTime - b->decayTime ) > eps ) return 1;
	if ( fabsf( a->decayHFRatio - b->decayHFRatio ) > eps ) return 1;
	if ( fabsf( a->reflectionsGain - b->reflectionsGain ) > eps ) return 1;
	if ( fabsf( a->lateReverbGain - b->lateReverbGain ) > eps ) return 1;
	return 0;
}

static inline void SofiaRev_CalcSendFilterParams( float roleWeight, float occlusion, float *outSendGain, float *outSendGainHF ) {
	float rw = SofiaRev_Clamp01( roleWeight );
	float occ = SofiaRev_Clamp01( occlusion );
	float sendGain = rw * ( 1.0f - 0.45f * occ );
	float sendGainHF = powf( 0.10f, occ );

	if ( outSendGain ) {
		*outSendGain = SofiaRev_Clamp01( sendGain );
	}
	if ( outSendGainHF ) {
		*outSendGainHF = SofiaRev_Clamp01( sendGainHF );
	}
}

/* Returns 0 = skip, 1 = amortized subset, 2 = immediate full 14-ray probe */
static inline int SofiaRev_ShouldProbe(
	int hasProbed,
	int submerged,
	int lastSubmerged,
	int nowMs,
	int lastProbeMs,
	int idleIntervalMs,
	const float listenerPos[3],
	const float lastListenerPos[3],
	float moveThreshSq,
	float teleportThreshSq ) {
	float dx = listenerPos[0] - lastListenerPos[0];
	float dy = listenerPos[1] - lastListenerPos[1];
	float dz = listenerPos[2] - lastListenerPos[2];
	float distSq = dx * dx + dy * dy + dz * dz;

	if ( !hasProbed || submerged != lastSubmerged || nowMs < lastProbeMs || distSq >= teleportThreshSq ) {
		return 2;
	}
	if ( distSq >= moveThreshSq || ( nowMs - lastProbeMs ) >= idleIntervalMs ) {
		return 1;
	}
	return 0;
}

#endif /* SND_SOFIA_REVERB_MATH_H */
