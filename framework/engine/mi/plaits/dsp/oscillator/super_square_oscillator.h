// Copyright 2021 Emilie Gillet.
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
// Two hard-sync'ed square waves with a meta-parameter, also faking PWM.
// Based on VariableShapeOscillator, with hard-coded pulse width (0.5),
// waveshape (only square), and sync enabled by default.

#ifndef PLAITS_DSP_OSCILLATOR_SUPERSQUARE_OSCILLATOR_H_
#define PLAITS_DSP_OSCILLATOR_SUPERSQUARE_OSCILLATOR_H_

#include "engine/dsp/fdsp.h"
#include "engine/dsp/fdsp.h"
#include "engine/dsp/fdsp.h"

#include <algorithm>

namespace plaits {

class SuperSquareOscillator {
 public:
  SuperSquareOscillator() { }
  ~SuperSquareOscillator() { }

  void Init() {
    master_phase_ = 0.0f;
    slave_phase_ = 0.0f;
    next_sample_ = 0.0f;
    high_ = false;
  
    master_frequency_ = 0.0f;
    slave_frequency_ = 0.01f;
  }
  
  void Render(
      float frequency,
      float shape,
      float* out,
      size_t size) {
    float master_frequency = frequency;
    frequency *= shape < 0.5f
        ? (0.51f + 0.98f * shape)
        : 1.0f + 16.0f * (shape - 0.5f) * (shape - 0.5f);

    if (master_frequency >= kMaxFrequency) {
      master_frequency = kMaxFrequency;
    }
    
    if (frequency >= kMaxFrequency) {
      frequency = kMaxFrequency;
    }
    
    sc::fdsp::ParameterInterpolator master_fm(
        &master_frequency_, master_frequency, size);
    sc::fdsp::ParameterInterpolator fm(&slave_frequency_, frequency, size);

    float next_sample = next_sample_;
    
    while (size--) {
      bool reset = false;
      bool transition_during_reset = false;
      float reset_time = 0.0f;

      float this_sample = next_sample;
      next_sample = 0.0f;
    
      const float master_frequency = master_fm.Next();
      const float slave_frequency = fm.Next();

      master_phase_ += master_frequency;
      if (master_phase_ >= 1.0f) {
        master_phase_ -= 1.0f;
        reset_time = master_phase_ / master_frequency;
      
        float slave_phase_at_reset = slave_phase_ + \
            (1.0f - reset_time) * slave_frequency;
        reset = true;
        if (slave_phase_at_reset >= 1.0f) {
          slave_phase_at_reset -= 1.0f;
          transition_during_reset = true;
        }
        if (!high_ && slave_phase_at_reset >= 0.5f) {
          transition_during_reset = true;
        }
        float value = slave_phase_at_reset < 0.5f ? 0.0f : 1.0f;
        this_sample -= value * sc::fdsp::ThisBlepSample(reset_time);
        next_sample -= value * sc::fdsp::NextBlepSample(reset_time);
      }
      
      slave_phase_ += slave_frequency;
      while (transition_during_reset || !reset) {
        if (!high_) {
          if (slave_phase_ < 0.5f) {
            break;
          }
          float t = (slave_phase_ - 0.5f) / slave_frequency;
          this_sample += sc::fdsp::ThisBlepSample(t);
          next_sample += sc::fdsp::NextBlepSample(t);
          high_ = true;
        }
      
        if (high_) {
          if (slave_phase_ < 1.0f) {
            break;
          }
          slave_phase_ -= 1.0f;
          float t = slave_phase_ / slave_frequency;
          this_sample -= sc::fdsp::ThisBlepSample(t);
          next_sample -= sc::fdsp::NextBlepSample(t);
          high_ = false;
        }
      }
    
      if (reset) {
        slave_phase_ = reset_time * slave_frequency;
        high_ = false;
      }
    
      next_sample += slave_phase_ < 0.5f ? 0.0f : 1.0f;
      *out++ = 2.0f * this_sample - 1.0f;
    }
    
    next_sample_ = next_sample;
  }

