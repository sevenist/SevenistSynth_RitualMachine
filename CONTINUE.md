# Continue development: handoff notes (the framework and the repo)

Each part of the repo keeps its own notes: this file holds **the library's** (the engine, the boards, the HAL, the drawing kit),
the repo's, **the user's working style and the environment's traps**; each app has its own `CONTINUE.md`:
[the Ritual Machine](apps/ritual_machine/CONTINUE.md), [TechnoGen](apps/technogen/CONTINUE.md), [SynthLab](apps/synthlab/CONTINUE.md).

Read [DEVELOPING.md](DEVELOPING.md) first (the repo and where each part's documents are), then [framework/README.md](framework/README.md),
[framework/docs/BOARDS.md](framework/docs/BOARDS.md) (**"ESP32 firmware and performance work"**) and
[framework/docs/DESIGN.md](framework/docs/DESIGN.md) for the engine's decisions, measurements and limits (**ADR-035 = what was learned on
the real chip**), and the app you work on. These notes only hold what those do not: state, the latest measurements and what to do
next, the user's working style, known debt and traps.
For any CPU / memory optimization work on the board, use the project skill `.claude/skills/esp32-optimize/SKILL.md` (the loop that worked: measure with
`apps/ritual_machine/tools/board/serial_test.py`, locate, change, host-test, the user flashes, re-measure).

## 2026-11-25: HWV2 white screen and no sound after a start from the power switch (board session; the user flashed from VS Code)

Symptom (second board): switched on (battery or cable), white screen and no sound; a reset from the serial port, fine. The firmware ran in that
state (`ping`, uptime, battery 7.7 V); the card reader's slot is empty, no strapping pin is wired. Two separate faults, found with the new
dev command `diag` (HWV2; also `codec start`, `lcd init`, `lcd reset`: apps/ritual_machine/docs/SERIAL_COMMANDS.md):

- **No sound: fixed** (user: "codec started"). `codec_es8388_start` looked at SDA once, found it low (2.8 s into the start) and gave up for good;
  the input task polls the key scanner on that bus from the other core. Now a line counts as held only when low at every look for 20 ms, and the
  register sequence is tried 5 times, 100 ms apart. Set up at the first try on the next cold starts.
- **White screen: worked around.** The panel's setup at the power-on goes out with no SPI error and is ignored; the same sequence (without
  SWRESET) sent ~0.2 s after the loading screen's end takes, one sent just before that end did not (probe: setups at 7.3 / 10.2 / 17.2 s, the
  first took). So the boot animation's end now sends it again, 300 ms after `loading_over()` (`display_esp32.cpp`, `kSetupAgainMs`;
  `display_panel_setup_again`, a no-op on HWV1). User: "screen white until ui appears" = the UI comes up by itself, the boot animation stays white
  on a cold start. **Cause not known.** The panel's RESX is tied to its supply (JP1, MuxVCC = the module's 3.3 V, ~100 uF on it), CS to ground: no
  reset pulse at power-on. What the loading screen's end switches on: the key LEDs, the codec's unmute (the speaker stays off: `DEV_SPEAKER_DEFAULT=0`).
  Guess: the panel's power-on reset does not happen on the slow rail, and something at that moment (the LEDs' current?) resets it. Next test, if
  wanted: the key LEDs kept dark at the start, does the late setup still take; the real fix is the reset line planned for rev B (REV-B-NOTES.md).
- Committed 2026-11-29 with the user's own changes (`HWV1_DEBUG_INPUT` in `[env:hwv2]`, `input_esp32.cpp`). Still in as tests:
  `kStartDelayMs` = 100 and `kLedPulse` (off) in `boards/hwv2/display_panel.cpp`.

## 2026-11-19: Hadamard, an 8-line FDN reverb (ADR-051), host only

- `engine/modules/fx_hadamard.cpp` (type 81) and its tests `framework/tests/test_hadamard.cpp`; the Ritual Machine's HD module (its
  CONTINUE.md has the todo: measure on the board, the user's ears). Not built by PlatformIO, not flashed.
- Learned from the S3's instructions (xtensa g++ 14.2 -O2): GCC never writes `clamps` and puts no loop with inline asm in a zero-overhead
  `LOOP`, so an inline CLAMPS costs more than `sat16`'s MAX + MIN; a multiply by 16384 is not folded into `trunc.s`'s scale (keep the
  numbers in the storage's units instead); `int32_t` is `long` there (`std::max(int32_t, int)` does not compile).
- `chaos_periodic_at_low_morph_follows_the_pitch_roughly` fails at 32 kHz and 96 kHz in the library's matrix (an oscillator engine's
  test; unrelated to the reverb, seen in this run).
- Also in the RM engine matrix at 96 kHz / 128 only (seen 2026-11-20): `every_mi_model_sounds_and_stays_in_range` (PNoise peaks at
  32767; still open) and `rack_oscillator_engines_play_and_follow_the_keyboard` (engine 17 = id 23 = **Wind**; fixed 2026-11-20).
- Wind, the user's go "make it sample rate independent": the bore's low pass and the DC blocker are now cutoffs in Hz (their 48 kHz
  values converted, bit for bit the same at 48 kHz); 48 and 96 kHz now measure within a few % over a Timbre x Morph grid. The rack test
  measured samples 2000..12000, a different span per rate: now 42..250 ms. Sound note for the user: at the rack's default Timbre (~0.5)
  the reed is just above its threshold and takes about half a second to speak; below Timbre ~0.35 it stays silent.

## 2026-11-19: the module campaign (QEMU first, the board now and then; ADR-050 step 3, the user's choice "a")

The user's direction: most rounds on QEMU (repeatable instruction counts), the board from time to time; the Studio's float ways into
the board's modules, keeping their features (null / checksum against the q15 originals); every Studio float module measurable on the
board. **Blocked:** the auto-mode classifier refused downloading QEMU and `C:\.platformio\penv\Scripts\pio.exe run` (even with
board-session): the user installs QEMU (tools/module_bench/README.md) and / or adds permission rules. **Nothing of this is built by
PlatformIO, run in QEMU or on the board yet.**
- **tools/module_bench** (new): one firmware (envs `qemu`, `hwv2`) timing every registered engine type alone, the board's and the F
  types, cases def / driven / modramp / modslow, a checksum of the outputs per module (exactness), a 1024-NOP calibration (QEMU's
  counter in instructions); `module_bench.py --qemu | --port COM13 [--only ...] [--save] [--baseline]`. xtensa syntax check only.
- **framework/tests/test_exact.cpp** (new): a module driven alone through its settings and modulations, a checksum pinned per module
  from the committed code before each rewrite. A deliberate break must change it (checked for Env: a first version of the test
  missed the sustain path; now a live sustain edit while held).
- **Exact rewrites (pinned checksums unchanged; all host suites pass):**
  | module | change | static estimate (xtensa objdump) |
  |---|---|---|
  | Filter | section by section over the block, one loop per mode, no glide branch per sample | low pass, 2 sections: ~40 -> 15 instructions a sample a section |
  | Mix4 | an unrolled loop per number of inputs in use (no index table) | 4 inputs: 29 instructions a sample |
  | MasterOut | `CaptureTap::feed` (flash) called only while armed / recording; steady and ramp loops, mono at compile time | |
  | Env | Sustain / Idle with a steady gate: a loop without the gate tests and the stage switch | |
  Code: +2.5 KB SC_HOT (internal RAM): check the Ritual Machine still links.
- **Not done, why:** EQ3 (already float; a 0 dB band could be skipped but its state would be stale when it comes back: a tolerance
  trade for the user; a section-by-section loop saves stalls, which QEMU cannot see: a board round). MiOsc and the Mutable models:
  their cost is code in flash, a board question (IRAM room).
- **Trap: an `asm` statement inside a loop stops GCC from using the zero-overhead LOOP** (doloop refuses it): `sat16` as CLAMPS made
  the 4-input mix a counted branch loop, worse than MIN / MAX. Reverted. Write such loops whole in assembly (as dsp/block.h does).
  GCC 14 does not make CLAMPS from any C form of the clamp.

## 2026-11-19: the volume knob's cost found on HWV2 (board session: built, flashed and measured by Claude; nothing audible changed)

The user's sound at 6 notes (Osc, Env, Vca, VoiceOut x5, Hadamard; hwv2_perf, `perf_view.py --summary 5`): **48 966 cycles a block
still, 68 196 while the volume knob turns** (`volsweep ui`: an event every 20 ms). Split with `volsweep` (serial; the volume put back
at the end):
| on each step | core 0 a step | audio core, cycles a block |
|---|---|---|
| MasterOut's values only (`direct`) | 0.08 ms | +731 |
| the rack's graph built again (`params`) | 1.7 ms | +5 259 |
| a redraw, the sound the same (`draw`) | **25 ms** | **+20 600** |
| a real knob step (`ui`) | 30.8 ms | +19 600 |
- **The cost is the redraw**: 25 ms of core 0 each, and during it the audio core's data stalls go up on every module (Hadamard 4 % ->
  58 % of its cycles, BusIn 3 -> 39 %): the engine's fast heap is in PSRAM on this board (`fast heap 121616 of 1867280`, the one-heap
  fallback of 2026-11-16) and the redraw's PSRAM traffic (the palette canvas, the frame copies of display_esp32.cpp) competes with it.
  Any control that redraws as often does the same; the volume knob redraws at every detent.
- Not the LEDs (`leds off`: no change), not the card (`nosave 1`: no change).
- Done (exact): the volume actions call `audio_set_master` (engine_synth_set_master: MasterOut's values, no graph built).
- Done, the user's choices ("cap the redraw rate", "fast heap in internal RAM"): **a frame at most every 40 ms** (`APP_FRAME_MIN_MS`,
  app.c; the first after a pause at once; UI test `a_fast_knob_turn_draws_at_most_one_frame_every_40_ms`); **kFastMinBytes 64 -> 16 KB**
  and the bulk heap capped as the one heap was (audio_esp32.cpp): on HWV2 the fast heap is 26 612 bytes of internal RAM, the bulk 1.87 MB
  as before. Measured (6 notes): still 48 807, redraw on every step 61 792 (was 69 563), real knob 62 569 (was 68 196). **HWV1 not tried
  with it** (its largest block was 73 KB: a ~57 KB internal fast heap now).
