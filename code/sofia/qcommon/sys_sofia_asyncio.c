#if defined( __linux__ ) && !defined( _GNU_SOURCE )
#define _GNU_SOURCE
#endif

#include "sys_sofia_asyncio.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef _WIN32

#ifdef __linux__
#include <sched.h>
#endif

#include <pthread.h>
#include <unistd.h>

#define SOFIA_ASYNCIO_QUEUE_CAP 32 /* shortcut: fixed 32-slot async I/O queue, drop or fall back to sync if saturated */
#define SOFIA_ASYNCIO_MAX_SCREENSHOTS 2
#define SOFIA_ASYNCIO_PATH_MAX 512

typedef enum {
	ASYNCIO_WRITE_ATOMIC = 0,
	ASYNCIO_APPEND_FILE = 1,
	ASYNCIO_ENCODE_SCREENSHOT = 2
} sofiaAsyncJobType_t;

typedef struct {
	sofiaAsyncJobType_t type;
	void *buf;
	size_t len;
	char tmpPath[SOFIA_ASYNCIO_PATH_MAX];
	char dstPath[SOFIA_ASYNCIO_PATH_MAX];
	int width;
	int height;
	int channels;
	sofiaScreenshotFmt_t fmt;
} sofiaAsyncJob_t;

static pthread_t g_ioThread;
static pthread_mutex_t g_ioMutex = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t g_ioJobCond = PTHREAD_COND_INITIALIZER;
static pthread_cond_t g_ioDrainCond = PTHREAD_COND_INITIALIZER;

static int g_ioStarted = 0;
static int g_ioRunning = 0;
static int g_ioInFlight = 0;
static int g_ioScreenshotCount = 0;

static sofiaAsyncJob_t g_ioQueue[SOFIA_ASYNCIO_QUEUE_CAP];
static int g_ioHead = 0;
static int g_ioTail = 0;
static int g_ioCount = 0;

static void SofiaAsyncIO_Strlcpy( char *dst, const char *src, size_t dstsz ) {
	if ( !dst || dstsz == 0 ) {
		return;
	}
	if ( !src ) {
		dst[0] = '\0';
		return;
	}
	snprintf( dst, dstsz, "%s", src );
}

static void SofiaAsyncIO_ResetAffinity( void ) {
#ifdef __linux__
	long nCpus = sysconf( _SC_NPROCESSORS_ONLN );
	cpu_set_t allCpus;
	long i;
	if ( nCpus <= 1 ) {
		return;
	}
	CPU_ZERO( &allCpus );
	for ( i = 0; i < nCpus && i < CPU_SETSIZE; i++ ) {
		CPU_SET( (int)i, &allCpus );
	}
	(void)pthread_setaffinity_np( pthread_self(), sizeof( allCpus ), &allCpus );
#endif
}

static void SofiaAsyncIO_ExecWriteAtomic( const sofiaAsyncJob_t *job ) {
	FILE *f;
	size_t written;
	int ok = 0;

	if ( !job->buf || !job->tmpPath[0] || !job->dstPath[0] ) {
		return;
	}

	f = fopen( job->tmpPath, "wb" );
	if ( !f ) {
		return;
	}
	written = ( job->len > 0 ) ? fwrite( job->buf, 1, job->len, f ) : 0;
	if ( written == job->len && fflush( f ) == 0 && !ferror( f ) ) {
		ok = 1;
	}
	if ( fclose( f ) != 0 ) {
		ok = 0;
	}
	if ( ok ) {
		if ( rename( job->tmpPath, job->dstPath ) != 0 ) {
			(void)remove( job->tmpPath );
		}
	} else {
		(void)remove( job->tmpPath );
	}
}

static void SofiaAsyncIO_ExecAppendFile( const sofiaAsyncJob_t *job ) {
	FILE *f;
	if ( !job->buf || job->len == 0 || !job->dstPath[0] ) {
		return;
	}
	f = fopen( job->dstPath, "ab" );
	if ( !f ) {
		return;
	}
	(void)fwrite( job->buf, 1, job->len, f );
	(void)fflush( f );
	(void)fclose( f );
}

