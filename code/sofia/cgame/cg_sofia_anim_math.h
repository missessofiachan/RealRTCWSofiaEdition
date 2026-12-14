#ifndef CG_SOFIA_ANIM_MATH_H
#define CG_SOFIA_ANIM_MATH_H

/*
 * Purely visual client-side animation easing helpers.
 * Never affects server hitboxes, timers, or combat logic.
 */

static inline float SofiaAnim_SmoothBacklerp( float linearBacklerp, int mode ) {
	float b = linearBacklerp;
	if ( b < 0.0f ) {
		b = 0.0f;
	} else if ( b > 1.0f ) {
		b = 1.0f;
	}

	if ( mode <= 0 ) {
		return b;
	}
	if ( mode == 1 ) {
		/* Hermite smoothstep */
		return b * b * ( 3.0f - 2.0f * b );
	}
	/* Ken Perlin smootherstep (mode >= 2) */
	return b * b * b * ( b * ( b * 6.0f - 15.0f ) + 10.0f );
}

static inline int SofiaAnim_TransitionBlendMs( int currentBlendMs, int isFiring, int minTransitionMs ) {
	if ( isFiring || minTransitionMs <= 0 ) {
		return currentBlendMs;
	}
	return ( currentBlendMs < minTransitionMs ) ? minTransitionMs : currentBlendMs;
}

#endif /* CG_SOFIA_ANIM_MATH_H */
