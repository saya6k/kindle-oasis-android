# Boot selector for Kindle Oasis 1 (duet)

Reference implementation of the experimental direct dual-boot selector for the
Kindle Oasis 1 (8th generation, firmware 5.16.2.1.1). It boots a Linux 6.12
kernel from the existing diag raw slot, shows a five-second touch menu, and
continues to Android 17 in the same boot or asks U-Boot to start the stock
KindleOS instead.

This is **not** part of the `Android17-Duet.sh` installer or the v17.0.0
release. It writes the boot area, and it needs device-specific firmware,
backups and a locally prepared rootfs that are deliberately not in this
repository. Read [../../docs/DUALBOOT.en.md](../../docs/DUALBOOT.en.md) (or
[Korean](../../docs/DUALBOOT.md)) before touching a device: an error in the
selector kernel or U-Boot environment can leave a device without Wi-Fi
recovery.

## Files

| File | Purpose |
|---|---|
| `init.selector` | PID 1 in the selector initramfs: early IDME fallback arm, EPDC setup, menu, `boot-last`, KindleOS reboot path, hibernation validation/resume and Android 17 handoff |
| `hib-lib.sh` | shared shell functions for the hibernation marker parser/writer, kernel ID and swap header checks |
| `hibmap.c` | `hibmap`: dm-linear mapping of the FAT swap file for hibernation (no loop device) plus swap-header validation/removal |
| `hib-refresh.c` | `hib-refresh`: requests a full EPDC update after resume so the restored framebuffer replaces the selector menu on the panel |
| `wifi-recover.sh` | `wifi-recover`: disables Android Wi-Fi before power-cycling and rebinding the `2198000.mmc` SDIO host after resume, re-enables/reconnects Android Wi-Fi, verifies scanning (one retry), or falls back to preinit wpa_supplicant, and saves a FAT recovery log |
| `duet-hib.sh` | `duet-hib`: root/SSH test helper that creates the swap file/marker and triggers swsusp; cleans up, refreshes the EPDC and recovers Wi-Fi after resume or on failure |
| `bootmenu.c`, `bootmenu_logic.c`, `bootmenu_logic.h` | static EPDC/framebuffer menu with evdev touch input and timeout |
| `idme-tools.c` | `idme-set-bootmode` and `idme-clear-update` (also built for stock 3.0.35) |
| `selector-reboot.c` | `reboot-now`, a minimal `reboot(2)` helper for initramfs PID 1 |
| `make-env.py` | builds a complete 1024-byte U-Boot environment block from the device's base env |
| `check-config.py`, `check-overlap.py` | hard gates on the kernel config, memory layout and uImage |
| `gen-menu-images.py` | generates the two 1072x1448 8-bit menu images (fonts are supplied locally) |
| `make-waveform.py` | turns the stock panel waveform exports into the device-bound `waveform.duet.gz` envelope |
| `build-tools.sh`, `build-selector.sh` | build tools and the selector rootfs/kernel/uImage in a prepared build tree |
| `device-tools.sh` | on-device backup/write/verify/restore and hibernation-state discard helpers (explicit paths required) |
| `tests/test_bootmenu.c`, `tests/test_hib.sh` | host tests for the menu logic and for hibernation marker/image validation |

## Local inputs that must not be committed

Create these next to the scripts or point the build variables at them:

- `byod/waveform.duet.gz`, `byod/nvram.txt`, `byod/fw_bcmdhd_sr.bin` and
  `byod/BCM4343A1_001.002.009.0152.0517.hcd`, extracted from the owner's
  device or stock rootfs;
- `byod/epdc-vcom`, the panel's PMIC VCOM calibration code (0..511, decimal
  or `0x` hex), required for a direct U-Boot boot: the 6.12 driver leaves the
  PMIC VCOM level as stock KindleOS programmed it, and a cold direct boot
  otherwise runs with VCOM=0 and a faded panel. To extract it on stock
  KindleOS, read the `max77696-vcom` regulator's `microvolts` (it equals the
  code times 9985) and write `microvolts / 9985` to this file;
  `i2cget -f -y 0 0x3c 0x64` and bit 0 of `0x3c 0xb4` contain the same 9-bit
  code;
- a base initramfs rootfs assembled from the public Android 17 launcher tools
  (`scripts/local-a17/a17-launcher-public.sh` shows the public pieces) plus
  locally supplied `wpa_supplicant`, `wpa_cli`, `dropbearmulti`, `/etc/wpa.conf`
  and SSH authorized keys if Wi-Fi SSH recovery is wanted (none are in this
  repository);
- two menu `.raw` images from `gen-menu-images.py` and locally installed
  Roboto and Korean fonts;
- `phase0-backup/boot0.bin` for `make-env.py` and the device's own boot-area
  backups (never upload them);
