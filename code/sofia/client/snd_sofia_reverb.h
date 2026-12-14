#ifndef SND_SOFIA_REVERB_H
#define SND_SOFIA_REVERB_H

#include "../../client/qal.h"

/* Guard EFX constants in case <AL/efx.h> is not included */
#ifndef AL_AUXILIARY_SEND_FILTER
#define AL_AUXILIARY_SEND_FILTER 0x20006
#endif
#ifndef AL_EFFECT_TYPE
#define AL_EFFECT_TYPE 0x8001
#endif
#ifndef AL_EFFECT_NULL
#define AL_EFFECT_NULL 0x0000
#endif
#ifndef AL_EFFECT_REVERB
#define AL_EFFECT_REVERB 0x0001
#endif
#ifndef AL_EFFECT_EAXREVERB
#define AL_EFFECT_EAXREVERB 0x8000
#endif
#ifndef AL_EFFECTSLOT_EFFECT
#define AL_EFFECTSLOT_EFFECT 0x0001
#endif
#ifndef AL_EFFECTSLOT_GAIN
#define AL_EFFECTSLOT_GAIN 0x0002
#endif
#ifndef AL_EFFECTSLOT_NULL
#define AL_EFFECTSLOT_NULL 0x0000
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

/* EAXREVERB & REVERB property constants */
#ifndef AL_EAXREVERB_DENSITY
#define AL_EAXREVERB_DENSITY 0x0001
#define AL_EAXREVERB_DIFFUSION 0x0002
#define AL_EAXREVERB_GAIN 0x0003
#define AL_EAXREVERB_GAINHF 0x0004
#define AL_EAXREVERB_GAINLF 0x0005
#define AL_EAXREVERB_DECAY_TIME 0x0006
#define AL_EAXREVERB_DECAY_HFRATIO 0x0007
#define AL_EAXREVERB_REFLECTIONS_GAIN 0x0009
#define AL_EAXREVERB_REFLECTIONS_DELAY 0x000A
#define AL_EAXREVERB_LATE_REVERB_GAIN 0x000C
#define AL_EAXREVERB_LATE_REVERB_DELAY 0x000D
#define AL_EAXREVERB_ECHO_DEPTH 0x0010
#define AL_EAXREVERB_MODULATION_DEPTH 0x0012
#define AL_EAXREVERB_AIR_ABSORPTION_GAINHF 0x0013
#define AL_EAXREVERB_ROOM_ROLLOFF_FACTOR 0x0016
#endif

#ifndef AL_REVERB_DENSITY
#define AL_REVERB_DENSITY 0x0001
#define AL_REVERB_DIFFUSION 0x0002
#define AL_REVERB_GAIN 0x0003
#define AL_REVERB_GAINHF 0x0004
#define AL_REVERB_DECAY_TIME 0x0005
#define AL_REVERB_DECAY_HFRATIO 0x0006
#define AL_REVERB_REFLECTIONS_GAIN 0x0007
#define AL_REVERB_REFLECTIONS_DELAY 0x0008
#define AL_REVERB_LATE_REVERB_GAIN 0x0009
#define AL_REVERB_LATE_REVERB_DELAY 0x000A
#define AL_REVERB_AIR_ABSORPTION_GAINHF 0x000B
#define AL_REVERB_ROOM_ROLLOFF_FACTOR 0x000C
#endif

void S_SofiaRev_RegisterCvars( void );
void S_SofiaRev_Init( ALCdevice *device, int maxSources );
void S_SofiaRev_Shutdown( void );

qboolean S_SofiaRev_IsEnabled( void );
qboolean S_SofiaRev_CheckDisabledTransition( void );
void S_SofiaRev_ZeroSlotGain( void );

void S_SofiaRev_UpdateEnvironment( const vec3_t listenerPos, int inWater, int nowMs, float dt );
void S_SofiaRev_DetachSource( int srcIndex, ALuint alSource );
void S_SofiaRev_UpdateSource( int srcIndex, ALuint alSource, float roleWeight, float occlusion );

#endif /* SND_SOFIA_REVERB_H */
