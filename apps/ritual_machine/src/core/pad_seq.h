#pragma once
// The Pads section's sequencer (apps/ritual_machine/docs/DESIGN.md ADR-042, stage 3; user, 2026-10-12): the pattern and the bank of patterns, as the UI
// edits them. Pure data and its rules: no HAL / engine dependency, no timing. It PLAYS in the engine, on the machine clock (core/audio.h
// audio_pseq_set), like the synth's sequencer (core/seq.h).
//
// A pattern covers all 64 pads. It is kept as a list of HITS (a pad on a step), not as a 64 x 64 grid: a hit is 6 bytes of bit-fields
// (the user: "compact ram/rom usage with bit-field struct") and a pattern holds PSEQ_HITS of them at most, so a pattern is 1 KB.
// A hit: the pad, the step, a level (16 steps of the pad's own level), a chance, a ratchet (hits inside the step), a length in
// steps (how long a Gate or Toggle pad is held; a one-shot pad plays to its end whatever it says) and a pitch over the pad's tune.
//
// The SONG (ADR-067) is the patterns' chain: up to PSEQ_SONG entries, each a pattern, how many times it plays and the pads silent in
// it. With Song on, Play starts at the selected entry and stops after the last one; an entry or a range of them can loop.
#include <stdbool.h>
#include <stdint.h>
#include "core/seq.h"

