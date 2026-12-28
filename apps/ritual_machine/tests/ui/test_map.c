// The MAP tab (core/nav_graph.[ch], core/scr_map.c): the rack as nodes. The graph (where each module sits, which cables join them), where the
// cursor goes, what a push does, and that the screen draws on every rack and every height without trouble.
#include "ui_test.h"
#include "app/app_internal.h"
#include "core/nav_graph.h"
#include "core/nav_force.h"
#include "core/ui_screen.h"
#include "core/ui_theme.h"
#include "core/ui_widgets.h"
#include "core/led_roles.h"
#include "core/patch.h"
#include <stdlib.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

// Set up on rows, then cabled as the rows were (rack_cables_from_rows): slot 0 OSC -> 1 FILTER, 2 OSC, both into 4 DELAY -> 5 REVERB -> OUT;
// 3 LFO -> the filter's cutoff.
static void sample_rack(rack_t *r) {
    rack_clear(r);
    rack_insert_row(r, 0, 0, MOD_OSC);
    rack_insert_row(r, 1, 0, MOD_FILTER);
    rack_insert_row(r, 2, 1, MOD_OSC);
    rack_insert_row(r, 3, 0, MOD_LFO);
    rack_insert_row(r, 4, ROW_M, MOD_DELAY);
    rack_insert_row(r, 5, ROW_M, MOD_REVERB);
    r->slot[3].tgt_id = r->slot[1].id;
    r->slot[3].tgt_param = MP_FL_CUT;
    rack_cables_from_rows(r);                     // OC1 -> FL1, FL1 and OC2 -> DL -> RV -> OUT
}

static bool has_edge(const nav_graph_t *g, int from, int to, nav_edge_kind_t k) {
    for (int e = 0; e < g->n_edges; e++) if (g->edge[e].from == from && g->edge[e].to == to && g->edge[e].kind == k) return true;
    return false;
}

TEST(the_graph_puts_each_module_in_its_layer_down_the_cables_and_the_modulators_beside_their_targets) {
    rack_t r;
    nav_graph_t g;
    sample_rack(&r);
    CHECK_EQ(r.count, 6);
    nav_build(&g, &r);
    CHECK_EQ(g.node[0].col, 0);  CHECK_EQ(g.node[0].depth, 0);                 // the two oscillators on top (nothing feeds them)
    CHECK_EQ(g.node[2].col, 0);  CHECK_EQ(g.node[2].depth, 0);
    CHECK_EQ(g.node[1].depth, 1);                                               // the filter under the first
    CHECK_EQ(g.node[4].depth, 2);                                               // the delay under the deeper of what feeds it
    CHECK_EQ(g.node[5].depth, 3);
    CHECK_EQ(g.node[NAV_OUT].depth, 4);                                         // OUT under everything, the end's + beside it
    CHECK_EQ(g.node[NAV_PLUSM].depth, 4);
    CHECK_EQ(g.node[3].col, 2);  CHECK_EQ(g.node[3].depth, 1);                 // the LFO at its filter's layer, aside
    CHECK_EQ(g.node[NAV_PLUS_MOD].col, 2);
    CHECK_EQ(g.node[NAV_VOICE].kind, NODE_NONE);                                // (Modular: no voice node)
    CHECK_EQ(g.rows, 5);
    CHECK_EQ(g.node[6].kind, NODE_NONE);                                        // no slot 6
    CHECK(has_edge(&g, 0, 1, EDGE_AUDIO));                                      // the cables, each as it is
    CHECK(has_edge(&g, 1, 4, EDGE_AUDIO));
    CHECK(has_edge(&g, 2, 4, EDGE_AUDIO));
    CHECK(has_edge(&g, 4, 5, EDGE_AUDIO));
    CHECK(has_edge(&g, 5, NAV_OUT, EDGE_AUDIO));
    CHECK(!has_edge(&g, 0, 2, EDGE_AUDIO));
    CHECK(has_edge(&g, 3, 1, EDGE_MOD));                                        // the LFO's cable to the filter
    CHECK(!has_edge(&g, 3, 1, EDGE_AUDIO));
}

TEST(fm_has_its_voice_on_top_and_the_effects_under_it) {
    rack_t r;
    nav_graph_t g;
    rack_clear(&r);
    r.cfg.type = SYNTH_FM;
    rack_append(&r, MOD_DELAY);
    rack_append(&r, MOD_REVERB);
    nav_build(&g, &r);
    CHECK_EQ(g.node[NAV_VOICE].kind, NODE_VOICE);                               // the FM voice on top, the effects under it
    CHECK_EQ(g.node[NAV_VOICE].depth, 0);
    CHECK_EQ(g.node[0].depth, 1);  CHECK_EQ(g.node[1].depth, 2);
    CHECK_EQ(g.node[NAV_OUT].depth, 3);
    CHECK_EQ(g.node[NAV_PLUSM].depth, 3);
    CHECK(has_edge(&g, NAV_VOICE, 0, EDGE_AUDIO));
    CHECK(has_edge(&g, 1, NAV_OUT, EDGE_AUDIO));
}

// The floating layout (nav_place), at the tall screen's sizes.
static const nav_metrics_t kMetrics = {128, 28, 14, 4, 4};

// A full rack: branch 1 as deep as the rack allows, one oscillator in branch 2, an LFO on the first filter, a delay in row M.
static void full_rack(rack_t *r) {
    rack_clear(r);
    for (int i = 0; i < RACK_MAX - 3; i++) rack_insert_row(r, r->count, 0, i ? MOD_FILTER : MOD_OSC);
    rack_insert_row(r, r->count, 1, MOD_OSC);
    rack_insert_row(r, r->count, 0, MOD_LFO);
    rack_insert_row(r, r->count, ROW_M, MOD_DELAY);
    r->slot[RACK_MAX - 2].tgt_id = r->slot[1].id;
    r->slot[RACK_MAX - 2].tgt_param = MP_FL_CUT;
}

static int iabs(int v) { return v < 0 ? -v : v; }

// No two tiles overlap, every tile is inside the width, every audio cable runs down (its end lower than its start).
static void check_layout(const nav_graph_t *g, const nav_metrics_t *m) {
    for (int i = 0; i < NAV_NODES; i++) {
        if (g->node[i].kind == NODE_NONE) continue;
        CHECK(g->node[i].x >= 0 && g->node[i].x + m->tile_w <= m->w);
        CHECK(g->node[i].y >= 0 && g->node[i].y + m->tile_h <= g->height);
        for (int j = i + 1; j < NAV_NODES; j++) {
            if (g->node[j].kind == NODE_NONE) continue;
            const bool apart = iabs(g->node[i].x - g->node[j].x) >= m->tile_w || iabs(g->node[i].y - g->node[j].y) >= m->tile_h;
            if (!apart) printf("    nodes %d (%d,%d) and %d (%d,%d) overlap\n", i, g->node[i].x, g->node[i].y, j, g->node[j].x, g->node[j].y);
            CHECK(apart);
        }
    }
    for (int e = 0; e < g->n_edges; e++)
        if (g->edge[e].kind == EDGE_AUDIO) CHECK(g->node[g->edge[e].to].y > g->node[g->edge[e].from].y);
}

TEST(the_floating_map_keeps_the_tiles_apart_on_the_screen_and_the_signal_running_down) {
    rack_t r;
    nav_graph_t g, again;
    sample_rack(&r);
    nav_build(&g, &r);
    nav_place(&g, &kMetrics);
    check_layout(&g, &kMetrics);
    CHECK_EQ(g.node[0].y, g.node[2].y);                                          // the two oscillators side by side on top ...
    CHECK(iabs(g.node[1].x - g.node[0].x) <= kMetrics.tile_w / 2);              // ... the filter under the first ...
    CHECK(g.node[4].x > g.node[0].x - kMetrics.tile_w / 2 && g.node[4].x < g.node[2].x + kMetrics.tile_w / 2);   // ... the delay under both
    CHECK(g.node[4].y > g.node[1].y && g.node[NAV_OUT].y > g.node[5].y);       // the signal down, the OUT at the bottom
    CHECK_EQ(g.node[3].y, g.node[1].y);                                          // the LFO at the height of the filter it modulates ...
    CHECK(g.node[3].x > g.node[1].x);                                            // ... on its right
    nav_build(&again, &r);                                                       // the same rack, the same picture
    nav_place(&again, &kMetrics);
    CHECK(memcmp(&g, &again, sizeof g) == 0);

    full_rack(&r);
    nav_build(&g, &r);
    nav_place(&g, &kMetrics);
    check_layout(&g, &kMetrics);

    rack_clear(&r);                                                              // FM: one chain, no MIX
    r.cfg.type = SYNTH_FM;
    rack_append(&r, MOD_DELAY);
    rack_append(&r, MOD_REVERB);
    nav_build(&g, &r);
    nav_place(&g, &kMetrics);
    check_layout(&g, &kMetrics);
    CHECK_EQ(g.node[0].x, g.node[1].x);                                          // a straight chain
    CHECK_EQ(g.node[0].x, g.node[NAV_OUT].x);
}

// From a node, every node can be reached with the joystick (a walk over every move from every node reached).
static bool all_reachable(const nav_graph_t *g) {
    bool seen[NAV_NODES] = {false};
    int queue[NAV_NODES], n = 0;
    const int first = nav_move(g, -1, 'd');
    if (first < 0) return false;
    seen[first] = true; queue[n++] = first;
    for (int k = 0; k < n; k++)
        for (const char *d = "udlr"; *d; d++) {
            const int to = nav_move(g, queue[k], *d);
            if (to >= 0 && !seen[to]) { seen[to] = true; queue[n++] = to; }
        }
    for (int i = 0; i < NAV_NODES; i++) if (g->node[i].kind != NODE_NONE && !seen[i]) { printf("    node %d is out of reach\n", i); return false; }
    return true;
}

TEST(the_cursor_goes_to_the_nearest_node_on_that_side_of_the_screen) {
    rack_t r;
    nav_graph_t g;
    sample_rack(&r);
    nav_build(&g, &r);
    nav_place(&g, &kMetrics);
    const int top = nav_move(&g, -1, 'd');                                       // from the header: the top node (the leftmost of a tie)
    CHECK(top >= 0);
    for (int i = 0; i < NAV_NODES; i++) if (g.node[i].kind != NODE_NONE) CHECK(g.node[i].y >= g.node[top].y);
    CHECK_EQ(nav_move(&g, top, 'u'), -1);                                        // up from the top: the header
    CHECK_EQ(nav_move(&g, 0, 'd'), 1);                                           // down a path, along its cable: OC1, FL1
    CHECK_EQ(nav_move(&g, 1, 'u'), 0);
    CHECK_EQ(nav_move(&g, 0, 'r'), 2);                                           // the other oscillator, beside it
    CHECK_EQ(nav_move(&g, 4, 'd'), 5);
    CHECK_EQ(nav_move(&g, 1, 'r'), 3);                                           // the LFO, beside the filter
    CHECK_EQ(nav_move(&g, 3, 'l'), 1);
    CHECK_EQ(nav_move(&g, NAV_OUT, 'd'), NAV_OUT);                               // nowhere to go
    for (int i = 0; i < NAV_NODES; i++) {                                        // a move always goes that way on the screen
        if (g.node[i].kind == NODE_NONE) continue;
        const int d = nav_move(&g, i, 'd'), u = nav_move(&g, i, 'u'), l = nav_move(&g, i, 'l'), rt = nav_move(&g, i, 'r');
        if (d != i) CHECK(g.node[d].y > g.node[i].y);
        if (u >= 0) CHECK(g.node[u].y < g.node[i].y);
        if (l != i) CHECK(g.node[l].x < g.node[i].x);
        if (rt != i) CHECK(g.node[rt].x > g.node[i].x);
    }
    CHECK(all_reachable(&g));
    full_rack(&r);
    nav_build(&g, &r);
    nav_place(&g, &kMetrics);
    CHECK(all_reachable(&g));
}

// A node's menu as a list (SETUP > Machine > Menus): these tests walk its rows. The pie, the
// default, has its own tests in test_pie.c.
static void list_menus(void) {
    ui_app.rack.cfg.menu_list = 1;
    ev_idle(1);
}

// The tab, on the app's own rack and screen.
static void open_map(void) {
    ui_fresh();
    list_menus();
    ui_app.ui.in_rack = true;
    ui_app.ui.menu_tab = tab_index_of(&ui_app.rack, TAB_RACK);
    ui_app.ui.row = 0;
}
#define MENU_ROW(i) (NAV_NODES + 1 + (i) + 1)          // ui->row of the menu's item i (0 Edit, 1 Patch, 2 Algo ...: scr_map.c, MI_* below)
#define COG_ROW (MENU_ROW(43))                         // ... and of the cog, after the menu's 43 items
static ui_ctx_t ctx(void) { return (ui_ctx_t){&ui_app.ui, &ui_app.rack, 0, &ui_app.params, &ui_app.seq}; }

TEST(the_rack_tab_is_the_map) {
    ui_fresh();
    CHECK(screen_for_tab(TAB_RACK) == &scr_map_screen);
    CHECK_EQ(tab_count(&ui_app.rack), 12);
}

TEST(the_joystick_walks_the_nodes_and_a_push_opens_the_nodes_page) {
    open_map();
    const ui_ctx_t c = ctx();
    app_draw_frame(&ui_app);                                                      // (no header: the cursor is always on a node: the top one)
    CHECK(ui_app.ui.row >= 1 && ui_app.ui.row <= NAV_NODES);
    screen_event(&scr_map_screen, &c, UI_NAV_DOWN);                              // down the signal: a module further down
    CHECK(ui_app.ui.row >= 2);
    CHECK(ui_app.ui.row - 1 < ui_app.rack.count);
    for (int k = 0; k < 8; k++) screen_event(&scr_map_screen, &c, UI_NAV_UP);
    CHECK_EQ(ui_app.ui.row, COG_ROW);                                             // up and up: the top layer, then the cog, and it stays
    ui_app.ui.row = 1;
    screen_event(&scr_map_screen, &c, UI_LATCH);                                  // a push: the node's menu, Edit first
    CHECK(ui_app.ui.rack_menu);
    CHECK_EQ(ui_app.ui.map_menu, 1);
    CHECK_EQ(ui_app.ui.row, MENU_ROW(0));
    screen_event(&scr_map_screen, &c, UI_LATCH);                                  // Edit: that node's page, on its values
    CHECK(!ui_app.ui.rack_menu);
    CHECK(ui_app.ui.in_rack);
    CHECK_EQ(ui_app.ui.map_at, 1);
    CHECK_EQ(ui_app.ui.map_page, 0);
    CHECK(screen_shown(&ui_app.ui, &ui_app.rack, TAB_RACK) == &scr_node_screen);
    CHECK_EQ(ui_app.ui.row, 5);                                                   // the first value row (under the page picker and the picture)
    CHECK(scr_node_screen.back(&c));                                              // Back: the map, the cursor on that node
    CHECK_EQ(ui_app.ui.map_at, 0);
    CHECK_EQ(ui_app.ui.row, 1);
    CHECK(screen_shown(&ui_app.ui, &ui_app.rack, TAB_RACK) == &scr_map_screen);
}

// The sample rack in the app, the MAP tab on show.
static void map_on_sample_rack(void) {
    open_map();
    sample_rack(&ui_app.rack);
    synth_ui_rebuild_pages(&ui_app.ui, &ui_app.rack);
    ui_app.ui.in_rack = true;
    ui_app.ui.menu_tab = tab_index_of(&ui_app.rack, TAB_RACK);
}
static bool ev(ui_event_t e) { const ui_ctx_t c = ctx(); return screen_event(screen_shown(&ui_app.ui, &ui_app.rack, TAB_RACK), &c, e); }

TEST(a_node_page_edits_its_values_and_follows_its_cables) {
    map_on_sample_rack();
    ui_app.ui.row = 2;                                                             // the filter (node 1): its menu, Edit
    ev(UI_LATCH);
    ev(UI_LATCH);
    CHECK_EQ(ui_app.ui.map_at, 2);
    ui_app.ui.row = 6;                                                             // its first page's second row: the cutoff (element 4 + 1, row + 1)
    const float before = ui_app.rack.slot[1].v[MP_FL_CUT];
    ev(UI_LATCH);                                                                  // a push latches it
    CHECK(ui_app.ui.latched);
    CHECK(ev(UI_NAV_RIGHT));                                                       // the joystick changes it: a sound value changed
    CHECK(ui_app.rack.slot[1].v[MP_FL_CUT] > before);
    ui_app.ui.latched = false;
    ui_app.ui.row = 2;                                                             // the tabs: to PORTS
    ev(UI_NAV_RIGHT);
    CHECK_EQ(ui_app.ui.map_page, 1);
    // its ports: in <- OC1, out -> MIX, the LFO's modulation, para (On / Off), "+ modulation"
    int shown = 0;
    for (int i = 0; i < 10; i++) { const ui_ctx_t x = {&ui_app.ui, &ui_app.rack, i, &ui_app.params, &ui_app.seq}; shown += scr_node_screen.el[10 + i].enabled(&x); }
    CHECK_EQ(shown, 5);
    ui_app.ui.row = 10 + 3;                                                        // the modulation row: left / right change the LFO's depth
    const float d = ui_app.rack.slot[3].v[rack_depth_index(MOD_LFO)];
    CHECK(ev(UI_NAV_RIGHT));
    CHECK(ui_app.rack.slot[3].v[rack_depth_index(MOD_LFO)] != d);
    ui_app.ui.row = 10 + 1;                                                        // in <- OC1: a push follows the cable
    ev(UI_LATCH);
    CHECK_EQ(ui_app.ui.map_at, 1);
    CHECK_EQ(ui_app.ui.map_page, 1);                                               // ... still on the ports
}

