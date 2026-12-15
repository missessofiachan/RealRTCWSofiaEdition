#include <assert.h>
#include <stdio.h>
#include "../code/sofia/game/g_sofia_stealth_math.h"

int main( void ) {
	// 1. Light & Shadow + Crouch + Speed Visibility
	float vis_bright_stand = SofiaStealth_CalcVisibility( 1.0f, 0, 320.0f );
	float vis_dark_crouch = SofiaStealth_CalcVisibility( 0.15f, 1, 0.0f );
	assert( vis_bright_stand > 0.9f );
	assert( vis_dark_crouch < 0.2f );
	assert( vis_dark_crouch < vis_bright_stand );

	// 2. Gradual Suspicion Fill & Decay
	float susp = 0.0f;
	susp = SofiaStealth_StepSuspicion( susp, 1, vis_bright_stand, 200.0f, 1500.0f, 0.2f );
	assert( susp > 0.0f && susp < 1.0f ); // gradual, not instant 1.0
	float prev = susp;
	susp = SofiaStealth_StepSuspicion( susp, 0, 1.0f, 200.0f, 1500.0f, 0.5f );
	assert( susp < prev ); // decays when LOS is lost

	// 3. Surface-Aware Acoustic Noise & Wall Attenuation
	float noise_metal_stand = SofiaStealth_CalcNoiseRadius( 500.0f, 1, 0, 0, 0, 0 );
	float noise_soft_crouch_wall = SofiaStealth_CalcNoiseRadius( 500.0f, 0, 0, 1, 1, 1 );
	assert( noise_metal_stand > 500.0f );
	assert( noise_soft_crouch_wall < 60.0f );

	// 4. Last-Known Position De-escalation
	assert( SofiaStealth_ShouldDeescalate( 0.02f, 10000, 10000 ) == 1 );
	assert( SofiaStealth_ShouldDeescalate( 0.50f, 10000, 10000 ) == 0 );
	assert( SofiaStealth_ShouldDeescalate( 0.02f, 4000, 10000 ) == 0 );

	// 5. Muzzle Flash
	float dark = 0.25f;
	float flashed = SofiaStealth_ApplyMuzzleFlash( dark, 100, 1500 );
	assert( flashed > 0.85f ); // muzzle flash spikes visibility
	assert( SofiaStealth_ApplyMuzzleFlash( dark, 2000, 1500 ) == dark );

	// 6. Balanced Gunfire Investigation Radius
	assert( SofiaStealth_GunfireRadius( 1, 0, 0 ) < 250.0f );  // silenced
	assert( SofiaStealth_GunfireRadius( 0, 0, 0 ) == 900.0f ); // standard
	assert( SofiaStealth_GunfireRadius( 0, 1, 0 ) > 1200.0f ); // heavy
	assert( SofiaStealth_GunfireRadius( 0, 1, 1 ) < 900.0f );  // wall-attenuated

	// 7. Close-Range Gunfire Instant-Alert & High-Alert Memory
	assert( SofiaStealth_IsCloseGunfire( 0, 0, 200.0f ) == 1 );
	assert( SofiaStealth_IsCloseGunfire( 1, 0, 200.0f ) == 0 ); // silenced
	assert( SofiaStealth_IsCloseGunfire( 0, 1, 200.0f ) == 0 ); // through wall
	assert( SofiaStealth_HighAlertFillMult( 0 ) == 1.0f );
	assert( SofiaStealth_HighAlertFillMult( 1 ) == 1.5f );

	// 6. Sun-ray shadow math
	{
		float d[3];
		float len;
		assert( SofiaStealth_SunDirFromAngles( 0.0f, 45.0f, d ) == 1 );
		len = sqrtf( d[0] * d[0] + d[1] * d[1] + d[2] * d[2] );
		assert( fabsf( len - 1.0f ) < 0.001f );
		assert( fabsf( d[0] - 0.7071f ) < 0.01f && fabsf( d[2] - 0.7071f ) < 0.01f );
		assert( SofiaStealth_SunDirFromAngles( 90.0f, 0.0f, d ) == 0 );
		assert( SofiaStealth_SunDirFromAngles( 90.0f, -15.0f, d ) == 0 );
		assert( SofiaStealth_SunDirFromAngles( NAN, 45.0f, d ) == 0 );

		assert( fabsf( SofiaStealth_ApplySunShadow( 0.8f, 0.0f, 0 ) - 0.8f ) < 0.001f );
		assert( fabsf( SofiaStealth_ApplySunShadow( 0.8f, 1.0f, 1 ) - 0.8f ) < 0.001f );
		{
			float sFull = SofiaStealth_ApplySunShadow( 0.8f, 0.0f, 1 );
			float sHalf = SofiaStealth_ApplySunShadow( 0.8f, 0.5f, 1 );
			assert( sFull >= 0.25f && sFull < sHalf && sHalf < 0.8f );
		}
	}

	printf( "ALL STEALTH TESTS PASSED\n" );
	return 0;
}
