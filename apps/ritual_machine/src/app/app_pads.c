// The Pads section (core/pads.h, scr_pads.c; ADR-041 decisions 14-26): the switch Synth <-> Pads, the pad keys, the column knobs, the
// events of its screens, the chop to pads.
#include "app/app_internal.h"
#include "core/keymap.h"
#include "core/keyboard.h"
#include <stdio.h>
#include <string.h>

#define SECTION_INFO_MS 1200

// A pad's settings changed: the engine gets them, pads.cfg is saved a moment later (app_card.c).
void app_pad_changed(app_t *app, int pad) {
    if (pad < 0 || pad >= PAD_COUNT) return;
    audio_pad_set(pad, &app->pads.pad[pad]);
    app->lib_missing &= ~(1ull << pad);                     // (its file may be another one: app_pads_resolve looks)
    app->lib_dirty = true;
    persist_touch(&app->keep, KEEP_PADS, audio_millis());
    app->dirty = true;
}

static void punch_prune(app_t *app);

// The pads' FX chains changed (a module, the routing, a value): the engine gets them, padsfx.cfg is saved a moment later.
void app_fx_changed(app_t *app) {
    app->ui.rack_dirty = false;
    punch_prune(app);
    audio_pads_fx(&app->pads, &app->rack);
    persist_touch(&app->keep, KEEP_PADS_FX, audio_millis());
    app->dirty = true;
}

/* ---------------- chop to pads (the CHOP page) ---------------- */

// Chop to pads (CHOP page): the slices replace the pads they go to, so the app asks first.
static void chop_answer(void *ctx, bool yes) {
    app_t *app = (app_t *)ctx;
    if (!yes) return;
    const int src = app->ui.chop_pad;
    audio_sample_info_t in;
    uint32_t frames = 0, rate = 0;
    for (int i = 0; i < audio_sample_count(); i++)
        if (audio_sample_info(i, &in) && !strcmp(in.name, app->pads.pad[src].file)) { frames = in.frames; rate = in.rate; break; }
    if (app->ui.chop.mode == CHOP_GRID && frames) {                         // whole grid units (decision 43)
        pad_t *p = &app->pads.pad[src];
        const uint32_t u = pad_chop_unit(app->ui.chop.div, rate, app->seq.bpm), end = pad_end(p, frames);
        if (u) {
            const uint64_t k = (end - p->start + u - 1) / u, target = p->start + k * u;
            if (target > frames) {                                           // past the file: a padded version first, the chop follows
                app_render_start(app, src, 0, (int32_t)target, true);
                popup_info(&app->popup, "CHOP", "Padding to the grid...", 0, audio_millis(), POPUP_INFO_MS);
                return;
            }
            if (target != end) { p->end = target >= frames ? 0 : (uint32_t)target; pads_ui_chop_refresh(&app->ui); }
        }
    }
    const int n = pad_chop_apply(&app->pads, src, &app->ui.chop, frames);
    for (int k = 0; k < n; k++) app_pad_changed(app, app->ui.chop.to + k);
    char t[32], a[8];
    pad_label(app->ui.chop.to, a, sizeof a);
    snprintf(t, sizeof t, "%d slices from %s", n, a);
    popup_info(&app->popup, "CHOP", t, 0, audio_millis(), POPUP_INFO_MS);
}

static void chop_ask(app_t *app) {
    const pad_chop_t *c = &app->ui.chop;
    char t[POPUP_TEXT_LEN], a[8], b[8];
    int last = c->to + c->n_cuts;
    if (last >= PAD_COUNT) last = PAD_COUNT - 1;
    pad_label(c->to, a, sizeof a);
    pad_label(last, b, sizeof b);
    snprintf(t, sizeof t, "%d slices to %s..%s? Those pads are replaced.", last - c->to + 1, a, b);
    popup_ask(&app->popup, "CHOP", t, false, chop_answer, app);
}

/* ---------------- a pad emptied (the PLAY page's Clear) ---------------- */

static int clear_pad = -1;                                  // the pad asked about

