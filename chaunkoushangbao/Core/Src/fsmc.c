#include "fsmc.h"

SRAM_HandleTypeDef hsram3;   /* 7-segment latches, NE3 = PG10 */
SRAM_HandleTypeDef hsram4;   /* LCD, NE4 = PG12             */

static void FSMC_CommonInit(SRAM_HandleTypeDef *hsram, uint32_t bank)
{
  hsram->Instance = FSMC_NORSRAM_DEVICE;
  hsram->Extended = FSMC_NORSRAM_EXTENDED_DEVICE;
  hsram->Init.NSBank = bank;
  hsram->Init.DataAddressMux = FSMC_DATA_ADDRESS_MUX_DISABLE;
  hsram->Init.MemoryType = FSMC_MEMORY_TYPE_SRAM;
  hsram->Init.MemoryDataWidth = FSMC_NORSRAM_MEM_BUS_WIDTH_16;
  hsram->Init.BurstAccessMode = FSMC_BURST_ACCESS_MODE_DISABLE;
  hsram->Init.WaitSignalPolarity = FSMC_WAIT_SIGNAL_POLARITY_LOW;
  hsram->Init.WrapMode = FSMC_WRAP_MODE_DISABLE;
  hsram->Init.WaitSignalActive = FSMC_WAIT_TIMING_BEFORE_WS;
  hsram->Init.WriteOperation = FSMC_WRITE_OPERATION_ENABLE;
  hsram->Init.WaitSignal = FSMC_WAIT_SIGNAL_DISABLE;
  hsram->Init.ExtendedMode = FSMC_EXTENDED_MODE_ENABLE;
  hsram->Init.AsynchronousWait = FSMC_ASYNCHRONOUS_WAIT_DISABLE;
  hsram->Init.WriteBurst = FSMC_WRITE_BURST_DISABLE;
  hsram->Init.PageSize = FSMC_PAGE_SIZE_NONE;
}

void MX_FSMC_Init(void)
{
  FSMC_NORSRAM_TimingTypeDef timing = {0};
  FSMC_NORSRAM_TimingTypeDef extTiming = {0};

  /* Bank3 : segment / digit latches. Slower, address setup 0. */
  FSMC_CommonInit(&hsram3, FSMC_NORSRAM_BANK3);
  timing.AddressSetupTime = 0;
  timing.AddressHoldTime = 15;
  timing.DataSetupTime = 15;
  timing.BusTurnAroundDuration = 0;
  timing.CLKDivision = 16;
  timing.DataLatency = 17;
  timing.AccessMode = FSMC_ACCESS_MODE_A;
  extTiming.AddressSetupTime = 0;
  extTiming.AddressHoldTime = 15;
  extTiming.DataSetupTime = 15;
  extTiming.BusTurnAroundDuration = 0;
  extTiming.CLKDivision = 16;
  extTiming.DataLatency = 17;
  extTiming.AccessMode = FSMC_ACCESS_MODE_A;
  if (HAL_SRAM_Init(&hsram3, &timing, &extTiming) != HAL_OK)
  {
    Error_Handler();
  }

  /* Bank4 : LCD. 15/15/60 plus extended 9/15/8, same as the
     LCD_Comm / DSGLCD reference projects. */
  FSMC_CommonInit(&hsram4, FSMC_NORSRAM_BANK4);
  timing.AddressSetupTime = 15;
  timing.AddressHoldTime = 15;
  timing.DataSetupTime = 60;
  timing.BusTurnAroundDuration = 0;
  timing.CLKDivision = 16;
  timing.DataLatency = 17;
  timing.AccessMode = FSMC_ACCESS_MODE_A;
  extTiming.AddressSetupTime = 9;
  extTiming.AddressHoldTime = 15;
  extTiming.DataSetupTime = 8;
  extTiming.BusTurnAroundDuration = 0;
  extTiming.CLKDivision = 16;
  extTiming.DataLatency = 17;
  extTiming.AccessMode = FSMC_ACCESS_MODE_A;
  if (HAL_SRAM_Init(&hsram4, &timing, &extTiming) != HAL_OK)
  {
    Error_Handler();
  }
}
