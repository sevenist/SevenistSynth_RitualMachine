// Mappings (Min / Max / curve), the catch in knob position, and macros with several destinations (core/curves.h, ui_input.c, scr_macros.c).
#include "ui_test.h"
#include "app/app_internal.h"
#include "core/patch.h"
#include "core/curves.h"
#include <math.h>

#define SHIFT CTL_BTN_3

static dx7_patch_t *fm(void) { return &ui_app.rack.cfg.fm; }
static mod_entry_t fm_param(int op, int v, int min, int max, int curve) {
    return (mod_entry_t){ME_PARAM, ACT_NONE, 0, {MACRO_FM, (uint8_t)op, (uint8_t)v}, (uint8_t)min, (uint8_t)(100 - max), (uint8_t)curve};
}

TEST(curves_end_points_shape_and_order) {
    for (int id = 0; id < curve_count(); id++) {
        CHECK(fabsf(curve_eval(id, 0.0f)) < 1e-6f);
        CHECK(fabsf(curve_eval(id, 1.0f) - 1.0f) < 1e-6f);
        float prev = -1.0f;
        int bad = 0;
        for (int i = 0; i <= 200; i++) { const float y = curve_eval(id, (float)i / 200.0f); if (y < prev - 1e-6f) bad++; prev = y; }
        CHECK_EQ(bad, 0);                                                  // every built-in curve rises
    }
    CHECK(curve_eval(CURVE_EXP, 0.5f) < 0.3f);
    CHECK(curve_eval(CURVE_LOG, 0.5f) > 0.7f);
    CHECK(fabsf(curve_eval(CURVE_S, 0.5f) - 0.5f) < 1e-3f);
    CHECK_EQ(curve_by_name("exp"), CURVE_EXP);
    CHECK_EQ(curve_by_name("nope"), -1);
}

TEST(mapping_range_inverts_and_finds_the_first_position) {
    mapping_t m = {{MACRO_FM, 0, 0}, 0.20f, 0.80f, CURVE_LIN};
    CHECK(fabsf(mapping_apply(&m, 0.0f) - 0.2f) < 1e-5f);
    CHECK(fabsf(mapping_apply(&m, 1.0f) - 0.8f) < 1e-5f);
    m.min = 1.0f; m.max = 0.0f;                                          // Min 100, Max 0: inverted
    CHECK(fabsf(mapping_apply(&m, 0.0f) - 1.0f) < 1e-5f);
    CHECK(fabsf(mapping_apply(&m, 1.0f)) < 1e-5f);
    m = (mapping_t){{MACRO_FM, 0, 0}, 0, 1, CURVE_LIN};
    CHECK(abs(mapping_inverse(&m, 0.5f) - MAPPING_POSITIONS / 2) <= 1);
    m.max = 0.5f;                                                         // Max 50: a value of 0.8 is out of reach, the nearest is the top
    CHECK_EQ(mapping_inverse(&m, 0.8f), MAPPING_POSITIONS - 1);
}

TEST(mapping_shift_knob_range_and_inverted) {
    ui_fresh();
    ui_set_type(SYNTH_FM);
    ui_app.rack.cfg.knob_mode = 1;                                         // Direct
    modifiers_set(MODL_SHIFT, CTL_COL_KNOB_2, fm_param(0, DXV_LEVEL, 20, 80, CURVE_LIN));
    ev_press(SHIFT);
    ev_knob(CTL_COL_KNOB_2, 0);
    CHECK_EQ(fm()->op[0].level, 20);                                       // 20 % of 0..99
    ev_knob(CTL_COL_KNOB_2, INPUT_VALUE_MAX);
    CHECK_EQ(fm()->op[0].level, 79);
    ev_release(SHIFT);
    modifiers_set(MODL_SHIFT, CTL_COL_KNOB_2, fm_param(0, DXV_LEVEL, 100, 0, CURVE_LIN));
    ev_press(SHIFT);
    ev_knob(CTL_COL_KNOB_2, 10);
    CHECK(fm()->op[0].level >= 98);                                        // inverted: the knob at the bottom = the top of the range
    ev_release(SHIFT);
}

