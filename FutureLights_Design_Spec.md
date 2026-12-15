# FutureLights — Design Spec

**Final owner name (2026-12-15).**

A clean-room, RackAccess-first interpretation of the Yamaha
TENORI-ON's **sequencer aspect only** (performance modes,
layers, blocks, scales, loop speeds), reimplemented from
Yamaha's published manual behaviour. No sound generation
(TENORI-ON voices/samples are not imported), no effects, no
LED-grid artwork or assets copied. Final name/description
trademark-free (no "TENORI-ON"/"Yamaha" branding) — owner
decision at naming.

Brand: Warrior Audio Labs. Licence GPL-3.0-or-later. Manifest
2.0.0 (Rack ABI major gate). Separate package; build only on
owner go-ahead, after the on-ice ChipDream System unless the
owner reprioritises.

## Research conclusion (2026-12-15)

No TENORI-ON sequencer module exists in the VCV Library
(library search "Tenori" = 0 modules). Only partial
bounce-mode fragments exist (Voxglitch Hazumi — bouncing-ball
triggers heavily Tenori-influenced, no layers/blocks/modes;
JW Bouncy Balls — generic physics CV). A full accessible
interpretation is new ground, not a duplicate.

## Structure (owner decisions 2026-12-15)

- **Layers fixed by mode, hardware-faithful:** 1–7 Score
  (16 steps × 16 pitch rows, loop column playback, chords per
  column), 8–11 Random (entry-ordered points, travelling
  playback, shape rotation), 12–13 Draw (recorded performance
  loops), 14 Bounce (per-column entry-height balls), 15 Push
  (hold-to-evolve sustained note with Evolve CV), 16 Solo
  (hold-to-repeat at division interval).
- **16 Blocks × 16 layers** (full hardware set): Block
  selector + Block CV input switch all layers' patterns
  instantly; per-layer settings shared across blocks; per-block
  tempo stored. Factory demo blocks + Init block.
- **Scale:** one global selector, the 9 hardware scales
  (Ionian default, Dorian, Phrygian, Lydian, Mixolydian,
  Aeolian, Locrian, Chromatic, Okinawa); 16 rows are
  consecutive scale degrees from C3 centre (manual note
  assignments). Row selectors speak actual note names.
- **Transpose:** one global knob −7…+8 semitones (hardware
  range, default 0). **Octave** per layer −5…+5 (stored).
- **Per-layer settings (stored, editor-edited, shared across
  blocks):** Sound Length/gate (10–9990 ms, default 100 ms),
  Loop Speed (1 quarter / 2 eighth / 4 sixteenth default /
  8 thirty-second step lengths; Bounce layer default 8),
  Octave; Score layers also Loop Start/End (1–16, default
  full; block master loop point = Auto default in builder
  freeze).
- **Outputs:** per-layer mono Pitch + Gate pairs (16 pairs,
  grouped by layer; Score chords collapse to highest note on
  the pair) **plus** Poly Pitch + Poly Gate sum (16 channels,
  allocator lowest-free/steal-earliest across all layers'
  simultaneous notes) and a Push Evolve CV output (0–10 V).
- **Inputs:** Clock (sync override), Block CV (quantised
  0–10 V → Block 1–16), Draw record Pitch/Gate per Draw layer,
  Push/Solo performance Pitch/Gate per layer.
- **Panel Mute switch per layer** (16, grouped) for live
  layer muting.
- **Transport:** per-block internal BPM (knob 40–240, default
  75 per manual factory default; edits selected block) with
  Clock-input sync override when patched; Run switch pauses
  retaining position (hardware OK-pause behaviour).

## Mode adaptations (accessible translations)

- **Score:** focused grid editor (Layer/Step/Row selectors +
  Note On-Off switch speaking actual pitch names); sub-loop
  wrap inside Loop Start/End; chords sound on the poly sum,
  highest note on the layer pair.
- **Random:** points stored as Row+Column coordinates in entry
  order (max 64/layer builder freeze); playback advances in
  entry order, interval = loop-speed ticks × Manhattan
  distance between successive points (min 1 step, builder
  freeze); Rotate Shape 90/180/270° context actions transform
  coordinates around the grid centre (32 steps per rotation
  in hardware — builder freeze: discrete rotations only).
- **Draw:** Pitch/Gate record inputs capture notes quantised
  to steps as editable events (Step/Row/Duration, max 64 per
  layer, chords allowed); record continues during playback;
  clear wipes the layer (hardware behaviour); events replay
  through the layer outputs; same events editable in editor.
- **Bounce:** per-column Entry Row (Off = stopped column);
  ball physics at loop-speed ticks: ball falls one row per
  tick from entry height, sounds at the bottom row, period =
  2 × drop distance ticks; columns independent.
- **Push:** hybrid performance — Pitch/Gate inputs (patched
  overrides panel Pitch selector + Hold switch). Hold < 0.5 s
  stops on release; ≥ 0.5 s latches evolving (builder-frozen
  threshold) until same-pitch retrigger or Hold off. Evolve
  CV ramps 0→10 V over 4 s while sounding, falls over 1 s on
  stop (builder constants).
- **Solo:** hybrid performance — Pitch/Gate inputs or panel
  Pitch selector + Hold switch; repeats at the selected
  Interval division (spoken divisions builder-frozen from
  1 step to 8 steps/2 bars exponential list) while held.

## Editing

Focused-cell editor (suite pattern): always-live strip (Run,
BPM, Scale, Transpose, Block, Position status), editor
selectors (Layer, Step/Column, Row, Section), shared
relabelled pool (mode-specific fields), 16 Mute switches.
Housekeeping context menus (faithful hardware Edit set, each
one history-wrapped ModuleChange): Copy Block to…, Clear
Block, Copy Layer to Block…, Clear Layer, Clear All Blocks,
Reset All Blocks.

## Persistence and presets

Module JSON: blocks[16] (tempo + per-layer pattern data:
score grids sparse note lists, random points, draw events,
bounce entries), layerSettings[16] (gate ms, loop speed,
octave, score loop range), panel params (scale, transpose,
selected block/layer, Push/Solo panel controls, mutes).
Presets: Init block + two original demo blocks generated in
code (Score/Bounce-led; Random/Draw-led).

## Clean-room rules (binding)

Original implementation from Yamaha's published manual
behaviour descriptions only. No TENORI-ON firmware, samples,
voices, artwork, or manual text copied; no emulator/other
Tenori-inspired module source read (Hazumi/JW/Bounce64 were
researched by description only, not consulted as code).
Sequencer concepts (modes/layers/blocks/scales) reimplemented
in our own specs/code. Trademark-free final name/description.

Out of scope: internal sound voices/samples, reverb/chorus,
SD/file/song-recording systems, Interior clock/alarm modes,
MIDI (MIDI-Map natively; CV/gate is the interface).
