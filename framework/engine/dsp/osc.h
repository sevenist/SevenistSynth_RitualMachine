#pragma once
// Band-limited oscillator waveforms (ADR-015): PolyBLEP for steps (saw, pulse) and PolyBLAMP for slope
// corners (triangle). `t` is the phase (2^32 = one cycle) and `dt` the per-sample increment, both unsigned,
// so audio-rate pitch modulation just changes dt every sample. Outputs are q15.
// The correction is a 2-sample-wide polynomial around each discontinuity; the only division happens inside
// that window (at most twice per cycle).
#include <cstdint>
#include "engine/dsp/config.h"
#include "engine/dsp/q.h"

namespace sc {

// floor(d * 2^15 / dt) for d < dt <= 2^31: how far (Q15) a sample is from an edge, in samples. A 32-bit divide of the top bits, then one
// step of correction: exact, and no 64-bit divide (a library call of 100+ cycles on the ESP32-S3, twice an edge).
SC_INLINE int32_t edge_q15(uint32_t d, uint32_t dt) {
    const int top = __builtin_clz(dt), k = top < 15 ? 15 - top : 0;                  // dt >> k in [2^16, 2^17) (k = 0: below it already)
    int32_t q = static_cast<int32_t>(((d >> k) << 15) / (dt >> k));
    if (k) {                                                                         // (at most one off)
        const int64_t r = (static_cast<int64_t>(d) << 15) - static_cast<int64_t>(static_cast<uint64_t>(static_cast<uint32_t>(q)) * dt);
        if (r < 0) q--;
        else if (r >= static_cast<int64_t>(dt)) q++;
    }
    return q;
}

// Whether phase t is inside the two-sample window around phase 0 (one compare): where the residuals below are not 0.
SC_INLINE bool near_edge(uint32_t t, uint32_t dt) { return t + dt - 1u < 2u * dt - 1u; }

// Residual of a unit-height step at phase 0 (to subtract for a falling step of size 2, add for a rising one),
// Q15 in [-1, 0] after the step and [0, 1] before it.
SC_INLINE int32_t blep_q15(uint32_t t, uint32_t dt) {
    if (!near_edge(t, dt) || dt == 0) return 0;
    const bool after = t < dt;                                           // just after the step, else just before it
    const int32_t x = edge_q15(after ? t : 0u - t, dt);                  // the distance, Q15 0..1
    const int32_t r = 32768 - 2 * x + ((x * x) >> 15);
    return after ? -r : r;
}

// Rising saw (-1 .. +1): naive minus the step residual.
SC_INLINE q15 osc_saw(uint32_t t, uint32_t dt) {
    int32_t naive = static_cast<int32_t>(t >> 16) - 32768;
    return sat16(naive - blep_q15(t, dt));
}

// Pulse with the falling edge at phase `pw` (threshold, 2^32 * duty). Levels are +-1 like an analog PWM, so
// the output carries a DC offset of 2*duty - 1 (removing it would push a narrow pulse past full scale).
SC_INLINE q15 osc_pulse(uint32_t t, uint32_t dt, uint32_t pw) {
    int32_t naive = t < pw ? 32767 : -32768;
    return sat16(naive + blep_q15(t, dt) - blep_q15(t - pw, dt));
}

// Corner residual (Q15) for a slope change at phase 0: s' * (1-|x|)^3 / 6 where s' is the slope change per
// sample and x the distance to the corner in samples (the integral of the BLEP residual).
SC_INLINE int32_t blamp_q15(uint32_t t, uint32_t dt) {
    if (!near_edge(t, dt) || dt == 0) return 0;
    const int32_t u = 32768 - edge_q15(t < dt ? t : 0u - t, dt);                   // 1 - the distance, Q15
    const uint32_t u3 = static_cast<uint32_t>((((u * u) >> 15) * u) >> 15);
    return static_cast<int32_t>((4u * (dt >> 17) * u3 / 3u) >> 15);                // slope change of 8 per cycle, / 6 (dt in Q15 of a cycle)
}

// Triangle (+1 at phase 0, -1 at phase 0.5) with corner correction.
SC_INLINE q15 osc_tri(uint32_t t, uint32_t dt) {
    int32_t naive = t < 0x80000000u ? 32767 - static_cast<int32_t>(t >> 15) : static_cast<int32_t>(t >> 15) - 98303;
    int32_t v = naive - blamp_q15(t, dt) + blamp_q15(t + 0x80000000u, dt);
    return sat16(v);
}

}  // namespace sc
