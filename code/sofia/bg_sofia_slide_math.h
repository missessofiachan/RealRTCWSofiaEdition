#ifndef BG_SOFIA_SLIDE_MATH_H
#define BG_SOFIA_SLIDE_MATH_H

#include <math.h>

typedef struct {
	float minSpeedRatio;       /* Minimum fraction of sprint speed to trigger (e.g. 0.85) */
	float minStamina;          /* Minimum sprintTime required to trigger (e.g. 4000 = 20% of 20000) */
	float staminaCost;         /* Upfront sprintTime consumed on slide start */
	int cooldownMs;            /* Post-slide cooldown in ms before another slide can trigger */
	float maxDurationSec;      /* Maximum slide duration in seconds */
	float impulseMult;         /* Initial forward velocity multiplier relative to sprintSpeed */
	float flatSpeedCapMult;    /* Hard horizontal speed cap on flat ground */
	float downhillSpeedCapMult;/* Hard horizontal speed cap on downhill slopes */
	float minExitSpeed;        /* Speed below which slide transitions into normal crouch */
	float steerAuthority;      /* Fraction of lateral strafe authority (0.15 - 0.20) */
	float baseFriction;        /* Initial low slide friction */
	float endFriction;         /* Friction at end of slide duration */
	float downhillAccel;       /* Gravity-assisted downhill acceleration (ups/s) */
	float uphillExtraFriction; /* Extra friction multiplier when sliding uphill */
	float maxRollDeg;          /* Peak camera roll angle in degrees */
	float maxFovKickDeg;       /* Peak temporary FOV kick in degrees */
	float spreadPenalty;       /* Minimum hipfire aimSpreadScale floor while sliding */
} sofiaSlideConfig_t;

typedef struct {
	int active;
	int startTime;
	int endTime;
	int lastCmdTime;
	float dir[2];
	float strafeInput;
	int scrapeEmitted;
} sofiaSlideState_t;

static inline sofiaSlideConfig_t SofiaSlide_DefaultConfig( void ) {
	sofiaSlideConfig_t cfg;
	cfg.minSpeedRatio        = 0.85f;
	cfg.minStamina           = 4000.0f;
	cfg.staminaCost          = 3500.0f;
	cfg.cooldownMs           = 1250;
	cfg.maxDurationSec       = 0.70f;
	cfg.impulseMult          = 1.30f;
	cfg.flatSpeedCapMult     = 1.35f;
	cfg.downhillSpeedCapMult = 1.45f;
	cfg.minExitSpeed         = 120.0f;
	cfg.steerAuthority       = 0.18f;
	cfg.baseFriction         = 1.6f;
	cfg.endFriction          = 6.5f;
	cfg.downhillAccel        = 260.0f;
	cfg.uphillExtraFriction  = 4.5f;
	cfg.maxRollDeg           = 4.0f;
	cfg.maxFovKickDeg        = 3.0f;
	cfg.spreadPenalty        = 32.0f;
	return cfg;
}

static inline float SofiaSlide_ClampF( float v, float lo, float hi ) {
	if ( v < lo ) {
		return lo;
	}
	if ( v > hi ) {
		return hi;
	}
	return v;
}

static inline int SofiaSlide_CanTrigger(
	int onGround,
	int waterLevel,
	int onLadder,
	int isDucked,
	int isSitting,
	float horizSpeed,
	float sprintSpeed,
	float stamina,
	int nowMs,
	int lastEndTimeMs,
	const sofiaSlideConfig_t *cfg ) {
	if ( !cfg || !onGround || waterLevel > 1 || onLadder || isDucked || isSitting ) {
		return 0;
	}
	if ( sprintSpeed <= 0.0f || horizSpeed < sprintSpeed * cfg->minSpeedRatio ) {
		return 0;
	}
	if ( stamina < cfg->minStamina ) {
		return 0;
	}
	if ( lastEndTimeMs > 0 && ( nowMs - lastEndTimeMs ) < cfg->cooldownMs ) {
		return 0;
	}
	return 1;
}

static inline float SofiaSlide_ConsumeStamina( float stamina, const sofiaSlideConfig_t *cfg ) {
	float out;
	if ( !cfg ) {
		return stamina;
	}
	out = stamina - cfg->staminaCost;
	return ( out < 0.0f ) ? 0.0f : out;
}

static inline void SofiaSlide_ComputeInitialVelocity(
	float dirX,
	float dirY,
	float currentSpeed,
	float sprintSpeed,
	const sofiaSlideConfig_t *cfg,
	float *outVx,
	float *outVy ) {
	float len = sqrtf( dirX * dirX + dirY * dirY );
	float nx = ( len > 1e-5f ) ? ( dirX / len ) : 1.0f;
	float ny = ( len > 1e-5f ) ? ( dirY / len ) : 0.0f;
	float targetSpeed = sprintSpeed * cfg->impulseMult;
	float cap = sprintSpeed * cfg->flatSpeedCapMult;
	float finalSpeed = ( currentSpeed > targetSpeed ) ? currentSpeed : targetSpeed;
	if ( finalSpeed > cap ) {
		finalSpeed = cap;
	}
	*outVx = nx * finalSpeed;
	*outVy = ny * finalSpeed;
}

/*
 * Returns > 0 when sliding downhill (ground normal tilts along slide direction),
 * < 0 when sliding uphill, 0 on flat ground.
 */
