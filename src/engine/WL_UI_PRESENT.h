/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef WL_UI_PRESENT_H
#define WL_UI_PRESENT_H
#include <stdbool.h>
#include "WL_UI_CANVAS.h"
#include "WL_MAIN.h"
#include "WL_PRESENT.h"

/* Compose the current interface state into the native 640x400 canvas. The
   caller enables the canvas first; Classic never enters this path.

   Presentation categories, in draw order:
   1. Interactive main menu (native design geometry).
   2. Gameplay world / HUD (delegated to the HUD composer).
   3. Standalone original artwork (title, rating, sign-on, credits, high
      scores): full design canvas, original aspect ratio, no frame or heading.
   4. Dialogs, interactive submenus and transitional screens (framed native
      panel with shared design hit-testing). */
bool WL_UiPresentEnhanced(void);
bool WL_UiStartupArtwork(ui_state state);

/* Authoritative native geometry. Main-menu drawing and design-space hit-testing
   both consume these functions; other pages use one centred legacy-scale panel
   so their existing actions and navigation are unchanged. */
const wl_main_menu_geometry *WL_MainMenuDesignGeometry(void);
const wl_ui_rect *WL_UiMenuHeaderRect(void);
const wl_ui_rect *WL_UiMenuFooterRect(void);
bool WL_UiPageHeaderRect(ui_state state, wl_ui_rect *rect);
bool WL_MainMenuDesignRowRect(int row, wl_ui_rect *rect);
bool WL_MainMenuDesignHitTest(int x, int y, int *row);
bool WL_MenuDesignContentRect(int state, wl_ui_rect *rect);
bool WL_MenuDesignContains(int state, int x, int y);
bool WL_MenuDesignToLegacy(int state, int design_x, int design_y,
                           int *legacy_x, int *legacy_y);
bool WL_MenuSelectRowDesign(int x, int y);

/* Enhanced gameplay composes a transparent native HUD over the unchanged
   world. Workshop uses the same canvas with dedicated editing panels. */
bool WL_UiPresentGameplay(const wl_present_snapshot *snapshot);
bool WL_UiPresentWorkshop(unsigned scene_width,unsigned scene_height);
/* Route a design-space tap to the Workshop hotbar/picker when active. */
bool WL_UiWorkshopTap(int design_x,int design_y);
#endif
