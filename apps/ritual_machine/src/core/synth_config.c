#include "core/synth_config.h"
#include <stdio.h>
#include <stdlib.h>

static const char *const type_names[SYNTH_TYPE_COUNT] = {"Modular", "FM", "Strings", "Input"};

static const int glide_ms[] = {0, 25, 50, 100, 200, 400, 800};
#define GLIDE_STEPS ((int)(sizeof glide_ms / sizeof glide_ms[0]))
#define SPEAKER_STEPS 20                   // 5 % each
#define VOLUME_STEPS_PER_UNIT 20           // 0.05 each

static const char *const labels[CFGP_GENERAL_COUNT] = {"Type", "Patch", "Voices", "Glide", "Legato", "Vol", "Out", "Spk", "Knob", "LEDs", "Limit", "Clock", "Menus",
    "Play", "Snap", "SeqIn", "Order", "Oct", "Rate", "Gate", "Swing", "Latch", "Chord", "Inv", "Unit", "Add1", "Add2", "Echoes", "Decay", "Sleep"};

static const char *const play_names[PLAY_MODES] = {"Off", "Arp", "Chord", "Harm", "Echo"};
static const char *const snap_names[4] = {"Off", "Near", "Down", "Up"};
static const char *const order_names[6] = {"Up", "Down", "Up/Dn", "Random", "Played", "Chords"};
// By the engine's number (SeqRate); the Rate row steps through them by length (the saved numbers are older than the slow rates)
static const char *const rate_names[PLAY_RATES] = {"1/8", "1/8T", "1/16", "1/16T", "1/32", "1/2", "1/2T", "1/4", "1/4T"};
static const uint8_t rate_slow_to_fast[PLAY_RATES] = {5, 6, 7, 8, 0, 1, 2, 3, 4};
static const char *const chord_names[PLAY_CHORDS] = {"Maj", "Min", "Dim", "Aug", "Sus2", "Sus4", "5", "6", "Min6", "7", "Maj7", "Min7", "m7b5", "Dim7", "Triad", "7th"};
static const char *const inv_names[4] = {"Root", "1st", "2nd", "3rd"};
static const char *const degree_names[8] = {"Off", "2nd", "3rd", "4th", "5th", "6th", "7th", "8ve"};
static const uint8_t degree_semis[8] = {0, 2, 4, 5, 7, 9, 11, 12};              // (a step of the scale, in semitones, when no scale is set: C major)

void synth_config_play_init(play_cfg_t *p) {
    *p = (play_cfg_t){.mode = PLAY_OFF, .snap = 0, .seq = 0, .order = 0, .octaves = 1, .rate = 2, .gate = 70, .swing = 0, .latch = 0, .chord = 0,
                      .inv = 0, .unit = 0, .add1 = 4, .add2 = 7, .echoes = 3, .decay = 30};
}

void synth_config_init(synth_config_t *c) {
    c->type = SYNTH_MODULAR;
    c->fm_patch = 0;
    c->voices = 1;                         // mono: one real voice, the full budget for one patch (ADR-036; Voices = 1 is mono, ADR-041)
    c->str_voices = SYNTH_STR_MAX_VOICES;
    c->glide = 0;
    c->legato = 0;
    c->volume = 1.0f;
    c->knob_mode = 0;
    c->mono = 1;
    c->led_pct = 100;
    c->limit_db = SYNTH_LIMIT_DEFAULT_DB;
    c->clock_ext = 0;
    c->menu_list = 0;
    c->sleep_min = SYNTH_SLEEP_DEFAULT_MIN;
    synth_config_play_init(&c->play);
#ifdef DEV_SPEAKER_DEFAULT
    c->speaker = DEV_SPEAKER_DEFAULT;      // dev only (platformio.ini): 0 = the speaker starts off while testing with headphones
#else
    c->speaker = SPEAKER_STEPS;            // full: the level the board had before this setting existed
#endif
    dx7_load_factory(&c->fm, 0);
}

static const struct { uint8_t pct; const char *name; } led_levels[] = {{20, "Eco"}, {40, "Low"}, {60, "Medium"}, {100, "High"}};
#define LED_LEVELS ((int)(sizeof led_levels / sizeof led_levels[0]))
static int led_index(int pct) {                                  // (halfway: the brighter one)
    int best = 0;
    for (int i = 1; i < LED_LEVELS; i++) if (abs(led_levels[i].pct - pct) <= abs(led_levels[best].pct - pct)) best = i;
    return best;
}
int synth_config_led_level(int pct) { return led_levels[led_index(pct)].pct; }

void synth_config_keep_machine(synth_config_t *c, const synth_config_t *from) {
    c->volume = from->volume; c->mono = from->mono; c->speaker = from->speaker; c->knob_mode = from->knob_mode; c->led_pct = from->led_pct;
    c->limit_db = from->limit_db; c->clock_ext = from->clock_ext; c->menu_list = from->menu_list; c->sleep_min = from->sleep_min;
}

