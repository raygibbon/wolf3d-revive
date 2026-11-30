# Android port — implementation and validation record

Status: **implementation and all applicable automated gates complete; physical-device and release gates NOT RUN**. Android is one more C11/SDL3/CART platform, not a separate game edition. The shared engine, original menus, fonts, colours, artwork, geometry, 70 Hz simulation and save format remain authoritative.

Baseline: `35067a59977205c7864650e7ecfc2ec35bc4051e`
Previous final revision: `c59a20a`
Transactional WL6 import revision: `a01b832`
Final corrective revision: current `HEAD` of `feature/android-port` (record the SHA in the revision handoff)

## Scope and boundaries

- One C11 engine, one SDL3 presentation layer, one CART build definition.
- No Raylib, Vulkan/OpenGL ES renderer, second build system, extra Java/Kotlin beyond CART-generated SDLActivity, ads, analytics, tracking, new runtime permissions or commercial Wolfenstein data in the APK/AAB.
- Classic 4:3 and Enhanced widescreen rendering are unchanged. Touch controls are SDL primitives drawn after the untouched game frame and before presentation; menus are never decorated.
- Android-only event and presentation hooks are guarded by `__ANDROID__`; desktop `--data` behaviour is preserved.
- Input policy lives in SDL platform modules; gameplay rules stay in the original engine. The engine never sees SDL headers or finger ids.

## Prerequisites and exact commands

Use an Android SDK with platform 36/build-tools, a sibling CART checkout with the SDL3 Gradle/Prefab backend and official SDL3 AAR, and GCC/Python 3. No dependency installer or game-data downloader is invoked.

**Minimum compatible CART revision:** CART 0.2.0 plus branch `fix/sdl3-android-diag`, commit `3ec716eb8a8f6e3371598e89891139affccfbb9e`. Earlier revisions generate SDL3 Android diagnostic sources that include `android_native_app_glue.h` and define `android_main`, which conflicts with the SDLActivity backend. The checked tool at `build/tools/cart` was rebuilt from this commit. The same checkout supplies the local desktop SDL SDK and Android AAR referenced by `cart.toml`.

From the repository root:

```sh
export ANDROID_HOME=/path/to/Android/Sdk
export SDL_SDK=/path/to/cart/vendor/SDL
export LD_LIBRARY_PATH="$SDL_SDK/build:$LD_LIBRARY_PATH"

# Desktop production build
./build/tools/cart build --profile cart-sdl --verbose

# Focused contracts
python3 -m unittest discover -s tests -p 'test_android.py' -v
python3 -m unittest discover -s tests -p 'test_engine.py' -v
python3 -m unittest discover -s tests -p 'test_config.py' -v
python3 -m unittest discover -s tests -p 'test_controls.py' -v
python3 -m unittest discover -s tests -p 'test_menu_selection.py' -v
python3 -m unittest discover -s tests -p 'test_display.py' -v
python3 -m unittest discover -s tests -p 'test_transition_audit.py' -v

# Full applicable synthetic regression
python3 -m unittest discover -s tests -v

# Focused safety check
SANITIZE=1 python3 -m unittest discover -s tests -p 'test_android.py' -v

# Android doctor and debug APK (no install)
./build/tools/cart doctor android
./build/tools/cart android build debug
```

`test_android.py` compiles all shared `src/**/*.c` except `main.c` with `-std=c11 -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror` and `-DWOLF3D_DISPLAY_TEST` for bounded audio/renderer test hooks. App-level drivers that launch `build/cart-sdl/linux/wolf3d-revive` need the `LD_LIBRARY_PATH` above so `libSDL3.so.0` resolves. These are local runtime paths, not source dependencies.

Debug APK: `build/android/app/build/outputs/apk/debug/app-debug.apk`. Verified with aapt 36: package `com.gibbyte.wolf3drevive`, label `Wolf3D Revive`, `minSdk 24`, `targetSdk 36`, launchable activity `org.libsdl.app.SDLActivity`. The archive contains ARM64 native libraries (`lib/arm64-v8a/libSDL3.so`, `lib/arm64-v8a/libmain.so`), `assets/distribution.toml` and launcher icons — no WL6 archives or other game data.

Package verification is read-only:

```sh
$ANDROID_HOME/build-tools/36.0.0/aapt dump badging build/android/app/build/outputs/apk/debug/app-debug.apk
unzip -l build/android/app/build/outputs/apk/debug/app-debug.apk
```

