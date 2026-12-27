#include "engine/core/tempo_sync.h"
#include "engine/modules/synth_modules.h"
#include <cmath>
#include <cstring>
#include "engine/dsp/block.h"
#include "engine/dsp/curve.h"
#include "engine/dsp/interp.h"
#include "engine/dsp/osc.h"
#include "engine/dsp/phase.h"
#include "engine/dsp/smooth.h"
#include "engine/dsp/svf.h"
#include "engine/dsp/util.h"
#include "engine/dsp/wavetables.h"

namespace sc {
namespace {

constexpr int32_t kSemi = 256;                       // pitch units per semitone (12 * 256 = one octave)

inline int32_t scaled(q15 m, int32_t range) { return static_cast<int32_t>((static_cast<int64_t>(m) * range) >> 15); }

/* ------------------------------------------------------------------ Osc */

// A band-limited sample beside an edge: a handful of samples a cycle, so out of line, one copy for every loop (in internal RAM: SC_HOT).
SC_HOT __attribute__((noinline)) q15 saw_at_edge(uint32_t ph, uint32_t inc) { return osc_saw(ph, inc); }
SC_HOT __attribute__((noinline)) q15 pulse_at_edge(uint32_t ph, uint32_t inc, uint32_t pw17) { return osc_pulse(ph, inc, pw17); }
SC_HOT __attribute__((noinline)) q15 tri_at_edge(uint32_t ph, uint32_t inc) { return osc_tri(ph, inc); }
// The same away from the edges (what osc_saw / osc_tri give there)
SC_INLINE q15 saw_naive(uint32_t ph) { return static_cast<q15>(static_cast<int32_t>(ph >> 16) - 32768); }
SC_INLINE q15 tri_naive(uint32_t ph) {
    return static_cast<q15>(ph < 0x80000000u ? 32767 - static_cast<int32_t>(ph >> 15) : static_cast<int32_t>(ph >> 15) - 98303);
}

// Everything but the scope: one copy of the loops for the voices' oscillator and the global one (they are in internal RAM).
class OscBase : public Module {
public:
    bool init(Memory &) override { a4_ = inc_a4(); return true; }
    void reset() override { ph_ = 0; pwg_.reset(); }
    void retrigger() override {}                                           // (the phase runs on: a restart at 0 is a step)
    void set_param(int idx, int32_t v) override {
        switch (idx) {
            case OSC_WAVE: wave_ = v; break;
            case OSC_PITCH: pitch_ = v; break;
            case OSC_PW: pw_ = static_cast<q15>(v); break;
            case OSC_LEVEL: level_ = static_cast<q15>(v); break;
            case OSC_PITCH_MOD: pmod_ = v; break;
            case OSC_QUAL: qual_ = v; break;
            case OSC_PSNAP: snap_ = v != 0; break;
        }
    }
    SC_HOT void process(const ProcessCtx &ctx, const Ports &p) override {
        const int n = ctx.frames;
        const q15 *cv = p.in[0], *mp = p.mod[OSC_PITCH], *mw = p.mod[OSC_PW], *ml = p.mod[OSC_LEVEL];
        mf_ = p.mod[OSC_FINE];
        // ADR-050: a pitch that only slow sources move (the note and its glide, envelopes, LFOs under 100 Hz) follows a straight line of
        // the increment over the block (dsp/phase.h pitch_line): three pitch_to_inc a block instead of one a sample. A steady pitch gives
        // the same increment as before, bit for bit (its line's step is 0).
        const bool slow = n > 1 && slow_in(p, 0) && (!mp || slow_mod(p, OSC_PITCH)) && (!mf_ || slow_mod(p, OSC_FINE));
        const bool varying = !slow && (mp || mf_ || cv[0] != cv[n - 1]);
        uint32_t inc = pitch_to_inc(pitch_ + scaled(cv[0], kPitchCvSpan), a4_);
        uint32_t dinc = 0;
        if (slow) {
            auto at = [&](int i) { return pitch_ + scaled(cv[i], kPitchCvSpan) + pitch_mod_read(mp, pmod_, snap_, mf_, i); };
            int32_t d;
            pitch_line(at(0), (at(n / 2 - 1) + at(n / 2)) / 2, at(n - 1), n, a4_, &inc, &d);
            dinc = static_cast<uint32_t>(d);
        }
        // The PW knob glides (about 3 ms, dsp/smooth.h BlockGlide) along a line over the block, added to the PW cable: a knob's step moved
        // the falling edge at once, past the phase without its band-limiting, a coloured click (the user, 2026-12-09)
        pwv_ = pwg_.next(pw_, n);
        q15 pwl[kBlock];
        if (pwg_.moving() && wave_ == WAVE_PULSE_ && n <= kBlock) {
            auto l = pwg_.line(n);
            for (int i = 0; i < n; i++) pwl[i] = sat16(l.next() - pwv_ + (mw ? mw[i] : 0));
            mw = pwl;
        }
        if (varying || ml) general(n, cv, mp, mw, ml, p.out[0], varying, inc, dinc);
        else steady(n, mw, p.out[0], inc, dinc);
    }
private:
    // Neither a per-sample pitch nor a moving level (the usual case): one tight loop per wave.
    SC_HOT void steady(int n, const q15 *mw, q15 *out, uint32_t inc, uint32_t dinc) {
        // (the phase and the settings in locals: a store to `out` could alias a member, the compiler would reload them every sample)
        uint32_t ph = ph_;
        const q15 lv = level_;
        if (qual_ != 0 && wave_ != WAVE_SINE_ && wave_ != WAVE_NOISE_) {     // table / naive waves (the table band is chosen once per block)
            const bool mip = qual_ == 1;
            if (wave_ == WAVE_PULSE_) {
                if (mip) ph = table<WT_PULSE, true>(n, out, ph, inc, dinc, mw, lv, 0);
                else ph = table<WT_PULSE, false>(n, out, ph, inc, dinc, mw, lv, 0);
            } else if (mip) {                                                // (the triangle's table or the saw's: the same loop)
                ph = table<WT_SAW, true>(n, out, ph, inc, dinc, nullptr, lv, wave_ == WAVE_SAW_DOWN_ ? -1 : 0);
            } else if (wave_ == WAVE_TRI_) {
                ph = table<WT_TRI, false>(n, out, ph, inc, dinc, nullptr, lv, 0);
            } else {
                ph = table<WT_SAW, false>(n, out, ph, inc, dinc, nullptr, lv, wave_ == WAVE_SAW_DOWN_ ? -1 : 0);
            }
            ph_ = ph;
            return;
        }
        // PolyBLEP: a sample is corrected beside an edge only (near: within one increment, the block's highest). m, w: one add and one
        // compare a sample say whether phase t is near the edge at 0 (t + m < w); out of range (no increment, or Nyquist): always near.
        const uint32_t last = inc + dinc * static_cast<uint32_t>(n - 1), top = inc > last ? inc : last;
        const bool all = top == 0 || top >= 0x40000000u;
        const uint32_t m = all ? 0u : top - 1u, w = all ? 0xFFFFFFFFu : 2u * top - 1u;
        switch (wave_) {
            case WAVE_SINE_: for (int i = 0; i < n; i++) { out[i] = mul15(sine(ph), lv); ph += inc; inc += dinc; } break;
            case WAVE_SAW_:
                for (int i = 0; i < n; i++) { out[i] = mul15(ph + m < w ? saw_at_edge(ph, inc) : saw_naive(ph), lv); ph += inc; inc += dinc; }
                break;
            case WAVE_SAW_DOWN_:
                for (int i = 0; i < n; i++) { out[i] = mul15(neg15(ph + m < w ? saw_at_edge(ph, inc) : saw_naive(ph)), lv); ph += inc; inc += dinc; }
                break;
            case WAVE_PULSE_:
                ph = mw ? pulse<true>(n, out, ph, inc, dinc, mw, lv, m, w) : pulse<false>(n, out, ph, inc, dinc, mw, lv, m, w);
                break;
            case WAVE_TRI_: {                                                // (its corners half a cycle apart: one test at twice the phase)
                const uint32_t m2 = 2u * m, w2 = all ? 0xFFFFFFFFu : 4u * top - 2u;
                for (int i = 0; i < n; i++) {
                    out[i] = mul15(2u * ph + m2 < w2 ? tri_at_edge(ph, inc) : tri_naive(ph), lv);
                    ph += inc;
                    inc += dinc;
                }
                break;
            }
            default: for (int i = 0; i < n; i++) out[i] = mul15(noise_.next(), lv); ph += inc * static_cast<uint32_t>(n) + dinc * static_cast<uint32_t>(n * (n - 1) / 2); break;
        }
        ph_ = ph;
    }
    // The pulse: a constant, high or low, but beside its two edges.
    template <bool Pwm>
    SC_INLINE uint32_t pulse(int n, q15 *out, uint32_t ph, uint32_t inc, uint32_t dinc, const q15 *mw, q15 lv, uint32_t m, uint32_t w) const {
        const q15 hi = mul15(kQ15Max, lv), lo = mul15(kQ15Min, lv), pw0 = pwv_;
        uint32_t pw17 = width(pw0);
        for (int i = 0; i < n; i++) {
            if (Pwm) pw17 = width(sat16(pw0 + mw[i]));
            q15 s = ph < pw17 ? hi : lo;
            if (ph + m < w || ph - pw17 + m < w) s = mul15(pulse_at_edge(ph, inc, pw17), lv);
            out[i] = s;
            ph += inc;
            inc += dinc;
        }
        return ph;
    }
    // The Mip and Naive qualities of one wave (the same arithmetic as wt_osc_any: bit for bit); `neg` -1 turns it upside down (the
    // falling saw), mw: the pulse's width modulated.
    template <int W, bool Mip>
    SC_INLINE uint32_t table(int n, q15 *out, uint32_t ph, uint32_t inc, uint32_t dinc, const q15 *mw, q15 lv, int32_t neg) const {
        const int16_t *tab = Mip ? wt_table(wave_ == WAVE_TRI_ ? WT_TRI : WT_SAW, inc) : nullptr;
        const q15 pw0 = pwv_;
        uint32_t pw17 = width(pw0);
        for (int i = 0; i < n; i++) {
            if (W == WT_PULSE && mw) pw17 = width(sat16(pw0 + mw[i]));
            const int32_t s = (wt_osc<W, Mip>(ph, pw17, tab) ^ neg) - neg;
            out[i] = mul15(sat16(s), lv);
            ph += inc;
            inc += dinc;
        }
        return ph;
    }
    // The pitch read per sample (audio-rate FM) or the level modulated: every choice made each sample.
    SC_HOT void general(int n, const q15 *cv, const q15 *mp, const q15 *mw, const q15 *ml, q15 *out, bool varying, uint32_t inc, uint32_t dinc) {
        uint32_t ph = ph_;
        const int wave = wave_;
        const q15 pw0 = pwv_, lv0 = level_;
        const bool table = qual_ != 0 && wave != WAVE_SINE_ && wave != WAVE_NOISE_, mip = qual_ == 1;
        const int w = wave == WAVE_PULSE_ ? WT_PULSE : (wave == WAVE_TRI_ ? WT_TRI : WT_SAW);
        const int16_t *tab = table && mip ? wt_table(w, inc) : nullptr;
        for (int i = 0; i < n; i++) {
            if (varying) inc = pitch_to_inc(pitch_ + scaled(cv[i], kPitchCvSpan) + pitch_mod_read(mp, pmod_, snap_, mf_, i), a4_);
            const uint32_t pw17 = width(mw ? sat16(pw0 + mw[i]) : pw0);
            q15 s;
            if (table) {
                const int32_t v = wt_osc_any(w, mip, ph, pw17, tab);
                s = sat16(wave == WAVE_SAW_DOWN_ ? -v : v);
            } else {
                switch (wave) {
                    case WAVE_SINE_: s = sine(ph); break;
                    case WAVE_SAW_: s = near_edge(ph, inc) ? saw_at_edge(ph, inc) : saw_naive(ph); break;
                    case WAVE_PULSE_:
                        s = near_edge(ph, inc) || near_edge(ph - pw17, inc) ? pulse_at_edge(ph, inc, pw17) : (ph < pw17 ? kQ15Max : kQ15Min);
                        break;
                    case WAVE_TRI_: s = near_edge(ph, inc) || near_edge(ph + 0x80000000u, inc) ? tri_at_edge(ph, inc) : tri_naive(ph); break;
                    case WAVE_SAW_DOWN_: s = neg15(near_edge(ph, inc) ? saw_at_edge(ph, inc) : saw_naive(ph)); break;
                    default: s = noise_.next(); break;
                }
            }
            out[i] = mul15(s, ml ? sat16(lv0 + ml[i]) : lv0);
            ph += inc;
            inc += dinc;
        }
        ph_ = ph;
    }
    static SC_INLINE uint32_t width(q15 pw) { return static_cast<uint32_t>(clamp_i32(pw, 1024, 31744)) << 17; }    // the falling edge's phase (never a pulse without a width)
    int32_t wave_ = WAVE_SAW_, pitch_ = 60 * kSemi, pmod_ = 12 * kSemi, qual_ = 0;
    bool snap_ = false;                                  // the Pitch modulation snaps to whole semitones
    const q15 *mf_ = nullptr;                            // the Fine cable of this block
    q15 pw_ = 16384, pwv_ = 16384, level_ = kUnity;     // (pwv_: the PW the loops play, gliding to pw_)
    BlockGlide pwg_;
    uint32_t ph_ = 0, a4_ = 0;
    Noise noise_{0xC0FFEEu};
};

template <Scope S>
class Osc : public OscBase {
public:
    const ModuleInfo &info() const override {
        static const ModuleInfo i = {"Osc", S, 1, 1, OSC_N, false, {"pitch"}, {"out"},
            {{"wave", WAVE_SAW_, 0, 5}, {"pitch", 60 * kSemi, 0, 127 * kSemi}, {"pw", 16384, 1024, 31744},
             {"level", kUnity, 0, kUnity}, {"pitch_mod", 12 * kSemi, 0, 96 * kSemi}, {"quality", 0, 0, 2}, {"fine", 0, 0, 0}, {"pitch_snap", 0, 0, 1}}};
        return i;
    }
};

/* ------------------------------------------------------------------ Env */

// One envelope segment: from -> to over `frames` samples along a curve (dsp/curve.h). All levels are Q31 (0 .. 2^31 - 1, so a difference fits int32).
struct Segment {
    int32_t from = 0, to = 0;
    uint32_t p = 0, inc = 0;
    const CurveLut *lut = nullptr;
    void begin(int32_t y, int32_t target, int32_t frames, const CurveLut *l) {
        from = y; to = target; p = 0; lut = l;
        inc = frames <= 1 ? 0xFFFFFFFFu : static_cast<uint32_t>((1ull << 32) / static_cast<uint64_t>(frames));
    }
    // advances one sample; returns false when the segment has just finished (y = target)
    bool step(int32_t &y) {
        uint32_t pn;
        if (__builtin_add_overflow(p, inc, &pn)) { y = to; return false; }
        p = pn;
        y = from + mulh(to - from, lut->at(p) << 16) * 2;                  // (to - from) * progress (q15) in 32-bit arithmetic: one multiply
        return true;
    }
};

inline int32_t ms_frames(int32_t ms) {
    const int64_t f = static_cast<int64_t>(ms) * kSampleRate / 1000;
    return f < 1 ? 1 : (f > 0x3FFFFFFF ? 0x3FFFFFFF : static_cast<int32_t>(f));
}

// ADSR with a hold stage, a start level and a curve (tension) on attack, decay and release. Segments have an exact length: the
// attack reaches 1.0 after `attack` ms, the release reaches 0 after `release` ms, whatever the curve. Global variant (T_ENV_G): the shared
// filter / amp envelope of the paraphonic mode, gated by GateIn.
template <Scope S>
class Env : public Module {
public:
    const ModuleInfo &info() const override {
        static const ModuleInfo i = {S == Scope::Voice ? "Env" : "EnvG", S, 1, 1, ENV_N, false, {"gate"}, {"out"},
            {{"attack", 5, 1, 20000}, {"decay", 200, 1, 20000}, {"sustain", 20000, 0, kUnity}, {"release", 300, 1, 20000},
             {"hold", 0, 0, 20000}, {"start", 0, 0, kUnity}, {"a_curve", 18000, -kUnity, kUnity}, {"d_curve", 20000, -kUnity, kUnity},
             {"r_curve", 20000, -kUnity, kUnity}}, Rate::Control};
        return i;
    }
    bool init(Memory &) override { for (int i = 0; i < 3; i++) lut_[i].build(i == 0 ? 18000 : 20000); return true; }
    void reset() override { y_ = 0; stage_ = Idle; gate_ = false; }
    void retrigger() override { gate_ = false; }                           // (the next gate edge starts the attack from the level it has now)
    void set_param(int idx, int32_t v) override {
        switch (idx) {
            case ENV_ATTACK: fa_ = ms_frames(v); break;
            case ENV_DECAY: fd_ = ms_frames(v); break;
            case ENV_SUSTAIN: sus_ = static_cast<int32_t>(v) << 16; break;
            case ENV_RELEASE: fr_ = ms_frames(v); break;
            case ENV_HOLD: fh_ = v <= 0 ? 0 : ms_frames(v); break;
            case ENV_START: start_ = static_cast<int32_t>(v) << 16; break;
            case ENV_A_CURVE: lut_[0].build(static_cast<q15>(v)); break;
            case ENV_D_CURVE: lut_[1].build(static_cast<q15>(v)); break;
            case ENV_R_CURVE: lut_[2].build(static_cast<q15>(v)); break;
        }
    }
    SC_HOT void process(const ProcessCtx &ctx, const Ports &p) override {
        // A held note in Sustain, or a voice at rest, with the gate the same all block (the usual case): no stage can change, so a
        // loop without the gate tests and the stage switch (the same arithmetic: bit for bit the general loop's)
        if (stage_ == Sustain || stage_ == Idle) {
            const q15 *gin = p.in[0];
            bool steady = true;
            for (int i = 0; i < ctx.frames; i++) steady &= (gin[i] > 16384) == gate_;
            if (steady) {
                q15 *out = p.out[0];
                if (stage_ == Idle) {
                    block_fill(out, static_cast<q15>(y_ >> 16), ctx.frames);
                    return;
                }
                int32_t y = y_;
                const int32_t s = sus_;
                // (arrived: 0 <= s - y < 256 makes (s - y) >> 8 zero, y stays where it is all block)
                if (static_cast<uint32_t>(s - y) < 256u) { block_fill(out, static_cast<q15>(y >> 16), ctx.frames); return; }
                for (int i = 0; i < ctx.frames; i++) { y += (s - y) >> 8; out[i] = static_cast<q15>(y >> 16); }
                y_ = y;
                return;
            }
        }
        for (int i = 0; i < ctx.frames; i++) {
            const bool g = p.in[0][i] > 16384;
            if (g && !gate_) { if (y_ < start_) y_ = start_; seg_.begin(y_, kMax, fa_, &lut_[0]); stage_ = Attack; }
            else if (!g && gate_ && stage_ != Idle) { seg_.begin(y_, 0, fr_, &lut_[2]); stage_ = Release; }
            gate_ = g;
            switch (stage_) {
                case Attack:
                    if (!seg_.step(y_)) { if (fh_ > 0) { hold_ = 0; stage_ = Hold; } else { seg_.begin(y_, sus_, fd_, &lut_[1]); stage_ = Decay; } }
                    break;
                case Hold:
                    if (++hold_ >= fh_) { seg_.begin(y_, sus_, fd_, &lut_[1]); stage_ = Decay; }
                    break;
                case Decay:
                    if (!seg_.step(y_)) stage_ = Sustain;
                    break;
                case Sustain:
                    y_ += (sus_ - y_) >> 8;                                   // follows live edits of the sustain level without a step
                    break;
                case Release:
                    if (!seg_.step(y_)) { y_ = 0; stage_ = Idle; }
                    break;
                case Idle: break;
            }
            p.out[0][i] = static_cast<q15>(y_ >> 16);
        }
    }
private:
    enum Stage { Idle, Attack, Hold, Decay, Sustain, Release };
    static constexpr int32_t kMax = 0x7FFFFFFF;
    CurveLut lut_[3];
    Segment seg_;
    int32_t y_ = 0, sus_ = 20000 << 16, start_ = 0;
    int32_t fa_ = ms_frames(5), fd_ = ms_frames(200), fr_ = ms_frames(300), fh_ = 0, hold_ = 0;
    Stage stage_ = Idle;
    bool gate_ = false;
};

/* ------------------------------------------------------------------ Eg (multi-stage envelope) */

// Four breakpoints, each with a time (ms, 0 = unused), a level and a curve, played in order from 0 (or from the current level on a
// retrigger). `sustain` = how many points are played before the envelope holds until the gate goes off (then it releases to 0 over
// `release` ms with its own curve). `oneshot` ignores the gate: after the last played point it releases at once, so a kick's pitch or
// amplitude shape always plays out in full.
class Eg : public Module {
public:
    const ModuleInfo &info() const override {
        static const ModuleInfo i = {"Eg", Scope::Voice, 1, 1, EG_N, false, {"gate"}, {"out"},
            {{"t1", 1, 0, 20000}, {"l1", kUnity, 0, kUnity}, {"c1", 0, -kUnity, kUnity},
             {"t2", 100, 0, 20000}, {"l2", 16384, 0, kUnity}, {"c2", 20000, -kUnity, kUnity},
             {"t3", 0, 0, 20000}, {"l3", 0, 0, kUnity}, {"c3", 20000, -kUnity, kUnity},
             {"t4", 0, 0, 20000}, {"l4", 0, 0, kUnity}, {"c4", 20000, -kUnity, kUnity},
             {"sustain", 2, 1, 4}, {"release", 200, 1, 20000}, {"r_curve", 20000, -kUnity, kUnity}, {"oneshot", 0, 0, 1}}, Rate::Control};
        return i;
    }
    bool init(Memory &) override { for (auto &l : lut_) l.build(0); lut_[4].build(20000); return true; }
    void reset() override { y_ = 0; stage_ = Idle; gate_ = false; }
    void retrigger() override { gate_ = false; }                           // (the next gate edge starts from the level it has now)
    void set_param(int idx, int32_t v) override {
        if (idx < 12) {
            const int pt = idx / 3;
            switch (idx % 3) {
                case 0: fr_t_[pt] = v <= 0 ? 0 : ms_frames(v); break;
                case 1: lvl_[pt] = static_cast<int32_t>(v) << 16; break;
                default: lut_[pt].build(static_cast<q15>(v)); break;
            }
            return;
        }
        switch (idx) {
            case EG_SUSTAIN: sus_n_ = v < 1 ? 1 : (v > 4 ? 4 : v); break;
            case EG_RELEASE: rel_f_ = ms_frames(v); break;
            case EG_RCURVE: lut_[4].build(static_cast<q15>(v)); break;
            case EG_ONESHOT: oneshot_ = v != 0; break;
        }
    }
    SC_HOT void process(const ProcessCtx &ctx, const Ports &p) override {
        for (int i = 0; i < ctx.frames; i++) {
            const bool g = p.in[0][i] > 16384;
            if (g && !gate_) { next_point(0); }
            else if (!g && gate_ && stage_ != Idle && stage_ != Release && !oneshot_) { seg_.begin(y_, 0, rel_f_, &lut_[4]); stage_ = Release; }
            gate_ = g;
            switch (stage_) {
                case Point:
                    if (!seg_.step(y_)) next_point(pt_ + 1);
                    break;
                case Sustain:
                    if (oneshot_) { seg_.begin(y_, 0, rel_f_, &lut_[4]); stage_ = Release; }
                    break;
                case Release:
                    if (!seg_.step(y_)) { y_ = 0; stage_ = Idle; }
                    break;
                case Idle: break;
            }
            p.out[0][i] = static_cast<q15>(y_ >> 16);
        }
    }
private:
    enum Stage { Idle, Point, Sustain, Release };
    void next_point(int from_pt) {                               // starts the next used point before the sustain point, or sustains
        for (int k = from_pt; k < sus_n_; k++) {
            if (fr_t_[k] <= 0) continue;
            pt_ = k;
            seg_.begin(y_, lvl_[k], fr_t_[k], &lut_[k]);
            stage_ = Point;
            return;
        }
        stage_ = Sustain;
    }
    CurveLut lut_[5];                                            // four points + the release
    Segment seg_;
    int32_t y_ = 0, lvl_[4] = {0x7FFFFFFF, 16384 << 16, 0, 0};
    int32_t fr_t_[4] = {ms_frames(1), ms_frames(100), 0, 0}, rel_f_ = ms_frames(200), sus_n_ = 2, pt_ = 0;
    Stage stage_ = Idle;
    bool gate_ = false, oneshot_ = false;
};

/* ------------------------------------------------------------------ Lfo */

template <Scope S>
class Lfo : public Module {
public:
    const ModuleInfo &info() const override {
        static const ModuleInfo i = {"Lfo", S, 0, 1, LFO_N, false, {}, {"out"},
            {{"shape", LFOS_SINE, 0, 5}, {"rate", 2 * 12 * kSemi, -6 * 12 * kSemi, 8 * 12 * kSemi}, {"level", kUnity, 0, kUnity},
             {"unipolar", 0, 0, 1}, {"rate_mod", 2 * 12 * kSemi, 0, 8 * 12 * kSemi}, {"sync", 0, 0, kSyncLens}}, Rate::Dynamic};
        return i;
    }
    bool init(Memory &) override { one_hz_ = hz_to_inc(1.0f); return true; }
    void reset() override { if (S == Scope::Voice) ph_ = 0; held_ = 0; }
    void set_param(int idx, int32_t v) override {
        switch (idx) {
            case LFO_SHAPE: shape_ = v; break;
            case LFO_RATE: rate_ = v; break;
            case LFO_LEVEL: level_ = static_cast<q15>(v); break;
            case LFO_UNIPOLAR: uni_ = v != 0; break;
            case LFO_RATE_MOD: rmod_ = v; break;
            case LFO_SYNC: units_ = sync_units(v); break;
        }
    }
    // ADR-050: its output is fast (what it modulates is read per sample) above 100 Hz, or when a fast source moves its rate
    bool fast_out() const override { return fast_; }
    SC_HOT void process(const ProcessCtx &ctx, const Ports &p) override {
        const q15 *mr = units_ ? nullptr : p.mod[LFO_RATE];                // (synced: a note length, not moved)
        const bool per_sample = mr && !slow_mod(p, LFO_RATE);
        const int32_t r = mr && !per_sample ? rate_ + scaled(mr[ctx.frames - 1], rmod_) : rate_;    // (slow: one rate a block)
        uint32_t inc = units_ ? sync_.block(ctx.transport, units_, ph_, S == Scope::Global) : rate_inc(r);
        fast_ = !units_ && (per_sample || r > kFastRate);
        for (int i = 0; i < ctx.frames; i++) {
            if (per_sample) inc = rate_inc(rate_ + scaled(mr[i], rmod_));
            int32_t s;
            switch (shape_) {
                case LFOS_SINE: s = sine(ph_); break;
                case LFOS_TRI: s = ph_ < 0x80000000u ? 32767 - static_cast<int32_t>(ph_ >> 15) : static_cast<int32_t>(ph_ >> 15) - 98303; break;
                case LFOS_SAW_DOWN: s = 32767 - static_cast<int32_t>(ph_ >> 16); break;
                case LFOS_SAW_UP: s = static_cast<int32_t>(ph_ >> 16) - 32768; break;
                case LFOS_SQUARE: s = ph_ < 0x80000000u ? 32767 : -32768; break;
                default: s = held_; break;
            }
            uint32_t prev = ph_;
            ph_ += inc;
            if (shape_ == LFOS_SH && ph_ < prev) held_ = static_cast<q15>(noise_.next());
            if (uni_) s = (s + 32768) >> 1;
            p.out[0][i] = mul15(sat16(s), level_);
        }
    }
private:
    uint32_t rate_inc(int32_t r) const { return exp2_scale(one_hz_, clamp_i32(r, -12 * 12 * kSemi, 12 * 12 * kSemi) * 256 / 12); }
    static constexpr int32_t kFastRate = 20410;     // 100 Hz: log2(100) octaves over 1 Hz, in 1/256 semitone
    bool fast_ = true;
    int32_t shape_ = LFOS_SINE, rate_ = 2 * 12 * kSemi, rmod_ = 2 * 12 * kSemi;
    q15 level_ = kUnity, held_ = 0;
    bool uni_ = false;
    uint32_t ph_ = 0, one_hz_ = 0;
    int32_t units_ = 0;                     // the synced cycle, 1/48 beat (0: the rate)
    SyncRate sync_;
    Noise noise_{0xBEEF1u};
};

/* ------------------------------------------------------------------ Filter */

// A knob's value (Cutoff, Res, the Shaper's Drive and Out): a one-pole glide of about 20 ms at any block size, stepped once a block (a knob
// turns in detents; at 6 ms the steps were audible), with 8 fraction bits so a slow approach does not stall. prev is where the last block
// ended, cur where this one ends: the module draws its line between them.
constexpr int kKnobGlideDiv = kControlRate / 50 > 1 ? kControlRate / 50 : 1;               // blocks in 20 ms: the time constant
struct KnobGlide {
    int32_t prev = 0, cur = 0, q8 = 0;
    void snap(int32_t to) { prev = cur = to; q8 = to * 256; }
    SC_INLINE void step(int32_t to) {
        prev = cur;
        if (cur == to) return;
        q8 += (to * 256 - q8) / kKnobGlideDiv;
        cur = q8 >> 8;
        if (cur - to < 2 && to - cur < 2) { cur = to; q8 = to * 256; }
    }
    bool moving() const { return prev != cur; }
};

// One SVF section over the block in place (x: the block as floats), one copy per mode and for coefficients gliding or not: the state
// and coefficients stay in registers, no mode test per sample. The same operations in the same order as one section of the per-sample
// loop, so the output is bit for bit that loop's (tests/test_exact.cpp). Outside the class template: one copy for both scopes.
template <bool G, int M>
SC_HOT void svf_section(SvfCoefF c, const SvfCoefF d, SvfStateF &state, float *x, int n) {
    SvfStateF st = state;
    for (int i = 0; i < n; i++) {
        float lp, bp, hp;
        svf_tick_f(c, st, x[i], lp, bp, hp);
        if (M == FLTM_LP) x[i] = lp;
        else if (M == FLTM_BP) x[i] = c.k * bp;                         // normalised: 0 dB at the centre
        else if (M == FLTM_HP) x[i] = hp;
        else if (M == FLTM_AP) x[i] -= 2.0f * c.k * bp;                 // lp - k bp + hp: one multiply-add over the SVF
        else x[i] = lp + hp;
        if (G) { c.a1 += d.a1; c.a2 += d.a2; c.a3 += d.a3; if (M != FLTM_LP) c.k += d.k; }     // (the low-pass does not read k)
    }
    state = st;
}

// The same with a coefficient set per sample (the Filter's fast modulation): a1 / a2 / a3 from arrays, k fixed for the section.
template <int M>
SC_HOT void svf_section_arr(float k, const float *a1, const float *a2, const float *a3, SvfStateF &state, float *x, int n) {
    SvfStateF st = state;
    SvfCoefF c;
    c.k = k;
    for (int i = 0; i < n; i++) {
        float lp, bp, hp;
        c.a1 = a1[i]; c.a2 = a2[i]; c.a3 = a3[i];
        svf_tick_f(c, st, x[i], lp, bp, hp);
        if (M == FLTM_LP) x[i] = lp;
        else if (M == FLTM_BP) x[i] = c.k * bp;
        else if (M == FLTM_HP) x[i] = hp;
        else if (M == FLTM_AP) x[i] -= 2.0f * c.k * bp;
        else x[i] = lp + hp;
    }
    state = st;
}
SC_HOT void svf_section_per_sample(int mode, float k, const float *a1, const float *a2, const float *a3, SvfStateF &st, float *x, int n) {
    switch (mode) {
        case FLTM_LP: svf_section_arr<FLTM_LP>(k, a1, a2, a3, st, x, n); break;
        case FLTM_BP: svf_section_arr<FLTM_BP>(k, a1, a2, a3, st, x, n); break;
        case FLTM_HP: svf_section_arr<FLTM_HP>(k, a1, a2, a3, st, x, n); break;
        case FLTM_AP: svf_section_arr<FLTM_AP>(k, a1, a2, a3, st, x, n); break;
        default: svf_section_arr<FLTM_NOTCH>(k, a1, a2, a3, st, x, n); break;
    }
}

// Above the knee (FLTC_SOFT / ROOM): 0.7 + 0.3 tanh((|y| - 0.7) / 0.3), from the tanh table.
SC_HOT __attribute__((noinline)) float soft_knee(float y) {
    const float u = ((y < 0.0f ? -y : y) - 0.7f) * (128.0f / 0.3f);                  // in the table's steps (1/128), from its middle
    float t = static_cast<float>(kTanhTab[kTanhSize]);
    if (u < static_cast<float>(kTanhSize / 2)) {
        const int32_t i = static_cast<int32_t>(u);
        const float a = static_cast<float>(kTanhTab[kTanhSize / 2 + i]), b = static_cast<float>(kTanhTab[kTanhSize / 2 + i + 1]);
        t = a + (b - a) * (u - static_cast<float>(i));
    }
    t = 0.7f + t * (0.3f / 32767.0f);
    return y < 0.0f ? -t : t;
}
SC_HOT __attribute__((noinline)) void filter_out_block(const float *x, q15 *out, int n, bool soft) {
    if (soft) for (int i = 0; i < n; i++) out[i] = svf_out_f(x[i] > 0.7f || x[i] < -0.7f ? soft_knee(x[i]) : x[i]);
    else for (int i = 0; i < n; i++) out[i] = svf_out_f(x[i]);
}

// (SC_HOT too: the compiler inlines the sections into this one, which must then sit in internal RAM. Without it the Filter ran from flash
// on HWV2: 29 % of its cycles waiting on code, 2026-11-19)
template <bool G>
SC_HOT void svf_section_mode(int mode, const SvfCoefF &c, const SvfCoefF &d, SvfStateF &st, float *x, int n) {
    switch (mode) {
        case FLTM_LP: svf_section<G, FLTM_LP>(c, d, st, x, n); break;
        case FLTM_BP: svf_section<G, FLTM_BP>(c, d, st, x, n); break;
        case FLTM_HP: svf_section<G, FLTM_HP>(c, d, st, x, n); break;
        case FLTM_AP: svf_section<G, FLTM_AP>(c, d, st, x, n); break;
        default: svf_section<G, FLTM_NOTCH>(c, d, st, x, n); break;
    }
}

// The Filter's fast modulation, four coefficient sets per divide (svf_a1_batch4): `groups` times four, at the samples i0, i0 + step, ...
// of the modulation, written to dst[(s * 3 + q) * w + column] (q: a1 a2 a3). N, the section count, a template parameter so the values
// stay in registers; out of line and outside the class, one copy per N for both scopes and every caller (inlined, the 24 copies
// overflowed the internal RAM, 2026-11-20).
struct SvfFmSets {
    const q15 *mc;
    int i0, step, groups;
    int32_t base, cmod;
    uint32_t a4;
    const float *kf;
    float *dst;
    int w;
};
template <int N>
SC_HOT __attribute__((noinline)) void svf_fm_sets4(const SvfFmSets &f) {
    float k[N];
    for (int s = 0; s < N; s++) k[s] = f.kf[s];
    const q15 *mc = f.mc + f.i0;
    float *dst = f.dst;
    const int w = f.w;
    for (int q = 0; q < f.groups; q++, mc += 4 * f.step, dst += 4) {
        float g[4], a1[4][N];
        for (int j = 0; j < 4; j++)
            g[j] = static_cast<float>(static_cast<int32_t>(svf_g(pitch_to_inc(f.base + scaled(mc[j * f.step], f.cmod), f.a4)))) * (1.0f / 268435456.0f);
        svf_a1_batch4<N>(g, k, a1);
        for (int j = 0; j < 4; j++)
            for (int s = 0; s < N; s++) {
                const float a2 = g[j] * a1[j][s];
                dst[(s * 3) * w + j] = a1[j][s]; dst[(s * 3 + 1) * w + j] = a2; dst[(s * 3 + 2) * w + j] = g[j] * a2;
            }
    }
}

// Everything but the scope: one copy of the loops for the voices' filter and the global one (they are in internal RAM).
class FilterBase : public Module {
public:
    bool init(Memory &) override { a4_ = inc_a4(); update_k(); return true; }
    void reset() override {
        for (auto &s : st_) s = SvfStateF{};
        for (auto &s : lad_) s = 0.0f;
        lp6_ = ch_lp_ = ch_bp_ = 0.0f;
        cut_s_ = cutoff_; cut_q_ = cutoff_ << 8;
        res_g_.snap(res_); update_k();
        last_ok_ = false;
        in_ = in_to_;
    }
    void retrigger() override {}                                           // (the filter's memory runs on: clearing it is a step in the sound)
    void set_param(int idx, int32_t v) override {
        switch (idx) {
            case FLT_MODE: mode_ = v; update_in(); break;
            case FLT_SECTIONS: n_ = clamp_i32(v, 1, 4); update_k(); break;
            case FLT_CUTOFF: cutoff_ = v; break;
            case FLT_RES: res_ = v; break;                             // (process glides to it)
            case FLT_CUT_MOD: cmod_ = v; break;
            case FLT_ALGO: algo_ = clamp_i32(v, FLTA_SVF, FLTA_CHAM); update_in(); break;
            case FLT_FM_Q: fmq_ = clamp_i32(v, FLTQ_EXACT, FLTQ_EVERY4); break;
            case FLT_CLIP: clip_ = clamp_i32(v, FLTC_HARD, FLTC_ROOM); update_in(); break;
        }
    }
    SC_HOT void process(const ProcessCtx &ctx, const Ports &p) override {
        const q15 *mc = p.mod[FLT_CUTOFF];
        // Knob moves: a glide of about 20 ms (KnobGlide says why). The coefficients follow it across the block (prev -> cut_s_), not in one step per block.
        const int32_t prev = cut_s_;
        cut_q_ += ((cutoff_ << 8) - cut_q_) / kKnobGlideDiv;
        cut_s_ = cut_q_ >> 8;
        if (cut_s_ - cutoff_ < 2 && cutoff_ - cut_s_ < 2) { cut_s_ = cutoff_; cut_q_ = cutoff_ << 8; }
        // The resonance the same way: 1/Q at the block's two ends (kp, kf_), and FLTC_ROOM's input level with it
        float kp[4];
        for (int s = 0; s < 4; s++) kp[s] = kf_[s];
        res_g_.step(res_);
        const bool res_moves = res_g_.moving();
        if (res_moves) update_k();
        if (algo_ != FLTA_SVF) {
            if (clip_ == FLTC_HARD && in_ == in_to_ && !res_moves) process_lite<false>(ctx, p, prev); else process_lite<true>(ctx, p, prev);
            return;
        }
        SvfCoefF c[4], dc[4];
        const int frames = ctx.frames;
        // Cutoff modulation. The coefficients cost about 150 cycles per section set, five times the filter itself, so they are not recomputed per
        // sample when the modulation is smooth (envelopes, LFOs, ramps): they are computed at the first and the last sample of the block and
        // interpolated linearly in between, which moves smoothly (no stepping). Anything that is not close to a straight line over the block
        // (audio-rate FM of the cutoff, sample & hold) is detected and keeps the exact per-sample computation.
        bool glide = false;
        const bool moving = mc || prev != cut_s_ || res_moves;
        if (!moving) {
            coefs(c, pitch_to_inc(cut_s_, a4_), kf_);
        } else {
#if !ENGINE_FILTER_EXACT
            const int32_t p0 = prev + (mc ? scaled(mc[0], cmod_) : 0), pe = cut_s_ + (mc ? scaled(mc[frames - 1], cmod_) : 0);
            glide = frames >= 8;
            // (ADR-050: a slow modulation is taken as a straight line over the block, not checked: only a fast one can leave it)
            for (int q = 1; q < 4 && glide && mc && !slow_mod(p, FLT_CUTOFF); q++) {
                const int j = frames * q / 4;
                const int32_t want = p0 + (pe - p0) * j / (frames - 1);
                const int32_t diff = prev + (cut_s_ - prev) * j / (frames - 1) + scaled(mc[j], cmod_) - want;
                if (diff > 6 || diff < -6) glide = false;              // more than 6/256 semitone off the straight line
            }
            if (glide) {
                SvfCoefF c1[4];
                coefs(c, pitch_to_inc(p0, a4_), kp);
                coefs(c1, pitch_to_inc(pe, a4_), kf_);
                const float step = 1.0f / static_cast<float>(frames - 1);
                for (int s = 0; s < n_; s++) {
                    dc[s].a1 = (c1[s].a1 - c[s].a1) * step;
                    dc[s].a2 = (c1[s].a2 - c[s].a2) * step;
                    dc[s].a3 = (c1[s].a3 - c[s].a3) * step;
                    dc[s].k = (c1[s].k - c[s].k) * step;               // (0 when only the cutoff moves)
                }
            }
#endif
        }
        if (!moving || glide) {                                         // the usual case: section by section over the block
            last_ok_ = false;
            float x[kBlock];
            load(p.in[0], x, frames);
            for (int s = 0; s < n_; s++) {
                if (glide) svf_section_mode<true>(mode_, c[s], dc[s], st_[s], x, frames);
                else svf_section_mode<false>(mode_, c[s], dc[s], st_[s], x, frames);
            }
            filter_out_block(x, p.out[0], frames, clip_ != FLTC_HARD);
            return;
        }
        // Fast modulation (audio-rate FM of the cutoff: an oscillator aimed at it): the coefficients per sample. All of the block's first
        // (they do not depend on the filter's state: a loop that pipelines), then section by section over the block with one loop per mode,
        // as above. The same operations in the same order as one sample through every section: bit for bit (tests/test_exact.cpp).
        // fm_q EVERY2 / EVERY4: a set at every 2nd / 4th sample, interpolated (the quality trade, FLT_FM_Q).
        float a[4][3][kBlock], x[kBlock];
        if (mc && fmq_ == FLTQ_EVERY2) coefs_every<2>(mc, frames, a, c);
        else if (mc && fmq_ == FLTQ_EVERY4) coefs_every<4>(mc, frames, a, c);
        else if (mc) { last_ok_ = false; coefs_per_sample(mc, frames, a, c); }
        else {                                                          // (no modulation, a knob's move without the glide: one set)
            last_ok_ = false;
            coefs(c, pitch_to_inc(cut_s_, a4_), kf_);
            for (int i = 0; i < frames; i++) for (int s = 0; s < n_; s++) { a[s][0][i] = c[s].a1; a[s][1][i] = c[s].a2; a[s][2][i] = c[s].a3; }
        }
        load(p.in[0], x, frames);
        for (int s = 0; s < n_; s++) svf_section_per_sample(mode_, c[s].k, a[s][0], a[s][1], a[s][2], st_[s], x, frames);
        filter_out_block(x, p.out[0], frames, clip_ != FLTC_HARD);
    }
private:
    // The input as float, at in_ (FLTC_ROOM turns it down; a change of it is a line over the block).
    SC_INLINE void load(const q15 *in, float *x, int frames) {
        float g = in_;
        if (in_ == in_to_) { for (int i = 0; i < frames; i++) x[i] = static_cast<float>(in[i]) * g; return; }
        const float d = (in_to_ - in_) / static_cast<float>(frames);
        for (int i = 0; i < frames; i++) { g += d; x[i] = static_cast<float>(in[i]) * g; }
        in_ = in_to_;
    }
    // How much of the input goes in: all of it, but with FLTC_ROOM 1 / (what the peak of a full-scale saw gains at this resonance: measured
    // over cutoffs of 200 .. 4000 Hz, one section 5 / 7 / 8.5 dB at Q 2 / 4 / 10, two 2.8 / 4 / 5.2 dB).
    void update_in() {
        float g = 1.0f;
        const bool svf = algo_ == FLTA_SVF;
        if (clip_ == FLTC_ROOM && ((svf && (mode_ == FLTM_LP || mode_ == FLTM_HP)) || algo_ == FLTA_CHAM)) {
            const float q = (svf ? 1.0f / kf_[n_ - 1] : 0.5f + 9.5f * static_cast<float>(res_g_.cur) * (1.0f / 32768.0f)) - 0.7f;
            const bool one = !svf || n_ == 1;
            if (q > 0.0f) g = 1.0f / (1.0f + (one ? 2.1f : 1.0f) * q / (q + (one ? 1.6f : 1.8f)));
        }
        in_to_ = g * (1.0f / 32768.0f);
    }
    // The light low-passes (FLT_ALGO). Float, one coefficient per block end, interpolated.
    // r: res 0..1. Chamberlin's linear stability: with f = the coefficient and q = 1/Q, the loop is stable only while
    // f^2 + 2 f q < 4 (the eigenvalues of [[1, f], [-f, 1 - f q - f^2]]). At Q 0.5..0.6 that caps the cutoff near 6..7.5 kHz.
    static float lite_coef(int algo, uint32_t inc, float r) {
        const float x = static_cast<float>(inc) * 2.3283064e-10f;                 // cycles per sample
        if (algo == FLTA_CHAM) {
            const float f = 2.0f * std::sin(3.14159265f * x);
            const float q = 1.0f / (0.5f + 9.5f * r);
            const float f_stable = 0.98f * (std::sqrt(q * q + 4.0f) - q);         // 2% under the limit: the ring dies, no sustained break-up
            const float f_max = f_stable < 1.0f ? f_stable : 1.0f;                 // f <= 1: cutoff <= fs / 6
            return f < f_max ? f : f_max;
        }
        const float g = 1.0f - std::exp(-6.2831853f * x);                       // one-pole: exact pole at the cutoff
        return algo == FLTA_LADDER && g > 0.95f ? 0.95f : g;
    }
    // Buf: the input's level and the knee outside the loop, through a buffer, and a resonance that moves, along a line over the block
    // (Hard and a steady resonance: none of it, one loop).
    template <bool Buf>
    SC_HOT void process_lite(const ProcessCtx &ctx, const Ports &p, int32_t prev) {
        const q15 *mc = p.mod[FLT_CUTOFF];
        const int frames = ctx.frames;
        const int32_t p0 = prev + (mc ? scaled(mc[0], cmod_) : 0), pe = cut_s_ + (mc ? scaled(mc[frames - 1], cmod_) : 0);
        const float r0 = static_cast<float>(res_g_.prev) * (1.0f / 32768.0f), r = static_cast<float>(res_g_.cur) * (1.0f / 32768.0f);
        const float per = frames > 1 ? 1.0f / static_cast<float>(frames - 1) : 0.0f;
        float c = lite_coef(algo_, pitch_to_inc(p0, a4_), r0);
        const float dc = frames > 1 && (p0 != pe || r0 != r) ? (lite_coef(algo_, pitch_to_inc(pe, a4_), r) - c) / static_cast<float>(frames - 1) : 0.0f;
        const q15 *in = p.in[0];
        q15 *out = p.out[0];
        float x[kBlock];
        if (Buf) load(in, x, frames);
        auto get = [&](int i) __attribute__((always_inline)) { return Buf ? x[i] : static_cast<float>(in[i]) * (1.0f / 32768.0f); };
        auto put = [&](int i, float y) __attribute__((always_inline)) { if (Buf) x[i] = y; else out[i] = svf_out_f(y); };
        if (algo_ == FLTA_LP6) {
            float y = lp6_;
            for (int i = 0; i < frames; i++) { y += c * (get(i) - y); put(i, y); c += dc; }
            lp6_ = y;
        } else if (algo_ == FLTA_LADDER) {
            // Feedback near self-oscillation at full resonance; level partly restored. The loop has one sample of delay: at a high cutoff it
            // turns unstable at the Nyquist frequency once k > ((2 - c) / c)^4 (above 13 kHz at the full 3.9), a loud fizz the clip only bounds.
            // So the resonance gives way there, to 90 % of the limit (the larger of the block's two coefficients).
            const float cm = c > c + dc * static_cast<float>(frames - 1) ? c : c + dc * static_cast<float>(frames - 1);
            const float ratio = (2.0f - cm) / cm, k_lim = 0.9f * ratio * ratio * ratio * ratio;
            const float k1 = 3.9f * r < k_lim ? 3.9f * r : k_lim;
            float k = 3.9f * r0 < k_lim ? 3.9f * r0 : k_lim, comp = 1.0f + 0.5f * k;
            const float dk = (k1 - k) * per, dcomp = 0.5f * dk;
            float s0 = lad_[0], s1 = lad_[1], s2 = lad_[2], s3 = lad_[3];
            for (int i = 0; i < frames; i++) {
                float u = get(i) - k * s3;
                u = u > 1.5f ? 1.5f : (u < -1.5f ? -1.5f : u);
                u = u - 0.14814815f * u * u * u;                                  // cubic soft clip: 1.0 at 1.5, bounds the resonance
                s0 += c * (u - s0); s1 += c * (s0 - s1); s2 += c * (s1 - s2); s3 += c * (s2 - s3);
                put(i, s3 * comp);
                c += dc;
                if (Buf) { k += dk; comp += dcomp; }
            }
            lad_[0] = s0; lad_[1] = s1; lad_[2] = s2; lad_[3] = s3;
        } else {
            float q = 1.0f / (0.5f + 9.5f * r0);                                  // res 0..1 = Q 0.5..10, like the rack's Res
            const float dq = r0 != r ? (1.0f / (0.5f + 9.5f * r) - q) * per : 0.0f;
            float lp = ch_lp_, bp = ch_bp_;
            for (int i = 0; i < frames; i++) {
                lp += c * bp;
                const float hp = get(i) - lp - q * bp;
                bp += c * hp;
                lp = lp > 2.0f ? 2.0f : (lp < -2.0f ? -2.0f : lp);               // keep states bounded: prevents resonance blow-up and loud reset transients
                bp = bp > 2.0f ? 2.0f : (bp < -2.0f ? -2.0f : bp);
                put(i, lp);
                c += dc;
                if (Buf) q += dq;
            }
            ch_lp_ = lp; ch_bp_ = bp;
        }
        if (Buf) filter_out_block(x, out, frames, clip_ != FLTC_HARD);
    }
    // Coefficients are computed in integer (table + reciprocal) and converted; the per-sample filter itself runs in single-precision float,
    // which the ESP32-S3's FPU does in about 25 cycles against 200 for the saturating fixed-point version.
    // (the body, inlined into the two below; left out of line it ran from flash, twice a block and every sample under fast modulation,
    // 2026-11-20)
    SC_INLINE void coefs_body(SvfCoefF *c, uint32_t inc, const float *k) const {
        const float g = static_cast<float>(static_cast<int32_t>(svf_g(inc))) * (1.0f / 268435456.0f);     // (signed convert: tan stays below 2^31)
        svf_coef_batch(g, k, n_, c);
    }
    SC_HOT void coefs(SvfCoefF *c, uint32_t inc, const float *k) const { coefs_body(c, inc, k); }
    // `groups` times four sets, four per divide (svf_fm_sets4), into dst[s][0..2][0 ..]; c[s].k with them (what the sections read of c)
    template <int W>
    SC_INLINE void coefs4(const q15 *mc, int i0, int step, int groups, float (*dst)[3][W], SvfCoefF *c) const {
        const SvfFmSets f{mc, i0, step, groups, cut_s_, cmod_, a4_, kf_, &dst[0][0][0], W};
        switch (n_) {
            case 1: svf_fm_sets4<1>(f); break;
            case 2: svf_fm_sets4<2>(f); break;
            case 3: svf_fm_sets4<3>(f); break;
            default: svf_fm_sets4<4>(f); break;
        }
        for (int s = 0; s < n_; s++) c[s].k = kf_[s];
    }
    // Fast modulation: a coefficient set per sample of the block, a1 / a2 / a3 of section s into a[s][0..2][i]; c[s].k with them.
    // Four samples per divide (a block is a power of two of 8 or more, config.h: whole groups of four).
    SC_HOT void coefs_per_sample(const q15 *mc, int frames, float (*a)[3][kBlock], SvfCoefF *c) const {
        coefs4(mc, 0, 1, frames / 4, a, c);
    }
    // The same at every STEPth sample (the last of each group of STEP), straight lines in between from the set before (last_: the previous
    // block's final one; on entering this path, the block's first sample's). Exact at those samples, no delay. The sets first, then each
    // row in straight-line code (a general loop over groups of 2 or 4 cost about all that the skipped sets saved, 2026-11-20). A block is
    // a power of two of 8 or more (config.h): always whole groups. (noinline: inlined into process, it cost the exact path 1.4 %.)
    template <int STEP>
    SC_HOT __attribute__((noinline)) void coefs_every(const q15 *mc, int frames, float (*a)[3][kBlock], SvfCoefF *c) {
        const int n = n_, groups = frames / STEP;
        if (!last_ok_) {
            coefs_body(c, pitch_to_inc(cut_s_ + scaled(mc[0], cmod_), a4_), kf_);
            for (int s = 0; s < n; s++) { last_[s][0] = c[s].a1; last_[s][1] = c[s].a2; last_[s][2] = c[s].a3; }
            last_ok_ = true;
        }
        float pt[4][3][kBlock / STEP];
        int k = groups / 4 * 4;
        if (k > 0) coefs4(mc, STEP - 1, STEP, groups / 4, pt, c);      // four sets per divide
        for (; k < groups; k++) {                                       // (fewer than four left: a block of 8 at every 4th)
            coefs_body(c, pitch_to_inc(cut_s_ + scaled(mc[k * STEP + STEP - 1], cmod_), a4_), kf_);
            for (int s = 0; s < n; s++) { pt[s][0][k] = c[s].a1; pt[s][1][k] = c[s].a2; pt[s][2][k] = c[s].a3; }
        }
        for (int s = 0; s < n; s++)
            for (int q = 0; q < 3; q++) {
                float l = last_[s][q], *row = a[s][q];
                const float *p = pt[s][q];
                for (int k = 0; k < groups; k++, row += STEP) {
                    const float t = p[k], d = (t - l) * (1.0f / STEP);
                    row[0] = l + d * 1.0f;
                    if (STEP == 4) { row[1] = l + d * 2.0f; row[2] = l + d * 3.0f; }
                    row[STEP - 1] = t;
                    l = t;
                }
                last_[s][q] = l;
            }
    }
    void update_k() {
        static const float q[4][4] = {{0.70711f}, {0.54120f, 1.30656f}, {0.51764f, 0.70711f, 1.93185f}, {0.50979f, 0.60134f, 0.89998f, 2.56292f}};
        for (int s = 0; s < n_; s++) {
            float qs = q[n_ - 1][s];
            if (s == n_ - 1) qs *= 1.0f + 15.0f * static_cast<float>(res_g_.cur) / 32768.0f;
            kf_[s] = 1.0f / qs;                                     // 1/Q
        }
        update_in();
    }
    int32_t mode_ = FLTM_LP, n_ = 2, cutoff_ = 96 * kSemi, cut_s_ = 96 * kSemi, cut_q_ = 96 * kSemi << 8, cmod_ = 60 * kSemi, res_ = 0;
    KnobGlide res_g_;                                               // res_ on its way: kf_ is made from it
    float kf_[4] = {};
    SvfStateF st_[4];
    int32_t algo_ = FLTA_SVF, fmq_ = FLTQ_EXACT, clip_ = FLTC_HARD;
    float in_ = 1.0f / 32768.0f, in_to_ = 1.0f / 32768.0f;          // q15 -> the filter's float, times FLTC_ROOM's input level (load)
    float last_[4][3] = {};                                         // fm_q EVERY2 / 4: the last coefficient set (a1 a2 a3 per section)
    bool last_ok_ = false;
    float lad_[4] = {}, lp6_ = 0.0f, ch_lp_ = 0.0f, ch_bp_ = 0.0f;
    uint32_t a4_ = 0;
};

template <Scope S>
class Filter : public FilterBase {
public:
    const ModuleInfo &info() const override {
        static const ModuleInfo i = {"Filter", S, 1, 1, FLT_N, false, {"in"}, {"out"},
            {{"mode", FLTM_LP, 0, FLTM_AP}, {"sections", 2, 1, 4}, {"cutoff", 96 * kSemi, 0, 135 * kSemi}, {"res", 0, 0, kUnity},
             {"cut_mod", 60 * kSemi, 0, 120 * kSemi}, {"algo", FLTA_SVF, FLTA_SVF, FLTA_CHAM}, {"fm_q", FLTQ_EXACT, FLTQ_EXACT, FLTQ_EVERY4},
             {"clip", FLTC_HARD, FLTC_HARD, FLTC_ROOM}},
            Rate::Follow};
        return i;
    }
};

/* ------------------------------------------------------------------ Shaper (naive, ADR-013) */

// Shaper's auto gain: what brings each curve's output back to its input's level, 1/256 octave, for a sine at -12 dBFS (its AC part), at drives of -2 .. +6
// octaves in halves; at most +2 octaves. Checked against the curves by test_shaper_curves.cpp.
constexpr int kShaperAutoPts = 17;
const int16_t kShaperAuto[SHPM_N][kShaperAutoPts] = {
    {512, 385, 257, 131, 6, -117, -234, -342, -435, -508, -557, -588, -605, -616, -623, -628, -631},   // TANH
    {512, 384, 256, 128, 0, -128, -256, -384, -512, -568, -593, -608, -618, -624, -628, -631, -633},   // CLIP
    {346, 218, 91, -35, -160, -280, -394, -492, -560, -563, -463, -523, -477, -518, -486, -532, -492},   // FOLD
    {512, 384, 256, 128, 0, -128, -256, -384, -512, -568, -593, -608, -618, -624, -628, -631, -633},   // LOFI
    {512, 417, 290, 163, 37, -87, -207, -320, -419, -490, -524, -544, -557, -564, -569, -573, -575},   // TUBE
    {512, 385, 257, 131, 6, -117, -234, -342, -435, -508, -557, -588, -605, -616, -623, -628, -631},   // TAPE
    {512, 512, 416, 289, 163, 40, -78, -188, -286, -366, -426, -470, -500, -519, -532, -539, -544},   // DIODE
    {512, 402, 292, 202, 158, 223, 84, -324, -394, -540, -578, -599, -612, -620, -625, -629, -632},   // CHEB
    {512, 435, 307, 179, 51, -77, -204, -210, -174, -126, -72, -15, 0, 0, 0, 0, 0},   // RECT (from +24 dB thin spikes at full scale: more gain would only clip them)
    {512, 411, 293, 179, 71, -32, -127, -214, -290, -357, -413, -460, -499, -530, -554, -573, -589},   // SOFT
    {512, 365, 88, -123, -296, -410, -476, -501, -516, -525, -531, -535, -538, -540, -541, -542, -543},   // FUZZ
    {512, 384, 256, 128, 0, -128, -256, -384, -512, -491, -385, -444, -400, -439, -410, -460, -416},   // TRI
    {512, 512, 512, 512, 238, 27, -152, -313, -463, -553, -585, -603, -614, -622, -627, -630, -633},   // CROSS
    {512, 384, 256, 128, 0, -128, -256, -384, -512, -491, -385, -444, -400, -439, -410, -460, -416},   // WRAP
};

// Everything but the scope: one copy of the loops for the voices' shaper and the shared one (they are in internal RAM, 5 KB each).
class ShaperBase : public Module {
public:
    static constexpr int32_t kRateOff = 17 * 12 * 256;                // 2^17 Hz: above every sample rate
    void set_param(int idx, int32_t v) override {
        switch (idx) {
            case SHP_MODE: mode_ = clamp_i32(v, 0, SHPM_N - 1); break;
            case SHP_DRIVE: drive_ = v; break;
            case SHP_MIX: mix_ = static_cast<q15>(v); break;
            case SHP_BITS: bits_ = clamp_i32(v, 1, 16); break;
            case SHP_DRIVE_MOD: dmod_ = v; break;
            case SHP_OUT: out_ = clamp_i32(v, -4 * 256, 2 * 256); break;
            case SHP_AUTO: auto_ = v != 0; break;
            case SHP_RATE: {                                          // the hold's phase step a sample, Q16 (65536: every sample, off)
                const double hz = std::exp2(static_cast<double>(v) / (12.0 * 256.0));
                inc_ = static_cast<int32_t>(std::fmin(65536.0, std::fmax(1.0, std::lround(65536.0 * hz / kSampleRate))));
                break;
            }
        }
    }
    bool init(Memory &) override { dc_.set_corner(15.0f); return true; }
    void reset() override { dc_.reset(); lp_ = 0; hold_ = 0; ph_ = 65535; rd_ = ModRamp{}; ag_ = -1; dr_g_.snap(drive_); out_g_.snap(out_); }
    SC_HOT void process(const ProcessCtx &ctx, const Ports &p) override {
        const q15 *md = p.mod[SHP_DRIVE];
        const int n = ctx.frames;
        // ADR-050: a slow drive modulation moves the gain along a straight line over the block (two exp2 a block, not one a sample)
        const bool slow = md && n > 1 && slow_mod(p, SHP_DRIVE);
        dr_g_.step(drive_); out_g_.step(out_);                        // the knobs' glides
        const int32_t d0 = dr_g_.prev, d1 = dr_g_.cur;
        int32_t gain = gain_q8(d1), gq = 0, dgq = 0;
        if (slow) {
            int32_t v0, st;
            rd_.begin(md, n, &v0, &st);
            const int32_t g0 = gain_q8(d0 + mod_scaled_q8(v0, dmod_)), g1 = gain_q8(d1 + scaled(md[n - 1], dmod_));
            gq = g0 << 8;
            dgq = ((g1 - g0) << 8) / (n - 1);
        } else if (md) {
            rd_.note(md, n);
        } else if (d0 != d1 && n > 1) {                              // the knob alone: the same line
            const int32_t g0 = gain_q8(d0);
            gq = g0 << 8;
            dgq = ((gain - g0) << 8) / (n - 1);
        }
        // Out, and with Auto the level brought back: a line from the last block's gain to this one's (Auto switched on or off: the same line)
        const int32_t to = auto_ ? auto_gain(slow ? d1 + scaled(md[n - 1], dmod_) : d1) : static_cast<int32_t>(exp2_scale(4096u, out_g_.cur * 256));
        oq_ = (ag_ < 0 ? to : ag_) << 8;
        doq_ = ((to << 8) - oq_) / n;
        ag_ = to;
        int32_t mv, ms;                                              // the mix, a line over the block (a cable moves it)
        ml_.begin(p.mod[SHP_MIX], mix_, n, &mv, &ms);
        // (a copy of the sample loop for each way the gain moves: none, a line, per sample; the steady one as before this step)
        if (slow || (!md && d0 != d1 && n > 1)) run<1>(n, p.in[0], p.out[0], md, gain, gq, dgq, mv, ms);
        else if (md) run<2>(n, p.in[0], p.out[0], md, gain, 0, 0, mv, ms);
        else run<0>(n, p.in[0], p.out[0], md, gain, 0, 0, mv, ms);
    }
private:
    template <int G>
    SC_HOT void run(int n, const q15 *in, q15 *out, const q15 *md, int32_t gain, int32_t gq, int32_t dgq, int32_t mv, int32_t ms) {
        const bool lofi = inc_ < 65536 || bits_ < 16, post = oq_ != 4096 << 8 || doq_ != 0;
        int32_t oq = oq_;
        const int32_t doq = doq_;
        const int sh = 16 - bits_;
        int32_t dq = dr_g_.prev * 256;                              // (G 2: the knob's own line under the per-sample modulation, Q8)
        const int32_t ddq = (dr_g_.cur - dr_g_.prev) * 256 / n;
        for (int i = 0; i < n; i++) {
            if (G == 1) { gain = gq >> 8; gq += dgq; }
            else if (G == 2) { dq += ddq; gain = gain_q8((dq >> 8) + scaled(md[i], dmod_)); }
            const q15 x = in[i];
            const int32_t v = x * gain;                              // Q23 (q15 * Q8)
            q15 y;
            switch (mode_) {
                case SHPM_TANH: y = tanh_q23(v); break;
                case SHPM_CLIP: y = sat16(v >> 8); break;
                case SHPM_FOLD: y = sine(static_cast<uint32_t>(v) << 7); break;
                case SHPM_TUBE: y = dc_.process(sub15(tanh_q23(v + 2516582), 9546)); break;            // bias 0.3: tanh(0.3) = 0.2913 = 9546 (+ trim)
                case SHPM_TAPE: { const q15 t = tanh_q23(v); lp_ += ((static_cast<int32_t>(t) - lp_) * 16000) >> 15; y = sat16(lp_); break; }
                case SHPM_DIODE: y = dc_.process(v >= 0 ? tanh_q23(v) : static_cast<q15>((tanh_q23((v * 7) >> 4) * 19660) >> 15)); break;
                case SHPM_CHEB: {
                    const int32_t c = sat16(v >> 8);                                                    // clamp to +-1
                    const int32_t c2 = (c * c) >> 15, c3 = (c2 * c) >> 15, c5 = (((c3 * c) >> 15) * c) >> 15;
                    y = sat16(((4 * c3 - 3 * c) + (16 * c5 - 20 * c3 + 5 * c)) >> 1);                   // (T3 + T5) / 2
                    break;
                }
                case SHPM_RECT: { const int32_t c = sat16(v >> 8); y = dc_.process(sat16(c < 0 ? -2 * c : 2 * c)); break; }
                case SHPM_SOFT: {                                                                       // 1 - 1 / (1 + |x|), a 32-bit division
                    const int32_t c = v >> 8, a = c < 0 ? -c : c;
                    const int32_t s = 32767 - static_cast<int32_t>((32767u * 32767u) / (32767u + static_cast<uint32_t>(a)));
                    y = static_cast<q15>(c < 0 ? -s : s);
                    break;
                }
                case SHPM_FUZZ: {
                    const int32_t c = v >> 8;
                    y = dc_.process(static_cast<q15>(c >= 0 ? clamp_i32(3 * (c - 1638), 0, 32767) : -clamp_i32(3 * (-c - 1638), 0, 18022)));
                    break;
                }
                case SHPM_TRI: {                                                                        // a quarter of the cycle is full scale
                    const uint32_t ph = (static_cast<uint32_t>(v) << 7) + 0x40000000u;
                    y = sat16(ph < 0x80000000u ? static_cast<int32_t>(ph >> 15) - 32768 : 98304 - static_cast<int32_t>(ph >> 15));
                    break;
                }
                case SHPM_CROSS: { const int32_t c = v >> 8; y = sat16(c > 3277 ? c - 3277 : c < -3277 ? c + 3277 : 0); break; }
                case SHPM_WRAP: y = static_cast<q15>(static_cast<uint16_t>(static_cast<uint32_t>(v >> 8))); break;
                default: y = sat16(v >> 8); break;                                                      // LOFI: the gain in, clipped
            }
            if (lofi) {                                                                                 // the sample rate, then the bits
                ph_ += inc_;
                if (ph_ >= 65536) { ph_ -= 65536; hold_ = y; }
                y = hold_;
                if (sh > 0) y = sat16(((static_cast<int32_t>(y) + (1 << (sh - 1))) >> sh) << sh);
            }
            if (post) { y = sat16((static_cast<int32_t>(y) * (oq >> 8)) >> 12); oq += doq; }
            const int32_t m = mv >> 8;
            mv += ms;
            out[i] = m == kUnity ? y : static_cast<q15>(x + (((static_cast<int32_t>(y) - x) * m) >> 15));
        }
    }
private:
    static q15 tanh_q23(int32_t v) {
        const int32_t c = clamp_i32(v, -(4 << 23) + 1, (4 << 23) - 1);
        const uint32_t u = static_cast<uint32_t>(c + (4 << 23));
        return lerp15(kTanhTab[u >> 16], kTanhTab[(u >> 16) + 1], u & 0xFFFFu);
    }
    static int32_t gain_q8(int32_t drive) { return static_cast<int32_t>(exp2_scale(256u, clamp_i32(drive, -2 * 256, 6 * 256) * 256)); }
    // Out and the table's correction at this drive, Q12 (held under 4 octaves: the product with a sample stays in 32 bits)
    int32_t auto_gain(int32_t drive) const {
        const int32_t at = clamp_i32(drive, -2 * 256, 6 * 256) + 2 * 256, k = at >> 7 > kShaperAutoPts - 2 ? kShaperAutoPts - 2 : at >> 7, f = at - (k << 7);
        const int16_t *t = kShaperAuto[mode_];
        const int32_t oct = t[k] + (((t[k + 1] - t[k]) * f) >> 7) + out_g_.cur;
        return static_cast<int32_t>(exp2_scale(4096u, clamp_i32(oct, -12 * 256, 4 * 256 - 8) * 256));
    }
    int32_t mode_ = SHPM_TANH, drive_ = 256, bits_ = 16, dmod_ = 2 * 256, lp_ = 0, inc_ = 65536, ph_ = 65535;
    int32_t out_ = 0, ag_ = -1, oq_ = 0, doq_ = 0;     // Out in 1/256 octave; the last block's gain on the wet signal (Q12, -1: none yet), this block's line (Q20)
    KnobGlide dr_g_, out_g_;                // drive_ and out_ on their way
    bool auto_ = false;
    q15 mix_ = kUnity, hold_ = 0;
    DcBlocker dc_;
    ModRamp rd_;                            // the drive modulation's line (ADR-050)
    ModLine ml_;                            // the mix's
};

template <Scope S>
class Shaper : public ShaperBase {
public:
    const ModuleInfo &info() const override {
        static const ModuleInfo i = {"Shaper", S, 1, 1, SHP_N, false, {"in"}, {"out"},
            {{"mode", SHPM_TANH, 0, SHPM_N - 1}, {"drive", 256, -2 * 256, 6 * 256}, {"mix", kUnity, 0, kUnity}, {"bits", 16, 1, 16}, {"drive_mod", 2 * 256, 0, 6 * 256},
             {"out", 0, -4 * 256, 2 * 256}, {"rate", kRateOff, 6 * 12 * 256, kRateOff}, {"auto", 0, 0, 1}}, Rate::Follow};
        return i;
    }
};

/* ------------------------------------------------------------------ small utilities */

template <Scope S>
class Const : public Module {
public:
    const ModuleInfo &info() const override {
        static const ModuleInfo i = {"Const", S, 0, 1, 1, false, {}, {"out"}, {{"value", 0, -32768, 32767}}, Rate::Control};
        return i;
    }
    void set_param(int, int32_t v) override { v_ = static_cast<q15>(v); }
    void process(const ProcessCtx &ctx, const Ports &p) override { for (int i = 0; i < ctx.frames; i++) p.out[0][i] = v_; }
private:
    q15 v_ = 0;
};

template <Scope S>
class Vca : public Module {
public:
    const ModuleInfo &info() const override {
        static const ModuleInfo i = {"Vca", S, 1, 1, 1, false, {"in"}, {"out"}, {{"level", kUnity, -32768, kUnity}}, Rate::Follow};
        return i;
    }
    void set_param(int, int32_t v) override { g_ = static_cast<q15>(v); }
    SC_HOT void process(const ProcessCtx &ctx, const Ports &p) override {
        const q15 *m = p.mod[VCA_LEVEL];
        const q15 *in = p.in[0];
        q15 *out = p.out[0];
        const int32_t g = g_;                    // (a local: a store to `out` could alias g_, the compiler reloaded it every sample)
        const int n = ctx.frames;
        if (!m) { block_gain(out, in, static_cast<q15>(g), n); return; }
        // level 0, the level all modulation (the Ritual Machine's amp VCAs: the envelope into a level of 0): sat16(0 + m) is m
        if (g == 0) { for (int i = 0; i < n; i++) out[i] = mul15(in[i], m[i]); return; }
        for (int i = 0; i < n; i++) out[i] = mul15(in[i], sat16(g + m[i]));
    }
private:
    q15 g_ = kUnity;
};

template <Scope S>
class Mult : public Module {
public:
    const ModuleInfo &info() const override {
        static const ModuleInfo i = {"Mult", S, 2, 1, 0, false, {"a", "b"}, {"out"}, {}, Rate::Follow};
        return i;
    }
    void process(const ProcessCtx &ctx, const Ports &p) override { block_mul(p.out[0], p.in[0], p.in[1], ctx.frames); }
};

// N inputs at constant gains, the loop unrolled over them (direct pointers, no index table): the same terms as the general loop.
// Outside the class template: one copy for both scopes.
template <int N>
SC_HOT void mix_n(q15 *out, const q15 *const *in, const int32_t *g, int n) {
    const q15 *a = in[0], *b = in[N > 1 ? 1 : 0], *c = in[N > 2 ? 2 : 0], *d = in[N > 3 ? 3 : 0];
    for (int i = 0; i < n; i++) {
        int32_t acc = (a[i] * g[0] + (1 << 14)) >> 15;
        if (N > 1) acc += (b[i] * g[1] + (1 << 14)) >> 15;
        if (N > 2) acc += (c[i] * g[2] + (1 << 14)) >> 15;
        if (N > 3) acc += (d[i] * g[3] + (1 << 14)) >> 15;
        out[i] = sat16(acc);
    }
}

template <Scope S>
class Mix4 : public Module {
public:
    const ModuleInfo &info() const override {
        static const ModuleInfo i = {"Mix4", S, 4, 1, 4, false, {"1", "2", "3", "4"}, {"out"},
            {{"lvl1", 8192, -32768, kUnity}, {"lvl2", 8192, -32768, kUnity}, {"lvl3", 8192, -32768, kUnity}, {"lvl4", 8192, -32768, kUnity}}, Rate::Follow};
        return i;
    }
    void set_param(int idx, int32_t v) override { if (idx >= 0 && idx < 4) g_[idx] = static_cast<q15>(v); }
    SC_HOT void process(const ProcessCtx &ctx, const Ports &p) override {
        const q15 *mod[4] = {p.mod[0], p.mod[1], p.mod[2], p.mod[3]};
        if (!(mod[0] || mod[1] || mod[2] || mod[3])) {                  // the usual case: constant gains, and unused inputs (gain 0) cost nothing
            const q15 *in[4];
            int32_t g[4];
            int na = 0;
            for (int k = 0; k < 4; k++) if (g_[k] != 0) { in[na] = p.in[k]; g[na++] = g_[k]; }
            switch (na) {
                case 0: for (int i = 0; i < ctx.frames; i++) p.out[0][i] = 0; break;
                case 1: mix_n<1>(p.out[0], in, g, ctx.frames); break;
                case 2: mix_n<2>(p.out[0], in, g, ctx.frames); break;
                case 3: mix_n<3>(p.out[0], in, g, ctx.frames); break;
                default: mix_n<4>(p.out[0], in, g, ctx.frames); break;
            }
            return;
        }
        for (int i = 0; i < ctx.frames; i++) {
            int32_t acc = 0;
            for (int k = 0; k < 4; k++) acc += (p.in[k][i] * (mod[k] ? sat16(g_[k] + mod[k][i]) : g_[k]) + (1 << 14)) >> 15;
            p.out[0][i] = sat16(acc);
        }
    }
private:
    q15 g_[4] = {8192, 8192, 8192, 8192};
};

/* ------------------------------------------------------------------ Follower */

template <Scope S>
class Follower : public Module {
public:
    const ModuleInfo &info() const override {
        static const ModuleInfo i = {"Follower", S, 1, 1, FOL_N, false, {"in"}, {"env"},
            {{"attack", 5, 1, 5000}, {"release", 150, 1, 5000}, {"gain", 256, 16, 4096}, {"mode", 0, 0, 1}, {"thresh", 8192, 0, 32767}}, Rate::Control};
        return i;
    }
    void reset() override { env_ = 0; on_ = false; }
    void set_param(int idx, int32_t v) override {
        switch (idx) {
            case FOL_ATTACK: ca_ = coef(v); break;
            case FOL_RELEASE: cr_ = coef(v); break;
            case FOL_GAIN: gain_ = clamp_i32(v, 16, 4096); break;
            case FOL_MODE: gate_mode_ = v != 0; break;
            case FOL_THRESH: thr_ = clamp_i32(v, 0, 32767); break;
        }
    }
    SC_HOT void process(const ProcessCtx &ctx, const Ports &p) override {
        const q15 *x = p.in[0];
        q15 *y = p.out[0];
        int32_t e = env_;                                              // Q30: |x| << 15
        if (x == ctx.silence && e == 0) { on_ = false; for (int i = 0; i < ctx.frames; i++) y[i] = 0; return; }
        const int32_t ca = ca_, cr = cr_, g = gain_;
        if (gate_mode_) {                                              // a comparator: on above the level, off below 70 % of it (a hysteresis: no chatter)
            const int32_t hi = thr_, lo = thr_ - thr_ * 3 / 10;
            bool on = on_;
            for (int i = 0; i < ctx.frames; i++) {
                const int32_t a = (x[i] < 0 ? -static_cast<int32_t>(x[i]) : x[i]) << 15;
                const int32_t d = a - e;
                e += mulh(d, d > 0 ? ca : cr) * 2;
                const int32_t v = ((e >> 15) * g) >> 8;
                on = on ? v > lo : v > hi;
                y[i] = on ? 32767 : 0;
            }
            on_ = on;
            env_ = e;
            return;
        }
        for (int i = 0; i < ctx.frames; i++) {
            const int32_t a = (x[i] < 0 ? -static_cast<int32_t>(x[i]) : x[i]) << 15;
            const int32_t d = a - e;
            e += mulh(d, d > 0 ? ca : cr) * 2;                         // (a negative step rounds down: the release reaches 0)
            const int32_t v = ((e >> 15) * g) >> 8;
            y[i] = static_cast<q15>(v > 32767 ? 32767 : v);
        }
        env_ = e;
    }
private:
    // the one-pole's step for a time in ms: 1 - exp(-1 / (ms x fs / 1000)), Q31 (control rate: float)
    static int32_t coef(int32_t ms) {
        const float n = static_cast<float>(clamp_i32(ms, 1, 5000)) * (static_cast<float>(kSampleRate) / 1000.0f);
        return q31_from_f(-std::expm1f(-1.0f / n));
    }
    int32_t env_ = 0, ca_ = coef(5), cr_ = coef(150), gain_ = 256, thr_ = 8192;
    bool gate_mode_ = false, on_ = false;
};

/* ------------------------------------------------------------------ KeyMap */

template <Scope S>
class KeyMap : public Module {
public:
    const ModuleInfo &info() const override {
        static const ModuleInfo i = {"KeyMap", S, 1, 1, KEY_N, false, {"pitch"}, {"out"}, {{"centre", 60, 0, 127}, {"span", 60, 6, 120}}, Rate::Control};
        return i;
    }
    void set_param(int idx, int32_t v) override {
        if (idx == KEY_CENTRE) centre_ = clamp_i32(v, 0, 127) * 256;
        else if (idx == KEY_SPAN) span_ = clamp_i32(v, 6, 120) * 256;
    }
    SC_HOT void process(const ProcessCtx &ctx, const Ports &p) override {
        const int32_t st = (static_cast<int32_t>(p.in[0][ctx.frames - 1]) * 18432) >> 15;          // 1/256 semitone from C4 (1.0 = 72 semitones)
        const int32_t d = st - (centre_ - 60 * 256);
        block_fill(p.out[0], static_cast<q15>(clamp_i32(static_cast<int32_t>((static_cast<int64_t>(d) * 32767) / span_), -32767, 32767)), ctx.frames);
    }
private:
    int32_t centre_ = 60 * 256, span_ = 60 * 256;
};

/* ------------------------------------------------------------------ Random */

template <Scope S>
class Random : public Module {
public:
    const ModuleInfo &info() const override {
        static const ModuleInfo i = {"Random", S, 1, 1, RND_N, false, {"gate"}, {"out"},
            {{"mode", RNDM_STEP, 0, 3}, {"rate", 2 * 12 * kSemi, -6 * 12 * kSemi, 8 * 12 * kSemi}, {"slew", 0, 0, 2000}, {"unipolar", 0, 0, 1}, {"sync", 0, 0, kSyncLens}}, Rate::Dynamic};
        return i;
    }
    bool init(Memory &) override { one_hz_ = hz_to_inc(1.0f); return true; }
    void reset() override {
        ph_ = 0; gate_ = false;
        prev_ = next_ = cur_ = static_cast<q15>(noise_.next());                 // a voice starts on a value of its own, not on 0
        next_ = static_cast<q15>(noise_.next());
        y_ = static_cast<int32_t>(cur_) << 15;
    }
    void set_param(int idx, int32_t v) override {
        switch (idx) {
            case RND_MODE: mode_ = clamp_i32(v, 0, 3); break;
            case RND_RATE: rate_ = v; break;
            case RND_SLEW: slew_ = v <= 0 ? 0 : coef(v); break;
            case RND_UNIPOLAR: uni_ = v != 0; break;
            case RND_SYNC: units_ = sync_units(v); break;
        }
    }
    bool fast_out() const override { return mode_ == RNDM_NOISE; }
    SC_HOT void process(const ProcessCtx &ctx, const Ports &p) override {
        const uint32_t inc = units_ ? sync_.block(ctx.transport, units_, ph_, S == Scope::Global) : exp2_scale(one_hz_, clamp_i32(rate_, -12 * 12 * kSemi, 12 * 12 * kSemi) * 256 / 12);
        const q15 *g = p.in[0];
        for (int i = 0; i < ctx.frames; i++) {
            int32_t t;                                                          // the value before the slew
            switch (mode_) {
                case RNDM_NOISE: t = noise_.next(); break;
                case RNDM_NOTE: {
                    const bool on = g[i] > 16384;
                    if (on && !gate_) cur_ = static_cast<q15>(noise_.next());
                    gate_ = on;
                    t = cur_;
                    break;
                }
                default: {
                    const uint32_t before = ph_;
                    ph_ += inc;
                    if (ph_ < before) { prev_ = next_; next_ = static_cast<q15>(noise_.next()); }
                    t = mode_ == RNDM_STEP ? prev_ : prev_ + static_cast<int32_t>((static_cast<int64_t>(next_ - prev_) * (ph_ >> 16)) >> 16);
                    break;
                }
            }
            int32_t v = t;
            if (slew_) { const int32_t d = (t << 15) - y_; y_ += mulh(d, slew_) * 2; v = y_ >> 15; }
            if (uni_) v = (v + 32768) >> 1;
            p.out[0][i] = sat16(v);
        }
    }
private:
    // the one-pole's step for a time in ms: 1 - exp(-1 / (ms x fs / 1000)), Q31 (control rate: float)
    static int32_t coef(int32_t ms) {
        const float n = static_cast<float>(clamp_i32(ms, 1, 2000)) * (static_cast<float>(kSampleRate) / 1000.0f);
        return q31_from_f(-std::expm1f(-1.0f / n));
    }
    static uint32_t next_seed() { static uint32_t n = 0; return 0x9E3779B1u * (++n) + 0x7F4A7C15u; }     // each instance its own sequence
    int32_t mode_ = RNDM_STEP, rate_ = 2 * 12 * kSemi, slew_ = 0, y_ = 0;
    bool uni_ = false, gate_ = false;
    q15 prev_ = 0, next_ = 0, cur_ = 0;
    uint32_t ph_ = 0, one_hz_ = 0;
    int32_t units_ = 0;
    SyncRate sync_;
    Noise noise_{next_seed()};
};

/* ------------------------------------------------------------------ Slew / Math / Func / Range */

// 2^x and log2(x) from the float's bits and a polynomial (modular/mdsp.h's, 5e-6 and 3e-5 relative error): about 20 cycles where powf costs
// thousands on the S3. x^y = fast_exp2(y * fast_log2(x)).
inline float fast_exp2(float x) {
    x = x < -126.f ? -126.f : (x > 126.f ? 126.f : x);
    int i = static_cast<int>(x);
    if (x < static_cast<float>(i)) i--;
    const float f = x - static_cast<float>(i);
    const float p = 1.f + f * (0.693018631f + f * (0.241404768f + f * (0.0520739356f + f * 0.0134934755f)));
    int32_t bits;
    std::memcpy(&bits, &p, 4);
    bits += i * (1 << 23);
    float y;
    std::memcpy(&y, &bits, 4);
    return y;
}
inline float fast_log2(float x) {
    if (!(x > 1e-37f)) return -126.f;
    int32_t bits;
    std::memcpy(&bits, &x, 4);
    const int e = ((bits >> 23) & 255) - 127;
    bits = (bits & 0x007FFFFF) | (127 << 23);
    float m;
    std::memcpy(&m, &bits, 4);
    const float u = m - 1.f;
    return static_cast<float>(e) + u * (1.4418255f + u * (-0.708678912f + u * (0.415411186f + u * (-0.194408323f + u * 0.0458789501f))));
}

// An input as a value: its base (Q12) plus the cables into it (a modulator's +-1 at depth 1 is +-2 here: the cable's range is 2). Without
// a cable, the base.
inline float in_value(const Ports &p, int j, int i, float base) {
    const q15 *m = p.mod[j];
    return m ? base + static_cast<float>(m[i]) * (2.0f / 32768.0f) : base;
}
inline float q12(int32_t v) { return static_cast<float>(v) * (1.0f / 4096.0f); }
inline q15 out_q15(float y) {
    y *= 32768.0f;
    return y >= 32767.0f ? static_cast<q15>(32767) : (y <= -32768.0f ? static_cast<q15>(-32768) : static_cast<q15>(static_cast<int32_t>(y + (y >= 0.0f ? 0.5f : -0.5f))));
}
// is a wired input fast (read per sample)? one that is not wired is a constant
inline bool wired_fast(const Ports &p, int j) { return p.mod[j] && !slow_mod(p, j); }

template <Scope S>
class Slew : public Module {
public:
    const ModuleInfo &info() const override {
        static const ModuleInfo i = {"Slew", S, 0, 1, SLW_N, false, {}, {"out"},
            {{"in", 0, -8 * 4096, 8 * 4096}, {"rise", 500, 1, 100000}, {"fall", 500, 1, 100000}, {"mode", 0, 0, 1}}, Rate::Dynamic};
        return i;
    }
    void reset() override { primed_ = false; }
    void set_param(int idx, int32_t v) override {
        switch (idx) {
            case SLW_IN: in_ = q12(v); break;
            case SLW_RISE: rise_ = clamp_i32(v, 1, 100000); break;
            case SLW_FALL: fall_ = clamp_i32(v, 1, 100000); break;
            case SLW_MODE: lin_ = v != 0; break;
        }
        const float spms = static_cast<float>(kSampleRate) * 0.0001f;                  // samples in 0.1 ms
        ku_ = lin_ ? 1.0f / (static_cast<float>(rise_) * spms) : 1.0f - std::exp2(-6.644f / (static_cast<float>(rise_) * spms));
        kd_ = lin_ ? 1.0f / (static_cast<float>(fall_) * spms) : 1.0f - std::exp2(-6.644f / (static_cast<float>(fall_) * spms));
    }
    bool fast_out() const override { return fast_; }
    SC_HOT void process(const ProcessCtx &ctx, const Ports &p) override {
        fast_ = wired_fast(p, SLW_IN);
        float y = y_;
        const q15 *m = p.mod[SLW_IN];
        const float k = 2.0f / 32768.0f, base = in_, ku = ku_, kd = kd_;
        if (!primed_) { y = m ? base + static_cast<float>(m[0]) * k : base; primed_ = true; }   // (no glide from 0 at the first block)
        q15 *out = p.out[0];
        const int n = ctx.frames;
        if (lin_) {
            for (int i = 0; i < n; i++) {
                const float d = (m ? base + static_cast<float>(m[i]) * k : base) - y;
                const float s = d > 0.0f ? ku : kd;
                y += d > s ? s : (d < -s ? -s : d);
                out[i] = out_q15(y);
            }
        } else {
            for (int i = 0; i < n; i++) {
                const float d = (m ? base + static_cast<float>(m[i]) * k : base) - y;
                y += d * (d > 0.0f ? ku : kd);
                out[i] = out_q15(y);
            }
        }
        y_ = y;
    }
private:
    float in_ = 0, ku_ = 0.01f, kd_ = 0.01f, y_ = 0;
    int32_t rise_ = 500, fall_ = 500;
    bool lin_ = false, primed_ = false, fast_ = false;
};

template <Scope S>
class MathOp : public Module {
public:
    const ModuleInfo &info() const override {
        static const ModuleInfo i = {"Math", S, 0, 1, MTH_N, false, {}, {"out"},
            {{"op", 0, 0, MTHO_N - 1}, {"a", 0, -8 * 4096, 8 * 4096}, {"b", 0, -8 * 4096, 8 * 4096}}, Rate::Dynamic};
        return i;
    }
    void set_param(int idx, int32_t v) override {
        switch (idx) {
            case MTH_OP: op_ = clamp_i32(v, 0, MTHO_N - 1); break;
            case MTH_A: a_ = q12(v); break;
            case MTH_B: b_ = q12(v); break;
        }
    }
    bool fast_out() const override { return fast_; }
    SC_HOT void process(const ProcessCtx &ctx, const Ports &p) override {
        fast_ = wired_fast(p, MTH_A) || wired_fast(p, MTH_B);
        if (!fast_) { block_fill(p.out[0], out_q15(calc(in_value(p, MTH_A, ctx.frames - 1, a_), in_value(p, MTH_B, ctx.frames - 1, b_))), ctx.frames); return; }
        for (int i = 0; i < ctx.frames; i++) p.out[0][i] = out_q15(calc(in_value(p, MTH_A, i, a_), in_value(p, MTH_B, i, b_)));
    }
private:
    float calc(float a, float b) const {
        switch (op_) {
            case MTHO_SUB: return a - b;
            case MTHO_MUL: return a * b;
            case MTHO_MIN: return a < b ? a : b;
            case MTHO_MAX: return a > b ? a : b;
            case MTHO_MEAN: return (a + b) * 0.5f;
            case MTHO_DIFF: return std::fabs(a - b);
            case MTHO_GT: return a > b ? 1.0f : 0.0f;
            default: return a + b;
        }
    }
    float a_ = 0, b_ = 0;
    int32_t op_ = 0;
    bool fast_ = false;
};

template <Scope S>
class Func : public Module {
public:
    const ModuleInfo &info() const override {
        static const ModuleInfo i = {"Func", S, 0, 1, FNC_N, false, {}, {"out"},
            {{"fn", 0, 0, FNCF_N - 1}, {"steps", 12, 1, 48}, {"in", 0, -8 * 4096, 8 * 4096}}, Rate::Dynamic};
        return i;
    }
    void set_param(int idx, int32_t v) override {
        switch (idx) {
            case FNC_FN: fn_ = clamp_i32(v, 0, FNCF_N - 1); break;
            case FNC_STEPS: steps_ = static_cast<float>(clamp_i32(v, 1, 48)); inv_steps_ = 1.0f / steps_; break;
            case FNC_IN: in_ = q12(v); break;
        }
    }
    bool fast_out() const override { return fast_; }
    SC_HOT void process(const ProcessCtx &ctx, const Ports &p) override {
        fast_ = wired_fast(p, FNC_IN);
        if (!fast_) { block_fill(p.out[0], out_q15(calc(in_value(p, FNC_IN, ctx.frames - 1, in_))), ctx.frames); return; }
        for (int i = 0; i < ctx.frames; i++) p.out[0][i] = out_q15(calc(in_value(p, FNC_IN, i, in_)));
    }
private:
    float calc(float v) const {
        switch (fn_) {
            case FNCF_NEG: return -v;
            case FNCF_INV: return 1.0f - v;
            case FNCF_SQUARE: return v * v;
            case FNCF_CUBE: return v * v * v;
            case FNCF_SQRT: return v < 0.0f ? -std::sqrt(-v) : std::sqrt(v);
            case FNCF_SIGN: return v > 0.0f ? 1.0f : (v < 0.0f ? -1.0f : 0.0f);
            case FNCF_RECT_POS: return v > 0.0f ? v : 0.0f;
            case FNCF_RECT_NEG: return v < 0.0f ? v : 0.0f;
            case FNCF_QUANT: return std::floor(v * steps_ + 0.5f) * inv_steps_;
            case FNCF_FLOOR: return std::floor(v * steps_) * inv_steps_;
            case FNCF_WRAP: return v - std::floor(v);
            default: return std::fabs(v);
        }
    }
    float in_ = 0, steps_ = 12, inv_steps_ = 1.0f / 12.0f;
    int32_t fn_ = 0;
    bool fast_ = false;
};

template <Scope S>
class Range : public Module {
public:
    const ModuleInfo &info() const override {
        static const ModuleInfo i = {"Range", S, 0, 1, RNG_N, false, {}, {"out"},
            {{"in_lo", -4096, -8 * 4096, 8 * 4096}, {"in_hi", 4096, -8 * 4096, 8 * 4096}, {"out_lo", 0, -8 * 4096, 8 * 4096}, {"out_hi", 4096, -8 * 4096, 8 * 4096},
             {"curve", 0, -100, 100}, {"clamp", 1, 0, 1}, {"in", 0, -8 * 4096, 8 * 4096}}, Rate::Dynamic};
        return i;
    }
    void set_param(int idx, int32_t v) override {
        switch (idx) {
            case RNG_INLO: ilo_ = q12(v); break;
            case RNG_INHI: ihi_ = q12(v); break;
            case RNG_OUTLO: olo_ = q12(v); break;
            case RNG_OUTHI: ohi_ = q12(v); break;
            case RNG_CURVE: curve_ = static_cast<float>(clamp_i32(v, -100, 100)) * 0.01f; break;
            case RNG_CLAMP: clamp_ = v != 0; break;
            case RNG_IN: in_ = q12(v); break;
        }
        const float span = ihi_ - ilo_;
        k_ = std::fabs(span) < 1e-6f ? 0.0f : 1.0f / span;
        e_ = curve_ >= 0.0f ? 1.0f + 3.0f * curve_ : 1.0f / (1.0f - 3.0f * curve_);
        bent_ = std::fabs(curve_) > 0.005f;
    }
    bool fast_out() const override { return fast_; }
    SC_HOT void process(const ProcessCtx &ctx, const Ports &p) override {
        fast_ = wired_fast(p, RNG_IN);
        if (!fast_) { block_fill(p.out[0], out_q15(calc(in_value(p, RNG_IN, ctx.frames - 1, in_))), ctx.frames); return; }
        for (int i = 0; i < ctx.frames; i++) p.out[0][i] = out_q15(calc(in_value(p, RNG_IN, i, in_)));
    }
private:
    float calc(float x) const {
        float t = (x - ilo_) * k_;
        if (clamp_ || bent_) t = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);               // (a curve only bends 0..1)
        if (bent_) t = fast_exp2(e_ * fast_log2(t));                                      // (t = 0: 2^-126 x e, nothing)
        return olo_ + t * (ohi_ - olo_);
    }
    float ilo_ = -1, ihi_ = 1, olo_ = 0, ohi_ = 1, curve_ = 0, k_ = 0.5f, e_ = 1, in_ = 0;
    bool clamp_ = true, bent_ = false, fast_ = false;
};

template <Scope S>
class Quant : public Module {
public:
    const ModuleInfo &info() const override {
        static const ModuleInfo i = {"Quant", S, 0, 1, QNT_N, false, {}, {"out"},
            {{"scale", 0xFFF, 1, 0xFFF}, {"root", 0, 0, 11}, {"mode", QNTM_NEAR, 0, QNTM_N - 1}, {"span", 12 * 4096, 4096, 96 * 4096},
             {"in", 0, -8 * 4096, 8 * 4096}}, Rate::Dynamic};
        return i;
    }
    void set_param(int idx, int32_t v) override {
        switch (idx) {
            case QNT_SCALE: scale_ = static_cast<uint32_t>(clamp_i32(v, 1, 0xFFF)); break;
            case QNT_ROOT: root_ = clamp_i32(v, 0, 11); break;
            case QNT_MODE: mode_ = clamp_i32(v, 0, QNTM_N - 1); break;
            case QNT_SPAN: span_ = q12(clamp_i32(v, 4096, 96 * 4096)); inv_span_ = 1.0f / span_; break;
            case QNT_IN: in_ = q12(v); break;
        }
    }
    bool fast_out() const override { return fast_; }
    SC_HOT void process(const ProcessCtx &ctx, const Ports &p) override {
        fast_ = wired_fast(p, QNT_IN);
        if (!fast_) { block_fill(p.out[0], out_q15(calc(in_value(p, QNT_IN, ctx.frames - 1, in_))), ctx.frames); return; }
        for (int i = 0; i < ctx.frames; i++) p.out[0][i] = out_q15(calc(in_value(p, QNT_IN, i, in_)));
    }
private:
    // is the semitone n (0 = the note played) in the scale on the root?
    bool allowed(int n) const {
        int d = (n - root_) % 12;
        if (d < 0) d += 12;
        return (scale_ >> d) & 1u;
    }
    float calc(float x) const {
        const float s = x * span_;                                                  // semitones
        const int lo0 = static_cast<int>(std::floor(s));
        int lo = lo0, hi = lo0 + 1;                                                 // the nearest allowed one below (or at) s, and above it
        if (static_cast<float>(lo0) == s) hi = lo0;
        for (int k = 0; k < 12 && !allowed(lo); k++) lo--;
        for (int k = 0; k < 12 && !allowed(hi); k++) hi++;
        int n;
        if (mode_ == QNTM_DOWN) n = lo;
        else if (mode_ == QNTM_UP) n = hi;
        else n = (s - static_cast<float>(lo) <= static_cast<float>(hi) - s) ? lo : hi;
        return static_cast<float>(n) * inv_span_;
    }
    uint32_t scale_ = 0xFFF;
    int32_t root_ = 0, mode_ = QNTM_NEAR;
    float span_ = 12.0f, inv_span_ = 1.0f / 12.0f, in_ = 0;
    bool fast_ = false;
};

template <typename T>
ModuleType type_of() { return module_type_of<T>(); }

}  // namespace

