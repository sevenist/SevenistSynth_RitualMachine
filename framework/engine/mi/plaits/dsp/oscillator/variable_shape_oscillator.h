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
// Continuously variable waveform: triangle > saw > square. Both square and
// triangle have variable slope / pulse-width. Additionally, the phase resets
// can be locked to a master frequency.
//
// A template parameter allows the generation of a master + slave signal,
// which can be used as the phase for phase distortion or modulation synthesis.

#ifndef PLAITS_DSP_OSCILLATOR_VARIABLE_SHAPE_OSCILLATOR_H_
#define PLAITS_DSP_OSCILLATOR_VARIABLE_SHAPE_OSCILLATOR_H_

#include "engine/dsp/fdsp.h"
#include "engine/dsp/fdsp.h"
#include "engine/dsp/fdsp.h"

#include "engine/mi/plaits/dsp/oscillator/oscillator.h"

#include <algorithm>

namespace plaits {

// SevenSynth: rewritten for the waves the engines here use, each a compile-time shape (upstream's waveshape 0 .. 1 goes triangle, saw,
// square): only its own terms are computed, the slopes once when the pulse width is still, a sample with no edge and no reset in it (nearly
// all) by a short way. The sound is upstream's to float rounding, but for the first 16 samples of a note (no glide from a triangle).
enum VariableShape {
  SHAPE_TRIANGLE,           // waveshape 0
  SHAPE_SAW_SQUARE,         // 0.5 (a saw) .. 1 (a square): square_amount 0 .. 1
  SHAPE_SQUARE              // 1
};

class VariableShapeOscillator {
 public:
  VariableShapeOscillator() { }
  ~VariableShapeOscillator() { }

  void Init() {
    master_phase_ = 0.0f;
    slave_phase_ = 0.0f;
    next_sample_ = 0.0f;
    previous_pw_ = 0.5f;
    high_ = false;

    master_frequency_ = 0.0f;
    slave_frequency_ = 0.01f;
    pw_ = 0.5f;
    square_amount_ = 0.0f;
    phase_modulation_ = 0.0f;
  }

