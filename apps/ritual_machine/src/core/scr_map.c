// The RACK tab of the menu: the rack as a map of nodes (apps/ritual_machine/docs/UI.md section 15.3, level L0; ADR-054: the rack is a
// graph, its map lays it out by itself: nav_graph.h).
//
//   joystick       to the nearest node on that side of the screen (nav_graph.h: nav_move)
//   push           the node's menu, the same at every zoom: Edit (the node's page: scr_node.c), Insert and Add mod (left / right the type, a
//                  push adds it), Mod to, Audio to (then a push on the target), a row per cable out of it (left / right its level or depth, a
//                  push removes it), Para, Env trig, Disconnect all, Delete; on a "+" Insert (the end of the signal) or Add mod (among the
//                  modulators); on FM's, Strings' or the Input's voice Edit (its page), Insert, Audio to and its cables. Back closes it;
//                  Back never deletes (ADR-046)
// Adding (the user, 2026-12-04): Insert puts the new module on the graph at once and the joystick moves it from place to place, before and
// after the nodes; a push leaves it there, Back takes it out. A source goes nowhere yet: its Audio to chooses right away. Add mod on a
// module modulates it, its Prm and Dpth right away; on the modulators' "+" its Mod to chooses the module first.
// The edits are the rack's (rack_dirty: applied at once; a level or a depth is a live value); the map follows them.
// The screen has no top bar (screen_def_t.no_header): the battery and the marks are in its corner.
//
// A declarative screen (see ui_screen.h) with its own joystick move (`move`):
//   - the nodes are elements 0..NAV_NODES-1, element i = node i of nav_graph.h (slot i, the OUT, the two "+", the voice), placed by layout()
//     where they float (nav_place: in layers down the signal, pulled by their cables, never overlapping); the strip under the map is a
//     static widget; the menu's items follow, stacked in a box over the map;
//   - a node is a tile (core/ui_widgets.h): its family's band, its name, its main value as a bar; the cursor outlines it;
//   - audio cables are solid, modulation cables dashed (dotted in one colour), straight runs with elbows in the gaps between the tiles;
//   - the strip names the selected node and its ports, so a cable is read without opening the module.
// Two sizes: a tall screen (an area of 140 px or more: 128 x 160) has 28 x 14 tiles 4 px apart and a three-line strip with the ports as chips;
// a short one (128 x 128) 28 x 12 tiles 4 x 3 px apart and a two-line strip. A map taller than the room shows the part around the cursor.
// Zoom (ACT_ZOOM, ui->map_zoom; the user's idea, 2026-11-18): 0 the tiles; 1 the same map three times as wide (84 px tiles, 12 px apart:
// the room for the cables), each tile its name, its type and its values as bars, the map scrolling sideways to keep the cursor in view;
// -1 and -2 the graph zoomed out: small rounded nodes, a module's colour and number (no "+"), which spawn where zoom 0's tiles were and
// float into a graph pulled by their cables (core/nav_force.h: audio, FM and pitch strongly, the other modulations weakly), the screen
// drawing each step (synth_ui_map_animating); straight cables from centre to centre. No walls: the graph grows as big as it needs and the
// view scrolls over it both ways, following the cursor (a graph that fits is centred). The menu is the same there (the user, 2026-12-01).
#include "core/ui_screen.h"
#include "core/ui_widgets.h"
#include "core/nav_graph.h"
#include "core/nav_force.h"
#include "hal/hal_mem.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

// The menu's items (an element's arg): the node's (any zoom), a cable just made; MAP_K0 + k the module's cable k out.
enum { MAP_EDIT = 100, MAP_INSERT, MAP_ADDMOD, MAP_CONNECT, MAP_AUDIO, MAP_PARA, MAP_PENV, MAP_UNLINK, MAP_DELETE, MAP_FPRM, MAP_FDPTH,
       MAP_CPRM, MAP_CAMT, MAP_K0 = 120 };
#define OUT_MAX     (RACK_AUDIO_MAX + RACK_MOD_MAX)
// ... in their order on screen
static const int k_items[] = {MAP_EDIT, MAP_INSERT, MAP_ADDMOD, MAP_CONNECT, MAP_AUDIO,
                              MAP_K0, MAP_K0 + 1, MAP_K0 + 2, MAP_K0 + 3, MAP_K0 + 4, MAP_K0 + 5, MAP_K0 + 6, MAP_K0 + 7, MAP_K0 + 8, MAP_K0 + 9,
                              MAP_PARA, MAP_PENV, MAP_UNLINK, MAP_DELETE, MAP_FPRM, MAP_FDPTH, MAP_CPRM, MAP_CAMT};
#define N_ITEMS ((int)(sizeof k_items / sizeof k_items[0]))
enum { E_INFO = NAV_NODES, E_M0, E_COUNT = E_M0 + 23 };
// ui->map_act: the node's menu open; a cable choosing its target (modulation, audio); a first target's Prm / Dpth; a cable's own; Insert
// placing the new module
enum { MAP_ACT_NONE, MAP_ACT_MENU, MAP_ACT_PICK, MAP_ACT_PARAM, MAP_ACT_PICK_AUDIO, MAP_ACT_CABLE, MAP_ACT_PLACE };

#define TILE_PAD 2                       // the margin left and right of the map (the cursor's outline is 2 px outside a tile)
#define MENU_W   96
#define ZOOM_MIN (-2)
#define ZOOM_MAX 1
typedef struct { int tile_w, tile_h, gap_x, gap_y, strip_h; bool tall; } metrics_t;
static metrics_t metrics(gui_rect_t area, int zoom) {
    const bool tall = area.h >= 140;
    if (zoom > 0) return tall ? (metrics_t){84, 30, 12, 10, 22, true} : (metrics_t){84, 23, 12, 8, 21, false};     // (3 x the pitch across)
    if (zoom == -1) return (metrics_t){24, 16, 0, 0, tall ? 22 : 21, tall};                                         // (a node; no grid)
    if (zoom < -1) return (metrics_t){12, 8, 0, 0, tall ? 22 : 21, tall};                                           // (half of -1's)
    return tall ? (metrics_t){28, 14, 4, 4, 22, true} : (metrics_t){28, 12, 4, 3, 21, false};
}
static gui_rect_t g_menu_box;            // the menu's box (layout -> strip_draw, which paints it before the items)
static metrics_t g_m = {28, 14, 4, 4, 32, true}, g_m0 = {28, 14, 4, 4, 32, true};   // the sizes in use and those of zoom 0 (layout -> graph, draw_extra)
static metrics_t g_m1 = {24, 16, 0, 0, 32, true};                                     // ... and of zoom -1, the force graph's own (-2 is it at half size)
#define HALF 0.5f                                                                     // zoom -2: the graph of -1 at half its size, about the room's middle
static int g_zoom, g_map_w = 128 - 2 * TILE_PAD, g_map_x, g_map_y, g_scroll, g_scroll_x;
static int g_top;                        // the map lower by this much: its first layer out from under the corner's battery
static nav_force_t g_force;              // zoomed out: where the nodes float (layout -> graph)

static bool on_graph(const nav_node_t *n) { return n->kind != NODE_NONE && n->kind != NODE_PLUS; }   // (zoomed out)
static bool has_page(const nav_node_t *n) { return n->kind == NODE_VOICE; }                            // (the synth's own: a push opens it)

// The graph of the rack on show, its nodes floating (nav_place). The graph is rebuilt at every use (24 modules: cheap, and nothing to keep
// in step with the rack); its layout is only worked out again when the graph or the sizes changed. Zoom 1 is zoom 0's layout spread out:
// three times across (the pitch of 84 px tiles 12 px apart), each row at its own height. Zoomed out: the nodes where the force graph has
// them (a node's top left from its centre), the "+" off the map.
static bool g_moved;                     // (the last placed() worked the layout out again)
static const nav_graph_t *placed_graph(const ui_ctx_t *c) {
    static nav_graph_t built, placed;
    static nav_metrics_t at;
    static bool have;
    nav_graph_t fresh;
    nav_build(&fresh, c->rack);
    const nav_metrics_t m = {g_map_w, g_m0.tile_w, g_m0.tile_h, g_m0.gap_x, g_m0.gap_y};
    g_moved = !have || memcmp(&fresh, &built, sizeof fresh) != 0 || memcmp(&m, &at, sizeof m) != 0;
    if (g_moved) {
        built = fresh; placed = fresh; at = m; have = true;
        nav_place(&placed, &m);
    }
    return &placed;
}

