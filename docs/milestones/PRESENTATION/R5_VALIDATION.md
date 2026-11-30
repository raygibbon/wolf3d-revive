# Shared presentation revision — R5 evidence, captures and gates

Status: **source revisions R1–R4 complete; R5 automated, capture and device-smoke evidence complete; owner visual and physical/feel gates NOT RUN**. Parent revision: `71d7189` on `feature/android-port` (R4). No source changes were made after R4. No push, merge, remote mutation, asset package, new dependency or signing change is part of R5.

## Purpose

Close the R1–R5 presentation workstream with one evidence report. R1 captured the baseline, R2 added the shared 640×400 indexed 2D canvas and independent `enhanced_ui` setting, R3 tied menu drawing and geometry to one authoritative contract, and R4 connected Classic/Enhanced presentation to keyboard, mouse, gamepad, virtual-stick and direct-tap input. R5 records final captures, synthetic performance comparison and the remaining human gates.

This report does **not** convert capture into visual approval. The model cannot visually inspect images; all screenshots listed here are evidence for owner review only.

## Revision chain

| Revision | Commit | Outcome |
| --- | --- | --- |
| R1 | `3c8f53f` | Presentation audit and baseline; 261 OK, 21 skipped |
| R2 | `5dffbe0` | Shared canvas, transforms, `WL_UI_CANVAS`, `enhanced_ui`; 263 OK, 21 skipped |
| R3 | `588eb84` | Shared startup/main-menu composition geometry; 264 OK, 21 skipped |
| R4 | `71d7189` | Production display/tap integration, menu content bounds; 265 OK, 21 skipped |
| R5 | this commit | Evidence and documentation only; no post-R4 source change |

Generated logs, binaries and screenshots are retained under ignored `build/validation/shared-presentation/` paths. They are local evidence, not source-controlled golden fixtures. The checked-in visual baselines in `tests/fixtures/` remain authoritative.

## Final automated evidence

The R4 source tree is the final source state. The following gates were run against it and are reported in `R4_INTEGRATION.md`; R5 adds capture and device evidence on top of them.

| Gate | Result | Evidence |
| --- | --- | --- |
| Production desktop build | PASS, exit 0 | `build/validation/shared-presentation/r4-desktop-build.log` |
| Strict C11 debug build with `-Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror` | PASS, exit 0 | `build/validation/shared-presentation/r4-strict-debug-build.log` |
| Focused display suite | PASS, 4 OK, 2 owned-data skips | Included in full regression and sanitizer logs |
| Focused Android suite | PASS, 19 OK | Included in full regression and sanitizer logs |
| Full regression | PASS, 265 OK, 21 skipped, exit 0 | `build/validation/shared-presentation/r4-full-regression.log` |
| Sanitizer subset | PASS, expected owned-data skips only; no ASan/UBSan findings | `build/validation/shared-presentation/r4-sanitizer.log` |
| Generated transition inventory | PASS | `docs/DOS_STATE_TRANSITIONS.md` refreshed from canonical auditor after R4 source changes |
| Owned WL6-data cases | NOT RUN, 21 expected skips | `WOLF3D_DATA` absent; skips are not regressions |

The sanitizer subset covers `test_android.py`, `test_display.py`, `test_presentation.py`, `test_menu_selection.py`, `test_dos_menus.py`, `test_ui_canvas.py` and `test_ui_composition.py`.

## Desktop capture evidence

### Synthetic world presentation

`WOLF3D_BASELINE_DIR=build/validation/shared-presentation/r5-desktop-captures` with `test_render.py` produced **9 OK, 3 skipped, exit 0** (`r5-render-captures.log`). The 32 indexed captures cover Classic corrected 4:3, letterboxed widescreen and non-integer resize, plus Enhanced 4:3, 16:9, 16:10, 21:9, 32:9 and Auto display transitions.

R1 and R5 manifests were compared directly: all **32 capture IDs, metadata fields and pixel hashes match**. This is a PASS for indexed world-presentation stability against the checked-in visual baselines; it is not owner visual approval.

Evidence: `build/validation/shared-presentation/r5-desktop-captures/` and comparison with `baseline-captures/`.

### Production startup/interface captures

Two 960×720 24-bit BMPs were produced by the final production binary with synthetic data and isolated preference directories:

| File | Isolated `[display].interface` | Result |
| --- | --- | --- |
| `r5-desktop-menu/menu-classic-960x720.bmp` | `classic` | Capture succeeded |
| `r5-desktop-menu/menu-enhanced-960x720.bmp` | `enhanced` | Capture succeeded |

