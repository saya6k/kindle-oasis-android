#!/bin/bash
# Build the Android 11/15+ Oasis (duet) handoff launcher on Linux 6.12.123 LTS.
set -euo pipefail
K=/home/builder/k49
K612=/home/builder/k612
KS=$K612/linux-imx-6.12
O=$K612/out-6.12
W=$K612/a11-entry
A=$K/a10
rm -rf $W /home/builder/duet-boot-module/module-a11-k612
mkdir -p $W
cat $O/arch/arm/boot/zImage $O/arch/arm/boot/dts/nxp/imx/imx6sl-duet.dtb > $W/zImage
python3 $K612/footprint612.py $KS $O $O/arch/arm/boot/dts/nxp/imx/imx6sl-duet.dtb $W/zImage > $W/footprint.json

# initramfs (reuse k49 preinit assets + busybox + epdc tools)
R=$W/rootfs
mkdir -p $R/bin $R/proc $R/sys $R/dev $R/tmp $R/var/run
# The EPDC tools build against this kernel's UAPI (mxcfb.h, pxp_dma.h).
[ -d $K612/khdr/include ] || make -C $KS O=$O ARCH=arm INSTALL_HDR_PATH=$K612/khdr headers_install >/dev/null
cp $K/busybox-1.36.1/busybox $R/bin/busybox
ln -s busybox $R/bin/sh
arm-linux-gnueabi-gcc -static -Os -Wall -Werror -idirafter $K612/khdr/include $K/probe/epdc-test.c -o $R/bin/epdc-test
arm-linux-gnueabi-gcc -static -Os -Wall -Werror -idirafter $K612/khdr/include $K/probe/epdc-splash.c -o $R/bin/epdc-splash
python3 $K612/splash-kver.py $K/probe/boot-splash.raw $R/boot-splash.raw $O/include/config/kernel.release $K612/Roboto-Regular.ttf
arm-linux-gnueabi-gcc -static -Os -Wall -Werror -idirafter $K612/khdr/include $K/probe/epdc-dots.c -o $R/bin/epdc-dots
install -m 0644 $K/probe/boot-dots.raw $R/boot-dots.raw
mkdir -p $R/lib/firmware-duet/brcm $R/usr/lib $R/usr/bin $R/usr/sbin
cp $K/kindle-rootfs/fw/fw.bin $R/lib/firmware-duet/brcm/brcmfmac43430-sdio.bin
cp $K/kindle-rootfs/fw/nvram.txt $R/lib/firmware-duet/brcm/brcmfmac43430-sdio.txt
cp -a $K/kindle-rootfs/lib/. $R/lib/
cp -a $K/kindle-rootfs/usr/lib/. $R/usr/lib/
cp -a $K/kindle-rootfs/usr/bin/. $R/usr/bin/
cp -a $K/kindle-rootfs/usr/sbin/. $R/usr/sbin/
mkdir -p $R/etc $R/root $R/mnt/us/usbnet/etc $R/mnt/us/usbnet/lib
install -m 0600 $K/kindle-rootfs/wpa.conf $R/etc/wpa.conf
install -m 0755 $K/probe/dhcp.sh $R/bin/dhcp.sh
arm-linux-gnueabi-gcc -static -Os -Wall -Werror -idirafter $K612/khdr/include $K/probe/rnd-seed.c -o $R/bin/rnd-seed
install -m 0600 $K/kindle-rootfs/ssh/* $R/mnt/us/usbnet/etc/
mv $R/usr/lib/libz.so.1 $R/mnt/us/usbnet/lib/
printf 'root:x:0:0:root:/root:/bin/sh\n' > $R/etc/passwd
printf 'root:x:0:\n' > $R/etc/group
printf '/bin/sh\n' > $R/etc/shells
printf 'Kindle Oasis, Android preinit (Linux 6.12.123)\n' > $R/etc/issue
: > $R/etc/motd
install -m 0644 $K/kindle-rootfs/nsswitch.conf $R/etc/nsswitch.conf
printf 'export PATH=/bin:/sbin:/usr/bin:/usr/sbin\n' > $R/etc/profile
cp $A/duetloop.c $W/duetloop.c
python3 - "$W/duetloop.c" <<'PYEOF'
import sys
p = sys.argv[1]
s = open(p).read()
needle = 'printf("%s -> %s via %s'
inject = '\t/* Avoid double page-cache between ext4 and backing dm/mmcblk block device */\n\tint dio = (ioctl(loop, 0x4C08, 1) == 0);\n\t(void)dio;\n\t'
assert needle in s
s = s.replace(needle, inject + needle, 1)
open(p, 'w').write(s)
PYEOF
arm-linux-gnueabi-gcc -static -Os -Wall -Werror -idirafter $K612/khdr/include $W/duetloop.c -o $R/bin/duetloop
mkdir -p $R/newroot $R/kus

