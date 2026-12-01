#include "core/nav_graph.h"
#include <string.h>

static void add_edge(nav_graph_t *g, int from, int to, nav_edge_kind_t kind) {
    if (g->n_edges >= NAV_EDGES) return;
    for (int e = 0; e < g->n_edges; e++) if (g->edge[e].from == from && g->edge[e].to == to && g->edge[e].kind == kind) return;   // (one line per pair)
    g->edge[g->n_edges++] = (nav_edge_t){(int8_t)from, (int8_t)to, (uint8_t)kind};
}

// (an audio cable's end on the map: a module's node, NAV_OUT, NAV_VOICE; -1: none)
static int end_node(const rack_t *r, int id) {
    const int e = rack_find_end(r, id);
    return e == RACK_OUT ? NAV_OUT : e == RACK_VOICE ? NAV_VOICE : e >= 0 && e < RACK_MAX ? e : -1;
}

static bool is_signal(const nav_node_t *n) { return n->kind != NODE_NONE && n->col < 2; }

void nav_build(nav_graph_t *g, const rack_t *r) {
    memset(g, 0, sizeof *g);                                    // NODE_NONE is 0
    const bool voice = synth_type_has_voice(r->cfg.type) && !r->fx;
    const int count = r->count < RACK_MAX ? r->count : RACK_MAX;
    // the nodes: the modules (FM, Strings, Input: not the per-voice part, which does not play there), the voice, OUT, the "+"
    bool part[RACK_MAX];
    rack_voice_part(r, part);
    int n_mod = 0;
    for (int i = 0; i < count; i++) {
        if (part[i]) continue;
        const bool audio = rack_slot_is_audio(r, i);
        g->node[i] = (nav_node_t){NODE_MODULE, (int8_t)i, (int8_t)(audio ? 0 : 2), 0, 0, 0};
        if (!audio) n_mod++;
    }
    if (voice) g->node[NAV_VOICE] = (nav_node_t){NODE_VOICE, -1, 0, 0, 0, 0};
    g->node[NAV_OUT] = (nav_node_t){NODE_OUT, -1, 0, 0, 0, 0};
    if (count < RACK_MAX && !r->fx) {
        g->node[NAV_PLUSM] = (nav_node_t){NODE_PLUS, -1, 0, 0, 0, 0};
        g->node[NAV_PLUS_MOD] = (nav_node_t){NODE_PLUS, -1, 2, 0, 0, 0};
    }

    // the audio edges: the cables (the pads' FX rack: its chain FXC in order, into OUT); the voice's, its own or in the per-voice part's place
    if (r->fx) {
        int prev = -1;
        for (int i = 0; i < count; i++) {
            if (r->slot[i].row != ROW_M) { g->node[i].kind = NODE_NONE; continue; }
            if (!rack_slot_is_audio(r, i)) continue;
            if (prev >= 0) add_edge(g, prev, i, EDGE_AUDIO);
            prev = i;
        }
        if (prev >= 0) add_edge(g, prev, NAV_OUT, EDGE_AUDIO);
    }
    if (voice) {
        int to[RACK_VOICE_BUSES], port[RACK_VOICE_BUSES];
        const int n = rack_voice_into(r, to, port, NULL);
        for (int k = 0; k < n; k++) {
            const int b = to[k] == RACK_OUT ? NAV_OUT : to[k];
            if (b >= 0 && g->node[b].kind) add_edge(g, NAV_VOICE, b, EDGE_AUDIO);
        }
    }
    for (int k = 0; k < r->n_cables; k++) {                                     // the audio cables and the targets after the first
        if (r->cable[k].from == RACK_ID_VOICE) continue;                        // (drawn above)
        const int a = end_node(r, r->cable[k].from), b = end_node(r, r->cable[k].to);
        if (a >= 0 && b >= 0 && g->node[a].kind && g->node[b].kind) add_edge(g, a, b, r->cable[k].kind == CABLE_AUDIO ? EDGE_AUDIO : EDGE_MOD);
    }
    // the modulation edges: a modulator (or an oscillator with a target) to its target; a motion sequencer has one per lane
    for (int i = 0; i < count; i++) {
        const rack_slot_t *s = &r->slot[i];
        if (!g->node[i].kind) continue;
        if (s->type == MOD_MSEQ) {
            const ms_pattern_t *p = rack_ms_const(r, i);
            for (int k = 0; p && k < MS_LANES; k++) {
                const int ti = p->lane[k].tgt_id ? rack_find(r, p->lane[k].tgt_id) : RACK_NONE;
                if (ti != RACK_NONE && g->node[ti].kind) add_edge(g, i, ti, EDGE_MOD);
            }
        } else if (rack_can_target((module_type_t)s->type) && s->tgt_id) {
            const int ti = rack_find(r, s->tgt_id);
            if (ti != RACK_NONE && g->node[ti].kind) add_edge(g, i, ti, EDGE_MOD);
        }
    }

    // the layers: an audio node one under the deepest node feeding it (a walk relaxed as many times as there are nodes: no loops), OUT and
    // the end's "+" under every audio node; a modulator at the layer of what it modulates first
    bool changed = true;
    for (int pass = 0; pass < NAV_NODES && changed; pass++) {
        changed = false;
        for (int e = 0; e < g->n_edges; e++) {
            const nav_edge_t *ed = &g->edge[e];
            if (ed->kind != EDGE_AUDIO || ed->to == NAV_OUT) continue;
            nav_node_t *b = &g->node[ed->to];
            const int d = g->node[ed->from].depth + 1;
            if (b->depth < d) { b->depth = (int8_t)d; changed = true; }
        }
    }
    int deep = -1;
    for (int i = 0; i < NAV_NODES; i++) if (i != NAV_OUT && i != NAV_PLUSM && is_signal(&g->node[i]) && g->node[i].depth > deep) deep = g->node[i].depth;
    g->node[NAV_OUT].depth = (int8_t)(deep + 1);
    if (g->node[NAV_PLUSM].kind) g->node[NAV_PLUSM].depth = (int8_t)(deep + 1);
    for (int i = 0; i < count; i++) {
        if (g->node[i].kind != NODE_MODULE || g->node[i].col < 2) continue;
        for (int e = 0; e < g->n_edges; e++)
            if (g->edge[e].from == i && g->edge[e].kind == EDGE_MOD) { g->node[i].depth = g->node[g->edge[e].to].depth; break; }
    }
    (void)n_mod;
    for (int i = 0; i < NAV_NODES; i++) if (g->node[i].kind && g->node[i].depth + 1 > g->rows) g->rows = g->node[i].depth + 1;
}

