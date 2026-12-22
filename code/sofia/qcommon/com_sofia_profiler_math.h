#ifndef COM_SOFIA_PROFILER_MATH_H
#define COM_SOFIA_PROFILER_MATH_H

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#define SOFIA_PROF_HISTORY_FRAMES 256
#define SOFIA_PROF_MAX_STALLS 16
#define SOFIA_PROF_MAX_FILE_EVENTS 32
#define SOFIA_PROF_NAME_LEN 64

typedef enum {
	SOFIA_PROF_FRAME = 0,
	SOFIA_PROF_EVENTS,
	SOFIA_PROF_SV_FRAME,
	SOFIA_PROF_SV_GAME,
	SOFIA_PROF_SV_NET,
	SOFIA_PROF_CL_FRAME,
	SOFIA_PROF_CL_SENDCMD,
	SOFIA_PROF_SCR_UPDATE,
	SOFIA_PROF_RENDER_ENDFRAME,
	SOFIA_PROF_AUDIO,
	SOFIA_PROF_NET_FLUSH,
	SOFIA_PROF_STORAGE_IO,
	SOFIA_PROF_ZONE_COUNT
} sofiaProfZone_t;

typedef struct {
	int frameNumber;
	int64_t timestampMs;
	uint32_t wallUs;
	uint32_t zoneUs[SOFIA_PROF_ZONE_COUNT];
	uint16_t zoneCalls[SOFIA_PROF_ZONE_COUNT];
	uint32_t gpuUs;
	uint32_t storageReadBytes;
	uint32_t storageReadCalls;
	uint32_t slowestFileUs;
	char slowestFile[SOFIA_PROF_NAME_LEN];
	uint32_t pageFaultsMinor;
	uint32_t pageFaultsMajor;
	uint32_t rssKb;
	int32_t hunkRemainingKb;
} sofiaProfFrameSample_t;

typedef struct {
	int frameNumber;
	int64_t timestampMs;
	uint32_t totalUs;
	int topZone;
	char mapName[SOFIA_PROF_NAME_LEN];
	sofiaProfFrameSample_t sample;
} sofiaProfStallRecord_t;

typedef struct {
	int frameNumber;
	int64_t timestampMs;
	uint32_t durationUs;
	uint32_t bytes;
	uint8_t fromPk3;
	char filename[SOFIA_PROF_NAME_LEN];
} sofiaProfFileEvent_t;

typedef struct {
	double avgMs;
	double p95Ms;
	double p99Ms;
	double maxMs;
	double avgCalls;
} sofiaProfZoneStats_t;

typedef struct {
	double avgFps;
	double low1Fps;
	double low01Fps;
	double wallAvgMs;
	double wallP99Ms;
	double wallMaxMs;
	double gpuAvgMs;
	double gpuP95Ms;
	double gpuP99Ms;
	double gpuMaxMs;
	double ioAvgKb;
	double ioMaxKb;
	double ioAvgCalls;
	double minFltAvg;
	uint64_t majFltTotal;
	double latestRssMb;
	double latestHunkFreeMb;
} sofiaProfSystemStats_t;

typedef struct {
	sofiaProfFrameSample_t history[SOFIA_PROF_HISTORY_FRAMES];
	int historyHead;
	int historyCount;
	sofiaProfFrameSample_t currentFrame;
	sofiaProfStallRecord_t stallRing[SOFIA_PROF_MAX_STALLS];
	int stallHead;
	int stallCount;
	uint64_t totalStalls;
	sofiaProfFileEvent_t fileEvents[SOFIA_PROF_MAX_FILE_EVENTS];
	int fileEventHead;
	int fileEventCount;
	uint64_t totalFileEvents;
} sofiaProfState_t;

static inline const char *SofiaProf_ZoneName( int zone ) {
	static const char *const names[SOFIA_PROF_ZONE_COUNT] = {
		"frame",
		"events",
		"sv_frame",
		"sv_game",
		"sv_net",
		"cl_frame",
		"cl_sendcmd",
		"scr_update",
		"render_endframe",
		"audio",
		"net_flush",
		"storage_io"
	};
	if ( zone < 0 || zone >= SOFIA_PROF_ZONE_COUNT ) {
		return "unknown";
	}
	return names[zone];
}

