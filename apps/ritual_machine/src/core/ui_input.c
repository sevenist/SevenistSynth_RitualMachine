// What events do: editing a row, the menu tabs, knobs and macros, and synth_ui_handle() (the entry point for UI events).
#include "core/ui_screen.h"
#include "core/synth_config.h"
#include "core/curves.h"
#include "core/controls.h"
#include "core/nav_graph.h"
#include "core/pages.h"
#include "core/pad_seq.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

// The SEQUENCER page (ADR-060). A value of the selected step, one step up or down: a line of its page, or encoder B while walking (its note).
static void seq_field_step(synth_ui_t *ui, seq_t *seq, int field, int dir) {
    ui->seq_voice = seq_slot_voice(seq, ui->cursor, ui->seq_voice);
    ui->seq_touch++;                                                       // the step, by hand: the roll stays on it for a moment
    switch (field) {
        case SQF_NOTE:      seq_adjust_note(seq, ui->cursor, ui->seq_voice, dir); break;
        case SQF_LEN:       seq_adjust_len(seq, ui->cursor, dir); break;
        case SQF_VEL:       seq_adjust_vel(seq, ui->cursor, dir); break;
        case SQF_PROB:      seq_adjust_prob(seq, ui->cursor, dir); break;
        case SQF_RATCHET:   seq_adjust_ratchet(seq, ui->cursor, dir); break;
        case SQF_EVERY:     seq_adjust_every(seq, ui->cursor, dir); break;
        case SQF_NUDGE:     seq_adjust_nudge(seq, ui->cursor, dir); break;
        case SQF_ROLL:      seq_tree_roll(seq, ui->cursor); break;
        case SQF_WIDTH:     seq_adjust_width(seq, ui->cursor, dir); break;
        case SQF_BOUNCE:    seq_adjust_bounce(seq, ui->cursor, dir); break;
        case SQF_BACK:      seq_tree_back(seq, ui->cursor, dir); break;
        case SQF_BACK_PROB: seq_tree_back_prob(seq, ui->cursor, dir); break;
        case SQF_ACCENT:    seq_adjust_flag(seq, ui->cursor, SEQ_ACCENT, dir); break;
        case SQF_SLIDE:     seq_adjust_flag(seq, ui->cursor, SEQ_SLIDE, dir); break;
    }
}

void seq_menu_pie(const seq_t *q, bool more, uint8_t slot[PIE_SLOTS]) {
    const bool tree = q->how.mode == SEQ_MODE_TREE, chord = q->how.mode == SEQ_MODE_LIST && !q->samples;
    //                 up        up-right  right      down-right  down       down-left                     left      up-left
    const uint8_t first[PIE_SLOTS] = {SQM_EDIT, SQM_NOTE, SQM_PASTE, SQM_CLEAR, SQM_SETUP, (uint8_t)(tree ? SQM_MORE : SQM_TOOLS), SQM_COPY,
                                      (uint8_t)(tree ? SQM_ADD_NODE : chord ? SQM_CHORD : SQM_NONE)};
    const uint8_t second[PIE_SLOTS] = {SQM_NONE, SQM_NONE, SQM_NONE, SQM_DEL_NODE, SQM_TOOLS, SQM_BACK, SQM_NONE, SQM_NONE};   // (a tree's)
    memcpy(slot, more && tree ? second : first, PIE_SLOTS);
}

int seq_menu_items(const seq_t *q, uint8_t item[SQM_COUNT]) {
    const bool tree = q->how.mode == SEQ_MODE_TREE;
    int n = 0;
    item[n++] = SQM_EDIT;
    item[n++] = SQM_NOTE;
    if (q->how.mode == SEQ_MODE_LIST && !q->samples) item[n++] = SQM_CHORD;
    if (tree) item[n++] = SQM_ADD_NODE;
    item[n++] = SQM_COPY; item[n++] = SQM_PASTE; item[n++] = SQM_CLEAR;
    if (tree) item[n++] = SQM_DEL_NODE;
    item[n++] = SQM_TOOLS; item[n++] = SQM_SETUP;
    return n;
}

void seq_tools_pie(bool more, uint8_t slot[PIE_SLOTS]) {
    static const uint8_t page[2][PIE_SLOTS] = {
        {STP_SCOPE, SQT_PASTE, SQT_SHIFT_R, SQT_CLEAR, STP_MORE, SQT_UNDO, SQT_SHIFT_L, SQT_COPY},
        {STP_SCOPE, SQT_RND_NOTE, SQT_REVERSE, SQT_RND_PROB, STP_BACK, STP_NONE, SQT_DOUBLE, SQT_HUMANISE}};
    memcpy(slot, page[more ? 1 : 0], PIE_SLOTS);
}

const char *seq_menu_text(const synth_ui_t *ui, const seq_t *q, int item) {
    static const char *const name[SQM_COUNT] = {"Edit", "", "Chord", "Add node", "Copy", "Paste", "Clear", "Delete", "Tools", "Setup", "More", "Back"};
    if (item == SQM_NOTE) {
        const bool on = q->step[ui->cursor].note[seq_slot_voice(q, ui->cursor, ui->seq_voice)] != 0;
        if (ui->menu_list) return q->samples ? (on ? "Remove sample" : "Add sample") : (on ? "Remove note" : "Add note");
        return q->samples ? (on ? "Remove" : "Add") : (on ? "Remove" : "Add note");       // (a pie's room is short)
    }
    if (ui->menu_list) {                                                                  // a list's lines say more
        static const char *const of[SEQ_MODES] = {"Poly...", "Euclid...", "Snake...", "Bounce...", "Tree...", "Classic..."};
        if (item == SQM_SETUP) return of[q->how.mode];
        if (item == SQM_CHORD) return "Chord...";
        if (item == SQM_DEL_NODE) return "Delete node";
    }
    return name[item];
}

const char *seq_field_text(const synth_ui_t *ui, const seq_t *q, int field, char *val, int n) {
    static const char *const label[SQF_COUNT] = {"Note", "Len", "Vel", "Prob", "Rtch", "Play", "Roll", "Back", "Back %", "Width", "Bounce", "Accent", "Slide", "Nudge"};
    const seq_step_t *s = &q->step[ui->cursor];
    const seq_node_t *node = &q->how.node[ui->cursor < SEQ_NODES ? ui->cursor : 0];
    switch (field) {
        case SQF_NOTE:    { const int k = s->note[seq_slot_voice(q, ui->cursor, ui->seq_voice)]; if (k) seq_note_label(q, k, val, n); else snprintf(val, (size_t)n, "---"); break; }
        case SQF_LEN:
            if (s->len == 1 && s->gate) snprintf(val, (size_t)n, "%s", s->gate == 1 ? "1/4" : s->gate == 2 ? "1/2" : "3/4");
            else snprintf(val, (size_t)n, "%d", s->len);
            break;
        case SQF_VEL:     snprintf(val, (size_t)n, "%d", s->vel); break;
        case SQF_PROB:    snprintf(val, (size_t)n, "%d%%", s->prob); break;
        case SQF_RATCHET: snprintf(val, (size_t)n, "x%d", s->ratchet); break;
        case SQF_EVERY: {
            int k, of;
            seq_every_of(s->every, &k, &of);
            if (seq_every_word(s->every)) snprintf(val, (size_t)n, "%s", seq_every_word(s->every));
            else if (s->every) snprintf(val, (size_t)n, "%d of %d", k, of);
            else snprintf(val, (size_t)n, "Always");
            break;
        }
        case SQF_NUDGE:   if (s->nudge) snprintf(val, (size_t)n, "+%d%%", s->nudge); else snprintf(val, (size_t)n, "On time"); break;
        case SQF_ROLL:    snprintf(val, (size_t)n, "%s", node->roll ? "Each" : "One"); break;
        case SQF_WIDTH:   snprintf(val, (size_t)n, "%d", q->how.wall[ui->cursor % SEQ_WALLS].wide + 1); break;
        case SQF_BOUNCE:  snprintf(val, (size_t)n, "%s", seq_bounce_name(q->how.wall[ui->cursor % SEQ_WALLS])); break;
        case SQF_ACCENT:  snprintf(val, (size_t)n, "%s", s->flags & SEQ_ACCENT ? "On" : "Off"); break;
        case SQF_SLIDE:   snprintf(val, (size_t)n, "%s", !(s->flags & SEQ_SLIDE) ? "Off" : ui->seq_poly ? "Ties" : "On"); break;
        case SQF_BACK:    if (node->back) snprintf(val, (size_t)n, "to %d", node->back); else snprintf(val, (size_t)n, "--"); break;
        default:          if (node->back) snprintf(val, (size_t)n, "%d%%", node->back_prob); else snprintf(val, (size_t)n, "--"); break;
    }
    return label[field];
}

static void seq_tool_run(synth_ui_t *ui, seq_t *seq, int tool, int scope) {
    seq_tool_apply(seq, tool, scope, ui->cursor, ui->seq_msg, (int)sizeof ui->seq_msg);
    if (ui->cursor >= seq->steps) ui->cursor = seq->steps - 1;
    ui->seq_open = SEQ_WALK;
}

static void seq_menu_run(synth_ui_t *ui, seq_t *seq, rack_t *rack, int item) {
    ui->seq_open = SEQ_WALK;
    switch (item) {
        case SQM_EDIT:  ui->seq_open = SEQ_EDIT; ui->seq_item = SQF_NOTE; break;
        case SQM_NOTE:
            ui->seq_voice = seq_slot_voice(seq, ui->cursor, ui->seq_voice);
            seq_note_toggle(seq, ui->cursor, ui->seq_voice);
            ui->seq_touch++;
            break;
        case SQM_CHORD: {                                      // the step's chord as it is, else one on its lowest note (nothing written yet)
            const seq_step_t *st = &seq->step[ui->cursor];
            int root = 0, type = 0, inv = 0;
            if (!seq_chord_find(st, &root, &type, &inv)) {
                for (int k = 0; k < SEQ_CHORD; k++) if (st->note[k] && (!root || st->note[k] < root)) root = st->note[k];
                if (!root) root = seq->last_note;
            }
            ui->chord_root = (uint8_t)root; ui->chord_type = (uint8_t)type; ui->chord_inv = (uint8_t)inv;
            seq_undo_keep(seq);
            ui->seq_open = SEQ_CHORDS; ui->seq_item = 0;
            break;
        }
        case SQM_ADD_NODE: {                                   // the new node is selected, on the chance of the wire into it: that is what is set next
            const int k = seq_tree_add(seq, ui->cursor);
            if (k < 0) { snprintf(ui->seq_msg, sizeof ui->seq_msg, "%d nodes at most", SEQ_NODES); break; }
            ui->cursor = k; ui->seq_open = SEQ_EDIT; ui->seq_item = SQF_PROB; ui->seq_touch++;
            break;
        }
        case SQM_DEL_NODE: {
            if (!ui->del_ok) { snprintf(ui->del_ask, sizeof ui->del_ask, "this node"); ui->seq_open = SEQ_MENU; break; }   // (asked first: the app)
            ui->del_ok = false;
            const int k = seq_tree_remove(seq, ui->cursor);
            if (k < 0) { snprintf(ui->seq_msg, sizeof ui->seq_msg, "The first node stays"); break; }
            ui->cursor = k; ui->seq_touch++;
            break;
        }
        case SQM_COPY:  seq_tool_run(ui, seq, SQT_COPY, SQS_STEP); break;
        case SQM_PASTE: seq_tool_run(ui, seq, SQT_PASTE, SQS_STEP); break;
        case SQM_CLEAR: seq_tool_run(ui, seq, SQT_CLEAR, SQS_STEP); break;
        case SQM_TOOLS: ui->seq_open = SEQ_TOOLS; ui->seq_item = 0; ui->pie_more = 0; break;
        case SQM_SETUP:
            if (seq->samples) { ui->seq_open = SEQ_SETUP; ui->seq_item = 0; } else synth_ui_go(ui, rack, SYNTH_GO_SEQ_SETUP);
            break;
    }
}

