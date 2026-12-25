// The screens: the header, the parameter lists, the hand-drawn screens (sequencer, rack, effects, FM editor...) and synth_ui_draw().
#include "core/ui_widgets.h"
#include "core/ui_theme.h"
#include "core/ui_screen.h"
#include "core/bindings.h"
#include "hal/hal_display.h"
#include "core/sprites.h"
#include "core/module_sprites.h"
#include "core/ui_sprites_gen.h"
#include "core/dx7_algos.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

/* ---------------- graphs ---------------- */

// Timing preview for SEQ SETUP: one tick per step of the first page; every second tick moves right with swing.
static void draw_seq_cfg(u8g2_t *g, const gui_style_t *st, gui_rect_t box, const seq_t *q) {
    gui_rect_t in = gui_inset(box, 2 + st->padding);
    char buf[24], rate[8], dir[8];
    int step_w = in.w / SEQ_PAGE;
    for (int s = 0; s < seq_pass_steps(q) && s < SEQ_PAGE; s++) {
        int x = in.x + s * step_w + ((s & 1) ? step_w * q->swing / 100 : 0);
        int h = (s % 4 == 0) ? 8 : 4;
        u8g2_DrawVLine(g, x, in.y + 10 - h / 2 + 4, h);
    }
    snprintf(buf, sizeof buf, "%d %s", q->how.mode == SEQ_MODE_EUCLID ? seq_euclid_hits(&q->how, q->steps) : q->steps, q->how.mode == SEQ_MODE_EUCLID ? "hits" : q->how.mode == SEQ_MODE_TREE ? "nodes" : q->how.mode == SEQ_MODE_BOUNCE ? "walls" : "steps");
    gui_draw_text_centered(g, gui_rect(in.x, in.y + 2 * gui_row_h(g, st), in.w, gui_row_h(g, st)), buf);
    snprintf(buf, sizeof buf, "%d BPM", q->bpm);
    gui_draw_text_centered(g, gui_rect(in.x, in.y + 3 * gui_row_h(g, st) + 1, in.w, gui_row_h(g, st)), buf);
    seq_param_format(q, SQP_RATE, rate, sizeof rate);
    seq_param_format(q, q->how.mode == SEQ_MODE_LIST ? SQP_DIR : SQP_MODE, dir, sizeof dir);
    snprintf(buf, sizeof buf, "%s %s", rate, dir);
    gui_draw_text_centered(g, gui_rect(in.x, in.y + 4 * gui_row_h(g, st) + 2, in.w, gui_row_h(g, st)), buf);
}

// PATTERNS: the chain, four entries a row, each the number of its pattern; the entry that plays is inverted (only while the chain
// is on), the one the Slot row shows is framed. Under it the pattern that plays.
static void draw_seq_pat(u8g2_t *g, const gui_style_t *st, gui_rect_t box, const synth_ui_t *ui, const seq_t *q) {
    const seq_bank_t *b = ui->bank;
    if (!b) return;
    gui_rect_t in = gui_inset(box, 2 + st->padding);
    const int cw = in.w / 4, ch = gui_row_h(g, st) + 2;
    char t[16];
    for (int i = 0; i < b->chain_len && i < SEQ_CHAIN_MAX; i++) {
        const gui_rect_t c = gui_rect(in.x + (i % 4) * cw, in.y + (i / 4) * ch, cw - 1, ch - 1);
        const bool playing = b->chain_on && i == b->chain_pos;
        snprintf(t, sizeof t, "%d", b->chain[i] + 1);
        if (playing) { u8g2_DrawBox(g, c.x, c.y, c.w, c.h); u8g2_SetDrawColor(g, 0); }
        gui_draw_text_centered(g, c, t);
        u8g2_SetDrawColor(g, 1);
        if (i == ui->seq_chain_cur && !playing) u8g2_DrawFrame(g, c.x, c.y, c.w, c.h);
    }
    snprintf(t, sizeof t, "Pat %d%s", b->cur + 1, q->running ? " >" : "");
    gui_draw_text_centered(g, gui_rect(in.x, in.y + 4 * ch + 2, in.w, gui_row_h(g, st)), t);
    snprintf(t, sizeof t, "%d steps", q->steps);
    gui_draw_text_centered(g, gui_rect(in.x, in.y + 4 * ch + 3 + gui_row_h(g, st), in.w, gui_row_h(g, st)), t);
}

// A page row: focused = a frame, latched = filled with the value between < > (push = Enter on the pages, ADR-046 phase 2).
static void draw_row(u8g2_t *g, const gui_style_t *st, gui_rect_t r, const char *label, const char *val, const synth_ui_t *ui, int row) {
    uw_field(g, st, r, label, val, ui_accent(), ui->row != row ? GUI_PLAIN : ui->latched ? GUI_LATCHED : GUI_FOCUSED, false);
}

