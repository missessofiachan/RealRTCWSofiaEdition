#ifndef CL_SOFIA_LATENCY_MATH_H
#define CL_SOFIA_LATENCY_MATH_H

#include <math.h>
#include <stdint.h>

#define SOFIA_LAT_NS_PER_US       1000LL
#define SOFIA_LAT_NS_PER_MS       1000000LL
#define SOFIA_LAT_NS_PER_SEC      1000000000LL
#define SOFIA_LAT_MAX_SLEEP_NS    ( 50LL * SOFIA_LAT_NS_PER_MS )
#define SOFIA_LAT_SPIN_TAIL_NS    ( 1200LL * SOFIA_LAT_NS_PER_US ) /* 1.2 ms spin tail */

typedef struct {
	int64_t cpuWorkEstNs;     /* Smoothed InputPoll -> PostSwap CPU work */
	int64_t gpuFrameEstNs;    /* Smoothed GPU frame interval from fence completion */
	int64_t lastSleepNs;
	int64_t lastFenceWaitNs;
	int64_t lastInputToSwapNs;
	int     initialized;
} sofiaLatencyTracker_t;

static inline int64_t SofiaLatency_ClampI64( int64_t v, int64_t lo, int64_t hi ) {
	if ( v < lo ) return lo;
	if ( v > hi ) return hi;
	return v;
}

static inline double SofiaLatency_ClampF64( double v, double lo, double hi ) {
	if ( !isfinite( v ) ) return lo;
	if ( v < lo ) return lo;
	if ( v > hi ) return hi;
	return v;
}

/* Asymmetric envelope tracker: fast rise on load spikes, slow decay when load drops */
static inline int64_t SofiaLatency_UpdateEstimateNs( int64_t prevEstNs, int64_t sampleNs,
                                                   int initialized ) {
	double alpha;
	double nextVal;

	if ( sampleNs < 0 ) {
		return prevEstNs > 0 ? prevEstNs : 0;
	}
	/* Ignore huge loading-screen or alt-tab stalls (> 100 ms) */
	if ( sampleNs > 100LL * SOFIA_LAT_NS_PER_MS ) {
		return prevEstNs > 0 ? prevEstNs : ( 16LL * SOFIA_LAT_NS_PER_MS );
	}
	if ( !initialized || prevEstNs <= 0 ) {
		return sampleNs;
	}

	alpha = ( sampleNs > prevEstNs ) ? 0.35 : 0.04;
	nextVal = (double)prevEstNs + alpha * ( (double)sampleNs - (double)prevEstNs );
	return (int64_t)( nextVal + 0.5 );
}

/* NVIDIA Reflex VRR auto-cap formula: R - (R^2 / 3600) */
static inline double SofiaLatency_CalcVrrCapHz( double refreshHz ) {
	double r, cap;

	if ( !isfinite( refreshHz ) || refreshHz < 30.0 ) {
		return 0.0;
	}
	r = SofiaLatency_ClampF64( refreshHz, 30.0, 1000.0 );
	cap = r - ( r * r ) / 3600.0;
	if ( cap < 29.0 ) {
		cap = 29.0;
	}
	return cap;
}

static inline int64_t SofiaLatency_HzToPeriodNs( double fps ) {
	if ( !isfinite( fps ) || fps <= 0.0 ) {
		return 0;
	}
	return (int64_t)( (double)SOFIA_LAT_NS_PER_SEC / fps );
}

/*
 * Computes Just-In-Time (JIT) pre-input sleep duration in nanoseconds.
 * Goal: wake up just in time to poll fresh input and finish CPU work + swap
 * right when the pacing target (or GPU completion window) arrives.
 */
static inline int64_t SofiaLatency_ComputeJitSleepNs(
	int64_t nowNs,
	int64_t prevSwapNs,
	int64_t targetPeriodNs,
	int64_t cpuEstNs,
	int64_t gpuEstNs,
	int64_t marginNs,
	int     mode )
{
	int64_t effectivePeriodNs;
	int64_t leadNs;
	int64_t idealWakeNs;
	int64_t sleepNs;

	if ( mode <= 0 || prevSwapNs <= 0 || nowNs < prevSwapNs ) {
		return 0;
	}

	effectivePeriodNs = targetPeriodNs > 0 ? targetPeriodNs : 0;
	if ( gpuEstNs > effectivePeriodNs ) {
		effectivePeriodNs = gpuEstNs;
	}
	if ( effectivePeriodNs <= 0 ) {
		return 0;
	}

	if ( cpuEstNs < 0 ) cpuEstNs = 0;
	marginNs = SofiaLatency_ClampI64( marginNs, 100LL * SOFIA_LAT_NS_PER_US,
	                                  4000LL * SOFIA_LAT_NS_PER_US );

	/* Mode 2 (Ultra): tighter margin by 35% for minimum possible latency */
	if ( mode >= 2 ) {
		marginNs = ( marginNs * 65 ) / 100;
	}

	leadNs = cpuEstNs + marginNs;
	if ( leadNs >= effectivePeriodNs ) {
		return 0;
	}

	idealWakeNs = prevSwapNs + ( effectivePeriodNs - leadNs );
	sleepNs = idealWakeNs - nowNs;

	return SofiaLatency_ClampI64( sleepNs, 0, SOFIA_LAT_MAX_SLEEP_NS );
}

static inline double SofiaLatency_TotalEngineMs( const sofiaLatencyTracker_t *t ) {
	int64_t totalNs;
	if ( !t ) return 0.0;
	totalNs = t->lastInputToSwapNs + t->gpuFrameEstNs;
	if ( totalNs < 0 ) totalNs = 0;
	return (double)totalNs / (double)SOFIA_LAT_NS_PER_MS;
}

#endif /* CL_SOFIA_LATENCY_MATH_H */
