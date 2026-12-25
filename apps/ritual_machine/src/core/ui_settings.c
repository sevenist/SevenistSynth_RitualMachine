#include "core/ui_settings.h"
#include "core/keyboard.h"
#include "core/led_roles.h"
#include "core/patch.h"
#include <stdio.h>
#include <string.h>

// What is saved, field by field (compared by field, not with memcmp).
typedef struct {
    uint8_t     knob_mode;
    unsigned    leds_rev;       // the key LED colours (core/led_roles.h)
    float       volume;         // the GENERAL tab's machine settings: master volume, output (mono / stereo), speaker level
    uint8_t     mono, speaker;
    uint8_t     led_pct;        // the LEDs' brightness
    uint8_t     limit_db;       // the output limiter
    uint8_t     clock_ext;      // the clock from MIDI IN
    uint8_t     menu_list;      // the menus as lists
    uint8_t     sleep_min;      // sleep mode's idle minutes
    scl_keys_t  kb;
    uint32_t    macros;         // the global macros' hash
} saved_t;

static saved_t g_saved;
static bool    g_have_saved;

#define GM_FIRST SYNTH_UI_SOUND_MACROS
#define GM_COUNT (SYNTH_UI_MACROS - SYNTH_UI_SOUND_MACROS)

static void capture(const synth_ui_t *ui, const rack_t *rack, saved_t *s) {
    s->knob_mode = rack->cfg.knob_mode;
    s->leds_rev = led_roles_rev();
    s->volume = rack->cfg.volume;
    s->mono = rack->cfg.mono;
    s->speaker = rack->cfg.speaker;
    s->led_pct = rack->cfg.led_pct;
    s->limit_db = rack->cfg.limit_db;
    s->clock_ext = rack->cfg.clock_ext;
    s->menu_list = rack->cfg.menu_list;
    s->sleep_min = rack->cfg.sleep_min;
    s->kb = *keyboard();
    s->macros = macros_hash(ui->macro, GM_FIRST, GM_COUNT);
}

static bool same(const saved_t *a, const saved_t *b) {
    return a->knob_mode == b->knob_mode && a->leds_rev == b->leds_rev && a->volume == b->volume && a->mono == b->mono && a->speaker == b->speaker &&
           a->led_pct == b->led_pct && a->limit_db == b->limit_db && a->clock_ext == b->clock_ext && a->menu_list == b->menu_list && a->sleep_min == b->sleep_min && !memcmp(&a->kb, &b->kb, sizeof a->kb) && a->macros == b->macros;       // (scl_keys_t: four bytes)
}

int ui_settings_to_text(const synth_ui_t *ui, const rack_t *rack, char *buf, int cap) {
    int n = snprintf(buf, (size_t)cap, "# SevenCore UI settings (ui.cfg)\nknob %s\nvol %g\nout %s\nspk %d\nbright %d\nlimit %d\nclock %s\nmenus %s\nsleep %d\n", rack->cfg.knob_mode ? "direct" : "catch",
                     (double)rack->cfg.volume, rack->cfg.mono ? "mono" : "stereo", rack->cfg.speaker, rack->cfg.led_pct, rack->cfg.limit_db,
                     rack->cfg.clock_ext ? "ext" : "int", rack->cfg.menu_list ? "list" : "pie", rack->cfg.sleep_min);
    if (n < cap) n += scl_to_text(keyboard(), buf + n, cap - n);
    n = macros_to_text(ui->macro, GM_FIRST, GM_COUNT, buf, cap, n);
    if (n < cap) n += led_roles_to_text(buf + n, cap - n);
    return n < cap ? n : cap - 1;
}

static bool keyboard_line(const char *line) {
    scl_keys_t k = *keyboard();
    if (!scl_from_line(&k, line)) return false;
    keyboard_set(k);
    return true;
}

