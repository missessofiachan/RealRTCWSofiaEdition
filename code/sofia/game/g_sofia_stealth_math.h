#ifndef G_SOFIA_STEALTH_MATH_H
#define G_SOFIA_STEALTH_MATH_H

#include <math.h>

static inline float SofiaStealth_Clamp01( float v ) {
	if ( v < 0.0f ) return 0.0f;
	if ( v > 1.0f ) return 1.0f;
	return v;
}

static inline float SofiaStealth_LightFactor( float light01 ) {
	float l = SofiaStealth_Clamp01( light01 );
	return 0.30f + 0.70f * l;
}

static inline float SofiaStealth_ApplyDynamicLight( float baseLight01, float dynLight01 ) {
	float b = SofiaStealth_Clamp01( baseLight01 );
	float d = SofiaStealth_Clamp01( dynLight01 );
	return SofiaStealth_Clamp01( b > d ? b : ( b + d * ( 1.0f - b ) ) );
}

static inline float SofiaStealth_CalcVisibility( float lightLevel, int isCrouched, float speed ) {
	float l = lightLevel < 0.15f ? 0.15f : ( lightLevel > 1.0f ? 1.0f : lightLevel );
	float stance = isCrouched ? 0.55f : 1.0f;
	float move = 0.85f + 0.35f * SofiaStealth_Clamp01( speed / 320.0f );
	float vis = l * stance * move;
	if ( vis < 0.12f ) vis = 0.12f;
	if ( vis > 1.0f ) vis = 1.0f;
	return vis;
}

/* Prevents point-blank shadow invisibility: ramps minimum visibility up to 0.85 inside 180u */
static inline float SofiaStealth_ApplyProximityVis( float vis, float dist, float closeRadius ) {
	float clamped = SofiaStealth_Clamp01( vis );
	if ( closeRadius > 0.0f && dist >= 0.0f && dist < closeRadius ) {
		float t = 1.0f - ( dist / closeRadius );
		float proxMin = 0.12f + 0.73f * ( t * t );
		if ( clamped < proxMin ) {
			clamped = proxMin;
		}
	}
	return clamped;
}

static inline float SofiaStealth_StepSuspicion( float cur, int hasLOS, float vis, float dist, float maxDist, float dt ) {
	if ( dt <= 0.0f ) return SofiaStealth_Clamp01( cur );
	if ( hasLOS && maxDist > 1.0f ) {
		float d = dist < 0.0f ? 0.0f : dist;
		float distFactor = 1.0f - SofiaStealth_Clamp01( d / maxDist ) * 0.7f;
		float fillRate = 1.4f * SofiaStealth_Clamp01( vis ) * distFactor;
		return SofiaStealth_Clamp01( cur + fillRate * dt );
	}
	return SofiaStealth_Clamp01( cur - 0.04f * dt );
}

static inline float SofiaStealth_CalcNoiseRadius( float baseRadius, int isMetal, int isWood, int isSoft, int isCrouched, int wallBlocked ) {
	float mult = 1.0f;
	if ( baseRadius <= 0.0f ) {
		return 0.0f;
	}
	if ( isMetal )
		mult *= 1.30f;
	else if ( isWood )
		mult *= 1.10f;
	else if ( isSoft )
		mult *= 0.60f;
	if ( isCrouched ) mult *= 0.35f;
	if ( wallBlocked ) mult *= 0.45f;
	return baseRadius * mult;
}

static inline int SofiaStealth_ShouldDeescalate( float suspicion, int timeSinceSeenMs, int searchDurationMs ) {
	if ( searchDurationMs <= 0 || timeSinceSeenMs < 0 ) {
		return 0;
	}
	return ( suspicion <= 0.05f && timeSinceSeenMs >= searchDurationMs ) ? 1 : 0;
}

// TODO: Shootable lights (ApplyBrokenLights)

static inline float SofiaStealth_ApplyMuzzleFlash( float baseLight, int timeSinceFlashMs, int flashDurationMs ) {
	float b = SofiaStealth_Clamp01( baseLight );
	float t;
	if ( flashDurationMs <= 0 || timeSinceFlashMs < 0 || timeSinceFlashMs >= flashDurationMs ) {
		return b;
	}
	t = 1.0f - ( (float)timeSinceFlashMs / (float)flashDurationMs );
	return SofiaStealth_Clamp01( b + ( 1.0f - b ) * t );
}

static inline float SofiaStealth_GunfireRadius( int isSilenced, int isHeavy, int wallBlocked ) {
	float r = isSilenced ? 180.0f : ( isHeavy ? 1400.0f : 900.0f );
	if ( wallBlocked ) {
		r *= 0.55f;
	}
	return r;
}

static inline int SofiaStealth_IsCloseGunfire( int isSilenced, int wallBlocked, float dist ) {
	return ( !isSilenced && !wallBlocked && dist >= 0.0f && dist < 250.0f ) ? 1 : 0;
}

static inline float SofiaStealth_HighAlertFillMult( int wasAlerted ) {
	return wasAlerted ? 1.5f : 1.0f;
}

static inline int SofiaStealth_SunDirFromAngles( float degrees, float elevation, float outDir[3] ) {
	float a, b, cb;
	if ( !outDir || !isfinite( degrees ) || !isfinite( elevation ) || elevation <= 0.0f || elevation > 90.0f ) {
		if ( outDir ) {
			outDir[0] = 0.0f;
			outDir[1] = 0.0f;
			outDir[2] = 1.0f;
		}
		return 0;
	}
	a = degrees * ( 3.14159265358979323846f / 180.0f );
	b = elevation * ( 3.14159265358979323846f / 180.0f );
	cb = cosf( b );
	outDir[0] = cosf( a ) * cb;
	outDir[1] = sinf( a ) * cb;
	outDir[2] = sinf( b );
	return 1;
}

static inline float SofiaStealth_ApplySunShadow( float baseLightVis, float sunExposure, int hasSun ) {
	float base = SofiaStealth_Clamp01( baseLightVis );
	float exp01;
	float shadowed;
	// shortcut: 0.25f outdoor sky-bounce ambient floor, upgrade if per-map sky ambient is parsed
	const float ambientFloor = 0.25f;
	if ( !hasSun || sunExposure >= 1.0f ) {
		return base;
	}
	exp01 = SofiaStealth_Clamp01( sunExposure );
	shadowed = base * ( ambientFloor + ( 1.0f - ambientFloor ) * 0.25f );
	if ( shadowed < ambientFloor && base >= ambientFloor ) {
		shadowed = ambientFloor;
	}
	return SofiaStealth_Clamp01( shadowed + ( base - shadowed ) * exp01 );
}

#endif
