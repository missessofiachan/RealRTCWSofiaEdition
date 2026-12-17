#ifndef G_SOFIA_AI_MATH_H
#define G_SOFIA_AI_MATH_H

#include <math.h>

static inline float SofiaAI_Clamp01( float v ) {
	if ( v < 0.0f ) return 0.0f;
	if ( v > 1.0f ) return 1.0f;
	return v;
}

static inline float SofiaAI_AddSuppression( float cur, float missDist, float maxRadius ) {
	float add;
	if ( maxRadius <= 0.0f || missDist >= maxRadius ) {
		return SofiaAI_Clamp01( cur );
	}
	if ( missDist < 0.0f ) {
		missDist = 0.0f;
	}
	add = 0.18f * ( 1.0f - ( missDist / maxRadius ) );
	if ( add < 0.03f ) add = 0.03f;
	return SofiaAI_Clamp01( cur + add );
}

static inline float SofiaAI_DecaySuppression( float cur, float dt ) {
	if ( dt <= 0.0f ) return SofiaAI_Clamp01( cur );
	return SofiaAI_Clamp01( cur - 0.38f * dt );
}

static inline float SofiaAI_SpreadMultiplier( float suppression ) {
	return 1.0f + SofiaAI_Clamp01( suppression ) * 0.75f;
}

/* Stateless threshold check (kept for unit-test compatibility) */
static inline int SofiaAI_IsPinned( float suppression ) {
	return ( suppression >= 0.75f ) ? 1 : 0;
}

/* Hysteresis check: enter pin at 0.75, stay pinned until suppression decays below 0.50 */
static inline int SofiaAI_IsPinnedHysteresis( float suppression, int wasPinned ) {
	return wasPinned ? ( suppression >= 0.50f ? 1 : 0 ) : ( suppression >= 0.75f ? 1 : 0 );
}

static inline int SofiaAI_RadioAlertReady( int alertStartTimeMs, int nowMs, int delayMs, int alive ) {
	if ( !alive || alertStartTimeMs <= 0 ) {
		return 0;
	}
	return ( nowMs - alertStartTimeMs >= delayMs ) ? 1 : 0;
}

typedef enum {
	SOFIA_STYLE_BALANCED = 0,
	SOFIA_STYLE_RUSHER,
	SOFIA_STYLE_SNIPER
} sofiaPlaystyle_t;

static inline sofiaPlaystyle_t SofiaAI_ClassifyPlaystyle( float avgEngageDist, float rushRatio ) {
	if ( avgEngageDist > 780.0f && rushRatio < 0.55f ) {
		return SOFIA_STYLE_SNIPER;
	}
	if ( avgEngageDist < 320.0f || ( rushRatio > 0.6f && avgEngageDist < 650.0f ) ) {
		return SOFIA_STYLE_RUSHER;
	}
	return SOFIA_STYLE_BALANCED;
}

/* Returns AI preferred standoff distance against the player's current weapon class:
 * stay far from shotguns (1000), close inside sniper comfort range (280), keep mid-range vs explosives (600). */
static inline float SofiaAI_WeaponThreatRange( int isSniper, int isShotgun, int isExplosive ) {
	if ( isShotgun ) return 1000.0f;
	if ( isSniper ) return 280.0f;
	if ( isExplosive ) return 600.0f;
	return 500.0f;
}

static inline int SofiaAI_DoorChangedToOpen( int prevState, int curState ) {
	return ( prevState == 0 && curState != 0 ) ? 1 : 0;
}

static inline int SofiaAI_ShouldDodgeGrenade( float dist, float dangerRadius ) {
	return ( dist >= 0.0f && dist < dangerRadius ) ? 1 : 0;
}

static inline int SofiaAI_ShouldMeleeBackpedal( float dist, int playerHasMelee ) {
	return ( playerHasMelee && dist < 140.0f ) ? 1 : 0;
}

static inline int SofiaAI_ShouldTakeReloadCover( int ammoInClip ) {
	return ( ammoInClip <= 0 ) ? 1 : 0;
}

typedef enum {
	SOFIA_ROLE_SUPPRESS = 0,
	SOFIA_ROLE_FLANK
} sofiaSquadRole_t;

static inline sofiaSquadRole_t SofiaAI_AssignSquadRole( int squadIndex ) {
	return ( ( (unsigned)squadIndex & 1u ) == 1u ) ? SOFIA_ROLE_FLANK : SOFIA_ROLE_SUPPRESS;
}

static inline int SofiaAI_ShouldFlushGrenade( int campTimeMs, float distToLkp, int timeSinceLastFlushMs ) {
	if ( campTimeMs < 4000 || timeSinceLastFlushMs < 12000 ) {
		return 0;
	}
	return ( distToLkp >= 250.0f && distToLkp <= 900.0f ) ? 1 : 0;
}

