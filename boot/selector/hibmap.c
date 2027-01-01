// SPDX-License-Identifier: GPL-2.0-only
/*
 * hibmap - map a file on the Kindle user store FAT as a dm-linear block
 * device for swsusp hibernation, without using a loop device.
 *
 *   hibmap map FILE PARTITION BASE [NAME]
 *   hibmap check FILE
 *   hibmap remove DEV_OR_NAME
 *
 * FILE is on the FAT file system that starts BASE bytes into PARTITION.
 * FIBMAP gives the file's blocks relative to the FAT mount, so the dm-linear
 * table points the new block device straight at those sectors of PARTITION.
 * The table always uses dm-linear, even for a contiguous file; a resume must
 * not depend on a loop device. The device name is written to stdout.
 *
 * check validates the swsusp header written at the start of the swap area:
 * the swap signature is kept in orig_sig and the swsusp magic in sig. The
 * kernel still validates the image and its CRC/flags when resuming.
 */
#define _GNU_SOURCE
#define _FILE_OFFSET_BITS 64
#include <errno.h>
#include <fcntl.h>
#include <linux/dm-ioctl.h>
#include <linux/fs.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <unistd.h>

#define PAGE_SIZE_ 4096
#define DM_NAME "duet-hib"

struct ext {
	unsigned long long start, len;	/* 512-byte sectors */
};

static int dm_ctl_open(void)
{
	int ctl = open("/dev/mapper/control", O_RDWR);
	if (ctl < 0)
		ctl = open("/dev/device-mapper", O_RDWR);
	return ctl;
}

static int die(const char *what)
{
	fprintf(stderr, "hibmap: %s: %s\n", what, strerror(errno));
	return 1;
}

static void dm_init(struct dm_ioctl *io, size_t size, const char *name)
{
	memset(io, 0, sizeof(*io));
	io->version[0] = DM_VERSION_MAJOR;
	io->data_size = size;
	io->data_start = sizeof(*io);
	strncpy(io->name, name, sizeof(io->name) - 1);
	io->name[sizeof(io->name) - 1] = 0;
}

/* Creates the dm-linear device and returns its node in path. */
static int dm_linear(const char *name, const char *part, const struct ext *e,
		     unsigned int n, char *path, size_t pathsz)
{
	struct dm_ioctl io, *t;
	struct dm_target_spec *s;
	size_t size = sizeof(io), off;
	unsigned long long pos = 0;
	unsigned int i;
	char *buf;
	dev_t dev;
	int ctl, ret = 1;

	if (!n)
		return errno = EINVAL, die("empty extent list");
	ctl = dm_ctl_open();
	if (ctl < 0)
		return die("device-mapper control");
	dm_init(&io, sizeof(io), name);
	if (ioctl(ctl, DM_DEV_CREATE, &io)) {
		die("DM_DEV_CREATE");
		goto out;
	}
	dev = io.dev;
	snprintf(path, pathsz, "/dev/dm-%u", minor(dev));
	for (i = 0; i < n; i++)
		size += (sizeof(*s) + strlen(part) + 32 + 7) & ~7UL;
	buf = calloc(1, size);
	if (!buf) {
		die("calloc");
		goto remove;
	}
	t = (struct dm_ioctl *)buf;
	dm_init(t, size, name);
	t->target_count = n;
	t->flags = 0;	/* read-write: resume must be able to swap signatures */
	off = sizeof(*t);
	for (i = 0; i < n; i++) {
		size_t len;

		s = (struct dm_target_spec *)(buf + off);
		s->sector_start = pos;
		s->length = e[i].len;
		strcpy(s->target_type, "linear");
		len = sprintf((char *)(s + 1), "%s %llu", part, e[i].start) + 1;
		s->next = (sizeof(*s) + len + 7) & ~7UL;
		off += s->next;
		pos += e[i].len;
	}
	if (ioctl(ctl, DM_TABLE_LOAD, t)) {
		die("DM_TABLE_LOAD");
		free(buf);
		goto remove;
	}
	free(buf);
	dm_init(&io, sizeof(io), name);	/* no flag resumes the new table */
	if (ioctl(ctl, DM_DEV_SUSPEND, &io)) {
		die("DM_DEV_SUSPEND");
		goto remove;
	}
	for (i = 0; i < 100 && access(path, F_OK); i++)
		usleep(20000);	/* devtmpfs makes the node */
	if (access(path, F_OK)) {
		if (mknod(path, S_IFBLK | 0600, dev) && errno != EEXIST) {
			die("mknod dm node");
			goto remove;
		}
	}
	ret = 0;
	goto out;

remove:
	{
		struct dm_ioctl rem;

		dm_init(&rem, sizeof(rem), name);
		if (ioctl(ctl, DM_DEV_REMOVE, &rem))
			fprintf(stderr, "hibmap: cleanup DM_DEV_REMOVE: %s\n",
				strerror(errno));
	}
out:
	close(ctl);
	return ret;
}

