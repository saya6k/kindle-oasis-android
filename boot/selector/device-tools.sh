#!/bin/sh
# SPDX-License-Identifier: GPL-2.0-only
# On-device helpers for the experimental Oasis 1 dual-boot selector.
#
# Run as root on stock KindleOS (/dev/mmcblk0*, kernel 3.0.35) or in the
# selector/Android initramfs (/dev/mmcblk1*, kernel 6.12).  Device names are
# always explicit: writing to the wrong eMMC or boot partition is destructive.
#
# Commands:
#   device-tools.sh backup --user-dev DEV --boot0-dev DEV --boot1-dev DEV --outdir DIR
#   device-tools.sh write-selector --user-dev DEV UIMAGE [--expected-sha256 SHA]
#   device-tools.sh verify-selector --user-dev DEV UIMAGE [--expected-sha256 SHA]
#   device-tools.sh write-env --boot1-dev DEV ENV_BIN [--expected-sha256 SHA]
#   device-tools.sh verify-env --boot1-dev DEV ENV_BIN [--expected-sha256 SHA]
#   device-tools.sh restore-boot1 --boot1-dev DEV BOOT1_BACKUP [--expected-sha256 SHA]
#   device-tools.sh restore-diag --user-dev DEV DIAG_SLOT_BACKUP [--expected-sha256 SHA]
#   device-tools.sh discard-hib --dir MOUNTED_USER_STORE_DIR
set -eu

DIAG_SECTOR=29192     # 0xE41000 / 512
DIAG_BYTES=14680064   # 14 MiB
DIAG_SECTORS=28672    # 14 MiB / 512
ENV_SECTOR=192        # 0x30000 / 1024
ENV_BYTES=1024
BOOT_BYTES=2097152    # 2 MiB
USER_BYTES=33554432   # 32 MiB

usage() {
	cat <<'EOF' >&2
usage:
  device-tools.sh backup --user-dev DEV --boot0-dev DEV --boot1-dev DEV --outdir DIR
  device-tools.sh write-selector --user-dev DEV UIMAGE [--expected-sha256 SHA]
  device-tools.sh verify-selector --user-dev DEV UIMAGE [--expected-sha256 SHA]
  device-tools.sh write-env --boot1-dev DEV ENV_BIN [--expected-sha256 SHA]
  device-tools.sh verify-env --boot1-dev DEV ENV_BIN [--expected-sha256 SHA]
  device-tools.sh restore-boot1 --boot1-dev DEV BOOT1_BACKUP [--expected-sha256 SHA]
  device-tools.sh restore-diag --user-dev DEV DIAG_SLOT_BACKUP [--expected-sha256 SHA]
  device-tools.sh discard-hib --dir MOUNTED_USER_STORE_DIR
EOF
	exit 2
}

die() {
	echo "device-tools: $*" >&2
	exit 1
}

sha_file() {
	sha256sum "$1" | awk '{print $1}'
}

file_size() {
	wc -c < "$1" | tr -d ' '
}

check_size() {
	actual=$(file_size "$1")
	[ "$actual" = "$2" ] || die "$1 is $actual bytes, expected $2"
}

check_expected() {
	actual=$(sha_file "$1")
	if [ -n "$2" ] && [ "$actual" != "$2" ]; then
		die "$1 sha256 $actual does not match expected $2"
	fi
	printf '%s\n' "$actual"
}

RO_SYS=
cleanup() {
	if [ -n "$RO_SYS" ]; then
		echo 1 > "$RO_SYS" 2>/dev/null || true
	fi
}
trap cleanup 0

