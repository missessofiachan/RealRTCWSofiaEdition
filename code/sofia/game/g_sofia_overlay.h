#ifndef G_SOFIA_OVERLAY_H
#define G_SOFIA_OVERLAY_H

void G_SofiaOverlayInit( void );
void G_RegisterSecretScriptName( const char *name );
void G_MarkSecretScriptFound( const char *name );
void G_RegisterExitScriptName( const char *name );
void G_RegisterObjectiveScriptName( const char *name );
void G_MarkObjectiveScriptDone( const char *name );
void G_SendSofiaMarkers( void );
void G_SofiaOverlay_OnCampaignKill( gentity_t *self, gentity_t *attacker );

#endif
