/**
  ******************************************************************************
  * @file    app.c
  * @brief   实验4：TIM10_CH1 PWM 调光 + 按键切换（常亮 / 闪烁 / 呼吸灯）
  *
  * 结构：
  *   EXTI0 中断  -> HAL_GPIO_EXTI_Callback 只置位“候选边沿”标志
  *   TIM6 中断   -> HAL_TIM_PeriodElapsedCallback 只让 app_ms 自增（1 ms 节拍）
  *   主循环      -> App_Task 取走事件、20 次采样消抖、循环切模式、
  *                  按时间差改 CCR1（PWM 占空比）
  *
  * TIM10 不产生中断，只硬件输出 10 kHz PWM；所有灯效都是“改占空比”，
  * 不再直接写 GPIO 电平，因此亮度可调且没有闪烁感。
  ******************************************************************************
  */

#include "app.h"
#include "main.h"
#include "tim.h"

/* ------------------------------------------------------------------------- */
/* 中断与主循环共享的数据                                                     */
/* ------------------------------------------------------------------------- */

/* 应用节拍计数：每进一次 TIM6 更新中断加 1，单位 1 ms */
static volatile uint32_t s_app_ms;

/* EXTI0 候选边沿标志：1 = 自上次取走以来至少发生过一次下降沿。
 * 置位在中断、取走在主循环，读-清-写三步，所以取走时用短临界区保护。 */
static volatile uint8_t s_key_edge;

/* 主循环状态 */
static uint8_t  s_mode;              /* APP_MODE_STEADY / BLINK / BREATHE */
static uint16_t s_duty;              /* 当前 CCR1（0..800，越大越亮） */
static int8_t   s_dir;               /* 呼吸方向：+1 变亮，-1 变暗 */
static uint8_t  s_key_locked;        /* 1 = 本次按下已确认，等待释放 */
static uint8_t  s_key_confirming;    /* 1 = 收到候选边沿，正在采样确认 */
static uint8_t  s_press_cnt;         /* 连续低电平采样次数 */
static uint8_t  s_release_cnt;       /* 连续高电平采样次数 */
static uint32_t s_last_sample_ms;    /* 上次按键采样的节拍 */
static uint32_t s_next_ms;           /* 下一次业务动作（翻转/步进）时刻 */
static uint32_t s_press_count;       /* 有效按下次数，供调试观察 */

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
/* 设置占空比：CCR1 决定一个 PWM 周期里的低电平长度，低电平点亮 L7             */
/* ------------------------------------------------------------------------- */
static void App_SetDuty(uint16_t duty)
{
  if (duty > APP_PWM_MAX_CCR)
  {
    duty = APP_PWM_MAX_CCR;
  }

  __HAL_TIM_SET_COMPARE(&htim10, TIM_CHANNEL_1, duty);
  s_duty = duty;
}

