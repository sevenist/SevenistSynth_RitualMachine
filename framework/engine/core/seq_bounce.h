#pragma once
// The Bounce sequencer's box and ball (SEQ_MODE_BOUNCE; engine/core/sequencer.h; ADR-062 in apps/ritual_machine/docs/DESIGN.md), pure functions
// in integers, so that the screen draws the flight the engine plays.
//
// The box is a polygon with a wall for every note, its corners on a circle, each wall's share of the circle its width. The ball bounces as light
// on a mirror. It never arrives between two steps of the clock: at each bounce the time to the next wall is worked out at the speed the wall
// gives (its bounciness), rounded to a whole number of steps, and the ball flies at whatever speed covers the way in exactly that.
//
// Angles: 65536 a turn, 0 = +x, 16384 = +y (down on a screen). Lengths: SEQ_BOX_R is the circle's radius. A point on a wall: 0 .. 255 from its
// first corner to its second. Wall 0 is at the bottom.
#include <stdint.h>

#define SEQ_WALLS      16
#define SEQ_WALL_MIN   3
#define SEQ_BOX_R      16384
#define SEQ_WIDTHS     4                // a wall's width 1 .. 4
#define SEQ_BOUNCES    6                // its bounciness, by rank: x0.5, x1, x1.5, x2, x3, x4
#define SEQ_FLIGHT_MAX 16               // steps between two bounces
#define SEQ_CROSS_MAX  16               // "Cross": the steps a flight right across the box takes off a x1 wall
#define SEQ_ANGLES     31               // the launch angle off the wall's normal: (code - 15) * 5 degrees, -75 .. +75

typedef struct { uint8_t wide : 4, bounce : 4; } seq_wall_t;      // all 0: width 1, x1. wide: the width - 1; bounce: see seq_bounce_rank

static inline int seq_bounce_rank(int code) { return (code % SEQ_BOUNCES + 1) % SEQ_BOUNCES; }       // code 0 = x1 (rank 1)
static inline int seq_bounce_code(int rank) { return (rank + SEQ_BOUNCES - 1) % SEQ_BOUNCES; }
static inline int seq_bounce_halves(int rank) { static const uint8_t h[SEQ_BOUNCES] = {1, 2, 3, 4, 6, 8}; return h[rank]; }   // the speed, in halves

// Q14, a quarter wave of 64 parts, straight between them.
static inline int32_t seq_sin(uint16_t a) {
    static const int16_t q[65] = {0, 402, 804, 1205, 1606, 2006, 2404, 2801, 3196, 3590, 3981, 4370, 4756, 5139, 5520, 5897, 6270, 6639, 7005, 7366, 7723, 8076, 8423, 8765, 9102, 9434, 9760, 10080, 10394, 10702, 11003, 11297, 11585, 11866, 12140, 12406, 12665, 12916, 13160, 13395, 13623, 13842, 14053, 14256, 14449, 14635, 14811, 14978, 15137, 15286, 15426, 15557, 15679, 15791, 15893, 15986, 16069, 16143, 16207, 16261, 16305, 16340, 16364, 16379, 16384};
    uint32_t x = a & 0x3FFFu;
    if (a & 0x4000u) x = 0x4000u - x;
    const uint32_t i = x >> 8, f = x & 255u;
    const int32_t v = i >= 64 ? q[64] : q[i] + ((q[i + 1] - q[i]) * (int32_t)f >> 8);
    return a & 0x8000u ? -v : v;
}
static inline int32_t seq_cos(uint16_t a) { return seq_sin((uint16_t)(a + 16384u)); }

typedef struct { uint8_t n; uint16_t from[SEQ_WALLS], arc[SEQ_WALLS]; } seq_box_t;     // wall k: the circle from from[k], arc[k] wide

static inline void seq_box_make(seq_box_t *b, const seq_wall_t *wall, int n) {
    n = n < SEQ_WALL_MIN ? SEQ_WALL_MIN : n > SEQ_WALLS ? SEQ_WALLS : n;
    uint32_t sum = 0, done = 0;
    for (int k = 0; k < n; k++) sum += (wall[k].wide % SEQ_WIDTHS) + 1u;
    const uint32_t start = 16384u - ((wall[0].wide % SEQ_WIDTHS + 1u) * 65536u / sum) / 2u;
    b->n = (uint8_t)n;
    for (int k = 0; k < n; k++) {
        const uint32_t a0 = done * 65536u / sum;
        done += (wall[k].wide % SEQ_WIDTHS) + 1u;
        b->from[k] = (uint16_t)(start + a0);
        b->arc[k] = (uint16_t)(done * 65536u / sum - a0);
    }
}

static inline uint16_t seq_box_normal(const seq_box_t *b, int k) { return (uint16_t)(b->from[k] + b->arc[k] / 2u); }   // out of the box

