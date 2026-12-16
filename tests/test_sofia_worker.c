#include <assert.h>
#include <math.h>
#include <pthread.h>
#include <sched.h>
#include <stdio.h>
#include <string.h>

#include "../code/sofia/client/snd_sofia_worker_math.h"

static void test_ray_aabb( void ) {
	float mins[3] = { -10.0f, -10.0f, -10.0f };
	float maxs[3] = { 10.0f, 10.0f, 10.0f };
	float frac = 0.0f;

	/* Direct hit */
	{
		float s[3] = { -50.0f, 0.0f, 0.0f };
		float e[3] = { 50.0f, 0.0f, 0.0f };
		assert( SofiaWorker_RayIntersectsAABB( s, e, mins, maxs, &frac ) == 1 );
		assert( fabsf( frac - 0.4f ) < 1e-5f );
	}

	/* Miss */
	{
		float s[3] = { -50.0f, 25.0f, 0.0f };
		float e[3] = { 50.0f, 25.0f, 0.0f };
		assert( SofiaWorker_RayIntersectsAABB( s, e, mins, maxs, &frac ) == 0 );
	}

	/* Ray starts inside box */
	{
		float s[3] = { 0.0f, 0.0f, 0.0f };
		float e[3] = { 50.0f, 0.0f, 0.0f };
		assert( SofiaWorker_RayIntersectsAABB( s, e, mins, maxs, &frac ) == 1 );
		assert( fabsf( frac - 0.0f ) < 1e-5f );
	}

	/* Box behind ray */
	{
		float s[3] = { 20.0f, 0.0f, 0.0f };
		float e[3] = { 50.0f, 0.0f, 0.0f };
		assert( SofiaWorker_RayIntersectsAABB( s, e, mins, maxs, &frac ) == 0 );
	}
}

static void test_map_gen_currency( void ) {
	assert( SofiaWorker_IsResultCurrent( 0u, 0u ) == 0 );
	assert( SofiaWorker_IsResultCurrent( 1u, 2u ) == 0 );
	assert( SofiaWorker_IsResultCurrent( 3u, 3u ) == 1 );
}

/* Minimal standalone double-buffered worker harness for TSan verification */
static pthread_mutex_t g_testMutex = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t g_testCond = PTHREAD_COND_INITIALIZER;
static int g_testRunning = 0;
static int g_testHasJob = 0;
static int g_testHasRes = 0;
static uint32_t g_testMapGen = 1u;
static sofiaAcousticJobPacket_t g_testJob;
static sofiaAcousticResultPacket_t g_testRes;

static void *test_worker_fn( void *arg ) {
	(void)arg;
	for ( ;; ) {
		sofiaAcousticJobPacket_t job;
		sofiaAcousticResultPacket_t res;

		pthread_mutex_lock( &g_testMutex );
		while ( g_testRunning && !g_testHasJob ) {
			pthread_cond_wait( &g_testCond, &g_testMutex );
		}
		if ( !g_testRunning ) {
			pthread_mutex_unlock( &g_testMutex );
			break;
		}
		job = g_testJob;
		g_testHasJob = 0;
		pthread_mutex_unlock( &g_testMutex );

		memset( &res, 0, sizeof( res ) );
		res.mapGen = job.mapGen;
		res.numOccResults = job.numOccJobs;

		pthread_mutex_lock( &g_testMutex );
		if ( SofiaWorker_IsResultCurrent( res.mapGen, g_testMapGen ) ) {
			g_testRes = res;
			g_testHasRes = 1;
		}
		pthread_mutex_unlock( &g_testMutex );
	}
	return NULL;
}

static void test_worker_lifecycle_and_tsan( void ) {
	pthread_t tid;
	sofiaAcousticJobPacket_t job;
	sofiaAcousticResultPacket_t res;
	int tries = 0;
	int got = 0;

	g_testRunning = 1;
	assert( pthread_create( &tid, NULL, test_worker_fn, NULL ) == 0 );

	memset( &job, 0, sizeof( job ) );
	job.mapGen = 1u;
	job.numOccJobs = 2;

	if ( pthread_mutex_trylock( &g_testMutex ) == 0 ) {
		g_testJob = job;
		g_testHasJob = 1;
		pthread_cond_signal( &g_testCond );
		pthread_mutex_unlock( &g_testMutex );
	}

	while ( tries++ < 100000 && !got ) {
		if ( pthread_mutex_trylock( &g_testMutex ) == 0 ) {
			if ( g_testHasRes && SofiaWorker_IsResultCurrent( g_testRes.mapGen, g_testMapGen ) ) {
				res = g_testRes;
				g_testHasRes = 0;
				got = 1;
			}
			pthread_mutex_unlock( &g_testMutex );
		}
		if ( !got ) {
			sched_yield();
		}
	}
	assert( got == 1 );
	assert( res.numOccResults == 2 );

	pthread_mutex_lock( &g_testMutex );
	g_testRunning = 0;
	pthread_cond_signal( &g_testCond );
	pthread_mutex_unlock( &g_testMutex );
	pthread_join( tid, NULL );
}

int main( void ) {
	test_ray_aabb();
	test_map_gen_currency();
	test_worker_lifecycle_and_tsan();
	printf( "ALL ACOUSTICS WORKER TESTS PASSED\n" );
	return 0;
}