static inline void SofiaProf_CopyStr( char *dst, size_t dstSize, const char *src ) {
	size_t len;
	if ( !dst || dstSize == 0 ) {
		return;
	}
	if ( !src ) {
		dst[0] = '\0';
		return;
	}
	len = strlen( src );
	if ( len >= dstSize ) {
		len = dstSize - 1;
	}
	memcpy( dst, src, len );
	dst[len] = '\0';
}

static inline void SofiaProf_Reset( sofiaProfState_t *st ) {
	if ( !st ) {
		return;
	}
	memset( st, 0, sizeof( *st ) );
}

static inline void SofiaProf_AddZoneSample( sofiaProfState_t *st, int zone, uint32_t durationUs ) {
	if ( !st || zone < 0 || zone >= SOFIA_PROF_ZONE_COUNT ) {
		return;
	}
	if ( UINT32_MAX - st->currentFrame.zoneUs[zone] < durationUs ) {
		st->currentFrame.zoneUs[zone] = UINT32_MAX;
	} else {
		st->currentFrame.zoneUs[zone] += durationUs;
	}
	if ( st->currentFrame.zoneCalls[zone] < UINT16_MAX ) {
		st->currentFrame.zoneCalls[zone]++;
	}
}

static inline void SofiaProf_RecordGpuUs( sofiaProfState_t *st, uint32_t gpuUs ) {
	if ( !st ) {
		return;
	}
	st->currentFrame.gpuUs = gpuUs;
}

static inline void SofiaProf_RecordStorageIo(
	sofiaProfState_t *st,
	int frameNumber,
	int64_t timestampMs,
	uint32_t durationUs,
	uint32_t bytes,
	int fromPk3,
	const char *filename
) {
	if ( !st ) {
		return;
	}
	SofiaProf_AddZoneSample( st, SOFIA_PROF_STORAGE_IO, durationUs );

	if ( UINT32_MAX - st->currentFrame.storageReadBytes < bytes ) {
		st->currentFrame.storageReadBytes = UINT32_MAX;
	} else {
		st->currentFrame.storageReadBytes += bytes;
	}
	if ( st->currentFrame.storageReadCalls < UINT32_MAX ) {
		st->currentFrame.storageReadCalls++;
	}

	if ( filename && filename[0] &&
		( durationUs >= st->currentFrame.slowestFileUs || st->currentFrame.slowestFile[0] == '\0' ) ) {
		st->currentFrame.slowestFileUs = durationUs;
		SofiaProf_CopyStr( st->currentFrame.slowestFile, sizeof( st->currentFrame.slowestFile ), filename );
	}

	if ( durationUs >= 250 || bytes >= 65536 ) {
		sofiaProfFileEvent_t *ev = &st->fileEvents[st->fileEventHead];
		ev->frameNumber = frameNumber;
		ev->timestampMs = timestampMs;
		ev->durationUs = durationUs;
		ev->bytes = bytes;
		ev->fromPk3 = fromPk3 ? 1 : 0;
		SofiaProf_CopyStr( ev->filename, sizeof( ev->filename ), filename );
		st->fileEventHead = ( st->fileEventHead + 1 ) % SOFIA_PROF_MAX_FILE_EVENTS;
		if ( st->fileEventCount < SOFIA_PROF_MAX_FILE_EVENTS ) {
			st->fileEventCount++;
		}
		st->totalFileEvents++;
	}
}

static inline void SofiaProf_RecordMemory(
	sofiaProfState_t *st,
	uint32_t minFltDelta,
	uint32_t majFltDelta,
	uint32_t rssKb,
	int32_t hunkRemainingKb
) {
	if ( !st ) {
		return;
	}
	st->currentFrame.pageFaultsMinor = minFltDelta;
	st->currentFrame.pageFaultsMajor = majFltDelta;
	st->currentFrame.rssKb = rssKb;
	st->currentFrame.hunkRemainingKb = hunkRemainingKb;
}

