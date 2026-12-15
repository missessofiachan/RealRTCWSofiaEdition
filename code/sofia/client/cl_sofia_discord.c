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
#include <strings.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>

#define DISCORD_APP_ID "1500118711774744737"

#define DISCORD_OP_HANDSHAKE 0u
#define DISCORD_OP_FRAME 1u
#define DISCORD_OP_CLOSE 2u
#define DISCORD_OP_PING 3u
#define DISCORD_OP_PONG 4u

#define RPC_MAX_FRAME_LEN 65536u
#define RPC_SOCKET_TIMEOUT_MS 1500
#define RPC_RECONNECT_INTERVAL_MS 3000
#define RPC_IDLE_POLL_MS 2000
#define RPC_STAT_THROTTLE_SEC 5

#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0
#endif

#ifndef SOCK_CLOEXEC
#define SOCK_CLOEXEC 0
#endif

#if defined( CLOCK_MONOTONIC ) && !defined( __APPLE__ )
#define RPC_USE_MONOTONIC_COND 1
#else
#define RPC_USE_MONOTONIC_COND 0
#endif

static cvar_t *cl_sofiaDiscordRPC = NULL;
static pthread_t g_rpcThread;
static pthread_mutex_t g_rpcMutex = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t g_rpcCond;
static int g_rpcCondInitialized = 0;
static int g_rpcRunning = 0;
static int g_rpcEnabled = 0;
static int g_rpcDirty = 0;
static int g_rpcThreadStarted = 0;
static int g_rpcNextTick = 0;
static char g_rpcPendingState[256] = "MENU";
static char g_rpcMainLastState[256] = "";
static int g_rpcMainLastEnabled = -1;
static time_t g_rpcStartTime = 0;

typedef struct {
	const char *map;
	const char *name;
} sofiaMapName_t;

typedef struct {
	char map[64];
	char weap[64];
	int hp;
	int sF;
	int sT;
	int tF;
	int tT;
	int isSurv;
	int wave;
	int kills;
	int score;
} sofiaRpcState_t;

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

	{ NULL, NULL } };

static void rpc_strlcpy( char *dst, const char *src, size_t dstsz ) {
	if ( !dst || dstsz == 0 ) {
		return;
	}
	if ( !src ) {
		dst[0] = '\0';
		return;
	}
	snprintf( dst, dstsz, "%s", src );
}

static int64_t rpc_mono_ms( void ) {
	struct timespec ts;
#if defined( CLOCK_MONOTONIC )
	if ( clock_gettime( CLOCK_MONOTONIC, &ts ) == 0 ) {
		return (int64_t)ts.tv_sec * 1000 + (int64_t)( ts.tv_nsec / 1000000 );
	}
#endif
	return (int64_t)time( NULL ) * 1000;
}

static int rpc_is_running_and_enabled( void ) {
	int ok;
	pthread_mutex_lock( &g_rpcMutex );
	ok = g_rpcRunning && g_rpcEnabled;
	pthread_mutex_unlock( &g_rpcMutex );
	return ok;
}

static void rpc_wait_ms( int ms ) {
	struct timespec ts;
	if ( ms <= 0 ) {
		return;
	}

	pthread_mutex_lock( &g_rpcMutex );
	if ( g_rpcRunning && !g_rpcDirty ) {
#if RPC_USE_MONOTONIC_COND
		clock_gettime( CLOCK_MONOTONIC, &ts );
#else
		clock_gettime( CLOCK_REALTIME, &ts );
#endif
		ts.tv_sec += ms / 1000;
		ts.tv_nsec += (long)( ms % 1000 ) * 1000000L;
		if ( ts.tv_nsec >= 1000000000L ) {
			ts.tv_sec += 1;
			ts.tv_nsec -= 1000000000L;
		}
		pthread_cond_timedwait( &g_rpcCond, &g_rpcMutex, &ts );
	}
	pthread_mutex_unlock( &g_rpcMutex );
}

static void format_title_case( const char *in, char *out, size_t outsz, size_t start ) {
	size_t j = start;
	int cap = 1;
	while ( *in && j + 1 < outsz ) {
		if ( *in == '_' ) {
			out[j++] = ' ';
			cap = 1;
		} else {
			out[j++] = cap ? (char)toupper( (unsigned char)*in ) : *in;
			cap = 0;
		}
		in++;
	}
	if ( outsz > 0 ) {
		out[j] = '\0';
	}
}

