#ifndef CL_SOFIA_LATENCY_H
#define CL_SOFIA_LATENCY_H

#include "../../qcommon/q_shared.h"
#include <stdint.h>

void     CL_SofiaLatency_Init( void );
void     CL_SofiaLatency_Reset( void );
int      CL_SofiaLatency_Mode( void );
qboolean CL_SofiaLatency_UseSpZeroLag( void );
qboolean CL_SofiaLatency_UseLateLatch( void );

void     CL_SofiaLatency_SetDisplayRefreshHz( double refreshHz );

typedef int64_t ( *sofiaFenceWaitFn_t )( int maxQueuedFrames );
void     CL_SofiaLatency_WaitBeforeInput( int targetFps, sofiaFenceWaitFn_t waitFenceFn );
void     CL_SofiaLatency_MarkInputPolled( void );
void     CL_SofiaLatency_MarkPostSwap( int64_t gpuFrameNs );

int64_t  CL_SofiaLatency_WaitRendererFence( int maxQueuedFrames );
int64_t  CL_SofiaLatency_GetRendererGpuFrameNs( void );
double   CL_SofiaLatency_GetTotalEngineMs( void );

void     CL_SofiaPumpSpCmd( void );
qboolean IN_SofiaPeekLateMouseDelta( float *outDx, float *outDy );

#endif /* CL_SOFIA_LATENCY_H */
