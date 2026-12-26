#include "core/seq.h"
#include "core/keyboard.h"
#include "core/pads.h"
#include "control/param.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// A setting of seq_t (an int): its descriptor (framework/control/param.h, whole numbers in the Ritual Machine's text style) and where
// it is. Rate and Dir are choices, written by seq_param_format.
typedef struct {
    param_desc_t d;
    size_t       offset;        // into seq_t
} seq_desc_t;

#define F(field) offsetof(seq_t, field)

static const seq_desc_t table[SQP_COUNT] = {
    [SQP_BPM]       = {{"BPM", 40, 240, 0, "", PARAM_INT, NULL, 1, 0, PARAM_TEXT_FIXED}, F(bpm)},
    [SQP_STEPS]     = {{"Steps", 1, SEQ_MAX_STEPS, 0, "", PARAM_INT, NULL, 1, 0, PARAM_TEXT_FIXED}, F(steps)},
    [SQP_TRANSPOSE] = {{"Trsp", -24, 24, 0, "st", PARAM_INT, NULL, 1, 0, PARAM_TEXT_FIXED}, F(transpose)},
    [SQP_SWING]     = {{"Swing", 0, 50, 0, "%", PARAM_INT, NULL, 5, 0, PARAM_TEXT_FIXED}, F(swing)},
    [SQP_RATE]      = {{"Rate", 0, SQR_COUNT - 1, 0, "", PARAM_INT, NULL, 1, 0, PARAM_TEXT_FIXED}, F(rate)},
    [SQP_DIR]       = {{"Dir", 0, SQD_COUNT - 1, 0, "", PARAM_INT, NULL, 1, 0, PARAM_TEXT_FIXED}, F(dir)},
    // the type's (bytes of seq_t.how; the pulse's: pulse_of)
    [SQP_MODE]      = {{"Type", 0, SEQ_MODES - 1, 0, "", PARAM_INT, NULL, 1, 0, PARAM_TEXT_FIXED}, F(how.mode)},
    [SQP_WAY]       = {{"Way", 0, SEQ_WAYS - 1, 0, "", PARAM_INT, NULL, 1, 0, PARAM_TEXT_FIXED}, F(how.way)},
    [SQP_CROSS]     = {{"Cross", 1, SEQ_CROSS_MAX, 0, "", PARAM_INT, NULL, 1, 0, PARAM_TEXT_FIXED}, F(how.cross)},
    [SQP_ANGLE]     = {{"Angle", 0, SEQ_ANGLES - 1, 0, "", PARAM_INT, NULL, 1, 0, PARAM_TEXT_FIXED}, F(how.angle)},
    [SQP_PULSE]     = {{"Len", 1, SEQ_MAX_STEPS, 0, "", PARAM_INT, NULL, 1, 0, PARAM_TEXT_FIXED}, 0},
    [SQP_HITS]      = {{"Hits", 1, SEQ_MAX_STEPS, 0, "", PARAM_INT, NULL, 1, 0, PARAM_TEXT_FIXED}, 0},
    [SQP_ROT]       = {{"Rot", 0, SEQ_MAX_STEPS - 1, 0, "", PARAM_INT, NULL, 1, 0, PARAM_TEXT_FIXED}, 0},
    [SQP_BARS]      = {{"Bars", 0, SEQ_BARS_COUNT - 1, 0, "", PARAM_INT, NULL, 1, 0, PARAM_TEXT_FIXED}, 0},
    [SQP_LIFE]      = {{"Life", 0, SEQ_LIFE_MAX, 0, "", PARAM_INT, NULL, 1, 0, PARAM_TEXT_FIXED}, F(how.life)},
    [SQP_ON]        = {{"Seq", 0, 1, 0, "", PARAM_INT, NULL, 1, 0, PARAM_TEXT_FIXED}, F(off)},     // (the sample sequencer's; up = on)
    [SQP_VIEW]      = {{"View", 0, SEQ_VIEWS - 1, 0, "", PARAM_INT, NULL, 1, 0, PARAM_TEXT_FIXED}, F(how.view)},
    [SQP_FILL]      = {{"Fill", 0, 1, 0, "", PARAM_INT, NULL, 1, 0, PARAM_TEXT_FIXED}, F(fill)},
};

static const seq_mode_t mode_new = {SEQ_MODE_LIST, SEQ_WAY_ZIGZAG, 8, 22, {SEQ_PAGE, 0, 0, 1}, {SEQ_PAGE, 4, 0, 1}, 16, SEQ_VIEW_ROLL, 0, {{0}}, {{0}}};

static seq_pulse_t *pulse_of(seq_mode_t *h) { return h->mode == SEQ_MODE_TREE ? &h->beat : &h->euclid; }

// Where a setting is: an int of seq_t, or a byte of its type's.
static int *int_at(seq_t *s, seq_param_id_t id) {
    return id < SQP_MODE ? (int *)((uint8_t *)s + table[id].offset) : NULL;
}
static uint8_t *byte_at(seq_t *s, seq_param_id_t id) {
    switch (id) {
        case SQP_PULSE: return &pulse_of(&s->how)->len;
        case SQP_HITS:  return &pulse_of(&s->how)->hits;
        case SQP_ROT:   return &pulse_of(&s->how)->rot;
        case SQP_BARS:  return s->how.mode == SEQ_MODE_BOUNCE ? &s->how.loop : &pulse_of(&s->how)->bars;
        default:        return (uint8_t *)s + table[id].offset;
    }
}
// Before the number of Euclid's notes changes: hits that follow it are fixed where they are.
static void pin_hits(seq_t *s) { if (s->how.mode == SEQ_MODE_EUCLID && !s->how.euclid.hits) s->how.euclid.hits = (uint8_t)seq_euclid_hits(&s->how, s->steps); }
static int param_get(const seq_t *s, seq_param_id_t id) {
    if (id == SQP_HITS && s->how.mode == SEQ_MODE_EUCLID) return seq_euclid_hits(&s->how, s->steps);
    const int *const v = int_at((seq_t *)s, id);                      // (read only)
    return v ? *v : *byte_at((seq_t *)s, id);
}

void seq_step_clear(seq_step_t *st) {
    for (int k = 0; k < SEQ_CHORD; k++) st->note[k] = 0;
    st->len = 1;
    st->vel = SEQ_VEL_DEFAULT;
    st->prob = 100;
    st->ratchet = 1;
    st->gate = 0;
    st->every = 0;
    st->flags = 0;
    st->nudge = 0;
}

bool seq_step_is_rest(const seq_step_t *st) {
    for (int k = 0; k < SEQ_CHORD; k++) if (st->note[k]) return false;
    return true;
}

/* ---------------- the types' notes ---------------- */

static const uint8_t k_new_note = 48;                                  // the note a hit or a node has when there is none to take

static void notes_new(int mode, seq_step_t *step, int *steps) {
    for (int k = 0; k < seq_steps_max(mode); k++) seq_step_clear(&step[k]);
    *steps = mode == SEQ_MODE_EUCLID ? 5 : mode == SEQ_MODE_BOUNCE ? 6 : mode == SEQ_MODE_TREE ? 1 : SEQ_PAGE;
    static const uint8_t walls[6] = {48, 51, 53, 55, 58, 60};           // six walls, a minor pentatonic: every bounce is heard
    if (mode == SEQ_MODE_BOUNCE) for (int k = 0; k < *steps; k++) step[k].note[0] = walls[k];
    if (mode == SEQ_MODE_EUCLID || mode == SEQ_MODE_TREE) for (int k = 0; k < *steps; k++) step[k].note[0] = k_new_note;   // (a pulse with nothing on it is no pulse)
    // Classic: a bass line with its accents and slides, so that Play is never silent.
    static const uint8_t line[SEQ_PAGE] = {36, 0, 36, 48, 0, 36, 39, 0, 36, 36, 0, 48, 46, 0, 43, 39};
    static const uint8_t mark[SEQ_PAGE] = {SEQ_ACCENT, 0, 0, SEQ_SLIDE, 0, 0, SEQ_ACCENT, 0, 0, SEQ_SLIDE, 0, SEQ_ACCENT, 0, 0, SEQ_SLIDE, 0};
    if (mode == SEQ_MODE_CLASSIC) for (int k = 0; k < SEQ_PAGE; k++) { step[k].note[0] = line[k]; step[k].flags = mark[k]; }
    // A board: four notes down its diagonal, so that Play is never silent: one in each row and column, all on the bishop's colour.
    static const uint8_t diagonal[4] = {48, 55, 60, 63};
    if (mode == SEQ_MODE_SNAKE) for (int k = 0; k < 4; k++) step[k * 5].note[0] = diagonal[k];
}

static seq_step_t *shelf_at(seq_shelf_t *sh, int mode) {
    switch (mode) {
        case SEQ_MODE_EUCLID: return sh->euclid;
        case SEQ_MODE_SNAKE:  return sh->snake;
        case SEQ_MODE_BOUNCE: return sh->bounce;
        case SEQ_MODE_TREE:   return sh->tree;
        case SEQ_MODE_CLASSIC: return sh->classic;
        default:              return sh->poly;
    }
}

