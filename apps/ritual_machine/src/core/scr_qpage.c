// The quick pages' screen and knobs (ADR-065, core/pages.h): eight tiles, two across; K1..K4 drive the four in the half the cursor is in,
// with their own catch (Catch / Direct, as the MACHINE tab says). A sound's pages lie in ui->qp_sound (saved with the sound), a kit's in
// ui->qp_kit (saved in pads.cfg). ui->qp_open: 0 closed, 1..3 a sound page, 4..6 a kit page. No HAL: what changed goes back as QP_* flags.
#include "core/synth_ui.h"
#include "core/ui_internal.h"
#include "core/nav_graph.h"
#include "core/ui_screen.h"
#include "core/ui_theme.h"
#include "core/ui_widgets.h"
#include "core/audio.h"
#include "hal/hal_input.h"
#include "ui/gui.h"
#include <stdio.h>
#include <string.h>

typedef struct { synth_ui_t *ui; synth_params_t *params; seq_t *seq; rack_t *rack; } qp_ctx_t;

#define CAUGHT_WITHIN 0.02f      // of the value's range

static qpages_t *pages_of(synth_ui_t *ui) { return ui->qp_open > QPAGES ? &ui->qp_kit : &ui->qp_sound; }
static int page_of(const synth_ui_t *ui) { return (ui->qp_open - 1) % QPAGES; }
static int count_of(synth_ui_t *ui) { return pages_of(ui)->n[page_of(ui)]; }
static int cells_of(synth_ui_t *ui) { const int n = count_of(ui); return n < QPAGE_ITEMS ? n + 1 : n; }   // (the "+" after the last)
static const ctl_target_t *item_at(synth_ui_t *ui, int i) { return i >= 0 && i < count_of(ui) ? &pages_of(ui)->item[page_of(ui)][i] : NULL; }

void qpage_ui_open(synth_ui_t *ui, int open) {
    ui->qp_open = (uint8_t)(open < 0 || open > 2 * QPAGES ? 0 : open);
    ui->qp_sel = 0;
    ui->qp_latched = false;
    memset(ui->qp_key, 0, sizeof ui->qp_key);                 // every knob catches again
}

void qpage_ui_close(synth_ui_t *ui) { ui->qp_open = 0; ui->qp_latched = false; }

/* ---------------- a value: its name, text, place in its range, and setting it ---------------- */

static pseq_pattern_t *pattern_of(const synth_ui_t *ui) { return ui->pbank && ui->pbank->pat ? &ui->pbank->pat[ui->pbank->cur] : NULL; }
static bool is_trim(int k) { return k == PADP_START || k == PADP_END || k == PADP_LSTART; }

// How many places a pad setting with no continuous reading has (Mode, Loop ...); 0: it has a continuous one.
static int pad_steps_of(const pad_t *p, int k, int *at) {
    switch (k) {
        case PADP_MODE:  *at = p->mode;  return PAD_MODE_COUNT;
        case PADP_LOOP:  *at = p->loop;  return PAD_LOOP_COUNT;
        case PADP_NEXT:  *at = p->next;  return PAD_NEXT_COUNT;
        case PADP_BUS:   *at = p->bus;   return PAD_BUSES;
        case PADP_SNAP:  *at = p->snap;  return PAD_SNAP_COUNT;
        case PADP_GRID:  *at = p->grid;  return PAD_GRID_COUNT;
        case PADP_CHOKE: *at = p->choke; return PAD_CHOKES + 1;
        case PADP_MUTE:  *at = p->mute;  return 2;
        case PADP_SYNC:  *at = p->sync;  return 2;
        case PADP_POLY:  *at = p->poly;  return 2;
        case PADP_REPEAT: *at = p->repeat; return PAD_REP_COUNT;
        case PADP_XPOS:  *at = p->xpost; return 2;
        case PADP_FROM:  *at = p->from;  return 2;
        default: return 0;
    }
}

static void pattern_range(int k, int *lo, int *hi) {
    static const int l[PSP_COUNT] = {1, 0, 0, 0}, h[PSP_COUNT] = {SEQ_MAX_STEPS, 50, SQR_COUNT - 1, SQD_COUNT - 1};
    *lo = l[k]; *hi = h[k];
}

static uint8_t *pattern_field(pseq_pattern_t *p, int k) { return k == PSP_STEPS ? &p->steps : k == PSP_SWING ? &p->swing : k == PSP_RATE ? &p->rate : &p->dir; }

