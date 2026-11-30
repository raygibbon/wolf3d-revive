# Shared presentation revision — R1 presentation audit and baseline

Status: **complete**. Baseline commit for this workstream:
`34f59bf` on `feature/android-port`. Earlier corrective touch-controller work is
contained in that commit. No push or merge is part of this revision.

## Purpose

Establish the current renderer, menu, coordinate and startup architecture before
changing it. R1 is an evidence milestone: it distinguishes pre-existing
behaviour and skips from regressions introduced by R2–R5.

## Scope

In scope: shared CPU framebuffer and SDL presentation path, original 320×200
framebuffer and 320×240 aspect-corrected Classic canvas, existing Enhanced world
renderer and 640×480 default target, menu primitives/hardcoded coordinates/text
metrics, startup/sign-on/title/main menu states, display settings/config,
Android direct menu hit-testing and independent touch overlay composition, and
existing renderer/display/menu/Android tests and baselines.

Out of scope: gameplay rules, simulation rate, AI, collision, doors/secret walls,
new graphics API/renderer/font dependency/asset package, Android-specific menus
or artwork, gameplay HUD redesign, WL6 import, save format, package identity and
signing.

## Baseline evidence

Working tree was clean at `34f59bf` before evidence capture.

| Command | Result | Evidence |
| --- | --- | --- |
| `python3 -m unittest discover -s tests -v` | 261 OK, 21 skipped, exit 0 | `build/validation/shared-presentation/r1-baseline-regression.log` |
| `python3 -m unittest discover -s tests -p test_render.py -v` with `WOLF3D_BASELINE_DIR` | 9 OK, 3 skipped, exit 0; synthetic Classic/Enhanced captures regenerated | `r1-baseline-render.log`, `baseline-captures/` |
| `python3 tools/r0_5_synthetic_perf.py --timeout 600` | PASS, no owned data or network | `r1-baseline-perf.log`, `baseline-perf/` |
| `SANITIZE=1` loop over `test_android.py`, `test_display.py`, `test_presentation.py`, `test_menu_selection.py`, `test_dos_menus.py` | all files OK, expected owned-data skips only | `r1-baseline-sanitizer.log` |

The baseline captures cover Classic corrected 4:3, letterboxed widescreen and
non-integer resize cases, plus Enhanced 4:3, 16:9, 16:10, 21:9, 32:9 and Auto.
They are generated from synthetic fixtures and compared against the checked-in
`tests/fixtures/visual_baselines.json` and `.zip`; generation is not human
approval. The model performing this revision cannot visually inspect images, so
owner visual review remains a separate gate.

The synthetic performance baseline records CPU frame-time distributions at
320×200, 640×480, 1280×720 and 1920×1080 plus SDL convert/upload/present phase
timings where available, with RSS and manager-owned memory. No arbitrary FPS
target is inferred.

Owned WL6-data tests skip without `WOLF3D_DATA`; those skips are not new
regressions. Physical gamepad, owner visual review and sustained mobile play
remain manual gates inherited from the Android corrective revision.

## Verified command surface

Relevant reproducible commands (run from repository root; substitute the local
SDL SDK path):

```sh
SDL_SDK=... LD_LIBRARY_PATH=.../build \
  python3 -m unittest discover -s tests -v
SDL_SDK=... LD_LIBRARY_PATH=.../build \
  python3 -m unittest discover -s tests -p test_render.py -v
SDL_SDK=... LD_LIBRARY_PATH=.../build \
  python3 -m unittest discover -s tests -p test_display.py -v
SDL_SDK=... LD_LIBRARY_PATH=.../build \
  python3 -m unittest discover -s tests -p test_presentation.py -v
SDL_SDK=... LD_LIBRARY_PATH=.../build \
  python3 -m unittest discover -s tests -p test_android.py -v
python3 tools/r0_5_synthetic_perf.py --timeout 600
```

`WOLF3D_BINARY` subprocess cases in `test_config.py` need a rebuilt
`build/cart-sdl/linux/wolf3d-revive`; a stale binary can make config contracts
fail after schema changes. `test_render.py` owns the checked-in pixel baselines;
replacement requires a reviewed `WOLF3D_UPDATE_BASELINES=1` run followed by a
normal rerun.

The existing runner has no `R5` milestone. `R1.3`, `R1.4`, `R1.5` and
`LIVE-WORKSHOP` belong to the repository roadmap. This document uses the user's
R1–R5 presentation sequence; no validation runner milestones are renamed.

## Coordinate systems and renderer ownership

