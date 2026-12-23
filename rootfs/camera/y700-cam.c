// SPDX-License-Identifier: GPL-2.0
/*
 * Small userspace helper for the Y700 (TB-9707F) front/rear cameras.
 *
 * It configures the mainline CAMSS media pipeline, drives the sensor
 * exposure/gain controls, and performs a minimal software ISP (black level,
 * grey-world AWB, 2x2 RGB demosaic, percentile tone curve and gamma).
 * No library beyond libc is required so it can be built statically.
 * Lightweight PPM output is intentional: a GTK front-end can display it
 * through Pillow without needing libcamera or a proprietary camera HAL.
 */

#define _GNU_SOURCE
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <getopt.h>
#include <limits.h>
#include <linux/videodev2.h>
#include <math.h>
#include <poll.h>
#include <signal.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

#define MEDIA_DEV "/dev/media0"
#define SYS_VIDEO "/sys/class/video4linux"
#define ARRAY_SIZE(a) (sizeof(a) / sizeof((a)[0]))

static volatile sig_atomic_t stop_requested;
static void on_stop_signal(int sig)
{
	(void)sig;
	stop_requested = 1;
}

enum camera_id {
	CAM_FRONT = 0,
	CAM_REAR,
};

struct camera_desc {
	enum camera_id id;
	const char *label;
	const char *i2c_suffix;	/* suffix of the sensor subdev name */
	const char *video_name;	/* name in /sys/class/video4linux/videoN/name */
	const char *csiphy;
	const char *csid;
	const char *vfe;
	unsigned int width;
	unsigned int height;
	unsigned int rotation;	/* clockwise rotation for upright display */
	int cfa_bggr;		/* rear: vendor mode starts one row earlier (0x3813=0x08) */
	int exposure_min;
	int exposure_max;
	int exposure_start;
	int gain_min;
	int gain_max;
	int gain_start;		/* -1: no gain control */
};

static const struct camera_desc cameras[] = {
	[CAM_FRONT] = {
		.id = CAM_FRONT,
		.label = "front",
		.i2c_suffix = "0010",
		.video_name = "msm_vfe0_video0",
		.csiphy = "msm_csiphy3",
		.csid = "msm_csid0",
		.vfe = "msm_vfe0_rdi0",
		.width = 3264,
		.height = 2448,
		.rotation = 270,
		.exposure_min = 2,
		.exposure_max = 2520,
		.exposure_start = 1800,
		.gain_min = 0x40,
		.gain_max = 0x200,
		.gain_start = 0x100,
	},
	[CAM_REAR] = {
		.id = CAM_REAR,
		.label = "rear",
		.i2c_suffix = "0036",
		.video_name = "msm_vfe1_video0",
		.csiphy = "msm_csiphy1",
		.csid = "msm_csid1",
		.vfe = "msm_vfe1_rdi0",
		.width = 4208,
		.height = 3120,
		.rotation = 90,
		.cfa_bggr = 1,
		.exposure_min = 4,
		.exposure_max = 3180,
		.exposure_start = 3000,
		.gain_min = 0x80,
		.gain_max = 0x7c0,
		.gain_start = 0x3e0,
	},
};

static void die(const char *what)
{
	perror(what);
	exit(1);
}

static int read_trimmed(const char *path, char *buf, size_t len)
{
	FILE *f = fopen(path, "r");
	if (!f)
		return -1;
	if (!fgets(buf, len, f)) {
		fclose(f);
		return -1;
	}
	fclose(f);
	size_t n = strlen(buf);
	while (n && (buf[n - 1] == '\n' || buf[n - 1] == '\r'))
		buf[--n] = 0;
	return 0;
}

static int find_sys_name(const char *prefix, const char *suffix, char *out,
			 size_t out_len)
{
	DIR *d = opendir(SYS_VIDEO);
	struct dirent *de;
	if (!d)
		return -1;
	while ((de = readdir(d))) {
		if (strncmp(de->d_name, prefix, strlen(prefix)))
			continue;
		char path[PATH_MAX], name[128];
		snprintf(path, sizeof(path), SYS_VIDEO "/%s/name", de->d_name);
		if (read_trimmed(path, name, sizeof(name)))
			continue;
		if (suffix && !strstr(name, suffix))
			continue;
		snprintf(out, out_len, "%s", de->d_name);
		closedir(d);
		return 0;
	}
	closedir(d);
	return -1;
}

static int find_sensor_names(const struct camera_desc *cam, char *entry,
			     size_t entry_len, char *entity, size_t entity_len)
{
	DIR *d = opendir(SYS_VIDEO);
	struct dirent *de;
	if (!d)
		return -1;
	while ((de = readdir(d))) {
		if (strncmp(de->d_name, "v4l-subdev", 10))
			continue;
		char path[PATH_MAX], name[128];
		snprintf(path, sizeof(path), SYS_VIDEO "/%s/name", de->d_name);
		if (read_trimmed(path, name, sizeof(name)))
			continue;
		if (strstr(name, "y700-camera") && strstr(name, cam->i2c_suffix)) {
			snprintf(entry, entry_len, "%s", de->d_name);
			snprintf(entity, entity_len, "%s", name);
			closedir(d);
			return 0;
		}
	}
	closedir(d);
	return -1;
}

static int run_cmd(const char *fmt, ...)
{
	char cmd[1024];
	va_list ap;
	int rc;
	va_start(ap, fmt);
	vsnprintf(cmd, sizeof(cmd), fmt, ap);
	va_end(ap);
	rc = system(cmd);
	if (rc != 0)
		fprintf(stderr, "command failed (%d): %s\n", rc, cmd);
	return rc == 0 ? 0 : -1;
}

static int set_link(const char *a, int apad, const char *b, int bpad, int on)
{
	return run_cmd("/usr/bin/media-ctl -d %s -l '\"%s\":%d -> \"%s\":%d [%d]'",
		       MEDIA_DEV, a, apad, b, bpad, on);
}

static int set_v4l2_fmt(const char *entity, int pad, unsigned int w,
			unsigned int h)
{
	return run_cmd("/usr/bin/media-ctl -d %s --set-v4l2 "
		       "'\"%s\":%d [fmt:SGRBG10_1X10/%ux%u]'",
		       MEDIA_DEV, entity, pad, w, h);
}

