// The RACK tab of the menu: the rack as a map of nodes (apps/ritual_machine/docs/UI.md section 15.3, level L0; ADR-054: the rack is a
// graph, its map lays it out by itself: nav_graph.h).
//
//   joystick       to the nearest node on that side of the screen (nav_graph.h: nav_move)
//   push           the node's menu, the same at every zoom: Edit (the node's page: scr_node.c), Insert and Add mod (left / right the type, a
//                  push adds it), Mod to, Audio to (then a push on the target), a row per cable out of it (left / right its level or depth, a
//                  push removes it), Para, Env trig, Disconnect all, Delete; on the OUT Insert (at the end of the signal); on FM's,
//                  Strings' or the Input's voice Edit (its page), Insert, Audio to and its cables. Back closes it; Back never deletes
//                  (ADR-046)
// Adding (the user, 2026-12-04): Insert puts the new module on the graph at once and the joystick moves it from place to place, before and
// after the nodes; a push leaves it there, Back takes it out. A source goes nowhere yet: its Audio to chooses right away. Add mod on a
// module modulates it, its Prm and Dpth right away (a motion sequencer: its first lane on that module, its LANE page).
// The edits are the rack's (rack_dirty: applied at once; a level or a depth is a live value); the map follows them.
// The screen has no top bar (screen_def_t.no_header): the battery and the marks are in its corner. The top left corner holds a cog (the
// user, 2026-12-05): up from a node of the top layer reaches it, a push opens SOUND (the preset's rows on top: Load, Save ...), whose Back
// comes back to it; down or right from it, the top node.
//
// FM (ADR-058): the voice is a block of boxes that floats as one node: its six operators wired as the algorithm (nav_ops_place), green what
// is heard (a carrier), violet what only modulates, grey a muted one, and over them the FM box, the whole sound (Bright, Time, Fb on R1..R3;
// its menu has the patch and the algorithm). An operator is a node like the others: R1..R3 are its Lvl, Ratio and decay, its menu Edit (its
// page), Mute, Copy, Paste.
//
// Strings (ADR-059): the same kind of block. The STR box (the oscillators: Det, Mix, Lvl on R1..R3; its menu has Stack, which sets a key's
// voices in one go); under it the four voices a key can play (Pit, Det, Lvl; Mute, Copy, Paste, Remove), a dotted "+" for one it does not
// play (a push adds it); then the lowpass they all go through (Cut, Env, Key; grey when it is off) with the envelope at its left (Atk, Sus, Rel).
//
// A declarative screen (see ui_screen.h) with its own joystick move (`move`):
//   - the nodes are elements 0..NAV_NODES-1, element i = node i of nav_graph.h (slot i, the OUT, the two "+", the voice), placed by layout()
//     where they float (nav_place: in layers down the signal, pulled by their cables, never overlapping); the strip under the map is a
//     static widget; the menu's items follow, stacked in a box over the map;
//   - a node is a box (core/ui_widgets.h): its family's colour, its label in full ("12OC": the number and the type's code); the cursor
//     outlines it;
//   - the cables are S curves (uw_curve) out of the side facing the other end: audio solid, modulation dashed; the selected node's are
//     bright and drawn over the nodes, the others dim under them (the user, 2026-12-05: "easy to read cables");
//   - the strip names the selected node and its ports, so a cable is read without opening the module.
// The map sits under the corner's cog and battery; a tall screen (an area of 140 px or more: 128 x 160) has a three-line strip with the
// ports as chips, a short one (128 x 128) a two-line strip.
// Every zoom floats (ACT_ZOOM, ui->map_zoom; the user, 2026-12-05: "make all zoom levels have the same floating boxes mechanics"): the
// nodes are a graph pulled by their cables (core/nav_force.h: audio, FM and pitch strongly, the other modulations weakly, an audio cable's
// end below its start), with no walls: the graph grows as big as it needs and the view glides over it both ways, following the cursor (a
// graph that fits is centred; never a jump: synth_ui_map_animating). Three levels: 1 wide tiles (84 px: the name, the type and the values
// as bars), 0 the boxes with those values as 2 px bars at their right end, -1 smaller boxes without, closer together (shorter cables). A zoom spreads or draws the graph in about the cursor's node,
// which stays put on the screen, then the nodes glide to their new rest. A new graph (a sound loaded) is laid out at once, from where
// nav_place's layers put it; an edit (a module added, deleted, a cable) moves the nodes from where they were. No "+" on the map: the OUT's
// Insert adds at the end of the signal, a module's Add mod adds a modulator. The menu is the same at every zoom (the user, 2026-12-01).
#include "core/ui_screen.h"
#include "ui/popup.h"
#include "core/ui_widgets.h"
#include "core/nav_graph.h"
#include "core/nav_force.h"
#include "hal/hal_mem.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

// The menu's items (an element's arg): the node's (any zoom), a cable just made; MAP_K0 + k the module's cable k out, MAP_KI0 + k its In
// (a cable into a Mixer: which input).
enum { MAP_EDIT = 100, MAP_INSERT, MAP_ADDMOD, MAP_CONNECT, MAP_AUDIO, MAP_PARA, MAP_PENV, MAP_UNLINK, MAP_DELETE, MAP_FPRM, MAP_FDPTH,
       MAP_CPRM, MAP_CAMT, MAP_CPORT, MAP_K0 = 120, MAP_KI0 = 140, MAP_PATCH = 160, MAP_ALGO, MAP_INIT, MAP_MUTE, MAP_COPY, MAP_PASTE,
       MAP_STACK, MAP_LP, MAP_REMOVE, MAP_CABLES };                           // (CABLES: the pie's only)
#define OUT_MAX     (RACK_AUDIO_MAX + RACK_MOD_MAX)
// ... in their order on screen
static const int k_items[] = {MAP_EDIT, MAP_PATCH, MAP_ALGO, MAP_INIT, MAP_STACK, MAP_LP, MAP_MUTE, MAP_COPY, MAP_PASTE, MAP_REMOVE, MAP_INSERT, MAP_ADDMOD, MAP_CONNECT, MAP_AUDIO,
                              MAP_K0, MAP_KI0, MAP_K0 + 1, MAP_KI0 + 1, MAP_K0 + 2, MAP_KI0 + 2, MAP_K0 + 3, MAP_KI0 + 3, MAP_K0 + 4, MAP_KI0 + 4,
                              MAP_K0 + 5, MAP_KI0 + 5, MAP_K0 + 6, MAP_KI0 + 6, MAP_K0 + 7, MAP_KI0 + 7, MAP_K0 + 8, MAP_KI0 + 8,
                              MAP_K0 + 9, MAP_KI0 + 9,
                              MAP_PARA, MAP_PENV, MAP_UNLINK, MAP_DELETE, MAP_FPRM, MAP_FDPTH, MAP_CPRM, MAP_CPORT, MAP_CAMT};
#define N_ITEMS ((int)(sizeof k_items / sizeof k_items[0]))
enum { E_INFO = NAV_NODES, E_M0, E_COG = E_M0 + 43, E_COUNT };
// ui->map_act: the node's menu open; a cable choosing its target (modulation, audio); a first target's Prm / Dpth; a cable's own; Insert
// placing the new module
enum { MAP_ACT_NONE, MAP_ACT_MENU, MAP_ACT_PICK, MAP_ACT_PARAM, MAP_ACT_PICK_AUDIO, MAP_ACT_CABLE, MAP_ACT_PLACE };

// ui->map_view, with the menus as pies (ADR-071): what MAP_ACT_MENU shows. The pie, or the rows one of its options led to.
enum { MAP_VIEW_PIE, MAP_VIEW_CATS, MAP_VIEW_LIST, MAP_VIEW_CABLES };   // (CATS, LIST: Insert's and Add mod's type, ui->map_add)

#define TILE_PAD 2                       // the margin left and right of the map (the cursor's outline is 2 px outside a tile)
#define MENU_W   96
#define STR_BOX_W 38                     // zoom 1: Strings' STR, LP and ENV boxes (the four voices share the screen's width)
#define ZOOM_MIN (-1)
#define ZOOM_MAX 1
#define NODE_W   24                      // a node's box at zoom -1: "12OC" in the screen's font (the user: no smaller text)
#define NODE_H   12
#define NODE_W0  34                                  // ... at zoom 0: the label, then R1..R3's values as 2 px bars (the user, 2026-12-06:
#define NODE_H0  14                                  // "you can widen and make the box a little higher too": bars 10 px high)
typedef struct { int tile_w, tile_h, strip_h; bool tall; } metrics_t;
static metrics_t metrics(gui_rect_t area, int zoom) {
    const bool tall = area.h >= 140;
    if (zoom > 0) return (metrics_t){84, tall ? 30 : 23, tall ? 22 : 21, tall};
    return (metrics_t){zoom == 0 ? NODE_W0 : NODE_W, zoom == 0 ? NODE_H0 : NODE_H, tall ? 22 : 21, tall};
}
static gui_rect_t g_menu_box;            // the menu's box (layout -> strip_draw, which paints it before the items)
static gui_rect_t g_pie_area;            // ... a pie's: the map's room over the strip
static void pie_show(u8g2_t *g, const gui_style_t *st, const ui_ctx_t *c, gui_rect_t area);
static void cats_show(u8g2_t *g, const gui_style_t *st, const ui_ctx_t *c, gui_rect_t area);
static void list_show(u8g2_t *g, const gui_style_t *st, const ui_ctx_t *c, gui_rect_t area);
static metrics_t g_m = {NODE_W, NODE_H, 22, true};   // the sizes in use (layout -> graph, the drawing)
static int g_zoom, g_map_w = 128 - 2 * TILE_PAD, g_map_x, g_map_y, g_scroll, g_scroll_x;
static nav_force_t g_force;              // where the nodes float (layout -> graph): their centres, in the current zoom's pixels
static bool g_force_set;                 // laid out; false: the next frame lays the graph out from scratch
static int g_level = 1;                  // the zoom + 1 the force graph is laid out for
static metrics_t g_fm = {NODE_W, NODE_H, 22, true};   // ... and its sizes

// The backtrack's reel at the OUT's right side (ADR-093; not in the Pads' effects), its radius at a level (the zoom + 1); reel_w: how far
// it stands out of the box.
static int reel_r(int level) { return level <= 0 ? 6 : level == 1 ? 7 : 10; }
static int reel_w(const rack_t *r, int level) { return r->fx ? 0 : 2 * reel_r(level) + 1; }

static bool on_graph(const nav_node_t *n) { return n->kind != NODE_NONE && n->kind != NODE_PLUS; }
static bool has_page(const nav_node_t *n) { return n->kind == NODE_VOICE || n->kind == NODE_OP; }      // (the synth's own: a push opens it)

// The voice's boxes (nav_ops_place, nav_str_place) at a level (the zoom + 1) with its tiles; NULL: no FM or Strings voice on the map. Up to
// zoom 0 they fit the screen's width.
static bool is_fm(const rack_t *r) { return synth_type_is_fm(r->cfg.type) && !r->fx; }
static bool is_str(const rack_t *r) { return synth_type_is_strings(r->cfg.type) && !r->fx; }
static bool has_ops(const rack_t *r) { return is_fm(r) || is_str(r); }
// Strings: the voice (0..3), else -1; one a key does not play ("+"); its values.
static int str_voice(const rack_t *r, int node) { return is_str(r) && node >= NAV_OP0 && node < NAV_OP0 + STR_VOX ? node - NAV_OP0 : -1; }
static const str_params_t *str_of(const ui_ctx_t *c) { return &c->params->str; }
static bool str_free(const ui_ctx_t *c, int node) { return str_voice(c->rack, node) >= 0 && str_voice(c->rack, node) >= str_voices(str_of(c)); }
static const nav_ops_t *ops_at(const rack_t *r, int level, const metrics_t *m) {
    static nav_ops_t o;
    static int algo, at = -1, w, h;
    static const int gap[3] = {4, 8, 12}, down[3] = {6, 8, 12};
    if (!has_ops(r)) return NULL;
    const int shape = is_str(r) ? 0 : r->cfg.fm.algorithm;             // (an algorithm is 1..32)
    if (algo != shape || at != level || w != m->tile_w || h != m->tile_h) {
        algo = shape; at = level; w = m->tile_w; h = m->tile_h;
        if (is_str(r) && level == 2) nav_str_place(&o, 124, STR_BOX_W, h, 4, down[level]);
        else if (is_str(r)) nav_str_place(&o, 119, w, h, gap[level], down[level]);
        else nav_ops_place(&o, algo, level < 2 ? 119 : 0, w, h, gap[level], down[level]);
    }
    return &o;
}

// The graph of the rack on show in nav_place's layers (28 x 14 tiles 4 px apart: where a new graph starts before it floats, and Insert's
// places). The graph is rebuilt at every use (24 modules: cheap, and nothing to keep in step with the rack); its layers are only worked
// out again when the graph changed.
#define PLACE_M(w) ((nav_metrics_t){(w), 28, 14, 4, 4})
static const nav_graph_t *placed_graph(const ui_ctx_t *c) {
    static nav_graph_t built, placed;
    static nav_metrics_t at;
    static bool have;
    nav_graph_t fresh;
    nav_build(&fresh, c->rack);
    const nav_metrics_t m = PLACE_M(g_map_w);
    if (!have || memcmp(&fresh, &built, sizeof fresh) != 0 || memcmp(&m, &at, sizeof m) != 0) {
        built = fresh; placed = fresh; at = m; have = true;
        nav_place(&placed, &m);
    }
    return &placed;
}

// The graph as drawn: the nodes where the force graph has them (a node's top left from its centre), the "+" off the map; a module not on
// it yet (just added: the next frame places it) in its middle.
static const nav_graph_t *graph(const ui_ctx_t *c) {
    static nav_graph_t floating;
    const nav_graph_t *p = placed_graph(c);
    floating = *p;
    floating.height = 0;
    for (int i = 0; i < NAV_NODES; i++) {
        nav_node_t *n = &floating.node[i];
        if (!on_graph(n)) { n->kind = NODE_NONE; continue; }
        float x = (float)p->node[i].x + (float)g_m.tile_w / 2, y = (float)p->node[i].y + (float)g_m.tile_h / 2;
        if (g_force_set) { x = g_force.on[i] ? g_force.x[i] : g_force.cx; y = g_force.on[i] ? g_force.y[i] : g_force.cy; }
        n->x = (int16_t)lroundf(x - (float)g_m.tile_w / 2);
        n->y = (int16_t)lroundf(y - (float)g_m.tile_h / 2);
    }
    const nav_ops_t *o = ops_at(c->rack, g_level, &g_m);
    if (o) {
        const nav_node_t *v = &p->node[NAV_VOICE];
        const bool on = g_force_set && g_force.on[NAV_VOICE];
        nav_add_ops(&floating, c->rack, o, is_str(c->rack) ? str_voices(str_of(c)) : 0, on ? g_force.x[NAV_VOICE] : (float)v->x + (float)g_m.tile_w / 2,
                    on ? g_force.y[NAV_VOICE] : (float)v->y + (float)g_m.tile_h / 2, g_m.tile_w, g_m.tile_h);
    }
    return &floating;
}

// A cable choosing its target stops (Back, a zoom); the popup says so.
static void pick_cancel(synth_ui_t *ui) {
    ui->map_act = MAP_ACT_NONE;
    ui->map_src = 0;
    snprintf(ui->rack_msg, sizeof ui->rack_msg, "Connect cancelled");
}

static bool picking(const synth_ui_t *ui);
// ui->menu_tab is a place in the tabs: which tab is there (every rack has the same ones).
static bool on_map_tab(const synth_ui_t *ui) { return tab_kind(NULL, ui->menu_tab) == TAB_RACK; }
static bool map_on_show(const synth_ui_t *ui) {
    return ui->in_rack && on_map_tab(ui) && !ui->map_at && !ui->rack_menu;
}

bool synth_ui_map_can_zoom(const synth_ui_t *ui, int dir) {
    return map_on_show(ui) && (dir > 0 ? ui->map_zoom < ZOOM_MAX : ui->map_zoom > ZOOM_MIN);
}

bool synth_ui_map_zoom(synth_ui_t *ui, int steps) {
    if (!map_on_show(ui)) return false;
    int z = ui->map_zoom + steps;
    z = z < ZOOM_MIN ? ZOOM_MIN : z > ZOOM_MAX ? ZOOM_MAX : z;
    if (z == ui->map_zoom) return false;
    if (picking(ui)) pick_cancel(ui);
    ui->map_zoom = (int8_t)z;
    return true;
}

/* ---------------- the force graph (core/nav_force.h) ---------------- */

static uint32_t g_force_edges;           // its cables (edges_key)
static uint16_t g_force_key[NAV_NODES];  // what each of its nodes is: a module's number and type, KEY_OUT, KEY_VOICE (a slot's index moves on
                                         // a delete; another sound uses the numbers again: 3 its LFO is not 3 the oscillator it replaces)
static uint32_t g_force_ms;              // the clock at its last step
static uint16_t g_tune_at, g_spawn_at;   // nav_tune_gen and nav_spawn_gen it was laid out with
#define KEY_VOICE 0xFFFE
#define KEY_OUT 0xFFFF
#define STEP_MS 16                       // a step every 16 ms (about 60 a second, whatever the frame rate)
#define FREEZE_MS 750                    // then the nodes stop where they are, this long after it was last set going (the user, 2026-12-06:
                                         // "freeze the nodes in place after 750ms, then they stop wiggling")
static uint32_t g_force_from;            // the clock when it was last set going: laid out, nodes joining, the forces' numbers changed

static uint16_t key_of(const nav_graph_t *g, const rack_t *r, int i) {
    const nav_node_t *n = &g->node[i];
    return n->kind == NODE_MODULE ? (uint16_t)(r->slot[n->slot].id | r->slot[n->slot].type << 8) : n->kind == NODE_OUT ? KEY_OUT : n->kind == NODE_VOICE ? KEY_VOICE : 0;
}

static uint32_t edges_key(const nav_graph_t *g) {
    uint32_t h = 2166136261u;
    for (int e = 0; e < g->n_edges; e++) h = (((h ^ (uint8_t)g->edge[e].from) * 16777619u ^ (uint8_t)g->edge[e].to) * 16777619u ^ g->edge[e].kind) * 16777619u;
    return h;
}

// The cables as springs: audio (its target under its source), FM (an oscillator modulating) and a pitch modulation pull strongly, any
// other modulation (its source beside its target) weakly.
static void force_springs(const nav_graph_t *g, const rack_t *r) {
    g_force.n_springs = 0;
    g_force_edges = edges_key(g);
    for (int e = 0; e < g->n_edges; e++) {
        const nav_edge_t *ed = &g->edge[e];
        if (ed->kind != EDGE_MOD) { nav_force_audio(&g_force, ed->from, ed->to, nav_tune.strong); continue; }
        float k = nav_tune.strong;
        if (ed->from < RACK_MAX && ed->to < RACK_MAX) {
            const rack_slot_t *s = &r->slot[ed->from];
            const depth_unit_t *u = s->type == MOD_MSEQ ? NULL : rack_depth_unit((module_type_t)r->slot[ed->to].type, s->tgt_param);
            k = s->type == MOD_OSC || (u && !strcmp(u->unit, "st")) ? nav_tune.strong : nav_tune.weak;
        } else if (ed->to == NAV_VOICE) {                                          // (FM's voice: one for all a modulator does to it)
            bool again = false;
            for (int p = 0; p < e; p++) again |= g->edge[p].from == ed->from && g->edge[p].to == ed->to && g->edge[p].kind == EDGE_MOD;
            if (again) continue;
            k = nav_tune.weak;
        }
        nav_force_mod(&g_force, ed->from, ed->to, k);
    }
}

// The level's numbers (nav_tune): its cables' length, its push, its boxes and the gap between them; the voice's room (FM: its operators).
static void force_params(const rack_t *r) {
    const nav_ops_t *o = ops_at(r, g_level, &g_fm);
    g_force.wide[NAV_VOICE] = o ? (float)(o->half - g_fm.tile_w / 2) : 0;
    g_force.up[NAV_VOICE] = o ? (float)(o->up - g_fm.tile_h / 2) : 0;
    const int lv = g_level;
    g_force.wide[NAV_OUT] = (float)reel_w(r, lv);
    const float w = (float)g_fm.tile_w + nav_tune.gap[lv];
    g_force.rest = nav_tune.rest[lv];
    g_force.push = nav_tune.push * w * w;
    g_force.gap = nav_tune.gap[lv];
    g_force.hw = (float)g_fm.tile_w / 2; g_force.hh = (float)g_fm.tile_h / 2;
    g_force.pull = nav_tune.pull; g_force.mod = nav_tune.mod; g_force.cross = nav_tune.cross; g_force.damp = nav_tune.damp;
}

