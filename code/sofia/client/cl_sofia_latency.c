#include "../../qcommon/q_shared.h"
#include "../../qcommon/qcommon.h"
#include "../../client/client.h"
#include "cl_sofia_latency.h"
#include "cl_sofia_latency_math.h"

#include <time.h>

static cvar_t *cl_sofiaLowLatency = NULL;
static cvar_t *cl_sofiaLatencyMarginUs = NULL;
static cvar_t *cl_sofiaVrrAutoCap = NULL;
static cvar_t *cl_sofiaSpZeroLag = NULL;
static cvar_t *cl_sofiaLateLatch = NULL;
static cvar_t *cl_sofiaLatencyDebug = NULL;

static sofiaLatencyTracker_t s_lat;
static double  s_displayHz = 0.0;
static int64_t s_inputPollNs = 0;
static int64_t s_prevSwapNs = 0;
static int64_t s_lastDebugPrintNs = 0;

static int64_t CL_SofiaLatency_NowNs( void ) {
	struct timespec ts;
	clock_gettime( CLOCK_MONOTONIC, &ts );
	return (int64_t)ts.tv_sec * SOFIA_LAT_NS_PER_SEC + (int64_t)ts.tv_nsec;
}

static void CL_SofiaLatency_HybridSleepNs( int64_t durationNs ) {
	int64_t targetNs;
	int64_t nowNs;
	int64_t coarseNs;

	if ( durationNs <= 0 ) {
		return;
	}

	nowNs = CL_SofiaLatency_NowNs();
	targetNs = nowNs + durationNs;

	coarseNs = durationNs - SOFIA_LAT_SPIN_TAIL_NS;
	if ( coarseNs > 0 ) {
		struct timespec req;
		req.tv_sec = (time_t)( coarseNs / SOFIA_LAT_NS_PER_SEC );
		req.tv_nsec = (long)( coarseNs % SOFIA_LAT_NS_PER_SEC );
		nanosleep( &req, NULL );
	}

	/* High-precision spin tail for sub-50us wake accuracy */
	while ( CL_SofiaLatency_NowNs() < targetNs ) {
#if defined( __x86_64__ ) || defined( __i386__ )
		__asm__ __volatile__( "pause" );
#endif
	}
}

void CL_SofiaLatency_Reset( void ) {
	Com_Memset( &s_lat, 0, sizeof( s_lat ) );
	s_inputPollNs = 0;
	s_prevSwapNs = 0;
}

void CL_SofiaLatency_Init( void ) {
	cl_sofiaLowLatency      = Cvar_Get( "cl_sofiaLowLatency",      "1",   CVAR_ARCHIVE );
	cl_sofiaLatencyMarginUs = Cvar_Get( "cl_sofiaLatencyMarginUs", "600", CVAR_ARCHIVE );
	cl_sofiaVrrAutoCap      = Cvar_Get( "cl_sofiaVrrAutoCap",      "0",   CVAR_ARCHIVE );
	cl_sofiaSpZeroLag       = Cvar_Get( "cl_sofiaSpZeroLag",       "1",   CVAR_ARCHIVE );
	cl_sofiaLateLatch       = Cvar_Get( "cl_sofiaLateLatch",       "0",   CVAR_ARCHIVE );
	cl_sofiaLatencyDebug    = Cvar_Get( "cl_sofiaLatencyDebug",    "0",   CVAR_ARCHIVE );
	CL_SofiaLatency_Reset();
}

int CL_SofiaLatency_Mode( void ) {
	if ( !cl_sofiaLowLatency ) return 0;
	if ( cl_sofiaLowLatency->integer < 0 ) return 0;
	if ( cl_sofiaLowLatency->integer > 2 ) return 2;
	return cl_sofiaLowLatency->integer;
}

qboolean CL_SofiaLatency_UseSpZeroLag( void ) {
	return ( cl_sofiaSpZeroLag && cl_sofiaSpZeroLag->integer ) ? qtrue : qfalse;
}

qboolean CL_SofiaLatency_UseLateLatch( void ) {
	return ( cl_sofiaLateLatch && cl_sofiaLateLatch->integer ) ? qtrue : qfalse;
}

void CL_SofiaLatency_SetDisplayRefreshHz( double refreshHz ) {
	s_displayHz = refreshHz;
}

