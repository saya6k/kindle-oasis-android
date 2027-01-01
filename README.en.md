# kindle-oasis-android

An unofficial personal port that boots Android 11 (AOSP 11) on the Kindle Oasis 1 (8th generation, 2016, codename `duet`, firmware 5.16.2.1.1).

> **Requires an already jailbroken device.** You need a Kindle Oasis 1 that is already jailbroken (e.g. Winterbreak or another `sh_integration`-based jailbreak) so that scripts in `documents/` can be opened from the Kindle library. This repository does not include a jailbreak or instructions to jailbreak. Not affiliated with Amazon, Google, RIDI, or LineageOS. Use at your own risk.

Korean: [README.md](README.md)

Android 17 public build: [`android-17` branch](https://github.com/saya6k/kindle-oasis-android/tree/android-17) / [v17.0.0 release](https://github.com/saya6k/kindle-oasis-android/releases/tag/v17.0.0). It can be installed alongside Android 11 (`android11/`, `Android11-Duet.sh`).

Latest release: [v1.4.0](https://github.com/saya6k/kindle-oasis-android/releases/tag/v1.4.0) — turns on imx6sl **busfreq by default** in the Linux 6.12 kernel, lowering DDR/AHB/periph clocks to 24 MHz while the screen is idle during reading (coordinated with CPUFreq transitions, Wi-Fi runtime PM and PxP DMA; transition logs quieted). On screen pages, mid-grey manga/illustration pages (20%+) are promoted to GC16 automatically, and ghosting debt is charged only to the 128px tiles that actually changed (grey tiles twice), reducing unnecessary full refreshes. The kernel also includes swsusp hibernation freeze/poweroff/restore callbacks for the duet drivers. When upgrading from v1.3.x, replace both `documents/Android11-Duet.sh` and `android11/vendor.img` (`system.img` and `data.img` are unchanged from v1.3.0). v1.3.1 fixed cover 5 V boost off in sleep and sped up REAGL scanning; v1.3.0 added clean-room REAGL, DU4, overlap waveform retention, cover-to-body charging control and body-only battery reporting; v1.2.2 brought deep-sleep drain down to the stock level (~2.1 mA).

**On v1.1.0 or v1.1.1, move to v1.1.2 or later.** Those versions charge the main battery with a 466 mA setting, above the stock 133 mA, which is hard on the battery. For v1.1.2 only `documents/Android11-Duet.sh` needs replacing; v1.2.0 needs `system.img` and `vendor.img` too. Until then, charge in KindleOS.

> Releases up to v1.0.1 were built with Linux 4.9.337, whose sources stay at the [v1.0.1 tag](https://github.com/saya6k/kindle-oasis-android/tree/v1.0.1).

## Public release

The public build contains only license-clean components:

- No stock Amazon splash image, fonts, or screensaver artwork
- No Broadcom Wi-Fi/Bluetooth firmware, NVRAM, or HCD files
- No Android robot icon (Google trademark); the splash uses our own generic gear icon
- No restricted third-party APKs; the public image uses the in-tree `DuetHome` E-Ink launcher (Apache-2.0) and AOSP `Browser2` instead
  - Readblio (PolyForm Strict 1.0.0, redistribution not allowed), Dropship (no public redistribution license), and EinkBro (GPLv3) are not shipped
- Device-owned data (firmware, panel waveform, MAC, storage layout, optional stock splash compositing) is read at run time from the user's own stock KindleOS (BYOD), see [docs/BYOD.md](docs/BYOD.md)

## Installation

### Requirements

- Kindle Oasis 1 (8th gen, `duet`), stock firmware `5.16.2.1.1`
- **Already jailbroken** (Winterbreak etc.; not included here)
- Computer, USB cable, ~2.6 GiB free on the Kindle user store
- Release files: `Android11-Duet.sh`, `system.img.gz`, `vendor.img.gz`, `data.img.gz`, `SHA256SUMS`

### Steps

1. Download the release files and verify them with `SHA256SUMS`.
2. Decompress with 7-Zip or `gzip -d`.
3. On the Kindle USB drive create `android11/` and copy `system.img`, `vendor.img`, and `data.img` (an empty data image; keep your existing `data.img` to upgrade).
4. Copy `Android11-Duet.sh` to `documents/`.
5. Eject, **unplug the USB cable** (a charger may stay connected; the launcher refuses a computer USB connection).
6. Open **Android 11 Oasis** from the Kindle library. First boot takes about 1–3 minutes.
7. To return to KindleOS, use the power menu (long-press power → Restart/Power off). Partitions and the bootloader are not modified.

### Public build notes

- Boot screen: our own gear icon + `AOSP` + `Android 11 · Linux 6.12.123-duet` (v1.0.1: `Linux 4.9.337-duet+`) + RIDI-style five-dot loading animation on a white background.
- Power menu: Android 10-style right-side white panel (`Power off` / `Restart`), no scrim, no animation, no GC16 flash.
- E-Ink UI: hidden status bar, bottom 5-button navigation bar revealed only by a bottom-edge swipe, Quick Panel, frontlight 0–24, reduced motion/animations in Files.
- The public launcher embeds no preinit Wi-Fi/SSH rootfs libraries, Wi-Fi credentials, or SSH keys; use Android's own Wi-Fi setup.
- Apps: AOSP apps plus `KindleKeyboard`, `DuetHome`, and `Browser2` only.

### Optional BYOD splash

Generate a custom splash on a computer from your own KindleOS `/opt/amazon/low_level_screens/splash.png`:

```bash
python3 scripts/local-a11/byod-splash/apply_aosp_splash_patch.py \
  --stock-splash splash.png --out-dir out
```

Put `out/boot-splash.raw` and `out/boot-dots.raw` into the Kindle's `android11/` folder; the public launcher prefers them on the next start.

## BYOD data

The launcher helper reads firmware/NVRAM/HCD, panel waveform, eMMC/FAT layout, and ATAGs from the running stock KindleOS, puts them in the handoff initramfs, and bind-mounts the firmware at `/vendor/firmware` for Android (see [docs/BYOD.md](docs/BYOD.md)).

## Build

Kernel: Linux 6.12.123 (NXP `linux-imx` `lf-6.12.49-2.2.0` + linux-stable v6.12.123, [saya6k/linux-imx `duet-6.12.123`](https://github.com/saya6k/linux-imx/tree/duet-6.12.123)). See [docs/BUILD.md](docs/BUILD.md) (Korean). v1.3.1 release hashes (`system.img`, `vendor.img`, and `data.img` unchanged from v1.3.0):

| File | SHA-256 |
|---|---|
| `Android11-Duet.sh` | `7bd9148a41c090e694ab9cb1d58c2de7863dc781e7b11be276d1723d31424ce9` |
| `system.img` | `bc702e13d280c553c8b72d3e69d4dc0eb902f57223c88d300d2afc0eccea34c5` |
| `vendor.img` | `f8b1f6801163951bd01628f286bfbe1d46f550ef4ea8dff2090151c62fc77c7c` |
| `data.img` | `0a567be519ddbf85b5a8a159ce558a5aa063a0dd4816b02309888881b5e59864` |

## License

Project code and docs: Apache-2.0. Boot chain/kernel patches/launcher preinit: GPL-2.0-only. Third-party components and source offer: [THIRD_PARTY.en.md](THIRD_PARTY.en.md), full texts in `LICENSES/`.

## Credits

- [saya6k/kindle-oasis-oreo](https://github.com/saya6k/kindle-oasis-oreo) and [hbyxabc/readom](https://github.com/hbyxabc/readom) for the boot chain/handoff lineage
- AOSP 11, Linux 6.12.123 (https://github.com/saya6k/linux-imx/tree/duet-6.12.123)