  // enable_sync: the phase is reset by a master oscillator. output_phase: the master's phase, modulated by the wave (phase distortion).
  template<VariableShape shape, bool enable_sync, bool output_phase>
  inline __attribute__((always_inline)) void Render(
      float master_frequency,
      float frequency,
      float pw,
      float square_amount,
      float phase_modulation_amount,
      float* out,
      size_t size) {
    using namespace sc::fdsp;
    if (master_frequency >= kMaxFrequency) {
      master_frequency = kMaxFrequency;
    }
    if (frequency >= kMaxFrequency) {
      frequency = kMaxFrequency;
    }

    if (frequency >= 0.25f) {
      pw = 0.5f;
    } else {
      CONSTRAIN(pw, frequency * 2.0f, 1.0f - 2.0f * frequency);
    }

    Line master_fm(&master_frequency_, master_frequency, size);
    Line fm(&slave_frequency_, frequency, size);
    Line pwm(&pw_, pw, size);
    Line square(&square_amount_, square_amount, size);
    Line phase_modulation(&phase_modulation_, phase_modulation_amount, size);

    float next_sample = next_sample_;
    float master_phase = master_phase_;
    float slave_phase = slave_phase_;
    float previous_pw = previous_pw_;
    bool high = high_;
    const bool pw_moves = pwm.moves();
    float slope_up = 0.0f, slope_down = 0.0f, asymmetry = 0.0f;
    pw = pwm.value;
    if (shape == SHAPE_TRIANGLE) {
      slope_up = Recip(pw);
      slope_down = Recip(1.0f - pw);
    }
    if (output_phase) asymmetry = fabsf(pw - 0.5f) * 2.0f;
    float amount = square.value;

    for (size_t i = 0; i < size; ++i) {
      const float master_f = master_fm.Next();
      const float slave_f = fm.Next();
      if (pw_moves) {
        pw = pwm.Next();
        if (shape == SHAPE_TRIANGLE) {
          slope_up = Recip(pw);
          slope_down = Recip(1.0f - pw);
        }
        if (output_phase) asymmetry = fabsf(pw - 0.5f) * 2.0f;
      }
      if (shape == SHAPE_SAW_SQUARE) amount = square.Next();

      float this_sample = next_sample;
      const float slave_start = slave_phase;
      slave_phase += slave_f;
      if (enable_sync) master_phase += master_f;
      if ((!enable_sync || master_phase < 1.0f) && slave_phase < (high ? 1.0f : pw)) {
        next_sample = Naive<shape>(slave_phase, pw, slope_up, slope_down, amount);
      } else {
        bool reset = false;
        bool transition_during_reset = false;
        float reset_time = 0.0f;
        next_sample = 0.0f;
        if (enable_sync && master_phase >= 1.0f) {
          master_phase -= 1.0f;
          reset_time = master_phase * Recip(master_f);
          float slave_phase_at_reset = slave_start + (1.0f - reset_time) * slave_f;
          reset = true;
          if (slave_phase_at_reset >= 1.0f) {
            slave_phase_at_reset -= 1.0f;
            transition_during_reset = true;
          }
          if (!high && slave_phase_at_reset >= pw) {
            transition_during_reset = true;
          }
          const float value = Naive<shape>(slave_phase_at_reset, pw, slope_up, slope_down, amount);
          this_sample -= value * ThisBlepSample(reset_time);
          next_sample -= value * NextBlepSample(reset_time);
        }
        while (transition_during_reset || !reset) {
          if (!high) {
            if (slave_phase < pw) {
              break;
            }
            const float t = (slave_phase - pw) * Recip(previous_pw - pw + slave_f);
            if (shape == SHAPE_TRIANGLE) {
              const float triangle_step = (slope_up + slope_down) * slave_f;
              this_sample -= triangle_step * ThisIntegratedBlepSample(t);
              next_sample -= triangle_step * NextIntegratedBlepSample(t);
            } else {
              const float step = shape == SHAPE_SQUARE ? 1.0f : amount;
              this_sample += step * ThisBlepSample(t);
              next_sample += step * NextBlepSample(t);
            }
            high = true;
          }

          if (high) {
            if (slave_phase < 1.0f) {
              break;
            }
            slave_phase -= 1.0f;
            const float t = slave_phase * Recip(slave_f);
            if (shape == SHAPE_TRIANGLE) {
              const float triangle_step = (slope_up + slope_down) * slave_f;
              this_sample += triangle_step * ThisIntegratedBlepSample(t);
              next_sample += triangle_step * NextIntegratedBlepSample(t);
            } else {
              this_sample -= ThisBlepSample(t);
              next_sample -= NextBlepSample(t);
            }
            high = false;
          }
        }
        if (enable_sync && reset) {
          slave_phase = reset_time * slave_f;
          high = false;
        }
        next_sample += Naive<shape>(slave_phase, pw, slope_up, slope_down, amount);
      }
      previous_pw = pw;

      if (output_phase) {
        // A trick to prevent discontinuities when the phase wraps around.
        const float w = 4.0f * (1.0f - master_phase) * master_phase;
        this_sample *= w * (2.0f - w);
        // Apply some asymmetry on the main phasor too.
        const float p2 = master_phase * master_phase;
        const float phasor = master_phase + (p2 * p2 - master_phase) * asymmetry;
        out[i] = phasor + phase_modulation.Next() * this_sample;
      } else {
        out[i] = 2.0f * this_sample - 1.0f;
      }
    }

    next_sample_ = next_sample;
    master_phase_ = master_phase;
    slave_phase_ = slave_phase;
    previous_pw_ = previous_pw;
    high_ = high;
  }

 private:
  template<VariableShape shape>
  static inline __attribute__((always_inline)) float Naive(
      float phase, float pw, float slope_up, float slope_down, float square_amount) {
    const bool low = phase < pw;
    if (shape == SHAPE_SQUARE) return low ? 0.0f : 1.0f;
    if (shape == SHAPE_TRIANGLE) return low ? phase * slope_up : 1.0f - (phase - pw) * slope_down;
    return phase + ((low ? 0.0f : 1.0f) - phase) * square_amount;
  }

  // Oscillator state.
  float master_phase_;
  float slave_phase_;
  float next_sample_;
  float previous_pw_;
  bool high_;

  // For interpolation of parameters.
  float master_frequency_;
  float slave_frequency_;
  float pw_;
  float square_amount_;
  float phase_modulation_;

  DISALLOW_COPY_AND_ASSIGN(VariableShapeOscillator);
};

}  // namespace plaits

#endif  // PLAITS_DSP_OSCILLATOR_VARIABLE_SHAPE_OSCILLATOR_H_