// The module of the pads' FX chains a value is of, NULL: gone, or it has no such value.
static rack_slot_t *pfx_slot(const synth_ui_t *ui, const ctl_target_t *t) {
    if (!ui->pads) return NULL;
    const int i = rack_find(&ui->pads->fx, t->id);
    if (i == RACK_NONE) return NULL;
    rack_slot_t *s = &ui->pads->fx.slot[i];
    return t->prm < rack_fx_param_count((module_type_t)s->type) ? s : NULL;
}
static void pfx_place(const rack_t *fx, const rack_slot_t *s, char *out, int n) {      // "B2": chain B's second
    int pos = 1;
    for (const rack_slot_t *q = fx->slot; q < s; q++) pos += q->row == s->row;
    snprintf(out, (size_t)n, "%c%d", 'A' + s->row, pos);
}
// A value with steps: 0..1 of its range.
static float pfx_norm(const rack_slot_t *s, int i) {
    if (rack_mparam_is_continuous((module_type_t)s->type, i)) return rack_mparam_norm(s, i);
    const param_desc_t *d = rack_mparam_desc((module_type_t)s->type, i);
    return d && d->max > d->min ? (s->v[i] - d->min) / (d->max - d->min) : 0.0f;
}
static bool pfx_set_norm(rack_slot_t *s, int i, float x) {
    if (rack_mparam_is_continuous((module_type_t)s->type, i)) return rack_mparam_set_norm(s, i, x);
    const param_desc_t *d = rack_mparam_desc((module_type_t)s->type, i);
    if (!d) return false;
    const float v = d->min + (float)(int)(x * (d->max - d->min) + 0.5f);
    if (v == s->v[i]) return false;
    s->v[i] = v;
    return true;
}

static bool qp_name(qp_ctx_t *c, const ctl_target_t *t, char *name, int nn, char *val, int nv) {
    if (t->kind == QP_KIND_PFX) {
        const rack_slot_t *s = pfx_slot(c->ui, t);
        if (!s) return false;
        char at[8];
        pfx_place(&c->ui->pads->fx, s, at, sizeof at);
        snprintf(name, (size_t)nn, "%s %s", at, rack_mparam_label((module_type_t)s->type, t->prm));
        rack_mparam_format(s, t->prm, val, nv);
        return true;
    }
    if (t->kind == QP_KIND_PAD) {
        if (!c->ui->pads || t->id >= PAD_COUNT || t->prm >= PADP_COUNT) return false;
        const pad_t *p = &c->ui->pads->pad[t->id];
        char l[8];
        pad_label(t->id, l, sizeof l);
        snprintf(name, (size_t)nn, "%s %s", l, pad_param_label((pad_param_t)t->prm));
        uint32_t rate = 0;
        const uint32_t frames = pads_ui_frames(p, &rate);
        pad_param_format(p, (pad_param_t)t->prm, frames, rate, val, nv);
        return true;
    }
    if (t->kind == QP_KIND_PSEQ) {
        static const char *const label[PSP_COUNT] = {"Seq Steps", "Seq Swing", "Seq Rate", "Seq Dir"};
        const pseq_pattern_t *p = pattern_of(c->ui);
        if (!p || t->prm >= PSP_COUNT) return false;
        snprintf(name, (size_t)nn, "%s", label[t->prm]);
        pseq_param_format(p, (pseq_param_t)t->prm, val, nv);
        return true;
    }
    return synth_ui_target_describe(c->params, c->seq, c->rack, t, name, nn, val, nv);
}

// 0..1 of the value's range; -1: none.
static float qp_norm(qp_ctx_t *c, const ctl_target_t *t) {
    if (t->kind == QP_KIND_PFX) { const rack_slot_t *s = pfx_slot(c->ui, t); return s ? pfx_norm(s, t->prm) : -1.0f; }
    if (t->kind == QP_KIND_PAD) {
        if (!c->ui->pads || t->id >= PAD_COUNT || t->prm >= PADP_COUNT) return -1.0f;
        const pad_t *p = &c->ui->pads->pad[t->id];
        int at = 0;
        const int n = pad_steps_of(p, t->prm, &at);
        return n ? (float)at / (float)(n - 1) : pad_param_norm(p, (pad_param_t)t->prm, pads_ui_frames(p, NULL));
    }
    if (t->kind == QP_KIND_PSEQ) {
        pseq_pattern_t *p = pattern_of(c->ui);
        if (!p || t->prm >= PSP_COUNT) return -1.0f;
        int lo, hi;
        pattern_range(t->prm, &lo, &hi);
        return (float)(*pattern_field(p, t->prm) - lo) / (float)(hi - lo);
    }
    if (t->kind == MACRO_MACRO) {
        const int pct = synth_ui_macro_pos(c->ui, c->params, c->seq, c->rack, t->prm, false);
        return pct < 0 ? -1.0f : (float)pct / 100.0f;
    }
    const float v = synth_ui_target_peek(c->params, c->seq, c->rack, t);
    return v >= 0.0f ? v : synth_ui_target_norm(c->params, c->seq, c->rack, t);
}

