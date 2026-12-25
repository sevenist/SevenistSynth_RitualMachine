// The SEQUENCER page's pictures (ADR-042, ADR-057, ADR-060, ADR-061): Poly's roll and its lanes, Euclid's ring and color, the snake's path, the
// bounce's box, the tree as an outline, the strip under them and what opens over them. On a colour screen each type has its colour; in one colour
// the same shapes say the same (core/ui_theme.h: ui_ink and ui_fill do nothing there).
#include "core/ui_widgets.h"
#include "core/ui_theme.h"
#include "core/ui_screen.h"
#include "core/ui_internal.h"
#include "core/sprites.h"
#include "core/ui_sprites_gen.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---------------- colour ---------------- */

ui_colour_t seq_accent(const seq_t *q) {
    static const ui_colour_t of[SEQ_MODES] = {UC_SRC, UC_MOD, UC_FX, UC_SHP, UC_OUT, UC_R2};
    return of[q->how.mode < SEQ_MODES ? q->how.mode : 0];
}

// A box in a colour (one colour: lit), the ink put back.
static void cbox(u8g2_t *g, int x, int y, int w, int h, ui_colour_t c) {
    if (w <= 0 || h <= 0) return;
    ui_ink(g, c);
    u8g2_DrawBox(g, x, y, w, h);
    ui_ink(g, UC_TEXT);
}
static void cframe(u8g2_t *g, int x, int y, int w, int h, ui_colour_t c) {
    if (w <= 0 || h <= 0) return;
    ui_ink(g, c);
    u8g2_DrawFrame(g, x, y, w, h);
    ui_ink(g, UC_TEXT);
}
static void cline(u8g2_t *g, int x0, int y0, int x1, int y1, ui_colour_t c) {
    ui_ink(g, c);
    u8g2_DrawLine(g, x0, y0, x1, y1);
    ui_ink(g, UC_TEXT);
}
// A text in the middle of a box, in a colour; `dark`: in the background's, over a box filled with that colour (the ink has to be it: a glyph's
// own background is drawn too).
static void ctext(u8g2_t *g, gui_rect_t r, const char *s, ui_colour_t c, bool dark) {
    ui_ink(g, c);
    if (dark) u8g2_SetDrawColor(g, 0);
    gui_draw_text_centered(g, r, s);
    u8g2_SetDrawColor(g, 1);
    ui_ink(g, UC_TEXT);
}
// The first note of a step, 0: a rest.
static int step_note(const seq_step_t *sp) {
    for (int k = 0; k < SEQ_CHORD; k++) if (sp->note[k]) return sp->note[k];
    return 0;
}
// The step's name in at most `w` pixels: its first note (without its octave when that is too wide), and a + when it holds another one too.
static void step_fit(u8g2_t *g, const seq_t *q, const seq_step_t *sp, int w, char *t, int n) {
    const int note = step_note(sp);
    if (!note) { snprintf(t, (size_t)n, "--"); return; }
    seq_note_label(q, note, t, n);
    bool chord = false;
    for (int k = 0; k < SEQ_CHORD; k++) chord |= sp->note[k] && sp->note[k] != note;     // (the same note twice sounds once)
    if (u8g2_GetStrWidth(g, t) + (chord ? u8g2_GetStrWidth(g, "+") : 0) > w && t[0]) t[strlen(t) - 1] = 0;
    if (chord && (int)strlen(t) + 1 < n) strcat(t, "+");
}

