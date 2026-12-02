# UART_Echo 复现与提交说明

串口双向通信实验（STM32F407ZET6）：上电发一行启动提示，电脑发什么字节就原样返回什么字节。
实现方式：USART1 接收中断 + 1024 字节环形缓冲区 + 主循环分批发送（每批最多 64 字节）。

**工程位置**：`E:\GitHubDesktopSetup-x64\xcc-embed-202402-2411020067\chuankouhuixian\UART_Echo`

CubeMX 工程（`UART_Echo.ioc` + `Core/` + `Drivers/` + 生成脚本 `cubemx_gen.txt`）与
CubeIDE 工程（`.project` / `.cproject` / `.settings/`）都在**这一个目录**里，可以直接导入、编译、重生成。
`Core/Src/app.c`、`Core/Inc/app.h` 是本实验自己写的应用层，不属于 CubeMX 生成内容，重新生成不会被覆盖。

## 一、环境与约定

| 项 | 值 |
|---|---|
| 芯片 | STM32F407ZET6（火星开发板） |
| 时钟 | **HSI 16 MHz，不启用 PLL**（本实验统一约定） |
| 串口 | USART1：PA9=TX，PA10=RX，115200 / 8 / N / 1 / 无流控 |
| 调试 | 板载 CMSIS-DAP，SWD：PA13/PA14 |
| 工具链 | STM32CubeMX 6.18.1 + STM32CubeIDE 2.2.0（GCC 14.3）+ FW_F4 V1.28.3 |
| 串口助手 | WCHSerialPort（文本 UTF-8；二进制测试切 HEX） |

## 二、编译

### 方式 A：STM32CubeIDE 图形界面

1. `File → Import → General → Existing Projects into Workspace`，选择本目录 `UART_Echo`；
2. 选中工程 → 右键 `Build Project`（或锤子图标）；
3. 输出在 `Debug\UART_Echo.elf` / `.hex` / `.bin`。

### 方式 B：命令行（无界面，可脚本化）

```powershell
& 'E:\stm32IDE\STM32CubeIDE_2.2.0\STM32CubeIDE\stm32cubeidec.exe' `
  -nosplash -application org.eclipse.cdt.managedbuilder.core.headlessbuild `
  -data "$env:TEMP\cubeide_ws_uart" -build UART_Echo/Debug
```

已验证结果：`Build Finished. 0 errors, 0 warnings`；text 11344 / data 12 / bss 2684。

### 重新生成（改 .ioc 后）

```powershell
& 'E:\STM32\STM32CubeMX.exe' -q 'E:\GitHubDesktopSetup-x64\xcc-embed-202402-2411020067\chuankouhuixian\UART_Echo\cubemx_gen.txt'
```

注意：CubeMX 会覆盖 `Core/Src/main.c` 中 `USER CODE` 区域以外的内容；`app.c/app.h` 是自己新增的文件，不受影响。

## 三、烧录

板载 CMSIS-DAP 用 CubeIDE 自带的 OpenOCD 即可（CubeIDE 的 Debug 按钮只认 ST-LINK/J-Link，不能直接选板载 DAP）：

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\tools\flash_openocd.ps1
```

脚本内部等价于：

```powershell
$od = 'E:\stm32IDE\STM32CubeIDE_2.2.0\STM32CubeIDE\plugins\com.st.stm32cube.ide.mcu.externaltools.openocd.win32_2.4.500.202604080855\tools\bin\openocd.exe'
$sc = 'E:\stm32IDE\STM32CubeIDE_2.2.0\STM32CubeIDE\plugins\com.st.stm32cube.ide.mcu.debug.openocd_2.3.400.202606220929\resources\openocd\st_scripts'
& $od -s $sc -f interface/cmsis-dap.cfg -f target/stm32f4x.cfg `
  -c "program {E:\...\UART_Echo\Debug\UART_Echo.hex} verify reset exit"
```

成功标志：`** Verified OK **`、`** Resetting Target **`。
若报 `unable to find a matching CMSIS-DAP device`：换 USB 口/换线/按板子复位；若报 `Error connecting DP`：加
`-c "reset_config srst_only srst_nogate connect_assert_srst"` 再试。

