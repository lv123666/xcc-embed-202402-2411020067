# -*- coding: utf-8 -*-
"""把 demo_blink400.log 画成一张单行 PF6 波形图（演示用，Pillow 绘制）。

采样来自 OpenOCD 读 GPIOF->ODR（bit6 = PF6），采样间隔约 31 ms。
"""
import io
import os
import re

from PIL import Image, ImageDraw, ImageFont

BASE = os.path.dirname(os.path.abspath(__file__))
LOG = os.path.join(BASE, "demo_blink400.log")
OUT = os.path.join(BASE, "figures", "demo_blink_live.png")
FONT = "C:/Windows/Fonts/msyh.ttc"


def font(size):
    return ImageFont.truetype(FONT, size)


def parse(path):
    rows = []
    for line in io.open(path, encoding="utf-8", errors="replace"):
        line = line.strip()
        if not line.startswith("S "):
            continue
        parts = line[2:].split()
        if len(parts) < 3:
            continue
        try:
            t = int(parts[0])
            odr = int(parts[1], 16) if not parts[1].startswith("0x") else int(parts[1], 16)
            ms = int(parts[2], 16) if not parts[2].startswith("0x") else int(parts[2], 16)
        except ValueError:
            continue
        rows.append((t, (odr >> 6) & 1, ms))
    return rows


def main():
    rows = parse(LOG)
    if not rows:
        raise SystemExit("no samples in " + LOG)
    tmax = rows[-1][0]

    W, H = 1500, 520
    LEFT, RIGHT = 200, 1440
    TOP, ROW_H = 120, 150
    img = Image.new("RGB", (W, H), (255, 255, 255))
    d = ImageDraw.Draw(img)

    def x_of(t):
        return LEFT + (RIGHT - LEFT) * t / tmax

    d.text((40, 28), "图4 实板运行中 SWD 抓到的 PF6（上电直接闪烁版，400 ms 完整周期）", font=font(24), fill=(25, 25, 25))
    d.text((40, 62), "采样：OpenOCD 读 GPIOF->ODR(0x40021414) bit6，约 31 ms 一点；纵轴仅示意高低电平", font=font(15), fill=(110, 110, 110))

    # grid
    for s in range(0, int(tmax / 1000) + 1):
        x = x_of(s * 1000)
        d.line([(x, TOP - 10), (x, TOP + ROW_H + 30)], fill=(235, 235, 235), width=1)
        d.text((x - 14, TOP + ROW_H + 40), "%d s" % s, font=font(14), fill=(120, 120, 120))

    y_hi = TOP
    y_lo = TOP + ROW_H

    # step waveform
    pts = [(x_of(rows[0][0]), y_hi if rows[0][1] else y_lo)]
    for i in range(1, len(rows)):
        if rows[i][1] != rows[i - 1][1]:
            pts.append((x_of(rows[i][0]), y_hi if rows[i - 1][1] else y_lo))
            pts.append((x_of(rows[i][0]), y_hi if rows[i][1] else y_lo))
    pts.append((x_of(rows[-1][0]), y_hi if rows[-1][1] else y_lo))
    d.line(pts, fill=(20, 110, 190), width=2)

    d.text((40, TOP - 22), "PF6 电平", font=font(16), fill=(20, 110, 190))
    d.text((46, TOP + 6), "高\n=灭", font=font(15), fill=(120, 120, 120), spacing=4)
    d.text((46, TOP + ROW_H - 40), "低\n=亮", font=font(15), fill=(120, 120, 120), spacing=4)

    # stats box
    edges = [r[0] for i, r in enumerate(rows) if i and r[1] != rows[i - 1][1]]
    toggles = [edges[i] - edges[i - 1] for i in range(1, len(edges))]
    mean_t = sum(toggles) / len(toggles) if toggles else 0
    ms_delta = rows[-1][2] - rows[0][2]
    tick_rate = ms_delta * 1000.0 / (rows[-1][0] - rows[0][0]) if tmax else 0

    bx, by = 40, 400
    d.rectangle([bx, by, bx + 1180, by + 104], outline=(210, 210, 210), width=1)
    d.text((bx + 14, by + 12), "实测：翻转间隔均值 %.1f ms（n=%d），完整周期 %.1f ms；app_ms %.1f 次/s（1 ms 节拍）"
           % (mean_t, len(toggles), 2 * mean_t, tick_rate), font=font(16), fill=(30, 30, 30))
    d.text((bx + 14, by + 42), "对应报告表 M1（翻转 199.8 / 完整 399.6 ms）；这是运行中即时抓的一段，8 s 内共 %d 个边沿"
           % len(edges), font=font(15), fill=(90, 90, 90))
    d.text((bx + 14, by + 72), "说明：采样间隔约 31 ms、边沿有 ±30 ms 量化误差，均值可信、单次间隔会跳；不是示波器波形。",
           font=font(14), fill=(130, 130, 130))

    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    img.save(OUT)
    print("written", OUT)


if __name__ == "__main__":
    main()
