# 从 CubeMX 到 CubeIDE：wenshidushijian 完整流程

> 适用：STM32F407ZET6 / HAL / CubeMX 6.18.1 / CubeIDE 2.2.0。
> 目标配置与之前能跑的工程一致：USART1 校时协议、TIM6 软件时钟、TIM7 数码管、
> PC13 DHT11（EXTI+DWT）、FSMC Bank3/Bank4 双片选、LCD 320×240。

## 0. 先看两件事

1. 当前 `E:\GitHubDesktopSetup-x64\xcc-embed-202402-2411020067\wenshidushijian` 已被清空
   （2026-11-28 17:15），原来的 `wenshidushijian-cubeide.zip` 也不在里面了。
   回收站里还能看到 `wenshidushijian` 文件夹：需要旧的应用层代码时，
   右键“还原”后从 zip 里取 `Core/Src` 的 `app_*`、`dht11.c`、`bsp_*`、`font.c` 和 `Core/Inc` 头文件。
2. 本流程只负责 **CubeMX 生成的外设初始化**。协议、DHT11、LCD、数码管、字库属于应用层，
   CubeMX 不会生成，需要第 6 节单独放回。

---

## 1. 新建工程

CubeMX → `File → New Project`：

- Part Number 搜 `STM32F407ZET6`（LQFP144）。若想用满实测的 1 MB Flash，选 `STM32F407ZGT6`；
  课程按 ZET6 的 512 KB 就够（当前固件约 30 KB）。
- 双击选中 → `Start Project`。

`Project Manager → Project`：

| 项 | 值 |
| --- | --- |
| Project Name | `wenshidushijian` |
| Project Location | `E:\GitHubDesktopSetup-x64\xcc-embed-202402-2411020067` |
| Application Structure | `Advanced`（生成 Core/Drivers 目录） |
| Toolchain / IDE | `STM32CubeIDE` |
| Generate Under Root | 勾选 |

固件包选 `STM32Cube FW_F4 V1.28.3`（与之前一致）。

---

## 2. 时钟与系统

`Pinout & Configuration`：

1. `System Core → RCC → HSE`：`Crystal/Ceramic Resonator`。
2. `System Core → SYS → Debug`：`Serial Wire`；`Timebase Source`：`SysTick`。
3. `Clock Configuration` 页：

```
HSE = 8 MHz
PLL Source = HSE
PLLM = 4      → 2 MHz
PLLN = 168    → 336 MHz VCO
PLLP = 2      → 168 MHz SYSCLK
PLLQ = 4      → 84 MHz（USB/SDIO，本工程不用）
System Clock Mux = PLLCLK
AHB Prescaler = /1   → HCLK 168 MHz
APB1 Prescaler = /4  → 42 MHz（TIM6/7 定时器时钟 84 MHz）
APB2 Prescaler = /2  → 84 MHz
Flash Latency = 5 WS
```

4. `System Core → NVIC`：Priority Group 选 `4 bits for pre-emption priority`（组 4）。

---

## 3. 外设与引脚

### 3.1 引脚总表（29 个）

| 引脚 | 信号 | 模式/说明 |
| --- | --- | --- |
| PH0 / PH1 | RCC_OSC_IN / OUT | HSE 8 MHz 晶振 |
| PA9 / PA10 | USART1_TX / RX | AF7，115200 8N1 |
| PA13 / PA14 | SYS_JTMS-SWDIO / JTCK-SWCLK | SWD 调试 |
| PC13 | GPIO_EXTI13 | 双边沿，上拉，Label `DHT11_DQ` |
| PF12 | FSMC_A6 | LCD 命令/数据选择 |
| PE7–PE15 | FSMC_D4–D12 | 16 位数据 |
| PD0 / PD1 | FSMC_D2 / D3 | 数据 |
| PD8 / PD9 / PD10 | FSMC_D13 / D14 / D15 | 数据 |
| PD14 / PD15 | FSMC_D0 / D1 | 数据 |
| PD4 / PD5 | FSMC_NOE / NWE | 读/写选通 |
| PG10 | FSMC_NE3 | 数码管片选 |
| PG12 | FSMC_NE4 | LCD 片选 |

> 引脚由 CubeMX 自动分配；若 PG10/PG12 被当成普通 GPIO，右键改成
> `FSMC_NE3` / `FSMC_NE4`。

### 3.2 USART1

`Connectivity → USART1 → Mode: Asynchronous`

| 参数 | 值 |
| --- | --- |
| Baud Rate | 115200 |
| Word Length | 8 Bits |
| Parity | None |
| Stop Bits | 1 |
| Hardware Flow Control | None |
| Oversampling | 16 |

