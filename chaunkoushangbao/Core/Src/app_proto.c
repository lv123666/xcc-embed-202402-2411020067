#include "app_proto.h"
#include "app_clock.h"
#include "app_ui.h"
#include "dht11.h"
#include "usart.h"
#include "main.h"

#include <stdio.h>
#include <string.h>

/* ------------------------------------------------------------------ */
/* Link protocol (see README section 4)                               */
/*                                                                    */
/* Board -> PC, ASCII lines terminated with CRLF:                     */
/*   BOOT,chaunkoushangbao,1.0,USART1 115200 8N1      (once)          */
/*   ACK,<seq>,<CMD>[,<detail>]                       (per command)   */
/*   ERR,<seq>,<SRC>,<CODE>                           (error)         */
/*   ENV,<temp>,<hum>,<STATUS>                        (2 s + on ask)  */
/*   TIME,<YYYY-MM-DD hh:mm:ss>,<Weekday>             (2 s + on ask)  */
/*                                                                    */
/* PC -> board, ASCII lines:                                          */
/*   ENV?  TIME?  PING  HELP                                          */
/*   TIME=YY,MM,DD,W,hh,mm,ss     (W: Monday=1 ... Sunday=7)          */
/*                                                                    */
/* The legacy 7-byte binary frame (year,month,day,weekday,hour,min,   */
/* sec) is still accepted: a byte outside printable ASCII starts a    */
/* 7-byte capture, so old tools keep working.  The reply is the same  */
/* text ACK/ERR line, not the old per-byte counter byte.              */
/* ------------------------------------------------------------------ */

#define RXQ_SIZE     128u
#define LINE_MAX     64u
#define REPORT_MS    2000u
#define BIN_TIMEOUT  300u

static volatile uint8_t  s_queue[RXQ_SIZE];
static volatile uint16_t s_head;
static volatile uint16_t s_tail;
static volatile uint32_t s_dropped;
static volatile uint32_t s_last_rx_tick;

static char    s_line[LINE_MAX];
static uint8_t s_len;
static uint8_t s_line_overflow;

static uint8_t s_bin[7];
static uint8_t s_bin_len;

static uint8_t  s_seq;
static uint8_t  s_bin_ack_count;
static uint32_t s_report_tick;
static uint8_t  s_dht_error_latched;
static uint32_t s_uart_err_seen;
static uint32_t s_error_count;

extern volatile uint32_t g_uart_error_count;   /* usart.c */

static const char *const s_week[8] =
{
  "", "Monday", "Tuesday", "Wednesday", "Thursday",
  "Friday", "Saturday", "Sunday"
};

/* ---------------------------- output ------------------------------ */

static void tx_bytes(const char *data, uint16_t len)
{
  (void)HAL_UART_Transmit(&huart1, (uint8_t *)data, len, 100);
}

static void tx_line(const char *text)
{
  tx_bytes(text, (uint16_t)strlen(text));
  tx_bytes("\r\n", 2u);
}

static void fmt_datetime(char *out, size_t n)
{
  (void)snprintf(out, n, "%04u-%02u-%02u %02u:%02u:%02u",
                 (unsigned)(2000u + g_time.year), (unsigned)g_time.month,
                 (unsigned)g_time.day, (unsigned)g_time.hour,
                 (unsigned)g_time.minute, (unsigned)g_time.second);
}

static const char *weekday_name(uint8_t weekday)
{
  if (weekday < 1u || weekday > 7u)
  {
    return "?";
  }
  return s_week[weekday];
}

/* ENV line: "ENV,-5.2,60.1,OK" or "ENV,--,--,READ ERROR". */
static void fmt_env(char *out, size_t n)
{
  int16_t  temp = DHT11_GetTempX10();
  uint16_t hum  = DHT11_GetHumX10();
  int16_t  at   = (int16_t)((temp < 0) ? -temp : temp);

  if (!DHT11_HasValid())
  {
    (void)snprintf(out, n, "ENV,--,--,%s", DHT11_GetStatus());
    return;
  }

  (void)snprintf(out, n, "ENV,%s%d.%d,%u.%u,%s",
                 (temp < 0) ? "-" : "", (int)(at / 10), (int)(at % 10),
                 (unsigned)(hum / 10u), (unsigned)(hum % 10u), "OK");
}

static void fmt_time(char *out, size_t n)
{
  char stamp[32];

  fmt_datetime(stamp, sizeof(stamp));
  (void)snprintf(out, n, "TIME,%s,%s", stamp, weekday_name(g_time.weekday));
}

static void next_seq(void)
{
  s_seq++;
  if (s_seq == 0u)
  {
    s_seq = 1u;
  }
}

static void send_ack(const char *detail)
{
  char buf[96];

  next_seq();
  (void)snprintf(buf, sizeof(buf), "ACK,%u,%s", (unsigned)s_seq, detail);
  tx_line(buf);
}

static void send_err(const char *detail)
{
  char buf[96];

  next_seq();
  (void)snprintf(buf, sizeof(buf), "ERR,%u,%s", (unsigned)s_seq, detail);
  tx_line(buf);
  s_error_count++;
}