force_ro_off() {
	RO_SYS=/sys/block/${1##*/}/force_ro
	[ -e "$RO_SYS" ] || die "missing $RO_SYS"
	echo 0 > "$RO_SYS" 2>/dev/null || die "cannot write $RO_SYS"
}

force_ro_on() {
	if [ -n "$RO_SYS" ]; then
		echo 1 > "$RO_SYS" 2>/dev/null || die "cannot restore $RO_SYS"
		RO_SYS=
	fi
}

cmd=${1:-}
[ -n "$cmd" ] || usage
shift

case "$cmd" in
backup)
	user= boot0= boot1= out=
	while [ $# -gt 0 ]; do
		case "$1" in
		--user-dev) [ $# -ge 2 ] || usage; user=$2; shift 2 ;;
		--boot0-dev) [ $# -ge 2 ] || usage; boot0=$2; shift 2 ;;
		--boot1-dev) [ $# -ge 2 ] || usage; boot1=$2; shift 2 ;;
		--outdir) [ $# -ge 2 ] || usage; out=$2; shift 2 ;;
		*) usage ;;
		esac
	done
	[ -n "$user" ] && [ -n "$boot0" ] && [ -n "$boot1" ] && [ -n "$out" ] || usage
	for f in boot0.bin boot1.bin user-first32MiB.bin diag-slot.bin MANIFEST.sha256; do
		[ ! -e "$out/$f" ] || die "$out/$f already exists; use a fresh directory"
	done
	mkdir -p "$out"
	dd if="$boot0" of="$out/boot0.bin" bs=1048576 count=2
	dd if="$boot1" of="$out/boot1.bin" bs=1048576 count=2
	dd if="$user" of="$out/user-first32MiB.bin" bs=1048576 count=32
	dd if="$user" of="$out/diag-slot.bin" bs=512 skip=$DIAG_SECTOR count=$DIAG_SECTORS
	sync
	check_size "$out/boot0.bin" $BOOT_BYTES
	check_size "$out/boot1.bin" $BOOT_BYTES
	check_size "$out/user-first32MiB.bin" $USER_BYTES
	check_size "$out/diag-slot.bin" $DIAG_BYTES
	( cd "$out" && sha256sum boot0.bin boot1.bin user-first32MiB.bin diag-slot.bin > MANIFEST.sha256 )
	( cd "$out" && cat MANIFEST.sha256 )
	;;

write-selector|verify-selector)
	user= expected= img=
	while [ $# -gt 0 ]; do
		case "$1" in
		--user-dev) [ $# -ge 2 ] || usage; user=$2; shift 2 ;;
		--expected-sha256) [ $# -ge 2 ] || usage; expected=$2; shift 2 ;;
		-*) usage ;;
		*) [ -z "$img" ] || usage; img=$1; shift ;;
		esac
	done
	[ -n "$user" ] && [ -n "$img" ] || usage
	[ -f "$img" ] || die "$img is not a regular file"
	size=$(file_size "$img")
	[ "$size" -gt 64 ] || die "$img is too small ($size bytes)"
	[ "$size" -le $DIAG_BYTES ] || die "$img is larger than the 14 MiB diag slot"
	want=$(check_expected "$img" "$expected")
	if [ "$cmd" = write-selector ]; then
		[ -b "$user" ] || die "$user is not a block device"
		dd if="$img" of="$user" bs=512 seek=$DIAG_SECTOR conv=fsync
		sync
	fi
	blocks=$(( (size + 511) / 512 ))
	got=$(dd if="$user" bs=512 skip=$DIAG_SECTOR count=$blocks 2>/dev/null | \
		head -c "$size" | sha256sum | awk '{print $1}')
	[ "$got" = "$want" ] || die "selector readback $got != $want"
	echo "$cmd OK selector sha256=$got bytes=$size"
	;;

