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
#include "g_sofia_ai_math.h"

#define SOFIA_TICK_INTERVAL_MS 100
#define SOFIA_SURV_HUNT_INTERVAL 4000
#define SOFIA_MAX_TRACKED_NADES 8
#define SOFIA_COMBAT_SQUAD_RANGE 1200.0f
#define SOFIA_DOOR_PLAYER_RANGE 192.0f
#define SOFIA_MOVE_PROBE_DIST 48.0f
#define SOFIA_LEDGE_DROP_LIMIT 72.0f
#define SOFIA_FLUSH_MIN_DIST 220.0f
#define SOFIA_MAX_SUPP_PER_FRAME 0.14f

typedef struct {
	float suppression;
	qboolean pinned;
	int lastSuppTime;
	float tickSuppAdded;
	int radioStartTime;
	vec3_t radioPos;
	vec3_t moveDir;
	float moveSpeed;
	int moveUntil;
	int interruptUntil;
	int lofCacheTime;
	qboolean lofCacheResult;
	vec3_t acousticPos;
	vec3_t acousticDir;
	int acousticTime;
	int acousticPathType;
} sofiaAIState_t;

static sofiaAIState_t g_sofiaAIState[MAX_GENTITIES];
static int g_sofiaDoorState[MAX_GENTITIES];
static qboolean g_doorsInitialized = qfalse;
static sofiaPlaystyle_t g_sofiaPlayerStyle = SOFIA_STYLE_BALANCED;
static float g_emaCombatDist = 500.0f;
static float g_emaMoveRatio = 0.35f;
static vec3_t g_campOrigin;
static int g_campTimeMs = 0;
static int g_lastFlushTime = -20000;
static vec3_t g_survivalLkp;
static int g_survivalLkpTime = 0;
static int g_nextTick = 0;
static int g_nextSurvHuntTick = 0;
static int g_lastLevelTime = 0;
static int g_aiTickCounter = 0;
static int g_survHuntPhase = 0;

static vmCvar_t g_sofiaAI;
static vmCvar_t g_sofiaSurvivalHunt;
static vmCvar_t g_sofiaExemptBosses;
static qboolean g_sofiaAICvarInit = qfalse;

static void G_SofiaAIEnsureCvar( void ) {
	if ( !g_sofiaAICvarInit ) {
		trap_Cvar_Register( &g_sofiaAI, "g_sofiaAI", "1", CVAR_ARCHIVE );
		trap_Cvar_Register( &g_sofiaSurvivalHunt, "g_sofiaSurvivalHunt", "1", CVAR_ARCHIVE );
		trap_Cvar_Register( &g_sofiaExemptBosses, "g_sofiaExemptBosses", "0", CVAR_ARCHIVE );
		g_sofiaAICvarInit = qtrue;
	}
}

static void G_SofiaAIUpdateCvars( void ) {
	G_SofiaAIEnsureCvar();
	trap_Cvar_Update( &g_sofiaAI );
	trap_Cvar_Update( &g_sofiaSurvivalHunt );
	trap_Cvar_Update( &g_sofiaExemptBosses );
}

static void SofiaAI_SyncTimers( void ) {
	if ( level.time < g_lastLevelTime ) {
		/* Quickload or map restart moved level.time backward; clear stale state */
		memset( g_sofiaAIState, 0, sizeof( g_sofiaAIState ) );
		memset( g_sofiaDoorState, 0, sizeof( g_sofiaDoorState ) );
		g_doorsInitialized = qfalse;
		g_nextTick = 0;
		g_nextSurvHuntTick = 0;
		g_aiTickCounter = 0;
		g_survHuntPhase = 0;
		g_lastFlushTime = level.time - 20000;
		g_survivalLkpTime = 0;
		g_campTimeMs = 0;
	}
	g_lastLevelTime = level.time;
}

static qboolean SofiaAI_IsMindlessOrBeast( const gentity_t *ent ) {
	if ( !ent ) {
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
	case AICHAR_DOG:
	case AICHAR_XSHEPHERD:
	case AICHAR_FLESH:
		return qtrue;
	default:
		return qfalse;
	}
}

static qboolean SofiaAI_IsBossOrSpecial( const gentity_t *ent ) {
	if ( !g_sofiaExemptBosses.integer || !ent ) {
		return qfalse;
	}
	switch ( ent->aiCharacter ) {
	case AICHAR_PROTOSOLDIER:
	case AICHAR_SUPERSOLDIER:
	case AICHAR_SUPERSOLDIER_LAB:
	case AICHAR_HEINRICH:
	case AICHAR_HELGA:
		return qtrue;
	default:
		return qfalse;
	}
}

