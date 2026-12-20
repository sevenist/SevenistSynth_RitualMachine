// Two tabs on one screen: MACROS (PERFORM), the sound's macros 1..12, saved with it (core/patch.h), and GLOBAL (SETUP), the machine's 13..16
// (ui.cfg), the same whatever the sound: they drive the machine's settings, the clock and the sound macros (synth_ui_macro_takes), and their Add
// lists those instead of Learn (the user, 2026-12-04).
// The macros come in 4 layers of 4 (the column knob and the modifier that plays one are named), each driving up to 8 parameters at once (synth_ui.h: macro_def_t). Macro picks a macro; Value
// plays it as its knob would, 5 % a step (Shift: 1 %), for a macro no knob plays (ADR-046 phase 5: HWV1 plays 1 and 2 only); Dest
// picks one of its destinations; Tgt names it; Min / Max (% of the parameter's range, Min > Max inverts) and Curve shape how the knob's
// travel reaches it (core/curves.h); Add (left / right: what it adds) is Learn, which goes back to the pages where the next push on a row
// adds that row's parameter as a destination (Shift + R knob or a "Learn M" entry does the same from the pages), or another macro:
// this macro then drives that one's position, and that one its own destinations (framework/control/macro.h; a macro that would drive
// itself back is not offered); Remove drops the destination.
// On the right: the knob that plays it, the selected destination's response (knob left to right, the parameter bottom to top).
// A macro is played by its column knob or by any knob given "Macro N" in the MODIFIERS tab.
// A declarative screen (see ui_screen.h).
#include "core/ui_screen.h"
#include "core/ui_widgets.h"
#include "core/led_roles.h"
#include "core/curves.h"
#include "core/fine_step.h"
#include <stdio.h>

static bool on_global(const ui_ctx_t *c) { return tab_kind(c->rack, c->ui->menu_tab) == TAB_GMACROS; }
static int  first_of(const ui_ctx_t *c)  { return on_global(c) ? SYNTH_UI_SOUND_MACROS : 0; }
static int  count_of(const ui_ctx_t *c)  { return on_global(c) ? SYNTH_UI_MACROS - SYNTH_UI_SOUND_MACROS : SYNTH_UI_SOUND_MACROS; }
static int  cur(const ui_ctx_t *c) {                            // the macro on show: one of the tab's
    synth_ui_t *ui = c->ui;
    if (ui->macro_cur < first_of(c) || ui->macro_cur >= first_of(c) + count_of(c)) { ui->macro_cur = first_of(c); ui->macro_dest = ui->macro_link = 0; }
    return ui->macro_cur;
}
static macro_def_t *mac(const ui_ctx_t *c) { return &c->ui->macro[cur(c)]; }
static mapping_t *dest(const ui_ctx_t *c) {
    macro_def_t *m = mac(c);
    if (m->n == 0) return NULL;
    if (c->ui->macro_dest >= m->n) c->ui->macro_dest = m->n - 1;
    return &m->d[c->ui->macro_dest];
}

static void macro_value(const ui_ctx_t *c, char *out, int n) { snprintf(out, (size_t)n, "M%d", cur(c) + 1); }
static bool macro_adjust(const ui_ctx_t *c, int dir) {
    c->ui->macro_cur = first_of(c) + (cur(c) - first_of(c) + dir + count_of(c)) % count_of(c);
    c->ui->macro_dest = 0;
    c->ui->macro_link = 0;
    return false;
}

static bool has_dest(const ui_ctx_t *c) { return mac(c)->n > 0; }

