#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
"""Hard gates for the boot selector uImage and memory/disk placement."""
import argparse
import re
import struct
import subprocess
import sys
import zlib
from pathlib import Path

IH_MAGIC = 0x27051956
UIMAGE_HEADER = 64
LOAD = 0x82000000
ENTRY = 0x82000000
KERNEL_BASE = 0x80008000
RAW_READ_TOP = 0x81600000   # U-Boot raw read 14 MiB at 0x80800000
DIAG_OFF = 0xE41000
DIAG_SLOT = 14 * 1024 * 1024
P1_START = 0x2000000
RAW_READ_MAX = 14 * 1024 * 1024


def die(msg: str) -> None:
    raise SystemExit(f"GATE FAIL: {msg}")


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--uimage", required=True)
    ap.add_argument("--image", required=True,
                    help="uncompressed arch/arm/boot/Image (includes built-in initramfs)")
    ap.add_argument("--dtb", required=True)
    ap.add_argument("--zimage", required=True, help="arch/arm/boot/zImage before dtb append")
    ap.add_argument("--mkimage", default="mkimage")
    args = ap.parse_args()

    u = Path(args.uimage).read_bytes()
    image_size = Path(args.image).stat().st_size
    dtb = Path(args.dtb).read_bytes()
    zimage = Path(args.zimage).read_bytes()

    if len(u) < UIMAGE_HEADER:
        die("uImage too small")
    (magic, hcrc, _time, ih_size, load, entry, dcrc, os_, arch,
     typ, comp) = struct.unpack_from(">IIIIIIIBBBB", u, 0)
    name = u[32:64].split(b"\0")[0].decode("latin1")
    if magic != IH_MAGIC:
        die(f"bad uImage magic 0x{magic:08x}")
    hdr = bytearray(u[:UIMAGE_HEADER])
    struct.pack_into(">I", hdr, 4, 0)
    if (zlib.crc32(bytes(hdr)) & 0xFFFFFFFF) != hcrc:
        die("uImage header CRC mismatch")
    payload = u[UIMAGE_HEADER:]
    if len(payload) != ih_size:
        die(f"file payload {len(payload)} != ih_size {ih_size}")
    if (zlib.crc32(payload) & 0xFFFFFFFF) != dcrc:
        die("uImage data CRC mismatch")
    if load != LOAD or entry != ENTRY:
        die(f"load/entry {load:#x}/{entry:#x} != {LOAD:#x}")
    if (os_, arch, typ, comp) != (5, 2, 2, 0):
        die(f"unexpected os/arch/type/comp {(os_, arch, typ, comp)}")
    if not name:
        die("empty uImage name")

    # The uImage payload must be exactly zImage + appended DTB.
    if payload != zimage + dtb:
        die("uImage payload is not zImage + DTB")
    if len(zimage) + len(dtb) != len(payload):
        die("payload length mismatch")

    size = len(u)
    if size > DIAG_SLOT:
        die(f"uImage {size} > 14 MiB ({DIAG_SLOT})")
    if UIMAGE_HEADER + ih_size > DIAG_SLOT:
        die("64 + ih_size > 14 MiB")
    if UIMAGE_HEADER + ih_size != size:
        die("64 + ih_size != file size")
    if not (KERNEL_BASE + image_size + len(dtb) <= LOAD):
        die(f"0x80008000 + Image({image_size}) + DTB({len(dtb)}) "
            f"= {KERNEL_BASE + image_size + len(dtb):#x} > {LOAD:#x}")
    if not (DIAG_OFF + DIAG_SLOT < P1_START):
        die("diag slot overlaps p1")
    # Informational: U-Boot raw read region ends at 0x81600000; decompressed
    # Image+DTB must stay below the load address, not necessarily below raw read.
    end = KERNEL_BASE + image_size + len(dtb)
    print(f"uImage bytes={size} ({size / 1048576:.2f} MiB), "
          f"payload={ih_size}, name={name}")
    print(f"Image={image_size} DTB={len(dtb)} "
          f"decompressed_end={end:#x} (< {LOAD:#x})")
    print(f"raw_read_top={RAW_READ_TOP:#x}; uImage at {LOAD:#x}..{LOAD + size:#x}")
    print(f"diag slot {DIAG_OFF:#x}..{DIAG_OFF + DIAG_SLOT:#x} < p1 {P1_START:#x}")

    try:
        out = subprocess.run([args.mkimage, "-l", args.uimage],
                             check=True, capture_output=True, text=True).stdout
    except (OSError, subprocess.CalledProcessError) as e:
        die(f"mkimage -l failed: {e}")
    print(out.strip())
    checks = [
        ("Image Type", r"Image Type:\s+ARM Linux Kernel Image \(uncompressed\)"),
        ("Load Address", r"Load Address:\s+82000000"),
        ("Entry Point", r"Entry Point:\s+82000000"),
        ("Data Size", r"Data Size:\s+" + str(ih_size) + r" Bytes"),
    ]
    for label, pat in checks:
        if not re.search(pat, out):
            die(f"mkimage -l output missing {label} ({pat})")
    print("GATE OK")
    return 0


if __name__ == "__main__":
    sys.exit(main())
