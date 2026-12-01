# Android port — implementation and validation record

Status: **corrective touch-controller revision and shared presentation revision R1–R5 implemented and committed on `feature/android-port`; headless, sanitizer, desktop build, APK, install and bounded device-smoke gates complete; physical control feel, owner visual review, controller-connected gameplay, device lifecycle, interactive SAF re-certification and release gates NOT RUN**. Android is one more C11/SDL3/CART platform, not a separate game edition. The shared engine, original menus, fonts, colours, artwork, geometry, 70 Hz simulation and save format remain authoritative. No push or merge was performed.

Historical corrective touch baseline: `853090f`.
Shared presentation baseline: `34f59bf`.
Final source commit: `71d7189` (R4); final evidence/documentation commits: `6e2dd69` and `7612a6d` (R5).

## Scope and boundaries

- One C11 engine, one SDL3 presentation layer, one CART build definition.
- No Raylib, Vulkan/OpenGL ES renderer, second build system, extra Java/Kotlin beyond CART-generated SDLActivity, ads, analytics, tracking, new runtime permissions or commercial Wolfenstein data in the APK/AAB.
- Classic 4:3 and Enhanced widescreen rendering are unchanged. Touch controls are SDL primitives drawn in an independent full-output pass after the untouched game frame and before presentation; original menu, HUD and game artwork pixels are never modified.
- The overlay pass temporarily disables logical presentation, draws in output coordinates, then restores the game's authoritative cached presentation state. A host-only `WOLF3D_TOUCH_COMPOSITION_TEST` macro compiles the real composition path into the headless suite without enabling Android JNI/lifecycle code.
- Android-only event and presentation hooks are guarded by `__ANDROID__`; desktop `--data` behaviour is preserved.
- Input policy lives in SDL platform modules; gameplay rules stay in the original engine. The engine never sees SDL headers or finger ids.
- Android touch settings live in the original Control menu and persist through the existing config file. The 10-row page is Touch Overlay, Control Style, Edit Touch Layout, Opacity, Control Scale, Turn Sensitivity, Joystick Dead Zone, Invert Turning, Reset Touch Layout and Back. Touch style is independent of the desktop keyboard preset and physical gamepad mappings. Controller-connected Automatic mode hides the overlay; manual Off keeps a small recovery control.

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

