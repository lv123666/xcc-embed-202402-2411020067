#include "app_clock.h"
#include "app_ui.h"
#include "main.h"
#include "tim.h"
#include "bsp_seg.h"

/* Initial value shown on the LCD before any serial frame is received.
 * The board has no RTC: keep this placeholder until the host sends TIME=... */
volatile AppTime_t g_time = {26, 11, 28, 6, 0, 0, 0};

void AppClock_Init(void)
{
  /* nothing else: g_time has a static initialiser */
}

uint8_t AppClock_DaysInMonth(uint8_t year, uint8_t month)
{
  static const uint8_t days[12] = {31, 28, 31, 30, 31, 30,
                                   31, 31, 30, 31, 30, 31};
  uint16_t full_year;

  if (month < 1 || month > 12)
  {
    return 0;
  }
  if (month != 2)
  {
    return days[month - 1];
  }

  full_year = (uint16_t)(2000u + year);
  if ((full_year % 4u) == 0u &&
      (((full_year % 100u) != 0u) || ((full_year % 400u) == 0u)))
  {
    return 29;
  }
  return 28;
}

uint8_t AppClock_IsValid(const AppTime_t *t)
{
  if (t->year > 99u)                       return 0;
  if (t->month < 1u || t->month > 12u)     return 0;
  if (t->day < 1u ||
      t->day > AppClock_DaysInMonth(t->year, t->month)) return 0;
  if (t->weekday < 1u || t->weekday > 7u)  return 0;
  if (t->hour > 23u)                       return 0;
  if (t->minute > 59u)                     return 0;
  if (t->second > 59u)                     return 0;
  return 1;
}

/* Commit a validated frame while TIM6 is briefly masked, so the
 * 1 Hz tick cannot interleave with the seven field writes. */
void AppClock_Commit(const AppTime_t *t)
{
  HAL_NVIC_DisableIRQ(TIM6_DAC_IRQn);

  g_time.year    = t->year;
  g_time.month   = t->month;
  g_time.day     = t->day;
  g_time.weekday = t->weekday;
  g_time.hour    = t->hour;
  g_time.minute  = t->minute;
  g_time.second  = t->second;

  /* Drop a tick that arrived while the commit was in progress instead
   * of letting it fire immediately and advance the new time by 1 s. */
  __HAL_TIM_CLEAR_FLAG(&htim6, TIM_FLAG_UPDATE);
  HAL_NVIC_ClearPendingIRQ(TIM6_DAC_IRQn);
  HAL_NVIC_EnableIRQ(TIM6_DAC_IRQn);
  AppUi_MarkDate();
  AppUi_MarkTime();
}

/* PE0/PE1/PE2 time adjustment.  field: 1 = hour, 2 = minute,
 * 3 = second; delta: +1 / -1.  Wrapped like a normal clock and applied
 * with TIM6 masked, so a tick cannot land in the middle of the write. */
void AppClock_AdjustField(uint8_t field, int8_t delta)
{
  HAL_NVIC_DisableIRQ(TIM6_DAC_IRQn);

  switch (field)
  {
    case 1u:
      g_time.hour = (uint8_t)((g_time.hour + delta + 24) % 24);
      break;
    case 2u:
      g_time.minute = (uint8_t)((g_time.minute + delta + 60) % 60);
      break;
    case 3u:
      g_time.second = (uint8_t)((g_time.second + delta + 60) % 60);
      break;
    default:
      break;
  }

  __HAL_TIM_CLEAR_FLAG(&htim6, TIM_FLAG_UPDATE);
  HAL_NVIC_ClearPendingIRQ(TIM6_DAC_IRQn);
  HAL_NVIC_EnableIRQ(TIM6_DAC_IRQn);
  AppUi_MarkTime();
}

/* Called from the TIM6 interrupt every second.  The date is not
 * advanced at midnight: only the time wraps, exactly as the lab
 * sheet specifies (no RTC, no power-off retention). */void AppClock_Tick1s(void)
{
  g_time.second++;
  if (g_time.second >= 60u)
  {
    g_time.second = 0;
    g_time.minute++;
    if (g_time.minute >= 60u)
    {
      g_time.minute = 0;
      g_time.hour++;
      if (g_time.hour >= 24u)
      {
        g_time.hour = 0;
      }
    }
  }
}

void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *htim)
{
  if (htim->Instance == TIM6)
  {
    AppClock_Tick1s();
  }
  else if (htim->Instance == TIM7)
  {
    SEG_ScanISR();
  }
}