static inline int SofiaAI_ShouldBoundAdvance( int squadIndex, int timeMs, int isPinned ) {
	unsigned pairIdx;
	if ( isPinned || timeMs < 0 || squadIndex < 0 ) {
		return 0;
	}
	/* Pair up (suppressor, flanker) so bounding phases do not starve flanking */
	pairIdx = ( (unsigned)squadIndex >> 1 ) & 1u;
	return ( ( (unsigned)( timeMs / 2500 ) & 1u ) == pairIdx ) ? 1 : 0;
}

typedef struct {
	int usedAdvance;
	int maxAdvance;
	int usedFlank;
	int maxFlank;
	int usedGrenade;
	int maxGrenade;
} sofiaSquadSlots_t;

static inline void SofiaAI_InitSquadSlots( sofiaSquadSlots_t *slots, int squadSize ) {
	if ( !slots ) {
		return;
	}
	slots->usedAdvance = 0;
	slots->usedFlank = 0;
	slots->usedGrenade = 0;
	if ( squadSize <= 0 ) {
		slots->maxAdvance = 0;
		slots->maxFlank = 0;
		slots->maxGrenade = 0;
		return;
	}
	slots->maxAdvance = ( squadSize >= 4 ) ? 2 : 1;
	slots->maxFlank = ( squadSize >= 5 ) ? 2 : 1;
	slots->maxGrenade = 1;
}

static inline int SofiaAI_TryClaimAdvance( sofiaSquadSlots_t *slots ) {
	if ( slots && slots->usedAdvance < slots->maxAdvance ) {
		slots->usedAdvance++;
		return 1;
	}
	return 0;
}

static inline int SofiaAI_TryClaimFlank( sofiaSquadSlots_t *slots ) {
	if ( slots && slots->usedFlank < slots->maxFlank ) {
		slots->usedFlank++;
		return 1;
	}
	return 0;
}

static inline int SofiaAI_TryClaimGrenade( sofiaSquadSlots_t *slots ) {
	if ( slots && slots->usedGrenade < slots->maxGrenade ) {
		slots->usedGrenade++;
		return 1;
	}
	return 0;
}

static inline void SofiaAI_SurvivalSearchOffset( int entNum, int timeMs, float *outX, float *outY ) {
	unsigned phase = ( (unsigned)( timeMs > 0 ? timeMs / 6000 : 0 ) + (unsigned)entNum ) & 3u;
	float x = 0.0f, y = 0.0f;
	switch ( phase ) {
	case 0:
		x = 180.0f;
		y = 120.0f;
		break;
	case 1:
		x = -180.0f;
		y = 120.0f;
		break;
	case 2:
		x = -220.0f;
		y = -140.0f;
		break;
	default:
		x = 220.0f;
		y = -140.0f;
		break;
	}
	if ( outX ) *outX = x;
	if ( outY ) *outY = y;
}

typedef enum {
	SOFIA_AI_TIER_SKIP = 0,
	SOFIA_AI_TIER_FULL = 1,
	SOFIA_AI_TIER_MID = 2,
	SOFIA_AI_TIER_COARSE = 3
} sofiaAITier_t;

static inline sofiaAITier_t SofiaAI_ClassifyTier(
	int alive,
	int isExemptOrNonTactical,
	int actionAllowed,
	int hasInterrupt,
	float distToPlayerSq,
	float closeDangerSq,
	float midRangeSq ) {
	if ( !alive || isExemptOrNonTactical || !actionAllowed ) {
		return SOFIA_AI_TIER_SKIP;
	}
	if ( hasInterrupt || distToPlayerSq <= closeDangerSq ) {
		return SOFIA_AI_TIER_FULL;
	}
	if ( distToPlayerSq <= midRangeSq ) {
		return SOFIA_AI_TIER_MID;
	}
	return SOFIA_AI_TIER_COARSE;
}

static inline int SofiaAI_ShouldRunTier( sofiaAITier_t tier, int entNum, int tickCounter ) {
	switch ( tier ) {
	case SOFIA_AI_TIER_SKIP:
		return 0;
	case SOFIA_AI_TIER_FULL:
		return 1;
	case SOFIA_AI_TIER_MID:
		return ( ( ( entNum + tickCounter ) & 1 ) == 0 ) ? 1 : 0;
	case SOFIA_AI_TIER_COARSE:
	default:
		return ( ( ( entNum + tickCounter ) & 3 ) == 0 ) ? 1 : 0;
	}
}

/* ============================================================================
 * Human-Like Tactical AI ("Turing Test") Pure-C Math Helpers
 * ============================================================================ */

