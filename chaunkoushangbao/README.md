# chaunkoushangbao — DHT11 + 串口上报实验工程

本工程由上一实验的「串口校时 + DHT11」工程（`wenshidushijian`）改造而来，
目标是把温度、湿度、时钟三类数据通过 **USART1** 上报到电脑，并保留
LCD 显示、数码管走时与 PE0/PE1/PE2 按键校时。

> 资料说明：实验手册提到的教师完整答案 `教师资料/参考工程/Spark_DHT11_Web`
> 在本机不存在，因此**上报协议由本工程自行定义**（ASCII 行协议），
> 你可以在第 4 节找到全部报文格式。若教师下发参考工程，按第 12 节替换即可。

---

## 1. 硬件与引脚

| 功能 | 引脚 | 说明 |
| --- | --- | --- |
| DHT11 数据 | PC13 | 开漏输出拉低 ≥18 ms 起始，之后切上升/下降沿中断测脉宽；外部 4.7 kΩ 上拉 |
| USART1 TX | PA9 | 115200 8N1，无流控 |
| USART1 RX | PA10 | 115200 8N1，无流控 |
| SWD | PA13 / PA14 | CMSIS-DAP 下载调试，与串口是两条独立通路 |
| 数码管 | FSMC Bank3 / NE3 | 段码 + 位选，TIM7（1 kHz）扫描 |
| LCD (ILI9341 320×240) | FSMC Bank4 / NE4 | 背光 PF12 |
| 校时按键 | PE0 / PE1 / PE2 | 内部上拉，按下为低；PE0=SEL，PE1=+1，PE2=-1 |
| 时钟源 | PH0 / PH1 | HSE 8 MHz 晶振 |

SWD 下载使用 PA13/PA14，**不要**把串口接在这两个脚上；改线前先断电。

## 2. 时钟与定时器（沿用共同硬件配置）

| 项目 | 值 |
| --- | --- |
| HSE | 8 MHz |
| PLL | M=4, N=168, P=2, Q=4 → SYSCLK 168 MHz |
| AHB / APB2 | 168 MHz |
| APB1 | 42 MHz，定时器时钟 84 MHz |
| Flash latency | 5 WS |
| TIM6 | PSC=8399, ARR=9999 → **1 Hz**，秒计数与 LCD 走时 |
| TIM7 | PSC=83, ARR=999 → **1 kHz**，数码管动态扫描 |

注意：时钟必须保持 HSE 8 MHz 方案，**不能**换回以前回显工程里的 HSI16 MHz，
否则 TIM6/TIM7 的分频参数全部失效，走时与扫描频率都会错。

## 3. 工程结构

```
chaunkoushangbao/
├─ Core/Inc, Core/Src        HAL 生成代码 + 本工程的 app_* 模块
│  ├─ app_clock.c            时钟数据结构、合法性检查、1 s 走时、按键改字段
│  ├─ app_proto.c            串口行协议：解析、ACK/ERR、周期上报、旧帧兼容
│  ├─ app_ui.c               LCD 界面（标题/时间/日期/温湿度/状态行）
│  ├─ app_key.c              PE0/PE1/PE2 校时按键（消抖 + 长按重复）
│  ├─ dht11.c                DHT11 非阻塞状态机（EXTI + DWT 测脉宽）
│  ├─ bsp_seg.c              FSMC 数码管
│  ├─ bsp_lcd.c, font.c      FSMC LCD 与字库
│  └─ main.c, gpio.c, usart.c, tim.c, fsmc.c …   CubeMX 生成的 HAL 初始化
├─ Drivers/                  CMSIS + STM32F4 HAL
├─ build/                    命令行 make 的产物（elf/hex/bin/map）
├─ tools/                    PC 端脚本（见第 8 节）
├─ chaunkoushangbao.ioc      CubeMX 配置（仅作配置依据，见下）
├─ Makefile                  命令行构建
└─ README.md
```

