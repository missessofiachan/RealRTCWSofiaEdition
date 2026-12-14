#include <assert.h>
#include <math.h>
#include <stdio.h>
#include "../code/sofia/client/cl_sofia_latency_math.h"

int main( void ) {
	/* 1. Asymmetric CPU/GPU estimator */
	{
		int64_t est = SofiaLatency_UpdateEstimateNs( 0, 2000000LL, 0 );
		assert( est == 2000000LL );

		/* Spike rises fast (alpha=0.35) */
		int64_t spiked = SofiaLatency_UpdateEstimateNs( est, 6000000LL, 1 );
		assert( spiked > 3000000LL );

		/* Recovery decays slowly (alpha=0.04) */
		int64_t decayed = SofiaLatency_UpdateEstimateNs( spiked, 2000000LL, 1 );
		assert( decayed < spiked && decayed > 3000000LL );

		/* Loading stall (>100ms) ignored */
		assert( SofiaLatency_UpdateEstimateNs( est, 250000000LL, 1 ) == est );
	}

	/* 2. Reflex VRR auto-cap */
	{
		double c60  = SofiaLatency_CalcVrrCapHz( 60.0 );
		double c144 = SofiaLatency_CalcVrrCapHz( 144.0 );
		double c240 = SofiaLatency_CalcVrrCapHz( 240.0 );
		assert( fabs( c60 - 59.0 ) < 0.01 );
		assert( fabs( c144 - 138.24 ) < 0.05 );
		assert( fabs( c240 - 224.0 ) < 0.05 );
		assert( SofiaLatency_CalcVrrCapHz( NAN ) == 0.0 );
	}

	/* 3. JIT pre-input sleep */
	{
		int64_t prevSwap = 1000000000LL;
		int64_t now      = 1000500000LL; /* 0.5ms after swap */
		int64_t period   = 6944444LL;    /* 144 Hz */
		int64_t cpu      = 1500000LL;    /* 1.5ms */
		int64_t gpu      = 2000000LL;    /* 2.0ms */
		int64_t margin   = 600000LL;     /* 0.6ms */

		int64_t s1 = SofiaLatency_ComputeJitSleepNs( now, prevSwap, period, cpu, gpu, margin, 1 );
		int64_t s2 = SofiaLatency_ComputeJitSleepNs( now, prevSwap, period, cpu, gpu, margin, 2 );
		assert( s1 > 3000000LL && s1 < 5000000LL );
		assert( s2 > s1 ); /* Mode 2 tightens margin -> sleeps slightly longer before input */

		/* Backward clock & mode 0 safety */
		assert( SofiaLatency_ComputeJitSleepNs( prevSwap - 100, prevSwap, period, cpu, gpu, margin, 1 ) == 0 );
		assert( SofiaLatency_ComputeJitSleepNs( now, prevSwap, period, cpu, gpu, margin, 0 ) == 0 );
	}

	printf( "ALL LATENCY TESTS PASSED\n" );
	return 0;
}
