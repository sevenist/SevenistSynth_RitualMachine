# Update log: the framework and the repo

What changed in the library (`framework/`) and in the repo as a whole. Each app keeps its own update log.

## 2026-12-28: the card task's waiting work leaves the core idle time

- **`card_task`**: `h.idle` (a processing job, the import) runs a chunk only once core 0's idle task has run since the last one. Before, a long job under a page that
  keeps redrawing left the idle task nothing for 5 s and the task watchdog restarted the board (from its core dump: a Paulstretch, on HWV2).

## 2026-12-28: `T_TRACK` loops a part of its file

- **`TRKM_START`, `TRKM_END`** (and `TRKM_FROM_START`, `TRKM_FROM_END` for `from`): the frames that loop, live. Moved while it plays, it fades out over a block and in again at the clock's place. `Sampler::set_span` is what it uses.
  Test: the_backtrack_loops_a_part_of_its_file.

## 2026-12-27: a loop can be stretched as a loop

- **`Processor`**: `Stretch` and `StretchTonal` with `amount2 = 1` take the file as a loop: they read round its ends, and the first and last 10 ms go over to the source's own, so the result has no hole and no step where it repeats. Without it they are as before, to the sample.
  Test: offline_stretch_of_a_loop_has_ends_that_meet.

## 2026-12-27: recording a pass of a loop

- **`CaptureTap::arm_loop(len)`**: records from the next multiple of `len` beats to the one after, with the master's monitor input mixed in (no other take has it). The signal is faded over 5 ms at both ends, the monitor is not. The clock stopping ends it.
- **`T_TRACK`** changes files without a gap: `TRKM_FROM`, `TRKM_FROM_GAIN` are the file that plays until `TRKM_SAMPLE` is loaded and, with `TRKM_AT_START`, its next start has come. It now follows the clock's place to within 2 frames (was 8), so layers do not drift apart.
  Tests: an_overdub_records_one_pass_and_the_new_layer_takes_over_at_the_loops_start, an_overdub_has_the_synth_in_it_faded_at_the_ends.

## 2026-12-27: `T_TRACK` follows the tempo

- **`T_TRACK`** plays its whole file in `ticks` at any tempo (up to 8 times faster or slower), its pitch with it, instead of only at its own; `TRKM_MBPM` is gone. A change of its gain is a line over one block. The file's loop points no longer matter.
- **`Sampler::set_rate`**: a live speed in place of the pitch, for that module.

## 2026-12-27: a monitor input on the master output

- **`MasterOut`** has a third input, `MO_IN_MONITOR` (mono): heard on both sides, under the volume and the limiter, but added after the recording tap, so a capture does not have it. Unplugged it costs a comparison a block.
  Test: master_monitor_is_heard_and_not_recorded.

## 2026-12-27: knob glides on the Filter's resonance and the Shaper's gains

- **`KnobGlide`** (synth_modules.cpp): the cutoff's 20 ms glide as a type, now also on `FLT_RES` (all algorithms; 1/Q and the coefficients on a line over the block) and on `SHP_DRIVE` / `SHP_OUT`. Switching `SHP_AUTO`
  is a line over one block. A steady knob takes the paths of before. A test that sets one of them waits for it (about 0.2 s), or calls `reset()`.
- **`param_desc_t.fine`**: a fine step of its own for a LIN value, landing on its multiples (0: a fifth of the step, as before).
- The pulse keeps a width of 1/32 at both ends (`Osc`, `Strings`), under a cable too; before, the top end could vanish. `OSCX_STR` starts its pair closer together under Timbre 0.05.
- The Shaper has one copy of its loops for both scopes (4.5 KB of internal RAM less on the ESP32).
- SynthLab Studio's list of Shaper modes has the five curves of today.
- Tests: test_knob_glides.cpp, param_a_fine_step_of_its_own_lands_on_its_multiples.

## 2026-12-27: the desktop board in a web page

- **`boards/desktop/audio_out_web.*`**: the audio output of a program built with Emscripten, in place of `audio_out_sim.c`. One thread, no special headers from the server: blocks are rendered 32 ms ahead and sent to an
  AudioWorklet; each time it runs dry the lead grows by 8 ms, up to 128. With no sound allowed the engine runs by the clock.
- `sim_window.c` in a page: the canvas has the size its style gives it, at the screen's full resolution, and takes the keys only while it has the focus.
- `Invoke-SimBuild -Cc / -Cxx`: another compiler than gcc / g++.
- The GitHub Pages workflow also builds the simulator's page (`sim/`).

## 2026-12-27: tempo sync, chorus rate and depth, five shaper curves

- **`core/tempo_sync.h`**: `sync_units` (18 note lengths, 1/48 beat) and `SyncRate` (an LFO's phase step from the transport; a module that runs once is pulled onto the clock's place in about 20 ms, without a jump).
  `LFO_SYNC`, `RND_SYNC`, `TRM_SYNC`, `PHS_SYNC`, `FLG_SYNC` (0: the rate) and `DLY_SYNC` (0: the time; halved until it fits the line, a tempo change under 0.2 % ignored).
- **Chorus** `CHR_RATE` (1/3072 octave) and `CHR_DEPTH` (Q12) scale the mode's own; both take a cable.
- **Shaper** modes `SHPM_SOFT, FUZZ, TRI, CROSS, WRAP`; `SHP_AUTO`: a gain by the curve and the drive (`kShaperAuto`, a sine at -12 dBFS) that keeps the level. Rect is not raised from +24 dB on (it would clip).
- **`Engine::init` forgets the keys held**: an engine shut down in Mono with a key down and started again played that key whenever no other was held.
- Tests: test_tempo_sync.cpp, test_shaper_curves.cpp, chorus_rate_and_depth_scale_the_modes_own.

## 2026-12-26: polymeter lanes on the pads' sequencer

- **`PadSequencer::lanes`** / **`Engine::pseq_lanes`** (`Cmd::PadSeqLanes`, `kPadSeqPads` bytes, a flag for the queued pattern's): a length per pad; a pad with a length L plays step `slot % L` of the run (L - 1 - that
  backwards, ping-pong over 2L - 2, random inside L) instead of the pattern's step, so lanes of different lengths drift. 0 is the pattern's. Taken with the queued pattern (`take()`). Test: pads_sequencer_a_lane_of_its_own_length_plays_round_and_drifts.

## 2026-12-26: conditions that look around, the follower's gate mode, the scope module

- **`seq_cond_plays`** (seq_paths.h): the step conditions `SEQ_C_FIRST / NOT_FIRST / PRE / NOT_PRE / FILL / NOT_FILL` after the "k of n" ones (`SEQ_EVERY_COUNT` 18, `seq_every_word` for the names);
  `StepSeq` keeps `prev_ok_` (the last step with notes played) and reads the Fill flag through `use_fill` (`Engine::set_fill`, an atomic: [any thread]). `SeqStep::nudge` (0 .. `kSeqNudgeMax` % of a
  step): a nudged step is a `Ratchet` entry whose first hit waits (`Sequencer::play`), so its gate, length and ratchet follow.
  `Looper` (`T_LOOPER`, fx2_modules.h): two q15 buffers of `kLooperMaxMs` in the bulk heap; the module's own states (armed, recording, playing, dubbing), the loop position from the transport on the bars.
  `PadBlob::repeat` (starts a beat, 0 off): the Pads module starts a pad held by hand (`PADS_PUSH` .. `PADS_RELEASE`) again on the clock's lines (`Pads::repeat_due`), by a timer at the tempo when the clock is stopped.
  `PadHit::nudge` (4 bits, x3 % of a step): `PadSequencer::play` does the same with its own pending list (the hold is registered at the late time).
- **Follower** `FOL_MODE` (1: a comparator, output 0 / full scale) and `FOL_THRESH` (Q15, 30 % of hysteresis).
- **`ScopeTap`** (`T_SCOPE`, `T_SCOPE_V`, fx2_modules): a pass-through node to put the engine's `set_tap` on.

## 2026-12-26: a voice that restarts while it sounds keeps its state

- **`Module::retrigger()`** (default: `reset()`) and **`VoiceState::soft`**: the engine calls `retrigger()` instead of `reset()` on a voice's modules when the voice was still active at its note on (mono
  `mono_play` after a note off, the same key again in poly, a steal). `Osc` and the filters do nothing (phase and memory run on), `Env` / `Eg` only clear their gate (the next gate edge attacks from the
  current level). Before, the restart zeroed all of it mid-sound: a step in the output (a click at every tied step of a sequence, found on the real board). Test: a_retrigger_while_the_voice_still_sounds_does_not_step_the_output.

## 2026-12-26: the transient shaper

- **`TransientShaper`** (`T_TRANSIENT` / `T_TRANSIENT_V`, `TSH_ATTACK / SUSTAIN / SPEED / OUT`, fx2_modules.h): attack and sustain of a signal apart. A fast and a slow peak follower of the
  input (their times set by SPEED); the fast over the slow, in octaves from the compressor's log table, is what an attack looks like, the slow over the fast what a decay looks like; ATTACK
  and SUSTAIN (% each, a cable moves them, full scale = 100 %) turn them into a gain between -24 and +12 dB, smoothed over 0.7 ms. Level independent; a steady tone has the same level
  on both followers and passes. Stereo linked (global), or mono per voice. Tests in tests/test_fx_effects.cpp.

## 2026-12-25: the compressor's sidechain

- **`Compressor`** (fx2_modules.h, both the stereo and the per-voice one): a key input after the signal's (stereo: in 2 and 3; per voice: in 1). With something plugged in
  (anything but `ctx.silence`) the detector follows the key and the gain it finds goes on the signal; unplugged it follows the signal, as before. `CMP_KEYHP`: Hz, 0 = off,
  a one-pole high-pass on the detector's input (key or signal). Tests: `compressor_key_*` in tests/test_fx_effects.cpp.

## 2026-12-25: the pitch quantizer

- **`Quant`** (`T_QUANT_V / _G`, `QNT_SCALE / ROOT / MODE / SPAN / IN`, synth_modules.h): modulation in, the same snapped to the semitones of a scale. The input's +-1.0 is
  +-SPAN semitones (Q12, 1 .. 96); the nearest allowed semitone (the scale's 12 bits from the root, moved by ROOT) below and above is found, Near takes the closer (a tie
  goes down), Down and Up the one below or above; the output is that over SPAN, clamped at +-1. A chain of 12 bit tests per sample at most, a block's last value when nothing
  fast is wired. Tests: `quant_*` in tests/test_math_mods.cpp.

