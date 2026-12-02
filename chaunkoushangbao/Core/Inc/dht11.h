#ifndef __DHT11_H
#define __DHT11_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>

/* Sampling interval required by the DHT11 datasheet / lab sheet: 2 s. */
#define DHT11_SAMPLE_MS   2000u
#define DHT11_START_MS    18u      /* host pulls the bus low for >= 18 ms */

void     DHT11_Init(void);
void     DHT11_Task(void);

uint8_t  DHT11_HasValid(void);
int16_t  DHT11_GetTempX10(void);   /* 25.3 C  -> 253 ; -5.2 C -> -52 */
uint16_t DHT11_GetHumX10(void);    /* 60 %RH  -> 600 */
const char *DHT11_GetStatus(void); /* "OK" / "READ ERROR" / "WAIT" */

#ifdef __cplusplus
}
#endif

#endif /* __DHT11_H */
