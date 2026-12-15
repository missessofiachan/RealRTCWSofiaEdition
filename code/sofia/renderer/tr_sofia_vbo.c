#include "tr_local.h"
#include "tr_sofia_vbo.h"
#include "tr_sofia_vbo_math.h"
#include <SDL3/SDL.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>

typedef struct {
	float xyz[3];
	float st[2];
	float lm[2];
	byte color[4];
} sofiaVboVert_t;

typedef struct {
	const srfSurfaceFace_t *face;
	GLuint firstIndex;
	GLsizei numIndices;
} sofiaVboSurf_t;

static GLuint vboVertId = 0;
static GLuint vboIdxId = 0;
static sofiaVboSurf_t *vboSurfs = NULL;
static int vboNumSurfs = 0;
static int *vboHashTable = NULL;
static int vboHashMask = 0;
static const msurface_t *vboWorldSurfaces = NULL;
static int vboWorldNumSurfaces = 0;
static char vboWorldName[MAX_QPATH];

static void( APIENTRY *pglBindBuffer )( GLenum target, GLuint buffer ) = NULL;
static void( APIENTRY *pglDeleteBuffers )( GLsizei n, const GLuint *buffers ) = NULL;
static void( APIENTRY *pglGenBuffers )( GLsizei n, GLuint *buffers ) = NULL;
static void( APIENTRY *pglBufferData )( GLenum target, GLsizeiptr size, const void *data, GLenum usage ) = NULL;
static qboolean vboProcsLoaded = qfalse;

static void R_SofiaVBO_LoadProcs( void ) {
	if ( vboProcsLoaded ) {
		return;
	}
	vboProcsLoaded = qtrue;
	pglBindBuffer = (void( APIENTRY * )( GLenum, GLuint ))SDL_GL_GetProcAddress( "glBindBuffer" );
	pglDeleteBuffers = (void( APIENTRY * )( GLsizei, const GLuint * ))SDL_GL_GetProcAddress( "glDeleteBuffers" );
	pglGenBuffers = (void( APIENTRY * )( GLsizei, GLuint * ))SDL_GL_GetProcAddress( "glGenBuffers" );
	pglBufferData = (void( APIENTRY * )( GLenum, GLsizeiptr, const void *, GLenum ))SDL_GL_GetProcAddress( "glBufferData" );
}

static int R_SofiaVBO_CmpSurf( const void *a, const void *b ) {
	const sofiaVboSurf_t *sa = (const sofiaVboSurf_t *)a;
	const sofiaVboSurf_t *sb = (const sofiaVboSurf_t *)b;
	if ( (uintptr_t)sa->face < (uintptr_t)sb->face ) {
		return -1;
	}
	if ( (uintptr_t)sa->face > (uintptr_t)sb->face ) {
		return 1;
	}
	return 0;
}

static qboolean R_SofiaVBO_IsEligibleShader( const shader_t *shader ) {
	const shaderStage_t *s0;
	const shaderStage_t *s1;

	if ( !shader || shader->isSky || shader->numDeforms || shader->polygonOffset ) {
		return qfalse;
	}
	s0 = shader->stages[0];
	if ( !s0 || !s0->active ) {
		return qfalse;
	}
	if ( s0->bundle[0].tcGen != TCGEN_TEXTURE || s0->bundle[0].numTexMods != 0 ) {
		return qfalse;
	}
	if ( s0->rgbGen != CGEN_IDENTITY && s0->rgbGen != CGEN_IDENTITY_LIGHTING ) {
		return qfalse;
	}
	if ( s0->alphaGen != AGEN_IDENTITY && s0->alphaGen != AGEN_SKIP ) {
		return qfalse;
	}

	s1 = shader->stages[1];
	if ( s1 && s1->active ) {
		if ( s1->bundle[0].tcGen != TCGEN_LIGHTMAP || s1->bundle[0].numTexMods != 0 ) {
			return qfalse;
		}
		if ( ( s1->stateBits & ( GLS_SRCBLEND_BITS | GLS_DSTBLEND_BITS ) ) != ( GLS_SRCBLEND_DST_COLOR | GLS_DSTBLEND_ZERO ) &&
			 ( s1->stateBits & ( GLS_SRCBLEND_BITS | GLS_DSTBLEND_BITS ) ) != ( GLS_SRCBLEND_ZERO | GLS_DSTBLEND_SRC_COLOR ) ) {
			return qfalse;
		}
	}
	if ( shader->stages[2] && shader->stages[2]->active ) {
		return qfalse;
	}

	return qtrue;
}

void R_SofiaVBO_Shutdown( void ) {
	if ( pglDeleteBuffers ) {
		if ( vboVertId ) {
			pglDeleteBuffers( 1, &vboVertId );
		}
		if ( vboIdxId ) {
			pglDeleteBuffers( 1, &vboIdxId );
		}
	}
	vboVertId = 0;
	vboIdxId = 0;
	vboSurfs = NULL;
	vboNumSurfs = 0;
	vboHashTable = NULL;
	vboHashMask = 0;
	vboWorldSurfaces = NULL;
	vboWorldNumSurfaces = 0;
	vboWorldName[0] = '\0';
}

