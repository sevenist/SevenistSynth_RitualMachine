// The step sequencer in the application (core/seq.h; it plays in the engine, apps/ritual_machine/docs/DESIGN.md ADR-042).
//
// Patterns and chain (user, 2026-10-11: 8 patterns kept with the machine, the change at the pattern's end). app->seq is the pattern
// that plays and is edited; app->bank holds all of them. While it runs, the pattern that follows (the chain's next entry, or the
// one picked on the PATTERNS page) is handed to the engine ahead (audio_seq_queue); the engine goes on to it by itself when the
// playing pattern has played its steps, and says so (audio_seq_taken): that pattern then becomes app->seq. Stopped, a pattern is
// taken at once. On the card: system/config/seq.cfg (tempo, current pattern, chain), pattern1.cfg .. pattern8.cfg and, for a pattern
// with notes of other types than Poly, pattern1_types.cfg .., written a moment after the last change, one file per pass.
//
// Recording into the step sequencer from the keys (apps/ritual_machine/docs/DESIGN.md ADR-042; user, 2026-10-11: step entry + live). Rec is armed by
// Shift + Play or the key function Rec, in the synth section.
//   Stopped (step entry): the notes played go to the cursor's step, those pressed while others are held into the same step (a chord
//                         of SEQ_CHORD at most); when every key is up the cursor moves on. The step's other values stay.
//   Running (live):       a note goes to the step nearest to the moment it was pressed (the next one only when the pattern runs
//                         forward, in Poly), with the length it was held for; it adds to the step's chord (overdub). It is written once
//                         the playhead is on that step, so the sequencer does not play it a second time under the finger.
// Notes are stored without the pattern's transpose, so they come back at the pitch they were played.
#include "app/app_internal.h"
#include <stdio.h>
#include <string.h>

#include "hal/hal_mem.h"
#include "core/card_layout.h"

static seq_pattern_t *s_patterns;               // the stored patterns, then one to work with (live_of): bulk memory, taken once

#define SEQ_CFG_FILE STORAGE_DIR_CONFIG "/seq.cfg"
#define SEQ_SAVE_MS  2000
#define SEQ_LOOK_MS  250

/* ---------------- patterns and chain: to the engine ---------------- */

void app_seq_step(app_t *app, bool clock_running) {
    seq_bank_t *b = &app->bank;
    seq_t *q = &app->seq;
    if (!b->pat) { audio_seq_set(q); audio_set_clock(q->bpm, clock_running); return; }   // (no memory for the patterns: the one that plays)
    const int took = audio_seq_taken();
    if (took >= 0 && took < SEQ_PATTERNS) {                 // the engine went on to the queued pattern: it is the one shown and edited now
        seq_bank_select(b, q, took);
        if (b->chain_on) b->chain_pos = (uint8_t)((b->chain_pos + 1) % b->chain_len);
        b->next = -1;
        app->seq_queued = -1;
        app->dirty = true;
    }
    if (q->running && !app->seq_was_running && b->chain_on) {      // a run starts with the chain on: its first entry
        b->chain_pos = 0;
        if (b->chain[0] != b->cur) seq_bank_select(b, q, b->chain[0]);
    }
    if (!q->running && b->next >= 0) {                      // stopped before the picked pattern's turn came: it is taken now
        seq_bank_select(b, q, b->next);
        b->next = -1;
    }
    app->seq_was_running = q->running;
    if (app->ui.cursor >= q->steps) app->ui.cursor = q->steps - 1;

    // the pattern as it is now, then the clock, in this order, so that a Play starts both on the same beat
    audio_seq_set(q);
    audio_set_clock(q->bpm, clock_running);

    int want = -1;                                          // what follows the playing pattern
    if (q->running) want = b->chain_on ? b->chain[(b->chain_pos + 1) % b->chain_len] : b->next;
    if (want == app->seq_queued) return;
    if (want < 0) { if (audio_seq_queue(NULL, 0)) app->seq_queued = -1; return; }
    if (want == b->cur) seq_pattern_get(q, &b->pat[b->cur]);        // (itself again: as it is now)
    if (audio_seq_queue(&b->pat[want], want)) app->seq_queued = (int8_t)want;
}

