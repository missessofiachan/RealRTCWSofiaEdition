#include "cg_local.h"
#include "../ui/ui_shared.h"
#include "cg_sofia_overlay.h"

#define MAX_SOFIA_MARKERS 32
typedef struct {
	char type;
	vec3_t origin;
	char label[32];
} sofiaMarker_t;

static sofiaMarker_t cg_sofiaMarkers[MAX_SOFIA_MARKERS];
static int cg_numSofiaMarkers = 0;

void CG_ParseSofiaMarkers( void ) {
	int argc = trap_Argc();
	int i;
	cg_numSofiaMarkers = 0;
	for ( i = 1; i < argc && cg_numSofiaMarkers < MAX_SOFIA_MARKERS; i++ ) {
		const char *tok = CG_Argv( i );
		char t = 0;
		int x = 0, y = 0, z = 0;
		char lbl[32] = "";
		if ( sscanf( tok, "%c,%d,%d,%d,%31s", &t, &x, &y, &z, lbl ) >= 4 ) {
			int j;
			cg_sofiaMarkers[cg_numSofiaMarkers].type = t;
			cg_sofiaMarkers[cg_numSofiaMarkers].origin[0] = (float)x;
			cg_sofiaMarkers[cg_numSofiaMarkers].origin[1] = (float)y;
			cg_sofiaMarkers[cg_numSofiaMarkers].origin[2] = (float)z;
			for ( j = 0; lbl[j]; j++ ) {
				if ( lbl[j] == '~' ) lbl[j] = ' ';
			}
			Q_strncpyz( cg_sofiaMarkers[cg_numSofiaMarkers].label, lbl, sizeof( cg_sofiaMarkers[0].label ) );
			cg_numSofiaMarkers++;
		}
	}
}

typedef struct {
	qboolean active;
	qboolean offscreen;
	float sx;
	float sy;
	float distM;
} sofiaProjMarker_t;

static qboolean CG_SofiaMarkerEnabled( char type ) {
	if ( type == 'T' ) return cg_sofiaTreasureOverlay.integer != 0;
	if ( type == 'S' ) return cg_sofiaSecretOverlay.integer != 0;
	if ( type == 'N' || type == 'E' ) return cg_sofiaNavOverlay.integer != 0;
	if ( type == 'O' ) return cg_sofiaObjectiveOverlay.integer != 0;
	return qfalse;
}