static bool g_cam_snap = true;           // the view goes straight to its place at the next frame (a new graph)

// The graph spread or drawn in to another level's boxes (about its centre), its numbers taken, set moving: a zoom.
static void force_rescale(int level, const metrics_t *m, const rack_t *r) {
    const float sx = ((float)m->tile_w + nav_tune.gap[level]) / ((float)g_fm.tile_w + nav_tune.gap[g_level]);
    const float sy = ((float)m->tile_h + nav_tune.gap[level]) / ((float)g_fm.tile_h + nav_tune.gap[g_level]);
    for (int i = 0; i < NAV_NODES; i++) {
        if (!g_force.on[i]) continue;
        g_force.x[i] = g_force.cx + (g_force.x[i] - g_force.cx) * sx;
        g_force.y[i] = g_force.cy + (g_force.y[i] - g_force.cy) * sy;
        g_force.vx[i] = g_force.vy[i] = 0;
    }
    g_level = level; g_fm = *m;
    force_params(r);
    nav_force_go(&g_force);
}

// A graph from scratch: each node where nav_place's layers put it, then settled at once (a sound loaded shows its graph straight away).
// Always laid out with zoom 0's boxes, then spread to this zoom's and settled again: the wide tiles from scratch could leave a modulator
// stuck on a cable under its target (seen 2026-12-06, four modulators on a filter); spread from the boxes' layout they keep it.
static void force_spawn(const nav_graph_t *p, const rack_t *r) {
    const int level = g_level;
    const metrics_t m = g_fm;
    g_level = 1;
    g_fm = (metrics_t){NODE_W0, NODE_H0, m.strip_h, m.tall};
    const float gap = nav_tune.gap[g_level], sx = ((float)g_fm.tile_w + gap) / 32.0f, sy = ((float)g_fm.tile_h + gap) / 18.0f;
    float x0 = 1e9f, x1 = -1e9f, y0 = 1e9f, y1 = -1e9f;
    for (int i = 0; i < NAV_NODES; i++) {
        if (!on_graph(&p->node[i])) continue;
        const float x = ((float)p->node[i].x + 14) * sx, y = ((float)p->node[i].y + 7) * sy;
        x0 = x < x0 ? x : x0; x1 = x > x1 ? x : x1; y0 = y < y0 ? y : y0; y1 = y > y1 ? y : y1;
    }
    const float cx = x1 >= x0 ? (x0 + x1) / 2 : 0, cy = y1 >= y0 ? (y0 + y1) / 2 : 0;
    nav_force_init(&g_force, cx, cy, 1, 1, 1, 1);
    force_params(r);
    for (int i = 0; i < NAV_NODES; i++) {
        g_force_key[i] = key_of(p, r, i);
        if (on_graph(&p->node[i])) nav_force_put(&g_force, i, ((float)p->node[i].x + 14) * sx, ((float)p->node[i].y + 7) * sy);
    }
    force_springs(p, r);
    nav_force_settle(&g_force);
    if (level != g_level || m.tile_w != g_fm.tile_w || m.tile_h != g_fm.tile_h) {
        force_rescale(level, &m, r);
        nav_force_settle(&g_force);
    }
    g_force_set = true;
    g_cam_snap = true;
}

// Before each frame: the graph laid out (from scratch the first time, after `force spawn`, or when most of its nodes changed: another
// sound), spread or drawn in to a new zoom's boxes (about its centre: the layout keeps the cursor's node in place on the screen), the
// numbers taken again after `force NAME VALUE`, kept in step with the rack (a node keeps its place by what it is; one joining starts
// beside a node it is cabled to), then the steps the time since the last frame asks for (no clock, as in the tests: one a frame).
static void force_update(const ui_ctx_t *c, const metrics_t *m) {
    const nav_graph_t *p = placed_graph(c);
    const rack_t *r = c->rack;
    const int level = g_zoom + 1;
    if (!g_force_set || g_spawn_at != nav_spawn_gen) {
        g_level = level; g_fm = *m;
        g_spawn_at = nav_spawn_gen; g_tune_at = nav_tune_gen;
        force_spawn(p, r);
        g_force_ms = g_force_from = c->ui->now_ms;
        return;
    }
    bool went = false;                                                             // set going again: the 750 ms start over
    if (level != g_level || g_fm.tile_h != m->tile_h) { force_rescale(level, m, r); went = true; }   // a zoom: scaled to the new boxes, then it glides
    const nav_ops_t *o = ops_at(r, g_level, &g_fm);
    const bool other_algo = o && ((float)(o->half - g_fm.tile_w / 2) != g_force.wide[NAV_VOICE] || (float)(o->up - g_fm.tile_h / 2) != g_force.up[NAV_VOICE]);
    if (g_tune_at != nav_tune_gen || other_algo) {                                 // `force NAME VALUE`, FM's operators in another shape: settles again from where it is
        g_tune_at = nav_tune_gen;
        force_params(r);
        force_springs(p, r);
        nav_force_go(&g_force);
        went = true;
    }
    bool changed = edges_key(p) != g_force_edges;
    for (int i = 0; i < NAV_NODES && !changed; i++) changed = key_of(p, r, i) != g_force_key[i] || on_graph(&p->node[i]) != g_force.on[i];
    if (changed) {                                                                 // the rack changed under it
        const nav_force_t old = g_force;
        uint16_t old_key[NAV_NODES];
        memcpy(old_key, g_force_key, sizeof old_key);
        bool kept[NAV_NODES] = {false};
        int n_on = 0, n_kept = 0;
        for (int i = 0; i < NAV_NODES; i++) {
            g_force_key[i] = key_of(p, r, i);
            g_force.on[i] = false;
            if (!on_graph(&p->node[i])) continue;
            n_on++;
            for (int j = 0; j < NAV_NODES; j++)
                if (old.on[j] && old_key[j] == g_force_key[i]) { nav_force_put(&g_force, i, old.x[j], old.y[j]); kept[i] = true; n_kept++; break; }
        }
        if (n_kept * 2 < n_on) { force_spawn(p, r); g_force_from = c->ui->now_ms; return; }   // another sound: laid out anew
        for (int i = 0; i < NAV_NODES; i++) {                                     // a new node: beside one it is cabled to, else in the middle
            if (!on_graph(&p->node[i]) || kept[i]) continue;
            float x = g_force.cx, y = g_force.cy;
            for (int e = 0; e < p->n_edges; e++) {
                const int o = p->edge[e].from == i ? p->edge[e].to : p->edge[e].to == i ? p->edge[e].from : -1;
                if (o >= 0 && kept[o]) { x = g_force.x[o] + 6; y = g_force.y[o] + (p->edge[e].to == i ? g_force.hh * 3 : -g_force.hh * 3); break; }
            }
            nav_force_put(&g_force, i, x, y);
        }
        force_springs(p, r);
        nav_force_go(&g_force);
        went = true;
    }
    const uint32_t now = c->ui->now_ms;
    if (went) g_force_from = now;
    int steps = 1;
    if (now) {
        if (now - g_force_ms > 500) g_force_ms = now - STEP_MS;                   // (back after a while: no catching up)
        steps = (int)((now - g_force_ms) / STEP_MS);
        g_force_ms += (uint32_t)(steps * STEP_MS);
    }
    for (int k = 0; k < steps; k++) nav_force_step(&g_force);
    if (now && g_force.moving && now - g_force_from >= FREEZE_MS) {                // frozen where they are (no clock, as in the tests: never)
        g_force.moving = false;
        for (int i = 0; i < NAV_NODES; i++) g_force.vx[i] = g_force.vy[i] = 0;
    }
}

static bool g_cam_moving;                // the view still gliding to its place
void synth_ui_map_view(int *x, int *y) { *x = g_scroll_x; *y = g_scroll; }
bool synth_ui_map_animating(const synth_ui_t *ui) {
    return ui->in_rack && on_map_tab(ui) && !ui->map_at && g_force_set && (g_force.moving || g_cam_moving);
}

bool synth_ui_map_info(synth_ui_t *ui, const char *name, const char *val, int arrow, uint32_t now_ms) {
    if (!(ui->in_rack && on_map_tab(ui) && !ui->map_at && !ui->br_open)) return false;
    snprintf(ui->map_info[0], sizeof ui->map_info[0], "%s", name);
    snprintf(ui->map_info[1], sizeof ui->map_info[1], "%s", val);
    ui->map_info_arrow = (int8_t)(arrow < 0 ? -1 : arrow > 0 ? 1 : 0);
    ui->map_info_until = now_ms + SYNTH_UI_MAP_INFO_MS;
    if (!ui->map_info_until) ui->map_info_until = 1;                               // (0 means none)
    return true;
}

bool synth_ui_map_info_tick(synth_ui_t *ui, uint32_t now_ms) {
    if (!ui->map_info_until || (int32_t)(now_ms - ui->map_info_until) < 0) return false;
    ui->map_info_until = 0;
    return true;
}

bool synth_ui_map_node_at(int node, float *x, float *y) {
    if (!g_force_set || node < 0 || node >= NAV_NODES || !g_force.on[node]) return false;
    *x = g_force.x[node]; *y = g_force.y[node];
    return true;
}

static int item_arg(int e) { return e >= E_M0 && e < E_M0 + N_ITEMS ? k_items[e - E_M0] : 0; }
static bool picking(const synth_ui_t *ui) { return ui->map_act == MAP_ACT_PICK || ui->map_act == MAP_ACT_PICK_AUDIO; }
static bool placing(const synth_ui_t *ui) { return ui->map_act == MAP_ACT_PLACE; }

/* ---------------- the nodes ---------------- */

static bool node_shown(const ui_ctx_t *c) {                    // (on the graph, a module just added too, which the next frame gives its place)
    return graph(c)->node[c->arg].kind != NODE_NONE;
}
static bool node_enabled(const ui_ctx_t *c) {                  // (behind the menu they are drawn, not visited; a module being placed keeps the cursor)
    return !c->ui->rack_menu && node_shown(c) && (!placing(c->ui) || c->arg == c->ui->row - 1);
}

static bool item_enabled(const ui_ctx_t *c);
static int first_item(const ui_ctx_t *c) {
    for (int i = E_M0; i < E_M0 + N_ITEMS; i++) { ui_ctx_t x = *c; x.arg = item_arg(i); if (item_enabled(&x)) return i; }
    return -1;
}
static int item_element(int arg) {
    for (int i = E_M0; i < E_M0 + N_ITEMS; i++) if (item_arg(i) == arg) return i;
    return E_M0;
}
static bool item_can(const ui_ctx_t *c);                        // the menu has this item here (whatever a pie's view shows of it)
static bool can_any(const ui_ctx_t *c) {
    for (int i = E_M0; i < E_M0 + N_ITEMS; i++) { ui_ctx_t x = *c; x.arg = item_arg(i); if (item_can(&x)) return true; }
    return false;
}

static void fit_type(const ui_ctx_t *c);
static void menu_close(const ui_ctx_t *c);
static bool cog_enabled(const ui_ctx_t *c);

// The parameter a new modulation starts on: the first of that type a modulator can drive.
static int first_param(module_type_t t) {
    for (int p = 0; p < rack_param_count(t); p++) if (rack_depth_unit(t, p)) return p;
    return 0;
}

// What a modulation made on a node goes to: a module, the voice (its pitch first), one of its boxes (an operator: its level first; Strings'
// lowpass: its cutoff); RACK_NONE: nothing there (one of Strings' voices: a modulation moves them all).
static int mod_end(const rack_t *r, int node, int *param) {
    *param = 0;
    if (node >= 0 && node < RACK_MAX && node < r->count) { *param = first_param((module_type_t)r->slot[node].type); return node; }
    if (!has_ops(r) || (node != NAV_VOICE && (node < NAV_OP0 || node >= NAV_OP0 + NAV_OPS))) return RACK_NONE;
    const int p = rack_voice_param(r, node == NAV_VOICE ? -1 : node - NAV_OP0);
    if (p < 0) return RACK_NONE;
    *param = p;
    return RACK_VOICE;
}

// The menu on `node` with only the new modulation's parameter and depth (cable: its own, its index + 1; 0: the module's first target), or
// the new audio cable's level.
static void cable_menu(const ui_ctx_t *c, int node, int cable) {
    synth_ui_t *ui = c->ui;
    ui->map_cable = (uint8_t)cable;
    ui->rack_menu = true;
    ui->map_menu = (uint8_t)(node + 1);
    ui->map_act = cable ? MAP_ACT_CABLE : MAP_ACT_PARAM;
    ui->latched = false;
    const int first = first_item(c);
    ui->row = first >= 0 ? first + 1 : node + 1;
}

// The cursor chooses what `src` goes to or modulates, starting on node `at`.
static void pick_start(synth_ui_t *ui, int src, bool audio, int at) {
    ui->rack_menu = false;
    ui->map_menu = 0;
    ui->latched = false;
    ui->map_act = audio ? MAP_ACT_PICK_AUDIO : MAP_ACT_PICK;
    ui->map_src = (uint8_t)(src + 1);
    ui->row = at + 1;
}

// A Connect choosing its target (any zoom): a push on a module takes it (its first parameter), then the menu on the source with only
// the new cable's Prm and Dpth; anything else is refused, the popup says why, and the choosing goes on.
// Audio to: a push on a processor further down takes it, at level 1, then its Lvl row (a Mixer: its first free input, In above Lvl picks
// another); refused (rack_audio_can) the popup says why.
// Mod to: its first target (then the rack's Prm and Dpth) or one more (then that cable's Prm and Dpth: rack_mod_can).
// From the voice (FM, Strings, Input): its routes become its own cables first (rack_voice_own), so the new one adds to them.
static void node_label(const ui_ctx_t *c, int node, char *out, int n);
static void pick_target(const ui_ctx_t *c) {
    synth_ui_t *ui = c->ui;
    const nav_node_t *n = &graph(c)->node[c->arg];
    const int src_node = ui->map_src - 1, src = src_node == NAV_VOICE ? RACK_VOICE : src_node;
    const bool audio = ui->map_act == MAP_ACT_PICK_AUDIO;
    int prm = 0;
    const int to = n->kind == NODE_MODULE ? n->slot : audio ? (n->kind == NODE_OUT ? RACK_OUT : RACK_NONE)   // (audio: the OUT too)
                   : n->kind == NODE_OP || n->kind == NODE_VOICE ? mod_end(c->rack, c->arg, &prm) : RACK_NONE;   // (Mod to: FM's box, an operator)
    if (!audio && to >= 0) prm = first_param((module_type_t)c->rack->slot[to].type);
    if (to == RACK_NONE) {
        char name[8];
        node_label(c, c->arg, name, sizeof name);
        snprintf(ui->rack_msg, sizeof ui->rack_msg, "%s takes no %s", name, audio ? "cable" : "modulation");
        return;
    }
    if (src == RACK_VOICE) rack_voice_own(c->rack);                     // (the sound does not change)
    const int port = audio ? rack_audio_port(c->rack, src, to) : 0;   // (a Mixer: its first free input, then In picks another)
    if (audio ? !rack_audio_can(c->rack, src, to, port < 0 ? 0 : port, ui->rack_msg, sizeof ui->rack_msg)
              : !rack_mod_can(c->rack, src, to, ui->rack_msg, sizeof ui->rack_msg)) return;
    const bool is_first = !audio && rack_mod_targets(c->rack, src) == 0;
    if (audio ? !rack_audio_connect(c->rack, src, to, port) : !rack_mod_connect(c->rack, src, to, prm)) return;
    ui->rack_dirty = true;
    cable_menu(c, src_node, is_first ? 0 : c->rack->n_cables);
}

/* ---------------- Insert: the new module moved about the graph by the joystick ---------------- */

// The rack itself holds the module while it is placed (so the map, its strip and the zoom show the graph as it would be); g_base is the rack
// without it, put back for every other place and by Back. A place is a side of a node: rack_insert_by.
static rack_t *g_base;                   // (a bulk allocation, made by the first Insert)
static uint32_t g_place_key;             // the cables of the place shown: two sides that are the same place are one step

// A node's end of an audio cable: the module's slot, RACK_OUT, RACK_VOICE; RACK_NONE for a "+".
static int end_of(int node) { return node == NAV_OUT ? RACK_OUT : node == NAV_VOICE ? RACK_VOICE : node >= 0 && node < RACK_MAX ? node : RACK_NONE; }

static uint32_t cables_key(const rack_t *r) {
    uint32_t h = 2166136261u;
    for (int k = 0; k < r->n_cables; k++)
        h = ((((h ^ r->cable[k].kind) * 16777619u ^ r->cable[k].from) * 16777619u ^ r->cable[k].to) * 16777619u ^ r->cable[k].param) * 16777619u;
    return h;
}

// The values a knob changed meanwhile stay.
static void keep_values(const rack_t *r) {
    g_base->cfg = r->cfg;
    for (int i = 0; i < g_base->count; i++) {
        const int j = rack_find(r, g_base->slot[i].id);
        if (j != RACK_NONE) memcpy(g_base->slot[i].v, r->slot[j].v, sizeof r->slot[j].v);
    }
}

// The module at that side of `node`: true when the rack takes it there (the cursor on it); else it stays where it was.
static bool place_at(synth_ui_t *ui, rack_t *r, int node, bool after) {
    const module_type_t t = (module_type_t)ui->rack_type;
    const int end = end_of(node);
    if (end == RACK_NONE || !rack_insert_fits(g_base, end, after, t)) return false;
    keep_values(r);
    *r = *g_base;
    const int m = rack_insert_by(r, end, after, t);
    if (m == RACK_NONE) {
        if (ui->map_src) rack_insert_by(r, end_of(ui->map_src - 1), ui->map_after, t);
        return false;
    }
    ui->map_src = (uint8_t)(node + 1);
    ui->map_after = after;
    ui->row = m + 1;
    return true;
}
static bool place_moved(synth_ui_t *ui, rack_t *r, int node, bool after) {          // ... and it is another place
    if (!place_at(ui, r, node, after)) return false;
    const uint32_t key = cables_key(r);
    const bool moved = key != g_place_key;
    g_place_key = key;
    return moved;
}

static void place_end(synth_ui_t *ui, rack_t *r, bool keep) {
    if (!keep) {
        keep_values(r);
        *r = *g_base;
        ui->row = ui->map_src;                                     // back on the node it was by
        snprintf(ui->rack_msg, sizeof ui->rack_msg, "Insert cancelled");
    }
    ui->map_act = MAP_ACT_NONE;
    ui->map_src = 0;
    ui->latched = false;
    ui->rack_dirty = true;
}

// The module of type rack_type by `node`, after it where that is a place, else before it. False: nowhere.
static bool place_start(const ui_ctx_t *c, int node) {
    synth_ui_t *ui = c->ui;
    if (!g_base) g_base = (rack_t *)mem_bulk_alloc(sizeof *g_base);
    if (!g_base) return false;
    *g_base = *c->rack;
    ui->map_src = 0;
    if (!place_at(ui, c->rack, node, true) && !place_at(ui, c->rack, node, false)) { *c->rack = *g_base; return false; }
    g_place_key = cables_key(c->rack);
    ui->rack_menu = false;
    ui->map_menu = 0;
    ui->map_act = MAP_ACT_PLACE;
    ui->latched = false;
    return true;
}

// Down: after the node it is by, then before and after the next one down; up the other way; left / right: the same side of the node beside.
// On the graph without it (zoom 0's layout), past what is no place (a modulator, a "+") or the same one.
static void place_move(const ui_ctx_t *c, char dir) {
    static nav_graph_t g;
    synth_ui_t *ui = c->ui;
    nav_build(&g, g_base);
    nav_place(&g, &PLACE_M(g_map_w));
    const bool side = dir == 'l' || dir == 'r', was = ui->map_after;
    int n = ui->map_src - 1;
    if (!side && was == (dir == 'u') && place_moved(ui, c->rack, n, !was)) return;   // its other side
    for (int k = 0; k < NAV_NODES; k++) {
        const int to = nav_move(&g, n, dir);
        if (to < 0 || to == n) return;
        n = to;
        const bool first = side ? was : dir == 'u';
        if (place_moved(ui, c->rack, n, first) || place_moved(ui, c->rack, n, !first)) return;
    }
}

