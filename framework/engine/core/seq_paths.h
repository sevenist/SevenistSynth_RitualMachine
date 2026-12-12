#pragma once
// The step sequencer's modes (engine/core/sequencer.h; ADR-057 in apps/ritual_machine/docs/DESIGN.md): which step plays next, as pure functions of
// plain numbers. Portable C (header only: static inline), so that a screen draws what the engine plays. Nothing is kept here: the caller has
// the square, the heading and the random number (`r`: any 32-bit one, a new one per call; the tree: a generator's state, seq_rnd).
//
//   SEQ_MODE_LIST    the steps in order (the direction: SeqDir)
//   SEQ_MODE_EUCLID  a pulse: `hits` spread as evenly as they go over `len` slots, `rot` slots late; the pulse's k-th hit plays step k
//   SEQ_MODE_SNAKE   the steps are a board of 4 x 4 squares (16 at most), 0 at the top left, read like a text: row by row and back
//                    (SEQ_WAY_ZIGZAG), or a walk to a neighbour, ahead or to a side, never straight back (SEQ_WAY_WANDER)
//   SEQ_MODE_CHESS   the moves of a chess piece on that board: any legal one (SEQ_ORDER_FREE), or a round trip over the squares, the same each time
//                    (SEQ_ORDER_TOUR)
//   SEQ_MODE_TREE    the steps are the nodes of a tree (16 at most). The pulse plays node 0, its root; a node that played in a slot sends the
//                    beat on to the nodes wired to it, which play in the next slot, each wire with its chance (seq_tree_go): several nodes can
//                    play at once. A node may also have one wire back, to any node: a loop, or a way into another
//                    branch. A beat lives for SeqSetup::life wires, then it dies
//
// A board of a shorter pattern has fewer squares than 16 (n): the missing ones are never played.
// The knight's board has its edges joined (off one side, back on the other): on a plain 4 x 4 board no knight's tour exists. The bishop stays
// on its colour: 8 squares. The pawn goes down its column (Free: or diagonally down) and from the last row back to the top; its tour is the
// columns one after the other.
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum { SEQ_MODE_LIST, SEQ_MODE_EUCLID, SEQ_MODE_SNAKE, SEQ_MODE_CHESS, SEQ_MODE_TREE, SEQ_MODES };
enum { SEQ_WAY_ZIGZAG, SEQ_WAY_WANDER, SEQ_WAYS };
enum { SEQ_PIECE_RANDOM, SEQ_PIECE_QUEEN, SEQ_PIECE_ROOK, SEQ_PIECE_BISHOP, SEQ_PIECE_KNIGHT, SEQ_PIECE_KING, SEQ_PIECE_PAWN, SEQ_PIECES };
enum { SEQ_ORDER_FREE, SEQ_ORDER_TOUR, SEQ_ORDERS };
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

// A fixed order over the board: `count` squares of it. The zigzag, or a piece's round trip (Random has none: the zigzag's).
static inline const uint8_t *seq_tour(int mode, int piece, int *count) {
    static const uint8_t zigzag[SEQ_BOARD] = {0, 1, 2, 3, 7, 6, 5, 4, 8, 9, 10, 11, 15, 14, 13, 12};
    static const uint8_t tour[SEQ_PIECES][SEQ_BOARD] = {
        {0, 1, 2, 3, 7, 6, 5, 4, 8, 9, 10, 11, 15, 14, 13, 12},
        {0, 12, 14, 2, 10, 8, 11, 9, 6, 5, 4, 7, 13, 1, 3, 15},        // queen, rook: the long moves
        {0, 8, 11, 7, 5, 13, 1, 9, 10, 2, 14, 6, 4, 12, 15, 3},
        {0, 5, 8, 2, 7, 13, 10, 15},                                  // bishop: its colour's 8
        {0, 6, 8, 14, 7, 9, 15, 1, 10, 12, 2, 4, 13, 3, 5, 11},        // knight: the edges joined
        {0, 1, 4, 9, 12, 8, 13, 10, 15, 14, 11, 6, 3, 7, 2, 5},
        {0, 4, 8, 12, 1, 5, 9, 13, 2, 6, 10, 14, 3, 7, 11, 15},        // pawn: the columns
    };
    const int p = piece >= 0 && piece < SEQ_PIECES ? piece : 0;
    *count = mode == SEQ_MODE_CHESS && p == SEQ_PIECE_BISHOP ? 8 : SEQ_BOARD;
    return mode == SEQ_MODE_CHESS ? tour[p] : zigzag;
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

// The squares a piece may go to from sq on a board of n squares (a bit each). Nothing is in its way.
static inline uint32_t seq_piece_moves(int piece, int sq, int n) {
    static const int8_t jump[4][2] = {{1, 2}, {2, 1}, {2, 3}, {3, 2}};                    // (edges joined: the eight moves are these four)
    const int row = sq / 4, col = sq % 4;
    uint32_t to = 0;
    if (piece == SEQ_PIECE_RANDOM) return n >= SEQ_BOARD ? 0xFFFFu : (1u << (n < 1 ? 1 : n)) - 1u;
    if (piece == SEQ_PIECE_KNIGHT) {
        for (int i = 0; i < 4; i++) {
            const int s = seq_square((row + jump[i][0]) & 3, (col + jump[i][1]) & 3, n);
            if (s >= 0) to |= 1u << s;
        }
        return to;
    }
    if (piece == SEQ_PIECE_PAWN) {
        for (int c = -1; c <= 1; c++) {
            const int s = seq_square(row + 1, col + c, n);
            if (s >= 0) to |= 1u << s;
        }
        return to ? to : 1u << (col < n ? col : 0);                    // the last row: the top again
    }
    for (int dr = -1; dr <= 1; dr++) for (int dc = -1; dc <= 1; dc++) {
        if (!dr && !dc) continue;
        const int diagonal = dr && dc;
        if ((piece == SEQ_PIECE_ROOK && diagonal) || (piece == SEQ_PIECE_BISHOP && !diagonal)) continue;
        for (int k = 1; k <= (piece == SEQ_PIECE_KING ? 1 : 3); k++) {
            const int s = seq_square(row + k * dr, col + k * dc, n);
            if (s >= 0) to |= 1u << s;
        }
    }
    return to;
}

// One of them; no legal move (a short board): the first square.
static inline int seq_piece_go(int piece, int sq, int n, uint32_t r) {
    const uint32_t to = seq_piece_moves(piece, sq, n);
    int k = 0;
    for (int s = 0; s < SEQ_BOARD; s++) k += (int)(to >> s & 1u);
    if (!k) return 0;
    int pick = (int)(r % (uint32_t)k);
    for (int s = 0; s < SEQ_BOARD; s++) if ((to >> s & 1u) && pick-- == 0) return s;
    return 0;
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

#ifdef __cplusplus
}
#endif
