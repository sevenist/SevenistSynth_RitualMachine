// The Pads section's sequencer in the application (core/pad_seq.h; it plays in the engine, apps/ritual_machine/docs/DESIGN.md ADR-042 stage 3; user,
// 2026-10-12: a step grid with live record, one pattern over all 64 pads, patterns as on the synth, step mode by Select + Play).
//
// It plays while the Pads clock runs (Play) and it is on. The pattern that plays is edited in place (app->pbank.pat[cur], in bulk
// memory). What follows it (the song's next pass, or the pattern picked while it runs) is handed to the engine ahead, with the pads
// muted in it, which goes on to it at the pattern's end and says so, as for the synth's sequencer (app_seq.c); after the song's last
// pass it is handed nothing (PSEQ_END) and the run stops as that is taken. On the card: system/config/padseq.cfg and
// padpat1.cfg .. padpat16.cfg, written a moment after the last change, one file per pass.
//
// Step mode (Select + Play): the 16 pad keys are the selected pad's steps of the page shown (app_pads.c, scr_pads.c).
// Tools: a list on one pad's track (Back + pad) or on the pattern (STEPS' settings, Tools); Undo takes back 8 levels of takes, tools
// and hit edits (core/pad_seq.h). Back + pad while it records erases that pad's hits as the playhead passes.
// Live record (Select + Rec, while it runs): a pad pushed goes to the step nearest to the push, a Gate / Toggle pad with the length
// it was held for; it is written once the playhead is on that step, so the sequencer does not play it again under the finger.
#include "app/app_internal.h"
#include "hal/hal_mem.h"
#include "core/card_layout.h"
#include <stdio.h>
#include <string.h>

#define PSEQ_CFG_NAME "padseq.cfg"          // in the loaded song's place (app_song_path)
#define PSEQ_SAVE_MS  2000
#define PSEQ_LOOK_MS  250

static pseq_pattern_t *s_patterns;              // the patterns and the song: bulk memory, taken once
static pseq_entry_t   *s_song;
static pseq_undo_t    *s_undo;                  // ... Undo's levels and the clipboard with them
static pseq_clip_t    *s_clip;

static bool running(const app_t *app) { return in_pads(app) && app->pads_run && app->pbank.on; }

/* ---------------- to the engine ---------------- */

// What the engine holds of the queued pattern, to tell when it has to be sent again: its content and the pads muted in it.
static uint32_t queued_hash(const pseq_bank_t *b, int want, uint64_t mutes) {
    if (want < 0 || want >= PSEQ_PATTERNS) return 0;
    return (pseq_hash(&b->pat[want]) ^ (uint32_t)mutes) * 16777619u ^ (uint32_t)(mutes >> 32);
}

