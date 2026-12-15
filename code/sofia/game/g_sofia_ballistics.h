#ifndef G_SOFIA_BALLISTICS_H
#define G_SOFIA_BALLISTICS_H

void G_SofiaBallistics_Init( void );
qboolean G_SofiaBallistics_Fire( gentity_t *ent, const vec3_t muzzlePos, const vec3_t aimEnd, float spread, int damage );
void G_SofiaBallistics_Tick( void );

#endif /* G_SOFIA_BALLISTICS_H */
