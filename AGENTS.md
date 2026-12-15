# FutureLights — project notes

Final owner name/slug (2026-12-15). A
clean-room, RackAccess-first interpretation of the Yamaha
TENORI-ON's sequencer aspect only (six performance modes over
16 fixed layers × 16 blocks, global 9-scale system), from
Yamaha's published manual behaviour. No sound voices/samples,
effects, SD/file systems, or Interior clock modes imported.
Design contract: `FutureLights_Design_Spec.md`; frozen controls:
`FutureLights_Control_Spec.md`; build phases:
`FutureLights_Implementation_Plan.md`; owner ear tests:
`FutureLights_Acceptance_Checklist.md`.

Research note (2026-12-15): no TENORI-ON sequencer module
exists in the VCV Library (search "Tenori" = 0 modules);
only bounce-mode fragments exist (Voxglitch Hazumi, JW
Bouncy Balls) — researched by description only, no source
consulted. This module is not a duplicate.

Suite rules in the workspace root AGENTS.md apply in full
(RackAccess first, standard widgets, creation order = panel
order, real-unit spoken values, append-only enums, manifest
ABI-major gate, mandatory per-build completion cycle). Build
procedure note: the ChipDream System's standing
copy-then-publish authorisation (2026-12-15) applies **only**
to the three ChipDream modules — for this module, GitHub
publish and live-machine copying remain opt-in on the owner's
explicit go-ahead per module, per the default suite rule.

## Clean-room rules (binding)

Original implementation from Yamaha's public manual behaviour
descriptions only. No firmware, voices/samples, artwork, or
manual text copied; no emulator or other Tenori-inspired
module's source read. Final name/description trademark-free
(no "TENORI-ON"/"Yamaha" branding or affiliation claims).

## Key decisions (2026-12-15 design session)

Fixed layer modes (Score 1–7, Random 8–11, Draw 12–13,
Bounce 14, Push 15, Solo 16); full 16×16 blocks; global
9-scale selector; global transpose −7…+8; per-block BPM +
Clock sync; per-layer stored settings (gate ms, loop speed,
octave, score loops); per-layer Pitch/Gate pairs + poly sum +
Push Evolve CV; Draw step-event recording; Bounce entry-height
balls; Push latch ≥0.5 s with Evolve ramp; Solo division
repeats; 16 panel Mute switches; faithful copy/clear editing
suite; Init + 2 demo blocks.

## Mandatory build completion cycle
After every build, without exception: bug sweep + fixes;
behaviour-preserving cleanup with clean rebuild;
accessibility/stability/reliability sweep; safe refinements
re-verified. Only when all pass: manifest ABI-major check,
hash-verified clean install, plain package to default
test-build location; GitHub publish and live-machine copy
only on owner explicit go-ahead/request. Full rule: suite
AGENTS.md `## Mandatory per-build completion cycle`.
