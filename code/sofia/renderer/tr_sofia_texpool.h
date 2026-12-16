#ifndef TR_SOFIA_TEXPOOL_H
#define TR_SOFIA_TEXPOOL_H

#include "../../qcommon/q_shared.h"

void R_SofiaTexPool_BeginWorldLoad( void );
void R_SofiaTexPool_EnqueueFile( const char *name );
void R_SofiaTexPool_WaitBatch( void );
qboolean R_SofiaTexPool_TryConsume( const char *name, byte **outPic, int *outW, int *outH );
void R_SofiaTexPool_EndWorldLoad( void );
void R_SofiaTexPool_Shutdown( void );

#endif /* TR_SOFIA_TEXPOOL_H */
