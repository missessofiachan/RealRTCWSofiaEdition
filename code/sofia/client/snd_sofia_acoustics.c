#ifdef USE_OPENAL

#include "../../client/client.h"
#include "../../client/snd_local.h"
#include "../../client/qal.h"
#include "snd_sofia_acoustics.h"
#include "snd_sofia_worker.h"

#ifndef ALC_OUTPUT_LIMITER_SOFT
#define ALC_OUTPUT_LIMITER_SOFT 0x199A
#endif

#ifndef AL_SOURCE_RADIUS
#define AL_SOURCE_RADIUS 0x1031
#endif

#define SOFIA_ACOUSTICS_MAX_SLOTS 256
#define SOFIA_AIR_START_DIST 300.0f
#define SOFIA_AIR_MAX_DIST 2000.0f
#define SOFIA_AIR_MIN_GAINHF 0.45f
#define SOFIA_DIFFRACT_MAX_SHIFT 96.0f
#define SOFIA_DIFFRACT_TAU 0.10f
#define SOFIA_BLAST_RADIUS 384.0f

static cvar_t *s_sofiaAirAbsorption = NULL;
static cvar_t *s_sofiaDiffraction = NULL;
static cvar_t *s_sofiaMicroVar = NULL;
static cvar_t *s_sofiaSourceRadius = NULL;
static cvar_t *s_sofiaLimiter = NULL;
static cvar_t *s_sofiaBlastDuck = NULL;

static qboolean g_hasSourceRadius = qfalse;
static qboolean g_hasOutputLimiter = qfalse;
static uint32_t g_triggerCounter = 1u;
static sofiaConcussionState_t g_concussion;
static vec3_t g_diffractOffset[SOFIA_ACOUSTICS_MAX_SLOTS];
static float g_lastSourceRadius[SOFIA_ACOUSTICS_MAX_SLOTS];
static qboolean g_hasLastSourceRadius[SOFIA_ACOUSTICS_MAX_SLOTS];

static qboolean SofiaAcoustics_StrContainsI( const char *haystack, const char *needle ) {
	if ( !haystack || !needle || !*needle ) {
		return qfalse;
	}
	return ( Q_stristr( haystack, needle ) != NULL ) ? qtrue : qfalse;
}

static void SofiaAcoustics_RegisterCvars( void ) {
	if ( !s_sofiaAirAbsorption ) {
		s_sofiaAirAbsorption = Cvar_Get( "s_sofiaAirAbsorption", "1", CVAR_ARCHIVE );
		s_sofiaDiffraction = Cvar_Get( "s_sofiaDiffraction", "1", CVAR_ARCHIVE );
		s_sofiaMicroVar = Cvar_Get( "s_sofiaMicroVar", "1", CVAR_ARCHIVE );
		s_sofiaSourceRadius = Cvar_Get( "s_sofiaSourceRadius", "1", CVAR_ARCHIVE );
		s_sofiaLimiter = Cvar_Get( "s_sofiaLimiter", "1", CVAR_ARCHIVE );
		s_sofiaBlastDuck = Cvar_Get( "s_sofiaBlastDuck", "1", CVAR_ARCHIVE );
	}
}

int S_SofiaAcoustics_AppendContextAttribs( void *alcDevice, int *attribs, int count, int maxCount ) {
	ALCdevice *dev = (ALCdevice *)alcDevice;
	SofiaAcoustics_RegisterCvars();

	g_hasOutputLimiter = qfalse;
	if ( dev && qalcIsExtensionPresent &&
		 qalcIsExtensionPresent( dev, "ALC_SOFT_output_limiter" ) ) {
		g_hasOutputLimiter = qtrue;
		if ( s_sofiaLimiter && s_sofiaLimiter->integer && attribs && ( count + 2 < maxCount ) ) {
			attribs[count++] = ALC_OUTPUT_LIMITER_SOFT;
			attribs[count++] = ALC_TRUE;
		}
	}
	return count;
}

