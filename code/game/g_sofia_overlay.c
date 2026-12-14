#include "g_local.h"
#include "g_survival.h"
#include "g_sofia_overlay.h"

#define MAX_SOFIA_SECRETS         64
#define MAX_SOFIA_TRIG_NAMES      96
#define MAX_SOFIA_CANDIDATES      128
#define MAX_SOFIA_SEND_MARKERS    32
#define SOFIA_MAX_SUPPLY_MARKERS  3
#define SOFIA_OVERLAY_TICK_MS     500
#define SOFIA_OVERLAY_FAST_TICK   200
#define SOFIA_MARKER_RESYNC_MS    3000
#define SOFIA_MARKER_BUF_SIZE     960
#define SOFIA_ENTRY_HIDE_DIST_SQ  ( 192.0f * 192.0f )

typedef enum {
	SOFIA_PRIO_OBJECTIVE = 0,
	SOFIA_PRIO_COMBAT    = 1, /* Active bosses & Survival wave stragglers */
	SOFIA_PRIO_EXIT      = 2,
	SOFIA_PRIO_SUPPLY    = 3, /* Low-HP emergency medkits (capped to 3 nearest) */
	SOFIA_PRIO_ENTRY     = 4,
	SOFIA_PRIO_SECRET    = 5,
	SOFIA_PRIO_TREASURE  = 6
} sofiaMarkerPrio_t;

typedef struct {
	char name[64];
	qboolean found;
} sofiaSecret_t;

typedef struct {
	char type;
	int priority;
	vec3_t pos;
	float distSq;
	char label[32];
} sofiaMarker_t;

static sofiaSecret_t g_sofiaSecrets[MAX_SOFIA_SECRETS];
static int g_numSofiaSecrets = 0;

static char g_sofiaExits[MAX_SOFIA_SECRETS][64];
static int g_numSofiaExits = 0;

static sofiaSecret_t g_sofiaObjectives[MAX_SOFIA_SECRETS];
static int g_numSofiaObjectives = 0;

static int g_nextMarkerTime = 0;
static int g_lastOverlayLevelTime = 0;
static int g_lastMarkerSendTime = 0;
static char g_lastMarkerBuf[SOFIA_MARKER_BUF_SIZE] = "";
static char g_lastRpcState[256] = "";
static qboolean g_markerForceSync = qtrue;

static vmCvar_t g_sofiaOverlayMaxDist;
static vmCvar_t g_sofiaOverlayLowHp;
static vmCvar_t g_sofiaOverlaySurvTrack;
static vmCvar_t g_sofiaOverlayTrackBosses;
static qboolean g_sofiaOverlayCvarsInit = qfalse;

static void G_SofiaOverlayEnsureCvars( void ) {
	if ( !g_sofiaOverlayCvarsInit ) {
		trap_Cvar_Register( &g_sofiaOverlayMaxDist, "g_sofiaOverlayMaxDist", "0", CVAR_ARCHIVE );
		trap_Cvar_Register( &g_sofiaOverlayLowHp, "g_sofiaOverlayLowHp", "35", CVAR_ARCHIVE );
		trap_Cvar_Register( &g_sofiaOverlaySurvTrack, "g_sofiaOverlaySurvTrack", "3", CVAR_ARCHIVE );
		trap_Cvar_Register( &g_sofiaOverlayTrackBosses, "g_sofiaOverlayTrackBosses", "1", CVAR_ARCHIVE );
		g_sofiaOverlayCvarsInit = qtrue;
	}
}

static void G_SofiaOverlayUpdateCvars( void ) {
	G_SofiaOverlayEnsureCvars();
	trap_Cvar_Update( &g_sofiaOverlayMaxDist );
	trap_Cvar_Update( &g_sofiaOverlayLowHp );
	trap_Cvar_Update( &g_sofiaOverlaySurvTrack );
	trap_Cvar_Update( &g_sofiaOverlayTrackBosses );
}

void G_SofiaOverlayInit( void ) {
	g_numSofiaSecrets = 0;
	g_numSofiaExits = 0;
	g_numSofiaObjectives = 0;
	g_nextMarkerTime = 0;
	g_lastOverlayLevelTime = 0;
	g_lastMarkerSendTime = 0;
	g_lastMarkerBuf[0] = '\0';
	g_lastRpcState[0] = '\0';
	g_markerForceSync = qtrue;
	G_SofiaOverlayUpdateCvars();
}

