# Android reference-driven acceptance gates

Added 2026-11-30. All new gates are OPEN; prior evidence remains historical and must not be relabelled as device acceptance. This supplements, not replaces, the existing A0–A14 and shared presentation R1–R5 roadmap.

## Reference audit
- [EC7Wolf](https://github.com/jeddhor/EC7Wolf): inspect Android native build, APK, device, controls and import validation patterns; configurable touch overlay, lifecycle and scaling. Pin actual revision and paths before implementation.
- [ECWolf](https://github.com/ECWolfEngine/ECWolf): original game compatibility, presentation and mobile input behavior.
- [LZWolf](https://bitbucket.org/linuxwolf6/lzwolf/): optional enhanced gameplay research only; not a prerequisite for Android.
- [GZDoom Android 2026](https://github.com/manuelsiuro/GZDoom-Android-2026): secondary reference for mobile launcher and input patterns only.
- Verify licences and provenance; independently implement patterns where licence compatibility is uncertain. No wholesale port or new engine dependency.

## Sequential acceptance
| Gate | Existing mapping | Required result |
|---|---|---|
| AR0 Native | A1/A9/A10/A13 | Clean reproducible Cart build; inspect ARM64 ELF dependency closure and APK native libraries; record pinned dependency revisions and APK hash. |
| AR1 APK and import | A2/A3 | Install with data preserved; test fresh import in an isolated test context, cancellation, invalid content, duplicate names, relaunch and persistence. Validate all eight WL6 files, real SAF tree and multi-picker fallback. |
| AR2 Presentation | A6/presentation R1–R5 | Capture actual device menus and gameplay, compare aspect, scaling, safe areas and overlay composition. Preserve original menu geometry, Classic/Enhanced and native-output SDL3 overlay. |
| AR3 Controls | A4/A5/A14 | Assert game-state changes from input, not just frame differences; move/aim/fire/use simultaneously, menu back, weapon cycle, configurable layout, focus cancellation, controller hotplug. Human verifies multi-touch and feel. |
| AR4 Gameplay/lifecycle | A7/A8 | Complete representative level, save/load/relaunch; background/foreground during play, audio recovery and no stuck inputs. Check 70 Hz timing and original game fidelity. |
| AR5 Release readiness | A11 | Repeat prior gates, record frame times and sustained play on target Redmi device, test second device if available, verify packaging excludes proprietary data and release signing only with approval. |

## Device harness and review
Implement bounded Cart/ADB validation scripts incrementally using EC7Wolf as a behavioral reference. Emit separate native, APK, device, controls and import results; capture logcat, screenshots and debug-only state assertions (no sensitive paths or game data committed). Record baseline/commit, commands, exit codes, device/OS, content hashes, APK SHA-256, PASS/FAIL/BLOCKED/NOT RUN, and reviewer decision. Never infer gameplay from launch or screenshots alone; ADB single-pointer input cannot certify simultaneous physical touch. Never uninstall or clear owner data without permission. Keep existing milestone ordering and independent review gates; no automatic advancement past failing gates.

## Source review addendum (2026-11-30)

Static review of selected files, not a build or device certification. Reference revisions: EC7Wolf `f26c24d83fbeaa31de1b4b55c61eeea0b25a061a`; GZDoom Android 2026 `d207c89484b8b8a1a801073c82a5121d1a42a6b5`. Findings below are implementation tasks, not completed gates.

### Shared references and cautions
- AR0: [EC7Wolf APK test](https://github.com/jeddhor/EC7Wolf/blob/f26c24d83fbeaa31de1b4b55c61eeea0b25a061a/tools/test_android_apk.sh) checks ABI libraries, packaged assets, dex, signature and JNI symbols. Adapt checks to Cart and the project's own symbols; additionally verify ELF DT_NEEDED closure. Do not copy its packaging stack.
- AR1: [EC7Wolf GameDataImport.java](https://github.com/jeddhor/EC7Wolf/blob/f26c24d83fbeaa31de1b4b55c61eeea0b25a061a/android-libs/launcher/src/com/beloko/idtech/GameDataImport.java) uses ContentResolver, tree/ZIP acquisition and canonical names. Keep project-specific engine validation and transactional storage. [Import test](https://github.com/jeddhor/EC7Wolf/blob/f26c24d83fbeaa31de1b4b55c61eeea0b25a061a/tools/test_android_import.sh) actually invokes adb shell pm clear at line 151; never reproduce this against owner data. Use isolated test application ID or emulator and explicitly authorised fixtures; intent-driven tests do not certify interactive SAF picker behavior.
- AR2/AR3: [TouchJoy.cpp](https://github.com/jeddhor/EC7Wolf/blob/f26c24d83fbeaa31de1b4b55c61eeea0b25a061a/android-libs/TouchControls/TouchJoy.cpp) lines 43–140 handles pointer ownership and reset; line 48 has a legacy pointer-swap workaround. [TouchControlsContainer.cpp](https://github.com/jeddhor/EC7Wolf/blob/f26c24d83fbeaa31de1b4b55c61eeea0b25a061a/android-libs/TouchControls/TouchControlsContainer.cpp) lines 55–81 dispatch controls and editing; separate editor and gameplay ownership. Do not inherit legacy pointer workarounds or graphics backend. [TouchControls licence](https://github.com/jeddhor/EC7Wolf/blob/f26c24d83fbeaa31de1b4b55c61eeea0b25a061a/android-libs/TouchControls/License.txt) identifies GPLv2; do not presume compatible exceptions or copy source.
- AR3/AR4: [EC7Wolf controls test](https://github.com/jeddhor/EC7Wolf/blob/f26c24d83fbeaa31de1b4b55c61eeea0b25a061a/tools/test_android_controls.sh) lines 147–208 captures engine verb traces after ADB input, then checks for fatal signals. Adopt debug-only bounded state evidence (fresh sequence/tick, input action, state delta); collect logs without clearing global logcat where possible. ADB single-pointer sequences are not multi-touch certification.

### Revive source findings
- AR2/AR3 (A4/A6): src/platform/touch_overlay.c lines 190–329 already implements fixed press-time ownership, multiple fingers per role, largest displacement and cancellation; src/platform/touch_tracker.c uses SDL_FingerID and src/platform/virtual_input.c resets overlay/tracker. Retain these native C/SDL3 implementations rather than importing EC7Wolf. Add device state trace for position, angle, weapon, ammo, menu and use action; prove actual changes, not screenshot differences. Include menu selection, 4:3/Enhanced scaling, neutral thumb, layout persistence and controller handoff.
- AR1 (A2): retain documented transactional eight-file WL6 importer; use EC7Wolf intent-driven test pattern for incomplete dataset and recovery, but certify real SAF tree plus installed-AAR fallback separately. Do not add Corridor 7 disc ripping or unrelated launcher features.
- AR3/AR4 (A5/A7/A14): verify physical multitouch, pause/resume, 70 Hz clock, audio and controller connection; retain existing headless tests. Owner review remains required.
- GZDoom Android references are secondary; no UZDoom code or SDL2 migration needed.

