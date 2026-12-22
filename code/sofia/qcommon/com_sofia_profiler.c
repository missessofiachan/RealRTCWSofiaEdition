#include "../../qcommon/q_shared.h"
#include "../../qcommon/qcommon.h"
#include "com_sofia_profiler.h"

#include <time.h>
#ifdef __linux__
#include <sys/resource.h>
#endif

static cvar_t *sofia_profiler = NULL;
static cvar_t *sofia_profiler_stall_ms = NULL;
static cvar_t *sofia_profiler_stall_log = NULL;
static cvar_t *sofia_profiler_log = NULL;

static sofiaProfState_t s_profState;
static int64_t s_frameStartNs = 0;
static int64_t s_prevEndFrameNs = 0;
static int64_t s_lastSummaryNs = 0;
static int64_t s_zoneStartNs[SOFIA_PROF_ZONE_COUNT];
static int s_lastFrameNumber = 0;
static long s_prevMinFlt = 0;
static long s_prevMajFlt = 0;
static uint32_t s_prevRssKb = 0;
static qboolean s_havePrevRusage = qfalse;
static fileHandle_t s_logFile = 0;
static char s_lastMapName[SOFIA_PROF_NAME_LEN];

qboolean Com_SofiaProfiler_IsEnabled( void ) {
	return ( sofia_profiler && sofia_profiler->integer ) ? qtrue : qfalse;
}

int64_t Com_SofiaProfiler_NowNs( void ) {
	struct timespec ts;
	clock_gettime( CLOCK_MONOTONIC, &ts );
	return (int64_t)ts.tv_sec * 1000000000LL + (int64_t)ts.tv_nsec;
}

static const char *Com_SofiaProfiler_CvarOr( const char *name, const char *fallback ) {
	const char *val = Cvar_VariableString( name );
	if ( !val || !val[0] ) {
		return fallback;
	}
	return val;
}

static void Com_SofiaProfiler_FormatZones( const sofiaProfStallRecord_t *rec, char *buf, size_t bufSize ) {
	int z;
	size_t pos = 0;

	if ( !buf || bufSize == 0 ) {
		return;
	}
	buf[0] = '\0';
	if ( !rec ) {
		return;
	}

	for ( z = 1; z < SOFIA_PROF_ZONE_COUNT; z++ ) {
		if ( rec->sample.zoneUs[z] >= 100 ) {
			int n = Com_sprintf( buf + pos, (int)( bufSize - pos ), "%s%s=%.2fms",
				pos > 0 ? " " : "",
				SofiaProf_ZoneName( z ),
				(double)rec->sample.zoneUs[z] / 1000.0 );
			if ( n <= 0 || pos + (size_t)n >= bufSize ) {
				break;
			}
			pos += (size_t)n;
		}
	}
}

static void Com_SofiaProfiler_LogWrite( const char *line ) {
	if ( !sofia_profiler_log || !sofia_profiler_log->integer || !line ) {
		return;
	}
	if ( !s_logFile ) {
		if ( !FS_Initialized() ) {
			return;
		}
		FS_FOpenFileByMode( "sofia_perf.log", &s_logFile, FS_APPEND );
		if ( !s_logFile ) {
			return;
		}
	}
	FS_Write( line, (int)strlen( line ), s_logFile );
}

