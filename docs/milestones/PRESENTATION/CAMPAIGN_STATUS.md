# Campaign status

Branch: feature/android-port
HEAD: b26e5d0 (P0/P1 source commit); docs at 9075b71

## Milestone states

- E1: IMPLEMENTED / VALIDATED (E1_NATIVE_FOUNDATION.md)
- E2: IMPLEMENTED / VALIDATED (E2_NATIVE_MAIN_MENU.md)
- E3: IMPLEMENTED / VALIDATED (E3_MENU_COVERAGE.md)
- E4: IMPLEMENTED / VALIDATED (E4_GAMEPLAY_COMPOSITION.md)
- E5: IMPLEMENTED (WL_WORKSHOP_PRESENT.c design layout exists), AWAITING VISUAL APPROVAL (no E5_WORKSHOP_PRESENTATION.md)
- E6: IN PROGRESS (final regression pending)

## Latest validation evidence

- Host SDL3 resolved via Cart checkout: LD_LIBRARY_PATH=/home/rgibbon/Sync/git/cart/vendor/SDL/build
- tools/test.sh run 2026-12-01: r04-render PASS, r04-display PASS, r04-presentation PASS, r04-classic PASS, r06-runner-tests PASS; r03-engine-synthetic FAIL (1 error, pre-existing test_sdl_video_readback)
- tests.test_ui_composition PASS after P0/P1 source changes (new standalone artwork canvas equality + touch context contracts)
- tests.test_display, test_presentation, test_render, test_transition_audit, test_workshop, test_menu_selection, test_controls, test_context_platform: PASS

## P0/P1 implementation (commit b26e5d0)

- WL_UiPresentEnhanced now routes standalone artwork states (sign-on/title/credits/high scores/scores/rating) through the new
  PresentStandaloneArtwork path: full corrected design canvas, original artwork aspect ratio, nearest-neighbour doubling, no frame/heading/footer.
- WL_UiStartupArtwork(ui_state) added as the authoritative standalone-artwork predicate.
- Touch context system added (TOUCH_CONTEXT_GAMEPLAY/MENU/INFORMATIONAL) in touch overlay; informational context suppresses drawing, input pumping and navigation; gameplay context owns movement.
- sdl_video VL_PollQuit now derives the touch context from the active presentation state.

## Build environment

SDL3 host build: /home/rgibbon/Sync/git/cart/vendor/SDL/build (libSDL3.so / .so.0 / .a)
Run tests with: export LD_LIBRARY_PATH=/home/rgibbon/Sync/git/cart/vendor/SDL/build:$LD_LIBRARY_PATH

## Remaining work

1. Investigate/fix test_sdl_video_readback failure (pre-existing, dummy-driver readback).
2. E5 workshop visual approval and E5 documentation reconciliation.
3. E6 final regression, sanitizers, performance, memory.
4. P2 main menu/submenu redesign (mostly covered by E2/E3 native menus; verify).
5. Android build (Cart), debug APK, lifecycle validation.

## Next executable task

Continue P2/P3 verification and E6 final regression; investigate the single pre-existing engine test failure without weakening it.
