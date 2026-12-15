# FutureLights — Implementation Plan

Build plan for `FutureLights_Design_Spec.md` +
`FutureLights_Control_Spec.md` (frozen 2026-12-15, working title
— owner renames at end of design, before build). Sources:
Yamaha TENORI-ON public manual behaviour only (performance
modes, scales, transpose/loop-speed/sound-length ranges —
facts/functional behaviour rewritten in our specs). No
firmware, samples, voices, artwork, or manual text copied; no
other Tenori-inspired module's source read (Hazumi/JW/Bounce64
researched by description only). Build only on owner go-ahead;
compile per phase; mandatory per-build completion cycle;
owner build procedure for this module: sweeps pass → install →
test-build + live-machine copies → GitHub publish (standing
authorisation recorded in AGENTS only if owner extends it —
default suite rule applies until then: publish/live copy only
on explicit go-ahead).

## Phase 0 — manual verification (done 2026-12-15)

Scales/note assignments, transpose −7…+8, loop speeds
1/2/4/8 defaults (Bounce 8), sound length 10–9990 ms default
100, octave −5…+5, score loop points, tempo default 75 —
all pinned in the Control Spec. Remaining builder constants
(rotation centre, bounce period formula, Push timings, Solo
division list, poly allocator) are frozen in the Control Spec
as builder freezes; constants tunable by ear tests.

## Phase 1 — Scaffold, data model, JSON

- Suite scaffold (renamed at naming step); `plugin.json`
  2.0.0 ABI gate; model registration.
- Params per Control Spec (44): strip, editor selectors,
  11-slot pool, 16 mutes, record switches, Push/Solo panel
  controls. Inputs 10, outputs 35.
- Data model: blocks[16] (tempo + per-layer pattern data),
  layerSettings[16]; JSON schema with clamped loads and
  sparse score-grid storage; next-free/append helpers for
  Random points and Draw events (max 64 each).

## Phase 2 — Editor (focused-cell) + status

- Strip always live (Run/BPM-block/Scale/Transpose/Block/
  Position). BPM knob edits selected block tempo (quantity
  reads block tempo; selector changes reload it).
- Layer/Step-Column/Row/Section selectors load stores per
  mode fields (Control Spec pool mapping); all row selectors
  speak computed note names under scale+octave+transpose.
- Position status quantity updated in widget step from the
  playback cursor (block/layer/mode/step), locked (no data
  writes).
- Push/Solo panel controls (pitch selectors speak computed
  notes; Hold switches mirror latch/active state).

## Phase 3 — Playback engine

- Step/clock engine: per-block BPM, Clock measurement/EMA
  override, per-layer loop-speed scaling, Run pause retaining
  positions.
- Score (grid + sub-loops, layer pair highest-note, poly
  allocator), Random (entry order, Manhattan-distance delays,
  rotation transforms), Draw (record capture quantised +
  event playback), Bounce (ball physics per column), Push
  (latch + Evolve CV), Solo (division repeats).
- Block switching (selector + quantised Block CV, positions
  reset), layer mutes, scale/transpose pitch mapping.

## Phase 4 — Editing suite (context menus)

- Copy Block to…, Clear Block, Copy Layer to Block…, Clear
  Layer, Clear All Blocks, Reset All Blocks, Rotate Shape
  90/180/270 (Random layers) — each one history-wrapped
  ModuleChange, clamped, target submenus for block copies.

## Phase 5 — Panel, artwork, audit

- Panel per Control Spec coordinates; SVG generated from
  final coordinates; labels for strip, editor, mute row,
  performance inputs, layer jack rows.
- Audit gate: bounds/overlaps, strict (y,x) creation order,
  labels, dead-control scan, editor-pool naming audit per
  mode/section, JSON clamping audit.

## Phase 6 — Verification and packaging

- Clean build; Rack Scanner (target 0 blockers/warnings;
  sequencer status control present by design).
- Python replica spot-checks: scale row→MIDI tables (all 9
  scales vs manual assignments), transpose/octave mapping,
  score sub-loop wrapping + chord poly allocation traces,
  Random distance delays + rotation transforms, Draw capture
  quantisation + event playback, Bounce periods per entry,
  Push latch/ramp timings, Solo division repeats, block CV
  quantisation, tempo/clock EMA, editing ops (copy block/
  layer divergence, clears, reset), JSON round-trips.
- Presets: Init + 2 demo blocks generated in code
  (schema-validated, original patterns).
- Mandatory completion sweeps (manifest ABI gate);
  hash-verified install; plain packages to test-build
  location (+ live-machine and GitHub publish only per the
  owner's ChipDream-style standing instruction if extended
  to this module in writing, else on explicit go-ahead).
  Owner ear tests per Acceptance Checklist.