static int setup_pipeline(const struct camera_desc *cam, char *sensor_name,
			  size_t sensor_name_len, char *video_node,
			  size_t video_node_len, char *sensor_node,
			  size_t sensor_node_len)
{
	char sn[128], vn[128], sname[128], sent[128];
	if (find_sensor_names(cam, sn, sizeof(sn), sname, sizeof(sname))) {
		fprintf(stderr, "cannot find sensor subdev for %s\n", cam->label);
		return -1;
	}
	if (find_sys_name("video", cam->video_name, vn, sizeof(vn))) {
		fprintf(stderr, "cannot find video node %s\n", cam->video_name);
		return -1;
	}
	snprintf(sensor_name, sensor_name_len, "%s", sname);
	snprintf(video_node, video_node_len, "/dev/%s", vn);
	snprintf(sensor_node, sensor_node_len, "/dev/%s", sn);

	/*
	 * Disable cross-links which a previous manual test (or an older helper)
	 * may have left enabled.  The two normal paths are independent:
	 *   front csiphy3 -> csid0 -> vfe0_rdi0
	 *   rear  csiphy1 -> csid1 -> vfe1_rdi0
	 * The sensor -> csiphy links are ENABLED|IMMUTABLE in the driver.
	 */
	set_link("msm_csiphy1", 1, "msm_csid0", 0, 0);
	set_link("msm_csiphy3", 1, "msm_csid1", 0, 0);
	set_link("msm_csid0", 1, "msm_vfe1_rdi0", 0, 0);
	set_link("msm_csid1", 1, "msm_vfe0_rdi0", 0, 0);
	set_link("msm_csiphy3", 1, "msm_csid0", 0, 1);
	set_link("msm_csid0", 1, "msm_vfe0_rdi0", 0, 1);
	set_link("msm_csiphy1", 1, "msm_csid1", 0, 1);
	set_link("msm_csid1", 1, "msm_vfe1_rdi0", 0, 1);

	const char *paths[2][3] = {
		{ "msm_csiphy3", "msm_csid0", "msm_vfe0_rdi0" },
		{ "msm_csiphy1", "msm_csid1", "msm_vfe1_rdi0" },
	};
	for (int c = 0; c < 2; c++) {
		char path_sensor[128], path_entry[128];
		if (find_sensor_names(&cameras[c], path_entry, sizeof(path_entry),
				      path_sensor, sizeof(path_sensor)))
			return -1;
		set_v4l2_fmt(path_sensor, 0, cameras[c].width, cameras[c].height);
		for (int p = 0; p < 3; p++)
			for (int pad = 0; pad < 2; pad++)
				set_v4l2_fmt(paths[c][p], pad, cameras[c].width,
					     cameras[c].height);
	}
	return 0;
}

/* ---------- V4L2 mmap capture ---------- */

struct v4l2_ctx {
	int fd;
	unsigned int width, height, stride;
	size_t size;
	void *buf[4];
	size_t buf_len[4];
	int nbuf;
};

static int v4l2_open_capture(struct v4l2_ctx *ctx, const char *node,
			     unsigned int w, unsigned int h)
{
	enum v4l2_buf_type type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
	struct v4l2_format fmt;
	struct v4l2_requestbuffers req;

	memset(ctx, 0, sizeof(*ctx));
	ctx->fd = open(node, O_RDWR | O_CLOEXEC);
	if (ctx->fd < 0)
		return -1;

	memset(&fmt, 0, sizeof(fmt));
	fmt.type = type;
	fmt.fmt.pix_mp.width = w;
	fmt.fmt.pix_mp.height = h;
	fmt.fmt.pix_mp.pixelformat = V4L2_PIX_FMT_SGRBG10P;
	fmt.fmt.pix_mp.field = V4L2_FIELD_NONE;
	fmt.fmt.pix_mp.colorspace = V4L2_COLORSPACE_RAW;
	fmt.fmt.pix_mp.num_planes = 1;
	if (ioctl(ctx->fd, VIDIOC_S_FMT, &fmt) < 0) {
		perror("VIDIOC_S_FMT");
		close(ctx->fd);
		return -1;
	}
	ctx->width = fmt.fmt.pix_mp.width;
	ctx->height = fmt.fmt.pix_mp.height;
	ctx->stride = fmt.fmt.pix_mp.plane_fmt[0].bytesperline;
	ctx->size = fmt.fmt.pix_mp.plane_fmt[0].sizeimage;
	fprintf(stderr, "v4l2: %s %ux%u fmt=%.4s stride=%u size=%zu\n",
		node, ctx->width, ctx->height,
		(char *)&fmt.fmt.pix_mp.pixelformat, ctx->stride, ctx->size);
	if (fmt.fmt.pix_mp.pixelformat != V4L2_PIX_FMT_SGRBG10P) {
		fprintf(stderr, "v4l2: driver changed format to %.4s\n",
			(char *)&fmt.fmt.pix_mp.pixelformat);
		close(ctx->fd);
		return -1;
	}

	memset(&req, 0, sizeof(req));
	req.count = 4;
	req.type = type;
	req.memory = V4L2_MEMORY_MMAP;
	if (ioctl(ctx->fd, VIDIOC_REQBUFS, &req) < 0) {
		perror("VIDIOC_REQBUFS");
		close(ctx->fd);
		return -1;
	}
	ctx->nbuf = req.count;
	if (ctx->nbuf > 4)
		ctx->nbuf = 4;
	for (int i = 0; i < ctx->nbuf; i++) {
		struct v4l2_buffer b;
		struct v4l2_plane planes[1];
		memset(&b, 0, sizeof(b));
		memset(planes, 0, sizeof(planes));
		b.type = type;
		b.memory = V4L2_MEMORY_MMAP;
		b.index = i;
		b.length = 1;
		b.m.planes = planes;
		if (ioctl(ctx->fd, VIDIOC_QUERYBUF, &b) < 0) {
			perror("VIDIOC_QUERYBUF");
			close(ctx->fd);
			return -1;
		}
		ctx->buf_len[i] = planes[0].length;
		ctx->buf[i] = mmap(NULL, planes[0].length, PROT_READ | PROT_WRITE,
				   MAP_SHARED, ctx->fd, planes[0].m.mem_offset);
		if (ctx->buf[i] == MAP_FAILED) {
			perror("mmap");
			close(ctx->fd);
			return -1;
		}
		if (ioctl(ctx->fd, VIDIOC_QBUF, &b) < 0) {
			perror("VIDIOC_QBUF");
			close(ctx->fd);
			return -1;
		}
	}
	return 0;
}

static int v4l2_stream(struct v4l2_ctx *ctx, int on)
{
	enum v4l2_buf_type type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
	return ioctl(ctx->fd, on ? VIDIOC_STREAMON : VIDIOC_STREAMOFF, &type);
}

static int v4l2_dequeue_copy(struct v4l2_ctx *ctx, uint8_t *out, size_t out_len)
{
	struct v4l2_buffer b;
	struct v4l2_plane planes[1];
	/* Never sleep forever in DQBUF: a killed preview process used to leave
	 * a subdev half-streaming and a later snapshot could hang here. */
	struct pollfd pfd = { .fd = ctx->fd, .events = POLLIN };
	int pr = poll(&pfd, 1, 3000);
	if (pr <= 0) {
		if (pr == 0)
			errno = ETIMEDOUT;
		return -1;
	}
	memset(&b, 0, sizeof(b));
	memset(planes, 0, sizeof(planes));
	b.type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
	b.memory = V4L2_MEMORY_MMAP;
	b.length = 1;
	b.m.planes = planes;
	if (ioctl(ctx->fd, VIDIOC_DQBUF, &b) < 0)
		return -1;
	size_t n = planes[0].bytesused;
	if (n > out_len)
		n = out_len;
	memcpy(out, ctx->buf[b.index], n);
	return ioctl(ctx->fd, VIDIOC_QBUF, &b) < 0 ? -1 : (int)n;
}

static void v4l2_close(struct v4l2_ctx *ctx)
{
	if (ctx->fd >= 0) {
		for (int i = 0; i < ctx->nbuf; i++)
			if (ctx->buf[i] && ctx->buf[i] != MAP_FAILED)
				munmap(ctx->buf[i], ctx->buf_len[i]);
		close(ctx->fd);
		ctx->fd = -1;
	}
}

