#pragma once
// From the engine's rate to the DAW's: a windowed sinc (64 input samples, Kaiser, about 80 dB), its coefficients from a table of 512
// positions between two input samples, interpolated. At the engine's own rate nothing is computed: the samples pass as they are.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

class Resampler {
public:
    static constexpr int kTaps = 64, kPhases = 512, kPull = 32;     // kPull: frames asked of the engine at a time (its block)

    // [not while render() runs]
    void set(double in_rate, double out_rate) {
        step_ = in_rate / out_rate;
        table_.clear();
        if (step_ != 1.0) make_table(std::min(1.0, 1.0 / step_));
        latency_ = step_ == 1.0 ? 0 : static_cast<int>(std::lround((kTaps / 2) / step_));
        std::memset(hist_, 0, sizeof hist_);
        at_ = 0;
        frac_ = 0.0;
        got_ = kPull;
    }
    int latency() const { return latency_; }                        // output frames

    // [AUDIO] n frames; pull(int16_t *stereo, int frames, int i) gives the engine's next ones, wanted
    // at output frame i.
    template <class Pull> void render(float *l, float *r, int n, Pull pull) {
        for (int i = 0; i < n; i++) {
            if (step_ == 1.0) {
                const int16_t *s = next(pull, i);
                l[i] = s[0] * kScale;
                r[i] = s[1] * kScale;
                continue;
            }
            for (; frac_ >= 1.0; frac_ -= 1.0) {                    // (the history is written twice, so the last kTaps are in one piece)
                const int16_t *s = next(pull, i);
                for (int c = 0; c < 2; c++) hist_[c][at_] = hist_[c][at_ + kTaps] = s[c] * kScale;
                at_ = (at_ + 1) % kTaps;
            }
            const double p = frac_ * kPhases;
            const int ph = static_cast<int>(p);
            const float f = static_cast<float>(p - ph);
            const float *a = &table_[static_cast<size_t>(ph) * kTaps], *b = a + kTaps;
            float out[2] = {0.f, 0.f};
            for (int k = 0; k < kTaps; k++) {
                const float g = a[k] + f * (b[k] - a[k]);
                out[0] += g * hist_[0][at_ + k];
                out[1] += g * hist_[1][at_ + k];
            }
            l[i] = out[0];
            r[i] = out[1];
            frac_ += step_;
        }
    }

private:
    static constexpr float kScale = 1.f / 32768.f;

    template <class Pull> const int16_t *next(Pull &pull, int i) {
        if (got_ >= kPull) { pull(in_, kPull, i); got_ = 0; }
        return &in_[2 * got_++];
    }

    static double bessel0(double x) {
        double sum = 1.0, term = 1.0;
        for (int k = 1; k < 40; k++) { term *= (x / (2 * k)) * (x / (2 * k)); sum += term; }
        return sum;
    }

    // Row ph, column k: what the k-th oldest sample weighs for an output ph / kPhases after the middle of the 64.
    void make_table(double cutoff) {                                // cutoff: 1 = half the engine's rate
        constexpr double kBeta = 8.0, kPi = 3.14159265358979323846;
        table_.resize(static_cast<size_t>(kPhases + 1) * kTaps);
        for (int ph = 0; ph <= kPhases; ph++) {
            float *row = &table_[static_cast<size_t>(ph) * kTaps];
            double sum = 0.0;
            for (int k = 0; k < kTaps; k++) {
                const double t = k - (kTaps / 2 - 1) - static_cast<double>(ph) / kPhases, w = t / (kTaps / 2);
                const double x = kPi * cutoff * t;
                const double g = (std::fabs(x) < 1e-9 ? 1.0 : std::sin(x) / x) * (w * w < 1.0 ? bessel0(kBeta * std::sqrt(1.0 - w * w)) : 0.0);
                row[k] = static_cast<float>(g);
                sum += g;
            }
            for (int k = 0; k < kTaps; k++) row[k] = static_cast<float>(row[k] / sum);
        }
    }

    double step_ = 1.0, frac_ = 0.0;                                // input samples per output frame; how far past the last one taken
    int latency_ = 0, at_ = 0, got_ = kPull;
    std::vector<float> table_;
    float hist_[2][2 * kTaps] = {};
    int16_t in_[2 * kPull] = {};
};