TEST(mapping_catch_in_knob_position_with_a_curve) {
    ui_fresh();
    ui_set_type(SYNTH_FM);
    ui_app.rack.cfg.knob_mode = 0;                                         // Catch
    modifiers_set(MODL_SHIFT, CTL_COL_KNOB_2, fm_param(0, DXV_LEVEL, 0, 100, CURVE_EXP));
    fm()->op[0].level = 50;
    ev_press(SHIFT);
    ev_idle(1);
    ev_knob(CTL_COL_KNOB_2, 100);                                          // far below where Exp reaches 50
    CHECK_EQ(fm()->op[0].level, 50);
    CHECK_EQ(ui_app.ui.knob_catch_dir[2], 1);                              // turn right to catch
    int v = 100;
    for (; v <= INPUT_VALUE_MAX && fm()->op[0].level == 50; v += 8) ev_knob(CTL_COL_KNOB_2, v);
    const float knob = (float)(v - 8) / INPUT_VALUE_MAX;
    CHECK(fabsf(curve_eval(CURVE_EXP, knob) * 99.0f - 50.0f) < 6.0f);      // caught where the curve gives about 50
    ev_knob(CTL_COL_KNOB_2, INPUT_VALUE_MAX);
    CHECK_EQ(fm()->op[0].level, 99);
    ev_release(SHIFT);
}

TEST(macro_drives_every_destination_through_its_mapping) {
    ui_fresh();
    ui_set_type(SYNTH_FM);
    memset(ui_app.ui.macro, 0, sizeof ui_app.ui.macro);
    CHECK(synth_ui_macro_add(&ui_app.ui, 0, &(macro_t){MACRO_FM, 0, DXV_LEVEL}));
    CHECK(synth_ui_macro_add(&ui_app.ui, 0, &(macro_t){MACRO_FM, 1, DXV_LEVEL}));
    ui_app.ui.macro[0].d[1].min = 1.0f; ui_app.ui.macro[0].d[1].max = 0.0f;     // the second goes the other way
    ui_app.rack.cfg.knob_mode = 1;                                          // (Direct: no catch)
    ev_knob(CTL_COL_KNOB_0, INPUT_VALUE_MAX);                               // K1 plays M1
    CHECK_EQ(fm()->op[0].level, 99);
    CHECK_EQ(fm()->op[1].level, 0);
    ev_knob(CTL_COL_KNOB_0, 0);
    CHECK_EQ(fm()->op[0].level, 0);
    CHECK_EQ(fm()->op[1].level, 99);
}

TEST(macro_learn_adds_dedups_fills_and_removes) {
    ui_fresh();
    memset(ui_app.ui.macro, 0, sizeof ui_app.ui.macro);
    for (int i = 0; i < SYNTH_UI_MACRO_DESTS; i++) CHECK(synth_ui_macro_add(&ui_app.ui, 4, &(macro_t){MACRO_GLOBAL, 0, (uint8_t)i}));
    CHECK(!synth_ui_macro_add(&ui_app.ui, 4, &(macro_t){MACRO_GLOBAL, 0, 20}));          // full
    CHECK(!synth_ui_macro_add(&ui_app.ui, 3, &(macro_t){MACRO_NONE, 0, 0}));
    CHECK(synth_ui_macro_add(&ui_app.ui, 3, &(macro_t){MACRO_GLOBAL, 0, 2}));
    CHECK(!synth_ui_macro_add(&ui_app.ui, 3, &(macro_t){MACRO_GLOBAL, 0, 2}));           // already in it
    synth_ui_macro_remove(&ui_app.ui, 4, 0);
    CHECK_EQ(ui_app.ui.macro[4].n, SYNTH_UI_MACRO_DESTS - 1);
    CHECK_EQ(ui_app.ui.macro[4].d[0].t.prm, 1);                                        // the others moved up
    // Shift + R1 adds the row under the cursor to macro 1 (it does not replace it)
    ui_fresh();
    const int n0 = ui_app.ui.macro[0].n;
    CHECK(synth_ui_open_node(&ui_app.ui, &ui_app.rack, 0, 0));          // a node page's value row
    ui_app.ui.row = 4 + 2;
    ev_press(SHIFT); ev_knob(CTL_KNOB_R1, 300); ev_knob(CTL_KNOB_R1, 320); ev_release(SHIFT);
    CHECK_EQ(ui_app.ui.macro[0].n, n0 + 1);
}