bool synth_ui_map_watch(synth_ui_t *ui, rack_t *rack) {
    if ((!picking(ui) && !placing(ui)) || map_on_show(ui)) return false;
    const int row = ui->row;
    if (placing(ui)) { ui->map_row = ui->map_src; place_end(ui, rack, false); } else pick_cancel(ui);
    ui->row = row;                                                 // (the screen that came up keeps its own)
    return true;
}


// A node's page (scr_node.c), on its first value row.
static void open_page(synth_ui_t *ui, const rack_t *r, int node) {
    ui->map_at = (uint8_t)(node + 1);
    ui->map_page = 0;
    ui->map_pick = false;
    ui->fm_from_list = false;
    ui->latched = false;
    ui->row = scr_node_first_row(ui, r, node);
}

// A push on a node: its menu (the same at every zoom; the voice's too: Edit is its page); while a cable chooses its target, the target.
static void node_activate(const ui_ctx_t *c) {
    const nav_node_t *n = &graph(c)->node[c->arg];
    synth_ui_t *ui = c->ui;
    if (picking(ui)) { pick_target(c); return; }
    if (placing(ui)) { place_end(ui, c->rack, true); return; }
    if (n->kind == NODE_NONE) return;
    if (str_free(c, c->arg)) {                                   // a voice the key does not play yet: the next one joins
        str_params_t *s = &c->params->str;
        ui->row = NAV_OP0 + str_voices(s) + 1;
        s->voices = (float)(str_voices(s) + 1);
        ui->rack_dirty = true;
        return;
    }
    ui->rack_menu = true;
    ui->map_menu = (uint8_t)(c->arg + 1);
    ui->map_act = MAP_ACT_MENU;
    ui->map_view = MAP_VIEW_PIE;
    ui->map_slot = 0;
    fit_type(c);                                                 // (Insert's and Add mod's types: ones that node takes)
    if (!can_any(c)) { menu_close(c); return; }
    const int first = first_item(c);
    ui->row = (first < 0 ? E_M0 : first) + 1;                    // (a pie: no row, the events are its own)
    ui->latched = false;
}

// The joystick: from node to node on the map; in the menu, up and down its items (left / right change a value: there is nowhere to go).
static int node_move(const ui_ctx_t *c, int cur, char dir) {
    if (placing(c->ui) && cur >= 0) { place_move(c, dir); return c->ui->row - 1; }
    if (!c->ui->rack_menu) {
        if (cur == E_COG) return dir == 'd' || dir == 'r' ? nav_move(graph(c), -1, 'd') : cur;   // the cog: down or right, the top node
        const int next = nav_move(graph(c), cur, dir);
        return (next == cur || next < 0) && cur >= 0 && dir == 'u' && cog_enabled(c) ? E_COG : next;   // up from the top layer: the cog
    }
    if (cur < E_M0) return first_item(c);
    if (dir == 'l' || dir == 'r') return cur;
    const int step = dir == 'd' ? 1 : -1;
    for (int i = cur + step; i >= E_M0 && i < E_M0 + N_ITEMS; i += step) {
        ui_ctx_t x = *c;
        x.arg = item_arg(i);
        if (item_enabled(&x)) return i;
    }
    return cur;
}

/* ---------------- the cog: SOUND and the presets ---------------- */

#define COG_W 13                         // its room in the corner (the nodes of the top layer under it, as under the battery)
static bool cog_enabled(const ui_ctx_t *c) { return !c->ui->rack_menu && !picking(c->ui) && !placing(c->ui); }
static void cog_activate(const ui_ctx_t *c) {
    synth_ui_go(c->ui, c->rack, SYNTH_GO_SOUND);
    c->ui->row = 1;                                            // (Load)
    c->ui->sound_from_cog = true;
}

bool ui_map_cog_open(const ui_ctx_t *c) {
    if (!cog_enabled(c)) return false;
    cog_activate(c);
    return true;
}

// A gear: a ring with eight teeth, about its middle; on the cursor white on its box.
static void cog_draw(u8g2_t *g, const gui_style_t *st, const ui_ctx_t *c, gui_rect_t r, bool focused, bool latched) {
    (void)st; (void)latched;
    ui_cog_draw(g, r, focused && cog_enabled(c));
}

static bool map_back(const ui_ctx_t *c) {
    if (picking(c->ui)) { pick_cancel(c->ui); return true; }
    if (placing(c->ui)) { place_end(c->ui, c->rack, false); return true; }
    if (!c->ui->rack_menu) return false;                       // (then up: the header, then out of the menu: ui_input.c)
    if (!c->ui->menu_list && c->ui->map_act == MAP_ACT_MENU && c->ui->map_view != MAP_VIEW_PIE) {   // a pie's rows: back to the pie
        c->ui->map_view = MAP_VIEW_PIE;
        c->ui->row = E_M0 + 1;
        return true;
    }
    menu_close(c);
    return true;
}

static void node_label(const ui_ctx_t *c, int node, char *out, int n) {
    const nav_node_t *nd = &graph(c)->node[node];
    if (nd->kind == NODE_OUT) snprintf(out, (size_t)n, "OUT");
    else if (nd->kind == NODE_VOICE) snprintf(out, (size_t)n, "%s", synth_type_is_fm(c->rack->cfg.type) ? "FM" : synth_type_is_input(c->rack->cfg.type) ? "IN" : "STR");
    else if (nd->kind == NODE_OP && node == NAV_OP0 + STR_BOX_LP && is_str(c->rack)) snprintf(out, (size_t)n, "LP");
    else if (nd->kind == NODE_OP && node == NAV_OP0 + STR_BOX_ENV && is_str(c->rack)) snprintf(out, (size_t)n, "ENV");
    else if (nd->kind == NODE_OP) snprintf(out, (size_t)n, is_str(c->rack) ? "V%d" : "OP%d", node - NAV_OP0 + 1);
    else if (nd->kind == NODE_PLUS) snprintf(out, (size_t)n, "+");
    else if (nd->kind == NODE_MODULE) rack_slot_name(c->rack, nd->slot, out, n);
    else out[0] = 0;
}

// A node's label on the map: a module's number and code together, "12OC" (the user, 2026-12-05: the same text at every size, no space);
// the OUT, the voice's type, an operator.
static uint8_t g_node_w[NAV_NODES];      // a narrower box's width, 0: the zoom's (node_widths)
static void map_label(const ui_ctx_t *c, int node, char *out, int n) {
    const nav_node_t *nd = &graph(c)->node[node];
    if (nd->kind == NODE_MODULE) snprintf(out, (size_t)n, "%d%s", c->rack->slot[nd->slot].id, rack_type_code((module_type_t)c->rack->slot[nd->slot].type));
    else if (nd->kind == NODE_OP && g_node_w[node]) snprintf(out, (size_t)n, "%d", node - NAV_OP0 + 1);   // (a narrow box: the number alone)
    else node_label(c, node, out, n);
}

ui_colour_t scr_str_family(const synth_params_t *p, int node) {
    const str_params_t *s = &p->str;
    if (node == NAV_OP0 + STR_BOX_LP) return s->lp_on ? UC_SHP : UC_DIM;
    if (node == NAV_OP0 + STR_BOX_ENV) return UC_MOD;
    if (node < NAV_OP0) return UC_SRC;
    return node - NAV_OP0 >= str_voices(s) || s->mute >> (node - NAV_OP0) & 1 ? UC_DIM : UC_SRC;
}

static ui_colour_t node_family(const ui_ctx_t *c, int node) {
    const nav_node_t *nd = &graph(c)->node[node];
    if (nd->kind == NODE_OUT) return UC_OUT;
    if (nd->kind == NODE_VOICE) return UC_SRC;
    if (nd->kind == NODE_PLUS) return UC_DIM;
    if (nd->kind == NODE_OP && is_str(c->rack)) return scr_str_family(c->params, node);
    if (nd->kind == NODE_OP) {                                  // heard, only modulating, muted
        const dx7_patch_t *p = &c->rack->cfg.fm;
        const int k = node - NAV_OP0;
        return p->mute >> k & 1 ? UC_DIM : dx7_is_carrier(p, k) ? UC_SRC : UC_SHP;
    }
    return ui_family((module_type_t)c->rack->slot[nd->slot].type);
}

// The value a tile shows as its bar: the level of an oscillator, the cutoff of a filter ..., else the module's first continuous one
// (main_index: its index, -1 for none).
static int main_index(const rack_slot_t *s) {
    int i = -1;
    switch (s->type) {
        case MOD_OSC: i = MP_OC_LEVEL; break;
        case MOD_FILTER: i = MP_FL_CUT; break;
        case MOD_SAT: i = MP_SA_DRIVE; break;
        case MOD_LFO: i = MP_LF_RATE; break;
        default:
            for (int k = 0; k < rack_mparam_count((module_type_t)s->type); k++) if (rack_mparam_is_continuous((module_type_t)s->type, k)) { i = k; break; }
            break;
    }
    return i >= 0 && rack_mparam_is_continuous((module_type_t)s->type, i) ? i : -1;
}

// The values a module's wide tile shows, place by place (R1..R3 drive them): the ones chosen on its page (rack_slot_t.shown), then in the
// free places the main value and the other continuous ones in order, each once. -1: a place with nothing.
int synth_ui_map_shown(const rack_t *rack, int slot, int out[RACK_SHOWN]) {
    for (int k = 0; k < RACK_SHOWN; k++) out[k] = -1;
    if (slot < 0 || slot >= rack->count) return 0;
    const rack_slot_t *s = &rack->slot[slot];
    const module_type_t t = (module_type_t)s->type;
    const int count = rack_mparam_count(t);
    bool used[MOD_PARAM_MAX] = {false};
    for (int k = 0; k < RACK_SHOWN; k++) {
        const int p = s->shown[k] - 1;
        if (p >= 0 && p < count && !used[p] && rack_mparam_is_continuous(t, p)) { out[k] = p; used[p] = true; }
    }
    const int first = main_index(s);
    int next = 0;
    for (int i = -1; i < count; i++) {
        const int p = i < 0 ? first : i;
        if (p < 0 || used[p] || !rack_mparam_is_continuous(t, p)) continue;
        while (next < RACK_SHOWN && out[next] >= 0) next++;
        if (next >= RACK_SHOWN) break;
        out[next] = p;
        used[p] = true;
    }
    int n = 0;
    for (int k = 0; k < RACK_SHOWN; k++) if (out[k] >= 0) n = k + 1;
    return n;
}

static bool voice_on_map(const rack_t *rack) {                                      // (nav_build draws the voice for FM / Strings / Input)
    return synth_type_has_voice(rack->cfg.type) && !rack->fx;
}

uint8_t synth_ui_own_key(int node) { return (uint8_t)(node >= NAV_OP0 ? SYNTH_UI_FOCUS_OP0 + (node - NAV_OP0) : SYNTH_UI_FOCUS_VOICE); }

bool synth_ui_node_has_page(const rack_t *rack, int node) {
    return (node >= 0 && node < rack->count) || (node == NAV_VOICE && voice_on_map(rack)) || (node >= NAV_OP0 && node < NAV_OP0 + NAV_OPS && has_ops(rack));
}

// The voice's values on its wide tile, R1..R3's (fixed: the rest is on its page). FM: Bright, Time and Fb, an operator's Lvl, Ratio and decay.
// Strings: the oscillators' Det, Mix and Lvl, a voice's Pit, Det and Lvl, the lowpass's Cut, Env and Key, the envelope's Atk, Sus and Rel.
// Input: Lvl and Gain (the jack, the channel and Rec are choices: its page).
bool synth_ui_node_r_target(const rack_t *rack, int node, int k, macro_t *t) {
    if (k < 0 || k >= RACK_SHOWN || !synth_ui_node_has_page(rack, node) || node < RACK_MAX) return false;
    static const uint8_t str[RACK_SHOWN] = {P_STR_DETUNE, P_STR_MIX, P_STR_LEVEL}, lp[RACK_SHOWN] = {P_STR_LPCUT, P_STR_LPENV, P_STR_LPKEY},
                         env[RACK_SHOWN] = {P_AMP_A, P_AMP_S, P_AMP_R}, vox[RACK_SHOWN] = {STV_PIT, STV_DET, STV_LVL};
    static const uint8_t fm[RACK_SHOWN] = {DXG_BRIGHT, DXG_TIME, DXG_FB}, op[RACK_SHOWN] = {DXV_LEVEL, DXV_COARSE, DXV_EG_T2}, in[RACK_SHOWN] = {P_IN_LEVEL, P_IN_GAIN, 0};
    const int v = str_voice(rack, node);
    if (v >= 0) *t = (macro_t){MACRO_GLOBAL, 0, (uint16_t)str_voice_param(v, (str_vox_t)vox[k])};
    else if (node >= NAV_OP0 && is_str(rack)) *t = (macro_t){MACRO_GLOBAL, 0, node == NAV_OP0 + STR_BOX_LP ? lp[k] : env[k]};
    else if (node >= NAV_OP0) *t = (macro_t){MACRO_FM, (uint8_t)(node - NAV_OP0), op[k]};
    else if (synth_type_is_strings(rack->cfg.type)) *t = (macro_t){MACRO_GLOBAL, 0, str[k]};
    else if (synth_type_is_input(rack->cfg.type)) { if (k >= 2) return false; *t = (macro_t){MACRO_GLOBAL, 0, in[k]}; }
    else *t = (macro_t){MACRO_FM, DX7_GLOBAL_OP, fm[k]};
    return true;
}

// The focus: the module the map's cursor is on (any zoom, no action under way), or the module whose node page is open. It stays when the
// map is left, for R1..R3 on every other screen.
int synth_ui_focus_slot(synth_ui_t *ui, const rack_t *rack) {
    int s = RACK_NONE;
    if (ui->in_rack && on_map_tab(ui) && !ui->rack_menu) {
        if (ui->map_at) s = ui->map_at - 1;
        else if (ui->map_act == MAP_ACT_NONE) s = ui->row - 1;
    }
    if (s >= 0 && s < rack->count) ui->focus_id = rack->slot[s].id;
    else if (s >= RACK_MAX && synth_ui_node_has_page(rack, s)) ui->focus_id = synth_ui_own_key(s);
    return ui->focus_id && ui->focus_id < SYNTH_UI_FOCUS_OP0 ? rack_find(rack, ui->focus_id) : RACK_NONE;
}

int synth_ui_focus_target(synth_ui_t *ui, const rack_t *rack, int k, macro_t *t) {
    const int slot = synth_ui_focus_slot(ui, rack);
    const int node = ui->focus_id == SYNTH_UI_FOCUS_VOICE ? NAV_VOICE : ui->focus_id >= SYNTH_UI_FOCUS_OP0 ? NAV_OP0 + ui->focus_id - SYNTH_UI_FOCUS_OP0 : -1;
    const int page = synth_ui_node_page_r_target(ui, rack, k, t);                  // its page is open: what the page shows
    if (page >= 0) return page;
    if (node >= 0 && synth_ui_node_has_page(rack, node)) return synth_ui_node_r_target(rack, node, k, t) ? 1 : 0;   // the voice, an operator
    if (slot < 0) return -1;
    int p[RACK_SHOWN];
    synth_ui_map_shown(rack, slot, p);
    if (k < 0 || k >= RACK_SHOWN || p[k] < 0) return 0;
    *t = (macro_t){MACRO_MODULE, rack->slot[slot].id, (uint16_t)p[k]};
    return 1;
}

/* ---------------- drawing ---------------- */

// A node's values on the map (the wide tile's rows, zoom 0's bars): what R1..R3 drive, each in the colour of its knob; their count. kind:
// what the wide tile writes beside the name.
static int node_values(const ui_ctx_t *c, int node, uw_bar_t bar[RACK_SHOWN], char lbl[RACK_SHOWN][8], const char **kind) {
    const nav_node_t *n = &graph(c)->node[node];
    int k = 0;
    *kind = "";
    if (n->kind == NODE_MODULE) {                              // its values (synth_ui_map_shown)
        static const ui_colour_t knob_col[RACK_SHOWN] = {UC_R1, UC_R2, UC_R3};
        const rack_slot_t *s = &c->rack->slot[n->slot];
        const module_type_t t = (module_type_t)s->type;
        *kind = rack_type_name(t);
        int p[RACK_SHOWN];
        k = synth_ui_map_shown(c->rack, n->slot, p);
        for (int i = 0; i < k; i++) {
            snprintf(lbl[i], sizeof lbl[i], "%s", p[i] >= 0 ? rack_slot_mparam_label(s, p[i]) : "");
            const float v = p[i] < 0 ? -1.0f : p[i] == rack_depth_index(t) ? rack_depth_norm(c->rack, n->slot) : rack_mparam_norm(s, p[i]);
            float knob = -1.0f;                                  // the focused module: R1..R3 drive it; not caught yet, a tick
            if (p[i] >= 0 && s->id == c->ui->focus_id && synth_ui_r_knob_caught(c->ui, c->rack, i, &knob)) knob = -1.0f;
            bar[i] = (uw_bar_t){lbl[i], v, knob_col[i], knob};
        }
    } else if (str_free(c, node)) {                            // (a voice the key does not play)
    } else if (has_page(n)) {                                  // the voice's: what R1..R3 drive
        static const ui_colour_t knob_col[RACK_SHOWN] = {UC_R1, UC_R2, UC_R3};
        const bool on = c->ui->focus_id == synth_ui_own_key(node), fm = is_fm(c->rack), all = has_ops(c->rack);   // (FM's, Strings': always in colour, as a module's)
        static char algo[12];
        if (fm) snprintf(algo, sizeof algo, "algo %d", c->rack->cfg.fm.algorithm);
        const int v = str_voice(c->rack, node);
        *kind = v >= 0 ? (str_of(c)->mute >> v & 1 ? "muted" : "voice") : n->kind == NODE_OP && !fm ? (node == NAV_OP0 + STR_BOX_LP ? "lowpass" : "envelope")
                : n->kind == NODE_OP ? "operator" : fm ? algo : synth_type_is_input(c->rack->cfg.type) ? "input" : "strings";
        macro_t t;
        for (; k < RACK_SHOWN && synth_ui_node_r_target(c->rack, node, k, &t); k++) {
            synth_ui_target_short(c->rack, &t, lbl[k], sizeof lbl[k]);
            if (t.kind == MACRO_FM && n->kind == NODE_OP && t.prm == DXV_COARSE) snprintf(lbl[k], sizeof lbl[k], "Rat");   // (the tile's column)
            if (v >= 0) lbl[k][3] = 0;                             // ("Pit2": the tile says which voice)
            float knob = -1.0f;                                  // focused: R1..R3 drive them; not caught yet, a tick
            if (on && synth_ui_r_knob_caught(c->ui, c->rack, k, &knob)) knob = -1.0f;
            bar[k] = (uw_bar_t){lbl[k], synth_ui_target_peek(c->params, c->seq, c->rack, &t), on || all ? knob_col[k] : UC_BG, knob};
        }
    } else if (n->kind == NODE_OUT) *kind = "the output";
    return k;
}

static gui_rect_t g_view;                // the map's part of the screen (layout -> tile_draw: a node cut at its edges)

// Zoom 0: a node's box as wide as its values need (1 or 2: the strip for those alone; the user, 2026-12-06), about the middle of its
// place; 0 if it keeps the full width (3 values, none, other zooms). Set by layout for the frame (tile_at, the cables, the drawing).
static void node_widths(const ui_ctx_t *c) {
    for (int i = 0; i < NAV_NODES; i++) {
        g_node_w[i] = 0;
        if (i == NAV_VOICE && g_zoom > 0 && is_str(c->rack)) { g_node_w[i] = STR_BOX_W; continue; }
        if (i >= NAV_OP0 && (g_zoom <= 0 || is_str(c->rack)) && graph(c)->node[i].kind == NODE_OP) {     // an operator: its row's width
            const int w = ops_at(c->rack, g_level, &g_m)->wide[i - NAV_OP0];
            if (w != g_m.tile_w) g_node_w[i] = (uint8_t)w;
            continue;
        }
        if (g_zoom != 0 || graph(c)->node[i].kind == NODE_NONE) continue;
        uw_bar_t bar[RACK_SHOWN];
        char lbl[RACK_SHOWN][8];
        const char *kind;
        const int n = node_values(c, i, bar, lbl, &kind);
        if (n >= 1 && n < RACK_SHOWN) g_node_w[i] = (uint8_t)(g_m.tile_w - (UW_NODE_BARS_W - uw_node_bars_w(n)));
    }
}

