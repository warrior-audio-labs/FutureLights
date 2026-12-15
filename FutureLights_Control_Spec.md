# FutureLights Control Spec (frozen build contract)

Frozen 2026-12-15. Implements `FutureLights_Design_Spec.md`
(owner decisions 2026-12-15). Final owner name/slug
`FutureLights`. Manifest
2.0.0 (Rack ABI major gate). Sources verified 2026-12-15:
Yamaha TENORI-ON manual (performance modes pp.15–21, Master
Scale p.44 nine scales + note assignments, Master Transpose
−7…+8 p.45, Master Loop Speed 1/2/4/8 p.45, Sound Length
10–9990 ms default 100 p.25, Octave −5…+5 p.26, Score Loop
Point p.27, tempo factory default 75).

## Panel format

Focused editor, 720 × 380 panel (SVG 243.8 × 128.5 mm).
Creation order = strict (y, x). Knobs/selectors r14 (editor
pool snap knobs r14), switches/jacks r11.

Param IDs in config order (44):
RUN_SWITCH, BPM_KNOB, SCALE_SELECTOR, TRANSPOSE_KNOB,
BLOCK_SELECTOR, POSITION_STATUS,
LAYER_SELECTOR, STEP_COLUMN_SELECTOR, ROW_SELECTOR,
SECTION_SELECTOR, EDITOR_SELECT_1..3, EDITOR_SWITCH_1,
EDITOR_KNOB_1..7 (11 pool), MUTE_1..16 switches (16),
DRAW1_RECORD_SWITCH, DRAW2_RECORD_SWITCH,
PUSH_PITCH_SELECTOR, PUSH_HOLD_SWITCH,
SOLO_PITCH_SELECTOR, SOLO_INTERVAL_SELECTOR, SOLO_HOLD_SWITCH.

Strip y=38: Run x=40; BPM x=95; Scale selector x=160;
Transpose knob x=230; Block selector x=300; Position status
x=360 (locked quantity, widget-step updated, speaks e.g.
"Block 3 Layer 9 Random Point 5").
Editor row y=82: Layer selector x=60; Step/Column x=140;
Row x=220; Section selector x=320.
Pool band y=125: slots x=55+i·53 (Select 1–3, Switch,
Knobs 1–7), relabelled per Layer mode + Section. The Section
selector has exactly two values for every layer:
0 = Mode Data (Grid/Points/Events/Entries below),
1 = Layer Settings:
- Score (Grid): Note switch (On/Off at Row×Step) — pool
  selectors: Row note name (readback), Step.
- Score (Layer Settings): Gate Length knob (ms),
  Loop Speed selector (1/2/4/8), Octave selector (−5…+5),
  Loop Start selector, Loop End selector.
- Random (Points): Point order selector (entry index),
  Row selector (note name), Column selector (1–16).
- Random (Layer Settings): Gate Length, Loop Speed, Octave.
- Draw (Events): Event selector (index), Step selector,
  Row selector (note name), Duration selector (steps).
- Draw (Layer Settings): Gate Length, Loop Speed, Octave.
- Bounce (Entries): Column selector (speaks pitch),
  Entry Row selector (Off + rows, speaks entry note name).
- Bounce (Layer Settings): Gate Length, Loop Speed, Octave.
- Push/Solo (Mode Data): no pool fields — performance is
  governed by the strip Pitch/Interval/Hold controls and the
  CV/gate inputs; pool slots speak "Not applicable".
- Push/Solo (Layer Settings): Gate Length, Loop Speed
  (Push ignores Loop Speed — hardware), Octave (Push/Solo
  pitch sources are panel/CV, octave applies to panel pitch).
Mute row y=168: Mute switches x=35+i·40 (16), labels 1–16.
Performance inputs y=205: Draw1 Pitch x=60, Gate x=95;
Draw2 Pitch x=140, Gate x=175; Push Pitch x=230, Gate x=265;
Solo Pitch x=320, Gate x=355; Clock x=430; Block CV x=465.
Output rows: Pitch row y=285: layer Pitch outs x=30+i·34
(16), Poly Pitch x=600. Gate row y=330: layer Gate outs
x=30+i·34, Poly Gate x=600, Push Evolve CV x=645.
Main strip has no audio outputs (CV/gate module).

## Inputs/outputs

