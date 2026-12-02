/**
  ******************************************************************************
  * @file    app.c
  * @brief   按键中断（EXTI0）+ TIM6 应用节拍的 LED 控制应用层。
  *
  * 结构：
  *   EXTI0 中断  -> HAL_GPIO_EXTI_Callback 只置位“候选边沿”标志
  *   TIM6 中断   -> HAL_TIM_PeriodElapsedCallback 只让 app_ms 自增
  *   主循环      -> App_Task 取走事件、20 次采样消抖、切换模式、按时间差更新 LED
  *
  * 中断里不做延时、不做消抖、不写整段灯效；主循环不做阻塞延时。
  ******************************************************************************
  */

#include "app.h"
#include "main.h"
#include "tim.h"

/* ------------------------------------------------------------------------- */
/* 中断与主循环共享的数据                                                     */
/* ------------------------------------------------------------------------- */

/* 应用节拍计数，每进一次 TIM6 更新中断加 1。32 位对齐读写，Cortex-M4 单周期
 * 完成，读取时不会读到半个值，因此单读不需要关中断。 */
static volatile uint32_t s_app_ms;

/* EXTI0 候选边沿标志：1 = 自上次取走以来至少发生过一次下降沿。
 * 置位在中断、取走清零在主循环，读-清-写是三步操作，
 * 所以取走时必须用短临界区保护。 */
static volatile uint8_t s_key_edge;

/* 主循环状态 */
static uint8_t  s_mode;              /* APP_MODE_STEADY / APP_MODE_BLINK */
static uint8_t  s_led_on;            /* 逻辑亮灭状态：1 亮（PF6 低），0 灭 */
static uint8_t  s_key_locked;        /* 1 = 本次按下已确认，等待释放 */
static uint8_t  s_key_confirming;    /* 1 = 已收到候选边沿，正在采样确认 */
static uint8_t  s_press_cnt;         /* 连续低电平采样次数 */
static uint8_t  s_release_cnt;       /* 连续高电平采样次数 */
static uint32_t s_last_sample_ms;    /* 上次按键采样的节拍 */
static uint32_t s_next_toggle_ms;    /* 下一次允许翻转 LED 的时刻 */
static uint32_t s_press_count;       /* 有效按下次数，供调试观察 */

/* 按键反馈脉冲：确认一次按下后先熄灭一小段（APP_KEY_ACK_MS），
 * 让操作者立刻看到“这次按下被接受”，再按新模式继续。 */
static uint8_t  s_ack_active;        /* 1 = 正在输出确认脉冲 */
static uint32_t s_ack_until_ms;      /* 确认脉冲结束时刻 */

/* 调试/实测用时间戳（单位 app_ms），供 SWD 直接读取，
 * 用来量“硬件边沿 -> 软件确认”的真实延迟，不受调试器采样率限制。 */
static volatile uint32_t s_edge_ms;    /* 最近一次 EXTI 候选边沿发生时刻 */
static volatile uint32_t s_confirm_ms; /* 最近一次确认有效按下的时刻 */

#if APP_DEBUG_COUNTERS
/* 现场诊断：EXTI 触发了几次、PE0/PE4 各自被采到低电平多少次。
 * 读三个数就能判断按键接在哪个引脚、是否真的把引脚拉低。 */
static volatile uint32_t s_edge_cnt;
static volatile uint32_t s_low0_cnt;
static volatile uint32_t s_low4_cnt;
#endif

/* ------------------------------------------------------------------------- */
/* 短临界区：保存 PRIMASK -> 关可屏蔽中断 -> 取走并清零 -> 恢复原状态        */
/* ------------------------------------------------------------------------- */
static uint8_t App_TakeKeyEdge(void)
{
  uint32_t primask = __get_PRIMASK();
  uint8_t  edge;

  __disable_irq();
  edge = s_key_edge;
  s_key_edge = 0U;
  __set_PRIMASK(primask);

  return edge;
}

/* ------------------------------------------------------------------------- */
/* GPIO 输出：L7 接 PF6，低电平点亮                                          */
/* ------------------------------------------------------------------------- */
static void App_SetLed(uint8_t on)
{
  HAL_GPIO_WritePin(LED_GPIO_Port, LED_Pin,
                    (on != 0U) ? GPIO_PIN_RESET : GPIO_PIN_SET);
}

