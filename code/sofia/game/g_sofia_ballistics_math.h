#ifndef G_SOFIA_BALLISTICS_MATH_H
#define G_SOFIA_BALLISTICS_MATH_H

#include <math.h>

typedef enum {
	SOFIA_BALLISTIC_NONE = 0,

	/* Pistols & Revolvers */
	SOFIA_BALLISTIC_LUGER,
	SOFIA_BALLISTIC_SILENCER,
	SOFIA_BALLISTIC_COLT,
	SOFIA_BALLISTIC_TT33,
	SOFIA_BALLISTIC_REVOLVER,
	SOFIA_BALLISTIC_HDM,

	/* Submachine Guns */
	SOFIA_BALLISTIC_MP34,
	SOFIA_BALLISTIC_MP40,
	SOFIA_BALLISTIC_THOMPSON,
	SOFIA_BALLISTIC_STEN,
	SOFIA_BALLISTIC_PPSH,

	/* Rifles & Carbines */
	SOFIA_BALLISTIC_MAUSER,
	SOFIA_BALLISTIC_MOSIN,
	SOFIA_BALLISTIC_M1GARAND,
	SOFIA_BALLISTIC_G43,
	SOFIA_BALLISTIC_M1941,
	SOFIA_BALLISTIC_DELISLE,
	SOFIA_BALLISTIC_SNOOPER,

	/* Assault & Automatic Rifles */
	SOFIA_BALLISTIC_MP44,
	SOFIA_BALLISTIC_FG42,
	SOFIA_BALLISTIC_BAR,

	/* Shotguns */
	SOFIA_BALLISTIC_M97,
	SOFIA_BALLISTIC_AUTO5,
	SOFIA_BALLISTIC_M30,

	/* Machine Guns & Heavy */
	SOFIA_BALLISTIC_BROWNING,
	SOFIA_BALLISTIC_MG42M,
	SOFIA_BALLISTIC_VENOM
} sofiaBallisticWeapon_t;

typedef struct {
	int isBallistic;
	float muzzleSpeed;
	float gravityScale;
	float dragCoeff;
	float maxLifeSec;
	float zeroDist;
	int isSubsonic;
	int pelletCount;
	float spreadScale;
	float minDamageRatio;
} sofiaBallisticProfile_t;

static inline sofiaBallisticProfile_t SofiaBallistics_MakeProfile(
	int isBallistic,
	float muzzleSpeed,
	float gravityScale,
	float dragCoeff,
	float maxLifeSec,
	float zeroDist,
	int isSubsonic,
	int pelletCount,
	float spreadScale,
	float minDamageRatio ) {
	sofiaBallisticProfile_t p;
	p.isBallistic = isBallistic;
	p.muzzleSpeed = muzzleSpeed;
	p.gravityScale = gravityScale;
	p.dragCoeff = dragCoeff;
	p.maxLifeSec = maxLifeSec;
	p.zeroDist = zeroDist;
	p.isSubsonic = isSubsonic;
	p.pelletCount = pelletCount;
	p.spreadScale = spreadScale;
	p.minDamageRatio = minDamageRatio;
	return p;
}

