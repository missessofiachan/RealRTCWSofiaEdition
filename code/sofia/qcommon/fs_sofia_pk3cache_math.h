#ifndef FS_SOFIA_PK3CACHE_MATH_H
#define FS_SOFIA_PK3CACHE_MATH_H

#include <stddef.h>
#include <stdint.h>

#define SOFIA_PK3CACHE_MAGIC 0x5346504Bu /* 'SFPK' */
#define SOFIA_PK3CACHE_VER 2u

static inline uint32_t SofiaPK3_Fnv1aInit( void ) {
	return 2166136261u;
}

static inline uint32_t SofiaPK3_Fnv1aUpdate( uint32_t hash, const void *data, size_t len ) {
	const uint8_t *p = (const uint8_t *)data;
	size_t i;
	if ( !p ) {
		return hash;
	}
	for ( i = 0; i < len; i++ ) {
		hash ^= (uint32_t)p[i];
		hash *= 16777619u;
	}
	return hash;
}

static inline int SofiaPK3_ValidateHeader( uint32_t magic, uint32_t ver, uint32_t count, uint32_t maxCount ) {
	if ( magic != SOFIA_PK3CACHE_MAGIC || ver != SOFIA_PK3CACHE_VER || count > maxCount ) {
		return 0;
	}
	return 1;
}

#endif /* FS_SOFIA_PK3CACHE_MATH_H */