// Zoom 1, Strings: a box of the voice as the plugin writes it (the user, 2026-12-17): its name, then what it is set to. A voice: its Pit
// and Lvl ("mute" when muted); STR: the wave; ENV: the attack; LP: the cutoff, or "off".
static void str_tile(u8g2_t *g, const ui_ctx_t *c, gui_rect_t r, int node) {
    const str_params_t *s = str_of(c);
    const int v = str_voice(c->rack, node);
    char name[16] = "STR", a[12], b[12];
    const char *second = NULL;
    if (v >= 0) {
        snprintf(name, sizeof name, "V%d", v + 1);
        snprintf(a, sizeof a, "%+.0f", (double)s->cp_pit[v]);
        param_format(c->params, str_voice_param(v, STV_LVL), b, sizeof b);
        if (s->mute >> v & 1) snprintf(b, sizeof b, "mute");
        second = b;
    } else if (node == NAV_VOICE) param_format(c->params, P_STR_WAVE, a, sizeof a);
    else if (node == NAV_OP0 + STR_BOX_LP) {
        snprintf(name, sizeof name, "LP");
        if (!s->lp_on) snprintf(a, sizeof a, "off");
        else if (s->lp_cut < 1000.0f) snprintf(a, sizeof a, "%.0f", (double)s->lp_cut);
        else snprintf(a, sizeof a, "%.1fk", (double)s->lp_cut / 1000.0);
    } else {
        snprintf(name, sizeof name, "ENV");
        param_format(c->params, P_AMP_A, a, sizeof a);
    }
    uw_tile_lines(g, r, name, a, second, node_family(c, node));
}

static void tile_draw(u8g2_t *g, const gui_style_t *st, const ui_ctx_t *c, gui_rect_t r, bool focused, bool latched) {
    (void)st; (void)latched;
    if (r.w <= 0 || r.h <= 0) return;                           // not in the part of the map on show
    const nav_node_t *n = &graph(c)->node[c->arg];
    char name[8];
    const bool selected = focused || (c->ui->rack_menu && c->ui->map_menu == c->arg + 1);     // (the node the menu is open on)
    u8g2_SetClipWindow(g, g_view.x, g_view.y, g_view.x + g_view.w, g_view.y + g_view.h);   // (a node at the view's edge: cut there)
    if (str_free(c, c->arg)) {                                  // a voice the key does not play: its place, dotted
        char add[16] = "+";
        if (g_zoom > 0) snprintf(add, sizeof add, "V%d+", str_voice(c->rack, c->arg) + 1);
        uw_node_free(g, r, add, selected);
        u8g2_SetMaxClipWindow(g);
        return;
    }
    if (g_zoom > 0 && is_str(c->rack) && c->arg >= NAV_VOICE && has_page(n)) {
        str_tile(g, c, r, c->arg);
        u8g2_SetMaxClipWindow(g);
        return;
    }
    uw_bar_t bar[RACK_SHOWN];
    char lbl[RACK_SHOWN][8];
    const char *kind = "";
    const int k = g_zoom >= 0 ? node_values(c, c->arg, bar, lbl, &kind) : 0;
    if (n->kind == NODE_OUT && synth_ui_out_page(c->ui, c->rack)) {   // the backtrack's reel, behind the box
        const backtrack_t *t = c->ui->track;
        const int rad = reel_r(g_zoom + 1);
        uw_reel(g, r.x + r.w + rad, r.y + r.h / 2, rad, !t->file[0] ? UW_REEL_EMPTY : t->off ? UW_REEL_OFF : UW_REEL_ON, UC_OUT, 0);
    }
    if (g_zoom <= 0) {                                         // a box: its colour and its label; zoom 0, its values as bars
        map_label(c, c->arg, name, sizeof name);
        uw_node(g, r, name, node_family(c, c->arg), selected, false, bar, k);
        u8g2_SetMaxClipWindow(g);
        return;
    }
    node_label(c, c->arg, name, sizeof name);
    if (n->kind == NODE_MODULE) snprintf(name, sizeof name, "%d", c->rack->slot[n->slot].id);   // (the number alone, the type beside it in grey)
    uw_tile_wide(g, r, name, kind, node_family(c, c->arg), bar, k, selected, n->kind == NODE_MODULE && n->col >= 2);
    u8g2_SetMaxClipWindow(g);
}

// A node's box on the screen, whether or not it is in view (the cables are drawn from it; the clip window keeps them on the map). Zoom 1:
// the OUT, which has no values, is one line high (in the middle of its place).
#define WIDE_LINE_H 12
static gui_rect_t tile_at(const nav_graph_t *gr, int i) {
    const int h = g_zoom > 0 && gr->node[i].kind == NODE_OUT ? WIDE_LINE_H : g_m.tile_h;
    const int w = i >= 0 && i < NAV_NODES && g_node_w[i] ? g_node_w[i] : g_m.tile_w;   // (zoom 0: a narrower box, about its place's middle)
    return gui_rect(g_map_x + gr->node[i].x - g_scroll_x + (g_m.tile_w - w) / 2, g_map_y + gr->node[i].y - g_scroll + (g_m.tile_h - h) / 2, w, h);
}

// A cable as an S curve, where nav_force puts its ends (core/nav_force.h): audio out of its source's bottom into its target's top, the
// ports of one box side by side in the order of the other ends from left to right; a modulation out of its source's side that faces its
// target into the target's facing side, the ports of one side stacked in the order of the sources from top to bottom. The handles square
// to the boxes, so it leaves and arrives straight. e: the cable's edge, -1 for one still being chosen (alone on its ports).
static int mid_x(const nav_graph_t *gr, int i) { const gui_rect_t r = tile_at(gr, i); return r.x + r.w / 2; }
static int mid_y(const nav_graph_t *gr, int i) { const gui_rect_t r = tile_at(gr, i); return r.y + r.h / 2; }
static bool drawn(const nav_graph_t *gr, const nav_edge_t *ed) { return nav_edge_shown(gr, ed); }
static bool ranks_before(int u, int i, int v, int j) { return u < v || (u == v && i < j); }
// A straight piece of a cable, and a modulation into an operator with others of its row in the way: over them, between two rows, then
// down into its top (a: the modulator's side, b: the operator's box, n: how many come that way before it).
static void cable_piece(u8g2_t *g, int x0, int y0, int x1, int y1, uw_cable_t kind, bool bright) {
    const int x[4] = {x0, x0 + (x1 - x0) / 3, x1 - (x1 - x0) / 3, x1}, y[4] = {y0, y0 + (y1 - y0) / 3, y1 - (y1 - y0) / 3, y1};
    uw_curve(g, x, y, kind, bright);
}
static bool op_lane(u8g2_t *g, const nav_graph_t *gr, int to, gui_rect_t b, int x0, int y0, int s, int n, uw_cable_t kind, bool bright) {
    int edge = s > 0 ? b.x : b.x + b.w;                          // the row's end on the modulator's side
    for (int k = NAV_OP0; k < NAV_OP0 + NAV_OPS; k++) {
        const gui_rect_t t = tile_at(gr, k);
        if (k == to || gr->node[k].kind != NODE_OP || t.y != tile_at(gr, to).y) continue;
        if (s > 0 && t.x < edge) edge = t.x;
        if (s < 0 && t.x + t.w > edge) edge = t.x + t.w;
    }
    if (edge == (s > 0 ? b.x : b.x + b.w) || (edge - x0) * s < 0) return false;
    const int lane = b.y - 3 - n % 2 * 2, tx = s > 0 ? b.x + b.w / 4 + n * 3 : b.x + b.w * 3 / 4 - n * 3;
    const int l = (edge - x0) * s / 2 < 4 ? 4 : (edge - x0) * s / 2;
    const int x[4] = {x0, x0 + s * l, edge - s * l, edge}, y[4] = {y0, y0, lane, lane};
    uw_curve(g, x, y, kind, bright);
    cable_piece(g, edge, lane, tx, lane, kind, bright);
    cable_piece(g, tx, lane, tx, b.y - 1, kind, bright);
    return true;
}
static void cable_draw(u8g2_t *g, const nav_graph_t *gr, int e, int from, int to, bool mod, uw_cable_t kind, bool bright) {
    const int f = g_zoom > 0 && ui_colour(g) ? 1 : 0;          // (zoom 1 in colour: the tiles' frames, 1 px out: the cable meets them)
    const gui_rect_t a = gui_rect(tile_at(gr, from).x - f, tile_at(gr, from).y - f, tile_at(gr, from).w + 2 * f, tile_at(gr, from).h + 2 * f);
    const gui_rect_t b = gui_rect(tile_at(gr, to).x - f, tile_at(gr, to).y - f, tile_at(gr, to).w + 2 * f, tile_at(gr, to).h + 2 * f);
    int x[4], y[4];
    if (!mod) {
        int jo = 0, ko = 1, ji = 0, ki = 1;
        if (e >= 0) {
            ko = ki = 0;
            for (int t = 0; t < gr->n_edges; t++) {
                const nav_edge_t *q = &gr->edge[t];
                if (q->kind == EDGE_MOD || q->from == q->to || !drawn(gr, q)) continue;
                if (q->from == from) { ko++; jo += ranks_before(mid_x(gr, q->to), t, mid_x(gr, to), e); }
                if (q->to == to) { ki++; ji += ranks_before(mid_x(gr, q->from), t, mid_x(gr, from), e); }
            }
        }
        x[0] = a.x + a.w * (jo + 1) / (ko + 1); y[0] = a.y + a.h;
        x[3] = b.x + b.w * (ji + 1) / (ki + 1); y[3] = b.y - 1;
        int l = (y[3] - y[0] < 0 ? y[0] - y[3] : y[3] - y[0]) / 2;
        l = l < 4 ? 4 : l;
        x[1] = x[0]; y[1] = y[0] + l; x[2] = x[3]; y[2] = y[3] - l;
    } else {
        const int s = mid_x(gr, from) <= mid_x(gr, to) ? 1 : -1;   // 1: the source on the target's left
        int j = 0, k = 1;
        if (e >= 0) {
            k = 0;
            for (int t = 0; t < gr->n_edges; t++) {
                const nav_edge_t *q = &gr->edge[t];
                if (q->kind != EDGE_MOD || q->to != to || !drawn(gr, q) || (mid_x(gr, q->from) <= mid_x(gr, to) ? 1 : -1) != s) continue;
                k++; j += ranks_before(mid_y(gr, q->from), t, mid_y(gr, from), e);
            }
        }
        x[0] = s > 0 ? a.x + a.w : a.x - 1; y[0] = a.y + a.h / 2;
        if (to >= NAV_OP0 && op_lane(g, gr, to, b, x[0], y[0], s, j, kind, bright)) return;
        x[3] = s > 0 ? b.x - 1 : b.x + b.w; y[3] = b.y + b.h * (j + 1) / (k + 1);
        int l = (x[3] - x[0]) * s / 2;
        l = l < 4 ? 4 : l;
        x[1] = x[0] + s * l; y[1] = y[0]; x[2] = x[3] - s * l; y[2] = y[3];
    }
    uw_curve(g, x, y, kind, bright);
}

// An operator that modulates itself: a line out of its bottom, round its left side, into its top.
static void feedback_draw(u8g2_t *g, gui_rect_t r, bool bright) {
    const int f = g_zoom > 0 && ui_colour(g) ? 1 : 0, in = r.w / 4, out = g_zoom < 0 ? 3 : 4, d = 3;
    const int x0 = r.x - f - out, x1 = r.x + in, y0 = r.y - f - d, y1 = r.y + r.h + f + d - 1;
    ui_ink(g, bright ? UC_MOD : UC_MOD_DIM);
    const int x[6] = {x1, x1, x0, x0, x1, x1}, y[6] = {r.y, y0, y0, y1, y1, r.y + r.h - 1};
    for (int i = 0; i < 5; i++) {
        int ax = x[i], ay = y[i], bx = x[i + 1], by = y[i + 1];
        if (gui_clip_line_to(g, &ax, &ay, &bx, &by)) u8g2_DrawLine(g, (u8g2_uint_t)ax, (u8g2_uint_t)ay, (u8g2_uint_t)bx, (u8g2_uint_t)by);   // (no wrap-around)
    }
    ui_ink(g, UC_TEXT);
}

// The selected node: the cursor's, or the one the menu is open on; -1 for none (the cog).
static int selected_node(const ui_ctx_t *c, const nav_graph_t *gr) {
    const int n = c->ui->rack_menu ? c->ui->map_menu - 1 : c->ui->row - 1;
    return n >= 0 && n < NAV_NODES && gr->node[n].kind != NODE_NONE ? n : -1;
}

// The cables, cut at the map's part of the screen: the modulation over the audio. which: 0 all but the selected node's (dim; all, in full,
// when none is selected), 1 only the selected node's (bright), 2 all.
static void cables_draw(u8g2_t *g, const ui_ctx_t *c, const nav_graph_t *gr, int which) {
    const int put = placing(c->ui) ? c->ui->row - 1 : -1, sel = selected_node(c, gr);   // (a module being placed: its cables dotted)
    u8g2_SetClipWindow(g, g_view.x, g_view.y, g_view.x + g_view.w, g_view.y + g_view.h);
    for (int pass = 0; pass < 2; pass++)
        for (int e = 0; e < gr->n_edges; e++) {
            const nav_edge_t *ed = &gr->edge[e];
            if ((ed->kind == EDGE_MOD) != (pass == 1) || !drawn(gr, ed)) continue;
            const bool mine = sel >= 0 && (ed->from == sel || ed->to == sel || (sel == NAV_VOICE && ed->from >= NAV_OP0 && is_fm(c->rack)));   // (the FM box: all its operators')
            if ((which == 0 && mine) || (which == 1 && !mine)) continue;
            if (ed->from == ed->to) { feedback_draw(g, tile_at(gr, ed->from), mine || sel < 0); continue; }
            const uw_cable_t kind = ed->kind == EDGE_MOD ? UW_CABLE_MOD : ed->from == put || ed->to == put ? UW_CABLE_GATE : UW_CABLE_AUDIO;
            cable_draw(g, gr, e, ed->from, ed->to, ed->kind == EDGE_MOD, kind, mine || sel < 0);
        }
    const int src = c->ui->map_src - 1, to = c->ui->row - 1;    // a Connect choosing: the cable to be, from its source to the cursor
    if (which != 0 && picking(c->ui) && src >= 0 && src < NAV_NODES && to >= 0 && to < NAV_NODES && to != src &&
        gr->node[src].kind != NODE_NONE && gr->node[to].kind != NODE_NONE)
        cable_draw(g, gr, -1, src, to, c->ui->map_act != MAP_ACT_PICK_AUDIO, UW_CABLE_GATE, true);
    u8g2_SetMaxClipWindow(g);
}

// Under the nodes: every cable but the selected node's (strip_draw puts those over the nodes); with the menu open, all of them (the
// menu's box goes over).
static void draw_extra(u8g2_t *g, const gui_style_t *st, const ui_ctx_t *c, gui_rect_t area, const gui_rect_t *rect) {
    (void)st; (void)rect;
    cables_draw(g, c, graph(c), c->ui->rack_menu ? 2 : 0);
    if (is_fm(c->rack) && g_zoom <= 0) {                                           // the algorithm, beside the FM box
        const gui_rect_t r = tile_at(graph(c), NAV_VOICE);
        char t[12];
        snprintf(t, sizeof t, "algo %d", c->rack->cfg.fm.algorithm);
        u8g2_SetClipWindow(g, g_view.x, g_view.y, g_view.x + g_view.w, g_view.y + g_view.h);
        uw_text(g, r.x + r.w + 5, r.y + (r.h + u8g2_GetAscent(g)) / 2, t, UC_DIM);
        u8g2_SetMaxClipWindow(g);
    }
    u8g2_SetClipWindow(g, area.x, area.y, area.x + area.w, area.y + area.h);
}

/* ---------------- the strip: what the selected node is and where its ports go ---------------- */

// The node's ports: audio in, audio out, and its first modulation input ("Cut<-LF1"); "" when it has none.
static void ports(const ui_ctx_t *c, int node, char *in, char *out, char *mod, int n) {
    const nav_graph_t *gr = graph(c);
    const rack_t *r = c->rack;
    snprintf(in, (size_t)n, "--"); snprintf(out, (size_t)n, "--"); mod[0] = 0;
    const nav_node_t *nd = &gr->node[node];
    if (nd->kind != NODE_MODULE) return;
    // its first audio cable in and out (ADR-054: the audio is the cables), "+" when it has more
    const uint8_t me = r->slot[nd->slot].id;
    int n_in = 0, n_out = 0;
    for (int k = 0; k < r->n_cables; k++) {
        const rack_cable_t *cb = &r->cable[k];
        if (cb->kind != CABLE_AUDIO || (cb->to != me && cb->from != me)) continue;
        const bool into = cb->to == me;
        char *dst = into ? in : out;
        const int e = rack_find_end(r, into ? cb->from : cb->to);
        if ((into ? n_in++ : n_out++) == 1) { const size_t l = strlen(dst); if ((int)l + 1 < n) { dst[l] = '+'; dst[l + 1] = 0; } continue; }
        if ((into ? n_in : n_out) > 1) continue;
        if (e == RACK_OUT) snprintf(dst, (size_t)n, "OUT");
        else if (e == RACK_VOICE) node_label(c, NAV_VOICE, dst, n);
        else if (e != RACK_NONE) rack_slot_name(r, e, dst, n);
    }
    // The first modulation into it, in the graph's order (nav_graph.c: the slots' first targets and sequencer lanes, then the cables), with
    // the parameter of that modulation: a cable's own, not its source's first target's (that one indexed another module's parameters: a NULL
    // name past this type's count crashed the snprintf, 2026-11-19).
    const uint8_t id = r->slot[nd->slot].id;
    const module_type_t t = (module_type_t)r->slot[nd->slot].type;
    char who[8];
    for (int j = 0; j < r->count && j < RACK_MAX && !mod[0]; j++) {
        const rack_slot_t *m = &r->slot[j];
        bool hit = false;
        if (m->type == MOD_MSEQ) {
            const ms_pattern_t *p = rack_ms_const(r, j);
            for (int l = 0; p && l < MS_LANES; l++) hit = hit || p->lane[l].tgt_id == id;
        } else hit = rack_can_target((module_type_t)m->type) && m->tgt_id == id;
        if (!hit) continue;
        rack_slot_name(r, j, who, sizeof who);
        snprintf(mod, (size_t)n, "%s<-%s", m->type == MOD_MSEQ ? "MS" : rack_param_name(t, m->tgt_param), who);
    }
    for (int k = 0; k < r->n_cables && !mod[0]; k++) {
        const int from = r->cable[k].kind == CABLE_MOD && r->cable[k].to == id ? rack_find(r, r->cable[k].from) : RACK_NONE;
        if (from == RACK_NONE || from >= RACK_MAX) continue;
        rack_slot_name(r, from, who, sizeof who);
        snprintf(mod, (size_t)n, "%s<-%s", rack_param_name(t, r->cable[k].param), who);
    }
}

// The tall strip (128 x 160; the user, 2026-11-18): only the node's cables, its audio on the first line, its modulation on the second (in the
// modulation's colour): "<1 OC <3 OC >5 DL", "<4 LF Cut >2 FL Res". As many as the line holds, then "...".
// Each cable a chip (the user, 2026-11-18): its label on a contrasting fill (audio: the dim grey; modulation: the amber's dim), a drawn arrow
// before it (left: in, right: out). One colour: a frame around it.
#define CABLES_MAX 16
#define CHIP_PAD   9                     // where the text starts: the frame, 1 px, the arrow (5), 2 px; after it 1 px and the frame
#define CHIP_GAP   2
typedef char cable_item_t[16];           // its direction ('<' in, '>' out), then its label
static int chip_w(u8g2_t *g, const char *item) { return CHIP_PAD + 2 + u8g2_GetStrWidth(g, item + 1); }

