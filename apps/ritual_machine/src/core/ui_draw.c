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

/* ---------------- sequencer ---------------- */

// Piano roll: one column per step of the page the cursor is on (SEQ_PAGE steps; a shorter pattern: wider columns), SEQ_ROLL_NOTES
// semitones high, a note as long as its length. A step's chord: one per note. On the 128 x 128 screen (ADR-042 decision 28) 3 px a
// semitone and each note an unfilled box (roll_note), the selected one larger; a lower screen keeps thin filled bars (dotted when
// it may not play, cut into its ratchet's hits). A note outside the window: a dot on the edge it is beyond. Below it: playhead
// strip, then the info lines (seq_info). All coordinates come from the gui_* layout helpers and the style sheet.
//
// The roll scrolls (user, 2026-10-14): sideways by pages of SEQ_PAGE steps, up and down by octaves. It shows the cursor's page and
// the edited note; while it runs and nothing was edited by hand lately (ui->seq_follow, the app's), the page of the step that plays
// and that step's highest note. The playhead on another page than the one shown: a mark at that end of its strip.

// The lowest note the roll shows: the octave of the lowest note of the page, moved up when the note in focus would be above the window.
static int seq_roll_low(const seq_t *q, int first, int shown, int focus) {
    int low = 0;
    for (int s = first; s < first + shown; s++)
        for (int k = 0; k < SEQ_CHORD; k++) {
            const int n = q->step[s].note[k];
            if (n && (!low || n < low)) low = n;
        }
    if (!low) low = 48;
    low = low / 12 * 12;
    if (focus >= low + SEQ_ROLL_NOTES) low = focus / 12 * 12 - 12;
    else if (focus && focus < low) low = focus / 12 * 12;
    return low;
}

// The pitch the roll's cursor is on: the selected note, or where the empty slot would put one.
static int seq_sel_pitch(const synth_ui_t *ui, const seq_t *q, int cursor, int *voice) {
    *voice = seq_slot_voice(q, cursor, ui->seq_voice);
    const int n = q->step[cursor].note[*voice];
    return n ? n : seq_free_pitch(q, cursor);
}

void synth_ui_seq_view(const synth_ui_t *ui, const seq_t *q, int *first, int *low) {
    const int cursor = ui->cursor < q->steps ? ui->cursor : q->steps - 1;
    const bool follow = ui->seq_follow && q->running && q->pos >= 0 && q->pos < q->steps;
    const int at = follow ? q->pos : cursor;
    int voice;
    int focus = seq_sel_pitch(ui, q, cursor, &voice);
    if (follow) {                                                    // the step that plays: its highest note
        focus = 0;
        for (int k = 0; k < SEQ_CHORD; k++) if (q->step[at].note[k] > focus) focus = q->step[at].note[k];
    }
    const int cols = q->steps < SEQ_PAGE ? q->steps : SEQ_PAGE;
    *first = at / SEQ_PAGE * SEQ_PAGE;
    *low = seq_roll_low(q, *first, q->steps - *first < cols ? q->steps - *first : cols, focus);
}

// One note of the tall roll (ADR-042 decision 28): an unfilled box, its inside filled from the left to the velocity (one pixel at
// least); the top and bottom lines dotted when it may not play (Prob); a pixel of its inside inverted where each ratchet hit after
// the first starts. The selected note is drawn 1 px larger on every side, over what is under it.
static void roll_note(u8g2_t *g, int x, int y, int w, int h, const seq_step_t *sp) {
    if (w < 3) w = 3;
    u8g2_SetDrawColor(g, 0);
    u8g2_DrawBox(g, x, y, w, h);
    u8g2_SetDrawColor(g, 1);
    u8g2_DrawVLine(g, x, y, h);
    u8g2_DrawVLine(g, x + w - 1, y, h);
    for (int px = x + 1; px < x + w - 1; px++)
        if (sp->prob >= 100 || (px - x) % 2 == 0) { u8g2_DrawPixel(g, px, y); u8g2_DrawPixel(g, px, y + h - 1); }
    const int in = w - 2;
    int fill = (sp->vel * in + 63) / 127;
    if (fill < 1 && sp->vel > 0) fill = 1;
    if (fill > in) fill = in;
    if (fill > 0) for (int r = y + 1; r < y + h - 1; r++) u8g2_DrawHLine(g, x + 1, r, fill);
    if (sp->ratchet > 1) {
        u8g2_SetDrawColor(g, 2);
        for (int k = 1; k < sp->ratchet; k++) u8g2_DrawVLine(g, x + 1 + k * in / sp->ratchet, y + 1, h - 2);
        u8g2_SetDrawColor(g, 1);
    }
}

