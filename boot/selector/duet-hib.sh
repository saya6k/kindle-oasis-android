#!/bin/sh
# SPDX-License-Identifier: GPL-2.0-only
# Root helper (selector/Android initramfs root shell) to prepare a FAT swap
# file, arm the hibernation marker, and enter swsusp.  On resume the kernel
# returns into this script, which then removes the mapping, swap file and
# marker.  On a failed entry it cleans up and returns an error.
#
# usage: duet-hib hibernate [shutdown|reboot] | discard
PATH=/bin:/sbin:/usr/bin:/usr/sbin
U=/dev/mmcblk1p4
BASE=8192
FAT=/tmp/hib-fat
HIB_NAME=duet-hib
LOG=/tmp/duet-hib.log

if [ ! -r /hib-lib.sh ]; then
	echo "duet-hib: /hib-lib.sh missing" >&2
	exit 1
fi
. /hib-lib.sh

FAT_MOUNTED=
LOOP_DEV=
LOOP_ATTACHED=
HIB_DM=
WAKE_LOCK=

say() {
	line="SEL: HIB: $*"
	echo "$line"
	echo "$line" >> "$LOG" 2>/dev/null || true
	echo "$line" > /dev/kmsg 2>/dev/null || true
}

usage() {
	echo "usage: duet-hib hibernate [shutdown|reboot] | discard" >&2
	exit 2
}

find_dm_by_name() {
	for d in /sys/block/dm-*; do
		[ -e "$d/dm/name" ] || continue
		[ "$(cat "$d/dm/name" 2>/dev/null)" = "$1" ] || continue
		echo "/dev/${d##*/}"
		return 0
	done
	return 1
}

cleanup_dm() {
	rc=0
	for d in /sys/block/dm-*; do
		[ -e "$d/dm/name" ] || continue
		[ "$(cat "$d/dm/name" 2>/dev/null)" = "$HIB_NAME" ] || continue
		dev=/dev/${d##*/}
		if grep -q "^$dev " /proc/swaps 2>/dev/null; then
			if ! swapoff "$dev" >> "$LOG" 2>&1; then
				say "swapoff $dev failed"
				rc=1
				continue
			fi
			say "swapoff $dev ok"
		fi
		if "$HIBMAP" remove "$dev" >> "$LOG" 2>&1; then
			say "removed dm mapping $dev"
		else
			say "dm mapping removal failed for $dev"
			rc=1
		fi
	done
	return "$rc"
}

fat_unmount() {
	rc=0
	if [ -n "$FAT_MOUNTED" ]; then
		sync
		if umount "$FAT" >> "$LOG" 2>&1; then
			FAT_MOUNTED=
		else
			say "FAT unmount failed"
			rc=1
		fi
	fi
	if [ -n "$LOOP_ATTACHED" ]; then
		losetup -d "$LOOP_DEV" >> "$LOG" 2>&1 || true
		LOOP_ATTACHED=
	fi
	return "$rc"
}

fat_mount_rw() {
	mkdir -p "$FAT" || return 1
	if grep -q " $FAT " /proc/mounts; then
		umount "$FAT" >> "$LOG" 2>&1 || {
			say "$FAT is still mounted"
			return 1
		}
	fi
	LOOP_DEV=
	cand=$(losetup -f 2>/dev/null) || cand=
	if [ -n "$cand" ]; then
		n=${cand#/dev/loop}
		case "$n" in
		''|*[!0-9]*) cand= ;;
		*)
			[ -b "$cand" ] || mknod "$cand" b 7 "$n" 2>/dev/null || true
			;;
		esac
	fi
	if [ -n "$cand" ] && [ -b "$cand" ] &&
	   losetup -o "$BASE" "$cand" "$U" >> "$LOG" 2>&1; then
		LOOP_DEV=$cand
	else
		for n in 41 42 43 44 45 46 47 48 49 50 51 52 53 54 55 56 57 58 59 60 61 62 63; do
			cand=/dev/loop$n
			[ -b "$cand" ] || mknod "$cand" b 7 "$n" 2>/dev/null || continue
			if losetup -o "$BASE" "$cand" "$U" >> "$LOG" 2>&1; then
				LOOP_DEV=$cand
				break
			fi
		done
	fi
	if [ -z "$LOOP_DEV" ]; then
		say "no free loop device for FAT"
		return 1
	fi
	LOOP_ATTACHED=1
	if ! mount -t vfat -o rw "$LOOP_DEV" "$FAT" >> "$LOG" 2>&1; then
		say "FAT mount failed on $LOOP_DEV"
		losetup -d "$LOOP_DEV" >> "$LOG" 2>&1 || true
		LOOP_ATTACHED=
		return 1
	fi
	FAT_MOUNTED=1
	return 0
}