void app_pseq_step(app_t *app) {
    pseq_bank_t *b = &app->pbank;
    if (!b->pat) return;
    const int took = audio_pseq_taken();
    if (took == PSEQ_END && b->song_on && running(app)) {   // the song's last pass is over
        app->pads_run = false;
        app->pseq_queued = -1;
        app->dirty = true;
    } else if (took >= 0 && took < PSEQ_PATTERNS) {         // the engine went on to the queued pattern
        b->cur = (uint8_t)took;
        if (b->song_on) {
            if (app->pseq_next_pos != b->pos) b->flip = 0;  // (a hand mute lasts until the next entry)
            b->pos = app->pseq_next_pos;
            b->pass = app->pseq_next_pass;
        }
        b->next = -1;
        app->pseq_queued = -1;
        app->dirty = true;
    }
    const bool run = running(app);
    if (run && b->song_on) {
        if (!app->pseq_was_running) {                       // a run of the song starts at the selected entry
            b->pos = b->sel < b->len ? b->sel : 0;
            b->pass = 0;
            b->cur = b->song[b->pos].pat;
            b->flip = 0;
        }
    } else {
        if (b->pos < PSEQ_SONG && !run) b->cur = b->song[b->sel < b->len ? b->sel : 0].pat;   // (stopped: ready to play from there again)
        b->pos = PSEQ_NONE; b->pass = 0; b->flip = 0;
    }
    if (!run && b->next >= 0) { b->cur = (uint8_t)b->next; b->next = -1; }                            // picked, then stopped: taken now
    app->pseq_was_running = run;
    audio_pseq_set(&b->pat[b->cur], pseq_song_mutes(b), run);        // (before the clock is set: app_seq_step follows)
    audio_pads_flip(b->flip);

    int want = -1;
    uint64_t mutes = 0;
    if (run && b->song_on) {
        int pos = 0, pass = 0;
        if (pseq_song_next(b, &pos, &pass)) {
            want = b->song[pos].pat;
            mutes = b->song[pos].mutes;
            app->pseq_next_pos = (uint8_t)pos;
            app->pseq_next_pass = (uint8_t)pass;
        } else want = PSEQ_END;
    } else if (run) want = b->next;
    const uint32_t hash = queued_hash(b, want, mutes);
    if (want != app->pseq_queued || hash != app->pseq_queued_hash) {
        const bool sent = want < 0 ? audio_pseq_queue(NULL, 0, -1) : audio_pseq_queue(want == PSEQ_END ? NULL : &b->pat[want], mutes, want);
        if (sent) { app->pseq_queued = (int8_t)want; app->pseq_queued_hash = hash; }
    }
    int pos = run ? audio_pseq_pos() : -1;
    if (pos >= 0) {                                         // the selected pad's track may have a lane of its own length (polymeter)
        const pseq_pattern_t *cp = &b->pat[b->cur];
        const int pad = pads_ui_pad(&app->ui);
        int st = 0, fr = 0;
        uint32_t cnt = 0;
        if (pseq_lane_len(cp, pad) != cp->steps && audio_pseq_where(&st, &fr, &cnt)) pos = pseq_lane_step(cp, pad, cnt);
    }
    if (pos != app->ui.pseq_pos || run != app->ui.pseq_run) { app->ui.pseq_pos = (int8_t)pos; app->ui.pseq_run = run; if (in_pads(app)) app->dirty = true; }
}

/* ---------------- on the card ---------------- */

static void pattern_file(const app_t *app, int k, char *out, int n) {
    char name[16];
    snprintf(name, sizeof name, "padpat%d.cfg", k + 1);
    app_song_path(app, name, out, n);
}

static uint32_t cfg_hash(const app_t *app) {
    const pseq_bank_t *b = &app->pbank;
    uint32_t h = 2166136261u ^ b->on;
    h = (h * 16777619u) ^ (b->song_on ? 0 : b->cur);        // (the song moves the pattern at every entry: not a change to write)
    h = (h * 16777619u) ^ (uint32_t)(b->song_on | b->loop_on << 1 | b->loop_a << 8 | b->loop_b << 16);
    for (int i = 0; i < b->len && i < PSEQ_SONG; i++) {
        h = (h * 16777619u) ^ (uint32_t)(b->song[i].pat + 1 + (b->song[i].rep << 8));
        h = (h * 16777619u) ^ (uint32_t)b->song[i].mutes;
        h = (h * 16777619u) ^ (uint32_t)(b->song[i].mutes >> 32);
    }
    return h * 16777619u;
}

static uint32_t all_hash(const app_t *app) {
    if (!app->pbank.pat) return 0;                          // (no memory: no sequencer, nothing to keep)
    uint32_t h = cfg_hash(app);
    for (int k = 0; k < PSEQ_PATTERNS; k++) h = (h * 16777619u) ^ pseq_hash(&app->pbank.pat[k]);
    return h;
}

static void mark_saved(app_t *app) {
    for (int k = 0; k < PSEQ_PATTERNS; k++) app->ppat_saved[k] = pseq_hash(&app->pbank.pat[k]);
    app->pseq_cfg_saved = cfg_hash(app);
}

void app_pseq_init(app_t *app) {
    if (!s_patterns) s_patterns = (pseq_pattern_t *)mem_bulk_alloc(PSEQ_PATTERNS * sizeof(pseq_pattern_t));
    if (!s_song) s_song = (pseq_entry_t *)mem_bulk_alloc(PSEQ_SONG * sizeof(pseq_entry_t));
    if (!s_undo) s_undo = (pseq_undo_t *)mem_bulk_alloc(sizeof(pseq_undo_t));
    if (!s_clip) s_clip = (pseq_clip_t *)mem_bulk_alloc(sizeof(pseq_clip_t));
    if (s_clip) s_clip->kind = PSC_NONE;
    app_pseq_reset(app);
}