- Found: **after a rebuild the new graph spills**: the old graph holds the internal heap while the new one is built (`fast heap 3696 of
  26592, spilled 54994` after the two builds of the start). **The user's choice: free the old graph first on patch loads only**
  (`audio_build_patch` / `engine_synth_build_patch`: a preset, the card's sound at the start, the serial `patch`; silence while it is
  built); a rack edit keeps playing and keeps its modules' state (tails), its new modules may spill. Test
  `a_new_patch_is_built_in_the_fast_heap_not_behind_the_old_one`. On the board after it: fast heap 13 696 of 26 592 in use; **still
  48 396, redraw every step 54 983, a real knob turn 55 728** (the knob's extra cost +19.6k -> +7.3k); Hadamard's data stalls during a
  turn 56 % -> 34 % (its lines are in PSRAM by design).
- Internal RAM at the audio start on HWV2: 83 160 free, largest block 42 996. Static holders (firmware.elf): `s_synth` 38.9 KB, of which
  the SampleBank 21.5 KB (zone maps, jobs, slots) and the catalog 6.4 KB; `app` 20.3 KB; four one-colour frames of display_esp32 10 KB
  (colour mode); the perf stream's buffers 11.5 KB (hwv2_perf only); IRAM code 142 KB.
- **The redraw, profiled** (`DRAW_MARK` in app.c under DEV_PERF_STREAM, printed by `volsweep`): the synth's page 0 on HWV2, core 0 a
  frame: the page 9.6 ms, the knob legend 2.9 ms, popups ~0, the handover 3.3 ms -> **0.04 ms** after two exact changes:
  display_esp32.cpp's task swaps the pending and work buffers instead of copying them (indexed and RGB565), and the new HAL call
  `display_swap_indexed` (hal_display.h) hands the canvas's buffer over and gives a free one back (the Ritual Machine only:
  `ui_frame_send`, every frame starts with ui_clear; other apps keep display_send_indexed). Audio core at 6 notes after them: still
  49 202, redraw every step 53 558, knob turn 54 654 (the start of the day: 48 966 / 69 563 / 68 196). Looked at by the user on HWV2
  (volume knob fast, menu, map, Pads, browser): "looks right".
