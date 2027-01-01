#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
"""Build a 1024-byte U-Boot (2009.08) saved environment block for duet.

The saved env replaces (does not merge with) the built-in default env, so the
full base env from boot0 0x23f44 (752 bytes) is kept and only bootcmd and
bootcmd_diags are substituted.  Layout: uint32 little-endian crc32(data[1020])
followed by key=value NUL strings, double NUL, zero padding to 1020 bytes.
"""
import argparse
import struct
import sys
import zlib
from pathlib import Path

BOOT0_ENV_OFFSET = 0x23F44
BASE_ENV_LEN = 752
ENV_SIZE = 1024
DATA_SIZE = ENV_SIZE - 4

REQUIRED = [
    "bootdelay", "baudrate", "loadaddr", "rd_loadaddr", "failbootcmd",
    "post_hotkeys", "loglevel", "bootcmd_diags", "bootcmd_factory",
    "bootcmd_fastboot", "bootcmd", "bios_addr", "sbios_addr", "bank",
    "boot", "fb", "bootcmd_FB", "bootargs",
]
BOOTCMD_FB = ("mmc dev 1; mmc read ${sbios_addr} 0x0 0x80 2; "
              "mmc read ${bios_addr} 0x10000 0xe0 2; "
              "biosinit ${bios_addr} ${sbios_addr} ${bank}")

PRESETS = {
    "sleep": {
        "bootcmd": "run bootcmd_FB; sleep 8; bootm 0x41000",
        "bootcmd_diags": "run bootcmd_FB;bootm 0xE41000",
    },
    "A": {
        "bootcmd": "run bootcmd_FB; bootm 0x41000",
        "bootcmd_diags": "run bootcmd_FB; idme bootmode main; bootm 0xE41000",
    },
    "B": {
        "bootcmd": "run bootcmd_FB; bootm 0x41000",
        "bootcmd_diags": "run bootcmd_FB; idme bootmode main; bootm 0x41000",
    },
    "C": {
        "bootcmd": "run bootcmd_FB; bootm 0xE41000; bootm 0x41000",
        "bootcmd_diags": "run bootcmd_FB; idme bootmode main; bootm 0x41000",
    },
}


def uboot_crc32(data: bytes) -> int:
    # U-Boot lib_generic/crc32.c crc32(0, buf, len): standard reflected
    # CRC-32 (init 0 -> complemented, final complemented), identical to zlib.
    return zlib.crc32(data) & 0xFFFFFFFF


def parse_env(raw: bytes) -> dict[str, str]:
    if len(raw) != BASE_ENV_LEN:
        raise SystemExit(f"base env length {len(raw)} != {BASE_ENV_LEN}")
    fields = raw.split(b"\0")
    if not fields or fields[-1] != b"":
        raise SystemExit("base env is not NUL terminated")
    env: dict[str, str] = {}
    for field in fields[:-1]:
        if not field:
            break
        if b"=" not in field:
            raise SystemExit(f"malformed env entry: {field!r}")
        k, v = field.split(b"=", 1)
        ks = k.decode("ascii")
        if ks in env:
            raise SystemExit(f"duplicate env key {ks}")
        env[ks] = v.decode("ascii")
    for k in REQUIRED:
        if k not in env:
            raise SystemExit(f"base env missing required variable {k}")
    if env["bootcmd_FB"] != BOOTCMD_FB:
        raise SystemExit("base env bootcmd_FB differs from the known stock value")
    return env


def build_block(env: dict[str, str]) -> bytes:
    fields = []
    for k, v in env.items():
        fields.append(f"{k}={v}".encode("ascii"))
    data = b"\0".join(fields) + b"\0\0"
    if len(data) > DATA_SIZE:
        raise SystemExit(f"env data {len(data)} > {DATA_SIZE}")
    data += b"\0" * (DATA_SIZE - len(data))
    crc = uboot_crc32(data)
    return struct.pack("<I", crc) + data


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--boot0", default=None,
                    help="boot0.bin backup (env read at 0x23f44, 752 bytes)")
    ap.add_argument("--base-env", default=None, help="raw 752-byte base env file")
    ap.add_argument("--preset", choices=sorted(PRESETS), default=None)
    ap.add_argument("--bootcmd", default=None)
    ap.add_argument("--bootcmd-diags", default=None)
    ap.add_argument("--out", required=True)
    ap.add_argument("--print", action="store_true")
    args = ap.parse_args()

    if args.base_env:
        base = Path(args.base_env).read_bytes()
    else:
        if not args.boot0:
            ap.error("--boot0 or --base-env is required")
        b = Path(args.boot0).read_bytes()
        base = b[BOOT0_ENV_OFFSET:BOOT0_ENV_OFFSET + BASE_ENV_LEN]
    env = parse_env(base)

    if args.preset:
        env["bootcmd"] = PRESETS[args.preset]["bootcmd"]
        env["bootcmd_diags"] = PRESETS[args.preset]["bootcmd_diags"]
    if args.bootcmd is not None:
        env["bootcmd"] = args.bootcmd
    if args.bootcmd_diags is not None:
        env["bootcmd_diags"] = args.bootcmd_diags
    if not args.preset and args.bootcmd is None and args.bootcmd_diags is None:
        ap.error("nothing to substitute: give --preset or bootcmd values")

    for k in REQUIRED:
        if k not in env or not env[k]:
            raise SystemExit(f"missing required env variable {k}")
    if env["bootcmd_FB"] != BOOTCMD_FB or env["bootcmd_FB"] != parse_env(base)["bootcmd_FB"]:
        raise SystemExit("bootcmd_FB was modified")
    # Only the two variables may differ from the base env.
    base_env = parse_env(base)
    for k in base_env:
        if k not in ("bootcmd", "bootcmd_diags") and env[k] != base_env[k]:
            raise SystemExit(f"unexpected change to {k}")

    block = build_block(env)
    crc = struct.unpack_from("<I", block, 0)[0]
    if len(block) != ENV_SIZE:
        raise SystemExit("internal size error")
    if uboot_crc32(block[4:]) != crc:
        raise SystemExit("internal crc error")
    Path(args.out).write_bytes(block)
    print(f"wrote {args.out}: crc=0x{crc:08x} bytes={len(block)}")
    if args.print:
        for k, v in env.items():
            print(f"{k}={v}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
