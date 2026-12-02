#include "bsp_lcd.h"
#include "main.h"
#include <stdio.h>

/* FSMC Bank4 / NE4, 16-bit bus, A6 = register select.
 *   write to base + 0x7E -> command (A6 = 0)
 *   write to base + 0x80 -> data    (A6 = 1)
 * The board decodes the whole A[6:0] range, not just A6: the earlier
 * LCD_Comm bring-up read ID 0x9341 only when commands went to 0x6C00007E.
 * Using base + 0x00 (all low address lines) does not reach the panel.
 */
#define LCD_BASE  0x6C000000u
#define LCD_REG   (*(volatile uint16_t *)(LCD_BASE + 0x7Eu))
#define LCD_RAM   (*(volatile uint16_t *)(LCD_BASE + 0x80u))

static void lcd_write_cmd(uint16_t cmd)
{
  LCD_REG = cmd;
}

static void lcd_write_data(uint16_t data)
{
  LCD_RAM = data;
}

/* The panel and reference firmware use a 16-bit FSMC RGB565 bus: write the
 * whole halfword in one bus cycle. Splitting the color into two bytes was
 * the earlier bring-up experiment and caused color/byte misalignment. */
static void lcd_write_pixel(uint16_t color)
{
  LCD_RAM = color;
}

static void lcd_write_param16(uint16_t value)
{
  LCD_RAM = value;
}

static void lcd_write_coord(uint16_t value)
{
  lcd_write_data((uint16_t)(value >> 8));
  lcd_write_data((uint16_t)(value & 0xFFu));
}

static void lcd_set_window(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1)
{
  lcd_write_cmd(0x2Au);          /* column address set */
  lcd_write_coord(x0);
  lcd_write_coord(x1);

  lcd_write_cmd(0x2Bu);          /* row address set */
  lcd_write_coord(y0);
  lcd_write_coord(y1);

  lcd_write_cmd(0x2Cu);          /* memory write */
}

void LCD_Init(void)
{
  lcd_write_cmd(0x01);           /* software reset */
  HAL_Delay(120);

  lcd_write_cmd(0xCF);
  lcd_write_data(0x00);
  lcd_write_data(0xC1);
  lcd_write_data(0x30);

  lcd_write_cmd(0xED);
  lcd_write_data(0x64);
  lcd_write_data(0x03);
  lcd_write_data(0x12);
  lcd_write_data(0x81);

  lcd_write_cmd(0xE8);
  lcd_write_data(0x85);
  lcd_write_data(0x10);
  lcd_write_data(0x7A);

  lcd_write_cmd(0xCB);
  lcd_write_data(0x39);
  lcd_write_data(0x2C);
  lcd_write_data(0x00);
  lcd_write_data(0x34);
  lcd_write_data(0x02);

  lcd_write_cmd(0xF7);
  lcd_write_data(0x20);

  lcd_write_cmd(0xEA);
  lcd_write_data(0x00);
  lcd_write_data(0x00);

  lcd_write_cmd(0xC0);           /* power control 1 */
  lcd_write_data(0x1B);

  lcd_write_cmd(0xC1);           /* power control 2 */
  lcd_write_data(0x01);

  lcd_write_cmd(0xC5);           /* VCOM control 1 */
  lcd_write_data(0x30);
  lcd_write_data(0x30);

  lcd_write_cmd(0xC7);           /* VCOM control 2 */
  lcd_write_data(0xB7);

  lcd_write_cmd(0x36);           /* memory access control: landscape */
  lcd_write_data(0x68);

  lcd_write_cmd(0x3A);           /* pixel format: 16 bit per pixel */
  lcd_write_data(0x55);

  lcd_write_cmd(0xB1);           /* frame rate */
  lcd_write_data(0x00);
  lcd_write_data(0x1A);

  lcd_write_cmd(0xB6);           /* display function control */
  lcd_write_data(0x0A);
  lcd_write_data(0xA2);

  lcd_write_cmd(0xF2);
  lcd_write_data(0x00);

  lcd_write_cmd(0x26);
  lcd_write_data(0x01);

  lcd_write_cmd(0xE0);
  lcd_write_data(0x0F); lcd_write_data(0x2A); lcd_write_data(0x28);
  lcd_write_data(0x08); lcd_write_data(0x0E); lcd_write_data(0x08);
  lcd_write_data(0x54); lcd_write_data(0xA9); lcd_write_data(0x43);
  lcd_write_data(0x0A); lcd_write_data(0x0F); lcd_write_data(0x00);
  lcd_write_data(0x00); lcd_write_data(0x00); lcd_write_data(0x00);

  lcd_write_cmd(0xE1);
  lcd_write_data(0x00); lcd_write_data(0x15); lcd_write_data(0x17);
  lcd_write_data(0x07); lcd_write_data(0x11); lcd_write_data(0x06);
  lcd_write_data(0x2B); lcd_write_data(0x56); lcd_write_data(0x3C);
  lcd_write_data(0x05); lcd_write_data(0x10); lcd_write_data(0x0F);
  lcd_write_data(0x3F); lcd_write_data(0x3F); lcd_write_data(0x0F);

  lcd_write_cmd(0x11);           /* sleep out */
  HAL_Delay(120);
  lcd_write_cmd(0x29);           /* display on */

  LCD_Fill(LCD_COLOR_DARK);
}

