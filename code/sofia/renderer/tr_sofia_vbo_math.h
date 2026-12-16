#ifndef TR_SOFIA_VBO_MATH_H
#define TR_SOFIA_VBO_MATH_H

#include <stdint.h>

static inline int SofiaVBO_NextPow2( int n ) {
	int cap = 16;
	while ( cap < n && cap < ( 1 << 24 ) ) {
		cap <<= 1;
	}
	return cap;
}

static inline uint32_t SofiaVBO_HashPtr( uintptr_t ptr ) {
	uint64_t x = (uint64_t)ptr;
	x ^= x >> 33;
	x *= 0xff51afd7ed558ccdULL;
	x ^= x >> 33;
	x *= 0xc4ceb9fe1a85ec53ULL;
	x ^= x >> 33;
	return (uint32_t)x;
}

static inline int SofiaVBO_ShouldCullDetailEntity( float radius, float distSq, float maxDetailRadius, float cullScale ) {
	float maxDist;
	if ( radius <= 0.0f || radius > maxDetailRadius || cullScale <= 0.0f ) {
		return 0;
	}
	maxDist = radius * cullScale;
	return ( distSq > maxDist * maxDist ) ? 1 : 0;
}

#endif /* TR_SOFIA_VBO_MATH_H */
