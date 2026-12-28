// The Pads section's screens (ADR-041 decision 25): the grid of the bank shown, full screen, and the selected pad's editor (a declarative
// screen, see ui_screen.h). The grid: 4 x 4 cells (pad number, mode / loop, the start of its sample's name, mute and choke marks); a pad
// that sounds is drawn inverted, the selected one has a double frame. The editor: the sample's overview with the trim across the top, then
// the settings in two columns. The app (app/app_pads.c) owns the pads, plays them and sends every change to the engine.
#include "core/ui_theme.h"
#include "core/ui_screen.h"
#include "core/ui_widgets.h"
#include "core/fine_step.h"
#include <stdio.h>
#include <string.h>

/* ---------------- the sample library, by name ---------------- */

// Catalog index of a pad's sample, -1 = none / not in the catalog (the app takes a pad's file into it: not on this card, or not yet).
static int file_index(const char *name) { return name[0] ? audio_sample_find(name) : -1; }

static bool file_info(const pad_t *p, audio_sample_info_t *in) {
    const int i = file_index(p->file);
    return i >= 0 && audio_sample_info(i, in);
}

static bool file_has_loop(const audio_sample_info_t *in) { return in->loop_mode != 0 && in->loop_end > in->loop_start + 1; }

uint32_t pads_ui_frames(const pad_t *p, uint32_t *rate) {
    audio_sample_info_t in;
    const bool have = file_info(p, &in) && !in.pending;
    if (rate) *rate = have ? in.rate : 0;
    return have ? in.frames : 0;
}

/* ---------------- the editor ---------------- */

// The pad the editor is on; the EDIT page over a Sampler's file works on that file as a pad of its own (synth_ui.h smp_pad).
static pad_t *cur_pad(const ui_ctx_t *c) { return c->ui->smp_ed ? &c->ui->smp_pad : &c->ui->pads->pad[pads_ui_pad(c->ui)]; }

static void pad_value(const ui_ctx_t *c, char *out, int n) {
    const pad_t *p = cur_pad(c);
    audio_sample_info_t in;
    const bool have = file_info(p, &in);
    pad_param_format(p, (pad_param_t)c->arg, have ? in.frames : 0, have ? in.rate : 0, out, n);
    if (c->arg == PADP_FILE && p->file[0] && !have) snprintf(out, (size_t)n, "%s?", pad_file_base(p->file));   // not on this card
}

static bool file_has_loop(const audio_sample_info_t *in);

// A trim point moved one step (dir +1 / -1) or set by a knob (x 0..1, dir 0), through the pad's Snap (decision 40). Beat and 1/16: the
// next grid point; Attack: the next attack of the onset scan (none while it scans: a plain step); Zero: a plain step, then the zero
// crossing nearest to it in that direction (only where the sample is in memory: elsewhere the plain step). True when it changed.
bool pads_ui_trim(synth_ui_t *ui, int pad, int param, int dir, float x) { return pads_ui_trim_of(ui, &ui->pads->pad[pad], param, dir, x); }

bool pads_ui_trim_of(const synth_ui_t *ui, pad_t *p, int param, int dir, float x) {
    const pad_param_t k = (pad_param_t)param;
    audio_sample_info_t in;
    const int fi = file_index(p->file);
    if (fi < 0 || !audio_sample_info(fi, &in) || in.pending || in.frames < 4) return false;
    const pad_t old = *p;
    const uint32_t cur = k == PADP_START ? p->start : k == PADP_END ? pad_end(p, in.frames) : pad_lstart(p, in.frames);
    if (dir) pad_param_adjust(p, k, dir, in.frames);                      // the plain step (fine steps included) ...
    else pad_param_set_norm(p, k, x, in.frames);                          // ... or the knob's place
    const uint32_t raw = k == PADP_START ? p->start : k == PADP_END ? pad_end(p, in.frames) : pad_lstart(p, in.frames);
    int64_t to = -1;
    switch (p->snap) {
        case PAD_SNAP_BEAT: case PAD_SNAP_16TH:
            to = pad_snap_grid(p, k, dir ? cur : raw, dir, in.frames, in.rate, ui->clock_bpm);
            break;
        case PAD_SNAP_ATTACK: {
            uint32_t on[64];
            uint16_t str[64];
            const int n = audio_sample_onsets(fi, on, str, 64);
            for (int i = 0; i < n; i++) {
                const int64_t f = on[i];
                if (dir > 0 && f > cur && (to < 0 || f < to)) to = f;
                if (dir < 0 && f < cur && (to < 0 || f > to)) to = f;
                if (!dir && (to < 0 || (f > raw ? f - raw : raw - f) < (to > raw ? to - raw : raw - to))) to = f;
            }
        } break;
        case PAD_SNAP_ZERO: to = audio_sample_zero(fi, raw, dir); break;
        default: break;
    }
    if (to >= 0) pad_set_trim(p, k, to, in.frames);
    return memcmp(&old, p, sizeof old) != 0;
}

static bool pad_adjust(const ui_ctx_t *c, int dir) {
    pad_t *p = cur_pad(c);
    audio_sample_info_t in;
    const bool have = file_info(p, &in);
    const uint32_t frames = have && !in.pending ? in.frames : 0;
    if (c->arg == PADP_START || c->arg == PADP_END || c->arg == PADP_LSTART) return pads_ui_trim(c->ui, pads_ui_pad(c->ui), (pad_param_t)c->arg, dir, 0.0f);
    if (c->arg == PADP_LOOP) {                           // Off / Trim / File; File only when the file has loop points
        const bool file_loop = have && file_has_loop(&in);
        const uint8_t was = p->loop;
        pad_param_adjust(p, PADP_LOOP, dir, frames);
        if (p->loop == PAD_LOOP_FILE && !file_loop) pad_param_adjust(p, PADP_LOOP, dir, frames);
        return p->loop != was;
    }
    if (c->arg != PADP_FILE) return pad_param_adjust(p, (pad_param_t)c->arg, dir, frames);
    c->ui->br_req = BROWSE_PAD;                          // the sample: the browser (the app opens it; a push on the row too)
    return false;
}

static const char *pad_label_dyn(const ui_ctx_t *c) { return pad_param_label((pad_param_t)c->arg); }

static void chop_refresh(synth_ui_t *ui);

// The loop rows only while the pad loops (LStr for the Trim loop: a file loop has its own points).
static bool en_loop(const ui_ctx_t *c) { return cur_pad(c)->loop != PAD_LOOP_OFF; }
static bool en_trim_loop(const ui_ctx_t *c) { return cur_pad(c)->loop == PAD_LOOP_TRIM; }
static bool en_xfade(const ui_ctx_t *c) { return cur_pad(c)->loop != PAD_LOOP_OFF && cur_pad(c)->xfade_ms > 0; }
static bool en_from(const ui_ctx_t *c) { return cur_pad(c)->loop != PAD_LOOP_OFF && (cur_pad(c)->grid != PAD_GRID_OFF || cur_pad(c)->sync); }
// Clear: the pad emptied (the app asks first: app_pads.c); only on a pad that holds a sample.
static bool en_has_file(const ui_ctx_t *c) { return cur_pad(c)->file[0] != 0; }
static void pad_clear(const ui_ctx_t *c) { c->ui->pad_clear_req = true; }

#define ROW(r, col, span, k, en) {"", EL_VALUE, r, col, span, pad_value, pad_adjust, NULL, NULL, en, pad_label_dyn, k, 0}
#define ROWH(r, col, span, k, en) {"", EL_VALUE, r, col, span, pad_value, pad_adjust, NULL, NULL, en, pad_label_dyn, k, EF_HIDE_WHEN_DISABLED}
// PLAY: the sample, how it plays, where it starts and loops, when it starts (decision 42: the editor's pages PLAY / TONE / CHOP)
static const el_def_t elements[] = {
    ROW(0, 0, 2, PADP_FILE, NULL),
    ROW(1, 0, 1, PADP_MODE, NULL), ROW(2, 0, 1, PADP_START, NULL), ROW(3, 0, 1, PADP_END, NULL), ROW(4, 0, 1, PADP_LOOP, NULL),
    ROWH(5, 0, 1, PADP_LSTART, en_trim_loop), ROWH(6, 0, 1, PADP_XFADE, en_loop), ROWH(7, 0, 1, PADP_XPOS, en_xfade),
    ROW(8, 0, 1, PADP_TAIL, NULL),
    ROW(1, 1, 1, PADP_GRID, NULL), ROWH(2, 1, 1, PADP_SYNC, en_loop), ROWH(3, 1, 1, PADP_FROM, en_from), ROW(4, 1, 1, PADP_SNAP, NULL),
    ROW(5, 1, 1, PADP_NEXT, NULL), ROW(6, 1, 1, PADP_CHOKE, NULL), ROW(7, 1, 1, PADP_MUTE, NULL),
    ROW(8, 1, 1, PADP_BUS, NULL), ROW(9, 1, 1, PADP_POLY, NULL),
    {"Clear", EL_BUTTON, 9, 0, 1, NULL, NULL, pad_clear, NULL, en_has_file, NULL, 0, EF_HIDE_WHEN_DISABLED},
};
// TONE: level, pan, pitch, the filter (its response drawn below)
static const el_def_t tone_elements[] = {
    ROW(0, 0, 1, PADP_LEVEL, NULL), ROW(1, 0, 1, PADP_PAN, NULL), ROW(2, 0, 1, PADP_TUNE, NULL), ROW(3, 0, 1, PADP_FINE, NULL),
    ROW(0, 1, 1, PADP_CUT, NULL), ROW(1, 1, 1, PADP_RES, NULL), ROW(2, 1, 1, PADP_REPEAT, NULL),
};
#undef ROW
#undef ROWH
#define N_ELEMENTS ((int)(sizeof elements / sizeof elements[0]))
#define N_TONE ((int)(sizeof tone_elements / sizeof tone_elements[0]))
#define WAVE_H 24                                        // the sample overview across the top (3 grid rows)
#define ROW_H  GUI_GRID                                  // 8 px rows, as on the module pages
#define PLAY_ROWS 10
// The overview's height: WAVE_H, less on a screen that also shows the knob legend (PLAY's 10 rows must fit under it).
static int wave_h(gui_rect_t area) { const int h = area.h - 2 - PLAY_ROWS * ROW_H; return h > WAVE_H ? WAVE_H : h < 12 ? 12 : h; }

// The overview on top, the sample row across the width, then two columns of 8 px rows.
static void layout(u8g2_t *g, const gui_style_t *st, const ui_ctx_t *c, gui_rect_t area, gui_rect_t *rect) {
    (void)g; (void)st; (void)c;
    const int y0 = area.y + wave_h(area) + 2, half = area.w / 2;
    for (int i = 0; i < N_ELEMENTS; i++) {
        const el_def_t *e = &elements[i];
        rect[i] = gui_rect(area.x + e->col * half, y0 + e->row * ROW_H, e->span * half - 1, ROW_H);
    }
}

static void tone_layout(u8g2_t *g, const gui_style_t *st, const ui_ctx_t *c, gui_rect_t area, gui_rect_t *rect) {
    (void)g; (void)st; (void)c;
    const int half = area.w / 2;
    for (int i = 0; i < N_TONE; i++) {
        const el_def_t *e = &tone_elements[i];
        rect[i] = gui_rect(area.x + e->col * half, area.y + 2 + e->row * (ROW_H + 2), half - 1, ROW_H + 1);
    }
}

// The filter's response under the rows ("open" when Cut is off).
static void tone_extra(u8g2_t *g, const gui_style_t *st, const ui_ctx_t *c, gui_rect_t area, const gui_rect_t *rect) {
    (void)st; (void)rect;
    const gui_rect_t box = gui_rect(area.x, area.y + 4 * (ROW_H + 2) + 6, area.w, area.h - 4 * (ROW_H + 2) - 7);
    const pad_t *p = cur_pad(c);
    uw_box(g, box);
    const float hz = pad_cut_hz(p);
    ui_ink(g, hz <= 0.0f ? UC_DIM : UC_FX);
    if (hz <= 0.0f) gui_draw_text_centered(g, box, "filter open");
    else draw_filter(g, box, FILT_LP, hz, p->res / 100.0f);
    ui_ink(g, UC_TEXT);
}

static int x_of(gui_rect_t box, uint64_t frame, uint32_t frames) { return box.x + (int)(frame * (uint64_t)(box.w - 1) / frames); }

// The sample's overview (its 64 peaks), dotted outside the trim, Start and End as lines, the tail as a fade after End, the loop as a
// bracket along the top (from the Trim loop's start or the file's loop points) with the crossfade as a filled bar under its end.
static void draw_extra(u8g2_t *g, const gui_style_t *st, const ui_ctx_t *c, gui_rect_t area, const gui_rect_t *rect) {
    (void)st; (void)rect;
    const gui_rect_t box = gui_rect(area.x, area.y + 1, area.w, wave_h(area));
    const pad_t *p = cur_pad(c);
    audio_sample_info_t in;
    if (!file_info(p, &in) || in.pending || in.frames < 4) {
        uw_box(g, box);
        gui_draw_text_centered(g, box, !p->file[0] ? "empty pad" : in.pending && file_index(p->file) >= 0 ? "not converted yet" : "not on this card");
        return;
    }
    pads_ui_overview(g, box, p, &in);
}

