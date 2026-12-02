/* Host-side test of the ASCII line protocol in Core/Src/app_proto.c.
 *
 * The firmware needs the real board, but the parser / formatter / ACK-logic
 * is plain C.  This harness compiles app_proto.c unchanged against tiny
 * stand-ins for the HAL (tools/host_test/stub/ 涓嬬殑 main.h 涓?usart.h) and checks byte-level
 * behaviour such as "TIME=26,13,.." -> "ERR,<n>,TIME,RANGE".
 *
 * Build & run (zig cc from `python -m pip install ziglang`):
 *     cd tools\host_test
 *     python -m ziglang cc -std=c11 -Wall -Wextra -I stub -I ../../Core/Inc ^
 *         test_proto.c ../../Core/Src/app_proto.c -o test_proto.exe
 *     test_proto.exe
 *
 * Exit code 0 = all checks passed.  It cannot replace tools/serial_check.py:
 * that one proves the same text on the real wire, this one proves the logic.
 */

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "app_clock.h"
#include "app_proto.h"
#include "app_ui.h"
#include "dht11.h"
#include "main.h"

/* ------------------------- captured UART output ------------------- */

static char   s_tx[16384];
static size_t s_tx_len;
static uint32_t s_tick;

UART_HandleTypeDef huart1;
volatile uint32_t g_uart_error_count;

HAL_StatusTypeDef HAL_UART_Transmit(UART_HandleTypeDef *huart, uint8_t *data,
                                    uint16_t len, uint32_t timeout)
{
  (void)huart;
  (void)timeout;
  if (s_tx_len + len < sizeof(s_tx))
  {
    memcpy(&s_tx[s_tx_len], data, len);
    s_tx_len += len;
    s_tx[s_tx_len] = '\0';
  }
  return HAL_OK;
}

uint32_t HAL_GetTick(void)
{
  return s_tick;
}

void AppUart_StartRx(void)
{
}

/* --------------------------- clock stub --------------------------- */

volatile AppTime_t g_time = {26u, 11u, 28u, 6u, 9u, 41u, 33u};

uint8_t AppClock_DaysInMonth(uint8_t year, uint8_t month)
{
  static const uint8_t days[13] = {0,31,28,31,30,31,30,31,31,30,31,30,31};
  uint16_t full = (uint16_t)(2000u + year);

  if (month < 1u || month > 12u)
  {
    return 0u;
  }
  if (month == 2u && (full % 4u) == 0u && ((full % 100u) != 0u || (full % 400u) == 0u))
  {
    return 29u;
  }
  return days[month];
}

uint8_t AppClock_IsValid(const AppTime_t *t)
{
  if (t->year > 99u || t->month < 1u || t->month > 12u || t->day < 1u ||
      t->weekday < 1u || t->weekday > 7u || t->hour > 23u ||
      t->minute > 59u || t->second > 59u)
  {
    return 0u;
  }
  return (t->day <= AppClock_DaysInMonth(t->year, t->month)) ? 1u : 0u;
}

void AppClock_Commit(const AppTime_t *t)
{
  g_time = *t;
}

/* --------------------------- UI stub ------------------------------ */

static char s_status[32] = "WAIT";

void AppUi_SetStatus(const char *text)
{
  if (text != NULL)
  {
    strncpy(s_status, text, sizeof(s_status) - 1u);
    s_status[sizeof(s_status) - 1u] = '\0';
  }
}

/* -------------------------- DHT11 stub ---------------------------- */

static uint8_t     s_valid = 1u;
static int16_t     s_temp  = 253;
static uint16_t    s_hum   = 601;

uint8_t DHT11_HasValid(void)        { return s_valid; }
int16_t DHT11_GetTempX10(void)      { return s_temp; }
uint16_t DHT11_GetHumX10(void)      { return s_hum; }
const char *DHT11_GetStatus(void)   { return s_valid ? "OK" : "READ ERROR"; }

/* --------------------------- test helpers ------------------------- */

static int s_failures;

static void reset_tx(void)
{
  s_tx_len = 0u;
  s_tx[0] = '\0';
}

static void feed_bytes(const uint8_t *bytes, size_t n)
{
  size_t i;

  for (i = 0u; i < n; i++)
  {
    AppProto_RxISR(bytes[i]);
  }
}

static void feed(const char *text)
{
  feed_bytes((const uint8_t *)text, strlen(text));
}

