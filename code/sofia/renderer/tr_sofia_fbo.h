#ifndef TR_SOFIA_FBO_H
#define TR_SOFIA_FBO_H

#include "../../qcommon/q_shared.h"

void     R_SofiaFBO_RegisterCvars( void );
void     R_SofiaFBO_Init( int width, int height );
void     R_SofiaFBO_Shutdown( void );
qboolean R_SofiaFBO_IsActive( void );
void     R_SofiaFBO_BeginScene( int width, int height );
void     R_SofiaFBO_EndSceneAndPresent( int width, int height );

#endif /* TR_SOFIA_FBO_H */