static void cable_chip(u8g2_t *g, int x, int base, const char *item, ui_colour_t col) {
    const int asc = u8g2_GetAscent(g), y = base - asc - 1, w = chip_w(g, item), h = asc + 3, my = base - 3;
    if (ui_colour(g)) {
        ui_ink(g, col == UC_MOD ? UC_MOD_DIM : UC_DIM);
        u8g2_DrawRBox(g, x, y, w, h, 1);
    } else u8g2_DrawRFrame(g, x, y, w, h, 1);
    ui_ink(g, col);
    if (item[0] == '<') { gui_draw_arrow(g, x + 2, my, 'l', 3); u8g2_DrawHLine(g, x + 4, my, 3); }    // (head 3 px, shaft to 5 px)
    else                { gui_draw_arrow(g, x + 6, my, 'r', 3); u8g2_DrawHLine(g, x + 2, my, 3); }
    ui_ink(g, UC_TEXT);
    uw_text(g, x + CHIP_PAD, base, item + 1, col);
}

static void cable_line(u8g2_t *g, int x, int base, int max_w, cable_item_t *it, int n, const char *none, ui_colour_t col) {
    if (!n) { uw_text(g, x, base, none, UC_DIM); return; }
    const int dots = u8g2_GetStrWidth(g, "...");
    int at = x;
    for (int i = 0; i < n; i++) {
        const int w = chip_w(g, it[i]);
        if (at + w - x > max_w - (i == n - 1 ? 0 : CHIP_GAP + dots)) { uw_text(g, at, base, "...", col); return; }
        cable_chip(g, at, base, it[i], col);
        at += w + CHIP_GAP;
    }
}

// (a modulation: `slot` the other end, to (param_of) parameter `param` of target `to`; audio: param -1)
static void add_item(cable_item_t *it, int *n, char dir, const rack_t *r, int slot, const char *other, int to, int param) {
    if (*n >= CABLES_MAX) return;
    char name[8];
    if (other) snprintf(name, sizeof name, "%s", other); else rack_slot_name(r, slot, name, sizeof name);
    if (param >= 0) snprintf(it[*n], sizeof it[*n], "%c%s %s", dir, name, rack_target_param(r, to, param));
    else snprintf(it[*n], sizeof it[*n], "%c%s", dir, name);
    (*n)++;
}

static void cables_of(const ui_ctx_t *c, int node, cable_item_t *au, int *na, cable_item_t *md, int *nm) {
    const nav_graph_t *gr = graph(c);
    const rack_t *r = c->rack;
    rack_mod_t mods[RACK_MODS_MAX];
    const int n_mods = rack_mods(r, mods, RACK_MODS_MAX);
    *na = *nm = 0;
    const nav_node_t *nd = &gr->node[node];
    if (nd->kind != NODE_MODULE) {                                                 // the OUT, the voice: their audio edges
        for (int k = 0; k < n_mods; k++)                                          // (the voice's box, an operator, the lowpass: what modulates it)
            if (mods[k].to == RACK_VOICE && has_ops(r) && (nd->kind == NODE_OP ? node - NAV_OP0 : -1) == rack_voice_box(r, mods[k].param) && nd->kind != NODE_OUT)
                add_item(md, nm, '<', r, mods[k].from, NULL, RACK_VOICE, mods[k].param);
        for (int e = 0; e < gr->n_edges; e++) {
            const nav_edge_t *ed = &gr->edge[e];
            if (ed->kind != EDGE_AUDIO || (ed->to != node && ed->from != node)) continue;
            if (nd->kind != NODE_OP && (ed->from >= NAV_OP0 || ed->to >= NAV_OP0)) continue;   // (the voice as one: "<FM")
            const int o = ed->to == node ? ed->from : ed->to;
            char other[8];
            if (o >= RACK_MAX) node_label(c, o, other, sizeof other);
            add_item(au, na, ed->to == node ? '<' : '>', r, o < RACK_MAX ? o : 0, o >= RACK_MAX ? other : NULL, 0, -1);
        }
        return;
    }
    const int slot = nd->slot;
    const uint8_t id = r->slot[slot].id;
    // audio in and out: the cables (ADR-054), the voice and the OUT by name; a follower: what it listens to
    for (int k = 0; k < r->n_cables; k++) {
        const rack_cable_t *cb = &r->cable[k];
        if (cb->kind != CABLE_AUDIO || (cb->to != id && cb->from != id)) continue;
        const bool into = cb->to == id;
        const int e = rack_find_end(r, into ? cb->from : cb->to);
        char other[8];
        if (e == RACK_OUT || e == RACK_VOICE) node_label(c, e == RACK_OUT ? NAV_OUT : NAV_VOICE, other, sizeof other);
        if (e != RACK_NONE) add_item(au, na, into ? '<' : '>', r, e >= 0 ? e : 0, e >= 0 ? NULL : other, 0, -1);
    }
    for (int k = 0; k < n_mods; k++)                                               // modulation in: first targets, a sequencer's lanes, the cables
        if (mods[k].to == slot && mods[k].from != slot) add_item(md, nm, '<', r, mods[k].from, NULL, slot, mods[k].param);
    for (int k = 0; k < n_mods; k++) {                                             // out: its first target, its cables
        if (mods[k].from != slot || mods[k].lane >= 0) continue;
        char other[8];
        rack_target_name(r, mods[k].to, mods[k].param, other, sizeof other);
        add_item(md, nm, '>', r, mods[k].to >= 0 ? mods[k].to : 0, other, mods[k].to, mods[k].param);
    }
}

// The strip's line for FM's nodes: the patch's name, an operator's level and ratio. False: another node.
static bool fm_line(const rack_t *r, int node, char *out, int n) {
    if (!is_fm(r) || (node != NAV_VOICE && node < NAV_OP0)) return false;
    const dx7_patch_t *p = &r->cfg.fm;
    if (node == NAV_VOICE) { snprintf(out, (size_t)n, "%s", p->name); return true; }
    const int k = node - NAV_OP0;
    char ratio[12];
    if (p->op[k].fixed_hz > 0) dx7_value_format(p, k, DXV_FIXED, ratio, sizeof ratio);
    else snprintf(ratio, sizeof ratio, "x%.2f", (double)dx7_ratio(&p->op[k]));
    if (p->mute >> k & 1) snprintf(out, (size_t)n, "muted");
    else snprintf(out, (size_t)n, "Lvl %d  %s", p->op[k].level, ratio);
    return true;
}

// Strings' nodes: the strip's two lines, what the box is and its values. False: another node.
static bool str_lines(const ui_ctx_t *c, int node, char *l1, int n1, char *l2, int n2) {
    if (!is_str(c->rack) || node < NAV_VOICE) return false;
    const str_params_t *s = str_of(c);
    const int v = str_voice(c->rack, node), vox = str_voices(s);
    char a[12], b[12], d[12];
    l1[0] = l2[0] = 0;
    if (node == NAV_VOICE) {
        const int keys = synth_config_voices(&c->rack->cfg) / vox;
        param_format(c->params, P_STR_WAVE, a, sizeof a);
        snprintf(l1, (size_t)n1, "STR: %s%s", a, s->mix > 0 ? " x2" : "");
        snprintf(l2, (size_t)n2, "%d a key, %d key%s", vox, keys, keys == 1 ? "" : "s");
    } else if (v >= vox) {
        snprintf(l1, (size_t)n1, "a free voice");
        snprintf(l2, (size_t)n2, "push: add it");
    } else if (v >= 0) {
        param_format(c->params, str_voice_param(v, STV_PAN), a, sizeof a);
        snprintf(l1, (size_t)n1, "Voice %d%s", v + 1, s->mute >> v & 1 ? ": muted" : "");
        snprintf(l2, (size_t)n2, "%+.0fst %+.0fc %s", (double)s->cp_pit[v], (double)s->cp_det[v], a);
    } else if (node == NAV_OP0 + STR_BOX_LP) {
        param_format(c->params, P_STR_LPCUT, a, sizeof a);
        snprintf(l1, (size_t)n1, "LP: %s", s->lp_on ? a : "off");
        snprintf(l2, (size_t)n2, "Env %+g oct", (double)s->lp_env);
    } else {
        param_format(c->params, P_AMP_A, b, sizeof b);
        param_format(c->params, P_AMP_R, d, sizeof d);
        snprintf(l1, (size_t)n1, "ENV: level%s", s->lp_on ? ", LP" : "");
        snprintf(l2, (size_t)n2, "A %s R %s", b, d);
    }
    return true;
}

#define PLACE_HINT "stick: move  push: here"
// The OUT's second line: the backtrack.
static bool track_line(const ui_ctx_t *c, int node, char *out, int n) {
    if (node != NAV_OUT || !synth_ui_out_page(c->ui, c->rack)) return false;
    const backtrack_t *t = c->ui->track;
    snprintf(out, (size_t)n, t->file[0] ? "tape: %.24s%s" : "tape: empty", pad_file_base(t->file), t->off ? " (off)" : "");
    return true;
}

static void strip_draw(u8g2_t *g, const gui_style_t *st, const ui_ctx_t *c, gui_rect_t r, bool focused, bool latched) {
    (void)focused; (void)latched;
    const synth_ui_t *ui = c->ui;
    const int node = ui->rack_menu ? ui->map_menu - 1 : ui->row - 1;
    const nav_graph_t *gr = graph(c);
    const rack_t *rk = c->rack;
    if (!ui->rack_menu) cables_draw(g, c, gr, 1);                                  // (drawn after the nodes: the selected node's cables over them)
    uw_panel(g, r);
    if (ui->map_info_until) {                                                      // a knob just changed a value: its name, its value
        const int asc = u8g2_GetAscent(g), rh = gui_row_h(g, st), base = r.y + 2 + rh + asc;
        u8g2_SetClipWindow(g, r.x, r.y + 1, r.x + r.w, r.y + r.h);
        uw_text(g, r.x + 3, r.y + 2 + asc, ui->map_info[0], UC_DIM);
        uw_text(g, r.x + 3, base, ui->map_info[1], UC_TEXT);
        if (ui->map_info_arrow) {                                                  // the way to turn until the knob catches it
            const int x = r.x + 3 + u8g2_GetStrWidth(g, ui->map_info[1]) + 4;
            ui_ink(g, UC_TEXT);
            if (ui->map_info_arrow > 0) gui_draw_arrow(g, x + 2, base - 3, 'r', 3);
            else gui_draw_arrow(g, x, base - 3, 'l', 3);
        }
        u8g2_SetMaxClipWindow(g);
        goto menu_box;
    }
    if (picking(ui) && ui->map_src) {                                              // a cable choosing its target
        const int asc = u8g2_GetAscent(g), rh = gui_row_h(g, st);
        char src[8], to[8] = "?", l1[40];
        node_label(c, ui->map_src - 1, src, sizeof src);
        if (node >= 0 && node < NAV_NODES && gr->node[node].kind == NODE_MODULE) rack_slot_name(rk, gr->node[node].slot, to, sizeof to);
        else if (node >= 0 && node < NAV_NODES && gr->node[node].kind != NODE_NONE) node_label(c, node, to, sizeof to);
        snprintf(l1, sizeof l1, "%s %s to %s", ui->map_act == MAP_ACT_PICK_AUDIO ? "Audio" : "Mod", src, to);
        uw_text(g, r.x + 3, r.y + 2 + asc, l1, UC_MOD);
        uw_text(g, r.x + 3, r.y + 2 + rh + asc, "push: pick  Back: cancel", UC_DIM);
        return;
    }
    if (node == E_COG && !ui->rack_menu) {
        uw_text(g, r.x + 3, r.y + 2 + u8g2_GetAscent(g), "Sound, presets", UC_TEXT);
        uw_text(g, r.x + 3, r.y + 2 + gui_row_h(g, st) + u8g2_GetAscent(g), "push: open", UC_DIM);
    } else if (node < 0 || node >= NAV_NODES || gr->node[node].kind == NODE_NONE) {
        uw_text(g, r.x + 3, r.y + 2 + u8g2_GetAscent(g), "push: a node's menu", UC_DIM);
    } else {
        const nav_node_t *nd = &gr->node[node];
        const ui_colour_t fam = node_family(c, node);
        const int rh = gui_row_h(g, st), asc = u8g2_GetAscent(g);
        char l1[40], l2[40] = "", in[16], out[16], mod[16];
        if (nd->kind == NODE_OUT) snprintf(l1, sizeof l1, "OUT");
        else if (nd->kind == NODE_OP && !is_str(rk)) snprintf(l1, sizeof l1, "OP%d: %s", node - NAV_OP0 + 1, dx7_is_carrier(&rk->cfg.fm, node - NAV_OP0) ? "heard" : "modulates");
        else if (nd->kind == NODE_VOICE) snprintf(l1, sizeof l1, "%s", synth_type_is_fm(rk->cfg.type) ? "FM: patch, operators" : synth_type_is_input(rk->cfg.type) ? "Input: jack, gain, level" : "");
        else if (nd->kind == NODE_OP) l1[0] = 0;
        else rack_describe(rk, nd->slot, l1, sizeof l1);
        ports(c, node, in, out, mod, sizeof in);
        const bool str = str_lines(c, node, l1, sizeof l1, l2, sizeof l2);
        u8g2_SetClipWindow(g, r.x, r.y + 1, r.x + r.w, r.y + r.h);
        const bool tall = g_m.tall;                                                 // (the tall strip: its cables only)
        if (tall) {
            cable_item_t au[CABLES_MAX], md[CABLES_MAX];
            int na, nm;
            cables_of(c, node, au, &na, md, &nm);
            if (str) uw_text(g, r.x + 3, r.y + 2 + asc, l1, UC_TEXT);
            else cable_line(g, r.x + 3, r.y + 2 + asc, r.w - 6, au, na, "no audio", UC_TEXT);
            if ((str || fm_line(rk, node, l2, sizeof l2) || track_line(c, node, l2, sizeof l2)) && !nm) uw_text(g, r.x + 3, r.y + 3 + rh + asc, l2, UC_DIM);
            else if (placing(ui)) uw_text(g, r.x + 3, r.y + 3 + rh + asc, PLACE_HINT, UC_GATE);
            else cable_line(g, r.x + 3, r.y + 3 + rh + asc, r.w - 6, md, nm, "no modulation", UC_MOD);   // (1 px lower: the chips apart)
            u8g2_SetMaxClipWindow(g);
            goto menu_box;
        }
        if (ui_colour(g)) ui_fill(g, r.x + 3, r.y + 3, 5, 5, fam);
        else u8g2_DrawBox(g, r.x + 3, r.y + 3, 5, 5);
        uw_marquee(g, r.x + 11, r.y + 2 + asc, r.w - 14, l1, UC_TEXT, true);         // (the selected node: a long one slides)
        if (placing(ui)) {
            uw_text(g, r.x + 3, r.y + 2 + rh + asc, PLACE_HINT, UC_DIM);
        } else {
            if (nd->kind == NODE_MODULE && nd->col < 2) snprintf(l2, sizeof l2, "in %s  out %s", in, out);
            else if (!str && !fm_line(rk, node, l2, sizeof l2) && !track_line(c, node, l2, sizeof l2) && nd->kind == NODE_VOICE) snprintf(l2, sizeof l2, "its cables: the effects");
            uw_text(g, r.x + 3, r.y + 2 + rh + asc, l2, UC_TEXT);
        }
        u8g2_SetMaxClipWindow(g);
    }
menu_box:
    if (ui->rack_menu && g_menu_box.w > 0) {                                       // the menu's box, under its items (drawn next)
        const gui_rect_t b = g_menu_box;
        if (ui_colour(g)) ui_fill(g, b.x, b.y, b.w, b.h, UC_PANEL);
        else { u8g2_SetDrawColor(g, 0); u8g2_DrawBox(g, b.x, b.y, b.w, b.h); u8g2_SetDrawColor(g, 1); }
        ui_ink(g, UC_CURSOR);
        u8g2_DrawFrame(g, b.x, b.y, b.w, b.h);
        ui_ink(g, UC_TEXT);
    }
    if (scr_map_pie_open(ui) || scr_map_list_open(ui)) {                              // (the node's options, over the map)
        ui_ink(g, UC_TEXT);
        if (ui->map_view == MAP_VIEW_CATS) cats_show(g, st, c, g_pie_area);
        else if (ui->map_view == MAP_VIEW_LIST) list_show(g, st, c, g_pie_area);
        else pie_show(g, st, c, g_pie_area);
    }
}

/* ---------------- the node's menu: the same at every zoom (ADR-054 step 3) ---------------- */

// The module the menu is open on (its node is its slot), or -1 (a "+", nothing).
static int menu_slot(const ui_ctx_t *c) {
    const int n = c->ui->map_menu - 1;
    return c->ui->rack_menu && n >= 0 && n < RACK_MAX && n < c->rack->count ? n : -1;
}
static int menu_node(const ui_ctx_t *c) { return c->ui->rack_menu ? c->ui->map_menu - 1 : -1; }
// Its audio end: the module's slot, RACK_VOICE on the voice (FM, Strings, Input), else RACK_NONE.
static int menu_end(const ui_ctx_t *c) { const int s = menu_slot(c); return s >= 0 ? s : menu_node(c) == NAV_VOICE ? RACK_VOICE : RACK_NONE; }

// Closed: the cursor back on the node it was open on.
static void menu_close(const ui_ctx_t *c) {
    synth_ui_t *ui = c->ui;
    if (ui->map_menu) ui->row = ui->map_menu;
    ui->map_menu = 0;
    ui->rack_menu = false;
    ui->map_act = MAP_ACT_NONE;
    ui->latched = false;
}

static bool menu_on(const ui_ctx_t *c) { return c->ui->rack_menu && c->ui->map_act == MAP_ACT_MENU; }

// Edit: the node's page (scr_node.c), on its values.
// (The OUT's: the backtrack, scr_out.c.)
static bool node_page(const ui_ctx_t *c, int node) { return node == NAV_OUT ? synth_ui_out_page(c->ui, c->rack) : synth_ui_node_has_page(c->rack, node); }
static bool edit_enabled(const ui_ctx_t *c) { return menu_on(c) && node_page(c, menu_node(c)) && !c->rack->fx; }
static void edit_activate(const ui_ctx_t *c) {
    const int node = menu_node(c);
    const bool page = node_page(c, node);
    menu_close(c);
    if (page) open_page(c->ui, c->rack, node);
}

// FM: the FM box's patch and algorithm (left / right); an operator's Mute, Copy and Paste (every value of it; kept until the machine is off).
static int menu_op(const ui_ctx_t *c) { const int n = menu_node(c); return n >= NAV_OP0 && n < NAV_OP0 + NAV_OPS && is_fm(c->rack) ? n - NAV_OP0 : -1; }
static dx7_op_t g_op_copy;
static bool g_op_copied;
static void op_mute(const ui_ctx_t *c) {
    c->rack->cfg.fm.mute ^= (uint8_t)(1u << menu_op(c));
}
static void op_copy(const ui_ctx_t *c) {
    g_op_copy = c->rack->cfg.fm.op[menu_op(c)];
    g_op_copied = true;
    snprintf(c->ui->rack_msg, sizeof c->ui->rack_msg, "OP%d copied", menu_op(c) + 1);
}
// The FM box's Init: the patch after the 128, a plain sine to start a sound from.
static void fm_init(rack_t *r) {
    r->cfg.fm_patch = DX7_INIT;
    dx7_load_factory(&r->cfg.fm, DX7_INIT);
}
static void op_paste(const ui_ctx_t *c) {
    c->rack->cfg.fm.op[menu_op(c)] = g_op_copy;
    snprintf(c->ui->rack_msg, sizeof c->ui->rack_msg, "Pasted on OP%d", menu_op(c) + 1);
}

