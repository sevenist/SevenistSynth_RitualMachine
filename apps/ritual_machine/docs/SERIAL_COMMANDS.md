# Serial commands (prototype, dev builds)

Text commands over the board's USB serial port to play notes, load test patches, change settings and measure the engine, without touching the keys.
They belong to the Ritual Machine's firmware (`apps/ritual_machine`); the starter app has none.
Code: [apps/ritual_machine/src/platform/esp32/serial_cmd_esp32.cpp](../src/platform/esp32/serial_cmd_esp32.cpp). Measurement tool: [apps/ritual_machine/tools/board/serial_test.py](../tools/board/serial_test.py).
Paths and commands below are from the repo root (the `oled_sim` folder), not from this folder.

## Before you start

- **The commands** need a firmware built with `-DDEV_SERIAL_CMD`. The development build has it (`apps/ritual_machine/platformio.ini`, the default environment); the release build (`[env:release]`) does not.
- **The measurement lines** (`[AUDIO]`, `[PROF]` ...) need `-DHWV1_DEBUG_AUDIO -DENGINE_PROFILE` as well (and `-DHWV1_DEBUG_UI` for `[UI]`). They are commented out in `platformio.ini`: pass them through the
  environment for one build, then flash the normal build again (the measuring one prints every second and costs RAM):

  ```powershell
  $env:PLATFORMIO_BUILD_FLAGS = "-DHWV1_DEBUG_AUDIO -DENGINE_PROFILE"
  C:\.platformio\penv\Scripts\pio.exe run -d apps/ritual_machine -t upload
  Remove-Item Env:PLATFORMIO_BUILD_FLAGS
  ```

  Every flag is described in [DEVELOPING.md](DEVELOPING.md), "Build flags".
- Port COM8, 115200 baud. **One program per port**: close the serial monitor before running `serial_test.py`, and the other way round.
- One command per line (end with Enter / `\n`), at most 111 characters. Every command answers with a `[CMD] ...` line; an unknown one with `[CMD] unknown '...'`.
- Notes are MIDI numbers: 60 = C4 (middle C), 69 = A4 (440 Hz).
- Commands that load a patch or change the voice mode **rebuild the synth** (like leaving the menu): held notes are released, the screen goes back to the first page,
  and the audio stalls once for about 100-170 ms. **A patch set over serial is the working sound: it is saved 2 s later and comes back at the next start**
  (the last example below says how to get back).

Two ways to send commands:

```
C:\.platformio\penv\Scripts\pio.exe device monitor -d apps/ritual_machine     # type commands by hand (never a bare "pio": see framework/docs/BOARDS.md)
C:/.platformio/penv/Scripts/python.exe apps/ritual_machine/tools/board/serial_test.py --cmd "chord 3" --raw --seconds 5
```

`serial_test.py` opens the port without resetting the board and waits 1.5 s after each `--cmd`.

## Command reference

### Notes

