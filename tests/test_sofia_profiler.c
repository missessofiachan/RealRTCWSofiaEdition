#include "com_sofia_profiler_math.h"

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

static void test_reset_and_empty_stats( void ) {
	sofiaProfState_t st;
	sofiaProfZoneStats_t stats;
	sofiaProfSystemStats_t sysStats;

	SofiaProf_Reset( &st );
	assert( st.historyCount == 0 );
	assert( st.stallCount == 0 );
	assert( st.totalStalls == 0 );
	assert( st.fileEventCount == 0 );

	SofiaProf_ComputeZoneStats( &st, SOFIA_PROF_FRAME, &stats );
	assert( stats.avgMs == 0.0 );
	assert( stats.p95Ms == 0.0 );
	assert( stats.p99Ms == 0.0 );
	assert( stats.maxMs == 0.0 );
	assert( stats.avgCalls == 0.0 );

	SofiaProf_ComputeSystemStats( &st, &sysStats );
	assert( sysStats.gpuAvgMs == 0.0 );
	assert( sysStats.ioAvgKb == 0.0 );
	assert( sysStats.majFltTotal == 0 );
}

static void test_rolling_stats_and_percentiles( void ) {
	sofiaProfState_t st;
	sofiaProfZoneStats_t frameStats;
	sofiaProfZoneStats_t gameStats;
	int i;

	SofiaProf_Reset( &st );

	for ( i = 1; i <= 100; i++ ) {
		SofiaProf_AddZoneSample( &st, SOFIA_PROF_SV_GAME, (uint32_t)( i * 100 ) );
		SofiaProf_AddZoneSample( &st, SOFIA_PROF_SV_GAME, 50 );
		assert( SofiaProf_CommitFrame( &st, i, i * 10, (uint32_t)( i * 1000 ), (uint32_t)( i * 1000 ), 0, "escape1" ) == 0 );
	}

	assert( st.historyCount == 100 );

	SofiaProf_ComputeZoneStats( &st, SOFIA_PROF_FRAME, &frameStats );
	assert( fabs( frameStats.avgMs - 50.5 ) < 0.01 );
	assert( fabs( frameStats.p95Ms - 95.0 ) < 0.01 );
	assert( fabs( frameStats.p99Ms - 99.0 ) < 0.01 );
	assert( fabs( frameStats.maxMs - 100.0 ) < 0.01 );
	assert( fabs( frameStats.avgCalls - 1.0 ) < 0.001 );

	SofiaProf_ComputeZoneStats( &st, SOFIA_PROF_SV_GAME, &gameStats );
	assert( fabs( gameStats.avgCalls - 2.0 ) < 0.001 );
	assert( fabs( gameStats.maxMs - 10.05 ) < 0.01 );
}

static void test_stall_detection_and_ring_wraparound( void ) {
	sofiaProfState_t st;
	int i;

	SofiaProf_Reset( &st );

	/* Below threshold: should not record stall */
	SofiaProf_AddZoneSample( &st, SOFIA_PROF_RENDER_ENDFRAME, 8000 );
	assert( SofiaProf_CommitFrame( &st, 1, 100, 10000, 10000, 16600, "escape1" ) == 0 );
	assert( st.stallCount == 0 );
	assert( st.totalStalls == 0 );

	/* Above threshold: should record stall with topZone = SOFIA_PROF_RENDER_ENDFRAME */
	SofiaProf_AddZoneSample( &st, SOFIA_PROF_SV_GAME, 2000 );
	SofiaProf_AddZoneSample( &st, SOFIA_PROF_RENDER_ENDFRAME, 25000 );
	assert( SofiaProf_CommitFrame( &st, 2, 200, 28000, 28000, 16600, "escape2" ) == 1 );
	assert( st.stallCount == 1 );
	assert( st.totalStalls == 1 );
	assert( st.stallRing[0].frameNumber == 2 );
	assert( st.stallRing[0].topZone == SOFIA_PROF_RENDER_ENDFRAME );
	assert( strcmp( st.stallRing[0].mapName, "escape2" ) == 0 );
	assert( strcmp( SofiaProf_ClassifyStall( &st.stallRing[0] ), "CPU_RENDER" ) == 0 );

	/* Overflow ring buffer (> SOFIA_PROF_MAX_STALLS) and verify most recent retained */
	for ( i = 0; i < SOFIA_PROF_MAX_STALLS + 4; i++ ) {
		SofiaProf_AddZoneSample( &st, SOFIA_PROF_AUDIO, 20000 );
		assert( SofiaProf_CommitFrame( &st, 100 + i, 1000 + i, 21000, 21000, 16600, "crypt1" ) == 1 );
	}

	assert( st.stallCount == SOFIA_PROF_MAX_STALLS );
	assert( st.totalStalls == (uint64_t)( 1 + SOFIA_PROF_MAX_STALLS + 4 ) );
	{
		int latestIdx = ( st.stallHead - 1 + SOFIA_PROF_MAX_STALLS ) % SOFIA_PROF_MAX_STALLS;
		assert( st.stallRing[latestIdx].frameNumber == 100 + SOFIA_PROF_MAX_STALLS + 3 );
		assert( st.stallRing[latestIdx].topZone == SOFIA_PROF_AUDIO );
		assert( strcmp( SofiaProf_ClassifyStall( &st.stallRing[latestIdx] ), "CPU_AUDIO" ) == 0 );
	}
}