- `WL_CONTROLS` exposes two virtual sources: touch and gamepad. Relative turn is additive in `CT_VirtualSet()` so several presentation pumps cannot overwrite an undrained delta before the next 70 Hz consumer. Held analogue turn is stored separately as `turn_rate`, converted to counts by `CT_VirtualTurnCounts()` once per `GameStep()` with a carried fraction; a fast presentation pump cannot multiply turn speed.
- Classic touch style uses the stick's vertical axis for movement and its horizontal axis for a proportional turn rate. Diagonals move and turn together; the stick never strafes and never produces a relative swipe. Modern style keeps the stick as move/strafe and turns only from a swipe that starts on unoccupied gameplay surface. A radial dead zone, sensitivity and invert setting apply to both styles.
- The overlay has exactly five roles: Move, Fire, Use, Weapon and Pause/Menu. One Weapon control cycles forward through the original weapon rules. Legacy `weapon_next_*` position migrates first, `weapon_prev_*` only when Next was absent; explicit `weapon_*` keys always win. Legacy keys are removed on the next configuration save without a schema bump.
- All roles are drawn and hit-tested from the same explicit `touch_config` snapshot. Geometry calls have no `LoadConfig()` side effect, so candidate editor positions survive validation. One `ControlAvailable()` policy is shared by rendering and picking: hidden or unavailable controls do not consume touches. Ownership is fixed at press time, retained until release/cancellation, and priority is visible controls, other legitimate interactive game UI, then unoccupied gameplay surface.
- All five controls stay visible and reachable while editing. `TouchOverlay_LayoutValid()` validates the complete set after resize, global scale, per-control scale, mirror, load and safe-area change. An invalid snapshot falls back to canonical geometry and then `size=100`; tuning, visibility and style are retained. The neutral thumb is not permanently active and every joystick uses the same thin translucent ring, movable thumb, light fill, subtle outline and pressed feedback.
- Menus use the same joystick with movement thresholds, initial repeat delay and repeat rate; Fire confirms, Use backs/cancels, Weapon is inactive, and Pause opens the original `CT_MENU`. No turning arrows, hints or rectangular swipe regions remain.
- Physical touch liveness is tracked independently of overlay ownership in `touch_tracker.c`, with full-width ids and a short post-release settling window. Synthetic mouse events are suppressed from physical touches without suppressing real mouse input indefinitely. The overlay aggregates multiple fingers on one control, clears held roles on visibility/style transitions, tracks full-width SDL finger ids without narrowing them, and consumes taps once.
- Gamepad turn uses a calibrated deadzone (`CONTROLLER_TURN_DEADZONE`), shoulder buttons emit weapon-cycle edges, transient state is resynced on active-pad changes, and UI/weapon edges are consumed once. Gamepad D-pad directions remain explicit digital flags and are unaffected by touch style.
- UI pulses are context aware: confirmations consume only Y/N; normal menus consume Enter/Escape; gameplay uses `CT_MENU`. Neither stale Enter nor stale Escape can leak across a screen change.
- Weapon cycling is resolved in gameplay-side `CheckWeaponChange()`/`WL_WeaponCycle()` using `gamestate.ammo`, `chosenweapon` and `bestweapon`; platform layers only emit cycle requests.
- Direct menu taps pass through SDL's window→logical step and the shared
  `W3R_UiLogicalToLegacy()` transform into original 320×200 coordinates. Row
  selection and out-of-bounds rejection use `WL_MainMenuHitTest()`,
  `WL_MenuContentRect()` and `WL_MenuContentContains()` from the same engine
  geometry that draws the menus. No duplicated Android menu layout or assets
  are introduced; confirmation pages keep their original left/right decision.

## Shared presentation contracts (R1–R5)

Android and desktop use the same SDL3 presentation and menu code. The optional
Interface setting selects Classic (original 320×200 framebuffer, 320×240
corrected presentation) or Enhanced (shared 640×400 indexed design canvas,
640×480 corrected 4:3 logical presentation). The Enhanced world renderer's
640×480, 1280×720, 1920×1080 and Auto targets remain independent of this
setting. Original artwork stays nearest-neighbour scaled; the R2–R3 reports
list which composition elements are drawn directly on the higher-resolution
canvas and which assets remain pixel-scaled.

Menu drawing and all input sources share one authoritative geometry. Keyboard,
mouse, physical gamepad, Android virtual joystick and direct taps converge on
original key edges and 320×200 menu coordinates; touches outside actual menu
content do not select arbitrary rows. The touch overlay is still composed after
the shared game/menu frame in full-output coordinates and is never scaled with
the 2D canvas. Saved touch layouts, package identity, signing inputs, WL6
import data, saves and display preferences were not changed by this revision.

The corrective V1–V5 Enhanced presentation ([E2E4_VISUAL_REDESIGN.md](milestones/PRESENTATION/E2E4_VISUAL_REDESIGN.md))
uses the same Android paths: native 640×400 main menu, compact blue HUD, viewport
anchored weapon and native Workshop composition all render through the shared
canvas and 4:3 fit. While Workshop is active, Android sets
`TouchOverlay_SetTapPassthrough()` so taps outside the controls reach the design
space hotbar/picker without switching into menu mode; gameplay controls remain
available. The overlay itself is still drawn after the game frame in
physical/safe-area coordinates.

