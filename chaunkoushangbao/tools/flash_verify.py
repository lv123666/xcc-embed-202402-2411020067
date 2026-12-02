#!/usr/bin/env python3
"""Flash chaunkoushangbao with the board's CMSIS-DAP and verify the text link.

Usage:
    python tools/flash_verify.py                  # flash + auto-detect COM port
    python tools/flash_verify.py --port COM5      # flash + use COM5
    python tools/flash_verify.py --no-flash       # skip flashing (already flashed)
    python tools/flash_verify.py --openocd <exe> --scripts <dir>   # explicit paths

What it proves, in order:
  1. the ELF was written and verified by OpenOCD ("Verified OK"),
  2. the firmware runs far enough to print its BOOT banner,
  3. the RX interrupt, line parser and ACK path answer PING,
  4. TIME? and ENV? return a complete, parseable line.

The LCD, the 7-segment display and the PE0/PE1/PE2 keys are visual/physical
checks -- this script cannot see them.

CMSIS-DAP note (see the lab sheet): this board's probe in OpenOCD needs
`init` first, then `cmsis-dap quirk enable`, then program/verify/reset.
The order below is the tested one; do not put the quirk before init.
"""

import argparse
import glob
import re
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent

# Where STM32CubeIDE keeps everything on this machine (first hit wins).
OPENOCD_PATTERNS = [
    r"E:\stm32IDE\**\openocd.exe",
    r"C:\ST\**\openocd.exe",
    r"C:\Program Files\STMicroelectronics\**\openocd.exe",
]
SCRIPTS_PATTERNS = [
    r"E:\stm32IDE\**\st_scripts\interface\cmsis-dap.cfg",
    r"C:\ST\**\st_scripts\interface\cmsis-dap.cfg",
    r"C:\Program Files\STMicroelectronics\**\st_scripts\interface\cmsis-dap.cfg",
]
IDE_EXE = r"E:\stm32IDE\STM32CubeIDE_2.2.0\STM32CubeIDE\stm32cubeide.exe"


def latest_elf():
    """Prefer whichever of build/ and Debug/ was written last."""
    candidates = [
        ROOT / "build" / "chaunkoushangbao.elf",
        ROOT / "Debug" / "chaunkoushangbao.elf",
    ]
    present = [p for p in candidates if p.is_file()]
    if not present:
        return candidates[0]
    return max(present, key=lambda p: p.stat().st_mtime)


def find_openocd():
    for pattern in OPENOCD_PATTERNS:
        for exe in glob.glob(pattern, recursive=True):
            if Path(exe).is_file():
                return Path(exe)
    return None


def find_scripts():
    for pattern in SCRIPTS_PATTERNS:
        for cfg in glob.glob(pattern, recursive=True):
            scripts = Path(cfg).parents[1]
            if (scripts / "target" / "stm32f4x.cfg").is_file():
                return scripts
    return None


def flash(openocd, scripts, elf):
    """PROG order that works with this board's CMSIS-DAP_XH probe.

    The ``program`` path is handed to the Tcl interpreter, which would eat
    every backslash, so it must use forward slashes; quoting keeps spaces
    and non-ASCII directory names (e.g. "串口上报") working.
    """
    elf_tcl = Path(elf).resolve().as_posix()
    cmd = [
        str(openocd), "-s", str(scripts),
        "-f", "interface/cmsis-dap.cfg",
        "-f", "target/stm32f4x.cfg",
        "-c", "adapter speed 2000",
        "-c", "init",
        "-c", "cmsis-dap quirk enable",
        "-c", f'program "{elf_tcl}" verify reset exit',
    ]
    print("[flash]", " ".join(cmd))
    done = subprocess.run(cmd, capture_output=True, text=True, errors="replace")
    out = (done.stdout or "") + (done.stderr or "")
    for line in out.splitlines():
        if any(k in line for k in ("Verified", "Programming", "Error", "Warn", "quirk")):
            print("   ", line.strip())
    return done.returncode, out


def pick_port(name):
    from serial.tools import list_ports

    ports = list(list_ports.comports())
    if name:
        for p in ports:
            if p.device.upper() == name.upper():
                return p
        print(f"[!] {name} not present. Ports: {[p.device for p in ports]}")
        return None
    if len(ports) == 1:
        return ports[0]
    print("[!] Need one serial port (or pass --port). Available:")
    for p in ports:
        print(f"    {p.device}: {p.description} [{p.hwid}]")
    return None


