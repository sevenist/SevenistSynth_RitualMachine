// The MACHINE tab (SETUP view; apps/ritual_machine/docs/DESIGN.md ADR-046 decision 4: Out, Spk and Knob came from SOUND): the machine's own settings, the
// output, the speaker, the knobs' mode, the LEDs' brightness, the output limiter (Limit: Off, +3 .. +12 dB), the clock (Int, or Ext: MIDI IN), the action menus (Pie or List), Sleep (the idle time until sleep mode, app_sleep.c) and Sleep now, Import (the card's import folder: converts what is in it, app_import.c; Stop while it
// runs) and Storage (the USB card reader: the app asks, saves everything, then restarts). A tall screen: rows of the full width, under
// them a card that says what the focused row does (ui_card) and the battery; a short one: the list on the left, on the right the battery,
// on the buttons what they do. A declarative screen (see ui_screen.h).
#include "core/ui_screen.h"
#include "core/ui_widgets.h"
#include "hal/hal_power.h"
#include <stdio.h>

// arg = the setting (cfg_param_id_t); all change live.
static const char *cfg_label(const ui_ctx_t *c) { return synth_config_label((cfg_param_id_t)c->arg); }
static void cfg_value(const ui_ctx_t *c, char *out, int n) { synth_config_format(&c->rack->cfg, (cfg_param_id_t)c->arg, out, (size_t)n); }
static bool cfg_adjust(const ui_ctx_t *c, int dir) { return synth_config_adjust(&c->rack->cfg, (cfg_param_id_t)c->arg, dir) == CFG_LIVE; }

static const char *import_label(const ui_ctx_t *c) { return c->ui->import_n ? "Stop" : "Import"; }
static void import_activate(const ui_ctx_t *c) { c->ui->import_req = true; }
static void storage_activate(const ui_ctx_t *c) { c->ui->storage_req = true; }
static void sleep_activate(const ui_ctx_t *c) { c->ui->sleep_req = true; }

static const el_def_t elements[] = {
    {"Out",     EL_VALUE,  0, 0, 1, cfg_value, cfg_adjust, NULL, NULL, NULL, cfg_label, CFGP_OUTPUT, 0},
    {"Spk",     EL_VALUE,  1, 0, 1, cfg_value, cfg_adjust, NULL, NULL, NULL, cfg_label, CFGP_SPEAKER, 0},
    {"Knob",    EL_VALUE,  2, 0, 1, cfg_value, cfg_adjust, NULL, NULL, NULL, cfg_label, CFGP_KNOB_MODE, 0},
    {"LEDs",    EL_VALUE,  3, 0, 1, cfg_value, cfg_adjust, NULL, NULL, NULL, cfg_label, CFGP_LEDS, 0},
    {"Limit",   EL_VALUE,  4, 0, 1, cfg_value, cfg_adjust, NULL, NULL, NULL, cfg_label, CFGP_LIMIT, 0},
    {"Clock",   EL_VALUE,  5, 0, 1, cfg_value, cfg_adjust, NULL, NULL, NULL, cfg_label, CFGP_CLOCK, 0},
    {"Menus",   EL_VALUE,  6, 0, 1, cfg_value, cfg_adjust, NULL, NULL, NULL, cfg_label, CFGP_MENUS, 0},
    {"Sleep",   EL_VALUE,  7, 0, 1, cfg_value, cfg_adjust, NULL, NULL, NULL, cfg_label, CFGP_SLEEP, 0},
    {"Sleep now", EL_BUTTON, 8, 0, 1, NULL,    NULL,       sleep_activate,   NULL, NULL, NULL, 0, 0},
    {"Import",  EL_BUTTON, 9, 0, 1, NULL,      NULL,       import_activate,  NULL, NULL, import_label, 0, 0},
    {"Storage", EL_BUTTON, 10, 0, 1, NULL,     NULL,       storage_activate, NULL, NULL, NULL, 0, 0},
};
#define N_ELEMENTS ((int)(sizeof elements / sizeof elements[0]))

int scr_machine_setting(int row) { return row >= 1 && row <= N_ELEMENTS && elements[row - 1].kind == EL_VALUE ? elements[row - 1].arg : -1; }

static void layout(u8g2_t *g, const gui_style_t *st, const ui_ctx_t *c, gui_rect_t area, gui_rect_t *rect) {
    (void)c;
    if (ui_tall(g)) ui_layout_rows(area, area.y, N_ELEMENTS, rect);
    else ui_layout_column(g, st, area, N_ELEMENTS, rect);
}

