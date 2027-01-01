# BYOD (Bring Your Own Device) data

This project does not redistribute Amazon, Broadcom, or other device-owned files.

## Extracted at launch from the running stock KindleOS

When `Android17-Duet.sh` runs from the Kindle library, its helper (`boot/devicedata/devicedata.c`) runs as root on the stock system and builds a small cpio archive appended to the public initramfs:

- `/proc/eink/panel/waveform/data` and `/proc/eink/waveform/data` → panel WBF/WRF envelope
- `/opt/brcm_4343w/wifi/nvram/nvram.txt` → `firmware/image/brcm/brcmfmac43430-sdio.txt`
- `/opt/brcm_4343w/wifi/firmware/fw_bcmdhd_sr.bin` → `firmware/image/brcm/brcmfmac43430-sdio.bin`
- `/opt/brcm_4343w/bluetooth/firmware/BCM4343A1_001.002.009.0152.0517.hcd` → `firmware/image/brcm/...hcd`
- eMMC/FAT geometry and ATAGs (board, MAC, RAM banks, etc.)
- optional custom splash: `android17/boot-splash.raw`, `android17/boot-dots.raw` on the user store

The public `vendor.img` contains no Broadcom firmware; it only has an empty `/vendor/firmware` mount point with a README. Preinit bind-mounts `/firmware/image` from the device archive over `/vendor/firmware` before Android starts, so the kernel's brcmfmac and Bluetooth stack load the user's own firmware.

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