static qboolean SofiaAI_IsNonTactical( const gentity_t *ent ) {
	return ( SofiaAI_IsMindlessOrBeast( ent ) || SofiaAI_IsBossOrSpecial( ent ) ) ? qtrue : qfalse;
}

static qboolean SofiaAI_IsActionAllowed( int entNum ) {
	cast_state_t *cs = AICast_GetCastState( entNum );
	if ( !cs || !cs->bs ) {
		return qfalse;
	}
	if ( cs->aiFlags & AIFL_DENYACTION ) {
		return qfalse;
	}
	return qtrue;
}

static qboolean SofiaAI_IsInCombat( int entNum ) {
	cast_state_t *cs = AICast_GetCastState( entNum );
	if ( !cs || !cs->bs ) {
		return qfalse;
	}
	if ( cs->aiState < AISTATE_COMBAT ) {
		return qfalse;
	}
	if ( cs->aiFlags & AIFL_DENYACTION ) {
		return qfalse;
	}
	return qtrue;
}

static qboolean SofiaAI_IsTrackedGrenade( const gentity_t *ent ) {
	if ( !ent || ent->s.eType != ET_MISSILE ) {
		return qfalse;
	}
	switch ( ent->s.weapon ) {
	case WP_GRENADE_LAUNCHER:
	case WP_GRENADE_PINEAPPLE:
	case WP_DYNAMITE:
		return qtrue;
	default:
		return qfalse;
	}
}

static float SofiaAI_GetPlayerPreferredDist( const gentity_t *pl ) {
	int isSniper = 0;
	int isShotgun = 0;
	int isExplosive = 0;
	int wp;

	if ( !pl || !pl->client ) {
		return SofiaAI_WeaponThreatRange( 0, 0, 0 );
	}
	wp = pl->client->ps.weapon;

	switch ( wp ) {
	case WP_SNIPERRIFLE:
	case WP_SNOOPERSCOPE:
	case WP_FG42SCOPE:
		isSniper = 1;
		break;

	case WP_PANZERFAUST:
	case WP_FLAMETHROWER:
	case WP_GRENADE_LAUNCHER:
	case WP_GRENADE_PINEAPPLE:
	case WP_DYNAMITE:
		isExplosive = 1;
		break;

	default:
		break;
	}

	return SofiaAI_WeaponThreatRange( isSniper, isShotgun, isExplosive );
}

static void SofiaAI_SetMoveIntent( sofiaAIState_t *st, const vec3_t dir, float speed, int durationMs ) {
	VectorCopy( dir, st->moveDir );
	st->moveSpeed = speed;
	st->moveUntil = level.time + durationMs;
}

static qboolean SofiaAI_CanStepDir( gentity_t *ent, const vec3_t dir ) {
	trace_t tr;
	vec3_t start, end, dropEnd;

	if ( !ent || DotProduct( dir, dir ) < 0.001f ) {
		return qfalse;
	}

	VectorCopy( ent->r.currentOrigin, start );
	start[2] += 18.0f; /* Step-height clearance */
	VectorMA( start, SOFIA_MOVE_PROBE_DIST, dir, end );

	trap_Trace( &tr, start, ent->r.mins, ent->r.maxs, end, ent->s.number, MASK_PLAYERSOLID );
	if ( tr.startsolid || tr.fraction < 0.7f ) {
		return qfalse;
	}

	/* Ensure solid footing below destination so AI does not dodge off rooftops or ledges */
	VectorCopy( tr.endpos, dropEnd );
	dropEnd[2] -= SOFIA_LEDGE_DROP_LIMIT;
	trap_Trace( &tr, tr.endpos, NULL, NULL, dropEnd, ent->s.number, MASK_SOLID );
	return ( tr.fraction < 1.0f ) ? qtrue : qfalse;
}

static qboolean SofiaAI_TrySetMoveIntent( gentity_t *ent, sofiaAIState_t *st, const vec3_t dir, float speed, int durationMs ) {
	if ( !SofiaAI_CanStepDir( ent, dir ) ) {
		return qfalse;
	}
	SofiaAI_SetMoveIntent( st, dir, speed, durationMs );
	return qtrue;
}

