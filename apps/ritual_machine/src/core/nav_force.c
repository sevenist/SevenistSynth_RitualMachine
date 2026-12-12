#include "core/nav_force.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

#define MAX_SPEED 4.0f                  // px per step, at first: it cools down to nothing over MAX_STEPS, so the graph always comes to rest
#define CALM      0.05f                 // a node slower than this is still ...
#define CALM_RUN  8                     // ... and the graph settled after this many steps of it
#define MAX_STEPS 300                   // (about 5 s at the screen's pace)
#define RAMP      60                    // steps over which two boxes go from passing through each other to never overlapping

static const nav_tune_t k_defaults = {
    {8.0f, 12.0f, 14.0f},               // rest: zoomed out, the boxes, the wide tiles
    {2.0f, 6.0f, 12.0f},                // gap
    0.0f, 0.0f, NAV_STRONG, NAV_WEAK, 0.05f, 0.2f, 0.6f,      // push, pull, strong, weak, mod, cross, damp (the user's, tuned with
};                                                             // `force` on the board, 2026-12-06)
nav_tune_t nav_tune = k_defaults;
uint16_t nav_tune_gen, nav_spawn_gen;

void nav_tune_defaults(void) { nav_tune = k_defaults; nav_tune_gen++; }

typedef struct { const char *name; float *v; float lo, hi; } tune_field_t;
static int fields(tune_field_t *f) {
    nav_tune_t *t = &nav_tune;
    const tune_field_t all[] = {
        {"rest_out", &t->rest[0], 2, 200}, {"rest", &t->rest[1], 2, 200}, {"rest_in", &t->rest[2], 2, 300},
        {"gap_out", &t->gap[0], 0, 40}, {"gap", &t->gap[1], 0, 40}, {"gap_in", &t->gap[2], 0, 60},
        {"push", &t->push, 0, 5}, {"pull", &t->pull, 0, 0.2f}, {"strong", &t->strong, 0, 1}, {"weak", &t->weak, 0, 1},
        {"mod", &t->mod, 0, 4}, {"cross", &t->cross, 0, 2}, {"damp", &t->damp, 0.1f, 0.98f},
    };
    const int n = (int)(sizeof all / sizeof all[0]);
    memcpy(f, all, sizeof all);
    return n;
}

bool nav_tune_set(const char *name, float v) {
    if (!strcmp(name, "spawn")) { nav_spawn_gen++; return true; }
    if (!strcmp(name, "defaults")) { nav_tune_defaults(); nav_spawn_gen++; return true; }
    tune_field_t f[16];
    const int n = fields(f);
    for (int i = 0; i < n; i++) {
        if (strcmp(name, f[i].name)) continue;
        if (!(v >= f[i].lo && v <= f[i].hi)) return false;
        *f[i].v = v;
        nav_tune_gen++;
        return true;
    }
    return false;
}

int nav_tune_format(char *buf, int n) {
    tune_field_t f[16];
    const int k = fields(f);
    int at = 0;
    if (n > 0) buf[0] = 0;
    for (int i = 0; i < k && at < n; i++) at += snprintf(buf + at, (size_t)(n - at), "%s%s %g", i ? " " : "", f[i].name, (double)*f[i].v);
    return at < n ? at : n - 1;
}

void nav_force_init(nav_force_t *f, float cx, float cy, float hw, float hh, float rest, float push) {
    memset(f, 0, sizeof *f);
    f->cx = cx; f->cy = cy; f->hw = hw; f->hh = hh; f->rest = rest; f->push = push;
    f->pull = nav_tune.pull; f->mod = nav_tune.mod; f->cross = nav_tune.cross; f->damp = nav_tune.damp; f->gap = nav_tune.gap[1];
}

void nav_force_put(nav_force_t *f, int node, float x, float y) {
    if (node < 0 || node >= NAV_NODES) return;
    f->x[node] = x; f->y[node] = y; f->vx[node] = f->vy[node] = 0;
    f->on[node] = true;
    nav_force_go(f);
}