static int sound_flags(bool changed) { return changed ? QP_SOUND : 0; }
static int pad_flags(synth_ui_t *ui, int pad, bool changed) { if (changed) ui->qp_pad = (uint8_t)pad; return changed ? QP_PAD : 0; }

static int qp_set(qp_ctx_t *c, const ctl_target_t *t, float x) {
    x = x < 0.0f ? 0.0f : x > 1.0f ? 1.0f : x;
    if (t->kind == QP_KIND_PFX) { rack_slot_t *s = pfx_slot(c->ui, t); return s && pfx_set_norm(s, t->prm, x) ? QP_FX : 0; }
    if (t->kind == QP_KIND_PAD) {
        if (!c->ui->pads || t->id >= PAD_COUNT || t->prm >= PADP_COUNT) return 0;
        pad_t *p = &c->ui->pads->pad[t->id];
        if (is_trim(t->prm)) return pad_flags(c->ui, t->id, pads_ui_trim(c->ui, t->id, t->prm, 0, x));
        return pad_flags(c->ui, t->id, pad_param_set_norm(p, (pad_param_t)t->prm, x, pads_ui_frames(p, NULL)));
    }
    if (t->kind == QP_KIND_PSEQ) {
        pseq_pattern_t *p = pattern_of(c->ui);
        if (!p || t->prm >= PSP_COUNT) return 0;
        int lo, hi;
        pattern_range(t->prm, &lo, &hi);
        int v = lo + (int)(x * (float)(hi - lo) + 0.5f);
        if (t->prm == PSP_SWING) v = (v + 2) / 5 * 5;
        uint8_t *f = pattern_field(p, t->prm);
        if (*f == v) return 0;
        *f = (uint8_t)v;
        return QP_PSEQ;
    }
    return sound_flags(synth_ui_target_set(c->params, c->seq, c->rack, t, x));
}

float qpage_ui_norm(synth_ui_t *ui, synth_params_t *params, seq_t *seq, rack_t *rack, const ctl_target_t *t) { qp_ctx_t c = {ui, params, seq, rack}; return qp_norm(&c, t); }
int   qpage_ui_set(synth_ui_t *ui, synth_params_t *params, seq_t *seq, rack_t *rack, const ctl_target_t *t, float x) { qp_ctx_t c = {ui, params, seq, rack}; return qp_set(&c, t, x); }
bool  qpage_ui_name(synth_ui_t *ui, synth_params_t *params, seq_t *seq, rack_t *rack, const ctl_target_t *t, char *name, int nn, char *val, int nv) {
    qp_ctx_t c = {ui, params, seq, rack};
    return qp_name(&c, t, name, nn, val, nv);
}

static int qp_step(qp_ctx_t *c, const ctl_target_t *t, int dir) {
    if (t->kind == QP_KIND_PFX) { rack_slot_t *s = pfx_slot(c->ui, t); return s && rack_mparam_adjust(s, t->prm, dir) ? QP_FX : 0; }
    if (t->kind == QP_KIND_PAD) {
        if (!c->ui->pads || t->id >= PAD_COUNT || t->prm >= PADP_COUNT) return 0;
        pad_t *p = &c->ui->pads->pad[t->id];
        if (is_trim(t->prm)) return pad_flags(c->ui, t->id, pads_ui_trim(c->ui, t->id, t->prm, dir, 0.0f));
        return pad_flags(c->ui, t->id, pad_param_adjust(p, (pad_param_t)t->prm, dir, pads_ui_frames(p, NULL)));
    }
    if (t->kind == QP_KIND_PSEQ) {
        pseq_pattern_t *p = pattern_of(c->ui);
        return p && t->prm < PSP_COUNT && pseq_param_adjust(p, (pseq_param_t)t->prm, dir) ? QP_PSEQ : 0;
    }
    return sound_flags(synth_ui_target_step(c->params, c->seq, c->rack, t, dir));
}

