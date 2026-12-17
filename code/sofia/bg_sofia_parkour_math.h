#ifndef BG_SOFIA_PARKOUR_MATH_H
#define BG_SOFIA_PARKOUR_MATH_H

#include <math.h>

typedef enum {
	SOFIA_TRAV_NONE = 0,
	SOFIA_TRAV_SLIDE,
	SOFIA_TRAV_VAULT,
	SOFIA_TRAV_MANTLE,
	SOFIA_TRAV_LAND_ROLL
} sofiaTraversalMode_t;

typedef enum {
	SOFIA_WEIGHT_LIGHT = 0,
	SOFIA_WEIGHT_MEDIUM,
	SOFIA_WEIGHT_HEAVY
} sofiaWeaponWeightClass_t;

typedef struct {
	/* Sprint Flow */
	float sprintRampSec;
	float gentleTurnDeg;
	float sharpTurnDeg;
	float sharpTurnBleed;

	/* Vault & Mantle */
	float minVaultHeight;
	float maxVaultHeight;
	float maxMantleHeight;
	float minTopNormalZ;
	float vaultDurationSec;
	float mantleDurationSec;
	float probeDist;
	float vaultStaminaCost;
	float mantleStaminaCost;
	int mantleCooldownMs;

	/* Landing Cushion */
	int preLandWindowMs;
	float landRollDurationSec;
	float fallDamageReduction;

	/* Quick-Turn */
	int quickTurnDurationMs;
	int quickTurnCooldownMs;
	float quickTurnCancelMouseDelta;

	/* Camera & Viewmodel */
	float sprintMaxBankDeg;
	float sprintMaxFovDeg;
	float landRollMaxPitchDeg;
} sofiaParkourConfig_t;

typedef struct {
	int mode;
	int modeStartTime;
	int modeDurationMs;
	int lastCmdTime;

	/* Sprint flow */
	float flow01;
	float lastMoveYawDeg;
	float turnSign;

	/* Vault / Mantle */
	float vaultStart[3];
	float vaultTarget[3];
	float vaultFwd[2];
	float vaultExitSpeed;
	int lastVaultEndTime;
	int vaultedThisAirArc;

	/* Landing cushion */
	int crouchPressTime;
	int crouchWasHeld;
	int cushionedLand;
} sofiaParkourState_t;

typedef struct {
	int active;
	int startTimeMs;
	int lastEndTimeMs;
	float appliedDeg;
} sofiaQuickTurnState_t;

static inline sofiaParkourConfig_t SofiaParkour_DefaultConfig( void ) {
	sofiaParkourConfig_t cfg;
	cfg.sprintRampSec             = 0.72f;
	cfg.gentleTurnDeg             = 35.0f;
	cfg.sharpTurnDeg              = 70.0f;
	cfg.sharpTurnBleed            = 0.35f;

	cfg.minVaultHeight            = 19.0f;
	cfg.maxVaultHeight            = 36.0f;
	cfg.maxMantleHeight           = 56.0f;
	cfg.minTopNormalZ             = 0.70f;
	cfg.vaultDurationSec          = 0.28f;
	cfg.mantleDurationSec         = 0.48f;
	cfg.probeDist                 = 32.0f;
	cfg.vaultStaminaCost          = 2000.0f;
	cfg.mantleStaminaCost         = 4000.0f;
	cfg.mantleCooldownMs          = 600;

	cfg.preLandWindowMs           = 250;
	cfg.landRollDurationSec       = 0.35f;
	cfg.fallDamageReduction       = 0.45f;

	cfg.quickTurnDurationMs       = 180;
	cfg.quickTurnCooldownMs       = 500;
	cfg.quickTurnCancelMouseDelta = 18.0f;

	cfg.sprintMaxBankDeg          = 2.5f;
	cfg.sprintMaxFovDeg           = 3.0f;
	cfg.landRollMaxPitchDeg       = 14.0f;
	return cfg;
}

