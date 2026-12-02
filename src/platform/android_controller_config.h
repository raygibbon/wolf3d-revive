/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef W3R_ANDROID_CONTROLLER_CONFIG_H
#define W3R_ANDROID_CONTROLLER_CONFIG_H
#include <stdbool.h>
void AndroidControllerConfig_Init(void);
void AndroidControllerConfig_Shutdown(void);
void AndroidControllerConfig_Open(void);
void AndroidControllerConfig_Poll(void);
bool AndroidControllerConfig_Active(void);
bool AndroidControllerConfig_ConsumeSave(void);
#endif