static bool shown(const nav_graph_t *g, int i) { return g->node[i].kind != NODE_NONE; }

/* ---------------- the floating layout ---------------- */

// A spring across: node b wants to sit `dx` right of node a (and a `dx` left of b); w its strength.
typedef struct { int8_t a, b; float dx, w; } link_t;
#define NAV_LINKS (NAV_EDGES + NAV_NODES)
#define SEED_W    0.01f                  // the pull toward a node's first place (weak: it only settles what the cables leave free)
#define MOD_W     0.7f                   // a modulator's pull toward what it modulates (the audio links: 1)
#define PASSES    60

static int in_layer(const int *layer, int l) { int n = 0; for (int i = 0; i < NAV_NODES; i++) n += layer[i] == l; return n; }

// The free layer nearest `want` (below first on a tie), for a modulator beside the signal.
static int free_layer(const int *layer, int want, int room) {
    for (int d = 0; d < 2 * NAV_NODES; d++) {
        if (in_layer(layer, want + d) < room) return want + d;
        if (want - d >= 0 && in_layer(layer, want - d) < room) return want - d;
    }
    return want;
}

// The tiles of each layer, in their order left to right (`key`), no closer than `span`: two too close are pushed apart, half each. The
// order never changes (a node pulled across another would swap with it and tangle the cables).
static void separate(const nav_graph_t *g, const int *layer, int layers, const float *key, float *x, float span) {
    for (int l = 0; l < layers; l++) {
        int at[NAV_NODES], n = 0;
        for (int i = 0; i < NAV_NODES; i++) if (shown(g, i) && layer[i] == l) at[n++] = i;
        for (int i = 1; i < n; i++)
            for (int j = i; j > 0 && (key[at[j - 1]] > key[at[j]] || (key[at[j - 1]] == key[at[j]] && at[j - 1] > at[j])); j--) {
                const int t = at[j - 1]; at[j - 1] = at[j]; at[j] = t;
            }
        for (int k = 1; k < n; k++) {
            const float over = x[at[k - 1]] + span - x[at[k]];
            if (over > 0) { x[at[k - 1]] -= over / 2; x[at[k]] += over / 2; }
        }
    }
}