// The i-th value of the type's own line (SEQ_ROW_OWN + i).
static void seq_own_text(const synth_ui_t *ui, const seq_t *q, int i, char *t, size_t n) {
    char v[12];
    const int id = seq_own_param(q->how.mode, i);
    const seq_node_t *const node = &q->how.node[ui->cursor < SEQ_NODES ? ui->cursor : 0];
    if (id >= 0) {
        seq_param_format(q, (seq_param_id_t)id, v, sizeof v);
        const char *const what = id == SQP_STEPS ? "Stp" : id == SQP_PULSE ? "Len" : id == SQP_HITS ? "Hit" : id == SQP_ROT ? "Rot" : id == SQP_BARS && q->how.euclid.bars ? "Bar" : "";
        snprintf(t, n, "%s%s", what, v);
    } else switch (i) {
        case SEQ_TREE_ADD:  snprintf(t, n, "Add"); break;
        case SEQ_TREE_ROLL: snprintf(t, n, "%s", node->roll ? "Roll each" : "One roll"); break;
        case SEQ_TREE_BACK: if (node->back) snprintf(t, n, "<%d", node->back); else snprintf(t, n, "<-"); break;
        case SEQ_TREE_BACK_PROB: if (node->back) snprintf(t, n, "%d%%", node->back_prob); else snprintf(t, n, "--"); break;
        default:            snprintf(t, n, "Del"); break;
    }
}

