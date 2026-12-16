#ifndef AI_SOFIA_BELIEF_H
#define AI_SOFIA_BELIEF_H

#include <math.h>

typedef struct {
	float lkpOrigin[3];
	float lkpVelocityHint[3];
	float beliefRadius;
	int lastContactTime;
	unsigned int clearedSectorsBitmask;
} sofiaSquadBelief_t;

static inline void SofiaBelief_Reset( sofiaSquadBelief_t *b, const float origin[3], const float vel[3], int nowMs ) {
	if ( !b ) return;
	if ( origin ) {
		b->lkpOrigin[0] = origin[0];
		b->lkpOrigin[1] = origin[1];
		b->lkpOrigin[2] = origin[2];
	}
	if ( vel ) {
		b->lkpVelocityHint[0] = vel[0];
		b->lkpVelocityHint[1] = vel[1];
		b->lkpVelocityHint[2] = vel[2];
	} else {
		b->lkpVelocityHint[0] = 0.0f;
		b->lkpVelocityHint[1] = 0.0f;
		b->lkpVelocityHint[2] = 0.0f;
	}
	b->beliefRadius = 64.0f;
	b->lastContactTime = nowMs;
	b->clearedSectorsBitmask = 0u;
}

static inline void SofiaBelief_Expand( sofiaSquadBelief_t *b, int nowMs, float maxRadius, float speedEstimate ) {
	float elapsedSec, r;
	if ( !b || b->lastContactTime <= 0 || nowMs < b->lastContactTime ) return;
	elapsedSec = (float)( nowMs - b->lastContactTime ) * 0.001f;
	r = 64.0f + elapsedSec * speedEstimate;
	if ( r > maxRadius ) r = maxRadius;
	if ( r < 64.0f ) r = 64.0f;
	b->beliefRadius = r;
}

static inline int SofiaBelief_AngleToSector( float dx, float dy ) {
	float ang = atan2f( dy, dx ); /* [-pi, pi] */
	if ( ang < 0.0f ) ang += 6.2831853f;
	return (int)( ( ang / 6.2831853f ) * 8.0f ) & 7;
}

static inline void SofiaBelief_MarkSectorCleared( sofiaSquadBelief_t *b, const float observerPos[3] ) {
	int sec;
	if ( !b || !observerPos ) return;
	sec = SofiaBelief_AngleToSector( observerPos[0] - b->lkpOrigin[0], observerPos[1] - b->lkpOrigin[1] );
	b->clearedSectorsBitmask |= ( 1u << sec );
}

static inline int SofiaBelief_PickUnclearedSector( const sofiaSquadBelief_t *b, int preferredSeed ) {
	int i;
	if ( !b ) return 0;
	for ( i = 0; i < 8; i++ ) {
		int sec = ( preferredSeed + i ) & 7;
		if ( ( b->clearedSectorsBitmask & ( 1u << sec ) ) == 0u ) {
			return sec;
		}
	}
	return preferredSeed & 7;
}

static inline void SofiaBelief_SectorTarget( const sofiaSquadBelief_t *b, int sector, float outPos[3] ) {
	float ang;
	if ( !b || !outPos ) return;
	ang = ( (float)( sector & 7 ) + 0.5f ) * ( 6.2831853f / 8.0f );
	outPos[0] = b->lkpOrigin[0] + cosf( ang ) * ( b->beliefRadius * 0.75f );
	outPos[1] = b->lkpOrigin[1] + sinf( ang ) * ( b->beliefRadius * 0.75f );
	outPos[2] = b->lkpOrigin[2];
}

#endif
