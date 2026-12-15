#include "g_local.h"
#include "../botlib/botlib.h"
#include "../botlib/be_aas.h"
#include "../botlib/be_ea.h"
#include "../botlib/be_ai_gen.h"
#include "../botlib/be_ai_goal.h"
#include "../botlib/be_ai_move.h"
#include "../botlib/botai.h"
#include "ai_cast.h"
#include "g_sofia_ai.h"
#include "g_sofia_stealth.h"
#include "g_sofia_stealth_math.h"
#include "g_sofia_acoustic_path_math.h"

#define SOFIA_STEALTH_TICK_MS 100
#define SOFIA_LOS_GRACE_MS 250
#define SOFIA_DEESCALATE_DELAY_MS 30000
#define SOFIA_MUZZLE_FLASH_MS 1500
#define SOFIA_GUNFIRE_COOLDOWN_MS 500
#define SOFIA_MAX_SIGHT_DIST 1500.0f
#define SOFIA_PROXIMITY_VIS_RADIUS 180.0f
#define SOFIA_MAX_HUD_INDICATORS 8

typedef struct {
	float suspicion;
	vec3_t lastKnownPos;
	int lastSeenTime;
	int lastSightCheckTime;
	qboolean hadLOS;
	qboolean wasAlerted;
	qboolean needsDeescalate;
} sofiaStealthState_t;

typedef struct {
	int yaw;
	float suspicion;
} sofiaHudEntry_t;

static sofiaStealthState_t g_stealth[MAX_GENTITIES];
static int g_lastGunfireTime[MAX_GENTITIES];
static int g_lastMuzzleFlashTime = -10000;
static float g_sofiaPlayerLight = 1.0f;
static int g_nextStealthTick = 0;
static int g_lastStealthLevelTime = 0;
static int g_cachedVisTime = -1;
static float g_cachedPlayerVis = 1.0f;
static int g_cachedFloorTraceTime = -1;
static vec3_t g_cachedFloorTracePos;
static int g_cachedFloorSurfFlags = 0;
static char g_lastSentHud[512] = "";
static qboolean g_hudForceSync = qtrue;

static vmCvar_t g_sofiaStealth;
static vmCvar_t g_sofiaExemptBosses;
static qboolean g_sofiaStealthCvarInit = qfalse;

extern void AICast_SofiaDeescalate( int entNum );

static void G_SofiaStealthEnsureCvar( void ) {
	if ( !g_sofiaStealthCvarInit ) {
		trap_Cvar_Register( &g_sofiaStealth, "g_sofiaStealth", "1", CVAR_ARCHIVE );
		trap_Cvar_Register( &g_sofiaExemptBosses, "g_sofiaExemptBosses", "0", CVAR_ARCHIVE );
		g_sofiaStealthCvarInit = qtrue;
	}
}

static void G_SofiaStealthUpdateCvars( void ) {
	G_SofiaStealthEnsureCvar();
	trap_Cvar_Update( &g_sofiaStealth );
	trap_Cvar_Update( &g_sofiaExemptBosses );
}

static void SofiaStealth_ResetGunfireTimes( int baseTime ) {
	int i;
	int initial = baseTime - 10000;
	for ( i = 0; i < MAX_GENTITIES; i++ ) {
		g_lastGunfireTime[i] = initial;
	}
}

static void SofiaStealth_SyncTimers( void ) {
	if ( level.time < g_lastStealthLevelTime ) {
		/* Quickload or map restart moved level.time backward; clear stale state */
		memset( g_stealth, 0, sizeof( g_stealth ) );
		SofiaStealth_ResetGunfireTimes( level.time );
		g_lastMuzzleFlashTime = level.time - 10000;
		g_nextStealthTick = 0;
		g_cachedVisTime = -1;
		g_cachedFloorTraceTime = -1;
		g_lastSentHud[0] = '\0';
		g_hudForceSync = qtrue;
	}
	g_lastStealthLevelTime = level.time;
}

