# Controller integration: initial audit and handoff

Status: **PARTIAL** (2 December 2026). This is an inventory of the existing
work, not acceptance of the requested controller milestones. Wolf3D branch
`feature/android-port`, HEAD `f9801cf4f3a570d8e14923da5d3a4c9f0348c99f`, has
pre-existing uncommitted controller changes and untracked `controller_ui.c`
and `.h`; preserve them. RiftDeck HEAD is
`c1828727dd6353bf91d2322a7a4df748787f3320`, with unrelated uncommitted
Android launcher/library changes. Neither reference files nor assets were copied.

## Reference and integration boundaries

* RiftDeck `src/riftdeck/rift_touch.cpp` implements touch ownership, a moving
  stick, swipe aiming, control visibility and normalized safe-area geometry;
  `rift_touch_logic.h` contains engine-free geometry and stick calculations.
  Its adapter emits UZDoom events and draws through UZDoom's 2D renderer.
  SDL2 controller events and UZDoom bindings/rendering are not drop-in SDL3
  interfaces. Wolf3D has SDL3 adapters in `controller_input.c`,
  `touch_overlay.c`, `touch_tracker.c` and `virtual_input.c`.
* RiftDeck's native overlay files explicitly declare GPL-3.0-or-later and
  describe Wolf3D's control files as GPL-2.0-only. Direct copying or porting
  into those GPL-2.0-only files therefore needs a licensing decision; behavior
  can be specified independently. Check each icon's provenance and licence
  before copying. No compatibility claim is made for other reference files.
* RiftDeck's Android launcher uses `SharedPreferences` for global, game and
  pack profile precedence and `TouchLayoutView` for a Java Canvas layout
  editor. Its UZDoom archived CVARs are another persistence boundary; they are
  not the same format as Wolf3D's TOML profile implementation. A compatible
  import requires a documented field mapping and migration tests.
* Wolf3D's in-progress `controller_ui.c` is an SDL C panel; profiles and
  configuration live in `WL_CONTROLS.c` and `config_file.c`. The overlay uses
  normalized layout positions, and `sdl_video.c` composes in output space.
  Rendering-state restoration still requires independent tests: the composition
  code currently restores configured logical presentation and resets viewport,
  scale and clipping rather than preserving arbitrary prior values.

## Evidence and remaining work

| Gate | State | Evidence or next action |
| --- | --- | --- |
| M0 reference audit | PARTIAL | Boundaries above inspected; complete event routing, Android details, icon provenance and field-by-field profile comparison. |
| Desktop CART build | PASS | `./build/tools/cart build --profile cart-sdl --verbose`, exit 0; incremental build, not a clean build. |
| Focused Android host suite | PASS | `SDL_SDK="$PWD/../cart/vendor/SDL" LD_LIBRARY_PATH="$PWD/../cart/vendor/SDL/build" python3 -m unittest discover -s tests -p test_android.py -v`, exit 0; 21 tests. Log: `build/validation/controller-integration/focused.log`. Earlier run failed four cases: bounds incorrectly used gameplay geometry for menus, editor cancellation restored the menu snapshot, and two tests used obsolete hard-coded menu positions. Layout validation in menu context also no longer writes gameplay configuration. |
| M1–M7 implementation and acceptance | PARTIAL | Existing uncommitted work needs review and completion. Movement/turn/aim sensitivity, aim region, run mode and floating-stick behavior now feed touch input and have focused host coverage. Independent Workshop profiles/layouts and precision sensitivity, complete touch-accessible layout editing, configurable physical button mapping and thorough renderer state/transition coverage remain outstanding. |
| Sanitizer | PASS | `SANITIZE=1` with the focused host command above: 21 tests, exit 0; `build/validation/controller-integration/sanitizer.log`. |
| Android debug APK | PASS | `ANDROID_HOME="$HOME/Android/Sdk" ./build/tools/cart android build debug`, exit 0; `build/validation/controller-integration/android-build.log`. An initial attempt without the SDK environment failed. No install or device test performed. |
| Full regression | PASS | `SDL_SDK="$PWD/../cart/vendor/SDL" LD_LIBRARY_PATH="$PWD/../cart/vendor/SDL/build" python3 -m unittest discover -s tests -v`: 268 tests, 21 skipped, exit 0. Earlier failures in the transition inventory and display menu-coordinate fixture were corrected; log: `build/validation/controller-integration/regression.log`. An Android-only compile fix was made while this host run was in progress and the Android build was rerun. |
| Desktop smoke | NOT RUN | Execute a bounded interactive or documented smoke after resolving the regression. |
| Visual and physical-device checks | NOT RUN | Capture the requested interfaces and perform device/controller tests; no physical validation is implied by host tests. |
| Final code review | NOT RUN | Review all pre-existing and subsequent changes, including context transitions, profile validation, pointer capture, safe areas and renderer state. |