// Strings: a voice's Mute, Copy, Paste and Remove (not the first: a key plays at least one).
static int menu_voice(const ui_ctx_t *c) { return str_voice(c->rack, menu_node(c)); }
static float g_vox_copy[STV_COUNT];
static bool g_vox_copied;
static float *vox_value(str_params_t *s, int v, int j) { float *const at[STV_COUNT] = {s->cp_pit, s->cp_det, s->cp_lp, s->cp_lvl, s->cp_pan}; return &at[j][v]; }
static void box_mute(const ui_ctx_t *c) {
    if (menu_voice(c) >= 0) c->params->str.mute ^= (uint8_t)(1u << menu_voice(c)); else op_mute(c);
}
static void box_copy(const ui_ctx_t *c) {
    const int v = menu_voice(c);
    if (v < 0) { op_copy(c); return; }
    for (int j = 0; j < STV_COUNT; j++) g_vox_copy[j] = *vox_value(&c->params->str, v, j);
    g_vox_copied = true;
    snprintf(c->ui->rack_msg, sizeof c->ui->rack_msg, "Voice %d copied", v + 1);
}
static void box_paste(const ui_ctx_t *c) {
    const int v = menu_voice(c);
    if (v < 0) { op_paste(c); return; }
    for (int j = 0; j < STV_COUNT; j++) *vox_value(&c->params->str, v, j) = g_vox_copy[j];
    snprintf(c->ui->rack_msg, sizeof c->ui->rack_msg, "Pasted on voice %d", v + 1);
}
// The STR box's Stack: the next of the ready-made ones, from the one the voices are set to (none: the first, or the last).
static void stack_step(const ui_ctx_t *c, int dir) {
    const int now = str_stack_now(&c->params->str);
    str_stack_set(&c->params->str, now < 0 ? (dir > 0 ? 0 : STR_STACKS - 1) : (now + dir + STR_STACKS) % STR_STACKS);
}

// Insert and Add mod: left / right the type, a push adds it. Insert offers what the signal takes: a processor (then its place, moved by the
// joystick: place_start) or, for the Modular type, a source (it goes nowhere yet: its Audio to chooses, from this node). On an audio
// module, OUT, the voice. Add mod: a modulator of this module, its Prm and Dpth then (a motion sequencer: its first lane on this module,
// its LANE page).
static bool is_source(module_type_t t) { return rack_is_audio(t) && !rack_is_processor(t); }
static bool add_fits(const ui_ctx_t *c, int t) { return rack_can_insert(c->rack, c->rack->count, 0, (module_type_t)t); }
static bool insert_fits(const ui_ctx_t *c, int t) {
    const int node = menu_node(c), end = end_of(node);
    if (!add_fits(c, t) || !rack_is_audio((module_type_t)t)) return false;
    if (is_source((module_type_t)t)) return true;
    return end != RACK_NONE && (rack_insert_fits(c->rack, end, true, (module_type_t)t) || rack_insert_fits(c->rack, end, false, (module_type_t)t));
}
static bool mod_fits(const ui_ctx_t *c, int t) { return add_fits(c, t) && rack_is_modulator((module_type_t)t); }
// The next type from `t` (itself first when dir is 0) that fits.
static int next_type(const ui_ctx_t *c, int t, int dir, bool (*fits)(const ui_ctx_t *, int)) {
    for (int k = dir ? 1 : 0; k <= MOD_TYPE_COUNT; k++) {
        const int n = ((t + (dir ? dir : 1) * k) % MOD_TYPE_COUNT + MOD_TYPE_COUNT) % MOD_TYPE_COUNT;
        if (fits(c, n)) return n;
    }
    return t;
}
static void fit_type(const ui_ctx_t *c) {                       // the types chosen last if they fit there, else the next that do
    c->ui->rack_type = next_type(c, c->ui->rack_type, 0, insert_fits);
    c->ui->mod_type = next_type(c, c->ui->mod_type, 0, mod_fits);
}
static bool insert_enabled(const ui_ctx_t *c) {
    const int node = menu_node(c), slot = menu_slot(c);
    if (!menu_on(c) || c->rack->fx || c->rack->count >= RACK_MAX) return false;
    return (node == NAV_OUT || menu_end(c) == RACK_VOICE || (slot >= 0 && rack_slot_is_audio(c->rack, slot))) &&
           insert_fits(c, c->ui->rack_type);
}
static bool addmod_enabled(const ui_ctx_t *c) {
    if (!menu_on(c) || c->rack->fx || c->rack->count >= RACK_MAX) return false;
    int prm;
    return rack_target_takes(c->rack, mod_end(c->rack, menu_node(c), &prm)) && mod_fits(c, c->ui->mod_type);
}

static void no_room(const ui_ctx_t *c, module_type_t t) { snprintf(c->ui->rack_msg, sizeof c->ui->rack_msg, "No room for %s there", rack_type_code(t)); }

static void insert_activate(const ui_ctx_t *c) {
    rack_t *r = c->rack;
    const module_type_t t = (module_type_t)c->ui->rack_type;
    const int node = menu_node(c);
    if (is_source(t)) {
        const int m = rack_add(r, t);
        if (m == RACK_NONE) { no_room(c, t); return; }
        c->ui->rack_dirty = true;
        const bool takes = node >= 0 && node < RACK_MAX && rack_takes_audio((module_type_t)r->slot[node].type);
        pick_start(c->ui, m, true, takes ? node : NAV_OUT);
        return;
    }
    if (!place_start(c, node)) no_room(c, t);
}

static void addmod_activate(const ui_ctx_t *c) {
    synth_ui_t *ui = c->ui;
    rack_t *r = c->rack;
    const module_type_t t = (module_type_t)ui->mod_type;
    int prm;
    const int to = mod_end(r, menu_node(c), &prm), m = rack_add(r, t);
    if (m == RACK_NONE) { no_room(c, t); return; }
    if (!rack_can_target(t)) {                                   // a motion sequencer: its first lane on this module, its LANE page
        ms_lane_t *l = &rack_ms(r, m)->lane[0];
        if (to != RACK_NONE) {
            l->tgt_id = to == RACK_VOICE ? RACK_ID_VOICE : r->slot[to].id;
            l->tgt_param = (uint8_t)prm;
            l->depth = rack_target_unit(r, l->tgt_id, prm)->def;
        }
        ui->rack_dirty = true;
        menu_close(c);
        synth_ui_open_node(ui, r, m, 1);
        return;
    }
    if (to == RACK_NONE || !rack_mod_can(r, m, to, ui->rack_msg, sizeof ui->rack_msg) ||   // it modulates this module (FM's voice, an operator)
        !rack_mod_connect(r, m, to, prm)) { rack_delete(r, m); return; }
    ui->rack_dirty = true;
    cable_menu(c, m, 0);
}

// Mod to (from what can modulate: a modulator, an oscillator, not a motion sequencer, whose lanes have their own targets, while it has
// fewer than 6 targets) and Audio to (from an audio module with fewer than 4 cables out): then a push on the target. Then a row per
// cable out of it (its audio cables, its targets): left / right its level or depth, a push removes it; under a cable into a Mixer, its In
// (left / right its input: rack_cable_cycle_port). Para and Env trig (a processor that
// can run once). Disconnect all while it has a cable. Delete.
// On the voice (FM, Strings, Input): Edit, Audio to and its routes; its last one stays (the voice always goes somewhere).
// OUT_VOICE: one of the voice's routes while it has no cables of its own (k: its index in rack_voice_into); an edit makes them its own.
typedef enum { OUT_FIRST, OUT_CABLE, OUT_VOICE } out_kind_t;
typedef struct { uint8_t kind; int8_t k; } out_t;
static int outs_of(const rack_t *r, int end, out_t *o) {
    int n = 0;
    if (end == RACK_VOICE && rack_audio_outs(r, RACK_VOICE) == 0) {
        int to[RACK_VOICE_BUSES], port[RACK_VOICE_BUSES];
        const int m = rack_voice_into(r, to, port, NULL);
        for (int i = 0; i < m && n < OUT_MAX; i++) o[n++] = (out_t){OUT_VOICE, (int8_t)i};
        return n;
    }
    const uint8_t id = end == RACK_VOICE ? RACK_ID_VOICE : r->slot[end].id;
    for (int k = 0; k < r->n_cables && n < OUT_MAX; k++) if (r->cable[k].kind == CABLE_AUDIO && r->cable[k].from == id) o[n++] = (out_t){OUT_CABLE, (int8_t)k};
    if (end == RACK_VOICE) return n;
    if (r->slot[end].tgt_id && rack_target(r, r->slot[end].tgt_id) != RACK_NONE && n < OUT_MAX) o[n++] = (out_t){OUT_FIRST, -1};
    for (int k = 0; k < r->n_cables && n < OUT_MAX; k++) if (r->cable[k].kind == CABLE_MOD && r->cable[k].from == id) o[n++] = (out_t){OUT_CABLE, (int8_t)k};
    return n;
}
static bool is_cable_row(int arg) { return arg >= MAP_K0 && arg < MAP_K0 + OUT_MAX; }
static bool is_in_row(int arg) { return arg >= MAP_KI0 && arg < MAP_KI0 + OUT_MAX; }
static bool out_at(const ui_ctx_t *c, int end, out_t *o) {    // the cable row c->arg stands for (an In row: its cable's)
    out_t all[OUT_MAX];
    const int n = outs_of(c->rack, end, all), i = c->arg - (is_in_row(c->arg) ? MAP_KI0 : MAP_K0);
    if (!is_cable_row(c->arg) && !is_in_row(c->arg)) return false;
    if (i < 0 || i >= n) return false;
    *o = all[i];
    return true;
}
static bool out_own(const ui_ctx_t *c, int end, out_t *o) {   // a row of the voice's routes: they become its own cables first
    if (o->kind != OUT_VOICE) return true;
    return rack_voice_own(c->rack) && out_at(c, end, o) && o->kind == OUT_CABLE;
}
// Where a cable row goes: `ti` a slot, RACK_OUT, RACK_VOICE (a modulation of FM's) or RACK_NONE, `port` its input (audio); returns whether it is audio.
static bool out_dest(const rack_t *r, int end, out_t o, int *ti, int *port) {
    *port = 0;
    if (o.kind == OUT_VOICE) {
        int vt[RACK_VOICE_BUSES], vp[RACK_VOICE_BUSES];
        const int m = rack_voice_into(r, vt, vp, NULL);
        *ti = o.k < m ? vt[o.k] : RACK_NONE;
        *port = o.k < m ? vp[o.k] : 0;
        return true;
    }
    if (o.kind == OUT_FIRST) { *ti = rack_target(r, r->slot[end].tgt_id); return false; }
    *ti = r->cable[o.k].kind == CABLE_MOD ? rack_target(r, r->cable[o.k].to) : rack_find_end(r, r->cable[o.k].to);
    *port = r->cable[o.k].param;
    return r->cable[o.k].kind == CABLE_AUDIO;
}
// An In row: its cable row's cable is audio into a module of more than one input (a Mixer).
static bool in_row_on(const ui_ctx_t *c, int end) {
    out_t o;
    int ti, port;
    return is_in_row(c->arg) && out_at(c, end, &o) && out_dest(c->rack, end, o, &ti, &port) && ti >= 0 &&
           rack_audio_inputs((module_type_t)c->rack->slot[ti].type) > 1;
}
static void out_label(const ui_ctx_t *c, int end, out_t o, char *out, int n) {
    const rack_t *r = c->rack;
    char to[8] = "?";
    int ti, port;
    const bool audio = out_dest(r, end, o, &ti, &port);
    if (ti == RACK_OUT) snprintf(to, sizeof to, "OUT");
    else if (ti >= 0) rack_slot_name(r, ti, to, sizeof to);
    if (audio) {
        char pn[8];
        if (ti >= 0 && rack_audio_inputs((module_type_t)r->slot[ti].type) > 1) snprintf(out, (size_t)n, ">%s %s", to, rack_audio_input_name((module_type_t)r->slot[ti].type, port, pn, sizeof pn));
        else snprintf(out, (size_t)n, ">%s", to);
        return;
    }
    const int p = o.kind == OUT_FIRST ? r->slot[end].tgt_param : r->cable[o.k].param;
    rack_target_name(r, ti, p, to, sizeof to);
    snprintf(out, (size_t)n, ">%s %s", to, ti != RACK_NONE ? rack_target_param(r, ti, p) : "");
}

// A cable just made: a first target's parameter and depth (MAP_ACT_PARAM), a cable's own parameter (modulation) and depth or level
// (MAP_ACT_CABLE).
static rack_cable_t *new_cable(const ui_ctx_t *c) {
    const int k = c->ui->map_cable - 1;
    return k >= 0 && k < c->rack->n_cables ? &c->rack->cable[k] : NULL;
}

static bool item_can(const ui_ctx_t *c) {
    const rack_t *r = c->rack;
    const uint8_t act = c->ui->map_act;
    const int slot = menu_slot(c);
    if (!c->ui->rack_menu) return false;
    switch (c->arg) {
        case MAP_FPRM: case MAP_FDPTH: return act == MAP_ACT_PARAM && slot >= 0 && r->slot[slot].tgt_id;
        case MAP_CPRM: case MAP_CAMT: {
            const rack_cable_t *cb = new_cable(c);
            return act == MAP_ACT_CABLE && cb && (c->arg == MAP_CAMT || cb->kind == CABLE_MOD);
        }
        case MAP_CPORT: {                                         // an audio cable into a Mixer: which input
            const rack_cable_t *cb = new_cable(c);
            const int ti = cb && cb->kind == CABLE_AUDIO ? rack_find(r, cb->to) : RACK_NONE;
            return act == MAP_ACT_CABLE && ti != RACK_NONE && rack_audio_inputs((module_type_t)r->slot[ti].type) > 1;
        }
        case MAP_EDIT:   return edit_enabled(c);
        case MAP_INSERT: return insert_enabled(c);
        case MAP_ADDMOD: return addmod_enabled(c);
        case MAP_PATCH: case MAP_ALGO: case MAP_INIT: return menu_on(c) && menu_node(c) == NAV_VOICE && is_fm(r);
        case MAP_STACK: return menu_on(c) && menu_node(c) == NAV_VOICE && is_str(r);
        case MAP_LP: return menu_on(c) && menu_node(c) == NAV_OP0 + STR_BOX_LP && is_str(r);
        case MAP_MUTE: case MAP_COPY: return menu_on(c) && (menu_op(c) >= 0 || menu_voice(c) >= 0);
        case MAP_PASTE: return menu_on(c) && (menu_op(c) >= 0 ? g_op_copied : menu_voice(c) >= 0 && g_vox_copied);
        case MAP_REMOVE: return menu_on(c) && menu_voice(c) > 0;
        default: break;
    }
    if (!menu_on(c)) return false;
    out_t o;
    if (menu_end(c) == RACK_VOICE) {                              // the voice: Audio to, its routes
        out_t all[OUT_MAX];
        if (c->arg == MAP_AUDIO) return outs_of(r, RACK_VOICE, all) < RACK_AUDIO_MAX;
        return is_in_row(c->arg) ? in_row_on(c, RACK_VOICE) : is_cable_row(c->arg) && out_at(c, RACK_VOICE, &o);
    }
    if (slot < 0) return false;
    const module_type_t t = (module_type_t)r->slot[slot].type;
    switch (c->arg) {
        case MAP_CONNECT: return rack_can_target(t) && t != MOD_MSEQ && rack_mod_targets(r, slot) < RACK_MOD_MAX;
        case MAP_AUDIO:   return rack_slot_is_audio(r, slot) && rack_audio_outs(r, slot) < RACK_AUDIO_MAX;
        case MAP_PARA:    return rack_can_para(r, slot);
        case MAP_PENV:    return rack_can_para(r, slot) && r->slot[slot].para;
        case MAP_UNLINK: {
            const nav_graph_t *gr = graph(c);
            for (int e = 0; e < gr->n_edges; e++) if (gr->edge[e].from == slot || gr->edge[e].to == slot) return true;
            return false;
        }
        case MAP_DELETE:  return true;
        default:          return is_in_row(c->arg) ? in_row_on(c, slot) : is_cable_row(c->arg) && out_at(c, slot, &o);
    }
}

static bool item_enabled(const ui_ctx_t *c) {
    if (c->ui->rack_menu && !c->ui->menu_list && c->ui->map_act == MAP_ACT_MENU) {
        const int v = c->ui->map_view;
        const bool shown = v == MAP_VIEW_CABLES && (is_cable_row(c->arg) || is_in_row(c->arg) || c->arg == MAP_UNLINK);
        if (!shown) return false;
    }
    return item_can(c);
}

static void item_value(const ui_ctx_t *c, char *out, int n) {
    out[0] = 0;
    const rack_t *r = c->rack;
    const int slot = menu_slot(c);
    out_t o;
    switch (c->arg) {
        case MAP_INSERT: snprintf(out, (size_t)n, "%s >", rack_type_name((module_type_t)c->ui->rack_type)); return;   // (a type, and a push)
        case MAP_ADDMOD: snprintf(out, (size_t)n, "%s >", rack_type_name((module_type_t)c->ui->mod_type)); return;
        case MAP_PATCH: snprintf(out, (size_t)n, "%s", r->cfg.fm.name); return;
        case MAP_ALGO: snprintf(out, (size_t)n, "%d", r->cfg.fm.algorithm); return;
        case MAP_MUTE: snprintf(out, (size_t)n, "%s", (menu_voice(c) >= 0 ? str_of(c)->mute >> menu_voice(c) : r->cfg.fm.mute >> menu_op(c)) & 1 ? "On" : "Off"); return;
        case MAP_STACK: snprintf(out, (size_t)n, "%s", str_stack_name(str_stack_now(str_of(c)))); return;
        case MAP_LP: snprintf(out, (size_t)n, "%s", str_of(c)->lp_on ? "On" : "Off"); return;
        case MAP_PARA: if (slot >= 0) snprintf(out, (size_t)n, "%s", r->slot[slot].para ? "On" : "Off"); return;
        case MAP_PENV: if (slot >= 0) snprintf(out, (size_t)n, "%s", rack_penv_name(r->slot[slot].penv)); return;
        case MAP_FPRM: {
            const int ti = slot >= 0 && r->slot[slot].tgt_id ? rack_target(r, r->slot[slot].tgt_id) : RACK_NONE;
            snprintf(out, (size_t)n, "%s", ti != RACK_NONE ? rack_target_param(r, ti, r->slot[slot].tgt_param) : "--");
            return;
        }
        case MAP_FDPTH: if (slot >= 0) rack_depth_format(r, slot, out, n); return;
        case MAP_CPORT: if (new_cable(c)) snprintf(out, (size_t)n, "in%d", new_cable(c)->param + 1); return;
        case MAP_CPRM: case MAP_CAMT: {
            const rack_cable_t *cb = new_cable(c);
            if (!cb) return;
            if (c->arg == MAP_CAMT) { rack_cable_format(r, c->ui->map_cable - 1, out, n); return; }
            const int ti = rack_target(r, cb->to);
            snprintf(out, (size_t)n, "%s", ti != RACK_NONE ? rack_target_param(r, ti, cb->param) : "--");
            return;
        }
        default: break;
    }
    const int end = menu_end(c);
    if (end != RACK_NONE && is_in_row(c->arg) && out_at(c, end, &o)) {
        int ti, port;
        out_dest(r, end, o, &ti, &port);
        snprintf(out, (size_t)n, "in%d", port + 1);
        return;
    }
    if (end != RACK_NONE && is_cable_row(c->arg) && out_at(c, end, &o)) {
        if (o.kind == OUT_FIRST) rack_depth_format(r, slot, out, n);
        else if (o.kind == OUT_VOICE) snprintf(out, (size_t)n, "%.2f", 1.0);   // (as rack_cable_format: a route plays at level 1)
        else rack_cable_format(r, o.k, out, n);
    }
}

// Delete and Remove ask first: false, and the app raises the question; its Yes picks the item again (ui->del_ok).
static bool delete_sure(const ui_ctx_t *c) {
    if (c->ui->del_ok) { c->ui->del_ok = false; return true; }
    node_label(c, menu_node(c), c->ui->del_ask, sizeof c->ui->del_ask);
    return false;
}

