/*
 * Optional GPU path for the 30 fps 4x4-binned preview.
 * Included after y700-cam-gpu.inc; shares its EGL context/function table.
 */
struct y700_gpu_bin4 {
	GLuint program;
	GLint raw, stride, bw, bh, rot, raw_h, bggr;
	GLint gain_r, gain_b, low, high, sat;
};

static struct y700_gpu_bin4 y700_bin4;
static int y700_bin4_failed;

static const char *y700_gpu_bin4_fs =
	"#version 300 es\n"
	"precision highp float;\n"
	"precision highp int;\n"
	"precision highp usampler2D;\n"
	"uniform usampler2D u_raw;\n"
	"uniform int u_stride, u_bw, u_bh, u_rot, u_raw_h, u_bggr;\n"
	"uniform float u_gain_r, u_gain_b, u_low, u_high, u_sat;\n"
	"out vec4 fragColor;\n"
	"float byteAt(int x, int y) {\n"
	"  return float(texelFetch(u_raw, ivec2(clamp(x, 0, u_stride - 1), clamp(y, 0, u_raw_h - 1)), 0).r);\n"
	"}\n"
	"void main() {\n"
	"  int dx = int(gl_FragCoord.x), dy = int(gl_FragCoord.y);\n"
	"  int x, y;\n"
	"  if (u_rot == 90) { x = dy; y = u_bh - 1 - dx; }\n"
	"  else if (u_rot == 180) { x = u_bw - 1 - dx; y = u_bh - 1 - dy; }\n"
	"  else if (u_rot == 270) { x = u_bw - 1 - dy; y = dx; }\n"
	"  else { x = dx; y = dy; }\n"
	"  float rs = 0.0, gs = 0.0, bs = 0.0;\n"
	"  int off = x * 5;\n"
	"  for (int ry = 0; ry < 4; ry++) {\n"
	"    int oy = y * 4 + ry;\n"
	"    float p0 = byteAt(off + 0, oy), p1 = byteAt(off + 1, oy);\n"
	"    float p2 = byteAt(off + 2, oy), p3 = byteAt(off + 3, oy);\n"
	"    int hi = int(byteAt(off + 4, oy));\n"
	"    float v0 = float(int(p0) * 4 + (hi & 3));\n"
	"    float v1 = float(int(p1) * 4 + ((hi >> 2) & 3));\n"
	"    float v2 = float(int(p2) * 4 + ((hi >> 4) & 3));\n"
	"    float v3 = float(int(p3) * 4 + ((hi >> 6) & 3));\n"
	"    if (u_bggr == 0) {\n"
	"      if ((ry & 1) == 0) { gs += v0 + v2; rs += v1 + v3; }\n"
	"      else { bs += v0 + v2; gs += v1 + v3; }\n"
	"    } else {\n"
	"      if ((ry & 1) == 0) { bs += v0 + v2; gs += v1 + v3; }\n"
	"      else { gs += v0 + v2; rs += v1 + v3; }\n"
	"    }\n"
	"  }\n"
	"  float r = rs * 0.25, g = gs * 0.125, b = bs * 0.25;\n"
	"  float rr = r * u_gain_r, bb = b * u_gain_b, gg = g;\n"
	"  float gray = 0.299 * rr + 0.587 * gg + 0.114 * bb;\n"
	"  float v0 = clamp((gray + u_sat * (rr - gray) - u_low) / (u_high - u_low), 0.0, 1.0);\n"
	"  float v1 = clamp((gray + u_sat * (gg - gray) - u_low) / (u_high - u_low), 0.0, 1.0);\n"
	"  float v2 = clamp((gray + u_sat * (bb - gray) - u_low) / (u_high - u_low), 0.0, 1.0);\n"
	"  vec3 enc = pow(vec3(v0, v1, v2), vec3(1.0 / 2.2));\n"
	"  enc = floor(enc * 255.0 + 0.5) / 255.0;\n"
	"  fragColor = vec4(enc, 1.0);\n"
	"}\n";