static void SofiaAsyncIO_ExecScreenshot( const sofiaAsyncJob_t *job ) {
	uint8_t header[18];
	FILE *f;
	size_t rowBytes;
	int y, x;
	const uint8_t *pixels = (const uint8_t *)job->buf;

	if ( !pixels || job->width <= 0 || job->height <= 0 || ( job->channels != 3 && job->channels != 4 ) || !job->dstPath[0] ) {
		return;
	}

	memset( header, 0, sizeof( header ) );
	header[2] = 2; /* uncompressed true-color */
	header[12] = (uint8_t)( job->width & 0xFF );
	header[13] = (uint8_t)( ( job->width >> 8 ) & 0xFF );
	header[14] = (uint8_t)( job->height & 0xFF );
	header[15] = (uint8_t)( ( job->height >> 8 ) & 0xFF );
	header[16] = (uint8_t)( job->channels * 8 );

	f = fopen( job->dstPath, "wb" );
	if ( !f ) {
		return;
	}
	(void)fwrite( header, 1, sizeof( header ), f );
	rowBytes = (size_t)job->width * (size_t)job->channels;
	for ( y = 0; y < job->height; y++ ) {
		const uint8_t *row = pixels + (size_t)y * rowBytes;
		for ( x = 0; x < job->width; x++ ) {
			const uint8_t *p = row + (size_t)x * (size_t)job->channels;
			uint8_t bgra[4];
			bgra[0] = p[2];
			bgra[1] = p[1];
			bgra[2] = p[0];
			bgra[3] = ( job->channels == 4 ) ? p[3] : 255u;
			(void)fwrite( bgra, 1, (size_t)job->channels, f );
		}
	}
	(void)fflush( f );
	(void)fclose( f );
}

static void *SofiaAsyncIO_WorkerMain( void *arg ) {
	(void)arg;
	SofiaAsyncIO_ResetAffinity();

	for ( ;; ) {
		sofiaAsyncJob_t job;

		pthread_mutex_lock( &g_ioMutex );
		while ( g_ioRunning && g_ioCount == 0 ) {
			pthread_cond_wait( &g_ioJobCond, &g_ioMutex );
		}
		if ( !g_ioRunning && g_ioCount == 0 ) {
			pthread_mutex_unlock( &g_ioMutex );
			break;
		}
		job = g_ioQueue[g_ioHead];
		g_ioHead = ( g_ioHead + 1 ) % SOFIA_ASYNCIO_QUEUE_CAP;
		g_ioCount--;
		g_ioInFlight = 1;
		pthread_mutex_unlock( &g_ioMutex );

		if ( job.type == ASYNCIO_WRITE_ATOMIC ) {
			SofiaAsyncIO_ExecWriteAtomic( &job );
		} else if ( job.type == ASYNCIO_APPEND_FILE ) {
			SofiaAsyncIO_ExecAppendFile( &job );
		} else if ( job.type == ASYNCIO_ENCODE_SCREENSHOT ) {
			SofiaAsyncIO_ExecScreenshot( &job );
		}
		free( job.buf );

		pthread_mutex_lock( &g_ioMutex );
		if ( job.type == ASYNCIO_ENCODE_SCREENSHOT && g_ioScreenshotCount > 0 ) {
			g_ioScreenshotCount--;
		}
		g_ioInFlight = 0;
		if ( g_ioCount == 0 ) {
			pthread_cond_broadcast( &g_ioDrainCond );
		}
		pthread_mutex_unlock( &g_ioMutex );
	}

	return NULL;
}

static int SofiaAsyncIO_EnsureStartedLocked( void ) {
	if ( g_ioStarted ) {
		return 1;
	}
	g_ioRunning = 1;
	if ( pthread_create( &g_ioThread, NULL, SofiaAsyncIO_WorkerMain, NULL ) == 0 ) {
		g_ioStarted = 1;
		return 1;
	}
	g_ioRunning = 0;
	return 0;
}

int Sys_SofiaAsyncIO_WriteAtomic( void *ownedBuf, size_t len, const char *tmpPath, const char *dstPath ) {
	sofiaAsyncJob_t *slot;
	if ( !ownedBuf || !tmpPath || !tmpPath[0] || !dstPath || !dstPath[0] ) {
		return 0;
	}
	pthread_mutex_lock( &g_ioMutex );
	if ( !SofiaAsyncIO_EnsureStartedLocked() || g_ioCount >= SOFIA_ASYNCIO_QUEUE_CAP ) {
		pthread_mutex_unlock( &g_ioMutex );
		return 0;
	}
	slot = &g_ioQueue[g_ioTail];
	memset( slot, 0, sizeof( *slot ) );
	slot->type = ASYNCIO_WRITE_ATOMIC;
	slot->buf = ownedBuf;
	slot->len = len;
	SofiaAsyncIO_Strlcpy( slot->tmpPath, tmpPath, sizeof( slot->tmpPath ) );
	SofiaAsyncIO_Strlcpy( slot->dstPath, dstPath, sizeof( slot->dstPath ) );
	g_ioTail = ( g_ioTail + 1 ) % SOFIA_ASYNCIO_QUEUE_CAP;
	g_ioCount++;
	pthread_cond_signal( &g_ioJobCond );
	pthread_mutex_unlock( &g_ioMutex );
	return 1;
}

