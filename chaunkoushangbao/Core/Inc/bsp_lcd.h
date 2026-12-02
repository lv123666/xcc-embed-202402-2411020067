#ifndef __BSP_LCD_H
#define __BSP_LCD_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>

#define LCD_WIDTH   320u
#define LCD_HEIGHT  240u

#define LCD_COLOR_BLACK   0x0000u
#define LCD_COLOR_WHITE   0xFFFFu
#define LCD_COLOR_BLUE    0x001Fu
#define LCD_COLOR_RED     0xF800u
#define LCD_COLOR_GREEN   0x07E0u
#define LCD_COLOR_GREY    0xC618u
#define LCD_COLOR_CYAN    0x07FFu
#define LCD_COLOR_DARK    0x0861u
#define LCD_COLOR_NAVY    0x10A2u
#define LCD_COLOR_YELLOW  0xFFE0u

typedef struct
{
  uint8_t        width;
  uint8_t        height;
  const uint8_t *data;   /* row-major, MSB first, (width+7)/8 bytes per row */
} LcdFont;

extern const LcdFont font8x16;
extern const LcdFont font16x32;
extern const LcdFont font12x24;

void LCD_Init(void);
void LCD_Fill(uint16_t color);
void LCD_FillRect(int16_t x, int16_t y, int16_t w, int16_t h, uint16_t color);
void LCD_DrawString(int16_t x, int16_t y, const char *text,
                    const LcdFont *font, uint16_t fg, uint16_t bg);
uint16_t LCD_GetWidth(void);
uint16_t LCD_GetHeight(void);
void LCD_DebugSelfTest(void);
void LCD_DebugPattern(void);
void LCD_DebugSchemes(void);
void LCD_DebugReadback(void);
void LCD_DebugFillCheck(void);

#ifdef __cplusplus
}
#endif

#endif /* __BSP_LCD_H */
