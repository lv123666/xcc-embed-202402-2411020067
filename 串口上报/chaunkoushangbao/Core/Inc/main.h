/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file    main.h
  * @brief   Header for main.c module
  ******************************************************************************
  */
/* USER CODE END Header */

#ifndef __MAIN_H
#define __MAIN_H

#ifdef __cplusplus
extern "C" {
#endif

#include "stm32f4xx_hal.h"

void Error_Handler(void);

/* DHT11 data line: PC13, external 4.7k pull-up */
#define DHT11_DATA_Pin        GPIO_PIN_13
#define DHT11_DATA_GPIO_Port  GPIOC

/* PE0/PE1/PE2 time-adjust keys (active low, internal pull-up) */
#define KEY_SEL_Pin           GPIO_PIN_0
#define KEY_SEL_GPIO_Port     GPIOE
#define KEY_UP_Pin            GPIO_PIN_1
#define KEY_UP_GPIO_Port      GPIOE
#define KEY_DN_Pin            GPIO_PIN_2
#define KEY_DN_GPIO_Port      GPIOE

#ifdef __cplusplus
}
#endif

#endif /* __MAIN_H */