void pads_ui_overview(u8g2_t *g, gui_rect_t box, const pad_t *p, const audio_sample_info_t *info) {
    const audio_sample_info_t in = *info;
    const int mid = box.y + box.h / 2, amp = box.h / 2 - 1;
    const uint32_t end = pad_end(p, in.frames);
    const int xs = x_of(box, p->start, in.frames), xe = x_of(box, end, in.frames);
    for (int x = 0; x < box.w; x++) {
        const int px = box.x + x;
        const bool inside = px >= xs && px <= xe;
        if (!inside && (x & 1)) continue;
        const int h = in.peaks[x * AUDIO_PEAKS / box.w] * amp / 255;
        ui_ink(g, inside ? UC_FX : UC_DIM);
        u8g2_DrawVLine(g, px, mid - h, 2 * h + 1);
    }
    ui_ink(g, UC_CURSOR);                                  // Start and End
    u8g2_DrawVLine(g, xs, box.y, box.h);
    u8g2_DrawVLine(g, xe, box.y, box.h);
    if (p->tail_ms && in.rate) {                         // the tail: a fade from the End point over its length (the real one starts at the stop)
        const uint64_t tf = (uint64_t)p->tail_ms * in.rate / 1000;
        int tw = (int)(tf * (uint64_t)(box.w - 1) / in.frames);
        if (tw < 2) tw = 2;
        const int x1 = xe + tw > box.x + box.w - 1 ? box.x + box.w - 1 : xe + tw;
        const int y1 = mid - (int)((int64_t)amp * (xe + tw - x1) / tw);   // cut at the box edge: where the ramp is there
        u8g2_DrawLine(g, xe, box.y, x1, y1);
        u8g2_DrawLine(g, xe, box.y + box.h - 1, x1, 2 * mid - y1);
    }
    uint32_t ls = 0, le = 0;
    if (p->loop == PAD_LOOP_TRIM) { ls = pad_lstart(p, in.frames); le = end; }
    if (p->loop == PAD_LOOP_FILE && file_has_loop(&in)) { ls = in.loop_start; le = in.loop_end; }
    ui_ink(g, UC_MOD);                                    // the loop
    if (le > ls + 1) {
        const int x0 = x_of(box, ls, in.frames), x1 = x_of(box, le, in.frames);
        u8g2_DrawHLine(g, x0, box.y, x1 - x0 + 1);
        u8g2_DrawVLine(g, x0, box.y, 4);
        u8g2_DrawVLine(g, x1, box.y, 4);
        if (p->xfade_ms && in.rate) {                    // the crossfade: under the loop's end; Post also marks the loop's first part
            uint64_t xf = (uint64_t)p->xfade_ms * in.rate / 1000;
            if (xf > (le - ls) / 2) xf = (le - ls) / 2;
            const int w = (int)(xf * (uint64_t)(box.w - 1) / in.frames) + 1;
            u8g2_DrawBox(g, x1 - w + 1, box.y + 1, w, 2);
            if (p->xpost) u8g2_DrawBox(g, x0, box.y + 1, w, 2);
            else          u8g2_DrawBox(g, x0 - w + 1 < box.x ? box.x : x0 - w + 1, box.y + 1, w, 2);
        }
    }
    ui_ink(g, UC_TEXT);
}

static const screen_def_t pads_screen = {elements, N_ELEMENTS, false, true, layout, NULL, NULL, draw_extra};
static const screen_def_t tone_screen = {tone_elements, N_TONE, false, true, tone_layout, NULL, NULL, tone_extra};

/* ---------------- CHOP (ADR-041 decisions 34-35) ---------------- */

static pad_chop_t *chop(const ui_ctx_t *c) { return &c->ui->chop; }

// The cuts again from the pad's trim and the file (Manual keeps its own); a transient chop asks the file's scan (pending until it is done).
static void chop_refresh(synth_ui_t *ui) {
    const int pad = pads_ui_pad(ui);
    if (ui->chop_pad != pad) { pad_chop_init(&ui->chop, pad); ui->chop_pad = pad; }
    pad_chop_t *c = &ui->chop;
    const pad_t *p = &ui->pads->pad[pad];
    audio_sample_info_t in;
    const int fi = file_index(p->file);
    if (fi < 0 || !audio_sample_info(fi, &in) || in.pending || in.frames < 4) { if (c->mode != CHOP_MANUAL) c->n_cuts = 0; c->pending = false; return; }
    uint32_t on[64];
    uint16_t str[64];
    const int n_on = c->mode == CHOP_TRANSIENT ? audio_sample_onsets(fi, on, str, 64) : 0;
    pad_chop_compute(c, p->start, pad_end(p, in.frames), in.rate, ui->clock_bpm, on, str, n_on);
}

static bool chop_frames(const ui_ctx_t *c, audio_sample_info_t *in) {
    const pad_t *p = cur_pad(c);
    return file_info(p, in) && !in->pending && in->frames >= 4;
}

static void ch_mode_value(const ui_ctx_t *c, char *out, int n) { snprintf(out, (size_t)n, "%s", pad_chop_mode_name(chop(c)->mode)); }
static bool ch_mode_adjust(const ui_ctx_t *c, int dir) {
    pad_chop_t *ch = chop(c);
    ch->mode = (uint8_t)((ch->mode + CHOP_MODE_COUNT + (dir > 0 ? 1 : -1)) % CHOP_MODE_COUNT);
    chop_refresh(c->ui);
    return false;
}

static const char *ch_amt_label(const ui_ctx_t *c) {
    static const char *const l[CHOP_MODE_COUNT] = {"N", "Sens", "Div", "Cut"};
    return l[chop(c)->mode % CHOP_MODE_COUNT];
}
static void ch_amt_value(const ui_ctx_t *c, char *out, int n) {
    const pad_chop_t *ch = chop(c);
    switch (ch->mode) {
        case CHOP_EQUAL:     snprintf(out, (size_t)n, "%d", ch->n); break;
        case CHOP_TRANSIENT: snprintf(out, (size_t)n, ch->pending ? "scan.." : "%d%%", ch->sens); break;
        case CHOP_GRID:      snprintf(out, (size_t)n, "%s", pad_chop_div_name(ch->div)); break;
        default:             if (ch->n_cuts) snprintf(out, (size_t)n, "%d/%d", ch->sel + 1, ch->n_cuts); else snprintf(out, (size_t)n, "--"); break;
    }
}
static bool ch_amt_adjust(const ui_ctx_t *c, int dir) {
    pad_chop_t *ch = chop(c);
    const int d = dir > 0 ? 1 : -1;
    switch (ch->mode) {
        case CHOP_EQUAL:     ch->n = (uint8_t)(ch->n + d < 2 ? 2 : ch->n + d > PAD_CHOP_MAX ? PAD_CHOP_MAX : ch->n + d); break;
        case CHOP_TRANSIENT: ch->sens = (uint8_t)(ch->sens + 5 * d < 0 ? 0 : ch->sens + 5 * d > 100 ? 100 : ch->sens + 5 * d); break;
        case CHOP_GRID:      ch->div = (uint8_t)(ch->div + d < 0 ? 0 : ch->div + d >= CHOP_DIVS ? CHOP_DIVS - 1 : ch->div + d); break;
        default:             if (ch->n_cuts) ch->sel = (uint8_t)((ch->sel + ch->n_cuts + d) % ch->n_cuts); break;
    }
    chop_refresh(c->ui);
    return false;
}

// Pos / Add / Del edit the cuts by hand: an automatic chop becomes Manual with what it found.
static void ch_pos_value(const ui_ctx_t *c, char *out, int n) {
    const pad_chop_t *ch = chop(c);
    audio_sample_info_t in;
    if (!ch->n_cuts || !chop_frames(c, &in)) { snprintf(out, (size_t)n, "--"); return; }
    const double s = (double)ch->cut[ch->sel < ch->n_cuts ? ch->sel : 0] / in.rate;
    if (s < 1.0) snprintf(out, (size_t)n, "%dms", (int)(s * 1000.0 + 0.5)); else snprintf(out, (size_t)n, "%.3fs", s);
}
static bool ch_pos_adjust(const ui_ctx_t *c, int dir) {
    pad_chop_t *ch = chop(c);
    audio_sample_info_t in;
    if (!ch->n_cuts || !chop_frames(c, &in)) return false;
    ch->mode = CHOP_MANUAL;
    const pad_t *p = cur_pad(c);
    const int64_t step = g_fine_step ? (in.frames / 2000 ? in.frames / 2000 : 1) : (in.frames / 400 ? in.frames / 400 : 1);
    pad_chop_move(ch, (dir > 0 ? 1 : -1) * step, p->start, pad_end(p, in.frames));
    return false;
}
static bool en_cut(const ui_ctx_t *c) { return chop(c)->n_cuts > 0; }

static void ch_to_value(const ui_ctx_t *c, char *out, int n) {
    const pad_chop_t *ch = chop(c);
    char a[8], b[8];
    int last = ch->to + ch->n_cuts;
    if (last >= PAD_COUNT) last = PAD_COUNT - 1;
    pad_label(ch->to, a, sizeof a);
    pad_label(last, b, sizeof b);
    snprintf(out, (size_t)n, "%s-%s", a, b);
}
static bool ch_to_adjust(const ui_ctx_t *c, int dir) {
    pad_chop_t *ch = chop(c);
    const int t = ch->to + (dir > 0 ? 1 : -1);
    ch->to = (uint8_t)(t < 0 ? 0 : t >= PAD_COUNT ? PAD_COUNT - 1 : t);
    return false;
}

static void ch_add(const ui_ctx_t *c) {
    pad_chop_t *ch = chop(c);
    audio_sample_info_t in;
    if (!chop_frames(c, &in)) return;
    const pad_t *p = cur_pad(c);
    const uint32_t start = p->start, end = pad_end(p, in.frames);
    const int32_t at_play = audio_pad_position(pads_ui_pad(c->ui));                 // while it sounds: where it is (a cut dropped on the beat)
    uint32_t at;
    if (at_play >= 0) at = (uint32_t)at_play;
    else {                                                                          // else the middle of the selected cut's slice
        const int i = ch->n_cuts ? (ch->sel < ch->n_cuts ? ch->sel : ch->n_cuts - 1) : -1;
        const uint32_t lo = i >= 0 ? ch->cut[i] : start, hi = i >= 0 && i + 1 < ch->n_cuts ? ch->cut[i + 1] : end;
        at = lo + (hi - lo) / 2;
    }
    ch->mode = CHOP_MANUAL;
    pad_chop_add(ch, at, start, end);
}
static void ch_del(const ui_ctx_t *c) { chop(c)->mode = CHOP_MANUAL; pad_chop_del(chop(c)); }
static void ch_chop(const ui_ctx_t *c) { if (chop_frames(c, &(audio_sample_info_t){0})) c->ui->pad_chop_req = true; }

static const el_def_t chop_elements[] = {
    {"Mode", EL_VALUE,  0, 0, 1, ch_mode_value, ch_mode_adjust, NULL, NULL, NULL, NULL, 0, 0},
    {"",     EL_VALUE,  0, 1, 1, ch_amt_value, ch_amt_adjust, NULL, NULL, NULL, ch_amt_label, 0, 0},
    {"Pos",  EL_VALUE,  1, 0, 1, ch_pos_value, ch_pos_adjust, NULL, NULL, en_cut, NULL, 0, 0},
    {"To",   EL_VALUE,  1, 1, 1, ch_to_value, ch_to_adjust, NULL, NULL, NULL, NULL, 0, 0},
    {"Add",  EL_BUTTON, 2, 0, 1, NULL, NULL, ch_add, NULL, NULL, NULL, 0, 0},
    {"Del",  EL_BUTTON, 2, 1, 1, NULL, NULL, ch_del, NULL, en_cut, NULL, 0, 0},
    {"Chop to pads", EL_BUTTON, 3, 0, 2, NULL, NULL, ch_chop, NULL, NULL, NULL, 0, 0},
};
#define N_CHOP ((int)(sizeof chop_elements / sizeof chop_elements[0]))
#define CHOP_WAVE_H 40
#define CHOP_ROWS   4
static int chop_wave_h(gui_rect_t area) { const int h = area.h - 4 - CHOP_ROWS * 12; return h > CHOP_WAVE_H ? CHOP_WAVE_H : h < 16 ? 16 : h; }

static void chop_layout(u8g2_t *g, const gui_style_t *st, const ui_ctx_t *c, gui_rect_t area, gui_rect_t *rect) {
    (void)g; (void)st; (void)c;
    const int y0 = area.y + chop_wave_h(area) + 4, half = area.w / 2, rh = 12;
    for (int i = 0; i < N_CHOP; i++) {
        const el_def_t *e = &chop_elements[i];
        rect[i] = gui_rect(area.x + e->col * half, y0 + e->row * rh, e->span * half - 1, rh - 1);
    }
}

