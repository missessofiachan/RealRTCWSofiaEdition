#ifndef G_SOFIA_STEALTH_H
#define G_SOFIA_STEALTH_H

void G_SofiaStealthInit( void );
qboolean G_SofiaStealth_FilterSight( gentity_t *srcent, gentity_t *destent, qboolean rawVisible );
float G_SofiaStealth_ScaleAudibleRange( int srcnum, vec3_t pos, float range );
void G_SofiaStealth_OnPlayerFire( int weapon );
void G_SofiaStealth_OnGunfire( gentity_t *shooter, int weapon );
void G_SofiaStealth_OnDistractionLure( const vec3_t impactPos, int surfFlags, float baseRadius );
// TODO: Shootable lights (OnLightBroken)
void G_SofiaStealth_Tick( void );

#endif

void G_SofiaStealth_SetPlayerLight( float light01 );
qboolean G_SofiaStealth_IsPlayerInShadowOrSilent( const gentity_t *pl );