// The user, 2026-11-26: the RACK map's node page and the module's own pages (EDIT) disagreed. A modulator's Dpth on its node page is in its
// target's unit, as on its DEST page (it was the raw 0..2 value: one step clamped +2 oct or +50 % to 2), and a modulation cable's row shows
// and changes that cable's depth, not the modulator's first target's.
TEST(a_node_page_shows_depths_as_the_module_pages_do_and_each_cable_its_own) {
    map_on_sample_rack();
    rack_t *r = &ui_app.rack;
    CHECK(rack_set_target(r, 3, 1, 0));                                            // LF: the filter's cutoff, +2.00 oct
    const int audio = r->n_cables;                                                 // (the sample rack's audio cables)
    CHECK(rack_mod_connect(r, 3, 0, 1));                                           // and a cable to the first oscillator's Lvl, +50 %
    CHECK_EQ(r->n_cables, audio + 1);
    const int mk = audio;
    const float first = r->slot[3].v[MP_LF_DEPTH], cable = r->cable[mk].amt;
    ui_app.ui.map_at = 4;                                                          // the LFO's node page, its values
    ui_app.ui.map_page = 0;
    ui_app.ui.row = 5 + 3;                                                         // Dpth (its first page: Shape Rate Sync Dpth; the first row is 5)
    ev(UI_LATCH);
    CHECK(ev(UI_NAV_RIGHT));
    ui_app.ui.latched = false;
    CHECK(r->slot[3].v[MP_LF_DEPTH] > first);                                      // one step of the octave unit up, not clamped to 2
    CHECK(r->slot[3].v[MP_LF_DEPTH] < first + 0.5f);
    CHECK_EQ(r->cable[mk].amt, cable);
    ui_app.ui.map_at = 1;                                                          // the oscillator's ports: in --, out -> FL, mod Lvl <- LF, "+"
    ui_app.ui.map_page = 1;
    ui_app.ui.row = 10 + 3;
    const float now = r->slot[3].v[MP_LF_DEPTH];
    CHECK(ev(UI_NAV_RIGHT));                                                       // its cable's depth, the first target's stays
    CHECK(r->cable[mk].amt > cable);
    CHECK_EQ(r->slot[3].v[MP_LF_DEPTH], now);
}

/* ---- the node page holds the module's pages (step 4 of removing ED, 2026-11-27) ---- */

static void open_node(int slot) {
    ui_app.ui.map_at = (uint8_t)(slot + 1);
    ui_app.ui.map_page = 0;
    ui_app.ui.map_mpage = 0; ui_app.ui.map_mpage_id = 0;
    ui_app.ui.latched = false;
}
static void node_page(page_t *pg) { ui_node_page_now(pg); }

// SET behind the cog at the title's left (the user, 2026-12-05): the page picker turns through the module's pages only.
TEST(a_node_page_turns_through_the_modules_pages_and_its_cog_shows_the_settings) {
    map_on_sample_rack();
    open_node(1);                                                                   // the filter: FILTER, FILT ENV, FILT CRV; SET
    int defs[UI_NODE_PAGES];
    CHECK_EQ(ui_module_page_list(&ui_app.rack, 1, defs), 4);
    CHECK_EQ(defs[3], UI_PAGE_SET);
    ui_app.ui.row = 3;                                                              // the page picker
    page_t pg;
    for (int k = 1; k <= 3; k++) {
        ev(UI_NAV_RIGHT);
        node_page(&pg);
        CHECK_EQ(ui_app.ui.map_mpage, k % 3);
    }
    CHECK(strstr(pg.title, "FILTER") != NULL);                                      // round to the first again
    ev(UI_NAV_RIGHT);                                                               // FILT ENV
    ev(UI_NAV_UP); ev(UI_NAV_UP);                                                   // the tabs, then the cog
    CHECK(!ui_app.ui.map_set);
    ev(UI_LATCH);                                                                   // its push: SET, on its first row
    node_page(&pg);
    CHECK(ui_app.ui.map_set);
    CHECK(pg.count == 3 && pg.params[0] == MP_FL_FMQ && pg.params[1] == MP_FL_CLIP && pg.params[2] == PRM_RESET); // SET: FMq, Clip, then Reset
    ui_app.ui.row = 3;
    ev(UI_NAV_RIGHT);                                                               // no ring on SET
    CHECK(ui_app.ui.map_set);
    ev(UI_BACK);                                                                    // Back: the page it was on, the cursor on the cog
    node_page(&pg);
    CHECK(!ui_app.ui.map_set && ui_app.ui.map_mpage == 1 && ui_app.ui.map_at == 2);
    ev(UI_BACK);                                                                    // then the map
    CHECK_EQ(ui_app.ui.map_at, 0);
    open_node(0);                                                                   // another module: its first page
    node_page(&pg);
    CHECK_EQ(pg.def, 0);
    CHECK_EQ(ui_module_page_list(&ui_app.rack, 0, defs), 4);                       // OSC, OSC TUNE, OSC DEST (Tgt "--": a plain one), SET
}

TEST(a_node_pages_set_page_asks_then_resets_the_module) {
    map_on_sample_rack();
    rack_slot_t *s = &ui_app.rack.slot[1];
    rack_t fresh;
    rack_init_fx(&fresh);
    CHECK(rack_insert(&fresh, 0, MOD_FILTER));
    const float cut0 = fresh.slot[0].v[MP_FL_CUT];
    s->v[MP_FL_CUT] = cut0 * 0.25f;
    open_node(1);
    ui_app.ui.map_mpage = 3; ui_app.ui.map_mpage_id = s->id;                        // SET
    ui_app.ui.row = 5 + 2;                                                          // Reset
    ev_tap(CTL_JOY_SW);
    ev_idle(1);
    CHECK(popup_modal(&ui_app.popup));                                              // asked, No focused
    ev_tap(CTL_JOY_LEFT);                                                           // Yes
    ev_tap(CTL_JOY_SW);
    CHECK(s->v[MP_FL_CUT] == cut0);
}

TEST(a_node_page_edits_an_egs_points_and_a_motion_sequencers_steps) {
    map_on_sample_rack();
    CHECK(rack_insert_row(&ui_app.rack, ui_app.rack.count, 0, MOD_EG));
    const int eg = ui_app.rack.count - 1;
    CHECK(rack_insert_row(&ui_app.rack, ui_app.rack.count, 0, MOD_MSEQ));
    const int ms = ui_app.rack.count - 1;
    synth_ui_rebuild_pages(&ui_app.ui, &ui_app.rack);
    // the EG: Pt picks the point, Time / Lvl / Crv are that point's
    open_node(eg);
    page_t pg;
    node_page(&pg);
    CHECK_EQ(pg.graph, GRAPH_EG);
    ui_app.ui.row = 5;                                                              // Pt
    ui_app.ui.eg_pt = 0;
    ev(UI_LATCH); ev(UI_NAV_RIGHT); ev(UI_LATCH);
    CHECK_EQ(ui_app.ui.eg_pt, 1);
    const float t1 = ui_app.rack.slot[eg].v[3 * 1];
    ui_app.ui.row = 6;                                                              // Time of point 2
    ev(UI_LATCH); ev(UI_NAV_RIGHT); ev(UI_LATCH);
    CHECK(ui_app.rack.slot[eg].v[3 * 1] != t1);
    char v[24];
    CHECK_STR(ui_page_row_text(&ui_app.ui, &ui_app.params, &ui_app.seq, &ui_app.rack, &pg, 1, v, sizeof v), "Pt");
    CHECK_STR(v, "2/4");
    // the motion sequencer: Step, then a push on On flips the step (a sound change)
    open_node(ms);
    node_page(&pg);
    CHECK_EQ(pg.graph, GRAPH_MS_STEPS);
    ms_lane_t *l = &rack_ms(&ui_app.rack, ms)->lane[0];
    ui_app.ui.ms_lane = 0; ui_app.ui.ms_step = 0;
    ui_app.ui.row = 6;                                                              // Step
    ev(UI_LATCH); ev(UI_NAV_RIGHT); ev(UI_NAV_RIGHT); ev(UI_LATCH);
    CHECK_EQ(ui_app.ui.ms_step, 2);
    const bool on = l->active >> 2 & 1u;
    ui_app.ui.row = 8;                                                              // On: a push flips it, no latch
    CHECK(ev(UI_LATCH));
    CHECK_EQ((bool)(l->active >> 2 & 1u), !on);
    CHECK(!ui_app.ui.latched);
    ui_app.ui.row = 3;                                                              // the lane's page: Lane Tgt Mode Pol Dpth
    ev(UI_NAV_RIGHT);
    node_page(&pg);
    CHECK_EQ(pg.graph, GRAPH_MS_LANE);
    CHECK_STR(ui_page_row_text(&ui_app.ui, &ui_app.params, &ui_app.seq, &ui_app.rack, &pg, 4, v, sizeof v), "Pol");
}

TEST(every_page_of_every_module_draws_on_the_node_page) {
    map_on_sample_rack();
    rack_t *r = &ui_app.rack;
    for (int t = 0; t < MOD_TYPE_COUNT && r->count < RACK_MAX; t++) {
        const int row = rack_is_audio((module_type_t)t) && (rack_type_shared_only((module_type_t)t) || rack_is_fx((module_type_t)t)) ? ROW_M : 0;
        rack_insert_row(r, r->count, row, (module_type_t)t);
    }
    synth_ui_rebuild_pages(&ui_app.ui, r);
    for (int s = 0; s < r->count; s++) {
        open_node(s);
        int defs[UI_NODE_PAGES];
        const int n = ui_module_page_list(r, s, defs);
        CHECK(n >= 1);
        for (int k = 0; k < n; k++) {
            ui_app.ui.map_mpage = (uint8_t)k; ui_app.ui.map_mpage_id = r->slot[s].id;
            for (int row = 3; row < 11; row++) { ui_app.ui.row = row; app_draw_frame(&ui_app); }
        }
    }
}

TEST(the_pick_list_connects_a_modulator_to_a_parameter) {
    map_on_sample_rack();
    ui_app.ui.row = 1;                                                             // the first oscillator: its menu, Edit
    ev(UI_LATCH);
    ev(UI_LATCH);
    ui_app.ui.map_page = 1;
    // its ports: in --, out -> FL1, "+ modulation"
    ui_app.ui.row = 10 + 3;
    ev(UI_LATCH);
    CHECK(ui_app.ui.map_pick);
    CHECK(screen_shown(&ui_app.ui, &ui_app.rack, TAB_RACK) == &scr_pick_screen);
    CHECK(rack_depth_unit(MOD_OSC, ui_app.ui.pick_param) != NULL);                // "To": a parameter a modulator can drive
    // the sources: OC2 (slot 2) and LF1 (slot 3); LF1 is the second
    ui_app.ui.rack_dirty = false;
    ui_app.ui.row = 3 + 1 + 1;
    ev(UI_LATCH);
    CHECK_EQ(ui_app.rack.slot[3].tgt_id, ui_app.rack.slot[0].id);
    CHECK(ui_app.ui.rack_dirty);                                                  // applied when the menu closes, as every structural edit
    CHECK(!ui_app.ui.map_pick);
    CHECK_EQ(ui_app.ui.map_page, 1);
}

TEST(the_node_pages_draw_on_every_module_and_both_tabs) {
    map_on_sample_rack();
    for (int n = 0; n < ui_app.rack.count; n++) {
        ui_app.ui.map_at = (uint8_t)(n + 1);
        for (int page = 0; page < 2; page++) {
            ui_app.ui.map_page = (uint8_t)page;
            for (int row = 0; row < 34; row += 3) { ui_app.ui.row = row; app_draw_frame(&ui_app); }
        }
    }
    ui_app.ui.map_at = 2; ui_app.ui.map_pick = true;
    for (int row = 0; row < 19; row++) { ui_app.ui.row = row; app_draw_frame(&ui_app); }
    ui_app.ui.map_at = 40;                                                         // a node that is no longer there: the map
    CHECK(screen_shown(&ui_app.ui, &ui_app.rack, TAB_RACK) == &scr_map_screen);
}

// On a colour board the app draws into a canvas (core/ui_theme.h): the map's tiles carry their family's colour, nothing else changes colour.
// Both colour modes (UI_RGB: an RGB565 canvas, UI_PALETTE: an indexed one) must give the same colours.
static void colours_on(canvas_t *cv) {
    map_on_sample_rack();
    ui_colour_attach(cv);
    u8g2_t *g = canvas_u8g2(cv);
    CHECK(ui_colour(g));
    CHECK(!ui_colour(ui_app.display));
    ui_app.ui.row = 2;                                                             // (the view on the filter: the oscillators and the LFO around it)
    ui_app.ui.now_ms = 0;                                                          // (no clock: the view there at once)
    synth_ui_draw(&ui_app.ui, &ui_app.params, &ui_app.seq, &ui_app.rack, g);
    int src = 0, shp = 0, mod = 0, fx = 0;                                         // the boxes, filled with their family's colour
    for (int y = 0; y < 128; y++)
        for (int x = 0; x < 128; x++) {
            const uint16_t px = canvas_get(cv, x, y);
            src += px == ui_rgb(UC_SRC); shp += px == ui_rgb(UC_SHP); mod += px == ui_rgb(UC_MOD); fx += px == ui_rgb(UC_FX);
        }
    CHECK(src > 2 * 150);                                                          // OC1, OC2: the source's green (a box: about 200 px)
    CHECK(shp > 150);                                                              // FL1: a shaper's violet
    CHECK(mod > 150);                                                              // LF1, a modulator's amber
    CHECK(fx > 2 * 150);                                                           // DL, RV
    CHECK_EQ(canvas_get(cv, 127, 100), ui_rgb(UC_BG));                             // the background
    ui_app.ui.map_at = 2;                                                          // the filter's page: its title in the shaper's colour
    ui_app.ui.row = 5;
    synth_ui_draw(&ui_app.ui, &ui_app.params, &ui_app.seq, &ui_app.rack, g);
    CHECK_EQ(canvas_get(cv, 14, 1), ui_rgb(UC_SHP));                               // (right of the cog)
    ui_colour_attach(NULL);
    CHECK(!ui_colour(g));
}

TEST(in_colour_a_tile_carries_its_familys_band_rgb565) {
    static uint16_t px[128 * 160];
    static canvas_t cv;
    CHECK(canvas_init(&cv, px, 128, 160));
    colours_on(&cv);
}

TEST(in_colour_a_tile_carries_its_familys_band_palette) {
    static uint8_t px[128 * 160];
    static canvas_t cv;
    CHECK(canvas_init_indexed(&cv, px, 128, 160, ui_palette()));
    colours_on(&cv);
    for (int i = 0; i < 128 * 160; i++) if (px[i] >= UC_COUNT) { CHECK(px[i] < UC_COUNT); break; }   // only the theme's colours
}

TEST(the_map_draws_on_every_rack_and_the_cursor_can_reach_every_node) {
    open_map();
    // a full rack: branch 1 as deep as the rack allows, then the same with the modulators
    rack_clear(&ui_app.rack);
    for (int i = 0; i < RACK_MAX - 3; i++) rack_insert_row(&ui_app.rack, ui_app.rack.count, 0, i ? MOD_FILTER : MOD_OSC);
    rack_insert_row(&ui_app.rack, ui_app.rack.count, 1, MOD_OSC);
    rack_insert_row(&ui_app.rack, ui_app.rack.count, 0, MOD_LFO);
    rack_insert_row(&ui_app.rack, ui_app.rack.count, ROW_M, MOD_DELAY);
    synth_ui_rebuild_pages(&ui_app.ui, &ui_app.rack);
    ui_app.ui.in_rack = true;
    ui_app.ui.menu_tab = tab_index_of(&ui_app.rack, TAB_RACK);
    nav_graph_t g;
    nav_build(&g, &ui_app.rack);
    int drawn = 0;
    for (int i = 0; i < NAV_NODES; i++) {
        if (g.node[i].kind == NODE_NONE) continue;
        ui_app.ui.row = i + 1;
        app_draw_frame(&ui_app);                                                  // (the rows around the cursor: it may sit deeper than the screen)
        drawn++;
    }
    CHECK(drawn >= RACK_MAX);
    ui_app.ui.row = 0;
    app_draw_frame(&ui_app);
}

// The zoom (ACT_ZOOM: on Mod + encoder A by default, the KEYS / MODIFIERS tabs change it): only on the map, one level at a time, within its
// range; zoomed in, the map is wider than the screen and scrolls so that the cursor's tile is always drawn (its outline in the map's part).
static bool cursor_on_map(canvas_t *cv) {
    for (int y = 0; y < 138; y++) for (int x = 0; x < 128; x++) if (canvas_get(cv, x, y) == ui_rgb(UC_CURSOR)) return true;
    return false;
}

TEST(mod_and_encoder_a_zoom_the_map_by_default_and_the_tab_changes_it) {
    map_on_sample_rack();
    const control_id_t mod = CTL_KEY(1, 0);
    keymap_set(1 * KEY_COLS + 0, (key_fn_t){ACT_MOD, 0});
    ui_app.ui.map_zoom = 0;
    ev_press(mod); ev_turn(CTL_ENC_A, 1);
    CHECK_EQ(ui_app.ui.map_zoom, 1);
    ev_turn(CTL_ENC_A, -1); ev_turn(CTL_ENC_A, -1); ev_release(mod);
    CHECK_EQ(ui_app.ui.map_zoom, -1);
    CHECK(modifiers_set(MODL_MOD, CTL_ENC_A, (mod_entry_t){ME_ACTION, ACT_NONE, 0, {MACRO_NONE, 0, 0}}));   // taken off in the tab
    ev_press(mod); ev_turn(CTL_ENC_A, 1); ev_release(mod);
    CHECK_EQ(ui_app.ui.map_zoom, -1);
    modifiers_reset();                                                             // its Reset: back
    CHECK(modifiers_get(MODL_MOD, CTL_ENC_A).act == ACT_ZOOM);
}

