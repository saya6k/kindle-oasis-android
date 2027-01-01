# Oasis 1 direct dual-boot selector (experimental)

Korean: [DUALBOOT.md](DUALBOOT.md)

## Scope and status

This document describes the direct dual-boot selector experiment on the
Kindle Oasis 1 (8th generation, codename `duet`, firmware 5.16.2.1.1). It puts
a Linux 6.12 selector kernel in the existing diag raw slot and uses a
five-second touch menu to choose Android 17 or stock KindleOS. The reference
source is in [boot/selector/](../boot/selector/README.md).

- **Not part of the public release or installer.** `Android17-Duet.sh` and the
  v17.0.0 release still use the stock-kernel handover. The selector was
  verified on a developer device with local Android 17 BYOD images and a local
  preinit rootfs; the public tree carries no installer or payload images for it.
- **It writes boot areas.** It modifies the diag raw slot and the U-Boot
  environment in `boot1`, and touches `boot0` only through U-Boot's IDME
  temporary-update path. Full backups of all three are mandatory.
- **Wi-Fi SSH recovery is not guaranteed.** If the selector kernel hangs or
  panics before `/init` runs, neither the early IDME arm nor Wi-Fi/SSH works.
  That case still needs physical boot-area recovery.

## Slot layout

| Location | Contents | Changed by this work? |
|---|---|---|
| Raw user `0x041000` | stock KindleOS kernel, `Linux-3.0.35-lab126` | no |
| Raw user `0x0E41000` (14 MiB diag slot) | selector kernel plus built-in initramfs, carrying the Android 17 kernel | yes, after backup |
| Raw user `0x3F000..0x403FF` | U-Boot IDME temporary update area (5 KiB) | yes, armed and cleared by the selector |
| `boot0` `0x5E000..0x5F3FF` | IDME block; bootmode at `+0x1000` | only when U-Boot consumes the temp update |
| `boot1` `0x30000..0x303FF` | 1024-byte U-Boot saved environment | yes, staged and backed up |
| Partitions from `0x2000000` | KindleOS rootfs and user store FAT | no |

The selector image is an uncompressed legacy ARM uImage whose payload is
`zImage + imx6sl-duet.dtb`, with load and entry address `0x82000000`. The
stock bootloader reads 14 MiB from raw user space to `0x80800000` whenever the
`bootm` argument is below `0x01000000`; placing the image at `0x82000000`
keeps the decompressed kernel (starting at `0x80008000`) clear of the source
copy.

## Boot flow

The normal-boot U-Boot `bootcmd` is `run bootcmd_FB; bootm 0xE41000; bootm
0x41000`. The first command keeps the stock SBIOS/FBIOS initialization, the
second boots the selector, and the third is the stock-kernel fallback when the
selector uImage cannot be loaded.

1. The selector kernel starts with a forced built-in command line and its
   embedded initramfs. Early in `/init`, before EPDC, Wi-Fi or the menu, it
   writes `bootmode=diags` into the IDME temp area as an emergency arm.
2. If bootmenu succeeds, the choice is saved to `/kus/boot-last` on the user
   store FAT and the temporary update is cleared on the Android path.
3. On the Android 17 path, the existing preinit brings up EPDC, Wi-Fi (when the
   local rootfs has credentials) and SSH, maps `system.img`, `vendor.img` and
   `data.img`, and hands over to Android init in the same kernel boot. It uses
   the public `/kus/android17` layout and falls back to `/kus/android11` when
   that directory is absent.
4. Choosing stock KindleOS keeps the IDME temp arm at `diags` and reboots with
   `reboot(2)`. U-Boot consumes the temp block, runs `bootcmd_diags` (`idme
   bootmode main; bootm 0x41000`) and starts the stock kernel.
5. If the menu or display fails, init keeps the early arm and reboots through
   `bootcmd_diags` back to stock KindleOS.

### Selector menu behaviour