Evidence is in `build/validation/shared-presentation/` (ignored build
artefacts). The final authorised-device smoke ran `adb install -r` without
uninstall or data clear; all three app-private `config.toml` copies have SHA-256
`251ae69467f499316cfb57ff2ab79cd1c0432832a86954a45002897d4d93784d`. Seven
1340×800 captures (`state-00-launch.png` through `state-06-back.png`) are owner
review evidence only. The final synthetic regression is 265 OK, 21 skipped;
focused display and Android suites, sanitizer subset, desktop builds, render
captures, benchmark comparison and debug APK build passed. See
[`docs/milestones/PRESENTATION/R5_VALIDATION.md`](milestones/PRESENTATION/R5_VALIDATION.md)
for the gate matrix and limitations.

## Corrected lifecycle contracts

- An SDL event watcher owns input clearing because SDL may block the native thread during pause. Foreground resync also refreshes controller and focus state.
- Simulation and engine deadlines use a pause-aware clock (`VL_GetTicksNS()`/`VL_GetTicks70()`). Background time cannot expire menus, fades or absolute deadlines; foreground resumes without a time jump.
- Audio is paused while backgrounded. Resume clears queued PCM, resynchronises the synthesis generation and shuts audio down cleanly if clear/resume fails.
- Renderer target-reset and device-reset events recreate GPU objects lazily; the next `VW_UpdateScreen()` recreates and re-uploads the preserved DOS frame. Device-lost is reported as a terminal presentation error rather than silently continuing.

Headless tests push the same SDL events and verify these contracts. They do **not** certify a physical device.

## Validation and evidence

Evidence for this corrective revision is under `build/validation/android/touch-corrective/` (build artefacts, not source control). `RESULTS.md` summarises every command, exit status and gate. Intermediate failures were corrected, rerun and replaced rather than hidden. Earlier evidence remains under `build/validation/android/virtual-controller/` and `build/validation/android/aar-folder-evidence.log`.

- `test_android.log` — 19 focused Android contracts OK, exit 0. It covers Classic held-stick turn, Modern free-surface swipe, simultaneous move/turn, five-control hit-testing, full-width touch ids, physical-touch suppression, contextual menu/weapon pulses, the `CT_VUSE` engine edge, layout validation/migration, configuration, SAF/storage, lifecycle and independent composition.
- `test_engine.log`, `test_config.log`, `test_controls.log`, `test_menu_selection.log`, `test_display.log`, `test_transition_audit.log` — 41 OK (1 skipped), 32 OK (1 skipped), 3 OK (1 skipped), 1 OK, 5 OK (2 skipped) and 4 OK, all exit 0.
- `sanitizer-android.log` — `SANITIZE=1` focused Android suite: 19 OK, exit 0, no ASan/UBSan finding.
- `full-regression.log` — full synthetic unittest suite: 261 OK, 21 skipped, exit 0.
- `desktop-build.log`, `doctor.log`, `apk-build.log` — strict C11 desktop build, Android environment check and debug APK build, all exit 0.
- `apk-badging.txt`, `apk-contents.txt` — aapt/unzip packaging evidence: unchanged package identity, ARM64-only native libraries and no WL6 data in assets.
- `device-install.log` and three byte-identical `on-device-config-*.toml` copies — reinstall with `adb install -r`, no uninstall, no data clear, no configuration mutation.
- `state-00-launch.png` through `state-06-back.png`, `device-interaction-evidence.txt`, `device-launch-logcat.txt` — bounded authorised-device launch/input smoke. Captures were produced but not visually reviewed by the model; they are evidence for owner review, not a usability pass.
- Earlier `final-menu-with-controls.png`, `final-gameplay-classic-4-3.png` and `final-gameplay-enhanced-16-9.png` remain in the previous evidence directory as historical captures from the pre-corrective revision.

