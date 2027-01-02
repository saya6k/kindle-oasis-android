// SPDX-License-Identifier: GPL-2.0-only
/* EPDC boot selector menu for Kindle Oasis 1 (duet).
 *
 * Shows two full-screen 8-bit luma images (Android 17 / KindleOS), highlights
 * the last booted OS from /kus/boot-last, accepts a touchscreen tap on the
 * left (x < 536 = android17) or right (x >= 536 = kindleos) half, or after 5 s
 * without input keeps the highlighted choice.  Writes /tmp/boot-choice and
 * exits 0; on any internal error exits nonzero so init falls back to KindleOS.
 */
#define _GNU_SOURCE
#include "bootmenu_logic.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/fb.h>
#include <linux/mxcfb.h>
#include <poll.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#define DEFAULT_LAST "/kus/boot-last"
#define DEFAULT_CHOICE "/tmp/boot-choice"
#define DEFAULT_IMG_ANDROID "/menu-android17.raw"
#define DEFAULT_IMG_KINDLEOS "/menu-kindleos.raw"
#define DEFAULT_TIMEOUT_MS 5000
#define DEFAULT_FB "/dev/fb0"
#define DEFAULT_LOG "/tmp/bootmenu.log"
#define BAR_CELLS 10
#define BAR_CELL_W 58
#define BAR_CELL_H 28
#define BAR_GAP 10
#define BAR_X 201
#define BAR_Y 1324
#define MENU_BG 0xf2
/* The panel's A2 waveform is a 2-level black/white mode: use pure 0x00 and
 * 0xff for pixels that A2 must drive, not the menu's near-black/near-white
 * background grays (0x10/0xf2 quantize to 4-bit levels 1/15 and A2 skips the
 * 1->15 transition). */
#define BAR_OUTLINE 0x00
#define BAR_FILL 0x00
#define BAR_EMPTY 0xff
#ifndef WAVEFORM_MODE_A2
#define WAVEFORM_MODE_A2 6
#endif
#ifndef WAVEFORM_MODE_GC16
#define WAVEFORM_MODE_GC16 2
#endif

struct display;
static void display_bar_pixels(struct display *d, int filled);

static int kmsg_fd = -1;
static int log_fd = -1;

static void raw_write_all(int fd, const char *s, size_t n)
{
	while (n) {
		ssize_t w = write(fd, s, n);
		if (w < 0) {
			if (errno == EINTR)
				continue;
			return;
		}
		s += w;
		n -= (size_t)w;
	}
}

static void sel_log(const char *fmt, ...)
{
	char buf[512];
	va_list ap;
	int n;

	va_start(ap, fmt);
	n = vsnprintf(buf, sizeof(buf), fmt, ap);
	va_end(ap);
	if (n < 0)
		return;
	if (n > (int)sizeof(buf) - 2)
		n = (int)sizeof(buf) - 2;
	if (n == 0 || buf[n - 1] != '\n')
		buf[n++] = '\n';
	buf[n] = '\0';
	if (kmsg_fd >= 0) {
		char line[600];
		int m = snprintf(line, sizeof(line), "SEL: %s", buf);
		if (m > 0)
			raw_write_all(kmsg_fd, line, (size_t)m);
	}
	if (log_fd >= 0)
		raw_write_all(log_fd, buf, (size_t)n);
}

static void on_alarm(int sig)
{
	(void)sig;
	static const char msg[] = "SEL: bootmenu alarm timeout, exiting\n";
	if (kmsg_fd >= 0)
		raw_write_all(kmsg_fd, msg, sizeof(msg) - 1);
	if (log_fd >= 0)
		raw_write_all(log_fd, msg, sizeof(msg) - 1);
	_exit(3);
}

