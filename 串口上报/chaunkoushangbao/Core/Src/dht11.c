#include "dht11.h"
#include "main.h"
#include "app_ui.h"

#include <string.h>

#define DHT_MAX_WIDTHS      48u
#define DHT_CYCLES_PER_US   (SystemCoreClock / 1000000u)
#define DHT_BIT_1_MIN_US    50u

typedef enum
{
  DHT_IDLE = 0,
  DHT_START_LOW,
  DHT_WAIT_EDGES
} DhtState_t;

static volatile uint32_t s_width[DHT_MAX_WIDTHS];
static volatile uint32_t s_rise_cycles;
static volatile uint8_t  s_edge_count;
static volatile uint8_t  s_edge_pending;

static DhtState_t s_state;
static uint32_t   s_state_tick;
static uint32_t   s_last_start_tick;

static uint8_t  s_valid;
static int16_t  s_temp_x10;
static uint16_t s_hum_x10;
static char     s_status[16] = "WAIT";

static void dht_bus_low(void)
{
  GPIO_InitTypeDef gpio = {0};

  HAL_NVIC_DisableIRQ(EXTI15_10_IRQn);
  gpio.Pin = DHT11_DATA_Pin;
  gpio.Mode = GPIO_MODE_OUTPUT_OD;
  gpio.Pull = GPIO_NOPULL;
  gpio.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
  HAL_GPIO_Init(DHT11_DATA_GPIO_Port, &gpio);
  HAL_GPIO_WritePin(DHT11_DATA_GPIO_Port, DHT11_DATA_Pin, GPIO_PIN_RESET);
}

static void dht_bus_release(void)
{
  GPIO_InitTypeDef gpio = {0};

  gpio.Pin = DHT11_DATA_Pin;
  gpio.Mode = GPIO_MODE_IT_RISING_FALLING;
  gpio.Pull = GPIO_PULLUP;
  gpio.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
  HAL_GPIO_Init(DHT11_DATA_GPIO_Port, &gpio);

  /* Anchor the first measured pulse at the release instant.  Whether or not
   * the EXTI block happens to catch the rising edge produced by releasing
   * the line, the first falling edge always arrives at the end of the
   * sensor's 80 us response-low, so widths[1] is always the 80 us
   * response-high pulse and the 40 data bits start at widths[2]. */
  s_rise_cycles = DWT->CYCCNT;

  __HAL_GPIO_EXTI_CLEAR_IT(DHT11_DATA_Pin);
  HAL_NVIC_EnableIRQ(EXTI15_10_IRQn);
}

void DHT11_Init(void)
{
  CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
  DWT->CYCCNT = 0;
  DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;

  s_edge_count = 0;
  s_valid = 0;
  s_temp_x10 = 0;
  s_hum_x10 = 0;
  strcpy(s_status, "WAIT");

  dht_bus_release();

  s_state = DHT_IDLE;
  /* The datasheet wants >= 2 s between power-on and the first start. */
  s_last_start_tick = HAL_GetTick();
}

/* Both edges are timestamped with the DWT cycle counter (168 MHz),
 * which is far more accurate than HAL_GetTick() for 26/70 us pulses. */
void HAL_GPIO_EXTI_Callback(uint16_t GPIO_Pin)
{
  uint32_t now;

  if (GPIO_Pin != DHT11_DATA_Pin)
  {
    return;
  }
  now = DWT->CYCCNT;

  if (HAL_GPIO_ReadPin(DHT11_DATA_GPIO_Port, DHT11_DATA_Pin) == GPIO_PIN_SET)
  {
    s_rise_cycles = now;
  }
  else if (s_edge_count < DHT_MAX_WIDTHS)
  {
    s_width[s_edge_count] = now - s_rise_cycles;
    s_edge_count++;
    s_edge_pending = 1;
  }
}

static void dht_decode(void)
{
  uint32_t widths[48];
  uint8_t  data[5] = {0, 0, 0, 0, 0};
  uint8_t  i;
  uint8_t  count;
  uint8_t  checksum;
  int16_t  temp;
  uint16_t hum;

  HAL_NVIC_DisableIRQ(EXTI15_10_IRQn);
  count = s_edge_count;
  for (i = 0; i < 48u && i < count; i++)
  {
    widths[i] = s_width[i];
  }
  HAL_NVIC_ClearPendingIRQ(EXTI15_10_IRQn);
  HAL_NVIC_EnableIRQ(EXTI15_10_IRQn);

  if (count < 42u)
  {
    return;
  }

  /* widths[0] is the release-to-first-fall interval (it ends the sensor's
   * 80 us response-low).  widths[1] is the 80 us response-high pulse and
   * widths[2..41] are the 40 data bits (high time ~26 us = 0, ~70 us = 1).
   * Validating widths[1] instead of widths[0] keeps the sync check correct
   * no matter whether the release edge itself was captured. */
  if (widths[1] < (60u * DHT_CYCLES_PER_US) ||
      widths[1] > (120u * DHT_CYCLES_PER_US))
  {
    strcpy(s_status, "READ ERROR");
    AppUi_SetStatus(s_status);
    return;
  }

  for (i = 0; i < 40u; i++)
  {
    uint8_t bit = (widths[i + 2u] > (DHT_BIT_1_MIN_US * DHT_CYCLES_PER_US)) ? 1u : 0u;
    data[i / 8u] = (uint8_t)((data[i / 8u] << 1) | bit);
  }

  checksum = (uint8_t)(data[0] + data[1] + data[2] + data[3]);

  if (checksum != data[4] || data[0] > 100u)
  {
    strcpy(s_status, "READ ERROR");
    AppUi_SetStatus(s_status);
    return;
  }

  hum  = (uint16_t)(data[0] * 10u + data[1]);
  temp = (int16_t)(data[2] * 10u + (data[3] & 0x7Fu));
  if ((data[3] & 0x80u) != 0u)
  {
    temp = (int16_t)(-temp);
  }

  s_hum_x10  = hum;
  s_temp_x10 = temp;
  s_valid = 1;
  strcpy(s_status, "OK");
  AppUi_SetStatus(s_status);
  AppUi_MarkEnv();
}

void DHT11_Task(void)
{
  uint32_t now = HAL_GetTick();

  switch (s_state)
  {
    case DHT_IDLE:
      if ((uint32_t)(now - s_last_start_tick) >= DHT11_SAMPLE_MS)
      {
        dht_bus_low();
        s_state = DHT_START_LOW;
        s_state_tick = now;
      }
      break;

    case DHT_START_LOW:
      if ((uint32_t)(now - s_state_tick) >= DHT11_START_MS)
      {
        s_edge_count = 0;
        s_edge_pending = 0;
        dht_bus_release();
        s_state = DHT_WAIT_EDGES;
        s_state_tick = now;
      }
      break;

    case DHT_WAIT_EDGES:
      if (s_edge_count >= 42u)
      {
        dht_decode();
        s_state = DHT_IDLE;
        s_last_start_tick = now;
      }
      else if ((uint32_t)(now - s_state_tick) > 30u)
      {
        strcpy(s_status, "READ ERROR");
        AppUi_SetStatus(s_status);
        dht_bus_release();
        s_state = DHT_IDLE;
        s_last_start_tick = now;
      }
      break;

    default:
      s_state = DHT_IDLE;
      break;
  }
}

uint8_t DHT11_HasValid(void)
{
  return s_valid;
}

int16_t DHT11_GetTempX10(void)
{
  return s_temp_x10;
}

uint16_t DHT11_GetHumX10(void)
{
  return s_hum_x10;
}

const char *DHT11_GetStatus(void)
{
  return s_status;
}