static inline int SofiaProf_CommitFrame(
	sofiaProfState_t *st,
	int frameNumber,
	int64_t timestampMs,
	uint32_t totalFrameUs,
	uint32_t wallFrameUs,
	uint32_t stallThresholdUs,
	const char *mapName
) {
	int captured = 0;
	int i;
	int topZone = SOFIA_PROF_FRAME;
	uint32_t topUs = 0;

	if ( !st ) {
		return 0;
	}

	st->currentFrame.frameNumber = frameNumber;
	st->currentFrame.timestampMs = timestampMs;
	st->currentFrame.wallUs = wallFrameUs > 0 ? wallFrameUs : totalFrameUs;
	st->currentFrame.zoneUs[SOFIA_PROF_FRAME] = totalFrameUs;
	st->currentFrame.zoneCalls[SOFIA_PROF_FRAME] = 1;

	st->history[st->historyHead] = st->currentFrame;
	st->historyHead = ( st->historyHead + 1 ) % SOFIA_PROF_HISTORY_FRAMES;
	if ( st->historyCount < SOFIA_PROF_HISTORY_FRAMES ) {
		st->historyCount++;
	}

	if ( stallThresholdUs > 0 && totalFrameUs >= stallThresholdUs ) {
		sofiaProfStallRecord_t *rec = &st->stallRing[st->stallHead];
		for ( i = 1; i < SOFIA_PROF_ZONE_COUNT; i++ ) {
			if ( st->currentFrame.zoneUs[i] > topUs ) {
				topUs = st->currentFrame.zoneUs[i];
				topZone = i;
			}
		}
		rec->frameNumber = frameNumber;
		rec->timestampMs = timestampMs;
		rec->totalUs = totalFrameUs;
		rec->topZone = topZone;
		SofiaProf_CopyStr( rec->mapName, sizeof( rec->mapName ), mapName );
		rec->sample = st->currentFrame;

		st->stallHead = ( st->stallHead + 1 ) % SOFIA_PROF_MAX_STALLS;
		if ( st->stallCount < SOFIA_PROF_MAX_STALLS ) {
			st->stallCount++;
		}
		st->totalStalls++;
		captured = 1;
	}

	memset( &st->currentFrame, 0, sizeof( st->currentFrame ) );
	return captured;
}

static inline const char *SofiaProf_ClassifyStall( const sofiaProfStallRecord_t *rec ) {
	if ( !rec ) {
		return "CPU_OTHER";
	}
	if ( rec->sample.zoneUs[SOFIA_PROF_STORAGE_IO] >= rec->totalUs / 4 ) {
		return "STORAGE_IO";
	}
	if ( rec->sample.pageFaultsMajor > 0 ) {
		return "MEMORY_FAULT";
	}
	if ( rec->sample.gpuUs > 0 && rec->sample.gpuUs >= ( rec->totalUs * 7 ) / 10 ) {
		return "GPU_BOUND";
	}
	switch ( rec->topZone ) {
	case SOFIA_PROF_SV_GAME:
	case SOFIA_PROF_SV_FRAME:
		return "CPU_GAME";
	case SOFIA_PROF_SCR_UPDATE:
	case SOFIA_PROF_RENDER_ENDFRAME:
		return "CPU_RENDER";
	case SOFIA_PROF_AUDIO:
		return "CPU_AUDIO";
	case SOFIA_PROF_SV_NET:
	case SOFIA_PROF_NET_FLUSH:
	case SOFIA_PROF_CL_SENDCMD:
		return "CPU_NET";
	default:
		return "CPU_OTHER";
	}
}

static inline void SofiaProf_ComputeZoneStats(
	const sofiaProfState_t *st,
	int zone,
	sofiaProfZoneStats_t *out
) {
	uint32_t sorted[SOFIA_PROF_HISTORY_FRAMES];
	uint64_t sumUs = 0;
	uint64_t sumCalls = 0;
	int n;
	int i, j;
	int p95Idx, p99Idx;

	if ( !out ) {
		return;
	}
	memset( out, 0, sizeof( *out ) );

	if ( !st || zone < 0 || zone >= SOFIA_PROF_ZONE_COUNT || st->historyCount <= 0 ) {
		return;
	}

	n = st->historyCount;
	for ( i = 0; i < n; i++ ) {
		uint32_t v = st->history[i].zoneUs[zone];
		sorted[i] = v;
		sumUs += v;
		sumCalls += st->history[i].zoneCalls[zone];
	}

	for ( i = 1; i < n; i++ ) {
		uint32_t key = sorted[i];
		j = i - 1;
		while ( j >= 0 && sorted[j] > key ) {
			sorted[j + 1] = sorted[j];
			j--;
		}
		sorted[j + 1] = key;
	}

	p95Idx = ( ( n - 1 ) * 95 ) / 100;
	p99Idx = ( ( n - 1 ) * 99 ) / 100;

	out->avgMs = ( (double)sumUs / (double)n ) / 1000.0;
	out->p95Ms = (double)sorted[p95Idx] / 1000.0;
	out->p99Ms = (double)sorted[p99Idx] / 1000.0;
	out->maxMs = (double)sorted[n - 1] / 1000.0;
	out->avgCalls = (double)sumCalls / (double)n;
}