static void spring(nav_force_t *f, int a, int b, float k, bool audio) {
    if (f->n_springs >= NAV_SPRINGS || a == b || a < 0 || b < 0 || a >= NAV_NODES || b >= NAV_NODES) return;
    f->spring[f->n_springs++] = (nav_spring_t){(int8_t)a, (int8_t)b, audio, k};
}
void nav_force_audio(nav_force_t *f, int a, int b, float k) { spring(f, a, b, k, true); }
void nav_force_mod(nav_force_t *f, int a, int b, float k) { spring(f, a, b, k, false); }

static bool live(const nav_force_t *f, const nav_spring_t *p) { return f->on[p->a] && f->on[p->b]; }
static bool before(float u, int i, float v, int j) { return u < v || (u == v && i < j); }   // an order with no ties

// Where each cable wants its target's centre, from its source's (ox, oy), by the slots its ends take now. Audio: under the source, the
// outputs of one box side by side in the order of their targets from left to right, the inputs of one box in the order of their sources.
// A modulation: beside its target, the left half of the target's modulators (by where they are) on its left, the others on its right,
// each side's stacked from top to bottom in the order they are. passing[n]: the target that modulator n is still on the wrong side of (it
// goes through it to its side), -1.
static void wanted(const nav_force_t *f, float *ox, float *oy, int8_t *passing) {
    memset(passing, -1, NAV_NODES);
    const float W = 2 * f->hw + f->gap, H = 2 * f->hh + f->gap, beside = 2 * f->hw + f->mod * f->rest;
    int8_t side[NAV_SPRINGS] = {0};
    for (int s = 0; s < f->n_springs; s++) {
        const nav_spring_t *p = &f->spring[s];
        if (!live(f, p)) continue;
        int jo = 0, ko = 0, ji = 0, ki = 0;                     // audio: its rank and count among its source's outputs, its target's inputs;
        for (int t = 0; t < f->n_springs; t++) {                // a modulation: among its target's modulators, from left to right
            const nav_spring_t *q = &f->spring[t];
            if (q->audio != p->audio || !live(f, q)) continue;
            if (p->audio && q->a == p->a) { ko++; jo += before(f->x[q->b], t, f->x[p->b], s); }
            if (q->b == p->b) { ki++; ji += before(f->x[q->a], t, f->x[p->a], s); }
        }
        if (p->audio) {
            ox[s] = ((float)jo - (float)(ko - 1) * 0.5f) * W - ((float)ji - (float)(ki - 1) * 0.5f) * W;
            oy[s] = 2 * f->hh + f->rest;
        } else {
            side[s] = 2 * ji + 1 < ki ? -1 : 2 * ji + 1 > ki ? 1 : f->x[p->a] <= f->x[p->b] ? -1 : 1;   // (the middle one: where it is)
        }
    }
    for (int s = 0; s < f->n_springs; s++) {
        const nav_spring_t *p = &f->spring[s];
        if (p->audio || !live(f, p)) continue;
        int j = 0, k = 0;                                       // its rank and count on its side of the target, from top to bottom
        for (int t = 0; t < f->n_springs; t++) {
            const nav_spring_t *q = &f->spring[t];
            if (q->audio || q->b != p->b || side[t] != side[s] || !live(f, q)) continue;
            k++; j += before(f->y[q->a], t, f->y[p->a], s);
        }
        ox[s] = -(float)side[s] * (beside + f->wide[p->b]);     // (FM's block: beside it, at the middle of its height)
        oy[s] = -((float)j - (float)(k - 1) * 0.5f) * H + f->up[p->b] * 0.5f;
        if ((f->x[p->a] < f->x[p->b]) != (side[s] < 0)) passing[p->a] = p->b;
    }
}

void nav_force_go(nav_force_t *f) { f->moving = true; f->calm = 0; f->steps = 0; }