// The overview with the trim and the cuts (the selected one solid, the others dotted), and how many slices.
static void chop_extra(u8g2_t *g, const gui_style_t *st, const ui_ctx_t *c, gui_rect_t area, const gui_rect_t *rect) {
    (void)st; (void)rect;
    const gui_rect_t box = gui_rect(area.x, area.y + 1, area.w, chop_wave_h(area));
    const pad_t *p = cur_pad(c);
    const pad_chop_t *ch = chop(c);
    audio_sample_info_t in;
    if (!chop_frames(c, &in)) {
        uw_box(g, box);
        gui_draw_text_centered(g, box, !p->file[0] ? "empty pad" : "no sample");
        return;
    }
    const int mid = box.y + box.h / 2, amp = box.h / 2 - 1;
    const uint32_t end = pad_end(p, in.frames);
    const int xs = x_of(box, p->start, in.frames), xe = x_of(box, end, in.frames);
    for (int x = 0; x < box.w; x++) {
        const int px = box.x + x;
        if ((px < xs || px > xe) && (x & 1)) continue;
        const int h = in.peaks[x * AUDIO_PEAKS / box.w] * amp / 255;
        ui_ink(g, px < xs || px > xe ? UC_DIM : UC_FX);
        u8g2_DrawVLine(g, px, mid - h, 2 * h + 1);
    }
    ui_ink(g, UC_CURSOR);
    u8g2_DrawVLine(g, xs, box.y, box.h);
    u8g2_DrawVLine(g, xe, box.y, box.h);
    for (int i = 0; i < ch->n_cuts; i++) {
        const int x = x_of(box, ch->cut[i], in.frames);
        if (i == ch->sel && ch->mode == CHOP_MANUAL) { u8g2_SetDrawColor(g, 2); u8g2_DrawVLine(g, x, box.y, box.h); u8g2_SetDrawColor(g, 1); }
        else for (int y = box.y; y < box.y + box.h; y += 2) { u8g2_SetDrawColor(g, 2); u8g2_DrawPixel(g, x, y); u8g2_SetDrawColor(g, 1); }
    }
    ui_ink(g, UC_TEXT);
    char t[16];
    snprintf(t, sizeof t, "%d slices", ch->n_cuts + 1);
    u8g2_DrawStr(g, box.x + 1, box.y + box.h + 1 + 7, ch->pending ? "scanning..." : t);
}

static const screen_def_t chop_screen = {chop_elements, N_CHOP, false, true, chop_layout, NULL, NULL, chop_extra};

/* ---------------- EDIT (sample tools: processing into a new version, the version history; ADR-041 decisions 36-38) ---------------- */

static const char *const op_names[PAD_EDIT_OPS] = {"Normalize", "Gain", "Fade in", "Fade out", "Trim sil.", "Crop", "Reverse", "Remove DC",
                                                   "Stretch", "Pitch", "Speed", "Fit beats", "Fit speed", "Paulstr.",
                                                   "Lo-fi rate", "Bits", "Drive", "Low-pass", "High-pass"};
static const char *const op_labels[PAD_EDIT_OPS] = {"Peak", "dB", "Len", "Len", "Thr", "", "", "", "Len", "Tune", "Spd", "Beat", "Beat", "Len",
                                                    "Rate", "Bits", "dB", "Cut", "Cut"};
static const int32_t op_default[PAD_EDIT_OPS] = {-3, 60, 100, 100, -40, 0, 0, 0, 100, 0, 100, 4, 4, 80, 12000, 8, 120, 4000, 200};

const char *pads_ui_op_name(int op) { return op >= 0 && op < PAD_EDIT_OPS ? op_names[op] : "?"; }

void pads_ui_op_amount(int op, int32_t a, char *out, int n) {
    const int m = (int)(a < 0 ? -a : a);
    switch (op) {
        case EDIT_NORMALIZE: case EDIT_GAIN: case EDIT_DRIVE: snprintf(out, (size_t)n, "%s%d.%ddB", a < 0 ? "-" : "+", m / 10, m % 10); break;
        case EDIT_FADE_IN: case EDIT_FADE_OUT: snprintf(out, (size_t)n, "%dms", (int)a); break;
        case EDIT_TRIM: snprintf(out, (size_t)n, "%ddB", (int)a); break;
        case EDIT_STRETCH: case EDIT_SPEED: snprintf(out, (size_t)n, "%d%%", (int)a); break;
        case EDIT_PITCH: snprintf(out, (size_t)n, "%s%d.%02dst", a < 0 ? "-" : "+", m / 100, m % 100); break;
        case EDIT_FIT: case EDIT_FIT_SPEED: snprintf(out, (size_t)n, "%db", (int)a); break;
        case EDIT_PAUL: snprintf(out, (size_t)n, "x%d.%d", m / 10, m % 10); break;
        case EDIT_RATE: case EDIT_LOWPASS: case EDIT_HIGHPASS: snprintf(out, (size_t)n, "%dHz", (int)a); break;
        case EDIT_BITS: snprintf(out, (size_t)n, "%d", (int)a); break;
        default: out[0] = 0; break;
    }
}

void pads_ui_init(synth_ui_t *ui) {
    ui->chop_pad = -1;
    ui->render_pct = -1;
    ui->pad_smp = false; ui->smp_row = SEQ_ROW_PIC;
    ui->pad_steps = false; ui->pseq_step = ui->pseq_row = ui->pseq_col = 0; ui->pseq_setup = ui->pseq_song = false;
    ui->pseq_run = ui->pseq_rec = ui->pseq_rec_req = false; ui->pseq_pos = -1;
    for (int i = 0; i < PAD_EDIT_OPS; i++) ui->edit_amt[i] = op_default[i];
}

static void ed_op_value(const ui_ctx_t *c, char *out, int n) { snprintf(out, (size_t)n, "%s", pads_ui_op_name(c->ui->edit_op)); }
static bool ed_op_adjust(const ui_ctx_t *c, int dir) { c->ui->edit_op = (uint8_t)((c->ui->edit_op + PAD_EDIT_OPS + (dir > 0 ? 1 : -1)) % PAD_EDIT_OPS); return false; }
static const char *ed_amt_label(const ui_ctx_t *c) { return op_labels[c->ui->edit_op % PAD_EDIT_OPS]; }
static bool en_amt(const ui_ctx_t *c) { return c->ui->edit_op != EDIT_CROP && c->ui->edit_op != EDIT_REVERSE && c->ui->edit_op != EDIT_DC; }
static void ed_amt_value(const ui_ctx_t *c, char *out, int n) {
    const int op = c->ui->edit_op % PAD_EDIT_OPS;
    const int32_t a = c->ui->edit_amt[op];
    pads_ui_op_amount(op, a, out, n);
    audio_sample_info_t in;
    if ((op == EDIT_FIT || op == EDIT_FIT_SPEED) && file_info(cur_pad(c), &in) && !in.pending) {   // and what it does to the length
        const uint32_t ppm = pad_fit_ppm(pad_fit_region(cur_pad(c), in.frames, in.loop_start, in.loop_end), in.rate, (int)a, c->ui->clock_bpm);
        if (ppm < PROC_PPM_MIN || ppm > PROC_PPM_MAX) snprintf(out, (size_t)n, "%db too far", (int)a);
        else snprintf(out, (size_t)n, "%db x%u.%02u", (int)a, (unsigned)(ppm / 1000000), (unsigned)(ppm / 10000 % 100));
    }
}
static bool ed_amt_adjust(const ui_ctx_t *c, int dir) {
    const int op = c->ui->edit_op % PAD_EDIT_OPS, d = dir > 0 ? 1 : -1;
    const bool fine = g_fine_step;
    int32_t a = c->ui->edit_amt[op];
    switch (op) {
        case EDIT_NORMALIZE: a = clampi(a + d * (fine ? 1 : 5), -120, 0); break;
        case EDIT_GAIN: a = clampi(a + d * (fine ? 1 : 10), -240, 240); break;
        case EDIT_FADE_IN: case EDIT_FADE_OUT: a = clampi(a + d * (fine ? 1 : a < 200 || (d < 0 && a <= 200) ? 10 : 50), 0, 5000); break;
        case EDIT_TRIM: a = clampi(a + d, -90, -6); break;
        case EDIT_STRETCH: case EDIT_SPEED: a = clampi(a + d * (fine ? 1 : 5), 25, 400); break;
        case EDIT_PITCH: a = clampi(a + d * (fine ? 1 : 100), -2400, 2400); break;       // a semitone, fine: a cent
        case EDIT_FIT: case EDIT_FIT_SPEED: a = clampi(a + d, 1, 128); break;
        case EDIT_PAUL: a = clampi(a + d * (fine ? 1 : a < 40 || (d < 0 && a <= 40) ? 5 : 10), 15, 640); break;   // x1.5 .. x64
        case EDIT_RATE: a = clampi(a + d * (fine ? 100 : 1000), 1000, 32000); break;
        case EDIT_BITS: a = clampi(a + d, 2, 15); break;
        case EDIT_DRIVE: a = clampi(a + d * (fine ? 1 : 10), 0, 360); break;
        case EDIT_LOWPASS: case EDIT_HIGHPASS: {                                         // about a semitone, fine: 1 %
            const int32_t step = fine ? a / 100 : a * 6 / 100;
            a = clampi(a + d * (step < 1 ? 1 : step), 20, 20000);
        } break;
        default: break;
    }
    c->ui->edit_amt[op] = a;
    return false;
}
// Beat / Tonal: which stretch runs under Stretch, Pitch and Fit beats.
static bool en_algo(const ui_ctx_t *c) { return c->ui->edit_op == EDIT_STRETCH || c->ui->edit_op == EDIT_PITCH || c->ui->edit_op == EDIT_FIT; }
static void ed_algo_value(const ui_ctx_t *c, char *out, int n) { snprintf(out, (size_t)n, "%s", c->ui->edit_tonal ? "Tonal" : "Beat"); }
static bool ed_algo_adjust(const ui_ctx_t *c, int dir) { (void)dir; c->ui->edit_tonal = !c->ui->edit_tonal; return false; }
static void ed_apply_value(const ui_ctx_t *c, char *out, int n) {
    if (c->ui->render_pct >= 0) snprintf(out, (size_t)n, "Working %d%%", c->ui->render_pct);
    else snprintf(out, (size_t)n, "Apply");
}
static void ed_apply(const ui_ctx_t *c) {
    audio_sample_info_t in;
    if (c->ui->render_pct < 0 && file_info(cur_pad(c), &in) && !in.pending) c->ui->pad_render_req = true;
}

// The versions of the pad's sample: Ver steps through them (the root first, then by age), Undo = the parent, Redo = the newest child.
// A version need not be in the catalog (it holds the files in use): the app reads it once the pad names it.
static void set_version(const ui_ctx_t *c, const char *name) {
    if (!name[0]) return;
    pad_t *p = cur_pad(c);
    uint32_t t[3] = {0, 0, 0};                                            // the trim points go with the version (history.h)
    if (c->ui->history) history_trim_for(c->ui->history, p->file, name, t);
    p->start = t[0]; p->end = t[1]; p->lstart = t[2];
    snprintf(p->file, PAD_NAME_MAX, "%s", name);
}
static void ed_ver_value(const ui_ctx_t *c, char *out, int n) { snprintf(out, (size_t)n, "%s", cur_pad(c)->file[0] ? cur_pad(c)->file : "--"); }
static bool ed_ver_adjust(const ui_ctx_t *c, int dir) {
    const history_t *h = c->ui->history;
    pad_t *p = cur_pad(c);
    if (!h || !p->file[0]) return false;
    char root[HISTORY_NAME];
    const char *vers[HISTORY_MAX + 1];
    history_root(h, p->file, root);
    const int n = history_versions(h, root, vers, HISTORY_MAX + 1);
    int at = 0;
    for (int i = 0; i < n; i++) if (!strcmp(vers[i], p->file)) at = i;
    if (n < 2) return false;
    set_version(c, vers[(at + (dir > 0 ? 1 : n - 1)) % n]);
    return true;
}
static void ed_undo(const ui_ctx_t *c) {
    char to[HISTORY_NAME] = "";
    if (c->ui->history) history_parent(c->ui->history, cur_pad(c)->file, to);
    if (to[0]) { set_version(c, to); c->ui->pad_render_req = false; c->ui->pad_ver_changed = true; }
}
static void ed_redo(const ui_ctx_t *c) {
    char to[HISTORY_NAME] = "";
    if (c->ui->history) history_newest_child(c->ui->history, cur_pad(c)->file, to);
    if (to[0]) { set_version(c, to); c->ui->pad_ver_changed = true; }
}

// Edit in rack (the user, 2026-12-24): the pad's sample on a Sampler of the synth's rack, for resampling it through the sound. Not on a Sampler's own EDIT page.
static bool en_to_rack(const ui_ctx_t *c) { return !c->ui->smp_ed && cur_pad(c)->file[0]; }
static void ed_to_rack(const ui_ctx_t *c) { c->ui->pad_rack_req = true; }