static bool item_adjust(const ui_ctx_t *c, int dir) {
    synth_ui_t *ui = c->ui;
    rack_t *r = c->rack;
    const int slot = menu_slot(c);
    out_t o;
    switch (c->arg) {
        case MAP_INSERT: ui->rack_type = next_type(c, ui->rack_type, dir, insert_fits); return false;
        case MAP_ADDMOD: ui->mod_type = next_type(c, ui->mod_type, dir, mod_fits); return false;
        case MAP_PATCH: return synth_config_adjust(&r->cfg, CFGP_PATCH, dir) != CFG_UNCHANGED;
        case MAP_ALGO:  return dx7_algorithm_adjust(&r->cfg.fm, dir);
        case MAP_INIT:  if (dir) return false; fm_init(r); menu_close(c); return true;
        case MAP_STACK: if (dir) stack_step(c, dir); return dir != 0;
        case MAP_LP:    c->params->str.lp_on ^= 1; return true;
        case MAP_REMOVE: if (dir || !delete_sure(c)) return false; str_voice_remove(&c->params->str, menu_voice(c)); menu_close(c); return true;
        case MAP_MUTE:  box_mute(c); return true;                  // (a push too: EF_PUSH, so the sound changes without being built again)
        case MAP_PASTE: if (dir) return false; box_paste(c); menu_close(c); return true;
        case MAP_PARA:                                            // either way toggles; refused, the popup says why
            if (slot < 0) return false;
            if (rack_set_para(r, slot, !r->slot[slot].para)) ui->rack_dirty = true;
            else snprintf(ui->rack_msg, sizeof ui->rack_msg, "Para: a module after it runs per voice");
            return false;
        case MAP_PENV: {
            if (slot < 0) return false;
            const int v = r->slot[slot].penv + dir;
            if (v < 0 || v >= PARA_ENV_COUNT) return false;
            r->slot[slot].penv = (uint8_t)v;
            ui->rack_dirty = true;
            return false;
        }
        case MAP_FPRM: if (slot >= 0) { rack_cycle_param(r, slot, dir); ui->rack_dirty = true; } return false;
        case MAP_FDPTH: return slot >= 0 && rack_depth_adjust(r, slot, dir);                  // (live: a value of the sound changed)
        case MAP_CPRM: rack_cable_cycle_param(r, ui->map_cable - 1, dir); ui->rack_dirty = true; return false;
        case MAP_CAMT: return rack_cable_adjust(r, ui->map_cable - 1, dir);
        case MAP_CPORT:                                           // the next input it can take; none, the popup says so
            if (rack_cable_cycle_port(r, ui->map_cable - 1, dir)) ui->rack_dirty = true;
            else snprintf(ui->rack_msg, sizeof ui->rack_msg, "No other input free");
            return false;
        default: break;
    }
    const int end = menu_end(c);
    if (end == RACK_NONE || !out_at(c, end, &o)) return false;
    if (o.kind == OUT_VOICE) ui->rack_dirty = true;              // (the voice's routes become its cables)
    if (!out_own(c, end, &o)) return false;
    if (is_in_row(c->arg)) {                                     // its input: the next one it can take; none, the popup says so
        if (o.kind == OUT_CABLE && rack_cable_cycle_port(r, o.k, dir)) ui->rack_dirty = true;
        else snprintf(ui->rack_msg, sizeof ui->rack_msg, "No other input free");
        return false;
    }
    return o.kind == OUT_FIRST ? rack_depth_adjust(r, slot, dir) : rack_cable_adjust(r, o.k, dir);
}

static void item_activate(const ui_ctx_t *c) {
    synth_ui_t *ui = c->ui;
    rack_t *r = c->rack;
    const int slot = menu_slot(c);
    out_t o;
    switch (c->arg) {
        case MAP_EDIT:   edit_activate(c); return;
        case MAP_INSERT: insert_activate(c); return;
        case MAP_ADDMOD: addmod_activate(c); return;
        case MAP_LP:     c->params->str.lp_on ^= 1; ui->rack_dirty = true; return;
        case MAP_REMOVE: if (!delete_sure(c)) return; str_voice_remove(&c->params->str, menu_voice(c)); menu_close(c); ui->rack_dirty = true; return;
        case MAP_MUTE:   box_mute(c); ui->rack_dirty = true; return;   // (encoder B's push)
        case MAP_INIT:   fm_init(r); menu_close(c); ui->rack_dirty = true; return;
        case MAP_COPY:   box_copy(c); menu_close(c); return;
        case MAP_PASTE:  box_paste(c); menu_close(c); ui->rack_dirty = true; return;
        case MAP_FPRM: case MAP_FDPTH: case MAP_CPRM: case MAP_CAMT: case MAP_CPORT:   // a cable just made: a push keeps it and closes (the user, 2026-12-06:
            menu_close(c);                                              // Back was the only way out, and Back cancels the step before)
            return;
        case MAP_CONNECT: case MAP_AUDIO: {                       // choosing the target: a push on it (any zoom)
            const int node = menu_node(c);
            if (menu_end(c) != RACK_NONE) pick_start(ui, node, c->arg == MAP_AUDIO, node);
            return;
        }
        case MAP_UNLINK:
            if (slot >= 0 && rack_unlink(r, slot)) ui->rack_dirty = true;
            menu_close(c);
            return;
        case MAP_DELETE:
            if (!delete_sure(c)) return;                                    // (asked first: the menu stays under the question)
            if (slot >= 0 && rack_delete(r, slot)) ui->rack_dirty = true;
            menu_close(c);
            if (ui->row > r->count && ui->row <= RACK_MAX) ui->row = r->count ? r->count : 0;   // (its node is gone: the last module's)
            return;
        default: break;
    }
    const int end = menu_end(c);
    if (!is_cable_row(c->arg) || end == RACK_NONE || !out_at(c, end, &o)) return;   // (values and In: left / right)
    if (end == RACK_VOICE) {                                           // the voice keeps its last route
        out_t all[OUT_MAX];
        if (outs_of(r, RACK_VOICE, all) <= 1) { snprintf(ui->rack_msg, sizeof ui->rack_msg, "The voice needs a cable"); return; }
        if (!out_own(c, end, &o)) return;
    }
    if (o.kind == OUT_FIRST) rack_target_remove(r, slot);              // a cable row: the cable goes, the menu stays
    else rack_cable_remove(r, o.k);
    ui->rack_dirty = true;
    snprintf(ui->rack_msg, sizeof ui->rack_msg, "Cable removed");
    int first = first_item(c);
    if (first < 0 && !ui->menu_list) { ui->map_view = MAP_VIEW_PIE; first = E_M0; }   // (a pie's cables, all gone)
    if (first >= 0) ui->row = first + 1;
}

static void item_draw(u8g2_t *g, const gui_style_t *st, const ui_ctx_t *c, gui_rect_t r, bool focused, bool latched) {
    char label_buf[24] = "";
    const char *label = label_buf;
    switch (c->arg) {
        case MAP_EDIT: label = "Edit"; break;          case MAP_INSERT: label = "Insert"; break;
        case MAP_ADDMOD: label = "Add mod"; break;
        case MAP_PATCH: label = "Patch"; break;        case MAP_ALGO: label = "Algo"; break;
        case MAP_MUTE: label = "Mute"; break;          case MAP_COPY: label = "Copy"; break;
        case MAP_STACK: label = "Stack"; break;          case MAP_LP: label = "Lowpass"; break;
        case MAP_REMOVE: label = "Remove"; break;
        case MAP_PASTE: label = "Paste"; break;          case MAP_INIT: label = "Init"; break;
        case MAP_CONNECT: label = "Mod to"; break;
        case MAP_AUDIO: label = "Audio to"; break;     case MAP_PARA: label = "Para"; break;
        case MAP_PENV: label = "Env trig"; break;      case MAP_UNLINK: label = "Disconnect all"; break;
        case MAP_DELETE: label = "Delete"; break;      case MAP_FPRM: case MAP_CPRM: label = "Prm"; break;
        case MAP_FDPTH: label = "Dpth"; break;         case MAP_CPORT: label = "In"; break;
        case MAP_CAMT: label = new_cable(c) && new_cable(c)->kind == CABLE_AUDIO ? "Lvl" : "Dpth"; break;
        default: {
            if (is_in_row(c->arg)) { label = " In"; break; }        // (under its cable row)
            const int end = menu_end(c);
            out_t o;
            if (end != RACK_NONE && out_at(c, end, &o)) out_label(c, end, o, label_buf, sizeof label_buf);
        }
    }
    const bool button = c->arg == MAP_EDIT || c->arg == MAP_CONNECT || c->arg == MAP_AUDIO || c->arg == MAP_UNLINK || c->arg == MAP_DELETE ||
                        c->arg == MAP_COPY || c->arg == MAP_PASTE || c->arg == MAP_INIT || c->arg == MAP_REMOVE;
    char val[24] = "";
    if (button) snprintf(val, sizeof val, ">");
    else item_value(c, val, sizeof val);
    uw_field(g, st, r, label, val, UC_MOD, latched ? GUI_LATCHED : focused ? GUI_FOCUSED : GUI_PLAIN, false);
}

/* ---------------- the node's pie (ADR-071) ---------------- */

// The options by direction (up, then clockwise): each slot's candidates, the one the node has taking it. An action keeps its direction.
#define PIE_CAND 5
static const uint8_t k_pie[PIE_SLOTS][PIE_CAND] = {
    {MAP_EDIT}, {MAP_INSERT, MAP_MUTE}, {MAP_AUDIO}, {MAP_PASTE, MAP_INIT, MAP_LP, MAP_STACK, MAP_PARA},
    {MAP_DELETE, MAP_REMOVE}, {MAP_CABLES}, {MAP_CONNECT, MAP_COPY}, {MAP_ADDMOD}};

// Para in the pie (ADR-081): a push steps Off, on with the envelopes Legato, on with them Retrig, Off. Refused, the popup says why.
static void para_cycle(const ui_ctx_t *c) {
    rack_t *r = c->rack;
    const int slot = menu_slot(c);
    if (slot < 0) return;
    rack_slot_t *s = &r->slot[slot];
    if (s->para && s->penv != PARA_ENV_RETRIG) s->penv = PARA_ENV_RETRIG;
    else if (s->para) { rack_set_para(r, slot, false); s->penv = PARA_ENV_LEGATO; }
    else if (!rack_set_para(r, slot, true)) { snprintf(c->ui->rack_msg, sizeof c->ui->rack_msg, "Para: a module after it runs per voice"); return; }
    c->ui->rack_dirty = true;
}

static bool pie_can(const ui_ctx_t *c, int arg) {
    ui_ctx_t x = *c;
    if (arg != MAP_CABLES) { x.arg = arg; return item_can(&x); }
    for (int k = 0; k < OUT_MAX; k++) { x.arg = MAP_K0 + k; if (item_can(&x)) return true; }
    x.arg = MAP_UNLINK;
    return item_can(&x);
}
static unsigned pie_of(const ui_ctx_t *c, uint8_t arg[PIE_SLOTS]) {
    unsigned mask = 0;
    for (int s = 0; s < PIE_SLOTS; s++) {
        arg[s] = 0;
        for (int k = 0; k < PIE_CAND && k_pie[s][k] && !arg[s]; k++) if (pie_can(c, k_pie[s][k])) { arg[s] = k_pie[s][k]; mask |= 1u << s; }
    }
    return mask;
}

static bool menu_over(const synth_ui_t *ui) { return !ui->menu_list && ui->rack_menu && ui->map_menu && !ui->map_at && ui->map_act == MAP_ACT_MENU; }
bool scr_map_pie_open(const synth_ui_t *ui) {   // (in_rack and the map tab: the caller has seen to)
    return menu_over(ui) && (ui->map_view == MAP_VIEW_PIE || ui->map_view == MAP_VIEW_CATS);
}
bool scr_map_list_open(const synth_ui_t *ui) { return menu_over(ui) && ui->map_view == MAP_VIEW_LIST; }

/* ---------------- Insert, Add mod: a category (a pie), then the module (a list) ---------------- */

// A category keeps its direction. A module type named nowhere here (a new one) is under Other, up-left.
#define CAT_TYPES 6
#define CAT_OTHER 7
typedef struct { const char *name; int8_t n; uint8_t type[CAT_TYPES]; } cat_t;
#define CAT(name, ...) {name, (int8_t)sizeof((const uint8_t[]){__VA_ARGS__}), {__VA_ARGS__}}
static const cat_t k_cats[2][PIE_SLOTS] = {
    {   // Insert: what the signal goes through, and the sources
        [0] = CAT("Source", MOD_OSC, MOD_SAMPLER),
        [1] = CAT("Filter", MOD_FILTER, MOD_COMB, MOD_EQ),
        [2] = CAT("Drive", MOD_SAT, MOD_RING, MOD_CAB),
        [3] = CAT("Level", MOD_GAIN, MOD_MIXER, MOD_COMP, MOD_LIMIT, MOD_TRANSIENT, MOD_SCOPE),
        [4] = CAT("Mod FX", MOD_TREM, MOD_PHASER, MOD_FLANGER, MOD_CHORUS, MOD_ENSEMBLE),
        [5] = CAT("Glitch", MOD_SPECTRAL, MOD_GLITCH),
        [6] = CAT("Space", MOD_DELAY, MOD_REVERB, MOD_HADAMARD, MOD_LOOPER),
        [CAT_OTHER] = {"Other", 0, {0}},
    },
    {   // Add mod
        [0] = CAT("Generate", MOD_LFO, MOD_ENV, MOD_EG, MOD_MSEQ, MOD_RANDOM),
        [2] = CAT("Follow", MOD_VEL, MOD_NOTEFOL, MOD_FOLLOW),
        [6] = CAT("Math", MOD_SLEW, MOD_MATH, MOD_FUNC, MOD_RANGE, MOD_QUANT),
        [CAT_OTHER] = {"Other", 0, {0}},
    },
};

static bool type_fits(const ui_ctx_t *c, int t) { return c->ui->map_add ? mod_fits(c, t) : insert_fits(c, t); }

// The types of category `cat` that fit the node, in its order; their count.
static int cat_types(const ui_ctx_t *c, int cat, uint8_t out[MOD_TYPE_COUNT]) {
    const cat_t *set = k_cats[c->ui->map_add];
    int n = 0;
    if (cat != CAT_OTHER) {
        for (int i = 0; i < set[cat].n; i++) if (type_fits(c, set[cat].type[i])) out[n++] = set[cat].type[i];
        return n;
    }
    for (int t = 0; t < MOD_TYPE_COUNT; t++) {
        bool named = false;
        for (int s = 0; s < PIE_SLOTS; s++)
            for (int i = 0; i < set[s].n; i++) named |= set[s].type[i] == t;
        if (!named && type_fits(c, t)) out[n++] = (uint8_t)t;
    }
    return n;
}
static unsigned cat_mask(const ui_ctx_t *c) {
    uint8_t t[MOD_TYPE_COUNT];
    unsigned mask = 0;
    for (int s = 0; s < PIE_SLOTS; s++) if (cat_types(c, s, t)) mask |= 1u << s;
    return mask;
}

static int *chosen_type(synth_ui_t *ui) { return ui->map_add ? &ui->mod_type : &ui->rack_type; }

// Where the type chosen is in the list (0 when it is not).
static int list_at(const uint8_t *t, int n, int type) {
    for (int i = 0; i < n; i++) if (t[i] == type) return i;
    return 0;
}

// Insert / Add mod picked: the categories, on the one of the type chosen last.
static void cats_open(const ui_ctx_t *c, bool add) {
    synth_ui_t *ui = c->ui;
    ui->map_add = add;
    ui->map_view = MAP_VIEW_CATS;
    uint8_t t[MOD_TYPE_COUNT];
    const unsigned mask = cat_mask(c);
    ui->map_cat = (uint8_t)pie_next(mask, PIE_SLOTS - 1, 1);
    for (int s = 0; s < PIE_SLOTS; s++) {
        const int n = cat_types(c, s, t);
        for (int i = 0; i < n; i++) if (t[i] == *chosen_type(ui)) ui->map_cat = (uint8_t)s;
    }
}

static bool cats_event(const ui_ctx_t *c, ui_event_t e) {
    synth_ui_t *ui = c->ui;
    const unsigned mask = cat_mask(c);
    const int at = ui->map_cat % PIE_SLOTS;
    const int point = e >= UI_POINT && e <= UI_POINT_LAST ? (int)(e - UI_POINT)
                      : e == UI_NAV_UP ? 0 : e == UI_NAV_RIGHT ? 2 : e == UI_NAV_DOWN ? 4 : e == UI_NAV_LEFT ? 6 : -1;
    const int turn = e == UI_DOWN || e == UI_RIGHT || e == UI_VALUE_INC ? 1 : e == UI_UP || e == UI_LEFT || e == UI_VALUE_DEC ? -1 : 0;
    if (point >= 0) {
        const int near = mask >> point & 1u ? point : e >= UI_POINT ? pie_nearest(mask, ui->pie_x, ui->pie_y) : -1;
        if (near >= 0) ui->map_cat = (uint8_t)near;
    } else if (turn) ui->map_cat = (uint8_t)pie_next(mask, at, turn);
    else if (e == UI_BACK) { ui->map_view = MAP_VIEW_PIE; }
    else if (e == UI_LATCH || e == UI_SELECT) {
        uint8_t t[MOD_TYPE_COUNT];
        const int n = cat_types(c, at, t);
        if (!n) return false;
        *chosen_type(ui) = t[list_at(t, n, *chosen_type(ui))];
        ui->map_view = MAP_VIEW_LIST;
    }
    return false;
}

// The list: the stick or a turn goes up and down it (round its ends), a push takes the module, Back to the categories.
static bool list_event(const ui_ctx_t *c, ui_event_t e) {
    synth_ui_t *ui = c->ui;
    uint8_t t[MOD_TYPE_COUNT];
    const int n = cat_types(c, ui->map_cat % PIE_SLOTS, t);
    if (e == UI_BACK || !n) { ui->map_view = MAP_VIEW_CATS; return false; }
    const int at = list_at(t, n, *chosen_type(ui));
    const int step = e == UI_NAV_DOWN || e == UI_DOWN || e == UI_RIGHT || e == UI_VALUE_INC ? 1
                     : e == UI_NAV_UP || e == UI_UP || e == UI_LEFT || e == UI_VALUE_DEC ? -1 : 0;
    if (step) *chosen_type(ui) = t[(at + step + n) % n];
    if (e != UI_LATCH && e != UI_SELECT) return false;
    *chosen_type(ui) = t[at];
    ui->map_view = MAP_VIEW_PIE;                                // (nothing left of the choosing, whatever the push leads to)
    if (ui->map_add) addmod_activate(c); else insert_activate(c);
    return false;
}

static void cats_show(u8g2_t *g, const gui_style_t *st, const ui_ctx_t *c, gui_rect_t area) {
    const unsigned mask = cat_mask(c);
    char label[PIE_SLOTS][PIE_LABEL];
    for (int s = 0; s < PIE_SLOTS; s++) snprintf(label[s], PIE_LABEL, "%s", mask >> s & 1u ? k_cats[c->ui->map_add][s].name : "");
    pie_draw(g, st, area, c->ui->map_add ? "ADD MOD" : "INSERT", (const char (*)[PIE_LABEL])label, c->ui->map_cat % PIE_SLOTS,
             c->ui->pie_x, c->ui->pie_y, c->ui->pie_fx);
}

// A box of rows over the map: the category, then its modules, as many as fit, around the one chosen.
static void list_show(u8g2_t *g, const gui_style_t *st, const ui_ctx_t *c, gui_rect_t area) {
    uint8_t t[MOD_TYPE_COUNT];
    const int cat = c->ui->map_cat % PIE_SLOTS, n = cat_types(c, cat, t);
    if (!n) return;
    const int at = list_at(t, n, *chosen_type(c->ui));
    const int row_h = gui_row_h(g, st) + 3, head = gui_row_h(g, st) + 2;
    int rows = (area.h - head - 10) / (row_h + 1);
    if (rows > n) rows = n;
    if (rows < 1) rows = 1;
    int first = at - rows / 2;
    if (first > n - rows) first = n - rows;
    if (first < 0) first = 0;
    const int w = area.w < 108 ? area.w - 4 : 104, h = head + rows * (row_h + 1) + 7;
    const gui_rect_t box = gui_rect(area.x + (area.w - w) / 2, area.y + (area.h - h) / 2, w, h);
    u8g2_SetDrawColor(g, 0);
    u8g2_DrawRBox(g, box.x, box.y, box.w, box.h, 4);
    u8g2_SetDrawColor(g, 1);
    ui_ink(g, UC_DIM);
    u8g2_DrawRFrame(g, box.x, box.y, box.w, box.h, 4);
    ui_ink(g, UC_TEXT);
    gui_draw_text_centered(g, gui_rect(box.x, box.y + 1, box.w, head), k_cats[c->ui->map_add][cat].name);
    for (int i = 0; i < rows; i++) {
        const module_type_t type = (module_type_t)t[first + i];
        const gui_rect_t r = gui_rect(box.x + 3, box.y + head + 3 + i * (row_h + 1), box.w - 6, row_h);
        uw_list_row(g, st, r, rack_type_name(type), rack_type_code(type), ui_family(type), first + i == at);
    }
    ui_ink(g, UC_TEXT);
    if (first > 0) gui_draw_arrow(g, gui_right(box) - 8, box.y + head / 2, 'u', 2);                      // more above / below
    if (first + rows < n) gui_draw_arrow(g, gui_right(box) - 8, gui_bottom(box) - 3, 'd', 2);
}