void G_RegisterSecretScriptName( const char *name ) {
	int i;
	if ( !name || !name[0] ) {
		return;
	}
	for ( i = 0; i < g_numSofiaSecrets; i++ ) {
		if ( !Q_stricmp( g_sofiaSecrets[i].name, name ) ) {
			return;
		}
	}
	if ( g_numSofiaSecrets < MAX_SOFIA_SECRETS ) {
		Q_strncpyz( g_sofiaSecrets[g_numSofiaSecrets].name, name, sizeof( g_sofiaSecrets[0].name ) );
		g_sofiaSecrets[g_numSofiaSecrets].found = qfalse;
		g_numSofiaSecrets++;
	}
}

void G_MarkSecretScriptFound( const char *name ) {
	int i;
	if ( !name || !name[0] ) {
		return;
	}
	for ( i = 0; i < g_numSofiaSecrets; i++ ) {
		if ( !Q_stricmp( g_sofiaSecrets[i].name, name ) ) {
			g_sofiaSecrets[i].found = qtrue;
			return;
		}
	}
}

static qboolean G_IsUnfoundSecretName( const char *name ) {
	int i;
	if ( !name || !name[0] ) {
		return qfalse;
	}
	for ( i = 0; i < g_numSofiaSecrets; i++ ) {
		if ( !Q_stricmp( g_sofiaSecrets[i].name, name ) ) {
			return !g_sofiaSecrets[i].found;
		}
	}
	return qfalse;
}

void G_RegisterExitScriptName( const char *name ) {
	int i;
	if ( !name || !name[0] ) {
		return;
	}
	for ( i = 0; i < g_numSofiaExits; i++ ) {
		if ( !Q_stricmp( g_sofiaExits[i], name ) ) {
			return;
		}
	}
	if ( g_numSofiaExits < MAX_SOFIA_SECRETS ) {
		Q_strncpyz( g_sofiaExits[g_numSofiaExits], name, sizeof( g_sofiaExits[0] ) );
		g_numSofiaExits++;
	}
}

static qboolean G_IsExitName( const char *name ) {
	int i;
	if ( !name || !name[0] ) {
		return qfalse;
	}
	for ( i = 0; i < g_numSofiaExits; i++ ) {
		if ( !Q_stricmp( g_sofiaExits[i], name ) ) {
			return qtrue;
		}
	}
	return qfalse;
}

void G_RegisterObjectiveScriptName( const char *name ) {
	int i;
	if ( !name || !name[0] ) {
		return;
	}
	for ( i = 0; i < g_numSofiaObjectives; i++ ) {
		if ( !Q_stricmp( g_sofiaObjectives[i].name, name ) ) {
			return;
		}
	}
	if ( g_numSofiaObjectives < MAX_SOFIA_SECRETS ) {
		Q_strncpyz( g_sofiaObjectives[g_numSofiaObjectives].name, name, sizeof( g_sofiaObjectives[0].name ) );
		g_sofiaObjectives[g_numSofiaObjectives].found = qfalse;
		g_numSofiaObjectives++;
	}
}

void G_MarkObjectiveScriptDone( const char *name ) {
	int i;
	if ( !name || !name[0] ) {
		return;
	}
	for ( i = 0; i < g_numSofiaObjectives; i++ ) {
		if ( !Q_stricmp( g_sofiaObjectives[i].name, name ) ) {
			g_sofiaObjectives[i].found = qtrue;
			return;
		}
	}
}

static qboolean G_IsActiveObjectiveName( const char *name ) {
	int i;
	if ( !name || !name[0] ) {
		return qfalse;
	}
	for ( i = 0; i < g_numSofiaObjectives; i++ ) {
		if ( !Q_stricmp( g_sofiaObjectives[i].name, name ) ) {
			return !g_sofiaObjectives[i].found;
		}
	}
	return qfalse;
}

static qboolean G_IsDoneObjectiveName( const char *name ) {
	int i;
	if ( !name || !name[0] ) {
		return qfalse;
	}
	for ( i = 0; i < g_numSofiaObjectives; i++ ) {
		if ( !Q_stricmp( g_sofiaObjectives[i].name, name ) ) {
			return g_sofiaObjectives[i].found;
		}
	}
	return qfalse;
}

static float SofiaOverlay_DistSq( const vec3_t a, const vec3_t b ) {
	float dx = a[0] - b[0];
	float dy = a[1] - b[1];
	float dz = a[2] - b[2];
	return dx * dx + dy * dy + dz * dz;
}

