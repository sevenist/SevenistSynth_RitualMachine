// Fit (ADR-093): the backtrack's sample stretched so that its Length lasts what it does at the machine's tempo, the pitch kept: a new version
// of the sample (core/history.h), made on the card by the offline stretch (app_render.c's job), which then is the backtrack, at its own
// speed. A Fit starts from the sample before the last Fit, never from a stretched one: another tempo costs no quality. Its Undo is the
// overdubs' (app_overdub.c). Only the part that loops (Start..End) is stretched, as a loop: its ends meet (engine/offline/process.h). It is
// the whole new sample; points moved on that one are looked up in the sample before for the next Fit.
#include "app/app_internal.h"
#include "core/card_layout.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

#define FIT_WHAT "Tempo"                                // the version's "what was done": "Tempo 120", "TempoT 120" (Tonal); the EDIT page's own are "Fit .."

static backtrack_t s_of;                                // the backtrack the Fit was asked for
static int s_bpm;
static uint32_t s_part[2];                              // Start and End in the sample it is made from

static void say(app_t *app, const char *text) { popup_info(&app->popup, "FIT", text, 0, audio_millis(), POPUP_INFO_MS); app->dirty = true; }

int app_fit_of(const hist_ver_t *v) {
    if (!v) return 0;
    return !strncmp(v->what, FIT_WHAT " ", sizeof FIT_WHAT) ? 1 : !strncmp(v->what, FIT_WHAT "T ", sizeof FIT_WHAT + 1) ? 2 : 0;
}

// `file`, of the same Length, is the backtrack from now on, whatever plays.
static void take(app_t *app, const char *file, uint32_t start, uint32_t end, int bpm) {
    app_track_play_until(app, false);
    snprintf(app->track.file, sizeof app->track.file, "%s", file);
    app->track.start = start;
    app->track.end = end;
    app->track.bpm = (uint16_t)bpm;
    app->track_missing = false;
    app->dirty = true;
}

void app_fit_key(app_t *app) {
    pad_render_t *r = &app->render;
    const backtrack_t *t = &app->track;
    if (in_pads(app) || !t->file[0]) return;
    if (app->capture.stage || r->stage) { say(app, "Busy"); return; }
    if (audio_sd_state() != SD_OK) { say(app, "No card"); return; }
    const int bpm = app->seq.bpm > 0 ? app->seq.bpm : 120, how = app->ui.track_tonal ? 2 : 1;
    audio_sample_info_t in;
    if (!app_track_load(app, t->file, &in)) { say(app, "The backtrack is not loaded"); return; }
    const bool there = fabsf(backtrack_own(t, in.frames, in.rate) / (float)bpm - 1.0f) < 1e-4f;
    history_open(&app->history, t->file);
    const hist_ver_t *v = history_find(&app->history, t->file);
    const int made = app_fit_of(v);
    if (there && (!made || made == how)) { say(app, "It is at this tempo"); return; }
    char from[HISTORY_NAME];
    snprintf(from, sizeof from, "%s", made ? v->parent : t->file);
    audio_sample_info_t src = in;
    if (made && !app_track_load(app, from, &src)) {                                   // (the sample before the Fit is gone: from the stretched one)
        if (there) { say(app, "The sample before is not on the card"); return; }
        snprintf(from, sizeof from, "%s", t->file);
        src = in;
    }
    backtrack_t of = *t;                                                    // the loop in that sample
    if (made && strcmp(from, t->file)) {
        of.start = v->ptrim[0];
        of.end = v->ptrim[1];
        uint32_t s0;
        const double k = (double)backtrack_part(&of, src.frames, &s0) / in.frames;
        if (t->end && t->end < in.frames) of.end = s0 + (uint32_t)(t->end * k + 0.5);
        of.start = s0 + (uint32_t)(t->start * k + 0.5);
    }
    const uint32_t part = backtrack_part(&of, src.frames, &s_part[0]);
    s_part[1] = s_part[0] + part < src.frames ? s_part[0] + part : 0;
    const double ppm = (double)t->ticks * 60.0 * src.rate / (BACKTRACK_BEAT * (double)bpm) / part * 1e6;
    if (ppm < PROC_PPM_MIN || ppm > PROC_PPM_MAX) { say(app, "Too far: x0.25 to x4 only"); return; }
    if (fabs(ppm - 1e6) < 100.0) {                                          // back at its own tempo: the sample itself, no stretch
        take(app, from, s_part[0], s_part[1], bpm);
        say(app, "Its own tempo: not stretched");
        return;
    }
    if (!app_version_name(app, from, r->name)) { say(app, "Version history is full"); return; }
    audio_dir_close();                                                      // (the browser's folder list: the job wants its memory)
    if (!audio_render_part(from, r->name, how == 2 ? PROC_STRETCH_TONAL : PROC_STRETCH, (int)(ppm + 0.5), 1, s_part[0], s_part[1])) { say(app, "Busy, no card or no memory"); return; }
    s_of = *t;
    s_bpm = bpm;
    snprintf(r->what, sizeof r->what, "%s%s %d", FIT_WHAT, how == 2 ? "T" : "", bpm);
    snprintf(r->parent, sizeof r->parent, "%s", from);
    r->pad = RENDER_TRACK; r->op = how == 2 ? PROC_STRETCH_TONAL : PROC_STRETCH; r->chop = false; r->frames_in = src.frames; r->mod = 0;
    r->stage = 1;
    app->ui.render_pct = 0;
    app->ui.track_dub = TRACK_DUB_FIT;
    app->ui.track_dub_pct = 0;
    app->dirty = true;
}

void app_fit_adopt(app_t *app) {
    pad_render_t *r = &app->render;
    app_render_end(app);
    if (!backtrack_same(&app->track, &s_of)) {     // (another backtrack meanwhile: not its)
        char path[sizeof STORAGE_DIR_SAMPLES + PAD_NAME_MAX + 8];
        snprintf(path, sizeof path, STORAGE_DIR_SAMPLES "/%s.smp", r->name);
        storage_remove(path);
        say(app, "The backtrack changed: not fitted");
        return;
    }
    history_open(&app->history, r->parent);
    const bool added = history_add(&app->history, r->name, r->parent, r->what);
    history_set_trim(&app->history, r->name, (uint32_t[3]){s_part[0], s_part[1], 0}, (uint32_t[3]){0, 0, 0});
    const bool kept = added && history_save(&app->history);
    take(app, r->name, 0, 0, s_bpm);
    char text[40];
    snprintf(text, sizeof text, kept ? "At %d BPM, its pitch kept" : "At %d BPM, but it has no Undo", s_bpm);
    say(app, text);
}
