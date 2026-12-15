#include "../../renderer/tr_local.h"
#include "tr_sofia_fbo.h"
#include "tr_sofia_fbo_math.h"

#ifndef GL_RGBA16F
#define GL_RGBA16F 0x881A
#endif
#ifndef GL_RGBA8
#define GL_RGBA8 0x8058
#endif
#ifndef GL_HALF_FLOAT
#define GL_HALF_FLOAT 0x140B
#endif
#ifndef GL_DEPTH24_STENCIL8
#define GL_DEPTH24_STENCIL8 0x88F0
#endif
#ifndef GL_DRAW_FRAMEBUFFER_BINDING
#define GL_DRAW_FRAMEBUFFER_BINDING 0x8CA6
#endif

static cvar_t *r_sofiaFbo = NULL;
static cvar_t *r_hdr = NULL;
static cvar_t *r_sofiaBloom = NULL;

typedef struct {
	qboolean initialized;
	qboolean active;
	qboolean hdrActive;
	int width;
	int height;
	int samples;
	GLuint sceneFbo;
	GLuint colorTexOrRb;
	GLuint depthRb;
	GLint prevDrawFbo;
	GLuint boundDrawFbo;
	GLuint boundReadFbo;
	qboolean bindingKnown;
} sofiaFboState_t;

static sofiaFboState_t g_sofiaFbo;

void R_SofiaFBO_RegisterCvars( void ) {
	r_sofiaFbo = ri.Cvar_Get( "r_sofiaFbo", "1", CVAR_ARCHIVE );
	r_hdr = ri.Cvar_Get( "r_hdr", "1", CVAR_ARCHIVE );
	r_sofiaBloom = ri.Cvar_Get( "r_sofiaBloom", "0", CVAR_ARCHIVE );
}

static void R_SofiaFBO_DestroyTargets( void ) {
	if ( qglBindFramebuffer ) {
		qglBindFramebuffer( GL_FRAMEBUFFER, 0 );
	}

	if ( g_sofiaFbo.depthRb && qglDeleteRenderbuffers ) {
		qglDeleteRenderbuffers( 1, &g_sofiaFbo.depthRb );
		g_sofiaFbo.depthRb = 0;
	}
	if ( g_sofiaFbo.colorTexOrRb ) {
		if ( g_sofiaFbo.samples > 0 && qglDeleteRenderbuffers ) {
			qglDeleteRenderbuffers( 1, &g_sofiaFbo.colorTexOrRb );
		} else if ( qglDeleteTextures ) {
			qglDeleteTextures( 1, &g_sofiaFbo.colorTexOrRb );
		}
		g_sofiaFbo.colorTexOrRb = 0;
	}
	if ( g_sofiaFbo.sceneFbo && qglDeleteFramebuffers ) {
		qglDeleteFramebuffers( 1, &g_sofiaFbo.sceneFbo );
		g_sofiaFbo.sceneFbo = 0;
	}

	g_sofiaFbo.active = qfalse;
	g_sofiaFbo.hdrActive = qfalse;
	g_sofiaFbo.boundDrawFbo = 0;
	g_sofiaFbo.boundReadFbo = 0;
	g_sofiaFbo.bindingKnown = qfalse;
}