// Classic's step entry with the stick (ADR-069): a tie (the note before goes on over this step) or a rest, and on to the next step.
static void classic_skip(synth_ui_t *ui, seq_t *seq, bool tie) {
    const int at = ui->cursor, before = (at + seq->steps - 1) % seq->steps;
    seq_undo_keep(seq);
    seq_step_clear(&seq->step[at]);
    if (tie && seq->step[before].note[0]) {
        seq->step[at].note[0] = seq->step[before].note[0];
        seq->step[before].flags |= SEQ_SLIDE;
    }
    ui->cursor = (at + 1) % seq->steps;
    ui->seq_touch++;
}

// The joystick on the picture (e = UI_NAV_*): Poly: left / right the step, rests included, on the note of the new step nearest in pitch to
// the one selected (a rest: its empty slot); up / down the chord's notes and its empty slot by pitch (seq_chord_slots). The other types:
// over the hits, the squares, the nodes as they are drawn (seq_neighbour). Up past the top: the header (where the cog is: SEQ SETUP).
static void seq_nav(synth_ui_t *ui, seq_t *seq, ui_event_t e) {
    if (seq->how.mode != SEQ_MODE_LIST) {
        const int dx = e == UI_NAV_LEFT ? -1 : e == UI_NAV_RIGHT ? 1 : 0, dy = e == UI_NAV_UP ? -1 : e == UI_NAV_DOWN ? 1 : 0;
        const int k = seq_neighbour(seq, ui->cursor, dx, dy);
        if (k >= 0) { ui->cursor = k; ui->seq_voice = 0; ui->seq_touch++; }
        else if (dy < 0) ui->row = 0;
        return;
    }
    uint8_t voice[SEQ_CHORD], pitch[SEQ_CHORD];
    int n = seq_chord_slots(seq, ui->cursor, voice, pitch);
    const int v = seq_slot_voice(seq, ui->cursor, ui->seq_voice);
    int at = 0;
    while (at < n - 1 && voice[at] != v) at++;
    switch (e) {
        case UI_NAV_UP:
            if (at == 0) { ui->row = 0; return; }
            ui->seq_voice = voice[at - 1];
            break;
        case UI_NAV_DOWN:
            if (at == n - 1) return;
            ui->seq_voice = voice[at + 1];
            break;
        default: {
            const int was = pitch[at];
            ui->cursor = (ui->cursor + (e == UI_NAV_RIGHT ? 1 : -1) + seq->steps) % seq->steps;
            n = seq_chord_slots(seq, ui->cursor, voice, pitch);
            int best = -1;
            for (int i = 0; i < n; i++) {
                if (!seq->step[ui->cursor].note[voice[i]]) continue;    // a note, not the empty slot, when there is one
                const int d = pitch[i] > was ? pitch[i] - was : was - pitch[i];
                const int bd = best < 0 ? 0 : (pitch[best] > was ? pitch[best] - was : was - pitch[best]);
                if (best < 0 || d < bd) best = i;
            }
            ui->seq_voice = best >= 0 ? voice[best] : seq_slot_voice(seq, ui->cursor, 0);
            break;
        }
    }
    ui->seq_touch++;                                                 // the cursor by hand: the roll stays on it for a moment
}

// The rack's map is what is on screen, with a node's pie up.
static bool map_pie_up(const synth_ui_t *ui, const rack_t *rack) { return ui->in_rack && tab_kind(rack, ui->menu_tab) == TAB_RACK && scr_map_pie_open(ui); }
// ... or anything of a node's menu that takes its own events: its pie, the list of modules.
static bool map_menu_over(const synth_ui_t *ui, const rack_t *rack) {
    return map_pie_up(ui, rack) || (ui->in_rack && tab_kind(rack, ui->menu_tab) == TAB_RACK && scr_map_list_open(ui));
}

bool synth_ui_pie_open(const synth_ui_t *ui, const rack_t *rack) {
    if (map_pie_up(ui, rack)) return true;
    return !ui->menu_list && synth_ui_shows_seq(ui) && ui->row != 0 && (ui->seq_open == SEQ_MENU || ui->seq_open == SEQ_TOOLS);
}

// An event on an open pie (the step's menu, Tools): the joystick points, a turn goes round, a push picks, Back goes out a level.
static void seq_pie_event(synth_ui_t *ui, seq_t *seq, rack_t *rack, ui_event_t e) {
    const bool tools = ui->seq_open == SEQ_TOOLS;
    uint8_t slot[PIE_SLOTS];
    if (tools) seq_tools_pie(ui->pie_more, slot); else seq_menu_pie(seq, ui->pie_more, slot);
    unsigned mask = 0;
    for (int i = 0; i < PIE_SLOTS; i++) if (slot[i] != SQM_NONE) mask |= 1u << i;
    int at = ui->seq_item % PIE_SLOTS;
    if (!(mask >> at & 1u)) at = pie_next(mask, at, 1);
    const int point = e >= UI_POINT && e <= UI_POINT_LAST ? (int)(e - UI_POINT)
                      : e == UI_NAV_UP ? 0 : e == UI_NAV_RIGHT ? 2 : e == UI_NAV_DOWN ? 4 : e == UI_NAV_LEFT ? 6 : -1;
    const int turn = e == UI_DOWN || e == UI_RIGHT || e == UI_VALUE_INC ? 1 : e == UI_UP || e == UI_LEFT || e == UI_VALUE_DEC ? -1 : 0;
    ui->seq_item = (uint8_t)at;
    if (point >= 0) {                                       // (the stick towards no option: the nearest one)
        const int near = mask >> point & 1u ? point : e >= UI_POINT ? pie_nearest(mask, ui->pie_x, ui->pie_y) : -1;
        if (near >= 0) ui->seq_item = (uint8_t)near;
        return;
    }
    if (turn) { ui->seq_item = (uint8_t)pie_next(mask, at, turn); return; }
    if (e == UI_BACK) {
        if (ui->pie_more) { ui->pie_more = 0; ui->seq_item = tools ? 4 : 5; }                       // (back on More)
        else if (tools) { ui->seq_open = SEQ_MENU; ui->seq_item = 5; }                              // (on Tools)
        else ui->seq_open = SEQ_WALK;
        return;
    }
    const int pick = slot[at];
    if (pick == (tools ? STP_MORE : SQM_MORE) || pick == (tools ? STP_BACK : SQM_BACK)) {
        ui->pie_more = !ui->pie_more;
        ui->seq_item = ui->pie_more ? 0 : tools ? 4 : 5;                                           // (0, or the next with an option)
    } else if (!tools) seq_menu_run(ui, seq, rack, pick);
    else if (pick == STP_SCOPE) ui->seq_scope = (uint8_t)((ui->seq_scope + 1) % SQS_COUNT);
    else { ui->seq_tool = (uint8_t)pick; seq_tool_run(ui, seq, pick, ui->seq_scope); }
}

// An event on the SEQUENCER page, below its header. False: not the page's (a change of page).
static bool seq_event(synth_ui_t *ui, seq_t *seq, rack_t *rack, ui_event_t e) {
    if (ui->cursor >= seq->steps) ui->cursor = seq->steps - 1;
    const bool push = e == UI_LATCH || e == UI_SELECT;
    const int line = e == UI_NAV_UP || e == UI_UP ? -1 : e == UI_NAV_DOWN || e == UI_DOWN ? 1 : 0;
    const int turn = e == UI_NAV_LEFT || e == UI_LEFT || e == UI_VALUE_DEC ? -1 : e == UI_NAV_RIGHT || e == UI_RIGHT || e == UI_VALUE_INC ? 1 : 0;
    const bool point = e >= UI_POINT && e <= UI_POINT_LAST;
    if (!push && !line && !turn && !point && e != UI_BACK) return false;
    ui->latched = false;
    if (!ui->menu_list && (ui->seq_open == SEQ_MENU || ui->seq_open == SEQ_TOOLS)) { seq_pie_event(ui, seq, rack, e); return true; }
    if (point) return true;
    switch (ui->seq_open) {
        case SEQ_MENU: {
            uint8_t item[SQM_COUNT];
            const int n = seq_menu_items(seq, item);
            if (ui->seq_item >= n) ui->seq_item = 0;
            if (line) ui->seq_item = (uint8_t)((ui->seq_item + line + n) % n);
            else if (push) seq_menu_run(ui, seq, rack, item[ui->seq_item]);
            else if (e == UI_BACK) ui->seq_open = SEQ_WALK;
            return true;
        }
        case SEQ_TOOLS: {                                   // line 0 the scope, then the tools
            const int n = SQT_COUNT + 1;
            if (line) ui->seq_item = (uint8_t)((ui->seq_item + line + n) % n);
            else if (e == UI_BACK) ui->seq_open = SEQ_MENU, ui->seq_item = 0;
            else if (ui->seq_item == 0 && (turn || push)) ui->seq_scope = (uint8_t)((ui->seq_scope + (turn ? turn : 1) + SQS_COUNT) % SQS_COUNT);
            else if (push) { ui->seq_tool = (uint8_t)(ui->seq_item - 1); seq_tool_run(ui, seq, ui->seq_tool, ui->seq_scope); }
            return true;
        }
        case SEQ_SETUP: {
            uint8_t id[SQP_COUNT];
            const int n = seq_setup_ids(seq, id);
            if (ui->seq_item >= n) ui->seq_item = 0;
            if (line) ui->seq_item = (uint8_t)((ui->seq_item + line + n) % n);
            else if (turn) { seq_param_adjust(seq, (seq_param_id_t)id[ui->seq_item], turn); ui->seq_touch++; }
            else ui->seq_open = SEQ_WALK;                                  // Back, or a push: done
            if (ui->cursor >= seq->steps) ui->cursor = seq->steps - 1;
            return true;
        }
        case SEQ_CHORDS: {                                  // Root, Type, Inv: a turn writes the chord; a push writes it and closes
            if (line) ui->seq_item = (uint8_t)((ui->seq_item + line + 3) % 3);
            else if (turn) {
                if (ui->seq_item == 0) {
                    const int r = ui->chord_root + turn;
                    if (r >= SEQ_NOTE_MIN && r <= SEQ_NOTE_MAX) ui->chord_root = (uint8_t)r;
                } else if (ui->seq_item == 1) {
                    ui->chord_type = (uint8_t)((ui->chord_type + turn + SEQ_CHORD_TYPES) % SEQ_CHORD_TYPES);
                    if (ui->chord_inv >= seq_chord_tones(ui->chord_type)) ui->chord_inv = 0;
                } else {
                    const int tones = seq_chord_tones(ui->chord_type);
                    ui->chord_inv = (uint8_t)((ui->chord_inv + turn + tones) % tones);
                }
                seq_chord_set(seq, ui->cursor, ui->chord_root, ui->chord_type, ui->chord_inv);
                ui->seq_voice = seq_slot_voice(seq, ui->cursor, 0);
                ui->seq_touch++;
            } else {
                if (push) { seq_chord_set(seq, ui->cursor, ui->chord_root, ui->chord_type, ui->chord_inv); ui->seq_touch++; }
                ui->seq_open = SEQ_WALK;
            }
            return true;
        }
        case SEQ_EDIT: {
            const int n = seq_fields(seq);
            if (ui->seq_item >= n) ui->seq_item = 0;
            if (line) ui->seq_item = (uint8_t)((ui->seq_item + line + n) % n);
            else if (turn) seq_field_step(ui, seq, seq_field_at(seq, ui->seq_item), turn);
            else ui->seq_open = SEQ_WALK;                                  // Back, or a push: done
            if (ui->cursor >= seq->steps) ui->cursor = seq->steps - 1;
            return true;
        }
    }
    if (e == UI_BACK) return false;
    if (push) {
        ui->seq_open = SEQ_MENU; ui->seq_item = 0; ui->pie_more = 0;
        return true;
    }
    if (e == UI_VALUE_INC || e == UI_VALUE_DEC) { if (ui->row == SEQ_ROW_PIC) seq_field_step(ui, seq, SQF_NOTE, turn); return true; }
    if (e == UI_UP || e == UI_DOWN || e == UI_LEFT || e == UI_RIGHT) {       // encoder A: from step to step, in their order
        ui->row = SEQ_ROW_PIC;
        ui->cursor = seq_walk(seq, ui->cursor, line ? line : turn);
        ui->seq_voice = seq_slot_voice(seq, ui->cursor, 0);
        ui->seq_touch++;
        return true;
    }
    if (seq->how.mode == SEQ_MODE_CLASSIC && ui->seq_rec && !seq->running && (e == UI_NAV_UP || e == UI_NAV_DOWN)) {
        classic_skip(ui, seq, e == UI_NAV_UP);
        return true;
    }
    seq_nav(ui, seq, e);
    return true;
}

