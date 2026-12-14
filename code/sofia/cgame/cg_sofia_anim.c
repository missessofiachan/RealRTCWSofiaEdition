#include "cg_local.h"
#include "cg_sofia_anim.h"
#include "cg_sofia_anim_math.h"

#define SOFIA_MIN_TRANSITION_MS 75

float CG_SofiaSmoothBacklerp( float linearBacklerp ) {
	return SofiaAnim_SmoothBacklerp( linearBacklerp, cg_sofiaSmoothAnim.integer );
}

int CG_SofiaMinTransitionTime( int frameTime, int animTime, qboolean isFiring ) {
	int blend;
	int adjustedBlend;

	if ( cg_sofiaSmoothAnim.integer <= 0 ) {
		return animTime;
	}

	blend = animTime - frameTime;
	adjustedBlend = SofiaAnim_TransitionBlendMs( blend, isFiring ? 1 : 0, SOFIA_MIN_TRANSITION_MS );
	return frameTime + adjustedBlend;
}