static void check(const char *name, int cond)
{
  if (cond)
  {
    printf("PASS  %s\n", name);
  }
  else
  {
    printf("FAIL  %s\n      tx=%s\n", name, s_tx);
    s_failures++;
  }
}

static int tx_has(const char *needle)
{
  return (strstr(s_tx, needle) != NULL) ? 1 : 0;
}

/* Count occurrences of a CRLF-terminated line that starts with `prefix`. */
static int tx_count(const char *prefix)
{
  int    count = 0;
  size_t len = strlen(prefix);
  const char *p = s_tx;

  while (p != NULL && *p != '\0')
  {
    if (strncmp(p, prefix, len) == 0)
    {
      count++;
    }
    p = strstr(p, "\r\n");
    if (p != NULL)
    {
      p += 2;
    }
  }
  return count;
}

/* ------------------------------ tests ----------------------------- */

static void test_periodic(void)
{
  reset_tx();
  s_tick = 0u;
  AppProto_Task();
  check("no output before 2 s", s_tx_len == 0u);

  s_tick = 2000u;
  AppProto_Task();
  check("2 s report has ENV", tx_has("ENV,25.3,60.1,OK\r\n"));
  check("2 s report has TIME", tx_has("TIME,2026-11-28 09:41:33,Saturday\r\n"));

  reset_tx();
  s_tick = 3999u;
  AppProto_Task();
  check("no report at 1.999 s", s_tx_len == 0u);

  reset_tx();
  s_tick = 4000u;
  AppProto_Task();
  check("report at 2 s cadence", tx_has("ENV,"));
}

static void test_commands(void)
{
  reset_tx();
  feed("PING\r\n");
  AppProto_Task();
  check("PING -> ACK,1,PONG", tx_has("ACK,1,PONG\r\n"));

  reset_tx();
  feed("TIME?\r\n");
  AppProto_Task();
  check("TIME? -> ACK,2,TIME", tx_has("ACK,2,TIME\r\n"));
  check("TIME? -> TIME line",
        tx_has("TIME,2026-11-28 09:41:33,Saturday\r\n"));

  reset_tx();
  feed("ENV?\r\n");
  AppProto_Task();
  check("ENV? -> ACK,3,ENV", tx_has("ACK,3,ENV\r\n"));
  check("ENV? -> ENV line", tx_has("ENV,25.3,60.1,OK\r\n"));

  reset_tx();
  feed("help\r\n");                    /* case-insensitive */
  AppProto_Task();
  check("HELP -> ACK,4,ENV?,TIME?", tx_has("ACK,4,ENV?,TIME?,TIME=YY"));

  /* Sequence numbers keep counting. */
  reset_tx();
  feed("ping\n");                      /* LF only is accepted too */
  AppProto_Task();
  check("LF-only line accepted", tx_has("ACK,5,PONG\r\n"));
}

static void test_time_set(void)
{
  AppTime_t t = {26u, 12u, 1u, 2u, 16u, 5u, 0u};

  reset_tx();
  feed("TIME=26,12,01,2,16,05,00\r\n");
  AppProto_Task();
  check("valid TIME= -> ACK,TIME,OK",
        tx_has("ACK,6,TIME,OK,2026-12-01 16:05:00\r\n"));
  check("valid TIME= commits clock", memcmp((const void *)&g_time, &t, sizeof(t)) == 0);
  check("valid TIME= updates LCD status", strcmp(s_status, "TIME SET") == 0);

  reset_tx();
  feed("TIME=26,13,01,2,16,05,00\r\n");
  AppProto_Task();
  check("month 13 -> ERR,TIME,RANGE", tx_has("ERR,7,TIME,RANGE\r\n"));
  check("rejected TIME= keeps clock", memcmp((const void *)&g_time, &t, sizeof(t)) == 0);

  reset_tx();
  feed("TIME=26,02,30,2,16,05,00\r\n");     /* 2026-02-30 does not exist */
  AppProto_Task();
  check("Feb 30 -> ERR,TIME,RANGE", tx_has("ERR,8,TIME,RANGE\r\n"));

  reset_tx();
  feed("TIME=26,12\r\n");
  AppProto_Task();
  check("too few fields -> ERR,TIME,FORMAT", tx_has("ERR,9,TIME,FORMAT\r\n"));

  reset_tx();
  feed("TIME=26,12,01,2,16,05,00x\r\n");
  AppProto_Task();
  check("trailing junk -> ERR,TIME,FORMAT",
        tx_has("ERR,10,TIME,FORMAT\r\n"));

  reset_tx();
  feed("TIME=100,1,1,1,0,0,0\r\n");         /* 100 wraps in uint8_t */
  AppProto_Task();
  check("year 100 -> ERR,TIME,RANGE", tx_has("ERR,11,TIME,RANGE\r\n"));

  reset_tx();
  feed("FOO\r\n");
  AppProto_Task();
  check("unknown command -> ERR,CMD,UNKNOWN",
        tx_has("ERR,12,CMD,UNKNOWN\r\n"));

  reset_tx();
  feed("\r\n");
  AppProto_Task();
  check("blank line is silent", s_tx_len == 0u);
}

