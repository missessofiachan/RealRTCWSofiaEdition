#ifndef AI_SOFIA_UTILITY_H
#define AI_SOFIA_UTILITY_H

#include <math.h>

typedef enum {
	UTILITY_SUPPRESS = 0,
	UTILITY_BOUND_COVER,
	UTILITY_FLANK_DOORWAY,
	UTILITY_FLUSH_GRENADE,
	UTILITY_RELOAD_COVER,
	UTILITY_PUSH_LKP,
	UTILITY_ACTION_COUNT
} sofiaUtilityAction_t;

typedef struct {
	float distToPlayer;
	float preferredDist;
	float suppression;
	float stalenessSec;
	int needsReload;
	int hasGrenade;
	int indoorBlocked;
	int friendlyInBlast;
	int friendlyInLof;
	int hasAcousticFlank;
	int hasLkp;
	int isPinned;
	int canAdvanceSlot;
	int canFlankSlot;
	int canGrenadeSlot;
	sofiaUtilityAction_t currentAction;
	int seed;
	float playbookMult[4]; /* 0: suppress_flank, 1: grenade_flush, 2: aggressive_push, 3: defensive_bound */
} sofiaUtilityInput_t;

static inline float SofiaUtil_Clamp01( float v ) {
	if ( v < 0.0f ) return 0.0f;
	if ( v > 1.0f ) return 1.0f;
	return v;
}

static inline float SofiaUtil_Jitter( int seed, int actionIdx ) {
	unsigned int h = (unsigned int)( seed * 2654435761u ) ^ (unsigned int)( actionIdx * 2246822519u );
	float norm = (float)( h & 0xFFu ) / 255.0f;
	return ( norm - 0.5f ) * 0.10f; /* [-0.05, +0.05] */
}

static inline float SofiaUtil_RangeCloseBias( float dist, float preferredDist ) {
	if ( preferredDist <= 1.0f ) return 0.5f;
	if ( dist <= preferredDist ) return 0.15f;
	return SofiaUtil_Clamp01( ( dist - preferredDist ) / 600.0f );
}

static inline float SofiaUtil_RangeHoldBias( float dist, float preferredDist ) {
	float diff = fabsf( dist - preferredDist );
	return SofiaUtil_Clamp01( 1.0f - ( diff / 800.0f ) );
}

static inline sofiaUtilityAction_t SofiaUtil_SelectAction(
	const sofiaUtilityInput_t *in,
	float *outScores ) {
	float scores[UTILITY_ACTION_COUNT];
	int i;
	sofiaUtilityAction_t best = UTILITY_SUPPRESS;
	float bestScore = -1.0f;
	float stalenessFactor;

	if ( !in ) {
		return UTILITY_SUPPRESS;
	}

	stalenessFactor = SofiaUtil_Clamp01( ( in->stalenessSec - 6.0f ) / 4.0f );

	/* 1. UTILITY_SUPPRESS */
	scores[UTILITY_SUPPRESS] = in->friendlyInLof ? 0.0f :
		( 0.45f * SofiaUtil_RangeHoldBias( in->distToPlayer, in->preferredDist ) +
		  0.25f * ( 1.0f - in->suppression ) );
	scores[UTILITY_SUPPRESS] *= ( 1.0f - 0.70f * stalenessFactor );
	scores[UTILITY_SUPPRESS] *= in->playbookMult[0];

	/* 2. UTILITY_BOUND_COVER */
	scores[UTILITY_BOUND_COVER] = ( in->isPinned || !in->canAdvanceSlot ) ? 0.0f :
		( 0.50f * SofiaUtil_RangeCloseBias( in->distToPlayer, in->preferredDist ) +
		  0.25f * stalenessFactor );
	scores[UTILITY_BOUND_COVER] *= in->playbookMult[3];

	/* 3. UTILITY_FLANK_DOORWAY */
	scores[UTILITY_FLANK_DOORWAY] = ( in->isPinned || !in->canFlankSlot ) ? 0.0f :
		( 0.35f + ( in->hasAcousticFlank ? 0.25f : 0.0f ) + 0.30f * stalenessFactor );
	scores[UTILITY_FLANK_DOORWAY] *= in->playbookMult[0];

	/* 4. UTILITY_FLUSH_GRENADE */
	if ( !in->hasGrenade || in->indoorBlocked || in->friendlyInBlast || !in->canGrenadeSlot ||
		 in->distToPlayer < 220.0f || in->distToPlayer > 950.0f ) {
		scores[UTILITY_FLUSH_GRENADE] = 0.0f;
	} else {
		scores[UTILITY_FLUSH_GRENADE] = ( 0.40f + 0.45f * stalenessFactor ) * in->playbookMult[1];
	}

	/* 5. UTILITY_RELOAD_COVER */
	scores[UTILITY_RELOAD_COVER] = in->needsReload ? ( 0.85f + 0.15f * in->suppression ) : 0.0f;

	/* 6. UTILITY_PUSH_LKP */
	scores[UTILITY_PUSH_LKP] = ( !in->hasLkp || in->isPinned ) ? 0.0f :
		( 0.30f + 0.35f * stalenessFactor ) * in->playbookMult[2];

	for ( i = 0; i < UTILITY_ACTION_COUNT; i++ ) {
		if ( scores[i] > 0.0f ) {
			if ( i == (int)in->currentAction ) {
				scores[i] += 0.20f; /* Inertia bonus */
			}
			scores[i] += SofiaUtil_Jitter( in->seed, i );
			scores[i] = SofiaUtil_Clamp01( scores[i] );
		}
		if ( outScores ) {
			outScores[i] = scores[i];
		}
		if ( scores[i] > bestScore ) {
			bestScore = scores[i];
			best = (sofiaUtilityAction_t)i;
		}
	}

	return best;
}

#endif
