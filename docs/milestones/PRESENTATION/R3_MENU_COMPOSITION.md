# Shared presentation revision — R3 Enhanced startup/menu composition

Status: **complete and verified**. Parent revision: `5dffbe0` on
`feature/android-port` (R2). No push, merge, remote mutation, asset package or
new dependency is part of this revision.

## Purpose

Make the Enhanced startup/main-menu composition explicit and testable through
one shared legacy geometry contract. R2 created the canvas and transforms; R3
ties menu drawing and selection to the same authoritative layout and proves
that title art, the main menu and Classic fallback compose correctly.

This revision does not add a second UI renderer, a new font, native high-
resolution artwork or Android-only menu coordinates. Existing original art is
still nearest-neighbour doubled; no claim is made that scaling adds detail.

## Scope implemented

| Area | Change | Contract |
| --- | --- | --- |
| Shared geometry | Added `wl_main_menu_geometry` and `WL_MainMenuGeometry()` in `src/engine/WL_MENU.h`/`.c` | Legacy window `(68,32,178,150)`, first row `y=35`, pitch `12`, text `x=100`, cursor `x=72`; values unchanged from the DOS layout |
| Row geometry | Added `WL_MainMenuRowRect()` | One bounded legacy row cell per menu item, derived from the same window/pitch |
| Hit-testing | Added `WL_MainMenuHitTest()` and routed `WL_MenuSelectRow()` through it | Points outside the shared window are rejected before a row can be selected |
| Drawing | Updated `DrawMainMenu()` | Window, row positions, text origin and cursor all consume the shared geometry |
| Font metrics | Added headless verification through `VW_MeasurePropString()` | Every legacy label is measured with the same cached menu font and must fit the shared window |
| Composition evidence | Added `tests/ui_composition_tests.c` and `tests/test_ui_composition.py` | Real startup/menu code and SDL presentation run against synthetic WL6 resources |
| Generated documentation | Refreshed `docs/DOS_STATE_TRANSITIONS.md` | Line-reference-only output from the canonical transition audit |

### Composition contract

The Enhanced canvas is a genuine 640×400 indexed design surface. SDL presents
it on a distinct 640×480 logical 4:3 canvas; the world render target remains
independent. For menus and static startup screens:

1. `CA_CacheScreen()` or `SIGNON.RAW` writes the authoritative 320×200
   framebuffer and invalidates the canvas base.
2. `VL_DrawScreen()` enables the canvas only for non-world menu-like states.
3. `ID_VH` primitives mirror valid original pixels into 2×2 design blocks.
4. `W3R_UiCanvasConvertRGBA()` uploads the design pixels with the existing
   palette and selected texture filter.
5. The canvas is presented through the shared SDL renderer; the Android touch
   overlay remains a separate full-output pass.

`DrawMainMenu()` now reads the same geometry used by hit-testing. Keyboard,
gamepad and virtual joystick navigation still emit original arrow/Enter/Escape
edges; direct taps still invert through SDL and `W3R_UiLogicalToLegacy()` into
these same 320×200 coordinates. R4 covers the full input integration gate.

## Verification

Commands run from the repository root with the local CART SDL SDK.

| Gate | Result | Evidence |
| --- | --- | --- |
| Production desktop build | PASS, exit 0 | `build/validation/shared-presentation/r3-desktop-build.log` |
| Strict debug build with `-Werror` and conversion/shadow warnings | PASS, exit 0 | `build/validation/shared-presentation/r3-strict-debug-build.log` |
| Full regression | PASS, 264 OK, 21 skipped, exit 0 | `build/validation/shared-presentation/r3-full-regression.log` |
| Sanitizer subset including the new composition harness | PASS, expected owned-data skips only | `build/validation/shared-presentation/r3-sanitizer.log` |
| Enhanced composition harness | PASS, 1 test | Included in full regression and sanitizer evidence |
| Existing DOS menu pixel oracle | PASS for synthetic fixtures | `test_dos_menus.py` in full regression; confirms Classic pixels unchanged |
| Generated transition inventory check | PASS | Full regression after canonical refresh |
| Owner visual screenshot review | NOT RUN | R5 evidence |
| Physical Android tap/gamepad usability | NOT RUN | R4/R5 manual gate |

The composition harness verifies:

- title art and the main menu produce an exact nearest-neighbour doubled copy
  of the classic framebuffer in the 640×400 canvas;
- Enhanced menu logical presentation is exactly 640×480 and causes a real UI
  texture upload;
- window and row rectangles match the preserved DOS constants;
- active-row selection works and out-of-window coordinates are rejected;
- all menu labels fit the shared window according to the live font metrics;
- Classic fallback restores 320×240 logical presentation and disables the
  canvas, and re-enabling Enhanced recomposes from the classic framebuffer.

Owned WL6-data tests continue to skip without `WOLF3D_DATA`. Skips are not
regressions. No screenshot or performance comparison is claimed in R3.

## Review boundary

- Startup/static-screen canvas invalidation was implemented in R2 and is only
  verified here; R3 does not change world rendering, config or lifecycle code.
- Final display switching, keyboard/mouse/gamepad, Android virtual joystick,
  direct-tap and renderer-reset integration remains the R4 gate.
- Physical/visual approval, screenshots, benchmarks and release evidence remain
  R5 and owner gates.

## Exact next command

Continue on `feature/android-port` after committing R3. Implement R4 display
and input integration coverage, starting with focused suites for display mode
switching, direct taps, out-of-menu rejection and renderer reset.
