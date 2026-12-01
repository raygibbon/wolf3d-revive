/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef WL_WORKSHOP_PRESENT_H
#define WL_WORKSHOP_PRESENT_H
#include "WL_UI_CANVAS.h"
#include "WL_WORKSHOP.h"

/* Wall pages are exactly 64x64 indexed pixels (4096 bytes). Enhanced Workshop
   previews keep that size in design space; resolution only changes how the
   640x400 layer is fitted into the corrected 4:3 world content. */
enum {
    WL_WORKSHOP_PREVIEW_SIZE = 64,
    WL_WORKSHOP_PICKER_COLS = 3,
    WL_WORKSHOP_PICKER_ROWS = 3
};

typedef struct {
    wl_ui_rect header,hotbar,picker;
    wl_ui_rect slot[WL_WORKSHOP_SLOTS];
    wl_ui_rect cell[WL_WORKSHOP_SLOTS];
} wl_workshop_design_layout;

/* Authoritative design geometry. Drawing, hit-testing and tests consume this
   one layout; scene dimensions are validated through the 4:3 content fit. */
bool WL_WorkshopDesignLayout(unsigned scene_width,unsigned scene_height,
                             wl_workshop_design_layout *layout);
bool WL_WorkshopDesignSlotAt(int x,int y,unsigned *slot);
bool WL_WorkshopDesignPickerCellAt(int x,int y,unsigned *cell);
/* Apply a tap in 640x400 design coordinates to the same hotbar/picker state
   used by keyboard input. Returns true when the tap was consumed. */
bool WL_WorkshopDesignTap(int x,int y);

/* Transparent native composition over the unchanged high-resolution world. */
bool WL_WorkshopCompose(unsigned scene_width,unsigned scene_height);
#endif