static inline float SofiaParkour_ClampF( float v, float lo, float hi ) {
	if ( v < lo ) {
		return lo;
	}
	if ( v > hi ) {
		return hi;
	}
	return v;
}

static inline float SofiaParkour_Smoothstep( float t ) {
	t = SofiaParkour_ClampF( t, 0.0f, 1.0f );
	return t * t * ( 3.0f - 2.0f * t );
}

static inline float SofiaParkour_WeightRampScale( int weightClass ) {
	if ( weightClass == SOFIA_WEIGHT_LIGHT ) {
		return 1.00f;
	}
	if ( weightClass == SOFIA_WEIGHT_HEAVY ) {
		return 0.72f;
	}
	return 0.90f;
}

static inline float SofiaParkour_WeightVaultSpeed( int weightClass ) {
	if ( weightClass == SOFIA_WEIGHT_LIGHT ) {
		return 1.15f;
	}
	if ( weightClass == SOFIA_WEIGHT_HEAVY ) {
		return 0.0f;
	}
	return 1.00f;
}

static inline float SofiaParkour_StepSprintFlow(
	float flow01,
	int sprinting,
	float turnDeg,
	int weightClass,
	float dtSec,
	const sofiaParkourConfig_t *cfg ) {
	float rampScale = SofiaParkour_WeightRampScale( weightClass );
	float absTurn = fabsf( turnDeg );
	float out = SofiaParkour_ClampF( flow01, 0.0f, 1.0f );

	if ( !cfg || dtSec <= 0.0f ) {
		return out;
	}

	if ( sprinting ) {
		float rate = rampScale / ( cfg->sprintRampSec > 0.05f ? cfg->sprintRampSec : 0.72f );
		out += rate * dtSec;
		if ( absTurn > cfg->sharpTurnDeg ) {
			float excess = SofiaParkour_ClampF( ( absTurn - cfg->sharpTurnDeg ) / 110.0f, 0.0f, 1.0f );
			out -= cfg->sharpTurnBleed * excess;
		} else if ( absTurn > cfg->gentleTurnDeg ) {
			float mid = ( absTurn - cfg->gentleTurnDeg ) / ( cfg->sharpTurnDeg - cfg->gentleTurnDeg );
			out -= 0.08f * mid * dtSec * 10.0f;
		}
	} else {
		out -= 2.5f * dtSec;
	}

	return SofiaParkour_ClampF( out, 0.0f, 1.0f );
}

static inline float SofiaParkour_SprintSpeedMult( float flow01, float walkScale, float sprintScale ) {
	float s = SofiaParkour_Smoothstep( flow01 );
	return walkScale + ( sprintScale - walkScale ) * s;
}

static inline int SofiaParkour_ClassifyLedge(
	int hitForward,
	float forwardDist,
	int hitTop,
	float ledgeHeight,
	float topNormalZ,
	int hasClearance,
	int weightClass,
	const sofiaParkourConfig_t *cfg ) {
	if ( !cfg || !hitForward || !hitTop || !hasClearance ) {
		return SOFIA_TRAV_NONE;
	}
	if ( weightClass == SOFIA_WEIGHT_HEAVY ) {
		return SOFIA_TRAV_NONE;
	}
	if ( forwardDist > cfg->probeDist || topNormalZ < cfg->minTopNormalZ ) {
		return SOFIA_TRAV_NONE;
	}
	if ( ledgeHeight < cfg->minVaultHeight || ledgeHeight > cfg->maxMantleHeight ) {
		return SOFIA_TRAV_NONE;
	}
	if ( ledgeHeight <= cfg->maxVaultHeight ) {
		return SOFIA_TRAV_VAULT;
	}
	return SOFIA_TRAV_MANTLE;
}

static inline int SofiaParkour_HasVaultStamina( int mode, float stamina, const sofiaParkourConfig_t *cfg ) {
	float cost;
	if ( !cfg ) {
		return 0;
	}
	cost = ( mode == SOFIA_TRAV_MANTLE ) ? cfg->mantleStaminaCost : cfg->vaultStaminaCost;
	return ( stamina >= cost ) ? 1 : 0;
}