void S_SofiaAcoustics_Init( void *alcDevice ) {
	(void)alcDevice;
	SofiaAcoustics_RegisterCvars();

	g_hasSourceRadius = ( qalIsExtensionPresent &&
						  qalIsExtensionPresent( "AL_SOFT_source_radius" ) )
							? qtrue
							: qfalse;
	S_SofiaAcoustics_ResetSession();
	S_SofiaAcousticsWorker_Init();

	Com_Printf( "Sofia Acoustics: air=%d diffract=%d microvar=%.2f radius=%s limiter=%s blastDuck=%.2f\n",
				s_sofiaAirAbsorption->integer,
				s_sofiaDiffraction->integer,
				s_sofiaMicroVar->value,
				g_hasSourceRadius ? "AL_SOFT_source_radius" : "off",
				g_hasOutputLimiter ? "ALC_SOFT_output_limiter" : "off",
				s_sofiaBlastDuck->value );
}

void S_SofiaAcoustics_ResetSession( void ) {
	SofiaAudio_ConcussionReset( &g_concussion );
	Com_Memset( g_diffractOffset, 0, sizeof( g_diffractOffset ) );
	Com_Memset( g_lastSourceRadius, 0, sizeof( g_lastSourceRadius ) );
	Com_Memset( g_hasLastSourceRadius, 0, sizeof( g_hasLastSourceRadius ) );
}

void S_SofiaAcoustics_Shutdown( void ) {
	S_SofiaAcousticsWorker_Shutdown();
	S_SofiaAcoustics_ResetSession();
	g_hasSourceRadius = qfalse;
	g_hasOutputLimiter = qfalse;
}

void S_SofiaAcoustics_Frame( float dt ) {
	if ( clc.state != CA_ACTIVE ) {
		SofiaAudio_ConcussionReset( &g_concussion );
		return;
	}
	SofiaAudio_ConcussionStep( &g_concussion, dt );
}

sofiaSoundRole_t S_SofiaAcoustics_ClassifySound( const char *soundName, qboolean is2D, qboolean isLooping ) {
	if ( is2D || !soundName || !*soundName ) {
		return SOFIA_SND_ROLE_LOCKED;
	}

	/* Spatialized dialogue / AI callouts: pitch-locked, triggers ambient mix-bus ducking */
	if ( SofiaAcoustics_StrContainsI( soundName, "sound/vo/" ) ||
		 SofiaAcoustics_StrContainsI( soundName, "sound/voice" ) ||
		 SofiaAcoustics_StrContainsI( soundName, "sound/chat" ) ||
		 SofiaAcoustics_StrContainsI( soundName, "sound/npc" ) ) {
		return SOFIA_SND_ROLE_VOICE;
	}

	/* Strict pitch-lock for music, UI, and cutscenes */
	if ( SofiaAcoustics_StrContainsI( soundName, "music/" ) ||
		 SofiaAcoustics_StrContainsI( soundName, "sound/misc/menu" ) ||
		 SofiaAcoustics_StrContainsI( soundName, "cinematic" ) ) {
		return SOFIA_SND_ROLE_LOCKED;
	}

	if ( SofiaAcoustics_StrContainsI( soundName, "explode" ) ||
		 SofiaAcoustics_StrContainsI( soundName, "explos" ) ||
		 SofiaAcoustics_StrContainsI( soundName, "grenade/gren" ) ||
		 SofiaAcoustics_StrContainsI( soundName, "dynamite" ) ||
		 SofiaAcoustics_StrContainsI( soundName, "panzer" ) ) {
		return SOFIA_SND_ROLE_EXPLOSION;
	}

	if ( isLooping &&
		 ( SofiaAcoustics_StrContainsI( soundName, "sound/world/" ) ||
		   SofiaAcoustics_StrContainsI( soundName, "ambien" ) ||
		   SofiaAcoustics_StrContainsI( soundName, "fire" ) ||
		   SofiaAcoustics_StrContainsI( soundName, "water" ) ||
		   SofiaAcoustics_StrContainsI( soundName, "machin" ) ||
		   SofiaAcoustics_StrContainsI( soundName, "wind" ) ) ) {
		return SOFIA_SND_ROLE_AMBIENT;
	}

	if ( SofiaAcoustics_StrContainsI( soundName, "sound/weapons/" ) ) {
		if ( SofiaAcoustics_StrContainsI( soundName, "reload" ) ||
			 SofiaAcoustics_StrContainsI( soundName, "clip" ) ||
			 SofiaAcoustics_StrContainsI( soundName, "brass" ) ||
			 SofiaAcoustics_StrContainsI( soundName, "shell" ) ) {
			return SOFIA_SND_ROLE_FOLEY;
		}
		return SOFIA_SND_ROLE_GUNFIRE;
	}

	if ( SofiaAcoustics_StrContainsI( soundName, "impact" ) ||
		 SofiaAcoustics_StrContainsI( soundName, "ricochet" ) ||
		 SofiaAcoustics_StrContainsI( soundName, "bullet" ) ) {
		return SOFIA_SND_ROLE_IMPACT;
	}

	if ( SofiaAcoustics_StrContainsI( soundName, "footsteps" ) ||
		 SofiaAcoustics_StrContainsI( soundName, "step" ) ||
		 SofiaAcoustics_StrContainsI( soundName, "debris" ) ) {
		return SOFIA_SND_ROLE_FOLEY;
	}

	return SOFIA_SND_ROLE_LOCKED;
}

