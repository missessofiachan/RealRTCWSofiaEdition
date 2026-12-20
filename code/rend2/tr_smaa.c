#include "tr_local.h"
#include "tr_smaa_lut.h"
#include "tr_smaa_shader.h"

#ifndef GL_RG8
#define GL_RG8 0x822B
#endif
#ifndef GL_RG
#define GL_RG 0x8227
#endif
#ifndef GL_R8
#define GL_R8 0x8229
#endif

static const char *kSmaaConfig =
	"#version 130\n"
	"uniform vec4 metrics;\n"
	"#define SMAA_RT_METRICS metrics\n"
	"#define SMAA_GLSL_3\n"
	"#define SMAA_THRESHOLD 0.05\n"
	"#define SMAA_MAX_SEARCH_STEPS 16\n"
	"#define SMAA_MAX_SEARCH_STEPS_DIAG 8\n"
	"#define SMAA_CORNER_ROUNDING 25\n";

static const char *kSmaaPassVS[3] = {
	"in vec4 attr_Position;\n"
	"out vec2 uv;\n"
	"out vec4 o[3];\n"
	"void main() {\n"
	"  gl_Position = attr_Position;\n"
	"  uv = attr_Position.xy * 0.5 + 0.5;\n"
	"  SMAAEdgeDetectionVS(uv, o);\n"
	"}\n",

	"in vec4 attr_Position;\n"
	"out vec2 uv;\n"
	"out vec2 pix;\n"
	"out vec4 o[3];\n"
	"void main() {\n"
	"  gl_Position = attr_Position;\n"
	"  uv = attr_Position.xy * 0.5 + 0.5;\n"
	"  SMAABlendingWeightCalculationVS(uv, pix, o);\n"
	"}\n",

	"in vec4 attr_Position;\n"
	"out vec2 uv;\n"
	"out vec4 o;\n"
	"void main() {\n"
	"  gl_Position = attr_Position;\n"
	"  uv = attr_Position.xy * 0.5 + 0.5;\n"
	"  SMAANeighborhoodBlendingVS(uv, o);\n"
	"}\n"
};

static const char *kSmaaPassFS[3] = {
	"uniform sampler2D t0;\n"
	"in vec2 uv;\n"
	"in vec4 o[3];\n"
	"out vec4 out_Color;\n"
	"void main() {\n"
	"  out_Color = vec4(SMAALumaEdgeDetectionPS(uv, o, t0), 0.0, 0.0);\n"
	"}\n",

	"uniform sampler2D t0;\n"
	"uniform sampler2D t1;\n"
	"uniform sampler2D t2;\n"
	"in vec2 uv;\n"
	"in vec2 pix;\n"
	"in vec4 o[3];\n"
	"out vec4 out_Color;\n"
	"void main() {\n"
	"  out_Color = SMAABlendingWeightCalculationPS(uv, pix, o, t0, t1, t2, vec4(0.0));\n"
	"}\n",

	"uniform sampler2D t0;\n"
	"uniform sampler2D t1;\n"
	"in vec2 uv;\n"
	"in vec4 o;\n"
	"out vec4 out_Color;\n"
	"void main() {\n"
	"  out_Color = SMAANeighborhoodBlendingPS(uv, o, t0, t1);\n"
	"}\n"
};

static struct {
	qboolean initialized;
	qboolean usable;
	GLuint   programs[3];
	GLint    metricsLoc[3];
	GLuint   colorTex;
	GLuint   edgesTex;
	GLuint   weightsTex;
	GLuint   areaTex;
	GLuint   searchTex;
	GLuint   edgesFbo;
	GLuint   weightsFbo;
	int      width;
	int      height;
	qboolean gammaInit;
	qboolean gammaUsable;
	GLuint   gammaProg;
	GLint    gammaLoc;
	GLuint   gammaTex;
	int      gammaW;
	int      gammaH;
} s_smaa;