TEST(the_zoom_widens_the_map_and_keeps_the_cursor_in_view) {
    map_on_sample_rack();
    ui_app.ui.rack_menu = true;                                                    // a menu open: no zoom
    CHECK(!synth_ui_map_zoom(&ui_app.ui, 1));
    ui_app.ui.rack_menu = false;
    const binding_t zoom_in = {CTL_ENC_A, IN_DELTA, MODS_ANY, ACT_ZOOM, 1};        // (as the MODIFIERS tab would give it to encoder A)
    ui_app.dirty = false;
    app_run_action(&ui_app, &zoom_in, (input_event_t){IN_DELTA, CTL_ENC_A, 1});
    CHECK_EQ(ui_app.ui.map_zoom, 1);
    CHECK(ui_app.dirty);
    CHECK(!synth_ui_map_zoom(&ui_app.ui, 1));                                      // the most it zooms in
    static uint16_t px[128 * 160];
    static canvas_t cv;
    CHECK(canvas_init(&cv, px, 128, 160));
    ui_colour_attach(&cv);
    nav_graph_t g;
    nav_build(&g, &ui_app.rack);
    ui_app.ui.now_ms = 0;                                                          // (no clock: the view on the cursor at once)
    if (DISPLAY_HEIGHT >= 160)
        for (int i = 0; i < NAV_NODES; i++) {
            if (g.node[i].kind == NODE_NONE) continue;
            ui_app.ui.row = i + 1;
            synth_ui_draw(&ui_app.ui, &ui_app.params, &ui_app.seq, &ui_app.rack, canvas_u8g2(&cv));
            CHECK(cursor_on_map(&cv));
        }
    ui_colour_attach(NULL);
    CHECK(synth_ui_map_zoom(&ui_app.ui, -5));                                      // out, stopped at the smallest graph
    CHECK_EQ(ui_app.ui.map_zoom, -1);
    CHECK(synth_ui_map_zoom(&ui_app.ui, 2));
    ui_app.ui.map_at = 1;                                                          // a node's page: no zoom
    CHECK(!synth_ui_map_zoom(&ui_app.ui, 1));
}

// Zoomed out (core/nav_force.h): the force graph on its own. Nodes started on top of each other end apart and still, within its 300
// steps; the same start gives the same picture. No walls: a long chain grows longer than the screen.
static void line_graph(nav_force_t *f) {
    nav_force_init(f, 62, 54, 8, 5.5f, 24, 150);
    for (int i = 0; i < 9; i++) nav_force_put(f, i, 60 + (float)(i % 2), 50);
    for (int i = 0; i + 1 < 6; i++) nav_force_audio(f, i, i + 1, NAV_STRONG);
    nav_force_mod(f, 6, 2, NAV_WEAK);
    nav_force_mod(f, 7, 0, NAV_STRONG);
}

TEST(the_force_graph_pushes_the_nodes_apart_and_comes_to_rest) {
    static nav_force_t f, again;
    line_graph(&f);
    int steps = 0;
    while (nav_force_step(&f)) steps++;
    CHECK(steps <= 300);
    CHECK(!f.moving);
    for (int i = 0; i < 9; i++) {
        for (int j = i + 1; j < 9; j++) {
            const float dx = f.x[i] - f.x[j], dy = f.y[i] - f.y[j];
            CHECK((dx < 0 ? -dx : dx) >= 2 * f.hw || (dy < 0 ? -dy : dy) >= 2 * f.hh);   // no two overlap
        }
    }
    const float strong = fabsf(f.x[7] - f.x[0]) + fabsf(f.y[7] - f.y[0]), weak = fabsf(f.x[6] - f.x[2]) + fabsf(f.y[6] - f.y[2]);
    CHECK(strong < weak);                                                          // a strong cable holds its ends closer than a weak one
    line_graph(&again);
    while (nav_force_step(&again)) {}
    CHECK(!memcmp(f.x, again.x, sizeof f.x) && !memcmp(f.y, again.y, sizeof f.y));
    static nav_force_t chain;                                                      // 16 nodes in a row, cables 31 px: past 128 px
    nav_force_init(&chain, 62, 54, 12, 8, 31, 0.26f * 31 * 31);
    for (int i = 0; i < 16; i++) nav_force_put(&chain, i, 62 + (float)(i % 4), 54 + (float)(i / 4));
    for (int i = 0; i + 1 < 16; i++) nav_force_audio(&chain, i, i + 1, NAV_STRONG);
    while (nav_force_step(&chain)) {}
    float x0 = 1e9f, x1 = -1e9f, y0 = 1e9f, y1 = -1e9f;
    for (int i = 0; i < 16; i++) {
        x0 = fminf(x0, chain.x[i]); x1 = fmaxf(x1, chain.x[i]); y0 = fminf(y0, chain.y[i]); y1 = fmaxf(y1, chain.y[i]);
    }
    CHECK(x1 - x0 > 128 || y1 - y0 > 160);
}

// The cables make the forces (the user, 2026-12-05: "audio cables are inserted on top and bottom of a box, and modulations are on the left
// or right, so many modulators don't crowd the left side"). Boxes of the map's zoom 0 (24 x 12), its numbers.
static void boxes(nav_force_t *f) {
    nav_tune_defaults();
    nav_force_init(f, 60, 60, 12, 6, nav_tune.rest[1], nav_tune.push * 28 * 28);
}
static float span(float a, float b) { return a > b ? a - b : b - a; }

TEST(an_audio_cable_puts_its_target_under_its_source) {
    static nav_force_t f;
    boxes(&f);
    nav_force_put(&f, 0, 60, 60);
    nav_force_put(&f, 1, 75, 50);                                                  // started beside it, a little above
    nav_force_audio(&f, 0, 1, NAV_STRONG);
    nav_force_settle(&f);
    CHECK(f.y[1] - f.y[0] > 2 * f.hh);                                             // below
    CHECK(span(f.x[1], f.x[0]) < f.hw);                                            // ... under it
}

// A path that splits and joins again (0 into 1 and 2, both into 3), started all in one column: 1 and 2 end side by side, on one row,
// neither hiding the other's cables.
TEST(two_parallel_paths_sit_side_by_side) {
    static nav_force_t f;
    boxes(&f);
    for (int i = 0; i < 4; i++) nav_force_put(&f, i, 60 + (float)(i == 2), 40 + 12 * (float)i);
    nav_force_audio(&f, 0, 1, NAV_STRONG);
    nav_force_audio(&f, 0, 2, NAV_STRONG);
    nav_force_audio(&f, 1, 3, NAV_STRONG);
    nav_force_audio(&f, 2, 3, NAV_STRONG);
    nav_force_settle(&f);
    CHECK(span(f.y[1], f.y[2]) < f.hh);
    CHECK(span(f.x[1], f.x[2]) >= 2 * f.hw);
    CHECK(f.y[1] > f.y[0] && f.y[3] > f.y[1] && f.y[3] > f.y[2]);
}

// Four modulators of one module, all started on its left: two end on its left, two on its right, each pair one above the other.
TEST(the_modulators_of_a_module_share_its_two_sides) {
    static nav_force_t f;
    boxes(&f);
    nav_force_put(&f, 0, 60, 60);
    for (int i = 1; i <= 4; i++) {
        nav_force_put(&f, i, 20 + (float)i, 40 + 10 * (float)i);
        nav_force_mod(&f, i, 0, NAV_WEAK);
    }
    nav_force_settle(&f);
    int left = 0, right = 0;                                                       // (beside it: a box width off, to a pixel: the
    for (int i = 1; i <= 4; i++) {                                                 // tuned `mod` puts them right against it)
        left += f.x[i] < f.x[0] - 2 * f.hw + 1;
        right += f.x[i] > f.x[0] + 2 * f.hw - 1;    }
    CHECK(left == 2 && right == 2);
}

// On a full rack the graph is bigger than the screen and the view glides after the cursor: on every node, at every zoom, its outline is on
// the map (the cursor's colour inside the map's part) once the view has arrived.
TEST(zoomed_out_the_view_scrolls_over_a_graph_bigger_than_the_screen) {
    if (DISPLAY_HEIGHT < 160) return;
    open_map();
    full_rack(&ui_app.rack);
    synth_ui_rebuild_pages(&ui_app.ui, &ui_app.rack);
    ui_app.ui.in_rack = true;
    ui_app.ui.menu_tab = tab_index_of(&ui_app.rack, TAB_RACK);
    static uint16_t px[128 * 160];
    static canvas_t cv;
    CHECK(canvas_init(&cv, px, 128, 160));
    ui_colour_attach(&cv);
    u8g2_t *g = canvas_u8g2(&cv);
    nav_graph_t gr;
    nav_build(&gr, &ui_app.rack);
    ui_app.ui.row = 1;
    ui_app.ui.now_ms = 1000;
    for (int zoom = 1; zoom >= -1; zoom--) {
        ui_app.ui.map_zoom = (int8_t)zoom;
        for (int k = 0; k < 400 && (k == 0 || synth_ui_map_animating(&ui_app.ui)); k++) {
            ui_app.ui.now_ms += 33;
            synth_ui_draw(&ui_app.ui, &ui_app.params, &ui_app.seq, &ui_app.rack, g);
        }
        for (int i = 0; i < NAV_NODES; i++) {
            if (gr.node[i].kind != NODE_MODULE && gr.node[i].kind != NODE_OUT) continue;
            ui_app.ui.row = i + 1;
            for (int k = 0; k < 60 && (k == 0 || synth_ui_map_animating(&ui_app.ui)); k++) {   // (the view glides there)
                ui_app.ui.now_ms += 33;
                synth_ui_draw(&ui_app.ui, &ui_app.params, &ui_app.seq, &ui_app.rack, g);
            }
            CHECK(cursor_on_map(&cv));
        }
    }
    ui_app.ui.now_ms = 0;
    ui_colour_attach(NULL);
}

// On the map: a zoom spreads or draws the graph in and its nodes glide to their rest (the app draws frames while they move), the cursor's
// node staying where it was on the screen; the cursor goes between the nodes and never onto a "+" (not on the map: a cursor left on one
// moves to the nearest node); a module deleted meanwhile leaves the graph, which moves again.
static void frame(void) { synth_ui_draw(&ui_app.ui, &ui_app.params, &ui_app.seq, &ui_app.rack, ui_app.display); }
static int map_move(int cur, char dir) { const ui_ctx_t c = ctx(); return scr_map_screen.move(&c, cur, dir); }
static int settle(int most) { int n = 0; while (synth_ui_map_animating(&ui_app.ui) && n < most) { ui_app.ui.now_ms += 33; frame(); n++; } return n; }

TEST(the_graph_floats_at_every_zoom_and_the_cursor_walks_its_nodes) {
    map_on_sample_rack();
    nav_graph_t g;
    nav_build(&g, &ui_app.rack);
    ui_app.ui.row = NAV_PLUSM + 1;                                                 // on the end's "+"
    ui_app.ui.now_ms = 1000;
    frame();
    CHECK(ui_app.ui.row >= 1 && ui_app.ui.row <= NAV_NODES && g.node[ui_app.ui.row - 1].kind != NODE_PLUS);   // off the "+"
    settle(400);
    CHECK(!synth_ui_map_animating(&ui_app.ui));                                    // (a new graph: laid out at once)
    for (int z = -1; z <= 1; z += 2) {                                             // out, then in: the nodes glide, then rest
        ui_app.ui.row = 1;
        frame();
        CHECK(synth_ui_map_zoom(&ui_app.ui, z));
        ui_app.ui.now_ms += 33;
        frame();
        CHECK(synth_ui_map_animating(&ui_app.ui));
        CHECK(settle(400) < 200);                                                  // (300 steps at most)
        CHECK(synth_ui_map_zoom(&ui_app.ui, -z));
        settle(400);
    }
    bool seen[NAV_NODES] = {false};                                                // every node on the graph reached, never a "+"
    int stack[NAV_NODES * 4], n = 0;
    stack[n++] = ui_app.ui.row - 1;
    seen[ui_app.ui.row - 1] = true;
    while (n) {
        const int at = stack[--n];
        for (int d = 0; d < 4; d++) {
            const int to = map_move(at, "udlr"[d]);
            if (to == COG_ROW - 1) continue;                                       // (up from the top: the cog, off the graph)
            if (to < 0 || seen[to]) continue;
            CHECK(g.node[to].kind == NODE_MODULE || g.node[to].kind == NODE_OUT || g.node[to].kind == NODE_VOICE);
            seen[to] = true;
            stack[n++] = to;
        }
    }
    for (int i = 0; i < NAV_NODES; i++)
        if (g.node[i].kind == NODE_MODULE || g.node[i].kind == NODE_OUT) CHECK(seen[i]);
    CHECK(rack_delete(&ui_app.rack, 3));                                           // the LFO goes: the graph moves again, one node fewer
    ui_app.ui.row = 1;
    ui_app.ui.now_ms += 33;
    frame();
    CHECK(synth_ui_map_animating(&ui_app.ui));
    settle(400);
    ui_app.ui.now_ms = 0;
}

// The nodes freeze where they are 750 ms after the graph was last set going (the user, 2026-12-06: "freeze the nodes in place after 750ms,
// then they stop wiggling"); a `force` command or a node joining sets it going again for another 750 ms.
static bool nodes_still(int frames) {                                              // no node moves over that many frames (33 ms apart)
    float x0[NAV_NODES], y0[NAV_NODES];
    for (int i = 0; i < NAV_NODES; i++) if (!synth_ui_map_node_at(i, &x0[i], &y0[i])) x0[i] = y0[i] = -1;
    for (int k = 0; k < frames; k++) { ui_app.ui.now_ms += 33; frame(); }
    for (int i = 0; i < NAV_NODES; i++) {
        float x, y;
        if (x0[i] >= 0 && synth_ui_map_node_at(i, &x, &y) && (x != x0[i] || y != y0[i])) return false;
    }
    return true;
}
TEST(the_nodes_freeze_750_ms_after_the_graph_was_set_going) {
    map_on_sample_rack();
    ui_app.ui.row = 1;
    ui_app.ui.now_ms = 1000;
    frame();
    settle(400);
    CHECK(synth_ui_map_zoom(&ui_app.ui, 1));                                       // a zoom: the graph glides to the new boxes ...
    ui_app.ui.now_ms += 33;
    frame();
    const uint32_t from = ui_app.ui.now_ms;
    CHECK(!nodes_still(3));                                                        // (it moves)
    while (ui_app.ui.now_ms - from < 750 - 33) { ui_app.ui.now_ms += 33; frame(); }
    ui_app.ui.now_ms += 66;
    frame();
    CHECK(nodes_still(120));                                                       // ... and stops at 750 ms, for good
    CHECK(nav_tune_set("push", nav_tune.push * 1.5f));                             // `force push ...`: set going again
    ui_app.ui.now_ms += 33;
    frame();
    CHECK(!nodes_still(3));
    for (int k = 0; k < 30; k++) { ui_app.ui.now_ms += 33; frame(); }
    CHECK(nodes_still(60));
    nav_tune_defaults();                                                           // (the numbers back, for the next tests)
    settle(400);
    ui_app.ui.now_ms = 0;
}

// Another sound uses the module numbers again (1, 2, 3 ...): a node is known by its number and its type, so a sound whose 3 is an LFO, not
// the oscillator 3 was, is laid out anew (at once), not morphed from the old sound's places (where it stuck, an envelope on a cable).
static void mods_rack(rack_t *r, int n) {                                          // 1 OC -> 2 FL -> DL; n LFOs and EGs on its cutoff
    rack_clear(r);
    rack_insert_row(r, 0, 0, MOD_OSC);
    rack_insert_row(r, 1, 0, MOD_FILTER);
    for (int i = 0; i < n; i++) {
        rack_insert_row(r, r->count, 0, i & 1 ? MOD_ENV : MOD_LFO);
        r->slot[r->count - 1].tgt_id = r->slot[1].id;
        r->slot[r->count - 1].tgt_param = MP_FL_CUT;
    }
    rack_insert_row(r, r->count, ROW_M, MOD_DELAY);
    rack_cables_from_rows(r);
    synth_ui_rebuild_pages(&ui_app.ui, r);
}
static void four_mods_rack(rack_t *r) { mods_rack(r, 4); }                       // 1 OC -> 2 FL -> 7 DL; 3..6 LFOs and EGs on its cutoff

TEST(another_sound_with_the_same_numbers_is_laid_out_anew) {
    map_on_sample_rack();
    ui_app.ui.row = 1;
    ui_app.ui.now_ms = 1000;
    frame();
    settle(400);
    CHECK(!synth_ui_map_animating(&ui_app.ui));
    four_mods_rack(&ui_app.rack);                                                  // 1 OC, 2 FL as before; 3 an LFO, was an oscillator ...
    CHECK(ui_app.rack.slot[2].id == 3);
    ui_app.ui.now_ms += 33;
    frame();
    CHECK(!synth_ui_map_animating(&ui_app.ui));
    ui_app.ui.now_ms = 0;
}

// A graph from scratch at the wide tiles is laid out with the boxes, then spread (scr_map.c force_spawn): the four modulators of a filter
// beside it, two on each side, the chain straight down (from scratch at the wide tiles, one stuck on the filter's cable under it).
// The known issue of beta 2.0 (fixed 2026-12-10): they came out 1 left, 3 right, one two tiles out: a modulator on its way to its side
// went through its target but not through the delay under it, and stopped in the slot of another.
TEST(four_modulators_laid_out_at_the_wide_tiles_sit_beside_their_target) {
    map_on_sample_rack();
    ui_app.ui.map_zoom = 1;
    ui_app.ui.row = 2;
    four_mods_rack(&ui_app.rack);
    ui_app.ui.now_ms = 1000;
    frame();
    settle(400);
    float fx, fy, x, y;
    CHECK(synth_ui_map_node_at(1, &fx, &fy));
    int left = 0, right = 0;
    for (int i = 2; i < 6; i++) {
        CHECK(synth_ui_map_node_at(i, &x, &y));
        if (x <= fx - 83) left++;                                                  // (a wide tile is 84 px: beside it, not over it, to a
        else if (x >= fx + 83) right++;                                            // pixel: the tuned `mod` puts them right against it)
        else printf("    modulator %d at %.1f, the filter at %.1f\n", i, x, fx);
    }
    CHECK_EQ(left, 2);
    CHECK_EQ(right, 2);
    CHECK(synth_ui_map_node_at(6, &x, &y));                                        // the delay under the filter
    CHECK(y > fy && fabsf(x - fx) < 42);
    ui_app.ui.map_zoom = 0;
    ui_app.ui.now_ms = 0;
}

