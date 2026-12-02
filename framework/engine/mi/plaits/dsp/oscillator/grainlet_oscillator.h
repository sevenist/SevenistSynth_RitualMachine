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
// A phase-distortd single cycle sine * another continuously running sine,
// the whole thing synced to a main oscillator.

#ifndef PLAITS_DSP_OSCILLATOR_GRAINLET_OSCILLATOR_H_
#define PLAITS_DSP_OSCILLATOR_GRAINLET_OSCILLATOR_H_

#include "engine/dsp/fdsp.h"
#include "engine/dsp/fdsp.h"
#include "engine/dsp/fdsp.h"

#include "engine/mi/plaits/dsp/oscillator/oscillator.h"
#include "engine/mi/plaits/dsp/oscillator/sine_oscillator.h"

namespace plaits {

// SevenSynth: the two grainlets GrainEngine sums, at once: they have the same carrier (pitch, shape, bleed), so it is computed once, and its
// shape's constants once a block when it is still. The sum of the two to float rounding.
class GrainletPair {
 public:
  GrainletPair() { }
  ~GrainletPair() { }

  void Init() {
    carrier_phase_ = 0.0f;
    formant_phase_[0] = formant_phase_[1] = 0.0f;
    next_sample_ = 0.0f;

    carrier_frequency_ = 0.0f;
    formant_frequency_[0] = formant_frequency_[1] = 0.0f;
    carrier_shape_ = 0.0f;
    carrier_bleed_ = 0.0f;
  }

  inline __attribute__((always_inline)) void Render(
      float carrier_frequency,
      float formant_frequency_1,
      float formant_frequency_2,
      float carrier_shape,
      float carrier_bleed,
      float* out,
      size_t size) {
    using namespace sc::fdsp;
    if (carrier_frequency >= kMaxFrequency * 0.5f) {
      carrier_frequency = kMaxFrequency * 0.5f;
    }
    if (formant_frequency_1 >= kMaxFrequency) {
      formant_frequency_1 = kMaxFrequency;
    }
    if (formant_frequency_2 >= kMaxFrequency) {
      formant_frequency_2 = kMaxFrequency;
    }

    Line carrier_f(&carrier_frequency_, carrier_frequency, size);
    Line formant_f1(&formant_frequency_[0], formant_frequency_1, size);
    Line formant_f2(&formant_frequency_[1], formant_frequency_2, size);
    Line shape_line(&carrier_shape_, carrier_shape, size);
    Line bleed_line(&carrier_bleed_, carrier_bleed, size);
    const bool moves = shape_line.moves() || bleed_line.moves();

    Shape shape(shape_line.value);
    float bleed = 2.0f * bleed_line.value;                       // (one for each grainlet)
    float norm = Recip(1.0f + bleed_line.value);

    float next_sample = next_sample_;
    float carrier_phase = carrier_phase_;
    float p1 = formant_phase_[0], p2 = formant_phase_[1];

    for (size_t i = 0; i < size; ++i) {
      const float f0 = carrier_f.Next();
      const float f1 = formant_f1.Next();
      const float f2 = formant_f2.Next();
      if (moves) {
        shape = Shape(shape_line.Next());
        const float b = bleed_line.Next();
        bleed = 2.0f * b;
        norm = Recip(1.0f + b);
      }

      float this_sample = next_sample;
      next_sample = 0.0f;
      carrier_phase += f0;
      if (carrier_phase >= 1.0f) {
        carrier_phase -= 1.0f;
        const float reset_time = carrier_phase * Recip(f0);
        const float before = shape.Carrier(1.0f) * (Sine(p1 + (1.0f - reset_time) * f1) + Sine(p2 + (1.0f - reset_time) * f2) + bleed);
        const float after = shape.Carrier(0.0f) * bleed;
        const float discontinuity = (after - before) * norm;
        this_sample += discontinuity * ThisBlepSample(reset_time);
        next_sample += discontinuity * NextBlepSample(reset_time);
        p1 = reset_time * f1;
        p2 = reset_time * f2;
      } else {
        p1 += f1;
        if (p1 >= 1.0f) p1 -= 1.0f;
        p2 += f2;
        if (p2 >= 1.0f) p2 -= 1.0f;
      }
      next_sample += shape.Carrier(carrier_phase) * (SineNoWrap(p1) + SineNoWrap(p2) + bleed) * norm;
      out[i] = this_sample;
    }

    next_sample_ = next_sample;
    carrier_phase_ = carrier_phase;
    formant_phase_[0] = p1;
    formant_phase_[1] = p2;
  }

 private:
  // The carrier's window at a given shape (0 .. 1): a sine whose phase is bent, its constants worked out once.
  struct Shape {
    int segment;
    float slope, breakpoint, slope_2;
    inline __attribute__((always_inline)) explicit Shape(float shape) {
      shape *= 3.0f;
      MAKE_INTEGRAL_FRACTIONAL(shape);
      segment = shape_integral;
      const float t = segment < 2 ? 1.0f - shape_fractional : shape_fractional;
      const float t3 = t * t * t;
      breakpoint = slope_2 = 0.0f;
      if (segment == 0) {
        slope = 1.0f + t3 * 15.0f;
      } else if (segment == 1) {
        breakpoint = 0.001f + 0.499f * t3;
        slope = 0.5f * sc::fdsp::Recip(breakpoint);
        slope_2 = 0.5f * sc::fdsp::Recip(1.0f - breakpoint);
      } else {
        slope = 0.5f + t3 * 14.5f;
      }
    }
    inline __attribute__((always_inline)) float Carrier(float phase) const {
      if (segment == 1) {
        phase = phase < breakpoint ? phase * slope : 0.5f + (phase - breakpoint) * slope_2;
        phase += 0.75f;
      } else if (segment == 0) {
        phase *= slope;
        if (phase >= 1.0f) phase = 1.0f;
        phase += 0.75f;
      } else {
        phase = 0.25f + phase * slope;
        if (phase >= 0.75f) phase = 0.75f;
      }
      return (Sine(phase) + 1.0f) * 0.25f;
    }
  };

  // Oscillator state.
  float carrier_phase_;
  float formant_phase_[2];
  float next_sample_;

  // For interpolation of parameters.
  float carrier_frequency_;
  float formant_frequency_[2];
  float carrier_shape_;
  float carrier_bleed_;

  DISALLOW_COPY_AND_ASSIGN(GrainletPair);
};

}  // namespace plaits

#endif  // PLAITS_DSP_OSCILLATOR_GRAINLET_OSCILLATOR_H_
