#ifndef __FSMC_H
#define __FSMC_H

#ifdef __cplusplus
extern "C" {
#endif

#include "main.h"

extern SRAM_HandleTypeDef hsram3;   /* 数码管锁存, NE3 = PG10 */
extern SRAM_HandleTypeDef hsram4;   /* LCD,        NE4 = PG12 */

void MX_FSMC_Init(void);

#ifdef __cplusplus
}
#endif

#endif /* __FSMC_H */
