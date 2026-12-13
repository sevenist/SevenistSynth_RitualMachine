#include "core/synth_params.h"
#include "core/fine_step.h"
#include "control/param.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

bool g_fine_step;

// A value of synth_params_t: its descriptor (framework/control/param.h; the Ritual Machine's text style; the defaults are
// synth_params_default's) and where it is. An enumeration is a byte, the others floats.
typedef struct {
    param_desc_t d;
    size_t       offset;        // into synth_params_t
} desc_t;

static const char *const wave_names[]   = {"Sine", "Pulse", "SawDn", "SawUp", "Tri", "Noise"};
static const char *const filter_names[] = {"Off", "LP", "BP", "HP", "LP24", "Notch", "LP6", "Ladr", "ChLP", "AP"};
static const char *const str_wave_names[] = {"Saw", "Pulse", "Tri"};
static const char *const str_osc_names[]  = {"Naive", "Mip"};
static const char *const off_on_names[]   = {"Off", "On"};
static const char *const in_jack_names[]  = {"In 1", "In 2"};
static const char *const in_chan_names[]  = {"L", "R", "L+R", "L-R", "Stereo"};
static const char *const in_rec_names[]   = {"Wet", "Dry"};

#define F(field) offsetof(synth_params_t, field)

static const desc_t table[P_COUNT] = {
    [P_WAVE]           = {{"Wav", 0, WAVE_COUNT - 1, 0, "", PARAM_ENUM, wave_names, 1, 0, PARAM_TEXT_FIXED}, F(wave)},
    [P_PULSE_WIDTH]    = {{"PW", 0.05f, 0.95f, 0, "", PARAM_LIN, NULL, 0.05f, 2, PARAM_TEXT_FIXED}, F(pulse_width)},
    [P_VOLUME]         = {{"Vol", 0.0f, 2.0f, 0, "", PARAM_LIN, NULL, 0.05f, 2, PARAM_TEXT_FIXED}, F(volume)},
    [P_AMP_A]          = {{"Atk", 1, 5000, 0, "ms", PARAM_LOG, NULL, 1.2f, 0, PARAM_TEXT_FIXED}, F(amp_env.attack_ms)},
    [P_AMP_D]          = {{"Dec", 1, 5000, 0, "ms", PARAM_LOG, NULL, 1.2f, 0, PARAM_TEXT_FIXED}, F(amp_env.decay_ms)},
    [P_AMP_S]          = {{"Sus", 0, 1, 0, "", PARAM_LIN, NULL, 0.05f, 2, PARAM_TEXT_FIXED}, F(amp_env.sustain)},
    [P_AMP_R]          = {{"Rel", 1, 5000, 0, "ms", PARAM_LOG, NULL, 1.2f, 0, PARAM_TEXT_FIXED}, F(amp_env.release_ms)},
    [P_FILTER_TYPE]    = {{"Typ", 0, FILT_COUNT - 1, 0, "", PARAM_ENUM, filter_names, 1, 0, PARAM_TEXT_FIXED}, F(filter_type)},
    [P_CUTOFF]         = {{"Cut", 20, 18000, 0, "Hz", PARAM_LOG, NULL, 1.12f, 0, PARAM_TEXT_FIXED}, F(cutoff_hz)},
    [P_RESONANCE]      = {{"Res", 0.5f, 10, 0, "", PARAM_LIN, NULL, 0.1f, 1, PARAM_TEXT_FIXED}, F(resonance)},
    [P_FILTER_ENV_AMT] = {{"Env", 0, 8, 0, "", PARAM_LIN, NULL, 0.25f, 2, PARAM_TEXT_FIXED}, F(filter_env_amt)},
    [P_FENV_A]         = {{"Atk", 1, 5000, 0, "ms", PARAM_LOG, NULL, 1.2f, 0, PARAM_TEXT_FIXED}, F(filter_env.attack_ms)},
    [P_FENV_D]         = {{"Dec", 1, 5000, 0, "ms", PARAM_LOG, NULL, 1.2f, 0, PARAM_TEXT_FIXED}, F(filter_env.decay_ms)},
    [P_FENV_S]         = {{"Sus", 0, 1, 0, "", PARAM_LIN, NULL, 0.05f, 2, PARAM_TEXT_FIXED}, F(filter_env.sustain)},
    [P_FENV_R]         = {{"Rel", 1, 5000, 0, "ms", PARAM_LOG, NULL, 1.2f, 0, PARAM_TEXT_FIXED}, F(filter_env.release_ms)},
    [P_AMP_HOLD]       = {{"Hld", 0, 2000, 0, "ms", PARAM_LIN, NULL, 5, 0, PARAM_TEXT_FIXED}, F(amp_env.hold_ms)},
    [P_AMP_ACV]        = {{"ACv", -100, 100, 0, "%", PARAM_LIN, NULL, 5, 0, PARAM_TEXT_FIXED}, F(amp_env.a_curve)},
    [P_AMP_DCV]        = {{"DCv", -100, 100, 0, "%", PARAM_LIN, NULL, 5, 0, PARAM_TEXT_FIXED}, F(amp_env.d_curve)},
    [P_AMP_RCV]        = {{"RCv", -100, 100, 0, "%", PARAM_LIN, NULL, 5, 0, PARAM_TEXT_FIXED}, F(amp_env.r_curve)},
    [P_STR_WAVE]       = {{"Wav", 0, STRW_COUNT - 1, 0, "", PARAM_ENUM, str_wave_names, 1, 0, PARAM_TEXT_FIXED}, F(str.wave)},
    [P_STR_OSC]        = {{"Osc", 0, 1, 0, "", PARAM_ENUM, str_osc_names, 1, 0, PARAM_TEXT_FIXED}, F(str.osc)},
    [P_STR_DETUNE]     = {{"Det", 0, 100, 0, "c", PARAM_LIN, NULL, 1, 0, PARAM_TEXT_FIXED}, F(str.detune)},
    [P_STR_MIX]        = {{"Mix", 0, 1, 0, "", PARAM_LIN, NULL, 0.05f, 2, PARAM_TEXT_FIXED}, F(str.mix)},
    [P_STR_PW]         = {{"PW", 0.05f, 0.95f, 0, "", PARAM_LIN, NULL, 0.05f, 2, PARAM_TEXT_FIXED}, F(str.pw)},
    [P_STR_LEVEL]      = {{"Lvl", 0, 1, 0, "", PARAM_LIN, NULL, 0.05f, 2, PARAM_TEXT_FIXED}, F(str.level)},
    [P_STR_LP]         = {{"LP", 0, 1, 0, "", PARAM_ENUM, off_on_names, 1, 0, PARAM_TEXT_FIXED}, F(str.lp_on)},
    [P_STR_LPCUT]      = {{"Cut", 50, 18000, 0, "Hz", PARAM_LOG, NULL, 1.12f, 0, PARAM_TEXT_FIXED}, F(str.lp_cut)},
    [P_STR_LPENV]      = {{"Env", 0, 8, 0, "oct", PARAM_LIN, NULL, 0.25f, 2, PARAM_TEXT_FIXED}, F(str.lp_env)},
    [P_STR_LPKEY]      = {{"Key", 0, 1, 0, "", PARAM_LIN, NULL, 0.05f, 2, PARAM_TEXT_FIXED}, F(str.lp_key)},
    [P_STR_OLD_FTYPE]  = {{"Typ", 0, FILT_COUNT - 1, 0, "", PARAM_ENUM, filter_names, 1, 0, PARAM_TEXT_FIXED}, F(filter_type)},   // (gone: nothing plays these)
    [P_STR_OLD_FCUT]   = {{"Cut", 20, 18000, 0, "Hz", PARAM_LOG, NULL, 1.12f, 0, PARAM_TEXT_FIXED}, F(cutoff_hz)},
    [P_STR_OLD_FRES]   = {{"Res", 0.5f, 10, 0, "", PARAM_LIN, NULL, 0.1f, 1, PARAM_TEXT_FIXED}, F(resonance)},
    [P_STR_VOX]        = {{"Vox", 1, 4, 0, "", PARAM_LIN, NULL, 1, 0, PARAM_TEXT_FIXED}, F(str.voices)},
    [P_STR_LPVEL]      = {{"Vel", 0, 1, 0, "", PARAM_LIN, NULL, 0.05f, 2, PARAM_TEXT_FIXED}, F(str.lp_vel)},
#define STR_VOICE(k, n, pit) /* voice n (1..4) of a key: its offsets (pit: its first id), its level and pan */ \
    [pit] = {{"Pit" n, -24, 24, 0, "st", PARAM_LIN, NULL, 1, 0, PARAM_TEXT_FIXED}, F(str.cp_pit[k])}, \
    [(pit) + 1] = {{"Det" n, -100, 100, 0, "c", PARAM_LIN, NULL, 1, 0, PARAM_TEXT_FIXED}, F(str.cp_det[k])}, \
    [(pit) + 2] = {{"LP" n, -4, 4, 0, "oct", PARAM_LIN, NULL, 0.25f, 2, PARAM_TEXT_FIXED}, F(str.cp_lp[k])}, \
    [P_STR_C1_LVL + (k)] = {{"Lvl" n, 0, 100, 0, "%", PARAM_LIN, NULL, 5, 0, PARAM_TEXT_FIXED}, F(str.cp_lvl[k])}, \
    [P_STR_C1_PAN + (k)] = {{"Pan" n, -100, 100, 0, "", PARAM_LIN, NULL, 5, 0, PARAM_TEXT_FIXED}, F(str.cp_pan[k])},
    STR_VOICE(0, "1", P_STR_C1_PIT) STR_VOICE(1, "2", P_STR_C2_PIT) STR_VOICE(2, "3", P_STR_C3_PIT) STR_VOICE(3, "4", P_STR_C4_PIT)
#undef STR_VOICE
    [P_IN_JACK]        = {{"Jack", 0, 1, 0, "", PARAM_ENUM, in_jack_names, 1, 0, PARAM_TEXT_FIXED}, F(in.jack)},
    [P_IN_GAIN]        = {{"Gain", 0, 24, 0, "dB", PARAM_LIN, NULL, 3, 0, PARAM_TEXT_FIXED}, F(in.gain)},
    [P_IN_CHAN]        = {{"Chan", 0, IN_CH_COUNT - 1, 0, "", PARAM_ENUM, in_chan_names, 1, 0, PARAM_TEXT_FIXED}, F(in.chan)},
    [P_IN_LEVEL]       = {{"Lvl", 0, 4, 0, "", PARAM_LIN, NULL, 0.05f, 2, PARAM_TEXT_FIXED}, F(in.level)},
    [P_IN_REC]         = {{"Rec", 0, IN_REC_COUNT - 1, 0, "", PARAM_ENUM, in_rec_names, 1, 0, PARAM_TEXT_FIXED}, F(in.rec)},
};

