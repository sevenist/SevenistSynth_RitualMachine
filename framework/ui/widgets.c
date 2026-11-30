// Widgets for a pointer and a keyboard (widgets.h).
#include "ui/widgets.h"
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define WG_PI 3.14159265f
#define DRAG_START_PX 4         // the pointer moves this far with the press before a drag and drop starts
#define ACTIVE_DND (-1)         // `active` while a payload travels: no widget takes the pointer

const wg_theme_t wg_default_theme = {
    .bg = CANVAS_HEX(0x14181D), .panel = CANVAS_HEX(0x1D232A), .panel2 = CANVAS_HEX(0x2A323C), .line = CANVAS_HEX(0x3C4855),
    .text = CANVAS_HEX(0xDCE2E8), .dim = CANVAS_HEX(0x7D8996), .accent = CANVAS_HEX(0x6CC3FF), .warn = CANVAS_HEX(0xFF6B5E),
    .font = u8g2_font_6x10_tr, .font_small = u8g2_font_5x7_tr,
};

bool wg_key_pressed(const wg_input_t *in, int key) {
    for (int i = 0; i < in->nkeys; i++)
        if (in->keys[i].key == key && in->keys[i].down) return true;
    return false;
}

static bool inside(gui_rect_t r, int x, int y) { return x >= r.x && y >= r.y && x < r.x + r.w && y < r.y + r.h; }
static bool shift(const wg_ctx_t *c) { return (c->in->mods & WG_MOD_SHIFT) != 0; }
static float clamp01(float v) { return v < 0.f ? 0.f : v > 1.f ? 1.f : v; }

void wg_init(wg_ctx_t *c, canvas_t *cv) {
    memset(c, 0, sizeof *c);
    c->cv = cv;
    c->g = canvas_u8g2(cv);
    c->theme = wg_default_theme;
}

// While a menu is open the widgets see c->in_copy: without the pointer over the menu, the press that closes it, and the keys (the menu's).
static const wg_input_t *menu_filter(wg_ctx_t *c, const wg_input_t *in) {
    c->menu_n = 0;
    c->menu_cy = 2;
    if (!c->menu_id) return in;
    c->menu_in = *in;
    c->in_copy = *in;
    wg_input_t *w = &c->in_copy;
    const uint8_t any = WG_BTN_LEFT | WG_BTN_RIGHT | WG_BTN_MIDDLE;
    const bool over = c->menu_r.w > 0 && inside(c->menu_r, in->x, in->y);
    if ((in->pressed & any) && !over) {                     // a press outside: closes it, and goes nowhere else
        c->menu_id = 0;
        w->pressed = 0;
        w->double_click = 0;
        return w;
    }
    if (over) { w->x = w->y = -10000; w->pressed = w->released = 0; w->double_click = 0; w->wheel = 0; }
    w->nkeys = 0;
    w->text[0] = 0;
    return w;
}

void wg_begin(wg_ctx_t *c, const wg_input_t *in) {
    in = menu_filter(c, in);
    c->in = in;
    c->hot = 0;
    c->focus_seen = false;
    memcpy(c->prev_order, c->order, sizeof c->order);
    c->prev_norder = c->norder;
    c->norder = 0;
    c->tab_move = 0;
    c->hint[0] = 0;
    for (int i = 0; i < in->nkeys; i++)
        if (in->keys[i].down && in->keys[i].key == WG_KEY_TAB && !(in->mods & WG_MOD_CTRL)) c->tab_move += (in->mods & WG_MOD_SHIFT) ? -1 : 1;   // (Ctrl+Tab: the app's)
    if (wg_key_pressed(in, WG_KEY_ESC)) c->focus = 0;
    c->dnd_dropped = c->dnd_kind != WG_DND_NONE && (in->released & WG_BTN_LEFT);
    u8g2_SetFontMode(c->g, 1);
    u8g2_SetDrawColor(c->g, 1);
}

static void draw_dnd(wg_ctx_t *c) {
    const wg_theme_t *t = &c->theme;
    wg_line(c, c->dnd_x, c->dnd_y, c->in->x, c->in->y, t->accent);
    const int w = wg_text_w(c, c->dnd_label, true) + 6;
    const gui_rect_t box = gui_rect(c->in->x + 8, c->in->y + 6, w, 11);
    wg_fill(c, box, t->accent);
    wg_text_small(c, box.x + 3, box.y + 8, c->dnd_label, t->bg);
}

