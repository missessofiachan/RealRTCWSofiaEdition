#include "g_local.h"
#include "g_sofia_stealth.h"
#include "g_sofia_stealth_math.h"

typedef struct {
	float suspicion;
	vec3_t lastKnownPos;
	int lastSeenTime;
	qboolean hadLOS;
	qboolean wasAlerted;
} sofiaStealthState_t;

static sofiaStealthState_t g_stealth[MAX_GENTITIES];
static int g_lastMuzzleFlashTime = -10000;
static int g_lastGunfireTime[MAX_GENTITIES];
static float g_sofiaPlayerLight = 1.0f;
static vmCvar_t g_sofiaStealth;
static vmCvar_t g_sofiaExemptBosses;
static qboolean g_sofiaStealthCvarInit = qfalse;

static void G_SofiaStealthEnsureCvar( void ) {
	if ( !g_sofiaStealthCvarInit ) {
		trap_Cvar_Register( &g_sofiaStealth, "g_sofiaStealth", "1", CVAR_ARCHIVE );
		trap_Cvar_Register( &g_sofiaExemptBosses, "g_sofiaExemptBosses", "0", CVAR_ARCHIVE );
		g_sofiaStealthCvarInit = qtrue;
	}
}

extern void AICast_SofiaDeescalate( int entNum );

void G_SofiaStealthInit( void ) {
	memset( g_stealth, 0, sizeof( g_stealth ) );
	memset( g_lastGunfireTime, 0, sizeof( g_lastGunfireTime ) );
	g_lastMuzzleFlashTime = -10000;
	g_sofiaPlayerLight = 1.0f;
	G_SofiaStealthEnsureCvar();
}

void G_SofiaStealth_OnPlayerFire( int weapon ) {
	if ( weapon == WP_SILENCER || weapon == WP_STEN || weapon == WP_SNOOPERSCOPE || weapon == WP_KNIFE ) {
		return;
	}
	g_lastMuzzleFlashTime = level.time;
}

void G_SofiaStealth_OnGunfire( gentity_t *shooter, int weapon ) {
	int isSilenced, isHeavy, i, snum;
	float maxR;

	if ( !shooter ) {
		return;
	}
	snum = shooter->s.number;
	if ( snum == 0 ) {
		G_SofiaStealth_OnPlayerFire( weapon );
	}
	G_SofiaStealthEnsureCvar();
	trap_Cvar_Update( &g_sofiaStealth );
	if ( !g_sofiaStealth.integer || snum < 0 || snum >= MAX_GENTITIES ) {
		return;
	}
	if ( level.time - g_lastGunfireTime[snum] < 500 ) {
		return;
	}
	g_lastGunfireTime[snum] = level.time;

	isSilenced = ( weapon == WP_SILENCER || weapon == WP_STEN || weapon == WP_SNOOPERSCOPE || weapon == WP_KNIFE ) ? 1 : 0;
	isHeavy = ( weapon == WP_MAUSER || weapon == WP_SNIPERRIFLE || weapon == WP_VENOM || weapon == WP_FG42 || weapon == WP_MP44 ) ? 1 : 0;
	maxR = SofiaStealth_GunfireRadius( isSilenced, isHeavy, 0 );

	for ( i = 1; i < level.num_entities; i++ ) {
		gentity_t *ent = &g_entities[i];
		trace_t tr;
		int blocked;
		float dist, rad;
		if ( !ent->inuse || !ent->client || ent->health <= 0 || i == snum ) {
			continue;
		}
		dist = VectorDistance( shooter->r.currentOrigin, ent->r.currentOrigin );
		if ( dist > maxR ) {
			continue;
		}
		trap_Trace( &tr, shooter->r.currentOrigin, NULL, NULL, ent->r.currentOrigin, snum, MASK_SOLID );
		blocked = ( tr.fraction < 1.0f ) ? 1 : 0;
		rad = SofiaStealth_GunfireRadius( isSilenced, isHeavy, blocked );
		if ( dist <= rad ) {
			if ( SofiaStealth_IsCloseGunfire( isSilenced, blocked, dist ) ) {
				vec3_t dir, ang;
				g_stealth[i].suspicion = 1.0f;
				g_stealth[i].wasAlerted = qtrue;
				VectorSubtract( shooter->r.currentOrigin, ent->r.currentOrigin, dir );
				vectoangles( dir, ang );
				ent->client->ps.viewangles[YAW] = ang[YAW];
			} else {
				float bump = blocked ? 0.20f : 0.35f;
				if ( g_stealth[i].suspicion < 0.85f ) {
					g_stealth[i].suspicion += bump;
					if ( g_stealth[i].suspicion > 0.85f ) {
						g_stealth[i].suspicion = 0.85f;
					}
				}
			}
			AICast_AudibleEvent( snum, shooter->r.currentOrigin, rad );
		}
	}
}