// The pad as a new one: no sample, the default settings. The sample stays in the library; the pad's steps in the patterns stay.
static void clear_answer(void *ctx, bool yes) {
    app_t *app = (app_t *)ctx;
    const int pad = clear_pad;
    clear_pad = -1;
    if (!yes || pad < 0) return;
    pad_default(&app->pads.pad[pad]);
    app_pad_changed(app, pad);
    if (app->ui.pad_edit && pads_ui_pad(&app->ui) == pad) { app->ui.pad_row = pads_ui_row(0, PADP_FILE); app->ui.pad_latched = false; }
    char t[24], a[8];
    pad_label(pad, a, sizeof a);
    snprintf(t, sizeof t, "%s is empty", a);
    popup_info(&app->popup, "PAD", t, 0, audio_millis(), POPUP_INFO_MS);
}

static void clear_ask(app_t *app) {
    const int pad = pads_ui_pad(&app->ui);
    if (pad_empty(&app->pads.pad[pad])) return;
    char t[POPUP_TEXT_LEN], a[8];
    pad_label(pad, a, sizeof a);
    snprintf(t, sizeof t, "Empty %s? Its sample stays in the library.", a);
    clear_pad = pad;
    popup_ask(&app->popup, "PAD", t, false, clear_answer, app);
}

/* ---------------- the section's screens, keys and knobs ---------------- */

// One UI event in the Pads section (scr_pads.c).
/* ---------------- the Pads section's views (ADR-046 phase 3) ---------------- */

static const view_t pads_ring[] = {VIEW_EDIT, VIEW_SEQ, VIEW_RACK, VIEW_PERFORM, VIEW_SETUP};   // (PRESETS: nothing in Pads yet)
#define PADS_VIEWS ((int)(sizeof pads_ring / sizeof pads_ring[0]))

view_t app_pads_view(const app_t *app) { return app->ui.in_rack ? synth_ui_view(&app->ui, &app->rack) : pads_ui_view(&app->ui); }

// Leaves what is on show for the grid (the editor as it was kept), the steps and the FX chains closed, no tab over the pads.
static void pads_leave(app_t *app) {
    synth_ui_t *ui = &app->ui;
    if (app_pads_view(app) == VIEW_EDIT && !ui->in_rack) app->pads_edit_keep = ui->pad_edit;
    if (ui->in_rack) { ui->in_rack = false; ui->latched = false; ui->row = 0; }
    if (ui->pad_fx) pads_ui_fx_open(ui, false);
    ui->pad_steps = false;
    ui->pad_edit = false;
    ui->view_sel = ui->cog_sel = false;
}

void app_pads_view_go(app_t *app, view_t v) {
    synth_ui_t *ui = &app->ui;
    if (app_pads_view(app) == v) return;
    pads_leave(app);
    switch (v) {
        case VIEW_SEQ:  if (app->pbank.pat) { ui->pad_steps = true; ui->pseq_row = 0; ui->pseq_setup = ui->pseq_song = false; } break;   // (as Select + Play: the pad keys are steps)
        case VIEW_RACK: pads_ui_fx_open(ui, true); break;
        case VIEW_PERFORM: case VIEW_SETUP: synth_ui_view_go(ui, &app->rack, v); ui->row = 1; break;
        default: ui->pad_edit = app->pads_edit_keep; break;
    }
    const view_t now = app_pads_view(app);
    if (now != VIEW_EDIT) app->pads_view_last = (uint8_t)now;
    app->dirty = true;
    app_catch_stale = true;
}

void app_pads_tab(app_t *app, synth_go_t where) {
    pads_leave(app);
    synth_ui_go(&app->ui, &app->rack, where);
    app->pads_view_last = (uint8_t)app_pads_view(app);
    app->dirty = true;
}

void app_pads_menu(app_t *app) {
    app_pads_view_go(app, app_pads_view(app) == VIEW_EDIT ? (view_t)app->pads_view_last : VIEW_EDIT);
}