// A linked pattern plays by itself: the chain is turned off (its entries stay).
void app_seq_link(app_t *app) {
    seq_bank_t *b = &app->bank;
    const int k = app->ui.seq_link - 1;
    if (k < 0 || k >= SEQ_PATTERNS || !b->pat) return;
    b->chain_on = 0;
    b->next = -1;
    if (app->seq.running) { if (k != b->cur) b->next = (int8_t)k; }
    else if (k != b->cur) seq_bank_select(b, &app->seq, k);
    if (app->ui.cursor >= app->seq.steps) app->ui.cursor = app->seq.steps - 1;
    app->dirty = true;
}

/* ---------------- patterns and chain: on the card ---------------- */

static void pattern_file(int k, int file, char *out, int n) {
    snprintf(out, (size_t)n, STORAGE_DIR_CONFIG "/pattern%d%s.cfg", k + 1, file == SEQ_FILE_NOTES ? "_types" : "");
}

static uint32_t cfg_hash(const app_t *app) {
    const seq_bank_t *b = &app->bank;
    uint32_t h = 2166136261u ^ (uint32_t)app->seq.bpm;
    h = (h * 16777619u) ^ b->cur;
    h = (h * 16777619u) ^ b->chain_on;
    for (int i = 0; i < b->chain_len && i < SEQ_CHAIN_MAX; i++) h = (h * 16777619u) ^ (uint32_t)(b->chain[i] + 1);
    return h * 16777619u;
}

// A pattern as it is now: the stored one, or for the current pattern what app->seq holds. NULL without the memory for them (nothing is saved then).
static const seq_pattern_t *live_of(const app_t *app, int k) {
    if (!app->bank.pat) return NULL;
    if (k != app->bank.cur) return &app->bank.pat[k];
    seq_pattern_get(&app->seq, &s_patterns[SEQ_PATTERNS]);
    return &s_patterns[SEQ_PATTERNS];
}

static uint32_t pattern_hash(const app_t *app, int k, int file) {
    const seq_pattern_t *const p = live_of(app, k);
    return p ? seq_pattern_hash(p, (seq_file_t)file) : 0;
}

static void mark_saved(app_t *app) {
    for (int k = 0; k < SEQ_PATTERNS; k++) for (int f = 0; f < SEQ_FILES; f++) app->pat_saved[k][f] = pattern_hash(app, k, f);
    app->seq_cfg_saved = cfg_hash(app);
}

void app_seq_init(app_t *app) {
    if (!s_patterns) s_patterns = (seq_pattern_t *)mem_bulk_alloc((SEQ_PATTERNS + 1) * sizeof(seq_pattern_t));
    seq_bank_init(&app->bank, s_patterns, &app->seq);
    app->ui.bank = &app->bank;
    app->ui.pattern = &app->seq;
    app->seq_queued = -1;
    app->seq_was_running = false;
    mark_saved(app);                                        // (what a card without these files stands for)
}

static bool unsaved(void *ctx) {
    const app_t *app = (const app_t *)ctx;
    if (cfg_hash(app) != app->seq_cfg_saved) return true;
    for (int k = 0; k < SEQ_PATTERNS; k++) for (int f = 0; f < SEQ_FILES; f++) if (pattern_hash(app, k, f) != app->pat_saved[k][f]) return true;
    return false;
}

