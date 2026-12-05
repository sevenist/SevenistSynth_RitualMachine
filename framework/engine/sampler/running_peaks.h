#pragma once
// The amplitude overview of a .smp (smp_format.h) while the length is still unknown: a recording, a file being decoded. The peak of
// every `win_` frames is kept; when the 64 are used, pairs merge and win_ doubles.
#include <cstdint>
#include "engine/sampler/smp_format.h"

namespace sc {

class RunningPeaks {
public:
    void reset() { *this = RunningPeaks(); }
    void add(const int16_t *x, uint32_t n) {
        for (uint32_t i = 0; i < n; i++) {
            const uint32_t a = static_cast<uint32_t>(x[i] < 0 ? -x[i] : x[i]);
            if (a > cur_) cur_ = a;
            if (++fill_ < win_) continue;
            if (n_ == kSmpPeaks) {                                          // full: halve the resolution
                for (int k = 0; k < kSmpPeaks / 2; k++) pk_[k] = pk_[2 * k] > pk_[2 * k + 1] ? pk_[2 * k] : pk_[2 * k + 1];
                n_ = kSmpPeaks / 2;
                win_ *= 2;
                fill_ = win_ / 2;                                           // (the window just finished is half of a new one: it goes on filling)
                continue;
            }
            pk_[n_++] = level(cur_);
            fill_ = 0; cur_ = 0;
        }
    }
    // The end: the header's 64 values. Never all zero (that would read as "not stored").
    void finish(uint8_t out[kSmpPeaks]) {
        if (fill_ && n_ < kSmpPeaks) pk_[n_++] = level(cur_);
        for (int b = 0; b < kSmpPeaks; b++) out[b] = n_ ? pk_[static_cast<uint32_t>(b) * n_ / kSmpPeaks] : 0;
        if (!out[0]) out[0] = 1;
    }
private:
    static uint8_t level(uint32_t a) { return static_cast<uint8_t>(a >> 7 > 255 ? 255 : a >> 7); }
    uint8_t pk_[kSmpPeaks] = {};
    uint32_t n_ = 0, win_ = 512, fill_ = 0, cur_ = 0;
};

}  // namespace sc
