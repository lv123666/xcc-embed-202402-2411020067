#ifndef __APP_CLOCK_H
#define __APP_CLOCK_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>

/* 7-byte serial frame layout:
 *   [0] year 0..99  -> 2000..2099
 *   [1] month 1..12
 *   [2] day 1..31 (checked against month / leap year)
 *   [3] weekday 1..7 (Monday..Sunday)
 *   [4] hour 0..23
 *   [5] minute 0..59
 *   [6] second 0..59
 */
typedef struct
{
  uint8_t year;
  uint8_t month;
  uint8_t day;
  uint8_t weekday;
  uint8_t hour;
  uint8_t minute;
  uint8_t second;
} AppTime_t;

extern volatile AppTime_t g_time;

void    AppClock_Init(void);
uint8_t AppClock_DaysInMonth(uint8_t year, uint8_t month);
uint8_t AppClock_IsValid(const AppTime_t *t);
void    AppClock_Commit(const AppTime_t *t);
void    AppClock_AdjustField(uint8_t field, int8_t delta);
void    AppClock_Tick1s(void);

#ifdef __cplusplus
}
#endif

#endif /* __APP_CLOCK_H */