/* ---------------- the knobs ---------------- */

static uint32_t item_key(const ctl_target_t *t) { return 1u << 31 | (uint32_t)t->kind << 24 | (uint32_t)t->id << 16 | t->prm; }
static int knob_item(const synth_ui_t *ui, int k) { return (ui->qp_sel / SYNTH_UI_COL_KNOBS) * SYNTH_UI_COL_KNOBS + k; }

// Knob k still on its value: it caught it, and nothing else has moved the value since.
static bool knob_on(qp_ctx_t *c, int k, const ctl_target_t *t, float norm) {
    const float off = norm - c->ui->qp_set[k];
    return c->rack->cfg.knob_mode || (c->ui->qp_key[k] == item_key(t) && c->ui->qp_caught[k] && off < 0.001f && off > -0.001f);
}

int qpage_ui_knob(synth_ui_t *ui, synth_params_t *params, seq_t *seq, rack_t *rack, int k, int value) {
    if (!ui->qp_open || k < 0 || k >= SYNTH_UI_COL_KNOBS) return 0;
    qp_ctx_t c = {ui, params, seq, rack};
    const int was = ui->knob_val[k];
    ui->knob_val[k] = value;                                              // (where it stands: the macros' catch is measured from there)
    const ctl_target_t *t = item_at(ui, knob_item(ui, k));
    if (!t) return 0;
    const float norm = qp_norm(&c, t);
    if (norm < 0.0f) return 0;
    const float x = (float)value / (float)INPUT_VALUE_MAX;
    if (!knob_on(&c, k, t, norm)) {
        const float prev = ui->qp_key[k] == item_key(t) && was >= 0 ? (float)was / (float)INPUT_VALUE_MAX : -1.0f;
        const bool near = x - norm <= CAUGHT_WITHIN && norm - x <= CAUGHT_WITHIN;
        const bool crossed = prev >= 0.0f && (prev - norm) * (x - norm) <= 0.0f;
        ui->qp_key[k] = item_key(t);
        ui->qp_caught[k] = near || crossed;
        ui->qp_set[k] = norm;
        if (!ui->qp_caught[k]) return 0;
    }
    const int flags = qp_set(&c, t, x);
    ui->qp_key[k] = item_key(t);
    ui->qp_caught[k] = true;
    ui->qp_set[k] = qp_norm(&c, t);                                       // (a stepped value lands where it can)
    return flags;
}

bool qpage_ui_knob_text(synth_ui_t *ui, synth_params_t *params, seq_t *seq, rack_t *rack, int k, char *name, int nn, char *val, int nv) {
    qp_ctx_t c = {ui, params, seq, rack};
    const ctl_target_t *t = ui->qp_open && k >= 0 && k < SYNTH_UI_COL_KNOBS ? item_at(ui, knob_item(ui, k)) : NULL;
    return t && qp_name(&c, t, name, nn, val, nv);
}

void qpage_ui_cell(const synth_ui_t *ui_, const synth_params_t *params, const seq_t *seq, const rack_t *rack, int k, legend_cell_t *cell) {
    qp_ctx_t c = {(synth_ui_t *)ui_, (synth_params_t *)params, (seq_t *)seq, (rack_t *)rack};   // (read only; measuring walks and returns)
    ui_legend_cell_none(cell);
    if (!c.ui->qp_open || k < 0 || k >= SYNTH_UI_COL_KNOBS) return;
    const ctl_target_t *t = item_at(c.ui, knob_item(c.ui, k));
    if (!t) return;
    char name[24], val[24];
    if (!qp_name(&c, t, name, sizeof name, val, sizeof val)) { snprintf(cell->label, sizeof cell->label, "gone"); cell->state = 1; return; }
    const char *sp = strrchr(name, ' ');
    snprintf(cell->label, sizeof cell->label, "%.9s", sp ? sp + 1 : name);   // (a narrow cell: the setting's own word; K says which tile)
    cell->value = qp_norm(&c, t);
    cell->knob = c.ui->knob_val[k] >= 0 ? (float)c.ui->knob_val[k] / (float)INPUT_VALUE_MAX : -1.0f;
    cell->state = knob_on(&c, k, t, cell->value) ? 1 : 0;
}