static int cmd_map(int argc, char **argv)
{
	struct stat st;
	struct ext *e;
	unsigned long long base, left;
	const char *name;
	int bsz, fd, ret = 1;
	unsigned int b, i, n, ne, spb, step;
	char dev[64];

	if (argc < 4 || argc > 5)
		return fprintf(stderr,
			"usage: hibmap map FILE PARTITION BASE [NAME]\n"), 2;
	name = argc == 5 ? argv[4] : DM_NAME;
	base = strtoull(argv[3], NULL, 0);
	if (base % 512) {
		errno = EINVAL;
		return die("BASE is not a multiple of 512");
	}
	fd = open(argv[1], O_RDONLY);
	if (fd < 0 || fstat(fd, &st))
		return die(argv[1]);
	if (!S_ISREG(st.st_mode) || st.st_size <= 0 || st.st_size % 512) {
		close(fd);
		errno = EINVAL;
		return die("file size");
	}
	if (ioctl(fd, FIGETBSZ, &bsz) || bsz <= 0 || bsz % 512 || bsz > 1048576) {
		close(fd);
		errno = EINVAL;
		return die("FIGETBSZ");
	}
	/* FAT hands out whole clusters: ask once for each, not for each 512-byte block. */
	step = st.st_blksize > bsz && st.st_blksize % bsz == 0 ?
		st.st_blksize / bsz : 1;
	n = ((st.st_size + bsz - 1) / bsz + step - 1) / step;
	spb = bsz / 512 * step;
	e = calloc(n, sizeof(*e));
	if (!e) {
		close(fd);
		return die("calloc");
	}
	ne = 0;
	left = st.st_size / 512;
	for (i = 0; i < n; i++) {
		unsigned long long len = left < spb ? left : spb;
		unsigned long long at;

		b = i * step;
		errno = 0;
		if (ioctl(fd, FIBMAP, &b) || !b) {
			if (!errno)
				errno = EIO;
			die("FIBMAP");
			close(fd);
			free(e);
			return 1;
		}
		at = base / 512 + (unsigned long long)b * (bsz / 512);
		if (ne && e[ne - 1].start + e[ne - 1].len == at)
			e[ne - 1].len += len;
		else
			e[ne].start = at, e[ne++].len = len;
		left -= len;
	}
	close(fd);
	if (left) {
		free(e);
		errno = EINVAL;
		return die("extent coverage");
	}
	ret = dm_linear(name, argv[2], e, ne, dev, sizeof(dev));
	if (!ret) {
		fprintf(stderr, "hibmap: %s -> %s name=%s extent(s)=%u bytes=%lld\n",
			argv[1], dev, name, ne, (long long)st.st_size);
		printf("%s\n", dev);
	}
	free(e);
	return ret;
}