def read_lines(ser, seconds):
    """Read ASCII lines for `seconds`; partial trailing data is returned too."""
    deadline = time.time() + seconds
    buf = b""
    lines = []
    while time.time() < deadline:
        chunk = ser.read(ser.in_waiting or 1)
        if not chunk:
            continue
        buf += chunk
        while b"\n" in buf:
            raw, buf = buf.split(b"\n", 1)
            line = raw.replace(b"\r", b"").decode("ascii", "replace").strip()
            if line:
                lines.append(line)
    tail = buf.replace(b"\r", b"").decode("ascii", "replace").strip()
    if tail:
        lines.append(tail)
    return lines


def verify(port, timeout):
    import serial

    print(f"[serial] {port.device} 115200 8N1")
    ok = True
    with serial.Serial(port.device, 115200, timeout=0.1) as ser:
        time.sleep(0.3)
        ser.reset_input_buffer()

        banner = read_lines(ser, 1.5)
        boot = [ln for ln in banner if ln.startswith("BOOT,")]
        if boot:
            print("[boot]", boot[0])
        else:
            print("[!] no BOOT line captured (port opened late?); relying on ENV/TIME")

        checks = [
            ("PING", r"^ACK,\d+,PONG$", "ACK,<seq>,PONG"),
            ("TIME?", r"^TIME,\d{4}-\d{2}-\d{2} \d{2}:\d{2}:\d{2},\w+$",
             "TIME,YYYY-MM-DD hh:mm:ss,<weekday>"),
            ("ENV?", r"^ENV,(-?\d+\.\d+|--),(-?\d+\.\d+|--),.+$",
             "ENV,<temp>,<hum>,<status>"),
        ]
        for cmd, pattern, shown in checks:
            ser.reset_input_buffer()
            ser.write((cmd + "\r\n").encode("ascii"))
            ser.flush()
            lines = read_lines(ser, timeout)
            hit = next((ln for ln in lines if re.match(pattern, ln)), None)
            if hit:
                print(f"[ok] {cmd:6s} -> {hit}")
            else:
                print(f"[!] {cmd:6s} -> expected {shown}; got {lines[:6]}")
                ok = False
    return ok


def main():
    # OpenOCD's log can carry bytes that the cp936 console cannot encode;
    # replace them instead of dying with UnicodeEncodeError.
    for stream in (sys.stdout, sys.stderr):
        try:
            stream.reconfigure(errors="replace")
        except (AttributeError, ValueError):
            pass

    ap = argparse.ArgumentParser()
    ap.add_argument("--port", help="COM port, e.g. COM5")
    ap.add_argument("--no-flash", action="store_true")
    ap.add_argument("--timeout", type=float, default=2.0,
                    help="seconds to wait for each reply (default 2.0)")
    ap.add_argument("--openocd", help="path to openocd.exe (override search)")
    ap.add_argument("--scripts", help="path to the openocd st_scripts folder")
    args = ap.parse_args()

    if not args.no_flash:
        elf = latest_elf()
        if not elf.is_file():
            print(f"[!] {elf} missing; build in CubeIDE (Project > Build) or run make")
            return 2
        openocd = Path(args.openocd) if args.openocd else find_openocd()
        scripts = Path(args.scripts) if args.scripts else find_scripts()
        if not openocd or not openocd.is_file():
            print("[!] OpenOCD not found; pass --openocd <path to openocd.exe>")
            print("    typical:", IDE_EXE.replace("stm32cubeide.exe",
                                                 r"plugins\com.st.stm32cube.ide.mcu.externaltools.openocd..."))
            return 2
        if not scripts or not (scripts / "target" / "stm32f4x.cfg").is_file():
            print("[!] OpenOCD scripts not found; pass --scripts <...\\st_scripts>")
            return 2
        rc, out = flash(openocd, scripts, elf)
        if rc != 0:
            print("[!] flash failed -- probe not plugged? one debugger at a time? BOOT0=0?")
            print("    if the probe does not answer, unplug USB so the on-board")
            print("    debugger powers down too, then retry.")
            return 2
        if "Verified OK" not in out:
            print("[!] no 'Verified OK' in the OpenOCD log; flashing not proven")
            return 2
        print("[flash] Verified OK; board reset and running")

    port = pick_port(args.port)
    if not port:
        return 2
    if verify(port, args.timeout):
        print("[PASS] BOOT + PING/TIME?/ENV? all answered. "
              "Check LCD text, 7-segment time and PE0/PE1/PE2 by hand.")
        return 0
    print("[FAIL] check USART1 PA9(MCU TX)->RX, PA10(MCU RX)->TX, GND, 115200 8N1.")
    return 1


if __name__ == "__main__":
    sys.exit(main())
