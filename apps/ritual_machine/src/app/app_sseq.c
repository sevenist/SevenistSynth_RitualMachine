// The Pads section's sample sequencer in the application (core/seq.h with samples = 1; ADR-060 stage 3; user, 2026-12-17: like the pads'
// sequencer but much simpler, one shot only). It is the synth sequencer's pattern model: one pattern (no bank, no chain) of 16 .. 64 steps in
// any of its types; a note of a step is one of 7 samples, which is the pad `transpose` (its first pad, "1st pad" in its setup) plus the sample.
// The engine plays it (audio_sseq_set; Engine::sseq_*) on the Pads clock, as one shots: it runs while the Pads section's clock does, unless
// its setup's "Seq" is Off.
// Live record (the pads' own, Select + Rec): while its page is on show, a push on one of its 7 pads goes to the step nearest to the push, as
// that sample, held for as long (a gate pad's length); it is written once the playhead is on that step, so it does not sound twice.
// On the card: system/config/smpseq.cfg (the pattern and Poly's steps) and smpseq_types.cfg (the other types' notes), as a pattern of the synth.
#include "app/app_internal.h"
#include "hal/hal_mem.h"
#include "core/card_layout.h"
#include <stdio.h>
#include <string.h>

#define SSEQ_FILE_PAT   "smpseq.cfg"            // in the loaded song's place (app_song_path)
#define SSEQ_FILE_NOTES "smpseq_types.cfg"
#define SSEQ_SAVE_MS    2000
#define SSEQ_LOOK_MS    250

// What the card holds of a file: the pattern's hash, and for the first file the on / off (a line "off" in it).
static uint32_t file_hash(const app_t *app, const seq_pattern_t *p, int f) {
    return seq_pattern_hash(p, (seq_file_t)f) ^ (f == SEQ_FILE_PATTERN && app->sseq.off ? 0x9E3779B9u : 0u);
}

static seq_pattern_t *s_pattern;                // the pattern as stored (and the other types' notes: its shelf): bulk memory, taken once

void app_sseq_init(app_t *app) {
    if (!s_pattern) s_pattern = (seq_pattern_t *)mem_bulk_alloc(sizeof(seq_pattern_t));
    seq_init_samples(&app->sseq);
    if (s_pattern) {
        seq_pattern_get(&app->sseq, s_pattern);
        app->sseq.shelf = &s_pattern->shelf;
    }
    app->ui.sseq = &app->sseq;
    for (int f = 0; f < SEQ_FILES; f++) app->sseq_saved[f] = 0;
    if (s_pattern) for (int f = 0; f < SEQ_FILES; f++) app->sseq_saved[f] = file_hash(app, s_pattern, f);
    memset(&app->srec, 0, sizeof app->srec);
}

void app_sseq_unwritten(app_t *app) {
    for (int f = 0; f < SEQ_FILES; f++) app->sseq_saved[f] = ~app->sseq_saved[f];
}

/* ---------------- live record ---------------- */

void app_sseq_pad_down(app_t *app, int pad) {
    const seq_t *q = &app->sseq;
    const int sample = pad - q->transpose;
    if (!app->prec.armed || !q->running || sample < 0 || sample >= SEQ_SAMPLES) return;
    int step = 0, frac = 0;
    uint32_t count = 0;
    if (!audio_sseq_where(&step, &frac, &count)) return;
    for (int i = 0; i < PSEQ_REC_NOTES; i++) {
        pseq_rec_note_t *r = &app->srec.note[i];
        if (r->state) continue;
        const bool next = frac >= 128 && seq_goes_forward(q);
        r->pad = (uint8_t)sample;
        r->step = (uint8_t)(next ? (step + 1) % q->steps : step);
        r->count = count + (next ? 1u : 0u);
        r->state = PSEQ_REC_DOWN;
        return;
    }
}

void app_sseq_pad_up(app_t *app, int pad) {
    const int sample = pad - app->sseq.transpose;
    for (int i = 0; i < PSEQ_REC_NOTES; i++) {
        pseq_rec_note_t *r = &app->srec.note[i];
        if (r->state != PSEQ_REC_DOWN || r->pad != sample) continue;
        int step = 0, frac = 0, len = 1;
        uint32_t count = r->count;
        if (audio_sseq_where(&step, &frac, &count)) len = ((int32_t)((count - r->count) * 256u) + frac + 128) / 256;
        r->len = (uint8_t)(len < 1 ? 1 : len > SEQ_LEN_MAX ? SEQ_LEN_MAX : len);
        r->state = PSEQ_REC_WAIT;
    }
}