// Value: where the macro is (synth_ui_macro_pos), set like a knob at that position (every destination through its mapping).
static void pos_value(const ui_ctx_t *c, char *out, int n) {
    const int p = synth_ui_macro_pos(c->ui, c->params, c->seq, c->rack, cur(c), true);
    if (p < 0) snprintf(out, (size_t)n, "--"); else snprintf(out, (size_t)n, "%d%%", p);
}
static bool pos_adjust(const ui_ctx_t *c, int dir) {
    const int k = cur(c);
    if (!c->params || !c->seq) return false;
    int p = synth_ui_macro_pos(c->ui, c->params, c->seq, c->rack, k, false);
    p = (p < 0 ? 50 : p) + dir * fine_int_step(5);
    p = p < 0 ? 0 : p > 100 ? 100 : p;
    return synth_ui_macro(c->ui, c->params, c->seq, c->rack, -1, k, (p * INPUT_VALUE_MAX + 50) / 100);
}
// Color: the macro's LED (R1..R3, and a knob that plays it through Shift / Mod; ADR-045), a palette colour (never Off).
static void color_value(const ui_ctx_t *c, char *out, int n) { snprintf(out, (size_t)n, "%s", led_palette_name(mac(c)->color)); }
static bool color_adjust(const ui_ctx_t *c, int dir) {
    macro_def_t *m = mac(c);
    m->color = (uint8_t)((m->color - 1 + dir + (LED_PALETTE - 1)) % (LED_PALETTE - 1) + 1);
    return false;
}
static void dest_value(const ui_ctx_t *c, char *out, int n) {
    if (!has_dest(c)) snprintf(out, (size_t)n, "--");
    else { dest(c); snprintf(out, (size_t)n, "%d/%d", c->ui->macro_dest + 1, mac(c)->n); }
}
static bool dest_adjust(const ui_ctx_t *c, int dir) {
    const int n = mac(c)->n;
    if (n) c->ui->macro_dest = (c->ui->macro_dest + dir + n) % n;
    return false;
}

static void tgt_value(const ui_ctx_t *c, char *out, int n) {
    const mapping_t *d = dest(c);
    char name[24];
    if (!d || !synth_ui_target_describe(NULL, NULL, c->rack, &d->t, name, sizeof name, NULL, 0)) snprintf(out, (size_t)n, "--");
    else snprintf(out, (size_t)n, "%s", name);
}

// Min / Max / Curve (arg 0 / 1 / 2) of the selected destination.
static void map_value(const ui_ctx_t *c, char *out, int n) {
    const mapping_t *d = dest(c);
    if (!d) { snprintf(out, (size_t)n, "--"); return; }
    if (c->arg == 2) snprintf(out, (size_t)n, "%s", curve_name(d->curve));
    else snprintf(out, (size_t)n, "%d%%", c->arg == 0 ? mapping_min(d) : mapping_max(d));
}
static bool map_adjust(const ui_ctx_t *c, int dir) {
    mapping_t *d = dest(c);
    if (!d) return false;
    if (c->arg == 2) { d->curve = curve_step(d->curve, dir); return false; }
    int v = (c->arg == 0 ? mapping_min(d) : mapping_max(d)) + 5 * dir;
    v = v < 0 ? 0 : v > 100 ? 100 : v;
    if (c->arg == 0) mapping_set_min(d, v); else mapping_set_max(d, v);
    return false;
}