void synth_params_default(synth_params_t *p) {
    p->wave = WAVE_SAW_DOWN;
    p->pulse_width = 0.5f;
    p->volume = 1.0f;
    p->amp_env    = (env_params_t){5, 200, 0.7f, 200, 0, 55, 60, 60};
    p->filter_type = FILT_LP;
    p->cutoff_hz = 4000;
    p->resonance = 0.7f;
    p->filter_env_amt = 0;
    p->filter_env = (env_params_t){5, 300, 0.0f, 200, 0, 55, 60, 60};
    p->str = (str_params_t){.wave = STRW_SAW_, .osc = 1, .detune = 12, .mix = 1.0f, .pw = 0.5f, .level = 0.5f, .lp_cut = 1500, .lp_env = 2.0f, .lp_key = 0.5f,
                            .voices = 1, .cp_pit = {0, 0, 12, -12}, .cp_det = {0, 10, -6, 6}, .cp_lp = {0, 0, -1, 0.5f},   // one voice a key; set up
                            .cp_lvl = {100, 100, 100, 100}};        // for more: a wider pair, an octave up, one down
    p->in = (in_params_t){0, IN_CH_L, IN_REC_WET, 24, 1.0f};   // In 1, the plug's tip, a dynamic mic's gain (an SM58 on CN3, 2026-11-30)
}

