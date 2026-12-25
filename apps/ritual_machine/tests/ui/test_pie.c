// Pie menus (framework/ui/popup.h; apps/ritual_machine/docs/DESIGN.md ADR-071): the step's menu, Tools, the map. The joystick points in
// eight directions, its push picks, or the push held: tilt, let go.
#include "ui_test.h"
#include "core/ui_internal.h"
#include "core/ui_screen.h"
#include "core/ui_settings.h"
#include "core/nav_graph.h"
#include "control/gesture.h"

#define BACK  CTL_BTN_2
#define SHIFT CTL_BTN_3
#define MENU  CTL_BTN_1

// The stick out towards a direction (-1 / 0 / 1 an axis), `far` of the way; (0, 0) lets it go.
static void stick(int x, int y, int far) {
    const int c = INPUT_AXIS_CENTER, r = c - 1;
    ev_knob(CTL_JOY_X, c + x * r * far / 100);
    ev_knob(CTL_JOY_Y, c + y * r * far / 100);
}
static void flick(int x, int y) { stick(x, y, 80); stick(0, 0, 0); }

static void walk_on_the_picture(void) {
    ui_fresh(); ui_demo_pattern();
    CHECK(synth_ui_go(&ui_app.ui, &ui_app.rack, SYNTH_GO_SEQ));
    ui_app.ui.row = SEQ_ROW_PIC;
}

TEST(pie_the_stick_reads_eight_directions) {
    CHECK_EQ(gst_stick_oct(0, 0, 200), -1);
    CHECK_EQ(gst_stick_oct(150, -150, 200), -1);
    CHECK_EQ(gst_stick_oct(0, -500, 200), 0);
    CHECK_EQ(gst_stick_oct(360, -360, 200), 1);
    CHECK_EQ(gst_stick_oct(500, 0, 200), 2);
    CHECK_EQ(gst_stick_oct(360, 360, 200), 3);
    CHECK_EQ(gst_stick_oct(0, 500, 200), 4);
    CHECK_EQ(gst_stick_oct(-360, 360, 200), 5);
    CHECK_EQ(gst_stick_oct(-500, 0, 200), 6);
    CHECK_EQ(gst_stick_oct(-360, -360, 200), 7);
    CHECK_EQ(gst_stick_oct(500, -150, 200), 2);                           // (within 22 degrees of an axis: the axis)
    CHECK_EQ(gst_stick_oct(500, -250, 200), 1);
}

TEST(pie_the_step_menu_is_pointed_at_and_a_push_picks) {
    walk_on_the_picture();
    synth_ui_t *ui = &ui_app.ui;
    const int cursor = ui->cursor;
    ev_tap(CTL_JOY_SW);
    CHECK_EQ(ui->seq_open, SEQ_MENU);
    CHECK_EQ(ui->seq_item, 0);                                            // Edit, at the top
    flick(1, 1);                                                          // down-right: Clear
    CHECK_EQ(ui->seq_item, 3);                                            // (let go, the highlight stays)
    flick(-1, -1);                                                        // up-left: Chord (Poly)
    CHECK_EQ(ui->seq_item, 7);
    CHECK_EQ(ui->cursor, cursor);                                         // the stick did not walk
    ev_tap(CTL_JOY_SW);
    CHECK_EQ(ui->seq_open, SEQ_CHORDS);
    ev_tap(BACK);
    ev_tap(CTL_JOY_SW);
    ev_turn(CTL_ENC_B, 1);                                                // encoder B: round the options
    CHECK_EQ(ui->seq_item, 1);
    ev_turn(CTL_ENC_B, -2);
    CHECK_EQ(ui->seq_item, 7);
    ev_tap(BACK);
    CHECK_EQ(ui->seq_open, SEQ_WALK);
}