// Add: what it adds, in order. A sound macro: Learn (back to the pages: the app closes the menu), then a link to each macro it can take. A
// global one: the machine's values, then the sound macros.
static const macro_t global_to[] = {
    {MACRO_CFG, 0, CFGP_VOLUME}, {MACRO_CFG, 0, CFGP_SPEAKER}, {MACRO_CFG, 0, CFGP_LEDS},
    {MACRO_SEQ, 0, SQP_BPM}, {MACRO_SEQ, 0, SQP_SWING}, {MACRO_SEQ, 0, SQP_TRANSPOSE}, {MACRO_SEQ, 0, SQP_RATE},
};
#define N_GLOBAL_TO ((int)(sizeof global_to / sizeof global_to[0]))
static int add_count(const ui_ctx_t *c) { return (on_global(c) ? N_GLOBAL_TO : 1) + SYNTH_UI_SOUND_MACROS; }
// Choice a as a target (kind MACRO_NONE: Learn); false when this macro cannot take it (itself, a loop, already in it).
static bool add_at(const ui_ctx_t *c, int a, macro_t *t) {
    const int fixed = on_global(c) ? N_GLOBAL_TO : 1;
    *t = a >= fixed ? mac_target(a - fixed) : on_global(c) ? global_to[a] : ctl_target(MACRO_NONE, 0, 0);
    return (a < fixed || mac_can_link(c->ui->macro, cur(c), a - fixed)) && mac_find(mac(c), t) < 0;
}
static int add_choice(const ui_ctx_t *c) {
    macro_t t;
    const int n = add_count(c), from = c->ui->macro_link;
    for (int i = 0; i < n; i++) if (add_at(c, (from + i) % n, &t)) return (from + i) % n;
    return 0;
}
static void add_value(const ui_ctx_t *c, char *out, int n) {
    macro_t t;
    char name[24];
    add_at(c, add_choice(c), &t);
    if (t.kind == MACRO_NONE || !synth_ui_target_describe(NULL, NULL, c->rack, &t, name, sizeof name, NULL, 0)) snprintf(name, sizeof name, "Learn");
    snprintf(out, (size_t)n, "%s", name);
}
static bool add_adjust(const ui_ctx_t *c, int dir) {
    const int n = add_count(c);
    macro_t t;
    int a = add_choice(c);
    for (int i = 0; i < n; i++) { a = (a + dir + n) % n; if (add_at(c, a, &t)) break; }
    c->ui->macro_link = a;
    return false;
}
static void add_activate(const ui_ctx_t *c) {
    macro_t t;
    if (!add_at(c, add_choice(c), &t)) return;
    if (t.kind == MACRO_NONE) { c->ui->learn_macro = (int8_t)cur(c); c->ui->learn_req = true; return; }
    if (synth_ui_macro_add(c->ui, cur(c), &t)) c->ui->macro_dest = mac(c)->n - 1;
    c->ui->macro_link = 0;
}
static void remove_activate(const ui_ctx_t *c) { synth_ui_macro_remove(c->ui, cur(c), c->ui->macro_dest); if (c->ui->macro_dest > 0) c->ui->macro_dest--; }

static const el_def_t elements[] = {
    {"Macro",  EL_VALUE,  0, 0, 1, macro_value, macro_adjust, NULL, NULL, NULL},
    {"Value",  EL_VALUE,  1, 0, 1, pos_value,   pos_adjust,   NULL, NULL, has_dest},
    {"Color",  EL_VALUE,  2, 0, 1, color_value, color_adjust, NULL, NULL, NULL},
    {"Dest",   EL_VALUE,  3, 0, 1, dest_value,  dest_adjust,  NULL, NULL, has_dest},
    {"Tgt",    EL_VALUE,  4, 0, 1, tgt_value,   NULL,         NULL, NULL, has_dest},
    {"Min",    EL_VALUE,  5, 0, 1, map_value,   map_adjust,   NULL, NULL, has_dest, NULL, 0},
    {"Max",    EL_VALUE,  6, 0, 1, map_value,   map_adjust,   NULL, NULL, has_dest, NULL, 1},
    {"Curve",  EL_VALUE,  7, 0, 1, map_value,   map_adjust,   NULL, NULL, has_dest, NULL, 2},
    {"Add",    EL_DIRECT, 8, 0, 1, add_value,   add_adjust,   add_activate,    NULL, NULL},
    {"Remove", EL_BUTTON, 9, 0, 1, NULL,        NULL,         remove_activate, NULL, has_dest},
};
#define N_ELEMENTS ((int)(sizeof elements / sizeof elements[0]))

