# FutureLights Amendment: Colundi Scale + Drum Sequencing (v2.1.0)

Owner go-ahead 2026-12-15 (both additions approved in one build).
Amends the frozen Control Spec by appending only: no existing
ParamId/OutputId is renumbered or removed; existing patch values
keep their meaning. Manifest 2.0.0 -> 2.1.0.

## 1. Colundi scale (appended scale index 9)

- Reuses the exact Quant8 Colundi table (owner-supplied
  `Colundi.scl`, Tubbutec/colundi.net attribution): implicit
  degree 0 plus 37 cents values from the 10.8 Hz base, 38 degrees
  total. Cropped attribution note lives in `NOTICE`-style comment
  in code.
- FutureLights has 16 rows, so the 16 rows map to 16 consecutive
  degrees ending at the 440 Hz reference degree (table indices
  13..28): approximately 147.8, 172.1, 210.4, 221.2, 264.0, 293.0,
  342.0, 396.0, 404.0, 408.0, 410.0, 413.0, 416.0, 417.0, 420.8,
  440.0 Hz at Octave 0 / Transpose 0.
- Row pitch volts are computed from frequency:
  `volts = log2(10.8/261.6255653) + cents/1200 + layerOctave
  + transposeSemitones/12`. Layer Octave and global Transpose
  therefore still apply as multipliers, as with other scales.
- Spoken row names for Colundi are frequencies (e.g. "Row 16:
  440 Hz") instead of note names, in the Row selector, editor
  pool readbacks, Bounce column/entry readbacks, and Push/Solo
  pitch selectors.
- Draw-mode recording snaps incoming pitch to the nearest row
  by absolute voltage distance (works for every scale; previously
  rounded through integer MIDI).

## 2. Score grid indexing fix (bug found in pre-build sweep)

v2.0.0 as shipped had the Score editor writing cells as
`[row][step]` while playback read `[step][row]`, and playback
incremented the step position before reading (skipping step 1,
reading one past the 16-step bar on the last step). Canonical
orientation is now `[step][row]` everywhere (editor, playback,
JSON), 0-based steps, read-then-increment with loop wrap.
Patches whose grids were written through the v2.0.0 editor have
transposed grids; JSON-written grids (same file format) were
already canonical. No migration: v2.0.0 shipped 2026-12-15.

## 3. Per-layer Output Mode (Layer Settings, pool switch)

- New LayerSettings field `outputMode`: 0 = Pitch/Gate
  (unchanged melodic behaviour), 1 = Drum.
- Drum mode: gate outputs emit a fixed 10 ms trigger at onsets
  (Sound Length ignored for gate duration; Draw-event durations
  still govern Draw layers in steps); mono Pitch outputs for
  layers 1-14 hold the constant bottom-row tuning voltage
  instead of following pattern rows. Push/Solo pitch behaviour
  unchanged (their pitch is the performance source).
- Poly Pitch/Gate outputs carry row pitches in both modes
  (sample-selection use), with Drum-mode gate lengths.

## 4. Accent / Ghost notes + Accent outputs

- Score cells gain levels: 0 Off, 1 On, 2 Ghost, 3 Accent. The
  editor pool switch (now a snap selector, same param id) cycles
  the four values with spoken names. JSON score cells become
  triples `[step, row, level]`; the reader accepts legacy pairs
  (level = On), and the writer's triples remain readable by
  v2.0.0 readers (first two elements).
- 16 new outputs appended: Layer 1-16 Accent Output, panel row
  y=255 in the previously empty band. While a layer's gate
  sounds, its Accent output carries the hit level: Ghost 3 V,
  On 6 V, Accent 10 V (velocity-style). Non-Score modes emit the
  normal 6 V level on onsets. Score layers 1-7 use the strongest
  level present in the sounded column (Accent > On > Ghost).

## 5. Choke groups (Layer Settings, pool Knob 3)

- New LayerSettings field `chokeGroup`: 0 None, 1-3 groups.
- When a layer with a group sounds (Score column onset or any
  layerOnset), every other layer in the same group has its gate
  cut immediately and its poly notes released. Push (continuous)
  does not trigger chokes (documented builder freeze).

## 6. Swing knob (appended param, strip x=430 y=38)

0-75%, default 0. Successive layer steps alternate duration
(1+s)/(1-s) pairs, preserving pair totals; implemented per layer
via a step-parity flip in the step accumulator. Push/Solo
timing is not swung (documented).

## 7. Drum kit templates (context menu)

"Load Drum Kit Template" submenu: House Kit / Breakbeat Kit /
Minimal Kit. Each clears Score layers 1-4 grids in the current
block, writes a starter rhythm (kick/snare/closed hat/open hat
with Ghost/Accent markings), sets layers 1-4 to Drum output
mode, puts both hat layers in choke Group 1, and unmutes layers
1-4. One history ModuleChange per template load.

## Compatibility summary

- ParamIds: one appended (SWING_KNOB). OutputIds: 16 appended
  (accent row). Scale selector range extends 0..8 -> 0..9
  (appended "Colundi"); saved values 0-8 unchanged.
- LayerSettings JSON gains outputMode/chokeGroup (defaults 0).
- Score JSON triples; legacy pairs load as On.
- Editor Switch param range 0..1 -> 0..3 (same id; widget
  CKSS -> snap knob). Values 0/1 keep their meaning.