/* ---------------- samples ---------------- */

/* ---------------- general settings ---------------- */

// Info box next to the general parameters: which engine builds the sound.

/* ---------------- FM editor ---------------- */

void draw_synth_info(u8g2_t *g, const gui_style_t *st, gui_rect_t box, const rack_t *rack) {
    char buf[24];
    int rh = gui_row_h(g, st);
    gui_rect_t r = gui_rect(box.x, box.y + rh - 1, box.w, rh);
    gui_draw_text_centered(g, r, synth_type_name((synth_type_t)rack->cfg.type));
    if (synth_type_is_fm(rack->cfg.type)) {
        gui_draw_text_centered(g, gui_below(r, st->gap + 2, rh), rack->cfg.fm.name);
        synth_config_format(&rack->cfg, CFGP_PATCH, buf, sizeof buf);
        gui_draw_text_centered(g, gui_below(r, st->gap + 2 + 2 * rh, rh), buf);
    } else if (synth_type_is_strings(rack->cfg.type)) {
        gui_draw_text_centered(g, gui_below(r, st->gap + 2, rh), "pads, chords");
        gui_draw_text_centered(g, gui_below(r, st->gap + 2 + 2 * rh, rh), "2 osc/voice");
    } else if (synth_type_is_input(rack->cfg.type)) {
        gui_draw_text_centered(g, gui_below(r, st->gap + 2, rh), "audio in");
        gui_draw_text_centered(g, gui_below(r, st->gap + 2 + 2 * rh, rh), "-> row M FX");
        gui_draw_text_centered(g, gui_below(r, st->gap + 2 + 4 * rh, rh), "no voices");
        return;
    } else {
        snprintf(buf, sizeof buf, "%d modules", rack->count);
        gui_draw_text_centered(g, gui_below(r, st->gap + 2, rh), buf);
        bool para = false;                                       // (a Para module: part of the sound runs once on the voices' sum)
        for (int i = 0; i < rack->count; i++) para |= rack->slot[i].para && rack_can_para(rack, i);
        gui_draw_text_centered(g, gui_below(r, st->gap + 2 + 2 * rh, rh), para ? "paraphonic" : "rack synth");
    }
    if (synth_config_is_mono(&rack->cfg)) snprintf(buf, sizeof buf, "mono");
    else snprintf(buf, sizeof buf, "%d voices", synth_config_voices(&rack->cfg));
    gui_draw_text_centered(g, gui_below(r, st->gap + 2 + 4 * rh, rh), buf);
}

// Label and value of row `row` of an FM page (fm_page_row).
static const char *fm_row_text(const synth_ui_t *ui, const rack_t *rack, const page_t *pg, int row, char *val, int n) {
    fm_row_t r;
    if (!fm_page_row(ui, pg, row, &r)) { snprintf(val, (size_t)n, "?"); return "?"; }
    if (r.cfg >= 0) { synth_config_format(&rack->cfg, (cfg_param_id_t)r.cfg, val, (size_t)n); return synth_config_label((cfg_param_id_t)r.cfg); }
    dx7_value_format(&rack->cfg.fm, r.op, r.v, val, (size_t)n);
    if (pg->graph == GRAPH_FM_OP && r.v >= DXV_EG_L1 && r.v <= DXV_EG_T4) return r.v >= DXV_EG_T1 ? "Time" : "Level";   // (the point's)
    return dx7_value_label(r.op, r.v);
}

/* ---------------- screen ---------------- */

static env_params_t module_env(const rack_slot_t *s) {
    if (s->type == MOD_FILTER)
        return (env_params_t){s->v[MP_FL_A], s->v[MP_FL_D], s->v[MP_FL_S], s->v[MP_FL_R], 0, s->v[MP_FL_ACV], s->v[MP_FL_DCV], s->v[MP_FL_RCV]};
    return (env_params_t){s->v[MP_EN_A], s->v[MP_EN_D], s->v[MP_EN_S], s->v[MP_EN_R], s->v[MP_EN_HOLD], s->v[MP_EN_ACV], s->v[MP_EN_DCV], s->v[MP_EN_RCV]};
}

static const char *row_text(const synth_ui_t *ui, const synth_params_t *p, const seq_t *seq, const rack_t *rack, const page_t *pg, int row,
                            char *val, int n);

