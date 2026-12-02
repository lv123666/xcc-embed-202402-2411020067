#ifndef __APP_KEY_H
#define __APP_KEY_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>

/* PE0 = SEL (hour -> minute -> second -> off)
 * PE1 = +1 on the selected field
 * PE2 = -1 on the selected field
 * Keys are assumed to pull the pin to GND when pressed (internal pull-up),
 * which is the usual wiring on this course board. */
void AppKey_Init(void);
void AppKey_Task(void);

#ifdef __cplusplus
}
#endif

#endif /* __APP_KEY_H */