// One step. The smooth part as forces with speeds (every node pushes the others away, the pull toward the centre), then the cables and
// the boxes as moves that correct the positions straight away (each cable moves its ends part of the way to its slot: `strong` or
// `weak` of what is left; a box a cable runs across moves `cross` of the way off it; two boxes that overlap move apart all the way):
// a correction runs down a chain of cables in one step, where a spring would need hundreds. A node moves at most MAX_SPEED px a step,
// less as the steps go by (it cools down), so the screen shows it glide and it always comes to rest.
bool nav_force_step(nav_force_t *f) {
    if (!f->moving) return false;
    float fx[NAV_NODES] = {0}, fy[NAV_NODES] = {0}, x0[NAV_NODES], y0[NAV_NODES];
    memcpy(x0, f->x, sizeof x0); memcpy(y0, f->y, sizeof y0);
    for (int i = 0; i < NAV_NODES; i++) {                       // every node pushes every other away (harder when close)
        if (!f->on[i]) continue;
        for (int j = i + 1; j < NAV_NODES; j++) {
            if (!f->on[j]) continue;
            float dx = f->x[i] - f->x[j], dy = f->y[i] - f->y[j];
            if (dx * dx + dy * dy < 0.01f) { dx = (float)(i - j) * 0.1f; dy = 0.05f; }   // (two on one spot: apart, the same way every time)
            const float d2 = dx * dx + dy * dy, d = sqrtf(d2);
            float p = f->push / d2;
            if (p > 2.0f) p = 2.0f;
            fx[i] += p * dx / d; fy[i] += p * dy / d;
            fx[j] -= p * dx / d; fy[j] -= p * dy / d;
        }
    }
    for (int i = 0; i < NAV_NODES; i++) {
        if (!f->on[i]) continue;
        f->vx[i] = (f->vx[i] + fx[i] + f->pull * (f->cx - f->x[i])) * f->damp;
        f->vy[i] = (f->vy[i] + fy[i] + f->pull * (f->cy - f->y[i])) * f->damp;
        f->x[i] += f->vx[i]; f->y[i] += f->vy[i];
    }
    float ox[NAV_SPRINGS], oy[NAV_SPRINGS];
    int8_t passing[NAV_NODES];
    wanted(f, ox, oy, passing);
    for (int s = 0; s < f->n_springs; s++) {                    // each cable moves its ends toward its slot
        const int a = f->spring[s].a, b = f->spring[s].b;
        if (!f->on[a] || !f->on[b]) continue;
        const float k = f->spring[s].k / 2;
        const float ex = k * (f->x[b] - f->x[a] - ox[s]), ey = k * (f->y[b] - f->y[a] - oy[s]);
        f->x[a] += ex; f->y[a] += ey;
        f->x[b] -= ex; f->y[b] -= ey;
    }
    for (int s = 0; s < f->n_springs && f->cross > 0; s++) {    // a box a cable runs across: moved off it, the cable the other way
        const int a = f->spring[s].a, b = f->spring[s].b;
        if (!f->on[a] || !f->on[b]) continue;
        const float dx = f->x[b] - f->x[a], dy = f->y[b] - f->y[a], l2 = dx * dx + dy * dy;
        if (l2 < 1) continue;
        const bool upright = fabsf(dy) * f->hw >= fabsf(dx) * f->hh;
        for (int n = 0; n < NAV_NODES; n++) {
            if (!f->on[n] || n == a || n == b || passing[n] >= 0) continue;
            float t = ((f->x[n] - f->x[a]) * dx + (f->y[n] - f->y[a]) * dy) / l2;
            if (t <= 0 || t >= 1) continue;
            const float mx = f->hw + f->wide[n] + f->gap / 2, my = f->hh + f->up[n] / 2 + f->gap / 2;
            const float px = f->x[n] - (f->x[a] + t * dx), py = f->y[n] - f->up[n] / 2 - (f->y[a] + t * dy);
            if (fabsf(px) >= mx || fabsf(py) >= my) continue;
            if (upright) {
                const float q = f->cross * (mx - fabsf(px)) * (px > 0 || (px == 0 && n > a) ? 1 : -1);
                f->x[n] += q * 2 / 3; f->x[a] -= q / 6; f->x[b] -= q / 6;
            } else {
                const float q = f->cross * (my - fabsf(py)) * (py > 0 || (py == 0 && n > a) ? 1 : -1);
                f->y[n] += q * 2 / 3; f->y[a] -= q / 6; f->y[b] -= q / 6;
            }
        }
    }
    int8_t column[NAV_NODES];                                   // a modulator's first target: those of one target stack in a column
    memset(column, -1, sizeof column);
    for (int s = f->n_springs - 1; s >= 0; s--) if (!f->spring[s].audio && live(f, &f->spring[s])) column[f->spring[s].a] = f->spring[s].b;
    const float apart = f->steps >= RAMP ? 1.0f : 0.1f + 0.9f * (float)f->steps / RAMP;   // (soft at first: boxes slide past each other
    // to their slots) no two nodes overlap: pushed apart the shorter way out. Two exceptions (2026-12-10, the known issue of beta 2.0:
    // a modulator stopped a column out, in the slot of another): a modulator on its way to its side of its target goes through every box
    // (its target, and what is above or under it), two modulators of one target are always pushed apart up and down, never sideways
    // (they stack in one column: one slides in under the other), and a modulator and its target always sideways (its place is beside
    // it: pushed up or down it caught on the target's corner).
    for (int pass = 0; pass < 2; pass++)
        for (int i = 0; i < NAV_NODES; i++) {
            if (!f->on[i]) continue;
            for (int j = i + 1; j < NAV_NODES; j++) {
                if (!f->on[j] || passing[i] >= 0 || passing[j] >= 0) continue;
                const float dx = f->x[j] - f->x[i], dy = f->y[j] - f->up[j] / 2 - (f->y[i] - f->up[i] / 2);
                const float ox2 = 2 * f->hw + f->wide[i] + f->wide[j] + f->gap - fabsf(dx), oy2 = 2 * f->hh + (f->up[i] + f->up[j]) / 2 + f->gap - fabsf(dy);
                if (ox2 <= 0 || oy2 <= 0) continue;
                const bool stacked = column[i] >= 0 && column[i] == column[j], beside = column[i] == j || column[j] == i;
                if (beside || (ox2 * f->hh < oy2 * f->hw && !stacked)) { const float m = apart * (dx < 0 || (dx == 0 && i > j) ? -ox2 : ox2) / 2; f->x[i] -= m; f->x[j] += m; }
                else { const float m = apart * (dy < 0 || (dy == 0 && i > j) ? -oy2 : oy2) / 2; f->y[i] -= m; f->y[j] += m; }
            }
        }
    float fastest = 0;
    const float cap = MAX_SPEED * (1.0f - (float)f->steps / MAX_STEPS);
    for (int i = 0; i < NAV_NODES; i++) {                       // the move of this step, at most cap px
        if (!f->on[i]) continue;
        float dx = f->x[i] - x0[i], dy = f->y[i] - y0[i];
        const float d = sqrtf(dx * dx + dy * dy);
        if (d > cap) { dx *= cap / d; dy *= cap / d; f->vx[i] *= cap / d; f->vy[i] *= cap / d; }
        f->x[i] = x0[i] + dx; f->y[i] = y0[i] + dy;
        const float m = d > cap ? cap : d;
        if (m > fastest) fastest = m;
    }
    f->calm = fastest < CALM ? f->calm + 1 : 0;
    if (f->calm >= CALM_RUN || ++f->steps >= MAX_STEPS) f->moving = false;
    return f->moving;
}

void nav_force_settle(nav_force_t *f) { while (nav_force_step(f)) {} }