static qboolean SofiaOverlay_GetEntityPos( const gentity_t *ent, vec3_t out ) {
	if ( ent->r.absmin[0] != 0.0f || ent->r.absmax[0] != 0.0f ||
	     ent->r.absmin[1] != 0.0f || ent->r.absmax[1] != 0.0f ||
	     ent->r.absmin[2] != 0.0f || ent->r.absmax[2] != 0.0f ) {
		VectorAdd( ent->r.absmin, ent->r.absmax, out );
		VectorScale( out, 0.5f, out );
		return qtrue;
	}
	VectorCopy( ent->r.currentOrigin, out );
	if ( out[0] == 0.0f && out[1] == 0.0f && out[2] == 0.0f ) {
		return qfalse;
	}
	return qtrue;
}

static qboolean SofiaOverlay_IsLogicOnlyClass( const char *classname ) {
	if ( !classname || !classname[0] ) {
		return qfalse;
	}
	if ( !Q_stricmp( classname, "target_script_trigger" ) ||
	     !Q_stricmp( classname, "target_relay" ) ||
	     !Q_stricmp( classname, "target_delay" ) ||
	     !Q_stricmp( classname, "target_speaker" ) ||
	     !Q_stricmp( classname, "target_print" ) ||
	     !Q_stricmp( classname, "target_kill" ) ||
	     !Q_stricmp( classname, "info_null" ) ||
	     !Q_stricmp( classname, "info_notnull" ) ||
	     !Q_stricmp( classname, "ai_marker" ) ) {
		return qtrue;
	}
	return qfalse;
}

static qboolean SofiaOverlay_IsRelayClass( const char *classname ) {
	if ( !classname || !classname[0] ) {
		return qfalse;
	}
	return ( !Q_stricmp( classname, "target_relay" ) ||
	         !Q_stricmp( classname, "target_delay" ) ) ? qtrue : qfalse;
}

static qboolean SofiaOverlay_NameInList( const char **list, int count, const char *name ) {
	int i;
	if ( !name || !name[0] ) {
		return qfalse;
	}
	for ( i = 0; i < count; i++ ) {
		if ( !Q_stricmp( list[i], name ) ) {
			return qtrue;
		}
	}
	return qfalse;
}

static qboolean SofiaOverlay_AddUniqueName( const char **list, int *count, int maxCount, const char *name ) {
	if ( !name || !name[0] || *count >= maxCount ) {
		return qfalse;
	}
	if ( SofiaOverlay_NameInList( list, *count, name ) ) {
		return qfalse;
	}
	list[*count] = name;
	( *count )++;
	return qtrue;
}

static const char *SofiaOverlay_FindObjTarget( const char **names, const char **targets, int count, const char *name ) {
	int i;
	if ( !name || !name[0] ) {
		return NULL;
	}
	for ( i = 0; i < count; i++ ) {
		if ( !Q_stricmp( names[i], name ) ) {
			return targets[i];
		}
	}
	return NULL;
}

static qboolean SofiaOverlay_AddUniqueObjName( const char **names, const char **targets, int *count,
                                               int maxCount, const char *name, const char *target ) {
	if ( !name || !name[0] || !target || !target[0] || *count >= maxCount ) {
		return qfalse;
	}
	if ( SofiaOverlay_FindObjTarget( names, targets, *count, name ) != NULL ) {
		return qfalse;
	}
	names[*count] = name;
	targets[*count] = target;
	( *count )++;
	return qtrue;
}

static const char *SofiaOverlay_GetBossLabel( int aiCharacter ) {
	switch ( aiCharacter ) {
		case AICHAR_HEINRICH:        return "HEINRICH";
		case AICHAR_HELGA:           return "HELGA";
		case AICHAR_SUPERSOLDIER:
		case AICHAR_SUPERSOLDIER_LAB: return "SUPER~SOLDIER";
		case AICHAR_PROTOSOLDIER:    return "PROTO~SOLDIER";
		default:                     return NULL;
	}
}

