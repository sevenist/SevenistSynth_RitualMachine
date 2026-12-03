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
// Naive bass drum model (modulated oscillator with FM + envelope).
// Inadvertently 909-ish.

#ifndef PLAITS_DSP_DRUMS_SYNTHETIC_BASS_DRUM_H_
#define PLAITS_DSP_DRUMS_SYNTHETIC_BASS_DRUM_H_

#include "engine/dsp/fdsp.h"
#include "engine/dsp/fdsp_units.h"
#include "engine/dsp/fdsp_random.h"

#include "engine/mi/plaits/dsp/dsp.h"
#include "engine/mi/plaits/dsp/oscillator/sine_oscillator.h"

namespace plaits {

class SyntheticBassDrumClick {
 public:
  SyntheticBassDrumClick() { }
  ~SyntheticBassDrumClick() { }

  void Init() {
    lp_ = 0.0f;
    hp_ = 0.0f;
    filter_.Init();
    filter_.set_f_q<sc::fdsp::FREQUENCY_FAST>(5000.0f / kSampleRate, 2.0f);
  }

  float Process(float in) {
    SLOPE(lp_, in, 0.5f, 0.1f);
    ONE_POLE(hp_, lp_, 0.04f);
    return filter_.Process<sc::fdsp::FILTER_MODE_LOW_PASS>(lp_ - hp_);
  }

 private:
  float lp_;
  float hp_;
  sc::fdsp::Svf filter_;

  DISALLOW_COPY_AND_ASSIGN(SyntheticBassDrumClick);
};

class SyntheticBassDrumAttackNoise {
 public:
  SyntheticBassDrumAttackNoise() { }
  ~SyntheticBassDrumAttackNoise() { }

  void Init() {
    lp_ = 0.0f;
    hp_ = 0.0f;
  }

  float Render() {
    float sample = sc::fdsp::Random::GetFloat();
    ONE_POLE(lp_, sample, 0.05f);
    ONE_POLE(hp_, lp_, 0.005f);
    return lp_ - hp_;
  }

 private:
  float lp_;
  float hp_;

  DISALLOW_COPY_AND_ASSIGN(SyntheticBassDrumAttackNoise);
};

class SyntheticBassDrum {
 public:
  SyntheticBassDrum() { }
  ~SyntheticBassDrum() { }

  void Init() {
    phase_ = 0.0f;
    phase_noise_ = 0.0f;
    f0_ = 0.0f;
    fm_ = 0.0f;
    fm_lp_ = 0.0f;
    body_env_lp_ = 0.0f;
    body_env_ = 0.0f;
    transient_env_ = 0.0f;       // (SevenSynth: upstream leaves these two as the memory was)
    transient_env_lp_ = 0.0f;
    body_env_pulse_width_ = 0;
    fm_pulse_width_ = 0;
    tone_lp_ = 0.0f;

    click_.Init();
    noise_.Init();
  }

  inline float DistortedSine(float phase, float phase_noise, float dirtiness) {
    phase += phase_noise * dirtiness;
    MAKE_INTEGRAL_FRACTIONAL(phase);
    phase = phase_fractional;
    float triangle = (phase < 0.5f ? phase : 1.0f - phase) * 4.0f - 1.0f;
    float sine = 2.0f * triangle * sc::fdsp::Recip(1.0f + fabsf(triangle));
    float clean_sine = Sine(phase + 0.75f);
    return sine + (1.0f - dirtiness) * (clean_sine - sine);
  }

  inline float TransistorVCA(float s, float gain) {
    s = (s - 0.6f) * gain;
    return 3.0f * s * sc::fdsp::Recip(2.0f + fabsf(s)) + gain * 0.3f;
  }

