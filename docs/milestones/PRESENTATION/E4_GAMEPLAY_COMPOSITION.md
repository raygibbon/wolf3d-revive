# E4 — Native Enhanced gameplay composition

Status: **automated structural checks PASS; original visual result REJECTED by owner; corrective geometry in [E2E4_VISUAL_REDESIGN.md](E2E4_VISUAL_REDESIGN.md)**.

Base: `c093092` (E3). Branch `feature/android-port`. No merge, push or remote mutation.

> **Corrective supersession.** The Enhanced HUD and weapon geometry in this
> original E4 record was rejected by the owner and is retained only as
> history. The authoritative geometry and evidence are in
> [E2E4_VISUAL_REDESIGN.md](E2E4_VISUAL_REDESIGN.md): panel `{8,348,624,48}`,
> eight separate 40-row cells, and viewport-derived weapon anchoring
> (`width = view_height*5/6`, `centre = view_height - 0.6*width`).

## What changed

- Added `src/engine/WL_HUD_PRESENT.c/.h`, the native 640×400 HUD composer. It writes only into the enabled UI canvas and reads only an immutable presentation snapshot.
- `wl_present_snapshot` now carries presentation copies of health, ammo, lives, keys, score, face frame and the got-gatling flag. `WL_StatusGotGatling()` exposes the existing flag read-only; no simulation state is written by presentation code.
- HUD geometry is independent of the original DOS status bar. The final compact blue bar and its eight cells are documented in the corrective cross-reference above; the original E4 three-cell `{8,304,624,88}` layout is superseded.
- Original WL6 digit, face, key and weapon chunks are reused at explicit scales; no new artwork is introduced.
- Weapon presentation has its own design-space decision. The final implementation derives width and centre from the real viewport in `WL_HudWeaponWidth()`/`WL_HudWeaponCenterY()`; the original E4 fixed `256`/`164` values are superseded.
- `WL_RenderSnapshot()` gained an explicit `enhanced_hud` flag. Enhanced high-resolution gameplay omits the copied Classic status strip, leaving that area as world background for the transparent HUD layer. Classic callers pass `false` and keep the original composition.
- `sdl_video.c` enables the shared canvas for Enhanced high-resolution gameplay, composes the HUD from the current snapshot (or interpolated snapshot), renders it over the 4:3 corrected content inside the aspect-fitted world scene, and leaves widescreen margins untouched.
- Classic original, Classic high-resolution and low-resolution gameplay never enable or upload the Enhanced canvas.

## What did not change

- The raycaster, 70 Hz simulation, gameplay rules, maps, saves, input, original weapon behaviour or wall/sprite assets.
- The Classic HUD and its original framebuffer path.
- The world target set (`640×480`, `1280×720`, `1920×1080`, Auto) and aspect handling.
- Android overlay geometry, SAF/package identity and touch layout.

## Verification

| Check | Result |
| --- | --- |
| `gcc -std=c11 -O0 -g3 -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror -Isrc -I"$SDL_SDK/include" src/main.c src/engine/*.c src/platform/*.c "$SDL_SDK/build/libSDL3.a" -pthread -lm -o build/wolf3d-revive-e4-debug` | PASS — exit 0 |
| `./build/tools/cart build --profile cart-sdl --verbose` | PASS — exit 0 |
| `python3 -m unittest discover -s tests -p test_ui_canvas.py -v` | PASS — 3 tests |
| `python3 -m unittest discover -s tests -p test_ui_composition.py -v` | PASS — 1 test |
| `python3 -m unittest discover -s tests -p test_presentation.py -v` without `WOLF3D_DATA` | PASS — 2 tests, 1 owned-data skip |
| `python3 -m unittest discover -s tests -p test_display.py -v` without `WOLF3D_DATA` | PASS — 4 tests, 2 owned-data skips |
| `python3 -m unittest discover -s tests -p test_presentation.py -v` with owned WL6 data | PASS — 3 tests |
| `python3 -m unittest discover -s tests -p test_display.py -v` with owned WL6 data | PASS — 6 tests |
| Corrective V1–V5 rerun of canvas/composition/presentation/workshop/display/android suites | PASS — 3/1/3/1/6/19 tests |
| The same six suites with `SANITIZE=1`, `ASAN_OPTIONS=detect_leaks=0` | PASS — no ASan/UBSan finding |

E4-specific assertions prove that:

- HUD cells lie inside the panel and the design canvas; each of the final eight cells is checked for label/value separation and artwork containment.
- Canvas alpha is zero immediately outside the panel content and opaque inside it; changing HUD snapshot fields changes the composed layer.
- Missing or invalid snapshots are rejected without drawing; all weapons, face frames and numeric maxima are exercised.
- Weapon width/centre follow every tested viewport and aspect (`WL_HudWeaponWidth()`/`WL_HudWeaponCenterY()`), are clamped to the view width and finish at the viewport bottom.
- Enhanced rendering omits the Classic HUD band while the simulation state and immutable snapshot remain unchanged; HUD-only snapshot changes do not alter the world render target.
- Enhanced gameplay enables and uploads the canvas; Classic high-resolution and Classic original gameplay enable neither.
- Logical presentation remains 640×480/320×240-corrected as appropriate after returning from gameplay.