static void shelf_new(seq_shelf_t *sh, int in_use) {
    memset(sh, 0, sizeof *sh);
    for (int m = 0; m < SEQ_MODES; m++) {
        int steps;
        if (m == in_use) continue;
        notes_new(m, shelf_at(sh, m), &steps);
        sh->steps[m] = (uint8_t)steps;
    }
}

// The notes in use go to the shelf, those of `mode` come into their place.
static void notes_swap(seq_step_t *step, int *steps, uint8_t *in_use, seq_shelf_t *sh, int mode) {
    memcpy(shelf_at(sh, *in_use), step, (size_t)seq_steps_max(*in_use) * sizeof *step);
    sh->steps[*in_use] = (uint8_t)*steps;
    seq_step_t *const from = shelf_at(sh, mode);
    const int n = seq_steps_max(mode);
    for (int k = n; k < SEQ_MAX_STEPS; k++) seq_step_clear(&step[k]);
    memcpy(step, from, (size_t)n * sizeof *step);
    *steps = sh->steps[mode];
    memset(from, 0, (size_t)n * sizeof *step);
    sh->steps[mode] = 0;
    *in_use = (uint8_t)mode;
}

void seq_samples_fit(seq_t *s) {
    if (!s->samples) return;
    for (int k = 0; k < SEQ_MAX_STEPS; k++)
        for (int v = 0; v < SEQ_CHORD; v++) {
            const int n = s->step[k].note[v];
            if (n) s->step[k].note[v] = (uint8_t)(n < SEQ_NOTE_MIN ? SEQ_NOTE_MIN : SEQ_NOTE_MIN + (n - SEQ_NOTE_MIN) % SEQ_SAMPLES);
        }
    if (s->last_note < SEQ_NOTE_MIN || s->last_note >= SEQ_NOTE_MIN + SEQ_SAMPLES) s->last_note = SEQ_NOTE_MIN;
}

bool seq_mode_set(seq_t *s, int mode) {
    if (mode < 0 || mode >= SEQ_MODES || mode == s->how.mode) return false;
    if (s->samples && mode == SEQ_MODE_CLASSIC) return false;            // (a line of pitches: not of samples)
    if (s->shelf) { notes_swap(s->step, &s->steps, &s->how.mode, s->shelf, mode); seq_samples_fit(s); return true; }
    s->how.mode = (uint8_t)mode;
    memset(s->how.node, 0, sizeof s->how.node);
    memset(s->how.wall, 0, sizeof s->how.wall);
    for (int k = 0; k < SEQ_MAX_STEPS; k++) seq_step_clear(&s->step[k]);
    notes_new(mode, s->step, &s->steps);
    seq_samples_fit(s);
    return true;
}

void seq_step_empty(seq_t *s, int step) {
    const uint8_t prob = s->step[step].prob;
    seq_step_clear(&s->step[step]);
    if (s->how.mode == SEQ_MODE_TREE) s->step[step].prob = prob;
}

void seq_init(seq_t *s) {
    static const uint8_t demo[SEQ_PAGE] = {48, 0, 55, 0, 60, 0, 55, 58, 48, 0, 55, 0, 63, 62, 60, 0};
    for (int i = 0; i < SEQ_MAX_STEPS; i++) seq_step_clear(&s->step[i]);
    for (int i = 0; i < SEQ_PAGE; i++) s->step[i].note[0] = demo[i];
    s->step[0].len = 2; s->step[4].len = 2; s->step[8].len = 2; s->step[14].len = 2;
    s->bpm = 110;
    s->steps = SEQ_PAGE;
    s->transpose = 0;
    s->swing = 0;
    s->rate = SQR_16;
    s->dir = SQD_FORWARD;
    s->how = mode_new;
    s->shelf = NULL;
    s->running = false;
    s->pos = -1;
    s->nodes = 0;
    s->id = 0;
    s->samples = 0;
    s->off = 0;
    s->last_note = 48;
}

void seq_init_samples(seq_t *s) {
    seq_init(s);
    for (int i = 0; i < SEQ_MAX_STEPS; i++) seq_step_clear(&s->step[i]);
    s->samples = 1;
    s->last_note = SEQ_NOTE_MIN;
}

/* ---------------- several patterns, the chain ---------------- */

void seq_pattern_clear(seq_pattern_t *p) {
    for (int k = 0; k < SEQ_MAX_STEPS; k++) seq_step_clear(&p->step[k]);
    p->steps = SEQ_PAGE; p->rate = SQR_16; p->dir = SQD_FORWARD; p->swing = 0; p->transpose = 0; p->how = mode_new;
    shelf_new(&p->shelf, SEQ_MODE_LIST);
}

void seq_pattern_get(const seq_t *s, seq_pattern_t *p) {
    memcpy(p->step, s->step, sizeof p->step);
    p->steps = (uint8_t)s->steps; p->rate = (uint8_t)s->rate; p->dir = (uint8_t)s->dir; p->swing = (uint8_t)s->swing;
    p->transpose = (int8_t)s->transpose;
    p->how = s->how;
    if (!s->shelf) shelf_new(&p->shelf, s->how.mode);
    else if (s->shelf != &p->shelf) p->shelf = *s->shelf;
}

void seq_pattern_put(seq_t *s, const seq_pattern_t *p) {
    memcpy(s->step, p->step, sizeof s->step);
    s->steps = p->steps; s->rate = p->rate; s->dir = p->dir; s->swing = p->swing; s->transpose = p->transpose; s->how = p->how;
}

void seq_bank_init(seq_bank_t *b, seq_pattern_t *patterns, seq_t *s) {
    memset(b, 0, sizeof *b);
    b->pat = patterns;
    b->next = -1;
    b->chain_len = 1;
    if (!patterns) return;
    for (int k = 0; k < SEQ_PATTERNS; k++) seq_pattern_clear(&b->pat[k]);
    seq_pattern_get(s, &b->pat[0]);
    s->shelf = &b->pat[0].shelf;
    s->id = 0;
}

void seq_bank_take(seq_bank_t *b, seq_t *s) {
    if (!b->pat) return;
    seq_pattern_put(s, &b->pat[b->cur]);
    s->shelf = &b->pat[b->cur].shelf;
    s->id = b->cur;
}

void seq_bank_select(seq_bank_t *b, seq_t *s, int k) {
    if (k < 0 || k >= SEQ_PATTERNS || !b->pat) return;
    seq_pattern_get(s, &b->pat[b->cur]);
    b->cur = (uint8_t)k;
    seq_bank_take(b, s);
}

static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

// The notes of a type in a stored pattern: the ones in use, or on its shelf.
static const seq_step_t *notes_of(const seq_pattern_t *p, int mode, int *steps) {
    const bool in_use = p->how.mode == mode;
    *steps = in_use ? p->steps : p->shelf.steps[mode];
    return in_use ? p->step : shelf_at((seq_shelf_t *)&p->shelf, mode);     // (read only)
}

static uint32_t fnv(uint32_t h, const void *data, size_t n) {
    const uint8_t *d = (const uint8_t *)data;
    for (size_t i = 0; i < n; i++) h = (h ^ d[i]) * 16777619u;
    return h;
}

// Which of the pattern's two files holds a type's notes.
static bool in_pattern_file(int mode) { return mode == SEQ_MODE_LIST || mode == SEQ_MODE_CLASSIC; }

uint32_t seq_pattern_hash(const seq_pattern_t *p, seq_file_t file) {
    uint32_t h = 2166136261u;
    for (int m = SEQ_MODE_LIST; m < SEQ_MODES; m++) {
        if (in_pattern_file(m) != (file == SEQ_FILE_PATTERN)) continue;
        int steps;
        const seq_step_t *const st = notes_of(p, m, &steps);
        h = fnv(fnv(h, st, (size_t)seq_steps_max(m) * sizeof *st), &steps, sizeof steps);
    }
    if (file == SEQ_FILE_NOTES) return fnv(fnv(h, p->how.node, sizeof p->how.node), p->how.wall, sizeof p->how.wall);
    const uint8_t set[5] = {p->rate, p->dir, p->swing, (uint8_t)p->transpose, p->how.mode};
    return fnv(fnv(h, set, sizeof set), &p->how, offsetof(seq_mode_t, node));
}

static const char *const mode_word[SEQ_MODES] = {"poly", "euclid", "snake", "bounce", "tree", "classic"};         // in a pattern's files

#define EACH_LINE(line, txt) for (const char *line = txt; line && *line; line = strchr(line, '\n'), line = line ? line + 1 : NULL)

