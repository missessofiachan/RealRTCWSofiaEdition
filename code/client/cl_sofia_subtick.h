#ifndef CL_SOFIA_SUBTICK_H
#define CL_SOFIA_SUBTICK_H

void CL_SofiaSubtickInit( void );
qboolean CL_SofiaSubtickBypassFilter( void );
void CL_SofiaSubtickTrackAttack( int buttons );
qboolean CL_SofiaSubtickShouldFlushPacket( void );

#endif