static void Com_SofiaProfiler_CmdStats_f( void ) {
	sofiaProfZoneStats_t frameStats;
	sofiaProfSystemStats_t sysStats;
	int i;

	if ( s_profState.historyCount <= 0 ) {
		Com_Printf( "sofia_prof: no frames recorded yet (sofia_profiler=%d)\n",
			sofia_profiler ? sofia_profiler->integer : 0 );
		return;
	}

	Com_Printf( "sofia_prof: map=%s mod=%s renderer=%s maxfps=%s vsync=%s\n",
		Com_SofiaProfiler_CvarOr( "mapname", "<none>" ),
		Com_SofiaProfiler_CvarOr( "fs_game", "main" ),
		Com_SofiaProfiler_CvarOr( "cl_renderer", "opengl2" ),
		Com_SofiaProfiler_CvarOr( "com_maxfps", "0" ),
		Com_SofiaProfiler_CvarOr( "r_swapInterval", "0" ) );
	Com_Printf( "            scale=%s hdr=%s sunShadows=%s\n",
		Com_SofiaProfiler_CvarOr( "r_renderScale", "1" ),
		Com_SofiaProfiler_CvarOr( "r_hdr", "0" ),
		Com_SofiaProfiler_CvarOr( "r_sunShadows", "0" ) );

	SofiaProf_ComputeZoneStats( &s_profState, SOFIA_PROF_FRAME, &frameStats );
	Com_Printf( "sofia_prof: window=%d frames, stalls=%llu (threshold=%.1fms)\n",
		s_profState.historyCount,
		(unsigned long long)s_profState.totalStalls,
		sofia_profiler_stall_ms ? sofia_profiler_stall_ms->value : 16.6f );
	Com_Printf( "%-16s %8s %8s %8s %8s %7s %7s\n",
		"zone", "avg(ms)", "p95(ms)", "p99(ms)", "max(ms)", "calls", "%frame" );
	Com_Printf( "----------------------------------------------------------------------\n" );

	for ( i = 0; i < SOFIA_PROF_ZONE_COUNT; i++ ) {
		sofiaProfZoneStats_t st;
		double pct = 0.0;
		SofiaProf_ComputeZoneStats( &s_profState, i, &st );
		if ( frameStats.avgMs > 0.0 ) {
			pct = ( st.avgMs / frameStats.avgMs ) * 100.0;
		}
		Com_Printf( "%-16s %8.3f %8.3f %8.3f %8.3f %7.2f %6.1f%%\n",
			SofiaProf_ZoneName( i ),
			st.avgMs,
			st.p95Ms,
			st.p99Ms,
			st.maxMs,
			st.avgCalls,
			pct );
	}

	SofiaProf_ComputeSystemStats( &s_profState, &sysStats );
	Com_Printf( "----------------------------------------------------------------------\n" );
	Com_Printf( "fps:     avg=%.1f 1%%low=%.1f 0.1%%low=%.1f (wall avg=%.2fms p99=%.2fms max=%.2fms)\n",
		sysStats.avgFps, sysStats.low1Fps, sysStats.low01Fps,
		sysStats.wallAvgMs, sysStats.wallP99Ms, sysStats.wallMaxMs );
	Com_Printf( "gpu:     avg=%.3fms p95=%.3fms p99=%.3fms max=%.3fms\n",
		sysStats.gpuAvgMs, sysStats.gpuP95Ms, sysStats.gpuP99Ms, sysStats.gpuMaxMs );
	Com_Printf( "memory:  rss=%.1fMB hunkFree=%.1fMB minflt=%.2f/f majflt=%llu\n",
		sysStats.latestRssMb, sysStats.latestHunkFreeMb, sysStats.minFltAvg,
		(unsigned long long)sysStats.majFltTotal );
	Com_Printf( "storage: avg=%.2fKB/f max=%.2fKB/f calls=%.2f/f slowFiles=%llu\n",
		sysStats.ioAvgKb, sysStats.ioMaxKb, sysStats.ioAvgCalls,
		(unsigned long long)s_profState.totalFileEvents );
}

static void Com_SofiaProfiler_CmdStalls_f( void ) {
	int i, z;

	if ( s_profState.stallCount <= 0 ) {
		Com_Printf( "sofia_stalls: 0 stalls captured (threshold=%.1fms)\n",
			sofia_profiler_stall_ms ? sofia_profiler_stall_ms->value : 16.6f );
		return;
	}

	Com_Printf( "sofia_stalls: showing %d most recent stalls (total=%llu, threshold=%.1fms)\n",
		s_profState.stallCount,
		(unsigned long long)s_profState.totalStalls,
		sofia_profiler_stall_ms ? sofia_profiler_stall_ms->value : 16.6f );

	for ( i = 0; i < s_profState.stallCount; i++ ) {
		int idx = ( s_profState.stallHead - 1 - i + SOFIA_PROF_MAX_STALLS ) % SOFIA_PROF_MAX_STALLS;
		const sofiaProfStallRecord_t *rec = &s_profState.stallRing[idx];
		Com_Printf( "  #%d frame=%d cause=%s map=%s total=%.2fms gpu=%.2fms io=%.1fKB majflt=%u (",
			i + 1,
			rec->frameNumber,
			SofiaProf_ClassifyStall( rec ),
			rec->mapName[0] ? rec->mapName : "<none>",
			(double)rec->totalUs / 1000.0,
			(double)rec->sample.gpuUs / 1000.0,
			(double)rec->sample.storageReadBytes / 1024.0,
			rec->sample.pageFaultsMajor );

		{
			int first = 1;
			for ( z = 1; z < SOFIA_PROF_ZONE_COUNT; z++ ) {
				if ( rec->sample.zoneUs[z] >= 100 ) {
					Com_Printf( "%s%s=%.2fms",
						first ? "" : " ",
						SofiaProf_ZoneName( z ),
						(double)rec->sample.zoneUs[z] / 1000.0 );
					first = 0;
				}
			}
		}
		if ( rec->sample.slowestFile[0] ) {
			Com_Printf( " file=%s[%.2fms]",
				rec->sample.slowestFile,
				(double)rec->sample.slowestFileUs / 1000.0 );
		}
		Com_Printf( ")\n" );
	}
}