void LCD_Fill(uint16_t color)
{
  uint32_t i;

  lcd_set_window(0, 0, LCD_WIDTH - 1u, LCD_HEIGHT - 1u);
  for (i = 0; i < (uint32_t)LCD_WIDTH * LCD_HEIGHT; i++)
  {
    lcd_write_pixel(color);
  }
}

void LCD_FillRect(int16_t x, int16_t y, int16_t w, int16_t h, uint16_t color)
{
  int32_t px, py;

  if (x < 0)
  {
    w = (int16_t)(w + x);
    x = 0;
  }
  if (y < 0)
  {
    h = (int16_t)(h + y);
    y = 0;
  }
  if (x >= (int16_t)LCD_WIDTH || y >= (int16_t)LCD_HEIGHT || w <= 0 || h <= 0)
  {
    return;
  }
  if ((x + w) > (int16_t)LCD_WIDTH)
  {
    w = (int16_t)(LCD_WIDTH - x);
  }
  if ((y + h) > (int16_t)LCD_HEIGHT)
  {
    h = (int16_t)(LCD_HEIGHT - y);
  }

  lcd_set_window((uint16_t)x, (uint16_t)y,
                 (uint16_t)(x + w - 1), (uint16_t)(y + h - 1));
  for (py = 0; py < h; py++)
  {
    for (px = 0; px < w; px++)
    {
      lcd_write_pixel(color);
    }
  }
}

void LCD_DrawString(int16_t x, int16_t y, const char *text,
                    const LcdFont *font, uint16_t fg, uint16_t bg)
{
  uint8_t  bytes_per_row;
  uint16_t row;
  uint8_t  bit;
  uint8_t  ch;
  const uint8_t *glyph;

  if (text == NULL || font == NULL)
  {
    return;
  }
  bytes_per_row = (uint8_t)((font->width + 7u) / 8u);

  while (*text != '\0')
  {
    ch = (uint8_t)(*text);
    if (ch < 32u || ch > 126u)
    {
      ch = 32u;
    }
    glyph = &font->data[(uint32_t)(ch - 32u) * font->height * bytes_per_row];

    if (x + font->width > (int16_t)LCD_WIDTH || y + font->height > (int16_t)LCD_HEIGHT)
    {
      break;
    }

    lcd_set_window((uint16_t)x, (uint16_t)y,
                   (uint16_t)(x + font->width - 1),
                   (uint16_t)(y + font->height - 1));

    for (row = 0; row < font->height; row++)
    {
      for (bit = 0; bit < font->width; bit++)
      {
        uint8_t value = glyph[(uint32_t)row * bytes_per_row + (bit / 8u)];
        lcd_write_pixel(((value >> (7u - (bit % 8u))) & 0x01u) ? fg : bg);
      }
    }

    x = (int16_t)(x + font->width);
    text++;
  }
}

uint16_t LCD_GetWidth(void)
{
  return LCD_WIDTH;
}

uint16_t LCD_GetHeight(void)
{
  return LCD_HEIGHT;
}

/* ---- temporary bring-up diagnostics (removed once the panel is verified) --- */


static void dbg_reads(uint8_t cmd, const char *tag)
{
  uint16_t r[4];
  uint32_t i;

  lcd_write_cmd(cmd);
  for (i = 0u; i < 4u; i++)
  {
    r[i] = LCD_RAM;
  }
  printf("DBG,RD,%s,%04X,%04X,%04X,%04X\r\n", tag, r[0], r[1], r[2], r[3]);
}

static void dbg_dump_ram(const char *tag, uint32_t base)
{
  volatile uint16_t *p = (volatile uint16_t *)(LCD_BASE + base);
  uint16_t r[8];
  uint32_t i;

  lcd_write_cmd(0x2Eu);
  for (i = 0u; i < 8u; i++)
  {
    r[i] = *p;
  }
  printf("DBG,%s,%04X,%04X,%04X,%04X,%04X,%04X,%04X,%04X\r\n",
         tag, r[0], r[1], r[2], r[3], r[4], r[5], r[6], r[7]);
}

