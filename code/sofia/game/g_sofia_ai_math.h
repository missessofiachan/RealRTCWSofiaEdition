#ifndef G_SOFIA_AI_MATH_H
#define G_SOFIA_AI_MATH_H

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

#endif