- The two images are 1072x1448, 8-bit luma with 1088-byte stride. The left
  half (`x < 536`) selects Android 17 and the right half (`x >= 536`) selects
  KindleOS.
- The highlight comes from `/kus/boot-last`; missing, unreadable, corrupt or
  unknown content falls back to Android 17. The timer starts only after the
  first image appears and lasts five seconds.
- Touch input is discovered by evdev name (`cyttsp4`) instead of a fixed event
  number. A touch already down when the menu opens is ignored until release,
  so a stale contact cannot choose the wrong OS.
- A new contact selects on the first frame with coordinates, including the
  already highlighted item; moving an existing contact does not select again.
- The choice is written atomically to `/tmp/boot-choice`; a menu error exits
  nonzero and init takes the KindleOS fallback path.

### U-Boot environment stages

The saved block is CRC32 plus 1020 bytes of `key=value` strings. A valid saved
block replaces rather than merges with the built-in environment, so the
builder starts from the complete 752-byte base environment and substitutes
only the two boot commands.

| Stage | `bootcmd` | `bootcmd_diags` | Purpose |
|---|---|---|---|
| sleep check | `run bootcmd_FB; sleep 8; bootm 0x41000` | `run bootcmd_FB; bootm 0xE41000` | prove the saved block is applied |
| A | `run bootcmd_FB; bootm 0x41000` | `run bootcmd_FB; idme bootmode main; bootm 0xE41000` | one-shot selector test; normal boot stays stock |
| B | `run bootcmd_FB; bootm 0x41000` | `run bootcmd_FB; idme bootmode main; bootm 0x41000` | verify diag branch restores bootmode and boots stock |
| C | `run bootcmd_FB; bootm 0xE41000; bootm 0x41000` | `run bootcmd_FB; idme bootmode main; bootm 0x41000` | final selector-first boot |

## Safety gates and verification results

The device verification used pre-write backups, staged gates, Wi-Fi SSH and
hash readback.

| Gate | Check | Result |
|---|---|---|
| 0 | clean stock boot; `boot0`, `boot1`, first 32 MiB of user and 14 MiB diag-slot backups with matching SHA-256 | passed |
| 1 | local tools/menu/waveform, host logic tests and IDME dry-run byte diff | passed |
| 2 | selector kernel build, config gate, size/address/CRC gate, handoff preflight | passed |
| 3 | write selector to diag slot, exact-length readback SHA and `mkimage -l` CRC check | passed |
| 4 | IDME no-op update, sleep environment, Stage A/B/C, menu paths, corrupt `boot-last`, failure fallback | passed |

The final device state was a matching selector readback in the diag slot, the
Stage C environment in `boot1`, the original `boot0` hash, a zeroed IDME temp
area, `boot-last=android17`, and Android 17 booted with SSH reachable. The
initial verification used the developer's local preinit/debug rootfs and local
Android 17 images; the public source adapts the paths to the public layout.

A direct U-Boot boot also left the PMIC EPDC VCOM level at 0 and made the
panel look faded. Selector init now reads the BYOD `/etc/epdc-vcom` and
programs the VCOM level; on the device it matched the value set by stock
KindleOS.
The same procedure was reproduced on the device with an image rebuilt from the
public `boot/selector/` sources and local private inputs. `device-tools.sh`
performed backup, diag-slot write and readback verification, the one-shot
Stage A boot, the return to KindleOS, and the final Stage C boot; selecting
KindleOS through `boot-last=kindleos` was also verified. Each step confirmed
the original `boot0` hash, zero IDME temp area, matching `boot1` environment
hash, Android 17 boot and Wi-Fi SSH connectivity.

## Reproducing the dual boot from the public tree

These steps use the public `boot/selector/device-tools.sh` and the build
outputs (`selector-uImage.bin`, `env-A.bin`, `env-C.bin`, plus the `boot0.bin`
backup). Verify the device nodes for your running kernel: stock KindleOS
3.0.35 uses `/dev/mmcblk0`, `/dev/mmcblk0boot0`, `/dev/mmcblk0boot1`; the
selector/Android 6.12 initramfs uses `/dev/mmcblk1`, `/dev/mmcblk1boot0`,
`/dev/mmcblk1boot1`. Run as root with the charger connected.

