/* SPDX-License-Identifier: GPL-2.0-only */
/* Narrow bridge from Android virtual devices to the existing key/action state.
   No gameplay system learns whether an action came from touch, pad or key. */
#ifndef W3R_VIRTUAL_INPUT_H
#define W3R_VIRTUAL_INPUT_H
/* Called once per frame after SDL events have been collected. */
void VirtualInput_Pump(void);
/* Direct tap on original menu geometry (internal 320x200 coordinates). */
void VirtualInput_HandleTap(int x,int y);
/* Clear held virtual state and pending UI edges without dropping devices. */
void VirtualInput_Clear(void);
/* Release all SDL gamepads (application shutdown). */
void VirtualInput_Shutdown(void);
#endif
