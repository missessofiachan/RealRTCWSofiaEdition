#ifndef AI_SOFIA_DIRECTOR_H
#define AI_SOFIA_DIRECTOR_H

typedef enum {
	PLAYBOOK_SUPPRESS_FLANK = 0,
	PLAYBOOK_GRENADE_FLUSH,
	PLAYBOOK_AGGRESSIVE_PUSH,
	PLAYBOOK_DEFENSIVE_BOUND,
	PLAYBOOK_COUNT
} sofiaPlaybook_t;

typedef enum {
	DIRECTOR_BUILD_UP = 0,
	DIRECTOR_PEAK,
	DIRECTOR_RELAX
} sofiaDirectorState_t;

typedef struct {
	float weights[PLAYBOOK_COUNT];
} sofiaDynamicScripting_t;

typedef struct {
	float intensity;
	sofiaDirectorState_t state;
	int stateEnterTimeMs;
} sofiaDirector_t;

static inline float SofiaDir_Clamp( float v, float lo, float hi ) {
	if ( v < lo ) return lo;
	if ( v > hi ) return hi;
	return v;
}

static inline void SofiaDir_InitScripting( sofiaDynamicScripting_t *ds ) {
	int i;
	if ( !ds ) return;
	for ( i = 0; i < PLAYBOOK_COUNT; i++ ) {
		ds->weights[i] = 1.0f;
	}
}

static inline void SofiaDir_UpdatePlaybook( sofiaDynamicScripting_t *ds, sofiaPlaybook_t pb, float delta ) {
	int i;
	float sum = 0.0f;
	if ( !ds || pb < 0 || pb >= PLAYBOOK_COUNT ) return;
	ds->weights[pb] = SofiaDir_Clamp( ds->weights[pb] + delta, 0.5f, 2.0f );
	for ( i = 0; i < PLAYBOOK_COUNT; i++ ) {
		sum += ds->weights[i];
	}
	if ( sum > 0.01f ) {
		float scale = (float)PLAYBOOK_COUNT / sum;
		for ( i = 0; i < PLAYBOOK_COUNT; i++ ) {
			ds->weights[i] = SofiaDir_Clamp( ds->weights[i] * scale, 0.5f, 2.0f );
		}
	}
}

static inline void SofiaDir_InitDirector( sofiaDirector_t *d ) {
	if ( !d ) return;
	d->intensity = 0.0f;
	d->state = DIRECTOR_BUILD_UP;
	d->stateEnterTimeMs = 0;
}

static inline void SofiaDir_UpdateDirector( sofiaDirector_t *d, float addIntensity, float dtSec, int nowMs ) {
	int elapsed;
	if ( !d ) return;
	if ( dtSec > 0.0f ) {
		d->intensity = SofiaDir_Clamp( d->intensity * ( 1.0f - 0.12f * dtSec ) + addIntensity, 0.0f, 1.0f );
	} else {
		d->intensity = SofiaDir_Clamp( d->intensity + addIntensity, 0.0f, 1.0f );
	}
	elapsed = nowMs - d->stateEnterTimeMs;
	switch ( d->state ) {
	case DIRECTOR_BUILD_UP:
		if ( d->intensity >= 0.75f && elapsed >= 3000 ) {
			d->state = DIRECTOR_PEAK;
			d->stateEnterTimeMs = nowMs;
		}
		break;
	case DIRECTOR_PEAK:
		if ( d->intensity <= 0.45f && elapsed >= 4000 ) {
			d->state = DIRECTOR_RELAX;
			d->stateEnterTimeMs = nowMs;
		}
		break;
	case DIRECTOR_RELAX:
	default:
		if ( elapsed >= 6000 || d->intensity >= 0.85f ) {
			d->state = DIRECTOR_BUILD_UP;
			d->stateEnterTimeMs = nowMs;
		}
		break;
	}
}

#endif
