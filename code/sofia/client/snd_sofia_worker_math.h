#ifndef SND_SOFIA_WORKER_MATH_H
#define SND_SOFIA_WORKER_MATH_H

#include <stdint.h>

#define SOFIA_WORKER_MAX_DOORS 64
#define SOFIA_WORKER_MAX_OCC_JOBS 32
#define SOFIA_WORKER_OCC_RAYS 5
#define SOFIA_WORKER_REV_RAYS 14

typedef struct {
	float mins[3];
	float maxs[3];
} sofiaDoorAABB_t;

typedef struct {
	int slot;
	float srcOrigin[3];
} sofiaOccJob_t;

typedef struct {
	int slot;
	float gainHF;
	float probePos[3];
	int centerBlocked;
	int probeClear;
	int valid;
} sofiaOccResult_t;

typedef struct {
	int valid;
	float listenerOrigin[3];
	int underwater;
} sofiaRevJob_t;

typedef struct {
	int valid;
	float meanFreePath;
	float roomSize;
	float wetGain;
	float decayTime;
	float hfDecayRatio;
} sofiaRevResult_t;

typedef struct {
	uint32_t mapGen;
	float listenerOrigin[3];
	int numDoors;
	sofiaDoorAABB_t doors[SOFIA_WORKER_MAX_DOORS];
	int numOccJobs;
	sofiaOccJob_t occJobs[SOFIA_WORKER_MAX_OCC_JOBS];
	sofiaRevJob_t revJob;
} sofiaAcousticJobPacket_t;

typedef struct {
	uint32_t mapGen;
	int numOccResults;
	sofiaOccResult_t occResults[SOFIA_WORKER_MAX_OCC_JOBS];
	sofiaRevResult_t revResult;
} sofiaAcousticResultPacket_t;

static inline int SofiaWorker_RayIntersectsAABB(
	const float start[3],
	const float end[3],
	const float mins[3],
	const float maxs[3],
	float *outFraction ) {
	float tmin = 0.0f;
	float tmax = 1.0f;
	int i;

	for ( i = 0; i < 3; i++ ) {
		float d = end[i] - start[i];
		if ( d > -1e-6f && d < 1e-6f ) {
			if ( start[i] < mins[i] || start[i] > maxs[i] ) {
				return 0;
			}
		} else {
			float invD = 1.0f / d;
			float t1 = ( mins[i] - start[i] ) * invD;
			float t2 = ( maxs[i] - start[i] ) * invD;
			if ( t1 > t2 ) {
				float tmp = t1;
				t1 = t2;
				t2 = tmp;
			}
			if ( t1 > tmin ) {
				tmin = t1;
			}
			if ( t2 < tmax ) {
				tmax = t2;
			}
			if ( tmin > tmax ) {
				return 0;
			}
		}
	}

	if ( outFraction ) {
		*outFraction = tmin;
	}
	return 1;
}

static inline int SofiaWorker_IsResultCurrent( uint32_t resultMapGen, uint32_t currentMapGen ) {
	return ( resultMapGen != 0u && resultMapGen == currentMapGen ) ? 1 : 0;
}

#endif /* SND_SOFIA_WORKER_MATH_H */