TEST(macros_saved_with_the_sound_with_range_and_curve) {
    ui_fresh();
    memset(ui_app.ui.macro, 0, sizeof ui_app.ui.macro);
    synth_ui_macro_add(&ui_app.ui, 6, &(macro_t){MACRO_FM, 2, DXV_EG_T2});
    synth_ui_macro_add(&ui_app.ui, 6, &(macro_t){MACRO_MODULE, ui_app.rack.slot[0].id, 1});
    ui_app.ui.macro[6].d[1] = (mapping_t){ui_app.ui.macro[6].d[1].t, 0.10f, 0.70f, CURVE_S};
    macro_def_t before[SYNTH_UI_MACROS];
    memcpy(before, ui_app.ui.macro, sizeof before);
    static char txt[STORAGE_FILE_MAX];
    CHECK(patch_to_text(&ui_app.rack, &ui_app.params, &ui_app.ui, false, NULL, false, txt, sizeof txt) > 0);   // the macros belong to the sound (core/patch.h)
    CHECK(strstr(txt, "macro 7 fm 2 9\n") != NULL);
    CHECK(strstr(txt, " range 10 70 curve s\n") != NULL);
    memset(ui_app.ui.macro, 0, sizeof ui_app.ui.macro);
    CHECK(patch_from_text(&ui_app.rack, &ui_app.params, &ui_app.ui, NULL, NULL, txt));
    CHECK(memcmp(before, ui_app.ui.macro, sizeof before) == 0);
    // ui.cfg does not hold them (but the global ones: below), and reading it leaves them alone
    ui_settings_to_text(&ui_app.ui, &ui_app.rack, txt, sizeof txt);
    CHECK(strstr(txt, "macro") == NULL);
    CHECK(ui_settings_from_text(&ui_app.ui, &ui_app.rack, "knob direct\nmacro 1 fm 1 1\n"));
    CHECK(memcmp(before, ui_app.ui.macro, SYNTH_UI_SOUND_MACROS * sizeof before[0]) == 0);
}

// The user, 2026-12-04: macros 1..12 are the sound's, 13..16 the machine's: the same whatever sound plays, on the machine's settings, the clock
// and the sound macros, in SETUP > GLOBAL and ui.cfg.
TEST(the_global_macros_are_the_machines_and_drive_what_every_sound_has) {
    ui_stub_ramcard(true);
    ui_fresh();
    synth_ui_t *ui = &ui_app.ui;
    const macro_t vol = {MACRO_CFG, 0, CFGP_VOLUME}, cut = {MACRO_MODULE, ui_app.rack.slot[0].id, 1}, m1 = mac_target(0), m14 = mac_target(13);
    CHECK(synth_ui_macro_add(ui, 12, &vol) && synth_ui_macro_add(ui, 12, &m1));
    CHECK(!synth_ui_macro_add(ui, 12, &cut) && !synth_ui_macro_add(ui, 12, &m14) && !synth_ui_macro_add(ui, 0, &m14));   // no sound values, no global one
    synth_ui_go(ui, &ui_app.rack, SYNTH_GO_GMACROS);                        // the tab: M13..M16, its Add lists them
    ui->row = 1;
    app_draw_frame(&ui_app);
    ev_turn(CTL_ENC_B, 1);
    CHECK_EQ(ui->macro_cur, 13);
    ui->row = 9;
    ev_turn(CTL_ENC_B, 3);                                                  // Vol, Spk, LEDs, BPM
    ev_tap(CTL_JOY_SW);
    CHECK(ui->macro[13].n == 1 && ui->macro[13].d[0].t.kind == MACRO_SEQ && ui->macro[13].d[0].t.prm == SQP_BPM);
    static char txt[STORAGE_FILE_MAX];
    CHECK(patch_to_text(&ui_app.rack, &ui_app.params, ui, false, NULL, false, txt, sizeof txt) > 0);
    CHECK(strstr(txt, "macro 13") == NULL && strstr(txt, "macro 14") == NULL);   // not in a preset ...
    CHECK(patch_from_text(&ui_app.rack, &ui_app.params, ui, NULL, NULL, "patch 3\nmacro 2 glob 1\nmacro 13 cfg spk\n"));
    CHECK(ui->macro[12].n == 2 && ui->macro[1].n == 1);                     // ... and a preset does not touch them
    synth_ui_sound_new(ui, &ui_app.rack);
    CHECK(ui->macro[12].n == 2 && ui->macro[13].n == 1);
    ev_idle(600);
    CHECK(storage_read(UI_SETTINGS_FILE, txt, sizeof txt) > 0 && strstr(txt, "macro 13 cfg vol\nmacro 13 mac 1\nmacro 14 seq 0\n"));
    ui_fresh();
    CHECK(ui_app.ui.macro[12].n == 2 && ui_app.ui.macro[13].n == 1 && mac_of(&ui_app.ui.macro[12].d[1].t) == 0);
}