**关于 `.ioc`**：本工程的 `main.c` / `usart.c` 等不是 CubeMX 的
`USER CODE BEGIN/END` 分区写法（沿用底稿），所以**不要在 CubeMX 里直接
"GENERATE CODE" 覆盖 Core/**。`.ioc` 用来核对配置（时钟、GPIO、FSMC、
TIM6/TIM7、USART1、PE0/PE1/PE2），需要改配置时请在副本上生成再手工挑选
差异。工程名、`.project`、`.cproject`、Makefile 目标均已从旧名
`wenshidushijian` 改为 `chaunkoushangbao`。

`.ioc` 与上一实验工程的差异只有两处：工程名/文件名，以及新增的
PE0/PE1/PE2（`GPIO_Input` + 上拉，标签 `KEY_SEL/KEY_UP/KEY_DN`）。
本机没有跑通 CubeMX 的 headless 生成（`STM32CubeMX.exe -q` 加载后不出代码，
GUI 又需要人工操作），所以这份 `.ioc` **没有经过 CubeMX 重新生成验证**；
引脚清单已按关键行逐项对齐，若你在 CubeMX 里打开发现 PE0/PE1/PE2 未按
输入上拉显示，按第 1 节表格重新勾选即可。

## 4. 串口上报协议（ASCII 行，CRLF 结尾）

板子 → 电脑：

| 报文 | 何时出现 | 例子 |
| --- | --- | --- |
| `BOOT,<name>,<ver>,<cfg>` | 上电一次 | `BOOT,chaunkoushangbao,1.0,USART1 115200 8N1` |
| `ACK,<seq>,<detail>` | 每条命令一条 | `ACK,7,PONG`、`ACK,8,ENV` |
| `ERR,<seq>,<detail>` | 命令被拒 | `ERR,9,TIME,RANGE`、`ERR,10,CMD,UNKNOWN` |
| `ERR,0,<SRC>,<CODE>` | 板子主动报错 | `ERR,0,DHT11,READ`、`ERR,0,UART,3` |
| `ENV,<t>.<td>,<h>.<hd>,<STATUS>` | 每 2 s，或 `ENV?` | `ENV,25.3,60.1,OK` |
| `TIME,<YYYY-MM-DD hh:mm:ss>,<Weekday>` | 每 2 s，或 `TIME?` | `TIME,2026-12-01 16:02:22,Tuesday` |

`<seq>` 为 1…255 循环的应答序号，主动事件用 0。
`ENV` 读取失败时数值位写 `--`：`ENV,--,--,READ ERROR`。

电脑 → 板子：

| 命令 | 应答 |
| --- | --- |
| `PING` | `ACK,<seq>,PONG` |
| `ENV?` | `ACK,<seq>,ENV` 紧跟一行 `ENV,...` |
| `TIME?` | `ACK,<seq>,TIME` 紧跟一行 `TIME,...` |
| `HELP` / `HELP?` | `ACK,<seq>,ENV?,TIME?,TIME=YY,MM,DD,W,hh,mm,ss,PING` |
| `TIME=YY,MM,DD,W,hh,mm,ss` | 成功 `ACK,<seq>,TIME,OK,<新的完整时间>`；格式错 `ERR,<seq>,TIME,FORMAT`；越界/日期非法 `ERR,<seq>,TIME,RANGE` |
| 未知命令 | `ERR,<seq>,CMD,UNKNOWN` |

`W` 为星期：Monday=1 … Sunday=7。
`TIME=` 的 7 段必须是纯数字，多余的尾部字符按格式错误拒绝
（例如 `TIME=26,12,01,2,16,02,22x` → `TIME,FORMAT`）。

一段真实会话（`\r\n` 不可见）：

```
BOOT,chaunkoushangbao,1.0,USART1 115200 8N1
PING
ACK,1,PONG
TIME?
ACK,2,TIME
TIME,2026-12-01 16:02:22,Tuesday
TIME=26,12,01,2,16,05,00
ACK,3,TIME,OK,2026-12-01 16:05:00
TIME=26,13,01,2,16,05,00
ERR,4,TIME,RANGE
ENV?
ACK,5,ENV
ENV,25.3,60.1,OK
```

**旧二进制帧兼容**：以前 7 字节帧（年,月,日,星期,时,分,秒）仍然接受——
收到任一个非可打印 ASCII 字节即进入 7 字节捕获，凑满后校验并回**文本**
ACK（不再是过去的逐字节 01…07 计数）。300 ms 内没收满则 `ERR,0,BIN,ABORT`。

## 5. 构建

### 5.1 命令行（本机已验证）

```bat
cd /d E:\GitHubDesktopSetup-x64\xcc-embed-202402-2411020067\串口上报\chaunkoushangbao
set "MAKE=E:\stm32IDE\STM32CubeIDE_2.2.0\STM32CubeIDE\plugins\com.st.stm32cube.ide.mcu.externaltools.make.win32_2.2.200.202604021615\tools\bin\make.exe"
set "TOOLCHAIN=E:/stm32IDE/STM32CubeIDE_2.2.0/STM32CubeIDE/plugins/com.st.stm32cube.ide.mcu.externaltools.gnu-tools-for-stm32.14.3.rel1.win32_1.0.100.202602081740/tools"
"%MAKE%" TOOLCHAIN=%TOOLCHAIN% -j8
```

或者直接双击 `一键烧录验证.cmd`（编译 + 烧录 + 串口自检一条龙）。
`TOOLCHAIN` 必须用**正斜杠**，否则 GNU Make 会把反斜杠当转义。

构建结果（当前版本，本机实测）：

```
FLASH: 36176 B / 512 KB (6.90%)
RAM:    2968 B / 128 KB (2.26%)
产物: build/chaunkoushangbao.elf / .hex / .bin
```

`make clean` 在 PowerShell 下会失败（Makefile 用了 `rm -rf`，Windows 没有该命令），
需要清理时手工删除 `build` 目录。

### 5.2 STM32CubeIDE（手册要求的图形流程）

1. `File → Import → General → Existing Projects into Workspace`；
2. 选 **工程根目录**（含 `.project` / `.cproject` 的那一层），不要只选 `.ioc`；
   仅 `.ioc` 不是完整 IDE 工程，导入后不能直接编译；
3. IDE 2.2.0 也可以 `File → New → STM32 Project from Existing STM32CubeMX .ioc`，
   但那会重新生成代码——本工程不要走这条路，会覆盖 `Core/`；
4. 确认 `app_proto.c`、`app_key.c`、`dht11.c`、`bsp_*.c` 都在构建列表里；
5. `Project → Build Project`，控制台 0 error 0 warning；
6. 编译通过只说明构建成功，**必须**继续第 6、7 节做实板验证。

## 6. 烧录（CMSIS-DAP）

本板下载器是 CMSIS-DAP，不是 ST-LINK。用 CubeIDE 自带 OpenOCD 命令行：

```powershell
$ocdExe    = 'E:\stm32IDE\STM32CubeIDE_2.2.0\STM32CubeIDE\plugins\com.st.stm32cube.ide.mcu.externaltools.openocd.win32_2.4.500.202604080855\tools\bin\openocd.exe'
$stScripts = 'E:\stm32IDE\STM32CubeIDE_2.2.0\STM32CubeIDE\plugins\com.st.stm32cube.ide.mcu.debug.openocd_2.3.400.202606220929\resources\openocd\st_scripts'
Test-Path $ocdExe
Test-Path (Join-Path $stScripts 'target\stm32f4x.cfg')
& $ocdExe -s $stScripts -f interface/cmsis-dap.cfg -f target/stm32f4x.cfg `
    -c 'adapter speed 2000' -c 'init' -c 'cmsis-dap quirk enable' `
    -c 'program "build/chaunkoushangbao.elf" verify reset exit'
```

顺序不能变：**先 `init`，再 `cmsis-dap quirk enable`，最后 program/verify/reset**。
两个 `Test-Path` 都为 True 再执行。看到 `Verified OK` 才算写入成功；串口能打印
并不等于本次烧录成功（可能是旧固件在跑）。

> 路径提示：本工程当前放在 `...\串口上报\chaunkoushangbao`，路径里有中文。
> 已验证 OpenOCD 能烧中文路径，但 **`program "<elf>"` 里的路径必须用正斜杠**
> （`/`）：这条 `-c` 内容由 Tcl 解释，反斜杠会被当成转义吞掉，表现为
> `Error: couldn't open E:GitHubDesktopSetupx64...`。`tools/flash_verify.py`
> 已自动转成 `as_posix()` 形式。命令行构建不受中文路径影响（已实测）。

若下载器无响应：断开 USB 让板载下载器一起断电再插，或按主芯片复位键后重试；
不要同时开两个调试器占用同一个 CMSIS-DAP。也可以直接：

```bat
python tools\flash_verify.py
```

它会自动找 `build/` 或 `Debug/` 下最新的 ELF、自动找 OpenOCD 与 st_scripts，
按上面的顺序烧录，并检查日志里是否出现 `Verified OK`。

## 7. 验收顺序（本地 → 数据通路 → 电脑接口 → 手机）

| 阶段 | 操作 | 通过判据 |
| --- | --- | --- |
| 1 本地 | 上电，看 LCD 与数码管 | 标题 `DHT11 REPORT`；时间每秒进 1；数码管与 LCD 同步；日期/星期不变 |
| 2 本地 | 按 PE0 选字段，PE1/PE2 加减 | 状态行显示 `SET HOUR 09` 之类，时间立即变化，走时继续 |
| 3 数据通路 | DHT11 每 2 s 采样 | LCD 温度/湿度刷新；拔掉数据线后 2 s 内变 `READ ERROR`，恢复后回 `OK` |
| 4 电脑接口 | 打开串口助手 115200 8N1 | 上电见 `BOOT,...`，每 2 s 见 `ENV,...` 与 `TIME,...` |
| 5 电脑接口 | 发 `PING` / `TIME?` / `ENV?` / `TIME=` | 见第 4 节对应应答；非法值得到 `ERR,...` |
| 6 手机 | `python tools\web_report.py --port COM5`，手机同 Wi-Fi 打开 `http://<电脑IP>:8080` | 页面 1 s 刷新温湿度与时间；拔串口显示掉线并自动重连 |

完整的自动化检查：`python tools\serial_check.py --port COM5`（7 步，全过返回 0）。
更细的手动步骤见 `手动跑一遍.md`。

## 8. PC 端工具（`tools/`）

| 脚本 | 作用 |
| --- | --- |
| `flash_verify.py` | 烧录（OpenOCD + cmsis-dap quirk）+ 校验 `Verified OK` + 检查 BOOT/PING/TIME?/ENV? |
| `serial_check.py` | 纯串口链路自检 7 步，`--legacy` 可测旧 7 字节帧 |
| `send_time.py` | 把电脑当前时间下发给板子（`--set` 自定义，`--dry-run` 只打印） |
| `web_report.py` | 串口 → 网页：`0.0.0.0:8080` 手机可访问，`/api/state` 返回 JSON |
| `gen_font.py` / `preview_ui.py` | 字库生成与界面预览（开发用，不参与构建） |

依赖：`python -m pip install pyserial`（本机实测 pyserial 3.5；`web_report.py`
另用标准库 `http.server`，无需另装）。PyPI 直连不通时加
`-i https://pypi.tuna.tsinghua.edu.cn/simple`。未安装 pyserial 时脚本会明确
提示并以退出码 2 结束。

### 8.1 主机自测（不接板子也能跑）

`tools/host_test/` 把 `Core/Src/app_proto.c` **原样**编译到 PC 上，用
`stub/main.h`、`stub/usart.h` 顶掉 HAL，把 `HAL_UART_Transmit` 的输出抓到
内存缓冲区里逐行比对，覆盖：2 s 周期上报、PING/ENV?/TIME?/HELP、合法与
非法 `TIME=`、空行、超长行、旧 7 字节帧、二进制帧超时、DHT11 掉线与恢复、
负温度格式、序号 255 回绕。共 35 项检查。

```bat
cd tools\host_test
python -m ziglang cc -std=c11 -Wall -Wextra -I stub -I ..\..\Core\Inc ^
    test_proto.c ..\..\Core\Src\app_proto.c -o test_proto.exe
test_proto.exe
```

本机实测：0 warning，`== PASS: 0 failure(s) ==`，退出码 0。
需要编译器：`python -m pip install ziglang -i https://pypi.tuna.tsinghua.edu.cn/simple`
（公司/校园网直连 PyPI 可能超时，用镜像）。若已有 gcc/clang，把
`python -m ziglang cc` 换成 `gcc` 或 `clang` 即可。

注意：这个自测验证的是**协议逻辑**，`app_clock.c` 的闰年/合法性规则、
DHT11 时序、串口电气连接都不在覆盖范围内——那三项必须实板验证。

`web_report.py` 常用参数：

```bat
python tools\web_report.py --port COM5                 :: 固定端口
python tools\web_report.py                             :: 只有一个串口时自动选
python tools\web_report.py --http-port 8000 --bind 127.0.0.1
```

手机访问：`ipconfig` 查电脑 IPv4，手机浏览器打开 `http://192.168.x.x:8080`；
同一网段即可，不需要装 App。Windows 首次运行会弹防火墙授权，选允许专用网络。

## 9. 按键校时细节

- `PE0` 循环选择：时 → 分 → 秒 → 关闭；选中时状态行显示 `SET HOUR hh` 等；
- `PE1` +1、`PE2` -1，按住 250 ms 后自动重复（20 ms 消抖）；
- 改字段不会停止 TIM6 秒计数，写入时短暂屏蔽 TIM6 中断并清更新标志，
  避免"改到一半被秒进位覆盖"；
- 关闭选择后状态行恢复显示 DHT11 状态。

## 10. 资源占用与中断

| 项 | 使用 |
| --- | --- |
| TIM6 更新中断 | 1 Hz 秒走时（`HAL_TIM_PeriodElapsedCallback` → `AppClock_Tick1s`） |
| TIM7 更新中断 | 1 kHz 数码管扫描（→ `SEG_ScanISR`） |
| EXTI15_10 | PC13 DHT11 边沿，DWT 周期计数测脉宽 |
| USART1 中断 | 逐字节 `HAL_UART_Receive_IT` → `AppProto_RxISR`；错误回调清 ORE/NE/FE/PE 后重挂 |
| 主循环 | `AppProto_Task` / `DHT11_Task` / `AppKey_Task` / `AppUi_Task`，全部非阻塞 |

每个 IRQ 入口与 HAL 回调只保留一份，都在本工程自己的模块里（不在 `stm32f4xx_it.c` 重复定义）。

## 11. 已知限制 / 未测项

**已实板验证（2026-12-01，本机 CMSIS-DAP + COM5）**：
烧录 `Verified OK`；串口周期上报 `ENV,21.2,42.0,OK` 与
`TIME,2026-12-01 16:27:10,Tuesday` 正常；`tools/serial_check.py` 七步
全 PASS（PING/ENV?/TIME?/合法校时/非法校时/未知命令）；`web_report.py`
的 `/api/state` 返回实时温湿度与时钟、`/` 页面 200。
**仍未人工确认**：LCD 与数码管显示内容、PE0/PE1/PE2 按键手感与长按重复、
拔插 DHT11 的掉线恢复提示、手机在局域网内打开页面。

- DHT11 解码修正（实板首测发现）：原先是 `widths[0]` 当响应脉冲、`s_edge_count >= 41`
  就解码，但释放总线时产生的上升沿常被 EXTI 漏捕，`widths[0]` 拿到上一次采样的
  旧值（实测 3.39e8 周期 ≈ 2 s）导致一直 `READ ERROR`。现改为：`dht_bus_release()`
  里把 `s_rise_cycles` 锚定到释放瞬间，等 **42** 个下降沿再解码，用
  `widths[1]`（响应高电平 ≈80 µs）做同步校验、数据位从 `widths[2]` 开始。
  修正后实测 21.1~21.2 ℃ / 41~42 %RH，`ENV` 状态 `OK`。
- 没有 RTC：掉电后时间回默认值 `2026-11-28 09:41:33`（星期六，weekday=6），
  需要每次上电用 `TIME=` 或按键校时；
- 午夜只回零时间、不跨日期（与手册一致，不做日历进位）；
- 串口接收队列 128 字节，溢出时丢弃**新**字节并计数（`AppProto_GetDropCount`），
  连续高速灌数据时可能丢字节；
- DHT11 采样周期 2 s，低于该周期读取只会得到旧值（传感器本身限制）；
- 主机没有 C 编译器环境变量，协议逻辑用 `tools/host_test/` 的 PC 自测覆盖
  （见第 8.1 节，35 项全过）；实板串口已用 `tools/serial_check.py` 跑通（七步全 PASS）。

## 12. 与教师参考工程的差异（若拿到 `Spark_DHT11_Web`）

本机没有该参考工程，以下内容属于**本工程自定义**，对照时逐项核对：

1. 上报报文格式（第 4 节）：教师版若是二进制或别的字段顺序，以教师版为准，
   只需改 `Core/Src/app_proto.c` 的 `handle_line` / `fmt_env` / `fmt_time`；
2. `BOOT` 行与 `HELP` 文本内容；
3. 周期上报 2 s 的节奏；
4. 旧 7 字节帧兼容层（教师版可能已删除，可整段去掉）；
5. PE0/PE1/PE2 的按键语义（SEL/+/− 与长按重复）。

其余部分（时钟树、TIM6/TIM7、FSMC、DHT11 状态机、LCD 布局）与上一实验
一致，未改动。
