#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "../code/sofia/qcommon/sys_sofia_asyncio.c"

int main( void ) {
	char tmpDir[] = "/tmp/sofia_asyncio_test.XXXXXX";
	char tmpAtomic[128], dstAtomic[128], dstAppend[128], dstTga[128];
	FILE *f;
	char readBuf[128];
	size_t n;

	assert( mkdtemp( tmpDir ) != NULL );
	snprintf( tmpAtomic, sizeof( tmpAtomic ), "%s/atomic.tmp", tmpDir );
	snprintf( dstAtomic, sizeof( dstAtomic ), "%s/atomic.dat", tmpDir );
	snprintf( dstAppend, sizeof( dstAppend ), "%s/append.log", tmpDir );
	snprintf( dstTga, sizeof( dstTga ), "%s/shot.tga", tmpDir );

	/* 1. Atomic write */
	{
		const char *msg = "SOFIA_PK3CACHE_V2";
		char *buf = (char *)malloc( strlen( msg ) );
		assert( buf != NULL );
		memcpy( buf, msg, strlen( msg ) );
		assert( Sys_SofiaAsyncIO_WriteAtomic( buf, strlen( msg ), tmpAtomic, dstAtomic ) == 1 );
	}

	/* 2. Multi-chunk FIFO append */
	{
		const char *c1 = "line1\n";
		const char *c2 = "line2\n";
		char *b1 = (char *)malloc( strlen( c1 ) );
		char *b2 = (char *)malloc( strlen( c2 ) );
		assert( b1 && b2 );
		memcpy( b1, c1, strlen( c1 ) );
		memcpy( b2, c2, strlen( c2 ) );
		assert( Sys_SofiaAsyncIO_AppendFile( b1, strlen( c1 ), dstAppend ) == 1 );
		assert( Sys_SofiaAsyncIO_AppendFile( b2, strlen( c2 ), dstAppend ) == 1 );
	}

	/* 3. Screenshot TGA encode */
	{
		uint8_t *px = (uint8_t *)malloc( 2 * 2 * 3 );
		assert( px != NULL );
		memset( px, 0x7F, 2 * 2 * 3 );
		assert( Sys_SofiaAsyncIO_EncodeScreenshot( px, 2, 2, 3, SOFIA_SCREENSHOT_TGA, dstTga ) == 1 );
	}

	/* 4. FlushAndShutdown drains all jobs */
	Sys_SofiaAsyncIO_FlushAndShutdown();

	/* Verify atomic write + .tmp cleanup */
	assert( access( tmpAtomic, F_OK ) != 0 );
	f = fopen( dstAtomic, "rb" );
	assert( f != NULL );
	n = fread( readBuf, 1, sizeof( readBuf ) - 1, f );
	fclose( f );
	readBuf[n] = '\0';
	assert( strcmp( readBuf, "SOFIA_PK3CACHE_V2" ) == 0 );

	/* Verify FIFO append */
	f = fopen( dstAppend, "rb" );
	assert( f != NULL );
	n = fread( readBuf, 1, sizeof( readBuf ) - 1, f );
	fclose( f );
	readBuf[n] = '\0';
	assert( strcmp( readBuf, "line1\nline2\n" ) == 0 );

	/* Verify TGA file size (18-byte header + 2*2*3 = 30 bytes) */
	f = fopen( dstTga, "rb" );
	assert( f != NULL );
	n = fread( readBuf, 1, sizeof( readBuf ), f );
	fclose( f );
	assert( n == 30 );

	(void)remove( dstAtomic );
	(void)remove( dstAppend );
	(void)remove( dstTga );
	assert( rmdir( tmpDir ) == 0 );

	printf( "ALL ASYNCIO TESTS PASSED\n" );
	return 0;
}