static qboolean R_SofiaFBO_CreateTargets( int width, int height, qboolean useHdr, int samples ) {
	GLenum status;
	GLenum internalFormat = useHdr ? GL_RGBA16F : GL_RGBA8;

	qglGenFramebuffers( 1, &g_sofiaFbo.sceneFbo );
	qglBindFramebuffer( GL_FRAMEBUFFER, g_sofiaFbo.sceneFbo );

	if ( samples > 0 ) {
		qglGenRenderbuffers( 1, &g_sofiaFbo.colorTexOrRb );
		qglBindRenderbuffer( GL_RENDERBUFFER, g_sofiaFbo.colorTexOrRb );
		qglRenderbufferStorageMultisample( GL_RENDERBUFFER, samples, internalFormat, width, height );
		qglFramebufferRenderbuffer( GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, g_sofiaFbo.colorTexOrRb );

		qglGenRenderbuffers( 1, &g_sofiaFbo.depthRb );
		qglBindRenderbuffer( GL_RENDERBUFFER, g_sofiaFbo.depthRb );
		qglRenderbufferStorageMultisample( GL_RENDERBUFFER, samples, GL_DEPTH24_STENCIL8, width, height );
		qglFramebufferRenderbuffer( GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, g_sofiaFbo.depthRb );
		qglFramebufferRenderbuffer( GL_FRAMEBUFFER, GL_STENCIL_ATTACHMENT, GL_RENDERBUFFER, g_sofiaFbo.depthRb );
	} else {
		qglGenTextures( 1, &g_sofiaFbo.colorTexOrRb );
		qglBindTexture( GL_TEXTURE_2D, g_sofiaFbo.colorTexOrRb );
		qglTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR );
		qglTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR );
		qglTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE );
		qglTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE );
		qglTexImage2D( GL_TEXTURE_2D, 0, internalFormat, width, height, 0,
					   GL_RGBA, useHdr ? GL_HALF_FLOAT : GL_UNSIGNED_BYTE, NULL );
		qglFramebufferTexture2D( GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, g_sofiaFbo.colorTexOrRb, 0 );

		qglGenRenderbuffers( 1, &g_sofiaFbo.depthRb );
		qglBindRenderbuffer( GL_RENDERBUFFER, g_sofiaFbo.depthRb );
		qglRenderbufferStorage( GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, width, height );
		qglFramebufferRenderbuffer( GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, g_sofiaFbo.depthRb );
		qglFramebufferRenderbuffer( GL_FRAMEBUFFER, GL_STENCIL_ATTACHMENT, GL_RENDERBUFFER, g_sofiaFbo.depthRb );
	}

	status = qglCheckFramebufferStatus( GL_FRAMEBUFFER );
	qglBindFramebuffer( GL_FRAMEBUFFER, 0 );
	while ( qglGetError() != GL_NO_ERROR ) {
		/* clear any non-fatal GL error from probing */
	}

	if ( status != GL_FRAMEBUFFER_COMPLETE ) {
		R_SofiaFBO_DestroyTargets();
		return qfalse;
	}

	g_sofiaFbo.samples = samples;
	g_sofiaFbo.hdrActive = useHdr;
	return qtrue;
}

void R_SofiaFBO_Init( int width, int height ) {
	GLint maxSamples = 0;
	int reqSamples = 0;
	qboolean wantHdr;

	R_SofiaFBO_Shutdown();

	if ( width <= 0 || height <= 0 ) {
		return;
	}
	if ( !r_sofiaFbo || !r_sofiaFbo->integer ) {
		return;
	}
	if ( !glRefConfig.framebufferObject || !glRefConfig.framebufferBlit ||
		 !qglGenFramebuffers || !qglBindFramebuffer || !qglBlitFramebuffer ) {
		ri.Printf( PRINT_ALL, "Sofia FBO: framebuffer_object/blit unavailable, using default framebuffer\n" );
		return;
	}

	g_sofiaFbo.initialized = qtrue;
	g_sofiaFbo.width = width;
	g_sofiaFbo.height = height;

	if ( glRefConfig.framebufferMultisample && qglRenderbufferStorageMultisample &&
		 r_ext_multisample && r_ext_multisample->integer > 1 ) {
		qglGetIntegerv( GL_MAX_SAMPLES, &maxSamples );
		reqSamples = SofiaFBO_ClampSamples( r_ext_multisample->integer, (int)maxSamples );
	}

	wantHdr = ( r_hdr && r_hdr->integer ) ? qtrue : qfalse;

	if ( wantHdr && R_SofiaFBO_CreateTargets( width, height, qtrue, reqSamples ) ) {
		g_sofiaFbo.active = qtrue;
		return;
	}

	if ( R_SofiaFBO_CreateTargets( width, height, qfalse, reqSamples ) ) {
		g_sofiaFbo.active = qtrue;
		return;
	}

	ri.Printf( PRINT_WARNING, "Sofia FBO: incomplete, falling back to default framebuffer\n" );
	R_SofiaFBO_Shutdown();
}