void app_pseq_reset(app_t *app) {
    memset(&app->pbank, 0, sizeof app->pbank);
    memset(&app->prec, 0, sizeof app->prec);
    app->pseq_queued = -1;
    app->pseq_queued_hash = 0;
    app->pseq_next_pos = PSEQ_NONE; app->pseq_next_pass = 0;
    app->pseq_was_running = false;
    if (!s_patterns || !s_song) return;                     // no memory: the Pads section has no sequencer
    pseq_bank_init(&app->pbank, s_patterns, s_song);
    app->pbank.undo = s_undo;                               // (no memory for it: no Undo, the rest works)
    pseq_undo_clear(&app->pbank);                           // (the clipboard stays: a track goes from one song to another)
    mark_saved(app);
}

void app_pseq_unwritten(app_t *app) {
    if (!app->pbank.pat) return;
    pseq_pattern_t p;
    pseq_clear(&p);
    for (int k = 0; k < PSEQ_PATTERNS; k++) app->ppat_saved[k] = pseq_hash(&p);     // (an empty pattern needs no file)
    app->pseq_cfg_saved = ~cfg_hash(app);
}

static bool unsaved(void *ctx) {
    const app_t *app = (const app_t *)ctx;
    if (!app->pbank.pat) return false;
    if (cfg_hash(app) != app->pseq_cfg_saved) return true;
    for (int k = 0; k < PSEQ_PATTERNS; k++) if (pseq_hash(&app->pbank.pat[k]) != app->ppat_saved[k]) return true;
    return false;
}

static bool load(void *ctx) {
    app_t *app = (app_t *)ctx;
    bool any = false;
    char file[SONG_PATH_MAX];
    if (!app->pbank.pat) return false;
    if ((app_song_path(app, PSEQ_CFG_NAME, file, sizeof file), storage_read(file, g_storage_buf, STORAGE_FILE_MAX)) >= 0 && pseq_bank_from_text(&app->pbank, g_storage_buf)) any = true;
    for (int k = 0; k < PSEQ_PATTERNS; k++) {
        pattern_file(app, k, file, sizeof file);
        if (storage_read(file, g_storage_buf, STORAGE_FILE_MAX) >= 0 && pseq_from_text(&app->pbank.pat[k], g_storage_buf)) any = true;
    }
    if (!any) return false;
    pseq_undo_clear(&app->pbank);                           // (the patterns are the card's now: nothing to take back)
    mark_saved(app);
    app->dirty = true;
    return true;
}

// Writes the first file that differs from the card.
static int save_one(void *ctx) {
    app_t *app = (app_t *)ctx;
    char file[SONG_PATH_MAX];
    for (int k = 0; k < PSEQ_PATTERNS; k++) {
        const uint32_t h = pseq_hash(&app->pbank.pat[k]);
        if (h == app->ppat_saved[k]) continue;
        pattern_file(app, k, file, sizeof file);
        const int n = pseq_to_text(&app->pbank.pat[k], g_storage_buf, STORAGE_FILE_MAX);
        if (n < 0 || !storage_write(file, g_storage_buf, n)) return PERSIST_FAILED;
        app->ppat_saved[k] = h;
        return PERSIST_MORE;
    }
    const uint32_t h = cfg_hash(app);
    if (h == app->pseq_cfg_saved) return PERSIST_DONE;
    const int n = pseq_bank_to_text(&app->pbank, g_storage_buf, STORAGE_FILE_MAX);
    app_song_path(app, PSEQ_CFG_NAME, file, sizeof file);
    if (n < 0 || !storage_write(file, g_storage_buf, n)) return PERSIST_FAILED;
    app->pseq_cfg_saved = h;
    return PERSIST_MORE;
}

static uint32_t rev(void *ctx) { return all_hash((const app_t *)ctx); }

// A file at a look, when the patterns have been still for a moment.
const persist_def_t app_pseq_keep = {.load = load, .save = save_one, .changed = unsaved, .rev = rev, .delay_ms = PSEQ_SAVE_MS, .look_ms = PSEQ_LOOK_MS, .settle = true};

/* ---------------- step mode, live record ---------------- */

