# Reusable workflow playbook and automation backlog

Status: PROPOSAL / WORKFLOW SPECIFICATION. This file is long-lived operational knowledge for Codex and Gemma, not a replacement for source inspection.

## Rule: solve once, reuse across agents

Whenever a procedure requires repeated investigation, repeated commands or repeated manual validation:
1. Search this playbook, `tools/`, `tests/` and existing Rn.m validation reports first.
2. Identify stable inputs, outputs, preconditions, failure conditions and side effects.
3. Implement/extend a **single canonical script** for recurring deterministic work, with unit or smoke tests. For non-automatable actions, maintain one precise repeatable checklist.
4. Record command, owner, parameters, dependencies, expected exit codes, evidence output and platform limitations here.
5. Invoke that workflow in subsequent milestone acceptance criteria; do not ask another agent to rediscover it.
6. If a task cannot safely be automated, capture why and keep a documented manual gate.

A second occurrence triggers an automation candidate. Tasks with high risk or likely repeated use can be prioritised immediately. Do not add complicated orchestration for a one-off task.

## Canonical automation candidates

| ID | Repeated work | Proposed canonical interface | Planned milestone | Status |
| --- | --- | --- | --- | --- |
| AUTO-01 | Build/smoke environment checks | `tools/doctor.sh` | R0.1/R0.6 | R0.1 PROCEDURE DOCUMENTED; SCRIPT NOT IMPLEMENTED |
| AUTO-02 | Fast headless/unit regressions | `tools/test.sh` | R0.3/R0.6 | IMPLEMENTED (thin wrapper to tools/validation/run.py) |
| AUTO-03 | SDL graphics/display regression | `tools/test.sh --graphics` | R0.4/R0.6 | IMPLEMENTED (R0.4 graphics jobs selected via runner) |
| AUTO-04 | ASan/UBSan test matrix | `SANITIZE=1 tools/test.sh` | R0.5/R0.6 | R0.5 REPRESENTATIVE EVIDENCE RECORDED; WRAPPER NOT IMPLEMENTED |
| AUTO-05 | Revision-based gating and progress/logs | `python3 tools/validation/run.py R0.4` | R0.6 | IMPLEMENTED (milestone selection, logs, JSON summary, bounded timeouts) |
| AUTO-06 | Deterministic capture comparison | `python3 -m unittest discover -s tests -p test_render.py -v` | R0.4 | IMPLEMENTED IN EXISTING RENDER UNITTEST DRIVER |
| AUTO-07 | Content provenance and staged-package enforcement | `python3 tools/validate_distribution.py <command>` | R1.5 | IMPLEMENTED (versioned manifest, default-deny staging verification, notices) |
| AUTO-08 | Map/content fixture validation | `tools/validate_content.py` (interface subject to design) | R2 | NOT IMPLEMENTED |
| AUTO-09 | Workshop round-trip integration | revision-selected test fixture | R6.6 | NOT IMPLEMENTED |
| AUTO-10 | PR evidence/checklist creation | CI/template based on real test metadata | R0.6 | PARTIAL (CI workflow added; real-run confirmation pending) |
| AUTO-11 | Texture/resource dimension inventory | extend future `tools/audit_content.py` with bounded metadata-only inspection | R1/R2 | R0.1 ONE-OFF INVENTORY ONLY; NOT IMPLEMENTED |
| AUTO-12 | Android focused headless contracts | `python3 -m unittest discover -s tests -p test_android.py -v` | Android A12 | IMPLEMENTED (19 contracts in `tests/android_tests.c` + `tests/test_android.py`; includes `WOLF3D_TOUCH_COMPOSITION_TEST`) |
| AUTO-13 | Architecture include/global-state inventory | deterministic reviewed command from the R0.2 procedure below | R0.2/R0.3 | PROCEDURE DOCUMENTED; SCRIPT NOT IMPLEMENTED |

The table is a **backlog**; no script is claimed to exist. Replace speculative names with tested stable commands when each revision delivers.

## Verified R0.1 procedures

These commands were inspected and executed on 22 November 2026. Full results,
limitations and tool versions are in [`docs/milestones/R0/R0.1.md`](../milestones/R0/R0.1.md).
They remain valid low-level commands. R0.6 also provides `tools/test.sh` and `tools/validation/run.py` as the canonical validation surface; see "Verified R0.6 validation command surface".

Prerequisites:

- CART 0.2.0 available as `build/tools/cart` (ignored) or by an explicit path.
- a built SDL3 tree at `../cart/vendor/SDL` for profile `cart-sdl`.
- GCC and Python 3; owned-data checks additionally require a legal external
  WL6 directory supplied through `WOLF3D_DATA` or `--data`.
