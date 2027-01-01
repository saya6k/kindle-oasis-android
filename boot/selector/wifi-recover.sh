#!/bin/sh
# SPDX-License-Identifier: GPL-2.0-only
# Reinitialize the BCM4343W / brcmfmac hardware after swsusp resume.
#
# On the resume boot the selector ran the Wi-Fi firmware/association before
# restoring memory, but the restored kernel memory has the pre-hibernation
# brcmfmac state while the chip went through a reboot.  SSH/Android Wi-Fi can
# stay dead even though Android itself resumed.  Power-cycle the SDIO host
# controller (2198000.mmc / sdhci-esdhc-imx), provide the exact firmware names
# Android's ueventd looks for, reset Android's Wi-Fi stack and wait for wlan0
# to come back.  If Android does not reconnect, fall back to the preinit
# wpa_supplicant so root SSH recovery still works.
PATH=/bin:/sbin:/usr/bin:/usr/sbin
FW=/firmware/image/brcm
HOSTDEV=2198000.mmc
HOSTDRV=/sys/bus/platform/drivers/sdhci-esdhc-imx
LOG=/tmp/duet-hib.log
FW_BIN="$FW/brcmfmac43430-sdio.amazon,duet.bin"
FW_TXT="$FW/brcmfmac43430-sdio.amazon,duet.txt"

log() {
	line="SEL: HIB: wifi: $*"
	echo "$line"
	echo "$line" >> "$LOG" 2>/dev/null || true
	echo "$line" > /dev/kmsg 2>/dev/null || true
	fat_log_line "$line"
}

fat_log_line() {
	[ -f /tmp/wifi-fat-mounted ] || return 0
	echo "$1" >> /tmp/wifi-fat/wifi-recover.log 2>/dev/null || true
}

old_ip=$(ip -4 addr show wlan0 2>/dev/null | awk '/inet /{print $2; exit}')
old_gw=$(ip route 2>/dev/null | awk '/^default/{print $3; exit}')
log "start old_ip=${old_ip:-none} old_gw=${old_gw:-none}"

cleanup() {
	if [ -f /tmp/wifi-fat-mounted ]; then
		sync
		umount /tmp/wifi-fat 2>/dev/null
		rm -f /tmp/wifi-fat-mounted
	fi
	losetup -d /dev/loop62 2>/dev/null
	rm -f /dev/loop62
}
trap cleanup EXIT

# Keep a copy of the recovery log on the user store while it runs, so it is
# still available if SSH does not come back.
mkdir -p /tmp/wifi-fat
rm -f /tmp/wifi-fat-mounted
mknod /dev/loop62 b 7 62 2>/dev/null
if losetup -o 8192 /dev/loop62 /dev/mmcblk1p4 2>/dev/null &&
   mount -t vfat -o rw /dev/loop62 /tmp/wifi-fat 2>/dev/null; then
	rm -f /tmp/wifi-fat/wifi-recover.log
	: > /tmp/wifi-fat-mounted
fi

MAC=$(dd if=/dev/mmcblk1boot0 bs=16 skip=$((0x5e03)) count=1 2>/dev/null |
	head -c 12 | tr A-F a-f | sed 's/../&:/g;s/:$//')
if ! echo "$MAC" | grep -qE '^([0-9a-f]{2}:){5}[0-9a-f]{2}$'; then
	MAC=
fi
cp "$FW/brcmfmac43430-sdio.txt" "$FW_TXT" 2>/dev/null || true
[ -z "$MAC" ] || sed -i "s/^\(il0\)\{0,1\}macaddr=.*/\1macaddr=$MAC/" \
	"$FW_TXT" 2>/dev/null || true
ln -sf brcmfmac43430-sdio.bin "$FW_BIN" 2>/dev/null ||
	cp "$FW/brcmfmac43430-sdio.bin" "$FW_BIN" 2>/dev/null || true
log "firmware names prepared (mac=${MAC:-none})"

