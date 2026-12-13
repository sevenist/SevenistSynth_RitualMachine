#pragma once
// Platform-independent description of the synth sound + a table that lets the
// UI edit any parameter generically. The platform audio layer renders it.
#include <stddef.h>
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum { WAVE_SINE, WAVE_PULSE, WAVE_SAW_DOWN, WAVE_SAW_UP, WAVE_TRIANGLE, WAVE_NOISE, WAVE_COUNT } wave_t;
// LP6 / Ladr / ChLP: the lighter low-passes (engine Filter FLT_ALGO), appended so saved values keep their meaning
// AP: a 2-pole all-pass (the SVF's x - 2k bp): flat level, the phase turns 0..-360 degrees around the cutoff (Res = how fast); appended too
typedef enum { FILT_OFF, FILT_LP, FILT_BP, FILT_HP, FILT_LP24, FILT_NOTCH, FILT_LP6, FILT_LADDER, FILT_CHAM, FILT_AP, FILT_COUNT } filter_type_t;

typedef struct {
    float attack_ms;
    float decay_ms;
    float sustain;      // 0..1
    float release_ms;
    float hold_ms;      // time at the top between attack and decay
    float a_curve, d_curve, r_curve;   // -100..100 %: 0 = line, + = fast start / slow end, - = slow start / fast end
} env_params_t;

// The Strings synth type (ADR-037). Its amplitude envelope is amp_env (attack, decay, sustain, release; linear, the curves are not used).
typedef enum { STRW_SAW_, STRW_PULSE_, STRW_TRI_, STRW_COUNT } str_wave_t;
#define STR_VOX 4           // the voices a key plays, at most
typedef struct {
    uint8_t wave;       // str_wave_t
    uint8_t osc;        // 0 = naive (cheapest, aliases), 1 = band-limited mipmap tables
    uint8_t lp_on;      // the per-voice one-pole lowpass
    uint8_t mute;       // the voices of a key that are silent, a bit each (bit 0 = voice 1)
    float   detune;     // cents between the two oscillators
    float   mix;        // level of the second oscillator 0..1
    float   pw;         // pulse width 0.05..0.95
    float   level;      // voice level 0..1
    float   lp_cut;     // Hz at middle C with the envelope at 0
    float   lp_env;     // octaves added at full envelope
    float   lp_key;     // key tracking 0..1 (1 = the cutoff follows the note)
    float   lp_vel;     // how much the velocity opens it, 0..1: at 1 the softest note's cutoff is 4 octaves lower
    // The voices of a key (the user, 2026-11-29; ADR-059): a key plays `voices` of them (1..4, from the voice count: keys = voices / this).
    // Voice k + 1 plays cp_pit[k] semitones from the key, its two oscillators cp_det cents further apart than `detune`, its lowpass cp_lp
    // octaves higher, at cp_lvl % of the level, cp_pan % to the left (-) or the right.
    float   voices;
    float   cp_pit[STR_VOX], cp_det[STR_VOX], cp_lp[STR_VOX], cp_lvl[STR_VOX], cp_pan[STR_VOX];
} str_params_t;

// The Input synth type (ADR-053): the board's input into row M. Jack: the board's first or second input (HWV2: CN3 / CN4); Gain: the
// converter's analog gain (HWV2: the codec's mic amplifier, 0 .. 24 dB in 3 dB steps; the desktop: none, the system's level); Chan: which
// of the jack's two channels plays (engine AudioIn AIN_*: L, R, their sum, their difference for a balanced cable, or both as stereo);
// Lvl: the digital level after it, 0 .. 4 (+12 dB); Rec: what a recording takes, Wet = what is heard (after row M), Dry = the input itself.
typedef enum { IN_CH_L, IN_CH_R, IN_CH_SUM, IN_CH_DIFF, IN_CH_STEREO, IN_CH_COUNT } in_chan_t;   // = engine AIN_*
typedef enum { IN_REC_WET, IN_REC_DRY, IN_REC_COUNT } in_rec_t;
typedef struct {
    uint8_t jack;       // 0 = In 1, 1 = In 2
    uint8_t chan;       // in_chan_t
    uint8_t rec;        // in_rec_t
    float   gain;       // dB, 0..24 (applied in 3 dB steps: in_gain_db)
    float   level;      // 0..4
} in_params_t;
static inline int in_gain_db(const in_params_t *p) { return (int)(p->gain / 3.0f + 0.5f) * 3; }   // what the board applies

typedef struct {
    uint8_t      wave;          // wave_t
    float        pulse_width;   // 0.05..0.95, used by WAVE_PULSE
    float        volume;        // 0..2
    env_params_t amp_env;
    uint8_t      filter_type;   // filter_type_t
    float        cutoff_hz;
    float        resonance;     // ~Q
    float        filter_env_amt;
    env_params_t filter_env;
    str_params_t str;           // the Strings synth type
    in_params_t  in;            // the Input synth type
} synth_params_t;