static inline float SofiaParkour_ConsumeVaultStamina( int mode, float stamina, const sofiaParkourConfig_t *cfg ) {
	float cost, out;
	if ( !cfg ) {
		return stamina;
	}
	cost = ( mode == SOFIA_TRAV_MANTLE ) ? cfg->mantleStaminaCost : cfg->vaultStaminaCost;
	out = stamina - cost;
	return ( out < 0.0f ) ? 0.0f : out;
}

static inline int SofiaParkour_IsVaultCooldownReady(
	int nowMs,
	int lastEndTimeMs,
	int vaultedThisAirArc,
	const sofiaParkourConfig_t *cfg ) {
	if ( !cfg || vaultedThisAirArc ) {
		return 0;
	}
	if ( lastEndTimeMs > 0 && ( nowMs - lastEndTimeMs ) < cfg->mantleCooldownMs ) {
		return 0;
	}
	return 1;
}

static inline int SofiaParkour_CanCancelMantle( int mode, float progress01, int moveBack, int crouchHeld ) {
	if ( mode != SOFIA_TRAV_MANTLE || progress01 >= 0.5f ) {
		return 0;
	}
	return ( moveBack || crouchHeld ) ? 1 : 0;
}

static inline void SofiaParkour_CalcVaultPos(
	const float start[3],
	const float target[3],
	float progress01,
	int isMantle,
	float outPos[3] ) {
	float t = SofiaParkour_ClampF( progress01, 0.0f, 1.0f );
	float horizT = SofiaParkour_Smoothstep( t );
	float vertT = isMantle
		? SofiaParkour_Smoothstep( SofiaParkour_ClampF( t * 1.25f, 0.0f, 1.0f ) )
		: sinf( t * 1.5707963f );

	outPos[0] = start[0] + ( target[0] - start[0] ) * horizT;
	outPos[1] = start[1] + ( target[1] - start[1] ) * horizT;
	outPos[2] = start[2] + ( target[2] - start[2] ) * vertT;
}

static inline int SofiaParkour_CanLandRoll(
	int crouchHeld,
	int preLandElapsedMs,
	float impactDelta,
	const sofiaParkourConfig_t *cfg ) {
	if ( !cfg || !crouchHeld ) {
		return 0;
	}
	if ( impactDelta < 18.0f ) {
		return 0;
	}
	if ( preLandElapsedMs < 0 || preLandElapsedMs > cfg->preLandWindowMs ) {
		return 0;
	}
	return 1;
}

static inline int SofiaParkour_ScaleFallDamage(
	int rawDamage,
	int isLethal,
	int cushioned,
	const sofiaParkourConfig_t *cfg ) {
	float scaled;
	if ( rawDamage <= 0 || isLethal || !cushioned || !cfg ) {
		return rawDamage;
	}
	scaled = (float)rawDamage * ( 1.0f - cfg->fallDamageReduction );
	return ( scaled < 1.0f ) ? 1 : (int)( scaled + 0.5f );
}

static inline int SofiaParkour_QuickTurnStart(
	sofiaQuickTurnState_t *st,
	int nowMs,
	const sofiaParkourConfig_t *cfg ) {
	if ( !st || !cfg || st->active ) {
		return 0;
	}
	if ( st->lastEndTimeMs > 0 && ( nowMs - st->lastEndTimeMs ) < cfg->quickTurnCooldownMs ) {
		return 0;
	}
	st->active = 1;
	st->startTimeMs = nowMs;
	st->appliedDeg = 0.0f;
	return 1;
}

static inline void SofiaParkour_QuickTurnCancelOnMouse(
	sofiaQuickTurnState_t *st,
	float mouseDeltaX,
	const sofiaParkourConfig_t *cfg ) {
	if ( !st || !cfg || !st->active ) {
		return;
	}
	if ( fabsf( mouseDeltaX ) >= cfg->quickTurnCancelMouseDelta ) {
		st->active = 0;
	}
}