static qboolean SofiaAI_NeedsReloadCover( const gentity_t *ent ) {
	int wp, clipIdx, ammoIdx;

	if ( !ent || !ent->client ) {
		return qfalse;
	}
	wp = ent->client->ps.weapon;
	if ( wp <= WP_NONE || wp >= MAX_WEAPONS ||
		 wp == WP_KNIFE ||
		 wp == WP_GRENADE_LAUNCHER ||
		 wp == WP_GRENADE_PINEAPPLE ||
		 wp == WP_DYNAMITE ) {
		return qfalse;
	}

	clipIdx = BG_FindClipForWeapon( wp );
	ammoIdx = BG_FindAmmoForWeapon( wp );
	if ( clipIdx <= WP_NONE || clipIdx >= MAX_WEAPONS ||
		 ammoIdx <= WP_NONE || ammoIdx >= MAX_WEAPONS ) {
		return qfalse;
	}
	/* Do not backpedal permanently if reserve ammo is depleted */
	if ( ent->client->ps.ammo[ammoIdx] <= 0 ) {
		return qfalse;
	}
	return SofiaAI_ShouldTakeReloadCover( ent->client->ps.ammoclip[clipIdx] ) ? qtrue : qfalse;
}

static float PointToSegmentClosest( const vec3_t p, const vec3_t a, const vec3_t b, vec3_t closestOut ) {
	vec3_t ab, ap, proj;
	float abLenSq, t;

	VectorSubtract( b, a, ab );
	VectorSubtract( p, a, ap );
	abLenSq = DotProduct( ab, ab );
	if ( abLenSq <= 0.001f ) {
		VectorCopy( a, closestOut );
		return VectorLength( ap );
	}
	t = DotProduct( ap, ab ) / abLenSq;
	if ( t < 0.0f ) t = 0.0f;
	if ( t > 1.0f ) t = 1.0f;
	VectorMA( a, t, ab, proj );
	VectorCopy( proj, closestOut );
	return VectorDistance( p, proj );
}

void G_SofiaAI_Init( void ) {
	memset( g_sofiaAIState, 0, sizeof( g_sofiaAIState ) );
	memset( g_sofiaDoorState, 0, sizeof( g_sofiaDoorState ) );
	g_doorsInitialized = qfalse;
	g_sofiaPlayerStyle = SOFIA_STYLE_BALANCED;
	g_emaCombatDist = 500.0f;
	g_emaMoveRatio = 0.35f;
	VectorClear( g_campOrigin );
	g_campTimeMs = 0;
	g_lastFlushTime = -20000;
	VectorClear( g_survivalLkp );
	g_survivalLkpTime = 0;
	g_nextTick = 0;
	g_nextSurvHuntTick = 0;
	g_aiTickCounter = 0;
	g_survHuntPhase = 0;
	g_lastLevelTime = 0;
	G_SofiaAIUpdateCvars();
}

void G_SofiaAI_OnBulletTrace( int attackerNum, vec3_t start, vec3_t end ) {
	int i;

	G_SofiaAIUpdateCvars();
	SofiaAI_SyncTimers();
	if ( !g_sofiaAI.integer || attackerNum != 0 || !g_entities[0].inuse ) {
		return;
	}

	for ( i = 1; i < level.num_entities; i++ ) {
		gentity_t *ent = &g_entities[i];
		sofiaAIState_t *st = &g_sofiaAIState[i];
		vec3_t closest, torso;
		trace_t tr;
		float d;

		if ( !ent->inuse || !ent->client || ent->health <= 0 ) {
			continue;
		}
		if ( ent->aiTeam == g_entities[0].aiTeam || SofiaAI_IsNonTactical( ent ) ) {
			continue;
		}

		/* Reset per-frame suppression budget when server timestamp advances */
		if ( st->lastSuppTime != level.time ) {
			st->lastSuppTime = level.time;
			st->tickSuppAdded = 0.0f;
		}
		if ( st->tickSuppAdded >= SOFIA_MAX_SUPP_PER_FRAME ) {
			continue;
		}

		d = PointToSegmentClosest( ent->r.currentOrigin, start, end, closest );
		if ( d < 96.0f ) {
			/* Verify no solid wall separates the bullet path from the guard */
			VectorCopy( ent->r.currentOrigin, torso );
			torso[2] += 36.0f;
			trap_Trace( &tr, torso, NULL, NULL, closest, i, MASK_SOLID );
			if ( tr.fraction >= 0.95f || VectorDistance( tr.endpos, closest ) < 8.0f ) {
				float nextSupp = SofiaAI_AddSuppression( st->suppression, d, 96.0f );
				float delta = nextSupp - st->suppression;
				float budget = SOFIA_MAX_SUPP_PER_FRAME - st->tickSuppAdded;
				if ( delta > budget ) {
					delta = budget;
				}
				if ( delta > 0.0f ) {
					st->suppression = SofiaAI_Clamp01( st->suppression + delta );
					st->tickSuppAdded += delta;
					st->pinned = SofiaAI_IsPinnedHysteresis( st->suppression, st->pinned ) ? qtrue : qfalse;
				}
			}
		}
	}
}

