// The views (apps/ritual_machine/docs/DESIGN.md ADR-046 phase 3): the synth's pages and tabs grouped as SEQ, RACK, PERFORM, PRESETS, SETUP (the
// EDIT view went 2026-11-27: home is the map, RACK's first tab); the header's view selector above the page selector; the page rings of each
// view; Menu = home <-> the last other view; Back climbs to home; MACHINE. (EDIT stays the Pads' grid.)
#include "ui_test.h"
#include "core/ui_screen.h"
#include "app/app_internal.h"

#define MENU CTL_BTN_1
#define BACK CTL_BTN_2

static view_t view(void) { return synth_ui_view(&ui_app.ui, &ui_app.rack); }
static bool on_tab(tab_t t) { return ui_app.ui.in_rack && tab_kind(&ui_app.rack, ui_app.ui.menu_tab) == t; }

TEST(views_the_selector_above_the_page_selector_steps_through_every_view) {
    ui_fresh();
    CHECK(view() == VIEW_RACK && on_tab(TAB_RACK) && ui_app.ui.row >= 1 && !ui_app.ui.view_sel);   // home: the map, which has no header
    ev_tap(CTL_JOY_UP); ev_tap(CTL_JOY_UP);
    CHECK(on_tab(TAB_RACK) && ui_app.ui.row >= 1 && !ui_app.ui.view_sel);
    ev_tap(MENU);
    ui_app.ui.row = 0;
    ev_tap(CTL_JOY_UP);                                                 // up from the page selector: SEQUENCER's cog first (ADR-063)
    CHECK(ui_app.ui.cog_sel && !ui_app.ui.view_sel);
    ev_tap(CTL_JOY_UP);                                                 // then the view selector
    CHECK(ui_app.ui.view_sel && ui_app.ui.row == 0);
    ev_tap(CTL_JOY_UP);                                                 // nowhere further
    CHECK(ui_app.ui.view_sel);
    static const view_t ring[] = {VIEW_PERFORM, VIEW_PRESETS, VIEW_SETUP, VIEW_SEQ};   // (no EDIT; RACK by Menu and Back)
    for (int k = 0; k < 4; k++) {
        ev_tap(CTL_JOY_RIGHT);
        CHECK_EQ(view(), ring[k]);
        CHECK(ui_app.ui.view_sel && ui_app.ui.row == 0);               // the focus stays on the selector
    }
    ev_tap(CTL_JOY_LEFT);
    CHECK_EQ(view(), VIEW_SETUP);
    ev_tap(CTL_JOY_DOWN);                                               // down: the page selector (SETUP has seven tabs)
    CHECK(!ui_app.ui.view_sel && ui_app.ui.row == 0 && on_tab(TAB_KEYBOARD));
    ev_tap(CTL_JOY_UP); ev_tap(CTL_JOY_LEFT);                           // PRESETS has one page: down goes to its first row
    CHECK_EQ(view(), VIEW_PRESETS);
    ev_tap(CTL_JOY_DOWN);
    CHECK(!ui_app.ui.view_sel && ui_app.ui.row == 1 && on_tab(TAB_PRESET));
}

