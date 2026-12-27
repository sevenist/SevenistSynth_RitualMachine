// A patch as text (patch.h): the working state synth.cfg and the presets.
#include "core/patch.h"
#include "core/curves.h"
#include "core/audio.h"
#include "core/led_palette.h"
#include <ctype.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define g_buf g_storage_buf                      // the shared settings buffer (hal_storage.h)

/* ---------------- writing ---------------- */

// Appends to buf at *n; once the text does not fit, *n stays at cap (patch_to_text then answers -1).
static void add(char *buf, int cap, int *n, const char *fmt, ...) {
    if (*n >= cap) return;
    va_list ap;
    va_start(ap, fmt);
    const int w = vsnprintf(buf + *n, (size_t)(cap - *n), fmt, ap);
    va_end(ap);
    *n = w < 0 || *n + w >= cap ? cap : *n + w;
}

// Numbers read back as they were: the short form (%g) when it does that, 9 digits when it does not (0.857142866 for 6 / 7).
static void add_f(char *buf, int cap, int *n, float v) {
    char t[24];
    snprintf(t, sizeof t, "%g", (double)v);
    if (strtof(t, NULL) != v) snprintf(t, sizeof t, "%.9g", (double)v);
    add(buf, cap, n, " %s", t);
}

static void add_line(char *buf, int cap, int *n, const char *word, const float *v, int count) {
    add(buf, cap, n, "%s", word);
    for (int i = 0; i < count; i++) add_f(buf, cap, n, v[i]);
    add(buf, cap, n, "\n");
}

static void add_env(char *buf, int cap, int *n, const char *word, const env_params_t *e) {
    const float v[8] = {e->attack_ms, e->decay_ms, e->sustain, e->release_ms, e->hold_ms, e->a_curve, e->d_curve, e->r_curve};
    add_line(buf, cap, n, word, v, 8);
}

// A sampler's file: its name in the library ("" when it has none, or the catalog no longer holds it).
static void sampler_name(const rack_slot_t *s, char *out, int n) {
    audio_sample_info_t in;
    const int index = (int)s->v[MP_SM_FILE] - 1;
    out[0] = 0;
    if (s->type == MOD_SAMPLER && index >= 0 && audio_sample_info(index, &in)) snprintf(out, (size_t)n, "%s", in.name);
}

// A macro's colour when nothing chose one (here, not in the UI's files: the patch text and the Studio need it without the screens).
int synth_ui_macro_default_color(int k) {
    // Never Red: recording, ADR-046 phase 6. The palette has too few free colours for 16: macros 9..16 start with the colours of 1..8
    // (2026-11-27; the MACROS tab's Color row changes any of them).
    static const uint8_t c[8] = {LP_BLUE, LP_TEAL, LP_VIOLET, LP_YELLOW, LP_PINK, LP_LIME, LP_SKY, LP_ORANGE};
    return c[(k % SYNTH_UI_MACROS + SYNTH_UI_MACROS) % SYNTH_UI_MACROS % 8];
}

int macros_to_text(const macro_def_t *macro, int first, int count, char *buf, int cap, int n) {
    for (int k = first; k < first + count; k++) {                                // a macro's colour (its LED, ADR-045) when not its default
        if (macro[k].color == synth_ui_macro_default_color(k)) continue;
        char cn[16];
        int i = 0;
        for (const char *s = led_palette_name(macro[k].color); *s && i < 15; s++) cn[i++] = (char)tolower((unsigned char)*s);
        cn[i] = 0;
        add(buf, cap, &n, "mcolor %d %s\n", k + 1, cn);
    }
    for (int k = first; k < first + count; k++)
        for (int i = 0; i < macro[k].n && i < SYNTH_UI_MACRO_DESTS; i++) {
            char t[64];
            if (mapping_to_text(&macro[k].d[i], t, sizeof t)) add(buf, cap, &n, "macro %d %s\n", k + 1, t);
        }
    return n;
}

