# 画“串口回显数据通路”示意图（Pillow）
import os
import math
from PIL import Image, ImageDraw, ImageFont

BASE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(BASE, 'figures')
os.makedirs(OUT, exist_ok=True)

FONT = r'C:\Windows\Fonts\msyh.ttc'
def font(sz):
    return ImageFont.truetype(FONT, sz)

W, H = 1500, 830
img = Image.new('RGB', (W, H), (252, 252, 250))
d = ImageDraw.Draw(img)

BLUE = (32, 110, 190)
GREEN = (30, 140, 90)
ORANGE = (205, 120, 30)
GREY = (100, 100, 100)
FILL_B = (235, 242, 250)
FILL_G = (236, 248, 241)
FILL_O = (253, 243, 232)
FILL_N = (245, 245, 245)

def box(x, y, w, h, title, sub=None, color=BLUE, fill=FILL_B, ts=21, ss=15):
    d.rounded_rectangle([x, y, x + w, y + h], radius=10, outline=color, width=3, fill=fill)
    tw = d.textlength(title, font=font(ts))
    d.text((x + (w - tw) / 2, y + 12), title, font=font(ts), fill=(25, 25, 25))
    if sub:
        sw = d.textlength(sub, font=font(ss))
        d.text((x + (w - sw) / 2, y + h - 32), sub, font=font(ss), fill=GREY)

def arrow(x1, y1, x2, y2, color=GREY, width=3):
    d.line([(x1, y1), (x2, y2)], fill=color, width=width)
    ang = math.atan2(y2 - y1, x2 - x1)
    L = 13
    for s in (+1, -1):
        d.line([(x2, y2), (x2 - L * math.cos(ang - s * 0.4), y2 - L * math.sin(ang - s * 0.4))], fill=color, width=width)

def label(x, y, text, color=GREY, size=15):
    d.text((x, y), text, font=font(size), fill=color)

d.text((40, 26), '串口回显：一个字节走完的完整路径', font=font(30), fill=(20, 20, 20))
d.text((42, 70), '同一根 USB 线里，数据走“桥 → USART1 → 中断 → 缓冲 → 主循环 → USART1 → 桥”这一圈；CMSIS-DAP 只负责下载调试',
       font=font(16), fill=GREY)

# ---------- 上排：接收方向 ----------
y1 = 120
box(40,  y1, 210, 96, '电脑 发送区', '串口助手 / 脚本')
box(300, y1, 150, 96, 'USB 线', '板上 USB1', GREY, FILL_N)
box(500, y1, 190, 96, '串口桥', 'CH340 / CP210x', GREY, FILL_N)
box(740, y1, 170, 96, 'PA10', 'USART1_RX', BLUE)
box(960, y1, 180, 96, 'USART1', '115200 8N1', BLUE)
box(1190, y1, 270, 96, '接收中断', 'HAL_UART_RxCpltCallback', GREEN, FILL_G, ts=20)

arrow(250, y1 + 48, 298, y1 + 48)
arrow(450, y1 + 48, 498, y1 + 48)
arrow(690, y1 + 48, 738, y1 + 48)
arrow(910, y1 + 48, 958, y1 + 48)
arrow(1140, y1 + 48, 1188, y1 + 48); label(1142, y1 - 22, '每收 1 字节')

# ---------- 右侧竖列 ----------
box(1190, 270, 270, 96, '环形缓冲区', '1024 字节（最多 1023）', GREEN, FILL_G, ts=20)
box(1190, 420, 270, 96, '主循环 App_Task', '每批最多 64 字节', GREEN, FILL_G, ts=20)

arrow(1325, y1 + 96, 1325, 268)
label(1336, 232, '写 head（__DMB 后）')
arrow(1325, 366, 1325, 418)
label(1336, 380, '读 tail')

# ---------- 下排：回传方向 ----------
y2 = 580
box(1190, y2, 270, 96, 'USART1 发送', 'HAL_UART_Transmit', ORANGE, FILL_O, ts=20)
box(960, y2, 180, 96, 'PA9', 'USART1_TX', ORANGE, FILL_O)
box(500, y2, 190, 96, '串口桥', '', GREY, FILL_N)
box(300, y2, 150, 96, 'USB 线', '板上 USB1', GREY, FILL_N)
box(40,  y2, 210, 96, '电脑 接收区', '看到的才是 STM32 发回的', ORANGE, FILL_O, ts=20)

arrow(1325, 516, 1325, 578)
arrow(1190, y2 + 48, 1142, y2 + 48)
arrow(960, y2 + 48, 692, y2 + 48)
arrow(500, y2 + 48, 452, y2 + 48)
arrow(300, y2 + 48, 252, y2 + 48)
label(700, y2 - 26, '返回方向（从右往左）', ORANGE)

# ---------- 说明 ----------
notes = [
    '① 电脑的 USB 不是 UART：中间必须有串口桥做协议与电平转换；程序只操作 USART1（PA9/PA10）。',
    '② 中断只做“收下并登记下一次”，真正发送在主循环；所以 main 停在断点时不会回显。',
    '③ 缓冲区把“中断快”和“发送慢”解耦；1023 字节只够约 89 ms 的持续高速输入，满了会丢新字节。',
]
yy = 720
for n in notes:
    d.text((42, yy), n, font=font(16), fill=(70, 70, 70))
    yy += 32

path = os.path.join(OUT, 'uart_data_flow.png')
img.save(path)
print('written', path)