// The modulators of one module at every zoom, 1 to 6 of them: shared out on its two sides (one more on a side at most), each side's in
// one column right beside it (none further out), none on top of another.
TEST(a_modules_modulators_share_its_two_sides_at_every_zoom) {
    for (int zoom = -1; zoom <= 1; zoom++)
        for (int n = 1; n <= 6; n++) {
            map_on_sample_rack();
            ui_app.ui.map_zoom = (int8_t)zoom;
            ui_app.ui.row = 2;
            mods_rack(&ui_app.rack, n);
            ui_app.ui.now_ms = 1000;
            frame();
            settle(400);
            float fx, fy, x[6], y[6];
            CHECK(synth_ui_map_node_at(1, &fx, &fy));
            int left = 0, right = 0;
            float lx = 0, rx = 0;
            for (int i = 0; i < n; i++) {
                CHECK(synth_ui_map_node_at(2 + i, &x[i], &y[i]));
                if (x[i] < fx) { left++; lx = x[i]; } else { right++; rx = x[i]; }
            }
            const bool even = abs(left - right) <= 1;
            bool column = true, apart = true;
            for (int i = 0; i < n; i++) {
                column &= fabsf(x[i] - (x[i] < fx ? lx : rx)) < 2;
                for (int j = 0; j < i; j++) apart &= fabsf(x[i] - x[j]) >= 2 || fabsf(y[i] - y[j]) >= 2;
            }
            if (!even || !column || !apart) {
                printf("    zoom %d, %d modulators, the filter at %.1f,%.1f:", zoom, n, fx, fy);
                for (int i = 0; i < n; i++) printf(" %.1f,%.1f", x[i], y[i]);
                printf("\n");
            }
            CHECK(even);
            CHECK(column);
            CHECK(apart);
        }
    ui_app.ui.map_zoom = 0;
    ui_app.ui.now_ms = 0;
}

// The layout's numbers, live (the serial command `force`): a name and a value in its range change one and set the map moving again; an
// unknown name or a value out of range changes nothing; the line printed names them all.
TEST(the_layouts_numbers_change_live_and_the_map_settles_again) {
    map_on_sample_rack();
    ui_app.ui.now_ms = 1000;
    frame();
    settle(400);
    CHECK(!synth_ui_map_animating(&ui_app.ui));
    const nav_tune_t was = nav_tune;
    CHECK(!nav_tune_set("nothing", 1));
    CHECK(!nav_tune_set("rest", -5));
    CHECK(!memcmp(&was, &nav_tune, sizeof was));
    CHECK(nav_tune_set("rest", 44));
    CHECK(nav_tune.rest[1] == 44.0f);
    ui_app.ui.now_ms += 33;
    frame();
    CHECK(synth_ui_map_animating(&ui_app.ui));
    char line[256];
    nav_tune_format(line, sizeof line);
    CHECK(strstr(line, "rest 44") != NULL && strstr(line, "rest_out ") != NULL && strstr(line, "cross ") != NULL && strstr(line, "damp ") != NULL);
    CHECK(nav_tune_set("defaults", 0));
    CHECK(nav_tune.rest[1] == was.rest[1]);
    settle(400);
    ui_app.ui.now_ms = 0;
}

// A quick move while the view still glides (the user, 2026-12-10: "the animation isn't triggered if the user moves too quickly"): at
// HWV2's frame rate (a frame every 60 ms) a frame shows at most about half of the way left, never most of it.
TEST(a_quick_move_still_glides_at_the_boards_frame_rate) {
    open_map();
    full_rack(&ui_app.rack);
    synth_ui_rebuild_pages(&ui_app.ui, &ui_app.rack);
    ui_app.ui.in_rack = true;
    ui_app.ui.menu_tab = tab_index_of(&ui_app.rack, TAB_RACK);
    ui_app.ui.map_zoom = 1;
    ui_app.ui.row = 1;
    ui_app.ui.now_ms = 1000;
    for (int k = 0; k < 400 && (k == 0 || synth_ui_map_animating(&ui_app.ui)); k++) { ui_app.ui.now_ms += 33; frame(); }
    ui_app.ui.row = (uint8_t)ui_app.rack.count;                                    // far away: the last module
    ui_app.ui.now_ms += 60;
    frame();
    int x0, y0, x1, y1, xe, ye;
    synth_ui_map_view(&x0, &y0);
    ui_app.ui.row = 1;                                                             // and straight back, the view still gliding
    ui_app.ui.now_ms += 60;
    frame();
    synth_ui_map_view(&x1, &y1);
    for (int k = 0; k < 60 && synth_ui_map_animating(&ui_app.ui); k++) { ui_app.ui.now_ms += 60; frame(); }
    synth_ui_map_view(&xe, &ye);
    const int dx = abs(xe - x0), dy = abs(ye - y0);
    CHECK(dx + dy > 20);                                                           // (it had a way to go)
    if (dx >= dy) CHECK(abs(x1 - x0) * 10 <= dx * 6);
    else CHECK(abs(y1 - y0) * 10 <= dy * 6);
    ui_app.ui.now_ms = 0;
}

// A zoom keeps the cursor's node where it was on the screen (then the view glides on if it must): the user, 2026-12-05, "not screen
// teleport". Its outline's top left, before and right after.
static bool outline_at(canvas_t *cv, int *x, int *y) {
    for (int yy = 0; yy < 138; yy++) for (int xx = 0; xx < 128; xx++) if (canvas_get(cv, xx, yy) == ui_rgb(UC_CURSOR)) { *x = xx; *y = yy; return true; }
    return false;
}
TEST(a_zoom_keeps_the_cursors_node_in_place_on_the_screen) {
    if (DISPLAY_HEIGHT < 160) return;
    map_on_sample_rack();
    static uint16_t px[128 * 160];
    static canvas_t cv;
    CHECK(canvas_init(&cv, px, 128, 160));
    ui_colour_attach(&cv);
    u8g2_t *g = canvas_u8g2(&cv);
    ui_app.ui.row = 2;                                                             // the filter
    ui_app.ui.now_ms = 1000;
    synth_ui_draw(&ui_app.ui, &ui_app.params, &ui_app.seq, &ui_app.rack, g);
    int x0, y0, x1, y1;
    CHECK(outline_at(&cv, &x0, &y0));
    CHECK(synth_ui_map_zoom(&ui_app.ui, -1));
    synth_ui_draw(&ui_app.ui, &ui_app.params, &ui_app.seq, &ui_app.rack, g);       // (no time gone: the same frame's place)
    CHECK(outline_at(&cv, &x1, &y1));
    CHECK(abs(x1 - x0) <= 1 && abs(y1 - y0) <= 1);
    ui_colour_attach(NULL);
    while (synth_ui_map_animating(&ui_app.ui)) { ui_app.ui.now_ms += 33; frame(); }
    ui_app.ui.now_ms = 0;
}

// The node's menu, the same at every zoom (ADR-054 step 3; the user: "the options available in both zoom levels must be available too").
// Its items in their order (scr_map.c k_items): ui->row of item i is MENU_ROW(i).
enum { MI_EDIT, MI_PATCH, MI_ALGO, MI_INIT, MI_STACK, MI_LP, MI_MUTE, MI_COPY, MI_PASTE, MI_REMOVE, MI_INSERT, MI_ADDMOD, MI_CONNECT, MI_AUDIO, MI_K0, MI_PARA = MI_K0 + 20, MI_PENV, MI_UNLINK, MI_DELETE, MI_FPRM, MI_FDPTH,
       MI_CPRM, MI_CPORT, MI_CAMT };
#define MI_K(k)  (MI_K0 + 2 * (k))                     // cable row k (each followed by its In, shown for a cable into a Mixer)
#define MI_KIN(k) (MI_K0 + 2 * (k) + 1)
static void push_on(int node) { ui_app.ui.row = node + 1; frame(); ev(UI_LATCH); frame(); }
static void focus_item(int i) { ui_app.ui.row = MENU_ROW(i); }
// A push on Delete / Remove, and the Yes to the app's question (here without the app: ui->del_ask / del_ok).
static bool ev_delete(void) {
    ev(UI_LATCH);
    CHECK(ui_app.ui.del_ask[0]);
    ui_app.ui.del_ask[0] = 0;
    ui_app.ui.del_ok = true;
    return ev(UI_LATCH);
}
// The menu's rows as the joystick walks down them from the first (ui->row values), and their count.
static int walk_menu(int *rows) {
    int n = 0;
    rows[n++] = ui_app.ui.row;
    for (int k = 0; k < 30; k++) {
        const int before = ui_app.ui.row;
        ev(UI_NAV_DOWN);
        if (ui_app.ui.row == before) break;
        rows[n++] = ui_app.ui.row;
    }
    return n;
}

TEST(a_push_opens_the_same_menu_at_every_zoom) {
    int want_fl[32], want_lf[32], n_fl = 0, n_lf = 0;
    for (int z = 1; z >= -1; z--) {
        map_on_sample_rack();                                                      // slot 1 the filter, 3 the LFO -> the filter
        ui_app.ui.map_zoom = (int8_t)z;
        frame();
        int rows[32];
        push_on(1);                                                                // the filter: Edit first, Audio to, its cable, Para ...
        CHECK(ui_app.ui.rack_menu);
        CHECK_EQ(ui_app.ui.row, MENU_ROW(MI_EDIT));
        int n = walk_menu(rows);
        if (z == 1) { n_fl = n; memcpy(want_fl, rows, sizeof rows); }
        CHECK_EQ(n, n_fl);
        for (int k = 0; k < n && k < n_fl; k++) CHECK_EQ(rows[k], want_fl[k]);
        bool audio = false, para = false, cable = false, del = false;
        for (int k = 0; k < n; k++) {
            audio |= rows[k] == MENU_ROW(MI_AUDIO); para |= rows[k] == MENU_ROW(MI_PARA);
            cable |= rows[k] == MENU_ROW(MI_K0); del |= rows[k] == MENU_ROW(MI_DELETE);
        }
        CHECK(audio && para && cable && del);
        ev(UI_BACK);
        CHECK(!ui_app.ui.rack_menu);
        push_on(3);                                                                // the LFO: Edit, Add mod, Mod to, its target, Disconnect all, Delete
        n = walk_menu(rows);
        if (z == 1) { n_lf = n; memcpy(want_lf, rows, sizeof rows); }
        CHECK_EQ(n, n_lf);
        for (int k = 0; k < n && k < n_lf; k++) CHECK_EQ(rows[k], want_lf[k]);
        CHECK_EQ(rows[0], MENU_ROW(MI_EDIT));
        CHECK_EQ(rows[1], MENU_ROW(MI_ADDMOD));
        CHECK_EQ(rows[2], MENU_ROW(MI_CONNECT));
    }
}

// Mod to, Disconnect all and Delete, at the tiles' zoom and zoomed out: Mod to chooses with a push on the target (the module itself, the
// OUT refused, the choosing goes on), then the new target's Prm and Dpth; Back or a zoom cancels (a popup says so).
TEST(mod_to_disconnect_all_and_delete_at_every_zoom) {
    for (int z = 0; z >= -1; z--) {
        map_on_sample_rack();                                                      // slot 1 the filter, 2 the second oscillator, 3 the LFO -> the filter
        const ui_ctx_t c = ctx();
        ui_app.ui.map_zoom = (int8_t)z;
        frame();
        push_on(3);
        focus_item(MI_UNLINK);
        ev(UI_LATCH);                                                              // Disconnect all
        CHECK_EQ(ui_app.rack.slot[3].tgt_id, 0);
        CHECK(ui_app.ui.rack_dirty);
        CHECK(!ui_app.ui.rack_menu);
        CHECK_EQ(ui_app.ui.row, 4);                                                // back on the LFO

        push_on(3);
        focus_item(MI_CONNECT);
        ev(UI_LATCH);                                                              // Mod to: now choosing
        CHECK_EQ(ui_app.ui.map_act, 2);
        CHECK(!ui_app.ui.rack_menu);
        push_on(3);                                                                // itself: refused, still choosing
        CHECK_STR(ui_app.ui.rack_msg, "Pick another module");
        CHECK_EQ(ui_app.ui.map_act, 2);
        push_on(NAV_OUT);
        CHECK_STR(ui_app.ui.rack_msg, "OUT takes no modulation");
        CHECK_EQ(ui_app.ui.map_act, 2);
        push_on(2);                                                                // the second oscillator: taken; then its parameter and depth
        CHECK_EQ(ui_app.rack.slot[3].tgt_id, ui_app.rack.slot[2].id);
        CHECK(ui_app.ui.rack_menu);
        CHECK_EQ(ui_app.ui.map_act, 3);
        CHECK_EQ(ui_app.ui.row, MENU_ROW(MI_FPRM));
        ev(UI_NAV_DOWN);
        CHECK_EQ(ui_app.ui.row, MENU_ROW(MI_FDPTH));                               // Dpth, and nothing else
        ev(UI_NAV_DOWN);
        CHECK_EQ(ui_app.ui.row, MENU_ROW(MI_FDPTH));
        CHECK(scr_map_screen.back(&c));
        CHECK(!ui_app.ui.rack_menu);
        CHECK_EQ(ui_app.ui.map_act, 0);

        ui_app.ui.rack_msg[0] = 0;                                                 // a zoom while choosing: cancelled, and the zoom happens
        push_on(3);
        focus_item(MI_CONNECT);
        ev(UI_LATCH);
        CHECK_EQ(ui_app.ui.map_act, 2);
        const int dz = z > -1 ? -1 : 1;
        CHECK(synth_ui_map_zoom(&ui_app.ui, dz));
        CHECK_EQ(ui_app.ui.map_act, 0);
        CHECK_EQ(ui_app.ui.map_zoom, z + dz);
        CHECK_STR(ui_app.ui.rack_msg, "Connect cancelled");
        frame();
        ui_app.ui.rack_msg[0] = 0;                                                 // Back while choosing: cancelled
        push_on(3);
        focus_item(MI_CONNECT);
        ev(UI_LATCH);
        CHECK(scr_map_screen.back(&c));
        CHECK_EQ(ui_app.ui.map_act, 0);
        CHECK_STR(ui_app.ui.rack_msg, "Connect cancelled");
        CHECK_EQ(ui_app.rack.slot[3].tgt_id, ui_app.rack.slot[2].id);            // (nothing changed)

        const int count = ui_app.rack.count;                                       // Delete
        push_on(2);
        focus_item(MI_DELETE);
        ev_delete();
        CHECK_EQ(ui_app.rack.count, count - 1);
        CHECK_EQ(ui_app.rack.slot[2].tgt_id, 0);                                   // (the LFO, now slot 2, lost its target with it)
        CHECK_EQ(ui_app.ui.map_act, 0);
        CHECK(!ui_app.ui.rack_menu);
    }
}

// Audio to, the cable rows and a second target, at the tiles' zoom and zoomed out: a push on a module that takes audio makes a cable and
// shows its Lvl; a cable row's left / right sets its level, a push removes it; Mod to on a modulator that has a target already makes a
// cable with its own Prm and Dpth.
TEST(audio_to_and_the_cable_rows_at_every_zoom) {
    for (int z = 0; z >= -1; z--) {
        map_on_sample_rack();                                                      // slot 0 OSC -> 1 FILTER, 2 OSC, 3 LFO -> the filter (and their cables)
        const ui_ctx_t c = ctx();
        CHECK(rack_insert_row(&ui_app.rack, 3, 1, MOD_FILTER));                    // a filter with no cables (slot 3; the LFO now 4)
        synth_ui_rebuild_pages(&ui_app.ui, &ui_app.rack);
        const int audio = ui_app.rack.n_cables;                                    // (the sample rack's own)
        ui_app.ui.map_zoom = (int8_t)z;
        frame();
        push_on(0);                                                                // the first oscillator: Audio to
        focus_item(MI_AUDIO);
        ev(UI_LATCH);
        CHECK_EQ(ui_app.ui.map_act, 4);                                            // choosing (audio)
        push_on(2);                                                                // an oscillator: takes no audio
        CHECK(strstr(ui_app.ui.rack_msg, "takes no audio") != NULL);
        push_on(3);                                                                // the new filter: taken
        CHECK_EQ(ui_app.rack.n_cables, audio + 1);
        CHECK_EQ(ui_app.rack.cable[audio].kind, CABLE_AUDIO);
        CHECK_EQ(ui_app.ui.map_act, 5);                                            // its Lvl, alone
        CHECK_EQ(ui_app.ui.row, MENU_ROW(MI_CAMT));
        ev(UI_NAV_LEFT);                                                           // 1.00 -> 0.95
        CHECK_EQ((int)(ui_app.rack.cable[audio].amt * 100 + 0.5f), 95);
        ev(UI_LATCH);                                                              // a push keeps it and closes (Back does too)
        CHECK(!ui_app.ui.rack_menu);
        CHECK_EQ(ui_app.ui.map_act, 0);
        CHECK_EQ(ui_app.rack.n_cables, audio + 1);
        CHECK_EQ(ui_app.ui.row, 1);                                                // back on the oscillator

        push_on(0);                                                                // its rows: its cable to the first filter, then the new one
        focus_item(MI_K0);
        const int k0 = rack_audio_cable(&ui_app.rack, 0, 1, 0);
        CHECK(k0 >= 0);
        ev(UI_NAV_LEFT);                                                           // that cable's level
        CHECK_EQ((int)(ui_app.rack.cable[k0].amt * 100 + 0.5f), 95);
        ev(UI_NAV_DOWN);
        CHECK_EQ(ui_app.ui.row, MENU_ROW(MI_K(1)));
        ev(UI_LATCH);                                                              // a push: that cable goes
        CHECK_EQ(ui_app.rack.n_cables, audio);
        CHECK(rack_audio_cable(&ui_app.rack, 0, 3, 0) < 0);
        CHECK_STR(ui_app.ui.rack_msg, "Cable removed");
        CHECK(ui_app.ui.rack_menu);                                                // (the menu stays)
        CHECK(scr_map_screen.back(&c));

        push_on(4);                                                                // the LFO, on the filter already: Mod to the oscillator too
        focus_item(MI_CONNECT);
        ev(UI_LATCH);
        push_on(0);
        CHECK_EQ(ui_app.rack.n_cables, audio + 1);
        CHECK_EQ(ui_app.rack.cable[audio].kind, CABLE_MOD);
        CHECK_EQ(ui_app.rack.slot[4].tgt_id, ui_app.rack.slot[1].id);              // (its first target stays)
        CHECK_EQ(ui_app.ui.map_act, 5);                                            // the cable's Prm and Dpth
        CHECK_EQ(ui_app.ui.row, MENU_ROW(MI_CPRM));
        ev(UI_NAV_RIGHT);                                                          // the next parameter
        CHECK_EQ(ui_app.rack.cable[audio].param, 1);
        ev(UI_NAV_DOWN);
        CHECK_EQ(ui_app.ui.row, MENU_ROW(MI_CAMT));
        ev(UI_LATCH);                                                              // a push on its Dpth: kept, closed
        CHECK(!ui_app.ui.rack_menu);
        CHECK_EQ(ui_app.rack.cable[audio].param, 1);
        push_on(4);                                                                // its two targets, two rows; the first removed, the cable takes its place
        focus_item(MI_K0);
        ev(UI_LATCH);
        CHECK_EQ(ui_app.rack.slot[4].tgt_id, ui_app.rack.slot[0].id);
        CHECK_EQ(ui_app.rack.slot[4].tgt_param, 1);
        CHECK_EQ(ui_app.rack.n_cables, audio);
    }
}


