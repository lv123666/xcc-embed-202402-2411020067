#ifndef __APP_UI_H
#define __APP_UI_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>

void AppUi_Init(void);
void AppUi_Task(void);

void AppUi_MarkTime(void);
void AppUi_MarkDate(void);
void AppUi_MarkEnv(void);
void AppUi_SetStatus(const char *text);
void AppUi_SetAdjust(const char *text);

#ifdef __cplusplus
}
#endif

#endif /* __APP_UI_H */
