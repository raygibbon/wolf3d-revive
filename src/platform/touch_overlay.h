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

/* Explicit touch input context. The overlay owns a control only in gameplay;
   menus own navigation controls; informational screens (standalone startup
   artwork) own plain tap/keyboard input and must not render or consume virtual
   controls; the workshop editor owns its live editing controls. */
enum {
    TOUCH_CONTEXT_GAMEPLAY=0,
    TOUCH_CONTEXT_MENU,
    TOUCH_CONTEXT_INFORMATIONAL,
    TOUCH_CONTEXT_WORKSHOP
};

void TouchOverlay_SetContext(int context);
/* Release renderer-owned icon textures before renderer shutdown or reset. */
void TouchOverlay_ReleaseResources(void);
#ifdef WOLF3D_TOUCH_COMPOSITION_TEST
bool TouchOverlay_TestIconsReady(void);
#endif
int TouchOverlay_Context(void);

/* Stable control ids shared by drawing, hit-testing and geometry contracts.
   Swipe-to-turn is an intentional gesture surface, never a visible control. */
enum {
    W3R_TOUCH_MOVE=1,W3R_TOUCH_FIRE,W3R_TOUCH_USE,
    W3R_TOUCH_WEAPON,W3R_TOUCH_MENU,W3R_TOUCH_CAMERA,
    /* The second dual-stick control is a strafe stick; CAMERA is the stable
       legacy id retained for existing callers and configuration. */
    W3R_TOUCH_STRAFE=W3R_TOUCH_CAMERA
};

void TouchOverlay_SetLayout(int window_w,int window_h,int safe_x,int safe_y,int safe_w,int safe_h);
void TouchOverlay_SetControllerCount(unsigned count);
void TouchOverlay_SetMenuMode(bool menu);
/* Workshop keeps gameplay controls but also forwards taps outside them, so
   hotbar/picker panels remain directly usable without entering menu mode. */
void TouchOverlay_SetTapPassthrough(bool enabled);
bool TouchOverlay_FingerHeld(w3r_finger_id finger);
void TouchOverlay_FingerDown(w3r_finger_id finger,float nx,float ny);
void TouchOverlay_FingerMove(w3r_finger_id finger,float nx,float ny);
void TouchOverlay_FingerUp(w3r_finger_id finger,bool cancelled);
void TouchOverlay_ClearAll(void);
bool TouchOverlay_Visible(void);
/* Canonical safe-area geometry. Drawing, hit-testing, dragging, resizing and
   headless contracts all use these values. The helper is pure: it never reads
   or writes configuration as a side effect. */
bool TouchOverlay_ControlBounds(int role,float *x,float *y,float *radius);
/* Validates a complete explicit layout snapshot against current safe-area
   geometry. Hidden or unavailable controls never own a touch region. */
bool TouchOverlay_LayoutValid(const touch_config *config);
/* Menu layouts reuse the first three control positions for D-pad/confirm/back;
   they are validated independently of the gameplay layout. */
bool TouchOverlay_LayoutValidMenu(const touch_config *config);
/* Applies movement/fire/use to the shared virtual input state. Dual analogue
   uses the left stick for movement and turning and the right stick for strafe
   (exchanged when swap_sticks is set). Classic style uses one stick for
   movement and a held analogue turn rate; Modern style keeps free-surface
   swipes as the only relative-turn source. Menus consume the same joystick as
   navigation and emit no gameplay actions. */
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
