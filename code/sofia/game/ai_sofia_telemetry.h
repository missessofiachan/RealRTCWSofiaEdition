#ifndef AI_SOFIA_TELEMETRY_H
#define AI_SOFIA_TELEMETRY_H

#include <stdio.h>
#include <string.h>

#define SOFIA_TELEM_RING_CAP 32

typedef enum {
	ARCH_TACTICAL = 0,
	ARCH_STEALTH,
	ARCH_SNIPER,
	ARCH_RUSHER
} sofiaPlayerArchetype_t;

typedef struct {
	char map[32];
	int timeMs;
	int isSurvival;
	int wave;
	int directorState;
	float directorIntensity;
	int activeCombatants;
	float avgMorale;
	float lkpBeliefRadius;
	int clearedSectorsPopcount;
	float playbookWeights[4];
	int topUtilityAction;
	sofiaPlayerArchetype_t playerArchetype;
} sofiaTelemRecord_t;

typedef struct {
	sofiaTelemRecord_t records[SOFIA_TELEM_RING_CAP];
	int head;
	int count;
} sofiaTelemRing_t;

static inline sofiaPlayerArchetype_t SofiaTelem_ClassifyArchetype(
	float avgEngageDist,
	float crouchRatio,
	float fireRatio ) {
	if ( crouchRatio >= 0.55f && fireRatio < 0.25f ) return ARCH_STEALTH;
	if ( avgEngageDist >= 780.0f ) return ARCH_SNIPER;
	if ( avgEngageDist <= 320.0f ) return ARCH_RUSHER;
	return ARCH_TACTICAL;
}

static inline const char *SofiaTelem_ArchetypeName( sofiaPlayerArchetype_t a ) {
	switch ( a ) {
	case ARCH_STEALTH:  return "STEALTH";
	case ARCH_SNIPER:   return "SNIPER";
	case ARCH_RUSHER:   return "RUSHER";
	case ARCH_TACTICAL:
	default:            return "TACTICAL";
	}
}

static inline void SofiaTelem_Init( sofiaTelemRing_t *r ) {
	if ( !r ) return;
	memset( r, 0, sizeof( *r ) );
}

static inline void SofiaTelem_Push( sofiaTelemRing_t *r, const sofiaTelemRecord_t *rec ) {
	int idx;
	if ( !r || !rec ) return;
	idx = ( r->head + r->count ) % SOFIA_TELEM_RING_CAP;
	if ( r->count == SOFIA_TELEM_RING_CAP ) {
		r->head = ( r->head + 1 ) % SOFIA_TELEM_RING_CAP;
	} else {
		r->count++;
	}
	r->records[idx] = *rec;
}

static inline int SofiaTelem_FormatJSONL( const sofiaTelemRecord_t *rec, char *out, int outSize ) {
	char safeMap[32];
	int i, j = 0;
	if ( !rec || !out || outSize <= 0 ) return 0;
	for ( i = 0; rec->map[i] && j < 30; i++ ) {
		char c = rec->map[i];
		if ( c == '"' || c == '\\' ) continue;
		safeMap[j++] = c;
	}
	safeMap[j] = '\0';

	return snprintf(
		out,
		(size_t)outSize,
		"{\"map\":\"%s\",\"timeMs\":%d,\"isSurvival\":%d,\"wave\":%d,"
		"\"directorState\":%d,\"directorIntensity\":%.2f,\"activeCombatants\":%d,"
		"\"avgMorale\":%.2f,\"lkpBeliefRadius\":%.1f,\"clearedSectorsPopcount\":%d,"
		"\"playbookWeights\":[%.2f,%.2f,%.2f,%.2f],\"topUtilityAction\":%d,"
		"\"playerArchetypeEstimate\":\"%s\"}\n",
		safeMap,
		rec->timeMs,
		rec->isSurvival,
		rec->wave,
		rec->directorState,
		rec->directorIntensity,
		rec->activeCombatants,
		rec->avgMorale,
		rec->lkpBeliefRadius,
		rec->clearedSectorsPopcount,
		rec->playbookWeights[0],
		rec->playbookWeights[1],
		rec->playbookWeights[2],
		rec->playbookWeights[3],
		rec->topUtilityAction,
		SofiaTelem_ArchetypeName( rec->playerArchetype ) );
}

#endif