bool scr_map_pie_event(const ui_ctx_t *c, ui_event_t e) {
    synth_ui_t *ui = c->ui;
    if (ui->map_view == MAP_VIEW_CATS) return cats_event(c, e);
    if (ui->map_view == MAP_VIEW_LIST) return list_event(c, e);
    uint8_t arg[PIE_SLOTS];
    const unsigned mask = pie_of(c, arg);
    int at = ui->map_slot % PIE_SLOTS;
    if (!(mask >> at & 1u)) at = pie_next(mask, at, 1);
    ui->map_slot = (uint8_t)at;
    const int point = e >= UI_POINT && e <= UI_POINT_LAST ? (int)(e - UI_POINT)
                      : e == UI_NAV_UP ? 0 : e == UI_NAV_RIGHT ? 2 : e == UI_NAV_DOWN ? 4 : e == UI_NAV_LEFT ? 6 : -1;
    const int turn = e == UI_DOWN || e == UI_RIGHT || e == UI_VALUE_INC ? 1 : e == UI_UP || e == UI_LEFT || e == UI_VALUE_DEC ? -1 : 0;
    if (point >= 0) {                                       // (the stick towards no option: the nearest one)
        const int near = mask >> point & 1u ? point : e >= UI_POINT ? pie_nearest(mask, ui->pie_x, ui->pie_y) : -1;
        if (near >= 0) ui->map_slot = (uint8_t)near;
        return false;
    }
    if (turn) { ui->map_slot = (uint8_t)pie_next(mask, at, turn); return false; }
    if (e == UI_BACK) { menu_close(c); return false; }
    if (e != UI_LATCH && e != UI_SELECT) return false;
    ui_ctx_t x = *c;
    x.arg = arg[at];
    switch (arg[at]) {
        case MAP_INSERT: case MAP_ADDMOD:                       // its type first: a category, then the list
            cats_open(c, arg[at] == MAP_ADDMOD);
            return false;
        case MAP_CABLES:
            ui->map_view = MAP_VIEW_CABLES;
            ui->row = first_item(c) + 1;
            return false;
        case MAP_STACK: stack_step(c, 1); return true;          // (the next ready-made one; the pie stays)
        case MAP_PARA: para_cycle(c); return false;             // (the pie stays: its title says how it runs)
        case 0: return false;
        default: item_activate(&x); return false;               // (a structural edit: rack_dirty; the node's page, the picking ...)
    }
}

static void pie_show(u8g2_t *g, const gui_style_t *st, const ui_ctx_t *c, gui_rect_t area) {
    uint8_t arg[PIE_SLOTS];
    const unsigned mask = pie_of(c, arg);
    char label[PIE_SLOTS][PIE_LABEL], title[24], node[8];
    for (int s = 0; s < PIE_SLOTS; s++) {
        const char *n = "";
        switch (arg[s]) {
            case MAP_EDIT: n = "Edit"; break;       case MAP_INSERT: n = "Insert"; break;    case MAP_AUDIO: n = "Audio to"; break;
            case MAP_PASTE: n = "Paste"; break;     case MAP_INIT: n = "Init"; break;        case MAP_LP: n = "Lowpass"; break;
            case MAP_STACK: n = "Stack"; break;     case MAP_DELETE: n = "Delete"; break;    case MAP_REMOVE: n = "Remove"; break;
            case MAP_CABLES: n = "Cables"; break;   case MAP_CONNECT: n = "Mod to"; break;   case MAP_COPY: n = "Copy"; break;
            case MAP_ADDMOD: n = "Add mod"; break;  case MAP_PARA: n = "Para"; break;
            case MAP_MUTE: {                         // (what a push does)
                ui_ctx_t x = *c;
                char v[8];
                x.arg = MAP_MUTE;
                item_value(&x, v, sizeof v);
                n = strcmp(v, "On") ? "Mute" : "Unmute";
                break;
            }
        }
        snprintf(label[s], PIE_LABEL, "%s", n);
    }
    node_label(c, menu_node(c), node, sizeof node);
    if (arg[3] == MAP_LP) snprintf(title, sizeof title, "%s: %s", node, str_of(c)->lp_on ? "On" : "Off");
    else if (arg[3] == MAP_STACK) snprintf(title, sizeof title, "%s: %s", node, str_stack_name(str_stack_now(str_of(c))));
    else if (arg[3] == MAP_PARA) {
        const rack_slot_t *ps = &c->rack->slot[menu_slot(c)];
        snprintf(title, sizeof title, "%s: Para %s", node, !ps->para ? "off" : ps->penv == PARA_ENV_RETRIG ? "retrig" : "legato");
    }
    else snprintf(title, sizeof title, "%s", node);
    const int at = mask >> (c->ui->map_slot % PIE_SLOTS) & 1u ? c->ui->map_slot % PIE_SLOTS : pie_next(mask, c->ui->map_slot % PIE_SLOTS, 1);
    const ui_colour_t was = ui_accent();
    ui_accent_set(node_family(c, menu_node(c)));                 // (in colour: the pie in its module's colour)
    pie_draw(g, st, area, title, (const char (*)[PIE_LABEL])label, at, c->ui->pie_x, c->ui->pie_y, c->ui->pie_fx);
    ui_accent_set(was);
}

/* ---------------- layout ---------------- */

// The view along one side (the graph from lo to hi, a view `view` px long, `cam` its start): a graph that fits is centred; a bigger one is
// followed: the view moves only as far as it takes to show the cursor's node (at `at`, `len` long, 2 px around it for its outline), and
// never past the graph's ends.
#define CAM_PAD 2
static void follow(int *cam, int lo, int hi, int view, bool on, int at, int len) {
    lo -= CAM_PAD; hi += CAM_PAD;
    if (hi - lo <= view) { *cam = lo - (view - (hi - lo)) / 2; return; }
    if (on && at - CAM_PAD < *cam) *cam = at - CAM_PAD;
    if (on && at + len + CAM_PAD > *cam + view) *cam = at + len + CAM_PAD - view;
    *cam = *cam < lo ? lo : *cam > hi - view ? hi - view : *cam;
}

// The view glides (the user, 2026-12-05: "try making navigation smooth (not screen teleport)"): each 16 ms it goes CAM_EASE of the way
// left to where follow() wants it; no clock (the tests), at once. At most CAM_STEPS steps a frame (the user, 2026-12-10: moved quickly,
// the view jumped): HWV2 draws a frame every 40 to 65 ms, and a move made while the view still glided took the 3 or 4 steps of that time
// at once, three quarters of the way in one frame; a late frame (input queued, the 40 ms limit) took even more. Now a frame shows at
// most half the way left, so a glide is seen over 4 or 5 frames whatever the frame rate.
static float g_cam_x, g_cam_y;           // the view's top left on the graph, as drawn
static int g_cam_tx, g_cam_ty;           // ... where it goes
static uint32_t g_cam_ms;
#define CAM_EASE 0.3f
#define CAM_STEPS 2
static void cam_ease(uint32_t now) {
    if (g_cam_snap || !now) {
        g_cam_x = (float)g_cam_tx; g_cam_y = (float)g_cam_ty;
        g_cam_snap = false; g_cam_moving = false; g_cam_ms = now;
        return;
    }
    if (now - g_cam_ms > 500) g_cam_ms = now - STEP_MS;                           // (back after a while: no catching up)
    int steps = (int)((now - g_cam_ms) / STEP_MS);
    g_cam_ms += (uint32_t)(steps * STEP_MS);
    if (steps > CAM_STEPS) steps = CAM_STEPS;                                      // (the time beyond is dropped: never a jump)
    for (int k = 0; k < steps; k++) { g_cam_x += ((float)g_cam_tx - g_cam_x) * CAM_EASE; g_cam_y += ((float)g_cam_ty - g_cam_y) * CAM_EASE; }
    if (fabsf((float)g_cam_tx - g_cam_x) < 0.5f) g_cam_x = (float)g_cam_tx;
    if (fabsf((float)g_cam_ty - g_cam_y) < 0.5f) g_cam_y = (float)g_cam_ty;
    g_cam_moving = g_cam_x != (float)g_cam_tx || g_cam_y != (float)g_cam_ty;
}

// The top left of a node's place, where the forces have it now (one of the voice's boxes: with the voice's).
static bool corner_of(const rack_t *r, int node, float *x, float *y) {
    const nav_ops_t *o = node >= NAV_VOICE ? ops_at(r, g_level, &g_fm) : NULL;
    const int at = node >= NAV_OP0 ? NAV_VOICE : node;
    if (!g_force.on[at] || (node >= NAV_OP0 && !o)) return false;
    *x = g_force.x[at] - g_force.hw; *y = g_force.y[at] - g_force.hh;
    if (o && node == NAV_VOICE) { *x += o->voice_x; *y += o->voice_y; }
    else if (o) { *x += o->x[node - NAV_OP0]; *y += o->y[node - NAV_OP0]; }
    return true;
}

static void layout(u8g2_t *g, const gui_style_t *st, const ui_ctx_t *c, gui_rect_t area, gui_rect_t *rect) {
    const int zoom = c->ui->map_zoom < ZOOM_MIN ? ZOOM_MIN : c->ui->map_zoom > ZOOM_MAX ? ZOOM_MAX : c->ui->map_zoom;
    const int focus = c->ui->rack_menu ? c->ui->map_menu - 1 : c->ui->row - 1;
    const bool f_ok = focus >= 0 && focus < NAV_NODES;
    float keep_x = 0, keep_y = 0;                                                  // a zoom: the cursor's node where it was on the screen
    const bool keep = g_force_set && zoom + 1 != g_level && f_ok && corner_of(c->rack, focus, &keep_x, &keep_y);
    if (keep) { keep_x -= g_cam_x; keep_y -= g_cam_y; }
    g_zoom = zoom;
    g_m = metrics(area, g_zoom);
    g_map_w = area.w - 2 * TILE_PAD;
    g_map_x = area.x + TILE_PAD;
    rect[E_INFO] = gui_rect(area.x, area.y + area.h - g_m.strip_h, area.w, g_m.strip_h);
    const int top = area.y + UI_MARKS_H;                                           // the map under the corner's cog and battery
    g_view = gui_rect(area.x, area.y, area.w, rect[E_INFO].y - area.y);            // (drawn up to the top: the cog and the marks cover
                                                                                   // their corners, a tile scrolled up keeps its title)
    g_map_y = top + 2;                                                             // (room for the cursor's outline)
    const int room = rect[E_INFO].y - 2 - g_map_y;                                 // the map's height on show (the outline under the lowest box)
    rect[E_COG] = gui_rect(area.x, area.y, COG_W, UI_MARKS_H);
    g_pie_area = gui_rect(area.x, top, area.w, rect[E_INFO].y - top);
    force_update(c, &g_m);
    float at_x, at_y;
    if (keep && corner_of(c->rack, focus, &at_x, &at_y)) {
        g_cam_x = at_x - keep_x; g_cam_y = at_y - keep_y;
        g_cam_tx = (int)lroundf(g_cam_x); g_cam_ty = (int)lroundf(g_cam_y);
    }
    const nav_graph_t *p = placed_graph(c), *gr = graph(c);
    if (!c->ui->rack_menu && f_ok && gr->node[focus].kind == NODE_NONE && p->node[focus].kind != NODE_NONE) {   // on a "+": the nearest node instead
        int best = -1, best_d = 0;
        for (int i = 0; i < NAV_NODES; i++) {
            if (gr->node[i].kind == NODE_NONE) continue;
            const int dx = p->node[i].x - p->node[focus].x, dy = p->node[i].y - p->node[focus].y, d = dx * dx + dy * dy;
            if (best < 0 || d < best_d) { best = i; best_d = d; }
        }
        if (best >= 0) c->ui->row = best + 1;
    }
    const int f = c->ui->rack_menu ? c->ui->map_menu - 1 : c->ui->row - 1;
    const bool on = f >= 0 && f < NAV_NODES && gr->node[f].kind != NODE_NONE;
    node_widths(c);
    gr = graph(c);
    int x0 = 1 << 14, x1 = -(1 << 14), y0 = 1 << 14, y1 = -(1 << 14);
    for (int i = 0; i < NAV_NODES; i++) {
        if (gr->node[i].kind == NODE_NONE) continue;
        const int in = i >= NAV_OP0 && g_node_w[i] ? (g_m.tile_w - g_node_w[i]) / 2 : 0;   // (an operator's narrower box)
        const int x = gr->node[i].x + in, y = gr->node[i].y;
        x0 = x < x0 ? x : x0; y0 = y < y0 ? y : y0;
        const int w = g_m.tile_w - 2 * in + (i == NAV_OUT ? reel_w(c->rack, g_level) : 0);
        x1 = x + w > x1 ? x + w : x1; y1 = y + g_m.tile_h > y1 ? y + g_m.tile_h : y1;
    }
    if (x1 > x0) {
        follow(&g_cam_tx, x0, x1, g_map_w, on, on ? gr->node[f].x : 0, g_m.tile_w + (f == NAV_OUT ? reel_w(c->rack, g_level) : 0));
        follow(&g_cam_ty, y0, y1, room, on, on ? gr->node[f].y : 0, g_m.tile_h);
    }
    cam_ease(c->ui->now_ms);
    g_scroll_x = (int)lroundf(g_cam_x);
    g_scroll = (int)lroundf(g_cam_y);
    for (int i = 0; i < NAV_NODES; i++) {
        const gui_rect_t t = tile_at(gr, i);
        const bool in_view = t.y + t.h > g_view.y && t.y < g_view.y + g_view.h && t.x + t.w > area.x && t.x < area.x + area.w;   // (cut at every edge)
        rect[i] = gr->node[i].kind != NODE_NONE && in_view ? t : gui_rect(0, 0, 0, 0);
    }
    // the menu: its items that apply, stacked in a box over the map (a list: it scrolls on a short screen)
    const int h = gui_row_h(g, st) + 2, x = area.x + (area.w - MENU_W) / 2;
    int y = area.y + UI_MARKS_H + 3, n = 0;
    for (int i = E_M0; i < E_M0 + N_ITEMS; i++) {
        ui_ctx_t ix = *c;
        ix.arg = item_arg(i);
        if (c->ui->rack_menu && item_enabled(&ix)) { rect[i] = gui_rect(x, y, MENU_W, h); y += h + 1; n++; }
        else rect[i] = gui_rect(0, 0, 0, 0);
    }
    const int bh = n * (h + 1) + 5;
    g_menu_box = n ? gui_rect(x - 3, area.y + UI_MARKS_H, MENU_W + 6, bh < area.h - UI_MARKS_H ? bh : area.h - UI_MARKS_H) : gui_rect(0, 0, 0, 0);
}

#define NODE(i) [i] = {"", EL_BUTTON, 0, 0, 1, NULL, NULL, node_activate, tile_draw, node_enabled, NULL, i, 0, {0}}
#define N4(i) NODE(i), NODE(i + 1), NODE(i + 2), NODE(i + 3)
#define ITEM_F(i, kind, arg, f) [E_M0 + (i)] = {"", kind, 0, 0, 1, item_value, item_adjust, item_activate, item_draw, item_enabled, NULL, arg, \
                                        EF_HIDE_WHEN_DISABLED | EF_SCROLL | (f), {0}}
#define ITEM(i, kind, arg) ITEM_F(i, kind, arg, 0)
static const el_def_t elements[E_COUNT] = {
    N4(0), N4(4), N4(8), N4(12), N4(16), N4(20), NODE(NAV_OUT), NODE(NAV_PLUSM), NODE(NAV_PLUS_MOD), NODE(NAV_VOICE),
    N4(NAV_OP0), NODE(NAV_OP0 + 4), NODE(NAV_OP0 + 5),
    [E_INFO] = {"", EL_VALUE, 0, 0, 1, NULL, NULL, NULL, strip_draw, NULL, NULL, 0, EF_STATIC, {0}},
    ITEM(0, EL_BUTTON, MAP_EDIT), ITEM(1, EL_DIRECT, MAP_PATCH), ITEM(2, EL_DIRECT, MAP_ALGO), ITEM_F(3, EL_DIRECT, MAP_INIT, EF_PUSH),
    ITEM(4, EL_DIRECT, MAP_STACK), ITEM_F(5, EL_DIRECT, MAP_LP, EF_PUSH), ITEM_F(6, EL_DIRECT, MAP_MUTE, EF_PUSH),
    ITEM(7, EL_BUTTON, MAP_COPY), ITEM_F(8, EL_DIRECT, MAP_PASTE, EF_PUSH), ITEM_F(9, EL_DIRECT, MAP_REMOVE, EF_PUSH),
    ITEM(10, EL_DIRECT, MAP_INSERT), ITEM(11, EL_DIRECT, MAP_ADDMOD), ITEM(12, EL_BUTTON, MAP_CONNECT), ITEM(13, EL_BUTTON, MAP_AUDIO),
    ITEM(14, EL_DIRECT, MAP_K0), ITEM(15, EL_DIRECT, MAP_KI0), ITEM(16, EL_DIRECT, MAP_K0 + 1), ITEM(17, EL_DIRECT, MAP_KI0 + 1),
    ITEM(18, EL_DIRECT, MAP_K0 + 2), ITEM(19, EL_DIRECT, MAP_KI0 + 2), ITEM(20, EL_DIRECT, MAP_K0 + 3),
    ITEM(21, EL_DIRECT, MAP_KI0 + 3), ITEM(22, EL_DIRECT, MAP_K0 + 4), ITEM(23, EL_DIRECT, MAP_KI0 + 4),
    ITEM(24, EL_DIRECT, MAP_K0 + 5), ITEM(25, EL_DIRECT, MAP_KI0 + 5), ITEM(26, EL_DIRECT, MAP_K0 + 6),
    ITEM(27, EL_DIRECT, MAP_KI0 + 6), ITEM(28, EL_DIRECT, MAP_K0 + 7), ITEM(29, EL_DIRECT, MAP_KI0 + 7),
    ITEM(30, EL_DIRECT, MAP_K0 + 8), ITEM(31, EL_DIRECT, MAP_KI0 + 8), ITEM(32, EL_DIRECT, MAP_K0 + 9),
    ITEM(33, EL_DIRECT, MAP_KI0 + 9), ITEM(34, EL_VALUE, MAP_PARA), ITEM(35, EL_VALUE, MAP_PENV), ITEM(36, EL_BUTTON, MAP_UNLINK),
    ITEM(37, EL_BUTTON, MAP_DELETE), ITEM(38, EL_DIRECT, MAP_FPRM), ITEM(39, EL_DIRECT, MAP_FDPTH), ITEM(40, EL_DIRECT, MAP_CPRM),
    ITEM(41, EL_DIRECT, MAP_CPORT), ITEM(42, EL_DIRECT, MAP_CAMT),
    [E_COG] = {"", EL_BUTTON, 0, 0, 1, NULL, NULL, cog_activate, cog_draw, cog_enabled, NULL, 0, 0, {0}},
};
_Static_assert(RACK_MAX == 24 && NAV_NODES == RACK_MAX + 10, "N4 x 6 covers the module nodes, then the OUT, the two +, the voice, its boxes");
_Static_assert(N_ITEMS == 43 && OUT_MAX == 10 && E_COG == E_M0 + N_ITEMS && E_COUNT == E_COG + 1, "the menu: Edit, Patch, Algo, Init, Stack, Lowpass, Mute, Copy, Paste, Remove, Insert, Add mod, Mod to, Audio to, 10 cables each with its In, Para, Env trig, Disconnect all, Delete, Prm, Dpth, Prm, In, Dpth/Lvl");

const screen_def_t scr_map_screen = {elements, E_COUNT, false, false, layout, map_back, NULL, draw_extra, node_move, true};