TEST(mapping_saved_on_a_layer_entry) {
    ui_fresh();
    modifiers_set(MODL_MOD, CTL_COL_KNOB_1, fm_param(3, DXV_FINE, 25, 75, CURVE_LOG));
    static char txt[STORAGE_FILE_MAX];
    CHECK(keymap_layout_to_text(txt, sizeof txt) > 0);
    CHECK(strstr(txt, "mod k2 param fm 3 2 range 25 75 curve log\n") != NULL);
    modifiers_clear();
    CHECK(keymap_layout_from_text(txt));
    const mod_entry_t e = modifiers_get(MODL_MOD, CTL_COL_KNOB_1);
    CHECK(e.kind == ME_PARAM && e.min == 25 && e.max_off == 25 && e.curve == CURVE_LOG);
}

TEST(macros_tab_learn_and_remove) {
    ui_fresh();
    memset(ui_app.ui.macro, 0, sizeof ui_app.ui.macro);
    ui_app.ui.in_rack = true;
    ui_app.ui.menu_tab = tab_index_of(&ui_app.rack, TAB_MACROS);
    CHECK(ui_app.ui.menu_tab >= 0);
    ui_app.ui.row = 1;                                                     // Macro
    ev_turn(CTL_ENC_B, 2);
    CHECK_EQ(ui_app.ui.macro_cur, 2);
    ui_app.ui.row = 9;                                                     // Learn (after Value, Color)
    ev_tap(CTL_JOY_SW);
    ev_idle(1);
    CHECK(synth_ui_at_home(&ui_app.ui, &ui_app.rack) && ui_app.ui.learn_wait && ui_app.ui.learn_macro == 2);
    ev_tap(CTL_JOY_DOWN);                                                  // on the map: a push on a node is not a value, it does its own
    ev_tap(CTL_JOY_SW);
    CHECK(ui_app.ui.learn_wait && ui_app.ui.rack_menu);                    // (its menu)
    ev_tap(CTL_JOY_SW);                                                    // Edit: the node page
    CHECK(ui_app.ui.learn_wait && ui_app.ui.map_at > 0);
    ui_app.ui.row = 5;
    ev_tap(CTL_JOY_SW);                                                    // the push adds the row
    CHECK_EQ(ui_app.ui.macro[2].n, 1);
    CHECK(!ui_app.ui.learn_wait && ui_app.ui.learn_macro == -1);
    ui_app.ui.in_rack = true;
    ui_app.ui.menu_tab = tab_index_of(&ui_app.rack, TAB_MACROS);
    ui_app.ui.row = 6;                                                     // Min
    ev_turn(CTL_ENC_B, 3);
    CHECK_EQ(mapping_min(&ui_app.ui.macro[2].d[0]), 15);
    ui_app.ui.row = 8;                                                     // Curve
    ev_turn(CTL_ENC_B, 1);
    CHECK_EQ(ui_app.ui.macro[2].d[0].curve, CURVE_EXP);
    ui_app.ui.row = 10;                                                    // Remove
    ev_tap(CTL_JOY_SW);
    CHECK_EQ(ui_app.ui.macro[2].n, 0);
}