static const uint8_t sleep_mins[] = {0, 1, 2, 5, 10, 15, 30, 60};
#define SLEEP_STEPS ((int)(sizeof sleep_mins / sizeof sleep_mins[0]))
int synth_config_sleep_step(int minutes, int dir) {
    int at = 0;
    for (int i = 0; i < SLEEP_STEPS; i++) if (sleep_mins[i] <= minutes) at = i;       // (a value between two steps counts as the lower)
    at += dir;
    return at < 0 || at >= SLEEP_STEPS ? minutes : sleep_mins[at];
}

const char *synth_type_name(synth_type_t t) { return type_names[t]; }
const char *synth_config_label(cfg_param_id_t id) { return labels[id]; }

int synth_config_voices(const synth_config_t *c) { return synth_type_is_input(c->type) ? 1 : synth_type_is_strings(c->type) ? c->str_voices : c->voices; }
bool synth_config_is_mono(const synth_config_t *c) { return !synth_type_is_strings(c->type) && !synth_type_is_input(c->type) && c->voices <= 1; }
int synth_config_speaker_pct(const synth_config_t *c) { return (c->speaker > SPEAKER_STEPS ? SPEAKER_STEPS : c->speaker) * 5; }
int synth_config_glide_ms(const synth_config_t *c) { return synth_config_is_mono(c) ? glide_ms[c->glide < GLIDE_STEPS ? c->glide : 0] : 0; }

// One step of a play setting: true when it changed. A value stops at its ends.
static bool step_to(uint8_t *x, int dir, int lo, int hi, int step) {
    const int v = *x + dir * step;
    if (v < lo || v > hi) return false;
    *x = (uint8_t)v;
    return true;
}
static bool step_signed(int8_t *x, int dir, int lo, int hi) {
    const int v = *x + dir;
    if (v < lo || v > hi) return false;
    *x = (int8_t)v;
    return true;
}
static bool step_rate(uint8_t *x, int dir) {
    int at = 0;
    for (int i = 0; i < PLAY_RATES; i++) if (rate_slow_to_fast[i] == *x) at = i;
    const int to = at + dir;
    if (to < 0 || to >= PLAY_RATES) return false;
    *x = rate_slow_to_fast[to];
    return true;
}
static bool play_adjust(play_cfg_t *p, cfg_param_id_t id, int dir) {
    switch (id) {
    case CFGP_PLAY:        return step_to(&p->mode, dir, 0, PLAY_MODES - 1, 1);
    case CFGP_SNAP:        return step_to(&p->snap, dir, 0, 3, 1);
    case CFGP_PLAY_SEQ:    return step_to(&p->seq, dir, 0, 1, 1);
    case CFGP_ARP_ORDER:   return step_to(&p->order, dir, 0, 5, 1);
    case CFGP_ARP_OCT:     return step_to(&p->octaves, dir, 1, 4, 1);
    case CFGP_PLAY_RATE:   return step_rate(&p->rate, dir);
    case CFGP_PLAY_GATE:   return step_to(&p->gate, dir, 5, 100, 5);
    case CFGP_ARP_SWING:   return step_to(&p->swing, dir, 0, 75, 5);
    case CFGP_ARP_LATCH:   return step_to(&p->latch, dir, 0, 1, 1);
    case CFGP_CHORD:       return step_to(&p->chord, dir, 0, PLAY_CHORDS - 1, 1);
    case CFGP_CHORD_INV:   return step_to(&p->inv, dir, 0, 3, 1);
    case CFGP_HARM_UNIT: {                                    // the notes added keep their place in the other unit
        if (!step_to(&p->unit, dir, 0, 1, 1)) return false;
        int8_t *a[2] = {&p->add1, &p->add2};
        for (int k = 0; k < 2; k++) {
            const int x = *a[k], m = x < 0 ? -x : x;
            int out = m;
            if (p->unit) {                                   // semitones -> the nearest step of the scale
                int best = 0;
                for (int d = 1; d < 8; d++) if (abs(degree_semis[d] - m) < abs(degree_semis[best] - m)) best = d;
                out = best;
            } else out = degree_semis[m & 7];                // steps -> semitones
            *a[k] = (int8_t)(x < 0 ? -out : out);
        }
        return true;
    }
    case CFGP_HARM_1:      return step_signed(&p->add1, dir, p->unit ? -7 : -24, p->unit ? 7 : 24);
    case CFGP_HARM_2:      return step_signed(&p->add2, dir, p->unit ? -7 : -24, p->unit ? 7 : 24);
    case CFGP_ECHOES:      return step_to(&p->echoes, dir, 1, 8, 1);
    case CFGP_ECHO_DECAY:  return step_to(&p->decay, dir, 0, 90, 5);
    default:               return false;
    }
}