// The lines of a type's notes, each beginning with `word`.
static int steps_to_text(const seq_step_t *step, int count, const char *word, char *buf, int cap, int n) {
    for (int k = 0; k < count && n < cap; k++) {
        const seq_step_t *st = &step[k];
        const int v[9] = {st->note[0], st->len == 1 && st->gate ? -st->gate : st->len, st->vel, st->prob, st->ratchet + 4 * st->every, st->note[1], st->note[2], st->note[3], st->nudge};
        static const int def[9] = {0, 1, SEQ_VEL_DEFAULT, 100, 1, 0, 0, 0, 0};
        int used = 0;
        for (int i = 0; i < 9; i++) if (v[i] != def[i]) used = i + 1;
        if (!used) continue;                                 // a plain rest: no line
        n += snprintf(buf + n, (size_t)(cap - n), "%s%d", word, k);
        for (int i = 0; i < used && n < cap; i++) n += snprintf(buf + n, (size_t)(cap - n), " %d", v[i]);
        if (n < cap) n += snprintf(buf + n, (size_t)(cap - n), "\n");
    }
    return n;
}

// Reads what follows the word in such a line. False: no step of `count`.
static bool step_from_text(const char *s, seq_step_t *step, int count) {
    int v[10] = {0, 0, 1, SEQ_VEL_DEFAULT, 100, 1, 0, 0, 0, 0};
    char own[96];                                       // this line only: a line leaves its defaults out, and %d reads on into the next one
    size_t len = strcspn(s, "\r\n");
    if (len >= sizeof own) len = sizeof own - 1;
    memcpy(own, s, len);
    own[len] = 0;
    if (sscanf(own, "%d %d %d %d %d %d %d %d %d %d", &v[0], &v[1], &v[2], &v[3], &v[4], &v[5], &v[6], &v[7], &v[8], &v[9]) < 2) return false;
    if (v[0] < 0 || v[0] >= count) return false;
    seq_step_t *st = &step[v[0]];
    const int note[SEQ_CHORD] = {v[1], v[6], v[7], v[8]};
    for (int k = 0; k < SEQ_CHORD; k++) st->note[k] = (uint8_t)(note[k] < 1 ? 0 : clampi(note[k], SEQ_NOTE_MIN, SEQ_NOTE_MAX));
    st->len = (uint8_t)clampi(v[2], 1, SEQ_LEN_MAX);
    st->gate = (uint8_t)(v[2] < 0 && v[2] >= -3 ? -v[2] : 0);
    st->vel = (uint8_t)clampi(v[3], 1, 127);
    st->prob = (uint8_t)clampi(v[4], 0, 100);
    const int r = clampi(v[5], 1, SEQ_RATCHET_MAX * SEQ_EVERY_COUNT) - 1;
    st->ratchet = (uint8_t)(r % SEQ_RATCHET_MAX + 1);
    st->every = (unsigned)(r / SEQ_RATCHET_MAX) & 63u;
    st->nudge = (uint8_t)(clampi(v[9], 0, SEQ_NUDGE_MAX) / 5 * 5);
    return true;
}

// Classic's line (nothing while it is as new).
static int classic_to_text(const seq_pattern_t *p, char *buf, int cap, int n) {
    int steps, fresh_steps;
    const seq_step_t *const st = notes_of(p, SEQ_MODE_CLASSIC, &steps);
    seq_step_t fresh[SEQ_MAX_STEPS];
    notes_new(SEQ_MODE_CLASSIC, fresh, &fresh_steps);
    if (steps == fresh_steps && !memcmp(st, fresh, sizeof fresh)) return n;
    if (n < cap) n += snprintf(buf + n, (size_t)(cap - n), "classic %d\n", steps);
    for (int k = 0; k < SEQ_MAX_STEPS && n < cap; k++) {
        const seq_step_t *s = &st[k];
        const int v[4] = {s->note[0], s->flags, s->prob, s->every};
        static const int def[4] = {0, 0, 100, 0};
        int used = 0;
        for (int i = 0; i < 4; i++) if (v[i] != def[i]) used = i + 1;
        if (!used) continue;
        n += snprintf(buf + n, (size_t)(cap - n), "cl %d", k);
        for (int i = 0; i < used && n < cap; i++) n += snprintf(buf + n, (size_t)(cap - n), " %d", v[i]);
        if (n < cap) n += snprintf(buf + n, (size_t)(cap - n), "\n");
    }
    return n;
}

static void classic_line(const char *line, seq_step_t *step) {
    int k = 0, note = 0, flags = 0, prob = 100, every = 0;
    char own[48];
    size_t len = strcspn(line, "\r\n");
    if (len >= sizeof own) len = sizeof own - 1;
    memcpy(own, line, len);
    own[len] = 0;
    if (sscanf(own, "%d %d %d %d %d", &k, &note, &flags, &prob, &every) < 2 || k < 0 || k >= SEQ_MAX_STEPS) return;
    seq_step_t *st = &step[k];
    st->note[0] = (uint8_t)(note < 1 ? 0 : clampi(note, SEQ_NOTE_MIN, SEQ_NOTE_MAX));
    st->flags = (uint8_t)(flags & (SEQ_ACCENT | SEQ_SLIDE));
    st->prob = (uint8_t)clampi(prob, 0, 100);
    st->every = (unsigned)clampi(every, 0, SEQ_EVERY_COUNT - 1) & 63u;
}

int seq_pattern_to_text(const seq_pattern_t *p, char *buf, int cap) {
    int steps;
    const seq_step_t *const poly = notes_of(p, SEQ_MODE_LIST, &steps);
    int n = snprintf(buf, (size_t)cap, "# Ritual Machine sequencer pattern\npattern %d %d %d %d %d\n", steps, p->transpose, p->swing, p->rate, p->dir);
    const seq_mode_t *const h = &p->how;
    if (memcmp(h, &mode_new, offsetof(seq_mode_t, node)) && n < cap)
        n += snprintf(buf + n, (size_t)(cap - n), "mode %s %d %d %d %d %d %d %d %d %d %d %d %d %d %d\n", mode_word[h->mode < SEQ_MODES ? h->mode : 0], h->way, h->cross, h->angle,
                      h->euclid.len, h->euclid.rot, h->euclid.bars, h->beat.len, h->beat.hits, h->beat.rot, h->beat.bars, h->life, h->euclid.hits, h->view, h->loop);
    n = steps_to_text(poly, SEQ_MAX_STEPS, "step ", buf, cap, n);
    n = classic_to_text(p, buf, cap, n);
    return n < cap ? n : -1;
}

static bool has_line(const char *txt, const char *word) {
    EACH_LINE(line, txt) if (!strncmp(line, word, strlen(word))) return true;
    return false;
}

bool seq_pattern_from_text(seq_pattern_t *p, const char *txt) {
    int mode = SEQ_MODE_LIST, a = 0, b = 0, c = 0, d = 0, e = 0;
    bool is = false;
    EACH_LINE(line, txt) if (!is && sscanf(line, "pattern %d %d %d %d %d", &a, &b, &c, &d, &e) == 5) is = true;
    if (!is) return false;
    seq_pattern_clear(p);
    p->steps = (uint8_t)clampi(a, 1, SEQ_MAX_STEPS); p->transpose = (int8_t)clampi(b, -24, SEQ_FIRST_PAD_MAX); p->swing = (uint8_t)clampi(c, 0, 50);
    p->rate = (uint8_t)clampi(d, 0, SQR_COUNT - 1); p->dir = (uint8_t)clampi(e, 0, SQD_COUNT - 1);
    EACH_LINE(line, txt) {
        if (!strncmp(line, "step ", 5)) step_from_text(line + 5, p->step, SEQ_MAX_STEPS);
        else if (!strncmp(line, "classic ", 8)) {              // (its notes lie on the shelf until the mode line's type is taken)
            for (int k = 0; k < SEQ_MAX_STEPS; k++) seq_step_clear(&p->shelf.classic[k]);
            p->shelf.steps[SEQ_MODE_CLASSIC] = (uint8_t)clampi(atoi(line + 8), 1, SEQ_MAX_STEPS);
        } else if (!strncmp(line, "cl ", 3)) classic_line(line + 3, p->shelf.classic);
        else if (!strncmp(line, "mode ", 5)) {                  // (a word or a value that is missing or not known: as new)
            char word[12] = "";
            seq_mode_t *const h = &p->how;
            int v[14] = {h->way, h->cross, h->angle, h->euclid.len, h->euclid.rot, h->euclid.bars, h->beat.len, h->beat.hits, h->beat.rot, h->beat.bars, h->life, h->euclid.hits, h->view, h->loop};
            const int got = sscanf(line, "mode %11s %d %d %d %d %d %d %d %d %d %d %d %d %d %d", word, &v[0], &v[1], &v[2], &v[3], &v[4], &v[5], &v[6], &v[7], &v[8], &v[9], &v[10], &v[11], &v[12], &v[13]);
            for (int k = 0; k < SEQ_MODES; k++) if (!strcmp(word, mode_word[k])) mode = k;
            if (!strcmp(word, "chess")) mode = SEQ_MODE_BOUNCE;       // (Chess, before Bounce took its place: its notes are the walls')
            if (got < 15) v[1] = mode_new.cross, v[2] = mode_new.angle;   // (a line from before: those two places were a chess piece and its order)
            h->way = (uint8_t)clampi(v[0], 0, SEQ_WAYS - 1); h->cross = (uint8_t)clampi(v[1], 1, SEQ_CROSS_MAX); h->angle = (uint8_t)clampi(v[2], 0, SEQ_ANGLES - 1);
            h->euclid.len = (uint8_t)clampi(v[3], 1, SEQ_MAX_STEPS); h->euclid.rot = (uint8_t)clampi(v[4], 0, h->euclid.len - 1);
            h->euclid.bars = (uint8_t)clampi(v[5], 0, SEQ_BARS_COUNT - 1);
            h->beat.len = (uint8_t)clampi(v[6], 1, SEQ_MAX_STEPS); h->beat.hits = (uint8_t)clampi(v[7], 1, h->beat.len);
            h->beat.rot = (uint8_t)clampi(v[8], 0, h->beat.len - 1); h->beat.bars = (uint8_t)clampi(v[9], 0, SEQ_BARS_COUNT - 1);
            h->life = (uint8_t)clampi(v[10], 0, SEQ_LIFE_MAX);
            h->euclid.hits = (uint8_t)clampi(v[11], 0, h->euclid.len); h->view = (uint8_t)clampi(v[12], 0, SEQ_VIEWS - 1);
            h->loop = (uint8_t)clampi(v[13], 0, SEQ_BARS_COUNT - 1);
        }
    }
    if (mode != SEQ_MODE_LIST) {
        int steps = p->steps;
        notes_swap(p->step, &steps, &p->how.mode, &p->shelf, mode);
        p->steps = (uint8_t)steps;
    }
    return true;
}

