/* SPDX-License-Identifier: GPL-2.0-only */
/* SDL3 gamepad adapter. One deterministic active controller feeds gameplay. */
#ifndef W3R_CONTROLLER_INPUT_H
#define W3R_CONTROLLER_INPUT_H
#include <stdbool.h>
#include "ui_events.h"
/* Headless mapping helpers used by automated tests. */
void Controller_MapStick(float x,float y,float *move_x,float *move_y);
int Controller_MapTurn(float x,unsigned sensitivity,bool invert);
void Controller_Init(void);
void Controller_Shutdown(void);
void Controller_HandleEvent(const void *event);
void Controller_Pump(void);
unsigned Controller_Count(void);
/* Weapon index is returned separately: 0 means no weapon edge. */
unsigned Controller_ConsumeUI(unsigned *weapon);
#endif
