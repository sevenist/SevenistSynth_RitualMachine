#pragma once
// The step sequencer's modes (engine/core/sequencer.h; ADR-057 in apps/ritual_machine/docs/DESIGN.md): which step plays next, as pure functions of
// plain numbers. Portable C (header only: static inline), so that a screen draws what the engine plays. Nothing is kept here: the caller has
// the square, the heading and the random number (`r`: any 32-bit one, a new one per call; the tree: a generator's state, seq_rnd).
//
//   SEQ_MODE_LIST    the steps in order (the direction: SeqDir)
//   SEQ_MODE_CLASSIC a line of one note a step with slides (SeqStep::slide): the steps in order, forward (the engine plays it as a list)
//   SEQ_MODE_EUCLID  a pulse: `hits` spread as evenly as they go over `len` slots, `rot` slots late; the hits take the steps (the color) in turn
//   SEQ_MODE_SNAKE   the steps are a board of 4 x 4 squares (16 at most), 0 at the top left, read like a text: row by row and back
//                    (SEQ_WAY_ZIGZAG), or a walk to a neighbour, ahead or to a side, never straight back (SEQ_WAY_WANDER)
//   SEQ_MODE_BOUNCE  a ball in a box with a wall for every step (seq_bounce.h): the step of the wall it hits plays; a whole number of slots a flight
//   SEQ_MODE_TREE    the steps are the nodes of a tree (16 at most). The pulse plays node 0, its root; a node that played in a slot sends the
//                    beat on to the nodes wired to it, which play in the next slot, each wire with its chance (seq_tree_go): several nodes can
//                    play at once. A node may also have one wire back, to any node: a loop, or a way into another
//                    branch. A beat lives for SeqSetup::life wires, then it dies
//
// A board of a shorter pattern has fewer squares than 16 (n): the missing ones are never played.
#include <stdint.h>
#include "engine/core/seq_bounce.h"

