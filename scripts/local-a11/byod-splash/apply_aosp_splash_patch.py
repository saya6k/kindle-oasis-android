#!/usr/bin/env python3
"""BYOD splash patch: overlay our AOSP boot artwork on the user's own Kindle splash.

The stock splash is not distributed with this patch. Extract your own device's
/opt/amazon/low_level_screens/splash.png (from KindleOS) and pass it here.
The patch bundle ships only our overlay artwork (aosp-boot-overlay.png) and
five-dot animation strip (aosp-boot-dots.png), both our own drawings.

Outputs boot-splash.raw (1072x1448 8-bit luma) and boot-dots.raw
(5 frames of the 144x28 strip at x=464, y=586).
"""
import argparse
from pathlib import Path
from PIL import Image, ImageChops

HERE = Path(__file__).resolve().parent
W, H = 1072, 1448
FRAMES = 5
FRAME_W, FRAME_H = 144, 28

ap = argparse.ArgumentParser()
ap.add_argument('--stock-splash', required=True,
                help='your own KindleOS /opt/amazon/low_level_screens/splash.png')
ap.add_argument('--overlay', default=str(HERE / 'aosp-boot-overlay.png'))
ap.add_argument('--dots', default=str(HERE / 'aosp-boot-dots.png'))
ap.add_argument('--out-dir', default='.')
ap.add_argument('--preview-out', default=None,
                help='optional PNG preview path (contains your stock artwork)')
args = ap.parse_args()

out = Path(args.out_dir)
out.mkdir(parents=True, exist_ok=True)

stock = Image.open(args.stock_splash).convert('L')
if stock.size != (W, H):
    raise SystemExit(f'stock splash is {stock.size}, expected {(W, H)}')
overlay = Image.open(args.overlay).convert('L')
if overlay.size != (W, H):
    raise SystemExit(f'overlay is {overlay.size}, expected {(W, H)}')
splash = ImageChops.darker(stock, overlay)
(out / 'boot-splash.raw').write_bytes(splash.tobytes())

sheet = Image.open(args.dots).convert('L')
if sheet.size != (FRAME_W * FRAMES, FRAME_H):
    raise SystemExit(f'dots sheet is {sheet.size}, expected {(FRAME_W * FRAMES, FRAME_H)}')
raw = bytearray()
for i in range(FRAMES):
    strip = sheet.crop((i * FRAME_W, 0, (i + 1) * FRAME_W, FRAME_H))
    raw += strip.tobytes()
(out / 'boot-dots.raw').write_bytes(bytes(raw))
if args.preview_out:
    splash.save(args.preview_out)
print(f'wrote {out / "boot-splash.raw"} ({W*H} bytes)')
print(f'wrote {out / "boot-dots.raw"} ({FRAME_W*FRAME_H*FRAMES} bytes)')
