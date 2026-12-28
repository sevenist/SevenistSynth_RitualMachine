#include "core/backtrack.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

void backtrack_clear(backtrack_t *t) {
    memset(t, 0, sizeof *t);
    t->level = 100;
}

float backtrack_tempo(int32_t ticks, uint32_t frames, uint32_t rate) {
    return ticks > 0 && frames && rate ? (float)((double)ticks / BACKTRACK_BEAT * 60.0 * rate / frames) : 0.0f;
}

static uint16_t whole(float bpm) { return (uint16_t)(bpm < 1.0f ? 1.0f : bpm > 65535.0f ? 65535.0f : bpm + 0.5f); }

static int32_t nearest_length(uint32_t frames, uint32_t rate, int bpm) {
    int32_t best = BACKTRACK_BAR;
    float best_d = 1e9f;
    for (int32_t ticks = BACKTRACK_BEAT; ticks <= 128 * BACKTRACK_BAR; ticks *= 2) {
        const float own = backtrack_tempo(ticks, frames, rate);
        const float d = own > 0 && bpm > 0 ? fabsf(log2f(own / (float)bpm)) : 1e9f;
        if (d < best_d) { best_d = d; best = ticks; }
    }
    return best;
}

void backtrack_take(backtrack_t *t, const char *file, uint32_t frames, uint32_t rate, int bpm) {
    snprintf(t->file, sizeof t->file, "%s", file);
    t->start = t->end = 0;
    t->ticks = nearest_length(frames, rate, bpm);
    t->bpm = whole(backtrack_tempo(t->ticks, frames, rate));
    t->off = 0;
}

uint32_t backtrack_part(const backtrack_t *t, uint32_t frames, uint32_t *start) {
    const uint32_t e = t->end && t->end < frames ? t->end : frames, s = t->start + 2 > e ? 0 : t->start;
    if (start) *start = s;
    return e - s;
}

float backtrack_own(const backtrack_t *t, uint32_t frames, uint32_t rate) { return backtrack_tempo(t->ticks, backtrack_part(t, frames, NULL), rate); }

bool backtrack_same(const backtrack_t *a, const backtrack_t *b) {
    return !strcmp(a->file, b->file) && a->start == b->start && a->end == b->end && a->ticks == b->ticks;
}

static bool near_tempo(float own, int bpm) { return own > 0 && bpm > 0 && fabsf(log2f(own / (float)bpm)) <= 0.501f; }

void backtrack_set_part(backtrack_t *t, uint32_t start, uint32_t end, uint32_t frames, uint32_t rate, float was, int bpm) {
    t->start = start;
    t->end = end;
    if (near_tempo(was, bpm) && !near_tempo(backtrack_own(t, frames, rate), bpm)) t->ticks = nearest_length(backtrack_part(t, frames, NULL), rate, bpm);
    t->bpm = whole(backtrack_own(t, frames, rate));
}

void backtrack_step_length(backtrack_t *t, int dir) {
    static const int32_t len[] = {
        BACKTRACK_BEAT, 2 * BACKTRACK_BEAT, 3 * BACKTRACK_BEAT, BACKTRACK_BAR, 2 * BACKTRACK_BAR, 3 * BACKTRACK_BAR, 4 * BACKTRACK_BAR,
        6 * BACKTRACK_BAR, 8 * BACKTRACK_BAR, 12 * BACKTRACK_BAR, 16 * BACKTRACK_BAR, 24 * BACKTRACK_BAR, 32 * BACKTRACK_BAR,
        48 * BACKTRACK_BAR, 64 * BACKTRACK_BAR, 96 * BACKTRACK_BAR, 128 * BACKTRACK_BAR };
    const int n = (int)(sizeof len / sizeof len[0]);
    int32_t to = t->ticks;
    if (dir > 0) { for (int i = 0; i < n; i++) if (len[i] > t->ticks) { to = len[i]; break; } }
    else for (int i = n - 1; i >= 0; i--) if (len[i] < t->ticks) { to = len[i]; break; }
    if (to == t->ticks || t->ticks <= 0) return;
    t->bpm = whole((float)t->bpm * (float)to / (float)t->ticks);
    t->ticks = to;
}

void backtrack_length_text(int32_t ticks, char *out, int n) {
    if (ticks > 0 && ticks % BACKTRACK_BAR && ticks % BACKTRACK_BEAT == 0 && ticks < 2 * BACKTRACK_BAR) {
        const int beats = (int)(ticks / BACKTRACK_BEAT);
        snprintf(out, (size_t)n, "%d beat%s", beats, beats == 1 ? "" : "s");
    } else snprintf(out, (size_t)n, "%g bar%s", round((double)ticks / BACKTRACK_BAR * 100.0) / 100.0, ticks == BACKTRACK_BAR ? "" : "s");
}
