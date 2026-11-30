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

/* Stable control ids shared by drawing, hit-testing and geometry contracts. */
enum {
    W3R_TOUCH_MOVE=1,W3R_TOUCH_TURN,W3R_TOUCH_FIRE,W3R_TOUCH_USE,
    W3R_TOUCH_WEAPON_PREV,W3R_TOUCH_WEAPON_NEXT,W3R_TOUCH_MENU
};

void TouchOverlay_SetLayout(int window_w,int window_h,int safe_x,int safe_y,int safe_w,int safe_h);
void TouchOverlay_SetControllerCount(unsigned count);
void TouchOverlay_SetMenuMode(bool menu);
bool TouchOverlay_FingerHeld(w3r_finger_id finger);
void TouchOverlay_FingerDown(w3r_finger_id finger,float nx,float ny);
void TouchOverlay_FingerMove(w3r_finger_id finger,float nx,float ny);
void TouchOverlay_FingerUp(w3r_finger_id finger,bool cancelled);
void TouchOverlay_ClearAll(void);
bool TouchOverlay_Visible(void);
/* Canonical safe-area geometry. Drawing and touch ownership both use these
   values; headless contracts check containment with the same calculation. */
bool TouchOverlay_ControlBounds(int role,float *x,float *y,float *radius);
void TouchOverlay_TurnBounds(float *x,float *y,float *w,float *h);
/* Applies movement/fire/use to the shared virtual input state. Menus consume
   the joystick as navigation instead and emit no gameplay actions. */
void TouchOverlay_Pump(void);
/* One-shot UI edges: menu/back/confirm/dpad/weapon cycle via W3R_UI_*. */
unsigned TouchOverlay_ConsumeUI(unsigned *weapon);
/* A tap outside overlay controls in a menu, in output-normalised coordinates. */
bool TouchOverlay_ConsumeTap(float *nx,float *ny);
/* Edit mode is a paused presentation state: touches move controls only. */
void TouchOverlay_ConnectEditor(void);
void TouchOverlay_SetEditMode(bool editing);
bool TouchOverlay_EditMode(void);
int TouchOverlay_EditSelection(void);
void TouchOverlay_SetEditSelection(int index);
void TouchOverlay_AdjustEditSize(int direction);
void TouchOverlay_NudgeEdit(int dx,int dy);
void TouchOverlay_MirrorEditLayout(void);
void TouchOverlay_ResetEditLayout(void);
void TouchOverlay_ApplyEdit(void);
void TouchOverlay_CancelEdit(void);
/* Draw with SDL primitives in a separate full-output composition pass. */
void TouchOverlay_Draw(void *renderer);
#endif