static void Com_SofiaProfiler_CmdFiles_f( void ) {
	int i;

	if ( s_profState.fileEventCount <= 0 ) {
		Com_Printf( "sofia_prof_files: no slow/large file loads recorded\n" );
		return;
	}

	Com_Printf( "sofia_prof_files: showing %d recent slow/large reads (total=%llu)\n",
		s_profState.fileEventCount,
		(unsigned long long)s_profState.totalFileEvents );

	for ( i = 0; i < s_profState.fileEventCount; i++ ) {
		int idx = ( s_profState.fileEventHead - 1 - i + SOFIA_PROF_MAX_FILE_EVENTS ) % SOFIA_PROF_MAX_FILE_EVENTS;
		const sofiaProfFileEvent_t *ev = &s_profState.fileEvents[idx];
		Com_Printf( "  #%d frame=%d t=%lldms %.2fms %.1fKB [%s] %s\n",
			i + 1,
			ev->frameNumber,
			(long long)ev->timestampMs,
			(double)ev->durationUs / 1000.0,
			(double)ev->bytes / 1024.0,
			ev->fromPk3 ? "pk3" : "disk",
			ev->filename[0] ? ev->filename : "<unknown>" );
	}
}

static void Com_SofiaProfiler_CmdDump_f( void ) {
	fileHandle_t f;
	int i, z;
	int startIdx;
	int eventsWritten = 0;
	int first = 1;

	if ( s_profState.historyCount <= 0 ) {
		Com_Printf( "sofia_prof_dump: no frames recorded yet\n" );
		return;
	}

	f = FS_FOpenFileWrite( "sofia_trace.json" );
	if ( !f ) {
		Com_Printf( "sofia_prof_dump: failed to open sofia_trace.json for writing\n" );
		return;
	}

	FS_Printf( f, "{\"traceEvents\":[\n" );

	startIdx = ( s_profState.historyHead - s_profState.historyCount + SOFIA_PROF_HISTORY_FRAMES ) % SOFIA_PROF_HISTORY_FRAMES;
	for ( i = 0; i < s_profState.historyCount; i++ ) {
		int idx = ( startIdx + i ) % SOFIA_PROF_HISTORY_FRAMES;
		const sofiaProfFrameSample_t *s = &s_profState.history[idx];
		int64_t tsUs = s->timestampMs * 1000LL;

		FS_Printf( f, "%s{\"name\":\"frame\",\"cat\":\"cpu\",\"ph\":\"X\",\"ts\":%lld,\"dur\":%u,\"pid\":1,\"tid\":1}",
			first ? "" : ",\n", (long long)tsUs, s->zoneUs[SOFIA_PROF_FRAME] );
		first = 0;
		eventsWritten++;

		if ( s->gpuUs > 0 ) {
			FS_Printf( f, ",\n{\"name\":\"gpu_frame\",\"cat\":\"gpu\",\"ph\":\"X\",\"ts\":%lld,\"dur\":%u,\"pid\":1,\"tid\":2}",
				(long long)tsUs, s->gpuUs );
			eventsWritten++;
		}

		for ( z = 1; z < SOFIA_PROF_ZONE_COUNT; z++ ) {
			if ( s->zoneUs[z] > 0 ) {
				FS_Printf( f, ",\n{\"name\":\"%s\",\"cat\":\"cpu\",\"ph\":\"X\",\"ts\":%lld,\"dur\":%u,\"pid\":1,\"tid\":1}",
					SofiaProf_ZoneName( z ), (long long)tsUs, s->zoneUs[z] );
				eventsWritten++;
			}
		}
	}

	for ( i = 0; i < s_profState.stallCount; i++ ) {
		int idx = ( s_profState.stallHead - 1 - i + SOFIA_PROF_MAX_STALLS ) % SOFIA_PROF_MAX_STALLS;
		const sofiaProfStallRecord_t *rec = &s_profState.stallRing[idx];
		FS_Printf( f, "%s{\"name\":\"STALL:%s\",\"cat\":\"stall\",\"ph\":\"i\",\"s\":\"g\",\"ts\":%lld,\"pid\":1,\"tid\":1}",
			first ? "" : ",\n", SofiaProf_ClassifyStall( rec ), (long long)( rec->timestampMs * 1000LL ) );
		first = 0;
		eventsWritten++;
	}

	FS_Printf( f, "\n]}\n" );
	FS_FCloseFile( f );
	Com_Printf( "sofia_prof_dump: wrote %d events to sofia_trace.json\n", eventsWritten );
}