// The hand-drawn pages' rows: the EG's point (Pt, Time, Lvl, Crv), the motion sequencer's step (Lane, Step, Val, On) and lane (Lane, Tgt,
// Mode, Pol, Dpth); every other page through row_text.
const char *ui_page_row_text(const synth_ui_t *ui, const synth_params_t *p, const seq_t *seq, const rack_t *rack, const page_t *pg, int row,
                             char *val, int n) {
    if (pg->slot != GLOBAL_PAGE && pg->graph == GRAPH_EG) {
        static const char *const label[4] = {"Pt", "Time", "Lvl", "Crv"};
        if (row <= 1) snprintf(val, (size_t)n, "%d/4", ui->eg_pt + 1);
        else rack_mparam_format(&rack->slot[pg->slot], 3 * ui->eg_pt + (row - 2), val, n);
        return label[(row - 1) & 3];
    }
    if (pg->slot != GLOBAL_PAGE && (pg->graph == GRAPH_MS_STEPS || pg->graph == GRAPH_MS_LANE)) {
        const ms_lane_t *l = &rack_ms_const(rack, pg->slot)->lane[ui->ms_lane];
        if (row <= 1) { snprintf(val, (size_t)n, "%d/%d", ui->ms_lane + 1, MS_LANES); return "Lane"; }
        if (pg->graph == GRAPH_MS_STEPS) {
            const int steps = seq ? seq_motion_steps(seq) : MS_STEPS;
            if (row == 2) { snprintf(val, (size_t)n, "%02d/%02d", ui->ms_step + 1, steps); return "Step"; }
            if (row == 3) { snprintf(val, (size_t)n, "%d%%", l->val[ui->ms_step]); return "Val"; }
            snprintf(val, (size_t)n, "%s", (l->active >> ui->ms_step & 1u) ? "Yes" : "No");
            return "On";
        }
        switch (row) {
            case 2: rack_ms_target_name(rack, l, val, n); return "Tgt";
            case 3: snprintf(val, (size_t)n, "%s", l->linear ? "Lin" : "Step"); return "Mode";
            case 4: snprintf(val, (size_t)n, "%s", l->bipolar ? "Bi" : "Uni"); return "Pol";
            default: rack_ms_depth_format(rack, (ms_lane_t *)l, val, n); return "Dpth";
        }
    }
    return row_text(ui, p, seq, rack, pg, row, val, n);
}

// A page row's label, and its value as text in val (the rows of every page that is a list of values; i = 1..count).
static const char *row_text(const synth_ui_t *ui, const synth_params_t *p, const seq_t *seq, const rack_t *rack, const page_t *pg, int row,
                            char *val, int n) {
    const int i = row - 1;
    const rack_slot_t *ms = pg->slot != GLOBAL_PAGE ? &rack->slot[pg->slot] : NULL;
    const char *label;
    if (ms && pg->params[i] == PRM_RESET) {
        label = "Reset";
        snprintf(val, (size_t)n, "All");
    } else if (ms && pg->params[i] == PRM_EDIT) {
        label = "Edit";
        snprintf(val, (size_t)n, "%s", ms->v[MP_SM_FILE] > 0.5f && !rack_slot_is_track(ms) ? ">>" : "--");
    } else if (ms && (pg->params[i] == PRM_TGT || pg->params[i] == PRM_TPRM)) {
        const int ti = ms->tgt_id ? rack_target(rack, ms->tgt_id) : RACK_NONE;
        if (pg->params[i] == PRM_TGT) {
            label = "Tgt";
            rack_target_name(rack, ti, ms->tgt_param, val, n);
        } else {
            label = "Prm";
            if (ti == RACK_NONE) snprintf(val, (size_t)n, "--");
            else snprintf(val, (size_t)n, "%s", rack_target_param(rack, ti, ms->tgt_param));
        }
    } else if (ms) {
        label = rack_slot_mparam_label(ms, pg->params[i]);
        rack_mparam_format(ms, pg->params[i], val, n);
        if (pg->params[i] == rack_depth_index((module_type_t)ms->type)) rack_depth_format(rack, pg->slot, val, n);
        if (ms->type == MOD_SAMPLER && pg->params[i] == MP_SM_FILE) {
            if (rack_slot_is_track(ms)) snprintf(val, (size_t)n, "(song)");   // (the song says what it plays)
            else file_label((int)ms->v[MP_SM_FILE] - 1, val, n);
        }
    } else if (graph_is_fm(pg->graph)) {
        label = fm_row_text(ui, rack, pg, row, val, n);
    } else if (pg->graph == GRAPH_SEQ_PAT) {
        label = seq_pat_row_text(ui, seq, row, val, n);
    } else if (pg->graph == GRAPH_SEQ_CFG) {
        label = seq_param_label_of(seq, (seq_param_id_t)pg->params[i]);
        seq_param_format(seq, (seq_param_id_t)pg->params[i], val, n);
    } else {
        label = param_label((param_id_t)pg->params[i]);
        param_format(p, (param_id_t)pg->params[i], val, n);
    }
    return label;
}