float G_SofiaAI_GetSpreadMult( int entNum ) {
	float mult;

	G_SofiaAIEnsureCvar();
	if ( !g_sofiaAI.integer || entNum <= 0 || entNum >= MAX_GENTITIES || SofiaAI_IsNonTactical( &g_entities[entNum] ) ) {
		return 1.0f;
	}
	mult = SofiaAI_SpreadMultiplier( g_sofiaAIState[entNum].suppression );
	if ( g_sofiaPlayerStyle == SOFIA_STYLE_RUSHER ) {
		mult *= 0.85f;
	}
	return mult;
}

qboolean G_SofiaAI_IsPinned( int entNum ) {
	G_SofiaAIEnsureCvar();
	if ( !g_sofiaAI.integer || entNum <= 0 || entNum >= MAX_GENTITIES ) {
		return qfalse;
	}
	if ( !g_entities[entNum].inuse || SofiaAI_IsNonTactical( &g_entities[entNum] ) ) {
		return qfalse;
	}
	return g_sofiaAIState[entNum].pinned;
}

qboolean G_SofiaAI_HasFriendlyInLineOfFire( gentity_t *attacker, vec3_t start, vec3_t end ) {
	trace_t tr;
	gentity_t *hit;
	sofiaAIState_t *st;
	qboolean result = qfalse;

	G_SofiaAIEnsureCvar();
	if ( !g_sofiaAI.integer || !attacker || attacker->s.number <= 0 || attacker->s.number >= MAX_GENTITIES || SofiaAI_IsNonTactical( attacker ) ) {
		return qfalse;
	}
	st = &g_sofiaAIState[attacker->s.number];
	// shortcut: 50ms friendly-fire trace cache, upgrade to per-frame if AI fire rate exceeds 20Hz
	if ( st->lofCacheTime > 0 && level.time >= st->lofCacheTime && ( level.time - st->lofCacheTime ) < 50 && level.time >= st->interruptUntil ) {
		return st->lofCacheResult;
	}
	trap_Trace( &tr, start, NULL, NULL, end, attacker->s.number, MASK_SHOT );
	if ( tr.entityNum >= 0 && tr.entityNum < MAX_GENTITIES ) {
		hit = &g_entities[tr.entityNum];
		if ( hit->inuse && hit->client && hit->health > 0 && hit->aiTeam == attacker->aiTeam ) {
			result = qtrue;
		}
	}
	st->lofCacheTime = level.time;
	st->lofCacheResult = result;
	return result;
}

void G_SofiaAI_QueueRadioAlert( int entNum, vec3_t pos ) {
	G_SofiaAIEnsureCvar();
	SofiaAI_SyncTimers();
	if ( !g_sofiaAI.integer || entNum <= 0 || entNum >= MAX_GENTITIES ) {
		return;
	}
	if ( SofiaAI_IsMindlessOrBeast( &g_entities[entNum] ) ) {
		return;
	}
	if ( g_sofiaAIState[entNum].radioStartTime == 0 ) {
		g_sofiaAIState[entNum].radioStartTime = level.time;
		VectorCopy( pos, g_sofiaAIState[entNum].radioPos );
	}
	VectorCopy( pos, g_survivalLkp );
	g_survivalLkpTime = level.time;
}

void G_SofiaAI_NotifyInterrupt( int entNum ) {
	if ( entNum > 0 && entNum < MAX_GENTITIES ) {
		g_sofiaAIState[entNum].interruptUntil = level.time + 500;
	}
}

void G_SofiaAI_SetAcousticCue( int entNum, const vec3_t apparentPos, const vec3_t incomingDir, int pathType ) {
	sofiaAIState_t *st;
	if ( entNum <= 0 || entNum >= MAX_GENTITIES ) {
		return;
	}
	st = &g_sofiaAIState[entNum];
	if ( apparentPos ) {
		VectorCopy( apparentPos, st->acousticPos );
	}
	if ( incomingDir ) {
		VectorCopy( incomingDir, st->acousticDir );
	}
	st->acousticTime = level.time;
	st->acousticPathType = pathType;
}

void G_SofiaAI_ClearAcousticCue( int entNum ) {
	if ( entNum > 0 && entNum < MAX_GENTITIES ) {
		g_sofiaAIState[entNum].acousticTime = 0;
		g_sofiaAIState[entNum].acousticPathType = 0;
	}
}