// TODO: Shootable lights (OnLightBroken)

static float G_SofiaStealth_GetPlayerVisibility( gentity_t *pl ) {
	int crouched;
	float speed;
	float light = 0.75f;

	if ( !pl || !pl->client ) {
		return 1.0f;
	}
	crouched = ( pl->client->ps.pm_flags & PMF_DUCKED ) ? 1 : 0;
	speed = VectorLength( pl->client->ps.velocity );
	light = SofiaStealth_LightFactor( g_sofiaPlayerLight );
	if ( crouched ) {
		light *= 0.65f;
	}
	light = SofiaStealth_ApplyMuzzleFlash( light, level.time - g_lastMuzzleFlashTime, 1500 );
	return SofiaStealth_CalcVisibility( light, crouched, speed );
}

static qboolean SofiaStealth_IsBossOrSpecial( const gentity_t *ent ) {
	G_SofiaStealthEnsureCvar();
	trap_Cvar_Update( &g_sofiaExemptBosses );
	if ( !g_sofiaExemptBosses.integer || !ent ) {
		return qfalse;
	}
	switch ( ent->aiCharacter ) {
		case AICHAR_ZOMBIE:
		case AICHAR_ZOMBIE_SURV:
		case AICHAR_ZOMBIE_GHOST:
		case AICHAR_ZOMBIE_FLAME:
		case AICHAR_WARZOMBIE:
		case AICHAR_LOPER:
		case AICHAR_LOPER_SPECIAL:
		case AICHAR_PROTOSOLDIER:
		case AICHAR_SUPERSOLDIER:
		case AICHAR_SUPERSOLDIER_LAB:
		case AICHAR_HEINRICH:
		case AICHAR_HELGA:
		case AICHAR_DOG:
		case AICHAR_XSHEPHERD:
		case AICHAR_FLESH:
			return qtrue;
		default:
			return qfalse;
	}
}

qboolean G_SofiaStealth_FilterSight( gentity_t *srcent, gentity_t *destent, qboolean rawVisible ) {
	int idx;
	sofiaStealthState_t *st;
	float dist, vis;

	G_SofiaStealthEnsureCvar();
	trap_Cvar_Update( &g_sofiaStealth );
	if ( !g_sofiaStealth.integer ) {
		return rawVisible;
	}
	if ( !srcent || !destent || destent->s.number != 0 || SofiaStealth_IsBossOrSpecial( srcent ) ) {
		return rawVisible;
	}
	idx = srcent->s.number;
	if ( idx < 0 || idx >= MAX_GENTITIES ) {
		return rawVisible;
	}

	st = &g_stealth[idx];
	dist = VectorDistance( srcent->r.currentOrigin, destent->r.currentOrigin );
	vis = G_SofiaStealth_GetPlayerVisibility( destent );

	if ( rawVisible ) {
		float dt = 0.15f * SofiaStealth_HighAlertFillMult( st->wasAlerted );
		st->suspicion = SofiaStealth_StepSuspicion( st->suspicion, 1, vis, dist, 1500.0f, dt );
		VectorCopy( destent->r.currentOrigin, st->lastKnownPos );
		st->lastSeenTime = level.time;
		st->hadLOS = qtrue;
	} else {
		st->hadLOS = qfalse;
	}

	if ( st->suspicion >= 1.0f ) {
		st->wasAlerted = qtrue;
		G_SofiaAI_QueueRadioAlert( idx, destent->r.currentOrigin );
		return qtrue;
	}
	return qfalse;
}

