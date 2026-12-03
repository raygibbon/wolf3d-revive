/* SPDX-License-Identifier: GPL-2.0-only */
/* SDL3 gamepad adapter. One deterministic active controller feeds gameplay. */
#ifndef W3R_CONTROLLER_INPUT_H
#define W3R_CONTROLLER_INPUT_H
#include <stdbool.h>
#include "ui_events.h"

#define CONTROLLER_TURN_DEADZONE 0.18f
/* Headless mapping helpers used by automated tests. */
void Controller_MapStick(float x,float y,float *move_x,float *move_y);
int Controller_MapTurn(float x,unsigned sensitivity,bool invert,float deadzone);
void Controller_Init(void);
void Controller_Shutdown(void);
void Controller_HandleEvent(const void *event);
void Controller_Pump(void);
unsigned Controller_Count(void);
/* Clear pending edges and resync held-button history without emitting edges. */
void Controller_ClearTransientState(void);
/* Gameplay actions remain disarmed across context changes until controls are released. */
void Controller_SetGameplay(bool enabled);
/* Weapon index is returned separately: 0 means no direct weapon edge. */
unsigned Controller_ConsumeUI(unsigned *weapon);
/* Android remapping uses SDL's semantic gamepad mapping instead of assuming
   Android keycodes. Capture records the first semantic button or trigger
   pressed on the active pad; zero means no input yet. */
void Controller_CaptureStart(void);
void Controller_CaptureStop(void);
int Controller_CaptureSource(void);
/* Pure mapping from an SDL semantic button to the shared 1-based source id. */
int Controller_GamepadButtonSource(unsigned button);
#endif