static void Com_SofiaProfiler_CmdReset_f( void ) {
	SofiaProf_Reset( &s_profState );
	Com_Memset( s_zoneStartNs, 0, sizeof( s_zoneStartNs ) );
	s_frameStartNs = 0;
	s_prevEndFrameNs = 0;
	s_lastSummaryNs = 0;
	s_havePrevRusage = qfalse;
	Com_Printf( "sofia_prof: reset\n" );
}

void Com_SofiaProfiler_Init( void ) {
	sofia_profiler = Cvar_Get( "sofia_profiler", "1", CVAR_ARCHIVE );
	sofia_profiler_stall_ms = Cvar_Get( "sofia_profiler_stall_ms", "16.6", CVAR_ARCHIVE );
	sofia_profiler_stall_log = Cvar_Get( "sofia_profiler_stall_log", "0", CVAR_ARCHIVE );
	sofia_profiler_log = Cvar_Get( "sofia_profiler_log", "1", CVAR_ARCHIVE );

	SofiaProf_Reset( &s_profState );
	Com_Memset( s_zoneStartNs, 0, sizeof( s_zoneStartNs ) );
	s_frameStartNs = 0;
	s_prevEndFrameNs = 0;
	s_lastSummaryNs = 0;
	s_havePrevRusage = qfalse;
	s_lastMapName[0] = '\0';

	Cmd_AddCommand( "sofia_prof", Com_SofiaProfiler_CmdStats_f );
	Cmd_AddCommand( "sofia_stalls", Com_SofiaProfiler_CmdStalls_f );
	Cmd_AddCommand( "sofia_prof_files", Com_SofiaProfiler_CmdFiles_f );
	Cmd_AddCommand( "sofia_prof_dump", Com_SofiaProfiler_CmdDump_f );
	Cmd_AddCommand( "sofia_prof_reset", Com_SofiaProfiler_CmdReset_f );
}

void Com_SofiaProfiler_Shutdown( void ) {
	if ( s_logFile ) {
		FS_FCloseFile( s_logFile );
		s_logFile = 0;
	}
}

void Com_SofiaProfiler_BeginFrame( void ) {
	if ( !Com_SofiaProfiler_IsEnabled() ) {
		return;
	}
	Com_Memset( &s_profState.currentFrame, 0, sizeof( s_profState.currentFrame ) );
	s_frameStartNs = Com_SofiaProfiler_NowNs();
}

