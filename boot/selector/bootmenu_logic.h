// SPDX-License-Identifier: GPL-2.0-only
#ifndef BOOTMENU_LOGIC_H
#define BOOTMENU_LOGIC_H

#include <linux/input.h>
#include <stddef.h>

#define SCREEN_W 1072
#define SCREEN_H 1448
#define MENU_MID_X 536

enum boot_choice {
	BOOT_CHOICE_NONE = -1,
	BOOT_CHOICE_ANDROID17 = 0,
	BOOT_CHOICE_KINDLEOS = 1,
};

const char *choice_name(enum boot_choice c);
enum boot_choice parse_last_choice(const char *text, size_t len);
enum boot_choice hit_test(int x, int y);
int bootmenu_write_choice(const char *path, enum boot_choice c);

#define TOUCH_MAX_SLOTS 16
struct touch_slot {
	int active;
	int x, y;
	unsigned has_xy;
};

struct touch_state {
	struct touch_slot slots[TOUCH_MAX_SLOTS];
	int cur_slot;
	int btn_touch;
	int ignore_until_release;
	int saw_release;
	int new_contact;
	int ptr_x, ptr_y;
	unsigned ptr_has_xy;
};

void touch_reset(struct touch_state *s, int ignore_until_release);
int touch_any_active(const struct touch_state *s);
enum boot_choice touch_feed_event(struct touch_state *s,
				  const struct input_event *ev);

#endif