// The info lines under the tall roll (ADR-042 decision 26): the selected note and its step's values, the tool and its scope, the type,
// the step and the run state, then the type's own line. The value encoder A picked for encoder B is drawn filled.
static void seq_info(u8g2_t *g, const gui_style_t *st, gui_rect_t lines, int count, int only, const synth_ui_t *ui, const seq_t *q,
                     int cursor, int voice) {
    const seq_step_t *cs = &q->step[cursor];
    const int row_h = gui_row_h(g, st);
    char v[5][8];
    if (cs->note[voice]) seq_note_name(cs->note[voice], v[0], sizeof v[0]); else snprintf(v[0], sizeof v[0], "---");
    snprintf(v[1], sizeof v[1], "L%d", cs->len);
    snprintf(v[2], sizeof v[2], "V%d", cs->vel);
    snprintf(v[3], sizeof v[3], "%d%%", cs->prob);
    snprintf(v[4], sizeof v[4], "x%d", cs->ratchet);
    for (int l = 0; l < count; l++) {
        const int which = only >= 0 ? only : l;
        const gui_rect_t line = gui_rect(lines.x, lines.y + l * (row_h + st->gap), lines.w, row_h);
        if (which == 0) {
            for (int i = 0; i < 5; i++) {
                const gui_rect_t c = gui_grid_cell(line, 5, 1, i, 0);
                const bool sel = ui->row == SEQ_ROW_NOTE + i;
                if (sel) { u8g2_DrawBox(g, c.x, c.y, c.w, c.h); u8g2_SetDrawColor(g, 0); }
                gui_draw_text_centered(g, c, v[i]);
                u8g2_SetDrawColor(g, 1);
            }
        } else if (which == 1) {
            char tool[20], scope[12];                                // "Tool RndProb" | "On Page": each read from its left
            snprintf(tool, sizeof tool, "Tool %s", seq_tool_name(ui->seq_tool));
            snprintf(scope, sizeof scope, "On %s", seq_scope_name(ui->seq_scope));
            const int split = line.w * 9 / 16;
            gui_draw_field(g, st, gui_rect(line.x, line.y, split - st->gap, line.h), tool, NULL, ui->row == SEQ_ROW_TOOL);
            gui_draw_field(g, st, gui_rect(line.x + split, line.y, line.w - split, line.h), scope, NULL, ui->row == SEQ_ROW_SCOPE);
        } else if (which == 3) {                                // the type's own: each as wide as its text, what is left shared out
            const int n = seq_own_rows(q->how.mode);
            char t[12];
            int room = line.w, x = line.x;
            for (int i = 0; i < n; i++) { seq_own_text(ui, q, i, t, sizeof t); room -= u8g2_GetStrWidth(g, t); }
            for (int i = 0; i < n; i++) {
                seq_own_text(ui, q, i, t, sizeof t);
                const int w = u8g2_GetStrWidth(g, t) + room / n + (i < room % n ? 1 : 0);
                const gui_rect_t c = gui_rect(x, line.y, w, line.h);
                if (ui->row == SEQ_ROW_OWN + i) { u8g2_DrawBox(g, c.x, c.y, c.w, c.h); u8g2_SetDrawColor(g, 0); }
                gui_draw_text_centered(g, c, t);
                u8g2_SetDrawColor(g, 1);
                x += w;
            }
        } else {                                                // the cog (SEQ SETUP), the type, then the step and the run state
            char mode[12];
            seq_param_format(q, SQP_MODE, mode, sizeof mode);
            const int cog_w = 11, mode_w = u8g2_GetStrWidth(g, mode) + 6;
            const gui_rect_t cog = gui_rect(line.x, line.y, cog_w, line.h);
            ui_cog_draw(g, cog, ui->row == SEQ_ROW_COG);
            gui_draw_field(g, st, gui_rect(line.x + cog_w + st->gap, line.y, mode_w, line.h), mode, NULL, ui->row == SEQ_ROW_MODE);
            const int sx = line.x + cog_w + mode_w + 2 * st->gap;
            const gui_rect_t rest = gui_rect(sx, line.y, gui_right(line) - sx, line.h);
            char step[24];
            snprintf(step, sizeof step, "%02d/%02d", cursor + 1, q->steps);
            gui_draw_field(g, st, rest, step, NULL, false);
            if (q->running && ui->run_anim != GUI_ANIM_INVALID) gui_anim_draw_right(g, st, ui->run_anim, rest);
            else gui_draw_sprite_right(g, st, q->running ? &spr_play : &spr_stop, rest);
            const char *state = ui->seq_erase ? "Erase" : ui->seq_audio ? "Audio" : ui->seq_rec ? "Rec" : NULL;
            if (state) gui_draw_text_right(g, st, gui_rect(rest.x, rest.y, rest.w - spr_play.w - 2, rest.h), state);
        }
    }
}

// A hit, a square or a node: its note (a chord: the first; none: --), filled while it plays, a second line around the selected one.
static void seq_cell(u8g2_t *g, gui_rect_t r, const seq_step_t *sp, bool plays, bool selected) {
    char t[8];
    int note = 0;
    for (int k = 0; k < SEQ_CHORD && !note; k++) note = sp->note[k];
    u8g2_SetDrawColor(g, 0); u8g2_DrawBox(g, r.x, r.y, r.w, r.h); u8g2_SetDrawColor(g, 1);
    if (plays) u8g2_DrawBox(g, r.x, r.y, r.w, r.h); else u8g2_DrawFrame(g, r.x, r.y, r.w, r.h);
    if (plays) u8g2_SetDrawColor(g, 0);
    seq_note_name(note, t, sizeof t);
    if (note && u8g2_GetStrWidth(g, t) > r.w) t[strlen(t) - 1] = 0;                                 // (too wide: without its octave)
    if (u8g2_GetStrWidth(g, t) <= r.w && r.h >= 7) gui_draw_text_centered(g, r, t);
    else if (note && r.w > 4 && r.h > 4) u8g2_DrawBox(g, r.x + 2, r.y + 2, r.w - 4, r.h - 4);       // (no room for its name)
    u8g2_SetDrawColor(g, 1);
    if (selected) u8g2_DrawFrame(g, r.x - 1, r.y - 1, r.w + 2, r.h + 2);
}