// What row `i` does, as it is set now (one line of the card: 24 characters or so).
static const char *help(const ui_ctx_t *c, int i, char *buf, int n) {
    const synth_config_t *cfg = &c->rack->cfg;
    if (i == N_ELEMENTS - 1) return "USB card reader";
    if (i == N_ELEMENTS - 3) return "the logo and the lights, now";
    if (i == N_ELEMENTS - 2) {
        if (c->ui->import_n) snprintf(buf, (size_t)n, "converting %d / %d", c->ui->import_at, c->ui->import_n);
        else if (c->ui->import_new) snprintf(buf, (size_t)n, "%d new to convert", c->ui->import_new);
        else snprintf(buf, (size_t)n, "nothing new");
        return buf;
    }
    switch (elements[i].arg) {
        case CFGP_OUTPUT:    return cfg->mono ? "L + R mixed, both sides" : "left and right apart";
        case CFGP_SPEAKER:   return cfg->speaker ? "built-in loudspeaker" : "loudspeaker shut down";
        case CFGP_KNOB_MODE: return cfg->knob_mode ? "sets the value at once" : "waits to meet the value";
        case CFGP_LEDS:      return "the LEDs' brightness";
        case CFGP_LIMIT:     return cfg->limit_db ? "louder, peaks held down" : "no output limiter";
        case CFGP_CLOCK:     return cfg->clock_ext ? "follows MIDI IN" : "the machine's own tempo";
        case CFGP_SLEEP:     return cfg->sleep_min ? "idle: codec and speaker off" : "never goes to sleep";
        default:             return cfg->menu_list ? "actions in a list" : "actions in a pie";
    }
}

static void battery_text(char *buf, int n) {
    const int pct = power_battery_percent();
    if (pct < 0) snprintf(buf, (size_t)n, "none");
    else { const int mv = power_battery_mv(); snprintf(buf, (size_t)n, "%d.%dV %d%%", mv / 1000, mv % 1000 / 100, pct); }
}

// A tall screen: the card under the rows (the focused one's), the battery at the bottom.
static void draw_bottom(u8g2_t *g, const ui_ctx_t *c, gui_rect_t area, int rows_end) {
    const int bottom = area.y + area.h, i = c->ui->row - 1;
    char buf[40], line[40], value[24] = "";
    if (bottom - rows_end < 9) return;
    char volt[16];
    battery_text(volt, sizeof volt);
    snprintf(buf, sizeof buf, "Battery %s", volt);
    uw_text(g, area.x + 3, bottom - 2, buf, UC_SRC);
    if (i < 0 || i >= N_ELEMENTS || bottom - rows_end < 32) return;
    const char *label = elements[i].label_dyn ? elements[i].label_dyn(c) : elements[i].label;
    if (elements[i].kind == EL_VALUE) {
        synth_config_format(&c->rack->cfg, (cfg_param_id_t)elements[i].arg, value, sizeof value);
        snprintf(line, sizeof line, "%s: %s", synth_config_label((cfg_param_id_t)elements[i].arg), value);
    } else snprintf(line, sizeof line, "%s", i == N_ELEMENTS - 1 ? "Storage: restarts" : label);
    ui_card(g, gui_rect(area.x, bottom - 30, area.w, 20), line, help(c, i, buf, sizeof buf));
}

// The battery's voltage and charge, or that none is measured; on Import the files that wait, or how far it is; on Storage what it does.
static void draw_extra(u8g2_t *g, const gui_style_t *st, const ui_ctx_t *c, gui_rect_t area, const gui_rect_t *rect) {
    if (ui_tall(g)) { draw_bottom(g, c, area, rect[N_ELEMENTS - 1].y + rect[N_ELEMENTS - 1].h); return; }
    const gui_rect_t box = ui_picture_box(st);
    const int rh = gui_row_h(g, st);
    uw_box(g, box);                                         // (the picture's frame: dim in colour)
    char buf[32];
    if (c->ui->row == N_ELEMENTS) {
        gui_draw_text_centered(g, gui_rect(box.x, box.y + 2, box.w, rh), "USB card");
        gui_draw_text_centered(g, gui_rect(box.x, box.y + 2 + rh, box.w, rh), "reader");
        return;
    }
    if (c->ui->row == N_ELEMENTS - 1) {
        if (c->ui->import_n) snprintf(buf, sizeof buf, "%d / %d", c->ui->import_at, c->ui->import_n);
        else if (c->ui->import_new) snprintf(buf, sizeof buf, "%d new", c->ui->import_new);
        else snprintf(buf, sizeof buf, "nothing new");
        gui_draw_text_centered(g, gui_rect(box.x, box.y + 2, box.w, rh), "Samples");
        gui_draw_text_centered(g, gui_rect(box.x, box.y + 2 + rh, box.w, rh), buf);
        return;
    }
    gui_draw_text_centered(g, gui_rect(box.x, box.y + 2, box.w, rh), "Battery");
    battery_text(buf, sizeof buf);
    gui_draw_text_centered(g, gui_rect(box.x, box.y + 2 + rh, box.w, rh), buf);
}

const screen_def_t scr_machine_screen = {elements, N_ELEMENTS, true, false, layout, NULL, NULL, draw_extra};