void LCD_DebugSelfTest(void)
{
  printf("DBG,BTR4,%08X\r\n", (unsigned)*(volatile uint32_t *)0xA000001Cu);

  dbg_reads(0x0Bu, "MADCTL");
  dbg_reads(0x0Cu, "COLMOD");

  /* red pixel at (0,0) */
  lcd_set_window(0u, 0u, 0u, 0u);
  lcd_write_pixel(0xF800u);
  dbg_dump_ram("R80", 0x80u);
  dbg_dump_ram("RFE", 0xFEu);

  /* full screen green, then inspect two distant pixels */
  LCD_Fill(0x07E0u);
  lcd_set_window(10u, 10u, 10u, 10u);
  dbg_dump_ram("G00", 0x80u);
  dbg_dump_ram("G00FE", 0xFEu);
  lcd_set_window(300u, 230u, 300u, 230u);
  dbg_dump_ram("G31", 0x80u);
}
void LCD_DebugPattern(void)
{
  LCD_Fill(0x0000u);
  LCD_FillRect(0,   0, LCD_WIDTH, 80, 0xF800u);   /* red   */
  LCD_FillRect(0,  80, LCD_WIDTH, 80, 0x07E0u);   /* green */
  LCD_FillRect(0, 160, LCD_WIDTH, 80, 0x001Fu);   /* blue  */
  LCD_FillRect(0, 240, LCD_WIDTH, 80, 0xFFFFu);   /* white */
  printf("DBG,PAT,RGB666 bars R/G/B/W\r\n");
}

/* ---- temporary: four candidate pixel-writing schemes, one band each ------- */

static void scheme_write(uint8_t scheme, uint16_t color)
{
  uint8_t r5 = (uint8_t)((color >> 11) & 0x1Fu);
  uint8_t g6 = (uint8_t)((color >> 5) & 0x3Fu);
  uint8_t b5 = (uint8_t)(color & 0x1Fu);

  switch (scheme)
  {
    case 0:                                   /* 16-bit, high byte first */
      LCD_RAM = (uint16_t)(color >> 8);
      LCD_RAM = (uint16_t)(color & 0x00FFu);
      break;
    case 1:                                   /* 16-bit, low byte first */
      LCD_RAM = (uint16_t)(color & 0x00FFu);
      LCD_RAM = (uint16_t)(color >> 8);
      break;
    case 2:                                   /* 18-bit, R G B */
      LCD_RAM = (uint16_t)((uint16_t)(r5 << 1) << 2);
      LCD_RAM = (uint16_t)((uint16_t)g6 << 2);
      LCD_RAM = (uint16_t)((uint16_t)(b5 << 1) << 2);
      break;
    default:                                  /* 18-bit, G R B */
      LCD_RAM = (uint16_t)((uint16_t)g6 << 2);
      LCD_RAM = (uint16_t)((uint16_t)(r5 << 1) << 2);
      LCD_RAM = (uint16_t)((uint16_t)(b5 << 1) << 2);
      break;
  }
}

void LCD_DebugSchemes(void)
{
  uint8_t band;
  int32_t x, y;

  for (band = 0u; band < 2u; band++)
  {
    lcd_set_window(0u, (uint16_t)(band * 120u), LCD_WIDTH - 1u,
                   (uint16_t)(band * 120u + 119u));
    for (y = 0; y < 120; y++)
    {
      for (x = 0; x < (int32_t)LCD_WIDTH; x++)
      {
        scheme_write(band, (x < (int32_t)LCD_WIDTH / 2) ? 0xFFFFu : 0xF800u);
      }
    }
  }
  printf("DBG,SCHEMES,top=16hi bottom=16lo, left white right red\r\n");
}

/* Write one pixel with each scheme, then read the GRAM bytes back. The read
 * shows exactly how many bytes the panel consumed per pixel. */
void LCD_DebugReadback(void)
{
  uint8_t scheme;
  uint16_t bytes[8];
  uint32_t i;

  for (scheme = 0u; scheme < 4u; scheme++)
  {
    lcd_set_window(0u, 0u, 0u, 0u);
    scheme_write(scheme, 0xF800u);          /* red: 18-bit would be FC,00,00 */

    lcd_write_cmd(0x2Eu);
    for (i = 0u; i < 8u; i++)
    {
      bytes[i] = LCD_RAM;
    }
    printf("DBG,RB,%u,%02X,%02X,%02X,%02X,%02X,%02X,%02X,%02X\r\n",
           (unsigned)scheme, bytes[0], bytes[1], bytes[2], bytes[3],
           bytes[4], bytes[5], bytes[6], bytes[7]);
  }
}

static void dump_pixel(uint16_t x, uint16_t y, const char *tag)
{
  uint16_t a, b;

  lcd_set_window(x, y, x, y);
  lcd_write_cmd(0x2Eu);
  a = LCD_RAM;
  b = LCD_RAM;
  printf("DBG,PX,%s,%u,%u,%04X,%04X\r\n", tag, (unsigned)x, (unsigned)y, a, b);
}

/* Fill the whole screen with a colour using scheme 0 (16-bit) and then read
 * back three scattered pixels: if the window works, all three hold the same
 * two colour bytes. */
void LCD_DebugFillCheck(void)
{
  printf("DBG,FILL,start,cols=%04X\r\n", (unsigned)LCD_RAM);

  LCD_Fill(0xF800u);
  dump_pixel(0u, 0u, "a");
  dump_pixel(160u, 120u, "b");
  dump_pixel(319u, 239u, "c");

  LCD_Fill(0x07E0u);
  dump_pixel(0u, 0u, "d");
  dump_pixel(319u, 239u, "e");

  printf("DBG,FILL,done\r\n");
}
