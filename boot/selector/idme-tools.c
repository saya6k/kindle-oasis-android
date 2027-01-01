// SPDX-License-Identifier: GPL-2.0-only
/* IDME temp-update helpers for the duet boot selector.
 *
 * idme-set-bootmode: copy boot0 IDME 5 KiB (0x5E000..0x5F3FF) into the
 * U-Boot IDME temp area at user raw 0x3F000, change only the 16-byte bootmode
 * field at +0x1000, keep the magic at +0x1F0, write + fsync + readback.
 * --dry-run writes the 5 KiB image to a file instead of touching the device.
 *
 * idme-clear-update: zero the 5 KiB temp area at user raw 0x3F000 + fsync +
 * verify.
 */
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define BOOT0_IDME_OFF 0x5E000ULL
#define TEMP_OFF 0x3F000ULL
#define IDME_LEN 5120
#define MAGIC_OFF 0x1F0
#define BOOTMODE_OFF 0x1000
#define BOOTMODE_LEN 16
#define MAGIC "abcdefghhgfedcba"

static const char *prog;
static const char *user_dev = "/dev/mmcblk1";
static const char *boot0_dev = "/dev/mmcblk1boot0";

static void usage(void)
{
	fprintf(stderr,
		"usage: %s [--dry-run OUT] [--user-dev DEV] [--boot0-dev DEV] <main|diags>\n"
		"       %s [--dry-run OUT] [--user-dev DEV]\n",
		prog, prog);
}

static ssize_t pread_full(int fd, void *buf, size_t len, off_t off)
{
	size_t done = 0;
	while (done < len) {
		ssize_t r = pread(fd, (char *)buf + done, len - done,
				  off + (off_t)done);
		if (r < 0) {
			if (errno == EINTR)
				continue;
			return -1;
		}
		if (r == 0)
			break;
		done += (size_t)r;
	}
	return (ssize_t)done;
}

static int pwrite_full(int fd, const void *buf, size_t len, off_t off)
{
	size_t done = 0;
	while (done < len) {
		ssize_t w = pwrite(fd, (const char *)buf + done, len - done,
				   off + (off_t)done);
		if (w < 0) {
			if (errno == EINTR)
				continue;
			return -1;
		}
		done += (size_t)w;
	}
	return 0;
}

static void trim_field(const unsigned char *field, size_t len, char *out)
{
	size_t n = 0;
	while (n < len && field[n] && field[n] != 0xff)
		n++;
	memcpy(out, field, n);
	out[n] = '\0';
}

static int do_dry_diff(const unsigned char *orig, const unsigned char *neu)
{
	int changed = 0;
	int outside = 0;
	printf("byte diff (boot0 IDME -> image):\n");
	for (int i = 0; i < IDME_LEN; i++) {
		if (orig[i] != neu[i]) {
			changed++;
			if (i < BOOTMODE_OFF || i >= BOOTMODE_OFF + BOOTMODE_LEN) {
				outside++;
				printf("  UNEXPECTED off=+0x%03x 0x%02x -> 0x%02x\n",
				       i, orig[i], neu[i]);
			}
		}
	}
	printf("changed=%d outside_bootmode=%d bootmode_off=+0x%03x len=%d magic_off=+0x%03x\n",
	       changed, outside, BOOTMODE_OFF, BOOTMODE_LEN, MAGIC_OFF);
	printf("magic=%s\n", memcmp(neu + MAGIC_OFF, MAGIC, 16) == 0 ? "ok" : "BAD");
	char oldm[17], newm[17];
	trim_field(orig + BOOTMODE_OFF, BOOTMODE_LEN, oldm);
	trim_field(neu + BOOTMODE_OFF, BOOTMODE_LEN, newm);
	printf("bootmode: '%s' -> '%s'\n", oldm, newm);
	return outside ? -1 : 0;
}