// Audio to a Mixer (the user, 2026-12-09: the popup chose the level, not the input): the new cable takes the first input with nothing in,
// its In row (above Lvl) moves it to another, left / right, wrapping; a push keeps it and closes.
TEST(audio_to_a_mixer_picks_its_input) {
    map_on_sample_rack();                                                          // slot 0 OSC -> 1 FILTER, 2 OSC, 3 LFO -> the filter
    CHECK(rack_insert_row(&ui_app.rack, 3, 1, MOD_MIXER));                         // a Mixer with no cables (slot 3)
    synth_ui_rebuild_pages(&ui_app.ui, &ui_app.rack);
    const int base = ui_app.rack.n_cables;
    frame();
    push_on(0);                                                                    // the first oscillator: Audio to the Mixer
    focus_item(MI_AUDIO);
    ev(UI_LATCH);
    push_on(3);
    CHECK_EQ(ui_app.rack.n_cables, base + 1);
    CHECK_EQ(ui_app.rack.cable[base].param, 0);                                    // in1
    CHECK_EQ(ui_app.ui.row, MENU_ROW(MI_CPORT));                                   // its In first, then its Lvl
    ev(UI_NAV_RIGHT);
    CHECK_EQ(ui_app.rack.cable[base].param, 1);                                    // in2
    ev(UI_NAV_LEFT); ev(UI_NAV_LEFT);
    CHECK_EQ(ui_app.rack.cable[base].param, 3);                                    // wraps: in4
    ev(UI_NAV_DOWN);
    CHECK_EQ(ui_app.ui.row, MENU_ROW(MI_CAMT));
    ev(UI_LATCH);                                                                  // kept, closed
    CHECK(!ui_app.ui.rack_menu);

    push_on(2);                                                                    // the second oscillator: the first input with nothing in
    focus_item(MI_AUDIO);
    ev(UI_LATCH);
    push_on(3);
    CHECK_EQ(ui_app.rack.n_cables, base + 2);
    CHECK_EQ(ui_app.rack.cable[base + 1].param, 0);
    ev(UI_NAV_LEFT);                                                               // in4 has the first's cable: inputs share, so it takes it
    CHECK_EQ(ui_app.rack.cable[base + 1].param, 3);
    CHECK_EQ(rack_audio_cable(&ui_app.rack, 0, 3, 3), base);                       // (the first's stays where it was)
    CHECK(scr_map_screen.back(&(ui_ctx_t){&ui_app.ui, &ui_app.rack, 0, &ui_app.params, &ui_app.seq}));

    // the cable rows (the user, 2026-12-10: "add In to the existing cable rows too"): the first oscillator's cables, to the filter (one
    // input: no In) and to the Mixer's in4 (its In under it)
    push_on(0);
    focus_item(MI_K(0));
    int rows[40];
    const int n = walk_menu(rows);
    bool in0 = false, in1 = false;
    for (int k = 0; k < n; k++) { in0 |= rows[k] == MENU_ROW(MI_KIN(0)); in1 |= rows[k] == MENU_ROW(MI_KIN(1)); }
    CHECK(!in0);                                                                   // the filter's cable: no In
    CHECK(in1);                                                                    // the Mixer's: In
    focus_item(MI_KIN(1));
    ev(UI_NAV_RIGHT);                                                              // in4 -> in1 (wraps)
    CHECK_EQ(ui_app.rack.cable[base].param, 0);
    ev(UI_NAV_RIGHT);
    CHECK_EQ(ui_app.rack.cable[base].param, 1);
    ev(UI_LATCH);                                                                  // a push on In removes nothing
    CHECK_EQ(ui_app.rack.n_cables, base + 2);
    CHECK(ui_app.ui.rack_menu);
}

// rack_cable_cycle_port: an audio cable into a Mixer only; it never lands on an input that cable's source already feeds.
TEST(a_cables_input_skips_the_ones_its_source_feeds) {
    rack_t r;
    sample_rack(&r);
    CHECK(rack_insert_row(&r, 3, 1, MOD_MIXER));
    CHECK_EQ(rack_audio_port(&r, 0, 3), 0);
    CHECK(rack_audio_connect(&r, 0, 3, 0));
    CHECK_EQ(rack_audio_port(&r, 0, 3), 1);                                        // its next cable: in2
    CHECK(rack_audio_connect(&r, 0, 3, 1));
    const int k = rack_audio_cable(&r, 0, 3, 0);
    CHECK(rack_cable_cycle_port(&r, k, +1));                                       // in1 -> in3 (in2 is its own already)
    CHECK_EQ(r.cable[k].param, 2);
    CHECK(!rack_cable_cycle_port(&r, rack_audio_cable(&r, 0, 1, 0), +1));          // a filter has one input
}

// rack_unlink: every modulation cable of a module, both ways, a motion sequencer's lanes too; false when it had none.
TEST(disconnect_all_removes_a_modules_cables_both_ways) {
    rack_t r;
    sample_rack(&r);
    CHECK(rack_insert_row(&r, r.count, 0, MOD_ENV));
    const int env = r.count - 1;
    CHECK(rack_set_target(&r, env, 3, 0));                                         // the envelope modulates the LFO, which modulates the filter
    CHECK(rack_unlink(&r, 3));
    CHECK_EQ(r.slot[3].tgt_id, 0);
    CHECK_EQ(r.slot[env].tgt_id, 0);
    CHECK(!rack_unlink(&r, 3));
    CHECK(rack_insert_row(&r, r.count, 0, MOD_MSEQ));
    const int ms = r.count - 1;
    ms_pattern_t *p = rack_ms(&r, ms);
    p->lane[0].tgt_id = r.slot[1].id;                                              // a lane on the filter
    CHECK(rack_unlink(&r, 1));
    CHECK_EQ(p->lane[0].tgt_id, 0);
    p->lane[1].tgt_id = r.slot[0].id;
    CHECK(rack_unlink(&r, ms));                                                    // the sequencer's own lanes
    CHECK_EQ(p->lane[1].tgt_id, 0);
}

/* ---------------- editing on the map: the rack's menu on its nodes ---------------- */

static int find_slot(module_type_t t, int from) { for (int i = from; i < ui_app.rack.count; i++) if (ui_app.rack.slot[i].type == t) return i; return -1; }

static void map_on(synth_type_t type);
extern int ui_stub_builds;                                                         // tools/host/ui_stubs.c

/* ---------------- adding modules (the user, 2026-12-04): Insert placed by the joystick, Add mod, a source's Audio to ---------------- */

static bool wired(int a, int b) { return rack_audio_cable(&ui_app.rack, a, b, 0) >= 0; }

// The OUT (Edit: the backtrack's page): Insert, its type by left / right; the new module goes in before the OUT, at the end of the signal, and a
// push leaves it there.
TEST(the_outs_insert_adds_a_module_at_the_end_of_the_signal) {
    map_on_sample_rack();
    const int count = ui_app.rack.count;
    push_on(NAV_OUT);
    CHECK(ui_app.ui.rack_menu);
    CHECK_EQ(ui_app.ui.row, MENU_ROW(MI_EDIT));
    ev(UI_NAV_DOWN);
    CHECK_EQ(ui_app.ui.row, MENU_ROW(MI_INSERT));
    CHECK(!rack_is_modulator((module_type_t)ui_app.ui.rack_type));                // a type that fits the signal
    for (int k = 0; k < MOD_TYPE_COUNT && ui_app.ui.rack_type != MOD_SAT; k++) ev(UI_NAV_RIGHT);
    CHECK_EQ(ui_app.ui.rack_type, MOD_SAT);
    ev(UI_LATCH);
    CHECK_EQ(ui_app.rack.count, count + 1);
    const int sa = find_slot(MOD_SAT, 0);                                          // after the reverb, before OUT
    CHECK(sa >= 0 && wired(5, sa) && wired(sa, RACK_OUT) && !wired(5, RACK_OUT));
    frame();
    ev(UI_LATCH);                                                                  // left there
    CHECK(ui_app.ui.rack_dirty);
    CHECK(!ui_app.ui.rack_menu);
    CHECK_EQ(ui_app.ui.map_act, 0);
    CHECK(sa >= 0 && wired(5, sa) && wired(sa, RACK_OUT));
}

// Insert on a module: the new one is on the map at once, after it; the joystick moves it, up and down the signal and to the side, every
// place once; a push leaves it there. The rack was OC1 (0) -> FL (1) -> DL (4) -> RV (5) -> OUT, OC2 (2) -> DL.
TEST(insert_places_the_new_module_by_the_joystick) {
    for (int z = 1; z >= -1; z--) {
        map_on_sample_rack();
        ui_app.ui.map_zoom = (int8_t)z;
        frame();
        push_on(1);
        ui_app.ui.rack_type = MOD_SAT;
        focus_item(MI_INSERT);
        ev(UI_LATCH);
        const int sa = find_slot(MOD_SAT, 0);
        CHECK(sa >= 0);
        if (sa < 0) return;
        CHECK_EQ(ui_app.ui.map_act, 6);                                            // placing
        CHECK(!ui_app.ui.rack_menu);
        CHECK_EQ(ui_app.ui.row, sa + 1);                                           // the cursor on it
        CHECK(wired(1, sa) && wired(sa, 4) && !wired(1, 4));                      // after the filter
        frame();
        ev(UI_NAV_UP);                                                             // before it
        CHECK(wired(0, sa) && wired(sa, 1) && wired(1, 4) && !wired(0, 1));
        ev(UI_NAV_UP);                                                             // (after OC1 is the same place; nothing further up)
        CHECK(wired(0, sa) && wired(sa, 1));
        ev(UI_NAV_DOWN);                                                           // after the filter again
        CHECK(wired(1, sa) && wired(sa, 4));
        ev(UI_NAV_DOWN);                                                           // before the delay: all that goes into it (the filter and OC2)
        CHECK(wired(1, sa) && wired(2, sa) && wired(sa, 4) && !wired(1, 4) && !wired(2, 4));
        ev(UI_NAV_DOWN);
        CHECK(wired(4, sa) && wired(sa, 5) && wired(2, 4));
        ev(UI_NAV_DOWN);
        CHECK(wired(5, sa) && wired(sa, RACK_OUT));
        ev(UI_NAV_DOWN);                                                           // (the end)
        CHECK(wired(5, sa) && wired(sa, RACK_OUT));
        ev(UI_NAV_UP);
        CHECK(wired(4, sa) && wired(sa, 5));
        ev(UI_LATCH);                                                              // here
        CHECK_EQ(ui_app.ui.map_act, 0);
        CHECK(ui_app.ui.rack_dirty);
        CHECK_EQ(ui_app.ui.row, sa + 1);
        CHECK(wired(4, sa) && wired(sa, 5));
        CHECK_EQ(ui_app.rack.slot[sa].type, MOD_SAT);

        push_on(sa);                                                               // Delete: the path whole again
        focus_item(MI_DELETE);
        ev_delete();
        CHECK(find_slot(MOD_SAT, 0) < 0);
        CHECK(wired(4, 5));
    }
}

// Back takes the module out again, with the values a knob moved meanwhile; another screen does too.
TEST(insert_is_cancelled_by_back_and_by_leaving_the_map) {
    map_on_sample_rack();
    static rack_t before;
    before = ui_app.rack;
    push_on(1);
    ui_app.ui.rack_type = MOD_SAT;
    focus_item(MI_INSERT);
    ev(UI_LATCH);
    ui_app.rack.slot[1].v[MP_FL_RES] = 0.75f;                                      // (a knob, while it is placed)
    ev(UI_NAV_DOWN);
    const ui_ctx_t c = ctx();
    CHECK(scr_map_screen.back(&c));
    CHECK_EQ(ui_app.ui.map_act, 0);
    CHECK_EQ(ui_app.rack.count, before.count);
    CHECK_EQ(ui_app.rack.n_cables, before.n_cables);
    CHECK(!memcmp(ui_app.rack.cable, before.cable, sizeof before.cable[0] * (size_t)before.n_cables));
    CHECK(ui_app.rack.slot[1].v[MP_FL_RES] == 0.75f);
    CHECK_STR(ui_app.ui.rack_msg, "Insert cancelled");

    push_on(1);
    focus_item(MI_INSERT);
    ev(UI_LATCH);
    CHECK_EQ(ui_app.ui.map_act, 6);
    synth_ui_go(&ui_app.ui, &ui_app.rack, SYNTH_GO_MACHINE);
    ev_idle(1);
    CHECK_EQ(ui_app.ui.map_act, 0);
    CHECK_EQ(ui_app.rack.count, before.count);
    CHECK(synth_ui_where(&ui_app.ui, &ui_app.rack) == SYNTH_GO_MACHINE && ui_app.ui.row == 1);
}

// OUT and the voice have Insert too, a modulator has not (its Add mod).
TEST(insert_is_on_out_and_the_voice_not_on_a_modulator) {
    map_on_sample_rack();
    int rows[32];
    push_on(NAV_OUT);
    CHECK_EQ(walk_menu(rows), 2);
    CHECK(rows[0] == MENU_ROW(MI_EDIT) && rows[1] == MENU_ROW(MI_INSERT));
    ui_app.ui.rack_type = MOD_SAT;
    ev(UI_LATCH);
    int sa = find_slot(MOD_SAT, 0);
    CHECK(sa >= 0 && wired(5, sa) && wired(sa, RACK_OUT));                        // before OUT
    ev(UI_LATCH);
    push_on(3);                                                                    // the LFO
    for (int k = walk_menu(rows) - 1; k >= 0; k--) CHECK(rows[k] != MENU_ROW(MI_INSERT));
    ev(UI_BACK);

    map_on(SYNTH_FM);
    const int dl = find_slot(MOD_DELAY, 0);
    push_on(NAV_VOICE);
    for (int k = 0; k < MOD_TYPE_COUNT; k++) {                                      // FM: no source, no resonator (they run per voice, which does not play there)
        focus_item(MI_INSERT);
        ev(UI_NAV_RIGHT);
        CHECK(!rack_type_voice_only((module_type_t)ui_app.ui.rack_type));
    }
    ui_app.ui.rack_type = MOD_SAT;
    ev(UI_LATCH);
    sa = find_slot(MOD_SAT, 0);
    CHECK(dl >= 0 && sa >= 0 && wired(RACK_VOICE, sa) && wired(sa, dl) && !wired(RACK_VOICE, dl));
    ev(UI_BACK);                                                                   // (its routes implied again, as they were)
    CHECK_EQ(rack_audio_outs(&ui_app.rack, RACK_VOICE), 0);
}

// A source goes nowhere by itself: its Audio to chooses right away, on the node it was added from when that takes audio.
TEST(a_source_added_chooses_where_it_goes) {
    map_on_sample_rack();
    const int count = ui_app.rack.count;
    push_on(1);
    ui_app.ui.rack_type = MOD_OSC;
    focus_item(MI_INSERT);
    ev(UI_LATCH);
    CHECK_EQ(ui_app.rack.count, count + 1);
    CHECK_EQ(ui_app.ui.map_act, 4);                                                // choosing (audio)
    CHECK_EQ(ui_app.ui.map_src, count + 1);
    CHECK_EQ(ui_app.ui.row, 2);                                                    // the filter
    frame();
    ev(UI_LATCH);
    CHECK(wired(count, 1));
    CHECK_EQ(ui_app.ui.row, MENU_ROW(MI_CAMT));                                    // its level
}

// Add mod on a module: a modulator of it, its parameter and its depth right away.
TEST(add_mod_modulates_the_module_then_its_parameter_and_depth) {
    map_on_sample_rack();
    const int count = ui_app.rack.count;
    push_on(4);                                                                    // the delay
    ui_app.ui.mod_type = MOD_ENV;
    focus_item(MI_ADDMOD);
    bool mseq = false;
    for (int k = 0; k < MOD_TYPE_COUNT; k++) {                                     // its types: the modulators, a motion sequencer too
        ev(UI_NAV_RIGHT);
        CHECK(rack_is_modulator((module_type_t)ui_app.ui.mod_type));
        mseq |= ui_app.ui.mod_type == MOD_MSEQ;
    }
    CHECK(mseq);
    ui_app.ui.mod_type = MOD_LFO;
    ev(UI_LATCH);
    CHECK_EQ(ui_app.rack.count, count + 1);
    CHECK_EQ(ui_app.rack.slot[count].type, MOD_LFO);
    CHECK_EQ(ui_app.rack.slot[count].tgt_id, ui_app.rack.slot[4].id);
    CHECK(rack_depth_unit(MOD_DELAY, ui_app.rack.slot[count].tgt_param) != NULL);  // (a parameter it can drive)
    CHECK(ui_app.ui.rack_menu);
    CHECK_EQ(ui_app.ui.row, MENU_ROW(MI_FPRM));
    ev(UI_NAV_DOWN);
    CHECK_EQ(ui_app.ui.row, MENU_ROW(MI_FDPTH));
    ev(UI_BACK);
    CHECK_EQ(ui_app.ui.row, count + 1);                                            // the cursor on the new modulator
}