static void draw_menu(wg_ctx_t *c);

void wg_end(wg_ctx_t *c) {
    const wg_input_t *in = c->in;
    if (c->dnd_kind != WG_DND_NONE && !c->dnd_dropped) draw_dnd(c);
    draw_menu(c);
    if (c->tab_move && c->norder > 0) {                     // Tab: the next / previous widget of this frame's order
        int at = -1;
        for (int i = 0; i < c->norder; i++) if (c->order[i] == c->focus) at = i;
        if (at < 0) at = c->tab_move > 0 ? -1 : c->norder;
        at = ((at + c->tab_move) % c->norder + c->norder) % c->norder;
        c->focus = c->order[at];
    } else if (c->focus && !c->focus_seen) {
        c->focus = 0;                                       // (the focused widget is no longer shown)
    }
    if ((in->pressed & WG_BTN_LEFT) && c->active == 0) c->focus = 0;   // a press on nothing
    if (in->released & WG_BTN_LEFT) c->active = 0;
    if (c->dnd_dropped) { c->dnd_kind = WG_DND_NONE; c->dnd_dropped = false; if (c->active == ACTIVE_DND) c->active = 0; }
}

/* ---------------- drawing ---------------- */

static void ink(wg_ctx_t *c, uint16_t color) {
    canvas_color(c->cv, color, c->theme.bg);
    u8g2_SetDrawColor(c->g, 1);
}

void wg_fill(wg_ctx_t *c, gui_rect_t r, uint16_t color) { canvas_fill(c->cv, r.x, r.y, r.w, r.h, color); }

void wg_frame(wg_ctx_t *c, gui_rect_t r, uint16_t color) {
    canvas_fill(c->cv, r.x, r.y, r.w, 1, color);
    canvas_fill(c->cv, r.x, r.y + r.h - 1, r.w, 1, color);
    canvas_fill(c->cv, r.x, r.y, 1, r.h, color);
    canvas_fill(c->cv, r.x + r.w - 1, r.y, 1, r.h, color);
}

void wg_text(wg_ctx_t *c, int x, int baseline, const char *s, uint16_t color) {
    ink(c, color);
    u8g2_SetFont(c->g, c->theme.font);
    u8g2_DrawStr(c->g, (u8g2_uint_t)x, (u8g2_uint_t)baseline, s);
}

void wg_text_small(wg_ctx_t *c, int x, int baseline, const char *s, uint16_t color) {
    ink(c, color);
    u8g2_SetFont(c->g, c->theme.font_small);
    u8g2_DrawStr(c->g, (u8g2_uint_t)x, (u8g2_uint_t)baseline, s);
}

int wg_text_w(wg_ctx_t *c, const char *s, bool small) {
    u8g2_SetFont(c->g, small ? c->theme.font_small : c->theme.font);
    return u8g2_GetStrWidth(c->g, s);
}

void wg_text_center(wg_ctx_t *c, gui_rect_t r, const char *s, uint16_t color, bool small) {
    ink(c, color);
    u8g2_SetFont(c->g, small ? c->theme.font_small : c->theme.font);
    const int w = u8g2_GetStrWidth(c->g, s), asc = u8g2_GetAscent(c->g);
    u8g2_DrawStr(c->g, (u8g2_uint_t)(r.x + (r.w - w) / 2), (u8g2_uint_t)(r.y + (r.h + asc) / 2), s);
}

// The line clipped to the canvas first (gui_clip_line: an end off the canvas would wrap in u8g2's unsigned coordinates).
void wg_line(wg_ctx_t *c, int x0, int y0, int x1, int y1, uint16_t color) {
    if (!gui_clip_line(&x0, &y0, &x1, &y1, 0, 0, c->cv->w - 1, c->cv->h - 1)) return;
    ink(c, color);
    u8g2_DrawLine(c->g, (u8g2_uint_t)x0, (u8g2_uint_t)y0, (u8g2_uint_t)x1, (u8g2_uint_t)y1);
}