/* ---------------- the events ---------------- */

int qpage_ui_event(synth_ui_t *ui, synth_params_t *params, seq_t *seq, rack_t *rack, ui_event_t e) {
    if (!ui->qp_open) return 0;
    qp_ctx_t c = {ui, params, seq, rack};
    const int cells = cells_of(ui);
    if (ui->qp_sel >= cells) ui->qp_sel = (uint8_t)(cells - 1);
    const ctl_target_t *t = item_at(ui, ui->qp_sel);
    int dx = 0, dy = 0;
    switch (e) {
        case UI_NAV_LEFT: case UI_LEFT:   dx = -1; break;
        case UI_NAV_RIGHT: case UI_RIGHT: dx = 1; break;
        case UI_NAV_UP:    dy = -1; break;
        case UI_NAV_DOWN:  dy = 1; break;
        case UI_UP: case UI_PAGE_PREV: case UI_DOWN: case UI_PAGE_NEXT: {       // encoder A: the pages
            const int dir = e == UI_UP || e == UI_PAGE_PREV ? -1 : 1;
            qpage_ui_open(ui, ((ui->qp_open - 1) / QPAGES) * QPAGES + (page_of(ui) + dir + QPAGES) % QPAGES + 1);
            return 0;
        }
        case UI_VALUE_INC: return t ? qp_step(&c, t, 1) : 0;
        case UI_VALUE_DEC: return t ? qp_step(&c, t, -1) : 0;
        case UI_LATCH: case UI_SELECT:
            if (!t) return QP_ADD;
            ui->qp_latched = !ui->qp_latched;
            return 0;
        case UI_BACK:
            if (ui->qp_latched) { ui->qp_latched = false; return 0; }
            return QP_CLOSE;
        default: return 0;
    }
    if (ui->qp_latched && t) {                                            // latched: left / right one step, up / down four
        int flags = 0;
        for (int i = 0; i < (dy ? 4 : 1); i++) flags |= qp_step(&c, t, dx > 0 || dy < 0 ? 1 : -1);
        return flags;
    }
    ui->qp_latched = false;
    int to = ui->qp_sel + 2 * dy + dx;
    if (to >= cells && dy > 0) to = cells - 1;                            // (down from the last row's left: the "+")
    if (to >= 0 && to < cells) ui->qp_sel = (uint8_t)to;
    return 0;
}

/* ---------------- the screen ---------------- */

static void text(u8g2_t *g, int x, int y, const char *s, ui_colour_t col, bool dark) {
    ui_ink(g, col);
    u8g2_SetDrawColor(g, dark ? 0 : 1);
    u8g2_DrawStr(g, x, y + 7, s);
    u8g2_SetDrawColor(g, 1);
    ui_ink(g, UC_TEXT);
}

static void draw_tile(u8g2_t *g, qp_ctx_t *c, gui_rect_t r, int i) {
    const ctl_target_t *t = item_at(c->ui, i);
    const bool sel = i == c->ui->qp_sel, inv = sel && c->ui->qp_latched;
    if (inv) u8g2_DrawBox(g, r.x, r.y, r.w, r.h);
    else {
        if (t) ui_fill(g, r.x, r.y, r.w, r.h, UC_PANEL);
        if (sel) { ui_ink(g, UC_CURSOR); u8g2_DrawFrame(g, r.x, r.y, r.w, r.h); ui_ink(g, UC_TEXT); }
        else if (!ui_colour(g)) u8g2_DrawHLine(g, r.x + 2, r.y + r.h - 1, r.w - 4);
    }
    if (!t) { text(g, r.x + (r.w - u8g2_GetStrWidth(g, "+ add")) / 2, r.y + (r.h - 7) / 2 - 1, "+ add", UC_DIM, false); return; }
    char name[24], val[24] = "";
    if (!qp_name(c, t, name, sizeof name, val, sizeof val)) { snprintf(name, sizeof name, "gone"); val[0] = 0; }
    u8g2_SetClipWindow(g, r.x, r.y, r.x + r.w - 1, r.y + r.h);
    text(g, r.x + 3, r.y + 2, name, inv ? UC_TEXT : UC_DIM, inv);
    text(g, r.x + 3, r.y + 11, val, UC_TEXT, inv);
    const float norm = qp_norm(c, t);
    const int k = i - knob_item(c->ui, 0);
    if (k >= 0 && k < SYNTH_UI_COL_KNOBS && norm >= 0.0f) {               // its knob, and the way to turn it until it catches
        char kn[6];
        const float at = c->ui->knob_val[k] >= 0 ? (float)c->ui->knob_val[k] / (float)INPUT_VALUE_MAX : -1.0f;
        snprintf(kn, sizeof kn, "K%d%s", k + 1, knob_on(c, k, t, norm) || at < 0.0f ? "" : at < norm ? ">" : "<");
        text(g, r.x + r.w - u8g2_GetStrWidth(g, kn) - 3, r.y + 11, kn, inv ? UC_TEXT : ui_section_colour(c->ui), inv);
    }
    if (norm >= 0.0f) {
        const int w = r.w - 6, y = r.y + r.h - 5, fill = (int)(norm * (float)w + 0.5f);
        ui_ink(g, UC_DIM);
        u8g2_SetDrawColor(g, inv ? 0 : 1);
        u8g2_DrawHLine(g, r.x + 3, y + 1, w);
        ui_ink(g, inv ? UC_TEXT : ui_section_colour(c->ui));
        if (fill > 0) u8g2_DrawBox(g, r.x + 3, y, fill, 3);
        u8g2_SetDrawColor(g, 1);
        ui_ink(g, UC_TEXT);
    }
    u8g2_SetMaxClipWindow(g);
}

