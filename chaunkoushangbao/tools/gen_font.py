"""Generate 1-bpp ASCII bitmap fonts for the ILI9341 UI.

Run from the project root:
    python tools/gen_font.py

It writes Core/Inc/font.h, Core/Src/font.c and a preview PNG
(tools/font_preview.png) rendered from the generated bitmaps.
"""
import os
from PIL import Image, ImageDraw, ImageFont

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
FIRST, LAST = 32, 126
CHARS = [chr(c) for c in range(FIRST, LAST + 1)]

FONT_CANDIDATES = [
    r"C:\Windows\Fonts\consola.ttf",
    r"C:\Windows\Fonts\lucon.ttf",
    r"C:\Windows\Fonts\cour.ttf",
    r"C:\Windows\Fonts\arial.ttf",
]
FONT_PATH = next((p for p in FONT_CANDIDATES if os.path.exists(p)), None)
if FONT_PATH is None:
    raise SystemExit("no usable TrueType font found")


def raster(w, h, px_size):
    """Render printable ASCII into w*h cells with a common baseline."""
    S = 4
    big = ImageFont.truetype(FONT_PATH, px_size * S)
    baseline = int(h * S * 0.80)
    bpr = (w + 7) // 8
    glyphs = []
    for ch in CHARS:
        img = Image.new("L", (w * S, h * S), 0)
        ImageDraw.Draw(img).text((0, baseline), ch, font=big, fill=255, anchor="ls")
        small = img.resize((w, h), Image.LANCZOS)
        rows = []
        for y in range(h):
            vals = [0] * bpr
            for x in range(w):
                if small.getpixel((x, y)) >= 96:
                    vals[x // 8] |= 1 << (7 - (x % 8))
            rows.append(vals)
        glyphs.append(rows)
    return glyphs


def font_c(w, h, name, glyphs):
    rows = ["  " + ", ".join("0x%02X" % b for row in g for b in row) + "," for g in glyphs]
    return (
        "static const uint8_t %s_data[] = {\n%s\n};\n"
        "const LcdFont %s = {%d, %d, %s_data};\n"
        % (name, "\n".join(rows), name, w, h, name)
    )


def build_preview(specs, path):
    scale = 3
    pad = 6
    width = 20 + max(len(s) * w for (w, h, _, _, s, _) in specs) * scale
    height = pad + sum((h + pad) * scale for (_, h, _, _, _, _) in specs)
    img = Image.new("RGB", (width, height), (255, 255, 255))
    d = ImageDraw.Draw(img)
    y = pad
    for (w, h, _, _, sample, glyphs) in specs:
        x = 4
        for ch in sample:
            rows = glyphs[ord(ch) - FIRST]
            for yy in range(h):
                for xx in range(w):
                    if (rows[yy][xx // 8] >> (7 - (xx % 8))) & 1:
                        d.rectangle([x + xx * scale, y + yy * scale,
                                     x + xx * scale + scale - 1,
                                     y + yy * scale + scale - 1], fill=(0, 0, 0))
            x += w * scale
        y += (h + pad) * scale
    img.save(path)


def main():
    specs = []
    for (w, h, px, name, sample) in [
        (8, 16, 15, "font8x16", "09:41:33 DHT11 OK"),
        (12, 24, 22, "font12x24", "TEMP 25.3 C"),
        (16, 32, 30, "font16x32", "09:41:33"),
    ]:
        glyphs = raster(w, h, px)
        specs.append((w, h, px, name, sample, glyphs))

    header = (
        '#ifndef __FONT_H\n#define __FONT_H\n\n#include "bsp_lcd.h"\n\n'
        'extern const LcdFont font8x16;\nextern const LcdFont font16x32;\n'
        'extern const LcdFont font12x24;\n\n#endif\n'
    )
    body = ['#include "bsp_lcd.h"\n\n']
    for (w, h, _, name, _, glyphs) in specs:
        body.append(font_c(w, h, name, glyphs))

    with open(os.path.join(ROOT, "Core", "Inc", "font.h"), "w",
              encoding="utf-8", newline="\n") as f:
        f.write(header)
    with open(os.path.join(ROOT, "Core", "Src", "font.c"), "w",
              encoding="utf-8", newline="\n") as f:
        f.write("".join(body))
    build_preview(specs, os.path.join(ROOT, "tools", "font_preview.png"))
    print("font.h / font.c written, using", FONT_PATH)


if __name__ == "__main__":
    main()