release_wakelock() {
	if [ -n "$WAKE_LOCK" ]; then
		echo duet-hib > /sys/power/wake_unlock 2>/dev/null || true
		WAKE_LOCK=
	fi
}

discard_files() {
	[ -n "$FAT_MOUNTED" ] || return 1
	rm -f "$FAT/hib-state" "$FAT/hib-state.tmp" "$FAT/hib.swap"
	sync
	say "removed FAT hibernation marker/swap file"
	return 0
}

log_perf() {
	cpu=$(cat /sys/devices/system/cpu/cpu0/cpufreq/scaling_cur_freq 2>/dev/null)
	gov=$(cat /sys/devices/system/cpu/cpu0/cpufreq/scaling_governor 2>/dev/null)
	bus=$(cat /sys/devices/platform/soc/soc:busfreq/enable 2>/dev/null)
	say "perf $1: cpu=${cpu:-?} gov=${gov:-?} load=$(cat /proc/loadavg 2>/dev/null) mem=$(grep MemFree /proc/meminfo 2>/dev/null | tr -s ' ') busfreq=${bus:-?}"
}

save_fat_log() {
	if fat_mount_rw; then
		cp "$LOG" "$FAT/hib-status.log" >> "$LOG" 2>&1 || true
		rm -f "$FAT/wifi-recover.log"
		sync
		fat_unmount || true
	fi
}

cmd_discard() {
	if ! cleanup_dm; then
		say "discard: dm cleanup failed"
		return 1
	fi
	if fat_mount_rw; then
		discard_files
		rm -f "$FAT/hib-status.log"
		fat_unmount
	fi
	release_wakelock
	say "discard done"
	return 0
}