- no dependency installer or game-data downloader is invoked by these commands.

Configured optimized build:

```sh
./build/tools/cart build --profile cart-sdl --verbose
```

CART's desktop `build` command has no named debug/release mode. The profile
build currently receives CART's `-O0 -g` followed by project `-O2`; GCC applies
the final optimization option. A strict debug compile of the same source set is:

```sh
gcc -std=c11 -O0 -g3 \
  -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror \
  -Isrc -I../cart/vendor/SDL/include \
  src/main.c src/engine/*.c src/platform/*.c \
  ../cart/vendor/SDL/build/libSDL3.a -pthread -lm \
  -o build/wolf3d-revive-debug
```

`cart doctor` does not accept profiles. In the current layout its base check
correctly reports missing ignored `vendor/SDL`; verify the sibling profile
prerequisites explicitly until AUTO-01 is implemented. For a clean-checkout
gate, invoke a known CART executable by absolute path from a detached clean
worktree; do not run `cart clean` in the primary checkout because `build/` also
contains the ignored CART executable.

Finite validation and smoke commands:

```sh
build/cart-sdl/linux/wolf3d-revive --data /absolute/path/to/WL6 --check-assets
build/cart-sdl/linux/wolf3d-revive --data /absolute/path/to/WL6 --check-ui
build/cart-sdl/linux/wolf3d-revive --data /absolute/path/to/WL6 --check-level

SDL_VIDEODRIVER=dummy SDL_RENDER_DRIVER=software SDL_AUDIODRIVER=dummy \
  XDG_DATA_HOME="$PWD/build/validation/smoke-user" \
  build/cart-sdl/linux/wolf3d-revive \
  --data /absolute/path/to/WL6 --level --no-audio --frames 3
```

Existing full regression:

```sh
python3 -m unittest discover -s tests -v
WOLF3D_DATA=/absolute/path/to/WL6 python3 -m unittest discover -s tests -v
```

The first form is redistributable/synthetic coverage. The second enables the
private compatibility checks and must never stage the input data or generated
captures. In R0.1 the owned-data form ran 153 tests with no skips and exit 0.
The suite already exercises both Classic and Enhanced SDL paths, but it does
not replace the planned R0.4 capture/human-review gate or R0.5 sanitizer gate.

## Verified Android procedures

These commands were executed again on 30 November 2026 after the corrective
touch-controller revision on `feature/android-port`. Full gate states,
limitations and evidence paths are in [`docs/ANDROID.md`](../ANDROID.md). The
test/build commands do not install anything on a device; the bounded smoke and
device-capture commands below do.

Prerequisites: `ANDROID_HOME` pointing at an SDK with platform 36/build-tools,
a sibling CART checkout with the SDL3 Android backend and official AAR, and
the CART SDL3 diag-source fix on branch `fix/sdl3-android-diag`, commit
`3ec716eb8a8f6e3371598e89891139affccfbb9e` — the minimum compatible CART
revision. Earlier revisions conflict with the SDLActivity backend. Export
`SDL_SDK=<cart>/vendor/SDL` for the headless C harnesses; app-level unittest
drivers that launch the desktop binary also need
`LD_LIBRARY_PATH="$SDL_SDK/build:$LD_LIBRARY_PATH"` so `libSDL3.so.0` resolves.

```sh
export ANDROID_HOME=/path/to/Android/Sdk
export SDL_SDK=/path/to/cart/vendor/SDL
export PATH="$ANDROID_HOME/platform-tools:$PATH"
export LD_LIBRARY_PATH="$SDL_SDK/build:$LD_LIBRARY_PATH"

./build/tools/cart doctor android                       # environment check
./build/tools/cart build --profile cart-sdl --verbose   # desktop production build
python3 -m unittest discover -s tests -p test_android.py -v
python3 -m unittest discover -s tests -p test_engine.py -v
python3 -m unittest discover -s tests -p test_config.py -v
python3 -m unittest discover -s tests -p test_controls.py -v
python3 -m unittest discover -s tests -p test_menu_selection.py -v
python3 -m unittest discover -s tests -p test_display.py -v
python3 -m unittest discover -s tests -p test_transition_audit.py -v
python3 -m unittest discover -s tests -v                # full applicable regression
SANITIZE=1 python3 -m unittest discover -s tests -p test_android.py -v
python3 scripts/audit_transitions.py --write             # refresh generated inventory
./build/tools/cart android build debug                  # debug APK

# Installed AAR inspection (read-only; see docs/ANDROID.md for the full block)
unzip -p ../cart/vendor/SDL/build-android/SDL3.aar \
  prefab/modules/SDL3-Headers/include/SDL3/SDL_version.h | grep SDL_MINOR_VERSION
unzip -p ../cart/vendor/SDL/build-android/SDL3.aar classes-sources.jar \
  > /tmp/opencode/aar-classes-sources.jar

# Bounded device install/launch smoke (explicit device approval required;
# cart tails logcat, so timeout exit 124 is expected)
timeout -k 10s --signal=INT 60 ./build/tools/cart android run debug
```

