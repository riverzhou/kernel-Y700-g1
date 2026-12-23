/*
 * Optional EGL/GLES3 GPU path for the full-resolution still demosaic.
 *
 * The helper still builds as a static binary: libEGL/libGLESv2 are resolved
 * with dlopen(dlsym) only when --gpu is requested.  The GPU renders the same
 * bilinear SGRBG demosaic, gray-world AWB/saturation/tone curve and gamma as
 * demosaic_full(), directly into the rotated RGB output with glReadPixels.
 * Any failure returns -1 and the caller falls back to the CPU path.
 */
#include <EGL/egl.h>
#include <GLES3/gl3.h>
#include <dlfcn.h>

struct y700_gpu {
	void *egl_lib, *gles_lib;
	EGLDisplay dpy;
	EGLContext ctx;
	EGLDisplay (*eglGetDisplay)(EGLNativeDisplayType);
	EGLBoolean (*eglInitialize)(EGLDisplay, EGLint *, EGLint *);
	EGLBoolean (*eglBindAPI)(EGLenum);
	EGLBoolean (*eglChooseConfig)(EGLDisplay, const EGLint *, EGLConfig *, EGLint, EGLint *);
	EGLContext (*eglCreateContext)(EGLDisplay, EGLConfig, EGLContext, const EGLint *);
	EGLBoolean (*eglMakeCurrent)(EGLDisplay, EGLSurface, EGLSurface, EGLContext);
	EGLBoolean (*eglDestroyContext)(EGLDisplay, EGLContext);
	EGLBoolean (*eglTerminate)(EGLDisplay);

	const GLubyte *(*glGetString)(GLenum);
	GLenum (*glGetError)(void);
	GLuint (*glCreateShader)(GLenum);
	void (*glShaderSource)(GLuint, GLsizei, const GLchar *const *, const GLint *);
	void (*glCompileShader)(GLuint);
	void (*glGetShaderiv)(GLuint, GLenum, GLint *);
	void (*glGetShaderInfoLog)(GLuint, GLsizei, GLsizei *, GLchar *);
	GLuint (*glCreateProgram)(void);
	void (*glAttachShader)(GLuint, GLuint);
	void (*glBindAttribLocation)(GLuint, GLuint, const GLchar *);
	void (*glLinkProgram)(GLuint);
	void (*glGetProgramiv)(GLuint, GLenum, GLint *);
	void (*glGetProgramInfoLog)(GLuint, GLsizei, GLsizei *, GLchar *);
	void (*glUseProgram)(GLuint);
	void (*glDeleteShader)(GLuint);
	void (*glDeleteProgram)(GLuint);
	GLint (*glGetUniformLocation)(GLuint, const GLchar *);
	void (*glUniform1i)(GLint, GLint);
	void (*glUniform1f)(GLint, GLfloat);
	void (*glActiveTexture)(GLenum);
	void (*glGenTextures)(GLsizei, GLuint *);
	void (*glBindTexture)(GLenum, GLuint);
	void (*glTexImage2D)(GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum, GLenum, const void *);
	void (*glTexParameteri)(GLenum, GLenum, GLint);
	void (*glDeleteTextures)(GLsizei, const GLuint *);
	void (*glGenFramebuffers)(GLsizei, GLuint *);
	void (*glBindFramebuffer)(GLenum, GLuint);
	void (*glFramebufferTexture2D)(GLenum, GLenum, GLenum, GLuint, GLint);
	GLenum (*glCheckFramebufferStatus)(GLenum);
	void (*glDeleteFramebuffers)(GLsizei, const GLuint *);
	void (*glGenVertexArrays)(GLsizei, GLuint *);
	void (*glBindVertexArray)(GLuint);
	void (*glGenBuffers)(GLsizei, GLuint *);
	void (*glBindBuffer)(GLenum, GLuint);
	void (*glBufferData)(GLenum, GLsizeiptr, const void *, GLenum);
	void (*glEnableVertexAttribArray)(GLuint);
	void (*glVertexAttribPointer)(GLuint, GLint, GLenum, GLboolean, GLsizei, const void *);
	void (*glViewport)(GLint, GLint, GLsizei, GLsizei);
	void (*glDrawArrays)(GLenum, GLint, GLsizei);
	void (*glReadPixels)(GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, void *);
	void (*glFinish)(void);
	void (*glPixelStorei)(GLenum, GLint);