void R_SofiaVBO_BuildWorld( world_t *world ) {
	int i;
	int totalVerts = 0;
	int totalIndices = 0;
	int eligibleCount = 0;
	sofiaVboVert_t *verts;
	GLuint *indices;
	int vCursor = 0;
	int iCursor = 0;
	int sCursor = 0;

	if ( world && vboVertId && vboIdxId && vboSurfs &&
		 world->surfaces == vboWorldSurfaces &&
		 world->numsurfaces == vboWorldNumSurfaces &&
		 Q_stricmp( world->name, vboWorldName ) == 0 ) {
		return;
	}

	R_SofiaVBO_Shutdown();
	R_SofiaVBO_LoadProcs();

	if ( !r_vbo || !r_vbo->integer || !pglGenBuffers || !pglBindBuffer || !pglBufferData || !world ) {
		return;
	}

	for ( i = 0; i < world->numsurfaces; i++ ) {
		msurface_t *ms = &world->surfaces[i];
		if ( ms->data && *ms->data == SF_FACE && R_SofiaVBO_IsEligibleShader( ms->shader ) ) {
			const srfSurfaceFace_t *face = (const srfSurfaceFace_t *)ms->data;
			if ( face->numPoints > 0 && face->numIndices > 0 ) {
				totalVerts += face->numPoints;
				totalIndices += face->numIndices;
				eligibleCount++;
			}
		}
	}

	if ( eligibleCount == 0 || totalVerts == 0 || totalIndices == 0 ) {
		return;
	}

	vboSurfs = ri.Hunk_Alloc( eligibleCount * sizeof( sofiaVboSurf_t ), h_low );
	verts = ri.Hunk_AllocateTempMemory( totalVerts * sizeof( sofiaVboVert_t ) );
	indices = ri.Hunk_AllocateTempMemory( totalIndices * sizeof( GLuint ) );

	for ( i = 0; i < world->numsurfaces; i++ ) {
		msurface_t *ms = &world->surfaces[i];
		if ( ms->data && *ms->data == SF_FACE && R_SofiaVBO_IsEligibleShader( ms->shader ) ) {
			const srfSurfaceFace_t *face = (const srfSurfaceFace_t *)ms->data;
			const int *srcIdx;
			int j;
			if ( face->numPoints <= 0 || face->numIndices <= 0 ) {
				continue;
			}

			vboSurfs[sCursor].face = face;
			vboSurfs[sCursor].firstIndex = (GLuint)iCursor;
			vboSurfs[sCursor].numIndices = (GLsizei)face->numIndices;
			sCursor++;

			for ( j = 0; j < face->numPoints; j++ ) {
				sofiaVboVert_t *dv = &verts[vCursor + j];
				dv->xyz[0] = face->points[j][0];
				dv->xyz[1] = face->points[j][1];
				dv->xyz[2] = face->points[j][2];
				dv->st[0] = face->points[j][3];
				dv->st[1] = face->points[j][4];
				dv->lm[0] = face->points[j][5];
				dv->lm[1] = face->points[j][6];
				Com_Memcpy( dv->color, &face->points[j][7], 4 );
			}

			srcIdx = (const int *)( (const byte *)face + face->ofsIndices );
			for ( j = 0; j < face->numIndices; j++ ) {
				indices[iCursor + j] = (GLuint)( vCursor + srcIdx[j] );
			}

			vCursor += face->numPoints;
			iCursor += face->numIndices;
		}
	}

	vboNumSurfs = sCursor;
	{
		int hashCap = SofiaVBO_NextPow2( vboNumSurfs * 2 );
		vboHashTable = ri.Hunk_Alloc( hashCap * sizeof( int ), h_low );
		vboHashMask = hashCap - 1;
		for ( i = 0; i < hashCap; i++ ) {
			vboHashTable[i] = -1;
		}
		for ( i = 0; i < vboNumSurfs; i++ ) {
			uint32_t slot = SofiaVBO_HashPtr( (uintptr_t)vboSurfs[i].face ) & (uint32_t)vboHashMask;
			while ( vboHashTable[slot] >= 0 ) {
				slot = ( slot + 1u ) & (uint32_t)vboHashMask;
			}
			vboHashTable[slot] = i;
		}
	}
	vboWorldSurfaces = world->surfaces;
	vboWorldNumSurfaces = world->numsurfaces;
	Q_strncpyz( vboWorldName, world->name, sizeof( vboWorldName ) );

	pglGenBuffers( 1, &vboVertId );
	pglBindBuffer( GL_ARRAY_BUFFER, vboVertId );
	pglBufferData( GL_ARRAY_BUFFER, (GLsizeiptr)( totalVerts * sizeof( sofiaVboVert_t ) ), verts, GL_STATIC_DRAW );

	pglGenBuffers( 1, &vboIdxId );
	pglBindBuffer( GL_ELEMENT_ARRAY_BUFFER, vboIdxId );
	pglBufferData( GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)( totalIndices * sizeof( GLuint ) ), indices, GL_STATIC_DRAW );

	pglBindBuffer( GL_ARRAY_BUFFER, 0 );
	pglBindBuffer( GL_ELEMENT_ARRAY_BUFFER, 0 );

	ri.Hunk_FreeTempMemory( indices );
	ri.Hunk_FreeTempMemory( verts );

	ri.Printf( PRINT_ALL, "Sofia VBO: cached %d world faces (%d verts, %d tris)\n",
			   vboNumSurfs, totalVerts, totalIndices / 3 );
}

