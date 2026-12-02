# -*- coding: utf-8 -*-
"""
用时序图把仿真结果画出来（Pillow 绘制，不依赖 matplotlib）。

图1：消抖/模式切换时序——K1 电平、候选边沿标志、模式、LED 状态、PF6 引脚电压
图2：三种参数下的 LED 波形对比（基础 1 s / ARR=1999 未补偿 / 最终 400 ms）
"""

import os
import sys

from PIL import Image, ImageDraw, ImageFont

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from app_sim import App, Key  # noqa: E402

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


def run_trace(cfg, presses, duration_ms):
    app = App(**cfg)
    key = Key(presses, bounce=True)
    prev = False
    trace = {"key": [], "flag": [], "mode": [], "led": [], "pin": []}
    for t in range(duration_ms):
        level = key.pressed(t)
        app.real_ms = t
        if level and not prev:
            app.on_exti_falling()
        prev = level
        if t > 0 and t % app.real_tick_ms == 0:
            app.on_tim6_update()
        flag_event = app.key_edge     # 主循环取走之前的状态：这一毫秒内是否发生过候选边沿
        app.task(level)
        trace["key"].append(1 if level else 0)
        trace["flag"].append(1 if flag_event else 0)
        trace["mode"].append(app.mode)
        trace["led"].append(app.led_on)
        trace["pin"].append(0 if app.led_on else 1)
    trace["mode_changes"] = [t for t, _ in app.mode_changes]
    return trace