static inline float SofiaAI_ClampRange( float v, float lo, float hi ) {
	if ( v < lo ) return lo;
	if ( v > hi ) return hi;
	return v;
}

static inline int SofiaAI_ReactionDelayMs( float yawDeltaDeg, float zDelta, int expectedLkp, float reactionMult ) {
	float absYaw = fabsf( yawDeltaDeg );
	float absZ = fabsf( zDelta );
	float mult = SofiaAI_ClampRange( reactionMult, 0.80f, 1.25f );

	// shortcut: 95 deg / 96u Z-drop flank threshold, upgrade if verticality varies by map
	if ( absYaw > 95.0f || absZ > 96.0f ) {
		return (int)SofiaAI_ClampRange( 550.0f * mult, 450.0f, 650.0f );
	}
	if ( absYaw >= 35.0f && !expectedLkp ) {
		return (int)SofiaAI_ClampRange( 350.0f * mult, 300.0f, 400.0f );
	}
	return (int)SofiaAI_ClampRange( 225.0f * mult, 200.0f, 250.0f );
}

static inline int SofiaAI_FlinchFloorMs( float reactionMult ) {
	float mult = SofiaAI_ClampRange( reactionMult, 0.80f, 1.25f );
	return (int)SofiaAI_ClampRange( 175.0f * mult, 150.0f, 200.0f );
}

static inline void SofiaAI_StepAimTrack(
	float pos[3],
	float vel[3],
	const float target[3],
	float dt,
	float stiffness,
	float damping,
	float maxLag ) {
	int i;
	float errSq = 0.0f;

	if ( !pos || !vel || !target || dt <= 0.0f ) {
		return;
	}
	if ( dt > 0.1f ) {
		dt = 0.1f;
	}

	// shortcut: fixed spring-damper constants per tick, upgrade to per-weapon inertia if needed
	for ( i = 0; i < 3; i++ ) {
		float diff = target[i] - pos[i];
		float acc = diff * stiffness - vel[i] * damping;
		vel[i] += acc * dt;
		pos[i] += vel[i] * dt;
		diff = pos[i] - target[i];
		errSq += diff * diff;
	}

	if ( maxLag > 0.0f && errSq > maxLag * maxLag ) {
		float scale = maxLag / sqrtf( errSq );
		for ( i = 0; i < 3; i++ ) {
			pos[i] = target[i] + ( pos[i] - target[i] ) * scale;
		}
	}
}

static inline float SofiaAI_BurstTighten( float curTightness, float dt, int steadyTarget ) {
	if ( dt <= 0.0f ) {
		return SofiaAI_Clamp01( curTightness );
	}
	if ( steadyTarget ) {
		return SofiaAI_Clamp01( curTightness + 0.65f * dt );
	}
	return SofiaAI_Clamp01( curTightness - 1.20f * dt );
}

static inline void SofiaAI_ExtrapolateLKP(
	const float pos[3],
	const float vel[3],
	float lookaheadSec,
	float maxDist,
	float outPos[3] ) {
	float dx, dy, dz, lenSq;

	if ( !pos || !vel || !outPos ) {
		return;
	}
	if ( lookaheadSec < 0.0f ) {
		lookaheadSec = 0.0f;
	}
	// shortcut: 0.25x Z velocity damping on LKP extrapolation, upgrade to ballistic arc if needed
	dx = vel[0] * lookaheadSec;
	dy = vel[1] * lookaheadSec;
	dz = vel[2] * lookaheadSec * 0.25f;

	lenSq = dx * dx + dy * dy + dz * dz;
	if ( maxDist > 0.0f && lenSq > maxDist * maxDist ) {
		float scale = maxDist / sqrtf( lenSq );
		dx *= scale;
		dy *= scale;
		dz *= scale;
	}

	outPos[0] = pos[0] + dx;
	outPos[1] = pos[1] + dy;
	outPos[2] = pos[2] + dz;
}

typedef enum {
	SOFIA_PERS_ANCHOR = 0,
	SOFIA_PERS_FLANKER,
	SOFIA_PERS_SPRINTER
} sofiaPersonality_t;

typedef struct {
	sofiaPersonality_t archetype;
	float coverHoldMult;
	float flankMult;
	float reactionMult;
} sofiaPersona_t;

