#include "client.h"
#include "cl_sofia_subtick.h"

static cvar_t *cl_subtickAim = NULL;
static qboolean cl_subtickFireEdge = qfalse;

void CL_SofiaSubtickInit( void ) {
	cl_subtickAim = Cvar_Get( "cl_subtickAim", "0", CVAR_ARCHIVE );
}

qboolean CL_SofiaSubtickBypassFilter( void ) {
	return ( cl_subtickAim && cl_subtickAim->integer ) ? qtrue : qfalse;
}

void CL_SofiaSubtickTrackAttack( int buttons ) {
	static int prevAttack = 0;
	int curAttack;

	if ( !cl_subtickAim || !cl_subtickAim->integer ) {
		prevAttack = ( buttons & BUTTON_ATTACK ) ? 1 : 0;
		return;
	}

	curAttack = ( buttons & BUTTON_ATTACK ) ? 1 : 0;
	if ( curAttack && !prevAttack ) {
		cl_subtickFireEdge = qtrue;
	}
	prevAttack = curAttack;
}

qboolean CL_SofiaSubtickShouldFlushPacket( void ) {
	if ( cl_subtickAim && cl_subtickAim->integer && cl_subtickFireEdge ) {
		cl_subtickFireEdge = qfalse;
		return qtrue;
	}
	return qfalse;
}