## 2026-12-25: sleep mode's hooks
- `hal/hal_power.h`: `power_audio_sleep(bool)` (the application's sleep mode: the audio outputs off, or back; the simulator does nothing). ESP32: `board_audio_sleep`
  (`board_esp32.h`); HWV2: the DAC muted and the speaker shut, `codec_es8388_sleep(true)` powers the ES8388 down, `(false)` sets it up again muted (the board waits 450 ms,
  then unmutes and lets the speaker on); HWV1: the PCM5102A's mute and the amplifier's shutdown, as before the power goes.

## 2026-12-25: the HWV2 output never rests on digital zero
- `audio_out_esp32.cpp` (HWV2): a channel that is all zero for a whole buffer goes to the I2S as a constant +1 LSB. After a note ended, the ES8388 clicked
  100 to 200 ms later, once its input had been digital silence for a while; the engine's stream had no step there and the codec's registers did not change
  (read with the new dev command `codec reg` / `codec regs`, `codec_es8388_dev_get`). ±1 LSB noise and a constant +1 both removed it; the constant is
  inaudible (one step of DC). Blocks with sound are untouched.

## 2026-12-24: slow step rates; the ladder, EQ3 fixed
- `SeqRate` has four slower rates after the old ones (`SEQ_RATE_2`, `_2T`, `_4`, `_4T`: a step every 2, 4/3, 1, 2/3 beats). A rate is counted in steps per 12 beats
  (`seq_rate_units`, `seq_slot_time_units`); `seq_steps_per_beat` is 0 for the slow ones. NoteFx (Arp, echoes) and StepSeq take them.
- The Filter's ladder (`FLTA_LADDER`): at a cutoff above 13 kHz the feedback is capped under the loop's stability limit (it oscillated at fs / 2).
- EQ3: the three sections move to a new setting over 10 ms (a step of the coefficients clicked).

## 2026-12-24: the voice limiter recovers; note stage fixes
The limiter learns the load with no voice and per voice, and raises its cap by that, whether or not voices are playing; any new graph resets it.
`Engine::load_permille()`. NoteFx: a change of `seq` releases everything, latch off drops the latched keys, the queue holds 128.

## 2026-12-24: darkening behind a pie
`pie_draw` takes `fx` (charge-up of the highlighted box; `popup_fx` for a popup's pie).
`gui_style_t.shade` (NULL by default): `pie_draw` calls it before drawing. Canvas: `canvas_remap` (indexed), `canvas_scale` (RGB565).

## 2026-12-23: see-through pies

- **`ui/popup`:** a pie's options are rounded boxes drawn over the screen (the area is no longer cleared) round a ring with a dot at the joystick's
  position. `pie_draw` takes that position; `popup_stick`, `popup_point_near`, `pie_nearest`.

## 2026-12-23: the oscillators' Fine input and semitone snap

- `Osc`, `OscX` and `MiOsc` get a modulation input **Fine** (`OSC_FINE`, `OSCX_FINE`, `MI_FINE`: a full cable = 1 semitone) and a parameter **pitch_snap**
  (`OSC_PSNAP`...: the Pitch cable rounded to whole semitones). `pitch_mod_read` in builtin.h. Tests: `framework/tests/test_math_mods.cpp`.

## 2026-12-23: the voice limiter

- **`Engine::feed_load(used, budget)`**, `voice_limit()`, `limit_sheds()`: the board reports each render's time and the engine plays no more voices than fit (ends the
  released-longest, else oldest voice over 88 % smoothed load; one more voice back after about a second under 70 % predicted). The allocator counts the voices
  playing against the cap and steals. Never active unless fed (hosts, tests); budget 0 switches it off. Tests: `framework/tests/test_voices.cpp`.

## 2026-12-23: Slew, Math, Func and Range

- **`Slew`, `MathOp`, `Func`, `Range`** (`T_SLEW_V / _G` ... `T_RANGE_V / _G`, synth_modules.h): the modular catalog's math modules as engine nodes. Their
  inputs are parameters with a base value (Q12) that cables add to (a cable's range is 2.0), so several sources sum; the output is a +-1 control signal,
  fast when a wired input is. Tests: `framework/tests/test_math_mods.cpp`.

## 2026-12-23: KeyMap and Random

- **`KeyMap`** (`T_KEYMAP_V / _G`, synth_modules.h): a pitch CV in, `(key - centre) / span` out, -1 to +1; the note follower's engine module.
- **`Random`** (`T_RANDOM_V / _G`): Step, Smooth, Note (a new value on each gate edge) and Noise, with a Slew and a unipolar option; each instance seeds
  its own sequence. Tests: `framework/tests/test_sources.cpp`.

## 2026-12-23: the note stage

- **`engine/core/note_fx.h`**: `NoteFx`, between the notes played and the voices: an arpeggiator (six orders, octaves, rate, gate, swing, latch),
  chords, a harmonizer, echoes and a scale snap. `Engine::set_note_fx` (`Cmd::NoteFxSetup`); off, notes go to the voices as before. The sequencer's
  notes go through it when `NoteFxSetup::seq` is set. `SeqEvent` consumers: the MIDI sink hears the sequencer's and the stage's own-clock notes.

## 2026-12-20: colour in popups

- **`ui/gui.h`**: `gui_style_t.ink(g, GUI_INK_*)`, an optional hook that colours what popups and pies draw (NULL: one colour, as before).

## 2026-12-20: pie menus

- **`ui/popup.h`**: a new popup, `POPUP_PIE`: up to 8 options round a disc (`popup_pie`, `popup_point`), and `pie_draw` / `pie_next` for
  a screen with a menu of its own.
- **`control/gesture.h`**: `gst_stick_oct`, the stick as eight directions.

## 2026-12-20: slide steps

- **`SEQ_MODE_CLASSIC`** (`core/seq_paths.h`), played as a forward list.
- **`SeqStep.slide`**, `SeqEvent.slide`: a slide step is held into the next one, which ties a note of the same pitch.
- **Engine**: a slid note on a one-voice sound is played legato and glides, over 60 ms when the sound's Glide is off.

## 2026-12-20: MIDI

- **`control/midi.h`** (header only): a byte parser (running status, real-time bytes inside a message) and a follower of a received
  clock (tempo, and the place in beats since Start).
- **`hal/hal_midi.h`**, `boards/esp32/midi_esp32.cpp`: the wired port on UART1; nothing on a board without `PIN_MIDI_RX` (HWV2: 12 in,
  11 out).
- **Engine**: `sync_clock` (a tempo in thousandths of a BPM with a trim), `set_bend` (all sounding voices), `set_seq_note_sink` (the
  synth sequencer's notes as they are played), `pads_take_started` (which pads started since asked last).
- `T_TRACK` plays when the clock is within 0.5 % of its sample's tempo (it asked for the same number before).

## 2026-12-20: a switch for the punch keys

- **`T_PUNCH`** (global, `modules/sampler_modules.h`): after an effect, inputs its dry and its wet (stereo each); passes the wet while
  on, the dry while off, with a 5 ms fade. The effect runs on either way.

## 2026-12-20: a player that follows the clock, and a recording that waits for it

- **`T_TRACK`** (global, `modules/sampler_modules.h`): one sample looping on the transport (beat 0 is its start), joined at the clock's
  place when built mid-run, silent with the clock stopped or at another tempo than the sample's; its gain is live.
- **`CaptureTap::arm(..., wait_clock)`**: armed before a run is started, it records from that run's first bar.

## 2026-12-20: Pads: live notes with a pitch, and poly pads

- **`PADSEQ_NOTE` / `PADSEQ_NOTE_OFF`** (`PadSeqEvent`, to the `Pads` module by `set_blob`): a pad started `pitch` semitones over its
  tune and that note let go, found by its pitch. `PADSEQ_RELEASE` and `PADS_RELEASE` do not stop such notes.
- **`PadBlob.poly`**: a start at another pitch leaves the pad's sounding voices (the same pitch is cut); Next follows when the pad's
  last voice ends.

## 2026-12-20: the simulator's card makes missing folders at a write

- **`storage_write`** (`boards/desktop/storage_sim.c`) makes the folders that lead to the file, as the ESP32's does.

## 2026-12-20: the pads' sequencer: a pitch on a hit, muted pads (from the Ritual Machine, its ADR-067 and 072)

- **`PadHit`** is 6 bytes and has a `pitch` (semitones over the pad's tune); `kPadSeqChunk` 40 (was 60). `PadSeqEvent` has the pitch
  too, and two more kinds: `PADSEQ_MUTES` and `PADSEQ_FLIPS`, 8 pads of a mask each.
- **`Engine::pseq_hits`** takes the pads muted while that pattern plays (default none): the sequencer tells the `Pads` module as it
  takes the pattern, before its first hits. A routed pattern (`pseq_route`) sends no mutes.
- **`Pads`**: a pad is silent when its own mute or the pattern's is on, turned round by a flip.

## 2026-12-20: a mark at the end of a list's line (`ui/popup`)

- **A CHOOSE option may carry a mark**: what follows a `\t` in its text is drawn at the row's right end. The Ritual Machine puts a cross on the values a quick page already has.

## 2026-12-13: the Strings voice's copies and its modulation (from the Ritual Machine, its ADR-059)

- **`Strings`**: `StrCopies` has a level for each copy of a key; `STR_LP_VEL`, how much the velocity opens the lowpass; parameters that cables move, read once a block: `STR_PITCH`, the detune, the pulse
  width, the level and the cutoff. Without a cable they cost nothing, and the sound is as before, bit for bit.
- **`VoiceOut`**: a pan for each copy of a key (the blob `VoicePans`). Without it, the `pan` parameter as before.

## 2026-12-13: the repo builds on Linux

- **The same scripts on Windows and Linux** (PowerShell 7 there). `framework/tools/host_env.ps1` (new) is the one place that knows where the
  compiler, SDL2 and PlatformIO are; every script takes them from it. VS Code's tasks use `pwsh` on Linux.
- **`tools/setup.ps1`** (new): `lib/u8g2` (2.36.18, the firmware's version) and `lib/minimp3` at fixed commits; on Linux also PlatformIO's Core and the
  key scanner's platform (CH32V), fixed at a commit that fixes its SDK too. `apps/HWV2_scanner/flash.ps1` finds `objcopy` by its GCC 15 name as well.
- **`tests/test_exact.cpp`**: the Filter's and the Reverb's checksums are pinned per system. The two C libraries round the last bit of `sinf`,
  `expf` and `expm1f` differently; the engine is unchanged.

## 2026-12-12: the clock of a host (for the Studio's plugins)

- **`Engine::play_clock`** (`engine/core/engine.h`): the tempo and the place in the song, given by the audio thread before each block. The
  place may jump. `MotionSeq` then follows the song (`seq_pos_at`, `engine/core/sequencer.h`), not the step sequencer. The boards do not call it.
- **`Transport::mbpm`**, thousandths of a BPM, replaces `bpm`. The Glitch's Div is computed from it: at a whole tempo, the same length as before.
- `mod::engine_tempo` (`modular/engine_adapter.h`): the tempo of the engine modules in a patch, 120 BPM until it is called.
- New tests: one here (the Glitch at 93.7 and 121.35 BPM) and one in the Ritual Machine's (a lane under a host's clock is, sample for sample,
  the lane under the step sequencer). The library's tests: 244.

## 2026-12-12: notes on the audio thread (for the Studio's plugins)

- **`Engine::play_note_on` / `play_note_off` / `play_all_off`** (`engine/core/engine.h`): notes given by the audio thread itself, between
  two `render()` calls, beside the control thread's (ADR-024, addendum). `render()` does what it did.
- New tests in `test_threads.cpp` (3): such a note sounds bit for bit as a posted one, comes after what was posted before it, and is
  never lost beside rebuilds, values and the control thread's own notes. The library's tests: 243.

## 2026-12-12: the FM voice's operators (from the Ritual Machine, its ADR-058)

- **`Dx7`** has parameters that cables move: `DX7_PITCH`, `DX7_FB`, `DX7_LEVEL1` .. and `DX7_RATIO1` .. for each operator, read once a block. Without a cable they
  cost nothing.
- **`Dx7OpCfg`**: `vel` (the velocity on the operator's level) and `key` (its level along the keyboard), 0..100 %; `level`, what `gain_q28` was made from; `mute`.
  All 0 but `level` = the sound as before, bit for bit.
- **`engine/modules/dx7_wires.h`** (new, header only, C and C++): the 32 algorithms' wiring, moved out of the module, and `dx7_wires()`: who modulates whom, who is heard, who has the feedback.

## 2026-12-12: the step sequencer's modes

- **`engine/core/seq_paths.h`** (new, header only, C and C++): the Euclidean pulse, the snake's and the chess pieces' paths over a
  board of 16 steps, and a tree of nodes (which nodes a node sends the beat on to). Plain data and pure functions: the engine plays them, a screen draws them.
- **`SeqSetup`** has a mode (`SEQ_MODE_LIST`, the list as before, is the default) and its settings. A pulse that starts again every n bars
  is placed from the clock, not counted. In a tree several steps may start in the same slot. `StepSeq::chance(step)`, a new virtual: the chance of the
  wire into a node. `Engine::seq_nodes()`: the nodes of the slot that plays.

## 2026-12-12: what a release holds (from the Ritual Machine)

- **`tools/release.ps1`** (new): `New-ReleaseImage`, an app's firmware and the USB card reader's merged into one image written at
  address 0 (the card reader optional; builds that are missing or older than the last commit are refused); `New-ReleaseSimulator`, the
  desktop programs with their DLLs, a card folder, the demo samples and the licence notices in a zip. An app's script gives its names.

## 2026-12-12: the battery and the card told with popups (from the Ritual Machine)

- **`ui/notices.h`** (new, header only): `notice_battery`, the charge looked at now and then, a note when it is low and a message to
  confirm when it is almost empty, each once until it was charged (the app gives the levels); `notice_card`, a card event of
  `hal_storage.h` as a popup: in, out, too slow, folders to make (asked first), made or not. English texts.
- Its tests are in the Ritual Machine's UI suite, with the popups' own (`test_power.c`, `test_card.c`).

## 2026-12-12: short and held presses, a joystick as four buttons (from the Ritual Machine)

- **`control/gesture.h`** (new, header only): `gst_down` / `gst_held` / `gst_up`, a press that does one thing at its release when short
  and another while it is still down when held, never both; `gst_stick_dir` / `_move` / `_repeat`, a joystick as four buttons with a
  dead zone, a first wait and a repeat. The app owns the states and gives the times and the dead zone.
- New tests: `test_gesture.cpp` (3).

## 2026-12-11: keyboard scales (from the Ritual Machine)

- **`control/scale.h`** (new, header only): 14 scales on a root, in key or chromatic, three directions over a block of keys of any
  size. `scl_key_index` (a key's place) then `scl_semis` (its note), `scl_in_key` / `scl_is_root` for the LEDs, the names, and the
  line of a settings file (`scl_to_text` / `scl_from_line`). The app owns the setting (`scl_keys_t`, four bytes).
- New tests: `test_scale.cpp` (3).

## 2026-12-11: what an app keeps on the card (from the Ritual Machine)

- **`control/persist.h`** (new, header only): an app lists what it keeps (`persist_def_t`: a text file's path and its two text
  functions, or its own load / save for several files), and each item is written by itself a moment after it changes, tried again
  when a write fails, held back while something is only being tried, written at switch-off (`persist_save_all`), and settled with a
  card that shows up (`persist_card`: edited here = written, else read; what was edited is found before anything is read). An item
  says it changed by `persist_touch` at the edit, a `rev()` number, or its own `changed()`. The delay runs from the first change, or
  from the last one (`settle`). The header's comment has an example.
- New tests: `test_persist.cpp` (4).

## 2026-12-11: mapping words, firmware dev tools, sprites, a serial client (from the Ritual Machine)

- **`control/macro.h`: a mapping as words.** `ctl_map_to_text(map, fn, ctx, out, n)` / `ctl_map_parse(line, macros, fn, ctx, out)`:
  `"<target> [range MIN MAX] [curve NAME]"`, the target's words from the app's two functions, a macro's (`mac N`) the library's.
  Range and curve are written only when not the plain mapping; parse reads one line, leaves out a bad range or an unknown curve.
  New test: `macro_mapping_as_words_round_trips`.
- **`boards/esp32/`: three firmware dev tools any app can build in**, moved from the Ritual Machine:
  - `bench_esp32.*`: the boot micro benchmark, flag `DEV_BENCH` (was `HWV1_BENCH`; `fft.cpp` / `stft.h`'s piece timers follow it).
  - `perf_stream_esp32.*`: the live stream of `tools/perf_view`, `DEV_PERF_STREAM`. `perf_stream_init(PerfSource)`: the app's
    `EngineHost` (profile, heaps, scope tap), optionally its graph build count and how `perf tap N` picks a node.
  - `card_reader_esp32.cpp`: the USB card reader firmware, flag `CARD_READER_FIRMWARE` (was `HWV1_CARD_READER`, in every board
    file that tests it). The app gives its title and picture: `card_reader.h`.
- **`tools/gen_ui_sprites.py`**: an app's PNGs (`assets/UI_Sprites/{8,16,24,64}`) to C sprites and `ui_sprite(name)`; `--app`,
  `--assets`, `--out`.
- **`tools/board_serial.py`**: the board's serial port from a script, opened without a reset (DTR / RTS low), read line by line on
  a thread (`Port`, `wait_for`), `esp_ports()`.
- **`host/png.h` is plain C** (header only, also C++): `png_write_rgb565(path, frame, w, h, scale)`, scale now always given. The
  files it writes are the same.

## 2026-12-11: the engines rendered for the UI's picture

`osc_engines.h`: `oscx_render_preview(mem, engine, timbre, morph, pitch, settle, decim, out, n)` renders an engine alone from a new
note (a fresh instance made in `mem` and freed: the same values give the same picture, the random engines included);
`oscx_preview_view(engine)` says what to show (a wave, one that changes as it plays, a decay, a long stretch) and
`oscx_preview_periods` how many periods make one of the picture's (SUBH: its lowest subharmonic). SUBH's divisor sets are a table
of the file (`kSubhSets`). The engines' code is unchanged: every `OscEngines` function compiles to the same instructions.

## 2026-12-11: the engine's scope tap

`Engine::set_tap(node_id)` copies a node's first output (of the voice started last, for a voice node; a float block as q15) into a
ring of `kTapLen` = 1024 samples each block; `tap_read(out, n)` gives the last n, from any thread. The block's runs go through
`run_tap`, which splits only the tapped voice's run after the tapped step: off, it costs one comparison per run. QEMU (4 voices,
GENDY, Filter, Env, Vca): +43 instructions a block off, +347 on, the output bit-identical; HWV2: +386 cycles a block on (0.22 %),
no module slower with a reader on the other core. The ring lives in the engine object (2 KB).

## 2026-12-10: GENDY no longer clicks

`osc_engines.cpp`: the walk moves every breakpoint at the end of a cycle, point 0 included, while the last segment is heading
for it, so the wave jumped once a cycle (up to Timbre x 0.5 of full scale: clicks from about 30 % on low notes). A segment now
starts where the previous one ended; the moved point 0 is used from the next cycle. Tried on HWV2: no more clicks.

## 2026-12-10: the desktop program in one window, drawn like the real board

The simulator's two windows (the screen, borderless, dragged along by the panel window) are one: the board's front at its
proportions, painted at the window's size, with the screen in it.

- `boards/desktop/sim_board.h` / `.c`: a board's **front** (`sim_front_t`, in mm): its case, the window of its screen, its parts'
  places by control name, what else shows (slots, a microphone's holes, the keys' recesses, a switch). `kSimFrontGrvMini` is HWV2's,
  from the user's front view of the case (2026-12-10) with the screen half as large again as the board's (44 x 55 mm of pixels):
  the keys and K1..K4 5 mm to the left, the microphone, R1..R3, the joystick and B1..B3 lower, the lanyard's hole left out. The
  panel board uses it too. A board without a front (HWV1) is drawn from its table's places in a plain case, its screen at
  `HWV1_SCREEN_PLACE` (a corner on the grid). `HWV2_SCREEN_PLACE` and `PANEL_SCREEN_PLACE` are gone.
- `boards/desktop/sim_paint.c` (new): a small software painter (smooth shapes, light, shadow, the 5 x 7 font, a clip).
- `panel_sim.c` paints the board at the window's size: the case, keycaps seen from above lit whole by their LED, soft-touch
  encoders, translucent pots lit from inside, knurled, with a chamfered top (as on the groovebox), the joystick, the
  buttons (B1..B3 flat on top). The VU meter plays as on HWV2: its six LEDs behind the light pipe (`DECO_VU`), green, orange, red,
  lit by the peak of what the audio output plays (`audio_out_sim_peak`), with the board's levels and fall (`hwv2_layout.h`, which
  now holds the meter's colours too: `kHwv2VuColors`). LED colours go through a gamma of 1 / 2.2: a LED looks brighter than a screen's colour of the same value. The background
  is kept between frames, and only the parts that changed are painted again (a playhead: a few keys a step). The mouse over a part
  names it and its PC keys.
- `boards/desktop/sim_window.c` (new): the window, one renderer, the board's picture and the screen as textures; the screen fills
  its glass at any size: drawn at the next whole multiple of its pixels, then smoothed down to the size (sharp pixels, blended edges). Resizable; F11 or Alt+Enter: full screen. It opens at the
  largest size at which the screen has whole pixels that fits the monitor (`OLED_SIM_WINDOW=<w>x<h>`: a given size). No vsync:
  the app keeps its own pace.
- `input_sim.c`: the PC keys written on the parts are the keyboard's own labels (`SDL_GetKeyFromScancode`): AZERTY shows A Z E R,
  Q S D F, W X C V; the digits stay digits. A change of layout while it runs renames them.
- `display_sim.c` makes the screen's frames and opens the window at `display_init`.
- HWV2's and the panel's table places (`px`, `py`) are HWV2's PCB (GRV-mini.kicad_pcb). K1..K4 stay on one row there (K2 and K4
  sit lower on the PCB, and on the drawn front): the Ritual Machine's knob legend lays its cells out like the column knobs' places
  (`controls_place`), on the board too.
- u8g2's SDL backend (`lib/u8g2/sys/sdl/common`) is no longer built: `lib/u8g2` needs only `csrc/`. The Studio links
  `apps/studio/src/display_none.c` in place of `display_sim.c` (it never shows the board's screen).
- `OLED_SIM_PANEL_SHOT=path.bmp` saves one picture: the window, the board with its screen.
- Tests (`tests/ui/test_controls.c`): every board laid out on its case (every part on the case's face, none on another, on the
  screen's window or on the microphone); HWV2's screen top right, 44 x 55 mm, with R1..R3, the joystick and B1..B3 under it, the
  joystick under its middle, the keys a key pitch apart, every HWV2 part placed by the front.

## 2026-12-09: oscillators no longer click when their values move

A knob's steps and a modulation read once a block jumped some oscillators' waveforms: Pulsar (Timbre, Morph), FM2 (Timbre), Terra
(Timbre, Morph), Buzz (Timbre), the Osc's PW knob, Terrn a little. `tests/test_osc_clicks.cpp` counts the samples that step further
than the oscillator ever does held anywhere in that range: from up to 1645 a second to none.

- `dsp/smooth.h` `BlockGlide`: a q15 value read once a block glides (about 3 ms) and gives a line from the last block's value to this
  one's. Still, it costs a compare.
- `OscEngines`: Timbre and Morph glide; FM2, FOLD and SSAW run the line every sample; Terra's orbit moves along it; a Pulsar takes a
  new width or cycle count as a period starts. `MiOsc`: Timbre, Morph and Harm glide, each chunk on the line. `Osc`: the PW knob
  glides along the line, added to the PW cable.
- Braids `RenderBuzz`: a moving Timbre crossfades every sample (one zone is 1/16 of its range). Braids' analog oscillator keeps the
  parameter and the pitch through the `Init()` of its first call: a note's first 16 samples played at 0 and C4.
- Instructions per 32-frame block, one voice, ESP32-S3 in QEMU (held / the knob moving / an LFO), before and after:

| | held | knob | LFO |
|---|---|---|---|
| Osc pulse (PW) | 841 / 864 | 841 / 1737 | 1284 / 1307 |
| Pulsar | 2976 / 3026 | 3039 / 3705 | 3602 / 3681 |
| FM2 (Timbre) | 2383 / 2386 | 2385 / 2499 | 2419 / 2502 |
| Fold (Timbre) | 2318 / 2246 | 2319 / 2683 | 2346 / 2686 |
| Terra | 4911 / 4272 | 4914 / 4673 | 4961 / 4675 |
| MiOsc Buzz (Timbre) | 3237 / 3312 | 3241 / 3413 | 3225 / 3462 |

- `tests/test_exact.cpp`: the Osc and MiOsc checksums re-pinned (the moving values; still values are as before but for the Braids
  models' first call).

## 2026-12-04: .wav and .mp3 decoded a piece at a time

- `engine/offline/import.h`: `WavDecoder` and `Mp3Decoder` read through a `ByteSource` and hand out mono q15, for a job that makes a sample on the board (the
  Ritual Machine's import folder). `note_from_name` (the root note in a file's name) is shared with `tools/smp_convert.cpp`.
- `engine/offline/minimp3.h`: minimp3 (CC0) with its working memory given by the caller; its changes are named at its top.
- `engine/sampler/running_peaks.h`: the .smp overview while the length is not known yet (was in the Ritual Machine's recordings).
- The boards' card: 9 files open at once (was 8).

## 2026-12-03: `leds_set_brightness` takes a percentage

- `hal_leds.h`: 0 (off) .. 100 % of the board's limit (`HW_LED_MAX_BRIGHTNESS`), so an app need not know the limit. It was 0..255, cut at
  the limit, and nothing called it. An app that does not call it keeps the limit, as before.

## 2026-12-03: PNoise and the Plaits drums

Cycles per 32-frame block, one voice, on HWV2 (A3, held):

| | before | now |
|---|---|---|
| MiOsc PNoise | 29578 | 9212 |
| MiOsc PBass, PBassS | 26372, 19442 | 15524, 14878 |
| MiOsc PSnare, PSnrS | 21368, 19994 | 12672, 14882 |
| MiOsc PHat, PHat2 | 13152, 22120 | 10134, 14154 |

- The ways of the five models below (`Recip`, `Line`, the state in locals, no second output). `SoftLimit`, `SoftClip` and the filters'
  coefficients (`fdsp_filter.h`) use `Recip` too.
- **PNoise**: a square root and seven divisions a sample were the coefficients of three filters, two of them for `aux`: one filter, its
  coefficients once a block.
- **PSnare**: five resonators, of which Tone lets two be heard up to 2 / 3: the others are not rendered, and do not ring.
- **PHat2**: its six oscillators as three pairs in their own loop. **The drums' free-running mode is gone**: MiOsc always strikes them.
- **A bug of Plaits' PBassS, fixed**: two of its envelope's values were never initialised (a note could start from what the memory held).
- The sound: PBass, PHat, PSnrS within 1 LSB of before; PBassS and PHat2 within about 65 LSB (the median -90 and -75 dB); PSnare within
  3 LSB, but when Tone moves during a hit; PNoise the same noise, its filter along a line a block when Morph or Harm moves at audio rate.
  The board against the Studio (the ones without noise): within 1 LSB, PBass at full Harm within 30 (it feeds back on itself).
- Deleted, unused: `sample_rate_reducer.h`, `Oscillator`, `SineOscillator`. Test: `mi_osc_noise_and_drums_are_bit_for_bit_the_pinned_ones`.

## 2026-12-03: five Plaits models at a quarter to a half of their cost

Cycles per 32-frame block, one voice, on HWV2 (A3, held):

| | before | now |
|---|---|---|
| MiOsc VA | 46408 | 10828 |
| MiOsc VAVcf | 47320 | 16089 |
| MiOsc PhDist | 45824 | 11814 |
| MiOsc Grain | 39846 | 11062 |
| MiOsc Terrn | 34530 | 18698 |

- **Their second output (`aux`) is gone**: MiOsc plays the main one only. It was two of VA's four oscillators, half of PhDist, the Z
  oscillator of Grain, VAVcf's high-pass.
- **Divisions**: a float division is a library call of about 60 cycles, and these did up to ten a sample. `fdsp::Recip`: the FPU's seed
  (`recip0.s`) and two Newton steps, 7 instructions (QEMU has no `recip0.s`: `-DSC_NO_RECIP0`). What does not move (the slopes of a wave,
  the filters' coefficients, Grain's window) is worked out once a block, along a line when it moves.
- **`fdsp::Line`**: `ParameterInterpolator` ends a rounding short of its target, so a held note never was still. `Line` ends on it.
- A sample with no edge and no reset in it by a short way; Grain's two grainlets share the carrier they have in common.
- The sound: Grain, Terrn, VA and PhDist within -55 dB of before at worst, the median -87 dB or lower; VAVcf within a few LSB once the
  note has settled (its first ring, at a high resonance, is a little different). The board against the Studio: within 2 LSB.
- Not done: their code in internal RAM. Four measured: 3 000 to 4 200 cycles less each, but the five take 17 KB, and the fast heap went from
  38.9 to 20.4 KB.
- Tests: their checksums in `mi_osc_analog_models_are_bit_for_bit_the_pinned_ones`.

## 2026-12-02: cheaper oscillators; the Filter's clip setting

Cycles per 32-frame block, one voice, on HWV2 (`module_costs.py`, the same day before and after; A3, a saw's or a pulse's edges cost more
on high notes). The work was done on instruction counts in Espressif's QEMU, then measured here.

| | before | now | output |
|---|---|---|---|
| Osc Pulse, Tri, Saw (Sine: 910) | 1518, 1694, 1086 | 1110, 1286, 992 | bit for bit |
| Osc Mip: Saw, Tri, Pulse | 2690, 2855, 3099 | 1024, 1012, 1622 | bit for bit |
| Osc Naive: Saw, Tri, Pulse | 2366, 2530, 2548 | 680, 742, 872 | bit for bit |
| OscEngines Tonewheel | 7943 | 2558 | -70 dB from nine ideal sines at worst |
| OscEngines SSaw, SubH | 7425, 7410 | 5288, 4864 | bit for bit |
| MiOsc SinTri, SawSq, Morph, SqSub, SawSub, Buzz | 9054, 7560, 7778, 7482, 7622, 5464 | 4880, 3969, 4428, 4070, 4124, 2840 | bit for bit |
| MiOsc CSaw, SqSync, SwSync | 4558, 7470, 4902 | 2506, 4593, 3483 | bit for bit |
| MiOsc 3Saw, 3Sq, 3Tri, 3Sine | 7181, 10612, 7334, 6530 | 4882, 5726, 4745, 4268 | bit for bit |
| MiOsc Chip | 27107 | 7280 | a few LSB (about -80 dB) |

The board against the Studio, A3 held: 17 of these waves identical on all 8192 samples, Vowel and the filter's three Clip settings within
1 LSB on 20 to 30 samples.

- **Osc** (`synth_modules.cpp`): the Mip and Naive qualities ran the general loop, which chooses the wave again at each sample: they
  cost twice the PolyBLEP they were meant to save on. One loop per wave now; the pulse is a constant but beside its edges; the edges'
  distances by a 32-bit divide (`dsp/osc.h` `edge_q15`, exact) instead of the 64-bit library call. One copy of the code for both scopes
  (`OscBase`, and `FilterBase` the same way).
- **Tonewheel**: Timbre brings the drawbars in one after the other, so those fully in are always the first m: their sum is a table
  (`kDrawbarSum`, 16 KB of flash, `gen_wavetables.py`), the one partly in a sine beside it. A high note whose drawbars pass Nyquist plays
  its sines as before.
- **Braids' analog oscillators**: no sync where there is none, the state in locals, a still parameter not interpolated, the samples
  without an edge apart; SinTri's two folded waves in one loop. They and the macro oscillator's renders run from internal RAM.
- **Chip** is a chord machine: five hard-synced squares and a NES triangle bass. The bass was rendered and thrown away (MiOsc plays the
  main output); a voice at level 0 was rendered; a held note never was still (the frequencies' lines ended a rounding short of their
  target, so each block divided and ramped again).
- **A bug of Plaits' Chip, fixed**: its fifth voice was never initialised (upstream stops at the chord's four notes). It started from
  what the memory held, the model selected before: a random phase, or a value that made its loop endless (seen on the desktop).
- **Filter**: `FLT_CLIP` Hard (as before, the default), Soft (a knee from -3 dB), Room (the input turned down as the resonance goes up,
  then the knee): the filter asks for 3 to 9 dB over full scale from one full-scale saw as soon as it resonates, its q15 output cut that
  off. Distortion of a 110 Hz saw at 587 Hz, Q 4: Hard -11 dB, Soft -11 dB, Room -40 dB. All three stay, the
  player's choice (the user, 2026-12-03).
- **Internal RAM**: these modules' code there went from 64.6 to 56.4 KB, the Braids and Chip loops now in it included.
- **SSaw, SubH, Vowel**: their saws and squares tested for an edge once. Vowel is forced inline: an edit elsewhere in the file made the
  compiler put it out of line, in flash (+27 % on the board): compare every engine after an edit of `osc_engines.cpp`.
- Tests: `mi_osc_analog_models_are_bit_for_bit_the_pinned_ones`, `tonewheel_is_its_nine_sines`, `filter_clip_settings`.

## 2026-12-02: the card writer makes a file's folders

- `boards/esp32/card_task.cpp` (`run_file_job`): a file written whole (`storage_write`) gets the folders that lead to it first
  (`make_parents`): a preset sent into a sub-folder (`presets/Bass/Wobble.preset`, the Studio's Send) failed there. Not tried on the
  board yet (the next flash).

## 2026-12-01: the Shaper: one Lofi mode, an output gain, bits and rate after every mode

- `engine/modules/synth_modules.*` (`Shaper`): Crush and Decim shared one `default:` case (the hold's length from the drive, the
  bits from `SHP_BITS`): two names for one effect. Now `SHPM_LOFI` (3) replaces both (`SHPM_DECIM` is gone, `SHPM_N` = 9): no
  curve, the gain in clipped. After every mode a lo-fi stage: `SHP_RATE` (a sample-and-hold at `12 * 256 * log2(Hz)`, a fractional
  phase step, off at or above the sample rate: the default) then `SHP_BITS` (1..16, default 16 = off; was 8). `SHP_OUT`: the gain
  on the wet signal before Mix, in 1/256 octave (-4..+2). `drive` now goes down to -2 octaves. `modular/engine_adapter.cpp`'s
  mode names follow. Tests: `shaper_curves` (Lofi, the bits after Tanh, Out), the decimate test on `SHP_RATE` (1/8 of the
  sample rate and 300 Hz); the library's 211 pass.

## 2026-12-01: an empty graph is compiled in the bulk heap

- `engine/core/engine.cpp` (`Engine::load`): a graph with no node (the silence a section switch loads between two graphs) has its plan
  in the bulk heap. In the fast heap it sat between the old graph's freed modules and split the room the next one is built in: the
  Ritual Machine's synth came back from the Pads section with 12 KB less fast heap than at a fresh start (its free-routing graph,
  ADR-054, filled the heap closer than before and showed it). The library's tests: 211 pass.

## 2026-12-01: tried on the second prototype (no code change)

- **Tried by the user on HWV2 and working**: the USB card reader firmware (`hwv2_card_reader`), the codec's output levels on the
  headphones, CN2 and the speaker, the VU meter on LEDs 5..10. A little click remains at the start and the stop of the sound.
- **The joystick push acting as Shift** (a fault between U2's pins 4 and 5) repaired on the user's board with jumper wires.
- **Listened to**: the LP6 / Ladr / ChLP filter types and the convolver (it needs more impulse responses).
- QEMU installed on the user's machine for `tools/module_bench`.

## 2026-12-01: HWV2's crackle since the audio input (MCLK on the wrong divider)

- **The fault**: since the input's commit (afedd4d), every sound on HWV2 had a steady crackle that grew with the voices; the simulator
  and SynthLab Studio were clean. Found by flashing older builds (096222f and be11ffb clean, afedd4d not). **The cause**: with the I2S
  port both ways, the receive channel's setup (ESP-IDF 5.5.5, full duplex) binds MCLK to the receive side's divider
  (`I2S0.rx_clkm_conf.mclk_sel` read 1 after it): the same frequency, but not locked to the BCLK / LRCK the transmit side makes.
- **The fix** (`boards/esp32/audio_out_esp32.cpp`): `mclk_sel = 0` after the setup (MCLK from the transmit side's divider). And the
  receive DMA now runs only while the input is on (the audio task enables and disables it); that alone did not remove the crackle.
  Tried by the user on HWV2: clean, the Input type still works.

## 2026-11-30: the audio input (the ES8388's jacks; the Ritual Machine's Input type, its ADR-053)

- `boards/hwv2/codec_es8388.h`: `codec_es8388_input(input, gain_db)` turns the ADC on after the start (jack CN3 = LIN1 / RIN1, CN4 =
  LIN2 / RIN2; the mic amplifier 0 .. +24 dB) and later changes the jack and the gain; it restarts only the ADC's state machine.
  `codec_es8388_input_off` powers it down. `apps/HWV2_selftest` uses it for a mic loopback (K2 monitor, K3 mic amp, B3 jack, a level
  meter on the 4 x 4 and on serial): **tried by the user, an SM58 on CN3 works**.
- **`hal/hal_audio_in.h`**, a new HAL area: `audio_in_set(on, jack, gain_db)` (control thread) and `audio_in_read(stereo, frames)` (inside
  the render function: the latest frames, silence while off). ESP32 (`audio_out_esp32.cpp`, a board with `PIN_I2S_DIN`): the I2S port
  both ways; the audio task reads the input only while it is on, and that read then paces the task; a ring between it and the
  render, at most one 64-frame buffer of extra latency; a read that times out leaves the input silent for good. The board hook
  `board_audio_in` sets the converter up (HWV2: the codec; HWV1 and the card readers: none). Desktop (`audio_out_sim.c`): the system's
  default microphone, an SDL capture device opened while the input is on, a lock-free ring.
- **`engine/modules/builtin.h`: `AudioIn` (`T_AUDIO_IN`)**, a global node: the platform's reader (`set_audio_in`) as two outputs, Chan
  (L, R, sum, difference, stereo), Level (Q12, up to +12 dB), Tap (the recording tap takes the input there: a dry recording);
  `audio_in_peak` for a meter. `MasterOut` has a Tap value (1 by default: as before; 0 while an AudioIn feeds the tap). Tests:
  `tests/test_audio_in.cpp`. Not tried on the board yet, except the selftest's loopback.

## 2026-11-30: menus, the clipboard, 16 macros

- `ui/widgets.h`: a popup menu (`wg_menu_open`, `wg_menu_item`, `wg_menu_check`, `wg_menu_separator`, `wg_menu_title`,
  `wg_menu_is_open`, `wg_menu_close`): opened at the pointer, chosen with either button or the arrows and Enter, closed by a press outside
  (which reaches nothing else), Esc, or a frame without its items; the widgets under it do not see the pointer. A knob's or a slider's
  Ctrl+click sets its default, Ctrl+wheel moves a knob ten steps; Tab with Ctrl held is left to the app (Ctrl+Tab).
- `boards/desktop/desk_window.h`: `desk_clipboard_set` / `desk_clipboard_get`, the system's clipboard as text.
- `boards/desktop/sim_card.h`: `sim_card_set_root`, the card's folder for a program that does not run from its app's folder (the
  Studio: the Ritual Machine's `sdcard/`); its path buffers are longer.
- **`control/macro.h`: a set may hold 16 macros (`MAC_SET_MAX`).** The functions checked their index against `MAC_MAX` (8), so the
  Ritual Machine's macros 9..16 (since 2026-11-27) moved nothing when turned and could not be linked. `MAC_MAX` stays 8 (SynthLab's
  sounds, the Studio's SOUND tab); `preset.h` refuses a link past it. Test: `macro_set_of_sixteen_plays_past_the_eighth`.

## 2026-11-30: clean-up

- `modular/module_costs.h` is empty: the HWV1 table of 2026-11-15 was out of date. Same structs, no rows, `kBoardCost` without its
  board, date and measured costs (the budget stays), `costs_measured()` to tell. `tools/module_bench` is to measure the modules again
  and write it. apps/synthlab's bench, which wrote the old one, is removed.
- `upload.ps1 -Board hwv1 | hwv2`, HWV2 by default. `oled_sim.code-workspace` is now `sevenist.code-workspace` (the HWV2 scanner and
  self-test as folders, a task for HWV1). `test.ps1` runs the newer of `studio.exe` / `studio_new.exe` (the studio left open).
- Removed: `apps/gui_mockup` (the node GUI's mock-up, built since), the Ritual Machine's `tools/sample_sim_check.cpp`.
- `upload.ps1 -App HWV2_scanner` builds the scanner and flashes it with its `flash.ps1` (`-Erase`, `-Loop`). BUILDING.md lists every
  script ("Scripts"): the four everyday commands at the root, the tools by folder.
- `boards/esp32/board_pins.h`: HWV1's `HW_CARD_READER_ENV` is `hwv1_card_reader` (the Ritual Machine's environments renamed).
- The drawing kit without what no app used (the user's decision): `gui_center`, `gui_above`, `gui_right_of`, `gui_left_of`,
  `gui_text_rect`, `gui_draw_sprite_selected`, `gui_draw_sprite_centered`, `gui_anim_add_total`, `gui_anim_clear`, `gui_anim_restart`,
  `gui_anim_draw` (`_centered` and `_right` stay), `wg_hover`, `desk_window_title`; DRAWING_KIT.md and README follow.
- Removed, called by nothing: `modular/patch.h` `node_title`; SynthLab's `synth_all_notes_off`. `docs/new_ideas.md`: the ideas built
  on 2026-11-29 (follower, Byte, SubH, Glitch's repeat and stop, Gain) out of the tables.

## 2026-11-30: the second prototype's bring-up firmware

- `apps/HWV2_selftest` (new): a freshly assembled GRV-mini's test before the real firmware: the LED walk (a dead LED or a break in the
  chain), every key, knob, button, encoder and the joystick shown on the LEDs and the serial port with a checklist, the codec playing a
  test tone (volume, pitch, channels, speaker). Flashed from VS Code; what to read is at the top of its `src/main.cpp`.
- `apps/HWV2_scanner/flash.ps1` (new): flashes the scanner's last built firmware on the CH32V006 through the WCH-LinkE with PlatformIO's
  own `wlink`, nothing built (`-Erase`, `-Loop` for one board after another). BOARDS.md and DEVELOPING.md list both.

## 2026-11-29: an envelope follower, two oscillator engines (Bytebeat, SubH), Gain, Glitch, a key's copies

- `engine/modules/synth_modules.*`: **Follower**, engine types 82 `T_FOLLOW_V` and 83 `T_FOLLOW_G` (parameters `FOL_ATTACK`, `FOL_RELEASE`
  in ms, `FOL_GAIN` Q8). In 0 is any audio, out 0 its level (0 .. 1, a control signal: `Rate::Control`): a peak detector, one-pole up in the
  attack time and down in the release time, times the gain, clipped at 1. Integer only (Q30 state, about 6 cycles a sample), no float on
  the audio path; silent input with a zero level costs a fill.
- `engine/modules/osc_engines.*`: two more engines, 19 `OSCX_BYTE` and 20 `OSCX_SUBH` (21 in all). **BYTE**: bytebeat, an 8-bit
  formula of t (8 classics, Timbre picks one, Morph their constant in 16 steps, 0.5 = as published), t at 8 kHz on middle C following
  the key, restarted at each note, a 10 Hz DC blocker (at half scale, so its overshoot is not clipped inside it). **SUBH**: a square and
  three squares at f / n (8 divider sets, Timbre; Morph mixes the square into the subs), each band-limited (PolyBLEP), the subs' phases
  counted from the base's cycles (locked, no drift).
- `engine/core/module.h`: **ModLine**, a Mix moved by a cable: the base plus the modulation (full scale = the whole range), clamped, as a line
  over the block from the previous block's end (no zipper; a fast source is read at the block's end). Without a cable the base, a step of
  0. Every effect with a Mix takes it: Phaser, Flanger, Shifter, Convolver, TunedComb, Delay, Spectral, Chorus (on top of its smoothed
  gain), Reverb, Hadamard (per pass), Ensemble, Shaper. Their unmodulated output is unchanged (the pinned checksums hold); Delay, Reverb
  and Hadamard skip their tank at Mix 0 only when no cable comes into it.
- BYTE's formulas 0 and 4 swapped: Timbre's default (0.5) is the classic `t*(t>>5|t>>8)`.
- The engine's names follow: the catalog (`modular/engine_adapter.cpp`), the Studio self-test, the Ritual Machine's profile names.
- Tests: `tests/test_follower.cpp` (3: attack and release times, a sine's peak and the gain's clip, silence), `tests/test_osc_engines.cpp`
  (3 more: the bytebeat formulas against a reference, a note restarts them, they differ; the subharmonics' mix), `tests/test_mix_mod.cpp`
  (4: ModLine, each effect's Mix at 0 + a full cable = Mix 1 and at 1 - a full cable = dry, the shifter, no step inside a block).
- `engine/modules/fx2_modules.*`: **Gain**, engine types 84 `T_GAIN` (stereo, global) and 85 `T_GAIN_V` (mono, per voice): out = in x
  level x trim (`GAIN_LEVEL` q15, `GAIN_TRIM` in 1/10 dB, +-24 dB). The level's cable: a ModLine for a slow source, every sample for a
  fast one (amplitude modulation). Level 1 and trim 0 copy the input.
- `engine/modules/fx2_modules.*`: **Glitch**, engine type 86 `T_GLITCH` (stereo, global): a one-second stereo buffer (`kGlitchMaxMs`, the
  bulk heap: 192 KB at 48 kHz). While Act (`GLT_ACT` plus its cable, read at the block's end, at least one half) is on: Repeat (the last
  `GLT_DIV` before Act, looped, the buffer held), Reverse (the same backwards), Stop (the live sound slowed to a halt over the Div, linear
  interpolation, the last eighth faded). `GLT_DIV` is one of `GLITCH_DIVS` note lengths at `Transport::bpm` (running or not), re-read at
  each pass. Passes and Act fade over 1.3 ms; `GLT_MIX` (a ModLine), `GLT_DECAY` per pass. Idle it copies the input into the buffer.
- `modular/engine_adapter.cpp`: the Glitch's Mode and Div names.
- `engine/core/engine.*`: **a key's copies**: `set_voice_mode(..., max_voices, copies)` (1 .. `kMaxCopies` = 4, Poly): a note-on starts that
  many voices from the pool, `VoiceState::copy` 0 .. n - 1 (new); the same key retriggers its own copies, a copy never steals one started
  with it, the key's note-off releases them all; fewer voices than copies: as many as there are. Mono plays one. Default 1: as before.
- `engine/modules/strings_modules.*`: the Strings voice plays its copy (`StrCopies`, sent with set_blob: per copy a pitch, a detune added
  to its own, a lowpass cutoff offset, all 1/256 st; n > 1 scales each copy by 1 / sqrt(n)). With n = 1 the output is unchanged.
- Tests: `tests/test_voices.cpp` (2 more: a key's copies from the pool, retriggered, stolen, released, Mono; more copies than voices),
  `tests/test_gain_glitch.cpp` (7: Gain's level and trim, a slow and a fast cable; Glitch's Repeat and Reverse against the slice,
  the Div at another tempo and Dec, Stop's slowing and halt, Act off without a click and the input back bit for bit).

## 2026-11-19: Hadamard, an 8-line FDN reverb (ADR-051)

- `engine/modules/fx_hadamard.cpp`: engine type 81 `T_HADAMARD`, registered by `register_fx_modules` (parameters `HDM_*` in `fx_modules.h`;
  `hadamard_delays` gives its eight prime delays for a size). Stereo in and out, the tank at half the rate, eight int16 lines in one
  power-of-two ring read and written as whole runs per pass, the feedback matrix P . H8 . D (the symmetry of a plain Hadamard network
  broken; ADR-051 has the design and the numbers). 16 + 4 KB of the fast heap at 44.1 kHz.
- `g_sec_prof` has 24 counters (20..23: the Hadamard's stages, printed as `[SEC] hadamard:` by the Ritual Machine's HWV1 profile).
- `tests/test_hadamard.cpp`: 10 tests (prime delays at every size, T60, density and stereo, no ringing mode, damping, silence, the size
  glide, bypass and memory, the level against the plate, host time).

## 2026-11-18: two send buses in the engine (the Ritual Machine's audio cables)

- `engine/core`: `kSendBuses` (2) more voice buses beside the two main ones: `ProcessCtx.send_l` / `send_r`, cleared each block like the
  others. `VoiceOut` has 4 inputs (`in3`, `in4` with their switches `VO_IN3`, `VO_IN4`, off by default: nothing changes for a graph that does
  not use them; a voice ends when all the inputs in use are quiet); `BusIn`'s `bus` reads 0..3 (2, 3: the sends).
- Why: in the Ritual Machine a voice module may now be cabled into a shared one (row M): its cable goes through the voice's amp into a send
  bus, the voices are summed there, a `BusIn` feeds the shared module. SynthLab and the Studio do not use them (the Studio's catalog has its
  own VoiceOut); its self-test passes.

## 2026-11-17: colour for the Ritual Machine's UI (its node GUI rework)

- `ui/canvas.*`: `canvas_init_indexed`, a canvas of a byte a pixel (an index into a palette of RGB565 colours given at the start; the colours
  given to the canvas are indexes), sent with `display_send_indexed` (new in `hal/hal_display.h`).
- `boards/esp32`: `display_esp32_colour_reserve(indexed)` takes the display's colour frames from PSRAM at once (3 x 41 KB RGB565, or
  3 x 20 KB indexed): an application calls it before anything takes the PSRAM (the Ritual Machine's audio engine takes all but a headroom).
  Without the memory it says so once (`[LCD] no memory ...`) and shows the frames in one colour. `boards/hwv2/display_panel.cpp` converts an
  indexed frame tile by tile as it is sent. The ST7735S stays on its reset gamma curve (2.2).
- `boards/desktop/display_sim.c` and the test stubs (`tests/stubs/stub_hwv2.cpp`) take indexed frames too.

## 2026-11-16: seven more OscEngines engines (Pulsar, Tonew, FOF, Terra, Scan, Wind, Foley)

- Engines 12..18 of `osc_engines.*`: Pulsar (pulsaret length / cycles), Tonew (tonewheel organ drawbars; key click + leakage), FOF (four
  formant resonators struck by the pitch's pulse; vowels / bandwidth), Terra (32 x 32 wave terrain on a circular orbit), Scan (32-mass
  ring, 400 updates a second, scanned at the pitch), Wind (clarinet waveguide: the gate is the breath), Foley (rain / wind / fire /
  crackle layers, Morph = intensity). Terra, Scan and Wind use the Karplus buffer as float scratch (no new RAM).
- Rack: the OSC's `Wav` list is ordered simple to complex (72 entries, types A..E in `wave_class`, rack.c): `Wav` is the position,
  `rack_wave_id()` / `rack_wave_pos()` convert to / from a generator's own number (classic 0..5, engines 6..24, MI models 25..: the
  `OC_FIRST_*` constants). The engine mapper, previews, serial commands and tests use the number. No presets existed.
- Not done: LPC speech (needs a frame-data format), Rings-style bank, spectral freeze, swarm (own modules); a bow for Wind; Pulsar masking.

## 2026-11-16: three new OscEngines engines (GENDY, ROSSL, CA)

- `engine/modules/osc_engines.*`: engines 9 Gendy (12 breakpoints random-walking each cycle, mirrored limits), 10 Rossl (Roessler
  attractor, step from the pitch, Morph = c, Timbre = x -> z), 11 CA (64-cell Wolfram row as the wave, 8 rules, generations glide).
  Their state sits in the Karplus buffer (no new RAM). The catalog's names (`engine_adapter.cpp`) and the board's profile names follow.
- Rack: OSC Wav 15..17 (Gendy Rossl CA), the Mutable Instruments models moved to 18.. (OC_FIRST_MI 18, OC_WAVE_COUNT 65); no presets existed yet.
  Cycle costs: to measure on the board (not benched).
- Tests: `test_osc_engines.cpp` (periodic when still, wanders when walking, bounded, pitch within 4 % for the orbit, rules differ).

## 2026-11-15: switch groups

- `modular/patch.h`: `Group`, `Selector`, `Node::group`; `make_group`, `ungroup`, `add_selector`; `patch_switches`, `switch_row`,
  `groups_on`. The list gets a SWITCHES section after MACROS. The text form has `selector` and `group` lines and a node's `@<group>`;
  an older reader skips them.
- The runner skips a group switched off. A bypass group's exits get what came into the group; a selector's other groups send silence.
- `modular/cost.h`: a selector's groups count as their dearest.

## 2026-11-15: the engine types measured; the wallet prices an engine synth

- `modular/module_costs.h`: an `engine` column, each catalog module as an engine type (engine_modules.h) on HWV1. The wrapper adds
  about 1 300 cycles a block plus about 300 per port (Osc 2 049 -> 3 994, ADSR 1 578 -> 3 046, VCA 446 -> 2 272).
- `modular/cost.h`: `PatchCost::engine_total` (with `engine_voice`, `engine_fx`) is the patch exported as an engine synth. It errs on
  the safe side: the default patch at 3 voices is estimated at 62 000, measured at 57 598.
- `modular/engine_modules.cpp`: one shared host for every type (64 copies in internal RAM did not fit the board); a type's
  description is made when it is registered.

## 2026-11-15: the catalog's modules in the engine

- `modular/engine_modules.h` (new): every catalog module (the In / Out ones aside) is an engine module type, "F" + its name (FBody,
  FOsc, FADSR ...). It keeps its float code and features, with q15 ports. Each one nulls against the modular runner between -66 and
  -99 dB (`tests/test_modular_types.cpp`). `register_modular_types(reg)`, or `register_modular_type(reg, "Body")` alone.
  `modular_type_id`, `modular_def_of`. The adapter skips them, so the studio does not list them twice.
- `engine/core/module.h`: `ProcessCtx::silence` (what an unplugged input reads); `Registry::kMax` 128 -> 192 (ids 128..191: the
  catalog's).
- `tools/build_engine_tests.ps1` also compiles `modular/catalog.cpp`, `patch.cpp`, `engine_modules.cpp`.
- ADR-049 addendum 7.

## 2026-11-15: lighter envelopes and Osc; the engine's modules measured

- `modular/modules.h`, measured on HWV1 in cycles per block (before -> now). The output changes slightly, a choice the user made
  ("free").
  - **Osc 8 160 -> 2 047.** It reads its Pitch input at the block's two ends and glides between them (FM stays per sample), and has
    one loop per wave.
  - **ADSR 2 365 -> 1 573.** Its rates are recomputed only when a value changes, and a resting block is filled at once. Cold:
    26 542 -> 2 293.
  - **Perc 7 742 -> 2 022** (Power law 11 454 -> 2 642). It is evaluated every 8 samples with lines between.
  - **LFO 3 151 -> 1 529.** It is evaluated every 8 samples; a square's or an S&H's step becomes an 8-sample line.
- `modular/mdsp.h`: `decay_coef` uses `fast_exp2`, not `expf`, whose code sat in flash. That makes every envelope, compressor, gate
  and smoother cheaper when the cache is cold (Comp3 cold 49 361 -> 6 597, Glue 58 792 -> 9 362). `sin01`, `poly_blep` and
  `fast_log2` are `SC_HOT`.
- `modular/engine_adapter.cpp`: the registration's scratch is 1 MB on the board (16 MB on the desktop) and is given back after.
- `modular/module_costs.h`: 65 modules, the 33 engine modules ("RM ...") included. They were measured through the adapter by
  apps/synthlab's `hwv1_bench_rm`, conversion included, which costs about 1 300 cycles a block a module.

## 2026-11-15: the cycles wallet

- `modular/cost.h` (new): `patch_cost(patch, voices)` adds a patch up from `module_costs.h`. It counts the engine's fixed cost, each
  voice (the VOICE area's modules, a module at its slowest value at its worst, its cables, the engine's share) and the FX area once.
  It also reports the slowest-values total, the modules' state bytes and the modules not measured. `node_cycles`, `cable_cycles`
  and `voices_in_budget` come with it. Checked on HWV1: within 1.3 % of a generated synth's measured cost.
- `modular/patch.h`: `Patch::voices` (1..`kMaxPatchVoices` = 6) is the synth's voice count, set by the patch's designer. The text
  form has a `voices N` line; an older file has none and gets 6, and a count out of range is skipped.
- `engine/core/engine.h`: `set_voice_mode(mode, legato, glide_ms, max_voices = 0)`. Poly then plays on the first `max_voices` voices
  only (it steals among them), with no reload and no memory change. 0 means all voices. Test:
  `a_voice_cap_keeps_poly_on_fewer_voices_without_a_reload`.

## 2026-11-15: the modules' cost on the board

- `modular/module_costs.h` (new, generated by apps/synthlab/tools/module_bench.py from the board): each catalog module's cycles per
  32-frame block (with its inputs fed, its worst value, cold, its start, its state's bytes) and the engine's (`kBoardCost`: the budget,
  the engine's fixed cost and per voice, a generated synth's own work, a modulation cable by curve). Measured on HWV1 at 44.1 kHz.
- `modular/modules.h`, `mdsp.h`: the modules' `process()` and the helpers they call each block are `SC_HOT` (internal RAM on the
  board; nothing on the desktop). Needs `-mtext-section-literals` in a firmware that uses them (apps/synthlab/platformio.ini has it).

## 2026-11-15: Macros in the modular catalog

- `modular/`: a **Macro** module (`MacroM`, the kind Macros): Value 0..100 % out as 0..1, the parameter of a synth made from the
  patch; a Macro cabled onto another Macro's Value is a layer. A node has a name (`Node::name`, a Macro's; in the text,
  `node 7 voice Macro 20 200 "Punch" Value=40`). `is_macro`, `macro_name` ("Macro <id>" without one), `macro_count`, `macro_twin`.
- `patch_slots`: the Macros first, in a section MACROS (`kMacroSection`), a row each; then a section per other module as before.
- `control/preset.h`: a macro destination beyond the list given is not written (a sound cut to an exported synth's values).
- framework/docs/DESIGN.md ADR-049 addendum 5; framework/docs/MODULAR.md.

## 2026-11-15: a sound's name

- `control/preset.h`: a sound has a name, its file's `name "Hollow Kick"` line (`pset_sound_t::name`, `name_cap`; NULL: none written,
  none read; `pset_from_text` says PSET_HAD_NAME). SynthLab Studio's sounds carry it; the board reads past it for now.

## 2026-11-15: the card for every app, a sound's file name

- `app/main_esp32.cpp`: the firmware's entry point starts the card task (`card_task_start`, no hooks: the small files of
  `hal/hal_storage.h`), after `app_start` has listed its folders. SynthLab reads its sounds from the card with it.
- `control/preset.h`: `pset_file_name` ("Kick Lite" -> `Kick_Lite.sound`), the name SynthLab Studio saves a synth's sound under and a
  board reads it by.
- `tests/stubs/stub_hwv2.*`: the stub board has a card, files in memory (`stub_card_put`, `stub_card_insert`, `stub_card_remove`).

## 2026-11-15: a sound as text

- **`control/preset.h`** (new, C, header only): a synth's sound as text, its values by path (`value BODY/Tune 50`; "SECTION/Name",
  the section being the `PARAM_HEAD` before the value, in quotes when it holds a space) and its macros (`macro`, `dest`, `link`
  lines, control/macro.h). Values by name, not by place: a synth that gains, loses or reorders values still reads its sounds, so a
  sound made in SynthLab Studio loads on a board whose engine was exported (and fixed) since. `pset_to_text` / `pset_from_text` over
  any list of `param_desc_t` (the app reads and sets its values), the words and lines (`pset_word`, `pset_line`: quoted words, CRLF),
  the paths (`pset_path`, `pset_find`). It is SynthLab Studio's `.sound` file, moved: the same text, but a value whose name holds a
  space is now quoted (Studio lost such values when it read a sound back; the older unquoted lines still read). `tests/test_preset.cpp`
  (new).

## 2026-11-14: macros, and a macro that drives another

- **`control/macro.h`** (new, C, header only): one control that moves several targets, each through a mapping (`ctl_map_t`: a
  target, Min / Max 0..1 of its range, a curve); a macro (`mac_t`) has up to 8 destinations, and one can be another macro of the set
  (`MAC_KIND_MACRO`): it sets that macro's position, which moves that macro's destinations, down the chain. `mac_add` refuses a link
  that would loop; `mac_apply` walks the chain and calls the app's function for every other target (what a target is stays the app's:
  `ctl_target_t` is its key). The Ritual Machine's macros, joystick axes and Shift / Mod mappings use it (its `macro_t`, `mapping_t`,
  `macro_def_t`; Min / Max were whole percents, now floats that hold the same values: checked against the old code over every range,
  curve and knob value, 2,052,972 comparisons, none differ), and so do SynthLab Studio's macros. Both apps can now link macros (the
  Ritual Machine's MACROS tab, Add; Studio, a macro's handle dropped on another). `tests/test_macro.cpp` (new).
- `control/curve.h`: adding a point to a curve with no points is refused (a compiler warning; such a curve never exists).

## 2026-11-14: response curves

- **`control/curve.h`** (new, C, header only): the response curves a knob's travel goes through. Lin, Exp, Log, S built in (33-point
  tables, linear interpolation); user curves U1..U8 (2..16 points, linear or stepped segments) in a `crv_bank_t` the app owns; their
  text (`curve` / `point` lines). The Ritual Machine's `curves.c` is its bank and its file on the card (its `curve_*` calls unchanged;
  checked against the old file under 4,000 random edits, 477,546 comparisons, none differ). SynthLab Studio's own Exp / Log / S
  formulas are gone: its macros now read the board's tables, the shapes the Ritual Machine plays (at most 0.03 of a range from the
  exact formulas it had, at the top of Exp). `tests/test_curve.cpp` (new).

## 2026-11-14: one parameter descriptor

- **`control/param.h`** (new, C, header only): `param_desc_t`, a value's range, curve (Lin, Log, Int, Enum, a section's Head), step,
  unit, labels, decimals and text style, and the `pdesc_*` functions that step it (fine steps included), move it by encoder detents,
  place it 0..1 and write it. Two text styles, each an app's own: the Ritual Machine's ("4.0kHz", "350ms") and SynthLab's ("4.00k Hz",
  "1.20 s"). Every app's values use it: the Ritual Machine's sound, rack-module and sequencer tables (`synth_params.c`, `rack.c`,
  `seq.c`; `fine_step.h` takes its formulas), SynthLab's `lab::Param` (now a `param_desc_t`; the synths' files are unchanged), SynthLab
  Studio's helpers (`to_norm` ... `format_value` gone), TechnoGen's track values (a descriptor and the dice's sweet spot). No screen
  changes: checked against the old functions on every row of the Ritual Machine's tables and on SynthLab-style values (2.77 million
  comparisons, none differ); `tests/test_param.cpp` (new).

## 2026-11-14: the apps' copies in the library

What the template, TechnoGen and SynthLab each had a copy of (and SynthLab Studio took from SynthLab) is the library's. No behaviour
changed: every test run passes with the same counts.

- **`engine/core/host.h`** (new): `EngineHost`, the engine with its two heaps and the hand-out of its blocks to an audio output that asks
  for any number of frames (`init`, `new_graph`, `load`, `render`, `update`, `shutdown`, `ready`). The three apps' `synth.cpp` use it,
  and the Ritual Machine's `engine_synth.cpp` (its sample bank in the host's memory; `init_memory` / `start` in two steps, its rack's
  graphs allocated in the bulk heap in between). `ready()` is true from the engine's start: before the first load it renders silence.
- **`app/`** (new): the entry points, `main_esp32.cpp` (setup / loop) and `main_sim.cpp` (main), and `app_main.h`, the functions they call
  (synth_init ... synth_sample_rate, app_name, app_start, app_event, app_draw). The apps' six copies are gone: the firmware's
  `build_src_filter` has `+<framework/app/>`, the desktop's `build.ps1` adds `Get-AppMainSources` (`tools/sim_build.ps1`). The engine's
  memory on the board: build flags `APP_FAST_BYTES` / `APP_BULK_BYTES` (64 KB / 256 KB, as before). An app gives `app_name()` (the log
  lines' tag, `[SYNTHLAB]`).
- **The tests' kit**: `tests/test.h`'s `CHECK` takes a printf-style message (`CHECK(peak < 4.f, "%s: peak %.1f", name, peak)`) and counts
  the checks (`tst::checks()`); SynthLab's `check.h` and SynthLab Studio's own `CHECK` are gone. `tests/stubs/stub_hwv2.*` (new): the
  HWV2 board for host tests, TechnoGen's `stubs.*` moved (SynthLab's tests use it too). `host/png.h` (new): the PNG writer of TechnoGen
  and SynthLab (`png.cpp`, two copies; the studio compiled SynthLab's). `host/wav.h` (new): 16-bit and float WAV writers, from
  SynthLab's tests. TechnoGen's tests use the library's `tests/test_main.cpp`.

## 2026-11-14: math modules and the engine's names

- The modular catalog's Math kind: Math, Func, Range (a range converter), Slew (`modular/modules.h`, `catalog.cpp`).
- The engine's choices shown by name in the catalog (`engine_adapter.cpp`'s table, `engine_names_unused`).
  [docs/DESIGN.md](docs/DESIGN.md) ADR-049, addendum 4.

## 2026-11-14: modules in both areas

- Every catalog module but the ends is `Scope::Both`, the engine's modules included (`engine_adapter.h`: the type of the other
  scope is built where the engine lacks one; `engine_type_in` says where the engine has it).
- `mod::LastNote` (`modular.h`): the FX area's note, the last note played. [docs/DESIGN.md](docs/DESIGN.md) ADR-049, addendum 3.

## 2026-11-14: the modular catalog

- **`modular/`** (new): 23 float modules gathered from SynthLab's synths and the engine's basics (Osc, the Kick's Body, Noise,
  the hat's Metal, ADSR, Perc, the Snare's Ratchet, LFO, Filter, EQ3, the Kick's Drive, VCA, Mixer, Ring, Const, Delay, the Kick's
  Room and Glue, the Snare's Gate, and the ends Note / VoiceOut / Voices / Output). They share the engine's module limits and
  each names the engine module that does the same. Also patches of them (text files) and a runner. [docs/MODULAR.md](docs/MODULAR.md),
  [docs/DESIGN.md](docs/DESIGN.md) ADR-049.
- **`modular/mdsp.h`** is SynthLab's `lab_dsp.h`, moved: SynthLab's synths are unchanged (`lab_dsp.h` forwards to it).
- Edited in SynthLab Studio's new PATCH tab, which exports a patch as a SynthLab synth or as an engine graph.
- Later the same day: SynthLab's Basic, FM2 and Kick rebuilt as patches and checked with a null test (74, 91 and 72 dB). New modules
  Op, Rumble, Comp3, Limit; Perc's Law and Steps, Body's Steps, Noise's stream B. The Filter now reads its Cutoff input at the block's
  first sample (docs/MODULAR.md, "SynthLab's synths as patches").

## 2026-11-14: widgets for a mouse and a keyboard, a desktop tool window

- **`ui/widgets.h`** (new): the drawing kit's controls for a screen you point at. It is immediate mode: knob (drag, wheel, keys,
  double click for the default, an optional ring for a macro's range), button, tab, stepper, slider; the keyboard focus moves
  with Tab / Shift+Tab; drag and drop with a payload. Portable C, drawn on the colour canvas: the desktop fills its input,
  and a touch screen could too. [docs/DRAWING_KIT.md](docs/DRAWING_KIT.md), section 14.
- **`boards/desktop/desk_window.h`** (new, desktop only): a window of any size for a desktop tool. It shows an RGB565 frame at the
  largest whole zoom that fits the monitor (it can be resized) and reports the mouse and the keys (keys by their place:
  AZERTY's A is `q`).
- **`ui/canvas.h`**: `CANVAS_MAX_W / CANVAS_MAX_H` can be raised with `-D` for a large desktop frame (the boards keep 160 x 160).
- The first program that uses them: [SynthLab Studio](../apps/studio/README.md) (`apps/studio`).
- Later the same day: the window's frame follows the window (resized, or full screen with F11 / Alt+Enter) with no border:
  `desk_window_open(title, min_w, min_h, max_w, max_h)`, `desk_window_frame`, `desk_window_present(pixels, stride)`.
- The Ritual Machine's modules in the catalog: `modular/engine_adapter.h` hosts the engine's own modules (34 entries, "RM" + their
  name), so a patch can use them as they sound in the Ritual Machine and export them one to one (docs/MODULAR.md).
- Fixed: `wg_line` with an end above or left of the canvas drew long strokes (u8g2's coordinates are unsigned: a negative one
  wrapped far away); lines are clipped to the canvas first.
- Every app's desktop build now compiles the two new files (`Get-UiSources`, `Get-DesktopBoardSources`); `widgets.c` is also in
  the firmware builds (`+<framework/ui/>`): nothing is linked unless an app calls it.

## 2026-10-28: the repo can be moved

- **For developers:** the desktop build and the three test scripts hand the compilers paths relative to the app's folder,
  never absolute ones. The dependency files and the link line hold no folder name, so the repo can be moved or copied without
  stale objects, and the link line is about 11 000 characters instead of 28 000 (Windows' limit is 32 767). An object whose
  dependency file names a file that no longer exists is rebuilt (after a move: once, everything). The toolchain paths
  (`C:\msys64`, `C:\.platformio`) are still fixed.

## 2026-10-13: the guides moved to `docs/guides/`

The folder `human_docs/` is now `docs/guides/`, and its content follows the split into a library and its apps.

| Guide | What it is |
| --- | --- |
| `docs/guides/DRAWING_KIT.md` | New. Putting something on the screen from any app, with the library's `ui/gui.h` and `ui/popup.h` |
| `docs/guides/RITUAL_MACHINE_UI.md` | Replaces `UI_GUIDE.md`. How the Ritual Machine's screens are built: every menu tab, the Pads section, the browser |
| `docs/guides/SERIAL_COMMANDS.md` | Moved and brought up to date: working links, the `mi` command, how to make a measuring build |
| `docs/guides/README.md` | The list of guides |

- `human_docs/ui_positioning_map.html` is gone. The weak point it described (the joystick's navigation and the layout are
  not tied together) is item 2 of "What is still open" in `docs/guides/RITUAL_MACHINE_UI.md`.
- A link or a note that says `human_docs/...` or `UI_GUIDE.md` is stale: the files in this repo were updated.

## 2026-10-13: the repo is a library and its apps

Commits `ffaa378` to `0ab1696` ("app separation", phase 1 to step 2c).

Until now this repo was one program, the Ritual Machine. It is now a library, `framework/`, and the apps built on it,
`apps/`. The Ritual Machine is the first app. A new synth starts from a template with one command, runs on the desktop
and on the first prototype from the same source, and copies nothing from the library.

### Start your own synth

```powershell
.\tools\new_project.ps1 my_synth       # makes apps/my_synth from the template
.\build.ps1 -App my_synth              # its desktop program
.\run.ps1 -App my_synth                # two windows: the screen, and the board's front panel
C:\.platformio\penv\Scripts\pio.exe run -d apps/my_synth -t upload     # firmware for the first prototype
```

The template is a four-voice synth (saw oscillator, low-pass filter, one envelope) with a screen and the board's keys.
What you edit:

| File | What it holds |
| --- | --- |
| `src/synth.cpp` | Your sound: which engine modules, how they are cabled, the values a control can move |
| `src/app.cpp` | What each control does and what the screen shows |
| `src/main_sim.cpp`, `src/main_esp32.cpp` | The two entry points: memory for the engine and the main loop |
| `build.ps1`, `platformio.ini` | The desktop build and the firmware build |

`apps/my_synth/README.md` says where to change things: another sound, more voices, a value on a control, another
board.

### What the library gives an app

| Part | Include as | What you get |
| --- | --- | --- |
| The DSP engine | `engine/...` | The modular graph: oscillators, filters, envelopes, effects, samplers. It includes nothing from an app |
| The board interface | `hal/...` | Display, controls, key LEDs, small files on the card, battery, large memory, audio output |
| The drawing kit | `ui/gui.h`, `ui/popup.h` | Layout rectangles, text, fields, sprites and popups on a u8g2 display |
| The first prototype | `boards/hwv1/` | Its drivers behind the board interface |
| The desktop | `boards/desktop/` | The same interface on a PC: SDL windows, keyboard, mouse, audio, the card as a folder |

Three things work differently from a classic "one firmware" layout:

- **Audio is a callback.** The library owns the output; your app owns its engine and hands over one function,
  `audio_out_start(synth_render, sample_rate)`. The board calls it for every buffer.
- **Each board lists its own controls.** `input_controls()` returns a table: for each control its name, its kind (key,
  button, encoder, pot without end stops, knob, joystick axis), its place in the key matrix, its place on the panel,
  and whether it has an LED. An event says "control number N was pressed, turned or moved". An app that reads only
  the kind and the place, as the template does, runs on any board with no change.
- **An app that wants named controls keeps its own list and a map per board.** The Ritual Machine does this: its
  roles (Enc A, column knob 1, key row.column ...) are in `core/controls.h`, and one small file per board says which
  board control plays which role (`core/boards/map_hwv1.h`, `map_panel.h`). Swapping two pots is one row of the map.

### Try an app as either board on the desktop

The simulator's panel window is now drawn from a board's control table, so the desktop program can be built as any
board the library knows:

```powershell
.\build.ps1                  # the panel: the future prototype (4 key columns, 2 encoders, 8 knobs, joystick)
.\run.ps1
.\build.ps1 -Board hwv1      # the first prototype (4 function keys, 4 x 8 keys, 7 pots without end stops, joystick)
.\run.ps1 -Board hwv1
```

- Each board is its own program (`oled_sim.exe`, `oled_sim_hwv1.exe`) with its own objects. After a change, build the
  board you run; `run.ps1` prints a note when the program it starts is the older of the two.
- `-App` and `-Board` combine: `.\build.ps1 -App my_synth -Board hwv1`.
- The app sees the simulated board exactly as it sees the real one: the same table, the same board name.
- Every part works with the mouse (click, wheel, drag; right click on the joystick is its push). Each part shows the PC
  keys that work it. Keys are given by a part's kind and place: matrix keys take the block `F1`.. / `1`.. / `Q`.. /
  `A`.. / `Z`.., what turns takes a pair each starting with `[ ]` and `; '`, the joystick takes the arrows.

### Add a board

1. A folder in `framework/boards/` with the board interface behind it, its control table, and its name
   (`input_board_name()`).
2. In the app's `platformio.ini`, the folder in `build_src_filter`.
3. To draw it on the desktop: a branch in `framework/boards/desktop/sim_board.h` and an entry in `Get-SimBoard`
   (`framework/tools/sim_build.ps1`). The panel window needs nothing else: it draws each line of the table at its place.
4. For an app with its own roles: a map file for the board (the Ritual Machine: `core/boards/map_<board>.h` and a line
   in `core/controls.c`). Without a map, the board's matrix keys still play.

### What changed for existing work

- **Paths.** The Ritual Machine's `src/`, `tests/`, `tools/`, `assets/`, `sdcard/`, `samples_src/` and `platformio.ini`
  are now in `apps/ritual_machine/`. There is no `platformio.ini` at the repo root: build the firmware with
  `C:\.platformio\penv\Scripts\pio.exe run -d apps/ritual_machine`. In VS Code, open `oled_sim.code-workspace` so the
  PlatformIO extension finds each app.
- **Commands.** `.\build.ps1`, `.\run.ps1` and `.\test.ps1` stay at the root and default to the Ritual Machine.
  `.\test.ps1` runs the library's tests, then the app's engine and UI tests.
- **The board interface.** `hal_input.h` has no shared control list any more: events and LEDs carry the board's own
  control ids. `hal_audio.h` is gone from the library: the output is `hal_audio_out.h`, and the Ritual Machine's engine
  calls are its own `core/audio.h`.
- **The card.** Each app declares its own folders; the library creates what is declared and knows no layout.
- **The simulator's panel.** It has 4 key columns, like the board it draws. The PC keys `F5`-`F8`, `5`-`8`, `T`-`I`,
  `G`-`K` and `B`-`,` do nothing there any more: use `-Board hwv1` for 8 columns. The octave is Shift + joystick
  up / down. The joystick's push is a right click on the stick, or Right Ctrl.
- **Saved settings are untouched.** The Ritual Machine's roles kept their values, so `ui.cfg`, `keys.cfg`, bindings,
  key layouts and presets read as before.

### Limits today

- The panel places of the first prototype's pots and joystick are estimated, not measured. The drawing with
  `-Board hwv1` shows the right parts, not yet their exact positions (`framework/boards/hwv1/hwv1_controls.c`).
- Still the Ritual Machine's, not the library's: its declarative screens, bindings, key layouts and layers, and its
  sample library. Another app that wants samples writes its own "find the file, hand it to the sampler".
- Apps do not share a sample folder on the card. Two firmwares used with one card can write the same file names.
- The simulated pots without end stops report clean steps or positions; the real board's noise thresholds are not
  simulated.

More: `DEVELOPING.md` (how to work in the code), `apps/template/README.md` (the starter app), `docs/guides/` (the drawing
kit, the Ritual Machine's screens, the serial commands), `ENGINE_DESIGN.md` ADR-043 (the decisions behind the split).
