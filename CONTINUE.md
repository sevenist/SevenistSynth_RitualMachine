# Continue development: handoff notes (the framework and the repo)

Each part of the repo keeps its own notes: this file holds **the library's** (the engine, the boards, the HAL, the drawing kit),
the repo's, **the user's working style and the environment's traps**; each app has its own `CONTINUE.md`:
[the Ritual Machine](apps/ritual_machine/CONTINUE.md), [TechnoGen](apps/technogen/CONTINUE.md), [SynthLab](apps/synthlab/CONTINUE.md),
[SynthLab Studio](apps/studio/CONTINUE.md).

Read [DEVELOPING.md](DEVELOPING.md) first (the repo and where each part's documents are), [BUILDING.md](BUILDING.md) (the scripts),
then [framework/README.md](framework/README.md), [framework/docs/BOARDS.md](framework/docs/BOARDS.md) (**"ESP32 firmware and
performance work"**) and [framework/docs/DESIGN.md](framework/docs/DESIGN.md) for the engine's decisions, measurements and limits
(**ADR-035 = what was learned on the real chip**), and the app you work on. These notes only hold what those do not: the open items,
what to do next, the user's working style, known debt and traps. **What was done, and when, is in each part's `CHANGELOG.md`** (the
session-by-session logs these notes used to hold are in git history: `git log -p CONTINUE.md`, before 2026-11-30).
For any CPU / memory optimization work on the board, use the project skill `.claude/skills/esp32-optimize/SKILL.md` (the loop that
worked: measure with `apps/ritual_machine/tools/board/serial_test.py` or `tools/perf_view`, locate, change, host-test, the user flashes,
re-measure).

## Session todo (updated 2026-12-13)

The open items of the library and the repo. The user's results of 2026-12-01 (their SESSION_TODO.md) are folded in. What comes next
for the app is at the top of apps/ritual_machine/CONTINUE.md.

### After the merges of 2026-12-13 (the plugins, the Linux port, Strings' screens, FM and Strings in RITUAL: all on `main`)

- [ ] **The firmware was not built from the merged `main`** (its sources compile for the ESP32, not linked, not flashed): the user tried
  Strings on HWV2 before the plugins and the Linux port were merged in. Build `hwv2` from VS Code, and once through `upload.ps1`
  (its toolchain paths moved to `framework/tools/host_env.ps1`).
- [ ] **On Linux**: the merged `main` was not built there, and Send was not tried with a real board.
- [ ] **SynthLab**: the user plans to update it in the week of 2026-12-14; what exactly was not said (ask).

### Done 2026-12-01

- [x] **The steady crackle on every sound since the Input type** (commit 7933c2a): MCLK on the input's clock divider; tried by the user: clean.
- [x] **The browser found no files, recording refused** (commit ee1e491): PSRAM headroom 128 -> 192 KB; tried by the user: both work.
- [x] **Tried by the user on HWV2**: the card reader firmware (`hwv2_card_reader`); the codec's levels (headphones, CN2, speaker); the
  VU meter (LEDs 5..10). The joystick push / Shift fault (U2 pins 4 / 5) **repaired on the board** with jumper wires and drilled holes.
- [x] **QEMU installed** by the user (tools/module_bench/README.md): `tools/module_bench` can now run in it.
- [x] **Listened to by the user**: the LP6 / Ladr / ChLP filters, the Strings type's level balance, the convolver (**it needs more
  impulse responses**: a wanted item, not started).
- [x] **The flaky pads test and the silent first visit to Pads** (8 .. 15 s while the samples load): the user's verdict, "just sample
  load time, not problematic on normal use". Dropped from the todo; the two matrix-only failures stay in "Known debt".

### The second prototype (HWV2, GRV-mini)

- [ ] **White screen at a start from the power switch: worked around, cause not known** (2026-11-25). The panel's setup at power-on
  is ignored; it is sent again 300 ms after the loading screen's end (`display_esp32.cpp`, `kSetupAgainMs`), so the boot animation
  stays white on a cold start and the UI comes up. Guess: no power-on reset on the slow rail (RESX tied to the supply), something at
  that moment resets the panel. Next test if wanted: the key LEDs dark at the start. The real fix is the reset line of rev B
  (`REV-B-NOTES.md`, outside the repo). Still in as tests: `kStartDelayMs` = 100 and `kLedPulse` (off) in `boards/hwv2/display_panel.cpp`.
- [ ] **A little click at the start and at the stop** of the sound (the user, 2026-12-01, while checking the codec's levels; no thump
  reported). Find whether it is the codec's power-up / power-down (ES8388 mute and ramp order) or the I2S starting / stopping.
- [ ] **The battery's scale**: `HW_BATT_FULL_SCALE_MV` (computed, 11065) "seems correct" (the user, 2026-12-01); still to check with
  the serial `power` against a meter.

### The first prototype (HWV1)

- [ ] **Not tried since its input and power code moved to the shared files** (2026-11-08), nor with the fast heap's new 16 KB minimum
  (2026-11-19: its largest block was 73 KB, so a ~57 KB internal fast heap): flash `hwv1`, try the keys, pots, switch-off, the sound.

### The engine and its performance

- [ ] **The modules' cost table is empty** (2026-11-30): measure every module again with `tools/module_bench` (HWV2, then QEMU, now
  installed) and make it write `framework/modular/module_costs.h` (the structs it has; SynthLab Studio's wallet shows "not measured"
  until then).