TEST(pie_the_stick_springing_back_keeps_the_highlight) {
    walk_on_the_picture();
    ev_tap(CTL_JOY_SW);
    stick(1, 1, 90);
    CHECK_EQ(ui_app.ui.seq_item, 3);
    stick(0, 1, 50);                                                      // on its way back one axis leads: not a new direction
    CHECK_EQ(ui_app.ui.seq_item, 3);
    stick(0, 0, 0);
    stick(0, 1, 60);                                                      // out again: it is
    CHECK_EQ(ui_app.ui.seq_item, 4);
    stick(0, 0, 0);
}

TEST(pie_the_push_held_tilted_and_let_go_picks) {
    walk_on_the_picture();
    seq_t *q = &ui_app.seq;
    CHECK(!seq_step_is_rest(&q->step[0]));
    ev_press(CTL_JOY_SW);
    CHECK_EQ(ui_app.ui.seq_open, SEQ_MENU);
    flick(1, 1);                                                          // Clear
    CHECK_EQ(ui_app.ui.seq_open, SEQ_MENU);                               // (still held)
    ev_release(CTL_JOY_SW);
    CHECK_EQ(ui_app.ui.seq_open, SEQ_WALK);
    CHECK(seq_step_is_rest(&q->step[0]));
    // a push let go without pointing leaves the pie up
    ev_tap(CTL_JOY_SW);
    CHECK_EQ(ui_app.ui.seq_open, SEQ_MENU);
}

TEST(pie_the_stick_walks_again_once_back_in_the_middle) {
    walk_on_the_picture();
    ev_tap(CTL_JOY_SW);
    stick(1, -1, 90);                                                     // Add / Remove note
    ev_tap(CTL_JOY_SW);                                                   // picked with the stick still out
    CHECK_EQ(ui_app.ui.seq_open, SEQ_WALK);
    const int cursor = ui_app.ui.cursor;
    stick(1, 0, 90);
    ev_idle(60);
    CHECK_EQ(ui_app.ui.cursor, cursor);
    stick(0, 0, 0);
    stick(1, 0, 90);
    stick(0, 0, 0);
    CHECK_EQ(ui_app.ui.cursor, cursor + 1);
}

TEST(pie_the_map_is_pointed_at_with_the_stick) {
    ui_fresh();
    ev_press(SHIFT); ev_tap(MENU); ev_release(SHIFT);
    CHECK(popup_pie_open(&ui_app.popup));
    flick(1, -1);                                                         // up-right: the sequencer
    CHECK_EQ(ui_app.popup.queue[0].focus, 1);
    ev_tap(CTL_JOY_SW);
    CHECK(!popup_modal(&ui_app.popup));
    CHECK(synth_ui_shows_seq(&ui_app.ui));
}

