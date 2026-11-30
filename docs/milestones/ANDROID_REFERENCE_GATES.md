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
