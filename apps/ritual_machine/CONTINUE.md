# The Ritual Machine: handoff notes

The app's open items and debt. Its guide is [docs/DEVELOPING.md](docs/DEVELOPING.md), its decisions [docs/DESIGN.md](docs/DESIGN.md),
what was built and when [CHANGELOG.md](CHANGELOG.md). The library's notes, the user's working style and the traps of the environment are
in the root [CONTINUE.md](../../CONTINUE.md). The session-by-session notes this file held until 2026-11-30 (the test lists, the choices
made while building, the board measurements) are in git history: `git log -p apps/ritual_machine/CONTINUE.md`; the decisions themselves
are the ADRs.

## Session todo (updated 2026-12-20)

A design round was held on 2026-12-20 (ADR-067 to 072); its build order, steps 1 to 11, is built (CHANGELOG, 2026-12-20). Step 0,
the new navigation tried on the board, is the user's. Work is on branch `nav-sections`, not merged into `main`.
Finished items are not kept here: CHANGELOG.md and `git log -p apps/ritual_machine/CONTINUE.md` hold them.

### To try on the board (from: user)

- [ ] **The new navigation** (ADR-064 to 066): the header, the quick pages (catch marks and tiles readable? 8 a page?), the step keys
  and their LEDs, the F KEYS tab. Built and flashed 2026-12-20, nothing reported yet. To confirm: the lists in ADR-065 and 066, and
  PERFORM switching to the synth (it stops a running pads pattern). Free PSRAM after a start, synth section, measured
  2026-12-20: 47 224 bytes, largest block 44 020.