float G_SofiaStealth_ScaleAudibleRange( int srcnum, vec3_t pos, float range ) {
	gentity_t *ent;
	int crouched = 0, isMetal = 0, isWood = 0, isSoft = 0;
	trace_t tr;
	vec3_t down;

	G_SofiaStealthEnsureCvar();
	trap_Cvar_Update( &g_sofiaStealth );
	if ( !g_sofiaStealth.integer || srcnum != 0 ) {
		return range;
	}

	ent = &g_entities[srcnum];
	if ( ent->inuse && ent->client ) {
		crouched = ( ent->client->ps.pm_flags & PMF_DUCKED ) ? 1 : 0;
	}

	VectorCopy( pos, down );
	down[2] -= 48.0f;
	trap_Trace( &tr, pos, NULL, NULL, down, srcnum, MASK_SOLID );
	if ( tr.fraction < 1.0f ) {
		if ( tr.surfaceFlags & SURF_METAL ) isMetal = 1;
		else if ( tr.surfaceFlags & SURF_WOOD ) isWood = 1;
		else if ( tr.surfaceFlags & ( SURF_GRASS | SURF_CARPET ) ) isSoft = 1;
	}

	return SofiaStealth_CalcNoiseRadius( range, isMetal, isWood, isSoft, crouched, 0 );
}

void G_SofiaStealth_Tick( void ) {
	static int nextTick = 0;
	char buf[512];
	int i, count = 0;
	gentity_t *pl = &g_entities[0];

	G_SofiaStealthEnsureCvar();
	trap_Cvar_Update( &g_sofiaStealth );
	if ( !g_sofiaStealth.integer || level.time < nextTick ) {
		return;
	}
	nextTick = level.time + 100;

	buf[0] = '\0';
	for ( i = 1; i < level.num_entities; i++ ) {
		sofiaStealthState_t *st = &g_stealth[i];
		gentity_t *ent = &g_entities[i];
		if ( !ent->inuse || ent->health <= 0 ) {
			st->suspicion = 0.0f;
			continue;
		}
		if ( !st->hadLOS && st->suspicion > 0.0f ) {
			st->suspicion = SofiaStealth_StepSuspicion( st->suspicion, 0, 1.0f, 0.0f, 1500.0f, 0.1f );
			if ( SofiaStealth_ShouldDeescalate( st->suspicion, level.time - st->lastSeenTime, 30000 ) ) {
				st->suspicion = 0.0f;
				AICast_SofiaDeescalate( i );
			}
		}
		st->hadLOS = qfalse;

		if ( st->suspicion > 0.05f && pl->inuse && pl->client && count < 8 ) {
			vec3_t dir, ang;
			float relYaw;
			VectorSubtract( ent->r.currentOrigin, pl->r.currentOrigin, dir );
			vectoangles( dir, ang );
			relYaw = AngleSubtract( ang[YAW], pl->client->ps.viewangles[YAW] );
			Q_strcat( buf, sizeof( buf ), va( "%s%d,%.2f", count ? " " : "", (int)relYaw, st->suspicion ) );
			count++;
		}
	}

	trap_SendServerCommand( -1, va( "sofia_stealth %s", buf ) );
}

void G_SofiaStealth_SetPlayerLight( float light01 ) {
	if ( light01 < 0.0f ) {
		light01 = 0.0f;
	} else if ( light01 > 1.0f ) {
		light01 = 1.0f;
	}
	g_sofiaPlayerLight = light01;
}