static void format_map_name( const char *raw, char *out, size_t outsz ) {
	size_t i;
	if ( !out || outsz == 0 ) {
		return;
	}
	if ( !raw || !raw[0] ) {
		rpc_strlcpy( out, "Unknown Map", outsz );
		return;
	}

	for ( i = 0; g_sofiaMapNames[i].map != NULL; i++ ) {
		if ( strcasecmp( raw, g_sofiaMapNames[i].map ) == 0 ) {
			rpc_strlcpy( out, g_sofiaMapNames[i].name, outsz );
			return;
		}
	}

	// The Dark Army: *_start, *_prologue, *_village, *_sewers, *_crypt, *_base, *_track, *_epilogue, realm1..10
	if ( strncasecmp( raw, "realm", 5 ) == 0 && isdigit( (unsigned char)raw[5] ) ) {
		snprintf( out, outsz, "The Dark Army: Realm %s", raw + 5 );
		return;
	}
	if ( strstr( raw, "day_" ) || strstr( raw, "night_" ) || strstr( raw, "dark_" ) ) {
		rpc_strlcpy( out, "The Dark Army: ", outsz );
		format_title_case( raw, out, outsz, strlen( out ) );
		return;
	}

	// Generic fallback
	format_title_case( raw, out, outsz, 0 );
}

static int next_pipe_field( const char **cursor, char *out, size_t outsz ) {
	const char *p;
	const char *sep;
	size_t len;

	if ( !cursor || !*cursor ) {
		return 0;
	}
	p = *cursor;
	sep = strchr( p, '|' );
	if ( sep ) {
		len = (size_t)( sep - p );
		*cursor = sep + 1;
	} else {
		len = strlen( p );
		*cursor = NULL;
	}

	if ( out && outsz > 0 ) {
		if ( len >= outsz ) {
			len = outsz - 1;
		}
		if ( len > 0 ) {
			memcpy( out, p, len );
		}
		out[len] = '\0';
	}
	return 1;
}

static int parse_int_field( const char **cursor, int fallback ) {
	char tmp[32];
	char *end = NULL;
	long v;
	if ( !next_pipe_field( cursor, tmp, sizeof( tmp ) ) || tmp[0] == '\0' ) {
		return fallback;
	}
	v = strtol( tmp, &end, 10 );
	if ( end == tmp ) {
		return fallback;
	}
	return (int)v;
}

static int parse_rpc_state( const char *raw, sofiaRpcState_t *st ) {
	const char *cursor = raw;
	if ( !raw || !raw[0] || !st ) {
		return 0;
	}
	memset( st, 0, sizeof( *st ) );
	st->hp = 100;
	rpc_strlcpy( st->weap, "None", sizeof( st->weap ) );

	if ( !next_pipe_field( &cursor, st->map, sizeof( st->map ) ) || st->map[0] == '\0' ) {
		return 0;
	}
	if ( !cursor ) {
		return 0;
	}

	st->hp = parse_int_field( &cursor, 100 );
	if ( next_pipe_field( &cursor, st->weap, sizeof( st->weap ) ) ) {
		if ( st->weap[0] == '\0' ) {
			rpc_strlcpy( st->weap, "None", sizeof( st->weap ) );
		}
	}
	st->sF = parse_int_field( &cursor, 0 );
	st->sT = parse_int_field( &cursor, 0 );
	st->tF = parse_int_field( &cursor, 0 );
	st->tT = parse_int_field( &cursor, 0 );
	st->isSurv = parse_int_field( &cursor, 0 );
	st->wave = parse_int_field( &cursor, 0 );
	st->kills = parse_int_field( &cursor, 0 );
	st->score = parse_int_field( &cursor, 0 );
	return 1;
}