// SETUP > Machine > Menus on List: the menus as they were, lists.
TEST(pie_menus_are_optional_the_lists_come_back) {
    ui_fresh(); ui_demo_pattern();
    char val[8];
    synth_config_format(&ui_app.rack.cfg, CFGP_MENUS, val, sizeof val);
    CHECK_STR(val, "Pie");                                                // as at first
    CHECK(synth_config_adjust(&ui_app.rack.cfg, CFGP_MENUS, 1) == CFG_LIVE);
    synth_config_format(&ui_app.rack.cfg, CFGP_MENUS, val, sizeof val);
    CHECK_STR(val, "List");
    ev_idle(1);
    // the map: a list with its headings
    ev_press(SHIFT); ev_tap(MENU); ev_release(SHIFT);
    CHECK(popup_modal(&ui_app.popup) && !popup_pie_open(&ui_app.popup));
    CHECK(ui_list_pick("Sequencer"));
    CHECK(synth_ui_shows_seq(&ui_app.ui));
    ev_press(SHIFT); ev_tap(MENU); ev_release(SHIFT);
    CHECK(ui_list_pick("Setup >"));
    CHECK(ui_list_pick("Global macros"));
    CHECK(!popup_modal(&ui_app.popup));
    // the step's menu and Tools: lines, walked up and down
    CHECK(synth_ui_go(&ui_app.ui, &ui_app.rack, SYNTH_GO_SEQ));
    ui_app.ui.row = SEQ_ROW_PIC;
    ev_tap(CTL_JOY_SW);
    CHECK_EQ(ui_app.ui.seq_open, SEQ_MENU);
    CHECK(!synth_ui_pie_open(&ui_app.ui, &ui_app.rack));
    ev_tap(CTL_JOY_DOWN);
    CHECK_EQ(ui_app.ui.seq_item, 1);
    stick(0, 1, 80); stick(0, 0, 0);                                      // the joystick walks it too
    CHECK_EQ(ui_app.ui.seq_item, 2);
    ev_tap(BACK);
    CHECK_EQ(ui_app.ui.seq_open, SEQ_WALK);
    ev_press(CTL_JOY_SW); stick(0, 1, 80); stick(0, 0, 0); ev_release(CTL_JOY_SW);
    CHECK_EQ(ui_app.ui.seq_open, SEQ_MENU);                               // (let go picks nothing in a list)
    // saved with the machine's settings
    char buf[2048];
    CHECK(ui_settings_to_text(&ui_app.ui, &ui_app.rack, buf, sizeof buf) > 0);
    CHECK(strstr(buf, "\nmenus list\n") != NULL);
    ui_app.rack.cfg.menu_list = 0;
    CHECK(ui_settings_from_text(&ui_app.ui, &ui_app.rack, buf));
    CHECK_EQ(ui_app.rack.cfg.menu_list, 1);
    ui_app.rack.cfg.menu_list = 0;
}

/* ---- a module's menu on the rack's map ---- */

// The map's cursor on `node`, on the RACK tab.
static void on_node(int node) {
    synth_ui_t *ui = &ui_app.ui;
    ui->in_rack = true;
    ui->menu_tab = tab_index_of(&ui_app.rack, TAB_RACK);
    ui->row = node + 1;
    ev_idle(1);
}
static int slot_of(module_type_t t) {
    for (int i = 0; i < ui_app.rack.count; i++) if (ui_app.rack.slot[i].type == t) return i;
    return -1;
}
static bool pie_up(void) { return synth_ui_pie_open(&ui_app.ui, &ui_app.rack); }

TEST(pie_a_modules_menu_is_pointed_at) {
    ui_fresh();
    const int fl = slot_of(MOD_FILTER);
    CHECK(fl >= 0);
    on_node(fl);
    ev_tap(CTL_JOY_SW);
    CHECK(ui_app.ui.rack_menu);
    CHECK(pie_up());
    flick(0, 1);                                                          // down: Delete
    CHECK_EQ(ui_app.ui.map_slot, 4);
    flick(0, -1);                                                         // up: Edit
    CHECK_EQ(ui_app.ui.map_slot, 0);
    ev_turn(CTL_ENC_B, 1);                                                // encoder B: round the options
    CHECK_EQ(ui_app.ui.map_slot, 1);
    ev_turn(CTL_ENC_B, -1);
    ev_tap(BACK);
    CHECK(!ui_app.ui.rack_menu);
    ev_tap(CTL_JOY_SW);
    CHECK_EQ(ui_app.ui.map_slot, 0);                                      // opened again: at the top
    flick(0, 1);
    const int count = ui_app.rack.count;
    ev_tap(CTL_JOY_SW);                                                   // Delete asks first, No focused
    CHECK(popup_modal(&ui_app.popup));
    ev_tap(CTL_JOY_SW);                                                   // No: still there, the pie too
    CHECK_EQ(ui_app.rack.count, count);
    CHECK(pie_up());
    stick(0, 1, 100);                                                     // all the way down asks too
    ev_idle(100);
    stick(0, 0, 0);
    CHECK(popup_modal(&ui_app.popup));
    CHECK_EQ(ui_app.rack.count, count);
    ev_tap(CTL_JOY_LEFT);                                                 // Yes
    ev_tap(CTL_JOY_SW);
    CHECK_EQ(ui_app.rack.count, count - 1);
    CHECK(!ui_app.ui.rack_menu);
}

