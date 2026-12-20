/*
===========================================================================
ET: Legacy-inspired Projected Decal System for RealRTCW rend2
Bounding-box decal projector with age-based fade-out ring buffer.
===========================================================================
*/

#include "tr_local.h"

#define DECAL_MAX_CLIP_POINTS 16
#define DECAL_CLIP_EPSILON    0.1f

static decalProjector_t r_decalProjectors[MAX_DECAL_PROJECTORS];
static int r_decalWriteIndex = 0;

/*
================
R_TestDecalBoundingBox
================
*/
qboolean R_TestDecalBoundingBox( const decalProjector_t *dp, const vec3_t mins, const vec3_t maxs ) {
	if ( !dp || !dp->shader ) {
		return qfalse;
	}
	if ( maxs[0] < dp->mins[0] || mins[0] > dp->maxs[0] ||
	     maxs[1] < dp->mins[1] || mins[1] > dp->maxs[1] ||
	     maxs[2] < dp->mins[2] || mins[2] > dp->maxs[2] ) {
		return qfalse;
	}
	return qtrue;
}

/*
================
RE_ClearDecals
================
*/
void RE_ClearDecals( void ) {
	Com_Memset( r_decalProjectors, 0, sizeof( r_decalProjectors ) );
	r_decalWriteIndex = 0;
}

/*
================
R_AllocDecalProjector
Ring-buffer allocator: prefers expired slots, otherwise overwrites oldest.
================
*/
static decalProjector_t *R_AllocDecalProjector( int now ) {
	int i;
	decalProjector_t *dp;

	for ( i = 0; i < MAX_DECAL_PROJECTORS; i++ ) {
		int idx = ( r_decalWriteIndex + i ) % MAX_DECAL_PROJECTORS;
		dp = &r_decalProjectors[idx];
		if ( !dp->shader || now >= dp->fadeEndTime ) {
			r_decalWriteIndex = ( idx + 1 ) % MAX_DECAL_PROJECTORS;
			return dp;
		}
	}

	dp = &r_decalProjectors[r_decalWriteIndex];
	r_decalWriteIndex = ( r_decalWriteIndex + 1 ) % MAX_DECAL_PROJECTORS;
	return dp;
}

/*
================
RE_ProjectDecal
================
*/
void RE_ProjectDecal( qhandle_t hShader, int numPoints, vec3_t *points, vec4_t projection,
                      vec4_t color, int lifeTime, int fadeTime ) {
	int i;
	int now;
	float depth;
	vec3_t projDir, uAxis, vAxis, edge1, edge2;
	decalProjector_t *dp;
	shader_t *shader;

	if ( !tr.world || numPoints < 3 || numPoints > 4 || !points || !projection ) {
		return;
	}

	shader = R_GetShaderByHandle( hShader );
	if ( !shader || shader->defaultShader ) {
		return;
	}

	depth = VectorLength( projection );
	if ( depth < 0.001f ) {
		return;
	}
	VectorScale( projection, 1.0f / depth, projDir );

	now = tr.refdef.time;
	dp = R_AllocDecalProjector( now );
	Com_Memset( dp, 0, sizeof( *dp ) );

	dp->shader = shader;
	dp->lastUsedTime = now;
	dp->fadeEndTime = now + ( lifeTime > 0 ? lifeTime : 10000 );
	dp->fadeStartTime = dp->fadeEndTime - ( fadeTime > 0 ? fadeTime : 1000 );
	if ( dp->fadeStartTime < now ) {
		dp->fadeStartTime = now;
	}

	if ( color ) {
		for ( i = 0; i < 4; i++ ) {
			float c = color[i];
			if ( c < 0.0f ) c = 0.0f;
			if ( c > 1.0f ) c = 1.0f;
			dp->color[i] = (byte)( c * 255.0f );
		}
	} else {
		dp->color[0] = dp->color[1] = dp->color[2] = dp->color[3] = 255;
	}

	ClearBounds( dp->mins, dp->maxs );
	VectorClear( dp->origin );
	for ( i = 0; i < numPoints; i++ ) {
		vec3_t back;
		VectorAdd( points[i], projection, back );
		AddPointToBounds( points[i], dp->mins, dp->maxs );
		AddPointToBounds( back, dp->mins, dp->maxs );
		VectorAdd( dp->origin, points[i], dp->origin );
	}
	VectorScale( dp->origin, 1.0f / (float)numPoints, dp->origin );

	/* Build 4 side clipping planes + front/back planes */
	dp->numPlanes = 0;
	for ( i = 0; i < numPoints && dp->numPlanes < 4; i++ ) {
		vec3_t sideEdge, normal;
		VectorSubtract( points[( i + 1 ) % numPoints], points[i], sideEdge );
		CrossProduct( projDir, sideEdge, normal );
		if ( VectorNormalize( normal ) < 0.001f ) {
			continue;
		}
		VectorCopy( normal, dp->planes[dp->numPlanes] );
		dp->planes[dp->numPlanes][3] = DotProduct( points[i], normal );
		dp->numPlanes++;
	}

	/* Back & front cap planes along projection */
	VectorNegate( projDir, dp->planes[dp->numPlanes] );
	dp->planes[dp->numPlanes][3] = DotProduct( points[0], dp->planes[dp->numPlanes] ) + depth;
	dp->numPlanes++;

	VectorCopy( projDir, dp->planes[dp->numPlanes] );
	dp->planes[dp->numPlanes][3] = DotProduct( points[0], dp->planes[dp->numPlanes] ) - 1.0f;
	dp->numPlanes++;

	/* Compute UV projection basis from the projector quad */
	VectorSubtract( points[1], points[0], edge1 );
	VectorSubtract( points[numPoints - 1], points[0], edge2 );
	if ( VectorLengthSquared( edge1 ) > 0.0001f && VectorLengthSquared( edge2 ) > 0.0001f ) {
		float invLen1 = 1.0f / VectorLengthSquared( edge1 );
		float invLen2 = 1.0f / VectorLengthSquared( edge2 );
		VectorScale( edge1, invLen1, uAxis );
		VectorScale( edge2, invLen2, vAxis );
		VectorCopy( uAxis, dp->texMat[0] );
		dp->texMat[0][3] = -DotProduct( points[0], uAxis );
		VectorCopy( vAxis, dp->texMat[1] );
		dp->texMat[1][3] = -DotProduct( points[0], vAxis );
	}
}

