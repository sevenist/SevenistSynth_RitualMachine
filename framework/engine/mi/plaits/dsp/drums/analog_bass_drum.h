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
// 808 bass drum model, revisited.

#ifndef PLAITS_DSP_DRUMS_ANALOG_BASS_DRUM_H_
#define PLAITS_DSP_DRUMS_ANALOG_BASS_DRUM_H_

#include <algorithm>

#include "engine/dsp/fdsp.h"
#include "engine/dsp/fdsp_filter.h"
#include "engine/dsp/fdsp.h"
#include "engine/dsp/fdsp_units.h"

#include "engine/mi/plaits/dsp/dsp.h"

namespace plaits {

class AnalogBassDrum {
 public:
  AnalogBassDrum() { }
  ~AnalogBassDrum() { }

  void Init() {
    pulse_remaining_samples_ = 0;
    fm_pulse_remaining_samples_ = 0;
    pulse_ = 0.0f;
    pulse_height_ = 0.0f;
    pulse_lp_ = 0.0f;
    fm_pulse_lp_ = 0.0f;
    retrig_pulse_ = 0.0f;
    lp_out_ = 0.0f;
    tone_lp_ = 0.0f;
    state_1_ = state_2_ = 0.0f;
  }

  inline float Diode(float x) {
    if (x >= 0.0f) {
      return x;
    } else {
      x *= 2.0f;
      return 0.7f * x * sc::fdsp::Recip(1.0f - x);
    }
  }

  void Render(
      bool trigger,
      float accent,
      float f0,
      float tone,
      float decay,
      float attack_fm_amount,
      float self_fm_amount,
      float* out,
      size_t size) {
    const int kTriggerPulseDuration = 1.0e-3f * kSampleRate;
    const int kFMPulseDuration = 6.0e-3f * kSampleRate;
    const float kPulseDecayTime = 0.2e-3f * kSampleRate;
    const float kPulseFilterTime = 0.1e-3f * kSampleRate;
    const float kRetrigPulseDuration = 0.05f * kSampleRate;

    const float scale = 0.001f * sc::fdsp::Recip(f0);
    const float q = 1500.0f * sc::fdsp::SemitonesToRatio(decay * 80.0f);
    const float tone_f = std::min(
        4.0f * f0 * sc::fdsp::SemitonesToRatio(tone * 108.0f),
        1.0f);
    const float exciter_leak = 0.08f * (tone + 0.25f);


    if (trigger) {
      pulse_remaining_samples_ = kTriggerPulseDuration;
      fm_pulse_remaining_samples_ = kFMPulseDuration;
      pulse_height_ = 3.0f + 7.0f * accent;
      lp_out_ = 0.0f;
    }

    // SevenSynth: upstream's circuit, struck only (no free-running mode: MiOsc always has a gate), the state in locals, the divisions by the
    // fast reciprocal (two a sample for the resonator, which the output itself detunes, one or two for the diodes).
    using namespace sc::fdsp;
    float pulse_state = pulse_, pulse_lp = pulse_lp_, fm_pulse_lp = fm_pulse_lp_, retrig_pulse = retrig_pulse_;
    float lp_out = lp_out_, tone_lp = tone_lp_, s1 = state_1_, s2 = state_2_;
    int pulse_left = pulse_remaining_samples_, fm_left = fm_pulse_remaining_samples_;
    const float attack_amount = 1.7f * attack_fm_amount, self_amount = 0.08f * self_fm_amount;
    const float kPi = 3.14159265358979f, kDirty = 3.736e-01f * 31.0062766802998f;       // OnePole::tan<FREQUENCY_DIRTY>

    for (size_t i = 0; i < size; ++i) {
      // Q39 / Q40
      if (pulse_left) {
        --pulse_left;
        pulse_state = pulse_left ? pulse_height_ : pulse_height_ - 1.0f;
      } else {
        pulse_state *= 1.0f - 1.0f / kPulseDecayTime;
      }
      // C40 / R163 / R162 / D83
      ONE_POLE(pulse_lp, pulse_state, 1.0f / kPulseFilterTime);
      const float pulse = Diode((pulse_state - pulse_lp) + pulse_state * 0.044f);

      // Q41 / Q42
      float fm_pulse = 0.0f;
      if (fm_left) {
        --fm_left;
        fm_pulse = 1.0f;
        // C39 / C52
        retrig_pulse = fm_left ? 0.0f : -0.8f;
      } else {
        // C39 / R161
        retrig_pulse *= 1.0f - 1.0f / kRetrigPulseDuration;
      }
      ONE_POLE(fm_pulse_lp, fm_pulse, 1.0f / kPulseFilterTime);

      // Q43 and R170 leakage
      const float punch = 0.7f + Diode(10.0f * lp_out - 1.0f);

      // Q43 / R165
      float f = f0 * (1.0f + fm_pulse_lp * attack_amount + punch * self_amount);
      CONSTRAIN(f, 0.0f, 0.4f);

      const float g = f * (kPi + kDirty * f * f);
      const float r = Recip(1.0f + q * f);
      const float hp = ((pulse - retrig_pulse * 0.2f) * scale - (r + g) * s1 - s2) * Recip(1.0f + (r + g) * g);
      const float ghp = g * hp;
      const float bp = ghp + s1;
      s1 = ghp + bp;
      const float gbp = g * bp;
      lp_out = gbp + s2;
      s2 = gbp + lp_out;

      ONE_POLE(tone_lp, pulse * exciter_leak + bp, tone_f);
      out[i] = tone_lp;
    }

    pulse_ = pulse_state;
    pulse_lp_ = pulse_lp;
    fm_pulse_lp_ = fm_pulse_lp;
    retrig_pulse_ = retrig_pulse;
    lp_out_ = lp_out;
    tone_lp_ = tone_lp;
    state_1_ = s1;
    state_2_ = s2;
    pulse_remaining_samples_ = pulse_left;
    fm_pulse_remaining_samples_ = fm_left;
  }

 private:
  int pulse_remaining_samples_;
  int fm_pulse_remaining_samples_;
  float pulse_;
  float pulse_height_;
  float pulse_lp_;
  float fm_pulse_lp_;
  float retrig_pulse_;
  float lp_out_;
  float tone_lp_;
  float state_1_, state_2_;       // the resonator

  DISALLOW_COPY_AND_ASSIGN(AnalogBassDrum);
};

}  // namespace plaits

#endif  // PLAITS_DSP_DRUMS_ANALOG_BASS_DRUM_H_