TEST(views_page_rings_stay_in_their_view) {
    ui_fresh();
    char t[32];
    CHECK_EQ(ui_app.ui.page_count, 3);                                 // the main view: the SEQ view's three pages ...
    ev_tap(MENU);                                                       // ... SEQUENCER and PATTERNS around (SEQ SETUP: behind the cog)
    ui_app.ui.row = 0;
    CHECK(synth_ui_shows_seq(&ui_app.ui));
    ev_tap(CTL_JOY_RIGHT); ui_page_title(t, (int)sizeof t); CHECK_STR(t, "PATTERNS");
    ev_tap(CTL_JOY_RIGHT); CHECK(synth_ui_shows_seq(&ui_app.ui));
    synth_ui_go(&ui_app.ui, &ui_app.rack, SYNTH_GO_SOUND);              // RACK: the map, SOUND its settings: no ring (the cog and Back only)
    ui_app.ui.row = 0;
    ev_tap(CTL_JOY_RIGHT); CHECK(on_tab(TAB_SOUND));
    ev_tap(CTL_JOY_LEFT); CHECK(on_tab(TAB_SOUND));
    ev_tap(BACK); CHECK(on_tab(TAB_RACK));                              // (Back from the header: the map)
    ev_press(CTL_BTN_3); ev_turn(CTL_ENC_A, 1); ev_release(CTL_BTN_3);  // (from the map: Page + does nothing)
    CHECK(on_tab(TAB_RACK));
    synth_ui_go(&ui_app.ui, &ui_app.rack, SYNTH_GO_SOUND);
    ui_app.ui.row = 0;
    ev_tap(CTL_JOY_UP); ev_tap(CTL_JOY_RIGHT); ev_tap(CTL_JOY_DOWN);    // PERFORM: MACROS and JOY (ADR-046 decision 3)
    CHECK(on_tab(TAB_MACROS));
    ev_tap(CTL_JOY_RIGHT); CHECK(on_tab(TAB_JOY));
    ev_tap(CTL_JOY_UP); ev_tap(CTL_JOY_RIGHT); ev_tap(CTL_JOY_RIGHT); ev_tap(CTL_JOY_DOWN);   // SETUP
    static const tab_t setup[] = {TAB_KEYBOARD, TAB_KEYS, TAB_MODS, TAB_GMACROS, TAB_LEDS, TAB_CURVES, TAB_MACHINE, TAB_KEYBOARD};
    for (int k = 0; k < 8; k++) { CHECK(on_tab(setup[k])); ev_tap(CTL_JOY_RIGHT); }
}

TEST(views_each_is_shown_where_it_was_left) {
    ui_fresh();
    ev_tap(MENU); ui_app.ui.row = 0;
    ev_tap(CTL_JOY_RIGHT);                                              // SEQ on SEQ SETUP
    const int seq_setup = ui_app.ui.page;
    ev_tap(CTL_JOY_UP); ev_tap(CTL_JOY_RIGHT); ev_tap(CTL_JOY_DOWN); ev_tap(CTL_JOY_RIGHT);   // PERFORM on JOY
    CHECK(on_tab(TAB_JOY));
    ev_tap(CTL_JOY_UP); ev_tap(CTL_JOY_LEFT);                           // back to SEQ: SEQ SETUP
    CHECK(view() == VIEW_SEQ && ui_app.ui.page == seq_setup);
    ev_tap(CTL_JOY_RIGHT);                                              // and PERFORM: JOY
    CHECK(on_tab(TAB_JOY));
}

TEST(views_menu_toggles_home_and_the_last_other_view) {
    ui_fresh();
    ev_tap(MENU);                                                       // the first time: SEQ
    CHECK(view() == VIEW_SEQ && synth_ui_shows_seq(&ui_app.ui) && ui_app.ui.row == 1);
    ev_tap(MENU);
    CHECK(synth_ui_at_home(&ui_app.ui, &ui_app.rack));                 // home: the map
    synth_ui_go(&ui_app.ui, &ui_app.rack, SYNTH_GO_MACHINE);            // SETUP on MACHINE
    ev_tap(MENU);
    CHECK(synth_ui_at_home(&ui_app.ui, &ui_app.rack));
    ev_tap(MENU);
    CHECK(on_tab(TAB_MACHINE));
    synth_ui_go(&ui_app.ui, &ui_app.rack, SYNTH_GO_SOUND);              // RACK's other tab: Menu goes home, then to MACHINE (the last other view)
    ev_tap(MENU);
    CHECK(synth_ui_at_home(&ui_app.ui, &ui_app.rack));
    ev_tap(MENU);
    CHECK(on_tab(TAB_MACHINE));
}

