/* SPDX-License-Identifier: GPL-2.0-only */
/* Independent touch presentation layer. It never writes the game framebuffer. */
#ifndef W3R_TOUCH_OVERLAY_H
#define W3R_TOUCH_OVERLAY_H
#include <stdbool.h>
#include <stdint.h>
#include "ui_events.h"
#include "engine/WL_CONTROLS.h"

/* Presentation-layer id, wide enough for SDL_FingerID without exposing SDL
   headers to engine-only compilation units. */
typedef uint64_t w3r_finger_id;

void TouchOverlay_SetLayout(int window_w,int window_h,int safe_x,int safe_y,int safe_w,int safe_h);
void TouchOverlay_SetControllerCount(unsigned count);
void TouchOverlay_SetMenuMode(bool menu);
bool TouchOverlay_FingerHeld(w3r_finger_id finger);
void TouchOverlay_FingerDown(w3r_finger_id finger,float nx,float ny);
void TouchOverlay_FingerMove(w3r_finger_id finger,float nx,float ny);
void TouchOverlay_FingerUp(w3r_finger_id finger,bool cancelled);
void TouchOverlay_ClearAll(void);
bool TouchOverlay_Visible(void);
/* Applies movement/fire/use/run to the shared virtual input state. */
void TouchOverlay_Pump(void);
/* One-shot UI edges: menu/back/confirm/dpad/weapon index via W3R_UI_*. */
unsigned TouchOverlay_ConsumeUI(unsigned *weapon);
/* A tap outside overlay controls in a menu, in output-normalised coordinates. */
bool TouchOverlay_ConsumeTap(float *nx,float *ny);
/* Draw with SDL primitives after the original frame, before presentation. */
void TouchOverlay_Draw(void *renderer);
#endif