static inline void SofiaAI_ComputePersona( int entNum, int originX, int originY, int originZ, sofiaPersona_t *out ) {
	unsigned int h = 2166136261u;
	unsigned int qx = (unsigned int)( originX / 16 );
	unsigned int qy = (unsigned int)( originY / 16 );
	unsigned int qz = (unsigned int)( originZ / 16 );

	if ( !out ) {
		return;
	}

	h ^= (unsigned int)entNum;
	h *= 16777619u;
	h ^= qx;
	h *= 16777619u;
	h ^= qy;
	h *= 16777619u;
	h ^= qz;
	h *= 16777619u;

	out->archetype = (sofiaPersonality_t)( h % 3u );
	switch ( out->archetype ) {
	case SOFIA_PERS_FLANKER:
		out->coverHoldMult = 0.85f + (float)( ( h >> 4 ) & 0x0Fu ) * ( 0.15f / 15.0f );
		out->flankMult     = 1.10f + (float)( ( h >> 8 ) & 0x0Fu ) * ( 0.15f / 15.0f );
		out->reactionMult  = 0.90f + (float)( ( h >> 12 ) & 0x0Fu ) * ( 0.15f / 15.0f );
		break;
	case SOFIA_PERS_SPRINTER:
		out->coverHoldMult = 0.80f + (float)( ( h >> 4 ) & 0x0Fu ) * ( 0.15f / 15.0f );
		out->flankMult     = 1.00f + (float)( ( h >> 8 ) & 0x0Fu ) * ( 0.20f / 15.0f );
		out->reactionMult  = 1.05f + (float)( ( h >> 12 ) & 0x0Fu ) * ( 0.20f / 15.0f );
		break;
	case SOFIA_PERS_ANCHOR:
	default:
		out->coverHoldMult = 1.10f + (float)( ( h >> 4 ) & 0x0Fu ) * ( 0.15f / 15.0f );
		out->flankMult     = 0.80f + (float)( ( h >> 8 ) & 0x0Fu ) * ( 0.15f / 15.0f );
		out->reactionMult  = 0.85f + (float)( ( h >> 12 ) & 0x0Fu ) * ( 0.15f / 15.0f );
		break;
	}
}

static inline int SofiaAI_IsHotSpotActive(
	const float curPos[3],
	const float hotPos[3],
	int hotTimeMs,
	int nowMs,
	int durationMs,
	float radius ) {
	float dx, dy, dz;

	if ( !curPos || !hotPos || hotTimeMs <= 0 || nowMs < hotTimeMs ) {
		return 0;
	}
	if ( ( nowMs - hotTimeMs ) >= durationMs ) {
		return 0;
	}
	dx = curPos[0] - hotPos[0];
	dy = curPos[1] - hotPos[1];
	dz = curPos[2] - hotPos[2];
	return ( ( dx * dx + dy * dy + dz * dz ) <= ( radius * radius ) ) ? 1 : 0;
}

static inline float SofiaAI_DoorPieYawOffset( float progress01, float maxSweepDeg ) {
	float p = SofiaAI_Clamp01( progress01 );
	return sinf( p * 6.2831853f ) * maxSweepDeg;
}

typedef struct {
	float accuracyMult;       /* < 1.0 = tighter spread */
	float reactionScale;      /* < 1.0 = faster reaction */
	float suppressionResist;  /* < 1.0 = harder to suppress */
	float awarenessScale;     /* > 1.0 = wider hearing / faster suspicion */
	float aggressionBonus;    /* > 0.0 = more aggressive utility bias */
} sofiaAiDifficultyProfile_t;

static inline sofiaAiDifficultyProfile_t SofiaAI_DifficultyProfile( int level ) {
	sofiaAiDifficultyProfile_t p;
	if ( level >= 4 ) {
		p.accuracyMult      = 0.45f;
		p.reactionScale     = 0.40f;
		p.suppressionResist = 0.40f;
		p.awarenessScale    = 1.85f;
		p.aggressionBonus   = 0.45f;
	} else if ( level == 3 ) {
		p.accuracyMult      = 0.52f;
		p.reactionScale     = 0.48f;
		p.suppressionResist = 0.48f;
		p.awarenessScale    = 1.72f;
		p.aggressionBonus   = 0.38f;
	} else if ( level == 2 ) {
		p.accuracyMult      = 0.60f;
		p.reactionScale     = 0.55f;
		p.suppressionResist = 0.55f;
		p.awarenessScale    = 1.60f;
		p.aggressionBonus   = 0.30f;
	} else if ( level == 1 ) {
		p.accuracyMult      = 0.78f;
		p.reactionScale     = 0.75f;
		p.suppressionResist = 0.75f;
		p.awarenessScale    = 1.30f;
		p.aggressionBonus   = 0.15f;
	} else {
		p.accuracyMult      = 1.00f;
		p.reactionScale     = 1.00f;
		p.suppressionResist = 1.00f;
		p.awarenessScale    = 1.00f;
		p.aggressionBonus   = 0.00f;
	}
	return p;
}

#endif
