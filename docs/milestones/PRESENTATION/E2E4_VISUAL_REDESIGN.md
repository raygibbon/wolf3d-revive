# E2–E4 corrective visual redesign

Status: **V1–V5 implemented; automated structural, capture and sanitizer checks PASS; owner visual acceptance remains a separate gate (`NOT RUN`)**.

Base: `aaa34a8` (E4). Branch `feature/android-port`. E1 is retained. No merge, push or remote mutation.

## Owner feedback and scope

The owner enabled the E4 Enhanced presentation and reported that it “looks terrible” and that “everything” looks worse than Classic. The E2, E3 and E4 open human-review gates are therefore recorded as **FAIL** for their original geometry, while their automated structural checks remain valid. The V1–V5 specification below supersedes the earlier corrective values.

This document is the working corrective reference. Geometry here supersedes the rejected values in the E2–E4 reports for Enhanced presentation only; Classic geometry is unchanged.

Preserved: native 640×400 Enhanced canvas, original 64×64 wall textures, original artwork, pixel-art aesthetic, high-resolution world renderer, Classic 320×200 mode, all 4:3/widescreen settings, shared desktop/Android implementation, one menu action system, original simulation/timing/maps/saves/SAF/package identity/touch layouts.

Rejected: automatic 2× artwork scaling, HD textures, replacement art, large empty panels, floating red HUD, palette-wide transparency, renderer rewrite.

## Coordinate spaces

| Space | Size / meaning | Owner |
| --- | --- | --- |
| World / simulation | Original raycaster field of view and 70 Hz state | `WL_RENDER`, gameplay |
| Renderer pixels | `640×480`, `1280×720`, `1920×1080`, Auto | `sdl_video.c`, `WL_RenderSnapshot` |
| Original design | `320×200` (Classic framebuffer) | Classic drawing and status bar |
| Enhanced design | `640×400` native canvas | `WL_UI_PRESENT`, `WL_HUD_PRESENT`, `WL_WORKSHOP_PRESENT` |
| Corrected 4:3 | `640×480` logical presentation, DOS pixel aspect | `W3R_UiDesignToPresentation`, aspect fit |
| Physical window / drawable | SDL logical rectangle inside the drawable | `sdl_video.c` |
| Android safe area | Independent overlay after the game pass | `touch_overlay.c` |

`WL_UI_CANVAS.c/.h` owns the explicit transforms (`W3R_UiLegacyToDesign`, `W3R_UiDesignToLogical`, `W3R_UiLogicalToDesign`, `W3R_UiLegacyToCorrected`, `W3R_UiDesignToPresentation`, `W3R_UiFitCorrected`). Enhanced presentation never applies a blanket `×2`; each asset is drawn at an explicit caller-chosen scale.

## Measured WL6 facts

| Asset / metric | Measurement |
| --- | --- |
| `OPTIONSPIC` | 152×48; palette index `0` reserved as background |
| Menu font at scale 1 | 13px high; longest main-menu row 118px |
| Menu cursor | 24×16 |
| Digits / keys | 8×16; palette index `0x97` reserved as background |
| Player face | 24×32; has legitimate `0x00` and `0x97` pixels |
| Weapon icons | 48×24; index `0x97` reserved as background |
| Original `STATUSBARPIC` | 320×40; dominant blue index `0x97` |

Transparency is explicit per asset. `OPTIONSPIC` skips only index `0`; digit/key/weapon-icon draws skip only index `0x97`; faces are opaque so legitimate facial pixels are never removed. No palette-wide rule exists.

## V1 — main menu (implemented)

The title rect is the artwork itself, not an empty header panel.

| Element | Final geometry |
| --- | --- |
| Options artwork | `{168,24,304,96}` = 152×48 at explicit scale 2 |
| Menu panel | `{233,132,174,236}` = 2×12 padding + 24 cursor + 8 gap + 118 text; 12 rows × 18 pitch + 2×10 padding |
| Text x / cursor x | `277` / `245` |
| First row y / pitch | `142` / `18` |
| Footer | `{40,374,560,18}`, inside the 400-row canvas |

The header ends at y=120, the menu panel spans y=132–368 and the footer starts at y=374: no overlap and no clipped instruction row. Native hit-testing and tap-to-row selection use the same geometry. Disabled entries use the deactivated colour and are not selected by taps. The footer hint is compile-time device aware (`__ANDROID__` selects touch wording); desktop keeps keyboard wording.

## V2 — Enhanced HUD (implemented)

The rejected red HUD has been replaced by the original Wolf3D blue status-bar identity. The panel is `{8,348,624,48}`: 48 design rows (12% of the canvas, versus 20% for Classic), no floating panel, no red menu colours, and a blue bevel using original palette indices.

| Cell | Rect | Content |
| --- | --- | --- |
| FLOOR | `{20,352,52,40}` | 2 digits |
| SCORE | `{80,352,104,40}` | 9 digits; supports the 100,000,000 snapshot maximum |
| LIVES | `{192,352,48,40}` | 1 digit |
| PORTRAIT | `{248,352,32,40}` | 24×32 original face, opaque |
| HEALTH | `{288,352,76,40}` | 3 digits plus compact bar |
| AMMO | `{372,352,56,40}` | 2 digits |
| KEYS | `{436,352,72,40}` | two 8×16 key icons |
| WEAPON | `{516,352,112,40}` | 48×24 original weapon icon |