// Euclid: the pulse, eight steps a row, its notes on the hits, a dot on the others. Snake, Chess: the board, the notes on its squares; on a fixed path each
// square's place in it.
static void draw_seq_board(u8g2_t *g, gui_rect_t box, const synth_ui_t *ui, const seq_t *q, int cursor) {
    uint8_t col[SEQ_MAX_STEPS], row[SEQ_MAX_STEPS];
    int cols, rows, count = 0;
    seq_places(q, col, row, &cols, &rows);
    const seq_mode_t *const h = &q->how;
    const bool euclid = h->mode == SEQ_MODE_EUCLID;
    const bool fixed = h->mode == SEQ_MODE_CHESS ? h->order == SEQ_ORDER_TOUR && h->piece != SEQ_PIECE_RANDOM : h->mode == SEQ_MODE_SNAKE && h->way == SEQ_WAY_ZIGZAG;
    const uint8_t *const tour = seq_tour(h->mode, h->piece, &count);
    const int cw = box.w / cols, ch = box.h / rows < 17 ? box.h / rows : 17;
    const int x0 = box.x + (box.w - cols * cw) / 2, y0 = box.y + (box.h - rows * ch) / 2;
    ui_ink(g, UC_DIM);
    for (int i = 0; euclid && i < h->euclid.len; i++) u8g2_DrawPixel(g, x0 + i % cols * cw + cw / 2, y0 + i / cols * ch + ch / 2);
    ui_ink(g, UC_TEXT);
    for (int pass = 0; pass < 2; pass++) for (int k = 0; k < q->steps; k++) {        // (the selected one last, over the others)
        if ((k == cursor) != (pass == 1)) continue;
        const gui_rect_t r = gui_rect(x0 + col[k] * cw + 1, y0 + row[k] * ch + 1, cw - 2, ch - 2);
        int place = 0;
        for (int i = 0, n = 0; fixed && i < count; i++) if (tour[i] < q->steps) { n++; if (tour[i] == k) place = n; }
        const int w = place ? r.w - 12 : r.w;
        seq_cell(g, gui_rect(r.x, r.y, w, r.h), &q->step[k], q->running && q->pos == k, k == cursor);
        if (!place) continue;
        char t[8];
        snprintf(t, sizeof t, "%d", place);
        ui_ink(g, UC_DIM);
        gui_draw_text_centered(g, gui_rect(r.x + w + 1, r.y, 11, r.h), t);
        ui_ink(g, UC_TEXT);
    }
}

// The Tree, its root at the left: a wire that is always taken bright, the others dim, the one into the selected node bright too. A node that goes back to
// another has a mark at its right; with the selected node, the one it goes back to is framed with dots.
static void draw_seq_tree(u8g2_t *g, gui_rect_t box, const synth_ui_t *ui, const seq_t *q, int cursor) {
    uint8_t col[SEQ_MAX_STEPS], row[SEQ_MAX_STEPS];
    int cols, rows;
    seq_places(q, col, row, &cols, &rows);
    const int cw = box.w / cols < 30 ? box.w / cols : 30, gap = cw >= 22 ? 8 : 4;
    int bh = 2 * box.h / (rows + 1) - 2;
    if (bh > 9) bh = 9;
    if (bh < 3) bh = 3;
    gui_rect_t r[SEQ_NODES];
    for (int k = 0; k < q->steps; k++) r[k] = gui_rect(box.x + col[k] * cw + 1, box.y + (row[k] + 1) * box.h / (rows + 1) - bh / 2, cw - gap, bh);
    for (int k = 1; k < q->steps; k++) {
        const gui_rect_t a = r[q->how.node[k].from], b = r[k];
        ui_ink(g, q->step[k].prob >= 100 || k == cursor ? UC_TEXT : UC_DIM);
        u8g2_DrawLine(g, gui_right(a), a.y + bh / 2, b.x - 1, b.y + bh / 2);
    }
    ui_ink(g, UC_TEXT);
    for (int pass = 0; pass < 2; pass++) for (int k = 0; k < q->steps; k++) {
        if ((k == cursor) != (pass == 1)) continue;
        seq_cell(g, r[k], &q->step[k], q->running && (q->nodes >> k & 1), k == cursor);
        if (!q->how.node[k].back) continue;
        const int x = gui_right(r[k]) + 1, y = r[k].y + bh / 2;
        u8g2_DrawPixel(g, x, y); u8g2_DrawVLine(g, x + 1, y - 1, 3);
        if (k != cursor) continue;
        const gui_rect_t t = r[q->how.node[k].back - 1];
        for (int x2 = t.x - 2; x2 < gui_right(t) + 2; x2 += 2) { u8g2_DrawPixel(g, x2, t.y - 2); u8g2_DrawPixel(g, x2, gui_bottom(t) + 1); }
    }
}

