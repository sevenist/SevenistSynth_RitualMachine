// The backtrack (ADR-067, 093): one sample, the song captured (app_capture.c "Capture song") or a file chosen on the OUT's page
// (core/scr_out.c), which the synth plays on its clock. The song says what it plays (track.cfg, one of the song's files); it goes to the output beside the sound, past the recorder.
#include "app/app_internal.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

char app_track_path[SONG_PATH_MAX];              // the loaded song's track.cfg (app_songs.c sets it)
#define TRACK_SAVE_MS 1500

/* ---------------- track.cfg ---------------- */

static int track_text(void *ctx, char *buf, int cap) {
    const backtrack_t *t = &((const app_t *)ctx)->track;
    const int n = snprintf(buf, (size_t)cap, "track %s\nbpm %u\nticks %ld\nlevel %u\noff %u\nstart %lu\nend %lu\n", t->file, (unsigned)t->bpm, (long)t->ticks,
                           (unsigned)t->level, (unsigned)t->off, (unsigned long)t->start, (unsigned long)t->end);
    return n < cap ? n : -1;
}

static bool track_parse(void *ctx, const char *txt) {
    backtrack_t t;
    backtrack_clear(&t);                                  // (a file from before the level has none: full)
    if (strncmp(txt, "track ", 6) != 0) return false;
    for (const char *line = txt; line && *line; line = strchr(line, '\n') ? strchr(line, '\n') + 1 : NULL) {
        if (!strncmp(line, "track ", 6)) {               // the name to the line's end (it may hold spaces)
            const char *end = line + 6 + strcspn(line + 6, "\r\n");
            snprintf(t.file, sizeof t.file, "%.*s", (int)(end - (line + 6)), line + 6);
        } else if (!strncmp(line, "bpm ", 4)) t.bpm = (uint16_t)atoi(line + 4);
        else if (!strncmp(line, "ticks ", 6)) t.ticks = (int32_t)atol(line + 6);
        else if (!strncmp(line, "level ", 6)) { const int v = atoi(line + 6); t.level = (uint8_t)(v < 0 ? 0 : v > 100 ? 100 : v); }
        else if (!strncmp(line, "off ", 4)) t.off = atoi(line + 4) != 0;
        else if (!strncmp(line, "start ", 6)) t.start = (uint32_t)strtoul(line + 6, NULL, 10);     // (neither: the whole file)
        else if (!strncmp(line, "end ", 4)) t.end = (uint32_t)strtoul(line + 4, NULL, 10);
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
    h = ((h ^ t->start) * 16777619u ^ t->end) * 16777619u;
    return ((h ^ (uint32_t)t->ticks) * 16777619u ^ t->bpm) * 16777619u ^ (uint32_t)(t->off | t->level << 1);
}

const persist_def_t app_track_keep = {.path = app_track_path, .to_text = track_text, .from_text = track_parse, .rev = track_rev, .delay_ms = TRACK_SAVE_MS};

/* ---------------- to the engine ---------------- */

// Every step, before the clock is set: the sample into the catalog, then the engine told when anything about the backtrack changed.
// A recording of the synth's sound leaves it out while it is heard: it joins the output after the recorder's tap (MasterOut's monitor).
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
    if (app->track_from.index >= 0 && (!app->seq.running || (int32_t)(audio_millis() - app->track_from.until) >= 0)) {   // it took over long ago
        app->track_from.index = -1;
        audio_track_from(-1, 0, 0, 0, 0);
        app->track_sent.level = 255;                                 // (said to the engine below)
    }
    if (index >= 0 && index != app->track_sent.index) audio_sample_prepare(index);      // (a .wav / .mp3: converted now)
    const int32_t ticks = index >= 0 ? t->ticks : 0;
    const uint8_t level = t->off ? 0 : t->level;
    if (index != app->track_sent.index || ticks != app->track_sent.ticks || level != app->track_sent.level || t->start != app->track_sent.start || t->end != app->track_sent.end) {
        app->track_sent.index = (int16_t)index;
        app->track_sent.ticks = ticks;
        app->track_sent.level = level;
        app->track_sent.start = t->start;
        app->track_sent.end = t->end;
        audio_track(index, ticks, level, t->start, t->end);
        if (!in_pads(app)) audio_set_params(&app->rack, &app->params);   // (in Pads the synth is not loaded: its next build takes it)
    }
}

void app_track_play_until(app_t *app, bool at_start) {
    const int bpm = app->seq.bpm > 0 ? app->seq.bpm : 120;
    app->track_from.index = -1;
    if (app->seq.running && app->track_sent.index >= 0) {
        app->track_from.index = app->track_sent.index;
        app->track_from.level = app->track_sent.level;
        app->track_from.at_start = at_start;
        app->track_from.start = app->track_sent.start;
        app->track_from.end = app->track_sent.end;
        app->track_from.until = audio_millis() + 5000u + (uint32_t)((int64_t)app->track.ticks * 2 * 60000 / (96 * bpm));    // (two passes)
    }
    audio_track_from(app->track_from.index, app->track_from.level, at_start, app->track_from.start, app->track_from.end);
}

bool app_track_take(app_t *app, const char *name) {
    const int index = app_sample_use(app, name, true);
    audio_sample_info_t in;
    if (index < 0 || !audio_sample_prepare(index) || !audio_sample_info(index, &in) || !in.frames) {
        popup_info(&app->popup, "BACKTRACK", index == LIB_FULL ? "No room for its sample" : "This sample cannot be read", 0, audio_millis(), POPUP_INFO_MS);
        app->dirty = true;
        return false;
    }
    if (strcmp(app->track.file, in.name)) backtrack_take(&app->track, in.name, in.frames, in.rate, app->seq.bpm);
    app->track.off = 0;
    app->track_missing = false;
    app->dirty = true;
    return true;
}

/* ---------------- its sample's versions, and the EDIT page on it ---------------- */

static void no_sample(app_t *app) { popup_info(&app->popup, "BACKTRACK", "Its sample is not on the card", 0, audio_millis(), POPUP_INFO_MS); app->dirty = true; }

bool app_track_load(app_t *app, const char *name, audio_sample_info_t *in) {
    const int index = app_sample_use(app, name, true);
    return index >= 0 && audio_sample_prepare(index) && audio_sample_info(index, in) && in->frames && in->rate;
}

bool app_track_version(app_t *app, const char *name, uint32_t start, uint32_t end) {
    backtrack_t *t = &app->track;
    audio_sample_info_t was, in;
    const float own = app_track_load(app, t->file, &was) ? backtrack_own(t, was.frames, was.rate) : (float)t->bpm;
    if (!app_track_load(app, name, &in)) { no_sample(app); return false; }
    app_track_play_until(app, false);
    snprintf(t->file, sizeof t->file, "%s", name);
    backtrack_set_part(t, start, end, in.frames, in.rate, own, app->seq.bpm);
    app->track_missing = false;
    app->dirty = true;
    return true;
}

void app_track_edit_open(app_t *app) {
    const backtrack_t *t = &app->track;
    audio_sample_info_t in;
    if (!t->file[0] || app->ui.track_dub) return;
    if (!app_track_load(app, t->file, &in)) { no_sample(app); return; }
    app_smp_edit_show(app, SMP_ED_TRACK, t->file);
    app->ui.smp_pad.start = t->start;
    app->ui.smp_pad.end = t->end;
    app->ui.smp_pad.tail_ms = 0;
}
