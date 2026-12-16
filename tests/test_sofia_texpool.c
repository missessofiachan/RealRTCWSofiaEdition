#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../code/sofia/renderer/tr_sofia_texpool_math.h"

static void test_worker_count_and_caps( void ) {
	assert( SofiaTexPool_CalcWorkerCount( 1 ) == 2 );
	assert( SofiaTexPool_CalcWorkerCount( 2 ) == 2 );
	assert( SofiaTexPool_CalcWorkerCount( 4 ) == 3 );
	assert( SofiaTexPool_CalcWorkerCount( 16 ) == 6 );

	assert( SofiaTexPool_HashName( "textures/Wall.TGA" ) == SofiaTexPool_HashName( "TEXTURES/wall.tga" ) );
	assert( SofiaTexPool_CanAcceptBytes( 60u * 1024u * 1024u, 4u * 1024u * 1024u, SOFIA_TEXPOOL_MAX_INFLIGHT_BYTES ) == 1 );
	assert( SofiaTexPool_CanAcceptBytes( 60u * 1024u * 1024u, 8u * 1024u * 1024u, SOFIA_TEXPOOL_MAX_INFLIGHT_BYTES ) == 0 );
}

static void test_tga_decode_uncompressed_and_rle( void ) {
	/* 2x1 uncompressed 24-bit BGR TGA (bottom-up) */
	uint8_t raw24[18 + 6] = { 0 };
	uint8_t *rgba = NULL;
	int w = 0, h = 0;

	raw24[2] = 2; /* uncompressed true-color */
	raw24[12] = 2;
	raw24[14] = 1;
	raw24[16] = 24;
	/* Pixel 0: B=10, G=20, R=30 */
	raw24[18] = 10;
	raw24[19] = 20;
	raw24[20] = 30;
	/* Pixel 1: B=40, G=50, R=60 */
	raw24[21] = 40;
	raw24[22] = 50;
	raw24[23] = 60;

	assert( SofiaTex_DecodeTGA( raw24, sizeof( raw24 ), &rgba, &w, &h ) == 0 );
	assert( w == 2 && h == 1 && rgba != NULL );
	assert( rgba[0] == 30 && rgba[1] == 20 && rgba[2] == 10 && rgba[3] == 255 );
	assert( rgba[4] == 60 && rgba[5] == 50 && rgba[6] == 40 && rgba[7] == 255 );
	free( rgba );

	/* 2x1 RLE 32-bit BGRA TGA (2 identical pixels) */
	{
		uint8_t rawRle[18 + 5] = { 0 };
		rawRle[2] = 10; /* RLE true-color */
		rawRle[12] = 2;
		rawRle[14] = 1;
		rawRle[16] = 32;
		rawRle[18] = 0x81; /* RLE count = 2 */
		rawRle[19] = 11;
		rawRle[20] = 22;
		rawRle[21] = 33;
		rawRle[22] = 44;

		rgba = NULL;
		assert( SofiaTex_DecodeTGA( rawRle, sizeof( rawRle ), &rgba, &w, &h ) == 0 );
		assert( w == 2 && h == 1 && rgba != NULL );
		assert( rgba[0] == 33 && rgba[1] == 22 && rgba[2] == 11 && rgba[3] == 44 );
		assert( rgba[4] == 33 && rgba[5] == 22 && rgba[6] == 11 && rgba[7] == 44 );
		free( rgba );
	}

	/* Truncated / corrupt TGA */
	assert( SofiaTex_DecodeTGA( raw24, 10, &rgba, &w, &h ) < 0 );
	assert( SofiaTex_DecodeTGA( raw24, sizeof( raw24 ) - 2, &rgba, &w, &h ) < 0 );
}

int main( void ) {
	test_worker_count_and_caps();
	test_tga_decode_uncompressed_and_rle();
	printf( "ALL TEXPOOL TESTS PASSED\n" );
	return 0;
}
