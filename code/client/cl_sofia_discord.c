#include "client.h"
#include "cl_sofia_discord.h"

#ifndef _WIN32
#include <ctype.h>
#include <errno.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>

#define DISCORD_APP_ID "1500118711774744737"

static cvar_t *cl_sofiaDiscordRPC = NULL;
static pthread_t g_rpcThread;
static pthread_mutex_t g_rpcMutex = PTHREAD_MUTEX_INITIALIZER;
static volatile int g_rpcRunning = 0;
static int g_rpcThreadStarted = 0;
static char g_rpcPendingState[256] = "MENU";
static time_t g_rpcStartTime = 0;

typedef struct {
	const char *map;
	const char *name;
} sofiaMapName_t;

static const sofiaMapName_t g_sofiaMapNames[] = {
	// Base Game
	{ "escape1", "Escape! - Part 1" },
	{ "escape2", "Escape! - Part 2" },
	{ "tram", "Tram Ride" },
	{ "village1", "Village" },
	{ "crypt1", "Catacombs" },
	{ "crypt2", "Crypt" },
	{ "church", "The Defiled Church" },
	{ "boss1", "The Dark Secret" },
	{ "forest", "Forest Compound" },
	{ "rocket", "Rocket Base" },
	{ "baseout", "Radar Installation" },
	{ "assault", "Air Base Assault" },
	{ "sfm", "Kugelstadt" },
	{ "factory", "The Bombed Factory" },
	{ "trainyard", "The Trainyards" },
	{ "swf", "Secret Weapons Facility" },
	{ "norway", "Ice Station Norway" },
	{ "xlabs", "X-Labs" },
	{ "boss2", "Super Soldier" },
	{ "dam", "Bramburg Dam" },
	{ "village2", "Paderborn Village" },
	{ "chateau", "Chateau Schufstaffel" },
	{ "dark", "Unhallowed Ground" },
	{ "dig", "The Dig" },
	{ "castle", "Return to Castle Wolfenstein" },
	{ "end", "Heinrich" },

	// PS2 / Xbox (Extended Edition / Cursed Sands)
	{ "intro", "Ras El-Hadid (Intro)" },
	{ "ee1", "Ras El-Hadid" },
	{ "ee2", "Cursed Sands" },
	{ "ee3", "The Oasis" },
	{ "ee4", "Tomb of the Ancients" },
	{ "ee5", "The Excavation" },
	{ "ee6", "Temple of Chaos" },
	{ "ee7", "Heart of Darkness" },
	{ "karsiah", "Karsiah (Cursed Sands)" },

	// Enemy Territory SP
	{ "oasis", "Siwa Oasis" },
	{ "oasis2", "Siwa Oasis - Part 2" },
	{ "oasis3", "Siwa Oasis - Part 3" },
	{ "battery", "Seawall Battery" },
	{ "battery2", "Seawall Battery - Part 2" },
	{ "battery3", "Seawall Battery - Part 3" },
	{ "goldrush", "Gold Rush" },
	{ "radar", "Wurzburg Radar" },
	{ "radar2", "Wurzburg Radar - Part 2" },
	{ "radar3", "Wurzburg Radar - Part 3" },
	{ "winter_radar", "Winter Wurzburg Radar" },
	{ "winter_radar2", "Winter Wurzburg Radar - Part 2" },
	{ "winter_radar3", "Winter Wurzburg Radar - Part 3" },
	{ "railgun", "Railgun" },
	{ "railgun2", "Railgun - Part 2" },
	{ "fueldump", "Fuel Dump" },
	{ "fueldump2", "Fuel Dump - Part 2" },
	{ "fueldump3", "Fuel Dump - Part 3" },
	{ "fueldump4", "Fuel Dump - Part 4" },
	{ "ice", "Ice" },
	{ "warbell", "Warbell" },
	{ "warbell2", "Warbell - Part 2" },

	// Survival
	{ "sv_barn", "Survival: Barn" },
	{ "sv_boss1", "Survival: Crypt" },
	{ "sv_castle", "Survival: Castle" },
	{ "sv_crypt1", "Survival: Catacombs" },
	{ "sv_dig", "Survival: Dig" },
	{ "sv_escape2", "Survival: Escape" },
	{ "sv_karsiah", "Survival: Karsiah" },
	{ "sv_kugelstadt", "Survival: Kugelstadt" },
	{ "sv_norway", "Survival: Norway" },
	{ "sv_river_outpost", "Survival: River Outpost" },
	{ "sv_safe", "Survival: Safehouse" },
	{ "sv_ee1", "Survival: Ras El-Hadid" },
	{ "sv_ee2", "Survival: Cursed Sands" },
	{ "sv_ee3", "Survival: The Oasis" },
	{ "sv_ee4", "Survival: Tomb" },
	{ "sv_ee5", "Survival: Excavation" },
	{ "sv_ee6", "Survival: Temple" },
	{ "sv_ee7", "Survival: Heart of Darkness" },

	{ NULL, NULL }
};