1. **Back up in stock KindleOS:**
   ```sh
   sh device-tools.sh backup --user-dev /dev/mmcblk0 \
     --boot0-dev /dev/mmcblk0boot0 --boot1-dev /dev/mmcblk0boot1 \
     --outdir /mnt/us/duet-boot-backup
   ```
   Use a fresh directory, verify `MANIFEST.sha256`, and keep a copy off the
   device. The script refuses to overwrite existing backup files.
2. **Write the selector uImage to the diag slot:**
   ```sh
   sh device-tools.sh write-selector --user-dev /dev/mmcblk0 \
     selector-uImage.bin --expected-sha256 <selector-uImage-sha256>
   ```
   It reads back the exact image length and checks the SHA-256.
3. **Stage A (one-shot validation):**
   ```sh
   sh device-tools.sh write-env --boot1-dev /dev/mmcblk0boot1 \
     env-A.bin --expected-sha256 <env-A-sha256>
   /usr/sbin/idme -d --bootmode diags
   sync
   reboot
   ```
   Confirm that the selector boots once into Android 17. Rebooting from
   Android returns to stock KindleOS because Stage A keeps the normal
   `bootcmd` on stock. Re-run `verify-selector`/`verify-env` after returning.
4. **Stage C (final):**
   ```sh
   sh device-tools.sh write-env --boot1-dev /dev/mmcblk0boot1 \
     env-C.bin --expected-sha256 <env-C-sha256>
   reboot
   ```
   Confirm the selector is the default path and Android 17 boots
   automatically, `boot-last=android17`, the IDME temp area is zero, and the
   original `boot0` hash is unchanged. To validate the KindleOS selection
   path, set `boot-last` to `kindleos` and reboot through `bootcmd_diags`.
5. **Restore:**
   ```sh
   sh device-tools.sh restore-boot1 --boot1-dev /dev/mmcblk0boot1 boot1.bin
   sh device-tools.sh restore-diag --user-dev /dev/mmcblk0 diag-slot.bin
   ```
   Each restore verifies the backup size and SHA-256 before writing and reads
   back the result. `boot0` is not restored automatically; only restore it
   from its original backup with the documented recovery procedure if needed.

## Recovery and remaining risk

| Failure | Behaviour or recovery |
|---|---|
| uImage load or CRC failure | U-Boot runs the next `bootm 0x41000` and boots stock KindleOS |
| menu, display or touch failure after `/init` | early IDME arm stays set; reboot enters `bootcmd_diags` and stock KindleOS |
| Android boot failure | reset returns to the selector; choose KindleOS or let the timer expire |
| KindleOS selection | `bootcmd_diags` resets bootmode to `main`, so the next power-on shows the selector again |
| `boot-last` missing or corrupt | defaults to Android 17 and is rewritten on the next menu completion |
| selector kernel hang before `/init` | no early arm and no SSH; only physical boot-area recovery can help |

Keep backups on the device's user store and in a private copy off the device.
Restoring only `boot1` returns U-Boot to its built-in stock environment;
restoring the 14 MiB diag slot returns the previous `Linux-4.9-gondor` image.

## Public tree boundary

The public repository contains only selector source and documentation. It does
not contain and must not receive:

- panel waveform data, Broadcom Wi-Fi/Bluetooth firmware/NVRAM/HCD, Wi-Fi
  credentials, SSH host keys or authorized keys;
- `boot0`, `boot1`, raw user backups, the previous diag slot, generated
  initramfs/rootfs archives or built uImage files;
- device serial numbers, MAC addresses, private network names or addresses,
  or copies of a user's Android `system.img`, `vendor.img` or `data.img`.

