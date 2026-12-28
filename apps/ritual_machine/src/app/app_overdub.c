// An overdub of the backtrack (ADR-093), one pass a push: from the loop's next start to the one after, the backtrack at its level and what
// is played over it are recorded as one sample, a new version of the backtrack's (core/history.h: "<name>~<n>"), which then is the
// backtrack, at full level, from a later start of the loop on. Nothing is overwritten; Undo is the version before, at the level it had.
// It runs on the capture's state (pad_capture_t, seq_mode REC_OVERDUB), so nothing else records or edits meanwhile. The take is thrown
// away when it is not one whole pass of the same loop: the sequencer stopped, another tempo, a card too slow (frames missing: the rest
// would be early).
#include "app/app_internal.h"
#include "core/card_layout.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define DUB_MAX_S 300                                   // the longest recording (app_capture.c CAPTURE_MAX_S)
#define DUB_WHAT  "Overdub"                             // the version's "what was done": "Overdub 80%", the level the layer before had

static backtrack_t s_of;                                // the backtrack the pass is recorded over
static const char *s_why;                               // why it was given up (NULL: it was not)

static void say(app_t *app, const char *text) { popup_info(&app->popup, "OVERDUB", text, 0, audio_millis(), POPUP_INFO_MS); app->dirty = true; }

static void state(app_t *app, int dub, int pct) {
    if (app->ui.track_dub == dub && app->ui.track_dub_pct == pct) return;
    app->ui.track_dub = (uint8_t)dub;
    app->ui.track_dub_pct = (uint8_t)pct;
    app->dirty = true;
}

static void end(app_t *app) {
    pad_capture_t *c = &app->capture;
    c->stage = 0; c->seq_mode = 0; c->seq_phase = 0;
    app->ui.seq_audio = false;
    state(app, TRACK_DUB_NONE, 0);
    app->dirty = true;
}

// What made version `v`: 0 an overdub, 1 / 2 a Fit, STEP_EDIT anything else (the EDIT page).
#define STEP_EDIT 3
static int last_step(const hist_ver_t *v) {
    if (!v) return 0;
    const int fit = app_fit_of(v);
    return fit ? fit : strncmp(v->what, DUB_WHAT " ", sizeof DUB_WHAT) ? STEP_EDIT : 0;
}

// The level the backtrack under version `v` had, -1 when it is no version. A Fit or an edit leaves the level as it is: `level`.
static int under_level(const hist_ver_t *v, int level) {
    const size_t n = sizeof DUB_WHAT - 1;
    if (!v) return -1;
    if (strncmp(v->what, DUB_WHAT " ", n + 1)) return level;
    const int l = atoi(v->what + n + 1);
    return l < 0 ? 0 : l > 100 ? 100 : l;
}

// What Undo can take off the backtrack, how many overdubs and what the last step was, a Fit or an edit: counted when its file changes (or the card does).
static void count_layers(app_t *app) {
    const char *file = app->track.file;
    if (audio_sd_state() != SD_OK || (!strcmp(app->track_seen, file) && app->track_seen_gen == audio_sd_generation())) return;
    int n = 0, fit = 0;
    if (strchr(file, '~')) {                                                // (no version: nothing to read)
        history_open(&app->history, file);
        const hist_ver_t *v = history_find(&app->history, file);
        fit = last_step(v);
        for (int k = 0; k < HISTORY_MAX && v && under_level(v, 0) >= 0; k++) {
            if (!last_step(v)) n++;
            v = history_find(&app->history, v->parent);
        }
    }
    snprintf(app->track_seen, sizeof app->track_seen, "%s", file);
    app->track_seen_gen = audio_sd_generation();
    app->ui.track_layers = (uint8_t)n;
    app->ui.track_fit = (uint8_t)fit;
    app->dirty = true;
}

static void give_up(app_t *app, const char *why) {
    if (app->capture.stage != 1 || s_why) return;
    s_why = why;
    audio_capture_stop();
}

