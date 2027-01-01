#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-only
# Build the experimental duet boot selector rootfs + kernel + legacy uImage.
#
# Inputs not shipped in this repository (place them locally, never commit):
#   byod/{waveform.duet.gz,nvram.txt,fw_bcmdhd_sr.bin,BCM4343A1_*.hcd}
#   menu-images/menu-{android17,kindleos}.raw  (gen-menu-images.py)
#   base rootfs at $BASE (public Android 17 preinit tools, optionally with
#     locally added Wi-Fi/SSH tools and credentials)
#   phase0-backup/boot0.bin                   (own device backup)
#   cmdline.txt                               (own local Android cmdline)
# Override K612, SEL, BASE, OLD_O, K or CMDLINE_FILE with environment variables.
set -euo pipefail
K612=${K612:-/home/builder/k612}
SEL=${SEL:-$(cd "$(dirname "$0")" && pwd)}
BASE=${BASE:-$K612/a14dbg-entry/rootfs}
OUT=${OUT:-$K612/selector-entry}
O=${O:-$K612/out-selector}
OLD_O=${OLD_O:-$K612/out-6.12}
K=${K:-$K612/linux-imx-6.12}
CROSS=${CROSS:-arm-linux-gnueabi-}
MUSL_GCC=${MUSL_GCC:-/home/builder/toolchains/musl-arm/bin/musl-gcc}
CMDLINE_FILE=${CMDLINE_FILE:-$K612/a14dbg-entry/cmdline.txt}
MODE=${1:-prod}
if [ "$MODE" != prod ]; then
	echo "only prod mode is provided in this public tree" >&2
	exit 2
fi

# Reproducible build defaults. Override SOURCE_DATE_EPOCH, or the KBUILD_BUILD_*
# variables, if you need a different fixed identity/timestamp.
export SOURCE_DATE_EPOCH=${SOURCE_DATE_EPOCH:-0}
export KBUILD_BUILD_TIMESTAMP=${KBUILD_BUILD_TIMESTAMP:-$(LC_ALL=C date -u -d "@$SOURCE_DATE_EPOCH")}
export KBUILD_BUILD_USER=${KBUILD_BUILD_USER:-builder}
export KBUILD_BUILD_HOST=${KBUILD_BUILD_HOST:-kindle-oasis-build}
# Without this the kernel build auto-increments .version in a reused output
# directory and changes UTS_VERSION between otherwise identical builds.
export KBUILD_BUILD_VERSION=${KBUILD_BUILD_VERSION:-1}

cd "$SEL"
echo "== toolchain"
"${CROSS}gcc" --version | head -1
"$MUSL_GCC" --version | head -1
mkimage -V 2>&1 | head -1
echo "== kernel tree"
test -z "$(git -C "$K" status --porcelain)" || { echo "kernel tree dirty"; git -C "$K" status --short; exit 1; }
HEAD=$(git -C "$K" rev-parse HEAD)
REL=$(cat "$OLD_O/include/config/kernel.release")
echo "HEAD=$HEAD release=$REL"
[ "${REL#6.12.123-duet-g}" = "${HEAD:0:12}" ] || { echo "release/commit mismatch"; exit 1; }

echo "== rootfs"
rm -rf "$OUT"
mkdir -p "$OUT"
R=$OUT/rootfs
cp -a "$BASE" "$R"
install -m 0755 "$SEL/build/bootmenu" "$R/bin/bootmenu"
install -m 0755 "$SEL/build/idme-set-bootmode" "$R/bin/idme-set-bootmode"
install -m 0755 "$SEL/build/idme-clear-update" "$R/bin/idme-clear-update"
install -m 0755 "$SEL/build/selector-reboot" "$R/bin/reboot-now"
install -m 0755 "$SEL/build/hibmap" "$R/bin/hibmap"
install -m 0755 "$SEL/build/hib-refresh" "$R/bin/hib-refresh"
install -m 0755 "$SEL/wifi-recover.sh" "$R/bin/wifi-recover"
install -m 0755 "$SEL/duet-hib.sh" "$R/bin/duet-hib"
install -m 0644 "$SEL/hib-lib.sh" "$R/hib-lib.sh"
install -m 0644 "$SEL/menu-images/menu-android17.raw" "$R/menu-android17.raw"
install -m 0644 "$SEL/menu-images/menu-kindleos.raw" "$R/menu-kindleos.raw"
mkdir -p "$R/firmware/image/epdc/duet" "$R/firmware/image/brcm"
install -m 0600 "$SEL/byod/waveform.duet.gz" "$R/firmware/image/epdc/duet/waveform.duet.gz"
install -m 0600 "$SEL/byod/nvram.txt" "$R/firmware/image/brcm/brcmfmac43430-sdio.txt"
install -m 0600 "$SEL/byod/fw_bcmdhd_sr.bin" "$R/firmware/image/brcm/brcmfmac43430-sdio.bin"
install -m 0600 "$SEL/byod/BCM4343A1_001.002.009.0152.0517.hcd" \
	"$R/firmware/image/brcm/BCM4343A1_001.002.009.0152.0517.hcd"
