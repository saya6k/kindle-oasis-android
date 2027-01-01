# Third-party components and source offer

Third-party components in this repository and the public release. File-level licensing follows `LICENSE`, `LICENSES/`, and `REUSE.toml`. Korean: [THIRD_PARTY.md](THIRD_PARTY.md).

## Public release (`system.img`, `vendor.img`, `Android17-Duet.sh`, `data.img`)

| Component | Version | License | Source |
|---|---|---|---|
| Android Open Source Project (AOSP) | Android 17 (`CSV1.260518.019` based) | Mostly Apache-2.0, per-project NOTICE | https://android.googlesource.com , repo `patches/`, `device/amazon/duet/`, `scripts/` |
| DuetHome | This project | Apache-2.0 | `device/amazon/duet/apps/DuetHome/` |
| AOSP Browser2 | AOSP 17 | Apache-2.0 | AOSP `packages/apps/Browser2` |
| Android System WebView (Chromium) | Chromium `160.0.8195.60` self-built (ARMv7) | BSD-3-Clause etc., Blink LGPL-2.1 | Chromium 160 source + `scripts/local-a17/chromium-build.sh`; see source offer below |
| SwiftShader GLES | SwiftShader-based (AOSP 17, `vendor/duet/swiftshader-gles`) | Apache-2.0 | https://swiftshader.googlesource.com/SwiftShader |
| KindleKeyboard | This project | Apache-2.0 | `device/amazon/duet/apps/KindleKeyboard/` |
| Linux kernel (`zImage`) | Linux 6.12.123 (NXP `lf-6.12.49-2.2.0` + linux-stable v6.12.123) + this project's patches | GPL-2.0-only | https://github.com/saya6k/linux-imx/tree/9cf6ca011703c616a38a9295a1d8c06bda706f56 , `patches/kernel/linux-duet-6.12.123/`, `config/linux-6.12.123-duet.config` (the v1.0.1 release used Linux 4.9.337: `patches/kernel/linux-duet-4.9.337.patch` and `config/linux-4.9.337-duet.config` at the v1.0.1 tag) |
| BusyBox | 1.36.1 (static) | GPL-2.0-only | https://busybox.net/downloads/busybox-1.36.1.tar.bz2 , `config/busybox-1.36.1.config` |
| musl (statically linked helper) | musl-arm toolchain | MIT | https://musl.libc.org/ |
| SHA-256 implementation | Brad Conte | Public domain | https://github.com/B-Con/crypto-algorithms (`boot/handoff/sha256.c`) |
| Handoff module, loader, helper, preinit, EPDC tools, dual-boot selector | This project | GPL-2.0-only | `boot/`, `scripts/local-a17/` |
| Boot splash overlay artwork | This project (Roboto rendering) | Apache-2.0 | `scripts/local-a17/` |
| Empty data image | Generated from an empty directory by this project | Apache-2.0 | see `docs/BUILD.md` |

### Excluded from the public build

- **Readblio**: PolyForm Strict 1.0.0 (redistribution not allowed), removed
- **Dropship**: no public redistribution license, removed
- **EinkBro**: GPLv3, omitted from the public image (install your own legally obtained APK)
- **Amazon stock splash/fonts/screensavers**, **Broadcom Wi-Fi/BT firmware/NVRAM/HCD**, Wi-Fi credentials, SSH keys, jailbreak tools: not included (BYOD, read from your own device)

## Copyleft components in the image

AOSP images include GPL/LGPL/MPL components; the exact per-file notices are in `/system/etc/NOTICE.xml.gz` (and partition NOTICE files) in the image. Examples: `iptables`, `iproute2`, `e2fsprogs`, `libnl` (LGPL-2.1), `libselinux`, `libcap`, `libexif` (LGPL-2.1), libcore/ART (GPL-2.0 with Classpath Exception), WebView (Chromium 160.0.8195.60, LGPL-2.1 etc.), and the Linux kernel.

## Source offer

Complete corresponding source for GPL/LGPL/MPL components in the public binaries is available for at least 3 years from the release date:

1. **Our modifications**: the matching sources/patches/scripts in this repository (`device/amazon/duet/`, `boot/`, `patches/`, `scripts/`, `config/`). Each release's corresponding source is at its release tag; v1.0.1 (Linux 4.9.337) is https://github.com/saya6k/kindle-oasis-android/tree/v1.0.1 .
2. **Upstream sources**: AOSP 17 at https://android.googlesource.com ; Linux 6.12.123 (duet) at https://github.com/saya6k/linux-imx/tree/9cf6ca011703c616a38a9295a1d8c06bda706f56 (NXP https://github.com/nxp-imx/linux-imx `lf-6.12.49-2.2.0` + https://git.kernel.org/pub/scm/linux/kernel/git/stable/linux-stable.git `v6.12.123`); Linux 4.9.337 for the v1.0.1 release at https://cdn.kernel.org/pub/linux/kernel/v4.x/linux-4.9.337.tar.xz ; BusyBox 1.36.1 at busybox.net; Chromium 160.0.8195.60 sources and build args (`scripts/local-a17/chromium-build.sh`; the full Chromium source is several GB and not stored in this repository; request it via GitHub Issues).
3. **How to request**: open a GitHub Issue naming the release version and component; we will point you to the exact source locations or arrange an archive.

## BYOD (not in this repository)

Stock KindleOS splash images, fonts, screensaver/settings assets, Broadcom Wi-Fi/Bluetooth firmware/NVRAM/HCD, panel waveform, device MAC/ATAG/storage layout, and jailbreak tools are read at run time from the user's own device or not included.
