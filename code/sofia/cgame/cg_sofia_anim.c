#include "cg_local.h"
#include "cg_sofia_anim.h"
#include "cg_sofia_anim_math.h"

#define SOFIA_MIN_TRANSITION_MS 75

static float g_sofiaBlastIntensity = 0.0f;
static int g_sofiaBlastTime = -10000;

float CG_SofiaSmoothBacklerp( float linearBacklerp ) {
	return SofiaAnim_SmoothBacklerp( linearBacklerp, cg_sofiaSmoothAnim.integer );
}

float CG_SofiaCalcBacklerp( int currentTime, int oldFrameTime, int frameTime ) {
	float linear = SofiaAnim_SafeBacklerp( currentTime, oldFrameTime, frameTime, 200 );
	return CG_SofiaSmoothBacklerp( linear );
}

float CG_SofiaCalcWeaponBacklerp( int currentTime, int oldFrameTime, int frameTime, const playerState_t *ps ) {
	float linear = SofiaAnim_SafeBacklerp( currentTime, oldFrameTime, frameTime, 200 );
	float speedXY = 0.0f;
	sofiaAnimStance_t stance = SOFIA_STANCE_NORMAL;

	if ( ps ) {
		speedXY = sqrtf( ps->velocity[0] * ps->velocity[0] + ps->velocity[1] * ps->velocity[1] );
		if ( ps->eFlags & EF_ZOOMING ) {
			stance = SOFIA_STANCE_ADS;
		} else if ( ps->groundEntityNum == ENTITYNUM_NONE ) {
			stance = SOFIA_STANCE_AIR;
		} else if ( ps->pm_flags & PMF_DUCKED ) {
			stance = SOFIA_STANCE_CROUCH;
		} else if ( speedXY > 260.0f ) {
			stance = SOFIA_STANCE_SPRINT;
		}
	}

	return SofiaAnim_ScaledSmoothBacklerp( linear, cg_sofiaSmoothAnim.integer, speedXY, stance );
}

int CG_SofiaMinTransitionTime( int frameTime, int animTime, qboolean isFiring ) {
	int blend;
	int adjustedBlend;

	if ( cg_sofiaSmoothAnim.integer <= 0 ) {
		return animTime;
	}

	blend = animTime - frameTime;
	adjustedBlend = SofiaAnim_TransitionBlendMs( blend, isFiring ? 1 : 0, SOFIA_MIN_TRANSITION_MS );
	return frameTime + adjustedBlend;
}

static sofiaWeapAnimCategory_t CG_SofiaCategorizeWeapAnim( int animation ) {
	int anim = animation & ~ANIM_TOGGLEBIT;
	switch ( anim ) {
	case WEAP_ATTACK1:
	case WEAP_ATTACK2:
	case WEAP_ATTACK_LASTSHOT:
		return SOFIA_WEAP_ANIM_FIRE;
	case WEAP_ALTSWITCHFROM:
	case WEAP_ALTSWITCHTO:
		return SOFIA_WEAP_ANIM_ADS;
	case WEAP_RELOAD1:
	case WEAP_RELOAD2:
	case WEAP_RELOAD3:
	case WEAP_DROP:
	case WEAP_RAISE:
		return SOFIA_WEAP_ANIM_RELOAD_SWAP;
	default:
		return SOFIA_WEAP_ANIM_OTHER;
	}
}

qboolean CG_SofiaShouldSmoothWeapSwitch( int oldAnimation, int newAnimation ) {
	int anim;
	(void)oldAnimation;
	if ( cg_sofiaSmoothAnim.integer <= 0 ) {
		return qfalse;
	}
	anim = newAnimation & ~ANIM_TOGGLEBIT;
	return ( anim == WEAP_ALTSWITCHFROM || anim == WEAP_ALTSWITCHTO ) ? qtrue : qfalse;
}

int CG_SofiaWeapTransitionTime( int frameTime, int animTime, int oldAnimation, int newAnimation ) {
	sofiaWeapAnimCategory_t fromCat;
	sofiaWeapAnimCategory_t toCat;
	int blend;
	int adjustedBlend;

	if ( cg_sofiaSmoothAnim.integer <= 0 ) {
		return animTime;
	}

	fromCat = CG_SofiaCategorizeWeapAnim( oldAnimation );
	toCat = CG_SofiaCategorizeWeapAnim( newAnimation );

	blend = animTime - frameTime;
	adjustedBlend = SofiaAnim_InterruptHandoffBlendMs( blend, fromCat, toCat );
	return frameTime + adjustedBlend;
}

void CG_SofiaTriggerBlastPunch( float intensity, int currentTime ) {
	float elapsedSec;
	float curPitch = 0.0f;
	float curRemaining = 0.0f;

	if ( cg_sofiaSmoothAnim.integer <= 0 || intensity <= 0.0f ) {
		return;
	}

	elapsedSec = SofiaAnim_ClampFrameDeltaSec( (float)( currentTime - g_sofiaBlastTime ) * 0.001f, 0.0f, 0.35f );
	if ( g_sofiaBlastIntensity > 0.0f && elapsedSec > 0.0f ) {
		SofiaAnim_CalcBlastPunch( g_sofiaBlastIntensity, elapsedSec, &curPitch, NULL, NULL );
		curRemaining = -curPitch / 1.6f;
	}

	if ( intensity >= curRemaining ) {
		g_sofiaBlastIntensity = ( intensity > 1.0f ) ? 1.0f : intensity;
		g_sofiaBlastTime = currentTime;
	}
}

void CG_SofiaApplyBlastPunch( int currentTime, vec3_t angles, vec3_t origin, const vec3_t forward ) {
	float elapsedSec;
	float pitchDeg = 0.0f;
	float rollDeg = 0.0f;
	float backOffset = 0.0f;

	if ( cg_sofiaSmoothAnim.integer <= 0 || g_sofiaBlastIntensity <= 0.0f ) {
		return;
	}

	elapsedSec = (float)( currentTime - g_sofiaBlastTime ) * 0.001f;
	SofiaAnim_CalcBlastPunch( g_sofiaBlastIntensity, elapsedSec, &pitchDeg, &rollDeg, &backOffset );
	if ( pitchDeg == 0.0f && rollDeg == 0.0f && backOffset == 0.0f ) {
		if ( elapsedSec > 0.35f || elapsedSec < 0.0f ) {
			g_sofiaBlastIntensity = 0.0f;
		}
		return;
	}

	if ( angles ) {
		angles[PITCH] += pitchDeg;
		angles[ROLL] += rollDeg;
	}
	if ( origin && forward ) {
		VectorMA( origin, backOffset, forward, origin );
	}
}