void G_SofiaAI_OnDamaged( gentity_t *victim, gentity_t *attacker ) {
	vec3_t dir, ang;
	cast_state_t *cs;

	G_SofiaAIUpdateCvars();
	SofiaAI_SyncTimers();
	if ( !g_sofiaAI.integer || !victim || !attacker ) {
		return;
	}
	if ( victim->s.number <= 0 || victim->s.number >= MAX_GENTITIES || !victim->client || victim->health <= 0 ) {
		return;
	}
	/* Ignore world damage, self-splash, and friendly fire */
	if ( !attacker->inuse || !attacker->client ||
		 attacker->s.number == victim->s.number ||
		 attacker->aiTeam == victim->aiTeam ) {
		return;
	}

	G_SofiaAI_NotifyInterrupt( victim->s.number );

	if ( SofiaAI_IsActionAllowed( victim->s.number ) ) {
		VectorSubtract( attacker->r.currentOrigin, victim->r.currentOrigin, dir );
		vectoangles( dir, ang );
		victim->client->ps.viewangles[YAW] = ang[YAW];
		cs = AICast_GetCastState( victim->s.number );
		if ( cs ) {
			cs->ideal_viewangles[YAW] = ang[YAW];
		}
	}

	if ( attacker->s.number == 0 ) {
		VectorCopy( attacker->r.currentOrigin, g_survivalLkp );
		g_survivalLkpTime = level.time;
	}
}