static const sofiaVboSurf_t *R_SofiaVBO_FindFace( const srfSurfaceFace_t *face ) {
	uint32_t slot;
	int idx;

	if ( !vboHashTable || vboHashMask <= 0 ) {
		return NULL;
	}
	slot = SofiaVBO_HashPtr( (uintptr_t)face ) & (uint32_t)vboHashMask;
	while ( ( idx = vboHashTable[slot] ) >= 0 ) {
		if ( vboSurfs[idx].face == face ) {
			return &vboSurfs[idx];
		}
		slot = ( slot + 1u ) & (uint32_t)vboHashMask;
	}
	return NULL;
}

qboolean RB_SofiaVBO_TryDrawFace( const srfSurfaceFace_t *face, const shader_t *shader, int dlightBits, int fogIndex ) {
	const sofiaVboSurf_t *vs;
	const shaderStage_t *s0;
	const shaderStage_t *s1;
	qboolean useMultitex;

	if ( !r_vbo || !r_vbo->integer || !vboVertId || !vboIdxId || !vboSurfs ) {
		return qfalse;
	}
	if ( dlightBits || fogIndex || r_showtris->integer || r_lightmap->integer || r_fullbright->integer ) {
		return qfalse;
	}
	if ( !face || !shader || !shader->stages[0] || !shader->stages[0]->active ) {
		return qfalse;
	}

	vs = R_SofiaVBO_FindFace( face );
	if ( !vs ) {
		return qfalse;
	}

	if ( tess.numVertexes > 0 ) {
		RB_EndSurface();
	}

	s0 = shader->stages[0];
	s1 = shader->stages[1];
	useMultitex = ( s1 && s1->active && qglActiveTextureARB && qglClientActiveTextureARB && glConfig.numTextureUnits >= 2 ) ? qtrue : qfalse;

	GL_Cull( shader->cullType );
	GL_State( s0->stateBits );
	GL_Bind( s0->bundle[0].image[0] );

	pglBindBuffer( GL_ARRAY_BUFFER, vboVertId );
	pglBindBuffer( GL_ELEMENT_ARRAY_BUFFER, vboIdxId );

	qglEnableClientState( GL_VERTEX_ARRAY );
	qglVertexPointer( 3, GL_FLOAT, sizeof( sofiaVboVert_t ), (const void *)offsetof( sofiaVboVert_t, xyz ) );

	qglEnableClientState( GL_COLOR_ARRAY );
	qglColorPointer( 4, GL_UNSIGNED_BYTE, sizeof( sofiaVboVert_t ), (const void *)offsetof( sofiaVboVert_t, color ) );

	qglEnableClientState( GL_TEXTURE_COORD_ARRAY );
	qglTexCoordPointer( 2, GL_FLOAT, sizeof( sofiaVboVert_t ), (const void *)offsetof( sofiaVboVert_t, st ) );

	if ( useMultitex ) {
		GL_SelectTexture( 1 );
		qglEnable( GL_TEXTURE_2D );
		GL_TexEnv( GL_MODULATE );
		GL_Bind( s1->bundle[0].image[0] );
		qglClientActiveTextureARB( GL_TEXTURE0_ARB + 1 );
		qglEnableClientState( GL_TEXTURE_COORD_ARRAY );
		qglTexCoordPointer( 2, GL_FLOAT, sizeof( sofiaVboVert_t ), (const void *)offsetof( sofiaVboVert_t, lm ) );
	}

	qglDrawElements( GL_TRIANGLES, vs->numIndices, GL_UNSIGNED_INT, (const void *)(uintptr_t)( vs->firstIndex * sizeof( GLuint ) ) );

	if ( useMultitex ) {
		qglDisableClientState( GL_TEXTURE_COORD_ARRAY );
		qglDisable( GL_TEXTURE_2D );
		qglClientActiveTextureARB( GL_TEXTURE0_ARB );
		GL_SelectTexture( 0 );
	}

	pglBindBuffer( GL_ARRAY_BUFFER, 0 );
	pglBindBuffer( GL_ELEMENT_ARRAY_BUFFER, 0 );

	return qtrue;
}