static GLuint SMAA_CompileStage(GLenum type, const char *mainSrc) {
	const char *sources[SMAA_SHADER_CHUNK_COUNT + 3];
	GLuint shader;
	GLint compiled = 0;
	int i;

	sources[0] = kSmaaConfig;
	sources[1] = (type == GL_VERTEX_SHADER) ? "#define SMAA_INCLUDE_PS 0\n" : "#define SMAA_INCLUDE_VS 0\n";
	for (i = 0; i < SMAA_SHADER_CHUNK_COUNT; i++) {
		sources[2 + i] = kSmaaShaderChunks[i];
	}
	sources[2 + SMAA_SHADER_CHUNK_COUNT] = mainSrc;

	shader = qglCreateShader(type);
	qglShaderSource(shader, SMAA_SHADER_CHUNK_COUNT + 3, sources, NULL);
	qglCompileShader(shader);
	qglGetShaderiv(shader, GL_COMPILE_STATUS, &compiled);
	if (!compiled) {
		char log[1024];
		qglGetShaderInfoLog(shader, sizeof(log), NULL, log);
		ri.Printf(PRINT_WARNING, "SMAA: shader compile failed: %s\n", log);
		qglDeleteShader(shader);
		return 0;
	}
	return shader;
}

static GLuint SMAA_LinkProgram(int pass) {
	GLuint vs = SMAA_CompileStage(GL_VERTEX_SHADER, kSmaaPassVS[pass]);
	GLuint fs = SMAA_CompileStage(GL_FRAGMENT_SHADER, kSmaaPassFS[pass]);
	GLuint prog;
	GLint linked = 0;

	if (!vs || !fs) {
		if (vs) qglDeleteShader(vs);
		if (fs) qglDeleteShader(fs);
		return 0;
	}

	prog = qglCreateProgram();
	qglAttachShader(prog, vs);
	qglAttachShader(prog, fs);
	qglBindAttribLocation(prog, ATTR_INDEX_POSITION, "attr_Position");
	qglLinkProgram(prog);
	qglDetachShader(prog, vs);
	qglDetachShader(prog, fs);
	qglDeleteShader(vs);
	qglDeleteShader(fs);

	qglGetProgramiv(prog, GL_LINK_STATUS, &linked);
	if (!linked) {
		char log[1024];
		qglGetProgramInfoLog(prog, sizeof(log), NULL, log);
		ri.Printf(PRINT_WARNING, "SMAA: program link failed: %s\n", log);
		qglDeleteProgram(prog);
		return 0;
	}
	return prog;
}

static void SMAA_AllocTex(GLuint tex, GLint internalFormat, GLsizei w, GLsizei h, GLenum format, const void *data) {
	qglBindTexture(GL_TEXTURE_2D, tex);
	qglTexImage2D(GL_TEXTURE_2D, 0, internalFormat, w, h, 0, format, GL_UNSIGNED_BYTE, data);
	qglTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
	qglTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	qglTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
	qglTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
}

static qboolean SMAA_Init(void) {
	static const char *samplers[3] = { "t0", "t1", "t2" };
	int i, u;

	s_smaa.initialized = qtrue;
	s_smaa.usable = qfalse;

	if (!QGL_VERSION_ATLEAST(3, 0) || !glRefConfig.framebufferObject) {
		return qfalse;
	}

	for (i = 0; i < 3; i++) {
		s_smaa.programs[i] = SMAA_LinkProgram(i);
		if (!s_smaa.programs[i]) {
			R_SMAA_Shutdown();
			s_smaa.initialized = qtrue;
			return qfalse;
		}
		qglUseProgram(s_smaa.programs[i]);
		for (u = 0; u < 3; u++) {
			GLint loc = qglGetUniformLocation(s_smaa.programs[i], samplers[u]);
			if (loc >= 0) {
				qglUniform1i(loc, u);
			}
		}
		s_smaa.metricsLoc[i] = qglGetUniformLocation(s_smaa.programs[i], "metrics");
	}
	qglUseProgram(0);

	qglGenTextures(1, &s_smaa.colorTex);
	qglGenTextures(1, &s_smaa.edgesTex);
	qglGenTextures(1, &s_smaa.weightsTex);
	qglGenTextures(1, &s_smaa.areaTex);
	qglGenTextures(1, &s_smaa.searchTex);
	qglGenFramebuffers(1, &s_smaa.edgesFbo);
	qglGenFramebuffers(1, &s_smaa.weightsFbo);

	qglActiveTexture(GL_TEXTURE0);
	SMAA_AllocTex(s_smaa.areaTex, GL_RG8, 160, 560, GL_RG, kSmaaArea);
	SMAA_AllocTex(s_smaa.searchTex, GL_R8, 64, 16, GL_RED, kSmaaSearch);

	s_smaa.width = 0;
	s_smaa.height = 0;
	s_smaa.usable = qtrue;
	return qtrue;
}