void synth_ui_legend(synth_ui_t *ui, synth_params_t *params, seq_t *seq, rack_t *rack, legend_cell_t cell[SYNTH_UI_COL_KNOBS]) {
    for (int k = 0; k < SYNTH_UI_COL_KNOBS; k++) ui_legend_cell_none(&cell[k]);
    if (ui->in_rack) {                                                    // the menu: only the CURVES tab's point (CURVES_KNOB_X / _Y)
        if (!synth_ui_on_curves_tab(ui, rack)) return;
        const int kx = CURVES_KNOB_X - CTL_COL_KNOB_0, ky = CURVES_KNOB_Y - CTL_COL_KNOB_0;
        if (kx >= 0 && kx < SYNTH_UI_COL_KNOBS) { snprintf(cell[kx].label, sizeof cell[kx].label, "Pt X"); cell[kx].state = 1; }
        if (ky >= 0 && ky < SYNTH_UI_COL_KNOBS) { snprintf(cell[ky].label, sizeof cell[ky].label, "Pt Y"); cell[ky].state = 1; }
        return;
    }
    page_t pg;
    get_page(ui, rack, ui->page, &pg);
    if (pg.graph == GRAPH_SEQ) {                                          // the step under the cursor: each knob must move before it writes
        static const char *const name[SYNTH_UI_COL_KNOBS] = {"Note", "Len", "Vel", "Prob"};
        for (int k = 0; k < SYNTH_UI_COL_KNOBS; k++) {
            snprintf(cell[k].label, sizeof cell[k].label, "%s", ui->seq_classic && k == 1 ? "Acc" : ui->seq_classic && k == 2 ? "Sld" : name[k]);
            cell[k].state = (int8_t)(ui->seq_knob_live >> k & 1);
        }
        return;
    }
    (void)params;                                                         // elsewhere K1..K4 play macros: the app's resolver fills them
}

// Each menu tab's colour (its header's rule, its latched values, its buttons): the sound's in the sources' green, the controls' in the
// modulators' amber, the curves' in the shapers' violet, the LEDs in the effects' blue, the presets in the output's red, the machine grey.
static ui_colour_t tab_accent(tab_t t) {
    switch (t) {
        case TAB_SOUND:                                                                                    return UC_SRC;
        case TAB_KEYS: case TAB_FKEYS: case TAB_KEYBOARD: case TAB_MODS: case TAB_MACROS: case TAB_GMACROS: case TAB_JOY:                                      return UC_MOD;
        case TAB_CURVES:                                                                                   return UC_SHP;
        case TAB_LEDS:                                                                                     return UC_FX;
        case TAB_PRESET:                                                                                   return UC_OUT;
        default:                                                                                           return UC_UTL;
    }
}

/* ---------------- SEQ SETUP and PATTERNS on a tall screen (ADR-073) ---------------- */

static gui_state_t row_state(const synth_ui_t *ui, int row) { return ui->row != row ? GUI_PLAIN : ui->latched ? GUI_LATCHED : GUI_FOCUSED; }

// Under SEQ SETUP's rows: the steps of the first page, eight a row, the beats' first in the full colour; swing: every second one starts late.
static void draw_seq_cfg_steps(u8g2_t *g, gui_rect_t area, const seq_t *q) {
    const int n = seq_pass_steps(q) < SEQ_PAGE ? seq_pass_steps(q) : SEQ_PAGE, rows = (n + 7) / 8, w = area.w / 8;
    const int room = (area.h - 9) / (rows ? rows : 1), h = room > 16 ? 13 : room - 3;
    if (!rows || h < 4) return;
    for (int s = 0; s < n; s++) {
        const int late = (s & 1) ? (w - 2) * q->swing / 200 : 0, x = area.x + s % 8 * w + 1 + late, y = area.y + s / 8 * (h + 3);
        if (ui_colour(g)) ui_fill(g, x, y, w - 2 - late, h, s % 4 == 0 ? seq_accent(q) : ui_dim(seq_accent(q)));
        else if (s % 4 == 0) u8g2_DrawBox(g, x, y, w - 2 - late, h);
        else u8g2_DrawFrame(g, x, y, w - 2 - late, h);
    }
    const int count = q->how.mode == SEQ_MODE_EUCLID ? seq_euclid_hits(&q->how, q->steps) : q->steps;
    char t[24];
    snprintf(t, sizeof t, "%d %s", count, q->how.mode == SEQ_MODE_EUCLID ? "hits" : q->how.mode == SEQ_MODE_TREE ? "nodes"
                                          : q->how.mode == SEQ_MODE_BOUNCE ? "walls" : "steps");
    uw_text(g, area.x + 3, area.y + rows * (h + 3) + 7, t, UC_UTL);
}

