#include "core/pad_seq.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

void pseq_clear(pseq_pattern_t *p) {
    memset(p, 0, sizeof *p);
    p->steps = SEQ_PAGE; p->rate = SQR_16; p->dir = SQD_FORWARD; p->swing = 0;
}

int pseq_lane_len(const pseq_pattern_t *p, int pad) {
    const int l = pad >= 0 && pad < 64 ? p->lane[pad] : 0;
    return l < 1 || l >= p->steps ? p->steps : l;
}

void pseq_lane_set(pseq_pattern_t *p, int pad, int len) {
    if (pad < 0 || pad > 63) return;
    p->lane[pad] = (uint8_t)(len < 1 || len >= p->steps ? 0 : len > 64 ? 64 : len);
}

int pseq_lane_step(const pseq_pattern_t *p, int pad, uint32_t slot) {
    const uint32_t n = (uint32_t)pseq_lane_len(p, pad);
    if (n < 2) return 0;
    if (p->dir == SQD_REVERSE) return (int)(n - 1 - slot % n);
    if (p->dir == SQD_PINGPONG) { const uint32_t j = slot % (2 * n - 2); return (int)(j < n ? j : 2 * n - 2 - j); }
    return (int)(slot % n);
}

int pseq_find(const pseq_pattern_t *p, int pad, int step) {
    for (int i = 0; i < p->n; i++) if (p->hit[i].pad == (uint32_t)pad && p->hit[i].step == (uint32_t)step) return i;
    return -1;
}

void pseq_remove(pseq_pattern_t *p, int index) {
    if (index < 0 || index >= p->n) return;
    p->hit[index] = p->hit[p->n - 1];                       // the last one takes its place
    memset(&p->hit[p->n - 1], 0, sizeof p->hit[0]);
    p->n--;
}

bool pseq_put(pseq_pattern_t *p, int pad, int step, int level, int prob, int ratchet, int len) {
    if (pad < 0 || pad > 63 || step < 0 || step > 63) return false;
    int i = pseq_find(p, pad, step);
    if (i < 0) {
        if (p->n >= PSEQ_HITS) return false;
        i = p->n++;
    }
    pseq_hit_t h;
    memset(&h, 0, sizeof h);
    h.pad = (uint32_t)pad; h.step = (uint32_t)step;
    h.level = (uint32_t)(clampi(level, 1, PSEQ_LEVEL_MAX + 1) - 1);
    h.prob = (uint32_t)clampi((prob + 5) / 10, 0, PSEQ_PROB_MAX);
    h.ratchet = (uint32_t)(clampi(ratchet, 1, 4) - 1);
    h.len = (uint32_t)(clampi(len, 1, 64) - 1);
    p->hit[i] = h;
    return true;
}

bool pseq_toggle(pseq_pattern_t *p, int pad, int step) {
    const int i = pseq_find(p, pad, step);
    if (i >= 0) { pseq_remove(p, i); return true; }
    return pseq_put(p, pad, step, PSEQ_LEVEL_MAX + 1, 100, 1, 1);
}

int pseq_clear_pad(pseq_pattern_t *p, int pad) {
    int n = 0;
    for (int i = p->n - 1; i >= 0; i--) if (p->hit[i].pad == (uint32_t)pad) { pseq_remove(p, i); n++; }
    return n;
}

uint64_t pseq_track(const pseq_pattern_t *p, int pad) {
    uint64_t m = 0;
    for (int i = 0; i < p->n; i++) if (p->hit[i].pad == (uint32_t)pad) m |= 1ull << p->hit[i].step;
    return m;
}

uint64_t pseq_used(const pseq_pattern_t *p) {
    uint64_t m = 0;
    for (int i = 0; i < p->n; i++) if (p->hit[i].step < p->steps) m |= 1ull << p->hit[i].pad;
    return m;
}

