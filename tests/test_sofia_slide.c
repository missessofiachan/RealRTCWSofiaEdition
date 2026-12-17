#include <assert.h>
#include <math.h>
#include <stdio.h>

#include "../code/sofia/bg_sofia_slide_math.h"

static float vec2_len( float x, float y ) {
	return sqrtf( x * x + y * y );
}

static void test_trigger_gating( void ) {
	sofiaSlideConfig_t cfg = SofiaSlide_DefaultConfig();
	float sprintSpeed = 320.0f;

	/* Valid trigger */
	assert( SofiaSlide_CanTrigger( 1, 0, 0, 0, 0, 300.0f, sprintSpeed, 8000.0f, 5000, 0, &cfg ) == 1 );

	/* Blocked: in air, deep water, ladder, ducked, sitting */
	assert( SofiaSlide_CanTrigger( 0, 0, 0, 0, 0, 300.0f, sprintSpeed, 8000.0f, 5000, 0, &cfg ) == 0 );
	assert( SofiaSlide_CanTrigger( 1, 2, 0, 0, 0, 300.0f, sprintSpeed, 8000.0f, 5000, 0, &cfg ) == 0 );
	assert( SofiaSlide_CanTrigger( 1, 0, 1, 0, 0, 300.0f, sprintSpeed, 8000.0f, 5000, 0, &cfg ) == 0 );
	assert( SofiaSlide_CanTrigger( 1, 0, 0, 1, 0, 300.0f, sprintSpeed, 8000.0f, 5000, 0, &cfg ) == 0 );
	assert( SofiaSlide_CanTrigger( 1, 0, 0, 0, 1, 300.0f, sprintSpeed, 8000.0f, 5000, 0, &cfg ) == 0 );

	/* Blocked: too slow (< 85% of 320 = 272) */
	assert( SofiaSlide_CanTrigger( 1, 0, 0, 0, 0, 260.0f, sprintSpeed, 8000.0f, 5000, 0, &cfg ) == 0 );

	/* Blocked: insufficient stamina (< 4000) */
	assert( SofiaSlide_CanTrigger( 1, 0, 0, 0, 0, 300.0f, sprintSpeed, 3900.0f, 5000, 0, &cfg ) == 0 );

	/* Blocked: cooldown active (< 1250ms since lastEndTimeMs) */
	assert( SofiaSlide_CanTrigger( 1, 0, 0, 0, 0, 300.0f, sprintSpeed, 8000.0f, 5000, 4000, &cfg ) == 0 );
	assert( SofiaSlide_CanTrigger( 1, 0, 0, 0, 0, 300.0f, sprintSpeed, 8000.0f, 5250, 4000, &cfg ) == 1 );
}

static void test_stamina_and_caps( void ) {
	sofiaSlideConfig_t cfg = SofiaSlide_DefaultConfig();
	float sprintSpeed = 320.0f;
	float vx = 0.0f, vy = 0.0f;

	assert( fabs( SofiaSlide_ConsumeStamina( 5000.0f, &cfg ) - 1500.0f ) < 1e-3f );
	assert( SofiaSlide_ConsumeStamina( 2000.0f, &cfg ) == 0.0f );

	/* Initial impulse capped at flatSpeedCapMult */
	SofiaSlide_ComputeInitialVelocity( 1.0f, 0.0f, 300.0f, sprintSpeed, &cfg, &vx, &vy );
	assert( vec2_len( vx, vy ) <= sprintSpeed * cfg.flatSpeedCapMult + 1e-3f );
	assert( vec2_len( vx, vy ) >= sprintSpeed * cfg.impulseMult - 1e-3f );

	/* Even if entering faster than cap, flat cap holds */
	SofiaSlide_ComputeInitialVelocity( 1.0f, 0.0f, 900.0f, sprintSpeed, &cfg, &vx, &vy );
	assert( fabs( vec2_len( vx, vy ) - sprintSpeed * cfg.flatSpeedCapMult ) < 1e-3f );
}