static qboolean SMAA_Resize(int w, int h) {
	qboolean ok = qtrue;

	s_smaa.width = w;
	s_smaa.height = h;

	qglActiveTexture(GL_TEXTURE0);
	SMAA_AllocTex(s_smaa.colorTex, GL_RGBA8, w, h, GL_RGBA, NULL);
	SMAA_AllocTex(s_smaa.edgesTex, GL_RG8, w, h, GL_RG, NULL);
	SMAA_AllocTex(s_smaa.weightsTex, GL_RGBA8, w, h, GL_RGBA, NULL);

	qglBindFramebuffer(GL_FRAMEBUFFER, s_smaa.edgesFbo);
	qglFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, s_smaa.edgesTex, 0);
	if (qglCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
		ok = qfalse;
	}

	qglBindFramebuffer(GL_FRAMEBUFFER, s_smaa.weightsFbo);
	qglFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, s_smaa.weightsTex, 0);
	if (qglCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
		ok = qfalse;
	}

	qglBindFramebuffer(GL_FRAMEBUFFER, 0);
	glState.currentFBO = NULL;
	return ok;
}

void R_SMAA_Shutdown(void) {
	int i;

	for (i = 0; i < 3; i++) {
		if (s_smaa.programs[i]) {
			qglDeleteProgram(s_smaa.programs[i]);
			s_smaa.programs[i] = 0;
		}
	}
	if (s_smaa.colorTex)   { qglDeleteTextures(1, &s_smaa.colorTex);   s_smaa.colorTex = 0; }
	if (s_smaa.edgesTex)   { qglDeleteTextures(1, &s_smaa.edgesTex);   s_smaa.edgesTex = 0; }
	if (s_smaa.weightsTex) { qglDeleteTextures(1, &s_smaa.weightsTex); s_smaa.weightsTex = 0; }
	if (s_smaa.areaTex)    { qglDeleteTextures(1, &s_smaa.areaTex);    s_smaa.areaTex = 0; }
	if (s_smaa.searchTex)  { qglDeleteTextures(1, &s_smaa.searchTex);  s_smaa.searchTex = 0; }
	if (s_smaa.edgesFbo)   { qglDeleteFramebuffers(1, &s_smaa.edgesFbo);   s_smaa.edgesFbo = 0; }
	if (s_smaa.weightsFbo) { qglDeleteFramebuffers(1, &s_smaa.weightsFbo); s_smaa.weightsFbo = 0; }

	s_smaa.width = 0;
	s_smaa.height = 0;
	s_smaa.initialized = qfalse;
	s_smaa.usable = qfalse;

	if (s_smaa.gammaProg) { qglDeleteProgram(s_smaa.gammaProg); s_smaa.gammaProg = 0; }
	if (s_smaa.gammaTex)  { qglDeleteTextures(1, &s_smaa.gammaTex); s_smaa.gammaTex = 0; }
	s_smaa.gammaW = 0;
	s_smaa.gammaH = 0;
	s_smaa.gammaInit = qfalse;
	s_smaa.gammaUsable = qfalse;
}