int patch_to_text(const rack_t *rack, const synth_params_t *params, const synth_ui_t *ui, bool state, const char *preset,
                  bool edited, char *buf, int cap) {
    int n = 0;
    const synth_config_t *c = &rack->cfg;
    add(buf, cap, &n, "# Ritual Machine %s\npatch 3\n", state ? "working state (synth.cfg): the sound as it was left, saved by itself" : "preset");
    if (state) add(buf, cap, &n, "from %d %s\n", edited ? 1 : 0, preset ? preset : "");
    add(buf, cap, &n, "type %d voices %d strvoices %d glide %d legato %d fmpatch %d\n", c->type, c->voices, c->str_voices, c->glide, c->legato, c->fm_patch);
    play_cfg_t play_default;
    synth_config_play_init(&play_default);
    if (memcmp(&play_default, &c->play, sizeof play_default) != 0) {   // the play mode (ADR-075); a sound with the default one has no line
        const play_cfg_t *pl = &c->play;
        add(buf, cap, &n, "play %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d\n", pl->mode, pl->snap, pl->seq, pl->order, pl->octaves, pl->rate, pl->gate, pl->swing,
            pl->latch, pl->chord, pl->inv, pl->unit, pl->add1, pl->add2, pl->echoes, pl->decay);
    }
    {
        const str_params_t *st = &params->str;
        const float par[7] = {(float)params->wave, params->pulse_width, params->volume, (float)params->filter_type, params->cutoff_hz, params->resonance,
                              params->filter_env_amt};
        const float str[11] = {(float)st->wave, (float)st->osc, (float)st->lp_on, st->detune, st->mix, st->pw, st->level, st->lp_cut, st->lp_env, st->lp_key,
                               st->lp_vel};
        add_line(buf, cap, &n, "par", par, 7);
        add_env(buf, cap, &n, "amp", &params->amp_env);
        add_env(buf, cap, &n, "fenv", &params->filter_env);
        add_line(buf, cap, &n, "str", str, 11);
        float multi[2 + STR_VOX * STV_COUNT] = {st->voices, (float)st->mute};
        for (int k = 0; k < STR_VOX; k++) {
            const float v[STV_COUNT] = {st->cp_pit[k], st->cp_det[k], st->cp_lp[k], st->cp_lvl[k], st->cp_pan[k]};
            memcpy(&multi[2 + k * STV_COUNT], v, sizeof v);
        }
        add_line(buf, cap, &n, "multi", multi, 2 + STR_VOX * STV_COUNT);
        const in_params_t *in = &params->in;
        const float inp[5] = {(float)in->jack, in->gain, (float)in->chan, in->level, (float)in->rec};
        add_line(buf, cap, &n, "input", inp, 5);
    }
    if (synth_type_is_fm(c->type)) {
        add(buf, cap, &n, "fm %d", c->fm.algorithm);
        add_f(buf, cap, &n, c->fm.feedback);
        add(buf, cap, &n, " %u %.*s\n", (unsigned)c->fm.rel_ms, DX7_NAME_LEN, c->fm.name);
        for (int k = 0; k < DX7_OPS; k++) {
            const dx7_op_t *o = &c->fm.op[k];
            const float f[3] = {o->coarse, o->fine, o->fixed_hz};
            add(buf, cap, &n, "op %d %d", k + 1, o->level);
            for (int i = 0; i < 3; i++) add_f(buf, cap, &n, f[i]);
            add(buf, cap, &n, " %d %d %d %d %u %u %u %u", o->eg_l[0], o->eg_l[1], o->eg_l[2], o->eg_l[3], (unsigned)o->eg_t[0], (unsigned)o->eg_t[1],
                (unsigned)o->eg_t[2], (unsigned)o->eg_t[3]);
            if (o->vel || o->key) add(buf, cap, &n, " %d %d", o->vel, o->key);
            add(buf, cap, &n, "\n");
        }
        if (c->fm.bright != 0.0f || c->fm.time != 0.0f || c->fm.mute) {
            add(buf, cap, &n, "fmall %d", c->fm.mute);
            add_f(buf, cap, &n, c->fm.bright);
            add_f(buf, cap, &n, c->fm.time);
            add(buf, cap, &n, "\n");
        }
    }
    for (int i = 0; i < rack->count; i++) {
        const rack_slot_t *s = &rack->slot[i];
        int used = rack_mparam_count((module_type_t)s->type);           // its values: what it shows, and whatever else it keeps (not the zeros at the end)
        for (int k = MOD_PARAM_MAX - 1; k >= used; k--) if (s->v[k] != 0.0f) { used = k + 1; break; }
        if (s->type == MOD_MSEQ && used <= MP_MS_POOL) used = MP_MS_POOL + 1;   // (its pattern's place: the ms lines name it)
        add(buf, cap, &n, "mod %d %s %d %d %d %d %d :", s->id, rack_type_code((module_type_t)s->type), s->row, s->para, s->penv, s->tgt_id, s->tgt_param);
        for (int k = 0; k < used && k < MOD_PARAM_MAX; k++) add_f(buf, cap, &n, s->type == MOD_SAMPLER && k == MP_SM_FILE ? 0.0f : s->v[k]);   // (the file: the smp line)
        add(buf, cap, &n, "\n");
        if (s->shown[0] || s->shown[1] || s->shown[2])                           // the values its wide tile shows (R1..R3 on the map)
            add(buf, cap, &n, "show %d %d %d %d\n", s->id, s->shown[0], s->shown[1], s->shown[2]);
        char name[AUDIO_NAME_MAX];
        sampler_name(s, name, sizeof name);
        if (name[0]) add(buf, cap, &n, "smp %d %s\n", s->id, name);
        if (s->type != MOD_MSEQ) continue;
        const int pool = (int)s->v[MP_MS_POOL];
        if (pool < 0 || pool >= MS_POOL) continue;
        for (int l = 0; l < MS_LANES; l++) {
            const ms_lane_t *ln = &rack->ms[pool].lane[l];
            add(buf, cap, &n, "ms %d %d %d %d %d %d", pool, l, ln->tgt_id, ln->tgt_param, ln->linear, ln->bipolar);
            add_f(buf, cap, &n, ln->depth);
            add(buf, cap, &n, " %x :", ln->active);
            for (int k = 0; k < MS_STEPS; k++) add(buf, cap, &n, " %d", ln->val[k]);
            add(buf, cap, &n, "\n");
        }
    }
    for (int k = 0; k < rack->n_cables; k++) {                                   // the audio cables (their input last) and the targets after the first
        const rack_cable_t *c = &rack->cable[k];
        if (c->kind == CABLE_AUDIO) add(buf, cap, &n, "cable a %d %d", c->from, c->to);
        else add(buf, cap, &n, "cable m %d %d %d", c->from, c->to, c->param);
        add_f(buf, cap, &n, c->amt);
        add(buf, cap, &n, c->kind == CABLE_AUDIO && c->param ? " %d\n" : "\n", c->param);
    }
    n = macros_to_text(ui->macro, 0, SYNTH_UI_SOUND_MACROS, buf, cap, n);
    for (int a = 0; a < 2; a++) {
        char t[64];
        if (mapping_to_text(&synth_ui_joy_get(ui, false)[a], t, sizeof t)) add(buf, cap, &n, "joy %s %s\n", a ? "y" : "x", t);
    }
    if (ui->seq_link) add(buf, cap, &n, "pat %d\n", ui->seq_link);
    n = qpages_to_text(&ui->qp_sound, buf, cap, n);
    return n < cap ? n : -1;
}

