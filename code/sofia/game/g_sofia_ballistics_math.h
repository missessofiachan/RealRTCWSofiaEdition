#ifndef G_SOFIA_BALLISTICS_MATH_H
#define G_SOFIA_BALLISTICS_MATH_H

#include <math.h>

typedef struct {
	int isBallistic;
	float muzzleSpeed;
	float gravityScale;
	float dragCoeff;
	float maxLifeSec;
} sofiaBallisticProfile_t;

static inline sofiaBallisticProfile_t SofiaBallistics_GetProfile( int weapon, int isHeavy, int isRifle, int isShotgun, int isPumpShotgun ) {
	sofiaBallisticProfile_t p;
	p.isBallistic = 0;
	p.muzzleSpeed = 0.0f;
	p.gravityScale = 0.0f;
	p.dragCoeff = 0.0f;
	p.maxLifeSec = 0.0f;

	if ( isShotgun ) {
		p.isBallistic = 1;
		// shortcut: 7500/7000 u/s shotgun pellets with 0.45 drag & 0.65s max life, upgrade per-ammo if buck/slug split is added
		p.muzzleSpeed = isPumpShotgun ? 7500.0f : 7000.0f;
		p.gravityScale = 0.70f;
		p.dragCoeff = 0.45f;
		p.maxLifeSec = 0.65f;
	} else if ( isRifle ) {
		p.isBallistic = 1;
		// shortcut: 14000 u/s rifle velocity with subtle 0.35x gravity & 0.08 drag, upgrade per-weapon if needed
		p.muzzleSpeed = 14000.0f;
		p.gravityScale = 0.35f;
		p.dragCoeff = 0.08f;
		p.maxLifeSec = 1.5f;
	} else if ( isHeavy ) {
		p.isBallistic = 1;
		p.muzzleSpeed = 9500.0f;
		p.gravityScale = 0.55f;
		p.dragCoeff = 0.12f;
		p.maxLifeSec = 1.5f;
	}
	(void)weapon;
	return p;
}

static inline void SofiaBallistics_Step(
	float pos[3],
	float vel[3],
	float dt,
	float gravity,
	float gravityScale,
	float dragCoeff,
	float outNextPos[3] ) {
	float speed, dragFactor;
	if ( !pos || !vel || !outNextPos || !( dt > 0.0f ) ) {
		if ( pos && outNextPos ) {
			outNextPos[0] = pos[0];
			outNextPos[1] = pos[1];
			outNextPos[2] = pos[2];
		}
		return;
	}
	if ( dt > 0.05f ) {
		dt = 0.05f;
	}
	speed = sqrtf( vel[0] * vel[0] + vel[1] * vel[1] + vel[2] * vel[2] );
	if ( speed > 1.0f && dragCoeff > 0.0f ) {
		dragFactor = 1.0f - dragCoeff * dt;
		if ( dragFactor < 0.5f ) {
			dragFactor = 0.5f;
		}
		vel[0] *= dragFactor;
		vel[1] *= dragFactor;
		vel[2] *= dragFactor;
	}
	vel[2] -= gravity * gravityScale * dt;
	outNextPos[0] = pos[0] + vel[0] * dt;
	outNextPos[1] = pos[1] + vel[1] * dt;
	outNextPos[2] = pos[2] + vel[2] * dt;
}

static inline void SofiaBallistics_ConvergeDir(
	const float muzzlePos[3],
	const float aimPoint[3],
	const float fallbackForward[3],
	float outDir[3] ) {
	float dx, dy, dz, lenSq, len;
	if ( !outDir ) {
		return;
	}
	if ( !muzzlePos || !aimPoint ) {
		if ( fallbackForward ) {
			outDir[0] = fallbackForward[0];
			outDir[1] = fallbackForward[1];
			outDir[2] = fallbackForward[2];
		} else {
			outDir[0] = 1.0f;
			outDir[1] = 0.0f;
			outDir[2] = 0.0f;
		}
		return;
	}
	dx = aimPoint[0] - muzzlePos[0];
	dy = aimPoint[1] - muzzlePos[1];
	dz = aimPoint[2] - muzzlePos[2];
	lenSq = dx * dx + dy * dy + dz * dz;
	if ( lenSq <= 16.0f ) {
		if ( fallbackForward ) {
			outDir[0] = fallbackForward[0];
			outDir[1] = fallbackForward[1];
			outDir[2] = fallbackForward[2];
		} else {
			outDir[0] = 1.0f;
			outDir[1] = 0.0f;
			outDir[2] = 0.0f;
		}
		return;
	}
	len = sqrtf( lenSq );
	outDir[0] = dx / len;
	outDir[1] = dy / len;
	outDir[2] = dz / len;
}

static inline void SofiaBallistics_ApplyPelletSpread(
	const float baseDir[3],
	const float right[3],
	const float up[3],
	float spreadRad,
	float rx,
	float ry,
	float outDir[3] ) {
	float x, y, z, lenSq, len;
	if ( !outDir ) {
		return;
	}
	if ( !baseDir || !right || !up || !isfinite( spreadRad ) || !isfinite( rx ) || !isfinite( ry ) ) {
		outDir[0] = baseDir ? baseDir[0] : 1.0f;
		outDir[1] = baseDir ? baseDir[1] : 0.0f;
		outDir[2] = baseDir ? baseDir[2] : 0.0f;
		return;
	}
	if ( spreadRad < 0.0f ) spreadRad = 0.0f;
	if ( spreadRad > 0.35f ) spreadRad = 0.35f;
	x = baseDir[0] + right[0] * ( rx * spreadRad ) + up[0] * ( ry * spreadRad );
	y = baseDir[1] + right[1] * ( rx * spreadRad ) + up[1] * ( ry * spreadRad );
	z = baseDir[2] + right[2] * ( rx * spreadRad ) + up[2] * ( ry * spreadRad );
	lenSq = x * x + y * y + z * z;
	if ( lenSq <= 0.0001f ) {
		outDir[0] = baseDir[0];
		outDir[1] = baseDir[1];
		outDir[2] = baseDir[2];
		return;
	}
	len = sqrtf( lenSq );
	outDir[0] = x / len;
	outDir[1] = y / len;
	outDir[2] = z / len;
}

#endif /* G_SOFIA_BALLISTICS_MATH_H */
