/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef WL_HUD_PRESENT_H
#define WL_HUD_PRESENT_H
#include "WL_UI_CANVAS.h"
#include "WL_PRESENT.h"

/* Native 640x400 Enhanced HUD geometry. The panel is a compact blue status
   bar over the unchanged world. Classic keeps the original 320x40 artwork. */
enum {
    WL_HUD_CELL_FLOOR = 0,
    WL_HUD_CELL_SCORE,
    WL_HUD_CELL_LIVES,
    WL_HUD_CELL_PORTRAIT,
    WL_HUD_CELL_HEALTH,
    WL_HUD_CELL_AMMO,
    WL_HUD_CELL_KEYS,
    WL_HUD_CELL_WEAPON,
    WL_HUD_CELL_COUNT
};
const wl_ui_rect *WL_HudDesignRect(void);
bool WL_HudCellRect(unsigned cell, wl_ui_rect *rect);

/* Weapon scale is derived from the gameplay viewport, not from the HUD and not
   from the design canvas. Width preserves the original 1.2 texel aspect; the
   returned centre makes the sprite box end exactly at viewport bottom. */
unsigned WL_HudWeaponWidth(unsigned view_width, unsigned view_height);
double WL_HudWeaponCenterY(unsigned view_height, unsigned weapon_width);

/* Draws only into an enabled transparent UI canvas. Returns false for a missing
   or invalid snapshot; no simulation state is read or written. */
bool WL_HudCompose(const wl_present_snapshot *snapshot);
#endif
