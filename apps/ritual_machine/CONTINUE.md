# The Ritual Machine: handoff notes

The app's open items and debt. Its guide is [docs/DEVELOPING.md](docs/DEVELOPING.md), its decisions [docs/DESIGN.md](docs/DESIGN.md),
what was built and when [CHANGELOG.md](CHANGELOG.md). The library's notes, the user's working style and the traps of the environment are
in the root [CONTINUE.md](../../CONTINUE.md). The session-by-session notes this file held until 2026-11-30 (the test lists, the choices
made while building, the board measurements) are in git history: `git log -p apps/ritual_machine/CONTINUE.md`; the decisions themselves
are the ADRs.

## Session todo (updated 2026-11-30)

### Built, waiting for the user's try on the board

- [ ] **The new modules** (2026-11-29, CHANGELOG): the envelope follower (EF), the OSC's SubH and Byte waves, Gain (GN), Glitch (GL),
  Strings MULTI, a Mix as a modulation target. Host-tested in the six configurations; not listened to. My readings of MULTI to
  confirm: Det is an offset of the voice's own Det (its two oscillators' spread), not a fine tune of the copy; line 1 shows the voice's
  own Det and LP cutoff; copies at 1 / sqrt(Vox); a page of the STR node, not a node of its own. Glitch has no momentary key function:
  ask if one is wanted (from: user)