static inline sofiaBallisticProfile_t SofiaBallistics_GetWeaponProfile(
	sofiaBallisticWeapon_t weapon,
	int includeSmallArms ) {
	int smallArmsOn = includeSmallArms ? 1 : 0;

	switch ( weapon ) {
	/* --- Rifles & Carbines --- */
	case SOFIA_BALLISTIC_MOSIN:
		/* 7.62x54mmR (~865 m/s) */
		return SofiaBallistics_MakeProfile( 1, 15100.0f, 0.32f, 0.065f, 1.8f, 1200.0f, 0, 1, 1.00f, 0.72f );
	case SOFIA_BALLISTIC_M1GARAND:
		/* .30-06 M2 Ball (~850 m/s) */
		return SofiaBallistics_MakeProfile( 1, 14850.0f, 0.33f, 0.068f, 1.8f, 1200.0f, 0, 1, 1.00f, 0.70f );
	case SOFIA_BALLISTIC_M1941:
		/* .30-06 22" barrel (~820 m/s) */
		return SofiaBallistics_MakeProfile( 1, 14300.0f, 0.34f, 0.070f, 1.8f, 1200.0f, 0, 1, 1.00f, 0.70f );
	case SOFIA_BALLISTIC_MAUSER:
		/* 7.92x57mm Mauser (~760 m/s) */
		return SofiaBallistics_MakeProfile( 1, 13300.0f, 0.35f, 0.070f, 1.8f, 1200.0f, 0, 1, 1.00f, 0.70f );
	case SOFIA_BALLISTIC_G43:
		/* 7.92x57mm semi-auto (~745 m/s) */
		return SofiaBallistics_MakeProfile( 1, 13000.0f, 0.36f, 0.075f, 1.6f, 1200.0f, 0, 1, 1.00f, 0.68f );
	case SOFIA_BALLISTIC_DELISLE:
		/* .45 ACP integrally suppressed (~250 m/s) - subsonic rainbow arc */
		return SofiaBallistics_MakeProfile( 1, 4400.0f, 0.85f, 0.220f, 1.2f, 600.0f, 1, 1, 0.90f, 0.55f );
	case SOFIA_BALLISTIC_SNOOPER:
		/* OSA M1S suppressed .30 cal */
		return SofiaBallistics_MakeProfile( 1, 8200.0f, 0.55f, 0.140f, 1.5f, 750.0f, 1, 1, 0.95f, 0.60f );

	/* --- Assault & Automatic Rifles --- */
	case SOFIA_BALLISTIC_BAR:
		/* .30-06 M1918A2 (~825 m/s) */
		return SofiaBallistics_MakeProfile( 1, 14400.0f, 0.35f, 0.072f, 1.6f, 1200.0f, 0, 1, 1.00f, 0.68f );
	case SOFIA_BALLISTIC_FG42:
		/* 7.92x57mm paratroop barrel (~740 m/s) */
		return SofiaBallistics_MakeProfile( 1, 12950.0f, 0.36f, 0.076f, 1.6f, 1200.0f, 0, 1, 1.00f, 0.68f );
	case SOFIA_BALLISTIC_MP44:
		/* 7.92x33mm Kurz (~685 m/s) */
		return SofiaBallistics_MakeProfile( 1, 12000.0f, 0.42f, 0.110f, 1.5f, 900.0f, 0, 1, 1.00f, 0.60f );

	/* --- Shotguns (12-gauge 00 buckshot) --- */
	case SOFIA_BALLISTIC_M30:
		/* M30 Luftwaffe Drilling - long choked barrels */
		return SofiaBallistics_MakeProfile( 1, 7600.0f, 0.65f, 0.420f, 0.70f, 0.0f, 0, 9, 0.78f, 0.38f );
	case SOFIA_BALLISTIC_M97:
		/* Winchester Model 1897 Trench Gun - 20" cylinder bore */
		return SofiaBallistics_MakeProfile( 1, 7200.0f, 0.70f, 0.450f, 0.65f, 0.0f, 0, 8, 1.05f, 0.35f );
	case SOFIA_BALLISTIC_AUTO5:
		/* Browning Auto-5 */
		return SofiaBallistics_MakeProfile( 1, 6900.0f, 0.72f, 0.460f, 0.65f, 0.0f, 0, 8, 0.95f, 0.35f );

	/* --- Machine Guns & Heavy Weapons --- */
	case SOFIA_BALLISTIC_BROWNING:
		/* M1919A6 .30-06 (~850 m/s) */
		return SofiaBallistics_MakeProfile( 1, 14850.0f, 0.34f, 0.070f, 1.8f, 1200.0f, 0, 1, 1.00f, 0.70f );
	case SOFIA_BALLISTIC_MG42M:
		/* MG 42 7.92x57mm (~750 m/s) */
		return SofiaBallistics_MakeProfile( 1, 13100.0f, 0.36f, 0.075f, 1.7f, 1200.0f, 0, 1, 1.00f, 0.68f );
	case SOFIA_BALLISTIC_VENOM:
		/* Fictional 12.7mm rotary cannon */
		return SofiaBallistics_MakeProfile( 1, 10500.0f, 0.50f, 0.110f, 1.5f, 900.0f, 0, 1, 1.00f, 0.65f );

	/* --- Submachine Guns --- */
	case SOFIA_BALLISTIC_PPSH:
		/* 7.62x25mm Tokarev (~488 m/s) */
		return SofiaBallistics_MakeProfile( smallArmsOn, 8550.0f, 0.58f, 0.180f, 1.1f, 700.0f, 0, 1, 1.00f, 0.50f );
	case SOFIA_BALLISTIC_MP34:
		/* 9x19mm long barrel (~415 m/s) */
		return SofiaBallistics_MakeProfile( smallArmsOn, 7250.0f, 0.65f, 0.210f, 1.0f, 650.0f, 0, 1, 1.00f, 0.48f );
	case SOFIA_BALLISTIC_MP40:
		/* 9x19mm (~400 m/s) */
		return SofiaBallistics_MakeProfile( smallArmsOn, 7000.0f, 0.68f, 0.220f, 1.0f, 650.0f, 0, 1, 1.00f, 0.48f );
	case SOFIA_BALLISTIC_STEN:
		/* Sten Mk II(S) suppressed 9mm (~300 m/s, subsonic) */
		return SofiaBallistics_MakeProfile( smallArmsOn, 5250.0f, 0.78f, 0.250f, 0.95f, 550.0f, 1, 1, 1.00f, 0.45f );
	case SOFIA_BALLISTIC_THOMPSON:
		/* M1A1 Thompson .45 ACP (~285 m/s, subsonic) */
		return SofiaBallistics_MakeProfile( smallArmsOn, 5000.0f, 0.80f, 0.240f, 0.95f, 550.0f, 1, 1, 1.00f, 0.50f );

	/* --- Pistols & Revolvers --- */
	case SOFIA_BALLISTIC_TT33:
		/* 7.62x25mm Tokarev (~420 m/s) */
		return SofiaBallistics_MakeProfile( smallArmsOn, 7350.0f, 0.65f, 0.200f, 1.0f, 500.0f, 0, 1, 1.00f, 0.50f );
	case SOFIA_BALLISTIC_LUGER:
		/* 9x19mm Parabellum (~350 m/s) */
		return SofiaBallistics_MakeProfile( smallArmsOn, 6100.0f, 0.72f, 0.230f, 0.95f, 450.0f, 0, 1, 1.00f, 0.48f );
	case SOFIA_BALLISTIC_SILENCER:
		/* Suppressed Luger subsonic 9mm (~295 m/s) */
		return SofiaBallistics_MakeProfile( smallArmsOn, 5150.0f, 0.80f, 0.250f, 0.90f, 450.0f, 1, 1, 1.00f, 0.45f );
	case SOFIA_BALLISTIC_HDM:
		/* High Standard HDM .22 LR suppressed (~290 m/s) */
		return SofiaBallistics_MakeProfile( smallArmsOn, 5100.0f, 0.82f, 0.280f, 0.85f, 450.0f, 1, 1, 0.90f, 0.40f );
	case SOFIA_BALLISTIC_COLT:
	case SOFIA_BALLISTIC_REVOLVER:
		/* .45 ACP M1911A1 / S&W M1917 (~253 m/s, subsonic) */
		return SofiaBallistics_MakeProfile( smallArmsOn, 4450.0f, 0.85f, 0.250f, 0.90f, 450.0f, 1, 1, 1.00f, 0.50f );

	case SOFIA_BALLISTIC_NONE:
	default:
		return SofiaBallistics_MakeProfile( 0, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0, 1, 1.0f, 1.0f );
	}
}

