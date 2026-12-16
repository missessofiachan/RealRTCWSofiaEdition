#ifndef CG_SOFIA_ANIM_H
#define CG_SOFIA_ANIM_H

float CG_SofiaSmoothBacklerp( float linearBacklerp );
float CG_SofiaCalcBacklerp( int currentTime, int oldFrameTime, int frameTime );
float CG_SofiaCalcWeaponBacklerp( int currentTime, int oldFrameTime, int frameTime, const playerState_t *ps );
int CG_SofiaMinTransitionTime( int frameTime, int animTime, qboolean isFiring );
int CG_SofiaWeapTransitionTime( int frameTime, int animTime, int oldAnimation, int newAnimation );
qboolean CG_SofiaShouldSmoothWeapSwitch( int oldAnimation, int newAnimation );
void CG_SofiaTriggerBlastPunch( float intensity, int currentTime );
void CG_SofiaApplyBlastPunch( int currentTime, vec3_t angles, vec3_t origin, const vec3_t forward );

#endif /* CG_SOFIA_ANIM_H */
