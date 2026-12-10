// Copyright 2012 Emilie Gillet.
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
// Oscillator - analog style waveforms.

#include "engine/mi/braids/analog_oscillator.h"

#include "engine/dsp/config.h"   // (SC_HOT)
#include "engine/dsp/fdsp.h"

#include "engine/mi/braids/resources.h"
#include "engine/mi/braids/parameter_interpolation.h"

namespace braids {

using namespace sc::fdsp;

static const size_t kNumZones = 15;

static const uint16_t kHighestNote = 128 * 128;
static const uint16_t kPitchTableStart = 128 * 128;
static const uint16_t kOctave = 12 * 128;

SC_HOT uint32_t AnalogOscillator::ComputePhaseIncrement(int16_t midi_pitch) {
  if (midi_pitch >= kHighestNote) {
    midi_pitch = kHighestNote - 1;
  }
  
  int32_t ref_pitch = midi_pitch;
  ref_pitch -= kPitchTableStart;
  
  size_t num_shifts = 0;
  while (ref_pitch < 0) {
    ref_pitch += kOctave;
    ++num_shifts;
  }
  
  uint32_t a = lut_oscillator_increments[ref_pitch >> 4];
  uint32_t b = lut_oscillator_increments[(ref_pitch >> 4) + 1];
  uint32_t phase_increment = a + \
      (static_cast<int32_t>(b - a) * (ref_pitch & 0xf) >> 4);
  phase_increment >>= num_shifts;
  return phase_increment;
}

SC_HOT void AnalogOscillator::Render(
    const uint8_t* sync_in,
    int16_t* buffer,
    uint8_t* sync_out,
    size_t size) {
  RenderFn fn = fn_table_[shape_];
  
  if (shape_ != previous_shape_) {
    // (SevenSynth: the parameter and the pitch just set are kept, not reset to 0 and C4 for the first call: a note's first samples
    // played at those, then jumped to its own)
    const int16_t parameter = parameter_, pitch = pitch_;
    Init();
    parameter_ = previous_parameter_ = parameter;
    pitch_ = pitch;
    previous_shape_ = shape_;
  }
  
  phase_increment_ = ComputePhaseIncrement(pitch_);
  
  if (pitch_ > kHighestNote) {
    pitch_ = kHighestNote;
  } else if (pitch_ < 0) {
    pitch_ = 0;
  }
  
  (this->*fn)(sync_in, buffer, sync_out, size);
}

template <bool kSync>
SC_INLINE void AnalogOscillator::CSaw(
    const uint8_t* sync_in,
    int16_t* buffer,
    uint8_t* sync_out,
    size_t size) {
  BEGIN_INTERPOLATE_PHASE_INCREMENT
  int32_t next_sample = next_sample_;
  uint32_t phase = phase_;
  bool high = high_;
  int16_t depth = discontinuity_depth_;
  const int16_t reset_depth = -2048 + (aux_parameter_ >> 2);
  const uint32_t width = static_cast<uint32_t>(parameter_) * 49152;
  while (size--) {
    bool sync_reset = false;
    bool self_reset = false;
    bool transition_during_reset = false;
    uint32_t reset_time = 0;
    INTERPOLATE_PHASE_INCREMENT
    uint32_t pw = width;
    if (pw < 8 * phase_increment) {
      pw = 8 * phase_increment;
    }
    
    int32_t this_sample = next_sample;
    next_sample = 0;

    if (kSync && *sync_in) {
      // sync_in contain the fractional reset time.
      reset_time = static_cast<uint32_t>(*sync_in - 1) << 9;
      uint32_t phase_at_reset = phase + \
          (65535 - reset_time) * (phase_increment >> 16);
      sync_reset = true;
      transition_during_reset = false;
      if (phase_at_reset < phase || (!high && phase_at_reset >= pw)) {
        transition_during_reset = true;
      }
      if (phase >= pw) {
        depth = reset_depth;
        int32_t before = (phase_at_reset >> 18);
        int16_t after = depth;
        int32_t discontinuity = after - before;
        this_sample += discontinuity * ThisBlepSample(reset_time) >> 15;
        next_sample += discontinuity * NextBlepSample(reset_time) >> 15;
      }
    }
    if (kSync) sync_in++;

    phase += phase_increment;
    if (phase < phase_increment) {
      self_reset = true;
    }
    if (!kSync && !sync_out && !self_reset && (high || phase < pw)) {      // (no edge in this sample: nearly always)
      next_sample = phase < pw ? depth : phase >> 18;
      *buffer++ = (this_sample - 8192) << 1;
      continue;
    }
    if (sync_out) {
      if (phase < phase_increment) {
        *sync_out++ = phase / (phase_increment >> 7) + 1;
      } else {
        *sync_out++ = 0;
      }
    }
    
    while ((transition_during_reset || !sync_reset) && (self_reset || (!high && phase >= pw))) {
      if (!high) {
        if (phase < pw) {
          break;
        }
        uint32_t t = (phase - pw) / (phase_increment >> 16);
        int16_t before = depth;
        int16_t after = phase >> 18;
        int16_t discontinuity = after - before;
        this_sample += discontinuity * ThisBlepSample(t) >> 15;
        next_sample += discontinuity * NextBlepSample(t) >> 15;
        high = true;
      }
      if (high) {
        if (!self_reset) {
          break;
        }
        self_reset = false;
        depth = reset_depth;
        uint32_t t = phase / (phase_increment >> 16);
        int16_t before = 16383;
        int16_t after = depth;
        int16_t discontinuity = after - before;
        this_sample += discontinuity * ThisBlepSample(t) >> 15;
        next_sample += discontinuity * NextBlepSample(t) >> 15;
        high = false;
      }
    }

    if (sync_reset) {
      phase = reset_time * (phase_increment >> 16);
      high = false;
    }

    next_sample += phase < pw
        ? depth
        : phase >> 18;
    *buffer++ = (this_sample - 8192) << 1;
  }
  next_sample_ = next_sample;
  phase_ = phase;
  high_ = high;
  discontinuity_depth_ = depth;
  END_INTERPOLATE_PHASE_INCREMENT
}

template <bool kSync>
SC_INLINE void AnalogOscillator::Square(
    const uint8_t* sync_in,
    int16_t* buffer,
    uint8_t* sync_out,
    size_t size) {
  BEGIN_INTERPOLATE_PHASE_INCREMENT
  if (parameter_ > 32000) {
    parameter_ = 32000;
  }
  
  int32_t next_sample = next_sample_;
  uint32_t phase = phase_;
  const uint32_t pw = static_cast<uint32_t>(32768 - parameter_) << 16;
  bool high = high_;
  while (size--) {
    bool sync_reset = false;
    bool self_reset = false;
    bool transition_during_reset = false;
    uint32_t reset_time = 0;
    
    INTERPOLATE_PHASE_INCREMENT
    
    int32_t this_sample = next_sample;
    next_sample = 0;
    
    if (kSync && *sync_in) {
      // sync_in contain the fractional reset time.
      reset_time = static_cast<uint32_t>(*sync_in - 1) << 9;
      uint32_t phase_at_reset = phase + \
          (65535 - reset_time) * (phase_increment >> 16);
      sync_reset = true;
      if (phase_at_reset < phase || (!high && phase_at_reset >= pw)) {
        transition_during_reset = true;
      }
      if (phase_at_reset >= pw) {
        this_sample -= ThisBlepSample(reset_time);
        next_sample -= NextBlepSample(reset_time);
      }
    }
    if (kSync) sync_in++;
    
    phase += phase_increment;
    if (phase < phase_increment) {
      self_reset = true;
    }
    if (!kSync && !sync_out && !self_reset && (high || phase < pw)) {      // (no edge in this sample: nearly always)
      next_sample = phase < pw ? 0 : 32767;
      *buffer++ = (this_sample - 16384) << 1;
      continue;
    }
    
    if (sync_out) {
      if (phase < phase_increment) {
        *sync_out++ = phase / (phase_increment >> 7) + 1;
      } else {
        *sync_out++ = 0;
      }
    }
    
    while ((transition_during_reset || !sync_reset) && (self_reset || (!high && phase >= pw))) {
      if (!high) {
        if (phase < pw) {
          break;
        }
        uint32_t t = (phase - pw) / (phase_increment >> 16);
        this_sample += ThisBlepSample(t);
        next_sample += NextBlepSample(t);
        high = true;
      }
      if (high) {
        if (!self_reset) {
          break;
        }
        self_reset = false;
        uint32_t t = phase / (phase_increment >> 16);
        this_sample -= ThisBlepSample(t);
        next_sample -= NextBlepSample(t);
        high = false;
      }
    }
    
    if (sync_reset) {
      phase = reset_time * (phase_increment >> 16);
      high = false;
    }
    
    next_sample += phase < pw ? 0 : 32767;
    *buffer++ = (this_sample - 16384) << 1;
  }
  next_sample_ = next_sample;
  phase_ = phase;
  high_ = high;
  END_INTERPOLATE_PHASE_INCREMENT
}

template <bool kSync>
SC_INLINE void AnalogOscillator::Saw(
    const uint8_t* sync_in,
    int16_t* buffer,
    uint8_t* sync_out,
    size_t size) {
  BEGIN_INTERPOLATE_PHASE_INCREMENT
  int32_t next_sample = next_sample_;
  uint32_t phase = phase_;
  bool high = high_;
  while (size--) {
    bool sync_reset = false;
    bool self_reset = false;
    bool transition_during_reset = false;
    uint32_t reset_time = 0;
    
    INTERPOLATE_PHASE_INCREMENT
    int32_t this_sample = next_sample;
    next_sample = 0;

    if (kSync && *sync_in) {
      // sync_in contain the fractional reset time.
      reset_time = static_cast<uint32_t>(*sync_in - 1) << 9;
      uint32_t phase_at_reset = phase + \
          (65535 - reset_time) * (phase_increment >> 16);
      sync_reset = true;
      if (phase_at_reset < phase) {
        transition_during_reset = true;
      }
      int32_t discontinuity = phase_at_reset >> 17;
      this_sample -= discontinuity * ThisBlepSample(reset_time) >> 15;
      next_sample -= discontinuity * NextBlepSample(reset_time) >> 15;
    }
    if (kSync) sync_in++;

    phase += phase_increment;
    if (phase < phase_increment) {
      self_reset = true;
    }
    if (!kSync && !sync_out && !self_reset) {      // (no edge in this sample: nearly always)
      next_sample = phase >> 17;
      *buffer++ = (this_sample - 16384) << 1;
      continue;
    }

    if (sync_out) {
      if (phase < phase_increment) {
        *sync_out++ = phase / (phase_increment >> 7) + 1;
      } else {
        *sync_out++ = 0;
      }
    }

    if ((transition_during_reset || !sync_reset) && self_reset) {
      uint32_t t = phase / (phase_increment >> 16);
      this_sample -= ThisBlepSample(t);
      next_sample -= NextBlepSample(t);
    }

    if (sync_reset) {
      phase = reset_time * (phase_increment >> 16);
      high = false;
    }
    
    next_sample += phase >> 17;
    *buffer++ = (this_sample - 16384) << 1;
  }
  next_sample_ = next_sample;
  phase_ = phase;
  high_ = high;
  END_INTERPOLATE_PHASE_INCREMENT
}

template <bool kSync>
SC_INLINE void AnalogOscillator::VariableSaw(
    const uint8_t* sync_in,
    int16_t* buffer,
    uint8_t* sync_out,
    size_t size) {
  BEGIN_INTERPOLATE_PHASE_INCREMENT
  int32_t next_sample = next_sample_;
  uint32_t phase = phase_;
  bool high = high_;
  if (parameter_ < 1024) {
    parameter_ = 1024;
  }
  const uint32_t pw = static_cast<uint32_t>(parameter_) << 16;
  while (size--) {
    bool sync_reset = false;
    bool self_reset = false;
    bool transition_during_reset = false;
    uint32_t reset_time = 0;

    INTERPOLATE_PHASE_INCREMENT

    int32_t this_sample = next_sample;
    next_sample = 0;

    if (kSync && *sync_in) {
      // sync_in contain the fractional reset time.
      reset_time = static_cast<uint32_t>(*sync_in - 1) << 9;
      uint32_t phase_at_reset = phase + \
          (65535 - reset_time) * (phase_increment >> 16);
      sync_reset = true;
      if (phase_at_reset < phase || (!high && phase_at_reset >= pw)) {
        transition_during_reset = true;
      }
      int32_t before = (phase_at_reset >> 18) + ((phase_at_reset - pw) >> 18);
      int32_t after = (0 >> 18) + ((0 - pw) >> 18);
      int32_t discontinuity = after - before;
      this_sample += discontinuity * ThisBlepSample(reset_time) >> 15;
      next_sample += discontinuity * NextBlepSample(reset_time) >> 15;
    }
    if (kSync) sync_in++;

    phase += phase_increment;
    if (phase < phase_increment) {
      self_reset = true;
    }
    if (!kSync && !sync_out && !self_reset && (high || phase < pw)) {      // (no edge in this sample: nearly always)
      next_sample = (phase >> 18) + ((phase - pw) >> 18);
      *buffer++ = (this_sample - 16384) << 1;
      continue;
    }

    if (sync_out) {
      if (phase < phase_increment) {
        *sync_out++ = phase / (phase_increment >> 7) + 1;
      } else {
        *sync_out++ = 0;
      }
    }

    while ((transition_during_reset || !sync_reset) && (self_reset || (!high && phase >= pw))) {
      if (!high) {
        if (phase < pw) {
          break;
        }
        uint32_t t = (phase - pw) / (phase_increment >> 16);
        this_sample -= ThisBlepSample(t) >> 1;
        next_sample -= NextBlepSample(t) >> 1;
        high = true;
      }
      if (high) {
        if (!self_reset) {
          break;
        }
        self_reset = false;
        uint32_t t = phase / (phase_increment >> 16);
        this_sample -= ThisBlepSample(t) >> 1;
        next_sample -= NextBlepSample(t) >> 1;
        high = false;
      }
    }

    if (sync_reset) {
      phase = reset_time * (phase_increment >> 16);
      high = false;
    }
    
    next_sample += phase >> 18;
    next_sample += (phase - pw) >> 18;
    *buffer++ = (this_sample - 16384) << 1;
  }
  next_sample_ = next_sample;
  phase_ = phase;
  high_ = high;
  END_INTERPOLATE_PHASE_INCREMENT
}

// (SevenSynth: the plain waves and the folded ones never take a sync here: sync_in is read by no model that uses them)
SC_HOT void AnalogOscillator::RenderTriangle(
    const uint8_t*,
    int16_t* buffer,
    uint8_t*,
    size_t size) {
  BEGIN_INTERPOLATE_PHASE_INCREMENT
  uint32_t phase = phase_;
  while (size--) {
    INTERPOLATE_PHASE_INCREMENT
    phase += phase_increment >> 1;
    const int16_t a = TriangleAt(phase) >> 1;
    phase += phase_increment >> 1;
    *buffer++ = a + (TriangleAt(phase) >> 1);
  }
  phase_ = phase;
  END_INTERPOLATE_PHASE_INCREMENT
}

SC_HOT void AnalogOscillator::RenderSine(
    const uint8_t*,
    int16_t* buffer,
    uint8_t*,
    size_t size) {
  uint32_t phase = phase_;
  BEGIN_INTERPOLATE_PHASE_INCREMENT
  while (size--) {
    INTERPOLATE_PHASE_INCREMENT
    phase += phase_increment;
    *buffer++ = Interpolate824(wav_sine, phase);
  }
  END_INTERPOLATE_PHASE_INCREMENT
  phase_ = phase;
}

// The two folded waves: 2x oversampled, the fold's gain along a line when Timbre moves, constant (kMoving false) when it does not.
template <bool kSine, bool kMoving>
SC_INLINE void AnalogOscillator::Fold(int16_t* buffer, size_t size) {
  uint32_t phase = phase_;
  const int16_t* const table = kSine ? ws_sine_fold : ws_tri_fold;
  BEGIN_INTERPOLATE_PHASE_INCREMENT
  BEGIN_INTERPOLATE_PARAMETER
  int32_t gain = 2048 + (parameter_start * 30720 >> 15);
  while (size--) {
    if (kMoving) {
      INTERPOLATE_PARAMETER
      gain = 2048 + (parameter * 30720 >> 15);
    }
    INTERPOLATE_PHASE_INCREMENT
    phase += phase_increment >> 1;
    int32_t x = kSine ? Lerp824(wav_sine, phase) : TriangleAt(phase);
    const int32_t a = Lerp88(table, (x * gain >> 15) + 32768) >> 1;
    phase += phase_increment >> 1;
    x = kSine ? Lerp824(wav_sine, phase) : TriangleAt(phase);
    *buffer++ = a + (Lerp88(table, (x * gain >> 15) + 32768) >> 1);
  }
  END_INTERPOLATE_PARAMETER
  END_INTERPOLATE_PHASE_INCREMENT
  phase_ = phase;
}

SC_HOT void AnalogOscillator::RenderTriangleFold(
    const uint8_t*, int16_t* buffer, uint8_t*, size_t size) {
  if (parameter_ == previous_parameter_) Fold<false, false>(buffer, size);
  else Fold<false, true>(buffer, size);
}

SC_HOT void AnalogOscillator::RenderSineFold(
    const uint8_t*, int16_t* buffer, uint8_t*, size_t size) {
  if (parameter_ == previous_parameter_) Fold<true, false>(buffer, size);
  else Fold<true, true>(buffer, size);
}

SC_HOT bool AnalogOscillator::RenderFoldPair(
    AnalogOscillator* sine, AnalogOscillator* tri, uint16_t balance, int16_t* buffer, size_t size) {
  if (sine->previous_shape_ != OSC_SHAPE_SINE_FOLD || tri->previous_shape_ != OSC_SHAPE_TRIANGLE_FOLD ||
      sine->parameter_ != sine->previous_parameter_ || tri->parameter_ != tri->previous_parameter_ || sine->phase_ != tri->phase_ ||
      sine->previous_phase_increment_ != tri->previous_phase_increment_) {
    return false;
  }
  const uint32_t target = sine->ComputePhaseIncrement(sine->pitch_);
  uint32_t phase = sine->phase_, phase_increment = sine->previous_phase_increment_;
  // (BEGIN_INTERPOLATE_PHASE_INCREMENT's line)
  const uint32_t step = phase_increment < target ? (target - phase_increment) / size : ~((phase_increment - target) / size);
  const int32_t gain_sine = 2048 + (sine->parameter_ * 30720 >> 15), gain_tri = 2048 + (tri->parameter_ * 30720 >> 15);
  const int32_t to_tri = balance, to_sine = 65535 - balance;
  for (size_t i = 0; i < size; i++) {
    phase_increment += step;
    phase += phase_increment >> 1;
    int32_t s = Lerp88(ws_sine_fold, (Lerp824(wav_sine, phase) * gain_sine >> 15) + 32768) >> 1;
    int32_t t = Lerp88(ws_tri_fold, (TriangleAt(phase) * gain_tri >> 15) + 32768) >> 1;
    phase += phase_increment >> 1;
    s += Lerp88(ws_sine_fold, (Lerp824(wav_sine, phase) * gain_sine >> 15) + 32768) >> 1;
    t += Lerp88(ws_tri_fold, (TriangleAt(phase) * gain_tri >> 15) + 32768) >> 1;
    buffer[i] = (s * to_sine + t * to_tri) >> 16;
  }
  sine->phase_ = tri->phase_ = phase;
  sine->previous_phase_increment_ = tri->previous_phase_increment_ = phase_increment;
  return true;
}

// (The templates are inlined into these: a template in internal RAM by itself is a comdat function, which does not link: mi_osc.cpp)
// Without a sync (kSync false: every model but the second oscillator of the two Sync ones) its tests are not compiled in.
SC_HOT void AnalogOscillator::RenderSaw(const uint8_t* sync_in, int16_t* buffer, uint8_t* sync_out, size_t size) {
  if (sync_in) Saw<true>(sync_in, buffer, sync_out, size); else Saw<false>(sync_in, buffer, sync_out, size);
}
SC_HOT void AnalogOscillator::RenderSquare(const uint8_t* sync_in, int16_t* buffer, uint8_t* sync_out, size_t size) {
  if (sync_in) Square<true>(sync_in, buffer, sync_out, size); else Square<false>(sync_in, buffer, sync_out, size);
}
SC_HOT void AnalogOscillator::RenderVariableSaw(const uint8_t*, int16_t* buffer, uint8_t* sync_out, size_t size) {
  VariableSaw<false>(NULL, buffer, sync_out, size);
}
SC_HOT void AnalogOscillator::RenderCSaw(const uint8_t*, int16_t* buffer, uint8_t* sync_out, size_t size) {
  CSaw<false>(NULL, buffer, sync_out, size);
}

SC_HOT void AnalogOscillator::RenderBuzz(
    const uint8_t*,
    int16_t* buffer,
    uint8_t*,
    size_t size) {
  uint32_t phase = phase_;
  const uint32_t phase_increment = phase_increment_;
  if (parameter_ != previous_parameter_) {
    // (SevenSynth: a moving parameter along a line, its crossfade every sample. One zone is 1/16 of the parameter's range: held for the
    // call, it jumped the wave at every call, clicks. Within one zone the crossfade is a line between two tables; across zones, each
    // sample finds its own)
    const int32_t s0 = pitch_ + ((32767 - previous_parameter_) >> 1), s1 = pitch_ + ((32767 - parameter_) >> 1);
    const int32_t z0 = s0 >> 10, z1 = s1 >> 10, top = static_cast<int32_t>(kNumZones) - 1;
    if (z0 >= top && z1 >= top) {                     // (the last zone: one table, nothing to fade)
      const int16_t* wave = waveform_table[WAV_BANDLIMITED_COMB_0 + top];
      while (size--) { phase += phase_increment; *buffer++ = Interpolate824(wave, phase); }
      previous_parameter_ = parameter_;
      phase_ = phase;
      return;
    }
    if (z0 == z1) {
      const int16_t* wave_1 = waveform_table[WAV_BANDLIMITED_COMB_0 + z0];
      const int16_t* wave_2 = waveform_table[WAV_BANDLIMITED_COMB_0 + z0 + 1];
      const int32_t c0 = (s0 & 1023) << 14, c1 = (s1 & 1023) << 14;      // (the crossfade in 1/256: 16 + 8 bits)
      const int32_t dc = (c1 - c0) / static_cast<int32_t>(size);
      int32_t c = c0;
      while (size--) {
        c += dc;
        phase += phase_increment;
        *buffer++ = Crossfade(wave_1, wave_2, phase, static_cast<uint16_t>(c >> 8));
      }
      previous_parameter_ = parameter_;
      phase_ = phase;
      return;
    }
    BEGIN_INTERPOLATE_PARAMETER
    while (size--) {
      INTERPOLATE_PARAMETER
      const int32_t shifted = pitch_ + ((32767 - parameter) >> 1);
      size_t index = shifted >> 10;
      if (index >= kNumZones) index = kNumZones - 1;
      const size_t next = index + 1 >= kNumZones ? kNumZones - 1 : index + 1;
      phase += phase_increment;
      *buffer++ = Crossfade(waveform_table[WAV_BANDLIMITED_COMB_0 + index], waveform_table[WAV_BANDLIMITED_COMB_0 + next], phase,
                            static_cast<uint16_t>(shifted << 6));
    }
    END_INTERPOLATE_PARAMETER
    phase_ = phase;
    return;
  }
  int32_t shifted_pitch = pitch_ + ((32767 - parameter_) >> 1);
  uint16_t crossfade = shifted_pitch << 6;
  size_t index = (shifted_pitch >> 10);
  if (index >= kNumZones) {
    index = kNumZones - 1;
  }
  const int16_t* wave_1 = waveform_table[WAV_BANDLIMITED_COMB_0 + index];
  index += 1;
  if (index >= kNumZones) {
    index = kNumZones - 1;
  }
  const int16_t* wave_2 = waveform_table[WAV_BANDLIMITED_COMB_0 + index];
  if (wave_1 == wave_2) {
    // (the last zone, twice the same table: a crossfade of a value with itself is that value)
    while (size--) {
      phase += phase_increment;
      *buffer++ = Interpolate824(wave_1, phase);
    }
  } else {
    while (size--) {
      phase += phase_increment;
      *buffer++ = Crossfade(wave_1, wave_2, phase, crossfade);
    }
  }
  phase_ = phase;
}

/* static */
AnalogOscillator::RenderFn AnalogOscillator::fn_table_[] = {
  &AnalogOscillator::RenderSaw,
  &AnalogOscillator::RenderVariableSaw,
  &AnalogOscillator::RenderCSaw,
  &AnalogOscillator::RenderSquare,
  &AnalogOscillator::RenderTriangle,
  &AnalogOscillator::RenderSine,
  &AnalogOscillator::RenderTriangleFold,
  &AnalogOscillator::RenderSineFold,
  &AnalogOscillator::RenderBuzz,
};

}  // namespace braids