`NVIC Settings`：勾选 `USART1 global interrupt`，抢占优先级 **1**。

### 3.3 TIM6（1 Hz 软件时钟）

`Timers → TIM6`：`Activated`

| 参数 | 值 |
| --- | --- |
| Prescaler (PSC) | 8399 |
| Counter Period (ARR) | 9999 |
| auto-reload preload | Enable |

84 MHz / (8399+1) / (9999+1) = **1 Hz**。
`NVIC Settings`：勾选 `TIM6 global interrupt`，优先级 **0**。

### 3.4 TIM7（数码管扫描）

`Timers → TIM7`：`Activated`

| 参数 | 值 |
| --- | --- |
| Prescaler | 83 |
| Counter Period | 999 |

84 MHz / 84 / 1000 = **1 kHz**。
`NVIC Settings`：勾选 `TIM7 global interrupt`，优先级 **2**。

### 3.5 PC13（DHT11）

`System Core → GPIO` 里选中 PC13：

| 项 | 值 |
| --- | --- |
| GPIO mode | External Interrupt Mode with Rising/Falling edge trigger detection |
| GPIO Pull-up/Pull-down | Pull-up |
| User Label | `DHT11_DQ` |

`NVIC` 里勾选 `EXTI line[15:10] interrupts`，优先级 **1**。

### 3.6 FSMC（LCD + 数码管）

`Connectivity → FSMC`，分别启用 **NOR/SRAM3**（NE3）和 **NOR/SRAM4**（NE4）：

| 项 | Bank3（数码管） | Bank4（LCD） |
| --- | --- | --- |
| Chip Select | NE3 (PG10) | NE4 (PG12) |
| Memory type | SRAM | SRAM |
| Data width | 16 bits | 16 bits |
| Write operation | Enabled | Enabled |
| Extended mode | Enabled | Enabled |
| Address setup (R/W) | 0 | 15 |
| Address hold (R/W) | 15 | 15 |
| Data setup (R/W) | 15 | 60 |
| Bus turn around | 0 | 0 |
| CLK division | 16 | 16 |
| Data latency | 17 | 17 |
| Access mode | A | A |
| Address setup (Write) | 0 | 9 |
| Address hold (Write) | 15 | 15 |
| Data setup (Write) | 15 | 8 |

> 扩展模式（Extended mode）下，Read/Write timing 与 Write timing 是两组；
> 上面最后三行就是 Write timing。

---

## 4. Project Manager 设置

`Project Manager`：

- `Project`：见第 1 节；`Linker Settings` → Minimum Heap Size `0x200`，Stack Size `0x400`。
- `Code Generator`：
  - ✅ Copy only the necessary library files
  - ✅ Generate peripheral initialization as a pair of `.c/.h` files per peripheral
  - ✅ Keep User Code when re-generating
  - ✅ Delete previously generated files when not re-generated
- `Advanced Settings`：确认 `FSMC`、`TIM`、`SRAM` 等 HAL 模块被勾选（CubeMX 会按外设自动勾）。
- `Project Manager → Project` 底部固件包版本选 `V1.28.3`。

> 若重新生成后编译报 `HAL_TIM_MODULE_ENABLED` / `HAL_SRAM_MODULE_ENABLED` 未定义，
> 到 `Core/Inc/stm32f4xx_hal_conf.h` 把对应宏取消注释。

---

## 5. 生成代码

点右上角 `GENERATE CODE`。

- 生成完点 `Open Project`，CubeIDE 会直接打开工程；也可稍后手动导入。
- 先生成、先编译一次空工程，确认 0 errors，再放应用层，便于定位是配置问题还是代码问题。

生成后 `Core/Src` 里应有：`main.c`、`gpio.c`、`tim.c`、`usart.c`、`fsmc.c`、
`stm32f4xx_hal_msp.c`、`stm32f4xx_it.c` 等。

---

## 6. 放回应用层

从还原的 zip 里把下面文件复制到新工程的 `Core/Src` / `Core/Inc`：

```
Core/Src/app_clock.c   Core/Inc/app_clock.h
Core/Src/app_proto.c   Core/Inc/app_proto.h
Core/Src/app_ui.c      Core/Inc/app_ui.h
Core/Src/dht11.c       Core/Inc/dht11.h
Core/Src/bsp_lcd.c     Core/Inc/bsp_lcd.h
Core/Src/bsp_seg.c     Core/Inc/bsp_seg.h
Core/Src/font.c        Core/Inc/font.h
```

