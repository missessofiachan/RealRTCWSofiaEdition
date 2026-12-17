#ifndef G_SOFIA_BALLISTICS_H
#define G_SOFIA_BALLISTICS_H

#include "g_sofia_ballistics_math.h"

void G_SofiaBallistics_Init( void );
sofiaBallisticWeapon_t G_SofiaBallistics_MapWeapon( int weapon );
sofiaBallisticProfile_t G_SofiaBallistics_GetProfileForWeapon( int weapon );
qboolean G_SofiaBallistics_IsSubsonic( int weapon );
int G_SofiaBallistics_GetPelletCount( int weapon );
qboolean G_SofiaBallistics_Fire( gentity_t *ent, const vec3_t muzzlePos, const vec3_t aimEnd, float spread, int damage );
void G_SofiaBallistics_Tick( void );

#endif /* G_SOFIA_BALLISTICS_H */