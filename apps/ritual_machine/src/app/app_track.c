// The backtrack (ADR-067): the song captured as one sample (app_capture.c "Capture song"), which the synth plays on its clock. The
// song says what it plays (track.cfg, one of the song's files), the sound says where it sits (a Sampler with Play = Song, else OUT).
#include "app/app_internal.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

char app_track_path[SONG_PATH_MAX];              // the loaded song's track.cfg (app_songs.c sets it)
#define TRACK_SAVE_MS 1500

/* ---------------- track.cfg ---------------- */

static int track_text(void *ctx, char *buf, int cap) {
    const backtrack_t *t = &((const app_t *)ctx)->track;
    const int n = snprintf(buf, (size_t)cap, "track %s\nbpm %u\nticks %ld\noff %u\n", t->file, (unsigned)t->bpm, (long)t->ticks, (unsigned)t->off);
    return n < cap ? n : -1;
}

static bool track_parse(void *ctx, const char *txt) {
    backtrack_t t = {0};
    if (strncmp(txt, "track ", 6) != 0) return false;
    for (const char *line = txt; line && *line; line = strchr(line, '\n') ? strchr(line, '\n') + 1 : NULL) {
        if (!strncmp(line, "track ", 6)) {               // the name to the line's end (it may hold spaces)
            const char *end = line + 6 + strcspn(line + 6, "\r\n");
            snprintf(t.file, sizeof t.file, "%.*s", (int)(end - (line + 6)), line + 6);
        } else if (!strncmp(line, "bpm ", 4)) t.bpm = (uint16_t)atoi(line + 4);
        else if (!strncmp(line, "ticks ", 6)) t.ticks = (int32_t)atol(line + 6);
        else if (!strncmp(line, "off ", 4)) t.off = atoi(line + 4) != 0;
    }
    if (t.file[0] && (!t.bpm || t.ticks <= 0)) return false;
    app_t *app = ctx;
    app->track = t;
    app->track_missing = false;
    return true;
}

static uint32_t track_rev(void *ctx) {
    const backtrack_t *t = &((const app_t *)ctx)->track;
    uint32_t h = 2166136261u;
    for (const char *s = t->file; *s; s++) h = (h ^ (uint8_t)*s) * 16777619u;
    return ((h ^ (uint32_t)t->ticks) * 16777619u ^ t->bpm) * 16777619u ^ t->off;
}

const persist_def_t app_track_keep = {.path = app_track_path, .to_text = track_text, .from_text = track_parse, .rev = track_rev, .delay_ms = TRACK_SAVE_MS};

/* ---------------- to the engine ---------------- */

// Every step, before the clock is set: the sample into the catalog, then the engine told when anything about the backtrack changed.
// A recording of the synth's sound leaves it out: it is muted while one runs (its place goes on).
void app_track_step(app_t *app) {
    backtrack_t *t = &app->track;
    int index = -1;
    if (t->file[0]) {
        index = app_lib_index(t->file);
        if (index < 0 && !app->track_missing && audio_sd_state() == SD_OK) {
            const int r = app_sample_use(app, t->file, false);
            if (r >= 0) index = r;
            else if (r == LIB_MISSING || r == LIB_FULL) {
                app->track_missing = true;                        // (not asked for again until the song or the card changes)
                popup_info(&app->popup, "BACKTRACK", r == LIB_FULL ? "No room for its sample" : "Its sample is not on the card", 0, audio_millis(), POPUP_INFO_MS);
                app->dirty = true;
            }
        }
    }
    const bool recording = app->capture.stage == 1 && app->capture.seq_mode;
    const bool on = !t->off && !recording;
    const int32_t ticks = index >= 0 ? t->ticks : 0;
    const uint16_t bpm = index >= 0 ? t->bpm : 0;
    if (index != app->track_sent.index || ticks != app->track_sent.ticks || bpm != app->track_sent.bpm || on != app->track_sent.on) {
        app->track_sent.index = (int16_t)index;
        app->track_sent.ticks = ticks;
        app->track_sent.bpm = bpm;
        app->track_sent.on = on;
        audio_track(index, ticks, bpm, on);
        if (!in_pads(app)) audio_set_params(&app->rack, &app->params);   // (in Pads the synth is not loaded: its next build takes it)
    }
    // at another tempo than the one it was captured at it is silent: said when the synth's run starts
    const bool run = !in_pads(app) && app->seq.running;
    if (run && !app->track_ran && index >= 0 && !t->off && (int)t->bpm != app->seq.bpm) {
        char text[40];
        snprintf(text, sizeof text, "Silent: it is at %u BPM", (unsigned)t->bpm);
        popup_info(&app->popup, "BACKTRACK", text, 0, audio_millis(), POPUP_INFO_MS);
        app->dirty = true;
    }
    app->track_ran = run;
}