AGP 8.5.2 warns that it was tested up to compileSdk 34 while this project targets 36. The debug build succeeds; upgrading generated Gradle is a separate, explicitly approved change.

## Game data acquisition

- `SDLActivity` launches `SDL_main` with no arguments. `main.c` resolves the app-private WL6 directory first and never requires CLI arguments on Android.
- SAF multi-file selection uses `SDL_ShowOpenFileDialog` with `SDL_IOFromFile` streams. The dialog return value is deliberately ignored for SDL 3.4/3.5 compatibility: failure is delivered through the callback with a NULL list.
- Selected documents are copied into the app-private `wl6/` directory under canonical uppercase DOS names, so the unchanged directory-based `CA_Startup()` loader is used on every platform.
- Import is transactional: files stage beside `wl6/`, are validated with engine-side `CA_ValidateDirectory()`, then atomically swap into place. Previous data is preserved on validation or I/O failure; interrupted stage/backup states are recoverable.
- Saves, configuration and preferences use the same SDL pref/save paths as the desktop build. No Android-only database or serialization format exists.

## Corrected input and presentation contracts

- `WL_CONTROLS` exposes two virtual sources: touch and gamepad. Relative turn is additive in `CT_VirtualSet()` so several presentation pumps cannot overwrite an undrained delta before the next 70 Hz consumer.
- Physical touch liveness is tracked independently of overlay ownership in `touch_tracker.c`, with full-width ids and a short post-release settling window. Synthetic mouse events are suppressed from physical touches without suppressing real mouse input indefinitely.
- The overlay aggregates multiple fingers on one control, clears held roles on visibility transitions, tracks full-width SDL finger ids without narrowing them, and consumes taps once. Overlay settings are engine-owned `touch_config` values edited by the original controls menu (“Touch overlay” row) and persisted by the existing configuration save path; no config-file access occurs from the menu layer.
- Gamepad turn uses a calibrated deadzone (`CONTROLLER_TURN_DEADZONE`), shoulder buttons emit weapon-cycle edges, transient state is resynced on active-pad changes, and UI/weapon edges are consumed once.
- UI pulses are context aware: confirmations consume only Y/N; normal menus consume Enter/Escape; gameplay uses `CT_MENU`. Neither stale Enter nor stale Escape can leak across a screen change.
- Weapon cycling is resolved in gameplay-side `CheckWeaponChange()`/`WL_WeaponCycle()` using `gamestate.ammo`, `chosenweapon` and `bestweapon`; platform layers only emit cycle requests.
- Direct menu taps are hit-tested against original 320×200 row geometry with `WL_MenuSelectRow()`. No duplicated menu layout or assets are introduced.

## Corrected lifecycle contracts

- An SDL event watcher owns input clearing because SDL may block the native thread during pause. Foreground resync also refreshes controller and focus state.
- Simulation and engine deadlines use a pause-aware clock (`VL_GetTicksNS()`/`VL_GetTicks70()`). Background time cannot expire menus, fades or absolute deadlines; foreground resumes without a time jump.
- Audio is paused while backgrounded. Resume clears queued PCM, resynchronises the synthesis generation and shuts audio down cleanly if clear/resume fails.
- Renderer target-reset and device-reset events recreate GPU objects lazily; the next `VW_UpdateScreen()` recreates and re-uploads the preserved DOS frame. Device-lost is reported as a terminal presentation error rather than silently continuing.

Headless tests push the same SDL events and verify these contracts. They do **not** certify a physical device.

## Validation and evidence

Evidence logs are kept under `build/validation/android/` (build artefacts, not source control):

- `full-regression-final.log` — full synthetic unittest suite, exit status appended.
- `android-sanitizer-final.log` — focused ASan/UBSan Android run, exit status appended.
- `android-tests.log`, `config-tests.log`, `controls-tests.log` — focused earlier runs.
- `desktop-build.log`, `android-debug-build-final.log` — build output.
- `apk-contents-final.txt`, `apk-badging-final.txt`, `apk-verification-final.txt` — packaging evidence.
- `android-doctor-final.log` — environment check.

