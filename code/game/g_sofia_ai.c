#include "g_local.h"
#include "g_sofia_ai.h"
#include "g_sofia_ai_math.h"

typedef struct {
	float suppression;
	int radioStartTime;
	vec3_t radioPos;
	vec3_t moveDir;
	float moveSpeed;
	int moveUntil;
} sofiaAIState_t;

static void SofiaAI_SetMoveIntent( sofiaAIState_t *st, const vec3_t dir, float speed, int durationMs ) {
	VectorCopy( dir, st->moveDir );
	st->moveSpeed = speed;
	st->moveUntil = level.time + durationMs;
}

static vmCvar_t g_sofiaExemptBosses;
static void G_SofiaAIEnsureCvar( void );

static qboolean SofiaAI_IsBossOrSpecial( const gentity_t *ent ) {
	G_SofiaAIEnsureCvar();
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

static sofiaAIState_t g_sofiaAIState[MAX_GENTITIES];
static int g_sofiaDoorState[MAX_GENTITIES];
static sofiaPlaystyle_t g_sofiaPlayerStyle = SOFIA_STYLE_BALANCED;
static vec3_t g_campOrigin;
static int g_campTimeMs = 0;
static int g_lastFlushTime = -20000;
static vec3_t g_survivalLkp;
static int g_survivalLkpTime = 0;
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

void G_SofiaAI_Init( void ) {
	memset( g_sofiaAIState, 0, sizeof( g_sofiaAIState ) );
	memset( g_sofiaDoorState, 0, sizeof( g_sofiaDoorState ) );
	g_sofiaPlayerStyle = SOFIA_STYLE_BALANCED;
	VectorClear( g_campOrigin );
	g_campTimeMs = 0;
	g_lastFlushTime = -20000;
	VectorClear( g_survivalLkp );
	g_survivalLkpTime = 0;
	G_SofiaAIEnsureCvar();
}

static float PointToSegmentDist( vec3_t p, vec3_t a, vec3_t b ) {
	vec3_t ab, ap, proj;
	float abLenSq, t;
	VectorSubtract( b, a, ab );
	VectorSubtract( p, a, ap );
	abLenSq = DotProduct( ab, ab );
	if ( abLenSq <= 0.001f ) {
		return VectorLength( ap );
	}
	t = DotProduct( ap, ab ) / abLenSq;
	if ( t < 0.0f ) t = 0.0f;
	if ( t > 1.0f ) t = 1.0f;
	VectorMA( a, t, ab, proj );
	return VectorDistance( p, proj );
}

void G_SofiaAI_OnBulletTrace( int attackerNum, vec3_t start, vec3_t end ) {
	int i;
	G_SofiaAIEnsureCvar();
	trap_Cvar_Update( &g_sofiaAI );
	if ( !g_sofiaAI.integer || attackerNum != 0 ) {
		return;
	}
	for ( i = 1; i < level.num_entities; i++ ) {
		gentity_t *ent = &g_entities[i];
		float d;
		if ( !ent->inuse || !ent->client || ent->health <= 0 ) {
			continue;
		}
		if ( ent->aiTeam == g_entities[0].aiTeam || SofiaAI_IsBossOrSpecial( ent ) ) {
			continue;
		}
		d = PointToSegmentDist( ent->r.currentOrigin, start, end );
		if ( d < 96.0f ) {
			g_sofiaAIState[i].suppression = SofiaAI_AddSuppression( g_sofiaAIState[i].suppression, d, 96.0f );
		}
	}
}

float G_SofiaAI_GetSpreadMult( int entNum ) {
	float mult;
	G_SofiaAIEnsureCvar();
	trap_Cvar_Update( &g_sofiaAI );
	if ( !g_sofiaAI.integer || entNum <= 0 || entNum >= MAX_GENTITIES ) {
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
	trap_Cvar_Update( &g_sofiaAI );
	if ( !g_sofiaAI.integer || entNum <= 0 || entNum >= MAX_GENTITIES || SofiaAI_IsBossOrSpecial( &g_entities[entNum] ) ) {
		return qfalse;
	}
	return SofiaAI_IsPinned( g_sofiaAIState[entNum].suppression ) ? qtrue : qfalse;
}

qboolean G_SofiaAI_HasFriendlyInLineOfFire( gentity_t *attacker, vec3_t start, vec3_t end ) {
	trace_t tr;
	gentity_t *hit;
	G_SofiaAIEnsureCvar();
	trap_Cvar_Update( &g_sofiaAI );
	if ( !g_sofiaAI.integer || !attacker || attacker->s.number == 0 ) {
		return qfalse;
	}
	trap_Trace( &tr, start, NULL, NULL, end, attacker->s.number, MASK_SHOT );
	if ( tr.entityNum >= 0 && tr.entityNum < MAX_GENTITIES ) {
		hit = &g_entities[tr.entityNum];
		if ( hit->inuse && hit->client && hit->aiTeam == attacker->aiTeam ) {
			return qtrue;
		}
	}
	return qfalse;
}

void G_SofiaAI_QueueRadioAlert( int entNum, vec3_t pos ) {
	if ( entNum <= 0 || entNum >= MAX_GENTITIES ) {
		return;
	}
	if ( g_sofiaAIState[entNum].radioStartTime == 0 ) {
		g_sofiaAIState[entNum].radioStartTime = level.time;
		VectorCopy( pos, g_sofiaAIState[entNum].radioPos );
	}
	VectorCopy( pos, g_survivalLkp );
	g_survivalLkpTime = level.time;
}

void G_SofiaAI_OnDamaged( gentity_t *victim, gentity_t *attacker ) {
	vec3_t dir, ang;
	G_SofiaAIEnsureCvar();
	trap_Cvar_Update( &g_sofiaAI );
	if ( !g_sofiaAI.integer || !victim || !attacker ) {
		return;
	}
	if ( victim->s.number <= 0 || !victim->client || victim->health <= 0 ) {
		return;
	}
	VectorSubtract( attacker->r.currentOrigin, victim->r.currentOrigin, dir );
	vectoangles( dir, ang );
	victim->client->ps.viewangles[YAW] = ang[YAW];
	VectorCopy( attacker->r.currentOrigin, g_survivalLkp );
	g_survivalLkpTime = level.time;
}

void G_SofiaAI_Tick( void ) {
	static int nextTick = 0;
	static int nextSurvHuntTick = 0;
	int i, g, squadIdx = 0, activeSquad = 0;
	sofiaSquadSlots_t slots;
	vec3_t grenades[8];
	int numGrenades = 0;
	gentity_t *pl = &g_entities[0];
	int plHasMelee = 0;

	G_SofiaAIEnsureCvar();
	trap_Cvar_Update( &g_sofiaAI );
	trap_Cvar_Update( &g_sofiaSurvivalHunt );
	if ( !g_sofiaAI.integer || level.time < nextTick ) {
		return;
	}
	nextTick = level.time + 100;

	if ( pl->inuse && pl->client && pl->client->ps.weapon == WP_KNIFE ) {
		plHasMelee = 1;
	}

	for ( i = 1; i < level.num_entities; i++ ) {
		gentity_t *ent = &g_entities[i];
		if ( ent->inuse && ent->client && ent->health > 0 && pl->inuse && ent->aiTeam != pl->aiTeam &&
		     !SofiaAI_IsPinned( g_sofiaAIState[i].suppression ) &&
		     VectorDistance( ent->r.currentOrigin, pl->r.currentOrigin ) < 1200.0f ) {
			activeSquad++;
		}
	}
	SofiaAI_InitSquadSlots( &slots, activeSquad );

	for ( i = 1; i < level.num_entities; i++ ) {
		gentity_t *ent = &g_entities[i];
		sofiaAIState_t *st = &g_sofiaAIState[i];
		if ( !ent->inuse ) {
			continue;
		}
		if ( ent->classname && ( !Q_stricmp( ent->classname, "func_door" ) || !Q_stricmp( ent->classname, "func_door_rotating" ) ) ) {
			int curState = ( ent->moverState != MOVER_POS1 ) ? 1 : 0;
			if ( SofiaAI_DoorChangedToOpen( g_sofiaDoorState[i], curState ) ) {
				vec3_t center;
				VectorAdd( ent->r.absmin, ent->r.absmax, center );
				VectorScale( center, 0.5f, center );
				AICast_AudibleEvent( 0, center, 384.0f );
			}
			g_sofiaDoorState[i] = curState;
			continue;
		}
		if ( ent->health <= 0 ) {
			st->suppression = 0.0f;
			st->radioStartTime = 0;
			continue;
		}
		if ( st->suppression > 0.0f ) {
			st->suppression = SofiaAI_DecaySuppression( st->suppression, 0.1f );
		}
		if ( SofiaAI_RadioAlertReady( st->radioStartTime, level.time, 2000, 1 ) ) {
			st->radioStartTime = 0;
			AICast_AudibleEvent( i, st->radioPos, 1024.0f );
		}

		if ( ent->client && pl->inuse && ent->aiTeam != pl->aiTeam && !SofiaAI_IsBossOrSpecial( ent ) ) {
			qboolean dodged = qfalse;
			for ( g = 0; g < numGrenades; g++ ) {
				float gd = VectorDistance( ent->r.currentOrigin, grenades[g] );
				if ( SofiaAI_ShouldDodgeGrenade( gd, 220.0f ) ) {
					vec3_t away;
					VectorSubtract( ent->r.currentOrigin, grenades[g], away );
					away[2] = 0.0f;
					VectorNormalize( away );
					VectorMA( ent->client->ps.velocity, 0.0f, away, ent->client->ps.velocity );
					SofiaAI_SetMoveIntent( st, away, 240.0f, 250 );
					dodged = qtrue;
					break;
				}
			}
			if ( !dodged && SofiaAI_ShouldMeleeBackpedal( VectorDistance( ent->r.currentOrigin, pl->r.currentOrigin ), plHasMelee ) ) {
				vec3_t away;
				VectorSubtract( ent->r.currentOrigin, pl->r.currentOrigin, away );
				away[2] = 0.0f;
				VectorNormalize( away );
				SofiaAI_SetMoveIntent( st, away, 180.0f, 250 );
			} else if ( !dodged && ent->client->ps.weapon > 0 &&
			            SofiaAI_ShouldTakeReloadCover( ent->client->ps.ammoclip[ent->client->ps.weapon] ) ) {
				vec3_t away;
				VectorSubtract( ent->r.currentOrigin, pl->r.currentOrigin, away );
				away[2] = 0.0f;
				VectorNormalize( away );
				SofiaAI_SetMoveIntent( st, away, 120.0f, 250 );
			} else if ( !dodged && SofiaAI_IsPinned( st->suppression ) ) {
				ent->client->ps.pm_flags |= PMF_DUCKED;
			} else if ( !dodged && st->suppression >= 0.35f && st->suppression < 0.75f ) {
				vec3_t right, dir;
				VectorSubtract( pl->r.currentOrigin, ent->r.currentOrigin, dir );
				right[0] = -dir[1]; right[1] = dir[0]; right[2] = 0.0f;
				VectorNormalize( right );
				if ( i % 2 == 0 ) {
					VectorNegate( right, right );
				}
				SofiaAI_SetMoveIntent( st, right, 95.0f, 250 );
			} else if ( !dodged && ( ent->client->ps.ammoclip[WP_GRENADE_LAUNCHER] > 0 || ent->client->ps.ammoclip[WP_GRENADE_PINEAPPLE] > 0 ) &&
			            SofiaAI_ShouldFlushGrenade( g_campTimeMs, VectorDistance( ent->r.currentOrigin, g_campOrigin ), level.time - g_lastFlushTime ) &&
			            SofiaAI_TryClaimGrenade( &slots ) ) {
				trace_t tr;
				vec3_t overhead, start, dir;
				int nadeWp = ( ent->client->ps.ammoclip[WP_GRENADE_LAUNCHER] > 0 ) ? WP_GRENADE_LAUNCHER : WP_GRENADE_PINEAPPLE;
				VectorCopy( ent->r.currentOrigin, overhead );
				overhead[2] += 64.0f;
				trap_Trace( &tr, ent->r.currentOrigin, NULL, NULL, overhead, i, MASK_SOLID );
				if ( tr.fraction >= 0.9f ) {
					VectorCopy( ent->r.currentOrigin, start );
					start[2] += 36.0f;
					VectorSubtract( g_campOrigin, start, dir );
					VectorNormalize( dir );
					dir[2] += 0.35f;
					VectorNormalize( dir );
					fire_grenade( ent, start, dir, nadeWp );
					ent->client->ps.ammoclip[nadeWp]--;
					g_lastFlushTime = level.time;
					g_campTimeMs = 0;
				}
			} else if ( !dodged && SofiaAI_ShouldBoundAdvance( squadIdx, level.time, 0 ) && SofiaAI_TryClaimAdvance( &slots ) ) {
				vec3_t fwd;
				VectorSubtract( pl->r.currentOrigin, ent->r.currentOrigin, fwd );
				fwd[2] = 0.0f;
				VectorNormalize( fwd );
				SofiaAI_SetMoveIntent( st, fwd, 90.0f, 250 );
				squadIdx++;
			} else if ( !dodged && SofiaAI_AssignSquadRole( squadIdx++ ) == SOFIA_ROLE_FLANK && SofiaAI_TryClaimFlank( &slots ) ) {
				vec3_t right, dir;
				float flankSpd = ( g_sofiaPlayerStyle == SOFIA_STYLE_SNIPER ) ? 105.0f : 65.0f;
				VectorSubtract( pl->r.currentOrigin, ent->r.currentOrigin, dir );
				right[0] = -dir[1]; right[1] = dir[0]; right[2] = 0.0f;
				VectorNormalize( right );
				if ( squadIdx % 4 >= 2 ) {
					VectorNegate( right, right );
				}
				SofiaAI_SetMoveIntent( st, right, flankSpd, 250 );
			}
		}
	}

	if ( pl->inuse && pl->client ) {
		float spd = VectorLength( pl->client->ps.velocity );
		g_sofiaPlayerStyle = SofiaAI_ClassifyPlaystyle( ( spd > 220.0f ) ? 280.0f : 600.0f, ( spd > 220.0f ) ? 0.7f : 0.2f );
		if ( VectorDistance( pl->r.currentOrigin, g_campOrigin ) <= 128.0f ) {
			g_campTimeMs += 100;
		} else {
			VectorCopy( pl->r.currentOrigin, g_campOrigin );
			g_campTimeMs = 0;
		}
	}

	if ( ( ( g_gametype.integer == GT_SURVIVAL && g_sofiaSurvivalHunt.integer ) || g_sofiaAI.integer ) &&
	     level.time >= nextSurvHuntTick ) {
		qboolean isSurv = ( g_gametype.integer == GT_SURVIVAL ) ? qtrue : qfalse;
		qboolean hasLkp = ( g_survivalLkpTime > 0 && level.time - g_survivalLkpTime < 25000 ) ? qtrue : qfalse;
		nextSurvHuntTick = level.time + 4000;
		if ( isSurv || hasLkp ) {
			for ( i = 1; i < level.num_entities; i++ ) {
				gentity_t *ent = &g_entities[i];
				float ox, oy;
				vec3_t searchPos;
				if ( !ent->inuse || !ent->client || ent->health <= 0 || !pl->inuse || ent->aiTeam == pl->aiTeam ) {
					continue;
				}
				if ( SofiaAI_IsPinned( g_sofiaAIState[i].suppression ) ) {
					continue;
				}
				if ( !isSurv && VectorDistance( ent->r.currentOrigin, g_survivalLkp ) > 700.0f ) {
					continue;
				}
				SofiaAI_SurvivalSearchOffset( i, level.time, &ox, &oy );
				if ( hasLkp ) {
					VectorCopy( g_survivalLkp, searchPos );
				} else {
					VectorCopy( ent->r.currentOrigin, searchPos );
				}
				searchPos[0] += ox;
				searchPos[1] += oy;
				AICast_AudibleEvent( i, searchPos, 512.0f );
			}
		}
	}
}

void G_SofiaAI_ApplyMoveInput( int entityNum, vec3_t dir, float *speed ) {
	sofiaAIState_t *st;

	G_SofiaAIEnsureCvar();
	if ( !g_sofiaAI.integer || entityNum < 0 || entityNum >= MAX_GENTITIES || SofiaAI_IsBossOrSpecial( &g_entities[entityNum] ) ) {
		return;
	}

	st = &g_sofiaAIState[entityNum];
	if ( st->moveUntil <= level.time || st->moveSpeed <= 0.0f ) {
		return;
	}

	/* Urgent dodges/backpedals override; tactical repositions only fill idle movement */
	if ( *speed < 1.0f || st->moveSpeed >= 180.0f ) {
		VectorCopy( st->moveDir, dir );
		*speed = st->moveSpeed;
	}
}