#ifdef __cplusplus
extern "C" {
#endif

enum { SEQ_MODE_LIST, SEQ_MODE_EUCLID, SEQ_MODE_SNAKE, SEQ_MODE_BOUNCE, SEQ_MODE_TREE, SEQ_MODE_CLASSIC, SEQ_MODES };
enum { SEQ_WAY_ZIGZAG, SEQ_WAY_WANDER, SEQ_WAYS };
enum { SEQ_HEAD_RIGHT, SEQ_HEAD_DOWN, SEQ_HEAD_LEFT, SEQ_HEAD_UP };
enum { SEQ_ROLL_ONE, SEQ_ROLL_EACH, SEQ_ROLLS };
#define SEQ_BOARD 16
#define SEQ_NODES 16

// Which of the pulse's hits is at `slot` (0, 1, 2 ... from where it starts): 0 .. hits - 1, -1 = none. A hit keeps its number when the pulse
// is rotated.
static inline int seq_pulse_hit(int slot, int len, int hits, int rot) {
    if (len < 1 || hits < 1) return -1;
    if (hits > len) hits = len;
    const int k = ((slot - rot) % len + len) % len;
    return k * hits % len < hits ? k * hits / len : -1;
}

// ... and the slot hit k is at.
static inline int seq_pulse_slot(int k, int len, int hits, int rot) {
    if (len < 1 || hits < 1) return 0;
    if (hits > len) hits = len;
    return (((k * len + hits - 1) / hits + rot) % len + len) % len;
}

// The snake's zigzag: the squares in its order.
static inline const uint8_t *seq_zigzag(void) {
    static const uint8_t z[SEQ_BOARD] = {0, 1, 2, 3, 7, 6, 5, 4, 8, 9, 10, 11, 15, 14, 13, 12};
    return z;
}

// The m-th square of an order on a board of n squares, around (square 0 is in every order).
static inline int seq_tour_at(const uint8_t *order, int count, int n, int m) {
    int in = 0;
    for (int i = 0; i < count; i++) in += order[i] < n;
    if (in < 1 || m < 0) return 0;
    m %= in;
    for (int i = 0; i < count; i++) if (order[i] < n && m-- == 0) return order[i];
    return 0;
}

// The square (row, col) when it is on a board of n squares, else -1.
static inline int seq_square(int row, int col, int n) {
    return row >= 0 && row < 4 && col >= 0 && col < 4 && row * 4 + col < n ? row * 4 + col : -1;
}

// The snake's next square: ahead, or to a side (the same chance each); only when neither is free, back. `heading` turns with it.
static inline int seq_wander(int sq, int *heading, int n, uint32_t r) {
    static const int8_t dr[4] = {0, 1, 0, -1}, dc[4] = {1, 0, -1, 0};
    int to[3], way[3], k = 0;
    for (int i = 0; i < 3; i++) {
        const int h = (*heading + (i == 0 ? 0 : i == 1 ? 1 : 3)) & 3, s = seq_square(sq / 4 + dr[h], sq % 4 + dc[h], n);
        if (s >= 0) { to[k] = s; way[k++] = h; }
    }
    if (!k) {
        const int h = (*heading + 2) & 3, s = seq_square(sq / 4 + dr[h], sq % 4 + dc[h], n);
        if (s < 0) return 0;                                          // (a board of one square)
        *heading = h;
        return s;
    }
    const int i = (int)(r % (uint32_t)k);
    *heading = way[i];
    return to[i];
}

/* ---------------- the tree ---------------- */

// A node's wires (its notes are its step's). The chance of the wire into it is not here: it is the step's own (`prob`).
typedef struct {
    uint8_t from;           // the node it grows from, always one before it (from < its number); the root: 0
    uint8_t roll;           // how its wires onward are drawn: SEQ_ROLL_ONE one roll that takes one of them, SEQ_ROLL_EACH a roll for each
    uint8_t back;           // 0: none; else 1 + the node it goes back to
    uint8_t back_prob;      // ... and that wire's chance, 0..100 %
} seq_node_t;

static inline uint32_t seq_rnd(uint32_t *state) { *state = *state * 1664525u + 1013904223u; return *state >> 8; }

// The nodes that node k of n sends the beat on to, a bit each. prob[j] = the chance in % of the wire into node j.
// One roll: it takes exactly one of the wires, and the chances are their shares (user, 2026-12-12): 100 and 100 = half the time each, 30 and 60 =
// a third and two thirds, a wire on its own = always; all at 0 = none. A roll each: every wire against its own chance, so any, all or none of them.
static inline uint32_t seq_tree_go(const seq_node_t *node, int n, int k, const uint8_t *prob, uint32_t *rng) {
    uint8_t to[SEQ_NODES + 1], p[SEQ_NODES + 1];                      // the wires: the nodes wired to it, then its wire back
    int wires = 0, sum = 0;
    for (int j = k + 1; j < n; j++) if (node[j].from == k) { to[wires] = (uint8_t)j; p[wires++] = prob[j]; }
    if (node[k].back && node[k].back <= n) { to[wires] = (uint8_t)(node[k].back - 1); p[wires++] = node[k].back_prob; }
    uint32_t go = 0;
    if (node[k].roll == SEQ_ROLL_EACH) {
        for (int i = 0; i < wires; i++) if (seq_rnd(rng) % 100u < p[i]) go |= 1u << to[i];
        return go;
    }
    for (int i = 0; i < wires; i++) sum += p[i];
    if (!sum) return 0;
    int roll = (int)(seq_rnd(rng) % (uint32_t)sum), i = 0;
    while (roll >= p[i]) roll -= p[i++];
    return 1u << to[i];
}

// A step's condition (Elektron's trig conditions): it plays in every pass of its pattern (0), in pass k of each n (1..11), or by what is around it:
// the first pass of the run (and its opposite), the previous step having played (and not), the Fill flag being on (and off). The numbers are stored: append only.
#define SEQ_EVERY_COUNT 18
enum { SEQ_C_FIRST = 12, SEQ_C_NOT_FIRST, SEQ_C_PRE, SEQ_C_NOT_PRE, SEQ_C_FILL, SEQ_C_NOT_FILL };
static inline void seq_every_of(int every, int *k, int *n) {
    static const unsigned char of[SEQ_EVERY_COUNT][2] = {{1, 1}, {1, 2}, {2, 2}, {1, 3}, {2, 3}, {3, 3}, {1, 4}, {2, 4}, {3, 4}, {4, 4}, {1, 8}, {8, 8}};
    const int i = every > 0 && every < SEQ_EVERY_COUNT ? every : 0;
    *k = of[i][0]; *n = of[i][1];
}
static inline int seq_every_plays(int every, unsigned pass) {      // pass: from 0 (only the "k of n" ones; the others play)
    int k, n;
    if (every >= SEQ_C_FIRST) return 1;
    seq_every_of(every, &k, &n);
    return (int)(pass % (unsigned)n) == k - 1;
}
// The whole condition: `pass` from 0, `prev` the previous step with notes played (it does not count a rest), `fill` the machine's Fill is on.
static inline int seq_cond_plays(int every, unsigned pass, int prev, int fill) {
    switch (every) {
        case SEQ_C_FIRST:     return pass == 0;
        case SEQ_C_NOT_FIRST: return pass != 0;
        case SEQ_C_PRE:       return prev != 0;
        case SEQ_C_NOT_PRE:   return prev == 0;
        case SEQ_C_FILL:      return fill != 0;
        case SEQ_C_NOT_FILL:  return fill == 0;
        default:              return every <= 0 || seq_every_plays(every, pass);
    }
}
// What a condition is called when it is not a "k of n": "1st", "Not 1st", "Pre", "Not pre", "Fill", "Not fill" (NULL otherwise).
static inline const char *seq_every_word(int every) {
    static const char *const word[] = {"1st", "Not 1st", "Pre", "Not pre", "Fill", "Not fill"};
    return every >= SEQ_C_FIRST && every < SEQ_EVERY_COUNT ? word[every - SEQ_C_FIRST] : (const char *)0;
}

#ifdef __cplusplus
}
#endif