write-env|verify-env)
	boot1= expected= file=
	while [ $# -gt 0 ]; do
		case "$1" in
		--boot1-dev) [ $# -ge 2 ] || usage; boot1=$2; shift 2 ;;
		--expected-sha256) [ $# -ge 2 ] || usage; expected=$2; shift 2 ;;
		-*) usage ;;
		*) [ -z "$file" ] || usage; file=$1; shift ;;
		esac
	done
	[ -n "$boot1" ] && [ -n "$file" ] || usage
	[ -f "$file" ] || die "$file is not a regular file"
	check_size "$file" $ENV_BYTES
	want=$(check_expected "$file" "$expected")
	if [ "$cmd" = write-env ]; then
		[ -b "$boot1" ] || die "$boot1 is not a block device"
		force_ro_off "$boot1"
		dd if="$file" of="$boot1" bs=1024 seek=$ENV_SECTOR count=1 conv=fsync
		sync
		force_ro_on
	fi
	got=$(dd if="$boot1" bs=1024 skip=$ENV_SECTOR count=1 2>/dev/null | \
		sha256sum | awk '{print $1}')
	[ "$got" = "$want" ] || die "environment readback $got != $want"
	echo "$cmd OK env sha256=$got bytes=$ENV_BYTES"
	;;

restore-boot1)
	boot1= expected= file=
	while [ $# -gt 0 ]; do
		case "$1" in
		--boot1-dev) [ $# -ge 2 ] || usage; boot1=$2; shift 2 ;;
		--expected-sha256) [ $# -ge 2 ] || usage; expected=$2; shift 2 ;;
		-*) usage ;;
		*) [ -z "$file" ] || usage; file=$1; shift ;;
		esac
	done
	[ -n "$boot1" ] && [ -n "$file" ] || usage
	[ -f "$file" ] || die "$file is not a regular file"
	check_size "$file" $BOOT_BYTES
	want=$(check_expected "$file" "$expected")
	[ -b "$boot1" ] || die "$boot1 is not a block device"
	force_ro_off "$boot1"
	dd if="$file" of="$boot1" bs=512 count=4096 conv=fsync
	sync
	force_ro_on
	got=$(dd if="$boot1" bs=512 count=4096 2>/dev/null | \
		sha256sum | awk '{print $1}')
	[ "$got" = "$want" ] || die "boot1 readback $got != $want"
	echo "restore-boot1 OK sha256=$got bytes=$BOOT_BYTES"
	;;

restore-diag)
	user= expected= file=
	while [ $# -gt 0 ]; do
		case "$1" in
		--user-dev) [ $# -ge 2 ] || usage; user=$2; shift 2 ;;
		--expected-sha256) [ $# -ge 2 ] || usage; expected=$2; shift 2 ;;
		-*) usage ;;
		*) [ -z "$file" ] || usage; file=$1; shift ;;
		esac
	done
	[ -n "$user" ] && [ -n "$file" ] || usage
	[ -f "$file" ] || die "$file is not a regular file"
	check_size "$file" $DIAG_BYTES
	want=$(check_expected "$file" "$expected")
	[ -b "$user" ] || die "$user is not a block device"
	dd if="$file" of="$user" bs=512 seek=$DIAG_SECTOR count=$DIAG_SECTORS conv=fsync
	sync
	got=$(dd if="$user" bs=512 skip=$DIAG_SECTOR count=$DIAG_SECTORS 2>/dev/null | \
		sha256sum | awk '{print $1}')
	[ "$got" = "$want" ] || die "diag readback $got != $want"
	echo "restore-diag OK sha256=$got bytes=$DIAG_BYTES"
	;;

discard-hib)
	dir=
	while [ $# -gt 0 ]; do
		case "$1" in
		--dir) [ $# -ge 2 ] || usage; dir=$2; shift 2 ;;
		*) usage ;;
		esac
	done
	[ -n "$dir" ] || usage
	[ -d "$dir" ] || die "$dir is not a directory (mount the user store first)"
	rm -f "$dir/hib-state" "$dir/hib-state.tmp" "$dir/hib.swap" \
		"$dir/hib-status.log" "$dir/wifi-recover.log"
	sync
	echo "discard-hib OK in $dir (hib-state, hib-state.tmp, hib.swap, hib-status.log, wifi-recover.log removed)"
	;;

*)
	usage
	;;
esac