// The lowest note the roll shows: the octave of the lowest note of the page, moved up when the note in focus would be above the window.
static int seq_roll_low(const seq_t *q, int first, int shown, int focus) {
    if (q->samples) return SEQ_NOTE_MIN;                             // (the sample sequencer: its 7 samples, from the bottom)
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
// least); the top and bottom lines dotted when it may not play (Prob, a condition); a pixel of its inside inverted where each ratchet hit after
// the first starts. The selected note is drawn 1 px larger on every side, over what is under it.
static void roll_note(u8g2_t *g, int x, int y, int w, int h, const seq_step_t *sp) {
    if (w < 3) w = 3;
    u8g2_SetDrawColor(g, 0);
    u8g2_DrawBox(g, x, y, w, h);
    u8g2_SetDrawColor(g, 1);
    u8g2_DrawVLine(g, x, y, h);
    u8g2_DrawVLine(g, x + w - 1, y, h);
    for (int px = x + 1; px < x + w - 1; px++)
        if ((sp->prob >= 100 && !sp->every) || (px - x) % 2 == 0) { u8g2_DrawPixel(g, px, y); u8g2_DrawPixel(g, px, y + h - 1); }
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

// A note of the roll in colour: its whole length dim, bright from the left as far as its velocity; a dotted edge when it may not play (Prob, a
// condition); a line cut where each ratchet hit after the first starts.
static void colour_note(u8g2_t *g, int x, int y, int w, int h, const seq_step_t *sp, ui_colour_t acc) {
    if (w < 3) w = 3;
    int fill = (sp->vel * w + 63) / 127;
    if (fill < 1) fill = 1;
    if (fill > w) fill = w;
    cbox(g, x, y, w, h, ui_dim(acc));
    cbox(g, x, y, fill, h, acc);
    if (sp->prob < 100 || sp->every) {
        u8g2_SetDrawColor(g, 0);
        for (int px = 1; px < w; px += 2) { u8g2_DrawPixel(g, x + px, y); u8g2_DrawPixel(g, x + px, y + h - 1); }
        u8g2_SetDrawColor(g, 1);
    }
    u8g2_SetDrawColor(g, 0);
    for (int k = 1; k < sp->ratchet; k++) u8g2_DrawVLine(g, x + k * w / sp->ratchet, y, h);
    u8g2_SetDrawColor(g, 1);
}

/* ---------------- the colour screen's header and strip (ADR-061's pictures) ---------------- */

// Text and icons over a panel: only their own pixels, not their cell. Returns what to put back.
static uint8_t over_panel(u8g2_t *g) {
    const uint8_t was = (uint8_t)((g->font_decode.is_transparent ? 1 : 0) | (g->bitmap_transparency ? 2 : 0));
    u8g2_SetFontMode(g, 1);
    u8g2_SetBitmapMode(g, 1);
    return was;
}
static void over_panel_end(u8g2_t *g, uint8_t was) {
    u8g2_SetFontMode(g, was & 1);
    u8g2_SetBitmapMode(g, was >> 1);
}
uint8_t seq_header_begin(u8g2_t *g, gui_rect_t header) {
    ui_fill(g, header.x, header.y, header.w, header.h, UC_PANEL);
    return over_panel(g);
}
void seq_header_badge(u8g2_t *g, gui_rect_t header, int badge_w, view_t v, ui_colour_t acc) {
    cbox(g, header.x, header.y, badge_w, header.h, acc);
    ctext(g, gui_rect(header.x, header.y, badge_w, header.h), synth_ui_view_abbr(v), acc, true);
}
void seq_header_end(u8g2_t *g, uint8_t was) { over_panel_end(g, was); }

// The strip under the picture (ADR-060): the type, the step and the run state; then the selected note and its step's values, to read. A lower
// screen has one line: the first while the focus is on the header (where the type's settings are: its cog, ADR-063).
static void seq_info(u8g2_t *g, const gui_style_t *st, gui_rect_t lines, int count, const synth_ui_t *ui, const seq_t *q, int cursor) {
    static const ui_colour_t value_colour[SQF_RATCHET - SQF_NOTE + 1] = {UC_TEXT, UC_R1, UC_R2, UC_R3, UC_DIM};
    const int row_h = gui_row_h(g, st);
    const bool colour = ui_colour(g);
    uint8_t was = 0;
    if (colour) {                                                     // a panel the screen's width, under a rule in the type's colour
        const int width = u8g2_GetDisplayWidth(g);
        cline(g, 0, lines.y - 1, width - 1, lines.y - 1, ui_dim(seq_accent(q)));
        ui_fill(g, 0, lines.y, width, lines.h + 1, UC_PANEL);
        was = over_panel(g);
    }
    for (int l = 0; l < count; l++) {
        const int which = count > 1 ? l : ui->row == 0 || ui->cog_sel ? 0 : 1;
        const gui_rect_t line = gui_rect(lines.x, lines.y + l * (row_h + st->gap), lines.w, row_h);
        if (which == 0) {
            char mode[12];
            seq_param_format(q, SQP_MODE, mode, sizeof mode);
            const int mode_w = u8g2_GetStrWidth(g, mode) + 6;
            ui_ink(g, seq_accent(q));                                  // (the type's name in its colour)
            gui_draw_field(g, st, gui_rect(line.x, line.y, mode_w, line.h), mode, NULL, false);
            ui_ink(g, UC_TEXT);
            const int sx = line.x + mode_w + st->gap;
            const gui_rect_t rest = gui_rect(sx, line.y, gui_right(line) - sx, line.h);
            char step[24];
            snprintf(step, sizeof step, "%02d/%02d", cursor + 1, q->steps);
            gui_draw_field(g, st, rest, step, NULL, false);
            ui_ink(g, q->running ? UC_SRC : UC_DIM);
            if (q->running && ui->run_anim != GUI_ANIM_INVALID) gui_anim_draw_right(g, st, ui->run_anim, rest);
            else gui_draw_sprite_right(g, st, q->running ? &spr_play : &spr_stop, rest);
            const char *state = q->samples ? (ui->pseq_rec ? "Rec" : NULL) : ui->seq_erase ? "Erase" : ui->seq_audio ? "Audio" : ui->seq_rec ? "Rec" : NULL;
            ui_ink(g, UC_OUT);
            if (state) gui_draw_text_right(g, st, gui_rect(rest.x, rest.y, rest.w - spr_play.w - 2, rest.h), state);
            ui_ink(g, UC_TEXT);
        } else if (q->how.mode == SEQ_MODE_CLASSIC) {
            const seq_step_t *sp = &q->step[cursor];
            if (ui->seq_rec && !q->running) {                            // step entry: what the stick does
                ctext(g, line, "^ Tie   v Rest", UC_OUT, false);
                continue;
            }
            char v[12], p[8];
            seq_field_text(ui, q, SQF_NOTE, v, sizeof v);
            snprintf(p, sizeof p, "%d%%", sp->prob);
            const char *cell[4] = {v, sp->flags & SEQ_ACCENT ? "Acc" : "-", !(sp->flags & SEQ_SLIDE) ? "-" : ui->seq_poly ? "Tie" : "Sld", p};
            static const ui_colour_t colour_of[4] = {UC_TEXT, UC_R1, UC_R2, UC_DIM};
            for (int i = 0; i < 4; i++) ctext(g, gui_grid_cell(line, 4, 1, i, 0), cell[i], colour_of[i], false);
        } else {
            char v[12];
            for (int i = SQF_NOTE; i <= SQF_RATCHET; i++) {
                char t[16];
                seq_field_text(ui, q, i, v, sizeof v);
                snprintf(t, sizeof t, "%s%s", i == SQF_LEN && !q->step[cursor].gate ? "L" : i == SQF_VEL ? "V" : "", v);
                ctext(g, gui_grid_cell(line, 5, 1, i, 0), t, value_colour[i - SQF_NOTE], false);
            }
        }
    }
    if (colour) over_panel_end(g, was);
}

// What is open over the picture: the step's menu and the tools as a box of lines, the step's page over the whole area.
static void seq_open_draw(u8g2_t *g, const gui_style_t *st, gui_rect_t area, const synth_ui_t *ui, const seq_t *q, int cursor) {
    if (ui->seq_open == SEQ_WALK) return;
    static const char *const what[SEQ_MODES] = {"Step", "Note", "Square", "Wall", "Node", "Step"};
    const int row_h = gui_row_h(g, st);
    if (!ui->menu_list && (ui->seq_open == SEQ_MENU || ui->seq_open == SEQ_TOOLS)) {   // the step's menu, Tools: a pie (ADR-071)
        const bool tools = ui->seq_open == SEQ_TOOLS;
        uint8_t slot[PIE_SLOTS];
        if (tools) seq_tools_pie(ui->pie_more, slot); else seq_menu_pie(q, ui->pie_more, slot);
        char label[PIE_SLOTS][PIE_LABEL], title[24];
        for (int i = 0; i < PIE_SLOTS; i++) {
            const int k = slot[i];
            label[i][0] = 0;
            if (k == SQM_NONE) continue;
            if (!tools) snprintf(label[i], PIE_LABEL, "%s", seq_menu_text(ui, q, k));
            else if (k == STP_SCOPE) snprintf(label[i], PIE_LABEL, "On %s", seq_scope_name(ui->seq_scope));
            else snprintf(label[i], PIE_LABEL, "%s", k == STP_MORE ? "More" : k == STP_BACK ? "Back" : seq_tool_name(k));
        }
        if (tools) snprintf(title, sizeof title, "TOOLS"); else snprintf(title, sizeof title, "%s %d", what[q->how.mode], cursor + 1);
        const int focus = label[ui->seq_item % PIE_SLOTS][0] ? ui->seq_item % PIE_SLOTS : 0;
        pie_draw(g, st, area, title, (const char (*)[PIE_LABEL])label, focus, ui->pie_x, ui->pie_y, ui->pie_fx);
        return;
    }
    uint8_t item[SQM_COUNT];
    uint8_t sid[SQP_COUNT];
    const int n = ui->seq_open == SEQ_MENU ? seq_menu_items(q, item) : ui->seq_open == SEQ_TOOLS ? SQT_COUNT + 1 :
                  ui->seq_open == SEQ_SETUP ? seq_setup_ids(q, sid) : ui->seq_open == SEQ_CHORDS ? 3 : seq_fields(q);
    int fit = (area.h - row_h - 6) / row_h;
    if (fit > n) fit = n;
    if (fit < 1) fit = 1;
    const bool edit = ui->seq_open == SEQ_EDIT || ui->seq_open == SEQ_SETUP;       // (over the whole area)
    const int w = edit ? area.w : area.w < 100 ? area.w : 100, h = (fit + 1) * row_h + 5;
    const gui_rect_t box = edit ? area : gui_rect(area.x + (area.w - w) / 2, area.y + (area.h - h) / 2, w, h);
    u8g2_SetDrawColor(g, 0); u8g2_DrawBox(g, box.x, box.y, box.w, box.h); u8g2_SetDrawColor(g, 1);
    u8g2_DrawFrame(g, box.x, box.y, box.w, box.h);
    char title[24];
    if (ui->seq_open == SEQ_TOOLS) snprintf(title, sizeof title, "TOOLS");
    else if (ui->seq_open == SEQ_CHORDS) snprintf(title, sizeof title, "CHORD %d", cursor + 1);
    else if (ui->seq_open == SEQ_SETUP) snprintf(title, sizeof title, "SAMPLES"); else snprintf(title, sizeof title, "%s %d", what[q->how.mode], cursor + 1);
    gui_draw_text_centered(g, gui_rect(box.x, box.y + 1, box.w, row_h), title);
    u8g2_DrawHLine(g, box.x + 2, box.y + row_h + 1, box.w - 4);
    int first = ui->seq_item - fit / 2;
    if (first > n - fit) first = n - fit;
    if (first < 0) first = 0;
    for (int i = 0; i < fit; i++) {
        const int k = first + i;
        const gui_rect_t r = gui_rect(box.x + 2, box.y + row_h + 3 + i * row_h, box.w - 4, row_h);
        char left[24], val[16] = "";
        if (ui->seq_open == SEQ_SETUP) { snprintf(left, sizeof left, "%s", seq_param_label_of(q, (seq_param_id_t)sid[k])); seq_param_format(q, (seq_param_id_t)sid[k], val, sizeof val); }
        else if (edit) snprintf(left, sizeof left, "%s", seq_field_text(ui, q, seq_field_at(q, k), val, sizeof val));
        else if (ui->seq_open == SEQ_MENU) snprintf(left, sizeof left, "%s", seq_menu_text(ui, q, item[k]));
        else if (ui->seq_open == SEQ_CHORDS) {
            static const char *const name[3] = {"Root", "Type", "Inv"};
            static const char *const inv[SEQ_CHORD] = {"Root", "1st", "2nd", "3rd"};
            snprintf(left, sizeof left, "%s", name[k]);
            if (k == 0) seq_note_name(ui->chord_root, val, (int)sizeof val);
            else snprintf(val, sizeof val, "%s", k == 1 ? seq_chord_name(ui->chord_type) : inv[ui->chord_inv % SEQ_CHORD]);
        }
        else if (k == 0) { snprintf(left, sizeof left, "On"); snprintf(val, sizeof val, "< %s >", seq_scope_name(ui->seq_scope)); }
        else snprintf(left, sizeof left, "%s", seq_tool_name(k - 1));
        if (k == ui->seq_item) { u8g2_DrawBox(g, r.x, r.y, r.w, r.h); u8g2_SetDrawColor(g, 0); }
        gui_draw_text_left(g, st, gui_rect(r.x + 2, r.y, r.w - 4, r.h), left);
        if (val[0]) gui_draw_text_right(g, st, gui_rect(r.x + 2, r.y, r.w - 4, r.h), val);
        u8g2_SetDrawColor(g, 1);
    }
}

/* ---------------- Euclid: the ring and the color ---------------- */

// The pulse as a ring, its hits on it; in its middle hits:slots. A hit takes the next note of the color (the strip under the ring) each time it
// plays: the names round the ring are those of the round that plays (stopped: the first). The hand is on the slot that plays.
static void draw_seq_ring(u8g2_t *g, const gui_style_t *st, gui_rect_t box, const seq_t *q, int cursor) {
    const int len = q->how.euclid.len, hits = seq_euclid_hits(&q->how, q->steps), rot = q->how.euclid.rot, n = q->steps;
    const int font_h = u8g2_GetAscent(g), strip_h = font_h + 5;
    const gui_rect_t ring = gui_rect(box.x, box.y, box.w, box.h - strip_h - 1);
    const int cx = ring.x + ring.w / 2, cy = ring.y + ring.h / 2;
    int r = ring.h / 2 - font_h - 2;
    if (r > ring.w / 2 - 22) r = ring.w / 2 - 22;
    if (r < 10) r = 10;
    int rd = 314 * r / 100 / len - 1;                                     // half a slot's room on the ring
    rd = rd > 5 ? 5 : rd < 1 ? 1 : rd;
    const int room = ring.h / 2 - rd - font_h - 1;                        // (a low box: the names above and below stay off their dots)
    if (r > room && room >= 10) r = room;
    const bool playing = q->running && q->pos >= 0;
    const int play = playing && q->nodes < (uint32_t)len ? (int)q->nodes : -1;
    int off = 0;                                                          // which note hit 0 of this round takes
    for (int i = 0; play >= 0 && i < len; i++) {
        const int k = seq_pulse_hit((play - i + len) % len, len, hits, rot);
        if (k >= 0) { off = ((q->pos - k) % n + n) % n; break; }
    }
    ui_ink(g, ui_dim(seq_accent(q)));
    u8g2_DrawCircle(g, cx, cy, r, U8G2_DRAW_ALL);
    ui_ink(g, UC_TEXT);
    const float turn = 6.2831853f / (float)len;
    for (int s = 0; s < len; s++) {
        const float a = turn * (float)s - 1.5707963f;
        const float co = cosf(a), si = sinf(a);
        const int x = cx + (int)lroundf(co * (float)r), y = cy + (int)lroundf(si * (float)r);
        const int k = seq_pulse_hit(s, len, hits, rot);
        if (s == play) cline(g, cx, cy, x, y, UC_R1);
        if (k < 0) {
            if (628 * r / 100 / len >= 5) { u8g2_SetDrawColor(g, 0); u8g2_DrawDisc(g, x, y, 2, U8G2_DRAW_ALL); u8g2_SetDrawColor(g, 1); cbox(g, x - 1, y - 1, 2, 2, UC_DIM); }
            continue;
        }
        const int at = (k + off) % n, note = step_note(&q->step[at]);
        u8g2_SetDrawColor(g, 0); u8g2_DrawDisc(g, x, y, rd + 1, U8G2_DRAW_ALL); u8g2_SetDrawColor(g, 1);
        ui_ink(g, seq_accent(q));
        if (note) u8g2_DrawDisc(g, x, y, rd, U8G2_DRAW_ALL); else u8g2_DrawCircle(g, x, y, rd, U8G2_DRAW_ALL);
        ui_ink(g, UC_CURSOR);
        if (at == cursor) u8g2_DrawCircle(g, x, y, rd + 2, U8G2_DRAW_ALL);
        ui_ink(g, UC_TEXT);
        if (hits > 8 && s != play) continue;                              // (too many names for the ring: the one that plays)
        char t[8];
        step_fit(g, q, &q->step[at], 24, t, sizeof t);
        const int w = u8g2_GetStrWidth(g, t);
        int tx = cx + (int)lroundf(co * (float)(r + rd + 4)) - (co > 0.3f ? 0 : co < -0.3f ? w : w / 2);
        int ty = cy + (int)lroundf(si * (float)(r + rd + 4)) - (si > 0.3f ? 0 : si < -0.3f ? font_h : font_h / 2);
        tx = tx < ring.x ? ring.x : tx + w > gui_right(ring) ? gui_right(ring) - w : tx;
        ty = ty < ring.y ? ring.y : ty + font_h > gui_bottom(ring) ? gui_bottom(ring) - font_h : ty;
        ctext(g, gui_rect(tx, ty, w, font_h), t, at == cursor ? UC_TEXT : UC_DIM, false);
    }
    char t[16];
    snprintf(t, sizeof t, "%d:%d", hits, len);
    const int in = r - rd - 4;
    if (in >= 14) {
        u8g2_SetDrawColor(g, 0); u8g2_DrawDisc(g, cx, cy, in < 18 ? in : 18, U8G2_DRAW_ALL); u8g2_SetDrawColor(g, 1);
        ui_ink(g, ui_dim(seq_accent(q))); u8g2_DrawCircle(g, cx, cy, in < 18 ? in : 18, U8G2_DRAW_ALL); ui_ink(g, UC_TEXT);
    }
    const bool two = in >= 14 || rot;                                     // (a small ring: the rotation only when there is one, short)
    ctext(g, gui_rect(cx - 18, cy - (two ? font_h : font_h / 2), 36, font_h), t, UC_TEXT, false);
    if (two) { snprintf(t, sizeof t, in >= 14 ? "Rot %d" : "r%d", rot); ctext(g, gui_rect(cx - 18, cy + 2, 36, font_h), t, UC_DIM, false); }

    // the color: its notes in their order, the selected one in the window
    int vis = box.w / 21;
    if (vis > n) vis = n;
    if (vis < 1) vis = 1;
    int first = cursor - vis / 2;
    if (first > n - vis) first = n - vis;
    if (first < 0) first = 0;
    const int cw = box.w / vis < 25 ? box.w / vis : 25, x0 = box.x + (box.w - vis * cw) / 2, y = gui_bottom(box) - strip_h;
    for (int i = 0; i < vis; i++) {
        const int k = first + i;
        const gui_rect_t c = gui_rect(x0 + i * cw + 1, y + 1, cw - 2, strip_h - 2);
        const bool on = playing && q->pos == k;
        ui_fill(g, c.x, c.y, c.w, c.h, UC_PANEL);
        if (on) cbox(g, c.x, c.y, c.w, c.h, seq_accent(q));
        char name[8];
        step_fit(g, q, &q->step[k], c.w, name, sizeof name);
        ctext(g, c, name, on ? seq_accent(q) : step_note(&q->step[k]) ? UC_TEXT : UC_DIM, on);
        if (k == cursor) cframe(g, c.x - 1, c.y - 1, c.w + 2, c.h + 2, UC_CURSOR);
        else if (!ui_colour(g) && !on) u8g2_DrawHLine(g, c.x + 2, gui_bottom(c), c.w - 4);
    }
    (void)st;
    for (int i = 0; i < 3; i++) {                                          // more of the color past an end: an arrow there
        if (first > 0) cbox(g, box.x + i, y + strip_h / 2 - i, 1, 2 * i + 1, seq_accent(q));
        if (first + vis < n) cbox(g, gui_right(box) - 1 - i, y + strip_h / 2 - i, 1, 2 * i + 1, seq_accent(q));
    }
}

/* ---------------- Bounce: the box and the ball ---------------- */

// The box as its walls, each a line as long as its share: dotted x0.5, one pixel x1, thicker the bouncier; a wall with no note dim. The selected
// wall white with its note's name filled, the wall the ball hit last yellow. The ball on its flight (dotted), where it is this step; stopped: on
// the first wall, the way it will go. The selected wall's bounciness and width in the corners.
static void draw_seq_box(u8g2_t *g, gui_rect_t box, const seq_t *q, int cursor) {
    seq_box_t b;
    seq_box_make(&b, q->how.wall, q->steps);
    const int font_h = u8g2_GetAscent(g), cx = box.x + box.w / 2, cy = box.y + box.h / 2;
    int r = box.h / 2 - font_h - 2;
    if (r > box.w / 2 - 20) r = box.w / 2 - 20;
    if (r < 10) r = 10;
    // (mirrored: the next wall from the bottom one is on its right, as the joystick walks)
    #define SX(x) (cx - (int)((x) * r / SEQ_BOX_R))
    #define SY(y) (cy + (int)((y) * r / SEQ_BOX_R))
    const bool playing = q->running && q->pos >= 0;
    seq_flight_t f;
    int flown = 0;
    if (playing) flown = seq_flight_unpack(q->nodes, &f);
    else seq_flight(&b, q->how.wall, 0, 128, seq_box_launch(&b, 0, q->how.angle), q->how.cross, &f);
    if (f.from_wall >= b.n || f.to_wall >= b.n) f.from_wall = f.to_wall = 0;
    for (int pass = 0; pass < 2; pass++) for (int k = 0; k < b.n; k++) {       // (the selected one last, over the others)
        if ((k == cursor) != (pass == 1)) continue;
        int32_t ax, ay, ex, ey;
        seq_box_point(&b, k, 0, &ax, &ay);
        seq_box_point(&b, k, 255, &ex, &ey);
        const int x0 = SX(ax), y0 = SY(ay), x1 = SX(ex), y1 = SY(ey);
        const int rank = seq_bounce_rank(q->how.wall[k].bounce), thick = rank <= 1 ? 1 : rank <= 3 ? 2 : 3;
        const bool hit = playing && q->pos == k;
        const uint16_t a = seq_box_normal(&b, k);
        const int32_t nx = seq_cos(a), ny = seq_sin(a);
        const ui_colour_t c = k == cursor ? UC_CURSOR : hit ? UC_R1 : step_note(&q->step[k]) ? seq_accent(q) : UC_DIM;
        // further lines outside the first, along the axis the normal leans to
        const bool sideways = (nx < 0 ? -nx : nx) > (ny < 0 ? -ny : ny);
        const int ox = sideways ? (nx > 0 ? -1 : 1) : 0, oy = sideways ? 0 : (ny > 0 ? 1 : -1);
        if (rank == 0) {
            const int len = abs(x1 - x0) > abs(y1 - y0) ? abs(x1 - x0) : abs(y1 - y0);
            for (int i = 0; i <= len; i += 3) cbox(g, x0 + (x1 - x0) * i / (len ? len : 1), y0 + (y1 - y0) * i / (len ? len : 1), 1, 1, c);
        } else for (int t = 0; t < thick; t++) cline(g, x0 + ox * t, y0 + oy * t, x1 + ox * t, y1 + oy * t, c);
        // the name, outside the middle of the wall (many walls: of those that have the room, the selected one and the one hit)
        const int len = abs(x1 - x0) + abs(y1 - y0);
        if (b.n > 9 && len < 18 && k != cursor && !hit) continue;
        char t[8];
        step_fit(g, q, &q->step[k], 24, t, sizeof t);
        const int w = u8g2_GetStrWidth(g, t), mx = (x0 + x1) / 2, my = (y0 + y1) / 2;
        const int dx = -(int)(nx * 100 / SEQ_BOX_R), dy = (int)(ny * 100 / SEQ_BOX_R);      // out of the box, on the screen, in hundredths
        int tx = mx + dx * (w / 2 + 5) / 100 - w / 2, ty = my + dy * (font_h / 2 + 5) / 100 - font_h / 2;
        tx = tx < box.x ? box.x : tx + w > gui_right(box) ? gui_right(box) - w : tx;
        ty = ty < box.y ? box.y : ty + font_h > gui_bottom(box) ? gui_bottom(box) - font_h : ty;
        if (k == cursor) cbox(g, tx - 1, ty - 1, w + 2, font_h + 2, UC_CURSOR);
        else if (hit) cframe(g, tx - 1, ty - 1, w + 2, font_h + 2, UC_R1);              // (mono: the frame says it)
        ctext(g, gui_rect(tx, ty, w, font_h), t, k == cursor ? UC_CURSOR : hit ? UC_R1 : step_note(&q->step[k]) ? UC_TEXT : UC_DIM, k == cursor);
    }
    int32_t ax, ay, ex, ey;
    seq_box_point(&b, f.from_wall, f.from_pos, &ax, &ay);
    seq_box_point(&b, f.to_wall, f.to_pos, &ex, &ey);
    const int x0 = SX(ax), y0 = SY(ay), x1 = SX(ex), y1 = SY(ey);
    const int len = abs(x1 - x0) > abs(y1 - y0) ? abs(x1 - x0) : abs(y1 - y0);
    for (int i = 0; i <= len; i += 4) cbox(g, x0 + (x1 - x0) * i / (len ? len : 1), y0 + (y1 - y0) * i / (len ? len : 1), 1, 1, UC_R1);
    const int done = flown < f.slots ? flown : f.slots;
    ui_ink(g, UC_CURSOR);
    u8g2_DrawDisc(g, x0 + (x1 - x0) * done / f.slots, y0 + (y1 - y0) * done / f.slots, 2, U8G2_DRAW_ALL);
    ui_ink(g, UC_TEXT);
    #undef SX
    #undef SY
    if (cursor < b.n) {
        char t[8];
        snprintf(t, sizeof t, "%s", seq_bounce_name(q->how.wall[cursor]));
        ctext(g, gui_rect(box.x, box.y, u8g2_GetStrWidth(g, t), font_h), t, UC_TEXT, false);
        snprintf(t, sizeof t, "W%d", q->how.wall[cursor].wide + 1);
        ctext(g, gui_rect(gui_right(box) - u8g2_GetStrWidth(g, t), box.y, u8g2_GetStrWidth(g, t), font_h), t, UC_DIM, false);
    }
}

/* ---------------- the snake's path ---------------- */

// The squares as circles. Zigzag: the route drawn between them with its direction, what has been walked in this round in the type's colour, the
// rest dim. Wander: every way it could go, dim. The square that plays is filled, the selected one has a ring round it.
static void draw_seq_path(u8g2_t *g, gui_rect_t box, const seq_t *q, int cursor) {
    const int n = q->steps, rows = (n + 3) / 4, cw = box.w / 4, ch = box.h / rows < cw ? box.h / rows : cw;
    int rad = (cw < ch ? cw : ch) / 2 - 3;
    rad = rad > 13 ? 13 : rad < 5 ? 5 : rad;
    const int x0 = box.x + (box.w - 4 * cw) / 2 + cw / 2, y0 = box.y + (box.h - rows * ch) / 2 + ch / 2;
    #define AT_X(k) (x0 + (k) % 4 * cw)
    #define AT_Y(k) (y0 + (k) / 4 * ch)
    const bool playing = q->running && q->pos >= 0 && q->pos < n;
    if (q->how.way == SEQ_WAY_ZIGZAG) {
        const uint8_t *const tour = seq_zigzag();
        uint8_t route[SEQ_BOARD];
        int m = 0, place = -1;
        for (int i = 0; i < SEQ_BOARD; i++) if (tour[i] < n) { if (playing && tour[i] == q->pos) place = m; route[m++] = tour[i]; }
        for (int i = 0; i + 1 < m; i++) {
            const int a = route[i], b = route[i + 1];
            const ui_colour_t c = !playing || i < place ? seq_accent(q) : ui_dim(seq_accent(q));
            const int ax = AT_X(a), ay = AT_Y(a), bx = AT_X(b), by = AT_Y(b), mx = (ax + bx) / 2, my = (ay + by) / 2;
            const bool across = ay == by;
            cline(g, ax, ay, bx, by, c);
            cline(g, ax + !across, ay + across, bx + !across, by + across, c);
            const int d = across ? (bx > ax ? 1 : -1) : (by > ay ? 1 : -1);
            for (int t = 0; t < 3; t++) {                               // the arrow, its point the way it goes
                if (across) cbox(g, mx + d * (1 - t), my - t, 1, 2 * t + 2, c);
                else        cbox(g, mx - t, my + d * (1 - t), 2 * t + 2, 1, c);
            }
        }
    } else {
        for (int k = 0; k < n; k++) {
            if (k % 4 < 3 && k + 1 < n) cline(g, AT_X(k), AT_Y(k), AT_X(k + 1), AT_Y(k + 1), ui_dim(seq_accent(q)));
            if (k + 4 < n) cline(g, AT_X(k), AT_Y(k), AT_X(k + 4), AT_Y(k + 4), ui_dim(seq_accent(q)));
        }
    }
    for (int pass = 0; pass < 2; pass++) for (int k = 0; k < n; k++) {     // (the selected one last: its ring over the others)
        if ((k == cursor) != (pass == 1)) continue;
        const int x = AT_X(k), y = AT_Y(k), note = step_note(&q->step[k]);
        const bool on = playing && q->pos == k;
        u8g2_SetDrawColor(g, 0); u8g2_DrawDisc(g, x, y, rad, U8G2_DRAW_ALL); u8g2_SetDrawColor(g, 1);
        ui_ink(g, on ? UC_R1 : note ? seq_accent(q) : UC_DIM);
        if (on) u8g2_DrawDisc(g, x, y, rad, U8G2_DRAW_ALL); else u8g2_DrawCircle(g, x, y, rad, U8G2_DRAW_ALL);
        ui_ink(g, UC_TEXT);
        char t[8];
        if (note) step_fit(g, q, &q->step[k], 2 * rad - 1, t, sizeof t); else snprintf(t, sizeof t, "%d", k + 1);
        ctext(g, gui_rect(x - rad, y - rad, 2 * rad + 1, 2 * rad + 1), t, on ? UC_R1 : note ? UC_TEXT : UC_DIM, on);
        if (k != cursor) continue;
        ui_ink(g, UC_CURSOR);
        u8g2_DrawCircle(g, x, y, rad + 2, U8G2_DRAW_ALL);
        u8g2_DrawCircle(g, x, y, rad + 1, U8G2_DRAW_ALL);
        ui_ink(g, UC_TEXT);
    }
    #undef AT_X
    #undef AT_Y
}

/* ---------------- the tree as an outline ---------------- */

// A node a line, under the one it grows from and further in; the chance of the wire into it as a bar (dotted: it has a condition). A node that
// plays is filled. A wire back shows as an arrow after the node, and with that node selected the one it goes to is framed with dots.
static void draw_seq_outline(u8g2_t *g, gui_rect_t box, const seq_t *q, int cursor) {
    uint8_t order[SEQ_NODES], depth[SEQ_NODES], line[SEQ_NODES] = {0};
    const int n = seq_tree_order(q, order, depth), font_h = u8g2_GetAscent(g);
    int rh = box.h / (n < 1 ? 1 : n), deepest = 0, at = 0;
    rh = rh > 15 ? 15 : rh < font_h + 4 ? font_h + 4 : rh;
    for (int i = 0; i < n; i++) { line[order[i]] = (uint8_t)i; if (depth[i] > deepest) deepest = depth[i]; if (order[i] == cursor) at = i; }
    int vis = box.h / rh;
    if (vis > n) vis = n;
    if (vis < 1) vis = 1;
    int first = at - vis / 2;
    if (first > n - vis) first = n - vis;
    if (first < 0) first = 0;
    const int step = deepest ? (34 / deepest < 9 ? 34 / deepest : 9) : 9, nw = 23, x0 = box.x + 2;
    const int bar_x = box.x + 64, pct_w = u8g2_GetStrWidth(g, "100%"), bar_w = gui_right(box) - pct_w - 3 - bar_x;
    #define ROW_Y(i) (box.y + ((i) - first) * rh)
    for (int i = first; i < first + vis; i++) {                            // the wires first: the nodes go over them
        const int k = order[i];
        if (!k) continue;
        const int up = line[q->how.node[k].from];
        const bool sure = q->step[k].prob >= 100 && !q->step[k].every;
        const ui_colour_t c = sure || k == cursor ? seq_accent(q) : ui_dim(seq_accent(q));
        const int px = x0 + depth[up] * step + 3, mid = ROW_Y(i) + rh / 2;
        const int top = up >= first ? ROW_Y(up) + rh - 2 : box.y;
        cline(g, px, top, px, mid, c);
        cline(g, px, mid, x0 + depth[i] * step, mid, c);
    }
    for (int i = first; i < first + vis; i++) {
        const int k = order[i], x = x0 + depth[i] * step, y = ROW_Y(i);
        const gui_rect_t node = gui_rect(x, y + 1, nw, rh - 2);
        const bool live = q->running && (q->nodes >> k & 1);
        if (k == cursor) { ui_fill(g, box.x, y, box.w, rh, UC_HILITE); cframe(g, box.x, y, box.w, rh, UC_CURSOR); }
        u8g2_SetDrawColor(g, 0); u8g2_DrawBox(g, node.x, node.y, node.w, node.h); u8g2_SetDrawColor(g, 1);
        if (live) cbox(g, node.x, node.y, node.w, node.h, seq_accent(q)); else cframe(g, node.x, node.y, node.w, node.h, seq_accent(q));
        char t[8];
        step_fit(g, q, &q->step[k], nw - 2, t, sizeof t);
        ctext(g, node, t, live ? seq_accent(q) : step_note(&q->step[k]) ? UC_TEXT : UC_DIM, live);
        const seq_step_t *sp = &q->step[k];
        const int by = y + rh / 2 - 1, fill = (sp->prob * bar_w + 50) / 100;
        ui_fill(g, bar_x, by, bar_w, 3, UC_TILE);
        if (!ui_colour(g)) u8g2_DrawHLine(g, bar_x, by + 1, bar_w);
        if (!sp->every) cbox(g, bar_x, by, fill, 3, UC_R3);
        else for (int px = 0; px < fill; px += 3) cbox(g, bar_x + px, by, 2, 3, UC_R3);
        snprintf(t, sizeof t, "%d%%", sp->prob);
        ctext(g, gui_rect(gui_right(box) - pct_w - 1, y, pct_w, rh), t, UC_TEXT, false);
        if (q->how.node[k].back) for (int j = 0; j < 3; j++) cbox(g, x + nw + 1 + j, by + 1 - j, 1, 2 * j + 1, UC_R2);
    }
    const int back = cursor < SEQ_NODES ? q->how.node[cursor].back : 0;
    if (back && back <= q->steps) {
        const int i = line[back - 1];
        if (i >= first && i < first + vis) {
            const int x = x0 + depth[i] * step - 1, y = ROW_Y(i);
            ui_ink(g, UC_R2);
            for (int px = x; px < x + nw + 2; px += 2) { u8g2_DrawPixel(g, px, y); u8g2_DrawPixel(g, px, y + rh - 1); }
            ui_ink(g, UC_TEXT);
        }
    }
    #undef ROW_Y
}

/* ---------------- Classic: the line, its accents and slides ---------------- */

// A page of 16: the notes by pitch, a slide drawn on to the next note; under them a row of accents and a row of slides.
static void draw_seq_classic(u8g2_t *g, gui_rect_t box, const synth_ui_t *ui, const seq_t *q, int cursor) {
    int first, low;
    synth_ui_seq_view(ui, q, &first, &low);
    const int cols = q->steps < SEQ_PAGE ? q->steps : SEQ_PAGE, shown = q->steps - first < cols ? q->steps - first : cols;
    const int cell = box.w / cols, x0 = box.x + (box.w - cell * cols) / 2, font_h = u8g2_GetAscent(g);
    const int row = font_h + 4, mel_h = box.h - 2 * row - 3;
    int lo = 127, hi = 0;
    for (int i = 0; i < shown; i++) {
        const int v = q->step[first + i].note[0];
        if (!v) continue;
        if (v < lo) lo = v;
        if (v > hi) hi = v;
    }
    if (hi < lo) lo = hi = q->last_note;
    if (hi - lo < 12) { lo -= (12 - (hi - lo)) / 2; hi = lo + 12; }
    #define NOTE_Y(v) (box.y + 1 + (hi - (v)) * (mel_h - 6) / (hi - lo))
    for (int i = 0; i <= cols; i += 4) for (int y = box.y; y < box.y + mel_h; y += 3) cbox(g, x0 + i * cell - (i == cols), y, 1, 1, UC_DIM);
    for (int i = 0; i < shown; i++) {
        const seq_step_t *sp = &q->step[first + i];
        const int k = first + i, x = x0 + i * cell, n = sp->note[0];
        if (!n) { cbox(g, x + cell / 2 - 1, box.y + mel_h - 2, 2, 1, k == cursor ? UC_CURSOR : UC_DIM); continue; }
        const bool slide = sp->flags & SEQ_SLIDE, accent = sp->flags & SEQ_ACCENT;
        const int y = NOTE_Y(n), w = slide ? cell : cell / 2 + 1;                // (half a step's gate; a slide: all of it)
        cbox(g, x + 1, y, w - 1, accent ? 5 : 3, k == cursor ? UC_CURSOR : accent ? UC_R1 : seq_accent(q));
        if (slide && i + 1 < shown && q->step[k + 1].note[0]) cline(g, x + cell - 1, y + 1, x + cell + 1, NOTE_Y(q->step[k + 1].note[0]) + 1, UC_R2);
    }
    #undef NOTE_Y
    const int top = box.y + mel_h + 3;
    ctext(g, gui_rect(box.x, top, u8g2_GetStrWidth(g, "A"), font_h), "A", UC_R1, false);
    ctext(g, gui_rect(box.x, top + row, u8g2_GetStrWidth(g, "S"), font_h), "S", UC_R2, false);
    const int left = u8g2_GetStrWidth(g, "S") + 2, fc = (box.w - left) / cols;
    for (int i = 0; i < shown; i++) {
        const seq_step_t *sp = &q->step[first + i];
        const int x = box.x + left + i * fc, side = fc - 3 < font_h ? fc - 3 : font_h;
        for (int f = 0; f < 2; f++) {
            const bool on = sp->note[0] && sp->flags & (f ? SEQ_SLIDE : SEQ_ACCENT);
            const int y = top + f * row;
            if (on) cbox(g, x + 1, y, side, side, f ? UC_R2 : UC_R1);
            else cbox(g, x + 1 + side / 2 - 1, y + side / 2, 2, 1, UC_DIM);
            if (first + i == cursor) cframe(g, x, y - 1, side + 2, side + 2, UC_CURSOR);
        }
    }
    if (cursor >= first && cursor < first + shown) cframe(g, x0 + (cursor - first) * cell, box.y, cell, mel_h, UC_CURSOR);
    if (q->running && q->pos >= first && q->pos < first + shown) ui_fill(g, x0 + (q->pos - first) * cell + cell / 2, box.y, 1, mel_h, UC_R1);
}

/* ---------------- Poly: the lanes ---------------- */

// The notes of the page over three lanes of bars: length, velocity, chance, a column a step; the selected step's column is framed through them all.
static void draw_seq_lanes(u8g2_t *g, gui_rect_t box, const synth_ui_t *ui, const seq_t *q, int cursor) {
    int first, low;
    synth_ui_seq_view(ui, q, &first, &low);
    const int cols = q->steps < SEQ_PAGE ? q->steps : SEQ_PAGE, shown = q->steps - first < cols ? q->steps - first : cols;
    const int cell = box.w / cols, x0 = box.x + (box.w - cell * cols) / 2, font_h = u8g2_GetAscent(g);
    const int mel_h = box.h * 2 / 5, lane_h = (box.h - mel_h - 3) / 3, voice = seq_slot_voice(q, cursor, ui->seq_voice);
    const int sel = q->step[cursor].note[voice] ? q->step[cursor].note[voice] : seq_free_pitch(q, cursor);
    int lo = sel, hi = sel;
    for (int i = 0; i < shown; i++) for (int k = 0; k < SEQ_CHORD; k++) {
        const int v = q->step[first + i].note[k];
        if (!v) continue;
        if (v < lo) lo = v;
        if (v > hi) hi = v;
    }
    if (q->samples) lo = SEQ_NOTE_MIN, hi = SEQ_NOTE_MIN + SEQ_SAMPLES - 1;
    else if (hi - lo < 12) hi = lo + 12;
    #define NOTE_Y(v) (box.y + 1 + (hi - (v)) * (mel_h - 5) / (hi - lo))
    for (int i = 0; i <= cols; i += 4) for (int y = box.y; y < box.y + mel_h; y += 3) cbox(g, x0 + i * cell - (i == cols), y, 1, 1, UC_DIM);
    for (int i = 0; i < shown; i++) {
        const seq_step_t *sp = &q->step[first + i];
        int w = sp->len == 1 && sp->gate ? 1 + (cell - 2) * sp->gate / 4 : sp->len * cell - 1;
        if (x0 + i * cell + w > x0 + cols * cell) w = (cols - i) * cell;
        for (int k = 0; k < SEQ_CHORD; k++) {
            if (!sp->note[k]) continue;
            const bool chosen = first + i == cursor && k == voice;
            cbox(g, x0 + i * cell, NOTE_Y(sp->note[k]), w, 3, chosen ? UC_CURSOR : seq_accent(q));
            if (chosen) cframe(g, x0 + i * cell - 1, NOTE_Y(sp->note[k]) - 1, w + 2, 5, UC_CURSOR);
        }
    }
    if (cursor >= first && cursor < first + shown && !q->step[cursor].note[voice]) cframe(g, x0 + (cursor - first) * cell, NOTE_Y(sel) - 1, cell - 1, 5, UC_CURSOR);
    #undef NOTE_Y

    static const char *const name[3] = {"Len", "Vel", "Prob"};
    static const ui_colour_t bright[3] = {UC_R1, UC_R2, UC_R3}, soft[3] = {UC_R1_DIM, UC_R2_DIM, UC_R3_DIM};
    const bool labels = lane_h >= font_h + 6;
    const int bars_h = lane_h - (labels ? font_h + 2 : 2), top = box.y + mel_h + 3;
    for (int l = 0; l < 3; l++) {
        const int bottom = top + (l + 1) * lane_h - 1;
        if (labels) ctext(g, gui_rect(box.x + 1, top + l * lane_h, u8g2_GetStrWidth(g, name[l]), font_h), name[l], bright[l], false);
        for (int i = 0; i < shown; i++) {
            const seq_step_t *sp = &q->step[first + i];
            const int x = x0 + i * cell + 1;
            if (seq_step_is_rest(sp)) { cbox(g, x + cell / 2 - 1, bottom - 1, 1, 1, UC_DIM); continue; }
            const int quarters = sp->len == 1 && sp->gate ? sp->gate : sp->len * 4;
            int h = l == 0 ? (quarters > 16 ? 16 : quarters) * bars_h / 16 : l == 1 ? sp->vel * bars_h / 127 : sp->prob * bars_h / 100;
            if (h < 1) h = 1;
            cbox(g, x, bottom - h, cell - 2, h, first + i == cursor ? bright[l] : soft[l]);
        }
    }
    if (cursor >= first && cursor < first + shown) cframe(g, x0 + (cursor - first) * cell, box.y, cell, gui_bottom(box) - box.y, UC_CURSOR);
    if (q->running && q->pos >= first && q->pos < first + shown) ui_fill(g, x0 + (q->pos - first) * cell, box.y, 1, gui_bottom(box) - box.y, UC_R1);
    if (q->running && q->pos >= 0) {                                      // the step that plays: a mark between the notes and the lanes
        if (q->pos >= first && q->pos < first + shown) cbox(g, x0 + (q->pos - first) * cell + 1, box.y + mel_h, cell - 2, 2, UC_R1);
        else cbox(g, q->pos < first ? box.x : gui_right(box) - 2, box.y + mel_h, 2, 2, UC_R1);
    }
}

// The page of every picture but the roll: the picture, then the strip.
static void draw_seq_type(u8g2_t *g, const gui_style_t *st, gui_rect_t area, const synth_ui_t *ui, const seq_t *q) {
    const int row_h = gui_row_h(g, st), cursor = ui->cursor < q->steps ? ui->cursor : q->steps - 1;
    const int count = area.h >= 40 + 2 * (row_h + st->gap) ? 2 : 1, lines_h = count * row_h + (count - 1) * st->gap;
    const gui_rect_t box = gui_rect(area.x + 1, area.y + 1, area.w - 2, area.h - lines_h - st->gap - 2);
    switch (q->how.mode) {
        case SEQ_MODE_EUCLID: draw_seq_ring(g, st, box, q, cursor); break;
        case SEQ_MODE_SNAKE:  draw_seq_path(g, box, q, cursor); break;
        case SEQ_MODE_BOUNCE: draw_seq_box(g, box, q, cursor); break;
        case SEQ_MODE_TREE:   draw_seq_outline(g, box, q, cursor); break;
        case SEQ_MODE_CLASSIC: draw_seq_classic(g, box, ui, q, cursor); break;
        default:              draw_seq_lanes(g, box, ui, q, cursor); break;
    }
    seq_info(g, st, gui_rect(area.x, gui_bottom(area) - lines_h, area.w, lines_h), count, ui, q, cursor);
    seq_open_draw(g, st, area, ui, q, cursor);
}

static void draw_seq(u8g2_t *g, const gui_style_t *st, gui_rect_t area, const synth_ui_t *ui, const seq_t *q) {
    if (q->how.mode != SEQ_MODE_LIST || q->how.view == SEQ_VIEW_LANES) { draw_seq_type(g, st, area, ui, q); return; }
    const bool colour = ui_colour(g);
    const int row_h = gui_row_h(g, st);
    const int tall_pitch = 3;                                        // decision 28: 3 px a semitone, notes as boxes
    const int rn = q->samples ? SEQ_SAMPLES : SEQ_ROLL_NOTES;        // the rows of the roll
    // (colour: no padding and no playhead strip below, the playhead is a line in the roll: the rows take the room)
    const int pad = colour ? 0 : st->roll_pad, under = colour ? 0 : st->gap + st->strip_h;
    const int tall_h = rn * tall_pitch + 2 * (1 + pad) + under + st->gap + 2 * row_h + st->gap;
    const bool tall = area.h >= tall_h;                              // (a lower screen: thin bars and one info line)
    int pitch = st->roll_pitch_px, bar_h = st->roll_bar_h;
    if (tall) {                                                      // as many pixels a semitone as the room above the strip allows
        pitch = (area.h - 2 * (1 + pad) - under - st->gap - 2 * row_h - st->gap) / rn;
        const int most = q->samples ? (colour ? 18 : 9) : colour ? 5 : 4;
        pitch = pitch > most ? most : pitch < tall_pitch ? tall_pitch : pitch;
        bar_h = pitch;
    }
    const int cursor = ui->cursor < q->steps ? ui->cursor : q->steps - 1;
    int first, low;                                                  // the page and the pitches shown: the cursor's, or the playhead's
    synth_ui_seq_view(ui, q, &first, &low);
    const int cols = q->steps < SEQ_PAGE ? q->steps : SEQ_PAGE;
    const int shown = q->steps - first < cols ? q->steps - first : cols;
    int voice;
    const int sel_pitch = seq_sel_pitch(ui, q, cursor, &voice);
    // beside the rows: the sample sequencer's pads; in colour, a keyboard when the columns keep their width
    const int lw = q->samples && pitch >= 7 ? 17 : colour && !q->samples && (area.w - 13) / cols >= 7 ? 13 : 0;
    int cell = (area.w - lw) / cols;
    int roll_h = rn * pitch + 2 * (1 + pad);             // frame + padding + notes
    gui_rect_t roll = gui_center_box(gui_rect(area.x + lw, area.y, area.w - lw, roll_h), cell * cols, roll_h);
    roll.y = area.y;
    if (!colour) u8g2_DrawFrame(g, roll.x, roll.y, roll.w, roll.h);
    gui_rect_t inner = gui_inset(roll, 1);
    for (int k = 0; colour && !q->samples && k < rn; k++) {           // the black keys' rows shaded, the keys at the side, each C named
        const int semi = (low + k) % 12, y = inner.y + pad + (rn - 1 - k) * pitch;
        const bool black = semi == 1 || semi == 3 || semi == 6 || semi == 8 || semi == 10;
        if (black) ui_fill(g, inner.x, y, inner.w, pitch, UC_PANEL);
        if (lw) ui_fill(g, area.x, y, lw - 1, pitch - 1, black ? UC_PANEL : UC_DIM);
    }
    for (int i = 0; colour && i <= cols; i++) ui_fill(g, inner.x + i * cell, inner.y, 1, inner.h, i % st->roll_beat ? UC_TILE : UC_DIM);
    for (int k = 0; colour && lw && !q->samples && k < rn; k++) {
        if ((low + k) % 12) continue;
        char name[8];
        seq_note_name(low + k, name, sizeof name);
        u8g2_DrawStr(g, area.x, inner.y + pad + (rn - 1 - k) * pitch + pitch - 1, name);
    }
    for (int k = 0; lw && q->samples && k < rn; k++) {
        char name[8];
        seq_note_label(q, SEQ_NOTE_MIN + k, name, sizeof name);
        u8g2_DrawStr(g, area.x + 1, inner.y + pad + (rn - 1 - k) * pitch + (pitch + u8g2_GetAscent(g) + 1) / 2, name);
    }

    // the notes; the selected one (or the empty slot) last, over the others
    int sel_x = -1, sel_y = 0, sel_w = 0;
    bool sel_empty = false;
    const bool cursor_shown = cursor >= first && cursor < first + shown;
    for (int i = 0; i < shown; i++) {
        const seq_step_t *sp = &q->step[first + i];
        int x = inner.x + i * cell;
        if (!colour && i % st->roll_beat == 0 && i > 0)
            for (int y = inner.y; y < gui_bottom(inner); y += 3) u8g2_DrawPixel(g, x, y);
        int w = sp->len == 1 && sp->gate ? 2 + (cell - 4) * sp->gate / 4 : sp->len * cell - 2;      // (a part of a step: shorter)
        if (x + 1 + w > gui_right(roll) - 1) w = gui_right(roll) - 1 - (x + 1);
        for (int k = 0; k < SEQ_CHORD; k++) {
            const int n = sp->note[k];
            if (!n) continue;
            if (n < low || n >= low + rn) {
                u8g2_DrawPixel(g, x + cell / 2, n < low ? gui_bottom(inner) - 1 : inner.y);
                continue;
            }
            const int y = inner.y + pad + (low + rn - 1 - n) * pitch;
            if (cursor_shown && first + i == cursor && k == voice) { sel_x = x + 1; sel_y = y; sel_w = w; continue; }
            if (colour) { colour_note(g, x + 1, y, w, bar_h - 1, sp, seq_accent(q)); continue; }
            if (tall) { roll_note(g, x + 1, y, w, bar_h, sp); continue; }
            if (sp->prob >= 100 && !sp->every) u8g2_DrawBox(g, x + 1, y, w, bar_h);
            else for (int px = 0; px < w; px += 2) u8g2_DrawVLine(g, x + 1 + px, y, bar_h);
            if (sp->ratchet > 1) {
                u8g2_SetDrawColor(g, 0);
                for (int h = 1; h < sp->ratchet; h++) u8g2_DrawVLine(g, x + 1 + h * (cell - 2) / sp->ratchet, y, bar_h);
                u8g2_SetDrawColor(g, 1);
            }
        }
    }
    if (cursor_shown && sel_x < 0 && sel_pitch >= low && sel_pitch < low + rn) {     // the empty slot: one step long
        sel_x = inner.x + (cursor - first) * cell + 1;
        sel_y = inner.y + pad + (low + rn - 1 - sel_pitch) * pitch;
        sel_w = cell - 2;
        sel_empty = true;
    }
    if (sel_x >= 0) {
        const int w = sel_w + 2, h = bar_h + 2, x = sel_x - 1, y = sel_y - 1;
        if (colour) {                                                 // the selected note (or the empty slot): a white frame round it
            if (!sel_empty) colour_note(g, sel_x, sel_y, sel_w, bar_h - 1, &q->step[cursor], seq_accent(q));
            cframe(g, x, y, w, h - 1, UC_CURSOR);
            cframe(g, x - 1, y - 1, w + 2, h + 1, UC_CURSOR);
        } else if (sel_empty) {
            u8g2_SetDrawColor(g, 0); u8g2_DrawBox(g, x, y, w, h); u8g2_SetDrawColor(g, 1);
            u8g2_DrawFrame(g, x, y, w, h);
        } else if (tall) roll_note(g, x, y, w, h, &q->step[cursor]);
        else { u8g2_DrawBox(g, sel_x, sel_y, sel_w, bar_h); u8g2_DrawFrame(g, x, y, w, h); }
    }

    // the playhead: in colour a line through the roll with its head on top; in one colour a strip right under it, same column geometry
    const bool here = q->running && q->pos >= first && q->pos < first + shown, away = q->running && q->pos >= 0 && !here;
    const int px = inner.x + (q->pos - first) * cell, side = q->pos < first ? inner.x : gui_right(inner) - 2;   // (on another page: that side)
    if (colour) {
        if (here) { ui_fill(g, px + cell / 2, inner.y, 1, inner.h, UC_R1); ui_fill(g, px + cell / 2 - 2, inner.y, 5, 2, UC_R1); }
        if (away) ui_fill(g, side, inner.y, 2, 6, UC_R1);
    } else {
        const gui_rect_t strip = gui_below(roll, st->gap, st->strip_h);
        if (here) u8g2_DrawBox(g, px + 1, strip.y, cell - 2, strip.h);
        if (away) u8g2_DrawBox(g, side, strip.y, 2, strip.h);
    }

    // the info lines; a lower screen: the one encoder A is on
    const int count = tall ? 2 : 1, lines_h = count * row_h + (count - 1) * st->gap;
    seq_info(g, st, gui_rect(area.x, gui_bottom(area) - lines_h, area.w, lines_h), count, ui, q, cursor);
    seq_open_draw(g, st, area, ui, q, cursor);
}

void seq_page_draw(u8g2_t *g, const gui_style_t *st, gui_rect_t area, const synth_ui_t *ui, const seq_t *q) { draw_seq(g, st, area, ui, q); }
