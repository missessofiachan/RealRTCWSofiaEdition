#include "client.h"
#include "cl_sofia_discord.h"
#include "cl_sofia_discord_math.h"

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
static sofiaRpcSnapshot_t g_rpcPendingSnap;
static sofiaRpcSnapshot_t g_rpcMainLastSnap;
static int g_rpcMainLastEnabled = -1;
static char g_rpcLastFsGame[64] = "";
static int g_rpcCachedIsMod = 0;
static char g_rpcCachedModName[96] = "RealRTCW \xE2\x80\x94 Sofia Edition";
static time_t g_rpcStartTime = 0;

static void rpc_strlcpy( char *dst, const char *src, size_t dstsz ) {
	SofiaDiscord_StrlcpyUtf8( dst, src, dstsz );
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

/* Pure-C formatting, parsing, and JSON helpers live in cl_sofia_discord_math.h */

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
	sofiaRpcSnapshot_t lastSent;
	int hasLastSent = 0;
	char lastContextKey[192] = "";
	int64_t lastSendMs = 0;
	unsigned long nonce = 0;
	(void)arg;

	memset( &lastSent, 0, sizeof( lastSent ) );

	for ( ;; ) {
		sofiaRpcSnapshot_t cur;
		int running, enabled;
		int waitMs = RPC_IDLE_POLL_MS;

		pthread_mutex_lock( &g_rpcMutex );
		running = g_rpcRunning;
		enabled = g_rpcEnabled;
		cur = g_rpcPendingSnap;
		g_rpcDirty = 0;
		pthread_mutex_unlock( &g_rpcMutex );

		if ( !running ) {
			break;
		}

		if ( !enabled ) {
			if ( fd >= 0 ) {
				char clearPayload[256];
				if ( SofiaDiscord_BuildClearActivityJson( (int)getpid(), ++nonce, clearPayload, sizeof( clearPayload ) ) ) {
					(void)ipc_send_frame( fd, DISCORD_OP_FRAME, clearPayload );
				}
				close( fd );
				fd = -1;
				hasLastSent = 0;
				lastContextKey[0] = '\0';
			}
			rpc_wait_ms( RPC_IDLE_POLL_MS );
			continue;
		}

		if ( fd < 0 ) {
			fd = ipc_connect();
			hasLastSent = 0;
			lastContextKey[0] = '\0';
			lastSendMs = 0;
			if ( fd < 0 ) {
				rpc_wait_ms( RPC_RECONNECT_INTERVAL_MS );
				continue;
			}
		} else if ( ipc_poll_incoming( fd ) != 0 ) {
			close( fd );
			fd = -1;
			hasLastSent = 0;
			lastContextKey[0] = '\0';
			rpc_wait_ms( RPC_RECONNECT_INTERVAL_MS );
			continue;
		}

		if ( !hasLastSent || memcmp( &cur, &lastSent, sizeof( cur ) ) != 0 ) {
			sofiaRpcCard_t card;
			char payload[2048];
			int64_t nowMs = rpc_mono_ms();
			int contextChanged;

			SofiaDiscord_BuildCard( &cur, &card );
			contextChanged = ( !hasLastSent || strcmp( card.contextKey, lastContextKey ) != 0 );

			if ( !contextChanged && lastSendMs > 0 && ( nowMs - lastSendMs ) < (int64_t)RPC_STAT_THROTTLE_SEC * 1000 ) {
				int remaining = (int)( (int64_t)RPC_STAT_THROTTLE_SEC * 1000 - ( nowMs - lastSendMs ) );
				if ( remaining < waitMs ) {
					waitMs = remaining > 50 ? remaining : 50;
				}
			} else if ( SofiaDiscord_BuildSetActivityJson(
							&card, (int)getpid(), (long)g_rpcStartTime, ++nonce, payload, sizeof( payload ) ) ) {
				if ( ipc_send_frame( fd, DISCORD_OP_FRAME, payload ) != 0 ) {
					close( fd );
					fd = -1;
					hasLastSent = 0;
					lastContextKey[0] = '\0';
					waitMs = RPC_RECONNECT_INTERVAL_MS;
				} else {
					lastSent = cur;
					hasLastSent = 1;
					rpc_strlcpy( lastContextKey, card.contextKey, sizeof( lastContextKey ) );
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
	memset( &g_rpcPendingSnap, 0, sizeof( g_rpcPendingSnap ) );
	rpc_strlcpy( g_rpcPendingSnap.rawState, "MENU", sizeof( g_rpcPendingSnap.rawState ) );
	rpc_strlcpy( g_rpcPendingSnap.modName, "RealRTCW \xE2\x80\x94 Sofia Edition", sizeof( g_rpcPendingSnap.modName ) );
	g_rpcPendingSnap.difficulty = 2;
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

static void CL_SofiaDiscordRefreshModCache( const char *fsGame ) {
	if ( !fsGame ) {
		fsGame = "";
	}
	if ( strcmp( fsGame, g_rpcLastFsGame ) == 0 ) {
		return;
	}
	rpc_strlcpy( g_rpcLastFsGame, fsGame, sizeof( g_rpcLastFsGame ) );

	if ( !fsGame[0] || Q_stricmp( fsGame, "main" ) == 0 ) {
		g_rpcCachedIsMod = 0;
		rpc_strlcpy( g_rpcCachedModName, "RealRTCW \xE2\x80\x94 Sofia Edition", sizeof( g_rpcCachedModName ) );
		return;
	}

	g_rpcCachedIsMod = 1;
	g_rpcCachedModName[0] = '\0';

	{
		void *descBuf = NULL;
		int len = FS_ReadFile( "description.txt", &descBuf );
		if ( len > 0 && descBuf ) {
			SofiaDiscord_CleanModDescription( (const char *)descBuf, g_rpcCachedModName, sizeof( g_rpcCachedModName ) );
		}
		if ( descBuf ) {
			FS_FreeFile( descBuf );
		}
	}

	if ( !g_rpcCachedModName[0] ) {
		SofiaDiscord_FormatTitleCase( fsGame, g_rpcCachedModName, sizeof( g_rpcCachedModName ), 0 );
	}
}

void CL_SofiaDiscordTick( void ) {
	const char *val;
	const char *fsGame;
	int skill;
	int realism;
	int enabled;
	int changed = 0;
	sofiaRpcSnapshot_t snap;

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

	fsGame = Cvar_VariableString( "fs_game" );
	CL_SofiaDiscordRefreshModCache( fsGame );

	skill = Cvar_VariableIntegerValue( "g_gameskill" );
	realism = Cvar_VariableIntegerValue( "g_realism" );
	if ( realism > 0 && skill < 4 ) {
		skill = 4;
	}

	if ( !enabled || clc.state != CA_ACTIVE ) {
		val = "MENU";
	} else {
		val = Cvar_VariableString( "cl_sofiaRpcState" );
		if ( !val || !val[0] ) {
			val = "MENU";
		}
	}

	memset( &snap, 0, sizeof( snap ) );
	rpc_strlcpy( snap.rawState, val, sizeof( snap.rawState ) );
	snap.isMod = g_rpcCachedIsMod;
	rpc_strlcpy( snap.modName, g_rpcCachedModName, sizeof( snap.modName ) );
	snap.difficulty = skill;
	snap.hasDifficulty = ( skill >= 0 && skill <= 5 ) ? 1 : 0;

	if ( g_rpcMainLastEnabled == enabled && memcmp( &g_rpcMainLastSnap, &snap, sizeof( snap ) ) == 0 ) {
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
	if ( memcmp( &g_rpcPendingSnap, &snap, sizeof( snap ) ) != 0 ) {
		g_rpcPendingSnap = snap;
		changed = 1;
	}
	if ( changed ) {
		g_rpcDirty = 1;
		pthread_cond_signal( &g_rpcCond );
	}
	pthread_mutex_unlock( &g_rpcMutex );

	g_rpcMainLastEnabled = enabled;
	g_rpcMainLastSnap = snap;
}

#else
void CL_SofiaDiscordInit( void ) {}
void CL_SofiaDiscordShutdown( void ) {}
void CL_SofiaDiscordTick( void ) {}
#endif