void nav_place(nav_graph_t *g, const nav_metrics_t *m) {
    const float down = (float)(m->tile_h + m->gap_y), aside = (float)(m->tile_w + m->gap_x);
    const float max_x = (float)(m->w - m->tile_w);
    const int room = (m->w + m->gap_x) / (m->tile_w + m->gap_x);   // tiles a layer holds

    // The order across each layer of the signal, top down: what nothing feeds by its slot; a node by the mean place of the nodes feeding
    // it (so cables cross little); OUT under what feeds it, the end's "+" right of OUT.
    int depth[NAV_NODES], depths = 0;
    for (int i = 0; i < NAV_NODES; i++) {
        depth[i] = shown(g, i) && is_signal(&g->node[i]) ? g->node[i].depth : -1;
        if (depth[i] + 1 > depths) depths = depth[i] + 1;
    }
    float key[NAV_NODES];
    for (int i = 0; i < NAV_NODES; i++) key[i] = (float)i;
    for (int l = 0; l < depths; l++) {
        for (int i = 0; i < NAV_NODES; i++) {
            if (depth[i] != l || i == NAV_PLUSM) continue;
            float sum = 0;
            int n = 0;
            for (int e = 0; e < g->n_edges; e++)
                if (g->edge[e].to == i && g->edge[e].kind == EDGE_AUDIO && depth[g->edge[e].from] >= 0 && depth[g->edge[e].from] < l) { sum += key[g->edge[e].from]; n++; }
            if (n) key[i] = sum / (float)n + 0.001f * (float)i;
        }
        int rank[NAV_NODES], n = 0;                              // (the keys of a layer as ranks 0, 1, ...: the next layer averages places)
        for (int i = 0; i < NAV_NODES; i++) if (depth[i] == l && i != NAV_PLUSM) rank[n++] = i;
        for (int a = 1; a < n; a++) for (int b = a; b > 0 && key[rank[b - 1]] > key[rank[b]]; b--) { const int t = rank[b - 1]; rank[b - 1] = rank[b]; rank[b] = t; }
        for (int k = 0; k < n; k++) key[rank[k]] = (float)k;
    }
    key[NAV_PLUSM] = key[NAV_OUT] + 0.5f;

    // Heights: each layer of the signal on as many rows as it needs (`room` tiles a row, in its order: many modules nothing feeds yet wrap);
    // a modulator at its target's row (the nearest one with room); the modulators' "+" under the last one.
    int layer[NAV_NODES];
    for (int i = 0; i < NAV_NODES; i++) layer[i] = -1;
    int row = 0;
    for (int l = 0; l < depths; l++) {
        int at[NAV_NODES], n = 0;
        for (int i = 0; i < NAV_NODES; i++) if (depth[i] == l) at[n++] = i;
        for (int a = 1; a < n; a++) for (int b = a; b > 0 && key[at[b - 1]] > key[at[b]]; b--) { const int t = at[b - 1]; at[b - 1] = at[b]; at[b] = t; }
        for (int k = 0; k < n; k++) layer[at[k]] = row + k / room;
        row += (n + room - 1) / room;
    }
    int last_mod = -1;
    for (int i = 0; i < RACK_MAX; i++) {
        if (!shown(g, i) || is_signal(&g->node[i])) continue;
        int want = 0;
        for (int e = 0; e < g->n_edges; e++)
            if (g->edge[e].from == i && g->edge[e].kind == EDGE_MOD && layer[g->edge[e].to] >= 0) { want = layer[g->edge[e].to]; break; }
        layer[i] = free_layer(layer, want, room);
        last_mod = i;
    }
    if (shown(g, NAV_PLUS_MOD)) layer[NAV_PLUS_MOD] = free_layer(layer, last_mod >= 0 ? layer[last_mod] + 1 : 0, room);
    int layers = 0;
    for (int i = 0; i < NAV_NODES; i++) if (layer[i] + 1 > layers) layers = layer[i] + 1;
    for (int i = 0; i < RACK_MAX; i++) {
        if (!shown(g, i) || is_signal(&g->node[i])) continue;
        key[i] = 1000.0f + (float)i;                             // (beside the signal, after it)
        for (int e = 0; e < g->n_edges; e++)
            if (g->edge[e].from == i && g->edge[e].kind == EDGE_MOD && layer[g->edge[e].to] == layer[i]) { key[i] = key[g->edge[e].to] + 0.5f + 0.001f * (float)i; break; }
    }
    key[NAV_PLUS_MOD] = 2000.0f;

    // Across: springs. Along an audio cable a node wants to stand right under the one feeding it; a modulator one tile right of what it
    // modulates; each "+" one tile right of OUT / the last modulator; every node a little toward its first place.
    link_t lk[NAV_LINKS];
    int nl = 0;
    #define LINK(a_, b_, dx_, w_) do { if (nl < NAV_LINKS) lk[nl++] = (link_t){(int8_t)(a_), (int8_t)(b_), (dx_), (w_)}; } while (0)
    for (int e = 0; e < g->n_edges; e++) {
        const nav_edge_t *ed = &g->edge[e];
        if (ed->kind == EDGE_AUDIO) LINK(ed->from, ed->to, 0.0f, 1.0f);
        else if (!is_signal(&g->node[ed->from])) LINK(ed->to, ed->from, aside, MOD_W);
    }
    if (shown(g, NAV_PLUSM)) LINK(NAV_OUT, NAV_PLUSM, aside, 1.0f);
    if (last_mod >= 0 && shown(g, NAV_PLUS_MOD)) LINK(last_mod, NAV_PLUS_MOD, 0.0f, 1.0f);
    #undef LINK
    float x[NAV_NODES], seed[NAV_NODES];
    // where each node starts (and is weakly pulled back to): top down, under the mean of what feeds it; what nothing feeds at its place in
    // its row (a wrapped row starts at the left again); a modulator one tile right of its target, the "+" right of OUT / the last modulator
    for (int i = 0; i < NAV_NODES; i++) seed[i] = (float)(room - 1) * aside;
    for (int l = 0; l < depths; l++)
        for (int i = 0; i < NAV_NODES; i++) {
            if (depth[i] != l) continue;
            float sum = 0;
            int n = 0;
            for (int e = 0; e < g->n_edges; e++)
                if (g->edge[e].to == i && g->edge[e].kind == EDGE_AUDIO && depth[g->edge[e].from] >= 0 && depth[g->edge[e].from] < l) { sum += seed[g->edge[e].from]; n++; }
            seed[i] = n ? sum / (float)n : (float)((int)key[i] % (room > 0 ? room : 1)) * aside;
        }
    seed[NAV_PLUSM] = seed[NAV_OUT] + aside;
    for (int i = 0; i < RACK_MAX; i++) {
        if (!shown(g, i) || is_signal(&g->node[i])) continue;
        for (int e = 0; e < g->n_edges; e++)
            if (g->edge[e].from == i && g->edge[e].kind == EDGE_MOD) { seed[i] = seed[g->edge[e].to] + aside; break; }
    }
    if (last_mod >= 0) seed[NAV_PLUS_MOD] = seed[last_mod];
    for (int i = 0; i < NAV_NODES; i++) x[i] = shown(g, i) ? seed[i] : 0;
    for (int pass = 0; pass < PASSES; pass++) {
        float ax[NAV_NODES], aw[NAV_NODES];                      // each node goes where its springs, on average, want it
        for (int i = 0; i < NAV_NODES; i++) { ax[i] = SEED_W * seed[i]; aw[i] = SEED_W; }
        for (int k = 0; k < nl; k++) {
            const link_t *l = &lk[k];
            ax[l->b] += l->w * (x[l->a] + l->dx); aw[l->b] += l->w;
            ax[l->a] += l->w * (x[l->b] - l->dx); aw[l->a] += l->w;
        }
        for (int i = 0; i < NAV_NODES; i++) if (shown(g, i)) x[i] = ax[i] / aw[i];
        for (int s = 0; s < 4; s++) separate(g, layer, layers, key, x, aside);
        for (int i = 0; i < NAV_NODES; i++) x[i] = x[i] < 0 ? 0 : x[i] > max_x ? max_x : x[i];
    }
    for (int s = 0; s < 40; s++) {                               // the last overlaps out (springs off)
        separate(g, layer, layers, key, x, aside);
        for (int i = 0; i < NAV_NODES; i++) x[i] = x[i] < 0 ? 0 : x[i] > max_x ? max_x : x[i];
    }

    float x0 = 1e9f, x1 = -1e9f;                                 // centred across
    for (int i = 0; i < NAV_NODES; i++) {
        if (!shown(g, i)) continue;
        if (x[i] < x0) x0 = x[i];
        if (x[i] > x1) x1 = x[i];
    }
    const float shift_x = ((float)m->w - (x1 - x0 + (float)m->tile_w)) / 2 - x0;
    g->height = 0;
    for (int i = 0; i < NAV_NODES; i++) {
        if (!shown(g, i)) { g->node[i].x = g->node[i].y = 0; continue; }
        g->node[i].x = (int16_t)(x[i] + shift_x + 0.5f);
        g->node[i].y = (int16_t)((float)layer[i] * down + 0.5f);
        if (g->node[i].y + m->tile_h > g->height) g->height = g->node[i].y + m->tile_h;
    }
}