Always run the desktop CART build before `test_config.py`: its app-restart
contracts launch `build/cart-sdl/linux/wolf3d-revive`, and a stale binary can
rewrite a freshly generated config without the new keys. This was observed and
corrected during the touch-controller revision.

`test_android.py` compiles all shared sources except `main.c` with strict C11
warnings as errors, `-DWOLF3D_DISPLAY_TEST` for bounded audio/renderer hooks,
`-DWOLF3D_TOUCH_SETTINGS_TEST` for the Android-only settings row and
`-DWOLF3D_TOUCH_COMPOSITION_TEST` so the real overlay composition pass is
compiled into the host suite without enabling Android JNI/lifecycle paths. Its
19 contracts cover virtual input sources and edges, full-width touch ids,
physical-touch suppression, contextual menu/weapon pulses, stable five-role
overlay ids, Classic held-stick turning with a radial dead zone, Modern free-surface swipe turning,
simultaneous move/turn, shared snapshot geometry/hit-testing, complete-layout
validation, safe-area containment, one visibility policy, finger ownership and
cancellation, the `CT_VUSE` rising edge through the original `Cmd_Use()` path,
analogue movement and dominance, layout editor save/cancel/reset/mirror,
style persistence and weapon migration, case-insensitive folder name discovery,
transactional WL6 import, SAF picker configuration, framebuffer isolation,
independent composition before and after a simulated SDL presentation reset,
pause-aware timing, renderer reset and audio pause/resume.
Recorded corrective-revision results in
`build/validation/android/touch-corrective/RESULTS.md`: Android 19/19 OK,
engine 41 OK (1 skipped), config 32 OK (1 skipped), controls 3 OK (1 skipped),
menu selection 1 OK, display 5 OK (2 skipped), transition audit 4 OK, full suite
261 OK (21 skipped), sanitizer 19/19 OK, doctor/desktop/APK/install all exit 0.
Physical style feel, the 15% dead-zone default, owner visual review, controller
hardware and device lifecycle remain `NOT RUN`; see `docs/ANDROID.md`.

The installed SDL 3.4.0 AAR must be inspected when changing dialog code: its
headers declare `SDL_ShowOpenFolderDialog`, but the bundled Java backend only
opens `ACTION_OPEN_DOCUMENT` and has no `ACTION_OPEN_DOCUMENT_TREE`. The native
layer therefore validates SAF tree URIs and falls back to the all-files
multi-picker. Save the read-only evidence described in
[`docs/ANDROID.md`](../ANDROID.md); do not infer tree support from the SDL
source tree or native header alone.

Package verification is read-only and uses the SDK build-tools:

```sh
$ANDROID_HOME/build-tools/36.0.0/aapt dump badging build/android/app/build/outputs/apk/debug/app-debug.apk
unzip -l build/android/app/build/outputs/apk/debug/app-debug.apk
```

Expected: package `com.gibbyte.wolf3drevive`, `minSdk 24`, `targetSdk 36`,
launchable `com.gibbyte.wolf3drevive.Wolf3DActivity`, native libraries only for
`arm64-v8a`, no WL6 archives in `assets/`, and SAF JNI plus `TouchOverlay_Draw`
strings in `libmain.so`. AGP 8.5.2 warns about compileSdk 36; the debug build
still succeeds. Release signing, AAB and any device installation require
explicit owner approval and are never implied by these commands. A bounded
install/launch smoke run passed on an authorised device and logged `Folder
picker unavailable; using multi-file fallback: That operation is not
supported`, confirming the AAR-specific fallback path.

For repeatable virtual-controller screenshots, install the rebuilt APK on an
authorised device with an existing app-private WL6 installation, push a
temporary config variant, then run this sequence as one uninterrupted shell
sequence because the attract loop auto-advances after a few seconds:

