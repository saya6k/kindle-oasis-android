/* Loop a small strip of raw luma frames with EPDC partial updates until the stop file appears. */
#include <fcntl.h>
#include <linux/fb.h>
#include <linux/mxcfb.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>

static int show_frame(int fd, const struct fb_fix_screeninfo *f, unsigned char *fb,
		      const unsigned char *frame, unsigned x, unsigned y, unsigned w, unsigned h,
		      unsigned marker)
{
	for (unsigned row = 0; row < h; ++row)
		memcpy(fb + (size_t)(y + row) * f->line_length + x,
		       frame + (size_t)row * w, w);
	struct mxcfb_update_data u;
	struct mxcfb_update_marker_data m;
	memset(&u, 0, sizeof(u));
	u.update_region.left = x;
	u.update_region.top = y;
	u.update_region.width = w;
	u.update_region.height = h;
	u.waveform_mode = WAVEFORM_MODE_AUTO;
	u.update_mode = UPDATE_MODE_PARTIAL;
	u.update_marker = marker;
	u.temp = TEMP_USE_AMBIENT;
	if (ioctl(fd, MXCFB_SEND_UPDATE, &u)) { perror("MXCFB_SEND_UPDATE"); return -1; }
	memset(&m, 0, sizeof(m));
	m.update_marker = marker;
	if (ioctl(fd, MXCFB_WAIT_FOR_UPDATE_COMPLETE, &m) < 0) {
		perror("MXCFB_WAIT_FOR_UPDATE_COMPLETE");
		return -1;
	}
	return 0;
}

int main(int argc, char **argv)
{
	struct fb_var_screeninfo v;
	struct fb_fix_screeninfo f;
	if (argc < 8) {
		fprintf(stderr, "usage: %s x y w h frames-raw frame-count delay-ms [stop-file]\n", argv[0]);
		return 2;
	}
	unsigned x = (unsigned)strtoul(argv[1], NULL, 0);
	unsigned y = (unsigned)strtoul(argv[2], NULL, 0);
	unsigned w = (unsigned)strtoul(argv[3], NULL, 0);
	unsigned h = (unsigned)strtoul(argv[4], NULL, 0);
	unsigned frames = (unsigned)strtoul(argv[6], NULL, 0);
	unsigned delay_ms = (unsigned)strtoul(argv[7], NULL, 0);
	const char *stop = argc > 8 ? argv[8] : "/tmp/epdc-stop";
	if (!w || !h || !frames) return 2;

	int fd = open("/dev/fb0", O_RDWR);
	if (fd < 0) { perror("/dev/fb0"); return 1; }
	if (ioctl(fd, FBIOGET_VSCREENINFO, &v) || ioctl(fd, FBIOGET_FSCREENINFO, &f)) {
		perror("FBIOGET");
		return 1;
	}
	if (v.bits_per_pixel != 8 || x + w > v.xres || y + h > v.yres) {
		fprintf(stderr, "unsupported fb %ux%u bpp %u\n", v.xres, v.yres, v.bits_per_pixel);
		return 1;
	}
	size_t frame_bytes = (size_t)w * h;
	size_t total = frame_bytes * frames;
	unsigned char *data = malloc(total);
	if (!data) return 1;
	FILE *fp = fopen(argv[5], "rb");
	if (!fp) { perror(argv[5]); return 1; }
	if (fread(data, 1, total, fp) != total) {
		fprintf(stderr, "%s: short read\n", argv[5]);
		return 1;
	}
	fclose(fp);
	unsigned char *fb = mmap(NULL, f.smem_len, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
	if (fb == MAP_FAILED) { perror("mmap"); return 1; }

	unsigned marker = 1;
	unsigned long shown = 0;
	while (shown < 600) {
		if (access(stop, F_OK) == 0) break;
		const unsigned char *frame = data + (shown % frames) * frame_bytes;
		if (show_frame(fd, &f, fb, frame, x, y, w, h, ++marker))
			return 1;
		++shown;
		if (delay_ms) usleep(delay_ms * 1000);
	}
	return 0;
}