// Every editable parameter.
typedef enum {
    P_WAVE, P_PULSE_WIDTH, P_VOLUME,
    P_AMP_A, P_AMP_D, P_AMP_S, P_AMP_R,
    P_FILTER_TYPE, P_CUTOFF, P_RESONANCE, P_FILTER_ENV_AMT,
    P_FENV_A, P_FENV_D, P_FENV_S, P_FENV_R,
    P_AMP_HOLD, P_AMP_ACV, P_AMP_DCV, P_AMP_RCV,
    P_STR_WAVE, P_STR_OSC, P_STR_DETUNE, P_STR_MIX, P_STR_PW, P_STR_LEVEL,
    P_STR_LP, P_STR_LPCUT, P_STR_LPENV, P_STR_LPKEY,
    P_STR_OLD_FTYPE, P_STR_OLD_FCUT, P_STR_OLD_FRES,                // (the filter the voice had until ADR-059: their places in saved macros, which patch.c moves to an FL module)
    P_STR_VOX,                                                      // the voices a key plays, then voices 2..4's offsets (str_voice_param)
    P_STR_C2_PIT, P_STR_C2_DET, P_STR_C2_LP, P_STR_C3_PIT, P_STR_C3_DET, P_STR_C3_LP, P_STR_C4_PIT, P_STR_C4_DET, P_STR_C4_LP,
    P_IN_JACK, P_IN_GAIN, P_IN_CHAN, P_IN_LEVEL, P_IN_REC,          // the Input type's page
    P_STR_LPVEL, P_STR_C1_PIT, P_STR_C1_DET, P_STR_C1_LP,           // (saved in macros: append only) voice 1's offsets, every voice's level and pan
    P_STR_C1_LVL, P_STR_C2_LVL, P_STR_C3_LVL, P_STR_C4_LVL, P_STR_C1_PAN, P_STR_C2_PAN, P_STR_C3_PAN, P_STR_C4_PAN,
    P_COUNT
} param_id_t;

// The parameter of voice k (0..3) of a key: its pitch, detune, lowpass, level, pan.
typedef enum { STV_PIT, STV_DET, STV_LP, STV_LVL, STV_PAN, STV_COUNT } str_vox_t;
static inline param_id_t str_voice_param(int k, str_vox_t v) {
    return (param_id_t)(v == STV_LVL ? P_STR_C1_LVL + k : v == STV_PAN ? P_STR_C1_PAN + k : k ? P_STR_C2_PIT + 3 * (k - 1) + (int)v : P_STR_C1_PIT + (int)v);
}

// A key's voices set in one go (the STR box's Stack; ADR-059): how many, and each one's five values. The oscillators, the lowpass and the
// envelope stay. str_stack_now: the one the voices are set to, -1 none.
#define STR_STACKS 6
const char *str_stack_name(int i);      // "One", "Unison", "Octaves", "Sub", "Fifth", "Organ"; another: "-"
void str_stack_set(str_params_t *s, int i);
int  str_stack_now(const str_params_t *s);
static inline int str_voices(const str_params_t *s) { const int v = (int)(s->voices + 0.5f); return v < 1 ? 1 : v > STR_VOX ? STR_VOX : v; }
void str_voice_remove(str_params_t *s, int k);   // the key plays one voice less, without voice k (1..3): the ones after it move up, its values wait in
                                                 // the place left, so the next voice added is the one removed

void synth_params_default(synth_params_t *p);
bool param_reset(synth_params_t *p, param_id_t id);     // back to its synth_params_default value; true if it changed

// Changes a parameter by one step (dir = +1 / -1), clamped. Returns true if it changed.
int  param_adjust(synth_params_t *p, param_id_t id, int dir);
// Access for knobs: the value as 0..1 of its range (logarithmic parameters: of their log range). Enumerations are not continuous (the
// board's knobs step through them); their norm is the choice's place among them. param_steps: how many values a knob tells apart (the
// choices, a linear range in the digits it shows), 0: too many to count, or a logarithmic range.
bool  param_is_continuous(param_id_t id);
float param_norm(const synth_params_t *p, param_id_t id);
bool  param_set_norm(synth_params_t *p, param_id_t id, float n);
int   param_steps(param_id_t id);

// Short label ("Cut") and formatted value ("4.0kHz", "Saw") for display.
const char *param_label(param_id_t id);
void param_format(const synth_params_t *p, param_id_t id, char *out, size_t n);

#ifdef __cplusplus
}
#endif
