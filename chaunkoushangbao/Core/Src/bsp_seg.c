#include "bsp_seg.h"
#include "app_clock.h"

/* FSMC NE3, 16-bit write: high byte = digit select, low byte = segment code. */
#define SEG_BASE          0x68000000u
#define SEG_BUS16(addr)   (*(volatile uint16_t *)(addr))

/* Common-anode segment codes: segment low level lights. */
static const uint8_t s_pattern[11] =
{
  0xC0u, 0xF9u, 0xA4u, 0xB0u, 0x99u,
  0x92u, 0x82u, 0xF8u, 0x80u, 0x90u,
  0xFFu
};

/* Digit select: active low, one bit per digit. */
static const uint8_t s_sel[6u] =
{
  0xFEu, 0xFDu, 0xFBu, 0xF7u, 0xEFu, 0xDFu
};

static volatile uint8_t s_buf[6u] = {10u, 10u, 10u, 10u, 10u, 10u};
static volatile uint8_t s_pos;

static void SEG_Write(uint16_t word)
{
  SEG_BUS16(SEG_BASE) = word;
}

static void SEG_AllOff(void)
{
  uint8_t i;
  for (i = 0u; i < 6u; i++)
  {
    SEG_Write((uint16_t)(((uint16_t)s_sel[i] << 8) | s_pattern[10u]));
  }
}

void SEG_Init(void)
{
  uint8_t i;
  for (i = 0u; i < 6u; i++)
  {
    s_buf[i] = 10u;
  }
  s_pos = 0u;
  SEG_AllOff();
}

static void SEG_SetTime(uint8_t hour, uint8_t minute, uint8_t second)
{
  if (hour > 23u || minute > 59u || second > 59u)
  {
    uint8_t i;
    for (i = 0u; i < 6u; i++)
    {
      s_buf[i] = 10u;
    }
    return;
  }

  s_buf[0] = (uint8_t)(hour / 10u);
  s_buf[1] = (uint8_t)(hour % 10u);
  s_buf[2] = (uint8_t)(minute / 10u);
  s_buf[3] = (uint8_t)(minute % 10u);
  s_buf[4] = (uint8_t)(second / 10u);
  s_buf[5] = (uint8_t)(second % 10u);
}

void SEG_ScanISR(void)
{
  uint8_t pos = s_pos;
  uint8_t val = s_buf[pos];

  if (val > 10u)
  {
    val = 10u;
  }

  SEG_Write((uint16_t)(((uint16_t)s_sel[pos] << 8) | s_pattern[val]));

  pos++;
  if (pos >= 6u)
  {
    pos = 0u;
  }
  s_pos = pos;
}

void SEG_UpdateClock(void)
{
  SEG_SetTime(g_time.hour, g_time.minute, g_time.second);
}