/* ------------------------------------------------------------------------- */
/* 应用初始化                                                                */
/* ------------------------------------------------------------------------- */
void App_Init(void)
{
  uint32_t primask = __get_PRIMASK();

  __disable_irq();
  s_app_ms = 0U;
  s_key_edge = 0U;
  __set_PRIMASK(primask);

  s_mode = APP_MODE_STEADY;
  s_led_on = 1U;
  s_key_locked = 0U;
  s_key_confirming = 0U;
  s_press_cnt = 0U;
  s_release_cnt = 0U;
  s_last_sample_ms = 0U;
  s_next_toggle_ms = 0U;
  s_press_count = 0U;
  s_ack_active = 0U;
  s_ack_until_ms = 0U;
  s_edge_ms = 0U;
  s_confirm_ms = 0U;
#if APP_DEBUG_COUNTERS
  s_edge_cnt = 0U;
  s_low0_cnt = 0U;
  s_low4_cnt = 0U;
#endif

  /* 上电默认常亮：PF6 拉低，L7 点亮 */
  App_SetLed(1U);

#if APP_MEASURE_START_BLINK
  /* 仅在测量构建（APP_MEASURE_START_BLINK=1）中生效：
   * 跳过按键直接进入闪烁，行为与“按一次键切到闪烁”完全一致，
   * 只是为了让调试器能在没有人工按键的情况下观察 PF6 波形。 */
  s_mode = APP_MODE_BLINK;
  s_led_on = 1U;
  App_SetLed(1U);
  s_next_toggle_ms = s_app_ms + APP_LED_HALF_PERIOD_TICKS;
#endif
}

/* ------------------------------------------------------------------------- */
/* 模式切换：常亮 <-> 闪烁                                                    */
/* ------------------------------------------------------------------------- */
static void App_SwitchMode(uint32_t now)
{
  if (s_mode == APP_MODE_STEADY)
  {
    s_mode = APP_MODE_BLINK;
  }
  else
  {
    s_mode = APP_MODE_STEADY;
  }

  /* 先给一个确定的“已识别”反馈：短促熄灭 APP_KEY_ACK_MS。
   * 否则在闪烁模式下，如果按下瞬间 LED 正好是亮的，切到常亮不会有
   * 可见变化（灯本来就在亮），人很难判断这次变化是不是自己按出来的。 */
  s_ack_active = 1U;
  s_ack_until_ms = now + APP_KEY_ACK_TICKS;
  s_led_on = 0U;
  App_SetLed(0U);

  /* 反馈结束后从“点亮”开始，等半个周期再翻转 */
  s_next_toggle_ms = now + APP_KEY_ACK_TICKS + APP_LED_HALF_PERIOD_TICKS;
}

/* ------------------------------------------------------------------------- */
/* 按键服务：每个应用节拍采样一次，20 次连续同电平才确认                      */
/* ------------------------------------------------------------------------- */
static void App_KeyService(uint32_t now)
{
  uint8_t pressed;

  /* 1 ms 节拍下每到新的节拍才采样一次；主循环跑得再快也不会多采 */
  if (now == s_last_sample_ms)
  {
    return;
  }
  s_last_sample_ms = now;

  /* K1 按下为低电平 */
  pressed = (HAL_GPIO_ReadPin(KEY_GPIO_Port, KEY_Pin) == GPIO_PIN_RESET)
            ? 1U : 0U;

#if APP_DEBUG_COUNTERS
  if (pressed != 0U)
  {
    s_low0_cnt++;
  }
  /* 顺便观察 P8 另一路（PE4）的电平，用于判断按键到底接在哪一行 */
  if (HAL_GPIO_ReadPin(GPIOE, GPIO_PIN_4) == GPIO_PIN_RESET)
  {
    s_low4_cnt++;
  }
#endif

  if (s_key_locked == 0U)
  {
    /* 未按住：取走 EXTI 记录的候选边沿，开始一次确认过程。
     * 多个抖动边沿只会合并成一个布尔标志，不会累计成多次按键。 */
    if (App_TakeKeyEdge() != 0U)
    {
      s_key_confirming = 1U;
      s_press_cnt = 0U;
    }

    if (s_key_confirming != 0U)
    {
      if (pressed != 0U)
      {
        if (++s_press_cnt >= APP_DEBOUNCE_TICKS)
        {
          /* 连续 20 次低电平：确认一次有效按下 */
          s_key_confirming = 0U;
          s_press_cnt = 0U;
          s_key_locked = 1U;              /* 锁定，按住不放不会重复切换 */
          s_confirm_ms = now;             /* 记录“边沿 -> 确认”的结束时刻 */
          s_press_count++;
          App_SwitchMode(now);
        }
      }
      else
      {
        /* 中间出现高电平，说明只是抖动或短脉冲，放弃本次确认 */
        s_key_confirming = 0U;
        s_press_cnt = 0U;
      }
    }
  }
  else
  {
    /* 已锁定：按住期间丢弃新的候选边沿，避免松手后误触发 */
    (void)App_TakeKeyEdge();

    if (pressed == 0U)
    {
      if (++s_release_cnt >= APP_DEBOUNCE_TICKS)
      {
        /* 连续 20 次高电平：确认释放，允许下一次按下 */
        s_release_cnt = 0U;
        s_key_locked = 0U;
      }
    }
    else
    {
      s_release_cnt = 0U;
    }
  }
}