static void pixel(wg_ctx_t *c, int x, int y, uint16_t color) {
    if (x >= 0 && y >= 0 && x < c->cv->w && y < c->cv->h) c->cv->px[y * c->cv->w + x] = color;
}

void wg_arc(wg_ctx_t *c, int cx, int cy, int radius, float a0, float a1, int thick, uint16_t color) {
    if (a1 < a0) { const float t = a0; a0 = a1; a1 = t; }
    for (int k = 0; k < thick; k++) {
        const float r = (float)(radius - k);
        if (r <= 0.f) break;
        const float step = 0.5f / r;
        for (float a = a0; a <= a1 + step * 0.5f; a += step)
            pixel(c, cx + (int)lroundf(r * cosf(a)), cy - (int)lroundf(r * sinf(a)), color);
    }
}

void wg_focus_ring(wg_ctx_t *c, gui_rect_t r) {
    for (int x = r.x; x < r.x + r.w; x += 2) { pixel(c, x, r.y, c->theme.accent); pixel(c, x, r.y + r.h - 1, c->theme.accent); }
    for (int y = r.y; y < r.y + r.h; y += 2) { pixel(c, r.x, y, c->theme.accent); pixel(c, r.x + r.w - 1, y, c->theme.accent); }
}

uint16_t wg_mix(uint16_t a, uint16_t b, int t) {
    const int ra = a >> 11, ga = (a >> 5) & 63, ba = a & 31, rb = b >> 11, gb = (b >> 5) & 63, bb = b & 31;
    const int r = ra + (rb - ra) * t / 256, g = ga + (gb - ga) * t / 256, bl = ba + (bb - ba) * t / 256;
    return (uint16_t)((r << 11) | (g << 5) | bl);
}

/* ---------------- state ---------------- */

void wg_focusable(wg_ctx_t *c, int id) {
    if (c->norder < WG_ORDER_MAX) c->order[c->norder++] = id;
    if (id == c->focus) c->focus_seen = true;
}

bool wg_has_focus(const wg_ctx_t *c, int id) { return id != 0 && c->focus == id; }
void wg_set_focus(wg_ctx_t *c, int id) { c->focus = id; c->focus_seen = true; }

bool wg_behavior(wg_ctx_t *c, int id, gui_rect_t r, bool focusable) {
    if (focusable) wg_focusable(c, id);
    const wg_input_t *in = c->in;
    const bool over = inside(r, in->x, in->y) && c->dnd_kind == WG_DND_NONE;
    if (over && (c->active == 0 || c->active == id)) c->hot = id;
    if (over && c->active == 0 && (in->pressed & WG_BTN_LEFT)) {
        c->active = id;
        if (focusable) wg_set_focus(c, id);
        c->press_x = in->x;
        c->press_y = in->y;
        c->press_part = 0;
    }
    return c->active == id;
}

wg_keys_t wg_focus_keys(wg_ctx_t *c, int id) {
    wg_keys_t k = {0, false, false, false, false};
    if (!wg_has_focus(c, id)) return k;
    const wg_input_t *in = c->in;
    for (int i = 0; i < in->nkeys; i++) {
        if (!in->keys[i].down) continue;
        switch (in->keys[i].key) {
        case WG_KEY_UP: case WG_KEY_RIGHT: k.steps++; break;
        case WG_KEY_DOWN: case WG_KEY_LEFT: k.steps--; break;
        case WG_KEY_PGUP: k.steps += 10; break;
        case WG_KEY_PGDN: k.steps -= 10; break;
        case WG_KEY_HOME: k.home = true; break;
        case WG_KEY_END: k.end = true; break;
        case WG_KEY_DELETE: case WG_KEY_BACKSPACE: k.reset = true; break;
        case WG_KEY_ENTER: k.enter = true; break;
        default: break;
        }
    }
    return k;
}

void wg_set_hint(wg_ctx_t *c, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(c->hint, sizeof c->hint, fmt, ap);
    va_end(ap);
}

/* ---------------- widgets ---------------- */

static bool clicked(wg_ctx_t *c, int id, gui_rect_t r) {
    return c->active == id && (c->in->released & WG_BTN_LEFT) && inside(r, c->in->x, c->in->y);
}

