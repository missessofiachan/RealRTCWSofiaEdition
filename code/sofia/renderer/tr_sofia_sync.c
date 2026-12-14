#include "tr_sofia_sync.h"

#include <SDL3/SDL.h>
#include <stddef.h>
#include <time.h>

#ifndef GL_SYNC_GPU_COMMANDS_COMPLETE
#define GL_SYNC_GPU_COMMANDS_COMPLETE 0x9117
#endif
#ifndef GL_SYNC_FLUSH_COMMANDS_BIT
#define GL_SYNC_FLUSH_COMMANDS_BIT    0x00000001
#endif
#ifndef GL_ALREADY_SIGNALED
#define GL_ALREADY_SIGNALED           0x911A
#endif
#ifndef GL_TIMEOUT_EXPIRED
#define GL_TIMEOUT_EXPIRED            0x911B
#endif
#ifndef GL_CONDITION_SATISFIED
#define GL_CONDITION_SATISFIED        0x911C
#endif

typedef struct __GLsync *sofiaGLsync_t;
typedef sofiaGLsync_t ( *pfnGlFenceSync_t )( unsigned int condition, unsigned int flags );
typedef unsigned int  ( *pfnGlClientWaitSync_t )( sofiaGLsync_t sync, unsigned int flags, uint64_t timeout );
typedef void          ( *pfnGlDeleteSync_t )( sofiaGLsync_t sync );

#define SOFIA_SYNC_RING_SIZE  4
#define SOFIA_SYNC_TIMEOUT_NS 100000000ULL /* 100 ms deadlock safety ceiling */

static pfnGlFenceSync_t      s_glFenceSync = NULL;
static pfnGlClientWaitSync_t s_glClientWaitSync = NULL;
static pfnGlDeleteSync_t     s_glDeleteSync = NULL;

static sofiaGLsync_t s_fences[SOFIA_SYNC_RING_SIZE];
static int           s_head = 0; /* oldest pending fence */
static int           s_tail = 0; /* next insert slot */
static int           s_count = 0;
static int64_t       s_prevCompleteNs = 0;
static int64_t       s_lastGpuFrameNs = 0;
static double        s_refreshHz = 0.0;

static int64_t R_SofiaSync_NowNs( void ) {
	struct timespec ts;
	clock_gettime( CLOCK_MONOTONIC, &ts );
	return (int64_t)ts.tv_sec * 1000000000LL + (int64_t)ts.tv_nsec;
}

void R_SofiaSync_Init( void ) {
	int i;
	for ( i = 0; i < SOFIA_SYNC_RING_SIZE; ++i ) {
		s_fences[i] = NULL;
	}
	s_head = s_tail = s_count = 0;
	s_prevCompleteNs = 0;
	s_lastGpuFrameNs = 0;

	s_glFenceSync      = (pfnGlFenceSync_t)SDL_GL_GetProcAddress( "glFenceSync" );
	s_glClientWaitSync = (pfnGlClientWaitSync_t)SDL_GL_GetProcAddress( "glClientWaitSync" );
	s_glDeleteSync     = (pfnGlDeleteSync_t)SDL_GL_GetProcAddress( "glDeleteSync" );
}

void R_SofiaSync_Shutdown( void ) {
	int i;
	if ( s_glDeleteSync ) {
		for ( i = 0; i < SOFIA_SYNC_RING_SIZE; ++i ) {
			if ( s_fences[i] ) {
				s_glDeleteSync( s_fences[i] );
				s_fences[i] = NULL;
			}
		}
	}
	s_head = s_tail = s_count = 0;
	s_prevCompleteNs = 0;
	s_lastGpuFrameNs = 0;
}

void R_SofiaSync_InsertPostSwapFence( void ) {
	if ( !s_glFenceSync || !s_glDeleteSync ) {
		return;
	}

	/* Evict oldest if ring is full */
	if ( s_count == SOFIA_SYNC_RING_SIZE ) {
		if ( s_fences[s_head] ) {
			s_glDeleteSync( s_fences[s_head] );
			s_fences[s_head] = NULL;
		}
		s_head = ( s_head + 1 ) % SOFIA_SYNC_RING_SIZE;
		s_count--;
	}

	s_fences[s_tail] = s_glFenceSync( GL_SYNC_GPU_COMMANDS_COMPLETE, 0 );
	s_tail = ( s_tail + 1 ) % SOFIA_SYNC_RING_SIZE;
	s_count++;
}

int64_t R_SofiaSync_WaitQueue( int maxQueuedFrames ) {
	int64_t t0, t1;

	if ( !s_glClientWaitSync || !s_glDeleteSync || s_count <= 0 ) {
		return 0;
	}
	if ( maxQueuedFrames < 0 ) maxQueuedFrames = 0;
	if ( maxQueuedFrames >= SOFIA_SYNC_RING_SIZE ) maxQueuedFrames = SOFIA_SYNC_RING_SIZE - 1;

	t0 = R_SofiaSync_NowNs();

	while ( s_count > maxQueuedFrames ) {
		sofiaGLsync_t fence = s_fences[s_head];
		if ( fence ) {
			s_glClientWaitSync( fence, GL_SYNC_FLUSH_COMMANDS_BIT, SOFIA_SYNC_TIMEOUT_NS );
			s_glDeleteSync( fence );
			s_fences[s_head] = NULL;
		}
		s_head = ( s_head + 1 ) % SOFIA_SYNC_RING_SIZE;
		s_count--;

		t1 = R_SofiaSync_NowNs();
		if ( s_prevCompleteNs > 0 && t1 > s_prevCompleteNs ) {
			s_lastGpuFrameNs = t1 - s_prevCompleteNs;
		}
		s_prevCompleteNs = t1;
	}

	return R_SofiaSync_NowNs() - t0;
}

int64_t R_SofiaSync_GetLastGpuFrameNs( void ) {
	return s_lastGpuFrameNs;
}

void R_SofiaSync_SetRefreshHz( double hz ) {
	if ( hz > 0.0 ) {
		s_refreshHz = hz;
	}
}

double R_SofiaSync_GetRefreshHz( void ) {
	return s_refreshHz;
}
