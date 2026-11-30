/* SPDX-License-Identifier: GPL-2.0-only */
/* Narrow bridge from Android virtual devices to the existing key/action state.
   No gameplay system learns whether an action came from touch, pad or key. */
#ifndef W3R_VIRTUAL_INPUT_H
#define W3R_VIRTUAL_INPUT_H
#include "engine/WL_MAIN.h"
/* Called once per frame after SDL events have been collected. */
void VirtualInput_Pump(void);
/* UI translation is separated from device polling so the same deterministic
   rules can be exercised headlessly for every original UI state. */
void VirtualInput_DispatchUI(ui_state state,unsigned ui,unsigned weapon);
/* Direct tap on original menu geometry (internal 320x200 coordinates). */
void VirtualInput_HandleTap(int x,int y);
void VirtualInput_DispatchTap(ui_state state,int x,int y);
/* Direct tap on native 640x400 design geometry. It uses the same action pulses
   and the same authoritative menu geometry as drawing; no Android layout is
   duplicated. */
void VirtualInput_HandleDesignTap(int x,int y);
void VirtualInput_DispatchTapDesign(ui_state state,int x,int y);
/* Clear held virtual state and pending UI edges without dropping devices. */
void VirtualInput_Clear(void);
/* Release all SDL gamepads (application shutdown). */
void VirtualInput_Shutdown(void);
#endif