TEST(pie_a_modules_menu_takes_the_push_held_and_let_go) {
    ui_fresh();
    const int fl = slot_of(MOD_FILTER);
    on_node(fl);
    ev_press(CTL_JOY_SW);
    CHECK(pie_up());
    flick(0, -1);                                                         // Edit
    CHECK(pie_up());                                                      // (still held)
    ev_release(CTL_JOY_SW);
    CHECK_EQ(ui_app.ui.map_at, fl + 1);                                   // its page
}

TEST(pie_insert_takes_a_category_then_a_module_from_a_list) {
    ui_fresh();
    on_node(slot_of(MOD_FILTER));
    ev_tap(CTL_JOY_SW);
    flick(1, -1);                                                         // up-right: Insert
    ev_tap(CTL_JOY_SW);
    CHECK(ui_app.ui.rack_menu);
    CHECK(pie_up());                                                      // the categories
    flick(-1, 0);                                                         // left: Space
    CHECK_EQ(ui_app.ui.map_cat, 6);
    ev_tap(CTL_JOY_SW);
    CHECK(!pie_up());                                                     // the list
    CHECK_EQ(ui_app.ui.rack_type, MOD_DELAY);
    flick(0, 1);                                                          // the stick walks it
    CHECK_EQ(ui_app.ui.rack_type, MOD_REVERB);
    ev_turn(CTL_ENC_B, -1);
    CHECK_EQ(ui_app.ui.rack_type, MOD_DELAY);
    ev_turn(CTL_ENC_B, -1);                                               // (round its ends)
    CHECK_EQ(ui_app.ui.rack_type, MOD_HADAMARD);
    ev_tap(BACK);
    CHECK(pie_up());                                                      // the categories again, then the node's pie
    ev_tap(BACK);
    CHECK(pie_up());
    ev_tap(BACK);
    CHECK(!ui_app.ui.rack_menu);
    ev_tap(CTL_JOY_SW);
    flick(1, -1);
    ev_tap(CTL_JOY_SW);
    stick(1, -1, 100);                                                    // all the way: Filter, and nothing more while held
    ev_idle(200);
    CHECK_EQ(ui_app.ui.map_cat, 1);
    CHECK(!pie_up());
    stick(0, 0, 0);
    const int count = ui_app.rack.count;
    ev_tap(CTL_JOY_SW);                                                   // takes it: on the map, to be placed
    CHECK_EQ(ui_app.rack.count, count + 1);
}

TEST(pie_the_module_list_goes_up_and_down_with_every_control) {
    ui_fresh();
    on_node(slot_of(MOD_FILTER));
    ev_tap(CTL_JOY_SW);
    flick(1, -1);                                                         // Insert
    ev_tap(CTL_JOY_SW);
    flick(-1, 0);                                                         // Space
    ev_tap(CTL_JOY_SW);
    CHECK_EQ(ui_app.ui.rack_type, MOD_DELAY);
    flick(0, 1); flick(0, 1);
    CHECK_EQ(ui_app.ui.rack_type, MOD_HADAMARD);
    flick(0, -1);                                                         // the stick up
    CHECK_EQ(ui_app.ui.rack_type, MOD_REVERB);
    ev_tap(CTL_JOY_UP);
    CHECK_EQ(ui_app.ui.rack_type, MOD_DELAY);
    ev_tap(CTL_JOY_DOWN);
    CHECK_EQ(ui_app.ui.rack_type, MOD_REVERB);
    stick(0, -1, 100);                                                    // all the way up: up, nothing picked
    ev_idle(200);
    CHECK(scr_map_list_open(&ui_app.ui));
    stick(0, 0, 0);
}

