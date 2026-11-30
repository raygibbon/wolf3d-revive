/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef WL_UI_PRESENT_H
#define WL_UI_PRESENT_H
#include <stdbool.h>
#include "WL_UI_CANVAS.h"
#include "WL_MAIN.h"

/* Compose the current interface state into the native 640x400 canvas. The
   caller enables the canvas first; Classic never enters this path. */
bool WL_UiPresentEnhanced(void);

/* Authoritative native main-menu geometry. Drawing and design-space hit-testing
   consume the same struct; Classic keeps its independent original geometry. */
const wl_main_menu_geometry *WL_MainMenuDesignGeometry(void);
const wl_ui_rect *WL_UiMenuHeaderRect(void);
const wl_ui_rect *WL_UiMenuFooterRect(void);
bool WL_MainMenuDesignRowRect(int row, wl_ui_rect *rect);
bool WL_MainMenuDesignHitTest(int x, int y, int *row);
bool WL_MenuSelectRowDesign(int x, int y);
#endif
