#include <assert.h>
#include <math.h>
#include <stdio.h>
#include "../code/sofia/game/g_sofia_entity_math.h"

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

/* Minimal standalone mirrors of the survival & squad cohesion invariants
   added in code/game/ai_cast_survival.c, code/game/g_combat.c, and
   code/sofia/game/g_sofia_ai.c. */

static int should_activate_special_wave( int shouldStart, int hasSpecialLoper ) {
	return ( shouldStart && hasSpecialLoper ) ? 1 : 0;
}

static int can_alert_entity_spawn( int aiTeam, int spawnedThisWave, int killReq, int activeAI, int maxActiveAI, int waveInProgress ) {
	if ( ( aiTeam != 1 && spawnedThisWave >= killReq ) || activeAI >= maxActiveAI || !waveInProgress ) {
		return 0;
	}
	return 1;
}

static int is_wave_complete( int waveKillCount, int killReq, int wavePending ) {
	return ( waveKillCount >= killReq && !wavePending ) ? 1 : 0;
}

static int should_block_ai_friendly_fire( int sameEnt, int targIsAI, int attackerIsAI, int targTeam, int attackerTeam ) {
	if ( !sameEnt && targIsAI && attackerIsAI && targTeam == attackerTeam ) {
		return 1;
	}
	return 0;
}

static void compute_separation_nudge( int entityNum, const float selfPos[3], const float otherPos[3], float outSep[2] ) {
	const float sepRadius = 56.0f;
	const float sepRadiusSq = sepRadius * sepRadius;
	float dx, dy, dz, distSq, dist, weight;

	outSep[0] = 0.0f;
	outSep[1] = 0.0f;

	dz = selfPos[2] - otherPos[2];
	if ( dz > 48.0f || dz < -48.0f ) {
		return;
	}
	dx = selfPos[0] - otherPos[0];
	dy = selfPos[1] - otherPos[1];
	distSq = dx * dx + dy * dy;
	if ( distSq >= sepRadiusSq ) {
		return;
	}
	if ( distSq < 1.0f ) {
		float angle = (float)( ( entityNum * 137 ) % 360 ) * ( (float)M_PI / 180.0f );
		outSep[0] = cosf( angle );
		outSep[1] = sinf( angle );
	} else {
		dist = sqrtf( distSq );
		weight = ( sepRadius - dist ) / sepRadius;
		outSep[0] = ( dx / dist ) * weight;
		outSep[1] = ( dy / dist ) * weight;
	}
}

static int should_promote_alert_on_near_miss( int currentState, int alertState ) {
	return ( currentState < alertState ) ? alertState : currentState;
}

int main( void ) {
	float sep[2];

	/* Dormant entities retain pending event and unlink processing. */
	assert( SofiaEntity_CanSkipDormantRun( 0, 1, 0, 0, 1, 1 ) );
	assert( SofiaEntity_CanSkipDormantRun( 0, 1, 0, 1, 0, 0 ) );
	assert( !SofiaEntity_CanSkipDormantRun( 1, 1, 0, 1, 0, 0 ) );
	assert( !SofiaEntity_CanSkipDormantRun( 0, 0, 0, 1, 0, 0 ) );
	assert( !SofiaEntity_CanSkipDormantRun( 0, 1, 1, 0, 0, 0 ) );
	assert( !SofiaEntity_CanSkipDormantRun( 0, 1, 0, 1, 1, 0 ) );
	assert( !SofiaEntity_CanSkipDormantRun( 0, 1, 0, 1, 0, 1 ) );

	/* 1. Special wave requires at least one AICHAR_LOPER_SPECIAL entity */
	assert( should_activate_special_wave( 1, 0 ) == 0 );
	assert( should_activate_special_wave( 1, 1 ) == 1 );
	assert( should_activate_special_wave( 0, 1 ) == 0 );

	/* 2. Triggered enemy spawn respects spawnedThisWave >= killReq */
	assert( can_alert_entity_spawn( 0, 10, 10, 2, 6, 1 ) == 0 );
	assert( can_alert_entity_spawn( 0, 9, 10, 2, 6, 1 ) == 1 );
	/* Friendly AI (team 1) ignores enemy wave killReq cap */
	assert( can_alert_entity_spawn( 1, 10, 10, 0, 2, 1 ) == 1 );

	/* 3. Wave completion uses >= so overshoot cannot deadlock */
	assert( is_wave_complete( 10, 10, 0 ) == 1 );
	assert( is_wave_complete( 11, 10, 0 ) == 1 );
	assert( is_wave_complete( 9, 10, 0 ) == 0 );
	assert( is_wave_complete( 10, 10, 1 ) == 0 );

	/* 4. Same-team AI friendly-fire damage guard */
	assert( should_block_ai_friendly_fire( 0, 1, 1, 0, 0 ) == 1 );
	assert( should_block_ai_friendly_fire( 0, 1, 1, 0, 1 ) == 0 );
	assert( should_block_ai_friendly_fire( 0, 0, 1, 0, 0 ) == 0 );
	assert( should_block_ai_friendly_fire( 1, 1, 1, 0, 0 ) == 0 );

	/* 5. Squad separation steering */
	{
		float a[3] = { 0.0f, 0.0f, 0.0f };
		float b[3] = { 28.0f, 0.0f, 0.0f };
		float far[3] = { 64.0f, 0.0f, 0.0f };
		float high[3] = { 0.0f, 0.0f, 60.0f };
		float sepA[2], sepB[2];

		compute_separation_nudge( 10, a, b, sep );
		assert( sep[0] < 0.0f ); /* pushed away from +X */

		compute_separation_nudge( 10, a, far, sep );
		assert( sep[0] == 0.0f && sep[1] == 0.0f );

		compute_separation_nudge( 10, a, high, sep );
		assert( sep[0] == 0.0f && sep[1] == 0.0f );

		/* Exact overlap breaks away deterministically */
		compute_separation_nudge( 10, a, a, sepA );
		compute_separation_nudge( 11, a, a, sepB );
		assert( fabsf( sepA[0] ) + fabsf( sepA[1] ) > 0.5f );
		assert( sepA[0] != sepB[0] || sepA[1] != sepB[1] );
	}

	/* 6. Near-miss promotes relaxed/query guards to ALERT without downgrading combat */
	assert( should_promote_alert_on_near_miss( 0, 2 ) == 2 );
	assert( should_promote_alert_on_near_miss( 1, 2 ) == 2 );
	assert( should_promote_alert_on_near_miss( 2, 2 ) == 2 );
	assert( should_promote_alert_on_near_miss( 3, 2 ) == 3 );

	printf( "PASS: test_sofia_survival_and_squad\n" );
	return 0;
}
