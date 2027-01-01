# kindle-oasis-android — Android 17 (duet)

Unofficial personal port that boots Android 17 on the Kindle Oasis 1 (8th generation, 2016, codename `duet`, firmware `5.16.2.1.1`). The `main` branch of this repository is the Android 11 public build; this `android-17` branch is the Android 17 public build.

> **Requires an already jailbroken device.** This repository does not include a jailbreak or instructions to jailbreak. Not affiliated with Amazon, Google, RIDI, or LineageOS. Use at your own risk.

Korean: [README.md](README.md)

Release: [v17.0.0](https://github.com/saya6k/kindle-oasis-android/releases/tag/v17.0.0) — first public BYOD build of Android 17. The Linux 6.12.123 kernel enables imx6sl **busfreq by default**, lowering DDR/AHB/periph clocks to 24 MHz while the screen is idle during reading. Mid-grey manga/illustration pages (20%+) are promoted to GC16 automatically, and ghosting debt is charged only to the 128px tiles that actually changed (grey tiles twice). Includes clean-room REAGL (default in balanced mode), DU4 (fast mode), overlap waveform retention, cover-to-body charging control, body-only battery reporting, and swsusp driver callbacks.

**Android 17 can sit side by side with Android 11.** Android 17 uses `android17/` on the user store and `documents/Android17-Duet.sh`; Android 11 uses `android11/` and `documents/Android11-Duet.sh`. Do not mix images between versions.

## Public release

- No Amazon stock splash, fonts, or sleep images.
- No Broadcom Wi-Fi/Bluetooth firmware, NVRAM, or HCD; read from your own KindleOS at launch (BYOD).
- No Wi-Fi credentials, SSH keys, or non-redistributable third-party apps (Readblio/Dropship/EinkBro etc.).
- System apps: AOSP defaults plus this project's `DuetHome`, `Browser2`, `KindleKeyboard`. WebView is Chromium 160.0.8195.60 built from source (`scripts/local-a17/chromium-build.sh`).
- Built with public test-keys.

## Install

### Requirements

- Kindle Oasis 1 (8th gen, `duet`), stock firmware `5.16.2.1.1`, already jailbroken
- Computer and USB cable, about 1.05 GiB free in the user store (`system.img` ~937 MiB, `vendor.img` ~63 MiB, `data.img` ~1 GiB)
- Release files: `Android17-Duet.sh`, `system.img.gz`, `vendor.img.gz`, `data.img.gz`, `SHA256SUMS`

### Steps

1. Download the release files and verify them with `SHA256SUMS`.
2. Decompress them (`gzip -d system.img.gz vendor.img.gz data.img.gz`, or 7-Zip on Windows).
3. Create `android17/` in the root of the Kindle user store and put `system.img`, `vendor.img`, and `data.img` in it (keep an existing Android 17 `data.img` to preserve data; use the blank one for a fresh install).
4. Copy `Android17-Duet.sh` to `documents/` on the Kindle.
5. Eject safely and **unplug the USB cable.** A charger is allowed.
6. Open **Android 17 Oasis** from the Kindle library. First boot takes about 1–4 minutes.
7. To return to KindleOS, hold the power button and choose restart or power off. The bootloader and partitions are not modified.

### Behaviour

- Boot splash: our own AOSP splash (`Android 17 · Linux 6.12.123-duet`) and five-dot loader.
- E-Ink UI: KindleOS-style status bar, swipe-up navigation bar, quick panel, frontlight, dark theme, back/refresh keys.
- Long-press power button: Android 10-style power menu.
- The public launcher embeds no Wi-Fi/SSH credentials; connect Wi-Fi from Android Settings.
- Default home is `DuetHome`; install third-party apps such as Readblio yourself under their licenses.

## BYOD data

The launcher helper (`boot/devicedata`) runs in stock KindleOS and archives the device's own Wi-Fi/Bluetooth firmware/NVRAM/HCD (`/opt/brcm_4343w/...`), panel waveform (`/proc/eink/...`), and eMMC/ATAG data into the initramfs. Firmware is bind-mounted at `/vendor/firmware` during boot. See [docs/BYOD.md](docs/BYOD.md).

## Dual-boot selector (experimental)

The `android-17` branch includes source and documentation for an experimental direct boot selector that uses the diag slot: `boot/selector/` and [docs/DUALBOOT.en.md](docs/DUALBOOT.en.md). It is not part of the `Android17-Duet.sh` installer or release path, writes boot areas, and does not guarantee Wi-Fi SSH recovery. Read the backup, one-shot Stage A, and recovery limits before using it. Korean: [docs/DUALBOOT.md](docs/DUALBOOT.md)

## Build and release hashes

Built with AOSP 17 and Linux 6.12.123 (NXP `linux-imx` `lf-6.12.49-2.2.0` + linux-stable v6.12.123, [saya6k/linux-imx `duet-6.12.123`](https://github.com/saya6k/linux-imx/tree/9cf6ca011703c616a38a9295a1d8c06bda706f56)). Sources, patches, and build notes are in [docs/BUILD.md](docs/BUILD.md). v17.0.0 release hashes:

| File | SHA-256 |
|---|---|
| `Android17-Duet.sh` | `1a0a4133f506c2bb1ada50c3a5729ce99b1de0eb99207d7ba56b6517ca7a9c85` |
| `system.img` | `d794e4abcef426cf675700e5f0c0e5173875389ae1a4d2dfce66b16e129d4be4` |
| `vendor.img` | `ef72f6a7f41494fe33f1e7bb869432cde40e423b2736f2129194e03d300d35e5` |
| `data.img` | `956c712d41bef86ba8e3c0c8f28e98c6ea0ad5b3228653f5711a5c580bb5b418` |

## License

- This project's own code and docs: Apache-2.0 (`LICENSE`)
- Boot chain (`boot/`), kernel patches (`patches/kernel/`), launcher/preinit (`scripts/local-a17/a10-init*`, `a17-launcher-public.sh`, `footprint612.py`, `splash-kver17.py`, `epdc-*.c`): GPL-2.0-only
- Third-party components and source offer: [THIRD_PARTY.md](THIRD_PARTY.md) / [THIRD_PARTY.en.md](THIRD_PARTY.en.md); license texts in `LICENSES/`
- Device-specific Amazon/Broadcom assets are not in this repository.
