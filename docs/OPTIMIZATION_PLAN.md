# Firmware optimization plan (branch `optimize/firmware`, started 2026-12-26)

Target: HWV2 (GRV-mini), the Ritual Machine's firmware. The method is the skill `.claude/skills/esp32-optimize`: one change per
round, host test, flash, measure, compare. Measured costs and decisions already taken are in
[ADR-035](../framework/docs/DESIGN.md); they are not reopened here.

## Results of the first session (2026-12-26, measured on HWV2)

Startup patch, poly, 4 voices, voice limiter off, same script on both builds (`serial_test.py`, profiling flags on). Budget 174 149 cycles.

| | Original | Now |
|---|---|---|
| Idle | 48.2k (28 %) | 32.5k (19 %) |
| 1 note | 78.8k (45 %) | 59.9k (34 %) |
| 4 notes | 171.4k (98 %) | 143.3k (82 %) |
| Renders over budget, 4 notes | 2688 of 3538 | 1143 of 4140 |
| DMA underruns (real dropouts), 4 notes | 601 | 0 |
| Reverb, per block | ~40k | ~23k |
| Playing Looper, per block | 5.3k | 3.2k |
| Recording | refused every time | works |

With the limiter on (the normal setting) the lower load shows as more voices kept.

**Recording and the card.** The card stalls on writes: up to 0.67 s in eight one-minute takes, 1.04 s once. The ring held 0.37 s; it now holds
1.49 s in the synth section (8 x 60 s, nothing lost), 0.74 s or 0.37 s in the Pads section (mostly nothing lost; 4 streamed pads lost 266 ms in
one run of 20 s, 0 in the others). Folder lists, sample loads and an edit job during a take lost nothing. A take recorded on the card, played
back and compared with the live sound through an audio interface matched piece for piece at a constant offset.

**What the counters said** (`perf_view`, 4 voices): code fetched from flash is under 2 % of almost every module's cycles. The oscillators
are computing (5 % data stalls), the reverb waits on PSRAM (24 %). So moving more code to IRAM is not worth it for this sound.

## What is left

- **Oscillator engines** (84k for 4 voices, the biggest part): fewer partials / modes, which changes the sound: your choice.
- **Reverb tank** in internal RAM needs 49 KB of fast heap; 15 KB is what there is.
- **`app` in PSRAM** grows the fast heap to 28 KB (about 2 % of CPU) but takes 27 KB of PSRAM, which the Pads section and the browser need.
  Tried, reverted.
- **The synth failing to load after a heavy Pads session** (see the root CONTINUE.md).
- Not measured: the Pads section's CPU, FM, Strings, MI models, boot time, the UI's cost to the audio.
- The other phases below stand, except Phase 3 (cache sizes) and Phase 4 (code placement), which the counters make less likely to pay.

## Goals (proposed, to confirm)

1. No DMA underrun on the heaviest sounds in real use (to be named: see Phase 1).
2. Internal RAM with room to spare: it is what blocks most of the CPU work.
3. A screen redraw costs the audio core as little as possible.
4. No change of sound unless chosen (see "Quality trades").

## Baseline from the build, not from the board

Read from the last `hwv2` build on disk (2026-12-26 03:58, 7 minutes before commit `998bc0c`). Nothing was measured on hardware.

| Internal RAM, static | bytes |
|---|---|
| Code in IRAM | 181 191 |
| of which the engine (`sc::`) | 95 807 |
| of which Mutable Instruments | 10 456 |
| of which IDF, Arduino, drivers, app | 66 087 |
| Zeroed data (`.dram0.bss`) | 125 584 |
| Initialised data (`.dram0.data`) | 37 092 |

Largest static data: the UI's `app` 26 608 (the notes say 20 KB: it grew), `s_synth` 19 024, then buffers of 4 KB or less.

Largest code in IRAM: `OscEngines::process` 11.3 K, `FilterBase::process` 8.5 K, `Pads::process` 6.4 K, `OscBase::process` 5.1 K,
`Shaper<Voice>` and `Shaper<Global>` 3.9 K each.

Audio code still in flash, called from IRAM code (found by reading the call targets in the disassembly):

| Caller | Calls into flash |
|---|---|
| `Reverb::process` | **`Reverb::tank`** (3.5 K, twice a tank step) |
| `OscEngines::process` | `prepare` (4.5 K), `init_engine`, `trigger`, and the per-engine block helpers (`str_block`, `pulsar_block`, `terra_block`, `wind`, `gendy`, `bytebeat`, ...) |
| `Pads::process` | `Sampler::process` (10.1 K), `start`, `push` |
| `Engine::render` | `apply`, `set_param`, the sequencers' `advance`, note FX, events |
| `FilterBase`, `Limiter`, `Func`, `Quant`, `Strings` | libm (`expf`, `sinf`, `sqrtf`, `powf`, `floorf`, `expm1f`): how often each runs is not checked |

`Reverb::tank` is declared `inline` but was left out of line. It was not meant to be there. It may explain the Reverb's
unexplained ~1000 extra cycles a block (not verified).