// The page of every type but Poly: its picture, then the info lines with one more, the type's own.
static void draw_seq_type(u8g2_t *g, const gui_style_t *st, gui_rect_t area, const synth_ui_t *ui, const seq_t *q) {
    const int row_h = gui_row_h(g, st), cursor = ui->cursor < q->steps ? ui->cursor : q->steps - 1;
    const bool tall = area.h >= 40 + 4 * (row_h + st->gap);          // (a lower screen: one info line, the one encoder A is on)
    const int count = tall ? 4 : 1, lines_h = count * row_h + (count - 1) * st->gap;
    const gui_rect_t box = gui_rect(area.x + 1, area.y + 1, area.w - 2, area.h - lines_h - st->gap - 2);
    if (q->how.mode == SEQ_MODE_TREE) draw_seq_tree(g, box, ui, q, cursor); else draw_seq_board(g, box, ui, q, cursor);
    const int own = ui->row >= SEQ_ROW_OWN ? 3 : ui->row >= SEQ_ROW_COG ? 2 : ui->row >= SEQ_ROW_TOOL ? 1 : 0;
    seq_info(g, st, gui_rect(area.x, gui_bottom(area) - lines_h, area.w, lines_h), count, tall ? -1 : own, ui, q, cursor, seq_slot_voice(q, cursor, ui->seq_voice));
}

