#ifndef __BSP_SEG_H
#define __BSP_SEG_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>

void SEG_Init(void);
void SEG_ScanISR(void);
void SEG_UpdateClock(void);

#ifdef __cplusplus
}
#endif

#endif /* __BSP_SEG_H */
