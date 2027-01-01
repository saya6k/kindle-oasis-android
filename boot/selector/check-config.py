#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
"""Assert the selector kernel .config matches the verified 6.12 base plus only
the selector-specific changes (CMDLINE*, INITRAMFS_SOURCE)."""
import argparse
import re
import sys

REQUIRED_Y = [
    "BINFMT_ELF", "BINFMT_SCRIPT", "BLK_DEV_INITRD", "RD_GZIP",
    "DEVTMPFS", "DEVTMPFS_MOUNT", "PROC_FS", "SYSFS", "TMPFS", "DEBUG_FS",
    "PRINTK", "VT", "VT_CONSOLE", "FRAMEBUFFER_CONSOLE", "FB_MXC",
    "FB_MXC_EINK_PANEL", "INPUT_EVDEV", "TOUCHSCREEN_CYTTSP4_CORE",
    "TOUCHSCREEN_CYTTSP4_I2C", "KEYBOARD_GPIO", "MFD_DUET_MAX77696",
    "DUET_MAX77696_CELLS", "DUET_MAX77696_I2C", "REGULATOR_DUET_MAX77696",
    "REGULATOR_DUET_MAX77696_EPD", "I2C_IMX", "MMC", "MMC_SDHCI",
    "MMC_SDHCI_PLTFM", "MMC_SDHCI_ESDHC_IMX", "EXT4_FS", "FAT_FS",
    "VFAT_FS", "BLK_DEV_LOOP", "BLK_DEV_DM", "FW_LOADER", "FW_LOADER_SYSFS",
    "FW_LOADER_USER_HELPER", "FW_LOADER_USER_HELPER_FALLBACK", "CFG80211",
    "BRCMFMAC", "BRCMFMAC_SDIO", "PACKET", "UNIX", "INET",
    "ARM_APPENDED_DTB", "ARM_ATAG_DTB_COMPAT", "SECURITY_SELINUX",
    "SUSPEND", "PM", "REGULATOR", "HIBERNATION",
    "HIBERNATION_SNAPSHOT_DEV", "HIBERNATION_COMP_LZO", "CRYPTO_LZO",
    "SWAP", "PM_WAKELOCKS",
]
REQUIRED_N = ["CMDLINE_FROM_BOOTLOADER", "CMDLINE_EXTEND"]
ALLOWED_CHANGES = {
    "CONFIG_CMDLINE", "CONFIG_CMDLINE_FORCE", "CONFIG_CMDLINE_FROM_BOOTLOADER",
    "CONFIG_CMDLINE_EXTEND", "CONFIG_INITRAMFS_SOURCE",
}


def parse(path):
    vals = {}
    for line in open(path, encoding="utf-8", errors="replace"):
        line = line.rstrip("\n")
        m = re.match(r"^(CONFIG_[A-Za-z0-9_]+)=(.*)$", line)
        if m:
            vals[m.group(1)] = m.group(2)
            continue
        m = re.match(r"^# (CONFIG_[A-Za-z0-9_]+) is not set$", line)
        if m:
            vals[m.group(1)] = "n"
    return vals


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--old", required=True)
    ap.add_argument("--new", required=True)
    ap.add_argument("--cmdline", required=True)
    ap.add_argument("--initramfs", required=True)
    args = ap.parse_args()
    old = parse(args.old)
    new = parse(args.new)
    errors = []

    if new.get("CONFIG_CMDLINE") != '"' + args.cmdline + '"':
        errors.append("CONFIG_CMDLINE does not match the expected cmdline: "
                      f"{new.get('CONFIG_CMDLINE')!r}")
    if new.get("CONFIG_CMDLINE_FORCE") != "y":
        errors.append("CONFIG_CMDLINE_FORCE is not y")
    for k in REQUIRED_N:
        if new.get("CONFIG_" + k) != "n":
            errors.append(f"CONFIG_{k} must be unset, got {new.get('CONFIG_' + k)!r}")
    want_initrd = '"' + args.initramfs + '"'
    if new.get("CONFIG_INITRAMFS_SOURCE") != want_initrd:
        errors.append("CONFIG_INITRAMFS_SOURCE mismatch: "
                      f"{new.get('CONFIG_INITRAMFS_SOURCE')!r} != {want_initrd!r}")
    for k in REQUIRED_Y:
        key = "CONFIG_" + k
        if new.get(key) != "y":
            errors.append(f"{key} must be =y, got {new.get(key)!r}")
    for key, val in new.items():
        if val == "m":
            errors.append(f"{key}=m is not allowed (initramfs has no modprobe)")

    changed = sorted(k for k in set(old) | set(new) if old.get(k) != new.get(k))
    unexpected = [k for k in changed
                  if k not in ALLOWED_CHANGES and not k.startswith("CONFIG_INITRAMFS_")]
    if unexpected:
        errors.append("unexpected config changes: " + ", ".join(
            f"{k}: {old.get(k)!r} -> {new.get(k)!r}" for k in unexpected))
    print(f"config keys changed ({len(changed)}): {', '.join(changed)}")
    for k in changed:
        print(f"  {k}: {old.get(k)!r} -> {new.get(k)!r}")
    if errors:
        for e in errors:
            print("CONFIG GATE FAIL:", e, file=sys.stderr)
        return 1
    print(f"config gate OK ({len(REQUIRED_Y)} required =y symbols)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