bool wg_button(wg_ctx_t *c, int id, gui_rect_t r, const char *label, bool selected) {
    const wg_theme_t *t = &c->theme;
    wg_behavior(c, id, r, true);
    bool hit = clicked(c, id, r) || wg_focus_keys(c, id).enter;
    const bool hot = c->hot == id;
    uint16_t bg = selected ? t->accent : (hot ? t->line : t->panel2);
    if (c->active == id && !selected) bg = t->dim;
    wg_fill(c, r, bg);
    wg_text_center(c, r, label, selected ? t->bg : t->text, false);
    if (wg_has_focus(c, id)) wg_focus_ring(c, gui_inset(r, -2));
    return hit;
}

bool wg_tab(wg_ctx_t *c, int id, gui_rect_t r, const char *label, bool selected) {
    const wg_theme_t *t = &c->theme;
    wg_behavior(c, id, r, true);
    const bool hit = clicked(c, id, r) || wg_focus_keys(c, id).enter;
    wg_fill(c, r, selected ? t->panel2 : (c->hot == id ? t->panel : t->bg));
    if (selected) wg_fill(c, gui_rect(r.x, r.y + r.h - 2, r.w, 2), t->accent);
    wg_text_center(c, r, label, selected ? t->text : t->dim, false);
    if (wg_has_focus(c, id)) wg_focus_ring(c, gui_inset(r, -1));
    return hit;
}

int wg_stepper(wg_ctx_t *c, int id, gui_rect_t r, const char *text) {
    const wg_theme_t *t = &c->theme;
    wg_behavior(c, id, r, true);
    int step = 0;
    if (clicked(c, id, r)) step = c->in->x < r.x + r.w / 2 ? -1 : 1;
    if (c->hot == id && c->in->wheel) step += c->in->wheel > 0 ? 1 : -1;
    step += wg_focus_keys(c, id).steps;
    wg_fill(c, r, c->hot == id ? t->line : t->panel2);
    wg_text_small(c, r.x + 3, r.y + (r.h + 6) / 2, "<", t->dim);
    wg_text_small(c, r.x + r.w - 8, r.y + (r.h + 6) / 2, ">", t->dim);
    wg_text_center(c, gui_inset(r, 8), text, t->text, false);
    if (wg_has_focus(c, id)) wg_focus_ring(c, gui_inset(r, -2));
    return step;
}

static float knob_angle(float v) { return 1.25f * WG_PI - v * 1.5f * WG_PI; }   // 0 at the bottom left, 1 at the bottom right

static float quantize(float v, int steps) {
    v = clamp01(v);
    if (steps > 1) v = floorf(v * (float)(steps - 1) + 0.5f) / (float)(steps - 1);
    return v;
}

