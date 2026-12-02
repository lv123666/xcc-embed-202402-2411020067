# 工程复现与提交说明（08-10_01_EXTI_TIM_Blink）

STM32F407ZET6 · K1(PE0/EXTI0) + L7(PF6) + TIM6 1 ms 应用节拍

本工程用 **STM32CubeMX 6.18.1** 生成（固件包 STM32Cube FW_F4 V1.28.3），IDE 为
**STM32CubeIDE 2.2.0**（内置 arm-none-eabi-gcc 14.3.1）。课程资料里 Keil 与 CubeIDE 两种工程
都用过，本机没有 Keil，因此用 CubeIDE 工程；`.ioc` 保留完整配置，需要时可在 CubeMX 中
把 Toolchain 改成 MDK-ARM 重新生成 Keil 工程，引脚/时钟/中断配置不变。

---

## 一、打开、编译、下载

1. CubeIDE：`File → Open Projects from File System…`，目录选本文件夹，Import。
2. `Project → Build Project`（已在本机用无头方式编译通过：0 error 0 warning，
   text 8848 B / data 12 B / bss 1668 B）。
3. 下载：目标板用板载 CMSIS-DAP，SWD 接口。**实测可用的命令**（CubeIDE 自带 OpenOCD，
   不需要装 Keil / PyOCD）：
   ```powershell
   $od = 'E:\stm32IDE\STM32CubeIDE_2.2.0\STM32CubeIDE\plugins\com.st.stm32cube.ide.mcu.externaltools.openocd.win32_2.4.500.202604080855\tools\bin\openocd.exe'
   $sc = 'E:\stm32IDE\STM32CubeIDE_2.2.0\STM32CubeIDE\plugins\com.st.stm32cube.ide.mcu.debug.openocd_2.3.400.202606220929\resources\openocd\st_scripts'
   & $od -s $sc -f interface/cmsis-dap.cfg -f target/stm32f4x.cfg `
        -c "program {Debug\08-10_01_EXTI_TIM_Blink.hex} verify reset exit"
   ```
   - 若用 Keil：CubeMX 里把 Toolchain 改为 MDK-ARM 生成工程，调试器选 CMSIS-DAP Debugger，
     接口 SWD，Flash Download 勾选 Reset and Run。
   - CubeIDE 的 **Debug 按钮**只认 ST-LINK/J-Link，连不上板载 DAP，别用；用上面的命令行。
4. 现象：上电 L7 常亮（常亮模式），按 K1 切换闪烁/常亮。

> 本机已用上面的 OpenOCD 命令完成烧录（`** Programming Finished **` / `** Verified OK **`），
> 并用同一路 SWD 读了 PF6 输出与 `s_app_ms` 得到实测周期（见报告第九节、`实测/` 目录）。
> 按键类测试需要人工按 K1，报告里对应行标注“待人工确认”，没有编造数据。

---

## 二、三个参数版本怎么复现

所有时间行为集中在 `Core/Inc/app.h` 的宏里，改一处即可：

| 版本 | 要改的地方 | 关键参数 | 预测现象 | 实测（报告 §9.2） |
|---|---|---|---|---|
| 基础版本（1 s 闪烁） | `app.h`：`APP_LED_FULL_PERIOD_MS 1000U`；`APP_MEASURE_START_BLINK 1` | PSC=83、ARR=999（TIM6 1 ms） | 每 500 ms 翻转，完整周期 1 s；消抖 20 ms | 翻转 500.3 ms / 完整 1000.5 ms |
| 任务3 验证（ARR=1999） | `08-10_01_EXTI_TIM_Blink.ioc` 中 `TIM6.Period=1999`，`APP_TICK_MS` **保持 1** | 更新周期 2 ms | 应用计数仍 +1/次，翻转变 1000 ms、完整周期 2 s、消抖变 40 ms | 翻转 1000.9 ms / 完整 2001.8 ms，`app_ms` 2 ms/次 |
| 任务3 补偿版（可选） | ARR=1999 且 `APP_TICK_MS 2U` | 更新周期 2 ms，计数补偿 | `app_ms` 重新等于真实毫秒，400 ms 仍是 400 ms | 翻转 200.4 ms / 完整 400.9 ms |
| 最终版本（400 ms 闪烁） | `app.h`：`APP_LED_FULL_PERIOD_MS 400U`，`APP_MEASURE_START_BLINK 0`（当前工程就是这个） | PSC=83、ARR=999 | 每 200 ms 翻转，完整周期 400 ms；消抖仍是 20 ms | 翻转 199.8 ms / 完整 399.6 ms |

改完 `.ioc` 后：CubeMX 里 `GENERATE CODE`（或命令行 `STM32CubeMX.exe -q 脚本`），
再在 CubeIDE 里 Build。改 `app.h` 宏则只需重新编译。

**验证完成后务必恢复**：`TIM6.Period=999`、`APP_TICK_MS 1U`，即 `app.h` 里
`APP_LED_FULL_PERIOD_MS` 是唯一与“业务速度”有关的量。

编译期自检：`APP_LED_FULL_PERIOD_MS` 必须是偶数，且“半周期”必须是 `APP_TICK_MS`
的整数倍，否则 `#error`，避免出现除不尽、实际周期与预期不符的情况。

