# Update log: SynthLab

The library's changes: [framework/CHANGELOG.md](../../framework/CHANGELOG.md).

## 2026-12-12: for the studio's plugin

- For developers: `synth_hold_values` sends many values at once (a sound read from a file), `synth_host` gives the engine's host. The app uses
  neither; nothing sounds different.

## 2026-11-30: the modules' bench removed

- For developers: the environments `hwv2_bench`, `hwv1_bench`, `hwv1_bench_rm`, `src/bench_esp32.cpp` and `tools/module_bench.py` are
  removed, with the cost table they wrote (framework/modular/module_costs.h, now empty). The repo's `tools/module_bench` (QEMU and the
  board) is the bench now; the host tests' `bench` stays.

## 2026-11-15: engine synths

- **A synth can be an engine graph** (`lab::make_graph_synth`, `lab::GraphSynth`: SynthLab Studio's Export > Engine synth writes
  them). Picking one loads its graph, which can mean up to 200 ms of silence (the user's OK). Picking a Voice synth after it loads
  SynthLab's own graph again. Its values go to the graph's nodes (`GraphValue`), and only the ones you moved are sent at the switch.
  The volume knob keeps working (the master at node 255). At the start it registers only the module types its graphs use.
- The tests play an engine synth through the engine: its defaults, each value at its min and max on the piano's lowest and highest
  notes, its voices ending, and its WAV.
- Builds: `framework/modular/catalog.cpp` and `engine_modules.cpp` are in the firmware (dropped by the linker when no engine synth
  uses them), in the desktop program and in the tests.

## 2026-11-15: 44.1 kHz on HWV2 too; the engine's modules measured

- **HWV2 runs at 44.1 kHz** (environment `hwv2`), as HWV1. It is the same MCU, so there is one budget (174 149 cycles a block) and
  one cost table for both.
- The synths are lighter: `decay_coef` no longer calls `expf`. Basic with 6 voices on HWV1 went from 75 726 to 66 510 cycles a block.
- For developers: `hwv1_bench_rm` measures the Ritual Machine's engine modules through the modular adapter. Linking every family
  leaves too little internal RAM for SynthLab's own engine, so this build times them alone. `module_bench.py --from bench.txt
  bench_rm.txt` merges the two logs.

## 2026-11-15: a synth's own voice count

- `lab::Options::voices` (last in Options): at most that many voices for this synth (its CPU budget). 0, the default, keeps the app's
  6. A synth exported from SynthLab Studio carries its patch's count, chosen with the PATCH tab's cycles wallet. The engine caps its
  voice allocator at the change of synth: no reload, no memory change. `synth_mode_changed()` sends it again (the studio's
  Modular synth, when its patch changes).

## 2026-11-15: measured on the board; the synths in internal RAM

- **The Kick and DrumLab take half the CPU they did on the board** (one note: 86 500 -> 44 100 cycles a block on HWV1), the same
  sound: a synth's render now runs from internal RAM (`SC_HOT` in `lab.h`, 28 KB of it for the five synths) instead of flash, whose
  16 KB cache the screen's code shares. Basic, FM2 and the Snare gain 10 to 30 %.
- The firmware is compiled with `-mtext-section-literals` (platformio.ini), which lets code defined in a header sit in internal RAM.
- For developers: **the modules' bench**, environments `hwv1_bench` / `hwv2_bench` (`src/bench_esp32.cpp`, `tools/module_bench.py`,
  README "The modules' bench"): each modular module's cycles per block, the engine's cost per voice, each synth in the engine. The
  numbers: docs/SYNTHS.md "Measured on the board", `framework/modular/module_costs.h`.

## 2026-11-15: back to five synths

- **Kick Lite is gone**, with its null test against the Kick (`tests/test_null.cpp`): SynthLab starts fresh from Basic, FM2, Kick,
  Snare and DrumLab. Its design notes are in the git history (docs/SYNTHS.md before this date).

## 2026-11-15: on the first prototype (HWV1)

- **SynthLab runs on HWV1** (environment `hwv1`, the engine at 44.1 kHz as the Ritual Machine there), to hear the sounds on the
  hardware while HWV2 waits for its codec. Pot 0 and pot 1 are encoders A and B, the joystick's push is encoder B's push (a value's
  default; on the synth row, the sound read again from the card), the stick up is PLAY, down goes back to the synth row. The 32 keys
  play notes (8 a row), F1..F4 as on HWV2. No VOLUME: the firmware's level.
- For developers: the app still finds its controls by kind and name (`src/app.cpp`): a board without encoder pushes uses its first
  button for B's push, and without PLAY or A's push the joystick's Y. `app_start` sizes the key matrix afresh each time. The tests
  play the app on HWV1's table too (`stub_use_controls`, `framework/tests/stubs/stub_hwv2.h`).

## 2026-11-15: sounds from the card

- **SynthLab Studio's sounds play on the board.** Copy `<Synth>.sound` from `apps/studio/presets/` to the card's `synthlab/sounds/`:
  the synth playing reads its sound when the card comes in, another synth the first time it is chosen, and push B on the synth row
  reads it again. The values are found by name, so a sound made before a synth changed still loads (the bar says how many were
  skipped). See the README, "Sounds from SynthLab Studio".
- For developers: `src/app.cpp` reads the card (`hal/hal_storage.h`, polled from `app_draw`) and the sound (`framework/control/preset.h`);
  the firmware's entry point now starts the card task for every app (`framework/app/main_esp32.cpp`). The tests put files on the
  stub board's card (`framework/tests/stubs/stub_hwv2.h`: `stub_card_put`, `stub_card_insert`).

## 2026-11-14: the DSP parts in the library, synths from patches

- **For developers:** `src/lab_dsp.h`'s parts moved to the library (`framework/modular/mdsp.h`), shared with the modular catalog;
  `lab_dsp.h` forwards to it, so `lab::Osc`, `lab::Svf`, `LAB_COLD` ... are unchanged (the tests and the null test the same).
- A synth can be generated from a patch in SynthLab Studio (PATCH tab, Export > Synth): `src/synths/gen_<name>.cpp`, added to
  `synth_list.cpp` above the line that says so. The list also gets the studio's Modular synth when built with `-DLAB_STUDIO`
  (only the studio does).
- `lab::kMaxParams` can be raised by a desktop build (`-DLAB_MAX_PARAMS=256`); the board keeps 128.

## 2026-11-13: DrumLab, one drum synth for every percussion

- **DrumLab**, a new synth: the Kick's and the Snare's modules merged into one chain: the body (oscillator and skin, with its pitch,
  harmonics and amp envelopes), the ring, the noise with its ratchet and its high pass / bell / low pass, a new metal source (six
  square oscillators for hats and cymbals, or FM for bells and cowbells), the Kick's rumble, drive, 3-band compressor, an EQ, the
  reverb, the gate and the master. Its defaults are the Kick's sound; the Snare's sound is a few values away.
- **Grooves:** on DrumLab, PLAY loops a groove (Four, Backbeat, Offbeat, 16ths, Broken, Roll, Fill) at the Tempo row's BPM, with
  Swing; Tempo and Swing act at once, a new Groove starts on the next bar.
- A synth's list can have up to 128 rows (it was 80).
- **For developers:** `lab::Options::grooves` (`lab.h`), `synth_loop_bpm()` (`synth.h`); the app test checks the grooves' timing
  through the engine.

## 2026-11-13: the Snare's master, the noise's high and low pass

- **Snare**: a MASTER section, the Kick's (glue compressor, saturation, tilt, output), last, after the gate: about 2 dB louder at its
  defaults. The noise EQ's low and high shelves became a high pass (HP) and a low pass (LP), 12 dB an octave, the bell between them;
  the noise's level stays even as they move.
- **For developers:** `lab::Biquad::set_highpass` and `set_lowpass` in `lab_dsp.h`.

## 2026-11-13: the Snare's EQs and gate

- **Snare**: the noise's high and low pass became a 3-band EQ (NOISE EQ: low shelf, bell, high shelf, each with its frequency, down to
  −24 dB); a second 3-band EQ after the shapers (EQ); a gate after the reverb (GATE: Depth, Key, Thresh, Attack, Hold, Release),
  keyed by the dry hit by default, so the reverb's tail is cut once the hit has gone. The defaults sound as before, with the tail gated.
- **For developers:** `lab::Eq3` in `lab_dsp.h`, a 3-band EQ any synth can use.

## 2026-11-13: the Snare

- **Snare**, a new synth: the skin (a sine swept down to the tune), the ring (a steady sine at a ratio of it) and the wires (noise
  between a low and a high cut, with a ratchet envelope: up to 8 bursts at the hit, then the tail), shaped by the Kick's Shape, Fold
  and Sat, with the Kick's reverb. Mono, PLAY loops it at 135 BPM. About 60 % of the Kick's time.

## 2026-11-12: the rumble's filter: 8 types and an envelope

- **Kick**: the rumble's filter has a type (Filter: LP 6, LP 12, LP 24, BP, HP 12, HP 24, Notch, Peak) and an envelope (Env Amt in
  octaves, up or down; Env Atk; Env Dec). The level stays even from one type to the next. The defaults (LP 12, no envelope) sound
  exactly as before; Kick Lite does not change.

## 2026-11-12: Kick Lite, a null-tested clone of the Kick

- **Kick Lite**: the Kick with 8 values (Tune, Punch, Body, Grit, Tone, Click, Rumble, Room) and six presets, a quarter cheaper (on the
  PC 38.6 to 28.9 ns a sample). It sounds the same: each preset rendered by both synths and subtracted leaves a difference 75 to 97 dB
  under the sound.
- **For developers:** the null test (`tests/test_null.cpp`) renders Kick Lite's presets with both synths and checks the difference;
  the three renders of each are in `build/wav/null/`.

## 2026-11-12: the rumble's In Mix, a crossfade

- **Kick**: In Mix is a DJ's crossfade: the noise alone at 0 %, the noise and the kick both at full level at 50 %, the kick alone at
  100 % (it was an equal-power mix, each at 71 % in the middle).

## 2026-11-12: the Kick's rumble at an eighth of the sample rate

- **Kick**: the whole rumble (its sources, filter, distortions, decay, reverb, echo, duck) runs at 6 kHz, as its low pass never goes
  above 500 Hz: the Kick costs about a fifth less (on the PC, 52 to 41 ns a sample), the rumble a quarter of what it did. It sounds
  the same up to 2 kHz (measured within 1 to 2 dB); above, a little less of what was already 30 dB down.

## 2026-11-12: the Kick's reverb on the output or in the rumble

- **Kick**: the reverb's **Route**: on the output (as before), or inside the rumble's chain, after its decay, so that its tail becomes
  the rumble's tail. There, Mix goes from dry to wet.

## 2026-11-12: PLAY loops the Kick at 135 BPM

- **Kick**: PLAY starts a hit on every beat at 135 BPM, and stops it; a key changes the note it repeats; the bar shows "135 BPM".
  The timing is the engine's: its step sequencer plays the hits on its clock, on time to the sample.
- **For developers:** `lab::Options::play_bpm` gives any synth that PLAY (0: PLAY holds the note, as before).

## 2026-11-12: the kick into the rumble

- **Kick**: the rumble's input can be the noise, the kick, or a mix of both (**In Mix**): at 100 % the rumble is a tone at the kick's
  tune, distorted, filtered, echoed and ducked like the noise, as long as the rumble's Decay. The section is now called **RUMBLE**.

## 2026-11-12: ducking for the Kick's rumble

- **Kick**: the rumble ducks under the body (**Duck**, **Duck Rel**): at 100 % it is gone while the body is loud and comes back as it
  falls, like a sidechain. It costs almost nothing: the key is the body's own envelope.
- **For developers:** `-Values` takes up to 64 values and refuses more (it kept 16 and dropped the rest without a word).

## 2026-11-12: a master shaper on the Kick

- **Kick**: a **MASTER** section after the reverb, on the sum of the voices: a glue compressor (**Glue**, **Attack**, **Release**), a
  soft saturation (**Sat**: denser, not just louder), a tone tilt around 800 Hz (**Tilt**: darker or brighter), and **Output**. About
  11 ns a sample on the PC, once for all voices; every part is skipped at zero.
- A synth can have up to 80 rows (its values reach the engine in several commands when they do not fit in one).
- **For developers:** `LAB_COLD` (lab_dsp.h) keeps a synth's `update()` out of its render.

## 2026-11-12: an echo on the Kick's rumble

- **Kick**: the rumble has a short **echo** (Delay 10 to 250 ms, Feedbk, Dly Mix). At 100 % mix only the echoes remain, so the rumble
  starts one Delay after the hit. It runs at an eighth of the sample rate, which the rumble's low notes allow: 3 KB, about 2 ns a sample.
- **For developers:** `-Values` also takes `SECTION/name` (`"AMP ENV/Decay=10"`) and keeps values in their ranges.

## 2026-11-12: the Kick's noise becomes a rumble; denormals

- **Kick**: the noise layer is now a **rumble**: distortion before (**Pre**) and after (**Post**) a resonant low pass (**Cutoff** 20 to
  500 Hz, **Reso**), louder (at 100 % it peaks as high as the hit), with a longer default decay. Grit drives Pre and Post.
- The Kick spent 40 % of its time on **denormals** (tiny numbers left by the states that decay); they are now cleared once a block
  (`lab::flush`, and `flush()` on the filters), in Basic and FM2 too. The test's bench warns when a synth is slowed by them.
- **For developers:** `build_tests.ps1 <synth> -Values name=value,...` renders and times a synth with other values.

## 2026-11-12: the Kick optimised; a seeded noise layer and a reverb

- **Kick**: about half the time per sample it took (on the PC: 60.7 to 32.8 ns, with the new noise layer), and on the ESP32-S3 no
  division and no library call left in its sample loop (there were 41 calls to the float division). A **noise layer** with a low pass
  and its own decay, seeded at every hit like the click (the same waveform each time; **Seed** picks another), and a small **reverb**
  (Mix, Decay, Size, Damp) after the voices, so its tail outlives the hit.
- A synth can have **an effect on the sum of its voices** (`lab.h`, `Fx`, `make_synth<Voice, Fx>`), run once by a second engine module.
  A synth can have up to 60 rows.
- **For developers:** `lab::fast_exp2`, `fast_log2`, `fast_db`, `fast_to_db`; `lab::soft_clip` is a cubic without a division (it flattens
  from 1.5 instead of 3). The tests check each Fx (no NaN, no blow-up at any value's min or max, the tail dies away), pass the WAVs
  through it, and time each synth (`bench`). `tools/esp32_report.ps1 <synth>` lists what the chip's compiler makes of a render.

## 2026-11-12: the Kick, sections and macros

- **Kick**: a sine that morphs to a triangle and to a distorted sine, with pitch (Lin / Exp), harmonics and amplitude envelopes, a click,
  four light distortions (tube, fold, saturation, clip), a 3-band compressor and a 3-band EQ. Four macros at the top, Punch, Body,
  Grit and Tone, each move several values at once. It is mono: a new hit chokes the last one without a click.
- The list can have **sections**: a title row that encoder A steps over. A synth can have up to 48 rows.
- **For developers:** the values travel to the voices in one engine command (`set_blob`, `lab::LabValues`) instead of one parameter
  each; `lab::section`, `lab::Biquad` (EQ shapes) and `lab::DcBlock` are new. The test's WAV plays a mono synth's hits on one voice.

## 2026-11-12: SynthLab, a workbench for home-made synths (branch `synthlab`)

- **SynthLab**, a third app on the library: a collection of small synths, each one file of float C++ (a parameter list and a voice).
  The screen is a list of the synth and its values: encoder A picks the row, encoder B changes it. Its push resets the value to its
  default. PLAY holds a note so values can be turned while it sounds. Two synths to start with: **Basic** (an oscillator, a resonant
  filter, two envelopes) and **FM2** (two operators with feedback). Made for the second prototype; runs in the simulator.
- **For developers:** the synth API is in `src/lab.h` and the DSP parts are in `src/lab_dsp.h`. One engine module (`src/lab_voice.cpp`)
  plays the selected synth on every voice, so changing synth needs no graph reload. The host tests check every synth of the list without
  changes (it sounds, no NaN at any value's min or max, it ends after release) and write a WAV of each. The design notebook is
  `docs/SYNTHS.md`.