TEST(views_back_climbs_a_row_the_header_then_home) {
    ui_fresh();
    ev_tap(CTL_JOY_DOWN);                                               // the map, a node: Back does nothing (home, no header)
    const int node = ui_app.ui.row;
    CHECK(node >= 1);
    ev_tap(BACK);
    CHECK(ui_app.ui.row == node && synth_ui_at_home(&ui_app.ui, &ui_app.rack));
    synth_ui_go(&ui_app.ui, &ui_app.rack, SYNTH_GO_PATTERNS);           // PATTERNS, row 1
    CHECK(view() == VIEW_SEQ && ui_app.ui.row == 1);
    ev_tap(BACK);
    CHECK(view() == VIEW_SEQ && ui_app.ui.row == 0);
    ev_tap(BACK);
    CHECK(synth_ui_at_home(&ui_app.ui, &ui_app.rack) && ui_app.ui.row == node);   // (the cursor where it was)
    ev_tap(MENU); ui_app.ui.row = 0;
    ev_tap(CTL_JOY_UP); ev_tap(CTL_JOY_RIGHT); ev_tap(CTL_JOY_RIGHT); ev_tap(CTL_JOY_RIGHT);   // the view selector on SETUP: Back goes home at once
    CHECK(ui_app.ui.view_sel && view() == VIEW_SETUP);
    ev_tap(BACK);
    CHECK(synth_ui_at_home(&ui_app.ui, &ui_app.rack) && !ui_app.ui.view_sel);
}

TEST(views_rack_edits_are_applied_at_once_with_the_menu_open) {
    extern int ui_stub_builds;
    ui_fresh();
    CHECK(on_tab(TAB_RACK));
    const int builds = ui_stub_builds;
    ui_app.ui.rack_menu = true;                                         // (a node's menu open)
    ui_app.ui.rack_dirty = true;                                        // a structural edit
    ev_tap(CTL_BTN_3);                                                  // (any key)
    ui_app.ui.rack_menu = false;
    ev_tap(CTL_JOY_DOWN);
    CHECK(!ui_app.ui.rack_dirty);
    CHECK_EQ(ui_stub_builds, builds + 1);
    CHECK(!popup_info_showing(&ui_app.popup));                          // (heard, not said)
}

extern int ui_stub_card_reader;

TEST(views_machine_tab_holds_out_spk_knob_leds_limit_import_and_storage) {
    ui_fresh();
    synth_ui_go(&ui_app.ui, &ui_app.rack, SYNTH_GO_MACHINE);
    CHECK(on_tab(TAB_MACHINE) && ui_app.ui.row == 1);
    const screen_def_t *s = screen_for_tab(TAB_MACHINE);
    CHECK_EQ(s->n, 7);
    CHECK_STR(s->el[0].label, "Out"); CHECK_STR(s->el[1].label, "Spk"); CHECK_STR(s->el[2].label, "Knob"); 
    CHECK_STR(s->el[3].label, "LEDs"); CHECK_STR(s->el[4].label, "Limit"); CHECK_STR(s->el[5].label, "Import"); CHECK_STR(s->el[6].label, "Storage");
    const int knob = ui_app.rack.cfg.knob_mode;
    ui_app.ui.row = 3;
    ev_turn(CTL_ENC_B, 1);                                              // Knob: Catch <-> Direct
    CHECK(ui_app.rack.cfg.knob_mode != knob);
    macro_t m;                                                          // a live setting: a learnable target, as on SOUND
    ui_app.ui.row = 2;
    CHECK(synth_ui_target_at_cursor(&ui_app.ui, &ui_app.rack, &m) && m.kind == MACRO_CFG && m.prm == CFGP_SPEAKER);
    ui_app.ui.row = 5;
    CHECK(synth_ui_target_at_cursor(&ui_app.ui, &ui_app.rack, &m) && m.kind == MACRO_CFG && m.prm == CFGP_LIMIT);
    ui_app.ui.row = 7;
    CHECK(!synth_ui_target_at_cursor(&ui_app.ui, &ui_app.rack, &m));
    const int calls = ui_stub_card_reader;
    ev_tap(CTL_JOY_SW);                                                 // Storage: asked, No first
    CHECK(popup_modal(&ui_app.popup) && ui_app.popup.queue[0].kind == POPUP_ASK && !ui_app.popup.queue[0].yes);
    ev_tap(CTL_JOY_SW);
    CHECK_EQ(ui_stub_card_reader, calls);
    for (int row = 1; row <= 7; row++) { ui_app.ui.row = row; ui_app.dirty = true; ev_idle(1); }   // drawn on every row without trouble
}