static void G_SanitizeMarkerLabel( const char *src, char *dst, size_t dstsz, qboolean prettifyId ) {
	size_t j = 0;
	qboolean lastSep = qtrue;
	qboolean capNext = qtrue;

	if ( !dst || dstsz == 0 ) {
		return;
	}
	if ( !src || !src[0] ) {
		Q_strncpyz( dst, "OBJECTIVE", (int)dstsz );
		return;
	}

	while ( *src && j + 1 < dstsz && j < 28 ) {
		unsigned char c = (unsigned char)*src++;

		/* Strip Quake / RTCW ^color sequences (preserve ^^ as literal ^) */
		if ( c == '^' && *src ) {
			if ( *src == '^' ) {
				src++;
			} else {
				src++;
				continue;
			}
		}

		/* Strip characters that can break Cmd_TokenizeString or command framing */
		if ( c < 0x20 || c == '"' || c == ';' || c == '\\' ) {
			continue;
		}

		if ( c == ' ' || c == '\t' || c == ',' || ( prettifyId && c == '_' ) ) {
			if ( !lastSep && j > 0 ) {
				dst[j++] = '~';
				lastSep = qtrue;
				capNext = qtrue;
			}
			continue;
		}

		if ( prettifyId && capNext && c >= 'a' && c <= 'z' ) {
			c = (unsigned char)( c - 'a' + 'A' );
		}
		dst[j++] = (char)c;
		lastSep = qfalse;
		capNext = qfalse;
	}

	while ( j > 0 && dst[j - 1] == '~' ) {
		j--;
	}
	dst[j] = '\0';

	if ( dst[0] == '\0' ) {
		Q_strncpyz( dst, "OBJECTIVE", (int)dstsz );
	}
}

static void SofiaOverlay_AddMarker( sofiaMarker_t *list, int *count, char type, int priority,
                                    const vec3_t pos, const vec3_t plOrigin, const char *label ) {
	int i;
	float dedupSq;
	float distSq;

	if ( *count >= MAX_SOFIA_CANDIDATES ) {
		return;
	}

	switch ( priority ) {
		case SOFIA_PRIO_ENTRY:    dedupSq = 128.0f * 128.0f; break;
		case SOFIA_PRIO_OBJECTIVE: dedupSq = 96.0f * 96.0f;  break;
		case SOFIA_PRIO_COMBAT:   dedupSq = 24.0f * 24.0f;   break;
		case SOFIA_PRIO_SUPPLY:   dedupSq = 48.0f * 48.0f;   break;
		case SOFIA_PRIO_TREASURE: dedupSq = 16.0f * 16.0f;   break;
		default:                  dedupSq = 64.0f * 64.0f;   break;
	}

	/* Collapse duplicate triggers/brushes belonging to the same landmark */
	for ( i = 0; i < *count; i++ ) {
		if ( list[i].type != type || list[i].priority != priority ) {
			continue;
		}
		if ( type == 'O' && label && label[0] && list[i].label[0] && Q_stricmp( list[i].label, label ) != 0 ) {
			continue;
		}
		if ( SofiaOverlay_DistSq( list[i].pos, pos ) < dedupSq ) {
			return;
		}
	}

	distSq = SofiaOverlay_DistSq( pos, plOrigin );
	list[*count].type = type;
	list[*count].priority = priority;
	VectorCopy( pos, list[*count].pos );
	list[*count].distSq = distSq;
	if ( label && label[0] ) {
		Q_strncpyz( list[*count].label, label, sizeof( list[*count].label ) );
	} else {
		list[*count].label[0] = '\0';
	}
	( *count )++;
}

static void SofiaOverlay_SortMarkers( sofiaMarker_t *list, int count ) {
	int i, j;
	for ( i = 1; i < count; i++ ) {
		sofiaMarker_t key = list[i];
		j = i - 1;
		while ( j >= 0 &&
		        ( list[j].priority > key.priority ||
		          ( list[j].priority == key.priority && list[j].distSq > key.distSq ) ) ) {
			list[j + 1] = list[j];
			j--;
		}
		list[j + 1] = key;
	}
}

