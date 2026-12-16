#if defined( __linux__ ) && !defined( _GNU_SOURCE )
#define _GNU_SOURCE
#endif

#include "../../client/client.h"
#include "../../qcommon/cm_public.h"
#include "snd_sofia_worker.h"
#include "snd_sofia_occlusion_math.h"
#include "snd_sofia_reverb_math.h"

#if defined( USE_OPENAL ) && !defined( _WIN32 )

#ifdef __linux__
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include <sched.h>
#endif

#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#if defined( CLOCK_MONOTONIC ) && !defined( __APPLE__ )
#define SOFIA_WORKER_MONOTONIC 1
#else
#define SOFIA_WORKER_MONOTONIC 0
#endif

static pthread_t g_workerThread;
static pthread_mutex_t g_workerMutex = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t g_workerCond;
static pthread_cond_t g_pausedCond;
static int g_condsInit = 0;
static int g_threadStarted = 0;
static int g_running = 0;
static int g_paused = 0;
static int g_inFlight = 0;
static int g_hasPendingJob = 0;
static int g_hasCompletedResult = 0;
static uint32_t g_mapGen = 1u;

static sofiaAcousticJobPacket_t g_pendingJob;
static sofiaAcousticResultPacket_t g_completedResult;

static int *g_brushCheck = NULL;
static int g_brushCheckCount = 0;
static int g_checkVal = 1;

static const float g_occOffsets[4][3] = {
	{ 0.0f, 0.0f, 36.0f },
	{ 0.0f, 0.0f, -24.0f },
	{ 36.0f, 0.0f, 0.0f },
	{ -36.0f, 0.0f, 0.0f } };

static const float g_revDirs[14][3] = {
	{ 1.0f, 0.0f, 0.0f },
	{ -1.0f, 0.0f, 0.0f },
	{ 0.0f, 1.0f, 0.0f },
	{ 0.0f, -1.0f, 0.0f },
	{ 0.0f, 0.0f, 1.0f },
	{ 0.0f, 0.0f, -1.0f },
	{ 0.57735f, 0.57735f, 0.57735f },
	{ -0.57735f, 0.57735f, 0.57735f },
	{ 0.57735f, -0.57735f, 0.57735f },
	{ -0.57735f, -0.57735f, 0.57735f },
	{ 0.57735f, 0.57735f, -0.57735f },
	{ -0.57735f, 0.57735f, -0.57735f },
	{ 0.57735f, -0.57735f, -0.57735f },
	{ -0.57735f, -0.57735f, -0.57735f } };

static void SofiaWorker_SeparateAffinity( void ) {
#ifdef __linux__
	cpu_set_t curMask;
	cpu_set_t otherMask;
	long nCpus = sysconf( _SC_NPROCESSORS_ONLN );
	long i;
	int pinnedCount = 0;
	int otherCount = 0;

	if ( nCpus <= 1 ) {
		return;
	}
	if ( sched_getaffinity( 0, sizeof( curMask ), &curMask ) != 0 ) {
		return;
	}

	CPU_ZERO( &otherMask );
	for ( i = 0; i < nCpus && i < CPU_SETSIZE; i++ ) {
		if ( CPU_ISSET( (int)i, &curMask ) ) {
			pinnedCount++;
		} else {
			CPU_SET( (int)i, &otherMask );
			otherCount++;
		}
	}

	/* If main thread is pinned to a subset of cores, run worker on the remaining cores */
	if ( pinnedCount > 0 && otherCount > 0 ) {
		(void)pthread_setaffinity_np( pthread_self(), sizeof( otherMask ), &otherMask );
	}
#endif
}

