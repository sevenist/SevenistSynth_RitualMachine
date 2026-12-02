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
// Saw with variable slope or notch

#ifndef PLAITS_DSP_OSCILLATOR_VARIABLE_SAW_OSCILLATOR_H_
#define PLAITS_DSP_OSCILLATOR_VARIABLE_SAW_OSCILLATOR_H_

#include "engine/dsp/fdsp.h"
#include "engine/dsp/fdsp.h"
#include "engine/dsp/fdsp.h"

#include <algorithm>

#include "engine/mi/plaits/dsp/oscillator/oscillator.h"

namespace plaits {

const float kVariableSawNotchDepth = 0.2f;

class VariableSawOscillator {
 public:
  VariableSawOscillator() { }
  ~VariableSawOscillator() { }

  void Init() {
    phase_ = 0.0f;
    next_sample_ = 0.0f;
    previous_pw_ = 0.5f;
    high_ = false;
  
    frequency_ = 0.01f;
    pw_ = 0.5f;
    waveshape_ = 0.0f;
  }
  
  inline __attribute__((always_inline)) void Render(
      float frequency,
      float pw,
      float waveshape,
      float* out,
      size_t size) {
    if (frequency >= kMaxFrequency) {
      frequency = kMaxFrequency;
    }
    
    if (frequency >= 0.25f) {
      pw = 0.5f;
    } else {
      CONSTRAIN(pw, frequency * 2.0f, 1.0f - 2.0f * frequency);
    }

    // SevenSynth: the slopes once when the width is still, the state in locals, a sample without an edge by a short way
    using namespace sc::fdsp;
    Line fm(&frequency_, frequency, size);
    Line pwm(&pw_, pw, size);
    Line waveshape_modulation(&waveshape_, waveshape, size);

    float next_sample = next_sample_;
    float phase = phase_;
    float previous_pw = previous_pw_;
    bool high = high_;
    const bool moves = pwm.moves() || waveshape_modulation.moves();
    pw = pwm.value;
    float triangle_amount = waveshape_modulation.value;
    float notch_amount = 1.0f - triangle_amount;
    float slope_up = Recip(pw);
    float slope_down = Recip(1.0f - pw);
    const float kScale = 1.0f / (1.0f + kVariableSawNotchDepth);

    for (size_t i = 0; i < size; ++i) {
      const float f = fm.Next();
      if (moves) {
        pw = pwm.Next();
        triangle_amount = waveshape_modulation.Next();
        notch_amount = 1.0f - triangle_amount;
        slope_up = Recip(pw);
        slope_down = Recip(1.0f - pw);
      }
      float this_sample = next_sample;
      phase += f;
      if (phase < (high ? 1.0f : pw)) {
        next_sample = ComputeNaiveSample(phase, pw, slope_up, slope_down, triangle_amount, notch_amount);
      } else {
        const float triangle_step = (slope_up + slope_down) * f * triangle_amount;
        next_sample = 0.0f;
        if (!high) {
          const float notch = (kVariableSawNotchDepth + 1.0f - pw) * notch_amount;
          const float t = (phase - pw) * Recip(previous_pw - pw + f);
          this_sample += notch * ThisBlepSample(t);
          next_sample += notch * NextBlepSample(t);
          this_sample -= triangle_step * ThisIntegratedBlepSample(t);
          next_sample -= triangle_step * NextIntegratedBlepSample(t);
          high = true;
        } else {
          phase -= 1.0f;
          const float notch = (kVariableSawNotchDepth + 1.0f) * notch_amount;
          const float t = phase * Recip(f);
          this_sample -= notch * ThisBlepSample(t);
          next_sample -= notch * NextBlepSample(t);
          this_sample += triangle_step * ThisIntegratedBlepSample(t);
          next_sample += triangle_step * NextIntegratedBlepSample(t);
          high = false;
        }
        next_sample += ComputeNaiveSample(phase, pw, slope_up, slope_down, triangle_amount, notch_amount);
      }
      previous_pw = pw;
      out[i] = (2.0f * this_sample - 1.0f) * kScale;
    }

    next_sample_ = next_sample;
    phase_ = phase;
    previous_pw_ = previous_pw;
    high_ = high;
  }

 private:
  inline float ComputeNaiveSample(
      float phase,
      float pw,
      float slope_up,
      float slope_down,
      float triangle_amount,
      float notch_amount) const {
    float notch_saw = phase < pw ? phase : 1.0f + kVariableSawNotchDepth;
    float triangle = phase < pw
        ? phase * slope_up
        : 1.0f - (phase - pw) * slope_down;
    return notch_saw * notch_amount + triangle * triangle_amount;
  }

  // Oscillator state.
  float phase_;
  float next_sample_;
  float previous_pw_;
  bool high_;

  // For interpolation of parameters.
  float frequency_;
  float pw_;
  float waveshape_;

  DISALLOW_COPY_AND_ASSIGN(VariableSawOscillator);
};
  
}  // namespace plaits

#endif  // PLAITS_DSP_OSCILLATOR_VARIABLE_SAW_OSCILLATOR_H_
