#ifndef CG_SOFIA_ANIM_MATH_H
#define CG_SOFIA_ANIM_MATH_H

#include <math.h>

/*
 * Purely visual client-side animation easing helpers.
 * Never affects server hitboxes, timers, or combat logic.
 */

static inline float SofiaAnim_SmoothBacklerp( float linearBacklerp, int mode ) {
	float b = linearBacklerp;
	if ( b < 0.0f ) {
		b = 0.0f;
	} else if ( b > 1.0f ) {
		b = 1.0f;
	}

	if ( mode <= 0 ) {
		return b;
	}
	if ( mode == 1 ) {
		/* Hermite smoothstep */
		return b * b * ( 3.0f - 2.0f * b );
	}
	/* Ken Perlin smootherstep (mode >= 2) */
	return b * b * b * ( b * ( b * 6.0f - 15.0f ) + 10.0f );
}

static inline float SofiaAnim_ClampFrameDeltaSec( float dtSec, float minDtSec, float maxDtSec ) {
	if ( !( dtSec > 0.0f ) ) {
		return 0.0f;
	}
	if ( dtSec < minDtSec ) {
		return minDtSec;
	}
	if ( maxDtSec > 0.0f && dtSec > maxDtSec ) {
		return maxDtSec;
	}
	return dtSec;
}

static inline float SofiaAnim_SafeBacklerp( int currentTime, int oldFrameTime, int frameTime, int maxSpanMs ) {
	int span = frameTime - oldFrameTime;
	int elapsed;
	if ( span <= 0 ) {
		return 0.0f;
	}
	if ( maxSpanMs > 0 && span > maxSpanMs ) {
		span = maxSpanMs;
	}
	elapsed = currentTime - oldFrameTime;
	if ( elapsed <= 0 ) {
		return 1.0f;
	}
	if ( elapsed >= span ) {
		return 0.0f;
	}
	return 1.0f - (float)elapsed / (float)span;
}

typedef enum {
	SOFIA_STANCE_NORMAL = 0,
	SOFIA_STANCE_CROUCH = 1,
	SOFIA_STANCE_SPRINT = 2,
	SOFIA_STANCE_AIR = 3,
	SOFIA_STANCE_ADS = 4
} sofiaAnimStance_t;

static inline float SofiaAnim_ScaledSmoothBacklerp(
	float linearBacklerp,
	int mode,
	float speedXY,
	sofiaAnimStance_t stance ) {
	float clamped = SofiaAnim_SmoothBacklerp( linearBacklerp, 0 );
	float eased;
	float w;
	float normSpeed;

	if ( mode <= 0 ) {
		return clamped;
	}

	eased = SofiaAnim_SmoothBacklerp( clamped, mode );
	switch ( stance ) {
	case SOFIA_STANCE_ADS:
		w = 1.0f;
		break;
	case SOFIA_STANCE_CROUCH:
		w = 0.92f;
		break;
	case SOFIA_STANCE_AIR:
		w = 0.70f;
		break;
	case SOFIA_STANCE_SPRINT:
		w = 0.65f;
		break;
	case SOFIA_STANCE_NORMAL:
	default:
		normSpeed = ( speedXY > 0.0f ) ? ( speedXY / 320.0f ) : 0.0f;
		if ( normSpeed > 1.0f ) {
			normSpeed = 1.0f;
		}
		w = 0.90f - 0.25f * normSpeed;
		break;
	}

	return clamped + ( eased - clamped ) * w;
}

typedef enum {
	SOFIA_WEAP_ANIM_OTHER = 0,
	SOFIA_WEAP_ANIM_FIRE = 1,
	SOFIA_WEAP_ANIM_ADS = 2,
	SOFIA_WEAP_ANIM_RELOAD_SWAP = 3
} sofiaWeapAnimCategory_t;

static inline int SofiaAnim_TransitionBlendMs( int currentBlendMs, int isFiring, int minTransitionMs ) {
	if ( isFiring || minTransitionMs <= 0 ) {
		return currentBlendMs;
	}
	return ( currentBlendMs < minTransitionMs ) ? minTransitionMs : currentBlendMs;
}

static inline int SofiaAnim_WeaponTransitionBlendMs( int currentBlendMs, sofiaWeapAnimCategory_t category ) {
	switch ( category ) {
	case SOFIA_WEAP_ANIM_ADS:
		return ( currentBlendMs < 60 ) ? 60 : currentBlendMs;
	case SOFIA_WEAP_ANIM_RELOAD_SWAP:
		return ( currentBlendMs < 75 ) ? 75 : currentBlendMs;
	case SOFIA_WEAP_ANIM_FIRE:
	case SOFIA_WEAP_ANIM_OTHER:
	default:
		return currentBlendMs;
	}
}

static inline int SofiaAnim_InterruptHandoffBlendMs(
	int currentBlendMs,
	sofiaWeapAnimCategory_t fromCat,
	sofiaWeapAnimCategory_t toCat ) {
	if ( toCat == SOFIA_WEAP_ANIM_FIRE ) {
		return currentBlendMs;
	}
	if ( fromCat == SOFIA_WEAP_ANIM_RELOAD_SWAP &&
		 ( toCat == SOFIA_WEAP_ANIM_ADS ||
		   toCat == SOFIA_WEAP_ANIM_RELOAD_SWAP ||
		   toCat == SOFIA_WEAP_ANIM_OTHER ) ) {
		return ( currentBlendMs < 55 ) ? 55 : currentBlendMs;
	}
	return SofiaAnim_WeaponTransitionBlendMs( currentBlendMs, toCat );
}

static inline float SofiaAnim_BlastDistanceIntensity( float dist, float maxRadius ) {
	float t;
	if ( maxRadius <= 0.0f || dist >= maxRadius ) {
		return 0.0f;
	}
	if ( dist <= 0.0f ) {
		return 1.0f;
	}
	t = 1.0f - ( dist / maxRadius );
	return t * t;
}

static inline void SofiaAnim_CalcBlastPunch(
	float intensity,
	float elapsedSec,
	float *outPitchDeg,
	float *outRollDeg,
	float *outBackOffset ) {
	float clamped;
	float tau;
	float env;

	if ( intensity <= 0.0f || elapsedSec < 0.0f || elapsedSec > 0.35f ) {
		if ( outPitchDeg ) *outPitchDeg = 0.0f;
		if ( outRollDeg ) *outRollDeg = 0.0f;
		if ( outBackOffset ) *outBackOffset = 0.0f;
		return;
	}

	clamped = ( intensity > 1.0f ) ? 1.0f : intensity;
	tau = elapsedSec / 0.035f;
	env = tau * expf( 1.0f - tau );

	if ( outPitchDeg ) *outPitchDeg = -1.6f * clamped * env;
	if ( outRollDeg ) *outRollDeg = 0.6f * clamped * env;
	if ( outBackOffset ) *outBackOffset = -2.5f * clamped * env;
}

#endif /* CG_SOFIA_ANIM_MATH_H */
