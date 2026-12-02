/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file    app.h
  * @brief   按键中断 + 定时器节拍的 LED 应用层接口。
  *
  * 本文件不属于 CubeMX 生成内容，按课程工程习惯放在 Core/Inc 下，
  * 由 main.c 的应用区调用。
  ******************************************************************************
  */
/* USER CODE END Header */

#ifndef __APP_H__
#define __APP_H__

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>

/* ------------------------------------------------------------------------- */
/* 应用参数：修改时间行为只需要改这里                                          */
/* ------------------------------------------------------------------------- */

/* TIM6 更新中断的实际周期（ms）。
 * 基础配置：TIM6 输入 84 MHz，PSC=83，ARR=999
 *   T = (83+1) * (999+1) / 84 MHz = 1 ms
 * 验证配置：ARR=1999 时 T = (83+1) * (1999+1) / 84 MHz = 2 ms，
 *   必须把 APP_TICK_MS 改成 2，app_ms 才仍然等于真实毫秒数。 */
#define APP_TICK_MS               1U

/* LED 完整闪烁周期（ms），翻转间隔 = 该值的一半。
 * 基础版本：1000U（500 ms 翻转一次）
 * 最终版本：400U （200 ms 翻转一次） */
#define APP_LED_FULL_PERIOD_MS    400U

/* 消抖采样时间（ms）：每个应用节拍采样一次 PE0，
 * 连续“20 ms 对应的节拍数”次同一电平才确认按下/释放。
 * 用 ms 定义而不是直接写次数，这样把 APP_TICK_MS 改成 2 时，
 * 消抖仍保持 20 ms，不会跟着节拍一起变成 40 ms。 */
#define APP_DEBOUNCE_MS           20U

/* 按键“已识别”反馈时间（ms）：确认一次按下后，先让 LED 熄灭这么一小段，
 * 再按新模式继续工作。作用是让人立刻知道“这次按下被接受了”。
 * 原因：闪烁模式下亮/灭各占 200 ms，如果按下时 LED 正好是亮的，
 * 只切到常亮并不会马上有可见变化（灯本来就在亮），操作者难以判断因果；
 * 60 ms 的熄灭脉冲短到不影响闪烁周期的观察，又能给出确定的即时反馈。 */
#define APP_KEY_ACK_MS            60U

/* 由上面参数推导出的时间量 */
#define APP_LED_HALF_PERIOD_MS    (APP_LED_FULL_PERIOD_MS / 2U)
#define APP_LED_HALF_PERIOD_TICKS (APP_LED_HALF_PERIOD_MS / APP_TICK_MS)
#define APP_DEBOUNCE_TICKS        (APP_DEBOUNCE_MS / APP_TICK_MS)
#define APP_KEY_ACK_TICKS         (APP_KEY_ACK_MS / APP_TICK_MS)

#if ((APP_LED_FULL_PERIOD_MS % 2U) != 0U)
#error "APP_LED_FULL_PERIOD_MS must be even"
#endif
#if ((APP_LED_HALF_PERIOD_MS % APP_TICK_MS) != 0U)
#error "half blink period must be an integer number of app ticks"
#endif
#if ((APP_DEBOUNCE_MS % APP_TICK_MS) != 0U)
#error "debounce time must be an integer number of app ticks"
#endif
#if ((APP_KEY_ACK_MS % APP_TICK_MS) != 0U)
#error "key acknowledge time must be an integer number of app ticks"
#endif

/* LED 模式编号（与实验任务表一致） */
#define APP_MODE_STEADY  0U   /* 常亮 */
#define APP_MODE_BLINK   1U   /* 闪烁 */

/* 现场诊断计数（默认 1）：统计 EXTI 触发次数、PE0 采样到低的次数、
 * 以及 PE4 采样到低的次数。用来判断“按键到底接在哪个脚、有没有真的接地”。
 * 交付前可以改 0 去掉，不影响功能。 */
#define APP_DEBUG_COUNTERS        1

/* 测量用构建开关（默认 0，正式实验程序必须保持 0）：
 *   1 = 上电直接进入闪烁模式，不需要按键。
 * 用途：没有摄像头/示波器时，用 SWD 调试器反复读 GPIOF->ODR 观察 PF6
 * 波形，验证“翻转间隔 / 完整闪烁周期”，并读出 s_app_ms 计算实际节拍。
 * 它只改上电初始模式，不改任何计时逻辑；测完恢复 0 重新编译即为交付版本。 */
#define APP_MEASURE_START_BLINK   0

/* ------------------------------------------------------------------------- */
/* 应用层接口                                                                 */
/* ------------------------------------------------------------------------- */

/* 上电初始化：清计数、进入常亮模式、点亮 LED。需在 MX_GPIO_Init 之后调用。 */
void App_Init(void);

/* 主循环任务：取走候选边沿、消抖、切换模式、按时间差更新 LED。
 * 必须被高频调用（无阻塞），内部按 1 个应用节拍做一次按键采样。 */
void App_Task(void);

/* 供调试观察的状态读取函数 */
uint32_t App_GetTick(void);      /* 应用节拍计数（app_ms） */
uint8_t  App_GetMode(void);      /* 当前模式：APP_MODE_* */
uint8_t  App_IsLedOn(void);      /* 当前逻辑亮灭状态：1 亮 / 0 灭 */
uint32_t App_GetPressCount(void);/* 上电以来有效按下次数 */
uint32_t App_GetEdgeMs(void);    /* 最近一次 EXTI 候选边沿时刻（app_ms） */
uint32_t App_GetConfirmMs(void); /* 最近一次确认有效按下时刻（app_ms） */
uint32_t App_GetEdgeCnt(void);   /* EXTI 回调累计次数 */
uint32_t App_GetLow0Cnt(void);   /* 采样到 PE0 为低的节拍数 */
uint32_t App_GetLow4Cnt(void);   /* 采样到 PE4 为低的节拍数 */

#ifdef __cplusplus
}
#endif

#endif /* __APP_H__ */
