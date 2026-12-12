#pragma once
// The map's layout (scr_map.c, every zoom since 2026-12-05): a small force simulation over the graph's nodes, where the cables make the
// forces (the user, 2026-12-05, after trying the first one: "they can align themselves and hide a parallel path, try a different approach:
// a cable is what makes forces, audio cables are inserted on top and bottom of a box, and modulations are on the left or right, so many
// modulators don't crowd the left side").
//
//   - An audio cable leaves its source's bottom and enters its target's top: it pulls the target to sit under the source, `rest` px
//     between the two boxes. A box with several audio outputs (or inputs) has them side by side, in the order of the other ends from left
//     to right: two paths that split and join again sit side by side, not one behind the other.
//   - A modulation enters its target's left or right side: the modulators of one target are shared out, the left half (by where they are)
//     on its left, the others on its right, each side's stacked one under the other (`mod` x rest px beside it). On its way to its
//     side a modulator goes through every box; two of one target are pushed apart up and down only (one column), a modulator and its
//     target sideways only (2026-12-10: with three or more, one stopped a column out).
//   - A box that a cable runs across is pushed off it (`cross`): no box hides a cable.
//   - Every node pushes the others away a little (`push`), a weak pull toward a centre keeps the graph together (`pull`), and no two boxes
//     overlap (`gap` px kept between them).
//
// No walls (the user, 2026-11-18): the graph takes the room it needs and the screen scrolls over it (scr_map.c). It runs a step at a time
// (the screen draws the steps: the animation) and stops once the nodes have settled (it cools down: at most 300 steps, about 5 s on the
// screen). The map freezes it sooner: 750 ms after it was last set going the nodes stop where they are (scr_map.c, FREEZE_MS).
// Pure data and rules, no drawing, no clock: tested on the desktop (tests/ui/test_map.c).
//
// The numbers are live (nav_tune, the user, 2026-12-05: "try adding commands to search for the sweet spot"): the board's serial command
// `force` prints them, `force NAME VALUE` changes one and the map settles again from where it is, `force spawn` lays it out from scratch;
// tools/force_tune/force_tune.py is a page with a slider each.
#include <stdbool.h>
#include <stdint.h>
#include "core/nav_graph.h"

#ifdef __cplusplus
extern "C" {
#endif

#define NAV_SPRINGS   NAV_EDGES
#define NAV_STRONG    0.64f             // how much of the way to its slot a cable moves its ends each step: audio, FM, pitch (nav_tune's
#define NAV_WEAK      0.04f             // defaults) ... any other modulation

typedef struct { int8_t a, b; bool audio; float k; } nav_spring_t;  // a cable from node a to node b, its pull; audio: a's output into b,
                                                                    // else a modulates b

typedef struct {
    float x[NAV_NODES], y[NAV_NODES], vx[NAV_NODES], vy[NAV_NODES];   // the nodes' centres and speeds (px, px per step), from the room's top left
    bool  on[NAV_NODES];                                         // on the graph (the screen puts the modules, the voice and the OUT, never a "+")
    nav_spring_t spring[NAV_SPRINGS];
    int   n_springs;
    float cx, cy;                                                // the centre it is pulled toward
    float hw, hh;                                                // a node's half width and half height
    float wide[NAV_NODES], up[NAV_NODES];                        // ... px more on each side, and above, for a node that is bigger (FM's operators, 0: none)
    float rest, push;                                            // px between two cabled boxes; how hard two nodes push each other away
    float pull, mod, cross, damp, gap;                           // nav_tune's (nav_force_init: its values)
    int   calm, steps;                                           // steps in a row with every node slow; steps since it was last set going
    bool  moving;                                                // false once settled (then a step does nothing)
} nav_force_t;

// An empty graph pulled toward (cx, cy), for nodes of hw x hh half sizes; pull, mod, cross, damp and gap from nav_tune.
void nav_force_init(nav_force_t *f, float cx, float cy, float hw, float hh, float rest, float push);
void nav_force_put(nav_force_t *f, int node, float x, float y);   // a node on the graph, still, at (x, y)
void nav_force_audio(nav_force_t *f, int a, int b, float k);      // an audio cable, a's output into b (both ends on the graph)
void nav_force_mod(nav_force_t *f, int a, int b, float k);        // a modulation, a into b's side
void nav_force_go(nav_force_t *f);                                // set it moving again (after a change)
bool nav_force_step(nav_force_t *f);                              // one step; false once settled
void nav_force_settle(nav_force_t *f);                            // the steps until it rests, at once

// The numbers the map lays itself out with. A level: the map's zoom + 1 (0 zoomed out, 1 the boxes, 2 the wide tiles).
typedef struct {
    float rest[3];               // px between two boxes an audio cable joins (the cable's length on the screen)
    float gap[3];                // px kept between two boxes at least
    float push;                  // how hard two nodes push each other apart (x a box's width plus gap, squared)
    float pull;                  // the gravity: toward the centre, per px away
    float strong, weak;          // how much of the way to its slot a cable moves its ends each step: audio, FM, pitch; others
    float mod;                   // a modulator's distance beside its target, x rest
    float cross;                 // how much of the way off a cable a box it runs across moves each step
    float damp;                  // the speed kept from one step to the next
} nav_tune_t;
extern nav_tune_t nav_tune;
extern uint16_t nav_tune_gen;    // + 1 at each change: the map takes the numbers and settles again
extern uint16_t nav_spawn_gen;   // + 1 for a layout from scratch (`force spawn`)
void nav_tune_defaults(void);
// NAME VALUE: rest_out / rest / rest_in, gap_out / gap / gap_in, push, pull, strong, weak, mod, cross, damp; "spawn" (no value),
// "defaults". False: no such name (or a value out of its range).
bool nav_tune_set(const char *name, float v);
int  nav_tune_format(char *buf, int n);                           // every number on one line, NAME VALUE ...

#ifdef __cplusplus
}
#endif