static void interval_format(const play_cfg_t *p, int v, char *out, size_t n) {
    if (v == 0) { snprintf(out, n, "Off"); return; }
    if (p->unit) snprintf(out, n, "%s%s", v < 0 ? "-" : "", degree_names[(v < 0 ? -v : v) & 7]);
    else snprintf(out, n, "%+d st", v);
}

cfg_effect_t synth_config_adjust(synth_config_t *c, cfg_param_id_t id, int dir) {
    int v;
    switch (id) {
    case CFGP_TYPE:
        v = c->type + dir;
        if (v < 0 || v >= SYNTH_TYPE_COUNT) return CFG_UNCHANGED;
        c->type = (uint8_t)v;
        return CFG_REBUILD;
    case CFGP_PATCH:
        v = c->fm_patch + dir;
        if (v < 0 || v > DX7_INIT) return CFG_UNCHANGED;          // (INIT after the 128)
        c->fm_patch = (uint8_t)v;
        dx7_load_factory(&c->fm, v);                             // a new patch discards the edits
        return CFG_LIVE;                                         // the FM voices just get the new parameters
    case CFGP_GLIDE:
        v = c->glide + dir;
        if (v < 0 || v >= GLIDE_STEPS) return CFG_UNCHANGED;
        c->glide = (uint8_t)v;
        return CFG_LIVE;
    case CFGP_LEGATO:
        v = c->legato + dir;
        if (v < 0 || v > 1) return CFG_UNCHANGED;
        c->legato = (uint8_t)v;
        return CFG_LIVE;
    case CFGP_VOICES: {
        if (synth_type_is_input(c->type)) return CFG_UNCHANGED;   // (no voices)
        uint8_t *nv = synth_type_is_strings(c->type) ? &c->str_voices : &c->voices;
        v = *nv + dir;
        if (v < 1 || v > (synth_type_is_strings(c->type) ? SYNTH_STR_MAX_VOICES : SYNTH_MAX_VOICES)) return CFG_UNCHANGED;
        *nv = (uint8_t)v;
        return CFG_REBUILD;
    }
    case CFGP_VOLUME: {                                          // 0..2 in steps of 0.05, counted as an integer: adding 0.05 drifted, so the knob walk saw 41 steps
        v = (int)(c->volume * VOLUME_STEPS_PER_UNIT + 0.5f) + dir;
        if (v < 0 || v > 2 * VOLUME_STEPS_PER_UNIT) return CFG_UNCHANGED;
        c->volume = (float)v / VOLUME_STEPS_PER_UNIT;
        return CFG_LIVE;
    }
    case CFGP_OUTPUT:
        v = c->mono + dir;
        if (v < 0 || v > 1) return CFG_UNCHANGED;
        c->mono = (uint8_t)v;
        return CFG_LIVE;
    case CFGP_KNOB_MODE:
        v = c->knob_mode + dir;
        if (v < 0 || v > 1) return CFG_UNCHANGED;
        c->knob_mode = (uint8_t)v;
        return CFG_LIVE;
    case CFGP_LEDS:
        v = led_index(c->led_pct) + dir;
        if (v < 0 || v >= LED_LEVELS) return CFG_UNCHANGED;
        c->led_pct = led_levels[v].pct;
        return CFG_LIVE;
    case CFGP_LIMIT:
        v = c->limit_db / 3 + dir;
        if (v < 0 || v > SYNTH_LIMIT_MAX_DB / 3) return CFG_UNCHANGED;
        c->limit_db = (uint8_t)(v * 3);
        return CFG_LIVE;
    case CFGP_SPEAKER:
        v = c->speaker + dir;
        if (v < 0 || v > SPEAKER_STEPS) return CFG_UNCHANGED;
        c->speaker = (uint8_t)v;
        return CFG_LIVE;
    case CFGP_MENUS:
        v = c->menu_list + dir;
        if (v < 0 || v > 1) return CFG_UNCHANGED;
        c->menu_list = (uint8_t)v;
        return CFG_LIVE;
    case CFGP_SLEEP:
        v = synth_config_sleep_step(c->sleep_min, dir);
        if (v == c->sleep_min) return CFG_UNCHANGED;
        c->sleep_min = (uint8_t)v;
        return CFG_LIVE;
    case CFGP_CLOCK:
        v = c->clock_ext + dir;
        if (v < 0 || v > 1) return CFG_UNCHANGED;
        c->clock_ext = (uint8_t)v;
        return CFG_LIVE;
    default: return play_adjust(&c->play, id, dir) ? CFG_LIVE : CFG_UNCHANGED;
    }
}