static const nav_graph_t *graph(const ui_ctx_t *c) {
    static nav_graph_t wide, floating;
    static metrics_t at_wide;
    const nav_graph_t *p = placed_graph(c);
    const bool moved = g_moved;
    if (g_zoom == 0) return p;
    if (g_zoom < 0) {
        floating = *p;
        floating.height = 0;
        for (int i = 0; i < NAV_NODES; i++) {
            nav_node_t *n = &floating.node[i];
            if (!on_graph(n) || !g_force.on[i]) { n->kind = NODE_NONE; continue; }
            const float s = g_zoom < -1 ? HALF : 1.0f, x = g_force.cx + (g_force.x[i] - g_force.cx) * s,
                        y = g_force.cy + (g_force.y[i] - g_force.cy) * s;
            n->x = (int16_t)(x - (float)g_m.tile_w / 2 + 0.5f);
            n->y = (int16_t)(y - (float)g_m.tile_h / 2 + 0.5f);
        }
        return &floating;
    }
    if (moved || memcmp(&g_m, &at_wide, sizeof g_m) != 0) {
        const int across = (g_m.tile_w + g_m.gap_x) / (g_m0.tile_w + g_m0.gap_x), down0 = g_m0.tile_h + g_m0.gap_y, down = g_m.tile_h + g_m.gap_y;
        wide = *p;
        at_wide = g_m;
        wide.height = 0;
        for (int i = 0; i < NAV_NODES; i++) {
            if (wide.node[i].kind == NODE_NONE) continue;
            wide.node[i].x = (int16_t)(p->node[i].x * across);
            wide.node[i].y = (int16_t)((p->node[i].y + down0 / 2) / down0 * down);
            if (wide.node[i].y + g_m.tile_h > wide.height) wide.height = wide.node[i].y + g_m.tile_h;
        }
    }
    return &wide;
}

// A cable choosing its target stops (Back, a zoom); the popup says so.
static void pick_cancel(synth_ui_t *ui) {
    ui->map_act = MAP_ACT_NONE;
    ui->map_src = 0;
    snprintf(ui->rack_msg, sizeof ui->rack_msg, "Connect cancelled");
}

