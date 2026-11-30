# Shared presentation revision — R2 shared 2D canvas and coordinate contract

Status: **complete and verified**. Parent revision: `3c8f53f` on
`feature/android-port` (R1). This revision changes source and tests; it does not
push, merge, change package identity, alter WL6 data or add a dependency.

## Purpose

Add the shared 640×400 indexed 2D design canvas and one authoritative set of
coordinate transforms. Existing DOS call sites keep using original 320×200
coordinates; classic rendering remains the authoritative source from which
Enhanced presentation is derived.

R2 is a foundation revision. It does **not** claim a completed redesign of the
Enhanced startup/menu artwork, a final mouse/gamepad/touch hit-test gate, or
owner visual approval. Those are R3–R5 gates.

## Scope implemented

| Area | Change | Contract |
| --- | --- | --- |
| Shared canvas | Added `src/engine/WL_UI_CANVAS.h` and `.c` | 640×400 indexed pixels, explicit lifecycle, base invalidation, bounded fills, planar blit, RGBA conversion and transforms |
| Original framebuffer | Kept `framebuffer[y*320+x]` as the authoritative 320×200 source | Existing primitives still write classic pixels first; no global replacement of 320/200 constants |
| Primitive layer | Extended `src/engine/ID_VH.c` | `VWB_DrawPic`, `VWB_Bar` and `VW_DrawPropString` mirror valid draws into the canvas while Enhanced UI is active |
| Full-screen art | Added invalidation in `src/engine/ID_CA.c` and `src/engine/WL_MAIN.c` | `CA_CacheScreen()` and optional `SIGNON.RAW` writes refresh the canvas base before later primitives |
| Presentation | Extended `src/platform/sdl_video.c` | One 640×400 streaming texture, cached uploads, 640×480 logical Enhanced menu presentation, reset/shutdown cleanup |
| World independence | Checked world presentation before UI presentation | Enhanced world modes 640×480, 1280×720, 1920×1080 and Auto remain separate from the 2D interface setting |
| Interface setting | Added `display_settings.enhanced_ui`, config `[display].interface` and display row 10 `Interface` | New setting defaults to `classic`; invalid or missing values fall back safely; unrelated preferences are not reset |
| Android tap inversion | Extended `ConsumeMenuTap()` | SDL owns physical window→logical conversion; `W3R_UiLogicalToLegacy()` owns logical→320×200 conversion for both Classic and Enhanced menus |
| Generated documentation | Refreshed `docs/DOS_STATE_TRANSITIONS.md` | Line references only; canonical `audit_transitions.py --write` output |
| Tests | Added `tests/ui_canvas_tests.c`, `tests/test_ui_canvas.py`; extended config tests | Strict C11 geometry/transform/canvas coverage plus config load/save, invalid input and app restart contracts |

### Coordinate spaces

| Space | Geometry | R2 use |
| --- | --- | --- |
| Original indexed screen | 320×200, row-major | Gameplay framebuffer, original menu call sites and legacy hit-test coordinates |
| Classic corrected canvas | 320×240 | SDL logical presentation for Classic menus/static screens |
| Enhanced design canvas | 640×400 | Indexed shared canvas; original pixels are nearest-neighbour doubled |
| Enhanced logical presentation | 640×480 | SDL logical presentation for menus/static screens when `interface="enhanced"` |
| World target | 640×480, 1280×720, 1920×1080 or Auto | Unchanged Enhanced scene renderer; selected before the UI canvas path |
| Physical output | Window/renderer pixels | SDL conversion and the separately composed touch overlay |

`W3R_UiDesignToPresentation()` maps design `(200,200)` to presentation
`(200,240)`, documenting that 640×400 is not the same space as corrected
640×480. `W3R_UiFitCorrected()` correctly centres a 4:3 interface in a 1280×720
output as 960×720 at `x=160`.

The canvas contains only scaled existing art and mirrored primitive/text draws.
Upscaling does not create new original-art detail; nearest-neighbour remains the
default scale mode, with the existing `filter` setting applied to both textures.

### Independence and safety

- `enhanced_ui` and `high_resolution` are separate booleans. Enabling Enhanced
  UI does not enable the high-resolution world renderer, and vice versa.
- `VL_DisplaySet()` rolls back `enhanced_ui` if presentation or a window change
  fails, and invalidates the cached texture upload when the mode changes.
- `ResetRenderTargets()` recreates both textures; `VL_Shutdown()` destroys the
  UI texture and resets the canvas state.
- Test hooks `VL_TestUICanvasEnabled()` and `VL_TestUICanvasUploads()` are
  confined to `WOLF3D_DISPLAY_TEST`. The upload counter reports actual texture
  uploads, not merely canvas mutations.
- SAF import, saves, WL6 content, 70 Hz simulation, touch layout persistence,
  package identity and signing were not touched.

## Verification

Commands run from the repository root. `SDL_SDK` is the local CART SDL SDK at
`/home/rgibbon/Sync/git/cart/vendor/SDL`; `LD_LIBRARY_PATH` points at its
`build` directory.

| Gate | Result | Evidence |
| --- | --- | --- |
| Production desktop build (`./build/tools/cart build --profile cart-sdl --verbose`) | PASS, exit 0 | `build/validation/shared-presentation/r2-desktop-build.log` |
| Strict debug build with `-Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror` | PASS, exit 0 | `build/validation/shared-presentation/r2-strict-debug-build.log` |
| Full regression (`python3 -m unittest discover -s tests -v`) | PASS, 263 OK, 21 skipped, exit 0 | `build/validation/shared-presentation/r2-full-regression.log` |
| Sanitizer subset (`SANITIZE=1`) over Android, display, presentation, menu selection, DOS menus and UI canvas suites | PASS, expected owned-data skips only | `build/validation/shared-presentation/r2-sanitizer.log` |
| Focused UI canvas suite | PASS, 2 tests | Included in full regression and sanitizer evidence |
| Config load/save/invalid-value/app-restart suite | PASS | Included in full regression; requires rebuilt `build/cart-sdl/linux/wolf3d-revive` |
| Generated transition inventory check | PASS | Full regression after `python3 scripts/audit_transitions.py --write` |
| Owner visual screenshot review | NOT RUN | R5 evidence; model cannot visually approve images |
| Physical Android device lifecycle and direct-tap feel | NOT RUN | R4/R5 manual gate |
| Release signing/AAB/storefront | NOT RUN | Out of scope for this source revision |

Owned WL6-data tests continue to skip when `WOLF3D_DATA` is absent. Skips are
recorded, not counted as passes or new regressions.

## Known R2 boundary

- The Enhanced canvas currently starts from a nearest-doubled classic base and
  mirrors existing primitive/text draws. R3 will use this seam for the Enhanced
  startup and main-menu composition.
- Direct-tap coordinate inversion is in place, but the final authoritative
  menu-content hit-test and rejection of taps outside actual menu rows remain
  R4 gates.
- No R2 screenshot or performance comparison is claimed; R1 baselines remain
  the comparison point for R5.

## Exact next command

Continue with R3 on the same branch. Start by confirming a clean tree after the
R2 commit, then implement Enhanced startup/main-menu composition using shared
font metrics and geometry while preserving Classic output.