void app_pseq_steps_set(app_t *app, bool on) {
    if (!in_pads(app) || !app->pbank.pat) on = false;
    if (on == app->ui.pad_steps) return;
    app->ui.pad_steps = on;
    if (on) { app->ui.pad_edit = false; app->ui.pad_smp = false; pads_ui_fx_open(&app->ui, false); }
    popup_info(&app->popup, "PADS", on ? "Steps: the pad keys are steps" : "Steps off", 0, audio_millis(), POPUP_INFO_MS);
    app->dirty = true;
}

// Step mode: pad key k of the page shown toggles the selected pad's hit on that step.
void app_pseq_step_key(app_t *app, int k) {
    pseq_bank_t *b = &app->pbank;
    if (!b->pat) return;
    pseq_pattern_t *p = &b->pat[b->cur];
    const int cursor = app->ui.pseq_step < p->steps ? app->ui.pseq_step : p->steps - 1;
    const int step = cursor / SEQ_PAGE * SEQ_PAGE + k;
    if (step >= p->steps) return;                           // past the pattern's end
    app->ui.pseq_step = (uint8_t)step;
    pseq_edit_begin(b);
    if (!pseq_toggle(p, pads_ui_pad(&app->ui), step)) popup_info(&app->popup, "PADS", "The pattern is full", 0, audio_millis(), POPUP_INFO_MS);
    pseq_edit_end(b, 0);
    app->dirty = true;
}

void app_pseq_rec_set(app_t *app, bool on) {
    if (!in_pads(app) || !app->pbank.pat) on = false;
    if (on == app->prec.armed) return;
    memset(&app->prec, 0, sizeof app->prec);
    memset(&app->srec, 0, sizeof app->srec);
    pseq_take_end(&app->pbank);
    app->prec.armed = on;
    app->ui.pseq_rec = on;
    popup_info(&app->popup, "PADS", on ? "Pattern rec on: play the pads" : "Pattern rec off", 0, audio_millis(), POPUP_INFO_MS);
    app->dirty = true;
}

static void rec_down(app_t *app, int pad, bool noted, int semis) {
    pseq_rec_t *rc = &app->prec;
    if (!rc->armed || !running(app)) return;
    const pseq_pattern_t *p = &app->pbank.pat[app->pbank.cur];
    int step = 0, frac = 0;
    uint32_t count = 0;
    if (!audio_pseq_where(&step, &frac, &count)) return;
    for (int i = 0; i < PSEQ_REC_NOTES; i++) {
        pseq_rec_note_t *r = &rc->note[i];
        if (r->state) continue;
        const bool next = frac >= 128 && p->dir == SQD_FORWARD;
        r->pad = (uint8_t)pad;
        r->noted = noted;
        r->pitch = (int8_t)semis;
        r->step = (uint8_t)(pseq_lane_len(p, pad) != p->steps ? pseq_lane_step(p, pad, count + (next ? 1u : 0u)) : next ? (step + 1) % p->steps : step);
        r->count = count + (next ? 1u : 0u);
        r->state = PSEQ_REC_DOWN;
        return;
    }
}

void app_pseq_pad_down(app_t *app, int pad) { rec_down(app, pad, false, 0); }
void app_pseq_note_down(app_t *app, int pad, int semitones) { rec_down(app, pad, true, semitones); }

static void rec_up(app_t *app, int pad, bool noted, int semis) {
    pseq_rec_t *rc = &app->prec;
    for (int i = 0; i < PSEQ_REC_NOTES; i++) {
        pseq_rec_note_t *r = &rc->note[i];
        if (r->state != PSEQ_REC_DOWN || r->pad != pad || r->noted != noted || r->pitch != semis) continue;
        int step = 0, frac = 0, len = 1;
        uint32_t count = r->count;
        if (audio_pseq_where(&step, &frac, &count)) len = ((int32_t)((count - r->count) * 256u) + frac + 128) / 256;
        r->len = (uint8_t)(len < 1 ? 1 : len > 64 ? 64 : len);
        r->state = PSEQ_REC_WAIT;
    }
}

void app_pseq_pad_up(app_t *app, int pad) { rec_up(app, pad, false, 0); }
void app_pseq_note_up(app_t *app, int pad, int semitones) { rec_up(app, pad, true, semitones); }