// The header's view selector in Pads (the synth's own, synth_ui.c, steps the synth's views): left / right the ring, down or Enter the view
// itself, Back home. True when it took the event.
static bool pads_view_sel_event(app_t *app, ui_event_t ev) {
    synth_ui_t *ui = &app->ui;
    int dir = 0;
    switch (ev) {
        case UI_NAV_LEFT: case UI_LEFT: case UI_VALUE_DEC: case UI_PAGE_PREV:  dir = -1; break;
        case UI_NAV_RIGHT: case UI_RIGHT: case UI_VALUE_INC: case UI_PAGE_NEXT: dir = 1; break;
        case UI_NAV_UP: return true;
        case UI_NAV_DOWN: ui->view_sel = false; ui->cog_sel = pads_ui_has_cog(ui); return true;      // (to the cog of a screen that has one)
        case UI_DOWN: case UI_LATCH: case UI_SELECT: ui->view_sel = ui->cog_sel = false; return true;
        case UI_BACK: ui->view_sel = ui->cog_sel = false; app_pads_view_go(app, VIEW_EDIT); return true;
        default: ui->view_sel = ui->cog_sel = false; return false;
    }
    int at = 0;
    while (at < PADS_VIEWS - 1 && pads_ring[at] != app_pads_view(app)) at++;
    for (int k = 0; k < PADS_VIEWS; k++) {                   // (SEQ without patterns: skipped)
        at = (at + dir + PADS_VIEWS) % PADS_VIEWS;
        if (pads_ring[at] != VIEW_SEQ || app->pbank.pat) break;
    }
    app_pads_view_go(app, pads_ring[at]);
    ui->view_sel = true;
    if (ui->in_rack) ui->row = 0;
    if (ui->pad_fx) ui->fx_row = 0;
    if (ui->pad_edit) ui->pad_row = 0;
    return true;
}

// A synth tab over the pads (PERFORM, SETUP): the synth's screen gets the event, but what would leave for the synth's own views stays in
// Pads: Back from the header goes to the Pads' EDIT.
static void pads_tab_event(app_t *app, ui_event_t ev) {
    synth_ui_t *ui = &app->ui;
    if (ev == UI_BACK && ui->row == 0 && !ui->latched) { app_pads_view_go(app, VIEW_EDIT); return; }
    if (synth_ui_handle(ui, &app->params, &app->seq, &app->rack, ev)) audio_set_params(&app->rack, &app->params);   // (MACHINE: Out, Spk)
    if (ui->storage_req) { ui->storage_req = false; app_storage_ask(app); }
    if (ui->import_req) { ui->import_req = false; app_import_key(app); }
    app_catch_stale = true;
}

void app_pads_event(app_t *app, ui_event_t ev) {
    app->ui.clock_bpm = app->seq.bpm;
    if (app->ui.view_sel && pads_view_sel_event(app, ev)) { app->dirty = true; return; }
    if (app->ui.in_rack) {
        pads_tab_event(app, ev);
        if (synth_ui_where(&app->ui, &app->rack) == SYNTH_GO_JOY) persist_touch(&app->keep, KEEP_PADS, audio_millis());   // (the JOY tab edits the kit's bindings)
        app->dirty = true;
        return;
    }
    if (pads_ui_handle(&app->ui, &app->rack, ev)) app_pad_changed(app, pads_ui_pad(&app->ui));
    if (app->ui.br_req) { app->ui.br_req = 0; app_browse_open(app, BROWSE_PAD); }   // the sample row: the browser
    if (app->ui.rack_dirty) app_fx_changed(app);                // the FX pages edited the chains
    if (app->ui.pad_chop_req) { app->ui.pad_chop_req = false; chop_ask(app); }
    if (app->ui.pad_clear_req) { app->ui.pad_clear_req = false; clear_ask(app); }
    if (app->ui.pseq_rec_req) { app->ui.pseq_rec_req = false; app_pseq_rec_set(app, !app->prec.armed); }   // the STEPS screen's Rec field
    if (app->ui.pseq_tools_req) { app->ui.pseq_tools_req = false; app_pseq_tools_open(app, -1); }           // ... its Tools field
    if (app->ui.songs_req) { app->ui.songs_req = false; app_songs_open(app); }
    if (app->ui.pad_render_req) {
        app->ui.pad_render_req = false;
        app_render_start(app, pads_ui_pad(&app->ui), app->ui.edit_op, app->ui.edit_amt[app->ui.edit_op % PAD_EDIT_OPS], false);
    }
    if (app->ui.pad_ver_changed) { app->ui.pad_ver_changed = false; app_pad_changed(app, pads_ui_pad(&app->ui)); }
    if (app->ui.pad_rack_req) { app->ui.pad_rack_req = false; app_sample_to_rack(app, app->pads.pad[pads_ui_pad(&app->ui)].file); }
    app->dirty = true;
}

