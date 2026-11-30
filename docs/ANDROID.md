# Android port — implementation and validation record

Status: **implementation complete; device gates NOT RUN**. This document is the
entry point for Android-specific build, data, input, lifecycle and test
procedures. Desktop behaviour and the shared engine remain authoritative;
Android is one more SDL3 platform, not a separate game edition.

Baseline: `35067a59977205c7864650e7ecfc2ec35bc4051e`
Branch: `feature/android-port`
Final revision in this record: `b7235c9`

## Scope and boundaries

- One C11 engine, one SDL3 presentation layer, one CART build definition.
- No Raylib, no Vulkan/OpenGL ES renderer, no second build system, no extra
  Java/Kotlin beyond CART-generated `SDLActivity`, no ads/analytics/tracking,
  no new runtime permissions and no commercial Wolfenstein data in the APK/AAB.
- Classic 4:3 and Enhanced widescreen rendering, 70 Hz simulation, original
  menus/HUD, gameplay rules and save format are unchanged.
- All Android-only event and presentation hooks are guarded by `__ANDROID__`.
  Desktop `--data` behaviour is preserved.

## Prerequisites and exact commands

Prerequisites: Android SDK with platform 36 and build-tools, `ANDROID_HOME`,
CART with the SDL3 Gradle/Prefab backend and the official SDL3 AAR, and a CART
fix for SDL3 diag sources on the `../cart` branch `fix/sdl3-android-diag`
(commit `3ec716e`, already applied and rebuilt into `build/tools/cart`).

From the repository root:

```sh
# Desktop build and focused regressions
./build/tools/cart build --profile cart-sdl --verbose
python3 -m unittest discover -s tests -p 'test_controls.py' -v
python3 -m unittest discover -s tests -p 'test_config.py' -v
python3 -m unittest discover -s tests -p 'test_android.py' -v

# Android doctor and debug APK
ANDROID_HOME=/home/rgibbon/Android/Sdk ./build/tools/cart doctor android
ANDROID_HOME=/home/rgibbon/Android/Sdk ./build/tools/cart android build debug
```

The SDL library used by app-level tests needs
`LD_LIBRARY_PATH=/home/rgibbon/Sync/git/cart/vendor/SDL/build`, otherwise
`libSDL3.so.0` is not found when running `build/cart-sdl/linux/wolf3d-revive`.
This is a local runtime path, not a source dependency.

Debug APK: `build/android/app/build/outputs/apk/debug/app-debug.apk`.
Verified metadata (aapt 36): package `com.gibbyte.wolf3drevive`, label
`Wolf3D Revive`, `minSdk 24`, `targetSdk 36`, launchable activity
`org.libsdl.app.SDLActivity`. Archive contains only `lib/arm64-v8a/libSDL3.so`,
`lib/arm64-v8a/libmain.so`, `assets/distribution.toml` and launcher icons —
no WL6 archives.

## Game data acquisition

- `SDLActivity` launches `SDL_main` with no arguments. `main.c` resolves the
  app-private WL6 directory first and never requires CLI arguments on Android.
- SAF multi-file selection uses `SDL_ShowOpenFileDialog` with `SDL_IOFromFile`
  streams. The dialog's return value is deliberately ignored for SDL 3.4/3.5
  compatibility: failure is delivered through the callback with a NULL list.
- Selected documents are copied into the app-private `wl6/` directory under
  canonical uppercase DOS names, so the unchanged directory-based `CA_Startup`
  loader is used on every platform.
- `AndroidData_ValidateDirectory()` requires all eight non-empty WL6 archives
  in one directory. Missing, invalid or empty data produces an actionable
  dialog and leaves the previous installation untouched.
- Saves, configuration and preferences use the same SDL pref/save paths as the
  desktop build; there is no Android-only database or serialization format.

## Virtual input and presentation

- `WL_CONTROLS` exposes a two-source virtual state (`ct_virtual_state`): source
  0 is touch, source 1 is gamepad. A zero deadzone means inactive; axis sign is
  tested explicitly so forward/back and strafe left/right cannot activate
  together. Gameplay reads the same actions as with keyboard or mouse.
- The touch overlay owns finger roles, simultaneous ownership, cancellation,
  safe-area layout and visibility: Automatic (hidden when a controller is
  present), Always Visible and Always Hidden. Settings are stored in the
  existing `[touch]` config section and clamped on load/set.
- Overlay controls are drawn with SDL primitives **after** the original game
  frame and **before** presentation. Menus are never decorated. With the
  overlay hidden, the top-left corner remains the documented recovery hotspot.