static void test_line_limits(void)
{
  char longline[90];
  char expected[64];

  memset(longline, 'A', sizeof(longline));
  longline[sizeof(longline) - 2u] = '\r';
  longline[sizeof(longline) - 1u] = '\n';

  reset_tx();
  feed_bytes((const uint8_t *)longline, sizeof(longline));
  AppProto_Task();
  /* sequence continues from the previous test (13) */
  (void)snprintf(expected, sizeof(expected), "ERR,13,LINE,LONG\r\n");
  check("over-long line -> ERR,LINE,LONG", tx_has(expected));

  /* Line buffer must have been reset: a normal command still works. */
  reset_tx();
  feed("PING\r\n");
  AppProto_Task();
  check("parser recovers after long line", tx_has(",PONG\r\n"));
}

static void test_legacy_binary(void)
{
  const uint8_t frame[7] = {26u, 12u, 1u, 2u, 16u, 5u, 0u};

  reset_tx();
  feed_bytes(frame, sizeof(frame));
  AppProto_Task();
  check("legacy 7-byte frame -> ACK,TIME,OK",
        tx_has("TIME,OK,2026-12-01 16:05:00\r\n"));

  reset_tx();
  feed_bytes(frame, 3u);               /* stalled capture ... */
  AppProto_Task();                     /* ... needs one pass to be parsed */
  s_tick += 400u;
  AppProto_Task();
  check("stalled binary frame -> ERR,BIN,ABORT",
        tx_has("ERR,0,BIN,ABORT\r\n"));

  reset_tx();
  feed("PING\r\n");
  AppProto_Task();
  check("text works after aborted frame", tx_has(",PONG\r\n"));
}

static void test_dht_failure_report(void)
{
  s_valid = 0u;
  reset_tx();
  s_tick += 2000u;
  AppProto_Task();
  check("invalid DHT -> ENV,--,--", tx_has("ENV,--,--,READ ERROR\r\n"));
  check("invalid DHT -> one ERR,DHT11,READ", tx_count("ERR,0,DHT11,READ") == 1);

  reset_tx();
  s_tick += 2000u;
  AppProto_Task();
  check("DHT error not repeated while bad", tx_count("ERR,0,DHT11,READ") == 0);

  s_valid = 1u;
  reset_tx();
  s_tick += 2000u;
  AppProto_Task();
  check("DHT recovery -> ENV,OK", tx_has("ENV,25.3,60.1,OK\r\n"));

  s_temp = -52;
  reset_tx();
  s_tick += 2000u;
  AppProto_Task();
  check("negative temperature -> ENV,-5.2", tx_has("ENV,-5.2,60.1,OK\r\n"));
  s_temp = 253;
}

static void test_sequence_wrap(void)
{
  int i;
  int last_seq = 0;

  for (i = 0; i < 260; i++)
  {
    reset_tx();
    feed("PING\r\n");
    AppProto_Task();
    if (sscanf(s_tx, "ACK,%d,PONG", &last_seq) != 1)
    {
      break;
    }
  }
  check("sequence wraps inside 1..255", last_seq >= 1 && last_seq <= 255);
  check("sequence actually wrapped", i == 260 && last_seq != 0);
}

int main(void)
{
  printf("== host test: app_proto.c line protocol ==\n");

  AppProto_Init();
  test_periodic();
  test_commands();
  test_time_set();
  test_line_limits();
  test_legacy_binary();
  test_dht_failure_report();
  test_sequence_wrap();

  printf("== %s: %d failure(s) ==\n", (s_failures == 0) ? "PASS" : "FAIL",
         s_failures);
  return (s_failures == 0) ? 0 : 1;
}