int wg_knob(wg_ctx_t *c, int id, gui_rect_t r, float *v, const wg_knob_t *k) {
    const wg_theme_t *t = &c->theme;
    const wg_input_t *in = c->in;
    int R = (r.w < r.h - 16 ? r.w : r.h - 16) / 2 - 4;
    if (R < 4) R = 4;
    const int cx = r.x + r.w / 2, cy = r.y + R + 5;
    const float step = k->steps > 1 ? 1.f / (float)(k->steps - 1) : (shift(c) ? 0.002f : 0.01f);
    int changed = 0;
    const float before = *v;
    const bool was_active = c->active == id;

    const bool active = wg_behavior(c, id, r, true);
    float *ring_v = k->ring ? (shift(c) ? k->ring_a : k->ring_b) : NULL;
    if (active && !was_active) {                            // the press: on the ring or on the knob
        const float dx = (float)(in->x - cx), dy = (float)(in->y - cy), d = sqrtf(dx * dx + dy * dy);
        c->press_part = (k->ring && ring_v && d >= (float)R + 0.5f && d <= (float)R + 6.f) ? 1 : 0;
        c->press_v = c->press_part ? *ring_v : *v;
        if ((in->double_click || (in->mods & WG_MOD_CTRL)) && c->press_part == 0) { *v = k->def; c->press_v = k->def; }
    }
    if (active && (in->buttons & WG_BTN_LEFT)) {            // dragging: up = more (relative, Shift finer)
        const float sens = shift(c) ? 0.001f : 0.005f;
        c->press_v += (float)(c->press_y - in->y) * sens;
        c->press_v = clamp01(c->press_v);
        c->press_y = in->y;
        if (c->press_part == 1 && ring_v) {
            const float nv = clamp01(c->press_v);
            if (nv != *ring_v) { *ring_v = nv; changed |= WG_RING_CHANGED; }
        } else {
            *v = quantize(c->press_v, k->steps);
        }
    }
    if (c->hot == id && in->wheel && c->active == 0)
        *v = quantize(*v + (float)in->wheel * step * ((in->mods & WG_MOD_CTRL) ? 10.f : 1.f), k->steps);
    const wg_keys_t keys = wg_focus_keys(c, id);
    if (keys.steps) *v = quantize(*v + (float)keys.steps * step, k->steps);
    if (keys.home) *v = 0.f;
    if (keys.end) *v = 1.f;
    if (keys.reset) *v = k->def;
    if (*v != before) changed |= WG_CHANGED;

    // drawing: the track, the value's arc, the ring, the pointer, the label and the value
    const bool hot = c->hot == id, focus = wg_has_focus(c, id);
    const uint16_t col = k->color ? k->color : t->accent;
    const float a0 = knob_angle(0.f), av = knob_angle(*v), a1 = knob_angle(1.f);
    u8g2_t *g = c->g;
    ink(c, hot || active ? t->line : t->panel2);
    u8g2_DrawDisc(g, (u8g2_uint_t)cx, (u8g2_uint_t)cy, (u8g2_uint_t)(R - 3), U8G2_DRAW_ALL);
    wg_arc(c, cx, cy, R, a1, a0, 2, t->line);
    wg_arc(c, cx, cy, R, av, a0, 2, col);
    if (k->ring && k->ring_a && k->ring_b) {
        const bool ring_hot = hot && c->active == 0 && c->press_part == 0;
        wg_arc(c, cx, cy, R + 3, knob_angle(*k->ring_a), knob_angle(*k->ring_b), (ring_hot || (active && c->press_part == 1)) ? 3 : 2, k->ring_color);
        const float ab = knob_angle(*k->ring_b);            // the end the drag moves: a dot
        pixel(c, cx + (int)lroundf((float)(R + 5) * cosf(ab)), cy - (int)lroundf((float)(R + 5) * sinf(ab)), t->text);
    }
    wg_line(c, cx, cy, cx + (int)lroundf((float)(R - 2) * cosf(av)), cy - (int)lroundf((float)(R - 2) * sinf(av)), t->text);
    for (int i = 0; i < k->ndots && i < 8; i++)
        canvas_fill(c->cv, r.x + r.w - 4 - i * 4, r.y, 3, 3, k->dots[i]);
    const int ly = cy + R + 9;
    if (k->label) wg_text_center(c, gui_rect(r.x, ly - 7, r.w, 8), k->label, focus || active ? t->text : t->dim, true);
    if (k->value) wg_text_center(c, gui_rect(r.x, ly + 1, r.w, 8), k->value, active || hot ? col : t->text, true);
    if (focus) wg_focus_ring(c, r);
    if (hot && k->label) wg_set_hint(c, "%s  %s", k->label, k->value ? k->value : "");
    return changed;
}