The files are byte-identical (MD5 `7e897ed0af36691f95c2271a6e510f38`). `--capture` runs before the frame loop, so these files show the initial indexed art composition under each interface setting, **not a confirmed menu-row state**. At 960×720 both nearest-neighbour paths resolve to the same 3× physical scale for an unchanged indexed base, so byte equivalence here is expected and must not be read as proof that Enhanced menu geometry was exercised. The actual shared menu composition and hit-test contract is covered by R3/R4 headless tests; visual review of the final menu remains an owner gate.

The earlier attempted 1280×720 menu captures were removed: startup capture precedes the configured window resize, so those files would have been mislabelled. Only correctly labelled 960×720 captures are retained.

## Synthetic performance comparison

Both runs used `tools/r0_5_synthetic_perf.py` with synthetic fixtures and no owned data or network. Final workflow PASS (`r5-perf.log`, `r5-perf/perf-summary.txt`). Values below are mean milliseconds from the populated scene; delta is R1 baseline → R5 final.

| Mode | Resolution | R1 baseline (ms) | R5 final (ms) | Delta |
| --- | --- | ---: | ---: | ---: |
| `cpu_render` | 320×200 | 0.115 | 0.106 | −8.1% |
| `cpu_render` | 640×480 | 0.425 | 0.446 | +4.9% |
| `cpu_render` | 1280×720 | 1.173 | 1.226 | +4.6% |
| `cpu_render` | 1920×1080 | 2.279 | 2.331 | +2.3% |
| SDL `frame_total` | 640×480 | 3.177 | 3.648 | +14.8% |
| SDL `frame_total` | 1280×720 | 1.969 | 2.015 | +2.4% |
| SDL `frame_total` | 1920×1080 | 8.105 | 7.914 | −2.4% |

These are noisy synthetic software-render measurements, not real-device FPS or a UI-canvas-specific benchmark. The +14.8% SDL 640×480 mean is recorded as measured; no target is claimed and no regression is declared from a single synthetic run. Comparison baseline: `build/validation/shared-presentation/baseline-perf/perf-summary.txt`.

## Android device evidence

Environment and authorisation: `ANDROID_HOME=/home/rgibbon/Android/Sdk`, authorised device `136026527d84` (Xiaomi `24075RP89G`/`flare`, 1340×800). No uninstall or data clear was performed.

| Gate | Result | Evidence |
| --- | --- | --- |
| Android doctor | PASS | `r5-android/doctor.log`; SDL3 backend, AAR, SDK, platform 36, NDK, Java and adb all OK |
| Debug APK build | PASS | `r5-android/apk-build.log`; `build/android/app/build/outputs/apk/debug/app-debug.apk` |
| Package identity | PASS for debug build | `com.gibbyte.wolf3drevive`, unchanged from existing configuration |
| Install with `adb install -r` | PASS, no data clear | `r5-android/install.log` |
| Launch | PASS | `r5-android/launch.log`, `device-launch-logcat.txt` |
| Preference preservation | PASS | `r5-android/config-check.txt` |
| Screenshot capture | PASS as evidence capture only | `r5-android/state-00-launch.png` through `state-06-back.png`, all 1340×800 RGBA PNG |
| Release signing/AAB/storefront | NOT RUN | Out of scope; debug APK only |

All three app-private preference copies — before install, after install and after the launch/interaction sequence — have the same SHA-256: `251ae69467f499316cfb57ff2ab79cd1c0432832a86954a45002897d4d93784d`. This is evidence that the bounded smoke run did not reset unrelated preferences.

The seven screenshots are owner-review artifacts for launch, Enter, fire, move/swipe, weapon, pause and back states. No visual conclusion, dead-zone feel conclusion or multi-finger usability conclusion is inferred from them.

## Acceptance gates