static inline void SofiaProf_ComputeSystemStats(
	const sofiaProfState_t *st,
	sofiaProfSystemStats_t *out
) {
	uint32_t wallSorted[SOFIA_PROF_HISTORY_FRAMES];
	uint32_t gpuSorted[SOFIA_PROF_HISTORY_FRAMES];
	uint64_t wallSumUs = 0;
	uint64_t gpuSumUs = 0;
	uint64_t ioSumBytes = 0;
	uint64_t ioSumCalls = 0;
	uint32_t ioMaxBytes = 0;
	uint64_t minFltSum = 0;
	int n;
	int i, j;
	int p95Idx, p99Idx;
	int latestIdx;

	if ( !out ) {
		return;
	}
	memset( out, 0, sizeof( *out ) );

	if ( !st || st->historyCount <= 0 ) {
		return;
	}

	n = st->historyCount;
	for ( i = 0; i < n; i++ ) {
		const sofiaProfFrameSample_t *s = &st->history[i];
		wallSorted[i] = s->wallUs;
		wallSumUs += s->wallUs;
		gpuSorted[i] = s->gpuUs;
		gpuSumUs += s->gpuUs;
		ioSumBytes += s->storageReadBytes;
		ioSumCalls += s->storageReadCalls;
		if ( s->storageReadBytes > ioMaxBytes ) {
			ioMaxBytes = s->storageReadBytes;
		}
		minFltSum += s->pageFaultsMinor;
		out->majFltTotal += s->pageFaultsMajor;
	}

	for ( i = 1; i < n; i++ ) {
		uint32_t wKey = wallSorted[i];
		uint32_t gKey = gpuSorted[i];
		j = i - 1;
		while ( j >= 0 && wallSorted[j] > wKey ) {
			wallSorted[j + 1] = wallSorted[j];
			j--;
		}
		wallSorted[j + 1] = wKey;

		j = i - 1;
		while ( j >= 0 && gpuSorted[j] > gKey ) {
			gpuSorted[j + 1] = gpuSorted[j];
			j--;
		}
		gpuSorted[j + 1] = gKey;
	}

	p95Idx = ( ( n - 1 ) * 95 ) / 100;
	p99Idx = ( ( n - 1 ) * 99 ) / 100;

	out->wallAvgMs = ( (double)wallSumUs / (double)n ) / 1000.0;
	out->wallP99Ms = (double)wallSorted[p99Idx] / 1000.0;
	out->wallMaxMs = (double)wallSorted[n - 1] / 1000.0;
	out->avgFps = out->wallAvgMs > 0.0 ? ( 1000.0 / out->wallAvgMs ) : 0.0;
	out->low1Fps = out->wallP99Ms > 0.0 ? ( 1000.0 / out->wallP99Ms ) : 0.0;
	out->low01Fps = out->wallMaxMs > 0.0 ? ( 1000.0 / out->wallMaxMs ) : 0.0;

	out->gpuAvgMs = ( (double)gpuSumUs / (double)n ) / 1000.0;
	out->gpuP95Ms = (double)gpuSorted[p95Idx] / 1000.0;
	out->gpuP99Ms = (double)gpuSorted[p99Idx] / 1000.0;
	out->gpuMaxMs = (double)gpuSorted[n - 1] / 1000.0;
	out->ioAvgKb = ( (double)ioSumBytes / (double)n ) / 1024.0;
	out->ioMaxKb = (double)ioMaxBytes / 1024.0;
	out->ioAvgCalls = (double)ioSumCalls / (double)n;
	out->minFltAvg = (double)minFltSum / (double)n;

	latestIdx = ( st->historyHead - 1 + SOFIA_PROF_HISTORY_FRAMES ) % SOFIA_PROF_HISTORY_FRAMES;
	out->latestRssMb = (double)st->history[latestIdx].rssKb / 1024.0;
	out->latestHunkFreeMb = (double)st->history[latestIdx].hunkRemainingKb / 1024.0;
}

#endif /* COM_SOFIA_PROFILER_MATH_H */
