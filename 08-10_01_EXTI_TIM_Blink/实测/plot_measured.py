# -*- coding: utf-8 -*-
"""把 OpenOCD/SWD 实测日志画成 PF6 波形对比图（真实采样，非仿真）。

输入：实测/m1_blink400_arr999.log、m3_base_blink1000_arr999.log、
      m2_blink1000_arr1999.log、m5_arr1999_tick2_blink400.log
输出：实测/figures/measured_pf6_waveforms.png
"""
import os
import re
import statistics

from PIL import Image, ImageDraw, ImageFont

BASE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(BASE, "figures")
os.makedirs(OUT, exist_ok=True)
FONT = "C:\\Windows\\Fonts\\msyh.ttc"


def font(size):
    return ImageFont.truetype(FONT, size)


def load(path):
    rows = []
    with open(path, encoding="utf-8", errors="replace") as f:
        for line in f:
            m = re.match(r"^S (\d+) ([0-9a-fA-F]+) ([0-9a-fA-F]+)", line.strip())
            if m:
                rows.append((int(m.group(1)), int(m.group(2), 16), int(m.group(3), 16)))
    return rows


def stats(rows, bit=6):
    lev = [(t, 1 if (odr >> bit) & 1 else 0) for t, odr, ms in rows]
    edges = [lev[i][0] for i in range(1, len(lev)) if lev[i][1] != lev[i - 1][1]]
    iv = [edges[i] - edges[i - 1] for i in range(1, len(edges))]
    return lev, iv


LEFT, RIGHT = 340, 1440
ROW_H, GAP = 104, 40
TOP = 88
TMAX = 10000


def x_of(t):
    return LEFT + (RIGHT - LEFT) * t / TMAX


def main():
    cases = [
        ("m1_blink400_arr999.log", "最终版本：完整周期 ~400 ms",
         "ARR=999，APP_TICK_MS=1", (30, 90, 180)),
        ("m3_base_blink1000_arr999.log", "基础版本：完整周期 ~1000 ms",
         "ARR=999，APP_TICK_MS=1", (150, 60, 30)),
        ("m2_blink1000_arr1999.log", "ARR=1999、未补偿：翻转 ~1000 ms",
         "APP_TICK_MS=1，完整 ~2000 ms", (120, 90, 0)),
        ("m5_arr1999_tick2_blink400.log", "ARR=1999 + TICK=2：完整 ~400 ms",
         "补偿后同一 400 ms 目标", (20, 130, 90)),
    ]

    loaded = []
    for fn, t1, t2, color in cases:
        p = os.path.join(BASE, fn)
        if not os.path.exists(p):
            print("missing", p)
            return
        rows = load(p)
        lev, iv = stats(rows)
        loaded.append((fn, t1, t2, color, lev, iv))

    height = TOP + len(loaded) * (ROW_H + GAP) + 90
    img = Image.new("RGB", (1500, height), (255, 255, 255))
    d = ImageDraw.Draw(img)
    d.text((14, 14), "图 3  SWD 实测 PF6 波形（OpenOCD 读 GPIOF->ODR，采样间隔约 31 ms）",
           font=font(22), fill=(20, 20, 20))

    y_bottom = TOP + len(loaded) * (ROW_H + GAP) - GAP
    for t in range(0, TMAX + 1, 1000):
        xx = x_of(t)
        d.line([(xx, TOP - 8), (xx, y_bottom + 8)], fill=(238, 238, 238), width=1)
        d.text((xx - 16, y_bottom + 16), f"{t}", font=font(15), fill=(90, 90, 90))
    d.text((RIGHT - 60, y_bottom + 38), "t / ms", font=font(15), fill=(90, 90, 90))

    y = TOP
    for fn, t1, t2, color, lev, iv in loaded:
        y_hi, y_lo = y, y + ROW_H
        pts = [(x_of(lev[0][0]), y_hi if lev[0][1] else y_lo)]
        for i in range(1, len(lev)):
            if lev[i][1] != lev[i - 1][1]:
                pts.append((x_of(lev[i][0]), y_hi if lev[i - 1][1] else y_lo))
                pts.append((x_of(lev[i][0]), y_hi if lev[i][1] else y_lo))
        pts.append((x_of(lev[-1][0]), y_hi if lev[-1][1] else y_lo))
        d.line(pts, fill=color, width=2)

        mean_toggle = statistics.mean(iv) if len(iv) > 1 else 0.0
        stat = (f"实测翻转 {mean_toggle:.1f} ms，完整 {2*mean_toggle:.1f} ms"
                if iv else "无翻转：PF6 恒低（LED 常亮）")
        lines = [t1, t2, stat]
        for i, txt in enumerate(lines):
            d.text((12, y + 2 + i * 24), txt, font=font(16), fill=(35, 35, 35))

        right_txt = f"{len(lev)} 点 / {lev[-1][0]/1000:.1f} s"
        tw = d.textlength(right_txt, font=font(14))
        if y + ROW_H + GAP < y_bottom - 10:
            d.text((RIGHT - 10 - tw, y - 20), right_txt, font=font(14), fill=(150, 150, 150))
        if y + ROW_H + GAP < y_bottom:
            d.line([(10, y + ROW_H + GAP - 14), (RIGHT + 20, y + ROW_H + GAP - 14)],
                   fill=(228, 228, 228), width=1)
        y += ROW_H + GAP

    d.text((12, height - 30),
           "说明：波形由调试器周期读 PF6 输出寄存器得到，时间戳取自 OpenOCD 的 TCL 时钟；"
           "采样分辨率约 31 ms，边沿位置有 ±30 ms 量化误差。",
           font=font(15), fill=(95, 95, 95))

    out = os.path.join(OUT, "measured_pf6_waveforms.png")
    img.save(out)
    print("written", out)
    for fn, t1, t2, color, lev, iv in loaded:
        if iv:
            print(f"{fn}: toggle mean={statistics.mean(iv):.1f} ms, n={len(iv)}")
        else:
            print(f"{fn}: no toggle")


if __name__ == "__main__":
    main()
