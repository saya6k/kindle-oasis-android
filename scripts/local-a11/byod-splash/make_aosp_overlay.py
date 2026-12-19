#!/usr/bin/env python3
"""Build our own AOSP boot overlay artwork (BYOD splash patch; no stock artwork or Android robot)."""
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont
import PIL.ImageChops as Chops
import argparse, math

W, H = 1072, 1448
CX = 536
TITLE = 'AOSP'
TITLE_SIZE = 52
TITLE_TRACK = 4
TITLE_CY = 495
SUBTITLE_SIZE = 24
SUBTITLE_TRACK = 0.5
SUBTITLE_CY = 558
DOT_CY = 600
N = 5
R = 9
STEP = 28
DOT_CX = [CX + (i - (N - 1) / 2) * STEP for i in range(N)]
GEAR_R_OUT = 28
GEAR_R_ROOT = 21
GEAR_TOOTH_W = 10
GEAR_HOLE = 10
GEAR_GAP = 18
X0, Y0 = 464, DOT_CY - 14
SW, SH = 144, 28
SS = 4

ap = argparse.ArgumentParser()
ap.add_argument('--stock-splash', required=True)
ap.add_argument('--font-title', required=True)
ap.add_argument('--font-regular', required=True)
ap.add_argument('--out-dir', default='/tmp/splash_out')
ap.add_argument('--android-version', default='Android 11')
ap.add_argument('--kernel-version', default='Linux 4.9.337-duet+')
ap.add_argument('--preview-dir', default='/tmp/splash_out')
args = ap.parse_args()

out = Path(args.out_dir)
out.mkdir(parents=True, exist_ok=True)
prev = Path(args.preview_dir)
prev.mkdir(parents=True, exist_ok=True)

def render_mask(fn, threshold=False):
    layer = Image.new('L', (W * SS, H * SS), 255)
    d = ImageDraw.Draw(layer)
    fn(d, SS)
    layer = layer.resize((W, H), Image.LANCZOS)
    if threshold:
        layer = layer.point(lambda v: 0 if v < 160 else 255)
    return layer

def draw_text_run(d, text, font, tracking, cx, cy, s):
    widths = [font.getlength(ch) for ch in text]
    total = sum(widths) + tracking * s * (len(text) - 1)
    ref = font.getbbox('AOSP')
    y = cy * s - (ref[1] + ref[3]) / 2
    x = cx * s - total / 2
    for ch, adv in zip(text, widths):
        d.text((x, y), ch, font=font, fill=0)
        x += adv + tracking * s
    return total

def gear_polygon(cx, cy, s):
    pts = []
    teeth = 8
    for k in range(teeth):
        a = 2 * math.pi * k / teeth
        # tooth rectangle in local coordinates, rotated and translated
        tx0, tx1 = (GEAR_R_ROOT - 4), GEAR_R_OUT
        ty0, ty1 = -GEAR_TOOTH_W / 2, GEAR_TOOTH_W / 2
        corners = [(tx0, ty0), (tx1, ty0), (tx1, ty1), (tx0, ty1)]
        block = []
        ca, sa = math.cos(a), math.sin(a)
        for x, y in corners:
            rx = x * ca - y * sa
            ry = x * sa + y * ca
            block.append(((cx + rx) * s, (cy + ry) * s))
        pts.append(block)
    return pts

def draw_gear(d, cx, cy, s):
    for block in gear_polygon(cx, cy, s):
        d.polygon(block, fill=0)
    r = GEAR_R_ROOT * s
    d.ellipse([cx * s - r, cy * s - r, cx * s + r, cy * s + r], fill=0)
    r = GEAR_HOLE * s
    d.ellipse([cx * s - r, cy * s - r, cx * s + r, cy * s + r], fill=255)