if [ -f "$SEL/byod/epdc-vcom" ]; then
	install -m 0600 "$SEL/byod/epdc-vcom" "$R/etc/epdc-vcom"
else
	echo "WARNING: byod/epdc-vcom missing; direct boot will leave PMIC VCOM unset" >&2
	rm -f "$R/etc/epdc-vcom"
fi
install -m 0755 "$SEL/init.selector" "$R/init"

# The rootfs must not carry old debug/test residue or the running device's /init.
grep -q 'idme-set-bootmode diags' "$R/init"
! grep -qE 'duet_hibtest|userspace-abort|research|duet_preinit|enable_watchdog|debug\.log' "$R/init"
[ ! -e "$R/dbgdump" ] && [ ! -e "$R/stay" ]
sh -n "$R/init"
sh -n "$R/bin/duet-hib"
sh -n "$R/bin/wifi-recover"
sh -n "$R/hib-lib.sh"
find "$R" \( -type b -o -type c -o -type p -o -type s \) | grep . && { echo "unexpected special node in rootfs"; exit 1; } || true

find "$R" -exec touch -h -d "@$SOURCE_DATE_EPOCH" {} +
( cd "$R" && find . | LC_ALL=C sort | cpio -o -H newc --owner 0:0 --quiet --reproducible ) \
	| gzip -9n > "$OUT/rootfs.cpio.gz"
( cd "$OUT" && zcat rootfs.cpio.gz | cpio -it > rootfs.list 2>/dev/null )
( cd "$OUT" && zcat rootfs.cpio.gz | cpio -itv > rootfs.listv 2>/dev/null )
grep -qE '^-rwxr-xr-x .* init$' "$OUT/rootfs.listv" || { echo "/init mode not 0755"; exit 1; }
for f in menu-android17.raw menu-kindleos.raw bin/bootmenu bin/idme-set-bootmode \
	bin/idme-clear-update bin/reboot-now bin/hibmap bin/hib-refresh bin/wifi-recover bin/duet-hib hib-lib.sh \
	firmware/image/epdc/duet/waveform.duet.gz \
	firmware/image/brcm/brcmfmac43430-sdio.bin; do
	grep -qxF "$f" "$OUT/rootfs.list" || { echo "missing from cpio: $f"; exit 1; }
done
echo "rootfs files: $(wc -l < "$OUT/rootfs.list"), cpio.gz $(stat -c %s "$OUT/rootfs.cpio.gz") bytes"

echo "== kernel config"
mkdir -p "$O"
cp "$OLD_O/.config" "$O/.config"
CMDLINE=$(tr -d '\n' < "$CMDLINE_FILE")
echo "CMDLINE=$CMDLINE"
case " $CMDLINE " in
*" hibernate=nocompress "*) ;;
*) echo "CMDLINE_FILE must include hibernate=nocompress for the selector hibernation test path" >&2; exit 1 ;;
esac
case " $CMDLINE " in
*" imx2_wdt.timeout=128 "*) ;;
*) echo "CMDLINE_FILE must include imx2_wdt.timeout=128 so resume cannot trip the watchdog" >&2; exit 1 ;;
esac
cd "$K"
scripts/config --file "$O/.config" --set-str CMDLINE "$CMDLINE"
scripts/config --file "$O/.config" --disable CMDLINE_FROM_BOOTLOADER
scripts/config --file "$O/.config" --disable CMDLINE_EXTEND
scripts/config --file "$O/.config" --enable CMDLINE_FORCE
# Kbuild runs its recipes from the output directory, so use a path relative
# to $O. This keeps the embedded CONFIG_INITRAMFS_SOURCE independent of the
# absolute workspace path while still pointing at the generated archive.
INITRAMFS_CFG=$(python3 -c 'import os,sys; print(os.path.relpath(sys.argv[1], sys.argv[2]))' "$OUT/rootfs.cpio.gz" "$O")
scripts/config --file "$O/.config" --set-str INITRAMFS_SOURCE "$INITRAMFS_CFG"
make O="$O" ARCH=arm CROSS_COMPILE=$CROSS olddefconfig > "$OUT/olddefconfig.log"
python3 "$SEL/check-config.py" --old "$OLD_O/.config" --new "$O/.config" \
	--cmdline "$CMDLINE" --initramfs "$INITRAMFS_CFG" | tee "$OUT/config-check.txt"
