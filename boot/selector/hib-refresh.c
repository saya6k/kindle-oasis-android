// SPDX-License-Identifier: GPL-2.0-only
/*
 * hib-refresh - request one full EPDC update for the restored framebuffer.
 *
 * During hibernation resume the selector has drawn its menu on the panel.
 * swsusp restores the Android framebuffer memory, but the EPDC hardware can
 * still be showing the last selector image.  The restored Android task runs
 * this helper after resume to push the restored contents to the panel.
 */
#include <errno.h>
#include <fcntl.h>
#include <linux/fb.h>
#include <linux/mxcfb.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

int main(int argc, char **argv)
{
	const char *dev = argc > 1 ? argv[1] : "/dev/fb0";
	struct mxcfb_update_data u;
	struct mxcfb_update_marker_data m;
	struct fb_var_screeninfo v;
	struct fb_fix_screeninfo f;
	int fd, ret = 0;

	fd = open(dev, O_RDWR | O_CLOEXEC);
	if (fd < 0) {
		fprintf(stderr, "hib-refresh: open %s: %s\n", dev,
			strerror(errno));
		return 1;
	}
	if (ioctl(fd, FBIOGET_VSCREENINFO, &v) < 0 ||
	    ioctl(fd, FBIOGET_FSCREENINFO, &f) < 0) {
		fprintf(stderr, "hib-refresh: FBIOGET: %s\n", strerror(errno));
		close(fd);
		return 1;
	}
	memset(&u, 0, sizeof(u));
	u.update_region.left = 0;
	u.update_region.top = 0;
	u.update_region.width = v.xres;
	u.update_region.height = v.yres;
	u.waveform_mode = WAVEFORM_MODE_AUTO;
	u.update_mode = UPDATE_MODE_FULL;
	u.update_marker = 1;
	u.temp = TEMP_USE_AMBIENT;
	if (ioctl(fd, MXCFB_SEND_UPDATE, &u) < 0) {
		fprintf(stderr, "hib-refresh: SEND_UPDATE: %s\n",
			strerror(errno));
		ret = 1;
	} else {
		memset(&m, 0, sizeof(m));
		m.update_marker = 1;
		if (ioctl(fd, MXCFB_WAIT_FOR_UPDATE_COMPLETE, &m) < 0 &&
		    errno != EINTR) {
			fprintf(stderr, "hib-refresh: WAIT_UPDATE: %s\n",
				strerror(errno));
			ret = 1;
		}
	}
	close(fd);
	return ret;
}