static const el_def_t edit_elements[] = {
    {"Op",    EL_VALUE,  0, 0, 2, ed_op_value, ed_op_adjust, NULL, NULL, NULL, NULL, 0, 0},
    {"",      EL_VALUE,  1, 0, 2, ed_amt_value, ed_amt_adjust, NULL, NULL, en_amt, ed_amt_label, 0, EF_HIDE_WHEN_DISABLED},
    {"Algo",  EL_VALUE,  2, 0, 2, ed_algo_value, ed_algo_adjust, NULL, NULL, en_algo, NULL, 0, EF_HIDE_WHEN_DISABLED},
    {"Apply", EL_BUTTON, 3, 0, 2, ed_apply_value, NULL, ed_apply, NULL, NULL, NULL, 0, 0},
    {"Ver",   EL_VALUE,  4, 0, 2, ed_ver_value, ed_ver_adjust, NULL, NULL, NULL, NULL, 0, 0},
    {"Undo",  EL_BUTTON, 5, 0, 1, NULL, NULL, ed_undo, NULL, NULL, NULL, 0, 0},
    {"Redo",  EL_BUTTON, 5, 1, 1, NULL, NULL, ed_redo, NULL, NULL, NULL, 0, 0},
    {"Edit in rack", EL_BUTTON, 6, 0, 2, NULL, NULL, ed_to_rack, NULL, en_to_rack, NULL, 0, EF_HIDE_WHEN_DISABLED},
};
#define N_EDIT ((int)(sizeof edit_elements / sizeof edit_elements[0]))

static void edit_layout(u8g2_t *g, const gui_style_t *st, const ui_ctx_t *c, gui_rect_t area, gui_rect_t *rect) {
    (void)g; (void)st;
    const int y0 = area.y + wave_h(area) + 12, half = area.w / 2, rh = area.h >= 102 ? 11 : 10;   // (10: over the knob legend)
    for (int i = 0; i < N_EDIT; i++) {
        const el_def_t *e = &edit_elements[i];
        int row = e->row;                                                 // the rows close up over a hidden one (the amount, Algo)
        for (int k = 0; k < N_EDIT; k++) {
            const el_def_t *h = &edit_elements[k];
            if (h->row < e->row && (h->flags & EF_HIDE_WHEN_DISABLED) && h->enabled && !h->enabled(c)) row--;
        }
        rect[i] = gui_rect(area.x + e->col * half, y0 + row * rh, e->span * half - 1, rh - 1);
    }
}

// The overview of the pad's sample, then where this version comes from ("from kick~2: Gain +6.0dB").
static void edit_extra(u8g2_t *g, const gui_style_t *st, const ui_ctx_t *c, gui_rect_t area, const gui_rect_t *rect) {
    draw_extra(g, st, c, area, rect);
    const pad_t *p = cur_pad(c);
    const hist_ver_t *v = c->ui->history ? history_find(c->ui->history, p->file) : NULL;
    char t[48];
    if (v) snprintf(t, sizeof t, "from %.10s: %s", v->parent[0] ? pad_file_base(v->parent) : "?", v->what);
    else snprintf(t, sizeof t, p->file[0] ? "original" : "");
    ui_ink(g, UC_UTL);
    u8g2_DrawStr(g, area.x + 1, area.y + wave_h(area) + 10, t);
    ui_ink(g, UC_TEXT);
}

static const screen_def_t edit_screen = {edit_elements, N_EDIT, false, true, edit_layout, NULL, NULL, edit_extra};

#define PAD_PAGES 4                                      // PLAY, TONE, CHOP, EDIT
static const screen_def_t *editor_screen(const synth_ui_t *ui) {
    return ui->pad_page == 3 ? &edit_screen : ui->pad_page == 2 ? &chop_screen : ui->pad_page == 1 ? &tone_screen : &pads_screen;
}

int pads_ui_row(int page, int param) {
    const screen_def_t *s = page == 3 ? &edit_screen : page == 2 ? &chop_screen : page == 1 ? &tone_screen : &pads_screen;
    for (int i = 0; i < s->n; i++) if (s->el[i].arg == param && s->el[i].kind == EL_VALUE) return i + 1;
    return -1;
}

void pads_ui_chop_refresh(synth_ui_t *ui) { chop_refresh(ui); }

bool pads_ui_tick(synth_ui_t *ui) {
    if (!ui->pads || !ui->pad_edit || ui->pad_page != 2 || !ui->chop.pending) return false;
    chop_refresh(ui);
    return !ui->chop.pending;
}

/* ---------------- the FX chains (ADR-041 decisions 23, 47-49) ----------------
 * Menu in the Pads section opens them: the RACK page (scr_rack.c) on the pads' FX rack, rows FXA / FXB / FXC; its header is the
 * routing (left / right). Edit in a module's menu opens that module's values (a list and the effect's sketch); Back goes back. */

static rack_slot_t *fx_slot(const synth_ui_t *ui) {                       // the module the values page shows, NULL when it is gone
    if (!ui->pads || !ui->fx_edit_id) return NULL;
    const int i = rack_find(&ui->pads->fx, ui->fx_edit_id);
    return i == RACK_NONE ? NULL : &ui->pads->fx.slot[i];
}
static bool fxp_enabled(const ui_ctx_t *c) { const rack_slot_t *s = fx_slot(c->ui); return s && c->arg < rack_fx_param_count((module_type_t)s->type); }
static void fxp_value(const ui_ctx_t *c, char *out, int n) { const rack_slot_t *s = fx_slot(c->ui); if (s) rack_mparam_format(s, c->arg, out, n); else out[0] = 0; }
static bool fxp_adjust(const ui_ctx_t *c, int dir) {
    rack_slot_t *s = fx_slot(c->ui);
    if (s && rack_mparam_adjust(s, c->arg, dir)) c->ui->rack_dirty = true;
    return false;
}
static const char *fxp_label(const ui_ctx_t *c) { const rack_slot_t *s = fx_slot(c->ui); return s ? rack_mparam_label((module_type_t)s->type, c->arg) : ""; }
#define FXP(k) {"", EL_VALUE, k, 0, 1, fxp_value, fxp_adjust, NULL, NULL, fxp_enabled, fxp_label, k, EF_HIDE_WHEN_DISABLED}
static const el_def_t fxmod_elements[] = {FXP(0), FXP(1), FXP(2), FXP(3), FXP(4), FXP(5), FXP(6), FXP(7)};
#undef FXP
#define N_FXMOD ((int)(sizeof fxmod_elements / sizeof fxmod_elements[0]))
static void fxmod_layout(u8g2_t *g, const gui_style_t *st, const ui_ctx_t *c, gui_rect_t area, gui_rect_t *rect) { (void)c; ui_layout_column(g, st, area, N_FXMOD, rect); }
static void fxmod_extra(u8g2_t *g, const gui_style_t *st, const ui_ctx_t *c, gui_rect_t area, const gui_rect_t *rect) {
    (void)rect;
    const rack_slot_t *s = fx_slot(c->ui);
    gui_rect_t box = ui_picture_box(st);
    if (box.y < area.y) { box.h -= area.y - box.y; box.y = area.y; }       // (under the header, not over it)
    if (s) { ui_ink(g, ui_family((module_type_t)s->type)); draw_fx_module(g, box, s); ui_ink(g, UC_TEXT); }
}
static const screen_def_t fxmod_screen = {fxmod_elements, N_FXMOD, false, true, fxmod_layout, NULL, NULL, fxmod_extra};

void pads_ui_fx_open(synth_ui_t *ui, bool on) {
    ui->pad_fx = on ? 1 : 0;
    ui->fx_edit_id = 0;
    ui->fx_row = 1; ui->fx_latched = false;
    ui->rack_menu = false; ui->rack_row = 0; ui->rack_scroll = 0;
    for (int l = 0; l < RACK_ROWS; l++) ui->rack_col[l] = 0;
    if (!rack_is_processor((module_type_t)ui->rack_type) || rack_type_voice_only((module_type_t)ui->rack_type)) ui->rack_type = MOD_DELAY;
}

bool pads_ui_fx_knob(synth_ui_t *ui, int k, float x, char *label, int ln, char *val, int vn) {
    rack_slot_t *s = ui->pad_fx == 2 ? fx_slot(ui) : NULL;
    if (!s || k < 0 || k >= rack_fx_param_count((module_type_t)s->type) || !rack_mparam_is_continuous((module_type_t)s->type, k)) return false;
    if (rack_mparam_set_norm(s, k, x)) ui->rack_dirty = true;
    snprintf(label, (size_t)ln, "%s %s", rack_type_code((module_type_t)s->type), rack_mparam_label((module_type_t)s->type, k));
    rack_mparam_format(s, k, val, vn);
    return true;
}

bool pads_ui_fx_legend(const synth_ui_t *ui, int k, char *label, int ln, float *value) {
    const rack_slot_t *s = ui->pad_fx == 2 ? fx_slot((synth_ui_t *)ui) : NULL;
    if (!s || k < 0 || k >= rack_fx_param_count((module_type_t)s->type) || !rack_mparam_is_continuous((module_type_t)s->type, k)) return false;
    snprintf(label, (size_t)ln, "%s", rack_mparam_label((module_type_t)s->type, k));
    *value = rack_mparam_norm(s, k);
    return true;
}

// An event on the FX pages. The screen helpers use the synth UI's focus (ui->row / latched): they get the FX pages' own for the call.
static void fx_screen_event(synth_ui_t *ui, const screen_def_t *scr, ui_event_t e) {
    const int row = ui->row;
    const bool latched = ui->latched;
    ui->row = ui->fx_row; ui->latched = ui->fx_latched;
    const ui_ctx_t ctx = {ui, &ui->pads->fx, 0};
    screen_event(scr, &ctx, e);
    ui->fx_row = ui->row; ui->fx_latched = ui->latched;
    ui->row = row; ui->latched = latched;
}

static void fx_event(synth_ui_t *ui, ui_event_t e) {
    rack_t *fx = &ui->pads->fx;
    if (ui->pad_fx == 2 && !fx_slot(ui)) { ui->pad_fx = 1; ui->fx_edit_id = 0; }
    if (e == UI_ROW_TOP) { ui->fx_row = 0; ui->fx_latched = false; return; }
    if (ui->pad_fx == 2) {                                                // a module's values
        if (e == UI_BACK && !ui->fx_latched) { ui->pad_fx = 1; ui->fx_edit_id = 0; ui->fx_row = ui->rack_row + 1; return; }
        if (ui->fx_row == 0 && e != UI_NAV_DOWN && e != UI_DOWN && e != UI_BACK) return;   // (its header has nothing to change)
        fx_screen_event(ui, &fxmod_screen, e);
        return;
    }
    if (e == UI_BACK && !ui->rack_menu) { pads_ui_fx_open(ui, false); return; }           // back to the pads
    if (ui->fx_row == 0 && !ui->rack_menu) {                                              // the header: the routing
        const int step = (e == UI_NAV_LEFT || e == UI_VALUE_DEC || e == UI_LEFT) ? -1 : (e == UI_NAV_RIGHT || e == UI_VALUE_INC || e == UI_RIGHT) ? 1 : 0;
        if (step) { fx->fx_route = (uint8_t)((fx->fx_route + RACK_ROUTE_COUNT + step) % RACK_ROUTE_COUNT); ui->rack_dirty = true; return; }
        if (e != UI_NAV_DOWN && e != UI_DOWN) return;
    }
    fx_screen_event(ui, &scr_rack_screen, e);
    if (ui->fx_edit_id) { ui->pad_fx = 2; ui->fx_row = 1; ui->fx_latched = false; }      // Edit was pushed
}

/* ---------------- the sequencer's STEPS screen (ADR-042 stage 3; step mode: Select + Play) ----------------
 * The selected pad's steps, 16 a page; under them the fields: the hit of the step under the cursor (Lvl, Prob, Rtch, Len, Pit: its pitch),
 * the pattern edited (Pat), the live record (Rec), then a cog: the pattern's settings (Steps, Rate, Swing, Dir), the sequencer On / Off,
 * Song On / Off and the song's List on a page of their own (the user, 2026-12-05: as SEQ SETUP behind the SEQUENCER page's cog).
 * Joystick: the cursor over the steps (left / right through the whole pattern, up / down a row); its push: the hit on / off, on the cog:
 * the settings. Encoder A: the field; encoder B: its value. Page - / +: 16 steps. Back: out of step mode.
 * The settings: the joystick and encoder A move over the fields, encoder B changes the value; Back: the steps, on the cog.
 * The song (ADR-067): a row an entry (pattern, times, muted pads, the loop). Joystick / encoder A: the entry (up, down) and the column;
 * encoder B: the pattern or the times; the push: in the loop or not, a copy after it, away with it. Mute + pad: the entry's mutes (the
 * app, app_pads.c). Play starts at the entry selected here. Back: the settings. */