static void format_map_name( const char *raw, char *out, size_t outsz ) {
	size_t i;
	for ( i = 0; g_sofiaMapNames[i].map != NULL; i++ ) {
		if ( !Q_stricmp( raw, g_sofiaMapNames[i].map ) ) {
			Q_strncpyz( out, g_sofiaMapNames[i].name, (int)outsz );
			return;
		}
	}

	// The Dark Army: *_start, *_prologue, *_village, *_sewers, *_crypt, *_base, *_track, *_epilogue, realm1..10
	if ( !Q_stricmpn( raw, "realm", 5 ) && isdigit( (unsigned char)raw[5] ) ) {
		Com_sprintf( out, (int)outsz, "The Dark Army: Realm %s", raw + 5 );
		return;
	}
	if ( strstr( raw, "day_" ) || strstr( raw, "night_" ) || strstr( raw, "dark_" ) ) {
		const char *p = raw;
		size_t j = 0;
		Q_strncpyz( out, "The Dark Army: ", (int)outsz );
		j = strlen( out );
		int cap = 1;
		while ( *p && j + 1 < outsz ) {
			if ( *p == '_' ) {
				out[j++] = ' ';
				cap = 1;
			} else {
				out[j++] = cap ? (char)toupper( (unsigned char)*p ) : *p;
				cap = 0;
			}
			p++;
		}
		out[j] = '\0';
		return;
	}

	// Generic fallback
	{
		size_t j = 0;
		int cap = 1;
		while ( *raw && j + 1 < outsz ) {
			if ( *raw == '_' ) {
				out[j++] = ' ';
				cap = 1;
			} else {
				out[j++] = cap ? (char)toupper( (unsigned char)*raw ) : *raw;
				cap = 0;
			}
			raw++;
		}
		out[j] = '\0';
	}
}

static void json_escape( const char *in, char *out, size_t outsz ) {
	size_t j = 0;
	while ( *in && j + 2 < outsz ) {
		if ( *in == '"' || *in == '\\' ) {
			out[j++] = '\\';
		}
		out[j++] = *in++;
	}
	out[j] = '\0';
}

static int ipc_send_frame( int fd, uint32_t op, const char *json ) {
	uint32_t len = (uint32_t)strlen( json );
	uint32_t hdr[2] = { op, len };
	if ( write( fd, hdr, 8 ) != 8 ) return -1;
	if ( write( fd, json, len ) != (ssize_t)len ) return -1;
	return 0;
}

static void rpc_sleep_ms( int ms ) {
	int steps = ms / 200;
	int i;
	for ( i = 0; i < steps && g_rpcRunning; i++ ) {
		usleep( 200000 );
	}
}

static int ipc_connect( void ) {
	const char *xdg = getenv( "XDG_RUNTIME_DIR" );
	char flatpak[128];
	char path[256];
	int i;

	snprintf( flatpak, sizeof( flatpak ), "/run/user/%d/app/com.discordapp.Discord", (int)getuid() );

	for ( i = 0; i < 10; i++ ) {
		const char *bases[4];
		int b, n = 0;
		if ( xdg && xdg[0] ) {
			bases[n++] = xdg;
		}
		bases[n++] = flatpak;
		bases[n++] = "/tmp";
		for ( b = 0; b < n; b++ ) {
			struct sockaddr_un addr;
			int fd = socket( AF_UNIX, SOCK_STREAM, 0 );
			if ( fd < 0 ) continue;
			memset( &addr, 0, sizeof( addr ) );
			addr.sun_family = AF_UNIX;
			snprintf( path, sizeof( path ), "%s/discord-ipc-%d", bases[b], i );
			Q_strncpyz( addr.sun_path, path, sizeof( addr.sun_path ) );
			if ( connect( fd, (struct sockaddr *)&addr, sizeof( addr ) ) == 0 ) {
				char hs[128];
				char buf[512];
				snprintf( hs, sizeof( hs ), "{\"v\":1,\"client_id\":\"%s\"}", DISCORD_APP_ID );
				if ( ipc_send_frame( fd, 0, hs ) == 0 && read( fd, buf, sizeof( buf ) ) > 0 ) {
					return fd;
				}
			}
			close( fd );
		}
	}
	return -1;
}