sed -e 's#A10:#A11:#g' \
    -e 's#D=/kus/android10#D=/kus/android11#' \
    -e 's#\[ -e /tmp/stay \] && continue#[ ! -e /tmp/enable_watchdog ] \&\& continue#' \
    -e 's#echo 4 > /proc/sys/kernel/printk#echo 1 > /proc/sys/kernel/printk#' \
    -e 's#{ tail -n 400 /tmp/dbg.hist; echo "== dmesg"; dmesg | grep -vE '\''avc:|audit'\'' | tail -n 200; } > /tmp/dbg.out#: > /dev/null#' \
    -e 's#dd if=/tmp/dbg.out of=/dev/loop3 bs=64k conv=notrunc 2>/dev/null; sync#[ -e /tmp/dbgdump ] \&\& { dd if=/tmp/dbg.out of=/dev/loop3 bs=64k conv=notrunc 2>/dev/null; sync; }#' \
    -e 's#sleep 5#sleep 15#' \
    -e 's#mount -t tmpfs -o mode=0755,uid=0,gid=0 tmpfs \$R/apex#mount -t tmpfs -o mode=0755,uid=0,gid=0 tmpfs \$R/apex\nmkdir -p \$R/debug_ramdisk \$R/linkerconfig\nmount -t tmpfs -o mode=0755,uid=0,gid=0 tmpfs \$R/debug_ramdisk\nmount -t tmpfs -o mode=0755,uid=0,gid=0 tmpfs \$R/linkerconfig#' \
    $A/init > $R/init
chmod 0755 $R/init
python3 - "$R/init" <<'PYINIT'
import sys
from pathlib import Path
ip = Path(sys.argv[1])
txt = ip.read_text()
old_fw = 'case "$d" in *.txt) src=$NV ;; *) src=$FW/brcmfmac43430-sdio.bin ;; esac'
new_fw = 'case "$d" in *.txt) src=$NV ;; *.bin) src=$FW/brcmfmac43430-sdio.bin ;; *) echo -1 > "$d/loading"; k "WIFI: skipped ${d##*/}"; continue ;; esac'
assert old_fw in txt, "old_fw not found"
txt = txt.replace(old_fw, new_fw, 1)
# 6.12 wakes on the power key, page keys and cover, so Android suspends on its
# own; to keep it awake over SSH, write a name to /sys/power/wake_lock.
old_wl = """# Debugging: once booted, Android suspends whenever it holds no wakelock, which
# drops Wi-Fi (and SSH) and leaves touch unable to wake the panel.
echo duet_preinit > /sys/power/wake_lock 2>/dev/null
"""
assert old_wl in txt, "old_wl not found"
txt = txt.replace(old_wl, "", 1)
ip.write_text(txt)
PYINIT
sh -n $R/init

( cd $R && find . | LC_ALL=C sort | cpio -o -H newc --owner 0:0 --quiet ) | gzip -9n > $W/initramfs.cpio.gz

python3 - <<'PYEOF'
import json
p = json.load(open('/mnt/port/boot/profiles/duet-5.16.2.1.1.json'))
open('/home/builder/k612/a11-entry/cmdline.txt', 'w').write(
    p['cmdline_base'] +
    ' rdinit=/init loglevel=0 audit=0 panic=10 printk.time=1'
    ' androidboot.hardware=duet androidboot.selinux=permissive'
    ' duet_selinux_permissive=1 firmware_class.path=/vendor/firmware\n'
)
PYEOF
printf 'schema=1\nprobe=linux-6.12.123-a11\n' > $W/duet-preinit.conf