static void draw_seq(u8g2_t *g, const gui_style_t *st, gui_rect_t area, const synth_ui_t *ui, const seq_t *q) {
    if (q->how.mode != SEQ_MODE_LIST) { draw_seq_type(g, st, area, ui, q); return; }
    const int row_h = gui_row_h(g, st);
    const int tall_pitch = 3;                                        // decision 28: 3 px a semitone, notes as boxes
    const int tall_h = SEQ_ROLL_NOTES * tall_pitch + 2 * (1 + st->roll_pad) + 2 * st->gap + st->strip_h + 3 * row_h + 2 * st->gap;
    const bool tall = area.h >= tall_h;                              // (a lower screen: thin bars and one info line)
    const int pitch = tall ? tall_pitch : st->roll_pitch_px;
    const int bar_h = tall ? tall_pitch : st->roll_bar_h;
    const int cursor = ui->cursor < q->steps ? ui->cursor : q->steps - 1;
    int first, low;                                                  // the page and the pitches shown: the cursor's, or the playhead's
    synth_ui_seq_view(ui, q, &first, &low);
    const int cols = q->steps < SEQ_PAGE ? q->steps : SEQ_PAGE;
    const int shown = q->steps - first < cols ? q->steps - first : cols;
    int voice;
    const int sel_pitch = seq_sel_pitch(ui, q, cursor, &voice);
    int cell = area.w / cols;
    int roll_h = SEQ_ROLL_NOTES * pitch + 2 * (1 + st->roll_pad);    // frame + padding + notes
    gui_rect_t roll = gui_center_box(gui_rect(area.x, area.y, area.w, roll_h), cell * cols, roll_h);
    roll.y = area.y;
    u8g2_DrawFrame(g, roll.x, roll.y, roll.w, roll.h);
    gui_rect_t inner = gui_inset(roll, 1);

    // the notes; the selected one (or the empty slot) last, over the others
    int sel_x = -1, sel_y = 0, sel_w = 0;
    bool sel_empty = false;
    const bool cursor_shown = cursor >= first && cursor < first + shown;
    for (int i = 0; i < shown; i++) {
        const seq_step_t *sp = &q->step[first + i];
        int x = inner.x + i * cell;
        if (i % st->roll_beat == 0 && i > 0)
            for (int y = inner.y; y < gui_bottom(inner); y += 3) u8g2_DrawPixel(g, x, y);
        int w = sp->len * cell - 2;
        if (x + 1 + w > gui_right(roll) - 1) w = gui_right(roll) - 1 - (x + 1);
        for (int k = 0; k < SEQ_CHORD; k++) {
            const int n = sp->note[k];
            if (!n) continue;
            if (n < low || n >= low + SEQ_ROLL_NOTES) {
                u8g2_DrawPixel(g, x + cell / 2, n < low ? gui_bottom(inner) - 1 : inner.y);
                continue;
            }
            const int y = inner.y + st->roll_pad + (low + SEQ_ROLL_NOTES - 1 - n) * pitch;
            if (cursor_shown && first + i == cursor && k == voice) { sel_x = x + 1; sel_y = y; sel_w = w; continue; }
            if (tall) { roll_note(g, x + 1, y, w, bar_h, sp); continue; }
            if (sp->prob >= 100) u8g2_DrawBox(g, x + 1, y, w, bar_h);
            else for (int px = 0; px < w; px += 2) u8g2_DrawVLine(g, x + 1 + px, y, bar_h);
            if (sp->ratchet > 1) {
                u8g2_SetDrawColor(g, 0);
                for (int h = 1; h < sp->ratchet; h++) u8g2_DrawVLine(g, x + 1 + h * (cell - 2) / sp->ratchet, y, bar_h);
                u8g2_SetDrawColor(g, 1);
            }
        }
    }
    if (cursor_shown && sel_x < 0 && sel_pitch >= low && sel_pitch < low + SEQ_ROLL_NOTES) {     // the empty slot: one step long
        sel_x = inner.x + (cursor - first) * cell + 1;
        sel_y = inner.y + st->roll_pad + (low + SEQ_ROLL_NOTES - 1 - sel_pitch) * pitch;
        sel_w = cell - 2;
        sel_empty = true;
    }
    if (sel_x >= 0) {
        const int w = sel_w + 2, h = bar_h + 2, x = sel_x - 1, y = sel_y - 1;
        if (sel_empty) {
            u8g2_SetDrawColor(g, 0); u8g2_DrawBox(g, x, y, w, h); u8g2_SetDrawColor(g, 1);
            u8g2_DrawFrame(g, x, y, w, h);
        } else if (tall) roll_note(g, x, y, w, h, &q->step[cursor]);
        else { u8g2_DrawBox(g, sel_x, sel_y, sel_w, bar_h); u8g2_DrawFrame(g, x, y, w, h); }
    }

    // playhead strip right under the roll, same column geometry
    gui_rect_t strip = gui_below(roll, st->gap, st->strip_h);
    if (q->running && q->pos >= first && q->pos < first + shown) u8g2_DrawBox(g, inner.x + (q->pos - first) * cell + 1, strip.y, cell - 2, strip.h);
    else if (q->running && q->pos >= 0) u8g2_DrawBox(g, q->pos < first ? inner.x : gui_right(inner) - 2, strip.y, 2, strip.h);   // on another page: that side

    // the info lines; a lower screen: the one encoder A is on
    const int count = tall ? 3 : 1;
    gui_rect_t lines = gui_below(strip, st->gap, count * row_h + (count - 1) * st->gap);
    lines.x = area.x; lines.w = area.w;
    seq_info(g, st, lines, count, tall ? -1 : ui->row >= SEQ_ROW_COG ? 2 : ui->row >= SEQ_ROW_TOOL ? 1 : 0, ui, q, cursor, voice);
}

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
    snprintf(buf, sizeof buf, "%d %s", q->steps, q->how.mode == SEQ_MODE_EUCLID ? "hits" : q->how.mode == SEQ_MODE_TREE ? "nodes" : "steps");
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
    if (r.selector) { snprintf(val, (size_t)n, "%d/4", (ui->fm_pt & 3) + 1); return "Pt"; }
    if (r.cfg >= 0) { synth_config_format(&rack->cfg, (cfg_param_id_t)r.cfg, val, (size_t)n); return synth_config_label((cfg_param_id_t)r.cfg); }
    dx7_value_format(&rack->cfg.fm, r.op, r.v, val, (size_t)n);
    if (pg->graph == GRAPH_FM_ENV) return r.v >= DXV_EG_T1 ? "Time" : "Lvl";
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
    } else if (ms && (pg->params[i] == PRM_TGT || pg->params[i] == PRM_TPRM)) {
        const int ti = ms->tgt_id ? rack_find(rack, ms->tgt_id) : RACK_NONE;
        if (pg->params[i] == PRM_TGT) {
            label = "Tgt";
            if (ti == RACK_NONE) snprintf(val, (size_t)n, "--"); else rack_slot_name(rack, ti, val, n);
        } else {
            label = "Prm";
            if (ti == RACK_NONE) snprintf(val, (size_t)n, "--");
            else snprintf(val, (size_t)n, "%s", rack_param_name((module_type_t)rack->slot[ti].type, ms->tgt_param));
        }
    } else if (ms) {
        label = rack_slot_mparam_label(ms, pg->params[i]);
        rack_mparam_format(ms, pg->params[i], val, n);
        if (pg->params[i] == rack_depth_index((module_type_t)ms->type)) rack_depth_format(rack, pg->slot, val, n);
        if (ms->type == MOD_SAMPLER && pg->params[i] == MP_SM_FILE) file_label((int)ms->v[MP_SM_FILE] - 1, val, n);
    } else if (graph_is_fm(pg->graph)) {
        label = fm_row_text(ui, rack, pg, row, val, n);
    } else if (pg->graph == GRAPH_SEQ_PAT) {
        label = seq_pat_row_text(ui, seq, row, val, n);
    } else if (pg->graph == GRAPH_SEQ_CFG) {
        label = seq_param_label((seq_param_id_t)pg->params[i]);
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
            snprintf(cell[k].label, sizeof cell[k].label, "%s", name[k]);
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
        case TAB_SOUND: case TAB_GENERAL: case TAB_SAMPLES: case TAB_FM_ALGO: case TAB_FM_OP: case TAB_FM_ENV: return UC_SRC;
        case TAB_KEYS: case TAB_KEYBOARD: case TAB_MODS: case TAB_MACROS: case TAB_GMACROS: case TAB_JOY:                                      return UC_MOD;
        case TAB_CURVES:                                                                                   return UC_SHP;
        case TAB_LEDS:                                                                                     return UC_FX;
        case TAB_PRESET:                                                                                   return UC_OUT;
        default:                                                                                           return UC_UTL;
    }
}