static bool load(void *ctx) {
    app_t *app = (app_t *)ctx;
    bool any = false;
    int bpm = app->seq.bpm;
    char file[48];
    uint8_t missing = 0;
    _Static_assert(SEQ_PATTERNS <= 8, "a bit a pattern");
    if (storage_read(SEQ_CFG_FILE, g_storage_buf, STORAGE_FILE_MAX) >= 0 && seq_bank_from_text(&app->bank, &bpm, g_storage_buf)) { any = true; app->seq.bpm = bpm; }
    for (int k = 0; k < SEQ_PATTERNS && app->bank.pat; k++) {
        pattern_file(k, SEQ_FILE_PATTERN, file, sizeof file);
        bool has = storage_read(file, g_storage_buf, STORAGE_FILE_MAX) >= 0 && seq_pattern_from_text(&app->bank.pat[k], g_storage_buf);
        pattern_file(k, SEQ_FILE_NOTES, file, sizeof file);
        if (storage_read(file, g_storage_buf, STORAGE_FILE_MAX) >= 0) {       // (it may be there alone: a pattern with nothing in Poly)
            if (!has) seq_pattern_clear(&app->bank.pat[k]);
            has |= seq_notes_from_text(&app->bank.pat[k], g_storage_buf);
        }
        if (has) any = true; else missing |= (uint8_t)(1 << k);
    }
    if (!any) return false;
    for (int k = 0; k < SEQ_PATTERNS && app->bank.pat; k++) if (missing >> k & 1) seq_pattern_clear(&app->bank.pat[k]);   // a missing one is blank (the user, 2026-12-04)
    if (app->bank.pat) seq_bank_take(&app->bank, &app->seq); else app->bank.cur = 0;
    if (app->ui.cursor >= app->seq.steps) app->ui.cursor = app->seq.steps - 1;
    mark_saved(app);
    app->dirty = true;
    return true;
}

// Writes the first file that differs from the card.
static int save_one(void *ctx) {
    app_t *app = (app_t *)ctx;
    char file[48];
    for (int i = 0; i < SEQ_PATTERNS * SEQ_FILES; i++) {
        const int k = i / SEQ_FILES, f = i % SEQ_FILES;
        const uint32_t h = pattern_hash(app, k, f);
        if (h == app->pat_saved[k][f]) continue;
        const seq_pattern_t *const p = live_of(app, k);
        pattern_file(k, f, file, sizeof file);
        const int n = f == SEQ_FILE_NOTES ? seq_notes_to_text(p, g_storage_buf, STORAGE_FILE_MAX) : seq_pattern_to_text(p, g_storage_buf, STORAGE_FILE_MAX);
        if (n < 0 || !storage_write(file, g_storage_buf, n)) return PERSIST_FAILED;
        app->pat_saved[k][f] = h;
        return PERSIST_MORE;
    }
    const uint32_t h = cfg_hash(app);
    if (h == app->seq_cfg_saved) return PERSIST_DONE;
    const int n = seq_bank_to_text(&app->bank, app->seq.bpm, g_storage_buf, STORAGE_FILE_MAX);
    if (n < 0 || !storage_write(SEQ_CFG_FILE, g_storage_buf, n)) return PERSIST_FAILED;
    app->seq_cfg_saved = h;
    return PERSIST_MORE;
}

static uint32_t rev(void *ctx) { const app_t *app = (const app_t *)ctx; return pattern_hash(app, app->bank.cur, SEQ_FILE_PATTERN) ^ pattern_hash(app, app->bank.cur, SEQ_FILE_NOTES) ^ cfg_hash(app); }

// A file at a look, when the pattern has been still for a moment.
const persist_def_t app_seq_keep = {.load = load, .save = save_one, .changed = unsaved, .rev = rev, .delay_ms = SEQ_SAVE_MS, .look_ms = SEQ_LOOK_MS, .settle = true};

/* ---------------- recording from the keys ---------------- */

static seq_rec_note_t *slot_of(app_t *app, control_id_t ctl, int state) {
    for (int i = 0; i < SEQ_REC_NOTES; i++)
        if (app->rec.note[i].state == state && (state == SEQ_REC_FREE || app->rec.note[i].ctl == (uint8_t)ctl)) return &app->rec.note[i];
    return NULL;
}

void app_seq_rec_set(app_t *app, bool on) {
    if (in_pads(app)) on = false;
    if (on == app->rec.armed) return;
    memset(&app->rec, 0, sizeof app->rec);
    app->rec.armed = on;
    app->ui.seq_rec = on;
    app->ui.seq_erase = false;
    popup_info(&app->popup, "SEQUENCER", on ? "Rec on: play the notes" : "Rec off", 0, audio_millis(), POPUP_INFO_MS);
    app->dirty = true;
}

