# -*- coding: utf-8 -*-
"""
app.c 行为级仿真（算法验证，不是硬件实测）

目的：在没有实板/调试器的环境下，验证 Core/Src/app.c 的判定逻辑：
  1) EXTI 只记录候选边沿，主循环按“一个应用节拍”采样 PE0，连续 20 次同电平才动作；
  2) 按住不放只切换一次，20 次高电平确认释放后才允许下一次；
  3) 多个抖动边沿只合并成一个候选事件，短于消抖时间的脉冲被过滤；
  4) LED 翻转间隔 = 完整闪烁周期 / 2，用时间差判断，主循环不加延时；
  5) ARR 从 999 改成 1999 后节拍变成 2 ms：app_ms 仍每次加 1 时它不再等于真实毫秒，
     翻转间隔与消抖时间一起加倍；把 APP_TICK_MS 改成 2 可补偿。

建模方式：以“真实毫秒”为步长推进；每 real_tick_ms 产生一次 TIM6 更新中断
（app_ms++），主循环每毫秒执行一次 App_Task，按键电平由场景函数给出。
逻辑与 app.c 一一对应；真实硬件时间需用示波器/视频核对，本脚本只验证算法行为。
"""

import json
import os

HERE = os.path.dirname(os.path.abspath(__file__))


class App:
    """Core/Src/app.c 的状态机（逐条对应 C 代码）"""

    def __init__(self, tick_ms=1, real_tick_ms=None, full_period_ms=1000,
                 debounce_ms=20):
        """tick_ms      = app.h 里 APP_TICK_MS（代码“以为”的每计数毫秒数）
           real_tick_ms = 定时器实际更新周期（ARR 改过后由硬件决定）
           debounce_ms  = APP_DEBOUNCE_MS，按声明的节拍换算成采样次数"""
        assert full_period_ms % 2 == 0
        self.tick_ms = tick_ms
        self.real_tick_ms = tick_ms if real_tick_ms is None else real_tick_ms
        self.half_ms = full_period_ms // 2
        assert self.half_ms % tick_ms == 0
        assert debounce_ms % tick_ms == 0
        self.half_ticks = self.half_ms // tick_ms
        self.debounce_ticks = debounce_ms // tick_ms

        self.app_ms = 0
        self.key_edge = False           # EXTI 回调置位
        self.mode = 0                   # 0 常亮 / 1 闪烁
        self.led_on = 1
        self.locked = False
        self.confirming = False
        self.press_cnt = 0
        self.release_cnt = 0
        self.last_sample = 0            # app.c 中初值为 0
        self.next_toggle = 0
        self.press_count = 0
        self.real_ms = 0

        self.led_writes = [(0, 1)]      # (real_ms, on)，App_Init 点亮
        self.toggle_times = []          # 闪烁模式中真正翻转 LED 的时刻
        self.mode_changes = []          # (real_ms, mode)

    # ---- 中断侧 ---------------------------------------------------------
    def on_tim6_update(self):
        self.app_ms += 1

    def on_exti_falling(self):
        self.key_edge = True            # HAL_GPIO_EXTI_Callback

    # ---- 主循环侧 -------------------------------------------------------
    def _set_led(self, on):
        if self.led_writes[-1][1] == on:
            return
        self.led_writes.append((self.real_ms, on))

    def _switch_mode(self, now):
        if self.mode == 0:
            self.mode = 1
            self.led_on = 1
            self._set_led(1)
            self.next_toggle = now + self.half_ticks
        else:
            self.mode = 0
            self.led_on = 1
            self._set_led(1)
        self.mode_changes.append((self.real_ms, self.mode))

    def _key_service(self, now, pressed):
        if now == self.last_sample:
            return
        self.last_sample = now

        if not self.locked:
            if self.key_edge:                 # App_TakeKeyEdge() != 0
                self.key_edge = False
                self.confirming = True
                self.press_cnt = 0
            if self.confirming:
                if pressed:
                    self.press_cnt += 1
                    if self.press_cnt >= self.debounce_ticks:
                        self.confirming = False
                        self.press_cnt = 0
                        self.locked = True
                        self.press_count += 1
                        self._switch_mode(now)
                else:
                    self.confirming = False
                    self.press_cnt = 0
        else:
            self.key_edge = False             # 按住期间丢弃候选边沿
            if not pressed:
                self.release_cnt += 1
                if self.release_cnt >= self.debounce_ticks:
                    self.release_cnt = 0
                    self.locked = False
            else:
                self.release_cnt = 0

    def _led_service(self, now):
        if self.mode == 0:
            if not self.led_on:
                self.led_on = 1
                self._set_led(1)
            return
        if now - self.next_toggle >= 0:       # 32 位有符号差值比较
            self.led_on ^= 1
            self._set_led(self.led_on)
            self.toggle_times.append(self.real_ms)
            self.next_toggle += self.half_ticks
            if now - self.next_toggle >= 0:
                self.next_toggle = now + self.half_ticks

    def task(self, pressed):
        now = self.app_ms
        self._key_service(now, pressed)
        self._led_service(now)