void synth_ui_draw(const synth_ui_t *ui, const synth_params_t *p, const seq_t *seq, const rack_t *rack, u8g2_t *g) {
    gui_style_t style;
    const int content_h = u8g2_GetDisplayHeight(g) - (ui_legend_shown(ui, rack, false) ? ui_legend_h(g) : 0);   // the knob legend's zone: the app draws it
    gui_style_init(&style, u8g2_GetDisplayWidth(g), content_h);
    const gui_style_t *st = &style;
    page_t pg;
    char val[24];

    ui_clear(g);
    gui_begin(g, st);
    uw_frame_begin(ui->now_ms);                                       // (the sliding texts' clock)

    gui_rect_t screen = gui_inset(gui_rect(0, 0, u8g2_GetDisplayWidth(g), content_h), st->margin);
    int row_h = gui_row_h(g, st);
    if (ui->in_rack) {                                                     // a screen with no top bar (the RACK tab): the battery and the marks in the corner
        const screen_def_t *s = screen_shown(ui, rack, tab_kind(rack, ui->menu_tab));
        if (s->no_header) {
            const ui_ctx_t ctx = {(synth_ui_t *)ui, (rack_t *)rack, 0, (synth_params_t *)p, (seq_t *)seq};   // drawing only reads
            ui_accent_set(tab_accent(tab_kind(rack, ui->menu_tab)));
            screen_draw(s, g, st, &ctx, screen);
            ui_marks_draw(g, ui);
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
    ui_accent_set(ui->in_rack ? tab_accent(tab_kind(rack, ui->menu_tab)) : UC_UTL);
    ui_ink(g, ui_accent());                                             // (the rule under the header in the screen's colour)
    u8g2_DrawHLine(g, bar.x, gui_bottom(bar) - 1, bar.w);
    ui_ink(g, UC_TEXT);
    if (ui->row == 0 && !ui->view_sel) { u8g2_DrawBox(g, header.x, header.y, header.w, header.h); u8g2_SetDrawColor(g, 0); }
    const int badge = ui_view_badge(g, header.x, header.y, header.h, view, ui->row == 0 && ui->view_sel);
    int first;
    const int n_pages = synth_ui_view_pages(ui, rack, view, &first);
    int x = header.x + badge + 2;
    const bool ring = ui->in_rack || !ui_page_off_ring(ui, ui->page);      // (SEQ SETUP: behind a cog, no place in the ring)
    // (the RACK view: no number, no arrows; the map is its main screen, SOUND its settings behind the cog: the user, 2026-12-06)
    const bool paged = n_pages > 1 && ring && view != VIEW_RACK;
    if (paged) {
        char n[24];
        snprintf(n, sizeof n, "%d/%d", (ui->in_rack ? ui->menu_tab : ui->page) - first + 1, n_pages);
        u8g2_DrawStr(g, x, gui_text_center(g, header, n).y, n);
        x += u8g2_GetStrWidth(g, n) + 2;
    }
    const int used = ui_header_marks(g, header.x + header.w, header.y, header.h, ui);   // the battery, the modifier held
    const gui_rect_t room = gui_rect(x, header.y, header.x + header.w - used - x, header.h);
    ui_header_title(g, room, title, paged);
    u8g2_SetDrawColor(g, 1);

    if (ui->in_rack) {                           // every tab of the menu is a declarative screen (ui_screen.h)
        const ui_ctx_t ctx = {(synth_ui_t *)ui, (rack_t *)rack, 0, (synth_params_t *)p, (seq_t *)seq};   // drawing only reads
        screen_draw(screen_shown(ui, rack, tab_kind(rack, ui->menu_tab)), g, st, &ctx, screen);
        return;
    }
    if (pg.graph == GRAPH_SEQ) {
        draw_seq(g, st, screen, ui, seq);
        return;
    }

    // SEQ SETUP, PATTERNS: the rows on the left, the picture on the right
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
        case GRAPH_AMP_ENV: draw_env(g, box, &p->amp_env); break;
        case GRAPH_STR_OSC: {
            static const int wave[STRW_COUNT] = {WAVE_SAW_UP, WAVE_PULSE, WAVE_TRIANGLE};
            draw_wave(g, box, wave[p->str.wave < STRW_COUNT ? p->str.wave : 0], p->str.pw, st->wave_cycles);
        } break;
        case GRAPH_STR_LP:
            if (p->str.lp_on) draw_filter(g, box, FILT_LP, p->str.lp_cut, 0.7f);
            else gui_draw_text_centered(g, gui_rect(box.x, box.y + box.h / 2 - 4, box.w, 9), "off");
            break;
        case GRAPH_STR_FILTER: draw_filter(g, box, p->str.ftype, p->str.fcut, p->str.fres); break;
        case GRAPH_INPUT:   draw_input_meter(g, box); break;
        case GRAPH_SEQ_CFG: draw_seq_cfg(g, st, box, seq); break;
        case GRAPH_SEQ_PAT: draw_seq_pat(g, st, box, ui, seq); break;
        case GRAPH_FM:      draw_algo(g, box, &rack->cfg.fm, -1); break;                                   // the operator tree
        case GRAPH_FM_OP:   draw_algo(g, box, &rack->cfg.fm, pg->def - GP_FM_OP_BASE); break;               // ... with this operator marked
        case GRAPH_FM_ENV:  draw_eg_editor(g, box, &rack->cfg.fm.op[pg->def - GP_FM_ENV_BASE], ui->fm_pt & 3); break;
        default: break;
    }
}