/* ------------------------------------------------------------------------- */
/* LED 服务：用“当前时刻 - 计划时刻”的时间差判断是否翻转，不用阻塞延时      */
/* ------------------------------------------------------------------------- */
static void App_LedService(uint32_t now)
{
  /* 确认脉冲期间保持熄灭，结束后再按当前模式接管 */
  if (s_ack_active != 0U)
  {
    if ((int32_t)(now - s_ack_until_ms) >= 0)
    {
      s_ack_active = 0U;
      s_led_on = 1U;
      App_SetLed(1U);
      if (s_mode == APP_MODE_BLINK)
      {
        s_next_toggle_ms = now + APP_LED_HALF_PERIOD_TICKS;
      }
    }
    return;
  }

  if (s_mode == APP_MODE_STEADY)
  {
    /* 常亮模式：确保 LED 是亮的，不参与翻转调度 */
    if (s_led_on == 0U)
    {
      s_led_on = 1U;
      App_SetLed(1U);
    }
    return;
  }

  /* 有符号差值比较，可正确处理 app_ms 回绕 */
  if ((int32_t)(now - s_next_toggle_ms) >= 0)
  {
    s_led_on = (uint8_t)(s_led_on ^ 1U);
    App_SetLed(s_led_on);

    /* 按固定间隔推进计划时刻，而不是 now + 间隔，
     * 这样长期平均周期不随主循环抖动累积误差 */
    s_next_toggle_ms += APP_LED_HALF_PERIOD_TICKS;

    /* 如果因为调试断点等原因已经落后一个以上间隔，重新对齐，避免补闪 */
    if ((int32_t)(now - s_next_toggle_ms) >= 0)
    {
      s_next_toggle_ms = now + APP_LED_HALF_PERIOD_TICKS;
    }
  }
}

/* ------------------------------------------------------------------------- */
/* 主循环任务                                                                */
/* ------------------------------------------------------------------------- */
void App_Task(void)
{
  uint32_t now = s_app_ms;   /* 同一轮使用同一个时间快照 */

  App_KeyService(now);
  App_LedService(now);
}

/* ------------------------------------------------------------------------- */
/* 状态读取（调试/测试用）                                                    */
/* ------------------------------------------------------------------------- */
uint32_t App_GetTick(void)
{
  return s_app_ms;
}

uint8_t App_GetMode(void)
{
  return s_mode;
}

uint8_t App_IsLedOn(void)
{
  return s_led_on;
}

uint32_t App_GetPressCount(void)
{
  return s_press_count;
}

/* 最近一次 EXTI 边沿 / 确认按下的时刻（app_ms），用于实测按键响应延迟 */
uint32_t App_GetEdgeMs(void)
{
  return s_edge_ms;
}

uint32_t App_GetConfirmMs(void)
{
  return s_confirm_ms;
}

#if APP_DEBUG_COUNTERS
uint32_t App_GetEdgeCnt(void)
{
  return s_edge_cnt;
}

uint32_t App_GetLow0Cnt(void)
{
  return s_low0_cnt;
}

uint32_t App_GetLow4Cnt(void)
{
  return s_low4_cnt;
}
#endif

/* ------------------------------------------------------------------------- */
/* HAL 回调：全工程只保留这一份定义                                           */
/* ------------------------------------------------------------------------- */

/**
  * @brief  EXTI 中断回调。HAL_GPIO_EXTI_IRQHandler 清硬件挂起标志后调用。
  *         这里只记录“发生过候选边沿”，不做消抖、不切换模式。
  */
void HAL_GPIO_EXTI_Callback(uint16_t GPIO_Pin)
{
  if (GPIO_Pin == KEY_Pin)
  {
    s_edge_ms = s_app_ms;   /* 记下硬件边沿时刻，供实测延迟 */
#if APP_DEBUG_COUNTERS
    s_edge_cnt++;
#endif
    s_key_edge = 1U;
  }
}

/**
  * @brief  定时器更新回调。先判断事件来源，避免其它定时器共用回调时混淆。
  */
void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *htim)
{
  if (htim->Instance == TIM6)
  {
    s_app_ms++;
  }
}