bool pseq_hit_adjust(pseq_hit_t *h, pseq_value_t what, int dir) {
    static const int max[PSH_COUNT] = {PSEQ_LEVEL_MAX, PSEQ_PROB_MAX, 3, 63, PSEQ_PITCH_MAX, PSEQ_NUDGE_MAX};
    const int old = what == PSH_LEVEL ? (int)h->level : what == PSH_PROB ? (int)h->prob : what == PSH_RATCHET ? (int)h->ratchet : what == PSH_LEN ? (int)h->len : what == PSH_NUDGE ? (int)h->nudge : h->pitch;
    const int v = clampi(old + dir, what == PSH_PITCH ? -PSEQ_PITCH_MAX : 0, max[what]);
    switch (what) {
        case PSH_LEVEL:   h->level = (uint32_t)v; break;
        case PSH_PROB:    h->prob = (uint32_t)v; break;
        case PSH_RATCHET: h->ratchet = (uint32_t)v; break;
        case PSH_LEN:     h->len = (uint32_t)v; break;
        case PSH_NUDGE:   h->nudge = (uint32_t)v; break;
        default:          h->pitch = (int8_t)v; break;
    }
    return v != old;
}

void pseq_hit_format(const pseq_hit_t *h, pseq_value_t what, char *out, int n) {
    switch (what) {
        case PSH_LEVEL:   snprintf(out, (size_t)n, "%d/16", (int)h->level + 1); break;
        case PSH_PROB:    snprintf(out, (size_t)n, "%d%%", (int)h->prob * 10); break;
        case PSH_RATCHET: snprintf(out, (size_t)n, "x%d", (int)h->ratchet + 1); break;
        case PSH_LEN:     snprintf(out, (size_t)n, "%d", (int)h->len + 1); break;
        case PSH_NUDGE:   if (h->nudge) snprintf(out, (size_t)n, "+%d%%", (int)h->nudge * 3); else snprintf(out, (size_t)n, "On time"); break;
        default:          snprintf(out, (size_t)n, h->pitch > 0 ? "+%d" : "%d", h->pitch); break;
    }
}

bool pseq_param_adjust(pseq_pattern_t *p, pseq_param_t k, int dir) {
    uint8_t *v = k == PSP_STEPS ? &p->steps : k == PSP_SWING ? &p->swing : k == PSP_RATE ? &p->rate : &p->dir;
    static const int lo[PSP_COUNT] = {1, 0, 0, 0}, hi[PSP_COUNT] = {SEQ_MAX_STEPS, 50, SQR_COUNT - 1, SQD_COUNT - 1}, st[PSP_COUNT] = {1, 5, 1, 1};
    const int nv = clampi(*v + dir * st[k], lo[k], hi[k]);
    const bool changed = nv != *v;
    *v = (uint8_t)nv;
    return changed;
}

void pseq_param_format(const pseq_pattern_t *p, pseq_param_t k, char *out, int n) {
    seq_t s;                                                 // (the rate's and the direction's names are the synth sequencer's)
    s.rate = p->rate; s.dir = p->dir;
    s.how = (seq_mode_t){.mode = SEQ_MODE_LIST};
    switch (k) {
        case PSP_STEPS: snprintf(out, (size_t)n, "%d", p->steps); break;
        case PSP_SWING: snprintf(out, (size_t)n, "%d%%", p->swing); break;
        case PSP_RATE:  seq_param_format(&s, SQP_RATE, out, (size_t)n); break;
        default:        seq_param_format(&s, SQP_DIR, out, (size_t)n); break;
    }
}

uint32_t pseq_hash(const pseq_pattern_t *p) {
    uint32_t h = 2166136261u;
    for (int i = 0; i < p->n; i++) {
        const pseq_hit_t *x = &p->hit[i];
        const uint32_t v = (uint32_t)x->pad | (uint32_t)x->step << 6 | (uint32_t)x->level << 12 | (uint32_t)x->prob << 16 | (uint32_t)x->ratchet << 20 | (uint32_t)x->len << 22 | (uint32_t)x->nudge << 28;
        h = (h ^ v) * 16777619u;
        h = (h ^ (uint8_t)x->pitch) * 16777619u;
    }
    h = (h ^ p->n) * 16777619u;
    h = (h ^ (uint32_t)(p->steps | p->rate << 8 | p->dir << 16 | p->swing << 24)) * 16777619u;
    for (int k = 0; k < 64; k++) if (p->lane[k]) h = (h ^ (uint32_t)(k | p->lane[k] << 8)) * 16777619u;
    return h;
}