void CG_DrawSofiaOverlay( void ) {
	sofiaProjMarker_t proj[MAX_SOFIA_MARKERS];
	int i, bestIdx = -1;
	float scale, alphaMult, maxDist, bestDist;
	float tanHalfFovX, tanHalfFovY;
	float dotOut, dotIn;

	if ( !cg_sofiaTreasureOverlay.integer && !cg_sofiaSecretOverlay.integer && !cg_sofiaNavOverlay.integer && !cg_sofiaObjectiveOverlay.integer ) {
		return;
	}
	if ( cg_numSofiaMarkers <= 0 ) {
		return;
	}

	tanHalfFovX = tanf( DEG2RAD( cg.refdef.fov_x * 0.5f ) );
	tanHalfFovY = tanf( DEG2RAD( cg.refdef.fov_y * 0.5f ) );
	if ( tanHalfFovX <= 0.0f || tanHalfFovY <= 0.0f ) {
		return;
	}

	scale = Com_Clamp( 0.5f, 2.5f, cg_sofiaOverlayScale.value );
	alphaMult = Com_Clamp( 0.1f, 1.5f, cg_sofiaOverlayAlpha.value );
	maxDist = cg_sofiaOverlayMaxDist.value;
	bestDist = 24.0f * scale;
	dotOut = 5.0f * scale;
	dotIn = 3.0f * scale;

	for ( i = 0; i < cg_numSofiaMarkers; i++ ) {
		sofiaMarker_t *m = &cg_sofiaMarkers[i];
		vec3_t delta;
		float fwd, right, up, sx, sy, distM, cdist;
		qboolean offscreen = qfalse;

		proj[i].active = qfalse;
		if ( !CG_SofiaMarkerEnabled( m->type ) ) {
			continue;
		}

		VectorSubtract( m->origin, cg.refdef.vieworg, delta );
		distM = VectorLength( delta ) * 0.0254f;
		if ( maxDist > 0.0f && distM > maxDist ) {
			continue;
		}

		if ( cg_sofiaOverlayLOS.integer ) {
			trace_t tr;
			int skip = cg.snap ? cg.snap->ps.clientNum : ENTITYNUM_NONE;
			CG_Trace( &tr, cg.refdef.vieworg, NULL, NULL, m->origin, skip, MASK_SOLID );
			if ( tr.fraction < 0.99f ) {
				continue;
			}
		}

		fwd = DotProduct( delta, cg.refdef.viewaxis[0] );
		right = -DotProduct( delta, cg.refdef.viewaxis[1] );
		up = DotProduct( delta, cg.refdef.viewaxis[2] );

		if ( fwd <= 1.0f ) {
			offscreen = qtrue;
			sx = 320.0f + ( right >= 0.0f ? 310.0f : -310.0f );
			sy = 240.0f - ( up >= 0.0f ? 230.0f : -230.0f );
		} else {
			sx = 320.0f * ( 1.0f + ( right / ( fwd * tanHalfFovX ) ) );
			sy = 240.0f * ( 1.0f - ( up / ( fwd * tanHalfFovY ) ) );
			if ( sx < 10.0f || sx > 630.0f || sy < 10.0f || sy > 470.0f ) {
				offscreen = qtrue;
				if ( sx < 10.0f ) sx = 10.0f;
				if ( sx > 630.0f ) sx = 630.0f;
				if ( sy < 10.0f ) sy = 10.0f;
				if ( sy > 470.0f ) sy = 470.0f;
			}
		}

		if ( offscreen && !cg_sofiaOverlayOffscreen.integer ) {
			continue;
		}

		proj[i].active = qtrue;
		proj[i].offscreen = offscreen;
		proj[i].sx = sx;
		proj[i].sy = sy;
		proj[i].distM = distM;

		if ( !offscreen ) {
			cdist = sqrtf( ( sx - 320.0f ) * ( sx - 320.0f ) + ( sy - 240.0f ) * ( sy - 240.0f ) );
			if ( cdist < bestDist ) {
				bestDist = cdist;
				bestIdx = i;
			}
		}
	}

	for ( i = 0; i < cg_numSofiaMarkers; i++ ) {
		sofiaMarker_t *m = &cg_sofiaMarkers[i];
		float sx, sy, distM, alpha;
		qboolean offscreen;
		const char *tag, *distStr;
		vec4_t bgColor, accentColor, textColor;
		float tagW, distW, w, h, x0, y0;

		if ( !proj[i].active ) {
			continue;
		}

		sx = proj[i].sx;
		sy = proj[i].sy;
		distM = proj[i].distM;
		offscreen = proj[i].offscreen;

		alpha = offscreen ? 0.22f : 0.55f;
		if ( !offscreen && distM > 15.0f ) {
			float t = ( distM - 15.0f ) / 30.0f;
			if ( t > 1.0f ) t = 1.0f;
			alpha = 0.55f - 0.33f * t;
		}
		alpha *= alphaMult;
		if ( alpha > 1.0f ) alpha = 1.0f;

		if ( m->type == 'T' ) {
			tag = "GOLD";
			accentColor[0] = 1.0f;
			accentColor[1] = 0.84f;
			accentColor[2] = 0.15f;
			accentColor[3] = alpha;
		} else if ( m->type == 'S' ) {
			tag = "SECRET";
			accentColor[0] = 0.30f;
			accentColor[1] = 0.88f;
			accentColor[2] = 1.0f;
			accentColor[3] = alpha;
		} else if ( m->type == 'N' ) {
			tag = "ENTRY";
			accentColor[0] = 0.25f;
			accentColor[1] = 0.92f;
			accentColor[2] = 0.55f;
			accentColor[3] = alpha;
		} else if ( m->type == 'O' ) {
			tag = m->label[0] ? m->label : "OBJECTIVE";
			accentColor[0] = 0.85f;
			accentColor[1] = 0.45f;
			accentColor[2] = 1.0f;
			accentColor[3] = alpha;
		} else {
			tag = "EXIT";
			accentColor[0] = 1.0f;
			accentColor[1] = 0.52f;
			accentColor[2] = 0.18f;
			accentColor[3] = alpha;
		}

		bgColor[0] = 0.04f;
		bgColor[1] = 0.05f;
		bgColor[2] = 0.07f;
		bgColor[3] = 0.55f * alpha;
		if ( offscreen ) {
			CG_FillRect( sx - dotIn * 0.5f, sy - dotIn * 0.5f, dotIn, dotIn, accentColor );
			continue;
		}
		CG_FillRect( sx - dotOut * 0.5f, sy - dotOut * 0.5f, dotOut, dotOut, bgColor );
		CG_FillRect( sx - dotIn * 0.5f, sy - dotIn * 0.5f, dotIn, dotIn, accentColor );

		if ( !cg_sofiaOverlayFocusOnly.integer || i == bestIdx ) {
			float pillAlpha = ( i == bestIdx ) ? 0.85f * alphaMult : alpha;
			if ( pillAlpha > 1.0f ) pillAlpha = 1.0f;
			accentColor[3] = pillAlpha;
			bgColor[3] = 0.55f * pillAlpha;
			textColor[0] = 0.92f;
			textColor[1] = 0.94f;
			textColor[2] = 0.96f;
			textColor[3] = 0.80f * pillAlpha;

			h = 9.0f * scale;
			tagW = (float)CG_Text_Width( tag, 0, 0.13f * scale, 0 );
			if ( cg_sofiaOverlayShowDist.integer ) {
				distStr = va( " %dm", (int)( distM + 0.5f ) );
				distW = (float)CG_Text_Width( distStr, 0, 0.12f * scale, 0 );
			} else {
				distStr = "";
				distW = 0.0f;
			}
			w = tagW + distW + 8.0f * scale;
			x0 = Com_Clamp( 2.0f, 638.0f - w, sx - w * 0.5f );
			y0 = Com_Clamp( 2.0f, 478.0f - h, sy + 5.0f * scale );

			CG_FillRect( x0, y0, w, h, bgColor );
			CG_FillRect( x0, y0, 1.5f * scale, h, accentColor );
			CG_Text_Paint( x0 + 4.0f * scale, y0 + 7.0f * scale, 0, 0.13f * scale, accentColor, tag, 0, 0, ITEM_TEXTSTYLE_SHADOWED );
			if ( distStr[0] ) {
				CG_Text_Paint( x0 + 4.0f * scale + tagW, y0 + 7.0f * scale, 0, 0.12f * scale, textColor, distStr, 0, 0, ITEM_TEXTSTYLE_SHADOWED );
			}
		}
	}
}