| Space | Geometry | Owner / evidence |
| --- | --- | --- |
| Original indexed screen | 320×200 row-major `framebuffer[y*320+x]` | `src/engine/ID_VL.c:6`, `src/engine/ID_VL.h:8`, `src/w3r_types.h:19` |
| Palette | 768 bytes, 0..63 DAC RGB values | `src/engine/ID_VL.c:7,12-18` |
| Classic SDL texture | 320×200 RGBA32 streaming texture, nearest scale | `src/platform/sdl_video.c:419-422` |
| Classic logical canvas | 320×240 for menus/static screens | `ApplyPresentation()`, `src/platform/sdl_video.c:218-232` |
| Enhanced indexed target | 320×200..4096×2160, stride-aware | `src/engine/WL_RENDER_TARGET.h:10-22` |
| Enhanced scene rect | selected gameplay aspect fitted inside target | `VL_DrawScreen()`, `src/platform/sdl_video.c:495-507` |
| Nested enhanced UI rect | centred 4:3 inside scene; bottom fifth copied from classic framebuffer | `WL_RenderSnapshot()`, `src/engine/WL_RENDER.c:218-235` |
| Output / overlay | physical renderer/window pixels | `UpdateTouchLayout()` and `WindowPoint()`, `src/platform/sdl_video.c:156-167`, `src/platform/touch_overlay.c:512-513` |

All SDL state is file-static in `sdl_video.c`: window, renderer, main texture,
high texture, conversion caches and presentation cache (`src/platform/sdl_video.c:27-34,96-101`).
`VL_StartupWithContext()` creates the renderer and 320×200 texture;
`VL_Shutdown()` destroys all resources. `CreateHigh()`/`FreeHigh()` own the
optional Enhanced target and its RGBA upload buffer. There is no production
accessor for SDL renderer/textures; new composition should be an explicit seam
inside `sdl_video.c`, not ad hoc engine access.

`ApplyPresentation()` is authoritative for logical presentation. It selects
320×240 for non-world presentation, the cached high-scene size for Enhanced
worlds, integer scaling only when output is large enough, and letterboxing
otherwise. Resize, pixel-size, renderer-reset and shutdown events invalidate the
cache (`src/platform/sdl_video.c:619-648,375-381`). `DrawOverlayPass()` shows the
safe pattern: disable logical presentation, neutralise viewport/scale/clip, draw
in output space, then restore from `applied_w`/`applied_h`/`applied_mode`
(`src/platform/sdl_video.c:555-587`).

`VL_Capture()` calls `VL_DrawScreen()` and reads pixels directly
(`src/platform/sdl_video.c:607-617`). Any new composition pass must be part of
that shared draw path if screenshots are to represent the final frame.

## Startup and menu states

`main.c` starts audio and assets, validates `TITLEPIC`, initialises context and
video, loads config, then calls `DemoLoopStartup()`, `DemoLoopIntro()` and
optional `DemoLoopSignon()` before the main loop (`src/main.c:122-184`).
`DemoLoopStartup()` validates fonts/high scores/control panel/credits/title and
enters `UI_MENU` for `--menu` or `UI_TITLE` otherwise
(`src/engine/WL_MAIN.c:153-161`). `DemoLoopIntro()` may show the PG rating;
`DemoLoopSignon()` overlays optional `<data>/SIGNON.RAW` and returns to its
saved title/rating state. Attract deadlines are 7 seconds for rating, 15 for
title and 10 for other attract screens (`src/engine/WL_MAIN.c:136-139`).

`ui_state` values include `UI_TITLE`, `UI_CREDITS`, `UI_HIGHSCORES`, `UI_MENU`,
`UI_CONFIRM`, `UI_EPISODE`, `UI_DIFFICULTY`, `UI_SOUND`, `UI_SAVE`, `UI_LOAD`,
`UI_CONTROLS`, `UI_DISPLAY`, `UI_SIGNON`, `UI_PAUSE`, `UI_VIEW` and others
(`src/engine/WL_MAIN.h:8`). `ChangeScreen()` dispatches menu setup
(`src/engine/WL_MAIN.c:82-141`) and `StepDemoLoop()` handles transitions
(`:330-589`).

## Menu drawing, text and hit-testing

There is no separate UI toolkit. `WL_MENU.h` exposes the shared menu API and
page modules reuse `WL_MENU`, `ID_VH` and `ID_US_1` primitives
(`src/engine/WL_MENU.h:21-58`).

Main menu geometry is hardcoded in `WL_MENU.c`: `MAIN_MENU_TOP=35`,
`MAIN_MENU_ROW=12`, window `(68,32,178,150)`, text x `100`, cursor x `72`
(`:19-25,70-84`). `WL_MenuSelectRow()` hit-tests x `[68,246)` and
`row=(y-32)/12` (`:100-108`). Rendering and hit-testing share constants only
informally. Other pages have their own hardcoded grids: episode pitch 26,
difficulty pitch 13, sound volume pitch 26, controls pages pitch 12/16/17,
save slots pitch 13, display rows pitch 11, jukebox pitch 13 and high scores
pitch 16 (`WL_MENU.c:190-285`, `WL_CONTROLS_MENU.c:77-257`,
`WL_SAVE_MENU.c:22-49`, `WL_DISPLAY.c:35-60`, `WL_MAIN.c:262-277`,
`WL_INTER.c:10-32`).

