#include "app_ui.h"
#include "bsp_lcd.h"
#include "font.h"
#include "app_clock.h"
#include "dht11.h"

#include <stdio.h>
#include <string.h>

#define UI_WHITE_BG_END  104

static uint8_t s_time_dirty;
static uint8_t s_date_dirty;
static uint8_t s_env_dirty;
static uint8_t s_status_dirty;
static uint8_t s_last_second = 0xFFu;
static char    s_status[24] = "WAIT";
static char    s_adjust[24];
static uint8_t s_adjust_on;

static const char *const s_week[7] =
{
  "Monday", "Tuesday", "Wednesday", "Thursday",
  "Friday", "Saturday", "Sunday"
};

static void ui_draw_centered(int16_t y, const char *text, const LcdFont *font,
                             uint16_t fg, uint16_t bg)
{
  int16_t x = (int16_t)(((int16_t)LCD_WIDTH - (int16_t)strlen(text) * font->width) / 2);

  if (x < 0)
  {
    x = 0;
  }
  LCD_DrawString(x, y, text, font, fg, bg);
}

void AppUi_Init(void)
{
  LCD_Init();

  LCD_Fill(LCD_COLOR_DARK);
  LCD_FillRect(14, 22, LCD_WIDTH - 15, 23, LCD_COLOR_NAVY);

  ui_draw_centered(16, "DHT11 REPORT", &font8x16, LCD_COLOR_CYAN, LCD_COLOR_DARK);

  s_time_dirty = 1u;
  s_date_dirty = 1u;
  s_env_dirty = 1u;
  s_status_dirty = 1u;
  s_last_second = 0xFFu;
  s_adjust[0] = '\0';
  s_adjust_on = 0u;
  strcpy(s_status, "WAIT");
}

void AppUi_MarkTime(void)
{
  s_time_dirty = 1u;
}

void AppUi_MarkDate(void)
{
  s_date_dirty = 1u;
  s_time_dirty = 1u;
}

void AppUi_MarkEnv(void)
{
  s_env_dirty = 1u;
}

void AppUi_SetStatus(const char *text)
{
  if (text == NULL)
  {
    return;
  }
  strncpy(s_status, text, sizeof(s_status) - 1u);
  s_status[sizeof(s_status) - 1u] = '\0';
  s_status_dirty = 1u;
}

/* Text shown while a PE0/PE1/PE2 time field is selected.  NULL returns
 * the status row to the sensor status; the adjustment text wins while
 * it is set, so a DHT11 sample cannot wipe it. */
void AppUi_SetAdjust(const char *text)
{
  if (text == NULL)
  {
    s_adjust_on = 0u;
  }
  else
  {
    strncpy(s_adjust, text, sizeof(s_adjust) - 1u);
    s_adjust[sizeof(s_adjust) - 1u] = '\0';
    s_adjust_on = 1u;
  }
  s_status_dirty = 1u;
}

static void ui_draw_time(void)
{
  char line[16];

  snprintf(line, sizeof(line), "%02u:%02u:%02u",
           (unsigned)g_time.hour, (unsigned)g_time.minute, (unsigned)g_time.second);

  LCD_FillRect(0, 40, LCD_WIDTH, 32, LCD_COLOR_DARK);
  LCD_DrawString((int16_t)((LCD_WIDTH - 8 * 16) / 2), 40, line, &font16x32, LCD_COLOR_WHITE, LCD_COLOR_DARK);
}

static void ui_draw_date(void)
{
  char line[32];
  uint8_t weekday = g_time.weekday;

  if (weekday < 1u || weekday > 7u)
  {
    weekday = 1u;
  }

  /* Clear the whole row: "Wednesday" is longer than "Monday", so a
   * partial redraw would leave the tail of the previous string. */
  LCD_FillRect(0, 80, LCD_WIDTH, 16, LCD_COLOR_DARK);

  snprintf(line, sizeof(line), "%04u-%02u-%02u %s",
           (unsigned)(2000u + g_time.year), (unsigned)g_time.month,
           (unsigned)g_time.day, s_week[weekday - 1u]);

  ui_draw_centered(80, line, &font8x16, LCD_COLOR_CYAN, LCD_COLOR_DARK);
}

static void ui_draw_env(void)
{
  char line[24];
  int16_t temp = DHT11_GetTempX10();
  uint16_t hum = DHT11_GetHumX10();
  int16_t at = (int16_t)((temp < 0) ? -temp : temp);

  LCD_FillRect(0, 112, LCD_WIDTH, 24, LCD_COLOR_DARK);
  snprintf(line, sizeof(line), "TEMP %c%d.%d C",
           (temp < 0) ? '-' : ' ', (int)(at / 10), (int)(at % 10));
  LCD_DrawString(16, 112, line, &font12x24, LCD_COLOR_WHITE, LCD_COLOR_DARK);

  LCD_FillRect(0, 148, LCD_WIDTH, 24, LCD_COLOR_DARK);
  snprintf(line, sizeof(line), "HUM  %u.%u %%",
           (unsigned)(hum / 10u), (unsigned)(hum % 10u));
  LCD_DrawString(16, 148, line, &font12x24, LCD_COLOR_WHITE, LCD_COLOR_DARK);
}

static void ui_draw_status(void)
{
  LCD_FillRect(0, 208, LCD_WIDTH, 16, LCD_COLOR_DARK);
  ui_draw_centered(208, s_adjust_on ? s_adjust : s_status,
                   &font8x16, LCD_COLOR_YELLOW, LCD_COLOR_DARK);
}

void AppUi_Task(void)
{
  if (s_time_dirty || g_time.second != s_last_second)
  {
    s_last_second = g_time.second;
    s_time_dirty = 0u;
    ui_draw_time();
  }
  if (s_date_dirty)
  {
    s_date_dirty = 0u;
    ui_draw_date();
  }
  if (s_env_dirty)
  {
    s_env_dirty = 0u;
    ui_draw_env();
  }
  if (s_status_dirty)
  {
    s_status_dirty = 0u;
    ui_draw_status();
  }
}