| ID | Gate | State | Evidence / limitation |
| --- | --- | --- | --- |
| A0 | Source audit and desktop baseline | PASS | Baseline `35067a5`; `build/validation/A0/` |
| A1 | CART Android config, AAR, manifest, icons | PASS | `cart.toml`; doctor exit 0; aapt metadata; minimum CART revision documented above |
| A2 | SAF import and app-private WL6 storage | PARTIAL | Headless validation, canonical names and transactional recovery PASS; on-device SAF picker NOT RUN |
| A3 | Icon launch without CLI arguments | PARTIAL | `SDL_main`/manifest built and inspected; device launch NOT RUN |
| A4 | Touch overlay, multitouch, cancellation, safe area | PARTIAL | Full-width ids, aggregation, suppression and visibility contracts PASS; physical touch NOT RUN |
| A5 | Gamepad hotplug and deterministic ownership | PARTIAL | Deadzone, transient resync and mapping contracts PASS; physical Bluetooth/USB NOT RUN |
| A6 | Original menus accessible, visuals byte-equivalent | PARTIAL | Menu-row helper, display navigation and framebuffer-equivalence tests PASS; on-device visual comparison NOT RUN |
| A7 | Background pause, input clear, timing reset | PARTIAL | Watcher, pause-aware clock, audio and renderer-reset contracts PASS; device lifecycle NOT RUN |
| A8 | Shared saves/config/preferences | PARTIAL | Shared config/touch round-trip PASS; on-device restart NOT RUN |
| A9 | Desktop regression | PASS | 253 tests, `OK (skipped=21)`, exit 0 in `full-regression-final.log` |
| A10 | Debug build and APK contents | PASS | `cart doctor android` and `cart android build debug` exit 0; ARM64 libs only; no WL6 data in APK |
| A11 | Release APK/AAB signing and store package | NOT RUN | Signing credentials/keystore not verified or provided |
| A12 | Focused headless contracts | PASS | 12 Android tests OK, exit 0; config, engine, controls, menu-selection, display and transition suites OK |
| A13 | Focused sanitizer check | PASS | `SANITIZE=1` Android suite: 12 tests OK, exit 0 |

The earlier full-suite failures were corrected rather than suppressed: the menu-selection harness now stubs its Workshop neighbours, the transition inventory was regenerated with `scripts/audit_transitions.py --write`, and display navigation was updated for the new controls-menu row. All three focused suites pass, and the final full regression is clean.

## Physical-device acceptance procedure — NOT RUN

This procedure is recorded for an authorised device or emulator. It requires explicit install approval and legally owned WL6 data supplied through the on-device SAF picker; no game data is added to the repository or APK.

1. Confirm the device is authorised, record model/OS, and run `adb devices`.
2. With approval, install the freshly built debug APK: `adb install -r build/android/app/build/outputs/apk/debug/app-debug.apk`.
3. Launch `com.gibbyte.wolf3drevive`, complete the SAF multi-file selection, and verify eight canonical WL6 files appear in app-private storage. Interrupt a second import and confirm the previous installation remains playable.
4. Exercise move/turn/fire/use/run and weapon cycling with several simultaneous fingers; cancel one touch, hide/show the overlay, and verify taps select original menu rows without altering menu pixels.
5. Connect and remove a Bluetooth/USB controller; verify automatic overlay hiding, deterministic ownership and shoulder weapon cycling.
6. Background the app during gameplay, wait beyond a menu/fade deadline, then foreground it. Verify audio silence while hidden, no queued input on resume, no time jump, and renderer recovery after a context reset.
7. Change touch visibility and existing settings, restart the app, and confirm configuration and saves survive.
8. Capture `adb logcat`, screenshots and a per-gate PASS/FAIL record. Record failures honestly; do not infer a pass from launch alone. Uninstall only with owner approval.

## Known limitations and handoff

- No authorised physical Android device or emulator was confirmed. Device launch, touch, Bluetooth, lifecycle and human usability gates remain `PARTIAL`/`NOT RUN` as shown above.
- No push, merge, publish, storefront release or device installation was performed. Release signing and AAB generation require credentials and explicit approval.
- The CART SDL3 diag-source fix is required at commit `3ec716e`; without it, generated Android sources conflict with SDLActivity.
- Unfinished checks: A2–A8 physical-device portions and all of A11.
- Reusable procedures live in [`automation/PLAYBOOK.md`](automation/PLAYBOOK.md); validation discipline is in [`validation/TEST_STRATEGY.md`](validation/TEST_STRATEGY.md).
