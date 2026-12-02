/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file    main.c
  * @brief   濞戞挻褰冭ぐ娑欑▔婵犲啫袚閻庡湱鍋ら悰娆撴晬濮橆厾澧￠柡?+ DHT11 婵炴挴鏅滅粻宥嗘償閿旂偓纾ф繛?+ LCD/闁轰焦澹嗛悥婊呯不閳╁啯鈻旂紒鈧?  *
  *  USART1 PA9/PA10, 115200 8N1, one byte per RX interrupt.
  *  Text line protocol (CRLF): ENV? / TIME? / TIME=YY,MM,DD,W,hh,mm,ss /
  *  PING, plus the legacy 7-byte binary time frame.
  *  TIM6: 1 Hz software clock (no RTC, date does not roll over).
  *  TIM7: 1 kHz 6-digit 7-segment multiplex.
  *  FSMC Bank4/NE4: 320x240 LCD; Bank3/NE3: segment latches.
  ******************************************************************************
  */
/* USER CODE END Header */

#include "main.h"
#include "gpio.h"
#include "tim.h"
#include "usart.h"
#include "fsmc.h"

#include "app_clock.h"
#include "app_proto.h"
#include "app_ui.h"
#include "app_key.h"
#include "dht11.h"
#include "bsp_lcd.h"
#include "bsp_seg.h"

#include <stdio.h>

void SystemClock_Config(void);

int main(void)
{
  HAL_Init();
  SystemClock_Config();

  MX_GPIO_Init();
  MX_FSMC_Init();
  MX_USART1_UART_Init();
  MX_TIM6_Init();
  MX_TIM7_Init();

  AppClock_Init();
  DHT11_Init();
  SEG_Init();
  SEG_UpdateClock();
  AppUi_Init();      /* LCD init takes a few hundred ms */
  AppKey_Init();     /* PE0/PE1/PE2 after the GPIO init above */
  AppProto_Init();   /* arm USART1 RX only after the UI is ready */

  /* Panel bring-up diagnostics finished; removed. */
  /* debug hooks removed */

  HAL_TIM_Base_Start_IT(&htim6);
  HAL_TIM_Base_Start_IT(&htim7);

  printf("\r\nBOOT,chaunkoushangbao,1.0,USART1 115200 8N1\r\n");
  printf("HELP: ENV? | TIME? | TIME=YY,MM,DD,W,hh,mm,ss | PING\r\n");

  while (1)
  {
    AppProto_Task();   /* drain RX queue, ACK, validate, report */
    DHT11_Task();      /* 2 s sampling state machine           */
    AppKey_Task();     /* PE0/PE1/PE2 time adjustment          */
    SEG_UpdateClock();
    AppUi_Task();      /* redraw dirty regions */
  }
}

/**
  * @brief System Clock Configuration: HSE 8 MHz -> 168 MHz, same as the
  *        template project (PLLM 4, PLLN 168, PLLP 2, PLLQ 4).
  */
void SystemClock_Config(void)
{
  RCC_OscInitTypeDef RCC_OscInitStruct = {0};
  RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};

  __HAL_RCC_PWR_CLK_ENABLE();

  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSE;
  RCC_OscInitStruct.HSEState = RCC_HSE_ON;
  RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON;
  RCC_OscInitStruct.PLL.PLLSource = RCC_PLLSOURCE_HSE;
  RCC_OscInitStruct.PLL.PLLM = 4;
  RCC_OscInitStruct.PLL.PLLN = 168;
  RCC_OscInitStruct.PLL.PLLP = RCC_PLLP_DIV2;
  RCC_OscInitStruct.PLL.PLLQ = 4;
  if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK)
  {
    Error_Handler();
  }

  RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK | RCC_CLOCKTYPE_SYSCLK |
                                RCC_CLOCKTYPE_PCLK1 | RCC_CLOCKTYPE_PCLK2;
  RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
  RCC_ClkInitStruct.AHBCLKDivider = RCC_SYSCLK_DIV1;
  RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV4;
  RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV2;

  if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_5) != HAL_OK)
  {
    Error_Handler();
  }
}

void Error_Handler(void)
{
  __disable_irq();
  while (1)
  {
  }
}

#ifdef USE_FULL_ASSERT
void assert_failed(uint8_t *file, uint32_t line)
{
  (void)file;
  (void)line;
}
#endif