- [ ] **For the user's ear** (2026-11-20, behind the modules' cogs): Filter **FMq** Hi / Mid / Lo (under audio-rate cutoff FM), the
  Reverb's **Qual** Lo and **Out** Stereo, the filter's four coefficient sets per divide; Spectral's Gate / Robot / Whisper.
- [ ] **Code still in flash on the audio path**: Sampler::process (10 KB), SpectralFx, Granular, TunedComb, Phaser, Vocoder,
  Compressor, Flanger, Shifter, MotionSeq, Tremolo, Convolver, the Mutable models other than Vosim, OscEngines::prepare,
  Engine::apply, StepSeq::step_due; the sequencers' `advance` (every block). Each byte moved to internal RAM comes out of the fast
  heap: find room first (the UI's `app_t` is 20 KB of static internal RAM). The Filter still waits ~19 % on code (not found).
- [ ] **The UI's cost while playing** (HWV2): a page 9.6 ms and the knob legend 2.9 ms of core 0 a frame; the canvas clear and writes
  in PSRAM are what remains of the audio core's +4..5k cycles during redraws (frames are capped at one every 40 ms).
- [ ] **PSRAM free after the start** on HWV2: 86 788 bytes (largest block 83 956) since the headroom went 128 -> 192 KB (2026-12-01);
  it had fallen from 45 764 (2026-11-19) to 21 252, and the browser and recording each need a ~32 KB block. Watch it (`pad mem 0`).

## Next performance steps (in the order I would take them)

1. The cost table again (above), so the wallet and the optimization rounds have numbers.
2. Per-voice costs on the user's sound with `tools/perf_view`: VoiceOut measured 1 501 cycles a call on the board against 513
   instructions in the bench (the sound uses in2 / the sends); then Vca, Env, NoteIn (done 2026-11-20: 341 / 359 / 206).
3. Room in internal RAM, then the flash list above into IRAM, biggest first (Sampler::process: the Pads section's biggest cost).
4. Engines (additive, modal, ssaw, vowel): fewer steps, not tuning. **Ask the user before any change that alters the sound** (they
   decide quality trades; offer options with pros and cons). EQ3: a 0 dB band could be skipped (a tolerance trade for the user).
5. The card at 8 streamed pads (~500 KB/s on HWV1): (a) the 40 MHz overclock (out of the card's spec, 0 CRC errors in 100 s); (b) 8 KB
   reads per command; (c) pre-decimated copies of samples for high notes; (d) HWV2's SDMMC 4-bit slot, not measured yet.
6. Before a release: the dev flags out (list in apps/ritual_machine/docs/DEVELOPING.md), decide `DEV_OUTPUT_GAIN_PCT`,
   `ENGINE_FX_MONO`, `ENGINE_REVERB_HALF`.

## Decisions that went against my recommendation (recorded with their risks in framework/docs/DESIGN.md)

The user decides and I record the reasoning and move on, without re-litigating:

- **All signals are q15 audio-rate blocks** (ADR-010; since ADR-050 a module is Q15 or F32, converted only where types meet).
- **Naive saturation** (ADR-013), **q15 block-floating-point FFT, N = 512** (ADR-016), **Dattorro plate reverb** and **fixed Juno-like chorus modes** (ADR-019 / 020), **AMY replaced outright** (ADR-027).
- **Own PIE block-float FFT kernel** (2026-10-07; I recommended ESP-DSP float + a real-FFT trick): risk = S3-only assembly checked by the boot bench, not by the
  host tests (the host runs the C path); built and measured: 16k cycles, 63-64 dB.
- **A control table per board** (2026-10-13, ADR-043 decision 10; I recommended one shared control list): risk = the Ritual
  Machine's bindings, key layouts, layer entries and the control names saved in `ui.cfg` / `keys.cfg` are written against the
  shared list. Mostly taken away by decision 11 (the app keeps its role list and maps each board onto it).
- **Each app lists its own card folders** (2026-10-13, ADR-043 decision 13; I recommended shared samples and `apps/<name>/` for
  any other app): risk = no shared sample folder unless apps agree, two firmwares on one card can overwrite each other's files.
- **The simulator's panel drawn from a board's table** (2026-10-13, ADR-043 decision 14): risk = a generic drawing in place of a
  hand-made panel.
- **The simulated board picked at build time** (2026-10-13, ADR-043 decision 15; I recommended at run time): risk = a rebuild to
  switch, and a board that is not built can stop compiling unnoticed. Softened: each board has its own program and objects, `run.ps1`
  says when the one it starts is older than another board's, the host tests read every table.
- On the hardware (ADR-035): a **float exception** for the filters; **mono delay / reverb** and the **half-rate reverb tank** as build flags; the **5-saw supersaw**; the sample rate is **never below 44100 Hz**; modal as phasors and the additive recurrence were done before asking
  because their tests show the same sound within a stated tolerance.

## Known debt / small issues

- **Tests failing outside the default configuration**: `chaos_periodic_at_low_morph_follows_the_pitch_roughly` at 32 and 96 kHz
  (library); `every_mi_model_sounds_and_stays_in_range` at 96 kHz / 128 (PNoise peaks at 32767; Ritual Machine). And
  `pads_and_synth_both_sound_after_many_section_switches` fails now and then in a full `test.ps1` run (the pads' load time; the user,
  2026-12-01: not a problem in normal use). The first visit to Pads after a start is silent 8 .. 15 s while the samples load (accepted).
- **MI follow-ups**: loudness per model, denormals (Plaits drums), Harm placement, tier 3; cycles per model (`[MI]`) not recorded.
- The Reverb stays ~1000 cycles a block above its 2026-11-14 build (0.6 % of the budget; its PSRAM placement, probably).
- The convolver's switch cost when IR / Length change (~10k cycles once, estimated) is not measured.
- The Ladr filter's tuning at high cutoffs is approximate (not zero-delay); the light filter types have no exact per-sample path for
  audio-rate cutoff FM.
- The engine previews in the OSC graph box are sketches; the compressor / shifter / engines are tested against theory only.
- `svf_tick` (integer) and `svf_coef_f` remain in `dsp/svf.h` only as the references the boot benchmark compares against.
- The reverb / delay stage timers (`SEC_BEGIN` / `SEC_MARK`) and the oscillator counters stay in the code under `ENGINE_PROFILE` (zero cost without it).
- Engine items under "Known limits" in framework/docs/DESIGN.md (reverb q15 floor, block-rate envelopes, mono samples, ...).

## Working style and environment traps

- The user iterates with short requests, tests on the board or in the SDL window, and wants concise answers that say what was verified
  vs not. Windows 11, PowerShell, MSYS2 UCRT64; AZERTY keyboard; English with some French. For design work they want options with pros
  and cons at each stage; they often pick against my recommendation. **They build and flash the firmware themselves, from VS Code**:
  say "firmware not built" instead. Only `/board-session` lets Claude flash, for that session. They sometimes say "flashed" about an
  older build: check (see the skill). Do not commit unless asked; ask where new work goes (`main` or a new branch). Board ports:
  framework/docs/BOARDS.md (HWV1 uploads on its CH343, prints on native USB; HWV2 the same with its own numbers).
- **Never run `pio` from a shell.** A `pio run` from Bash / PowerShell emptied `C:\.platformio\penv` (2026-10-05, 2026-10-29): a bare
  `pio` on PATH is Python 3.13's and recreates the penv. `upload.ps1` (the user's command) calls the penv's own `pio.exe`. Repair:
  framework/docs/BOARDS.md, "ESP32 firmware" warning. PyPI's `platformio==6.2.0` reports itself as `6.2.0.post1`, which the pinned
  platform 55.03.312 counts as older: the Core that works is GitHub master (`pip install --no-deps --force-reinstall
  https://github.com/platformio/platformio-core/archive/master.zip` with the penv's python).
- **Flashing an older commit**: never check it out in the working copy (VS Code's PlatformIO re-indexes the old default environment in
  the same `.pio` and wipes the build folder and the libraries mid-build, 2026-12-01). Use a `git worktree` outside the workspace
  (the scratchpad), `lib/` **copied** into it (never a junction), and run that worktree's `upload.ps1 -Env hwv2 -Port <port>`; delete
  its folder with a `\\?\` long path afterwards. The I2S setup: with the port both ways, ESP-IDF binds MCLK to the receive side's
  divider (`audio_out_esp32.cpp` puts it back: an unlocked MCLK made the ES8388 crackle).
- A profiling build goes through an environment of `platformio.ini` (`hwv2_perf`), not `PLATFORMIO_BUILD_FLAGS` (a flag passed that way
  is lost when the user uploads from VS Code); flash the normal build again afterwards.
- **Never send the serial command `storage` in an unattended session**: it restarts the board into the USB card reader, the serial port
  disappears and only a hand brings it back. Read what a serial command does (`serial_cmd_esp32.cpp`) before sending it. **Tests that
  redefine pads or sounds save them to the card**: `nosave 1` first (`pads_test.py` does it), and a restart brings the card's back.
- One program per serial port: close the serial monitor before `serial_test.py`. Delete `run*.txt` serial captures when done (ignored
  by git); keep the numbers in the CHANGELOG.
- Start-up traces: `-DBOOT_TRACE` (apps/ritual_machine/docs/DEVELOPING.md, build flags) prints `[BOOT]` lines.
- UI tests address some rows by number (`tests/ui/test_rows.c`, `test_pads.c`): inserting a row in those screens shifts them.
- **A program left open is not rebuilt**: `build.ps1` then writes `<name>_new.exe` (`run.ps1` and `test.ps1` take the newer). A stale
  exe has caused a false "bug" before. Each simulated board is its own exe: a change built for one board is not in the other.
- **Shell edits**: a heredoc loses one level of backslashes (a `\\n` in a script reaches the file as a newline), and quotes or
  apostrophes break it: write scripts with the Write tool, edit with Edit. **`sed -i` in Git Bash rewrites a CRLF file with LF
  endings** (git hides it in the diff): scripted edits read and write back each file's endings (`file <path>` checks).
- **The repo's folder has a space in its name** (`Sevenist Core`) and can move (it did, 2026-10-14 and 2026-10-28): the scripts pass
  paths relative to the app's folder and quote them. A script not run since a move may still fail on the space. Still absolute: the
  toolchains (`C:\msys64\ucrt64`, `C:\.platformio`), in `framework/tools/host_env.ps1` (and Linux's places).
- **Linux** (2026-12-13): the same scripts in `pwsh` (BUILDING.md, "Before the first build"); the user builds, flashes the board and
  uses the plugins in Bitwig from there. File names are case-sensitive there, and
  `missing_folder/../file` does not open. `pwsh -File test.ps1 -Suite ui,engine` gets the list as one word (Windows too): type it inside
  `pwsh`. The Filter's and the Reverb's pinned checksums differ from Windows' (`framework/tests/test_exact.cpp` has both): after a
  change that is meant to move one, pin it again on both.
- `apps/ritual_machine/src/platform/engine/engine_synth.h` is included from C: no default arguments, no C++ in it.
- An `SC_HOT` function in a class template is instantiated once per template argument, every copy in internal RAM: keep a hot function
  out of templates. An `asm` statement inside a loop stops GCC from using the zero-overhead LOOP (write such loops whole in assembly,
  as `dsp/block.h` does); GCC 14 never makes CLAMPS. An `inline` header function left out of line lands in flash: `SC_INLINE`.
- Tool calls that run `g++` through PowerShell hide compiler errors (`NativeCommandError`): compile from bash to see them. A test
  executable needs `C:\msys64\ucrt64\bin` on PATH. Python on Windows: always `open(..., encoding="utf-8")`; never a bare `python`
  (the PlatformIO one: `C:\.platformio\penv\Scripts\python.exe`).
- The test runner takes a name filter (`engine_tests.exe reverb`) and, via the script, engine flags: `test.ps1 -Defs
  "-DENGINE_REVERB_HALF=1"`; `-Matrix` takes a few minutes, one configuration about 1 min.
- Finding dead code (2026-11-30): build a simulator with `-Defs "-O0 -ffunction-sections"`, list the global code symbols no
  relocation points at (`nm`, `objdump -r`, skipping `.pdata` / `.xdata`), then grep each name: the firmware and the tests may call
  it. The Windows linker's `--gc-sections` removes nothing here.

## Starting the next session

Run `/session-start` (skill `.claude/skills/session-start/SKILL.md`): it reads these notes and the app's, talks through the open items,
writes the "Session todo" of the part concerned (here for the library, in `apps/<app>/CONTINUE.md` for an app) and proposes where to
start. For board performance work directly:

> Read `CONTINUE.md`, `apps/ritual_machine/CONTINUE.md`, `framework/docs/BOARDS.md`, `framework/docs/DESIGN.md` (ADR-035, ADR-050) and
> the skill `esp32-optimize`. The board is connected with the last build flashed. <what I heard / what to change>.
> Then measure with `tools/perf_view` or `apps/ritual_machine/tools/board/serial_test.py` and continue with "Next performance steps".
