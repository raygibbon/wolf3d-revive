# Android port — implementation and validation record

Status: **virtual-controller revision implemented and evidenced on device; headless, build and APK gates complete; physical usability, controller-connected gameplay and release gates NOT RUN**. Android is one more C11/SDL3/CART platform, not a separate game edition. The shared engine, original menus, fonts, colours, artwork, geometry, 70 Hz simulation and save format remain authoritative. Changes remain uncommitted on `feature/android-port`; no push or merge was performed.

Baseline: `35067a59977205c7864650e7ecfc2ec35bc4051e`
Previous final revision: `c59a20a`
Transactional WL6 import revision: `a01b832`
Folder-picker revision: earlier commit on `feature/android-port`
Virtual-controller revision: current uncommitted work on `feature/android-port` (`cedf053 update` plus source/test/doc changes)

## Scope and boundaries

- One C11 engine, one SDL3 presentation layer, one CART build definition.
- No Raylib, Vulkan/OpenGL ES renderer, second build system, extra Java/Kotlin beyond CART-generated SDLActivity, ads, analytics, tracking, new runtime permissions or commercial Wolfenstein data in the APK/AAB.
- Classic 4:3 and Enhanced widescreen rendering are unchanged. Touch controls are SDL primitives drawn in an independent full-output pass after the untouched game frame and before presentation; original menu, HUD and game artwork pixels are never modified.
- The overlay pass temporarily disables logical presentation, draws in output coordinates, then restores the game's authoritative cached presentation state. A host-only `WOLF3D_TOUCH_COMPOSITION_TEST` macro compiles the real composition path into the headless suite without enabling Android JNI/lifecycle code.
- Android-only event and presentation hooks are guarded by `__ANDROID__`; desktop `--data` behaviour is preserved.
- Input policy lives in SDL platform modules; gameplay rules stay in the original engine. The engine never sees SDL headers or finger ids.
- Android touch settings live in the original Control menu and persist through the existing config file. Controller-connected Automatic mode hides the overlay; manual Off keeps a small recovery control.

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