void G_SendSofiaMarkers( void ) {
	char buf[SOFIA_MARKER_BUF_SIZE];
	const char *trigNames[MAX_SOFIA_TRIG_NAMES];
	const char *exitTrigNames[MAX_SOFIA_TRIG_NAMES];
	const char *objTrigNames[MAX_SOFIA_TRIG_NAMES];
	const char *objTrigTarget[MAX_SOFIA_TRIG_NAMES];
	sofiaMarker_t markers[MAX_SOFIA_CANDIDATES];
	int numTrigNames = 0;
	int numExitTrigNames = 0;
	int numObjTrigNames = 0;
	int numMarkers = 0;
	int remTreas = 0;
	int liveHostiles = 0;
	int bufLen = 0;
	int sentCount = 0;
	int sentSupplies = 0;
	int i, hop;
	gentity_t *pl = &g_entities[0];
	vec3_t plOrigin;
	qboolean isSurvival;
	qboolean allSecretsFound;
	qboolean needMedkits;
	qboolean trackStragglers;
	qboolean hasDynamicMarkers = qfalse;
	float maxDistSq = 0.0f;

	G_SofiaOverlayUpdateCvars();

	if ( level.time < g_lastOverlayLevelTime ) {
		/* Quickload or map restart jumped level.time backward */
		g_nextMarkerTime = 0;
		g_lastMarkerSendTime = 0;
		g_markerForceSync = qtrue;
		g_lastRpcState[0] = '\0';
	}
	g_lastOverlayLevelTime = level.time;

	if ( level.time < g_nextMarkerTime ) {
		return;
	}

	if ( pl->inuse ) {
		VectorCopy( pl->r.currentOrigin, plOrigin );
	} else {
		VectorClear( plOrigin );
	}

	isSurvival = ( g_gametype.integer == GT_SURVIVAL ) ? qtrue : qfalse;
	allSecretsFound = ( level.numSecrets > 0 && pl->inuse && pl->numSecretsFound >= level.numSecrets ) ? qtrue : qfalse;
	needMedkits = ( g_sofiaOverlayLowHp.integer > 0 && pl->inuse && pl->health > 0 &&
	                pl->health <= g_sofiaOverlayLowHp.integer ) ? qtrue : qfalse;
	if ( g_sofiaOverlayMaxDist.integer > 0 ) {
		float d = (float)g_sofiaOverlayMaxDist.integer;
		maxDistSq = d * d;
	}

	/* Pass 1a: Collect target_script_trigger relays and count live hostiles */
	for ( i = 0; i < level.num_entities; i++ ) {
		gentity_t *ent = &g_entities[i];
		if ( !ent->inuse ) {
			continue;
		}
		if ( i > 0 && ent->client && ent->health > 0 && pl->inuse && ent->aiTeam != pl->aiTeam ) {
			liveHostiles++;
		}
		if ( ent->classname && !Q_stricmp( ent->classname, "target_script_trigger" ) &&
		     ent->target && ent->targetname && ent->targetname[0] ) {
			if ( !allSecretsFound && G_IsUnfoundSecretName( ent->target ) ) {
				SofiaOverlay_AddUniqueName( trigNames, &numTrigNames, MAX_SOFIA_TRIG_NAMES, ent->targetname );
			}
			if ( G_IsExitName( ent->target ) ) {
				SofiaOverlay_AddUniqueName( exitTrigNames, &numExitTrigNames, MAX_SOFIA_TRIG_NAMES, ent->targetname );
			}
			if ( G_IsActiveObjectiveName( ent->target ) ) {
				SofiaOverlay_AddUniqueObjName( objTrigNames, objTrigTarget, &numObjTrigNames,
				                               MAX_SOFIA_TRIG_NAMES, ent->targetname, ent->target );
			}
		}
	}

	/* Pass 1b: Propagate 2 extra hops through target_relay / target_delay chains */
	for ( hop = 0; hop < 2; hop++ ) {
		qboolean added = qfalse;
		for ( i = 0; i < level.num_entities; i++ ) {
			gentity_t *ent = &g_entities[i];
			const char *objTarget;
			if ( !ent->inuse || !ent->target || !ent->targetname || !ent->targetname[0] ) {
				continue;
			}
			if ( !SofiaOverlay_IsRelayClass( ent->classname ) ) {
				continue;
			}
			if ( !allSecretsFound &&
			     ( SofiaOverlay_NameInList( trigNames, numTrigNames, ent->target ) ||
			       G_IsUnfoundSecretName( ent->target ) ) ) {
				if ( SofiaOverlay_AddUniqueName( trigNames, &numTrigNames, MAX_SOFIA_TRIG_NAMES, ent->targetname ) ) {
					added = qtrue;
				}
			}
			if ( SofiaOverlay_NameInList( exitTrigNames, numExitTrigNames, ent->target ) ||
			     G_IsExitName( ent->target ) ) {
				if ( SofiaOverlay_AddUniqueName( exitTrigNames, &numExitTrigNames, MAX_SOFIA_TRIG_NAMES, ent->targetname ) ) {
					added = qtrue;
				}
			}
			objTarget = SofiaOverlay_FindObjTarget( objTrigNames, objTrigTarget, numObjTrigNames, ent->target );
			if ( !objTarget && G_IsActiveObjectiveName( ent->target ) ) {
				objTarget = ent->target;
			}
			if ( objTarget ) {
				if ( SofiaOverlay_AddUniqueObjName( objTrigNames, objTrigTarget, &numObjTrigNames,
				                                    MAX_SOFIA_TRIG_NAMES, ent->targetname, objTarget ) ) {
					added = qtrue;
				}
			}
		}
		if ( !added ) {
			break;
		}
	}

	trackStragglers = ( isSurvival && g_sofiaOverlaySurvTrack.integer > 0 &&
	                    liveHostiles > 0 && liveHostiles <= g_sofiaOverlaySurvTrack.integer ) ? qtrue : qfalse;

	/* Pass 2: Scan ALL active entities so remTreas is exact and high-priority markers are never starved */
	for ( i = 0; i < level.num_entities; i++ ) {
		gentity_t *ent = &g_entities[i];
		vec3_t pos;
		qboolean isSecret = qfalse;
		qboolean isExit = qfalse;
		const char *matchedObjName = NULL;

		if ( !ent->inuse ) {
			continue;
		}

		/* Active Bosses & Survival Last-Straggler tracking */
		if ( i > 0 && ent->client && ent->health > 0 && pl->inuse && ent->aiTeam != pl->aiTeam ) {
			const char *bossLbl = g_sofiaOverlayTrackBosses.integer ? SofiaOverlay_GetBossLabel( ent->aiCharacter ) : NULL;
			if ( bossLbl && ( isSurvival || ent->enemy == pl ) ) {
				VectorCopy( ent->r.currentOrigin, pos );
				pos[2] += 48.0f;
				SofiaOverlay_AddMarker( markers, &numMarkers, 'O', SOFIA_PRIO_COMBAT, pos, plOrigin, bossLbl );
				hasDynamicMarkers = qtrue;
			} else if ( trackStragglers ) {
				VectorCopy( ent->r.currentOrigin, pos );
				pos[2] += 48.0f;
				SofiaOverlay_AddMarker( markers, &numMarkers, 'O', SOFIA_PRIO_COMBAT, pos, plOrigin, "HOSTILE" );
				hasDynamicMarkers = qtrue;
			}
			continue;
		}

		/* Treasure pickups (always count remTreas even if filtered by maxDist) */
		if ( ent->item && ent->item->giType == IT_TREASURE &&
		     !( ent->s.eFlags & EF_NODRAW ) && !( ent->r.svFlags & SVF_NOCLIENT ) &&
		     ent->s.eType == ET_ITEM ) {
			remTreas++;
			VectorCopy( ent->r.currentOrigin, pos );
			pos[2] += 12.0f;
			if ( maxDistSq <= 0.0f || SofiaOverlay_DistSq( pos, plOrigin ) <= maxDistSq ) {
				SofiaOverlay_AddMarker( markers, &numMarkers, 'T', SOFIA_PRIO_TREASURE, pos, plOrigin, NULL );
			}
			continue;
		}

		/* Emergency low-HP medkit callouts */
		if ( needMedkits && ent->item && ent->item->giType == IT_HEALTH &&
		     !( ent->s.eFlags & EF_NODRAW ) && !( ent->r.svFlags & SVF_NOCLIENT ) &&
		     ent->r.contents != 0 && ent->s.eType == ET_ITEM ) {
			char lbl[32];
			VectorCopy( ent->r.currentOrigin, pos );
			pos[2] += 12.0f;
			G_SanitizeMarkerLabel( ent->item->pickup_name ? ent->item->pickup_name : "MEDKIT",
			                       lbl, sizeof( lbl ), qfalse );
			SofiaOverlay_AddMarker( markers, &numMarkers, 'O', SOFIA_PRIO_SUPPLY, pos, plOrigin, lbl );
			continue;
		}

		/* Key & clipboard objective pickups */
		if ( ent->item && ( ent->item->giType == IT_KEY || ent->item->giType == IT_CLIPBOARD ) &&
		     !( ent->s.eFlags & EF_NODRAW ) && !( ent->r.svFlags & SVF_NOCLIENT ) &&
		     ent->r.contents != 0 && ent->s.eType == ET_ITEM ) {
			char lbl[32];
			VectorCopy( ent->r.currentOrigin, pos );
			pos[2] += 12.0f;
			G_SanitizeMarkerLabel( ent->item->pickup_name, lbl, sizeof( lbl ), qfalse );
			SofiaOverlay_AddMarker( markers, &numMarkers, 'O', SOFIA_PRIO_OBJECTIVE, pos, plOrigin, lbl );
			continue;
		}

		/* Explicit map objective volumes (skip if linked objective script was marked complete) */
		if ( ent->classname && !Q_stricmp( ent->classname, "trigger_objective_info" ) ) {
			char lbl[32];
			if ( ( ent->scriptName && G_IsDoneObjectiveName( ent->scriptName ) ) ||
			     ( ent->targetname && G_IsDoneObjectiveName( ent->targetname ) ) ||
			     ( ent->target && G_IsDoneObjectiveName( ent->target ) ) ) {
				continue;
			}
			if ( SofiaOverlay_GetEntityPos( ent, pos ) ) {
				G_SanitizeMarkerLabel( ent->message, lbl, sizeof( lbl ), qfalse );
				SofiaOverlay_AddMarker( markers, &numMarkers, 'O', SOFIA_PRIO_OBJECTIVE, pos, plOrigin, lbl );
			}
			continue;
		}

		/* Level entry landmark (hide while standing right on spawn) */
		if ( ent->classname && !Q_stricmp( ent->classname, "info_player_start" ) ) {
			if ( SofiaOverlay_DistSq( ent->r.currentOrigin, plOrigin ) >= SOFIA_ENTRY_HIDE_DIST_SQ ) {
				SofiaOverlay_AddMarker( markers, &numMarkers, 'N', SOFIA_PRIO_ENTRY,
				                        ent->r.currentOrigin, plOrigin, NULL );
			}
			continue;
		}

		/* Skip already-broken func_explosive walls/objects */
		if ( ent->classname && !Q_stricmp( ent->classname, "func_explosive" ) &&
		     ( ent->health <= 0 || ( ent->s.eFlags & EF_NODRAW ) ) ) {
			continue;
		}

		/* Level exits */
		if ( ent->classname &&
		     ( !Q_stricmp( ent->classname, "trigger_changelevel" ) ||
		       !Q_stricmp( ent->classname, "target_changelevel" ) ) ) {
			isExit = qtrue;
		} else if ( !SofiaOverlay_IsLogicOnlyClass( ent->classname ) ) {
			if ( ent->target && SofiaOverlay_NameInList( exitTrigNames, numExitTrigNames, ent->target ) ) {
				isExit = qtrue;
			}
			if ( !isExit && ( ( ent->scriptName && G_IsExitName( ent->scriptName ) ) ||
			                  ( ent->target && G_IsExitName( ent->target ) ) ||
			                  ( ent->targetname && G_IsExitName( ent->targetname ) ) ) ) {
				isExit = qtrue;
			}
		}

		if ( isExit ) {
			if ( SofiaOverlay_GetEntityPos( ent, pos ) ) {
				SofiaOverlay_AddMarker( markers, &numMarkers, 'E', SOFIA_PRIO_EXIT, pos, plOrigin, NULL );
			}
			continue;
		}

		if ( SofiaOverlay_IsLogicOnlyClass( ent->classname ) ) {
			continue;
		}

		/* Script-registered active objectives */
		if ( ent->target ) {
			matchedObjName = SofiaOverlay_FindObjTarget( objTrigNames, objTrigTarget, numObjTrigNames, ent->target );
		}
		if ( !matchedObjName ) {
			if ( ent->scriptName && G_IsActiveObjectiveName( ent->scriptName ) ) {
				matchedObjName = ent->scriptName;
			} else if ( ent->target && G_IsActiveObjectiveName( ent->target ) ) {
				matchedObjName = ent->target;
			} else if ( ent->targetname && G_IsActiveObjectiveName( ent->targetname ) ) {
				matchedObjName = ent->targetname;
			}
		}
		if ( matchedObjName ) {
			if ( SofiaOverlay_GetEntityPos( ent, pos ) ) {
				char lbl[32];
				if ( ent->message && ent->message[0] ) {
					G_SanitizeMarkerLabel( ent->message, lbl, sizeof( lbl ), qfalse );
				} else if ( ent->item && ent->item->pickup_name ) {
					G_SanitizeMarkerLabel( ent->item->pickup_name, lbl, sizeof( lbl ), qfalse );
				} else {
					G_SanitizeMarkerLabel( matchedObjName, lbl, sizeof( lbl ), qtrue );
				}
				SofiaOverlay_AddMarker( markers, &numMarkers, 'O', SOFIA_PRIO_OBJECTIVE, pos, plOrigin, lbl );
			}
			continue;
		}

		/* Unfound secrets (auto-suppressed once map hits 100% secrets) */
		if ( !allSecretsFound ) {
			if ( ent->target && SofiaOverlay_NameInList( trigNames, numTrigNames, ent->target ) ) {
				isSecret = qtrue;
			}
			if ( !isSecret && ( ( ent->scriptName && G_IsUnfoundSecretName( ent->scriptName ) ) ||
			                    ( ent->target && G_IsUnfoundSecretName( ent->target ) ) ||
			                    ( ent->targetname && G_IsUnfoundSecretName( ent->targetname ) ) ) ) {
				isSecret = qtrue;
			}
			if ( isSecret && SofiaOverlay_GetEntityPos( ent, pos ) ) {
				if ( maxDistSq <= 0.0f || SofiaOverlay_DistSq( pos, plOrigin ) <= maxDistSq ) {
					SofiaOverlay_AddMarker( markers, &numMarkers, 'S', SOFIA_PRIO_SECRET, pos, plOrigin, NULL );
				}
			}
		}
	}

	/* Pace faster while moving enemy/boss markers are active, slower for static world markers */
	g_nextMarkerTime = level.time + ( hasDynamicMarkers ? SOFIA_OVERLAY_FAST_TICK : SOFIA_OVERLAY_TICK_MS );

	/* Sort by category priority, then closest to player */
	SofiaOverlay_SortMarkers( markers, numMarkers );

	/* Serialize safely without risk of truncating mid-token */
	buf[0] = '\0';
	for ( i = 0; i < numMarkers && sentCount < MAX_SOFIA_SEND_MARKERS; i++ ) {
		char entry[80];
		int entryLen;
		int px = (int)markers[i].pos[0];
		int py = (int)markers[i].pos[1];
		int pz = (int)markers[i].pos[2];

		if ( markers[i].priority == SOFIA_PRIO_SUPPLY ) {
			if ( sentSupplies >= SOFIA_MAX_SUPPLY_MARKERS ) {
				continue;
			}
			sentSupplies++;
		}

		if ( markers[i].type == 'O' ) {
			Com_sprintf( entry, sizeof( entry ), "O,%i,%i,%i,%s", px, py, pz,
			             markers[i].label[0] ? markers[i].label : "OBJECTIVE" );
		} else {
			Com_sprintf( entry, sizeof( entry ), "%c,%i,%i,%i", markers[i].type, px, py, pz );
		}

		entryLen = (int)strlen( entry );
		if ( bufLen + ( bufLen ? 1 : 0 ) + entryLen >= (int)sizeof( buf ) ) {
			break;
		}
		if ( bufLen > 0 ) {
			buf[bufLen++] = ' ';
		}
		memcpy( buf + bufLen, entry, (size_t)entryLen );
		bufLen += entryLen;
		buf[bufLen] = '\0';
		sentCount++;
	}

	if ( g_markerForceSync || strcmp( buf, g_lastMarkerBuf ) != 0 ||
	     ( level.time - g_lastMarkerSendTime ) >= SOFIA_MARKER_RESYNC_MS ) {
		Q_strncpyz( g_lastMarkerBuf, buf, sizeof( g_lastMarkerBuf ) );
		g_lastMarkerSendTime = level.time;
		g_markerForceSync = qfalse;
		trap_SendServerCommand( -1, va( "sofia_markers %s", buf ) );
	}

	/* Update Discord RPC telemetry cvar only when state changes */
	{
		char map[64] = "";
		char rpcBuf[256];
		const char *weap = "None";
		int hp = 0, secF = 0, treasF = 0, isSurv = 0, wave = 0, kills = 0, score = 0;

		trap_Cvar_VariableStringBuffer( "mapname", map, sizeof( map ) );
		if ( pl->inuse && pl->client ) {
			gitem_t *it = BG_FindItemForWeapon( pl->client->ps.weapon );
			hp = pl->health > 0 ? pl->health : 0;
			secF = pl->numSecretsFound;
			score = pl->client->ps.persistant[PERS_SCORE];
			kills = score;
			if ( it && it->pickup_name ) {
				weap = it->pickup_name;
			}
		}

		treasF = level.numTreasure - remTreas;
		if ( treasF < 0 ) {
			treasF = 0;
		}
		if ( isSurvival ) {
			isSurv = 1;
			wave = svParams.waveCount;
			kills = svParams.survivalKillCount;
		}

		Com_sprintf( rpcBuf, sizeof( rpcBuf ), "%s|%d|%s|%d|%d|%d|%d|%d|%d|%d|%d",
			map, hp, weap, secF, level.numSecrets, treasF, level.numTreasure, isSurv, wave, kills, score );
		if ( strcmp( rpcBuf, g_lastRpcState ) != 0 ) {
			Q_strncpyz( g_lastRpcState, rpcBuf, sizeof( g_lastRpcState ) );
			trap_Cvar_Set( "cl_sofiaRpcState", rpcBuf );
		}
	}
}