Workshop follow-up: the context resolver now selects Workshop only during active gameplay, and the picker rejects or clears pending world-edit requests. Controller weapon-cycle pulses select Workshop materials; controller Back toggles its picker. `test_workshop.py` passed including picker isolation. An independently persisted Workshop layout, touch picker/exit controls, Workshop precision setting and physical-device validation are not yet implemented or validated. Horizontal swipe remains the only touch aiming axis.

Rating screen correction: `UI_RATING` now selects the menu touch context even
though it is rendered as standalone artwork. The synthetic rating test in
`test_dos_menus.py` verifies the visible menu controller advances to the title
and does not hold Fire. The suite passed (2 passed, 1 owned-data skip, exit 0);
the Android debug APK rebuilt successfully, log
`build/validation/controller-integration/rating-android-build.log`. Physical
device and visual review remain NOT RUN.

Logo and menu pad correction: `UI_TITLE` also selects the menu controller.
RiftDeck MC04 and its menu input handling were inspected: it uses a digital
directional pad with separate confirm/back. Wolf3D now draws four arrows in its
existing menu pad and accepts individual directional taps, including repeated
taps between pumps. `test_android.py` passed 21 tests both normally and with
ASan/UBSan; `test_dos_menus.py` passed 2 tests with 1 owned-data skip; Android
debug APK build passed. Logs: `menu-pad.log`, `menu-pad-sanitizer.log`,
`logo-menu.log`, and `menu-pad-apk.log` under
`build/validation/controller-integration/`. Physical-device and visual review
remain NOT RUN.

RiftDeck icon reuse: the overlay now uses selected MIT-licensed Tabler atlas
icons for fire, use, pause, menu confirm and back. The weapon-cycle control
uses Tabler refresh; the licence of RiftDeck's separate custom weapon icon was
not established. Provenance and binary notice requirements are recorded in
`third_party/tabler/README.md`; the Android APK was inspected and contains
`assets/notices/tabler-icons.txt`. The focused suite passed 21 tests normally
and with ASan/UBSan, including texture creation and recreation; desktop CART
and Android debug builds passed. Logs: `tabler.log`, `tabler-sanitizer.log`,
`tabler-desktop.log`, and `tabler-apk.log` in the controller evidence folder.
Physical-device visual review is NOT RUN.

Correction request, 2 December: RiftDeck `overlay.c` and `overlay.h` explicitly
declare GPL-3.0-or-later; its input-ownership header has no standalone licence
declaration. They were inspected, not copied into GPL-2.0-only Wolf3D files.
The RiftDeck Android launcher stores normalized per-control layout and tuning in
SharedPreferences and translates them to engine CVAR arguments. Its profile
selection resolves pack, game, then global settings. Wolf3D continues to use
its C/SDL3 panel and TOML configuration instead.

The native layout panel now offers touch controls for individual size,
opacity, visibility and reset, and can switch between independent gameplay and
menu layout snapshots. Hidden controls remain selectable. Invalid gameplay
layout changes are rejected instead of resetting the whole layout. Focused
tests cover touch interaction, hidden selection and independent menu changes;
`touch-editor.log` records 21 passing tests. This is **PARTIAL**, not parity:
the classic editor remains reachable, menu input still uses gameplay role IDs,
menu layout validation, comprehensive touchscreen-only coverage, Workshop
layout/controls, lifecycle contexts and end-to-end visual review remain open.
The preceding full regression predates this correction; it has not been rerun.

