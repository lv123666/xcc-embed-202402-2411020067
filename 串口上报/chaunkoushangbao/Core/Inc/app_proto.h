#ifndef __APP_PROTO_H
#define __APP_PROTO_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>

/* USART1 protocol layer: RX queue, text ACK, time set, periodic ENV/TIME
 * reporting.  All output goes through HAL_UART_Transmit() from the main
 * loop (AppProto_Task), never from an interrupt. */
void     AppProto_Init(void);
void     AppProto_RxISR(uint8_t byte);   /* called from the USART1 IRQ   */
void     AppProto_Task(void);            /* drain RX, reply, report      */

uint32_t AppProto_GetAck(void);          /* commands handled so far      */
uint32_t AppProto_GetDropCount(void);    /* bytes lost because RXQ full  */
uint32_t AppProto_GetErrorCount(void);   /* ERR lines sent, incl. events */

#ifdef __cplusplus
}
#endif

#endif /* __APP_PROTO_H */
