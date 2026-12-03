# Dual analogue touch — implementation in progress

Scope: M0–M10 requested dual-stick touch support. Status: PARTIAL; this is not
acceptance of the full milestone. Current branch: feature/android-port.

M0 audit: PASS for existing SDL3 overlay, gamepad adapter, configuration and
ownership paths. M1: PARTIAL. Dual mode adds a separately owned, horizontally
turning camera stick and sends movement/strafe through the existing virtual
input channel. Legacy Classic and swipe paths remain available. M2: PARTIAL;
the camera uses the existing circular joystick rendering. M3–M4: PARTIAL;
the native layout dialog exposes the camera's position, size, opacity,
visibility and a dual/legacy selector, persisted in the profile. Existing
profiles with no scheme key migrate to legacy. Independent camera deadzone,
response curves, side-swap semantics and floating camera remain outstanding.
M5: physical controller mappings are not replaced. M6–M7: PARTIAL; ownership,
cancellation and context transitions have focused automated checks, but the
complete requested lifecycle and hardware scenarios remain unverified.
M8: camera turn uses the existing simulation-tic rate path, with no allocation.
M9–M10: focused/regression/build results must be recorded below; Android touch
feel, aspect ratios, save/load and physical hardware testing are NOT RUN.

Next inspect `src/platform/touch_overlay.c`, `src/engine/WL_CONTROLS.c`,
`src/platform/config_file.c`, and the native editor. Implement missing camera
calibration and complete end-to-end device validation without changing Workshop
vertical aiming or menu ownership.

## Validation on current local changes

- Focused Android contracts: PASS, 21 tests; ASan/UBSan focused: PASS, 21.
- Full suite: PASS, 269 tests, 21 skips (`/tmp/wolf-dual-regression-final.log`).
- Desktop Cart and Android Cart debug builds: PASS (`/tmp/wolf-dual-desktop.log`,
  `/tmp/wolf-dual-apk.log`). APK: `build/android/app/build/outputs/apk/debug/app-debug.apk`.
- Tablet: PASS for opening the native gameplay editor, seeing the second
  joystick and legacy scheme, and cancelling. Screenshot:
  `build/validation/dual-analogue/wolf-native-editor.png`. Gameplay feel,
  save/restart and actual multitouch on the tablet: NOT RUN.
- A menu tap during navigation toggled the Classic mouse option; it was
  immediately toggled back to its original enabled state and visually checked.

Current HEAD d0ef16b, branch feature/android-port; see `git status --short` for
all pre-existing and current uncommitted files. Next command:
`python3 -m unittest discover -s tests -p test_android.py -v` after implementing
independent camera settings and the remaining test cases.