enum { PSF_LEVEL, PSF_PROB, PSF_RATCHET, PSF_LEN, PSF_PITCH, PSF_NUDGE, PSF_PAT, PSF_STEPS, PSF_RATE, PSF_SWING, PSF_DIR, PSF_ON, PSF_SONG, PSF_LIST, PSF_TOOLS, PSF_SONGS, PSF_REC, PSF_SMP, PSF_COUNT };
static const uint8_t steps_main[]  = {PSF_LEVEL, PSF_PROB, PSF_RATCHET, PSF_LEN, PSF_PITCH, PSF_NUDGE, PSF_PAT, PSF_REC, PSF_SMP};
static const uint8_t steps_setup[] = {PSF_STEPS, PSF_RATE, PSF_SWING, PSF_DIR, PSF_ON, PSF_SONG, PSF_LIST, PSF_TOOLS, PSF_SONGS};
enum { SONG_PAT, SONG_REP, SONG_LOOP, SONG_ADD, SONG_DEL, SONG_COLS };     // the song list's columns that take the cursor
#define STEPS_MAIN  ((int)sizeof steps_main)
#define STEPS_SETUP ((int)sizeof steps_setup)
static int steps_list(const synth_ui_t *ui, const uint8_t **f) { *f = ui->pseq_setup ? steps_setup : steps_main; return ui->pseq_setup ? STEPS_SETUP : STEPS_MAIN; }
static int steps_field(const synth_ui_t *ui) {                       // the field on the list on show the cursor is on
    const uint8_t *f;
    const int n = steps_list(ui, &f);
    return f[ui->pseq_row < n ? ui->pseq_row : 0];
}

static pseq_pattern_t *steps_pattern(const synth_ui_t *ui) { return ui->pbank && ui->pbank->pat ? &ui->pbank->pat[ui->pbank->cur] : NULL; }
static int steps_cursor(const synth_ui_t *ui, const pseq_pattern_t *p) { return ui->pseq_step < p->steps ? ui->pseq_step : p->steps - 1; }

bool pads_ui_song_shown(const synth_ui_t *ui) {
    return ui->pads && !ui->pad_fx && ui->pad_steps && !ui->pad_edit && !ui->pad_smp && ui->pseq_setup && ui->pseq_song && steps_pattern(ui);
}
static int song_sel(const synth_ui_t *ui) { return ui->pbank->sel < ui->pbank->len ? ui->pbank->sel : ui->pbank->len - 1; }

static const char *steps_field_text(const synth_ui_t *ui, int f, char *val, int n) {
    static const char *const label[PSF_COUNT] = {"Lvl", "Prob", "Rtch", "Len", "Pit", "Nudge", "Pat", "Steps", "Rate", "Swing", "Dir", "Seq", "Song", "List", "Tools", "Songs", "Rec", "Samples"};
    const pseq_bank_t *b = ui->pbank;
    const pseq_pattern_t *p = steps_pattern(ui);
    val[0] = 0;
    if (!p || f < 0 || f >= PSF_COUNT) return "?";
    if (f <= PSF_NUDGE) {
        const int at = pseq_find(p, pads_ui_pad(ui), steps_cursor(ui, p));
        if (at < 0) snprintf(val, (size_t)n, "--"); else pseq_hit_format(&p->hit[at], (pseq_value_t)f, val, n);
        return label[f];
    }
    switch (f) {
        case PSF_PAT:
            if (ui->pseq_run && !b->song_on && b->next >= 0) snprintf(val, (size_t)n, "%d >%d", b->cur + 1, b->next + 1);
            else snprintf(val, (size_t)n, "%d", b->cur + 1);
            break;
        case PSF_STEPS: pseq_param_format(p, PSP_STEPS, val, n); break;
        case PSF_RATE:  pseq_param_format(p, PSP_RATE, val, n); break;
        case PSF_SWING: pseq_param_format(p, PSP_SWING, val, n); break;
        case PSF_DIR:   pseq_param_format(p, PSP_DIR, val, n); break;
        case PSF_ON:    snprintf(val, (size_t)n, "%s", b->on ? "On" : "Off"); break;
        case PSF_SONG:  snprintf(val, (size_t)n, "%s", b->song_on ? "On" : "Off"); break;
        case PSF_LIST:  case PSF_TOOLS: case PSF_SONGS: snprintf(val, (size_t)n, ">"); break;
        case PSF_REC:   snprintf(val, (size_t)n, "%s", ui->pseq_rec ? "On" : "Off"); break;     // the live record (also Select + Rec)
        case PSF_SMP: snprintf(val, (size_t)n, ">"); break;
        default: break;
    }
    return label[f];
}

static void steps_field_adjust(synth_ui_t *ui, int f, int dir) {
    pseq_bank_t *b = ui->pbank;
    pseq_pattern_t *p = steps_pattern(ui);
    if (!p) return;
    if (f <= PSF_NUDGE) {
        const int at = pseq_find(p, pads_ui_pad(ui), steps_cursor(ui, p));
        if (at < 0) return;
        pseq_edit_begin(b);
        pseq_hit_adjust(&p->hit[at], (pseq_value_t)f, dir);
        pseq_edit_end(b, 1u << 28 | (uint32_t)b->cur << 20 | (uint32_t)pads_ui_pad(ui) << 12 | (uint32_t)steps_cursor(ui, p) << 4 | (uint32_t)f);
        return;
    }
    switch (f) {
        case PSF_PAT:                                        // stopped: taken at once; running: it follows the playing one (not under the song)
            if (!ui->pseq_run) b->cur = (uint8_t)((b->cur + dir + PSEQ_PATTERNS) % PSEQ_PATTERNS);
            else if (!b->song_on) {
                const int k = ((b->next >= 0 ? b->next : b->cur) + dir + PSEQ_PATTERNS) % PSEQ_PATTERNS;
                b->next = (int8_t)(k == b->cur ? -1 : k);
            }
            break;
        case PSF_STEPS: pseq_param_adjust(p, PSP_STEPS, dir); break;
        case PSF_RATE:  pseq_param_adjust(p, PSP_RATE, dir); break;
        case PSF_SWING: pseq_param_adjust(p, PSP_SWING, dir); break;
        case PSF_DIR:   pseq_param_adjust(p, PSP_DIR, dir); break;
        case PSF_ON:    b->on ^= 1; break;
        case PSF_SONG: b->song_on ^= 1; b->next = -1; break; // (running: the song starts at the selected entry, after the playing pattern)
        case PSF_REC:  ui->pseq_rec_req = true; break;
        default: break;
    }
}

// The entry the cursor is on: where Play starts, and (stopped) the pattern STEPS shows.
static void song_pick(synth_ui_t *ui, int at) {
    pseq_bank_t *b = ui->pbank;
    b->sel = (uint8_t)(at < 0 ? 0 : at >= b->len ? b->len - 1 : at);
    if (!ui->pseq_run) b->cur = b->song[b->sel].pat;
}

static void song_value(synth_ui_t *ui, int dir) {
    pseq_bank_t *b = ui->pbank;
    pseq_entry_t *e = &b->song[song_sel(ui)];
    if (ui->pseq_col == SONG_PAT) e->pat = (uint8_t)((e->pat + dir + PSEQ_PATTERNS) % PSEQ_PATTERNS);
    else if (ui->pseq_col == SONG_REP) { const int r = e->rep + dir; e->rep = (uint8_t)(r < 1 ? 1 : r > PSEQ_REPEATS ? PSEQ_REPEATS : r); }
    song_pick(ui, song_sel(ui));
}

static void song_event(synth_ui_t *ui, ui_event_t e) {
    pseq_bank_t *b = ui->pbank;
    const int at = song_sel(ui);
    switch (e) {
        case UI_NAV_UP:    case UI_UP:   song_pick(ui, at - 1); break;
        case UI_NAV_DOWN:  case UI_DOWN: song_pick(ui, at + 1); break;
        case UI_NAV_LEFT:  ui->pseq_col = (uint8_t)((ui->pseq_col + SONG_COLS - 1) % SONG_COLS); break;
        case UI_NAV_RIGHT: ui->pseq_col = (uint8_t)((ui->pseq_col + 1) % SONG_COLS); break;
        case UI_VALUE_INC: case UI_RIGHT: song_value(ui, 1); break;
        case UI_VALUE_DEC: case UI_LEFT:  song_value(ui, -1); break;
        case UI_LATCH: case UI_SELECT:
            if (ui->pseq_col == SONG_LOOP) pseq_song_loop(b, at);
            else if (ui->pseq_col == SONG_ADD) { if (pseq_song_insert(b, at)) song_pick(ui, at + 1); }
            else if (ui->pseq_col == SONG_DEL && pseq_song_remove(b, at)) song_pick(ui, at < b->len ? at : b->len - 1);
            break;
        case UI_BACK:                                        // the pattern's settings, on List
            ui->pseq_song = false;
            for (int i = 0; i < STEPS_SETUP; i++) if (steps_setup[i] == PSF_LIST) ui->pseq_row = (uint8_t)i;
            break;
        default: break;
    }
}

static void draw_song(u8g2_t *g, const gui_style_t *st, const synth_ui_t *ui, gui_rect_t area) {
    const pseq_bank_t *b = ui->pbank;
    const int rh = gui_row_h(g, st), rows = area.h / rh > 0 ? area.h / rh : 1, sel = song_sel(ui);
    const int top = sel >= rows ? sel - rows + 1 : 0;
    const int w = area.w / 7;                                // entry, pattern, times, mutes, loop, +, x
    for (int i = 0; i < rows && top + i < b->len; i++) {
        const int k = top + i;
        const pseq_entry_t *e = &b->song[k];
        const bool playing = ui->pseq_run && k == b->pos;
        const gui_rect_t row = gui_rect(area.x, area.y + i * rh, 7 * w, rh);
        int muted = 0;
        for (int p = 0; p < 64; p++) muted += (int)(e->mutes >> p & 1);
        char t[7][8];
        snprintf(t[0], sizeof t[0], "%s%d", playing ? ">" : "", k + 1);
        snprintf(t[1], sizeof t[1], "P%d", e->pat + 1);
        if (playing) snprintf(t[2], sizeof t[2], "%d/%d", b->pass + 1, e->rep); else snprintf(t[2], sizeof t[2], "x%d", e->rep);
        if (muted) snprintf(t[3], sizeof t[3], "M%d", muted); else t[3][0] = 0;
        snprintf(t[4], sizeof t[4], "%s", b->loop_on && k >= b->loop_a && k <= b->loop_b ? "Lp" : "-");
        snprintf(t[5], sizeof t[5], "+");
        snprintf(t[6], sizeof t[6], "x");
        static const int8_t cell[SONG_COLS] = {1, 2, 4, 5, 6};
        for (int c = 0; c < 7; c++) {
            const bool on = k == sel && c == cell[ui->pseq_col % SONG_COLS];
            const int x = row.x + c * w;
            ui_ink(g, on ? UC_MOD : c == 0 && playing ? UC_SRC : c == 3 ? UC_OUT : c == 4 && t[4][0] == 'L' ? UC_FX : c >= 5 ? UC_UTL : UC_TEXT);
            if (on) { u8g2_DrawBox(g, x, row.y, w - 1, rh - 1); u8g2_SetDrawColor(g, 0); }
            u8g2_DrawStr(g, x + (w - 1 - (int)u8g2_GetStrWidth(g, t[c])) / 2, row.y + rh - 3, t[c]);
            u8g2_SetDrawColor(g, 1);
        }
        ui_ink(g, UC_CURSOR);
        if (k == sel) u8g2_DrawHLine(g, row.x, row.y + rh - 1, row.w);
        ui_ink(g, UC_TEXT);
    }
}

static void steps_event(synth_ui_t *ui, ui_event_t e) {
    pseq_pattern_t *p = steps_pattern(ui);
    if (!p) { ui->pad_steps = false; return; }
    if (ui->pseq_setup && ui->pseq_song) { song_event(ui, e); return; }
    int cur = steps_cursor(ui, p);
    const uint8_t *fl;
    const int nf = steps_list(ui, &fl);
    if (ui->pseq_row >= nf) ui->pseq_row = 0;
    if (ui->pseq_setup) {                                    // the pattern's settings: the fields only
        int r = ui->pseq_row;
        switch (e) {
            case UI_NAV_LEFT:  case UI_UP:   r = (r + nf - 1) % nf; break;
            case UI_NAV_RIGHT: case UI_DOWN: r = (r + 1) % nf; break;
            case UI_NAV_UP:    if (r >= 2) r -= 2; break;
            case UI_NAV_DOWN:  if (r + 2 < nf) r += 2; break;
            case UI_VALUE_INC: case UI_RIGHT: steps_field_adjust(ui, fl[r], 1); break;
            case UI_VALUE_DEC: case UI_LEFT:  steps_field_adjust(ui, fl[r], -1); break;
            case UI_LATCH: case UI_SELECT:
                if (fl[r] == PSF_LIST) { ui->pseq_song = true; ui->pseq_col = SONG_PAT; song_pick(ui, ui->pbank->sel); }
                if (fl[r] == PSF_TOOLS) ui->pseq_tools_req = true;
                if (fl[r] == PSF_SONGS) ui->songs_req = true;
                break;
            case UI_BACK:      ui->pseq_setup = false; r = 0; ui->cog_sel = true; break;    // the steps, on the cog
            default: break;
        }
        ui->pseq_row = (uint8_t)r;
        p = steps_pattern(ui);
        ui->pseq_step = (uint8_t)(cur < p->steps ? cur : p->steps - 1);
        return;
    }
    switch (e) {
        case UI_NAV_LEFT:  cur = (cur + p->steps - 1) % p->steps; break;
        case UI_NAV_RIGHT: cur = (cur + 1) % p->steps; break;
        case UI_NAV_UP:    if (cur >= 4) cur -= 4; break;
        case UI_NAV_DOWN:  if (cur + 4 < p->steps) cur += 4; break;
        case UI_PAGE_PREV: if (cur >= SEQ_PAGE) cur -= SEQ_PAGE; break;
        case UI_PAGE_NEXT: cur = cur + SEQ_PAGE < p->steps ? cur + SEQ_PAGE : p->steps - 1; break;
        case UI_UP:        ui->pseq_row = (uint8_t)((ui->pseq_row + nf - 1) % nf); break;
        case UI_DOWN:      ui->pseq_row = (uint8_t)((ui->pseq_row + 1) % nf); break;
        case UI_VALUE_INC: case UI_RIGHT: steps_field_adjust(ui, fl[ui->pseq_row], 1); break;
        case UI_VALUE_DEC: case UI_LEFT:  steps_field_adjust(ui, fl[ui->pseq_row], -1); break;
        case UI_LATCH: case UI_SELECT:
            if (fl[ui->pseq_row] == PSF_SMP) { ui->pad_smp = ui->sseq != NULL; ui->seq_knob_key = 0; break; }   // the sample sequencer's page
            pseq_edit_begin(ui->pbank);
            pseq_toggle(p, pads_ui_pad(ui), cur);
            pseq_edit_end(ui->pbank, 0);
            break;
        case UI_BACK:      ui->pad_steps = false; break;
        default: break;
    }
    p = steps_pattern(ui);                                   // (the pattern or its length may have changed)
    ui->pseq_step = (uint8_t)(cur < p->steps ? cur : p->steps - 1);
}