static void json_escape( const char *in, char *out, size_t outsz ) {
	size_t j = 0;
	if ( !out || outsz == 0 ) {
		return;
	}
	while ( in && *in ) {
		unsigned char c = (unsigned char)*in++;
		// Strip RTCW / Quake ^color sequences (preserve ^^ as literal ^)
		if ( c == '^' && *in ) {
			if ( *in == '^' ) {
				in++;
			} else {
				in++;
				continue;
			}
		}
		if ( c < 0x20 ) {
			c = ' ';
		}
		if ( c == '"' || c == '\\' ) {
			if ( j + 2 >= outsz ) {
				break;
			}
			out[j++] = '\\';
			out[j++] = (char)c;
		} else {
			if ( j + 1 >= outsz ) {
				break;
			}
			out[j++] = (char)c;
		}
	}
	out[j] = '\0';
}

static int ipc_send_all( int fd, const void *buf, size_t len ) {
	const uint8_t *p = (const uint8_t *)buf;
	while ( len > 0 ) {
		ssize_t n = send( fd, p, len, MSG_NOSIGNAL );
		if ( n < 0 ) {
			if ( errno == EINTR ) {
				continue;
			}
			return -1;
		}
		if ( n == 0 ) {
			return -1;
		}
		p += (size_t)n;
		len -= (size_t)n;
	}
	return 0;
}

static int ipc_recv_exact( int fd, void *buf, size_t len ) {
	uint8_t *p = (uint8_t *)buf;
	while ( len > 0 ) {
		ssize_t n = recv( fd, p, len, 0 );
		if ( n < 0 ) {
			if ( errno == EINTR ) {
				continue;
			}
			return -1;
		}
		if ( n == 0 ) {
			return -1;
		}
		p += (size_t)n;
		len -= (size_t)n;
	}
	return 0;
}

static int ipc_discard_exact( int fd, size_t len ) {
	char sink[512];
	while ( len > 0 ) {
		size_t chunk = len < sizeof( sink ) ? len : sizeof( sink );
		if ( ipc_recv_exact( fd, sink, chunk ) != 0 ) {
			return -1;
		}
		len -= chunk;
	}
	return 0;
}

static int ipc_send_frame( int fd, uint32_t op, const char *json ) {
	uint32_t len = (uint32_t)strlen( json );
	uint32_t hdr[2] = { op, len };
	if ( ipc_send_all( fd, hdr, sizeof( hdr ) ) != 0 ) {
		return -1;
	}
	return ipc_send_all( fd, json, len );
}

static int ipc_read_handshake( int fd ) {
	uint32_t hdr[2];
	if ( ipc_recv_exact( fd, hdr, sizeof( hdr ) ) != 0 ) {
		return -1;
	}
	if ( hdr[1] > RPC_MAX_FRAME_LEN ) {
		return -1;
	}
	if ( hdr[1] > 0 && ipc_discard_exact( fd, hdr[1] ) != 0 ) {
		return -1;
	}
	return ( hdr[0] == DISCORD_OP_FRAME ) ? 0 : -1;
}

static int ipc_poll_incoming( int fd ) {
	for ( ;; ) {
		uint32_t hdr[2];
		ssize_t r = recv( fd, hdr, sizeof( hdr ), MSG_DONTWAIT );
		if ( r < 0 ) {
			if ( errno == EAGAIN || errno == EWOULDBLOCK ) {
				return 0;
			}
			if ( errno == EINTR ) {
				continue;
			}
			return -1;
		}
		if ( r == 0 ) {
			return -1;
		}
		if ( (size_t)r < sizeof( hdr ) ) {
			if ( ipc_recv_exact( fd, (uint8_t *)hdr + r, sizeof( hdr ) - (size_t)r ) != 0 ) {
				return -1;
			}
		}

		if ( hdr[1] > RPC_MAX_FRAME_LEN ) {
			return -1;
		}

		if ( hdr[0] == DISCORD_OP_PING ) {
			char pingBuf[1024];
			if ( hdr[1] < sizeof( pingBuf ) ) {
				if ( hdr[1] > 0 && ipc_recv_exact( fd, pingBuf, hdr[1] ) != 0 ) {
					return -1;
				}
				pingBuf[hdr[1]] = '\0';
				if ( ipc_send_frame( fd, DISCORD_OP_PONG, pingBuf ) != 0 ) {
					return -1;
				}
			} else {
				if ( ipc_discard_exact( fd, hdr[1] ) != 0 ) {
					return -1;
				}
				if ( ipc_send_frame( fd, DISCORD_OP_PONG, "{}" ) != 0 ) {
					return -1;
				}
			}
			continue;
		}

		if ( hdr[1] > 0 && ipc_discard_exact( fd, hdr[1] ) != 0 ) {
			return -1;
		}
		if ( hdr[0] == DISCORD_OP_CLOSE ) {
			return -1;
		}
	}
}

