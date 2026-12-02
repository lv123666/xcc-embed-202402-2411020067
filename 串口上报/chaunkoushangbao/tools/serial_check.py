#!/usr/bin/env python3
"""chaunkoushangbao 串口链路自检（真实硬件，115200 8N1）

按 README 第 6 节的验收顺序检查文本协议：
    PING / ENV? / TIME? / TIME=（合法）/ TIME=（非法）/ 未知命令
可选再验证兼容的旧 7 字节二进制帧。

依赖：pip install pyserial

用法：
    python tools/serial_check.py                # 自动找唯一 COM 口
    python tools/serial_check.py --port COM5
    python tools/serial_check.py --legacy       # 附带二进制帧测试

全部通过时退出码 0；任一失败退出码 1。
"""

from __future__ import annotations

import argparse
import re
import sys
import time

try:
    import serial
    from serial.tools import list_ports
except ImportError:
    sys.stderr.write("缺少 pyserial，先执行：python -m pip install pyserial\n")
    raise SystemExit(2)

WEEK = ["Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday", "Sunday"]
ACK = re.compile(r"^ACK,(\d+),(.*)$")
ERR = re.compile(r"^ERR,(\d+),(.*)$")


class Link:
    def __init__(self, port: str, baud: int = 115200) -> None:
        self.ser = serial.Serial(port, baud, timeout=0.2)
        self.pending: list[str] = []

    def close(self) -> None:
        self.ser.close()

    def send(self, text: str) -> None:
        self.ser.write(text.encode("ascii") + b"\r\n")
        self.ser.flush()

    def send_raw(self, data: bytes) -> None:
        self.ser.write(data)
        self.ser.flush()

    def lines(self, seconds: float) -> list[str]:
        deadline = time.time() + seconds
        out: list[str] = []
        while time.time() < deadline:
            raw = self.ser.readline()
            if not raw:
                continue
            line = raw.decode("ascii", "replace").strip()
            if line:
                out.append(line)
        return out

    def wait_for(self, pattern: re.Pattern, timeout: float = 2.5) -> re.Match | None:
        deadline = time.time() + timeout
        while time.time() < deadline:
            raw = self.ser.readline()
            if not raw:
                continue
            line = raw.decode("ascii", "replace").strip()
            if line:
                self.pending.append(line)
                m = pattern.match(line)
                if m:
                    return m
        return None

    def wait_env(self, timeout: float = 2.5) -> str | None:
        deadline = time.time() + timeout
        while time.time() < deadline:
            raw = self.ser.readline()
            if not raw:
                continue
            line = raw.decode("ascii", "replace").strip()
            if line.startswith("ENV,"):
                return line
        return None

    def wait_time(self, timeout: float = 2.5) -> str | None:
        deadline = time.time() + timeout
        while time.time() < deadline:
            raw = self.ser.readline()
            if not raw:
                continue
            line = raw.decode("ascii", "replace").strip()
            if line.startswith("TIME,"):
                return line
        return None


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--port")
    ap.add_argument("--baud", type=int, default=115200)
    ap.add_argument("--legacy", action="store_true")
    args = ap.parse_args()

    port = args.port
    if not port:
        ports = [p.device for p in list_ports.comports()]
        if len(ports) != 1:
            print("发现串口:", ports, "\n请用 --port 指定（或多插一块板再试）。")
            return 2
        port = ports[0]

    print(f"串口 {port} @ {args.baud}")
    link = Link(port, args.baud)
    failures = 0

    def check(name: str, ok: bool, detail: str = "") -> None:
        nonlocal failures
        print(("  [PASS] " if ok else "  [FAIL] ") + name + (("  " + detail) if detail else ""))
        if not ok:
            failures += 1

    try:
        print("1) 等待上电/周期上报（最多 6 s，建议先按复位）")
        seen_env = False
        seen_time = False
        deadline = time.time() + 6
        while time.time() < deadline and not (seen_env and seen_time):
            raw = link.ser.readline()
            if not raw:
                continue
            line = raw.decode("ascii", "replace").strip()
            if line.startswith("BOOT"):
                print("     ", line)
            if line.startswith("ENV,"):
                seen_env = True
                print("     ", line)
            if line.startswith("TIME,"):
                seen_time = True
                print("     ", line)
        check("周期 ENV 上报", seen_env)
        check("周期 TIME 上报", seen_time)

        print("2) PING -> 文本 ACK")
        link.send("PING")
        m = link.wait_for(ACK)
        check("ACK 格式", m is not None, m.group(0) if m else "超时")
        check("ACK 内容 PONG", bool(m and m.group(2) == "PONG"))

        print("3) ENV? -> ENV 行")
        link.send("ENV?")
        ack = link.wait_for(ACK)
        env = link.wait_env()
        check("ENV? 有 ACK", ack is not None)
        check("ENV 行含 4 段", bool(env and len(env.split(",")) >= 4), env or "")

        print("4) TIME? -> TIME 行")
        link.send("TIME?")
        ack = link.wait_for(ACK)
        stamp = link.wait_time()
        check("TIME? 有 ACK", ack is not None)
        check("TIME 行格式", bool(stamp and re.match(
            r"^TIME,\d{4}-\d{2}-\d{2} \d{2}:\d{2}:\d{2},(Monday|Tuesday|Wednesday|"
            r"Thursday|Friday|Saturday|Sunday)$", stamp)), stamp or "")

        print("5) TIME= 合法校时")
        now = time.localtime()
        weekday = now.tm_wday + 1          # tm_wday: Monday=0
        cmd = "TIME=%02d,%02d,%02d,%d,%02d,%02d,%02d" % (
            now.tm_year % 100, now.tm_mon, now.tm_mday, weekday,
            now.tm_hour, now.tm_min, now.tm_sec)
        print("     ", cmd)
        link.send(cmd)
        m = link.wait_for(ACK)
        check("校时 ACK,TIME,OK", bool(m and m.group(2).startswith("TIME,OK")),
              m.group(0) if m else "超时")

        print("6) TIME= 非法 -> ERR")
        link.send("TIME=26,13,01,2,16,02,22")
        m = link.wait_for(ERR)
        check("非法月份被拒", bool(m and "TIME" in m.group(2)), m.group(0) if m else "超时")

        print("7) 未知命令 -> ERR,CMD,UNKNOWN")
        link.send("HELLO")
        m = link.wait_for(ERR)
        check("未知命令被拒", bool(m and "CMD" in m.group(2)), m.group(0) if m else "超时")

        if args.legacy:
            print("8) 旧 7 字节帧（2026-12-01 周二 16:02:22）")
            link.send_raw(bytes([26, 12, 1, 2, 16, 2, 22]))
            m = link.wait_for(ACK)
            check("二进制帧 ACK,TIME,OK", bool(m and m.group(2).startswith("TIME,OK")),
                  m.group(0) if m else "超时")

        print()
        if failures == 0:
            print("全部通过：文本 ACK / ENV / TIME / ERR 链路正常。")
            print("仍需人工确认 LCD 与数码管显示。")
        else:
            print(f"有 {failures} 项失败，检查波特率、接线（PA9/PA10 交叉）与固件版本。")
        return 0 if failures == 0 else 1
    finally:
        link.close()


if __name__ == "__main__":
    raise SystemExit(main())