/* One capture, including the sensor's start/stop streaming sequences. */
static int capture_once(const char *video_node, unsigned int w, unsigned int h,
			uint8_t *frame, size_t frame_cap, unsigned int *stride,
			size_t *frame_len)
{
	struct v4l2_ctx ctx;
	struct v4l2_ctx *p = &ctx;
	int ret = -1;
	if (v4l2_open_capture(p, video_node, w, h))
		return -1;
	if (v4l2_stream(p, 1)) {
		perror("VIDIOC_STREAMON");
		goto out;
	}
	/* The first frame after stream-on can still carry the previous mode
	 * (or a partial exposure); keep the second complete frame.
	 */
	for (int i = 0; i < 2; i++) {
		int n = v4l2_dequeue_copy(p, frame, frame_cap);
		if (n <= 0) {
			perror("VIDIOC_DQBUF");
			goto out;
		}
		*frame_len = n;
	}
	*stride = p->stride;
	ret = 0;
out:
	v4l2_stream(p, 0);
	v4l2_close(p);
	return ret;
}

/* ---------- tiny software ISP ---------- */

static void unpack_raw10(const uint8_t *raw, unsigned int w, unsigned int h,
			 unsigned int stride, uint16_t *px)
{
	for (unsigned int y = 0; y < h; y++) {
		const uint8_t *line = raw + (size_t)y * stride;
		uint16_t *dst = px + (size_t)y * w;
		for (unsigned int x = 0; x < w; x += 4) {
			const uint8_t *g = line + (x / 4) * 5;
			uint8_t hi = g[4];
			dst[x + 0] = (g[0] << 2) | ((hi >> 0) & 3);
			dst[x + 1] = (g[1] << 2) | ((hi >> 2) & 3);
			dst[x + 2] = (g[2] << 2) | ((hi >> 4) & 3);
			dst[x + 3] = (g[3] << 2) | ((hi >> 6) & 3);
		}
	}
}

struct frame_stats {
	double mean;
	double signal;
	uint16_t p01;
	uint16_t p995;
};

static int cmp_u16(const void *a, const void *b)
{
	return *(const uint16_t *)a - *(const uint16_t *)b;
}

static void get_stats(const uint16_t *px, unsigned int w, unsigned int h,
		      struct frame_stats *st)
{
	uint64_t sum = 0, n = 0;
	for (unsigned int y = 0; y < h; y += 8)
		for (unsigned int x = 0; x < w; x += 8) {
			sum += px[(size_t)y * w + x];
			n++;
		}
	st->mean = (double)sum / n;
	/* robust low/high values from a large strided sample */
	size_t cap = 20000;
	uint16_t *v = malloc((size_t)cap * sizeof(*v));
	if (!v)
		die("malloc");
	size_t k = 0;
	for (unsigned int y = 4; y < h; y += 16)
		for (unsigned int x = 4; x < w; x += 16) {
			if (k < cap)
				v[k++] = px[(size_t)y * w + x];
		}
	qsort(v, k, sizeof(*v), cmp_u16);
	st->p01 = v[k / 100];
	st->p995 = v[(k * 995) / 1000];
	free(v);
	st->signal = st->mean - st->p01;
}

struct rgb_image {
	unsigned int w, h;
	uint8_t *data;
};

static int cmp_float(const void *a, const void *b)
{
	float fa = *(const float *)a, fb = *(const float *)b;
	return (fa > fb) - (fa < fb);
}

#define GAMMA_LUT_SIZE 4096
static uint8_t gamma_lut[GAMMA_LUT_SIZE];
static int gamma_lut_ready;

static void init_gamma_lut(void)
{
	if (gamma_lut_ready)
		return;
	for (int i = 0; i < GAMMA_LUT_SIZE; i++) {
		float v = (float)i / (GAMMA_LUT_SIZE - 1);
		gamma_lut[i] = (uint8_t)(powf(v, 1.0f / 2.2f) * 255.0f + 0.5f);
	}
	gamma_lut_ready = 1;
}

static inline uint8_t gamma_u8(float v)
{
	if (v <= 0.0f)
		return gamma_lut[0];
	if (v >= 1.0f)
		return gamma_lut[GAMMA_LUT_SIZE - 1];
	return gamma_lut[(int)(v * (GAMMA_LUT_SIZE - 1) + 0.5f)];
}

static void demosaic_finish(float *r, float *g, float *b,
			    unsigned int ow, unsigned int oh,
			    unsigned int rotation, struct rgb_image *out,
			    unsigned int bin, struct frame_stats *st)
{
	size_t np = (size_t)ow * oh;
	double sr = 0, sg = 0, sb = 0;
	init_gamma_lut();
	for (size_t i = 0; i < np; i++) {
		sr += r[i];
		sg += g[i];
		sb += b[i];
	}
	if (st) {
		double sum = 0;
		for (size_t i = 0; i < np; i++)
			sum += g[i];
		st->mean = sum / np;
		size_t cap = 20000;
		uint16_t *v = malloc(cap * sizeof(*v));
		if (!v)
			die("malloc");
		size_t k = 0;
		for (unsigned int y = 4; y < oh && k < cap; y += 8)
			for (unsigned int x = 4; x < ow && k < cap; x += 8)
				v[k++] = (uint16_t)(g[(size_t)y * ow + x] + 0.5f);
		qsort(v, k, sizeof(*v), cmp_u16);
		st->p01 = v[k / 100];
		st->p995 = v[(k * 995) / 1000];
		st->signal = st->mean - st->p01;
		free(v);
	}
	float gain_r = sr > 0 ? (float)(sg / sr) : 1.0f;
	float gain_b = sb > 0 ? (float)(sg / sb) : 1.0f;
	if (gain_r < 0.5f) gain_r = 0.5f;
	if (gain_r > 2.0f) gain_r = 2.0f;
	if (gain_b < 0.5f) gain_b = 0.5f;
	if (gain_b > 2.0f) gain_b = 2.0f;

	/* percentile tone curve from the green channel after AWB */
	size_t cap = 30000;
	float *hist = malloc(cap * sizeof(float));
	if (!hist)
		die("malloc");
	size_t k = 0;
	for (unsigned int y = 4; y < oh && k < cap; y += 8)
		for (unsigned int x = 4; x < ow && k < cap; x += 8)
			hist[k++] = g[(size_t)y * ow + x];
	qsort(hist, k, sizeof(float), cmp_float);
	float low = hist[(k * 15) / 1000];
	float high = hist[(k * 970) / 1000];
	if (high - low < 8.0f)
		high = low + 8.0f;
	free(hist);
	/* In a very low-signal scene the chroma is mostly noise.  Blend toward
	 * neutral as the usable dynamic range collapses; bright scenes keep
	 * full saturation.
	 */
	float saturation = (high - low) / 80.0f;
	if (saturation < 0.15f) saturation = 0.15f;
	if (saturation > 1.0f) saturation = 1.0f;

	/* Apply rotation while writing final RGB (clockwise by 90deg steps). */
	unsigned int rw = (rotation == 90 || rotation == 270) ? oh : ow;
	unsigned int rh = (rotation == 90 || rotation == 270) ? ow : oh;
	out->w = rw; out->h = rh;
	out->data = malloc((size_t)rw * rh * 3);
	if (!out->data)
		die("malloc");
	for (unsigned int y = 0; y < oh; y++) {
		for (unsigned int x = 0; x < ow; x++) {
			size_t i = (size_t)y * ow + x;
			float vals[3] = { r[i] * gain_r, g[i], b[i] * gain_b };
			uint8_t rgb[3];
			float gray = 0.299f * vals[0] + 0.587f * vals[1] +
				     0.114f * vals[2];
			for (int c = 0; c < 3; c++) {
				float val = gray + saturation * (vals[c] - gray);
				float v = (val - low) / (high - low);
				if (v < 0) v = 0;
				if (v > 1) v = 1;
				rgb[c] = gamma_u8(v);
			}
			unsigned int dx, dy;
			switch (rotation) {
			case 90:  dx = oh - 1 - y; dy = x; break;
			case 180: dx = ow - 1 - x; dy = oh - 1 - y; break;
			case 270: dx = y; dy = ow - 1 - x; break;
			default:  dx = x; dy = y; break;
			}
			uint8_t *dst = out->data + ((size_t)dy * rw + dx) * 3;
			dst[0] = rgb[0]; dst[1] = rgb[1]; dst[2] = rgb[2];
		}
	}
	fprintf(stderr, "isp: awb R=%.3f B=%.3f tone=[%.1f..%.1f] rot=%u bin=%u\n",
		gain_r, gain_b, low, high, rotation, bin);
	free(r); free(g); free(b);
	return 0;
}