static void add_unique_dir( const char **dirs, int *count, int maxDirs, const char *candidate ) {
	int i;
	if ( !candidate || !candidate[0] || *count >= maxDirs ) {
		return;
	}
	for ( i = 0; i < *count; i++ ) {
		if ( strcmp( dirs[i], candidate ) == 0 ) {
			return;
		}
	}
	dirs[( *count )++] = candidate;
}

static int ipc_connect( void ) {
	const char *xdg = getenv( "XDG_RUNTIME_DIR" );
	const char *tmpdir = getenv( "TMPDIR" );
	char xdgFlatpak[160] = "";
	char xdgSnap[160] = "";
	char uidFlatpak[128] = "";
	const char *bases[6];
	int n = 0;
	int i, b;

	if ( xdg && xdg[0] ) {
		snprintf( xdgFlatpak, sizeof( xdgFlatpak ), "%s/app/com.discordapp.Discord", xdg );
		snprintf( xdgSnap, sizeof( xdgSnap ), "%s/snap.discord", xdg );
	}
	snprintf( uidFlatpak, sizeof( uidFlatpak ), "/run/user/%d/app/com.discordapp.Discord", (int)getuid() );

	add_unique_dir( bases, &n, 6, xdg );
	add_unique_dir( bases, &n, 6, xdgFlatpak );
	add_unique_dir( bases, &n, 6, uidFlatpak );
	add_unique_dir( bases, &n, 6, xdgSnap );
	add_unique_dir( bases, &n, 6, tmpdir );
	add_unique_dir( bases, &n, 6, "/tmp" );

	for ( i = 0; i < 10; i++ ) {
		for ( b = 0; b < n; b++ ) {
			struct sockaddr_un addr;
			struct timeval tv;
			int pathLen;
			int fd;

			if ( !rpc_is_running_and_enabled() ) {
				return -1;
			}

			memset( &addr, 0, sizeof( addr ) );
			addr.sun_family = AF_UNIX;
			pathLen = snprintf( addr.sun_path, sizeof( addr.sun_path ), "%s/discord-ipc-%d", bases[b], i );
			if ( pathLen < 0 || (size_t)pathLen >= sizeof( addr.sun_path ) ) {
				continue;
			}

			fd = socket( AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0 );
			if ( fd < 0 ) {
				continue;
			}

			tv.tv_sec = RPC_SOCKET_TIMEOUT_MS / 1000;
			tv.tv_usec = ( RPC_SOCKET_TIMEOUT_MS % 1000 ) * 1000;
			setsockopt( fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof( tv ) );
			setsockopt( fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof( tv ) );

			if ( connect( fd, (struct sockaddr *)&addr, sizeof( addr ) ) == 0 ) {
				char hs[128];
				snprintf( hs, sizeof( hs ), "{\"v\":1,\"client_id\":\"%s\"}", DISCORD_APP_ID );
				if ( ipc_send_frame( fd, DISCORD_OP_HANDSHAKE, hs ) == 0 && ipc_read_handshake( fd ) == 0 ) {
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
	char lastContextKey[80] = "";
	int64_t lastSendMs = 0;
	unsigned long nonce = 0;
	(void)arg;

	for ( ;; ) {
		char cur[256];
		int running, enabled;
		int waitMs = RPC_IDLE_POLL_MS;

		pthread_mutex_lock( &g_rpcMutex );
		running = g_rpcRunning;
		enabled = g_rpcEnabled;
		rpc_strlcpy( cur, g_rpcPendingState, sizeof( cur ) );
		g_rpcDirty = 0;
		pthread_mutex_unlock( &g_rpcMutex );

		if ( !running ) {
			break;
		}

		if ( !enabled ) {
			if ( fd >= 0 ) {
				close( fd );
				fd = -1;
				lastSent[0] = '\0';
				lastContextKey[0] = '\0';
			}
			rpc_wait_ms( RPC_IDLE_POLL_MS );
			continue;
		}

		if ( fd < 0 ) {
			fd = ipc_connect();
			lastSent[0] = '\0';
			lastContextKey[0] = '\0';
			lastSendMs = 0;
			if ( fd < 0 ) {
				rpc_wait_ms( RPC_RECONNECT_INTERVAL_MS );
				continue;
			}
		} else if ( ipc_poll_incoming( fd ) != 0 ) {
			close( fd );
			fd = -1;
			lastSent[0] = '\0';
			lastContextKey[0] = '\0';
			rpc_wait_ms( RPC_RECONNECT_INTERVAL_MS );
			continue;
		}

		if ( strcmp( cur, lastSent ) != 0 ) {
			char details[128] = "In Main Menu";
			char state[128] = "Ready for action";
			char contextKey[80] = "MENU";
			char dEsc[256], sEsc[256], payload[1024];
			int64_t nowMs = rpc_mono_ms();
			int contextChanged;

			if ( strcmp( cur, "MENU" ) != 0 ) {
				sofiaRpcState_t st;
				if ( parse_rpc_state( cur, &st ) ) {
					char prettyMap[96];
					format_map_name( st.map, prettyMap, sizeof( prettyMap ) );
					snprintf( contextKey, sizeof( contextKey ), "%d:%s", st.isSurv ? 1 : 0, st.map );
					if ( st.isSurv ) {
						snprintf( details, sizeof( details ), "Survival - Wave %d (%s)", st.wave, prettyMap );
						snprintf( state, sizeof( state ), "HP %d%% | %s | Kills %d | Score %d",
								  st.hp, st.weap, st.kills, st.score );
					} else {
						rpc_strlcpy( details, prettyMap, sizeof( details ) );
						snprintf( state, sizeof( state ), "HP %d%% | %s | Kills %d | S:%d/%d G:%d/%d",
								  st.hp, st.weap, st.kills, st.sF, st.sT, st.tF, st.tT );
					}
				}
			}

			contextChanged = ( lastSent[0] == '\0' || strcmp( contextKey, lastContextKey ) != 0 );
			if ( !contextChanged && lastSendMs > 0 && ( nowMs - lastSendMs ) < (int64_t)RPC_STAT_THROTTLE_SEC * 1000 ) {
				int remaining = (int)( (int64_t)RPC_STAT_THROTTLE_SEC * 1000 - ( nowMs - lastSendMs ) );
				if ( remaining < waitMs ) {
					waitMs = remaining > 50 ? remaining : 50;
				}
			} else {
				json_escape( details, dEsc, sizeof( dEsc ) );
				json_escape( state, sEsc, sizeof( sEsc ) );
				snprintf( payload, sizeof( payload ),
						  "{\"cmd\":\"SET_ACTIVITY\",\"args\":{\"pid\":%d,\"activity\":{\"details\":\"%s\",\"state\":\"%s\",\"timestamps\":{\"start\":%ld}}},\"nonce\":\"%lu\"}",
						  (int)getpid(), dEsc, sEsc, (long)g_rpcStartTime, ++nonce );

				if ( ipc_send_frame( fd, DISCORD_OP_FRAME, payload ) != 0 ) {
					close( fd );
					fd = -1;
					lastSent[0] = '\0';
					lastContextKey[0] = '\0';
					waitMs = RPC_RECONNECT_INTERVAL_MS;
				} else {
					rpc_strlcpy( lastSent, cur, sizeof( lastSent ) );
					rpc_strlcpy( lastContextKey, contextKey, sizeof( lastContextKey ) );
					lastSendMs = nowMs;
				}
			}
		}

		rpc_wait_ms( waitMs );
	}

	if ( fd >= 0 ) {
		close( fd );
	}
	return NULL;
}

static void CL_SofiaDiscordStartThread( void ) {
	pthread_condattr_t attr;

	if ( g_rpcThreadStarted ) {
		return;
	}

	if ( !g_rpcCondInitialized ) {
		pthread_condattr_init( &attr );
#if RPC_USE_MONOTONIC_COND
		pthread_condattr_setclock( &attr, CLOCK_MONOTONIC );
#endif
		if ( pthread_cond_init( &g_rpcCond, &attr ) != 0 ) {
			pthread_condattr_destroy( &attr );
			return;
		}
		pthread_condattr_destroy( &attr );
		g_rpcCondInitialized = 1;
	}

	pthread_mutex_lock( &g_rpcMutex );
	g_rpcStartTime = time( NULL );
	g_rpcRunning = 1;
	g_rpcEnabled = 1;
	g_rpcDirty = 1;
	pthread_mutex_unlock( &g_rpcMutex );

	if ( pthread_create( &g_rpcThread, NULL, discord_worker, NULL ) == 0 ) {
		g_rpcThreadStarted = 1;
	} else {
		pthread_mutex_lock( &g_rpcMutex );
		g_rpcRunning = 0;
		g_rpcEnabled = 0;
		pthread_mutex_unlock( &g_rpcMutex );
	}
}

void CL_SofiaDiscordInit( void ) {
	cl_sofiaDiscordRPC = Cvar_Get( "cl_sofiaDiscordRPC", "1", CVAR_ARCHIVE );
	Cvar_Get( "cl_sofiaRpcState", "MENU", 0 );
	g_rpcNextTick = 0;

	if ( cl_sofiaDiscordRPC && cl_sofiaDiscordRPC->integer ) {
		CL_SofiaDiscordStartThread();
	}
}

void CL_SofiaDiscordShutdown( void ) {
	g_rpcNextTick = 0;
	if ( g_rpcThreadStarted ) {
		pthread_mutex_lock( &g_rpcMutex );
		g_rpcRunning = 0;
		g_rpcEnabled = 0;
		g_rpcDirty = 1;
		pthread_cond_signal( &g_rpcCond );
		pthread_mutex_unlock( &g_rpcMutex );

		pthread_join( g_rpcThread, NULL );
		g_rpcThreadStarted = 0;
	}
	if ( g_rpcCondInitialized ) {
		pthread_cond_destroy( &g_rpcCond );
		g_rpcCondInitialized = 0;
	}
}

void CL_SofiaDiscordTick( void ) {
	const char *val;
	int enabled;
	int changed = 0;

	if ( !cl_sofiaDiscordRPC ) {
		return;
	}

	enabled = cl_sofiaDiscordRPC->integer ? 1 : 0;
	if ( enabled && !g_rpcThreadStarted ) {
		CL_SofiaDiscordStartThread();
	}
	if ( !g_rpcThreadStarted ) {
		return;
	}

	if ( cls.realtime >= g_rpcNextTick - 2000 && cls.realtime < g_rpcNextTick ) {
		return;
	}
	g_rpcNextTick = cls.realtime + 1000;

	if ( !enabled || clc.state != CA_ACTIVE ) {
		val = "MENU";
	} else {
		val = Cvar_VariableString( "cl_sofiaRpcState" );
		if ( !val || !val[0] ) {
			val = "MENU";
		}
	}

	if ( g_rpcMainLastEnabled == enabled && strcmp( g_rpcMainLastState, val ) == 0 ) {
		return;
	}

	if ( pthread_mutex_trylock( &g_rpcMutex ) != 0 ) {
		/* Worker thread holds mutex (e.g. during wakeup); retry soon without blocking main thread */
		g_rpcNextTick = cls.realtime + 100;
		return;
	}
	if ( g_rpcEnabled != enabled ) {
		g_rpcEnabled = enabled;
		changed = 1;
	}
	if ( strcmp( g_rpcPendingState, val ) != 0 ) {
		rpc_strlcpy( g_rpcPendingState, val, sizeof( g_rpcPendingState ) );
		changed = 1;
	}
	if ( changed ) {
		g_rpcDirty = 1;
		pthread_cond_signal( &g_rpcCond );
	}
	pthread_mutex_unlock( &g_rpcMutex );

	g_rpcMainLastEnabled = enabled;
	rpc_strlcpy( g_rpcMainLastState, val, sizeof( g_rpcMainLastState ) );
}

#else
void CL_SofiaDiscordInit( void ) {}
void CL_SofiaDiscordShutdown( void ) {}
void CL_SofiaDiscordTick( void ) {}
#endif
