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
// 808 snare drum model, revisited.

#ifndef PLAITS_DSP_DRUMS_ANALOG_SNARE_DRUM_H_
#define PLAITS_DSP_DRUMS_ANALOG_SNARE_DRUM_H_

#include <algorithm>

#include "engine/dsp/fdsp.h"
#include "engine/dsp/fdsp_filter.h"
#include "engine/dsp/fdsp.h"
#include "engine/dsp/fdsp_units.h"
#include "engine/dsp/fdsp_random.h"

#include "engine/mi/plaits/dsp/dsp.h"

namespace plaits {

class AnalogSnareDrum {
 public:
  AnalogSnareDrum() { }
  ~AnalogSnareDrum() { }

  static const int kNumModes = 5;

  void Init() {
    pulse_remaining_samples_ = 0;
    pulse_ = 0.0f;
    pulse_height_ = 0.0f;
    pulse_lp_ = 0.0f;
    noise_envelope_ = 0.0f;
    for (int i = 0; i < kNumModes; ++i) {
      state_1_[i] = state_2_[i] = 0.0f;
    }
    noise_filter_.Init();
  }

  void Render(
      bool trigger,
      float accent,
      float f0,
      float tone,
      float decay,
      float snappy,
      float* out,
      size_t size) {
    const float decay_xt = decay * (1.0f + decay * (decay - 1.0f));
    const int kTriggerPulseDuration = 1.0e-3f * kSampleRate;
    const float kPulseDecayTime = 0.1e-3f * kSampleRate;
    const float q = 2000.0f * sc::fdsp::SemitonesToRatio(decay_xt * 84.0f);
    const float noise_envelope_decay = 1.0f - 0.0017f * \
        sc::fdsp::SemitonesToRatio(-decay * (50.0f + snappy * 10.0f));
    const float exciter_leak = snappy * (2.0f - snappy) * 0.1f;

    snappy = snappy * 1.1f - 0.05f;
    CONSTRAIN(snappy, 0.0f, 1.0f);

    if (trigger) {
      pulse_remaining_samples_ = kTriggerPulseDuration;
      pulse_height_ = 3.0f + 7.0f * accent;
      noise_envelope_ = 2.0f;
    }

    static const float kModeFrequencies[kNumModes] = {
        1.00f,
        2.00f,
        3.18f,
        4.16f,
        5.62f};

    float gain[kNumModes];

    if (tone < 0.666667f) {
      // 808-style (2 modes)
      tone *= 1.5f;
      gain[0] = 1.5f + (1.0f - tone) * (1.0f - tone) * 4.5f;
      gain[1] = 2.0f * tone + 0.15f;
      std::fill(&gain[2], &gain[kNumModes], 0.0f);
    } else {
      // What the 808 could have been if there were extra modes!
      tone = (tone - 0.666667f) * 3.0f;
      gain[0] = 1.5f - tone * 0.5f;
      gain[1] = 2.15f - tone * 0.7f;
      for (int i = 2; i < kNumModes; ++i) {
        gain[i] = tone;
        tone *= tone;
      }
    }

    float f_noise = f0 * 16.0f;
    CONSTRAIN(f_noise, 0.0f, 0.499f);
    noise_filter_.set_f_q<sc::fdsp::FREQUENCY_FAST>(
        f_noise, 1.0f + f_noise * 1.5f);


    // SevenSynth: struck only (no free-running mode). One mode after the other over the block, each with its coefficients in registers, and
    // only those that are heard: up to a tone of 2 / 3 the first two of the five (a mode not heard does not ring either).
    using namespace sc::fdsp;
    float pulse_block[kMaxBlockSize], click_block[kMaxBlockSize], shell[kMaxBlockSize];
    float pulse = pulse_, pulse_lp = pulse_lp_;
    for (size_t i = 0; i < size; ++i) {
      // Q45 / Q46
      if (pulse_remaining_samples_) {
        --pulse_remaining_samples_;
        pulse = pulse_remaining_samples_ ? pulse_height_ : pulse_height_ - 1.0f;
      } else {
        pulse *= 1.0f - 1.0f / kPulseDecayTime;
      }
      // R189 / C57 / R190 + C58 / C59 / R197 / R196 / IC14
      ONE_POLE(pulse_lp, pulse, 0.75f);
      pulse_block[i] = 0.026f * pulse;
      click_block[i] = (pulse - pulse_lp) + 0.006f * pulse;
      shell[i] = 0.0f;
    }
    pulse_ = pulse;
    pulse_lp_ = pulse_lp;

    for (int m = 0; m < kNumModes; ++m) {
      if (gain[m] == 0.0f) {
        state_1_[m] = state_2_[m] = 0.0f;
        continue;
      }
      const float f = std::min(f0 * kModeFrequencies[m], 0.499f);
      const float g = OnePole::tan<FREQUENCY_FAST>(f);
      const float rg = Recip(1.0f + f * (m == 0 ? q : q * 0.25f)) + g;
      const float h = Recip(1.0f + rg * g);
      const float level = gain[m], leak = exciter_leak;
      const float* in = m == 0 ? click_block : pulse_block;
      float s1 = state_1_[m], s2 = state_2_[m];
      for (size_t i = 0; i < size; ++i) {
        const float x = in[i];
        const float ghp = g * ((x - rg * s1 - s2) * h);
        const float bp = ghp + s1;
        s1 = ghp + bp;
        s2 += 2.0f * g * bp;
        shell[i] += level * (bp + x * leak);
      }
      state_1_[m] = s1;
      state_2_[m] = s2;
    }

    const float noise_level = snappy * 2.0f, shell_level = 1.0f - snappy;
    float noise_envelope = noise_envelope_;
    for (size_t i = 0; i < size; ++i) {
      // C56 / R194 / Q48 / C54 / R188 / D54
      float noise = 2.0f * Random::GetFloat() - 1.0f;
      if (noise < 0.0f) noise = 0.0f;
      noise_envelope *= noise_envelope_decay;
      noise *= noise_envelope * noise_level;

      // C66 / R201 / C67 / R202 / R203 / Q49
      noise = noise_filter_.Process<FILTER_MODE_BAND_PASS>(noise);

      // IC13
      out[i] = noise + SoftClip(shell[i]) * shell_level;
    }
    noise_envelope_ = noise_envelope;
  }

 private:
  int pulse_remaining_samples_;
  float pulse_;
  float pulse_height_;
  float pulse_lp_;
  float noise_envelope_;
  float state_1_[kNumModes];      // the resonators
  float state_2_[kNumModes];
  sc::fdsp::Svf noise_filter_;

  DISALLOW_COPY_AND_ASSIGN(AnalogSnareDrum);
};

}  // namespace plaits

#endif  // PLAITS_DSP_DRUMS_ANALOG_SNARE_DRUM_H_
