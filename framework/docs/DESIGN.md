# The framework: design document (living)

The library's decisions (the engine, the boards, the repo's split into a library and its apps), with their reasons and the
measurements behind them. Source of truth for decisions; update it every stage. Code: `framework/engine/` (portable C++17, no
AMY / SDL / Arduino includes). Tests: `framework/tests/` (the engine alone) and each app's own (the Ritual Machine's
`tests/engine/` drive the engine through its rack, pads and sequencers), run with `.\test.ps1 [-Matrix]` (the library's alone:
`.\framework\tools\build_engine_tests.ps1 [-Sr 44100 -Block 64]`).

**ADR numbers are shared by the whole repo** (the next one is ADR-073). An app's decisions are in its own `docs/DESIGN.md`;
this index lists them all. Until 2026-11-10 they were all in one file, `ENGINE_DESIGN.md` at the repo's root.

| ADR | Decision | Where |
| --- | --- | --- |
| 001 | Language and boundaries | here |
| 002 | Numeric representation | here |
| 003 | Graph model | here |
| 004 | Sample rate and block size | here |
| 005 | Memory | here |
| 006 | Pitch, exponentials and sine | here |
| 007 | Smoothing | here |
| 008 | Control-time heap | here |
| 009 | Module API | here |
| 010 | All signals are q15 audio-rate blocks | here |
| 011 | Parameters and modulation are cables with depth | here |
| 012 | Live edits keep state by node id | here |
| 013 | Saturation is naive, with an anti-aliasing seam | here |
| 014 | Filter = TPT/ZDF state-variable cascade | here |
| 015 | Oscillators = PolyBLEP / PolyBLAMP | here |
| 016 | FFT = q15 block floating point, N = 512; one STFT framework | here |
| 017 | Two memory classes | here |
| 018 | Effect modules | here |
| 019 | Chorus = fixed Juno-like modes | here |
| 020 | Reverb = Dattorro plate | here |
| 021 | Sample container | here |
| 022 | Streaming = RAM heads + per-voice ring + earliest-deadline-first loader | here |
| 023 | Sampler and Granular modules | here |
| 024 | Threading = SDL / DMA audio thread + lock-free command queue | here |
| 025 | DX7-style FM voice in the engine | here |
| 026 | Rack -> graph mapper, always-on master effects | [the Ritual Machine](../../apps/ritual_machine/docs/DESIGN.md) |
| 027 | AMY removed, new build | here |
| 028 | An oscillator with a target modulates at its own pitch and stays in the chain | [the Ritual Machine](../../apps/ritual_machine/docs/DESIGN.md) |
| 029 | Motion sequencer | here |
| 030 | Sampler in the application | [the Ritual Machine](../../apps/ritual_machine/docs/DESIGN.md) |
| 031 | Envelope curves, hold, start level and the multi-stage Eg | here |
| 032 | Modulation depth in real units | [the Ritual Machine](../../apps/ritual_machine/docs/DESIGN.md) |
| 033 | Oscillator engines | here |
| 034 | Saturation modes, the FX rack and the new effects | here |
| 035 | Running on the ESP32-S3: measurements, rules and the decisions taken | here |
| 036 | Voice modes (Mono / Paraphonic / Poly), capture, cost metadata | here |
| 037 | "Strings", a third synth type with 32 voices for pads and big chords | here |
| 038 | Light filter types, a 32-bit voice bus, the knob glide | here |
| 039 | Mutable Instruments oscillator models (Braids, Plaits) as a module | here |
| 040 | Rack lanes, Sum points and FX modules in the rack | [the Ritual Machine](../../apps/ritual_machine/docs/DESIGN.md) |
| 041 | Two branches + row M, a Para switch, Synth and Pads sections | [the Ritual Machine](../../apps/ritual_machine/docs/DESIGN.md) |
| 042 | The step sequencer plays in the engine, on the machine clock | [the Ritual Machine](../../apps/ritual_machine/docs/DESIGN.md) |
| 043 | The repo is a library and its apps | here |
| 044 | A page list on Shift + Menu, a page jump list on a long Menu press | [the Ritual Machine](../../apps/ritual_machine/docs/DESIGN.md) |
| 045 | LEDs under the pots and encoder A, for the next prototype | [the Ritual Machine](../../apps/ritual_machine/docs/DESIGN.md) |
| 046 | The GUI reorganization, one UX ruleset, built for HWV1 | [the Ritual Machine](../../apps/ritual_machine/docs/DESIGN.md) |
| 047 | The knob resolver, one answer to "what does this pot drive now" | [the Ritual Machine](../../apps/ritual_machine/docs/DESIGN.md) |
| 048 | TechnoGen, a second instrument on the library | [TechnoGen](../../apps/technogen/docs/DESIGN.md) |
| 049 | A modular catalog from SynthLab's parts, a patch editor, exports to SynthLab and the engine | here |
| 050 | One module system in float32, no FPU-less cores, modulation per block (per sample where a module needs it) | here |
| 051 | Hadamard, an 8-line FDN reverb beside the plate | here |
| 052 | The rack map is the only editor; 16 macros on K1..K4; R1..R3 on the focus; key layouts with their layers | [the Ritual Machine](../../apps/ritual_machine/docs/DESIGN.md) |
| 053 | The Input sound type: the board's input through row M, recorded Wet or Dry | [the Ritual Machine](../../apps/ritual_machine/docs/DESIGN.md) |
| 054 | Free routing: the synth's rack becomes a graph of modules and cables; no rows, no AMP | [the Ritual Machine](../../apps/ritual_machine/docs/DESIGN.md) |
| 055 | Each engine its own sound; global macros; keyboard layouts of four pages; a scale and a direction for the keyboard | [the Ritual Machine](../../apps/ritual_machine/docs/DESIGN.md) |
| 056 | The card's import folder: .wav / .mp3 converted on the machine | [the Ritual Machine](../../apps/ritual_machine/docs/DESIGN.md) |
| 057 | The synth sequencer's types: Poly, Euclid, Snake, Chess, Tree, each with its own notes | [the Ritual Machine](../../apps/ritual_machine/docs/DESIGN.md) |
| 060 | The sequencers' navigation and parameters; a sample sequencer in Pads | [the Ritual Machine](../../apps/ritual_machine/docs/DESIGN.md) |
| 061 | The sequencers' pictures; Euclid as an isorhythm | [the Ritual Machine](../../apps/ritual_machine/docs/DESIGN.md) |
| 062 | Bounce, a ball in a box, takes Chess's place | [the Ritual Machine](../../apps/ritual_machine/docs/DESIGN.md) |
| 063 | A screen's settings are behind the rack's cog, in the header | [the Ritual Machine](../../apps/ritual_machine/docs/DESIGN.md) |
| 064 | Sections with their own F keys, and a two-line header | [the Ritual Machine](../../apps/ritual_machine/docs/DESIGN.md) |
| 065 | Quick pages: three a sound, three a kit, on K1..K4 | [the Ritual Machine](../../apps/ritual_machine/docs/DESIGN.md) |
| 066 | Key layouts on encoder A's click, the F keys edited on the device, no jump slots | [the Ritual Machine](../../apps/ritual_machine/docs/DESIGN.md) |
| 067 | The synth section makes samples, the Pads section arranges the song | [the Ritual Machine](../../apps/ritual_machine/docs/DESIGN.md) |
| 068 | Old sample versions are cleaned up by hand, never automatically | [the Ritual Machine](../../apps/ritual_machine/docs/DESIGN.md) |
| 069 | Chords are a step entry, Classic is a sequencer type of its own | [the Ritual Machine](../../apps/ritual_machine/docs/DESIGN.md) |
| 070 | MIDI over the wired IN and OUT first, USB later | [the Ritual Machine](../../apps/ritual_machine/docs/DESIGN.md) |
| 071 | Action menus are pie menus | [the Ritual Machine](../../apps/ritual_machine/docs/DESIGN.md) |
| 072 | Pads play chromatically, and a pattern's hit keeps its pitch | [the Ritual Machine](../../apps/ritual_machine/docs/DESIGN.md) |

## Goals

Dynamic modular synth with audio-rate routing and complex modulation paths, q15 optimised, own DSP
modules (multipole filters, saturation, FX bases, FFT effects, delay, chorus, algorithmic reverb) and a
sampling engine with dynamic pre-caching for slow storage (TF card, PSRAM, flash).
First target ESP32-S3 (FPU present, but not required), desktop simulator is first class.

## Decisions (ADRs)

### ADR-001: Language and boundaries (Accepted)
C++17 core under `framework/engine/`, no exceptions, no RTTI, **no heap allocation after init** (arenas, ADR-005).
The rest of the project is C: the engine is exposed through a small `extern "C"` header. Existing `core/`
stays C and never includes engine C++ headers.
*Why:* templates/constexpr for kernels and tables, deterministic memory; C boundary keeps `core/` portable.
*Rejected:* plain C (no templates, macro soup for kernels), full C++ rewrite of core/ (churn without gain).
*Consequence:* `build.ps1` and PlatformIO need to compile `.cpp` (done when the engine is integrated, stage 7).

### ADR-002: Numeric representation (Accepted)
Audio buffers are **q15** (`int16_t`). Internal state (filters, envelopes, feedback paths, delay
accumulation) is **q31** with `int64_t` products where needed; coefficients with range > 1 use an explicit
Q format through `mulq(a, b, shift)`. Phases are `uint32_t`. Float is allowed at init/control rate and in
tests only. All helpers saturate and round to nearest (`engine/dsp/q.h`).
*Why:* low-frequency filters and long reverb tails are noisy/unstable with 16-bit state; half the RAM of
q31 buffers; fast on LX7 (single-cycle 32x32->64 on S3), still works on FPU-less targets.
*Rejected:* strict q15 state (limit cycles, noise), float/q15 compile-time switch (doubles test matrix).
*Risk:* scaling bugs. Mitigation: every module gets an SNR test against a float64 reference.

### ADR-003: Graph model (Accepted)
The rack is compiled on the UI/control side into a flat **execution plan** (array of steps: module, input
and output buffer ids, parameter block). Buffers are pooled by liveness analysis. Each voice instantiates
the voice sub-graph; FX run once on the summed bus. The plan is swapped atomically at a block boundary.
Feedback is allowed only through an explicit one-block delay. Audio-rate FM/AM/ring modulation are plain
audio connections. Details (port types, modulation matrix) are decided at stage 2.
*Rejected:* shared paraphonic graph (limited per-voice modulation), per-sample interpreter (3-5x slower).

### ADR-004: Sample rate and block size (Accepted)
`ENGINE_SR` (default 48000) and `ENGINE_BLOCK` (default 32, power of two 8..256) are compile-time
constants in `engine/dsp/config.h`. All coefficients and time constants derive from them; nothing may
hardcode 48000 or 32. Tests run in two configurations (48k/32 and 44.1k/64). Control rate = SR / BLOCK.
Mono voices, stereo FX bus.

### ADR-005: Memory (Accepted, implementation in `core/arena.h`)
Bump arenas over caller-provided memory, `mark()/rewind()` to build and discard candidate plans, high-water
mark for the budget table. Allocation failure latches `failed()`; modules must tolerate `nullptr`.

### ADR-006: Pitch, exponentials and sine (Accepted, `dsp/phase.h`, `dsp/tables.*`)
Pitch is `int32` in 1/256 semitone. One shared primitive `exp2_scale(base, x_q16_octaves)`: 256-entry
unsigned Q2.30 table + linear interpolation (measured error below 0.2 cent), used for pitch, cutoff,
envelope times and LFO rates. Sine is a 1024-entry q15 table + linear interpolation (measured error
under 2 LSB, SNR over 80 dB). Tables are generated by `framework/tools/gen_engine_tables.py` and committed (flash, 3 KB).
*Rejected:* polynomial exp2 (more multiplies, harder to verify), 4096-entry tables (16 KB competing with the
ESP32 cache), parabolic sine (-50..-70 dB distortion, audible in FM).

### ADR-007: Smoothing (Accepted, `dsp/smooth.h`)
Both kinds, per parameter type: `Ramp` (linear, exact target after n samples) for gains, mixes, pitch and
anything retargeted once per block; `OnePole` (exponential, snaps when the step rounds to 0) for knobs
without a deadline. Cutoff is ramped in the log (Q16 octave) domain so sweeps sound even.

### ADR-008: Control-time heap (Accepted, `core/heap.*`)
Because module state survives rebuilds, instances live and die at different times, so a bump arena is not
enough. A first-fit heap with coalescing (16-byte aligned, zero-filled) serves plan compilation and module
creation. It is never called from the audio path. `Arena` stays for init-time one-shot allocations.

### ADR-009: Module API (Accepted, `core/module.h`)
Abstract class created with placement-new in the heap; one virtual `process(ctx, ports)` per module per
block. Static `ModuleInfo` (scope, port counts, parameter descriptors) lets the compiler and the UI discover
ports and parameters. Parameters are int32 in module-defined units.
*Rejected:* POD function tables (type-unsafe state), static templates (contradicts the dynamic rack).

### ADR-010: All signals are q15 audio-rate blocks (Accepted; user override of my recommendation)
Audio, control and modulation use the same `q15[kBlock]` buffer, so any output can drive any input.
*My recommendation was two rates (audio + 1 value per block) for CPU.* The risk is the cost of slow
modulators (LFO, envelope, step lane) rendered at full rate per voice, roughly 20-30 % on mod-heavy patches.
*Mitigations planned:* modules keep q31 state internally (only the output block is q15, 1 LSB is 0.0003 octave on
a 10-octave cutoff range, inaudible), and a later "constant block" hint on buffers so consumers can skip
per-sample work. Re-measure on hardware before adding either.

### ADR-011: Parameters and modulation are cables with depth (Accepted, `core/graph.h`, `core/plan.*`)
Every input and every parameter accepts up to `kMaxFanIn` (8) cables, each with a signed q15 depth. A single
unity-depth cable is aliased (no copy); anything else becomes a MIX step. A parameter's `mod[p]` buffer is
the weighted sum, bipolar, full scale = the module's own range, added to the parameter's base value.
Modulating modulators and modulator depth is therefore just another cable. Closing a loop requires a
`delayed` cable (one-block delay, per-voice buffers for voice scope; verified by test).
Execution order per block: global-pre, each active voice, global-post (modules with `reads_bus`).
A voice module cannot feed a global module directly (only through `VoiceOut`), and a voice input cannot read
the voice sum without a delayed cable.

### ADR-012: Live edits keep state by node id (Accepted, `core/engine.*`)
`load()` compiles a new plan off-line and publishes it atomically; `render()` swaps at the next block start.
Instances with the same `(id, type)` are reused (filter memory, delay tails, counters survive); new nodes start
fresh; `gc()` frees retired plans and unreferenced instances. Voices are not cut by a rebuild.
*Not done yet:* 1-block crossfade at the swap (parameter-driven clicks are possible), event queue between the
UI and audio threads (stage 7). Callers must serialise `load/note_*/set_param` against `render` until then.

### ADR-013: Saturation is naive, with an anti-aliasing seam (Accepted; user override of my recommendation)
`Shaper` (tanh table, hard clip, sine fold, bit crush) applies the nonlinearity directly with no
anti-aliasing. *My recommendation was first-order ADAA.* Risk: audible aliasing on bright, hard-driven signals.
The shaper's per-sample core is a pure function of (x, drive), so ADAA or 2x oversampling can be added behind
the same module without changing graphs. Revisit when listening on hardware.

### ADR-014: Filter = TPT/ZDF state-variable cascade (Accepted, `dsp/svf.h`, `Filter` module)
Q28 signal/state (+-8.0 headroom: a saturating state acts as a limiter instead of wrapping), Q31 coefficients
a1..a3 (all below 1), Q29 damping k. g = tan(pi fc/fs) from a 234-entry table; 1/(1+g(g+k)) by a
division-free Newton reciprocal (measured error 1.2 LSB of Q31), so a coefficient update costs about 25
multiplies and runs **per sample only when a cable is connected to the cutoff**, otherwise once per block with
control-rate smoothing of knob moves. 1..4 sections = 12..48 dB/oct with Butterworth Q per section; resonance
multiplies the Q of the last section (up to 16x). LP/BP(normalised, 0 dB at centre)/HP/notch.
Measured: LP response within 0.4 dB of the analytic bilinear Butterworth for 1..4 sections, HP, BP, notch.
Cutoff is a pitch value (MIDI*256), so key tracking is just a cable from NoteIn.

### ADR-015: Oscillators = PolyBLEP / PolyBLAMP (Accepted, `dsp/osc.h`, `Osc` module)
Saw and pulse use PolyBLEP, triangle PolyBLAMP (residual = slope change x (1-|x|)^3 / 6), sine the 1024 table,
noise xorshift. Phase and per-sample increment are uint32, so audio-rate pitch FM (a cable into the `pitch`
parameter) costs one `pitch_to_inc` per sample. Measured alias level vs naive: saw 16 dB lower at 1.2 kHz and
15 dB at 5 kHz, pulse 17 / 13 dB, triangle 13 / 10 dB. FM test: a 1 kHz carrier modulated by 100 Hz matches
Bessel theory (sidebands -8.6 dB, second order -23.3 dB). Pulse keeps its +-1 levels, so it carries a DC offset
of 2*duty-1 (removing it would clip narrow pulses). A wavetable oscillator is a later separate module.