// Synth <-> Pads. The full synth stops in the Pads section (its notes, latched ones too, and the sequencer); the pads stop when it is left
// (the engine loads the other graph). The keys take the section's layout (core/keymap.h).
void app_set_section(app_t *app, bool pads) {
    if (pads == in_pads(app)) return;
    if (app->ui.br_open) app_browse_close(app, false);
    app->ui.smp_ed = 0;
    // each section keeps its own place among the synth's tabs (the synth: any; Pads: PERFORM / SETUP over the pads) and its row
    const int was = in_pads(app) ? 1 : 0;
    app->sec_tab[was] = (int8_t)(app->ui.in_rack ? app->ui.menu_tab : -1);
    app->sec_row[was] = (uint8_t)(app->ui.row < 0 ? 0 : app->ui.row);
    if (!was && app->ui.rack_dirty) synth_ui_rebuild_pages(&app->ui, &app->rack);   // the rack's edits: its pages now (the engine: on the way back)
    app->ui.in_rack = app->sec_tab[!was] >= 0;
    if (app->ui.in_rack) app->ui.menu_tab = app->sec_tab[!was];
    app->ui.row = app->sec_row[!was];
    app->ui.latched = false; app->ui.view_sel = false;
    app->ui.seq_knob_key = 0;                               // (the sequencers' column knobs start over: another section's step is under them)
    for (int c = 0; c < CTL_COUNT; c++) {
        if (app->in.held[c]) { audio_note_off(app->in.held[c] - 1); audio_midi_send(MIDI_NOTE_OFF, app->in.held[c] - 1, 0); }
        app->in.held[c] = 0;
        app->in.latched[c] = false;
        app->in.pad_held[c] = 0;
        app->in.pad_note[c] = 0;
    }
    app->in.pad_select = app->in.pad_mute = false;
    if (app->seq.running) seq_set_running(&app->seq, false);
    if (app->rec.armed) { memset(&app->rec, 0, sizeof app->rec); app->ui.seq_rec = app->ui.seq_erase = false; }   // (the sequencer's Rec goes off with its section)
    app->pads_run = false;                                  // the clock stops with the section's music
    app->ui.pad_steps = false;                              // (step mode and the pattern's live record end with it)
    if (app->prec.armed) { memset(&app->prec, 0, sizeof app->prec); memset(&app->srec, 0, sizeof app->srec); app->ui.pseq_rec = false; }
    if (app->capture.stage == 1) audio_capture_stop();      // (a recording ends with the section's music too)
    app_joy_xy_off(app);
    synth_ui_joy_side(&app->ui, pads);                      // (the stick's two bindings: the sound's or the kit's)
    app->section = pads ? SECTION_PADS : SECTION_SYNTH;
    pads_ui_fx_open(&app->ui, false);                       // (the FX pages borrow the RACK page's selection: start clean on both sides)
    app->ui.rack_dirty = false;
    keymap_set_pads(pads);
    if (pads) audio_pads_build(&app->pads, &app->rack);
    else      audio_build(&app->rack, &app->params);
    char t[24];
    snprintf(t, sizeof t, pads ? "Bank %c" : "Back to the synth", 'A' + app->ui.pad_bank);
    popup_info(&app->popup, pads ? "PADS" : "SYNTH", t, 0, audio_millis(), SECTION_INFO_MS);
    app->dirty = true;
}

// Back over the grid and STEPS is a key to hold with a pad (the pattern's tools, or erasing while it records), so it acts when it is
// let go, and only when no pad joined it.
bool app_pads_back_down(app_t *app, control_id_t ctl) {
    const synth_ui_t *ui = &app->ui;
    if (!in_pads(app) || !app->pbank.pat || ui->in_rack || ui->pad_fx || ui->pad_edit || ui->pad_smp || ui->br_open || ui->qp_open) return false;
    if (app->in.shift || app->in.mod) return false;
    app->back_ctl = (uint8_t)ctl;
    app->back_used = false;
    return true;
}

void app_pads_back_up(app_t *app, control_id_t ctl) {
    if (app->back_ctl != (uint8_t)ctl) return;
    app->back_ctl = CTL_NONE;
    app_pseq_erase_end(app, -1);
    if (!app->back_used) app_ui_event(app, UI_BACK);
}