- a clean Linux 6.12.123 duet kernel tree with a matching `kernel.release`, an
  existing output config directory and the local Android command line file
  (`CMDLINE_FILE`, default `$K612/a14dbg-entry/cmdline.txt`). The command line
  must include `hibernate=nocompress` and `imx2_wdt.timeout=128`; the build
  rejects a file without them.

`init.selector` uses `/kus/android17` for the image directory and falls back
to `/kus/android11` when that directory is absent. Firmware is read from
`/firmware/image/brcm` and bind-mounted into `/vendor/firmware` for Android.

## Build outline

Inside a prepared build tree (paths default to a `$K612` layout and can be
overridden):

```sh
bash build-tools.sh
python3 gen-menu-images.py --roboto /path/to/Roboto-Regular.ttf \
  --korean /path/to/NotoSansKR-Regular.otf --outdir menu-images
python3 make-waveform.py --panel /tmp/panel-waveform \
  --wrf /tmp/wrf --out byod/waveform.duet.gz
bash build-selector.sh
```

`build-selector.sh` copies the tools, hibernation helpers and menu images into
the local rootfs, checks that no old test residue is present, creates the gzip
initramfs, builds the kernel with a forced built-in cmdline, appends the DTB,
wraps it in a legacy uImage at load/entry `0x82000000`, and runs the
config/overlap gates. The config gate requires `HIBERNATION`,
`HIBERNATION_SNAPSHOT_DEV`, `HIBERNATION_COMP_LZO`, `CRYPTO_LZO`, `SWAP` and
`PM_WAKELOCKS`; the build also enforces the two command-line options above. It
prints environment presets from `make-env.py`.

The build is deterministic by default: `SOURCE_DATE_EPOCH=0`,
`KBUILD_BUILD_USER=builder`, `KBUILD_BUILD_HOST=kindle-oasis-build` and
`KBUILD_BUILD_VERSION=1` are exported (override them if needed), rootfs mtimes
are normalized before `cpio --reproducible`, `CONFIG_INITRAMFS_SOURCE` is
relative to the output directory, and mkimage receives the same epoch. Two fresh builds in different
workspace paths with the same private inputs and toolchain produced
bit-identical `rootfs.cpio.gz` and `selector-uImage.bin` in verification.
`build-tools.sh`, `gen-menu-images.py`, `make-waveform.py` and `make-env.py`
also reproduced the same tool/menu/waveform/environment hashes on repeated
runs.

Before writing anything, read the design record's safety gates. In
particular, verify the selector through the one-shot Stage A U-Boot
environment before applying Stage C, and keep verified backups of `boot0`,
`boot1` and the 14 MiB diag slot on and off the device.

`device-tools.sh` runs on the Kindle as root and uses explicit block-device
paths (`/dev/mmcblk0*` on stock KindleOS 3.0.35, `/dev/mmcblk1*` in the
selector/Android initramfs). It backs up the four areas, writes and reads back
the 1024-byte U-Boot environment at `boot1` `0x30000`, writes and reads back
the uImage at user `0xE41000`, and restores the `boot1` or 14 MiB diag slot
from a verified backup. Use fresh backup directories and read the commands in
[../../docs/DUALBOOT.en.md](../../docs/DUALBOOT.en.md) before running them.

## Testing

Host-side tests need no device:

```sh
gcc -O2 -Wall -Wextra -Werror -I. bootmenu_logic.c tests/test_bootmenu.c \
  -o /tmp/test_bootmenu
/tmp/test_bootmenu
```

`build-tools.sh` runs `tests/test_hib.sh` after building the host `hibmap`
helper; it covers valid/corrupt/old markers, kernel-ID mismatches, swap
size/header failures, path traversal/duplicate keys and the KindleOS choice
branch. The boot menu also draws a brightness-style 10-cell segmented
remaining-time bar over the blank strip above the separator: all ten filled
cells are painted pure black into the initial full-screen GC16 update, then
one cell is cleared every 0.5 s with a small fast A2 partial update to pure
white (A2 only drives black/white transitions); the last cell also clears
before the timeout. If an update fails it logs the error and continues with
the static menu image. `check-config.py` and `check-overlap.py` are build-time assertions,
not unit tests. Device tests require the owner's hardware, rootfs and firmware;
keep test-only init variants out of the production rootfs.

## Hibernation resume (swsusp)

The selector supports resuming an Android 17 swsusp image from the user store.
The menu is still shown on wake. Selecting Android 17 or letting the five-second
timeout expire runs the resume path; selecting KindleOS discards the marker and
swap file and boots stock KindleOS.