void R_SofiaFBO_Shutdown( void ) {
	R_SofiaFBO_DestroyTargets();
	g_sofiaFbo.initialized = qfalse;
	g_sofiaFbo.width = 0;
	g_sofiaFbo.height = 0;
	g_sofiaFbo.samples = 0;
	g_sofiaFbo.prevDrawFbo = 0;
	g_sofiaFbo.boundDrawFbo = 0;
	g_sofiaFbo.boundReadFbo = 0;
	g_sofiaFbo.bindingKnown = qfalse;
}

qboolean R_SofiaFBO_IsActive( void ) {
	return ( g_sofiaFbo.active && r_sofiaFbo && r_sofiaFbo->integer ) ? qtrue : qfalse;
}

void R_SofiaFBO_BeginScene( int width, int height ) {
	qboolean wantHdr;

	if ( !r_sofiaFbo || !r_sofiaFbo->integer ) {
		return;
	}
	if ( !g_sofiaFbo.active ) {
		return;
	}

	wantHdr = ( r_hdr && r_hdr->integer ) ? qtrue : qfalse;
	if ( width != g_sofiaFbo.width || height != g_sofiaFbo.height || wantHdr != g_sofiaFbo.hdrActive ) {
		R_SofiaFBO_Init( width, height );
		if ( !g_sofiaFbo.active ) {
			return;
		}
	}

	qglGetIntegerv( GL_DRAW_FRAMEBUFFER_BINDING, &g_sofiaFbo.prevDrawFbo );
	if ( !g_sofiaFbo.bindingKnown || g_sofiaFbo.boundDrawFbo != g_sofiaFbo.sceneFbo || g_sofiaFbo.boundReadFbo != g_sofiaFbo.sceneFbo ) {
		qglBindFramebuffer( GL_FRAMEBUFFER, g_sofiaFbo.sceneFbo );
		g_sofiaFbo.boundDrawFbo = g_sofiaFbo.sceneFbo;
		g_sofiaFbo.boundReadFbo = g_sofiaFbo.sceneFbo;
		g_sofiaFbo.bindingKnown = qtrue;
	}
	qglClear( GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT );
}

void R_SofiaFBO_EndSceneAndPresent( int width, int height ) {
	if ( !R_SofiaFBO_IsActive() ) {
		return;
	}

	/* Resolve/blit offscreen scene into previous draw FBO before 2D HUD/overlay passes */
	if ( !g_sofiaFbo.bindingKnown || g_sofiaFbo.boundReadFbo != g_sofiaFbo.sceneFbo ) {
		qglBindFramebuffer( GL_READ_FRAMEBUFFER, g_sofiaFbo.sceneFbo );
		g_sofiaFbo.boundReadFbo = g_sofiaFbo.sceneFbo;
	}
	if ( !g_sofiaFbo.bindingKnown || g_sofiaFbo.boundDrawFbo != (GLuint)g_sofiaFbo.prevDrawFbo ) {
		qglBindFramebuffer( GL_DRAW_FRAMEBUFFER, (GLuint)g_sofiaFbo.prevDrawFbo );
		g_sofiaFbo.boundDrawFbo = (GLuint)g_sofiaFbo.prevDrawFbo;
	}
	qglBlitFramebuffer( 0, 0, g_sofiaFbo.width, g_sofiaFbo.height,
						0, 0, width, height,
						GL_COLOR_BUFFER_BIT, GL_LINEAR );
	qglBindFramebuffer( GL_FRAMEBUFFER, (GLuint)g_sofiaFbo.prevDrawFbo );
	g_sofiaFbo.boundDrawFbo = (GLuint)g_sofiaFbo.prevDrawFbo;
	g_sofiaFbo.boundReadFbo = (GLuint)g_sofiaFbo.prevDrawFbo;
	g_sofiaFbo.bindingKnown = qtrue;
}