- Left: the page's 9.6 ms and the legend's 2.9 ms (core 0, UI speed); the canvas clear and writes in PSRAM (what remains of the
  audio core's +4..5k during redraws).

**Code in flash on the audio path (2026-11-19, found with the perf stream's code stalls, then the ELF):** my Filter rewrite had put its
loops in flash (svf_section_mode not SC_HOT; 29 % code stalls; fixed, 3 570 -> 3 095). An `inline` header function the compiler leaves
out of line gets its one copy in flash: `SC_INLINE` (dsp/config.h, always_inline) for `DelayLine::read_hermite` (once a sample in the
Delay, Chorus, Flanger, TunedComb) and `svf_coef_batch`; `Engine::transport_block` SC_HOT. Exact (QEMU checksums the same; Chorus
-8.5 %, Flanger -6 %, TunedComb -6 % in instructions). On HWV2 a Delay added for the test: 8 551 -> 7 912 cycles, code stalls 11 -> 2.5 %.
Every code byte moved to internal RAM comes out of the fast heap (26 612 -> 24 560 bytes). The profiler's counters cost nothing
measurable (pmu stalls 69 976, off 70 021). Still in flash and audible in some sounds: Sampler::process (10 KB), SpectralFx, Granular,
TunedComb, Phaser, Vocoder, Compressor, Flanger, Shifter, MotionSeq, Tremolo, Convolver, MiOsc, OscEngines::prepare, Engine::apply,
StepSeq::step_due. The Filter still waits 19 % on code (not found yet).

**The profile's "outside" (same day):** the profiling build itself costs ~6 200 cycles a block: the user's sound at 6 notes renders in
502 us / 64 frames in the normal build (hwv2 + `-DHWV1_DEBUG_AUDIO`: ~60 240 cycles a block) against 66 464 in hwv2_perf. Of that,
prof_add from flash and the virtual info() for each module's name were ~2.4k (now SC_HOT, the name from the registry). The steps between
modules are timed now (`(mix)`, `(copy)`, `(to float)` ... lines in the profile). **Mix steps rewritten (exact: the first source starts
the sum, a single one goes straight to the output; test `mix_steps_render_bit_for_bit_the_pinned_one`): 3 600 -> 2 726 cycles a block.**
What is left outside (~8k in a normal build): the sequencers' `advance` (flash, every block, the stopped case a few lines), the bus
clears, the plan walk per voice. Profile-build numbers are ~9 % above the normal build.

**Internal RAM freed for the fast heap (same day):** on a colour-screen board the three one-colour frames of display_esp32.cpp (7.5 KB,
only the boot animation uses them) are in PSRAM; the sample bank's bookkeeping (21.5 KB) and the catalog (6.4 KB) are made in PSRAM at
their first use (engine_synth.cpp `made_outside`; made with the static `s_synth` they landed in internal RAM: the Arduino core adds the
PSRAM to the heap after the static constructors). HWV2, the user's sound: **fast heap 24 560 -> 57 328 bytes, spilled 38 900 -> 0**;
6 notes 65 525 -> 65 069 cycles a block (the spilled data was not on this sound's hot path: the gain is headroom for bigger patches).
PSRAM free after start 73 840 -> 45 764 bytes: watch it. HWV1 (one-colour screen) keeps its static frames; not measured there.

**Osc (same day):** no per-sample pitch, PW or level (a held or slow pitch: the usual case) -> one loop per wave without the wave
switch and the per-sample tests (exact: test `osc_output_is_bit_for_bit_the_pinned_one` 0x120facfd, every wave / quality / way the
pitch, PW and level move). QEMU 1 276 -> 663 instructions a block; HWV2 the user's sound **2 511 -> 1 166 cycles a call** (x 5..6 voices).
Next per voice: VoiceOut 1 501 a call on the board against 513 instructions in the bench (the sound must use in2 / the sends: the bench
drives one bus), Vca 485 x 13, Env 484, NoteIn 286. (The board came back after this flash with another sound: a Delay instead of the
Hadamard, 6 voices; compare per call, not totals.)

**Mono voice buses (same day):** `ProcessCtx::bus_mono` (module.h): a bit per voice bus, set by the engine each block: the right half
of the bus is its left one while every voice added was centred (the Ritual Machine's voices always are). The engine clears only the
left buses, a centred VoiceOut adds to the left one only, a panned one copies left to right first and clears the bit, BusIn and the
no-MasterOut path read left for both. nullptr (tests, benches): both halves written as before. Exact: test
`voice_buses_read_the_same_with_and_without_the_mono_bit` (three voices, every order of centred / panned, the four buses; a removed
copy fails it), the engine renders' checksums unchanged. QEMU (module bench, `-DMB_NO_MONO` for the old path): **VoiceOut 507 -> 382
instructions a bus, BusIn 414 -> 320**. Board: BusIn 434 -> 340 a call; VoiceOut not compared (the sound on the board changed again
after the flash: 4 voices, one bus).

**Crash fixed (same day, the user's log):** core 0 LoadProhibited at address 0 while editing the rack: `ports()` (scr_map.c, the map's
strip) named a modulation cable by its source's first-target parameter (`tgt_param`, an index into another module's parameters); past
the node's own names `rack_param_name` gave NULL and the board's snprintf("%s") read it. Now the cable's own parameter, and
`rack_param_name` / `rack_param_long` return "?" for an index past the type's parameters (a stale one). Test
`the_strip_names_a_cables_own_parameter_and_a_stale_one_never_crashes` (the host's snprintf prints "(null)": the draw alone would not
have crashed there; the "?" checks hold it). Not from the optimizations: UI code of the gui-nodes steps.

**Small per-voice modules (2026-11-20):** `block_fill` (dsp/block.h: two samples a 32-bit store through a may_alias type when the block
is 4-byte aligned and n even, the plan's are; else the plain loop) under `block_clear` (now SC_INLINE: it could have gone out of line,
to flash), NoteIn's three outputs in one paired loop, Env's idle and its sustain once arrived (0 <= sus - y < 256: y cannot move) as
fills, Vca with g_ in a local (a store to `out` could alias it) and level 0 + modulation as mul15(in, m) (sat16(0 + m) is m). Exact:
test `vca_output_is_bit_for_bit_the_pinned_one` 0x094657c1 (pinned from the old loop), every other pin and every module's output in
the QEMU bench. QEMU: NoteIn -29 %, Vca modulated -6.6 %; board per call **Env 483 -> 341, Vca 486 -> 359, NoteIn 286 -> 206**.
The user's sound of the day (4 voices, an LFO on the filter and the saturator): **Filter 11 051 cycles a call** (2 819 in the sound
before: the cutoff moved per sample?) and **MiOsc (Vosim) 6 800 a call with 39 % code stalls (flash)**: the next leads.

**The user's sound, read with the new `patch print` (dev serial):** a Braids Vosim MiOsc aimed at the filter's cutoff (`mod 1 OC ... 2 0`:
its audio modulates the cutoff), an LFO on the oscillator's Mrph with cables into the filter (2.5) and the saturator (2). Audio-rate
cutoff FM: the Filter's exact per-sample coefficients are right, not a bug (a host probe: the LFO alone always glides).
- Filter per-sample path restructured (exact, the Filter pin holds): the block's coefficient sets first (`coefs_per_sample`, one IRAM
  body, no call per sample), then section by section with one loop per mode (`svf_section_arr`). `coefs` was in flash (422 bytes,
  out of line): SC_HOT now. Board 11 051 -> 10 333 a call (code stalls 11 % -> 2 %): the coefficients themselves are the cost
  (~300 cycles a sample). **Left for the user: a quality trade** (coefficients every 2 or 4 samples, interpolated, under fast modulation).
- MiOsc: `MiOsc::process` (now defined outside its class: sc::MiOsc has external linkage, an in-class SC_HOT body is a comdat whose
  literal pool lands after it, "l32r: literal placed after use"), `MacroOscillator::Render` / `RenderDigital`, `DigitalOscillator::Render`,
  `RenderVosim` in IRAM (~1.6 KB). **6 438 -> 4 460 cycles a call, code stalls 36 % -> 7 %**; the user's sound 131 781 -> 123 892 a block.
- Trap met: a 12 KB static buffer (the first `patch print`) took 12 KB of internal RAM, so 16 KB of fast heap with the new IRAM code: now a
  PSRAM buffer while the command runs. Fast heap now 45 040 (53 232 before today's IRAM code), 28.8 KB spilled in this sound.
- Trap met: `app_step` clears `app->dirty` on entry; a test that wants a redraw sets `app->redraw_owed`.

**Cost settings, the user's go (2026-11-20), behind the modules' cog; host suites pass, QEMU measured, not yet built for the board:**
- Filter **FMq** Hi / Mid / Lo (`MP_FL_FMQ` -> engine `FLT_FM_Q`): under audio-rate cutoff FM only, the coefficients every 1 / 2 / 4
  samples, exact there, interpolated between (`coefs_every<STEP>`, noinline: inlined it cost the exact path 1.4 %). QEMU under a 1.5 kHz
  FM: 10 094 / 6 631 / 4 859 a block (-34 / -52 %); exact path and every pin unchanged. The sound: a slow FM unheard (-59 / -46 dB from
  exact), a fast deep one loses its top sidebands and level (test `filter_fm_quality_stays_close_to_exact_and_stable`). The user's ear decides.
- Reverb **Qual** Hi / Lo, **Out** Mono / Stereo (`MP_RV_QUAL`, `MP_RV_OUT` -> `RVB_QUALITY`, `RVB_STEREO`): Lo = the tank at 12 kHz on
  the board (two half-band stages each way, `Down2` / `Up2`; lines sized for 24 kHz, no reallocation), 17 452 -> 9 347 a block (-46 %),
  decay and level kept; Stereo +19 %. A change clears the tank (only on a change: the rack resends every value). Rack default Mono = as
  before on the board (the sim's reverb is now mono too). The Hi path's output is unchanged (QEMU sum) and 3 % cheaper.
- Then (the user's go): the per-sample coefficients **four per divide** (`svf_a1_batch4`, `svf_fm_sets4<N>` out of line, one copy per
  section count, ~3 KB IRAM): QEMU exact 10 094 -> 7 130 (-29 %), Mid 5 676, Lo 4 412. Float rounding only (-118 dB, test
  `filter_four_sets_per_divide_equal_the_single_ones_to_rounding`); the Filter pin re-taken (0x6125d371). The user listens to it next.
- Bench: `--only Filter audiomod fm_q=2` (README). Test margins moved: the patch-load spill test allows the empty graph's few bytes.
- Next: build + flash HWV2 from VS Code (the shell build was refused this session), check the fast heap (new IRAM: the reverb's quarter
  path, the filter's two fills and four set routines), the user tries FMq and Qual by ear on their sound. HWV2's audio parts arrived
  2026-11-20: the board will play too.

## 2026-11-18 (later): the master volume knob costs the audio core more (the user's report); being measured

- The engine's side is not it: a volume step is one queued `set_param` on MasterOut (a one-block ramp, one integer divide a block), and
  it never rebuilds the graph (host test `the_master_volume_never_rebuilds_the_graph_whatever_the_cables`: demo rack, cables, a send
  bus, a loose module). What a step does on core 0: `audio_set_params` builds the whole RackGraph again (6.4 KB in the bulk heap = PSRAM,
  then a 6.4 KB copy, double math in rack_graph.cpp) and the screen is redrawn. Hypothesis: core 0's PSRAM / cache traffic slows core 1
  (the S3's cache is shared by both cores).
- Built for the measurement (host tests pass, xtensa syntax check; **not built by PlatformIO, not flashed**): serial `volsweep
  ui|params|draw|direct` (docs/SERIAL_COMMANDS.md) and `engine_synth_set_master` (MasterOut's values alone; bit-identical render to
  set_params, test `the_master_volume_alone_renders_as_the_full_parameter_push`). Not wired into the app yet: that waits on the numbers.

## 2026-11-18: the live performance view (tools/perf_view), not yet run on the board

The user wants to optimize a great deal and asked for an emulator plus a real performance graph. Decided with the user: **measure on the board,
not in an emulator** (none models the S3's flash cache, PSRAM or FPU stalls, which are most of the cost: code from flash up to 2.5x its cycles);
**a QEMU instruction-count check comes later**, as a check without the board (instructions, not cycles); the viewer is a **local web page**;
**HWV2 first**.
- Firmware: env `hwv2_perf` (`ENGINE_PROFILE` + `ENGINE_PROFILE_PMU` + `DEV_PERF_STREAM`). `apps/ritual_machine/src/platform/esp32/perf_stream_esp32.cpp`
  times every render, takes the engine's profile per render, and sends 20 packets a second (`@PF ` + base64 lines; format in tools/perf_view/README.md).
  The engine reads the core's two performance counters around every module (inline `rer` in `engine.cpp`, `ProfEntry::ev`); serial `perf pmu
  stalls|cache|insn|off` chooses what they count. New bridge call `engine_synth_profile_take` (raw sums).
- Host: `tools/perf_view/perf_view.py` (page on http://localhost:8765, `--demo`, `--summary S --cmd ... --save / --baseline`).
- Verified: the four changed firmware files compile with the xtensa g++ (`-fsyntax-only`, the HWV2 perf defines; no pio run: see the trap); host
  tests pass, default and with `-DENGINE_PROFILE`; the decoder round-trips a packet built in the firmware's byte order; the page ran on demo data
  (headless Edge screenshot, plus its script in Node on live demo events).
- **Not verified: nothing built by PlatformIO, nothing run on the board.** Next: the user flashes `hwv2_perf`; check the packets arrive, that the
  counters give sane numbers (`stalls` < 100 % of a module's cycles; `insn` IPC <= 1), and the cost of the per-module counter reads (compare the
  total with `perf pmu off`). Then the optimization campaign with it, then the QEMU check.
- Uses `board_audio_stalls()` from the uncommitted audio_out_esp32.cpp change of the gui-nodes working tree.

## Session todo (updated 2026-11-10)

**2026-11-15 (branch `synthlab`, commits de94e75 .. da059be): the library's side of SynthLab Studio's cycles wallet and module work.**
The app-side details are in [apps/studio/CONTINUE.md](apps/studio/CONTINUE.md) and [apps/synthlab/CONTINUE.md](apps/synthlab/CONTINUE.md);
the decisions are in DESIGN.md, ADR-049 addenda 6 and 7.
- **Measured on HWV1: code from flash costs up to 2.5 times its own cycles.** The flash's 16 KB cache is shared with the screen's code
  on the other core, so a block starts cold. The fixes:
  - SynthLab's synths' render (`lab.h`), the modular modules (`modules.h`, `mdsp.h`) and a generated synth's render are `SC_HOT`.
  - Code defined in a header can only go to internal RAM with `-mtext-section-literals` (the user chose to add it to SynthLab's
    platformio.ini; without it the link fails with "l32r: literal placed after use").
  - Result: the Kick with one note went from 86 500 to 44 100 cycles a block.
  - Still in flash: the C library (`expf`, `powf`, `tanf`). `decay_coef` now uses `fast_exp2`.
- **Both prototypes run at 44.1 kHz** (one MCU, one budget: 174 149 cycles a 32-frame block). SynthLab and TechnoGen join the Ritual
  Machine there.
- **Engine:**
  - `set_voice_mode(..., max_voices)` caps the poly allocator (a synth's own voice count, no reload).
  - `ProcessCtx::silence` lets a module tell an unplugged input from a silent one.
  - `Registry::kMax` went from 128 to 192.
- **The engine is the one module system (the user's direction).** `framework/modular/engine_modules.h` makes every catalog module an
  engine type "F<name>": one shared host around its float code, its description made at registration, ids 128..191. Each nulls
  against the modular runner between -66 and -99 dB (`framework/tests/test_modular_types.cpp`; the library's test build now compiles
  modular/catalog, patch, engine_modules).
- **The modules' cost table** `framework/modular/module_costs.h` is empty since 2026-11-30 (the old table and SynthLab's bench removed):
  to be measured again and written by `tools/module_bench`.
  `framework/modular/cost.h` adds it up for a patch.
- **Trap found:** an `SC_HOT` function in a class template is instantiated once per template argument, every copy in internal RAM (64
  hosts did not fit). Keep a hot function out of templates, or shared.
- **Trap, the shell:** a heredoc loses one level of backslashes (a `\\n` written in the script reaches the file as a real newline). Write edit scripts with the Write tool, or
  use Edit, for any C string.

**Since (2026-11-09 / 10):** the user committed the HWV2 card reader in the `hwv2` build (`63e034d`), removed `apps/HWV2_scanner` (the
CH32V006's firmware is no longer in this repo; the frame it sends is described in `framework/boards/hwv2/hwv2_layout.h`) and added the
guide `BUILDING.md` (building any app's desktop program) and the project skill `improve-codebase-architecture`. **On 2026-11-10 the
docs were split by part** (the user's choices: each part's documents in its own folder, the ADRs by owner, an update log and a todo
per app): `framework/README.md` and `framework/docs/` (DESIGN.md with the index of every ADR, BOARDS.md, DRAWING_KIT.md),
`framework/CHANGELOG.md`; each app's `README.md`, `CHANGELOG.md`, `CONTINUE.md` and `docs/`; at the root only what the repo shares
(README, DEVELOPING, BUILDING, this file, GLOSSARY, THIRD_PARTY_NOTICES). `ENGINE_DESIGN.md`, `CHANGELOG.md` and `docs/guides/` are gone.

**Where things stand (2026-11-08):** the user brought up the second prototype (GRV-mini, "HWV2") and, at their request, **the firmware was
ported to it in the board layer only** (`framework/boards/esp32` for what the boards share, `framework/boards/hwv2`; outside it: `map_hwv2.h`, a line in
`core/controls.c`, the include paths of the app's ESP32 files, the card reader and serial commands made board-agnostic, the UI tests at 160 px). Flashed and tried by the user, one phase at a time: the screen and LEDs, the controls ("the
firmware works"; both joystick axes inverted since), the power switch and battery ("tested and working"), then the shared soft power and the
LEDs dark at power-off ("tested and working"). The bring-up app `apps/HWV2_tests` was deleted at their word; `apps/HWV2_scanner` (the
CH32V006's firmware) stayed, until the user removed it on 2026-11-10 (back since `ffee823`, 2026-11-23; its `flash.ps1` and the bring-up test `apps/HWV2_selftest` since `8d35822`). Committed on `gui-reorg` (the code, then the docs). **Open:**
- [ ] **The SD card and the card reader on HWV2** (`[env:hwv2_card_reader]`, SDMMC 4-bit): written, not reported on by the user.
- [ ] **The VU meter** (LEDs 5..10, the engine's peak): written as a placeholder, not reported on; tune its levels (`hwv2_layout.h`) once there is sound.
- [x] **The codec** (ES8388): fitted 2026-11-21, its setup written the same day (`boards/hwv2/codec_es8388.cpp`, `board_audio_started`); works on the second board (user, 2026-11-23).
- [ ] **The codec's levels**: the headphones, CN2 and the speaker each checked, no thump at power-up; `HWV2_OUT1_DB` / `HWV2_OUT2_DB`, the VU meter's thresholds; the CPU numbers with the codec running.
- [ ] **The joystick push also acts as Shift** on the user's board: a fault between U2's pins 4 and 5 (B3 / JOYS). They repair the board or wait for rev B.
- [ ] **HWV1 not tried since its input and power code moved to the shared files** (the user: "untested on hwv1"). Flash the default environment and try the keys, pots, switch-off.
- [ ] **Once a battery stays in HWV2:** the card reader is on in the `hwv2` build since `63e034d` (`HWV2_USB_STORAGE=1`); check `HW_BATT_FULL_SCALE_MV` (computed, 11065) with `power` against a meter.

**Where things stood before it (2026-10-13): the repo is a library and its apps** (framework/docs/DESIGN.md ADR-043; the layout and the commands:
the top of DEVELOPING.md). The user asked that developers can start a new project easily. **Step 1** (the engine as the library,
the Ritual Machine and a starter template as apps) is committed by the user on `main` (`ffaa378` the renames, `a07f37e` the
contents; the first commit alone does not build: `git commit` without `git add`). **Step 2a** (the HAL, the two boards and the
drawing kit into `framework/`) was built the same day and **committed by the user (`d6f929a`)**. **Step 2b** (a control table
per board, the Ritual Machine's roles with a map per board) was built right after and **committed by the user (`4234482`,
working tree clean)**; their words at the next session start: "committed and builds fine on prototype board, app tested
too" (no fault reported; which points of the two try lists they went through was not said; nothing was flashed by me).
The commit also holds the two things that were not Claude's: `apps/ritual_machine/.gitignore` (PlatformIO's) and the line
gone from `apps/template/src/main_esp32.cpp` (the `board_card_reader()` call at start). **Step 2c** (the simulator's panel
drawn from a board's table) was built on 2026-10-13 at the user's "go for step 2c" and **committed by the user (`0ab1696`,
the two new files included)**; they did not say whether they tried it. With it step 2 of the split is complete. At their
request an update log for developers was written after the commit: `framework/CHANGELOG.md` at the repo root (committed since: `85f3ae4`). A bare `samples_src/`, `sdcard/`,
`tools/` or `platformio.ini` in older notes is inside `apps/ritual_machine/`. Two glossaries were made that day as documents for
the user (features and GUI; framework): ask for their links, they are not in the repo.

## ADR-050 step 1 on the board (2026-11-15; board session: built, flashed and measured by Claude; listened to by the user: "same as before")

Per-block modulation, the source decides (framework/docs/DESIGN.md ADR-050), plus two engine fixes found while measuring it on HWV1
with the user's current Ritual Machine sound (MiOsc, Filter, Shaper, envelopes, Delay, Reverb), profiling build, 6 notes held:

| | committed engine | ADR-050 step 1 + Engine::run / render in IRAM |
|---|---|---|
| cycles a block (module sum) | 100 537 | 97 576 |
| render avg / worst (us of 1333) | 1035 / 1510 | 961 / 1272 |
| blocks over budget (of 4140) | 9 | 0 |

- **`Engine::run` and `Engine::render` were in flash** (`SC_HOT` now): they run every block, `run` once per voice, and through the
  cache the PSRAM data shares they moved the Reverb / Delay by a few % at any change of their code.
- **The profiler timed `info()`**: `prof_add(m->info().name, prof_now() - t0)` may call `info()` (virtual, in flash) first; the
  time is now taken before it. Older `[PROF]` numbers carry 100..300 cycles a module of that.
- Still in flash and called every block: `MiOsc::process` and the Mutable models' renders, the Fx2 effects (Compressor, Phaser,
  Flanger, Shifter, Tremolo), TunedComb, Granular, Sampler, SpectralFx, the RM's `engine_synth_render_*`. Candidates for IRAM
  (internal RAM is the limit: `.iram0.text` 133 KB).
- Reverb stays ~1000 cycles above the committed build (0.6 % of the budget): not found (its PSRAM placement, probably).
- On the board now: the Ritual Machine, normal build (no extra flags), with the new engine. Committed (8f5893b).

## The section switch fixed on the board, step 2 measured (2026-11-16, board session: built, flashed and measured by Claude; NOT listened to)

- **Cause found** (`apps/ritual_machine/tools/board/switch_test.py`: `pad off` / note / `dump`, `pad on` / pad push / `dump`, rounds): the
  Pads section's graph did not load after a switch, out of memory (9 failures in 12 rounds). **The fast heap had fallen into PSRAM
  again**: at the audio start the largest internal block is 73 716 bytes (86 004 after the display, then `leds_init` takes 8 KB and
  `input_init` 4 KB of it), minus the 16 KB margin under the 64 KB minimum; on 2026-10-28 it was 94 KB (fast heap 73.7 KB internal).
  With 2 MB of PSRAM the engine then had two PSRAM heaps: a 400 KB fast one nearly empty (57 KB) and a 1.54 MB bulk one where the
  pads' kept samples (~930 KB) plus the pads graph (its sampler rings, Reverb, Delay) left ~20 KB, or did not fit.
- **Fix** (audio_esp32.cpp): when the fast heap cannot be internal, ONE PSRAM heap for both (1 958 964 bytes; same total, same
  speed). After it: 15 of 15 rounds both sections sound, no failed load; the Pads section uses 1.61 MB of 1.96 (346 KB left).
- Every failed graph load is printed on the console now (`[AUDIO] a graph did not load ...`, with each heap's largest free block).
- **The fast heap in internal RAM again would be faster** (module state out of PSRAM) but with a 57 KB internal heap the engine has
  less memory in all (1.6 MB bulk cap): to decide with the user. Leads: reserve the fast heap before `leds_init` / `input_init`, or
  find what took the ~20 KB of internal RAM since 2026-10-28.
- The Ritual Machine at 6 notes on the user's sound (profiling build): **97 628 cycles a block** (2026-11-15: 97 576), render
  959 / 1301 us, 0 over budget, 0 underruns: step 2 and the one heap cost nothing.
- **Step 2 on the board** (SynthLab `hwv1_bench`, logs apps/synthlab/build/bench_step2*.txt): the catalog's F types, float
  modules now, 118 495 -> 88 744 cycles summed over the 28 (-25 %; 660 .. 2 025 a module); what is left of each one's host: 450 ..
  980 cycles (the note, the values, the defaults: the next lead). The engine's conversion steps: q15 -> float 335 cycles a block,
  float -> q15 717 (1152 with branches, rewritten branch-free; exact round trip kept, tests/test_signals.cpp).
- **The conversions in assembly** (the user: "check the instructions used, avoid double precision, optimized assembly"): the compiled C
  was single precision already but took FLOAT.S + MUL.S one way and a branch the other. Now `dsp/block.h` uses the FPU's scaled
  instructions on the S3 (FLOAT.S x, 15; ROUND.S x, 15 + CLAMPS, NaN -> 0 by OEQ.S / MOVF), the block loops whole in assembly with
  LOOP: **q15 -> float 335 -> 202 cycles a block, float -> q15 717 -> 300** (1152 at first). Rounding is to the nearest, ties to
  even, the portable version the same; the bench checks them against each other on the board (every q15 value, a sweep with ties,
  the infinities, NaN: 0 differences). The S3's SIMD (PIE) has no float lanes: nothing to gain there.
- **Double precision in the firmware, audited** (the object files' references to `__muldf3` & co and to libm's double functions): no
  `process()` uses any. On the audio thread it remains in `set_param` (Env / Eg: `exp`; Compressor: `exp`, `pow`; Delay, Reverb,
  SpectralFx: `exp2`; Chorus, Ensemble, Granular; `Eq3::update`: `pow`, `tan`, `sqrt`), run when a value changes, and in
  `Engine::set_voice_mode`. `Engine::transport_block` computed the click's increment in double at each click: constants now.
  **Then converted, at the user's request ("convert all to single precision if no functionality is lost"):** the engine library has no
  run-time double arithmetic left (the object files audited again). `1 - exp(-x)` is `-expm1f(-x)` and a coefficient near 1 is kept as
  its distance from 1 (`q31_from_f`, dsp/q.h), so long time constants keep their digits; the EQ's high shelf is designed in float
  (`BiquadF::high_shelf`), its int64 design only under ENGINE_EQ_EXACT; constants are the compiler's (the Shifter's all-pass
  coefficients, the Chorus depths, the click). **No test had to be renewed**: every host run passes as it was (the EQ against its
  double reference included). On the board the envelope curve table is the same point for point (bench "curve" lines: worst
  difference 0). Flash 10 KB smaller. Still double, off the audio thread: the UI and graph building (`rack_graph.cpp`, `pad_blob`,
  the screens), the offline sample jobs (`engine/offline`).
  A trap met while checking: the synth note in `switch_test.py` read 3 450 before the conversion and 6 900 after. Not the sound:
  the double curve tables made the synth's rebuild so slow that the note started late and the capture caught its attack earlier
  (levels by `--hold`: 0.02 s 1 850, 0.4 s 7 000, 1.5 s 8 850). The rebuild at a section switch is faster now.
- **The first visit to the Pads section after a start is silent for 8 .. 15 s** on the user's card (about 1.4 MB of pad samples read
  at ~230 KB/s; a pad pushed meanwhile starts but plays nothing): not a failed switch, the samples' loading. Older than this work.
  Ideas: load the pads' samples at start, or show that they load.
- On the board: the Ritual Machine, normal build. The test used `nosave 1` and the flash restarted the board: the card's pads and
  sounds are the user's. Pads A1 / A2 (0, 1) did not play when pushed in the test (empty, or a mode the push does not start); A3 did.

## ADR-050 step 2 and the section switch (2026-11-16; host only: the board's battery was flat)

- **Step 2, typed signals** (ADR-050): a module is `Sig::Q15` or `Sig::F32`, a buffer has its writer's type, the plan converts a
  cable only where the types meet. The catalog's F types are float modules now (no conversion inside); a one-type graph (the Ritual
  Machine) has no conversion. tests/test_signals.cpp; the library passes in the six rate / block configurations (the first time since
  the F types). **Not measured on the board yet**: the F types' saving, the conversions' cost.
- **An older plan bug fixed**: a global block read by the voices could be overwritten after its last reader in the voice section, so
  the second voice on read another block (any global module feeding the voices, two notes or more).
- **The user's report: after a synth <-> pads switch, the new section is silent** (sometimes; "not totally sure it wasn't an issue
  before"). Not reproduced on the host: apps/ritual_machine/tests/engine/test_pads.cpp `pads_and_synth_both_sound_after_many_section_switches`
  (25 switches each way, an audio and a loader thread, the board's heaps 82 752 / 1 600 KB, the pads' resident samples full: bulk
  1.29 MB used). My hypothesis: the new graph fails to load (out of memory) and the empty one of the switch stays. Changes:
  - every graph load that fails is recorded (`engine_synth_load_error`) and **printed on the board's console**: `[AUDIO] a graph did
    not load (N so far): synth: out of memory (fast .../..., bulk ...)`;
  - the switch waits up to 200 ms (was 20) for the audio task to drop the old graph before building the new one (with 20, a late
    audio task left both graphs in memory), and retries `gc()` when it ran into a plan swap (`Engine::gc` returns false then);
  - the plan compiler's working tables fall back to the fast heap when the bulk one has no room.
  **To do on the board:** reproduce with the console open; the line says whether it is memory and which section.

## Convolver on the board (2026-10-09; flashed and measured by Claude, NOT listened to)

Cycles per 32-frame engine block (budget 174k at 44.1 kHz), the Convolver alone, startup patch with only a Cab in row M:

| Len | before | after (PIE + aligned taps + advancing history) |
|---|---|---|
| 64 | 52.1k | 7.9k |
| 128 | 99.7k (57 %) | 10.0k |
| 256 | ~195k (112 %, 400-570 DMA underruns / s) | 14.2k |
| 512 | (not run) | 22.3k |

- What it was: 25 cycles per tap per frame (wrap mask + 64-bit sums); the IR regenerated in double on the audio thread at every IR / Length step.
- What changed (exact, details ADR-034 addendum): `pie_conv2_s16` (fft_s3.S), 8 shifted reversed tap copies (aligned loads), history written at an
  advancing position (a move per block cost ~30k cycles: the buffers are in PSRAM), IR computed in engine_synth (`conv_builtin_ir`) and sent as
  `ConvBlob` chunks; serial `pieconv` checks PIE against C (0 of 768 sums differ). ~14 KB per instance (was 5 KB).
- Not measured: the switch cost when IR / Length change (~10k cycles once, estimated).
- `[RAM]` lines (main_esp32.cpp, `HWV1_DEBUG_AUDIO`): free internal RAM and its largest block before each init step.

## FFT, STFT and the Spectral FX on the ESP32-S3 (2026-10-07; board session: flashed and measured by Claude; listened to by the user: Thru clean, Pitch / Freeze OK; Gate / Robot / Whisper not reported)

Since ADR-041 (2026-10-09) the FX rack, its tab and `fx_cog` are gone: Spectral is the rack module `MOD_SPECTRAL` ("SP") in row M or a branch.

- The C FFT measured 173-205k cycles per 512 transform on the board: an STFT hop needed more than a core, so SpectralFx / Vocoder could never have run there.
  User choice (asked with options; I recommended ESP-DSP float + a real-FFT trick): **own PIE block-float kernel**. Details and all measured candidates: framework/docs/DESIGN.md ADR-016 addendum.
- PIE kernels in `dsp/fft_s3.S` (S3 only, `SC_FFT_PIE`; every other target keeps the C code, which the host tests run): FFT stages + pack + min / max, the STFT window
  (`pie_vmul_s16`), the overlap-add (`pie_ola_shl / _shr`, bit-identical to C, checked by the boot bench), the CORDIC of the phase vocoder (`pie_cordic`, bit-identical).
  `ee.vmul.s16` truncates and wraps (measured). Exact C speed-ups too: FFT scan folded (test `fft_is_bit_identical_to_the_reference`), Stft overlap-add in 32 bits.
  A fully unrolled scalar CORDIC measured SLOWER (19.6k -> 26k per block: code from flash); reverted.
- Board: FFT 16.0k cycles (was 173k), SNR 63 / 64 / 63 dB loud / quiet / very quiet (C: 67 / 60 / 37); Stft frame 63.6k -> 40.4k; Stft mono 333 cycles per sample.
- **FX rack type Spectral** (`FX_SPECTRAL`, "SP", appended): rows Mode / Shft / Amt / Mix, behind a **cog** (new on the FX RACK tab, `ui->fx_cog`): Hold / Lo / Hi
  (user: all 7 parameters, the rest behind the cog; `FXR_PARAMS` 4 -> 8, `FXR_ROWS` 4; the rack is not saved, no file format changed). Engine: SpectralFx `stereo` = 1:
  STFT on (L + R) / 2, each channel keeps its own delayed dry (user choice "mono sum, dry stereo"); test `spectral_stereo_keeps_each_dry_channel_and_shares_the_wet`.
  Serial: `fx K T [values]` (apps/ritual_machine/docs/SERIAL_COMMANDS.md).
- Board, startup patch + Spectral in slot 4, 3 notes (budget 174k per 64 frames): empty 65k; Thru 88k; Freeze (Hold) 104k; **Pitch +7 114k (66 %), 0 DMA underruns**
  (SpectralFx 43k per block: STFT ~18k, analysis 8.5k (CORDIC was 19.6k), resynthesis 10.9k). Pitch shows ~190 renders over budget but no real dropout: the frame
  lands on every other 64-frame write and the 6 x 64 DMA ring absorbs it. New `[AUDIO] DMA underruns` (HWV1_DEBUG_AUDIO) + column in `serial_test.py`: validated
  (0 with one shifter, 260-340 per second with four, ~10 per graph rebuild). User had also chosen fewer CORDIC iterations, block 128 and a frame split: not done,
  no longer needed (the CORDIC is 8.5k now; block 128 / split only add latency). Say so if they still want them.
- Next: Gate / Robot / Whisper not reported by the user yet; then maybe the Vocoder (needs a modulator source) and more spectral effects.
  Remaining STFT cost: the FFT itself (2 x 16k per frame), resynthesis 21k per frame (sine lookups), bit-reversal unpack 4.7k per transform.
- Traps: a flag passed by `PLATFORMIO_BUILD_FLAGS` is lost when the user uploads (put it in `platformio.ini` for that flash); the boot bench must time the fastest
  run (preemption outliers of 1M cycles); scripted edits lose one backslash level (`\n` in printf, again twice).

## Filters, UI latency, voice bus (2026-10-06; flashed and measured, NOT listened to; decisions in framework/docs/DESIGN.md ADR-038)

- UI: `display_send()` replaces `u8g2_SendBuffer` (HAL); on the board a `display` task (core 0, prio 1) sends only changed tiles; `app_step` puts the redraw off while input is
  queued. Measured with `HWV1_DEBUG_UI` while playing: slowest UI step ~120 ms -> 4-16 ms, up to 92 events and 69 synth updates per second (was ~8). Screen checked by the user
  after the column-wrap fix (the panel's column offset 96 must wrap: a run at tile x is sent with the offset moved).
- Note-on overruns: `OscEngines::reset()` cleared the 4 KB Karplus buffer in PSRAM for every oscillator; rapid notes now 0 over budget (startup worst 2.3 -> 0.92 ms).
- Cutoff: ~20 ms glide at any block size, coefficients interpolated across the block. New FL types LP6 / Ladr / ChLP (`algo` of the Filter module, live switch), measured
  per 4 voices: LP 18.0k, LP24 24.7k, LP6 7.8k, ChLP 6.4k, Ladr 15.9k. Serial `flt T`. Host test `light_filters_lp6_ladder_and_chamberlin`.
- Not done: listening (all of it); the Ladr tuning at high cutoffs is approximate (not zero-delay); the light types have no exact per-sample path for audio-rate cutoff FM.

## Mixer polish (2026-10-06; host-tested in the 6 configurations, flashed and measured, NOT listened to)

- Mapper (`rack_graph.cpp`): the running signal is a list of sources (`RunSrc`); the next module gets one cable per source and the plan's MIX step sums them
  (32-bit, one saturation). A modulating oscillator joins through a cable whose depth is `Lvl` x 1/sqrt n (`qd()`, never unity: live `SetDepth`), Mute = depth 0
  (skipped by the MIX step). More than 8 sources: the first eight fold into one pass-through Mix4. `Engine::set_edge_depth` now checks the pending plan first
  (a depth edit right after a load no longer forces a rebuild). VoiceOut: one product for both buses when centred (exact; saved only ~75 cycles per voice).
- Tests `test_rack_mix.cpp`: no Mix4 nodes for 8 sources, the fold at 9, the mix equals the sum of the sources alone (<= 8 LSB), level / mute edits stay live.
  The sound changes only by rounding (the old Mix4 multiplied by 32767/32768 per stage and saturated per stage): no listening round needed unless a mix clipped before.
- Board (44.1 kHz, 64 frames, budget 174149): Para 8 osc x 4 voices, 4 keys 82.6k -> 66.1k cycles (Mix4 was 16.7k); Para 4 osc x 8 voices, 8 keys 100.5k -> 71.5k;
  startup patch (Mono) 1 key 63.5k -> 61.5k. Biggest remaining voice cost: the oscillators (Strng ~1.5k per oscillator per voice), then VoiceOut ~790, NoteIn ~310 per voice.

## Mod Para, the rack oscillator's quality and the Strng engine (2026-10-06; flashed and measured; Mod Para listened to by the user: OK, legato and glide OK)

Since ADR-041 (2026-10-09) the type "Mod Para" is gone: Para is a switch on a rack module, PEnv a row of that module; the engine parts below remain.

Decisions in framework/docs/DESIGN.md (ADR-036 stage 2 "as built", ADR-037 decision 5). The user flashed-and-test permission covers this task (COM8).
- Mod Para: GENERAL Type "Mod Para", Voices 1..8, PEnv Legato / Retrig / Voice. The rack splits at its first filter; `GateIn`, `ParaGate`, `EnvG` (T_ENV_G) are the new engine
  parts, `ProcessCtx` carries the voices and the held-key count. Host tests (`test_para.cpp`): both keys sound, a released key stops while another is held (power 1e15 -> 1e7),
  the last chord rings through the shared release, Retrig raises the level x 2.8 on a new key, Legato x 0.98, Voice releases a key alone.
- Board (`patch para N V`, Strng saw Mip, FX dry): 8 osc x 4 voices: 1 key 28.8k, 2 keys 46.8k, 4 keys 82.7k cycles (47 %); 4 osc x 8 voices: 1 key 20.3k, 4 keys 51.7k, 8 keys 100.5k (58 %);
  0 blocks over budget. One Strng oscillator (a pair) about 1.5-1.9k cycles per block per voice; Mix4 2k per voice at 8 oscillators.
- Rack OSC: Wav "Strng" (engine 8: Timbre = detune up to 50 c, Morph = saw / pulse / tri), Q row on OSC TUNE (Blep / Mip / Naive). Host C7 saw: Blep -28.2, Mip -40.6, Naive -12.5 dB.
- Aliasing check on the board (`dump` + an offline DFT, C5 single note, dry): saw Mip -40.6 / Naive -18.4 dB, pulse -40.2 / -20.1, triangle -39.7 / -39.7 = the host's numbers.
  What the user heard on `chord 16` (8 notes + a chromatic cluster C#5..G#5, 2 detuned saws per voice) is most likely beating of the cluster, not aliasing; to confirm by ear.
- Engine memory: the instance records and plans are sized by the real voice count (no static kMaxVoices tables): firmware RAM 50.7-51 % (was 55.6 % with the first Strings build).

## Strings, the third synth type (ADR-037; 2026-10-06; flashed and measured, NOT listened to by the user)

User decisions in framework/docs/DESIGN.md ADR-037 (do not re-litigate). What exists:
- `engine/modules/strings_modules.*`: `Strings` (voice scope: two detuned oscillators saw / pulse / tri, naive or mipmap, linear ADSR per block, one-pole LP on / off with
  key and envelope tracking, velocity, level; one render loop per wave x osc kind x LP, chosen per block) and `Ensemble` (global: three taps on one 11 ms line, slow + fast LFO at 0 / 120 / 240 degrees).
- `engine/dsp/wavetables.*` (generated, `framework/tools/gen_wavetables.py`): saw and triangle, 10 octave bands, 1024 samples + guard, 41 KB in flash (`ENGINE_WT_RAM=1` for RAM).
- Type `SYNTH_STRINGS` (GENERAL Type "Strings", `str_voices` 1..32 kept apart from the 8 of Modular / FM); pages STRINGS (Wav Osc Det Mix), STR TONE (PW Lvl), VOICE LP (LP Cut Env Key),
  STR FILTER (Typ Cut Res; Off = no node), AMP ENV (A D S R; the curves are ignored), SEQ, SEQ SETUP; menu tabs GENERAL, FX RACK, KEYS (since ADR-041: RACK with row M first). Params in `synth_params_t.str` (P_STR_*).
  FX rack type `FX_ENSEMBLE` ("EN": Rate Dpth Shim Mix) for every synth type (since ADR-041: the rack module `MOD_ENSEMBLE`, "ES"). Serial `patch strings`.
- Engine: `ENGINE_MAX_VOICES` 8 -> 32; the plan's instance table is now sized by the plan's voice count (`Plan::inst(node, voice)`), so plans did not grow (the test graph's module memory went
  16.6 / 8.8 KB -> 13.0 / 4.8 KB for 8 / 1 voices); the instance records still grow ~13 KB static (firmware RAM 51.5 -> 55.6 %).
- Host: 151 tests, all six matrix configurations green. C7 saw inharmonic power: naive -12.5 dB, mipmap -40.6 dB; 32 voices are real (rms 8 notes 4211, 32 notes 7208, 32 notes on 8 voices 3301);
  linear attack / release at half way 0.51 / 0.48. Screens checked with `ui_dump` at 128 x 128.
- Board: see the todo (16 voices 87k with the startup FX). Not done: listening, level balance (Lvl 0.5 x VoiceOut 0.5 per voice: 32 voices may clip, Mix 1.0 default), default pad envelope (AMP ENV is shared with Modular).

## ESP32Synth (removed 2026-10-06)

The ESP32Synth library (github.com/danilogcrf2-oss/ESP32Synth, MIT) was tried as a second engine on the board (`alt on`, a lazy-allocated object rendered by our audio
task) and removed at the user's request once the Strings type existed (git history: commit f714a84 has it). What it taught: thin voices (one oscillator x a linear
per-block envelope) make many voices cheap (506 cycles per voice and 32 frames, saw, measured); its S3 "SIMD" vector types compile to scalar code (0 `ee.*` instructions);
an outside engine needs its own voice allocator, mono -> stereo and its own measurement hooks: `engine_synth.h` is not an engine-neutral backend interface.

## State (end of the ESP32 bring-up and optimization session)

- The application runs on **our own DSP engine** (`framework/engine`, C++17, q15) on **both** the desktop simulator and the **first hardware prototype** ("HWV1": ESP32-S3-Pico, SH1107 128 x 128 OLED, TCA8418
  keyboard, quadrature knobs behind an analog mux, joystick, I2S DAC). 132 engine tests are green in all six rate / block configurations (`-Matrix`, run at the end of this session); the simulator and the firmware build.
- Working on the board (checked by the user): display, keyboard (map found from their key log), the 7 knobs (quadrature decode with hysteresis) and the joystick, power hold, I2S audio (the test tone and the engine),
  serial debugging, the boot-time benchmark, the serial command channel. The default patch is now `rack_init_startup`: **four oscillators on four different engines (Karplus, Modal, Supersaw, Additive) into one filter, delay 1000 ms / 40 %,
  reverb 40 %**. `rack_init` (osc, filter, saturator, LFO) is the older demo rack that the tests build on.
- **Not verified on the board**: the speaker amplifier (SPK_SD is left floating on purpose, the headphones/DAC path is what was heard; `HWV1_SPK_SD_MODE=1` drives it high), audio glitches while the screen draws (mitigated by IRAM code, never checked
  by ear), "the MCU stalls when no serial port is connected" (a fix was applied: non-blocking serial and `delay(1)` in the idle loop; maybe power related), the TF card (none), the new prototype's controls.
- **Not listened to by the user yet** (all of these changed the sound slightly and were only verified by tests): the interpolated filter coefficients, the 5-saw supersaw, modal as phasors, the additive recurrence, the half-rate reverb, mono delay / reverb,
  the vowel / dust filters in float, the dust level compensation.
- The user's earlier plans: save / load of racks and FM patches "after some fixes"; the engine / UI work of the previous sessions (ADR-028..034) was never listened to either (levels untuned; they asked to skip that step).

## Modular engine redesign (ADR-036: Mono / Paraphonic / Poly, capture, cost metadata) - stage 1 done on the host

The sampler is "fine for now" (user); the next topic is the modular engine. Decisions are in framework/docs/DESIGN.md ADR-036 (do not re-litigate): three modes (Mono default, Paraphonic, Poly kept as the legacy mode); "internal resampling" = capture a patch into a sample for the Sampler (not real-time polyphony); paraphonic splits the rack at its first filter with selectable envelope behaviour (first-key / every-key retrigger / per-voice amp env); budget = cost metadata only for now.
- **Stage 1 (done, host-tested, NOT flashed / measured / heard):** `Engine::load(graph, nvoices)` (the `Voices` setting was cosmetic before: the engine always built 8 copies); a node whose voice count changed is created anew and the old instances are freed by `gc()`; `Engine::set_voice_mode(Mono|Poly, legato, glide_ms)` with a last-note-priority key stack (16 keys), legato (pitch changes, envelopes keep running) or retrigger, exponential glide at block rate; `cfg.mode / glide / legato` in the GENERAL tab (default **Mono**; since ADR-041 there is no mode field: Voices 1 = mono, Glide / Legato shown only then); mode / voice-count changes rebuild, glide / legato are live; serial `mode mono|poly [glide] [legato]` (now also `para [env]`).
  Host numbers: 1 voice instead of 8 saves about half the module memory in the small test graph (16.6 KB -> 8.8 KB; real patches with Karplus / delay buffers should save much more: measure `[HEAP]` on the board); glide of 100 ms reaches 63 % in 105 ms.
- **Next on the board (needs a flash):** with the startup patch in Mono, the CPU and `[HEAP] fast heap used` should drop to about a voice's worth; check by ear that Mono feels right (last-note priority, legato on / off, glide) before stage 2.
- **Stage 2 (paraphonic)**, in the order I would build it: `ProcessCtx` gets the voice array; a global `GateIn` module (any-key gate, a per-key trigger, lowest / last / highest pitch, velocity); `Env` as `Env<Scope>` like the other `_G` variants (it already takes its gate from a cable); the mapper builds per-voice modules up to the first filter and global ones from there; the three envelope policies; paraphonic becomes another synth type (`SYNTH_MOD_PARA`, ADR-036 decision 5: the mode is part of the type, there is no Mode row).
- Stage 3 (capture): `Capture` module + a RAM-backed `StorageDevice` behind a mux with the card; saving to the card needs write support in `sd_card_spi.cpp` (CMD24 / CMD25 + FATFS write). Stage 4: per module cost model from `[PROF]`, a test against the host profiler.

## TF card and sampler on the board (measured on the board with the automatic loop of the skill; the loop fix and the sound are NOT yet listened to)

The user reported glitchy sampler playback, loops misplaced / shifted, 2-3 voices, the card read "too much". What the measurements found, in order:
- **Root cause of the glitching: ESP-IDF's sdspi host spent about 40 ms before EVERY SD command on this board** (a plain CMD13 took 40 ms; with a pin trace, CS / MISO stayed quiet for 40.5 ms and the real transfer took 55 us at the end; two different cards (an old 1 GB and a 32 GB), SPI2 and SPI3, 10 and 20 MHz, MISO pull-up: all the same; a bare 10-byte SPI transfer on the same bus was normal).
  A 4 KB read therefore cost 80 ms = 50 KB/s, and one sampler voice needs about 96 KB/s. Fix: an own small SPI-mode driver (`sd_card_spi.cpp`, read only, registered with FATFS): 1 sector 82 ms -> 1.4 ms, 8 sectors 5 ms, a scan of the 5 demo files 6 s each -> 0.36 s. The IDF host stays behind `-DHWV1_SD_IDF` for comparison.
- **Loop points** (ADR-022 addendum): a fixed `block % 8` ring slot made a loop's end and start blocks collide, so every lap dropped out; fixed on the host with a test (it fails without the fix). Not yet heard on the board.
- **Sampler CPU** (measured, 44.1 kHz, `patch sampler 3 2` = pad_c4, forward loop, one filter, no effects): the Sampler cost 15.7k cycles per voice and block (490 per sample). A per-block fast path (steady rate, no wrap, one contiguous run of data; bit-identical output, checksum test `sampler_fast_path_is_identical_to_the_general_loop`) cut it to 5.4k.

| notes held | cycles per block (budget 174149) before -> now | blocks over budget before -> now | sampler underruns before -> now |
|---|---|---|---|
| 1 | 27.6k -> 17.1k | 0 -> 0 | 0 -> 0 |
| 3 | 72k -> 41.5k | 0 -> 0 | 0 -> 0 |
| 4 | 103k -> 54.7k | 143 -> 0 | 0 -> 0 |
| 6 | 147k -> 81k (47 %) | 1119 -> 0 | 20 -> 0 |
| 8 (two octaves) | not measured -> 312k (179 %) | -> 1266 of 2127 | -> 420 |

- **Now the limit is the card at 8 voices**: about 490 KB/s delivered at 7 ms per 4 KB read (0.6 ms per sector: the token poll is one SPI call per byte and every sector is a separate 514-byte transfer plus a copy; the wire time would be 0.2 ms). An underrun sends a voice to the slow general loop (490 cycles per sample), which is why 8 notes also blow the CPU budget.
  Next steps (in order): (1) read a block's token and data in one SPI transfer for every sector after the first of a command (expected 0.6 -> about 0.35 ms per sector, exact); (2) larger / fewer commands (CMD18 for 16 sectors); (3) design choices for the user: voices playing the same sample share the blocks they read, a faster clock (since then `HWV1_SD_FREQ_KHZ` is 40000 in `sd_card_spi.cpp`, used only when the card accepts CMD6 high-speed, else 25 MHz;
  `HWV1_SD_OVERCLOCK=1` forces it), prefetch deeper.
- **Card handling** (new, tested with the old card on the board, and the screen in `ui_dump`): the card is polled once a second (no card-detect pin). A card whose sector read takes more than 15 ms is not used and the app shows "SD CARD TOO SLOW"; removal or a swap resets the catalog (loaded sample slots stay in memory until reboot: known debt) and the app rebuilds the synth (a 170 ms audio stall, once per card event).
  A failing mount attempt must never busy-wait (it starved the idle task before): the own driver returns quickly when no card answers.
- Task priorities are in framework/docs/BOARDS.md ("Tasks and priorities"). `samples_src/` + `build.ps1` (`-Sd E:` copies to the card) is the sample workflow; a name is the file's path below `system/samples`, 47 characters at most (longer: listed, not usable); only `.smp` is read on the board.
- `platformio.ini` (2026-10-07, set by the user): `-DENGINE_SR=44100`, `DEV_OUTPUT_GAIN_PCT=25`, `DEV_BOOT_DELAY_MS=500`, `DEV_SERIAL_CMD` on; **`HWV1_BENCH`, `ENGINE_PROFILE`,
  `HWV1_DEBUG_AUDIO`, `HWV1_DEBUG_UI` are commented out: turn them back on before any measurement (`serial_test.py` needs `ENGINE_PROFILE` + `HWV1_DEBUG_AUDIO`)**.

## Latest measurements (prototype, startup patch, mono FX + half-rate reverb, budget 160000 cycles per 32-frame block)

Measured with `apps/ritual_machine/tools/board/serial_test.py` on the last build that was on the board (engines still with the generic per-sample loop; the loop fast path below was built after it):

| notes held | cycles per block | % of budget | worst render (limit 1333 us) | blocks over budget |
|---|---|---|---|---|
| 0 | 30.1k | 19 % | 323 us | 0 / 3004 |
| 1 | 60.3k | 38 % | 669 us | 0 / 3755 |
| 3 | 119.4k | 75 % | 1186 us | 0 / 3755 |
| 6 | 208.5k | 130 % | 1955 us | all |

Per oscillator and voice (cycles per sample): add 263, modal 229, ssaw 237, vowel 217, dust 141, fm2 134, karp 117, fold 117. Fixed costs: reverb 20.5k, delay 8.4k (mono), chorus 0.4k. Per voice of the 4-engine patch about 24k
(engines 15k, filter 4.4k, Env 2.2k, Lfo / Shaper / Vca / VoiceOut / NoteIn the rest). Fast heap: 83.5 KB of 106 KB used, **0 bytes spilled**.

**Interpretation.** 4 voices of this patch fit with margin (about 130k at 4), 5 do not, 6 are at 130 %. The cost is now almost all in the oscillator engines (about 60 % of a voice); each engine sits at roughly 30 cycles per basic step, which is what
a table read plus a few multiplies costs on this in-order core, so further gains need fewer steps, not tuning. A profile inside the oscillator showed about 50-58 cycles per sample of loop overhead (gate test, trigger check, engine dispatch, level) around every
engine: the build made after these numbers adds a **fast path** (steady pitch and gate: one tight loop per engine). **It had not been measured on the board when this was written**: after flashing, rerun
`serial_test.py --engines "0,1,4,6;2,3,5,7" --chords 2` and `serial_test.py --chords 1,3,6`; expect each engine about 40-50 cycles per sample lower (about 4-5k per voice). If the per-engine numbers equal the table above, the old binary is still on the board.

## Sampler at high pitch (measured 2026-10-05, pad_c4 forward loop, `patch sampler 3 2`, which is Mono: one voice)

| note | stream speed | card | Sampler cycles per block | blocks over budget |
| --- | --- | --- | --- | --- |
| C4 (root) | 1x | 92 KB/s | 6.0k | 0 |
| C5 | 2x | 183 KB/s | 7.1k | 0 |
| C6 | 4x | 369 KB/s | 8.7k | 0 |
| G6 | ~6x | 546 KB/s, underruns | 10-19k | 21 |
| C7 | 8x | 640 KB/s (needs ~770), 160 underruns/s | **182k** (budget 174k) | 342 of 581 |

- Two problems: the card bandwidth (~640 KB/s at most) is reached by ONE voice at ~6-8x its root; and a starved voice cost ~20x CPU, because every sample ran 4 `fetch()`
  misses, each searching the ring by 64-bit atomic tags (a locked libatomic call on the S3). Fix (exact, built, 144 tests x 6 configurations green, NOT flashed / measured):
  `miss_blk_` in the Sampler, a missing block is searched once per process() call.
- **Optimization loop of 2026-10-06 (user allowed flashing for this task; all exact, measured on the board, details in framework/docs/DESIGN.md ADR-022 addendum 2):**

| case (25 MHz unless noted) | start of the session | now |
| --- | --- | --- |
| 1 voice C7 (8x): Sampler cycles / blocks over budget | 182k / 342 of 581 | ~28k (starved) or ~9k / 0 |
| 1 voice C7: underruns per 2 s | 320 | ~1 (25 MHz) / 0 (40 MHz) |
| 3 voices C5 E5 G5 (sum ~7.5x) | ~150 underruns per 2 s | 0-100 (card at its limit) |
| 6 voices C4..G5 (sum ~10x, needs ~880 KB/s) | render 1444 us, 325 blocks over budget | render 966 us, 2-7 over (card limited: ~500 KB/s) |

  Changes: Sampler `miss_blk_` and `starved_block()`, loader tag snapshot, `ENGINE_RING_BLOCKS` 12, driver token poll 8 bytes per call, data CRC check + retry, CMD6 attempt,
  `HWV1_SD_OVERCLOCK`, `seek avg` in the `[SD]` line (seeks cost ~100 us: not the problem), scattered-read bench. Test `a_stalling_card...` now stalls 1 s (longer than the ring).
  Speaker: `DEV_SPEAKER_DEFAULT=0` (user asked for the speaker off while testing).
- **Open, user decides:** (a) 40 MHz overclock: out of this card's spec, 0 CRC errors in 100 s of streaming, 4 KB file read 5.0 -> 3.7 ms; (b) 8 KB reads per command
  (2 ring blocks): ~15 % more bandwidth, loader + storage change; (c) pre-decimated copies of samples for high notes (converter; bandwidth stops growing with pitch,
  less aliasing, ~2x card space); (d) a faster card / the SDMMC 4-bit slot of the next prototype. **Not yet listened to** after these changes.

## Next performance steps (in the order I would take them)

Before the list, moved from the todo on 2026-10-14: the first two were chosen by the user on 2026-10-11 as the next
performance work and not picked at the session start of 2026-10-14.

- **Done 2026-10-28 (branch `perf-pads`, ADR-035 item 10): the Pads fixed cost and the fast heap back in internal RAM.** What is
  left from that work, in the order I would take it:
  - **`Sampler::process` (10 KB) in IRAM**: `Pads::process` in IRAM cut the Pads player's cost by 4k a block at no cost to the
    synth; the samplers are now the Pads section's biggest cost (~3k per short pad, ~5.6k per streamed one). In IRAM they would
    take the fast heap under its 64 KB minimum (largest block 90.1 KB at the audio start, the fast heap = block - 16 KB). Room
    must be found first: the next big static user is the UI's `app_t app` (18.5 KB, `main_esp32.cpp`), which could live in
    PSRAM (a trade: the UI's state behind the cache; measure the UI step times with `HWV1_DEBUG_UI`). Ask the user
  - **The synth's graph after a stay in the Pads section holds 48 KB of the fast heap, 76 KB at boot** (same before the RAM
    work, seen in the `[HEAP]` lines): the cycles were the same both times, so not chased; likely the order in which the
    reverb's big buffers find room
  - The card limit of 8 streamed pads (~300 card underruns in 6 s, unchanged): "SD options" below
- **Workflow plan phase 2: measure the cost on the board**: step 1 (both branches, Para per branch, MIX) and step 2 (effects inside a
  branch, modulators reaching row M, row M's filter envelope; ADR-041 "Phase 2, step 2") flashed and tried by the user on the prototype
  2026-10-09: Osc -> Phaser -> Filter works, modulators work. Not measured: the cost of per-voice effects and of a stereo shared part (from: notes)
- Engine / board "D" items: SD options (a)-(d) (8 streamed pads reach the card's ~500 KB/s) (from: user + measurements)

1. Flash the fast-path build, measure, record the numbers here (and in ADR-035's table). Ask the user to **listen** to the list of unlistened changes above and to say which sound changes they dislike; each has a flag or a one-line revert (see ADR-035).
2. Remaining per-voice costs: Env 2.2k (two per voice: amp env + the filter's own, 47 cycles per sample, still 64-bit-free but not specialised), Lfo 1.8k, Shaper 1.8k, VoiceOut 0.9k. A fast path for "Env idle / sustain" and for constant LFO shapes is likely.
3. Engines: additive 263 (12 weighted adds + 11 recurrence steps; fewer harmonics at high pitch would help but changes the sound), modal 229 (8 modes x ~20), ssaw 237 (5 saws, the rest is mixing), vowel 217 (3 float filters).
   Ask the user before any change that alters sound (they decide quality trades; offer options with pros and cons).
4. Fixed cost: reverb 20.5k (the tank halves ~5k each at half rate; trimming one of the four input allpasses or the second decay diffuser saves 2-3k and changes the character; a cheaper diffusion structure was proposed, not tried),
   delay 8.4k (PSRAM Hermite read + write per sample, 5.2k).
5. Before a release remove the dev flags (list in DEVELOPING.md) and decide `DEV_OUTPUT_GAIN_PCT` (currently 25 %, platformio.ini), `ENGINE_FX_MONO`, `ENGINE_REVERB_HALF`.
6. Open hardware items: speaker amplifier check (Spk Off checked by the user 2026-10-28; the pop at start-up is the
   prototype's hardware, fixed in the next one), display / audio separation check by ear, the TF card.

## Decisions that went against my recommendation (recorded with their risks in framework/docs/DESIGN.md)

The user decides and I record the reasoning and move on, without re-litigating:
- **All signals are q15 audio-rate blocks** (ADR-010): simpler, costs CPU for slow modulators.
- **Naive saturation** (ADR-013), **q15 block-floating-point FFT, N = 512** (ADR-016), **Dattorro plate reverb** and **fixed Juno-like chorus modes** (ADR-019 / 020), **AMY replaced outright** (ADR-027).
- **Own PIE block-float FFT kernel** (2026-10-07; I recommended ESP-DSP float + a real-FFT trick): risk = S3-only assembly checked by the boot bench, not by the
  host tests (the host runs the C path); built and measured: 16k cycles, 63-64 dB.
- **A control table per board** (2026-10-13, ADR-043 decision 10; I recommended one shared control list): risk = the Ritual
  Machine's bindings, key layouts, layer entries and the control names saved in `ui.cfg` / `keys.cfg` are written against the
  shared list; the larger step, and the one that can break saved settings. Mostly taken away by decision 11 (the app keeps its
  role list and maps each board onto it).
- **Each app lists its own card folders** (2026-10-13, ADR-043 decision 13; I recommended shared samples and `apps/<name>/` for
  any other app): risk = no shared sample folder unless apps agree, two firmwares on one card can overwrite each other's files.
- **The simulator's panel drawn from a board's table** (2026-10-13, ADR-043 decision 14; I recommended moving today's two windows
  as they are): risk = `panel_sim.c` rewritten, about half a session more, a generic drawing in place of today's panel.
- **The simulated board picked at build time** (2026-10-13, ADR-043 decision 15; I recommended at run time, one program with
  every table): risk = a rebuild to switch and a board that is not built can stop compiling unnoticed. Softened: each board has
  its own program and objects, `run.ps1` says when the one it starts is older than another board's, the host tests read both
  tables.
- On the hardware (ADR-035): a **float exception** for the filters; **mono delay / reverb** and the **half-rate reverb tank** as build flags; the **5-saw supersaw**; the sample rate is **never below 44100 Hz**; modal as phasors and the additive recurrence were done before asking
  because their tests show the same sound within a stated tolerance.


## Known debt / small issues

- **MI follow-ups**: loudness per model, denormals (Plaits drums), IRAM, Harm placement, tier 3; cycles per model (`[MI]`) not recorded
  here yet (from: notes)
- Sound-design round (ADR-031..034), not listened to: the convolver (PIE since 2026-10-09: 10k cycles per block at 128 taps, ADR-034), the compressor / shifter / engines are tested against theory only,
  the engine previews in the OSC graph box are sketches.
- `svf_tick` (integer, 202 cycles) and `svf_coef_f` remain in `dsp/svf.h` only as the references the boot benchmark compares against; the engine uses `svf_tick_f`.
- The reverb / delay stage timers (`SEC_BEGIN` / `SEC_MARK`) and the oscillator counters stay in the code under `ENGINE_PROFILE` (zero cost without it).
- `framework/tests/test_sampler.cpp` has a `run_trace` helper that prints underruns. Engine items under "Known limits" in framework/docs/DESIGN.md (reverb q15 floor, block-rate envelopes, mono samples, ...).


## Working style and environment traps

- **Never run `pio` from a shell** (2026-10-29): a `pio run` from Bash / PowerShell (PlatformIO Core 6.2.0, from Python313 or
  `%USERPROFILE%\.platformio\penv`) failed on "uv installation via pip failed" and emptied `C:\.platformio\penv`, the
  environment of the VS Code extension that `build.ps1` (sprites) and the firmware use. `pyvenv.cfg` was recreated
  (`C:\.platformio\python3\python.exe -m venv C:\.platformio\penv`), then pip, then the Core. **PyPI's `platformio==6.2.0`
  reports itself as `6.2.0.post1`, which the pinned platform 55.03.312 ("Core >=6.2.0") counts as older (IncompatiblePlatform)**:
  the Core that works is GitHub master (`pip install --no-deps --force-reinstall
  https://github.com/platformio/platformio-core/archive/master.zip` with that penv's python; the user installed it). The user
  builds and flashes the firmware from VS Code; say "firmware not built" instead.

- The user iterates with short requests, tests on the board or in the SDL window, and wants concise answers that say what was verified vs not. Windows 11, PowerShell, MSYS2 UCRT64; AZERTY keyboard; English with some French.
  For design work they want options with pros and cons at each stage; they often pick against my recommendation. **By default they flash the board themselves** (COM8). On 2026-10-10 / 11 they allowed Claude to flash and measure (asked each time: "flash and measure?"): ask again in a new session before the first flash. They sometimes say "flashed" about an older build: check (see the skill).
- A profiling build goes through the environment, not platformio.ini: `$env:PLATFORMIO_BUILD_FLAGS = "-DHWV1_DEBUG_AUDIO -DENGINE_PROFILE"` then `pio.exe run -d apps/ritual_machine -t upload`; **flash the normal build again afterwards** (the profiling one prints every second and costs RAM).
- Board tools for the Pads work (all over serial, `DEV_SERIAL_CMD`; see apps/ritual_machine/docs/SERIAL_COMMANDS.md, `pad ...`, `dir`, `use`): `apps/ritual_machine/tools/board/library_test.py` (the folder list, header reads by place in the folder, samples cycled on a pad, a stream while a folder is read), the serial command `browse N REST FIRST` (the browser driven as by hand: how long each UI step took, stream underruns; `serial_test.py --cmd "pad on" --cmd "browse 6 1500 1750" --raw --seconds 12 --log run.txt`, then read the log: `--raw` does not print the replies), `apps/ritual_machine/tools/board/pads_test.py` (pad voices), `padsfx_test.py` (FX chains, per-module costs), `edit_test.py` (sample jobs: time, memory), `capture_test.py` (recording).
- UI tests address some rows by number (the RACK page's menu rows in `apps/ritual_machine/tests/ui/test_rows.c`, the EDIT page's rows in `apps/ritual_machine/tests/ui/test_pads.c`): inserting a row in those screens shifts them.
- The user often keeps the simulator open: `build.ps1` then builds `oled_sim_new.exe`. A stale exe has caused a false "bug" before. Since 2026-10-13 each simulated board is its own exe (`oled_sim.exe`, `oled_sim_hwv1.exe`): a change built for one board is not in the other (`run.ps1` prints a note when the one it starts is the older).
- PlatformIO: use `C:\.platformio\penv\Scripts\pio.exe`, **never a bare `pio`** (PATH points at Python 3.13's pio, which recreates and destroys the penv). It happened twice; the second time (2026-10-05) Claude did it, and the user had to restore the penv by hand. Repair steps: framework/docs/BOARDS.md, "ESP32 firmware" warning. One link failure with no error text happened twice; the immediate rerun succeeded.
- **Never send the serial command `storage` in an unattended session**: it restarts the board into the USB card reader, the
  serial port disappears and only a hand brings it back (the joystick held 2 s, or the power button off and on). It happened
  on 2026-10-28 (Claude used it to look at the card): the board work stopped until the user came by. Read what a serial command
  does (`serial_cmd_esp32.cpp`) before sending it. **Tests that redefine pads or sounds save them to the card** (the app saves
  a moment later): `nosave 1` first (`pads_test.py` does it and refuses a firmware without it), and a restart afterwards
  brings the card's settings back.
- One program per serial port: close the serial monitor before `serial_test.py`. Before an upload, check that the board is there
  (`[System.IO.Ports.SerialPort]::GetPortNames()`): switched off or unplugged it is on no port, and `pio run -d apps/ritual_machine -t upload` fails after
  the whole build ("Please specify `upload_port`"). A build to check only: `PLATFORMIO_BUILD_DIR` in the scratchpad.
- Start-up traces: `-DBOOT_TRACE` (apps/ritual_machine/docs/DEVELOPING.md, build flags) prints `[BOOT]` lines; found with it on 2026-10-11: an input event
  that waits in the queue at start acts on the UI's first step (the joystick switch read as pushed).
- Bash tool: **heredocs containing apostrophes or quotes break; `\n` inside a C string written from a Python literal becomes a real newline** (it hit `printf` lines many times: grep for a string that wrapped, or fix with a regex on `%u[\r\n]+"`).
  Write multi-line scripts with the Write tool and run them; edit with the Edit tool. Many sources are CRLF: scripted edits must keep each file's line endings.
  **`sed -i` in this Git Bash rewrites a CRLF file with LF endings** (hit twice on 2026-10-09; git hides it in the diff): use a Python script that reads
  with `newline=''` and writes the endings back, and check with `file <path>` after any scripted edit.
- **The repo can be moved** (2026-10-28; the user: "my SSD is probably dying", they want to move things around). It moved
  again that day to `D:\PRODUCT DESIGN\SevenSynthCore\Sevenist Core`, and the build was found linking stale objects (the
  `.d` files named the old folder: every header looked unchanged) with a link line of 28 200 characters. Fixed: the
  desktop build (`framework/tools/sim_build.ps1`, `Get-RelPath`) and the three test scripts pass paths relative to the app's
  folder; a `.d` file naming a file that is gone rebuilds its object. Link line now ~10 900 characters. Still absolute:
  the toolchains (`C:\msys64\ucrt64`, `C:\.platformio`: if C: is the dying disk, they have to be reinstalled or made a
  setting) and the PlatformIO-generated `.vscode` / `compile_commands.json` (ignored by git, rewritten by PlatformIO; the
  root `.vscode` still names the very old `D:\DEV\SevenSynthCore\ui\oled_sim`, unused). The paragraph below about the link
  line's length is history now.
- **The repo's folder has a space in its name** (`Sevenist Core`, since 2026-10-14). `Start-Process -ArgumentList` quotes nothing, so
  the scripts handed the compiler half a path ("Core\apps\...: No such file"): `framework/tools/sim_build.ps1` (`Format-ToolArgs`,
  and the `.d` files' `\ ` in `Test-NeedsBuild`) and the three test scripts now quote. The objects built in the old folder name it in
  their `.d` files: a header changed since is not seen for them until they are built again (delete `build/obj*` once for a clean
  start). The link line holds every object's full path, about 25 000 characters of Windows' 32 767: a longer folder name can pass it.
  A script not run since the move (`make_release.ps1`, `new_project.ps1`, the Python board tools) may have the same fault.
- `apps/ritual_machine/src/platform/engine/engine_synth.h` is included from C: no default arguments, no C++ in it.
- Tool calls that run `g++` through PowerShell hide compiler errors (`NativeCommandError`): compile from bash to see them. A test executable needs `C:\msys64\ucrt64\bin` on PATH.
- Python on Windows: always `open(..., encoding="utf-8")`. The test runner takes a name filter (`engine_tests.exe reverb`) and, via the script, engine flags: `test.ps1 -Defs "-DENGINE_REVERB_HALF=1"`; `-Matrix` takes a few minutes, one configuration about 1 min.
- Do not commit unless asked. (The Pads work: the user asked for a commit at every step; it was on the branch `pads-step1`, merged into `main` and removed on 2026-10-11. Ask where the next work goes: `main` or a new branch.) Delete `run*.txt` serial captures when done (ignored by git now); keep the numbers in this file.

## Starting the next session (compact prompt)

Run `/session-start` (skill `.claude/skills/session-start/SKILL.md`): it reads these notes and the app's, talks through the open items, writes the "Session todo" of the part concerned (here for the
library, in `apps/<app>/CONTINUE.md` for an app) and proposes where to start.
For board performance work directly:

> Read `CONTINUE.md`, `apps/ritual_machine/CONTINUE.md`, `framework/docs/BOARDS.md`, `framework/docs/DESIGN.md` (ADR-035) and
> `apps/ritual_machine/docs/DESIGN.md` (ADR-041, the Pads section), and the skill `esp32-optimize`. The work is on `main`. The board is connected on COM8 with the last build flashed. <what I heard / what to change>.
> Then re-measure with `apps/ritual_machine/tools/board/serial_test.py` and continue with "Next performance steps".