// A stack's voices: pitch (st), detune (cents), lowpass (octaves), level and pan (%).
static const struct { const char *name; int n; float v[STR_VOX][STV_COUNT]; } stacks[STR_STACKS] = {
    {"One",     1, {{0, 0, 0, 100, 0}}},
    {"Unison",  4, {{0, 0, 0, 100, -40}, {0, 9, 0, 100, 40}, {0, -7, 0, 90, -80}, {0, 14, 0, 90, 80}}},
    {"Octaves", 4, {{0, 0, 0, 100, -20}, {12, 6, 0.5f, 70, 40}, {-12, -4, -1, 80, 0}, {12, 12, 1, 50, -60}}},
    {"Sub",     2, {{0, 0, 0, 100, 0}, {-12, -4, -1, 90, 0}}},
    {"Fifth",   3, {{0, 0, 0, 100, -30}, {7, 5, 0, 70, 30}, {-12, 0, -1, 80, 0}}},
    {"Organ",   4, {{0, 0, 0, 100, 0}, {12, 0, 0, 70, -30}, {19, 0, 0, 50, 30}, {24, 0, 0, 40, 0}}},
};
const char *str_stack_name(int i) { return i >= 0 && i < STR_STACKS ? stacks[i].name : "-"; }
void str_stack_set(str_params_t *s, int i) {
    if (i < 0 || i >= STR_STACKS) return;
    s->voices = (float)stacks[i].n;
    s->mute = 0;
    for (int k = 0; k < stacks[i].n; k++) {                         // (the voices it does not use keep their values)
        const float *v = stacks[i].v[k];
        s->cp_pit[k] = v[STV_PIT]; s->cp_det[k] = v[STV_DET]; s->cp_lp[k] = v[STV_LP]; s->cp_lvl[k] = v[STV_LVL]; s->cp_pan[k] = v[STV_PAN];
    }
}
int str_stack_now(const str_params_t *s) {
    for (int i = 0; i < STR_STACKS; i++) {
        bool same = s->voices == (float)stacks[i].n && !s->mute;
        for (int k = 0; same && k < stacks[i].n; k++) {
            const float *v = stacks[i].v[k];
            same = s->cp_pit[k] == v[STV_PIT] && s->cp_det[k] == v[STV_DET] && s->cp_lp[k] == v[STV_LP] && s->cp_lvl[k] == v[STV_LVL] && s->cp_pan[k] == v[STV_PAN];
        }
        if (same) return i;
    }
    return -1;
}