python3 - <<'PYEOF'
import json, shutil, subprocess, sys
from pathlib import Path
sys.path.insert(0, '/mnt/port/boot')
import build_module as bm
W = Path('/home/builder/k612/a11-entry')
out = W / 'module'
profile_path = Path('/mnt/port/boot/profiles/duet-5.16.2.1.1.json')
profile = json.loads(profile_path.read_text())
kernel = (W / 'zImage').read_bytes()
public = (W / 'initramfs.cpio.gz').read_bytes()
cmdline = (W / 'cmdline.txt').read_text().rstrip('\n')
fp = json.loads((W / 'footprint.json').read_text())
assert fp['input_sha256']['arch/arm/boot/zImage'] == bm.sha(kernel)
env = fp['page_rounded_envelope']
out.mkdir()
work = Path('/home/builder/duet-boot-module/module-a11-k612')
work.mkdir(parents=True)
for n in bm.SOURCES:
    shutil.copyfile(bm.HERE / 'handoff' / n, work / n)
(work / 'target-lock.h').write_text(bm.target_lock(profile, kernel, public, cmdline, env))
(work / 'Makefile').write_text(
    'obj-m := duet_first_kernel.o\n'
    'duet_first_kernel-y := stage.o sha256.o duet_plan.o backend.o transition.o cache-ops.o\n'
    'ccflags-y += -fno-pic -fno-pie -Werror -DPWS_PROFILE=3 -DDUET_CONTROLLED_HANDOFF -DDUET_TRANSITION_BUILD_FOR_REVIEW\n'
    'asflags-y += -DDUET_CONTROLLED_HANDOFF -DDUET_TRANSITION_BUILD_FOR_REVIEW\n'
)
with (out / 'build.log').open('w') as log:
    subprocess.run(
        ['make', '-C', profile['module_kernel_source'], 'O=' + profile['module_kernel_output'],
         'ARCH=arm', 'CROSS_COMPILE=' + bm.TOOLS + 'arm-linux-androidkernel-',
         'M=' + str(work), 'modules'],
        stdout=log, stderr=subprocess.STDOUT, check=True,
    )
shutil.copyfile(work / 'duet_first_kernel.ko', out / 'duet_first_kernel.ko')
shutil.copyfile(work / 'target-lock.h', out / 'target-lock.h')
receipt = {
    'schema': 1, 'profile': profile.get('description'),
    'profile_sha256': bm.sha(profile_path.read_bytes()),
    'module_profile': 3,
    'kernel': {'bytes': len(kernel), 'sha256': bm.sha(kernel)},
    'public_initramfs': {'bytes': len(public), 'sha256': bm.sha(public)},
    'cmdline': cmdline, 'footprint': env,
    'modules_sha256': {'duet_first_kernel': bm.sha((out / 'duet_first_kernel.ko').read_bytes())},
    'contains_device_data': False, 'probe': 'android11-6.12.123',
}
(out / 'build-result.json').write_text(json.dumps(receipt, indent=2) + '\n')
print(json.dumps({'kernel_bytes': len(kernel), 'footprint': {k: hex(v) for k, v in env.items()}}))
PYEOF

python3 /mnt/port/boot/handoff/audit_cache_boundary.py --module $W/module/duet_first_kernel.ko --profile stock --output $W/module/cache-audit >/dev/null
python3 -c "import json;r=json.load(open('$W/module/cache-audit/result.json'));print('cache audit passed', r['passed'])"
python3 /mnt/port/boot/build_launcher.py --module $W/module --kernel $W/zImage --public-initramfs $W/initramfs.cpio.gz \
  --cmdline $W/cmdline.txt --preinit-conf $W/duet-preinit.conf --name Android11-Duet-k612.sh --title 'Android 11 Oasis 612' --output $W/launcher
ls -lh $W/launcher/*.sh
sha256sum $W/launcher/*.sh