	GLuint program, vao, vbo;
	GLint u_raw, u_w, u_h, u_rot, u_gain_r, u_gain_b, u_low, u_high, u_sat, u_bggr;
	int failed;
};

static struct y700_gpu y700_gpu;

static const char *y700_gpu_vs =
	"#version 300 es\n"
	"in vec2 a_pos;\n"
	"void main() { gl_Position = vec4(a_pos, 0.0, 1.0); }\n";

static const char *y700_gpu_fs =
	"#version 300 es\n"
	"precision highp float;\n"
	"precision highp int;\n"
	"precision highp usampler2D;\n"
	"uniform usampler2D u_raw;\n"
	"uniform int u_w, u_h, u_rot, u_bggr;\n"
	"uniform float u_gain_r, u_gain_b, u_low, u_high, u_sat;\n"
	"out vec4 fragColor;\n"
	"float rawAt(int x, int y) {\n"
	"  x = clamp(x, 0, u_w - 1); y = clamp(y, 0, u_h - 1);\n"
	"  return float(texelFetch(u_raw, ivec2(x, y), 0).r);\n"
	"}\n"
	"void main() {\n"
	"  int dx = int(gl_FragCoord.x); int dy = int(gl_FragCoord.y);\n"
	"  int x, y;\n"
	"  if (u_rot == 90) { x = dy; y = u_h - 1 - dx; }\n"
	"  else if (u_rot == 180) { x = u_w - 1 - dx; y = u_h - 1 - dy; }\n"
	"  else if (u_rot == 270) { x = u_w - 1 - dy; y = dx; }\n"
	"  else { x = dx; y = dy; }\n"
	"  float r, g, b;\n"
	"  int py = y & 1, px = x & 1;\n"
	"  if (u_bggr != 0) {\n"
	"    if (py == 0 && px == 1) {\n"
	"      g = rawAt(x, y); r = 0.5 * (rawAt(x, y - 1) + rawAt(x, y + 1)); b = 0.5 * (rawAt(x - 1, y) + rawAt(x + 1, y));\n"
	"    } else if (py == 1 && px == 0) {\n"
	"      g = rawAt(x, y); r = 0.5 * (rawAt(x - 1, y) + rawAt(x + 1, y)); b = 0.5 * (rawAt(x, y - 1) + rawAt(x, y + 1));\n"
	"    } else if (py == 0) {\n"
	"      b = rawAt(x, y);\n"
	"      g = 0.25 * (rawAt(x - 1, y) + rawAt(x + 1, y) + rawAt(x, y - 1) + rawAt(x, y + 1));\n"
	"      r = 0.25 * (rawAt(x - 1, y - 1) + rawAt(x + 1, y - 1) + rawAt(x - 1, y + 1) + rawAt(x + 1, y + 1));\n"
	"    } else {\n"
	"      r = rawAt(x, y);\n"
	"      g = 0.25 * (rawAt(x - 1, y) + rawAt(x + 1, y) + rawAt(x, y - 1) + rawAt(x, y + 1));\n"
	"      b = 0.25 * (rawAt(x - 1, y - 1) + rawAt(x + 1, y - 1) + rawAt(x - 1, y + 1) + rawAt(x + 1, y + 1));\n"
	"    }\n"
	"  } else if (py == 0 && px == 0) {\n"
	"    g = rawAt(x, y);\n"
	"    r = 0.5 * (rawAt(x - 1, y) + rawAt(x + 1, y));\n"
	"    b = 0.5 * (rawAt(x, y - 1) + rawAt(x, y + 1));\n"
	"  } else if (py == 0) {\n"
	"    r = rawAt(x, y);\n"
	"    g = 0.25 * (rawAt(x - 1, y) + rawAt(x + 1, y) + rawAt(x, y - 1) + rawAt(x, y + 1));\n"
	"    b = 0.25 * (rawAt(x - 1, y - 1) + rawAt(x + 1, y - 1) + rawAt(x - 1, y + 1) + rawAt(x + 1, y + 1));\n"
	"  } else if (px == 0) {\n"
	"    b = rawAt(x, y);\n"
	"    g = 0.25 * (rawAt(x - 1, y) + rawAt(x + 1, y) + rawAt(x, y - 1) + rawAt(x, y + 1));\n"
	"    r = 0.25 * (rawAt(x - 1, y - 1) + rawAt(x + 1, y - 1) + rawAt(x - 1, y + 1) + rawAt(x + 1, y + 1));\n"
	"  } else {\n"
	"    g = rawAt(x, y);\n"
	"    r = 0.5 * (rawAt(x, y - 1) + rawAt(x, y + 1));\n"
	"    b = 0.5 * (rawAt(x - 1, y) + rawAt(x + 1, y));\n"
	"  }\n"
	"  float rr = r * u_gain_r, bb = b * u_gain_b, gg = g;\n"
	"  float gray = 0.299 * rr + 0.587 * gg + 0.114 * bb;\n"
	"  float v0 = clamp((gray + u_sat * (rr - gray) - u_low) / (u_high - u_low), 0.0, 1.0);\n"
	"  float v1 = clamp((gray + u_sat * (gg - gray) - u_low) / (u_high - u_low), 0.0, 1.0);\n"
	"  float v2 = clamp((gray + u_sat * (bb - gray) - u_low) / (u_high - u_low), 0.0, 1.0);\n"
	"  vec3 enc = pow(vec3(v0, v1, v2), vec3(1.0 / 2.2));\n"
	"  enc = floor(enc * 255.0 + 0.5) / 255.0;\n"
	"  fragColor = vec4(enc, 1.0);\n"
	"}\n";

