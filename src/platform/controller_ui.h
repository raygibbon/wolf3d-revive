/* SPDX-License-Identifier: GPL-2.0-only */
/* Native-resolution controller setup panel. This is deliberately separate
   from the classic 320x200/640x400 canvases: it draws with SDL primitives in
   output pixels after the game frame, exactly like the touch overlay. */
#ifndef W3R_CONTROLLER_UI_H
#define W3R_CONTROLLER_UI_H
#include <stdbool.h>

void ControllerUI_Init(void);
void ControllerUI_Shutdown(void);
void ControllerUI_Open(void);
void ControllerUI_Close(void);
bool ControllerUI_Active(void);
/* True once when the panel closed after changing settings, so the host can
   persist the configuration without coupling this module to a save path. */
bool ControllerUI_ConsumeSaveRequest(void);

/* Navigation pulses use the shared W3R_UI_* bits. */
void ControllerUI_UI(unsigned ui);
/* Output-pixel coordinates (not window points). */
bool ControllerUI_PointerDown(float x,float y);
void ControllerUI_PointerMove(float x,float y);
void ControllerUI_PointerUp(float x,float y);
/* Native keyboard event; returns true when the panel consumed it. */
bool ControllerUI_Key(int keycode,bool down);
void ControllerUI_Text(const char *text);
/* Draw at native output resolution. Returns true when the panel is visible. */
bool ControllerUI_Draw(void *renderer,int output_w,int output_h);

/* Headless contracts. These never touch SDL or persistent storage. */
enum { CONTROLLER_UI_ROOT,CONTROLLER_UI_TOUCH,CONTROLLER_UI_PAD,
       CONTROLLER_UI_PROFILES,CONTROLLER_UI_LAYOUT };
void ControllerUI_TestReset(void);
void ControllerUI_TestSetPage(int page);
int ControllerUI_Page(void);
int ControllerUI_RowCount(void);
int ControllerUI_SelectedRow(void);
bool ControllerUI_TestSelect(int row);
bool ControllerUI_TestAdjust(int direction);
bool ControllerUI_RowRect(int row,float output_w,float output_h,
                          float *x,float *y,float *width,float *height);
/* Layout editor helpers, exposed so touch/pointer and keyboard agree. */
int ControllerUI_LayoutSelection(void);
void ControllerUI_LayoutSelect(int index);
bool ControllerUI_LayoutNudge(int dx,int dy);
bool ControllerUI_LayoutResize(int direction);
bool ControllerUI_LayoutOpacity(int direction);
bool ControllerUI_LayoutToggleEnabled(void);
void ControllerUI_LayoutReset(void);
void ControllerUI_LayoutCommit(void);
void ControllerUI_LayoutCancel(void);
#endif
