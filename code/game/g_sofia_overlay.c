#include "g_local.h"
#include "g_survival.h"
#include "g_sofia_overlay.h"

#define MAX_SOFIA_SECRETS 64
typedef struct {
	char name[64];
	qboolean found;
} sofiaSecret_t;

static sofiaSecret_t g_sofiaSecrets[MAX_SOFIA_SECRETS];
static int g_numSofiaSecrets = 0;

static char g_sofiaExits[MAX_SOFIA_SECRETS][64];
static int g_numSofiaExits = 0;

static sofiaSecret_t g_sofiaObjectives[MAX_SOFIA_SECRETS];
static int g_numSofiaObjectives = 0;

void G_SofiaOverlayInit( void ) {
	g_numSofiaSecrets = 0;
	g_numSofiaExits = 0;
	g_numSofiaObjectives = 0;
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

static void G_SanitizeMarkerLabel( const char *src, char *dst, size_t dstsz ) {
	size_t j = 0;
	if ( !src || !src[0] ) {
		Q_strncpyz( dst, "OBJECTIVE", (int)dstsz );
		return;
	}
	while ( *src && j + 1 < dstsz && j < 24 ) {
		char c = *src++;
		if ( c == ' ' || c == '\t' || c == ',' ) {
			dst[j++] = '~';
		} else {
			dst[j++] = c;
		}
	}
	dst[j] = '\0';
}

void G_SendSofiaMarkers( void ) {
	static int nextMarkerTime = 0;
	char buf[1024];
	const char *trigNames[32];
	const char *exitTrigNames[32];
	int numTrigNames = 0;
	int numExitTrigNames = 0;
	int count = 0;
	int remTreas = 0;
	int i, j;

	if ( level.time < nextMarkerTime ) {
		return;
	}
	nextMarkerTime = level.time + 500;

	for ( i = 0; i < level.num_entities; i++ ) {
		gentity_t *ent = &g_entities[i];
		if ( ent->inuse && ent->classname && !Q_stricmp( ent->classname, "target_script_trigger" ) &&
		     ent->target && ent->targetname && ent->targetname[0] ) {
			if ( numTrigNames < 32 && G_IsUnfoundSecretName( ent->target ) ) {
				trigNames[numTrigNames++] = ent->targetname;
			}
			if ( numExitTrigNames < 32 && G_IsExitName( ent->target ) ) {
				exitTrigNames[numExitTrigNames++] = ent->targetname;
			}
		}
	}

	buf[0] = '\0';
	for ( i = 0; i < level.num_entities && count < 32; i++ ) {
		gentity_t *ent = &g_entities[i];
		qboolean isSecret = qfalse;
		qboolean isExit = qfalse;
		if ( !ent->inuse ) {
			continue;
		}

		if ( ent->item && ent->item->giType == IT_TREASURE && !( ent->s.eFlags & EF_NODRAW ) && ent->s.eType == ET_ITEM ) {
			remTreas++;
			Q_strcat( buf, sizeof( buf ), va( "%sT,%i,%i,%i", count ? " " : "",
				(int)ent->r.currentOrigin[0], (int)ent->r.currentOrigin[1], (int)ent->r.currentOrigin[2] ) );
			count++;
			continue;
		}

		if ( ent->item && ( ent->item->giType == IT_KEY || ent->item->giType == IT_CLIPBOARD ) &&
		     !( ent->s.eFlags & EF_NODRAW ) && !( ent->r.svFlags & SVF_NOCLIENT ) &&
		     ent->r.contents != 0 && ent->s.eType == ET_ITEM ) {
			char lbl[32];
			G_SanitizeMarkerLabel( ent->item->pickup_name, lbl, sizeof( lbl ) );
			Q_strcat( buf, sizeof( buf ), va( "%sO,%i,%i,%i,%s", count ? " " : "",
				(int)ent->r.currentOrigin[0], (int)ent->r.currentOrigin[1], (int)ent->r.currentOrigin[2], lbl ) );
			count++;
			continue;
		}

		if ( ent->classname && !Q_stricmp( ent->classname, "trigger_objective_info" ) ) {
			vec3_t pos;
			char lbl[32];
			G_SanitizeMarkerLabel( ent->message, lbl, sizeof( lbl ) );
			if ( ent->r.absmin[0] != 0 || ent->r.absmax[0] != 0 || ent->r.absmin[1] != 0 || ent->r.absmax[1] != 0 ) {
				VectorAdd( ent->r.absmin, ent->r.absmax, pos );
				VectorScale( pos, 0.5f, pos );
			} else {
				VectorCopy( ent->r.currentOrigin, pos );
			}
			Q_strcat( buf, sizeof( buf ), va( "%sO,%i,%i,%i,%s", count ? " " : "",
				(int)pos[0], (int)pos[1], (int)pos[2], lbl ) );
			count++;
			continue;
		}

		if ( ent->classname && !Q_stricmp( ent->classname, "info_player_start" ) ) {
			Q_strcat( buf, sizeof( buf ), va( "%sN,%i,%i,%i", count ? " " : "",
				(int)ent->r.currentOrigin[0], (int)ent->r.currentOrigin[1], (int)ent->r.currentOrigin[2] ) );
			count++;
			continue;
		}

		if ( ent->classname && ( !Q_stricmp( ent->classname, "trigger_changelevel" ) || !Q_stricmp( ent->classname, "target_changelevel" ) ) ) {
			isExit = qtrue;
		} else if ( ent->target ) {
			for ( j = 0; j < numExitTrigNames; j++ ) {
				if ( !Q_stricmp( ent->target, exitTrigNames[j] ) ) {
					isExit = qtrue;
					break;
				}
			}
		}
		if ( !isExit && ( ( ent->scriptName && G_IsExitName( ent->scriptName ) ) ||
		     ( ent->target && G_IsExitName( ent->target ) ) ||
		     ( ent->targetname && G_IsExitName( ent->targetname ) ) ) ) {
			if ( !ent->classname || Q_stricmp( ent->classname, "target_script_trigger" ) != 0 ) {
				isExit = qtrue;
			}
		}

		if ( isExit ) {
			vec3_t pos;
			if ( ent->r.absmin[0] != 0 || ent->r.absmax[0] != 0 || ent->r.absmin[1] != 0 || ent->r.absmax[1] != 0 ) {
				VectorAdd( ent->r.absmin, ent->r.absmax, pos );
				VectorScale( pos, 0.5f, pos );
			} else {
				VectorCopy( ent->r.currentOrigin, pos );
			}
			Q_strcat( buf, sizeof( buf ), va( "%sE,%i,%i,%i", count ? " " : "",
				(int)pos[0], (int)pos[1], (int)pos[2] ) );
			count++;
			continue;
		}

		if ( ent->target ) {
			for ( j = 0; j < numTrigNames; j++ ) {
				if ( !Q_stricmp( ent->target, trigNames[j] ) ) {
					isSecret = qtrue;
					break;
				}
			}
		}

		if ( !isSecret && ( ( ent->scriptName && G_IsUnfoundSecretName( ent->scriptName ) ) ||
		     ( ent->target && G_IsUnfoundSecretName( ent->target ) ) ||
		     ( ent->targetname && G_IsUnfoundSecretName( ent->targetname ) ) ) ) {
			if ( !ent->classname || Q_stricmp( ent->classname, "target_script_trigger" ) != 0 ) {
				isSecret = qtrue;
			}
		}

		if ( isSecret ) {
			vec3_t pos;
			if ( ent->r.absmin[0] != 0 || ent->r.absmax[0] != 0 || ent->r.absmin[1] != 0 || ent->r.absmax[1] != 0 ) {
				VectorAdd( ent->r.absmin, ent->r.absmax, pos );
				VectorScale( pos, 0.5f, pos );
			} else {
				VectorCopy( ent->r.currentOrigin, pos );
			}
			Q_strcat( buf, sizeof( buf ), va( "%sS,%i,%i,%i", count ? " " : "",
				(int)pos[0], (int)pos[1], (int)pos[2] ) );
			count++;
		}
	}

	trap_SendServerCommand( -1, va( "sofia_markers %s", buf ) );

	{
		char map[64] = "";
		const char *weap = "None";
		int hp = 0, secF = 0, treasF = 0, isSurv = 0, wave = 0, kills = 0, score = 0;
		gentity_t *pl = &g_entities[0];
		trap_Cvar_VariableStringBuffer( "mapname", map, sizeof( map ) );
		if ( pl->inuse && pl->client ) {
			hp = pl->health > 0 ? pl->health : 0;
			secF = pl->numSecretsFound;
			score = pl->client->ps.persistant[PERS_SCORE];
			kills = score;
			gitem_t *it = BG_FindItemForWeapon( pl->client->ps.weapon );
			if ( it && it->pickup_name ) {
				weap = it->pickup_name;
			}
		}
		treasF = level.numTreasure - remTreas;
		if ( treasF < 0 ) treasF = 0;
		if ( g_gametype.integer == GT_SURVIVAL ) {
			isSurv = 1;
			wave = svParams.waveCount;
			kills = svParams.survivalKillCount;
		}
		trap_Cvar_Set( "cl_sofiaRpcState", va( "%s|%d|%s|%d|%d|%d|%d|%d|%d|%d|%d",
			map, hp, weap, secF, level.numSecrets, treasF, level.numTreasure, isSurv, wave, kills, score ) );
	}
}