class Chart:
    def __init__(self, width, height, t_max, left=180, right=40, top=70, bottom=60):
        self.img = Image.new("RGB", (width, height), "white")
        self.d = ImageDraw.Draw(self.img)
        self.left, self.right = left, width - right
        self.t_max = t_max
        self.top, self.bottom = top, height - bottom

    def x(self, t):
        return self.left + (t / self.t_max) * (self.right - self.left)

    def draw_time_grid(self, step_ms=200, height_span=None):
        f = font(15)
        for t in range(0, self.t_max + 1, step_ms):
            x = self.x(t)
            self.d.line([(x, self.top - 6), (x, self.bottom + 6)], fill=(228, 228, 228), width=1)
            self.d.text((x - 14, self.bottom + 10), f"{t}", font=f, fill=(90, 90, 90))
        self.d.text((self.right - 60, self.bottom + 32), "t / ms", font=f, fill=(60, 60, 60))

    def draw_row_label(self, text, y):
        self.d.text((8, y - 12), text, font=font(16), fill=(30, 30, 30))

    def draw_digital(self, values, y, height, color, label=None, invert=False):
        y_hi = y
        y_lo = y + height

        def yy(v):
            return y_hi if v else y_lo

        pts = [(self.x(0), yy(values[0]))]
        for t in range(1, len(values)):
            if values[t] != values[t - 1]:
                pts.append((self.x(t), yy(values[t - 1])))
                pts.append((self.x(t), yy(values[t])))
        pts.append((self.x(len(values) - 1), yy(values[-1])))
        self.d.line(pts, fill=color, width=2)
        if label:
            self.d.text((self.left + 6, y_hi - 20), label, font=font(14), fill=color)

    def draw_band(self, values, y, height, color_a, color_b, labels):
        """0/1 状态带（模式）"""
        run_start = 0
        for t in range(1, len(values) + 1):
            if t == len(values) or values[t] != values[run_start]:
                x0, x1 = self.x(run_start), self.x(t)
                col = color_a if values[run_start] == 0 else color_b
                self.d.rectangle([x0, y, x1, y + height], fill=col)
                txt = labels[values[run_start]]
                if x1 - x0 > 60:
                    self.d.text((x0 + 6, y + height // 2 - 9), txt, font=font(14), fill="white")
                run_start = t

    def save(self, path):
        self.img.save(path)
        print("written", path)


def figure1():
    t_max = 2600
    presses = [(300, 420), (1700, 1820)]
    tr = run_trace(dict(tick_ms=1, full_period_ms=1000), presses, t_max)

    ch = Chart(1500, 720, t_max)
    ch.d.text((20, 18), "图1  EXTI 候选事件 + 20 ms 采样消抖 + 模式切换（基础 1 ms 节拍，仿真）",
              font=font(22), fill=(20, 20, 20))
    ch.draw_time_grid(200)

    y = 90
    ch.draw_row_label("K1 / PE0", y)
    ch.draw_digital(tr["key"], y, 34, (200, 40, 40), "低电平 = 按住")

    y += 96
    ch.draw_row_label("key_edge", y)
    ch.draw_digital(tr["flag"], y, 34, (210, 120, 0), "候选边沿标志（1 = 有未取走事件）")

    y += 96
    ch.draw_row_label("模式", y)
    ch.draw_band(tr["mode"], y, 34, (110, 170, 230), (40, 160, 90), {0: "常亮", 1: "闪烁"})

    y += 96
    ch.draw_row_label("LED 逻辑", y)
    ch.draw_digital(tr["led"], y, 34, (60, 60, 200), "1 = 亮")

    y += 96
    ch.draw_row_label("PF6 电压", y)
    ch.draw_digital(tr["pin"], y, 34, (20, 130, 130), "低电平点亮（上图 1 = 高电平 3.3 V）")

    # 标注：每次确认按下的时刻（模式切换点）
    f = font(14)
    for t in tr["mode_changes"]:
        x = ch.x(t)
        ch.d.line([(x, 84), (x, ch.bottom)], fill=(120, 120, 120), width=1)

    # 标注：按下 → 连续 20 次低电平确认，约 20 ms
    x0, x1, yb = ch.x(300), ch.x(321), 150
    ch.d.line([(x0, yb), (x1, yb)], fill=(190, 40, 40), width=2)
    ch.d.line([(x0, yb - 6), (x0, yb + 6)], fill=(190, 40, 40), width=2)
    ch.d.line([(x1, yb - 6), (x1, yb + 6)], fill=(190, 40, 40), width=2)
    ch.d.text((x1 + 8, yb - 8), "按下后连续 20 次低电平 ≈ 20 ms", font=font(13), fill=(190, 40, 40))

    ch.d.text((ch.left + 6, ch.bottom + 34),
              "竖线 = 连续 20 次低电平确认按下、切换模式的时刻；闪烁段内 LED 每 500 ms 翻转一次，完整周期 1 s",
              font=f, fill=(80, 80, 80))
    ch.save(os.path.join(FIG, "sim_fig1_debounce_mode.png"))


def figure2():
    t_max = 2200
    presses = [(150, 260)]

    base = run_trace(dict(tick_ms=1, real_tick_ms=1, full_period_ms=1000), presses, t_max)
    arr = run_trace(dict(tick_ms=1, real_tick_ms=2, full_period_ms=1000), presses, t_max)
    final = run_trace(dict(tick_ms=1, real_tick_ms=1, full_period_ms=400), presses, t_max)

    ch = Chart(1500, 520, t_max)
    ch.d.text((20, 18), "图2  参数修改对 LED 波形的影响（同一时间轴，仿真）",
              font=font(22), fill=(20, 20, 20))
    ch.draw_time_grid(200)

    rows = [
        (base, "基础：PSC=83 ARR=999\n翻转 500 ms / 周期 1 s", (40, 120, 200)),
        (arr, "ARR=1999，APP_TICK_MS 未改\n翻转 1000 ms / 周期 2 s", (200, 90, 30)),
        (final, "最终：ARR=999，完整周期 400 ms\n翻转 200 ms / 周期 400 ms", (30, 150, 90)),
    ]
    y = 86
    for tr, label, color in rows:
        ch.d.multiline_text((8, y - 4), label, font=font(15), fill=color, spacing=4)
        ch.draw_row_label("", y)
        ch.draw_digital(tr["pin"], y + 26, 30, color)
        y += 130
    ch.save(os.path.join(FIG, "sim_fig2_period_compare.png"))


if __name__ == "__main__":
    figure1()
    figure2()