static int cmd_set(int argc, char **argv)
{
	const char *out = NULL;
	const char *val = NULL;

	for (int i = 1; i < argc; i++) {
		if (!strcmp(argv[i], "--dry-run") && i + 1 < argc)
			out = argv[++i];
		else if (!strcmp(argv[i], "--user-dev") && i + 1 < argc)
			user_dev = argv[++i];
		else if (!strcmp(argv[i], "--boot0-dev") && i + 1 < argc)
			boot0_dev = argv[++i];
		else if (!strcmp(argv[i], "--help") || !strcmp(argv[i], "-h")) {
			usage();
			return 0;
		} else if (argv[i][0] == '-') {
			fprintf(stderr, "%s: unknown/incomplete option %s\n", prog, argv[i]);
			return 2;
		} else if (!val) {
			val = argv[i];
		} else {
			fprintf(stderr, "%s: too many arguments\n", prog);
			return 2;
		}
	}
	if (!val || (strcmp(val, "main") && strcmp(val, "diags"))) {
		fprintf(stderr, "%s: bootmode must be 'main' or 'diags'\n", prog);
		return 2;
	}

	unsigned char orig[IDME_LEN], neu[IDME_LEN];
	int fd = open(boot0_dev, O_RDONLY | O_CLOEXEC);
	if (fd < 0) {
		fprintf(stderr, "%s: open %s: %s\n", prog, boot0_dev, strerror(errno));
		return 1;
	}
	ssize_t r = pread_full(fd, orig, IDME_LEN, (off_t)BOOT0_IDME_OFF);
	close(fd);
	if (r != IDME_LEN) {
		fprintf(stderr, "%s: read %s@0x%llx: got %zd, want %d: %s\n",
			prog, boot0_dev, (unsigned long long)BOOT0_IDME_OFF, r,
			IDME_LEN, r < 0 ? strerror(errno) : "short read");
		return 1;
	}
	if (memcmp(orig + MAGIC_OFF, MAGIC, 16) != 0) {
		fprintf(stderr, "%s: boot0 IDME magic missing at +0x%x\n",
			prog, MAGIC_OFF);
		return 1;
	}
	/* Sanity: the IDME block mostly contains ASCII fields; reject garbage. */
	for (int i = 0; i < IDME_LEN; i++) {
		unsigned char c = orig[i];
		if (c != 0 && c != 0xff && (c < 0x20 || c > 0x7e)) {
			fprintf(stderr, "%s: unexpected byte 0x%02x at +0x%03x\n",
				prog, c, i);
			return 1;
		}
	}
	memcpy(neu, orig, IDME_LEN);
	memset(neu + BOOTMODE_OFF, 0, BOOTMODE_LEN);
	memcpy(neu + BOOTMODE_OFF, val, strlen(val));
	memcpy(neu + MAGIC_OFF, MAGIC, 16);

	if (do_dry_diff(orig, neu) != 0) {
		fprintf(stderr, "%s: diff outside bootmode field\n", prog);
		return 1;
	}

	if (out) {
		int ofd = open(out, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
		if (ofd < 0 || pwrite_full(ofd, neu, IDME_LEN, 0) < 0 ||
		    fsync(ofd) < 0) {
			fprintf(stderr, "%s: write %s: %s\n", prog, out,
				strerror(errno));
			if (ofd >= 0)
				close(ofd);
			return 1;
		}
		close(ofd);
		ofd = open(out, O_RDONLY | O_CLOEXEC);
		unsigned char chk[IDME_LEN];
		if (ofd < 0 || pread_full(ofd, chk, IDME_LEN, 0) != IDME_LEN ||
		    memcmp(chk, neu, IDME_LEN) != 0) {
			fprintf(stderr, "%s: %s readback mismatch\n", prog, out);
			if (ofd >= 0)
				close(ofd);
			return 1;
		}
		close(ofd);
		printf("dry-run wrote %s (%d bytes), no device write\n", out, IDME_LEN);
		return 0;
	}

	fd = open(user_dev, O_RDWR | O_CLOEXEC);
	if (fd < 0) {
		fprintf(stderr, "%s: open %s: %s\n", prog, user_dev, strerror(errno));
		return 1;
	}
	if (pwrite_full(fd, neu, IDME_LEN, (off_t)TEMP_OFF) < 0 || fsync(fd) < 0) {
		fprintf(stderr, "%s: write %s@0x%llx: %s\n", prog, user_dev,
			(unsigned long long)TEMP_OFF, strerror(errno));
		close(fd);
		return 1;
	}
	unsigned char chk[IDME_LEN];
	r = pread_full(fd, chk, IDME_LEN, (off_t)TEMP_OFF);
	close(fd);
	if (r != IDME_LEN || memcmp(chk, neu, IDME_LEN) != 0) {
		fprintf(stderr, "%s: temp readback mismatch (%zd)\n", prog, r);
		return 1;
	}
	printf("wrote IDME temp to %s@0x%llx bootmode=%s magic ok readback ok\n",
	       user_dev, (unsigned long long)TEMP_OFF, val);
	return 0;
}

static int cmd_clear(int argc, char **argv)
{
	const char *out = NULL;
	for (int i = 1; i < argc; i++) {
		if (!strcmp(argv[i], "--dry-run") && i + 1 < argc)
			out = argv[++i];
		else if (!strcmp(argv[i], "--user-dev") && i + 1 < argc)
			user_dev = argv[++i];
		else if (!strcmp(argv[i], "--help") || !strcmp(argv[i], "-h")) {
			usage();
			return 0;
		} else {
			fprintf(stderr, "%s: bad option %s\n", prog, argv[i]);
			return 2;
		}
	}
	unsigned char zeros[IDME_LEN];
	memset(zeros, 0, sizeof(zeros));
	if (out) {
		int fd = open(out, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
		if (fd < 0 || pwrite_full(fd, zeros, IDME_LEN, 0) < 0 ||
		    fsync(fd) < 0) {
			fprintf(stderr, "%s: write %s: %s\n", prog, out, strerror(errno));
			if (fd >= 0)
				close(fd);
			return 1;
		}
		close(fd);
		printf("dry-run wrote zero image %s\n", out);
		return 0;
	}
	int fd = open(user_dev, O_RDWR | O_CLOEXEC);
	if (fd < 0) {
		fprintf(stderr, "%s: open %s: %s\n", prog, user_dev, strerror(errno));
		return 1;
	}
	if (pwrite_full(fd, zeros, IDME_LEN, (off_t)TEMP_OFF) < 0 || fsync(fd) < 0) {
		fprintf(stderr, "%s: zero %s@0x%llx: %s\n", prog, user_dev,
			(unsigned long long)TEMP_OFF, strerror(errno));
		close(fd);
		return 1;
	}
	unsigned char chk[IDME_LEN];
	ssize_t r = pread_full(fd, chk, IDME_LEN, (off_t)TEMP_OFF);
	close(fd);
	if (r != IDME_LEN) {
		fprintf(stderr, "%s: readback failed (%zd)\n", prog, r);
		return 1;
	}
	for (int i = 0; i < IDME_LEN; i++) {
		if (chk[i] != 0) {
			fprintf(stderr, "%s: temp not zero at +0x%03x\n", prog, i);
			return 1;
		}
	}
	printf("cleared IDME temp %s@0x%llx readback zero\n", user_dev,
	       (unsigned long long)TEMP_OFF);
	return 0;
}

int main(int argc, char **argv)
{
	prog = argv[0];
	const char *base = strrchr(prog, '/');
	prog = base ? base + 1 : prog;
	if (strstr(prog, "clear"))
		return cmd_clear(argc, argv);
	if (strstr(prog, "set"))
		return cmd_set(argc, argv);
	fprintf(stderr, "unknown tool name %s\n", prog);
	return 2;
}