static void test_gpu_memory_storage_and_classification( void ) {
	sofiaProfState_t st;
	sofiaProfSystemStats_t sysStats;

	SofiaProf_Reset( &st );

	/* Frame 1: Storage I/O stall */
	SofiaProf_RecordStorageIo( &st, 10, 1000, 12000, 131072, 1, "maps/escape1.bsp" );
	assert( SofiaProf_CommitFrame( &st, 10, 1000, 20000, 20000, 16600, "escape1" ) == 1 );
	assert( strcmp( SofiaProf_ClassifyStall( &st.stallRing[0] ), "STORAGE_IO" ) == 0 );
	assert( strcmp( st.stallRing[0].sample.slowestFile, "maps/escape1.bsp" ) == 0 );
	assert( st.fileEventCount == 1 );
	assert( st.fileEvents[0].fromPk3 == 1 );

	/* Frame 2: Major page fault stall */
	SofiaProf_RecordMemory( &st, 5, 2, 512 * 1024, 64 * 1024 );
	assert( SofiaProf_CommitFrame( &st, 11, 1020, 20000, 20000, 16600, "escape1" ) == 1 );
	assert( strcmp( SofiaProf_ClassifyStall( &st.stallRing[1] ), "MEMORY_FAULT" ) == 0 );

	/* Frame 3: GPU-bound stall */
	SofiaProf_RecordGpuUs( &st, 18000 );
	SofiaProf_RecordMemory( &st, 3, 0, 520 * 1024, 60 * 1024 );
	assert( SofiaProf_CommitFrame( &st, 12, 1040, 20000, 20000, 16600, "escape1" ) == 1 );
	assert( strcmp( SofiaProf_ClassifyStall( &st.stallRing[2] ), "GPU_BOUND" ) == 0 );

	/* Frame 4: CPU game stall */
	SofiaProf_AddZoneSample( &st, SOFIA_PROF_SV_GAME, 17000 );
	assert( SofiaProf_CommitFrame( &st, 13, 1060, 20000, 25000, 16600, "escape1" ) == 1 );
	assert( strcmp( SofiaProf_ClassifyStall( &st.stallRing[3] ), "CPU_GAME" ) == 0 );

	SofiaProf_ComputeSystemStats( &st, &sysStats );
	assert( fabs( sysStats.wallAvgMs - 21.25 ) < 0.01 );
	assert( fabs( sysStats.wallMaxMs - 25.0 ) < 0.01 );
	assert( fabs( sysStats.avgFps - ( 1000.0 / 21.25 ) ) < 0.1 );
	assert( fabs( sysStats.low01Fps - 40.0 ) < 0.1 );
	assert( fabs( sysStats.gpuMaxMs - 18.0 ) < 0.01 );
	assert( fabs( sysStats.ioMaxKb - 128.0 ) < 0.01 );
	assert( sysStats.majFltTotal == 2 );
	assert( fabs( sysStats.minFltAvg - 2.0 ) < 0.01 );
}

int main( void ) {
	test_reset_and_empty_stats();
	test_rolling_stats_and_percentiles();
	test_stall_detection_and_ring_wraparound();
	test_gpu_memory_storage_and_classification();
	printf( "test_sofia_profiler: ALL PASSED\n" );
	return 0;
}