### ADR-016: FFT = q15 block floating point, N = 512; one STFT framework (Accepted; user override of my recommendation)
Radix-2 DIT complex FFT on int16 re/im, a full-block scan before each stage shifts just enough to keep the
butterfly growth inside int16, exponent returned (`true = stored * 2^exp`). *My recommendation was q31 data
and N = 1024 for about 20 dB more SNR.* Measured on the q15/BFP version: 67 dB vs a double DFT on
white-noise-like data, 58 dB on an FFT + IFFT round trip, 61 dB on a quiet (amplitude 300) signal thanks
to the block scaling, STFT identity 71 dB. The risk I flagged (noise floor around -70 dB) is real but
acceptable; revisit if spectral freezes on quiet material sound grainy. `kFftN` and the generated twiddle
tables are tied together by `framework/tools/gen_engine_tables.py` (FFT_N).
`Stft` (`dsp/stft.h`): sine window, hop N/4, overlap-add, mono (Hermitian, callback edits bins 0..N/2) or dual
(second input packed into the imaginary part). Latency is exactly N = 512 samples (measured), 10.7 ms at 48 kHz.
**Limit:** at 96 kHz the 187 Hz bins are too wide for the phase-vocoder effects (freeze, pitch shift); use N = 1024
there (requires regenerating the tables). The tests skip those two checks above 48 kHz.
**Addendum (2026-10-07, measured on the S3; the user chose "own PIE block-float kernel" over ESP-DSP int16 / float).**
The first board measurement showed the C FFT at 205k cycles per transform (fastest run; 300-450k as boot averages
with preemption), so an STFT hop (2 transforms) needed more than a core: SpectralFx / Vocoder could never have run on
the board. Measured candidates (one 512 complex transform, SNR loud / quiet / very quiet noise vs a float DFT):
C BFP 173k (after an exact rewrite: the per-stage scan folded into the butterflies, bit-identical, test
`fft_is_bit_identical_to_the_reference`) 67 / 60 / 37 dB; ESP-DSP int16 PIE 26k 53 / 46 / 47 dB (fixed 1/2 per stage);
ESP-DSP float radix-2 63k 84 / 76 / 53 dB; ESP-DSP float radix-4 needs a power of 4 (512 is not).
**As built:** `dsp/fft_s3.S` = PIE stages after ESP-DSP's structure (credited in THIRD_PARTY_NOTICES.md) with our
block floating point: `SAR = 14 + shift`, q14 twiddles in bit-reversed order (sign -1: +1 mirrors the spectrum), per-lane
vmax / vmin of each stage's outputs choose the next shift; PIE pack (min / max, scale, interleave) and a scalar
bit-reversal unpack. The input is first scaled up to the safe level (exponent may go negative) because the PIE shifts
truncate: without it a quiet frame lost 9 dB. **16.0k cycles per transform (10.9x), 63 / 64 / 63 dB, exponent exact,
round trip 59.6 dB; Stft identity on the board 71.6 dB (host C: 71.4).** `fft_q15` uses it when `SC_FFT_PIE`
(ESP32-S3); every other target keeps the C version (`fft_q15_c`). Frames must be 16-byte aligned for the PIE pack
(the engine heap is; otherwise a scalar pack runs). The Stft overlap-add lost its 64-bit multiply / shift (exact,
checksum-identical). Stft mono with an identity frame: **517 cycles per sample** (9.5 % of a core at 44.1 kHz;
a frame 62.7k = 32k FFTs + 31k window / mirror / overlap-add). Remaining: the window and overlap-add loops and the
bit-reversal unpack (4.7k per transform) are scalar. Risk: PIE assembly is S3-only and checked by the boot bench, not
by the host tests (the host runs the C path).
Later the same day: the window (`pie_vmul_s16`), the overlap-add (`pie_ola_*`, bit-identical) and the phase vocoder's CORDIC
(`pie_cordic`, bit-identical; analysis 39k -> 17k per frame) went to PIE as well: Stft frame 40.4k, 333 cycles per sample.
`ee.vmul.s16` truncates and wraps (measured). SpectralFx is in the FX rack (type Spectral, stereo mode: STFT on the mono sum,
dry per channel). Startup patch + Pitch +7: 66 % of the budget and **0 DMA underruns**; ~190 renders per 4 s exceed the
64-frame budget because a frame lands on every other write, but the 6 x 64 DMA ring absorbs them (`[AUDIO] DMA underruns`).
CORDIC (`dsp/cordic.h`, 16 iterations): phase error 0.0017 deg, magnitude within output rounding.

### ADR-017: Two memory classes (Accepted, `Memory{fast, bulk}` in `core/module.h`)
Modules receive both heaps in `init()`. Delay lines allocate from `bulk` (verified by a test with a separate
heap standing in for PSRAM; the fast heap only holds plan and module objects), STFT frames and phase-vocoder
state from `fast`. Both pointers may alias on the desktop. Sample caches (stage 6) use `bulk` too.

### ADR-018: Effect modules (`modules/fx_modules.*`)
- **Delay** (stereo, global): time in 1/16 ms up to `ENGINE_DELAY_MAX_MS` (default 1000), Hermite reads, damped
  feedback (one-pole in the loop), ping-pong, time cable. Time changes glide with the delay moving at most
  1/4 sample per sample (a +-25 % tape-like pitch swoop, never a click; a 100 -> 400 ms jump takes 1.2 s).
  Echoes measured on the exact sample (4800 / 9600 / 14400 at 100 ms).
- **SpectralFx** (mono): THRU, FREEZE (holds magnitude and phase advance, keeps the tone alive after the input
  stops), GATE (bins below a fraction of the frame peak, plus a lo..hi band), ROBOT (zero phase, buzz at fs / 128),
  WHISPER (random phase), PITCH (phase-vocoder bin remapping). Measured: pitch shifts land within 0.2 % of the
  target, gate lowers a -50 dB noise floor by 40 dB, a 3..8 kHz band keeps 6 kHz and removes 1 kHz by 94 dB.
  Basic phase vocoder: no phase locking, so transients and big shifts are phasey. The mix path has a delayed dry
  signal aligned to the 512-sample latency.
- **Vocoder** (dual STFT): the modulator's band energy (bands of 2..32 bins) scales the carrier's spectrum; both
  inputs go through one FFT. A 1 kHz modulator on white noise puts 58 dB more energy near 1 kHz than at 3 to 8 kHz.
- Budget: the estimate here (80k per hop) was 10x low: the C FFT alone was 2 x 173k per hop. Measured on the S3 with
  the PIE FFT (ADR-016 addendum): the STFT frame engine costs 333 cycles per sample (40.4k per hop). In the FX rack
  (stereo mode), per 64-frame block: Thru ~20k, Freeze ~33k, Pitch ~43k (analysis 8.5k, resynthesis 10.9k). The
  Vocoder is not in the rack (it needs a modulator signal).

### ADR-019: Chorus = fixed Juno-like modes (Accepted; user choice over my multi-voice recommendation)
`Chorus` (stereo): modes OFF, I (0.513 Hz), II (0.863 Hz), I+II (9.75 Hz, shallow). One Hermite-read line per
channel, triangle LFO with opposite phase on L and R, wet band-limited by a 9 kHz one-pole (BBD-like) and added to
the dry signal. Mode changes crossfade depth and gain, no click. Measured by cross-correlating the wet signal with
the dry noise: delay swings 1.56..5.13 ms in mode I (spec 1.54..5.15), mode II period 1.152 s (1.159), mode I+II
3.11..3.59 ms at 0.102 s (0.103); L and R delays always add up to twice the centre (opposite phase).
Not a flanger and not general: that needs a different module (the delay line and LFO are reusable).

### ADR-020: Reverb = Dattorro plate (Accepted; user choice over my FDN recommendation)
Input: pre-delay (bulk heap, up to 200 ms) -> bandwidth low-pass -> 4 allpass diffusers -> figure-8 tank (2 x
[modulated allpass, delay, damping low-pass, decay, allpass, delay]) -> 7 output taps per channel, the published
tap table of Dattorro 1997, every length scaled by fs / 29761. `size` (x0.5..x1.25) glides: the tank delays and
all taps are interpolated per sample and the delay never moves faster than about 1/6 sample per sample.
Lessons recorded in the code: (1) a rounding bias of half an LSB per pass becomes a DC offset in any feedback loop
with unity-gain paths (allpass, low-pass): `lerp15` rounds instead of flooring, each half has a DC blocker in
the loop and the outputs have one too; (2) stepping tap positions once per block jumps by several samples and
clicks. Measured: decay rate 65 / 43 / 16 dB/s for decay 0.30 / 0.50 / 0.79, identical at 32, 44.1, 48 and 96 kHz;
L/R correlation -0.01; high-frequency tail 20 dB lower with dark damping; stable at maximum decay with loud
noise; 88 KB of fast memory + 19 KB bulk at 48 kHz, 0.3 % of real time on the PC.
Known limit: the q15 tank has a rounding floor of about 2 LSB rms (-84 dBFS) in the tail (inaudible; a q31 tank
or dither would remove it).

### ADR-021: Sample container (Accepted, `sampler/smp_format.h`, `framework/tools/wav2smp.py`)
Cooked `.smp`: a 4 KB header (rate, frames, root note, tune, loop points and mode, up to 16 slice starts) then mono
16-bit PCM in 4 KB blocks, so every read is sector aligned and nothing is parsed at run time. `wav2smp.py` takes
8/16/24/32-bit WAV, mixes stereo down, reads the `smpl` loop chunk, writes slices; verified against the C++ parser.
Bandwidth is 96 KB/s per voice at 48 kHz. Not done: stereo samples, ADPCM (the format has a version field for both).

### ADR-022: Streaming = RAM heads + per-voice ring + earliest-deadline-first loader (Accepted, `sampler/*`)
- `StorageDevice` (`sampler/storage.h`): asynchronous `submit` / `poll`, never blocks. `SimStorage` (`framework/host/sim_storage.h`) models a slow serial
  card (latency, bandwidth, periodic stalls) against an explicit clock, so every streaming behaviour is reproducible
  in tests. The ESP32 TF-card / PSRAM / flash drivers implement the same interface (stage 7).
- `SampleBank::load(name, head_ms)`: keeps the first `head_ms` (default 150), a short head for every slice, and a tail
  head (reverse playback starts at the end) in bulk RAM; `head_ms = 0` makes a sample fully resident (granular).
  Notes and slice triggers therefore start in the very first block whatever the card latency (tested with 40 ms).
- Every Sampler voice owns a `Stream`: a ring of `ENGINE_RING_BLOCKS` (12, was 8: addendum 2) blocks = 48 KB in bulk RAM. Audio thread
  and loader share only atomics; each ring slot is tagged `(generation, block)` so a block read for an old note can
  never be played for a new one. The loader walks the playback path (loops, ping-pong, reverse) in half-block steps,
  always includes both loop endpoints when the path wraps, and issues reads for the stream whose first missing
  block is needed soonest (`kQueueDepth` = 2 outstanding).
- Underrun policy: the output holds its last value, decays 1/64 per sample, the timeline keeps running, and on
  recovery crosses over to the live signal in 64 samples: continuous at both ends (measured: largest step 1017 vs 922 for
  a plain sine through four 400 ms card stalls). Every episode increments `SamplerStats::underruns`.
- Measured at 48 kHz: a 3 s sample over a 15 ms / 2 MB/s card plays with SNR 92 dB and 0 underruns (288 KB read);
  4 voices on 4 different 2 s samples over a 1.5 MB/s card, 0 underruns; the same on a 120 KB/s card reports 5.
- Lessons: (1) sampling the read-ahead path once per block missed the block that contains the loop start (3 underruns
  per loop lap) -> half-block steps plus explicit endpoints; (2) reverse start needs a tail head; (3) a start offset
  or a retrigger beyond the RAM head needs data the card cannot deliver in time, which is physics, not a bug.

### ADR-023: Sampler and Granular modules (Accepted, `modules/sampler_modules.*`)
`Sampler` (voice): pitch CV like the oscillator (or fixed-speed playback for drums), Hermite or linear resampling in
Q32 positions, loops (file default / off / forward / ping-pong), reverse, start offset, slices (start at slice n, stop
at the next one), instruments with key/velocity zones (zone sample, root, tune, gain), pitch FM. `Granular` (voice or
global): up to 16 grains from a resident sample with position, speed (0 = freeze, negative = backwards), size, density,
pitch, jitter, Hann windows, randomised onsets. *Randomised onsets are essential:* a regular grain train is a comb
filter that turned a 440 Hz tone into the 7th harmonic of the 60 grains/s rate (420 Hz).

### ADR-024: Threading = SDL / DMA audio thread + lock-free command queue (Accepted, `core/command_queue.h`, `core/engine.*`)
`Engine::render()` runs on the audio thread (SDL callback on the desktop, a task pinned to core 1 on the ESP32). Every
control call that touches sounding state (`note_on`, `note_off`, `all_notes_off`, `set_param`, `set_blob`) only posts a
fixed-size command into an SPSC ring (512 slots, `false` when full); `render()` drains it at the start of each block.
`load()` compiles a plan on the control thread and publishes it with one atomic pointer. `render()` switches at the next
block start and, at that moment, applies the new parameter values of the module instances the two plans share, so a
rebuild never changes a module mid-block. Plans the audio thread has finished with go onto a lock-free stack that `gc()`
empties; `gc()` reads the two live plans under a seqlock (the audio thread bumps a counter around the switch) and backs
off when it overlaps. A stress test runs 2.5 s of continuous rendering against about 195k rebuilds and 290k commands:
no crash, no leak (heap back to 0 after shutdown). Two bugs it found and fixed: retired plans were dropped when more
than four accumulated between `gc()` calls; and the first design let `gc()` free instances in the window between the
audio thread taking the pending plan and publishing it.
Note: commands are applied at the next block, so a note-on and note-off posted in the same block never open the gate.

**Addendum (2026-12-12): notes on the audio thread.** A plugin's notes come with its audio, on the audio thread, and the ring has one
producer (the control thread). `play_note_on`, `play_note_off` and `play_all_off` are called there, between two `render()` calls: they
take what was posted first (the waiting plan, the commands), then act on the voices at once. No second queue, no memory, and a note
played after a graph or a voice mode was posted stands. The boards call none of them. The same-block rule above holds for them too.

**Addendum (2026-12-12): the clock of a host.** A DAW gives a tempo and a place in the song with each block, and the place jumps (a loop, a
click in the timeline). `play_clock` sets both, on the audio thread, before every block. The step sequencers cannot follow it: they count
from where they started, and after a jump would wait for the next bar or play all the steps in between. A plugin does not need them (the
DAW sequences), only what follows them, the motion sequencer. So its place is computed from the clock alone (`seq_pos_at`: 16 steps of a 16th
from beat 0) with the arithmetic `StepSeq::run` uses, and a song started at beat 0 gives the samples the board gives.