static void draw_steps(u8g2_t *g, const gui_style_t *st, const synth_ui_t *ui, gui_rect_t area) {
    const pseq_pattern_t *p = steps_pattern(ui);
    if (!p) return;
    if (ui->pseq_setup && ui->pseq_song) { draw_song(g, st, ui, area); return; }
    const int pad = pads_ui_pad(ui), cursor = steps_cursor(ui, p), first = cursor / SEQ_PAGE * SEQ_PAGE;
    const uint64_t track = pseq_track(p, pad);
    const int lane = pseq_lane_len(p, pad);                  // (a track with a lane of its own: the steps past it do not play)
    const int ch = area.h >= 100 ? 14 : 8;                   // the cells' height: four rows of them, the fields under
    const gui_rect_t grid = gui_rect(area.x, area.y, area.w, ui->pseq_setup ? 0 : 4 * ch);   // (the settings: the fields only)
    char t[16], v[16];
    for (int i = 0; i < SEQ_PAGE && !ui->pseq_setup; i++) {
        const int step = first + i;
        const gui_rect_t r = gui_grid_cell(grid, 4, 4, i, 0), in = gui_inset(r, 1);
        if (step >= p->steps) { ui_ink(g, UC_DIM); for (int x = in.x; x < gui_right(in); x += 3) u8g2_DrawPixel(g, x, in.y + in.h / 2); ui_ink(g, UC_TEXT); continue; }   // past the end
        const bool hit = (track >> step) & 1;
        if (step >= lane && !hit) { ui_ink(g, UC_DIM); for (int x = in.x; x < gui_right(in); x += 3) u8g2_DrawPixel(g, x, in.y + in.h / 2); ui_ink(g, UC_TEXT); if (step == cursor) { ui_ink(g, UC_CURSOR); u8g2_DrawFrame(g, r.x, r.y, r.w, r.h); ui_ink(g, UC_TEXT); } continue; }
        ui_ink(g, hit ? (step >= lane ? UC_DIM : UC_MOD) : UC_DIM);
        if (hit) u8g2_DrawBox(g, in.x, in.y, in.w, in.h); else u8g2_DrawFrame(g, in.x, in.y, in.w, in.h);
        ui_ink(g, UC_CURSOR);
        if (step == cursor) { u8g2_DrawFrame(g, r.x, r.y, r.w, r.h); if (!hit) u8g2_DrawFrame(g, in.x + 1, in.y + 1, in.w - 2, in.h - 2); }
        ui_ink(g, hit ? UC_TEXT : UC_UTL);
        u8g2_SetDrawColor(g, hit ? 0 : 1);
        if (ch >= 12) { snprintf(t, sizeof t, "%d", step + 1); u8g2_DrawStr(g, in.x + 3, in.y + 9, t); }
        u8g2_SetDrawColor(g, 1);
        ui_ink(g, UC_SRC);                                                                          // the playhead: green, as its key
        u8g2_SetDrawColor(g, hit && !ui_colour(g) ? 0 : 1);
        if (step == ui->pseq_pos) u8g2_DrawBox(g, in.x + in.w - 7, in.y + 3, 4, in.h - 6);
        u8g2_SetDrawColor(g, 1);
        ui_ink(g, UC_TEXT);
    }
    // the fields: two columns, as many rows as fit; the list moves with the selected one
    const int rh = gui_row_h(g, st), rows = (area.h - grid.h - 2) / (rh + st->gap) > 0 ? (area.h - grid.h - 2) / (rh + st->gap) : 1;
    const uint8_t *fl;
    const int nf = steps_list(ui, &fl);
    const int sel = ui->pseq_row < nf ? ui->pseq_row : 0;
    int top = 0;                                             // the first row of fields shown
    if (sel / 2 >= rows) top = sel / 2 - rows + 1;
    const gui_rect_t fields = gui_rect(area.x, gui_bottom(grid) + 2, area.w, rows * rh + (rows - 1) * st->gap);
    for (int i = 0; i < 2 * rows; i++) {
        const int k = 2 * top + i;
        if (k >= nf) break;
        const char *label = steps_field_text(ui, fl[k], v, sizeof v);
        const gui_rect_t r = gui_grid_cell(fields, 2, rows, i, st->gap);
        if (ui_colour(g)) uw_field(g, st, r, label, v, UC_FX, k == sel ? GUI_FOCUSED : GUI_PLAIN, false);
        else gui_draw_field(g, st, r, label, v, k == sel);
    }
}

/* The sample sequencer's page: the SEQUENCER page (ui_input.c seq_page_event, ui_draw.c seq_page_draw) on ui->sseq, below STEPS' Samples field.
 * Its view state (cursor, focus row, what is open, the chord's voice) is its own: lent to the page for the length of an event or a drawing. Up
 * past the picture goes to the view selector; Back with nothing open goes back to STEPS. */
static void smp_lend(synth_ui_t *ui) {
    int t;
    t = ui->cursor; ui->cursor = ui->smp_cursor; ui->smp_cursor = t;
    t = ui->row; ui->row = ui->smp_row; ui->smp_row = t;
    t = ui->seq_voice; ui->seq_voice = ui->smp_voice; ui->smp_voice = t;
    uint8_t u;
    u = ui->seq_open; ui->seq_open = ui->smp_open; ui->smp_open = u;
    u = ui->seq_item; ui->seq_item = ui->smp_item; ui->smp_item = u;
}
static bool smp_shown(const synth_ui_t *ui) { return ui->pad_smp && ui->pad_steps && !ui->pad_edit && ui->sseq; }

bool pads_ui_pie_open(const synth_ui_t *ui) { return !ui->menu_list && smp_shown(ui) && !ui->in_rack && !ui->pad_fx && (ui->smp_open == SEQ_MENU || ui->smp_open == SEQ_TOOLS); }

bool pads_ui_target_at_cursor(const synth_ui_t *ui, ctl_target_t *out) {
    if (!ui->pads || ui->in_rack) return false;
    if (ui->pad_fx) {                                            // an FX module's values page: the row's value
        const rack_slot_t *s = ui->pad_fx == 2 ? fx_slot(ui) : NULL;
        const int k = ui->fx_row - 1;
        if (!s || k < 0 || k >= rack_fx_param_count((module_type_t)s->type)) return false;
        *out = (ctl_target_t){QP_KIND_PFX, (uint8_t)s->id, (uint16_t)k};
        return true;
    }
    if (ui->pad_edit) {                                          // the editor's PLAY and TONE: the row's setting (not the sample)
        const el_def_t *el = ui->pad_page == 0 ? elements : ui->pad_page == 1 ? tone_elements : NULL;
        const int n = ui->pad_page == 0 ? N_ELEMENTS : N_TONE, i = ui->pad_row - 1;
        if (!el || i < 0 || i >= n || el[i].kind != EL_VALUE || el[i].arg == PADP_FILE) return false;
        *out = (ctl_target_t){QP_KIND_PAD, (uint8_t)pads_ui_pad(ui), (uint16_t)el[i].arg};
        return true;
    }
    if (!ui->pad_steps || !ui->pseq_setup || ui->pseq_song || smp_shown(ui) || !steps_pattern(ui)) return false;
    const int f = steps_field(ui);                               // the pattern's settings
    const int k = f == PSF_STEPS ? PSP_STEPS : f == PSF_RATE ? PSP_RATE : f == PSF_SWING ? PSP_SWING : f == PSF_DIR ? PSP_DIR : -1;
    if (k < 0) return false;
    *out = (ctl_target_t){QP_KIND_PSEQ, 0, (uint16_t)k};
    return true;
}

// The settings of a pad page (0 PLAY, 1 TONE) that are values: what pads_ui_target_at_cursor takes there, for "+ add" (scr_qpage.c).
int pads_ui_values(int page, int pad, ctl_target_t *out, int max) {
    const el_def_t *el = page == 0 ? elements : tone_elements;
    int n = 0;
    for (int i = 0; i < (page == 0 ? N_ELEMENTS : N_TONE) && n < max; i++)
        if (el[i].kind == EL_VALUE && el[i].arg != PADP_FILE) out[n++] = (ctl_target_t){QP_KIND_PAD, (uint8_t)pad, (uint16_t)el[i].arg};
    return n;
}

// STEPS again (ADR-074): the cursor to the first step of the next page of SEQ_PAGE, round to the first page. False: the pattern has one page.
int pads_ui_steps_pages(const synth_ui_t *ui, int *page) {       // the pattern's pages of SEQ_PAGE steps and the cursor's (the header's marks)
    const pseq_pattern_t *p = ui->pads && ui->pad_steps ? steps_pattern(ui) : NULL;
    if (!p) { *page = 0; return 0; }
    *page = steps_cursor(ui, p) / SEQ_PAGE;
    return (p->steps + SEQ_PAGE - 1) / SEQ_PAGE;
}

bool pads_ui_steps_turn(synth_ui_t *ui) {
    const pseq_pattern_t *p = ui->pads && ui->pad_steps ? steps_pattern(ui) : NULL;
    if (!p || p->steps <= SEQ_PAGE) return false;
    const int pages = (p->steps + SEQ_PAGE - 1) / SEQ_PAGE;
    ui->pseq_step = (uint8_t)((steps_cursor(ui, p) / SEQ_PAGE + 1) % pages * SEQ_PAGE);
    return true;
}

bool pads_ui_has_cog(const synth_ui_t *ui) { return !ui->pad_fx && !ui->pad_edit && ui->pad_steps && (smp_shown(ui) || (!ui->pseq_setup && steps_pattern(ui))); }

static void smp_event(synth_ui_t *ui, ui_event_t e) {
    smp_lend(ui);
    const bool used = seq_page_event(ui, ui->sseq, NULL, e);
    if (ui->row == 0) { ui->row = SEQ_ROW_PIC; ui->cog_sel = true; }                   // up past the picture: the cog
    smp_lend(ui);
    if (!used && e == UI_BACK) { ui->pad_smp = false; ui->seq_knob_key = 0; }
}

bool pads_ui_smp_knob(synth_ui_t *ui, int k, int value) {
    if (!smp_shown(ui) || k < 0 || k >= SYNTH_UI_COL_KNOBS) return false;
    ui->knob_val[k] = value;
    smp_lend(ui);
    const bool changed = seq_page_knob(ui, ui->sseq, k, value);
    smp_lend(ui);
    return changed;
}
void pads_ui_smp_legend(const synth_ui_t *ui, int k, char *label, int n, int8_t *state) {
    static const char *const name[SYNTH_UI_COL_KNOBS] = {"Smp", "Len", "Vel", "Prob"};
    snprintf(label, (size_t)n, "%s", name[k]);
    *state = (int8_t)(ui->seq_knob_live >> k & 1);
}

/* ---------------- events ---------------- */

static bool grid_event(synth_ui_t *ui, ui_event_t e) {
    const int col = ui->pad_cur % 4, row = ui->pad_cur / 4;
    switch (e) {
        case UI_NAV_LEFT:  if (col > 0) ui->pad_cur--; break;
        case UI_NAV_RIGHT: if (col < 3) ui->pad_cur++; break;
        case UI_NAV_UP:    if (row > 0) ui->pad_cur -= 4; break;
        case UI_NAV_DOWN:  if (row < 3) ui->pad_cur += 4; break;
        case UI_UP:        ui->pad_cur = (uint8_t)((ui->pad_cur + PADS_PER_BANK - 1) % PADS_PER_BANK); break;
        case UI_DOWN:      ui->pad_cur = (uint8_t)((ui->pad_cur + 1) % PADS_PER_BANK); break;
        case UI_VALUE_INC: case UI_RIGHT: case UI_PAGE_NEXT: ui->pad_bank = (uint8_t)((ui->pad_bank + 1) % PAD_BANKS); break;
        case UI_VALUE_DEC: case UI_LEFT:  case UI_PAGE_PREV: ui->pad_bank = (uint8_t)((ui->pad_bank + PAD_BANKS - 1) % PAD_BANKS); break;
        case UI_LATCH: case UI_SELECT: ui->pad_edit = true; ui->pad_page = 0; ui->pad_row = 1; ui->pad_latched = false; break;
        default: break;
    }
    return false;
}