int seq_notes_to_text(const seq_pattern_t *p, char *buf, int cap) {
    int n = snprintf(buf, (size_t)cap, "# Ritual Machine sequencer pattern: the other types' notes\n");
    for (int m = SEQ_MODE_LIST + 1; m < SEQ_MODES && n < cap; m++) {
        if (in_pattern_file(m)) continue;
        seq_step_t fresh[SEQ_MAX_STEPS];
        int steps, fresh_steps;
        const int most = seq_steps_max(m);
        const seq_step_t *const st = notes_of(p, m, &steps);
        notes_new(m, fresh, &fresh_steps);
        if (steps == fresh_steps && !memcmp(st, fresh, (size_t)most * sizeof *st) && (m != SEQ_MODE_TREE || !memcmp(p->how.node, mode_new.node, sizeof mode_new.node)) &&
            (m != SEQ_MODE_BOUNCE || !memcmp(p->how.wall, mode_new.wall, sizeof mode_new.wall))) continue;
        n += snprintf(buf + n, (size_t)(cap - n), "notes %s %d\n", mode_word[m], steps);
        n = steps_to_text(st, most, "", buf, cap, n);
        for (int k = 0; m == SEQ_MODE_TREE && k < steps && n < cap; k++) {
            const seq_node_t *const t = &p->how.node[k];
            n += snprintf(buf + n, (size_t)(cap - n), "node %d %d %d %d %d\n", k, t->from, t->roll, t->back, t->back_prob);
        }
        for (int k = 0; m == SEQ_MODE_BOUNCE && k < steps && n < cap; k++) {
            const seq_wall_t w = p->how.wall[k];
            if (w.wide || w.bounce) n += snprintf(buf + n, (size_t)(cap - n), "wall %d %d %d\n", k, w.wide + 1, seq_bounce_rank(w.bounce));
        }
    }
    return n < cap ? n : -1;
}

// Is node `up` one that `at` comes from?
static bool comes_from(const seq_node_t *node, int at, int up) {
    while (at > 0) if ((at = node[at].from) == up) return true;
    return false;
}

bool seq_notes_from_text(seq_pattern_t *p, const char *txt) {
    if (!has_line(txt, "notes ")) return false;
    seq_step_t *step = NULL;
    int count = 0;
    EACH_LINE(line, txt) {
        char word[12] = "";
        int a = 0, v[5] = {0};
        if (sscanf(line, "notes %11s %d", word, &a) == 2) {
            step = NULL;
            for (int m = SEQ_MODE_LIST + 1; m < SEQ_MODES; m++) {
                if (in_pattern_file(m)) continue;
                if (strcmp(word, mode_word[m]) && !(m == SEQ_MODE_BOUNCE && !strcmp(word, "chess"))) continue;
                const bool in_use = p->how.mode == m;
                count = seq_steps_max(m);
                step = in_use ? p->step : shelf_at(&p->shelf, m);
                for (int k = 0; k < count; k++) seq_step_clear(&step[k]);
                a = clampi(a, 1, count);
                if (in_use) p->steps = (uint8_t)a; else p->shelf.steps[m] = (uint8_t)a;
                if (m == SEQ_MODE_TREE) memset(p->how.node, 0, sizeof p->how.node);
                if (m == SEQ_MODE_BOUNCE) memset(p->how.wall, 0, sizeof p->how.wall);
            }
        } else if (step && *line >= '0' && *line <= '9') step_from_text(line, step, count);
        else if (sscanf(line, "wall %d %d %d", &v[0], &v[1], &v[2]) == 3 && v[0] >= 0 && v[0] < SEQ_WALLS)
            p->how.wall[v[0]] = (seq_wall_t){(uint8_t)(clampi(v[1], 1, SEQ_WIDTHS) - 1), (uint8_t)seq_bounce_code(clampi(v[2], 0, SEQ_BOUNCES - 1))};
        else if (sscanf(line, "node %d %d %d %d %d", &v[0], &v[1], &v[2], &v[3], &v[4]) == 5 && v[0] >= 0 && v[0] < SEQ_NODES) {
            seq_node_t *const t = &p->how.node[v[0]];
            t->from = (uint8_t)(v[0] ? clampi(v[1], 0, v[0] - 1) : 0);
            t->roll = v[2] ? SEQ_ROLL_EACH : SEQ_ROLL_ONE;
            t->back = (uint8_t)clampi(v[3], 0, SEQ_NODES);
            t->back_prob = (uint8_t)clampi(v[4], 0, 100);
        }
    }
    const int nodes = p->how.mode == SEQ_MODE_TREE ? p->steps : p->shelf.steps[SEQ_MODE_TREE];
    for (int k = 0; k < SEQ_NODES; k++) {                       // only what a tree can be
        seq_node_t *const t = &p->how.node[k];
        if (k >= nodes) memset(t, 0, sizeof *t);
        else if (t->back > nodes) t->back = t->back_prob = 0;
    }
    return true;
}

int seq_bank_to_text(const seq_bank_t *b, int bpm, char *buf, int cap) {
    int n = snprintf(buf, (size_t)cap, "# Ritual Machine sequencer (its patterns: pattern1.cfg .. pattern%d.cfg)\nseq %d %d %d\nchain", SEQ_PATTERNS, bpm,
                     b->cur + 1, b->chain_on ? 1 : 0);
    for (int i = 0; i < b->chain_len && i < SEQ_CHAIN_MAX && n < cap; i++) n += snprintf(buf + n, (size_t)(cap - n), " %d", b->chain[i] + 1);
    if (n < cap) n += snprintf(buf + n, (size_t)(cap - n), "\n");
    return n < cap ? n : -1;
}

bool seq_bank_from_text(seq_bank_t *b, int *bpm, const char *txt) {
    bool is = false;
    EACH_LINE(line, txt) {
        int a = 0, c = 0, d = 0;
        if (sscanf(line, "seq %d %d %d", &a, &c, &d) == 3) {
            *bpm = clampi(a, 40, 240);
            b->cur = (uint8_t)(clampi(c, 1, SEQ_PATTERNS) - 1);
            b->chain_on = d ? 1 : 0;
            is = true;
        } else if (!strncmp(line, "chain", 5) && (line[5] == ' ' || line[5] == '\n' || line[5] == '\r' || !line[5])) {
            const char *s = line + 5;
            int len = 0;
            while (len < SEQ_CHAIN_MAX) {
                char *end = NULL;
                const long v = strtol(s, &end, 10);
                if (end == s) break;
                b->chain[len++] = (uint8_t)(clampi((int)v, 1, SEQ_PATTERNS) - 1);
                s = end;
                while (*s == ' ') s++;
                if (*s == '\n' || *s == '\r' || !*s) break;
            }
            b->chain_len = (uint8_t)(len < 1 ? 1 : len);
            if (len < 1) b->chain[0] = 0;
        }
    }
    b->chain_pos = 0;
    b->next = -1;
    return is;
}

void seq_set_running(seq_t *s, bool run) {
    s->running = run;
    if (!run) s->pos = -1;
}