static int y700_gpu_bin4_init(void)
{
	struct y700_gpu *g = &y700_gpu;
	if (y700_bin4.program)
		return 0;
	if (y700_bin4_failed || y700_gpu_init())
		return -1;
	GLuint vs = y700_gpu_compile(GL_VERTEX_SHADER, y700_gpu_vs);
	GLuint fs = y700_gpu_compile(GL_FRAGMENT_SHADER, y700_gpu_bin4_fs);
	if (!vs || !fs) {
		if (vs) g->glDeleteShader(vs);
		if (fs) g->glDeleteShader(fs);
		y700_bin4_failed = 1;
		return -1;
	}
	GLuint p = g->glCreateProgram();
	g->glAttachShader(p, vs);
	g->glAttachShader(p, fs);
	g->glBindAttribLocation(p, 0, "a_pos");
	g->glLinkProgram(p);
	g->glDeleteShader(vs);
	g->glDeleteShader(fs);
	GLint ok = 0;
	g->glGetProgramiv(p, GL_LINK_STATUS, &ok);
	if (!ok) {
		y700_bin4_failed = 1;
		return -1;
	}
	y700_bin4.program = p;
	y700_bin4.raw = g->glGetUniformLocation(p, "u_raw");
	y700_bin4.stride = g->glGetUniformLocation(p, "u_stride");
	y700_bin4.bw = g->glGetUniformLocation(p, "u_bw");
	y700_bin4.bh = g->glGetUniformLocation(p, "u_bh");
	y700_bin4.rot = g->glGetUniformLocation(p, "u_rot");
	y700_bin4.raw_h = g->glGetUniformLocation(p, "u_raw_h");
	y700_bin4.gain_r = g->glGetUniformLocation(p, "u_gain_r");
	y700_bin4.gain_b = g->glGetUniformLocation(p, "u_gain_b");
	y700_bin4.low = g->glGetUniformLocation(p, "u_low");
	y700_bin4.high = g->glGetUniformLocation(p, "u_high");
	y700_bin4.sat = g->glGetUniformLocation(p, "u_sat");
	y700_bin4.bggr = g->glGetUniformLocation(p, "u_bggr");
	return 0;
}

static int y700_gpu_bin4_stats(const uint8_t *raw, unsigned int w, unsigned int h,
			       unsigned int stride, float *gain_rp, float *gain_bp,
			       float *lowp, float *highp, float *satp,
			       struct frame_stats *st, int bggr)
{
	unsigned int ow = w / 4, oh = h / 4;
	double sr = 0, sg = 0, sb = 0;
	size_t ns = 0;
	float *hist = malloc(30000 * sizeof(float));
	if (!hist)
		return -1;
	size_t k = 0;
	for (unsigned int y = 0; y < oh; y += 2) {
		for (unsigned int x = 0; x < ow; x += 2) {
			float rs = 0, gs = 0, bs = 0;
			for (unsigned int dy = 0; dy < 4; dy++) {
				const uint8_t *p = raw + (size_t)(y * 4 + dy) * stride + (size_t)x * 5;
				uint8_t hi = p[4];
				unsigned int v[4];
				v[0] = (p[0] << 2) | ((hi >> 0) & 3);
				v[1] = (p[1] << 2) | ((hi >> 2) & 3);
				v[2] = (p[2] << 2) | ((hi >> 4) & 3);
				v[3] = (p[3] << 2) | ((hi >> 6) & 3);
				if (!bggr) {
					if ((dy & 1) == 0) { gs += v[0] + v[2]; rs += v[1] + v[3]; }
					else { bs += v[0] + v[2]; gs += v[1] + v[3]; }
				} else {
					if ((dy & 1) == 0) { bs += v[0] + v[2]; gs += v[1] + v[3]; }
					else { gs += v[0] + v[2]; rs += v[1] + v[3]; }
				}
			}
			sr += rs * 0.25f; sg += gs * 0.125f; sb += bs * 0.25f;
			if (k < 30000)
				hist[k++] = gs * 0.125f;
			ns++;
		}
	}
	if (!ns || !k) {
		free(hist);
		return -1;
	}
	sr /= ns; sg /= ns; sb /= ns;
	float gain_r = sg > 0 ? (float)(sg / sr) : 1.0f;
	float gain_b = sg > 0 ? (float)(sg / sb) : 1.0f;
	if (gain_r < 0.5f) gain_r = 0.5f;
	if (gain_r > 2.0f) gain_r = 2.0f;
	if (gain_b < 0.5f) gain_b = 0.5f;
	if (gain_b > 2.0f) gain_b = 2.0f;
	qsort(hist, k, sizeof(float), cmp_float);
	float low = hist[(k * 15) / 1000];
	float high = hist[(k * 970) / 1000];
	if (high - low < 8.0f)
		high = low + 8.0f;
	float sat = (high - low) / 80.0f;
	if (sat < 0.15f) sat = 0.15f;
	if (sat > 1.0f) sat = 1.0f;
	if (st) {
		st->mean = sg;
		st->p01 = (uint16_t)(hist[(k * 100) / 1000] + 0.5f);
		st->p995 = (uint16_t)(hist[(k * 995) / 1000] + 0.5f);
		st->signal = st->mean - st->p01;
	}
	*gain_rp = gain_r; *gain_bp = gain_b;
	*lowp = low; *highp = high; *satp = sat;
	free(hist);
	return 0;
}