Original primitives are 320×200-only:

- `VWB_DrawPic()` preserves the `x &= ~7` planar-picture alignment and blits
  through `VL_MemToScreen()` (`src/engine/ID_VH.c:28-36`, `ID_VL.c:20-37`).
- `VWB_Bar()`, `VWB_Hlin()` and `VWB_Vlin()` clip to 320×200
  (`ID_VH.c:38-44`).
- `VW_MeasurePropString()` and `VW_DrawPropString()` use the current
  `fontnumber`, 256-entry width/offset tables and `fontcolor`, clipping text
  pixels to 320×200 (`ID_VH.c:46-75`).
- `US_Print()` sets `px`/`py`, handles newlines and advances text state
  (`src/engine/ID_US_1.c:8-26`).

Fonts are external WL6 chunks: `NUMFONT=2`, chunks 1 and 2
(`GFXV_WL6.h:184,201`). Font layout is height, 256 offsets, 256 widths and
row-major glyph pixels; `VW_ValidateFont()` checks bounds
(`src/engine/ID_VH.c:11-26`). Pictures are 132 chunks starting at 3, with a
320×200 full-screen `CA_CacheScreen()` path (`ID_CA.c:256-262,361-372`). No
project-owned enhanced font or menu artwork asset exists; project icons are
`icon.png` and `assets/icon/wolf3d-revive*.png`. Text and UI artwork in the
current engine are pixel-scaled original WL6 assets, not native high-resolution
art.

## Critical Android mapping defect

The direct-tap path is:

`ConsumeMenuTap()` → `TouchOverlay_ConsumeTap()` →
`SDL_RenderCoordinatesFromWindow()` → `VirtualInput_HandleTap()` →
`VirtualInput_DispatchTap()` → `WL_MenuSelectRow()`.

`ConsumeMenuTap()` converts a normalised touch to window pixels and then to SDL
render/logical coordinates (`src/platform/sdl_video.c:195-203`), but
`VirtualInput_HandleTap()` and `WL_MenuSelectRow()` expect original 320×200
framebuffer coordinates (`src/platform/virtual_input.h:12-14`,
`virtual_input.c:79-97`, `WL_MENU.c:100-108`). There is no inverse
`y*200/240` conversion. For example, framebuffer row 5 at `y=95` appears at
logical `y=114`, so the current hit-test computes `(114-32)/12 = 6` and selects
row 6. Touches outside the menu can also map into arbitrary rows.

Overlay controls intentionally remain in full-output/window space; only taps
that fall through to original menu pixels need the menu-coordinate inverse
transform. R2–R4 must add one authoritative transform and headless coverage;
existing tests call `VirtualInput_DispatchTap()` directly with framebuffer
coordinates and do not cover `ConsumeMenuTap()`.

Mouse menu input is relative, not absolute: `IN_SDLPointerMotion()` accumulates
motion and emits arrow keys beyond a ±60 threshold; left/right mouse buttons
pulse Enter/Escape (`src/platform/sdl_input.c:44-73`). Gamepad and virtual
joystick emit UI flags mapped to original arrow/Enter/Escape edges
(`controller_input.c:135-168`, `touch_overlay.c:344-420`,
`virtual_input.c:42-78`).

## Genuine high resolution today

Classic `ThreeDRefresh()` casts one ray per 320-wide column into the 320×200
framebuffer (`src/engine/WL_DRAW.c:139-175`). Enhanced `WL_RenderSnapshot()` is
presentation-only, casts one ray per output column, samples 64×64 original
texture pages at native target resolution, depth-tests sprites and preserves
two-half sprite anchoring (`src/engine/WL_RENDER.c:85-172,42-82,160-167`). The
world pass is genuinely higher resolution; HUD/UI/title/font/signon content is
still copied or scaled from the classic framebuffer (`:231-235`). World geometry
resolution and any new 2D design canvas must remain independently configurable.

Preserved Enhanced modes are 640×480, 1280×720, 1920×1080 and Auto
(`src/platform/sdl_video.c:288-290`, `WL_ASPECT.c:30-39`). VSync, filtering,
smooth presentation, frame clock, renderer reset, Android lifecycle and the 70 Hz
simulation are unchanged by this audit.

## Review checklist

- [x] Renderer ownership and presentation cache documented with file references.
- [x] Every coordinate system defined and mapped.
- [x] Startup/menu state sequence documented.
- [x] Menu hit-testing and drawing coordinate sources compared.
- [x] Existing screenshot baseline and regression evidence retained.
- [x] Performance and memory baseline recorded.
- [x] No source changes in R1 other than documentation/evidence tooling required to capture the baseline.
