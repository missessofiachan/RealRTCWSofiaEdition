#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "../code/sofia/game/ai_sofia_utility.h"
#include "../code/sofia/game/ai_sofia_belief.h"
#include "../code/sofia/game/ai_sofia_director.h"

int main( void ) {
	/* 1. Utility Scorer: range bias, inertia, zero-gates, staleness anti-camping */
	sofiaUtilityInput_t u;
	float scores[UTILITY_ACTION_COUNT];
	memset( &u, 0, sizeof( u ) );
	u.distToPlayer = 450.0f;
	u.preferredDist = 450.0f;
	u.canAdvanceSlot = 1;
	u.canFlankSlot = 1;
	u.canGrenadeSlot = 1;
	u.hasGrenade = 1;
	u.hasLkp = 1;
	u.playbookMult[0] = u.playbookMult[1] = u.playbookMult[2] = u.playbookMult[3] = 1.0f;

	/* Reload cover dominates when needsReload is set */
	u.needsReload = 1;
	assert( SofiaUtil_SelectAction( &u, scores ) == UTILITY_RELOAD_COVER );
	u.needsReload = 0;

	/* Indoor / friendly-in-blast hard-gates grenade flush to 0.0 */
	u.indoorBlocked = 1;
	SofiaUtil_SelectAction( &u, scores );
	assert( scores[UTILITY_FLUSH_GRENADE] == 0.0f );
	u.indoorBlocked = 0;
	u.friendlyInBlast = 1;
	SofiaUtil_SelectAction( &u, scores );
	assert( scores[UTILITY_FLUSH_GRENADE] == 0.0f );
	u.friendlyInBlast = 0;

	/* Staleness anti-camping ramps down SUPPRESS and promotes FLANK/FLUSH */
	u.stalenessSec = 0.0f;
	u.currentAction = UTILITY_SUPPRESS;
	SofiaUtil_SelectAction( &u, scores );
	float freshSuppress = scores[UTILITY_SUPPRESS];
	u.stalenessSec = 10.0f;
	sofiaUtilityAction_t staleAct = SofiaUtil_SelectAction( &u, scores );
	assert( scores[UTILITY_SUPPRESS] < freshSuppress );
	assert( staleAct != UTILITY_SUPPRESS );

	/* 2. Expanding & Pruned LKP Belief Model */
	sofiaSquadBelief_t b;
	float origin[3] = { 100.0f, 100.0f, 0.0f };
	float vel[3] = { 100.0f, 0.0f, 0.0f };
	SofiaBelief_Reset( &b, origin, vel, 1000 );
	assert( b.beliefRadius == 64.0f );
	assert( b.clearedSectorsBitmask == 0u );

	SofiaBelief_Expand( &b, 5000, 512.0f, 100.0f );
	assert( fabsf( b.beliefRadius - 464.0f ) < 0.01f );
	SofiaBelief_Expand( &b, 20000, 512.0f, 100.0f );
	assert( b.beliefRadius == 512.0f );

	float obs[3] = { 200.0f, 100.0f, 0.0f }; /* +X = sector 0 */
	SofiaBelief_MarkSectorCleared( &b, obs );
	assert( ( b.clearedSectorsBitmask & 1u ) != 0u );
	assert( SofiaBelief_PickUnclearedSector( &b, 0 ) != 0 );

	SofiaBelief_Reset( &b, origin, vel, 21000 );
	assert( b.beliefRadius == 64.0f && b.clearedSectorsBitmask == 0u );

	/* 3. Dynamic Scripting & 1D AI Director */
	sofiaDynamicScripting_t ds;
	SofiaDir_InitScripting( &ds );
	SofiaDir_UpdatePlaybook( &ds, PLAYBOOK_GRENADE_FLUSH, 0.5f );
	assert( ds.weights[PLAYBOOK_GRENADE_FLUSH] > 1.0f );
	assert( ds.weights[PLAYBOOK_GRENADE_FLUSH] <= 2.0f );
	for ( int k = 0; k < 10; k++ ) {
		SofiaDir_UpdatePlaybook( &ds, PLAYBOOK_AGGRESSIVE_PUSH, -0.5f );
	}
	assert( ds.weights[PLAYBOOK_AGGRESSIVE_PUSH] >= 0.5f );

	sofiaDirector_t dir;
	SofiaDir_InitDirector( &dir );
	assert( dir.state == DIRECTOR_BUILD_UP );
	SofiaDir_UpdateDirector( &dir, 0.85f, 0.0f, 4000 );
	assert( dir.state == DIRECTOR_PEAK );
	SofiaDir_UpdateDirector( &dir, -0.50f, 0.0f, 9000 );
	assert( dir.state == DIRECTOR_RELAX );
	SofiaDir_UpdateDirector( &dir, 0.0f, 0.0f, 16000 );
	assert( dir.state == DIRECTOR_BUILD_UP );

	printf( "ALL TACTICAL AI TESTS PASSED\n" );
	return 0;
}
