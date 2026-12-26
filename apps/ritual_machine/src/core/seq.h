#pragma once
// The synth's step sequencer: the pattern and its settings, as the UI edits them. Pure data and its rules: no HAL / engine / u8g2
// dependency, and no timing. It PLAYS in the engine, on the machine clock (core/audio.h audio_seq_set; engine/core/sequencer.h,
// apps/ritual_machine/docs/DESIGN.md ADR-042): the application hands this model over at every step and reads back the step that plays.
//
// A step: up to SEQ_CHORD notes (a chord), a gate length in steps (or a part of one), a velocity, a probability, a ratchet (hits inside
// the step) and a condition (the passes it plays in).
// What a step is depends on the sequencer's type (seq_mode_t): a step of the list, a hit of the Euclidean pulse, a square of the snake's or the
// snake's board, a wall of the bounce's box, a node of the tree. Each type has its own notes; the ones of the type in use are the pattern's `step` and `steps`.
// Global settings (BPM, pattern length, transpose, swing, step rate, direction) are edited generically through the seq_param_* API,
// like synth_params.
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include "engine/core/seq_paths.h"     // the modes' names and paths: plain numbers, shared with the engine

#ifdef __cplusplus
extern "C" {
#endif

#define SEQ_MAX_STEPS   64
#define SEQ_PAGE        16    // steps shown at once; the motion sequencers' lanes are that long
#define SEQ_CHORD       4     // notes of one step
#define SEQ_NOTE_MIN    12    // C0: lowest editable note; 0 = none
#define SEQ_NOTE_MAX    108   // C8
#define SEQ_LEN_MAX     SEQ_MAX_STEPS
#define SEQ_RATCHET_MAX 4
#define SEQ_VEL_DEFAULT 100
#define SEQ_SAMPLES     7     // the sample sequencer: samples a step can fire (the notes SEQ_NOTE_MIN .. SEQ_NOTE_MIN + 6)
#define SEQ_FIRST_PAD_MAX 56  // ... and the first of its pads (it plays that pad and the 6 after)

#define SEQ_NUDGE_MAX 50        // the latest a step can be, % of a step
#define SEQ_ACCENT 1            // Classic: louder by a fixed step (SEQ_VEL_ACCENT in place of SEQ_VEL_DEFAULT)
#define SEQ_SLIDE  2            // Classic: held into the next step, which is slid into
#define SEQ_VEL_ACCENT 127

typedef struct {
    uint8_t note[SEQ_CHORD];    // MIDI notes, 0 = none (all 0: a rest)
    uint8_t len;                // gate length in steps (1..SEQ_LEN_MAX)
    uint8_t vel;                // 1..127
    uint8_t prob;               // the chance in % that the step plays (0..100)
    uint8_t ratchet;            // 1..SEQ_RATCHET_MAX hits inside the step
    uint8_t gate  : 2;          // with len 1: 1..3 = the gate is that many quarters of the step (0: the whole step)
    uint8_t every : 6;          // the passes it plays in (seq_paths.h: seq_every_of; 0: every one)
    uint8_t flags;              // Classic: SEQ_ACCENT, SEQ_SLIDE (ADR-069; the other types leave them 0)
    uint8_t nudge;              // late by this % of a step, 0..SEQ_NUDGE_MAX in fives (a micro-timing; the tree and a slide ignore it)
} seq_step_t;

// Global settings editable by the UI. The numbers are saved (ui.cfg: a knob's target): append only.
typedef enum { SQP_BPM, SQP_STEPS, SQP_TRANSPOSE, SQP_SWING, SQP_RATE, SQP_DIR,
               SQP_MODE, SQP_WAY, SQP_CROSS, SQP_ANGLE, SQP_PULSE, SQP_HITS, SQP_ROT, SQP_BARS, SQP_LIFE, SQP_ON, SQP_VIEW, SQP_FILL, SQP_COUNT } seq_param_id_t;
enum { SEQ_VIEW_ROLL, SEQ_VIEW_LANES, SEQ_VIEWS };                                   // Poly's two pictures (seq_mode_t.view)
typedef enum { SQR_8, SQR_8T, SQR_16, SQR_16T, SQR_32, SQR_COUNT } seq_rate_t;       // a step = an 8th note .. a 32nd (T: triplets)
typedef enum { SQD_FORWARD, SQD_REVERSE, SQD_PINGPONG, SQD_RANDOM, SQD_COUNT } seq_dir_t;

// The sequencer's type (ADR-057; engine/core/seq_paths.h says what each does) and every type's settings, so that a type is found again as it
// was left. seq_mode_set changes it: it brings the type's own notes.
typedef struct {
    uint8_t len, hits, rot;         // the pulse's length in steps 1..SEQ_MAX_STEPS, its hits, how many steps late. Euclid's hits 0: one a note (seq_euclid_hits)
    uint8_t bars;                   // ... and when it starts again: 0 Free (never: it wanders against the bar), 1..4: every 1, 2, 4, 8 bars
} seq_pulse_t;
typedef struct {
    uint8_t mode;                   // SEQ_MODE_*: Poly, Euclid, Snake, Bounce, Tree
    uint8_t way;                    // Snake: SEQ_WAY_*
    uint8_t cross, angle;           // Bounce: the steps a flight across the box takes (x1), the launch angle's code (seq_bounce.h)
    seq_pulse_t euclid, beat;       // Euclid's pulse; the Tree's: the rhythm at its root
    uint8_t life;                   // the Tree: how many times a beat is sent on before it dies, 1..SEQ_LIFE_MAX; 0: it never does
    uint8_t view;                   // Poly: SEQ_VIEW_*
    uint8_t loop;                   // Bounce: when the ball is launched again, as a pulse's bars (0 Free: never)
    seq_node_t node[SEQ_NODES];     // ... its wires: those of its `steps` nodes, the others all 0. The chance of the wire into a node is its step's `prob`
    seq_wall_t wall[SEQ_WALLS];     // Bounce: the walls of its `steps` notes (width, bounciness)
} seq_mode_t;
static inline int seq_steps_max(int mode) { return mode == SEQ_MODE_LIST || mode == SEQ_MODE_EUCLID || mode == SEQ_MODE_CLASSIC ? SEQ_MAX_STEPS : SEQ_BOARD; }   // the notes a type can have
// The notes of the types that are not in use. The place of the one in use is blank (all 0).
typedef struct {
    seq_step_t poly[SEQ_MAX_STEPS], euclid[SEQ_MAX_STEPS], snake[SEQ_BOARD], bounce[SEQ_BOARD], tree[SEQ_NODES], classic[SEQ_MAX_STEPS];
    uint8_t steps[SEQ_MODES];
} seq_shelf_t;
#define SEQ_BARS_COUNT 5
#define SEQ_LIFE_MAX 64
// Euclid is isorhythmic: its pulse (the hits) and its notes (the "color", `steps` of them) each cycle on their own, a hit taking the next note.
// The hits of a pattern that never set them: one a note.
static inline int seq_euclid_hits(const seq_mode_t *h, int notes) { const int n = h->euclid.hits ? h->euclid.hits : notes; return n > h->euclid.len ? h->euclid.len : n; }
static inline int seq_bars(int bars) { return bars < 1 ? 0 : 1 << ((bars < SEQ_BARS_COUNT ? bars : SEQ_BARS_COUNT - 1) - 1); }   // the number of bars
static inline bool seq_mode_has(int mode, seq_param_id_t id) {      // a mode's settings (a setting of no mode in particular: always)
    switch (id) {
        case SQP_STEPS: return mode == SEQ_MODE_LIST || mode == SEQ_MODE_EUCLID || mode == SEQ_MODE_SNAKE || mode == SEQ_MODE_BOUNCE || mode == SEQ_MODE_CLASSIC;
        case SQP_VIEW:  return mode == SEQ_MODE_LIST;
        case SQP_DIR:   return mode == SEQ_MODE_LIST;
        case SQP_WAY:   return mode == SEQ_MODE_SNAKE;
        case SQP_CROSS: case SQP_ANGLE: return mode == SEQ_MODE_BOUNCE;
        case SQP_PULSE: case SQP_HITS: case SQP_ROT: return mode == SEQ_MODE_EUCLID || mode == SEQ_MODE_TREE;
        case SQP_BARS:  return mode == SEQ_MODE_EUCLID || mode == SEQ_MODE_TREE || mode == SEQ_MODE_BOUNCE;
        case SQP_LIFE:  return mode == SEQ_MODE_TREE;
        default: return true;
    }
}

typedef struct {
    seq_step_t step[SEQ_MAX_STEPS];
    int      bpm;                   // 40..240
    int      steps;                 // how many of them there are, 1..seq_steps_max: the pattern's length, Euclid's notes (its color), the tree's nodes
    int      transpose;             // semitones added at playback, -24..24
    int      swing;                 // % of a step by which every second step is delayed, 0..50
    int      rate;                  // seq_rate_t
    int      dir;                   // seq_dir_t
    seq_mode_t how;                 // the sequencer's type and its settings
    seq_shelf_t *shelf;             // the other types' notes: in the stored pattern this one came from (seq_bank_init, _take); NULL: a type always starts as new
    bool     running;
    int      pos;                   // the step that plays, as the engine reports it (-1: none)
    uint32_t nodes;                 // what the engine tells the picture: the Tree's playing nodes, a bit each; Euclid's slot; Bounce's ball (seq_flight_pack)
    uint8_t  samples;               // 1: the Pads section's sample sequencer (ADR-060 stage 3): a note is a sample (SEQ_SAMPLES of them from SEQ_NOTE_MIN), `transpose` is its first pad
    uint8_t  off;                   // the sample sequencer switched off (its setup's "Seq"): the Pads clock runs without it
    uint8_t  id;                    // which of the bank's patterns this is (the engine counts each one's passes)
    uint8_t  last_note;             // the note a rest takes when it is raised: the last one entered
    uint8_t  fill;                  // the Fill flag (the steps' conditions Fill / Not fill): on while the player wants a fill; not stored in a pattern
} seq_t;

/* ---- Several patterns and a chain (user, 2026-10-11: kept with the machine, not in the presets). seq_t is the pattern that plays and
 * is edited; the bank holds all SEQ_PATTERNS of them as stored (the current one: as it was when it was taken or last stored). ---- */
#define SEQ_PATTERNS  8
#define SEQ_CHAIN_MAX 16
typedef struct {
    seq_step_t step[SEQ_MAX_STEPS];
    uint8_t    steps, rate, dir, swing;     // (the tempo is the machine's, not a pattern's)
    int8_t     transpose;
    seq_mode_t how;
    seq_shelf_t shelf;
} seq_pattern_t;
typedef struct {
    seq_pattern_t *pat;             // SEQ_PATTERNS of them: the application's (bulk memory); NULL = only the pattern in seq_t
    uint8_t cur;                    // the pattern that is in seq_t
    int8_t  next;                   // the pattern picked while it runs: it follows at the end of the playing one (-1: none)
    uint8_t chain_on;               // the chain plays: its entries one after the other, around
    uint8_t chain_len;              // 1..SEQ_CHAIN_MAX
    uint8_t chain_pos;              // the entry that plays
    uint8_t chain[SEQ_CHAIN_MAX];   // pattern numbers 0..SEQ_PATTERNS-1
} seq_bank_t;

void seq_pattern_clear(seq_pattern_t *p);                        // Poly, 16 rests, 1/16, forward; the other types as new
void seq_pattern_get(const seq_t *s, seq_pattern_t *p);          // the playing pattern as a stored one
void seq_pattern_put(seq_t *s, const seq_pattern_t *p);          // ... and back (the tempo, running and the playhead stay; s->shelf is not changed)
void seq_bank_take(seq_bank_t *b, seq_t *s);                     // pattern b->cur becomes s, with its shelf
void seq_bank_init(seq_bank_t *b, seq_pattern_t *patterns, seq_t *s);   // pattern 1 = s (s gets its shelf), the others empty; a chain of one entry, off
void seq_bank_select(seq_bank_t *b, seq_t *s, int k);            // s is stored in its place, pattern k becomes s
// Text, for the card: two files a pattern (all the types' notes can pass STORAGE_FILE_MAX).
// The pattern: its settings and Poly's notes:  pattern <steps> <transpose> <swing> <rate> <direction>; when it is not a Poly one with every
// setting as new  mode <poly|euclid|snake|bounce|tree> <way> <cross> <angle> <Euclid: len rot bars> <Tree: len hits rot bars life> <Euclid: hits> <view> <Bounce: bars>  then one line per step that is not a plain rest:
// step K <note> <length> <velocity> <probability> <ratchet> <note 2> <note 3> <note 4>  (what is left out at the end is the default).
// Classic's notes are in this file too (the other types' file could not hold them as well): classic <steps>, then a line a step that is
// not a plain rest:  cl K <note> <flags> <probability> <every>.
// A gate under a step is a negative length (-1..-3 quarters); a condition is in the ratchet's number (ratchet + 4 * every): no columns
// of their own, so that the longest notes file still fits.
// Its notes file: for each other type whose notes are not as new  notes <euclid|snake|bounce|tree> <how many>  and its steps, as above without the word;
// the tree's nodes:  node K <from> <roll> <back> <back's chance>; the bounce's walls:  wall K <width 1..4> <bounciness 0..5>.
// The bank's settings:  seq <bpm> <current pattern 1..8> <chain on>  and  chain <its entries, 1..8>.
// to_text: the length, -1 when it does not fit. from_text: false when it is not such a text (nothing is changed); the pattern's makes all of
// it, the other types' notes as new; the notes file's then changes the types it has.
int  seq_pattern_to_text(const seq_pattern_t *p, char *buf, int cap);
bool seq_pattern_from_text(seq_pattern_t *p, const char *txt);
int  seq_notes_to_text(const seq_pattern_t *p, char *buf, int cap);
bool seq_notes_from_text(seq_pattern_t *p, const char *txt);
typedef enum { SEQ_FILE_PATTERN, SEQ_FILE_NOTES, SEQ_FILES } seq_file_t;
uint32_t seq_pattern_hash(const seq_pattern_t *p, seq_file_t file);          // of what that file holds
int  seq_bank_to_text(const seq_bank_t *b, int bpm, char *buf, int cap);
bool seq_bank_from_text(seq_bank_t *b, int *bpm, const char *txt);

void seq_init(seq_t *s);
// The sample sequencer's pattern: all rests, 16 steps, Poly, the first pad A1. Its notes are samples 1..SEQ_SAMPLES (pad `transpose` + k), one
// shots only; the scale does not apply. A step's chord fires up to SEQ_CHORD samples together.
void seq_init_samples(seq_t *s);
void seq_samples_fit(seq_t *s);                      // every note brought into the 7 samples (after a file was read)
void seq_note_label(const seq_t *s, int note, char *buf, int size);   // "C#4"; the sample sequencer: its pad, "A3"
int  seq_setup_ids(const seq_t *s, uint8_t ids[SQP_COUNT]);           // the settings of the type in use, in the order a setup list shows them (no tempo)
const char *seq_param_label_of(const seq_t *s, seq_param_id_t id);    // seq_param_label, but the sample sequencer's transpose is its first pad
void seq_step_clear(seq_step_t *st);                 // a rest with the default length, velocity, probability and ratchet
void seq_set_running(seq_t *s, bool run);
bool seq_mode_set(seq_t *s, int mode);               // another type: the notes of the one before go to the shelf, its own come. True if it changed
void seq_step_empty(seq_t *s, int step);             // seq_step_clear, but a tree's node keeps the chance of the wire into it
bool seq_step_is_rest(const seq_step_t *st);
// The step played after one is the next one in the list: what a live recording may count on.
static inline bool seq_goes_forward(const seq_t *s) { return s->how.mode == SEQ_MODE_CLASSIC || (s->how.mode == SEQ_MODE_LIST && s->dir == SQD_FORWARD); }
static inline int seq_motion_steps(const seq_t *s) { return s->how.mode != SEQ_MODE_TREE && s->steps < SEQ_PAGE ? s->steps : SEQ_PAGE; }   // the steps a motion lane plays
int seq_pass_steps(const seq_t *s);                  // how many steps of the clock a pass of the pattern lasts (the steps once; the pulse's bars, or its length)

// Where the squares of a board (Snake) are, as columns and rows (both from 0; returns how many there are of each).
void seq_places(const seq_t *s, uint8_t col[SEQ_MAX_STEPS], uint8_t row[SEQ_MAX_STEPS], int *cols, int *rows);
// The step next to `at` in the type's picture: dx / dy = -1, 0, 1 (one of them 0). Left / right: the one before / after, around; in the tree the
// node it comes from, the first one it goes on to. Up / down: the board's rows; the tree's lines; none in Euclid. -1: none.
int seq_neighbour(const seq_t *s, int at, int dx, int dy);
int seq_walk(const seq_t *s, int at, int dir);       // the step `dir` further on, around, in the order the picture reads (the tree: its lines)
// The tree as an outline: the nodes a line each, a node followed by all that grows from it. Returns how many; depth (or NULL): from the root.
int seq_tree_order(const seq_t *s, uint8_t order[SEQ_NODES], uint8_t depth[SEQ_NODES]);

/* ---- Chords as a step's entry (ADR-069): a root, a type and an inversion fill the notes of a Poly step. ---- */
#define SEQ_CHORD_TYPES 14
const char *seq_chord_name(int type);                                       // "Maj", "Min7" ...
int  seq_chord_tones(int type);                                             // its notes: 2..4
// The chord's notes from the root up, the lowest `inv` of them an octave higher (inv 0 .. tones - 1), kept in the sequencer's range.
int  seq_chord_notes(int root, int type, int inv, uint8_t out[SEQ_CHORD]);  // how many; 0 beyond them
void seq_chord_set(seq_t *s, int step, int root, int type, int inv);        // the step's notes become that chord
bool seq_chord_find(const seq_step_t *st, int *root, int *type, int *inv);  // the step's notes as a chord (false: they are none)

/* ---- The Tree's nodes. Node 0 is the root; a node grows from one before it. One may have a wire back, to any node. ---- */
int  seq_tree_add(seq_t *s, int at);                 // a new node on `at`, with its notes, half the time: its number, -1 when there are SEQ_NODES
int  seq_tree_remove(seq_t *s, int at);              // the node and all that grows from it: the node it was on, -1 for the root. Undo brings them back
void seq_tree_roll(seq_t *s, int at);                // one roll that takes one of its wires <-> a roll for each
bool seq_tree_back(seq_t *s, int at, int dir);       // its wire back: none, node 0, 1 ... (any node, itself too)
bool seq_tree_back_prob(seq_t *s, int at, int dir);  // ... its chance, in fives

// Per-step edits. dir = +1 / -1. Return true if the value changed.
bool seq_adjust_note(seq_t *s, int step, int voice, int dir);   // none <-> SEQ_NOTE_MIN..MAX (raised from none: seq_free_pitch)
bool seq_adjust_flag(seq_t *s, int step, int flag, int dir);    // Classic: SEQ_ACCENT / SEQ_SLIDE on (up) or off
bool seq_adjust_len(seq_t *s, int step, int dir);               // 1/4, 1/2, 3/4 of a step, then 1..SEQ_LEN_MAX steps
bool seq_adjust_nudge(seq_t *s, int step, int dir);             // late by 0 .. 50 % of a step, in fives
bool seq_adjust_every(seq_t *s, int step, int dir);             // every pass, 1 of 2, 2 of 2, 1 of 3 ..
bool seq_adjust_vel(seq_t *s, int step, int dir);               // 1..127, in fives
bool seq_adjust_prob(seq_t *s, int step, int dir);              // 0..100 %, in fives
bool seq_adjust_ratchet(seq_t *s, int step, int dir);           // 1..SEQ_RATCHET_MAX
bool seq_adjust_width(seq_t *s, int wall, int dir);             // Bounce: 1..SEQ_WIDTHS
bool seq_adjust_bounce(seq_t *s, int wall, int dir);            // ... x0.5, x1, x1.5, x2, x3, x4
const char *seq_bounce_name(seq_wall_t w);                      // "x1.5"

// (The sample sequencer: its pitches are its 7 samples, never the scale.)
// With a scale set and the keyboard in key (SETUP > KEYBOARD), a step's pitch moves over the scale's notes only: seq_adjust_note, a
// new note (seq_free_pitch), the Note knob and RndNote. Notes that are there stay as they are.

// The notes of a step the piano roll picks from (ADR-042 decisions 25, 27). A note added to a step takes the last note entered, or,
// when the step has that pitch already, the pitch above its highest note (the nearest free one below when that is past the top).
int  seq_free_pitch(const seq_t *s, int step);
// What the roll's cursor moves over, from the highest pitch down: each voice that holds a note and, when the chord has room, its
// first empty voice at seq_free_pitch (the empty slot). Returns how many (1..SEQ_CHORD); voice[] and pitch[] get them in order.
int  seq_chord_slots(const seq_t *s, int step, uint8_t voice[SEQ_CHORD], uint8_t pitch[SEQ_CHORD]);
// The voice the cursor is on: `voice` when it holds a note, else the step's empty slot.
int  seq_slot_voice(const seq_t *s, int step, int voice);
// A note becomes a rest (a step left without notes: seq_step_clear), an empty voice gets seq_free_pitch. The pattern before it is
// what Undo brings back.
void seq_note_toggle(seq_t *s, int step, int voice);

// A step's values from a knob's travel (x = 0..1), for the SEQUENCER page's column knobs: the note (the bottom of the travel = none,
// then SEQ_NOTE_MIN..MAX), the length 1..SEQ_PAGE steps, the velocity 1..127, the probability 0..100 % in fives. True if it changed.
// Classic: the second and third knobs are accent and slide (on in the upper half).
typedef enum { SQK_NOTE, SQK_LEN, SQK_VEL, SQK_PROB, SQK_COUNT } seq_knob_t;
bool seq_set_norm(seq_t *s, int step, int voice, seq_knob_t what, float x);

// The quick edit tools (the SEQUENCER page's Tool row; user, 2026-10-11), applied to the cursor's step, its page of SEQ_PAGE steps or
// the whole pattern (the scope):
//   Copy / Paste   the clipboard holds a step, a page or a pattern; Paste puts it at the cursor (its step, its page) or replaces the
//                  pattern with it, whatever the scope says
//   Clear          rests with the default values
//   Shift < / >    the steps move one place, around (the page's, or the pattern's: also with the scope Step)
//   Reverse        the same range, back to front
//   Double         the pattern twice as long (the type's most at most), its steps copied into the new half; not a tree
//   RndNote        every note becomes a random one between the pattern's lowest and highest (an octave around a single pitch)
//   Human          every velocity moves by up to +-20          RndProb   every probability becomes 50..100 %
//   Undo           the pattern as it was before the last tool (again: the tool's result back)
// Rests stay rests. The clipboard and the undo copy are the module's own (one sequencer).
typedef enum { SQT_COPY, SQT_PASTE, SQT_CLEAR, SQT_SHIFT_L, SQT_SHIFT_R, SQT_REVERSE, SQT_DOUBLE, SQT_RND_NOTE, SQT_HUMANISE, SQT_RND_PROB,
               SQT_UNDO, SQT_COUNT } seq_tool_t;
typedef enum { SQS_STEP, SQS_PAGE, SQS_ALL, SQS_COUNT } seq_scope_t;
const char *seq_tool_name(int tool);
const char *seq_scope_name(int scope);
// Runs a tool at step `cursor`. `msg` (n characters) says what was done, or why nothing was. True when the pattern changed.
bool seq_tool_apply(seq_t *s, int tool, int scope, int cursor, char *msg, int n);
void seq_tools_reset(void);                          // an empty clipboard, nothing to undo, the random numbers from their start
void seq_undo_keep(const seq_t *s);                  // the pattern as it is now is what Undo brings back (before a change no tool makes)

// Global settings, same shape as param_adjust()/param_label()/param_format().
bool        seq_param_adjust(seq_t *s, seq_param_id_t id, int dir);
const char *seq_param_label(seq_param_id_t id);
void        seq_param_format(const seq_t *s, seq_param_id_t id, char *out, size_t n);

// Writes e.g. "C#4" or "--" (none).
void seq_note_name(int note, char *buf, int size);

// Tap tempo: call at every tap; returns the BPM of the last taps (up to 4 intervals averaged, 40..240), 0 after the first tap. A pause
// of more than SEQ_TAP_RESET_MS starts again.
#define SEQ_TAP_RESET_MS 2000
typedef struct { uint32_t last_ms; uint32_t iv[4]; int n; bool on; } seq_tap_t;
int seq_tap(seq_tap_t *t, uint32_t now_ms);

#ifdef __cplusplus
}
#endif
