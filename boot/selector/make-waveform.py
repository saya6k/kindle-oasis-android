#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
"""Build the device-bound waveform.duet.gz (DUETWFP1 envelope, stored gzip)
exactly as boot/devicedata/devicedata.c does (dd_envelope + dd_gzip_stored).

Inputs are read from the stock KindleOS /proc/eink exports (or copied files).
The result is private device data: do not publish.
"""
import argparse
import struct
import sys
import zlib
from pathlib import Path

ENVELOPE_HEADER = 64
ENVELOPE_MAX = 10 * 1024 * 1024
WBF_MAX = 0x70000 - 0x886


def crc32(data: bytes) -> int:
    return zlib.crc32(data) & 0xFFFFFFFF


def envelope(panel: bytes, wrf: bytes) -> bytes:
    versions = (7, 18, 19, 24, 25)
    if len(panel) < 48:
        raise SystemExit("panel waveform truncated")
    size = struct.unpack_from("<I", panel, 4)[0]
    limit = (0x30000 - 0x886 if panel[19] in (0x15, 0x2B)
             else WBF_MAX if panel[19] in (0x3C, 0x4B, 0x4C, 0x50) else 0)
    if size <= 48 or size > limit or size > len(panel) or panel[16] not in versions:
        raise SystemExit("panel waveform header unsupported")
    if len(panel) != size and len(panel) != limit:
        raise SystemExit("unexpected panel waveform export size")
    if crc32(b"\0\0\0\0" + panel[4:size]) != struct.unpack_from("<I", panel, 0)[0]:
        raise SystemExit("panel waveform checksum mismatch")
    modes = panel[37] + 1
    temps = panel[38] + 1
    advanced = panel[39]
    prefix = 48 + temps + 1
    if modes < 3 or temps < 2 or advanced > 3 or prefix >= size:
        raise SystemExit("panel waveform dimensions invalid")
    offset = ENVELOPE_HEADER + ((size + 7) & ~7)
    if (len(wrf) <= prefix or len(wrf) > ENVELOPE_MAX - offset
            or wrf[:prefix] != panel[:prefix]):
        raise SystemExit("stock waveform does not belong to this panel")
    head = bytearray(ENVELOPE_HEADER)
    head[:8] = b"DUETWFP1"
    struct.pack_into("<I", head, 8, 1)
    struct.pack_into("<I", head, 12, ENVELOPE_HEADER)
    struct.pack_into("<I", head, 16, size)
    struct.pack_into("<I", head, 20, len(wrf))
    struct.pack_into("<I", head, 24, offset)
    struct.pack_into("<I", head, 28, crc32(panel[:size]))
    struct.pack_into("<I", head, 32, crc32(wrf))
    struct.pack_into("<I", head, 36, crc32(bytes(head)))
    out = bytearray()
    out += head
    out += panel[:size]
    out += b"\0" * (offset - ENVELOPE_HEADER - size)
    out += wrf
    return bytes(out)


def gzip_stored(data: bytes) -> bytes:
    out = bytearray(b"\x1f\x8b\x08\0\0\0\0\0\0\xff")
    at = 0
    while True:
        n = min(65535, len(data) - at)
        final = 1 if at + n == len(data) else 0
        out += bytes((final, n & 0xFF, (n >> 8) & 0xFF,
                      (~n) & 0xFF, ((~n) >> 8) & 0xFF))
        out += data[at:at + n]
        at += n
        if final:
            break
    out += struct.pack("<II", crc32(data), len(data) & 0xFFFFFFFF)
    return bytes(out)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--panel", required=True, help="stock /proc/eink/panel/waveform/data")
    ap.add_argument("--wrf", required=True, help="stock /proc/eink/waveform/data")
    ap.add_argument("--out", required=True)
    args = ap.parse_args()
    panel = Path(args.panel).read_bytes()
    wrf = Path(args.wrf).read_bytes()
    env = envelope(panel, wrf)
    gz = gzip_stored(env)
    Path(args.out).write_bytes(gz)
    print(f"envelope={len(env)} gz={len(gz)} out={args.out}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