static void *discord_worker( void *arg ) {
	int fd = -1;
	char lastSent[256] = "";
	(void)arg;

	while ( g_rpcRunning ) {
		char cur[256];
		pthread_mutex_lock( &g_rpcMutex );
		Q_strncpyz( cur, g_rpcPendingState, sizeof( cur ) );
		pthread_mutex_unlock( &g_rpcMutex );

		if ( fd < 0 ) {
			fd = ipc_connect();
			lastSent[0] = '\0';
			if ( fd < 0 ) {
				rpc_sleep_ms( 3000 );
				continue;
			}
		}

		if ( strcmp( cur, lastSent ) != 0 ) {
			char details[128] = "In Main Menu";
			char state[128] = "Ready for action";
			char dEsc[192], sEsc[192], payload[768];

			if ( strcmp( cur, "MENU" ) != 0 ) {
				char map[64] = "", weap[64] = "None";
				int hp = 100, sF = 0, sT = 0, tF = 0, tT = 0, isSurv = 0, wave = 0, kills = 0, score = 0;
				if ( sscanf( cur, "%63[^|]|%d|%63[^|]|%d|%d|%d|%d|%d|%d|%d|%d",
				             map, &hp, weap, &sF, &sT, &tF, &tT, &isSurv, &wave, &kills, &score ) >= 3 ) {
					char prettyMap[96];
					format_map_name( map, prettyMap, sizeof( prettyMap ) );
					if ( isSurv ) {
						Com_sprintf( details, sizeof( details ), "Survival - Wave %d (%s)", wave, prettyMap );
						Com_sprintf( state, sizeof( state ), "HP %d%% | %s | Kills %d | Score %d", hp, weap, kills, score );
					} else {
						Q_strncpyz( details, prettyMap, sizeof( details ) );
						Com_sprintf( state, sizeof( state ), "HP %d%% | %s | Kills %d | S:%d/%d G:%d/%d",
						             hp, weap, kills, sF, sT, tF, tT );
					}
				}
			}

			json_escape( details, dEsc, sizeof( dEsc ) );
			json_escape( state, sEsc, sizeof( sEsc ) );
			snprintf( payload, sizeof( payload ),
				"{\"cmd\":\"SET_ACTIVITY\",\"args\":{\"pid\":%d,\"activity\":{\"details\":\"%s\",\"state\":\"%s\",\"timestamps\":{\"start\":%ld}}},\"nonce\":\"1\"}",
				(int)getpid(), dEsc, sEsc, (long)g_rpcStartTime );

			if ( ipc_send_frame( fd, 1, payload ) != 0 ) {
				close( fd );
				fd = -1;
			} else {
				char drain[512];
				while ( recv( fd, drain, sizeof( drain ), MSG_DONTWAIT ) > 0 ) {}
				Q_strncpyz( lastSent, cur, sizeof( lastSent ) );
			}
		}

		rpc_sleep_ms( 2000 );
	}

	if ( fd >= 0 ) {
		close( fd );
	}
	return NULL;
}

void CL_SofiaDiscordInit( void ) {
	cl_sofiaDiscordRPC = Cvar_Get( "cl_sofiaDiscordRPC", "1", CVAR_ARCHIVE );
	Cvar_Get( "cl_sofiaRpcState", "MENU", 0 );
	if ( !cl_sofiaDiscordRPC || !cl_sofiaDiscordRPC->integer ) {
		return;
	}
	if ( !g_rpcThreadStarted ) {
		g_rpcStartTime = time( NULL );
		g_rpcRunning = 1;
		if ( pthread_create( &g_rpcThread, NULL, discord_worker, NULL ) == 0 ) {
			g_rpcThreadStarted = 1;
		} else {
			g_rpcRunning = 0;
		}
	}
}

void CL_SofiaDiscordShutdown( void ) {
	if ( g_rpcThreadStarted ) {
		g_rpcRunning = 0;
		pthread_join( g_rpcThread, NULL );
		g_rpcThreadStarted = 0;
	}
}

void CL_SofiaDiscordTick( void ) {
	static int nextTick = 0;
	const char *val;

	if ( !g_rpcThreadStarted ) {
		return;
	}
	if ( cls.realtime < nextTick ) {
		return;
	}
	nextTick = cls.realtime + 1000;

	if ( clc.state != CA_ACTIVE ) {
		val = "MENU";
	} else {
		val = Cvar_VariableString( "cl_sofiaRpcState" );
		if ( !val || !val[0] ) {
			val = "MENU";
		}
	}

	pthread_mutex_lock( &g_rpcMutex );
	Q_strncpyz( g_rpcPendingState, val, sizeof( g_rpcPendingState ) );
	pthread_mutex_unlock( &g_rpcMutex );
}

#else
void CL_SofiaDiscordInit( void ) {}
void CL_SofiaDiscordShutdown( void ) {}
void CL_SofiaDiscordTick( void ) {}
#endif
