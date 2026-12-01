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
#define NAV_NODES    (RACK_MAX + 4)
#define NAV_EDGES    96

typedef enum { NODE_NONE, NODE_MODULE, NODE_OUT, NODE_PLUS, NODE_VOICE } nav_kind_t;
typedef enum { EDGE_AUDIO, EDGE_MOD } nav_edge_kind_t;

typedef struct { uint8_t kind; int8_t slot; int8_t col, depth; int16_t x, y; } nav_node_t;   // slot: the module (NODE_MODULE), else -1; col:
    // 0 the signal (an audio module, OUT, the voice, the end's "+"), 2 a modulator (and their "+"); depth: its layer (nav_build); x, y:
    // where it floats, the top left of its tile in pixels from the map's top left (nav_place; 0 until then)
typedef struct { int8_t from, to; uint8_t kind; } nav_edge_t;                         // nodes; a modulation cable runs from the modulator to its target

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

// Where the cursor goes from node `cur` (-1: the header, for 'd'), on the floating map (nav_place first). dir: 'u', 'd', 'l', 'r'. Returns a
// node, -1 for the header (up when nothing is above), or `cur` when there is nowhere to go. The nearest node on that side of the screen:
// first among those within 45 degrees of the direction, else any further that way; nearness counts the sideways distance twice.
int nav_move(const nav_graph_t *g, int cur, char dir);

#ifdef __cplusplus
}
#endif