bool wg_slider(wg_ctx_t *c, int id, gui_rect_t r, float *v, float def, const char *text, uint16_t color) {
    const wg_theme_t *t = &c->theme;
    const wg_input_t *in = c->in;
    const float before = *v;
    const bool was_active = c->active == id;
    const bool active = wg_behavior(c, id, r, true);
    if (active && !was_active) {
        c->press_v = *v;
        if (in->double_click || (in->mods & WG_MOD_CTRL)) { *v = def; c->press_v = def; }
    }
    if (active && (in->buttons & WG_BTN_LEFT)) {
        c->press_v += (float)(in->x - c->press_x) / (float)(r.w > 1 ? r.w : 1) * (shift(c) ? 0.2f : 1.f);
        c->press_x = in->x;
        *v = clamp01(c->press_v);
    }
    const float step = shift(c) ? 0.002f : 0.01f;
    if (c->hot == id && in->wheel && c->active == 0) *v = clamp01(*v + (float)in->wheel * step);
    const wg_keys_t keys = wg_focus_keys(c, id);
    if (keys.steps) *v = clamp01(*v + (float)keys.steps * step);
    if (keys.home) *v = 0.f;
    if (keys.end) *v = 1.f;
    if (keys.reset) *v = def;
    wg_fill(c, r, c->hot == id ? t->line : t->panel2);
    wg_fill(c, gui_rect(r.x, r.y, (int)lroundf(*v * (float)r.w), r.h), wg_mix(t->panel2, color ? color : t->accent, 110));
    wg_fill(c, gui_rect(r.x + (int)lroundf(*v * (float)(r.w - 1)), r.y, 1, r.h), color ? color : t->accent);
    wg_text_center(c, r, text, t->text, true);
    if (wg_has_focus(c, id)) wg_focus_ring(c, gui_inset(r, -2));
    return *v != before;
}

/* ---------------- drag and drop ---------------- */

void wg_drag_source(wg_ctx_t *c, int id, int kind, int value, const char *label) {
    const wg_input_t *in = c->in;
    if (c->active != id || !(in->buttons & WG_BTN_LEFT) || c->dnd_kind != WG_DND_NONE) return;
    if (abs(in->x - c->press_x) + abs(in->y - c->press_y) < DRAG_START_PX) return;
    c->dnd_kind = kind;
    c->dnd_value = value;
    c->dnd_from = id;
    c->dnd_x = c->press_x;
    c->dnd_y = c->press_y;
    snprintf(c->dnd_label, sizeof c->dnd_label, "%s", label ? label : "");
    c->active = ACTIVE_DND;
}

bool wg_drop_target(wg_ctx_t *c, gui_rect_t r, int kind, int *value) {
    if (c->dnd_kind != kind || !inside(r, c->in->x, c->in->y)) return false;
    if (c->dnd_dropped) { if (value) *value = c->dnd_value; return true; }
    wg_frame(c, r, c->theme.accent);
    wg_frame(c, gui_inset(r, 1), c->theme.accent);
    return false;
}

bool wg_dragging(const wg_ctx_t *c, int kind) { return c->dnd_kind == kind; }

/* ---------------- a popup menu ---------------- */

#define MENU_ROW 12
#define MENU_SEP 5

void wg_menu_open(wg_ctx_t *c, int id) {
    c->menu_id = id;
    c->menu_r = gui_rect(c->in->x + 2, c->in->y + 2, 0, 0);    // (its size: once its items are known, at wg_end)
    c->menu_sel = -1;
    c->menu_pick = -1;
    c->menu_new = true;
    c->menu_n = 0;
    c->menu_cy = 2;
}

bool wg_menu_is_open(const wg_ctx_t *c, int id) { return c->menu_id != 0 && (id == 0 || c->menu_id == id); }
void wg_menu_close(wg_ctx_t *c) { c->menu_id = 0; }

static wg_menu_item_t *menu_add(wg_ctx_t *c, int id, int kind, const char *label, const char *keys, bool enabled, bool checked) {
    if (c->menu_id != id || c->menu_n >= WG_MENU_MAX) return NULL;
    wg_menu_item_t *it = &c->menu_item[c->menu_n++];
    snprintf(it->label, sizeof it->label, "%s", label ? label : "");
    snprintf(it->keys, sizeof it->keys, "%s", keys ? keys : "");
    it->kind = (uint8_t)kind;
    it->enabled = enabled && kind == 0;
    it->checked = checked;
    it->y = (int16_t)c->menu_cy;
    it->h = (int16_t)(kind == 1 ? MENU_SEP : MENU_ROW);
    c->menu_cy += it->h;
    return it;
}