Continuation: the normal classic controls menu opens the SDL setup panel from
its controller setup row; the prior classic editor remains only as a fallback
when no platform setup provider is connected. Menu touch ownership now uses
separate D-pad, confirm and back roles and does not draw the gameplay controls.
The menu pad uses a small neutral centre and dominant-axis direction. A virtual
SDL gamepad test verifies held movement and fire are disarmed across menu and
transient-input transitions until released. Focused Android host tests pass
(21/21, `menu-context.log`), ASan/UBSan pass (`menu-sanitizer.log`), and desktop
and Android debug builds pass (`menu-desktop.log`, `menu-apk.log`). The full
regression in `menu-regression.log` was started before the last lifecycle fix;
it finished 268 tests, 21 skipped, exit 0, but cannot be treated as a full
regression of the final source state. The focused suite and both builds were
rerun after that fix.
Remaining: remove legacy fallback if required; complete explicit modal, text and
suspended contexts, touchscreen-only setup and cancel coverage, menu geometry
and layout validation, independent Workshop layout and actions, physical device
and visual checks. These gates are PARTIAL or NOT RUN, not milestone closure.

RiftDeck Android UI reuse, 2 December: the owner explicitly confirmed in this
session that they hold the rights to the RiftDeck Java configuration files and
authorize their use under GPL-2.0-compatible terms in Wolf3D Revive. This
authorization concerns those configuration files; it does not relicense the
GPL-3 overlay C modules or the separately unverified weapon icon. RiftDeck's
`TouchLayoutView` delegates geometry to `NativeLaunch.touchCircles`, whose JNI
implementation calls the GPL-3 overlay module. A Wolf3D adapter must use the
existing Wolf3D geometry instead. SDL2 versus SDL3 does not prevent reuse of
the Android View and widgets.

Editor exit correction: native layout editing now has touchable Save and Cancel
buttons; the legacy in-game editor has touchable checkmark and X controls.
Focused host tests verify save and snapshot restoration for both editors: 21
tests passed, exit 0 (`editor-exit.log`). The ASan/UBSan focused run passed
before a subsequent draw-order-only adjustment (`editor-exit-sanitizer.log`);
the focused suite and Android debug build passed after that adjustment
(`editor-exit-apk.log`). Physical-device and visual review remain NOT RUN.

Next action: implement the remaining Workshop-specific layout, precision and controls, then cover transitions and touch picker isolation. Next focused command: `SDL_SDK="$PWD/../cart/vendor/SDL" LD_LIBRARY_PATH="$PWD/../cart/vendor/SDL/build" python3 -m unittest discover -s tests -p test_android.py -v`. Do not mark any milestone complete until its full acceptance evidence exists.

Android keyboard and save correction, 2 December (scope: save names, existing
high-score and warp text fields, Android atomic save creation and bounded save
errors; no game input or save format change): SDL text input now owns the IME
and committed ASCII while an engine text field is active, with the controller
overlay hidden and gameplay actions disarmed. Existing desktop scancode input
remains in place. Android's app sandbox rejected the old hard-link publish
operation during a device save; atomic `renameat2` with no-replace is now used
for new Android saves. Save errors are redrawn on a clean menu and wrapped to
the measured proportional font width.

Evidence: focused Android host tests 21/21 PASS; save tests 14/14 PASS,
including concurrent no-replace publication; DOS menu tests 2 PASS and one
owned-data skip, including name editing, cancellation of both an empty slot and
an existing-slot overwrite, and save/load; ASan/UBSan focused Android tests
21/21 PASS; desktop
classic tests 8 PASS and four owned-data skips; configuration tests 31 PASS
and one skip; desktop CART build and Android CART debug APK build exit 0.
Logs are in `build/validation/controller-integration/android-{text-focused,
save,save-menu,text-classic,text-config,text-desktop,text-apk}.log`.
The device run before the filesystem fix confirmed the reported save failure;
an app-private hard-link probe also returned permission denied. A separate
device probe executable was denied execution by Android. After the owner made
the tablet available, the rebuilt APK was installed on device `136026527d84`.
The system keyboard appeared in the save-name field with the overlay hidden;
its Return key created `slot1.w3s` in an empty slot. After force-stop and
restart, the named slot appeared in Load Game and was loaded through the touch
controls into the saved level. Images: `save-device-menu.png`,
`save-after-ime.png`, `load-list.png`, and `load-result.png` under the ignored
`build/validation/controller-integration/` directory. Device IME Back,
physical-controller release and profile round trips remain NOT RUN; host
tests cover cancellation and configuration persistence. The full regression
ran 269 tests with 21 skips and one failure:
the checked-in transition inventory had stale source line numbers after the
engine edit. The canonical `python3 scripts/audit_transitions.py --write`
refreshed the inventory, after which all four transition-audit tests passed.
The final-source full regression subsequently passed: 269 tests, 21 skipped,
exit 0 (`android-text-regression-final.log`).