/* Unsolicited error line: seq 0 marks "not a reply to a command". */
static void send_event_err(const char *source, const char *code)
{
  char buf[64];

  (void)snprintf(buf, sizeof(buf), "ERR,0,%s,%s", source, code);
  tx_line(buf);
  s_error_count++;
}

/* ---------------------------- helpers ----------------------------- */

static int equals_ci(const char *a, const char *b)
{
  while (*a != '\0' && *b != '\0')
  {
    char ca = *a;
    char cb = *b;

    if (ca >= 'a' && ca <= 'z') ca = (char)(ca - 'a' + 'A');
    if (cb >= 'a' && cb <= 'z') cb = (char)(cb - 'a' + 'A');
    if (ca != cb)
    {
      return 0;
    }
    a++;
    b++;
  }
  return (*a == '\0' && *b == '\0') ? 1 : 0;
}

static int starts_ci(const char *text, const char *prefix)
{
  while (*prefix != '\0')
  {
    char ca = *text;
    char cp = *prefix;

    if (ca >= 'a' && ca <= 'z') ca = (char)(ca - 'a' + 'A');
    if (cp >= 'a' && cp <= 'z') cp = (char)(cp - 'a' + 'A');
    if (ca != cp)
    {
      return 0;
    }
    text++;
    prefix++;
  }
  return 1;
}

/* ------------------------- time handling -------------------------- */

static void commit_time(const AppTime_t *t)
{
  AppClock_Commit(t);
  AppUi_SetStatus("TIME SET");
  tx_line("TIME,OK");
}

static void reject_time(void)
{
  AppUi_SetStatus("INVALID PACKET");
  tx_line("TIME,INVALID");
  s_bin_ack_count = 0u;
}

/* Teacher host expects one legacy-style ACK per raw binary byte, followed by
 * a TIME,OK / TIME,INVALID result for the completed 7-byte date packet. */
static void send_bin_ack(void)
{
  char buf[32];

  s_bin_ack_count++;
  (void)snprintf(buf, sizeof(buf), "ACK,%u", (unsigned)s_bin_ack_count);
  tx_line(buf);
}

static void handle_binary_frame(void)
{
  AppTime_t candidate;

  if (s_bin[0] == 0xFFu && s_bin[1] == 0xFFu && s_bin[2] == 0xFFu &&
      s_bin[3] == 0xFFu && s_bin[4] == 0xFFu && s_bin[5] == 0xFFu &&
      s_bin[6] == 0xFFu)
  {
    s_bin_len = 0u;
    reject_time();
    return;
  }

  candidate.year    = s_bin[0];
  candidate.month   = s_bin[1];
  candidate.day     = s_bin[2];
  candidate.weekday = s_bin[3];
  candidate.hour    = s_bin[4];
  candidate.minute  = s_bin[5];
  candidate.second  = s_bin[6];
  s_bin_len = 0u;

  if (AppClock_IsValid(&candidate))
  {
    commit_time(&candidate);
  }
  else
  {
    reject_time();
  }
}

static void handle_time_set(const char *params)
{
  AppTime_t   t;
  unsigned    y, mo, d, w, hh, mi, ss;
  int         fields;
  int         consumed = 0;
  const char *rest;

  t.year = 0u; t.month = 0u; t.day = 0u; t.weekday = 0u;
  t.hour = 0u; t.minute = 0u; t.second = 0u;

  fields = sscanf(params, "%u,%u,%u,%u,%u,%u,%u%n",
                  &y, &mo, &d, &w, &hh, &mi, &ss, &consumed);

  if (fields != 7)
  {
    AppUi_SetStatus("INVALID PACKET");
    send_err("TIME,FORMAT");
    return;
  }

  /* Reject trailing garbage such as "TIME=26,12,01,2,16,02,22x". */
  rest = params + consumed;
  while (*rest == ' ' || *rest == '\t')
  {
    rest++;
  }
  if (*rest != '\0')
  {
    AppUi_SetStatus("INVALID PACKET");
    send_err("TIME,FORMAT");
    return;
  }

  t.year    = (uint8_t)y;
  t.month   = (uint8_t)mo;
  t.day     = (uint8_t)d;
  t.weekday = (uint8_t)w;
  t.hour    = (uint8_t)hh;
  t.minute  = (uint8_t)mi;
  t.second  = (uint8_t)ss;

  /* y > 255 would wrap silently: reject before narrowing. */
  if (y > 99u || mo > 12u || d > 31u || w > 7u ||
      hh > 23u || mi > 59u || ss > 59u)
  {
    reject_time();
    return;
  }

  if (AppClock_IsValid(&t))
  {
    commit_time(&t);
  }
  else
  {
    reject_time();
  }
}

/* --------------------------- line RX ------------------------------ */