void qpage_ui_draw(const synth_ui_t *ui_, const synth_params_t *params, const seq_t *seq, const rack_t *rack, u8g2_t *g) {
    qp_ctx_t c = {(synth_ui_t *)ui_, (synth_params_t *)params, (seq_t *)seq, (rack_t *)rack};   // (read only; measuring walks and returns)
    const synth_ui_t *ui = ui_;
    gui_style_t style;
    const int content_h = u8g2_GetDisplayHeight(g) - ui_legend_h(g);
    gui_style_init(&style, u8g2_GetDisplayWidth(g), content_h);
    ui_clear(g);
    uw_frame_begin(ui->now_ms);                                       // (the sliding texts' clock)
    gui_begin(g, &style);
    const uint8_t mode = g->font_decode.is_transparent;
    u8g2_SetFontMode(g, 1);                                               // (letters over the tiles' panel: their own pixels only)
    gui_rect_t screen = gui_rect(0, 0, u8g2_GetDisplayWidth(g), content_h);
    gui_take_top(&screen, ui_tabs_h(ui));
    const gui_rect_t bar = gui_take_top(&screen, GUI_BAR_H);
    const gui_rect_t header = gui_rect(bar.x, bar.y, bar.w, bar.h - 1);
    u8g2_DrawHLine(g, bar.x, gui_bottom(bar) - 1, bar.w);
    int x = header.x;
    if (ui->hdr_sec) x += ui_section_badge(g, header.x, header.y, header.h, ui, false) + 4;
    char title[16];
    snprintf(title, sizeof title, ui->qp_open > QPAGES ? "KIT %d" : "SOUND %d", page_of(ui) + 1);
    u8g2_DrawStr(g, x, gui_text_center(g, header, title).y, title);
    const int used = ui_header_marks(g, header.x + header.w, header.y, header.h, ui);
    for (int p = 0; p < QPAGES; p++) {                                    // which of the three
        const int px = header.x + header.w - used - 4 - (QPAGES - p) * 6, py = header.y + header.h / 2 - 2;
        if (p == page_of(ui)) u8g2_DrawBox(g, px, py, 4, 4); else u8g2_DrawFrame(g, px, py, 4, 4);
    }
    const int rows = QPAGE_ITEMS / 2, h = screen.h / rows, w = screen.w / 2, cells = cells_of(c.ui);
    for (int i = 0; i < cells; i++) draw_tile(g, &c, gui_rect(screen.x + (i % 2) * w, screen.y + (i / 2) * h, w - 1, h - 1), i);
    u8g2_SetFontMode(g, mode);
    ui_tabs_draw(g, ui);
}

/* ---------------- "+ add": what a page can take ---------------- */

enum { QG_GENERAL = 200, QG_SEQ, QG_MACROS, QG_PAD, QG_TONE, QG_PATTERN, QG_FX = 220 };     // below them: a node of the map; QG_FX + i: the pads' FX module i

typedef struct { ctl_target_t *out; int n, max; qp_ctx_t *c; } qp_list_t;