```sh
DEV=<authorised-device-id>
OUT=build/validation/android/virtual-controller
APK=build/android/app/build/outputs/apk/debug/app-debug.apk

adb -s "$DEV" install -r "$APK"
adb -s "$DEV" push "$OUT/device-config-classic-25.toml" /data/local/tmp/w3r-config.toml
adb -s "$DEV" shell run-as com.gibbyte.wolf3drevive cp /data/local/tmp/w3r-config.toml files/config.toml
adb -s "$DEV" shell am force-stop com.gibbyte.wolf3drevive
adb -s "$DEV" shell am start -n com.gibbyte.wolf3drevive/.Wolf3DActivity
sleep 8
adb -s "$DEV" shell input keyevent 66
adb -s "$DEV" shell input tap 503 317
adb -s "$DEV" shell input keyevent 20
adb -s "$DEV" shell input keyevent 20
adb -s "$DEV" shell input keyevent 66
for i in 1 2 3 4 5 6; do adb -s "$DEV" shell input keyevent 20; done
adb -s "$DEV" shell input keyevent 66
adb -s "$DEV" exec-out screencap -p > "$OUT/final-menu-with-controls.png"
for i in 1 2 3; do adb -s "$DEV" shell input keyevent 111; done
adb -s "$DEV" shell input tap 503 117
adb -s "$DEV" shell input keyevent 66
adb -s "$DEV" shell input keyevent 66
adb -s "$DEV" exec-out screencap -p > "$OUT/final-gameplay-classic-4-3.png"
# Restore the exact pre-capture state. In the final evidence run no config existed:
adb -s "$DEV" shell run-as com.gibbyte.wolf3drevive rm -f files/config.toml
adb -s "$DEV" shell rm -f /data/local/tmp/w3r-config.toml
```

Use `keyevent 111` for Escape; `keyevent 4` exits the activity. For Enhanced
16:9, push `device-config-enhanced-25.toml` instead and use the same launch and
new-game steps to produce `final-gameplay-enhanced-16-9.png`. Verify each PNG is
the full device size and that the game frame spans the usable output (the
evidence run used 1340x800 and a non-black component spanning x=136..1205,
y=0..799). If a config existed before capture, back it up and restore that
exact file instead of removing it. Interactive SAF selection, owner visual
review, physical multi-touch usability and controller-connected no-overlay
capture remain `PARTIAL`/`NOT RUN` in the checklist in
[`docs/ANDROID.md`](../ANDROID.md).

## Architecture inspection procedure

R0.1 and R0.2 both required the same source-boundary inventory. Until a
reviewed helper exists, use this deterministic, read-only procedure from the
repository root and save its output in the revision evidence directory:

```sh
mkdir -p build/validation/R0.2

{
  git rev-parse HEAD
  find src -type f \( -name '*.c' -o -name '*.h' \) -print | sort
  rg -n '^#include[[:space:]]+[<"]' src
  rg -n '#include[[:space:]]+<SDL3/' src
  ctags -x --kinds-C=v src/engine/*.c src/engine/*.h
  rg -n '\b(gamestate|player|tilemap|actorat|objlist|statobjlist|doorobjlist|spotvis|areabyplayer)\b' src
} > build/validation/R0.2/architecture-inspection.log
```

Replace `R0.2` with the selected revision. `ctags` must be available and its
implementation/version should be noted when output format matters. The scan
finds dependency and global-state candidates; it does not prove call direction
or ownership. Trace startup, shutdown, allocation, mutation and borrowed
pointer lifetime in the implementation before recording an architecture edge.
For Mermaid diagrams, review every arrow against that trace and check code
fences are balanced. Do not infer purity from a function name: R0.2 found
Classic rendering also mutates visibility/activation bookkeeping.

**Automation candidate AUTO-13:** add a small architecture inventory command
after R0.3 establishes test helpers. It should emit sorted direct includes,
SDL include violations outside the approved platform/main allow-list, and a
curated global-state reference inventory. It must not attempt to infer semantic
ownership. Add golden/failure tests and extend this canonical procedure rather
than creating revision-specific scan scripts.

Store repeatable revision evidence under ignored
`build/validation/<revision>/`. Record each command and exit separately; a
successful compile is not a test result. Until R0.6, callers must supply their
own bounded timeout and preserve complete stdout/stderr.

## Verified R0.4 graphics baseline

The synthetic Classic/Enhanced baseline is part of the existing render
unittest driver; no proprietary game data or external image package is needed:

```sh
python3 -m unittest discover -s tests -p test_render.py -v
```