/*
================
R_ClipDecalPolyToPlane
================
*/
static int R_ClipDecalPolyToPlane( int numIn, const vec3_t inPts[DECAL_MAX_CLIP_POINTS],
                                   vec3_t outPts[DECAL_MAX_CLIP_POINTS], const vec4_t plane ) {
	float dists[DECAL_MAX_CLIP_POINTS + 1];
	int sides[DECAL_MAX_CLIP_POINTS + 1];
	int counts[3] = { 0, 0, 0 };
	int i, numOut = 0;

	if ( numIn < 3 ) {
		return 0;
	}

	for ( i = 0; i < numIn; i++ ) {
		float d = DotProduct( inPts[i], plane ) - plane[3];
		dists[i] = d;
		if ( d > DECAL_CLIP_EPSILON ) {
			sides[i] = 0;
		} else if ( d < -DECAL_CLIP_EPSILON ) {
			sides[i] = 1;
		} else {
			sides[i] = 2;
		}
		counts[sides[i]]++;
	}

	if ( !counts[0] ) {
		return 0;
	}
	if ( !counts[1] ) {
		Com_Memcpy( outPts, inPts, (size_t)numIn * sizeof( vec3_t ) );
		return numIn;
	}

	dists[numIn] = dists[0];
	sides[numIn] = sides[0];

	for ( i = 0; i < numIn && numOut < DECAL_MAX_CLIP_POINTS; i++ ) {
		const float *p1 = inPts[i];
		const float *p2 = inPts[( i + 1 ) % numIn];

		if ( sides[i] == 2 ) {
			VectorCopy( p1, outPts[numOut++] );
			continue;
		}
		if ( sides[i] == 0 ) {
			VectorCopy( p1, outPts[numOut++] );
		}
		if ( sides[i + 1] == 2 || sides[i + 1] == sides[i] ) {
			continue;
		}
		if ( numOut < DECAL_MAX_CLIP_POINTS ) {
			float denom = dists[i] - dists[i + 1];
			float frac = ( fabsf( denom ) > 1e-6f ) ? ( dists[i] / denom ) : 0.0f;
			outPts[numOut][0] = p1[0] + frac * ( p2[0] - p1[0] );
			outPts[numOut][1] = p1[1] + frac * ( p2[1] - p1[1] );
			outPts[numOut][2] = p1[2] + frac * ( p2[2] - p1[2] );
			numOut++;
		}
	}

	return ( numOut >= 3 ) ? numOut : 0;
}