bool seq_page_event(synth_ui_t *ui, seq_t *seq, rack_t *rack, ui_event_t e) { return seq_event(ui, seq, rack, e); }

// PATTERNS page rows (PAT_ROW_*). Pat: stopped, the pattern is taken at once; running, it is picked to follow the playing one (the
// app hands it to the engine, which goes on to it at the pattern's end) -- not while the chain plays, which decides what follows.
static void handle_seq_pat(synth_ui_t *ui, seq_t *seq, int row, int dir) {
    seq_bank_t *b = ui->bank;
    if (!b || !b->pat) return;
    if (ui->seq_chain_cur >= b->chain_len) ui->seq_chain_cur = (uint8_t)(b->chain_len - 1);
    switch (row) {
        case PAT_ROW_PAT:
            if (!seq->running) {
                seq_bank_select(b, seq, (b->cur + dir + SEQ_PATTERNS) % SEQ_PATTERNS);
                if (ui->cursor >= seq->steps) ui->cursor = seq->steps - 1;
            } else if (!b->chain_on) {
                const int k = ((b->next >= 0 ? b->next : b->cur) + dir + SEQ_PATTERNS) % SEQ_PATTERNS;
                b->next = (int8_t)(k == b->cur ? -1 : k);
            }
            break;
        case PAT_ROW_CHAIN:
            b->chain_on ^= 1;
            b->chain_pos = (uint8_t)(b->chain_len - 1);              // (running: its first entry follows the playing pattern)
            b->next = -1;
            break;
        case PAT_ROW_LEN: {
            const int len = b->chain_len + dir;
            if (len < 1 || len > SEQ_CHAIN_MAX) break;
            if (dir > 0) b->chain[len - 1] = b->cur;                 // a new entry: the pattern shown
            b->chain_len = (uint8_t)len;
            if (b->chain_pos >= len) b->chain_pos = 0;
            if (ui->seq_chain_cur >= len) ui->seq_chain_cur = (uint8_t)(len - 1);
            break;
        }
        case PAT_ROW_SLOT: ui->seq_chain_cur = (uint8_t)((ui->seq_chain_cur + dir + b->chain_len) % b->chain_len); break;
        case PAT_ROW_IS:   b->chain[ui->seq_chain_cur] = (uint8_t)((b->chain[ui->seq_chain_cur] + dir + SEQ_PATTERNS) % SEQ_PATTERNS); break;
    }
}

const char *seq_pat_row_text(const synth_ui_t *ui, const seq_t *seq, int row, char *val, int n) {
    static const char *const label[PAT_ROWS] = {"Pat", "Chain", "Len", "Slot", "Is"};
    const seq_bank_t *b = ui->bank;
    val[0] = 0;
    if (!b || row < 1 || row > PAT_ROWS) return "?";
    const int slot = ui->seq_chain_cur < b->chain_len ? ui->seq_chain_cur : b->chain_len - 1;
    switch (row) {
        case PAT_ROW_PAT:
            if (seq->running && !b->chain_on && b->next >= 0) snprintf(val, (size_t)n, "%d >%d", b->cur + 1, b->next + 1);
            else snprintf(val, (size_t)n, "%d", b->cur + 1);
            break;
        case PAT_ROW_CHAIN: snprintf(val, (size_t)n, "%s", b->chain_on ? "On" : "Off"); break;
        case PAT_ROW_LEN:   snprintf(val, (size_t)n, "%d", b->chain_len); break;
        case PAT_ROW_SLOT:  snprintf(val, (size_t)n, "%d/%d", slot + 1, b->chain_len); break;
        default:            snprintf(val, (size_t)n, "%d", b->chain[slot] + 1); break;
    }
    return label[row - 1];
}

// A column knob on the SEQUENCER page: Note, Len, Vel, Prob of the cursor's step, over the knob's travel. When the cursor (or the
// chord's voice) has changed, every knob is referenced where it stands (the one that reports: where it reports from) and must move
// SEQ_KNOB_HYST away before it writes: a knob at rest, or its noise, never changes the step just selected.
static bool seq_knob(synth_ui_t *ui, seq_t *seq, int k, int value) {
    if (ui->cursor >= seq->steps) ui->cursor = seq->steps - 1;
    if (ui->seq_knob_key != (int16_t)(ui->cursor * SEQ_CHORD + ui->seq_voice % SEQ_CHORD + 1))   // (the Note knob that just emptied its voice stays on it)
        ui->seq_voice = seq_slot_voice(seq, ui->cursor, ui->seq_voice);
    const int16_t key = (int16_t)((ui->cursor * SEQ_CHORD + ui->seq_voice % SEQ_CHORD) + 1);
    if (ui->seq_knob_key != key) {
        ui->seq_knob_key = key;
        ui->seq_knob_live = 0;
        for (int i = 0; i < SYNTH_UI_COL_KNOBS; i++) ui->seq_knob_ref[i] = (int16_t)(i == k ? value : ui->knob_val[i]);
    }
    if (!(ui->seq_knob_live >> k & 1)) {
        if (ui->seq_knob_ref[k] < 0) { ui->seq_knob_ref[k] = (int16_t)value; return false; }     // first seen: this is where it stands
        const int moved = value - ui->seq_knob_ref[k];
        if (moved > -SEQ_KNOB_HYST && moved < SEQ_KNOB_HYST) return false;
        ui->seq_knob_live |= (uint8_t)(1 << k);
    }
    if (!seq_set_norm(seq, ui->cursor, ui->seq_voice % SEQ_CHORD, (seq_knob_t)k, (float)value / INPUT_VALUE_MAX)) return false;
    ui->seq_touch++;                                                        // the step, by hand: the roll stays on it for a moment
    return true;
}

bool seq_page_knob(synth_ui_t *ui, seq_t *seq, int k, int value) { return seq_knob(ui, seq, k, value); }

// Motion sequencer rows. Page 1 (MOTION): 1 Lane, 2 Step, 3 Val, 4 On.  Page 2 (LANE): 1 Lane, 2 Tgt, 3 Mode, 4 Pol, 5 Dpth.
// Returns true when the sound changed (lane data is sent live; a new target or depth rebuilds the graph inside audio_set_params).
static bool handle_ms(synth_ui_t *ui, rack_t *rack, const seq_t *seq, int slot, graph_t graph, int row, int dir) {
    ms_lane_t *l = &rack_ms(rack, slot)->lane[ui->ms_lane];
    if (row == 1) { ui->ms_lane = (ui->ms_lane + dir + MS_LANES) % MS_LANES; return false; }
    if (graph == GRAPH_MS_STEPS) {
        const int n = seq_motion_steps(seq);
        switch (row) {
            case 2: ui->ms_step = (ui->ms_step + dir + n) % n; return false;
            case 3: return rack_ms_adjust_step(l, ui->ms_step, dir);
            default: rack_ms_toggle_step(l, ui->ms_step); return true;
        }
    }
    switch (row) {
        case 2: rack_ms_cycle_target(rack, slot, ui->ms_lane, dir); return true;
        case 3: l->linear ^= 1; return true;
        case 4: l->bipolar ^= 1; return true;
        default: return rack_ms_depth_adjust(rack, slot, l, dir);
    }
}

// SAMPLES tab: 1 File (highlight in the library), 2 Tgt (0 = a new sampler, k = the k-th sampler in the rack), 3 Assign, 4 Scan.
// EG page 1 rows: 1 Pt, 2 Time, 3 Lvl, 4 Crv (of the selected point).
static bool handle_eg(synth_ui_t *ui, rack_t *rack, int slot, int row, int dir) {
    if (row == 1) { ui->eg_pt = (ui->eg_pt + dir + 4) % 4; return false; }
    return rack_mparam_adjust(&rack->slot[slot], 3 * ui->eg_pt + (row - 2), dir);
}

/* ---------------- page rows: one step, absolute (knob) and macros ---------------- */

// One step (dir = +1 / -1) of the parameter on row `row` (1-based) of a page. Returns true when a sound value changed.
static bool page_row_step(synth_ui_t *ui, synth_params_t *params, seq_t *seq, rack_t *rack, const page_t *pg, int row, int dir) {
    if (pg->slot != GLOBAL_PAGE && pg->graph == GRAPH_EG) {
        return handle_eg(ui, rack, pg->slot, row, dir);
    } else if (pg->slot != GLOBAL_PAGE && (pg->graph == GRAPH_MS_STEPS || pg->graph == GRAPH_MS_LANE)) {
        if (ui->ms_step >= seq_motion_steps(seq)) ui->ms_step = seq_motion_steps(seq) - 1;
        return handle_ms(ui, rack, seq, pg->slot, pg->graph, row, dir);
    } else if (pg->slot != GLOBAL_PAGE) {
        rack_slot_t *sl = &rack->slot[pg->slot];
        const int prm = pg->params[row - 1];
        if (prm == PRM_RESET || prm == PRM_EDIT) return false;                              // (buttons: Enter)
        if (prm == PRM_TGT)  { rack_cycle_target(rack, pg->slot, dir); return true; }       // audio_set_params rebuilds the graph
        if (prm == PRM_TPRM) { rack_cycle_param(rack, pg->slot, dir);  return true; }
        if (prm == rack_depth_index((module_type_t)sl->type)) return rack_depth_adjust(rack, pg->slot, dir);     // Dpth: in the target's unit
        const bool changed = rack_mparam_adjust(sl, prm, dir);
        if (sl->type == MOD_SAMPLER) {                  // keep File and Slc inside what exists
            const int files = audio_sample_count();
            if (sl->v[MP_SM_FILE] > (float)files) sl->v[MP_SM_FILE] = (float)files;
            audio_sample_info_t in;
            const int f = (int)sl->v[MP_SM_FILE] - 1;
            const int slices = (f >= 0 && audio_sample_info(f, &in)) ? in.slices : 0;
            if (sl->v[MP_SM_SLICE] > (float)slices) sl->v[MP_SM_SLICE] = (float)slices;
        }
        return changed;
    } else if (graph_is_fm(pg->graph)) {                 // FM pages: the patch's values (live), Patch and Vol
        fm_row_t r;
        if (!fm_page_row(ui, pg, row, &r)) return false;
        if (r.cfg >= 0) {
            const cfg_effect_t fx = synth_config_adjust(&rack->cfg, (cfg_param_id_t)r.cfg, dir);
            if (fx == CFG_REBUILD) ui->rebuild = true;
            return fx == CFG_LIVE;
        }
        return dx7_value_adjust(&rack->cfg.fm, r.op, r.v, dir);
    } else if (pg->graph == GRAPH_SEQ) {                                  // (its events are seq_event's)
        return false;
    } else if (pg->graph == GRAPH_SEQ_PAT) {
        handle_seq_pat(ui, seq, row, dir);
        return false;
    } else if (pg->graph == GRAPH_SEQ_CFG) {
        const bool changed = seq_param_adjust(seq, (seq_param_id_t)pg->params[row - 1], dir);
        if (ui->cursor >= seq->steps) ui->cursor = seq->steps - 1;
        return changed;
    }
    return param_adjust(params, (param_id_t)pg->params[row - 1], dir) != 0;
}