// Chromatic mode (ADR-072): a layout of the 16 keys (encoder A's click). Not on STEPS (its keys are steps), the song list or the browser.
bool app_pads_chroma(const app_t *app) {
    return in_pads(app) && app_sections_layout(app) == LAY_CHROMA && !app->ui.in_rack && !app->ui.pad_steps && !app->ui.br_open
           && !pads_ui_song_shown(&app->ui);
}

// The keys in the keyboard's scale and orientation (SETUP > KEYBOARD), the sample counting as a C: the lowest key is the root nearest it
// (Off or chromatic: the sample as it is).
int app_pads_chroma_semis(const app_t *app, int key) {
    const scl_keys_t *kb = keyboard();
    int s = scl_semis(kb, scl_key_index(kb, key / 4, key % 4, 4, 4));
    if (kb->scale && !kb->chromatic && kb->root > 6) s -= 12;
    s += 12 * app->chroma_oct;
    return s < -PSEQ_PITCH_MAX || s > PSEQ_PITCH_MAX ? CHROMA_NONE : s;
}

void app_pads_chroma_octave(app_t *app, int dir) {
    const int o = app->chroma_oct + dir;
    app->chroma_oct = (int8_t)(o < -4 ? -4 : o > 3 ? 3 : o);
    snprintf(app->status, sizeof app->status, "Octave %+d", app->chroma_oct);
    popup_info(&app->popup, "CHROMA", app->status, 0, audio_millis(), POPUP_INFO_MS);
    app->dirty = true;
}

// The punch keys (ADR-067): a layout of the 16 keys. A row for each FX chain with its four places, the fourth row whole chains (A, B, C,
// all). A tap switches, a hold lasts until the release. What is switched out stays so until switched back or another song; it is not saved.
#define PUNCH_HOLD_MS 350
#define PUNCH_CHAIN(row) (1u << (RACK_ROWS * RACK_FX_SLOTS + (row)))

bool app_pads_punch(const app_t *app) {
    return in_pads(app) && app_sections_layout(app) == LAY_PUNCH && !app->ui.in_rack && !app->ui.pad_steps && !app->ui.br_open
           && !pads_ui_song_shown(&app->ui);
}

// The punch screen is on show: K1..K4 are a kit's quick page there.
bool app_punch_knobs(const app_t *app) { return app_pads_punch(app) && !app->ui.pad_fx && !app->ui.pad_edit; }

// The places of the chains that hold a module (bit row * 4 + place), and the chains that hold one (bit 12 + row).
static uint16_t punch_there(const app_t *app) {
    int n[RACK_ROWS] = {0};
    uint16_t there = 0;
    for (int i = 0; i < app->pads.fx.count; i++) {
        const int row = app->pads.fx.slot[i].row;
        if (row >= RACK_ROWS || n[row] >= RACK_FX_SLOTS) continue;
        there |= (uint16_t)(1u << (row * RACK_FX_SLOTS + n[row]++) | PUNCH_CHAIN(row));
    }
    return there;
}

uint16_t app_punch_off(const app_t *app) {
    uint16_t off = app->punch & ((1u << RACK_ROWS * RACK_FX_SLOTS) - 1);
    for (int row = 0; row < RACK_ROWS; row++)
        if (app->punch & PUNCH_CHAIN(row)) off |= (uint16_t)(((1u << RACK_FX_SLOTS) - 1) << row * RACK_FX_SLOTS);
    return off;
}

int app_punch_led(const app_t *app, int key) {
    const uint16_t there = punch_there(app), off = app_punch_off(app);
    const int row = key / 4, col = key % 4;
    if (row < RACK_ROWS) {
        const int bit = row * RACK_FX_SLOTS + col;
        return there >> bit & 1 ? off >> bit & 1 : -1;
    }
    if (col < RACK_ROWS) return there & PUNCH_CHAIN(col) ? (app->punch & PUNCH_CHAIN(col)) != 0 : -1;
    uint16_t chains = 0;
    for (int r = 0; r < RACK_ROWS; r++) chains |= (uint16_t)PUNCH_CHAIN(r);
    chains &= there;
    return chains ? (app->punch & chains) == chains : -1;
}