static int SofiaWorker_TraceRay( const vec3_t start, const vec3_t end, const sofiaAcousticJobPacket_t *job, float *outFrac ) {
	trace_t tr;
	float bestFrac = 1.0f;
	int i;

	g_checkVal++;
	if ( g_checkVal <= 0 ) {
		if ( g_brushCheck && g_brushCheckCount > 0 ) {
			memset( g_brushCheck, 0, (size_t)g_brushCheckCount * sizeof( int ) );
		}
		g_checkVal = 1;
	}

	CM_RayTraceReadOnly( &tr, start, end, MASK_SOLID, g_brushCheck, g_brushCheckCount, NULL, 0, g_checkVal );
	bestFrac = tr.fraction;

	for ( i = 0; i < job->numDoors && i < SOFIA_WORKER_MAX_DOORS; i++ ) {
		float df = 1.0f;
		if ( SofiaWorker_RayIntersectsAABB( start, end, job->doors[i].mins, job->doors[i].maxs, &df ) ) {
			if ( df < bestFrac ) {
				bestFrac = df;
			}
		}
	}

	if ( outFrac ) {
		*outFrac = bestFrac;
	}
	return ( bestFrac < 1.0f ) ? 1 : 0;
}

static void SofiaWorker_ProcessJob( const sofiaAcousticJobPacket_t *job, sofiaAcousticResultPacket_t *res ) {
	int i;
	memset( res, 0, sizeof( *res ) );
	res->mapGen = job->mapGen;

	/* 1. 5-ray occlusion jobs */
	res->numOccResults = job->numOccJobs;
	if ( res->numOccResults > SOFIA_WORKER_MAX_OCC_JOBS ) {
		res->numOccResults = SOFIA_WORKER_MAX_OCC_JOBS;
	}
	for ( i = 0; i < res->numOccResults; i++ ) {
		const sofiaOccJob_t *oj = &job->occJobs[i];
		sofiaOccResult_t *orRes = &res->occResults[i];
		float frac = 1.0f;
		int blockedCount = 0;
		int r;

		orRes->slot = oj->slot;
		orRes->valid = 1;

		if ( SofiaWorker_TraceRay( job->listenerOrigin, oj->srcOrigin, job, &frac ) ) {
			orRes->centerBlocked = 1;
			blockedCount++;
		}

		for ( r = 0; r < 4; r++ ) {
			vec3_t probeEnd;
			probeEnd[0] = oj->srcOrigin[0] + g_occOffsets[r][0];
			probeEnd[1] = oj->srcOrigin[1] + g_occOffsets[r][1];
			probeEnd[2] = oj->srcOrigin[2] + g_occOffsets[r][2];

			if ( SofiaWorker_TraceRay( job->listenerOrigin, probeEnd, job, &frac ) ) {
				blockedCount++;
			} else if ( !orRes->probeClear ) {
				orRes->probeClear = 1;
				orRes->probePos[0] = probeEnd[0];
				orRes->probePos[1] = probeEnd[1];
				orRes->probePos[2] = probeEnd[2];
			}
		}

		SofiaOcc_CalcLowpassParams( (float)blockedCount / 5.0f, 1.0f, 0, NULL, &orRes->gainHF );
	}

	/* 2. 14-ray reverb dome probe */
	if ( job->revJob.valid ) {
		float distSum = 0.0f;
		int hitCount = 0;
		const float maxDist = 2048.0f;
		int r;
		sofiaRevParams_t rp;

		for ( r = 0; r < SOFIA_WORKER_REV_RAYS; r++ ) {
			vec3_t end;
			float frac = 1.0f;
			end[0] = job->revJob.listenerOrigin[0] + g_revDirs[r][0] * maxDist;
			end[1] = job->revJob.listenerOrigin[1] + g_revDirs[r][1] * maxDist;
			end[2] = job->revJob.listenerOrigin[2] + g_revDirs[r][2] * maxDist;
			SofiaWorker_TraceRay( job->revJob.listenerOrigin, end, job, &frac );
			distSum += frac * maxDist;
			if ( frac < 1.0f ) {
				hitCount++;
			}
		}

		res->revResult.valid = 1;
		res->revResult.meanFreePath = distSum / (float)SOFIA_WORKER_REV_RAYS;
		{
			sofiaRevEnv_t env;
			env.skyRatio = 1.0f - ( (float)hitCount / (float)SOFIA_WORKER_REV_RAYS );
			env.roomSize = SofiaRev_Clamp01( res->revResult.meanFreePath / 1024.0f );
			env.absorption = 0.22f;
			rp = SofiaRev_CalcParams( env, job->revJob.underwater, 1.0f );
		}
		res->revResult.roomSize = res->revResult.meanFreePath;
		res->revResult.wetGain = rp.gain;
		res->revResult.decayTime = rp.decayTime;
		res->revResult.hfDecayRatio = rp.decayHFRatio;
	}
}