Inputs (10): CLOCK_INPUT, BLOCK_CV_INPUT,
DRAW1_PITCH_INPUT, DRAW1_GATE_INPUT, DRAW2_PITCH_INPUT,
DRAW2_GATE_INPUT, PUSH_PITCH_INPUT, PUSH_GATE_INPUT,
SOLO_PITCH_INPUT, SOLO_GATE_INPUT.
Outputs (35): LAYER1_PITCH_OUTPUT … LAYER16_PITCH_OUTPUT,
LAYER1_GATE_OUTPUT … LAYER16_GATE_OUTPUT, POLY_PITCH_OUTPUT,
POLY_GATE_OUTPUT, PUSH_EVOLVE_OUTPUT. No lights (Position
status replaces visual feedback).

## Engine rules (builder freezes)

- Clock/step: internal BPM per block (40–240, default 75);
  step duration base = quarter-note at BPM ÷ 4 (sixteenth).
  Patch Clock: Schmitt edges measured (EMA period, last held);
  step clock follows measured tempo. Layer Loop Speed value
  v ∈ {1,2,4,8} scales that layer's step duration by 4/v
  (default 4 = base steps; Bounce layer default 8). Run off
  pauses all layer positions mid-step (hardware pause).
- Pitch mapping: Row r (1 = bottom/lowest) → scale degree
  r−1 from C3 (MIDI 60 centre at Octave 0, Transpose 0) using
  the global scale's cumulative intervals (manual p.44 note
  assignments; Chromatic = semitone rows; Okinawa per manual
  table); + layer Octave×12 + global Transpose semitones →
  V/Oct = (midi−60)/12 relative C3 = 0 V builder freeze.
  Row selectors speak the computed note name (e.g. "Row 9
  C4") including octave/transpose.
- Score: at each layer step, all active grid notes in the
  column within Loop Start..End sound: layer pair plays the
  highest active pitch (gate = Sound Length ms from onset,
  retriggered per step the note is present), every active
  note enters the poly allocator (lowest-free channel,
  steal earliest-started, note-off at gate expiry).
- Random: points advance in entry order; delay between
  point i and i+1 = layer step duration × Manhattan distance
  between their (row, col) coordinates, minimum 1 step.
  Rotate Shape actions transform stored coordinates 90/180/
  270° about centre (8.5, 8.5), clamped to grid.
- Draw: while layer Record switch on, Pitch/Gate onsets are
  captured quantised to the nearest layer step as events
  (step, row = nearest scale degree to incoming pitch under
  current scale/transpose, duration steps from gate length),
  max 64 events (oldest overwritten — builder freeze);
  playback emits events at their steps through layer pair +
  poly allocator; editor edits same event list.
- Bounce: per column ball state (row position, direction);
  each layer tick (loop-speed-scaled step tick) ball moves
  1 row toward bottom; reaching bottom row emits note
  (column pitch) and reverses; entry row = start/max row;
  Entry Off column silent. Period = 2×(entryRow−1) ticks.
- Push: active pitch source = CV input if patched else panel
  Pitch selector (scale degree + octave/transpose applied to
  panel pitch; CV pitch used as-is). Gate held ≥ 0.5 s
  builder threshold latches after release; Evolve CV ramps
  0→10 V over 4 s while sounding (including latched), falls
  over 1 s on stop; same-pitch retrigger or Hold off stops.
  Panel Hold switch mirrors latch state.
- Solo: while active (gate input high, else panel Hold on),
  retriggers current pitch every Interval division
  (selector list in steps: 1/32-note = 0.125 step builder
  freeze — pinned list [1/8, 1/4, 1/2, 1, 2, 3, 4, 6, 8, 12,
  16, 24, 32, 48, 64] layer-steps, spoken as fractions of a
  step/bar equivalents in code comments); Sound Length gates
  each repeat.
- Block CV: quantised 0–10 V → blocks 0–15 (round(v/10×15));
  Block selector/BPM knob edit the selected block; switching
  blocks recalls tempo and resumes layers at their stored
  positions reset to step 1 (builder freeze: positions reset
  on block switch, hardware switches patterns instantly).
- Echo of hardware: layers muted stop advancing and output
  0 V pitch/gate (poly notes released). All inputs sanitised;
  stored numbers clamped on JSON load.

## Persistence

Module JSON: `blocks`[16] each {`tempo`, layers: score grids
as sparse [step,row] lists per Score layer, random points
per Random layer, draw events per Draw layer, bounce
entries[16] per Bounce layer}; `layerSettings`[16] {gateMs,
loopSpeedIdx, octave, loopStart, loopEnd}; panel params
(scale, transpose, block, layer selectors, mutes, Push/Solo
panel controls, record switches). Presets: Init (empty
block) + 2 demo blocks as separate preset files generated
in code (original patterns).

## Manifest

Working slug `FutureLights`, name "FutureLights", version
2.0.0, tags ["Sequencer", "Utility"] (confirm at build).
Renamed at end of design.
