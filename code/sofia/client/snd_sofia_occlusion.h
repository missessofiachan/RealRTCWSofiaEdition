#ifndef SND_SOFIA_OCCLUSION_H
#define SND_SOFIA_OCCLUSION_H

#include "../../client/qal.h"
#include "snd_sofia_acoustics.h"

/* Guard EFX / HRTF constants in case <AL/efx.h> or <AL/alext.h> are not included */
#ifndef AL_DIRECT_FILTER
#define AL_DIRECT_FILTER 0x20005
#endif
#ifndef AL_FILTER_TYPE
#define AL_FILTER_TYPE 0x8001
#endif
#ifndef AL_FILTER_NULL
#define AL_FILTER_NULL 0x0000
#endif
#ifndef AL_FILTER_LOWPASS
#define AL_FILTER_LOWPASS 0x0001
#endif
#ifndef AL_LOWPASS_GAIN
#define AL_LOWPASS_GAIN 0x0001
#endif
#ifndef AL_LOWPASS_GAINHF
#define AL_LOWPASS_GAINHF 0x0002
#endif
#ifndef ALC_HRTF_SOFT
#define ALC_HRTF_SOFT 0x1992
#endif
#ifndef ALC_HRTF_STATUS_SOFT
#define ALC_HRTF_STATUS_SOFT 0x1993
#endif
#ifndef ALC_HRTF_ENABLED_SOFT
#define ALC_HRTF_ENABLED_SOFT 0x0001
#endif
#ifndef ALC_MAX_AUXILIARY_SENDS
#define ALC_MAX_AUXILIARY_SENDS 0x20003
#endif

void S_SofiaOcc_RegisterCvars( void );
qboolean S_SofiaOcc_BuildContextAttrs( ALCdevice *device, ALCint *attrs, int maxAttrs );
void S_SofiaOcc_LogHRTFStatus( ALCdevice *device );

void S_SofiaOcc_Init( ALCdevice *device, int maxSources );
void S_SofiaOcc_Shutdown( void );

qboolean S_SofiaOcc_IsEFXAvailable( void );
qboolean S_SofiaOcc_IsEnabled( void );
qboolean S_SofiaOcc_CheckDisabledTransition( void );

void S_SofiaOcc_BeginFrame( int nowMs );
void S_SofiaOcc_EndFrame( int nowMs );

void S_SofiaOcc_DetachSource( int srcIndex, ALuint alSource );
float S_SofiaOcc_GetCurrentOcclusion( int srcIndex );
qboolean S_SofiaOcc_GetProbe( int srcIndex, sofiaOcclusionProbe_t *outProbe );
float S_SofiaOcc_GetCurrentGainHF( int srcIndex );
void S_SofiaOcc_SetDirectGainHF( int srcIndex, ALuint alSource, float gainHF );

float S_SofiaOcc_OnSourceStart( int srcIndex, ALuint alSource,
                                const vec3_t listenerPos, const vec3_t sourcePos,
                                int sourceEntNum, int listenerEntNum,
                                qboolean isExempt, int inWater, int nowMs );

float S_SofiaOcc_UpdateSource( int srcIndex, ALuint alSource,
                               const vec3_t listenerPos, const vec3_t sourcePos,
                               int sourceEntNum, int listenerEntNum,
                               qboolean isExempt, int inWater,
                               int nowMs, float dt );

#endif /* SND_SOFIA_OCCLUSION_H */
