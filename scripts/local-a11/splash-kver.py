#!/usr/bin/env python3
"""Redraw the boot splash subtitle ("Android 11 · Linux <release>") for the kernel being packed.

usage: splash-kver.py <in boot-splash.raw> <out .raw> <kernel.release> <Roboto-Regular.ttf>
"""
import re
import sys

from PIL import Image, ImageDraw, ImageFont

W, H = 1072, 1448
# Measured on probe/boot-splash.raw: the old subtitle's ink spans y 548..566,
# x 356..715 at Roboto Regular 25 px. The band between the AOSP wordmark
# (ends y 523) and the dots (start y 591) holds nothing else.
BAND = (0, 536, W, 579)
CENTER_X, INK_TOP, SIZE = 535.5, 548, 25

src, dst, release_file, font_path = sys.argv[1:5]
release = open(release_file).read().strip()
# CONFIG_LOCALVERSION_AUTO's -g<sha> is noise on a boot screen.
release = re.sub(r'-g[0-9a-f]{7,}', '', release)
text = f'Android 11 \u00b7 Linux {release}'

raw = open(src, 'rb').read()
if len(raw) != W * H:
    sys.exit(f'{src}: {len(raw)} bytes, not {W}x{H}')
im = Image.frombytes('L', (W, H), raw)
d = ImageDraw.Draw(im)
d.rectangle((BAND[0], BAND[1], BAND[2] - 1, BAND[3] - 1), fill=255)
font = ImageFont.truetype(font_path, SIZE)
l, t, r, _ = font.getbbox(text)
d.text((round(CENTER_X - (r - l) / 2 - l), INK_TOP - t), text, font=font, fill=0)
open(dst, 'wb').write(im.tobytes())
print(f'splash subtitle: {text}')
