/* Minimal stand-ins for the two CubeMX headers app_proto.c needs, so the
 * protocol logic can be compiled and exercised on a PC (zig cc / gcc).
 * Nothing here talks to real hardware: HAL_UART_Transmit appends to a
 * capture buffer owned by test_proto.c. */
#ifndef HOST_TEST_MAIN_H
#define HOST_TEST_MAIN_H

#include <stdint.h>

typedef enum
{
  HAL_OK = 0x00,
  HAL_ERROR = 0x01,
  HAL_BUSY = 0x02,
  HAL_TIMEOUT = 0x03
} HAL_StatusTypeDef;

typedef struct
{
  int unused;
} UART_HandleTypeDef;

HAL_StatusTypeDef HAL_UART_Transmit(UART_HandleTypeDef *huart, uint8_t *data,
                                    uint16_t len, uint32_t timeout);
uint32_t HAL_GetTick(void);

#endif