### 6.1 关键：`usart.c` 的自定义代码要单独放

CubeMX 重新生成会覆盖 `usart.c`，原来里面的

- `__io_putchar()`（printf 重定向）
- `HAL_UART_RxCpltCallback()`
- `HAL_UART_ErrorCallback()`
- `AppUart_StartRx()`

会消失。做法：新建 `Core/Src/app_uart.c` + `Core/Inc/app_uart.h`，把上面四段搬过去
（`app_uart.c` 里 `extern UART_HandleTypeDef huart1;`），然后 `app_proto.c` 里包含
`app_uart.h`。**不要**用旧的 `usart.c` 覆盖新生成的 `usart.c`，否则 `MX_USART1_UART_Init()` 会丢。

### 6.2 `main.c` 只用 USER CODE 块

```c
/* USER CODE BEGIN Includes */
#include "app_clock.h"
#include "app_proto.h"
#include "app_ui.h"
#include "dht11.h"
#include "bsp_seg.h"
/* USER CODE END Includes */

/* USER CODE BEGIN 2 */
AppClock_Init();
DHT11_Init();
SEG_Init();
AppUi_Init();
AppProto_Init();          /* 最后开 USART 接收 */
HAL_TIM_Base_Start_IT(&htim6);
HAL_TIM_Base_Start_IT(&htim7);
/* USER CODE END 2 */

while (1)
{
  /* USER CODE BEGIN 3 */
  AppProto_Task();
  DHT11_Task();
  AppUi_Task();
  /* USER CODE END 3 */
}
```

其余 `MX_*_Init()` 的顺序保持 CubeMX 生成的顺序即可。

---

## 7. CubeIDE 导入、编译、烧录

1. CubeMX 点 `Open Project`，或 CubeIDE：`File → Import → General → Existing Projects into Workspace`，
   选 `wenshidushijian` 目录。
2. 锤子 Build，确认 `Debug/wenshidushijian.elf` 生成、0 errors。
3. 调试配置：
   - 若原来的 `wenshidushijian Debug` 还在，直接 `Run → Debug Configurations → … → Debug`。
   - 重新生成后 `.cproject` 的 build configuration id 可能变化，旧配置会报
     “build configuration not found”。删掉旧配置，右键工程 →
     `Debug As → STM32 Cortex-M C/C++ Application` 新建一个。
   - Debugger 选 **OpenOCD + CMSIS-DAP**（不要用默认 ST-LINK），SWD，2 MHz；
     复位方式 `none + SYSRESETREQ`，或直接指定 `wenshidushijian Debug.cfg`。
4. 首次停在 `main`，按 **F8** 继续。看完现象点 **Disconnect**（不要 Terminate，否则内核被 halt）。

---

## 8. 验证

串口 **COM5，115200 8N1，HEX**：

```
发送 1A 0B 1C 06 09 29 21   → 期望 01 02 03 04 05 06 07
```

- LCD：`DHT11 CLOCK`、`2026-11-28 Saturday 09:41:33`、`TEMP/HUM`、`OK/TIME SET/READ ERROR`。
- 数码管：`HH:MM:SS` 每秒走。
- 非法帧 `FF 0D 20 09 1A 3C 3C`：回 7 个 ACK，但时间不变、状态 `INVALID PACKET`。

---

## 9. 易错点

| 现象 | 原因 |
| --- | --- |
| `FSMC_NORSRAM_Init` 未定义 | `HAL_SRAM_MODULE_ENABLED` 没开，或 `stm32f4xx_ll_fsmc.c` 没加进工程 |
| 串口收不到回调 | USART1 的 NVIC 全局中断没勾 |
| 时间不走 | TIM6 的 NVIC 没勾，或 PSC/ARR 不是 8399/9999 |
| 数码管不亮/乱码 | PG10 不是 NE3、扩展时序没填、共阴/共阳或锁存方式与假设不同 |
| LCD 白屏 | LCD 不是 ILI9341，或 RS 不是 A6，或 NE4 不是 PG12 |
| DHT11 一直 READ ERROR | PC13 没上拉/没双边沿，或模块没接、上电不足 2 s |
| Debug 报找不到配置 | 重新生成后 `.cproject` 的 config id 变了，按第 7 节重建 |
| 程序跑一下就停在 HardFault | 先确认 BOOT0=0、3.3 V；再看 `Debug` 里的调用栈 |

> 应用层代码如果找不回来，告诉我，我可以按原来的设计（协议/时钟/DHT11/LCD/数码管）重写一份放回去。