  void Render(
      bool trigger,
      float accent,
      float f0,
      float tone,
      float decay,
      float dirtiness,
      float fm_envelope_amount,
      float fm_envelope_decay,
      float* out,
      size_t size) {
    decay *= decay;
    fm_envelope_decay *= fm_envelope_decay;

    // (the frequency's line does not move during the strike's pulse: what is left of it goes on in the next block)
    float f = f0_;
    const float f_step = (f0 - f0_) * (size == 16 ? 0.0625f : 1.0f / static_cast<float>(size));
    size_t f_steps = 0;

    dirtiness *= std::max(1.0f - 8.0f * f0, 0.0f);

    const float fm_decay = 1.0f - \
        sc::fdsp::Recip(0.008f * (1.0f + fm_envelope_decay * 4.0f) * kSampleRate);

    const float body_env_decay = 1.0f - 1.0f / (0.02f * kSampleRate) * \
        sc::fdsp::SemitonesToRatio(-decay * 60.0f);
    const float transient_env_decay = 1.0f - 1.0f / (0.005f * kSampleRate);
    const float tone_f = std::min(
        4.0f * f0 * sc::fdsp::SemitonesToRatio(tone * 108.0f),
        1.0f);
    const float transient_level = tone;

    if (trigger) {
      fm_ = 1.0f;
      body_env_ = transient_env_ = 0.3f + 0.7f * accent;
      body_env_pulse_width_ = kSampleRate * 0.001f;
      fm_pulse_width_ = kSampleRate * 0.0013f;
    }

    // SevenSynth: struck only (no free-running mode), the state in locals, the divisions by the fast reciprocal.
    float phase = phase_, phase_noise = phase_noise_, fm = fm_, fm_lp = fm_lp_, body_env = body_env_, body_env_lp = body_env_lp_;
    float transient_env = transient_env_, transient_env_lp = transient_env_lp_, tone_lp = tone_lp_;
    int body_width = body_env_pulse_width_, fm_width = fm_pulse_width_;
    const float fm_amount = fm_envelope_amount * 3.5f;
    const float envelope_lp_f = 0.1f;

    for (size_t i = 0; i < size; ++i) {
      ONE_POLE(phase_noise, sc::fdsp::Random::GetFloat() - 0.5f, 0.002f);

      if (fm_width) {
        --fm_width;
        phase = 0.25f;
      } else {
        fm *= fm_decay;
        f += f_step;
        ++f_steps;
        phase += std::min(f * (1.0f + fm_amount * fm_lp), 0.5f);
        if (phase >= 1.0f) {
          phase -= 1.0f;
        }
      }

      if (body_width) {
        --body_width;
      } else {
        body_env *= body_env_decay;
        transient_env *= transient_env_decay;
      }

      ONE_POLE(body_env_lp, body_env, envelope_lp_f);
      ONE_POLE(transient_env_lp, transient_env, envelope_lp_f);
      ONE_POLE(fm_lp, fm, envelope_lp_f);

      const float body = DistortedSine(phase, phase_noise, dirtiness);
      const float transient = click_.Process(body_width ? 0.0f : 1.0f) + noise_.Render();
      const float mix = -TransistorVCA(body, body_env_lp) - transient * transient_env_lp * transient_level;
      ONE_POLE(tone_lp, mix, tone_f);
      out[i] = tone_lp;
    }

    f0_ = f_steps == size ? f0 : f;
    phase_ = phase;
    phase_noise_ = phase_noise;
    fm_ = fm;
    fm_lp_ = fm_lp;
    body_env_ = body_env;
    body_env_lp_ = body_env_lp;
    transient_env_ = transient_env;
    transient_env_lp_ = transient_env_lp;
    tone_lp_ = tone_lp;
    body_env_pulse_width_ = body_width;
    fm_pulse_width_ = fm_width;
  }

 private:
  float f0_;
  float phase_;
  float phase_noise_;

  float fm_;
  float fm_lp_;
  float body_env_;
  float body_env_lp_;
  float transient_env_;
  float transient_env_lp_;

  float tone_lp_;

  SyntheticBassDrumClick click_;
  SyntheticBassDrumAttackNoise noise_;

  int body_env_pulse_width_;
  int fm_pulse_width_;

  DISALLOW_COPY_AND_ASSIGN(SyntheticBassDrum);
};

}  // namespace plaits

#endif  // PLAITS_DSP_DRUMS_SYNTHETIC_BASS_DRUM_H_