TEST(views_jump_slot_to_machine_and_back_to_a_seq_page) {
    ui_fresh();
    CHECK(synth_ui_go(&ui_app.ui, &ui_app.rack, SYNTH_GO_MACHINE));
    synth_ui_jump_save(&ui_app.ui, &ui_app.rack, 0);
    CHECK(synth_ui_go(&ui_app.ui, &ui_app.rack, SYNTH_GO_PATTERNS));
    CHECK(synth_ui_where(&ui_app.ui, &ui_app.rack) == SYNTH_GO_PATTERNS && view() == VIEW_SEQ);
    synth_ui_jump_save(&ui_app.ui, &ui_app.rack, 1);
    synth_ui_go(&ui_app.ui, &ui_app.rack, SYNTH_GO_MAIN);
    CHECK(synth_ui_at_home(&ui_app.ui, &ui_app.rack));                 // (MAIN: home, the map)
    synth_ui_handle(&ui_app.ui, &ui_app.params, &ui_app.seq, &ui_app.rack, UI_JUMP_1);
    CHECK(on_tab(TAB_MACHINE) && view() == VIEW_SETUP);
    synth_ui_handle(&ui_app.ui, &ui_app.params, &ui_app.seq, &ui_app.rack, UI_JUMP_2);
    CHECK(synth_ui_where(&ui_app.ui, &ui_app.rack) == SYNTH_GO_PATTERNS);
    ev_tap(MENU);                                                       // from a jump too: Menu goes home, and back to the view left
    CHECK(synth_ui_at_home(&ui_app.ui, &ui_app.rack));
    ev_tap(MENU);
    CHECK(synth_ui_where(&ui_app.ui, &ui_app.rack) == SYNTH_GO_PATTERNS);
}

/* ---------------- the Pads section's views ---------------- */

static void to_pads(void) { app_set_section(&ui_app, true); ev_idle(1); }

TEST(views_pads_ring_from_the_top_of_the_grid_keeps_the_section) {
    ui_fresh();
    to_pads();
    ui_app.pads_run = true;                                             // the pads' music: it goes on through every view
    CHECK(app_pads_view(&ui_app) == VIEW_EDIT && !ui_app.ui.view_sel);
    ui_app.ui.pad_cur = 5;
    ev_tap(CTL_JOY_UP);                                                 // the grid's second row: up moves the pad
    CHECK(ui_app.ui.pad_cur == 1 && !ui_app.ui.view_sel);
    ev_tap(CTL_JOY_UP);                                                 // its first: the view selector
    CHECK(ui_app.ui.view_sel && ui_app.ui.pad_cur == 1);
    static const view_t ring[] = {VIEW_SEQ, VIEW_RACK, VIEW_PERFORM, VIEW_SETUP, VIEW_EDIT};
    for (int k = 0; k < 5; k++) {
        ev_tap(CTL_JOY_RIGHT);
        CHECK_EQ(app_pads_view(&ui_app), ring[k]);
        CHECK(ui_app.ui.view_sel && ui_app.section == SECTION_PADS && ui_app.pads_run);
        ui_app.dirty = true; ev_idle(1);                                // drawn without trouble
    }
    CHECK(!ui_app.ui.in_rack && !ui_app.ui.pad_fx && !ui_app.ui.pad_steps);
    ev_tap(CTL_JOY_LEFT);                                               // SETUP: a synth tab over the pads
    CHECK(ui_app.ui.in_rack && view() == VIEW_SETUP && ui_app.section == SECTION_PADS);
    ev_tap(CTL_JOY_DOWN);                                               // down: its page selector, then its rows
    CHECK(!ui_app.ui.view_sel && ui_app.ui.row == 0);
    for (int k = 0; k < 4; k++) ev_tap(CTL_JOY_RIGHT);
    CHECK(on_tab(TAB_LEDS));
    ev_tap(CTL_JOY_DOWN);
    CHECK(ui_app.ui.row >= 1 && on_tab(TAB_LEDS));
    ev_tap(BACK);                                                       // Back climbs to its header, then the Pads' home
    CHECK(ui_app.ui.row == 0 && ui_app.ui.in_rack);
    ev_tap(BACK);
    CHECK(!ui_app.ui.in_rack && app_pads_view(&ui_app) == VIEW_EDIT && ui_app.section == SECTION_PADS && ui_app.pads_run);
}