---

## 三、目录结构

```
08-10_01_EXTI_TIM_Blink/
├── 08-10_01_EXTI_TIM_Blink.ioc     CubeMX 工程（PE0=GPXTI0 上拉下降沿、PF6 输出、TIM6 83/999）
├── .project / .cproject            CubeIDE 工程
├── Core/
│   ├── Inc/  main.h gpio.h tim.h app.h   ← app.h 是参数集中处
│   ├── Src/  main.c gpio.c tim.c stm32f4xx_it.c
│   │        app.c（应用层：消抖、模式、LED 调度、HAL 回调）
│   └── Startup/startup_stm32f407zetx.s
├── Drivers/                        HAL + CMSIS（CubeMX 生成）
├── Debug/                          编译产物：.elf .hex .bin .map .list
├── 仿真验证/
│   ├── app_sim.py                  app.c 行为级仿真（8 个场景，输出 sim_result.json）
│   ├── draw_figures.py             生成两张时序图
│   ├── sim_result.json             仿真结果数据
│   └── figures/                    sim_fig1_debounce_mode.png、sim_fig2_period_compare.png
├── tools/
│   ├── detect_probe.ps1            检测 CMSIS-DAP/DAPLink/可移动盘与已装烧录工具
│   ├── flash_pyocd.ps1             PyOCD 一键烧录 + 复位（无 Keil 时用）
│   ├── measure_flow.ps1            构建→objcopy→查 TIM6→烧录→SWD 采样 一条龙（实测用）
│   └── sample_run.tcl              OpenOCD 采样脚本（读 GPIOF->ODR 与 s_app_ms）
├── 实测/
│   ├── *.log                       SWD 原始采样日志（M1/M2/M3/M5）
│   ├── analyze_log.py              算翻转间隔、完整周期、节拍速率
│   ├── plot_measured.py            画图 3（四段 PF6 波形对比）
│   └── figures/measured_pf6_waveforms.png
├── 烧录与实测_操作步骤.md            上板下载、测周期、填实测表的完整步骤
├── 实验报告_按键中断与定时控制实验.md
└── README_复现与提交说明.md
```

## 四、怎么验证（编译 / 仿真 / 实板实测）

```powershell
# 1) 编译（CubeIDE 无头构建，本机已验证通过）
& 'E:\stm32IDE\STM32CubeIDE_2.2.0\STM32CubeIDE\stm32cubeidec.exe' -nosplash `
  -application org.eclipse.cdt.managedbuilder.core.headlessbuild `
  -data <工作区> -import <本工程目录> -build '08-10_01_EXTI_TIM_Blink/Debug'

# 2) 行为级仿真（验证消抖、长按、抖动、周期、ARR 影响）
& 'E:\deepseek\resources\runtime\primary-runtime\dependencies\python\python.exe' .\仿真验证\app_sim.py

# 3) 出图
& ...python.exe .\仿真验证\draw_figures.py

# 4) 实板：一条命令完成 构建→objcopy→查寄存器→烧录→SWD 采样
powershell -ExecutionPolicy Bypass -File tools\measure_flow.ps1 -Case M1
& ...python.exe .\实测\analyze_log.py .\实测\m1_blink400_arr999.log

# 5) 画实测图（图 3）
& ...python.exe .\实测\plot_measured.py
```

实测结果（SWD，采样约 31 ms）：M3 基础版 500.3 / 1000.5 ms；M2 ARR=1999 未补偿
1000.9 / 2001.8 ms（`app_ms` 2 ms/次）；M1 最终版 199.8 / 399.6 ms；M5 补偿版
200.4 / 400.9 ms；M4 交付固件上电常亮、节拍 999.8 次/s。详见报告第九节。

## 五、已知限制

- 实板周期已测（报告 §9.2/§9.3，原始日志与寄存器读回都在仓库里）；**按键类项目**
  （单次按下、连续 5 次、长按 2 s、闪烁中按键）需要人工按 K1，本机调试器在测完周期后掉线
  （`unable to find a matching CMSIS-DAP device`），这几项标注“待人工确认”，预期值由算法仿真给出。