- [ ] **The pads' song** with sounding patterns and a muted pad at an entry change (not heard).
- [ ] **Pattern tools:** is Back the right key to hold; the erase while recording (not tried on the board).
- [ ] **Songs** (STEPS' cog > Songs): is the list in the right place; songs with sounding pads.
- [ ] **Chromatic mode** (not heard): the scale's lowest key with a root other than C, mono without return to a held key.
- [ ] **The synth as sample maker:** record some playing onto a pad; is Edit in the right place.
- [ ] **The backtrack** (not heard): the loop's seam, a long song, its level against the synth, recording the synth over it (ADR-093 step 1); a loop from the library on OUT's page, its length, a tempo change while it plays (step 2); an overdub (step 4):
  its seam, the take-over at the loop's start, several layers, whether the card keeps up on the board ("Card too slow");
  a Fit (step 3), Beat on drums and Tonal on chords: its sound, its seam, how long a long loop takes on the board; Start and End turned while it plays (a gap while the card reads?), on a loop that starts in the middle of a long file; its EDIT page. ADR-093 is built.
- [ ] **Punch and FX values** (not heard): the punch keys while a pattern plays, the hold time, whether switching out should cut the tail.
- [ ] **MIDI** (nothing sent through the sockets): the 220 Ohm resistor on MIDI IN first (rev A), then a keyboard in, a drum machine
  or DAW on the clock both ways, the choices in ADR-070.
- [ ] **Chords and Classic** (not heard): a slide on a mono bass sound, accent against a filter, step entry with rest and tie, the
  choices in ADR-069.
- [ ] **Pie menus:** the diagonals by hand, the choices in ADR-071. Still lists: the pads' tool lists and the pads' FX cell menu.
- [ ] **The sequencers** (ADR-060 to 062): short gates, play every N, notes in the scale, the sample sequencer (not heard); the new
  pictures (not seen on the board); Bounce: is Cross / Angle enough to steer it, are the labels readable at 16 walls. To confirm:
  the choices in ADR-057; next, each type's navigation (the user proposes it).
- [ ] **Strings at zoom 1** (2026-12-17): the voices' boxes with their values.
- [ ] **Measure:** the FM voice's cost (ADR-058), Strings' pans (ADR-059), the Limiter LM (`module_costs.py`; an estimate of 2500).
- [ ] **Build and flash the merged `main`** (root CONTINUE.md).
- [ ] **Clear on a pad**, **the browser from a Sampler's File**, **the map's cog**: on the board since 2026-12-06, not reported alone.
- [ ] **The map's choices of 2026-12-05** still to confirm: the glide's feel and the `force` numbers, the number on a dark tab; a pad
  pattern's settings behind STEPS' cog with Pat on the main list.
- [ ] **The import folder:** to confirm, exactly 10 files are converted without a question. Time taken and streaming meanwhile not measured.
- [ ] **Choices to confirm:** ADR-054 ("Chosen by me in step 1", Insert's one direction per node, a fourth value taking R1, "before"
  taking all the cables in, a source added choosing where it goes), Default 1's pages 3 and 4 and Default 2, HWV1's function keys,
  8 patterns enough for the presets' links, 32 sample versions (ADR-068), Clean up's place in the SONGS list.
- [ ] **A Mix as a modulation target** (2026-11-29): not listened to.
- [ ] **The knob resolver's screens** on GRV-mini: the pot LEDs on SEQUENCER, CURVES, the Pads screens.

### Screens still tight under the header (seen on screenshots, 2026-12-20)

- The rack map half-hides OUT behind its bottom strip in some positions; the KEYS and MODIFIERS tabs' hint runs into the right
  column; the map's cog covers a module's title when zoomed in. At `-Height 160`, `test_legend.c:57` fails (16 checks).

### Chosen on 2026-12-23 (a review of what the machine lacks; the user picked, no design round yet unless said)

Modules, in the user's words where they gave them:
- [x] **Arpeggiator / note FX** (arp, chord mode, harmonizer, echoes, scale snap): built 2026-12-23 as an engine note stage, a **play
  mode** on SOUND (ADR-075), host-tested (library 268, engine 223, UI 506 tests green), flashed 2026-12-23 (RAM 49.2 %, flash 28.7 %).
  **Probed on the board over serial** (`play ...`, `on`, with `ENGINE_PROFILE`): Arp with 3 keys sounds 1-2 voices, not 3; Chord 0 / 14 /
  15 make 3 / 3 / 4 voices; Harm with two added notes 3; Latch keeps the arp after the keys go up and `play off` stops it; the stage
  idle costs nothing measurable (render 541 us against 535 us); no DMA underruns. Found and fixed on the board: an echo's note-off cut a
  key still held on the same pitch (it now leaves it). Arp at 4 octaves, 1/32 and a long release stacks 4 voices (render 1.16 ms of
  1.45 ms, the worst block 1.9 ms): the voices' cost, not the stage's.
  **Not heard**: the arp's first note against a running clock, Chords at 4 octaves, Echo's tails, Chord on a
  mono sound (last note only), MIDI OUT with Arp / Echo (the keys are not sent then), the snap with a scale set on SETUP > KEYBOARD,
  SeqIn with the synth sequencer. Ideas left: play modes
  on the pads' chromatic keys, the rows on the GENERAL quick-page list, an arp "Sync" start on the grid.
  **MIDI OUT with Arp / Echo to test later** (no MIDI device at hand, 2026-12-23): the generated notes reach the output, the raw keys do not.
  **Serial on Linux**: the native port answers only with DTR held high; `framework/tools/board_serial.py` lowers it after opening, so
  `serial_test.py` hears nothing there (to fix); the CH343 upload port was ttyACM0 and the native one ttyACM1 this time (they swap).
- [x] **Chord mode on the keys** (high priority): done with the above (Play = Chord).
- [x] **Random / Sample & Hold modulator** (Step, Smooth, Note, Noise; Slew, Pol): built 2026-12-23 as the rack module RN (engine `Random`), host-tested,
  probed on the board (cost 3.3 to 5.5 k cycles for 4 voices). **Not heard.** Not done: a Hold / retrigger input (the tempo sync: 2026-12-27).
- [x] **Slew, Math, Func, Range in the rack**: built 2026-12-23 (ADR-077), host-tested, firmware builds, **not flashed, not heard**. The input is a value other
  modulators are aimed at (Prm In / A / B), no new cable kind. Not done: a cost row each
  (module_costs.py has the four sounds); a Hold / Sample input (Math A>B makes a gate, nothing samples yet).
- [x] **Pitch quantizer** (snap a pitch CV to a scale and root): built 2026-12-25 as the rack module QN "Pitch Quant" (engine `Quant`, ADR-087), host-tested, **not flashed, not heard**.
  Not done: a key-relative scale (the keyboard's key as a second input), a cost row run on the board (module_costs.py has "QN voice").
- [x] **Compressor sidechain input**: built 2026-12-25 (ADR-088): a key cable (the compressor's second audio input) in the synth rack, Key = Dry / A / B / C and KeyHP on the cog in the Pads FX
  chains; host-tested, **not flashed, not heard**. Not done: a pad bus into the synth's compressor (the two graphs are separate), the cost row.
- [x] **Transient shaper** ("a good dynamic tool"): built 2026-12-26 as the rack module TS (engine `TransientShaper`, ADR-089), host-tested, **not flashed, not heard**. Not done: a look-ahead, a Mix, the cost on the board.
- [x] **Live looper** (module LP in Space, 2026-12-26, ADR-090, host-tested, not flashed, not heard): Mode Clear / Rec / Play / Dub, Len half a bar .. 4 bars, Lvl, Fb. Not done: it loops the sound it sits after (not a bus), a new Looper is empty and Rec only re-arms when the mode moves away and back, no key to start it. Checked on the board (a note into it: it records and replays; `looper` in the serial console gives its state).
- [x] **Note follower modulator** (replaces the pitch tracker idea): built 2026-12-23 as the rack module NF (engine `KeyMap`): Ctr, Span, Dpth
  (negative = closing on high notes), host-tested, on the board (0.8 k cycles for 4 voices). **Not heard.** Not done: a curve for odd scales
  beyond what a pitch target's stretch gives; the cost table (rack_costs_table.h) has no KeyMap / Random rows yet (tools/board/module_costs.py: run it).
- [x] **Comparator / audio-to-gate** and **Scope module**: built 2026-12-26 (ADR-090: the Follower's Mode Gate; the SC module on the engine's tap), host-tested, **not flashed, not heard**. Original note: the user asks whether the system is ready (answer 2026-12-23: the Follower's shape fits it, see
  below). **Scope module** (a live view of a cable or the master): "cool and very useful". Not chosen: pitch tracker as first
  described, wavetable oscillator (new oscillators only after a careful pick of the most versatile unique ones), stereo imager,
  clock tools and logic (not for now).

Features:
- [x] **Trig conditions** (1st, Not 1st, Pre, Not pre, Fill, Not fill; Fill a setting of the sequencer setup) and **Nudge** (late only, 0..50 %) on the SYNTH sequencer: built 2026-12-26 (ADR-090), host-tested, **not flashed, not heard**. The pads' sequencer has it too (0..45 %, `PSH_NUDGE`). Not done: early nudge, a key for Fill. Original note: **Trig conditions** beyond "1 of N" (Fill / not Fill, first pass, previous step played, A:B): validated. **Nudge** (micro-timing)
  on the synth sequencer and on the pads' sequencer: validated. **Polymeter** (a length or rate per lane / pad): validated; **built 2026-12-26 for the pads' sequencer** (a length per pad, ADR-091, Back + pad › Lane - / Lane +, host-tested, **not flashed, not heard**). Not done: a rate per lane, polymeter on the synth sequencer's notes (its steps are one lane), a field for it on the STEPS page.
- [x] **Note repeat on pads** (TONE page, Rpt, per pad; built 2026-12-26, host-tested, not flashed, not heard; the sequencers' hits do not repeat). [ ] **latch and sustain** (keys, CC 64), **chord mode on the keys** (one key plays a chord): "ok", the chord
  mode is **high priority**. **Velocity layers on a pad**; round-robin: to talk through with the user (what they imagine).
- [ ] **Long recordings**: feasibility checked 2026-12-23, see the section below.
- [ ] To consider: pattern randomize / euclid-fill for the pad lanes. To watch: redo and a longer undo (only if the workflow asks).
- [ ] **Later (notes only):** MIDI aftertouch, bend range and program change in; MIDI CC and program change out.
- [ ] **Out for now:** parameter locks and motion recording (the motion sequencer needs more features and parameters first: the user
  wants it to grow, perhaps reachable from the sequencer), unison for Modular / FM, preset morph and A/B.

Checked 2026-12-23 (code, not measured):
- **Long recordings.** Memory is not the limit: the tap's ring is 16 384 frames (0.37 s), written to the card by chunks of 8 KB
  (`capture_job.cpp`, 41 KB of PSRAM in all). The 5 minutes is a constant (`CAPTURE_MAX_S` in `app_capture.c`; `kMaxSeconds` in
  `import_job.cpp`; the song's "over 5 minutes" check), the file's frame count is a u32 and a recording is ~5.3 MB a minute (an hour
  ~318 MB, FAT32 file limit 4 GB). Unknown: (a) the card's stalls over minutes (the ring tolerates 0.37 s; tested on 6 s takes only,
  0 frames lost; the simulator's card stalls 12 ms) and the ring cannot grow, since the synth section has only ~47 KB of PSRAM free;
  (b) what the sample's tools (Edit, 32 versions each a full copy, WSOLA / Tonal stretch, Clean up) do with a file of many minutes.
  Next step: a 10-minute take on the board (`tools/board/capture_test.py`) watching `dropped()`, and an Edit job on it.
- **Comparator.** The rack's modulators send to values; the Follower is the one that takes audio cables in. A Comparator built the
  same way (audio in, a 0 / 1 out to a value such as the Glitch's Act, a Gain, a macro) fits. Not ready: firing a pad or retriggering
  an envelope from it (the Pads module takes hits from its sequencer and keys only; envelopes take the note's gate); that needs a
  trigger input on those. The module limit is 24.

### Wanted, not started

- [ ] Notes entered into the sequencers to fill their steps and note pools: **enter a note with the keyboard** (the keys of the machine, or a typed note name), for the steps and for the pools (user, 2026-12-26).
- [x] **More Chorus parameters** (user, 2026-12-26): **Rate** and **Depth** (built 2026-12-27, ADR-092; to hear on the board).
- [x] **More Saturation parameters** (user, 2026-12-26): **Auto** gain and five **curves** (built 2026-12-27, ADR-092; to hear on the board).
- [x] **Tempo sync** (user, 2026-12-27): LFO, Random, Tremolo, Phaser, Flanger, Delay (ADR-092). To do on the board: hear it, a MIDI clock's tempo with the delay. Cost measured 2026-12-27 (cycles a block of 174149, one node, against 62eab1a): Saturation +90 to +280 (Rect -200), Auto +320 (+410 with Drv modulated), new curves Tri / Wrap ~2000, Soft / Cross ~2400, Fuzz 3220 (Tube 4311); Chorus unchanged (9954; a cable +170 to +500); Phaser +130, Flanger +220, LFO, Random and Tremolo a little less; Sync on: -150 to +210. The cost table (`rack_costs_table.h`) lacks the new curves. `pput` under `nosave 1` loads the card's old preset, not the one sent. Not done: envelope and Multi Env times in note lengths.
- [ ] **More orbits in Euclid** (user, 2026-12-26): more rhythm lanes, each **with its own set of notes or a shared pool of notes**.
- [ ] A small synth as a pad voice (its own design round).
- [ ] USB MIDI, after a RAM cleanup. MIDI learn.
- [ ] The encoders' push functions separated per modifier in KEYS and MODIFIERS.
- [ ] **Hadamard:** more settings or wider ranges (which ones: to ask). **More impulse responses** for the convolver.
- [ ] **A guitar on the input needs a preamp** (hardware: a buffer before CN3 / CN4). Later the IN module for the other types, the
  input in the Pads section (ADR-053).
- [ ] **Cables as in the Studio's PATCH tab** (the user explains it first). **Inserting a module on a cable**, moving one along its
  chain (after more work on the Studio).
- [ ] **`docs/UI.md` rewritten whole** (the code guide). The user manual is started: `docs/manual/`.
- [ ] **The rest of "ui ux and editing tools"** (2026-10-14): the erase under the playhead confuses (ask what); no LED for the armed
  record or step mode; the Pads key layout's free bottom row; the quick macro button.
- [ ] **The production workflow** (ADR-041): a live synth in the Pads section (design round first); voice budget synth vs pads
  (measure), hearing the other section while working, keyboard Switch / Split / Layer.
- [ ] `apps/usb_keyboard` (built 2026-12-19): not reported whether the LEDs work on the board.
- Small loose ends: the map in the Shift + Menu popup, overlapping modulation cables, a full rack crowded at zoom -1, the MIX column
  moving aside with two modulators on a row M module.

### Set aside

- (user, 2026-10-07) An unformatted card "format?" ASK (needs FATFS mkfs).

### Never reported on one by one (tried as a whole: "working")

Built in October, flashed, the user reported the whole as working; if something feels off, these are the parts no one looked at alone:
the sample tools (Chop, the EDIT ops Stretch / Pitch / Speed / Fit, Crop and Undo with trim points, Lo-fi / Color, Paulstretch and its
Tonal / Beat algorithms: by ear), the FX chains and the reload while a pad plays (by ear), the Pads capture (by ear), the joystick swap,
the sequencers' detail (ratchet, chords, tools, chains, Rate / Dir; the Pads step grid and live record), voice stealing and streamed
pads, the Play LED on the beat, Shift + note latch, the knob hysteresis (`HWV1_ABS_START` / `_STEP` / `_IDLE_MS`, not tuned), ui.cfg
after a reboot, the Cab's loudness (a Cab in row M peaks at full scale on the demo patch: the user's call), on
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
- **FX punch on its own screen** (2026-12-20, ADR-067; I recommended Mod + three keys over the pads): risk = the pads cannot be played by
  hand while punching.
- **Classic is a sequencer type of its own** (2026-12-20, ADR-069; I recommended accent and slide on Poly's steps): risk = another screen,
  no notes shared with Poly.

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

## 2026-12-23: voice limiter, Para row, processors' cost (flashed; the board runs the plain build)
- Voice limiter (ADR-078): probed. Off: 387 DMA underruns a second on `patch startup` x 8 voices; on: 0, cap 2. NOT heard by ear (a shed voice is cut, a click on a held note: listen).
- Para row + Trig on the SOUND tab: MOVED on 2026-12-24 (the user: a bad place) to the module's pie, down-right (ADR-082); host-tested only, not looked at on the screen.
- Processors' cost per block (4 voices): Slew ~7400 (as an LFO; the loop is not cheaper), Math 1220, Func 2100 .. 2350, Range bent 2370 (was 13100 before fast exp2/log2). rack_costs_table.h still lacks them (the Studio does not link: synth_ui_joy_get).
- A boot loop (RTC watchdog, the app never started) happened once after a profile flash and ended with a plain reflash: cause unknown. `pput` of a NEW preset name says NOT loaded (an existing name loads, with its OLD content?): not looked at.
