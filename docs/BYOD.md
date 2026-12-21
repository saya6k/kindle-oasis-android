# BYOD (Bring Your Own Device) data

This project does not redistribute Amazon, Broadcom, or other device-owned files.

## Extracted at launch from the running stock KindleOS

When `Android11-Duet.sh` runs from the Kindle library, its helper (`boot/devicedata/devicedata.c`) runs as root on the stock system and builds a small cpio archive appended to the public initramfs:

- `/proc/eink/panel/waveform/data` and `/proc/eink/waveform/data` → panel WBF/WRF envelope
- `/opt/brcm_4343w/wifi/nvram/nvram.txt` → `firmware/image/brcm/brcmfmac43430-sdio.txt`
- `/opt/brcm_4343w/wifi/firmware/fw_bcmdhd_sr.bin` → `firmware/image/brcm/brcmfmac43430-sdio.bin`
- `/opt/brcm_4343w/bluetooth/firmware/BCM4343A1_001.002.009.0152.0517.hcd` → `firmware/image/brcm/...hcd`
- eMMC/FAT geometry and ATAGs (board, MAC, RAM banks, etc.)
- optional custom splash: `android11/boot-splash.raw`, `android11/boot-dots.raw` on the user store

The public `vendor.img` contains no Broadcom firmware; it only has an empty `/vendor/firmware` mount point with a README. Preinit bind-mounts `/firmware/image` from the device archive over `/vendor/firmware` before Android starts, so the kernel's brcmfmac and Bluetooth stack load the user's own firmware.

## Splash (optional)

The default public splash is drawn entirely by this project on a white background (gear icon, `AOSP`, `Android 11 · Linux 6.12.123-duet`; v1.0.1 shows `Linux 4.9.337-duet+`, five dots). No Amazon artwork is included.

To composite our overlay onto your own stock KindleOS splash:

1. Extract `/opt/amazon/low_level_screens/splash.png` from your own KindleOS.
2. Run:

   ```bash
   python3 scripts/local-a11/byod-splash/apply_aosp_splash_patch.py \
     --stock-splash splash.png --out-dir out
   ```

3. Copy `out/boot-splash.raw` and `out/boot-dots.raw` to `android11/` on the Kindle user store. The helper copies them into the handoff initramfs and they override the default splash files.

The overlay artwork (`aosp-boot-overlay.png`, `aosp-boot-dots.png`) and the patch script are our own work; no stock splash or font files are included.

## Not included

- Stock Amazon splash images, fonts, screensaver images, or settings assets
- Broadcom Wi-Fi/Bluetooth firmware, NVRAM, HCD
- Wi-Fi credentials or SSH keys
- Readblio, Dropship, EinkBro APKs
- Jailbreak tools (Winterbreak etc.)

## Assumptions

- The device is a Kindle Oasis 1 (`duet`) on stock firmware `5.16.2.1.1`.
- The device is already jailbroken (e.g. Winterbreak) and can run scripts from `documents/`.
- A computer USB connection is refused by the launcher; a charger is allowed.
