#pragma once
// Structural modules every patch needs: they connect the graph to the voice manager and the output.
//
//   NoteIn    (voice)  outs: pitch CV, gate, velocity. Pitch CV: q15, 1.0 = 72 semitones above C4 (note 60),
//                      -1.0 = 72 below; one LSB = 0.5625 / 256 semitone = 0.22 cent. Gate: 0 / 32767.
//   VoiceOut  (voice)  ins: signal, signal 2. Params: Level (q15), Pan (-32768..32767), Tail (ms): longest ring-out after
//                      note-off before the voice is stolen back; In2 (0 / 1): input 2 is used. Accumulates input 1 into the
//                      voice bus and input 2 into the second bus (the rack's branch 2, ADR-041), and frees the voice once its
//                      inputs have been silent for a short time after note-off.
//   BusIn     (global) outs: L, R = the sum of all voices (runs after them). Param: Bus (0 = the voice bus, 1 = the second one).
//   MasterOut (global) ins: L, R. Params: Level (q15), Boost, Mono, Tap (1 = the recording tap takes what comes in: the default),
//                      Limit (dB, 0..12; 0 = off, the default): the signal raised by that much, then a peak limiter holds it under
//                      -0.5 dBFS (one block of look-ahead: kBlock frames of latency while it is on). Writes the engine output.
//   AudioIn   (global) outs: L, R = the live input, as the platform's reader hands it over (set_audio_in; silence without one).
//                      Params: Chan (AIN_*: one channel, their sum or their difference on both outputs, or both as they come), Level
//                      (Q12: 4096 = unity, up to 4.0 = +12 dB), Tap (1 = the recording tap takes the input here, before any effect: a
//                      dry recording; the graph's MasterOut then has Tap 0).
#include "engine/core/module.h"

namespace sc {

enum BuiltinType : int { T_NOTE_IN = 0, T_VOICE_OUT = 1, T_BUS_IN = 2, T_MASTER_OUT = 3, T_AUDIO_IN = 4, T_FIRST_USER = 16 };

constexpr int32_t kPitchCvSpan = 72 * 256;      // pitch units for CV = 1.0
constexpr int32_t kPitchCvCenter = 60 * 256;    // CV = 0 at middle C

constexpr q15 pitch_to_cv(int32_t pitch) {
    int64_t v = static_cast<int64_t>(pitch - kPitchCvCenter) * 32768 / kPitchCvSpan;
    return sat16(static_cast<int32_t>(v));
}

// The oscillators' pitch modulation (Osc, the engines, MiOsc), one sample: the cable `mp` (a full cable = `range` pitch units), snapped to whole
// semitones when `snap` (the Pit target's Qnt option: the modulator then plays scale steps instead of gliding), plus the Fine cable `mf` (a
// full cable = 1 semitone: its depth is in cents, never snapped). Either cable may be null.
constexpr int32_t kFineSpan = 256;
inline int32_t pitch_mod_read(const q15 *mp, int32_t range, bool snap, const q15 *mf, int i) {
    int32_t m = 0;
    if (mp) {
        m = static_cast<int32_t>((static_cast<int64_t>(mp[i]) * range) >> 15);
        if (snap) m = ((m + 128) >> 8) << 8;
    }
    if (mf) m += static_cast<int32_t>((static_cast<int64_t>(mf[i]) * kFineSpan) >> 15);
    return m;
}

// A voice's place by its copy (VoiceState::copy: the voices one key starts), added to Pan; set_blob.
struct VoicePans { q15 pan[4] = {}; };
enum { VO_LEVEL, VO_PAN, VO_TAIL_MS, VO_IN2, VO_IN3, VO_IN4 };   // in3 / in4: into the send buses (ProcessCtx.send_l / send_r)
enum { BUS_SEL };
enum { MO_LEVEL, MO_BOOST, MO_MONO, MO_TAP, MO_LIMIT };
enum { MO_IN_L, MO_IN_R, MO_IN_MONITOR };                                     // monitor: heard, not recorded
constexpr int32_t kMasterLimitMaxDb = 12;
enum { AIN_CHAN, AIN_LEVEL, AIN_TAP };
enum { AIN_LEFT, AIN_RIGHT, AIN_SUM, AIN_DIFF, AIN_STEREO, AIN_CHAN_COUNT };   // SUM = (L + R) / 2, DIFF = (L - R) / 2 (a balanced cable on the two)
constexpr int32_t kAudioInUnity = 4096;                                       // AudioIn's Level: Q12

// The live input's reader: `frames` stereo frames (L R, 16 bit) of the input, in step with the block being rendered. Called on the audio
// thread by the AudioIn node, once a block (only while a graph with one plays). The platform sets it (hal/hal_audio_in.h audio_in_read);
// nullptr = silence.
using AudioInReader = void (*)(int16_t *stereo, int frames);
void set_audio_in(AudioInReader reader);
// [any thread] The highest sample an AudioIn has read since the last call (either channel, before its Level), 0..32768: a level meter.
int audio_in_peak();

void register_builtin_modules(Registry &reg);

}  // namespace sc
