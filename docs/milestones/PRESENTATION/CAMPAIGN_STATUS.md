# Campaign status

Branch: feature/android-port
HEAD: 019225a

## Milestone states

- E1: IMPLEMENTED / VALIDATED (E1_NATIVE_FOUNDATION.md)
- E2: IMPLEMENTED / VALIDATED (E2_NATIVE_MAIN_MENU.md)
- E3: IMPLEMENTED / VALIDATED (E3_MENU_COVERAGE.md)
- E4: IMPLEMENTED / VALIDATED (E4_GAMEPLAY_COMPOSITION.md)
- E5: IMPLEMENTED (WL_WORKSHOP_PRESENT.c design layout exists), AWAITING VISUAL APPROVAL (no E5_WORKSHOP_PRESENTATION.md)
- E6: IN PROGRESS (final regression pending)

## Latest validation evidence

- Host SDL3 resolved via Cart checkout: LD_LIBRARY_PATH=/home/rgibbon/Sync/git/cart/vendor/SDL/build
- tools/test.sh run 2026-12-01: r04-render PASS, r04-display PASS, r04-presentation PASS, r04-classic PASS, r06-runner-tests PASS
- r03-engine-synthetic: FAILED (1 error) — test_sdl_video_readback: SDL dummy-driver readback size assertion mismatch (pre-existing environment/build dependency issue; not a presentation regression)
- Full native engine suite: 41 tests, 1 error, 1 skip (test_sdl_video_readback)

## Build environment

SDL3 host build: /home/rgibbon/Sync/git/cart/vendor/SDL/build (libSDL3.so / .so.0 / .a)
Run tests with: export LD_LIBRARY_PATH=/home/rgibbon/Sync/git/cart/vendor/SDL/build:$LD_LIBRARY_PATH

## Remaining work

1. Investigate/fix test_sdl_video_readback failure.
2. E5 workshop visual approval and E5 documentation reconciliation.
3. E6 final regression, sanitizers, performance, memory.
4. P0 startup artwork category routing fix (WL_UiPresentEnhanced LegacyPanelPage fallback).
5. Android build (Cart), debug APK, lifecycle validation.

## Next executable task

Run the full regression suite with the resolved SDL3 library path and capture the complete failure list; then proceed with E6 final validation.