static int demosaic_binned(const uint16_t *px, unsigned int w, unsigned int h,
			   unsigned int rotation, struct rgb_image *out,
			   unsigned int bin, int bggr)
{
	if (bin != 2 && bin != 4)
		bin = 2;
	unsigned int ow = w / bin, oh = h / bin;
	float *r = malloc((size_t)ow * oh * sizeof(float));
	float *g = malloc((size_t)ow * oh * sizeof(float));
	float *b = malloc((size_t)ow * oh * sizeof(float));
	if (!r || !g || !b)
		die("malloc");
	init_gamma_lut();

	double sr = 0, sg = 0, sb = 0, sc = 0;
	for (unsigned int y = 0; y < oh; y++) {
		for (unsigned int x = 0; x < ow; x++) {
			size_t i = (size_t)y * ow + x;
			/* front SGRBG10: row0 G R, row1 B G; rear BGGR (see camera_desc) */
			float rr, gg, bb;
			if (bin == 2) {
				float gr, gb;
				if (!bggr) {
					gr = px[(size_t)(2 * y) * w + 2 * x];
					gb = px[(size_t)(2 * y + 1) * w + 2 * x + 1];
					rr = px[(size_t)(2 * y) * w + 2 * x + 1];
					bb = px[(size_t)(2 * y + 1) * w + 2 * x];
				} else {
					gr = px[(size_t)(2 * y) * w + 2 * x + 1];
					gb = px[(size_t)(2 * y + 1) * w + 2 * x];
					rr = px[(size_t)(2 * y + 1) * w + 2 * x + 1];
					bb = px[(size_t)(2 * y) * w + 2 * x];
				}
				gg = (gr + gb) * 0.5f;
			} else {
				/* 4x4 block average: 4 R, 8 G, 4 B pixels. */
				float rs = 0, gs = 0, bs = 0;
				for (unsigned int dy = 0; dy < bin; dy++) {
					const uint16_t *row = px +
						(size_t)(y * bin + dy) * w + x * bin;
					for (unsigned int dx = 0; dx < bin; dx++) {
						if (!bggr) {
							if ((dy & 1) == 0) {
								if ((dx & 1) == 0)
									gs += row[dx];
								else
									rs += row[dx];
							} else {
								if ((dx & 1) == 0)
									bs += row[dx];
								else
									gs += row[dx];
							}
						} else {
							if ((dy & 1) == 0) {
								if ((dx & 1) == 0)
									bs += row[dx];
								else
									gs += row[dx];
							} else {
								if ((dx & 1) == 0)
									gs += row[dx];
								else
									rs += row[dx];
							}
						}
					}
				}
				rr = rs / (float)(bin * bin / 4);
				bb = bs / (float)(bin * bin / 4);
				gg = gs / (float)(bin * bin / 2);
			}
			r[i] = rr; g[i] = gg; b[i] = bb;
			sr += rr; sg += gg; sb += bb; sc += 1;
		}
	}
	demosaic_finish(r, g, b, ow, oh, rotation, out, bin, NULL);
	return 0;
}


/*
 * Preview-only fast path: read the packed RAW10 MIPI groups directly into
 * 4x4-binned R/G/B samples (one 5-byte group is exactly one row of a 4x4
 * block), compute stats from the binned green plane, and share the normal
 * AWB/tone/gamma finish.  Avoids the full 13M-pixel uint16 unpack + re-read.
 */
static void demosaic_raw_bin4(const uint8_t *raw, unsigned int w,
			      unsigned int h, unsigned int stride,
			      unsigned int rotation, struct rgb_image *out,
			      struct frame_stats *st, int bggr)
{
	unsigned int ow = w / 4, oh = h / 4;
	size_t np = (size_t)ow * oh;
	float *r = malloc(np * sizeof(float));
	float *g = malloc(np * sizeof(float));
	float *b = malloc(np * sizeof(float));
	if (!r || !g || !b)
		die("malloc");
	for (unsigned int y = 0; y < oh; y++) {
		for (unsigned int x = 0; x < ow; x++) {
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
					if ((dy & 1) == 0) {
						gs += v[0] + v[2];
						rs += v[1] + v[3];
					} else {
						bs += v[0] + v[2];
						gs += v[1] + v[3];
					}
				} else {
					if ((dy & 1) == 0) {
						bs += v[0] + v[2];
						gs += v[1] + v[3];
					} else {
						gs += v[0] + v[2];
						rs += v[1] + v[3];
					}
				}
			}
			size_t i = (size_t)y * ow + x;
			r[i] = rs * 0.25f;
			g[i] = gs * 0.125f;
			b[i] = bs * 0.25f;
		}
	}
	demosaic_finish(r, g, b, ow, oh, rotation, out, 4, st);
}

static int write_ppm(const char *path, const struct rgb_image *img)
{
	FILE *f = strcmp(path, "-") ? fopen(path, "wb") : stdout;
	if (!f)
		return -1;
	fprintf(f, "P6\n%u %u\n255\n", img->w, img->h);
	fwrite(img->data, 1, (size_t)img->w * img->h * 3, f);
	if (f != stdout)
		fclose(f);
	else
		fflush(f);
	return 0;
}

static inline unsigned int pix_clamp(int v, unsigned int n)
{
	return v < 0 ? 0 : (v >= (int)n ? n - 1 : (unsigned int)v);
}

#include "y700-cam-gpu.inc"
#include "y700-cam-gpu-bin4.inc"

/*
 * Full-resolution bilinear Bayer demosaic for still photos.  Preview keeps
 * using the fast 2x2 binned path; this path is slower (three float planes and
 * ~13M pixels on the rear sensor) but preserves the sensor's native detail.
 */