// SEQ SETUP: the type across the top, the settings two by two (in reading order: up / down still steps through them), a last odd one
// across, the steps under them.
static void draw_seq_setup(u8g2_t *g, const gui_style_t *st, gui_rect_t area, const synth_ui_t *ui, const synth_params_t *p, const seq_t *q,
                           const rack_t *rack, const page_t *pg) {
    char val[24];
    int y = area.y + 1;
    for (int i = 0; i < pg->count; i++) {
        const bool pair = i > 0 && !((i & 1) && i == pg->count - 1), right = pair && !(i & 1);
        const gui_rect_t r = gui_rect(area.x + (right ? area.w / 2 + 1 : 0), y, pair ? area.w / 2 - 1 : area.w, UI_ROW_H);
        const char *label = row_text(ui, p, q, rack, pg, i + 1, val, sizeof val);
        uw_field(g, st, r, label, val, ui_accent(), row_state(ui, i + 1), false);
        if (!pair || right) y += UI_ROW_H + (i == 0 ? 2 : 0);
    }
    draw_seq_cfg_steps(g, gui_rect(area.x, y + 6, area.w, area.y + area.h - y - 6), q);
}

// PATTERNS: does pattern k hold anything (its notes, or a type of its own)? The one that plays is in q.
static bool seq_pattern_used(const seq_bank_t *b, const seq_t *q, int k) {
    if (k != b->cur && !b->pat) return false;
    const seq_step_t *step = k == b->cur ? q->step : b->pat[k].step;
    if ((k == b->cur ? q->how.mode : b->pat[k].how.mode) != SEQ_MODE_LIST) return true;
    for (int i = 0; i < SEQ_MAX_STEPS; i++)
        for (int v = 0; v < SEQ_CHORD; v++) if (step[i].note[v]) return true;
    return false;
}

// One numbered box of PATTERNS: a pattern of the grid, an entry of the chain. fill / ink: in colour; `solid`: how a one-colour screen
// shows it; frame: UC_BG = none.
static void seq_box(u8g2_t *g, gui_rect_t r, int number, bool solid, ui_colour_t fill, ui_colour_t ink, ui_colour_t frame) {
    char t[4];
    snprintf(t, sizeof t, "%d", number);
    const int x = r.x + (r.w - u8g2_GetStrWidth(g, t)) / 2, base = r.y + (r.h + u8g2_GetAscent(g)) / 2;
    if (ui_colour(g)) {
        if (fill != UC_BG) ui_fill(g, r.x, r.y, r.w, r.h, fill);
        if (frame != UC_BG) { ui_ink(g, frame); u8g2_DrawFrame(g, r.x, r.y, r.w, r.h); ui_ink(g, UC_TEXT); }
        uw_text(g, x, base, t, ink);
        return;
    }
    if (solid) { u8g2_DrawBox(g, r.x, r.y, r.w, r.h); u8g2_SetDrawColor(g, 0); }
    else if (frame != UC_BG) u8g2_DrawFrame(g, r.x, r.y, r.w, r.h);
    uw_text(g, x, base, t, solid ? UC_BG : UC_TEXT);
    u8g2_SetDrawColor(g, 1);
}

// The patterns in two rows of four (the one in hand filled, those with notes dim, a queued one framed), the page's rows, the chain (the
// entry that plays filled, the one the Slot row shows framed).
static void draw_seq_patterns(u8g2_t *g, const gui_style_t *st, gui_rect_t area, const synth_ui_t *ui, const synth_params_t *p, const seq_t *q, const rack_t *rack,
                              const page_t *pg) {
    const seq_bank_t *b = ui->bank;
    const ui_colour_t accent = seq_accent(q);
    const int chain_rows = b ? (b->chain_len + 7) / 8 : 0, spare = area.h - pg->count * UI_ROW_H - chain_rows * 11 - 4;
    const int ch = spare / 2 > 22 ? 22 : spare / 2 < 9 ? 9 : spare / 2, cw = area.w / 4;
    for (int k = 0; b && k < SEQ_PATTERNS; k++) {
        const gui_rect_t r = gui_rect(area.x + k % 4 * cw + 1, area.y + k / 4 * ch + 1, cw - 2, ch - 2);
        const bool cur = k == b->cur, used = seq_pattern_used(b, q, k);
        seq_box(g, r, k + 1, cur, cur ? accent : used ? ui_dim(accent) : UC_BG, cur ? UC_BG : used ? UC_TEXT : UC_DIM,
                cur ? UC_CURSOR : k == b->next ? accent : used ? UC_BG : UC_DIM);
    }
    const int y = area.y + 2 * ch + 2;
    char val[24];
    for (int i = 0; i < pg->count; i++) {
        const char *label = row_text(ui, p, q, rack, pg, i + 1, val, sizeof val);
        uw_field(g, st, gui_rect(area.x, y + i * UI_ROW_H, area.w, UI_ROW_H), label, val, ui_accent(), row_state(ui, i + 1), false);
    }
    for (int i = 0; b && i < b->chain_len && i < SEQ_CHAIN_MAX; i++) {
        const gui_rect_t r = gui_rect(area.x + i % 8 * (area.w / 8), y + pg->count * UI_ROW_H + 2 + i / 8 * 11, area.w / 8 - 1, 10);
        if (r.y + r.h > area.y + area.h) break;
        const bool playing = b->chain_on && i == b->chain_pos;
        seq_box(g, r, b->chain[i] + 1, playing, playing ? accent : UC_TILE, playing ? UC_BG : UC_TEXT, i == ui->seq_chain_cur ? UC_CURSOR : UC_BG);
    }
}