// A note of a live recording into its step: into the chord (a note that is there keeps its place), with its length.
static void write_live(app_t *app, const seq_rec_note_t *r) {
    seq_t *q = &app->seq;
    if (r->step >= q->steps) return;
    seq_step_t *st = &q->step[r->step];
    if (q->how.mode == SEQ_MODE_CLASSIC) {                  // one note a step, plain (its accent and slide are set by hand)
        memset(st->note, 0, sizeof st->note);
        st->note[0] = r->note;
        st->flags = 0;
        q->last_note = r->note;
        app->dirty = true;
        return;
    }
    int at = -1;
    for (int k = 0; k < SEQ_CHORD && at < 0; k++) if (st->note[k] == r->note) at = k;
    for (int k = 0; k < SEQ_CHORD && at < 0; k++) if (!st->note[k]) at = k;
    if (at < 0) at = 0;                                     // a full chord: its first note gives way
    st->note[at] = r->note;
    st->len = r->len;
    st->gate = 0;
    q->last_note = r->note;
    app->dirty = true;
}

void app_seq_note_down(app_t *app, control_id_t ctl, int note) {
    seq_rec_t *rc = &app->rec;
    seq_t *q = &app->seq;
    if (!rc->armed || in_pads(app)) return;
    note -= q->transpose;
    if (note < SEQ_NOTE_MIN || note > SEQ_NOTE_MAX) return;
    seq_rec_note_t *r = slot_of(app, ctl, SEQ_REC_FREE);
    if (!r) return;
    int step = 0, frac = 0;
    uint32_t count = 0;
    r->ctl = (uint8_t)ctl;
    r->note = (uint8_t)note;
    if (q->running && audio_seq_where(&step, &frac, &count)) {            // live: the nearest step
        const bool next = frac >= 128 && seq_goes_forward(q);
        r->step = (uint8_t)(next ? (step + 1) % q->steps : step);
        r->count = count + (next ? 1u : 0u);
        r->state = SEQ_REC_DOWN;
        return;
    }
    if (q->running) return;                                               // (it has not played its first step yet)
    if (app->ui.cursor >= q->steps) app->ui.cursor = q->steps - 1;        // step entry: the cursor's step
    seq_step_t *st = &q->step[app->ui.cursor];
    if (rc->entry_held == 0) {                                            // a new step: what it held goes
        memset(st->note, 0, sizeof st->note);
        rc->entry_n = 0;
    }
    if (q->how.mode == SEQ_MODE_CLASSIC) { st->note[0] = (uint8_t)note; st->flags = 0; rc->entry_n = 1; }
    else if (rc->entry_n < SEQ_CHORD) st->note[rc->entry_n++] = (uint8_t)note;
    q->last_note = (uint8_t)note;
    rc->entry_held++;
    r->state = SEQ_REC_ENTRY;
    app->dirty = true;
}

void app_seq_note_up(app_t *app, control_id_t ctl) {
    seq_rec_t *rc = &app->rec;
    seq_rec_note_t *r = slot_of(app, ctl, SEQ_REC_ENTRY);
    if (r) {                                                              // step entry: the last key up moves the cursor on
        r->state = SEQ_REC_FREE;
        if (rc->entry_held > 0 && --rc->entry_held == 0) {
            app->ui.cursor = (app->ui.cursor + 1) % app->seq.steps;
            app->dirty = true;
        }
        return;
    }
    r = slot_of(app, ctl, SEQ_REC_DOWN);
    if (!r) return;
    int step = 0, frac = 0;
    uint32_t count = r->count;
    int len = 1;
    if (audio_seq_where(&step, &frac, &count)) {                          // how long it was held, in steps, to the nearest one
        const int32_t held = (int32_t)((count - r->count) * 256u) + frac;
        len = (held + 128) / 256;
    }
    r->len = (uint8_t)(len < 1 ? 1 : len > SEQ_LEN_MAX ? SEQ_LEN_MAX : len);
    r->state = SEQ_REC_WAIT;
}