static uint32_t le32(const unsigned char *p)
{
	return (uint32_t)p[0] | (uint32_t)p[1] << 8 |
	       (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static uint64_t le64(const unsigned char *p)
{
	return (uint64_t)le32(p) | (uint64_t)le32(p + 4) << 32;
}

static int cmd_check(int argc, char **argv)
{
	static const unsigned char sig[10] = "S1SUSPEND";
	unsigned char hdr[PAGE_SIZE_];
	struct stat st;
	uint32_t flags;
	uint64_t image;
	ssize_t got;
	int fd;

	if (argc != 2)
		return fprintf(stderr, "usage: hibmap check FILE\n"), 2;
	fd = open(argv[1], O_RDONLY);
	if (fd < 0)
		return die(argv[1]);
	if (fstat(fd, &st) || !S_ISREG(st.st_mode)) {
		close(fd);
		errno = EINVAL;
		return die("not a regular file");
	}
	if (st.st_size < PAGE_SIZE_ || st.st_size % 512) {
		close(fd);
		errno = EINVAL;
		fprintf(stderr, "hibmap: %s: invalid swap size %lld\n",
			argv[1], (long long)st.st_size);
		return 1;
	}
	got = pread(fd, hdr, sizeof(hdr), 0);
	close(fd);
	if (got != (ssize_t)sizeof(hdr)) {
		errno = EIO;
		return die("read header");
	}
	/* struct swsusp_header is packed; the 10-byte signatures sit at the
	 * end of page 0: orig_sig at 4076, sig at 4086. */
	if (memcmp(hdr + 4086, sig, 10)) {
		fprintf(stderr, "hibmap: %s: swsusp signature not found\n", argv[1]);
		return 1;
	}
	if (memcmp(hdr + 4076, "SWAPSPACE2", 10) &&
	    memcmp(hdr + 4076, "SWAP-SPACE", 10)) {
		fprintf(stderr, "hibmap: %s: swap signature missing in orig_sig\n",
			argv[1]);
		return 1;
	}
	flags = le32(hdr + 4072);
	image = le64(hdr + 4064);
	printf("ok flags=0x%x image=%llu\n", flags, (unsigned long long)image);
	return 0;
}

static int cmd_remove(int argc, char **argv)
{
	struct dm_ioctl io;
	char name[DM_NAME_LEN] = "";
	char sysfs[256];
	const char *arg;
	char *slash;
	int ctl, ret;

	if (argc != 2)
		return fprintf(stderr, "usage: hibmap remove DEV_OR_NAME\n"), 2;
	arg = argv[1];
	if (!strncmp(arg, "/dev/", 5)) {
		const char *base = arg + 5;
		const char *leaf = strrchr(base, '/');

		leaf = leaf ? leaf + 1 : base;
		snprintf(sysfs, sizeof(sysfs), "/sys/block/%s/dm/name", leaf);
		{
			FILE *f = fopen(sysfs, "r");
			if (!f) {
				/* Already gone is a successful cleanup. */
				if (errno == ENOENT)
					return 0;
				return die(sysfs);
			}
			if (!fgets(name, sizeof(name), f)) {
				fclose(f);
				errno = EINVAL;
				return die("read dm name");
			}
			fclose(f);
		}
		slash = strchr(name, '\n');
		if (slash)
			*slash = 0;
		if (!name[0]) {
			errno = EINVAL;
			return die("empty dm name");
		}
	} else {
		snprintf(name, sizeof(name), "%s", arg);
	}
	ctl = dm_ctl_open();
	if (ctl < 0)
		return die("device-mapper control");
	dm_init(&io, sizeof(io), name);
	if (ioctl(ctl, DM_DEV_REMOVE, &io)) {
		if (errno == ENXIO || errno == ENODEV)
			ret = 0;
		else
			ret = die("DM_DEV_REMOVE");
	} else {
		ret = 0;
	}
	close(ctl);
	if (!ret)
		printf("removed %s\n", name);
	return ret;
}

int main(int argc, char **argv)
{
	if (argc < 2) {
		fprintf(stderr,
			"usage: hibmap map FILE PARTITION BASE [NAME]\n"
			"       hibmap check FILE\n"
			"       hibmap remove DEV_OR_NAME\n");
		return 2;
	}
	if (!strcmp(argv[1], "map"))
		return cmd_map(argc - 1, argv + 1);
	if (!strcmp(argv[1], "check"))
		return cmd_check(argc - 1, argv + 1);
	if (!strcmp(argv[1], "remove"))
		return cmd_remove(argc - 1, argv + 1);
	fprintf(stderr, "hibmap: unknown command '%s'\n", argv[1]);
	return 2;
}