// Add mod with a motion sequencer: its first lane on that module, its LANE page.
TEST(add_mod_with_a_motion_sequencer_aims_its_first_lane_and_opens_its_page) {
    map_on_sample_rack();
    const int count = ui_app.rack.count;
    push_on(4);                                                                    // the delay
    ui_app.ui.mod_type = MOD_MSEQ;
    focus_item(MI_ADDMOD);
    ev(UI_LATCH);
    CHECK_EQ(ui_app.rack.slot[count].type, MOD_MSEQ);
    CHECK_EQ(rack_ms(&ui_app.rack, count)->lane[0].tgt_id, ui_app.rack.slot[4].id);
    CHECK_EQ(ui_app.ui.map_at, count + 1);                                         // its page, on the lane's
    page_t pg;
    ui_node_page_now(&pg);
    CHECK_EQ(pg.graph, GRAPH_MS_LANE);
}

// A depth, a level in the menu is heard as it turns: a sound value changed (audio_set_params), no edit waits for the menu to close.
TEST(a_cables_depth_and_level_in_the_menu_are_live) {
    map_on_sample_rack();
    push_on(3);                                                                    // the LFO: its cable to the cutoff
    focus_item(MI_K0);
    ui_app.ui.rack_dirty = false;
    CHECK(ev(UI_NAV_RIGHT));
    CHECK(!ui_app.ui.rack_dirty);
    ev(UI_BACK);
    push_on(0);                                                                    // OC1: its audio cable's level
    focus_item(MI_K0);
    CHECK(ev(UI_NAV_LEFT));
    CHECK(!ui_app.ui.rack_dirty);
    ev(UI_BACK);
    const int builds = ui_stub_builds;                                             // an edit of the structure: applied with the menu open
    push_on(1);
    focus_item(MI_PARA);
    ev_turn(CTL_ENC_B, 1);
    CHECK(ui_app.ui.rack_menu);
    CHECK(!ui_app.ui.rack_dirty);
    CHECK_EQ(ui_stub_builds, builds + 1);
}






TEST(back_closes_the_nodes_menu_and_never_deletes) {
    map_on_sample_rack();
    const int count = ui_app.rack.count;
    ui_app.ui.row = 2;
    ev(UI_LATCH);
    CHECK(ui_app.ui.rack_menu);
    const ui_ctx_t c = ctx();
    CHECK(scr_map_screen.back(&c));
    CHECK(!ui_app.ui.rack_menu);
    CHECK_EQ(ui_app.ui.row, 2);                                                    // back on the node
    CHECK_EQ(ui_app.rack.count, count);
    CHECK(!scr_map_screen.back(&c));                                               // no menu: Back goes up (ui_input.c)
}

TEST(the_menu_and_the_plus_draw_on_every_node) {
    map_on_sample_rack();
    for (int n = 0; n < NAV_NODES; n++) {
        ui_app.ui.rack_menu = false; ui_app.ui.map_menu = 0;
        ui_app.ui.row = n + 1;
        app_draw_frame(&ui_app);
        ev(UI_LATCH);
        app_draw_frame(&ui_app);
        if (ui_app.ui.rack_menu) { const ui_ctx_t c = ctx(); scr_map_screen.back(&c); }
    }
}


// A cable with an end off the screen (the map scrolled, zoomed out): cut where it crosses the border, not wrapped around in u8g2's
// unsigned coordinates (which drew long horizontal and vertical strokes). Only pixels of its own path light, solid and dashed.
static bool lit(u8g2_t *g, int x, int y) { return (u8g2_GetBufferPtr(g)[(y / 8) * u8g2_GetDisplayWidth(g) + x] >> (y % 8)) & 1; }
static void straight(u8g2_t *g, int x0, int y0, int x1, int y1, uw_cable_t k) {
    const int x[4] = {x0, x0 + (x1 - x0) / 3, x0 + 2 * (x1 - x0) / 3, x1}, y[4] = {y0, y0 + (y1 - y0) / 3, y0 + 2 * (y1 - y0) / 3, y1};
    uw_curve(g, x, y, k, true);
}
TEST(a_cable_off_the_screen_is_cut_at_its_border) {
    int ax = -50, ay = 10, bx = 20, by = 40;
    CHECK(gui_clip_line(&ax, &ay, &bx, &by, 0, 0, 127, 127));
    CHECK_EQ(ax, 0); CHECK_EQ(ay, 31);                                               // (10 + 30 x 50 / 70)
    CHECK_EQ(bx, 20); CHECK_EQ(by, 40);
    ax = -50; ay = -5; bx = -1; by = 60;
    CHECK(!gui_clip_line(&ax, &ay, &bx, &by, 0, 0, 127, 127));                         // wholly to the left
    ui_fresh();
    u8g2_t *g = ui_app.display;
    const int w = u8g2_GetDisplayWidth(g), h = u8g2_GetDisplayHeight(g);
    for (int k = 0; k < 2; k++) {
        u8g2_ClearBuffer(g);
        u8g2_SetMaxClipWindow(g);
        straight(g, -50, 10, 20, 40, k ? UW_CABLE_MOD : UW_CABLE_AUDIO);            // in from the left
        straight(g, 100, -30, 110, 20, k ? UW_CABLE_MOD : UW_CABLE_AUDIO);          // in from the top
        int n = 0;
        for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++) {
                if (!lit(g, x, y)) continue;
                n++;
                CHECK((x <= 20 && y >= 30 && y <= 40) || (x >= 100 && x <= 110 && y <= 20));
            }
        CHECK(n > 10);
        u8g2_ClearBuffer(g);
        u8g2_SetClipWindow(g, 0, 20, w, 60);                                           // a window: only inside it
        straight(g, -50, 10, 20, 40, k ? UW_CABLE_MOD : UW_CABLE_AUDIO);
        straight(g, -40, 30, 50, 30, k ? UW_CABLE_MOD : UW_CABLE_AUDIO);
        for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) if (lit(g, x, y)) CHECK(y >= 20 && y < 60 && x <= 50);
        u8g2_SetMaxClipWindow(g);
    }
    u8g2_ClearBuffer(g);
}

// The crash of 2026-11-19 (the board, editing the rack): an LFO whose first target is an oscillator's Mrph (its 4th parameter) and a
// modulation cable from it into a filter (2 parameters). The map's strip on the filter named the cable by the LFO's first-target parameter:
// past the filter's names, a NULL that the board's snprintf("%s") read. The cable's own parameter now, and a stale index reads "?".
TEST(the_strip_names_a_cables_own_parameter_and_a_stale_one_never_crashes) {
    CHECK_STR(rack_param_name(MOD_FILTER, 3), "?");
    CHECK_STR(rack_param_long(MOD_FILTER, 3), "?");
    CHECK_STR(rack_param_name(MOD_FILTER, -1), "?");
    CHECK_STR(rack_param_name(MOD_FILTER, 0), "Cut");
    map_on_sample_rack();                                                          // slot 0 OSC, 1 FILTER, 2 OSC (branch 2), 3 LFO
    rack_t *r = &ui_app.rack;
    r->slot[3].tgt_id = r->slot[0].id;
    r->slot[3].tgt_param = 3;                                                      // the oscillator's Mrph
    r->cable[r->n_cables++] = (rack_cable_t){CABLE_MOD, r->slot[3].id, r->slot[1].id, 0, 0.5f};
    synth_ui_rebuild_pages(&ui_app.ui, &ui_app.rack);
    for (int z = 0; z < 3; z++) {
        while (synth_ui_map_zoom(&ui_app.ui, -1)) {}                               // (every level from the closest: each strip drawn on the filter)
        for (int k = 0; k < z; k++) synth_ui_map_zoom(&ui_app.ui, +1);
        ui_app.ui.row = 1 + 1;                                                     // the filter's node
        app_draw_frame(&ui_app);
    }
    ui_app.ui.row = 0;
    app_draw_frame(&ui_app);
}

/* ---------------- zoom 1: R1..R3 drive the selected module's three values (rack_slot_t.shown) ---------------- */

extern led_color_t ui_stub_led[CTL_COUNT];
static bool near_led(led_color_t c, int r, int g, int b) { return abs(c.r - r) <= 3 && abs(c.g - g) <= 3 && abs(c.b - b) <= 3; }

TEST(a_wide_tile_shows_the_chosen_values_then_the_defaults) {
    map_on_sample_rack();
    int p[RACK_SHOWN];
    CHECK_EQ(synth_ui_map_shown(&ui_app.rack, 1, p), 3);                           // the filter: its cutoff first, then in order
    CHECK(p[0] == MP_FL_CUT && p[1] == MP_FL_RES && p[2] == MP_FL_ENVAMT);
    ui_app.rack.slot[1].shown[1] = MP_FL_D + 1;                                     // Decay chosen in place 2: the free places take the rest
    synth_ui_map_shown(&ui_app.rack, 1, p);
    CHECK(p[0] == MP_FL_CUT && p[1] == MP_FL_D && p[2] == MP_FL_RES);
    ui_app.rack.slot[1].shown[0] = MP_FL_TYPE + 1;                                  // not a bar value: ignored
    synth_ui_map_shown(&ui_app.rack, 1, p);
    CHECK(p[0] == MP_FL_CUT && p[1] == MP_FL_D);
}

TEST(mod_select_on_a_node_page_puts_a_value_on_the_map_and_takes_it_off) {
    map_on_sample_rack();
    keymap_set(1 * KEY_COLS + 0, (key_fn_t){ACT_MOD, 0});                            // A1 = Mod
    ui_app.ui.map_at = 2;                                                           // the filter's page, on its Decay
    ui_app.ui.map_page = 0;
    ui_app.ui.map_mpage = 1; ui_app.ui.map_mpage_id = ui_app.rack.slot[1].id;     // its FILT ENV page: A D S R
    ui_app.ui.row = 5 + 1;
    ev_press(CTL_KEY(1, 0)); ev_tap(CTL_ENC_B_SW); ev_release(CTL_KEY(1, 0));
    CHECK_EQ(ui_app.rack.slot[1].shown[0], MP_FL_D + 1);
    char want[24];
    snprintf(want, sizeof want, "R1 %s", rack_mparam_label(MOD_FILTER, MP_FL_D));
    CHECK_STR(ui_app.popup.info.text, want);
    ui_app.ui.row = 5 + 0;
    ev_press(CTL_KEY(1, 0)); ev_tap(CTL_ENC_B_SW); ev_release(CTL_KEY(1, 0));
    CHECK_EQ(ui_app.rack.slot[1].shown[1], MP_FL_A + 1);
    ui_app.ui.row = 5 + 1;                                                          // again on Decay: off
    ev_press(CTL_KEY(1, 0)); ev_tap(CTL_ENC_B_SW); ev_release(CTL_KEY(1, 0));
    CHECK_EQ(ui_app.rack.slot[1].shown[0], 0);
    CHECK_EQ(ui_app.rack.slot[1].shown[1], MP_FL_A + 1);
    static char txt[8192];                                                          // kept in the sound
    CHECK(patch_to_text(&ui_app.rack, &ui_app.params, &ui_app.ui, false, NULL, false, txt, sizeof txt) > 0);
    char line[32];
    snprintf(line, sizeof line, "show %d 0 %d 0", ui_app.rack.slot[1].id, MP_FL_A + 1);
    CHECK(strstr(txt, line) != NULL);
    ui_app.rack.slot[1].shown[1] = 0;
    CHECK(patch_from_text(&ui_app.rack, &ui_app.params, &ui_app.ui, NULL, NULL, txt));
    CHECK_EQ(ui_app.rack.slot[1].shown[1], MP_FL_A + 1);
}

// The user, 2026-11-27: R1..R3 drive the focused module (the one last selected on the map) from every screen, with the catch, and the
// tile shows where the knob stands until it has caught the value.
TEST(r_knobs_drive_the_focused_module_from_every_screen_with_the_catch) {
    map_on_sample_rack();
    ui_app.ui.row = 2;                                                              // the filter: the focus, at any zoom
    const float cut0 = ui_app.rack.slot[1].v[MP_FL_CUT];
    ev_idle(1);
    CHECK_EQ(synth_ui_focus_slot(&ui_app.ui, &ui_app.rack), 1);
    ui_app.rack.slot[1].v[MP_FL_RES] = 0.5f;
    ev_knob(CTL_KNOB_R2, INPUT_VALUE_MAX);                                          // R2: the resonance (place 2), far from it: not caught
    CHECK(fabsf(ui_app.rack.slot[1].v[MP_FL_RES] - 0.5f) < 1e-6f);
    float knob;
    CHECK(!synth_ui_r_knob_caught(&ui_app.ui, &ui_app.rack, 1, &knob));
    CHECK(knob > 0.99f);                                                            // the tick: where the knob stands
    ev_knob(CTL_KNOB_R2, 0);                                                        // across the value: caught, it follows
    ev_knob(CTL_KNOB_R2, INPUT_VALUE_MAX);
    CHECK(rack_mparam_norm(&ui_app.rack.slot[1], MP_FL_RES) > 0.99f);
    CHECK(synth_ui_r_knob_caught(&ui_app.ui, &ui_app.rack, 1, NULL));
    CHECK_EQ(ui_app.rack.slot[1].v[MP_FL_CUT], cut0);
    ev_idle(2);
    CHECK(near_led(ui_stub_led[CTL_KNOB_R2], 255, 0, 140));                         // its LED: Pink, the colour of its bar (at the top: full)
    knob_drive_t pot[APP_POTS];
    app_knobs_resolve(&ui_app, pot);
    CHECK_STR(pot[SYNTH_UI_COL_KNOBS + 1].cell.label, rack_mparam_label(MOD_FILTER, MP_FL_RES));
    CHECK(synth_ui_map_zoom(&ui_app.ui, 1));                                        // the wide tiles draw it
    app_draw_frame(&ui_app);
    ui_app.ui.in_rack = false;                                                      // another screen: still the filter
    ev_idle(1);
    ev_knob(CTL_KNOB_R2, 0);
    CHECK(rack_mparam_norm(&ui_app.rack.slot[1], MP_FL_RES) < 0.01f);
    app_knobs_resolve(&ui_app, pot);
    CHECK_EQ(pot[SYNTH_UI_COL_KNOBS + 1].map_place, 1);
    app_set_section(&ui_app, true);                                                 // Pads: R1..R3 play macros 1..3, as before
    app_knobs_resolve(&ui_app, pot);
    CHECK_EQ(pot[SYNTH_UI_COL_KNOBS + 1].macro, 1);
    app_set_section(&ui_app, false);
}

TEST(in_colour_the_r_knob_colours_match_their_leds) {
    CHECK_EQ(ui_rgb(UC_R1), CANVAS_HEX(0xFFC800));
    CHECK_EQ(ui_rgb(UC_R2), CANVAS_HEX(0xFF008C));
    CHECK_EQ(ui_rgb(UC_R3), CANVAS_HEX(0x3C78FF));
    const led_color_t y = led_shade_rgb(led_map_knob_shade(0, true)), p = led_shade_rgb(led_map_knob_shade(1, true)), s = led_shade_rgb(led_map_knob_shade(2, true));
    CHECK(near_led(y, 0xFF, 0xC8, 0x00) && near_led(p, 0xFF, 0x00, 0x8C) && near_led(s, 0x3C, 0x78, 0xFF));
}

/* ---- FM's and Strings' voice node (step 6 of removing ED, 2026-11-27) ---- */

static void map_on(synth_type_t type) {
    ui_fresh();
    ui_set_type(type);
    list_menus();
    ui_app.ui.in_rack = true;
    ui_app.ui.menu_tab = tab_index_of(&ui_app.rack, TAB_RACK);
    ui_app.ui.row = NAV_VOICE + 1;                                                  // the cursor on the voice
}

static void open_voice_page(void) {                                               // a push: its menu (ADR-054 step 4), Edit: its page
    ev(UI_LATCH);
    CHECK(ui_app.ui.rack_menu);
    focus_item(MI_EDIT);
    ev(UI_LATCH);
}

TEST(fm_has_a_voice_node_whose_page_holds_the_patch_and_every_operator) {
    map_on(SYNTH_FM);
    nav_graph_t g;
    nav_build(&g, &ui_app.rack);
    CHECK_EQ(g.node[NAV_VOICE].kind, NODE_VOICE);
    open_voice_page();                                                             // its menu, Edit: its page
    CHECK_EQ(ui_app.ui.map_at, NAV_VOICE + 1);
    CHECK(screen_shown(&ui_app.ui, &ui_app.rack, TAB_RACK) == &scr_node_screen);
    int defs[UI_NODE_PAGES];
    CHECK_EQ(ui_node_page_list(&ui_app.rack, NAV_VOICE, defs), 2);                 // FM SYNTH, then the list of the six operators
    page_t first;
    ui_node_page(&ui_app.rack, NAV_VOICE, defs[0], &first);
    CHECK_STR(first.title, "FM SYNTH");
    CHECK_EQ(defs[1], ui_def_fm_ops);
    app_draw_frame(&ui_app);
    ui_app.ui.row = 3;                                                              // the picker: the operators' list
    ev(UI_NAV_RIGHT);
    app_draw_frame(&ui_app);
    CHECK(screen_shown(&ui_app.ui, &ui_app.rack, TAB_RACK) == &scr_ops_screen);
    app_ui_event(&ui_app, UI_BACK);
    CHECK_EQ(ui_app.ui.map_at, 0);
    CHECK_EQ(ui_app.ui.row, NAV_VOICE + 1);
}