## Phase 0: make measurement work (no optimization yet)

- [ ] `framework/tools/board_serial.py` lowers DTR after opening, so `serial_test.py` hears nothing on Linux. Fix it.
- [ ] Check `tools/perf_view` end to end on Linux (`hwv2_perf`, native port).
- [ ] A repeatable serial command (`patch ...`) for each scenario of Phase 1 that has none.
- [ ] Extend the pinned checksums (`framework/tests/test_exact.cpp`) to each module before it is rewritten.

Host tests today (Linux): library 307, engine 259, UI 536, TechnoGen 33, SynthLab 2950 checks: all pass. **SynthLab Studio does
not link** (`synth_ui_joy_get` is in `ui_input.c`, which the Studio's source list leaves out). Not firmware; fix separately.

## Phase 1: measure the board

Save one `perf_view.py --summary` file per scenario, with cycles, stalls (code or data) and IPC. Budget at 44.1 kHz:
**174 149 cycles per 32-frame block** (the 160 000 in older notes is the 48 kHz figure).

| Scenario | What it tells |
|---|---|
| Idle, synth and Pads | fixed cost |
| Startup patch, 1 / 3 / 6 notes | the reference |
| 2 or 3 sounds you play and find heavy (you name them) | the real target |
| Each oscillator engine, FM, Strings, 2 MI models | per-voice cost |
| Heavy FX chain (reverb, delay, compressor, spectral) | effects |
| Pads: 1 short, 8 short, 8 streamed, sequencer running | sampler and card |
| Any of the above while turning knobs and changing pages | the UI's effect on audio |
| Section switch, patch load, boot | stalls and start time |

Also record `[HEAP]` used / spilled, the fast heap's size at the audio start, and free PSRAM.

## Phase 2: exact fixes (same output, checked by checksum)

- [ ] `Reverb::tank` inline for real (`SC_INLINE`) or in IRAM. First candidate: small, local.
- [ ] One shared copy of `Shaper`'s process for both scopes: up to ~3.9 K of IRAM back. Look for other doubled templates.
- [ ] Any libm call that turns out to run every block or every sample.

## Phase 3: cache size experiment (decides what Phase 4 is worth)

The framework's libraries are built with a **16 KB instruction cache, 32 KB data cache, 32-byte lines**. Changing that means
rebuilding them (`custom_sdkconfig` of the pioarduino platform; not tried in this project). A / B on a throwaway environment:

| Option | Costs | Could give |
|---|---|---|
| Instruction cache 32 KB | 16 KB internal RAM | far fewer code stalls, so less code needs to be in IRAM |
| Data cache 64 KB | 32 KB internal RAM | faster PSRAM access: delays, samples, canvas |
| Trim the IDF's IRAM (FreeRTOS and others into flash) | risk during flash writes | part of the 66 K |

Kept only if the numbers gain more than the RAM it takes.

## Phase 4: internal RAM, then code placement

1. Make room: `app` (26.6 K) and `s_synth` (19 K) reviewed for what can live in PSRAM without the audio core reading it; IRAM
   held by code that rarely runs.
2. Move flash code to IRAM **in the order of measured code stalls**, not of size: likely `Sampler::process`, the engine helpers,
   the sequencers' `advance`, `Engine::apply`, then the effects.
3. After each move, check the boot line `[AUDIO] fast heap` and `[HEAP] spilled`: a gain in code can be lost in data.

## Phase 5: per-module CPU (by Phase 1's numbers)

- Per voice: VoiceOut (1 501 cycles on the board against 513 instructions in the bench), then Vca, Env, NoteIn.
- Engines: additive, modal, ssaw, vowel (fewer steps).
- Pads player and the card at 8 streamed pads.
- Refill `framework/modular/module_costs.h` with `tools/module_bench` (empty since 2026-11-30; QEMU is not installed on this
  Linux machine).

## Phase 6: UI, boot, card (core 0)

- A page costs 9.6 ms and the knob legend 2.9 ms a frame; redraws add 4 to 5 k cycles to the audio core (canvas in PSRAM).
- Boot: the UI was up at 5.1 s with a large samples folder.
- PSRAM free after start (86 KB measured; 47 KB in the synth section).

## Quality trades (only if Phases 2 to 5 are not enough; you decide)

Skip a 0 dB EQ3 band; fewer partials or modes in the heavy engines; a 40 MHz card clock (outside the card's specification).
Each gets its saving measured and its effect on the sound described before you choose.

## Rules for every round

- `pwsh -File test.ps1` before any flash; checksums identical for exact changes.
- You flash, unless you start `/board-session`.
- A round that changes the sound stops for your ears.
- Stop when two rounds in a row move nothing.
- Results go to the app's `CHANGELOG.md`; decisions to ADR-035.

## Before a release (at the end)

Dev flags out (list in the app's `DEVELOPING.md`), `DEV_OUTPUT_GAIN_PCT` decided, `release_hwv2` built and measured once.