// May a step's pitch be n? (A scale with the keyboard in key: its notes only.)
static bool pitch_ok(const seq_t *s, int n) {
    if (s->samples) return n >= SEQ_NOTE_MIN && n < SEQ_NOTE_MIN + SEQ_SAMPLES;
    const scl_keys_t *const k = keyboard();
    return !k->scale || k->chromatic || scl_in_key(k, n);
}
// The nearest such pitch to n, within the sequencer's range (of two as near: the lower).
static int pitch_near(const seq_t *s, int n) {
    for (int d = 0; d <= SEQ_NOTE_MAX; d++) {
        if (n - d >= SEQ_NOTE_MIN && n - d <= SEQ_NOTE_MAX && pitch_ok(s, n - d)) return n - d;
        if (n + d >= SEQ_NOTE_MIN && n + d <= SEQ_NOTE_MAX && pitch_ok(s, n + d)) return n + d;
    }
    return n;
}

bool seq_adjust_note(seq_t *s, int step, int voice, int dir) {
    uint8_t *note = &s->step[step].note[voice];
    int n = *note;
    const int old = n;
    if (n == 0) { if (dir > 0) n = seq_free_pitch(s, step); }
    else {
        int to = n + dir;
        while (to >= SEQ_NOTE_MIN && to <= SEQ_NOTE_MAX && !pitch_ok(s, to)) to += dir;
        if (to < SEQ_NOTE_MIN) n = 0;
        else if (to <= SEQ_NOTE_MAX) n = to;
    }
    *note = (uint8_t)n;
    if (n) s->last_note = (uint8_t)n;
    return n != old;
}

bool seq_adjust_flag(seq_t *s, int step, int flag, int dir) {
    uint8_t *f = &s->step[step].flags;
    const uint8_t now = (uint8_t)(dir > 0 ? *f | flag : *f & ~flag);
    const bool changed = now != *f;
    *f = now;
    return changed;
}

/* ---------------- chords ---------------- */

static const struct { const char *name; uint8_t n, iv[SEQ_CHORD]; } chords[SEQ_CHORD_TYPES] = {
    {"Maj", 3, {0, 4, 7}},     {"Min", 3, {0, 3, 7}},     {"Dim", 3, {0, 3, 6}},      {"Aug", 3, {0, 4, 8}},
    {"Sus2", 3, {0, 2, 7}},    {"Sus4", 3, {0, 5, 7}},    {"5", 2, {0, 7}},           {"6", 4, {0, 4, 7, 9}},
    {"Min6", 4, {0, 3, 7, 9}}, {"7", 4, {0, 4, 7, 10}},   {"Maj7", 4, {0, 4, 7, 11}}, {"Min7", 4, {0, 3, 7, 10}},
    {"m7b5", 4, {0, 3, 6, 10}}, {"Dim7", 4, {0, 3, 6, 9}},
};
const char *seq_chord_name(int type) { return chords[type >= 0 && type < SEQ_CHORD_TYPES ? type : 0].name; }
int seq_chord_tones(int type) { return chords[type >= 0 && type < SEQ_CHORD_TYPES ? type : 0].n; }

int seq_chord_notes(int root, int type, int inv, uint8_t out[SEQ_CHORD]) {
    const int t = type >= 0 && type < SEQ_CHORD_TYPES ? type : 0, n = chords[t].n;
    int v[SEQ_CHORD] = {0, 0, 0, 0};
    const int i0 = ((inv % n) + n) % n;
    for (int k = 0; k < n; k++) v[k] = root + chords[t].iv[(k + i0) % n] + (k + i0 >= n ? 12 : 0);
    while (v[n - 1] > SEQ_NOTE_MAX) for (int k = 0; k < n; k++) v[k] -= 12;
    while (v[0] < SEQ_NOTE_MIN) for (int k = 0; k < n; k++) v[k] += 12;
    for (int k = 0; k < SEQ_CHORD; k++) out[k] = (uint8_t)(k < n ? v[k] : 0);
    return n;
}

void seq_chord_set(seq_t *s, int step, int root, int type, int inv) {
    seq_chord_notes(root, type, inv, s->step[step].note);
    s->last_note = (uint8_t)root;
}

static int by_value(const void *a, const void *b) { return *(const uint8_t *)a - *(const uint8_t *)b; }

bool seq_chord_find(const seq_step_t *st, int *root, int *type, int *inv) {
    uint8_t have[SEQ_CHORD] = {0};
    int n = 0;
    for (int k = 0; k < SEQ_CHORD; k++) if (st->note[k]) have[n++] = st->note[k];
    if (n < 2) return false;
    qsort(have, (size_t)n, 1, by_value);
    // the lowest note is the chord's tone `inv`: the root it would have, for every type and inversion
    for (int i = 0; i < SEQ_CHORD; i++)                          // root position first
        for (int t = 0; t < SEQ_CHORD_TYPES; t++) {
            if (chords[t].n != n || i >= n) continue;
            const int r = have[0] - chords[t].iv[i];
            uint8_t want[SEQ_CHORD];
            if (r < 0) continue;
            seq_chord_notes(r, t, i, want);
            if (!memcmp(want, have, (size_t)n)) { *root = r; *type = t; *inv = i; return true; }
        }
    return false;
}

static bool step_has(const seq_step_t *st, int n) {
    for (int k = 0; k < SEQ_CHORD; k++) if (st->note[k] == n) return true;
    return false;
}

int seq_free_pitch(const seq_t *s, int step) {
    const seq_step_t *st = &s->step[step];
    int n = pitch_near(s, s->last_note >= SEQ_NOTE_MIN && s->last_note <= SEQ_NOTE_MAX ? s->last_note : SEQ_NOTE_MIN);
    if (!step_has(st, n)) return n;
    int top = 0;
    for (int k = 0; k < SEQ_CHORD; k++) if (st->note[k] > top) top = st->note[k];
    for (int m = top + 1; m <= SEQ_NOTE_MAX; m++) if (pitch_ok(s, m)) return m;
    for (int m = n - 1; m >= SEQ_NOTE_MIN; m--) if (pitch_ok(s, m) && !step_has(st, m)) return m;
    return n;                                                        // (a chord has 4 notes at most: never reached)
}

int seq_chord_slots(const seq_t *s, int step, uint8_t voice[SEQ_CHORD], uint8_t pitch[SEQ_CHORD]) {
    const seq_step_t *st = &s->step[step];
    int count = 0, empty = -1;
    for (int k = 0; k < SEQ_CHORD; k++) {
        if (!st->note[k]) { if (empty < 0) empty = k; continue; }
        voice[count] = (uint8_t)k; pitch[count] = st->note[k]; count++;
    }
    if (empty >= 0) { voice[count] = (uint8_t)empty; pitch[count] = (uint8_t)seq_free_pitch(s, step); count++; }
    for (int i = 1; i < count; i++)                                  // highest first (insertion sort of at most 4)
        for (int j = i; j > 0 && pitch[j] > pitch[j - 1]; j--) {
            const uint8_t v = voice[j]; voice[j] = voice[j - 1]; voice[j - 1] = v;
            const uint8_t p = pitch[j]; pitch[j] = pitch[j - 1]; pitch[j - 1] = p;
        }
    return count;
}

int seq_slot_voice(const seq_t *s, int step, int voice) {
    const seq_step_t *st = &s->step[step];
    voice %= SEQ_CHORD;
    if (st->note[voice]) return voice;
    for (int k = 0; k < SEQ_CHORD; k++) if (!st->note[k]) return k;
    return voice;                                                    // (never: `voice` itself is empty)
}

void seq_note_toggle(seq_t *s, int step, int voice) {
    seq_step_t *st = &s->step[step];
    seq_undo_keep(s);
    if (st->note[voice]) {
        st->note[voice] = 0;
        if (seq_step_is_rest(st)) seq_step_empty(s, step);
    } else {
        st->note[voice] = (uint8_t)seq_free_pitch(s, step);
        s->last_note = st->note[voice];
    }
}

static bool set_u8(uint8_t *v, int nv, int lo, int hi) {
    if (nv < lo) nv = lo;
    if (nv > hi) nv = hi;
    const bool changed = nv != *v;
    *v = (uint8_t)nv;
    return changed;
}

// The next multiple of `unit` above / below v (the ends of the range are not on it).
static int next_multiple(int v, int dir, int unit) { return dir > 0 ? (v / unit + 1) * unit : (v - 1) / unit * unit; }

