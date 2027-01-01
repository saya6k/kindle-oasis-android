/* Draw a raw 8-bit full-screen luma image to /dev/fb0 and push one full EPDC update. */
#include <fcntl.h>
#include <linux/fb.h>
#include <linux/mxcfb.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>

int main(int argc, char **argv)
{
	struct fb_var_screeninfo v;
	struct fb_fix_screeninfo f;
	struct mxcfb_update_data u;
	struct mxcfb_update_marker_data m;
	if (argc < 2) {
		fprintf(stderr, "usage: %s raw-image\n", argv[0]);
		return 2;
	}
	int fd = open("/dev/fb0", O_RDWR);
	if (fd < 0) { perror("/dev/fb0"); return 1; }
	if (ioctl(fd, FBIOGET_VSCREENINFO, &v) || ioctl(fd, FBIOGET_FSCREENINFO, &f)) {
		perror("FBIOGET");
		return 1;
	}
	if (v.bits_per_pixel != 8) {
		fprintf(stderr, "unsupported bpp %u\n", v.bits_per_pixel);
		return 1;
	}
	unsigned char *row = malloc(v.xres);
	if (!row) return 1;
	FILE *fp = fopen(argv[1], "rb");
	if (!fp) { perror(argv[1]); return 1; }
	unsigned char *p = mmap(NULL, f.smem_len, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
	if (p == MAP_FAILED) { perror("mmap"); return 1; }
	for (unsigned y = 0; y < v.yres; ++y) {
		if (fread(row, 1, v.xres, fp) != v.xres) {
			memset(row, 0xff, v.xres);
		}
		memcpy(p + (size_t)y * f.line_length, row, v.xres);
	}
	fclose(fp);
	free(row);
	memset(&u, 0, sizeof(u));
	u.update_region.left = 0;
	u.update_region.top = 0;
	u.update_region.width = v.xres;
	u.update_region.height = v.yres;
	u.waveform_mode = WAVEFORM_MODE_AUTO;
	u.update_mode = UPDATE_MODE_FULL;
	u.update_marker = 1;
	u.temp = TEMP_USE_AMBIENT;
	if (ioctl(fd, MXCFB_SEND_UPDATE, &u)) { perror("MXCFB_SEND_UPDATE"); return 1; }
	memset(&m, 0, sizeof(m));
	m.update_marker = 1;
	if (ioctl(fd, MXCFB_WAIT_FOR_UPDATE_COMPLETE, &m) < 0) {
		perror("WAIT_FOR_UPDATE_COMPLETE");
		return 1;
	}
	return 0;
}
