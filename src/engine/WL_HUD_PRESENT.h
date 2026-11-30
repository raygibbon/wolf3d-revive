/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef WL_HUD_PRESENT_H
#define WL_HUD_PRESENT_H
#include "WL_UI_CANVAS.h"
#include "WL_PRESENT.h"

/* Native 640x400 HUD geometry. The panel is a compact design-space layer over
   the unchanged world renderer; it is not a scaled copy of the DOS status bar. */
enum {
    WL_HUD_CELL_HEALTH = 0,
    WL_HUD_CELL_COMBAT,
    WL_HUD_CELL_STATUS,
    WL_HUD_CELL_COUNT
};
const wl_ui_rect *WL_HudDesignRect(void);
bool WL_HudCellRect(unsigned cell, wl_ui_rect *rect);

/* Weapon presentation is derived from the 4:3 design content width and its own
   vertical anchor, never from the raycaster viewport height. */
unsigned WL_HudWeaponWidth(unsigned scene_width, unsigned scene_height);
double WL_HudWeaponCenterY(unsigned scene_width, unsigned scene_height);

/* Draws only into an enabled transparent UI canvas. Returns false for a missing
   or invalid snapshot; no simulation state is read or written. */
bool WL_HudCompose(const wl_present_snapshot *snapshot);
#endif
