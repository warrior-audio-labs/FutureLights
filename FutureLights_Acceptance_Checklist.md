# FutureLights Acceptance Checklist (owner ear tests, VoiceOver + Rack)

Restart Rack after install. Patch layer Pitch/Gate pairs to
voices (or use the Poly outputs into one poly synth), Clock
optional (internal BPM runs standalone).

## Editor and blocks

- [ ] Strip speaks Run/BPM/Scale/Transpose/Block; BPM knob
      edits the selected block (switch blocks and tempos are
      recalled). Position status speaks the playing
      block/layer/step as it runs.
- [ ] Layer/Step/Row selectors speak computed note names
      (scale + octave + transpose applied); changing Scale
      (all 9) re-voices rows as labelled; Transpose knob
      −7…+8 shifts everything.
- [ ] Block selector and Block CV input switch all 16 layers'
      patterns instantly; per-layer settings (gate length ms,
      loop speed, octave) persist across blocks.

## Modes

- [ ] Score: grid notes sound per column, chords appear on the
      Poly outputs while the layer pair plays the highest note;
      Loop Start/End wrap inside the range; Gate Length shapes
      note lengths in ms.
- [ ] Random: points play in entry order with distance-based
      timing; Rotate Shape actions transform pitches/timings
      together; editor Point/Row/Column selectors edit points.
- [ ] Draw: with Record on, played Pitch/Gate notes capture as
      step events and loop; editing/clearing events works the
      same as playback assumes; recording continues overdubbing
      during playback.
- [ ] Bounce: balls sound at the bottom row with periods from
      entry height per column; Entry Off silences a column;
      columns run independently.
- [ ] Push: short hold stops on release; long hold (≥0.5 s)
      latches evolving with Evolve CV ramping 0–10 V; same-
      pitch retrigger or Hold off stops it. Works from gate
      input and panel controls.
- [ ] Solo: held gate/Hold repeats the pitch at the selected
      Interval division; Sound Length gates repeats.

## Performance, editing, outputs

- [ ] Mute switches silence individual layers live without
      disturbing their data or other layers.
- [ ] Copy Block/Layer, Clear Block/Layer, Clear All, Reset
      All, and Rotate actions each undo in one step and behave
      as labelled (copies diverge under later edits).
- [ ] Clock patched: tempo follows measured clock (BPM knob
      overridden); unpatched: internal per-block BPM resumes.
- [ ] Demo blocks play coherent original patterns showcasing
      Score/Bounce and Random/Draw; Init block is empty.
- [ ] Full tab walk in panel order with specific names; panel
      audit clean; no dead controls.