bool ui_settings_from_text(synth_ui_t *ui, rack_t *rack, const char *txt) {
    bool any = false;
    int knob_mode = rack->cfg.knob_mode, mono = rack->cfg.mono, speaker = rack->cfg.speaker, led_pct = rack->cfg.led_pct, limit_db = rack->cfg.limit_db, a = 0;
    float volume = rack->cfg.volume;
    int clock_ext = rack->cfg.clock_ext, menu_list = rack->cfg.menu_list;
    int sleep_min = rack->cfg.sleep_min;
    bool leds = false;
    for (const char *line = txt; line && *line; line = strchr(line, '\n'), line = line ? line + 1 : NULL) {
        char w1[16], w2[16];
        const int got = sscanf(line, "%15s %15s", w1, w2);
        if (got >= 1 && !strcmp(w1, "leds")) {
            leds = any = true;
        } else if (got >= 2 && !strcmp(w1, "vol")) {                 // the machine's settings of the GENERAL tab
            float v = 0;
            if (sscanf(w2, "%f", &v) == 1 && v >= 0.0f && v <= 2.0f) { volume = v; any = true; }
        } else if (got >= 2 && !strcmp(w1, "out")) {
            if (!strcmp(w2, "mono")) { mono = 1; any = true; }
            else if (!strcmp(w2, "stereo")) { mono = 0; any = true; }
        } else if (got >= 2 && !strcmp(w1, "spk")) {
            if (sscanf(w2, "%d", &a) == 1 && a >= 0 && a <= 20) { speaker = a; any = true; }
        } else if (got >= 2 && !strcmp(w1, "bright")) {              // the LEDs' brightness
            if (sscanf(w2, "%d", &a) == 1 && a >= 0 && a <= 100) { led_pct = synth_config_led_level(a); any = true; }
        } else if (got >= 2 && !strcmp(w1, "limit")) {              // the output limiter's drive (dB, a multiple of 3)
            if (sscanf(w2, "%d", &a) == 1 && a >= 0 && a <= SYNTH_LIMIT_MAX_DB) { limit_db = a / 3 * 3; any = true; }
        } else if (got >= 2 && !strcmp(w1, "clock")) {
            if (!strcmp(w2, "int")) { clock_ext = 0; any = true; }
            else if (!strcmp(w2, "ext")) { clock_ext = 1; any = true; }
        } else if (got >= 2 && !strcmp(w1, "menus")) {
            if (!strcmp(w2, "pie")) { menu_list = 0; any = true; }
            else if (!strcmp(w2, "list")) { menu_list = 1; any = true; }
        } else if (got >= 2 && !strcmp(w1, "sleep")) {               // sleep mode's idle minutes (0 = never)
            if (sscanf(w2, "%d", &a) == 1 && a >= 0 && a <= 255) { sleep_min = synth_config_sleep_step(a, 0); any = true; }
        } else if (got >= 2 && !strcmp(w1, "knob")) {
            if (!strcmp(w2, "catch")) { knob_mode = 0; any = true; }
            else if (!strcmp(w2, "direct")) { knob_mode = 1; any = true; }
        }
    }
    if (!any) return false;                                      // not a settings file
    rack->cfg.knob_mode = (uint8_t)knob_mode;
    rack->cfg.volume = volume;
    rack->cfg.mono = (uint8_t)mono;
    rack->cfg.speaker = (uint8_t)speaker;
    rack->cfg.led_pct = (uint8_t)led_pct;
    rack->cfg.limit_db = (uint8_t)limit_db;
    rack->cfg.clock_ext = (uint8_t)clock_ext;
    rack->cfg.menu_list = (uint8_t)menu_list;
    rack->cfg.sleep_min = (uint8_t)sleep_min;
    keyboard_set((scl_keys_t){0, 0, 0, 0});                     // (these lines list what is set: the rest is at its default)
    for (int k = GM_FIRST; k < SYNTH_UI_MACROS; k++) { ui->macro[k].n = 0; ui->macro[k].color = synth_ui_macro_default_color(k); }
    if (leds) led_roles_from_text_begin();
    for (const char *line = txt; line && *line; line = strchr(line, '\n'), line = line ? line + 1 : NULL)
        if (!keyboard_line(line) && !macros_from_line(ui->macro, GM_FIRST, GM_COUNT, line) && leds) led_roles_from_line(line);
    return true;
}

#define g_buf g_storage_buf                      // the shared settings buffer (hal_storage.h)

bool ui_settings_load(synth_ui_t *ui, rack_t *rack) {
    const bool ok = storage_read(UI_SETTINGS_FILE, g_buf, STORAGE_FILE_MAX) >= 0 && ui_settings_from_text(ui, rack, g_buf);
    capture(ui, rack, &g_saved);                                 // loaded, or nothing to load: the current state is the reference
    g_have_saved = true;
    return ok;
}

bool ui_settings_save(const synth_ui_t *ui, const rack_t *rack) {
    const int n = ui_settings_to_text(ui, rack, g_buf, STORAGE_FILE_MAX);
    if (!storage_write(UI_SETTINGS_FILE, g_buf, n)) return false;
    capture(ui, rack, &g_saved);
    g_have_saved = true;
    return true;
}

bool ui_settings_changed(const synth_ui_t *ui, const rack_t *rack) {
    if (!g_have_saved) return false;
    saved_t now;
    capture(ui, rack, &now);
    return !same(&now, &g_saved);
}
