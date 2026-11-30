# E1 — Native design-coordinate foundation

Status: **implementation and focused automated checks PASS; visual acceptance belongs to later milestones and remains owner review**.

Baseline: `42d6280`. Branch `feature/android-port`. No push, merge or remote mutation.

## What changed

- `src/engine/WL_UI_CANVAS.h/.c`
  - Added native 640×400 primitives: `W3R_UiCanvasClear`, `W3R_UiCanvasClearTransparent`, `W3R_UiCanvasHLineDesign`, `W3R_UiCanvasVLineDesign`, `W3R_UiCanvasRectDesign`, `W3R_UiCanvasBlitIndexed` and `W3R_UiCanvasBlitPlanarDesign`.
  - Native coordinates are used directly, including odd values and one-pixel primitives. Scale is an explicit argument and is never chosen from canvas size.
  - Added an opaque mask so an Enhanced interface layer can be composited transparently over world or overlay passes. Compatible RGBA output now uses that mask.
  - Added `W3R_UiLogicalToDesign()` / `W3R_UiDesignToLogical()` so logical 640×480 presentation coordinates invert directly into 640×400 design coordinates without passing through 320×200.
  - Renamed the architectural role of the old doubling helpers in comments: `W3R_UiCanvasEnsureBase()`, `W3R_UiCanvasFillLegacy()` and `W3R_UiCanvasBlitPlanar()` remain as explicitly named legacy compatibility operations. They are not used by native drawing.
- `src/engine/ID_VH.h/.c`
  - Added `VWB_DrawDesignPic()`, `VW_MeasureDesignString()` and `VW_DrawDesignString()`. They reuse the original cached picture chunks and bitmap font data but write only to the design canvas, with explicit design coordinates and explicit integer scale.
- `tests/ui_canvas_tests.c`, `tests/test_ui_canvas.py`
  - Added native primitive coverage for odd one-pixel fills, alpha isolation, horizontal/vertical/border clipping, explicit scale 1 and 3 planar blits, explicit indexed scaling and native logical↔design transforms.
  - Retained the original compatibility, Classic mapping and RGBA tests unchanged.

## What did not change

- Classic 320×200 framebuffer drawing, original font metrics, original menu behaviour and original assets.
- The legacy 2× compatibility helpers and their existing tests.
- World rendering, gameplay simulation, map formats, configuration, Android input or overlay code.

## Verification

| Check | Result |
| --- | --- |
| `python3 -m unittest discover -s tests -p test_ui_canvas.py -v` | PASS — 3 tests |
| Strict C11 debug build (`-Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror`) | PASS |
| Full regression after this milestone | Not claimed here; run in E6 after presentation replacement |

Evidence log: `build/validation/native-presentation/e1/baseline-regression.log` records the pre-change full regression baseline (265 OK, 21 skipped).

## Next milestone

E2 replaces the menu canvas base copy with native main-menu composition, updates the composition oracle, adds native hit-testing and captures actual Classic/Enhanced menu states. Until then the old Enhanced path still exists, but no new presentation code calls it.
