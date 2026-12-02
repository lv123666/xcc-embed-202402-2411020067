#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""串口上报 -> 局域网实时网页（ENV / STATION）。

下位机（STM32F407 + chaunkoushangbao 固件）通过 USART1 每 2 s 上报：

    ENV,25.3,60.1,OK
    TIME,2026-12-01 16:02:22,Tuesday

本脚本读取该串口，把最新状态与最近 5 分钟的曲线实时推送到
http://<电脑IP>:8080/ ，同一 Wi-Fi 下的手机浏览器直接打开即可。
只读展示，不向下位机发送任何校时命令（校时请用 tools/send_time.py 或串口助手）。

依赖：python -m pip install pyserial

用法：
    python tools/web_report.py                      # 自动找唯一的 COM 口
    python tools/web_report.py --port COM5          # 指定串口
    python tools/web_report.py --http-port 8080 --bind 0.0.0.0

Windows 上首次运行如弹出防火墙提示，请允许“专用网络”。
"""

from __future__ import annotations

import argparse
import json
import re
import socket
import sys
import threading
import time
from collections import deque
from datetime import datetime
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import urlparse

try:
    import serial  # pyserial
    from serial.tools import list_ports
except ImportError:  # pragma: no cover
    sys.stderr.write("缺少 pyserial，先执行：\n    python -m pip install pyserial\n")
    raise SystemExit(2)

MAX_LOG = 20
HISTORY_POINTS = 180          # 180 x 2 s = 6 分钟
STREAM_PERIOD = 1.0           # 每秒推送一次

RE_ENV = re.compile(r"^ENV,([^,]*),([^,]*),(.*)$")
RE_TIME = re.compile(r"^TIME,([^,]+),(\w+)\s*$")
RE_ACK = re.compile(r"^ACK,(\d+),(.*)$")
RE_ERR = re.compile(r"^ERR,(\d+),(.*)$")


def now_text() -> str:
    return datetime.now().strftime("%H:%M:%S")


class State:
    """线程安全的最新状态 + 历史曲线。"""

    def __init__(self) -> None:
        self.lock = threading.Lock()
        self.connected = False
        self.port = ""
        self.boot = ""
        self.temp = "--"
        self.hum = "--"
        self.env_status = "WAIT"
        self.stamp = "--"
        self.weekday = "--"
        self.ack = 0
        self.error_count = 0
        self.last_error = ""
        self.updated = 0.0
        self.log: list[str] = []
        self.history: deque = deque(maxlen=HISTORY_POINTS)

    def feed(self, line: str) -> None:
        line = line.strip()
        if not line:
            return
        stamp = now_text()
        with self.lock:
            self._push_log(stamp + "  " + line)

            m = RE_ENV.match(line)
            if m:
                self.temp, self.hum, self.env_status = m.group(1), m.group(2), m.group(3)
                self.updated = time.time()
                try:
                    t = float(self.temp)
                    h = float(self.hum)
                except ValueError:
                    pass
                else:
                    self.history.append([self.updated, t, h])
                return

            m = RE_TIME.match(line)
            if m:
                self.stamp, self.weekday = m.group(1), m.group(2)
                self.updated = time.time()
                return

            m = RE_ACK.match(line)
            if m:
                self.ack += 1
                return

            m = RE_ERR.match(line)
            if m:
                self.error_count += 1
                self.last_error = m.group(2)
                return

            if line.startswith("BOOT,"):
                self.boot = line[5:]

    def _push_log(self, text: str) -> None:
        self.log.append(text)
        if len(self.log) > MAX_LOG:
            del self.log[0]

    def payload(self, with_history: bool = False) -> dict:
        with self.lock:
            data = {
                "connected": self.connected,
                "port": self.port,
                "boot": self.boot,
                "temp": self.temp,
                "hum": self.hum,
                "env_status": self.env_status,
                "time": self.stamp,
                "weekday": self.weekday,
                "ack": self.ack,
                "error_count": self.error_count,
                "last_error": self.last_error,
                "age": round(time.time() - self.updated, 1) if self.updated else None,
                "log": self.log[-6:],
            }
            if with_history:
                data["history"] = list(self.history)
            return data


class SerialReader(threading.Thread):
    def __init__(self, state: State, port: str, baud: int) -> None:
        super().__init__(daemon=True)
        self.state = state
        self.port = port
        self.baud = baud

    def run(self) -> None:
        while True:
            ser = None
            try:
                ser = serial.Serial(self.port, self.baud, timeout=1)
                with self.state.lock:
                    self.state.connected = True
                    self.state.port = self.port
                buf = b""
                while True:
                    chunk = ser.read(256)
                    if not chunk:
                        continue
                    buf += chunk
                    while b"\n" in buf:
                        raw, buf = buf.split(b"\n", 1)
                        self.state.feed(raw.decode("ascii", "replace"))
            except Exception:
                with self.state.lock:
                    self.state.connected = False
                time.sleep(2)
            finally:
                if ser is not None and ser.is_open:
                    try:
                        ser.close()
                    except Exception:
                        pass


PAGE = r"""<!DOCTYPE html>
<html lang="zh-CN">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1, viewport-fit=cover">
<title>ENV / STATION · DHT11</title>
<style>
  :root{
    --bg:#04080f; --line:#16232f; --txt:#eaf6fb; --dim:#7c8f9e;
    --mint:#6ff0cd; --blue:#6ba8f0; --warn:#ffbf5e; --err:#ff6b83;
  }
  *{box-sizing:border-box}
  html,body{margin:0;padding:0}
  body{
    background:
      radial-gradient(900px 520px at 85% -8%, #0d2433 0%, rgba(4,8,15,0) 62%),
      radial-gradient(700px 420px at 5% 8%, #0a1c26 0%, rgba(4,8,15,0) 60%),
      var(--bg);
    color:var(--txt);
    font-family:-apple-system,BlinkMacSystemFont,"Segoe UI",Roboto,"PingFang SC","Microsoft YaHei",sans-serif;
    -webkit-font-smoothing:antialiased;
    min-height:100vh;
  }
  .wrap{max-width:860px;margin:0 auto;padding:26px 22px 48px}
  .mono{font-family:ui-monospace,SFMono-Regular,Menlo,Consolas,"Courier New",monospace}

  header{display:flex;align-items:center;justify-content:space-between;gap:14px;
         letter-spacing:.28em;font-size:13px;color:#cfe6f1}
  header .right{color:var(--dim);letter-spacing:.28em;font-size:12px}
  header b{font-weight:600}

  .eyebrow{margin:52px 0 14px;font-size:12px;letter-spacing:.34em;color:var(--mint);opacity:.9}
  h1{font-size:40px;line-height:1.18;margin:0 0 14px;font-weight:700;letter-spacing:.01em}
  .lede{color:#b8ccd8;font-size:15px;margin:0 0 26px;line-height:1.7;max-width:30em}

  .live{display:inline-flex;align-items:center;gap:10px;font-size:13px;color:#cfe6f1;margin-bottom:40px}
  .dot{width:9px;height:9px;border-radius:50%;background:var(--err);box-shadow:0 0 12px currentColor;color:var(--err)}
  .dot.on{background:var(--mint);color:var(--mint);animation:breath 1.8s ease-in-out infinite}
  @keyframes breath{0%,100%{opacity:1;transform:scale(1)}50%{opacity:.4;transform:scale(.8)}}

  section.metric{padding:34px 0 26px;border-top:1px solid var(--line)}
  .metric .head{display:flex;align-items:flex-start;justify-content:space-between;gap:18px}
  .metric .name{font-size:17px;color:#dcecf5;margin-bottom:22px}
  .metric .tag{font-size:11px;letter-spacing:.3em;color:#5d7180;text-align:right;white-space:nowrap}
  .body{display:flex;align-items:flex-end;justify-content:space-between;gap:18px}
  .value{font-family:ui-monospace,SFMono-Regular,Menlo,Consolas,monospace;
         font-size:78px;line-height:.9;font-weight:500;letter-spacing:-.02em;
         font-variant-numeric:tabular-nums;transition:color .4s ease}
  .value.temp{color:var(--mint)}
  .value.hum{color:var(--blue)}
  .unit{font-size:26px;color:var(--dim);margin-left:10px;font-family:inherit}
  .minmax{margin-top:18px;font-size:11.5px;letter-spacing:.24em;color:#63757f}
  .spark{width:210px;height:84px;flex:0 0 auto}
  @media (max-width:560px){
    h1{font-size:31px}
    .value{font-size:58px}
    .spark{width:120px;height:64px}
  }

  .trend{border-top:1px solid var(--line);padding-top:26px;margin-top:6px}
  .trend .head{display:flex;align-items:center;justify-content:space-between}
  .trend h2{font-size:16px;margin:0;font-weight:600;color:#dcecf5}
  .trend .samples{font-size:11px;letter-spacing:.26em;color:#5d7180}
  .legend{display:flex;gap:20px;font-size:12px;color:var(--dim);margin:16px 0 10px}
  .legend i{display:inline-block;width:14px;height:2px;vertical-align:4px;margin-right:8px;border-radius:2px}
  canvas#trend{width:100%;height:230px;display:block}

  footer{margin-top:34px;border-top:1px solid var(--line);padding-top:16px;
         display:flex;flex-wrap:wrap;gap:8px 26px;font-size:12px;color:#5d7180;letter-spacing:.08em}
  footer b{color:#9fb6c4;font-weight:500}
  .chip.err{color:var(--err)}
  details{margin-top:20px;font-size:12px;color:#5d7180}
  summary{cursor:pointer;letter-spacing:.2em;font-size:11px}
  pre{margin:10px 0 0;white-space:pre-wrap;word-break:break-all;line-height:1.7;
      font-family:ui-monospace,Menlo,Consolas,monospace;color:#6d8394;max-height:150px;overflow:auto}
</style>
</head>
<body>
<div class="wrap">
  <header>
    <div><b>ENV</b><span style="opacity:.4"> / </span><b>STATION</b></div>
    <div class="right">STM32 · DHT11</div>
  </header>

  <div class="eyebrow mono">LOCAL ENVIRONMENT TELEMETRY</div>
  <h1>感知此刻的环境</h1>
  <p class="lede">温度与湿度，来自开发板的实时测量。</p>
  <div class="live"><span id="dot" class="dot"></span><span id="live">实时连接 · 每秒刷新</span></div>

  <section class="metric">
    <div class="head">
      <div>
        <div class="name">环境温度</div>
      </div>
      <div class="tag mono">TEMPERATURE</div>
    </div>
    <div class="body">
      <div>
        <div><span id="temp" class="value temp">--</span><span class="unit">°C</span></div>
        <div id="tmm" class="minmax mono">MIN -- / MAX --</div>
      </div>
      <canvas id="sparkT" class="spark" width="420" height="168"></canvas>
    </div>
  </section>

  <section class="metric">
    <div class="head">
      <div><div class="name">相对湿度</div></div>
      <div class="tag mono">HUMIDITY</div>
    </div>
    <div class="body">
      <div>
        <div><span id="hum" class="value hum">--</span><span class="unit">%RH</span></div>
        <div id="hmm" class="minmax mono">MIN -- / MAX --</div>
      </div>
      <canvas id="sparkH" class="spark" width="420" height="168"></canvas>
    </div>
  </section>

  <section class="trend">
    <div class="head">
      <h2>环境趋势</h2>
      <div id="samples" class="samples mono">0 SAMPLES</div>
    </div>
    <div class="legend">
      <span><i style="background:var(--mint)"></i>温度 °C</span>
      <span><i style="background:var(--blue)"></i>湿度 %RH</span>
    </div>
    <canvas id="trend" width="1620" height="460"></canvas>
  </section>

  <footer>
    <span>板载时钟 <b id="clock">--:--:--</b></span>
    <span>星期 <b id="weekday">--</b></span>
    <span>环境状态 <b id="env">WAIT</b></span>
    <span>最近上报 <b id="age">--</b></span>
    <span>ACK <b id="ack">0</b></span>
    <span id="errc" class="chip">错误 <b id="errs">0</b></span>
  </footer>

  <details>
    <summary>串口原始报文</summary>
    <pre id="log"></pre>
  </details>
</div>

<script>
const $ = id => document.getElementById(id);
let hist = [];

function setup(cv){
  const dpr = Math.min(2, window.devicePixelRatio || 1);
  const r = cv.getBoundingClientRect();
  cv.width = Math.max(1, Math.round(r.width * dpr));
  cv.height = Math.max(1, Math.round(r.height * dpr));
  return dpr;
}

function spark(cv, idx, color, fixedMin, fixedMax){
  const dpr = setup(cv);
  const ctx = cv.getContext('2d'), W = cv.width, H = cv.height;
  ctx.clearRect(0, 0, W, H);
  const pts = hist.map(p => p[idx]);
  if (pts.length < 2){ return; }
  const lo = fixedMin !== undefined ? fixedMin : Math.min(...pts);
  const hi = fixedMax !== undefined ? fixedMax : Math.max(...pts);
  const span = (hi - lo) || 1;
  const pad = 6 * dpr;
  const x = i => pad + (W - pad * 2) * i / (pts.length - 1);
  const y = v => H - pad - (H - pad * 2) * ((v - lo) / span);

  ctx.beginPath();
  pts.forEach((v, i) => i ? ctx.lineTo(x(i), y(v)) : ctx.moveTo(x(i), y(v)));
  ctx.strokeStyle = color; ctx.lineWidth = 2.4 * dpr; ctx.lineJoin = 'round'; ctx.stroke();

  const lx = x(pts.length - 1), ly = y(pts[pts.length - 1]);
  ctx.beginPath(); ctx.arc(lx, ly, 3.4 * dpr, 0, Math.PI * 2);
  ctx.fillStyle = color; ctx.fill();

  const grd = ctx.createLinearGradient(0, pad, 0, H);
  grd.addColorStop(0, color + '33'); grd.addColorStop(1, color + '00');
  ctx.lineTo(lx, H); ctx.lineTo(x(0), H); ctx.closePath();
  ctx.fillStyle = grd; ctx.fill();
}

function trend(){
  const cv = $('trend');
  const dpr = setup(cv);
  const ctx = cv.getContext('2d'), W = cv.width, H = cv.height;
  ctx.clearRect(0, 0, W, H);
  if (hist.length < 2){ return; }
  const padL = 8 * dpr, padR = 8 * dpr, padT = 12 * dpr, padB = 12 * dpr;

  ctx.strokeStyle = '#16232f'; ctx.lineWidth = 1 * dpr;
  for (let g = 0; g <= 4; g++){
    const y = padT + (H - padT - padB) * g / 4;
    ctx.beginPath(); ctx.moveTo(padL, y); ctx.lineTo(W - padR, y); ctx.stroke();
  }

  const draw = (idx, color, lo, hi) => {
    const x = i => padL + (W - padL - padR) * i / (hist.length - 1);
    const y = v => H - padB - (H - padT - padB) * ((v - lo) / ((hi - lo) || 1));
    ctx.beginPath();
    hist.forEach((p, i) => i ? ctx.lineTo(x(i), y(p[idx])) : ctx.moveTo(x(i), y(p[idx])));
    ctx.strokeStyle = color; ctx.lineWidth = 2.6 * dpr; ctx.lineJoin = 'round'; ctx.stroke();
    const lp = x(hist.length - 1), ly = y(hist[hist.length - 1][idx]);
    ctx.beginPath(); ctx.arc(lp, ly, 3.6 * dpr, 0, Math.PI * 2); ctx.fillStyle = color; ctx.fill();
  };
  draw(1, '#6ff0cd', 0, Math.max(40, ...hist.map(p => p[1])));
  draw(2, '#6ba8f0', 0, Math.max(100, ...hist.map(p => p[2])));
}

function mm(sel, idx, unit){
  const v = hist.map(p => p[idx]);
  if (!v.length){ $(sel).textContent = 'MIN -- / MAX --'; return; }
  $(sel).textContent = 'MIN ' + Math.min(...v).toFixed(1) + unit + ' / MAX ' + Math.max(...v).toFixed(1) + unit;
}

function render(s){
  $('dot').className = 'dot' + (s.connected ? ' on' : '');
  $('live').textContent = s.connected ? ('实时连接 · ' + s.port + ' · 每秒刷新') : '串口未连接，正在重连…';

  $('temp').textContent = s.temp;
  $('hum').textContent = s.hum;

  const parts = (s.time || '').split(' ');
  $('clock').textContent = parts[1] || '--:--:--';
  $('weekday').textContent = s.weekday || '--';
  $('env').textContent = s.env_status || 'WAIT';
  $('age').textContent = s.age === null ? '--' : (s.age < 90 ? s.age + ' 秒前' : Math.round(s.age / 60) + ' 分钟前');
  $('ack').textContent = s.ack;
  $('errs').textContent = s.error_count;
  $('errc').className = 'chip' + (s.error_count ? ' err' : '');
  $('log').textContent = (s.log || []).join('\n');

  if (s.history){ hist = s.history; }
  $('samples').textContent = hist.length + ' SAMPLES';
  spark($('sparkT'), 1, '#6ff0cd');
  spark($('sparkH'), 2, '#6ba8f0');
  trend();
  mm('tmm', 1, '°');
  mm('hmm', 2, '%');
}

function start(){
  if (window.EventSource){
    const es = new EventSource('/api/stream');
    es.onmessage = e => { try { render(JSON.parse(e.data)); } catch (err) {} };
    es.onerror = () => { $('live').textContent = '连接中断，重连中…'; $('dot').className = 'dot'; };
  } else {
    const poll = () => fetch('/api/state?history=1').then(r => r.json()).then(render).catch(() => {});
    poll(); setInterval(poll, 1500);
  }
  window.addEventListener('resize', () => { if (hist.length) { spark($('sparkT'), 1, '#6ff0cd'); spark($('sparkH'), 2, '#6ba8f0'); trend(); } });
}
start();
</script>
</body>
</html>
"""


class Handler(BaseHTTPRequestHandler):
    state: State = None  # type: ignore
    server_version = "chaunkoushangbao-web/2.0"

    def log_message(self, fmt: str, *args) -> None:
        return

    def _send(self, code: int, body: bytes, ctype: str) -> None:
        self.send_response(code)
        self.send_header("Content-Type", ctype)
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Cache-Control", "no-store")
        self.end_headers()
        try:
            self.wfile.write(body)
        except (BrokenPipeError, ConnectionResetError):
            pass

    def do_GET(self) -> None:  # noqa: N802
        path = urlparse(self.path).path
        if path in ("/", "/index.html"):
            self._send(200, PAGE.encode("utf-8"), "text/html; charset=utf-8")
        elif path == "/api/state":
            body = json.dumps(self.state.payload(with_history=True), ensure_ascii=False)
            self._send(200, body.encode("utf-8"), "application/json; charset=utf-8")
        elif path == "/api/stream":
            self._stream()
        elif path == "/health":
            self._send(200, b"ok", "text/plain; charset=utf-8")
        else:
            self._send(404, b"not found", "text/plain; charset=utf-8")

    def _stream(self) -> None:
        self.send_response(200)
        self.send_header("Content-Type", "text/event-stream; charset=utf-8")
        self.send_header("Cache-Control", "no-store")
        self.send_header("Connection", "keep-alive")
        self.end_headers()
        try:
            while True:
                data = json.dumps(self.state.payload(with_history=True), ensure_ascii=False)
                self.wfile.write(("data: " + data + "\n\n").encode("utf-8"))
                self.wfile.flush()
                time.sleep(STREAM_PERIOD)
        except (BrokenPipeError, ConnectionResetError, OSError):
            return


def lan_ip() -> str:
    try:
        s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        s.connect(("8.8.8.8", 80))
        ip = s.getsockname()[0]
        s.close()
        return ip
    except Exception:
        return "127.0.0.1"


def pick_port(explicit: str | None) -> str:
    if explicit:
        return explicit
    ports = list(list_ports.comports())
    if len(ports) == 1:
        return ports[0].device
    if not ports:
        sys.stderr.write("没有找到串口，请用 --port COMx 指定。\n")
        raise SystemExit(2)
    sys.stderr.write("检测到多个串口，请用 --port 指定：\n")
    for p in ports:
        sys.stderr.write("  %-8s %s\n" % (p.device, p.description))
    raise SystemExit(2)


def main() -> int:
    ap = argparse.ArgumentParser(description="串口上报 -> 局域网实时网页")
    ap.add_argument("--port", help="串口名，例如 COM5；只有一个串口时可省略")
    ap.add_argument("--baud", type=int, default=115200)
    ap.add_argument("--http-port", type=int, default=8080)
    ap.add_argument("--bind", default="0.0.0.0", help="监听地址，默认 0.0.0.0（手机可访问）")
    args = ap.parse_args()

    port = pick_port(args.port)
    state = State()
    SerialReader(state, port, args.baud).start()

    Handler.state = state
    httpd = ThreadingHTTPServer((args.bind, args.http_port), Handler)

    print("串口     : %s @ %d" % (port, args.baud))
    print("本机访问 : http://127.0.0.1:%d/" % args.http_port)
    print("手机访问 : http://%s:%d/" % (lan_ip(), args.http_port))
    print("Ctrl+C 结束。")

    try:
        httpd.serve_forever()
    except KeyboardInterrupt:
        print("\n已停止。")
    finally:
        httpd.server_close()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