static inline void seq_box_point(const seq_box_t *b, int k, int pos, int32_t *x, int32_t *y) {
    const uint16_t a = b->from[k], z = (uint16_t)(a + b->arc[k]);
    *x = seq_cos(a) + (seq_cos(z) - seq_cos(a)) * pos / 255;
    *y = seq_sin(a) + (seq_sin(z) - seq_sin(a)) * pos / 255;
}

// The direction a wall sends the ball back in, and the one it is launched in off a wall (`angle`: 0 .. SEQ_ANGLES - 1).
static inline uint16_t seq_box_mirror(const seq_box_t *b, int k, uint16_t dir) { return (uint16_t)(2u * seq_box_normal(b, k) + 32768u - dir); }
static inline uint16_t seq_box_launch(const seq_box_t *b, int k, int angle) {
    return (uint16_t)(seq_box_normal(b, k) + 32768u + (uint32_t)((angle - SEQ_ANGLES / 2) * 5 * 65536 / 360));
}

// One flight: from a point of a wall, the wall and the point it ends on, the steps it takes, the direction.
typedef struct { uint8_t from_wall, from_pos, to_wall, to_pos, slots; uint16_t dir; } seq_flight_t;

static inline void seq_flight(const seq_box_t *b, const seq_wall_t *wall, int at, int pos, uint16_t dir, int cross, seq_flight_t *f) {
    int32_t x, y;
    seq_box_point(b, at, pos, &x, &y);
    const int32_t dx = seq_cos(dir), dy = seq_sin(dir);
    int to = -1;
    int64_t t = 0;
    for (int k = 0; k < b->n; k++) {                                   // the nearest wall ahead (the box is convex)
        if (k == at) continue;
        const uint16_t a = seq_box_normal(b, k);
        const int32_t nx = seq_cos(a), ny = seq_sin(a), towards = (dx * nx + dy * ny) >> 14;
        if (towards <= 16) continue;
        int32_t gap = seq_cos((uint16_t)(b->arc[k] / 2u)) - ((x * nx + y * ny) >> 14);
        if (gap < 0) gap = 0;                                          // (in a corner)
        const int64_t ahead = (int64_t)gap * 16384 / towards;         // (not "far": a macro in the Windows headers)
        if (to < 0 || ahead < t) { to = k; t = ahead; }
    }
    if (to < 0) to = (at + 1) % b->n;                                  // (no wall ahead: not in a box that is one)
    if (t > 2 * SEQ_BOX_R) t = 2 * SEQ_BOX_R;
    const int32_t hx = x + (int32_t)(dx * t >> 14), hy = y + (int32_t)(dy * t >> 14);
    const uint16_t a = b->from[to], z = (uint16_t)(a + b->arc[to]);
    const int32_t ax = seq_cos(a), ay = seq_sin(a), ex = seq_cos(z) - ax, ey = seq_sin(z) - ay;
    const int64_t len2 = (int64_t)ex * ex + (int64_t)ey * ey;
    int64_t p = len2 ? (((int64_t)(hx - ax) * ex + (int64_t)(hy - ay) * ey) * 255) / len2 : 128;
    p = p < 0 ? 0 : p > 255 ? 255 : p;
    const int speed = seq_bounce_halves(seq_bounce_rank(wall[at].bounce));
    cross = cross < 1 ? 1 : cross > SEQ_CROSS_MAX ? SEQ_CROSS_MAX : cross;
    int slots = (int)((t * cross + (int64_t)SEQ_BOX_R * speed / 2) / ((int64_t)SEQ_BOX_R * speed));
    f->from_wall = (uint8_t)at; f->from_pos = (uint8_t)pos; f->to_wall = (uint8_t)to; f->to_pos = (uint8_t)p;
    f->slots = (uint8_t)(slots < 1 ? 1 : slots > SEQ_FLIGHT_MAX ? SEQ_FLIGHT_MAX : slots);
    f->dir = dir;
}

// A flight and how many of its steps are done, in 32 bits (what the screen is told), and back.
static inline uint32_t seq_flight_pack(const seq_flight_t *f, int done) {
    return (uint32_t)f->from_wall | (uint32_t)f->from_pos << 4 | (uint32_t)f->to_wall << 12 | (uint32_t)f->to_pos << 16 | (uint32_t)(done & 15) << 24 |
           (uint32_t)((f->slots - 1) & 15) << 28;
}
static inline int seq_flight_unpack(uint32_t v, seq_flight_t *f) {      // returns the steps done
    f->from_wall = v & 15u; f->from_pos = (v >> 4) & 255u; f->to_wall = (v >> 12) & 15u; f->to_pos = (v >> 16) & 255u;
    f->slots = (uint8_t)((v >> 28) + 1u); f->dir = 0;
    return (int)((v >> 24) & 15u);
}
