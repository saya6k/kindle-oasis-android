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
   store FAT. For Android 17 (or a timeout on an Android 17 highlight) init
   also validates the optional hibernation marker/image, resumes it when valid,
   or clears the marker and clears the temporary update before the cold Android
   path. Selecting KindleOS discards any hibernation marker/swap file.
3. On the cold Android 17 path, the existing preinit brings up EPDC, Wi-Fi
   (when the local rootfs has credentials) and SSH, maps `system.img`,
   `vendor.img` and `data.img`, and hands over to Android init in the same
   kernel boot. It uses the public `/kus/android17` layout and falls back to
   `/kus/android11` when that directory is absent.
4. Choosing stock KindleOS keeps (or re-arms) the IDME temp arm at `diags` and
   reboots with `reboot(2)`. U-Boot consumes the temp block, runs
   `bootcmd_diags` (`idme bootmode main; bootm 0x41000`) and starts the stock
   kernel.
5. If the menu or display fails, init keeps the early arm and reboots through
   `bootcmd_diags` back to stock KindleOS; it also discards any hibernation
   state on the user store.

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
- A brightness-style 10-cell segmented bar below the "5초 후 자동 부팅" line
  shows the remaining five seconds: ten filled pure-black cells are part of the
  initial full-screen GC16 update, then one cell is cleared every 0.5 s via a
  small fast A2 partial update to pure white (the panel's A2 waveform is a
  black/white mode; the last cell also clears before the timeout). An update
  error is logged and the menu continues with the static image.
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

### Hibernation resume (swsusp)

The selector menu is still shown when returning from hibernation. Android 17
(selection or five-second timeout) checks `/kus/hib-state` on the user store
FAT; KindleOS selection removes the marker and `hib.swap` and boots stock.

- `hib-state` is a small `key=value` marker (`version=1`, `os=android17`,
  `kernel_id=<uname -r>|<uname -v>`, `swap_path=hib.swap`,
  `swap_bytes=268435456`, `generation`, `state=armed`) written atomically.
- `hib.swap` is a 256 MiB FAT file. The build config and cmdline require
  `CONFIG_HIBERNATION`, `CONFIG_SWAP`, `CONFIG_HIBERNATION_COMP_LZO`,
  `CONFIG_CRYPTO_LZO`, `CONFIG_PM_WAKELOCKS`, `hibernate=nocompress` and
  `imx2_wdt.timeout=128`.
- On a valid marker the selector checks the exact kernel ID, swap file size and
  swsusp header (`S1SUSPEND` magic and original `SWAPSPACE2` signature), clears
  the IDME temp area, maps the swap file with `hibmap` as a dm-linear device
  over `/dev/mmcblk1p4` (never a loop device), removes the marker, unmounts the
  FAT, brings up the Wi-Fi firmware/network before restoring memory, and writes
  the dm device to `/sys/power/resume`. The Wi-Fi step keeps the restored
  Android driver's hardware state live so SSH remains reachable after resume.
- A successful resume returns into the restored Android task, which removes
  the dm mapping, swap file and wake lock, runs `hib-refresh` for a full EPDC
  update so the restored framebuffer replaces the selector menu on the panel,
  and runs `wifi-recover`. It disables Android Wi-Fi and waits for the release
  first, then power-cycles the `2198000.mmc` SDIO host (sdhci-esdhc-imx),
  provides the exact firmware names, re-enables Android Wi-Fi, waits for an
  address, and verifies a scan returns BSSIDs (retrying the Android Wi-Fi
  toggle once if needed), falling back to preinit wpa_supplicant only if
  Android does not reconnect. Disabling before the power-cycle avoids leaving
  the restored wificond/wpa_supplicant/framework attached to a netdev that
  vanished underneath it, which otherwise can require a manual Wi-Fi toggle
  before scans work. A failed resume returns to selector init, which
  removes the mapping, discards marker/swap and continues a normal cold
  Android boot. Invalid markers, kernel mismatches, missing files and bad
  headers are rejected the same way.
- Root test helper (selector/Android initramfs shell, e.g. Wi-Fi SSH):
  `/bin/duet-hib hibernate shutdown|reboot` and `/bin/duet-hib discard`.
  Logs go to `/tmp/duet-hib.log` and `/dev/kmsg` with `SEL: HIB:` markers.
  Never copy `hib.swap` (memory contents) or device logs off the device. Use
  `device-tools.sh discard-hib --dir <mounted user store>` from stock KindleOS
  for manual cleanup.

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

A direct selector boot also skips stock KindleOS's charger register setup.
The 6.12 charger driver left `CHG_CNFG_04` (`CHG_CV_PRM`) at the PMIC default
index 14 (3.95 V), so the battery stopped near 63% although the charger
reported done/Full. Selector init now applies the stock WHISKY charger
registers (4.2 V CV, 4.1 V JEITA, 133 mA CC, 6 h fast-charge timer, 20 min /
50 mA top-off, 500 mA input limit and low-power mode) and restarts the
charger state machine. On the device the battery rose from 63% to 100%.