/*
================
R_ProjectDecalTriangle
================
*/
static void R_ProjectDecalTriangle( const decalProjector_t *dp, const vec3_t a, const vec3_t b,
                                    const vec3_t c, const byte rgba[4] ) {
	vec3_t bufA[DECAL_MAX_CLIP_POINTS];
	vec3_t bufB[DECAL_MAX_CLIP_POINTS];
	polyVert_t verts[DECAL_MAX_CLIP_POINTS];
	int numPts = 3;
	int i;

	VectorCopy( a, bufA[0] );
	VectorCopy( b, bufA[1] );
	VectorCopy( c, bufA[2] );

	for ( i = 0; i < dp->numPlanes; i++ ) {
		if ( ( i & 1 ) == 0 ) {
			numPts = R_ClipDecalPolyToPlane( numPts, bufA, bufB, dp->planes[i] );
		} else {
			numPts = R_ClipDecalPolyToPlane( numPts, bufB, bufA, dp->planes[i] );
		}
		if ( numPts < 3 ) {
			return;
		}
	}

	{
		vec3_t *finalPts = ( ( dp->numPlanes & 1 ) == 0 ) ? bufA : bufB;
		for ( i = 0; i < numPts; i++ ) {
			VectorCopy( finalPts[i], verts[i].xyz );
			verts[i].st[0] = DotProduct( finalPts[i], dp->texMat[0] ) + dp->texMat[0][3];
			verts[i].st[1] = DotProduct( finalPts[i], dp->texMat[1] ) + dp->texMat[1][3];
			verts[i].modulate[0] = rgba[0];
			verts[i].modulate[1] = rgba[1];
			verts[i].modulate[2] = rgba[2];
			verts[i].modulate[3] = rgba[3];
		}
		RE_AddPolyToScene( dp->shader->index, numPts, verts );
	}
}

/*
================
R_AddDecalSurfaces
Projects active decals onto nearby world bmodel surfaces with age-based fade.
================
*/
void R_AddDecalSurfaces( void ) {
	int i, j;
	int now = tr.refdef.time;
	bmodel_t *bmodel;

	if ( !tr.world || !tr.world->bmodels || tr.world->numWorldSurfaces <= 0 ) {
		return;
	}
	bmodel = &tr.world->bmodels[0];
	if ( !bmodel || bmodel->numSurfaces <= 0 ) {
		return;
	}

	for ( i = 0; i < MAX_DECAL_PROJECTORS; i++ ) {
		decalProjector_t *dp = &r_decalProjectors[i];
		byte rgba[4];

		if ( !dp->shader ) {
			continue;
		}
		if ( now >= dp->fadeEndTime ) {
			dp->shader = NULL;
			continue;
		}

		rgba[0] = dp->color[0];
		rgba[1] = dp->color[1];
		rgba[2] = dp->color[2];
		rgba[3] = dp->color[3];
		if ( now > dp->fadeStartTime && dp->fadeEndTime > dp->fadeStartTime ) {
			float fade = 1.0f - (float)( now - dp->fadeStartTime ) /
			                    (float)( dp->fadeEndTime - dp->fadeStartTime );
			if ( fade < 0.0f ) fade = 0.0f;
			rgba[3] = (byte)( rgba[3] * fade );
		}

		for ( j = 0; j < bmodel->numSurfaces; j++ ) {
			int surfIdx = bmodel->firstSurface + j;
			msurface_t *surf;
			if ( tr.world->surfacesViewCount && tr.world->surfacesViewCount[surfIdx] != tr.viewCount ) {
				continue;
			}
			surf = tr.world->surfaces + surfIdx;
			if ( !surf || !surf->data || !surf->shader || ( surf->shader->surfaceFlags & SURF_NOMARKS ) ) {
				continue;
			}
			if ( !R_TestDecalBoundingBox( dp, surf->cullinfo.bounds[0], surf->cullinfo.bounds[1] ) ) {
				continue;
			}
			if ( *surf->data == SF_FACE ) {
				srfBspSurface_t *cv = (srfBspSurface_t *)surf->data;
				int k;
				for ( k = 0; k < cv->numIndexes; k += 3 ) {
					R_ProjectDecalTriangle( dp,
						cv->verts[cv->indexes[k + 0]].xyz,
						cv->verts[cv->indexes[k + 1]].xyz,
						cv->verts[cv->indexes[k + 2]].xyz,
						rgba );
				}
			} else if ( *surf->data == SF_TRIANGLES ) {
				srfBspSurface_t *cv = (srfBspSurface_t *)surf->data;
				int k;
				for ( k = 0; k < cv->numIndexes; k += 3 ) {
					R_ProjectDecalTriangle( dp,
						cv->verts[cv->indexes[k + 0]].xyz,
						cv->verts[cv->indexes[k + 1]].xyz,
						cv->verts[cv->indexes[k + 2]].xyz,
						rgba );
				}
			}
		}
	}
}