static int demosaic_raw_bin4_gpu(const uint8_t *raw, unsigned int w,
				 unsigned int h, unsigned int stride,
				 unsigned int rotation, struct rgb_image *out,
				 struct frame_stats *st, int bggr)
{
	struct y700_gpu *g = &y700_gpu;
	if (y700_gpu_bin4_init())
		return -1;
	unsigned int ow = w / 4, oh = h / 4;
	unsigned int rw = (rotation == 90 || rotation == 270) ? oh : ow;
	unsigned int rh = (rotation == 90 || rotation == 270) ? ow : oh;
	float gain_r, gain_b, low, high, sat;
	if (y700_gpu_bin4_stats(raw, w, h, stride, &gain_r, &gain_b,
				&low, &high, &sat, st, bggr))
		return -1;
	out->w = rw; out->h = rh;
	out->data = malloc((size_t)rw * rh * 3);
	if (!out->data)
		return -1;
	GLuint tin = 0, tout = 0, fb = 0;
	uint8_t *rgba = NULL;
	int ok = 0;
	g->glGenTextures(1, &tin);
	g->glGenTextures(1, &tout);
	g->glGenFramebuffers(1, &fb);
	g->glActiveTexture(GL_TEXTURE0);
	g->glBindTexture(GL_TEXTURE_2D, tin);
	g->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
	g->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
	g->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
	g->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
	g->glTexImage2D(GL_TEXTURE_2D, 0, GL_R8UI, (GLsizei)stride, (GLsizei)h,
			0, GL_RED_INTEGER, GL_UNSIGNED_BYTE, raw);
	if (y700_gpu_check("bin4 upload raw R8UI"))
		goto done;
	g->glBindTexture(GL_TEXTURE_2D, tout);
	g->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
	g->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
	g->glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, (GLsizei)rw, (GLsizei)rh,
			0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
	g->glBindFramebuffer(GL_FRAMEBUFFER, fb);
	g->glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
				  GL_TEXTURE_2D, tout, 0);
	if (g->glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
		goto done;
	g->glUseProgram(y700_bin4.program);
	g->glBindVertexArray(g->vao);
	g->glActiveTexture(GL_TEXTURE0);
	g->glBindTexture(GL_TEXTURE_2D, tin);
	g->glUniform1i(y700_bin4.raw, 0);
	g->glUniform1i(y700_bin4.stride, (GLint)stride);
	g->glUniform1i(y700_bin4.bw, (GLint)ow);
	g->glUniform1i(y700_bin4.bh, (GLint)oh);
	g->glUniform1i(y700_bin4.rot, (GLint)rotation);
	g->glUniform1i(y700_bin4.raw_h, (GLint)h);
	g->glUniform1i(y700_bin4.bggr, bggr);
	g->glUniform1f(y700_bin4.gain_r, gain_r);
	g->glUniform1f(y700_bin4.gain_b, gain_b);
	g->glUniform1f(y700_bin4.low, low);
	g->glUniform1f(y700_bin4.high, high);
	g->glUniform1f(y700_bin4.sat, sat);
	g->glViewport(0, 0, (GLsizei)rw, (GLsizei)rh);
	g->glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
	g->glFinish();
	if (y700_gpu_check("bin4 draw"))
		goto done;
	rgba = malloc((size_t)rw * rh * 4);
	if (!rgba)
		goto done;
	g->glPixelStorei(GL_PACK_ALIGNMENT, 1);
	g->glReadPixels(0, 0, (GLsizei)rw, (GLsizei)rh, GL_RGBA,
			GL_UNSIGNED_BYTE, rgba);
	g->glFinish();
	if (y700_gpu_check("bin4 readback RGBA")) {
		free(rgba);
		goto done;
	}
	{
		size_t np = (size_t)rw * rh;
		for (size_t i = 0; i < np; i++) {
			out->data[i * 3 + 0] = rgba[i * 4 + 0];
			out->data[i * 3 + 1] = rgba[i * 4 + 1];
			out->data[i * 3 + 2] = rgba[i * 4 + 2];
		}
	}
	free(rgba);
	ok = 1;
done:
	g->glBindFramebuffer(GL_FRAMEBUFFER, 0);
	if (fb) g->glDeleteFramebuffers(1, &fb);
	if (tin) g->glDeleteTextures(1, &tin);
	if (tout) g->glDeleteTextures(1, &tout);
	if (!ok) {
		free(out->data);
		out->data = NULL;
		return -1;
	}
	fprintf(stderr, "isp(gpu bin4): awb R=%.3f B=%.3f tone=[%.1f..%.1f] rot=%u\n",
		gain_r, gain_b, low, high, rotation);
	return 0;
}
