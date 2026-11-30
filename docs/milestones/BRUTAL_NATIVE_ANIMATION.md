# Native enhanced animation pack

Status: proposed, not implemented. Reference: ZioMcCall's Brutal Wolfenstein v7.2 (https://www.moddb.com/mods/brutal-wolfenstein-3d/downloads/ziomccalls-brutal-wolfenstein-v72).

Goal: use actual reference animation frames through a user-supplied local asset pack, not port Doom gameplay or its engine. C and SDL3 only. Classic mode stays unchanged; original 64x64 wall textures and world sprite logical canvas remain 64x64. Preserve weapon frame aspect ratio and pivots; weapon source art may be larger. No third-party artwork committed until redistribution rights are verified.

## BA0: Audit and reference inventory
Obtain user-supplied PK3 (extract outer archive if required). Record version, SHA256, credits, per-asset rights, frame names, rotations, offsets, dimensions, durations and state transitions. Inspect DECORATE/ZScript as data/reference only. Never execute imported scripts. Do not assume sprite names or licence. Identify pistol and guard first.

## BA1: Local asset conversion
Build offline importer that consumes explicit frame mapping, extracts PNG frames safely (reject path traversal, symlinks, oversized archives/images), supports PNG offsets and transparency, handles mirrored rotations, preserves pivot during nearest-neighbour resampling to 64x64 logical world sprites. Keep weapon sprites separately anchored. Emit deterministic manifest and local pack. Missing or invalid pack falls back to original art. Keep generated assets outside tracked paths. Test with synthetic fixtures.

## BA2: Native weapon animation
Audit src/engine/WL_AGENT.c, WL_COMBAT.c, WL_DRAW.c, WL_SCALE.c, WL_SPRITES.h. Introduce a presentation-only C animation layer with frame ID, duration, anchor and transition metadata. Implement pistol idle/fire/recovery first; then other original weapons. Fire, ammunition, collision and timing remain authoritative in existing gameplay code. Reload/draw animations only where compatible with original rules; no new gameplay in this milestone. Fixed simulation time, not render frame count. Test frame progression, interruption, missing frames and classic parity.

## BA3: Native enemy animation
Audit WL_ACT2.c, WL_STATE.c, WL_ACTOR.h, WL_SPRITES.h and save-state mapping. Map guard idle/walk/attack/pain/death visual states onto existing simulation states. Preserve directional rotations and canonical save state IDs. Expand to other original actors only after guard validation. Do not alter hitboxes, AI, damage or progression.

## BA4: Rendering and platform integration
Audit WL_DRAW.c, WL_SCALE.c, WL_RENDER.c, ID_PM.c and SDL presentation path. Keep raycasting and 64x64 walls unchanged. Test classic 4:3 and enhanced widescreen; Android asset import from platform-selected file rather than hardcoded paths. Bound memory and loading time; no Doom runtime, WAD dependency or external scripting engine.

## BA5: Acceptance
Use existing combat/classic/engine/demo regression tests plus synthetic pack tests and deterministic frame traces. Compare classic mode with pack disabled. Verify desktop and Android, save/load during animations, correct frame anchors, stable render performance. Capture pistol and guard demonstrations with locally supplied art. Record exact test commands and outcomes. Do not claim asset conversion or implementation complete without evidence.

## Distribution
Review docs/LICENSING.md and docs/ORIGINAL_CONTENT_AND_IP.md. Ship importer and original code only unless each redistributed asset has verified permission. User-provided pack is optional; local use remains subject to applicable rights. Credit source authors and preserve provenance.
