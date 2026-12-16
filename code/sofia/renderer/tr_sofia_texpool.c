#if defined( __linux__ ) && !defined( _GNU_SOURCE )
#define _GNU_SOURCE
#endif

#include "../../rend2/tr_local.h"
#include "tr_sofia_texpool.h"
#include "tr_sofia_texpool_math.h"

#ifndef _WIN32

#ifdef __linux__
#include <sched.h>
#endif

#include <jpeglib.h>
#include <pthread.h>
#include <setjmp.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define SOFIA_TEXPOOL_MAX_SLOTS 1024
#define SOFIA_TEXPOOL_MAX_WORKERS 6

typedef enum {
	SOFIA_TEX_FMT_NONE = 0,
	SOFIA_TEX_FMT_TGA = 1,
	SOFIA_TEX_FMT_JPG = 2
} sofiaTexFmt_t;

typedef enum {
	SOFIA_TEX_STATE_EMPTY = 0,
	SOFIA_TEX_STATE_QUEUED = 1,
	SOFIA_TEX_STATE_DONE = 2,
	SOFIA_TEX_STATE_FAILED = 3
} sofiaTexState_t;

typedef struct {
	char name[MAX_QPATH];
	uint32_t hash;
	sofiaTexFmt_t fmt;
	sofiaTexState_t state;
	uint8_t *rawBuf;
	size_t rawLen;
	uint8_t *rgba;
	int width;
	int height;
	int errCode;
} sofiaTexSlot_t;

typedef struct {
	struct jpeg_error_mgr pub;
	jmp_buf setjmpBuf;
} sofiaJpegErr_t;

static void SofiaJpeg_ErrorExit( j_common_ptr cinfo ) {
	sofiaJpegErr_t *err = (sofiaJpegErr_t *)cinfo->err;
	longjmp( err->setjmpBuf, 1 );
}

static int SofiaTex_DecodeJPG(
	const uint8_t *raw,
	size_t rawLen,
	uint8_t **outRgba,
	int *outW,
	int *outH ) {
	struct jpeg_decompress_struct cinfo;
	sofiaJpegErr_t jerr;
	uint8_t *rgba = NULL;
	JSAMPARRAY rowPtrs;
	int w, h;
	size_t rowStride;

	if ( !raw || rawLen == 0 || !outRgba || !outW || !outH ) {
		return -1;
	}
	*outRgba = NULL;
	*outW = 0;
	*outH = 0;

	cinfo.err = jpeg_std_error( &jerr.pub );
	jerr.pub.error_exit = SofiaJpeg_ErrorExit;
	if ( setjmp( jerr.setjmpBuf ) ) {
		jpeg_destroy_decompress( &cinfo );
		free( rgba );
		return -2;
	}

	jpeg_create_decompress( &cinfo );
	jpeg_mem_src( &cinfo, (unsigned char *)raw, (unsigned long)rawLen );
	if ( jpeg_read_header( &cinfo, TRUE ) != JPEG_HEADER_OK ) {
		jpeg_destroy_decompress( &cinfo );
		return -3;
	}

	cinfo.out_color_space = JCS_RGB;
	jpeg_start_decompress( &cinfo );
	w = (int)cinfo.output_width;
	h = (int)cinfo.output_height;
	if ( w <= 0 || h <= 0 || w > 8192 || h > 8192 ) {
		jpeg_destroy_decompress( &cinfo );
		return -4;
	}

	rgba = (uint8_t *)malloc( (size_t)w * (size_t)h * 4u );
	if ( !rgba ) {
		jpeg_destroy_decompress( &cinfo );
		return -5;
	}

	rowStride = (size_t)w * 3u;
	rowPtrs = ( *cinfo.mem->alloc_sarray )( (j_common_ptr)&cinfo, JPOOL_IMAGE, (JDIMENSION)rowStride, 1 );

	while ( cinfo.output_scanline < cinfo.output_height ) {
		int y = (int)cinfo.output_scanline;
		uint8_t *dst = rgba + (size_t)y * (size_t)w * 4u;
		const uint8_t *src;
		int x;
		jpeg_read_scanlines( &cinfo, rowPtrs, 1 );
		src = (const uint8_t *)rowPtrs[0];
		for ( x = 0; x < w; x++ ) {
			dst[0] = src[0];
			dst[1] = src[1];
			dst[2] = src[2];
			dst[3] = 255u;
			dst += 4;
			src += 3;
		}
	}

	jpeg_finish_decompress( &cinfo );
	jpeg_destroy_decompress( &cinfo );

	*outRgba = rgba;
	*outW = w;
	*outH = h;
	return 0;
}

