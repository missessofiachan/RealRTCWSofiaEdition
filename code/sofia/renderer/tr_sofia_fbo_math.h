#ifndef TR_SOFIA_FBO_MATH_H
#define TR_SOFIA_FBO_MATH_H

#include <math.h>

typedef struct {
	float r;
	float g;
	float b;
} sofiaRgb_t;

static inline int SofiaFBO_IsFinite( float v ) {
	return isfinite( v ) ? 1 : 0;
}

static inline float SofiaFBO_Clamp( float v, float lo, float hi ) {
	if ( !SofiaFBO_IsFinite( v ) ) {
		return lo;
	}
	if ( v < lo ) {
		return lo;
	}
	if ( v > hi ) {
		return hi;
	}
	return v;
}

static inline float SofiaFBO_Clamp01( float v ) {
	return SofiaFBO_Clamp( v, 0.0f, 1.0f );
}

static inline int SofiaFBO_ClampSamples( int requested, int maxSamples ) {
	int s = requested;
	if ( maxSamples <= 1 ) {
		return 0;
	}
	if ( s <= 1 ) {
		return 0;
	}
	if ( s > maxSamples ) {
		s = maxSamples;
	}
	/* Normalize down to nearest power of two (2, 4, 8, 16) */
	if ( s >= 16 ) return 16;
	if ( s >= 8 )  return 8;
	if ( s >= 4 )  return 4;
	if ( s >= 2 )  return 2;
	return 0;
}

static inline float SofiaFBO_ReinhardChannel( float c, float exposure ) {
	float expVal = ( SofiaFBO_IsFinite( exposure ) && exposure > 0.0f ) ? exposure : 1.0f;
	float x;
	if ( !SofiaFBO_IsFinite( c ) || c <= 0.0f ) {
		return 0.0f;
	}
	x = c * expVal;
	return x / ( 1.0f + x );
}

static inline sofiaRgb_t SofiaFBO_TonemapReinhard( sofiaRgb_t linearHdr, float exposure ) {
	sofiaRgb_t out;
	out.r = SofiaFBO_Clamp01( SofiaFBO_ReinhardChannel( linearHdr.r, exposure ) );
	out.g = SofiaFBO_Clamp01( SofiaFBO_ReinhardChannel( linearHdr.g, exposure ) );
	out.b = SofiaFBO_Clamp01( SofiaFBO_ReinhardChannel( linearHdr.b, exposure ) );
	return out;
}

static inline float SofiaFBO_ApplyGamma( float c, float gamma ) {
	float v = SofiaFBO_Clamp01( c );
	float invGamma = ( SofiaFBO_IsFinite( gamma ) && gamma > 0.05f ) ? ( 1.0f / gamma ) : 1.0f;
	return SofiaFBO_Clamp01( powf( v, invGamma ) );
}

static inline sofiaRgb_t SofiaFBO_PresentRgb( sofiaRgb_t c, float exposure, float gamma ) {
	sofiaRgb_t tm = SofiaFBO_TonemapReinhard( c, exposure );
	tm.r = SofiaFBO_ApplyGamma( tm.r, gamma );
	tm.g = SofiaFBO_ApplyGamma( tm.g, gamma );
	tm.b = SofiaFBO_ApplyGamma( tm.b, gamma );
	return tm;
}

static inline float SofiaFBO_BloomExtract( float luminance, float threshold, float knee ) {
	float soft;
	if ( !SofiaFBO_IsFinite( luminance ) || !SofiaFBO_IsFinite( threshold ) || !SofiaFBO_IsFinite( knee ) ) {
		return 0.0f;
	}
	if ( knee < 0.0f ) {
		knee = 0.0f;
	}
	if ( luminance <= threshold - knee ) {
		return 0.0f;
	}
	if ( knee > 0.0001f && luminance < threshold + knee ) {
		soft = luminance - threshold + knee;
		soft = ( soft * soft ) / ( 4.0f * knee );
		return soft;
	}
	return luminance - threshold;
}

#endif /* TR_SOFIA_FBO_MATH_H */