/* ---------------- the cursor ---------------- */

int nav_move(const nav_graph_t *g, int cur, char dir) {
    if (cur < 0) {                                              // from the header: the top node (the leftmost of a tie)
        int best = -1;
        for (int i = 0; i < NAV_NODES; i++) {
            if (!shown(g, i)) continue;
            if (best < 0 || g->node[i].y < g->node[best].y || (g->node[i].y == g->node[best].y && g->node[i].x < g->node[best].x)) best = i;
        }
        return dir == 'd' && best >= 0 ? best : -1;
    }
    const int ux = dir == 'r' ? 1 : dir == 'l' ? -1 : 0, uy = dir == 'd' ? 1 : dir == 'u' ? -1 : 0;
    int best = -1, best_rank = 2, best_score = 0;
    for (int i = 0; i < NAV_NODES; i++) {
        if (i == cur || !shown(g, i)) continue;
        const int dx = g->node[i].x - g->node[cur].x, dy = g->node[i].y - g->node[cur].y;
        const int along = dx * ux + dy * uy, cross = dx * uy - dy * ux, perp = cross < 0 ? -cross : cross;
        if (along <= 0) continue;                               // not on that side
        const int rank = perp <= along ? 0 : 1;                 // within 45 degrees of the direction first
        const int score = along + 2 * perp;
        if (rank < best_rank || (rank == best_rank && score < best_score)) { best = i; best_rank = rank; best_score = score; }
    }
    if (best >= 0) return best;
    return dir == 'u' ? -1 : cur;                               // nothing above: the header
}