The command compiles the established C render harness, constructs the existing
synthetic archives, generates all canonical indexed captures in a temporary
directory, verifies the archive/manifest capture ID set, checks every archived
capture's dimensions and SHA-256, and then compares candidate dimensions,
metadata, hashes and exact pixels with `tests/fixtures/visual_baselines.json`
and `tests/fixtures/visual_baselines.zip`. Candidate hash equality never skips
archive validation. It exits nonzero on a mismatch, including a missing archive
entry or corrupted archived pixels. Owned-data compatibility cases remain skips
when `WOLF3D_DATA` is absent; the synthetic baseline itself is required and
cannot skip.

To retain palette-correct BMPs and a run manifest for manual inspection:

```sh
WOLF3D_BASELINE_DIR="$PWD/build/validation/R0.4/captures" \
  python3 -m unittest discover -s tests -p test_render.py -v
```

This writes generated `.w3i`, `.bmp` and `manifest.json` files below the ignored
build directory. Review Classic corrected 4:3 at 640x480, letterboxed 1280x720
and non-integer 1001x601; then review Enhanced 4:3, 16:9, 16:10, 21:9, 32:9
and Auto. Check corridor depth and sprites, the three door and pushwall states,
viewport-edge clipping, HUD/weapon placement, black bars and restored display
images. Record the reviewer, platform/backend, date and each result separately;
capture generation is not human approval.

Baseline replacement is a review operation, not a normal validation step.
After an intentional renderer change, set `WOLF3D_UPDATE_BASELINES=1` only in a
reviewed working tree, inspect the resulting manifest/archive diff and retained
BMPs, and run the ordinary command again without that variable. Never update a
baseline merely to make an unexplained failure pass.


## Verified R0.5 sanitizer and performance baseline

R0.5 evidence is recorded in [`docs/milestones/R0/R0.5.md`](../milestones/R0/R0.5.md).
Raw logs are kept under ignored `build/validation/R0.5/logs/`.

### Sanitizer runs (representative synthetic scope)

Prerequisites: GCC with libasan/libubsan (validated with GCC 14.2.0), SDL3
static build at `../cart/vendor/SDL/build/libSDL3.a`, Python 3. Existing test
wrappers add `-fsanitize=address,undefined -fno-omit-frame-pointer` when
`SANITIZE=1`.

Representative bounded commands (run from repository root; capture stdout/stderr
and exit code):

```sh
SANITIZE=1 timeout 1200 python3 -m unittest discover -s tests -p test_engine.py -v
SANITIZE=1 timeout 1200 python3 -m unittest discover -s tests -p test_render.py -v
SANITIZE=1 timeout 1200 python3 -m unittest discover -s tests -p test_classic.py -v
SANITIZE=1 timeout 1200 python3 -m unittest discover -s tests -p test_display.py -v
SANITIZE=1 timeout 1200 python3 -m unittest discover -s tests -p test_presentation.py -v
SANITIZE=1 timeout 1200 python3 -m unittest discover -s tests -p test_save.py -v
SANITIZE=1 timeout 1200 python3 -m unittest discover -s tests -p test_config.py -v
SANITIZE=1 timeout 1200 python3 -m unittest discover -s tests -p test_controls.py -v
SANITIZE=1 timeout 1200 python3 -m unittest discover -s tests -p test_loading.py -v
SANITIZE=1 timeout 1200 python3 -m unittest discover -s tests -p test_audio.py -v
SANITIZE=1 timeout 1200 python3 -m unittest discover -s tests -p test_signon.py -v
SANITIZE=1 timeout 1200 python3 -m unittest discover -s tests -p test_dos_menus.py -v
SANITIZE=1 timeout 1200 python3 -m unittest discover -s tests -p test_dos_ui_reference.py -v
SANITIZE=1 timeout 1200 python3 -m unittest discover -s tests -p test_demo_sync.py -v
```

Coverage caveat: suites compile instrumented C harness binaries when
`SANITIZE=1` is set, but `test_engine.py`, `test_config.py`, and
`test_signon.py` may also invoke the prebuilt `WOLF3D_BINARY` for some cases;
those app subprocesses are not ASan/UBSan-instrumented unless rebuilt with
sanitizers. Do not claim app-subprocess coverage as sanitized.

After runs, scan logs for `AddressSanitizer`, `UndefinedBehaviorSanitizer`,
`LeakSanitizer`, `runtime error:`, and `SUMMARY:`. Any application-owned
finding is A15-blocking until resolved or explicitly documented with owner.

### Synthetic performance baseline