def draw_circle(d, cx, cy, r, filled, s):
    box = [(cx - r) * s, (cy - r) * s, (cx + r) * s, (cy + r) * s]
    if filled:
        d.ellipse(box, fill=0)
    else:
        d.ellipse(box, outline=0, width=2 * s)

light_path = args.font_title
subtitle = args.android_version + ' · ' + args.kernel_version
regular_path = args.font_regular
# Measure title to center the gear + title row.
f_title_small = ImageFont.truetype(light_path, TITLE_SIZE, index=0) if light_path.endswith('.ttc') else ImageFont.truetype(light_path, TITLE_SIZE)
scratch = ImageDraw.Draw(Image.new('L', (10, 10), 255))
title_width = sum(scratch.textlength(ch, font=f_title_small) for ch in TITLE) + TITLE_TRACK * (len(TITLE) - 1)
icon_w = GEAR_R_OUT * 2
row_width = icon_w + GEAR_GAP + title_width
icon_cx = CX - row_width / 2 + icon_w / 2
title_cx = CX + row_width / 2 - title_width / 2

def draw_static(d, s):
    f_title = ImageFont.truetype(light_path, TITLE_SIZE * s, index=0) if light_path.endswith('.ttc') else ImageFont.truetype(light_path, TITLE_SIZE * s)
    f_kernel = ImageFont.truetype(regular_path, SUBTITLE_SIZE * s, index=0) if regular_path.endswith('.ttc') else ImageFont.truetype(regular_path, SUBTITLE_SIZE * s)
    draw_gear(d, icon_cx, TITLE_CY, s)
    draw_text_run(d, TITLE, f_title, TITLE_TRACK, title_cx, TITLE_CY, s)
    draw_text_run(d, subtitle, f_kernel, SUBTITLE_TRACK, CX, SUBTITLE_CY, s)

text_mask = render_mask(draw_static)
gear_mask = render_mask(lambda d, s: draw_gear(d, icon_cx, TITLE_CY, s), threshold=True)
# Restore the inner hole of the gear by drawing it in white over the gear mask.
# (render_mask threshold of draw_gear would keep the white hole because it is 255.)
circles_base = render_mask(lambda d, s: [draw_circle(d, x, DOT_CY, R, False, s) for x in DOT_CX], threshold=True)
overlay = Chops.darker(Chops.darker(text_mask, gear_mask), circles_base)
overlay.save(out / 'aosp-boot-overlay.png')

# Animated dot strip: 5 frames laid out horizontally (144x28 each).
sheet = Image.new('L', (SW * N, SH), 255)
for active in range(N):
    def draw_frame(d, s, active=active):
        for i, x in enumerate(DOT_CX):
            draw_circle(d, x, DOT_CY, R, i == active, s)
    full = render_mask(draw_frame, threshold=True)
    strip = full.crop((X0, Y0, X0 + SW, Y0 + SH))
    sheet.paste(strip, (active * SW, 0))
sheet.save(out / 'aosp-boot-dots.png')

# Dev previews only (composited over the developer's stock splash; not part of the BYOD patch).
stock = Image.open(args.stock_splash).convert('L')
assert stock.size == (W, H)
base_preview = Chops.darker(stock, overlay)
base_preview.save(prev / 'preview-base.png')
for active in range(N):
    fr = base_preview.copy()
    strip = sheet.crop((active * SW, 0, (active + 1) * SW, SH))
    fr.paste(strip, (X0, Y0))
    fr.save(prev / f'preview-anim-{active + 1}.png')
base_preview.crop((0, 380, W, 700)).save(prev / 'preview-band-base.png')
Image.open(prev / 'preview-anim-3.png').crop((0, 380, W, 700)).save(prev / 'preview-band-anim3.png')
print('row_width', row_width, 'title_cx', title_cx, 'icon_cx', icon_cx)
print('overlay bytes', (out / 'aosp-boot-overlay.png').stat().st_size, 'dots sheet', (out / 'aosp-boot-dots.png').stat().st_size)
