#include <assert.h>
#include <math.h>
#include <stdio.h>
#include "../code/sofia/client/snd_sofia_acoustics_math.h"

static void test_air_absorption( void ) {
	float nearHF = SofiaAudio_AirAbsorptionGainHF( 150.0f, 300.0f, 2000.0f, 0.45f );
	float midHF = SofiaAudio_AirAbsorptionGainHF( 1150.0f, 300.0f, 2000.0f, 0.45f );
	float farHF = SofiaAudio_AirAbsorptionGainHF( 3000.0f, 300.0f, 2000.0f, 0.45f );
	float nanHF = SofiaAudio_AirAbsorptionGainHF( NAN, 300.0f, 2000.0f, 0.45f );

	assert( fabsf( nearHF - 1.0f ) < 0.0001f );
	assert( midHF < nearHF && midHF > farHF );
	assert( fabsf( farHF - 0.45f ) < 0.0001f );
	assert( fabsf( nanHF - 1.0f ) < 0.0001f );
}

static void test_diffraction( void ) {
	const float src[3] = { 0.0f, 0.0f, 0.0f };
	const float probes[4][3] = {
		{ 200.0f, 0.0f, 0.0f }, /* right open */
		{ -200.0f, 0.0f, 0.0f }, /* left blocked */
		{ 0.0f, 0.0f, 24.0f },
		{ 0.0f, 0.0f, -24.0f } };
	const float rightOpen[4] = { 1.0f, 0.0f, 0.0f, 0.0f };
	const float allBlocked[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
	float off[3];

	/* Unblocked center => zero shift */
	SofiaAudio_CalcDiffractionOffset( src, 0, probes, rightOpen, 96.0f, off );
	assert( fabsf( off[0] ) < 0.0001f && fabsf( off[1] ) < 0.0001f );

	/* Blocked center + right open => clamped to maxShift (96u) along +X */
	SofiaAudio_CalcDiffractionOffset( src, 1, probes, rightOpen, 96.0f, off );
	assert( fabsf( off[0] - 96.0f ) < 0.01f );
	assert( fabsf( off[1] ) < 0.001f );

	/* Fully sealed room => zero shift */
	SofiaAudio_CalcDiffractionOffset( src, 1, probes, allBlocked, 96.0f, off );
	assert( fabsf( off[0] ) < 0.0001f );
}

static void test_micro_variation( void ) {
	float p, g;
	uint32_t i;

	/* Locked roles and loops must stay strictly 1.0 */
	SofiaAudio_MicroVariation( SOFIA_SND_ROLE_LOCKED, 0, 12345u, 1.0f, &p, &g );
	assert( p == 1.0f && g == 1.0f );
	SofiaAudio_MicroVariation( SOFIA_SND_ROLE_GUNFIRE, 1, 12345u, 1.0f, &p, &g );
	assert( p == 1.0f && g == 1.0f );

	/* Gunfire stays within strict tight bounds */
	for ( i = 0; i < 64; i++ ) {
		SofiaAudio_MicroVariation( SOFIA_SND_ROLE_GUNFIRE, 0, i * 97u, 1.0f, &p, &g );
		assert( p >= 0.974f && p <= 1.026f );
		assert( g >= 0.959f && g <= 1.041f );
	}
}

static void test_radius_and_concussion( void ) {
	sofiaConcussionState_t st;
	float g, hf;

	assert( SofiaAudio_SourceRadiusQuake( SOFIA_SND_ROLE_GUNFIRE, 0 ) == 0.0f );
	assert( SofiaAudio_SourceRadiusQuake( SOFIA_SND_ROLE_AMBIENT, 1 ) > 0.0f );
	assert( SofiaAudio_SourceRadiusQuake( SOFIA_SND_ROLE_EXPLOSION, 0 ) > 100.0f );

	SofiaAudio_ConcussionReset( &st );
	SofiaAudio_ConcussionTrigger( &st, 64.0f, 384.0f, 1.0f );
	assert( st.intensity > 0.5f && st.intensity <= 1.0f );

	/* Non-blast sounds duck; explosions and locked UI/voice do not */
	SofiaAudio_ConcussionModulators( &st, SOFIA_SND_ROLE_FOLEY, &g, &hf );
	assert( g < 0.9f && hf < 0.8f );
	SofiaAudio_ConcussionModulators( &st, SOFIA_SND_ROLE_EXPLOSION, &g, &hf );
	assert( g == 1.0f && hf == 1.0f );
	SofiaAudio_ConcussionModulators( &st, SOFIA_SND_ROLE_LOCKED, &g, &hf );
	assert( g == 1.0f && hf == 1.0f );

	/* Recovers smoothly toward zero */
	for ( int step = 0; step < 80; step++ ) {
		SofiaAudio_ConcussionStep( &st, 0.1f );
	}
	assert( st.intensity == 0.0f );
}

int main( void ) {
	assert( SofiaAudio_SourceAudibility( 1.0f, 64.0f, 256.0f, 1.0f ) == 1.0f );
	assert( fabsf( SofiaAudio_SourceAudibility( 1.0f, 512.0f, 256.0f, 1.0f ) - 0.5f ) < 0.0001f );
	assert( SofiaAudio_SourceAudibility( 0.5f, 1000.0f, 256.0f, 0.0f ) == 0.5f );
	test_air_absorption();
	test_diffraction();
	test_micro_variation();
	test_radius_and_concussion();
	printf( "ALL ACOUSTICS TESTS PASSED\n" );
	return 0;
}
