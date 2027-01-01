// SPDX-License-Identifier: GPL-2.0-only
/* Host unit tests for bootmenu_logic + choice file writing. */
#include "bootmenu_logic.h"

#include <errno.h>
#include <fcntl.h>
#include <linux/input.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int failures;

#define CHECK(cond, ...) do { \
	if (!(cond)) { \
		failures++; \
		fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__); \
		fprintf(stderr, __VA_ARGS__); \
		fprintf(stderr, "\n"); \
	} \
} while (0)

static struct input_event ev(int type, int code, int value)
{
	struct input_event e;
	memset(&e, 0, sizeof(e));
	e.type = type;
	e.code = (unsigned short)code;
	e.value = value;
	return e;
}

static enum boot_choice feed(struct touch_state *s, const struct input_event *evs,
			     size_t n)
{
	enum boot_choice c = BOOT_CHOICE_NONE;
	for (size_t i = 0; i < n; i++) {
		enum boot_choice r = touch_feed_event(s, &evs[i]);
		if (r != BOOT_CHOICE_NONE)
			c = r;
	}
	return c;
}

#define SYN() ev(EV_SYN, SYN_REPORT, 0)

static void test_parse_last(void)
{
	CHECK(parse_last_choice("android17\n", 10) == BOOT_CHOICE_ANDROID17, "android");
	CHECK(parse_last_choice("kindleos\n", 9) == BOOT_CHOICE_KINDLEOS, "kindle");
	CHECK(parse_last_choice(" \tkindleos\r\n", 12) == BOOT_CHOICE_KINDLEOS, "trim");
	CHECK(parse_last_choice("", 0) == BOOT_CHOICE_ANDROID17, "empty");
	CHECK(parse_last_choice("bogus", 5) == BOOT_CHOICE_ANDROID17, "bogus");
	CHECK(parse_last_choice("kindleosX", 9) == BOOT_CHOICE_ANDROID17, "suffix");
	CHECK(parse_last_choice("android17\0kindleos", 18) == BOOT_CHOICE_ANDROID17, "embedded nul");
	CHECK(parse_last_choice("kindleos", 8) == BOOT_CHOICE_KINDLEOS, "no newline");
	CHECK(parse_last_choice(NULL, 0) == BOOT_CHOICE_ANDROID17, "null");
}

static void test_hit(void)
{
	CHECK(hit_test(0, 0) == BOOT_CHOICE_ANDROID17, "left edge");
	CHECK(hit_test(535, 700) == BOOT_CHOICE_ANDROID17, "x=535 left");
	CHECK(hit_test(536, 700) == BOOT_CHOICE_KINDLEOS, "x=536 right");
	CHECK(hit_test(1071, 1447) == BOOT_CHOICE_KINDLEOS, "bottom right");
	CHECK(hit_test(1072, 0) == BOOT_CHOICE_NONE, "x oob");
	CHECK(hit_test(-1, 0) == BOOT_CHOICE_NONE, "x neg");
	CHECK(hit_test(0, 1448) == BOOT_CHOICE_NONE, "y oob");
}