/* ------------------------------------------------------------------------- */
/* 应用初始化：启动 PWM、进入上电默认模式                                     */
/* ------------------------------------------------------------------------- */
void App_Init(void)
{
  uint32_t primask = __get_PRIMASK();
  TIM_OC_InitTypeDef oc = {0};

  __disable_irq();
  s_app_ms = 0U;
  s_key_edge = 0U;
  __set_PRIMASK(primask);

  s_duty = 0U;
  s_dir = 1;
  s_key_locked = 0U;
  s_key_confirming = 0U;
  s_press_cnt = 0U;
  s_release_cnt = 0U;
  s_last_sample_ms = 0U;
  s_next_ms = 0U;
  s_press_count = 0U;

  /* CubeMX 生成的 MX_TIM10_Init() 已经把时基（PSC=20、ARR=799、CCR1=0、
   * 预装载使能）和 PF6 的 AF3 复用配好，但本版本 CubeMX 在生成
   * HAL_TIM_PWM_ConfigChannel() 时把极性写成了 High。本实验要求低电平
   * 点亮、且用 CCR1 直接表示亮度，所以在启动前按需求重新配置一次通道：
   * PWM 模式 1 + 低极性 + 预装载使能。 */
  oc.OCMode       = TIM_OCMODE_PWM1;
  oc.Pulse        = APP_PWM_MAX_CCR;
  oc.OCPolarity   = TIM_OCPOLARITY_LOW;
  oc.OCNPolarity  = TIM_OCNPOLARITY_HIGH;
  oc.OCFastMode   = TIM_OCFAST_DISABLE;
  oc.OCIdleState  = TIM_OCIDLESTATE_RESET;
  oc.OCNIdleState = TIM_OCNIDLESTATE_RESET;
  (void)HAL_TIM_PWM_ConfigChannel(&htim10, &oc, TIM_CHANNEL_1);

  (void)HAL_TIM_PWM_Start(&htim10, TIM_CHANNEL_1);

  /* 上电默认常亮：CCR1 = 800 -> 整周期低电平 -> L7 全亮 */
  s_mode = APP_MODE_STEADY;
  App_SetDuty(APP_PWM_MAX_CCR);

#if (APP_START_MODE) != APP_MODE_STEADY
  /* 实测构建：上电直接进入指定模式（交付版本不会编译到这里） */
  s_mode = (uint8_t)APP_START_MODE;
  if (s_mode == APP_MODE_BLINK)
  {
    App_SetDuty(APP_PWM_MAX_CCR);
    s_next_ms = s_app_ms + APP_BLINK_HALF_TICKS;
  }
  else
  {
    App_SetDuty(0U);
    s_dir = 1;
    s_next_ms = s_app_ms + APP_BREATHE_INTERVAL_TICKS;
  }
#endif
}

/* ------------------------------------------------------------------------- */
/* 模式切换：常亮 -> 闪烁 -> 呼吸 -> 常亮（每按一次前进一格）                  */
/* ------------------------------------------------------------------------- */
static void App_SwitchMode(uint32_t now)
{
  s_mode = (uint8_t)((s_mode + 1U) % APP_MODE_COUNT);

  /* 每次切模式都重置本模式的相位，避免继承上一个模式的输出状态 */
  switch (s_mode)
  {
    case APP_MODE_STEADY:
      App_SetDuty(APP_PWM_MAX_CCR);        /* 常亮：全亮，不参与调度 */
      break;

    case APP_MODE_BLINK:
      App_SetDuty(APP_PWM_MAX_CCR);        /* 从“亮”开始 */
      s_next_ms = now + APP_BLINK_HALF_TICKS;
      break;

    default: /* APP_MODE_BREATHE */
      App_SetDuty(0U);                     /* 从最暗开始，逐渐变亮 */
      s_dir = 1;
      s_next_ms = now + APP_BREATHE_INTERVAL_TICKS;
      break;
  }
}

