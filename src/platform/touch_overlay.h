/* SPDX-License-Identifier: GPL-2.0-only */
/* Independent touch presentation layer. It never writes the game framebuffer. */
#ifndef W3R_TOUCH_OVERLAY_H
#define W3R_TOUCH_OVERLAY_H
#include <stdbool.h>
#include "ui_events.h"

typedef enum { TOUCH_VISIBILITY_AUTOMATIC=0, TOUCH_VISIBILITY_ALWAYS=1, TOUCH_VISIBILITY_HIDDEN=2 } touch_visibility;
typedef struct {
    unsigned visibility,opacity,size,deadzone,sensitivity;
    bool invert;
} touch_config;
void TouchConfig_Get(touch_config *config);
bool TouchConfig_Set(const touch_config *config);

void TouchOverlay_SetLayout(int window_w,int window_h,int safe_x,int safe_y,int safe_w,int safe_h);
void TouchOverlay_SetControllerCount(unsigned count);
void TouchOverlay_SetMenuMode(bool menu);
bool TouchOverlay_FingerHeld(unsigned finger);
void TouchOverlay_FingerDown(unsigned finger,float nx,float ny);
void TouchOverlay_FingerMove(unsigned finger,float nx,float ny);
void TouchOverlay_FingerUp(unsigned finger,bool cancelled);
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
