# -*- coding: utf-8 -*-
"""
把实验4的仿真结果画成图（Pillow，不依赖 matplotlib）。

图1：三次按键下 CCR1 的完整轨迹（常亮 800 -> 闪烁 0/800 -> 呼吸 0..800 -> 常亮）
图2：呼吸灯 5 ms/步（约 2 s）与 10 ms/步（约 4 s）对比
"""

import os
import sys

from PIL import Image, ImageDraw, ImageFont

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from app_pwm_sim import App, PWM_MAX, MODE_STEADY, MODE_BLINK, MODE_BREATHE  # noqa: E402

HERE = os.path.dirname(os.path.abspath(__file__))
FIG = os.path.join(HERE, "figures")
os.makedirs(FIG, exist_ok=True)

FONT_PATH = r"C:\Windows\Fonts\msyh.ttc"
if not os.path.exists(FONT_PATH):
    FONT_PATH = r"C:\Windows\Fonts\simhei.ttf"


def font(size):
    try:
        return ImageFont.truetype(FONT_PATH, size)
    except OSError:
        return ImageFont.load_default()


def simulate(presses, duration_ms, interval_ms=5, start_mode=MODE_STEADY,
             step=4, blink_half_ms=500):
    app = App(interval_ms=interval_ms, step=step,
              blink_half_ms=blink_half_ms, start_mode=start_mode)
    prev = False
    for t in range(duration_ms + 1):
        lv = any(start <= t < start + dur for start, dur in presses)
        if lv and not prev:
            app.on_exti()
        prev = lv
        app.task(t, lv)
    return app