void app_overdub_key(app_t *app) {
    pad_capture_t *c = &app->capture;
    backtrack_t *t = &app->track;
    if (c->stage && c->seq_mode == REC_OVERDUB) { give_up(app, "Given up"); return; }
    if (in_pads(app) || !t->file[0]) return;
    if (c->stage || app->render.stage) { say(app, "Busy"); return; }
    if (audio_sd_state() != SD_OK) { say(app, "No card"); return; }
    audio_sample_info_t in;
    const int index = app->track_sent.index, bpm = app->seq.bpm > 0 ? app->seq.bpm : 120;
    if (index < 0 || !audio_sample_info(index, &in) || strcmp(in.name, t->file)) { say(app, "The backtrack is not loaded"); return; }
    if (t->off || !t->level) { say(app, "The backtrack is off"); return; }    // (its pass would be without it)
    const float own = backtrack_own(t, in.frames, in.rate), speed = own > 0 ? (float)bpm / own : 0;
    if (speed > BACKTRACK_SPEED_MAX || speed < 1.0f / BACKTRACK_SPEED_MAX) { say(app, "It is silent at this tempo"); return; }
    const uint32_t rate = (uint32_t)audio_rate();
    const uint64_t frames = (uint64_t)t->ticks * 60u * rate / (96u * (uint32_t)bpm);
    if (frames > (uint64_t)DUB_MAX_S * rate) { say(app, "Loop over 5 minutes"); return; }
    if (!app_version_name(app, t->file, c->name)) { say(app, "Version history is full"); return; }
    audio_dir_close();
    if (!audio_capture_start_loop(c->name, t->ticks)) { say(app, "Busy, no card or no memory"); return; }
    s_of = *t;
    s_why = NULL;
    c->stage = 1; c->seq_mode = REC_OVERDUB; c->seq_phase = app->seq.running;   // phase 1: the run it is recorded in goes on
    c->ticks = t->ticks; c->bpm = (uint16_t)bpm; c->limit = (uint32_t)frames; c->frames = 0;
    app->ui.seq_audio = true;                                               // (the recording mark)
    state(app, TRACK_DUB_WAIT, 0);
    app->dirty = true;
}

static void adopt(app_t *app) {
    pad_capture_t *c = &app->capture;
    backtrack_t *t = &app->track;
    char what[sizeof ((hist_ver_t *)0)->what], text[40];
    snprintf(what, sizeof what, DUB_WHAT " %u%%", (unsigned)t->level);
    history_open(&app->history, s_of.file);
    const bool added = history_add(&app->history, c->name, s_of.file, what);
    history_set_trim(&app->history, c->name, (uint32_t[3]){s_of.start, s_of.end, 0}, (uint32_t[3]){0, 0, 0});   // (the pass is the whole new file)
    const bool kept = added && history_save(&app->history);
    app_track_play_until(app, true);
    t->start = t->end = 0;
    snprintf(t->file, sizeof t->file, "%s", c->name);
    t->level = 100;                                                         // (its level is in the take)
    t->bpm = c->bpm;
    app->track_missing = false;
    count_layers(app);
    snprintf(text, sizeof text, kept ? "Layer %d, at the next start" : "Added, but it has no Undo", app->ui.track_layers);
    end(app);
    say(app, text);
}

