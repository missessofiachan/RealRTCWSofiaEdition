#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../code/sofia/qcommon/fs_sofia_pk3cache_math.h"
#include "../code/sofia/renderer/tr_sofia_vbo_math.h"

int main( void ) {
	/* 1. pk3cache v2 header validation */
	assert( SofiaPK3_ValidateHeader( SOFIA_PK3CACHE_MAGIC, SOFIA_PK3CACHE_VER, 10u, 4096u ) == 1 );
	assert( SofiaPK3_ValidateHeader( 0x12345678u, SOFIA_PK3CACHE_VER, 10u, 4096u ) == 0 );
	assert( SofiaPK3_ValidateHeader( SOFIA_PK3CACHE_MAGIC, 1u, 10u, 4096u ) == 0 );
	assert( SofiaPK3_ValidateHeader( SOFIA_PK3CACHE_MAGIC, SOFIA_PK3CACHE_VER, 5000u, 4096u ) == 0 );

	/* 2. FNV-1a payload integrity check & corruption detection */
	{
		const char *names = "maps/escape1.bsp\0sound/weapons/mp40.wav\0";
		uint32_t h1 = SofiaPK3_Fnv1aUpdate( SofiaPK3_Fnv1aInit(), names, 39 );
		uint32_t h2 = SofiaPK3_Fnv1aUpdate( SofiaPK3_Fnv1aInit(), names, 39 );
		uint32_t hBad = SofiaPK3_Fnv1aUpdate( SofiaPK3_Fnv1aInit(), "maps/escape2.bsp", 16 );
		assert( h1 == h2 );
		assert( h1 != hBad );
	}

	/* 3. VBO hash table sizing & pointer hashing */
	assert( SofiaVBO_NextPow2( 1 ) == 16 );
	assert( SofiaVBO_NextPow2( 17 ) == 32 );
	assert( SofiaVBO_NextPow2( 1000 ) == 1024 );
	assert( SofiaVBO_HashPtr( 0x1000u ) != SofiaVBO_HashPtr( 0x1040u ) );

	printf( "ALL PK3CACHE & VBO MATH TESTS PASSED\n" );
	return 0;
}
