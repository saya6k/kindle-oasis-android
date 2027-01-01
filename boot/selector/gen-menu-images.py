#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
"""Generate the two 1072x1448 8-bit boot selector menu images + previews."""
import argparse
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont

W, H = 1072, 1448
MID = W // 2
BG = 0xF2
BLACK = 0x10
WHITE = 0xFF
GRAY = 0x55


def font(path, size):
    return ImageFont.truetype(str(path), size)


def center(draw, y, text, fnt, fill, x=MID):
    draw.text((x, y), text, font=fnt, fill=fill, anchor="mm")


def render(highlight, fonts):
    img = Image.new("L", (W, H), BG)
    d = ImageDraw.Draw(img)
    center(d, 118, "Boot Selector", fonts["title"], BLACK)
    center(d, 198, "부팅할 시스템을 선택하세요", fonts["sub"], GRAY)
    d.line((80, 250, W - 80, 250), fill=0x99, width=2)

    cards = [
        ("android17", 32, 300, 468, 870, "Android 17", "기본 · 추천"),
        ("kindleos", 572, 300, 468, 870, "KindleOS", "Linux 6.12"),
    ]
    for key, x, y, w, h, title, sub in cards:
        hi = key == highlight
        fill = BLACK if hi else WHITE
        fg = WHITE if hi else BLACK
        outline = BLACK if hi else 0x66
        d.rounded_rectangle((x, y, x + w, y + h), radius=28,
                            fill=fill, outline=outline, width=6)
        cx = x + w // 2
        if key == "android17":
            center(d, y + 250, "Android", fonts["card_big"], fg, cx)
            center(d, y + 390, "17", fonts["huge"], fg, cx)
        else:
            center(d, y + 300, "KindleOS", fonts["card_os"], fg, cx)
        center(d, y + 560, sub, fonts["card_sub"], fg, cx)
        label = "선택됨" if hi else "눌러서 선택"
        d.rounded_rectangle((x + 100, y + 700, x + w - 100, y + 780),
                            radius=18,
                            fill=WHITE if hi else 0xE2,
                            outline=fg if hi else 0x99, width=3)
        center(d, y + 740, label, fonts["badge"], BLACK if hi else GRAY, cx)

    center(d, 1240, "화면을 눌러 선택", fonts["guide"], BLACK)
    center(d, 1300, "5초 후 자동 부팅", fonts["guide_small"], GRAY)
    d.line((120, 1360, W - 120, 1360), fill=0x99, width=2)
    center(d, 1400, "왼쪽: Android 17   ·   오른쪽: KindleOS",
           fonts["foot"], GRAY)
    return img


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--roboto", required=True)
    ap.add_argument("--korean", required=True)
    ap.add_argument("--outdir", required=True)
    args = ap.parse_args()
    out = Path(args.outdir)
    out.mkdir(parents=True, exist_ok=True)
    fonts = {
        "title": font(args.roboto, 76),
        "sub": font(args.korean, 34),
        "card_big": font(args.roboto, 76),
        "huge": font(args.roboto, 138),
        "card_os": font(args.roboto, 68),
        "card_sub": font(args.korean, 32),
        "badge": font(args.korean, 32),
        "guide": font(args.korean, 42),
        "guide_small": font(args.korean, 34),
        "foot": font(args.korean, 30),
    }
    for key, name in (("android17", "menu-android17"),
                      ("kindleos", "menu-kindleos")):
        img = render(key, fonts)
        raw = out / f"{name}.raw"
        raw.write_bytes(img.tobytes())
        img.save(out / f"{name}.png")
        assert raw.stat().st_size == W * H, raw.stat().st_size
        print(f"{raw.name}: {raw.stat().st_size} bytes")


if __name__ == "__main__":
    main()