- [ ] **The rack map as the only editor** (2026-11-27, ADR-052): ED gone, 16 macros on K1..K4 in 4 layers, R1..R3 on the focused
  module (the MIX: the branches' levels), the AMP node, the FM / Strings voice node, home = the map; User 1..4 key layouts with
  their own layers and the functions Lay U1..U4 (on no key by default) (from: user)
- [ ] **Hadamard (HD)** (2026-11-19, framework ADR-051): measure on HWV2 (`hwv2_perf`, `perf_view.py --summary 5 --cmd "fx clear"
  --cmd "fx HD" --cmd "chord 3"`, against `fx RV`; the estimate ~6k cycles a block against the plate's 20.5k), then put the number in
  `rack_fx_load_pct` (6000 now). The user listens: HD against RV on the same patch, a size sweep while it rings, Mod 0 against 1
  (their ears decide ADR-051's open trades) (from: user)
- [ ] **The node GUI's later steps** (2026-11-18 / 19, UI.md's log, steps 5 to 17): the floating map, the zoom levels and the force
  graph, the graph's menu (Connect, Mod to, Audio to), cables beyond the chains, sliding text, Add from the header. The user picks a
  default control for the zoom, if any (`ACT_ZOOM` is on no control); the force graph's feel (strengths, rest length) once seen moving
  (from: user)
- [ ] **The knob resolver** (ADR-047): Shift / Mod held in Pads (the knobs, the legend, the "S"); on GRV-mini the pot LEDs on the
  SEQUENCER, CURVES and Pads screens and over the pads (from: notes)
- [ ] **The pot and encoder LEDs on GRV-mini** (ADR-045, ADR-046 phase 6): the catch as brightness, macro colours, encoder A's
  section / Rec colours; macro 1 Blue, encoder A Mint in Pads. Then the extra Bar widget, at the user's word (from: user)
- [ ] **Palette mode on HWV2** (`UI_COLOUR_MODE=1`): build, flash, the colours the same as RGB565; 80 KB of PSRAM back to the engine.
  A 4-bit canvas would save 40 KB more, only if the memory is wanted (from: user)

### Wanted, not started

- [ ] **A guitar on the input needs a preamp** (the user, 2026-11-30, after trying the Input type: "all working"): the codec's inputs
  are a mic level, low impedance load; a pickup wants about 1 MOhm. Hardware (a buffer before CN3 / CN4, or an outboard preamp), not
  firmware. Later on the same engine node: the IN module for the other types, the input in the Pads section (ADR-053) (from: user)

- [ ] **Each sound type gets its own GUI** (the user, 2026-11-29): FM first, then Strings (they share the Modular rack map for now: no
  modulator can be inserted in their patch, FM is hard to set up). A plan to devise with the user; nothing decided on the shape (from: user)
- [ ] **Cables as in the Studio's PATCH tab**: the same information and a similar behaviour, removing a cable from the node page. **The
  user explains it first** (from: user)
- [ ] **Inserting a module on the cable between two others**: after more work on the Studio, once the modular model is "perfect"; and
  moving a module up / down its chain in place (from: user)
- [ ] **The map for the Pads section's FX chains**: the user decides how the routing shows (FXA / FXB / FXC in series or in parallel,
  `fx_route`); `nav_build` shows row M only for an FX rack today, and the map's Edit opens the synth's node page, not `fxmod_screen`
  (from: user)
- [ ] **Docs: `docs/UI.md` rewritten whole** (the base of the user manual; its rework log folds into it; the rules of the two old
  plans are its section 15 since 2026-11-30) (from: user)
- [ ] **Design round "ui ux and editing tools", the rest** (2026-10-14): the erase under the playhead works but confuses (ask what);
  no edit tools for a pads pattern (copy, clear a track, shift); no LED for the armed record or for step mode; the Pads key layout's
  free bottom row; the quick macro button (from: user)
- [ ] **The production workflow, what is left** (ADR-041): a live synth in the Pads section and song mode + backtrack (each a design
  round first); MIDI clock in / out and MIDI input recorded into the sequencer (HWV2). Open questions: the voice budget synth vs pads
  (measure), hearing the other section while working, keyboard Switch / Split / Layer (from: user)
- Small loose ends, listed by the user when there is more to test: the map in the Shift + Menu popup, modulation cables overlapping,
  three modulators of one target overlapping at zoom 0, a full rack crowded at zoom -1, the MIX column moving aside with two
  modulators on a row M module.

### Waiting on the user's answers

- [ ] The Play key on F4 ("working but ..."); does a gate release trigger Next; is it right that the full synth stops in the Pads
  section (ADR-041 decision 22); "quantized capabilities" for the knobs and "the clock should start at the sample loop point for
  looped samples" (Snap and Sync were my reading); should the Grid chop unit and Fit beats follow Tune like Snap does (from: user)
- [ ] The simulator panel's drawing (ticked with no detail on 2026-10-14: sizes, labels, LEDs, colours?) (from: user)
- Set aside (user, 2026-10-07): an unformatted card "format?" ASK (needs FATFS mkfs).

### Never reported on one by one (tried as a whole: "working")

Built in October, flashed, the user reported the whole as working; if something feels off, these are the parts no one looked at alone:
the sample tools (Chop, the EDIT ops Stretch / Pitch / Speed / Fit, Crop and Undo with trim points, Lo-fi / Color, Paulstretch and its
Tonal / Beat algorithms: by ear), the FX chains and the reload while a pad plays (by ear), the Pads capture (by ear), the joystick swap,
the sequencers' detail (ratchet, chords, tools, chains, Rate / Dir; the Pads step grid and live record), voice stealing and streamed
pads, the Play LED on the beat, Shift + note latch, the knob hysteresis (`HWV1_ABS_START` / `_STEP` / `_IDLE_MS`, not tuned), ui.cfg
and the jump slots after a reboot, the Cab's loudness (a Cab in row M peaks at full scale on the demo patch: the user's call), on
HWV1 the boot animation's loop and bar, the power button's level and the card reader's way back to the synth.

## Decisions that went against my recommendation (recorded with their risks in docs/DESIGN.md)

The user decides and I record the reasoning and move on, without re-litigating:

- **MODIFIERS tab covers the keys too** (2026-10-07; I recommended knobs + encoders + joystick): risk = a larger tab list (~60 controls on the board) and file;
  mitigated: Default entries keep the old behaviour, modifier keys and Menu-less lock-outs cannot happen through a layer (Shift / Mod keys are never remapped by it).
- **Synth types Modular / FM / Strings only, mono = Voices 1** (2026-10-09, ADR-041; I recommended dropping only Mod Para): risk = going from 1 to 2 voices
  silently loses legato / glide / the note stack; the Para switch does nothing with 1 voice.
- **Branch level / pan in one MIX cell at the start of row M** (2026-10-09, ADR-041; I recommended an OUT cell per row): risk = a special cell in row M, less
  obvious which row its values belong to.
- **Pads FX chains = a short chain of modules each** (2026-10-10, ADR-041 decision 23; I recommended one effect per chain): risk = CPU of up to
  ~12 effect modules next to 8 pad voices and the live synth.
- **Pads screen = grid full screen, a push opens the pad** (2026-10-10, ADR-041 decision 25; I recommended grid on top + pad below): risk =
  editing a pad hides the other pads.