void RB_SMAA_Apply(int vx, int vy, int vw, int vh) {
	vec4_t quadVerts[4];
	vec2_t texCoords[4];
	float fw, fh;

	if (vw < 1 || vh < 1) {
		return;
	}
	if (!s_smaa.initialized && !SMAA_Init()) {
		return;
	}
	if (!s_smaa.usable) {
		return;
	}
	if ((vw != s_smaa.width || vh != s_smaa.height) && !SMAA_Resize(vw, vh)) {
		s_smaa.usable = qfalse;
		return;
	}

	VectorSet4(quadVerts[0], -1.0f,  1.0f, 0.0f, 1.0f);
	VectorSet4(quadVerts[1],  1.0f,  1.0f, 0.0f, 1.0f);
	VectorSet4(quadVerts[2],  1.0f, -1.0f, 0.0f, 1.0f);
	VectorSet4(quadVerts[3], -1.0f, -1.0f, 0.0f, 1.0f);
	texCoords[0][0] = 0.0f; texCoords[0][1] = 1.0f;
	texCoords[1][0] = 1.0f; texCoords[1][1] = 1.0f;
	texCoords[2][0] = 1.0f; texCoords[2][1] = 0.0f;
	texCoords[3][0] = 0.0f; texCoords[3][1] = 0.0f;

	fw = (float)vw;
	fh = (float)vh;

	GL_State(GLS_DEPTHTEST_DISABLE);
	GL_Cull(CT_TWO_SIDED);
	qglDisable(GL_SCISSOR_TEST);
	qglColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);

	qglBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
	qglActiveTexture(GL_TEXTURE0);
	qglBindTexture(GL_TEXTURE_2D, s_smaa.colorTex);
	qglCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, vx, vy, vw, vh);

	qglViewport(0, 0, vw, vh);
	qglClearColor(0.0f, 0.0f, 0.0f, 0.0f);

	/* Pass 0: Edge detection */
	qglBindFramebuffer(GL_FRAMEBUFFER, s_smaa.edgesFbo);
	qglClear(GL_COLOR_BUFFER_BIT);
	qglUseProgram(s_smaa.programs[0]);
	qglUniform4f(s_smaa.metricsLoc[0], 1.0f / fw, 1.0f / fh, fw, fh);
	RB_InstantQuad2(quadVerts, texCoords);

	/* Pass 1: Blending weight calculation */
	qglBindFramebuffer(GL_FRAMEBUFFER, s_smaa.weightsFbo);
	qglClear(GL_COLOR_BUFFER_BIT);
	qglActiveTexture(GL_TEXTURE0); qglBindTexture(GL_TEXTURE_2D, s_smaa.edgesTex);
	qglActiveTexture(GL_TEXTURE1); qglBindTexture(GL_TEXTURE_2D, s_smaa.areaTex);
	qglActiveTexture(GL_TEXTURE2); qglBindTexture(GL_TEXTURE_2D, s_smaa.searchTex);
	qglUseProgram(s_smaa.programs[1]);
	qglUniform4f(s_smaa.metricsLoc[1], 1.0f / fw, 1.0f / fh, fw, fh);
	RB_InstantQuad2(quadVerts, texCoords);

	/* Pass 2: Neighborhood blending back to default framebuffer */
	qglBindFramebuffer(GL_FRAMEBUFFER, 0);
	glState.currentFBO = NULL;
	qglViewport(vx, vy, vw, vh);
	qglActiveTexture(GL_TEXTURE0); qglBindTexture(GL_TEXTURE_2D, s_smaa.colorTex);
	qglActiveTexture(GL_TEXTURE1); qglBindTexture(GL_TEXTURE_2D, s_smaa.weightsTex);
	qglActiveTexture(GL_TEXTURE2); qglBindTexture(GL_TEXTURE_2D, 0);
	qglUseProgram(s_smaa.programs[2]);
	qglUniform4f(s_smaa.metricsLoc[2], 1.0f / fw, 1.0f / fh, fw, fh);
	RB_InstantQuad2(quadVerts, texCoords);

	qglUseProgram(0);
	qglActiveTexture(GL_TEXTURE0);
	qglEnable(GL_SCISSOR_TEST);
	qglScissor(vx, vy, vw, vh);
}