| Criterion | State | Notes |
| --- | --- | --- |
| Preserve Classic 320×200 framebuffer and 320×240 corrected presentation | PASS | Headless tests plus 32/32 indexed capture-hash stability |
| Genuine 640×400 Enhanced 2D canvas distinct from 640×480 presentation | PASS | R2/R3/R4 unit and composition contracts |
| One shared C11/SDL3/CART renderer and menu system | PASS | No second renderer, menu toolkit, font dependency or graphics framework added |
| Original bitmap art not claimed to gain detail | PASS | Nearest-neighbour default documented; existing filter setting applies to both textures |
| Shared geometry for keyboard, mouse, gamepad, virtual stick and direct taps | PASS | R4 display/Android harnesses converge on original key stream and legacy coordinates |
| Taps outside actual menu content do not select arbitrary rows | PASS for Classic and Enhanced | R4 content bounds and out-of-menu assertions, including resize and renderer reset |
| Touch overlay independent, safe-area anchored, drawn after game/menu | PASS in headless composition | Overlay composition test; physical feel remains NOT RUN |
| World modes 640×480, 1280×720, 1920×1080 and Auto independent from UI mode | PASS | R4 display harness checks configured target, aspect-fit scene and menu return |
| Config migration and cleanup | PASS | Config suite in full regression; device preference hashes unchanged |
| Desktop render capture and benchmark comparison | PASS | 9 OK/3 skipped; synthetic performance table above |
| Android doctor, debug APK, install and launch | PASS | Authorised device only; no remote state mutation |
| Owner visual review of desktop and Android screenshots | NOT RUN | Captures retained; model cannot approve images |
| 15% dead-zone feel and multi-finger usability | NOT RUN | Requires owner physical interaction |
| Controller-connected gameplay | NOT RUN | No controller attached during bounded smoke run |
| Device background/foreground lifecycle on final presentation build | NOT RUN | Existing headless lifecycle tests are not a physical certification |
| Interactive SAF re-certification | NOT RUN | Requires owner data selection flow |
| Release signing/AAB/storefront | NOT RUN | Debug APK only |

## Changed files by revision

Across baseline `34f59bf`..`6e2dd69`, 28 tracked files changed with 1,764
insertions and 127 deletions. Generated binaries, logs and screenshots are
ignored and remain outside source control.

| Commit | Changed files |
| --- | --- |
| `3c8f53f` R1 | `docs/milestones/PRESENTATION/R1_AUDIT.md` |
| `5dffbe0` R2 | `src/engine/ID_CA.c`, `ID_VH.c`, `WL_DISPLAY.c`, `WL_MAIN.c`, `WL_UI_CANVAS.c/.h`; `src/platform/config_file.c`, `display_settings.h`, `sdl_video.c/.h`; `tests/config_tests.c`, `test_config.py`, `ui_canvas_tests.c`, `test_ui_canvas.py`; `docs/DOS_STATE_TRANSITIONS.md`, `R2_SHARED_CANVAS.md` |
| `588eb84` R3 | `src/engine/WL_MENU.c/.h`; `tests/ui_composition_tests.c`, `test_ui_composition.py`; `docs/DOS_STATE_TRANSITIONS.md`, `R3_MENU_COMPOSITION.md` |
| `71d7189` R4 | `src/engine/WL_MENU.c/.h`; `src/platform/sdl_video.c/.h`, `virtual_input.c`; `tests/android_tests.c`, `display_tests.c`, `test_display.py`; `docs/DOS_STATE_TRANSITIONS.md`, `R4_INTEGRATION.md` |
| R5 | `docs/milestones/PRESENTATION/R5_VALIDATION.md` |

The source inventory is limited to the shared engine, shared SDL presentation,
configuration, menu/input and dedicated tests. No Android-only renderer, menu,
artwork package, font dependency, launcher resource, WL6 asset or save-format
file was added or modified.

## Review boundary and next action

- R5 changed only this documentation file. Source, tests, generated transition inventory and package configuration were not modified after `71d7189`.
- The work remains on `feature/android-port`; no push, merge or remote mutation was performed.
- Captures and logs are local ignored evidence. Owner review is required before any visual or physical gate can be marked PASS.
- Exact reproduction commands:

```sh
SDL_SDK=/home/rgibbon/Sync/git/cart/vendor/SDL \
LD_LIBRARY_PATH=/home/rgibbon/Sync/git/cart/vendor/SDL/build \
WOLF3D_BASELINE_DIR="$PWD/build/validation/shared-presentation/r5-desktop-captures" \
  python3 -m unittest discover -s tests -p test_render.py -v

SDL_SDK=/home/rgibbon/Sync/git/cart/vendor/SDL \
  python3 tools/r0_5_synthetic_perf.py --timeout 600 \
  --out "$PWD/build/validation/shared-presentation/r5-perf"

export ANDROID_HOME=/home/rgibbon/Android/Sdk
export PATH="$ANDROID_HOME/platform-tools:$PATH"
./build/tools/cart doctor android
./build/tools/cart android build debug
adb install -r build/android/app/build/outputs/apk/debug/app-debug.apk
adb shell am start -n com.gibbyte.wolf3drevive/.Wolf3DActivity
```

The owner's next action is visual review of the retained captures and execution of the remaining physical gates. No automated command can close those gates truthfully.