static int y700_gpu_sym(void *lib, const char *name, void **dst)
{
	void *p = dlsym(lib, name);
	if (!p) {
		fprintf(stderr, "gpu: missing symbol %s: %s\n", name, dlerror());
		return -1;
	}
	memcpy(dst, &p, sizeof(p));
	return 0;
}

#define Y700_GPU_SYM(lib, field) \
	do { if (y700_gpu_sym((lib), #field, (void **)&y700_gpu.field)) return -1; } while (0)

static int y700_gpu_check(const char *where)
{
	GLenum e = y700_gpu.glGetError();
	if (e != GL_NO_ERROR) {
		fprintf(stderr, "gpu: GL error 0x%x at %s\n", (unsigned)e, where);
		return -1;
	}
	return 0;
}

static GLuint y700_gpu_compile(GLenum type, const char *src)
{
	GLuint s = y700_gpu.glCreateShader(type);
	if (!s)
		return 0;
	const GLchar *p = src;
	y700_gpu.glShaderSource(s, 1, &p, NULL);
	y700_gpu.glCompileShader(s);
	GLint ok = 0;
	y700_gpu.glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
	GLint n = 0;
	y700_gpu.glGetShaderiv(s, GL_INFO_LOG_LENGTH, &n);
	if (n > 1) {
		char *log = malloc((size_t)n);
		if (log) {
			y700_gpu.glGetShaderInfoLog(s, n, NULL, log);
			fprintf(stderr, "gpu shader (%s): %s\n",
				type == GL_VERTEX_SHADER ? "vs" : "fs", log);
			free(log);
		}
	}
	if (!ok) {
		y700_gpu.glDeleteShader(s);
		return 0;
	}
	return s;
}

static int y700_gpu_init(void)
{
	struct y700_gpu *g = &y700_gpu;
	if (g->ctx)
		return 0;
	if (g->failed)
		return -1;
	/* Mesa's surfaceless platform was verified to pick the Adreno FD650 GPU
	 * even when the helper is started over SSH (no X/Wayland display). */
	setenv("EGL_PLATFORM", "surfaceless", 1);
	g->egl_lib = dlopen("libEGL.so.1", RTLD_NOW | RTLD_LOCAL);
	g->gles_lib = dlopen("libGLESv2.so.2", RTLD_NOW | RTLD_LOCAL);
	if (!g->egl_lib || !g->gles_lib) {
		fprintf(stderr, "gpu: cannot load EGL/GLES: %s\n", dlerror());
		g->failed = 1;
		return -1;
	}
	Y700_GPU_SYM(g->egl_lib, eglGetDisplay);
	Y700_GPU_SYM(g->egl_lib, eglInitialize);
	Y700_GPU_SYM(g->egl_lib, eglBindAPI);
	Y700_GPU_SYM(g->egl_lib, eglChooseConfig);
	Y700_GPU_SYM(g->egl_lib, eglCreateContext);
	Y700_GPU_SYM(g->egl_lib, eglMakeCurrent);
	Y700_GPU_SYM(g->egl_lib, eglDestroyContext);
	Y700_GPU_SYM(g->egl_lib, eglTerminate);

	g->dpy = g->eglGetDisplay(EGL_DEFAULT_DISPLAY);
	EGLint maj = 0, min = 0;
	if (g->dpy == EGL_NO_DISPLAY || !g->eglInitialize(g->dpy, &maj, &min) ||
	    !g->eglBindAPI(EGL_OPENGL_ES_API)) {
		fprintf(stderr, "gpu: EGL init failed\n");
		g->failed = 1;
		return -1;
	}
	const EGLint cfg_attr[] = {
		EGL_SURFACE_TYPE, EGL_PBUFFER_BIT,
		EGL_RENDERABLE_TYPE, 0x40 /* EGL_OPENGL_ES3_BIT */,
		EGL_NONE
	};
	EGLConfig cfg = NULL;
	EGLint ncfg = 0;
	if (!g->eglChooseConfig(g->dpy, cfg_attr, &cfg, 1, &ncfg) || ncfg < 1) {
		fprintf(stderr, "gpu: no ES3 EGL config\n");
		g->failed = 1;
		return -1;
	}
	const EGLint ctx_attr[] = { EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE };
	g->ctx = g->eglCreateContext(g->dpy, cfg, EGL_NO_CONTEXT, ctx_attr);
	if (g->ctx == EGL_NO_CONTEXT ||
	    !g->eglMakeCurrent(g->dpy, EGL_NO_SURFACE, EGL_NO_SURFACE, g->ctx)) {
		fprintf(stderr, "gpu: EGL context failed\n");
		g->failed = 1;
		return -1;
	}
	Y700_GPU_SYM(g->gles_lib, glGetString);
	Y700_GPU_SYM(g->gles_lib, glGetError);
	Y700_GPU_SYM(g->gles_lib, glCreateShader);
	Y700_GPU_SYM(g->gles_lib, glShaderSource);
	Y700_GPU_SYM(g->gles_lib, glCompileShader);
	Y700_GPU_SYM(g->gles_lib, glGetShaderiv);
	Y700_GPU_SYM(g->gles_lib, glGetShaderInfoLog);
	Y700_GPU_SYM(g->gles_lib, glCreateProgram);
	Y700_GPU_SYM(g->gles_lib, glAttachShader);
	Y700_GPU_SYM(g->gles_lib, glBindAttribLocation);
	Y700_GPU_SYM(g->gles_lib, glLinkProgram);
	Y700_GPU_SYM(g->gles_lib, glGetProgramiv);
	Y700_GPU_SYM(g->gles_lib, glGetProgramInfoLog);
	Y700_GPU_SYM(g->gles_lib, glUseProgram);
	Y700_GPU_SYM(g->gles_lib, glDeleteShader);
	Y700_GPU_SYM(g->gles_lib, glDeleteProgram);
	Y700_GPU_SYM(g->gles_lib, glGetUniformLocation);
	Y700_GPU_SYM(g->gles_lib, glUniform1i);
	Y700_GPU_SYM(g->gles_lib, glUniform1f);
	Y700_GPU_SYM(g->gles_lib, glActiveTexture);
	Y700_GPU_SYM(g->gles_lib, glGenTextures);
	Y700_GPU_SYM(g->gles_lib, glBindTexture);
	Y700_GPU_SYM(g->gles_lib, glTexImage2D);
	Y700_GPU_SYM(g->gles_lib, glTexParameteri);
	Y700_GPU_SYM(g->gles_lib, glDeleteTextures);
	Y700_GPU_SYM(g->gles_lib, glGenFramebuffers);
	Y700_GPU_SYM(g->gles_lib, glBindFramebuffer);
	Y700_GPU_SYM(g->gles_lib, glFramebufferTexture2D);
	Y700_GPU_SYM(g->gles_lib, glCheckFramebufferStatus);
	Y700_GPU_SYM(g->gles_lib, glDeleteFramebuffers);
	Y700_GPU_SYM(g->gles_lib, glGenVertexArrays);
	Y700_GPU_SYM(g->gles_lib, glBindVertexArray);
	Y700_GPU_SYM(g->gles_lib, glGenBuffers);
	Y700_GPU_SYM(g->gles_lib, glBindBuffer);
	Y700_GPU_SYM(g->gles_lib, glBufferData);
	Y700_GPU_SYM(g->gles_lib, glEnableVertexAttribArray);
	Y700_GPU_SYM(g->gles_lib, glVertexAttribPointer);
	Y700_GPU_SYM(g->gles_lib, glViewport);
	Y700_GPU_SYM(g->gles_lib, glDrawArrays);
	Y700_GPU_SYM(g->gles_lib, glReadPixels);
	Y700_GPU_SYM(g->gles_lib, glFinish);
	Y700_GPU_SYM(g->gles_lib, glPixelStorei);

	const GLubyte *renderer = g->glGetString(GL_RENDERER);
	const GLubyte *glver = g->glGetString(GL_VERSION);
	fprintf(stderr, "gpu: EGL %d.%d renderer=%s version=%s\n", maj, min,
		renderer ? (const char *)renderer : "?",
		glver ? (const char *)glver : "?");

	GLuint vs = y700_gpu_compile(GL_VERTEX_SHADER, y700_gpu_vs);
	GLuint fs = y700_gpu_compile(GL_FRAGMENT_SHADER, y700_gpu_fs);
	if (!vs || !fs) {
		if (vs) g->glDeleteShader(vs);
		if (fs) g->glDeleteShader(fs);
		g->failed = 1;
		return -1;
	}
	g->program = g->glCreateProgram();
	g->glAttachShader(g->program, vs);
	g->glAttachShader(g->program, fs);
	g->glBindAttribLocation(g->program, 0, "a_pos");
	g->glLinkProgram(g->program);
	g->glDeleteShader(vs);
	g->glDeleteShader(fs);
	GLint ok = 0;
	g->glGetProgramiv(g->program, GL_LINK_STATUS, &ok);
	GLint n = 0;
	g->glGetProgramiv(g->program, GL_INFO_LOG_LENGTH, &n);
	if (!ok) {
		if (n > 1) {
			char *log = malloc((size_t)n);
			if (log) {
				g->glGetProgramInfoLog(g->program, n, NULL, log);
				fprintf(stderr, "gpu link: %s\n", log);
				free(log);
			}
		}
		g->failed = 1;
		return -1;
	}
	g->u_raw = g->glGetUniformLocation(g->program, "u_raw");
	g->u_w = g->glGetUniformLocation(g->program, "u_w");
	g->u_h = g->glGetUniformLocation(g->program, "u_h");
	g->u_rot = g->glGetUniformLocation(g->program, "u_rot");
	g->u_gain_r = g->glGetUniformLocation(g->program, "u_gain_r");
	g->u_gain_b = g->glGetUniformLocation(g->program, "u_gain_b");
	g->u_low = g->glGetUniformLocation(g->program, "u_low");
	g->u_high = g->glGetUniformLocation(g->program, "u_high");
	g->u_sat = g->glGetUniformLocation(g->program, "u_sat");
	g->u_bggr = g->glGetUniformLocation(g->program, "u_bggr");

	static const GLfloat quad[8] = { -1, -1, 1, -1, -1, 1, 1, 1 };
	g->glGenVertexArrays(1, &g->vao);
	g->glBindVertexArray(g->vao);
	g->glGenBuffers(1, &g->vbo);
	g->glBindBuffer(GL_ARRAY_BUFFER, g->vbo);
	g->glBufferData(GL_ARRAY_BUFFER, sizeof(quad), quad, GL_STATIC_DRAW);
	g->glEnableVertexAttribArray(0);
	g->glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, (const void *)0);
	return 0;
}

static int y700_gpu_full_stats(const uint16_t *px, unsigned int w, unsigned int h,
			       float *gain_rp, float *gain_bp,
			       float *lowp, float *highp, float *satp)
{
	double sr = 0, sg = 0, sb = 0;
	uint64_t nr = 0, ng = 0, nb = 0;
	for (unsigned int y = 0; y < h; y++) {
		for (unsigned int x = 0; x < w; x++) {
			uint16_t v = px[(size_t)y * w + x];
			if (!(y & 1) && !(x & 1)) { sg += v; ng++; }
			else if (!(y & 1)) { sr += v; nr++; }
			else if (!(x & 1)) { sb += v; nb++; }
			else { sg += v; ng++; }
		}
	}
	if (!nr || !ng || !nb)
		return -1;
	sr /= nr; sg /= ng; sb /= nb;
	float gain_r = sg > 0 ? (float)(sg / sr) : 1.0f;
	float gain_b = sg > 0 ? (float)(sg / sb) : 1.0f;
	if (gain_r < 0.5f) gain_r = 0.5f;
	if (gain_r > 2.0f) gain_r = 2.0f;
	if (gain_b < 0.5f) gain_b = 0.5f;
	if (gain_b > 2.0f) gain_b = 2.0f;
	size_t cap = 30000;
	float *hist = malloc(cap * sizeof(float));
	if (!hist)
		return -1;
	size_t k = 0;
	for (unsigned int y = 8; y < h && k < cap; y += 16)
		for (unsigned int x = 8; x < w && k < cap; x += 16)
			hist[k++] = px[(size_t)y * w + x];
	qsort(hist, k, sizeof(float), cmp_float);
	float low = hist[(k * 15) / 1000];
	float high = hist[(k * 970) / 1000];
	if (high - low < 8.0f)
		high = low + 8.0f;
	free(hist);
	float sat = (high - low) / 80.0f;
	if (sat < 0.15f) sat = 0.15f;
	if (sat > 1.0f) sat = 1.0f;
	*gain_rp = gain_r; *gain_bp = gain_b;
	*lowp = low; *highp = high; *satp = sat;
	return 0;
}

static int demosaic_full_gpu(const uint16_t *px, unsigned int w, unsigned int h,
			     unsigned int rotation, struct rgb_image *out, int bggr)
{
	struct y700_gpu *g = &y700_gpu;
	if (y700_gpu_init())
		return -1;
	if (!g->program)
		return -1;
	float gain_r, gain_b, low, high, sat;
	if (y700_gpu_full_stats(px, w, h, &gain_r, &gain_b, &low, &high, &sat))
		return -1;
	unsigned int rw = (rotation == 90 || rotation == 270) ? h : w;
	unsigned int rh = (rotation == 90 || rotation == 270) ? w : h;
	out->data = malloc((size_t)rw * rh * 3);
	if (!out->data)
		return -1;
	out->w = rw; out->h = rh;
	GLuint tin = 0, tout = 0, fb = 0;
	g->glGenTextures(1, &tin);
	g->glGenTextures(1, &tout);
	g->glGenFramebuffers(1, &fb);
	g->glActiveTexture(GL_TEXTURE0);
	g->glBindTexture(GL_TEXTURE_2D, tin);
	g->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
	g->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
	g->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
	g->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
	g->glTexImage2D(GL_TEXTURE_2D, 0, GL_R16UI, (GLsizei)w, (GLsizei)h, 0,
			GL_RED_INTEGER, GL_UNSIGNED_SHORT, px);
	if (y700_gpu_check("upload raw R16UI"))
		goto fail;
	g->glBindTexture(GL_TEXTURE_2D, tout);
	g->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
	g->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
	g->glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, (GLsizei)rw, (GLsizei)rh,
			0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
	g->glBindFramebuffer(GL_FRAMEBUFFER, fb);
	g->glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
				  GL_TEXTURE_2D, tout, 0);
	GLenum fbs = g->glCheckFramebufferStatus(GL_FRAMEBUFFER);
	if (fbs != GL_FRAMEBUFFER_COMPLETE) {
		fprintf(stderr, "gpu: FBO incomplete 0x%x\n", (unsigned)fbs);
		goto fail;
	}
	g->glUseProgram(g->program);
	g->glBindVertexArray(g->vao);
	g->glActiveTexture(GL_TEXTURE0);
	g->glBindTexture(GL_TEXTURE_2D, tin);
	g->glUniform1i(g->u_raw, 0);
	g->glUniform1i(g->u_w, (GLint)w);
	g->glUniform1i(g->u_h, (GLint)h);
	g->glUniform1i(g->u_rot, (GLint)rotation);
	g->glUniform1f(g->u_gain_r, gain_r);
	g->glUniform1f(g->u_gain_b, gain_b);
	g->glUniform1f(g->u_low, low);
	g->glUniform1f(g->u_high, high);
	g->glUniform1f(g->u_sat, sat);
	g->glUniform1i(g->u_bggr, bggr);
	g->glViewport(0, 0, (GLsizei)rw, (GLsizei)rh);
	g->glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
	g->glFinish();
	if (y700_gpu_check("draw") == 0) {
		uint8_t *rgba = malloc((size_t)rw * rh * 4);
		if (!rgba)
			goto fail;
		g->glPixelStorei(GL_PACK_ALIGNMENT, 1);
		g->glReadPixels(0, 0, (GLsizei)rw, (GLsizei)rh, GL_RGBA,
				GL_UNSIGNED_BYTE, rgba);
		g->glFinish();
		if (y700_gpu_check("readback RGBA")) {
			free(rgba);
			goto fail;
		}
		size_t np = (size_t)rw * rh;
		for (size_t i = 0; i < np; i++) {
			out->data[i * 3 + 0] = rgba[i * 4 + 0];
			out->data[i * 3 + 1] = rgba[i * 4 + 1];
			out->data[i * 3 + 2] = rgba[i * 4 + 2];
		}
		free(rgba);
	}
	g->glBindFramebuffer(GL_FRAMEBUFFER, 0);
	g->glDeleteFramebuffers(1, &fb);
	g->glDeleteTextures(1, &tin);
	g->glDeleteTextures(1, &tout);
	fprintf(stderr, "isp(gpu): awb R=%.3f B=%.3f tone=[%.1f..%.1f] rot=%u\n",
		gain_r, gain_b, low, high, rotation);
	return 0;
fail:
	g->glBindFramebuffer(GL_FRAMEBUFFER, 0);
	g->glDeleteFramebuffers(1, &fb);
	g->glDeleteTextures(1, &tin);
	g->glDeleteTextures(1, &tout);
	free(out->data);
	out->data = NULL;
	return -1;
}