/* ------------------------------------------------------------------------- */
/* 按键服务：每个应用节拍采样一次，20 次连续同电平才确认                      */
/* ------------------------------------------------------------------------- */
static void App_KeyService(uint32_t now)
{
  uint8_t pressed;

  if (now == s_last_sample_ms)
  {
    return;
  }
  s_last_sample_ms = now;

  /* K1 按下为低电平 */
  pressed = (HAL_GPIO_ReadPin(KEY_GPIO_Port, KEY_Pin) == GPIO_PIN_RESET)
            ? 1U : 0U;

  if (s_key_locked == 0U)
  {
    /* 未按住：取走 EXTI 记录的候选边沿，开始一次确认过程。
     * 多个抖动边沿只合并成一个布尔标志，不会累计成多次按键。 */
    if (App_TakeKeyEdge() != 0U)
    {
      s_key_confirming = 1U;
      s_press_cnt = 0U;
    }

    if (s_key_confirming != 0U)
    {
      if (pressed != 0U)
      {
        if (++s_press_cnt >= APP_KEY_DEBOUNCE_TICKS)
        {
          s_key_confirming = 0U;
          s_press_cnt = 0U;
          s_key_locked = 1U;              /* 锁定：按住不放不会重复切换 */
          s_press_count++;
          App_SwitchMode(now);
        }
      }
      else
      {
        /* 中间出现高电平：只是抖动或短脉冲，放弃本次确认 */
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
      if (++s_release_cnt >= APP_KEY_DEBOUNCE_TICKS)
      {
        s_release_cnt = 0U;
        s_key_locked = 0U;                /* 连续 20 次高电平：确认释放 */
      }
    }
    else
    {
      s_release_cnt = 0U;
    }
  }
}

/* ------------------------------------------------------------------------- */
/* 闪烁服务：每 500 个节拍在 0 / 800 之间切换 CCR1                            */
/* ------------------------------------------------------------------------- */
static void App_BlinkService(uint32_t now)
{
  if ((int32_t)(now - s_next_ms) >= 0)
  {
    App_SetDuty((s_duty == 0U) ? APP_PWM_MAX_CCR : 0U);

    /* 按固定间隔推进计划时刻，长期平均周期不累积误差 */
    s_next_ms += APP_BLINK_HALF_TICKS;

    /* 落后超过一个间隔（例如被断点打断）就重新对齐，避免补闪 */
    if ((int32_t)(now - s_next_ms) >= 0)
    {
      s_next_ms = now + APP_BLINK_HALF_TICKS;
    }
  }
}

/* ------------------------------------------------------------------------- */
/* 呼吸服务：每 5 ms 把 CCR1 增加/减少 4，0 -> 800 -> 0，完整约 2 s           */
/* ------------------------------------------------------------------------- */
static void App_BreathService(uint32_t now)
{
  int32_t next;

  if ((int32_t)(now - s_next_ms) < 0)
  {
    return;
  }

  next = (int32_t)s_duty + (int32_t)s_dir * APP_BREATHE_STEP;

  if (next >= (int32_t)APP_PWM_MAX_CCR)
  {
    next = (int32_t)APP_PWM_MAX_CCR;
    s_dir = -1;                 /* 到最亮，转身变暗 */
  }
  else if (next <= 0)
  {
    next = 0;
    s_dir = 1;                  /* 到最暗，转身变亮 */
  }

  App_SetDuty((uint16_t)next);

  s_next_ms += APP_BREATHE_INTERVAL_TICKS;
  if ((int32_t)(now - s_next_ms) >= 0)
  {
    s_next_ms = now + APP_BREATHE_INTERVAL_TICKS;
  }
}

/* ------------------------------------------------------------------------- */
/* 主循环任务                                                                */
/* ------------------------------------------------------------------------- */
void App_Task(void)
{
  uint32_t now = s_app_ms;    /* 同一轮使用同一个时间快照 */

  App_KeyService(now);

  switch (s_mode)
  {
    case APP_MODE_BLINK:
      App_BlinkService(now);
      break;

    case APP_MODE_BREATHE:
      App_BreathService(now);
      break;

    default:                  /* APP_MODE_STEADY：CCR1 保持不变 */
      break;
  }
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

uint16_t App_GetDuty(void)
{
  return s_duty;
}

uint32_t App_GetPressCount(void)
{
  return s_press_count;
}

/* ------------------------------------------------------------------------- */
/* HAL 回调：全工程只保留这一份定义                                           */
/* ------------------------------------------------------------------------- */

/**
  * @brief  EXTI 中断回调。HAL_GPIO_EXTI_IRQHandler 清硬件挂起标志后调用。
  *         这里只记录“发生过候选边沿”，不做消抖、不切模式、不点亮 LED。
  */
void HAL_GPIO_EXTI_Callback(uint16_t GPIO_Pin)
{
  if (GPIO_Pin == KEY_Pin)
  {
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