| Command | Does |
| --- | --- |
| `on N` | starts note N (0..127); playing it again retriggers it |
| `off N` | stops note N (only notes started by `on` / `chord`) |
| `chord K` | releases everything, then holds K notes (0..48): C3 E3 G3 B3 D4 F4 A4 C5, then chromatic notes above C5 (C#5, D5, ...) for K > 8. `chord 0` = silence |
| `release` | stops every note started over serial |

### Patches and voice modes (each one rebuilds the synth)

| Command | Does |
| --- | --- |
| `patch startup` | the default patch: four oscillator engines (Karplus, Modal, Supersaw, Additive) into one filter, delay and reverb |
| `patch sampler F L` | one sampler into one filter, every effect off. F = file index from `samples`; L = loop mode: 0 as in the file, 1 off, 2 forward, 3 ping-pong |
| `patch para N V` | N Strng oscillators (1..8, saw, detuned, every third one an octave up) into one filter with Para on, it into OUT (ADR-054), V voices (1..8). Defaults: 4 and 4 |
| `patch strings` | switches the current synth to the Strings type (keeps its pages and the effects that run once: its voice takes the per-voice part's place, ADR-054) |
| `patch input` | switches the current synth to the Input type: the board's input jack through the effects that run once (ADR-053, ADR-054) |
| `patch print` | prints the working sound as its patch text (the `.preset` format), one `[PATCH] ` line each between `[CMD] patch print begin` and `end`; changes nothing. To read a sound on the board without its card |
| `pput begin`, `pput <line>` ..., `pput end NAME` | a preset sent as text, line by line (up to 4 KB, lines up to 300 characters): written to the card as `presets/NAME.preset` (no sub-folder: the card makes none), then loaded the way the PRESETS page loads one. Answers `[CMD] pput NAME: N bytes, loaded`. `tools/board/preset_check.py` (the board against the Studio) and `module_costs.py` use it |
| `volume [X]` | the master volume, 0..2 (a machine setting, not in a preset), live; alone: prints it. (Since 2026-12-02: not in the firmware flashed that day) |
| `mode mono [G] [L]` | Voices 1 = mono (Modular or FM, ADR-041). G = glide index 0..6 (Off, 25, 50, 100, 200, 400, 800 ms), L = legato 0 / 1. Omitted values stay as they are |
| `mode poly` | 8 voices when the synth was mono (a voice count above 1 stays) |
| `mode para [E]` | Para on the first filter (8 voices if it was mono). E = how the envelopes that run once after it follow the keys: 0 Legato, 1 Retrig (one amp per voice: a Gain and an envelope before the Para filter, ADR-054) |
| `play off`, `play arp [order oct rate gate swing latch]`, `play chord [type inv]`, `play harm [add1 add2 unit]`, `play echo [n decay rate gate]`, `play snap 0-3`, `play seq 0\|1`, `play key SCALE ROOT` | the play mode (ADR-075), live, no rebuild: a value left out stays. `key` sets the keyboard's scale (0 Off, 1 Major ...) and root the snap and the in-key steps read. Replies `[CMD] play mode ...` with all the values. Play notes with `on N` / `chord K` |
| `voices N` | voice count of Modular / FM, 1..8 (1 = mono; Strings has its own 1..32, set on its GENERAL page) |

### Sound settings (live, no rebuild unless noted)

| Command | Does |
| --- | --- |
| `flt T` | type of every FL module in the rack: 0 Off, 1 LP, 2 BP, 3 HP, 4 LP24, 5 Notch, 6 LP6, 7 Ladr, 8 ChLP, 9 AP |
| `eng a b c d` | engines of the first 1..4 oscillators that already use an engine (Wav set to an engine): 0 Karplus, 1 Modal, 2 FM2, 3 Fold, 4 Supersaw, 5 Vowel, 6 Additive, 7 Dust, 8 Strng. Plain-wave oscillators are skipped |
| `mi M [T] [MO] [H]` | every oscillator of the rack plays Mutable Instruments model M (rebuilds): a number, a name as `mi list` prints it (any case), `next` or `prev`. Optional values, 0..1 each: T = timbre (kept within 0.05..0.95), MO = morph, H = harmonics; a value left out stays as it is. Answers with the model and the number of oscillators changed. `mi list` prints every model with its number and changes nothing |
| `str F V` | Strings settings (rebuilds): `wave` 0 Saw / 1 Pulse / 2 Tri, `osc` 0 Naive / 1 Mip, `det` cents, `mix` 0..1, `lvl` 0..1, `lp` 0 / 1 (voice low-pass), `fx 0` = row M emptied (no effects) |
| `fx C [v0 .. v7]` | appends module C at the end of the signal, before OUT, running once (its Para on where it has one: the old row M, ADR-054) with its values in the module's own units, as its page shows them (missing ones = defaults; rebuilds). C = the RACK tab's code: SA, FL, TR, EQ, RG (Ring / Shift), PH, FG (Flanger), CP, DL, RV, CH, SP (Spectral), CB (Cab), ES (Ensemble), HD (Hadamard: Mix, Dec s, Size, Damp, Diff, Mod). Spectral values: Mode (0 Thru, 1 Freeze, 2 Gate, 3 Robot, 4 Whisper, 5 Pitch), Shft (semitones), Amt (0..1), Mix (0..1), Hold (0 / 1), Lo, Hi (Hz). Example: `fx SP 5 7` = a Spectral module pitching up a fifth. `fx clear` removes the effects that run once (the old row M; a Para module stays, the path is kept) |

### Information and measurement

| Command | Does |
| --- | --- |
| `ping` | answers `[CMD] pong`: the board runs a firmware with commands |
| `limiter 1`, `limiter 0`, `limiter` | the voice limiter (ADR-078): 0 switches it off (every voice the sound has, to see the tears), 1 on (the default); alone: prints the voice cap now and the voices it has ended since the start |
| `nosave 1`, `nosave 0`, `nosave` | 1: nothing is written to the card any more (the settings files: pads, sounds, patterns; the app believes they were saved), 0: back to normal; alone: prints the state. For tests that change the pads or the sound (`pads_test.py` sends `nosave 1` first): restart the board afterwards to have the card's settings back |
| `sleep`, `wake` | sleep mode (ADR-086): `sleep` goes to sleep at once (MACHINE > Sleep now) and says the state, `wake` wakes it as a key would (not in the first 0.8 s). The idle time is MACHINE > Sleep |
| `status` | notes held by `chord`, uptime, free heap |
| `midi`, `midi HH HH ..`, `midi clock N` | MIDI without anything connected: bytes (hex) as if they had come in on MIDI IN; a received clock made on the board at N BPM (0: none). Each one, and `midi` alone, prints the clock ticks and the other messages sent out since the start, the received clock's tempo and the last 12 messages out. `midi 90 3C 64` / `midi 80 3C 00` = a note; `midi FA` / `FC` = Start / Stop (followed with SETUP > Machine > Clock = Ext) |
| `perf`, `perf on`, `perf off`, `perf rate N`, `perf pmu MODE` | the live performance stream of a `DEV_PERF_STREAM` build (env `hwv2_perf`) for `tools/perf_view`: on / off, N packets a second (1..50, default 20), what the core's two counters count (`off`, `stalls` default, `cache`, `insn`; tools/perf_view/README.md). Alone: the state and the packets dropped |
| `perf tap N`, `perf tap off`, `perf tap` | (`hwv2_perf` build) the scope tap's cost: the engine's tap on the N-th oscillator of the sound (0 = the first; the voice started last), and a reader on core 0 that takes its 1024 samples 30 times a second, as the screen's live picture would. The audio side shows in the render load; the reply gives the node tapped, the reads, the reader's cycles (last, max) and the peak of the last samples. Tap again after a rebuild of the sound |
| `volsweep MODE [S [MS]]`, `volsweep off` | the master volume walked 0 -> 2 -> 0 in its 5 % steps, one step every MS ms (20) for S seconds (5), to see in the perf stream what a volume knob costs the audio core. MODE: `ui` a knob event through the app (the whole path), `params` the parameter push alone (`audio_set_params`: the rack's graph built again), `draw` the redraw alone (the volume stays), `direct` MasterOut's values alone (`engine_synth_set_master`, no graph built). At the end: `[CMD] volsweep MODE: N steps, step on core 0 mean / slowest us, graph builds` |
| `pieconv` | checks the Convolver's PIE dot products (`pie_conv2_s16`) against the C sums at full scale, 1..64 vectors, and prints the cost of a 128-tap call for both channels |
| `samples` | takes the samples of the library's root folder into the catalog (it holds the files in use, 32 at most; nothing is scanned at start), then prints the catalog: index, name, frames, rate, root note, loop points and mode (the index is the F of `patch sampler`) |
| `dir [PATH]` | reads a folder of the sample library as the browser does (no PATH = `system/samples` itself, else a path below it, spaces allowed), and prints how many entries it has, the time it took and its first six (`[CMD] dir "Drums": 41 entries in 23000 us`; -1 = no such folder / no card). The list is kept: the same `dir` again reads nothing. `dir #N` prints entry N of the kept list, `dir -` forgets it (the next `dir` reads the card) |
| `use NAME`, `use #N` | takes a sample into the catalog by name (`#N`: entry N of the list `dir` keeps) (its path below the samples folder, no extension: `use Drums/kick 01`) and prints its index and the time (`-1` no such sample, `-2` the catalog is full). `use` alone prints the catalog (an empty name = an entry that left) |
| `browse N [REST] [FIRST]` | drives the sample browser as a hand would (after `pad on`): opens it on the root folder for the selected pad, jumps FIRST rows down, then rests REST ms (default 400) on each of N rows (default 8) and goes Back. One line per row: the slowest UI step, the time the UI was held (steps over 30 ms), when the sample was shown (`state 1`; `state 0` = not yet), then the stream underruns of the whole run. `browse 6 1500 1750` = six auditions near the end of a long folder |
| `dump N` | captures the next N output samples (1..16384, before the dev output gain) and prints them as `[DUMP] @index v v v ...` lines, 32 per line, between `[DUMP] begin` and `[DUMP] end`. For offline spectrum checks |
| `codec regs`, `codec reg R`, `codec reg R V` | the ES8388's registers over I2C (HWV2): all of 0x00..0x34 in rows, one register, or one written (R, V decimal or `0x..`). A read is repeated until two agree (the key scanner shares the bus) |

### Driving the screens (a test without hands)

| Command | Does |
| --- | --- |
| `ev list` | the board's controls by name (`[CMD] ev N NAME`): `PLAY`, `ENC A`, `ENC A SW`, `JOY SW`, `KEY 1.1`, `POT 1` ... |
| `ev tap NAME`, `ev down NAME`, `ev up NAME` | a key or button, as if pushed: through the same path as the real one |
| `ev turn N NAME`, `ev set N NAME` | N detents of an encoder; a knob or a joystick axis at position N (0..1023) |
| `screen` | the frame on the display as `[SCREEN]` lines (palette mode): `tools/board/drive.py` writes it as a PNG |
| `cat PATH` | a file of the card (`system/config/pads.cfg`, up to 4 KB) as `[CAT]` lines |
| `rm PATH` | deletes what a test made: `system/samples/zz*`, anything of `system/songs` (a song's files, then its folder), `song.cfg`, `tempo.cfg` |

`apps/ritual_machine/tools/board/drive.py` runs a list of steps (commands, `sleep S`, `screen FILE.png`) on one open port:

```
python drive.py --port /dev/ttyACM0 "ev tap F4" "sleep 0.3" "screen /tmp/page.png"
```

### The Pads section

| Command | What it does |
|---|---|
| `pad on` / `pad off` | the Pads section / the synth (as the page list's Pads / Synth) |
| `pad fill F N` | catalog file F (see `samples`) on pads A1.. (N pads, default settings) |
| `pad def A1 <words>` | pad A1 as a `pads.cfg` line: `pad def A1 loop 1 xfade 20 file kick` (the file name last) |
| `pad push K` / `pad rel K` | push / release pad K (0..63), as its key |
| `pad stop` | Stop all |
| `pad clock 1` / `pad clock 0` | the clock in the Pads section (Play) |
| `pad mem` | internal RAM and PSRAM free / largest block, the engine's heaps, the pads sounding |
| `pad fx clear`, `pad fx route N`, `pad fx <A\|B\|C> <code> [values]` | the Pads section's FX chains: empty them, set the routing (0 A/B/C, 1 A+B/C, 2 A+B+C, 3 A+C/A+B), append a module to a chain (the codes of the RACK page: DL RV CH EQ CP PH FG TR FL SA ...; values in the module's units, missing = default). Not saved. A pad enters a chain with `pad def A1 bus a ...`. `apps/ritual_machine/tools/board/padsfx_test.py` measures a set of chains |
| `pad rec S`, `pad rec S keep` | records what plays for S seconds (1..60, default 5) into a scratch file `zzrec.smp` (`keep`: it stays, `rm` deletes it), waits, and prints the frames recorded, the frames the card could not take in time and the stream underruns meanwhile. `apps/ritual_machine/tools/board/capture_test.py` runs a set |
| `rec start S [keep]`, `rec stat`, `rec stop` | a take of S seconds into `zzrec.smp` that runs while other commands do (either section): `rec stat` gives the state, the frames, the frames lost, and the most frames that waited for the card out of the ring's size; once the take is done it removes the file unless `keep` |
| `pad verify 1` / `pad verify 0` | the card driver reads every sector it writes back and compares it (slow); prints the sectors compared and those that differed so far |
| `pad edit F OP AMOUNT [AMOUNT2]` | runs one sample processing job (the EDIT page's) on catalog file F: OP is the engine operation number (0 Normalize, 5 Reverse, 8 Stretch, 9 Resample, 10 Pitch, 15 Low-pass, 17 Tonal stretch, 18 Tonal pitch, 19 Paulstretch...), waits for it and prints the time, the PSRAM it borrowed and the stream underruns meanwhile. Writes and deletes `zzedit.smp`. `apps/ritual_machine/tools/board/edit_test.py` runs the set |

`apps/ritual_machine/tools/board/switch_test.py` switches between the synth and the Pads section (`pad off` / `pad on`), plays a note or a pad
after each switch and captures the output (`dump`): `--rounds`, `--pad` (one that has a sample), `--settle` (seconds after a switch;
the first visit to the Pads after a start needs 8 .. 15 s for the samples), `--hold` (seconds into the note). It sends `nosave 1`.

`apps/ritual_machine/tools/board/pads_test.py` uses them: 1 / 4 / 8 pads looping on a short (whole in memory) and a long (streamed) sample, a crossfade, the
heaps before and after the section switch.

### Key LEDs (HWV1)

| Command | Does |
| --- | --- |
| `leds N` | for 5 s only chain LED N (0..35) is lit, in red: to check the chain order |
| `leds all` | for 5 s every LED is lit in dim white |
| `leds off` | stops every transfer to the LED chain and blanks it (to measure the LEDs' effect on the audio) |
| `leds on` | resumes the transfers (the keys show the play feedback again) |

### Power, battery and the card reader (HWV1)

| Command | Does |
| --- | --- |
| `power` | prints the power button (`down` = on, `up` = off), whether a computer is on the USB cable, the battery (the mux's raw count, the millivolts on the pin, the battery voltage computed from them and the percentage; `0 mV -1 %` = no battery seen) and the mux's spare input (channel 0: raw count, `pushed` / `idle`). To check the battery scale against a meter (`HW_BATT_FULL_SCALE_MV` in `framework/boards/esp32/board_pins.h`) and to find out what the spare input is. On the second prototype the switch is read with the battery (mux channel 7): switched off, or with no battery, both read 0; it has no spare input (always `0 idle`) |
| `storage` | saves what waits to be saved, then restarts the board into the USB card reader (its own firmware, `pio run -d apps/ritual_machine -e hwv1_card_reader -t upload` once; on the second prototype `.\upload.ps1 -Env hwv2_card_reader`) whatever the power button says: the serial port goes away and the TF card shows up on the computer as a drive. Back to the synth: hold the joystick pushed for 2 s, or switch the power button off and on. Answers `no card reader firmware` when that firmware was never flashed |
| `diag` | (HWV2) why the screen or the sound did not start: the uptime and the last reset's reason (`power-on`, `software`, `brownout`...), whether the boot animation and the loading screen are over (the sound opens when it ends), the panel's SPI transfers (how many, failed ones, one that never ended) and how many times its setup ran, the codec's start (tries, when, what stopped it) with its DAC power and mute registers read now, and the I2C lines |
| `lcd init`, `lcd reset` | (HWV2) the panel's setup sequence again, run by the display task: `init` without SWRESET (what the boot animation's end sends, for a panel that missed its setup at power-on), `reset` with it (the display goes white until it ends). The panel is blank after it, and the next frame (press a key) is sent whole. A white screen that comes back with it: the panel missed its setup at the start |
| `codec start` | (HWV2) the ES8388's setup again, unmuted if the loading screen is over, then the `diag` codec line |

### The RACK map's layout (UI test)

| Command | Does |
| --- | --- |
| `force` | prints the map's layout numbers (`src/core/nav_force.h`): `[CMD] force rest_out 20 rest 34 ...` |
| `force NAME VALUE` | changes one, live: the map settles again from where it is. Names and ranges: `rest_out` / `rest` / `rest_in` (px between two boxes an audio cable joins, at zoom -1 / 0 / 1, 2..200, 300 for `rest_in`), `gap_out` / `gap` / `gap_in` (px kept between two boxes, 0..40, 60 for `gap_in`), `push` 0..5, `pull` 0..0.2, `strong` 0..1, `weak` 0..1, `mod` 0..4, `cross` 0..2, `damp` 0.1..0.98 (their meaning: `docs/UI.md`, the RACK map). A wrong name or value answers `[CMD] force: no NAME, or out of its range` |
| `force spawn`, `force defaults` | the map laid out from scratch; the firmware's numbers back (and laid out from scratch). Nothing is saved: a restart brings the defaults back |

A page with a slider per number: `C:\.platformio\penv\Scripts\python.exe apps/ritual_machine/tools/force_tune/force_tune.py`, then http://localhost:8766
(snapshots, the set as C text for `k_defaults`, a serial console; `--demo` without a board).

### Popups (UI test)

| Command | Does |
| --- | --- |
| `popup info` | a short note ("SD CARD / Card inserted") that goes after 2 s |
| `popup error` | an ERROR popup with OK; closing it prints `[CMD] popup answer yes` |
| `popup ask` | a Yes / No question (No focused); joystick left / right, push answers: `[CMD] popup answer yes` or `no` |

## What the board prints by itself

| Line | When | Says |
| --- | --- | --- |
| `[AUDIO] render avg ... worst ... budget ... blocks over budget ...` | every second (`HWV1_DEBUG_AUDIO`) | render time per block; a block over budget is a dropout only if the DMA ring runs dry: see the next line |
| `[AUDIO] a graph did not load (N so far): pads: out of memory (fast used/size largest free ..., bulk ...)` | when it happens (every build) | a graph the engine refused: which one (`synth`, `pads`, `pads fx`, `empty`), why, the two heaps and their largest free block. Its section stays silent until the next build |
| `[AUDIO] DMA underruns N in the last second` | every second (`HWV1_DEBUG_AUDIO`) | **the real dropouts**: the I2S DMA ring (6 x 64 frames) ran empty and re-sent old data. Peaky loads (an STFT frame every 128 samples) can be over budget with 0 underruns; each graph rebuild gives about 10 |
| `[SEC] spectral: stft + frame work, analysis, resynthesis` | every second with `ENGINE_PROFILE`, while a Spectral FX slot runs | cycles per block inside SpectralFx (stereo / FX rack) |
| `[PROF] cycles per block (budget ...), total ...: Module=cycles(xinstances) ...` | every second (`ENGINE_PROFILE`) | cost per module type, summed over voices |
| `[OSC]` / `[SEC]` | every second | oscillator engines / reverb and delay stages, in cycles |
| `[MI] cycles per block, summed over voices: Name=cycles ...` | every second (`ENGINE_PROFILE`), while a Mutable Instruments model plays | cost per model |
| `[HEAP] fast heap ... spilled ...` | every second | engine memory; "spilled" = module data that fell into the slower PSRAM |
| `[UI] events ..., slowest step ..., set_params ...` | every second while controls are used (`HWV1_DEBUG_UI`) | UI responsiveness |
| `[SD] ...`, `[SMP] ...` | card events, while streaming | card speed, reads, sampler underruns |
| `[RAM] <step> internal free ..., largest block ...` | boot (`HWV1_DEBUG_AUDIO`) | free internal RAM and its largest block before each start-up step |
| `[BOOT] ...` | boot (`-DBOOT_TRACE`) | when the display, the audio, the application and the loop were ready, and what the start waited for |
| `[SPK] N %, SD pin (GPIO 5) reads ...` | when the speaker level changes | the level set and what the amplifier's enable pin reads |
| `[KBD] TCA8418 not found` | boot | the key matrix controller did not answer on its bus |

## serial_test.py

```
C:/.platformio/penv/Scripts/python.exe apps/ritual_machine/tools/board/serial_test.py [options]
```

| Option | Default | Meaning |
| --- | --- | --- |
| `--cmd "..."` | | send a command first (repeat for several, sent in order, 1.5 s apart) |
| `--chords 1,3,6` | 1,3,6 | one measured phase per chord size, after an idle phase |
| `--idle S` | 4 | seconds measured with nothing held |
| `--hold S` | 6 | seconds measured per chord |
| `--settle S` | 2 | seconds skipped after each change (so note-on costs are **not** in the numbers) |
| `--engines "0,1,4,6;2,3,5,7"` | | measures each engine set: the first four oscillators are switched live, cost per engine and voice is printed |
| `--raw --seconds S` | 10 | just prints what the board sends for S seconds (after the `--cmd`s) |
| `--log file.txt` | | also writes every received line to a file (delete it afterwards, keep the numbers in [CONTINUE.md](../../../CONTINUE.md)) |
| `--port COM8 --baud 115200` | | |

The report ends with a table: notes held, cycles per block, % of the budget, render average / worst, blocks over budget.

## Examples

**Is the board alive, and which firmware does it run?**
```
serial_test.py --cmd ping --raw --seconds 3
```

**Play by hand** (in the monitor):
```
on 60
on 64
off 60
chord 3
release
```

**CPU of the default patch with 1, 3 and 6 notes:**
```
serial_test.py --cmd "patch startup" --chords 1,3,6
```

**How many voices fit: Poly with 4, then 8 voices:**
```
serial_test.py --cmd "patch startup" --cmd "mode poly" --cmd "voices 4" --chords 1,2,4
serial_test.py --cmd "voices 8" --chords 4,8
```

**Mono with glide and legato (then listen):**
```
mode mono 3 1          (100 ms glide, legato on)
on 48
on 55                  (glides up, the envelopes keep running)
off 55                 (back to the held note)
release
```

**Paraphonic: 8 oscillators on 4 voices, then each envelope policy:**
```
serial_test.py --cmd "patch para 8 4" --chords 1,2,4
mode para 1            (Retrig)    then: chord 3
```

**Compare the filter types by cost (4 voices):**
```
serial_test.py --cmd "patch startup" --cmd "mode poly" --cmd "voices 4" --cmd "flt 6" --chords 4 --hold 4
```
Repeat with `flt 1` (LP), `4` (LP24), `7` (Ladr), `8` (ChLP) and compare `Filter` in the modules line. To listen: `chord 3`, then `flt 7`, `flt 8`, ... while it plays.

**Cost of each oscillator engine:**
```
serial_test.py --cmd "patch startup" --engines "0,1,4,6;2,3,5,7" --chords 2
```

**Strings: 16 and 32 voices, naive vs mipmap oscillators, dry:**
```
serial_test.py --cmd "patch strings" --cmd "str fx 0" --cmd "str osc 1" --chords 8,16,32
str osc 0              (naive)    then the same chords again
```

**Sampler: list the card, play file 3 looped, measure card and CPU together:**
```
samples
serial_test.py --cmd "patch sampler 3 2" --chords 1,3,6,8 --hold 6
```
Over budget with no underruns = CPU limit; underruns with no over budget = card limit.

**Note-on cost (dropouts on played notes): notes every 100 ms while reading `[AUDIO]`.** `serial_test.py` skips the settle time, so use the monitor or a small
script that sends `off N` / `on N` in a loop and watches `blocks over budget`. Example result: 0 over budget after the 2026-10-06 fix.

**Spectrum / aliasing check of one note, dry:**
```
patch para 1 1
flt 0                  (no filter)
on 72
dump 8192              (copy the [DUMP] lines into a file, run a DFT offline)
release
```

**Check the LED chain and its effect on the audio:**
```
leds 0                 (the first LED of the chain lights red for 5 s; leds 35 = the last)
leds all
leds off               (measure while playing keys) ... leds on
```

**Back to the normal synth after tests:** `patch startup`. A reset no longer does it: the sound is persistent now, so a test patch is saved 2 s later (`system/config/synth.cfg`) and comes back at the next start; your own sound comes back with Menu > PRESETS > Load if you saved it as a preset first.