### ADR-025: DX7-style FM voice in the engine (Accepted, `modules/dx7_voice.*`, `platform/engine/dx7_convert.*`)
Replacing AMY removed the only FM implementation, so the engine got its own: one module per voice, the MSFA algorithm
wiring (32 tables, copied from AMY's `algorithms.c`), operator output `amp*sin(2 pi(phase + modulation + feedback))` with
modulation in cycles, feedback from the averaged raw sine, carriers x 1/4 x velocity, envelopes linear in the DX7 level
domain (2^((L-99)/8) amplitude, stepped once per block, interpolated across it). The whole patch travels as a blob
(`Engine::set_blob`) built by `dx7_convert` from the editable `dx7_patch_t`. Measured: first and second sideband of a
two-operator pair at -4.8 / -16.5 dB (Bessel theory -4.8 / -16.5), feedback 1 puts the second harmonic at -3 dB (0 -> -86 dB),
envelope law within 0.1 dB, all 32 algorithms sound, all 128 factory patches play. The per-patch loudness trim table
(`platform/engine/fm_patch_gain.h`) is regenerated by the test (`DX7_GAIN_OUT=...`); it is within 20 % of the old AMY
table in shape, which confirms the voice reproduces AMY's relative loudness.
Differences from the AMY-based version: no AMY extra shaping of rising envelope segments, no factory LFO / pitch EG /
velocity sensitivity (as before); the envelope runs at block rate (coarse at block sizes of 256 and above).

### ADR-027: AMY removed, new build (Accepted)
`lib/amy` and `apps/ritual_machine/src/platform/amy` are no longer used (AMY is only read by `apps/ritual_machine/tools/gen/gen_dx7.py`, to regenerate the DX7 tables).
`build.ps1` compiles every file to its own object in `build/obj` with dependency tracking and 16 parallel jobs: a clean
build takes about 5 s (was 35 s), a one-file change 1.5 s. The engine is C++17 (`g++ -fno-exceptions -fno-rtti`), the
rest C; `-Clean` forces a full rebuild.

### ADR-029: Motion sequencer (Accepted, `modules/motion_seq.*`, `core/rack.*`, `core/synth_ui.c`; user choices: engine clock, per-lane polarity, pool of 2)
A global-scope engine module `MotionSeq` with 4 outputs (lane 1..4) feeding voice-scope parameters as ordinary cables
(a global module may feed a voice module, not the reverse). Lane data (16 values 0..100, an active bit per step, STEP /
LINEAR, bipolar / unipolar) travels as one `MotionBlob` with `set_blob`; target, depth and the rest stay in `rack_t`
(`ms_pattern_t ms[2]`, the MS slot's `v[0]` is its pool index; a third MS cannot be inserted).
- **Clock (superseded by ADR-042, 2026-10-11: the module follows the engine's step sequencer, `ProcessCtx::seq`, and has no clock
  and no parameters of its own).** As first built: the module counts frames from a restart point using the *same integer-ms rules as
  `seq.c`* (step = 15000 / bpm ms, swing lengthens even steps / shortens odd ones, step start times accumulate in ms and are
  then converted to frames), so it cannot drift against the note sequencer. `engine_synth_set_clock(bpm, steps, swing,
  running)` (called every UI step, sends only changes) and `engine_synth_motion_restart()` (called when the note sequencer
  starts a run, `seq.fresh`) feed it; the clock is re-sent after every rebuild. Risk: a second copy of the timing rule; if
  `seq.c` changes its swing / step arithmetic, `motion_seq.cpp::schedule()` must follow (a test compares the two for
  3 swings x 3 step counts x 4 tempi). Changing steps / BPM while running changes the phase (no attempt to keep it).
- **Lane rule** (the spec): between *active* steps; STEP holds the previous active step, LINEAR interpolates to the next
  (distances modulo the step count, wrapping); one active step = constant; none (in the first `steps` steps) = the lane
  outputs 0. Steps >= the pattern length are ignored. Output ramps linearly inside a block between the values at its start
  and end (no clicks, 1 block of smear on a hard step).
- **Stopped sequencer = the lanes output 0** (neutral). Bipolar maps 0..100 to -1..+1, unipolar to 0..+1.
- **Targets** are (module, parameter) pairs the mapper realises (`rack_ms_target_ok`: OC Pit / Lvl / PW, FL Cut, SA Drv);
  one `Tgt` row cycles through them. Depth per unit is the ENV table of the mapper.
- **UI**: `MOTION n` page (bars per step for the selected lane, playhead, rows Lane / Step / Val / On) and `MS n LANE`
  (rows Lane / Tgt / Mode / Pol / Dpth next to the lane's curve). Rack view draws a link per lane.

### ADR-031: Envelope curves, hold, start level and the multi-stage Eg (Accepted, `dsp/curve.h`, `modules/synth_modules.cpp`; user choice: both)
Every `Env` segment now has an exact length and a curve (tension): `s(p) = (1 - e^{-kp}) / (1 - e^{-k})`, `k = 8 c`, c in -1..+1 (0 = line,
+ = fast start / slow end like an analog capacitor, - = slow start / fast end). The shape is a 128-interval q15 table built at control time and
read with one interpolation, so a curve costs nothing at run time. New parameters: `hold`, `start` (level the attack starts from) and
`a_curve / d_curve / r_curve`; defaults (55 / 60 / 60 %) are close to the old one-pole feel, but the old asymptotic segments are gone: the attack
reaches 1.0 at its time, the release reaches 0 at its time (tests changed accordingly). The rack shows curves on EN, FL (filter envelope) and the
AMP ENV (new `... CRV` pages). `Eg` is a four-breakpoint envelope (time, level, curve each; time 0 = unused; `sustain` = points played before
holding; own release + curve; `oneshot` ignores the gate so a kick's pitch / amp shape always plays out); rack module `EG` (pages `EG n` editing
the selected point and `EG n REL`). Risks: Env times are now fixed-length (a very short note releases from wherever it is over the full
`release` time); the Eg has only 4 points.

### ADR-033: Oscillator engines (Accepted, `modules/osc_engines.*`; user request, inspired by the Plaits idea of macro oscillators)
`OscEngines` (voice scope, type id 60): Karplus-Strong string, modal resonator (harmonic -> bell material), 2-operator FM (stepped ratios), wavefolder,
7-voice supersaw, formant vowel, 12-harmonic additive and "dust" (random impulses ringing a pitched resonator). Every engine has the same three
controls: pitch, timbre, morph (named by effect, see the table in the header); in 1 is the gate that strikes the string / modes. In the rack the
OC `Wav` list continues with the engines (value >= `OC_FIRST_ENGINE`): PW is shown as `Timb`, a `Mrph` row appears, and timbre / morph are
modulation targets (an engine has four: Pit Lvl Timb Mrph). The mapper builds `T_OSCX` instead of `T_OSC` for them, so changing the wave class is a
rebuild. Costs: KS 4 KB per voice; aliasing is naive like the shaper (ADR-013); the preview in the graph box is a sketch, not the signal.

### ADR-034: Saturation modes, the FX rack and the new effects (Accepted, `modules/fx2_modules.*`, `core/fxrack.*`; user choices: all families, flexible rack of 4)
- **Shaper** modes (also SA in the rack): Tanh, Clip, Fold, **Lofi** (no curve), **Tube** (biased tanh, even harmonics), **Tape** (tanh + gentle high
  cut), **Diode** (asymmetric), **Cheb** (T3 + T5), **Rect** (full-wave: octave up); asymmetric ones through a DC blocker. After every mode a lo-fi
  stage: a fractional sample-and-hold (`rate`) then bit reduction (`bits`), then the output gain (`out`, on the wet signal). (2026-12-01: Crush and
  Decim had been one code path, both at once; they became Lofi with these two values.)
- **Effects** (global, stereo): Phaser (2..8 all-pass stages), Flanger, Tremolo / Auto-pan, Compressor (linked peak detector, log-domain gain, makeup, parallel
  mix), 3-band EQ (RBJ shelves + peak; biquads with Q32 coefficients and a 12-bit-extended feedback: rounding the output inside the loop destroyed the low
  shelf at 96 kHz), Ring modulator / frequency shifter (Niemitalo all-pass Hilbert pair), **Convolver** (direct form, up to 512 taps, 8 built-in
  impulse responses generated from filter models: 1x12, 4x12, bright, dark cabinets, acoustic body, violin body, drum shell, telephone; a custom IR can be
  loaded in chunks of 120 taps with `set_blob`), and **Comb** (voice scope tuned resonator following the key, optional second comb at an interval; rack
  module `RS`).
- **FX rack** (menu tab FX RACK, replaces the CHORUS+DELAY and REVERB tabs): four master slots in series, each any of Drive, Chorus, Phaser, Flanger,
  Trem/Pan, Comp, EQ, Shift, Delay, Reverb, Cab (or empty), four parameters per type (`fxr_*` descriptor table: ints in screen units). Changing a slot's
  type rebuilds the master chain, parameters are live messages. Master nodes are `RN_FX + 2 * slot`. `kMaxNodes` 48, `kMaxEdges` 160, `Registry::kMax` 128.
  Defaults: chorus (off), delay (dry), reverb (dry), empty (audibly neutral like before).
- Risks: the convolver costs `taps x 2` MACs per sample (a 256-tap cab is about 25 MMAC/s: measure on the S3); the compressor and the shifter are not
  measured against a reference beyond the tests; IRs from the card are possible through the chunk API but not wired to the library yet.
- **Convolver on the S3 (2026-10-09, user request: "unusable from the start, make it run at 128")**. Measured before: 25 cycles per tap per frame
  (a wrap mask, two 16-bit multiplies and two 64-bit adds per tap, 23 instructions): 64 taps 52k, 128 taps 100k (57 %), 256 taps ~195k cycles per
  32-frame block (112 %, 400-570 DMA underruns per second). The IR was also regenerated in **double** on the audio thread (soft float on the S3, 4 KB
  of stack) on every IR / Length change. Exact rework (user choice "PIE kernel + IR off the audio thread"): linear history written at an advancing
  position (moved once per kRun / frames blocks: a move per block cost ~30k cycles with the buffers in PSRAM), taps reversed in 8 shifted copies so
  every 128-bit load is aligned, the dot products in `pie_conv2_s16` (`fft_s3.S`, `ee.vmulas.s16.accx`, 40-bit exact; serial `pieconv`: 0 of 768
  sums differ from C, 161 cycles for 128 taps x 2 channels) and the same layout in C on the host (`convolver_is_bit_identical_to_a_direct_convolution`).
  The IR is computed by engine_synth on the control thread (`conv_builtin_ir`) only when IR / Length change, sent as `ConvBlob` chunks; the module
  switches IR and length together on the last chunk (rebuilding its 8 copies, ~10k cycles estimated, not measured). Measured after (cycles per block):
  **64 taps 7.9k, 128 taps 10.0k, 256 taps 14.2k, 512 taps 22.3k**, 0 underruns; about 5.8k fixed + 32 per tap. Memory: ~14 KB per Convolver (was
  5 KB), in the fast heap, which is in PSRAM on the board at the moment (see CONTINUE.md, internal RAM).

### ADR-022 addendum: ring slots are chosen by the loader, the overview lives in the header (Accepted; found on the board)

- **Bug:** a block always sat in ring slot `block % 8`. A loop's end blocks (e - 2 .. e) and start blocks (s - 1 .. s + 3) are both wanted around the wrap, and when they share residues mod 8 the loop start could not be prefetched: every lap
  dropped out (a hold-and-decay underrun at the loop point). The demo pad (28800..96000 = blocks 14..46) is such a loop; the existing loop test happened to avoid it.
  Test `a_long_loop_wraps_without_underruns_wherever_its_blocks_fall_in_the_ring` (four alignments, 3 laps, values checked at both wraps) failed with an underrun per lap and passes now.
- **Fix:** the loader puts a block in any slot that is not in flight and does not hold a still-wanted block (empty and stale ones first); the audio thread finds a block by scanning the 8 slot tags (a handful of atomic loads once per block, only when the
  cached block runs out). The set of wanted blocks (<= 8) is unchanged, so the ring size is too. Cost: none measurable on the host.
- **`.smp` header:** bytes 100..163 now hold the 64-bucket amplitude overview the sample list draws. Old files have zeros there and are still read (the reader computes the overview: 64 card reads per file at scan time on the board, so re-cook them).
- **Loader API:** `engine_synth_io_pump()` returns whether reads are still in flight; the I/O task keeps going (up to 8 rounds) instead of sleeping a tick after every pair of reads. `engine_synth_sampler_stats()` exposes the underrun and block-read counters.

### ADR-022 addendum 2: high pitch, starved voices and the 64-bit atomics (Accepted; measured on the board 2026-10-05/06)

- **Symptom:** high sampler notes stuttered the whole synth. The stream speed is proportional to pitch (one voice at 8x its root reads ~700 KB/s at 44.1 kHz), the card
  (SL32G, SPI) gave ~640 KB/s, and a starved voice cost ~20x its CPU: **182k cycles per block for one voice** (budget 174k).
- **Cause:** a 64-bit `std::atomic` load is a locked libatomic call on the ESP32-S3. The Sampler's `fetch()` searched the ring tags on every miss, 4 times per sample (Hermite);
  the loader's `issue_streams()` re-read every slot tag for every wanted block of every stream (thousands per issued read with 6 voices, on the card task's core).
- **Fixes (all exact; output checksums identical with `SC_SAMPLER_NO_FAST`):** (1) `miss_blk_`: a missing ring block is searched once per `process()` call (C7: 182k -> 27.7k cycles,
  0 blocks over budget); (2) `issue_streams()` reads each stream's tags once per pass (3 voices at C5..G5: 487 -> 633 KB/s, underruns ~150 -> 0 per 2 s);
  (3) `starved_block()`: a block whose playhead stays inside a missing ring block outputs the held-value decay directly (6 starved voices: render 1444 -> 966 us, blocks over budget 325 -> 7);
  (4) `ENGINE_RING_BLOCKS` 8 -> 12 (48 KB of bulk RAM per stream, 7 blocks ahead): at 8x a block lasts 5.3 ms and a slow card read 22 ms, 3 blocks ahead underran.
- **Rule:** never read a 64-bit atomic in a per-sample or per-candidate loop on the S3; copy it once.
- **Limit left:** the card. At 25 MHz (in spec: this card has no high-speed mode, CMD6 group 1 = 8001) one voice plays clean to 8x, and the voices' speeds add up to ~600-650 KB/s
  (e.g. 3 notes at C5..G5 of a C4 sample). A 4 KB read takes 4.0 ms raw, ~6 ms in practice with several voices (the card's own latency spikes, 5-9 ms). Options (user decision, see CONTINUE.md).

### ADR-035: Running on the ESP32-S3: measurements, rules and the decisions taken (Accepted; measured on the first prototype; the user took every quality trade)

First hardware runs (board "HWV1", see BOARDS.md). Budget: **160000 cycles per 32-frame block** (240 MHz, 48 kHz). The default patch started at 1 voice with reverb and delay;
after the work below the 4-engine startup patch (`rack_init_startup`: Karplus, Modal, Supersaw, Additive into one filter, delay 1000 ms / 40 %, reverb 40 %) runs 4 voices inside the budget. How the work was
done (measure on the board with `apps/ritual_machine/tools/board/serial_test.py`, then change, then re-measure) is the skill `.claude/skills/esp32-optimize`.

**What this core costs** (cycles, measured by `DEV_BENCH`, in-order single-issue, 240 MHz):

| Operation | Cycles | | Operation | Cycles |
|---|---|---|---|---|
| int32 multiply + shift | 3 | | float add | 4 |
| int32 x int32 -> int64 >> 16 | 13 | | float multiply-add (dependent chain) | 6 |
| int64 x int64 >> 16 | 24 | | int -> float / float -> int | 4 / 8 |
| high-word multiply `mulh()` | 5 | | **float divide** | **68-72** |
| table read, internal RAM | 5 | | **float <-> int bit cast (memcpy)** | **62** |
| table read, flash, cache miss | ~120 | | 64-bit divide | library call, 100+ |
| Hermite 4-point read (RAM / PSRAM) | 64 / 70 | | linear read (RAM / PSRAM) | 18 / 20 |
| SVF tick, fixed point with saturation | 202 | | SVF tick, float32 (FPU) | 25 |
| 2-section filter sample, integer coefficients + convert / float batch | 322 / 342 | | `pitch_to_inc` / `svf_g` / `svf_coef` | 21 / 14 / 54 |

Rules that follow (each one cost a wrong turn to learn): the FPU wins on a **chain of multiply-adds on state** and loses on conversions, division, bit tricks and indexed memory access; dependency latency
(4-6 cycles per float op) dominates short loops; 64-bit arithmetic in the audio path is expensive (use int32 and `mulh`); cycles are about the instruction count on this core, so read the disassembly when numbers do not add up.

**Decisions and mechanisms:**

1. **Compiler**: the Arduino framework puts `-Os` after the project's `-O2`; `build_src_flags = -O2 -fno-stack-protector` fixes the engine's inlining. `SC_HOT` (= `IRAM_ATTR`) marks every module `process()`
   (flash code runs through a 16 KB cache shared with the display core); `SC_TABLE` (= `DRAM_ATTR`) keeps the lookup tables in internal RAM.
2. **Float exception to guideline 2** (user decision): the filter tick (`svf_tick_f`) and the vowel / dust filters use float32 on the FPU (202 -> 25 cycles). Coefficients stay integer (`svf_coef`), converted by `svf_to_float`.
   When the cutoff modulation is a straight line over the block (checked at 3 points, tolerance 6/256 semitone) the coefficients are computed at both ends of the block and interpolated per sample (no stepping);
   anything else (audio-rate FM of the cutoff, sample and hold) keeps the exact per-sample computation. `ENGINE_FILTER_EXACT=1` forces exact. 11.4k -> 4.4k cycles per voice.
   Under that fast modulation the `fm_q` value (`FLT_FM_Q`, a quality trade the user picks per filter, 2026-11-20) computes the coefficients at every 2nd or 4th sample only, exact there and interpolated
   linearly in between (an interpolated set is still a contraction: stable at any modulation). QEMU, 2 sections under a 1.5 kHz FM: exact 10.1k, every 2 6.6k (-34 %), every 4 4.9k (-52 %) instructions a block.
   Then four sets per divide (`svf_a1_batch4`, the sections' batch inversion carried across four samples: 1 / (P0 P1 P2 P3) once, each 1 / P_j by
   multiplies; a float divide is 68 cycles, a multiply 6): exact 7.1k (-29 %), every 2 5.7k, every 4 4.4k. Not bit for bit (float rounding: coefficients
   within 4.8e-7, the output -118 dB from one divide per set; the Filter pin re-taken). The section count a template parameter and the routine out of
   line, one copy per count (`svf_fm_sets4`): a run-time count left the values on the stack and cost more than the divides it saved, and inlined into
   each caller the 24 copies overflowed the internal RAM. (SIMD does not apply: the S3's vector unit multiplies 8 / 16-bit integers only.)
   What it costs: nothing heard for a slow FM (220 Hz over 2 octaves: -59 / -46 dB from exact); a fast, deep one loses its brightest sidebands and some level (1.3 kHz over 4 octaves, resonant: -14 / -5 dB).
3. **Bypass of idle effects**: Chorus mode off, Delay mix 0 and Reverb mix 0 copy the input (state cleared once on entering bypass). -40k cycles at idle.
4. **Delay-line primitives**: `lerp15` uses a 15-bit fraction (the 16-bit one overflowed int32 when neighbours differed by more than 32768); `read_lerp` / `read_hermite` have a one-wrap-check fast path; the one-pole low-pass,
   `mul31` and the DC blocker use `mulh` (`mul31` now floors); `mul15n` skips the saturation when the gain is below 1.
5. **Reverb** (user choices): `ENGINE_REVERB_HALF=1` runs the Dattorro tank at 24 kHz (half-band FIR -1 9 16 9 -1 / 32 down, cubic midpoint up; delays defined in seconds so decay and size are unchanged; combined response about
   -3 dB at 8 kHz, -6 dB at 10 kHz, -12 dB at 12 kHz): 38k -> 20.5k cycles and 91 -> 49 KB of internal RAM. `ENGINE_FX_MONO=1` computes one channel in the delay (one line, half the cost, -192 KB PSRAM) and the left taps only in the
   reverb. Both are build flags, on in the prototype's `platformio.ini`; the stereo-specific delay tests fail with MONO on by design.
   Since 2026-11-20 the reverb's two are also values of the module, picked per reverb (the rack's cog: Qual, Out): `quality` 1 runs the tank at half the build's rate (a second half-band stage each way, the
   lines still sized for the full one: no reallocation; QEMU 17.5k -> 9.3k instructions a block, the decay and the level kept, the band above about 5 kHz lost at 12 kHz), `stereo` 1 adds the right side's taps
   (+19 %). Their default is the build's rate and ENGINE_FX_MONO; a change of either clears the tank. With only the build flags, ENGINE_FX_MONO now means the delay and the reverb's default.
6. **Memory** (internal RAM for the engine is the "fast heap", about 106 KB then; 73.7 KB since item 10): when it is full, allocations **spill** to PSRAM (`Heap::set_spill`) and everything touching them gets slower (a mixer went from 88 to ~20 cycles per sample once
   the oscillators stopped taking the space). Oscillator engine tables are shared (`Tabs`), the Karplus string buffers (4 KB x 32 instances) live in the bulk heap, the command ring is 128 entries. `[HEAP]` reports used / spilled bytes.
7. **Oscillator engines**: the per-block setup is cached on (engine, pitch step, timbre, morph); a **fast path** runs a tight loop per engine when the pitch is steady and the gate does not change inside the block (the loop around the
   engines was about 50 cycles per sample); modal modes are decaying phasors with the rotation normalised to unit length (exact decay time, tested); additive uses the Chebyshev recurrence (everything outside the 12 harmonics is -72 dB);
   the supersaw has 5 saws (the outer spread kept at +-4.5 %, side level x 6/4); Mix4 skips zero-gain inputs. Per oscillator and voice, cycles per sample, before -> after the engine work: add 509 -> 263, modal 503 -> 229, ssaw 348 -> 237, vowel 240 -> 217, karp 131 -> 117 (string buffer now in PSRAM), fm2 134, fold 115 -> 117, dust 142 -> 141.
8. **A knob must never change the graph's shape.** Adding or removing a node or cable, or making a cable exactly unity (a unity cable is wired straight through, with no gain stage), is a full `Engine::load` = an audio stall of 85-250 ms. Cable
   depth is now a live command (`Engine::set_edge_depth`, `Cmd::SetDepth`); modulation cables are capped at 32766; the filter's own envelope node always exists (amount 0 = gain 0). Test: `changing_a_modulation_depth_does_not_rebuild_the_graph`.
9. **Dev tooling** (all removable, see the flag list in apps/ritual_machine/docs/DEVELOPING.md): `[AUDIO]` render time and graph build count, `[PROF]` per module, `[SEC]` stage timers in Reverb / Delay, `[OSC]` per engine, `[HEAP]`, `[BENCH]`, and a serial command channel
   (`DEV_SERIAL_CMD`: `on`, `off`, `chord K`, `eng a b c d`, `release`) driven by `apps/ritual_machine/tools/board/serial_test.py`.

10. **The fast heap back in internal RAM, the Pads player's fixed cost** (2026-10-28; exact changes, measured on the board with the measuring build at 44.1 kHz; branch `perf-pads`). The fast heap had fallen
   whole into PSRAM (largest internal block 31.7 KB at the audio start, below the 64 KB minimum + 16 KB margin). Static internal RAM 223852 -> 155412 bytes: no static probe instance per module type
   (`module_type_of`, -20 KB), the command ring's slots from the bulk heap (-34 KB; a copy moves the header and `size` payload bytes only), the two `RackGraph` copies of the Ritual Machine in the bulk heap
   (-13 KB). Largest block at the audio start 31.7 -> 94.2 KB: **fast heap 73.7 KB internal** (77.8 KB before the 4 KB of IRAM below). A section switch (synth <-> Pads) now frees the old graph before the new one is
   built (`free_old_graph`: an empty graph, the audio thread takes it, `gc`), else the new graph spilled whole. The Pads player: the 64-pad scans of every block replaced by bit masks (waiting pads, published
   positions), a steady-gain mix path (bit-identical: checksum test with / without `SC_PADS_NO_FAST`), and `Pads::process` in IRAM (3.5 KB; `Sampler::process`, 10 KB, stays in flash: in IRAM it would take
   the fast heap under its minimum). Cycles per block, the user's sounds (Pads FX chains Reverb + Delay + Compressor), baseline -> now:

   | case | baseline | now |
   |---|---|---|
   | Pads module, 1 pad / 8 short / 8 streamed | 8.9k / 49.7k / 71.3k | 1.7k / 32.4k / 53.1k |
   | Pads section total, 1 short / 8 short / 8 streamed | 62.7k / 102.3k / 125.7k | 49.6k / 80.4k / 101.7k |
   | blocks over budget, 8 streamed (3450 blocks) | 458 | 15 |
   | Reverb (in the Pads FX chain) | 25.0k | 20.7k |
   | synth idle, the user's patch | 46.7k | 42.7k |

   The Pads player with no pad playing: ~7-8k (stage timers `[SEC] pads`) -> ~1.3k. DMA underruns: 0 everywhere, before and after; the card underruns of 8 streamed pads are the card's limit (unchanged).

Risks accepted: float and fixed point now coexist in the filter (two representations to keep consistent); the supersaw is thinner than the 7-saw version; the half-rate reverb is darker in the top octave; mono FX lose stereo width;
the interpolated filter coefficients are a (tested, small) approximation for fast but smooth modulation. Items not yet done are listed in CONTINUE.md ("Next performance steps").

### ADR-036: Voice modes (Mono / Paraphonic / Poly), capture, cost metadata (Accepted, staged; user choices of 2026-10, stage 1 in progress)

**Why.** The GENERAL tab's "Voices" was cosmetic: `Engine::init` allocated 8 copies of every voice module and nothing applied `cfg.voices`. A patch could not trade voices for budget, and a polyphonic modular patch costs 24k cycles per voice (ADR-035), so 4 voices is its ceiling.
The user wants a modular engine whose budget is knowable (a DSP "point" system later), a usable synth with less patching, and a way to get polyphonic sounds out of a rich patch.

**Decisions taken by the user** (options and their trade-offs were offered; recorded, not to be re-litigated):
1. **Three modular modes.** *Mono* (one real voice, the whole budget for one patch), *Paraphonic* (several voices share one filter and its envelope) and the existing *Poly* kept as a legacy third mode (N real voices, copy of every module per voice). Nothing is removed.
2. **"Internal resampling" means capture, not real-time polyphony.** The audio of a (mono or paraphonic) modular patch can be recorded into a sample that the Sampler module then plays, chops, loops and pitches in another part of the workflow. (Rejected: pitched real-time playback of the patch's own output; a half-rate voice.) Polyphony of a captured sound comes from the Sampler.
3. **Paraphonic structure.** A rack is split at its first filter: the modules before it (several oscillators, saturations, audio-rate FM / modulation between them) run per voice; the filter, its envelope and everything after it (post-filter chain: saturation, VCA, ...) run once for all voices. The envelope behaviour is selectable: first-key retrigger (legato gate for added keys), retrigger on every key, or a per-voice amp envelope in front of the shared filter.
4. **DSP budget.** This round only adds *cost metadata* (a cost model per module type, calibrated from the board's `[PROF]` numbers, and a host/board check). The points meter and the refuse/warn logic in the RACK tab come later.
5. **The voice mode is part of the synth type** (user, after hearing stage 1 on the board): GENERAL's Type lists *Modular*, *Mod Mono*, *FM*, *FM Mono*; there is no separate Mode row. The Mono types (rack or DX7) have Glide and Legato; the polyphonic ones have Voices. Paraphonic will be another type (e.g. *Mod Para*).

**Plan (each stage ends with host tests, a board measurement and, for anything audible, a listening check):**

| Stage | Content | Status |
|---|---|---|
| 1 | Voices are real: `Engine::load(graph, nvoices)` (instances, plan and voice loops use the plan's count; changing it rebuilds the voice modules, the old ones are freed by `gc()`); the Mono voice mode in the engine (last-note priority with a note stack, retrigger or legato, glide); the Mono types `SYNTH_MOD_MONO` / `SYNTH_FM_MONO` with `glide` / `legato` in GENERAL (decision 5; `synth_type_is_mono` / `synth_type_is_fm`); fast-heap saving measured | **done on the host** (144 tests, all six matrix configurations); the first version (a Mode row) was flashed by the user, the type split is not flashed yet; `[HEAP]` / `[PROF]` not measured |
| 2 | Paraphonic: `GateIn` global module (any-key gate, per-key trigger, lowest / last / highest pitch, velocity) with the voices visible in `ProcessCtx`; global variants of `Env` (and of anything else the post chain needs); the mapper's split at the first filter; the three envelope policies; UI | **done 2026-10-06** (host-tested, measured on the board, not listened to): type *Mod Para* (decision 5), GENERAL row *PEnv* = Legato / Retrig / Voice (decision 3; Voice = per-voice amp env, the shared filter env then retriggers on every key), `GateIn` (newest key leads), `ParaGate`, `EnvG`; board, 8 Strng osc x 4 voices 47 %, 4 x 8 58 % (FX dry) |
| 3 | Capture: a `Capture` global module records the master (or the pre-FX) signal into PSRAM, a RAM-backed `StorageDevice` (zero latency) behind a mux with the card makes it a normal catalog entry the Sampler plays; saving it to the card needs write support in the SD driver (CMD24 / CMD25, FATFS write) | later |
| 4 | Cost metadata: per module type `cost(params)` in cycles per block (x voices for voice-scope modules), a table generated from `[PROF]` runs, a test that compares the model with the host profiler on the whole module set | later |
| 5 | Modular engine optimization with the measure loop (`esp32-optimize`): per-voice Filter 4.8k, Env 2.3k, oscillator engines, VoiceOut | alongside |

**Stage 2 as built (2026-10-06).** `ProcessCtx` carries the voice array and the held-key count. Per voice: NoteIn, the sources and every processor before the first
filter (sources placed after it join the voice part, so they also go through the shared filter), then `ParaGate` (a released key is muted in 5 ms while other keys
are held; the keys of the last chord keep sounding through the shared release) or, with PEnv = Voice, the AMP ENV per voice; VoiceOut (tail = amp release + 400 ms).
Shared, after `BusIn` (left: the voices are centred): the filter (`Filter_G`) with its envelope (`EnvG` gated by `GateIn`), the processors after it (`Shaper_G`), the
shared amp (`EnvG` + `Vca_G`, unless PEnv = Voice), then the FX rack. No filter in the rack: only the amp is shared. Limits: a Resonator (Comb) after the split is
dropped (it follows the key); an EG or an oscillator aimed at a shared module is not realised (no global EG yet; a voice cannot feed the shared chain); the shared
chain is mono until the FX rack. The voice part's Mix4 chain (about 2k cycles per voice at 8 oscillators, 32 frames) was replaced on 2026-10-06 by cables into one MIX step (ADR-026): on the board, 44.1 kHz / 64 frames, Para 8 osc x 4 voices, 4 keys 82.6k -> 66.4k cycles; 4 osc x 8 voices, 8 keys 100.5k -> 72.0k.

**Risks accepted / known:** a voice-count or mode change rebuilds the voice modules (a short audio stall and a reset of their state, once per change); mono glide runs at block rate (0.7 ms steps, exponential); the paraphonic split makes modulators that feed the shared half global-scope (a per-voice LFO cannot modulate the shared filter: it is a different LFO, not a mix of the voice ones); a captured sound is a snapshot (no later parameter changes).

### ADR-037: "Strings", a third synth type with 32 voices for pads and big chords (Accepted; user choices of 2026-10-06; built and host-tested, not on the board yet)

**Why.** The ESP32Synth library (tried on the board as a second engine, `alt_esp32synth.cpp`) gets its 80 voices from very thin voices: one oscillator x a linear envelope, no filter. The user wants that idea as
a purpose-built engine of our own for lush pads and many-voice instruments, and the library removed from the project at the end.

**Decisions taken by the user** (options with pros and cons were offered; recorded, not to be re-litigated):
1. **A per-voice module in our graph**, like FM: `NoteIn -> Strings -> VoiceOut` per voice, the shared chain after the voices. The engine's voice ceiling goes from 8 to 32 (`ENGINE_MAX_VOICES`).
   (Rejected: one global "bank" module with its own allocator, cheaper but outside the voice manager.)
2. **Two detuned oscillators per voice** (saw / pulse / triangle, detune, level of the second) and a linear ADSR computed once per block (ESP32Synth's envelope).
3. **Both oscillator kinds, switchable**, so the user can judge sound against CPU / RAM: a naive phase accumulator (cheapest, aliases) and band-limited mipmap tables (one table per octave band).
4. **After the voices:** a shared filter (Strings type only, stereo; gone since the Ritual Machine's ADR-059: a Filter module does it) and a new string **Ensemble** effect (FX rack, any synth type). **Per voice:** a one-pole lowpass that can be switched off, its cutoff following the voice's envelope and the key.

5. **In the modular rack too (user, 2026-10-06, "Both"):** an oscillator engine *Strng* (OSC Wav list: a detuned pair, Timbre = detune up to 50 cents, Morph = saw / pulse / tri
   in thirds) and a quality row *Q* on the OSC TUNE page: Blep (PolyBLEP, as before) / Mip / Naive for Saw, Pulse and Tri (and Naive / Mip for Strng). One table oscillator
   (`wt_osc` in `dsp/wavetables.h`) serves the Strings voice, the Strng engine and the plain waves.

**Risks / known:** mipmap tables switch band per octave (a small timbre step, no crossfade); the tables are read from flash (a cache miss costs ~120 cycles) unless copied to RAM;
the envelope is linear (as the library's); the Strng engine follows the pitch at block rate. The 32-voice ceiling: the plan and instance-record tables are now sized by the
real voice count (heap), so the ceiling costs almost nothing. Measured on the board (`dump` of the engine output, C5, dry): saw Mip -40.6 dB / Naive -18.4 dB of
inharmonic power, pulse -40.2 / -20.1, triangle -39.7 / -39.7, identical to the host.

### ADR-038: Light filter types, a 32-bit voice bus, the knob glide (Accepted; user choices of 2026-10-06; measured on the board, NOT listened to)

**Context.** The user asked for a lighter filter, a cheaper voice sum, and a fix for the latency / steps when moving the cutoff.

**Decisions (the user's).**
1. Three new FL types, opt-in (the default patches keep theirs): **LP6** (one-pole, 6 dB/oct), **Ladr** (four one-poles + resonance feedback + cubic soft clip, 24 dB/oct, Moog-like,
   not zero-delay), **ChLP** (Chamberlin state-variable LP, cutoff stops at about fs / 6). They are an `algo` parameter of the existing Filter module, so a type change is a live
   parameter, not a rebuild. Float (the integer Chamberlin would overflow at high Q without 64-bit products); one coefficient per block end, interpolated: no exact per-sample path
   for audio-rate cutoff FM. Res (Q 0.5..10) maps to 0..1: Ladr feedback 3.9 x res (output x (1 + 0.5 k)), ChLP Q directly.
2. The voice bus is 32 bits: VoiceOut adds without clipping, BusIn saturates once (before: a q15 bus clipped after every voice). Changes the sound only when the voice sum clipped.
3. The cutoff knob glides with a ~20 ms one-pole (was a quarter step per block, 2-5 ms), and the coefficients follow it across the block.

**Measured** (board, 44.1 kHz / 64 frames, startup patch in Poly, 4 voices, Filter cycles per block): LP 18.0k, LP24 24.7k, **LP6 7.8k, ChLP 6.4k, Ladr 15.9k**.
VoiceOut with the 32-bit bus: 6331 -> 4213 for 8 voices (Para 4 x 8, 8 keys; whole block 71.5k -> 69.4k). Host: responses against theory (LP6 -3.0 dB at the cutoff,
Ladr -49 dB two octaves up, ChLP Q 10 = +20 dB), bounded at full resonance with the cutoff at its top.

**Found on the way (exact fixes, measured):** a voice start cleared every OscEngines' 4 KB Karplus buffer in PSRAM whatever the engine (about 1.5 ms of the block per note-on:
an audio dropout on every played note); now only the strike clears it. The UI loop waited ~120 ms for each full-frame I2C redraw, so notes, LEDs and knob moves arrived late
(BOARDS.md, `display_esp32.cpp`).

### ADR-039: Mutable Instruments oscillator models (Braids, Plaits) as a module (Accepted; user choices of 2026-10-07; host-tested, NOT on the board, NOT listened to)
User decisions: take the Braids and Plaits models (reference: poetaster's Arduino ports; code from the original MIT sources, credits in `THIRD_PARTY_NOTICES.md`),
**the cheapest in CPU and RAM first** (tiers 1 and 2 of the list made with the user); the models **close to our engines are set aside** to be compared later (Braids
VOWEL, VOWEL_FOF, FM, SAW_SWARM, PARTICLE; Plaits FM, Waveshaping, Particle); **no stmlib dependency**: its helpers are ported into the framework
(`framework/engine/dsp/fdsp*`, namespace `sc::fdsp`, bit-identical), our own helpers replace them only under an A/B test; sound accepted only after the user's
listening loop (serial `mi`).
- **Module** `MiOsc` (`modules/mi_osc.*`, type 96, voice scope): pitch / timbre / morph / harm / level, in 0 pitch CV, in 1 gate. One object per voice, built
  in place (688 B for Braids, <= 336 B for a Plaits engine, + 400 B of Plaits scratch): ~1.1 KB per voice per oscillator, no allocation. Calls the model in
  chunks of 16 samples. Rack: OSC `Wav` 15..61 (`OC_FIRST_MI`, 47 models: 34 Braids, 13 Plaits with the drums split), Timb = PW row, Mrph, **Harm behind the OSC
  cog** (my choice: say if it should be a row / a modulation target); the mapper builds `T_MIOSC` (`rack_graph.cpp`).
- **Sample rate**: ours. Plaits uses `kSampleRate` throughout; Braids' rate-dependent tables are regenerated per supported rate (`framework/tools/gen_mi_tables.py`,
  equal to the originals at 96 kHz). Not fixed: Braids' per-sample time constants outside tables (96 kHz: they run ~2.2x slower at 44.1 kHz). Braids CYMBAL is
  continuous (our envelope shapes it), the six drum models are struck by the gate.
- **Changes for cost**: Braids' 16 KB delay-line union became a buffer pointer (the waveguide models of tier 3 need one later); each Plaits drum engine renders
  only the model whose output is used (PBass/PBassS, PSnare/PSnrS, PHat/PHat2). Host cost per sample (whole test graph, ns): Braids 5-19 (Cymbal 33), Plaits
  18-38, ours 5-16 (Karp, SSaw, Add). The Plaits analog bass drum / snare spent 8x more on x86 denormals (271 -> 33 ns with flush-to-zero): the simulator's audio
  thread now flushes denormals; **the board behaviour is unknown** (to measure; if slow, a small guard in those decays).
- **UI**: the OSC page preview renders the model itself (`audio_osc_preview` -> `mi_render_preview`, cached until a value changes; a struck model shows its decay);
  placeholder icons `24/osc_<name>`. **Not done**: the models' own icons (the user draws them), IRAM placement of the models' code (after the board measurements),
  loudness calibration between models (Braids is near full scale, Plaits about -6 dB; to set with the listening loop).
- Tests (`test_mi_osc.cpp`, all six configurations): every model sounds, finite, below full scale; 11 pitched models periodic at the note (3 notes); the struck
  ones decay; the rack's Wav names follow the model order; host cost table.

### ADR-043: The repo is a library and its apps (Accepted; user choices of 2026-10-13; step 1 committed, the template flashed and played by the user; step 2a (`d6f929a`) and step 2b (`4234482`) committed, the user: "builds fine on prototype board, app tested too"; step 2c built on top, uncommitted, host-tested, not tried by the user)
**Why.** The user: "make sure devs can easily create a new project. Put the current firmware app under another folder, or create a
system to have a separate library and app as example." Until then the repo was one program: `src/` held the engine and the Ritual
Machine side by side, and both builds assumed one app.

**What was there.** `src/engine` already included nothing from the rest (48k lines, the only clean boundary). Everything else is tied
to the Ritual Machine: `core/audio.h` and the bridge take `rack_t`, `pads_t`, `seq_t`; the UI toolkit's context carries the rack.

**Decisions taken by the user** (two rounds of options with pros and cons; recorded, not to be re-litigated):
1. **Staged, the engine first.** Step 1: the engine is the library, the whole Ritual Machine (core, app, HAL, bridge, platform) is
   one app. Step 2, after the user has tried step 1: the generic parts (display / input / LED / card HAL, the board's drivers, the
   simulator's shell, the UI toolkit) leave the app for the library. Until then a new project writes its own platform code.
2. **One repo, folders**: `framework/` (the library), `apps/<name>/` (an app is a whole project), shared tools at the root.
3. **A starter template and a script**: `apps/template` + `tools/new_project.ps1 <name>`.
4. **The user commits before the move** (`72b2334`), so the renames stay apart from the sequencer work.
5. **A `platformio.ini` per app** (against my recommendation, one root file with an environment per app). The risk I named: as a
   PlatformIO *library* the engine would be compiled with the framework's `-Os` (ADR-035). Avoided without giving up the choice:
   each app's file sets `src_dir = ../..` and a `build_src_filter` that picks `framework/engine/` and the app's `src/` out of the
   repo root, so the engine stays "project source" and keeps `build_src_flags`. What the choice does cost: `pio run` needs
   `-d apps/<name>` (no `platformio.ini` at the root), each app has its own `.pio/build` (the libraries are shared:
   `libdeps_dir = ../../.pio/libdeps`; changed 2026-12-20: each app now has its own, because apps with
   an environment of the same name and other libraries kept installing and removing each other's), and VS Code's PlatformIO extension must be pointed at the app's folder.
6. **The template runs in the simulator and on the first prototype** (against my recommendation, simulator only until step 2).
   Risk: its firmware half (`main_esp32.cpp`: I2S, DAC mute, power button, plus a copy of the TCA8418 driver) builds but has not
   run on the board, and the copied driver is duplicated code to delete in step 2. (The same day the user flashed it and played
   it on the prototype: "it works nicely".)
7. **Tests split by what they test**: the tests that need no app code are the library's (`framework/tests`, 123), the ones that
   build racks, pads or patterns stay with the app (`apps/ritual_machine/tests/engine`, 114), with the UI tests (141).

**Step 1 as built (2026-10-13).**
- Moves (git renames, no content change): `src/engine` -> `framework/engine`; `src/{core,app,hal,platform}`, `tests/ui`, the app's
  tools, `assets/`, `keys.cfg`, `samples_src/`, `platformio.ini`, `build.ps1` -> `apps/ritual_machine/`; the simulator's `samples/`
  and `sdcard/` (not versioned) moved with them. `sim_storage.h` and `sample_convert.h` depend on the engine only: now
  `framework/host/` (`"host/..."`). The table generators, `wav2smp.py`, `smp_convert.cpp`, `make_demo_samples.py` (it takes its
  output folder now) -> `framework/tools/`. Include paths in the code are unchanged (`-I framework` gives `"engine/..."`).
- New: `framework/tools/sim_build.ps1` (the desktop compile / link loop that was the second half of `build.ps1`, shared by every
  app), `framework/tools/build_engine_tests.ps1` (the library's tests), the root's `build.ps1` / `run.ps1` (`-App name`, default
  the Ritual Machine) and `test.ps1` (library + app engine + UI tests; `-Matrix`, `-Filter`, `-Defs`), `tools/new_project.ps1`,
  `apps/template` (`synth.cpp`: NoteIn -> Osc -> Filter -> Vca -> VoiceOut, one Env on the cutoff and the level, 4 voices;
  `main_sim.cpp`: SDL window, keyboard, audio; `main_esp32.cpp`: HWV1).
- Checked: 123 + 114 = 237 engine tests in the six configurations and 141 UI tests pass; the simulator builds and links. Firmware
  (scratch build directories): before the move 222004 bytes of static RAM and 1401547 of flash, after it 222020 and 1402179; all
  124 project objects have the same text / data / bss sizes except `leds_esp32.cpp.o` (+32 bytes of text), so the engine's code
  is compiled as before. (The 632 bytes of flash and 16 of RAM are not accounted for object by object: path strings and link
  order are my guess, not measured.) `release` and `card_reader` build. The template: an offline render gives 220.0 Hz for A3,
  the cutoff changes the high-frequency content, four voices peak at 14030 of 32767, a release ends in silence; its firmware
  builds (56608 bytes of static RAM, 479392 of flash). `new_project.ps1` made an app that built at once.
- **Not done / not checked**: the Ritual Machine was not flashed from its new folder (the template was, by the user); the simulator
  was only started without a window for 5 s from its new folder (it runs and finds its card), not used by hand; `-Sd` (a real
  card) and `make_release.ps1` were adapted but not run; the documents' paths were rewritten by a
  script (sources, tools, tests, `pio run`) and DEVELOPING.md's layout sections by hand, the rest of the prose still says
  `samples_src/`, `sdcard/`, `tools/` relative to the app's folder (DEVELOPING.md says so at its top).
- Added the same day: `oled_sim.code-workspace` (the user's choice among three: a workspace file, a note in the guide, nothing):
  the repo and every app as a folder of its own, so the PlatformIO extension finds each `platformio.ini`; the repo's search
  skips the apps (they are open twice); `new_project.ps1` adds the new app to it and no longer copies the template's `.vscode`.

**Step 2, what was there (2026-10-13, read before the design round).** Six HAL headers carry no app type (display, input, LEDs,
mem, power, storage). `core/audio.h` is four things: the audio device, the Ritual Machine's engine bridge (`rack_t`, `seq_t`,
`pads_t`), the sample library (catalog, folder list) and the card jobs (sample edit, capture). The board's display driver and the
card-reader firmware include `app/app.h` for the boot title and frames. On the board one task does everything that touches the
card (mount, the sample loader, the jobs, the settings files of `hal_storage.h`). `gui` and `popup` depend on u8g2 only;
`ui_screen` carries `synth_ui_t` / `rack_t` in its context (13 `scr_*.c` use it); bindings, key layouts, layers and curves are
written around the Ritual Machine's actions. `hwv1_layout.h` already is a table from the prototype's parts to the HAL's controls.

**Step 2, decisions taken by the user** (design round of 2026-10-13, options with pros and cons; not to be re-litigated):

8. **Scope: the board and the drawing kit.** The six generic HALs, the board's drivers, the simulator's windows, an audio output
   and `gui` / `popup` / `sprites` go to `framework/`. Declarative screens, bindings, key layouts and layers stay the Ritual
   Machine's (a later step if wanted). A new app gets a screen, controls, LEDs, card files and sound, and writes its own pages.
9. **Audio: a render callback.** The library owns the output only (the I2S task, the DAC mute, the gain, the underrun counters;
   SDL audio on the desktop); the app owns its engine and hands over a render function. The Ritual Machine's rack / sequencer /
   pads calls become its own bridge header, no longer a HAL. Cost: each app sizes and allocates its engine's heaps.
10. **Controls: a control table per board** (against my recommendation, one shared control list that a board fills in part).
    Each board declares its own controls (id, kind, name) and the HAL carries events with a board-local id. Why I recommended
    the other: the Ritual Machine's bindings, key layouts, layer entries and the control names saved in `ui.cfg` / `keys.cfg`
    are written against the shared list (about 100 lines use `CTL_` outside the HAL), so this is the larger step and the one
    that can break saved settings. What the choice buys: any later hardware fits without touching shared code.
11. **The Ritual Machine meets a board through a map of its own, one per board** (second round, same day). The app keeps its list
    of roles (today's `control_id_t`: Enc A, column knob 1..4, key r.c, joystick ...), which leaves the HAL for the app, and one
    small file per board says which board control plays which role and how (an endless pot as steps or as a position). It is
    what `hwv1_layout.h` does today. Bindings, key layouts, layers, `ui.cfg` and `keys.cfg` do not change, which takes most of
    decision 10's risk away. Cost: two lists to know; a board control without a role does nothing until it is mapped.
12. **The sample library stays the Ritual Machine's.** The library gives the card itself (mount, watch, card events, small files,
    the engine's streaming device) and owns the card task, with a hook for an app's own card work; the catalog by name, the
    browser's folder list, the edit and capture jobs stay in the app. Cost: another app that wants samples writes its own
    "find the file, read its header, hand it to the sampler".
13. **Each app lists its own card folders** (against my recommendation: `system/samples` shared by every app, the Ritual Machine's
    folders where they are, any other app under `apps/<name>/` on the card). The library creates what an app declares and knows
    no layout. Risk: no shared sample folder unless apps agree by hand, and two firmwares used with one card can write the same
    file names over each other. Nothing of the Ritual Machine's moves: it declares the five folders it has today.
14. **The simulator's panel is drawn from a board's table** (against my recommendation: today's two windows moved as they are).
    A board's table gives each control a place on a grid, the desktop build takes a board's table and draws it, so an app can
    be tried as the first prototype on the desktop, its 8 key columns included (the simulator showed 4: no Select, Mute, Rec or
    Bank keys there). Risk: `panel_sim.c` (356 lines) is rewritten, not moved; the tables carry positions; about half a session
    more; the drawing is generic, not a picture of the board, so the Ritual Machine's simulator changes its look.
    *Followed up 2026-12-10 (the user's choice):* the two windows became one, the board drawn at its proportions from its
    case's front view (`sim_front_t`), the screen in it top right, half as large again as the board's; the window resizable, the
    board painted at its size. See `framework/CHANGELOG.md`, 2026-12-10.

**Step 2 as planned (2026-10-13).** Three stages, each ending
with the host tests green, the simulator and the firmware built, the firmware's object sizes compared with the stage before, and
the user's try:
- **2a, the moves** (no behaviour change meant). `framework/hal/` (display, input, LEDs, mem, power, storage, and a new
  `hal_audio_out.h`: start with a render function and a rate, gain, mute, underrun count, the millisecond clock);
  `framework/ui/` (`gui`, `popup`); `framework/boards/hwv1/` (pins, key matrix, mux, knobs, LEDs, display, card driver, card
  task, power, I2S output) and `framework/boards/desktop/` (SDL display, audio, the card as a folder). What is left of
  `core/audio.h` becomes the Ritual Machine's bridge header. The app hands the boot title and frames to the display, its folder
  list to the storage and its card work to the card task. The template gets a screen and the board's keys from the library; its
  copy of `kbd_tca8418.*` goes.
- **2b, the control tables.** A board's table: id, kind (key, button, encoder, endless pot, knob, axis), name, matrix place,
  panel place, whether it has an LED. Events and LEDs carry the board's ids. The Ritual Machine's role list moves to its `core/`,
  with `boards/map_hwv1.h` and a map for the desktop panel. Saved files unchanged.
- **2c, the table-drawn panel.** The desktop build takes a board's table (`-Board hwv1`, or the new panel's), draws the controls
  at their places and maps the PC keyboard onto them.

Chosen by me (say if one is wrong): the order 2a, 2b, 2c; the folder names above; the new panel described as a board table of
its own (it is what the simulator draws today); an endless pot's reading (steps or position) set per control by the app's map,
the noise thresholds staying in the board's driver; the PC keys of a table-drawn panel come from the control's kind and place
(the 5 x 8 key block as today), not from the table.

**Step 2a as built (2026-10-13, on `main` after the user's commits `ffaa378` + `a07f37e`; committed by the user the same day, `d6f929a`; NOT flashed by me).**
- Moved, content unchanged apart from include paths: `core/gui.*`, `core/popup.*` -> `framework/ui/`; the six HAL headers ->
  `framework/hal/`; the board's files (`board_pins.h`, `board_esp32.*`, `hwv1_layout.h`, `input_esp32.cpp`, `kbd_tca8418.*`,
  `mux_esp32.*`, `leds_esp32.*`, `display_esp32.cpp`, `sd_card.*`, `sd_card_spi.cpp`, `storage_sd.*`) -> `framework/boards/hwv1/`;
  the desktop's (`display_sim.c`, `input_sim.c`, `panel_sim.*`, `leds_sim.*`, `power_sim.c`, `storage_sim.c`, `sim_card.h`) ->
  `framework/boards/desktop/`. `hal_audio.h` is now the app's `core/audio.h` (same functions; no call site changed).
- Split, not moved (the two files that held both sides):
  - **The audio output**: `hal/hal_audio_out.h` (`audio_out_start(render, rate)`, `audio_out_stop`, `audio_out_set_report`).
    `boards/hwv1/audio_out_esp32.cpp` has the I2S channel, the audio task (same stack, priority, core, 64 frames), the dev gain,
    the speaker channel's ramp (`board_speaker_level`), the start-up gate, the test tone, the measuring; the app's
    `audio_esp32.cpp` keeps the heap sizing, `engine_synth_init`, the render function (with the dev `dump` capture) and prints
    the same `[AUDIO]` / `[PROF]` / `[SEC]` / `[HEAP]` / `[OSC]` / `[MI]` lines from the output's report. One call through a
    function pointer per 64 frames is the only new cost on the audio path. `boards/desktop/audio_out_sim.c` is the SDL side.
  - **The card task**: `boards/hwv1/card_task.*` has the task and its loop, the card's poll, the events, the small files, the
    folders; the app's `samples_esp32.cpp` keeps the sample library (header reads, the folder list, the catalog) and gives the
    task eight hooks (`card_hooks_t`: card_seen, card_ready, card_gone, calm_pending / calm_run, always, idle, pump, report). The
    loop's order, its priorities and the calm priority are the ones measured on 2026-10-11: each app call sits where the direct
    call was. `SdStorage` takes its folder from the app (`set_dir`), and is made at its first use, so an app without card work
    does not carry its 5.7 KB.
- Handed over by the app, where the board used to reach into it: the card's folders and the moves from an older layout
  (`storage_set_folders`, `storage_set_moves`; the Ritual Machine: `core/card_layout.h`, `card_layout_apply()` first thing in
  `main`); the boot animation's frames, rhythm and words (`display_boot_config`, before `display_init`).
- The template: `src/app.cpp` (the controls and a small screen drawn with `ui/gui.h`), `main_sim.cpp` and `main_esp32.cpp` on
  the library's boards; its own I2S code, its SDL window and its copies of `board_pins.h` and `kbd_tca8418.*` are gone.
- Checked: the host tests (123 + 114 engine tests in the default configuration, 141 UI tests) pass; both simulators build and
  ran 5 s without a window; `ui_dump` builds. Firmware, scratch build directories, against the same day's baseline: every engine
  object has the same text / data / bss size; the Ritual Machine 222020 -> 222084 bytes of static RAM (67.8 %) and 1402179 ->
  1403151 of flash; `release` 221828 / 1389651 and `card_reader` 73716 / 572315 build (no baseline taken for those two). The
  template 56608 -> 72564 bytes of static RAM (22.1 %) and 479392 -> 593543 of flash: it now has the display (four 2 KB
  frame buffers), the input scan and the board's power code.
- **Not done / not checked**: nothing flashed, nothing heard, neither simulator used by hand. On the board the things to look
  at first: sound at all and its level (the output's gain and gate moved), the boot animation with its bar and words (its
  frames are handed over now), a streamed pad and the browser while it plays (the card task's hooks), a settings file written
  and read back, the card pulled and put back, the speaker level, the `[AUDIO]` lines of a profiling build
  (`serial_test.py` reads them), the card reader's firmware. The `-Matrix` run was not repeated (no engine source changed).
- Left as it is, on purpose: `gui_style_t` still carries the Ritual Machine's page fields (piano roll, rack pitch); `hal_input.h`
  is still the one shared control list (2b); `panel_sim.c` still draws the new panel with 4 key columns (2c); the engine's
  fast heap policy is each app's (decision 9). With `HWV1_TEST_TONE` the dev `dump` command now captures nothing (the tone is
  the board's, the capture the app's).

**Step 2b as built (2026-10-13, on `main` after `d6f929a`; uncommitted, NOT flashed).** Decisions 10 and 11: each board lists
its own controls, the Ritual Machine keeps its roles and maps each board onto them.
- **The HAL** (`hal/hal_input.h`) has no control list any more. A board gives a table, `input_controls(&count)`, of
  `input_control_t` {name, kind (key, button, encoder, endless pot, knob, axis), row and column in the key matrix, place on
  the panel, LED}; a control's id is its index in the table. `input_event_t.ctl` is that id (an `int`,
  `INPUT_NO_CONTROL` = none), `leds_set(ctl, colour)` takes it too. New: `input_board_name()` ("hwv1", "panel") and
  `input_control_mode(ctl, IN_DELTA | IN_VALUE, start)`, how an endless pot reports. `input_key_present` and
  `input_control_present` left the HAL (they were questions about roles).
- **HWV1**: `boards/hwv1/hwv1_controls.h` + `.c`, 46 controls: 36 keys (`HWV1_KEY(row, col)`, each with an LED), 7 endless
  pots (`HWV1_POT_0..6`, SynthBox numbering), the joystick's two axes and its push. `hwv1_layout.h` keeps the wiring only (the
  key controller's orientation, each pot's direction, the thresholds); `input_esp32.cpp` reports the board's ids and reads a
  pot as steps unless the app asked for a position; `leds_esp32.cpp` finds a key's place in the chain from the table's row and
  column.
- **The desktop**: `boards/desktop/panel_controls.h` + `.c`, 60 controls, one per part of the panel window, and a key matrix of
  5 x 8 of which the panel shows 4 columns. `input_sim.c`, `panel_sim.c` and `leds_sim.c` use those ids; the window is drawn
  as before (2c redraws it from the table).
- **The Ritual Machine**: `core/controls.h` is the role list (`control_id_t`, the same values in the same order: bindings, key
  layouts, layers, `ui.cfg` and `keys.cfg` are untouched) and the map's types; `core/controls.c` binds a table to the roles
  (plain data in, no hardware call); `core/boards/map_hwv1.h` and `map_panel.h` are the two maps, one row per control that is
  not a key; `platform/controls_board.c` is the part that calls the HAL (`controls_init`, `controls_led`,
  `controls_key_present`, `controls_present`). Both entry points call `controls_init()` before the board's scan starts and pass
  every event through `controls_event()`. HWV1's rows are what `kHwv1Knobs` said: pots 0 / 1 / 2 = Volume / Enc A / Enc B in
  steps, pots 3 / 4 / 5 / 6 = column knobs 2 / 4 / 3 / 1 as positions from 512.
- **The template** reads the table: a key plays by its matrix place, anything that turns in steps moves the cutoff.

Chosen by me while building (say if one is wrong):
1. **One event type.** The app reuses the HAL's `input_event_t` with the role in `ctl` once `controls_event` has run, so the
   700 uses of `CTL_` in the app and its tests did not change. Risk: a board event handed to the app without `controls_event`
   compiles; there are two places that do it (`main_sim.c`, `main_esp32.cpp`).
2. **Keys by place.** A matrix key takes the role `CTL_KEY(row, col)` of its place without a row in the map; a row can give
   a key another role. A board the app has no map for still plays its keys.
3. **The app tells the board how each endless pot reports**, before the scan starts; the board keeps both readings and its
   noise thresholds (as planned). Not chosen: the board reports raw movement and the app makes steps or a position from it,
   which would have moved the hysteresis tuned on 2026-10-07 out of the driver.
4. **The map is picked by the board's name at run time**, not by `#ifdef`: the desktop can say "hwv1" in 2c with no change in
   the app.
5. **The desktop's key matrix keeps 8 columns, 4 of them on the panel.** The PC keys of columns 5..8 (F5..F8 = Octave and
   Page in the built-in layouts) work as before and, as before, the KEYS and MODIFIERS tabs do not list them: their controls
   carry `INPUT_OFF_PANEL`, and a role is "present" when its control has a place on the panel.
6. **Panel places are in half key pitches from the top left.** The panel's are read off today's drawing. **HWV1's are a
   guess**: the keys are a regular grid, the pots and the joystick are put above it as the notes describe them, not measured.
   Nothing reads a place until 2c.
7. **The template changed on the prototype**: every pot moves the cutoff (before: the pot that played Enc B). It is the
   example of reading a kind from the table; a named control is one comparison with the board's id.
8. Left as it was: `input_boot_reset()` (every board returns false), the prototype's spare mux input (read, still not a
   control), `gui_style_t`'s page fields. The board's control names ("F1", "KEY 2.3", "POT 4") are shown nowhere yet.

- Checked: the host tests (123 + 114 engine tests in the default configuration; 147 UI tests, six of them new,
  `tests/ui/test_controls.c`: both tables in id order, HWV1 and the panel play the roles they had, an unknown board keeps its
  keys, a row overrides a key's place) pass; both simulators build and ran 5 s without a window, and the panel's picture saved
  at start shows the 20 keys with their LED colours; `ui_dump` builds and runs. A scratch program (not in the repo) pushed
  every PC key of the old `keymap[]` and mouse actions on a key, an encoder, three knobs, the joystick and a button through
  the real `input_sim.c` / `panel_sim.c` and the map: each arrived as its old role. Firmware, scratch build directories,
  against a build of `d6f929a` made the same hour: all 42 engine objects have the same text / data / bss size; the Ritual
  Machine 222084 -> 222260 bytes of static RAM (67.8 %, +176: the bound map is 168 bytes, a byte per pot) and 1403151 ->
  1404587 of flash; `release` 221988 / 1391139 (was 221828 / 1389651); `card_reader` 73716 / 572315, unchanged (it has no
  input code); the template 72564 -> 72604 and 593543 -> 594279 (its build also holds a change to its `main_esp32.cpp` that
  is not part of 2b: see CONTINUE.md).
- **Not done / not checked**: nothing flashed, so the board's side is checked by the tests of the map and by reading the
  driver only. On the board look first at: every key and its LED (the LED's place now comes from the table), the three top
  pots in steps (volume, rows, value) and the four around the joystick as positions (they must start from the middle and
  keep the hysteresis), the joystick and its push, then the KEYS and MODIFIERS tabs (the same controls listed as before).
  Neither simulator was used by hand. The `-Matrix` run was not repeated (no engine source changed).
- Since then: committed by the user (`4234482`), with their word at the next session start: "builds fine on prototype board,
  app tested too". Which points of the two lists they went through was not said.

**Step 2c, decisions taken by the user** (2026-10-13, three questions with options at the start of the step; not to be
re-litigated):

15. **The simulated board is picked when the program is built** (against my recommendation: at run time, one program holding
    every table, `run.ps1 -Board hwv1`). `.\build.ps1 -Board hwv1` builds a program for that board, the same shape as the
    firmware: one board per build. Risk: a rebuild to switch (softened: each board has its own objects and its own program,
    so both can sit side by side, and `run.ps1` says when the one it starts is older than the other); a board that is not
    built can stop compiling unnoticed (the host tests still read both tables and lay both out; the board-specific desktop
    code is five lines of `sim_board.h`).
16. **Without `-Board` it is the panel, as before.** HWV1 is asked for by name.
17. **The panel board's key columns 5..8 are removed** (they were PC keys only, not drawn). The panel is what is drawn:
    4 x 5 keys; 8 columns are `-Board hwv1`. `INPUT_OFF_PANEL` left the HAL. Cost, accepted: on the panel board F5..F8
    (Octave - / +, Page - / + in the built-in layouts), 5..8, T..I, G..K, B.., do nothing any more. The octave is still Shift +
    joystick up / down; no board has a fifth function key, so those four layout entries play nowhere today.

**Step 2c as built (2026-10-13, on `main` after `4234482`; uncommitted, NOT tried by the user, nothing flashed).** Decision 14:
the simulator's panel window is drawn from a board's control table.
- **The board behind the desktop** is `boards/desktop/sim_board.h`: `SIM_BOARD_HWV1` picks HWV1's table, nothing set the
  panel's (`SIM_CONTROLS`, `SIM_CONTROL_COUNT`, `SIM_BOARD_NAME`, which is what `input_board_name()` now returns: the app picks
  its map from it, as planned in 2b's choice 4, with no change in the app). `Get-SimBoard` (`framework/tools/sim_build.ps1`)
  turns `-Board` into the define, the board's table file, and a suffix: objects in `build/obj_hwv1`, the program
  `build/oled_sim_hwv1.exe` (the panel keeps `build/obj` and `oled_sim.exe`). Both apps' `build.ps1` and the root `run.ps1`
  take `-Board`; an unknown name stops with the list of boards.
- **A table as parts** (`boards/desktop/sim_board.c`, no SDL): one part per control, but controls at the same place are one
  part: an encoder, a pot or a knob with the button there as its push, the two axes there as one joystick, with its push.
  `px`, `py` are the centre of the part in half key pitches (27 pixels); the drawing starts at the margins whatever the
  table's smallest place is, and its size comes from the parts. A size per kind (key 48 x 44, button 52 x 34, encoder / pot /
  knob radius 22 / 20 / 18, joystick 42), the part's name and its PC keys under a round part.
- **The window** (`panel_sim.c`, rewritten around the same font and primitives): draws the parts by kind (a pot without end
  stops: one pointer all the way round and a ring in the middle; a key shows its PC key and its LED), one outline for the
  board, the title "BOARD <name>", the app's two status lines. Mouse: as before, and a drag or the wheel turns a pot, a right
  click on a round part is its push (an encoder's push is also the left click, as before).
- **The PC keys** (`input_sim.c`, `build_keys`): from a part's kind and place, as planned. A matrix key takes the key of its
  row and column in the block F1.. / 1.. / Q.. / A.. / Z.. (8 wide); encoders and pots without end stops take a pair each
  (`[ ]`, `; '`, `- =`, `9 0`, `O P`, `L .`, keypad `- +`) and `\`, `/` push the first two; buttons take Space, Enter,
  Backspace / Delete, Left Shift in the table's order; the first joystick the arrows and Right Ctrl. On the panel that is
  every key it had.
- **Pots without end stops on the desktop**: `input_control_mode` is real there now. A key press, a wheel notch or 6 pixels of
  drag are one step; a pot read as a position moves by 24 per step from its start and stops at 0 and 1023. The board's
  thresholds and its jump at the first move are not simulated.
- **The panel's table** has 4 key columns (39 controls; its ids changed, nothing saved uses them), the joystick's push at the
  joystick's place, Play on the bottom key row; **HWV1's** pots around the joystick moved one half pitch outwards so their texts
  clear the stick (still a guess). The Ritual Machine's `core/controls.c` lost its "has a place on the panel" bits:
  `controls_listed` is "a control plays the role".
- **The display window** keeps its scale (4 pixels per pixel at 128 x 128) whatever the board; the panel window is as tall as
  the display or taller (HWV1's drawing is 479 x 535, the panel's 535 x 398).

Chosen by me while building (say if one is wrong):
1. **Each board has its own program and objects**, not one program rebuilt in place. It takes the sting out of decision
   15, and costs a second full compile the first time (about 10 s) and 10 MB.
2. **A board names the two parts that take `[ ]` and `; '`** (`SIM_TURN_KEYS_FIRST` in `sim_board.h`: HWV1's pots 1 and 2,
   the Ritual Machine's rows and value), the others follow in the table's order (pot 0, the volume: `- =`). It bends "keys
   by kind and place": in the table's order alone `[ ]` would have been the volume on HWV1. The alternative: plain table
   order, and read the keys off the window.
3. **A push is a control at the same place** as its part. So the panel's joystick push is no longer a "PUSH" button of its
   own: right click on the stick, or Right Ctrl.
4. **Parts have one size per kind** (the master volume is as big as the other knobs), **one outline** for the board in place
   of the three section frames, and the board's control names as labels ("POT 3", "ENC A"; a key shows its PC key). The app's
   roles are not written on the parts: the window is the library's and knows no role.
5. **The display's scale does not follow the panel's height** any more (it was "at least as tall as the panel"): HWV1's
   drawing would have made every display pixel 5 x 5.
6. **Seven key pairs for what turns**, so each of HWV1's pots has one; knobs with end stops stay mouse only, as before.

- Checked: the host UI tests, 150 (three new in `tests/ui/test_controls.c`: the parts each board makes, pushes and axes
  joined, no part on another, every part inside the drawing; the panel test now expects no role for key columns 5..8). The
  four desktop programs build (the Ritual Machine and the template, each as panel and as hwv1) and ran 4 to 5 s without a
  window; the panel pictures saved at start were looked at for the Ritual Machine on both boards (every part drawn, texts
  clear of each other, the LED strips lit). A scratch program (not in the repo) pushed 67 PC keys and, on every part, mouse
  presses, a drag and a right click through the real `input_sim.c` / `panel_sim.c` / `sim_board.c` and the app's map, for
  each board: on the panel every key gives the control and the role it gave before and the removed columns give nothing; on
  HWV1 the 36 keys give their key roles, `[ ]` pot 1 = Enc A, `; '` pot 2 = Enc B, `- =` pot 0 = Volume in steps, the four
  other pairs pots 3..6 = column knobs 2 / 4 / 3 / 1 as positions from 512 (488 after one step down), the arrows and Right
  Ctrl the joystick, F5..F8 and the panel's buttons nothing. Firmware (scratch build directories, not flashed): the Ritual
  Machine builds, static RAM 222260 bytes (67.8 %, the same) and flash 1404587 -> 1404451; the template 72604 / 594279,
  both the same; no engine source changed in this step, so the engine objects were not compared one by one. `ui_dump` builds.
- **Not done / not checked**: neither program was used by hand, with a real window, by anybody: the look, the mouse on a
  real screen, the display window's place next to a taller panel. The engine tests were not run again (no engine or app engine
  file changed). `release` and `card_reader` were not built.

### ADR-049: A modular catalog from SynthLab's parts, a patch editor, exports to SynthLab and the engine (Accepted; the user's choices of 2026-11-14; built, host-tested, not tried by hand)

- **Context:** the user, after SynthLab Studio's first version: "make possible the creating of synth with modules directly ...
  gathering common modules used in the synthlab and having a real modular environment that i can then export informations to
  then implement it in the ritual machine engines and rework the existing ones".
- **The user's four answers:** (1) the modules are a **shared float catalog in the library**, built from SynthLab's parts and
  shaped to the engine's module limits (not engine modules directly, not studio-only code); (2) a **free canvas with cables**;
  (3) the exports: **the patch file, a generated SynthLab synth, engine graph code** (not a Markdown report); (4) **two areas**,
  VOICE and FX, the engine's scopes.
- **Decisions (mine, within those):**
  - `framework/modular/`: SynthLab's `lab_dsp.h` moved to `modular/mdsp.h` (namespace `mod`); `lab_dsp.h` forwards to it, so the
    synths are unchanged (2217 checks and the null test's depths the same after the move).
  - 23 modules (`modules.h`, header only), each with a description (`catalog.cpp`) that names the engine module doing the same,
    or none. Signals are float blocks of up to 64 samples. Modulation of a value is block-rate: the source's mean over the block
    moves the value along its range, depth 1 = the whole range. Audio-rate modulation goes through inputs.
  - The runner builds an area in memory the caller gives, orders the modules by their cables, and breaks a loop where it closes
    (the cable reads the block before): no allocation on the audio thread.
  - In the studio, a patch plays as the **Modular synth**: a SynthLab synth whose value list is the patch's (a section per
    module, `"<module> <id>"`), so SOUND (knobs, macros) and LAYOUT work on patches. Only the studio lists it
    (`synth_list.cpp`, `-DLAB_STUDIO`); `lab::kMaxParams` can be raised by a desktop build (`-DLAB_MAX_PARAMS=256`).
  - **Export > Synth** generates `apps/synthlab/src/synths/gen_<name>.cpp` (the modules called directly, their order and
    modulations the runner's) and adds it to SynthLab's list. **Export > Engine** generates `apps/studio/exports/<name>_graph.cpp`
    with an explicit conversion per module into the engine's units, comments with the original values and the approximations,
    and the list of modules the engine lacks (Body, Metal, Ratchet, EQ3, Glue, Gate today).
- **Checked:** the studio's self-test (the catalog run on noise, the runner, the Modular synth through the engine, the exports,
  the canvas driven by scripted mouse input); a generated synth passed SynthLab's per-synth tests (976 checks) and the ESP32-S3
  compiler; an exported engine graph loaded into the real engine and played. **Not checked:** the canvas by hand; the
  generated synth's cost on the board; the engine conversions by ear against the studio's sound.
- **Consequences / next:** reworking the Ritual Machine's engines starts from the export's "modules needed" list, writing them
  as engine modules (q15). Each engine module could also be checked against its catalog original with a null test, as
  Kick Lite was against the Kick. The catalog's modules are not optimised as the Kick was; a generated synth is the place for that.
- **Addendum (2026-11-14, the same day): the other engines in the PATCH tab.** The user asked to edit the other engines with it, and
  chose **both families: SynthLab's synths and the Ritual Machine's racks**, SynthLab's synths **rebuilt as patches** (not wrapped as
  one module each), checked against the originals with a null test. Done first:
  - `studio.exe --null <synth>`, the null test, and `apps/studio/library/`, the rebuilds. **Basic 74.3 dB, FM2 90.7 dB, Kick 71.6 dB.**
  - New modules: Op (FM2's operator), Rumble (the Kick's rumble at 1/8 rate, whole), Comp3, Limit.
  - New settings: Perc Law Power and Steps Block, Body Steps Block, Noise stream B. The Filter's Cutoff input is now read at the
    block's first sample.
  - The PATCH tab opens a rebuild ("Open"), with its null depth. A rebuild exported as a synth plays the patch bit for bit (177.6 dB).
  - The rule learned: to null, a module must compute as the synth does (the Kick's block-rate envelopes: 33 dB per sample, 72 dB per
    block).
  - Not done yet: Kick Lite, the Snare, DrumLab (they need the Snare's ring and wires, DrumLab's metal and grooves). The Ritual
    Machine's racks (the plan: engine modules hosted in the catalog through an adapter, so a rack opens as a patch of its own
    modules, exactly, and exports back as the same graph).
- **Addendum 2 (2026-11-14): the Ritual Machine's modules in the catalog.** The user: "add every module already in the Ritual
  Machine's modular synth". Built: the adapter above (`modular/engine_adapter.h`), not float ports.
  - Each "RM" entry hosts the real engine module, with its own heap, converting signals at the block's edges, so it sounds as in the
    Ritual Machine and exports one to one.
  - 34 entries.
  - Left out, because they need the Ritual Machine's services: Sampler, Granular, Pads, MotionSeq, GateIn, ParaGate, Convolver and
    Dx7 (silent without the FM patch the app sends).
  - The catalog can now grow at run time (`catalog_add`); a module can be built per area (`construct_in`); a new input default
    `kPitch`. The engine export picks a type's scope and gives an unconnected pitch / gate input the NoteIn's.
  - Checked: the self-test (key tracking, sound, a reverb's tail, the exports); a patch of them exported, loaded into the real engine
    and played.
- **Addendum 3 (2026-11-14): modules in both areas.** The user: "the majority of modules free to go on both sections, the monophonic
  state of the actual exported synth would be added afterwards after some measurements of real performances".
  - Every module but the ends (VoiceOut; Voices, Output) is `Scope::Both`. Note too: on the FX area it gives the last note.
  - **The FX area's note is the last note played** (`mod::LastNote`): its pitch and velocity, a gate held while any key is held, and
    a start at each new note (a Perc's Trig, an ADSR's gate, a Body's pitch). The voices write it and the FX reads it, on the audio
    thread, voices first. It is my stand-in until the mono mode is designed from measurements, as the user asked; the generated
    synth carries the same.
  - The Ritual Machine's one-scope types are built in the other area too: a Voice type on the FX area gets the last note's state,
    and a Global type in a voice is a copy per voice (RMDelay: 240 KB each). A Modular voice now has 2 MB.
  - Export > Engine writes a module only where the engine registers its type in that scope (`engine_type_in`). Otherwise it is
    listed under the modules needed, with the reason ("the engine's Eg is per voice only"). An FX module that followed the key gets
    a note: the engine's global scope has no note. The PATCH tab dims the RM / eng tag of such a module, and the inspector says why.
  - Checked: the self-test (6633: every scope, the last note, a Perc on the FX waiting for a note, RMEg on the FX, RMDelay in a
    voice, the export's list); a generated synth with a Perc and a Body on its FX passed SynthLab's tests and the ESP32-S3
    compiler's syntax check (then removed). Not heard by hand.
- **Addendum 4 (2026-11-14): math, names, editing.** The user asked for math modules and a range converter, the engine's names
  instead of numbers, copy / paste and zone selection, and a menu on a jack's right click ("remove cable/cables" for now).
  - A Math kind in the catalog: Math, Func, Range, Slew (`modules.h`), in both areas, in a generated synth; none in the engine yet.
  - The engine's choices by name: a table in `engine_adapter.cpp` in the engine's enum order (the engine and the Ritual Machine's
    rack keep their own); a list that no longer fits its value is dropped, and `engine_names_unused` reports it.
  - The PATCH tab: a selection of modules (a zone dragged on the canvas, Ctrl / Shift click), moved together, copied / cut / pasted
    / duplicated with the cables inside it. Panning moved to the middle button and Alt + drag (the left drag is the zone). A jack's
    right click opens a menu (drawn over the tab; what is under it does not take the pointer) instead of removing at once.
  - Checked: the self-test (6715: the four modules on known blocks, the names, a zone, Ctrl+C / V, Delete, a group drag, Ctrl+D,
    Ctrl+A, Esc, the menu's remove); a screenshot of the names and the Math modules. Not tried by hand.
- **Addendum 5 (2026-11-15): Macros as modules.** The user: "create macros as modules, just to have parameter layers inside the
  engine (the goal is to create abstracted parameters for the end user of generated synth)".
  - A **Macro** module (a kind of its own, Macros): one value, Value 0..100 %, out as 0..1, no input. Its Out goes onto values by
    modulation cables, and onto other Macros' Values: a Macro that drives Macros is a layer (the runner already orders a module after
    what it listens to, so a chain of layers is one block deep).
  - A Macro has a **name** (`Node::name`, written `node 7 voice Macro 20 200 "Punch" Value=40`; an older reader skips the word), or
    is "Macro <id>". The names must differ (case aside): the PATCH tab's Rename refuses a twin, Export > Synth refuses a file with twins.
  - **The list:** the Macros come first, in a section MACROS, one row each named by its Macro (`MACROS/Punch`), then a section per
    other module as before (`patch_slots`). **An exported synth of a patch with Macros has the MACROS section alone**: every other
    value is written into the code as the patch has it. The same indexes and names in both, so the patch's sound loads on the
    exported synth (Export > Synth's sound keeps the Macros' values alone). A patch without Macros exports as before.
  - Why the patch's own modules and not the SOUND tab's macros (`control/macro.h`): those belong to a sound (they are in the
    `.sound`, they set values absolutely); these are part of the synth's design (in the `.patch`, and the generated code), what its
    player gets as its parameters. The SOUND tab's macros still work on the Modular synth, Macros included.
  - Export > Engine writes a Macro as the engine's Const (its Value in q15). A Macro's response is the modulation cable's (its
    target moved along its range by depth x Value, from the target's own value); a curve goes through Func / Range on the way.
  - Checked: the self-test (6741: a two-layer chain on known values, from the patch and from the list; the names through the text;
    the list's MACROS rows; Rename's refusals; the exported list, its fixed values, its sound; the engine's Const; twins refused); a
    generated Macro synth compiled with -Wall -Wextra. Not tried by hand.
- **Addendum 6 (2026-11-15): what the modules cost on the board, and their code in internal RAM.** The user: "the voice count will
  be locked by the patch designer according to estimation of budget ... make measurements of cycles per block to estimate a cost per
  module, and add to the ui a cycles wallet". Step one, measured on HWV1 (240 MHz, 44.1 kHz: 174 149 cycles a 32-frame block):
  - apps/synthlab's bench (`hwv1_bench`) times each catalog module alone on a block, and the engine around each SynthLab synth; the
    table is `modular/module_costs.h` (generated: `module_bench.py --write`). Engine 7 691 a block + 3 310 a voice; a generated
    voice's own work 915; a modulation cable 270 (Lin) / 1 534 (Exp: a log and a pow each block).
  - **Found: code from flash costs up to 2.5 times its cycles.** With one note, the Kick's voice cost 53 500 in the engine against
    21 900 alone: the flash's 16 KB cache, shared with the screen's code on the other core, is cold at each block (the reason the
    engine's modules are `SC_HOT`, engine/dsp/config.h). Fixed the same way: `SC_HOT` on lab.h's render wrappers and on the modules'
    `process()` and helpers. Code defined in a header can only go to internal RAM with `-mtext-section-literals` (otherwise the link
    fails: "l32r: literal placed after use"); the user chose to add it to SynthLab's firmware. The Kick with one note: 86 500 -> 44 100
    a block; internal RAM: +28 KB (the five synths) and +13 KB (every module, the bench's build; a firmware links only what it uses).
  - Left in flash: the C library (expf, powf, tanf) the modules call once a block (`cold` in the table: up to 50 000 for Comp3 and
    Glue with the cache emptied). Faster forms would change the sound slightly: the user's call.
  - Step two, the same day: **the cycles wallet**.
    - `modular/cost.h` adds a patch up: the engine's fixed cost, then each voice (its modules with their values, their cables, the
      engine's share, a generated voice's own work), then the FX area once.
    - The PATCH tab shows it as a bar against the budget, with a stepper for **the patch's voice count** (`Patch::voices`, 1..6, a
      `voices` line in the text).
    - Export > Synth writes the count into `lab::Options::voices`. SynthLab gives it to the engine as a cap on its voice allocator
      (`set_voice_mode(..., max_voices)`): no reload, no memory, so a change of synth stays a command.
    - The generated render is `SC_HOT` too: without it, 4.6 KB of the default patch's voice stayed in flash.
    - Checked on HWV1 with the default patch exported at 3 voices. Estimated 68 512 cycles a block, measured 69 408 (1.3 %). With
      no note, 14 851 against 15 059. Six notes held played on 3 voices.
  - Not done: a memory wallet. LabVoice gives every voice the largest Voice among the synths, so one big exported synth costs every
    synth its memory. The fast heap is 64 KB; the bench showed 52 864 used and 14 596 spilled into PSRAM with the default patch added.
- **Addendum 7 (2026-11-15): the engine is the one module system; the catalog's float modules join it through a wrapper.**
  - The question: the float catalog and the engine (q15) each had modules the other lacked. Hosting the engine's in a synth exported to
    SynthLab linked whole families into internal RAM, and SynthLab's own engine no longer started. The user chose the engine as the
    one system: "rewrite the functionally new modules to match those of the Ritual Machine engine and keep the new functionalities".
    Then "wrapper first", a hand rewrite in q15 later only where the bench shows it is worth it.
  - `modular/engine_modules.h`: each catalog module (the In / Out ones aside) is an engine module type "F" + its name (FBody,
    FOsc ...). Ids are 128 + 2 x its rank, +1 for its Global type; `Registry::kMax` went from 128 to 192.
    - One host around the module's description: q15 in and out, the float code inside (every feature kept). Values are int32 x 100
      (x 1 for whole numbers). A modulation input moves a value as the modular runner does.
    - An unplugged input reads the catalog's default (1, the gate, the note's pulse, the pitch). The engine passes
      `ProcessCtx::silence`, so a module can tell an unplugged input from a silent one.
    - `register_modular_type(reg, name)` registers one type, so an app links only what it plays.
  - Checked: each module plays in the engine against the runner (`test_modular_types.cpp`). 25 null between -66 and -99 dB, which is
    the q15 rounding; 3 send nothing in that chain (Macro, Const at 0, Ring with one input).
  - Next: Export > Engine writes a float module as its F type where the engine has nothing; SynthLab plays an exported engine graph
    (registering only its types); the wrapped modules measured natively on the board; the merged catalog (a choice per function).
- **Addendum 8 (2026-11-30): the Ritual Machine's presets in the Studio (the RITUAL tab), and desktop ergonomics.** The user asked for
  a way to make the Ritual Machine's presets quickly, "similar to the studio app", and whether a tab would cost less than an app.
  - Decision (the user's): **a tab in the Studio**, the Modular type first, Save on **both** cards (the simulator's and the board's in a
    card reader), a basic Randomize; and "the ergonomics of the app using all mouse clicks, standard navigation, copy paste, shift,
    ctrl and alt modifiers like any professional software".
  - Why a tab: the window, the keys that play notes, the file blocks, the macro editing and the widgets were there; a second program
    would have copied them and drifted. The rack editor, the files and the engine link cost the same either way.
  - How: the tab links the Ritual Machine's data model (rack, patch text, its C core files, not its screens) and its engine bridge
    (`rack_graph`, `engine_synth`) as they are, so a preset sounds and is written exactly as on the board. The audio output plays the
    engine of the tab shown. Three stand-ins replace what only the board's MODIFIERS menu reaches (`rm_host.cpp`).
  - Undo is generic: each document (a SynthLab synth's sound + layout + patch, the preset) is kept as text when an edit settles; no edit
    has to declare itself. Menus are the library's (`wg_menu_*`), so the other tabs and apps can use them.
  - Not done: the CPU estimate of a rack (the Ritual Machine only estimates the pads' FX chains), FM / Strings editing (the user's
    per-sound-type GUI, later), the motion sequencer's lanes (an MS module's values only).

### ADR-050: One module system in float32; no FPU-less cores; modulation per block, per sample where a module needs it (Accepted in direction, the user's choices of 2026-11-15; step 0 measured, step 1 in and measured on the board; step 2, typed signals, in on the host 2026-11-16)

- **Context:** the engine (q15 blocks, q31 state, ADR-002 / ADR-010) and the float catalog (ADR-049) are two module systems; addendum 7
  joined them through a wrapper that costs about 1.7k cycles a module a block (module_costs.h: VCA 446 alone, 2272 as an F type). The
  user: "a unification is needed, I want at the end no engine distinction, they need heavy optimization and the ritual machine engine
  nodes need an update too".
- **The user's decisions:**
  1. **Measure first (step 0):** the engine's own modules timed natively on the board, against the float catalog's, per function.
  2. **FPU-less cores are dropped** as targets of the core (ADR-001's portability goal narrowed): the ESP32-S3, and later chips with a
     single-precision FPU. This removes the reason for an integer-only chain (ADR-002's "still works on FPU-less targets").
  3. **Modulation stays per block** by default; **some modules take it per sample**: audio-rate modulation, or modulation above about
     100 Hz (FM of pitch or cutoff, fast AM). Which values are per sample is the module's declaration, not a global switch.
- **Direction (mine, to confirm with the numbers):** float32 blocks between modules and for recursive state; integers inside a module
  where they win (uint32 phases, table indices, int16 storage of delay lines, reverb tanks and samples, the S3's integer SIMD kernels);
  one module interface (the engine's `Module` with the catalog's metadata); no float / q15 compile-time switch (ADR-002's reason holds).
  Port order: the engine's buffers to float with a temporary q15 wrapper around the old modules, then the voice modules (their cost is
  times the voices), the global effects last; each port null-tested against its q15 original and measured on the board.
- **Step 0, the bench:** `hwv1_bench_rm` (apps/synthlab/src/bench_esp32.cpp, `bench_native`) times every engine type through its
  registry and heaps with q15 ports: default, driven, and every value's modulation input fed per sample (a constant, a ramp, a saw),
  each value at its extremes, the cache emptied; a q15 <-> float block conversion alone. `module_bench.py --from bench.txt bench_rm.txt`
  prints the table per function (float alone, F type, through the adapter, q15 native, q15 modulated).
- **Step 0, the results (HWV1, 2026-11-15, 44.1 kHz, cycles a 32-frame block, driven, default values; logs apps/synthlab/build/bench*.txt):**

  | function | float alone | F type | q15 native | q15, values modulated per sample |
  |---|---|---|---|---|
  | Osc / Osc | 2263 | 3986 | **1870** | 5241 |
  | ADSR / Env, Eg | 1575 | 3057 | 1542 / 1500 | 1542 |
  | LFO / Lfo | 1531 | 2992 | 1778 | 3538 |
  | Filter / Filter | **1712** | 3862 | 4842 | 5994 |
  | VCA / Vca | 474 | 2272 | **320** | 477 |
  | Mixer / Mix4 | **682** | 3465 | 2376 | 3174 |
  | EQ3 (a band cut) / Eq3V | **1228** | 2250 | 2568 | 2565 |
  | Drive / Shaper (not the same curves) | 4376 | 6143 | **2290** | 3123 |
  | Comp3 / CompressorV | 5928 | 7645 | 5238 | 5238 |
  | Voices, Output / BusIn, MasterOut | 13, 290 | | 422, 1248 | |

  A block converted alone: q15 -> float 334, float -> q15 593 (rounded, clamped).
  Read: **neither number type wins everywhere.** q15 is as fast or faster on the oscillator, envelopes, VCA, products and the table
  shaper; float wins where q15 pays for q31 state and saturation (the filter, the mixers, the EQ, the bus: 2-3.5x). The large costs
  are elsewhere: **the edges** (the F wrapper +1.5..2.8k a module; the RM adapter more), and **per-sample modulation**, which the
  engine's modules pay the same for a constant as for audio (Osc x2.8, Lfo x2, Filter +1.2k, Mix4 +0.8k, Shaper +0.8k).
  Not comparable from this run: Delay / Room against Delay / Reverb (other features; the Reverb's state partly spilled into PSRAM);
  Sampler, Granular, Pads, Dx7, Convolver play without their samples, patch or impulse response.

- **Step 1, per-block modulation, the source decides (the user's choice of 2026-11-15: "a, the source commands a per sample
  modulation"; built, host-tested, measured on HWV1):**
  - `ModuleInfo::rate` says what a module's outputs carry: **Audio** (the default: a module that declares nothing keeps the per-sample
    reading), **Control** (Env, Eg, EnvG, Const, NoteIn, GateIn, MotionSeq), **Follow** (Vca, Mix4, Mult, Shaper, Filter, ParaGate:
    fast when anything feeding it, inputs or modulations, is fast), **Dynamic** (Lfo: `fast_out()` each block, fast above 100 Hz or
    when a fast source moves its rate). The catalog's F types take theirs from their category (envelopes, macros, the note: Control;
    math, filters, shapers, utilities: Follow; sources, effects: Audio).
  - The plan compiler follows the classes through the cables and mixes and gives each module step `Ports::mod_slow` / `in_slow` (bit
    set: only slow sources feed that value / input). A value fed by an LFO is resolved at run time: `Step::dyn_nodes` (bit = node,
    64 at most), the engine's `dyn_fast_`. A delayed cable counts as fast.
  - The modules' block-rate readings: **Osc** pitch (input and modulation): a straight line of the increment over the block, its mean
    moved onto Simpson's estimate from the first, middle and last pitch (`dsp/phase.h pitch_line`: three `pitch_to_inc` a block
    instead of 32); a steady pitch is bit for bit as before. **OscEngines**: the line's mean, one increment a block, so the block
    keeps the engines' fast loops. **Lfo** rate: one rate a block. **Shaper** drive: the gain along a line (`ModRamp`). **Filter**
    cutoff: the straight-line check skipped (it already interpolated its coefficients). Vca and Mix4 keep the per-sample reading:
    it costs them an add a sample, a line would cost the same.
  - Found on the way: the plan compiler's working tables (about 30 KB) came from the fast heap at every rebuild; they now come from
    the bulk heap (`compile_plan(..., scratch)`). The Ritual Machine's section-switch test caught it: with the tables 6 KB larger, the
    synth's graph no longer fitted the fast heap after the Pads section (65 728 of 82 752 bytes); now 82 752.
  - Checked (tests/test_rates.cpp): the marks through a probe module (an envelope slow, an oscillator fast, a VCA that an oscillator
    moves fast, an LFO at 5 Hz slow, at 200 Hz or with an oscillator on its rate fast); a steady pitch bit for bit; the pitch read once
    a block against an exact double-precision oscillator, worst error in 20 ms windows, the per-sample reading's beside it (6 Hz
    vibrato of 8.8 semitones 7.12 / 7.27 cents, a 30 ms rise 1.41 / 1.37, a 50 ms drop 3.34 / 3.33: the window's limit on a sweeping
    pitch and the 1/256-semitone steps, the same for both); the Shaper's drive against the per-sample reading 72.6 dB. A null between
    two oscillators' renders is the wrong ruler: the phase sums every difference, and both readings null at only 24..27 dB against the
    exact oscillator. Every host test passes (library 146, Ritual Machine 118 + 218 UI, TechnoGen 33, SynthLab 2116 checks, Studio
    6777); the matrix's 96000/128 and 48000/256 fail the catalog F types' null as before this step (their wrapper's 64 frames).
  - **Measured on HWV1 (2026-11-15, `hwv1_bench_rm`, cycles a block, every value modulated by the same ramp):** read per sample ->
    once a block: OscEngines 6108 -> 1970, Lfo 3584 -> 1829, Osc 5293 -> 2986 (its pulse width and level stay per sample), Shaper
    2962 -> 2192, Filter 6254 -> 6114 (its interpolation is the cost). Unmodulated, against the committed engine built the same way:
    Shaper 2290 -> 2098 (its loops split per way the gain moves), Osc 1868 -> 2009, Lfo 1778 -> 1820, Filter 4835 -> 5089 with the
    same code (0xe48 against 0xe4c bytes): where a function lands in IRAM moves a module by about 5 %, the floor of these comparisons.
    The bench's console lost and spliced lines: `Serial.flush()` on the USB console can drop what waits; a pause after each line fixed it.
  - **The Ritual Machine whole (HWV1, 2026-11-15, the user's sound: MiOsc, Filter, Shaper, envelopes, Delay, Reverb; profiling build;
    cycles a block at 6 notes):** committed engine 102 107 (9 of 4140 blocks over budget), this step 104 472 (57; no DMA underrun in
    either). Shaper 13 721 -> 11 578, but Reverb, MiOsc, Delay and MasterOut, whose code did not change, 3..5 % slower. A/B builds
    found why: the compiler's scratch back in the fast heap changed nothing (103 271); the new engine core with the committed module
    files brought Reverb 23 619, MiOsc 20 546, Delay 8 918 back to the baseline (103 376 in all). **Code placement:** the module files
    grew (Osc's split loops about 3.4 KB), which moves every function linked after them in internal RAM, and their speed depends on
    where they land. This sound's modulations (cutoff, level) gain little from the step; the large savings need Osc pitch, LFO rate
    or OscEngines modulated.
  - **Then two engine fixes (same day):** the profiler timed `info()` with the module (the order of a call's arguments is not fixed;
    `info()` is a virtual call into flash): the time is taken first now. And `Engine::run` / `Engine::render` ran from flash: in IRAM
    now (`SC_HOT`, about 2.6 KB), the step loop no longer goes through the cache the PSRAM data shares. With both, same sound, 6 notes:
    committed engine 100 537 cycles a block (render 1035 / 1510 us avg / worst, 9 blocks over budget of 4140), this step 97 576
    (961 / 1272 us, 0 over). Listened to by the user: "same as before". `-falign-functions=16` was tried and not kept (no clear effect).
- **Step 2, both signal types in one graph (2026-11-16, host-tested; the board was off):** instead of "float buffers with every old
  module inside a converter" (the direction above: every q15 module would have paid two conversions a block during the whole port), the
  buffers are **typed**:
  - `ModuleInfo::sig` is `Sig::Q15` (the default: every module written before) or `Sig::F32`. Float is q15 / 32768: q15 -> float is
    exact, float -> q15 rounds (half away from zero) and clamps, NaN -> 0 (`dsp/block.h f_to_q15`), so a q15 value through float
    comes back bit for bit.
  - `Ports` keeps its size: each pointer array is a union (`in` / `fin`, `mod` / `fmod`, `out` / `fout`); `ProcessCtx::fsilence` is
    the float silence (an unplugged float input).
  - The plan gives a buffer its writer's type. A reader of the other type reads a converted copy: a `ToF` / `ToQ` step before the
    first such reader in the section, shared by the later ones (one made in the pre section serves the others). A mix is done in
    its reader's type (`MixF`: depth kUnity is 1.0, else depth / 32768; the live depth changes reach it). Delayed cables keep their
    writer's type (`CopyF`); their buffers are kBlock floats whatever the type and the engine moves a voice's pointers by bytes.
  - **A graph of one type has no conversion step and no float buffer**: the Ritual Machine, all q15, runs as before (its 118 engine
    tests unchanged). Two float modules in a row pass float blocks, unclamped.
  - **The catalog's F types are float modules now**: they read and write the engine's blocks in place (only a Pitch input is scaled,
    72 semitones to full scale -> octaves), no conversion and no clamp inside; a block longer than the catalog's 64 frames runs in
    pieces as the runner does. Their nulls against the float originals held or improved (Slew -65.9 -> -68.7 dB, Op -75.5 -> -77.7,
    Metal -78.5 -> -82.4 at 48 kHz / 32), and **the six rate / block configurations pass for the first time** (96000 / 128 and
    48000 / 256 failed since the F types came, from their 64-frame wrapper). The null test clips its float reference as the engine's
    q15 output does (Comp3 peaks at 1.08 at 96 kHz).
  - Checked (tests/test_signals.cpp): a float module between q15 ones changes nothing, bit for bit, and so does a float, float, q15,
    float chain; a one-type graph has no conversion and one oscillator read by three float modules is converted once; the float mix
    against the q15 one (unity cables: identical; other depths: within the q15 mix's own rounding, 2 LSB) and a live depth change;
    delayed cables of both types read the voice's own previous block (3 voices, float and q15 readers).
  - **Found on the way, an older bug:** a block of the pre section (a global module) read in the voice section could have its slot
    taken by a voice block made after its last reader; the voice section runs once per voice, so from the second voice on the readers
    read that other block (the test: wrong in 20 of 40 voice blocks). Such a block now lives to the end of the voice section. It
    concerned any graph where a global module feeds the voices (a global LFO on a voice's cutoff) with more than one voice playing.
  - **Measured on HWV1 (same day, SynthLab `hwv1_bench`):** the 28 F types 118 495 -> 88 744 cycles a block summed (-25 %, 660 ..
    2 025 a module); each one's host still costs 450 .. 980 (the note, the values, the defaults). The engine's conversion steps, a
    32-frame block: `ToF` 335, `ToQ` 717 as compiled C (FLOAT.S + MUL.S; a branch left in the other), then **202 and 300 with the
    FPU's scaled instructions** (FLOAT.S x, 15; ROUND.S x, 15 + CLAMPS; the loops in assembly, `dsp/block.h`; ties to even, NaN -> 0,
    checked on the board against the portable version: no difference). The Ritual Machine, all q15, at 6 notes: 97 628 cycles a
    block (the day before 97 576): nothing changed for it.
- **Single precision only on the audio thread (the user, 2026-11-16: "avoid double precision floats use only single precision";
  "convert all to single precision if no functionality is lost"):** the S3's FPU is single precision, a `double` operation is a
  library call. The firmware's object files were audited (their references to `__muldf3` and the like, and to libm's double
  functions): no `process()` used any, but the `set_param` / `update` of Env and Eg (the curve tables), Compressor, Eq3, Delay,
  Reverb, SpectralFx, Chorus, Ensemble, Granular and the Convolver's IR did, on the audio thread when a value changes, and the
  oscillator engines' tables at the first note. All converted; the engine library has no run-time double arithmetic left. Rules that
  keep the accuracy: `1 - exp(-x)` is `-expm1f(-x)`; a coefficient close to 1 is computed as its distance from 1 (`q31_from_f`,
  dsp/q.h: `0x7FFFFFFF - q31_from_f(d)`); a constant is the compiler's (`constexpr`); a biquad whose poles come close to z = 1 is
  not designed in float (the EQ's low shelf and peak are state-variable filters, its 6 kHz shelf a float biquad; the int64 design
  stays under `ENGINE_EQ_EXACT`). No test changed: the EQ against its double reference included; on the board the envelope's
  curve table is the double formula's point for point. Still double, off the audio thread: the applications' UI and graph
  building, the offline sample jobs (engine/offline).
- **Guideline 2 changes** with the port (float is the audio path's type in the modules that declare `Sig::F32`); for the q15 modules it
  stands with ADR-035's exception. Guideline 2 now also says: never `double` at run time in the engine.

### ADR-051: Hadamard, an 8-line FDN reverb beside the plate (Accepted 2026-11-19 at the user's request: "the Hadamard matrix reverb on the Ritual Machine, break up the symmetry, N = 8, mutually prime delay lengths, optimize it"; host-tested, not yet measured on the board)
Engine type 81 `T_HADAMARD` (`engine/modules/fx_hadamard.cpp`, parameters in `fx_modules.h`), the Ritual Machine's rack module HD. The plate
(Reverb, RV) stays. It grew from SynthLab's 4-line Room (`modular/modules.h` RoomM: four lines, a plain 4 x 4 Hadamard, the input on a row
of the matrix, one feedback gain from the mean length).
- **The symmetry, broken:** the feedback matrix is P . H8 . D (a permutation after H8, sign flips before it): orthogonal, so lossless,
  but neither symmetric nor its own inverse (H8's eigenvalues are only +1 and -1; this one's spread around the unit circle, smallest gap
  0.72 rad of the 0.785 possible, and no power of it is the identity). The eight delays are primes snapped from the size, each above the
  one before (`hadamard_delays`: distinct, so pairwise coprime at every size), and no pair is within 25 cents of a ratio p / q with
  p, q < 8 (571 .. 1361 tank samples at 22.05 kHz, 26 .. 62 ms). The two inputs join two different lines before the matrix; the two outputs
  are orthogonal sign patterns that are no row of H8. Two lines move with two slow sines (0.71 and 0.97 Hz, up to +-8 samples). The
  decay gain and the damping pole of each line come from its own length (Jot: every line loses the same dB per second, at the top as at
  the bottom). The lengths, the permutation and the signs were chosen by a search (scripted: lengths against simple ratios, matrices by
  their eigenvalue spread and order).
- **The cost:** the tank runs at half the sample rate (the plate's half-band in, cubic midpoint out); in passes of up to 16 tank samples,
  every line is longer than a pass, so each line's output for the pass was written before the pass starts: a line is read as one run
  (a pointer), the matrix runs over the pass with the eight values in registers, each line is written back as one run. All the lines
  share one power-of-two ring and one write pointer. A size change glides (at most 1/8 sample per sample), the moving lines read with
  linear interpolation; the others are integer runs. Everything per parameter change only. Read in the S3's instructions (xtensa g++
  -O2): a line read and damping 6.5 instructions a sample (two lines at a time, their two state chains overlapping), the matrix 55 a
  tank sample (10 loads, 32 adds, 10 stores, no spill), a line write 7, the in / out filters and the mix about 25: about 5 300
  instructions a 32-frame block, **estimated 6k cycles against the plate's 20.5k (mono, half rate)**, with stereo in and out. IRAM 3.2
  KB. Measured on the host: 0.53 against 1.94 us a block.
- **Memory:** 16 KB of int16 lines + 4 KB of float diffusers in the fast heap at 44.1 kHz (the ring is a power of two: 32 KB at 48 kHz).
- **Q15 ports, float inside:** its neighbours in the Ritual Machine's row M are q15 (Delay, the plate, MasterOut), and a Sig::F32 module
  there would add four conversions (~1.4k cycles); the conversions inside cost less (an int16 to float is one instruction). This is
  ADR-050's direction (float for recursive state, int16 storage) inside a q15 module: Guideline 2's exception, **still to be measured on
  the board**.
- **What it trades (built as chosen, open to the user's ears):** the top octave (the half-rate tank, as ENGINE_REVERB_HALF); the int16
  lines truncate towards zero, so a tail's last ~25 dB decay faster than its T60 and it ends in exact silence (no limit cycle on the last
  bit); Mod above 0 adds a little top-end damping (linear interpolation on two lines); a size change bends the pitch of the tail while
  it glides (as the plate's).
- **Measured on the host** (`framework/tests/test_hadamard.cpp`, all six rate / block configurations): T60 within 3 % (1 s: 61 dB/s,
  3 s: 20.3); L/R correlation 0.06 .. 0.31 from one input; the tallest mode of the late tail 11.7 .. 13.7 dB above the median (a noise
  spectrum: ~10); exactly silent after the input stops; no click at the largest size jumps; the wet level within 2.1 dB of the plate's
  for the same decay; the Ritual Machine's six knobs never rebuild the graph (`apps/ritual_machine/tests/engine/test_hadamard_rack.cpp`).
- **Options, not done (the user's choices):** a mono input (saves a decimator and two all-passes, ~10 %); float lines (+16 KB, no
  conversions); a cheaper or no input diffusion.

## Known limits and ideas for later

- Not hooked to the UI yet: the **Sampler** and **Granular** modules and the sample bank (stage 6 is engine-level and
  tested; the application needs a sample browser, a rack module type and loading from the TF card).
- **ESP32**: runs on the first prototype (ADR-035). Display, keyboard, knobs, I2S audio, power and serial debugging work; the TF card, the LED driver and a speaker-amp check are still open. Remaining performance work is listed in CONTINUE.md.
- q15 tail noise floor of the reverb (about -84 dBFS), the naive shapers (no anti-aliasing, ADR-013), the 512-point FFT
  (needs 1024 above 48 kHz), mono-only samples, no ADPCM.
- Block-rate envelopes; a cable into a parameter that the module reads once per block is stepped per block.
- Candidates: per-voice filter keytracking, LFO tempo sync, a patchable FX rack, bypassing idle effects to save CPU,
  PIE (SIMD) kernels for the S3 behind the existing block functions. (Bypassing idle effects was done in ADR-035.)

## Guidelines (enforced)

1. The audio path never calls `new`/`malloc`, takes a lock, or logs. *Why: determinism.*
2. No `float`/`double` in the audio path of a q15 module; floats only at init, control rate or in tests. *Why: bit-exact tests.* **Exception (ADR-035, user decision): the ESP32-S3 has a single-precision FPU; the filter tick and the vowel / dust filters use float32 where it measured 8x faster. Anywhere else, measure first.** **Since ADR-050: a module that declares `Sig::F32` computes in float32; and no `double` at run time anywhere in the engine (a `set_param` runs on the audio thread, a double operation is a library call on the S3): `float` functions and literals (`expm1f`, `1.0f`), `constexpr` for constants.**
3. Every saturating/rounding rule lives in `q.h`; modules do not hand-roll shifts. *Why: one place to get scaling right.*
4. Every DSP module ships with a host test (SNR vs float64 reference, plus stability at extreme parameters).
5. Time-based parameters are derived from `kSampleRate`/`kBlock`. *Why: ADR-004.*
6. Code is marked `[AUDIO]`, `[CONTROL]` or `[INIT]` when the context is not obvious.

## Roadmap

| Stage | Content | Status |
|---|---|---|
| 0 | Foundations: config, q15/q31 math, block kernels, arena, test harness | **done** |
| 1 | Util layer: tables (sin, exp2), phase/pitch, interpolation, smoothers, noise, DC blocker, soft clip | **done** (17 tests, 48k/32 and 44.1k/64) |
| 2 | Graph core: module interface, ports, plan compiler, buffer pool, modulation routing | **done** (28 tests; 48k/32, 44.1k/64, 48k/16) |
| 3 | DSP modules: oscillators, ZDF multipole filters, saturators, envelopes, LFO, VCA, mixer, ring/AM, audio-rate FM | **done** (42 tests, 5 rate/block configs) |
| 4 | FX base: delay line, allpass/comb, FFT + spectral effects | **done** (59 tests, 6 rate/block configs: `.\tools\host\build_engine_tests.ps1 -Matrix`) |
| 5 | Chorus, algorithmic reverb (reusing stage 4) | **done** (66 tests, 6 rate/block configs) |
| 6 | Sampler with streaming/pre-cache for TF card / PSRAM / flash | **done** (76 tests, 6 rate/block configs) |
| 7 | Integration: threading, DX7 voice, rack mapping, FX tabs, SDL audio, AMY removed, new build | **done** (89 tests, 6 rate/block configs; simulator builds and runs; not yet listened to) |
| 8 | Sampler in the UI (sample browser, rack module, TF-card loading); ESP32 bring-up and CPU measurement | next |

## Budget (measured on the ESP32-S3 prototype, see ADR-035)

| Item | Budget | Measured |
|---|---|---|
| CPU per sample, one core, 240 MHz, 48 kHz | 5000 cycles total (160000 per 32-frame block) | startup patch (4 oscillator engines + filter, mono delay, half-rate reverb): idle 30k, 1 voice 60k, 3 voices 119k, 6 voices 208k per block (130 %) |
| Block buffer (q15, 32 frames) | 64 B each | n/a |
| Voice state | tbd at stage 2/3 | n/a |
| Full subtractive patch, 8 voices (Osc+Env+Filter 2 sections+VCA, LFO cabled to cutoff), 48k/32 | 5000 cycles/sample/core on the S3 | 1.5 % of real time on a PC (about 10 us per 667 us block); NOT representative of the S3, measure on hardware |
| Tables in flash | | sine 2 KB, exp2 1 KB, tan 0.9 KB, tanh 2 KB, FFT twiddles + bit reversal + window 3 KB, CORDIC 80 B |
| Reverb (Dattorro, 48 kHz) | | full rate 91 KB fast + 19 KB bulk, 38k cycles per block; half-rate tank 49 KB fast + 9 KB bulk, 20.5k cycles |
| Hadamard (8-line FDN, ADR-051, 44.1 kHz) | | 16 KB fast (lines) + 4 KB fast (diffusers), stereo; ~5 300 instructions per block, estimated 6k cycles: **not measured on the board** |
| SpectralFx (STFT 512) | | about 20 KB fast per instance |
| Delay (1 s) | | stereo 192 KB bulk, 12.4k cycles per block; mono 96 KB, 8.4k |
| Convolver (Cab / Body, stereo) | | ~14 KB fast; 7.9k / 10.0k / 14.2k / 22.3k cycles per block at 64 / 128 / 256 / 512 taps (PIE kernel, 2026-10-09) |
| Sampler | | per voice 32 KB ring (bulk) + per sample about 16 KB head + 12 KB per slice head + tail |

## Open questions

- Stage 1: table sizes (flash vs accuracy), pitch resolution, smoother shapes.
- Stage 2: modulation matrix shape (per-voice vs global sources, depth ranges in q15), parameter smoothing policy.
- Stage 3: filter topology in q15/q31 (TPT SVF vs ladder), oversampling for saturators.
- Stage 6: cache policy, sample format (raw q15 / ADPCM), which thread does I/O.
