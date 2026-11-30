# Wolf3D Revive: original game and Workshop roadmap

Status: **PROPOSAL, not implementation approval**. Version 0.1, 22 November 2026.

This roadmap adopts Ironclaw3D's milestone -> numbered revision -> acceptance tests -> evidence report -> code review -> merge workflow. The two product workstreams are (A) original IP/content and an independently playable original game, and (B) a first-person Workshop. They share one world representation, native C world-edit operations and content loader. Keep Wolf3D Revive deliberately simpler than Ironclaw3D.

## Non-negotiable decisions

- Preserve the existing playable engine and Classic 4:3 / Enhanced widescreen behaviour until explicitly superseded and regression-tested.
- C11 and SDL3 remain the baseline; use existing CART configuration and rendering approach. No speculative engine rewrite, Vulkan requirement, new modelling system or editor-only game logic.
- Original assets, branding, audio, names, story and distributable maps are mandatory for the new standalone game. Source licensing is a separate question; replacing assets does NOT remove GPL or other upstream obligations. Audit upstream and all redistributable material before claiming release readiness.
- Original game and Workshop use the same versioned map/content model and game-world API. Core authoring operations must work headlessly without SDL UI.
- Workshop is first-person, walk-around building, not a CAD or top-down editor; grid snap, placement preview, bulk wall/room tools and immediate playtest. No free-flight requirement in v1.
- Native C interfaces are the canonical operations. Add scripting only with a future separately approved need.
- A revision or milestone is not 'done' because it compiles or because most tests pass. Record failed/untested gates explicitly. Do not silently weaken gates.
- Scope changes or new format revisions require an explicit decision record and migration tests.
- Target ECWolf-compatible PK3 (ZIP) conventions wherever practical for maps, resources and mods. Compatibility is feature-by-feature, not an automatic promise to execute every ECWolf mod; record supported and unsupported features with fixtures.
- Preserve the live first-person Workshop as the primary authoring interface. Loose files are the editable, hot-reloadable source; PK3 is an import/export/distribution container, not an editor requirement.
- Support both mods that depend on player-installed Wolf3D data and standalone packages with cleared original assets. Mod packages should reference base asset libraries rather than copying protected assets; the R1.5 release gate applies to distributed payloads, not local use of user-owned data.
- Keep one canonical native C world API and versioned world representation. ECWolf-specific formats and definitions are imported/exported by compatibility adapters, never by making Workshop state depend on ECWolf internals.

## Milestones and ordered revisions

Each row is proposed and may be refined by R0 evidence. Each milestone closes only after all its revision reports and the milestone validation report are approved.

| Milestone | Objective | Proposed revisions | Exit gate |
| --- | --- | --- | --- |
| R0 Baseline | Establish reliable baseline and architecture inventory | R0.1 source/build/asset inventory; R0.2 ownership and dependency map; R0.3 deterministic headless CPU harness; R0.4 matched display captures; R0.5 sanitizers/performance baseline; R0.6 CI/check runner; R0.7 baseline acceptance | Repeatable native tests, captured visual baseline, unresolved issues recorded |
| R1 IP separation | Classify and isolate Wolfenstein-specific content | R1.1 licence/provenance inventory; R1.2 symbols/branding/text/audio audit; R1.3 engine vs game boundary; R1.4 legacy-content isolation; R1.5 distributable-asset manifest | Original mode can be developed without pulling restricted/uncleared assets into packages; licences documented |
| R2 Data/content | Shared data-first map and resources | R2.1 versioned map contract; R2.2 validated loader and clear errors; R2.3 named resources and content manifest; R2.4 safe package/loose paths; R2.5 compatibility/migration fixtures; R2.6 headless content validation; R2.7 first playable original-content technical demo | Valid/malformed/old content reliably handled; round-trip and bounded resource tests; technical demo launches without commercial Wolfenstein assets |
| R3 Original game | Deliver independently playable original content | R3.1 identity/concept and art/audio specifications; R3.2 original textures/HUD/menus; R3.3 original characters/weapons/sounds; R3.4 gameplay/data bindings; R3.5 playable campaign slice; R3.6 no-legacy-assets smoke and licence review | Playable original level works from a clean package without proprietary Wolfenstein data |
| R4 World authoring API | Build editor-capable world operations | R4.1 ownership and edit transactions; R4.2 validated tile/door/object mutations; R4.3 placement/snapping policy; R4.4 undo/redo contract; R4.5 headless authoring regression | No UI-only creation capability; gameplay and Workshop share operations |
| R5 First-person Workshop | Minimal walk-around construction | R5.1 mode entry/exit; R5.2 first-person selector and preview; R5.3 place/delete walls; R5.4 drag/extend walls and rectangular room tool; R5.5 doors/props/materials; R5.6 input/display usability | Create a small traversable level without editing files or flying |
| R6 Persistence/playtest | Author/play/return loop | R6.1 map save/load and atomic writes; R6.2 validation and recovery; R6.3 enter playtest from Workshop; R6.4 return with edits preserved; R6.5 resource hot-load safety; R6.6 complete round-trip test | Build -> save -> unload -> load -> play -> return -> edit succeeds repeatably |
| R7 Authoring completeness | Usable level creation workflow | R7.1 player starts and exits; R7.2 enemies/items/secrets; R7.3 selection, delete, copy and undo UI; R7.4 map management; R7.5 accessibility/onboarding; R7.6 user testing | New player can produce and play a valid level with documented workflow |
| R8 Release | Original game and creator distribution | R8.1 pack/export/import; R8.2 content security and compatibility; R8.3 Windows/Linux verification; R8.4 performance and memory limits; R8.5 licensing/credits; R8.6 release acceptance | Reproducible distributable original game + Workshop, clean licence and platform sign-off |