static void handle_line(void)
{
  char *line = s_line;
  char  buf[96];
  size_t len;

  s_line[s_len] = '\0';
  s_len = 0u;

  if (s_line_overflow)
  {
    s_line_overflow = 0u;
    send_err("LINE,LONG");
    return;
  }

  while (*line == ' ')
  {
    line++;
  }
  len = strlen(line);
  while (len > 0u && (line[len - 1u] == ' ' || line[len - 1u] == '\t'))
  {
    line[--len] = '\0';
  }

  if (len == 0u)
  {
    return;                       /* blank line: no ACK, no error */
  }

  if (equals_ci(line, "ENV?"))
  {
    send_ack("ENV");
    fmt_env(buf, sizeof(buf));
    tx_line(buf);
  }
  else if (equals_ci(line, "TIME?"))
  {
    send_ack("TIME");
    fmt_time(buf, sizeof(buf));
    tx_line(buf);
  }
  else if (equals_ci(line, "PING"))
  {
    send_ack("PONG");
  }
  else if (equals_ci(line, "HELP") || equals_ci(line, "HELP?"))
  {
    send_ack("ENV?,TIME?,TIME=YY,MM,DD,W,hh,mm,ss,PING");
  }
  else if (starts_ci(line, "TIME="))
  {
    handle_time_set(line + 5);
  }
  else
  {
    send_err("CMD,UNKNOWN");
  }
}

/* -------------------------- public API ---------------------------- */

void AppProto_Init(void)
{
  s_head = 0u;
  s_tail = 0u;
  s_dropped = 0u;
  s_len = 0u;
  s_line_overflow = 0u;
  s_bin_len = 0u;
  s_bin_ack_count = 0u;
  s_len = 0u;
  s_line[0] = '\0';
  s_seq = 0u;
  s_report_tick = HAL_GetTick();
  s_last_rx_tick = HAL_GetTick();
  s_dht_error_latched = 0u;
  s_uart_err_seen = g_uart_error_count;
  s_error_count = 0u;

  AppUart_StartRx();
}

void AppProto_RxISR(uint8_t byte)
{
  uint16_t next = (uint16_t)((s_head + 1u) & (RXQ_SIZE - 1u));

  s_last_rx_tick = HAL_GetTick();

  if (next != s_tail)
  {
    s_queue[s_head] = byte;
    s_head = next;
  }
  else
  {
    s_dropped++;                  /* full: keep the oldest, count loss */
  }
}

void AppProto_Task(void)
{
  uint8_t  byte;
  uint32_t now = HAL_GetTick();
  char     buf[96];

  /* Abandon a stalled binary frame so the parser cannot get stuck. */
  if (s_bin_len > 0u && (uint32_t)(now - s_last_rx_tick) > BIN_TIMEOUT)
  {
    s_bin_len = 0u;
    send_event_err("BIN", "ABORT");
  }

  while (s_tail != s_head)
  {
    byte = s_queue[s_tail];
    s_tail = (uint16_t)((s_tail + 1u) & (RXQ_SIZE - 1u));

    if (s_bin_len > 0u)
    {
      s_bin[s_bin_len++] = byte;
      send_bin_ack();
      if (s_bin_len >= 7u)
      {
        handle_binary_frame();
        s_bin_ack_count = 0u;
      }
    }
    else if (byte == '\r')
    {
      /* ignore: CRLF and LF are both accepted */
    }
    else if (byte == '\n')
    {
      handle_line();
    }
    else if (byte < 0x20u || byte > 0x7Eu)
    {
      s_bin[0] = byte;
      s_bin_len = 1u;              /* legacy 7-byte frame starts here */
    }
    else
    {
      if (s_len < (LINE_MAX - 1u))
      {
        s_line[s_len++] = (char)byte;
      }
      else
      {
        s_line_overflow = 1u;
      }
    }
  }

  /* ENV + TIME every 2 s, no sequence number. */
  now = HAL_GetTick();
  if ((uint32_t)(now - s_report_tick) >= REPORT_MS)
  {
    s_report_tick = now;
    fmt_env(buf, sizeof(buf));
    tx_line(buf);
    fmt_time(buf, sizeof(buf));
    tx_line(buf);
  }

  /* Report the first DHT11 failure of a bad streak (not every sample). */
  if (!DHT11_HasValid())
  {
    const char *st = DHT11_GetStatus();

    if (!s_dht_error_latched && st[0] == 'R')
    {
      s_dht_error_latched = 1u;
      send_event_err("DHT11", "READ");
    }
  }
  else
  {
    s_dht_error_latched = 0u;
  }

  /* UART overrun / framing errors counted in usart.c. */
  if (g_uart_error_count != s_uart_err_seen)
  {
    s_uart_err_seen = g_uart_error_count;
    (void)snprintf(buf, sizeof(buf), "ERR,0,UART,%lu",
                   (unsigned long)s_uart_err_seen);
    tx_line(buf);
    s_error_count++;
  }
}

uint32_t AppProto_GetAck(void)
{
  return s_seq;
}

uint32_t AppProto_GetDropCount(void)
{
  return s_dropped;
}

uint32_t AppProto_GetErrorCount(void)
{
  return s_error_count;
}
