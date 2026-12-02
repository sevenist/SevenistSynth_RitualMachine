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
// Virtual analog with VCF.

#include "engine/mi/plaits/dsp/engine2/virtual_analog_vcf_engine.h"

#include <algorithm>

#include "engine/dsp/fdsp.h"

using namespace std;

namespace plaits {

using namespace std;
using namespace sc::fdsp;

void VirtualAnalogVCFEngine::Init(BufferAllocator* allocator) {
  oscillator_.Init();
  sub_oscillator_.Init();
  
  for (int i = 0; i < 2; ++i) {
    svf_[i].s1 = svf_[i].s2 = 0.0f;
    svf_[i].r = 2.0f;
    svf_[i].h = 1.0f;
  }
  g_ = 0.0f;
  sub_gain_ = stage2_gain_ = gain_ = 0.0f;
}

void VirtualAnalogVCFEngine::Reset() {
  
}

void VirtualAnalogVCFEngine::Render(
    const EngineParameters& parameters,
    float* out,
    float* aux,
    size_t size,
    bool* already_enveloped) {
  // VA Oscillator (saw or PW square) + sub
  const float f0 = NoteToFrequency(parameters.note);

  float shape = (parameters.morph - 0.25f) * 2.0f + 0.5f;
  CONSTRAIN(shape, 0.5f, 1.0f);

  float pw = (parameters.morph - 0.5f) * 2.0f + 0.5f;
  if (parameters.morph > 0.75f) {
    pw = 2.5f - parameters.morph * 2.0f;
  }
  CONSTRAIN(pw, 0.5f, 0.98f);
  
  float sub_gain = max(fabsf(parameters.morph - 0.5f) - 0.3f, 0.0f) * 5.0f;

  // SevenSynth: the filters' coefficients once a block, along a line when they move (upstream: four divisions a sample), the soft clips with
  // the fast reciprocal; the high-pass output (AUX) is gone, MiOsc plays `out`.
  float sub[kMaxBlockSize];
  oscillator_.Render<SHAPE_SAW_SQUARE, false, false>(0.0f, f0, pw, (shape - 0.5f) * 2.0f, 0.0f, out, size);
  sub_oscillator_.Render<SHAPE_SQUARE, false, false>(0.0f, f0 * 0.501f, 0.5f, 1.0f, 0.0f, sub, size);

  const float cutoff = min(f0 * SemitonesToRatio((parameters.timbre - 0.2f) * 120.0f), 0.25f);

  float stage2_gain = 1.0f - (parameters.harmonics - 0.4f) * 4.0f;
  CONSTRAIN(stage2_gain, 0.0f, 1.0f);

  const float resonance = 2.667f * \
      max(fabsf(parameters.harmonics - 0.5f) - 0.125f, 0.0f);
  const float resonance_sqr = resonance * resonance;
  const float q = resonance_sqr * resonance_sqr * 48.0f;
  float gain = (parameters.harmonics - 0.7f) + 0.85f;
  CONSTRAIN(gain, 0.7f - resonance_sqr * 0.3f, 1.0f);

  const float g = OnePole::tan<FREQUENCY_FAST>(cutoff);
  const float r0 = Recip(0.5f + q), r1 = Recip(0.5f + 0.025f * q);
  Line g_line(&g_, g, size);
  Line r0_line(&svf_[0].r, r0, size), h0_line(&svf_[0].h, Recip(1.0f + r0 * g + g * g), size);
  Line r1_line(&svf_[1].r, r1, size), h1_line(&svf_[1].h, Recip(1.0f + r1 * g + g * g), size);
  Line sub_line(&sub_gain_, sub_gain, size), stage2_line(&stage2_gain_, stage2_gain, size), gain_line(&gain_, gain, size);
  const bool moves = g_line.moves() || r0_line.moves() || sub_line.moves() || stage2_line.moves() || gain_line.moves();

  float a1 = svf_[0].s1, a2 = svf_[0].s2, b1 = svf_[1].s1, b2 = svf_[1].s2;
  float gg = g_line.value, gn = gain_line.value, sg = sub_line.value, st = stage2_line.value;
  float ra = r0_line.value + gg, ha = h0_line.value, rb = r1_line.value + gg, hb = h1_line.value;      // (r + g: what both take of the state)
  for (size_t i = 0; i < size; ++i) {
    if (moves) {
      gg = g_line.Next();
      ra = r0_line.Next() + gg;
      ha = h0_line.Next();
      rb = r1_line.Next() + gg;
      hb = h1_line.Next();
      gn = gain_line.Next();
      sg = sub_line.Next();
      st = stage2_line.Next();
    }
    const float input = SoftClipFast((out[i] + sub[i] * sg) * gn);
    float ghp = gg * ((input - ra * a1 - a2) * ha);
    float bp = ghp + a1;
    a1 = ghp + bp;
    float gbp = gg * bp;
    float lp = gbp + a2;
    a2 = gbp + lp;

    lp = SoftClipFast(lp * gn);
    ghp = gg * ((lp - rb * b1 - b2) * hb);
    bp = ghp + b1;
    b1 = ghp + bp;
    gbp = gg * bp;
    const float lp2 = gbp + b2;
    b2 = gbp + lp2;
    out[i] = lp + st * (SoftClipFast(lp2) - lp);
  }
  svf_[0].s1 = a1;
  svf_[0].s2 = a2;
  svf_[1].s1 = b1;
  svf_[1].s2 = b2;
}

}  // namespace plaits