## ECWolf PK3 interoperability contract (R2 through R8)

- **R2.1 map contract:** Define canonical, versioned world/map semantics for game and Workshop, plus explicit mapping/round-trip constraints for the supported ECWolf map subset. The PK3 archive is packaging, not a substitute for defining map data.
- **R2.2–R2.3:** Validate map semantics and resolve named resources/dependencies. Support a declared requirement for player-owned Wolf3D base content without bundling copyrighted game files.
- **R2.4:** Read safe loose directories and PK3-compatible ZIPs with conventional ECWolf paths where feasible. Keep loose-folder authoring/hot reload first-class. Reject path traversal, archive bombs, collisions, invalid references and unsupported content with clear diagnostics.
- **R2.5–R2.6:** Build actual ECWolf compatibility fixtures (basic maps, resources, MAPINFO/XLAT where supported) and test import/export behavior. Treat DECORATE, advanced scripting and engine-specific actors as later compatibility work rather than silently claiming support.
- **R4–R6:** Workshop edits the live world through native C APIs and saves loose map/resources; loading/saving must not require creating a PK3 on each edit. Playtesting must reflect edits without restarting the application.
- **R8.1:** Export the supported Workshop subset as an ECWolf-compatible PK3; verify the output in ECWolf as an external interoperability test before claiming compatibility. Provide actionable warnings or errors for unsupported native features. Users may instead export standalone original-content packages when assets are cleared.
- **Compatibility policy:** Maintain a feature matrix distinguishing archive reading, assets, map structures, MAPINFO, XLAT, actor definitions, load-order/dependencies and exported behavior. Document gaps honestly; no full-ECWolf compatibility claim until demonstrated. Do not copy commercial game data into mods. A base-game-dependent mod may require the recipient's own legal Wolf3D installation.

## R2.7: First Playable Original-Content Technical Demo

**Added:** R1.2 review (23 November 2026). R2.7 follows R2.6.

### Purpose

Prove that the engine can load and run a minimal original game package without any commercial Wolfenstein 3D assets. This is a technical demonstration of the data-driven content pipeline, not a full game.

### Acceptance criteria

| ID | Requirement |
| --- | --- |
| **D01** | Launch without commercial Wolfenstein assets (no WL6 files present) |
| **D02** | Load a simple original map and resources from loose files or PK3 |
| **D03** | Display original walls, sprites and doors in both Classic and Enhanced renderers |
| **D04** | Support movement and collision on the loaded map |
| **D05** | Provide a documented demo launch command |
| **D06** | Include headless tests for loading, validation and invalid packages |
| **D07** | Include a visual smoke test (synthetic capture) |
| **D08** | Preserve Classic 4:3 and Enhanced widescreen renderer behaviour |
| **D09** | Distinguish this technical demo from the larger R3.5 playable game demo |

### Scope notes

- R2.7 is a technical demo, not a game. It proves the content pipeline works end-to-end.
- R3.5 (playable campaign slice) is a separate, larger milestone that builds on R2.7.
- No gameplay changes beyond what is needed to load and display original content.
- No new dependencies or build system changes.

### Dependencies

R2.7 depends on R2.1–R2.6 (versioned map contract, validated loader, named resources, safe package paths, compatibility fixtures, headless content validation). R3.5 depends on R2.7.

## Android port workstream

Android is a platform port of the same engine, not a new product stream or a
separate mobile edition. It is tracked separately from the R0–R8 milestone
proposal because it adds no new game rules. See
[`docs/ANDROID.md`](ANDROID.md) for the full scope, commands, evidence and
honest gate states.