static bool picking(const synth_ui_t *ui);
static bool map_on_show(const synth_ui_t *ui) {
    return ui->in_rack && (ui->menu_tab == TAB_RACK || ui->menu_tab == TAB_MAP) && !ui->map_at && !ui->rack_menu;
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

/* ---------------- zoomed out: the force graph (core/nav_force.h) ---------------- */

static uint32_t g_force_edges;           // ... its cables (edges_key)
static bool g_force_set;                 // the graph is set going; false: the next zoom out spawns it again (and lays it out anew)
static uint8_t g_force_key[NAV_NODES];   // what each of its nodes is: a module's number, KEY_OUT, KEY_VOICE (a slot's index moves on a delete)
static uint32_t g_force_ms;              // the clock at its last step
#define KEY_VOICE 254
#define KEY_OUT 255
#define STEP_MS 16                       // a step every 16 ms (about 60 a second, whatever the frame rate)

// A cable's length at rest (zoom -1's units: -2 shows it at half size), whatever the rack: the graph takes the room it needs and the screen
// scrolls over it; the push between nodes goes with its square.
#define REST 31.0f
#define PUSH (0.26f * REST * REST)
static uint8_t key_of(const nav_graph_t *g, const rack_t *r, int i) {
    const nav_node_t *n = &g->node[i];
    return n->kind == NODE_MODULE ? r->slot[n->slot].id : n->kind == NODE_OUT ? KEY_OUT : n->kind == NODE_VOICE ? KEY_VOICE : 0;
}

static uint32_t edges_key(const nav_graph_t *g) {
    uint32_t h = 2166136261u;
    for (int e = 0; e < g->n_edges; e++) h = (((h ^ (uint8_t)g->edge[e].from) * 16777619u ^ (uint8_t)g->edge[e].to) * 16777619u ^ g->edge[e].kind) * 16777619u;
    return h;
}

// The cables as springs: audio, FM (an oscillator modulating) and a pitch modulation pull strongly, any other modulation weakly.
static void force_springs(const nav_graph_t *g, const rack_t *r) {
    g_force.n_springs = 0;
    g_force_edges = edges_key(g);
    for (int e = 0; e < g->n_edges; e++) {
        const nav_edge_t *ed = &g->edge[e];
        float k = NAV_STRONG;
        if (ed->kind == EDGE_MOD && ed->from < RACK_MAX && ed->to < RACK_MAX) {
            const rack_slot_t *s = &r->slot[ed->from];
            const depth_unit_t *u = s->type == MOD_MSEQ ? NULL : rack_depth_unit((module_type_t)r->slot[ed->to].type, s->tgt_param);
            k = s->type == MOD_OSC || (u && !strcmp(u->unit, "st")) ? NAV_STRONG : NAV_WEAK;
        }
        nav_force_spring(&g_force, ed->from, ed->to, k);
    }
}

// Before each frame zoomed out: the graph set going (each node where its tile was at zoom 0, the camera on zoom 0's view: `scroll0`, that
// map's scroll; anew each time the map zooms out from 0 or 1; -1 <-> -2 is the same graph at half size, at once), kept in step with the rack
// (a node keeps its place by what it is; one joining starts beside a node it is cabled to), then the steps the time since the last frame
// asks for (no clock, as in the tests: one a frame).
static int g_cam_x, g_cam_y;             // zoomed out: the view's top left on the graph (kept: it moves only as far as the cursor needs)
static void force_update(const ui_ctx_t *c, int scroll0) {
    if (g_zoom >= 0) { g_force_set = false; return; }
    const nav_graph_t *p = placed_graph(c);
    const rack_t *r = c->rack;
    if (!g_force_set) {
        float x0 = 1e9f, x1 = -1e9f, y0 = 1e9f, y1 = -1e9f;                       // the centre: the middle of zoom 0's map
        for (int i = 0; i < NAV_NODES; i++) {
            if (!on_graph(&p->node[i])) continue;
            const float x = (float)p->node[i].x + (float)g_m0.tile_w / 2, y = (float)p->node[i].y + (float)g_m0.tile_h / 2;
            x0 = x < x0 ? x : x0; x1 = x > x1 ? x : x1; y0 = y < y0 ? y : y0; y1 = y > y1 ? y : y1;
        }
        const float cx = x1 >= x0 ? (x0 + x1) / 2 : (float)g_map_w / 2, cy = y1 >= y0 ? (y0 + y1) / 2 : 0;
        const float unscale = g_zoom < -1 ? 1.0f / HALF : 1.0f;                    // (spawned straight into -2: where its tiles were there)
        nav_force_init(&g_force, cx, cy, (float)g_m1.tile_w / 2, (float)g_m1.tile_h / 2, REST, PUSH);
        for (int i = 0; i < NAV_NODES; i++) {
            g_force_key[i] = key_of(p, r, i);
            const float x = (float)p->node[i].x + (float)g_m0.tile_w / 2, y = (float)p->node[i].y + (float)g_m0.tile_h / 2;
            if (on_graph(&p->node[i])) nav_force_put(&g_force, i, cx + (x - cx) * unscale, cy + (y - cy) * unscale);
        }
        force_springs(p, r);
        g_force_set = true;
        g_force_ms = c->ui->now_ms;
        g_cam_x = 0;
        g_cam_y = scroll0;
    }
    bool changed = edges_key(p) != g_force_edges;
    for (int i = 0; i < NAV_NODES && !changed; i++) changed = key_of(p, r, i) != g_force_key[i] || on_graph(&p->node[i]) != g_force.on[i];
    if (changed) {                                                                 // the rack changed under it
        const nav_force_t old = g_force;
        uint8_t old_key[NAV_NODES];
        memcpy(old_key, g_force_key, sizeof old_key);
        bool kept[NAV_NODES] = {false};
        for (int i = 0; i < NAV_NODES; i++) {
            g_force_key[i] = key_of(p, r, i);
            g_force.on[i] = false;
            if (!on_graph(&p->node[i])) continue;
            for (int j = 0; j < NAV_NODES; j++)
                if (old.on[j] && old_key[j] == g_force_key[i]) { nav_force_put(&g_force, i, old.x[j], old.y[j]); kept[i] = true; break; }
        }
        for (int i = 0; i < NAV_NODES; i++) {                                     // a new node: beside one it is cabled to, else in the middle
            if (!on_graph(&p->node[i]) || kept[i]) continue;
            float x = g_force.cx, y = g_force.cy;
            for (int e = 0; e < p->n_edges; e++) {
                const int o = p->edge[e].from == i ? p->edge[e].to : p->edge[e].to == i ? p->edge[e].from : -1;
                if (o >= 0 && kept[o]) { x = g_force.x[o] + 6; y = g_force.y[o] + 6; break; }
            }
            nav_force_put(&g_force, i, x, y);
        }
        force_springs(p, r);
        nav_force_go(&g_force);
    }
    const uint32_t now = c->ui->now_ms;
    int steps = 1;
    if (now) {
        if (now - g_force_ms > 500) g_force_ms = now - STEP_MS;                   // (back after a while: no catching up)
        steps = (int)((now - g_force_ms) / STEP_MS);
        g_force_ms += (uint32_t)(steps * STEP_MS);
    }
    for (int k = 0; k < steps; k++) nav_force_step(&g_force);
}

bool synth_ui_map_animating(const synth_ui_t *ui) {
    return ui->in_rack && (ui->menu_tab == TAB_RACK || ui->menu_tab == TAB_MAP) && !ui->map_at && ui->map_zoom < 0 && g_force_set &&
           g_force.moving;
}

static int item_arg(int e) { return e >= E_M0 && e < E_M0 + N_ITEMS ? k_items[e - E_M0] : 0; }
static int item_index(int arg) { for (int i = 0; i < N_ITEMS; i++) if (k_items[i] == arg) return i; return 0; }
static bool picking(const synth_ui_t *ui) { return ui->map_act == MAP_ACT_PICK || ui->map_act == MAP_ACT_PICK_AUDIO; }
static bool placing(const synth_ui_t *ui) { return ui->map_act == MAP_ACT_PLACE; }

/* ---------------- the nodes ---------------- */

static bool node_shown(const ui_ctx_t *c) {                    // (zoomed out: on the graph, a module just added too, which the next frame gives its place)
    return g_zoom < 0 ? on_graph(&placed_graph(c)->node[c->arg]) : graph(c)->node[c->arg].kind != NODE_NONE;
}
static bool node_enabled(const ui_ctx_t *c) {                  // (behind the menu they are drawn, not visited; a module being placed keeps the cursor)
    return !c->ui->rack_menu && node_shown(c) && (!placing(c->ui) || c->arg == c->ui->row - 1);
}

static bool item_enabled(const ui_ctx_t *c);
static int first_item(const ui_ctx_t *c) {
    for (int i = E_M0; i < E_COUNT; i++) { ui_ctx_t x = *c; x.arg = item_arg(i); if (item_enabled(&x)) return i; }
    return -1;
}

static void fit_type(const ui_ctx_t *c);
static void menu_close(const ui_ctx_t *c);

// The parameter a new modulation starts on: the first of that type a modulator can drive.
static int first_param(module_type_t t) {
    for (int p = 0; p < rack_param_count(t); p++) if (rack_depth_unit(t, p)) return p;
    return 0;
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
// Audio to: a push on a processor further down takes it, at level 1, then its Lvl row; refused (rack_audio_can) the popup says why.
// Mod to: its first target (then the rack's Prm and Dpth) or one more (then that cable's Prm and Dpth: rack_mod_can).
// From the voice (FM, Strings, Input): its routes become its own cables first (rack_voice_own), so the new one adds to them.
static void node_label(const ui_ctx_t *c, int node, char *out, int n);
static void pick_target(const ui_ctx_t *c) {
    synth_ui_t *ui = c->ui;
    const nav_node_t *n = &graph(c)->node[c->arg];
    const int src_node = ui->map_src - 1, src = src_node == NAV_VOICE ? RACK_VOICE : src_node;
    const bool audio = ui->map_act == MAP_ACT_PICK_AUDIO;
    const int to = n->kind == NODE_MODULE ? n->slot : audio && n->kind == NODE_OUT ? RACK_OUT : RACK_NONE;   // (audio: the OUT too)
    if (to == RACK_NONE) {
        char name[8];
        node_label(c, c->arg, name, sizeof name);
        snprintf(ui->rack_msg, sizeof ui->rack_msg, "%s takes no %s", name, audio ? "cable" : "modulation");
        return;
    }
    if (src == RACK_VOICE) rack_voice_own(c->rack);                     // (the sound does not change)
    if (audio ? !rack_audio_can(c->rack, src, to, 0, ui->rack_msg, sizeof ui->rack_msg)
              : !rack_mod_can(c->rack, src, to, ui->rack_msg, sizeof ui->rack_msg)) return;
    const bool is_first = !audio && rack_mod_targets(c->rack, src) == 0;
    if (audio ? !rack_audio_connect(c->rack, src, to, 0) : !rack_mod_connect(c->rack, src, to, first_param((module_type_t)c->rack->slot[to].type))) return;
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
    nav_place(&g, &(nav_metrics_t){g_map_w, g_m0.tile_w, g_m0.tile_h, g_m0.gap_x, g_m0.gap_y});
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
static void open_page(synth_ui_t *ui, int node) {
    ui->map_at = (uint8_t)(node + 1);
    ui->map_page = 0;
    ui->map_pick = false;
    ui->latched = false;
    ui->row = 5;                                               // the node page's first value row (scr_node.c: element 4)
}

// A push on a node: its menu (the same at every zoom; the voice's too: Edit is its page); while a cable chooses its target, the target.
static void node_activate(const ui_ctx_t *c) {
    const nav_node_t *n = &graph(c)->node[c->arg];
    synth_ui_t *ui = c->ui;
    if (picking(ui)) { pick_target(c); return; }
    if (placing(ui)) { place_end(ui, c->rack, true); return; }
    if (n->kind == NODE_NONE) return;
    ui->rack_menu = true;
    ui->map_menu = (uint8_t)(c->arg + 1);
    ui->map_act = MAP_ACT_MENU;
    fit_type(c);                                                 // (Insert's and Add mod's types: ones that node takes)
    const int first = first_item(c);
    if (first < 0) { menu_close(c); return; }
    ui->row = first + 1;
    ui->latched = false;
}

// The joystick: from node to node on the map; in the menu, up and down its items (left / right change a value: there is nowhere to go).
static int node_move(const ui_ctx_t *c, int cur, char dir) {
    if (placing(c->ui) && cur >= 0) { place_move(c, dir); return c->ui->row - 1; }
    if (!c->ui->rack_menu) return nav_move(graph(c), cur, dir);
    if (cur < E_M0) return first_item(c);
    if (dir == 'l' || dir == 'r') return cur;
    const int step = dir == 'd' ? 1 : -1;
    for (int i = cur + step; i >= E_M0 && i < E_COUNT; i += step) {
        ui_ctx_t x = *c;
        x.arg = item_arg(i);
        if (item_enabled(&x)) return i;
    }
    return cur;
}

static bool map_back(const ui_ctx_t *c) {
    if (picking(c->ui)) { pick_cancel(c->ui); return true; }
    if (placing(c->ui)) { place_end(c->ui, c->rack, false); return true; }
    if (!c->ui->rack_menu) return false;                       // (then up: the header, then out of the menu: ui_input.c)
    menu_close(c);
    return true;
}

static void node_label(const ui_ctx_t *c, int node, char *out, int n) {
    const nav_node_t *nd = &graph(c)->node[node];
    if (nd->kind == NODE_OUT) snprintf(out, (size_t)n, "OUT");
    else if (nd->kind == NODE_VOICE) snprintf(out, (size_t)n, "%s", synth_type_is_fm(c->rack->cfg.type) ? "FM" : synth_type_is_input(c->rack->cfg.type) ? "IN" : "STR");
    else if (nd->kind == NODE_PLUS) snprintf(out, (size_t)n, "+");
    else if (nd->kind == NODE_MODULE) rack_slot_name(c->rack, nd->slot, out, n);
    else out[0] = 0;
}

static ui_colour_t node_family(const ui_ctx_t *c, int node) {
    const nav_node_t *nd = &graph(c)->node[node];
    if (nd->kind == NODE_OUT) return UC_OUT;
    if (nd->kind == NODE_VOICE) return UC_SRC;
    if (nd->kind == NODE_PLUS) return UC_DIM;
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
static float main_value(const rack_slot_t *s) { const int i = main_index(s); return i >= 0 ? rack_mparam_norm(s, i) : -1.0f; }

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

bool synth_ui_node_has_page(const rack_t *rack, int node) {
    return (node >= 0 && node < rack->count) || (node == NAV_VOICE && voice_on_map(rack));
}

// The voice's values on its wide tile, R1..R3's (fixed: the rest is on its page). FM: Algo and Fb (an operator's values depend on the algorithm). Strings: Det, then the filter's Cut and Res (the voice LP can be off).
// Input: Lvl and Gain (the jack, the channel and Rec are choices: its page).
bool synth_ui_node_r_target(const rack_t *rack, int node, int k, macro_t *t) {
    if (k < 0 || k >= RACK_SHOWN || !synth_ui_node_has_page(rack, node) || node < RACK_MAX) return false;
    static const uint8_t str[RACK_SHOWN] = {P_STR_DETUNE, P_STR_FCUT, P_STR_FRES};
    static const uint8_t fm[RACK_SHOWN] = {DXG_ALGO, DXG_FB, 0}, in[RACK_SHOWN] = {P_IN_LEVEL, P_IN_GAIN, 0};
    if (synth_type_is_strings(rack->cfg.type)) *t = (macro_t){MACRO_GLOBAL, 0, str[k]};
    else if (synth_type_is_input(rack->cfg.type)) { if (k >= 2) return false; *t = (macro_t){MACRO_GLOBAL, 0, in[k]}; }
    else if (k < 2) *t = (macro_t){MACRO_FM, DX7_GLOBAL_OP, fm[k]};
    else return false;
    return true;
}

// The focus: the module the map's cursor is on (any zoom, no action under way), or the module whose node page is open. It stays when the
// map is left, for R1..R3 on every other screen.
int synth_ui_focus_slot(synth_ui_t *ui, const rack_t *rack) {
    int s = RACK_NONE;
    if (ui->in_rack && (ui->menu_tab == TAB_RACK || ui->menu_tab == TAB_MAP) && !ui->rack_menu) {
        if (ui->map_at) s = ui->map_at - 1;
        else if (ui->map_act == MAP_ACT_NONE) s = ui->row - 1;
    }
    if (s >= 0 && s < rack->count) ui->focus_id = rack->slot[s].id;
    else if (s == NAV_VOICE && voice_on_map(rack)) ui->focus_id = SYNTH_UI_FOCUS_VOICE;
    return ui->focus_id && ui->focus_id < SYNTH_UI_FOCUS_VOICE ? rack_find(rack, ui->focus_id) : RACK_NONE;
}

int synth_ui_focus_target(synth_ui_t *ui, const rack_t *rack, int k, macro_t *t) {
    const int slot = synth_ui_focus_slot(ui, rack);
    const int node = ui->focus_id == SYNTH_UI_FOCUS_VOICE ? NAV_VOICE : -1;
    const int page = synth_ui_node_page_r_target(ui, rack, k, t);                  // its page is open: what the page shows
    if (page >= 0) return page;
    if (node >= 0 && synth_ui_node_has_page(rack, node)) return synth_ui_node_r_target(rack, node, k, t) ? 1 : 0;   // the voice
    if (slot < 0) return -1;
    int p[RACK_SHOWN];
    synth_ui_map_shown(rack, slot, p);
    if (k < 0 || k >= RACK_SHOWN || p[k] < 0) return 0;
    *t = (macro_t){MACRO_MODULE, rack->slot[slot].id, (uint16_t)p[k]};
    return 1;
}

/* ---------------- drawing ---------------- */

static gui_rect_t g_view;                // the map's part of the screen (layout -> tile_draw: zoomed out, a node cut at its edges)
static void tile_draw(u8g2_t *g, const gui_style_t *st, const ui_ctx_t *c, gui_rect_t r, bool focused, bool latched) {
    (void)st; (void)latched;
    if (r.w <= 0 || r.h <= 0) return;                           // not in the part of the map on show
    const nav_node_t *n = &graph(c)->node[c->arg];
    char name[8];
    node_label(c, c->arg, name, sizeof name);
    const bool selected = focused || (c->ui->rack_menu && c->ui->map_menu == c->arg + 1);     // (the node the menu is open on)
    const bool modulator = n->kind == NODE_MODULE && n->col >= 2;
    if (g_zoom < 0) {                                          // a small node: its colour and its number
        char label[8];
        if (n->kind == NODE_MODULE) snprintf(label, sizeof label, "%d", c->rack->slot[n->slot].id);
        else if (g_zoom < -1) snprintf(label, sizeof label, "%.1s", name);   // (M, O, A, F, S)
        else snprintf(label, sizeof label, "%s", name);
        u8g2_SetClipWindow(g, g_view.x, g_view.y, g_view.x + g_view.w, g_view.y + g_view.h);   // (a node at the view's edge: cut there)
        uw_node(g, r, label, node_family(c, c->arg), selected, g_zoom < -1 || n->kind != NODE_MODULE);
        u8g2_SetMaxClipWindow(g);
        return;
    }
    if (g_zoom > 0) {
        uw_bar_t bar[RACK_SHOWN];
        char lbl[RACK_SHOWN][8];
        int k = 0;
        const char *kind = "";
        if (n->kind == NODE_MODULE) {                          // its values (synth_ui_map_shown), each in the colour of the R knob that drives it
            static const ui_colour_t knob_col[RACK_SHOWN] = {UC_R1, UC_R2, UC_R3};
            const rack_slot_t *s = &c->rack->slot[n->slot];
            const module_type_t t = (module_type_t)s->type;
            kind = rack_type_name(t);
            snprintf(name, sizeof name, "%d", s->id);                // (the number alone, the type beside it in grey)
            int p[RACK_SHOWN];
            k = synth_ui_map_shown(c->rack, n->slot, p);
            for (int i = 0; i < k; i++) {
                snprintf(lbl[i], sizeof lbl[i], "%s", p[i] >= 0 ? rack_slot_mparam_label(s, p[i]) : "");
                const float v = p[i] < 0 ? -1.0f : p[i] == rack_depth_index(t) ? rack_depth_norm(c->rack, n->slot) : rack_mparam_norm(s, p[i]);
                float knob = -1.0f;                                  // the focused module: R1..R3 drive it; not caught yet, a tick
                if (p[i] >= 0 && s->id == c->ui->focus_id && synth_ui_r_knob_caught(c->ui, c->rack, i, &knob)) knob = -1.0f;
                bar[i] = (uw_bar_t){lbl[i], v, knob_col[i], knob};
            }
        } else if (has_page(n)) {                              // the voice's: what R1..R3 drive
            static const ui_colour_t knob_col[RACK_SHOWN] = {UC_R1, UC_R2, UC_R3};
            const bool on = c->ui->focus_id == SYNTH_UI_FOCUS_VOICE;
            kind = synth_type_is_fm(c->rack->cfg.type) ? "FM synth" : synth_type_is_input(c->rack->cfg.type) ? "input" : "strings";
            macro_t t;
            for (; k < RACK_SHOWN && synth_ui_node_r_target(c->rack, c->arg, k, &t); k++) {
                synth_ui_target_short(c->rack, &t, lbl[k], sizeof lbl[k]);
                float knob = -1.0f;                                  // focused: R1..R3 drive them; not caught yet, a tick
                if (on && synth_ui_r_knob_caught(c->ui, c->rack, k, &knob)) knob = -1.0f;
                bar[k] = (uw_bar_t){lbl[k], synth_ui_target_peek(c->params, c->seq, c->rack, &t), on ? knob_col[k] : UC_BG, knob};
            }
        } else if (n->kind == NODE_OUT) kind = "the output";
        else if (n->kind == NODE_PLUS) kind = "add a module";
        uw_tile_wide(g, r, name, kind, node_family(c, c->arg), bar, k, selected, modulator);
        return;
    }
    const float bar = n->kind == NODE_MODULE ? main_value(&c->rack->slot[n->slot]) : -1.0f;
    uw_tile(g, r, name, node_family(c, c->arg), bar, selected, modulator);
}

// A node's tile on the screen, whether or not it is in view (the cables are drawn from it; the clip window keeps them on the map). Zoom 1:
// a "+" and the OUT, which have no values, are one line high.
#define WIDE_LINE_H 12
static gui_rect_t tile_at(const nav_graph_t *gr, int i) {
    const bool line = g_zoom > 0 && (gr->node[i].kind == NODE_PLUS || gr->node[i].kind == NODE_OUT);
    return gui_rect(g_map_x + gr->node[i].x - g_scroll_x, g_map_y + g_top + gr->node[i].y - g_scroll, g_m.tile_w, line ? WIDE_LINE_H : g_m.tile_h);
}

// A Connect choosing: the cable to be, from its source to the cursor.
static void pick_wire(u8g2_t *g, const ui_ctx_t *c, const nav_graph_t *gr) {
    const int src = c->ui->map_src - 1, to = c->ui->row - 1;
    if (!picking(c->ui) || src < 0 || src >= NAV_NODES || to < 0 || to >= NAV_NODES || to == src ||
        gr->node[src].kind == NODE_NONE || gr->node[to].kind == NODE_NONE) return;
    const gui_rect_t a = tile_at(gr, src), b = tile_at(gr, to);
    uw_wire(g, a.x + a.w / 2, a.y + a.h / 2, b.x + b.w / 2, b.y + b.h / 2, UW_CABLE_GATE);
}

// The cables, under the tiles, as straight runs with elbows. Audio: out of the bottom of a tile, down its own column, then across just above
// the tile it feeds (so two paths meet in the gap over what they feed). Modulation (dashed): out of the modulator's side toward its target,
// straight across when they stand side by side, else across to the target's middle and then up or down to it.
static void draw_extra(u8g2_t *g, const gui_style_t *st, const ui_ctx_t *c, gui_rect_t area, const gui_rect_t *rect) {
    (void)st;
    const nav_graph_t *gr = graph(c);
    const int put = placing(c->ui) ? c->ui->row - 1 : -1;                          // (a module being placed: its cables dotted)
    const int tw = g_m.tile_w, th = g_m.tile_h;
    u8g2_SetClipWindow(g, area.x, area.y, area.x + area.w, rect[E_INFO].y);      // not over the strip
    if (g_zoom < 0) {                                                              // zoomed out: straight, centre to centre (under the nodes)
        for (int pass = 0; pass < 2; pass++)                                       // (the modulation over the audio)
            for (int e = 0; e < gr->n_edges; e++) {
                const nav_edge_t *ed = &gr->edge[e];
                if ((ed->kind == EDGE_MOD) != (pass == 1) || gr->node[ed->from].kind == NODE_NONE || gr->node[ed->to].kind == NODE_NONE) continue;
                const gui_rect_t a = tile_at(gr, ed->from), b = tile_at(gr, ed->to);
                uw_wire(g, a.x + a.w / 2, a.y + a.h / 2, b.x + b.w / 2, b.y + b.h / 2, ed->kind == EDGE_MOD ? UW_CABLE_MOD : ed->from == put || ed->to == put ? UW_CABLE_GATE : UW_CABLE_AUDIO);
            }
        pick_wire(g, c, gr);
        u8g2_SetClipWindow(g, area.x, area.y, area.x + area.w, area.y + area.h);
        return;
    }
    for (int e = 0; e < gr->n_edges; e++) {
        if (gr->edge[e].kind != EDGE_AUDIO) continue;
        const gui_rect_t a = tile_at(gr, gr->edge[e].from), b = tile_at(gr, gr->edge[e].to);
        const int ax = a.x + tw / 2, ay = a.y + a.h, bx = b.x + tw / 2, by = b.y - 1;
        const uw_cable_t kind = gr->edge[e].from == put || gr->edge[e].to == put ? UW_CABLE_GATE : UW_CABLE_AUDIO;
        if (ax == bx) { uw_line(g, ax, ay, ax, by, kind); continue; }
        const int my = by - g_m.gap_y / 2;
        uw_line(g, ax, ay, ax, my, kind);
        uw_line(g, ax, my, bx, my, kind);
        uw_line(g, bx, my, bx, by, kind);
    }
    for (int e = 0; e < gr->n_edges; e++) {
        if (gr->edge[e].kind != EDGE_MOD) continue;
        const gui_rect_t m = tile_at(gr, gr->edge[e].from), t = tile_at(gr, gr->edge[e].to);
        const bool left = t.x < m.x;                                               // the target is on the modulator's left
        const int mx = left ? m.x - 1 : m.x + tw, my = m.y + th / 2;
        bool blocked = false;                                                      // another tile between them on that row (a second modulator of one target)
        for (int i = 0; i < NAV_NODES && my >= t.y && my < t.y + th; i++) {
            if (gr->node[i].kind == NODE_NONE || i == gr->edge[e].from || i == gr->edge[e].to || gr->node[i].y != gr->node[gr->edge[e].from].y) continue;
            const int x = gr->node[i].x;
            if (left ? (x < gr->node[gr->edge[e].from].x && x > gr->node[gr->edge[e].to].x) : (x > gr->node[gr->edge[e].from].x && x < gr->node[gr->edge[e].to].x)) blocked = true;
        }
        if (blocked) {                                                             // around, through the gap under the row
            const int bx = m.x + tw / 2, gy = m.y + th + g_m.gap_y / 2 - 1, tx = t.x + tw / 2 + (left ? 4 : -4);
            uw_line(g, bx, m.y + th, bx, gy, UW_CABLE_MOD);
            uw_line(g, bx, gy, tx, gy, UW_CABLE_MOD);
            uw_line(g, tx, gy, tx, t.y + th, UW_CABLE_MOD);
        } else if (my >= t.y && my < t.y + th) {                                   // side by side: straight across
            uw_line(g, mx, my, left ? t.x + tw : t.x - 1, my, UW_CABLE_MOD);
        } else {
            const int tx = t.x + tw / 2 + (left ? 4 : -4);                         // (beside the audio cable through its middle)
            uw_line(g, mx, my, tx, my, UW_CABLE_MOD);
            uw_line(g, tx, my, tx, t.y > m.y ? t.y - 1 : t.y + th, UW_CABLE_MOD);
        }
    }
    pick_wire(g, c, gr);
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

static void add_item(cable_item_t *it, int *n, char dir, const rack_t *r, int slot, const char *other, int param_of) {
    if (*n >= CABLES_MAX) return;
    char name[8];
    if (other) snprintf(name, sizeof name, "%s", other); else rack_slot_name(r, slot, name, sizeof name);
    if (param_of >= 0) snprintf(it[*n], sizeof it[*n], "%c%s %s", dir, name, rack_param_name((module_type_t)r->slot[param_of >> 8].type, param_of & 255));
    else snprintf(it[*n], sizeof it[*n], "%c%s", dir, name);
    (*n)++;
}
#define PARAM_OF(target_slot, p) (((target_slot) << 8) | (p))

static void cables_of(const ui_ctx_t *c, int node, cable_item_t *au, int *na, cable_item_t *md, int *nm) {
    const nav_graph_t *gr = graph(c);
    const rack_t *r = c->rack;
    *na = *nm = 0;
    const nav_node_t *nd = &gr->node[node];
    if (nd->kind != NODE_MODULE) {                                                 // the OUT, the voice: their audio edges
        for (int e = 0; e < gr->n_edges; e++) {
            const nav_edge_t *ed = &gr->edge[e];
            if (ed->kind != EDGE_AUDIO || (ed->to != node && ed->from != node)) continue;
            const int o = ed->to == node ? ed->from : ed->to;
            char other[8];
            if (o >= RACK_MAX) node_label(c, o, other, sizeof other);
            add_item(au, na, ed->to == node ? '<' : '>', r, o < RACK_MAX ? o : 0, o >= RACK_MAX ? other : NULL, -1);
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
        if (e != RACK_NONE) add_item(au, na, into ? '<' : '>', r, e >= 0 ? e : 0, e >= 0 ? NULL : other, -1);
    }
    (void)gr;
    for (int j = 0; j < r->count; j++) {                                           // modulation in: first targets, the cables, a sequencer's lanes
        const rack_slot_t *m = &r->slot[j];
        if (j != slot && rack_can_target((module_type_t)m->type) && m->tgt_id == id) add_item(md, nm, '<', r, j, NULL, PARAM_OF(slot, m->tgt_param));
        if (m->type == MOD_MSEQ) {
            const ms_pattern_t *p = rack_ms_const(r, j);
            for (int l = 0; p && l < MS_LANES; l++) if (p->lane[l].tgt_id == id) add_item(md, nm, '<', r, j, NULL, PARAM_OF(slot, p->lane[l].tgt_param));
        }
    }
    for (int k = 0; k < r->n_cables; k++)
        if (r->cable[k].kind == CABLE_MOD && r->cable[k].to == id && rack_find(r, r->cable[k].from) != RACK_NONE)
            add_item(md, nm, '<', r, rack_find(r, r->cable[k].from), NULL, PARAM_OF(slot, r->cable[k].param));
    const int ti = r->slot[slot].tgt_id ? rack_find(r, r->slot[slot].tgt_id) : RACK_NONE;    // out: its first target, its cables
    if (rack_can_target((module_type_t)r->slot[slot].type) && ti != RACK_NONE) add_item(md, nm, '>', r, ti, NULL, PARAM_OF(ti, r->slot[slot].tgt_param));
    for (int k = 0; k < r->n_cables; k++) {
        const int t = r->cable[k].kind == CABLE_MOD && r->cable[k].from == id ? rack_find(r, r->cable[k].to) : RACK_NONE;
        if (t != RACK_NONE) add_item(md, nm, '>', r, t, NULL, PARAM_OF(t, r->cable[k].param));
    }
}

static void plus_text(int node, char *l1, char *l2, int n) {
    snprintf(l1, (size_t)n, "+ %s", node == NAV_PLUSM ? "the end, before OUT" : "a modulator");
    snprintf(l2, (size_t)n, "push: which one");
}

#define PLACE_HINT "stick: move  push: here"
static void strip_draw(u8g2_t *g, const gui_style_t *st, const ui_ctx_t *c, gui_rect_t r, bool focused, bool latched) {
    (void)focused; (void)latched;
    const synth_ui_t *ui = c->ui;
    const int node = ui->rack_menu ? ui->map_menu - 1 : ui->row - 1;
    const nav_graph_t *gr = graph(c);
    const rack_t *rk = c->rack;
    uw_panel(g, r);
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
    if (node < 0 || node >= NAV_NODES || gr->node[node].kind == NODE_NONE) {
        uw_text(g, r.x + 3, r.y + 2 + u8g2_GetAscent(g), "push: a node's menu", UC_DIM);
    } else {
        const nav_node_t *nd = &gr->node[node];
        const ui_colour_t fam = node_family(c, node);
        const int rh = gui_row_h(g, st), asc = u8g2_GetAscent(g);
        char l1[40], l2[40] = "", in[16], out[16], mod[16];
        if (nd->kind == NODE_OUT) snprintf(l1, sizeof l1, "OUT");
        else if (nd->kind == NODE_VOICE) snprintf(l1, sizeof l1, "%s", synth_type_is_fm(rk->cfg.type) ? "FM: patch, operators" : synth_type_is_input(rk->cfg.type) ? "Input: jack, gain, level" : "Strings: the voices");
        else if (nd->kind == NODE_PLUS) plus_text(node, l1, l2, sizeof l1);
        else rack_describe(rk, nd->slot, l1, sizeof l1);
        ports(c, node, in, out, mod, sizeof in);
        u8g2_SetClipWindow(g, r.x, r.y + 1, r.x + r.w, r.y + r.h);
        const bool tall = g_m.tall;                                                 // (the tall strip: its cables only)
        if (tall && nd->kind != NODE_PLUS) {
            cable_item_t au[CABLES_MAX], md[CABLES_MAX];
            int na, nm;
            cables_of(c, node, au, &na, md, &nm);
            cable_line(g, r.x + 3, r.y + 2 + asc, r.w - 6, au, na, "no audio", UC_TEXT);
            if (placing(ui)) uw_text(g, r.x + 3, r.y + 3 + rh + asc, PLACE_HINT, UC_GATE);
            else cable_line(g, r.x + 3, r.y + 3 + rh + asc, r.w - 6, md, nm, "no modulation", UC_MOD);   // (1 px lower: the chips apart)
            u8g2_SetMaxClipWindow(g);
            goto menu_box;
        }
        if (ui_colour(g)) ui_fill(g, r.x + 3, r.y + 3, 5, 5, fam);
        else u8g2_DrawBox(g, r.x + 3, r.y + 3, 5, 5);
        uw_marquee(g, r.x + 11, r.y + 2 + asc, r.w - 14, l1, UC_TEXT, true);         // (the selected node: a long one slides)
        if (placing(ui)) {
            uw_text(g, r.x + 3, r.y + 2 + rh + asc, PLACE_HINT, UC_DIM);
        } else if (nd->kind == NODE_PLUS) {
            uw_text(g, r.x + 3, r.y + 2 + rh + asc, l2, UC_DIM);
        } else {
            if (nd->kind == NODE_MODULE && nd->col < 2) snprintf(l2, sizeof l2, "in %s  out %s", in, out);
            else if (nd->kind == NODE_VOICE) snprintf(l2, sizeof l2, "its cables: the effects");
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
static bool edit_enabled(const ui_ctx_t *c) { return menu_on(c) && menu_end(c) != RACK_NONE && !c->rack->fx; }
static void edit_activate(const ui_ctx_t *c) {
    const int node = menu_end(c) != RACK_NONE ? menu_node(c) : -1;
    menu_close(c);
    if (node >= 0) open_page(c->ui, node);
}

// Insert and Add mod: left / right the type, a push adds it. Insert offers what the signal takes: a processor (then its place, moved by the
// joystick: place_start; on the end's "+" the end of the signal, rack_append) or, for the Modular type, a source (it goes nowhere yet: its
// Audio to chooses, from this node). On an audio module, OUT, the voice, the end's "+". Add mod: a modulator of this module, its Prm and Dpth
// then; on the modulators' "+" any of them, its Mod to choosing the module (a motion sequencer: its lanes' page).
static bool is_source(module_type_t t) { return rack_is_audio(t) && !rack_is_processor(t); }
static bool add_fits(const ui_ctx_t *c, int t) { return rack_can_insert(c->rack, c->rack->count, 0, (module_type_t)t); }
static bool insert_fits(const ui_ctx_t *c, int t) {
    const int node = menu_node(c), end = end_of(node);
    if (!add_fits(c, t) || !rack_is_audio((module_type_t)t)) return false;
    if (node == NAV_PLUSM || is_source((module_type_t)t)) return true;
    return end != RACK_NONE && (rack_insert_fits(c->rack, end, true, (module_type_t)t) || rack_insert_fits(c->rack, end, false, (module_type_t)t));
}
static bool mod_fits(const ui_ctx_t *c, int t) {
    if (!add_fits(c, t) || !rack_is_modulator((module_type_t)t)) return false;
    return menu_node(c) == NAV_PLUS_MOD || rack_can_target((module_type_t)t);
}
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
    return (node == NAV_PLUSM || node == NAV_OUT || menu_end(c) == RACK_VOICE || (slot >= 0 && rack_slot_is_audio(c->rack, slot))) &&
           insert_fits(c, c->ui->rack_type);
}
static bool addmod_enabled(const ui_ctx_t *c) {
    const int slot = menu_slot(c);
    if (!menu_on(c) || c->rack->fx || c->rack->count >= RACK_MAX) return false;
    return (menu_node(c) == NAV_PLUS_MOD || (slot >= 0 && rack_param_count((module_type_t)c->rack->slot[slot].type) > 0)) && mod_fits(c, c->ui->mod_type);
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
    if (node != NAV_PLUSM) { if (!place_start(c, node)) no_room(c, t); return; }
    const int m = rack_append(r, t);
    if (m == RACK_NONE) { no_room(c, t); return; }
    c->ui->rack_dirty = true;
    menu_close(c);
    c->ui->row = m + 1;                                          // the cursor on the new module
}

static void addmod_activate(const ui_ctx_t *c) {
    synth_ui_t *ui = c->ui;
    rack_t *r = c->rack;
    const module_type_t t = (module_type_t)ui->mod_type;
    const int to = menu_slot(c), m = rack_add(r, t);
    if (m == RACK_NONE) { no_room(c, t); return; }
    if (to >= 0) {                                               // of this module
        if (!rack_mod_can(r, m, to, ui->rack_msg, sizeof ui->rack_msg) ||
            !rack_mod_connect(r, m, to, first_param((module_type_t)r->slot[to].type))) { rack_delete(r, m); return; }
        ui->rack_dirty = true;
        cable_menu(c, m, 0);
        return;
    }
    ui->rack_dirty = true;
    menu_close(c);
    if (!rack_can_target(t)) { synth_ui_open_node(ui, r, m, 1); return; }   // (a motion sequencer: its LANE page, the lane's target a row)
    int at = rack_find(r, ui->focus_id);                         // from the module the cursor was on (a modulator: what it modulates), else the first
    if (at != RACK_NONE && rack_is_modulator((module_type_t)r->slot[at].type)) at = r->slot[at].tgt_id ? rack_find(r, r->slot[at].tgt_id) : RACK_NONE;
    if (at == RACK_NONE || rack_param_count((module_type_t)r->slot[at].type) <= 0)
        for (at = 0; at < m && rack_param_count((module_type_t)r->slot[at].type) <= 0;) at++;
    pick_start(ui, m, false, at);
}

// Mod to (from what can modulate: a modulator, an oscillator, not a motion sequencer, whose lanes have their own targets, while it has
// fewer than 6 targets) and Audio to (from an audio module with fewer than 4 cables out): then a push on the target. Then a row per
// cable out of it (its audio cables, its targets): left / right its level or depth, a push removes it. Para and Env trig (a processor that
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
    if (r->slot[end].tgt_id && rack_find(r, r->slot[end].tgt_id) != RACK_NONE && n < OUT_MAX) o[n++] = (out_t){OUT_FIRST, -1};
    for (int k = 0; k < r->n_cables && n < OUT_MAX; k++) if (r->cable[k].kind == CABLE_MOD && r->cable[k].from == id) o[n++] = (out_t){OUT_CABLE, (int8_t)k};
    return n;
}
static bool out_at(const ui_ctx_t *c, int end, out_t *o) {    // the cable row c->arg stands for
    out_t all[OUT_MAX];
    const int n = outs_of(c->rack, end, all), i = c->arg - MAP_K0;
    if (i < 0 || i >= n) return false;
    *o = all[i];
    return true;
}
static bool out_own(const ui_ctx_t *c, int end, out_t *o) {   // a row of the voice's routes: they become its own cables first
    if (o->kind != OUT_VOICE) return true;
    return rack_voice_own(c->rack) && out_at(c, end, o) && o->kind == OUT_CABLE;
}
static void out_label(const ui_ctx_t *c, int end, out_t o, char *out, int n) {
    const rack_t *r = c->rack;
    char to[8] = "?";
    int ti, port = 0;
    bool audio = true;
    if (o.kind == OUT_VOICE) {
        int vt[RACK_VOICE_BUSES], vp[RACK_VOICE_BUSES];
        const int m = rack_voice_into(r, vt, vp, NULL);
        ti = o.k < m ? vt[o.k] : RACK_NONE;
        port = o.k < m ? vp[o.k] : 0;
    } else if (o.kind == OUT_FIRST) {
        ti = rack_find(r, r->slot[end].tgt_id);
        audio = false;
    } else {
        ti = rack_find_end(r, r->cable[o.k].to);
        port = r->cable[o.k].param;
        audio = r->cable[o.k].kind == CABLE_AUDIO;
    }
    if (ti == RACK_OUT) snprintf(to, sizeof to, "OUT");
    else if (ti >= 0) rack_slot_name(r, ti, to, sizeof to);
    if (audio) {
        if (ti >= 0 && rack_audio_inputs((module_type_t)r->slot[ti].type) > 1) snprintf(out, (size_t)n, ">%s in%d", to, port + 1);
        else snprintf(out, (size_t)n, ">%s", to);
        return;
    }
    const int p = o.kind == OUT_FIRST ? r->slot[end].tgt_param : r->cable[o.k].param;
    snprintf(out, (size_t)n, ">%s %s", to, ti >= 0 ? rack_param_name((module_type_t)r->slot[ti].type, p) : "");
}

// A cable just made: a first target's parameter and depth (MAP_ACT_PARAM), a cable's own parameter (modulation) and depth or level
// (MAP_ACT_CABLE).
static rack_cable_t *new_cable(const ui_ctx_t *c) {
    const int k = c->ui->map_cable - 1;
    return k >= 0 && k < c->rack->n_cables ? &c->rack->cable[k] : NULL;
}

static bool item_enabled(const ui_ctx_t *c) {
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
        case MAP_EDIT:   return edit_enabled(c);
        case MAP_INSERT: return insert_enabled(c);
        case MAP_ADDMOD: return addmod_enabled(c);
        default: break;
    }
    if (!menu_on(c)) return false;
    out_t o;
    if (menu_end(c) == RACK_VOICE) {                              // the voice: Audio to, its routes
        out_t all[OUT_MAX];
        if (c->arg == MAP_AUDIO) return outs_of(r, RACK_VOICE, all) < RACK_AUDIO_MAX;
        return c->arg >= MAP_K0 && out_at(c, RACK_VOICE, &o);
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
        default:          return c->arg >= MAP_K0 && out_at(c, slot, &o);
    }
}

static void item_value(const ui_ctx_t *c, char *out, int n) {
    out[0] = 0;
    const rack_t *r = c->rack;
    const int slot = menu_slot(c);
    out_t o;
    switch (c->arg) {
        case MAP_INSERT: snprintf(out, (size_t)n, "%s >", rack_type_name((module_type_t)c->ui->rack_type)); return;   // (a type, and a push)
        case MAP_ADDMOD: snprintf(out, (size_t)n, "%s >", rack_type_name((module_type_t)c->ui->mod_type)); return;
        case MAP_PARA: if (slot >= 0) snprintf(out, (size_t)n, "%s", r->slot[slot].para ? "On" : "Off"); return;
        case MAP_PENV: if (slot >= 0) snprintf(out, (size_t)n, "%s", rack_penv_name(r->slot[slot].penv)); return;
        case MAP_FPRM: {
            const int ti = slot >= 0 && r->slot[slot].tgt_id ? rack_find(r, r->slot[slot].tgt_id) : RACK_NONE;
            snprintf(out, (size_t)n, "%s", ti != RACK_NONE ? rack_param_name((module_type_t)r->slot[ti].type, r->slot[slot].tgt_param) : "--");
            return;
        }
        case MAP_FDPTH: if (slot >= 0) rack_depth_format(r, slot, out, n); return;
        case MAP_CPRM: case MAP_CAMT: {
            const rack_cable_t *cb = new_cable(c);
            if (!cb) return;
            if (c->arg == MAP_CAMT) { rack_cable_format(r, c->ui->map_cable - 1, out, n); return; }
            const int ti = rack_find(r, cb->to);
            snprintf(out, (size_t)n, "%s", ti != RACK_NONE ? rack_param_name((module_type_t)r->slot[ti].type, cb->param) : "--");
            return;
        }
        default: break;
    }
    const int end = menu_end(c);
    if (end != RACK_NONE && c->arg >= MAP_K0 && out_at(c, end, &o)) {
        if (o.kind == OUT_FIRST) rack_depth_format(r, slot, out, n);
        else if (o.kind == OUT_VOICE) snprintf(out, (size_t)n, "%.2f", 1.0);   // (as rack_cable_format: a route plays at level 1)
        else rack_cable_format(r, o.k, out, n);
    }
}

static bool item_adjust(const ui_ctx_t *c, int dir) {
    synth_ui_t *ui = c->ui;
    rack_t *r = c->rack;
    const int slot = menu_slot(c);
    out_t o;
    switch (c->arg) {
        case MAP_INSERT: ui->rack_type = next_type(c, ui->rack_type, dir, insert_fits); return false;
        case MAP_ADDMOD: ui->mod_type = next_type(c, ui->mod_type, dir, mod_fits); return false;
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
        default: break;
    }
    const int end = menu_end(c);
    if (end == RACK_NONE || c->arg < MAP_K0 || !out_at(c, end, &o)) return false;
    if (o.kind == OUT_VOICE) ui->rack_dirty = true;              // (the voice's routes become its cables)
    if (!out_own(c, end, &o)) return false;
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
            if (slot >= 0 && rack_delete(r, slot)) ui->rack_dirty = true;
            menu_close(c);
            if (ui->row > r->count && ui->row <= RACK_MAX) ui->row = r->count ? r->count : 0;   // (its node is gone: the last module's)
            return;
        default: break;
    }
    const int end = menu_end(c);
    if (c->arg < MAP_K0 || end == RACK_NONE || !out_at(c, end, &o)) return;   // (values: left / right)
    if (end == RACK_VOICE) {                                           // the voice keeps its last route
        out_t all[OUT_MAX];
        if (outs_of(r, RACK_VOICE, all) <= 1) { snprintf(ui->rack_msg, sizeof ui->rack_msg, "The voice needs a cable"); return; }
        if (!out_own(c, end, &o)) return;
    }
    if (o.kind == OUT_FIRST) rack_target_remove(r, slot);              // a cable row: the cable goes, the menu stays
    else rack_cable_remove(r, o.k);
    ui->rack_dirty = true;
    snprintf(ui->rack_msg, sizeof ui->rack_msg, "Cable removed");
    const int first = first_item(c);
    if (first >= 0) ui->row = first + 1;
}

static void item_draw(u8g2_t *g, const gui_style_t *st, const ui_ctx_t *c, gui_rect_t r, bool focused, bool latched) {
    char label_buf[24] = "";
    const char *label = label_buf;
    switch (c->arg) {
        case MAP_EDIT: label = "Edit"; break;          case MAP_INSERT: label = "Insert"; break;
        case MAP_ADDMOD: label = "Add mod"; break;
        case MAP_CONNECT: label = "Mod to"; break;
        case MAP_AUDIO: label = "Audio to"; break;     case MAP_PARA: label = "Para"; break;
        case MAP_PENV: label = "Env trig"; break;      case MAP_UNLINK: label = "Disconnect all"; break;
        case MAP_DELETE: label = "Delete"; break;      case MAP_FPRM: case MAP_CPRM: label = "Prm"; break;
        case MAP_FDPTH: label = "Dpth"; break;
        case MAP_CAMT: label = new_cable(c) && new_cable(c)->kind == CABLE_AUDIO ? "Lvl" : "Dpth"; break;
        default: {
            const int end = menu_end(c);
            out_t o;
            if (end != RACK_NONE && out_at(c, end, &o)) out_label(c, end, o, label_buf, sizeof label_buf);
        }
    }
    const bool button = c->arg == MAP_EDIT || c->arg == MAP_CONNECT || c->arg == MAP_AUDIO || c->arg == MAP_UNLINK || c->arg == MAP_DELETE;
    char val[24] = "";
    if (button) snprintf(val, sizeof val, ">");
    else item_value(c, val, sizeof val);
    uw_field(g, st, r, label, val, UC_MOD, latched ? GUI_LATCHED : focused ? GUI_FOCUSED : GUI_PLAIN, false);
}

/* ---------------- layout ---------------- */

// Zoomed out, the view along one side (the graph from lo to hi, a view `view` px long, `cam` its start): a graph that fits is centred;
// a bigger one is followed: the view moves only as far as it takes to show the cursor's node (at `at`, `len` long, 2 px around it for
// its outline), and never past the graph's ends.
#define CAM_PAD 2
#define BATT_ROOM 14                     // the battery's width in the corner
static void follow(int *cam, int lo, int hi, int view, bool on, int at, int len) {
    lo -= CAM_PAD; hi += CAM_PAD;
    if (hi - lo <= view) { *cam = lo - (view - (hi - lo)) / 2; return; }
    if (on && at - CAM_PAD < *cam) *cam = at - CAM_PAD;
    if (on && at + len + CAM_PAD > *cam + view) *cam = at + len + CAM_PAD - view;
    *cam = *cam < lo ? lo : *cam > hi - view ? hi - view : *cam;
}

static void layout(u8g2_t *g, const gui_style_t *st, const ui_ctx_t *c, gui_rect_t area, gui_rect_t *rect) {
    g_zoom = c->ui->map_zoom < ZOOM_MIN ? ZOOM_MIN : c->ui->map_zoom > ZOOM_MAX ? ZOOM_MAX : c->ui->map_zoom;
    g_m = metrics(area, g_zoom);
    g_m0 = metrics(area, 0);
    g_m1 = metrics(area, -1);
    if (g_zoom >= 0) g_force_set = false;                                          // (back out to -1 later: laid out anew)
    g_map_w = area.w - 2 * TILE_PAD;
    g_map_x = area.x + TILE_PAD;
    g_map_y = area.y + 2;                                                          // (room for the cursor's outline over the top tile)
    rect[E_INFO] = gui_rect(area.x, area.y + area.h - g_m.strip_h, area.w, g_m.strip_h);
    g_view = gui_rect(area.x, area.y, area.w, rect[E_INFO].y - area.y);
    const int room = rect[E_INFO].y - 2 - g_map_y;                                 // the map's height on show (the outline under the lowest tile)
    const nav_graph_t *gr = graph(c);
    const int focus = c->ui->rack_menu ? c->ui->map_menu - 1 : c->ui->row - 1;
    const bool on_node = focus >= 0 && focus < NAV_NODES && gr->node[focus].kind != NODE_NONE;
    g_top = 0;                                                                     // the battery in the corner: the first layer under it when it reaches that far
    for (int i = 0; i < NAV_NODES && c->ui->batt_pct >= 0 && g_zoom >= 0; i++)
        if (gr->node[i].kind != NODE_NONE && gr->node[i].y == 0 && (g_zoom > 0 || gr->node[i].x + g_m.tile_w > g_map_w - BATT_ROOM)) g_top = UI_MARKS_H - 1;
    g_scroll = 0;                                                                  // a map taller than the room: the part around the cursor (no state)
    if (on_node && g_top + gr->node[focus].y + g_m.tile_h > room) g_scroll = g_top + gr->node[focus].y + g_m.tile_h - room;
    g_scroll_x = 0;
    if (g_zoom < 0) {                                                              // zoomed out: the graph as big as it grows, the view over it
        const nav_graph_t *p = placed_graph(c);
        int scroll0 = 0;                                                           // (zoom 0's scroll: where its tiles were on the screen)
        if (focus >= 0 && focus < NAV_NODES && p->node[focus].kind != NODE_NONE && p->node[focus].y + g_m0.tile_h > room)
            scroll0 = p->node[focus].y + g_m0.tile_h - room;
        force_update(c, scroll0);
        gr = graph(c);
        if (!c->ui->rack_menu && focus >= 0 && focus < NAV_NODES && gr->node[focus].kind == NODE_NONE) {   // on a "+": the nearest node instead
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
        int x0 = 1 << 14, x1 = -(1 << 14), y0 = 1 << 14, y1 = -(1 << 14);
        for (int i = 0; i < NAV_NODES; i++) {
            if (gr->node[i].kind == NODE_NONE) continue;
            const int x = gr->node[i].x, y = gr->node[i].y;
            x0 = x < x0 ? x : x0; y0 = y < y0 ? y : y0;
            x1 = x + g_m.tile_w > x1 ? x + g_m.tile_w : x1; y1 = y + g_m.tile_h > y1 ? y + g_m.tile_h : y1;
        }
        if (x1 > x0) {
            follow(&g_cam_x, x0, x1, g_map_w, on, on ? gr->node[f].x : 0, g_m.tile_w);
            follow(&g_cam_y, y0, y1, room, on, on ? gr->node[f].y : 0, g_m.tile_h);
        }
        g_scroll_x = g_cam_x;
        g_scroll = g_cam_y;
    }
    if (g_zoom > 0) {                                                              // wider than the screen (zoom 1): the cursor's tile in the middle
        int x0 = 1 << 14, x1 = -(1 << 14);
        for (int i = 0; i < NAV_NODES; i++) {
            if (gr->node[i].kind == NODE_NONE) continue;
            if (gr->node[i].x < x0) x0 = gr->node[i].x;
            if (gr->node[i].x + g_m.tile_w > x1) x1 = gr->node[i].x + g_m.tile_w;
        }
        if (x1 - x0 <= g_map_w) g_scroll_x = x0 - (g_map_w - (x1 - x0)) / 2;     // it fits: centred
        else {
            const int want = on_node ? gr->node[focus].x + g_m.tile_w / 2 - g_map_w / 2 : x0;
            g_scroll_x = want < x0 ? x0 : want > x1 - g_map_w ? x1 - g_map_w : want;
        }
    }
    for (int i = 0; i < NAV_NODES; i++) {
        const gui_rect_t t = tile_at(gr, i);
        const bool in_view = (g_zoom < 0 ? t.y + t.h > area.y && t.y < rect[E_INFO].y : t.y >= g_map_y && t.y + t.h <= g_map_y + room) &&
                             t.x + t.w > area.x && t.x < area.x + area.w;           // (cut at the sides; zoomed out at every edge)
        rect[i] = gr->node[i].kind != NODE_NONE && in_view ? t : gui_rect(0, 0, 0, 0);
    }
    // the menu: its items that apply, stacked in a box over the map (a list: it scrolls on a short screen)
    const int h = gui_row_h(g, st) + 2, x = area.x + (area.w - MENU_W) / 2;
    int y = area.y + UI_MARKS_H + 3, n = 0;
    for (int i = E_M0; i < E_COUNT; i++) {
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
#define ITEM(i, kind, arg) [E_M0 + (i)] = {"", kind, 0, 0, 1, item_value, item_adjust, item_activate, item_draw, item_enabled, NULL, arg, \
                                      EF_HIDE_WHEN_DISABLED | EF_SCROLL, {0}}
static const el_def_t elements[E_COUNT] = {
    N4(0), N4(4), N4(8), N4(12), N4(16), N4(20), NODE(NAV_OUT), NODE(NAV_PLUSM), NODE(NAV_PLUS_MOD), NODE(NAV_VOICE),
    [E_INFO] = {"", EL_VALUE, 0, 0, 1, NULL, NULL, NULL, strip_draw, NULL, NULL, 0, EF_STATIC, {0}},
    ITEM(0, EL_BUTTON, MAP_EDIT), ITEM(1, EL_DIRECT, MAP_INSERT), ITEM(2, EL_DIRECT, MAP_ADDMOD), ITEM(3, EL_BUTTON, MAP_CONNECT),
    ITEM(4, EL_BUTTON, MAP_AUDIO), ITEM(5, EL_DIRECT, MAP_K0), ITEM(6, EL_DIRECT, MAP_K0 + 1), ITEM(7, EL_DIRECT, MAP_K0 + 2),
    ITEM(8, EL_DIRECT, MAP_K0 + 3), ITEM(9, EL_DIRECT, MAP_K0 + 4), ITEM(10, EL_DIRECT, MAP_K0 + 5), ITEM(11, EL_DIRECT, MAP_K0 + 6),
    ITEM(12, EL_DIRECT, MAP_K0 + 7), ITEM(13, EL_DIRECT, MAP_K0 + 8), ITEM(14, EL_DIRECT, MAP_K0 + 9), ITEM(15, EL_VALUE, MAP_PARA),
    ITEM(16, EL_VALUE, MAP_PENV), ITEM(17, EL_BUTTON, MAP_UNLINK), ITEM(18, EL_BUTTON, MAP_DELETE), ITEM(19, EL_VALUE, MAP_FPRM),
    ITEM(20, EL_VALUE, MAP_FDPTH), ITEM(21, EL_VALUE, MAP_CPRM), ITEM(22, EL_VALUE, MAP_CAMT),
};
_Static_assert(RACK_MAX == 24 && NAV_NODES == RACK_MAX + 4, "N4 x 6 covers the module nodes, then the OUT, the two +, the voice");
_Static_assert(N_ITEMS == 23 && OUT_MAX == 10 && E_COUNT == E_M0 + N_ITEMS, "the menu: Edit, Insert, Add mod, Mod to, Audio to, 10 cables, Para, Env trig, Disconnect all, Delete, Prm, Dpth, Prm, Dpth/Lvl");

const screen_def_t scr_map_screen = {elements, E_COUNT, false, false, layout, map_back, NULL, draw_extra, node_move, true};