The swap file is `hib.swap` at the root of the user store FAT (256 MiB by
default; the FAT needs that much free space). It is mapped with `hibmap` as a
dm-linear block device over the raw user partition, never through a loop
device. Its size is checked with `stat -c %s`, never by reading the file (a
full read fills the page cache and can make the resume load fail with
`-ENOMEM`). The marker `hib-state` is written atomically (temp + rename + sync)
with:

```text
version=1
os=android17
kernel_id=<uname -r>|<uname -v>
swap_path=hib.swap
swap_bytes=268435456
generation=<timestamp>
state=armed
```

`init.selector` validates the marker fields, the exact kernel ID (the selector
and direct-boot Android kernel must be the same build), the file size and the
swsusp header (`S1SUSPEND` plus the original `SWAPSPACE2` signature). On a valid
image it clears the IDME fallback temp area, maps the swap file, removes the
marker, unmounts the FAT, initializes the Wi-Fi firmware/network (so the
restored Android driver has live hardware state and SSH remains reachable) and
writes the dm device to `/sys/power/resume`. A successful resume never returns
to selector init; the restored Android task continues after its original
hibernation write, cleans up the mapping, swap file and wake lock, calls
`hib-refresh` for one full EPDC update so the restored framebuffer replaces
the selector menu on the panel, and runs `wifi-recover`: it first lets Android
disable Wi-Fi/release the restored netdev, then power-cycles the `2198000.mmc`
SDIO host, provides the exact firmware names, re-enables Android Wi-Fi, waits
for an address, and verifies that Android scanning returns BSSIDs (retrying the
Android Wi-Fi toggle once if scanning fails), falling back to preinit
wpa_supplicant only if Android does not reconnect. Disabling first avoids
leaving the restored framework/wificond attached to a netdev that disappeared
under it. If the resume call returns, selector init removes the
mapping, discards the marker/swap file and falls through to a normal cold
Android 17 boot. Any malformed marker, kernel mismatch, missing
swap file or bad header is rejected the same way, so no stale image can cause
a boot loop.

The root test helper (run in the selector/Android initramfs root shell, for
example over Wi-Fi SSH) is:

```sh
/bin/duet-hib hibernate shutdown   # default: write image then power off
/bin/duet-hib hibernate reboot     # write image then reboot (automated test)
/bin/duet-hib discard              # remove mapping, marker and swap file
```

It mounts the FAT on a free loop device only to create/read the swap file and
write the marker, then unmounts it before formatting/activating the dm-linear
device and entering hibernation. The helper writes its log to
`/tmp/duet-hib.log` and kernel log lines prefixed `SEL: HIB:`; a copy is also
saved as `hib-status.log` on the user store for diagnosing a resume that
leaves SSH unreachable, and `discard-hib` removes it. The hibernation image
contains the device's memory contents: never copy or commit `hib.swap`,
`hib-state` or related logs off the device. Use `device-tools.sh discard-hib
--dir <mounted user store>` from stock KindleOS if a manual cleanup is needed.

## Important limitations

- If the selector kernel hangs before `/init` runs, neither the early IDME
  arm nor Wi-Fi SSH can recover the device. Always validate kernel/initramfs
  changes with the one-shot Stage A first.
- The stock U-Boot environment stored in `boot1` replaces the built-in
  environment rather than merging with it; preserve every base variable.
- The kernel is unpacked at `0x80008000`; putting the uImage at
  `0x82000000` keeps it clear of the decompressed kernel and DTB, and the
  14 MiB raw read must fit below `0x81600000` before the copy.
- Direct U-Boot boots of the 13.3 MB selector uImage showed a long wall-clock
  delay before kernel entry in testing; the cause is still open. See the
  design record's open items.
- A direct selector boot skips stock KindleOS, so `init.selector` also applies
  the stock WHISKY MAX77696 charger registers (4.2 V CV, 4.1 V JEITA, 133 mA
  CC, 6 h fast timer, 20 min/50 mA top-off, 500 mA input limit, low-power
  mode) and restarts the charge state machine; otherwise the PMIC default
  3.95 V termination stops the battery near 63%.
- The public rootfs has no Wi-Fi credentials or SSH keys. `init.selector` can
  use them only if you add your own to your local rootfs; otherwise the
  selector still boots Android 17/KindleOS but has no preinit Wi-Fi SSH path.
- Hibernation resume is a test/root path, not an Android power-menu feature;
  it requires free space on the user-store FAT for `hib.swap` and cannot resume
  an image made by a different kernel build (for example an Android boot
  started through the stock-kernel handoff launcher). Stock KindleOS
  suspend-to-RAM is unchanged and does not go through the selector.

## Licence

GPL-2.0-only, as part of the boot chain under `boot/` (see
[../../THIRD_PARTY.en.md](../../THIRD_PARTY.en.md)).