The earlier Android platform revisions are committed on `feature/android-port`;
the independent virtual-controller revision is currently **uncommitted** at
`cedf053 update` with source, test and documentation changes. It replaces the
failed touch overlay with an SDL-only composition pass and shared
drawing/hit-test geometry without changing gameplay rules, menus, HUD,
rendering options or the 70 Hz simulation.

Current evidence: 19 focused Android contracts and 19 sanitizer contracts pass;
engine 41 (1 skipped), config 31 (1 skipped), controls 3 (1 skipped), menu
selection 1, display 5 (2 skipped) and transition audit 4 suites pass. The full
regression is 260 OK, 21 skipped, exit 0. Doctor, desktop build, Android debug
build, transition inventory regeneration and APK verification all pass. A
rebuilt debug APK was installed on authorised Xiaomi device `136026527d84`
(`1340x800`) and produced valid `final-menu-with-controls.png`,
`final-gameplay-classic-4-3.png` and `final-gameplay-enhanced-16-9.png` evidence
with a temporary 25% opacity config. No app config existed after reinstall;
the pushed evidence configs were removed afterwards, preserving app-private
`wl6/`.

Owner visual review, physical multi-finger usability, controller-connected
gameplay/no-overlay evidence, device lifecycle checks, release signing and
storefront work remain `PARTIAL` or `NOT RUN`. No commit, push, merge or remote
mutation was performed for this revision. Do not upgrade the Android port to a
closed milestone on headless, build or screenshot evidence alone.

## Workstream dependencies

R0 gates all implementation. R1 precedes R3 release packaging. R2 is prerequisite for R3 content delivery and R4 edits. R2.7 (technical demo) proves the content pipeline before R3.5 (playable slice). R4 precedes R5 and R6. R5 and R6 meet before R7 usability; R8 follows the exit gates. R3 art production can proceed alongside R4/R5 only after the resource/map contracts are defined. Legacy compatibility is a test goal, not permission to redistribute restricted art.

## Revision contract

Every Rn.m document must specify: purpose, in/out scope, prerequisites, affected modules and C APIs, fixture/asset requirements, acceptance criteria with IDs, validation commands, regression gates, failure injection, measured limits where relevant, review checklist, rollback strategy, and evidence paths. A passing check must reference actual output; planned commands are not results. Separate automated passes from manual visual or fresh-player acceptance.

## Merge/approval rules

1. Create one branch or PR per small revision (or explicitly documented group).
2. Require build, focused test, dependent regression and formatting/diff checks.
3. Report exit codes, environment, exact commands, screenshots/captures and performance context; do not invent performance.
4. Review memory safety, deterministic behaviour, API ownership, packaging/licences and compatibility.
5. Fix findings, rerun impacted checks and update evidence.
6. Mark **PASS / FAIL / PARTIAL / NOT RUN** for each criterion. Block milestone closure on critical FAIL/PARTIAL/NOT RUN.
7. Record exceptions as approved ADRs with their consequences, never silently suppress tests.


## Agent continuity and automation-first development

`AGENTS.md` is the shared entry point for Codex, Gemma/OpenCode and future agents. `docs/automation/PLAYBOOK.md` is the reusable operations register. **Before re-solving a task**, agents must inspect existing scripts, test fixtures, acceptance evidence and documented commands. When a procedure repeats, or will recur predictably, it should become one canonical, tested command or documented manual checklist. Do not duplicate tools or rely on chat context for project state. Every revision must record whether it discovered or automated repeated work and leave a concrete handoff for the next agent. Automation remains bounded, non-destructive and must never silently approve gates, suppress test failures or merge PRs.

## Recommended starting point

Implement **R0.1 first**, based on actual repository source and runtime rather than assumptions. Then author R0.2–R0.7 test fixtures. Do not start IP deletion or a large Workshop UI rewrite first.

Reference methodology: Ironclaw3D docs/M10_VALIDATION.md, docs/M3_VALIDATION.md, tools/test.sh, and docs/ENGINE_MODERNISATION_CHECKLIST.md. These are examples of evidence/reporting; do not copy its renderer, architecture, game features or performance thresholds uncritically.

See [AGENTS.md](../AGENTS.md), [automation playbook](automation/PLAYBOOK.md), [R0 contract](milestones/R0/PLAN.md), [validation design](validation/TEST_STRATEGY.md), [original content/IP](ORIGINAL_CONTENT_AND_IP.md), and [Workshop](WORKSHOP_DESIGN.md).