cmd_hibernate() {
	mode=${1:-shutdown}
	case "$mode" in
	shutdown|reboot) ;;
	*) say "unsupported hibernation mode '$mode'"; return 2 ;;
	esac
	# Start from a clean state in case an earlier attempt left a mapping.
	if ! cleanup_dm; then
		say "existing hibernation mapping could not be cleaned"
		return 1
	fi
	[ -r /sys/power/state ] || { say "/sys/power/state missing"; return 1; }
	case "$(cat /sys/power/state 2>/dev/null)" in
	*disk*) ;;
	*) say "kernel does not offer disk hibernation"; return 1 ;;
	esac
	[ -x "$HIBMAP" ] || { say "$HIBMAP missing"; return 1; }
	echo duet-hib > /sys/power/wake_lock 2>/dev/null && WAKE_LOCK=1

	if ! fat_mount_rw; then
		release_wakelock
		return 1
	fi
	swap="$FAT/$HIB_SWAP_NAME"
	need=$HIB_DEFAULT_SWAP_BYTES
	actual=
	[ -f "$swap" ] && actual=$(stat -c %s "$swap" 2>/dev/null | tr -d ' \t')
	if [ "$actual" != "$need" ]; then
		rm -f "$swap"
		say "creating $need-byte swap file $swap (may take a while)"
		rm -f "$LOG.dd"
		if ! dd if=/dev/zero of="$swap" bs=1048576 \
			count=$((need / 1048576)) >> "$LOG" 2>&1; then
			say "swap file creation failed (FAT full?)"
			discard_files
			fat_unmount
			release_wakelock
			return 1
		fi
		sync
		actual=$(stat -c %s "$swap" 2>/dev/null | tr -d ' \t')
	fi
	if [ "$actual" != "$need" ]; then
		say "swap file size $actual != $need"
		discard_files
		fat_unmount
		release_wakelock
		return 1
	fi
	if ! HIB_DM=$("$HIBMAP" map "$swap" "$U" "$BASE" "$HIB_NAME" 2>> "$LOG"); then
		say "swap dm-linear mapping failed"
		discard_files
		fat_unmount
		release_wakelock
		return 1
	fi
	case "$HIB_DM" in
	/dev/dm-*) ;;
	*)
		say "hibmap returned unexpected device '$HIB_DM'"
		discard_files
		fat_unmount
		release_wakelock
		return 1
		;;
	esac
	say "mapped $swap -> $HIB_DM name=$HIB_NAME"

	kid=$(hib_kernel_id)
	gen=$(date +%s 2>/dev/null)
	[ -n "$gen" ] || gen=$(cut -d. -f1 /proc/uptime)
	if ! hib_write_state "$FAT" "$kid" "$HIB_SWAP_NAME" "$need" "$gen"; then
		say "marker write failed: $HIB_ERR"
		"$HIBMAP" remove "$HIB_DM" >> "$LOG" 2>&1 || true
		discard_files
		fat_unmount
		release_wakelock
		return 1
	fi
	say "marker armed kernel_id=$kid generation=$gen"
	cp "$LOG" "$FAT/hib-status.log" 2>> "$LOG" || true
	sync

	if ! fat_unmount; then
		say "FAT is still mounted; aborting before hibernation"
		"$HIBMAP" remove "$HIB_DM" >> "$LOG" 2>&1 || true
		release_wakelock
		return 1
	fi

	if ! mkswap "$HIB_DM" >> "$LOG" 2>&1; then
		say "mkswap $HIB_DM failed"
		"$HIBMAP" remove "$HIB_DM" >> "$LOG" 2>&1 || true
		if fat_mount_rw; then discard_files; fat_unmount; fi
		release_wakelock
		return 1
	fi
	if ! swapon "$HIB_DM" >> "$LOG" 2>&1; then
		say "swapon $HIB_DM failed"
		"$HIBMAP" remove "$HIB_DM" >> "$LOG" 2>&1 || true
		if fat_mount_rw; then discard_files; fat_unmount; fi
		release_wakelock
		return 1
	fi
	if ! grep -q "^$HIB_DM " /proc/swaps 2>/dev/null; then
		say "activated swap not visible in /proc/swaps"
		cleanup_dm
		if fat_mount_rw; then discard_files; fat_unmount; fi
		release_wakelock
		return 1
	fi
	say "swap active on $HIB_DM"
	echo 0 > /sys/power/resume_offset 2>> "$LOG" || true
	# Setting /sys/power/resume while the area only has a swap header runs
	# software_resume(), which fails cleanly, and records our device for the
	# write side of hibernate.
	echo "$HIB_DM" > /sys/power/resume 2>> "$LOG" || true
	echo "$mode" > /sys/power/disk 2>> "$LOG" || true
	sync
	say "entering hibernation (disk, mode=$mode)"

	if echo disk > /sys/power/state 2>> "$LOG"; then
		say "resumed from hibernation"
		log_perf resume-start
		if cleanup_dm; then
			if fat_mount_rw; then
				discard_files
				fat_unmount
			else
				say "post-resume FAT cleanup failed"
			fi
		else
			say "post-resume dm cleanup incomplete; leaving swap file"
		fi
		if [ -x /bin/hib-refresh ]; then
			if /bin/hib-refresh >> "$LOG" 2>&1; then
				say "EPDC full refresh requested after resume"
			else
				say "EPDC refresh helper failed"
			fi
		else
			say "/bin/hib-refresh missing; display not refreshed"
		fi
		if [ -x /bin/wifi-recover ]; then
			/bin/wifi-recover >> "$LOG" 2>&1 ||
				say "wifi-recover returned error"
		else
			say "/bin/wifi-recover missing"
		fi
		log_perf resume-end
		save_fat_log
		release_wakelock
		say "post-resume cleanup complete"
		return 0
	fi
	say "hibernation entry returned without resume/poweroff"
	cleanup_dm || true
	if fat_mount_rw; then discard_files; fat_unmount; fi
	release_wakelock
	return 1
}

case "${1:-}" in
hibernate)
	shift
	[ $# -le 1 ] || usage
	cmd_hibernate "${1:-shutdown}"
	;;
discard) cmd_discard ;;
*) usage ;;
esac