- **4 effect slots per FX chain** (2026-10-11, ADR-041 decision 47; I recommended 2): risk = twelve effects never fit (measured: four to
  six do next to 8 pads); nothing is refused, the FX page shows the estimated load.
- **Paulstretch with a 4096-point window** (2026-10-11, decision 44; I recommended 2048, which always fits): it fits (37 KB of PSRAM
  and 25 KB of internal RAM while the job runs), but leaves little room for anything else during a spectral job.
- **The piano roll's values on an info line, no menu** (2026-10-22, ADR-042 decision 26; I recommended a popup list opened by
  the joystick's push): risk = one value at a time is marked for encoder B, encoder A now picks it, a line of 25 characters is full.
- **The synth's Rec opens a list** (2026-10-14, ADR-042 decision 24; I recommended two rows on SEQ SETUP, What and End): risk =
  one more push every time the note recording is armed (the list opens on the option chosen last, so it is one push).
- **Where a recorded pattern goes is asked each time** (2026-10-14, ADR-042 decision 24; I recommended straight onto a pad, as the
  Pads capture does): risk = a list after every take.
- **No Relative knob mode** (2026-10-29, ADR-046 Q8; I recommended it): Catch / Direct stay as they are.

## Known debt / small issues

- **The costs of EF, GN and GL** are estimates (about 200, 700 and 2 500 cycles a block in `rack_fx_load_pct`), not measured; the
  Studio's catalog does not offer the follower.
- **The first visit to the Pads section after a start is silent for 8 .. 15 s** while the pads' samples load (root CONTINUE.md).
- **`tools/host/ui_dump.c` draws at 128 x 128 whatever `UI_DUMP_SIZE` says, and a joystick move in a list popup does not show in its
  frame** (2026-10-28; the app's focus does move). The 128 x 64 look of the page list and of the SOUND tab is unchecked.
- **Octave / Page on the function row's columns 5..8 play on no board**: the built-in key layouts still give F5..F8 those four
  functions; the octave is Shift + joystick up / down. Drop the four entries from the layouts, or give them other keys, when it matters.
- **The sample browser**: near the end of the 1800-file folder an audition makes a streamed pad drop out (sub-folders cure it); a whole
  pad sample is still one read of up to 0.4 s.
- **The defaults of SA / CB in row M reach full scale** on the loud demo patch (32767 peak): the user's call.
- **The start** (HWV1, 2026-10-11): 5.1 s to the UI on the user's card. Not looked at: why the first step (the settings read from the
  card again + the synth's rebuild) holds 0.6 .. 1.06 s; `app_init` reads the same files a moment before. The old demo files (`pad_c4`,
  `kick`: 65 reads) cost 0.39 s each at every start: cook them again. The simulator's boot animation has no bar and does not loop.
- **The sample library**: 32 different samples in use at once; `pads.cfg` must fit 4 KB and stores paths (64 pads with long paths cut
  the end silently: a file per bank would fix it); a folder shows 2048 names / 30 KB of names at most; every open of a file searches its
  folder from the start (0.4 s for the last of 1800); a long name is cut at the row's edge; no audition from the SAMPLES tab.
- **ui.cfg is written into one 4 KB buffer** (`STORAGE_FILE_MAX`): 64 macro destinations (~2.2 KB) plus many Shift / Mod entries can
  pass it, and the end is cut silently. Split the macros into their own file, or write in chunks, if it bites.
- **The 8 x 8 grid**: list rows (9 px) and parameter pages are still off it.
- **The UI's main view is not a declarative screen** (UI.md sections 6 and 14); "audio backend" interface findings (an outside engine
  needs its own voice allocator, mono -> stereo, measurement hooks: `engine_synth.h` is not engine-neutral).
- **The sample library in the simulator**: whole files are copied to RAM; loaded samples are never unloaded; imports block the UI thread;
  a rack stores the file *index*. Zones are engine-only (no UI). MS targets are limited to what the mapper realises.
- `synth_params_t` and `param_id_t` still contain the old oscillator / filter fields; only the amp envelope is used.
- Rebuilding keeps held notes (state by node id), but removing the module a note uses silences it. Mapper limits: no modulation of
  resonance or of other modulators; MS has no sound.
- `samples/` holds the generated demo files (`framework/tools/make_demo_samples.py`); `lib/minimp3` is not versioned like the other libs.