void register_synth_modules(Registry &r) {
    r.add(T_OSC, type_of<Osc<Scope::Voice>>());
    r.add(T_OSC_G, type_of<Osc<Scope::Global>>());
    r.add(T_ENV, type_of<Env<Scope::Voice>>());
    r.add(T_ENV_G, type_of<Env<Scope::Global>>());
    r.add(T_EG, type_of<Eg>());
    r.add(T_LFO_V, type_of<Lfo<Scope::Voice>>());
    r.add(T_LFO_G, type_of<Lfo<Scope::Global>>());
    r.add(T_FILTER_V, type_of<Filter<Scope::Voice>>());
    r.add(T_FILTER_G, type_of<Filter<Scope::Global>>());
    r.add(T_VCA_V, type_of<Vca<Scope::Voice>>());
    r.add(T_VCA_G, type_of<Vca<Scope::Global>>());
    r.add(T_MIX4_V, type_of<Mix4<Scope::Voice>>());
    r.add(T_MIX4_G, type_of<Mix4<Scope::Global>>());
    r.add(T_MULT_V, type_of<Mult<Scope::Voice>>());
    r.add(T_MULT_G, type_of<Mult<Scope::Global>>());
    r.add(T_SHAPER_V, type_of<Shaper<Scope::Voice>>());
    r.add(T_SHAPER_G, type_of<Shaper<Scope::Global>>());
    r.add(T_CONST_V, type_of<Const<Scope::Voice>>());
    r.add(T_CONST_G, type_of<Const<Scope::Global>>());
    r.add(T_FOLLOW_V, type_of<Follower<Scope::Voice>>());
    r.add(T_FOLLOW_G, type_of<Follower<Scope::Global>>());
    r.add(T_KEYMAP_V, type_of<KeyMap<Scope::Voice>>());
    r.add(T_KEYMAP_G, type_of<KeyMap<Scope::Global>>());
    r.add(T_RANDOM_V, type_of<Random<Scope::Voice>>());
    r.add(T_RANDOM_G, type_of<Random<Scope::Global>>());
    r.add(T_SLEW_V, type_of<Slew<Scope::Voice>>());
    r.add(T_SLEW_G, type_of<Slew<Scope::Global>>());
    r.add(T_MATH_V, type_of<MathOp<Scope::Voice>>());
    r.add(T_MATH_G, type_of<MathOp<Scope::Global>>());
    r.add(T_FUNC_V, type_of<Func<Scope::Voice>>());
    r.add(T_FUNC_G, type_of<Func<Scope::Global>>());
    r.add(T_RANGE_V, type_of<Range<Scope::Voice>>());
    r.add(T_RANGE_G, type_of<Range<Scope::Global>>());
    r.add(T_QUANT_V, type_of<Quant<Scope::Voice>>());
    r.add(T_QUANT_G, type_of<Quant<Scope::Global>>());
}

}  // namespace sc
