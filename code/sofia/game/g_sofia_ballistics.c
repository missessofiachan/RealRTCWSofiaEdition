#include "../../game/g_local.h"
#include "g_sofia_ai.h"
#include "g_sofia_ballistics.h"
#include "g_sofia_ballistics_math.h"

#define SOFIA_MAX_BALLISTIC_ROUNDS 256

typedef struct {
	qboolean active;
	int attackerNum;
	int weapon;
	float spread;
	int damage;
	vec3_t pos;
	vec3_t vel;
	float muzzleSpeed;
	float gravityScale;
	float dragCoeff;
	float minDamageRatio;
	int expireTime;
} sofiaBallisticRound_t;

static sofiaBallisticRound_t g_rounds[SOFIA_MAX_BALLISTIC_ROUNDS];
static int g_lastBallisticsTime = 0;
static vmCvar_t g_sofiaBallistics;
static qboolean g_sofiaBallisticsCvarInit = qfalse;

static qboolean G_SofiaBallistics_Enabled( void ) {
	if ( !g_sofiaBallisticsCvarInit ) {
		trap_Cvar_Register( &g_sofiaBallistics, "g_sofiaBallistics", "1", CVAR_ARCHIVE );
		g_sofiaBallisticsCvarInit = qtrue;
	}
	trap_Cvar_Update( &g_sofiaBallistics );
	return ( g_realism.integer != 0 && g_sofiaBallistics.integer != 0 ) ? qtrue : qfalse;
}

extern qboolean Bullet_Fire_Extended( gentity_t *source, gentity_t *attacker, vec3_t start, vec3_t end, float spread, int damage, int recursion );

sofiaBallisticWeapon_t G_SofiaBallistics_MapWeapon( int weapon ) {
	switch ( weapon ) {
	case WP_LUGER:         return SOFIA_BALLISTIC_LUGER;
	case WP_SILENCER:      return SOFIA_BALLISTIC_SILENCER;
	case WP_COLT:
	case WP_AKIMBO:        return SOFIA_BALLISTIC_COLT;
	case WP_TT33:
	case WP_DUAL_TT33:     return SOFIA_BALLISTIC_TT33;
	case WP_REVOLVER:      return SOFIA_BALLISTIC_REVOLVER;
	case WP_HDM:           return SOFIA_BALLISTIC_HDM;

	case WP_MP34:          return SOFIA_BALLISTIC_MP34;
	case WP_MP40:          return SOFIA_BALLISTIC_MP40;
	case WP_THOMPSON:      return SOFIA_BALLISTIC_THOMPSON;
	case WP_STEN:          return SOFIA_BALLISTIC_STEN;
	case WP_PPSH:          return SOFIA_BALLISTIC_PPSH;

	case WP_MAUSER:
	case WP_SNIPERRIFLE:   return SOFIA_BALLISTIC_MAUSER;
	case WP_MOSIN:         return SOFIA_BALLISTIC_MOSIN;
	case WP_M1GARAND:      return SOFIA_BALLISTIC_M1GARAND;
	case WP_G43:           return SOFIA_BALLISTIC_G43;
	case WP_M1941:
	case WP_M1941SCOPE:    return SOFIA_BALLISTIC_M1941;
	case WP_DELISLE:
	case WP_DELISLESCOPE:  return SOFIA_BALLISTIC_DELISLE;
	case WP_GARAND:
	case WP_SNOOPERSCOPE:  return SOFIA_BALLISTIC_SNOOPER;

	case WP_MP44:          return SOFIA_BALLISTIC_MP44;
	case WP_FG42:
	case WP_FG42SCOPE:     return SOFIA_BALLISTIC_FG42;
	case WP_BAR:           return SOFIA_BALLISTIC_BAR;

	case WP_M97:           return SOFIA_BALLISTIC_M97;
	case WP_AUTO5:         return SOFIA_BALLISTIC_AUTO5;
	case WP_M30:           return SOFIA_BALLISTIC_M30;

	case WP_BROWNING:      return SOFIA_BALLISTIC_BROWNING;
	case WP_MG42M:         return SOFIA_BALLISTIC_MG42M;
	case WP_VENOM:         return SOFIA_BALLISTIC_VENOM;
	default:               return SOFIA_BALLISTIC_NONE;
	}
}

