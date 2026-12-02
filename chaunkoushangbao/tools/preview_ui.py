#!/usr/bin/env python3
"""Render a 320x240 mock-up of the LCD layout from the real font.c data.

This is a layout self-check, not a photo of the board.  Run:
    python tools/preview_ui.py
and open tools/ui_preview.png.
"""

import re
from pathlib import Path

from PIL import Image, ImageDraw

ROOT = Path(__file__).resolve().parent.parent
SRC = (ROOT / "Core" / "Src" / "font.c").read_text(encoding="utf-8")

FONTS = {
    "font8x16": (8, 16),
    "font12x24": (12, 24),
    "font16x32": (16, 32),
}

W, H = 320, 240
WHITE = (255, 255, 255)
BLACK = (0, 0, 0)
BLUE = (0, 0, 255)


def load_font(name: str):
    w, h = FONTS[name]
    match = re.search(
        rf"static const uint8_t {name}_data\[\] = \{{(.*?)\}};",
        SRC,
        re.S,
    )
    if not match:
        raise SystemExit(f"{name}_data not found in font.c")
    raw = bytes(int(v, 16) for v in re.findall(r"0x([0-9A-Fa-f]{2})", match.group(1)))
    return w, h, raw


def glyph(font, ch: str):
    w, h, raw = font
    bpr = (w + 7) // 8
    idx = ord(ch) - 32
    start = idx * h * bpr
    return raw[start:start + h * bpr], bpr


def draw_text(draw, font, x, y, text, fg, bg):
    w, h, _ = font
    for n, ch in enumerate(text):
        bits, bpr = glyph(font, ch)
        for row in range(h):
            for bit in range(w):
                on = (bits[row * bpr + bit // 8] >> (7 - bit % 8)) & 1
                px = x + n * w + bit
                py = y + row
                if 0 <= px < W and 0 <= py < H:
                    draw.point((px, py), fill=fg if on else bg)


def centered(font, text):
    w, _, _ = font
    return max(0, (W - len(text) * w) // 2)


def main():
    fonts = {name: load_font(name) for name in FONTS}

    img = Image.new("RGB", (W, H), WHITE)
    draw = ImageDraw.Draw(img)
    draw.rectangle([0, 120, W - 1, H - 1], fill=BLUE)

    draw_text(draw, fonts["font8x16"], centered(fonts["font8x16"], "DHT11 CLOCK"),
              24, "DHT11 CLOCK", BLACK, WHITE)
    draw_text(draw, fonts["font16x32"], 80, 64, "09:41:33", BLACK, WHITE)
    draw_text(draw, fonts["font8x16"],
              centered(fonts["font8x16"], "2026-11-28 Saturday"),
              100, "2026-11-28 Saturday", BLACK, WHITE)
    draw_text(draw, fonts["font12x24"], 16, 120, "TEMP  25.3 C", WHITE, BLUE)
    draw_text(draw, fonts["font12x24"], 16, 144, "HUM  60.0 %", WHITE, BLUE)
    draw_text(draw, fonts["font8x16"], centered(fonts["font8x16"], "OK"),
              208, "OK", WHITE, BLUE)

    out = ROOT / "tools" / "ui_preview.png"
    img.resize((W * 2, H * 2), Image.NEAREST).save(out)
    print(f"wrote {out}")


if __name__ == "__main__":
    main()