static void punch_send(app_t *app) {
    app->ui.punch = app->punch;
    audio_pads_punch(app_punch_off(app));
    app->dirty = true;
}

// A place or a chain that lost its modules is not switched out any more (a module put there later is in).
static void punch_prune(app_t *app) {
    const uint16_t kept = app->punch & punch_there(app);
    if (kept == app->punch) return;
    app->punch = kept;
    punch_send(app);
}

void app_punch_clear(app_t *app) {
    app->punch = 0;
    memset(app->in.punch_key, 0, sizeof app->in.punch_key);
    punch_send(app);
}

static void punch_down(app_t *app, control_id_t ctl, int key) {
    const uint16_t there = punch_there(app);
    const int row = key / 4, col = key % 4;
    uint16_t turn = 0;
    if (row < RACK_ROWS) turn = (uint16_t)(1u << (row * RACK_FX_SLOTS + col));
    else if (col < RACK_ROWS) turn = (uint16_t)PUNCH_CHAIN(col);
    else {                                                        // all: out, those still in; all out already: back in
        for (int r = 0; r < RACK_ROWS; r++) turn |= (uint16_t)PUNCH_CHAIN(r);
        turn &= there;
        if (turn & ~app->punch) turn &= (uint16_t)~app->punch;
    }
    turn &= there;                                                // (a place with no module: the key does nothing)
    if (!turn) return;
    app->punch ^= turn;
    app->in.punch_key[ctl] = turn;
    app->in.punch_ms[ctl] = audio_millis();
    punch_send(app);
}

static void punch_up(app_t *app, control_id_t ctl) {
    if ((uint32_t)(audio_millis() - app->in.punch_ms[ctl]) >= PUNCH_HOLD_MS) { app->punch ^= app->in.punch_key[ctl]; punch_send(app); }
    app->in.punch_key[ctl] = 0;
}

// K1..K4 on the punch layout: the kit's quick page, the one opened last.
static int punch_page_lend(app_t *app) {
    const int was = app->ui.qp_open << 8 | app->ui.qp_sel;
    app->ui.qp_open = (uint8_t)(QPAGES + 1 + app->punch_page);
    app->ui.qp_sel = 0;
    return was;
}
static void punch_page_back(app_t *app, int was) { app->ui.qp_open = (uint8_t)(was >> 8); app->ui.qp_sel = (uint8_t)was; }

void app_punch_knob(app_t *app, int k, int value) {
    const int was = punch_page_lend(app);
    app_qpage_knob(app, k, value);
    char name[24], val[24];
    const bool has = qpage_ui_knob_text(&app->ui, &app->params, &app->seq, &app->rack, k, name, sizeof name, val, sizeof val);
    punch_page_back(app, was);
    if (has) popup_info(&app->popup, name, val, 0, audio_millis(), POPUP_INFO_MS);
    app->dirty = true;
}

void app_punch_knob_cell(app_t *app, int k, legend_cell_t *c) {
    const int was = punch_page_lend(app);
    qpage_ui_cell(&app->ui, &app->params, &app->seq, &app->rack, k, c);
    punch_page_back(app, was);
}

// A key as a note of the selected pad.
static void chroma_down(app_t *app, control_id_t ctl, int key) {
    const int pad = pads_ui_pad(&app->ui), semis = app_pads_chroma_semis(app, key);
    app->dirty = true;
    if (semis == CHROMA_NONE || app->in.pad_held[ctl]) return;
    audio_pad_note(pad, semis, true);
    app->in.pad_held[ctl] = (uint8_t)(pad + 1);
    app->in.pad_note[ctl] = (uint8_t)(semis + CHROMA_BIAS);
    app_pseq_note_down(app, pad, semis);
}

