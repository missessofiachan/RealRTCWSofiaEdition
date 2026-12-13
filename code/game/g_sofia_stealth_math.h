#ifndef G_SOFIA_STEALTH_MATH_H
#define G_SOFIA_STEALTH_MATH_H

static inline float SofiaStealth_Clamp01( float v ) {
	if ( v < 0.0f ) return 0.0f;
	if ( v > 1.0f ) return 1.0f;
	return v;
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

static inline float SofiaStealth_StepSuspicion( float cur, int hasLOS, float vis, float dist, float maxDist, float dt ) {
	if ( dt <= 0.0f ) return SofiaStealth_Clamp01( cur );
	if ( hasLOS && maxDist > 1.0f ) {
		float distFactor = 1.0f - SofiaStealth_Clamp01( dist / maxDist ) * 0.7f;
		float fillRate = 1.4f * SofiaStealth_Clamp01( vis ) * distFactor;
		return SofiaStealth_Clamp01( cur + fillRate * dt );
	}
	return SofiaStealth_Clamp01( cur - 0.04f * dt );
}

static inline float SofiaStealth_CalcNoiseRadius( float baseRadius, int isMetal, int isWood, int isSoft, int isCrouched, int wallBlocked ) {
	float mult = 1.0f;
	if ( isMetal ) mult *= 1.30f;
	else if ( isWood ) mult *= 1.10f;
	else if ( isSoft ) mult *= 0.60f;
	if ( isCrouched ) mult *= 0.35f;
	if ( wallBlocked ) mult *= 0.45f;
	return baseRadius * mult;
}

static inline int SofiaStealth_ShouldDeescalate( float suspicion, int timeSinceSeenMs, int searchDurationMs ) {
	return ( suspicion <= 0.05f && timeSinceSeenMs >= searchDurationMs ) ? 1 : 0;
}

// TODO: Shootable lights (ApplyBrokenLights)

static inline float SofiaStealth_ApplyMuzzleFlash( float baseLight, int timeSinceFlashMs, int flashDurationMs ) {
	float t;
	if ( flashDurationMs <= 0 || timeSinceFlashMs < 0 || timeSinceFlashMs >= flashDurationMs ) {
		return baseLight;
	}
	t = 1.0f - ( (float)timeSinceFlashMs / (float)flashDurationMs );
	return baseLight + ( 1.0f - baseLight ) * t;
}

static inline float SofiaStealth_GunfireRadius( int isSilenced, int isHeavy, int wallBlocked ) {
	float r = isSilenced ? 180.0f : ( isHeavy ? 1400.0f : 900.0f );
	if ( wallBlocked ) {
		r *= 0.55f;
	}
	return r;
}

static inline int SofiaStealth_IsCloseGunfire( int isSilenced, int wallBlocked, float dist ) {
	return ( !isSilenced && !wallBlocked && dist < 250.0f ) ? 1 : 0;
}

static inline float SofiaStealth_HighAlertFillMult( int wasAlerted ) {
	return wasAlerted ? 1.5f : 1.0f;
}

#endif

static inline float SofiaStealth_LightFactor( float light01 ) {
	if ( light01 < 0.0f ) {
		light01 = 0.0f;
	} else if ( light01 > 1.0f ) {
		light01 = 1.0f;
	}
	return 0.30f + 0.70f * light01;
}