// Back + pad while it records: the held pads' hits on the step the playhead is on go. A hold is one Undo level.
static void erase_at(app_t *app, pseq_pattern_t *p, int step) {
    pseq_rec_t *rc = &app->prec;
    for (int pad = 0; pad < 64; pad++) {
        if (!(rc->erase >> pad & 1)) continue;
        const int at = pseq_find(p, pad, step);
        if (at < 0) continue;
        if (!(rc->erase_kept >> app->pbank.cur & 1)) {
            pseq_edit_begin(&app->pbank);
            pseq_remove(p, at);
            pseq_edit_end(&app->pbank, 0);
            rc->erase_kept |= (uint16_t)(1u << app->pbank.cur);
        } else pseq_remove(p, at);
        app->dirty = true;
    }
}

bool app_pseq_erase_pad(app_t *app, int pad) {
    if (!app->prec.armed || !running(app)) return false;
    if (!app->prec.erase) app->prec.erase_kept = 0;
    app->prec.erase |= 1ull << pad;
    return true;
}

void app_pseq_erase_end(app_t *app, int pad) {
    app->prec.erase = pad < 0 ? 0 : app->prec.erase & ~(1ull << pad);
}

/* ---------------- the tools ---------------- */

enum { TOOL_COPY, TOOL_PASTE, TOOL_CLEAR, TOOL_LEFT, TOOL_RIGHT, TOOL_LANE_LESS, TOOL_LANE_MORE, TOOL_DOUBLE, TOOL_UNDO, TOOL_COUNT };
static const char *const tool_name[TOOL_COUNT] = {"Copy", "Paste", "Clear", "Shift <", "Shift >", "Lane -", "Lane +", "Double", "Undo"};

// A track's list has no Double; the pattern's has no Lane (a lane is a pad's own length).
static bool tool_in(int tool, int pad) {
    if (tool == TOOL_DOUBLE) return pad < 0;
    if (tool == TOOL_LANE_LESS || tool == TOOL_LANE_MORE) return pad >= 0;
    return true;
}

// The list's line i.
static int tool_of(const app_t *app, int i) {
    for (int t = 0; t < TOOL_COUNT; t++) if (tool_in(t, app->tools_pad) && i-- == 0) return t;
    return -1;
}

static bool tool_label(void *ctx, int i, char *out, int n) {
    const int t = tool_of((const app_t *)ctx, i);
    snprintf(out, (size_t)n, "%s", t >= 0 && t < TOOL_COUNT ? tool_name[t] : "");
    return false;
}

static void on_tool(void *ctx, int choice) {
    app_t *app = ctx;
    pseq_bank_t *b = &app->pbank;
    if (choice < 0 || !in_pads(app) || !b->pat) return;
    const int tool = tool_of(app, choice), pad = app->tools_pad;
    pseq_pattern_t *p = &b->pat[b->cur];
    app->tools_choice = (uint8_t)tool;
    char t[28], l[8] = "";
    if (pad >= 0) pad_label(pad, l, sizeof l);
    const char *what = pad >= 0 ? l : "the pattern";
    switch (tool) {
        case TOOL_COPY:
            if (!s_clip) return;
            pseq_copy(p, pad, s_clip);
            snprintf(t, sizeof t, "Copied %s", what);
            break;
        case TOOL_PASTE: {
            pseq_edit_begin(b);
            const pseq_paste_t r = s_clip ? pseq_paste(p, pad, s_clip) : PSW_NOTHING;
            pseq_edit_end(b, 0);
            snprintf(t, sizeof t, "%s", r == PSW_NOTHING ? "Nothing copied" : r == PSW_TRACK ? "A track was copied" : r == PSW_FULL ? "The pattern is full" : "Pasted");
            break;
        }
        case TOOL_CLEAR:
            pseq_edit_begin(b);
            pseq_wipe(p, pad);
            pseq_edit_end(b, 0);
            snprintf(t, sizeof t, "Cleared %s", what);
            break;
        case TOOL_LEFT: case TOOL_RIGHT:
            pseq_edit_begin(b);
            pseq_shift(p, pad, tool == TOOL_LEFT ? -1 : 1);
            pseq_edit_end(b, 0);
            snprintf(t, sizeof t, "Shifted %s", what);
            break;
        case TOOL_LANE_LESS: case TOOL_LANE_MORE: {
            pseq_edit_begin(b);
            const int now = pseq_lane_len(p, pad);
            pseq_lane_set(p, pad, now + (tool == TOOL_LANE_MORE ? 1 : now > 1 ? -1 : 0));
            pseq_edit_end(b, 0);
            const int len = pseq_lane_len(p, pad);
            if (len == p->steps) snprintf(t, sizeof t, "%s lane: pattern (%d)", l, len);
            else snprintf(t, sizeof t, "%s lane: %d step%s", l, len, len == 1 ? "" : "s");
            break;
        }
        case TOOL_DOUBLE: {
            pseq_edit_begin(b);
            const bool ok = pseq_double(p);
            pseq_edit_end(b, 0);
            if (ok) snprintf(t, sizeof t, "Doubled: %d steps", p->steps);
            else snprintf(t, sizeof t, "%s", p->steps * 2 > SEQ_MAX_STEPS ? "64 steps at most" : "The pattern is full");
            break;
        }
        default: {
            const int back = pseq_undo(b);
            if (back < 0) snprintf(t, sizeof t, "Nothing to undo");
            else if (back != b->cur) snprintf(t, sizeof t, "Undone in pattern %d", back + 1);
            else snprintf(t, sizeof t, "Undone");
            break;
        }
    }
    popup_info(&app->popup, "TOOLS", t, 0, audio_millis(), POPUP_INFO_MS);
    app->dirty = true;
}