// A pad key (ACT_PAD, k = 0..15 of the bank shown): selects that pad; plays it, or with Mute held mutes / unmutes it, with Select held
// opens its editor, with Shift held only selects it. Its release reaches the same pad (pad_held), so a gate pad stops even after a bank change.
void app_pad_key_down(app_t *app, control_id_t ctl, int k) {
    if (!in_pads(app) || k < 0 || k >= PADS_PER_BANK) return;
    if (app->ui.br_open == BROWSE_PAD) {                     // the browser: every pad key plays the highlighted sample (on the pad it is for)
        if (app->ui.br_state == BR_FRESH) app_browse_load(app, true);
        audio_pad_push(app->ui.br_target);
        app->in.pad_held[ctl] = (uint8_t)(app->ui.br_target + 1);
        return;
    }
    const int pad = app->ui.pad_bank * PADS_PER_BANK + k;
    const bool pick = app->in.pad_select || (app->in.shift && !app->in.mod);
    const bool song = pads_ui_song_shown(&app->ui);          // (the song list: the keys play the pads, Mute + pad is the entry's)
    const bool steps = (app->ui.pad_steps || app_sections_steps(app)) && !in_samples(app) && !song;
    if (app->back_ctl != CTL_NONE) {                         // Back + pad: that pad's track
        app->back_used = true;
        app->ui.pad_cur = (uint8_t)k;
        app->dirty = true;
        if (app_pseq_erase_pad(app, pad)) app->in.pad_held[ctl] = (uint8_t)(pad + 1);
        else { app_pseq_tools_open(app, pad); }
        return;
    }
    // Mute: the layout's key held, or (HWV2, whose Pads keys have none) Mod
    const bool mute = app->in.pad_mute || (app->sections && app->in.mod && !app->in.shift);
    // Chromatic mode: a plain press is a note; with a modifier it is still the pad key (Shift picks the pad to play, Mod mutes).
    if (app_pads_chroma(app) && !pick && !mute && !app->in.shift && !app->in.mod) { chroma_down(app, ctl, k); return; }
    if (app_pads_punch(app) && !pick && !mute && !app->in.shift && !app->in.mod) { punch_down(app, ctl, k); return; }
    if (steps && !pick && !mute) { app_pseq_step_key(app, k); return; }   // step mode: the pad keys are steps
    app->ui.pad_cur = (uint8_t)k;
    app->dirty = true;
    if (steps && pick) return;                   // step mode: Select / Shift + pad picks the track, nothing else
    if (mute) {
        pseq_bank_t *b = &app->pbank;
        if (song) b->song[b->sel < b->len ? b->sel : b->len - 1].mutes ^= 1ull << pad;      // the entry's mutes (ADR-067)
        else if (b->pat && b->pos < b->len) b->flip ^= 1ull << pad;                         // the song plays: until its next entry
        else { app->pads.pad[pad].mute = !app->pads.pad[pad].mute; app_pad_changed(app, pad); }
        return;
    }
    if (app->in.pad_select) {                                // Select + pad: its editor (decision 25), no sound
        if (!app->ui.pad_edit) { app->ui.pad_edit = true; app->ui.pad_row = 1; app->ui.pad_latched = false; }
        return;
    }
    if (app->in.shift && !app->in.mod) return;               // Shift + pad: selected, no sound (the 4-column board's Select)
    audio_pad_push(pad);
    app->in.pad_held[ctl] = (uint8_t)(pad + 1);
    if (in_samples(app)) app_sseq_pad_down(app, pad); else app_pseq_pad_down(app, pad);   // (into the pattern on show while it records)
}

void app_pad_key_up(app_t *app, control_id_t ctl) {
    if (app->in.punch_key[ctl]) punch_up(app, ctl);
    if (!app->in.pad_held[ctl]) return;
    const int pad = app->in.pad_held[ctl] - 1;
    app_pseq_erase_end(app, pad);
    if (app->in.pad_note[ctl]) {
        const int semis = app->in.pad_note[ctl] - CHROMA_BIAS;
        app_pseq_note_up(app, pad, semis);
        audio_pad_note(pad, semis, false);
        app->in.pad_note[ctl] = 0;
    } else {
        app_pseq_pad_up(app, pad);
        app_sseq_pad_up(app, pad);
        audio_pad_release(pad);
    }
    app->in.pad_held[ctl] = 0;
}

// The column knobs in the Pads section: Start, End, Tune and Cut of the selected pad, over their whole range.
static const pad_param_t pad_knob[SYNTH_UI_COL_KNOBS] = {PADP_START, PADP_END, PADP_TUNE, PADP_CUT};

