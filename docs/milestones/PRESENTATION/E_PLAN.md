# Native 640×400 Enhanced presentation correction — E1–E6 plan

Status: **implementation plan; no milestone is complete until its own evidence report exists**. Supersedes the compatibility-only acceptance criteria in R1–R5. Baseline: `42d6280` on `feature/android-port`. No push, merge or remote mutation is part of this workstream.

## Purpose

R1–R5 established a shared 640×400 indexed canvas but predominantly doubled the original 320×200 framebuffer. That infrastructure is retained, but Enhanced presentation is being corrected to a genuinely native 640×400 design surface with independently positioned interface elements. Classic remains the faithful original mode.

## Non-negotiable contracts

- Classic: original 320×200 framebuffer, 320×240 corrected presentation, original geometry, art, HUD, weapon and menu behaviour.
- Enhanced: native 640×400 design coordinates used directly; no automatic 2× coordinate or pixel expansion; independently laid-out menus, compact HUD, scalable weapon presentation and expanded Workshop interface.
- Wall textures and sprites remain at their native asset dimensions; wall textures are exactly 64×64. No HD packs, upscaling, AI art or new texture formats.
- One engine, one renderer, one menu action model, one shared implementation for desktop and Android. The Android touch overlay remains independent and anchored to physical safe area.
- World targets 640×480, 1280×720, 1920×1080 and Auto remain independent of the interface canvas.
- 70 Hz simulation, gameplay rules, maps, saves, SAF import, package identity and launcher icons are unchanged.

## Milestones

| ID | Scope | Exit evidence |
| --- | --- | --- |
| E1 | Audit and consolidate native design-coordinate drawing: rectangles, lines, borders, explicit-scale image blits, text metrics, clipping and odd-pixel primitives. Retain legacy scaling only as explicitly named compatibility operations. | `E1_NATIVE_FOUNDATION.md`, strict tests proving one-pixel and odd-coordinate drawing |
| E2 | Native 640×400 main menu with separated header/menu/footer regions, measured artwork/text bounds, no overlap, all existing entries, native hit-testing and actual menu captures. Classic unchanged. | `E2_NATIVE_MAIN_MENU.md`, Classic and Enhanced menu captures, hit-test tests |
| E3 | Extend native geometry across remaining menus while preserving shared menu actions and keyboard/mouse/gamepad/touch navigation. | `E3_MENU_COVERAGE.md`, focused input and menu tests |
| E4 | Enhanced gameplay composition with compact independently laid-out HUD and independently scalable weapon presentation over the unchanged world renderer. | `E4_GAMEPLAY_COMPOSITION.md`, gameplay/HUD captures, simulation invariance tests |
| E5 | Resolution-aware Enhanced Workshop presentation with larger editor panel/tile picker and fixed 64×64 textures; Classic Workshop preserved. | `E5_WORKSHOP_PRESENTATION.md`, Workshop/tile-picker captures, editing regression |
| E6 | Desktop and Android builds, owned-data captures, regression/sanitizer/performance/memory evidence, honest physical gates and final report. | `E6_VALIDATION.md`, final implementation report |

## Correct acceptance direction

An Enhanced interface that is an exact doubled copy of Classic fails the new native-layout criteria. Pixel-equivalence assertions are retained only for explicitly designated legacy compatibility primitives and Classic visual baselines.

Visual evidence must identify the actual application state, interface mode, world target, aspect, drawable dimensions and overlay visibility. A title-screen capture is never labelled as main-menu evidence. Proprietary WL6 data may be used locally but is never committed.

## Exact next command

Begin E1 by reading the audit results from the source inspection, then implement native primitives before any menu or HUD geometry changes. Run focused tests after each milestone and refresh generated transition documentation only when source line references change.