/* Legacy class-based fallback preserved for existing unit tests */
static inline sofiaBallisticProfile_t SofiaBallistics_GetProfile(
	int weapon,
	int isHeavy,
	int isRifle,
	int isShotgun,
	int isPumpShotgun ) {
	(void)weapon;
	if ( isShotgun ) {
		return isPumpShotgun
				   ? SofiaBallistics_GetWeaponProfile( SOFIA_BALLISTIC_M97, 1 )
				   : SofiaBallistics_GetWeaponProfile( SOFIA_BALLISTIC_AUTO5, 1 );
	}
	if ( isRifle ) {
		return SofiaBallistics_GetWeaponProfile( SOFIA_BALLISTIC_MAUSER, 1 );
	}
	if ( isHeavy ) {
		return SofiaBallistics_GetWeaponProfile( SOFIA_BALLISTIC_MG42M, 1 );
	}
	return SofiaBallistics_GetWeaponProfile( SOFIA_BALLISTIC_NONE, 1 );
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
		dragFactor = expf( -dragCoeff * dt );
		if ( dragFactor < 0.5f ) {
			dragFactor = 0.5f;
		}
		vel[0] *= dragFactor;
		vel[1] *= dragFactor;
		vel[2] *= dragFactor;
	}
	{
		float dvz = gravity * gravityScale * dt;
		outNextPos[0] = pos[0] + vel[0] * dt;
		outNextPos[1] = pos[1] + vel[1] * dt;
		outNextPos[2] = pos[2] + ( vel[2] - 0.5f * dvz ) * dt;
		vel[2] -= dvz;
	}
}

static inline float SofiaBallistics_DamageScale(
	float currentSpeed,
	float muzzleSpeed,
	float minDamageRatio ) {
	float ratio, energyScale;
	if ( !( muzzleSpeed > 1.0f ) || !( currentSpeed >= 0.0f ) ) {
		return 1.0f;
	}
	if ( minDamageRatio < 0.1f ) {
		minDamageRatio = 0.1f;
	}
	if ( minDamageRatio > 1.0f ) {
		minDamageRatio = 1.0f;
	}
	ratio = currentSpeed / muzzleSpeed;
	if ( ratio >= 1.0f ) {
		return 1.0f;
	}
	energyScale = 0.5f * ratio + 0.5f * ( ratio * ratio );
	if ( energyScale < minDamageRatio ) {
		return minDamageRatio;
	}
	return energyScale;
}

static inline float SofiaBallistics_CalcZeroOffsetZ(
	float muzzleSpeed,
	float gravity,
	float gravityScale,
	float zeroDist ) {
	float t;
	if ( !( muzzleSpeed > 1.0f ) || !( zeroDist > 0.0f ) || !( gravity > 0.0f ) || !( gravityScale > 0.0f ) ) {
		return 0.0f;
	}
	t = zeroDist / muzzleSpeed;
	return 0.5f * gravity * gravityScale * t * t;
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