// A knob sets a parameter by position. Most parameters only know "one step up / down", so the range is measured by walking to both
// ends (silent: the audio only sees the final value) and then walking back to the step that matches the knob position. Values that can
// be read and written as 0..1 (the FM values, dx7.h) are driven exactly instead: reading them never changes them.
typedef bool (*step_fn)(void *ctx, int dir);
#define KNOB_MAX_STEPS 512

typedef struct {
    step_fn f; void *ctx;                                   // walked one step at a time ...
    float (*get)(void *ctx); bool (*set)(void *ctx, float x); int steps;   // ... or, when get is set: 0..1 over `steps` positions
} knob_drv_t;

static int knob_index(int value, int total) {
    const int idx = (int)((long)value * (total + 1) / (INPUT_VALUE_MAX + 1));
    return idx > total ? total : idx;
}

static void knob_set(const knob_drv_t *d, int value) {
    if (d->get) { if (d->steps > 0) d->set(d->ctx, (float)knob_index(value, d->steps) / (float)d->steps); return; }
    int total = 0;
    for (int i = 0; i < KNOB_MAX_STEPS && d->f(d->ctx, -1); i++) {}
    while (total < KNOB_MAX_STEPS && d->f(d->ctx, +1)) total++;
    if (total == 0) return;
    const int idx = knob_index(value, total);
    for (int i = total; i > idx; i--) d->f(d->ctx, -1);
}

// Measures a parameter without changing it: returns its current step index (0 = min) and puts the number of steps from min to max in *total.
// A walked parameter goes to the bottom, up to the top, and back down to where it was.
static int knob_measure(const knob_drv_t *d, int *total) {
    if (d->get) { *total = d->steps; return (int)(d->get(d->ctx) * (float)d->steps + 0.5f); }
    int down = 0, up = 0;
    while (down < KNOB_MAX_STEPS && d->f(d->ctx, -1)) down++;
    while (up < KNOB_MAX_STEPS && d->f(d->ctx, +1)) up++;
    for (int i = up; i > down; i--) d->f(d->ctx, -1);
    *total = up;
    return down;
}

// An FM value (dx7.h), driven exactly.
typedef struct { dx7_patch_t *p; int op, v; } fm_ctx_t;
static float fm_get(void *c) { const fm_ctx_t *x = c; return dx7_value_get(x->p, x->op, x->v); }
static bool  fm_set(void *c, float v) { const fm_ctx_t *x = c; return dx7_value_set(x->p, x->op, x->v, v); }
static knob_drv_t fm_drv(fm_ctx_t *c) { return (knob_drv_t){NULL, c, fm_get, fm_set, dx7_value_steps(c->op, c->v)}; }

// Continuous parameters (user 2026-10-07): a linear / logarithmic module or global parameter is driven exactly over the knob's whole resolution
// (rack_mparam_set_norm / param_set_norm, rounded to the decimals shown) instead of walked in its 0.05 steps. Not the modulation depth (in its
// target's unit), not the sampler's slice (the page keeps it inside the file's slices).
#define KNOB_CONT_STEPS INPUT_VALUE_MAX
typedef struct { rack_slot_t *s; int i; synth_params_t *p; int id; } cont_ctx_t;
static float cont_get(void *c) { const cont_ctx_t *x = c; return x->s ? rack_mparam_norm(x->s, x->i) : param_norm(x->p, (param_id_t)x->id); }
static bool  cont_set(void *c, float n) { const cont_ctx_t *x = c; return x->s ? rack_mparam_set_norm(x->s, x->i, n) : param_set_norm(x->p, (param_id_t)x->id, n); }
static knob_drv_t cont_drv(cont_ctx_t *c) { return (knob_drv_t){NULL, c, cont_get, cont_set, KNOB_CONT_STEPS}; }

typedef struct { fm_ctx_t fm; cont_ctx_t cont; } drv_ctx_t;   // what an exact driver points at (one of them)

static bool module_continuous(const rack_slot_t *s, int i) {
    const module_type_t t = (module_type_t)s->type;
    return rack_mparam_is_continuous(t, i) && i != rack_depth_index(t) && !(t == MOD_SAMPLER && i == MP_SM_SLICE);
}

// Knob bookkeeping. `key` identifies what the knob drives.
// Returns true when the event should be applied. For col knobs (knob < SYNTH_UI_COL_KNOBS): catch mode — the knob is
// ignored until it crosses the current parameter value; once caught it applies normally. knob_catch_dir is 0 when caught.
static bool knob_new_position(synth_ui_t *ui, int knob, int key, int value) {
    const int pos = value;                              // the whole resolution: continuous parameters use it (the noise is filtered by the HAL)
    const bool key_changed = ui->knob_key[knob] != key;
    if (!key_changed && ui->knob_pos[knob] == pos) return false;
    ui->knob_key[knob] = key; ui->knob_pos[knob] = pos;
    if (knob >= SYNTH_UI_CATCH_KNOBS) return true;     // macro / volume knobs: no catch (R1..R3: their slots catch)
    if (key_changed) ui->knob_catch_dir[knob] = 127;   // new parameter: force re-catch (sentinel, resolved on first step_fn call)
    return true;
}

// Rows a knob may drive: plain values. Not the ones that select or cycle (targets, motion / sequencer step editors, FM patch, sample file).
static bool row_is_knobbable(const rack_t *rack, const page_t *pg, int row) {
    if (graph_is_fm(pg->graph)) {                        // not Patch (a walk would load every patch)
        fm_row_t r;
        return fm_page_row(NULL, pg, row, &r) && r.cfg != CFGP_PATCH;
    }
    if (pg->graph == GRAPH_SEQ || pg->graph == GRAPH_SEQ_PAT || pg->graph == GRAPH_MS_STEPS || pg->graph == GRAPH_MS_LANE) return false;
    if (pg->graph == GRAPH_EG && row == 1) return false;
    if (pg->slot == GLOBAL_PAGE) return true;
    const int prm = pg->params[row - 1];
    return prm != PRM_TGT && prm != PRM_TPRM && prm != PRM_RESET && prm != PRM_EDIT && !(rack->slot[pg->slot].type == MOD_SAMPLER && prm == MP_SM_FILE);
}

bool synth_ui_knobs_on_screen(const synth_ui_t *ui, const rack_t *rack) {
    if (ui->in_rack) return false;
    page_t pg;
    get_page(ui, rack, ui->page, &pg);
    return pg.graph == GRAPH_SEQ;
}

// K1..K4 play macros 1..4 (the user, 2026-11-27: the knobs no longer drive the page's rows), but on the sequencer's step page, where
// they set the step's values.
bool synth_ui_knob_row(synth_ui_t *ui, synth_params_t *params, seq_t *seq, rack_t *rack, int row, int value) {
    if (row < 1 || row > SYNTH_UI_COL_KNOBS) return false;
    ui->knob_val[row - 1] = value;
    if (synth_ui_knobs_on_screen(ui, rack)) return seq_knob(ui, seq, row - 1, value);
    return synth_ui_macro_row(ui, params, seq, rack, row, row - 1, value);
}

static bool volume_step(void *c, int dir) { return synth_config_adjust(&((rack_t *)c)->cfg, CFGP_VOLUME, dir) != CFG_UNCHANGED; }

bool synth_ui_set_volume(synth_ui_t *ui, rack_t *rack, int value) {
    if (!knob_new_position(ui, SYNTH_UI_KNOB_VOLUME, 0, value)) return false;
    const knob_drv_t d = {volume_step, rack, NULL, NULL, 0};
    knob_set(&d, value);
    return true;
}

/* Targets: a parameter a knob drives besides the page rows (macro_t), through a mapping (mapping_t: Min / Max / curve, core/curves.h).
 * Shift / Mod + a knob can drive one (core/modifiers.h); a macro drives up to SYNTH_UI_MACRO_DESTS of them at once. A module is referred to
 * by its id, so a target survives inserting modules and does nothing once its module is gone. A macro's destination can be another
 * macro (MACRO_MACRO): driving it sets that macro's position and moves its own destinations (framework/control/macro.h). */

static void macro_clear(macro_t *m) { m->kind = MACRO_NONE; m->id = 0; m->prm = 0; }

// The machine has one UI: a macro target reaches the macros through it (set by macros_default, which synth_ui_init calls).
static synth_ui_t *s_ui;

typedef struct { synth_params_t *params; seq_t *seq; rack_t *rack; macro_t m; int slot; } macro_ctx_t;
static bool macro_target_step(macro_ctx_t *x, int dir);
static bool macro_step(void *c, int dir) {
    macro_ctx_t *x = c;
    switch (x->m.kind) {
        case MACRO_MACRO:  return macro_target_step(x, dir);
        case MACRO_MODULE:
            if (x->m.prm == rack_depth_index((module_type_t)x->rack->slot[x->slot].type)) return rack_depth_adjust(x->rack, x->slot, dir);
            return rack_mparam_adjust(&x->rack->slot[x->slot], x->m.prm, dir);
        case MACRO_GLOBAL: return param_adjust(x->params, (param_id_t)x->m.prm, dir) != 0;
        case MACRO_SEQ:    return seq_param_adjust(x->seq, (seq_param_id_t)x->m.prm, dir);
        case MACRO_CFG:    return synth_config_adjust(&x->rack->cfg, (cfg_param_id_t)x->m.prm, dir) != CFG_UNCHANGED;
        case MACRO_FM:     return dx7_value_adjust(&x->rack->cfg.fm, x->m.id, x->m.prm, dir);
        default:           return false;
    }
}

// Ready to step: the module's slot looked up. False when there is nothing to drive.
static bool target_ctx(synth_params_t *params, seq_t *seq, rack_t *rack, const macro_t *m, macro_ctx_t *c) {
    *c = (macro_ctx_t){params, seq, rack, *m, RACK_NONE};
    if (m->kind == MACRO_NONE) return false;
    if (m->kind == MACRO_MODULE && (c->slot = rack_find(rack, m->id)) == RACK_NONE) return false;
    if (m->kind == MACRO_FM && !dx7_value_valid(m->id, m->prm)) return false;
    if (m->kind == MACRO_MACRO && (!s_ui || mac_of(m) < 0)) return false;
    return true;
}

// A macro as a target, driven exactly: its position (measured when not known), set through every destination it has.
static bool dest_set(void *env, const ctl_target_t *t, float v);
static float macro_get(void *c) {
    macro_ctx_t *x = c;
    const float p = s_ui->macro[x->m.prm].pos;
    if (p >= 0.0f) return p;
    const int pct = synth_ui_macro_pos(s_ui, x->params, x->seq, x->rack, x->m.prm, false);
    return pct < 0 ? 0.0f : (float)pct / 100.0f;
}
static bool macro_set(void *c, float n) { macro_ctx_t *x = c; return mac_apply(s_ui->macro, curves_bank(), x->m.prm, n, dest_set, x); }
static bool macro_target_step(macro_ctx_t *x, int dir) {      // one step: 1 %
    const int p = ctl_pct(macro_get(x)) + dir;
    return p >= 0 && p <= 100 && macro_set(x, (float)p / 100.0f);
}