cp "$O/.config" "$OUT/config.selector"

echo "== kernel build"
make O="$O" ARCH=arm CROSS_COMPILE=$CROSS -j8 zImage dtbs 2>&1 | tee "$OUT/kernel-build.log"
KREL=$(cat "$O/include/config/kernel.release")
echo "kernel.release=$KREL"
[ "$KREL" = "$REL" ] || { echo "kernel release changed: $KREL"; exit 1; }

ZIMAGE=$O/arch/arm/boot/zImage
DTB=$O/arch/arm/boot/dts/nxp/imx/imx6sl-duet.dtb
IMAGE=$O/arch/arm/boot/Image
cat "$ZIMAGE" "$DTB" > "$OUT/zImage.dtb"
SOURCE_DATE_EPOCH="$SOURCE_DATE_EPOCH" mkimage -A arm -O linux -T kernel -C none \
	-a 0x82000000 -e 0x82000000 -n "duet-boot-selector-6.12.123" \
	-d "$OUT/zImage.dtb" "$OUT/selector-uImage.bin"
python3 "$SEL/check-overlap.py" --uimage "$OUT/selector-uImage.bin" \
	--image "$IMAGE" --dtb "$DTB" --zimage "$ZIMAGE" --mkimage mkimage \
	| tee "$OUT/overlap-check.txt"
echo "== packet"
rm -rf "$OUT/packet" && mkdir -p "$OUT/packet"
cp "$OUT/selector-uImage.bin" "$OUT/rootfs.cpio.gz" "$OUT/overlap-check.txt" \
	"$OUT/config-check.txt" "$OUT/rootfs.list" "$OUT/config.selector" "$OUT/packet/"
cp "$OUT/selector-uImage.bin" "$SEL/selector-uImage.bin"
cp "$OUT/rootfs.cpio.gz" "$SEL/rootfs.cpio.gz"
cp "$OUT/overlap-check.txt" "$SEL/overlap-check.txt"
cp "$OUT/config-check.txt" "$SEL/config-check.txt"
( cd "$SEL" && sha256sum selector-uImage.bin rootfs.cpio.gz > SHA256SUMS.selectors && cat SHA256SUMS.selectors )

echo "== env presets"
for p in sleep A B C; do
	python3 "$SEL/make-env.py" --boot0 "$SEL/phase0-backup/boot0.bin" --preset "$p" \
		--out "$SEL/env-$p.bin" >/dev/null
done
( cd "$SEL" && sha256sum env-sleep.bin env-A.bin env-B.bin env-C.bin > SHA256SUMS.env && cat SHA256SUMS.env )

echo "== manifest"
{
	echo "date=$(LC_ALL=C date -u -d "@$SOURCE_DATE_EPOCH" '+%Y-%m-%dT%H:%M:%SZ')"
	echo "mode=prod"
	echo "kernel_head=$HEAD"
	echo "kernel_status_clean=yes"
	echo "kernel_release=$KREL"
	echo "toolchain=$(${CROSS}gcc --version | head -1)"
	echo "musl_toolchain=$("$MUSL_GCC" --version | head -1) (idme tools)"
	echo "mkimage=$(mkimage -V 2>&1 | head -1)"
	echo "cmdline=$CMDLINE"
	echo "base_rootfs=$BASE"
	echo "sha256:"
	( cd "$SEL" && sha256sum init.selector hib-lib.sh duet-hib.sh wifi-recover.sh hibmap.c hib-refresh.c bootmenu.c bootmenu_logic.c \
		idme-tools.c selector-reboot.c \
		build/bootmenu build/idme-set-bootmode build/idme-clear-update build/selector-reboot build/hibmap build/hib-refresh \
		menu-images/menu-android17.raw menu-images/menu-kindleos.raw \
		byod/waveform.duet.gz selector-uImage.bin rootfs.cpio.gz env-sleep.bin env-A.bin env-B.bin env-C.bin | sed 's/^/  /' )
	echo "sizes:"
	echo "  zImage=$(stat -c %s "$ZIMAGE") dtb=$(stat -c %s "$DTB") Image=$(stat -c %s "$IMAGE") uImage=$(stat -c %s "$OUT/selector-uImage.bin") rootfs.cpio.gz=$(stat -c %s "$OUT/rootfs.cpio.gz")"
	echo "overlap-check:"
	sed 's/^/  /' "$OUT/overlap-check.txt"
} > "$SEL/build-manifest.txt"
cp "$SEL/build-manifest.txt" "$OUT/packet/"
echo "DONE: $OUT/selector-uImage.bin"