void synth_config_format(const synth_config_t *c, cfg_param_id_t id, char *out, size_t n) {
    switch (id) {
    case CFGP_TYPE:   snprintf(out, n, "%s", type_names[c->type < SYNTH_TYPE_COUNT ? c->type : 0]); break;
    case CFGP_PATCH:  if (c->fm_patch == DX7_INIT) snprintf(out, n, "INIT"); else snprintf(out, n, "DX7 %03d", c->fm_patch + 1); break;
    case CFGP_VOICES: snprintf(out, n, "%d", synth_config_voices(c)); break;
    case CFGP_GLIDE:  if (c->glide == 0) snprintf(out, n, "Off"); else snprintf(out, n, "%d ms", glide_ms[c->glide < GLIDE_STEPS ? c->glide : 0]); break;
    case CFGP_LEGATO: snprintf(out, n, "%s", c->legato ? "On" : "Off"); break;
    case CFGP_VOLUME: snprintf(out, n, "%.2f", c->volume); break;
    case CFGP_OUTPUT: snprintf(out, n, "%s", c->mono ? "Mono" : "Stereo"); break;
    case CFGP_SPEAKER: if (c->speaker == 0) snprintf(out, n, "Off"); else snprintf(out, n, "%d%%", synth_config_speaker_pct(c)); break;
    case CFGP_KNOB_MODE: snprintf(out, n, "%s", c->knob_mode ? "Direct" : "Catch"); break;
    case CFGP_LEDS: snprintf(out, n, "%s", led_levels[led_index(c->led_pct)].name); break;
    case CFGP_LIMIT: if (c->limit_db == 0) snprintf(out, n, "Off"); else snprintf(out, n, "+%d dB", c->limit_db); break;
    case CFGP_CLOCK: snprintf(out, n, "%s", c->clock_ext ? "Ext" : "Int"); break;
    case CFGP_MENUS: snprintf(out, n, "%s", c->menu_list ? "List" : "Pie"); break;
    case CFGP_SLEEP: if (c->sleep_min == 0) snprintf(out, n, "Off"); else snprintf(out, n, "%d min", c->sleep_min); break;
    case CFGP_PLAY:  snprintf(out, n, "%s", play_names[c->play.mode % PLAY_MODES]); break;
    case CFGP_SNAP:  snprintf(out, n, "%s", snap_names[c->play.snap & 3]); break;
    case CFGP_PLAY_SEQ: snprintf(out, n, "%s", c->play.seq ? "On" : "Off"); break;
    case CFGP_ARP_ORDER: snprintf(out, n, "%s", order_names[c->play.order % 6]); break;
    case CFGP_ARP_OCT: snprintf(out, n, "%d", c->play.octaves); break;
    case CFGP_PLAY_RATE: snprintf(out, n, "%s", rate_names[c->play.rate % PLAY_RATES]); break;
    case CFGP_PLAY_GATE: snprintf(out, n, "%d%%", c->play.gate); break;
    case CFGP_ARP_SWING: snprintf(out, n, "%d%%", c->play.swing); break;
    case CFGP_ARP_LATCH: snprintf(out, n, "%s", c->play.latch ? "On" : "Off"); break;
    case CFGP_CHORD: snprintf(out, n, "%s", chord_names[c->play.chord % PLAY_CHORDS]); break;
    case CFGP_CHORD_INV: snprintf(out, n, "%s", inv_names[c->play.inv & 3]); break;
    case CFGP_HARM_UNIT: snprintf(out, n, "%s", c->play.unit ? "In key" : "Semi"); break;
    case CFGP_HARM_1: interval_format(&c->play, c->play.add1, out, n); break;
    case CFGP_HARM_2: interval_format(&c->play, c->play.add2, out, n); break;
    case CFGP_ECHOES: snprintf(out, n, "%d", c->play.echoes); break;
    case CFGP_ECHO_DECAY: snprintf(out, n, "%d%%", c->play.decay); break;
    default: out[0] = 0;
    }
}

const char *synth_config_play_hint(const synth_config_t *c, cfg_param_id_t id) {
    switch (id) {
    case CFGP_PLAY:       return c->play.mode == PLAY_ARP ? "held keys one after the other" : c->play.mode == PLAY_CHORD ? "one key plays a chord"
                                : c->play.mode == PLAY_HARM ? "a key plus notes at intervals" : c->play.mode == PLAY_DELAY ? "each note repeats, quieter" : "keys play their own note";
    case CFGP_SNAP:       return c->play.snap ? "notes move into the keyboard's scale" : "notes as played";
    case CFGP_PLAY_SEQ:   return c->play.seq ? "the sequencer's notes too" : "the keys and MIDI only";
    case CFGP_ARP_LATCH:  return c->play.latch ? "keys stay on until the next chord" : "stops when the keys go";
    case CFGP_HARM_UNIT:  return c->play.unit ? "steps of the keyboard's scale" : "semitones";
    default:              return "";
    }
}