bool seq_adjust_len(seq_t *s, int step, int dir) {
    seq_step_t *const st = &s->step[step];
    const int old = st->len == 1 && st->gate ? st->gate : st->len + 3;      // 1..3: the quarters, then the steps
    int to = clampi(old + dir, 1, SEQ_LEN_MAX + 3);
    st->len = (uint8_t)(to < 4 ? 1 : to - 3);
    st->gate = (unsigned)(to < 4 ? to : 0) & 3u;
    return to != old;
}
bool seq_adjust_nudge(seq_t *s, int step, int dir) {
    const int old = s->step[step].nudge, to = clampi(old + (dir > 0 ? 5 : -5), 0, SEQ_NUDGE_MAX);
    s->step[step].nudge = (uint8_t)to;
    return to != old;
}
bool seq_adjust_every(seq_t *s, int step, int dir) {
    const int old = s->step[step].every, to = clampi(old + dir, 0, SEQ_EVERY_COUNT - 1);
    s->step[step].every = (unsigned)to & 63u;
    return to != old;
}
bool seq_adjust_vel(seq_t *s, int step, int dir)     { return set_u8(&s->step[step].vel, next_multiple(s->step[step].vel, dir, 5), 1, 127); }
bool seq_adjust_width(seq_t *s, int wall, int dir) {
    const int to = clampi(s->how.wall[wall].wide + (dir > 0 ? 1 : -1), 0, SEQ_WIDTHS - 1);
    if (to == s->how.wall[wall].wide) return false;
    s->how.wall[wall].wide = (unsigned)to & 15u;
    return true;
}
bool seq_adjust_bounce(seq_t *s, int wall, int dir) {
    const int was = seq_bounce_rank(s->how.wall[wall].bounce), to = clampi(was + (dir > 0 ? 1 : -1), 0, SEQ_BOUNCES - 1);
    if (to == was) return false;
    s->how.wall[wall].bounce = (unsigned)seq_bounce_code(to) & 15u;
    return true;
}
const char *seq_bounce_name(seq_wall_t w) {
    static const char *const name[SEQ_BOUNCES] = {"x.5", "x1", "x1.5", "x2", "x3", "x4"};
    return name[seq_bounce_rank(w.bounce)];
}

bool seq_adjust_prob(seq_t *s, int step, int dir)    { return set_u8(&s->step[step].prob, next_multiple(s->step[step].prob, dir, 5), 0, 100); }
bool seq_adjust_ratchet(seq_t *s, int step, int dir) { return set_u8(&s->step[step].ratchet, s->step[step].ratchet + dir, 1, SEQ_RATCHET_MAX); }

bool seq_set_norm(seq_t *s, int step, int voice, seq_knob_t what, float x) {
    seq_step_t *st = &s->step[step];
    if (x < 0.0f) x = 0.0f;
    if (x > 1.0f) x = 1.0f;
    switch (what) {
        case SQK_NOTE: {
            const int k = s->samples ? (int)(x * (float)SEQ_SAMPLES + 0.5f)                // 0 = none, then the notes (the samples)
                                     : (int)(x * (float)(SEQ_NOTE_MAX - SEQ_NOTE_MIN + 1) + 0.5f);
            const int n = k ? pitch_near(s, SEQ_NOTE_MIN + k - 1) : 0;
            const bool changed = n != st->note[voice];
            st->note[voice] = (uint8_t)n;
            if (n) s->last_note = (uint8_t)n;
            return changed;
        }
        case SQK_LEN: {
            if (s->how.mode == SEQ_MODE_CLASSIC) return seq_adjust_flag(s, step, SEQ_ACCENT, x >= 0.5f ? 1 : -1);
            const bool part = st->gate != 0;
            st->gate = 0;
            return set_u8(&st->len, 1 + (int)(x * (float)(SEQ_PAGE - 1) + 0.5f), 1, SEQ_LEN_MAX) || part;
        }
        case SQK_VEL:  return s->how.mode == SEQ_MODE_CLASSIC ? seq_adjust_flag(s, step, SEQ_SLIDE, x >= 0.5f ? 1 : -1) : set_u8(&st->vel, 1 + (int)(x * 126.0f + 0.5f), 1, 127);
        case SQK_PROB: return set_u8(&st->prob, 5 * (int)(x * 20.0f + 0.5f), 0, 100);
        default:       return false;
    }
}

/* ---------------- the quick edit tools ---------------- */

static struct {
    seq_step_t clip[SEQ_MAX_STEPS];     // what Copy took ...
    uint8_t    clip_n, clip_scope;      // ... how many steps (0: nothing) and of which scope
    seq_step_t undo[SEQ_MAX_STEPS];     // the pattern before the last tool ...
    uint8_t    undo_steps, undo_mode;   // ... its length (0: nothing to undo), the type they are of
    seq_node_t undo_node[SEQ_NODES];    // ... and the tree's wires
    uint32_t   rng;
} g_tools = {.rng = 0x9E3779B9u};

void seq_tools_reset(void) { g_tools.clip_n = 0; g_tools.undo_steps = 0; g_tools.rng = 0x9E3779B9u; }

static int rnd(int n) {                                  // 0..n-1
    g_tools.rng = g_tools.rng * 1664525u + 1013904223u;
    return (int)((g_tools.rng >> 8) % (uint32_t)(n < 1 ? 1 : n));
}

const char *seq_tool_name(int tool) {
    static const char *const n[SQT_COUNT] = {"Copy", "Paste", "Clear", "Shift<", "Shift>", "Reverse", "Double", "RndNote", "Human", "RndProb", "Undo"};
    return tool >= 0 && tool < SQT_COUNT ? n[tool] : "?";
}

const char *seq_scope_name(int scope) {
    static const char *const n[SQS_COUNT] = {"Step", "Page", "All"};
    return scope >= 0 && scope < SQS_COUNT ? n[scope] : "?";
}

static void keep_undo(const seq_t *s) {
    memcpy(g_tools.undo, s->step, sizeof g_tools.undo);
    g_tools.undo_steps = (uint8_t)s->steps;
    g_tools.undo_mode = s->how.mode;
    memcpy(g_tools.undo_node, s->how.node, sizeof g_tools.undo_node);
}

void seq_undo_keep(const seq_t *s) { keep_undo(s); }

static bool tool_run(seq_t *s, int tool, int scope, int cursor, char *msg, int n);

// In a tree the notes move, not the chances: those belong to the wires.
bool seq_tool_apply(seq_t *s, int tool, int scope, int cursor, char *msg, int n) {
    uint8_t prob[SEQ_NODES];
    const bool wires = s->how.mode == SEQ_MODE_TREE && tool != SQT_RND_PROB && tool != SQT_UNDO;
    for (int k = 0; k < SEQ_NODES; k++) prob[k] = s->step[k].prob;
    const bool changed = tool_run(s, tool, scope, cursor, msg, n);
    for (int k = 0; k < SEQ_NODES && wires; k++) s->step[k].prob = prob[k];
    if (s->how.mode == SEQ_MODE_BOUNCE && s->steps < SEQ_WALL_MIN) s->steps = SEQ_WALL_MIN;     // (a box has three walls at least)
    return changed;
}