static long long now_ms(void)
{
	struct timespec ts;
	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (long long)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

struct display {
	int fd;
	struct fb_var_screeninfo v;
	struct fb_fix_screeninfo f;
	unsigned char *mem;
	unsigned marker;
};

static int display_open(struct display *d, const char *dev)
{
	memset(d, 0, sizeof(*d));
	d->fd = open(dev, O_RDWR | O_CLOEXEC);
	if (d->fd < 0) {
		sel_log("display: open %s failed: %s", dev, strerror(errno));
		return -1;
	}
	if (ioctl(d->fd, FBIOGET_VSCREENINFO, &d->v) < 0 ||
	    ioctl(d->fd, FBIOGET_FSCREENINFO, &d->f) < 0) {
		sel_log("display: FBIOGET failed: %s", strerror(errno));
		close(d->fd);
		d->fd = -1;
		return -1;
	}
	if (d->v.bits_per_pixel != 8 || d->v.xres != SCREEN_W ||
	    d->v.yres != SCREEN_H || d->f.line_length < d->v.xres ||
	    (size_t)d->f.line_length * d->v.yres > d->f.smem_len) {
		sel_log("display: unsupported fb %ux%u bpp=%u line=%u smem=%u",
			d->v.xres, d->v.yres, d->v.bits_per_pixel,
			d->f.line_length, d->f.smem_len);
		close(d->fd);
		d->fd = -1;
		return -1;
	}
	d->mem = mmap(NULL, d->f.smem_len, PROT_READ | PROT_WRITE,
		      MAP_SHARED, d->fd, 0);
	if (d->mem == MAP_FAILED) {
		sel_log("display: mmap failed: %s", strerror(errno));
		d->mem = NULL;
		close(d->fd);
		d->fd = -1;
		return -1;
	}
	sel_log("display: %ux%u bpp=%u line=%u rotate=%u",
		d->v.xres, d->v.yres, d->v.bits_per_pixel,
		d->f.line_length, d->v.rotate);
	return 0;
}

static int display_show(struct display *d, const char *path, int bar_cells)
{
	const size_t need = (size_t)SCREEN_W * SCREEN_H;
	unsigned char *raw;
	struct stat st;
	int fd = open(path, O_RDONLY | O_CLOEXEC);
	if (fd < 0) {
		sel_log("display: open image %s failed: %s", path, strerror(errno));
		return -1;
	}
	if (fstat(fd, &st) < 0 || st.st_size < (off_t)need) {
		sel_log("display: image %s too short (%lld < %zu)", path,
			(long long)st.st_size, need);
		close(fd);
		return -1;
	}
	raw = malloc(need);
	if (!raw) {
		close(fd);
		return -1;
	}
	size_t got = 0;
	while (got < need) {
		ssize_t r = read(fd, raw + got, need - got);
		if (r < 0) {
			if (errno == EINTR)
				continue;
			sel_log("display: read %s failed: %s", path, strerror(errno));
			free(raw);
			close(fd);
			return -1;
		}
		if (r == 0)
			break;
		got += (size_t)r;
	}
	close(fd);
	if (got != need) {
		sel_log("display: image %s short read %zu", path, got);
		free(raw);
		return -1;
	}
	for (unsigned y = 0; y < SCREEN_H; y++) {
		unsigned char *dst = d->mem + (size_t)y * d->f.line_length;
		memcpy(dst, raw + (size_t)y * SCREEN_W, SCREEN_W);
		if (d->f.line_length > SCREEN_W)
			memset(dst + SCREEN_W, 0xff, d->f.line_length - SCREEN_W);
	}
	free(raw);
	if (bar_cells >= 0)
		display_bar_pixels(d, bar_cells);

	struct mxcfb_update_data u;
	struct mxcfb_update_marker_data m;
	memset(&u, 0, sizeof(u));
	u.update_region.left = 0;
	u.update_region.top = 0;
	u.update_region.width = d->v.xres;
	u.update_region.height = d->v.yres;
	u.waveform_mode = WAVEFORM_MODE_AUTO;
	u.update_mode = UPDATE_MODE_FULL;
	u.update_marker = ++d->marker;
	u.temp = TEMP_USE_AMBIENT;
	if (ioctl(d->fd, MXCFB_SEND_UPDATE, &u) < 0) {
		sel_log("display: SEND_UPDATE %s failed: %s", path, strerror(errno));
		return -1;
	}
	memset(&m, 0, sizeof(m));
	m.update_marker = d->marker;
	if (ioctl(d->fd, MXCFB_WAIT_FOR_UPDATE_COMPLETE, &m) < 0) {
		if (errno == EINTR)
			return 0;
		sel_log("display: WAIT_UPDATE %s failed: %s", path, strerror(errno));
		return -1;
	}
	sel_log("display: shown %s at %lld ms", path, now_ms());
	return 0;
}

static void display_close(struct display *d)
{
	if (d->mem && d->mem != MAP_FAILED)
		munmap(d->mem, d->f.smem_len);
	if (d->fd >= 0)
		close(d->fd);
}

static void display_fill_rect(struct display *d, int x, int y, int w, int h,
			      unsigned char value)
{
	if (x < 0) {
		w += x;
		x = 0;
	}
	if (y < 0) {
		h += y;
		y = 0;
	}
	if (x + w > (int)d->v.xres)
		w = (int)d->v.xres - x;
	if (y + h > (int)d->v.yres)
		h = (int)d->v.yres - y;
	if (w <= 0 || h <= 0)
		return;
	for (int r = 0; r < h; r++)
		memset(d->mem + (size_t)(y + r) * d->f.line_length + x,
		       value, (size_t)w);
}

static int display_update_rect(struct display *d, int x, int y, int w, int h,
			       int waveform, int update_mode)
{
	struct mxcfb_update_data u;
	struct mxcfb_update_marker_data m;

	memset(&u, 0, sizeof(u));
	u.update_region.left = (unsigned int)x;
	u.update_region.top = (unsigned int)y;
	u.update_region.width = (unsigned int)w;
	u.update_region.height = (unsigned int)h;
	u.waveform_mode = waveform;
	u.update_mode = update_mode;
	u.update_marker = ++d->marker;
	u.temp = TEMP_USE_AMBIENT;
	if (ioctl(d->fd, MXCFB_SEND_UPDATE, &u) < 0)
		return -1;
	memset(&m, 0, sizeof(m));
	m.update_marker = d->marker;
	if (ioctl(d->fd, MXCFB_WAIT_FOR_UPDATE_COMPLETE, &m) < 0 &&
	    errno != EINTR)
		return -1;
	return 0;
}

/* Draw one countdown cell: black outline, black interior when filled. */
static void display_bar_cell(struct display *d, int i, int filled)
{
	int x = BAR_X + i * (BAR_CELL_W + BAR_GAP);

	display_fill_rect(d, x, BAR_Y, BAR_CELL_W, BAR_CELL_H, BAR_OUTLINE);
	display_fill_rect(d, x + 2, BAR_Y + 2, BAR_CELL_W - 4,
			  BAR_CELL_H - 4, filled ? BAR_FILL : BAR_EMPTY);
}

/* Paint all 10 cells into the framebuffer before the initial full update. */
static void display_bar_pixels(struct display *d, int filled)
{
	int total_w = BAR_CELLS * BAR_CELL_W + (BAR_CELLS - 1) * BAR_GAP;

	if (filled < 0)
		filled = 0;
	if (filled > BAR_CELLS)
		filled = BAR_CELLS;
	display_fill_rect(d, BAR_X - 4, BAR_Y - 4, total_w + 8,
			  BAR_CELL_H + 8, MENU_BG);
	for (int i = 0; i < BAR_CELLS; i++)
		display_bar_cell(d, i, i < filled);
}

/* Clear cells [first, last] after the initial full GC16 frame and send one
 * fast A2 partial update for the changed cells. */
static int display_bar_clear_range(struct display *d, int first, int last)
{
	int x0, x1;

	if (first < 0)
		first = 0;
	if (last >= BAR_CELLS)
		last = BAR_CELLS - 1;
	if (first > last)
		return 0;
	for (int i = first; i <= last; i++)
		display_bar_cell(d, i, 0);
	x0 = BAR_X + first * (BAR_CELL_W + BAR_GAP);
	x1 = BAR_X + last * (BAR_CELL_W + BAR_GAP) + BAR_CELL_W;
	long long t0 = now_ms();
	int rc = display_update_rect(d, x0 - 2, BAR_Y - 2, x1 - x0 + 4,
				     BAR_CELL_H + 4, WAVEFORM_MODE_A2,
				     UPDATE_MODE_PARTIAL);
	sel_log("bar: clear %d..%d region=%d,%d %dx%d rc=%d %lldms",
		first, last, x0 - 2, BAR_Y - 2, x1 - x0 + 4,
		BAR_CELL_H + 4, rc, now_ms() - t0);
	return rc;
}

static int read_last_choice(const char *path, char *raw, size_t rawsz)
{
	int fd = open(path, O_RDONLY | O_CLOEXEC);
	ssize_t r;

	if (fd < 0) {
		sel_log("last: %s missing/unreadable (%s), default android17",
			path, strerror(errno));
		if (rawsz)
			raw[0] = '\0';
		return -1;
	}
	r = read(fd, raw, rawsz - 1);
	close(fd);
	if (r < 0) {
		sel_log("last: read %s failed (%s), default android17",
			path, strerror(errno));
		if (rawsz)
			raw[0] = '\0';
		return -1;
	}
	raw[r] = '\0';
	return (int)r;
}

static int evdev_pressed(int fd)
{
	unsigned char keys[(KEY_MAX + 8) / 8];
	memset(keys, 0, sizeof(keys));
	if (ioctl(fd, EVIOCGKEY(sizeof(keys)), keys) >= 0) {
		if (BTN_TOUCH / 8 < (int)sizeof(keys) &&
		    (keys[BTN_TOUCH / 8] & (1u << (BTN_TOUCH % 8))))
			return 1;
	}
	struct input_absinfo ai;
	int slots = 1;
	if (ioctl(fd, EVIOCGABS(ABS_MT_SLOT), &ai) >= 0 && ai.maximum >= 0)
		slots = ai.maximum + 1;
	if (slots > TOUCH_MAX_SLOTS)
		slots = TOUCH_MAX_SLOTS;
	int req[TOUCH_MAX_SLOTS + 1];
	memset(req, 0, sizeof(req));
	req[0] = ABS_MT_TRACKING_ID;
	if (ioctl(fd, EVIOCGMTSLOTS((slots + 1) * (int)sizeof(int)), req) >= 0) {
		for (int i = 1; i <= slots; i++)
			if (req[i] >= 0)
				return 1;
	}
	return 0;
}

static int open_touch(const char *forced, char *name, size_t namesz,
		      char *path, size_t pathsz)
{
	if (forced && forced[0]) {
		int fd = open(forced, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
		if (fd < 0)
			return -1;
		memset(name, 0, namesz);
		ioctl(fd, EVIOCGNAME(namesz - 1), name);
		snprintf(path, pathsz, "%s", forced);
		return fd;
	}
	for (int i = 0; i < 32; i++) {
		char p[64];
		snprintf(p, sizeof(p), "/dev/input/event%d", i);
		int fd = open(p, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
		if (fd < 0)
			continue;
		char n[128];
		memset(n, 0, sizeof(n));
		if (ioctl(fd, EVIOCGNAME(sizeof(n) - 1), n) >= 0 &&
		    strstr(n, "cyttsp4")) {
			snprintf(name, namesz, "%s", n);
			snprintf(path, pathsz, "%s", p);
			return fd;
		}
		close(fd);
	}
	return -1;
}

static void drain_events(int fd)
{
	struct input_event evs[64];
	for (;;) {
		ssize_t n = read(fd, evs, sizeof(evs));
		if (n <= 0) {
			if (n < 0 && errno == EINTR)
				continue;
			break;
		}
		if ((size_t)n < sizeof(evs[0]))
			break;
	}
}

int main(int argc, char **argv)
{
	const char *last_path = DEFAULT_LAST;
	const char *choice_path = DEFAULT_CHOICE;
	const char *img_android = DEFAULT_IMG_ANDROID;
	const char *img_kindleos = DEFAULT_IMG_KINDLEOS;
	const char *fb_dev = DEFAULT_FB;
	const char *touch_dev = NULL;
	int timeout_ms = DEFAULT_TIMEOUT_MS;

	for (int i = 1; i < argc; i++) {
		if (!strcmp(argv[i], "--last") && i + 1 < argc)
			last_path = argv[++i];
		else if (!strcmp(argv[i], "--choice") && i + 1 < argc)
			choice_path = argv[++i];
		else if (!strcmp(argv[i], "--img-android") && i + 1 < argc)
			img_android = argv[++i];
		else if (!strcmp(argv[i], "--img-kindleos") && i + 1 < argc)
			img_kindleos = argv[++i];
		else if (!strcmp(argv[i], "--fb-dev") && i + 1 < argc)
			fb_dev = argv[++i];
		else if (!strcmp(argv[i], "--touch-dev") && i + 1 < argc)
			touch_dev = argv[++i];
		else if (!strcmp(argv[i], "--timeout-ms") && i + 1 < argc)
			timeout_ms = atoi(argv[++i]);
		else {
			fprintf(stderr, "usage: %s [options]\n", argv[0]);
			return 2;
		}
	}
	if (timeout_ms < 0)
		timeout_ms = 0;

	kmsg_fd = open("/dev/kmsg", O_WRONLY | O_CLOEXEC);
	log_fd = open(DEFAULT_LOG, O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC, 0644);
	struct sigaction sa;
	memset(&sa, 0, sizeof(sa));
	sa.sa_handler = on_alarm;
	sigaction(SIGALRM, &sa, NULL);
	alarm(45);

	char raw_last[128];
	read_last_choice(last_path, raw_last, sizeof(raw_last));
	enum boot_choice highlight =
		parse_last_choice(raw_last, strlen(raw_last));
	sel_log("start: last='%s' highlight=%s timeout=%dms pid=%d",
		raw_last, choice_name(highlight), timeout_ms, (int)getpid());

	struct display disp;
	if (display_open(&disp, fb_dev) < 0)
		return 2;
	const char *first_img = highlight == BOOT_CHOICE_KINDLEOS ?
		img_kindleos : img_android;
	if (display_show(&disp, first_img, timeout_ms > 0 ? BAR_CELLS : -1) < 0) {
		display_close(&disp);
		return 2;
	}
	long long start = now_ms();
	long long deadline = start + timeout_ms;

	char tn[128], tp[64];
	int evfd = open_touch(touch_dev, tn, sizeof(tn), tp, sizeof(tp));
	if (evfd < 0) {
		sel_log("touch: no cyttsp4 input device found");
		display_close(&disp);
		return 2;
	}
	sel_log("touch: using %s (%s)", tp, tn);
	drain_events(evfd);
	int pressed = evdev_pressed(evfd);
	struct touch_state ts;
	touch_reset(&ts, pressed);
	sel_log("touch: initial pressed=%d", pressed);

	/*
	 * Clear one cell every timeout/10 ms, starting as soon as the touch
	 * device is ready.  Each A2 update finishes in ~240 ms, so the first
	 * visual clear lands near 0.5 s and the last near the 5 s deadline
	 * without accumulating polling or update jitter.
	 */
	long long bar_start = now_ms();
	long long bar_interval = timeout_ms / BAR_CELLS;
	if (bar_interval < 1)
		bar_interval = 1;
	int show_bar = timeout_ms > 0;
	int last_cells = timeout_ms > 0 ? BAR_CELLS : 0;
	int bar_cleared = 0;
	enum boot_choice choice = BOOT_CHOICE_NONE;
	int by_touch = 0;
	while (now_ms() < deadline) {
		if (show_bar && bar_cleared < BAR_CELLS) {
			long long target = bar_start +
				(long long)bar_cleared * bar_interval;
			if (now_ms() >= target) {
				int cells = BAR_CELLS - bar_cleared - 1;
				if (display_bar_clear_range(&disp, cells,
							    last_cells - 1) < 0) {
					sel_log("bar: update failed: %s; disabling bar",
						strerror(errno));
					show_bar = 0;
				} else {
					last_cells = cells;
					bar_cleared++;
				}
			}
		}
		long long now = now_ms();
		long long rem = deadline - now;
		if (rem <= 0)
			break;
		if (show_bar && bar_cleared < BAR_CELLS) {
			long long bar_wait = bar_start +
				(long long)bar_cleared * bar_interval - now;
			if (bar_wait < rem)
				rem = bar_wait;
		}
		if (rem > 50)
			rem = 50;
		if (rem < 0)
			rem = 0;
		struct pollfd pfd;
		pfd.fd = evfd;
		pfd.events = POLLIN;
		pfd.revents = 0;
		int pr = poll(&pfd, 1, (int)rem);
		if (pr < 0) {
			if (errno == EINTR)
				continue;
			sel_log("touch: poll failed: %s", strerror(errno));
			display_close(&disp);
			return 2;
		}
		if (pr == 0)
			continue;
		if (pfd.revents & (POLLERR | POLLHUP | POLLNVAL)) {
			sel_log("touch: error revents=0x%x", pfd.revents);
			display_close(&disp);
			return 2;
		}
		if (pfd.revents & POLLIN) {
			struct input_event evs[32];
			ssize_t n = read(evfd, evs, sizeof(evs));
			if (n < 0) {
				if (errno == EAGAIN || errno == EWOULDBLOCK) {
					continue;
				}
				if (errno == EINTR)
					continue;
				sel_log("touch: read failed: %s", strerror(errno));
				display_close(&disp);
				return 2;
			}
			size_t cnt = (size_t)n / sizeof(evs[0]);
			for (size_t i = 0; i < cnt; i++) {
				enum boot_choice c = touch_feed_event(&ts, &evs[i]);
				if (c != BOOT_CHOICE_NONE) {
					choice = c;
					by_touch = 1;
					break;
				}
			}
			if (choice != BOOT_CHOICE_NONE)
				break;
		}
	}
	close(evfd);

	if (choice == BOOT_CHOICE_NONE) {
		choice = highlight;
		sel_log("timeout after %dms, keep highlight=%s",
			timeout_ms, choice_name(choice));
	} else {
		sel_log("touched after %lldms, choice=%s", now_ms() - start,
			choice_name(choice));
	}
	if (choice != highlight) {
		const char *img = choice == BOOT_CHOICE_KINDLEOS ?
			img_kindleos : img_android;
		if (display_show(&disp, img, -1) < 0)
			sel_log("selection image %s failed (continuing with %s)",
				img, choice_name(choice));
	}
	display_close(&disp);
	if (bootmenu_write_choice(choice_path, choice) < 0) {
		sel_log("write choice %s failed: %s", choice_path, strerror(errno));
		return 2;
	}
	sel_log("exit 0: choice=%s by_touch=%d", choice_name(choice), by_touch);
	return 0;
}