class Plot:
    def __init__(self, w, h, t_max, y_max, left=110, right=40, top=90, bottom=70, y_min=0):
        self.img = Image.new("RGB", (w, h), "white")
        self.d = ImageDraw.Draw(self.img)
        self.left, self.right = left, w - right
        self.top, self.bottom = top, h - bottom
        self.t_max, self.y_max = t_max, y_max
        self.y_min = y_min

    def x(self, t):
        return self.left + (t / self.t_max) * (self.right - self.left)

    def y(self, v):
        return self.bottom - ((v - self.y_min) / (self.y_max - self.y_min)) * (self.bottom - self.top)

    def axes(self, t_step=500, y_step=200, title="", sub=""):
        d = self.d
        d.text((30, 18), title, font=font(22), fill=(20, 20, 20))
        if sub:
            d.text((30, 52), sub, font=font(15), fill=(110, 110, 110))
        for t in range(0, self.t_max + 1, t_step):
            x = self.x(t)
            d.line([(x, self.top), (x, self.bottom)], fill=(232, 232, 232), width=1)
            d.text((x - 16, self.bottom + 8), str(t), font=font(14), fill=(90, 90, 90))
        for v in range(0, self.y_max + 1, y_step):
            y = self.y(v)
            d.line([(self.left, y), (self.right, y)], fill=(238, 238, 238), width=1)
            d.text((self.left - 46, y - 9), str(v), font=font(14), fill=(90, 90, 90))
        d.line([(self.left, self.y(0)), (self.right, self.y(0))], fill=(120, 120, 120), width=2)
        d.line([(self.left, self.top), (self.left, self.bottom)], fill=(120, 120, 120), width=2)
        d.text((self.right - 54, self.bottom + 34), "t / ms", font=font(15), fill=(60, 60, 60))
        d.text((22, (self.top + self.bottom)//2), "CCR1", font=font(15), fill=(60, 60, 60))

    def curve(self, trace, color, width=2, dashed=False):
        pts = [(self.x(t), self.y(v)) for t, _, v in trace]
        if dashed:
            for i in range(0, len(pts) - 1, 8):
                self.d.line([pts[i], pts[min(i + 4, len(pts) - 1)]], fill=color, width=width)
        else:
            self.d.line(pts, fill=color, width=width)

    def band(self, t0, t1, color, label):
        self.d.rectangle([self.x(t0), self.top - 36, self.x(t1), self.top - 6],
                         fill=color, outline=color)
        self.d.text((self.x(t0) + 6, self.top - 33), label, font=font(13), fill=(255, 255, 255))

    def vline(self, t, color=(90, 90, 90)):
        x = self.x(t)
        self.d.line([(x, self.top), (x, self.bottom)], fill=color, width=1)


def fig1():
    dur = 6200
    app = simulate([(800, 120), (2600, 120), (4200, 120)], dur)
    p = Plot(1500, 780, dur, PWM_MAX, y_min=-70)
    p.axes(t_step=500, y_step=200,
           title="图1 三次按键下的 CCR1 轨迹（仿真，按一次前进一个模式）",
           sub="CCR1 = 低电平计数，800 = 全亮、0 = 全灭；竖线 = 有效按下确认时刻")

    changes = [t for t, _ in app.mode_changes]
    seg = [0] + changes + [dur]
    colors = {(0, 0): None}
    for i in range(len(seg) - 1):
        t0, t1 = seg[i], seg[i + 1]
        m = app.trace[t0][1]
        name = {MODE_STEADY: "常亮", MODE_BLINK: "闪烁", MODE_BREATHE: "呼吸"}[m]
        col = {MODE_STEADY: (100, 160, 235), MODE_BLINK: (60, 170, 90),
               MODE_BREATHE: (230, 150, 40)}[m]
        p.band(t0, t1, col, f"{name}（CCR1={'800' if m == MODE_STEADY else '0/800' if m == MODE_BLINK else '0..800'}）")

    for t in changes:
        p.vline(t, (200, 60, 60))

    p.curve(app.trace, (20, 110, 190), width=2)
    p.d.text((30, p.img.height - 30),
             "常亮段 CCR1 恒为 800；闪烁段每 500 ms 在 0/800 之间切换；"
             "呼吸段每 5 ms 变化 ±4，0↔800 往返约 2 s",
             font=font(15), fill=(80, 80, 80))
    out = os.path.join(FIG, "pwm_fig1_ccr_trace")
    p.img.save(out + ".png")
    print("written", out + ".png")


def fig2():
    dur = 8400
    a = simulate([], dur, interval_ms=5, start_mode=MODE_BREATHE)
    b = simulate([], dur, interval_ms=10, start_mode=MODE_BREATHE)

    p = Plot(1500, 620, dur, PWM_MAX, y_min=-70)
    p.axes(t_step=500, y_step=200,
           title="图2 呼吸灯参数对比：5 ms/步（约 2 s）与 10 ms/步（约 4 s）",
           sub="波形为软件写进 CCR1 的数值序列；实际亮度还取决于 LED 与 PWM 频率")

    p.curve(a.trace, (20, 120, 200), width=3)
    p.curve(b.trace, (230, 130, 30), width=3, dashed=True)

    p.d.rectangle([p.left + 6, p.top + 4, p.left + 470, p.top + 70], fill=(255, 255, 255), outline=(225, 225, 225))
    p.d.text((p.left + 14, p.top + 10), "5 ms/步：0→800 用 1000 ms，完整约 2000 ms",
             font=font(16), fill=(20, 120, 200))
    p.d.text((p.left + 14, p.top + 44), "10 ms/步：0→800 用 2000 ms，完整约 4000 ms",
             font=font(16), fill=(230, 130, 30))
    p.d.text((30, p.img.height - 30),
             "两种参数都保持 PWM 频率 10 kHz、CCR1 范围 0..800，只改主循环的更新间隔",
             font=font(15), fill=(80, 80, 80))
    out = os.path.join(FIG, "pwm_fig2_breathe_compare")
    p.img.save(out + ".png")
    print("written", out + ".png")


if __name__ == "__main__":
    fig1()
    fig2()