static int pattern_text(const pseq_pattern_t *p, char *buf, int cap, const char *word) {
    int n = snprintf(buf, (size_t)cap, "# Ritual Machine pads pattern\npadpattern %d %d %d %d\n", p->steps, p->swing, p->rate, p->dir);
    bool lanes = false;
    for (int k = 0; k < 64 && n < cap; k++) {
        if (!p->lane[k]) continue;
        n += snprintf(buf + n, (size_t)(cap - n), lanes ? " %d=%d" : "lanes %d=%d", k, p->lane[k]);
        lanes = true;
    }
    if (lanes && n < cap) n += snprintf(buf + n, (size_t)(cap - n), "\n");
    for (int i = 0; i < p->n && n < cap; i++) {
        const pseq_hit_t *h = &p->hit[i];
        const int v[6] = {(int)h->level + 1, (int)h->prob * 10, (int)h->ratchet + 1, (int)h->len + 1, h->pitch, (int)h->nudge};
        static const int def[6] = {PSEQ_LEVEL_MAX + 1, 100, 1, 1, 0, 0};
        int used = 0;
        for (int k = 0; k < 6; k++) if (v[k] != def[k]) used = k + 1;
        n += snprintf(buf + n, (size_t)(cap - n), "%s %d %d", word, (int)h->pad, (int)h->step);
        for (int k = 0; k < used && n < cap; k++) n += snprintf(buf + n, (size_t)(cap - n), " %d", v[k]);
        if (n < cap) n += snprintf(buf + n, (size_t)(cap - n), "\n");
    }
    return n < cap ? n : -1;
}

int pseq_to_text(const pseq_pattern_t *p, char *buf, int cap) {
    const int n = pattern_text(p, buf, cap, "hit");
    return n >= 0 ? n : pattern_text(p, buf, cap, "h");     // (160 hits with every value set: the short word fits them)
}

#define EACH_LINE(line, txt) for (const char *line = txt; line && *line; line = strchr(line, '\n'), line = line ? line + 1 : NULL)

bool pseq_from_text(pseq_pattern_t *p, const char *txt) {
    pseq_pattern_t r;
    bool is = false;
    pseq_clear(&r);
    EACH_LINE(line, txt) {
        int a = 0, b = 0, c = 0, d = 0;
        int v[8] = {0, 0, PSEQ_LEVEL_MAX + 1, 100, 1, 1, 0, 0};
        if (sscanf(line, "padpattern %d %d %d %d", &a, &b, &c, &d) == 4) {
            r.steps = (uint8_t)clampi(a, 1, SEQ_MAX_STEPS); r.swing = (uint8_t)clampi(b, 0, 50);
            r.rate = (uint8_t)clampi(c, 0, SQR_COUNT - 1); r.dir = (uint8_t)clampi(d, 0, SQD_COUNT - 1);
            is = true;
            continue;
        }
        if (!strncmp(line, "lanes ", 6)) {
            const char *l = line + 6;
            for (;;) {
                while (*l == ' ') l++;
                int pad = 0, len = 0, used = 0;
                if (sscanf(l, "%d=%d%n", &pad, &len, &used) != 2) break;
                l += used;
                if (pad >= 0 && pad < 64) r.lane[pad] = (uint8_t)clampi(len, 0, 64);
            }
            continue;
        }
        const char *s = !strncmp(line, "hit ", 4) ? line + 4 : !strncmp(line, "h ", 2) ? line + 2 : NULL;
        if (!s) continue;
        int k = 0;                                          // the line's numbers (and no further than the line)
        while (k < 8) {
            while (*s == ' ') s++;
            if (*s == '\n' || *s == '\r' || !*s) break;
            char *end = NULL;
            const long x = strtol(s, &end, 10);
            if (end == s) break;
            v[k++] = (int)x;
            s = end;
        }
        if (k < 2 || !pseq_put(&r, v[0], v[1], v[2], v[3], v[4], v[5])) continue;
        pseq_hit_t *const put = &r.hit[pseq_find(&r, v[0], v[1])];
        put->pitch = (int8_t)clampi(v[6], -PSEQ_PITCH_MAX, PSEQ_PITCH_MAX);
        put->nudge = (uint32_t)clampi(v[7], 0, PSEQ_NUDGE_MAX);
    }
    if (is) *p = r;
    return is;
}

/* ---------------- the tools ---------------- */

