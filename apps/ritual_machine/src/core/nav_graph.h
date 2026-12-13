#pragma once
// The rack as a graph of nodes, for the RACK map (scr_map.c; apps/ritual_machine/docs/UI.md section 15.3): which node sits where on the map,
// which cables join them, and where the cursor goes from a node. Pure data and rules, no drawing: rebuilt from the rack whenever it is
// needed (24 modules, so it costs nothing), it keeps no state of its own and is tested on the desktop (tests/ui/test_map.c).
//
// Nodes (ADR-054: the rack is a graph, no rows): node i < RACK_MAX is the module in slot i (kind NODE_NONE when the rack has no such slot,
// and for FM, Strings and Input the per-voice part a Modular patch left them: it does not play there); NAV_OUT the output; the empty
// places where a module can be added while the rack has room (NODE_PLUS): the end of the signal (an effect before OUT) and the next place
// among the modulators; NAV_VOICE, the FM or Strings voice or the live input (FM / Strings / Input only), on top. So a node's index is also
// its element number in the screen's table.
// The grid (col, depth): the signal runs down. An audio node's depth is the longest path to it along the audio cables (what nothing feeds,
// and the voice, at 0); OUT is under the deepest, the end's "+" beside it. Modulators (col 2) stand beside what they modulate.
#include <stdint.h>
#include "core/rack.h"

#ifdef __cplusplus
extern "C" {
#endif

#define NAV_OUT      RACK_MAX
#define NAV_PLUSM    (RACK_MAX + 1)     // the "+" at the end of the signal (Insert: an effect before OUT)
#define NAV_PLUS_MOD (RACK_MAX + 2)     // the next place among the modulators
#define NAV_VOICE    (RACK_MAX + 3)     // FM / Strings: the synth's voice; Input: the live input
#define NAV_OP0      (RACK_MAX + 4)     // the voice's own boxes (nav_add_ops only: nav_build has none). FM: its six operators, NAV_OP0 + k = operator
                                        // k + 1; Strings: the voices of a key (+ 0..3), their lowpass (+ STR_BOX_LP), their envelope (+ STR_BOX_ENV)
#define NAV_OPS      6
#define NAV_NODES    (RACK_MAX + 10)
#define NAV_EDGES    112

typedef enum { NODE_NONE, NODE_MODULE, NODE_OUT, NODE_PLUS, NODE_VOICE, NODE_OP } nav_kind_t;
typedef enum { EDGE_AUDIO, EDGE_MOD } nav_edge_kind_t;

typedef struct { uint8_t kind; int8_t slot; int8_t col, depth; int16_t x, y; } nav_node_t;   // slot: the module (NODE_MODULE), else -1; col:
    // 0 the signal (an audio module, OUT, the voice, the end's "+"), 2 a modulator (and their "+"); depth: its layer (nav_build); x, y:
    // where it floats, the top left of its tile in pixels from the map's top left (nav_place; 0 until then)
typedef struct { int8_t from, to; uint8_t kind, op; } nav_edge_t;                     // nodes; a modulation cable runs from the modulator to its target
    // (op: a modulation of the voice lands on its box `op` (1..6), 0 on the voice: nav_add_ops puts its end there)

typedef struct {
    nav_node_t node[NAV_NODES];
    nav_edge_t edge[NAV_EDGES];
    int        n_edges;
    int        rows;                // the grid's depth: one more than the deepest node
    int        height;              // the floating map's height in pixels: the lowest tile's bottom (nav_place)
} nav_graph_t;

void nav_build(nav_graph_t *g, const rack_t *r);

// The floating layout. A node's height is its layer (nav_build's depth; a modulator at its target's, the nearest with room). Across, the
// nodes float: in each layer they keep the order of what feeds them (so cables cross little), springs pull each one under the nodes
// feeding it, a modulator one tile right of its target, every node a little toward its first place; tiles in one layer are pushed apart
// in that order, none overlaps, all stay inside `w`, and the map is centred across. Deterministic: the same rack always gives the same
// picture. Done once per rack change (the map keeps the result: scr_map.c), not per frame.
typedef struct { int w, tile_w, tile_h, gap_x, gap_y; } nav_metrics_t;
void nav_place(nav_graph_t *g, const nav_metrics_t *m);

// The voice's boxes on the map. FM's operators (ADR-058): the voice is a block of boxes, wired as its algorithm, that floats as one node. Where they sit: in rows,
// an operator over what it modulates (the rows by the longest way down to a carrier), each near the middle of what it goes to; the carriers,
// which are heard, in the bottom row; the voice's own box (the whole sound) over them. Every algorithm fits `w` px across (0: as wide as it
// needs, all boxes whole): a row of four or more has narrower boxes. Strings (ADR-059): the oscillators' box on top, a key's four voices in a
// row under it, then the lowpass they all go through, the envelope at its left. Centres, from the middle of the last row (FM: the carriers';
// Strings: the lowpass).
typedef struct {
    int16_t x[NAV_OPS], y[NAV_OPS];     // box k (FM: operator k + 1)
    uint8_t wide[NAV_OPS];              // ... its width
    int16_t voice_x, voice_y;           // the voice's
    int16_t half, up;                   // the block: half its width, and from the last row's middle to the top of the voice's box
} nav_ops_t;
void nav_ops_place(nav_ops_t *o, int algorithm, int w, int tile_w, int tile_h, int gap, int down);   // gap: between two boxes; down: between two rows

void nav_str_place(nav_ops_t *o, int w, int tile_w, int tile_h, int gap, int down);                // Strings'

// The boxes of an FM or Strings rack's voice on its graph: their nodes and the voice's where `o` has them (cx, cy: the block's place, the
// middle of the last row; a node's x, y as nav_place's: its tile's top left), their cables. FM (EDGE_AUDIO): an operator into the one it
// modulates, the one with the feedback into itself, the carriers where the voice goes. Strings: the oscillators into each voice a key plays
// (`voices`: the others have a box and no cable), those into the lowpass, it where the voice goes; the envelope on the lowpass (EDGE_MOD).
// The voice's own cables stay in the graph; with its boxes on it they are not drawn (nav_edge_shown).
void nav_add_ops(nav_graph_t *g, const rack_t *r, const nav_ops_t *o, int voices, float cx, float cy, int tile_w, int tile_h);
static inline bool nav_edge_shown(const nav_graph_t *g, const nav_edge_t *e) {
    return g->node[e->from].kind != NODE_NONE && g->node[e->to].kind != NODE_NONE && !(e->from == NAV_VOICE && e->to < NAV_OP0 && g->node[NAV_OP0].kind != NODE_NONE);
}

// Where the cursor goes from node `cur` (-1: the header, for 'd'), on the floating map (nav_place first). dir: 'u', 'd', 'l', 'r'. Returns a
// node, -1 for the header (up when nothing is above), or `cur` when there is nowhere to go. The nearest node on that side of the screen:
// first among those within 45 degrees of the direction, else any further that way; nearness counts the sideways distance twice.
int nav_move(const nav_graph_t *g, int cur, char dir);

#ifdef __cplusplus
}
#endif