// The length of the pad's sample in frames, and its rate (0: unknown, or not read yet): the trim needs it.
static uint32_t pad_frames(const pad_t *p, uint32_t *rate) {
    audio_sample_info_t in;
    if (rate) *rate = 0;
    for (int i = 0; p->file[0] && i < audio_sample_count(); i++)
        if (audio_sample_info(i, &in) && !strcmp(in.name, p->file)) {
            if (in.pending) return 0;
            if (rate) *rate = in.rate;
            return in.frames;
        }
    return 0;
}

void app_pads_knob(app_t *app, int row, int value) {
    if (row < 1 || row > SYNTH_UI_COL_KNOBS) return;
    if (in_samples(app)) {                                   // the sample sequencer's page: the step's values, as on the synth's
        if (pads_ui_smp_knob(&app->ui, row - 1, value)) app->dirty = true;
        return;
    }
    char fl[24], fv[16];
    if (pads_ui_fx_knob(&app->ui, row - 1, (float)value / INPUT_VALUE_MAX, fl, sizeof fl, fv, sizeof fv)) {   // a module's values page: its first four
        if (app->ui.rack_dirty) app_fx_changed(app);
        popup_info(&app->popup, fl, fv, 0, audio_millis(), POPUP_INFO_MS);
        app->dirty = true;
        return;
    }
    const int pad = pads_ui_pad(&app->ui);
    pad_t *p = &app->pads.pad[pad];
    const pad_param_t k = pad_knob[row - 1];
    uint32_t rate;
    const uint32_t frames = pad_frames(p, &rate);
    app->ui.clock_bpm = app->seq.bpm;
    const bool trim = k == PADP_START || k == PADP_END || k == PADP_LSTART;
    if (trim ? pads_ui_trim(&app->ui, pad, k, 0, (float)value / INPUT_VALUE_MAX) : pad_param_set_norm(p, k, (float)value / INPUT_VALUE_MAX, frames))
        app_pad_changed(app, pad);
    char t[24], v[16];
    pad_label(pad, t, sizeof t);
    snprintf(t + strlen(t), sizeof t - strlen(t), " %s", pad_param_label(k));
    pad_param_format(p, k, frames, rate, v, sizeof v);
    popup_info(&app->popup, t, v, 0, audio_millis(), POPUP_INFO_MS);
    app->dirty = true;
}

// What app_pads_knob does with knob k: a module's values page, its values (a knob past them drives nothing); else the selected pad's.
void app_pads_knob_cell(app_t *app, int k, legend_cell_t *c) {
    ui_legend_cell_none(c);
    if (k < 0 || k >= SYNTH_UI_COL_KNOBS) return;
    if (app_punch_knobs(app)) { app_punch_knob_cell(app, k, c); return; }
    if (in_samples(app)) { pads_ui_smp_legend(&app->ui, k, c->label, sizeof c->label, &c->state); return; }
    if (pads_ui_fx_legend(&app->ui, k, c->label, sizeof c->label, &c->value)) { c->state = 1; return; }
    if (app->ui.pad_fx == 2) return;
    const pad_t *p = &app->pads.pad[pads_ui_pad(&app->ui)];
    snprintf(c->label, sizeof c->label, "%s", pad_param_label(pad_knob[k]));
    c->state = 1;
    c->value = pad_param_norm(p, pad_knob[k], pad_frames(p, NULL));
}

// Every step in the Pads section: its jobs go on; the grid shows which pads sound and the header the clock, so a change of either
// redraws.
void app_pads_poll(app_t *app, uint32_t now) {
    app->ui.clock_bpm = app->seq.bpm;
    app_render_poll(app, now);                                           // (a Sampler's EDIT page runs it in the synth section too)
    if (!in_pads(app)) return;
    if (pads_ui_tick(&app->ui)) app->dirty = true;                       // a transient scan finished
    app_capture_poll(app, now);
    const uint64_t pm = audio_pads_playing();
    if (pm != app->pads_shown) { app->pads_shown = pm; app->dirty = true; }
    int bar = 0, beat = 0, frac = 0;
    const bool run = audio_transport(&bar, &beat, &frac);
    const uint32_t cs = run ? (uint32_t)bar << 4 | (uint32_t)beat << 1 | (frac < 64) | 1u << 31 : 0;
    if (cs != app->clock_shown) { app->clock_shown = cs; app->dirty = true; }
}
