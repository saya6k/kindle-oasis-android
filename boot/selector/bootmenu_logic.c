// SPDX-License-Identifier: GPL-2.0-only
#include "bootmenu_logic.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

const char *choice_name(enum boot_choice c)
{
	switch (c) {
	case BOOT_CHOICE_ANDROID17:
		return "android17";
	case BOOT_CHOICE_KINDLEOS:
		return "kindleos";
	default:
		return "none";
	}
}

static int is_ws(unsigned char c)
{
	return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

enum boot_choice parse_last_choice(const char *text, size_t len)
{
	size_t a = 0, b = len;
	char buf[32];

	if (!text)
		return BOOT_CHOICE_ANDROID17;
	while (a < b && (is_ws((unsigned char)text[a]) || text[a] == '\0'))
		a++;
	while (b > a && (is_ws((unsigned char)text[b - 1]) || text[b - 1] == '\0'))
		b--;
	if (b - a >= sizeof(buf))
		return BOOT_CHOICE_ANDROID17;
	for (size_t i = 0; i < b - a; i++) {
		if (text[a + i] == '\0')
			return BOOT_CHOICE_ANDROID17;
		buf[i] = text[a + i];
	}
	buf[b - a] = '\0';
	if (!strcmp(buf, "android17"))
		return BOOT_CHOICE_ANDROID17;
	if (!strcmp(buf, "kindleos"))
		return BOOT_CHOICE_KINDLEOS;
	return BOOT_CHOICE_ANDROID17;
}

enum boot_choice hit_test(int x, int y)
{
	if (x < 0 || x >= SCREEN_W || y < 0 || y >= SCREEN_H)
		return BOOT_CHOICE_NONE;
	return x < MENU_MID_X ? BOOT_CHOICE_ANDROID17 : BOOT_CHOICE_KINDLEOS;
}

int bootmenu_write_choice(const char *path, enum boot_choice c)
{
	char tmp[512];
	const char *name;
	int fd, n, len;
	size_t plen = strlen(path);

	if (c != BOOT_CHOICE_ANDROID17 && c != BOOT_CHOICE_KINDLEOS) {
		errno = EINVAL;
		return -1;
	}
	if (plen + 5 >= sizeof(tmp)) {
		errno = ENAMETOOLONG;
		return -1;
	}
	snprintf(tmp, sizeof(tmp), "%s.tmp", path);
	name = choice_name(c);
	len = (int)strlen(name);
	fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
	if (fd < 0)
		return -1;
	n = (int)write(fd, name, len);
	if (n == len)
		n = (int)write(fd, "\n", 1);
	if (n != 1) {
		close(fd);
		unlink(tmp);
		return -1;
	}
	if (fsync(fd) < 0 && errno != EINVAL && errno != EROFS) {
		int saved = errno;
		close(fd);
		unlink(tmp);
		errno = saved;
		return -1;
	}
	if (close(fd) < 0) {
		unlink(tmp);
		return -1;
	}
	if (rename(tmp, path) < 0) {
		int saved = errno;
		unlink(tmp);
		errno = saved;
		return -1;
	}
	return 0;
}

void touch_reset(struct touch_state *s, int ignore_until_release)
{
	memset(s, 0, sizeof(*s));
	s->ignore_until_release = ignore_until_release;
}

int touch_any_active(const struct touch_state *s)
{
	if (s->btn_touch)
		return 1;
	for (int i = 0; i < TOUCH_MAX_SLOTS; i++)
		if (s->slots[i].active)
			return 1;
	return 0;
}

static int pick_xy(const struct touch_state *s, int *x, int *y)
{
	const struct touch_slot *sl = &s->slots[s->cur_slot];
	if (sl->active && sl->has_xy == 3) {
		*x = sl->x;
		*y = sl->y;
		return 1;
	}
	for (int i = 0; i < TOUCH_MAX_SLOTS; i++) {
		const struct touch_slot *t = &s->slots[i];
		if (t->active && t->has_xy == 3) {
			*x = t->x;
			*y = t->y;
			return 1;
		}
	}
	if (s->ptr_has_xy == 3) {
		*x = s->ptr_x;
		*y = s->ptr_y;
		return 1;
	}
	return 0;
}

enum boot_choice touch_feed_event(struct touch_state *s,
				  const struct input_event *ev)
{
	if (ev->type == EV_SYN && ev->code == SYN_REPORT) {
		if (s->ignore_until_release) {
			if (s->saw_release && !touch_any_active(s)) {
				s->ignore_until_release = 0;
				s->saw_release = 0;
			}
			s->new_contact = 0;
			return BOOT_CHOICE_NONE;
		}
		if (s->new_contact) {
			int x, y;
			if (pick_xy(s, &x, &y)) {
				s->new_contact = 0;
				return hit_test(x, y);
			}
		}
		return BOOT_CHOICE_NONE;
	}

	if (ev->type == EV_KEY && ev->code == BTN_TOUCH) {
		if (ev->value) {
			if (!s->btn_touch)
				s->new_contact = 1;
			s->btn_touch = 1;
		} else {
			if (s->btn_touch)
				s->saw_release = 1;
			s->btn_touch = 0;
			if (!touch_any_active(s))
				s->new_contact = 0;
		}
		return BOOT_CHOICE_NONE;
	}

	if (ev->type == EV_ABS) {
		switch (ev->code) {
		case ABS_MT_SLOT:
			if (ev->value >= 0 && ev->value < TOUCH_MAX_SLOTS)
				s->cur_slot = ev->value;
			break;
		case ABS_MT_TRACKING_ID:
			if (ev->value >= 0) {
				if (!s->slots[s->cur_slot].active)
					s->new_contact = 1;
				s->slots[s->cur_slot].active = 1;
			} else {
				s->slots[s->cur_slot].active = 0;
				s->slots[s->cur_slot].has_xy = 0;
				s->saw_release = 1;
				if (!touch_any_active(s))
					s->new_contact = 0;
			}
			break;
		case ABS_MT_POSITION_X:
			s->slots[s->cur_slot].x = ev->value;
			s->slots[s->cur_slot].has_xy |= 1;
			break;
		case ABS_MT_POSITION_Y:
			s->slots[s->cur_slot].y = ev->value;
			s->slots[s->cur_slot].has_xy |= 2;
			break;
		case ABS_X:
			s->ptr_x = ev->value;
			s->ptr_has_xy |= 1;
			break;
		case ABS_Y:
			s->ptr_y = ev->value;
			s->ptr_has_xy |= 2;
			break;
		default:
			break;
		}
	}
	return BOOT_CHOICE_NONE;
}
