# FutureLights

This is FutureLights, a plugin module for VCV Rack. It is a
very unique sequencer with several distinct modes, allowing
you to sequence modules in innovative and interesting ways. I
designed it because I wanted to add something different to my
sequencer collection. It is 100% compatible with the RackAccess
solution, and should be 100% usable by blind users using screen
readers. It was vibe-coded with AI, OpenCode specifically. I am
not a software developer and I do not claim to be. If you are a
user, feel free to enjoy this module and report any bugs or
errors that you may find. And if you are a developer and feel
that you can contribute in a meaningful way to this project,
then please submit your contributions for review.

An accessible matrix-loop sequencer for VCV Rack, built
RackAccess-first: sixteen layers in six performance modes
(score grid, travelling random points, recorded draw loops,
bouncing balls, hold-to-evolve, and hold-to-repeat) arranged
in sixteen instantly switchable blocks, with a global scale
system and per-layer gate/loop-speed/octave settings. It
outputs per-layer pitch/gate pairs plus a polyphonic sum for
external voices. Original clean-room implementation from
published behaviour documentation; no third-party code, sounds,
or artwork.

## Using with VoiceOver and RackAccess

Transport strip first (Run, block BPM, Scale, Transpose,
Block, spoken Playback Position), then Layer/Step/Row/Section
selectors with a relabelled editor pool whose row controls
speak actual note names under the current scale. Sixteen
panel Mute switches sit below the editor; jack rows follow
(performance/record inputs, then per-layer and poly outputs).
Editing actions (copy/clear blocks and layers, shape rotation)
live in the module context menu, each one undoable step.

Full control list: FutureLights_Control_Spec.md.

## Building from source

Requirements: VCV Rack 2.x and the Rack SDK, GNU Make, C++11.
No extra dependencies.

```
export RACK_DIR=/path/to/Rack-SDK
make            # build plugin
make dist       # create .vcvplugin package
```

Windows: MSYS2 (mingw64) with the Windows Rack SDK. GitHub
Actions builds all four platforms; a tag matching the
`plugin.json` version publishes (MAJOR must match Rack ABI,
currently 2).

## Licence

GPL-3.0-or-later (see LICENSE).
