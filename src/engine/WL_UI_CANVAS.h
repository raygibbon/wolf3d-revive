/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef WL_UI_CANVAS_H
#define WL_UI_CANVAS_H
#include "w3r_types.h"
#include <stdbool.h>
#include <stddef.h>

/* Enhanced interface design space. It is exactly twice the original DOS
   design space, but it is NOT the 4:3 presentation size: 640x400 pixels with
   DOS pixel aspect become a 640x480 corrected 4:3 image. */
enum {
    W3R_UI_LEGACY_W = W3R_SCREEN_WIDTH,
    W3R_UI_LEGACY_H = W3R_SCREEN_HEIGHT,
    W3R_UI_CORRECTED_H = 240,
    W3R_UI_DESIGN_W = 640,
    W3R_UI_DESIGN_H = 400,
    W3R_UI_PRESENT_4X3_W = 640,
    W3R_UI_PRESENT_4X3_H = 480,
    W3R_UI_CANVAS_PIXELS = W3R_UI_DESIGN_W * W3R_UI_DESIGN_H
};

typedef struct { int x, y, width, height; } wl_ui_rect;
/* Shared menu geometry shape. Classic and Enhanced each own one instance; both
   drawing and hit-testing consume the same struct in their coordinate space. */
typedef struct {
    wl_ui_rect window;
    int text_x, cursor_x;
    int first_row_y, row_pitch, rows;
} wl_main_menu_geometry;

/* Canvas lifecycle. Enabling is idempotent. EnsureBase lazily copies the
   current classic framebuffer with nearest-neighbour doubling before the first
   enhanced primitive draws; full-screen art calls InvalidateBase. */
void W3R_UiCanvasReset(void);
void W3R_UiCanvasSetEnabled(bool enabled);
bool W3R_UiCanvasEnabled(void);
bool W3R_UiCanvasEnsureBase(const w3r_byte classic[W3R_UI_LEGACY_W * W3R_UI_LEGACY_H]);
void W3R_UiCanvasInvalidateBase(void);
uint64_t W3R_UiCanvasSerial(void);
const w3r_byte *W3R_UiCanvasPixels(void);

/* Legacy drawing helpers are explicitly named compatibility operations. They
   mirror original 320x200 primitives into the canvas with nearest-neighbour
   2x blocks and must not be used by native Enhanced presentation. */
void W3R_UiCanvasFillLegacy(int x, int y, int width, int height, w3r_byte color);
bool W3R_UiCanvasBlitPlanar(const w3r_byte *source, size_t length,
                            int width, int height, int x, int y);

/* Native 640x400 design-space drawing. Coordinates are used directly, include
   odd values, and support one-pixel primitives. Scale is an explicit caller
   decision: original artwork is never enlarged merely because the canvas is
   larger. Pixels written by these operations are opaque; ClearTransparent is
   for interface layers composed over the world or touch overlay. */
void W3R_UiCanvasClear(w3r_byte color);
void W3R_UiCanvasClearTransparent(void);
void W3R_UiCanvasFillDesign(int x, int y, int width, int height, w3r_byte color);
bool W3R_UiCanvasHLineDesign(int x1, int x2, int y, w3r_byte color);
bool W3R_UiCanvasVLineDesign(int y1, int y2, int x, w3r_byte color);
bool W3R_UiCanvasRectDesign(int x, int y, int width, int height,
                            w3r_byte color1, w3r_byte color2);
bool W3R_UiCanvasBlitIndexed(const w3r_byte *source, int source_width,
                             int source_height, int x, int y, int scale);
bool W3R_UiCanvasBlitPlanarDesign(const w3r_byte *source, size_t length,
                                   int width, int height, int x, int y, int scale);
/* Explicit per-asset transparency: only pixels equal to `transparent` are
   skipped. Callers must know the asset format; no palette-wide rule is applied. */
bool W3R_UiCanvasBlitPlanarDesignTransparent(const w3r_byte *source, size_t length,
                                             int width, int height, int x, int y,
                                             int scale, w3r_byte transparent);
bool W3R_UiCanvasConvertRGBA(const w3r_byte palette[768], w3r_byte *dest, size_t length);

/* Authoritative transforms between the coordinate spaces. Logical functions
   consume SDL logical coordinates (320x240 Classic, 640x480 Enhanced), so the
   platform layer only needs the physical window -> logical conversion. */
bool W3R_UiLegacyToDesign(int legacy_x, int legacy_y, int *design_x, int *design_y);
bool W3R_UiDesignToLegacy(int design_x, int design_y, int *legacy_x, int *legacy_y);
bool W3R_UiLogicalToDesign(int logical_x, int logical_y, int logical_w, int logical_h,
                           int *design_x, int *design_y);
bool W3R_UiDesignToLogical(int design_x, int design_y, int logical_w, int logical_h,
                           int *logical_x, int *logical_y);
bool W3R_UiLegacyToCorrected(int legacy_x, int legacy_y, int *corrected_x, int *corrected_y);
bool W3R_UiCorrectedToLegacy(int corrected_x, int corrected_y, int *legacy_x, int *legacy_y);
bool W3R_UiDesignToPresentation(int design_x, int design_y, int *present_x, int *present_y);
bool W3R_UiLogicalToLegacy(int logical_x, int logical_y, int logical_w, int logical_h,
                           bool enhanced, int *legacy_x, int *legacy_y);
bool W3R_UiLegacyToLogical(int legacy_x, int legacy_y, int logical_w, int logical_h,
                           bool enhanced, int *logical_x, int *logical_y);
bool W3R_UiNormalizedToLegacy(float nx, float ny, int logical_w, int logical_h,
                              bool enhanced, int *legacy_x, int *legacy_y);
/* Fit a 4:3 corrected interface into an output rectangle; unused widescreen
   space is returned as the centred rect for callers that draw margins. */
bool W3R_UiFitCorrected(int output_w, int output_h, wl_ui_rect *rect);
#endif
