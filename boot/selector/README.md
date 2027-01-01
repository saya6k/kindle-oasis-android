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
| `init.selector` | PID 1 in the selector initramfs: early IDME fallback arm, EPDC setup, menu, `boot-last`, KindleOS reboot path, Android 17 handoff |
| `bootmenu.c`, `bootmenu_logic.c`, `bootmenu_logic.h` | static EPDC/framebuffer menu with evdev touch input and timeout |
| `idme-tools.c` | `idme-set-bootmode` and `idme-clear-update` (also built for stock 3.0.35) |
| `selector-reboot.c` | `reboot-now`, a minimal `reboot(2)` helper for initramfs PID 1 |
| `make-env.py` | builds a complete 1024-byte U-Boot environment block from the device's base env |
| `check-config.py`, `check-overlap.py` | hard gates on the kernel config, memory layout and uImage |
| `gen-menu-images.py` | generates the two 1072x1448 8-bit menu images (fonts are supplied locally) |
| `make-waveform.py` | turns the stock panel waveform exports into the device-bound `waveform.duet.gz` envelope |
| `build-tools.sh`, `build-selector.sh` | build tools and the selector rootfs/kernel/uImage in a prepared build tree |
| `device-tools.sh` | on-device backup/write/verify/restore helpers (explicit device paths required) |
| `tests/test_bootmenu.c` | host tests for choice parsing, touch hit testing, stale-touch handling and atomic choice writes |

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
  (`CMDLINE_FILE`, default `$K612/a14dbg-entry/cmdline.txt`).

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

`build-selector.sh` copies the tools and menu images into the local rootfs,
checks that no test residue is present, creates the gzip initramfs, builds the
kernel with a forced built-in cmdline, appends the DTB, wraps it in a legacy
uImage at load/entry `0x82000000`, and runs the config/overlap gates. It also
prints environment presets from `make-env.py`.

The build is deterministic by default: `SOURCE_DATE_EPOCH=0`,
`KBUILD_BUILD_USER=builder` and `KBUILD_BUILD_HOST=kindle-oasis-build` are
exported (override them if needed), rootfs mtimes are normalized before
`cpio --reproducible`, `CONFIG_INITRAMFS_SOURCE` is relative to the output
directory, and mkimage receives the same epoch. Two fresh builds in different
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

`check-config.py` and `check-overlap.py` are build-time assertions, not unit
tests. Device tests require the owner's hardware, rootfs and firmware; keep
test-only init variants out of the production rootfs.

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
- The public rootfs has no Wi-Fi credentials or SSH keys. `init.selector` can
  use them only if you add your own to your local rootfs; otherwise the
  selector still boots Android 17/KindleOS but has no preinit Wi-Fi SSH path.

## Licence

GPL-2.0-only, as part of the boot chain under `boot/` (see
[../../THIRD_PARTY.en.md](../../THIRD_PARTY.en.md)).