static void test_slope_and_friction_decay( void ) {
	sofiaSlideConfig_t cfg = SofiaSlide_DefaultConfig();
	float sprintSpeed = 320.0f;
	float flatVx = 416.0f, flatVy = 0.0f;
	float upVx = 416.0f, upVy = 0.0f;
	float downVx = 416.0f, downVy = 0.0f;
	int i;

	for ( i = 0; i < 20; i++ ) {
		float t = i * 0.02f;
		SofiaSlide_StepVelocity( flatVx, flatVy, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, sprintSpeed, t, 0.02f, &cfg, &flatVx, &flatVy );
		SofiaSlide_StepVelocity( upVx, upVy, 0.0f, 1.0f, 0.0f, -0.5f, 0.0f, 0.866f, sprintSpeed, t, 0.02f, &cfg, &upVx, &upVy );
		SofiaSlide_StepVelocity( downVx, downVy, 0.0f, 1.0f, 0.0f, 0.707f, 0.0f, 0.707f, sprintSpeed, t, 0.02f, &cfg, &downVx, &downVy );
	}

	/* Uphill decelerates faster than flat; downhill stays faster than flat and respects cap */
	assert( vec2_len( upVx, upVy ) < vec2_len( flatVx, flatVy ) );
	assert( vec2_len( downVx, downVy ) > vec2_len( flatVx, flatVy ) );
	assert( vec2_len( downVx, downVy ) <= sprintSpeed * cfg.downhillSpeedCapMult + 1e-3f );

	/* Continue conditions */
	assert( SofiaSlide_ShouldContinue( 1, 0, 0, 1, 200.0f, 0.30f, &cfg ) == 1 );
	assert( SofiaSlide_ShouldContinue( 1, 0, 0, 0, 200.0f, 0.30f, &cfg ) == 0 );
	assert( SofiaSlide_ShouldContinue( 1, 0, 0, 1, 100.0f, 0.30f, &cfg ) == 0 );
	assert( SofiaSlide_ShouldContinue( 1, 0, 0, 1, 200.0f, 0.75f, &cfg ) == 0 );
}

static void test_steering_and_jump_cancel( void ) {
	sofiaSlideConfig_t cfg = SofiaSlide_DefaultConfig();
	float sprintSpeed = 320.0f;
	float vx = 416.0f, vy = 0.0f;
	float jx = 0.0f, jy = 0.0f;

	SofiaSlide_StepVelocity( vx, vy, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f, 1.0f, sprintSpeed, 0.1f, 0.05f, &cfg, &vx, &vy );
	assert( vy > 0.0f );
	assert( vec2_len( vx, vy ) <= sprintSpeed * cfg.flatSpeedCapMult + 1e-3f );

	/* Jump-cancel clamps horizontal speed to normal sprintSpeed */
	SofiaSlide_ClampJumpCancelVelocity( 450.0f, 0.0f, sprintSpeed, &jx, &jy );
	assert( fabs( vec2_len( jx, jy ) - sprintSpeed ) < 1e-3f );
}

static void test_camera_effects( void ) {
	sofiaSlideConfig_t cfg = SofiaSlide_DefaultConfig();
	float roll = 0.0f, fov = 0.0f;

	SofiaSlide_CalcCameraEffects( 1, 0.5f, -1.0f, 1.0f, &cfg, &roll, &fov );
	assert( roll >= -cfg.maxRollDeg - 1e-3f && roll < 0.0f );
	assert( fov > 0.0f && fov <= cfg.maxFovKickDeg + 1e-3f );

	SofiaSlide_CalcCameraEffects( 0, 0.0f, 0.0f, 0.0f, &cfg, &roll, &fov );
	assert( roll == 0.0f && fov == 0.0f );
}

int main( void ) {
	test_trigger_gating();
	test_stamina_and_caps();
	test_slope_and_friction_decay();
	test_steering_and_jump_cancel();
	test_camera_effects();
	printf( "test_sofia_slide: all tests passed!\n" );
	return 0;
}
