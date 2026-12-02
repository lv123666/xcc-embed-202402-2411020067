#!/usr/bin/env python3
"""把 PC 当前时间写入开发板（ASCII 校时命令）

用法：
    python tools/send_time.py                 # 自动唯一 COM 口
    python tools/send_time.py --port COM5
    python tools/send_time.py --set 26,12,01,2,16,02,22

输出即下位机回复：ACK,<seq>,TIME,OK,<时间> 或 ERR,<seq>,TIME,<原因>。
"""

from __future__ import annotations

import argparse
import sys
import time

try:
    import serial
    from serial.tools import list_ports
except ImportError:
    sys.stderr.write("缺少 pyserial，先执行：python -m pip install pyserial\n")
    raise SystemExit(2)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--port")
    ap.add_argument("--baud", type=int, default=115200)
    ap.add_argument("--set", dest="literal",
                    help="直接给定 YY,MM,DD,W,hh,mm,ss（W：周一=1）")
    args = ap.parse_args()

    port = args.port
    if not port:
        ports = [p.device for p in list_ports.comports()]
        if len(ports) != 1:
            print("发现串口:", ports, "请用 --port 指定。")
            return 2
        port = ports[0]

    if args.literal:
        payload = args.literal
    else:
        t = time.localtime()
        payload = "%02d,%02d,%02d,%d,%02d,%02d,%02d" % (
            t.tm_year % 100, t.tm_mon, t.tm_mday, t.tm_wday + 1,
            t.tm_hour, t.tm_min, t.tm_sec)

    cmd = f"TIME={payload}\r\n"
    print(f"{port} <- {cmd.strip()}")

    with serial.Serial(port, args.baud, timeout=0.2) as ser:
        ser.reset_input_buffer()
        ser.write(cmd.encode("ascii"))
        ser.flush()
        deadline = time.time() + 3
        while time.time() < deadline:
            raw = ser.readline()
            if not raw:
                continue
            line = raw.decode("ascii", "replace").strip()
            if line.startswith(("ACK,", "ERR,")):
                print(f"{port} -> {line}")
                return 0 if line.startswith("ACK,") else 1
    print("3 s 内没有收到 ACK/ERR：检查串口、波特率与板子是否在运行。")
    return 1


if __name__ == "__main__":
    raise SystemExit(main())