| ID | Gate | State | Evidence / limitation |
| --- | --- | --- | --- |
| A0 | Source audit and baseline | PASS | Baseline `853090f`; source review confirmed all corrected defects |
| A1 | CART Android config, AAR, manifest, icons | PASS | `cart.toml`; doctor exit 0; aapt metadata; minimum CART revision documented above |
| A2 | SAF folder import and app-private WL6 storage | PARTIAL | Headless folder-name discovery, canonical matching, dataset validation and transactional recovery PASS; prior all-files fallback observed on device; interactive SAF tree selection NOT RUN |
| A3 | Icon launch without CLI arguments | PARTIAL | Rebuilt APK installed and launched on authorised Xiaomi device; bounded input smoke PASS; physical usability and sustained-play acceptance NOT RUN |
| A4 | Touch overlay, Classic/Modern styles, safe area | PARTIAL | Five roles, held/swipe separation, uniform rendering, ownership and safe-area contracts PASS; 15% dead-zone default and physical multi-finger feel NOT RUN |
| A5 | Gamepad hotplug and deterministic ownership | PARTIAL | Deadzone, transient resync and mapping contracts PASS; controller-connected gameplay NOT RUN because no supported gamepad was available |
| A6 | Original menus accessible, visuals byte-equivalent | PARTIAL | Menu-row, display navigation and framebuffer-equivalence tests PASS; corrected device captures await owner visual comparison |
| A7 | Background pause, input clear, timing reset | PARTIAL | Watcher, pause-aware clock, audio and renderer-reset contracts PASS; device background/foreground lifecycle NOT RUN |
| A8 | Shared saves/config/preferences | PARTIAL | Touch style/migration and config round-trip PASS; install and smoke left app-private config byte-identical; UI-driven restart persistence check NOT RUN |
| A9 | Desktop regression | PASS | 261 tests, `OK (skipped=21)`, exit 0 in `full-regression.log` |
| A10 | Debug build and APK contents | PASS | `cart doctor android` and `cart android build debug` exit 0; ARM64 libs only; no WL6 data in APK |
| A11 | Release APK/AAB signing and store package | NOT RUN | Signing credentials/keystore not verified or provided |
| A12 | Focused headless contracts | PASS | 19 Android tests OK; engine 41, config 32, controls 3, menu-selection 1, display 5 and transition 4 suites OK |
| A13 | Focused sanitizer check | PASS | `SANITIZE=1` Android suite: 19 tests OK, exit 0 |
| A14 | Physical 15% dead-zone validation | NOT RUN | Default changed from 30% to 15%; requires a human with the device and a physical stick |

Corrections made in this revision include the editor opacity row indexing after
the settings page grew to 10 rows, weapon hit-test coordinates after the two
weapon buttons became one, style-aware menu navigation expectations, and the
legacy migration test's save step. Four generated transition-document line
references were refreshed with `scripts/audit_transitions.py --write`; no
transition semantics changed. The final full regression is clean.

## Physical-device evidence — PARTIAL

Authorised device `136026527d84` (Xiaomi `24075RP89G`/`flare`, `1340x800`) was used with the rebuilt debug APK. The app-private WL6 installation was already valid. Before reinstalling, `files/config.toml` was backed up to `build/validation/android/touch-corrective/on-device-config-before.toml`; the byte-identical after/final copies prove that `adb install -r`, launch and input smoke neither cleared data nor changed preferences. No temporary config variant was pushed in this revision.

The bounded smoke run was:

```sh
adb shell am force-stop com.gibbyte.wolf3drevive
adb shell am start -n com.gibbyte.wolf3drevive/.Wolf3DActivity
sleep 6
adb shell input keyevent 66                 # Enter
adb shell input tap 1192 680                # Fire-area confirm
adb shell input swipe 201 512 260 450 700   # Move-area drag
adb shell input tap 536 728                 # Weapon-area cycle
adb shell input tap 1259 64                 # Pause-area
adb shell input keyevent 4                  # Android BACK
adb exec-out screencap -p > state-06-back.png
```

SDL lifecycle logs in `device-launch-logcat.txt` show activity start, surface creation, `1340x800` window size and the native SDL thread. The seven captured frames and their mean absolute differences from launch are recorded in `device-interaction-evidence.txt`; several input events changed the rendered frame, while the swipe capture happened to match the preceding Fire frame. This demonstrates that the rebuilt app accepts input and renders frames; it does **not** prove which pixels are correct.