- SWD 采样间隔约 31 ms、边沿有 ±30 ms 量化误差：**平均周期可信，单次间隔不可较真**；
  它不是示波器波形，也不测 LED 亮度/上升时间。
- 本工程按 STM32CubeIDE 组织；若课程要求 Keil，用同一个 `.ioc` 重新生成 MDK-ARM 工程即可，
  用户代码只需把 `Core/Src/app.c`、`Core/Inc/app.h` 加入，并把 `main.c` 的三个
  USER CODE 块（`#include "app.h"`、`App_Init(); HAL_TIM_Base_Start_IT(&htim6);`、`App_Task();`）
  抄过去。
- CubeIDE 没有指令级模拟器；这里说的“仿真”是 **算法级行为仿真**（用 Python 复刻 app.c 的
  判定逻辑），不是芯片时序仿真。
- `APP_MEASURE_START_BLINK` 是**测量开关**（1 = 上电直接进闪烁，便于采波形），
  交付/验收保持 **0**；它不影响按键切换与周期计算。

---

## 六、提交包

提交包在本工程**上一级目录**：

```
E:\GitHubDesktopSetup-x64\xcc-embed-202402-2411020067\班级_学号_姓名_按键中断与定时控制实验.zip
```

内容与归属：

| 包内路径 | 内容 |
|---|---|
| `08-10_01_EXTI_TIM_Blink/` | 完整工程（`.ioc`、`.project`、`.cproject`、`Core/`、`Drivers/`、`Debug/` 里的 `.elf/.hex/.bin/.map`） |
| `08-10_01_EXTI_TIM_Blink/实验报告_按键中断与定时控制实验.md` | 实验报告（含 §9 实测数据与寄存器读回） |
| `08-10_01_EXTI_TIM_Blink/仿真验证/` | 仿真脚本、`sim_result.json`、两张时序图 |
| `08-10_01_EXTI_TIM_Blink/实测/` | SWD 原始日志、`analyze_log.py`、`plot_measured.py`、图 3 |
| `08-10_01_EXTI_TIM_Blink/tools/` | 检测/烧录/测量脚本 |
| `08-10_01_EXTI_TIM_Blink/README_复现与提交说明.md` | 本说明 |

包已做过校验：解压到临时目录后重新无头编译 **0 error / 0 warning**，大小
`text 8848 B / data 12 B / bss 1668 B`，与源目录一致。为控制体积，包里**没有** `.o/.d`
中间文件（重新 Build 会自动生成）。

**提交前还需要你补三样**：① 把压缩包名里的“班级_学号_姓名”改成真实信息；② 报告封面填
班级/学号/姓名；③ 人工按 K1 填报告 §9.4 的第 2/3/4/9 项，并录 60~90 s 演示视频
（周期数据已由 SWD 实测，视频主要展示模式切换与长按不重复切换）。

---

## 七、上板下载（最快三条路）

完整步骤、接线核对、故障排查见 **`烧录与实测_操作步骤.md`**。先跑一次检测：

```powershell
powershell -ExecutionPolicy Bypass -File tools\detect_probe.ps1
```

| 电脑认到什么 | 怎么下载 |
|---|---|
| 设备管理器有 `CMSIS-DAP`/`DAPLink` | **最快**：用 CubeIDE 自带 OpenOCD（§一 的那条 `openocd.exe ... program {...} verify reset exit`，已实测通过）；**有 Keil**：`.ioc` 改 MDK-ARM → Generate → 把 `Core\Src\app.c` 加进 Keil 工程 → CMSIS-DAP Debugger + SWD + Reset and Run → **F8**；**想用 pyocd**：`powershell -ExecutionPolicy Bypass -File tools\flash_pyocd.ps1 -Install` 之后 `... tools\flash_pyocd.ps1` |
| 资源管理器出现 `DAPLINK`/`MBED` 盘 | 把 `Debug\08-10_01_EXTI_TIM_Blink.bin` 复制到盘根目录 |
| 什么也没有 | 查 USB 口与数据线、SWD 四线、板子供电；或接 ST-LINK 用 CubeIDE / STM32CubeProgrammer |

注意：CubeIDE 2.2.0 的 **Debug 按钮**只认 ST-LINK/J-Link，连不上板载 CMSIS-DAP；
但它**自带的 OpenOCD 0.12.0 支持 CMSIS-DAP**，命令行烧录已验证可用（见 `烧录与实测_操作步骤.md` 路线 C）。