static void *SofiaWorker_ThreadMain( void *arg ) {
	(void)arg;
	SofiaWorker_SeparateAffinity();

	for ( ;; ) {
		sofiaAcousticJobPacket_t job;
		sofiaAcousticResultPacket_t res;

		pthread_mutex_lock( &g_workerMutex );
		while ( g_running && ( g_paused || !g_hasPendingJob ) ) {
			pthread_cond_wait( &g_workerCond, &g_workerMutex );
		}
		if ( !g_running ) {
			pthread_mutex_unlock( &g_workerMutex );
			break;
		}
		job = g_pendingJob;
		g_hasPendingJob = 0;
		g_inFlight = 1;
		pthread_mutex_unlock( &g_workerMutex );

		SofiaWorker_ProcessJob( &job, &res );

		pthread_mutex_lock( &g_workerMutex );
		g_inFlight = 0;
		if ( res.mapGen == g_mapGen && !g_paused ) {
			g_completedResult = res;
			g_hasCompletedResult = 1;
		}
		if ( g_paused ) {
			pthread_cond_signal( &g_pausedCond );
		}
		pthread_mutex_unlock( &g_workerMutex );
	}

	return NULL;
}

void S_SofiaAcousticsWorker_Pause( void ) {
	if ( !g_threadStarted ) {
		return;
	}
	pthread_mutex_lock( &g_workerMutex );
	g_paused = 1;
	g_mapGen++;
	if ( g_mapGen == 0u ) {
		g_mapGen = 1u;
	}
	g_hasPendingJob = 0;
	g_hasCompletedResult = 0;
	while ( g_inFlight ) {
		pthread_cond_wait( &g_pausedCond, &g_workerMutex );
	}
	free( g_brushCheck );
	g_brushCheck = NULL;
	g_brushCheckCount = 0;
	pthread_mutex_unlock( &g_workerMutex );
}

void S_SofiaAcousticsWorker_Resume( void ) {
	int count;
	if ( !g_threadStarted ) {
		return;
	}
	count = CM_GetBrushCount();
	pthread_mutex_lock( &g_workerMutex );
	free( g_brushCheck );
	g_brushCheck = NULL;
	g_brushCheckCount = 0;
	if ( count > 0 ) {
		g_brushCheck = (int *)calloc( (size_t)count, sizeof( int ) );
		g_brushCheckCount = g_brushCheck ? count : 0;
		g_checkVal = 1;
	}
	g_paused = 0;
	pthread_cond_signal( &g_workerCond );
	pthread_mutex_unlock( &g_workerMutex );
}