if [ -e "$HOSTDRV/unbind" ] && [ -d "/sys/bus/platform/devices/$HOSTDEV" ]; then
	log "power-cycling $HOSTDEV"
	echo "$HOSTDEV" > "$HOSTDRV/unbind" 2>> "$LOG" ||
		log "unbind failed"
	n=0
	while [ $n -lt 30 ] && [ -e /sys/class/net/wlan0 ]; do
		usleep 100000
		n=$((n + 1))
	done
	( echo "$HOSTDEV" > "$HOSTDRV/bind" 2>> "$LOG"
	  echo "bind rc=$?" >> "$LOG" ) &
	bind_pid=$!
	t=0
	while [ $t -lt 300 ] && [ ! -e /sys/class/net/wlan0 ]; do
		for f in /sys/class/firmware/brcm!*; do
			[ -e "$f/loading" ] || continue
			case "$f" in
			*.txt) src=$FW_TXT ;;
			*.bin) src=$FW_BIN ;;
			*)
				echo -1 > "$f/loading" 2>/dev/null
				log "skipped ${f##*/}"
				continue
				;;
			esac
			echo 1 > "$f/loading" 2>/dev/null
			cat "$src" > "$f/data" 2>/dev/null
			echo 0 > "$f/loading" 2>/dev/null
			log "firmware ${f##*/}"
		done
		usleep 100000
		t=$((t + 1))
	done
	wait $bind_pid 2>/dev/null || true
	if [ -e /sys/class/net/wlan0 ]; then
		log "rebind ok after ${t}00ms"
	else
		log "rebind failed; wlan0 missing"
		dmesg 2>/dev/null | tail -30 >> "$LOG"
		exit 1
	fi
else
	log "no $HOSTDEV platform device to power-cycle"
	exit 1
fi

[ -z "$MAC" ] || ip link set wlan0 address "$MAC" >> "$LOG" 2>&1 || true
ip link set wlan0 up >> "$LOG" 2>&1 || true

# First let Android reconnect on the new netdev.
if [ -x /proc/1/root/system/bin/cmd ]; then
	A="chroot /proc/1/root /system/bin"
	log "toggling Android Wi-Fi"
	$A/cmd wifi set-wifi-enabled disabled >> "$LOG" 2>&1 || true
	sleep 2
	$A/cmd wifi set-wifi-enabled enabled >> "$LOG" 2>&1 || true
fi

n=0
while [ $n -lt 20 ]; do
	if ip -4 addr show wlan0 2>/dev/null | grep -q 'inet '; then
		log "android wifi up: $(ip -4 addr show wlan0 2>/dev/null |
			awk '/inet /{print $2; exit}')"
		break
	fi
	sleep 1
	n=$((n + 1))
done

if ! ip -4 addr show wlan0 2>/dev/null | grep -q 'inet '; then
	if [ ! -s /etc/wpa.conf ] || [ ! -x /usr/bin/wpa_supplicant ]; then
		log "no android address and no /etc/wpa.conf; cannot recover SSH"
		exit 1
	fi
	log "falling back to preinit wpa_supplicant"
	for p in $(pidof wpa_supplicant); do
		kill -9 "$p" 2>/dev/null || true
	done
	/usr/bin/wpa_supplicant -B -P /tmp/wpa.pid -i wlan0 -D nl80211 \
		-c /etc/wpa.conf > /tmp/wpa.log 2>&1
	n=0
	st=
	while [ $n -lt 20 ]; do
		st=$(/usr/bin/wpa_cli -i wlan0 status 2>/dev/null | grep wpa_state=)
		[ "$st" = wpa_state=COMPLETED ] && break
		sleep 1
		n=$((n + 1))
	done
	log "preinit wpa: $st after ${n}s"
	if [ "$st" != wpa_state=COMPLETED ]; then
		exit 1
	fi
	if [ -n "$old_ip" ]; then
		ip addr add "$old_ip" dev wlan0 >> "$LOG" 2>&1 || true
	elif ! ip -4 addr show wlan0 | grep -q 'inet '; then
		udhcpc -i wlan0 -n -q -t 8 -s /bin/dhcp.sh > /tmp/dhcp.log 2>&1 || true
	fi
	if [ -n "$old_gw" ]; then
		ip route | grep -q '^default' ||
			ip route add default via "$old_gw" dev wlan0 >> "$LOG" 2>&1 || true
	fi
fi

if ! netstat -ltn 2>/dev/null | grep -q ':22 '; then
	/usr/bin/dropbearmulti dropbear -F -E -s -R -p 22 \
		-P /tmp/dropbear.pid > /tmp/dropbear.log 2>&1 &
	sleep 2
	log "started dropbear listen=$(netstat -ltn 2>/dev/null | grep -c ':22 ')"
else
	log "dropbear listener already present"
fi
log "done ip=$(ip -4 addr show wlan0 2>/dev/null | awk '/inet /{print $2; exit}')"
exit 0