TEST(r1_r2_r3_drive_fms_bright_time_and_feedback_when_its_voice_is_focused) {
    map_on(SYNTH_FM);
    ev_idle(1);
    macro_t t;
    CHECK_EQ(synth_ui_focus_target(&ui_app.ui, &ui_app.rack, 0, &t), 1);
    CHECK(t.kind == MACRO_FM && t.id == DX7_GLOBAL_OP && t.prm == DXG_BRIGHT);
    CHECK_EQ(synth_ui_focus_target(&ui_app.ui, &ui_app.rack, 1, &t), 1);
    CHECK(t.kind == MACRO_FM && t.id == DX7_GLOBAL_OP && t.prm == DXG_TIME);
    CHECK_EQ(synth_ui_focus_target(&ui_app.ui, &ui_app.rack, 2, &t), 1);
    CHECK(t.kind == MACRO_FM && t.id == DX7_GLOBAL_OP && t.prm == DXG_FB);
    ui_app.rack.cfg.fm.feedback = 7;
    for (int v = INPUT_VALUE_MAX; v >= 0; v -= 32) ev_knob(CTL_KNOB_R3, v);
    ev_knob(CTL_KNOB_R3, 0);
    CHECK(synth_ui_r_knob_caught(&ui_app.ui, &ui_app.rack, 2, NULL));
    CHECK_EQ(ui_app.rack.cfg.fm.feedback, 0);
    knob_drive_t pot[APP_POTS];
    app_knobs_resolve(&ui_app, pot);
    CHECK_STR(pot[SYNTH_UI_COL_KNOBS].cell.label, "Brt");
    CHECK_STR(pot[SYNTH_UI_COL_KNOBS + 1].cell.label, "Time");
    CHECK_STR(pot[SYNTH_UI_COL_KNOBS + 2].cell.label, "Fb");
    CHECK(synth_ui_map_zoom(&ui_app.ui, 1));
    app_draw_frame(&ui_app);
    CHECK(synth_ui_map_zoom(&ui_app.ui, -2));
    app_draw_frame(&ui_app);
}

// The 32 algorithms on the map (ADR-058): at every zoom no box over another, each operator over what it modulates, inside the 119 px the map
// gives them but on the widest tiles, every box reached by the joystick.
TEST(fm_every_algorithm_is_laid_out_on_the_map) {
    static const struct { int w, h, gap, down, room; } z[3] = {{24, 12, 4, 6, 119}, {34, 14, 8, 8, 119}, {84, 30, 12, 12, 0}};
    rack_t r;
    rack_clear(&r);
    r.cfg.type = SYNTH_FM;
    rack_append(&r, MOD_DELAY);
    rack_append(&r, MOD_REVERB);
    const nav_metrics_t m = {128, 28, 14, 4, 4};
    for (int algo = 1; algo <= DX7_ALGORITHMS; algo++) for (int l = 0; l < 3; l++) {
        const int W = z[l].w, H = z[l].h;
        nav_graph_t g;
        nav_ops_t o;
        r.cfg.fm.algorithm = (uint8_t)algo;
        nav_build(&g, &r);
        CHECK_EQ(g.node[NAV_OP0].kind, NODE_NONE);                                 // (the rack's graph alone has none)
        nav_place(&g, &m);
        nav_ops_place(&o, algo, z[l].room, W, H, z[l].gap, z[l].down);
        for (int i = 0; i < NAV_NODES; i++) if (g.node[i].kind != NODE_NONE) g.node[i].y = (int16_t)(g.node[i].y * 4);   // (the effects well under)
        nav_add_ops(&g, &r, &o, 0, 64, -40, W, H);
        bool ok = true;
        for (int k = 0; k < DX7_OPS; k++) {
            ok &= g.node[NAV_OP0 + k].kind == NODE_OP;
            if (z[l].room) ok &= iabs(o.x[k]) * 2 + o.wide[k] <= z[l].room + 1;
            else ok &= o.wide[k] == W;
            ok &= o.y[k] - H / 2 >= o.voice_y + H / 2;                                // the voice's own box over them all
            for (int j = k + 1; j < DX7_OPS; j++) {
                ok &= iabs(o.y[k] - o.y[j]) >= H || iabs(o.x[k] - o.x[j]) >= (o.wide[k] + o.wide[j]) / 2;
                if (dx7_modulates(&r.cfg.fm, j, k)) ok &= o.y[j] < o.y[k];
            }
        }
        ok &= all_reachable(&g);
        if (!ok) printf("    algorithm %d, size %d\n", algo, l);
        CHECK(ok);
    }
}

// An operator's menu: Edit, Mute (the next push plays it again), Copy, then Paste on another; the voice's Algo and Init. None of them builds the
// sound again but Init with encoder B.
TEST(an_operators_menu_mutes_copies_and_pastes) {
    map_on(SYNTH_FM);
    dx7_patch_t *fm = &ui_app.rack.cfg.fm;
    frame();
    push_on(NAV_OP0 + 2);
    CHECK(ui_app.ui.rack_menu);
    int rows[32];
    const int n = walk_menu(rows);
    CHECK(n >= 3 && rows[0] == MENU_ROW(MI_EDIT) && rows[1] == MENU_ROW(MI_MUTE) && rows[2] == MENU_ROW(MI_COPY));
    focus_item(MI_MUTE);
    CHECK(ev(UI_LATCH));                                                            // (a live change: true)
    CHECK(fm->mute == 1 << 2 && ui_app.ui.rack_menu && !ui_app.ui.rack_dirty);
    frame();
    CHECK(ev(UI_LATCH));
    CHECK_EQ(fm->mute, 0);
    fm->op[2].level = 77; fm->op[2].vel = 20;
    focus_item(MI_COPY);
    ev(UI_LATCH);
    CHECK(!ui_app.ui.rack_menu);
    push_on(NAV_OP0 + 4);
    focus_item(MI_PASTE);
    CHECK(ev(UI_LATCH));
    CHECK(!ui_app.ui.rack_menu);
    CHECK(memcmp(&fm->op[4], &fm->op[2], sizeof fm->op[0]) == 0);
    push_on(NAV_VOICE);
    focus_item(MI_ALGO);
    fm->algorithm = 5;
    CHECK(ev(UI_NAV_RIGHT));
    CHECK_EQ(fm->algorithm, 6);
    frame();
    focus_item(MI_INIT);
    CHECK(ev(UI_LATCH));
    CHECK(ui_app.rack.cfg.fm_patch == DX7_INIT && !ui_app.ui.rack_menu && !ui_app.ui.rack_dirty);
    push_on(NAV_OP0 + 3);                                                           // Edit: its page
    ev(UI_LATCH);
    CHECK_EQ(ui_app.ui.map_at, NAV_OP0 + 3 + 1);
    CHECK(!ui_app.ui.fm_from_list);
}

// Add mod on an operator: the new modulator on its level, then Prm: its ratio. Mod to: an operator, the FM box (its pitch). Each cable ends on
// its operator's box, and the operator's page marks the value. A motion sequencer's first lane goes there too.
TEST(an_operator_is_modulated_from_its_menu_and_by_mod_to) {
    map_on(SYNTH_FM);
    frame();
    const int count = ui_app.rack.count;
    push_on(NAV_OP0 + 2);
    ui_app.ui.mod_type = MOD_LFO;
    focus_item(MI_ADDMOD);
    ev(UI_LATCH);
    CHECK_EQ(ui_app.rack.count, count + 1);
    const rack_slot_t *lf = &ui_app.rack.slot[count];
    CHECK(lf->type == MOD_LFO && lf->tgt_id == RACK_ID_VOICE && lf->tgt_param == VP_LEVEL1 + 2);
    CHECK_EQ(ui_app.ui.row, MENU_ROW(MI_FPRM));
    ev(UI_NAV_RIGHT);
    CHECK_EQ(lf->tgt_param, VP_RATIO1 + 2);
    ev(UI_NAV_RIGHT);
    CHECK_EQ(lf->tgt_param, VP_LEVEL1 + 2);
    ev(UI_BACK);
    frame();
    push_on(count);                                                                 // Mod to: operator 5
    focus_item(MI_CONNECT);
    ev(UI_LATCH);
    push_on(NAV_OP0 + 4);
    CHECK_EQ(ui_app.rack.n_cables > 0 ? ui_app.rack.cable[ui_app.rack.n_cables - 1].to : 0, RACK_ID_VOICE);
    CHECK_EQ(ui_app.rack.cable[ui_app.rack.n_cables - 1].param, VP_LEVEL1 + 4);
    ev(UI_BACK);
    push_on(count);                                                                 // ... and the FM box: the pitch
    focus_item(MI_CONNECT);
    ev(UI_LATCH);
    push_on(NAV_VOICE);
    CHECK_EQ(ui_app.rack.cable[ui_app.rack.n_cables - 1].param, VP_PITCH);
    ev(UI_BACK);
    CHECK_EQ(rack_mod_targets(&ui_app.rack, count), 3);
    nav_graph_t g;                                                                  // their cables, each to its box
    nav_ops_t o;
    nav_build(&g, &ui_app.rack);
    nav_ops_place(&o, ui_app.rack.cfg.fm.algorithm, 119, 34, 14, 8, 8);
    nav_add_ops(&g, &ui_app.rack, &o, 0, 64, 64, 34, 14);
    int to_op3 = 0, to_op5 = 0, to_fm = 0, all = 0;
    for (int e = 0; e < g.n_edges; e++) {
        if (g.edge[e].kind != EDGE_MOD || g.edge[e].from != count) continue;
        all++; to_op3 += g.edge[e].to == NAV_OP0 + 2; to_op5 += g.edge[e].to == NAV_OP0 + 4; to_fm += g.edge[e].to == NAV_VOICE;
    }
    CHECK(all == 3 && to_op3 == 1 && to_op5 == 1 && to_fm == 1);
    push_on(count);                                                                 // its menu: a row per target
    int rows[32], mods = 0;
    const int n = walk_menu(rows);
    for (int k = 0; k < n; k++) mods += rows[k] >= MENU_ROW(MI_K0) && rows[k] < MENU_ROW(MI_PARA);
    CHECK_EQ(mods, 3);
    ev(UI_BACK);
    for (int z = 1; z >= -2; z--) { ui_app.ui.map_zoom = (int8_t)z; frame(); }
    CHECK(synth_ui_open_node(&ui_app.ui, &ui_app.rack, NAV_OP0 + 2, -1));            // the pages draw with the marks, the modulator's ports
    app_draw_frame(&ui_app);
    CHECK(synth_ui_open_node(&ui_app.ui, &ui_app.rack, count, 0));
    ui_app.ui.map_page = 1;
    app_draw_frame(&ui_app);
    ui_app.ui.map_at = 0;
    ui_app.ui.map_zoom = 0;
    push_on(NAV_OP0 + 1);                                                           // a motion sequencer on operator 2
    ui_app.ui.mod_type = MOD_MSEQ;
    focus_item(MI_ADDMOD);
    ev(UI_LATCH);
    CHECK(rack_ms(&ui_app.rack, count + 1)->lane[0].tgt_id == RACK_ID_VOICE && rack_ms(&ui_app.rack, count + 1)->lane[0].tgt_param == VP_LEVEL1 + 1);
    char txt2[32];
    rack_ms_target_name(&ui_app.rack, &rack_ms(&ui_app.rack, count + 1)->lane[0], txt2, sizeof txt2);
    CHECK_STR(txt2, "OP2 Lvl");
}

/* ---- Strings' boxes (ADR-059, 2026-12-13) ---- */

#define STR_LP_NODE  (NAV_OP0 + STR_BOX_LP)
#define STR_ENV_NODE (NAV_OP0 + STR_BOX_ENV)
static bool r_is(int k, int prm) { macro_t t; return synth_ui_focus_target(&ui_app.ui, &ui_app.rack, k, &t) == 1 && t.kind == MACRO_GLOBAL && t.prm == prm; }

// The block: no box over another at any zoom, inside the 119 px the map gives it but on the widest tiles, every box reached by the joystick; a
// voice the key does not play has a box and no cable; the envelope is on the lowpass.
TEST(strings_boxes_are_laid_out_on_the_map) {
    static const struct { int w, h, gap, down, room; } z[3] = {{24, 12, 4, 6, 119}, {34, 14, 8, 8, 119}, {84, 30, 12, 12, 0}};
    rack_t r;
    rack_clear(&r);
    r.cfg.type = SYNTH_STRINGS;
    rack_append(&r, MOD_DELAY);
    const nav_metrics_t m = {128, 28, 14, 4, 4};
    for (int vox = 1; vox <= STR_VOX; vox++) for (int l = 0; l < 3; l++) {
        const int W = z[l].w, H = z[l].h;
        nav_graph_t g;
        nav_ops_t o;
        nav_build(&g, &r);
        nav_place(&g, &m);
        nav_str_place(&o, z[l].room, W, H, z[l].gap, z[l].down);
        for (int i = 0; i < NAV_NODES; i++) if (g.node[i].kind != NODE_NONE) g.node[i].y = (int16_t)(g.node[i].y * 4);
        nav_add_ops(&g, &r, &o, vox, 64, -40, W, H);
        for (int k = 0; k < NAV_OPS; k++) {
            CHECK_EQ(g.node[NAV_OP0 + k].kind, NODE_OP);
            if (z[l].room) CHECK(iabs(o.x[k]) * 2 + o.wide[k] <= z[l].room + 1);
            CHECK(o.y[k] - H / 2 >= o.voice_y + H / 2);
            for (int j = k + 1; j < NAV_OPS; j++) CHECK(iabs(o.y[k] - o.y[j]) >= H || iabs(o.x[k] - o.x[j]) >= (o.wide[k] + o.wide[j]) / 2);
        }
        CHECK(all_reachable(&g));
        int in = 0, out = 0, env = 0, lp = 0;
        for (int e = 0; e < g.n_edges; e++) {
            const nav_edge_t *ed = &g.edge[e];
            if (!nav_edge_shown(&g, ed)) continue;
            CHECK(ed->from != NAV_VOICE || (ed->to >= NAV_OP0 && ed->to < NAV_OP0 + vox));
            in += ed->from == NAV_VOICE;
            out += ed->from >= NAV_OP0 && ed->from < NAV_OP0 + STR_VOX && ed->to == STR_LP_NODE;
            env += ed->from == STR_ENV_NODE && ed->to == STR_LP_NODE && ed->kind == EDGE_MOD;
            lp += ed->from == STR_LP_NODE;
        }
        CHECK(in == vox && out == vox && env == 1 && lp == 1);
    }
}

// R1..R3 on each box; the first voice only is played: the others are free.
TEST(strings_boxes_take_the_r_knobs_on_the_map) {
    map_on(SYNTH_STRINGS);
    ui_app.params.str.voices = 2;
    frame();
    CHECK(r_is(0, P_STR_DETUNE) && r_is(1, P_STR_MIX) && r_is(2, P_STR_LEVEL));
    ui_app.ui.row = NAV_OP0 + 1 + 1;
    CHECK(r_is(0, P_STR_C2_PIT) && r_is(1, P_STR_C2_DET) && r_is(2, P_STR_C2_LVL));
    ui_app.ui.row = STR_LP_NODE + 1;
    CHECK(r_is(0, P_STR_LPCUT) && r_is(1, P_STR_LPENV) && r_is(2, P_STR_LPKEY));
    ui_app.ui.row = STR_ENV_NODE + 1;
    CHECK(r_is(0, P_AMP_A) && r_is(1, P_AMP_S) && r_is(2, P_AMP_R));
    for (int z = -2; z <= 1; z++) {
        ui_app.ui.map_zoom = (int8_t)z;
        for (int k = 0; k <= STR_BOX_ENV; k++) { ui_app.ui.row = NAV_OP0 + k + 1; settle(200); frame(); }
    }
}

// A push on a free voice adds the next one, the cursor on it; its menu: Mute (a live change), Copy, Paste, Remove, which the first does not have.
TEST(a_free_voice_is_added_and_a_voices_menu_mutes_copies_and_removes) {
    map_on(SYNTH_STRINGS);
    str_params_t *s = &ui_app.params.str;
    CHECK_EQ(str_voices(s), 1);
    push_on(NAV_OP0 + 3);                                                           // the last free one: the second joins all the same
    CHECK_EQ(str_voices(s), 2);
    CHECK(!ui_app.ui.rack_menu && ui_app.ui.row == NAV_OP0 + 1 + 1);
    push_on(NAV_OP0 + 2);
    CHECK_EQ(str_voices(s), 3);
    s->cp_pit[1] = 7; s->cp_pit[2] = 12; s->cp_pan[1] = -30;
    int rows[32];
    push_on(NAV_OP0);
    int n = walk_menu(rows);
    CHECK(n == 3 && rows[0] == MENU_ROW(MI_EDIT) && rows[1] == MENU_ROW(MI_MUTE) && rows[2] == MENU_ROW(MI_COPY));   // (nothing copied yet)
    ev(UI_BACK);
    push_on(NAV_OP0 + 1);
    ui_app.ui.rack_dirty = false;                                                   // (the voices added above)
    focus_item(MI_MUTE);
    CHECK(ev(UI_LATCH));
    CHECK(s->mute == 1 << 1 && ui_app.ui.rack_menu && !ui_app.ui.rack_dirty);
    focus_item(MI_COPY);
    ev(UI_LATCH);
    push_on(NAV_OP0 + 2);
    n = walk_menu(rows);
    CHECK(n == 5 && rows[3] == MENU_ROW(MI_PASTE) && rows[4] == MENU_ROW(MI_REMOVE));
    focus_item(MI_PASTE);
    CHECK(ev(UI_LATCH));
    CHECK(s->cp_pit[2] == 7 && s->cp_pan[2] == -30);
    s->cp_pit[2] = 12;
    push_on(NAV_OP0 + 1);
    focus_item(MI_REMOVE);
    CHECK(ev_delete());
    CHECK(str_voices(s) == 2 && s->cp_pit[1] == 12 && s->mute == 0 && !ui_app.ui.rack_menu);   // the third is the second now, the muted one is gone
    push_on(NAV_OP0 + 2);
    CHECK(str_voices(s) == 3 && s->cp_pit[2] == 7);                                  // added again: the one removed
}

TEST(the_stack_sets_a_keys_voices_and_the_lowpass_goes_off_from_the_map) {
    map_on(SYNTH_STRINGS);
    str_params_t *s = &ui_app.params.str;
    const float cut = s->lp_cut;
    push_on(NAV_VOICE);
    focus_item(MI_STACK);
    CHECK(ev(UI_NAV_RIGHT));
    const int one = str_stack_now(s);
    CHECK(one >= 0);
    CHECK(ev(UI_NAV_RIGHT));
    CHECK_EQ(str_stack_now(s), (one + 1) % STR_STACKS);
    CHECK(ui_app.ui.rack_menu && s->lp_cut == cut);
    frame();
    ev(UI_BACK);
    push_on(STR_LP_NODE);
    focus_item(MI_LP);
    const int on = s->lp_on;
    CHECK(ev(UI_LATCH));
    CHECK(s->lp_on == !on && ui_app.ui.rack_menu);
    frame();
    ev(UI_BACK);
    push_on(STR_ENV_NODE);                                                          // the envelope: its page only
    int rows[32];
    CHECK_EQ(walk_menu(rows), 1);
    ev(UI_LATCH);
    CHECK_EQ(ui_app.ui.map_at, STR_ENV_NODE + 1);
    app_draw_frame(&ui_app);
}