`tests/synthetic_perf_benchmark.c` measures CPU renderer frame-time distributions
for deterministic empty/populated synthetic scenes. With `-DWOLF3D_BENCHMARK`,
it also records SDL `frame_total` (`GameDrawPaused()+VW_UpdateScreen()`) and
separates WL_PROFILE `sdl_convert`/`sdl_upload`/`sdl_present` phases under SDL
dummy/software. Fixed render dimensions are selected with `render_auto=false`
and verified via `VL_DisplayGet()` after `VL_DisplaySet()`.

Reproducible workflow:

```sh
python3 tools/r0_5_synthetic_perf.py --timeout 600
```

The script generates synthetic data via `tests/game_fixtures.py`, compiles
CPU-only and SDL-profile benchmark binaries, runs them, and writes logs/CSV/
summary under `build/validation/R0.5/`. It requires no owned WL6 data and no
network. Do not invent target FPS pass/fail criteria.


## Verified R0.6 validation command surface

Evidence: [`docs/milestones/R0/R0.6.md`](../milestones/R0/R0.6.md). Logs/JSON
under ignored `build/validation/<milestone>/<run-id>/`.

### Commands

```sh
python3 tools/validation/run.py R0.3
python3 tools/validation/run.py R0.4
python3 tools/validation/run.py R0.5
python3 tools/validation/run.py R0.6
python3 tools/validation/run.py all
python3 tools/validation/run.py R0.6 --list
python3 tools/validation/run.py R0.6 --dry-run

tools/test.sh
tools/test.sh --graphics
tools/test.sh --sanitizer
tools/test.sh --performance
tools/test.sh --all
```

### Behaviour

- Each job prints START, timeout, command; ends PASS/FAIL/TIMEOUT/SKIP/NOT RUN
  with exit code and duration.
- Jobs run in new process groups; timeout kills the group (TERM then KILL).
- Mandatory job failure/timeout/NOT RUN causes overall nonzero exit.
- `WOLF3D_UPDATE_BASELINES` is stripped from job environments.
- JSON summary: `build/validation/<milestone>/<run-id>/summary.json` (schema v1).
- CI workflow `.github/workflows/validation.yml` runs R0.6 mandatory synthetic
  tests on push to `docs/revival-roadmap-and-validation` and PRs targeting
  `master`; sanitizer/perf/owned-data/GPU are not default CI gates. CI pass is
  not claimed until a real workflow run confirms it.

## Verified R1.5 distribution gate

`assets/distribution.toml` is the sole distribution-eligibility manifest. It is
not the future R2 runtime resource manifest. The standard-library-only command
surface is:

```sh
python3 tools/validate_distribution.py check
python3 tools/validate_distribution.py inventory
python3 tools/validate_distribution.py notices --profile original-standalone
python3 tools/validate_distribution.py verify \
  --profile original-standalone --root dist/staging
python3 tools/validation/run.py R1.5
```

The `verify` command reads the actual staging tree and is the canonical R8
pre-package guard. It rejects unlisted files, non-approved policy states,
incorrect hashes, symlinks, special files, case-insensitive collisions,
unexpected empty directories and files that change while being checked. It
also requires every staged attributed asset's approved notice file to be
present and to pass its own registered SHA-256. It does not modify the staging
directory. The current profile requires the
reviewed `COPYING` and `third_party/emu8950/LICENSE` notice files. There is no
approved game binary or original art/audio payload yet, so a notice-only tree
can satisfy eligibility policy but is not a functional release.

To add an original asset, first record real provenance and licence evidence,
then add a `pending-review` manifest entry. Approval is a review decision:
change it to `approved`, add its exact SHA-256 and any notice requirements only
after clearance. Reviewed original-asset identifiers currently include
`CC0-1.0`, `CC-BY-4.0`, and `OFL-1.1`; unresolved and proprietary states cannot
grant approval. Never generate blanket approvals from discovered files.

Evidence and full limitations are in
[`docs/milestones/R1/R1.5.md`](../milestones/R1/R1.5.md).

## Live Workshop prototype validation

The experimental live-wall branch provides one focused, asset-free validation
selection. It compiles a C harness against the production engine and exercises
the native edit API, bounded first-person selector, production collision query,
production raycaster, and the viewport HUD overlay's status-bar isolation,
pixel restore and mode-transition cleanup:

```sh
python3 tools/validation/run.py LIVE-WORKSHOP
SANITIZE=1 python3 -m unittest discover -s tests -p test_workshop.py -v
```

The runner writes its ordinary bounded log and JSON summary below
`build/validation/LIVE-WORKSHOP/<run-id>/`. A PASS does not certify interactive
input, crosshair legibility, or a physical Classic/Enhanced presentation. Those
remain a hands-on check with legal external data using:

```sh
build/cart-sdl/linux/wolf3d-revive --data /absolute/path/to/WL6 --level
```

Toggle Workshop with backtick, use configured Fire/left mouse to place, and
configured Use/right mouse to remove. Repeat with high-resolution rendering
disabled and enabled. The exact checklist and current gate states are in
[`docs/experiments/LIVE_WORKSHOP_WALL_PLACEMENT.md`](../experiments/LIVE_WORKSHOP_WALL_PLACEMENT.md).

## Verified shared-presentation workflow (R1–R5)

Final evidence is under ignored `build/validation/shared-presentation/`. Use the
existing render-capture and synthetic-performance workflows; do not add a second
screenshot or benchmark helper. Run from the repository root with the same local
SDL SDK used by the CART build:

```sh
export SDL_SDK=/path/to/cart/vendor/SDL
export LD_LIBRARY_PATH="$SDL_SDK/build:$LD_LIBRARY_PATH"

./build/tools/cart build --profile cart-sdl --verbose
gcc -std=c11 -O0 -g3 -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror \
  -Isrc -I"$SDL_SDK/include" src/main.c src/engine/*.c src/platform/*.c \
  "$SDL_SDK/build/libSDL3.a" -pthread -lm -o build/wolf3d-revive-debug

python3 -m unittest discover -s tests -v
SANITIZE=1 python3 -m unittest discover -s tests -p test_android.py -v
python3 -m unittest discover -s tests -p test_display.py -v

WOLF3D_BASELINE_DIR="$PWD/build/validation/shared-presentation/r5-desktop-captures" \
  python3 -m unittest discover -s tests -p test_render.py -v
python3 tools/r0_5_synthetic_perf.py --timeout 600 \
  --out "$PWD/build/validation/shared-presentation/r5-perf"
```

The final source state is `71d7189`; automated results are 265 OK, 21 skipped
in the full suite, 9 OK/3 skipped in the render suite, and PASS in the
sanitizer subset. Compare `r5-perf/perf-summary.txt` against
`baseline-perf/perf-summary.txt` from R1. Treat deltas as noisy synthetic
software measurements, not FPS or real-device targets.

For the production startup/interface captures, generate synthetic data once,
use isolated `XDG_DATA_HOME` directories with `[display].interface` set to
`classic` and `enhanced`, and run the production binary with `--menu --frames 1
--capture`. The resulting BMPs show the startup indexed base before the frame
loop and are byte-identical; they are not proof of a visible menu-row difference
and must not be labelled as such.

## Verified gameplay capture workflow (E4)

`--level --capture` also captures before preload finishes; it produced identical
startup frames and must not be labelled as gameplay evidence. Capture actual
post-preload gameplay through the existing `tests/display_tests.c` `interface`
scenario instead of adding another screenshot helper. Build that harness with
the same flags as `test_display.py` (excluding `src/main.c`), then run it with
owned WL6 data and `WOLF3D_CAPTURE_DIR`:

```sh
export SDL_SDK=/path/to/cart/vendor/SDL
export LD_LIBRARY_PATH="$SDL_SDK/build:$LD_LIBRARY_PATH"
SOURCES=$(find src -name '*.c' ! -name 'main.c' | sort)
gcc -std=c11 -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror -g \
  -DWOLF3D_DISPLAY_TEST -Isrc -I"$SDL_SDK/include" tests/display_tests.c \
  $SOURCES "$SDL_SDK/build/libSDL3.a" -pthread -lm -o <out>/display-tests
mkdir -p <out>/slots <out>/captures
export SDL_VIDEODRIVER=dummy SDL_RENDER_DRIVER=software SDL_AUDIODRIVER=dummy
export WOLF3D_DATA=/absolute/path/to/owned/WL6
export WOLF3D_CAPTURE_DIR="$PWD/<out>/captures"
<out>/display-tests "$WOLF3D_DATA" "$PWD/<out>/slots" interface
```

The harness names `e4-classic-original.bmp`, `e4-classic-high.bmp` and
`e4-enhanced-high.bmp`, records the actual renderer/target/aspect in its caller,
and exits 0 only after all interface assertions pass. Hashes and region checks
are structural evidence; owner visual review remains a separate gate. See
[`docs/milestones/PRESENTATION/E4_GAMEPLAY_COMPOSITION.md`](../milestones/PRESENTATION/E4_GAMEPLAY_COMPOSITION.md).

### Corrective V1–V5 visual matrix

The corrective presentation evidence uses the same harness with the touch
composition pass compiled in, so the Android overlay can be captured on the
host, and the `visual` scenario instead of `interface`:

```sh
OUT=build/validation/native-presentation/e2e4-visual
gcc -std=c11 -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror -g \
  -DWOLF3D_DISPLAY_TEST -DWOLF3D_TOUCH_COMPOSITION_TEST -Isrc -I"$SDL_SDK/include" \
  tests/display_tests.c $SOURCES "$SDL_SDK/build/libSDL3.a" -pthread -lm \
  -o "$OUT/display-tests-composed"
mkdir -p "$OUT/slots" "$OUT/captures"
WOLF3D_CAPTURE_DIR="$PWD/$OUT/captures" \
  "$OUT/display-tests-composed" "$WOLF3D_DATA" "$PWD/$OUT/slots" visual
```

The `visual` scenario starts a real level, finishes preload, steps rendered
frames and then captures 23 distinct BMPs: Classic and Enhanced main menus,
4:3 and 16:9 Enhanced menus, all four Enhanced weapons, HUD, Workshop
hotbar/picker and Android menu/gameplay overlay compositions. `VL_Capture()`
disables SDL logical presentation only for full-output readback and restores it
afterwards. Generate PNG previews and a hash manifest with Pillow (already used
by the test tooling) rather than committing BMPs. Treat these as structural
evidence; owner visual review is a separate gate. The report and fresh logs are
under ignored `build/validation/e4-visual-correction/`.

Android doctor, debug APK and bounded device smoke follow the existing commands
in the "Verified Android procedures" section. Use `adb install -r` on an
authorised device; never uninstall or clear data. Back up and compare
`files/config.toml` before install, after install and after the run, then retain
logcat and screenshots under `r5-android/`. The final run used device
`136026527d84` and all three config hashes matched. Physical/visual gates stay
`NOT RUN`; see
[`docs/milestones/PRESENTATION/R5_VALIDATION.md`](../milestones/PRESENTATION/R5_VALIDATION.md).

## Required script contract

- Compatible with the target toolchain; avoid unnecessary new dependencies.
- `--help` or documented usage, failure on invalid arguments and missing prerequisites.
- Clear `START`, `PASS`, `FAIL`, `SKIP/NOT RUN` lines and an unmistakable final summary.
- Non-zero exit when any required stage fails; never swallow underlying failures.
- Bounded execution with per-stage timeout and progress markers so a long sanitizer suite cannot silently hang.
- Separate fast CPU tests from optional/required graphics, platform and longer-running jobs.
- Preserve stdout/stderr logs and metadata under `build/validation/<revision>/` (or documented equivalent).
- No network installation, hidden environment mutation or destructive cleanup by default.
- Prefer idempotent operations; if not idempotent, document backups, output overwrite behaviour and recovery.
- Include tests for the script's failure path, timeout, argument parsing and exit propagation.

## Evidence and state handoff

A revision report should contain:

```text
Revision: Rn.m
Status: PASS | FAIL | PARTIAL | NOT RUN
Branch / commit:
Host / OS / compiler / SDL:
Changes:
Commands executed (real, not proposed):
Outputs / exit codes / log paths:
Acceptance matrix:
Performance / captured image evidence:
Open defects and exact reproduction:
Next action and next command:
Reusable procedure added or updated:
```

A failed gate remains failed even if another agent is expected to fix it. Reference logs and PR numbers so the next agent can resume without starting over.

## Revision process template

1. Read `AGENTS.md`, `docs/plan.md` and this playbook.
2. Select the next unclosed Rn.m contract and confirm prerequisites.
3. Check existing scripts before introducing a tool.
4. Make a narrowly scoped change on a branch.
5. Run focused validation then mandated regression; log real results.
6. Improve the shared command/playbook if this work is or will be repeated.
7. Attach acceptance evidence; request review.
8. Resolve review findings and rerun necessary gates before merge.
9. Record next step and current blockers for agent handoff.

## Safety and scope of automation

CI can run checks and post summaries once approved. Automatic fixes, PR merges, deletion of branches, uploads or publishing are distinct opt-in privileges and must not be implied by this plan. Never store credentials, tokens, private artifacts or protected game assets in scripts/logs. Human visual reviews, fresh-player usability, legal licence decisions and release sign-off remain manual gates even if supported by automated evidence.

## Reference

Ironclaw3D `tools/test.sh` and M3/M10 validation reports demonstrate the discipline: actual commands, explicit failures, reproducible captures, metrics and open acceptance gates. Adapt to Wolf3D's existing SDL renderer and fixed-tick semantics rather than copying Ironclaw-specific code.