static bool tool_run(seq_t *s, int tool, int scope, int cursor, char *msg, int n) {
    const int most = s->how.mode == SEQ_MODE_TREE ? s->steps : seq_steps_max(s->how.mode);   // the steps the pattern can have
    if (cursor >= s->steps) cursor = s->steps - 1;
    if (cursor < 0) cursor = 0;
    const int page = cursor / SEQ_PAGE * SEQ_PAGE;
    // the steps the scope names (a page: what the pattern has of it), and the range the moving tools work on (a step alone cannot move)
    int a = cursor, b = cursor + 1;
    if (scope == SQS_PAGE) { a = page; b = page + SEQ_PAGE < s->steps ? page + SEQ_PAGE : s->steps; }
    else if (scope == SQS_ALL) { a = 0; b = s->steps; }
    const int ma = scope == SQS_PAGE ? a : 0, mb = scope == SQS_PAGE ? b : s->steps;
    const char *what = scope == SQS_STEP ? "step" : scope == SQS_PAGE ? "page" : "pattern";
    seq_step_t t;
    switch (tool) {
        case SQT_COPY:
            if (scope == SQS_PAGE) { a = page; b = page + SEQ_PAGE; }                  // (a whole page, also past the pattern's end)
            memcpy(g_tools.clip, &s->step[a], (size_t)(b - a) * sizeof t);
            g_tools.clip_n = (uint8_t)(b - a);
            g_tools.clip_scope = (uint8_t)scope;
            snprintf(msg, (size_t)n, "Copied the %s", what);
            return false;
        case SQT_PASTE:
            if (!g_tools.clip_n) { snprintf(msg, (size_t)n, "Nothing copied"); return false; }
            keep_undo(s);
            pin_hits(s);
            if (g_tools.clip_scope == SQS_ALL) {
                const int count = g_tools.clip_n < most ? g_tools.clip_n : most;
                for (int k = 0; k < SEQ_MAX_STEPS; k++) seq_step_clear(&s->step[k]);
                memcpy(s->step, g_tools.clip, (size_t)count * sizeof t);
                if (s->how.mode != SEQ_MODE_TREE) s->steps = count;
            } else {
                const int at = g_tools.clip_scope == SQS_PAGE ? page : cursor;
                memcpy(&s->step[at], g_tools.clip, (size_t)g_tools.clip_n * sizeof t);
            }
            snprintf(msg, (size_t)n, "Pasted the %s", g_tools.clip_scope == SQS_STEP ? "step" : g_tools.clip_scope == SQS_PAGE ? "page" : "pattern");
            return true;
        case SQT_CLEAR:
            keep_undo(s);
            for (int k = a; k < b; k++) seq_step_clear(&s->step[k]);
            snprintf(msg, (size_t)n, "Cleared the %s", what);
            return true;
        case SQT_SHIFT_L: case SQT_SHIFT_R:
            if (mb - ma < 2) { snprintf(msg, (size_t)n, "One step only"); return false; }
            keep_undo(s);
            if (tool == SQT_SHIFT_L) { t = s->step[ma]; memmove(&s->step[ma], &s->step[ma + 1], (size_t)(mb - ma - 1) * sizeof t); s->step[mb - 1] = t; }
            else                     { t = s->step[mb - 1]; memmove(&s->step[ma + 1], &s->step[ma], (size_t)(mb - ma - 1) * sizeof t); s->step[ma] = t; }
            snprintf(msg, (size_t)n, "Shifted %s", tool == SQT_SHIFT_L ? "left" : "right");
            return true;
        case SQT_REVERSE:
            if (mb - ma < 2) { snprintf(msg, (size_t)n, "One step only"); return false; }
            keep_undo(s);
            for (int i = ma, j = mb - 1; i < j; i++, j--) { t = s->step[i]; s->step[i] = s->step[j]; s->step[j] = t; }
            snprintf(msg, (size_t)n, "Reversed");
            return true;
        case SQT_DOUBLE: {
            if (s->how.mode == SEQ_MODE_TREE) { snprintf(msg, (size_t)n, "Not a tree"); return false; }
            if (s->steps >= most) { snprintf(msg, (size_t)n, "Already %d steps", s->steps); return false; }
            keep_undo(s);
            pin_hits(s);
            const int to = 2 * s->steps < most ? 2 * s->steps : most;
            for (int k = s->steps; k < to; k++) s->step[k] = s->step[k - s->steps];
            s->steps = to;
            snprintf(msg, (size_t)n, "%d steps", to);
            return true;
        }
        case SQT_RND_NOTE: {
            int lo = 0, hi = 0;
            for (int k = 0; k < s->steps; k++)
                for (int v = 0; v < SEQ_CHORD; v++) {
                    const int x = s->step[k].note[v];
                    if (!x) continue;
                    if (!lo || x < lo) lo = x;
                    if (x > hi) hi = x;
                }
            if (!lo) { snprintf(msg, (size_t)n, "No notes"); return false; }
            if (s->samples) { lo = SEQ_NOTE_MIN; hi = SEQ_NOTE_MIN + SEQ_SAMPLES - 1; }     // (a sample: any of the 7)
            else if (lo == hi) { lo = lo - 6 < SEQ_NOTE_MIN ? SEQ_NOTE_MIN : lo - 6; hi = hi + 6 > SEQ_NOTE_MAX ? SEQ_NOTE_MAX : hi + 6; }
            uint8_t pool[SEQ_NOTE_MAX + 1];
            int in = 0;
            for (int x = lo; x <= hi; x++) if (pitch_ok(s, x)) pool[in++] = (uint8_t)x;
            if (!in) pool[in++] = (uint8_t)pitch_near(s, lo);
            keep_undo(s);
            for (int k = a; k < b; k++)
                for (int v = 0; v < SEQ_CHORD; v++) if (s->step[k].note[v]) s->step[k].note[v] = pool[rnd(in)];
            snprintf(msg, (size_t)n, "Random notes");
            return true;
        }
        case SQT_HUMANISE: case SQT_RND_PROB:
            keep_undo(s);
            for (int k = a; k < b; k++) {
                if (seq_step_is_rest(&s->step[k])) continue;
                if (tool == SQT_HUMANISE) set_u8(&s->step[k].vel, s->step[k].vel + rnd(41) - 20, 1, 127);
                else s->step[k].prob = (uint8_t)(50 + 5 * rnd(11));
            }
            snprintf(msg, (size_t)n, tool == SQT_HUMANISE ? "Velocities moved" : "Random chances");
            return true;
        case SQT_UNDO: {
            if (!g_tools.undo_steps || g_tools.undo_mode != s->how.mode) { snprintf(msg, (size_t)n, "Nothing to undo"); return false; }
            const int steps = s->steps;
            for (int k = 0; k < SEQ_MAX_STEPS; k++) { t = s->step[k]; s->step[k] = g_tools.undo[k]; g_tools.undo[k] = t; }
            s->steps = g_tools.undo_steps;
            g_tools.undo_steps = (uint8_t)steps;
            for (int k = 0; k < SEQ_NODES; k++) { const seq_node_t x = s->how.node[k]; s->how.node[k] = g_tools.undo_node[k]; g_tools.undo_node[k] = x; }
            snprintf(msg, (size_t)n, "Undone");
            return true;
        }
        default: break;
    }
    msg[0] = 0;
    return false;
}

/* ---------------- the tree ---------------- */

int seq_tree_add(seq_t *s, int at) {
    if (s->steps >= SEQ_NODES || at < 0 || at >= s->steps) return -1;
    keep_undo(s);
    const int k = s->steps++;
    s->step[k] = s->step[at];
    s->step[k].prob = 50;
    s->how.node[k] = (seq_node_t){.from = (uint8_t)at};
    return k;
}

int seq_tree_remove(seq_t *s, int at) {
    if (at < 1 || at >= s->steps) return -1;
    keep_undo(s);
    seq_node_t *const node = s->how.node;
    const int up = node[at].from;                                      // (before it: it keeps its number)
    int to[SEQ_NODES], n = 0;                                          // a node's new number, -1: it goes
    for (int k = 0; k < s->steps; k++) to[k] = k == at || comes_from(g_tools.undo_node, k, at) ? -1 : n++;
    for (int k = 0; k < s->steps; k++) {
        if (to[k] < 0) continue;
        seq_node_t t = g_tools.undo_node[k];                           // (the wires as they were)
        t.from = (uint8_t)to[t.from];
        if (t.back) t.back = (uint8_t)(to[t.back - 1] + 1);            // (a wire back to a node that goes: none)
        if (!t.back) t.back_prob = 0;
        s->step[to[k]] = s->step[k];
        node[to[k]] = t;
    }
    for (int k = n; k < s->steps; k++) { seq_step_clear(&s->step[k]); memset(&node[k], 0, sizeof node[k]); }
    s->steps = n;
    return up;
}

void seq_tree_roll(seq_t *s, int at) { s->how.node[at].roll ^= 1; }

bool seq_tree_back(seq_t *s, int at, int dir) {
    seq_node_t *const t = &s->how.node[at];
    const int to = clampi(t->back + dir, 0, s->steps);
    if (to == t->back) return false;
    if (!t->back) t->back_prob = 50;
    t->back = (uint8_t)to;
    if (!to) t->back_prob = 0;
    return true;
}

bool seq_tree_back_prob(seq_t *s, int at, int dir) {
    seq_node_t *const t = &s->how.node[at];
    return t->back && set_u8(&t->back_prob, next_multiple(t->back_prob, dir, 5), 0, 100);
}

/* ---------------- the types' pictures ---------------- */

void seq_places(const seq_t *s, uint8_t col[SEQ_MAX_STEPS], uint8_t row[SEQ_MAX_STEPS], int *cols, int *rows) {
    *cols = 4;
    *rows = (s->steps + 3) / 4;
    for (int k = 0; k < s->steps; k++) { col[k] = (uint8_t)(k % 4); row[k] = (uint8_t)(k / 4); }
}

int seq_tree_order(const seq_t *s, uint8_t order[SEQ_NODES], uint8_t depth[SEQ_NODES]) {
    const int n = s->steps < SEQ_NODES ? s->steps : SEQ_NODES;
    uint8_t stack[SEQ_NODES], deep[SEQ_NODES] = {0};
    int top = 0, out = 0;
    stack[top++] = 0;
    while (top && out < n) {
        const int k = stack[--top];
        if (depth) depth[out] = deep[k];
        order[out++] = (uint8_t)k;
        for (int j = n - 1; j > k; j--)                                // (pushed last first: they come out in their order)
            if (s->how.node[j].from == k) { deep[j] = (uint8_t)(deep[k] + 1); stack[top++] = (uint8_t)j; }
    }
    return out;
}

// Where `at` is in the tree's lines (0 when it is in none).
static int tree_line(const uint8_t *order, int n, int at) {
    for (int i = 0; i < n; i++) if (order[i] == at) return i;
    return 0;
}

int seq_walk(const seq_t *s, int at, int dir) {
    if (s->how.mode != SEQ_MODE_TREE) return ((at + dir) % s->steps + s->steps) % s->steps;
    uint8_t order[SEQ_NODES];
    const int n = seq_tree_order(s, order, NULL);
    return order[((tree_line(order, n, at) + dir) % n + n) % n];
}