// Add mod on the STR box drives its pitch, on the lowpass its cutoff (the cable ends on that box); the pages mark the values.
TEST(strings_are_modulated_from_the_str_and_the_lp_box) {
    map_on(SYNTH_STRINGS);
    const int count = ui_app.rack.count;
    push_on(NAV_VOICE);
    ui_app.ui.mod_type = MOD_LFO;
    focus_item(MI_ADDMOD);
    ev(UI_LATCH);
    CHECK(ui_app.rack.count == count + 1 && ui_app.rack.slot[count].tgt_id == RACK_ID_VOICE && ui_app.rack.slot[count].tgt_param == VS_PITCH);
    ev(UI_BACK);
    push_on(STR_LP_NODE);
    focus_item(MI_ADDMOD);
    ev(UI_LATCH);
    CHECK(ui_app.rack.count == count + 2 && ui_app.rack.slot[count + 1].tgt_id == RACK_ID_VOICE && ui_app.rack.slot[count + 1].tgt_param == VS_CUT);
    nav_graph_t g;
    nav_build(&g, &ui_app.rack);
    bool str = false, lp = false;
    for (int e = 0; e < g.n_edges; e++) { str |= g.edge[e].from == count && g.edge[e].op == 0; lp |= g.edge[e].from == count + 1 && g.edge[e].op == STR_BOX_LP + 1; }
    CHECK(str && lp);
    ev(UI_BACK);
    for (int z = -2; z <= 1; z++) { ui_app.ui.map_zoom = (int8_t)z; ui_app.ui.row = count + 1 + 1; settle(200); frame(); }
    push_on(NAV_OP0);                                                               // a voice of the key takes none: they move together
    int rows[32];
    const int n = walk_menu(rows);
    for (int k = 0; k < n; k++) CHECK(rows[k] != MENU_ROW(MI_ADDMOD));
}

// The user, 2026-12-04: on a module's page R1..R3 follow the page: its values with a bar, from the top; past the third, the cursor's.
static int r_prm(int k) { macro_t t; return synth_ui_focus_target(&ui_app.ui, &ui_app.rack, k, &t) == 1 ? t.prm : -1; }

TEST(r_knobs_follow_the_page_on_a_modules_page) {
    map_on_sample_rack();
    CHECK(synth_ui_open_node(&ui_app.ui, &ui_app.rack, 1, 0));                      // FILTER: Type (a list: no knob), Cut, Res, Env
    CHECK(r_prm(0) == MP_FL_CUT && r_prm(1) == MP_FL_RES && r_prm(2) == MP_FL_ENVAMT);
    CHECK(synth_ui_open_node(&ui_app.ui, &ui_app.rack, 1, 1));                      // FILT ENV: A D S R
    CHECK(r_prm(0) == MP_FL_A && r_prm(1) == MP_FL_D && r_prm(2) == MP_FL_S);
    ui_app.ui.row = 3;                                                              // the page picker: the same
    CHECK(r_prm(0) == MP_FL_A && r_prm(2) == MP_FL_S);
    ui_app.ui.row = 5 + 3;                                                          // the cursor on R: R1 drives it, D and S keep theirs
    CHECK(r_prm(0) == MP_FL_R && r_prm(1) == MP_FL_D && r_prm(2) == MP_FL_S);
    ev_idle(2);
    const float cut = ui_app.rack.slot[1].v[MP_FL_CUT], a = ui_app.rack.slot[1].v[MP_FL_A];
    ev_knob(CTL_KNOB_R1, 0); ev_knob(CTL_KNOB_R1, INPUT_VALUE_MAX);                 // across the value: caught, it follows
    CHECK(rack_mparam_norm(&ui_app.rack.slot[1], MP_FL_R) > 0.99f);
    CHECK(ui_app.rack.slot[1].v[MP_FL_CUT] == cut && ui_app.rack.slot[1].v[MP_FL_A] == a);
    knob_drive_t pot[APP_POTS];
    app_knobs_resolve(&ui_app, pot);
    CHECK_STR(pot[SYNTH_UI_COL_KNOBS].cell.label, rack_mparam_label(MOD_FILTER, MP_FL_R));
    ui_app.ui.row = 5;                                                              // back up: R1 on A, to be caught again
    ev_idle(2);
    CHECK_EQ(r_prm(0), MP_FL_A);
    CHECK(!synth_ui_r_knob_caught(&ui_app.ui, &ui_app.rack, 0, NULL));
    app_draw_frame(&ui_app);
    ui_app.ui.map_page = 1;                                                         // PORTS: no values there, the map tile's
    CHECK_EQ(r_prm(0), MP_FL_CUT);
    ui_app.ui.map_page = 0;
    ui_app.ui.in_rack = false;                                                      // another screen: the tile's
    CHECK_EQ(r_prm(0), MP_FL_CUT);
    ui_app.ui.in_rack = true;
    app_ui_event(&ui_app, UI_BACK);                                                 // the map again
    CHECK_EQ(r_prm(0), MP_FL_CUT);
}

// The user, 2026-12-06: "the popup screen is hiding the ui": on the map a knob's change shows in the strip under it (its name, its value)
// for 750 ms, then the cables come back; on a module's page it is still a popup.
TEST(a_knob_on_the_map_shows_its_value_in_the_strip_not_a_popup) {
    map_on_sample_rack();
    ui_app.ui.row = 2;                                                              // the filter: R1 its Cut
    ev_idle(200);                                                                   // (any popup gone)
    CHECK(!popup_info_showing(&ui_app.popup));
    ev_knob(CTL_KNOB_R1, 0); ev_knob(CTL_KNOB_R1, INPUT_VALUE_MAX);
    CHECK(!popup_info_showing(&ui_app.popup));
    CHECK(ui_app.ui.map_info_until != 0);
    CHECK(strstr(ui_app.ui.map_info[0], "Cut") != NULL && ui_app.ui.map_info[1][0]);
    app_draw_frame(&ui_app);
    int steps = 0;
    while (ui_app.ui.map_info_until && steps < 500) { ev_idle(1); steps++; }
    CHECK(!ui_app.ui.map_info_until);                                               // gone, after a while
    CHECK(steps > 3);
    CHECK(synth_ui_open_node(&ui_app.ui, &ui_app.rack, 1, 0));                      // its page: a popup, as before
    ev_knob(CTL_KNOB_R1, 0); ev_knob(CTL_KNOB_R1, INPUT_VALUE_MAX);
    CHECK(popup_info_showing(&ui_app.popup));
    CHECK(!ui_app.ui.map_info_until);
}

TEST(r_knobs_follow_the_envelope_point_and_the_synths_own_pages) {
    map_on_sample_rack();
    const int eg = rack_add(&ui_app.rack, MOD_EG);
    CHECK(eg != RACK_NONE);
    CHECK(synth_ui_open_node(&ui_app.ui, &ui_app.rack, eg, 0));                     // Pt, Time, Lvl, Crv: the point's three
    ui_app.ui.eg_pt = 2;
    CHECK(r_prm(0) == 6 && r_prm(1) == 7 && r_prm(2) == 8);
    app_draw_frame(&ui_app);
    const int ms = rack_add(&ui_app.rack, MOD_MSEQ);                                // a page with no value of its own: the tile's, if any
    CHECK(ms != RACK_NONE);
    CHECK(synth_ui_open_node(&ui_app.ui, &ui_app.rack, ms, 0));
    int p[RACK_SHOWN];
    synth_ui_map_shown(&ui_app.rack, ms, p);
    CHECK_EQ(r_prm(0), p[0]);
    map_on(SYNTH_FM);
    CHECK(synth_ui_open_node(&ui_app.ui, &ui_app.rack, NAV_OP0 + 1, GP_FM_OP_BASE + 1));   // OP2: Lvl, Ratio, Fine (Fix: a switch)
    ui_app.ui.row = 5;
    macro_t t;
    CHECK(synth_ui_focus_target(&ui_app.ui, &ui_app.rack, 0, &t) == 1 && t.kind == MACRO_FM && t.id == 1 && t.prm == DXV_LEVEL);
    CHECK(r_prm(1) == DXV_COARSE && r_prm(2) == DXV_FINE);
    ui_app.ui.row = NODE_ENV_ROW;                                                   // its envelope: the point's level and time
    ui_app.ui.fm_pt = 1;
    CHECK(r_prm(0) == DXV_EG_L2 && r_prm(1) == DXV_EG_T2 && r_prm(2) == -1);
    app_draw_frame(&ui_app);
}

/* ---- the EDIT view gone (step 7, 2026-11-27): home is the map, jumps land on node pages ---- */

TEST(the_synth_starts_home_on_the_map) {
    ui_fresh();
    CHECK(synth_ui_at_home(&ui_app.ui, &ui_app.rack));
    CHECK_EQ(ui_app.ui.page_count, 3);                                              // the main view: the SEQ view's pages only
    CHECK(synth_ui_view(&ui_app.ui, &ui_app.rack) == VIEW_RACK);
}

/* ---- the voice as a source node (ADR-054 step 4): its menu, its cables ---- */

// FM's voice (the start patch, now FM: its route the delay, where the per-voice part entered what runs once), at every zoom: a push opens
// its menu: Edit, its Patch, Algo and Init, Insert, Add mod, Audio to, its route; no Para or Delete (the voice stays).
TEST(the_voice_has_its_menu_at_every_zoom) {
    for (int z = 1; z >= -2; z--) {
        map_on(SYNTH_FM);
        ui_app.ui.map_zoom = (int8_t)z;
        frame();
        push_on(NAV_VOICE);
        CHECK(ui_app.ui.rack_menu);
        CHECK_EQ(ui_app.ui.row, MENU_ROW(MI_EDIT));
        int rows[32];
        const int n = walk_menu(rows);
        static const int want[] = {MI_EDIT, MI_PATCH, MI_ALGO, MI_INIT, MI_INSERT, MI_ADDMOD, MI_AUDIO, MI_K0};
        CHECK_EQ(n, 8);
        for (int k = 0; k < 8; k++) CHECK_EQ(rows[k], MENU_ROW(want[k]));
        ev(UI_BACK);
        CHECK(!ui_app.ui.rack_menu);
        CHECK_EQ(ui_app.ui.row, NAV_VOICE + 1);                                    // (the cursor back on the voice)
    }
}

// Its route's level: the routes become the voice's own cables (the sound as before), then the level changes; the engine plays it
// (rack_voice_into gives it).
TEST(the_voice_route_level_makes_the_routes_its_own) {
    map_on(SYNTH_FM);
    rack_t *r = &ui_app.rack;
    const int dl = find_slot(MOD_DELAY, 0);
    CHECK(dl >= 0);
    CHECK_EQ(rack_audio_outs(r, RACK_VOICE), 0);                                   // (the route the per-voice part left)
    push_on(NAV_VOICE);
    focus_item(MI_K0);
    frame();
    ev(UI_NAV_LEFT);                                                               // 1.00 -> 0.95
    CHECK_EQ(rack_audio_outs(r, RACK_VOICE), 1);
    int to[RACK_VOICE_BUSES], port[RACK_VOICE_BUSES];
    float lvl[RACK_VOICE_BUSES];
    CHECK_EQ(rack_voice_into(r, to, port, lvl), 1);
    CHECK_EQ(to[0], dl);
    CHECK_EQ((int)(lvl[0] * 100 + 0.5f), 95);
    CHECK(ui_app.ui.rack_dirty);
}

// Audio to from the voice: a push on OUT adds a route (the delay's kept), then its Lvl; a route's push removes it, but not the last.
TEST(audio_to_from_the_voice_adds_a_route_and_the_last_stays) {
    for (int z = 0; z >= -1; z--) {
        map_on(SYNTH_FM);
        rack_t *r = &ui_app.rack;
        const ui_ctx_t c = ctx();
        ui_app.ui.map_zoom = (int8_t)z;
        frame();
        push_on(NAV_VOICE);
        focus_item(MI_AUDIO);
        ev(UI_LATCH);
        CHECK_EQ(ui_app.ui.map_act, 4);                                            // choosing (audio)
        push_on(NAV_OUT);
        CHECK_EQ(rack_audio_outs(r, RACK_VOICE), 2);
        CHECK(rack_audio_cable(r, RACK_VOICE, find_slot(MOD_DELAY, 0), 0) >= 0);
        CHECK(rack_audio_cable(r, RACK_VOICE, RACK_OUT, 0) >= 0);
        CHECK_EQ(ui_app.ui.map_act, 5);                                            // its Lvl, alone
        CHECK_EQ(ui_app.ui.row, MENU_ROW(MI_CAMT));
        CHECK_EQ(ui_app.ui.map_menu, NAV_VOICE + 1);
        CHECK(scr_map_screen.back(&c));
        push_on(NAV_VOICE);                                                        // its two routes: the first goes
        focus_item(MI_K0);
        ev(UI_LATCH);
        CHECK_EQ(rack_audio_outs(r, RACK_VOICE), 1);
        focus_item(MI_K0);
        ev(UI_LATCH);                                                              // the last: it stays
        CHECK_EQ(rack_audio_outs(r, RACK_VOICE), 1);
        CHECK(strstr(ui_app.ui.rack_msg, "needs a cable") != NULL);
    }
}

// The user, 2026-12-05: a cog in the map's top left corner opens SOUND, the preset's rows on top; Back comes back to it.
TEST(the_cog_opens_sound_with_the_presets_and_back_comes_back_to_it) {
    open_map();
    synth_ui_t *ui = &ui_app.ui;
    app_draw_frame(&ui_app);
    ui->row = 1;
    for (int k = 0; k < 8; k++) ev(UI_NAV_UP);                                    // up from the top layer: the cog
    CHECK_EQ(ui->row, COG_ROW);
    app_draw_frame(&ui_app);                                                      // (its strip: "Sound, presets")
    ev(UI_NAV_DOWN);                                                              // down: the top node
    CHECK(ui->row >= 1 && ui->row <= NAV_NODES);
    ev(UI_NAV_UP);
    CHECK_EQ(ui->row, COG_ROW);
    ev(UI_LATCH);                                                                 // a push: SOUND, on Load
    CHECK(ui->in_rack && tab_kind(&ui_app.rack, ui->menu_tab) == TAB_SOUND);
    CHECK_EQ(ui->row, 1);
    CHECK(ui->sound_from_cog);
    app_draw_frame(&ui_app);                                                      // (the preset's box on the right)
    synth_ui_handle(ui, &ui_app.params, &ui_app.seq, &ui_app.rack, UI_LATCH);    // Load: the app opens the preset browser
    CHECK_EQ(ui->preset_req, PRESET_REQ_LOAD);
    ui->preset_req = PRESET_REQ_NONE;
    ui->row = 6;                                                                  // the synth's settings follow: Type
    CHECK_EQ(scr_general_setting(6), CFGP_TYPE);
    CHECK_EQ(scr_general_setting(5), -1);                                         // (Seq is the preset's)
    synth_ui_handle(ui, &ui_app.params, &ui_app.seq, &ui_app.rack, UI_BACK);     // Back: the map at once, on the cog
    CHECK(synth_ui_at_home(ui, &ui_app.rack) && !ui->map_at);
    CHECK_EQ(ui->row, COG_ROW);
    CHECK(!ui->sound_from_cog);
    synth_ui_go(ui, &ui_app.rack, SYNTH_GO_SOUND);                                // SOUND another way: Back climbs to the header first
    ui->row = 3;
    synth_ui_handle(ui, &ui_app.params, &ui_app.seq, &ui_app.rack, UI_BACK);
    CHECK(tab_kind(&ui_app.rack, ui->menu_tab) == TAB_SOUND && ui->row == 0);
}

// The PORTS tab carries what a module's pie has no line for (ADR-071): a cable's level, a Mixer's input, Para, Env trig.
TEST(a_node_ports_tab_sets_a_cables_level_and_the_mixers_input) {
    open_map();
    rack_t *r = &ui_app.rack;
    rack_clear(r);
    CHECK(rack_insert(r, 0, MOD_OSC));
    CHECK(rack_insert(r, 1, MOD_MIXER));
    CHECK(rack_audio_connect(r, 0, 1, 0));
    synth_ui_rebuild_pages(&ui_app.ui, r);
    ui_app.ui.in_rack = true;
    ui_app.ui.menu_tab = tab_index_of(r, TAB_RACK);
    open_node(0);
    ui_app.ui.map_page = 1;                                       // PORTS: in --, out -> MIX 1.00, its input
    const int k = rack_audio_cable(r, 0, 1, 0);
    CHECK(k >= 0);
    ui_app.ui.row = 10 + 2;
    ev(UI_NAV_LEFT);
    CHECK(r->cable[k].amt < 1.0f);
    ui_app.ui.row = 10 + 3;
    ev(UI_NAV_RIGHT);
    CHECK_EQ(r->cable[k].param, 1);                               // in2
}

TEST(a_node_ports_tab_sets_para_and_env_trig) {
    map_on_sample_rack();
    rack_t *r = &ui_app.rack;
    open_node(1);                                                 // the filter: in, out, the LFO's, para
    ui_app.ui.map_page = 1;
    ui_app.ui.row = 10 + 4;
    ev(UI_NAV_RIGHT);
    CHECK_EQ(r->slot[1].para, 1);
    ui_app.ui.row = 10 + 5;                                       // env trig, under it
    ev(UI_NAV_RIGHT);
    CHECK_EQ(r->slot[1].penv, PARA_ENV_RETRIG);
    ui_app.ui.row = 10 + 4;
    ev(UI_LATCH);                                                 // a push toggles it too
    CHECK_EQ(r->slot[1].para, 0);
}
