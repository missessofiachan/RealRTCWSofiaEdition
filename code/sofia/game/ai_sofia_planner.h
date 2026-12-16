#ifndef AI_SOFIA_PLANNER_H
#define AI_SOFIA_PLANNER_H

#include <math.h>
#include <string.h>

#define SOFIA_MAX_PORTALS 64
#define SOFIA_MAX_PORTAL_NEIGHBORS 6

typedef enum {
	PORTAL_OPEN = 0,
	PORTAL_CLOSED,
	PORTAL_CONTESTED,
	PORTAL_SUPPRESSED
} sofiaPortalStatus_t;

typedef enum {
	PLAN_NONE = 0,
	PLAN_PIN_AND_FLANK,
	PLAN_CLEAR_ROOM,
	PLAN_FLUSH_CHOKEPOINT,
	PLAN_FALLBACK_REGROUP
} sofiaPlanGoal_t;

typedef struct {
	float origin[3];
	sofiaPortalStatus_t status;
	int neighborCount;
	int neighbors[SOFIA_MAX_PORTAL_NEIGHBORS];
} sofiaPortalNode_t;

typedef struct {
	int count;
	sofiaPortalNode_t nodes[SOFIA_MAX_PORTALS];
	sofiaPlanGoal_t activeGoal;
	int primaryPortal;
	int flankPortal;
	int planStartTimeMs;
} sofiaPortalGraph_t;

static inline void SofiaPlanner_Init( sofiaPortalGraph_t *g ) {
	if ( !g ) return;
	memset( g, 0, sizeof( *g ) );
	g->primaryPortal = -1;
	g->flankPortal = -1;
}

static inline int SofiaPlanner_AddPortal( sofiaPortalGraph_t *g, const float origin[3], sofiaPortalStatus_t status ) {
	sofiaPortalNode_t *n;
	if ( !g || !origin || g->count >= SOFIA_MAX_PORTALS ) return -1;
	n = &g->nodes[g->count];
	n->origin[0] = origin[0];
	n->origin[1] = origin[1];
	n->origin[2] = origin[2];
	n->status = status;
	n->neighborCount = 0;
	return g->count++;
}

static inline float SofiaPlanner_DistSq( const float a[3], const float b[3] ) {
	float dx = a[0] - b[0];
	float dy = a[1] - b[1];
	float dz = a[2] - b[2];
	return dx * dx + dy * dy + dz * dz;
}

static inline void SofiaPlanner_BuildAdjacency( sofiaPortalGraph_t *g, float maxLinkDist ) {
	int i, j;
	float maxSq = maxLinkDist * maxLinkDist;
	if ( !g ) return;
	for ( i = 0; i < g->count; i++ ) {
		g->nodes[i].neighborCount = 0;
		for ( j = 0; j < g->count; j++ ) {
			if ( i == j ) continue;
			if ( SofiaPlanner_DistSq( g->nodes[i].origin, g->nodes[j].origin ) <= maxSq ) {
				if ( g->nodes[i].neighborCount < SOFIA_MAX_PORTAL_NEIGHBORS ) {
					g->nodes[i].neighbors[g->nodes[i].neighborCount++] = j;
				}
			}
		}
	}
}

static inline int SofiaPlanner_FindNearestPortal( const sofiaPortalGraph_t *g, const float pos[3] ) {
	int i, best = -1;
	float bestSq = 1e18f;
	if ( !g || !pos ) return -1;
	for ( i = 0; i < g->count; i++ ) {
		float dSq = SofiaPlanner_DistSq( g->nodes[i].origin, pos );
		if ( dSq < bestSq ) {
			bestSq = dSq;
			best = i;
		}
	}
	return best;
}

static inline int SofiaPlanner_FindAlternateFlankPortal(
	const sofiaPortalGraph_t *g,
	int contestedPortal,
	const float lkp[3] ) {
	int i, best = -1;
	float bestSq = 1e18f;
	const sofiaPortalNode_t *src;
	if ( !g || contestedPortal < 0 || contestedPortal >= g->count || !lkp ) return -1;
	src = &g->nodes[contestedPortal];
	for ( i = 0; i < src->neighborCount; i++ ) {
		int nb = src->neighbors[i];
		if ( nb < 0 || nb >= g->count ) continue;
		if ( g->nodes[nb].status == PORTAL_CONTESTED ) continue;
		float dSq = SofiaPlanner_DistSq( g->nodes[nb].origin, lkp );
		if ( dSq < bestSq ) {
			bestSq = dSq;
			best = nb;
		}
	}
	return best;
}

static inline int SofiaPlanner_FindFallbackPortal(
	const sofiaPortalGraph_t *g,
	const float selfPos[3],
	const float threatPos[3] ) {
	int i, best = -1;
	float bestScore = -1e18f;
	if ( !g || !selfPos || !threatPos ) return -1;
	for ( i = 0; i < g->count; i++ ) {
		float dThreat, dSelf, score;
		if ( g->nodes[i].status == PORTAL_CONTESTED ) continue;
		dThreat = sqrtf( SofiaPlanner_DistSq( g->nodes[i].origin, threatPos ) );
		dSelf = sqrtf( SofiaPlanner_DistSq( g->nodes[i].origin, selfPos ) );
		score = dThreat - dSelf * 0.5f;
		if ( score > bestScore ) {
			bestScore = score;
			best = i;
		}
	}
	return best;
}

static inline sofiaPlanGoal_t SofiaPlanner_SelectPlan(
	sofiaPortalGraph_t *g,
	int anyBrokenMorale,
	const float squadPos[3],
	const float lkp[3],
	int nowMs ) {
	if ( !g || g->count == 0 || !squadPos || !lkp ) return PLAN_NONE;

	if ( g->activeGoal != PLAN_NONE && ( nowMs - g->planStartTimeMs ) > 8000 ) {
		if ( g->flankPortal >= 0 && g->flankPortal < g->count ) {
			g->nodes[g->flankPortal].status = PORTAL_CONTESTED;
		}
		g->activeGoal = PLAN_NONE;
		g->flankPortal = -1;
	}

	if ( anyBrokenMorale ) {
		g->activeGoal = PLAN_FALLBACK_REGROUP;
		g->flankPortal = SofiaPlanner_FindFallbackPortal( g, squadPos, lkp );
		g->planStartTimeMs = nowMs;
		return g->activeGoal;
	}

	if ( g->activeGoal == PLAN_NONE ) {
		int prim = SofiaPlanner_FindNearestPortal( g, lkp );
		if ( prim >= 0 ) {
			int flank = SofiaPlanner_FindAlternateFlankPortal( g, prim, lkp );
			g->primaryPortal = prim;
			g->flankPortal = flank;
			g->activeGoal = ( flank >= 0 ) ? PLAN_PIN_AND_FLANK : PLAN_FLUSH_CHOKEPOINT;
			g->planStartTimeMs = nowMs;
		}
	}
	return g->activeGoal;
}

#endif
