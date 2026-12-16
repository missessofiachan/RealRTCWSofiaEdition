#ifndef CL_SOFIA_SUBTICK_H
#define CL_SOFIA_SUBTICK_H

void CL_SofiaSubtickInit( void );
void CL_SofiaSubtickReset( void );
qboolean CL_SofiaSubtickBypassFilter( void );
qboolean CL_SofiaSubtickShouldSplitClick( void );
void CL_SofiaSubtickTrackButtons( int buttons, int wbuttons );
void CL_SofiaSubtickTrackAttack( int buttons );
qboolean CL_SofiaSubtickShouldFlushPacket( void );

#endif