/* ---------------- erasing while it records (user, 2026-10-14) ---------------- */

// Back held while the live recording runs: every step the playhead is on while it is held becomes a rest with the default values
// (the pages only: in the menu Back keeps its own work). One Undo (the Tool row) brings back all that a hold erased.
static void erase_here(app_t *app) {
    seq_rec_t *rc = &app->rec;
    seq_t *q = &app->seq;
    int step = 0, frac = 0;
    uint32_t count = 0;
    if (!q->running || !audio_seq_where(&step, &frac, &count) || step < 0 || step >= q->steps) return;
    if (seq_step_is_rest(&q->step[step])) return;
    if (!rc->erase_kept) { seq_undo_keep(q); rc->erase_kept = true; }
    seq_step_empty(q, step);
    for (int i = 0; i < SEQ_REC_NOTES; i++)                                 // a note played into that step and not written yet goes too
        if (rc->note[i].state == SEQ_REC_WAIT && rc->note[i].step == step) rc->note[i].state = SEQ_REC_FREE;
    app->dirty = true;
}

bool app_seq_erase_down(app_t *app, control_id_t ctl) {
    seq_rec_t *rc = &app->rec;
    if (!rc->armed || !app->seq.running || in_pads(app) || app->ui.in_rack || app->ui.br_open) return false;
    rc->erase_ctl = (uint8_t)ctl;
    rc->erase_kept = false;
    app->ui.seq_erase = true;
    app->dirty = true;
    erase_here(app);
    return true;
}

static void erase_end(app_t *app) {
    app->rec.erase_ctl = CTL_NONE;
    app->ui.seq_erase = false;
    app->dirty = true;
}

void app_seq_erase_up(app_t *app, control_id_t ctl) {
    if (app->rec.erase_ctl != CTL_NONE && app->rec.erase_ctl == (uint8_t)ctl) erase_end(app);
}

/* ---------------- what the roll shows ---------------- */

#define SEQ_FOLLOW_HOLD_MS 4000

// The SEQUENCER page's roll follows the playhead while it runs (user, 2026-10-14): its page, its pitch. A move of the cursor or an
// edit of its step by hand (the UI counts them) holds the roll on the cursor for SEQ_FOLLOW_HOLD_MS, so a step can be edited on
// another page than the one that plays.
void app_seq_view(app_t *app, uint32_t now) {
    if (app->ui.seq_touch != app->seq_touch_seen) { app->seq_touch_seen = app->ui.seq_touch; app->seq_touched = true; app->seq_touch_ms = now; }
    if (app->seq_touched && now - app->seq_touch_ms >= SEQ_FOLLOW_HOLD_MS) app->seq_touched = false;
    const bool follow = app->seq.running && !app->seq_touched;
    if (follow != app->ui.seq_follow) { app->ui.seq_follow = follow; app->dirty = true; }
}

// Every step: the live notes whose step the playhead has reached are written (at once when the sequencer has stopped).
void app_seq_poll(app_t *app) {
    seq_rec_t *rc = &app->rec;
    if (rc->erase_ctl != CTL_NONE && (!rc->armed || !app->seq.running)) erase_end(app);     // (Rec went off, or it stopped, under the finger)
    if (!rc->armed) return;
    if (rc->erase_ctl != CTL_NONE) erase_here(app);
    int step = 0, frac = 0;
    uint32_t count = 0;
    const bool playing = app->seq.running && audio_seq_where(&step, &frac, &count);
    for (int i = 0; i < SEQ_REC_NOTES; i++) {
        seq_rec_note_t *r = &rc->note[i];
        if (r->state == SEQ_REC_DOWN && !playing) { r->len = 1; r->state = SEQ_REC_WAIT; }      // stopped under the finger
        if (r->state != SEQ_REC_WAIT) continue;
        if (playing && (int32_t)(count - r->count) < 0) continue;       // its step has not started yet
        write_live(app, r);
        r->state = SEQ_REC_FREE;
    }
}