void Com_SofiaProfiler_EndFrame( int frameNumber ) {
	int64_t nowNs;
	uint32_t totalUs;
	uint32_t wallUs;
	uint32_t thresholdUs = 0;
	uint32_t minFltDelta = 0;
	uint32_t majFltDelta = 0;
	uint32_t rssKb = 0;
	int32_t hunkRemainingKb = 0;
	const char *mapName;
	int captured;

	if ( !Com_SofiaProfiler_IsEnabled() || s_frameStartNs <= 0 ) {
		return;
	}

	s_lastFrameNumber = frameNumber;
	nowNs = Com_SofiaProfiler_NowNs();
	totalUs = (uint32_t)( ( nowNs - s_frameStartNs ) / 1000LL );
	wallUs = ( s_prevEndFrameNs > 0 && nowNs > s_prevEndFrameNs )
		? (uint32_t)( ( nowNs - s_prevEndFrameNs ) / 1000LL )
		: totalUs;
	s_prevEndFrameNs = nowNs;

	if ( sofia_profiler_stall_ms && sofia_profiler_stall_ms->value > 0.0f ) {
		thresholdUs = (uint32_t)( sofia_profiler_stall_ms->value * 1000.0f );
	}

#ifdef __linux__
	{
		struct rusage ru;
		if ( getrusage( RUSAGE_SELF, &ru ) == 0 ) {
			if ( s_havePrevRusage ) {
				if ( ru.ru_minflt > s_prevMinFlt ) {
					minFltDelta = (uint32_t)( ru.ru_minflt - s_prevMinFlt );
				}
				if ( ru.ru_majflt > s_prevMajFlt ) {
					majFltDelta = (uint32_t)( ru.ru_majflt - s_prevMajFlt );
				}
			}
			s_prevMinFlt = ru.ru_minflt;
			s_prevMajFlt = ru.ru_majflt;
			s_havePrevRusage = qtrue;
			if ( ru.ru_maxrss > 0 ) {
				rssKb = (uint32_t)ru.ru_maxrss;
			}
		}
	}
#endif

	hunkRemainingKb = Hunk_MemoryRemaining() / 1024;
	SofiaProf_RecordMemory( &s_profState, minFltDelta, majFltDelta, rssKb, hunkRemainingKb );

	mapName = Cvar_VariableString( "mapname" );
	if ( sofia_profiler_log && sofia_profiler_log->integer && mapName && mapName[0] &&
		Q_stricmp( s_lastMapName, mapName ) != 0 ) {
		SofiaProf_CopyStr( s_lastMapName, sizeof( s_lastMapName ), mapName );
		Com_SofiaProfiler_LogWrite( va(
			"SESSION map=%s mod=%s renderer=%s maxfps=%s vsync=%s scale=%s hdr=%s sunShadows=%s\n",
			s_lastMapName,
			Com_SofiaProfiler_CvarOr( "fs_game", "main" ),
			Com_SofiaProfiler_CvarOr( "cl_renderer", "opengl2" ),
			Com_SofiaProfiler_CvarOr( "com_maxfps", "0" ),
			Com_SofiaProfiler_CvarOr( "r_swapInterval", "0" ),
			Com_SofiaProfiler_CvarOr( "r_renderScale", "1" ),
			Com_SofiaProfiler_CvarOr( "r_hdr", "0" ),
			Com_SofiaProfiler_CvarOr( "r_sunShadows", "0" ) ) );
		if ( s_logFile ) {
			FS_Flush( s_logFile );
		}
	}

	captured = SofiaProf_CommitFrame(
		&s_profState,
		frameNumber,
		nowNs / 1000000LL,
		totalUs,
		wallUs,
		thresholdUs,
		mapName );

	if ( captured ) {
		int idx = ( s_profState.stallHead - 1 + SOFIA_PROF_MAX_STALLS ) % SOFIA_PROF_MAX_STALLS;
		const sofiaProfStallRecord_t *rec = &s_profState.stallRing[idx];
		const char *cause = SofiaProf_ClassifyStall( rec );
		double fps = wallUs > 0 ? ( 1000000.0 / (double)wallUs ) : 0.0;
		double rssMb = (double)rssKb / 1024.0;
		double rssDeltaMb = s_prevRssKb > 0 ? ( (double)rssKb - (double)s_prevRssKb ) / 1024.0 : 0.0;
		char zonesBuf[256];

		Com_SofiaProfiler_FormatZones( rec, zonesBuf, sizeof( zonesBuf ) );

		if ( sofia_profiler_stall_log && sofia_profiler_stall_log->integer ) {
			Com_Printf( "SOFIA_STALL frame=%d fps=%.1f cause=%s map=%s total=%.2fms wall=%.2fms gpu=%.2fms rss=%.1fMB(%+.1fMB) io=%.1fKB majflt=%u zones(%s)%s%s\n",
				rec->frameNumber,
				fps,
				cause,
				rec->mapName[0] ? rec->mapName : "<none>",
				(double)rec->totalUs / 1000.0,
				(double)wallUs / 1000.0,
				(double)rec->sample.gpuUs / 1000.0,
				rssMb,
				rssDeltaMb,
				(double)rec->sample.storageReadBytes / 1024.0,
				rec->sample.pageFaultsMajor,
				zonesBuf,
				rec->sample.slowestFile[0] ? " file=" : "",
				rec->sample.slowestFile[0] ? rec->sample.slowestFile : "" );
		}

		if ( sofia_profiler_log && sofia_profiler_log->integer ) {
			Com_SofiaProfiler_LogWrite( va(
				"STALL frame=%d fps=%.1f cause=%s map=%s total=%.2fms wall=%.2fms gpu=%.2fms rss=%.1fMB(%+.1fMB) io=%.1fKB majflt=%u zones(%s)%s%s\n",
				rec->frameNumber,
				fps,
				cause,
				rec->mapName[0] ? rec->mapName : "<none>",
				(double)rec->totalUs / 1000.0,
				(double)wallUs / 1000.0,
				(double)rec->sample.gpuUs / 1000.0,
				rssMb,
				rssDeltaMb,
				(double)rec->sample.storageReadBytes / 1024.0,
				rec->sample.pageFaultsMajor,
				zonesBuf,
				rec->sample.slowestFile[0] ? " file=" : "",
				rec->sample.slowestFile[0] ? rec->sample.slowestFile : "" ) );
			if ( s_logFile ) {
				FS_Flush( s_logFile );
			}
		}
	}

	if ( rssKb > 0 ) {
		s_prevRssKb = rssKb;
	}

	if ( sofia_profiler_log && sofia_profiler_log->integer &&
		s_profState.historyCount >= 16 &&
		( s_lastSummaryNs == 0 || nowNs - s_lastSummaryNs >= 10000000000LL ) ) {
		sofiaProfZoneStats_t frameStats;
		sofiaProfSystemStats_t sysStats;
		SofiaProf_ComputeZoneStats( &s_profState, SOFIA_PROF_FRAME, &frameStats );
		SofiaProf_ComputeSystemStats( &s_profState, &sysStats );
		s_lastSummaryNs = nowNs;
		Com_SofiaProfiler_LogWrite( va(
			"SUMMARY map=%s fps=%.1f/%.1f/%.1f cpu=%.2f/%.2fms gpu=%.2f/%.2fms rss=%.1fMB hunkFree=%.1fMB io=%.1fKB/f stalls=%llu\n",
			Com_SofiaProfiler_CvarOr( "mapname", "<none>" ),
			sysStats.avgFps, sysStats.low1Fps, sysStats.low01Fps,
			frameStats.avgMs, frameStats.p99Ms,
			sysStats.gpuAvgMs, sysStats.gpuP99Ms,
			sysStats.latestRssMb, sysStats.latestHunkFreeMb,
			sysStats.ioAvgKb,
			(unsigned long long)s_profState.totalStalls ) );
		if ( s_logFile ) {
			FS_Flush( s_logFile );
		}
	}
}