- Direct menu taps are hit-tested against the original 320×200 row geometry by
  `WL_MenuSelectRow()` and dispatched through the existing menu key edges. No
  duplicated menu layout or assets are introduced.
- SDL touch events are filtered from synthetic mouse events while fingers are
  down and for a short settling window afterwards.
- The gamepad adapter opens one deterministic active controller, supports
  hotplug, and maps sticks/triggers/buttons to the same CT actions and UI
  pulses. Weapon selection is carried as a separate index from UI bitmasks.

## Lifecycle

`LifecycleWatch` sets suspended/timing-reset flags on background/foreground
events. The main loop pauses audio, clears all virtual input and skips
simulation while suspended; on resume it restarts the 70 Hz schedule so
background time never becomes gameplay time or input. Headless tests push the
same SDL events and verify the flags, timing reset and input clearing.

## Validation and evidence

Evidence logs are kept under `build/validation/android/` (build artefacts, not
source control):

- `full-regression.log` — full owned-data unittest suite, exit status appended.
- `config-tests.log`, `controls-tests.log`, `android-tests.log` — focused runs.
- `desktop-build.log`, `android-debug-build.log` — build output.
- `apk-contents.txt`, `apk-badging.txt` — packaging evidence.

| ID | Gate | State | Evidence / limitation |
| --- | --- | --- | --- |
| A0 | Source audit and desktop baseline | PASS | Baseline `35067a5`; `build/validation/A0/` |
| A1 | CART Android config, AAR, manifest, icons | PASS | `cart.toml`, doctor exit 0, aapt metadata |
| A2 | SAF import and app-private WL6 storage | PARTIAL | Headless validation/name tests PASS; on-device SAF picker NOT RUN |
| A3 | Icon launch without CLI arguments | PARTIAL | `SDL_main`/manifest built and inspected; device launch NOT RUN |
| A4 | Touch overlay, multitouch, cancellation, safe area | PARTIAL | Headless role/visibility/ownership tests PASS; physical touch NOT RUN |
| A5 | Gamepad hotplug and deterministic ownership | PARTIAL | Headless mapping/removal tests PASS; physical Bluetooth/USB NOT RUN |
| A6 | Original menus accessible, visuals byte-equivalent | PARTIAL | Menu-row helper and framebuffer-equivalence test PASS; on-device visual comparison NOT RUN |
| A7 | Background pause, input clear, timing reset | PARTIAL | Headless lifecycle-event test PASS; device lifecycle NOT RUN |
| A8 | Shared saves/config/preferences | PARTIAL | Shared config round-trip PASS; on-device restart NOT RUN |
| A9 | Desktop regression | PARTIAL | `full-regression.log`: 246 tests, `FAILED (failures=1, errors=1)`, exit 1 — byte-for-byte the same two pre-existing A0 failures, no new regressions; focused Android/config/controls suites pass |
| A10 | Debug build and APK contents | PASS | `cart android build debug` exit 0; APK contains no WL6 data |
| A11 | Release APK/AAB signing and store package | NOT RUN | Signing credentials/keystore not verified or provided |
| A12 | Focused headless tests | PASS | `tests/test_android.py` and `[touch]` config tests exit 0 |

Pre-existing baseline failures (unrelated to Android) remain recorded:
`test_menu_selection.MenuSelectionTests.setUpClass` link error for
`WL_LevelExists`/`GameAuthoredLevel`, and
`test_transition_audit.TransitionAuditTests.test_checked_in_inventory_and_document`
stale generated document. Neither was introduced or suppressed by this work.

CART/AGP emits a warning that AGP 8.5.2 was tested up to compileSdk 34 while
this project targets 36. The debug build completes successfully; upgrade of
the generated Gradle plugin is a separate, explicitly approved change.

## Known limitations and handoff

- No authorised physical Android device or emulator was confirmed. All device,
  touch, Bluetooth and human usability gates remain `NOT RUN`.
- No push, merge, publish, storefront release or device installation was
  performed. Release signing and AAB generation require credentials and
  explicit approval.
- The CART SDL3 diag-source fix lives on `../cart` branch
  `fix/sdl3-android-diag`; an Android build without it reintroduces an
  `android_native_app_glue.h` include and an `android_main` definition in
  generated code.
- Next command for a fresh agent:
  `ANDROID_HOME=/home/rgibbon/Android/Sdk ./build/tools/cart android build debug`,
  then install only with explicit owner approval and run
  `python3 -m unittest discover -s tests -p 'test_android.py' -v`.
- Reusable procedures live in [`automation/PLAYBOOK.md`](automation/PLAYBOOK.md);
  validation discipline is in [`validation/TEST_STRATEGY.md`](validation/TEST_STRATEGY.md).