TEST(pie_add_mod_has_its_own_categories) {
    ui_fresh();
    on_node(slot_of(MOD_FILTER));
    ev_tap(CTL_JOY_SW);
    flick(-1, -1);                                                        // up-left: Add mod
    ev_tap(CTL_JOY_SW);
    flick(0, -1);                                                         // Generate
    ev_tap(CTL_JOY_SW);
    CHECK_EQ(ui_app.ui.mod_type, MOD_LFO);
    const int count = ui_app.rack.count;
    ev_tap(CTL_JOY_SW);
    CHECK_EQ(ui_app.rack.count, count + 1);
}

TEST(pie_cables_opens_the_cable_rows) {
    ui_fresh();
    on_node(slot_of(MOD_FILTER));
    ev_tap(CTL_JOY_SW);
    flick(-1, 1);                                                         // down-left: Cables
    CHECK_EQ(ui_app.ui.map_slot, 5);
    ev_tap(CTL_JOY_SW);
    CHECK(ui_app.ui.rack_menu);
    CHECK(!pie_up());
    const int n = ui_app.rack.n_cables;
    ev_tap(CTL_JOY_SW);                                                   // a push on a cable's row takes it out
    CHECK_EQ(ui_app.rack.n_cables, n - 1);
    ev_tap(BACK);
    CHECK(pie_up());
    ev_tap(BACK);
    CHECK(!ui_app.ui.rack_menu);
}

TEST(pie_the_strings_stack_cycles_and_the_pie_stays) {
    ui_fresh();
    ui_set_type(SYNTH_STRINGS);
    on_node(NAV_VOICE);
    ev_tap(CTL_JOY_SW);
    CHECK(pie_up());
    flick(1, 1);                                                          // down-right: Stack
    CHECK_EQ(ui_app.ui.map_slot, 3);
    const int was = str_stack_now(&ui_app.params.str);
    ev_tap(CTL_JOY_SW);
    CHECK(str_stack_now(&ui_app.params.str) != was);
    CHECK(pie_up());
    ev_tap(BACK);
    CHECK(!ui_app.ui.rack_menu);
}

TEST(pie_para_is_in_a_modules_pie_and_a_push_steps_off_legato_retrig) {
    ui_fresh();
    const int fl = slot_of(MOD_FILTER), oc = slot_of(MOD_OSC);
    CHECK(fl >= 0 && oc >= 0);
    rack_slot_t *s = &ui_app.rack.slot[fl];
    CHECK(rack_can_para(&ui_app.rack, fl) && !rack_can_para(&ui_app.rack, oc));
    CHECK_EQ(s->para, 0);
    on_node(fl);
    ev_tap(CTL_JOY_SW);
    CHECK(pie_up());
    flick(1, 1);                                                          // down-right, where the voice's Stack is: Para
    CHECK_EQ(ui_app.ui.map_slot, 3);
    ev_tap(CTL_JOY_SW);
    CHECK(s->para == 1 && s->penv == PARA_ENV_LEGATO);
    CHECK(pie_up());                                                      // (the pie stays)
    ev_tap(CTL_JOY_SW);
    CHECK(s->para == 1 && s->penv == PARA_ENV_RETRIG);
    ev_tap(CTL_JOY_SW);
    CHECK(s->para == 0 && s->penv == PARA_ENV_LEGATO);
    CHECK(pie_up());
    ev_tap(BACK);
    on_node(oc);                                                          // a source has no Para: nothing down-right
    ev_tap(CTL_JOY_SW);
    CHECK(pie_up());
    uint8_t seen = 0;
    flick(1, 1);
    seen = (uint8_t)ui_app.ui.map_slot;
    CHECK(seen != 3);
    ev_tap(BACK);
}

/* ---- all the way out picks ---- */

TEST(pie_all_the_way_out_picks_without_a_push) {
    walk_on_the_picture();
    seq_t *q = &ui_app.seq;
    ev_tap(CTL_JOY_SW);
    stick(1, 1, 100);                                                     // down-right: Clear
    ev_idle(100);
    CHECK_EQ(ui_app.ui.seq_open, SEQ_WALK);
    CHECK(seq_step_is_rest(&q->step[0]));
    stick(0, 0, 0);
}

