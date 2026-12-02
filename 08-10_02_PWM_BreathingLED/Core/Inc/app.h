/**
  ******************************************************************************
  * @file    app.h
  * @brief   实验4：TIM10_CH1 PWM 调光 + 按键切换（常亮 / 闪烁 / 呼吸灯）
  *
  * 所有节拍都由 TIM6 的 1 ms 更新中断提供（app_ms），TIM10 只负责产生
  * 10 kHz 的 PWM 波形，不产生中断。按键消抖、模式切换、PWM 占空比更新
  * 全部在主循环里按“时间差”完成，不使用阻塞延时。
  ******************************************************************************
  */

#ifndef __APP_H
#define __APP_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>

/* ------------------------------------------------------------------------- */
/* 时间基准                                                                  */
/* ------------------------------------------------------------------------- */

/* TIM6 应用节拍：PSC=83, ARR=999, 输入 84 MHz -> 1 ms */
#define APP_TICK_MS                 1U

/* 按键消抖：连续多少个 1 ms 采样电平一致才算数（20 -> 约 20 ms） */
#define APP_KEY_DEBOUNCE_MS         20U
#define APP_KEY_DEBOUNCE_TICKS      (APP_KEY_DEBOUNCE_MS / APP_TICK_MS)

/* ------------------------------------------------------------------------- */
/* PWM 参数（TIM10_CH1 -> PF6，低电平点亮）                                   */
/* ------------------------------------------------------------------------- */

/* TIM10: PSC=20, ARR=799, 计数时钟 168 MHz/(20+1)=8 MHz
 * PWM 频率 = 8 MHz/(799+1) = 10 kHz
 * CCR1 取值 0..800：低电平时间 = CCR1 个计数
 *   低电平点亮，所以 CCR1 越大越亮：0 -> 全灭，800 -> 全亮 */
#define APP_PWM_MAX_CCR             800U

/* ------------------------------------------------------------------------- */
/* 各模式参数                                                                */
/* ------------------------------------------------------------------------- */

#define APP_MODE_STEADY             0U   /* 常亮：CCR1 = 800 */
#define APP_MODE_BLINK              1U   /* 闪烁：CCR1 在 0/800 之间切换 */
#define APP_MODE_BREATHE            2U   /* 呼吸：CCR1 每 5 ms 变化 ±4 */
#define APP_MODE_COUNT              3U

/* 闪烁：每 500 ms 切换一次亮灭，完整周期约 1 s */
#define APP_BLINK_HALF_MS           500U
#define APP_BLINK_HALF_TICKS        (APP_BLINK_HALF_MS / APP_TICK_MS)

/* 呼吸：每 5 ms 更新一次占空比，每步 ±4
 * 0 -> 800 需要 200 步 = 1000 ms，来回一个完整周期约 2 s
 * 把 APP_BREATHE_INTERVAL_MS 改成 10 即可得到约 4 s 的版本（任务4） */
#define APP_BREATHE_INTERVAL_MS     5U
#define APP_BREATHE_INTERVAL_TICKS  (APP_BREATHE_INTERVAL_MS / APP_TICK_MS)
#define APP_BREATHE_STEP            4

/* 实测/演示辅助：非 0 时上电直接进入指定模式，便于调试器观察，
 * 交付版本必须为 APP_MODE_STEADY。 */
#define APP_START_MODE              APP_MODE_STEADY

/* ------------------------------------------------------------------------- */
/* 编译期检查：参数必须与 1 ms 节拍整除，避免隐式取整                           */
/* ------------------------------------------------------------------------- */
#if (APP_KEY_DEBOUNCE_MS % APP_TICK_MS) != 0U
#error "APP_KEY_DEBOUNCE_MS 必须是 APP_TICK_MS 的整数倍"
#endif
#if (APP_BLINK_HALF_MS % APP_TICK_MS) != 0U
#error "APP_BLINK_HALF_MS 必须是 APP_TICK_MS 的整数倍"
#endif
#if (APP_BREATHE_INTERVAL_MS % APP_TICK_MS) != 0U
#error "APP_BREATHE_INTERVAL_MS 必须是 APP_TICK_MS 的整数倍"
#endif
#if (APP_PWM_MAX_CCR % APP_BREATHE_STEP) != 0U
#error "APP_PWM_MAX_CCR 必须是 APP_BREATHE_STEP 的整数倍，否则呼吸两端不对称"
#endif
#if (APP_START_MODE) >= (APP_MODE_COUNT)
#error "APP_START_MODE 取值非法"
#endif

/* ------------------------------------------------------------------------- */
/* 接口                                                                      */
/* ------------------------------------------------------------------------- */
void     App_Init(void);           /* 配置并启动 TIM10 PWM，进入默认模式 */
void     App_Task(void);           /* 主循环调用：按键服务 + 灯效服务 */

uint32_t App_GetTick(void);        /* 当前 app_ms */
uint8_t  App_GetMode(void);        /* 当前模式 0/1/2 */
uint16_t App_GetDuty(void);        /* 当前 CCR1 值 0..800 */
uint32_t App_GetPressCount(void);  /* 有效按下次数 */

#ifdef __cplusplus
}
#endif

#endif /* __APP_H */
