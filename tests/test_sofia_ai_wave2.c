#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "../code/sofia/game/ai_sofia_morale.h"
#include "../code/sofia/game/ai_sofia_planner.h"
#include "../code/sofia/game/ai_sofia_telemetry.h"

int main( void ) {
	/* 1. Morale: ally death, lone survivor, shock, recovery, hysteresis */
	sofiaMoraleState_t m;
	SofiaMorale_Init( &m );
	assert( m.band == MORALE_STEADY && m.morale == 1.0f );

	SofiaMorale_OnAllyDeath( &m, 100.0f, 600.0f, 1.0f );
	assert( m.morale < 0.70f );
	SofiaMorale_OnAllyDeath( &m, 100.0f, 600.0f, 1.0f );
	assert( m.band == MORALE_SHAKEN );

	SofiaMorale_OnLoneSurvivor( &m );
	assert( m.band == MORALE_BROKEN );

	float sup, bnd, psh;
	SofiaMorale_UtilityBias( &m, &sup, &bnd, &psh );
	assert( sup > 1.0f && bnd < 0.5f && psh < 0.5f );

	/* Hysteresis: recovering to 0.36 moves BROKEN -> SHAKEN */
	m.morale = 0.36f;
	assert( SofiaMorale_UpdateBand( &m ) == MORALE_SHAKEN );
	m.morale = 0.66f;
	assert( SofiaMorale_UpdateBand( &m ) == MORALE_STEADY );

	/* 2. Room Planner: graph build, alternate flank portal, fallback, timeout */
	sofiaPortalGraph_t g;
	SofiaPlanner_Init( &g );
	float p0[3] = { 0.0f, 0.0f, 0.0f };
	float p1[3] = { 200.0f, 0.0f, 0.0f };
	float p2[3] = { 0.0f, 400.0f, 0.0f };
	int id0 = SofiaPlanner_AddPortal( &g, p0, PORTAL_CONTESTED );
	int id1 = SofiaPlanner_AddPortal( &g, p1, PORTAL_OPEN );
	int id2 = SofiaPlanner_AddPortal( &g, p2, PORTAL_OPEN );
	assert( id0 == 0 && id1 == 1 && id2 == 2 );
	SofiaPlanner_BuildAdjacency( &g, 500.0f );
	assert( g.nodes[0].neighborCount == 2 );

	float lkp[3] = { 10.0f, 10.0f, 0.0f };
	int flank = SofiaPlanner_FindAlternateFlankPortal( &g, id0, lkp );
	assert( flank == id1 ); /* closer to LKP and not contested */

	float squadPos[3] = { 0.0f, 350.0f, 0.0f };
	int fb = SofiaPlanner_FindFallbackPortal( &g, squadPos, lkp );
	assert( fb == id2 ); /* farthest from threat */

	sofiaPlanGoal_t goal = SofiaPlanner_SelectPlan( &g, 0, squadPos, lkp, 1000 );
	assert( goal == PLAN_PIN_AND_FLANK );
	goal = SofiaPlanner_SelectPlan( &g, 1, squadPos, lkp, 2000 );
	assert( goal == PLAN_FALLBACK_REGROUP );

	/* 3. Telemetry: ring buffer wrap, JSONL formatting, archetype classification */
	sofiaTelemRing_t r;
	SofiaTelem_Init( &r );
	sofiaTelemRecord_t rec;
	memset( &rec, 0, sizeof( rec ) );
	strcpy( rec.map, "escape1\"test" );
	rec.timeMs = 5000;
	rec.activeCombatants = 3;
	rec.avgMorale = 0.85f;
	rec.lkpBeliefRadius = 256.0f;
	rec.playbookWeights[0] = 1.1f;
	rec.playbookWeights[1] = 1.0f;
	rec.playbookWeights[2] = 0.9f;
	rec.playbookWeights[3] = 1.0f;
	rec.playerArchetype = SofiaTelem_ClassifyArchetype( 900.0f, 0.1f, 0.5f );
	assert( rec.playerArchetype == ARCH_SNIPER );
	assert( SofiaTelem_ClassifyArchetype( 400.0f, 0.8f, 0.1f ) == ARCH_STEALTH );
	assert( SofiaTelem_ClassifyArchetype( 200.0f, 0.1f, 0.6f ) == ARCH_RUSHER );

	for ( int i = 0; i < SOFIA_TELEM_RING_CAP + 5; i++ ) {
		rec.timeMs = i * 1000;
		SofiaTelem_Push( &r, &rec );
	}
	assert( r.count == SOFIA_TELEM_RING_CAP );

	char json[512];
	int len = SofiaTelem_FormatJSONL( &rec, json, sizeof( json ) );
	assert( len > 0 && strstr( json, "\"map\":\"escape1test\"" ) != NULL );
	assert( strstr( json, "\"playerArchetypeEstimate\":\"SNIPER\"" ) != NULL );

	printf( "ALL WAVE 2 AI TESTS PASSED\n" );
	return 0;
}