TEST(views_pads_menu_toggles_home_and_the_last_other_view) {
    ui_fresh();
    to_pads();
    ev_tap(MENU);                                                       // at first PAD FX, as Menu in Pads was
    CHECK(ui_app.ui.pad_fx && app_pads_view(&ui_app) == VIEW_RACK);
    ev_tap(MENU);
    CHECK(!ui_app.ui.pad_fx && app_pads_view(&ui_app) == VIEW_EDIT);
    ev_tap(CTL_JOY_UP);                                                 // (the first pad: the top row)
    ev_tap(CTL_JOY_LEFT); ev_tap(CTL_JOY_LEFT);                         // PERFORM by the selector
    CHECK(on_tab(TAB_MACROS) && ui_app.section == SECTION_PADS);
    ev_tap(CTL_JOY_DOWN); ev_tap(CTL_JOY_RIGHT);                        // its JOY tab
    CHECK(on_tab(TAB_JOY));
    ev_tap(MENU);
    CHECK(app_pads_view(&ui_app) == VIEW_EDIT && !ui_app.ui.in_rack);
    ev_tap(MENU);                                                       // back to it, on JOY
    CHECK(on_tab(TAB_JOY) && ui_app.section == SECTION_PADS);
    ev_tap(MENU);
    ui_app.ui.pad_edit = true;                                          // a pad's editor open: EDIT keeps it
    ev_tap(MENU); ev_tap(MENU);
    CHECK(ui_app.ui.pad_edit && app_pads_view(&ui_app) == VIEW_EDIT);
}

TEST(views_each_section_keeps_its_own_tab) {
    ui_fresh();
    synth_ui_go(&ui_app.ui, &ui_app.rack, SYNTH_GO_SOUND);              // the synth on SOUND
    to_pads();
    CHECK(!ui_app.ui.in_rack && app_pads_view(&ui_app) == VIEW_EDIT);  // Pads: its grid, not the synth's tab
    app_pads_tab(&ui_app, SYNTH_GO_MACHINE);                            // MACHINE over the pads
    CHECK(on_tab(TAB_MACHINE));
    app_set_section(&ui_app, false);
    CHECK(on_tab(TAB_SOUND));                                           // the synth: SOUND again
    to_pads();
    CHECK(on_tab(TAB_MACHINE) && ui_app.section == SECTION_PADS);       // Pads: MACHINE again
}

TEST(views_learn_from_a_tab_over_the_pads_goes_to_the_synths_map) {
    ui_fresh();
    to_pads();
    app_pads_tab(&ui_app, SYNTH_GO_MACROS);
    ui_app.ui.learn_macro = 0;                                          // (as the MACROS tab's Learn button)
    ui_app.ui.learn_req = true;
    ev_idle(1);
    CHECK(ui_app.section == SECTION_SYNTH && synth_ui_at_home(&ui_app.ui, &ui_app.rack) && ui_app.ui.learn_wait);
}

TEST(views_knobs_over_the_pads_leave_the_pads_alone) {
    ui_fresh();
    to_pads();
    const pad_t before = ui_app.pads.pad[pads_ui_pad(&ui_app.ui)];
    app_pads_tab(&ui_app, SYNTH_GO_KEYS);
    for (int k = 0; k < 4; k++) ev_knob((control_id_t)(CTL_COL_KNOB_0 + k), 900);
    CHECK(!memcmp(&before, &ui_app.pads.pad[pads_ui_pad(&ui_app.ui)], sizeof before));
}