// A target's knob driver: exact for an FM value, a continuous parameter and a macro, walking otherwise.
static knob_drv_t target_drv(macro_ctx_t *c, drv_ctx_t *dc) {
    if (c->m.kind == MACRO_MACRO) return (knob_drv_t){NULL, c, macro_get, macro_set, KNOB_CONT_STEPS};
    if (c->m.kind == MACRO_FM) { dc->fm = (fm_ctx_t){&c->rack->cfg.fm, c->m.id, c->m.prm}; return fm_drv(&dc->fm); }
    if (c->m.kind == MACRO_MODULE && module_continuous(&c->rack->slot[c->slot], c->m.prm)) {
        dc->cont = (cont_ctx_t){&c->rack->slot[c->slot], c->m.prm, NULL, 0};
        return cont_drv(&dc->cont);
    }
    if (c->m.kind == MACRO_GLOBAL && param_is_continuous((param_id_t)c->m.prm)) {
        dc->cont = (cont_ctx_t){NULL, 0, c->params, c->m.prm};
        return cont_drv(&dc->cont);
    }
    return (knob_drv_t){macro_step, c, NULL, NULL, 0};
}

static int target_key(const macro_t *m) { return 0x100000 | m->kind << 16 | m->id << 8 | m->prm; }   // never a page knob's key

// A kit value (a pad's, an FX module's, a pattern's field) driven exactly through the quick pages' own get and set; what changed is left in
// ui->joy_apply for the app to tell the engine (QP_PAD: the pad ui->qp_pad, QP_FX).
typedef struct { synth_ui_t *ui; synth_params_t *params; seq_t *seq; rack_t *rack; ctl_target_t t; } kit_ctx_t;
static float kit_get(void *c) { kit_ctx_t *x = c; const float n = qpage_ui_norm(x->ui, x->params, x->seq, x->rack, &x->t); return n < 0.0f ? 0.0f : n; }
static bool kit_set(void *c, float n) {
    kit_ctx_t *x = c;
    const int flags = qpage_ui_set(x->ui, x->params, x->seq, x->rack, &x->t, n);
    x->ui->joy_apply |= (uint8_t)(flags & (QP_PAD | QP_FX));
    return flags != 0;
}

// Sets a driven value to n (0..1 of its range): exact values directly, walked ones to the nearest step from where they are.
static void drv_set_norm(const knob_drv_t *d, float n) {
    if (n < 0.0f) n = 0.0f;
    if (n > 1.0f) n = 1.0f;
    if (d->get) { d->set(d->ctx, n); return; }
    int total;
    const int cur = knob_measure(d, &total);
    const int idx = (int)(n * (float)total + 0.5f);
    for (int i = cur; i < idx; i++) d->f(d->ctx, +1);
    for (int i = cur; i > idx; i--) d->f(d->ctx, -1);
}

// The catch of a mapped target, in knob positions: caught when the knob's output lands on the current step, or once the knob crossed the
// first position that maps to the current value (prev: the last way to turn, 127 = unknown). Returns the way to turn, 0 = caught.
static int mapped_catch_dir(const mapping_t *mp, int value, int cur, int total, int prev) {
    if (total <= 0) return 0;
    const int out = (int)(mapping_apply(mp, (float)value / INPUT_VALUE_MAX) * (float)total + 0.5f);
    if (out == cur) return 0;
    const int kp = value * (MAPPING_POSITIONS - 1) / INPUT_VALUE_MAX;
    const int tp = mapping_inverse(mp, (float)cur / (float)total);
    const int dir = kp > tp ? -1 : 1;
    if (prev != 127 && prev != 0 && prev != dir) return 0;
    return dir;
}

// A col knob on a mapped target: the catch (Catch mode), then the value. False while not caught.
static bool col_knob_mapped(synth_ui_t *ui, const rack_t *rack, int k, int value, const knob_drv_t *d, const mapping_t *mp) {
    if (rack->cfg.knob_mode) ui->knob_catch_dir[k] = 0;
    else if (ui->knob_catch_dir[k] != 0) {
        int total;
        const int cur = knob_measure(d, &total);
        ui->knob_catch_dir[k] = (int8_t)mapped_catch_dir(mp, value, cur, total, ui->knob_catch_dir[k]);
        if (ui->knob_catch_dir[k] != 0) return false;
    }
    drv_set_norm(d, mapping_apply(mp, (float)value / INPUT_VALUE_MAX));
    ui->knob_cur[k] = -2;
    return true;
}

bool synth_ui_knob_row_target(synth_ui_t *ui, synth_params_t *params, seq_t *seq, rack_t *rack, int row, const mapping_t *mp, int value) {
    if (row < 1 || row > SYNTH_UI_COL_KNOBS) return false;
    const int k = row - 1;
    ui->knob_val[k] = value;
    macro_ctx_t c;
    if (!target_ctx(params, seq, rack, &mp->t, &c)) return false;
    if (!knob_new_position(ui, k, target_key(&mp->t), value)) return false;
    drv_ctx_t fc;
    const knob_drv_t d = target_drv(&c, &fc);
    return col_knob_mapped(ui, rack, k, value, &d, mp);
}

bool synth_ui_r_knob(synth_ui_t *ui, synth_params_t *params, seq_t *seq, rack_t *rack, int k, const macro_t *t, int value) {
    if (k < 0 || k >= SYNTH_UI_R_KNOBS) return false;
    const int kk = SYNTH_UI_COL_KNOBS + k;
    ui->knob_val[kk] = value;
    const mapping_t mp = ctl_map_plain(*t);
    macro_ctx_t c;
    if (!target_ctx(params, seq, rack, &mp.t, &c)) return false;
    if (!knob_new_position(ui, kk, target_key(&mp.t), value)) return false;
    drv_ctx_t fc;
    const knob_drv_t d = target_drv(&c, &fc);
    return col_knob_mapped(ui, rack, kk, value, &d, &mp);
}

bool synth_ui_r_knob_caught(const synth_ui_t *ui, const rack_t *rack, int k, float *knob) {
    const int kk = SYNTH_UI_COL_KNOBS + k;
    if (knob) *knob = k >= 0 && k < SYNTH_UI_R_KNOBS && ui->knob_val[kk] >= 0 ? (float)ui->knob_val[kk] / (float)INPUT_VALUE_MAX : -1.0f;
    if (k < 0 || k >= SYNTH_UI_R_KNOBS) return false;
    return rack->cfg.knob_mode || (ui->knob_val[kk] >= 0 && ui->knob_catch_dir[kk] == 0);
}

bool synth_ui_knob_target(synth_ui_t *ui, synth_params_t *params, seq_t *seq, rack_t *rack, int knob, const mapping_t *mp, int value) {
    macro_ctx_t c;
    if (knob < SYNTH_UI_COL_KNOBS || knob >= SYNTH_UI_KNOBS || !target_ctx(params, seq, rack, &mp->t, &c)) return false;
    if (!knob_new_position(ui, knob, target_key(&mp->t), value)) return false;
    drv_ctx_t fc;
    const knob_drv_t d = target_drv(&c, &fc);
    drv_set_norm(&d, mapping_apply(mp, (float)value / INPUT_VALUE_MAX));
    return true;
}

bool synth_ui_target_step(synth_params_t *params, seq_t *seq, rack_t *rack, const macro_t *m, int n) {
    macro_ctx_t c;
    if (!target_ctx(params, seq, rack, m, &c)) return false;
    bool changed = false;
    for (int i = 0; i < (n < 0 ? -n : n) && i < KNOB_MAX_STEPS; i++) changed |= macro_step(&c, n < 0 ? -1 : 1);
    return changed;
}

float synth_ui_target_norm(synth_params_t *params, seq_t *seq, rack_t *rack, const macro_t *m) {
    macro_ctx_t c;
    drv_ctx_t fc;
    if (!target_ctx(params, seq, rack, m, &c)) return -1.0f;
    const knob_drv_t d = target_drv(&c, &fc);
    int total;
    const int cur = knob_measure(&d, &total);
    return total > 0 ? (float)cur / (float)total : 0.0f;
}

float synth_ui_target_peek(synth_params_t *params, seq_t *seq, rack_t *rack, const macro_t *m) {
    macro_ctx_t c;
    drv_ctx_t fc;
    if (!target_ctx(params, seq, rack, m, &c)) return -1.0f;
    const knob_drv_t d = target_drv(&c, &fc);
    return d.get ? d.get(d.ctx) : -1.0f;
}

int synth_ui_target_reset(synth_params_t *params, seq_t *seq, rack_t *rack, const macro_t *m) {
    (void)seq;
    switch (m->kind) {
        case MACRO_MODULE: {
            const int slot = rack_find(rack, m->id);
            return slot == RACK_NONE ? -1 : rack_mparam_reset(&rack->slot[slot], m->prm) ? 1 : 0;
        }
        case MACRO_GLOBAL: return param_reset(params, (param_id_t)m->prm) ? 1 : 0;
        default:           return -1;
    }
}

void synth_ui_target_short(const rack_t *rack, const macro_t *m, char *out, int n) {
    out[0] = 0;
    switch (m->kind) {
        case MACRO_GLOBAL: snprintf(out, (size_t)n, "%s", param_label((param_id_t)m->prm)); break;
        case MACRO_FM:     if (dx7_value_valid(m->id, m->prm)) snprintf(out, (size_t)n, "%s", dx7_value_label(m->id, m->prm)); break;
        case MACRO_MODULE: {
            const int slot = rack_find(rack, m->id);
            if (slot != RACK_NONE) snprintf(out, (size_t)n, "%s", rack_slot_mparam_label(&rack->slot[slot], m->prm));
            break;
        }
        default: {
            char name[24];
            if (synth_ui_target_describe(NULL, NULL, rack, m, name, sizeof name, NULL, 0)) snprintf(out, (size_t)n, "%s", name);
            break;
        }
    }
}

bool synth_ui_target_describe(const synth_params_t *params, const seq_t *seq, const rack_t *rack, const macro_t *m, char *name, int nn, char *value, int nv) {
    if (qpage_kit_kind(m->kind)) {                      // a kit value (the joystick's on the pads): the quick pages' own words
        char v[24];
        return s_ui && qpage_ui_name(s_ui, (synth_params_t *)params, (seq_t *)seq, (rack_t *)rack, m, name, nn, value ? value : v, value ? nv : (int)sizeof v);
    }
    switch (m->kind) {
        case MACRO_MODULE: {
            const int slot = rack_find(rack, m->id);
            if (slot == RACK_NONE) return false;
            const module_type_t t = (module_type_t)rack->slot[slot].type;
            char nm[8];
            rack_slot_name(rack, slot, nm, sizeof nm);
            snprintf(name, (size_t)nn, "%s %s", nm, rack_mparam_label(t, m->prm));
            if (!value) return true;
            if (m->prm == rack_depth_index(t)) rack_depth_format(rack, slot, value, nv);
            else rack_mparam_format(&rack->slot[slot], m->prm, value, nv);
            return true;
        }
        case MACRO_GLOBAL:
            snprintf(name, (size_t)nn, "%s", param_label((param_id_t)m->prm));
            if (value) param_format(params, (param_id_t)m->prm, value, (size_t)nv);
            return true;
        case MACRO_SEQ:
            snprintf(name, (size_t)nn, "%s", seq_param_label((seq_param_id_t)m->prm));
            if (value) seq_param_format(seq, (seq_param_id_t)m->prm, value, (size_t)nv);
            return true;
        case MACRO_CFG:
            snprintf(name, (size_t)nn, "%s", synth_config_label((cfg_param_id_t)m->prm));
            if (value) synth_config_format(&rack->cfg, (cfg_param_id_t)m->prm, value, (size_t)nv);
            return true;
        case MACRO_FM:
            if (!dx7_value_valid(m->id, m->prm)) return false;
            if (m->id == DX7_GLOBAL_OP) snprintf(name, (size_t)nn, "FM %s", dx7_value_label(m->id, m->prm));
            else                        snprintf(name, (size_t)nn, "OP%d %s", m->id + 1, dx7_value_label(m->id, m->prm));
            if (value) dx7_value_format(&rack->cfg.fm, m->id, m->prm, value, (size_t)nv);
            return true;
        case MACRO_MACRO: {
            const int k = mac_of(m);
            if (k < 0) return false;
            snprintf(name, (size_t)nn, "M%d", k + 1);
            if (!value) return true;
            if (s_ui && s_ui->macro[k].pos >= 0.0f) snprintf(value, (size_t)nv, "%d%%", ctl_pct(s_ui->macro[k].pos));
            else snprintf(value, (size_t)nv, "--");
            return true;
        }
        default: return false;
    }
}