void S_SofiaAcoustics_OnSourceStart(
	int srcSlot,
	unsigned int alSource,
	sofiaSoundRole_t role,
	qboolean is2D,
	qboolean isLooping,
	const vec3_t srcOrigin,
	const vec3_t listenerOrigin,
	float coordScale,
	float *inOutPitch,
	float *inOutGain ) {
	float pitchMult = 1.0f;
	float gainMult = 1.0f;

	if ( srcSlot >= 0 && srcSlot < SOFIA_ACOUSTICS_MAX_SLOTS ) {
		VectorClear( g_diffractOffset[srcSlot] );
	}

	/* 1. Anti-repetition micro-variation */
	if ( !is2D && s_sofiaMicroVar && s_sofiaMicroVar->value > 0.0f ) {
		uint32_t seed = ( g_triggerCounter++ * 2654435761u ) ^ (uint32_t)( srcSlot + 17 );
		SofiaAudio_MicroVariation( role, isLooping ? 1 : 0, seed, s_sofiaMicroVar->value, &pitchMult, &gainMult );
		if ( inOutPitch ) *inOutPitch *= pitchMult;
		if ( inOutGain ) *inOutGain *= gainMult;
	}

	/* 2. Volumetric source radius (AL_SOFT_source_radius) */
	if ( g_hasSourceRadius && alSource != 0 && qalSourcef ) {
		float radius = 0.0f;
		if ( !is2D && s_sofiaSourceRadius && s_sofiaSourceRadius->integer ) {
			radius = SofiaAudio_SourceRadiusQuake( role, isLooping ? 1 : 0 ) *
					 ( coordScale > 0.0f ? coordScale : 1.0f );
		}
		if ( srcSlot < 0 || srcSlot >= SOFIA_ACOUSTICS_MAX_SLOTS ||
			 !g_hasLastSourceRadius[srcSlot] ||
			 fabsf( radius - g_lastSourceRadius[srcSlot] ) > 0.001f ) {
			qalSourcef( (ALuint)alSource, AL_SOURCE_RADIUS, radius );
			if ( srcSlot >= 0 && srcSlot < SOFIA_ACOUSTICS_MAX_SLOTS ) {
				g_lastSourceRadius[srcSlot] = radius;
				g_hasLastSourceRadius[srcSlot] = qtrue;
			}
		}
	}

	/* 3. Nearby explosion concussion ducking & priority mix-bus ducking */
	if ( !is2D && s_sofiaBlastDuck && s_sofiaBlastDuck->value > 0.0f &&
		 srcOrigin && listenerOrigin ) {
		float dist = VectorDistance( srcOrigin, listenerOrigin );
		if ( role == SOFIA_SND_ROLE_EXPLOSION ) {
			SofiaAudio_ConcussionTrigger( &g_concussion, dist, SOFIA_BLAST_RADIUS, s_sofiaBlastDuck->value );
			SofiaAudio_MixDuckTrigger( &g_concussion, dist, SOFIA_BLAST_RADIUS * 1.5f, 0.85f );
		} else if ( role == SOFIA_SND_ROLE_VOICE && !isLooping ) {
			/* Nearby officer/AI voice callouts dip ambient loops by ~3-5 dB */
			SofiaAudio_MixDuckTrigger( &g_concussion, dist, 640.0f, 0.65f );
		}
	}
}