TEST(pie_the_held_box_charges_until_the_pick) {
    walk_on_the_picture();
    ev_tap(CTL_JOY_SW);
    stick(1, 1, 100);                                                     // down-right: Clear
    ev_idle(1);
    int was = ui_app.ui.pie_fx;
    CHECK(was > 0);
    for (int i = 0; i < 200 && ui_app.ui.seq_open == SEQ_MENU; i++) {
        CHECK(ui_app.ui.pie_fx >= was);
        was = ui_app.ui.pie_fx;
        ev_idle(1);
    }
    CHECK(was > 90);
    CHECK_EQ(ui_app.ui.seq_open, SEQ_WALK);
    CHECK_EQ(ui_app.ui.pie_fx, PIE_FX_NONE);
    stick(0, 0, 0);
}

TEST(pie_the_stick_highlights_nothing_only_the_charge_shows) {
    walk_on_the_picture();
    ev_tap(CTL_JOY_SW);
    ev_idle(1);
    CHECK_EQ(ui_app.ui.pie_fx, PIE_FX_NONE);                              // (opened: what a push would pick)
    stick(1, 1, 50);                                                      // pointing, not all the way
    ev_idle(1);
    CHECK_EQ(ui_app.ui.pie_fx, PIE_FX_PLAIN);
    stick(0, 0, 0);
    ev_idle(1);
    CHECK_EQ(ui_app.ui.pie_fx, PIE_FX_PLAIN);
    ev_turn(CTL_ENC_B, 1);                                                // the encoder: its highlight shows
    ev_idle(1);
    CHECK_EQ(ui_app.ui.pie_fx, PIE_FX_NONE);
}

TEST(pie_letting_go_before_the_charge_is_full_picks_nothing) {
    walk_on_the_picture();
    ev_tap(CTL_JOY_SW);
    stick(1, 1, 100);
    ev_idle(3);
    CHECK(ui_app.ui.pie_fx > 0);
    stick(0, 0, 0);
    ev_idle(100);
    CHECK_EQ(ui_app.ui.seq_open, SEQ_MENU);
    CHECK_EQ(ui_app.ui.pie_fx, PIE_FX_PLAIN);
}

TEST(pie_one_axis_arriving_first_does_not_pick_beside_the_diagonal) {
    walk_on_the_picture();
    ev_tap(CTL_JOY_SW);
    ev_knob(CTL_JOY_X, INPUT_VALUE_MAX);                                  // X is read before Y: "right" for a moment
    ev_knob(CTL_JOY_Y, INPUT_VALUE_MAX);
    CHECK_EQ(ui_app.ui.seq_open, SEQ_MENU);                               // (not there long enough yet)
    CHECK_EQ(ui_app.ui.seq_item, 3);
    ev_idle(100);
    CHECK_EQ(ui_app.ui.seq_open, SEQ_WALK);
    stick(0, 0, 0);
}

TEST(pie_the_next_pie_waits_for_the_stick_to_come_back) {
    ui_fresh();
    ev_press(SHIFT); ev_tap(MENU); ev_release(SHIFT);
    stick(-1, 1, 100);                                                    // down-left: More
    ev_idle(100);
    CHECK(popup_pie_open(&ui_app.popup));
    CHECK_STR(ui_app.popup.queue[0].title, "MAP: MORE");
    stick(-1, 0, 100);                                                    // still out: it points, it picks nothing
    ev_idle(100);
    CHECK_STR(ui_app.popup.queue[0].title, "MAP: MORE");
    stick(0, 0, 0);
}

TEST(pie_an_empty_direction_highlights_the_nearest_option) {
    CHECK_EQ(pie_nearest(1u << 0 | 1u << 4, 30, -90), 0);
    CHECK_EQ(pie_nearest(1u << 0 | 1u << 4, 90, 30), 4);
    CHECK_EQ(pie_nearest(0, 1, 1), -1);
    CHECK_EQ(pie_nearest(0xFF, 0, 0), -1);
}