## 四、上机测试

1. 插 USB 后确认两个设备都出现：CMSIS-DAP（调试）与一个 COM 口（串口桥）；
2. 打开 WCHSerialPort，选该 COM 口，`115200 8N1 无流控`，文本模式编码选 UTF-8；
3. 按主芯片复位键 → 接收区应出现 `STM32 UART echo ready` 并换行（23 字节）；
4. 关闭“尾部添加”，发送 `hello` → 应原样返回（5 字节）；
5. 依次测试 `A` / `12345` / `hello`（不复位，验证可连续回显）；
6. 发送 `你好` → 返回 6 字节（UTF-8）；
7. 切 HEX 发送 `00 01 7F 80 FF` → 原样返回 5 字节；
8. 文本模式 + 发送端加 CRLF，连发两次 `hello` → 接收区分两行；
9. 退出调试、重新上电，重连串口、按复位，再发 `hello` → 仍正常。

也可以先用脚本做字节级核对（等价于手动发送，但不能代替串口助手截图）：

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\tools\echo_test.ps1 -Port COM5
```

脚本会打印每组的发送/接收十六进制与 PASS/FAIL，日志写到 `实测\`。

## 四·补、现场演示

按 `演示脚本_串口回显.md` 走：复位看提示 → hello/中文/HEX/CRLF 四组 → 关本地回显并用 `tools\read_counters.ps1` 读芯片计数证明不是电脑自回显。

## 五、目录结构

```
UART_Echo\
├─ UART_Echo.ioc                 CubeMX 工程（HSI 16 MHz、USART1、NVIC）
├─ .project / .cproject          CubeIDE 工程（Debug/Release）
├─ Core\
│  ├─ Inc\  main.h gpio.h usart.h stm32f4xx_it.h stm32f4xx_hal_conf.h app.h
│  ├─ Src\  main.c gpio.c usart.c stm32f4xx_it.c stm32f4xx_hal_msp.c app.c ...
│  └─ Startup\startup_stm32f407zetx.s
├─ Drivers\                      CMSIS + STM32F4 HAL（FW_F4 V1.28.3）
├─ Debug\                        UART_Echo.elf / .hex / .bin
├─ tools\
│  ├─ flash_openocd.ps1          用 CubeIDE 自带 OpenOCD 烧录
│  ├─ read_counters.ps1          读芯片内部收发计数（SWD，作为独立证据）
│  └─ echo_test.ps1              6 组用例的收发与逐字节比对
├─ 演示脚本_串口回显.md          5–8 分钟现场演示流程
├─ 演示\figures\uart_data_flow.png  数据通路图
├─ 实验报告_串口双向通信.md
└─ README_复现与提交说明.md
```

## 六、可调参数（都在 `Core/Inc/app.h`）

| 宏 | 默认 | 作用 |
|---|---|---|
| `APP_RX_BUF_SIZE` | 1024 | 环形缓冲区大小，必须是 2 的幂 |
| `APP_TX_BATCH_MAX` | 64 | 主循环一次最多发送多少字节 |
| `APP_TX_TIMEOUT_MS` | 100 | 阻塞发送超时（ms） |
| `APP_BANNER_TEXT` | `"STM32 UART echo ready"` | 启动提示；选做 1 改这里加学号姓名 |

改完宏要重新编译（头文件不含 .c 的 mtime 依赖问题，直接构建即可）。

## 七、已知限制与说明

- 本机整理提交包时**没有连接开发板**（无 CMSIS-DAP、无 COM 口），因此报告中“脚本收发/串口助手”列留空，未把推算值写成实测值；
- CubeMX 对 8 位/无校验/1 停止位不写显式赋值（HAL 结构体零初始化即为 8N1），`.ioc` 中保留参数供复查；
- 缓冲区满时丢弃新字节并累加 `s_rx_overflow`（不覆盖未发送数据），持续高速发送仍可能丢包，这是设计取舍；
- 中文不依赖 STM32 识别：程序只搬运字节，显示成汉字是电脑端按 UTF-8 解码的结果；串口助手必须选 UTF-8，否则会显示乱码。
