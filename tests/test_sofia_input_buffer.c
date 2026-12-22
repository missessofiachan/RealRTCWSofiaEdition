#include <assert.h>
#include <stdio.h>

#include "../code/sofia/bg_sofia_input_buffer_math.h"

int main( void ) {
	sofiaInputBufferState_t st;
	SofiaInputBuffer_Reset( &st );

	/* Rising-edge recording for jump and semi-auto fire */
	SofiaInputBuffer_Record( &st, 1000, 100, 0, 1, 1, 0, 0, 0, 1, 1, 1, SOFIA_INPUT_BUFFER_WINDOW_MS );
	assert( SofiaInputBuffer_HasActive( st.jumpExpireMs, 1000 ) );
	assert( SofiaInputBuffer_HasActive( st.fireExpireMs, 1000 ) );
	assert( SofiaInputBuffer_HasActive( st.jumpExpireMs, 1120 ) );
	assert( !SofiaInputBuffer_HasActive( st.jumpExpireMs, 1121 ) );

	/* Single-consume semantics */
	assert( SofiaInputBuffer_Consume( &st.jumpExpireMs, 1050 ) == 1 );
	assert( SofiaInputBuffer_Consume( &st.jumpExpireMs, 1050 ) == 0 );

	/* Holding button does not re-buffer after expiration */
	SofiaInputBuffer_Record( &st, 1150, 100, 0, 1, 1, 0, 0, 0, 1, 1, 1, SOFIA_INPUT_BUFFER_WINDOW_MS );
	assert( !SofiaInputBuffer_HasActive( st.jumpExpireMs, 1150 ) );
	assert( !SofiaInputBuffer_HasActive( st.fireExpireMs, 1150 ) );

	/* Reload cancels buffered fire */
	SofiaInputBuffer_Record( &st, 1200, 100, 0, 0, 0, 0, 0, 0, 1, 1, 1, SOFIA_INPUT_BUFFER_WINDOW_MS );
	SofiaInputBuffer_Record( &st, 1210, 100, 0, 0, 1, 0, 0, 0, 1, 1, 1, SOFIA_INPUT_BUFFER_WINDOW_MS );
	assert( SofiaInputBuffer_HasActive( st.fireExpireMs, 1210 ) );
	SofiaInputBuffer_Record( &st, 1220, 100, 0, 0, 0, 0, 1, 0, 1, 1, 1, SOFIA_INPUT_BUFFER_WINDOW_MS );
	assert( !SofiaInputBuffer_HasActive( st.fireExpireMs, 1220 ) );
	assert( SofiaInputBuffer_HasActive( st.reloadExpireMs, 1220 ) );

	/* Weapon switch cancels buffered fire and reload */
	SofiaInputBuffer_Record( &st, 1230, 100, 0, 0, 0, 0, 0, 0, 3, 1, 1, SOFIA_INPUT_BUFFER_WINDOW_MS );
	assert( st.switchWeapon == 3 );
	assert( SofiaInputBuffer_HasActive( st.switchExpireMs, 1230 ) );
	assert( !SofiaInputBuffer_HasActive( st.reloadExpireMs, 1230 ) );
	assert( !SofiaInputBuffer_HasActive( st.fireExpireMs, 1230 ) );

	/* Death / respawn / time-rewind resets state */
	SofiaInputBuffer_Record( &st, 1240, 0, 0, 1, 1, 1, 1, 1, 4, 1, 1, SOFIA_INPUT_BUFFER_WINDOW_MS );
	assert( !SofiaInputBuffer_HasActive( st.switchExpireMs, 1240 ) );
	assert( !SofiaInputBuffer_HasActive( st.jumpExpireMs, 1240 ) );

	SofiaInputBuffer_Record( &st, 1300, 100, 0, 1, 0, 0, 0, 0, 1, 1, 1, SOFIA_INPUT_BUFFER_WINDOW_MS );
	assert( SofiaInputBuffer_HasActive( st.jumpExpireMs, 1300 ) );
	SofiaInputBuffer_Record( &st, 900, 100, 0, 0, 0, 0, 0, 0, 1, 1, 1, SOFIA_INPUT_BUFFER_WINDOW_MS );
	assert( !SofiaInputBuffer_HasActive( st.jumpExpireMs, 900 ) );

	printf( "test_sofia_input_buffer: all tests passed!\n" );
	return 0;
}