bool wg_menu_check(wg_ctx_t *c, int id, const char *label, const char *keys, bool enabled, bool checked) {
    wg_menu_item_t *it = menu_add(c, id, 0, label, keys, enabled, checked);
    if (!it) return false;
    const int i = (int)(it - c->menu_item);
    bool chosen = false;
    if (c->menu_pick == i) chosen = it->enabled;           // Enter, last frame
    const wg_input_t *in = &c->menu_in;
    const gui_rect_t r = gui_rect(c->menu_r.x + 1, c->menu_r.y + it->y, c->menu_r.w - 2, it->h);
    if (!c->menu_new && c->menu_r.w > 0 && inside(r, in->x, in->y)) {
        if (it->enabled) c->menu_sel = i;
        if ((in->released & (WG_BTN_LEFT | WG_BTN_RIGHT)) && it->enabled) chosen = true;
    }
    if (chosen) { c->menu_id = 0; c->menu_pick = -1; }
    return chosen;
}

bool wg_menu_item(wg_ctx_t *c, int id, const char *label, const char *keys, bool enabled) { return wg_menu_check(c, id, label, keys, enabled, false); }
void wg_menu_separator(wg_ctx_t *c, int id) { menu_add(c, id, 1, NULL, NULL, false, false); }
void wg_menu_title(wg_ctx_t *c, int id, const char *text) { menu_add(c, id, 2, text, NULL, false, false); }

static void draw_menu(wg_ctx_t *c) {
    if (!c->menu_id) return;
    const bool fresh = c->menu_new;
    c->menu_new = false;
    if (c->menu_n == 0 && !fresh) { c->menu_id = 0; return; }      // nothing added it: what it belonged to is gone
    const wg_input_t *in = &c->menu_in;
    if (!fresh) {                                                   // the keys: the arrows, Enter, Esc
        for (int k = 0; k < in->nkeys; k++) {
            if (!in->keys[k].down) continue;
            const int key = in->keys[k].key;
            if (key == WG_KEY_ESC) { c->menu_id = 0; return; }
            if (key == WG_KEY_ENTER && c->menu_sel >= 0) c->menu_pick = c->menu_sel;
            if (key == WG_KEY_UP || key == WG_KEY_DOWN) {
                const int dir = key == WG_KEY_DOWN ? 1 : -1;
                for (int n = 0, i = c->menu_sel; n < c->menu_n; n++) {
                    i = ((i < 0 && dir < 0 ? c->menu_n : i) + dir + c->menu_n) % c->menu_n;
                    if (c->menu_item[i].enabled) { c->menu_sel = i; break; }
                }
            }
        }
    }
    const wg_theme_t *t = &c->theme;
    int lw = 0, kw = 0;
    for (int i = 0; i < c->menu_n; i++) {
        const int a = wg_text_w(c, c->menu_item[i].label, c->menu_item[i].kind == 2), b = wg_text_w(c, c->menu_item[i].keys, true);
        if (a > lw) lw = a;
        if (b > kw) kw = b;
    }
    const int w = 14 + lw + (kw ? 14 + kw : 0) + 8, h = c->menu_cy + 2;
    int x = c->menu_r.x, y = c->menu_r.y;
    if (x + w > c->cv->w - 1) x = c->cv->w - 1 - w;
    if (y + h > c->cv->h - 1) y = c->cv->h - 1 - h;
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    c->menu_r = gui_rect(x, y, w, h);
    wg_fill(c, gui_rect(x + 2, y + 2, w, h), t->bg);               // a shadow
    wg_fill(c, c->menu_r, t->panel);
    wg_frame(c, c->menu_r, t->line);
    for (int i = 0; i < c->menu_n; i++) {
        const wg_menu_item_t *it = &c->menu_item[i];
        const gui_rect_t r = gui_rect(x + 1, y + it->y, w - 2, it->h);
        if (it->kind == 1) { wg_fill(c, gui_rect(r.x + 4, r.y + 2, r.w - 8, 1), t->line); continue; }
        if (it->kind == 2) { wg_text_small(c, r.x + 5, r.y + 9, it->label, t->accent); continue; }
        const bool sel = i == c->menu_sel && it->enabled;
        if (sel) wg_fill(c, r, t->panel2);
        if (it->checked) wg_fill(c, gui_rect(r.x + 4, r.y + 4, 4, 4), t->accent);
        wg_text(c, r.x + 12, r.y + 9, it->label, it->enabled ? t->text : t->dim);
        if (it->keys[0]) wg_text_small(c, r.x + r.w - 5 - wg_text_w(c, it->keys, true), r.y + 9, it->keys, t->dim);
    }
}