#ifdef __cplusplus
extern "C" {
#endif

#define PSEQ_HITS      160
#define PSEQ_PATTERNS  16
#define PSEQ_SONG      64                   // entries of the song
#define PSEQ_REPEATS   64                   // times one entry plays, at most
#define PSEQ_PITCH_MAX 48                   // a hit's semitones over the pad's tune, each way
#define PSEQ_END       PSEQ_PATTERNS        // queued after the song's last pass: nothing, and the run stops when it is taken
#define PSEQ_NONE      PSEQ_SONG            // pseq_bank_t.pos: no entry plays
#define PSEQ_LEVEL_MAX 15                   // level 0..15: (level + 1) / 16 of the pad's level
#define PSEQ_NUDGE_MAX 15                   // x 3 % of a step: up to 45 %
#define PSEQ_PROB_MAX  10                   // chance 0..10: tens of %

typedef struct {                            // 6 bytes
    uint16_t pad     : 6;                   // 0..63
    uint16_t step    : 6;                   // 0..63
    uint16_t level   : 4;                   // 0..PSEQ_LEVEL_MAX
    uint16_t prob    : 4;                   // 0..PSEQ_PROB_MAX
    uint16_t ratchet : 2;                   // 0..3: 1..4 hits
    uint16_t len     : 6;                   // 0..63: 1..64 steps
    uint16_t nudge   : 4;                   // 0..PSEQ_NUDGE_MAX: late by nudge x 3 % of a step (a micro-timing)
    int8_t   pitch;                         // -PSEQ_PITCH_MAX..PSEQ_PITCH_MAX semitones over the pad's tune
} pseq_hit_t;

typedef struct {
    pseq_hit_t hit[PSEQ_HITS];              // in no order; the unused ones are zero
    uint8_t    n;                           // hits in use
    uint8_t    steps, rate, dir, swing;     // 1..SEQ_MAX_STEPS, seq_rate_t, seq_dir_t, 0..50 %
    uint8_t    lane[64];                    // polymeter: a pad's own length in steps (0: the pattern's; its steps 0 .. lane - 1 play round)
} pseq_pattern_t;

// A pad's track length: its lane's, or the pattern's (a lane longer than the pattern is the pattern's). pseq_lane_set stores 0 for the
// pattern's length. pseq_lane_step: the step the track is on in slot `slot` of the run (what the engine plays: forward, backwards or
// ping-pong by the pattern's direction; at random it is shown as forward).
int  pseq_lane_len(const pseq_pattern_t *p, int pad);
void pseq_lane_set(pseq_pattern_t *p, int pad, int len);
int  pseq_lane_step(const pseq_pattern_t *p, int pad, uint32_t slot);

// The settings of a pattern the UI edits generically (the PAD SEQ page).
typedef enum { PSP_STEPS, PSP_SWING, PSP_RATE, PSP_DIR, PSP_COUNT } pseq_param_t;

// Pattern tools (the STEPS screen's Tools and Back + pad): on one pad's track, or with pad -1 the whole pattern.
typedef enum { PSC_NONE, PSC_TRACK, PSC_PATTERN } pseq_clip_kind_t;
typedef struct { pseq_pattern_t p; uint8_t kind, pad; } pseq_clip_t;    // what Copy took: a track (its hits alone) or a pattern
typedef enum { PSW_OK, PSW_NOTHING, PSW_TRACK, PSW_FULL } pseq_paste_t;  // done, nothing copied, a track cannot replace a pattern, no room

#define PSEQ_UNDO 8                         // levels of Undo
typedef struct { pseq_pattern_t p; uint8_t pat, settings; } pseq_undo_slot_t;
typedef struct {
    pseq_undo_slot_t slot[PSEQ_UNDO + 1];   // a ring of the patterns as they were; slot[head] holds the one of an edit under way
    uint8_t  head, count;
    uint16_t take;                          // bit k: the running take has its level for pattern k
    uint32_t tag;                           // the last level's: a run of the same value's steps is one level
} pseq_undo_t;

typedef struct {                            // an entry of the song
    uint64_t mutes;                         // bit k = pad k is silent while it plays
    uint8_t  pat;                           // 0..PSEQ_PATTERNS-1
    uint8_t  rep;                           // 1..PSEQ_REPEATS
} pseq_entry_t;

// The patterns and the song. Both are the application's (bulk memory); the pattern that plays is edited in place.
typedef struct {
    pseq_pattern_t *pat;                    // PSEQ_PATTERNS of them
    pseq_entry_t *song;                     // PSEQ_SONG of them, len in use
    uint8_t on;                             // the sequencer plays with the Pads clock (off: the clock runs without it)
    uint8_t cur;                            // the pattern that plays and is edited
    int8_t  next;                           // Song off: the pattern picked while it runs, after the playing one (-1: none)
    uint8_t song_on;                        // Play runs the song
    uint8_t len, sel;                       // its entries 1..PSEQ_SONG; the one selected, where Play starts
    uint8_t loop_on, loop_a, loop_b;        // entries loop_a..loop_b play round
    // of the run, not on the card:
    uint8_t pos, pass;                      // the entry that plays (PSEQ_NONE: none) and which time through it, from 0
    uint64_t flip;                          // pads whose mute the hand turned round while the song plays, until the next entry
    pseq_undo_t *undo;                      // the application's (bulk memory; NULL: no Undo)
} pseq_bank_t;

void pseq_copy(const pseq_pattern_t *p, int pad, pseq_clip_t *c);
pseq_paste_t pseq_paste(pseq_pattern_t *p, int pad, const pseq_clip_t *c);   // pad's track (from a pattern: that pad's) or the pattern
void pseq_wipe(pseq_pattern_t *p, int pad);              // the track's hits, or all (the settings stay)
void pseq_shift(pseq_pattern_t *p, int pad, int dir);    // the hits one step later (dir 1) or earlier, round the pattern's length
bool pseq_double(pseq_pattern_t *p);                     // twice the length, the hits again; false: over 64 steps or no room

// Undo. An edit of the pattern that plays: begin, change it, end (a change that changed nothing is not a level; tag != 0 and the
// last level's: one level, that of the run's first step). A take of the live record: take, before each write, a level a pattern.
void pseq_edit_begin(pseq_bank_t *b);
void pseq_edit_end(pseq_bank_t *b, uint32_t tag);
void pseq_take(pseq_bank_t *b);
void pseq_take_end(pseq_bank_t *b);                      // the next write is a new take's
int  pseq_undo(pseq_bank_t *b);                          // the latest level comes back: its pattern's number, -1 when there is none
void pseq_undo_clear(pseq_bank_t *b);

// The song. next: what follows the pass that plays (false: the song ends after it); with no entry playing: the selected one.
bool pseq_song_next(const pseq_bank_t *b, int *pos, int *pass);
bool pseq_song_insert(pseq_bank_t *b, int at);          // a copy of entry `at` after it; false: the song is full
bool pseq_song_remove(pseq_bank_t *b, int at);          // false: the only entry stays
void pseq_song_loop(pseq_bank_t *b, int at);            // no loop: entry `at` loops; `at` outside it: it grows to there; inside: off
uint64_t pseq_song_mutes(const pseq_bank_t *b);         // the playing entry's mutes (0: the song does not play)
// Is the pad silent: its own mute or the playing entry's, turned round by the hand's.
bool pseq_pad_muted(const pseq_bank_t *b, int pad, bool own);

void pseq_clear(pseq_pattern_t *p);                              // no hits, 16 steps, 1/16, forward
int  pseq_find(const pseq_pattern_t *p, int pad, int step);      // the hit's index, -1 when the pad has none on that step
// A hit added with the default values (full level, always, one hit, one step) or taken away. False: the pattern is full.
bool pseq_toggle(pseq_pattern_t *p, int pad, int step);
// A hit set (added, or its values replaced). The values as the page shows them: level 1..16, chance 0..100 %, ratchet 1..4, length
// 1..64. False: the pattern is full.
bool pseq_put(pseq_pattern_t *p, int pad, int step, int level, int prob, int ratchet, int len);
void pseq_remove(pseq_pattern_t *p, int index);
int  pseq_clear_pad(pseq_pattern_t *p, int pad);                 // every hit of a pad goes; how many there were
uint64_t pseq_track(const pseq_pattern_t *p, int pad);           // bit s = the pad has a hit on step s
uint64_t pseq_used(const pseq_pattern_t *p);                     // bit k = pad k has hits (inside the pattern's steps)
// A hit's values, one step up / down (dir +1 / -1). True if it changed.
typedef enum { PSH_LEVEL, PSH_PROB, PSH_RATCHET, PSH_LEN, PSH_PITCH, PSH_NUDGE, PSH_COUNT } pseq_value_t;
bool pseq_hit_adjust(pseq_hit_t *h, pseq_value_t what, int dir);
void pseq_hit_format(const pseq_hit_t *h, pseq_value_t what, char *out, int n);

bool        pseq_param_adjust(pseq_pattern_t *p, pseq_param_t k, int dir);
void        pseq_param_format(const pseq_pattern_t *p, pseq_param_t k, char *out, int n);

uint32_t pseq_hash(const pseq_pattern_t *p);
// Text, for the card. A pattern:  padpattern <steps> <swing> <rate> <direction>, then one line per hit:
//   hit <pad 0..63> <step 0..63> <level 1..16> <chance %> <ratchet> <length> <pitch> <nudge 0..15>   (what is left out at the end is the default)
// and, when a pad has a lane of its own, one line  lanes <pad>=<steps> <pad>=<steps> ..
// A pattern too full for a file that way is written with "h" in place of "hit".
// The bank:  padseq <on> <current pattern 1..16> <song on> <loop on> <from> <to>  and  chain <the song's entries>, each
//   <pattern 1..16>[x<times>][:<muted pads, hex>]
// to_text: the length, -1 when it does not fit. from_text: false when it is not such a text (nothing is changed).
int  pseq_to_text(const pseq_pattern_t *p, char *buf, int cap);
bool pseq_from_text(pseq_pattern_t *p, const char *txt);
int  pseq_bank_to_text(const pseq_bank_t *b, char *buf, int cap);
bool pseq_bank_from_text(pseq_bank_t *b, const char *txt);
void pseq_bank_init(pseq_bank_t *b, pseq_pattern_t *patterns, pseq_entry_t *song);   // every pattern empty; on; a song of one entry, off

#ifdef __cplusplus
}
#endif
