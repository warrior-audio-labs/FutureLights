# FutureLights MemoryWrites (final owner name 2026-12-15)

Project folder `FutureLights` created 2026-12-15. TENORI-ON-
inspired sequencer (sequencer aspect only; no voices/samples/
effects imported). No build started; build only on owner
go-ahead after naming. Note: ChipDream System builds are
currently ON ICE by owner decision — this module's build
priority against them is the owner's call at go-ahead time.

- RESEARCH 2026-12-15: Yamaha TENORI-ON features beyond the
  sequencer (253 PCM voices + 3 user samples, reverb/chorus,
  SD song/sample files, MIDI sync, Interior clock/alarm) were
  catalogued from the public manual and explicitly NOT imported.
  VCV Library check: search "Tenori" = 0 modules — no existing
  TENORI-ON sequencer module. Closest partials: Voxglitch
  Hazumi (bounce-only, heavily Tenori-influenced), JW Bouncy
  Balls (generic physics), pages64 Bounce64 (bounce-mode
  project, not in Library). Forum mention of an unbuilt
  Voxglitch Tenori-style idea is not a shipped module.
- DESIGN SESSION 2026-12-15 (owner decisions): fixed layer
  modes (Score 1-7, Random 8-11, Draw 12-13, Bounce 14, Push
  15, Solo 16); full 16 blocks x 16 layers with Block CV;
  global 9-scale selector (Ionian default); global transpose
  -7..+8; per-block BPM 40-240 (default 75) + Clock sync;
  per-layer stored settings (gate 10-9990ms default 100,
  loop speed 1/2/4/8 default 4 / Bounce 8, octave -5..+5,
  Score loop ranges); outputs per-layer Pitch/Gate pairs +
  poly sum (16ch allocator) + Push Evolve CV; Draw records
  step-quantised events (max 64/layer) from Pitch/Gate and is
  editor-editable; Random points with Manhattan-distance
  timing + rotate actions; Bounce entry-height balls; Push
  latch >=0.5s with Evolve ramp 4s/1s; Solo division repeats;
  16 panel Mute switches; faithful copy/clear editing suite;
  Init + 2 original demo blocks.
- CLEAN-ROOM BINDING: Yamaha public manual behaviour only;
  no firmware/samples/voices/artwork/manual text; no
  emulator/other-module source consulted; trademark-free
  final name (owner at end of design).
- Full design set written 2026-12-15 (Design/Control (Phase 0
  pinned from manual)/Implementation/Acceptance/AGENTS/README
  skeleton) under working title FutureLights; owner review +
  naming next.
- NAME FINAL 2026-12-15 (owner): module called **FutureLights**
  (slug `FutureLights`). Folder/files/docs renamed from the
  LoopMatrix working title. Owner description still pending
  in README. Build only on owner go-ahead.
- OWNER DESCRIPTION LOCKED 2026-12-15: FutureLights owner
  description (spelling-corrected with owner approval) is at
  README.md line 3. Do not alter owner wording.
- ON ICE 2026-12-15 (owner decision): FutureLights documents
  complete and up to build standard, ready to build at go-ahead
  — parked for now. Resume only on owner word.
- BUILD PROGRESS 2026-12-15 (owner go-ahead, checkpoint): FutureLights engine+panel implemented per frozen spec (6 modes, 16x16 blocks, poly allocator, editor sync, JSON). Panel audit clean (89 widgets), spotchecks pass, scanner 0 blockers (1 RS-W03 label-proximity heuristic warning accepted — labels verified by audit; 2 suggestions: status-field heuristic false positive (Position status param exists), empty band y205-285 by design).
- BUILD COMPLETE+PUBLISHED 2026-12-15 (owner go-ahead): FutureLights v2.0.0 built phased (scaffold/engine/panel) with checkpoints. Panel audit clean (89 widgets), spotchecks pass, scanner 0 blockers (1 RS-W03 label-proximity heuristic accepted; suggestions only otherwise). Installed hash-verified 28ea8e9b...7d86; copies to test-build (FutureLights/) + live-machine (FutureLights/); GitHub warrior-audio-labs/FutureLights v2.0.0 (4 assets). Appended to Battlestation in v1.9.11. Restart Rack; owner ear tests pending per checklist.
- PUBLISHED 2026-12-15 (owner explicit go-ahead): live-machine copy hash-verified; GitHub warrior-audio-labs/FutureLights v2.1.0 (4 assets); Battlestation v1.9.13 refreshed with FutureLights-2.1.0 packages (240 assets verified).