void CL_SofiaLatency_WaitBeforeInput( int targetFps, sofiaFenceWaitFn_t waitFenceFn ) {
	int mode = CL_SofiaLatency_Mode();
	double effectiveFps = (double)targetFps;
	int64_t targetPeriodNs = 0;
	int64_t nowNs;
	int64_t marginNs;
	int64_t sleepNs;
	int maxQueued;

	if ( mode <= 0 ) {
		return;
	}

	/* 1. Bound GPU render queue BEFORE sleeping/polling input */
	if ( waitFenceFn ) {
		maxQueued = ( mode >= 2 ) ? 0 : 1;
		s_lat.lastFenceWaitNs = waitFenceFn( maxQueued );
	}

	/* 2. Apply Reflex VRR ceiling if enabled */
	if ( cl_sofiaVrrAutoCap && cl_sofiaVrrAutoCap->integer ) {
		if ( re.SofiaSyncGetRefreshHz ) {
			double hz = re.SofiaSyncGetRefreshHz();
			if ( hz >= 30.0 ) {
				s_displayHz = hz;
			}
		}
		if ( s_displayHz >= 30.0 ) {
			double vrrCap = SofiaLatency_CalcVrrCapHz( s_displayHz );
			if ( vrrCap > 0.0 && ( effectiveFps <= 0.0 || effectiveFps > vrrCap ) ) {
				effectiveFps = vrrCap;
			}
		}
	}

	targetPeriodNs = SofiaLatency_HzToPeriodNs( effectiveFps );
	marginNs = (int64_t)( cl_sofiaLatencyMarginUs ? cl_sofiaLatencyMarginUs->integer : 600 )
	           * SOFIA_LAT_NS_PER_US;

	/* 3. Just-In-Time sleep right before SDL input poll */
	nowNs = CL_SofiaLatency_NowNs();
	sleepNs = SofiaLatency_ComputeJitSleepNs(
		nowNs,
		s_prevSwapNs,
		targetPeriodNs,
		s_lat.cpuWorkEstNs,
		s_lat.gpuFrameEstNs,
		marginNs,
		mode
	);

	s_lat.lastSleepNs = sleepNs;
	CL_SofiaLatency_HybridSleepNs( sleepNs );
}

void CL_SofiaLatency_MarkInputPolled( void ) {
	s_inputPollNs = CL_SofiaLatency_NowNs();
}

void CL_SofiaLatency_MarkPostSwap( int64_t gpuFrameNs ) {
	int64_t nowNs = CL_SofiaLatency_NowNs();

	if ( s_inputPollNs > 0 && nowNs >= s_inputPollNs ) {
		int64_t cpuWorkNs = nowNs - s_inputPollNs;
		s_lat.lastInputToSwapNs = cpuWorkNs;
		s_lat.cpuWorkEstNs = SofiaLatency_UpdateEstimateNs(
			s_lat.cpuWorkEstNs, cpuWorkNs, s_lat.initialized );
	}

	if ( gpuFrameNs > 0 ) {
		s_lat.gpuFrameEstNs = SofiaLatency_UpdateEstimateNs(
			s_lat.gpuFrameEstNs, gpuFrameNs, s_lat.initialized );
	}

	s_lat.initialized = 1;
	s_prevSwapNs = nowNs;

	if ( cl_sofiaLatencyDebug && cl_sofiaLatencyDebug->integer &&
	     ( nowNs - s_lastDebugPrintNs ) >= SOFIA_LAT_NS_PER_SEC ) {
		s_lastDebugPrintNs = nowNs;
		Com_Printf( "^5[SofiaLatency]^7 mode=%d cpu=%.2fms gpu=%.2fms sleep=%.2fms fence=%.2fms estTotal=%.2fms\n",
		            CL_SofiaLatency_Mode(),
		            (double)s_lat.cpuWorkEstNs / 1e6,
		            (double)s_lat.gpuFrameEstNs / 1e6,
		            (double)s_lat.lastSleepNs / 1e6,
		            (double)s_lat.lastFenceWaitNs / 1e6,
		            SofiaLatency_TotalEngineMs( &s_lat ) );
	}
}

int64_t CL_SofiaLatency_WaitRendererFence( int maxQueuedFrames ) {
	if ( re.SofiaSyncWaitQueue ) {
		return re.SofiaSyncWaitQueue( maxQueuedFrames );
	}
	return 0;
}

int64_t CL_SofiaLatency_GetRendererGpuFrameNs( void ) {
	if ( re.SofiaSyncGetLastGpuFrameNs ) {
		return re.SofiaSyncGetLastGpuFrameNs();
	}
	return 0;
}

double CL_SofiaLatency_GetTotalEngineMs( void ) {
	return SofiaLatency_TotalEngineMs( &s_lat );
}