/* ---------------- reading ---------------- */

static int clampi_(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

// A Saturator saved before Out / Bits / Rate (3 values: Mode, Drv as a gain 1..16, Mix). Drv becomes dB; the old Crush (3) and Decim (9),
// one effect then (4 bits, a sample held Drv times), become Lofi at 4 bits and the rate that hold gave, the gain in at 0 dB.
static void sat_upgrade(rack_slot_t *s) {
    const float x = s->v[MP_SA_DRIVE] < 1 ? 1 : s->v[MP_SA_DRIVE];
    const int mode = (int)s->v[MP_SA_MODE];
    s->v[MP_SA_DRIVE] = roundf(20.0f * log10f(x));
    if (mode == 3 || mode == 9) {
        const float every = floorf(x) < 1 ? 1 : floorf(x) > 16 ? 16 : floorf(x);
        s->v[MP_SA_MODE] = 3;
        s->v[MP_SA_DRIVE] = 0;
        s->v[MP_SA_BITS] = 4;
        s->v[MP_SA_RATE] = every > 1 ? 48000.0f / every : 48000.0f;
    }
}

// Up to `max` numbers from `s` into out; how many were there. A number that is not one (nan, inf) ends the list.
static int floats(const char *s, float *out, int max) {
    int n = 0;
    while (n < max) {
        char *end = NULL;
        const float v = strtof(s, &end);
        if (end == s || !(v == v) || v > 1e12f || v < -1e12f) break;
        out[n++] = v;
        s = end;
    }
    return n;
}

static void read_env(const char *s, env_params_t *e) {
    float v[8];
    if (floats(s, v, 8) != 8) return;
    *e = (env_params_t){v[0], v[1], v[2], v[3], v[4], v[5], v[6], v[7]};
}

static bool word(const char *line, const char *w) {
    const size_t n = strlen(w);
    return !strncmp(line, w, n) && (line[n] == ' ' || line[n] == '\n' || line[n] == '\r' || !line[n]);
}

// The rest of a line (a name, spaces allowed) into out, without the line end.
static void rest(const char *s, char *out, int n) {
    int k = 0;
    while (*s == ' ') s++;
    while (*s && *s != '\n' && *s != '\r' && k < n - 1) out[k++] = *s++;
    while (k > 0 && out[k - 1] == ' ') k--;
    out[k] = 0;
}

bool macros_from_line(macro_def_t *macro, int first, int count, const char *line) {
    int a = 0, at = 0;
    if (word(line, "mcolor")) {
        char cn[16];
        if (sscanf(line, "mcolor %d %15s", &a, cn) != 2 || a <= first || a > first + count) return true;
        for (int c = 0; c < LED_PALETTE; c++) {                   // the palette's name, any case
            const char *pn = led_palette_name(c);
            int i = 0;
            while (pn[i] && cn[i] && tolower((unsigned char)pn[i]) == tolower((unsigned char)cn[i])) i++;
            if (!pn[i] && !cn[i]) macro[a - 1].color = (uint8_t)c;
        }
        return true;
    }
    if (!word(line, "macro")) return false;
    mapping_t mp;
    if (sscanf(line, "macro %d %n", &a, &at) == 1 && at && a > first && a <= first + count && mapping_parse(line + at, &mp) &&
        synth_ui_macro_takes(a - 1, &mp.t)) mac_add(macro, a - 1, mp);       // (not twice, not past 8, no loop of macros)
    return true;
}

// A global macro drives what is there with every sound: the machine's settings, the clock, the sound macros. A sound macro anything but a
// global one. (Here, not in the UI's files: the Studio needs it without the screens.)
bool synth_ui_macro_takes(int k, const macro_t *t) {
    const int m = mac_of(t);
    if (k < SYNTH_UI_SOUND_MACROS) return m < SYNTH_UI_SOUND_MACROS;
    return (m >= 0 && m < SYNTH_UI_SOUND_MACROS) || t->kind == MACRO_CFG || t->kind == MACRO_SEQ;
}

// A Strings sound saved while its voice had a filter of its own (before ADR-059): an FL module right after the voice, at the same values;
// what drove its Cut or Res (a macro, the joystick) drives the module's.
static void strings_filter(rack_t *r, macro_def_t *macro, mapping_t *joy, const float flt[3]) {
    int at = RACK_NONE;
    if (synth_type_is_strings(r->cfg.type) && flt[0] > FILT_OFF && flt[0] < FILT_COUNT) at = rack_insert_by(r, RACK_VOICE, true, MOD_FILTER);
    if (at != RACK_NONE) { r->slot[at].v[MP_FL_TYPE] = flt[0]; r->slot[at].v[MP_FL_CUT] = flt[1]; r->slot[at].v[MP_FL_RES] = flt[2]; }
    #define OLD(t) ((t).kind == MACRO_GLOBAL && (t).prm >= P_STR_OLD_FTYPE && (t).prm <= P_STR_OLD_FRES)
    #define MOVED(t) ((macro_t){MACRO_MODULE, r->slot[at].id, (t).prm == P_STR_OLD_FCUT ? MP_FL_CUT : MP_FL_RES})
    for (int k = 0; k < SYNTH_UI_SOUND_MACROS; k++)
        for (int i = macro[k].n - 1; i >= 0; i--) {
            if (!OLD(macro[k].d[i].t)) continue;
            if (at != RACK_NONE && macro[k].d[i].t.prm != P_STR_OLD_FTYPE) macro[k].d[i].t = MOVED(macro[k].d[i].t); else mac_remove(&macro[k], i);
        }
    for (int a = 0; a < 2; a++) {
        if (!OLD(joy[a].t)) continue;
        if (at != RACK_NONE && joy[a].t.prm != P_STR_OLD_FTYPE) joy[a].t = MOVED(joy[a].t); else memset(&joy[a], 0, sizeof joy[a]);
    }
    #undef OLD
    #undef MOVED
}

#define EACH_LINE(line, txt) for (const char *line = txt; line && *line; line = strchr(line, '\n'), line = line ? line + 1 : NULL)

bool patch_from_text(rack_t *rack, synth_params_t *params, synth_ui_t *ui, char *preset, bool *edited, const char *txt) {
    bool is_patch = false;
    int version = 1;
    EACH_LINE(line, txt) if (word(line, "patch")) { is_patch = true; sscanf(line, "patch %d", &version); break; }
    if (!is_patch || version < 3) return false;              // (patch 3, ADR-054: the graph; older files are not read: no presets to keep)

    rack_t r;
    rack_clear(&r);
    synth_config_keep_machine(&r.cfg, &rack->cfg);
    synth_params_t p;
    synth_params_default(&p);
    static macro_def_t macro[SYNTH_UI_SOUND_MACROS];          // (2 KB: not on the UI task's stack; a sound loads on the UI thread only)
    mapping_t joy[2];
    qpages_t pages = {{0}};
    int link = 0;
    memset(macro, 0, sizeof macro);
    for (int k = 0; k < SYNTH_UI_SOUND_MACROS; k++) { macro[k].color = synth_ui_macro_default_color(k); macro[k].pos = ui->macro[k].pos; }   // (where they were set: kept)
    memset(joy, 0, sizeof joy);
    char from[PRESET_NAME_MAX] = "";
    int from_edited = 0;

    int type_now = SYNTH_MODULAR;
    EACH_LINE(line, txt) {
        int t = 0, v = 1, sv = SYNTH_STR_MAX_VOICES, g = 0, l = 0, f = 0;
        if (sscanf(line, "type %d voices %d strvoices %d glide %d legato %d fmpatch %d", &t, &v, &sv, &g, &l, &f) < 1) continue;
        type_now = clampi_(t, 0, SYNTH_TYPE_COUNT - 1);
        r.cfg.voices = (uint8_t)clampi_(v, 1, SYNTH_MAX_VOICES);
        r.cfg.str_voices = (uint8_t)clampi_(sv, 1, SYNTH_STR_MAX_VOICES);
        r.cfg.glide = (uint8_t)clampi_(g, 0, 255);            // (an index past the list reads as Off: synth_config_glide_ms)
        r.cfg.legato = l ? 1 : 0;
        r.cfg.fm_patch = (uint8_t)clampi_(f, 0, DX7_INIT);
        break;
    }
    EACH_LINE(line, txt) {                                    // the play mode (ADR-075): each value brought into its range
        int v[16];
        if (!word(line, "play") || sscanf(line, "play %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d", &v[0], &v[1], &v[2], &v[3], &v[4], &v[5], &v[6], &v[7],
                                          &v[8], &v[9], &v[10], &v[11], &v[12], &v[13], &v[14], &v[15]) != 16) continue;
        play_cfg_t *pl = &r.cfg.play;
        pl->mode = (uint8_t)clampi_(v[0], 0, PLAY_MODES - 1); pl->snap = (uint8_t)clampi_(v[1], 0, 3); pl->seq = v[2] ? 1 : 0;
        pl->order = (uint8_t)clampi_(v[3], 0, 5); pl->octaves = (uint8_t)clampi_(v[4], 1, 4); pl->rate = (uint8_t)clampi_(v[5], 0, PLAY_RATES - 1);
        pl->gate = (uint8_t)clampi_(v[6], 5, 100); pl->swing = (uint8_t)clampi_(v[7], 0, 75); pl->latch = v[8] ? 1 : 0;
        pl->chord = (uint8_t)clampi_(v[9], 0, PLAY_CHORDS - 1); pl->inv = (uint8_t)clampi_(v[10], 0, 3); pl->unit = v[11] ? 1 : 0;
        pl->add1 = (int8_t)clampi_(v[12], pl->unit ? -7 : -24, pl->unit ? 7 : 24); pl->add2 = (int8_t)clampi_(v[13], pl->unit ? -7 : -24, pl->unit ? 7 : 24);
        pl->echoes = (uint8_t)clampi_(v[14], 1, 8); pl->decay = (uint8_t)clampi_(v[15], 0, 90);
        break;
    }
    dx7_load_factory(&r.cfg.fm, r.cfg.fm_patch);              // (the FM lines below replace it)
    // The modules are put back as in a modular rack, whatever the type: an FM or Strings sound keeps the branches it does not play
    // (they come back with the Modular type), and the row rules are the modular ones.

    int pool_of[MS_POOL];                                     // a motion sequencer's place in the file -> its place now
    uint8_t para[RACK_MAX];
    for (int i = 0; i < MS_POOL; i++) pool_of[i] = -1;
    memset(para, 0, sizeof para);
    float flt[3] = {FILT_OFF, 0, 0};                          // the filter an old Strings sound had after its voices: type, cutoff, resonance
    EACH_LINE(line, txt) {
        float v[MOD_PARAM_MAX];
        int a = 0, b = 0, c = 0, d = 0, e = 0, f = 0, g = 0, at = 0;
        char w[16];
        if (word(line, "par")) {
            if (floats(line + 3, v, 7) == 7) {
                p.wave = (uint8_t)v[0]; p.pulse_width = v[1]; p.volume = v[2]; p.filter_type = (uint8_t)v[3]; p.cutoff_hz = v[4]; p.resonance = v[5];
                p.filter_env_amt = v[6];
            }
        } else if (word(line, "amp")) {
            read_env(line + 3, &p.amp_env);
        } else if (word(line, "fenv")) {
            read_env(line + 4, &p.filter_env);
        } else if (word(line, "str")) {
            const int got = floats(line + 3, v, 13);                  // (13: a file from before ADR-059, with the voice's own filter)
            if (got != 11 && got != 13) continue;
            str_params_t *st = &p.str;
            const float *u = got == 13 ? v + 4 : v + 3;
            st->wave = (uint8_t)clampi_((int)v[0], 0, STRW_COUNT - 1); st->osc = v[1] >= 1; st->lp_on = v[2] >= 1;
            st->detune = u[0]; st->mix = u[1]; st->pw = u[2]; st->level = u[3]; st->lp_cut = u[4]; st->lp_env = u[5]; st->lp_key = u[6];
            if (got == 11) st->lp_vel = v[10] < 0 ? 0 : v[10] > 1 ? 1 : v[10];
            else { flt[0] = v[3]; flt[1] = v[11]; flt[2] = v[12]; }
        } else if (word(line, "multi")) {
            float m[2 + STR_VOX * STV_COUNT];
            const int got = floats(line + 5, m, 2 + STR_VOX * STV_COUNT);
            str_params_t *st = &p.str;
            if (got != 10 && got != 2 + STR_VOX * STV_COUNT) continue;
            st->voices = m[0] < 1 ? 1 : m[0] > STR_VOX ? STR_VOX : roundf(m[0]);
            if (got == 10) {                                              // (before ADR-059: voices 2..4's three offsets)
                for (int k = 0; k < 3; k++) { st->cp_pit[k + 1] = m[1 + 3 * k]; st->cp_det[k + 1] = m[2 + 3 * k]; st->cp_lp[k + 1] = m[3 + 3 * k]; }
                continue;
            }
            st->mute = (uint8_t)((int)m[1] & ((1 << STR_VOX) - 1));
            for (int k = 0; k < STR_VOX; k++) {
                const float *u = &m[2 + k * STV_COUNT];
                st->cp_pit[k] = u[STV_PIT]; st->cp_det[k] = u[STV_DET]; st->cp_lp[k] = u[STV_LP];
                st->cp_lvl[k] = u[STV_LVL] < 0 ? 0 : u[STV_LVL] > 100 ? 100 : u[STV_LVL];
                st->cp_pan[k] = u[STV_PAN] < -100 ? -100 : u[STV_PAN] > 100 ? 100 : u[STV_PAN];
            }
        } else if (word(line, "input")) {
            if (floats(line + 5, v, 5) == 5) {
                in_params_t *in = &p.in;
                in->jack = v[0] >= 1 ? 1 : 0;
                in->gain = v[1] < 0 ? 0 : v[1] > 24 ? 24 : v[1];
                in->chan = (uint8_t)clampi_((int)v[2], 0, IN_CH_COUNT - 1);
                in->level = v[3] < 0 ? 0 : v[3] > 4 ? 4 : v[3];
                in->rec = v[4] >= 1 ? IN_REC_DRY : IN_REC_WET;
            }
        } else if (word(line, "fm")) {
            float fb = 0;
            unsigned rel = 0;
            if (sscanf(line, "fm %d %f %u%n", &a, &fb, &rel, &at) < 3 || !at) continue;
            r.cfg.fm.algorithm = (uint8_t)clampi_(a, 1, DX7_ALGORITHMS);
            r.cfg.fm.feedback = fb < 0 ? 0 : fb > 1 ? 1 : fb;
            r.cfg.fm.rel_ms = rel;
            memset(r.cfg.fm.name, 0, sizeof r.cfg.fm.name);
            rest(line + at, r.cfg.fm.name, DX7_NAME_LEN);
        } else if (word(line, "op")) {
            memset(v, 0, sizeof v);
            if (sscanf(line, "op %d%n", &a, &at) != 1 || a < 1 || a > DX7_OPS || floats(line + at, v, 14) < 12) continue;
            dx7_op_t *o = &r.cfg.fm.op[a - 1];
            o->level = (uint8_t)clampi_((int)v[0], 0, 99); o->coarse = v[1]; o->fine = v[2]; o->fixed_hz = v[3];
            for (int k = 0; k < 4; k++) { o->eg_l[k] = (uint8_t)clampi_((int)v[4 + k], 0, 99); o->eg_t[k] = v[8 + k] > 0 ? (uint32_t)v[8 + k] : 0; }
            o->vel = (uint8_t)clampi_((int)v[12], 0, 100); o->key = (uint8_t)clampi_((int)v[13], 0, 100);      // (a file from before: none)
        } else if (word(line, "fmall")) {                        // Mute, Bright, Time
            if (sscanf(line, "fmall %d%n", &a, &at) != 1 || floats(line + at, v, 2) != 2) continue;
            r.cfg.fm.mute = (uint8_t)(a & ((1 << DX7_OPS) - 1));
            r.cfg.fm.bright = v[0] < -1 ? -1 : v[0] > 1 ? 1 : v[0];
            r.cfg.fm.time = v[1] < -1 ? -1 : v[1] > 1 ? 1 : v[1];
        } else if (word(line, "mod")) {
            if (sscanf(line, "mod %d %15s %d %d %d %d %d :%n", &a, w, &b, &c, &d, &e, &f, &at) != 7 || !at) continue;
            int type = MOD_TYPE_COUNT;
            for (int t = 0; t < MOD_TYPE_COUNT; t++) if (!strcmp(w, rack_type_code((module_type_t)t))) type = t;
            if (type == MOD_TYPE_COUNT || b < 0 || b >= RACK_ROWS || !rack_insert_row(&r, r.count, b, (module_type_t)type)) continue;
            rack_slot_t *s = &r.slot[r.count - 1];
            if (a >= 1 && a <= 255 && rack_find(&r, a) == RACK_NONE) s->id = (uint8_t)a;       // its own id (the targets, the macros and the jumps name it)
            s->penv = (uint8_t)clampi_(d, 0, PARA_ENV_COUNT - 1);
            s->tgt_id = (uint8_t)clampi_(e, 0, 255);
            s->tgt_param = (uint8_t)clampi_(f, 0, 255);
            para[r.count - 1] = c ? 1 : 0;
            const float pool = s->v[MP_MS_POOL];
            const int got = floats(line + at, v, MOD_PARAM_MAX);
            const int file_pool = got > MP_MS_POOL ? (int)v[MP_MS_POOL] : 0;
            if (type == MOD_MSEQ && file_pool >= 0 && file_pool < MS_POOL) pool_of[file_pool] = (int)pool;
            for (int k = 0; k < got; k++) s->v[k] = v[k];
            if (type == MOD_MSEQ) s->v[MP_MS_POOL] = pool;
            if (type == MOD_SAMPLER) { s->v[MP_SM_FILE] = 0; s->v[MP_SM_SMODE + 1] = 0; }   // (the last one was Play: Song until 2026-12-27, ADR-093)
            if (type == MOD_SAT && got <= MP_SA_MIX + 1) sat_upgrade(s);
        } else if (word(line, "smp")) {
            char name[AUDIO_NAME_MAX];
            if (sscanf(line, "smp %d%n", &a, &at) != 1 || !at) continue;
            rest(line + at, name, sizeof name);
            const int slot = rack_find(&r, a);
            if (slot == RACK_NONE || r.slot[slot].type != MOD_SAMPLER || !name[0]) continue;
            const int index = audio_sample_use(name);
            r.slot[slot].v[MP_SM_FILE] = index >= 0 ? (float)(index + 1) : 0.0f;
        } else if (word(line, "ms")) {
            float depth = 0;
            unsigned active = 0;
            if (sscanf(line, "ms %d %d %d %d %d %d %f %x :%n", &a, &b, &c, &d, &e, &g, &depth, &active, &at) != 8 || !at) continue;
            if (a < 0 || a >= MS_POOL || pool_of[a] < 0 || b < 0 || b >= MS_LANES) continue;
            ms_lane_t *ln = &r.ms[pool_of[a]].lane[b];
            ln->tgt_id = (uint8_t)clampi_(c, 0, 255); ln->tgt_param = (uint8_t)clampi_(d, 0, 255);
            ln->linear = e ? 1 : 0; ln->bipolar = g ? 1 : 0; ln->depth = depth; ln->active = (uint16_t)active;
            if (floats(line + at, v, MS_STEPS) == MS_STEPS) for (int k = 0; k < MS_STEPS; k++) ln->val[k] = (uint8_t)clampi_((int)v[k], 0, 100);
        } else if (macros_from_line(macro, 0, SYNTH_UI_SOUND_MACROS, line)) {
        } else if (word(line, "pat")) {
            if (sscanf(line, "pat %d", &a) == 1 && a >= 1 && a <= SEQ_PATTERNS) link = a;
        } else if (qpages_from_line(&pages, line)) {
        } else if (word(line, "jump")) {
            // (the jump slots, gone on 2026-12-19: older files have them)
        } else if (word(line, "joy")) {
            mapping_t mp;
            if (sscanf(line, "joy %3s %n", w, &at) != 1 || !at || (strcmp(w, "x") && strcmp(w, "y")) || !mapping_parse(line + at, &mp)) continue;
            joy[w[0] == 'y'] = mp;
        } else if (word(line, "show")) {
            int p[RACK_SHOWN];
            if (sscanf(line, "show %d %d %d %d", &a, &p[0], &p[1], &p[2]) != 4) continue;
            const int si = rack_find(&r, a);
            if (si == RACK_NONE) continue;
            for (int k = 0; k < RACK_SHOWN; k++) r.slot[si].shown[k] = (uint8_t)(p[k] > 0 && p[k] <= MOD_PARAM_MAX ? p[k] : 0);
        } else if (word(line, "cable")) {
            float amt;
            rack_cable_t cb = {0};
            if (sscanf(line, "cable %3s %n", w, &at) != 1 || !at || r.n_cables >= RACK_CABLES) continue;
            if (!strcmp(w, "a") && sscanf(line + at, "%d %d %f", &a, &b, &amt) == 3) {   // (its input: 0 when not written)
                c = 0;
                sscanf(line + at, "%*d %*d %*f %d", &c);
                cb = (rack_cable_t){CABLE_AUDIO, (uint8_t)a, (uint8_t)b, (uint8_t)clampi_(c, 0, MX_INPUTS - 1), amt};
            }
            else if (!strcmp(w, "m") && sscanf(line + at, "%d %d %d %f", &a, &b, &c, &amt) == 4) cb = (rack_cable_t){CABLE_MOD, (uint8_t)a, (uint8_t)b, (uint8_t)c, amt};
            else continue;
            r.cable[r.n_cables++] = cb;                                          // (checked once every module is read)
        } else if (word(line, "from")) {
            if (sscanf(line, "from %d%n", &from_edited, &at) == 1 && at) rest(line + at, from, sizeof from);
        }
    }
    for (int k = r.n_cables - 1; k >= 0; k--)                                    // a cable to or from a module that is not in the file
        if (rack_find_end(&r, r.cable[k].from) == RACK_NONE || rack_find_end(&r, r.cable[k].to) == RACK_NONE) rack_cable_remove(&r, k);
    for (int i = 0; i < r.count; i++) {
        rack_slot_t *s = &r.slot[i];
        if (s->tgt_id && s->tgt_id != RACK_ID_VOICE && rack_find(&r, s->tgt_id) == RACK_NONE) s->tgt_id = 0;       // a target that is not in the file
        if (para[i]) rack_set_para(&r, i, true);
    }
    r.cfg.type = (uint8_t)type_now;
    strings_filter(&r, macro, joy, flt);

    *rack = r;
    *params = p;
    memcpy(ui->macro, macro, sizeof macro);
    memcpy(synth_ui_joy_set(ui, false), joy, sizeof joy);
    ui->qp_sound = pages;
    ui->seq_link = (uint8_t)link;
    memset(ui->joy_prev, 0, sizeof ui->joy_prev);
    ui->joy_fresh = -1;
    if (preset) snprintf(preset, PRESET_NAME_MAX, "%s", from);
    if (edited) *edited = from_edited != 0;
    return true;
}

/* ---------------- the hash ---------------- */

static uint32_t fnv(uint32_t h, const void *data, size_t n) {
    const uint8_t *b = (const uint8_t *)data;
    for (size_t i = 0; i < n; i++) h = (h ^ b[i]) * 16777619u;
    return h;
}
#define H(x) h = fnv(h, &(x), sizeof(x))

uint32_t macros_hash(const macro_def_t *macro, int first, int count) {
    uint32_t h = 2166136261u;
    for (int k = first; k < first + count; k++) {
        const macro_def_t *m = &macro[k];
        H(m->n); H(m->color);
        h = fnv(h, m->d, sizeof m->d[0] * (size_t)(m->n < SYNTH_UI_MACRO_DESTS ? m->n : SYNTH_UI_MACRO_DESTS));
    }
    return h;
}

uint32_t patch_hash(const rack_t *rack, const synth_params_t *params, const synth_ui_t *ui) {
    uint32_t h = 2166136261u;
    const synth_config_t *c = &rack->cfg;
    H(c->type); H(c->voices); H(c->str_voices); H(c->glide); H(c->legato); H(c->fm_patch);
    H(c->play.mode); H(c->play.snap); H(c->play.seq); H(c->play.order); H(c->play.octaves); H(c->play.rate); H(c->play.gate); H(c->play.swing);
    H(c->play.latch); H(c->play.chord); H(c->play.inv); H(c->play.unit); H(c->play.add1); H(c->play.add2); H(c->play.echoes); H(c->play.decay);
    H(params->wave); H(params->pulse_width); H(params->volume); H(params->filter_type); H(params->cutoff_hz); H(params->resonance);
    H(params->filter_env_amt); H(params->amp_env); H(params->filter_env); H(params->str);
    H(params->in.jack); H(params->in.chan); H(params->in.rec); H(params->in.gain); H(params->in.level);   // (by field: the struct has a hole)
    if (synth_type_is_fm(c->type)) {
        H(c->fm.algorithm); H(c->fm.feedback); H(c->fm.rel_ms);
        h = fnv(h, c->fm.name, strnlen(c->fm.name, DX7_NAME_LEN));
        for (int k = 0; k < DX7_OPS; k++) { const dx7_op_t *o = &c->fm.op[k]; H(o->level); H(o->coarse); H(o->fine); H(o->fixed_hz); H(o->eg_l); H(o->eg_t); H(o->vel); H(o->key); }
        H(c->fm.bright); H(c->fm.time); H(c->fm.mute);
    }
    for (int i = 0; i < rack->count; i++) {
        const rack_slot_t *s = &rack->slot[i];
        H(s->type); H(s->id); H(s->tgt_id); H(s->tgt_param); H(s->row); H(s->para); H(s->penv); H(s->shown);
        if (s->type == MOD_SAMPLER) {                           // its file by name: the catalog index is not the same at the next start
            char name[AUDIO_NAME_MAX];
            sampler_name(s, name, sizeof name);
            h = fnv(h, name, strlen(name));
            h = fnv(h, &s->v[MP_SM_FILE + 1], sizeof s->v - (MP_SM_FILE + 1) * sizeof s->v[0]);
            continue;
        }
        H(s->v);
        if (s->type != MOD_MSEQ || s->v[MP_MS_POOL] < 0 || s->v[MP_MS_POOL] >= MS_POOL) continue;
        const ms_pattern_t *m = &rack->ms[(int)s->v[MP_MS_POOL]];
        for (int l = 0; l < MS_LANES; l++) { const ms_lane_t *ln = &m->lane[l]; H(ln->val); H(ln->active); H(ln->tgt_id); H(ln->tgt_param); H(ln->linear); H(ln->bipolar); H(ln->depth); }
    }
    for (int k = 0; k < rack->n_cables; k++) {                 // (by field: the struct has a hole; since ADR-054 the whole audio path)
        const rack_cable_t *cb = &rack->cable[k];
        H(cb->kind); H(cb->from); H(cb->to); H(cb->param); H(cb->amt);
    }
    const uint32_t mh = macros_hash(ui->macro, 0, SYNTH_UI_SOUND_MACROS);
    H(mh);
    H(synth_ui_joy_get(ui, false)[0]); H(synth_ui_joy_get(ui, false)[1]); H(ui->seq_link); H(ui->qp_sound);
    return h;
}

/* ---------------- files ---------------- */

bool preset_file(const char *name, char *out, int n) {
    const int len = snprintf(out, (size_t)n, STORAGE_DIR_PRESETS "/%s" PRESET_EXT, name);
    return len > 0 && len < n;
}

void patch_engine_file(int type, char *out, int n) {
    int k = snprintf(out, (size_t)n, STORAGE_DIR_CONFIG "/synth_");
    for (const char *s = synth_type_name((synth_type_t)type); *s && k < n - 5; s++) out[k++] = (char)tolower((unsigned char)*s);
    snprintf(out + k, (size_t)(n - k), ".cfg");
}

bool patch_save(const char *file, const rack_t *rack, const synth_params_t *params, const synth_ui_t *ui, bool state, const char *preset,
                bool edited, bool *too_big) {
    const int n = patch_to_text(rack, params, ui, state, preset, edited, g_buf, STORAGE_FILE_MAX);
    if (too_big) *too_big = n < 0;
    return n >= 0 && storage_write(file, g_buf, n);
}

bool patch_load(const char *file, rack_t *rack, synth_params_t *params, synth_ui_t *ui, char *preset, bool *edited) {
    return storage_read(file, g_buf, STORAGE_FILE_MAX) >= 0 && patch_from_text(rack, params, ui, preset, edited, g_buf);
}