void str_voice_remove(str_params_t *s, int k) {
    const int n = str_voices(s);
    if (k < 1 || k >= n) return;
    float *const val[STV_COUNT] = {s->cp_pit, s->cp_det, s->cp_lp, s->cp_lvl, s->cp_pan};
    for (int j = 0; j < STV_COUNT; j++) {
        const float gone = val[j][k];
        for (int i = k; i + 1 < n; i++) val[j][i] = val[j][i + 1];
        val[j][n - 1] = gone;
    }
    const int low = s->mute & ((1 << k) - 1);
    s->mute = (uint8_t)(low | ((s->mute >> (k + 1)) << k));
    s->voices = (float)(n - 1);
}

bool param_reset(synth_params_t *p, param_id_t id) {
    synth_params_t d;
    synth_params_default(&d);
    const desc_t *t = &table[id];
    const size_t n = t->d.curve == PARAM_ENUM ? 1 : sizeof(float);             // (an enumeration is a byte: param_adjust)
    uint8_t *v = (uint8_t *)p + t->offset;
    if (!memcmp(v, (const uint8_t *)&d + t->offset, n)) return false;
    memcpy(v, (const uint8_t *)&d + t->offset, n);
    return true;
}

// The value of a parameter (an enumeration's byte as a float), and its store (false: it was already that value).
static float get(const synth_params_t *p, const desc_t *t) {
    const uint8_t *base = (const uint8_t *)p + t->offset;
    return t->d.curve == PARAM_ENUM ? (float)*base : *(const float *)base;
}
static bool put(synth_params_t *p, const desc_t *t, float v) {
    if (v == get(p, t)) return false;
    uint8_t *base = (uint8_t *)p + t->offset;
    if (t->d.curve == PARAM_ENUM) *base = (uint8_t)v;
    else *(float *)base = v;
    return true;
}

int param_adjust(synth_params_t *p, param_id_t id, int dir) {
    const desc_t *t = &table[id];
    return put(p, t, pdesc_step(&t->d, get(p, t), dir, g_fine_step)) ? 1 : 0;     // (an enumeration keeps its steps)
}

// Continuous access (knobs): a linear value as 0..1 of min..max, a logarithmic one as 0..1 of log(min)..log(max). Set values are rounded to the
// decimals the parameter shows.
bool param_is_continuous(param_id_t id) { return pdesc_is_continuous(&table[id].d); }

float param_norm(const synth_params_t *p, param_id_t id) {
    const desc_t *t = &table[id];
    return pdesc_to_norm(&t->d, get(p, t));
}

bool param_set_norm(synth_params_t *p, param_id_t id, float n) {
    const desc_t *t = &table[id];
    return put(p, t, pdesc_from_norm(&t->d, n));                    // (to the precision shown: whole units stay whole)
}

int param_steps(param_id_t id) {
    const param_desc_t *d = &table[id].d;
    if (d->curve == PARAM_ENUM) return pdesc_choices(d);
    const float n = d->curve == PARAM_LIN ? (d->max - d->min) * powf(10.0f, (float)d->decimals) : 0.0f;
    return n > 0 && n <= 200.5f ? (int)(n + 0.5f) + 1 : 0;
}

const char *param_label(param_id_t id) { return table[id].d.name; }

void param_format(const synth_params_t *p, param_id_t id, char *out, size_t n) {
    const desc_t *t = &table[id];
    if (id >= P_STR_C1_PAN && id <= P_STR_C4_PAN) {                 // "L40", "C", "R40"
        const int v = (int)lroundf(get(p, t));
        if (v) snprintf(out, n, "%c%d", v < 0 ? 'L' : 'R', v < 0 ? -v : v); else snprintf(out, n, "C");
        return;
    }
    pdesc_format(&t->d, get(p, t), out, n);
}