int Sys_SofiaAsyncIO_AppendFile( void *ownedBuf, size_t len, const char *dstPath ) {
	sofiaAsyncJob_t *slot;
	if ( !ownedBuf || len == 0 || !dstPath || !dstPath[0] ) {
		return 0;
	}
	pthread_mutex_lock( &g_ioMutex );
	if ( !SofiaAsyncIO_EnsureStartedLocked() || g_ioCount >= SOFIA_ASYNCIO_QUEUE_CAP ) {
		pthread_mutex_unlock( &g_ioMutex );
		return 0;
	}
	slot = &g_ioQueue[g_ioTail];
	memset( slot, 0, sizeof( *slot ) );
	slot->type = ASYNCIO_APPEND_FILE;
	slot->buf = ownedBuf;
	slot->len = len;
	SofiaAsyncIO_Strlcpy( slot->dstPath, dstPath, sizeof( slot->dstPath ) );
	g_ioTail = ( g_ioTail + 1 ) % SOFIA_ASYNCIO_QUEUE_CAP;
	g_ioCount++;
	pthread_cond_signal( &g_ioJobCond );
	pthread_mutex_unlock( &g_ioMutex );
	return 1;
}

int Sys_SofiaAsyncIO_EncodeScreenshot(
	void *ownedPixels,
	int width,
	int height,
	int channels,
	sofiaScreenshotFmt_t fmt,
	const char *dstPath ) {
	sofiaAsyncJob_t *slot;
	if ( !ownedPixels || width <= 0 || height <= 0 || !dstPath || !dstPath[0] ) {
		return 0;
	}
	pthread_mutex_lock( &g_ioMutex );
	if ( !SofiaAsyncIO_EnsureStartedLocked() ||
		 g_ioCount >= SOFIA_ASYNCIO_QUEUE_CAP ||
		 g_ioScreenshotCount >= SOFIA_ASYNCIO_MAX_SCREENSHOTS ) {
		pthread_mutex_unlock( &g_ioMutex );
		return 0;
	}
	slot = &g_ioQueue[g_ioTail];
	memset( slot, 0, sizeof( *slot ) );
	slot->type = ASYNCIO_ENCODE_SCREENSHOT;
	slot->buf = ownedPixels;
	slot->width = width;
	slot->height = height;
	slot->channels = channels;
	slot->fmt = fmt;
	SofiaAsyncIO_Strlcpy( slot->dstPath, dstPath, sizeof( slot->dstPath ) );
	g_ioTail = ( g_ioTail + 1 ) % SOFIA_ASYNCIO_QUEUE_CAP;
	g_ioCount++;
	g_ioScreenshotCount++;
	pthread_cond_signal( &g_ioJobCond );
	pthread_mutex_unlock( &g_ioMutex );
	return 1;
}

void Sys_SofiaAsyncIO_Flush( void ) {
	pthread_mutex_lock( &g_ioMutex );
	if ( !g_ioStarted ) {
		pthread_mutex_unlock( &g_ioMutex );
		return;
	}
	while ( g_ioCount > 0 || g_ioInFlight ) {
		pthread_cond_wait( &g_ioDrainCond, &g_ioMutex );
	}
	pthread_mutex_unlock( &g_ioMutex );
}

void Sys_SofiaAsyncIO_FlushAndShutdown( void ) {
	pthread_mutex_lock( &g_ioMutex );
	if ( !g_ioStarted ) {
		pthread_mutex_unlock( &g_ioMutex );
		return;
	}
	g_ioRunning = 0;
	pthread_cond_broadcast( &g_ioJobCond );
	pthread_mutex_unlock( &g_ioMutex );

	pthread_join( g_ioThread, NULL );
	g_ioStarted = 0;
}

#else

int Sys_SofiaAsyncIO_WriteAtomic( void *ownedBuf, size_t len, const char *tmpPath, const char *dstPath ) {
	(void)ownedBuf;
	(void)len;
	(void)tmpPath;
	(void)dstPath;
	return 0;
}
int Sys_SofiaAsyncIO_AppendFile( void *ownedBuf, size_t len, const char *dstPath ) {
	(void)ownedBuf;
	(void)len;
	(void)dstPath;
	return 0;
}
int Sys_SofiaAsyncIO_EncodeScreenshot(
	void *ownedPixels,
	int width,
	int height,
	int channels,
	sofiaScreenshotFmt_t fmt,
	const char *dstPath ) {
	(void)ownedPixels;
	(void)width;
	(void)height;
	(void)channels;
	(void)fmt;
	(void)dstPath;
	return 0;
}
void Sys_SofiaAsyncIO_Flush( void ) {}
void Sys_SofiaAsyncIO_FlushAndShutdown( void ) {}

#endif
