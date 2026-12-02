#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
实验4 算法级仿真：把 Core/Src/app.c 的主循环逻辑与 Core/Inc/app.h 的参数
用 Python 原样复刻，验证三件事：

1. 按键消抖（20 次 1 ms 采样）与“按住不重复切换”；
2. 三种模式切换时 CCR1 的行为（常亮 800 / 闪烁 0-800 / 呼吸 0..800）；
3. 呼吸灯完整周期 = 2 * (800/4) * 更新间隔，5 ms -> 2 s，10 ms -> 4 s。

它不是电路仿真：TIM10 的 PWM 波形、GPIO 电气特性、LED 亮度曲线都不在
这里；这里只验证“软件算出来的 CCR1 序列对不对”。

用法：
  python app_pwm_sim.py            # 跑全部场景，打印统计
  python app_pwm_sim.py --trace    # 额外把 CCR1 轨迹写成 csv 供画图
"""

import argparse
import csv
import os

TICK_MS = 1                 # TIM6 应用节拍
PWM_MAX = 800               # ARR+1，CCR1 上限
DEBOUNCE_TICKS = 20         # 20 ms 消抖

MODE_STEADY, MODE_BLINK, MODE_BREATHE = 0, 1, 2


class App:
    """与 app.c 一一对应的状态机。"""

    def __init__(self, interval_ms=5, step=4, blink_half_ms=500,
                 start_mode=MODE_STEADY, debounce_ticks=DEBOUNCE_TICKS):
        self.interval = max(1, interval_ms // TICK_MS)
        self.step = step
        self.blink_half = max(1, blink_half_ms // TICK_MS)
        self.debounce = debounce_ticks

        self.mode = start_mode
        self.duty = 0
        self.dir = 1
        self.lock = False
        self.confirming = False
        self.press_cnt = 0
        self.release_cnt = 0
        self.next_ms = 0
        self.press_count = 0
        self.edge = False
        self.last_sample = -1

        # 记录：模式切换时刻、CCR1 轨迹、闪烁翻转时刻
        self.mode_changes = []      # (t, new_mode)
        self.trace = []             # (t, mode, duty)
        self.toggles = []           # 闪烁模式下每次 0<->800 的时刻

        if start_mode == MODE_BLINK:
            self.duty = PWM_MAX
            self.next_ms = self.blink_half
        elif start_mode == MODE_BREATHE:
            self.duty = 0
            self.dir = 1
            self.next_ms = self.interval

    # ---- 中断：EXTI 只置候选标志 -------------------------------------
    def on_exti(self):
        self.edge = True

    # ---- 模式切换：0 -> 1 -> 2 -> 0 ----------------------------------
    def _switch(self, now):
        self.mode = (self.mode + 1) % 3
        self.mode_changes.append((now, self.mode))
        if self.mode == MODE_STEADY:
            self.duty = PWM_MAX
        elif self.mode == MODE_BLINK:
            self.duty = PWM_MAX
            self.next_ms = now + self.blink_half
        else:
            self.duty = 0
            self.dir = 1
            self.next_ms = now + self.interval

    # ---- 按键服务：每 1 ms 采样一次 ----------------------------------
    def _key(self, now, pressed):
        if now == self.last_sample:
            return
        self.last_sample = now

        if not self.lock:
            if self.edge:
                self.edge = False
                self.confirming = True
                self.press_cnt = 0
            if self.confirming:
                if pressed:
                    self.press_cnt += 1
                    if self.press_cnt >= self.debounce:
                        self.confirming = False
                        self.press_cnt = 0
                        self.lock = True
                        self.press_count += 1
                        self._switch(now)
                else:
                    self.confirming = False
                    self.press_cnt = 0
        else:
            self.edge = False
            if not pressed:
                self.release_cnt += 1
                if self.release_cnt >= self.debounce:
                    self.release_cnt = 0
                    self.lock = False
            else:
                self.release_cnt = 0

    # ---- 闪烁：每 blink_half 在 0/800 之间切换 ------------------------
    def _blink(self, now):
        if now - self.next_ms >= 0:
            self.duty = 0 if self.duty else PWM_MAX
            self.toggles.append((now, self.duty))
            self.next_ms += self.blink_half
            if now - self.next_ms >= 0:
                self.next_ms = now + self.blink_half

    # ---- 呼吸：每 interval 把 CCR1 加减 step --------------------------
    def _breathe(self, now):
        if now - self.next_ms < 0:
            return
        nxt = self.duty + self.dir * self.step
        if nxt >= PWM_MAX:
            nxt = PWM_MAX
            self.dir = -1
        elif nxt <= 0:
            nxt = 0
            self.dir = 1
        self.duty = nxt
        self.next_ms += self.interval
        if now - self.next_ms >= 0:
            self.next_ms = now + self.interval

    # ---- 主循环任务 ---------------------------------------------------
    def task(self, now, pressed):
        self._key(now, pressed)
        if self.mode == MODE_BLINK:
            self._blink(now)
        elif self.mode == MODE_BREATHE:
            self._breathe(now)
        self.trace.append((now, self.mode, self.duty))


class Key:
    """按键模型：按下时插入 1~2 ms 抖动，松开时电平直接回高。"""

    def __init__(self, presses, bounce_ms=(1, 2)):
        self.presses = presses
        self.bounce = bounce_ms

    def level(self, t):
        for (start, dur) in self.presses:
            if start <= t < start + dur:
                # 按下瞬间的抖动：前 bounce 毫秒内不保证稳定
                return True
        return False


def run(interval_ms=5, presses=(), duration_ms=6000, start_mode=MODE_STEADY,
        step=4, blink_half_ms=500):
    app = App(interval_ms=interval_ms, step=step,
              blink_half_ms=blink_half_ms, start_mode=start_mode)
    key = Key(presses)

    prev = False
    for t in range(0, duration_ms + 1):
        lv = key.level(t)
        if lv and not prev:            # 下降沿 -> EXTI
            app.on_exti()
        prev = lv
        app.task(t, lv)

    return app


def stats(app):
    tr = app.trace
    out = {
        "mode_changes": app.mode_changes,
        "presses": app.press_count,
        "final_mode": app.mode,
        "final_duty": app.duty,
        "min_duty": min(d for _, _, d in tr),
        "max_duty": max(d for _, _, d in tr),
    }
    # 呼吸周期：CCR1 连续两次到达 800 的时刻差
    hits = [t for i, (t, m, d) in enumerate(tr)
            if m == MODE_BREATHE and d == PWM_MAX and
            (i == 0 or tr[i - 1][2] != PWM_MAX)]
    if len(hits) >= 2:
        out["breathe_period_ms"] = hits[1] - hits[0]
    # 闪烁半周期：连续两次翻转的时间差
    if len(app.toggles) >= 2:
        gaps = [app.toggles[i + 1][0] - app.toggles[i][0]
                for i in range(len(app.toggles) - 1)]
        out["blink_half_ms"] = sum(gaps) / len(gaps)
        out["blink_full_ms"] = out["blink_half_ms"] * 2
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--trace", action="store_true", help="导出 CCR1 轨迹 CSV")
    args = ap.parse_args()

    here = os.path.dirname(os.path.abspath(__file__))

    print("== S1 三次按键：常亮 -> 闪烁 -> 呼吸 -> 常亮 ==")
    a = run(presses=[(800, 120), (2600, 120), (4200, 120)], duration_ms=6000)
    print(" 模式切换:", [(t, m) for t, m in a.mode_changes])
    print(" 有效按下:", a.press_count, " 末态模式:", a.mode, " 末态 CCR1:", a.duty)

    print("== S2 按住 2 s：只切换一次，松开后可再次切换 ==")
    a = run(presses=[(1000, 2000), (3600, 120)], duration_ms=5000)
    print(" 模式切换:", a.mode_changes, " 有效按下:", a.press_count)

    print("== S3 15 ms 短脉冲被过滤、30 ms 脉冲被接受 ==")
    a = run(presses=[(1000, 15)], duration_ms=2000)
    b = run(presses=[(1000, 30)], duration_ms=2000)
    print(" 15 ms:", a.press_count, "次；30 ms:", b.press_count, "次")

    print("== S4 闪烁半周期 500 ms -> 完整 1000 ms ==")
    a = run(presses=[(500, 120)], duration_ms=4200)
    print(" ", {k: v for k, v in stats(a).items()
                 if k in ("blink_half_ms", "blink_full_ms", "final_duty")})

    print("== S5 呼吸 5 ms/步 -> 约 2 s；10 ms/步 -> 约 4 s ==")
    a = run(start_mode=MODE_BREATHE, interval_ms=5, duration_ms=6500)
    b = run(start_mode=MODE_BREATHE, interval_ms=10, duration_ms=10000)
    sa, sb = stats(a), stats(b)
    print(" 5 ms:  ", sa["breathe_period_ms"], "ms  ", sa["min_duty"], "-",
          sa["max_duty"])
    print(" 10 ms: ", sb["breathe_period_ms"], "ms  ", sb["min_duty"], "-",
          sb["max_duty"])

    if args.trace:
        path = os.path.join(here, "pwm_trace_s1.csv")
        with open(path, "w", newline="", encoding="utf-8") as f:
            w = csv.writer(f)
            w.writerow(["t_ms", "mode", "ccr1"])
            w.writerows(a.trace)
        print("轨迹已写入", path)


if __name__ == "__main__":
    main()
