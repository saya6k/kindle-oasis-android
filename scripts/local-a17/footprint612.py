#!/usr/bin/env python3
"""The RAM a Linux 6.12 zImage with an appended DTB touches before the kernel runs,
from its own build files, for the handoff module's plan.

Follows arch/arm/boot/compressed/head.S of the duet-6.12.123 tree (sha256 pinned
below), with CONFIG_ARM_APPENDED_DTB, CONFIG_ARM_ATAG_DTB_COMPAT, AUTO_ZRELADDR,
no ZBOOT_ROM, ARM (not Thumb-2), gzip. The zImage is placed at 0x80008000:
  run 1  at the load address: the DTB at _edata is grown in place by
         atags_to_fdt to at most W1 = clamp(1.5 x size, 32 KiB, 1 MiB), the stack
         sits W1 higher meanwhile, then malloc is 64 KiB past the stack plus the
         DTB; the image would overwrite itself, so it copies [restart & ~31,
         _edata + DTB) to just past the decompressed kernel (+ its BSS if larger).
  run 2  in the copy: the same again (DTB grown to at most W2 from at most W1),
         then the kernel is written at 0x80008000.
Every size is taken at its upper bound (the DTB as large as its work space), so
the envelope can only be larger than what runs.
"""
import hashlib, json, struct, subprocess, sys, zlib
from pathlib import Path

HEAD_SHA = 'f58ea39b9d2d64f6b985a3be842ddb340365521a782dcb0c15e6183804bf3d82'
NM = 'arm-linux-gnueabi-nm'
BASE, ENTRY = 0x80000000, 0x80008000

def sha(b): return hashlib.sha256(b).hexdigest()
def need(ok, msg):
    if not ok: sys.exit('footprint612: ' + msg)
def a8(x): return (x + 7) & ~7
def work(size): return min(max(a8(size + (size >> 1)), 1 << 15), 1 << 20)

def symbols(p):
    out = {}
    for line in subprocess.check_output([NM, '-an', str(p)], text=True).splitlines():
        f = line.split()
        if len(f) == 3:
            try: out[f[2]] = int(f[0], 16)
            except ValueError: pass
    return out

def section_end(p, name):
    d = p.read_bytes(); shoff = struct.unpack_from('<I', d, 32)[0]
    esz, num, stri = struct.unpack_from('<HHH', d, 46)
    tab = [struct.unpack_from('<10I', d, shoff + i * esz) for i in range(num)]
    strs = d[tab[stri][4]:tab[stri][4] + tab[stri][5]]
    for h in tab:
        n = strs[h[0]:strs.index(b'\0', h[0])].decode()
        if n == name: return h[3] + h[5], h
    sys.exit('no section ' + name)

def main():
    src, out, dtb_path, kernel_path = map(Path, sys.argv[1:5])
    need(sha((src / 'arch/arm/boot/compressed/head.S').read_bytes()) == HEAD_SHA, 'head.S changed: review the formula')
    cfg = (out / '.config').read_text().splitlines()
    for line in ['CONFIG_KERNEL_GZIP=y', 'CONFIG_ARM_APPENDED_DTB=y', 'CONFIG_ARM_ATAG_DTB_COMPAT=y',
                 'CONFIG_AUTO_ZRELADDR=y',                  '# CONFIG_CPU_BIG_ENDIAN is not set', 'CONFIG_VMSPLIT_3G=y']:
        need(line in cfg, 'config lacks ' + line)
    need('CONFIG_ZBOOT_ROM=y' not in cfg, 'ZBOOT_ROM is set')
    need('CONFIG_THUMB2_KERNEL=y' not in cfg, 'THUMB2_KERNEL is set')
    comp = out / 'arch/arm/boot/compressed/vmlinux'
    s = symbols(comp); k = symbols(out / 'vmlinux')
    zimage = (out / 'arch/arm/boot/zImage').read_bytes(); raw = (out / 'arch/arm/boot/Image').read_bytes()
    dtb = dtb_path.read_bytes(); kernel = kernel_path.read_bytes()
    need(kernel == zimage + dtb, 'the kernel file is not zImage followed by the DTB')
    need(struct.unpack_from('>II', dtb, 0) == (0xd00dfeed, len(dtb)), 'DTB header')
    need(struct.unpack_from('<III', zimage, 0x24) == (0x016f2818, 0, len(zimage)), 'zImage header')
    need(s['start'] == 0 and s['_edata'] == len(zimage), 'zImage link layout')
    gz = zimage[s['input_data']:s['input_data_end']]
    d = zlib.decompressobj(31); got = d.decompress(gz) + d.flush()
    need(d.eof and not d.unused_data and got == raw, 'gzip payload is not the built Image')
    # head.S takes the inflated size from the last four bytes of the payload
    need(struct.unpack_from('<I', gz, len(gz) - 4)[0] == len(raw), 'gzip size trailer')
    stack_end, stack = section_end(comp, '.stack')
    need(stack[5] == 4096 and stack[3] >= s['_end'], 'stack layout')
    edata, restart, wont = s['_edata'], s['restart'], s['wont_overwrite']
    bss_size = s['_kernel_bss_size']
    # run 1 at ENTRY
    W1 = work(len(dtb)); D1 = W1
    r9 = len(raw) + max(0, bss_size - (edata - wont))
    need(not ENTRY + r9 <= ENTRY + wont, 'run 1 would not relocate: formula does not apply')
    pad = (s['reloc_code_end'] - restart + 256) & ~255
    R = (ENTRY + r9 + pad) & ~255
    src_start = (ENTRY + restart) & ~31
    copy = (ENTRY + edata + D1 - src_start + 31) & ~31
    delta = R - src_start
    # run 2 in the copy
    W2 = work(D1); D2 = W2
    need(ENTRY + r9 <= ENTRY + wont + delta, 'run 2 would relocate again')
    kernel_end = k['_end'] - 0xc0000000 + BASE
    ranges = [
        ('decompressor page directory', ENTRY - 0x4000, ENTRY),
        ('run 1: image, BSS, stack, DTB work, malloc', ENTRY, ENTRY + max(stack_end + W1, stack_end + D1 + 0x10000, edata + W1)),
        ('kernel output and BSS', ENTRY, max(kernel_end, ENTRY + r9)),
        ('relocated copy', R, R + copy),
        ('run 2: DTB work, BSS, stack, malloc', ENTRY + delta + edata, ENTRY + delta + max(stack_end + W2, stack_end + D2 + 0x10000, edata + W2)),
    ]
    start = min(r[1] for r in ranges) & ~4095; end = (max(r[2] for r in ranges) + 4095) & ~4095
    need(BASE + 0x4000 <= start and end <= BASE + 0x4000000, 'footprint collides with the ATAG page or the initramfs')
    result = {'schema': 'duet-kernel-footprint-612-v1',
              'input_sha256': {'arch/arm/boot/zImage': sha(kernel)},
              'zimage_bytes': len(zimage), 'dtb_bytes': len(dtb), 'inflated_image_bytes': len(raw),
              'ranges': [{'name': n, 'start': a, 'end': b} for n, a, b in ranges],
              'page_rounded_envelope': {'start': start, 'bytes': end - start, 'end': end}}
    print(json.dumps(result, indent=1))

if __name__ == '__main__':
    main()
