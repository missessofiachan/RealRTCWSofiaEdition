#ifndef TR_SOFIA_SYNC_H
#define TR_SOFIA_SYNC_H

#include <stdint.h>

void    R_SofiaSync_Init( void );
void    R_SofiaSync_Shutdown( void );

/* Call immediately after SDL_GL_SwapWindow() */
void    R_SofiaSync_InsertPostSwapFence( void );

/*
 * Wait until at most maxQueuedFrames remain in flight (0 = depth 0, 1 = depth 1).
 * Returns nanoseconds spent waiting on the fence.
 */
int64_t R_SofiaSync_WaitQueue( int maxQueuedFrames );

/* Last observed GPU completion delta in nanoseconds (0 if unavailable) */
int64_t R_SofiaSync_GetLastGpuFrameNs( void );
void    R_SofiaSync_SetRefreshHz( double hz );
double  R_SofiaSync_GetRefreshHz( void );

#endif /* TR_SOFIA_SYNC_H */
