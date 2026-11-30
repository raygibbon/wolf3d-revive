# Shared presentation revision — R4 display and input integration

Status: **automated gates complete; physical/visual gates NOT RUN**. Parent
revision: `588eb84` on `feature/android-port` (R3). No push, merge, remote
mutation, asset package, new dependency or signing change is part of this
revision.

## Purpose

Connect the shared 2D canvas and authoritative menu geometry from R2/R3 to the
production display and input paths. The same legacy 320×200 menu coordinates
must result from keyboard, mouse, physical gamepad, Android virtual joystick
and direct taps, in both Classic and Enhanced presentation. Touch input outside
actual menu content must not become an arbitrary navigation band.

## Scope implemented

| Area | Change | Contract |
| --- | --- | --- |
| Production tap seam | Factored Android's window→logical→legacy conversion into `DispatchMenuTap()` in `src/platform/sdl_video.c`; added test-only `VL_TestMenuTap()` in `sdl_video.h` | Host tests exercise the exact body used by production Android finger taps; no second Android renderer/input path |
| Menu content bounds | Added `WL_MenuContentRect()` and `WL_MenuContentContains()` in `src/engine/WL_MENU.h`/`.c` | 320×200 bounds mirror the windows drawn by menu, episode, difficulty, sound, control, display, view, save/load and jukebox pages |
| Direct-tap rejection | Updated `VirtualInput_DispatchTap()` in `src/platform/virtual_input.c` | Main-menu misses no longer fall through to generic bands; other menu pages reject points outside their content bounds; confirmations keep their original half-screen decision |
| Display integration harness | Added `Interface()` mode to `tests/display_tests.c` and `test_interface_and_shared_input` to `tests/test_display.py` | Classic 320×240 and Enhanced 640×480 logical presentation, direct taps, out-of-menu rejection, input convergence, resize, renderer reset, world-target independence and rollback |
| Android integration harness | Extended `UIContext()` in `tests/android_tests.c` | Content bounds, out-of-menu rejection, gamepad bridge, Android virtual-joystick edge and shared key-stream convergence |
| Generated documentation | Refreshed `docs/DOS_STATE_TRANSITIONS.md` | Line-reference-only output from `scripts/audit_transitions.py --write` |

### Input convergence contract

The physical window-to-logical step remains SDL's responsibility. The shared
`W3R_UiLogicalToLegacy()` transform then maps either Classic 320×240 or
Enhanced 640×480 logical presentation into the original 320×200 coordinate
space. From there, `WL_MainMenuHitTest()` and `WL_MenuContentContains()` use the
same geometry that draws the menus. Keyboard, mouse, gamepad and virtual-stick
edges all continue through the original key stream.

Enhanced interface presentation stays 640×480 while `high_resolution` targets
remain independently configurable as 640×480, 1280×720, 1920×1080 or Auto. The
world scene is aspect-fitted inside that target; a 1920×1080 target displayed as
16:10, for example, has a 1728×1080 logical scene without changing the 1920×1080
render-target setting.

## Verification

Commands were run from the repository root with
`SDL_SDK=/home/rgibbon/Sync/git/cart/vendor/SDL` and the matching local SDL
library path.

| Gate | Result | Evidence |
| --- | --- | --- |
| Focused display suite | PASS, 4 OK, 2 owned-data skips | `test_display.py`; included in full/sanitizer logs |
| Focused Android suite | PASS, 19 OK | `test_android.py`; included in full/sanitizer logs |
| Production desktop build | PASS, exit 0 | `build/validation/shared-presentation/r4-desktop-build.log` |
| Strict debug build with `-Werror` and conversion/shadow warnings | PASS, exit 0 | `build/validation/shared-presentation/r4-strict-debug-build.log` |
| Full regression | PASS, 265 OK, 21 skipped, exit 0 | `build/validation/shared-presentation/r4-full-regression.log` |
| Sanitizer subset | PASS, expected owned-data skips only; no ASan/UBSan findings | `build/validation/shared-presentation/r4-sanitizer.log` |
| Generated transition inventory check | PASS | Full regression after canonical refresh |
| Direct taps outside menu content | PASS for Classic and Enhanced, including after resize | New `Interface()` harness |
| Renderer reset | PASS, UI texture re-upload and restored logical presentation | New `Interface()` harness |
| Display-setting rollback | PASS, `enhanced_ui` restored on injected presentation failure | New `Interface()` harness |
| Owner visual screenshot review | NOT RUN | R5 evidence |
| Physical Android tap/gamepad feel, 15% dead zone and multi-finger usability | NOT RUN | R5 manual gate |

The new display harness verifies all shared input sources against the same
selected row, confirms an outside tap emits no Enter/Escape/arrow edge, and
checks that switching to gameplay disables the UI canvas while each configured
world render target and aspect remains intact.

Owned WL6-data tests continue to skip without `WOLF3D_DATA`. Skips are not
regressions. No screenshot, benchmark or device claim is made in R4.

## Review boundary

- No renderer, menu system, font dependency, asset provenance, package identity
  or preference-schema change was introduced beyond the `enhanced_ui` setting
  added in R2.
- Confirmation pages intentionally retain their original left/right tap
  decision because they have no row geometry; all row-bearing pages use the new
  content bounds.
- Physical device lifecycle, interactive SAF re-certification, release signing
  and storefront checks remain unchanged and are still owner gates.
- Desktop/Android screenshots, Classic/Enhanced benchmark comparison and final
  documentation remain R5.

## Exact next command

After committing R4 on `feature/android-port`, continue with R5 validation:
capture desktop and authorised-device screenshots, compare Classic/Enhanced
performance against the R1 baselines, record manual gates as PASS or NOT RUN,
and commit the final evidence report without pushing or merging.
