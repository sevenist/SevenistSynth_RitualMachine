#pragma once
// Synth modules built on the dsp/ kernels. Type ids and parameter indexes for graph builders.
//
// Conventions (see ADR-011): a parameter cable (`mod[p]`) is a bipolar q15 signal, full scale = +-1.0, added to
// the parameter's base value after scaling by the module's own range parameter where the unit is not q15.
// Pitch-like values (pitch, cutoff) are in 1/256 semitone, as MIDI note * 256. Pitch CV: see builtin.h.
#include "engine/core/module.h"
#include "engine/modules/builtin.h"

namespace sc {

enum SynthType : int {
    T_OSC = 32, T_ENV, T_LFO_V, T_LFO_G, T_FILTER_V, T_FILTER_G, T_VCA_V, T_VCA_G,
    T_MIX4_V, T_MIX4_G, T_MULT_V, T_MULT_G, T_SHAPER_V, T_SHAPER_G, T_CONST_V, T_CONST_G,
    T_EG = 59,                                      // multi-stage envelope (see Eg)
    T_ENV_G = 71,                                   // Env in global scope (the paraphonic mode's shared envelopes)
    T_OSC_G = 51,                                   // the oscillator in global scope (drones, audio-rate sources for FX tests)
};

// Osc: in 0 pitch CV (added to `pitch`), out 0.   mod: pitch (+-pitch_mod), pw, level
// quality (saw / pulse / triangle only): 0 = PolyBLEP (dsp/osc.h), 1 = Mip (band-limited tables, dsp/wavetables.h: the cleanest at high notes, a little dearer), 2 = Naive (cheapest, aliases)
enum { OSC_WAVE, OSC_PITCH, OSC_PW, OSC_LEVEL, OSC_PITCH_MOD, OSC_QUAL, OSC_FINE, OSC_PSNAP, OSC_N };   // OSC_FINE: a modulation input only (cents); OSC_PSNAP: 1 = the Pitch modulation snaps to semitones
enum { WAVE_SINE_, WAVE_SAW_, WAVE_PULSE_, WAVE_TRI_, WAVE_NOISE_, WAVE_SAW_DOWN_ };

// Env (ADSR with hold, start level and curves): in 0 gate, out 0 in 0..1.   times in ms, sustain / start q15, curves q15 (-1..+1, see dsp/curve.h:
// +: fast start slow end, 0: line, -: slow start fast end). Every segment lasts exactly its time.
enum { ENV_ATTACK, ENV_DECAY, ENV_SUSTAIN, ENV_RELEASE, ENV_HOLD, ENV_START, ENV_A_CURVE, ENV_D_CURVE, ENV_R_CURVE, ENV_N };

// Eg (four breakpoints): t1 l1 c1 .. t4 l4 c4 (time ms, 0 = unused / level q15 / curve q15), then sustain (points played before holding, 1..4),
// release ms, release curve, oneshot (1 = ignores the gate and always plays out).
enum { EG_T1, EG_L1, EG_C1, EG_T2, EG_L2, EG_C2, EG_T3, EG_L3, EG_C3, EG_T4, EG_L4, EG_C4, EG_SUSTAIN, EG_RELEASE, EG_RCURVE, EG_ONESHOT, EG_N };

// Lfo: out 0 (bipolar, or 0..1 when unipolar).   rate in pitch units (1/256 semitone) relative to 1 Hz,
//      so 12*256 = one octave above 1 Hz.   mod: rate (+-rate_mod)
enum { LFO_SHAPE, LFO_RATE, LFO_LEVEL, LFO_UNIPOLAR, LFO_RATE_MOD, LFO_SYNC, LFO_N };      // sync: a cycle in a note length (core/tempo_sync.h; 0: rate). The shared one follows the clock's place, a voice's starts with its note
enum { LFOS_SINE, LFOS_TRI, LFOS_SAW_DOWN, LFOS_SAW_UP, LFOS_SQUARE, LFOS_SH };

// Filter: in 0, out 0.   sections 1..4 = 12..48 dB/oct.   res: q15 0..1 (Q boost on the last section)   mod: cutoff
// algo: the TPT SVF (mode, sections), or one of the lighter low-passes (mode / sections ignored; res 0..1 is their own resonance):
//   LP6     one-pole, 6 dB/oct, no resonance                 ~10 cycles per sample on the S3
//   LADDER  4 one-poles + resonance feedback + soft clip     24 dB/oct, Moog-like (not zero-delay: tuning approximate up high)
//   CHAM    Chamberlin state-variable LP, 12 dB/oct          the cutoff stops at about fs / 6 (stability)
// The light ones compute their coefficient at both ends of the block and interpolate (no exact per-sample path for audio-rate cutoff FM).
// fm_q: the SVF under fast cutoff modulation (audio-rate FM: an oscillator aimed at the cutoff). EXACT computes the coefficients every
// sample (about 300 cycles a sample on the S3); EVERY2 / EVERY4 at every 2nd / 4th sample, exact there and interpolated linearly in between
// (stable: an interpolated set is a contraction too), which smooths the cutoff's movement above about fs / 8 / fs / 16. A quality trade.
// clip: what happens above full scale. The filter runs in float, its output is q15, and a full-scale saw asks for 3 .. 9 dB more than that
// as soon as it resonates (framework/docs/DESIGN.md ADR-014).
//   HARD  cut off at full scale
//   SOFT  untouched up to -3 dB, then a rounded knee (tanh) that reaches full scale at about +5 dB
//   ROOM  the input turned down as the resonance goes up (low-pass and high-pass: by about what a saw's peak gains, up to 9 dB), then SOFT
enum { FLT_MODE, FLT_SECTIONS, FLT_CUTOFF, FLT_RES, FLT_CUT_MOD, FLT_ALGO, FLT_FM_Q, FLT_CLIP, FLT_N };
enum { FLTC_HARD, FLTC_SOFT, FLTC_ROOM };
enum { FLTM_LP, FLTM_BP, FLTM_HP, FLTM_NOTCH, FLTM_AP };      // AP: all-pass, x - 2k bp (flat level, phase 0..-360 degrees per section)
enum { FLTA_SVF, FLTA_LP6, FLTA_LADDER, FLTA_CHAM };
enum { FLTQ_EXACT, FLTQ_EVERY2, FLTQ_EVERY4 };

// Shaper (naive, no anti-aliasing: ADR-013): in 0, out 0.   drive (the gain in) and out (the gain on the wet signal) in 1/256 octave,
// drive -2..+6 octaves, out -4..+2.   mod: drive.   After the mode's curve a lo-fi stage: rate (the sample-and-hold's rate, 12 * 256 * log2(Hz),
// fractional; at or above the sample rate: off), then bits (1..16; 16: off). LOFI: no curve (the gain in, clipped), only that stage.
enum { SHP_MODE, SHP_DRIVE, SHP_MIX, SHP_BITS, SHP_DRIVE_MOD, SHP_OUT, SHP_RATE, SHP_AUTO, SHP_N };   // drive_mod: octaves of gain at full-scale modulation
enum { SHPM_TANH, SHPM_CLIP, SHPM_FOLD, SHPM_LOFI, SHPM_TUBE, SHPM_TAPE, SHPM_DIODE, SHPM_CHEB, SHPM_RECT,
       SHPM_SOFT, SHPM_FUZZ, SHPM_TRI, SHPM_CROSS, SHPM_WRAP, SHPM_N };
// SOFT: x / (1 + |x|), a knee gentler than tanh's.  FUZZ: x3, hard, the negative half at 0.55, nothing under 0.05 (tails cut).  TRI: a triangle folder (FOLD's
// brighter sibling).  CROSS: a dead zone of 0.1 round zero (crossover distortion).  WRAP: over full scale it wraps round (overflow).
// auto 1: the wet signal is brought back to the input's level by a table of each curve's gain against the drive, for a sine at -12 dBFS (kShaperAuto): no
// follower, so no pumping. It follows the drive and its slow modulation (a line over the block), not an audio-rate one.
// TUBE: biased tanh (even harmonics).  TAPE: tanh followed by a gentle high cut.  DIODE: soft on the positive half, harder and smaller on the
// negative half.  CHEB: Chebyshev T3 + T5 (odd harmonics at an exact ratio).  RECT: full-wave rectifier (octave up).  DECIM: sample-rate
// reduction by `drive` (1x .. 16x hold) plus the bit depth.  The asymmetric ones go through a DC blocker.

// Follower (envelope follower): in 0 audio (the sum of its cables), out 0 its level, 0 .. 1 (never negative), a control signal. A peak
// detector: |in| followed in `attack` ms while it rises and `release` ms while it falls (one-pole, the time to 63 %), times `gain`, at
// most 1. Integer only (Q30 state): about 6 cycles a sample.   attack, release ms (1 .. 5000)   gain Q8 (256 = x1; 16 .. 4096)
constexpr int T_FOLLOW_V = 82, T_FOLLOW_G = 83;
enum { FOL_ATTACK, FOL_RELEASE, FOL_GAIN, FOL_MODE, FOL_THRESH, FOL_N };   // FOL_MODE 1: a comparator (a gate); FOL_THRESH: its level, Q15

// KeyMap (the note follower): in 0 a pitch CV (NoteIn's, or GateIn's for the newest key), out 0 = (key - centre) / span, -1 .. +1 (bipolar:
// the keys under the centre go negative), a control signal read where the CV ends the block, so a glide is followed. centre: a note (0 .. 127,
// 60 = C4), span: the semitones from the centre to full scale (6 .. 120). A cable's depth then says how far a target moves over that span.
constexpr int T_KEYMAP_V = 91, T_KEYMAP_G = 92;
enum { KEY_CENTRE, KEY_SPAN, KEY_N };

// Random: in 0 a gate (Note: a new value on each rising edge; Step / Smooth: unused, the voice starts on a new value), out 0 -1 .. +1 (or 0 .. 1).
//   STEP    a new random value `rate` times a second, held            SMOOTH  the same, with a straight line from one value to the next
//   NOTE    a new value on every key (per voice: each voice its own)   NOISE   white noise, a new value every sample (rate unused)
// slew: a one-pole low-pass of the result (ms, 0 = off): rounds the steps, or darkens the noise. Each instance has its own seed.
constexpr int T_RANDOM_V = 93, T_RANDOM_G = 94;
enum { RND_MODE, RND_RATE, RND_SLEW, RND_UNIPOLAR, RND_SYNC, RND_N };    // sync: a new value every note length (core/tempo_sync.h; 0: rate)
enum { RNDM_STEP, RNDM_SMOOTH, RNDM_NOTE, RNDM_NOISE };

// Slew / Math / Func / Range: modulation in, modulation out, a lag and three bits of arithmetic (the modular catalog's modules of the same names,
// framework/modular/modules.h). Their inputs are VALUES: each input is a parameter's base plus whatever cables add to it (a modulator aimed
// at it), so several sources sum and nothing wired is a constant. Signals are +-1.0 (q15 full scale); a cable's depth up to +-2 (the sum
// may go to +-2 inside, the output is clamped at +-1). All the base values are Q12 (4096 = 1.0). The output is fast when a wired input is.
//   Slew   in: IN. rise / fall: 0.1 ms units (1 .. 100000). mode: 0 Exp (rise / fall = the time to 99 % there), 1 Lin (the time a whole 1.0 takes).
//   Math   in: A, B. op: A+B, A-B, AxB, Min, Max, Mean, |A-B|, A>B (1 or 0).
//   Func   in: IN. fn: Abs, Neg, 1-x, x^2, x^3, Sqrt (sign kept), Sign, Rect+, Rect-, Quant (nearest), Floor, Wrap (into 0..1); steps: a unit's divisions.
//   Range  in: IN. InLo..InHi onto OutLo..OutHi, curve -100 .. 100 % (0 a line; + slow then fast), clamp 0 / 1 (inside OutLo..OutHi).
constexpr int T_SLEW_V = 97, T_SLEW_G = 98, T_MATH_V = 99, T_MATH_G = 100, T_FUNC_V = 101, T_FUNC_G = 102, T_RANGE_V = 103, T_RANGE_G = 104;
enum { SLW_IN, SLW_RISE, SLW_FALL, SLW_MODE, SLW_N };
enum { MTH_OP, MTH_A, MTH_B, MTH_N };
enum { MTHO_ADD, MTHO_SUB, MTHO_MUL, MTHO_MIN, MTHO_MAX, MTHO_MEAN, MTHO_DIFF, MTHO_GT, MTHO_N };
enum { FNC_FN, FNC_STEPS, FNC_IN, FNC_N };
enum { FNCF_ABS, FNCF_NEG, FNCF_INV, FNCF_SQUARE, FNCF_CUBE, FNCF_SQRT, FNCF_SIGN, FNCF_RECT_POS, FNCF_RECT_NEG, FNCF_QUANT, FNCF_FLOOR, FNCF_WRAP, FNCF_N };
enum { RNG_INLO, RNG_INHI, RNG_OUTLO, RNG_OUTHI, RNG_CURVE, RNG_CLAMP, RNG_IN, RNG_N };

// Quant (a pitch quantizer): modulation in, the same snapped to the notes of a scale. The input +-1.0 stands for +-SPAN semitones (a cable's
// +-2 sum too); the nearest allowed semitone is found, the output is that over SPAN again. So the target must be driven at SPAN semitones for
// the notes to come out in key (the rack feeds it the Dpth of its target when the app's Span is Auto).
//   in: IN. scale: the notes as bits (bit 0 = the root; 0xFFF every semitone). root: 0..11 semitones the scale is moved up. mode: 0 Near (a tie goes
//   down), 1 Down, 2 Up. span: Q12 semitones (4096 = 1 st, 1 .. 96 st).
constexpr int T_QUANT_V = 105, T_QUANT_G = 106;
enum { QNT_SCALE, QNT_ROOT, QNT_MODE, QNT_SPAN, QNT_IN, QNT_N };
enum { QNTM_NEAR, QNTM_DOWN, QNTM_UP, QNTM_N };

// Vca: in 0, out 0 = in * (level + mod[0]).   Const: out 0 = value.   Mult: out = in0 * in1.   Mix4: sum of 4 weighted ins
enum { VCA_LEVEL };
enum { CONST_VALUE };

void register_synth_modules(Registry &reg);

}  // namespace sc
