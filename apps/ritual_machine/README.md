# The Ritual Machine

A polyphonic synthesizer and sampler on one ESP32-S3, the first instrument built on the repo's library
([framework/README.md](../../framework/README.md)): a modular rack, a six-op FM synth and a 32-voice Strings synth in one section,
64 sample pads in the other, RGB keys. It runs on the first prototype (HWV1, a 128 x 128 OLED), on the second (HWV2, GRV-mini, its
128 x 160 colour screen), in a desktop window that draws either board, and in a web page.

**Status: beta 3.0** (pre-release), for the second prototype (HWV2). Play it in a browser with the
[web simulator](https://sevenist.github.io/SevenistSynth_RitualMachine/sim/), put it on the machine with the
[web installer](https://sevenist.github.io/SevenistSynth_RitualMachine/install/), or take the files from the
[releases page](https://github.com/sevenist/SevenistSynth_RitualMachine/releases).

## The instrument

A synth and a sampler, one switch away from each other. Each has a second section for playing live: macros, the joystick, quick pages.

| | |
| --- | --- |
| **Modular rack** | Up to 24 modules wired freely as a graph: any audio into any module, the effects running once on the voices' sum. Mono, paraphonic or polyphonic, up to 8 voices. |
| **Six-op FM** | DX7-style engine: 32 algorithms, 128 patches, every operator editable on the machine. Because why not. |
| **Strings** | Up to 32 voices. Detuned oscillator pairs, key-tracked low-pass, three-tap ensemble chorus on the bus. One key can play up to 4 voices, each with its own pitch, detune, low-pass offset, level and pan, shown as boxes on the map. |
| **Pads** | 64 sample pads in 4 banks, 8 voices, streamed from the TF card. Loops with crossfade, choke groups, starts on the beat, three FX chains. |

- **Oscillators**: 6 classic waves, 21 engines written for it (Karplus string, modal, FM, wavefolder, supersaw, vowel,
  additive, dust, string machine, Gendy, Roessler chaos, cellular automaton, pulsar, tonewheel, FOF, wave terrain, scanned,
  wind, foley, bytebeat, subharmonics) and 47 models from Mutable Instruments' Braids and Plaits.
- **Filters and shaping**: 9 filter types (12 / 24 dB, ladder, notch, all-pass ...), 14 saturation modes (with bit crush and sample-rate reduction after any of them), a comb resonator,
  a transient shaper.
- **Modulation, at audio rate**: LFOs, envelopes with curves, a multi-stage envelope, a 4-lane motion sequencer, velocity,
  an envelope follower on any audio (or a gate from it), random, note follow, and modules that work on a modulation: slew, math,
  functions, range, a pitch quantizer. Every effect's mix is a target too. LFOs and the timed effects can follow the tempo.
- **Effects**: delay, plate and FDN reverbs, chorus, ensemble, phaser, flanger, tremolo, EQ, compressor, ring modulator, looper,
  FFT spectral effects (freeze, gate, pitch, robot, whisper), cabinet convolver, glitch (repeat, reverse, stop), gain, a four-input mixer, a limiter;
  an output limiter (SETUP > MACHINE > Limit) brings the line out up to the level of other synths.
- **Sequencers**: six types for the synth (Poly, Classic, Euclid, Snake, Bounce, Tree), up to 64 steps with chords, velocity,
  probability, conditions, nudge and ratchets; a step sequencer over all 64 pads, each on a length of its own if you like; 8 patterns
  and a chain for the synth, 16 patterns and a song of 64 entries for the pads; step and live recording.
- **Play modes**: arpeggiator, chords from one key, harmonizer, echoes, notes snapped to the scale.
- **Songs and the backtrack**: songs saved by name; a loop or a whole captured song plays under the synth, follows the tempo, and takes
  overdubs.
- **MIDI** (HWV2): notes and clock, in and out.
- **Your own samples**: put `.wav` / `.mp3` files in the card's `import` folder; the machine converts them while you play.
- **Sample tools on the machine**: chop to pads, then trim, normalize, reverse, time-stretch, pitch, Paulstretch and
  lo-fi, with a version history to undo. **Capture** records whatever plays onto a pad: resample, mangle, repeat.
- **Hands on**: the whole sound edited on one node map, three knobs on the module you picked, 16 macros on four knobs (12 of the
  sound, 4 global), the joystick as an XY controller, Shift and Mod layers for every control, four key layouts of your own (four pages
  each), scales, presets, and a sound per engine that comes back as you left it.

<!-- ![signal flow diagram](../../docs/images/signal_flow.png) -->
<!-- ![OLED screen pages walkthrough](../../docs/images/oled_pages.png) -->

## Build and run

From the repo root (the requirements: [DEVELOPING.md](../../DEVELOPING.md), "Requirements"; every option: [BUILDING.md](../../BUILDING.md)):

```powershell
.\build.ps1                    # the simulator, drawn as the desktop's panel
.\run.ps1                      # one window: the front panel, the screen in it
.\build.ps1 -Board hwv1; .\run.ps1 -Board hwv1      # the same, drawn as the first prototype
.\test.ps1                     # every host test (this app's: tests/engine, tests/ui)
.\upload.ps1                   # build and flash the second prototype, HWV2 (-Board hwv1 for the first); never a bare `pio`
```

## Its documents

| Document | What |
| --- | --- |
| [docs/manual/index.html](docs/manual/index.html) | the user manual (HWV2), open it in a browser |
| [docs/DEVELOPING.md](docs/DEVELOPING.md) | the developer guide: the controls, the folder map, the architecture, where to make a change, the tools, the firmware's flags and serial log |
| [docs/UI.md](docs/UI.md) | how the screens are built in the code, and where to cut before changing one |
| [docs/SERIAL_COMMANDS.md](docs/SERIAL_COMMANDS.md) | the dev commands over the board's serial port, and the measuring tools |
| [docs/DESIGN.md](docs/DESIGN.md) | the app's decisions (ADRs): the rack, the sections, the sequencers, the GUI |
| [CHANGELOG.md](CHANGELOG.md) | what changed, release by release |
| [CONTINUE.md](CONTINUE.md) | the state, the todo and the history of the work |
| [assets/UI_Sprites/README.md](assets/UI_Sprites/README.md) | the sprites: how to paint them and how they get into the code |

The library under it (the engine, the boards, the drawing kit) has its own: [framework/README.md](../../framework/README.md).
