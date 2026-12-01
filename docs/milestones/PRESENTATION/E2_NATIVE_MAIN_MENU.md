# E2 — Native Enhanced main menu

Status: **automated structural checks PASS; original visual result REJECTED by owner; corrective geometry in [E2E4_VISUAL_REDESIGN.md](E2E4_VISUAL_REDESIGN.md)**.

Base: `88cef6a` (E1). Branch `feature/android-port`. No merge, push or remote mutation.

> **Corrective supersession.** The original header/menu/footer geometry below
> was rejected by the owner. Final values are in
> [E2E4_VISUAL_REDESIGN.md](E2E4_VISUAL_REDESIGN.md): OPTIONSPIC `{168,24,304,96}`
> at scale 2, panel `{233,132,174,236}`, text x `277`, cursor x `245`, first row
> y `142`, pitch `18`, footer `{40,374,560,18}`.

## What changed

- Added `src/engine/WL_UI_PRESENT.c/.h`: one native 640×400 composition module. The Enhanced canvas is now rebuilt from shared menu state rather than from a nearest-neighbour copy of the 320×200 framebuffer.
- Main menu uses an independent design geometry. The final measured geometry is recorded in the corrective cross-reference above; the original E2 header/menu values are superseded.
- Header, menu and footer are separated by explicit gaps. `WL_MainMenuDesignRowRect()`, `WL_MainMenuDesignHitTest()` and `WL_MenuSelectRowDesign()` consume the same geometry used for drawing, so native taps match native rows.
- Enhanced text and picture drawing uses the E1 native design helpers (`VW_DrawDesignString`, `VWB_DrawDesignPic`) with explicit scale. Original WL6 chunks and fonts are reused; no new assets are added.
- Legacy mirroring was removed from `ID_VH.c` primitives and full-screen art invalidation from `ID_CA.c`. The old doubling helpers remain only as named compatibility operations and are no longer part of Enhanced presentation.
- `sdl_video.c` enables the canvas for Enhanced menu-like states, calls `WL_UiPresentEnhanced()` instead of `W3R_UiCanvasEnsureBase()`, sets the UI texture blend mode for the design layer, and routes Enhanced taps through logical→design→`VirtualInput_HandleDesignTap()`.
- Other non-gameplay pages use a centred native panel `{x=160,y=150,w=320,h=200}` with an explicit 1× legacy framebuffer blit. This preserves all existing page actions and keyboard/pad navigation while keeping the page visually separated from the new header/footer; full native design hit-testing for those pages is extended and evidenced in E3.

## What did not change

- Classic 320×200 drawing, font metrics, menu state machine, saves, maps, simulation or world renderer.
- The Classic tap path and original `WL_MainMenuGeometry()`.
- Android overlay layout, SAF/package identity or controller handling.

## Verification

| Check | Result |
| --- | --- |
| `python3 -m unittest discover -s tests -p test_ui_canvas.py -v` | PASS — 3 tests |
| `python3 -m unittest discover -s tests -p test_ui_composition.py -v` | PASS — 1 test |
| `python3 -m unittest discover -s tests -p test_display.py -v` | PASS — 4 tests, 2 owned-data skips |
| `./build/tools/cart build --profile cart-sdl --verbose` | PASS |

The composition oracle now asserts that the Enhanced canvas is **not** a doubled Classic copy, checks native row geometry/hit-testing, checks header/menu/footer separation and verifies Classic fallback/re-enable.

## Rendered evidence

Captured with owned local WL6 data; no proprietary data or generated capture is staged:

```sh
XDG_DATA_HOME=<isolated-dir> SDL_VIDEODRIVER=dummy SDL_RENDER_DRIVER=software SDL_AUDIODRIVER=dummy \
  build/cart-sdl/linux/wolf3d-revive --data <owned-WL6> --menu --no-audio --frames 1 \
  --capture <out>/<mode>-main.bmp
```

Output tree: `build/validation/native-presentation/e2-menu-captures/` (ignored).

| Capture | SHA-256 |
| --- | --- |
| `classic-main.bmp` | `df4e5dc8a4199acab7ef769598dcd0c8cb2fc3179ccf2dfcec59cf7861e10d7c` |
| `enhanced-main.bmp` | `f5cb77b6f3b64981b64cfe4480d88e84d065f31dab4f9ae8938d77305d55ee59` |

Different hashes establish that the two modes are no longer the same 2× image. Pixel/geometry assertions establish the structural difference; these captures are evidence for, not a substitute for, human visual review of legibility and spacing.

## Corrective verification

The V1–V5 rerun used owned WL6 data: `test_ui_canvas` (3), `test_ui_composition` (1), `test_presentation` (3), `test_workshop` (1), `test_display` (6) and `test_android` (19) all PASS, including a `SANITIZE=1` rerun with no ASan/UBSan finding. The post-preload capture matrix includes `v1-classic-main-menu-4x3`, `v1-enhanced-main-menu-4x3` and `v1-enhanced-main-menu-16x9` under ignored `build/validation/native-presentation/e2e4-visual/`.

## Open gates

- Owner visual review of the corrected main menu: `NOT RUN` (original geometry `FAIL`).
- Physical Android touch review: `NOT RUN`.