static bool of(int pad, const pseq_hit_t *h) { return pad < 0 || h->pad == (uint32_t)pad; }

void pseq_wipe(pseq_pattern_t *p, int pad) {
    for (int i = p->n - 1; i >= 0; i--) if (of(pad, &p->hit[i])) pseq_remove(p, i);
}

void pseq_copy(const pseq_pattern_t *p, int pad, pseq_clip_t *c) {
    c->p = *p;
    c->kind = pad < 0 ? PSC_PATTERN : PSC_TRACK;
    c->pad = (uint8_t)(pad < 0 ? 0 : pad);
    for (int i = c->p.n - 1; i >= 0; i--) if (!of(pad, &c->p.hit[i])) pseq_remove(&c->p, i);
}

pseq_paste_t pseq_paste(pseq_pattern_t *p, int pad, const pseq_clip_t *c) {
    if (c->kind == PSC_NONE) return PSW_NOTHING;
    if (pad < 0) {
        if (c->kind != PSC_PATTERN) return PSW_TRACK;
        *p = c->p;
        return PSW_OK;
    }
    const int from = c->kind == PSC_TRACK ? c->pad : pad;
    int add = 0, mine = 0;
    for (int i = 0; i < c->p.n; i++) add += of(from, &c->p.hit[i]);
    for (int i = 0; i < p->n; i++) mine += of(pad, &p->hit[i]);
    if (p->n - mine + add > PSEQ_HITS) return PSW_FULL;
    pseq_wipe(p, pad);
    p->lane[pad] = c->p.lane[from];
    for (int i = 0; i < c->p.n; i++) {
        if (!of(from, &c->p.hit[i])) continue;
        p->hit[p->n] = c->p.hit[i];
        p->hit[p->n++].pad = (uint32_t)pad;
    }
    return PSW_OK;
}

void pseq_shift(pseq_pattern_t *p, int pad, int dir) {
    for (int i = 0; i < p->n; i++) {
        const int n = pseq_lane_len(p, p->hit[i].pad);       // (round the track's own length)
        if (of(pad, &p->hit[i]) && (int)p->hit[i].step < n) p->hit[i].step = (uint32_t)((p->hit[i].step + n + dir) % n);
    }
}

bool pseq_double(pseq_pattern_t *p) {
    const int len = p->steps;
    if (len * 2 > SEQ_MAX_STEPS) return false;
    int first = 0, past = 0;
    for (int i = 0; i < p->n; i++) {
        first += p->hit[i].step < len;
        past += p->hit[i].step >= len && p->hit[i].step < 2 * len;     // (left over from a longer length: the copies replace them)
    }
    if (p->n - past + first > PSEQ_HITS) return false;
    for (int i = p->n - 1; i >= 0; i--) if (p->hit[i].step >= len && p->hit[i].step < 2 * len) pseq_remove(p, i);
    for (int i = 0, n = p->n; i < n; i++) {
        if (p->hit[i].step >= len) continue;
        p->hit[p->n] = p->hit[i];
        p->hit[p->n++].step = (uint32_t)(p->hit[i].step + len);
    }
    p->steps = (uint8_t)(2 * len);
    return true;
}

/* ---------------- undo ---------------- */

#define UNDO_SLOTS (PSEQ_UNDO + 1)

static void undo_commit(pseq_undo_t *u) {
    u->head = (uint8_t)((u->head + 1) % UNDO_SLOTS);
    if (u->count < PSEQ_UNDO) u->count++;
}

void pseq_edit_begin(pseq_bank_t *b) {
    if (!b->undo) return;
    pseq_undo_slot_t *s = &b->undo->slot[b->undo->head];
    s->p = b->pat[b->cur];
    s->pat = b->cur;
    s->settings = 0;
}

void pseq_edit_end(pseq_bank_t *b, uint32_t tag) {
    pseq_undo_t *u = b->undo;
    if (!u) return;
    pseq_undo_slot_t *s = &u->slot[u->head];
    const pseq_pattern_t *p = &b->pat[s->pat];
    if (pseq_hash(p) == pseq_hash(&s->p)) return;
    u->take = 0;                                            // (a take goes on in a level of its own)
    if (tag && tag == u->tag && u->count) return;
    s->settings = p->steps != s->p.steps || p->rate != s->p.rate || p->dir != s->p.dir || p->swing != s->p.swing || memcmp(p->lane, s->p.lane, sizeof p->lane) != 0;
    u->tag = tag;
    undo_commit(u);
}

