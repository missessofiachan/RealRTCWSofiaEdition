#include "client.h"
#include "cl_sofia_subtick.h"
#include "cl_sofia_subtick_math.h"

#define SOFIA_SUBTICK_MIN_FLUSH_MS 4
#define SOFIA_SUBTICK_MAX_AGE_MS 50

#ifndef WBUTTON_ATTACK2
#define WBUTTON_ATTACK2 1
#endif
#ifndef WBUTTON_ZOOM
#define WBUTTON_ZOOM 2
#endif
#define SOFIA_SUBTICK_WBUTTON_MASK ( WBUTTON_ATTACK2 | WBUTTON_ZOOM )

static cvar_t *cl_subtickAim = NULL;
static qboolean cl_subtickFlushPending = qfalse;
static int cl_subtickPendingTime = 0;
static int cl_subtickPendingSeq = 0;
static int cl_subtickPrevAttack = 0;
static int cl_subtickPrevWButtons = 0;
static int cl_subtickLastFlushTime = -1000;

static qboolean CL_SofiaSubtickIsActive( void ) {
	if ( !cl_subtickAim || !cl_subtickAim->integer ) {
		return qfalse;
	}
	if ( clc.state != CA_ACTIVE || clc.demoplaying || Key_GetCatcher() != 0 ) {
		return qfalse;
	}
	if ( cl_weaponWheelActive && cl_weaponWheelActive->integer ) {
		return qfalse;
	}
	return qtrue;
}

void CL_SofiaSubtickReset( void ) {
	cl_subtickFlushPending = qfalse;
	cl_subtickPendingTime = 0;
	cl_subtickPendingSeq = 0;
	cl_subtickPrevAttack = 0;
	cl_subtickPrevWButtons = 0;
	cl_subtickLastFlushTime = -1000;
}

void CL_SofiaSubtickInit( void ) {
	cl_subtickAim = Cvar_Get( "cl_subtickAim", "0", CVAR_ARCHIVE );
	CL_SofiaSubtickReset();
}

qboolean CL_SofiaSubtickBypassFilter( void ) {
	return ( cl_subtickAim && cl_subtickAim->integer ) ? qtrue : qfalse;
}

qboolean CL_SofiaSubtickShouldSplitClick( void ) {
	return CL_SofiaSubtickIsActive();
}

void CL_SofiaSubtickTrackButtons( int buttons, int wbuttons ) {
	int curAttack = ( buttons & BUTTON_ATTACK ) ? 1 : 0;
	int curW = wbuttons & SOFIA_SUBTICK_WBUTTON_MASK;

	if ( !CL_SofiaSubtickIsActive() ) {
		cl_subtickFlushPending = qfalse;
		cl_subtickPrevAttack = curAttack;
		cl_subtickPrevWButtons = curW;
		return;
	}

	/* Flush primary press/release (shot + cooked-grenade throw) and alt-fire/zoom press */
	if ( SofiaSubtick_ShouldTriggerFlush( curAttack, cl_subtickPrevAttack, curW, cl_subtickPrevWButtons ) ) {
		cl_subtickFlushPending = qtrue;
		cl_subtickPendingTime = cls.realtime;
		cl_subtickPendingSeq = clc.netchan.outgoingSequence;
	}

	cl_subtickPrevAttack = curAttack;
	cl_subtickPrevWButtons = curW;
}

void CL_SofiaSubtickTrackAttack( int buttons ) {
	CL_SofiaSubtickTrackButtons( buttons, 0 );
}

qboolean CL_SofiaSubtickShouldFlushPacket( void ) {
	int status;

	if ( !cl_subtickFlushPending ) {
		return qfalse;
	}
	if ( !CL_SofiaSubtickIsActive() ) {
		cl_subtickFlushPending = qfalse;
		return qfalse;
	}

	status = SofiaSubtick_CanFlushNow(
		cls.realtime,
		cl_subtickPendingTime,
		&cl_subtickLastFlushTime,
		clc.netchan.outgoingSequence,
		cl_subtickPendingSeq,
		SOFIA_SUBTICK_MIN_FLUSH_MS,
		SOFIA_SUBTICK_MAX_AGE_MS );

	if ( status < 0 ) {
		cl_subtickFlushPending = qfalse;
		return qfalse;
	}
	if ( status == 0 ) {
		return qfalse;
	}

	cl_subtickFlushPending = qfalse;
	cl_subtickLastFlushTime = cls.realtime;
	return qtrue;
}