bool synth_ui_target_at_cursor(const synth_ui_t *ui, const rack_t *rack, macro_t *out) {
    macro_clear(out);
    if (ui->in_rack) {                                  // the SOUND / MACHINE tab's settings: one that changes live (not Type, Voices: they rebuild)
        const tab_t t = tab_kind(rack, ui->menu_tab);
        if (t == TAB_RACK) return synth_ui_node_target(ui, rack, out);   // ... the map: a node page's value row
        if (t != TAB_SOUND && t != TAB_MACHINE && t != TAB_PRESET) return false;
        const int id = t == TAB_SOUND ? scr_general_setting(ui->row) : t == TAB_PRESET ? scr_play_setting(ui->row) : scr_machine_setting(ui->row);
        if (id < 0 || id == CFGP_TYPE || id == CFGP_VOICES) return false;
        *out = (macro_t){MACRO_CFG, 0, (uint8_t)id};
        return true;
    }
    page_t pg;
    get_page(ui, rack, ui->page, &pg);
    const int row = ui->row;
    if (row < 1 || row > pg.count || !row_is_knobbable(rack, &pg, row)) return false;
    return ui_page_row_target(ui, rack, &pg, row, out);
}

bool ui_page_row_target(const synth_ui_t *ui, const rack_t *rack, const page_t *pg, int row, macro_t *out) {
    if (row < 1 || row > pg->count) return false;
    fm_row_t r;
    if (graph_is_fm(pg->graph)) {
        if (!fm_page_row(ui, pg, row, &r)) return false;
        *out = r.cfg >= 0 ? (macro_t){MACRO_CFG, 0, (uint8_t)r.cfg} : (macro_t){MACRO_FM, (uint8_t)r.op, (uint8_t)r.v};
    } else if (pg->slot != GLOBAL_PAGE) {
        *out = (macro_t){MACRO_MODULE, rack->slot[pg->slot].id, (uint8_t)(pg->graph == GRAPH_EG ? 3 * ui->eg_pt + (row - 2) : pg->params[row - 1])};
    } else if (pg->graph == GRAPH_SEQ_CFG) *out = (macro_t){MACRO_SEQ, 0, (uint8_t)pg->params[row - 1]};
    else                                   *out = (macro_t){MACRO_GLOBAL, 0, (uint8_t)pg->params[row - 1]};
    return true;
}

/* ---------------- macros: one knob, several destinations (framework/control/macro.h) ---------------- */

static bool same_target(const macro_t *a, const macro_t *b) { return ctl_target_same(a, b); }

// What the library's macros call for a destination that is not a macro: the target set to v (0..1 of its range) through its driver.
// env: a macro_ctx_t (its params, seq, rack).
static bool dest_set(void *env, const ctl_target_t *t, float v) {
    const macro_ctx_t *e = env;
    macro_ctx_t c;
    drv_ctx_t fc;
    if (!target_ctx(e->params, e->seq, e->rack, t, &c)) return false;
    const knob_drv_t d = target_drv(&c, &fc);
    drv_set_norm(&d, v);
    return true;
}

static float knob_pos(int value) { return (float)value / INPUT_VALUE_MAX; }

bool synth_ui_target_set(synth_params_t *params, seq_t *seq, rack_t *rack, const macro_t *m, float x) {
    macro_ctx_t env = {params, seq, rack, {0, 0, 0}, RACK_NONE};
    return dest_set(&env, m, x);
}

bool synth_ui_macro(synth_ui_t *ui, synth_params_t *params, seq_t *seq, rack_t *rack, int knob, int k, int value) {
    if (k < 0 || k >= SYNTH_UI_MACROS || ui->macro[k].n == 0) return false;
    if (knob >= SYNTH_UI_COL_KNOBS && knob < SYNTH_UI_KNOBS && !knob_new_position(ui, knob, 0x200000 | k, value)) return false;
    macro_ctx_t env = {params, seq, rack, {0, 0, 0}, RACK_NONE};
    return mac_apply(ui->macro, curves_bank(), k, knob_pos(value), dest_set, &env);
}

bool synth_ui_macro_row(synth_ui_t *ui, synth_params_t *params, seq_t *seq, rack_t *rack, int row, int k, int value) {
    if (row < 1 || row > SYNTH_UI_COL_KNOBS || k < 0 || k >= SYNTH_UI_MACROS) return false;
    const int kk = row - 1;
    ui->knob_val[kk] = value;
    const macro_def_t *md = &ui->macro[k];
    if (md->n == 0) return false;
    macro_ctx_t c;
    drv_ctx_t fc;
    if (!target_ctx(params, seq, rack, &md->d[0].t, &c)) return false;
    if (!knob_new_position(ui, kk, target_key(&md->d[0].t), value)) return false;
    const knob_drv_t d = target_drv(&c, &fc);
    if (!col_knob_mapped(ui, rack, kk, value, &d, &md->d[0])) return false;    // the catch follows the first destination
    macro_ctx_t env = {params, seq, rack, {0, 0, 0}, RACK_NONE};
    mac_apply_from(ui->macro, curves_bank(), k, 1, knob_pos(value), dest_set, &env);
    ui->macro[k].pos = knob_pos(value);
    return true;
}

int synth_ui_macro_pos(synth_ui_t *ui, synth_params_t *params, seq_t *seq, rack_t *rack, int k, bool peek) {
    if (k < 0 || k >= SYNTH_UI_MACROS || ui->macro[k].n == 0) return -1;
    if (ui->macro[k].pos >= 0.0f) return ctl_pct(ui->macro[k].pos);
    if (!params || !seq) return -1;
    const mapping_t *d = &ui->macro[k].d[0];
    const float v = peek ? synth_ui_target_peek(params, seq, rack, &d->t) : synth_ui_target_norm(params, seq, rack, &d->t);
    if (v < 0) return -1;
    return ctl_map_inverse(curves_bank(), d, v, 101);              // the position whose mapping lands nearest the value (min == max: 0)
}

bool synth_ui_macro_step(synth_params_t *params, seq_t *seq, rack_t *rack, const macro_def_t *m, int n) {
    bool any = false;
    for (int i = 0; i < m->n; i++) any |= synth_ui_target_step(params, seq, rack, &m->d[i].t, n);
    return any;
}

bool synth_ui_macro_add(synth_ui_t *ui, int k, const macro_t *t) {
    if (k < 0 || k >= SYNTH_UI_MACROS || !synth_ui_macro_takes(k, t) || mac_add(ui->macro, k, ctl_map_plain(*t)) < 0) return false;
    ui->knob_key[SYNTH_UI_KNOB_MACRO + k] = -1;         // the next movement applies at once
    return true;
}

void synth_ui_macro_remove(synth_ui_t *ui, int k, int dest) {
    if (k >= 0 && k < SYNTH_UI_MACROS) mac_remove(&ui->macro[k], dest);
}

void synth_ui_macro_describe(const synth_ui_t *ui, const rack_t *rack, int k, char *out, int n) {
    char name[24];
    const macro_def_t *md = &ui->macro[k];
    if (md->n == 0 || !synth_ui_target_describe(NULL, NULL, rack, &md->d[0].t, name, sizeof name, NULL, 0)) {
        snprintf(out, (size_t)n, "M%d (unassigned)", k + 1);
        return;
    }
    if (md->n > 1) snprintf(out, (size_t)n, "M%d > %s +%d", k + 1, name, md->n - 1);
    else           snprintf(out, (size_t)n, "M%d > %s", k + 1, name);
}

void synth_ui_macros_prune(synth_ui_t *ui, const rack_t *rack) {
    for (int p = 0; p < QPAGES; p++)                             // the quick pages' values of a deleted module go too
        for (int i = ui->qp_sound.n[p] - 1; i >= 0; i--)
            if (ui->qp_sound.item[p][i].kind == MACRO_MODULE && rack_find(rack, ui->qp_sound.item[p][i].id) == RACK_NONE) qpage_remove(&ui->qp_sound, p, i);
    for (int k = 0; k < SYNTH_UI_MACROS; k++)
        for (int i = ui->macro[k].n - 1; i >= 0; i--) {
            const macro_t *t = &ui->macro[k].d[i].t;
            if (t->kind == MACRO_MODULE && rack_find(rack, t->id) == RACK_NONE) synth_ui_macro_remove(ui, k, i);
        }
    for (int a = 0; a < 2; a++) {                       // the joystick axes too
        const macro_t *t = &ui->joy[a].t;
        if (t->kind == MACRO_MODULE && rack_find(rack, t->id) == RACK_NONE) { memset(&ui->joy[a], 0, sizeof ui->joy[a]); ui->joy_fresh = -1; }
    }
}

/* ---------------- the joystick as an XY controller ---------------- */

joy_click_t synth_ui_joy_click(synth_ui_t *ui, const rack_t *rack, int *axis) {
    macro_t t;
    if (ui->joy_kit ? !pads_ui_target_at_cursor(ui, &t) : !synth_ui_target_at_cursor(ui, rack, &t)) return JOY_CLICK_NONE;
    if (t.kind == QP_KIND_PSEQ && t.prm == PSP_STEPS) return JOY_CLICK_NONE;    // (the stick would change the pattern's length while it plays)
    const int f = ui->joy_fresh;
    if (f >= 0 && same_target(&ui->joy[f].t, &t)) {    // the parameter just bound, again: it goes to the other axis, the one it replaced comes back
        const mapping_t m = ui->joy[f];
        ui->joy[0] = ui->joy_prev[0]; ui->joy[1] = ui->joy_prev[1];
        ui->joy[1 - f] = m;
        ui->joy_fresh = (int8_t)(1 - f); ui->joy_next = (uint8_t)f;
        *axis = 1 - f;
        return JOY_CLICK_MOVED;
    }
    for (int a = 0; a < 2; a++)
        if (same_target(&ui->joy[a].t, &t)) {           // already bound (not just now): X and Y swap, each keeping its range and curve
            const mapping_t m = ui->joy[0];
            ui->joy[0] = ui->joy[1]; ui->joy[1] = m;
            ui->joy_fresh = -1;
            ui->joy_next = (uint8_t)(1 - ui->joy_next % 2); // the older binding moved with its parameter
            *axis = 1 - a;
            return JOY_CLICK_SWAPPED;
        }
    const int a = ui->joy_next % 2;                     // a new one replaces the older binding: X, Y, X, Y ...
    ui->joy_prev[0] = ui->joy[0]; ui->joy_prev[1] = ui->joy[1];
    ui->joy[a] = ctl_map_plain(t);
    ui->joy_fresh = (int8_t)a; ui->joy_next = (uint8_t)(1 - a);
    *axis = a;
    return JOY_CLICK_BOUND;
}