int seq_neighbour(const seq_t *s, int at, int dx, int dy) {
    const bool tree = s->how.mode == SEQ_MODE_TREE;
    if (dx && !tree) return (at + dx + s->steps) % s->steps;
    if (dx < 0) return at ? s->how.node[at].from : -1;
    if (dx > 0) {
        for (int k = at + 1; k < s->steps; k++) if (s->how.node[k].from == at) return k;
        return -1;
    }
    if (s->how.mode == SEQ_MODE_EUCLID || s->how.mode == SEQ_MODE_BOUNCE || s->how.mode == SEQ_MODE_CLASSIC) return -1;
    if (tree) {
        uint8_t order[SEQ_NODES];
        const int n = seq_tree_order(s, order, NULL), to = tree_line(order, n, at) + dy;
        return to >= 0 && to < n ? order[to] : -1;
    }
    uint8_t col[SEQ_MAX_STEPS], row[SEQ_MAX_STEPS];
    int cols, rows, best = -1, how_far = 0;
    seq_places(s, col, row, &cols, &rows);
    for (int k = 0; k < s->steps; k++) {
        const int x = abs(col[k] - col[at]), y = (row[k] - row[at]) * dy;
        if (y <= 0) continue;
        const int far = y * 64 + x;
        if (best < 0 || far < how_far) { best = k; how_far = far; }
    }
    return best;
}

int seq_pass_steps(const seq_t *s) {
    static const uint8_t per_beat[SQR_COUNT] = {2, 3, 4, 6, 8};        // at each rate
    static const uint8_t bar[SQR_COUNT] = {8, 12, 16, 24, 32};
    if (s->how.mode == SEQ_MODE_BOUNCE) return s->how.loop ? seq_bars(s->how.loop) * bar[s->rate >= 0 && s->rate < SQR_COUNT ? s->rate : SQR_16] : SEQ_BOARD;
    if (s->how.mode != SEQ_MODE_EUCLID && s->how.mode != SEQ_MODE_TREE) return s->steps;
    const seq_pulse_t *const p = s->how.mode == SEQ_MODE_TREE ? &s->how.beat : &s->how.euclid;
    return p->bars ? seq_bars(p->bars) * 4 * per_beat[s->rate >= 0 && s->rate < SQR_COUNT ? s->rate : SQR_16] : p->len;
}

/* ---------------- the settings ---------------- */

bool seq_param_adjust(seq_t *s, seq_param_id_t id, int dir) {
    if (!seq_mode_has(s->how.mode, id)) return false;                 // (a setting this type does not use)
    if (id == SQP_ON) {
        const uint8_t off = dir > 0 ? 0 : 1;
        if (!s->samples || s->off == off) return false;
        s->off = off;
        return true;
    }
    const int v = param_get(s, id);
    int nv = (int)pdesc_step(&table[id].d, (float)v, dir, false);     // (the sequencer keeps its steps: no fine steps)
    seq_pulse_t *const p = pulse_of(&s->how);
    if (s->samples && id == SQP_TRANSPOSE) {                          // the first pad
        nv = clampi(v + (dir > 0 ? 1 : -1), 0, SEQ_FIRST_PAD_MAX);
        if (nv == v) return false;
        s->transpose = nv;
        return true;
    }
    if (id == SQP_STEPS && nv > seq_steps_max(s->how.mode)) nv = seq_steps_max(s->how.mode);
    if (id == SQP_STEPS && s->how.mode == SEQ_MODE_BOUNCE && nv < SEQ_WALL_MIN) nv = SEQ_WALL_MIN;
    if (id == SQP_HITS && nv > p->len) nv = p->len;
    if (id == SQP_ROT && nv >= p->len) nv = p->len - 1;
    if (nv == v) return false;
    if (id == SQP_MODE) return seq_mode_set(s, nv);
    if (id == SQP_STEPS) pin_hits(s);
    int *const to = int_at(s, id);
    if (to) *to = nv; else *byte_at(s, id) = (uint8_t)nv;
    if (id == SQP_STEPS && (s->how.mode == SEQ_MODE_EUCLID || s->how.mode == SEQ_MODE_BOUNCE))   // a longer color, one wall more: a note (one that was there before comes back)
        for (int k = v; k < nv; k++) if (seq_step_is_rest(&s->step[k])) s->step[k].note[0] = (uint8_t)(s->last_note ? s->last_note : k_new_note);
    if (id == SQP_PULSE) {                                            // a shorter pulse has no room for more
        if (p->hits > nv) p->hits = (uint8_t)nv;
        if (p->rot >= nv) p->rot = (uint8_t)(nv - 1);
    }
    return true;
}

const char *seq_param_label(seq_param_id_t id) { return table[id].d.name; }
const char *seq_param_label_of(const seq_t *s, seq_param_id_t id) {
    if (id == SQP_STEPS && s->how.mode == SEQ_MODE_EUCLID) return "Color";          // (isorhythm's word for the pitch series)
    if (id == SQP_STEPS && s->how.mode == SEQ_MODE_BOUNCE) return "Walls";
    return s->samples && id == SQP_TRANSPOSE ? "1st pad" : table[id].d.name;
}

int seq_setup_ids(const seq_t *s, uint8_t ids[SQP_COUNT]) {
    static const uint8_t order[] = {SQP_ON, SQP_MODE, SQP_STEPS, SQP_RATE, SQP_DIR, SQP_VIEW, SQP_SWING, SQP_TRANSPOSE, SQP_WAY, SQP_CROSS, SQP_ANGLE, SQP_PULSE, SQP_HITS,
                                    SQP_ROT, SQP_BARS, SQP_LIFE, SQP_FILL};
    int n = 0;
    for (size_t i = s->samples ? 0 : 1; i < sizeof order; i++) if (seq_mode_has(s->how.mode, (seq_param_id_t)order[i])) ids[n++] = order[i];
    return n;
}

void seq_param_format(const seq_t *s, seq_param_id_t id, char *out, size_t n) {
    static const char *const rate[SQR_COUNT] = {"1/8", "1/8T", "1/16", "1/16T", "1/32"};
    static const char *const dir[SQD_COUNT] = {"Fwd", "Rev", "Ping", "Rand"};
    static const char *const mode[SEQ_MODES] = {"Poly", "Euclid", "Snake", "Bounce", "Tree", "Classic"}, *const way[SEQ_WAYS] = {"Zigzag", "Wander"};
    const seq_desc_t *d = &table[id];
    const int v = param_get(s, id);
    if (!seq_mode_has(s->how.mode, id) || (id == SQP_ON && !s->samples)) snprintf(out, n, "--");
    else if (id == SQP_ON)    snprintf(out, n, "%s", v ? "Off" : "On");
    else if (id == SQP_MODE)  snprintf(out, n, "%s", mode[v >= 0 && v < SEQ_MODES ? v : 0]);
    else if (id == SQP_VIEW)  snprintf(out, n, "%s", v == SEQ_VIEW_LANES ? "Lanes" : "Roll");
    else if (id == SQP_FILL)  snprintf(out, n, "%s", v ? "On" : "Off");
    else if (id == SQP_WAY)   snprintf(out, n, "%s", way[v >= 0 && v < SEQ_WAYS ? v : 0]);
    else if (id == SQP_ANGLE) snprintf(out, n, v == SEQ_ANGLES / 2 ? "%d" : "%+d", (v - SEQ_ANGLES / 2) * 5);
    else if (id == SQP_BARS && !v) snprintf(out, n, "Free");
    else if (id == SQP_LIFE && !v) snprintf(out, n, "Off");
    else if (id == SQP_BARS)  snprintf(out, n, "%d", seq_bars(v));
    else if (id == SQP_TRANSPOSE && s->samples) pad_label(v, out, (int)n);
    else if (id == SQP_TRANSPOSE)  snprintf(out, n, "%+d%s", v, d->d.unit);
    else if (id == SQP_RATE)  snprintf(out, n, "%s", rate[v >= 0 && v < SQR_COUNT ? v : SQR_16]);
    else if (id == SQP_DIR)   snprintf(out, n, "%s", dir[v >= 0 && v < SQD_COUNT ? v : SQD_FORWARD]);
    else                      pdesc_format(&d->d, (float)v, out, n);
}

void seq_note_label(const seq_t *s, int note, char *buf, int size) {
    if (!s->samples || note <= 0) { seq_note_name(note, buf, size); return; }
    pad_label(clampi(s->transpose + note - SEQ_NOTE_MIN, 0, 63), buf, size);
}

void seq_note_name(int note, char *buf, int size) {
    static const char *names[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    if (note <= 0) snprintf(buf, size, "--");
    else snprintf(buf, size, "%s%d", names[note % 12], note / 12 - 1);
}

int seq_tap(seq_tap_t *t, uint32_t now_ms) {
    if (!t->on || now_ms - t->last_ms > SEQ_TAP_RESET_MS) { t->on = true; t->n = 0; t->last_ms = now_ms; return 0; }
    for (int i = 3; i > 0; i--) t->iv[i] = t->iv[i - 1];
    t->iv[0] = now_ms - t->last_ms;
    t->last_ms = now_ms;
    if (t->n < 4) t->n++;
    uint32_t sum = 0;
    for (int i = 0; i < t->n; i++) sum += t->iv[i];
    if (!sum) return 0;
    const int bpm = (int)((60000u * (uint32_t)t->n + sum / 2) / sum);
    return bpm < 40 ? 40 : bpm > 240 ? 240 : bpm;
}
