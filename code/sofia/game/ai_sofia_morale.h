#ifndef AI_SOFIA_MORALE_H
#define AI_SOFIA_MORALE_H

typedef enum {
	MORALE_STEADY = 0,
	MORALE_SHAKEN,
	MORALE_BROKEN
} sofiaMoraleBand_t;

typedef struct {
	float morale;
	float shock;
	sofiaMoraleBand_t band;
} sofiaMoraleState_t;

static inline float SofiaMorale_Clamp01( float v ) {
	if ( v < 0.0f ) return 0.0f;
	if ( v > 1.0f ) return 1.0f;
	return v;
}

static inline void SofiaMorale_Init( sofiaMoraleState_t *m ) {
	if ( !m ) return;
	m->morale = 1.0f;
	m->shock = 0.0f;
	m->band = MORALE_STEADY;
}

static inline sofiaMoraleBand_t SofiaMorale_UpdateBand( sofiaMoraleState_t *m ) {
	if ( !m ) return MORALE_STEADY;
	switch ( m->band ) {
	case MORALE_STEADY:
		if ( m->morale < 0.30f ) {
			m->band = MORALE_BROKEN;
		} else if ( m->morale < 0.60f ) {
			m->band = MORALE_SHAKEN;
		}
		break;
	case MORALE_SHAKEN:
		if ( m->morale < 0.30f ) {
			m->band = MORALE_BROKEN;
		} else if ( m->morale >= 0.65f ) {
			m->band = MORALE_STEADY;
		}
		break;
	case MORALE_BROKEN:
	default:
		if ( m->morale >= 0.65f ) {
			m->band = MORALE_STEADY;
		} else if ( m->morale >= 0.35f ) {
			m->band = MORALE_SHAKEN;
		}
		break;
	}
	return m->band;
}

static inline sofiaMoraleBand_t SofiaMorale_OnAllyDeath(
	sofiaMoraleState_t *m,
	float dist,
	float maxHearDist,
	float personalityMult ) {
	float prox, drop;
	if ( !m || maxHearDist <= 0.0f || dist > maxHearDist ) {
		return m ? m->band : MORALE_STEADY;
	}
	prox = 1.0f - SofiaMorale_Clamp01( dist / maxHearDist );
	drop = ( 0.20f + 0.15f * prox ) * personalityMult;
	m->morale = SofiaMorale_Clamp01( m->morale - drop );
	m->shock = SofiaMorale_Clamp01( m->shock + 0.20f * prox );
	return SofiaMorale_UpdateBand( m );
}

static inline sofiaMoraleBand_t SofiaMorale_OnLoneSurvivor( sofiaMoraleState_t *m ) {
	if ( !m ) return MORALE_STEADY;
	m->morale = SofiaMorale_Clamp01( m->morale - 0.25f );
	m->shock = SofiaMorale_Clamp01( m->shock + 0.30f );
	return SofiaMorale_UpdateBand( m );
}

static inline sofiaMoraleBand_t SofiaMorale_OnShock( sofiaMoraleState_t *m, float intensity ) {
	if ( !m ) return MORALE_STEADY;
	m->shock = SofiaMorale_Clamp01( m->shock + intensity );
	m->morale = SofiaMorale_Clamp01( m->morale - intensity * 0.45f );
	return SofiaMorale_UpdateBand( m );
}

static inline sofiaMoraleBand_t SofiaMorale_TickRecovery(
	sofiaMoraleState_t *m,
	float dtSec,
	int inCover,
	int nearbyAllies ) {
	float rate;
	if ( !m || dtSec <= 0.0f ) return m ? m->band : MORALE_STEADY;
	m->shock = SofiaMorale_Clamp01( m->shock - 0.18f * dtSec );
	rate = 0.02f + ( inCover ? 0.03f : 0.0f ) + ( nearbyAllies >= 2 ? 0.04f : 0.0f );
	m->morale = SofiaMorale_Clamp01( m->morale + rate * dtSec );
	return SofiaMorale_UpdateBand( m );
}

static inline void SofiaMorale_UtilityBias(
	const sofiaMoraleState_t *m,
	float *outSuppressMult,
	float *outBoundMult,
	float *outPushMult ) {
	float sup = 1.0f, bnd = 1.0f, psh = 1.0f;
	if ( m ) {
		if ( m->band == MORALE_SHAKEN ) {
			sup = 1.25f;
			bnd = 0.65f;
			psh = 0.60f;
		} else if ( m->band == MORALE_BROKEN ) {
			sup = 1.35f;
			bnd = 0.20f;
			psh = 0.15f;
		}
	}
	if ( outSuppressMult ) *outSuppressMult = sup;
	if ( outBoundMult ) *outBoundMult = bnd;
	if ( outPushMult ) *outPushMult = psh;
}

#endif