static qboolean SofiaStealth_IsBossOrSpecial( const gentity_t *ent ) {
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

static qboolean SofiaStealth_IsActionAllowed( int entNum ) {
	cast_state_t *cs = AICast_GetCastState( entNum );
	if ( !cs || !cs->bs ) {
		return qfalse;
	}
	if ( cs->aiFlags & AIFL_DENYACTION ) {
		return qfalse;
	}
	return qtrue;
}

static qboolean SofiaStealth_IsSilencedWeapon( int weapon ) {
	switch ( weapon ) {
	case WP_SILENCER:
	case WP_STEN:
	case WP_SNOOPERSCOPE:
	case WP_KNIFE:
		return qtrue;
	default:
		return qfalse;
	}
}

static qboolean SofiaStealth_IsHeavyWeapon( int weapon ) {
	switch ( weapon ) {
	case WP_MAUSER:
	case WP_SNIPERRIFLE:
	case WP_VENOM:
	case WP_FG42:
	case WP_MP44:
	case WP_PANZERFAUST:
		return qtrue;
	default:
		return qfalse;
	}
}

void G_SofiaStealthInit( void ) {
	memset( g_stealth, 0, sizeof( g_stealth ) );
	SofiaStealth_ResetGunfireTimes( 0 );
	g_lastMuzzleFlashTime = -10000;
	g_sofiaPlayerLight = 1.0f;
	g_nextStealthTick = 0;
	g_lastStealthLevelTime = 0;
	g_cachedVisTime = -1;
	g_cachedFloorTraceTime = -1;
	g_lastSentHud[0] = '\0';
	g_hudForceSync = qtrue;
	G_SofiaStealthUpdateCvars();
}

void G_SofiaStealth_OnPlayerFire( int weapon ) {
	SofiaStealth_SyncTimers();
	if ( SofiaStealth_IsSilencedWeapon( weapon ) ) {
		return;
	}
	g_lastMuzzleFlashTime = level.time;
}

static int SofiaStealth_TraceCallback( const float start[3], const float end[3], int passEntNum, float *outFraction, int *outSurfFlags, void *ctx ) {
	trace_t tr;
	(void)ctx;
	trap_Trace( &tr, start, NULL, NULL, end, passEntNum, MASK_SOLID );
	if ( outFraction ) {
		*outFraction = tr.fraction;
	}
	if ( outSurfFlags ) {
		*outSurfFlags = tr.surfaceFlags;
	}
	return ( tr.startsolid || tr.allsolid || tr.fraction < 1.0f ) ? 1 : 0;
}

void G_SofiaStealth_OnGunfire( gentity_t *shooter, int weapon ) {
	int isSilenced, isHeavy, i, snum;
	float maxR, maxHeardRad = 0.0f;
	vec3_t shootEye;
	gentity_t *pl = &g_entities[0];

	if ( !shooter ) {
		return;
	}

	G_SofiaStealthUpdateCvars();
	SofiaStealth_SyncTimers();

	snum = shooter->s.number;
	if ( snum == 0 ) {
		G_SofiaStealth_OnPlayerFire( weapon );
	}
	if ( !g_sofiaStealth.integer || snum < 0 || snum >= MAX_GENTITIES ) {
		return;
	}
	if ( weapon == WP_KNIFE ) {
		return;
	}
	/* Ignore enemy-vs-monster firefights (e.g. Catacombs/Crypt) when player is not the target */
	if ( snum != 0 && shooter->enemy != pl ) {
		return;
	}
	if ( level.time - g_lastGunfireTime[snum] < SOFIA_GUNFIRE_COOLDOWN_MS ) {
		return;
	}
	g_lastGunfireTime[snum] = level.time;

	isSilenced = SofiaStealth_IsSilencedWeapon( weapon ) ? 1 : 0;
	isHeavy = SofiaStealth_IsHeavyWeapon( weapon ) ? 1 : 0;
	maxR = SofiaStealth_GunfireRadius( isSilenced, isHeavy, 0 );
	if ( maxR <= 0.0f ) {
		return;
	}

	VectorCopy( shooter->r.currentOrigin, shootEye );
	shootEye[2] += 32.0f;

	for ( i = 1; i < level.num_entities; i++ ) {
		gentity_t *ent = &g_entities[i];
		sofiaStealthState_t *st = &g_stealth[i];
		vec3_t listenerEye;
		trace_t tr;
		int blocked;
		float distSq, dist, rad;

		if ( !ent->inuse || !ent->client || ent->health <= 0 || i == snum ) {
			continue;
		}
		if ( SofiaStealth_IsBossOrSpecial( ent ) ) {
			continue;
		}
		/* Never build stealth suspicion on allies friendly to the player */
		if ( pl->inuse && ent->aiTeam == pl->aiTeam ) {
			continue;
		}

		distSq = DistanceSquared( shooter->r.currentOrigin, ent->r.currentOrigin );
		if ( distSq > maxR * maxR ) {
			continue;
		}
		dist = sqrtf( distSq );

		VectorCopy( ent->r.currentOrigin, listenerEye );
		listenerEye[2] += 32.0f;
		{
			sofiaAcousticPath_t path;
			SofiaAcoustic_EvalPath( shootEye, listenerEye, snum, SofiaStealth_TraceCallback, NULL, &path );
			blocked = ( path.type != SOFIA_ACOUSTIC_CLEAR ) ? 1 : 0;
			rad = SofiaAcoustic_ScaleHearingRadius( maxR, &path );

			if ( dist <= rad ) {
				G_SofiaAI_NotifyInterrupt( i );
				if ( rad > maxHeardRad ) {
					maxHeardRad = rad;
				}
				VectorCopy( path.apparentPos, st->lastKnownPos );
				st->lastSeenTime = level.time;
				st->needsDeescalate = qtrue;
				if ( snum == 0 ) {
					G_SofiaAI_SetAcousticCue( i, path.apparentPos, path.incomingDir, (int)path.type );
				}

				if ( SofiaStealth_IsCloseGunfire( isSilenced, blocked, dist ) ) {
					st->suspicion = 1.0f;
					st->wasAlerted = qtrue;
					if ( SofiaStealth_IsActionAllowed( i ) ) {
						vec3_t ang;
						cast_state_t *cs = AICast_GetCastState( i );
						vectoangles( path.incomingDir, ang );
						ent->client->ps.viewangles[YAW] = ang[YAW];
						if ( cs ) {
							cs->ideal_viewangles[YAW] = ang[YAW];
						}
					}
					if ( snum == 0 ) {
						G_SofiaAI_QueueRadioAlert( i, path.apparentPos );
					}
				} else {
					float baseBump = blocked ? 0.28f : 0.35f;
					float bump = SofiaAcoustic_ScaleSuspicionBump( baseBump, &path );
					if ( st->suspicion < 0.85f ) {
						st->suspicion += bump;
						if ( st->suspicion > 0.85f ) {
							st->suspicion = 0.85f;
						}
					}
				}
			}
		}
	}

	/* Emit audible event once instead of N times inside the listener loop */
	if ( maxHeardRad > 0.0f ) {
		AICast_AudibleEvent( snum, shooter->r.currentOrigin, maxHeardRad );
	}
}

// TODO: Shootable lights (OnLightBroken)

static float G_SofiaStealth_GetPlayerVisibility( gentity_t *pl ) {
	int crouched;
	int flashAge;
	float speed;
	float light;

	if ( !pl || !pl->client ) {
		return 1.0f;
	}
	if ( g_cachedVisTime == level.time ) {
		return g_cachedPlayerVis;
	}
	crouched = ( pl->client->ps.pm_flags & PMF_DUCKED ) ? 1 : 0;
	speed = VectorLength( pl->client->ps.velocity );
	light = SofiaStealth_LightFactor( g_sofiaPlayerLight );
	flashAge = level.time - g_lastMuzzleFlashTime;
	if ( flashAge < 0 ) {
		flashAge = SOFIA_MUZZLE_FLASH_MS + 1;
	}
	light = SofiaStealth_ApplyMuzzleFlash( light, flashAge, SOFIA_MUZZLE_FLASH_MS );
	/* SofiaStealth_CalcVisibility already applies the 0.55x crouch stance multiplier */
	g_cachedPlayerVis = SofiaStealth_CalcVisibility( light, crouched, speed );
	g_cachedVisTime = level.time;
	return g_cachedPlayerVis;
}

qboolean G_SofiaStealth_FilterSight( gentity_t *srcent, gentity_t *destent, qboolean rawVisible ) {
	int idx;
	sofiaStealthState_t *st;

	G_SofiaStealthEnsureCvar();
	SofiaStealth_SyncTimers();
	if ( !g_sofiaStealth.integer ) {
		return rawVisible;
	}
	if ( !srcent || !destent || destent->s.number != 0 ) {
		return rawVisible;
	}
	if ( !srcent->inuse || !srcent->client || srcent->health <= 0 || srcent->aiTeam == destent->aiTeam ) {
		return rawVisible;
	}
	if ( SofiaStealth_IsBossOrSpecial( srcent ) ) {
		return rawVisible;
	}
	idx = srcent->s.number;
	if ( idx <= 0 || idx >= MAX_GENTITIES ) {
		return rawVisible;
	}

	st = &g_stealth[idx];
	if ( rawVisible ) {
		G_SofiaAI_ClearAcousticCue( idx );
		if ( st->lastSightCheckTime != level.time ) {
			int elapsedMs = ( st->lastSightCheckTime > 0 ) ? ( level.time - st->lastSightCheckTime ) : 100;
			float dist = VectorDistance( srcent->r.currentOrigin, destent->r.currentOrigin );
			float vis = SofiaStealth_ApplyProximityVis(
				G_SofiaStealth_GetPlayerVisibility( destent ), dist, SOFIA_PROXIMITY_VIS_RADIUS );
			float dt;

			/* Clamp dt so irregular AI sight intervals stay consistent in real time */
			if ( elapsedMs < 25 ) {
				elapsedMs = 25;
			} else if ( elapsedMs > 200 ) {
				elapsedMs = 200;
			}
			dt = ( (float)elapsedMs * 0.001f ) * SofiaStealth_HighAlertFillMult( st->wasAlerted );
			st->suspicion = SofiaStealth_StepSuspicion( st->suspicion, 1, vis, dist, SOFIA_MAX_SIGHT_DIST, dt );
			st->lastSightCheckTime = level.time;
		}
		VectorCopy( destent->r.currentOrigin, st->lastKnownPos );
		st->lastSeenTime = level.time;
		st->hadLOS = qtrue;
		if ( st->suspicion >= 0.35f ) {
			st->needsDeescalate = qtrue;
		}
	} else {
		st->hadLOS = qfalse;
	}

	if ( st->suspicion >= 1.0f ) {
		st->wasAlerted = qtrue;
		st->needsDeescalate = qtrue;
		G_SofiaAI_QueueRadioAlert( idx, destent->r.currentOrigin );
		return qtrue;
	}
	return qfalse;
}

float G_SofiaStealth_ScaleAudibleRange( int srcnum, vec3_t pos, float range ) {
	gentity_t *ent;
	int crouched = 0, isMetal = 0, isWood = 0, isSoft = 0;
	trace_t tr;
	vec3_t start, down;

	G_SofiaStealthEnsureCvar();
	/* Gunfire/explosions (>= 500u) already compute their own radius; only scale footstep/movement sounds */
	if ( !g_sofiaStealth.integer || srcnum != 0 || range >= 500.0f ) {
		return range;
	}

	ent = &g_entities[srcnum];
	if ( ent->inuse && ent->client ) {
		crouched = ( ent->client->ps.pm_flags & PMF_DUCKED ) ? 1 : 0;
	}

	if ( g_cachedFloorTraceTime == level.time &&
		 DistanceSquared( pos, g_cachedFloorTracePos ) <= 64.0f ) {
		int surf = g_cachedFloorSurfFlags;
		if ( surf & SURF_METAL ) {
			isMetal = 1;
		} else if ( surf & SURF_WOOD ) {
			isWood = 1;
		} else if ( surf & ( SURF_GRASS | SURF_CARPET
#ifdef SURF_SNOW
							 | SURF_SNOW
#endif
							 ) ) {
			isSoft = 1;
		}
		return SofiaStealth_CalcNoiseRadius( range, isMetal, isWood, isSoft, crouched, 0 );
	}

	/* Lift trace origin slightly so floor-level footstep events do not start solid */
	VectorCopy( pos, start );
	start[2] += 8.0f;
	VectorCopy( pos, down );
	down[2] -= 48.0f;
	trap_Trace( &tr, start, NULL, NULL, down, srcnum, MASK_SOLID );
	g_cachedFloorTraceTime = level.time;
	VectorCopy( pos, g_cachedFloorTracePos );
	g_cachedFloorSurfFlags = ( !tr.startsolid && tr.fraction < 1.0f ) ? tr.surfaceFlags : 0;
	if ( !tr.startsolid && tr.fraction < 1.0f ) {
		if ( tr.surfaceFlags & SURF_METAL ) {
			isMetal = 1;
		} else if ( tr.surfaceFlags & SURF_WOOD ) {
			isWood = 1;
		} else if ( tr.surfaceFlags & ( SURF_GRASS | SURF_CARPET
#ifdef SURF_SNOW
										| SURF_SNOW
#endif
										) ) {
			isSoft = 1;
		}
	}

	return SofiaStealth_CalcNoiseRadius( range, isMetal, isWood, isSoft, crouched, 0 );
}

void G_SofiaStealth_Tick( void ) {
	char buf[512];
	sofiaHudEntry_t entries[SOFIA_MAX_HUD_INDICATORS];
	int i, j, count = 0;
	gentity_t *pl = &g_entities[0];
	qboolean plAlive;

	G_SofiaStealthUpdateCvars();
	SofiaStealth_SyncTimers();
	if ( !g_sofiaStealth.integer ) {
		if ( g_lastSentHud[0] != '\0' ) {
			g_lastSentHud[0] = '\0';
			g_hudForceSync = qfalse;
			trap_SendServerCommand( -1, "sofia_stealth " );
		}
		return;
	}
	if ( level.time < g_nextStealthTick ) {
		return;
	}
	g_nextStealthTick = level.time + SOFIA_STEALTH_TICK_MS;

	plAlive = ( pl->inuse && pl->client && pl->health > 0 ) ? qtrue : qfalse;

	for ( i = 1; i < level.num_entities; i++ ) {
		sofiaStealthState_t *st = &g_stealth[i];
		gentity_t *ent = &g_entities[i];
		qboolean recentlySeen;

		if ( !ent->inuse ) {
			if ( st->suspicion > 0.0f || st->wasAlerted || st->needsDeescalate || st->lastSeenTime != 0 ) {
				memset( st, 0, sizeof( *st ) );
			}
			continue;
		}

		if ( ent->health <= 0 ) {
			st->suspicion = 0.0f;
			st->hadLOS = qfalse;
			st->needsDeescalate = qfalse;
			continue;
		}

		recentlySeen = ( st->hadLOS || ( st->lastSeenTime > 0 && ( level.time - st->lastSeenTime ) < SOFIA_LOS_GRACE_MS ) ) ? qtrue : qfalse;

		if ( !recentlySeen ) {
			if ( st->suspicion > 0.0f ) {
				st->suspicion = SofiaStealth_StepSuspicion( st->suspicion, 0, 1.0f, 0.0f, SOFIA_MAX_SIGHT_DIST, 0.1f );
			}
			/* Check 30s de-escalation even after suspicion has already decayed to 0.0 */
			if ( st->needsDeescalate && st->lastSeenTime > 0 &&
				 SofiaStealth_ShouldDeescalate( st->suspicion, level.time - st->lastSeenTime, SOFIA_DEESCALATE_DELAY_MS ) ) {
				st->suspicion = 0.0f;
				st->needsDeescalate = qfalse;
				AICast_SofiaDeescalate( i );
			}
		}
		st->hadLOS = qfalse;

		if ( st->suspicion > 0.05f && plAlive && ent->client && ent->aiTeam != pl->aiTeam ) {
			vec3_t dir, ang;
			float relYaw;
			int yawInt;

			VectorSubtract( ent->r.currentOrigin, pl->r.currentOrigin, dir );
			vectoangles( dir, ang );
			relYaw = AngleSubtract( ang[YAW], pl->client->ps.viewangles[YAW] );
			yawInt = (int)relYaw;

			/* Keep the top 8 highest-suspicion threats sorted descending */
			if ( count < SOFIA_MAX_HUD_INDICATORS ) {
				entries[count].yaw = yawInt;
				entries[count].suspicion = st->suspicion;
				count++;
			} else if ( st->suspicion > entries[SOFIA_MAX_HUD_INDICATORS - 1].suspicion ) {
				entries[SOFIA_MAX_HUD_INDICATORS - 1].yaw = yawInt;
				entries[SOFIA_MAX_HUD_INDICATORS - 1].suspicion = st->suspicion;
			} else {
				continue;
			}

			for ( j = count - 1; j > 0 && entries[j].suspicion > entries[j - 1].suspicion; j-- ) {
				sofiaHudEntry_t tmp = entries[j - 1];
				entries[j - 1] = entries[j];
				entries[j] = tmp;
			}
		}
	}

	buf[0] = '\0';
	for ( i = 0; i < count; i++ ) {
		Q_strcat( buf, sizeof( buf ), va( "%s%d,%.2f", i ? " " : "", entries[i].yaw, entries[i].suspicion ) );
	}

	if ( g_hudForceSync || strcmp( buf, g_lastSentHud ) != 0 ) {
		Q_strncpyz( g_lastSentHud, buf, sizeof( g_lastSentHud ) );
		g_hudForceSync = qfalse;
		trap_SendServerCommand( -1, va( "sofia_stealth %s", buf ) );
	}
}

void G_SofiaStealth_SetPlayerLight( float light01 ) {
	if ( light01 < 0.0f ) {
		light01 = 0.0f;
	} else if ( light01 > 1.0f ) {
		light01 = 1.0f;
	}
	g_sofiaPlayerLight = light01;
}
