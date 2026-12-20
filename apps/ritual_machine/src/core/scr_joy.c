// The JOY tab of the menu: what the joystick's X and Y drive in XY mode (synth_ui.h: synth_ui_joy_*). Axis picks X or Y; Tgt names its
// parameter (bound on the pages: a push on a row); Min / Max (% of the parameter's range, Min > Max inverts) and Curve shape how the stick's
// travel reaches it (core/curves.h); Clear unbinds the axis. XY mode itself is toggled on the pages (Shift + push: the "Joy XY" function).
// A tall screen shows under the rows the stick on an XY pad, whether XY mode is on and what each axis drives; a short one shows on the right
// the axis' response (stick left / down to right / up, the parameter bottom to top) and whether XY mode is on.
// Saved with the sound (core/patch.h). A declarative screen (see ui_screen.h).
#include "core/ui_screen.h"
#include "core/ui_widgets.h"
#include "core/curves.h"
#include <stdio.h>
#include <string.h>

static int axis(const ui_ctx_t *c) { return c->ui->joy_tab & 1; }
static mapping_t *bound(const ui_ctx_t *c) { mapping_t *m = &c->ui->joy[axis(c)]; return m->t.kind == MACRO_NONE ? NULL : m; }
static bool has_target(const ui_ctx_t *c) { return bound(c) != NULL; }

static void axis_value(const ui_ctx_t *c, char *out, int n) { snprintf(out, (size_t)n, "%s", axis(c) ? "Y" : "X"); }
static bool axis_adjust(const ui_ctx_t *c, int dir) { (void)dir; c->ui->joy_tab = !axis(c); return false; }

static void tgt_value(const ui_ctx_t *c, char *out, int n) {
    const mapping_t *m = bound(c);
    char name[24];
    if (!m || !synth_ui_target_describe(NULL, NULL, c->rack, &m->t, name, sizeof name, NULL, 0)) snprintf(out, (size_t)n, "--");
    else snprintf(out, (size_t)n, "%s", name);
}

// Min / Max / Curve (arg 0 / 1 / 2) of the axis shown.
static void map_value(const ui_ctx_t *c, char *out, int n) {
    const mapping_t *m = bound(c);
    if (!m) { snprintf(out, (size_t)n, "--"); return; }
    if (c->arg == 2) snprintf(out, (size_t)n, "%s", curve_name(m->curve));
    else snprintf(out, (size_t)n, "%d%%", c->arg == 0 ? mapping_min(m) : mapping_max(m));
}
static bool map_adjust(const ui_ctx_t *c, int dir) {
    mapping_t *m = bound(c);
    if (!m) return false;
    if (c->arg == 2) { m->curve = curve_step(m->curve, dir); return false; }
    int v = (c->arg == 0 ? mapping_min(m) : mapping_max(m)) + 5 * dir;
    v = v < 0 ? 0 : v > 100 ? 100 : v;
    if (c->arg == 0) mapping_set_min(m, v); else mapping_set_max(m, v);
    return false;
}

static void clear_activate(const ui_ctx_t *c) {
    memset(&c->ui->joy[axis(c)], 0, sizeof c->ui->joy[0]);
    c->ui->joy_fresh = -1;
    c->ui->joy_rest[axis(c)] = -1.0f;           // XY mode: the axis stops driving at once
}

static const el_def_t elements[] = {
    {"Axis",  EL_VALUE,  0, 0, 1, axis_value, axis_adjust, NULL, NULL, NULL},
    {"Tgt",   EL_VALUE,  1, 0, 1, tgt_value,  NULL,        NULL, NULL, has_target},
    {"Min",   EL_VALUE,  2, 0, 1, map_value,  map_adjust,  NULL, NULL, has_target, NULL, 0},
    {"Max",   EL_VALUE,  3, 0, 1, map_value,  map_adjust,  NULL, NULL, has_target, NULL, 1},
    {"Curve", EL_VALUE,  4, 0, 1, map_value,  map_adjust,  NULL, NULL, has_target, NULL, 2},
    {"Clear", EL_BUTTON, 5, 0, 1, NULL,       NULL,        clear_activate, NULL, has_target},
};
#define N_ELEMENTS ((int)(sizeof elements / sizeof elements[0]))

static void layout(u8g2_t *g, const gui_style_t *st, const ui_ctx_t *c, gui_rect_t area, gui_rect_t *rect) {
    (void)c;
    if (ui_tall(g)) ui_layout_rows(area, area.y, N_ELEMENTS, rect);
    else ui_layout_column(g, st, area, N_ELEMENTS, rect);
}

