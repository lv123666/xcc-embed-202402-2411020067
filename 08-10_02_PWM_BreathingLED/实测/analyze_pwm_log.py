# -*- coding: utf-8 -*-
"""分析 SWD 采样日志里的 TIM10->CCR1 序列。

日志行格式（openocd tcl echo）：S <t_ms> 0x40014434: <CCR1_hex>  0x2000002c: <word_hex>  0x40021414: <ODR_hex>
其中 0x2000002c 的 byte1 是 s_mode（byte0 = s_key_edge）。

用法：
  python analyze_pwm_log.py <log...> [--period-hint 2000]
输出：每个文件一行摘要（模式、CCR1 范围、呼吸周期、闪烁翻转间隔、采样跨度）。
"""
import sys

TIM10_CCR1 = "0x40014434"


def parse(path):
    rows = []
    with open(path, "r", encoding="ascii", errors="ignore") as f:
        for line in f:
            line = line.strip()
            if not line.startswith("S "):
                continue
            parts = line.split()
            if len(parts) < 7:
                continue
            t = int(parts[1])
            # parts: S t addr:val addr:val addr:val
            ccr = None
            word2c = None
            for tok in parts[2:]:
                if tok.endswith(":"):
                    continue
            # 直接按冒号切
            triples = []
            i = 2
            while i + 1 < len(parts):
                if parts[i].endswith(":"):
                    addr = parts[i][:-1]
                    val = parts[i + 1]
                    triples.append((addr.lower(), val))
                    i += 2
                else:
                    i += 1
            for addr, val in triples:
                if addr == TIM10_CCR1:
                    ccr = int(val, 16)
                elif addr == "0x2000002c":
                    word2c = int(val, 16)
            if ccr is None:
                continue
            mode = (word2c >> 8) & 0xFF if word2c is not None else -1
            rows.append((t, ccr, mode))
    return rows


def analyze(path):
    rows = parse(path)
    if len(rows) < 5:
        print(f"{path}: 采样点不足 ({len(rows)})")
        return
    ts = [r[0] for r in rows]
    ccrs = [r[1] for r in rows]
    modes = [r[2] for r in rows]
    span = ts[-1] - ts[0]
    steps = [ts[i + 1] - ts[i] for i in range(len(ts) - 1)]
    mean_dt = sum(steps) / len(steps)
    mode = max(set(modes), key=modes.count)

    if mode != 2:
        rows = rows  # 仍然照常统计范围，但跳过呼吸周期识别
        ccrs_ok = True
    # 呼吸：找 CCR1 的局部极小值序列（先到 0 再回升）
    minima = [] if mode == 2 else None
    for i in range(1, len(ccrs) - 1):
        if mode == 2 and ccrs[i] <= ccrs[i - 1] and ccrs[i] <= ccrs[i + 1] and ccrs[i] < 60:
            if not minima or ts[i] - minima[-1] > 200:
                minima.append(ts[i])
    maxima = [] if mode == 2 else None
    for i in range(1, len(ccrs) - 1):
        if mode == 2 and ccrs[i] >= ccrs[i - 1] and ccrs[i] >= ccrs[i + 1] and ccrs[i] > 740:
            if not maxima or ts[i] - maxima[-1] > 200:
                maxima.append(ts[i])

    # 闪烁：CCR1 在 0/800 跳变的时间点
    edges = [ts[i] for i in range(1, len(ccrs)) if abs(ccrs[i] - ccrs[i - 1]) > 300] if mode != 2 else []
    gaps = [edges[i + 1] - edges[i] for i in range(len(edges) - 1)]

    print(f"--- {path}")
    print(f"  采样点 {len(rows)}，跨度 {span} ms，平均间隔 {mean_dt:.1f} ms，模式 {mode}")
    print(f"  CCR1 范围 {min(ccrs)}..{max(ccrs)}，均值 {sum(ccrs)/len(ccrs):.0f}")
    if minima and len(minima) >= 2:
        per = [minima[i + 1] - minima[i] for i in range(len(minima) - 1)]
        print(f"  呼吸完整周期（谷到谷）：{'/'.join(str(p) for p in per)} ms（极小值 {minima}）")
    if maxima and len(maxima) >= 2:
        per = [maxima[i + 1] - maxima[i] for i in range(len(maxima) - 1)]
        print(f"  呼吸完整周期（峰到峰）：{'/'.join(str(p) for p in per)} ms（极大值 {maxima}）")
    if gaps:
        print(f"  闪烁翻转间隔：{'/'.join(str(g) for g in gaps)} ms")
    if minima and maxima:
        print("  峰/谷交替：半周期约 %d ms" % (maxima[0] - minima[0] if maxima[0] > minima[0] else maxima[1] - minima[0]) if len(maxima) > 1 else "")
    if not minima and not gaps:
        print("  未识别到周期性变化（可能处于常亮模式）")


if __name__ == "__main__":
    for p in sys.argv[1:]:
        analyze(p)