Branch `feature/android-port`, base `d0ef16b`; source and test changes are
uncommitted. Next device checks: IME Back cancellation, held physical buttons
and controller-profile persistence. Host rerun: `SDL_SDK="$PWD/../cart/vendor/SDL"
LD_LIBRARY_PATH="$PWD/../cart/vendor/SDL/build" python3 -m unittest discover
-s tests -p test_save.py -v`.

Overwrite touch confirmation, 2 December: the save menu's overwrite phase now
uses the same confirm/back mapping as other Yes/No prompts. Previously the
touch confirm button emitted Enter, while the prompt accepted Y or N only.
The DOS menu harness now tests touch cancellation, confirmation followed by
name cancellation, and confirmation followed by a successful replacement.
Focused results: DOS menus 2 PASS/1 owned-data skip, Android host 21 PASS,
save suite 14 PASS, transition audit 4 PASS, desktop build exit 0, Android APK
build exit 0. The owner approved installing the new debug APK; installation on
`136026527d84` succeeded. The on-device overwrite interaction is NOT RUN:
the device was showing active gameplay during the follow-up, so its existing
save slots were not overwritten. Full regression results above predate this
small confirmation change. Next: on an expendable save slot, select an existing
save, press touch Confirm at the overwrite prompt, confirm the name and reload.

RiftDeck interface continuation, 2 December: the configuration transaction now
records the active profile and rejects a result if the active profile or its
name has changed while the editor was open. The focused host suite passed 21
tests (exit 0; `build/validation/controller-integration/profile-transaction.log`),
including a profile-switch regression. This is preparatory work only: the
RiftDeck Java editor and JNI adapter are not yet connected, and Workshop's
independent layout, Android touchscreen workflow, comparison screenshots and
final-state full regression remain NOT RUN. The previous APK predates this
change. Branch: `feature/android-port`, base commit `101c991`; modified files:
`src/platform/controller_config_bridge.c`, `src/platform/controller_config_bridge.h`,
`tests/android_tests.c` and this report. Next: connect the Android editor and
its staged result to the transaction, then rerun the focused command above.

### Independent Android menu layout (scope extension, 2 December)

Scope: expose the existing per-profile menu layout in Wolf3D's native Android
layout dialog. The dialog stages gameplay and menu values in one transaction;
menu preview exposes the D-pad, confirm and back only. A menu recovery touch
control restores disabled navigation controls in the live session. The
existing gameplay layout, default menu geometry and desktop editor remain the
baseline. The separately requested Unbound changes are not yet implemented.

Gates: native Wolf3D debug APK build PASS; focused Android host suite PASS
(21 tests, including menu editing transaction, recovery and profile persistence).
Wolf3D native dialog interaction on an Android device is NOT RUN. Unbound menu
editor and engine integration, profile persistence and touchscreen validation
are NOT RUN. Unbound's first Cart build was interrupted by the checkout rename;
its cached paths referred to the previous RiftDeck directory. No Unbound source
files were changed by this revision.

Wolf3D branch `feature/android-port`, base `d0ef16b`; work is uncommitted and
includes earlier save/keyboard changes. Files for this scope:
`android/java/com/gibbyte/wolf3drevive/{ControllerLayoutDialog,TouchLayout,TouchLayoutView}.java`,
`src/platform/{android_controller_config,touch_overlay}.c` and
`tests/android_tests.c`. The focused command was
`python3 -m unittest discover -s tests -p test_android.py -v`; the APK command was
`ANDROID_HOME="$HOME/Android/Sdk" ./build/tools/cart android build debug`.
Next: implement independent menu geometry, profile persistence and the existing
native editor selector in `/home/rgibbon/Sync/git/Unbound`, then run its host
suite and Cart APK build, and verify both native dialogs on an authorised device.