Information order is `FLOOR | SCORE | LIVES | PORTRAIT | HEALTH | AMMO | KEYS | WEAPON`. The 40-row cell keeps the label row (`y+2`, 13px font) and the value row (`y+16`, 16/24px artwork) vertically disjoint. Labels and values use separate rows; explicit separators prevent group overlap. Digits, keys and weapon icons use the known `0x97` background mask, so they no longer create blue rectangles over neighbouring content. Faces keep legitimate artwork pixels. All eight components are inside the panel; numeric maxima fit their measured allocations. Below the panel the transparent canvas lets the world show through, which is intentional.

## V3 — weapon and gameplay viewport (implemented)

Weapon scale is independent of HUD scaling:

```text
weapon_width   = view_height * 5 / 6       (original 1.2 texel aspect, clamped to view width)
weapon_center  = view_height - 0.6 * weapon_width
sprite_bottom  = weapon_center + 0.6 * weapon_width = view_height
```

`WL_HudWeaponWidth()` and `WL_HudWeaponCenterY()` are consumed by `WL_RenderSnapshot()` for Enhanced gameplay. Because the centre is expressed in real viewport coordinates, it follows every Change View size (4–19) and every aspect/target instead of a fixed design Y. The world renderer, sprite transparency rules, chunk selection and all four weapons/frames are unchanged. Classic continues to use its original weapon path and status bar.

## V4 — remaining menus and Workshop (implemented)

Non-main pages keep the original 320×200 action content at scale 1 inside a native bevelled frame, so page actions, navigation and hit-testing are unchanged while the surrounding header/footer stay native:

| Element | Geometry |
| --- | --- |
| Frame | `{148,132,344,224}` |
| Legacy content | `{160,144,320,200}` |
| Header | measured from the page title at `y=24` |
| Footer | `{40,374,560,18}` |

`WL_MenuDesignToLegacy()` maps taps inside the actual blit rectangle; taps outside page content are rejected.

Enhanced Workshop uses the same canvas, primitives and 4:3 fit:

| Element | Geometry |
| --- | --- |
| Header | `{8,8,624,32}` |
| Hotbar | `{8,316,624,80}` |
| Picker | `{204,64,232,252}` |
| Slots / cells | nine 64×64 rects each; hotbar y=322, picker cells start x=220/y=88 |
| Textures | exactly 64×64 indexed pixels, scale 1 |

`WL_WorkshopDesignLayout()`, `WL_WorkshopDesignSlotAt()`, `WL_WorkshopDesignPickerCellAt()` and `WL_WorkshopDesignTap()` consume the same layout as drawing. The hotbar/picker are outside every supported gameplay viewport (largest Change View ends at design y=312), so editing space is not reduced. Android forwards Workshop taps outside controls through `TouchOverlay_SetTapPassthrough()` without switching to menu mode, preserving gameplay controls.

## V5 — cross-platform validation (implemented; device visual gates open)

Desktop and Android share every presentation path. Automated evidence covers Classic/Enhanced menus, all four Enhanced weapons, HUD bounds and maxima, Workshop hotbar/picker and touch paths, and the independent Android overlay. The capture matrix is regenerated from actual post-preload frames through `tests/display_tests.c`.

Fresh evidence:

| Check | Result |
| --- | --- |
| `test_ui_canvas` | PASS — 3 tests |
| `test_ui_composition` | PASS — 1 test |
| `test_presentation` (owned WL6) | PASS — 3 tests |
| `test_workshop` | PASS — 1 test |
| `test_display` (owned WL6) | PASS — 6 tests |
| `test_android` | PASS — 19 tests |
| Same six suites with `SANITIZE=1`, `ASAN_OPTIONS=detect_leaks=0` | PASS — no ASan/UBSan finding |
| `./build/tools/cart build --profile cart-sdl --verbose` | PASS — exit 0 |

Capture outputs (23 distinct BMPs, hash-listed in the evidence summary) are under ignored `build/validation/e2e4-visual-*`/`build/validation/e4-visual-correction/`. They cover: Classic main menu; Enhanced main menu 4:3 and 16:9; all four Enhanced weapons; Enhanced chaingun HUD and 16:9; Enhanced episode/difficulty/sound/high-scores/save/load/control/display/pause pages; Workshop hotbar and picker; Android menu overlay, gameplay baseline and gameplay overlay. Capture evidence is not owner approval.

Android physical-device touch feel, controller hardware, device lifecycle and owner visual acceptance remain `NOT RUN`.

## Invariants preserved

- Classic 320×200/320×240 presentation, framebuffer, fonts and original status bar are untouched.
- Enhanced still uses native 640×400 design coordinates with no automatic doubling.
- Wall pages remain exactly 64×64 indexed pixels; no new assets or replacements.
- One engine, renderer, menu action model and input stream for desktop and Android.
- World targets and aspect fitting remain `640×480`, `1280×720`, `1920×1080` and Auto.
- Simulation, maps, saves, SAF, package identity and touch overlay layout are unchanged.

## Verification and evidence

Exact commands, capture hashes, per-gate states and the fresh logs are recorded by the E4.1 report under `build/validation/e4-visual-correction/` (ignored build artefacts). The structural and capture checks establish geometry, containment and composition; they do not establish aesthetic acceptance.

Owner visual acceptance remains **NOT RUN** until the owner reviews the corrected captures and plays the build.