The same procedure was reproduced on the device with an image rebuilt from the
public `boot/selector/` sources and local private inputs. `device-tools.sh`
performed backup, diag-slot write and readback verification, the one-shot
Stage A boot, the return to KindleOS, and the final Stage C boot; selecting
KindleOS through `boot-last=kindleos` was also verified. Each step confirmed
the original `boot0` hash, zero IDME temp area, matching `boot1` environment
hash, Android 17 boot and Wi-Fi SSH connectivity.

### Hibernation verification (2027-01-02)

Final selector `ff908dbb4dff17e0b0bd8788aeee60f619c051781869c14bfe1f2d96e17cece3`
(13,818,905 bytes) and rootfs
`2bf7c2cbc6e9213aabfc16976a24ec3b62d010ba9bccf723f2aedb6a49f50944` were built
twice from the same inputs with identical hashes. The host menu and hibernation
tests, the 57-symbol config gate, Stage A one-shot, Stage C final boot and
hibernation resume all passed; VCOM remained `0x64=0x1c`, `0xb4=0x01`.

Selector init writes `0` to `/sys/devices/platform/soc/soc:busfreq/enable` during
boot (keeping the clocks high) and writes `1` back after `sys.boot_completed` to
restore normal low-power behaviour. This avoids the imx6sl GPT clocksource
running at the 12 MHz busfreq-low clock while the kernel assumes the 66 MHz boot
rate, which made kernel/Android time (sleeps, the 5 s menu countdown, bootanim)
run several times slow. On the Oasis 1, cold boot dropped from trigger→launcher
292–327 s to 171–173 s and trigger→`sys.boot_completed` 320–348 s to
188.5–191.0 s; the 5 s menu countdown now takes about 5 s (`SEL: BOOT: busfreq
hold/restored` logs). The time distortion returns once the default low mode is
restored after boot, so a permanent fix still needs a timer/clock-tree kernel
patch.

| Check | Result |
|---|---|
| marker/header validation, kernel-ID mismatch, old/corrupt marker, swap size/header errors, KindleOS choice | host tests passed (`tests/test_bootmenu.c`, `tests/test_hib.sh`) |
| Stage A one-shot final image | Android 17 booted; boot0 original, env-A, IDME temp zero, boot-last `android17` |
| Stage C final state | env-C, diag/slot hash match, boot0 original, IDME temp zero |
| charger recovery | applying stock WHISKY CV/charger registers and restarting the state machine raised the battery from 63% to 100%; selector logs show the PMIC defaults rewritten on each boot, final state 100% top-off |
| segmented countdown bar | all ten pure-black cells painted in the initial GC16 frame; ten A2 partial clears issued at 500 ms intervals (235–272 ms each), last cell completed before the 5 s timeout |
| hibernation resume (`duet-hib hibernate reboot`) | restored proof file survived; selector mapped `hib.swap` via dm-linear, cleared marker/FAT, resumed; helper removed dm mapping/swap/marker, refreshed EPDC, disabled Android Wi-Fi before power-cycling `2198000.mmc`, re-enabled and reconnected Android Wi-Fi, verified scan results, and recovered SSH; boot hashes unchanged |
| Wi-Fi recovery ordering (final selector) | resume log: Android Wi-Fi disabled before the SDIO power-cycle, `2198000.mmc` rebound (0.9 s), Android Wi-Fi re-enabled, address recovered, `cmd wifi start-scan` returned BSSIDs (`android wifi scan ok`), cleanup complete ~46 s after resume; proof preserved, no manual toggle needed, boot hashes/VCOM/battery unchanged |
| resume performance/state | CPU 996 MHz, governor ondemand, busfreq enabled; restored Android responsive (user-confirmed) |
| KindleOS selection with armed image | menu chose KindleOS, discarded marker/swap, booted stock (`bootmode main`, temp zero); next Android boot was cold (no proof file) |
| resume failure fallback | on-device forced failure logged the kernel error, removed dm mapping, discarded marker/swap and cold-booted Android without a boot loop |
| real `hibernate shutdown` + power button | device powered off, powered on, selector menu 5 s -> resume restored proof; Android Wi-Fi/SSH recovered with the same hashes |

After the charger, countdown-bar and Wi-Fi recovery fixes, the selector was
re-verified through Stage A one-shot, Stock KindleOS return, Stage C final boot
and the hibernation path (`duet-hib hibernate reboot`): it mapped the 256 MiB
FAT swap file via dm-linear, resumed the saved Android image, cleaned up the dm
mapping/swap/marker, refreshed the EPDC, disabled Android Wi-Fi before
power-cycling the SDIO host, re-enabled Android Wi-Fi and verified scan results.
The proof file survived, SSH recovered without a manual toggle, and boot
hashes/VCOM/battery state were unchanged; the FAT status log was removed with
`duet-hib discard`.

