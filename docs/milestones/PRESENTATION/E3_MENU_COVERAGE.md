# E3 — Native menu coverage across all Enhanced pages

Status: **automated structural checks PASS; original visual result REJECTED by owner; corrective geometry in [E2E4_VISUAL_REDESIGN.md](E2E4_VISUAL_REDESIGN.md)**.

Base: `4c0d7d1` (E2). Branch `feature/android-port`. No merge, push or remote mutation.

> **Corrective supersession.** The original centred `{160,150,320,200}` panel is
> superseded. Final non-main pages use a native frame `{148,132,344,224}` with
> the original 320×200 action content at `{160,144,320,200}`; see
> [E2E4_VISUAL_REDESIGN.md](E2E4_VISUAL_REDESIGN.md) for the measured
> header/footer geometry.

## What changed

- `WL_UI_PRESENT.c/.h` now expose one authoritative design-space content rect per UI state:
  - `UI_MENU` uses the native main-menu window.
  - Every other non-gameplay page uses the native frame above around the legacy content rect.
  - `WL_MenuDesignToLegacy()` converts a design tap inside that content rect back to the original 320×200 navigation bands without changing page actions.
- The panel is separated from both the native header and footer; this is now asserted by the composition oracle.
- `VirtualInput_DispatchTapDesign()` covers main-menu rows, confirmation left/right, other-page navigation/confirm bands, and ignores gameplay/tap misses. Design taps, keyboard, mouse, gamepad and Android virtual controls still emit the same original key stream.
- `sdl_video.c` routes every Enhanced menu-like tap from physical → logical → native design coordinates before dispatch. Classic keeps its original logical→legacy path.
- No menu page was forked into a second state machine or renderer. Touch overlay layout remains independent and untouched.

## Verification

| Check | Result |
| --- | --- |
| `python3 -m unittest discover -s tests -p test_ui_canvas.py -v` | PASS — 3 tests |
| `python3 -m unittest discover -s tests -p test_ui_composition.py -v` | PASS — 1 test |
| `python3 -m unittest discover -s tests -p test_display.py -v` | PASS — 4 tests, 2 owned-data skips |
| `python3 -m unittest discover -s tests -p test_android.py -v` | PASS — 19 tests |
| Strict C11 debug build (`-Werror`) | PASS |

E3-specific assertions include:

- header/panel/footer separation and design→legacy mapping in `tests/ui_composition_tests.c`;
- native main-menu row hit and header miss in `tests/display_tests.c`, including resize and renderer reset;
- native design taps for main menu, confirmation and Display page in `tests/android_tests.c`, including miss rejection and gameplay isolation.

## Rendered evidence

The live Enhanced non-main page was reached with the original keyboard path (`Down×5`, `Enter`, `Down×2`, `Enter`) and saved through the existing F12 screenshot handler using owned local WL6 data. Nothing proprietary or generated is staged.

```sh
XDG_DATA_HOME=<isolated-dir> SDL_SDK=<sdl-sdk> LD_LIBRARY_PATH=<sdl-sdk>/build:$LD_LIBRARY_PATH \
  build/cart-sdl/linux/wolf3d-revive --data <owned-WL6> --menu --no-audio
# focus the Wolf3D Revive window, then: down down down down down enter down down enter f12
```

Output tree: `build/validation/native-presentation/e3-menu-captures/` (ignored).

| Capture | SHA-256 |
| --- | --- |
| `user/wolf3d-revive/screenshot-61348225563-0.bmp` | `ef6735d39518db29912fa2633d4a98a0d78c2fe9e0246e742e5ee1c27203329f` |

The E2 startup captures remain the structural main-menu comparison evidence. The E3 capture is the non-main-page composition sample; it is not human approval of spacing or legibility.

The V4 corrective matrix supersedes this single sample with post-preload captures of the episode, difficulty, sound, high-scores, save, load, control, display and pause pages, plus Workshop hotbar and picker, under ignored `build/validation/native-presentation/e2e4-visual/`. The rerun of `test_ui_canvas` (3), `test_ui_composition` (1), `test_presentation` (3), `test_workshop` (1), `test_display` (6) and `test_android` (19) PASS, including a `SANITIZE=1` rerun with no ASan/UBSan finding.

## Open gates

- Owner visual review of every corrected Enhanced page: `NOT RUN` (original geometry `FAIL`).
- Physical Android touch review on device: `NOT RUN`.