static void draw_screen(const synth_ui_t *ui, const synth_params_t *p, const seq_t *seq, const rack_t *rack, u8g2_t *g) {
    gui_style_t style;
    const int content_h = u8g2_GetDisplayHeight(g) - (ui_legend_shown(ui, rack, false) ? ui_legend_h(g) : 0);   // the knob legend's zone: the app draws it
    gui_style_init(&style, u8g2_GetDisplayWidth(g), content_h);
    style.ink = ui_style_ink;                                               // (the pies drawn by a screen)
    style.shade = ui_style_shade;
    const int tabs = ui_tabs_h(ui);                                         // (the sections' tabs: everything below them)
    style.graph.y += tabs; style.graph.h -= tabs;
    const gui_style_t *st = &style;
    page_t pg;
    char val[24];

    ui_clear(g);
    gui_begin(g, st);
    uw_frame_begin(ui->now_ms);                                       // (the sliding texts' clock)

    gui_rect_t screen = gui_inset(gui_rect(0, 0, u8g2_GetDisplayWidth(g), content_h), st->margin);
    gui_take_top(&screen, tabs);
    int row_h = gui_row_h(g, st);
    if (ui->in_rack) {                                                     // a screen with no top bar (the RACK tab): the battery and the marks in the corner
        const screen_def_t *s = screen_shown(ui, rack, tab_kind(rack, ui->menu_tab));
        if (s->no_header) {
            const ui_ctx_t ctx = {(synth_ui_t *)ui, (rack_t *)rack, 0, (synth_params_t *)p, (seq_t *)seq};   // drawing only reads
            ui_accent_set(tab_accent(tab_kind(rack, ui->menu_tab)));
            screen_draw(s, g, st, &ctx, screen);
            ui_marks_draw(g, ui, tabs && s != &scr_map_screen ? (GUI_BAR_H - 1 - UI_MARKS_H) / 2 : 0);   // (a title: mid-way in it)
            return;
        }
    }
    gui_rect_t bar = gui_take_top(&screen, GUI_BAR_H);                     // the top bar: one 16 px grid row, its last pixel row is the rule
    const gui_rect_t header = gui_rect(bar.x, bar.y, bar.w, bar.h - 1);

    // header (row 0), ADR-046 phase 3: the view's badge at the left (its own focus: ui->view_sel), where the page is in the view ("3/19"),
    // then the page selector with arrows (the page's title, or the menu tab's name), the marks at the right
    char title[24];
    if (ui->in_rack) snprintf(title, sizeof title, "%s", tab_name(tab_kind(rack, ui->menu_tab)));
    else { get_page(ui, rack, ui->page, &pg); snprintf(title, sizeof title, "%s", pg.title); }
    const view_t view = synth_ui_view(ui, rack);
    const bool of_seq = !ui->in_rack && (pg.graph == GRAPH_SEQ || pg.graph == GRAPH_SEQ_CFG);
    ui_accent_set(ui->in_rack ? tab_accent(tab_kind(rack, ui->menu_tab)) : of_seq ? seq_accent(seq) : UC_UTL);
    const bool title_focus = ui->row == 0 && !ui->view_sel && !ui->cog_sel;              // (the whole header inverted)
    const bool panel = of_seq && ui_colour(g) && !title_focus;
    ui_ink(g, of_seq ? ui_dim(ui_accent()) : ui_accent());              // (the rule under the header in the screen's colour)
    u8g2_DrawHLine(g, bar.x, gui_bottom(bar) - 1, bar.w);
    ui_ink(g, UC_TEXT);
    if (title_focus) { u8g2_DrawBox(g, header.x, header.y, header.w, header.h); u8g2_SetDrawColor(g, 0); }
    const uint8_t was = panel ? seq_header_begin(g, header) : 0;
    const int badge = ui->hdr_sec ? ui_section_badge(g, header.x, header.y, header.h, ui, title_focus)
                                  : ui_view_badge(g, header.x, header.y, header.h, view, ui->row == 0 && ui->view_sel);
    if (panel && !ui->view_sel && !ui->hdr_sec) seq_header_badge(g, header, badge, view, ui_accent());
    int first;
    const int n_pages = synth_ui_view_pages(ui, rack, view, &first);
    int x = header.x + badge + 2;
    const bool ring = ui->in_rack || !ui_page_off_ring(ui, ui->page);      // (SEQ SETUP: behind a cog, no place in the ring)
    // (the RACK view: no number, no arrows; the map is its main screen, SOUND its settings behind the cog: the user, 2026-12-06)
    const bool paged = n_pages > 1 && ring && view != VIEW_RACK;
    if (paged) {
        char n[24];
        snprintf(n, sizeof n, "%d/%d", (ui->in_rack ? ui->menu_tab : ui->page) - first + 1, n_pages);
        if (panel) ui_ink(g, UC_DIM);
        u8g2_DrawStr(g, x, gui_text_center(g, header, n).y, n);
        ui_ink(g, UC_TEXT);
        x += u8g2_GetStrWidth(g, n) + 2;
    }
    if (synth_ui_shows_seq(ui))                                       // the screen's settings (ADR-063)
        x += ui_header_cog(g, x, header.y, header.h, ui->row == 0 && !ui->view_sel, panel ? UC_PANEL : UC_BG) + 1;
    const int used = ui_header_marks(g, header.x + header.w, header.y, header.h, ui);   // the battery, the modifier held
    const gui_rect_t room = gui_rect(x, header.y, header.x + header.w - used - x, header.h);
    ui_header_title(g, room, title, paged);
    if (panel) seq_header_end(g, was);
    u8g2_SetDrawColor(g, 1);

    if (ui->in_rack) {                           // every tab of the menu is a declarative screen (ui_screen.h)
        const ui_ctx_t ctx = {(synth_ui_t *)ui, (rack_t *)rack, 0, (synth_params_t *)p, (seq_t *)seq};   // drawing only reads
        screen_draw(screen_shown(ui, rack, tab_kind(rack, ui->menu_tab)), g, st, &ctx, screen);
        return;
    }
    if (pg.graph == GRAPH_SEQ) {
        seq_page_draw(g, st, screen, ui, seq);
        return;
    }

    // SEQ SETUP, PATTERNS: a tall screen has its own (rows of the full width, ADR-073); a short one the rows on the left, the picture on
    // the right
    if (ui_tall(g) && pg.graph == GRAPH_SEQ_CFG) { draw_seq_setup(g, st, screen, ui, p, seq, rack, &pg); return; }
    if (ui_tall(g) && pg.graph == GRAPH_SEQ_PAT) { draw_seq_patterns(g, st, screen, ui, p, seq, rack, &pg); return; }
    const gui_rect_t list = gui_take_left(&screen, st->list_w), box = gui_rect(st->graph.x, st->graph.y, st->graph.w, st->graph.h);
    gui_rect_t row = gui_rect(list.x, list.y + st->list_top, list.w - 1, row_h);
    for (int i = 0; i < pg.count; i++) {
        const char *label = row_text(ui, p, seq, rack, &pg, i + 1, val, sizeof val);
        draw_row(g, st, row, label, val, ui, i + 1);
        row = gui_below(row, st->gap, row_h);
    }

    // graph of the current page (in colour: a dim frame, the picture in the page's colour)
    ui_ink(g, UC_DIM);
    u8g2_DrawFrame(g, box.x, box.y, box.w, box.h);
    ui_ink(g, ui_accent());
    ui_page_picture(g, st, box, ui, p, seq, rack, &pg);
    ui_ink(g, UC_TEXT);
}

