#pragma once
// More effects. All global scope and stereo (ins L, R; outs L, R) except Comb (a voice-scope processor). Parameters are int32 in the
// units given below; see framework/docs/DESIGN.md (ADR-031) for the choices.
#include "engine/core/command_queue.h"
#include "engine/core/module.h"

namespace sc {

enum Fx2Type : int { T_PHASER = 61, T_FLANGER, T_TREMOLO, T_COMP, T_EQ3, T_SHIFTER, T_CONV, T_COMB,
                     // per-voice (mono: in 0 / out 0, same parameters) versions of the cheap ones, for a branch of the rack before its Para point (ADR-041)
                     T_PHASER_V = 74, T_FLANGER_V, T_TREMOLO_V, T_COMP_V, T_EQ3_V, T_SHIFTER_V };

// Phaser: 2..8 first-order all-pass stages (stages 1..4 = 2, 4, 6, 8) swept by a triangle LFO (R channel 90 degrees ahead).
//   rate  pitch units relative to 1 Hz (12 * 256 per octave)     depth q15 (x 4 octaves of sweep)     center pitch units (MIDI * 256)
//   feedback q15 signed     mix q15 (0.5 = deepest notches)
enum { PHS_RATE, PHS_DEPTH, PHS_CENTER, PHS_FEEDBACK, PHS_STAGES, PHS_MIX, PHS_SYNC, PHS_N };        // ..._SYNC: a sweep in a note length (core/tempo_sync.h; 0: the rate); the stereo ones follow the clock's place

// Flanger: a modulated delay of the input with feedback.   delay 1/16 ms (center, 0.5 .. 10 ms)   depth q15 (fraction of the delay)
//   rate like the phaser     feedback q15 signed     mix q15 (wet added to the dry signal)
enum { FLG_RATE, FLG_DEPTH, FLG_DELAY, FLG_FEEDBACK, FLG_MIX, FLG_SYNC, FLG_N };

// Tremolo / auto-pan.   rate like the phaser   depth q15   shape 0 sine, 1 triangle, 2 soft square   mode 0 tremolo (both channels), 1 auto-pan
enum { TRM_RATE, TRM_DEPTH, TRM_SHAPE, TRM_MODE, TRM_SYNC, TRM_N };

// Compressor (stereo linked, feed-forward peak detector).   threshold dB (-60 .. 0)   ratio x10 (10 .. 200)   attack ms   release ms
//   makeup dB (0 .. 24)   mix q15 (parallel compression)   keyhp Hz (0 = off; a one-pole high-pass on what the detector hears)
// A sidechain: the Compressor has a key input after the signal's (stereo: in 2, 3; per voice: in 1). With something plugged into it the detector
// listens to that and the gain it finds is applied to the signal (a kick ducks a bass); unplugged, to the signal itself, as before.
enum { CMP_THRESH, CMP_RATIO, CMP_ATTACK, CMP_RELEASE, CMP_MAKEUP, CMP_MIX, CMP_KEYHP, CMP_N };

// 3-band EQ: low shelf (150 Hz), peaking mid, high shelf (6 kHz).   gains in 1/10 dB (+-15 dB)   midf pitch units
enum { EQ_LOW, EQ_MID, EQ_MIDF, EQ_HIGH, EQ_N };

// Ring modulator / frequency shifter.   mode 0 ring, 1 shift up, 2 shift down   freq pitch units relative to 1 Hz   mix q15
enum { SFT_MODE, SFT_FREQ, SFT_MIX, SFT_N };

// Convolver (short impulse response, direct form, stereo): built-in cabinets and body resonances, or any IR, played from set_blob.
//   ir / length: what the mapper asked for (the module plays the IR it last received whole, see ConvBlob)     mix q15
//   level q15 (output trim, 0.5 = unity of the normalised IR)
// The IR is computed at control time (conv_builtin_ir: double maths, too slow for the audio thread on the S3) and sent in ConvBlob chunks;
// the module switches IR and length together when the last chunk has arrived. Until then it plays the 1x12 cab at 256 taps (from init).
// On the ESP32-S3 the dot products run on PIE (pie_conv2_s16 in fft_s3.S, 8 multiply-adds per instruction), bit-identical to the C path.
enum { CNV_IR, CNV_LENGTH, CNV_MIX, CNV_LEVEL, CNV_N };
enum { CNVIR_CAB_1X12, CNVIR_CAB_4X12, CNVIR_CAB_BRIGHT, CNVIR_CAB_DARK, CNVIR_ACOUSTIC, CNVIR_VIOLIN, CNVIR_DRUM, CNVIR_PHONE, CNVIR_CUSTOM, CNVIR_COUNT };
constexpr int kConvMaxTaps = 512;
constexpr int kConvChunk = 120;
// One chunk of an IR of `total` taps: taps [start, start + count). The IR becomes active when a chunk ends at `total`.
struct ConvBlob { uint16_t start, count, total, pad; int16_t tap[kConvChunk]; };
static_assert(sizeof(ConvBlob) <= kCmdBlobMax, "a chunk must fit in one command");
// The built-in IR `which` (CNVIR_*) at `len` taps (16 .. 512) as the q15 taps the Convolver plays, into out[kConvMaxTaps] (zeros after len).
// Control time only: double maths, about 5 KB of stack.
void conv_builtin_ir(int which, int len, int16_t *out);
// Fills `out` with the chunks that send `n` taps (n <= kConvMaxTaps); returns how many (at most 5).
int conv_blobs(const int16_t *taps, int n, ConvBlob *out);

// Comb (voice scope): in 0 audio, in 1 pitch CV; out 0. A tuned feedback comb (resonator) that follows the key.
//   tune pitch units (the note plays at `tune` + CV)   feedback q15 signed (negative = odd harmonics only)   damp cutoff pitch units
//   interval semitones of a second comb added to the first (0 = off)   mix q15
enum { CMB_TUNE, CMB_FEEDBACK, CMB_DAMP, CMB_INTERVAL, CMB_MIX, CMB_N };

// Gain (the user, 2026-11-29: "a simple gain module"): out = in x level x trim. The level is what a modulator moves (a VCA: ducking, tremolo,
// a gate); its cable adds to it (full scale = the whole 0 .. 1 range), clamped, a line over the block for a slow source (no zipper), per
// sample for a fast one (amplitude modulation). Trim is a fixed gain after it. About 3 cycles a sample unmodulated, 5 modulated.
//   level q15 (0 .. 1)     trim 1/10 dB (-24 .. +24 dB)
constexpr int T_GAIN = 84, T_GAIN_V = 85;
enum { GAIN_LEVEL, GAIN_TRIM, GAIN_N };

// Glitch (stereo, global; 2026-11-29): a buffer that keeps the last second of its input; while Act is on (its value plus its cable at
// the block's end, at least one half: a macro, a key, an LFO, a sequencer lane) it plays one of three things instead of the input:
//   Repeat   the last `div` of sound before Act, looped (a beat repeat; each pass `decay` quieter)
//   Reverse  the same slice backwards, looped
//   Stop     the live sound slowed to a halt over `div` (a tape stop), then silence
// `div` is a length of the machine clock's beat (Transport::mbpm, running or not): GLITCH_DIVS below, at most a second. A Repeat or a
// Reverse reads the new length at the end of each pass (a roll: 1/8 -> 1/16 -> 1/32 while held). Each pass fades in and out over
// about 1.3 ms, and Act fades the glitch in and out over the same, so nothing clicks. Mix blends it with the input (a cable moves it).
//   mode GLTM_*     act q15     div 0 .. GLITCH_DIVS - 1     mix q15     decay q15 (per pass)
constexpr int T_GLITCH = 86;
enum { GLT_MODE, GLT_ACT, GLT_DIV, GLT_MIX, GLT_DECAY, GLT_N };
enum { GLTM_REPEAT, GLTM_REVERSE, GLTM_STOP };
constexpr int GLITCH_DIVS = 10;     // 1/2 1/4 1/4T 1/8 1/8T 1/16 1/16T 1/32 1/32T 1/64 (of a whole note; 1/4 = a beat)
constexpr int kGlitchMaxMs = 1000;

// Limiter (2026-12-08): the input raised by the drive, its peaks held under the ceiling. No look-ahead (no latency, so it can sit in a
// branch mixed with a dry one): the gain follows a peak envelope that takes a peak at once (no sample goes over the ceiling), holds it
// 25 ms (a held bass note's gain stays put through its cycles: no harmonics), then comes back up with the release. Stereo linked (one gain for both channels). The drive takes a cable (LIM_DRIVE): full scale = kLimiterModDb, read once
// a block and ramped over it. Float maths; a division only on the samples that push the gain down.
//   drive 1/10 dB (0 .. 240)     ceiling 1/10 dB (-240 .. 0)     release ms (5 .. 2000)
constexpr int T_LIMITER = 87, T_LIMITER_V = 88;
enum { LIM_DRIVE, LIM_CEIL, LIM_RELEASE, LIM_N };
constexpr int kLimiterModDb = 24;

// Transient shaper (the user pick of 2026-12-23: "a good dynamic tool"; stereo linked, global, and a mono per-voice version). Two peak followers of the
// input, a fast one and a slow one: where the fast one rises above the slow one an attack is passing, where it falls under it the sound is dying away.
// Their ratio (in octaves, from a log table) is what the shaper works on, so it does not depend on the level (a quiet hit is shaped as a loud one is):
//   gain (octaves) = ATTACK x (the fast over the slow, when above) x 0.5 + SUSTAIN x (the slow over the fast, when above) x 2, each at 100 %,
// held between -4 and +2 octaves (-24 .. +12 dB), smoothed over 0.7 ms, then the output trim. A steady tone has the same level on both followers: it passes untouched.
// Attack and sustain take a cable (TSH_ATTACK, TSH_SUSTAIN): full scale = +-100 %, read once a block.
//   attack % (-100 .. 100)   sustain % (-100 .. 100)   speed 0 Fast, 1 Mid, 2 Slow (fast follower attack / release 0.3 / 8, 0.5 / 16, 1 / 30 ms; the slow one 8 / 60, 15 / 120, 30 / 250 ms; the fast release is long enough to ride over a bass note's cycles)   out 1/10 dB (-120 .. 120)
constexpr int T_TRANSIENT = 107, T_TRANSIENT_V = 108;
enum { TSH_ATTACK, TSH_SUSTAIN, TSH_SPEED, TSH_OUT, TSH_N };

// Scope (a live view of a cable, 2026-12-26): the signal passes through untouched. The module is the place of the engine's tap (Engine::set_tap: the node's
// first output, 1024 samples) that the Ritual Machine's page draws; stereo (the left one is shown) global, and a mono per-voice one.
constexpr int T_SCOPE = 109, T_SCOPE_V = 110;
enum { SCP_N = 0 };

// Looper (a live loop, 2026-12-26): a stereo global module that records what reaches it and plays it back over the input, locked to the machine clock.
//   mode 0 Clear (the loop is gone, the input passes)   1 Rec (waits for the next bar line when the clock runs, records `length`, then plays the loop; the clock
//   stopped: starts at once)   2 Play (the loop over the input; nothing recorded: the input alone)   3 Dub (Play, and the input is added to the loop: the old
//   loop keeps `feedback` of itself at each pass; with no loop it is a Rec).   length 0..3: 2, 4, 8, 16 beats (half a bar .. 4 bars) at the tempo it was
//   recorded at, at most kLooperMaxMs (3 s: a longer one is shortened, and then runs on its own, off the bars).   level: the loop's share of the output.
// The loop is the module's: a rebuild of the graph that keeps the module keeps the loop (found on the board: a new `patch` with the same Looper still has the old one); a new Looper starts empty.
constexpr int T_LOOPER = 111;
enum { LPR_MODE, LPR_LENGTH, LPR_LEVEL, LPR_FEEDBACK, LPR_N };
enum { LPRM_CLEAR, LPRM_REC, LPRM_PLAY, LPRM_DUB };
#ifndef ENGINE_LOOPER_MS
#define ENGINE_LOOPER_MS 3000           // the longest loop; two buffers of this length (576 KB at 48 kHz) in the bulk heap: the prototype's has 1.7 MB in all
#endif
constexpr int kLooperMaxMs = ENGINE_LOOPER_MS;
// [any thread] what the Looper that rendered last is doing: LPRS_* in the low byte, where it is in its loop 0..100 % in the next one (the page shows it). 0: none.
enum { LPRS_NONE, LPRS_IDLE, LPRS_ARMED, LPRS_REC, LPRS_PLAY, LPRS_DUB };
uint32_t looper_state();

void register_fx2_modules(Registry &reg);

}  // namespace sc