 public:
  // SevenSynth: Render, times `gain`, added to `out` (the same samples but for the last bit of the frequencies): the state in locals, the frequencies' lines without a
  // division when they are still, and a short way through the samples with no edge and no reset in them (nearly all).
  inline __attribute__((always_inline)) void RenderAdd(float frequency, float shape, float gain, float* out, size_t size) {
    float master_target, slave_target;
    Targets(frequency, shape, &master_target, &slave_target);

    float master_frequency = master_frequency_, slave_frequency = slave_frequency_;
    const float master_step = master_target == master_frequency ? 0.0f : (master_target - master_frequency) / static_cast<float>(size);
    const float slave_step = slave_target == slave_frequency ? 0.0f : (slave_target - slave_frequency) / static_cast<float>(size);
    float master_phase = master_phase_, slave_phase = slave_phase_, next_sample = next_sample_;
    bool high = high_;
    float edge = high ? 1.0f : 0.5f;                        // the slave phase of its next edge

    const bool still = master_step == 0.0f && slave_step == 0.0f;
    for (size_t i = 0; i < size; ++i) {
      if (still) {                                          // from here to the next edge or reset: the square is a constant
        float value = (2.0f * next_sample - 1.0f) * gain;
        const float constant = high ? gain : -gain;
        const size_t from = i;
        for (; i < size; ++i) {
          const float m = master_phase + master_frequency, s = slave_phase + slave_frequency;
          if (!(m < 1.0f) || !(s < edge)) break;
          master_phase = m;
          slave_phase = s;
          out[i] += value;
          value = constant;
        }
        if (i != from) next_sample = high ? 1.0f : 0.0f;
        if (i == size) break;
      }
      master_frequency += master_step;
      slave_frequency += slave_step;
      const float slave_start = slave_phase;
      master_phase += master_frequency;
      slave_phase += slave_frequency;
      float this_sample = next_sample;
      if (master_phase < 1.0f && slave_phase < edge) {      // no reset, no edge
        next_sample = high ? 1.0f : 0.0f;
      } else {
        next_sample = 0.0f;
        bool reset = false;
        bool transition_during_reset = false;
        float reset_time = 0.0f;
        if (master_phase >= 1.0f) {
          master_phase -= 1.0f;
          reset_time = master_phase / master_frequency;
          float slave_phase_at_reset = slave_start + (1.0f - reset_time) * slave_frequency;
          reset = true;
          if (slave_phase_at_reset >= 1.0f) {
            slave_phase_at_reset -= 1.0f;
            transition_during_reset = true;
          }
          if (!high && slave_phase_at_reset >= 0.5f) transition_during_reset = true;
          const float value = slave_phase_at_reset < 0.5f ? 0.0f : 1.0f;
          this_sample -= value * sc::fdsp::ThisBlepSample(reset_time);
          next_sample -= value * sc::fdsp::NextBlepSample(reset_time);
        }
        while (transition_during_reset || !reset) {
          if (!high) {
            if (slave_phase < 0.5f) break;
            const float t = (slave_phase - 0.5f) / slave_frequency;
            this_sample += sc::fdsp::ThisBlepSample(t);
            next_sample += sc::fdsp::NextBlepSample(t);
            high = true;
          }
          if (high) {
            if (slave_phase < 1.0f) break;
            slave_phase -= 1.0f;
            const float t = slave_phase / slave_frequency;
            this_sample -= sc::fdsp::ThisBlepSample(t);
            next_sample -= sc::fdsp::NextBlepSample(t);
            high = false;
          }
        }
        if (reset) {
          slave_phase = reset_time * slave_frequency;
          high = false;
        }
        next_sample += slave_phase < 0.5f ? 0.0f : 1.0f;
        edge = high ? 1.0f : 0.5f;
      }
      out[i] += (2.0f * this_sample - 1.0f) * gain;
    }

    master_frequency_ = master_target;                      // (the lines' ends, not their rounded sums: a held note is then still)
    slave_frequency_ = slave_target;
    master_phase_ = master_phase;
    slave_phase_ = slave_phase;
    next_sample_ = next_sample;
    high_ = high;
  }

  // A voice that is not heard: `size` samples go by, nothing is rendered, so that it comes back in step with the others.
  inline __attribute__((always_inline)) void Skip(float frequency, float shape, size_t size) {
    float master_target, slave_target;
    Targets(frequency, shape, &master_target, &slave_target);
    const float n = static_cast<float>(size);
    const float cycles = master_phase_ + 0.5f * (n + 1.0f) * (master_target - master_frequency_) + n * master_frequency_;   // (along its line)
    master_frequency_ = master_target;
    slave_frequency_ = slave_target;
    master_phase_ = cycles - static_cast<float>(static_cast<int>(cycles));
    if (cycles >= 1.0f) slave_phase_ = master_phase_ * slave_target / master_target;      // (since its last reset)
    else slave_phase_ += n * slave_target;
    slave_phase_ -= static_cast<float>(static_cast<int>(slave_phase_));
    high_ = slave_phase_ >= 0.5f;
    next_sample_ = high_ ? 1.0f : 0.0f;
  }

 private:
  static inline void Targets(float frequency, float shape, float* master, float* slave) {
    const float s = frequency * (shape < 0.5f
        ? (0.51f + 0.98f * shape)
        : 1.0f + 16.0f * (shape - 0.5f) * (shape - 0.5f));
    *master = frequency >= kMaxFrequency ? kMaxFrequency : frequency;
    *slave = s >= kMaxFrequency ? kMaxFrequency : s;
  }

  // Oscillator state.
  float master_phase_;
  float slave_phase_;
  float next_sample_;
  bool high_;

  // For interpolation of parameters.
  float master_frequency_;
  float slave_frequency_;

  DISALLOW_COPY_AND_ASSIGN(SuperSquareOscillator);
};
  
}  // namespace plaits

#endif  // PLAITS_DSP_OSCILLATOR_SUPERSQUARE_OSCILLATOR_H_
