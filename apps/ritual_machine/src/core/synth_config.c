#include "core/synth_config.h"
#include <stdio.h>
#include <stdlib.h>

static const char *const type_names[SYNTH_TYPE_COUNT] = {"Modular", "FM", "Strings", "Input"};

static const int glide_ms[] = {0, 25, 50, 100, 200, 400, 800};
#define GLIDE_STEPS ((int)(sizeof glide_ms / sizeof glide_ms[0]))
#define SPEAKER_STEPS 20                   // 5 % each
#define VOLUME_STEPS_PER_UNIT 20           // 0.05 each

static const char *const labels[CFGP_GENERAL_COUNT] = {"Type", "Patch", "Voices", "Glide", "Legato", "Vol", "Out", "Spk", "Knob", "LEDs", "Limit", "Clock", "Menus"};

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
    c->limit_db = from->limit_db; c->clock_ext = from->clock_ext; c->menu_list = from->menu_list;
}

const char *synth_type_name(synth_type_t t) { return type_names[t]; }
const char *synth_config_label(cfg_param_id_t id) { return labels[id]; }

int synth_config_voices(const synth_config_t *c) { return synth_type_is_input(c->type) ? 1 : synth_type_is_strings(c->type) ? c->str_voices : c->voices; }
bool synth_config_is_mono(const synth_config_t *c) { return !synth_type_is_strings(c->type) && !synth_type_is_input(c->type) && c->voices <= 1; }
int synth_config_speaker_pct(const synth_config_t *c) { return (c->speaker > SPEAKER_STEPS ? SPEAKER_STEPS : c->speaker) * 5; }
int synth_config_glide_ms(const synth_config_t *c) { return synth_config_is_mono(c) ? glide_ms[c->glide < GLIDE_STEPS ? c->glide : 0] : 0; }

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
    case CFGP_CLOCK:
        v = c->clock_ext + dir;
        if (v < 0 || v > 1) return CFG_UNCHANGED;
        c->clock_ext = (uint8_t)v;
        return CFG_LIVE;
    default: return CFG_UNCHANGED;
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
    default: out[0] = 0;
    }
}
