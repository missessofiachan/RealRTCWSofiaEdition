#include "cg_local.h"
#include "cg_sofia_stealth.h"

#define MAX_STEALTH_ARCS 8
typedef struct {
	float relYawDeg;
	float susp;
} sofiaStealthArc_t;

static sofiaStealthArc_t cg_stealthArcs[MAX_STEALTH_ARCS];
static int cg_numStealthArcs = 0;

void CG_ParseSofiaStealth( void ) {
	int argc = trap_Argc();
	int i;
	cg_numStealthArcs = 0;
	for ( i = 1; i < argc && cg_numStealthArcs < MAX_STEALTH_ARCS; i++ ) {
		const char *tok = CG_Argv( i );
		int yaw = 0;
		float susp = 0.0f;
		if ( sscanf( tok, "%d,%f", &yaw, &susp ) == 2 ) {
			cg_stealthArcs[cg_numStealthArcs].relYawDeg = (float)yaw;
			cg_stealthArcs[cg_numStealthArcs].susp = susp;
			cg_numStealthArcs++;
		}
	}
}

void CG_DrawSofiaStealthHud( void ) {
	int i;
	if ( !cg_sofiaStealthHud.integer || cg_numStealthArcs <= 0 ) {
		return;
	}
	for ( i = 0; i < cg_numStealthArcs; i++ ) {
		float rad = DEG2RAD( cg_stealthArcs[i].relYawDeg );
		float s = cg_stealthArcs[i].susp;
		float x = 320.0f - sinf( rad ) * 28.0f;
		float y = 240.0f - cosf( rad ) * 28.0f;
		vec4_t col;
		col[0] = 1.0f;
		col[1] = 1.0f - s * 0.75f;
		col[2] = 0.15f * ( 1.0f - s );
		col[3] = 0.35f + 0.55f * s;
		CG_FillRect( x - 2.0f, y - 2.0f, 4.0f, 4.0f, col );
	}
}