mapping_t *synth_ui_joy_set(synth_ui_t *ui, bool kit) { return kit == ui->joy_kit ? ui->joy : ui->joy_alt; }
const mapping_t *synth_ui_joy_get(const synth_ui_t *ui, bool kit) { return kit == ui->joy_kit ? ui->joy : ui->joy_alt; }

void synth_ui_joy_side(synth_ui_t *ui, bool kit) {
    if (ui->joy_kit == kit) return;
    for (int a = 0; a < 2; a++) { const mapping_t m = ui->joy[a]; ui->joy[a] = ui->joy_alt[a]; ui->joy_alt[a] = m; }
    ui->joy_kit = kit;
    memset(ui->joy_prev, 0, sizeof ui->joy_prev);
    ui->joy_fresh = -1; ui->joy_next = 0;
}

void synth_ui_joy_mode(synth_ui_t *ui, synth_params_t *params, seq_t *seq, rack_t *rack, bool on) {
    if (ui->joy_xy)                                     // leaving (or restarting) XY mode: an axis away from its centre goes back to its value
        for (int a = 0; a < 2; a++) synth_ui_joy_axis(ui, params, seq, rack, a, INPUT_AXIS_CENTER);
    ui->joy_xy = on;
    ui->joy_fresh = -1;                                 // after a mode change a click on a bound parameter inverts it
    for (int a = 0; a < 2; a++) { ui->joy_last[a] = JOY_POS_CENTRE; ui->joy_rest[a] = -1.0f; }
}

// The stick's rest value follows the parameter: it is read again each time the stick leaves the centre, so a value set meanwhile by a knob,
// an encoder or the navigation is the one the stick moves around. Back in the centre the stick puts that value back, unless something
// else changed the parameter during the push (it is then not where the stick put it): that change is kept.
bool synth_ui_joy_axis(synth_ui_t *ui, synth_params_t *params, seq_t *seq, rack_t *rack, int axis, int value) {
    if (!ui->joy_xy || axis < 0 || axis > 1) return false;
    int d = axis == 0 ? value - INPUT_AXIS_CENTER : INPUT_AXIS_CENTER - value;     // right / up = positive (a low Y value is pushed up)
    const int span = INPUT_AXIS_CENTER - JOY_XY_DEADZONE;
    d = d > JOY_XY_DEADZONE ? d - JOY_XY_DEADZONE : d < -JOY_XY_DEADZONE ? d + JOY_XY_DEADZONE : 0;
    const float x = (float)(d > span ? span : d < -span ? -span : d) / (float)span;
    const int pos = d == 0 ? JOY_POS_CENTRE : (int)(x * 127.0f) + JOY_POS_CENTRE;   // 1..255: nothing to do while the stick stays on the same position
    const int last = ui->joy_last[axis];
    if (pos == last) return false;
    ui->joy_last[axis] = (int16_t)pos;
    macro_ctx_t c;
    drv_ctx_t fc;
    kit_ctx_t kc = {ui, params, seq, rack, ui->joy[axis].t};
    const bool kit = qpage_kit_kind(kc.t.kind);
    knob_drv_t drv;
    if (kit) {
        if (qpage_ui_norm(ui, params, seq, rack, &kc.t) < 0.0f) return false;   // (the pad, the module or the pattern is gone)
        drv = (knob_drv_t){NULL, &kc, kit_get, kit_set, KNOB_CONT_STEPS};
    } else {
        if (!target_ctx(params, seq, rack, &ui->joy[axis].t, &c)) return false;
        drv = target_drv(&c, &fc);
    }
    int total, cur;
    if (pos == JOY_POS_CENTRE) {                        // let go
        if (ui->joy_rest[axis] < 0.0f) return false;
        cur = knob_measure(&drv, &total);
        const bool untouched = cur == (int)(ui->joy_wrote[axis] * (float)total + 0.5f);
        if (untouched) drv_set_norm(&drv, ui->joy_rest[axis]);   // exactly the value it had
        ui->joy_rest[axis] = -1.0f;
        return untouched;
    }
    if (last == JOY_POS_CENTRE || ui->joy_rest[axis] < 0.0f) {   // leaving the centre: the value now is the one to move around
        cur = knob_measure(&drv, &total);
        ui->joy_rest[axis] = total > 0 ? (float)cur / (float)total : 0.0f;
        ui->joy_centre[axis] = (float)mapping_inverse(&ui->joy[axis], ui->joy_rest[axis]) / (float)(MAPPING_POSITIONS - 1);
    }
    const float ctr = ui->joy_centre[axis];
    float n = mapping_apply(&ui->joy[axis], ctr + x * (x > 0.0f ? 1.0f - ctr : ctr));
    n = n < 0.0f ? 0.0f : n > 1.0f ? 1.0f : n;
    drv_set_norm(&drv, n);
    ui->joy_wrote[axis] = kit ? kit_get(&kc) : n;      // (a stepped kit value: the step it landed on)
    return true;
}

void synth_ui_catch_refresh(synth_ui_t *ui, synth_params_t *params, seq_t *seq, rack_t *rack, const mapping_t *tgt) {
    for (int k = 0; k < SYNTH_UI_CATCH_KNOBS; k++) {
        int8_t dir = 0;
        int key = -1;
        bool have = false;
        const mapping_t *mp = NULL;
        knob_drv_t d;
        macro_ctx_t mc;
        drv_ctx_t fc;
        if (ui->knob_val[k] >= 0 && !rack->cfg.knob_mode && tgt && tgt[k].t.kind != MACRO_PAGE_ROW && tgt[k].t.kind != MACRO_NONE &&
            target_ctx(params, seq, rack, &tgt[k].t, &mc)) {
            d = target_drv(&mc, &fc); key = target_key(&tgt[k].t); mp = &tgt[k]; have = true;
        }
        if (have) {
            int total;
            const int cur = knob_measure(&d, &total);
            // A knob that set the value itself stays caught until something else changes the parameter (walking can measure it one step off).
            // Only for the same target: a modifier swaps the target, and a knob that set the page value has not caught the modifier's target.
            const bool same = ui->knob_key[k] == key;
            const bool kept = same && (ui->knob_cur[k] == -2 || (ui->knob_catch_dir[k] == 0 && ui->knob_cur[k] == cur));
            if (kept) dir = 0;
            else if (mp) dir = (int8_t)mapped_catch_dir(mp, ui->knob_val[k], cur, total, 127);
            else {
                const int idx = knob_index(ui->knob_val[k], total);
                dir = (int8_t)(idx == cur ? 0 : idx > cur ? -1 : 1);
            }
            ui->knob_cur[k] = cur;
            ui->knob_key[k] = key;
            ui->knob_norm[k] = total > 0 ? (float)cur / (float)total : -1.0f;
        } else {
            ui->knob_cur[k] = -1;
            ui->knob_norm[k] = -1.0f;
        }
        ui->knob_catch_dir[k] = dir;
    }
}

// The macros start on the first filter's cutoff and resonance and the first LFO's rate (one destination each), when the rack has them.
void macros_default(synth_ui_t *ui, const rack_t *rack) {
    s_ui = ui;
    float pos[SYNTH_UI_SOUND_MACROS];                               // where each was last set is kept (synth_ui_init forgets it)
    for (int k = 0; k < SYNTH_UI_SOUND_MACROS; k++) pos[k] = ui->macro[k].pos;
    memset(ui->macro, 0, SYNTH_UI_SOUND_MACROS * sizeof ui->macro[0]);   // (the global macros are the machine's)
    for (int k = 0; k < SYNTH_UI_SOUND_MACROS; k++) { ui->macro[k].color = synth_ui_macro_default_color(k); ui->macro[k].pos = pos[k]; }
    int fl = RACK_NONE, lf = RACK_NONE;
    for (int i = 0; i < rack->count; i++) {
        if (rack->slot[i].type == MOD_FILTER && fl == RACK_NONE) fl = i;
        if (rack->slot[i].type == MOD_LFO && lf == RACK_NONE) lf = i;
    }
    if (fl != RACK_NONE) {
        synth_ui_macro_add(ui, 0, &(macro_t){MACRO_MODULE, rack->slot[fl].id, MP_FL_CUT});
        synth_ui_macro_add(ui, 1, &(macro_t){MACRO_MODULE, rack->slot[fl].id, MP_FL_RES});
    }
    if (lf != RACK_NONE) synth_ui_macro_add(ui, 2, &(macro_t){MACRO_MODULE, rack->slot[lf].id, MP_LF_RATE});
    for (int i = 0; i < SYNTH_UI_KNOBS; i++) { ui->knob_key[i] = -1; ui->knob_pos[i] = -1; }
    for (int i = 0; i < SYNTH_UI_CATCH_KNOBS; i++) { ui->knob_catch_dir[i] = 127; ui->knob_val[i] = -1; ui->knob_cur[i] = -1; ui->knob_norm[i] = -1.0f; }   // force catch on first touch
}

/* ---------------- events ---------------- */

#define LATCH_COARSE 4                                   // a latched page row: up / down step it this many times

// Rows of the pages whose push flips them (two states, or an on / off of the step shown) instead of latching them.
static bool row_flips(const page_t *pg, int row) {
    return (pg->graph == GRAPH_SEQ_PAT && row == PAT_ROW_CHAIN) || (pg->graph == GRAPH_MS_STEPS && row == 4) ||
           (pg->graph == GRAPH_MS_LANE && (row == 3 || row == 4));
}

bool ui_page_row_step(synth_ui_t *ui, synth_params_t *params, seq_t *seq, rack_t *rack, const page_t *pg, int row, int dir) {
    if ((pg->graph == GRAPH_MS_STEPS || pg->graph == GRAPH_MS_LANE) && !seq) return false;
    return page_row_step(ui, params, seq, rack, pg, row, dir);
}
bool ui_page_row_flips(const page_t *pg, int row) { return row_flips(pg, row); }
bool ui_page_row_knobbable(const rack_t *rack, const page_t *pg, int row) { return row >= 1 && row <= pg->count && row_is_knobbable(rack, pg, row); }

// Enter on a page (the joystick's push, encoder B's): a two-state row flips, a value latches / is released.
static bool page_enter(synth_ui_t *ui, synth_params_t *params, seq_t *seq, rack_t *rack) {
    if (ui->row == 0) return false;
    page_t pg;
    get_page(ui, rack, ui->page, &pg);
    if (ui->row > pg.count) return false;
    if (row_flips(&pg, ui->row)) { ui->latched = false; return page_row_step(ui, params, seq, rack, &pg, ui->row, 1); }
    ui->latched = !ui->latched;
    return false;
}

// Number of rows of what is on screen (row 0, the page / tab selector, not counted).
static int rows_on_screen(const synth_ui_t *ui, const rack_t *rack) {
    if (ui->in_rack) return tab_rows(tab_kind(rack, ui->menu_tab));
    page_t pg;
    get_page(ui, rack, ui->page, &pg);
    return pg.count;
}

static bool handle_event(synth_ui_t *ui, synth_params_t *params, seq_t *seq, rack_t *rack, ui_event_t e);