static int demosaic_full(const uint16_t *px, unsigned int w, unsigned int h,
			 unsigned int rotation, struct rgb_image *out, int bggr)
{
	size_t np = (size_t)w * h;
	float *r = malloc(np * sizeof(float));
	float *g = malloc(np * sizeof(float));
	float *b = malloc(np * sizeof(float));
	if (!r || !g || !b)
		die("malloc");
	init_gamma_lut();
#define RAW(yy, xx) px[(size_t)pix_clamp((yy), h) * w + pix_clamp((xx), w)]
	double sr = 0, sg = 0, sb = 0;
	for (unsigned int y = 0; y < h; y++) {
		for (unsigned int x = 0; x < w; x++) {
			size_t i = (size_t)y * w + x;
			float rr, gg, bb;
			if (bggr) {
				if (!(y & 1) && (x & 1)) {	/* G on BGGR even row */
					gg = RAW(y, x);
					rr = 0.5f * (RAW(y - 1, x) + RAW(y + 1, x));
					bb = 0.5f * (RAW(y, x - 1) + RAW(y, x + 1));
				} else if ((y & 1) && !(x & 1)) { /* G on BGGR odd row */
					gg = RAW(y, x);
					rr = 0.5f * (RAW(y, x - 1) + RAW(y, x + 1));
					bb = 0.5f * (RAW(y - 1, x) + RAW(y + 1, x));
				} else if (!(y & 1)) {		/* B on even/even */
					bb = RAW(y, x);
					gg = 0.25f * (RAW(y, x - 1) + RAW(y, x + 1) +
						      RAW(y - 1, x) + RAW(y + 1, x));
					rr = 0.25f * (RAW(y - 1, x - 1) + RAW(y - 1, x + 1) +
						      RAW(y + 1, x - 1) + RAW(y + 1, x + 1));
				} else {			/* R on odd/odd */
					rr = RAW(y, x);
					gg = 0.25f * (RAW(y, x - 1) + RAW(y, x + 1) +
						      RAW(y - 1, x) + RAW(y + 1, x));
					bb = 0.25f * (RAW(y - 1, x - 1) + RAW(y - 1, x + 1) +
						      RAW(y + 1, x - 1) + RAW(y + 1, x + 1));
				}
			} else if (!(y & 1) && !(x & 1)) {	/* Gr */
				gg = RAW(y, x);
				rr = 0.5f * (RAW(y, x - 1) + RAW(y, x + 1));
				bb = 0.5f * (RAW(y - 1, x) + RAW(y + 1, x));
			} else if (!(y & 1)) {		/* R on Gr row */
				rr = RAW(y, x);
				gg = 0.25f * (RAW(y, x - 1) + RAW(y, x + 1) +
					      RAW(y - 1, x) + RAW(y + 1, x));
				bb = 0.25f * (RAW(y - 1, x - 1) + RAW(y - 1, x + 1) +
					      RAW(y + 1, x - 1) + RAW(y + 1, x + 1));
			} else if (!(x & 1)) {		/* B on Gb column */
				bb = RAW(y, x);
				gg = 0.25f * (RAW(y, x - 1) + RAW(y, x + 1) +
					      RAW(y - 1, x) + RAW(y + 1, x));
				rr = 0.25f * (RAW(y - 1, x - 1) + RAW(y - 1, x + 1) +
					      RAW(y + 1, x - 1) + RAW(y + 1, x + 1));
			} else {			/* Gb */
				gg = RAW(y, x);
				rr = 0.5f * (RAW(y - 1, x) + RAW(y + 1, x));
				bb = 0.5f * (RAW(y, x - 1) + RAW(y, x + 1));
			}
			r[i] = rr;
			g[i] = gg;
			b[i] = bb;
			sr += rr;
			sg += gg;
			sb += bb;
		}
	}
	sr /= np; sg /= np; sb /= np;
	float gain_r = sg > 0 ? (float)(sg / sr) : 1.0f;
	float gain_b = sb > 0 ? (float)(sg / sb) : 1.0f;
	if (gain_r < 0.5f) gain_r = 0.5f;
	if (gain_r > 2.0f) gain_r = 2.0f;
	if (gain_b < 0.5f) gain_b = 0.5f;
	if (gain_b > 2.0f) gain_b = 2.0f;

	size_t cap = 30000;
	float *hist = malloc(cap * sizeof(float));
	if (!hist)
		die("malloc");
	size_t k = 0;
	for (unsigned int y = 8; y < h && k < cap; y += 16)
		for (unsigned int x = 8; x < w && k < cap; x += 16)
			hist[k++] = g[(size_t)y * w + x];
	qsort(hist, k, sizeof(float), cmp_float);
	float low = hist[(k * 15) / 1000];
	float high = hist[(k * 970) / 1000];
	if (high - low < 8.0f)
		high = low + 8.0f;
	free(hist);
	float saturation = (high - low) / 80.0f;
	if (saturation < 0.15f) saturation = 0.15f;
	if (saturation > 1.0f) saturation = 1.0f;

	unsigned int rw = (rotation == 90 || rotation == 270) ? h : w;
	unsigned int rh = (rotation == 90 || rotation == 270) ? w : h;
	out->w = rw;
	out->h = rh;
	out->data = malloc((size_t)rw * rh * 3);
	if (!out->data)
		die("malloc");
	for (unsigned int y = 0; y < h; y++) {
		for (unsigned int x = 0; x < w; x++) {
			size_t i = (size_t)y * w + x;
			float vals[3] = { r[i] * gain_r, g[i], b[i] * gain_b };
			uint8_t rgb[3];
			float gray = 0.299f * vals[0] + 0.587f * vals[1] +
				     0.114f * vals[2];
			for (int c = 0; c < 3; c++) {
				float val = gray + saturation * (vals[c] - gray);
				float v = (val - low) / (high - low);
				if (v < 0) v = 0;
				if (v > 1) v = 1;
				rgb[c] = gamma_u8(v);
			}
			unsigned int dx, dy;
			switch (rotation) {
			case 90:  dx = h - 1 - y; dy = x; break;
			case 180: dx = w - 1 - x; dy = h - 1 - y; break;
			case 270: dx = y; dy = w - 1 - x; break;
			default:  dx = x; dy = y; break;
			}
			uint8_t *dst = out->data + ((size_t)dy * rw + dx) * 3;
			dst[0] = rgb[0]; dst[1] = rgb[1]; dst[2] = rgb[2];
		}
	}
	fprintf(stderr, "isp(full): awb R=%.3f B=%.3f tone=[%.1f..%.1f] rot=%u\n",
		gain_r, gain_b, low, high, rotation);
	free(r); free(g); free(b);
	return 0;
#undef RAW
}

/* ---------- control + AE ---------- */

static int set_ctrl_value(int fd, uint32_t id, int value)
{
	struct v4l2_control c = { .id = id, .value = value };
	return ioctl(fd, VIDIOC_S_CTRL, &c);
}

/* Last successful rear-AF DAC, per uid, so opening/switching preview does not
 * have to run the full ~2.7 s contrast sweep every time. */
static void focus_cache_path(char *buf, size_t len)
{
	snprintf(buf, len, "/tmp/y700-cam-focus-%u", (unsigned)getuid());
}

static int focus_cache_read(void)
{
	char path[64];
	focus_cache_path(path, sizeof(path));
	FILE *f = fopen(path, "r");
	if (!f)
		return -1;
	int v = -1;
	if (fscanf(f, "%d", &v) != 1 || v < 0 || v > 1023)
		v = -1;
	fclose(f);
	return v;
}

static void focus_cache_write(int v)
{
	if (v < 0 || v > 1023)
		return;
	char path[64];
	focus_cache_path(path, sizeof(path));
	FILE *f = fopen(path, "w");
	if (!f)
		return;
	fprintf(f, "%d\n", v);
	fclose(f);
}

static int clamp_int(int v, int lo, int hi)
{
	return v < lo ? lo : (v > hi ? hi : v);
}

static int ae_step(const struct camera_desc *cam, const struct frame_stats *st,
		   int *exposure, int *gain)
{
	const double target = 330.0;
	double signal = st->signal > 1.0 ? st->signal : 1.0;
	double ratio = target / signal;
	ratio = ratio < 0.5 ? 0.5 : (ratio > 4.0 ? 4.0 : ratio);
	int old_e = *exposure;
	*exposure = clamp_int((int)(*exposure * ratio + 0.5), cam->exposure_min,
			      cam->exposure_max);
	if (cam->gain_start >= 0 && *exposure == old_e) {
		/* If exposure is pinned, move gain.  Keep changes bounded. */
		double gr = target / signal;
		gr = gr < 0.5 ? 0.5 : (gr > 2.0 ? 2.0 : gr);
		*gain = clamp_int((int)(*gain * gr + 0.5), cam->gain_min,
				  cam->gain_max);
	}
	return 0;
}