// The global macros on a tall screen (ADR-073): rows of the full width, the macro's knob and curve in a strip at the bottom.
static bool wide(u8g2_t *g, const ui_ctx_t *c, gui_rect_t area) { return ui_tall(g) && on_global(c) && area.h >= N_ELEMENTS * UI_ROW_H; }

static void layout(u8g2_t *g, const gui_style_t *st, const ui_ctx_t *c, gui_rect_t area, gui_rect_t *rect) {
    if (wide(g, c, area)) ui_layout_rows(area, area.y, N_ELEMENTS, rect);
    else ui_layout_column(g, st, area, N_ELEMENTS, rect);
}

// The response of the selected destination: knob position left to right, the parameter's value bottom to top (Min / Max dotted).
static void draw_curve(u8g2_t *g, const mapping_t *d, int x0, int x1, int y0, int y1) {
    if (x1 <= x0 + 4 || y1 <= y0 + 4) return;
    ui_ink(g, UC_DIM);
    for (int x = x0; x <= x1; x += 3) {                                   // Min and Max levels, dotted
        u8g2_DrawPixel(g, x, y1 - (int)((float)mapping_min(d) / 100.0f * (float)(y1 - y0)));
        u8g2_DrawPixel(g, x, y1 - (int)((float)mapping_max(d) / 100.0f * (float)(y1 - y0)));
    }
    int px = 0, py = 0;
    ui_ink(g, ui_accent());
    for (int x = x0; x <= x1; x++) {
        const float y = mapping_apply(d, (float)(x - x0) / (float)(x1 - x0));
        const int yy = y1 - (int)(y * (float)(y1 - y0) + 0.5f);
        if (x > x0) u8g2_DrawLine(g, px, py, x, yy);
        px = x; py = yy;
    }
    ui_ink(g, UC_TEXT);
}

static void draw_extra(u8g2_t *g, const gui_style_t *st, const ui_ctx_t *c, gui_rect_t area, const gui_rect_t *rect) {
    static const char *const layer[4] = {"", "Sh+", "Mod+", "SM+"};             // who plays it: the layer, the column knob
    const int l = cur(c) / SYNTH_UI_COL_KNOBS % 4, k = cur(c) % SYNTH_UI_COL_KNOBS + 1;
    const mapping_t *d = dest(c);
    char line[32];
    if (wide(g, c, area)) {
        const int end = rect[N_ELEMENTS - 1].y + rect[N_ELEMENTS - 1].h, room = area.y + area.h - end - 1;
        if (room < 22) return;                                                  // (the rows say which macro it is)
        const gui_rect_t strip = gui_rect(area.x, area.y + area.h - (room > 25 ? 25 : room), area.w, room > 25 ? 25 : room);
        ui_fill(g, strip.x, strip.y, strip.w, strip.h, UC_PANEL);
        snprintf(line, sizeof line, "M%d", cur(c) + 1);
        uw_text(g, strip.x + 3, strip.y + 9, line, ui_accent());
        static const char *const long_layer[4] = {"", "Sh+", "Mod+", "Sh+Mod+"};
        snprintf(line, sizeof line, "%sK%d", long_layer[l], k);
        uw_text(g, strip.x + 3, strip.y + 20, line, UC_UTL);
        if (d) draw_curve(g, d, strip.x + 58, strip.x + strip.w - 4, strip.y + 3, strip.y + strip.h - 3);
        return;
    }
    const gui_rect_t box = ui_picture_box(st);
    uw_box(g, box);                                         // (the picture's frame: dim in colour)
    snprintf(line, sizeof line, "M%d %sK%d", cur(c) + 1, layer[l], k);
    const int lh = gui_text_h(g) + 1;
    u8g2_DrawStr(g, box.x + 3, box.y + lh, line);
    if (d) draw_curve(g, d, box.x + 3, box.x + box.w - 4, box.y + lh + 4, box.y + box.h - 4);
}

const screen_def_t scr_macros_screen = {elements, N_ELEMENTS, false, false, layout, NULL, NULL, draw_extra};