// Where the open page has a value, -1: it has not.
static int on_page(synth_ui_t *ui, const ctl_target_t *t) {
    for (int i = 0; i < count_of(ui); i++) if (ctl_target_same(item_at(ui, i), t)) return i;
    return -1;
}

// A value into the list: once, one that reads.
static void offer(qp_list_t *l, ctl_target_t t) {
    char name[24], val[24];
    if (l->n >= l->max || !qp_name(l->c, &t, name, sizeof name, val, sizeof val)) return;
    for (int i = 0; i < l->n; i++) if (ctl_target_same(&l->out[i], &t)) return;
    l->out[l->n++] = t;
}

static void offer_page(qp_list_t *l, const page_t *pg) {
    synth_ui_t *ui = l->c->ui;
    if (pg->graph == GRAPH_STR_VOICES) {                        // VOICES: its table's cells
        for (int cell = 0; cell < STR_VOX * STV_COUNT; cell++)
            offer(l, (ctl_target_t){MACRO_GLOBAL, 0, (uint16_t)str_voice_param(cell / STV_COUNT, (str_vox_t)(cell % STV_COUNT))});
        return;
    }
    const int row = ui->row, pt = ui->eg_pt;
    ui->row = 0;                                                // (an operator's page: its values, not its envelope's point)
    for (int p = 0; p < (pg->graph == GRAPH_EG ? 4 : 1); p++) { // an EG: each of its four points
        if (pg->graph == GRAPH_EG) ui->eg_pt = (uint8_t)p;
        for (int i = 1; i <= pg->count; i++) {
            ctl_target_t t;
            if (ui_page_row_knobbable(l->c->rack, pg, i) && ui_page_row_target(ui, l->c->rack, pg, i, &t)) offer(l, t);
        }
    }
    ui->row = row;
    ui->eg_pt = (uint8_t)pt;
}

int qpage_ui_values(synth_ui_t *ui, synth_params_t *params, seq_t *seq, rack_t *rack, int group, ctl_target_t *out, int max) {
    if (!ui->qp_open) return 0;
    qp_ctx_t c = {ui, params, seq, rack};
    qp_list_t l = {out, 0, max, &c};
    const bool kit = ui->qp_open > QPAGES;
    if (kit != (group >= QG_PAD)) return 0;
    ctl_target_t pads[QP_LIST];
    if (group >= QG_FX) {
        const int i = group - QG_FX;
        if (!ui->pads || i >= ui->pads->fx.count) return 0;
        const rack_slot_t *s = &ui->pads->fx.slot[i];
        for (int p = 0; p < rack_fx_param_count((module_type_t)s->type); p++) offer(&l, (ctl_target_t){QP_KIND_PFX, (uint8_t)s->id, (uint16_t)p});
        return l.n;
    }
    switch (group) {
        case QG_GENERAL:
            for (int r = 1; r < 32; r++) {
                const int id = scr_general_setting(r);
                if (id >= 0 && id != CFGP_TYPE && id != CFGP_VOICES && id != CFGP_PATCH) offer(&l, (ctl_target_t){MACRO_CFG, 0, (uint8_t)id});
            }
            offer(&l, (ctl_target_t){MACRO_CFG, 0, CFGP_GLIDE});        // (the VOICES tab's two that change live)
            offer(&l, (ctl_target_t){MACRO_CFG, 0, CFGP_LEGATO});
            break;
        case QG_SEQ:
            for (int i = 0; i < ui->page_count; i++) {
                page_t pg;
                get_page(ui, rack, i, &pg);
                if (pg.graph == GRAPH_SEQ_CFG) offer_page(&l, &pg);
            }
            break;
        case QG_MACROS:
            for (int k = 0; k < SYNTH_UI_MACROS; k++) if (ui->macro[k].n) offer(&l, (ctl_target_t){MACRO_MACRO, 0, (uint16_t)k});
            break;
        case QG_PAD:
        case QG_TONE: {
            const int n = pads_ui_values(group == QG_TONE, pads_ui_pad(ui), pads, QP_LIST);
            for (int i = 0; i < n; i++) offer(&l, pads[i]);
            break;
        }
        case QG_PATTERN:
            for (int k = 0; k < PSP_COUNT; k++) offer(&l, (ctl_target_t){QP_KIND_PSEQ, 0, (uint16_t)k});
            break;
        default: {                                              // a node of the map: all its pages
            if (!synth_ui_node_has_page(rack, group)) break;
            int defs[UI_NODE_PAGES];
            const int n = ui_node_page_list(rack, group, defs);
            for (int i = 0; i < n; i++) {
                page_t pg;
                ui_node_page(rack, group, defs[i], &pg);
                offer_page(&l, &pg);
            }
            break;
        }
    }
    return l.n;
}