TEST(macro_on_a_prototype_col_knob_moves_every_destination) {
    ui_board(true);
    ui_fresh();
    ui_set_type(SYNTH_FM);
    memset(ui_app.ui.macro, 0, sizeof ui_app.ui.macro);
    synth_ui_macro_add(&ui_app.ui, 0, &(macro_t){MACRO_FM, 0, DXV_LEVEL});
    synth_ui_macro_add(&ui_app.ui, 0, &(macro_t){MACRO_FM, 4, DXV_LEVEL});
    ui_app.rack.cfg.knob_mode = 1;
    ev_knob(CTL_COL_KNOB_0, INPUT_VALUE_MAX);                              // K1 = Macro 1 (every board, 2026-11-27)
    CHECK_EQ(fm()->op[0].level, 99);
    CHECK_EQ(fm()->op[4].level, 99);
    ui_board(false);
}

// The MACROS tab's Value (ADR-046 phase 5): a macro no knob plays (HWV1 has knobs for macros 1 and 2 only) set from the tab, by the
// joystick alone; it starts from where the first destination is, and a knob that plays the macro moves it.
TEST(macro_value_row_plays_the_macro_without_a_knob) {
    ui_board(true);
    ui_fresh();
    ui_set_type(SYNTH_FM);
    memset(ui_app.ui.macro, 0, sizeof ui_app.ui.macro);
    ui_app.ui.macro[5].pos = -1.0f;                                        // (cleared, a macro is at 0 %: not set since the start)
    synth_ui_macro_add(&ui_app.ui, 5, &(macro_t){MACRO_FM, 0, DXV_LEVEL});
    synth_ui_macro_add(&ui_app.ui, 5, &(macro_t){MACRO_FM, 4, DXV_LEVEL});
    ui_app.ui.macro[5].d[1].min = 1.0f; ui_app.ui.macro[5].d[1].max = 0.0f;   // the second one inverted
    fm()->op[0].level = 40;
    ui_app.ui.in_rack = true;
    ui_app.ui.menu_tab = tab_index_of(&ui_app.rack, TAB_MACROS);
    ui_app.ui.macro_cur = 5;
    ui_app.ui.row = 2;                                                     // Value
    synth_ui_t *ui = &ui_app.ui;
    CHECK(ui->macro[5].pos < 0);
    CHECK_EQ(synth_ui_macro_pos(ui, &ui_app.params, &ui_app.seq, &ui_app.rack, 5, false), 40);   // measured from FM op 1's level
    ev_tap(CTL_JOY_SW);                                                    // latched: the joystick sets it, 5 % a step
    ev_tap(CTL_JOY_RIGHT); ev_tap(CTL_JOY_RIGHT);
    CHECK_EQ(ctl_pct(ui->macro[5].pos), 50);
    CHECK(fm()->op[0].level >= 48 && fm()->op[0].level <= 50);
    CHECK(fm()->op[4].level >= 48 && fm()->op[4].level <= 51);            // (inverted: 100 - 50)
    ev_press(SHIFT); ev_tap(CTL_JOY_LEFT); ev_release(SHIFT);              // Shift: 1 %
    CHECK_EQ(ctl_pct(ui->macro[5].pos), 49);
    ui_app.dirty = true; ev_idle(1);
    for (int k = 0; k < 30; k++) ev_tap(CTL_JOY_RIGHT);                    // held to the end: 100 %
    CHECK(ctl_pct(ui->macro[5].pos) == 100 && fm()->op[0].level == 99 && fm()->op[4].level == 0);
    ev_tap(CTL_JOY_SW);
    ui->row = 1;                                                           // macro 1 (no destination): Value is skipped
    ev_turn(CTL_ENC_B, -5);
    CHECK_EQ(ui->macro_cur, 0);
    ev_tap(CTL_JOY_DOWN);
    CHECK_EQ(ui->row, 3);                                                  // (Color)
    ui_board(false);
}

