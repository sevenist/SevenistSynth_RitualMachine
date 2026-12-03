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
// Clocked noise processed by a multimode filter.

#include "engine/mi/plaits/dsp/engine/noise_engine.h"

#include <algorithm>

#include "engine/dsp/fdsp.h"

namespace plaits {

using namespace std;
using namespace sc::fdsp;

void NoiseEngine::Init(BufferAllocator* allocator) {
  clocked_noise_.Init();
  gain_ = 0.0f;
  g_ = 0.0f;
  r_ = 2.0f;
  h_ = 1.0f;
  lp_gain_ = bp_gain_ = hp_gain_ = 0.0f;
  state_1_ = state_2_ = 0.0f;
}

void NoiseEngine::Reset() {

}

void NoiseEngine::Render(
    const EngineParameters& parameters,
    float* out,
    float* aux,
    size_t size,
    bool* already_enveloped) {
  // SevenSynth: the main output only, a noise through a filter that goes from low-pass to high-pass (AUX: two band-passes, one on a second
  // noise). The coefficients once a block, along a line when they move (upstream: a square root and seven divisions a sample).
  const float f0 = NoteToFrequency(parameters.note);
  const float clock_lowest_note = parameters.trigger & TRIGGER_UNPATCHED
      ? 0.0f
      : -24.0f;
  const float clock_f = NoteToFrequency(
      parameters.timbre * (128.0f - clock_lowest_note) + clock_lowest_note);
  const float q = 0.5f * SemitonesToRatio(parameters.morph * 120.0f);
  const float mode = parameters.harmonics;
  clocked_noise_.Render(parameters.trigger & TRIGGER_RISING_EDGE, clock_f, out, size);

  const float g = OnePole::tan<FREQUENCY_ACCURATE>(f0), r = Recip(q);
  Line gain_line(&gain_, Recip(Sqrt((0.5f + q) * 40.0f * f0)), size);
  Line g_line(&g_, g, size), r_line(&r_, r, size), h_line(&h_, Recip(1.0f + r * g + g * g), size);
  Line lp_line(&lp_gain_, max(1.0f - mode * 2.0f, 0.0f), size);
  Line bp_line(&bp_gain_, 1.0f - 2.0f * fabsf(mode - 0.5f), size);
  Line hp_line(&hp_gain_, min(1.0f - mode * 2.0f, 0.0f), size);

  float s1 = state_1_, s2 = state_2_;
  for (size_t i = 0; i < size; ++i) {
    const float gg = g_line.Next();
    const float hp = (out[i] * gain_line.Next() - (r_line.Next() + gg) * s1 - s2) * h_line.Next();
    const float ghp = gg * hp;
    const float bp = ghp + s1;
    s1 = ghp + bp;
    const float gbp = gg * bp;
    const float lp = gbp + s2;
    s2 = gbp + lp;
    out[i] = hp_line.Next() * hp + bp_line.Next() * bp + lp_line.Next() * lp;
  }
  state_1_ = s1;
  state_2_ = s2;
}

}  // namespace plaits