static void test_touch(void)
{
	struct touch_state s;
	enum boot_choice c;

	touch_reset(&s, 0);
	struct input_event tap_left[] = {
		ev(EV_ABS, ABS_MT_SLOT, 0),
		ev(EV_ABS, ABS_MT_TRACKING_ID, 5),
		ev(EV_ABS, ABS_MT_POSITION_X, 100),
		ev(EV_ABS, ABS_MT_POSITION_Y, 800),
		ev(EV_KEY, BTN_TOUCH, 1),
		ev(EV_ABS, ABS_X, 100),
		ev(EV_ABS, ABS_Y, 800),
		SYN(),
	};
	c = feed(&s, tap_left, sizeof(tap_left) / sizeof(tap_left[0]));
	CHECK(c == BOOT_CHOICE_ANDROID17, "left tap -> android, got %d", c);

	touch_reset(&s, 0);
	struct input_event tap_right[] = {
		ev(EV_ABS, ABS_MT_SLOT, 0),
		ev(EV_ABS, ABS_MT_TRACKING_ID, 1),
		ev(EV_ABS, ABS_MT_POSITION_X, 536),
		ev(EV_ABS, ABS_MT_POSITION_Y, 100),
		SYN(),
	};
	c = feed(&s, tap_right, sizeof(tap_right) / sizeof(tap_right[0]));
	CHECK(c == BOOT_CHOICE_KINDLEOS, "right tap x=536 -> kindleos, got %d", c);

	/* Movement while a contact stays active must not re-select. */
	struct input_event move[] = {
		ev(EV_ABS, ABS_MT_POSITION_X, 900),
		SYN(),
	};
	CHECK(feed(&s, move, sizeof(move) / sizeof(move[0])) == BOOT_CHOICE_NONE,
	      "move without new contact must not select");

	/* Release then new tap selects again (including same highlighted item). */
	struct input_event release[] = {
		ev(EV_ABS, ABS_MT_TRACKING_ID, -1),
		ev(EV_KEY, BTN_TOUCH, 0),
		SYN(),
	};
	CHECK(feed(&s, release, sizeof(release) / sizeof(release[0])) == BOOT_CHOICE_NONE,
	      "release is not a choice");
	struct input_event tap2[] = {
		ev(EV_ABS, ABS_MT_TRACKING_ID, 7),
		ev(EV_ABS, ABS_MT_POSITION_X, 200),
		ev(EV_ABS, ABS_MT_POSITION_Y, 400),
		ev(EV_KEY, BTN_TOUCH, 1),
		SYN(),
	};
	CHECK(feed(&s, tap2, sizeof(tap2) / sizeof(tap2[0])) == BOOT_CHOICE_ANDROID17,
	      "second tap after release");

	/* Stale touch held at startup: ignore until release, then next tap works. */
	touch_reset(&s, 1);
	struct input_event stale_move[] = {
		ev(EV_ABS, ABS_MT_SLOT, 0),
		ev(EV_ABS, ABS_MT_POSITION_X, 900),
		ev(EV_ABS, ABS_MT_POSITION_Y, 400),
		ev(EV_KEY, BTN_TOUCH, 1),
		SYN(),
	};
	CHECK(feed(&s, stale_move, sizeof(stale_move) / sizeof(stale_move[0])) == BOOT_CHOICE_NONE,
	      "stale touch ignored");
	struct input_event stale_release[] = {
		ev(EV_ABS, ABS_MT_TRACKING_ID, -1),
		ev(EV_KEY, BTN_TOUCH, 0),
		SYN(),
	};
	CHECK(feed(&s, stale_release, sizeof(stale_release) / sizeof(stale_release[0])) == BOOT_CHOICE_NONE,
	      "stale release ignored");
	struct input_event fresh[] = {
		ev(EV_ABS, ABS_MT_TRACKING_ID, 9),
		ev(EV_ABS, ABS_MT_POSITION_X, 700),
		ev(EV_ABS, ABS_MT_POSITION_Y, 500),
		ev(EV_KEY, BTN_TOUCH, 1),
		SYN(),
	};
	CHECK(feed(&s, fresh, sizeof(fresh) / sizeof(fresh[0])) == BOOT_CHOICE_KINDLEOS,
	      "fresh tap after stale release");

	/* Missing coordinates: wait for a frame with them, don't guess. */
	touch_reset(&s, 0);
	struct input_event noxy[] = {
		ev(EV_ABS, ABS_MT_TRACKING_ID, 3),
		SYN(),
	};
	CHECK(feed(&s, noxy, sizeof(noxy) / sizeof(noxy[0])) == BOOT_CHOICE_NONE,
	      "no coordinates");
	struct input_event xy[] = {
		ev(EV_ABS, ABS_MT_POSITION_X, 300),
		ev(EV_ABS, ABS_MT_POSITION_Y, 600),
		SYN(),
	};
	CHECK(feed(&s, xy, sizeof(xy) / sizeof(xy[0])) == BOOT_CHOICE_ANDROID17,
	      "coordinates arrive next frame");

	/* Pointer-emulation only (no MT events). */
	touch_reset(&s, 0);
	struct input_event ptr[] = {
		ev(EV_ABS, ABS_X, 800),
		ev(EV_ABS, ABS_Y, 300),
		ev(EV_KEY, BTN_TOUCH, 1),
		SYN(),
	};
	CHECK(feed(&s, ptr, sizeof(ptr) / sizeof(ptr[0])) == BOOT_CHOICE_KINDLEOS,
	      "pointer emulation tap");
}

static void test_write_choice(void)
{
	char dir[] = "/tmp/bmtestXXXXXX";
	char path[256], buf[64];
	FILE *fp;
	int fd;
	struct stat st;

	CHECK(mkdtemp(dir) != NULL, "mkdtemp");
	snprintf(path, sizeof(path), "%s/choice", dir);
	CHECK(bootmenu_write_choice(path, BOOT_CHOICE_KINDLEOS) == 0, "write kindleos");
	fp = fopen(path, "r");
	CHECK(fp != NULL, "open choice");
	if (fp) {
		CHECK(fgets(buf, sizeof(buf), fp) != NULL && !strcmp(buf, "kindleos\n"),
		      "file content kindleos");
		fclose(fp);
	}
	CHECK(bootmenu_write_choice(path, BOOT_CHOICE_ANDROID17) == 0, "overwrite android");
	fp = fopen(path, "r");
	if (fp) {
		CHECK(fgets(buf, sizeof(buf), fp) != NULL && !strcmp(buf, "android17\n"),
		      "file content android17");
		fclose(fp);
	}
	CHECK(stat(path, &st) == 0 && (st.st_mode & 0777) == 0644, "mode");
	CHECK(bootmenu_write_choice("/nonexistent-dir/x/choice", BOOT_CHOICE_KINDLEOS) < 0,
	      "write to missing dir must fail");
	CHECK(bootmenu_write_choice(path, BOOT_CHOICE_NONE) < 0, "invalid choice rejected");
	fd = open(dir, O_RDONLY);
	if (fd >= 0)
		close(fd);
	snprintf(path, sizeof(path), "%s/choice", dir);
	unlink(path);
	rmdir(dir);
}

int main(void)
{
	test_parse_last();
	test_hit();
	test_touch();
	test_write_choice();
	if (failures) {
		fprintf(stderr, "%d failure(s)\n", failures);
		return 1;
	}
	puts("bootmenu logic tests OK");
	return 0;
}