struct capture_options {
	enum camera_id cam;
	const char *out;
	const char *raw_out;
	int forced_exposure;
	int forced_gain;
	int ae;
	int settle_iterations;
	int preview;
	int rotation;
	int focus;		/* -1: leave driver default */
	int autofocus;
	int full;
	int gpu;
	int preview_bin;
};

static double luma_block_mean(const uint16_t *px, unsigned int w,
			      unsigned int x0, unsigned int y0, int bggr)
{
	double sum = 0.0;
	int n = 0;
	/* 16x16 raw pixels -> 8x8 2x2-binned luma samples. */
	for (unsigned int y = y0; y < y0 + 16; y += 2) {
		for (unsigned int x = x0; x < x0 + 16; x += 2) {
			double r, gr, gb, b;
			if (!bggr) {
				r = px[(size_t)y * w + x + 1];
				gr = px[(size_t)y * w + x];
				gb = px[(size_t)(y + 1) * w + x + 1];
				b = px[(size_t)(y + 1) * w + x];
			} else {
				gr = px[(size_t)y * w + x + 1];
				gb = px[(size_t)(y + 1) * w + x];
				r = px[(size_t)(y + 1) * w + x + 1];
				b = px[(size_t)y * w + x];
			}
			double g = (gr + gb) * 0.5;
			if (r >= 995 || g >= 995 || b >= 995)
				return -1;
			sum += 0.299 * r + 0.587 * g + 0.114 * b;
			n++;
		}
	}
	return n ? sum / n : -1;
}

static double raw_sharpness(const uint16_t *px, unsigned int w, unsigned int h,
			    int bggr)
{
	/*
	 * Focus score from the half-resolution green plane after a 5-tap
	 * Gaussian blur (two passes, sigma ~1.4).  The old 16x16 block-mean
	 * gradient aliased badly against the fine mesh in typical scenes and
	 * could choose a wildly defocused DAC.  Blurring first suppresses
	 * per-pixel noise; mean squared central gradient then peaks clearly at
	 * the true focus (~448..576 in the sweep) instead of at a noise peak.
	 */
	unsigned int hw = w / 2, hh = h / 2;
	if (hw < 8 || hh < 8)
		return 0.0;
	size_t np = (size_t)hw * hh;
	float *g = malloc(np * sizeof(float));
	float *t = malloc(np * sizeof(float));
	if (!g || !t) {
		free(g); free(t);
		return 0.0;
	}
	for (unsigned int y = 0; y < hh; y++) {
		const uint16_t *r0 = px + (size_t)(2 * y) * w;
		const uint16_t *r1 = r0 + w;
		float *dst = g + (size_t)y * hw;
		for (unsigned int x = 0; x < hw; x++) {
			dst[x] = !bggr ?
				(r0[2 * x] + r1[2 * x + 1]) * 0.5f :
				(r0[2 * x + 1] + r1[2 * x]) * 0.5f;
		}
	}
	for (int pass = 0; pass < 2; pass++) {
		for (unsigned int y = 0; y < hh; y++) {
			const float *s = g + (size_t)y * hw;
			float *d = t + (size_t)y * hw;
			for (unsigned int x = 0; x < hw; x++) {
				int xm2 = x >= 2 ? (int)x - 2 : 0;
				int xm1 = x >= 1 ? (int)x - 1 : 0;
				int xp1 = x + 1 < hw ? (int)x + 1 : (int)hw - 1;
				int xp2 = x + 2 < hw ? (int)x + 2 : (int)hw - 1;
				d[x] = (s[xm2] + 4.0f * s[xm1] + 6.0f * s[x] +
					4.0f * s[xp1] + s[xp2]) * (1.0f / 16.0f);
			}
		}
		for (unsigned int y = 0; y < hh; y++) {
			int ym2 = y >= 2 ? (int)y - 2 : 0;
			int ym1 = y >= 1 ? (int)y - 1 : 0;
			int yp1 = y + 1 < hh ? (int)y + 1 : (int)hh - 1;
			int yp2 = y + 2 < hh ? (int)y + 2 : (int)hh - 1;
			float *d = g + (size_t)y * hw;
			const float *a = t + (size_t)ym2 * hw;
			const float *b = t + (size_t)ym1 * hw;
			const float *c = t + (size_t)yp1 * hw;
			const float *e = t + (size_t)yp2 * hw;
			for (unsigned int x = 0; x < hw; x++)
				d[x] = (a[x] + 4.0f * b[x] + 6.0f * d[x] +
					4.0f * c[x] + e[x]) * (1.0f / 16.0f);
		}
	}
	double sum = 0.0;
	size_t cnt = 0;
	for (unsigned int y = 2; y + 2 < hh; y++) {
		for (unsigned int x = 2; x + 2 < hw; x++) {
			size_t i = (size_t)y * hw + x;
			double dx = g[i + 1] - g[i - 1];
			double dy = g[i + hw] - g[i - hw];
			sum += dx * dx + dy * dy;
			cnt++;
		}
	}
	free(g); free(t);
	return cnt ? sum / (double)cnt : 0.0;
}

/* Set focus, let queued frames drain, then return one measurement frame. */
static int capture_at_focus(struct v4l2_ctx *ctx, int sfd, int focus,
			    uint8_t *frame, uint16_t *px, unsigned int w,
			    unsigned int h, unsigned int stride)
{
	if (set_ctrl_value(sfd, V4L2_CID_FOCUS_ABSOLUTE, focus) < 0) {
		perror("set focus");
		return -1;
	}
	/* Give the VCM time to move and CAMSS time to retire old buffers. */
	int settle_ms = 250;
	const char *settle_env = getenv("Y700_AF_SETTLE_MS");
	if (settle_env)
		settle_ms = atoi(settle_env);
	if (settle_ms < 0)
		settle_ms = 0;
	usleep((useconds_t)settle_ms * 1000);
	for (int i = 0; i < 4; i++) {
		if (v4l2_dequeue_copy(ctx, frame, (size_t)w * h * 2) <= 0)
			return -1;
	}
	if (v4l2_dequeue_copy(ctx, frame, (size_t)w * h * 2) <= 0)
		return -1;
	unpack_raw10(frame, w, h, stride, px);
	return 0;
}

static int af_grid_value(int i)
{
	return i == 16 ? 1023 : i * 64;
}

