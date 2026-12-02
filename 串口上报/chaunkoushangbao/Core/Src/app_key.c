#include "app_key.h"
#include "app_clock.h"
#include "app_ui.h"
#include "main.h"

#include <stdio.h>

#define KEY_DEBOUNCE_MS   20u
#define KEY_REPEAT_MS    250u

/* 0 = no field selected, 1 = hour, 2 = minute, 3 = second */
static uint8_t  s_field;

static uint8_t  s_raw[3];
static uint32_t s_raw_tick[3];
static uint8_t  s_stable[3];
static uint32_t s_repeat_tick[3];

static uint8_t key_pressed(uint8_t index)
{
  GPIO_TypeDef *port;
  uint16_t      pin;

  switch (index)
  {
    case 0: port = KEY_SEL_GPIO_Port; pin = KEY_SEL_Pin; break;
    case 1: port = KEY_UP_GPIO_Port;  pin = KEY_UP_Pin;  break;
    default: port = KEY_DN_GPIO_Port; pin = KEY_DN_Pin;  break;
  }
  /* Active low: pressed = 0. */
  return (HAL_GPIO_ReadPin(port, pin) == GPIO_PIN_RESET) ? 1u : 0u;
}

static void show_field(void)
{
  char text[24];

  switch (s_field)
  {
    case 1:
      (void)snprintf(text, sizeof(text), "SET HOUR %02u",
                     (unsigned)g_time.hour);
      AppUi_SetAdjust(text);
      break;
    case 2:
      (void)snprintf(text, sizeof(text), "SET MIN  %02u",
                     (unsigned)g_time.minute);
      AppUi_SetAdjust(text);
      break;
    case 3:
      (void)snprintf(text, sizeof(text), "SET SEC  %02u",
                     (unsigned)g_time.second);
      AppUi_SetAdjust(text);
      break;
    default:
      AppUi_SetAdjust(NULL);
      break;
  }
}

static void on_press(uint8_t index)
{
  if (index == 0u)
  {
    s_field++;
    if (s_field > 3u)
    {
      s_field = 0u;
    }
    show_field();
    return;
  }

  if (s_field == 0u)
  {
    return;                      /* nothing selected: + / - are ignored */
  }

  AppClock_AdjustField(s_field, (index == 1u) ? 1 : -1);
  show_field();
}

void AppKey_Init(void)
{
  uint8_t i;

  s_field = 0u;
  for (i = 0u; i < 3u; i++)
  {
    s_raw[i] = key_pressed(i);
    s_stable[i] = s_raw[i];
    s_raw_tick[i] = HAL_GetTick();
    s_repeat_tick[i] = HAL_GetTick();
  }
  AppUi_SetAdjust(NULL);
}

void AppKey_Task(void)
{
  uint32_t now = HAL_GetTick();
  uint8_t  i;

  for (i = 0u; i < 3u; i++)
  {
    uint8_t level = key_pressed(i);

    if (level != s_raw[i])
    {
      s_raw[i] = level;
      s_raw_tick[i] = now;
    }
    else if (level != s_stable[i] && (uint32_t)(now - s_raw_tick[i]) >= KEY_DEBOUNCE_MS)
    {
      s_stable[i] = level;
      if (level != 0u)
      {
        s_repeat_tick[i] = now;
        on_press(i);
      }
    }

    /* Auto-repeat only for +1 / -1 while the key is held. */
    if (i != 0u && s_stable[i] != 0u &&
        (uint32_t)(now - s_repeat_tick[i]) >= KEY_REPEAT_MS)
    {
      s_repeat_tick[i] = now;
      on_press(i);
    }
  }
}
