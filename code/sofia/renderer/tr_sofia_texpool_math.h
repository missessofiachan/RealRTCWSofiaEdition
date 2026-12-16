#ifndef TR_SOFIA_TEXPOOL_MATH_H
#define TR_SOFIA_TEXPOOL_MATH_H

#include <ctype.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define SOFIA_TEXPOOL_MAX_INFLIGHT_BYTES ( 64u * 1024u * 1024u )

static inline int SofiaTexPool_CalcWorkerCount( int numCores ) {
	int w = numCores - 1;
	if ( w < 2 ) {
		w = 2;
	}
	/* shortcut: cap at 6 decode workers, increase if profiling shows 4K packs still CPU-bound */
	if ( w > 6 ) {
		w = 6;
	}
	return w;
}

static inline uint32_t SofiaTexPool_HashName( const char *name ) {
	uint32_t h = 2166136261u;
	if ( !name ) {
		return 0u;
	}
	while ( *name ) {
		unsigned char c = (unsigned char)tolower( (unsigned char)*name++ );
		h ^= c;
		h *= 16777619u;
	}
	return h;
}

static inline int SofiaTexPool_CanAcceptBytes( size_t currentBytes, size_t addBytes, size_t maxBytes ) {
	if ( addBytes > maxBytes ) {
		return 0;
	}
	return ( currentBytes + addBytes <= maxBytes ) ? 1 : 0;
}

/*
 * Thread-safe, pure-memory TGA decoder (24/32-bit uncompressed and RLE).
 * Allocates *outRgba with malloc(); caller owns and must free(*outRgba).
 * Returns 0 on success, negative on invalid/corrupt input.
 */
static inline int SofiaTex_DecodeTGA(
	const uint8_t *raw,
	size_t rawLen,
	uint8_t **outRgba,
	int *outW,
	int *outH ) {
	uint8_t idLen, colorMapType, imageType, pixelSize, attributes;
	int w, h;
	size_t pos;
	size_t numPixels;
	uint8_t *rgba;
	int bytesPerPixel;
	int topDown;
	int row, col;

	if ( !raw || rawLen < 18 || !outRgba || !outW || !outH ) {
		return -1;
	}
	*outRgba = NULL;
	*outW = 0;
	*outH = 0;

	idLen = raw[0];
	colorMapType = raw[1];
	imageType = raw[2];
	w = (int)raw[12] | ( (int)raw[13] << 8 );
	h = (int)raw[14] | ( (int)raw[15] << 8 );
	pixelSize = raw[16];
	attributes = raw[17];

	if ( colorMapType != 0 || w <= 0 || h <= 0 || w > 8192 || h > 8192 ) {
		return -2;
	}
	if ( imageType != 2 && imageType != 10 ) {
		return -3;
	}
	if ( pixelSize != 24 && pixelSize != 32 ) {
		return -4;
	}

	pos = 18u + (size_t)idLen;
	if ( pos >= rawLen ) {
		return -5;
	}

	numPixels = (size_t)w * (size_t)h;
	if ( numPixels > ( SIZE_MAX / 4u ) ) {
		return -6;
	}

	rgba = (uint8_t *)malloc( numPixels * 4u );
	if ( !rgba ) {
		return -7;
	}

	bytesPerPixel = pixelSize / 8;
	topDown = ( attributes & 0x20u ) ? 1 : 0;

	if ( imageType == 2 ) {
		size_t needed = numPixels * (size_t)bytesPerPixel;
		if ( pos + needed > rawLen ) {
			free( rgba );
			return -8;
		}
		for ( row = 0; row < h; row++ ) {
			int dstRow = topDown ? row : ( h - 1 - row );
			uint8_t *dst = rgba + (size_t)dstRow * (size_t)w * 4u;
			for ( col = 0; col < w; col++ ) {
				dst[0] = raw[pos + 2];
				dst[1] = raw[pos + 1];
				dst[2] = raw[pos + 0];
				dst[3] = ( bytesPerPixel == 4 ) ? raw[pos + 3] : 255u;
				dst += 4;
				pos += (size_t)bytesPerPixel;
			}
		}
	} else {
		row = 0;
		col = 0;
		while ( row < h ) {
			uint8_t hdr;
			int count;
			if ( pos >= rawLen ) {
				free( rgba );
				return -9;
			}
			hdr = raw[pos++];
			count = ( hdr & 0x7Fu ) + 1;
			if ( hdr & 0x80u ) {
				uint8_t b, g, r, a;
				int k;
				if ( pos + (size_t)bytesPerPixel > rawLen ) {
					free( rgba );
					return -10;
				}
				b = raw[pos + 0];
				g = raw[pos + 1];
				r = raw[pos + 2];
				a = ( bytesPerPixel == 4 ) ? raw[pos + 3] : 255u;
				pos += (size_t)bytesPerPixel;
				for ( k = 0; k < count && row < h; k++ ) {
					int dstRow = topDown ? row : ( h - 1 - row );
					uint8_t *dst = rgba + ( (size_t)dstRow * (size_t)w + (size_t)col ) * 4u;
					dst[0] = r;
					dst[1] = g;
					dst[2] = b;
					dst[3] = a;
					col++;
					if ( col >= w ) {
						col = 0;
						row++;
					}
				}
			} else {
				int k;
				for ( k = 0; k < count && row < h; k++ ) {
					int dstRow = topDown ? row : ( h - 1 - row );
					uint8_t *dst = rgba + ( (size_t)dstRow * (size_t)w + (size_t)col ) * 4u;
					if ( pos + (size_t)bytesPerPixel > rawLen ) {
						free( rgba );
						return -11;
					}
					dst[0] = raw[pos + 2];
					dst[1] = raw[pos + 1];
					dst[2] = raw[pos + 0];
					dst[3] = ( bytesPerPixel == 4 ) ? raw[pos + 3] : 255u;
					pos += (size_t)bytesPerPixel;
					col++;
					if ( col >= w ) {
						col = 0;
						row++;
					}
				}
			}
		}
	}

	*outRgba = rgba;
	*outW = w;
	*outH = h;
	return 0;
}

#endif /* TR_SOFIA_TEXPOOL_MATH_H */
