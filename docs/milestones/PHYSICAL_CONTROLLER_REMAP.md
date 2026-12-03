# Physical controller configuration — work in progress

Scope: user-requested M1–M12 physical-controller audit, configuration and
validation, independent of the touch layout work. This is not a completed
milestone. Current branch: `feature/android-port`.

## M1 audit — PARTIAL

`src/platform/controller_input.c` owns SDL3 gamepad discovery and polls one
active SDL gamepad. SDL's gamepad mapping supplies semantic button and axis
names; joystick-only devices are currently not opened. `virtual_input.c`
dispatches contextual menu edges and gameplay virtual actions. Existing
profiles store limited calibration only; physical button and axis assignments
are hard-coded. Consequently the reported cross-device mapping issue is not
fully resolved.

The gameplay transition gate now requires all gamepad buttons and both
triggers, plus the four stick axes, to be neutral before gameplay re-arms.
The fire trigger has separate press/release thresholds (0.25 and 0.18).
These thresholds are not yet configurable. SDL virtual gamepad tests exercise
held menu buttons, trigger hysteresis and return to fire after release.

## Outstanding gates

M1 raw joystick fallback, duplicate-event audit, device identity and complete
mapping: PARTIAL. M2–M5 native configuration interface, capture workflow,
bindings and contexts: NOT RUN / NOT IMPLEMENTED. M6 calibration: PARTIAL.
M7 persistent physical profiles: NOT IMPLEMENTED. M8 touch coexistence:
existing automatic overlay hiding remains, but expanded configuration and
hardware testing are NOT RUN. M9 diagnostics: NOT IMPLEMENTED. M10 new SDL
virtual trigger and transition tests: PASS; requested remapping/profile tests:
NOT IMPLEMENTED. M11 focused Android tests, ASan/UBSan, desktop Cart build and
Android Cart APK: PASS; full regression reported separately; physical GameSir
hardware validation: NOT RUN. M12 documentation: PARTIAL.

Focused command: `python3 -m unittest discover -s tests -p test_android.py -v`.
Sanitizer: `SANITIZE=1 python3 -m unittest discover -s tests -p test_android.py -v`.
Next: introduce a versioned per-profile semantic input-to-action mapping,
raw-device adapter and neutral-gated binding capture before exposing editing
and diagnostics in the existing Android dialog. Preserve user settings and
require complete input-to-action tests before claiming those gates.

Read-only Android input inventory detected `GameSir-X5s` as a Bluetooth
keyboard/gamepad/joystick with two stick pairs, triggers and a hat. This proves
Android enumerates a device only; SDL normalization, binding behavior and
physical gameplay were not exercised or diagnosed.

## Android gamepad settings visibility and connection indication

The native Android controller editor now exposes the existing physical pad
settings (dead zone, turning sensitivity, inversion and overlay visibility)
through a staged dialog. Its Done button stages changes, the outer Save commits
them to the active controller profile, and either Cancel discards its stage.
The device label lists the first Android joystick; it is a discovery aid and
not proof of SDL mapping. Button remapping remains NOT IMPLEMENTED.

The classic controls menu now displays “Joystick Connected” and lights its
indicator when the SDL3 adapter reports at least one gamepad; it is a status
indicator, not an on/off switch. SDL virtual controller connection and shutdown
are covered by focused tests. Android tablet initially reported Bluetooth on
but no GameSir input device; the native physical dialog was opened on-device
and confirmed the disconnected message. The real connected indicator and
controller gameplay remain NOT RUN.

Focused tests: PASS, 21; ASan/UBSan: PASS, 21. Cart desktop and Android APK
builds: PASS (`/tmp/wolf-gamepad-dialog-desktop.log`,
`/tmp/wolf-gamepad-dialog-apk-final.log`). APK installed on authorized tablet;
image `build/validation/gamepad-settings/physical-settings.png`. The first full
regression found a stale generated transition-document line; the canonical
`python3 scripts/audit_transitions.py --write` and audit test fixed it. Final
regression results are in `/tmp/wolf-gamepad-dialog-regression-final.log`.
Continue physical button remapping and real hardware validation as described
above; do not treat this settings page as the full physical-controller feature.

Final full regression PASS: 269 tests, 21 skips
(`/tmp/wolf-gamepad-dialog-regression-final.log`). The user reconnected and was
using the GameSir; read-only Android input inspection then reported an external
`GameSir-X5s Consumer Control` with GAMEPAD and JOYSTICK sources. SDL's live
connection light and actual button actions were not independently exercised;
the active tablet session was not interrupted.

## Wolf3D gameplay and menu remapping continuation

On `feature/android-port`, this continuation adds separate, profile-persisted
SDL semantic button/trigger mappings for native Wolf3D gameplay actions and
menu navigation. Existing profile data defaults to the existing layout. The
Android native physical-controller dialog now supplies Unbound-style action and
context selectors, press-to-bind, conflict swapping, clearing and resetting,
an Android input diagnostic, stick calibration, stick swap and configurable
trigger thresholds. The existing outer dialog remains the commit/cancel
boundary. No vertical aim action or Doom-specific action is exposed.

`controller_input.c` dispatches the configured controls to existing virtual
Wolf3D actions, with neutral gameplay re-arming and menu transition edge
suppression. SDL virtual-device tests check swapped fire/use bindings, menu
binding isolation and a button held across contexts. Profile tests cover
mapping/calibration save/load and all eight profiles; a Java host test covers
conflicts, reset, clear and staged cancellation. The configuration parser's
bounded record cap increased to 2048 so the eight-profile schema fits.

Status remains PARTIAL against M1–M12: Android key codes in capture are mapped to
semantic SDL buttons and must be checked on real GameSir hardware; arbitrary
raw joystick buttons, binding stick axes to individual actions, multiple
bindings per action, SDL-level diagnostic data, and automatic per-device
profile selection are not implemented. The device was in active use, so the
new APK was not installed and no physical interaction was attempted. The
Android diagnostic reports Android input, not SDL's normalized mapping.

Focused SDL/profile tests and Java test PASS, ASan/UBSan PASS (21), desktop Cart
PASS and Android Cart debug APK PASS (`/tmp/wolf-remap-final-*`). APK:
`build/android/app/build/outputs/apk/debug/app-debug.apk`. Final full regression
output: `/tmp/wolf-remap-final-regression.log`. Reconnect/restart hardware
testing and a save/cancel/profile-switch round trip in the real Android dialog
remain NOT RUN. Next inspect `src/platform/controller_input.c` and
`android/java/com/gibbyte/wolf3drevive/ControllerLayoutDialog.java` while
checking actual controller button events and saved-action dispatch.
