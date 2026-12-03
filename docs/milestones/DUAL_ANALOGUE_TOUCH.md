# Dual analogue touch — final stabilisation status

Branch: `feature/android-port`  
Final stabilisation campaign: F01–F07 (this document records the final campaign; see git history for earlier milestones).

## Status summary

| Gate | Status | Evidence / note |
|---|---|---|
| M0 audit / existing paths preserved | PASS | Code inspection; no architecture redesign. |
| M1 dual-stick movement/turn/strafe, legacy preserved | PASS (automated) | `tests/android_tests.c` virtual/touch contracts; full regression. |
| M2 circular joystick rendering | PASS (code/static) | Existing overlay rendering retained; no visual regression reported by automated tests. |
| M3/M4 native layout dialog, scheme/labels/swap, persistence | PASS (automated/code) | `ControllerLayoutDialog` staged preview updates on scheme/swap; labels `MOVE / TURN` / `STRAFE`; profile persistence tests pass. |
| M5 physical controller mappings unchanged | PASS (automated) | Controller mapping/profile tests pass. |
| M6/M7 ownership/cancellation/lifecycle | PARTIAL | Focused automated tests pass; full Android lifecycle/hardware multitouch NOT RUN on final build. |
| M8 simulation-tic turn rate, no allocation | PASS (code inspection) | Turn uses existing rate path; no new allocations in hot path. |
| M9/M10 full validation/hardware | PARTIAL | Automated/build/sanitizer PASS; physical-device acceptance NOT RUN/PARTIAL (see below). |

## Final campaign fixes (F01-F07 relevant)

- **F02**: `StickVector()`/`AnalogVector()` zero dead zone means no dead zone (not disabled). Radial dead zone and live-range rescale preserved; no division by zero. Focused tests updated/added.
- **F03**: Native Android controller editor applies scheme changes immediately to staged preview; swap updates dynamic joystick labels; collision validation excludes inactive/disabled controls; save commits complete staged config; cancel discards staged changes; persistence/decode failure shows visible Android error.
- **F04**: Default touch layout retained: left stick vertical forward/back, left horizontal turn, right horizontal strafe, right vertical no gameplay action; optional swap; no redundant strafe bar; legacy swipe scheme preserved.

## Validation (final revision)

- Focused Android tests: `python3 -m unittest discover -s tests -p test_android.py -v` — **PASS (21 tests)**.
- ASan/UBSan focused Android: `SANITIZE=1 ... test_android.py` — **PASS (21 tests)**.
- Full regression: `python3 -m unittest discover -s tests -v` — **PASS (271 tests, 21 skipped, exit 0)**. Log: `/tmp/wolf-final-regression3.log`.
- Desktop Cart build: **PASS** (`./build/tools/cart build --profile cart-sdl`).
- Android Cart debug APK: **PASS** (`./build/tools/cart android build debug`).

## Physical device / manual acceptance

- ADB smoke on Redmi Pad SE 8.7 (`24075RP89G`, Android 16, serial `136026527d84`): install/launch PASS; SDL startup log clean; screenshot captured.
- Full multitouch gameplay, lifecycle transitions, physical controller remap, save/load keyboard, Classic 4:3/Enhanced/widescreen on hardware: **NOT RUN/PARTIAL** — not fully verifiable in this automated environment; requires manual on-device acceptance.
- GameSir-X5s reported as split consumer-control device by SDL on Android in earlier inspection; physical stick/swap validation remains **NOT RUN** until controller detection is confirmed on real hardware.

## Feature freeze

**NOT DECLARED**. Automated acceptance gates pass for the final revision, but required physical-device/manual acceptance items remain NOT RUN. No new Android features should be added; only confirmed bug, compatibility, security, or regression fixes until manual acceptance is completed and freeze is explicitly declared.