void pseq_take(pseq_bank_t *b) {
    pseq_undo_t *u = b->undo;
    if (!u || (u->take >> b->cur & 1)) return;
    pseq_edit_begin(b);
    undo_commit(u);
    u->take |= (uint16_t)(1u << b->cur);
    u->tag = 0;
}

void pseq_take_end(pseq_bank_t *b) { if (b->undo) b->undo->take = 0; }

int pseq_undo(pseq_bank_t *b) {
    pseq_undo_t *u = b->undo;
    if (!u || !u->count) return -1;
    u->head = (uint8_t)((u->head + UNDO_SLOTS - 1) % UNDO_SLOTS);
    u->count--;
    u->take = 0; u->tag = 0;
    const pseq_undo_slot_t *s = &u->slot[u->head];
    pseq_pattern_t *p = &b->pat[s->pat];
    if (s->settings) *p = s->p;
    else { memcpy(p->hit, s->p.hit, sizeof p->hit); p->n = s->p.n; }
    return s->pat;
}

void pseq_undo_clear(pseq_bank_t *b) { if (b->undo) { b->undo->head = b->undo->count = 0; b->undo->take = 0; b->undo->tag = 0; } }

/* ---------------- the song ---------------- */

bool pseq_song_next(const pseq_bank_t *b, int *pos, int *pass) {
    if (b->pos >= b->len) { *pos = b->sel < b->len ? b->sel : 0; *pass = 0; return true; }
    *pos = b->pos; *pass = b->pass + 1;
    if (*pass < b->song[b->pos].rep) return true;
    *pass = 0;
    if (b->loop_on && b->pos == b->loop_b) *pos = b->loop_a;
    else if (b->pos + 1 < b->len) *pos = b->pos + 1;
    else return false;
    return true;
}

bool pseq_song_insert(pseq_bank_t *b, int at) {
    if (b->len >= PSEQ_SONG || at < 0 || at >= b->len) return false;
    memmove(&b->song[at + 2], &b->song[at + 1], (size_t)(b->len - at - 1) * sizeof b->song[0]);
    b->song[at + 1] = b->song[at];
    b->len++;
    if (b->loop_on && b->loop_a > at) b->loop_a++;
    if (b->loop_on && b->loop_b > at) b->loop_b++;
    if (b->pos < PSEQ_SONG && b->pos > at) b->pos++;
    return true;
}

bool pseq_song_remove(pseq_bank_t *b, int at) {
    if (b->len <= 1 || at < 0 || at >= b->len) return false;
    memmove(&b->song[at], &b->song[at + 1], (size_t)(b->len - at - 1) * sizeof b->song[0]);
    b->len--;
    if (b->loop_on) {
        if (at < b->loop_a) { b->loop_a--; b->loop_b--; }
        else if (at <= b->loop_b) { if (b->loop_a == b->loop_b) b->loop_on = 0; else b->loop_b--; }
    }
    if (b->pos < PSEQ_SONG && b->pos > at) b->pos--;
    if (b->pos < PSEQ_SONG && b->pos >= b->len) b->pos = (uint8_t)(b->len - 1);
    if (b->sel >= b->len) b->sel = (uint8_t)(b->len - 1);
    return true;
}

void pseq_song_loop(pseq_bank_t *b, int at) {
    if (at < 0 || at >= b->len) return;
    if (!b->loop_on) { b->loop_on = 1; b->loop_a = b->loop_b = (uint8_t)at; }
    else if (at < b->loop_a) b->loop_a = (uint8_t)at;
    else if (at > b->loop_b) b->loop_b = (uint8_t)at;
    else b->loop_on = 0;
}

uint64_t pseq_song_mutes(const pseq_bank_t *b) { return b->song && b->pos < b->len ? b->song[b->pos].mutes : 0; }

bool pseq_pad_muted(const pseq_bank_t *b, int pad, bool own) {
    return (own || (pseq_song_mutes(b) >> pad & 1)) != ((b->flip >> pad & 1) != 0);
}

