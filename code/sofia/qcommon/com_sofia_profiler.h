#ifndef COM_SOFIA_PROFILER_H
#define COM_SOFIA_PROFILER_H

#include "../../qcommon/q_shared.h"
#include "com_sofia_profiler_math.h"

void Com_SofiaProfiler_Init( void );
void Com_SofiaProfiler_Shutdown( void );
qboolean Com_SofiaProfiler_IsEnabled( void );
int64_t Com_SofiaProfiler_NowNs( void );
void Com_SofiaProfiler_BeginFrame( void );
void Com_SofiaProfiler_EndFrame( int frameNumber );
void Com_SofiaProfiler_BeginZone( sofiaProfZone_t zone );
void Com_SofiaProfiler_EndZone( sofiaProfZone_t zone );
void Com_SofiaProfiler_RecordGpuNs( int64_t gpuNs );
void Com_SofiaProfiler_RecordStorageRead( uint32_t durationUs, uint32_t bytes, qboolean fromPk3, const char *filename );

#define SOFIA_PROF_BEGIN( z ) Com_SofiaProfiler_BeginZone( z )
#define SOFIA_PROF_END( z ) Com_SofiaProfiler_EndZone( z )

#endif /* COM_SOFIA_PROFILER_H */