class Key:
    """按键波形：按下为低电平。presses=[(按下时刻, 松开时刻)]，按下/松开各带 1~2 ms 抖动"""

    def __init__(self, presses, bounce=True):
        self.lows = []
        for d, u in presses:
            if bounce:
                self.lows.append((d, d + 1))       # 按下抖动：短暂低
                self.lows.append((d + 2, u))       # 稳定按住
                self.lows.append((u + 1, u + 2))   # 松开回弹
            else:
                self.lows.append((d, u))

    def pressed(self, t):
        return any(a <= t < b for a, b in self.lows)


def run(cfg, presses, duration_ms, bounce=True):
    app = App(**cfg)
    key = Key(presses, bounce=bounce)
    prev = False
    for t in range(duration_ms):
        level = key.pressed(t)
        app.real_ms = t
        if level and not prev:                 # 高→低：EXTI0 下降沿中断
            app.on_exti_falling()
        prev = level

        if t > 0 and t % app.real_tick_ms == 0:
            app.on_tim6_update()               # TIM6 更新中断

        app.task(level)
    app.real_ms = duration_ms
    return app


def summarize(app):
    toggles = [b - a for a, b in zip(app.toggle_times, app.toggle_times[1:])]
    full = [2 * x for x in toggles]
    return {
        "press_count": app.press_count,
        "mode_changes_ms": [t for t, _ in app.mode_changes],
        "toggled_off_on_ms": toggles,
        "full_period_ms": full,
        "debounce_ms": app.debounce_ticks * app.real_tick_ms,
        "half_period_actual_ms": app.half_ticks * app.real_tick_ms,
    }


def main():
    result = {}

    # 场景1：5 次带抖动按键，每次按住 120 ms，松开后 300 ms 再按
    a = run(dict(tick_ms=1, full_period_ms=1000),
            [(300, 420), (720, 840), (1140, 1260), (1560, 1680), (1980, 2100)],
            4200)
    result["S1_连续5次按键"] = summarize(a)

    # 场景2：长按 2 s 只切换一次；松开稳定后再按再切换
    b = run(dict(tick_ms=1, full_period_ms=1000), [(300, 2300), (3200, 3400)], 4200)
    result["S2_长按2s"] = summarize(b)

    # 场景3：15 ms 短脉冲应被过滤；30 ms 脉冲应被接受
    c = run(dict(tick_ms=1, full_period_ms=1000), [(300, 315), (900, 930)], 1600)
    result["S3_短脉冲过滤"] = summarize(c)

    # 场景4：按下瞬间多个抖动尖峰，只应算一次
    d = run(dict(tick_ms=1, full_period_ms=1000), [(300, 420)], 1200)
    result["S4_抖动尖峰"] = summarize(d)

    # 场景5：基础版本 500 ms 翻转 / 1 s 完整周期
    e = run(dict(tick_ms=1, full_period_ms=1000), [(200, 320)], 3000)
    result["S5_基础1s"] = summarize(e)

    # 场景6：ARR=1999，APP_TICK_MS 仍为 1（节拍实际 2 ms，业务参数未改）
    f = run(dict(tick_ms=1, real_tick_ms=2, full_period_ms=1000), [(200, 320)], 4000)
    result["S6_ARR1999未补偿"] = summarize(f)

    # 场景7：最终版本 400 ms 完整周期（ARR=999，1 ms 节拍）
    g = run(dict(tick_ms=1, full_period_ms=400), [(200, 320)], 2500)
    result["S7_最终400ms"] = summarize(g)

    # 场景8：ARR=1999 且 APP_TICK_MS 改为 2 → 400 ms 仍是 400 ms
    h = run(dict(tick_ms=2, real_tick_ms=2, full_period_ms=400), [(200, 320)], 2500)
    result["S8_ARR1999已补偿"] = summarize(h)

    # 场景9（选做拓展）：同一套调度代码只换周期参数，验证“多档闪烁速度”可行
    speed_table = {}
    for full in (1000, 400, 200, 100):
        tr = run(dict(tick_ms=1, full_period_ms=full), [(200, 320)], 1400)
        s = summarize(tr)
        speed_table[f"{full}ms"] = {
            "half_ticks": tr.half_ticks,
            "toggle_ms": s["toggled_off_on_ms"],
            "full_period_ms": s["full_period_ms"],
        }
    result["S9_多档速度参数表"] = speed_table

    with open(os.path.join(HERE, "sim_result.json"), "w", encoding="utf-8") as fh:
        json.dump(result, fh, ensure_ascii=False, indent=2)

    for name, r in result.items():
        if "press_count" not in r:
            print(f"[{name}]")
            for period, v in r.items():
                print(f"    周期 {period}: 半周期={v['half_ticks']} 计数，"
                      f"实测翻转间隔={v['toggle_ms']} ms，完整周期={v['full_period_ms']} ms")
            continue
        print(f"[{name}] 有效按下={r['press_count']} "
              f"模式切换时刻={r['mode_changes_ms']} "
              f"翻转间隔={r['toggled_off_on_ms']} ms "
              f"完整周期={r['full_period_ms']} ms "
              f"(消抖={r['debounce_ms']} ms)")
    return result


if __name__ == "__main__":
    main()
