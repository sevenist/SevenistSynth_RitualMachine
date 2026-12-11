#pragma once
// What an app keeps on the card: settings, patterns, the sound as it was left. Each item is registered once (persist_def_t) and is then
// saved by itself a moment after it changes, tried again when a write fails, and settled with a card that shows up: changed here = this
// one is written, else the card's is read. Portable C (header only: static inline), usable from C++. It reads and writes through
// hal/hal_storage.h and has no clock of its own: the app gives the time and whether a card is in.
//
// An item is either
//   one text file    path + to_text + from_text: read and written here, through the list's buffer
//   anything else    load + save: several files, or something to do around them
// and says that it changed in one of three ways, the first that fits:
//   changed()        compares with what the card holds
//   rev()            a number that is another one after every change: a count of the edits, or a hash
//   neither          the app calls persist_touch() at each edit
//
// When it is written: `delay_ms` after the first change (a few edits in a row make one write), or with `settle` after the last one (not
// while a knob still turns; needs rev()). `look_ms`: how often it is looked at, for a rev() or changed() that costs something (0: at
// every poll). `hold()`: true = not now (what is on show is only being tried): looked at again `delay_ms` later. Switching off
// (persist_save_all) and a card that shows up (persist_card) do not wait for it.
//
//   static int  text(void *ctx, char *buf, int cap)     { return my_to_text((my_app_t *)ctx, buf, cap); }
//   static bool parse(void *ctx, const char *txt)       { return my_from_text((my_app_t *)ctx, txt); }
//   static const persist_def_t settings = {.path = "system/config/my.cfg", .to_text = text, .from_text = parse, .delay_ms = 2000};
//   enum { KEEP_SETTINGS, KEEP_COUNT };
//   static const persist_def_t *const keep_defs[KEEP_COUNT] = {&settings};
//
//   at the start            persist_init(&app->keep, keep_defs, app->keep_item, KEEP_COUNT, app, buf, sizeof buf);  persist_load_all(&app->keep);
//   at an edit              persist_touch(&app->keep, KEEP_SETTINGS, now);
//   at every step           persist_poll(&app->keep, now, card_is_in);
//   a card showed up        persist_card(&app->keep, now);
//   before switching off    persist_save_all(&app->keep, now);
#include <stdbool.h>
#include <stdint.h>
#include "hal/hal_storage.h"