bool synth_ui_handle(synth_ui_t *ui, synth_params_t *params, seq_t *seq, rack_t *rack, ui_event_t e) {
    const int page = ui->page;
    const bool menu = ui->in_rack;
    const int type = seq->how.mode;
    const bool changed = handle_event(ui, params, seq, rack, e);
    scr_node_follow(ui, rack);
    if (ui->page != page || ui->in_rack != menu || seq->how.mode != type) ui->seq_knob_key = 0;   // the SEQUENCER page was left or entered, or its notes are others: its knobs must move again before they write
    if (ui->row == 0 || ui->in_rack || !synth_ui_shows_seq(ui)) ui->seq_open = SEQ_WALK;   // (the SEQUENCER page left: nothing stays open on it)
    if (ui->row != 0) ui->view_sel = ui->cog_sel = false;
    // The rack's structural edits (rack_dirty) are applied at once, the node's menu open or not (the user, 2026-12-04: what a menu changes
    // is heard while it is changed).
    if (ui->in_rack && ui->rack_dirty && !rack->fx) {
        ui->rebuild = true; ui->rack_dirty = false;
        synth_ui_rebuild_pages(ui, rack);
    }
    ui_view_note(ui, rack);
    return changed;
}

// The header's view selector (ADR-046 phase 3: focus levels view > page > element > latch): left / right (and Page - / +) step through the
// views, each shown where it was left; down or Enter go to the page selector, or to the first row when the view has one page; Back goes
// home (the map). Down from a screen with a cog goes to the cog. Returns true when it took the event.
static bool view_sel_event(synth_ui_t *ui, synth_params_t *params, seq_t *seq, rack_t *rack, ui_event_t e) {
    int dir = 0;
    switch (e) {
        case UI_NAV_LEFT: case UI_LEFT: case UI_VALUE_DEC: case UI_PAGE_PREV:  dir = -1; break;
        case UI_NAV_RIGHT: case UI_RIGHT: case UI_VALUE_INC: case UI_PAGE_NEXT: dir = 1; break;
        case UI_NAV_UP: return true;                                            // (nowhere further)
        case UI_NAV_DOWN:
            if (synth_ui_shows_seq(ui)) { ui->view_sel = false; ui->cog_sel = true; return true; }
            // fall through
        case UI_DOWN: case UI_LATCH: case UI_SELECT: {
            ui->view_sel = ui->cog_sel = false;
            int first;
            if (synth_ui_view_pages(ui, rack, synth_ui_view(ui, rack), &first) <= 1) handle_event(ui, params, seq, rack, UI_NAV_DOWN);
            return true;
        }
        case UI_BACK:
            ui->view_sel = ui->cog_sel = false;
            if (!synth_ui_at_home(ui, rack)) synth_ui_go_home(ui, rack);
            return true;
        default: ui->view_sel = ui->cog_sel = false; return false;                           // anything else: as from the page selector
    }
    ui->view_sel = ui->cog_sel = false;
    view_t v = synth_ui_view(ui, rack);
    do v = (view_t)((v + dir + VIEW_COUNT) % VIEW_COUNT); while (v == VIEW_EDIT || v == VIEW_RACK);   // (no EDIT view; the map has no header to step on from: Menu, Back)
    synth_ui_view_go(ui, rack, v);
    ui->row = 0;
    ui->view_sel = true;
    return true;
}

ui_cog_t ui_cog_event(synth_ui_t *ui, ui_event_t e) {
    switch (e) {
        case UI_LATCH: case UI_SELECT: return UI_COG_OPEN;
        case UI_NAV_UP: case UI_NAV_LEFT: case UI_UP: case UI_LEFT:         ui->cog_sel = ui->hdr_sec != NULL; ui->view_sel = !ui->hdr_sec; return UI_COG_TAKEN;
        case UI_NAV_DOWN: case UI_NAV_RIGHT: case UI_DOWN: case UI_RIGHT:   ui->cog_sel = false; return UI_COG_TAKEN;
        case UI_VALUE_INC: case UI_VALUE_DEC:                               return UI_COG_TAKEN;
        default:                                                            ui->cog_sel = false; return UI_COG_NOT;
    }
}

bool synth_ui_settings(synth_ui_t *ui, synth_params_t *params, seq_t *seq, rack_t *rack) {
    const synth_go_t where = synth_ui_where(ui, rack);
    if (!ui->in_rack) {                                           // SEQUENCER <-> SEQ SETUP
        if (where == SYNTH_GO_SEQ_SETUP) { synth_ui_handle(ui, params, seq, rack, UI_BACK); return true; }
        return where == SYNTH_GO_SEQ && synth_ui_go(ui, rack, SYNTH_GO_SEQ_SETUP);
    }
    const ui_ctx_t ctx = {ui, rack, 0, params, seq};
    if (where == SYNTH_GO_RACK) return ui->map_at ? ui_node_cog_toggle(&ctx) : ui_map_cog_open(&ctx);
    if (where == SYNTH_GO_SOUND && ui->sound_from_cog) { synth_ui_handle(ui, params, seq, rack, UI_BACK); return true; }
    return false;
}

static bool handle_event(synth_ui_t *ui, synth_params_t *params, seq_t *seq, rack_t *rack, ui_event_t e) {
    if (e == UI_PLAY) { seq_set_running(seq, !seq->running); return false; }
    if (ui->in_rack) {                                           // a screen with no header (the RACK tab): the focus is always on it
        const ui_ctx_t ctx = {ui, rack, 0, params, seq};
        const screen_def_t *s = screen_shown(ui, rack, tab_kind(rack, ui->menu_tab));
        if (s->no_header) {
            ui->view_sel = ui->cog_sel = false;
            if (e == UI_ROW_TOP && !ui->rack_menu) ui->latched = false;
            if (ui->row < 1 || (e == UI_ROW_TOP && !ui->rack_menu)) ui->row = screen_first_row(s, &ctx);
            if (e == UI_ROW_TOP) return false;
        }
    }
    if (e == UI_ROW_TOP) {                                       // to the page selector, then the view selector
        ui->view_sel = !ui->hdr_sec && ui->row == 0 && !ui->view_sel;
        ui->row = 0; ui->latched = false; ui->cog_sel = false;
        return false;
    }
    if (ui->cog_sel && ui->row == 0 && synth_ui_shows_seq(ui)) {
        switch (ui_cog_event(ui, e)) {
            case UI_COG_OPEN:  synth_ui_go(ui, rack, SYNTH_GO_SEQ_SETUP); return false;
            case UI_COG_TAKEN: return false;
            default: break;
        }
    }
    if (ui->view_sel && ui->row == 0 && view_sel_event(ui, params, seq, rack, e)) return false;
    if (ui->row == 0 && e == UI_NAV_UP && !map_menu_over(ui, rack)) {   // up from the page selector: the cog of a screen that has one, else the badge
        if (synth_ui_shows_seq(ui)) ui->cog_sel = true; else if (!ui->hdr_sec) ui->view_sel = true;
        ui->latched = false;
        return false;
    }

    // Every tab of the menu is a declarative screen (ui_screen.h) and gets the events as they are. The main view (pages) has its own handling
    // with the same gestures (ADR-046 phase 2): the joystick moves the row and changes the value, encoder B changes the value, and a push is
    // Enter: it latches a value (filled < >: then up / down step it by four, left / right by one; a push or Back releases it), flips a
    // two-state row. A push never means "right". The SEQUENCER page keeps its push (a note in / out, a tool run).
    if (!ui->in_rack) {
        if (synth_ui_shows_seq(ui)) {
            if (ui->row == 0) { if (e == UI_NAV_DOWN || e == UI_DOWN) { ui->row = SEQ_ROW_PIC; return false; } }
            else if (seq_event(ui, seq, rack, e)) return false;
        }
        if (e == UI_LATCH || e == UI_SELECT) return page_enter(ui, params, seq, rack);
        if (ui->latched && ui->row > 0 && (e == UI_NAV_UP || e == UI_NAV_DOWN)) {    // latched: up / down step the value by four
            page_t lp;
            get_page(ui, rack, ui->page, &lp);
            bool changed = false;
            for (int i = 0; i < LATCH_COARSE; i++) changed |= page_row_step(ui, params, seq, rack, &lp, ui->row, e == UI_NAV_UP ? 1 : -1);
            return changed;
        }
        if (ui->latched && e == UI_BACK) { ui->latched = false; return false; }   // Back releases first
        if (e == UI_BACK && ui_page_off_ring(ui, ui->page)) {      // SEQ SETUP: back to the SEQUENCER page, on its cog
            synth_ui_go(ui, rack, SYNTH_GO_SEQ);
            ui->row = 0; ui->cog_sel = true;
            ui_view_note(ui, rack);
            return false;
        }
        if (e == UI_BACK) {                                         // then climbs: a row to the header; the header home (the map)
            if (ui->row > 0) { ui->row = 0; return false; }
            synth_ui_go_home(ui, rack);
            return false;
        }
        switch (e) {
            case UI_NAV_UP: e = UI_UP; break;
            case UI_NAV_DOWN: e = UI_DOWN; break;
            case UI_NAV_LEFT: e = UI_LEFT; break;
            case UI_NAV_RIGHT: e = UI_RIGHT; break;
            case UI_VALUE_INC: e = UI_RIGHT; break;
            case UI_VALUE_DEC: e = UI_LEFT; break;
            default: break;
        }
        if (e == UI_UP || e == UI_DOWN) ui->latched = false;              // another row (encoder A): the latch goes
    }
    if (e == UI_PAGE_PREV || e == UI_PAGE_NEXT) {         // the next page (or menu tab) of the view from any row, keeping the row when the new one has it
        const int saved = ui->row;
        synth_ui_view_step(ui, rack, e == UI_PAGE_NEXT ? 1 : -1);
        const int rows = rows_on_screen(ui, rack);
        if (!synth_ui_at_home(ui, rack)) ui->row = saved > rows ? rows : saved;   // (the map: its own cursor)
        ui->latched = false;
        return false;
    }

    // MENU: home (the map, 2026-11-27) from anywhere; from home, the last other view (ADR-046 phase 3).
    if (e == UI_MENU) {
        if (synth_ui_at_home(ui, rack)) {
            synth_ui_view_go(ui, rack, (view_t)ui->view_last);
            ui->row = 1;
        } else synth_ui_go_home(ui, rack);
        return false;
    }

    if (ui->in_rack) {
        const ui_ctx_t ctx = {ui, rack, 0, params, seq};
        const screen_def_t *s = screen_shown(ui, rack, tab_kind(rack, ui->menu_tab));
        if (e != UI_PLAY && map_menu_over(ui, rack))
            return scr_map_pie_event(&ctx, e);                   // (a node's pie, its list of modules: their events are their own)
        if (e == UI_BACK) {                                      // Back goes up one level and never destroys (ADR-046 rule R10): a latch, the
            if (ui->latched) { ui->latched = false; return false; }          // screen's own (RACK: its cell menu), the focus to the header, then
            if (s->back && s->back(&ctx)) { if (s->after_edit) s->after_edit(&ctx); return false; }   // home (the map)
            if (s->no_header) return false;                      // (the map: nowhere further up)
            if (ui->row > 0) { ui->row = 0; return false; }
            synth_ui_go_home(ui, rack);
            return false;
        }
        return screen_event(s, &ctx, e);
    }

    page_t pg;
    get_page(ui, rack, ui->page, &pg);
    const int n = pg.count;
    switch (e) {
        case UI_DOWN: ui->row = (ui->row + 1) % (n + 1); break;
        case UI_UP:   ui->row = (ui->row + n) % (n + 1); break;
        case UI_LEFT:
        case UI_RIGHT: {
            int dir = e == UI_RIGHT ? 1 : -1;
            if (ui->row == 0) synth_ui_view_step(ui, rack, dir);     // the page ring of the view (SEQ)
            else return page_row_step(ui, params, seq, rack, &pg, ui->row, dir);
            break;
        }
        default: break;
    }
    return false;
}