void G_SofiaAI_Tick( void ) {
	int i, g, squadIdx = 0, activeSquad = 0;
	sofiaSquadSlots_t slots;
	vec3_t grenades[SOFIA_MAX_TRACKED_NADES];
	int numGrenades = 0;
	gentity_t *pl = &g_entities[0];
	qboolean plAlive;
	int plHasMelee = 0;
	float preferredDist = 500.0f;
	float nearestCombatDist = 99999.0f;

	G_SofiaAIUpdateCvars();
	SofiaAI_SyncTimers();
	if ( !g_sofiaAI.integer || level.time < g_nextTick ) {
		return;
	}
	g_nextTick = level.time + SOFIA_TICK_INTERVAL_MS;
	g_aiTickCounter++;

	plAlive = ( pl->inuse && pl->client && pl->health > 0 ) ? qtrue : qfalse;
	if ( plAlive ) {
		if ( pl->client->ps.weapon == WP_KNIFE ) {
			plHasMelee = 1;
		}
		preferredDist = SofiaAI_GetPlayerPreferredDist( pl );
	}

	/* Pre-pass: purge recycled slots, collect live grenades, count active combat squad */
	for ( i = 1; i < level.num_entities; i++ ) {
		gentity_t *ent = &g_entities[i];
		sofiaAIState_t *st = &g_sofiaAIState[i];

		if ( !ent->inuse ) {
			if ( st->suppression > 0.0f || st->pinned || st->radioStartTime != 0 || st->moveUntil != 0 ) {
				memset( st, 0, sizeof( *st ) );
			}
			continue;
		}

		if ( numGrenades < SOFIA_MAX_TRACKED_NADES && SofiaAI_IsTrackedGrenade( ent ) ) {
			VectorCopy( ent->r.currentOrigin, grenades[numGrenades++] );
			continue;
		}

		if ( plAlive && ent->client && ent->health > 0 && ent->aiTeam != pl->aiTeam &&
			 !SofiaAI_IsNonTactical( ent ) && SofiaAI_IsInCombat( i ) ) {
			float distToPl = VectorDistance( ent->r.currentOrigin, pl->r.currentOrigin );
			if ( distToPl < nearestCombatDist ) {
				nearestCombatDist = distToPl;
			}
			if ( !st->pinned && distToPl < SOFIA_COMBAT_SQUAD_RANGE ) {
				activeSquad++;
			}
		}
	}
	SofiaAI_InitSquadSlots( &slots, activeSquad );

	for ( i = 1; i < level.num_entities; i++ ) {
		gentity_t *ent = &g_entities[i];
		sofiaAIState_t *st = &g_sofiaAIState[i];

		if ( !ent->inuse ) {
			continue;
		}

		/* Door sense: baseline initial states on tick 1 and only alert when player is near */
		if ( ent->classname &&
			 ( !Q_stricmp( ent->classname, "func_door" ) || !Q_stricmp( ent->classname, "func_door_rotating" ) ) ) {
			int curState = ( ent->moverState != MOVER_POS1 ) ? 1 : 0;
			if ( g_doorsInitialized && plAlive && SofiaAI_DoorChangedToOpen( g_sofiaDoorState[i], curState ) ) {
				vec3_t center;
				VectorAdd( ent->r.absmin, ent->r.absmax, center );
				VectorScale( center, 0.5f, center );
				if ( VectorDistance( center, pl->r.currentOrigin ) <= SOFIA_DOOR_PLAYER_RANGE ) {
					AICast_AudibleEvent( 0, center, 384.0f );
				}
			}
			g_sofiaDoorState[i] = curState;
			continue;
		}

		if ( ent->health <= 0 ) {
			st->suppression = 0.0f;
			st->pinned = qfalse;
			st->lastSuppTime = 0;
			st->tickSuppAdded = 0.0f;
			st->radioStartTime = 0;
			st->moveUntil = 0;
			st->moveSpeed = 0.0f;
			continue;
		}

		if ( st->suppression > 0.0f ) {
			st->suppression = SofiaAI_DecaySuppression( st->suppression, 0.1f );
			st->pinned = SofiaAI_IsPinnedHysteresis( st->suppression, st->pinned ) ? qtrue : qfalse;
		} else {
			st->pinned = qfalse;
		}

		if ( SofiaAI_RadioAlertReady( st->radioStartTime, level.time, 2000, 1 ) ) {
			st->radioStartTime = 0;
			if ( plAlive ) {
				AICast_AudibleEvent( 0, st->radioPos, 1024.0f );
			}
		}

		if ( ent->client && plAlive && ent->aiTeam != pl->aiTeam &&
			 !SofiaAI_IsNonTactical( ent ) && SofiaAI_IsActionAllowed( i ) ) {
			qboolean dodged = qfalse;
			float distToPl;

			/* Grenade dodging runs even if guard was not yet in full combat state */
			for ( g = 0; g < numGrenades; g++ ) {
				float gd = VectorDistance( ent->r.currentOrigin, grenades[g] );
				if ( SofiaAI_ShouldDodgeGrenade( gd, 220.0f ) ) {
					vec3_t away, side;
					VectorSubtract( ent->r.currentOrigin, grenades[g], away );
					away[2] = 0.0f;
					if ( VectorNormalize( away ) < 0.001f ) {
						away[0] = 1.0f;
						away[1] = 0.0f;
					}
					if ( SofiaAI_TrySetMoveIntent( ent, st, away, 240.0f, 250 ) ) {
						dodged = qtrue;
						break;
					}
					/* Wall behind guard: dive perpendicular instead */
					side[0] = -away[1];
					side[1] = away[0];
					side[2] = 0.0f;
					if ( i % 2 == 0 ) {
						VectorNegate( side, side );
					}
					if ( SofiaAI_TrySetMoveIntent( ent, st, side, 240.0f, 250 ) ) {
						dodged = qtrue;
						break;
					}
					VectorNegate( side, side );
					if ( SofiaAI_TrySetMoveIntent( ent, st, side, 240.0f, 250 ) ) {
						dodged = qtrue;
						break;
					}
				}
			}

			if ( dodged || !SofiaAI_IsInCombat( i ) ) {
				continue;
			}

			distToPl = VectorDistance( ent->r.currentOrigin, pl->r.currentOrigin );
			{
				sofiaAITier_t tier = SofiaAI_ClassifyTier(
					1, 0, 1,
					( level.time < st->interruptUntil || plHasMelee ) ? 1 : 0,
					distToPl * distToPl,
					320.0f * 320.0f,
					SOFIA_COMBAT_SQUAD_RANGE * SOFIA_COMBAT_SQUAD_RANGE );
				if ( !SofiaAI_ShouldRunTier( tier, i, g_aiTickCounter ) ) {
					continue;
				}
			}

			if ( SofiaAI_ShouldMeleeBackpedal( distToPl, plHasMelee ) ) {
				vec3_t away;
				VectorSubtract( ent->r.currentOrigin, pl->r.currentOrigin, away );
				away[2] = 0.0f;
				VectorNormalize( away );
				SofiaAI_TrySetMoveIntent( ent, st, away, 180.0f, 250 );
			} else if ( SofiaAI_NeedsReloadCover( ent ) ) {
				vec3_t away;
				VectorSubtract( ent->r.currentOrigin, pl->r.currentOrigin, away );
				away[2] = 0.0f;
				VectorNormalize( away );
				SofiaAI_TrySetMoveIntent( ent, st, away, 120.0f, 250 );
			} else if ( st->pinned ) {
				ent->client->ps.pm_flags |= PMF_DUCKED;
			} else if ( st->suppression >= 0.35f ) {
				vec3_t right, dir;
				VectorSubtract( pl->r.currentOrigin, ent->r.currentOrigin, dir );
				right[0] = -dir[1];
				right[1] = dir[0];
				right[2] = 0.0f;
				VectorNormalize( right );
				if ( i % 2 == 0 ) {
					VectorNegate( right, right );
				}
				if ( !SofiaAI_TrySetMoveIntent( ent, st, right, 95.0f, 250 ) ) {
					VectorNegate( right, right );
					SofiaAI_TrySetMoveIntent( ent, st, right, 95.0f, 250 );
				}
			} else if ( distToPl >= SOFIA_FLUSH_MIN_DIST &&
						( ent->client->ps.ammoclip[WP_GRENADE_LAUNCHER] > 0 || ent->client->ps.ammoclip[WP_GRENADE_PINEAPPLE] > 0 ) &&
						SofiaAI_ShouldFlushGrenade( g_campTimeMs, VectorDistance( ent->r.currentOrigin, g_campOrigin ), level.time - g_lastFlushTime ) ) {
				trace_t trUp, trFwd;
				vec3_t overhead, start, fwdCheck, dir;
				int nadeWp = ( ent->client->ps.ammoclip[WP_GRENADE_LAUNCHER] > 0 ) ? WP_GRENADE_LAUNCHER : WP_GRENADE_PINEAPPLE;

				VectorCopy( ent->r.currentOrigin, overhead );
				overhead[2] += 64.0f;
				trap_Trace( &trUp, ent->r.currentOrigin, NULL, NULL, overhead, i, MASK_SOLID );

				VectorCopy( ent->r.currentOrigin, start );
				start[2] += 36.0f;
				VectorSubtract( g_campOrigin, start, dir );
				VectorNormalize( dir );
				dir[2] += 0.35f;
				VectorNormalize( dir );
				VectorMA( start, 96.0f, dir, fwdCheck );
				trap_Trace( &trFwd, start, NULL, NULL, fwdCheck, i, MASK_SOLID );

				if ( trUp.fraction >= 0.9f && trFwd.fraction >= 0.9f && SofiaAI_TryClaimGrenade( &slots ) ) {
					fire_grenade( ent, start, dir, nadeWp );
					ent->client->ps.ammoclip[nadeWp]--;
					g_lastFlushTime = level.time;
					g_campTimeMs = 0;
				}
			} else if ( distToPl < SOFIA_COMBAT_SQUAD_RANGE ) {
				int roleIdx = squadIdx++;
				/* Respect WeaponThreatRange: give ground vs shotguns/explosives instead of rushing in */
				if ( preferredDist >= 600.0f && distToPl < preferredDist * 0.65f ) {
					vec3_t away;
					VectorSubtract( ent->r.currentOrigin, pl->r.currentOrigin, away );
					away[2] = 0.0f;
					VectorNormalize( away );
					if ( !SofiaAI_TrySetMoveIntent( ent, st, away, 130.0f, 250 ) ) {
						vec3_t side;
						side[0] = -away[1];
						side[1] = away[0];
						side[2] = 0.0f;
						if ( roleIdx % 2 == 0 ) {
							VectorNegate( side, side );
						}
						SofiaAI_TrySetMoveIntent( ent, st, side, 100.0f, 250 );
					}
				} else if ( distToPl > preferredDist &&
							SofiaAI_ShouldBoundAdvance( roleIdx, level.time, st->pinned ) &&
							SofiaAI_TryClaimAdvance( &slots ) ) {
					vec3_t fwd;
					VectorSubtract( pl->r.currentOrigin, ent->r.currentOrigin, fwd );
					fwd[2] = 0.0f;
					VectorNormalize( fwd );
					SofiaAI_TrySetMoveIntent( ent, st, fwd, 90.0f, 250 );
				} else if ( SofiaAI_AssignSquadRole( roleIdx ) == SOFIA_ROLE_FLANK && SofiaAI_TryClaimFlank( &slots ) ) {
					vec3_t right, dir;
					float flankSpd = ( g_sofiaPlayerStyle == SOFIA_STYLE_SNIPER ) ? 105.0f : 65.0f;
					if ( st->acousticTime > 0 && ( level.time - st->acousticTime ) < 3000 &&
						 DotProduct( st->acousticDir, st->acousticDir ) > 0.01f ) {
						VectorCopy( st->acousticDir, dir );
					} else {
						VectorSubtract( pl->r.currentOrigin, ent->r.currentOrigin, dir );
					}
					right[0] = -dir[1];
					right[1] = dir[0];
					right[2] = 0.0f;
					VectorNormalize( right );
					if ( roleIdx % 4 >= 2 ) {
						VectorNegate( right, right );
					}
					if ( !SofiaAI_TrySetMoveIntent( ent, st, right, flankSpd, 250 ) ) {
						VectorNegate( right, right );
						SofiaAI_TrySetMoveIntent( ent, st, right, flankSpd, 250 );
					}
				}
			}
		}
	}

	g_doorsInitialized = qtrue;

	/* EMA playstyle classification & combat-gated anti-camp tracking */
	if ( plAlive ) {
		vec3_t vel2d;
		float spd, moveSample;

		vel2d[0] = pl->client->ps.velocity[0];
		vel2d[1] = pl->client->ps.velocity[1];
		vel2d[2] = 0.0f;
		spd = VectorLength( vel2d );

		if ( spd > 180.0f ) {
			moveSample = 1.0f;
		} else if ( spd > 60.0f ) {
			moveSample = 0.5f;
		} else {
			moveSample = 0.0f;
		}
		g_emaMoveRatio = g_emaMoveRatio * 0.95f + moveSample * 0.05f;

		if ( nearestCombatDist < 9000.0f ) {
			g_emaCombatDist = g_emaCombatDist * 0.92f + nearestCombatDist * 0.08f;
		}
		g_sofiaPlayerStyle = SofiaAI_ClassifyPlaystyle( g_emaCombatDist, g_emaMoveRatio );

		/* Only accumulate camp time during active combat so stealth crouching never pre-charges a flush grenade */
		if ( activeSquad > 0 && VectorDistance( pl->r.currentOrigin, g_campOrigin ) <= 128.0f ) {
			g_campTimeMs += SOFIA_TICK_INTERVAL_MS;
		} else {
			VectorCopy( pl->r.currentOrigin, g_campOrigin );
			g_campTimeMs = 0;
		}
	}

	/* Coordinated LKP pack search & Survival hunting */
	if ( plAlive &&
		 ( ( g_gametype.integer == GT_SURVIVAL && g_sofiaSurvivalHunt.integer ) || g_sofiaAI.integer ) &&
		 level.time >= g_nextSurvHuntTick ) {
		qboolean isSurv = ( g_gametype.integer == GT_SURVIVAL ) ? qtrue : qfalse;
		qboolean hasLkp = ( g_survivalLkpTime > 0 && level.time - g_survivalLkpTime < 25000 ) ? qtrue : qfalse;

		g_nextSurvHuntTick = level.time + ( SOFIA_SURV_HUNT_INTERVAL / 2 );
		g_survHuntPhase ^= 1;
		if ( isSurv || hasLkp ) {
			for ( i = 1; i < level.num_entities; i++ ) {
				gentity_t *ent = &g_entities[i];
				float ox, oy;
				vec3_t basePos, offset, searchPos;
				trace_t tr;

				if ( ( ( i + g_survHuntPhase ) & 1 ) != 0 ) {
					continue;
				}

				if ( !ent->inuse || !ent->client || ent->health <= 0 || ent->aiTeam == pl->aiTeam ) {
					continue;
				}
				if ( g_sofiaAIState[i].pinned || !SofiaAI_IsActionAllowed( i ) ) {
					continue;
				}
				if ( !isSurv && ( SofiaAI_IsMindlessOrBeast( ent ) || VectorDistance( ent->r.currentOrigin, g_survivalLkp ) > 700.0f ) ) {
					continue;
				}

				SofiaAI_SurvivalSearchOffset( i, level.time, &ox, &oy );
				if ( hasLkp ) {
					VectorCopy( g_survivalLkp, basePos );
				} else {
					VectorCopy( ent->r.currentOrigin, basePos );
				}
				basePos[2] += 24.0f;

				offset[0] = ox;
				offset[1] = oy;
				offset[2] = 0.0f;
				VectorAdd( basePos, offset, searchPos );

				/* Keep search offset inside solid room bounds on tight indoor maps */
				trap_Trace( &tr, basePos, NULL, NULL, searchPos, i, MASK_SOLID );
				if ( tr.fraction < 1.0f ) {
					VectorMA( basePos, tr.fraction * 0.85f, offset, searchPos );
				}
				AICast_AudibleEvent( 0, searchPos, 512.0f );
			}
		}
	}
}

void G_SofiaAI_ApplyMoveInput( int entityNum, vec3_t dir, float *speed ) {
	sofiaAIState_t *st;

	G_SofiaAIEnsureCvar();
	if ( !g_sofiaAI.integer || !speed || entityNum <= 0 || entityNum >= MAX_GENTITIES ) {
		return;
	}
	if ( !g_entities[entityNum].inuse || SofiaAI_IsNonTactical( &g_entities[entityNum] ) ) {
		return;
	}

	st = &g_sofiaAIState[entityNum];
	if ( st->moveUntil <= level.time || st->moveUntil > level.time + 5000 || st->moveSpeed <= 0.0f ) {
		return;
	}

	/* Urgent dodges/backpedals override; tactical repositions only fill idle movement */
	if ( *speed < 1.0f || st->moveSpeed >= 180.0f ) {
		VectorCopy( st->moveDir, dir );
		*speed = st->moveSpeed;
	}
}