The public `init.selector` is the version without the personal Wi-Fi
auto-connect block. To use Wi-Fi SSH recovery, add `wpa_supplicant`, `wpa_cli`,
`dropbear`, `wpa.conf` and authorized keys to your own local rootfs; the public
v17.0.0 release has no such credentials.

## Implementation pitfalls measured on the device

1. **Stock `idme` needs `-d`.** On this firmware `/usr/sbin/idme --bootmode
   diags` prints usage and returns zero without writing. The working command is
   `/usr/sbin/idme -d --bootmode diags`.
2. **IDME helpers must run on kernel 3.0.35.** Static binaries built against
   glibc 2.35 abort with `FATAL: kernel too old`. `idme-set-bootmode` and
   `idme-clear-update` are built with a musl static toolchain so they work in
   both stock KindleOS and the selector.
3. **The handoff module rejects kernels over 8 MiB.** The selector uImage with
   built-in initramfs exceeds that limit, so preflight used the same selector
   config without built-in initramfs and an external test initrd; the real
   U-Boot `bootm` path was verified separately in Stage A.
4. **The uImage must fit both disk and RAM windows.** The 14 MiB diag slot
   ends at `0x1C41000`, before partition 1 at `0x2000000`; the decompressed
   `Image` plus DTB must end before the `0x82000000` load address. The build
   gates assert both and the uImage header/data CRCs.
5. **Direct boot has an open wall-clock delay.** Direct U-Boot boots of the
   selector showed a much longer host-observed delay from reboot to SSH than
   the selector's internal kernel timestamps (about 150-200 seconds versus about
   26 seconds from kernel start to handoff). Removing optional splash images
   did not change it. The cause is still unknown.

6. **A direct boot misses the EPDC VCOM calibration.** The old handoff path inherits the PMIC VCOM voltage that KindleOS programmed, but booting the selector directly from U-Boot leaves the PMIC VCOM code at 0 and the panel looks faded. Selector init must read the BYOD `/etc/epdc-vcom` (the stock KindleOS `max77696-vcom` regulator microvolts divided by 9985, 0..511) and program EPDVCOM (0x64) and EPDVCOMR (0xb4 bit 0). This value is device-specific and is not part of the public tree.

## Open items

- Measure and reduce the direct-boot wall-clock delay across U-Boot loading,
  CRC, decompression and entry separately.
- Verify one physical finger touch on the final menu and Android power-off and
  power-on by eye; automated tests injected touch through uinput and covered
  timeout and corrupt `boot-last` paths.
- Keep the Stage A one-shot rule for every selector kernel or initramfs
  change; never overwrite the selector slot directly while Stage C is active.
- Decide whether hibernation resume should be detected before showing the
  menu; it is not part of this implementation.
- If this becomes a supported installation path, design BYOD discovery and an
  image-distribution flow separately instead of embedding device data.

## Source and build record

The implementation is in [boot/selector/](../boot/selector/README.md).
`build-tools.sh` builds the host test and static tools; `build-selector.sh`
builds the rootfs, kernel and uImage and runs the config/memory gates;
`make-env.py` builds stage environments from a local `boot0` backup. See
[BUILD.md](BUILD.md) and `scripts/local-a17/a17-launcher-public.sh` for the
public Android 17 launcher build. Reproduce the backups and gates before
changing anything on a device.

`build-selector.sh` is reproducible by default with `SOURCE_DATE_EPOCH=0`,
`KBUILD_BUILD_USER=builder` and `KBUILD_BUILD_HOST=kindle-oasis-build`:
rootfs mtimes are normalized before `cpio --reproducible`,
`CONFIG_INITRAMFS_SOURCE` is relative to the output directory, and mkimage
receives the fixed epoch. Two fresh builds in different workspace paths with
the same inputs and toolchain produced bit-identical `rootfs.cpio.gz` and
`selector-uImage.bin`. Set `SOURCE_DATE_EPOCH` or `KBUILD_BUILD_*` to choose a
different timestamp or build identity.