Wolf3D full final-source regression: PASS, 269 tests, 21 skips, with the
playbook SDL SDK/library environment (`/tmp/wolf-menu-regression-final.log`).
An earlier run without that environment failed to launch SDL-linked binaries;
that run does not establish a code regression. Unbound Cart baseline build: PASS, exit 0 (`/tmp/unbound-menu-cart-final.log`),
using a temporary compatibility path for its pre-rename CMake cache. One retry
was interrupted during compilation (exit 143), then resumed successfully.
The temporary path was removed. This APK does not include the outstanding
Unbound menu customisation.
Exact next inspection command: `cd "$HOME/Sync/git/Unbound" && rg -n
'rd_overlay_menu|showTouchLayout|touchArguments' src/riftdeck android/app/src/main/java/org/riftdeck/app`.

### Menu layout continuation and physical-controller audit

Unbound (`feature/android-platform`) now stages independent menu and gameplay
layouts in the existing Java dialog, copies menu values when copying profiles,
and passes its menu geometry/style through profile-specific launch CVARs.
Its engine uses the same geometry for display, picking and D-pad direction;
original defaults are preserved and a recovery target re-enables disabled
navigation for the live engine session. The Unbound host suite and Cart Android
APK build PASS (logs `/tmp/unbound-menu-host-last.log` and
`/tmp/unbound-menu-updated-apk.log`). The debug APK was installed on the
previously authorized tablet; the native Menu Controls preview was opened and
cancelled, showing the three controls (`build/validation/menu-layout/` in the
Unbound checkout). Save/restart/profile switching and physical controller
usability on that device are NOT RUN. Wolf3D device dialog was NOT RUN.

Physical-controller requirements M1–M12 are a separate scope extension;
status is tracked in `docs/milestones/PHYSICAL_CONTROLLER_REMAP.md` and the
corresponding file in Unbound. Wolf3D now waits for all SDL gamepad buttons,
triggers and sticks to return to neutral on a gameplay transition and uses
fixed fire-trigger hysteresis. Focused SDL virtual-device tests: PASS (21);
ASan/UBSan focused tests: PASS (21); desktop Cart and Android Cart builds:
PASS; full regression: PASS (269, 21 skips). Logs under `/tmp/wolf-*`.
This is not a configurable physical controller mapping system. The tests do
not establish the cause of the owner's reported GameSir mapping issue.

During tablet checks, a tap toggled the Wolf3D Classic mouse setting from on
to off. The tablet then entered an Unbound game. The Wolf3D process opened by
the check was stopped and its Classic mouse setting restored to on in its
private configuration; the active Unbound game was not interrupted.

Unbound desktop CMake build PASS with `NO_OPENAL=ON`, `HAVE_VULKAN=OFF` and
`DYN_OPENAL=OFF` (`/tmp/unbound-physical-desktop.log`); this is not a full
sound/Vulkan feature build. Additional Unbound host tests exercise menu-layout
profile serialization, cancellation, profile copying and isolation; PASS
(`/tmp/unbound-menu-host-storage.log`). Wolf3D Classic mouse was restored to on;
its game process was stopped before restoration and Unbound was not interrupted.

### Physical-controller continuation

Unbound now has an Android physical settings dialog and a button-to-existing-key
adapter, separate gameplay/menu assignments and profile-backed calibration.
Its physical feature remains PARTIAL: the full input capture, identity,
diagnostics, action coverage and real hardware gates are outstanding. Details
and the current test record are in Unbound's
`docs/milestones/PHYSICAL_CONTROLLER_REMAP.md`. Wolf3D still has no physical
remapping editor or persisted physical button assignments; the neutral gate
and fixed hysteresis described above are the only physical changes here.
Continue from `src/platform/controller_input.c`, `src/engine/WL_CONTROLS.h`,
`src/platform/config_file.c`, and `android/java/com/gibbyte/wolf3drevive/ControllerLayoutDialog.java`.