| Gate | Device evidence | State |
| --- | --- | --- |
| Launch with existing WL6 and config | Startup log, preserved config, captured frames | PASS for launch only |
| Touch/key input dispatch | Changed frames after Enter, Fire, Weapon and Pause-area events; swipe capture matched preceding frame | PARTIAL — no visual interpretation |
| Classic/Modern stick feel and 15% dead zone | Native contracts PASS | NOT RUN physically |
| Five-control placement, neutral thumb, no arrows | Corrected screenshots captured | NOT RUN — owner visual review required |
| Multi-finger move/turn/fire/use and cancellation | Native contracts PASS | NOT RUN physically |
| Controller-connected gameplay, no overlay | No supported Bluetooth/USB gamepad was available | NOT RUN |
| Background/foreground lifecycle on device | Native contracts PASS | NOT RUN |

## Remaining manual acceptance

The remaining procedure requires owner review and, for controller gates, supported hardware. No game data is added to the repository or APK.

1. Visually review the corrected `state-*.png` captures: five controls only, identical joystick styling, no turn arrows/hints, neutral thumb inactive, safe-area containment, and original menus/HUD unchanged.
2. Validate Classic physically: forward/back moves, left/right turns proportionally, diagonals do both, no strafe/swipe turn, and the 15% dead-zone default feels smooth from neutral to maximum. Record the dead-zone result explicitly.
3. Validate Modern physically: stick left/right strafes, swipes anywhere unoccupied turn, visible controls retain finger ownership, and no hidden region becomes a navigation surface.
4. Exercise move/turn/fire/use/run and one-step weapon cycling with several simultaneous fingers; cancel one touch, hide/show the overlay, open Pause, and verify taps select original menu rows without altering menu pixels.
5. Connect and remove a Bluetooth/USB controller; capture gameplay with no overlay and verify automatic hand-off, unchanged mappings, deterministic ownership and shoulder weapon cycling.
6. Background the app during gameplay, wait beyond a menu/fade deadline, then foreground it. Verify audio silence while hidden, no queued input on resume, no time jump, and renderer recovery after a context reset.
7. Change every touch setting through the original Control menu, including style and legacy layout migration, restart the app, and confirm configuration and saves survive.
8. Repeat interactive SAF folder selection with legally owned WL6 data if the earlier fallback-only device check must be re-certified.
9. Record a per-gate PASS/FAIL record. Do not infer physical usability from headless or screenshot evidence. Uninstall only with owner approval.

## Known limitations and handoff

- The corrective touch-controller revision is implemented, built, installed and smoke-tested on one authorised device. Physical control feel, owner visual review, controller hardware and device lifecycle remain `PARTIAL`/`NOT RUN`.
- The 15% dead-zone default is a code/config change only; it is not physically validated and may need adjustment after item 2.
- The installed SDL 3.4.0 AAR has no `ACTION_OPEN_DOCUMENT_TREE` and rejects the folder dialog on the tested device. Tree URI validation and the all-files multi-picker fallback remain implemented, source-verified and observed on-device; the real SAF tree path still needs the on-device check above.
- No push, merge, publish, storefront release, remote mutation or release signing was performed. Release signing and AAB generation require credentials and explicit approval.
- The CART SDL3 diag-source fix is required at commit `3ec716e`; without it, generated Android sources conflict with SDLActivity.
- Unfinished checks: items 1–9 in the remaining manual acceptance list, controller-connected screenshot and all of A11.
- Reusable procedures live in [`automation/PLAYBOOK.md`](automation/PLAYBOOK.md); validation discipline is in [`validation/TEST_STRATEGY.md`](validation/TEST_STRATEGY.md).

## Reference-driven Android acceptance supplement

See [Android reference-driven acceptance gates](milestones/ANDROID_REFERENCE_GATES.md) for EC7Wolf-inspired device validation, source references and staged acceptance. Existing milestones and recorded evidence remain authoritative; new gates are OPEN.