// A tall screen: the pad (the stick's dot: in the middle while XY mode is off), beside it each axis' target and its value.
static void draw_pad(u8g2_t *g, const ui_ctx_t *c, gui_rect_t area, int y) {
    const int room = area.y + area.h - y, side = room > 66 ? 66 : room;
    if (side < 24) return;
    const gui_rect_t pad = gui_rect(area.x + 1, y, side, side);
    uw_box(g, pad);
    ui_ink(g, UC_DIM);
    for (int k = 4; k < side - 2; k += 4) {
        u8g2_DrawPixel(g, pad.x + k, pad.y + side / 2);
        u8g2_DrawPixel(g, pad.x + side / 2, pad.y + k);
    }
    int at[2];
    for (int a = 0; a < 2; a++) {
        const int pos = c->ui->joy_xy && c->ui->joy_last[a] ? c->ui->joy_last[a] : JOY_POS_CENTRE;   // 1..255, the centre 128
        at[a] = 4 + (pos - 1) * (side - 9) / 254;
    }
    ui_ink(g, ui_accent());
    u8g2_DrawDisc(g, pad.x + at[0], pad.y + side - 1 - at[1], 3, U8G2_DRAW_ALL);
    ui_ink(g, UC_TEXT);

    const int x = pad.x + side + 4, w = area.x + area.w - x;
    uw_text(g, x, y + 8, c->ui->joy_xy ? "XY on" : "XY off", UC_TEXT);
    const bool full = side >= 62;                           // room for a name line and a value line each
    for (int a = 0; a < 2; a++) {
        const mapping_t *m = &c->ui->joy[a];
        char name[24] = "--", value[24] = "";
        if (m->t.kind != MACRO_NONE && !synth_ui_target_describe(c->params, c->seq, c->rack, &m->t, name, sizeof name,
                                                                c->params && c->seq ? value : NULL, sizeof value))
            snprintf(name, sizeof name, "--");
        const int top = full ? y + 19 + a * 29 : y + 18 + a * 9;
        uw_text(g, x, top, a ? "Y" : "X", ui_accent());
        if (full) {
            uw_marquee(g, x, top + 9, w, name, UC_TEXT, true);
            uw_text(g, x, top + 18, value, UC_UTL);
        } else uw_marquee(g, x + 8, top, w - 8, name, UC_TEXT, true);
    }
}

static void draw_extra(u8g2_t *g, const gui_style_t *st, const ui_ctx_t *c, gui_rect_t area, const gui_rect_t *rect) {
    if (ui_tall(g)) { draw_pad(g, c, area, rect[N_ELEMENTS - 1].y + rect[N_ELEMENTS - 1].h + 3); return; }
    const gui_rect_t box = ui_picture_box(st);
    uw_box(g, box);                                         // (the picture's frame: dim in colour)
    const int lh = gui_text_h(g) + 1;
    u8g2_DrawStr(g, box.x + 3, box.y + lh, c->ui->joy_xy ? "XY on" : "XY off");
    const mapping_t *m = bound(c);
    if (!m) return;
    const int x0 = box.x + 3, x1 = box.x + box.w - 4, y0 = box.y + lh + 4, y1 = box.y + box.h - 4;
    if (x1 <= x0 + 4 || y1 <= y0 + 4) return;
    ui_ink(g, UC_DIM);
    for (int x = x0; x <= x1; x += 3) {                                   // Min and Max levels, dotted
        u8g2_DrawPixel(g, x, y1 - (int)((float)mapping_min(m) / 100.0f * (float)(y1 - y0)));
        u8g2_DrawPixel(g, x, y1 - (int)((float)mapping_max(m) / 100.0f * (float)(y1 - y0)));
    }
    int px = 0, py = 0;
    ui_ink(g, ui_accent());
    for (int x = x0; x <= x1; x++) {
        const float y = mapping_apply(m, (float)(x - x0) / (float)(x1 - x0));
        const int yy = y1 - (int)(y * (float)(y1 - y0) + 0.5f);
        if (x > x0) u8g2_DrawLine(g, px, py, x, yy);
        px = x; py = yy;
    }
    ui_ink(g, UC_TEXT);
}

const screen_def_t scr_joy_screen = {elements, N_ELEMENTS, false, false, layout, NULL, NULL, draw_extra};