void app_overdub_poll(app_t *app, uint32_t now) {
    pad_capture_t *c = &app->capture;
    if (!c->stage) count_layers(app);
    if (c->seq_mode != REC_OVERDUB) return;
    if (c->stage == 1) {
        const backtrack_t *t = &app->track;
        if (!c->seq_phase && audio_capture_listening()) {                    // it waits: the run now, the loop starts with it
            seq_set_running(&app->seq, true);
            c->seq_phase = 1;
            app->dirty = true;
        }
        uint32_t frames = 0, dropped = 0;
        const int st = audio_capture_poll(&frames, &dropped), off_by = abs(app->seq.bpm - (int)c->bpm);
        if (st == CAPTURE_ST_ARMED || st == CAPTURE_ST_RECORDING) {
            if (c->seq_phase && !app->seq.running) give_up(app, "Stopped: nothing added");
            else if (off_by > (app->rack.cfg.clock_ext ? 1 : 0)) give_up(app, "Another tempo: nothing added");   // (an outside clock's is rounded)
            else if (!backtrack_same(t, &s_of) || t->off || !t->level) give_up(app, "It changed: nothing added");
        }
        if (st == CAPTURE_ST_ARMED) state(app, TRACK_DUB_WAIT, 0);
        else if (st == CAPTURE_ST_RECORDING) state(app, TRACK_DUB_REC, c->limit ? (int)((uint64_t)(frames < c->limit ? frames : c->limit) * 100 / c->limit) : 0);
        else if (st == CAPTURE_ST_FINISHING) state(app, TRACK_DUB_SAVE, 0);
        else if (st == CAPTURE_ST_DONE) {
            const uint32_t away = frames > c->limit ? frames - c->limit : c->limit - frames;
            if (!s_why && dropped) s_why = "Card too slow: nothing added";
            if (!s_why && away > c->limit / 50 + 2) s_why = app->seq.running ? "The clock moved: nothing added" : "Stopped: nothing added";
            if (s_why) {
                char path[sizeof STORAGE_DIR_SAMPLES + PAD_NAME_MAX + 8];
                snprintf(path, sizeof path, STORAGE_DIR_SAMPLES "/%s.smp", c->name);
                audio_capture_done();
                storage_remove(path);
                end(app);
                say(app, s_why);
                return;
            }
            c->frames = frames; c->stage = 2; c->since = now;
            app->ui.seq_audio = false;
            state(app, TRACK_DUB_SAVE, 0);
        } else {                                                            // empty, failed, idle: no file
            audio_capture_done();
            end(app);
            if (st == CAPTURE_ST_FAILED) popup_error(&app->popup, "OVERDUB", "The recording could not be written to the card.", NULL, NULL);
            else say(app, s_why ? s_why : "Nothing added");
        }
    }
    if (c->stage == 2) {
        if (app_sample_use(app, c->name, true) >= 0) { audio_capture_done(); adopt(app); }
        else if (now - c->since > 15000) {
            audio_capture_done();
            end(app);
            popup_error(&app->popup, "OVERDUB", "The recording did not show up in the library.", NULL, NULL);
        }
    }
}

void app_overdub_undo(app_t *app) {
    backtrack_t *t = &app->track;
    if (app->capture.stage || app->ui.track_dub) { say(app, "Busy"); return; }
    if (!t->file[0] || audio_sd_state() != SD_OK) { say(app, "No card"); return; }
    history_open(&app->history, t->file);
    const hist_ver_t *v = history_find(&app->history, t->file);
    const int level = under_level(v, t->level);
    const int step = last_step(v);
    if (level < 0) { say(app, "Nothing to undo"); return; }
    char to[HISTORY_NAME], text[40];
    snprintf(to, sizeof to, "%s", v->parent);
    const uint32_t start = v->ptrim[0], end = v->ptrim[1];                  // (the part of it that looped)
    audio_sample_info_t in;
    if (!app_track_load(app, to, &in)) { say(app, "The layer before is not on the card"); return; }
    if (step == STEP_EDIT) { if (!app_track_version(app, to, start, end)) return; }   // (an edit can change how long it is)
    else {
        app_track_play_until(app, false);
        snprintf(t->file, sizeof t->file, "%s", to);
        t->start = start;
        t->end = end;
        t->level = (uint8_t)level;
        t->bpm = (uint16_t)(backtrack_own(t, in.frames, in.rate) + 0.5f);
        app->track_missing = false;
    }
    count_layers(app);
    if (step) snprintf(text, sizeof text, step == STEP_EDIT ? "The edit is off" : "The Fit is off");
    else if (app->ui.track_layers) snprintf(text, sizeof text, "Back to layer %d", app->ui.track_layers);
    else snprintf(text, sizeof text, "Back to the loop");
    say(app, text);
}