// A macro's destination can be another macro (framework/control/macro.h): M1 sets M2's position, M2 moves its own destinations and M3,
// down the chain; a link that would loop back is refused; the links are saved with the sound ("macro 1 mac 2 range 0 50").
TEST(macro_drives_another_macro_down_a_chain) {
    ui_fresh();
    ui_set_type(SYNTH_FM);
    synth_ui_t *ui = &ui_app.ui;
    memset(ui->macro, 0, sizeof ui->macro);
    CHECK(synth_ui_macro_add(ui, 1, &(macro_t){MACRO_FM, 0, DXV_LEVEL}));
    CHECK(synth_ui_macro_add(ui, 2, &(macro_t){MACRO_FM, 1, DXV_LEVEL}));
    const macro_t m2 = mac_target(1), m3 = mac_target(2), m1 = mac_target(0);
    CHECK(synth_ui_macro_add(ui, 0, &m2));
    mapping_set_max(&ui->macro[0].d[0], 50);                               // M1 sweeps the lower half of M2
    CHECK(synth_ui_macro_add(ui, 1, &m3));
    CHECK(!synth_ui_macro_add(ui, 2, &m1));                                // M3 -> M1 would loop
    CHECK(!synth_ui_macro_add(ui, 0, &m1));                                // (itself)
    CHECK(!synth_ui_macro_add(ui, 0, &m2));                                // (already in it)
    ui_app.rack.cfg.knob_mode = 1;                                         // (Direct: no catch)
    ev_knob(CTL_COL_KNOB_0, INPUT_VALUE_MAX);                              // K1 plays M1
    CHECK_EQ(ctl_pct(ui->macro[1].pos), 50);
    CHECK_EQ(ctl_pct(ui->macro[2].pos), 50);
    CHECK(fm()->op[0].level >= 48 && fm()->op[0].level <= 51);
    CHECK(fm()->op[1].level >= 48 && fm()->op[1].level <= 51);
    ev_knob(CTL_COL_KNOB_0, 0);
    CHECK(fm()->op[0].level == 0 && fm()->op[1].level == 0);
    char name[24], val[16];
    CHECK(synth_ui_target_describe(&ui_app.params, &ui_app.seq, &ui_app.rack, &m2, name, sizeof name, val, sizeof val));
    CHECK_STR(name, "M2");
    CHECK_STR(val, "0%");
    // saved with the sound, read back the same; a file's loop is dropped
    macro_def_t before[SYNTH_UI_MACROS];
    memcpy(before, ui->macro, sizeof before);
    static char txt[STORAGE_FILE_MAX];
    CHECK(patch_to_text(&ui_app.rack, &ui_app.params, ui, false, NULL, false, txt, sizeof txt) > 0);
    CHECK(strstr(txt, "macro 1 mac 2 range 0 50\n") != NULL);
    CHECK(strstr(txt, "macro 2 mac 3\n") != NULL);
    CHECK(patch_from_text(&ui_app.rack, &ui_app.params, ui, NULL, NULL, txt));
    CHECK(memcmp(before, ui->macro, sizeof before) == 0);
    char *end = txt + strlen(txt);
    snprintf(end, sizeof txt - (size_t)(end - txt), "macro 3 mac 1\n");   // M3 -> M1: a loop
    CHECK(patch_from_text(&ui_app.rack, &ui_app.params, ui, NULL, NULL, txt));
    CHECK_EQ(ui->macro[2].n, 1);
}

// The MACROS tab's Add row: Learn, or (left / right) another macro to drive; one that drives this one back is not offered.
TEST(macros_tab_add_links_another_macro) {
    ui_fresh();
    synth_ui_t *ui = &ui_app.ui;
    memset(ui->macro, 0, sizeof ui->macro);
    const macro_t m1 = mac_target(0);
    CHECK(synth_ui_macro_add(ui, 1, &m1));                                 // M2 already drives M1
    ui_app.ui.in_rack = true;
    ui->menu_tab = tab_index_of(&ui_app.rack, TAB_MACROS);
    ui->macro_cur = 0;
    ui->row = 9;                                                           // Add
    ev_tap(CTL_JOY_RIGHT);
    CHECK_EQ(ui->macro_link, 3);                                           // M3 (not M1 itself, not M2: a loop)
    ev_tap(CTL_JOY_SW);
    CHECK(ui->macro[0].n == 1 && mac_of(&ui->macro[0].d[0].t) == 2 && mapping_is_plain(&ui->macro[0].d[0]));
    CHECK(!ui->learn_req && ui->macro_link == 0);
    ui->row = 9;
    ev_tap(CTL_JOY_LEFT);
    CHECK_EQ(ui->macro_link, SYNTH_UI_SOUND_MACROS);                       // from Learn, the other way: the last of the sound's, M12
    ev_tap(CTL_JOY_RIGHT);
    CHECK_EQ(ui->macro_link, 0);                                           // back to Learn
}