static int autofocus_sweep(struct v4l2_ctx *ctx, int sfd, uint8_t *frame,
			   uint16_t *px, unsigned int w, unsigned int h, int bggr)
{
	/* Hill-climb 64-DAC steps starting at the last successful focus.
	 * Starting near the answer means a typical check only needs ~4-6
	 * measurements.  A wrong/stale cache still walks to the peak. */
	int start = focus_cache_read();
	if (start < 0)
		start = 512;
	int idx = start >= 1023 ? 16 : clamp_int(start / 64, 0, 16);
	double scores[17];
	int known[17] = { 0 };

	for (;;) {
		if (!known[idx]) {
			int focus = af_grid_value(idx);
			if (capture_at_focus(ctx, sfd, focus, frame, px, w, h,
					     ctx->stride))
				return -1;
			scores[idx] = raw_sharpness(px, w, h, bggr);
			known[idx] = 1;
			fprintf(stderr, "af eval: focus=%4d sharpness=%.2f\n",
				focus, scores[idx]);
		}
		int neighbors[2] = { idx - 1, idx + 1 };
		for (int k = 0; k < 2; k++) {
			int j = neighbors[k];
			if (j < 0 || j > 16 || known[j])
				continue;
			int focus = af_grid_value(j);
			if (capture_at_focus(ctx, sfd, focus, frame, px, w, h,
					     ctx->stride))
				return -1;
			scores[j] = raw_sharpness(px, w, h, bggr);
			known[j] = 1;
			fprintf(stderr, "af eval: focus=%4d sharpness=%.2f\n",
				focus, scores[j]);
		}
		int next = idx;
		if (neighbors[0] >= 0 && scores[neighbors[0]] > scores[next])
			next = neighbors[0];
		if (neighbors[1] <= 16 && scores[neighbors[1]] > scores[next])
			next = neighbors[1];
		if (next == idx)
			break;
		idx = next;
	}
	int best = af_grid_value(idx);
	fprintf(stderr, "af: selected DAC=%d sharpness=%.2f\n", best, scores[idx]);
	return best;
}

static int snapshot(struct capture_options *opt)
{
	const struct camera_desc *cam = &cameras[opt->cam];
	char sensor_name[128], video_node[64], sensor_node[64];
	uint8_t *frame = NULL, *raw_copy = NULL;
	uint16_t *px = NULL;
	struct rgb_image rgb = { 0 };
	struct v4l2_ctx ctx;
	size_t frame_len = 0;
	int exp = opt->forced_exposure > 0 ? opt->forced_exposure : cam->exposure_start;
	int gain = opt->forced_gain >= 0 ? opt->forced_gain : cam->gain_start;
	int sfd = -1, ret = -1;
	struct frame_stats st;
	int stream_started = 0;

	if (setup_pipeline(cam, sensor_name, sizeof(sensor_name), video_node,
			   sizeof(video_node), sensor_node, sizeof(sensor_node)))
		return 2;
	sfd = open(sensor_node, O_RDWR | O_CLOEXEC);
	if (sfd < 0)
		die("open sensor subdev");

	frame = malloc((size_t)cam->width * cam->height * 2);
	raw_copy = malloc((size_t)cam->width * cam->height * 2);
	px = malloc((size_t)cam->width * cam->height * 2);
	if (!frame || !raw_copy || !px)
		die("malloc frame");
	if (set_ctrl_value(sfd, V4L2_CID_EXPOSURE, exp) < 0)
		perror("set exposure");
	if (gain >= 0 && set_ctrl_value(sfd, V4L2_CID_ANALOGUE_GAIN, gain) < 0)
		perror("set analogue gain");
	int initial_focus = opt->focus;
	if (initial_focus < 0 && cam->id == CAM_REAR && !opt->autofocus)
		initial_focus = focus_cache_read();
	if (initial_focus >= 0)
		set_ctrl_value(sfd, V4L2_CID_FOCUS_ABSOLUTE, initial_focus);
	if (v4l2_open_capture(&ctx, video_node, cam->width, cam->height)) {
		fprintf(stderr, "open capture failed\n");
		goto out;
	}
	if (v4l2_stream(&ctx, 1)) {
		perror("VIDIOC_STREAMON");
		goto out_close;
	}
	stream_started = 1;

	int iters = opt->ae ? opt->settle_iterations : 1;
	for (int i = 0; i < iters; i++) {
		/* Frames already queued when the exposure changed still carry
		 * the old setting.  Drain two complete frames so the next
		 * measurement sees the new exposure/gain.
		 */
		if (i > 0) {
			for (int skip = 0; skip < 2; skip++) {
				int n = v4l2_dequeue_copy(&ctx, frame,
							  (size_t)cam->width * cam->height * 2);
				if (n <= 0) {
					perror("VIDIOC_DQBUF (drain)");
					goto out;
				}
			}
		}
		int n = v4l2_dequeue_copy(&ctx, frame, (size_t)cam->width * cam->height * 2);
		if (n <= 0) {
			perror("VIDIOC_DQBUF");
			goto out;
		}
		frame_len = n;
		unpack_raw10(frame, cam->width, cam->height, ctx.stride, px);
		get_stats(px, cam->width, cam->height, &st);
		fprintf(stderr, "ae[%d]: exp=%d gain=%d mean=%.1f p01=%u p995=%u\n",
			i, exp, gain, st.mean, st.p01, st.p995);
		if (i + 1 < iters) {
			ae_step(cam, &st, &exp, &gain);
			if (set_ctrl_value(sfd, V4L2_CID_EXPOSURE, exp) < 0)
				perror("set exposure");
			if (gain >= 0 &&
			    set_ctrl_value(sfd, V4L2_CID_ANALOGUE_GAIN, gain) < 0)
				perror("set analogue gain");
		}
	}
	if (opt->autofocus && cam->id == CAM_REAR) {
		int best = autofocus_sweep(&ctx, sfd, frame, px, cam->width,
					   cam->height, cam->cfa_bggr);
		if (best < 0)
			goto out;
		focus_cache_write(best);
		if (capture_at_focus(&ctx, sfd, best, frame, px, cam->width,
				     cam->height, ctx.stride))
			goto out;
	}
	if (frame_len > (size_t)cam->width * cam->height * 2)
		frame_len = (size_t)cam->width * cam->height * 2;
	memcpy(raw_copy, frame, frame_len);

	if (opt->raw_out) {
		FILE *rf = fopen(opt->raw_out, "wb");
		if (rf) {
			fwrite(raw_copy, 1, frame_len, rf);
			fclose(rf);
		}
	}
	unsigned int out_rot = opt->rotation >= 0 ?
		(unsigned int)opt->rotation : cam->rotation;
	if (opt->full) {
		if (!opt->gpu ||
		    demosaic_full_gpu(px, cam->width, cam->height, out_rot, &rgb, cam->cfa_bggr) != 0) {
			if (opt->gpu)
				fprintf(stderr, "gpu demosaic failed; using CPU fallback\n");
			demosaic_full(px, cam->width, cam->height, out_rot, &rgb, cam->cfa_bggr);
		}
	} else {
		demosaic_binned(px, cam->width, cam->height, out_rot, &rgb, 2, cam->cfa_bggr);
	}
	if (write_ppm(opt->out, &rgb)) {
		perror("write output");
		goto out;
	}
	fprintf(stderr, "snapshot: %s -> %s (%ux%u) exp=%d gain=%d\n",
		cam->label, opt->out, rgb.w, rgb.h, exp, gain);
	ret = 0;
out_close:
	if (stream_started && v4l2_stream(&ctx, 0))
		perror("VIDIOC_STREAMOFF");
	v4l2_close(&ctx);
out:
	free(rgb.data); free(px); free(raw_copy); free(frame);
	if (sfd >= 0) close(sfd);
	return ret;
}

