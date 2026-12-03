// Copyright 2016 Emilie Gillet.
//
// Author: Emilie Gillet (emilie.o.gillet@gmail.com)
//
// Permission is hereby granted, free of charge, to any person obtaining a copy
// of this software and associated documentation files (the "Software"), to deal
// in the Software without restriction, including without limitation the rights
// to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
// copies of the Software, and to permit persons to whom the Software is
// furnished to do so, subject to the following conditions:
// 
// The above copyright notice and this permission notice shall be included in
// all copies or substantial portions of the Software.
// 
// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
// IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
// FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
// AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
// LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
// OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
// THE SOFTWARE.
// 
// See http://creativecommons.org/licenses/MIT/ for more information.
//
// -----------------------------------------------------------------------------
//
// Naive snare drum model (two modulated oscillators + filtered noise).
// Uses a few magic numbers taken from the 909 schematics:
// - Ratio between the two modes of the drum set to 1.47.
// - Funky coupling between the two modes.
// - Noise coloration filters and envelope shapes for the snare.

#ifndef PLAITS_DSP_DRUMS_SYNTHETIC_SNARE_DRUM_H_
#define PLAITS_DSP_DRUMS_SYNTHETIC_SNARE_DRUM_H_

#include <algorithm>

#include "engine/dsp/fdsp.h"
#include "engine/dsp/fdsp.h"
#include "engine/dsp/fdsp_units.h"

#include "engine/mi/plaits/dsp/dsp.h"

namespace plaits {

class SyntheticSnareDrum {
 public:
  SyntheticSnareDrum() { }
  ~SyntheticSnareDrum() { }

  void Init() {
    phase_[0] = 0.0f;
    phase_[1] = 0.0f;
    drum_amplitude_ = 0.0f;
    snare_amplitude_ = 0.0f;
    fm_ = 0.0f;
    hold_counter_ = 0;

    drum_lp_.Init();
    snare_hp_.Init();
    snare_lp_.Init();
  }

  inline float DistortedSine(float phase) {
    float triangle = (phase < 0.5f ? phase : 1.0f - phase) * 4.0f - 1.3f;
    return 2.0f * triangle * sc::fdsp::Recip(1.0f + fabsf(triangle));
  }

  void Render(
      bool trigger,
      float accent,
      float f0,
      float fm_amount,
      float decay,
      float snappy,
      float* out,
      size_t size) {
    const float decay_xt = decay * (1.0f + decay * (decay - 1.0f));
    fm_amount *= fm_amount;
    const float drum_decay = 1.0f - 1.0f / (0.015f * kSampleRate) * \
        sc::fdsp::SemitonesToRatio(
           -decay_xt * 72.0f - fm_amount * 12.0f + snappy * 7.0f);
    const float snare_decay = 1.0f - 1.0f / (0.01f * kSampleRate) * \
        sc::fdsp::SemitonesToRatio(-decay * 60.0f - snappy * 7.0f);
    const float fm_decay = 1.0f - 1.0f / (0.007f * kSampleRate);

    snappy = snappy * 1.1f - 0.05f;
    CONSTRAIN(snappy, 0.0f, 1.0f);

    const float drum_level = sc::fdsp::Sqrt(1.0f - snappy);
    const float snare_level = sc::fdsp::Sqrt(snappy);

    const float snare_f_min = std::min(10.0f * f0, 0.5f);
    const float snare_f_max = std::min(35.0f * f0, 0.5f);

    snare_hp_.set_f<sc::fdsp::FREQUENCY_FAST>(snare_f_min);
    snare_lp_.set_f_q<sc::fdsp::FREQUENCY_FAST>(snare_f_max,
        0.5f + 2.0f * snappy);
    drum_lp_.set_f<sc::fdsp::FREQUENCY_FAST>(3.0f * f0);

    if (trigger) {
      snare_amplitude_ = drum_amplitude_ = 0.3f + 0.7f * accent;
      fm_ = 1.0f;
      phase_[0] = phase_[1] = 0.0f;
      hold_counter_ = static_cast<int>((0.04f + decay * 0.03f) * kSampleRate);
    }

    // SevenSynth: struck only (no free-running mode), the state in locals, what does not move in the block worked out once.
    float p0 = phase_[0], p1 = phase_[1], drum_amplitude = drum_amplitude_, snare_amplitude = snare_amplitude_, fm = fm_;
    int hold = hold_counter_;

    // The 909 circuit has a funny kind of oscillator coupling - the signal
    // leaving Q40's collector and resetting all oscillators allow some
    // intermodulation.
    float reset_noise_amount = (0.125f - f0) * 8.0f;
    CONSTRAIN(reset_noise_amount, 0.0f, 1.0f);
    reset_noise_amount *= reset_noise_amount;
    reset_noise_amount *= fm_amount;
    const bool coupled = reset_noise_amount > 0.1f;
    const float reset_depth = reset_noise_amount * 0.025f, fm_depth = 4.0f * fm_amount;

    while (size--) {
      // Compute all D envelopes.
      // The envelope for the drum has a very long tail.
      // The envelope for the snare has a "hold" stage which lasts between
      // 40 and 70 ms
      if (drum_amplitude > 0.03f || !(size & 1)) drum_amplitude *= drum_decay;
      if (hold) {
        --hold;
      } else {
        snare_amplitude *= snare_decay;
      }
      fm *= fm_decay;

      const float f = f0 * (1.0f + fm_depth * fm);
      if (coupled) {
        const float end = 1.0f + ((p0 > 0.5f ? -1.0f : 1.0f) + (p1 > 0.5f ? -1.0f : 1.0f)) * reset_depth;
        p0 += f;
        p1 += f * 1.47f;
        if (p0 >= end) p0 = 1.0f - p0;
        if (p1 >= end) p1 = 1.0f - p1;
      } else {
        p0 += f;
        p1 += f * 1.47f;
        if (p0 >= 1.0f) p0 -= 1.0f;
        if (p1 >= 1.0f) p1 -= 1.0f;
      }

      float drum = (DistortedSine(p0) * 0.60f + DistortedSine(p1) * 0.25f - 0.1f) * drum_amplitude * drum_level;
      drum = drum_lp_.Process<sc::fdsp::FILTER_MODE_LOW_PASS>(drum);

      const float noise = sc::fdsp::Random::GetFloat();
      float snare = snare_lp_.Process<sc::fdsp::FILTER_MODE_LOW_PASS>(noise);
      snare = snare_hp_.Process<sc::fdsp::FILTER_MODE_HIGH_PASS>(snare);
      snare = (snare + 0.1f) * (snare_amplitude + fm) * snare_level;

      *out++ = snare + drum;  // It's a snare, it's a drum, it's a snare drum.
    }

    phase_[0] = p0;
    phase_[1] = p1;
    drum_amplitude_ = drum_amplitude;
    snare_amplitude_ = snare_amplitude;
    fm_ = fm;
    hold_counter_ = hold;
  }

 private:
  float phase_[2];
  float drum_amplitude_;
  float snare_amplitude_;
  float fm_;
  int hold_counter_;

  sc::fdsp::OnePole drum_lp_;
  sc::fdsp::OnePole snare_hp_;
  sc::fdsp::Svf snare_lp_;

  DISALLOW_COPY_AND_ASSIGN(SyntheticSnareDrum);
};

}  // namespace plaits

#endif  // PLAITS_DSP_DRUMS_SYNTHETIC_SNARE_DRUM_H_