# Bounded device install/launch smoke check (explicit device approval required)
timeout -k 10s --signal=INT 60 ./build/tools/cart android run debug
```

`cart android run debug` tails logcat and does not exit on its own; exit status 124 from the bounded command is expected. It certifies install/launch only, not SAF selection or gameplay.

`test_android.py` compiles all shared `src/**/*.c` except `main.c` with `-std=c11 -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror`, `-DWOLF3D_DISPLAY_TEST` for bounded audio/renderer hooks, `-DWOLF3D_TOUCH_SETTINGS_TEST` for the Android-only settings row, and `-DWOLF3D_TOUCH_COMPOSITION_TEST` so the real overlay composition pass is exercised headlessly. App-level drivers that launch `build/cart-sdl/linux/wolf3d-revive` need the `LD_LIBRARY_PATH` above so `libSDL3.so.0` resolves. These are local runtime paths, not source dependencies.

Debug APK: `build/android/app/build/outputs/apk/debug/app-debug.apk`. Verified with aapt 36: package `com.gibbyte.wolf3drevive`, `minSdk 24`, `targetSdk 36`, launchable `com.gibbyte.wolf3drevive.Wolf3DActivity`. The archive contains ARM64 native libraries (`lib/arm64-v8a/libSDL3.so`, `lib/arm64-v8a/libmain.so`), `assets/distribution.toml` and launcher icons — no WL6 archives or other game data. `libmain.so` contains the SAF tree JNI entry point and `TouchOverlay_Draw`.

Package verification is read-only:

```sh
$ANDROID_HOME/build-tools/36.0.0/aapt dump badging build/android/app/build/outputs/apk/debug/app-debug.apk
unzip -l build/android/app/build/outputs/apk/debug/app-debug.apk
```

AGP 8.5.2 warns that it was tested up to compileSdk 34 while this project targets 36. The debug build succeeds; upgrading generated Gradle is a separate, explicitly approved change.

### Actual AAR verification

The installed AAR at `../cart/vendor/SDL/build-android/SDL3.aar` was inspected, not assumed. Evidence: `build/validation/android/aar-folder-evidence.log`.

- SHA-256: `3e48e41ca2f4dec71813fd3f8822f118f1bbe5ea8b98d0ad909cd1ac31030443`.
- Bundled headers report SDL 3.4.0 and declare `SDL_ShowOpenFolderDialog`.
- Bundled `org/libsdl/app/SDLActivity.java` calls `Intent.ACTION_OPEN_DOCUMENT`, sets `EXTRA_ALLOW_MULTIPLE`, and contains no `ACTION_OPEN_DOCUMENT_TREE`.
- Consequence: folder-dialog support cannot be inferred from the native API alone. The native layer validates the returned URI and falls back to the all-files multi-picker when this AAR returns a document URI.

The source-tree `SDLActivity.java` in the sibling SDL checkout does contain the newer tree action, but it is not the code packaged in this AAR; the AAR evidence above is authoritative for this APK.

## Game data acquisition

- `SDLActivity` launches `SDL_main` with no arguments. `main.c` resolves the app-private WL6 directory first and never requires CLI arguments on Android. Imported data is found automatically on later launches.
- Primary acquisition is one `SDL_ShowOpenFolderDialog` selection, intended for a folder such as `Download/Wolf3D`. All eight required archives are discovered from that one selection without regard to filename case; unrelated files are ignored.
- Android content URIs are never treated as filesystem paths. A folder result must pass `DocumentsContract.isTreeUri`; native JNI then uses `getTreeDocumentId`, `buildChildDocumentsUriUsingTree`, `buildDocumentUriUsingTree` and `ContentResolver.query` to enumerate child documents. Each child content URI is passed to `SDL_IOFromFile`.
- The installed SDL 3.4.0 AAR declares `SDL_ShowOpenFolderDialog` but its bundled `SDLActivity.showFileDialog()` still opens `Intent.ACTION_OPEN_DOCUMENT` for every dialog type and has no `ACTION_OPEN_DOCUMENT_TREE`. If the folder dialog fails or returns a non-tree URI, the app logs the reason and automatically opens the corrected all-files multi-picker as a compatibility fallback. The filter is `{ "All files", "*" }`, never `*.WL6`.
- Selected documents are copied into the app-private `wl6/` directory under canonical uppercase DOS names, so the unchanged directory-based `CA_Startup()` loader is used on every platform.
- The complete eight-file dataset is validated before import: files stage beside `wl6/`, are validated with engine-side `CA_ValidateDirectory()`, then atomically swap into place. Previous data is preserved on validation or I/O failure; interrupted stage/backup states are recoverable.
- Cancelled, incomplete or invalid selections return to the folder picker on Android instead of ending the session, so a different folder can be chosen. No unrestricted storage permission is requested.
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

Evidence logs are kept under `build/validation/android/virtual-controller/` (build artefacts, not source control). `regression-status.txt` contains only final successful states; intermediate failures were corrected, rerun and replaced rather than hidden.

- `test_android.log` — 19 focused Android contracts OK, exit 0. Includes geometry/coordinate/safe-area contracts, touch ownership and dispatch, the `CT_VUSE` engine edge, analogue movement and dominance, the layout editor, contextual menu/weapon pulses, configuration, SAF/storage, lifecycle and a simulated SDL presentation reset during overlay composition.
- `test_engine.log`, `test_config.log`, `test_controls.log`, `test_menu_selection.log`, `test_display.log`, `test_transition_audit.log` — 41 OK (1 skipped), 31 OK (1 skipped), 3 OK (1 skipped), 1 OK, 5 OK (2 skipped) and 4 OK, all exit 0.
- `android-sanitizer.log` — `SANITIZE=1` focused Android suite: 19 OK, exit 0.
- `full-regression.log` — full synthetic unittest suite: 260 OK, 21 skipped, exit 0.
- `desktop-build.log`, `android-doctor.log`, `android-debug-build.log`, `transition-audit.log` — build, environment and generated-inventory output, all exit 0.
- `apk-badging.txt`, `apk-contents.txt`, `apk-verification.txt` — aapt/unzip packaging evidence.
- `final-menu-with-controls.png`, `final-gameplay-classic-4-3.png`, `final-gameplay-enhanced-16-9.png` — authorised-device captures with the temporary 25% touch opacity config. The final reinstall left no `files/config.toml`; the evidence variants were pushed for capture and removed afterwards, preserving app-private `wl6/`. `device-config-classic-25.toml` and `device-config-enhanced-25.toml` record the variants.
- `build/validation/android/aar-folder-evidence.log` remains the installed-AAR evidence from the earlier folder-picker revision.

| ID | Gate | State | Evidence / limitation |
| --- | --- | --- | --- |
| A0 | Source audit and desktop baseline | PASS | Baseline `35067a5`; `build/validation/A0/` |
| A1 | CART Android config, AAR, manifest, icons | PASS | `cart.toml`; doctor exit 0; aapt metadata; minimum CART revision documented above |
| A2 | SAF folder import and app-private WL6 storage | PARTIAL | Headless folder-name discovery, canonical matching, dataset validation and transactional recovery PASS; device log confirms the all-files fallback is reached when this AAR rejects folder dialogs; interactive SAF tree selection NOT RUN |
| A3 | Icon launch without CLI arguments | PARTIAL | Authorised Xiaomi install/launch and menu/gameplay navigation PASS; physical usability and sustained-play acceptance NOT RUN |
| A4 | Touch overlay, multitouch, cancellation, safe area | PARTIAL | Full-width ids, aggregation, suppression, safe-area, contextual symbols and independent composition PASS; screenshots show the overlay in original menu and gameplay frames; physical multi-touch and visual review NOT RUN |
| A5 | Gamepad hotplug and deterministic ownership | PARTIAL | Deadzone, transient resync and mapping contracts PASS; controller-connected gameplay screenshot NOT RUN because no supported gamepad was available |
| A6 | Original menus accessible, visuals byte-equivalent | PARTIAL | Menu-row helper, display navigation and framebuffer-equivalence tests PASS; on-device original Control/touch-settings menu and gameplay screenshots captured; owner visual comparison NOT RUN |
| A7 | Background pause, input clear, timing reset | PARTIAL | Watcher, pause-aware clock, audio and renderer-reset contracts PASS; device background/foreground lifecycle NOT RUN |
| A8 | Shared saves/config/preferences | PARTIAL | Shared config/touch round-trip PASS; on-device evidence configs were used and removed, returning to the no-config state present after reinstall; UI-driven persistence restart check NOT RUN |
| A9 | Desktop regression | PASS | 260 tests, `OK (skipped=21)`, exit 0 in `full-regression.log` |
| A10 | Debug build and APK contents | PASS | `cart doctor android` and `cart android build debug` exit 0; ARM64 libs only; no WL6 data in APK; SAF JNI and `TouchOverlay_Draw` strings present in `libmain.so` |
| A11 | Release APK/AAB signing and store package | NOT RUN | Signing credentials/keystore not verified or provided |
| A12 | Focused headless contracts | PASS | 19 Android tests OK, exit 0; engine 41, config 31, controls 3, menu-selection 1, display 5 and transition 4 suites OK |
| A13 | Focused sanitizer check | PASS | `SANITIZE=1` Android suite: 19 tests OK, exit 0 |

Earlier full-suite failures were corrected rather than suppressed: the menu-selection harness stubs its Workshop neighbours, the transition inventory was regenerated with `scripts/audit_transitions.py --write`, and display navigation was updated for the new controls-menu row. The final diagnostics also fixed the synthetic door index, editor selection after `Reset`, edit-mode finger ownership and digital-only diagonal speed; all impacted suites were rerun. The Enhanced screenshot initially exposed a stale logical-presentation cache after an SDL view reset; the composition pass now restores from the authoritative cache, and the regression test simulates that reset. The final full regression is clean.

## Physical-device evidence — PARTIAL

Authorised device `136026527d84` (Xiaomi `24075RP89G`/`flare`, `1340x800`) was used with the rebuilt debug APK. The app-private WL6 installation was already valid and rediscovered without a picker. Reinstalling the final APK left no `files/config.toml` but preserved `files/wl6/`. Evidence was captured with temporary config variants in `build/validation/android/virtual-controller/`: opacity 25, Classic original renderer, and Enhanced `high_resolution`/`1280x720`/`16:9`. Each pushed config and the temporary `/data/local/tmp/w3r-config.toml` were removed after capture, leaving the same no-config state found after reinstall.

Device navigation that produced valid frames, run as one uninterrupted shell sequence because the attract loop auto-advances after a few seconds:

```sh
adb shell am force-stop com.gibbyte.wolf3drevive
adb shell am start -n com.gibbyte.wolf3drevive/.Wolf3DActivity
sleep 8
adb shell input keyevent 66                 # leave title: Enter
adb shell input tap 503 317                 # Control row
adb shell input keyevent 20; adb shell input keyevent 20
adb shell input keyevent 66                 # Customize controls
for i in 1 2 3 4 5 6; do adb shell input keyevent 20; done
adb shell input keyevent 66                 # Touch overlay settings
adb exec-out screencap -p > final-menu-with-controls.png
for i in 1 2 3; do adb shell input keyevent 111; done  # Escape, not BACK
adb shell input tap 503 117                 # New Game
adb shell input keyevent 66                 # episode
adb shell input keyevent 66                 # difficulty
adb exec-out screencap -p > final-gameplay-classic-4-3.png
```

Use `keyevent 111` for Escape. Android `keyevent 4` exits the activity in this build. The Enhanced capture used the same launch/menu steps after pushing `device-config-enhanced-25.toml`.

| Gate | Device evidence | State |
| --- | --- | --- |
| Menu with controls | `final-menu-with-controls.png` shows the original Control/touch-settings menu with the circular overlay visible | PARTIAL — captured; owner visual comparison not performed in this session |
| Classic 4:3 gameplay | `final-gameplay-classic-4-3.png` shows full-screen original gameplay with the overlay | PARTIAL — captured; physical play not performed |
| Enhanced 16:9 gameplay | `final-gameplay-enhanced-16-9.png` shows full-screen Enhanced gameplay with the overlay after the presentation-cache fix | PARTIAL — captured; physical play not performed |
| Controller-connected gameplay, no overlay | No supported Bluetooth/USB gamepad was available | NOT RUN |
| Multi-finger move/turn/fire/use, weapon cycling, pause | Native contracts PASS; no physical finger injection was used | NOT RUN |
| Background/foreground lifecycle on device | Native contracts PASS | NOT RUN |

## Remaining manual acceptance

The remaining procedure requires owner review and, for controller gates, supported hardware. No game data is added to the repository or APK.

1. Visually review the three captured PNGs for control placement, opacity, symbol clarity and safe-area containment on this device.
2. Exercise move/turn/fire/use/run and weapon cycling with several simultaneous fingers; cancel one touch, hide/show the overlay, and verify taps select original menu rows without altering menu pixels.
3. Connect and remove a Bluetooth/USB controller; capture gameplay with no overlay and verify automatic hand-off, deterministic ownership and shoulder weapon cycling.
4. Background the app during gameplay, wait beyond a menu/fade deadline, then foreground it. Verify audio silence while hidden, no queued input on resume, no time jump, and renderer recovery after a context reset.
5. Change touch settings through the original Control menu, restart the app, and confirm configuration and saves survive.
6. Repeat interactive SAF folder selection with legally owned WL6 data if the earlier fallback-only device check must be re-certified.
7. Record a per-gate PASS/FAIL record. Do not infer physical usability from headless or screenshot evidence. Uninstall only with owner approval.

## Known limitations and handoff

- The virtual-controller revision is implemented, built, installed and screenshotted on one authorised device. Physical usability, owner visual review, controller hardware and device lifecycle remain `PARTIAL`/`NOT RUN`.
- The installed SDL 3.4.0 AAR has no `ACTION_OPEN_DOCUMENT_TREE` and rejects the folder dialog on the tested device. Tree URI validation and the all-files multi-picker fallback are implemented, source-verified and observed on-device; the real SAF tree path still needs the on-device check above.
- No push, merge, publish, storefront release, remote mutation or release signing was performed. Release signing and AAB generation require credentials and explicit approval.
- The CART SDL3 diag-source fix is required at commit `3ec716e`; without it, generated Android sources conflict with SDLActivity.
- Unfinished checks: item 1–7 in the remaining manual acceptance list, controller-connected screenshot and all of A11.
- Reusable procedures live in [`automation/PLAYBOOK.md`](automation/PLAYBOOK.md); validation discipline is in [`validation/TEST_STRATEGY.md`](validation/TEST_STRATEGY.md).
