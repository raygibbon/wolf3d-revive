# Physical controller remap — final stabilisation status

Branch: `feature/android-port`  
Final stabilisation campaign: F01–F07.

## Status summary

| Gate | Status | Evidence / note |
|---|---|---|
| M1 SDL semantic mapping / active controller | PASS (automated) | SDL3 gamepad adapter uses semantic mappings; virtual gamepad tests pass. |
| M2–M5 native configuration, capture, bindings, contexts | PASS (automated/code) | Native Android dialog supports gameplay/menu contexts, bind/clear/reset, staged save/cancel. |
| M6 calibration | PASS (automated) | Dead zone/sensitivity/turn/invert/swap/trigger threshold settings persisted and tested. |
| M7 persistent physical profiles | PASS (automated) | Controller profile persistence tests pass. |
| M8 touch coexistence | PARTIAL | Auto-hide/keep-visible settings exist; hardware lifecycle/connect/disconnect acceptance NOT RUN. |
| M9 diagnostics | PARTIAL | Android/SDL diagnostic text present in dialog; full hardware diagnostic NOT RUN. |
| M10 tests | PASS (automated) | SDL virtual gamepad, profile persistence, Java/config tests included in focused/full suites. |
| M11 builds/regression | PASS (automated) | Desktop Cart, Android debug APK, focused/full regression, ASan/UBSan PASS on final revision. |
| M12 documentation | PASS | This document and final acceptance report updated. |

## Final campaign fixes

- **F01**: Thread-safe controller capture mailbox using SDL atomics (`active/source/generation/armed`). Capture start clears stale source, arms on neutral or clean-press to prevent held-button assignment on open. Disconnect clears capture armed/source state. Capture-active pump suppresses gameplay/menu virtual input leakage. Regression coverage added for held-at-open and disconnect cases.
- **F02**: Zero dead zone means no dead zone in controller turn/engine analog paths; invalid dead zones normalized safely.
- **F03**: Native Android controller editor: scheme changes apply immediately to staged preview; swap updates joystick labels (`MOVE / TURN` / `STRAFE`); collision validation excludes inactive/disabled controls; save commits complete staged config; cancel discards staged changes; visible error on persistence/decode failure.

## Final validation

- Focused Android tests: **PASS (21 tests)**.
- ASan/UBSan focused Android: **PASS (21 tests)**.
- Full regression: **PASS (271 tests, 21 skipped, exit 0)**, `/tmp/wolf-final-regression3.log`.
- Desktop Cart build: **PASS**.
- Android Cart debug APK: **PASS** (`build/android/app/build/outputs/apk/debug/app-debug.apk`, SHA-256 `aedf7341a4bb1f028400a5b8c52000ff9c8a0cc82930e395922486849f0e611c`).

## Known hardware limitation

GameSir-X5s was previously observed as split Android/SDL devices (`GameSir-X5s Consumer Control` without axes). Real Bluetooth remap, capture, and gameplay validation on physical controller: **NOT RUN** for final revision in this environment. This is not claimed as pass.

## Feature freeze

**NOT DECLARED** pending completion of required physical-device/manual acceptance gates. No new Android features; only confirmed bug/compatibility/security/regression fixes.