The hibernation image read takes about 0.26 s for ~192 MB; the visible delay
after resume is mostly EPDC refresh (~1 s), safe Wi-Fi host reset/re-enable and
scan verification (~39 s; ~46 s to cleanup complete in the final run), and the
pre-existing selector direct-boot wall-clock delay. The
256 MiB `hib.swap` and `hib-state` marker are removed after resume/discard and
were absent in the final state; `boot-last=android17` and the original
`/mnt/us/duet-boot-backup` manifest were also re-verified.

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
5. **Hibernation resume (optional, Stage C):**
   From the selector/Android root shell run `/bin/duet-hib hibernate reboot`
   (automated test; the device reboots and the selector resumes the saved
   Android state) or `/bin/duet-hib hibernate shutdown` for the real
   power-off flow followed by a power-on. Confirm the selector log shows
   `SEL: HIB: resuming`, the restored task cleans up, `/kus/hib.swap` and
   `/kus/hib-state` are gone, the IDME temp area is zero and the original
   `boot0`/`boot1` hashes still match. Selecting KindleOS on a valid marker
   must discard the state and cold-boot stock; the next Android boot must be a
   cold boot. On a failed/corrupt image the selector must log the rejection,
   clean up and cold-boot Android. Free FAT space must be at least 256 MiB
   before creating `hib.swap`.
6. **Restore:**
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
| KindleOS selection | `bootcmd_diags` resets bootmode to `main`, so the next power-on shows the selector again; any hibernation marker/swap file is discarded |
| `boot-last` missing or corrupt | defaults to Android 17 and is rewritten on the next menu completion |
| hibernation marker corrupt / kernel mismatch / swap missing / bad header | marker and swap file are discarded, selector falls through to a normal cold Android boot |
| hibernation resume fails after validation | selector removes the dm mapping, discards marker/swap and cold-boots Android; no boot loop |
| hibernation image created by another kernel | rejected by the `kernel_id` check and discarded |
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
- hibernation `hib.swap` images (they contain device memory), `hib-state`
  markers, `duet-hib.log` or saved memory images of any kind;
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
7. **Hibernation needs the matching kernel and a dm-linear swap mapping.** The marker stores the selector kernel's release+version; an image written under another kernel (for example an Android boot started through the stock handoff launcher) is rejected. The FAT swap file must be mapped with dm-linear over the raw user partition, not a loop device, and the FAT must be unmounted before `/sys/power/resume` runs. The selector keeps `hibernate=nocompress` and `imx2_wdt.timeout=128` in the forced cmdline so the write and resume kernels match and the watchdog cannot reset during a long resume.
8. **Do not read the FAT swap file to measure it.** Busybox `wc -c < hib.swap` reads the whole 256 MiB file into the page cache; on a fresh resume boot that leaves too little free memory and `swsusp` image loading fails with `-ENOMEM`. The helpers use `stat -c %s` instead. Also initialize Wi-Fi hardware/firmware before `/sys/power/resume` and request a full EPDC update after resume, otherwise the restored Android can run while the panel still shows the menu and SSH is unreachable.
9. **A direct selector boot must also restore the charger configuration.** Stock KindleOS programs the MAX77696 charger (WHISKY/Oasis 1: 133 mA CC, 4.2 V CV, 4.1 V JEITA, 6 h fast-charge timer, 20 min/50 mA top-off, 500 mA input limit, CHG low-power mode). The PMIC power-on default leaves CHG_CV_PRM at index 14 (3.95 V), so the battery stops near 63% (~3.99 V measured) even though the charger reports done/Full. Selector init now applies the stock charger registers and restarts the charge state machine before the menu; this is device-independent board configuration, not calibration data.

## Open items

- Measure and reduce the direct-boot wall-clock delay across U-Boot loading,
  CRC, decompression and entry separately.
- Verify one physical finger touch on the final menu and Android power-off and
  power-on by eye; automated tests injected touch through uinput and covered
  timeout and corrupt `boot-last` paths.
- Keep the Stage A one-shot rule for every selector kernel or initramfs
  change; never overwrite the selector slot directly while Stage C is active.
- Hibernation restart is currently a root-shell helper (`duet-hib`), not an
  Android power-menu action or system service; add an Android-side trigger
  and post-resume cleanup service as a separate feature. The 256 MiB FAT
  swap file also needs enough free space and is deleted after resume/discard.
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
`KBUILD_BUILD_USER=builder`, `KBUILD_BUILD_HOST=kindle-oasis-build` and
`KBUILD_BUILD_VERSION=1`:
rootfs mtimes are normalized before `cpio --reproducible`,
`CONFIG_INITRAMFS_SOURCE` is relative to the output directory, and mkimage
receives the fixed epoch. Two fresh builds in different workspace paths with
the same inputs and toolchain produced bit-identical `rootfs.cpio.gz` and
`selector-uImage.bin`. Set `SOURCE_DATE_EPOCH` or `KBUILD_BUILD_*` to choose a
different timestamp or build identity.