## Rendered evidence

The production CLI `--level --capture` path captures before preload finishes and produced identical startup frames; it is **not** gameplay evidence. The existing `tests/display_tests.c` `interface` scenario was used instead. It starts a level, calls `TestFinishLoading()`, steps rendered frames, and captures through `VL_Capture()` into `WOLF3D_CAPTURE_DIR`.

```sh
export SDL_SDK=/home/rgibbon/Sync/git/cart/vendor/SDL
export LD_LIBRARY_PATH="$SDL_SDK/build:$LD_LIBRARY_PATH"
SOURCES=$(find src -name '*.c' ! -name 'main.c' | sort)
gcc -std=c11 -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror -g \
  -DWOLF3D_DISPLAY_TEST -Isrc -I"$SDL_SDK/include" tests/display_tests.c \
  $SOURCES "$SDL_SDK/build/libSDL3.a" -pthread -lm \
  -o build/validation/native-presentation/e4-gameplay-captures/display-tests

mkdir -p build/validation/native-presentation/e4-gameplay-captures/{slots,captures}
export SDL_VIDEODRIVER=dummy SDL_RENDER_DRIVER=software SDL_AUDIODRIVER=dummy
export WOLF3D_DATA='/home/rgibbon/.steam/steam/steamapps/common/Wolfenstein 3D/base'
export WOLF3D_CAPTURE_DIR="$PWD/build/validation/native-presentation/e4-gameplay-captures/captures"
./build/validation/native-presentation/e4-gameplay-captures/display-tests \
  "$WOLF3D_DATA" "$PWD/build/validation/native-presentation/e4-gameplay-captures/slots" \
  interface > build/validation/native-presentation/e4-gameplay-captures/interface-owned-capture.log 2>&1
```

The harness command exited 0. Its log contains the expected injected display-failure message and the interface/world-independence pass line. The touch overlay is inactive in this headless harness. Output is under ignored `build/validation/native-presentation/e4-gameplay-captures/`; no proprietary data or generated capture is staged.

| Capture | Rendered state | Output | SHA-256 |
| --- | --- | --- | --- |
| `captures/e4-classic-original.bmp` | Classic interface, original renderer, gameplay after preload | 960×720 | `bf11c2ad0becbc6d7b572e551d47b008eea782cdba1afd0f730cf6eefdb4bc84` |
| `captures/e4-classic-high.bmp` | Classic interface, high-resolution target 1280×720, aspect 16:10, gameplay after preload | 1152×720 | `2e2ca76947fd4103e39264acfc8f6fa91eaff6427d9d71fa0b2d4c2f843d9f27` |
| `captures/e4-enhanced-high.bmp` | Enhanced interface, high-resolution target 1280×720, aspect 16:10, gameplay after preload | 1152×720 | `70fd91a721a6ed87ccba3b59627dc5190b30d83b8e4dd9e3bb62c872bc86fc6e` |

Programmatic BMP checks of the two high-resolution images:

| Region | Classic high | Enhanced high |
| --- | --- | --- |
| World, rows 0–546 (SHA-256 prefix) | `f7a7adbc9a415a64` | `4caa95f62487ac1a` |
| HUD band, rows 547–719 (SHA-256 prefix) | `f51835cecc24ab71` | `19ff571a936ac82b` |
| Panel sample at `(120,560)` | `(65,65,0)` | `(0,0,89)` |

These are structural and capture-state checks, not visual approval. The earlier identical BMPs (`d262315d7f0756cb1e64e3f4c200ecff662eed6ff67484acf97076c0c288960c`) were produced by the invalid preload capture path and are superseded.

The corrective V5 matrix supersedes these three frames for the current Enhanced
geometry: 23 post-preload captures cover Classic/Enhanced menus, all four
weapons, 4:3/16:9 HUD, Workshop hotbar/picker and the Android overlay, with
SHA-256 hashes and previews under ignored
`build/validation/native-presentation/e2e4-visual/`. See
[E2E4_VISUAL_REDESIGN.md](E2E4_VISUAL_REDESIGN.md) and the evidence summary in
`build/validation/e4-visual-correction/`.

## Open gates

- Original owner visual review of HUD legibility, spacing and weapon framing: `FAIL`. Classic preservation remains structurally verified; the corrective result is tracked in `E2E4_VISUAL_REDESIGN.md`.
- Physical Android touch and controller review: `NOT RUN`.
- Full regression, sanitizer, performance and memory evidence: deferred to E6.

## Next milestone

E5 adds resolution-aware Enhanced Workshop panels with fixed 64×64 thumbnails while preserving the Classic Workshop.