void S_SofiaAcoustics_OnSourceStop( int srcSlot, unsigned int alSource ) {
	if ( srcSlot >= 0 && srcSlot < SOFIA_ACOUSTICS_MAX_SLOTS ) {
		VectorClear( g_diffractOffset[srcSlot] );
	}
	if ( g_hasSourceRadius && alSource != 0 && qalSourcef ) {
		if ( srcSlot < 0 || srcSlot >= SOFIA_ACOUSTICS_MAX_SLOTS ||
			 !g_hasLastSourceRadius[srcSlot] ||
			 fabsf( g_lastSourceRadius[srcSlot] ) > 0.001f ) {
			qalSourcef( (ALuint)alSource, AL_SOURCE_RADIUS, 0.0f );
			if ( srcSlot >= 0 && srcSlot < SOFIA_ACOUSTICS_MAX_SLOTS ) {
				g_lastSourceRadius[srcSlot] = 0.0f;
				g_hasLastSourceRadius[srcSlot] = qtrue;
			}
		}
	}
}

void S_SofiaAcoustics_UpdateSourcePosition(
	int srcSlot,
	const vec3_t trueOrigin,
	const sofiaOcclusionProbe_t *probe,
	float dt,
	vec3_t outVirtualOrigin ) {
	float targetOffset[3] = { 0.0f, 0.0f, 0.0f };

	VectorCopy( trueOrigin, outVirtualOrigin );
	if ( srcSlot < 0 || srcSlot >= SOFIA_ACOUSTICS_MAX_SLOTS ) {
		return;
	}

	if ( s_sofiaDiffraction && s_sofiaDiffraction->integer && probe && probe->valid ) {
		SofiaAudio_CalcDiffractionOffset(
			trueOrigin,
			probe->centerBlocked ? 1 : 0,
			probe->probePos,
			probe->probeClear,
			SOFIA_DIFFRACT_MAX_SHIFT,
			targetOffset );
	}

	SofiaAudio_SmoothOffset3( g_diffractOffset[srcSlot], targetOffset, dt, SOFIA_DIFFRACT_TAU );
	VectorAdd( trueOrigin, g_diffractOffset[srcSlot], outVirtualOrigin );
}

void S_SofiaAcoustics_ModulateDirect(
	sofiaSoundRole_t role,
	qboolean is2D,
	float distQuake,
	float occlusionGainHF,
	float *outFinalGainHF,
	float *outConcussionGainMult ) {
	float airHF = 1.0f;
	float blastGain = 1.0f;
	float blastHF = 1.0f;

	if ( !is2D && s_sofiaAirAbsorption && s_sofiaAirAbsorption->integer ) {
		airHF = SofiaAudio_AirAbsorptionGainHF(
			distQuake, SOFIA_AIR_START_DIST, SOFIA_AIR_MAX_DIST, SOFIA_AIR_MIN_GAINHF );
	}

	if ( !is2D && s_sofiaBlastDuck && s_sofiaBlastDuck->value > 0.0f ) {
		SofiaAudio_ConcussionModulators( &g_concussion, role, &blastGain, &blastHF );
	}

	if ( outFinalGainHF ) {
		*outFinalGainHF = SofiaAudio_CombineGainHF( occlusionGainHF, airHF, blastHF );
	}
	if ( outConcussionGainMult ) {
		*outConcussionGainMult = blastGain;
	}
}

#endif /* USE_OPENAL */