void app_pseq_tools_open(app_t *app, int pad) {
    if (!in_pads(app) || !app->pbank.pat) return;
    app->tools_pad = (int8_t)pad;
    char title[16], l[8];
    if (pad >= 0) { pad_label(pad, l, sizeof l); snprintf(title, sizeof title, "%s TRACK", l); }
    else snprintf(title, sizeof title, "PATTERN %d", app->pbank.cur + 1);
    int n = 0, at = 0;
    for (int tool = 0; tool < TOOL_COUNT; tool++) {
        if (!tool_in(tool, pad)) continue;
        if (tool == app->tools_choice) at = n;              // on the tool used last
        n++;
    }
    popup_choose_labels(&app->popup, title, n, at, tool_label, on_tool, app);
    app->dirty = true;
}

// Every step: the recorded pushes whose step the playhead has reached are written (at once when it has stopped).
void app_pseq_poll(app_t *app) {
    pseq_rec_t *rc = &app->prec;
    if (!rc->armed || !app->pbank.pat) return;
    pseq_pattern_t *p = &app->pbank.pat[app->pbank.cur];
    int step = 0, frac = 0;
    uint32_t count = 0;
    const bool playing = running(app) && audio_pseq_where(&step, &frac, &count);
    if (!running(app)) pseq_take_end(&app->pbank);          // (a stop ends the take: the next write is a new level)
    if (rc->erase && playing) erase_at(app, p, step);
    for (int i = 0; i < PSEQ_REC_NOTES; i++) {
        pseq_rec_note_t *r = &rc->note[i];
        if (r->state == PSEQ_REC_DOWN && !playing) { r->len = 1; r->state = PSEQ_REC_WAIT; }
        if (r->state != PSEQ_REC_WAIT) continue;
        if (playing && (int32_t)(count - r->count) < 0) continue;       // its step has not started yet
        if (r->step < p->steps) {
            pseq_take(&app->pbank);
            const int at = pseq_find(p, r->pad, r->step);
            if (at >= 0) p->hit[at].len = (uint32_t)(r->len - 1);        // a hit that is there keeps its level, chance and ratchet
            else if (!pseq_put(p, r->pad, r->step, PSEQ_LEVEL_MAX + 1, 100, 1, r->len))
                popup_info(&app->popup, "PADS", "The pattern is full", 0, audio_millis(), POPUP_INFO_MS);
            const int now = pseq_find(p, r->pad, r->step);
            if (now >= 0 && r->noted) p->hit[now].pitch = r->pitch;    // (played across the keys: the step takes its pitch)
            app->dirty = true;
        }
        r->state = PSEQ_REC_FREE;
    }
}