void synth_ui_draw(const synth_ui_t *ui, const synth_params_t *p, const seq_t *seq, const rack_t *rack, u8g2_t *g) {
    draw_screen(ui, p, seq, rack, g);
    ui_tabs_draw(g, ui);                                                   // (last: over whatever a screen drew up there)
}

void ui_page_picture(u8g2_t *g, const gui_style_t *st, gui_rect_t box, const synth_ui_t *ui, const synth_params_t *p, const seq_t *seq,
                     const rack_t *rack, const page_t *pg) {
    const rack_slot_t *ms = pg->slot != GLOBAL_PAGE ? &rack->slot[pg->slot] : NULL;
    switch (pg->graph) {
        case GRAPH_WAVE:
            if (ms->type == MOD_LFO) {
                static const int lfo_wave[4] = {WAVE_SINE, WAVE_TRIANGLE, WAVE_SAW_DOWN, WAVE_PULSE};
                draw_wave(g, box, lfo_wave[(int)ms->v[MP_LF_SHAPE]], 0.5f, st->wave_cycles);
            } else if (!(ui->scope_live && draw_osc_scope(g, box, ms->id, st->wave_cycles))) {   // playing: the oscillator live
                const int gen = rack_wave_id((int)ms->v[MP_OC_WAVE]);                  // the generator's own number
                if (gen >= OC_FIRST_ENGINE) {                                          // the models and the engines: rendered by the engine
                    char nm[16];
                    rack_mparam_format(ms, MP_OC_WAVE, nm, sizeof nm);
                    if (gen >= OC_FIRST_MI) draw_mi_preview(g, box, gen - OC_FIRST_MI, ms->v[MP_OC_PW], ms->v[MP_OC_MORPH], ms->v[MP_OC_HARM], st->wave_cycles, nm);
                    else draw_engine_preview(g, box, gen - OC_FIRST_ENGINE, ms->v[MP_OC_PW], ms->v[MP_OC_MORPH], st->wave_cycles, nm);
                } else draw_wave(g, box, gen, ms->v[MP_OC_PW], st->wave_cycles);
            }
            break;
        case GRAPH_EG:      draw_eg_graph(g, box, ms, ui->eg_pt); break;
        case GRAPH_MS_STEPS:
        case GRAPH_MS_LANE: {
            const int steps = seq ? seq_motion_steps(seq) : MS_STEPS;
            draw_ms_curve(g, box, &rack_ms_const(rack, pg->slot)->lane[ui->ms_lane], steps);
            if (pg->graph == GRAPH_MS_STEPS) {                                 // the step being edited (dotted), the one playing (solid)
                const int x = box.x + 1 + (2 * ui->ms_step + 1) * (box.w - 2) / (2 * steps);
                for (int y = box.y + 1; y < box.y + box.h - 1; y += 2) u8g2_DrawPixel(g, x, y);
                if (seq && seq->running && seq->pos >= 0) {
                    const int px = box.x + 1 + (2 * (seq->pos % steps) + 1) * (box.w - 2) / (2 * steps);
                    u8g2_DrawVLine(g, px, box.y + 1, box.h - 2);
                }
            }
        } break;
        case GRAPH_ENV:     { env_params_t e = module_env(ms); draw_env(g, box, &e); } break;
        case GRAPH_EG_REL:  draw_eg_graph(g, box, ms, -1); break;
        case GRAPH_COMB:    draw_comb(g, box, ms->v[MP_RS_FB], ms->v[MP_RS_MIX]); break;
        case GRAPH_FX:      draw_fx_module(g, box, ms); break;
        case GRAPH_SAMPLE: {
            audio_sample_info_t in;
            const bool have = audio_sample_info((int)ms->v[MP_SM_FILE] - 1, &in);
            draw_sample_graph(g, box, have ? &in : NULL, (int)ms->v[MP_SM_SLICE] - 1, ms->v[MP_SM_START], ms->v[MP_SM_LOOP] != 1.0f);
        } break;
        case GRAPH_FILTER:  draw_filter(g, box, (int)ms->v[MP_FL_TYPE], ms->v[MP_FL_CUT], ms->v[MP_FL_RES]); break;
        case GRAPH_SAT:     draw_sat(g, box, ms); break;
        case GRAPH_AMP_ENV: draw_env_editor(g, box, &p->amp_env, ui_on_env(ui, pg) ? ui->fm_pt & 3 : -1); break;
        case GRAPH_STR_OSC: draw_str_osc(g, box, &p->str); break;
        case GRAPH_STR_LP:  draw_str_lp(g, box, &p->str); break;
        case GRAPH_INPUT:   draw_input_meter(g, box); break;
        case GRAPH_SEQ_CFG: draw_seq_cfg(g, st, box, seq); break;
        case GRAPH_SEQ_PAT: draw_seq_pat(g, st, box, ui, seq); break;
        case GRAPH_FM:      draw_algo(g, box, &rack->cfg.fm, -1); break;                                   // the operator tree
        case GRAPH_FM_OP:   draw_eg_editor(g, box, &rack->cfg.fm, pg->def - GP_FM_OP_BASE, ui_on_env(ui, pg) ? ui->fm_pt & 3 : -1); break;
        default: break;
    }
}