// The recorded pushes whose step the playhead has reached are written (at once when it has stopped): into the step's chord.
static void rec_poll(app_t *app) {
    seq_t *q = &app->sseq;
    int step = 0, frac = 0;
    uint32_t count = 0;
    const bool playing = q->running && audio_sseq_where(&step, &frac, &count);
    for (int i = 0; i < PSEQ_REC_NOTES; i++) {
        pseq_rec_note_t *r = &app->srec.note[i];
        if (r->state == PSEQ_REC_DOWN && !playing) { r->len = 1; r->state = PSEQ_REC_WAIT; }
        if (r->state != PSEQ_REC_WAIT) continue;
        if (playing && (int32_t)(count - r->count) < 0) continue;       // its step has not started yet
        if (r->step < q->steps) {
            seq_step_t *const st = &q->step[r->step];
            const uint8_t note = (uint8_t)(SEQ_NOTE_MIN + r->pad);
            int at = -1;
            for (int k = 0; k < SEQ_CHORD && at < 0; k++) if (st->note[k] == note) at = k;
            for (int k = 0; k < SEQ_CHORD && at < 0; k++) if (!st->note[k]) at = k;
            st->note[at < 0 ? 0 : at] = note;                           // (a full chord: its first sample gives way)
            st->len = r->len; st->gate = 0;
            q->last_note = note;
            app->dirty = true;
        }
        r->state = PSEQ_REC_FREE;
    }
}

// Every step: the pattern to the engine (it plays with the Pads clock), the step that plays back.
void app_sseq_step(app_t *app) {
    seq_t *q = &app->sseq;
    q->running = in_pads(app) && app->pads_run && !q->off;
    audio_sseq_set(q);
    if (app->prec.armed) rec_poll(app);
    q->pos = q->running ? audio_sseq_pos() : -1;
    q->nodes = q->pos >= 0 ? audio_sseq_nodes() : 0;
    if (q->pos != app->sseq_pos_seen) { app->sseq_pos_seen = (int8_t)q->pos; if (in_pads(app)) app->dirty = true; }
    if (app->ui.smp_cursor >= q->steps) app->ui.smp_cursor = q->steps - 1;
}

/* ---------------- on the card ---------------- */

// The pattern as it is now, as a stored one (NULL without the memory for it: nothing is saved then).
static const seq_pattern_t *live(const app_t *app) {
    if (!s_pattern) return NULL;
    seq_pattern_get(&app->sseq, s_pattern);
    return s_pattern;
}

static bool unsaved(void *ctx) {
    const app_t *app = (const app_t *)ctx;
    const seq_pattern_t *const p = live(app);
    if (!p) return false;
    for (int f = 0; f < SEQ_FILES; f++) if (file_hash(app, p, f) != app->sseq_saved[f]) return true;
    return false;
}

static bool load(void *ctx) {
    app_t *app = (app_t *)ctx;
    if (!s_pattern) return false;
    char file[SONG_PATH_MAX];
    app_song_path(app, SSEQ_FILE_PAT, file, sizeof file);
    bool has = storage_read(file, g_storage_buf, STORAGE_FILE_MAX) >= 0 && seq_pattern_from_text(s_pattern, g_storage_buf);
    app->sseq.off = has && strstr(g_storage_buf, "\noff\n") != NULL;
    app_song_path(app, SSEQ_FILE_NOTES, file, sizeof file);
    if (storage_read(file, g_storage_buf, STORAGE_FILE_MAX) >= 0) {
        if (!has) seq_pattern_clear(s_pattern);
        has |= seq_notes_from_text(s_pattern, g_storage_buf);
    }
    if (!has) return false;
    seq_pattern_put(&app->sseq, s_pattern);
    app->sseq.shelf = &s_pattern->shelf;
    seq_samples_fit(&app->sseq);
    if (app->ui.smp_cursor >= app->sseq.steps) app->ui.smp_cursor = app->sseq.steps - 1;
    for (int f = 0; f < SEQ_FILES; f++) app->sseq_saved[f] = file_hash(app, live(app), f);
    app->dirty = true;
    return true;
}

// Writes the first file that differs from the card.
static int save_one(void *ctx) {
    app_t *app = (app_t *)ctx;
    const seq_pattern_t *const p = live(app);
    if (!p) return PERSIST_DONE;
    for (int f = 0; f < SEQ_FILES; f++) {
        const uint32_t h = file_hash(app, p, f);
        if (h == app->sseq_saved[f]) continue;
        int n = f == SEQ_FILE_NOTES ? seq_notes_to_text(p, g_storage_buf, STORAGE_FILE_MAX) : seq_pattern_to_text(p, g_storage_buf, STORAGE_FILE_MAX);
        if (n >= 0 && f == SEQ_FILE_PATTERN && app->sseq.off) n = n + 5 < STORAGE_FILE_MAX ? n + snprintf(g_storage_buf + n, 5, "off\n") : -1;
        char file[SONG_PATH_MAX];
        app_song_path(app, f == SEQ_FILE_NOTES ? SSEQ_FILE_NOTES : SSEQ_FILE_PAT, file, sizeof file);
        if (n < 0 || !storage_write(file, g_storage_buf, n)) return PERSIST_FAILED;
        app->sseq_saved[f] = h;
        return PERSIST_MORE;
    }
    return PERSIST_DONE;
}

static uint32_t rev(void *ctx) {
    const app_t *app = (const app_t *)ctx;
    const seq_pattern_t *const p = live(app);
    return p ? file_hash(app, p, SEQ_FILE_PATTERN) ^ file_hash(app, p, SEQ_FILE_NOTES) * 31u : 0;
}

const persist_def_t app_sseq_keep = {.load = load, .save = save_one, .changed = unsaved, .rev = rev, .delay_ms = SSEQ_SAVE_MS, .look_ms = SSEQ_LOOK_MS, .settle = true};