void Com_SofiaProfiler_BeginZone( sofiaProfZone_t zone ) {
	if ( !Com_SofiaProfiler_IsEnabled() ) {
		return;
	}
	if ( zone <= SOFIA_PROF_FRAME || zone >= SOFIA_PROF_ZONE_COUNT ) {
		return;
	}
	s_zoneStartNs[zone] = Com_SofiaProfiler_NowNs();
}

void Com_SofiaProfiler_EndZone( sofiaProfZone_t zone ) {
	int64_t nowNs;
	int64_t startNs;

	if ( !Com_SofiaProfiler_IsEnabled() ) {
		return;
	}
	if ( zone <= SOFIA_PROF_FRAME || zone >= SOFIA_PROF_ZONE_COUNT ) {
		return;
	}
	startNs = s_zoneStartNs[zone];
	if ( startNs <= 0 ) {
		return;
	}
	nowNs = Com_SofiaProfiler_NowNs();
	s_zoneStartNs[zone] = 0;
	if ( nowNs >= startNs ) {
		SofiaProf_AddZoneSample( &s_profState, zone, (uint32_t)( ( nowNs - startNs ) / 1000LL ) );
	}
}

void Com_SofiaProfiler_RecordGpuNs( int64_t gpuNs ) {
	if ( !Com_SofiaProfiler_IsEnabled() || gpuNs <= 0 ) {
		return;
	}
	SofiaProf_RecordGpuUs( &s_profState, (uint32_t)( gpuNs / 1000LL ) );
}

void Com_SofiaProfiler_RecordStorageRead( uint32_t durationUs, uint32_t bytes, qboolean fromPk3, const char *filename ) {
	if ( !Com_SofiaProfiler_IsEnabled() ) {
		return;
	}
	SofiaProf_RecordStorageIo(
		&s_profState,
		s_lastFrameNumber + 1,
		Com_SofiaProfiler_NowNs() / 1000000LL,
		durationUs,
		bytes,
		fromPk3 ? 1 : 0,
		filename );
}