int qpage_ui_groups(synth_ui_t *ui, synth_params_t *params, seq_t *seq, rack_t *rack, uint8_t *group, int max) {
    ctl_target_t tmp[QP_LIST];
    int n = 0;
    const int order[] = {NAV_VOICE, NAV_OP0, NAV_OP0 + 1, NAV_OP0 + 2, NAV_OP0 + 3, NAV_OP0 + 4, NAV_OP0 + 5};   // the voice, its boxes
    for (int i = 0; i < 7 + rack->count + 6; i++) {
        const int g = i < 7 ? order[i] : i < 7 + rack->count ? i - 7 : QG_GENERAL + i - 7 - rack->count;
        if (n < max && qpage_ui_values(ui, params, seq, rack, g, tmp, QP_LIST)) group[n++] = (uint8_t)g;
    }
    for (int i = 0; ui->pads && i < ui->pads->fx.count; i++)
        if (n < max && qpage_ui_values(ui, params, seq, rack, QG_FX + i, tmp, QP_LIST)) group[n++] = (uint8_t)(QG_FX + i);
    return n;
}

void qpage_ui_group_name(const synth_ui_t *ui, const rack_t *rack, int group, char *out, int n) {
    char l[8];
    pad_label(pads_ui_pad(ui), l, sizeof l);
    if (group >= QG_FX) {
        if (!ui->pads || group - QG_FX >= ui->pads->fx.count) { snprintf(out, (size_t)n, "?"); return; }
        const rack_slot_t *s = &ui->pads->fx.slot[group - QG_FX];
        pfx_place(&ui->pads->fx, s, l, sizeof l);
        snprintf(out, (size_t)n, "%s %s", l, rack_type_name((module_type_t)s->type));
        return;
    }
    switch (group) {
        case QG_GENERAL: snprintf(out, (size_t)n, "General"); return;
        case QG_SEQ:     snprintf(out, (size_t)n, "Sequencer"); return;
        case QG_MACROS:  snprintf(out, (size_t)n, "Macros"); return;
        case QG_PAD:     snprintf(out, (size_t)n, "Pad %s", l); return;
        case QG_TONE:    snprintf(out, (size_t)n, "%s tone", l); return;
        case QG_PATTERN: snprintf(out, (size_t)n, "Pattern"); return;
        default: break;
    }
    if (group >= 0 && group < rack->count) { rack_slot_name(rack, group, out, n); return; }
    int defs[UI_NODE_PAGES];
    page_t pg;
    if (synth_ui_node_has_page(rack, group) && ui_node_page_list(rack, group, defs)) {
        ui_node_page(rack, group, defs[0], &pg);
        snprintf(out, (size_t)n, "%s", pg.title);
    } else snprintf(out, (size_t)n, "?");
}

// "<the value's own words>  <what it is now>": the group already says whose it is. One the open page has: a cross at the line's end.
void qpage_ui_value_label(synth_ui_t *ui, synth_params_t *params, seq_t *seq, rack_t *rack, const ctl_target_t *t, char *out, int n) {
    qp_ctx_t c = {ui, params, seq, rack};
    char name[24], val[24];
    if (!qp_name(&c, t, name, sizeof name, val, sizeof val)) { snprintf(out, (size_t)n, "gone"); return; }
    const char *own = name;
    const int slot = t->kind == MACRO_MODULE ? rack_find(rack, t->id) : RACK_NONE;
    if (slot != RACK_NONE) {                                     // (a module's name may have a space: "1 OC")
        char nm[8];
        rack_slot_name(rack, slot, nm, sizeof nm);
        const size_t len = strlen(nm);
        if (!strncmp(name, nm, len) && name[len] == ' ') own = name + len + 1;
    } else if ((t->kind == QP_KIND_PAD || t->kind == QP_KIND_PFX) && strchr(name, ' ')) own = strchr(name, ' ') + 1;
    const bool on = on_page(ui, t) >= 0;
    snprintf(out, (size_t)(on ? n - 2 : n), "%s  %s", own, val);
    if (on) strcat(out, "\tx");
}