static int preview_frames(struct capture_options *opt)
{
	const struct camera_desc *cam = &cameras[opt->cam];
	signal(SIGTERM, on_stop_signal);
	signal(SIGINT, on_stop_signal);
	char sensor_name[128], video_node[64], sensor_node[64];
	uint8_t *frame = NULL;
	uint16_t *px = NULL;
	struct v4l2_ctx ctx;
	int sfd = -1, ret = -1;
	int exp = opt->forced_exposure > 0 ? opt->forced_exposure : cam->exposure_start;
	int gain = opt->forced_gain >= 0 ? opt->forced_gain : cam->gain_start;
	/* The rear sensor needs gain ~0x7c0 in normal indoor light before AF;
	 * starting at 0x3e0 made the sharpness signal too noisy. */
	if (opt->autofocus && cam->id == CAM_REAR && opt->forced_gain < 0)
		gain = cam->gain_max;
	unsigned long frame_no = 0;
	int gpu_preview = opt->gpu && opt->preview_bin == 4;

	if (setup_pipeline(cam, sensor_name, sizeof(sensor_name), video_node,
			   sizeof(video_node), sensor_node, sizeof(sensor_node)))
		return 2;
	sfd = open(sensor_node, O_RDWR | O_CLOEXEC);
	if (sfd < 0)
		die("open sensor subdev");
	frame = malloc((size_t)cam->width * cam->height * 2);
	px = malloc((size_t)cam->width * cam->height * 2);
	if (!frame || !px)
		die("malloc frame");
	if (v4l2_open_capture(&ctx, video_node, cam->width, cam->height))
		goto out;
	if (set_ctrl_value(sfd, V4L2_CID_EXPOSURE, exp) < 0)
		perror("set exposure");
	if (gain >= 0 && set_ctrl_value(sfd, V4L2_CID_ANALOGUE_GAIN, gain) < 0)
		perror("set analogue gain");
	int initial_focus = opt->focus;
	if (initial_focus < 0 && cam->id == CAM_REAR)
		initial_focus = focus_cache_read();
	if (initial_focus >= 0)
		set_ctrl_value(sfd, V4L2_CID_FOCUS_ABSOLUTE, initial_focus);
	if (v4l2_stream(&ctx, 1)) {
		perror("VIDIOC_STREAMON");
		goto out_close;
	}

	for (;;) {
		if (stop_requested)
			break;
		int n = v4l2_dequeue_copy(&ctx, frame, (size_t)cam->width * cam->height * 2);
		if (n <= 0)
			break;
		struct frame_stats st;
		struct rgb_image rgb;
		unsigned int out_rot = opt->rotation >= 0 ?
			(unsigned int)opt->rotation : cam->rotation;
		if (opt->preview_bin == 4) {
			if (gpu_preview &&
			    demosaic_raw_bin4_gpu(frame, cam->width, cam->height,
						  ctx.stride, out_rot, &rgb, &st, cam->cfa_bggr) != 0) {
				fprintf(stderr, "gpu preview failed; using CPU fallback\n");
				gpu_preview = 0;
			}
			if (!gpu_preview)
				demosaic_raw_bin4(frame, cam->width, cam->height,
						  ctx.stride, out_rot, &rgb, &st, cam->cfa_bggr);
		} else {
			unpack_raw10(frame, cam->width, cam->height, ctx.stride, px);
			get_stats(px, cam->width, cam->height, &st);
			demosaic_binned(px, cam->width, cam->height,
					out_rot, &rgb, 2, cam->cfa_bggr);
		}
		if (opt->ae && frame_no % 3 == 0) {
			int old_e = exp, old_g = gain;
			ae_step(cam, &st, &exp, &gain);
			if (exp != old_e) {
				set_ctrl_value(sfd, V4L2_CID_EXPOSURE, exp);
				fprintf(stderr, "preview ae: exp=%d mean=%.1f\n", exp, st.mean);
			}
			if (gain != old_g && gain >= 0) {
				set_ctrl_value(sfd, V4L2_CID_ANALOGUE_GAIN, gain);
				fprintf(stderr, "preview ae: gain=%d mean=%.1f\n", gain, st.mean);
			}
		}
		if (write_ppm(opt->out, &rgb)) {
			free(rgb.data);
			break;
		}
		free(rgb.data);
		frame_no++;
		/* Show the cached/default-focus frame immediately, then refine
		 * focus on the same stream before delivering later frames. */
		if (opt->autofocus && cam->id == CAM_REAR && frame_no == 1) {
			int best = autofocus_sweep(&ctx, sfd, frame, px, cam->width,
						   cam->height, cam->cfa_bggr);
			if (best >= 0) {
				set_ctrl_value(sfd, V4L2_CID_FOCUS_ABSOLUTE, best);
				focus_cache_write(best);
			}
		}
		if (opt->settle_iterations > 0 && frame_no >= (unsigned long)opt->settle_iterations)
			break;
	}
	ret = 0;
	v4l2_stream(&ctx, 0);
out_close:
	v4l2_close(&ctx);
out:
	free(px); free(frame);
	if (sfd >= 0) close(sfd);
	return ret;
}

static void usage(const char *p)
{
	fprintf(stderr,
		"usage: %s snapshot --camera front|rear [--out FILE] [--raw FILE]\n"
		"       %s [--exposure N] [--gain N] [--no-ae] [--iters N]\n"
		"       [--focus N|--autofocus] [--full] [--rotation 0|90|180|270]\n"
		"       [--preview-bin 2|4] [--gpu]\n"
		"       preview default 4 = fast quarter size; --gpu selects EGL/GLES\n"
		"       demosaic for full stills and the 4x4 preview when available\n",
		p, p);
}

int main(int argc, char **argv)
{
	struct capture_options o = {
		.cam = CAM_FRONT,
		.out = "-",
		.ae = 1,
		.settle_iterations = 5,
		.forced_exposure = 0,
		.forced_gain = -1,
		.rotation = -1,
		.focus = -1,
		.autofocus = 0,
		.full = 0,
		.gpu = 0,
		.preview_bin = 4,
	};
	static const struct option opts[] = {
		{ "camera", required_argument, 0, 'c' },
		{ "out", required_argument, 0, 'o' },
		{ "raw", required_argument, 0, 'r' },
		{ "exposure", required_argument, 0, 'e' },
		{ "gain", required_argument, 0, 'g' },
		{ "iters", required_argument, 0, 'n' },
		{ "no-ae", no_argument, 0, 'N' },
		{ "preview", no_argument, 0, 'p' },
		{ "rotation", required_argument, 0, 'R' },
		{ "focus", required_argument, 0, 'f' },
		{ "autofocus", no_argument, 0, 'F' },
		{ "full", no_argument, 0, 'A' },
		{ "gpu", no_argument, 0, 'G' },
		{ "preview-bin", required_argument, 0, 'B' },
		{ "help", no_argument, 0, 'h' },
		{ 0, 0, 0, 0 }
	};
	int c;
	while ((c = getopt_long(argc, argv, "c:o:r:e:g:n:NpR:f:FAB:Gh", opts, NULL)) != -1) {
		switch (c) {
		case 'c':
			if (!strcmp(optarg, "front")) o.cam = CAM_FRONT;
			else if (!strcmp(optarg, "rear")) o.cam = CAM_REAR;
			else { usage(argv[0]); return 2; }
			break;
		case 'o': o.out = optarg; break;
		case 'r': o.raw_out = optarg; break;
		case 'e': o.forced_exposure = atoi(optarg); break;
		case 'g': o.forced_gain = atoi(optarg); break;
		case 'n': o.settle_iterations = atoi(optarg); break;
		case 'N': o.ae = 0; break;
		case 'p': o.preview = 1; break;
		case 'R': o.rotation = atoi(optarg); break;
		case 'f': o.focus = atoi(optarg); break;
		case 'F': o.autofocus = 1; break;
		case 'A': o.full = 1; break;
		case 'G': o.gpu = 1; break;
		case 'B': o.preview_bin = atoi(optarg); break;
		default: usage(argv[0]); return 2;
		}
	}
	if (!o.preview && o.settle_iterations < 1)
		o.settle_iterations = 1;
	if (o.preview)
		return preview_frames(&o);
	return snapshot(&o);
}