static inline float SofiaSlide_ComputeSlopeDot(
	float dirX,
	float dirY,
	float normalX,
	float normalY,
	float normalZ ) {
	float len = sqrtf( dirX * dirX + dirY * dirY );
	(void)normalZ;
	if ( len <= 1e-5f ) {
		return 0.0f;
	}
	return ( dirX / len ) * normalX + ( dirY / len ) * normalY;
}

static inline void SofiaSlide_StepVelocity(
	float vx,
	float vy,
	float rightX,
	float rightY,
	float strafeInput,
	float normalX,
	float normalY,
	float normalZ,
	float sprintSpeed,
	float elapsedSec,
	float dtSec,
	const sofiaSlideConfig_t *cfg,
	float *outVx,
	float *outVy ) {
	float speed = sqrtf( vx * vx + vy * vy );
	float progress;
	float friction;
	float slopeDot;
	float drop;
	float newspeed;
	float cap;
	float nvx, nvy;

	if ( dtSec <= 0.0f || speed <= 1e-4f ) {
		*outVx = vx;
		*outVy = vy;
		return;
	}

	progress = SofiaSlide_ClampF( elapsedSec / cfg->maxDurationSec, 0.0f, 1.0f );
	friction = cfg->baseFriction + ( cfg->endFriction - cfg->baseFriction ) * ( progress * progress );
	slopeDot = SofiaSlide_ComputeSlopeDot( vx, vy, normalX, normalY, normalZ );

	if ( slopeDot > 0.02f ) {
		friction *= ( 1.0f - 0.35f * SofiaSlide_ClampF( slopeDot, 0.0f, 1.0f ) );
	} else if ( slopeDot < -0.02f ) {
		friction += cfg->uphillExtraFriction * ( -slopeDot );
	}

	drop = speed * friction * dtSec;
	newspeed = speed - drop;
	if ( slopeDot > 0.02f ) {
		newspeed += cfg->downhillAccel * slopeDot * dtSec;
	}
	if ( newspeed < 0.0f ) {
		newspeed = 0.0f;
	}

	nvx = ( vx / speed ) * newspeed;
	nvy = ( vy / speed ) * newspeed;

	/* Gentle lateral carving */
	if ( fabsf( strafeInput ) > 1e-3f ) {
		float rlen = sqrtf( rightX * rightX + rightY * rightY );
		if ( rlen > 1e-5f ) {
			float rx = rightX / rlen;
			float ry = rightY / rlen;
			float steerAccel = sprintSpeed * cfg->steerAuthority * 4.0f * strafeInput * dtSec;
			nvx += rx * steerAccel;
			nvy += ry * steerAccel;
		}
	}

	cap = sprintSpeed * ( ( slopeDot > 0.02f ) ? cfg->downhillSpeedCapMult : cfg->flatSpeedCapMult );
	{
		float postSpeed = sqrtf( nvx * nvx + nvy * nvy );
		if ( postSpeed > cap && postSpeed > 1e-5f ) {
			nvx = ( nvx / postSpeed ) * cap;
			nvy = ( nvy / postSpeed ) * cap;
		}
	}

	*outVx = nvx;
	*outVy = nvy;
}

static inline int SofiaSlide_ShouldContinue(
	int onGround,
	int waterLevel,
	int onLadder,
	int crouchHeld,
	float horizSpeed,
	float elapsedSec,
	const sofiaSlideConfig_t *cfg ) {
	if ( !cfg || !onGround || waterLevel > 1 || onLadder || !crouchHeld ) {
		return 0;
	}
	if ( elapsedSec >= cfg->maxDurationSec ) {
		return 0;
	}
	if ( horizSpeed < cfg->minExitSpeed ) {
		return 0;
	}
	return 1;
}

static inline void SofiaSlide_ClampJumpCancelVelocity(
	float vx,
	float vy,
	float sprintSpeed,
	float *outVx,
	float *outVy ) {
	float speed = sqrtf( vx * vx + vy * vy );
	if ( speed > sprintSpeed && speed > 1e-5f ) {
		float scale = sprintSpeed / speed;
		*outVx = vx * scale;
		*outVy = vy * scale;
	} else {
		*outVx = vx;
		*outVy = vy;
	}
}

static inline void SofiaSlide_CalcCameraEffects(
	int active,
	float progress01,
	float strafeSign,
	float blend01,
	const sofiaSlideConfig_t *cfg,
	float *outRollDeg,
	float *outFovKickDeg ) {
	float b = SofiaSlide_ClampF( blend01, 0.0f, 1.0f );
	float p = SofiaSlide_ClampF( progress01, 0.0f, 1.0f );
	float env;
	float dir;

	if ( !cfg || b <= 1e-4f ) {
		*outRollDeg    = 0.0f;
		*outFovKickDeg = 0.0f;
		return;
	}

	/* Smooth bell envelope: fast attack, gentle release */
	env = active ? sinf( p * 3.14159265f ) : 1.0f;
	if ( env < 0.25f && active ) {
		env = 0.25f + 0.75f * env;
	}
	dir = ( fabsf( strafeSign ) > 0.05f ) ? SofiaSlide_ClampF( strafeSign, -1.0f, 1.0f ) : 0.75f;

	*outRollDeg    = dir * cfg->maxRollDeg * b * ( 0.5f + 0.5f * env );
	*outFovKickDeg = cfg->maxFovKickDeg * b * env;
}

static inline float SofiaSlide_SmoothApproach( float current, float target, float dtSec, float rate ) {
	float t;
	if ( dtSec <= 0.0f ) {
		return current;
	}
	t = 1.0f - expf( -rate * dtSec );
	return current + ( target - current ) * t;
}

#endif /* BG_SOFIA_SLIDE_MATH_H */