static pthread_t g_workers[SOFIA_TEXPOOL_MAX_WORKERS];
static int g_numWorkers = 0;
static int g_poolStarted = 0;
static int g_poolRunning = 0;
static int g_activeJobs = 0;
static pthread_mutex_t g_poolMutex = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t g_jobCond = PTHREAD_COND_INITIALIZER;
static pthread_cond_t g_doneCond = PTHREAD_COND_INITIALIZER;

static sofiaTexSlot_t g_slots[SOFIA_TEXPOOL_MAX_SLOTS];
static int g_numSlots = 0;
static size_t g_inFlightBytes = 0;

static void SofiaTexPool_ResetWorkerAffinity( void ) {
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

static void *SofiaTexPool_WorkerMain( void *arg ) {
	(void)arg;
	SofiaTexPool_ResetWorkerAffinity();

	for ( ;; ) {
		int slotIdx = -1;
		int i;
		sofiaTexFmt_t fmt = SOFIA_TEX_FMT_NONE;
		uint8_t *rawBuf = NULL;
		size_t rawLen = 0;
		uint8_t *rgba = NULL;
		int w = 0, h = 0, rc = -1;

		pthread_mutex_lock( &g_poolMutex );
		while ( g_poolRunning ) {
			for ( i = 0; i < g_numSlots; i++ ) {
				if ( g_slots[i].state == SOFIA_TEX_STATE_QUEUED ) {
					slotIdx = i;
					g_slots[i].state = SOFIA_TEX_STATE_EMPTY; /* claimed */
					fmt = g_slots[i].fmt;
					rawBuf = g_slots[i].rawBuf;
					rawLen = g_slots[i].rawLen;
					g_slots[i].rawBuf = NULL;
					g_slots[i].rawLen = 0;
					g_activeJobs++;
					break;
				}
			}
			if ( slotIdx >= 0 ) {
				break;
			}
			pthread_cond_wait( &g_jobCond, &g_poolMutex );
		}
		if ( !g_poolRunning && slotIdx < 0 ) {
			pthread_mutex_unlock( &g_poolMutex );
			break;
		}
		pthread_mutex_unlock( &g_poolMutex );

		if ( rawBuf && rawLen > 0 ) {
			if ( fmt == SOFIA_TEX_FMT_TGA ) {
				rc = SofiaTex_DecodeTGA( rawBuf, rawLen, &rgba, &w, &h );
			} else if ( fmt == SOFIA_TEX_FMT_JPG ) {
				rc = SofiaTex_DecodeJPG( rawBuf, rawLen, &rgba, &w, &h );
			}
		}
		free( rawBuf );

		pthread_mutex_lock( &g_poolMutex );
		if ( slotIdx >= 0 && slotIdx < g_numSlots ) {
			if ( rc == 0 && rgba ) {
				g_slots[slotIdx].rgba = rgba;
				g_slots[slotIdx].width = w;
				g_slots[slotIdx].height = h;
				g_slots[slotIdx].state = SOFIA_TEX_STATE_DONE;
				g_inFlightBytes += (size_t)w * (size_t)h * 4u;
			} else {
				free( rgba );
				g_slots[slotIdx].errCode = rc;
				g_slots[slotIdx].state = SOFIA_TEX_STATE_FAILED;
			}
		} else {
			free( rgba );
		}
		g_activeJobs--;
		if ( g_activeJobs == 0 ) {
			pthread_cond_broadcast( &g_doneCond );
		}
		pthread_mutex_unlock( &g_poolMutex );
	}

	return NULL;
}

static void SofiaTexPool_EnsureStarted( void ) {
	int i;
	long nCpus = 2;
	if ( g_poolStarted ) {
		return;
	}
#ifdef __linux__
	nCpus = sysconf( _SC_NPROCESSORS_ONLN );
	if ( nCpus < 1 ) {
		nCpus = 2;
	}
#endif
	g_numWorkers = SofiaTexPool_CalcWorkerCount( (int)nCpus );
	g_poolRunning = 1;
	for ( i = 0; i < g_numWorkers; i++ ) {
		if ( pthread_create( &g_workers[i], NULL, SofiaTexPool_WorkerMain, NULL ) != 0 ) {
			g_numWorkers = i;
			break;
		}
	}
	g_poolStarted = ( g_numWorkers > 0 ) ? 1 : 0;
}

static void SofiaTexPool_ClearSlotsLocked( void ) {
	int i;
	for ( i = 0; i < g_numSlots; i++ ) {
		free( g_slots[i].rawBuf );
		free( g_slots[i].rgba );
		g_slots[i].rawBuf = NULL;
		g_slots[i].rgba = NULL;
		g_slots[i].state = SOFIA_TEX_STATE_EMPTY;
	}
	g_numSlots = 0;
	g_inFlightBytes = 0;
}

void R_SofiaTexPool_BeginWorldLoad( void ) {
	SofiaTexPool_EnsureStarted();
	pthread_mutex_lock( &g_poolMutex );
	while ( g_activeJobs > 0 ) {
		pthread_cond_wait( &g_doneCond, &g_poolMutex );
	}
	SofiaTexPool_ClearSlotsLocked();
	pthread_mutex_unlock( &g_poolMutex );
}

void R_SofiaTexPool_EnqueueFile( const char *name ) {
	const char *ext;
	sofiaTexFmt_t fmt = SOFIA_TEX_FMT_NONE;
	uint32_t hash;
	int i;
	union {
		char *c;
		void *v;
	} fbuf;
	int flen;
	uint8_t *rawCopy;

	if ( !g_poolStarted || !name || !name[0] || name[0] == '*' || name[0] == '$' ) {
		return;
	}

	ext = COM_GetExtension( name );
	if ( !ext || !ext[0] ) {
		return;
	}
	if ( !Q_stricmp( ext, "tga" ) ) {
		fmt = SOFIA_TEX_FMT_TGA;
	} else if ( !Q_stricmp( ext, "jpg" ) || !Q_stricmp( ext, "jpeg" ) ) {
		fmt = SOFIA_TEX_FMT_JPG;
	} else {
		return;
	}

	hash = SofiaTexPool_HashName( name );
	pthread_mutex_lock( &g_poolMutex );
	if ( g_numSlots >= SOFIA_TEXPOOL_MAX_SLOTS ||
		 !SofiaTexPool_CanAcceptBytes( g_inFlightBytes, 0, SOFIA_TEXPOOL_MAX_INFLIGHT_BYTES ) ) {
		pthread_mutex_unlock( &g_poolMutex );
		return;
	}
	for ( i = 0; i < g_numSlots; i++ ) {
		if ( g_slots[i].hash == hash && !Q_stricmp( g_slots[i].name, name ) ) {
			pthread_mutex_unlock( &g_poolMutex );
			return;
		}
	}
	pthread_mutex_unlock( &g_poolMutex );

	flen = ri.FS_ReadFile( name, &fbuf.v );
	if ( flen <= 0 || !fbuf.v ) {
		return;
	}
	rawCopy = (uint8_t *)malloc( (size_t)flen );
	if ( !rawCopy ) {
		ri.FS_FreeFile( fbuf.v );
		return;
	}
	memcpy( rawCopy, fbuf.v, (size_t)flen );
	ri.FS_FreeFile( fbuf.v );

	pthread_mutex_lock( &g_poolMutex );
	if ( g_numSlots < SOFIA_TEXPOOL_MAX_SLOTS ) {
		sofiaTexSlot_t *slot = &g_slots[g_numSlots++];
		memset( slot, 0, sizeof( *slot ) );
		Q_strncpyz( slot->name, name, sizeof( slot->name ) );
		slot->hash = hash;
		slot->fmt = fmt;
		slot->rawBuf = rawCopy;
		slot->rawLen = (size_t)flen;
		slot->state = SOFIA_TEX_STATE_QUEUED;
		pthread_cond_signal( &g_jobCond );
	} else {
		free( rawCopy );
	}
	pthread_mutex_unlock( &g_poolMutex );
}

void R_SofiaTexPool_WaitBatch( void ) {
	if ( !g_poolStarted ) {
		return;
	}
	pthread_mutex_lock( &g_poolMutex );
	while ( g_activeJobs > 0 ) {
		pthread_cond_wait( &g_doneCond, &g_poolMutex );
	}
	pthread_mutex_unlock( &g_poolMutex );
}

qboolean R_SofiaTexPool_TryConsume( const char *name, byte **outPic, int *outW, int *outH ) {
	uint32_t hash;
	int i;
	uint8_t *rgba = NULL;
	int w = 0, h = 0;
	qboolean found = qfalse;

	if ( !g_poolStarted || !name || !name[0] || !outPic || !outW || !outH ) {
		return qfalse;
	}

	hash = SofiaTexPool_HashName( name );
	pthread_mutex_lock( &g_poolMutex );
	for ( i = 0; i < g_numSlots; i++ ) {
		if ( g_slots[i].state == SOFIA_TEX_STATE_DONE &&
			 g_slots[i].hash == hash &&
			 !Q_stricmp( g_slots[i].name, name ) ) {
			rgba = g_slots[i].rgba;
			w = g_slots[i].width;
			h = g_slots[i].height;
			g_slots[i].rgba = NULL;
			g_slots[i].state = SOFIA_TEX_STATE_EMPTY;
			found = qtrue;
			break;
		}
	}
	pthread_mutex_unlock( &g_poolMutex );

	if ( !found || !rgba || w <= 0 || h <= 0 ) {
		free( rgba );
		return qfalse;
	}

	*outPic = (byte *)ri.Z_Malloc( (size_t)w * (size_t)h * 4u );
	memcpy( *outPic, rgba, (size_t)w * (size_t)h * 4u );
	free( rgba );
	*outW = w;
	*outH = h;
	return qtrue;
}

void R_SofiaTexPool_EndWorldLoad( void ) {
	if ( !g_poolStarted ) {
		return;
	}
	R_SofiaTexPool_WaitBatch();
	pthread_mutex_lock( &g_poolMutex );
	SofiaTexPool_ClearSlotsLocked();
	pthread_mutex_unlock( &g_poolMutex );
}

void R_SofiaTexPool_Shutdown( void ) {
	int i;
	if ( !g_poolStarted ) {
		return;
	}
	pthread_mutex_lock( &g_poolMutex );
	g_poolRunning = 0;
	pthread_cond_broadcast( &g_jobCond );
	pthread_mutex_unlock( &g_poolMutex );

	for ( i = 0; i < g_numWorkers; i++ ) {
		pthread_join( g_workers[i], NULL );
	}
	g_numWorkers = 0;
	g_poolStarted = 0;

	pthread_mutex_lock( &g_poolMutex );
	SofiaTexPool_ClearSlotsLocked();
	pthread_mutex_unlock( &g_poolMutex );
}

#else

void R_SofiaTexPool_BeginWorldLoad( void ) {}
void R_SofiaTexPool_EnqueueFile( const char *name ) { (void)name; }
void R_SofiaTexPool_WaitBatch( void ) {}
qboolean R_SofiaTexPool_TryConsume( const char *name, byte **outPic, int *outW, int *outH ) {
	(void)name;
	(void)outPic;
	(void)outW;
	(void)outH;
	return qfalse;
}
void R_SofiaTexPool_EndWorldLoad( void ) {}
void R_SofiaTexPool_Shutdown( void ) {}

#endif