static inline int SofiaParkour_QuickTurnStep(
	sofiaQuickTurnState_t *st,
	int nowMs,
	const sofiaParkourConfig_t *cfg,
	float *outDeltaYawDeg ) {
	float t;
	float targetDeg;
	float delta;

	*outDeltaYawDeg = 0.0f;
	if ( !st || !cfg || !st->active ) {
		return 0;
	}

	t = (float)( nowMs - st->startTimeMs ) / (float)( cfg->quickTurnDurationMs > 1 ? cfg->quickTurnDurationMs : 180 );
	t = SofiaParkour_ClampF( t, 0.0f, 1.0f );
	targetDeg = 180.0f * SofiaParkour_Smoothstep( t );
	delta = targetDeg - st->appliedDeg;
	st->appliedDeg = targetDeg;
	*outDeltaYawDeg = delta;

	if ( t >= 1.0f ) {
		st->active = 0;
		st->lastEndTimeMs = nowMs;
	}
	return 1;
}

static inline void SofiaParkour_CalcSprintCamera(
	float flow01,
	float phase,
	float turnSign,
	const sofiaParkourConfig_t *cfg,
	float *outBobX,
	float *outBobZ,
	float *outBankDeg,
	float *outFovDeg ) {
	float f = SofiaParkour_ClampF( flow01, 0.0f, 1.0f );
	if ( !cfg || f <= 1e-4f ) {
		*outBobX    = 0.0f;
		*outBobZ    = 0.0f;
		*outBankDeg = 0.0f;
		*outFovDeg  = 0.0f;
		return;
	}
	/* Subtle figure-8 stride bob */
	*outBobX    = sinf( phase ) * 1.1f * f;
	*outBobZ    = sinf( phase * 2.0f ) * 0.85f * f;
	*outBankDeg = SofiaParkour_ClampF( turnSign, -1.0f, 1.0f ) * cfg->sprintMaxBankDeg * f;
	*outFovDeg  = cfg->sprintMaxFovDeg * SofiaParkour_Smoothstep( f );
}

static inline void SofiaParkour_CalcWeaponTuck(
	float flow01,
	int travMode,
	float travProgress01,
	int isFiringOrAds,
	float *outPitchDeg,
	float *outRollDeg,
	float *outDropZ ) {
	float f = SofiaParkour_ClampF( flow01, 0.0f, 1.0f );
	float p = sinf( SofiaParkour_ClampF( travProgress01, 0.0f, 1.0f ) * 3.14159265f );

	if ( isFiringOrAds && travMode != SOFIA_TRAV_MANTLE ) {
		*outPitchDeg = 0.0f;
		*outRollDeg  = 0.0f;
		*outDropZ    = 0.0f;
		return;
	}

	if ( travMode == SOFIA_TRAV_MANTLE ) {
		*outPitchDeg = 18.0f * p;
		*outRollDeg  = -8.0f * p;
		*outDropZ    = -5.0f * p;
	} else if ( travMode == SOFIA_TRAV_VAULT ) {
		*outPitchDeg = 8.0f * p;
		*outRollDeg  = -5.0f * p;
		*outDropZ    = -2.5f * p;
	} else {
		*outPitchDeg = 6.0f * f;
		*outRollDeg  = -5.5f * f;
		*outDropZ    = -1.5f * f;
	}
}

static inline float SofiaParkour_CalcLandRollPitch( float progress01, const sofiaParkourConfig_t *cfg ) {
	float p = SofiaParkour_ClampF( progress01, 0.0f, 1.0f );
	if ( !cfg ) {
		return 0.0f;
	}
	return cfg->landRollMaxPitchDeg * sinf( p * 3.14159265f );
}

#endif /* BG_SOFIA_PARKOUR_MATH_H */