/* ---------------- the bank's text ---------------- */

int pseq_bank_to_text(const pseq_bank_t *b, char *buf, int cap) {
    int n = snprintf(buf, (size_t)cap, "# Ritual Machine pads sequencer (its patterns: padpat1.cfg .. padpat%d.cfg)\npadseq %d %d %d %d %d %d\nchain",
                     PSEQ_PATTERNS, b->on ? 1 : 0, b->cur + 1, b->song_on ? 1 : 0, b->loop_on ? 1 : 0, b->loop_a + 1, b->loop_b + 1);
    for (int i = 0; i < b->len && i < PSEQ_SONG && n < cap; i++) {
        const pseq_entry_t *e = &b->song[i];
        n += snprintf(buf + n, (size_t)(cap - n), " %d", e->pat + 1);
        if (e->rep > 1 && n < cap) n += snprintf(buf + n, (size_t)(cap - n), "x%d", e->rep);
        const unsigned long hi = (unsigned long)(e->mutes >> 32), lo = (unsigned long)(e->mutes & 0xFFFFFFFFu);
        if (hi && n < cap) n += snprintf(buf + n, (size_t)(cap - n), ":%lx%08lx", hi, lo);
        else if (lo && n < cap) n += snprintf(buf + n, (size_t)(cap - n), ":%lx", lo);
    }
    if (n < cap) n += snprintf(buf + n, (size_t)(cap - n), "\n");
    return n < cap ? n : -1;
}

bool pseq_bank_from_text(pseq_bank_t *b, const char *txt) {
    bool is = false;
    EACH_LINE(line, txt) {
        int a = 0, c = 0, d = 0, l = 0, la = 1, lb = 1;
        const int got = sscanf(line, "padseq %d %d %d %d %d %d", &a, &c, &d, &l, &la, &lb);
        if (got >= 3) {
            b->on = a ? 1 : 0;
            b->cur = (uint8_t)(clampi(c, 1, PSEQ_PATTERNS) - 1);
            b->song_on = d ? 1 : 0;
            b->loop_on = got == 6 && l ? 1 : 0;
            b->loop_a = (uint8_t)(clampi(la, 1, PSEQ_SONG) - 1);
            b->loop_b = (uint8_t)(clampi(lb, 1, PSEQ_SONG) - 1);
            is = true;
        } else if (!strncmp(line, "chain", 5) && (line[5] == ' ' || line[5] == '\n' || line[5] == '\r' || !line[5])) {
            const char *s = line + 5;
            int len = 0;
            while (len < PSEQ_SONG) {
                while (*s == ' ') s++;
                if (*s == '\n' || *s == '\r' || !*s) break;
                char *end = NULL;
                const long v = strtol(s, &end, 10);
                if (end == s) break;
                pseq_entry_t *e = &b->song[len++];
                e->pat = (uint8_t)(clampi((int)v, 1, PSEQ_PATTERNS) - 1);
                e->rep = 1; e->mutes = 0;
                s = end;
                if (*s == 'x') { e->rep = (uint8_t)clampi((int)strtol(s + 1, &end, 10), 1, PSEQ_REPEATS); s = end; }
                if (*s == ':') { e->mutes = strtoull(s + 1, &end, 16); s = end; }
            }
            if (len < 1) { b->song[0] = (pseq_entry_t){0, 0, 1}; len = 1; }
            b->len = (uint8_t)len;
        }
    }
    if (b->loop_a >= b->len || b->loop_b >= b->len || b->loop_a > b->loop_b) b->loop_on = 0;
    if (b->sel >= b->len) b->sel = 0;
    b->pos = PSEQ_NONE; b->pass = 0; b->flip = 0;
    b->next = -1;
    return is;
}

void pseq_bank_init(pseq_bank_t *b, pseq_pattern_t *patterns, pseq_entry_t *song) {
    memset(b, 0, sizeof *b);
    b->pat = patterns;
    b->song = song;
    for (int k = 0; k < PSEQ_PATTERNS; k++) pseq_clear(&patterns[k]);
    memset(song, 0, PSEQ_SONG * sizeof song[0]);
    song[0].rep = 1;
    b->on = 1;
    b->next = -1;
    b->len = 1;
    b->pos = PSEQ_NONE;
}
