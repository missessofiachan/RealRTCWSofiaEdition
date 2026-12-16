#include <assert.h>
#include <stdio.h>

#include "../code/sofia/client/cl_sofia_subtick_math.h"

static void test_trigger_flush_edges( void ) {
	assert( SofiaSubtick_ShouldTriggerFlush( 1, 0, 0, 0 ) == 1 );
	assert( SofiaSubtick_ShouldTriggerFlush( 0, 1, 0, 0 ) == 1 );
	assert( SofiaSubtick_ShouldTriggerFlush( 1, 1, 0, 0 ) == 0 );
	assert( SofiaSubtick_ShouldTriggerFlush( 0, 0, 0, 0 ) == 0 );
	assert( SofiaSubtick_ShouldTriggerFlush( 0, 0, 1, 0 ) == 1 );
	assert( SofiaSubtick_ShouldTriggerFlush( 0, 0, 1, 1 ) == 0 );
	assert( SofiaSubtick_ShouldTriggerFlush( 0, 0, 0, 1 ) == 0 );
}

static void test_can_flush_rate_limit_and_expiry( void ) {
	int lastFlush = 100;

	/* Ready to flush */
	assert( SofiaSubtick_CanFlushNow( 105, 104, &lastFlush, 10, 10, 4, 50 ) == 1 );

	/* Rate limited within 4ms */
	assert( SofiaSubtick_CanFlushNow( 102, 101, &lastFlush, 10, 10, 4, 50 ) == 0 );

	/* Already sent in normal packet */
	assert( SofiaSubtick_CanFlushNow( 105, 104, &lastFlush, 11, 10, 4, 50 ) == -1 );

	/* Expired past 50ms max age */
	assert( SofiaSubtick_CanFlushNow( 160, 104, &lastFlush, 10, 10, 4, 50 ) == -1 );

	/* Backward clock jump resets lastFlushTime and allows flush */
	lastFlush = 500;
	assert( SofiaSubtick_CanFlushNow( 200, 199, &lastFlush, 10, 10, 4, 50 ) == 1 );
	assert( lastFlush == 196 );
}

int main( void ) {
	test_trigger_flush_edges();
	test_can_flush_rate_limit_and_expiry();
	printf( "ALL SUBTICK TESTS PASSED\n" );
	return 0;
}