void RB_ApplySoftwareGamma(void) {
	vec4_t quadVerts[4];
	vec2_t texCoords[4];
	float gammaVal;

	if (glConfig.deviceSupportsGamma || !glRefConfig.framebufferObject || !QGL_VERSION_ATLEAST(3, 0)) {
		return;
	}
	gammaVal = Com_Clamp(0.5f, 3.0f, r_gamma->value);
	if (fabsf(gammaVal - 1.0f) <= 0.001f) {
		return;
	}
	if (glConfig.vidWidth < 1 || glConfig.vidHeight < 1) {
		return;
	}

	if (!s_smaa.gammaInit) {
		static const char *vsSrc =
			"#version 130\n"
			"in vec4 attr_Position;\n"
			"out vec2 uv;\n"
			"void main() { gl_Position = attr_Position; uv = attr_Position.xy * 0.5 + 0.5; }\n";
		static const char *fsSrc =
			"#version 130\n"
			"uniform sampler2D t0;\n"
			"uniform float u_InvGamma;\n"
			"in vec2 uv;\n"
			"out vec4 out_Color;\n"
			"void main() {\n"
			"  vec3 c = max(texture(t0, uv).rgb, vec3(0.0));\n"
			"  out_Color = vec4(pow(c, vec3(u_InvGamma)), 1.0);\n"
			"}\n";
		GLuint vs = qglCreateShader(GL_VERTEX_SHADER);
		GLuint fs = qglCreateShader(GL_FRAGMENT_SHADER);
		GLint ok = 0;

		s_smaa.gammaInit = qtrue;
		s_smaa.gammaUsable = qfalse;
		qglShaderSource(vs, 1, &vsSrc, NULL);
		qglCompileShader(vs);
		qglShaderSource(fs, 1, &fsSrc, NULL);
		qglCompileShader(fs);
		s_smaa.gammaProg = qglCreateProgram();
		qglAttachShader(s_smaa.gammaProg, vs);
		qglAttachShader(s_smaa.gammaProg, fs);
		qglBindAttribLocation(s_smaa.gammaProg, ATTR_INDEX_POSITION, "attr_Position");
		qglLinkProgram(s_smaa.gammaProg);
		qglDetachShader(s_smaa.gammaProg, vs);
		qglDetachShader(s_smaa.gammaProg, fs);
		qglDeleteShader(vs);
		qglDeleteShader(fs);
		qglGetProgramiv(s_smaa.gammaProg, GL_LINK_STATUS, &ok);
		if (!ok) {
			qglDeleteProgram(s_smaa.gammaProg);
			s_smaa.gammaProg = 0;
			return;
		}
		qglUseProgram(s_smaa.gammaProg);
		qglUniform1i(qglGetUniformLocation(s_smaa.gammaProg, "t0"), 0);
		s_smaa.gammaLoc = qglGetUniformLocation(s_smaa.gammaProg, "u_InvGamma");
		qglUseProgram(0);
		qglGenTextures(1, &s_smaa.gammaTex);
		s_smaa.gammaUsable = qtrue;
	}
	if (!s_smaa.gammaUsable) {
		return;
	}

	if (glConfig.vidWidth != s_smaa.gammaW || glConfig.vidHeight != s_smaa.gammaH) {
		s_smaa.gammaW = glConfig.vidWidth;
		s_smaa.gammaH = glConfig.vidHeight;
		qglActiveTexture(GL_TEXTURE0);
		SMAA_AllocTex(s_smaa.gammaTex, GL_RGBA8, s_smaa.gammaW, s_smaa.gammaH, GL_RGBA, NULL);
	}

	VectorSet4(quadVerts[0], -1.0f,  1.0f, 0.0f, 1.0f);
	VectorSet4(quadVerts[1],  1.0f,  1.0f, 0.0f, 1.0f);
	VectorSet4(quadVerts[2],  1.0f, -1.0f, 0.0f, 1.0f);
	VectorSet4(quadVerts[3], -1.0f, -1.0f, 0.0f, 1.0f);
	texCoords[0][0] = 0.0f; texCoords[0][1] = 1.0f;
	texCoords[1][0] = 1.0f; texCoords[1][1] = 1.0f;
	texCoords[2][0] = 1.0f; texCoords[2][1] = 0.0f;
	texCoords[3][0] = 0.0f; texCoords[3][1] = 0.0f;

	GL_State(GLS_DEPTHTEST_DISABLE);
	GL_Cull(CT_TWO_SIDED);
	qglDisable(GL_SCISSOR_TEST);
	qglColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);

	qglBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
	qglActiveTexture(GL_TEXTURE0);
	qglBindTexture(GL_TEXTURE_2D, s_smaa.gammaTex);
	qglCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, glConfig.vidWidth, glConfig.vidHeight);

	qglBindFramebuffer(GL_FRAMEBUFFER, 0);
	glState.currentFBO = NULL;
	qglViewport(0, 0, glConfig.vidWidth, glConfig.vidHeight);
	qglUseProgram(s_smaa.gammaProg);
	qglUniform1f(s_smaa.gammaLoc, 1.0f / gammaVal);
	RB_InstantQuad2(quadVerts, texCoords);

	qglUseProgram(0);
	qglEnable(GL_SCISSOR_TEST);
}
