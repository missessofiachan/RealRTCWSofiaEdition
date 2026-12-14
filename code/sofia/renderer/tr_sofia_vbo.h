#ifndef TR_SOFIA_VBO_H
#define TR_SOFIA_VBO_H

void R_SofiaVBO_BuildWorld( world_t *world );
void R_SofiaVBO_Shutdown( void );
qboolean RB_SofiaVBO_TryDrawFace( const srfSurfaceFace_t *face, const shader_t *shader, int dlightBits, int fogIndex );

#endif /* TR_SOFIA_VBO_H */
