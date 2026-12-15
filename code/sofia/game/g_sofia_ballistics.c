#include "../../game/g_local.h"
#include "g_sofia_ai.h"
#include "g_sofia_ballistics.h"
#include "g_sofia_ballistics_math.h"

#define SOFIA_MAX_BALLISTIC_ROUNDS 64

typedef struct {
	qboolean active;
	int attackerNum;
	int weapon;
	float spread;
	int damage;
	vec3_t pos;
	vec3_t vel;
	float gravityScale;
	float dragCoeff;
	int expireTime;
} sofiaBallisticRound_t;

static sofiaBallisticRound_t g_rounds[SOFIA_MAX_BALLISTIC_ROUNDS];
static int g_lastBallisticsTime = 0;

extern qboolean Bullet_Fire_Extended( gentity_t *source, gentity_t *attacker, vec3_t start, vec3_t end, float spread, int damage, int recursion );

static void SofiaBallistics_ClassifyWeapon( int weapon, int *outHeavy, int *outRifle, int *outShotgun, int *outPumpShotgun ) {
	*outHeavy = 0;
	*outRifle = 0;
	*outShotgun = 0;
	*outPumpShotgun = 0;
	switch ( weapon ) {
	case WP_M97:
		*outShotgun = 1;
		*outPumpShotgun = 1;
		break;
	case WP_AUTO5:
		*outShotgun = 1;
		break;
	case WP_MAUSER:
	case WP_SNIPERRIFLE:
	case WP_SNOOPERSCOPE:
	case WP_FG42SCOPE:
	case WP_DELISLESCOPE:
	case WP_M1941:
	case WP_M1941SCOPE:
	case WP_GARAND:
	case WP_MOSIN:
	case WP_G43:
	case WP_MP44:
		*outRifle = 1;
		break;
	case WP_VENOM:
	case WP_FG42:
	case WP_BAR:
	case WP_MG42M:
	case WP_BROWNING:
		*outHeavy = 1;
		break;
	default:
		break;
	}
}

void G_SofiaBallistics_Init( void ) {
	memset( g_rounds, 0, sizeof( g_rounds ) );
	g_lastBallisticsTime = level.time;
}

qboolean G_SofiaBallistics_Fire( gentity_t *ent, const vec3_t muzzlePos, const vec3_t aimEnd, float spread, int damage ) {
	int isHeavy = 0, isRifle = 0, isShotgun = 0, isPump = 0, i;
	sofiaBallisticProfile_t prof;
	vec3_t dir, fwd;
	sofiaBallisticRound_t *slot = NULL;

	if ( !ent || !ent->inuse || !ent->client ) {
		return qfalse;
	}

	SofiaBallistics_ClassifyWeapon( ent->s.weapon, &isHeavy, &isRifle, &isShotgun, &isPump );
	prof = SofiaBallistics_GetProfile( ent->s.weapon, isHeavy, isRifle, isShotgun, isPump );
	if ( !prof.isBallistic ) {
		return qfalse;
	}

	if ( level.time < g_lastBallisticsTime ) {
		G_SofiaBallistics_Init();
	}

	for ( i = 0; i < SOFIA_MAX_BALLISTIC_ROUNDS; i++ ) {
		if ( !g_rounds[i].active ) {
			slot = &g_rounds[i];
			break;
		}
	}
	if ( !slot ) {
		return qfalse;
	}

	VectorSubtract( aimEnd, muzzlePos, fwd );
	if ( VectorNormalize( fwd ) < 0.001f ) {
		AngleVectors( ent->client->ps.viewangles, fwd, NULL, NULL );
	}
	SofiaBallistics_ConvergeDir( muzzlePos, aimEnd, fwd, dir );

	slot->active = qtrue;
	slot->attackerNum = ent->s.number;
	slot->weapon = ent->s.weapon;
	slot->spread = spread;
	slot->damage = damage;
	VectorCopy( muzzlePos, slot->pos );
	VectorScale( dir, prof.muzzleSpeed, slot->vel );
	slot->gravityScale = prof.gravityScale;
	slot->dragCoeff = prof.dragCoeff;
	slot->expireTime = level.time + (int)( prof.maxLifeSec * 1000.0f );
	return qtrue;
}

void G_SofiaBallistics_Tick( void ) {
	int i;
	float dt;

	if ( level.time < g_lastBallisticsTime ) {
		G_SofiaBallistics_Init();
		return;
	}
	if ( level.time == g_lastBallisticsTime ) {
		return;
	}
	dt = (float)( level.time - g_lastBallisticsTime ) * 0.001f;
	g_lastBallisticsTime = level.time;
	if ( dt <= 0.0f ) {
		return;
	}

	for ( i = 0; i < SOFIA_MAX_BALLISTIC_ROUNDS; i++ ) {
		sofiaBallisticRound_t *r = &g_rounds[i];
		vec3_t nextPos;
		trace_t tr;
		gentity_t *attacker;

		if ( !r->active ) {
			continue;
		}
		if ( level.time >= r->expireTime || r->attackerNum < 0 || r->attackerNum >= MAX_GENTITIES ) {
			r->active = qfalse;
			continue;
		}
		attacker = &g_entities[r->attackerNum];
		if ( !attacker->inuse ) {
			r->active = qfalse;
			continue;
		}

		SofiaBallistics_Step( r->pos, r->vel, dt, g_gravity.value, r->gravityScale, r->dragCoeff, nextPos );
		G_SofiaAI_OnBulletTrace( r->attackerNum, r->pos, nextPos );

		trap_Trace( &tr, r->pos, NULL, NULL, nextPos, r->attackerNum, MASK_SHOT );
		if ( tr.fraction < 1.0f ) {
			Bullet_Fire_Extended( attacker, attacker, r->pos, nextPos, r->spread, r->damage, 0 );
			r->active = qfalse;
		} else {
			VectorCopy( nextPos, r->pos );
		}
	}
}
