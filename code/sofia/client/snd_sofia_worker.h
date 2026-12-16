#ifndef SND_SOFIA_WORKER_H
#define SND_SOFIA_WORKER_H

#include "snd_sofia_worker_math.h"

void S_SofiaAcousticsWorker_Init( void );
void S_SofiaAcousticsWorker_Shutdown( void );
void S_SofiaAcousticsWorker_Pause( void );
void S_SofiaAcousticsWorker_Resume( void );
uint32_t S_SofiaAcousticsWorker_GetMapGen( void );
qboolean S_SofiaAcousticsWorker_TrySubmit( const sofiaAcousticJobPacket_t *job );
qboolean S_SofiaAcousticsWorker_TryConsume( sofiaAcousticResultPacket_t *outResult );

#endif /* SND_SOFIA_WORKER_H */
