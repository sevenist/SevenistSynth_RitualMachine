#pragma once
// Parameter smoothers (ADR-007: both kinds, chosen per parameter type).
//   Ramp    : linear, reaches the target exactly after n samples. For gains, mixes, pitch glides, and
//             anything the control rate retargets once per block. One add per sample.
//   OnePole : exponential. For knobs and values with no natural deadline; snaps when the step rounds to 0.
#include <cmath>
#include <cstdint>
#include "engine/dsp/config.h"
#include "engine/dsp/q.h"

namespace sc {

// q31 value, linear ramp. Typical use: ramp.set_target(gain31, kBlock) once per block, then next() per sample.
class Ramp {
public:
    void reset(q31 v) { cur_ = v; step_ = 0; left_ = 0; target_ = v; }
    void set_target(q31 target, int samples) {
        target_ = target;
        if (samples <= 0) { cur_ = target; step_ = 0; left_ = 0; return; }
        left_ = samples;
        step_ = (static_cast<int64_t>(target) - cur_) / samples;
    }
    // [AUDIO] advance one sample, returns the new value
    q31 next() {
        if (left_ > 0) {
            if (--left_ == 0) cur_ = target_;
            else cur_ = static_cast<q31>(cur_ + step_);
        }
        return cur_;
    }
    q31 value() const { return cur_; }
    bool active() const { return left_ > 0; }

private:
    q31 cur_ = 0, target_ = 0;
    int64_t step_ = 0;
    int left_ = 0;
};

class OnePole {
public:
    // time constant in milliseconds to reach ~63 % of a step (control rate / init)
    static q31 coef_from_ms(float ms) {
        const float k = -std::expm1f(-1.0f / (ms * 0.001f * static_cast<float>(kSampleRate)));   // (expm1: 1 - exp() keeps its digits in float)
        return q31_from_f(k > 0.999999f ? 0.999999f : k);
    }
    void reset(q31 v) { y_ = v; }
    void set_coef(q31 k) { k_ = k; }
    // [AUDIO]
    q31 next(q31 target) {
        int64_t diff = static_cast<int64_t>(target) - y_;
        int64_t inc = (diff * k_ + (1LL << 30)) >> 31;
        if (inc == 0) y_ = target; else y_ = static_cast<q31>(y_ + inc);
        return y_;
    }
    q31 value() const { return y_; }

private:
    q31 y_ = 0, k_ = 0;
};

// A q15 value (0 .. 32767: a knob plus its modulation) that a module reads once a block: an exponential glide (about 3 ms) stepped once a
// block, whose value at the end of the last block and at the end of this one let a loop run a straight line between them (line()).
// Without it a knob's steps (a new value every few ms) and a modulation read once a block jump the waveform: clicks. Lands exactly on a
// value that stays (the step rounds to nothing); after reset() the next value is taken at once (a voice start, a new instance).
class BlockGlide {
public:
    void reset() { fresh_ = true; }
    SC_INLINE q15 next(q15 target, int n) {
        prev_ = cur_;
        const float t = static_cast<float>(target);
        if (fresh_) { v_ = t; prev_ = cur_ = target; fresh_ = false; return cur_; }
        if (t == v_) return cur_;                                   // (still: the usual case, nothing to do)
        const float d = t - v_;
        v_ = std::fabs(d) < 1.0f ? t : v_ + d * (n == kBlock ? kStep : static_cast<float>(n) / (kTau + static_cast<float>(n)));
        cur_ = static_cast<q15>(static_cast<int32_t>(v_ + 0.5f));
        return cur_;
    }
    q15 prev() const { return prev_; }          // the value at the end of the last block
    q15 value() const { return cur_; }          // ... and at the end of this one
    bool moving() const { return prev_ != cur_; }
    // The straight line from prev() to value() over n samples, in 1/65536: next() gives the first sample's value .. value() at the last
    struct Line {
        int32_t v, d;
        SC_INLINE q15 next() { v += d; return static_cast<q15>(v >> 16); }
    };
    Line line(int n) const { return {prev_ * 65536 + 32768, ((cur_ - prev_) * 65536) / (n > 0 ? n : 1)}; }

private:
    static constexpr float kTau = 0.003f * static_cast<float>(kSampleRate);      // samples
    static constexpr float kStep = static_cast<float>(kBlock) / (kTau + static_cast<float>(kBlock));     // (a block's share of the way)
    float v_ = 0.0f;
    q15 prev_ = 0, cur_ = 0;
    bool fresh_ = true;
};

}  // namespace sc