view_t pads_ui_view(const synth_ui_t *ui) {
    if (ui->pad_fx) return VIEW_RACK;
    return ui->pad_steps && !ui->pad_edit ? VIEW_SEQ : VIEW_EDIT;
}

// The focus is at the top of the Pads screen: up goes on to the view selector. The grid's and STEPS' first row, the editor's and the FX
// pages' header.
static bool at_top(const synth_ui_t *ui) {
    if (ui->pad_fx) return ui->fx_row == 0 && !ui->rack_menu;
    if (smp_shown(ui)) return false;                                       // (its own: smp_event takes the way up)
    if (ui->pad_steps && !ui->pad_edit && ui->pseq_setup) return ui->pseq_song ? ui->pbank->sel == 0 : ui->pseq_row < 2;
    if (ui->pad_steps && !ui->pad_edit) { const pseq_pattern_t *p = steps_pattern(ui); return p && steps_cursor(ui, p) < 4; }
    return ui->pad_edit ? ui->pad_row == 0 : ui->pad_cur < 4;
}

bool pads_ui_handle(synth_ui_t *ui, rack_t *rack, ui_event_t e) {
    if (!ui->pads) return false;
    if (!pads_ui_has_cog(ui)) ui->cog_sel = false;
    if (ui->cog_sel && ui->smp_open == SEQ_WALK) {          // (a list open over the samples takes its own events)
        switch (ui_cog_event(ui, e)) {
            case UI_COG_OPEN:
                if (smp_shown(ui)) { smp_lend(ui); ui->seq_open = SEQ_SETUP; ui->seq_item = 0; smp_lend(ui); }
                else { ui->pseq_setup = true; ui->pseq_song = false; ui->pseq_row = 0; ui->cog_sel = false; }
                return false;
            case UI_COG_TAKEN: return false;
            default: break;
        }
    }
    if (e == UI_NAV_UP && at_top(ui)) {                     // up from the top: the cog of a screen that has one, else the view's badge
        if (pads_ui_has_cog(ui)) ui->cog_sel = true; else if (!ui->hdr_sec) ui->view_sel = true;
        ui->pad_latched = ui->fx_latched = false;
        return false;
    }
    if (ui->pad_fx) { fx_event(ui, e); return false; }
    if (smp_shown(ui)) { smp_event(ui, e); return false; }
    if (ui->pad_steps && !ui->pad_edit) { steps_event(ui, e); return false; }
    if (!ui->pad_edit) return grid_event(ui, e);
    if (e == UI_BACK) {                                                           // TONE / CHOP -> PLAY -> the grid
        if (ui->pad_page) { ui->pad_page = 0; ui->pad_row = 1; }
        else ui->pad_edit = false;
        ui->pad_latched = false;
        return false;
    }
    if (e == UI_ROW_TOP) { ui->pad_row = 0; ui->pad_latched = false; return false; }
    // the header (and Page from anywhere): the pages PLAY / TONE / CHOP; the edited pad is the pad key pushed (decision 42)
    int step = e == UI_PAGE_NEXT ? 1 : e == UI_PAGE_PREV ? -1 : 0;
    if (ui->pad_row == 0 && (e == UI_NAV_LEFT || e == UI_VALUE_DEC || e == UI_LEFT)) step = -1;
    if (ui->pad_row == 0 && (e == UI_NAV_RIGHT || e == UI_VALUE_INC || e == UI_RIGHT)) step = 1;
    if (step) {
        ui->pad_page = (uint8_t)((ui->pad_page + PAD_PAGES + step) % PAD_PAGES);
        if (e == UI_PAGE_NEXT || e == UI_PAGE_PREV) { ui->pad_row = 1; ui->pad_latched = false; }
        if (ui->pad_page == 2) chop_refresh(ui);
        return false;
    }
    if (ui->pad_page == 2 && ui->chop_pad != pads_ui_pad(ui)) chop_refresh(ui);   // another pad (its key): a new chop, before the event acts
    if (ui->pad_page == 0 && ui->pad_row == pads_ui_row(0, PADP_FILE) && (e == UI_LATCH || e == UI_SELECT)) {
        ui->br_req = BROWSE_PAD;                                                 // a push on the sample row: the browser
        return false;
    }
    const int row = ui->row;                             // the screen helpers use the synth UI's focus: lend them the editor's
    const bool latched = ui->latched;
    ui->row = ui->pad_row; ui->latched = ui->pad_latched;
    const ui_ctx_t ctx = {ui, rack, 0};
    const bool changed = screen_event(editor_screen(ui), &ctx, e);
    ui->pad_row = ui->row; ui->pad_latched = ui->latched;
    ui->row = row; ui->latched = latched;
    if (ui->pad_page == 2) chop_refresh(ui);                                     // (the trim may have moved)
    return changed;
}

/* ---------------- drawing ---------------- */

// In colour the pads follow their keys' LEDs (led_roles.c): amber while it sounds, red muted. An empty pad is dim, a loaded one a tile.
static void draw_cell_colour(u8g2_t *g, gui_rect_t r, int index, const pad_t *p, bool muted, bool on, bool sel) {
    const gui_rect_t in = gui_inset(r, 1);
    const bool empty = pad_empty(p);
    if (on) ui_fill(g, in.x, in.y, in.w, in.h, muted ? UC_OUT : UC_MOD);
    else {
        if (!empty) ui_fill(g, in.x, in.y, in.w, in.h, UC_TILE);
        ui_ink(g, muted ? UC_OUT : empty ? UC_DIM : UC_UTL);
        u8g2_DrawFrame(g, in.x, in.y, in.w, in.h);
    }
    if (sel) {
        ui_ink(g, UC_CURSOR);
        u8g2_DrawFrame(g, r.x, r.y, r.w, r.h);
        if (!on) u8g2_DrawFrame(g, in.x + 1, in.y + 1, in.w - 2, in.h - 2);
    }
    char t[8];
    snprintf(t, sizeof t, "%d", index + 1);
    uw_text(g, in.x + 2, in.y + 8, t, on ? UC_BG : muted ? UC_OUT : empty ? UC_DIM : UC_TEXT);
    if (empty) return;
    snprintf(t, sizeof t, "%s%s", p->mode == PAD_GATE ? "G" : p->mode == PAD_TOGGLE ? "T" : "", p->loop ? "L" : "");
    uw_text(g, in.x + in.w - 2 - u8g2_GetStrWidth(g, t), in.y + 8, t, on ? UC_BG : UC_FX);
    uw_marquee(g, in.x + 2, in.y + 17, in.w - 3, pad_file_base(p->file), on ? UC_BG : UC_TEXT, sel);   // (the selected one's slides)
    int x = in.x + 2;
    if (muted) { uw_text(g, x, in.y + 25, "M", on ? UC_BG : UC_OUT); x += 7; }
    if (p->choke) { snprintf(t, sizeof t, "c%d", p->choke); uw_text(g, x, in.y + 25, t, on ? UC_BG : UC_R2); }
}

static void draw_cell(u8g2_t *g, gui_rect_t r, int index, const pad_t *p, bool muted, bool on, bool sel) {
    if (ui_colour(g)) { draw_cell_colour(g, r, index, p, muted, on, sel); return; }
    const gui_rect_t in = gui_inset(r, 1);
    if (on) u8g2_DrawBox(g, in.x, in.y, in.w, in.h); else u8g2_DrawFrame(g, in.x, in.y, in.w, in.h);
    if (sel) { u8g2_DrawFrame(g, r.x, r.y, r.w, r.h); if (!on) u8g2_DrawFrame(g, in.x + 1, in.y + 1, in.w - 2, in.h - 2); }
    u8g2_SetDrawColor(g, on ? 0 : 1);
    char t[8];
    snprintf(t, sizeof t, "%d", index + 1);
    u8g2_DrawStr(g, in.x + 2, in.y + 8, t);
    if (!pad_empty(p)) {
        snprintf(t, sizeof t, "%s%s", p->mode == PAD_GATE ? "G" : p->mode == PAD_TOGGLE ? "T" : "", p->loop ? "L" : "");
        u8g2_DrawStr(g, in.x + in.w - 2 - u8g2_GetStrWidth(g, t), in.y + 8, t);
        uw_marquee(g, in.x + 2, in.y + 17, in.w - 3, pad_file_base(p->file), UC_TEXT, sel);
        int x = in.x + 2;
        if (muted) { u8g2_DrawStr(g, x, in.y + 25, "M"); x += 7; }
        if (p->choke) { snprintf(t, sizeof t, "c%d", p->choke); u8g2_DrawStr(g, x, in.y + 25, t); }
    }
    u8g2_SetDrawColor(g, 1);
}

// The punch layout (ADR-067): the 16 keys as they lie. A row a chain, its four places; the fourth row the chains and all of them.
// Filled: in; framed with "off": switched out; a place or a chain with no module: its name alone.
static void draw_punch(u8g2_t *g, gui_rect_t area, const synth_ui_t *ui) {
    const rack_t *fx = &ui->pads->fx;
    const rack_slot_t *at[RACK_ROWS][RACK_FX_SLOTS] = {{NULL}};
    int n[RACK_ROWS] = {0};
    for (int i = 0; i < fx->count; i++) {
        const int row = fx->slot[i].row;
        if (row < RACK_ROWS && n[row] < RACK_FX_SLOTS) at[row][n[row]++] = &fx->slot[i];
    }
    for (int i = 0; i < 16; i++) {
        const int row = i / 4, col = i % 4;
        const gui_rect_t r = gui_inset(gui_grid_cell(area, 4, 4, i, 0), 1);
        char name[8], word[8] = "";
        bool there, out;
        if (row < RACK_ROWS) {
            const rack_slot_t *s = at[row][col];
            there = s != NULL;
            out = (ui->punch >> (row * RACK_FX_SLOTS + col) | ui->punch >> (RACK_ROWS * RACK_FX_SLOTS + row)) & 1;
            snprintf(name, sizeof name, "%c%d", 'A' + row, col + 1);
            if (s) snprintf(word, sizeof word, "%s", rack_type_code((module_type_t)s->type));
        } else if (col < RACK_ROWS) {
            there = n[col] > 0;
            out = (ui->punch >> (RACK_ROWS * RACK_FX_SLOTS + col)) & 1;
            snprintf(name, sizeof name, "FX%c", 'A' + col);
        } else {
            there = out = false;
            for (int c = 0; c < RACK_ROWS; c++) there |= n[c] > 0;
            out = there;
            for (int c = 0; c < RACK_ROWS; c++) if (n[c]) out &= (ui->punch >> (RACK_ROWS * RACK_FX_SLOTS + c)) & 1;
            snprintf(name, sizeof name, "ALL");
        }
        if (!there) {
            ui_ink(g, UC_DIM);
            u8g2_DrawStr(g, r.x + 2, r.y + 8, name);
            ui_ink(g, UC_TEXT);
            continue;
        }
        ui_ink(g, out ? UC_OUT : UC_FX);                      // (in colour: in = the effects' cyan, out = red, as its key)
        if (out) u8g2_DrawFrame(g, r.x, r.y, r.w, r.h); else u8g2_DrawBox(g, r.x, r.y, r.w, r.h);
        u8g2_SetDrawColor(g, out ? 1 : 0);
        u8g2_DrawStr(g, r.x + 2, r.y + 8, name);
        u8g2_DrawStr(g, r.x + 2, r.y + 17, word);
        if (out) u8g2_DrawStr(g, r.x + 2, r.y + 25, "off");
        u8g2_SetDrawColor(g, 1);
        ui_ink(g, UC_TEXT);
    }
}