#ifdef __cplusplus
extern "C" {
#endif

#define PERSIST_MAX 32                              // items in a list

// What save() answers. MORE: one of several files was written, others are left; persist_poll writes one at a look, so the card and the
// screen are not held for all of them at once.
enum { PERSIST_FAILED = -1, PERSIST_DONE = 0, PERSIST_MORE = 1 };

typedef struct {                                    // (what is not used: NULL / 0)
    const char *path;                               // a text file ...
    int      (*to_text)(void *ctx, char *buf, int cap);   // ... its length; negative: it does not fit
    bool     (*from_text)(void *ctx, const char *txt);    // ... false: not such a file
    int      (*save)(void *ctx);                    // ... or the app's own way: PERSIST_*
    bool     (*load)(void *ctx);                    // ... false: nothing to read, what the app has stays
    bool     (*changed)(void *ctx);
    uint32_t (*rev)(void *ctx);
    bool     (*hold)(void *ctx);
    uint16_t delay_ms, look_ms;
    bool     settle;
} persist_def_t;

typedef struct {
    uint32_t saved, seen;                           // rev() of what the card holds, and at the last look
    uint32_t since, look;                           // the delay's start; the last look
    bool     waiting;                               // changed, to be written
} persist_item_t;

typedef struct {
    const persist_def_t *const *def;                // both the app's, n long
    persist_item_t *item;
    int   n;
    void *ctx;                                      // what the functions get
    char *buf;                                      // the text files go through it, one at a time (it may be used for other files in between)
    int   cap;
} persist_t;

static inline void persist_init(persist_t *l, const persist_def_t *const *def, persist_item_t *item, int n, void *ctx, char *buf, int cap) {
    const persist_item_t blank = {0, 0, 0, 0, false};
    l->def = def; l->item = item; l->n = n < PERSIST_MAX ? n : PERSIST_MAX; l->ctx = ctx; l->buf = buf; l->cap = cap;
    for (int k = 0; k < l->n; k++) item[k] = blank;
}

// What the app has now is what the card holds: nothing to write.
static inline void persist_mark(persist_t *l, int k) {
    persist_item_t *s = &l->item[k];
    if (l->def[k]->rev) s->saved = s->seen = l->def[k]->rev(l->ctx);
    s->waiting = false;
}

// Item k was edited (an item without changed() and rev()).
static inline void persist_touch(persist_t *l, int k, uint32_t now) {
    if (!l->item[k].waiting) { l->item[k].waiting = true; l->item[k].since = now; }
}

// Item k differs from what was last read or written.
static inline bool persist_changed(const persist_t *l, int k) {
    const persist_def_t *d = l->def[k];
    return d->changed ? d->changed(l->ctx) : d->rev ? d->rev(l->ctx) != l->item[k].saved : l->item[k].waiting;
}

// Reads item k. False: no card, no file, or not such a file; what the app has then counts as saved all the same.
static inline bool persist_load(persist_t *l, int k) {
    const persist_def_t *d = l->def[k];
    const bool ok = d->path ? storage_read(d->path, l->buf, l->cap) >= 0 && d->from_text(l->ctx, l->buf) : d->load(l->ctx);
    persist_mark(l, k);
    return ok;
}

// Writes item k once: a text file, or one save(). Failed: it waits for its delay again.
static inline int persist_write(persist_t *l, int k, uint32_t now) {
    const persist_def_t *d = l->def[k];
    persist_item_t *s = &l->item[k];
    int r = PERSIST_FAILED;
    if (d->path) {
        const int n = d->to_text(l->ctx, l->buf, l->cap);
        if (n >= 0 && storage_write(d->path, l->buf, n)) r = PERSIST_DONE;
    } else r = d->save(l->ctx);
    if (r == PERSIST_DONE) persist_mark(l, k);
    else if (r == PERSIST_FAILED) { s->waiting = true; s->since = now; }
    return r;
}

// Writes item k now, all its files. False: not written (no card, or the write failed); persist_poll goes on trying.
static inline bool persist_save(persist_t *l, int k, uint32_t now) {
    int r;
    while ((r = persist_write(l, k, now)) == PERSIST_MORE) {}
    return r == PERSIST_DONE;
}

static inline void persist_load_all(persist_t *l) { for (int k = 0; k < l->n; k++) persist_load(l, k); }
static inline void persist_save_all(persist_t *l, uint32_t now) { for (int k = 0; k < l->n; k++) if (persist_changed(l, k)) persist_save(l, k, now); }

// A card showed up: what changed here meanwhile is written to it, the rest is read from it. What changed is found before anything is read:
// reading one item may touch what another one compares.
static inline void persist_card(persist_t *l, uint32_t now) {
    uint32_t mine = 0;
    for (int k = 0; k < l->n; k++) if (persist_changed(l, k)) mine |= 1u << k;
    for (int k = 0; k < l->n; k++) if (mine >> k & 1) persist_save(l, k, now); else persist_load(l, k);
}

// At every step. Without a card the changes wait for persist_card.
static inline void persist_poll(persist_t *l, uint32_t now, bool card) {
    for (int k = 0; k < l->n; k++) {
        const persist_def_t *d = l->def[k];
        persist_item_t *s = &l->item[k];
        if (d->look_ms) {
            if (now - s->look < d->look_ms) continue;
            s->look = now;
        }
        if (d->settle) {                                                // from the last change
            const uint32_t r = d->rev(l->ctx);
            if (r != s->seen) { s->seen = r; s->since = now; s->waiting = true; continue; }
        } else if (!persist_changed(l, k)) { s->waiting = false; continue; }
        else if (!s->waiting) { s->waiting = true; s->since = now; continue; }      // from the first one
        if (!s->waiting || now - s->since < d->delay_ms || !card) continue;
        if (d->settle && !persist_changed(l, k)) { s->waiting = false; continue; }  // (changed back meanwhile)
        if (d->hold && d->hold(l->ctx)) { s->since = now; continue; }
        persist_write(l, k, now);
    }
}

#ifdef __cplusplus
}
#endif