sofiaBallisticProfile_t G_SofiaBallistics_GetProfileForWeapon( int weapon ) {
	if ( !G_SofiaBallistics_Enabled() ) {
		return SofiaBallistics_GetWeaponProfile( SOFIA_BALLISTIC_NONE, 0 );
	}
	return SofiaBallistics_GetWeaponProfile( G_SofiaBallistics_MapWeapon( weapon ), 1 );
}

qboolean G_SofiaBallistics_IsSubsonic( int weapon ) {
	sofiaBallisticProfile_t prof = SofiaBallistics_GetWeaponProfile( G_SofiaBallistics_MapWeapon( weapon ), 1 );
	return prof.isSubsonic ? qtrue : qfalse;
}

int G_SofiaBallistics_GetPelletCount( int weapon ) {
	sofiaBallisticProfile_t prof = SofiaBallistics_GetWeaponProfile( G_SofiaBallistics_MapWeapon( weapon ), 1 );
	return ( prof.pelletCount > 0 ) ? prof.pelletCount : 1;
}

void G_SofiaBallistics_Init( void ) {
	memset( g_rounds, 0, sizeof( g_rounds ) );
	g_lastBallisticsTime = level.time;
}

qboolean G_SofiaBallistics_Fire( gentity_t *ent, const vec3_t muzzlePos, const vec3_t aimEnd, float spread, int damage ) {
	int i;
	sofiaBallisticProfile_t prof;
	vec3_t dir, fwd;
	sofiaBallisticRound_t *slot = NULL;

	if ( !ent || !ent->inuse || !ent->client ) {
		return qfalse;
	}
	if ( !G_SofiaBallistics_Enabled() ) {
		return qfalse;
	}

	prof = G_SofiaBallistics_GetProfileForWeapon( ent->s.weapon );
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

	/* Per-weapon battle-zero elevation compensation */
	if ( prof.zeroDist > 0.0f ) {
		float zeroOffsetZ = SofiaBallistics_CalcZeroOffsetZ( prof.muzzleSpeed, g_gravity.value, prof.gravityScale, prof.zeroDist );
		if ( zeroOffsetZ > 0.0f ) {
			dir[2] += zeroOffsetZ / prof.zeroDist;
			VectorNormalize( dir );
		}
	}

	slot->active = qtrue;
	slot->attackerNum = ent->s.number;
	slot->weapon = ent->s.weapon;
	slot->spread = spread * prof.spreadScale;
	slot->damage = damage;
	VectorCopy( muzzlePos, slot->pos );
	VectorScale( dir, prof.muzzleSpeed, slot->vel );
	slot->muzzleSpeed = prof.muzzleSpeed;
	slot->gravityScale = prof.gravityScale;
	slot->dragCoeff = prof.dragCoeff;
	slot->minDamageRatio = prof.minDamageRatio;
	slot->expireTime = level.time + (int)( prof.maxLifeSec * 1000.0f );
	return qtrue;
}

void G_SofiaBallistics_Tick( void ) {
	int i;
	float dt;

	if ( !G_SofiaBallistics_Enabled() ) {
		G_SofiaBallistics_Init();
		return;
	}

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
			float curSpeed = VectorLength( r->vel );
			float dmgScale = SofiaBallistics_DamageScale( curSpeed, r->muzzleSpeed, r->minDamageRatio );
			int hitDamage = (int)( (float)r->damage * dmgScale + 0.5f );

			if ( hitDamage < 1 && r->damage > 0 ) {
				hitDamage = 1;
			}

			Bullet_Fire_Extended( attacker, attacker, r->pos, nextPos, r->spread, hitDamage, 0 );
			r->active = qfalse;
		} else {
			VectorCopy( nextPos, r->pos );
		}
	}
}