#define ROUTE_H 11                                       // the routing's line on the FX screen
static void draw_pads(const synth_ui_t *ui, const rack_t *rack, u8g2_t *g, uint64_t playing, int bpm) {
    gui_style_t style;
    const int content_h = u8g2_GetDisplayHeight(g) - (ui_legend_shown(ui, rack, true) ? ui_legend_h(g) : 0);    // the knob legend's zone: the app draws it
    gui_style_init(&style, u8g2_GetDisplayWidth(g), content_h);
    const gui_style_t *st = &style;
    ui_clear(g);
    gui_begin(g, st);
    uw_frame_begin(ui->now_ms);                                       // (the sliding texts' clock)
    if (!ui->pads) return;
    gui_rect_t screen = gui_inset(gui_rect(0, 0, u8g2_GetDisplayWidth(g), content_h), st->margin);
    gui_take_top(&screen, ui_tabs_h(ui));                                   // (the sections' tabs: everything below them)
    const gui_rect_t bar = gui_take_top(&screen, GUI_BAR_H);
    const gui_rect_t header = gui_rect(bar.x, bar.y, bar.w, bar.h - 1);
    char t[40], l[8];
    const int sel = pads_ui_pad(ui);
    const rack_slot_t *fxs = ui->pad_fx == 2 ? fx_slot(ui) : NULL;
    // the chains' routing: a line of its own under the header where a chain still fits below it, else in the header
    const bool route_line = ui->pad_fx && !fxs && screen.h >= ROUTE_H + RACK_PITCH;
    if (fxs) {                                               // a chain's module: "B2 Delay"
        int pos = 1;
        for (const rack_slot_t *q = ui->pads->fx.slot; q < fxs; q++) pos += q->row == fxs->row;
        snprintf(t, sizeof t, "%c%d %s", 'A' + fxs->row, pos, rack_type_name((module_type_t)fxs->type));
    } else if (ui->pad_fx) {
        const int load = rack_fx_load_pct(&ui->pads->fx);      // (with all 8 pads sounding; over 100 % the audio drops out)
        if (route_line) snprintf(t, sizeof t, "FX %d%%%s", load, load >= 90 ? "!" : "");
        else snprintf(t, sizeof t, ui->fx_row == 0 ? "< %s > %d%%%s" : "FX %s %d%%%s", rack_route_name(ui->pads->fx.fx_route), load, load >= 90 ? "!" : "");
    } else if (smp_shown(ui)) {
        snprintf(t, sizeof t, ui->pseq_rec ? "SAMPLES REC" : "SAMPLES");
    } else if (ui->pad_steps && !ui->pad_edit && steps_pattern(ui)) {    // "A1 STEPS 2/4", "REC" while the live record is armed
        const pseq_pattern_t *sp = steps_pattern(ui);
        pad_label(sel, l, sizeof l);
        if (ui->pseq_setup && ui->pseq_song) snprintf(t, sizeof t, "SONG %d/%d", song_sel(ui) + 1, ui->pbank->len);
        else if (ui->pseq_setup) snprintf(t, sizeof t, "PATTERN %d", ui->pbank->cur + 1);   // its cog's page: the pattern's settings
        else snprintf(t, sizeof t, "%s %s %d/%d", l, ui->pseq_rec ? "REC" : "STEPS", steps_cursor(ui, sp) / SEQ_PAGE + 1, (sp->steps + SEQ_PAGE - 1) / SEQ_PAGE);
    } else if (ui->pad_edit) {
        pad_label(sel, l, sizeof l);
        const pad_t *p = &ui->pads->pad[sel];
        static const char *const page[PAD_PAGES] = {"PLAY", "TONE", "CHOP", "EDIT"};
        if (ui->pad_page) snprintf(t, sizeof t, "< %s %s >", l, page[ui->pad_page % PAD_PAGES]);
        else snprintf(t, sizeof t, "< %s %.9s >", l, p->file[0] ? pad_file_base(p->file) : "PLAY");
    }
    const bool samples = smp_shown(ui);                      // (the sample sequencer: the SEQUENCER's header, in its type's colour)
    ui_accent_set(samples ? seq_accent(ui->sseq) : UC_FX);   // (the rows, the pictures and the popups of this screen)
    ui_ink(g, samples ? ui_dim(seq_accent(ui->sseq)) : UC_FX);
    u8g2_DrawHLine(g, bar.x, gui_bottom(bar) - 1, bar.w);
    ui_ink(g, UC_TEXT);
    const bool head_focus = !ui->view_sel && (ui->pad_fx ? ui->fx_row == 0 && !route_line : ui->pad_edit && ui->pad_row == 0);
    if (head_focus) { u8g2_DrawBox(g, header.x, header.y, header.w, header.h); u8g2_SetDrawColor(g, 0); }
    // the view's badge (ADR-046 phase 3), then the tempo on every Pads screen (user, 2026-10-10: to see the BPM keys act), the bar.beat at
    // the right of the grid
    const bool panel = samples && ui_colour(g);
    const uint8_t was = panel ? seq_header_begin(g, header) : 0;
    const int badge = ui->hdr_sec ? ui_section_badge(g, header.x, header.y, header.h, ui, head_focus)
                                  : ui_view_badge(g, header.x, header.y, header.h, pads_ui_view(ui), ui->view_sel);
    if (panel && !ui->view_sel && !ui->hdr_sec) seq_header_badge(g, header, badge, pads_ui_view(ui), seq_accent(ui->sseq));
    const int vx = header.x + badge + 2;
    const int ty = gui_text_center(g, header, "B").y;
    char bt[8];
    snprintf(bt, sizeof bt, "%d", bpm);
    const int bw = vx - header.x + u8g2_GetStrWidth(g, bt) + 4;
    u8g2_DrawStr(g, vx, ty, bt);
    u8g2_DrawVLine(g, header.x + bw - 2, header.y + 2, header.h - 4);
    const int marks = ui_header_marks(g, header.x + header.w, header.y, header.h, ui);   // the battery, the modifier held
    const int cw = pads_ui_has_cog(ui) ? ui_header_cog(g, header.x + bw, header.y, header.h, ui->cog_sel, panel ? UC_PANEL : UC_BG) : 0;   // STEPS, SAMPLES
    if (ui->pad_fx || ui->pad_edit || ui->pad_steps) ui_header_title(g, gui_rect(header.x + bw + cw, header.y, header.w - bw - cw - marks, header.h), t, false);
    else {                                                   // the grid: "BANK A", then the position at the right
        if (ui->cap_state == CAPTURE_ST_ARMED) snprintf(t, sizeof t, "REC ready");            // a recording (capture): waiting for a sound / the bar
        else if (ui->cap_state == CAPTURE_ST_RECORDING || ui->cap_state == CAPTURE_ST_FINISHING) snprintf(t, sizeof t, "REC %d:%02d", ui->cap_secs / 60, ui->cap_secs % 60);
        else if (ui->hdr_keys == LAY_PUNCH) snprintf(t, sizeof t, "PUNCH");
        else snprintf(t, sizeof t, "BANK %c", 'A' + ui->pad_bank);
        u8g2_DrawStr(g, header.x + bw + 2, ty, t);
        int bar_n = 0, beat = 0, frac = 0;
        const bool run = audio_transport(&bar_n, &beat, &frac);
        char pos[24];
        if (run) snprintf(pos, sizeof pos, "%d.%d", bar_n > 99 ? 99 : bar_n, beat); else snprintf(pos, sizeof pos, "--");
        const int pw = u8g2_GetStrWidth(g, pos), px = header.x + header.w - marks - 2 - pw;
        ui_ink(g, run ? UC_SRC : UC_DIM);
        if (run && frac < 64) { u8g2_DrawBox(g, px - 1, header.y + 2, pw + 2, header.h - 4); u8g2_SetDrawColor(g, 0); }   // the beat flashes
        u8g2_DrawStr(g, px, ty, pos);
        u8g2_SetDrawColor(g, 1);
        ui_ink(g, UC_TEXT);
    }
    if (panel) seq_header_end(g, was);
    if (playing & (1ull << sel)) {                           // the selected pad sounds
        ui_ink(g, UC_MOD);
        u8g2_DrawStr(g, header.x + header.w - marks - 6, gui_text_center(g, header, ">").y, ">");
        ui_ink(g, UC_TEXT);
    }
    u8g2_SetDrawColor(g, 1);

    if (route_line) {                                        // "< A+B/C >", inverted while left / right change it
        const gui_rect_t line = gui_take_top(&screen, ROUTE_H);
        snprintf(t, sizeof t, "< %s >", rack_route_name(ui->pads->fx.fx_route));
        ui_ink(g, UC_FX);
        if (!ui->view_sel && ui->fx_row == 0) { u8g2_DrawBox(g, line.x, line.y, line.w, line.h - 1); u8g2_SetDrawColor(g, 0); }
        gui_draw_text_centered(g, gui_rect(line.x, line.y, line.w, line.h - 1), t);
        u8g2_SetDrawColor(g, 1);
        ui_ink(g, UC_TEXT);
    }
    if (ui->pad_fx) {                                        // the FX chains, or one module's values
        synth_ui_t *w = (synth_ui_t *)ui;
        const int row = w->row;
        const bool latched = w->latched;
        w->row = ui->fx_row; w->latched = ui->fx_latched;
        const ui_ctx_t ctx = {w, &w->pads->fx, 0};
        screen_draw(fxs ? &fxmod_screen : &scr_rack_screen, g, st, &ctx, screen);
        w->row = row; w->latched = latched;
        return;
    }
    if (ui->pad_edit) {
        synth_ui_t *w = (synth_ui_t *)ui;                    // drawing reads the focus the way pads_ui_handle lends it
        const int row = w->row;
        const bool latched = w->latched;
        w->row = ui->pad_row; w->latched = ui->pad_latched;
        const ui_ctx_t ctx = {w, (rack_t *)rack, 0};
        screen_draw(editor_screen(ui), g, st, &ctx, screen);
        w->row = row; w->latched = latched;
        return;
    }
    if (smp_shown(ui)) {
        synth_ui_t *w = (synth_ui_t *)ui;                    // (drawing reads the page's view the way smp_event lends it)
        smp_lend(w);
        seq_page_draw(g, st, screen, w, ui->sseq);
        smp_lend(w);
        return;
    }
    if (ui->pad_steps) { draw_steps(g, st, ui, screen); return; }
    if (ui->hdr_keys == LAY_PUNCH) { draw_punch(g, screen, ui); return; }
    for (int i = 0; i < PADS_PER_BANK; i++) {
        const int pad = ui->pad_bank * PADS_PER_BANK + i;
        draw_cell(g, gui_grid_cell(screen, 4, 4, i, 0), i, &ui->pads->pad[pad],
                  ui->pbank && ui->pbank->pat ? pseq_pad_muted(ui->pbank, pad, ui->pads->pad[pad].mute) : ui->pads->pad[pad].mute, (playing >> pad) & 1, i == ui->pad_cur);
    }
}

void pads_ui_draw(const synth_ui_t *ui, const rack_t *rack, u8g2_t *g, uint64_t playing, int bpm) {
    draw_pads(ui, rack, g, playing, bpm);
    if (ui->pads) ui_tabs_draw(g, ui);
}

void pads_ui_smp_edit_handle(synth_ui_t *ui, rack_t *rack, ui_event_t e) {
    if (e == UI_BACK) { ui->smp_ed = 0; return; }
    if (e == UI_ROW_TOP) { ui->smp_ed_row = 1; ui->smp_ed_latched = false; return; }
    const int row = ui->row;                             // the screen helpers use the synth UI's focus: lend them this page's
    const bool latched = ui->latched;
    ui->row = ui->smp_ed_row; ui->latched = ui->smp_ed_latched;
    const ui_ctx_t ctx = {ui, rack, 0};
    if (screen_event(&edit_screen, &ctx, e)) ui->pad_ver_changed = true;   // (Ver turned: the only value here that changes the sample)
    ui->smp_ed_row = (uint8_t)(ui->row < 1 ? 1 : ui->row);        // (no header row to go to: there is one page)
    ui->smp_ed_latched = ui->latched;
    ui->row = row; ui->latched = latched;
}

void pads_ui_smp_edit_draw(const synth_ui_t *ui, const rack_t *rack, u8g2_t *g) {
    gui_style_t st;
    gui_style_init(&st, u8g2_GetDisplayWidth(g), u8g2_GetDisplayHeight(g));
    ui_clear(g);
    gui_begin(g, &st);
    uw_frame_begin(ui->now_ms);
    gui_rect_t screen = gui_inset(gui_rect(0, 0, u8g2_GetDisplayWidth(g), u8g2_GetDisplayHeight(g)), st.margin);
    gui_take_top(&screen, ui_tabs_h(ui));
    const gui_rect_t bar = gui_take_top(&screen, GUI_BAR_H);
    const gui_rect_t header = gui_rect(bar.x, bar.y, bar.w, bar.h - 1);
    ui_accent_set(UC_FX);
    ui_ink(g, UC_FX);
    u8g2_DrawHLine(g, bar.x, gui_bottom(bar) - 1, bar.w);
    ui_ink(g, UC_TEXT);
    const int marks = ui_header_marks(g, header.x + header.w, header.y, header.h, ui);
    char t[32];
    if (ui->smp_ed == SMP_ED_TRACK) snprintf(t, sizeof t, "OUT EDIT"); else snprintf(t, sizeof t, "SMP %d EDIT", ui->smp_ed - 1);
    ui_header_title(g, gui_rect(header.x, header.y, header.w - marks, header.h), t, false);
    synth_ui_t *w = (synth_ui_t *)ui;                    // (drawing reads the focus the way the event handler lends it)
    const int row = w->row;
    const bool latched = w->latched;
    w->row = ui->smp_ed_row; w->latched = ui->smp_ed_latched;
    const ui_ctx_t ctx = {w, (rack_t *)rack, 0};
    screen_draw(&edit_screen, g, &st, &ctx, screen);
    w->row = row; w->latched = latched;
    ui_tabs_draw(g, ui);
}