void S_SofiaAcousticsWorker_Init( void ) {
	pthread_condattr_t attr;

	CM_RegisterMapLifecycleHooks( S_SofiaAcousticsWorker_Pause, S_SofiaAcousticsWorker_Resume );

	if ( g_threadStarted ) {
		return;
	}

	if ( !g_condsInit ) {
		pthread_condattr_init( &attr );
#if SOFIA_WORKER_MONOTONIC
		pthread_condattr_setclock( &attr, CLOCK_MONOTONIC );
#endif
		if ( pthread_cond_init( &g_workerCond, &attr ) != 0 ) {
			pthread_condattr_destroy( &attr );
			return;
		}
		if ( pthread_cond_init( &g_pausedCond, &attr ) != 0 ) {
			pthread_cond_destroy( &g_workerCond );
			pthread_condattr_destroy( &attr );
			return;
		}
		pthread_condattr_destroy( &attr );
		g_condsInit = 1;
	}

	pthread_mutex_lock( &g_workerMutex );
	g_running = 1;
	g_paused = 0;
	g_inFlight = 0;
	g_hasPendingJob = 0;
	g_hasCompletedResult = 0;
	pthread_mutex_unlock( &g_workerMutex );

	if ( pthread_create( &g_workerThread, NULL, SofiaWorker_ThreadMain, NULL ) == 0 ) {
		g_threadStarted = 1;
		if ( CM_GetBrushCount() > 0 ) {
			S_SofiaAcousticsWorker_Resume();
		}
	} else {
		pthread_mutex_lock( &g_workerMutex );
		g_running = 0;
		pthread_mutex_unlock( &g_workerMutex );
	}
}

void S_SofiaAcousticsWorker_Shutdown( void ) {
	CM_RegisterMapLifecycleHooks( NULL, NULL );

	if ( g_threadStarted ) {
		pthread_mutex_lock( &g_workerMutex );
		g_running = 0;
		g_paused = 0;
		pthread_cond_signal( &g_workerCond );
		pthread_mutex_unlock( &g_workerMutex );

		pthread_join( g_workerThread, NULL );
		g_threadStarted = 0;
	}

	free( g_brushCheck );
	g_brushCheck = NULL;
	g_brushCheckCount = 0;

	if ( g_condsInit ) {
		pthread_cond_destroy( &g_workerCond );
		pthread_cond_destroy( &g_pausedCond );
		g_condsInit = 0;
	}
}

uint32_t S_SofiaAcousticsWorker_GetMapGen( void ) {
	return g_mapGen;
}

qboolean S_SofiaAcousticsWorker_TrySubmit( const sofiaAcousticJobPacket_t *job ) {
	if ( !g_threadStarted || !job ) {
		return qfalse;
	}
	if ( pthread_mutex_trylock( &g_workerMutex ) != 0 ) {
		return qfalse;
	}
	if ( !g_paused && g_running ) {
		g_pendingJob = *job;
		g_pendingJob.mapGen = g_mapGen;
		g_hasPendingJob = 1;
		pthread_cond_signal( &g_workerCond );
	}
	pthread_mutex_unlock( &g_workerMutex );
	return qtrue;
}

qboolean S_SofiaAcousticsWorker_TryConsume( sofiaAcousticResultPacket_t *outResult ) {
	qboolean got = qfalse;
	if ( !g_threadStarted || !outResult ) {
		return qfalse;
	}
	if ( pthread_mutex_trylock( &g_workerMutex ) != 0 ) {
		return qfalse;
	}
	if ( g_hasCompletedResult && SofiaWorker_IsResultCurrent( g_completedResult.mapGen, g_mapGen ) ) {
		*outResult = g_completedResult;
		g_hasCompletedResult = 0;
		got = qtrue;
	}
	pthread_mutex_unlock( &g_workerMutex );
	return got;
}

#else

void S_SofiaAcousticsWorker_Init( void ) {}
void S_SofiaAcousticsWorker_Shutdown( void ) {}
void S_SofiaAcousticsWorker_Pause( void ) {}
void S_SofiaAcousticsWorker_Resume( void ) {}
uint32_t S_SofiaAcousticsWorker_GetMapGen( void ) { return 1u; }
qboolean S_SofiaAcousticsWorker_TrySubmit( const sofiaAcousticJobPacket_t *job ) {
	(void)job;
	return qfalse;
}
qboolean S_SofiaAcousticsWorker_TryConsume( sofiaAcousticResultPacket_t *outResult ) {
	(void)outResult;
	return qfalse;
}

#endif
