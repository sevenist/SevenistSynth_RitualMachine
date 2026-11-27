// The Shift / Mod layers and the MODIFIERS tab (core/modifiers.h, scr_mods.c, app/app_layers.c).
#include "ui_test.h"

#define SHIFT CTL_BTN_3
#define MOD   CTL_KEY(1, 0)                 // A1, given the Mod function by mod_key()

static void mod_key(void) { keymap_set(1 * KEY_COLS + 0, (key_fn_t){ACT_MOD, 0}); }

static bool same_entry(mod_entry_t a, mod_entry_t b) {
    if (a.kind != b.kind) return false;
    if (a.kind == ME_ACTION) return a.act == b.act && a.arg == b.arg;
    if (a.kind == ME_PARAM) return a.m.kind == b.m.kind && a.m.id == b.m.id && a.m.prm == b.m.prm;
    return true;
}

static bool is_col_knob(int c) { return c >= CTL_COL_KNOB_0 && c <= CTL_COL_KNOB_3; }

TEST(modifiers_shift_starting_entries) {
    ui_fresh();
    for (int k = 0; k < SYNTH_UI_COL_KNOBS; k++) {                                 // K1..K4: macros 5..8 (2026-11-27; were Spk, Vol)
        const mod_entry_t e = modifiers_get(MODL_SHIFT, (control_id_t)(CTL_COL_KNOB_0 + k));
        CHECK(e.kind == ME_ACTION && e.act == ACT_MACRO && e.arg == 4 + k);
    }
    CHECK(modifiers_get(MODL_SHIFT, CTL_ENC_A).act == ACT_PAGE_MOVE);
    CHECK(modifiers_get(MODL_SHIFT, CTL_JOY_UP).act == ACT_OCTAVE);
    CHECK(modifiers_get(MODL_SHIFT, CTL_KNOB_R1).act == ACT_MACRO_LEARN);
    for (int c = 1; c < CTL_COUNT; c++) if (!is_col_knob(c)) CHECK(modifiers_get(MODL_MOD, (control_id_t)c).kind == ME_DEFAULT);
}

TEST(modifiers_shift_and_a_column_knob_play_macros_5_to_8) {
    ui_fresh();
    ui_app.rack.cfg.knob_mode = 1;                                   // Direct: no catch
    const macro_t vol = {MACRO_CFG, 0, CFGP_VOLUME};
    CHECK(synth_ui_macro_add(&ui_app.ui, 5, &vol));                  // macro 6: the volume
    ev_press(SHIFT);
    ev_knob(CTL_COL_KNOB_1, 0);
    const float vol0 = ui_app.rack.cfg.volume;
    ev_knob(CTL_COL_KNOB_1, INPUT_VALUE_MAX);
    CHECK(ui_app.rack.cfg.volume > vol0);
    ev_knob(CTL_COL_KNOB_2, 500);
    CHECK_STR(ui_app.popup.info.text, "Macro 7: no target");
    ev_release(SHIFT);
}

TEST(modifiers_mod_matches_shift) {
    ui_fresh();
    mod_key();
    ev_press(MOD);
    CHECK(ui_app.in.mod);
    ev_knob(CTL_COL_KNOB_2, 700);                                     // Mod + K3: macro 11, empty: the same popup as Shift
    CHECK_STR(ui_app.popup.info.title, "Mod+K3");
    CHECK_STR(ui_app.popup.info.text, "Macro 11: no target");
    ev_release(MOD);
    CHECK(!ui_app.in.mod);
    // a jump key saves with Mod as with Shift
    keymap_set(4 * KEY_COLS + 3, (key_fn_t){ACT_JUMP, 2});
    ui_app.ui.in_rack = false; ui_app.ui.page = 1; ui_app.ui.row = 1;
    ev_press(MOD); ev_tap(CTL_KEY(4, 3)); ev_release(MOD);
    CHECK(ui_app.ui.jump[2].valid);
}

TEST(modifiers_layer_action_overrides_the_table) {
    ui_fresh();
    mod_key();
    modifiers_set(MODL_MOD, CTL_ENC_A, (mod_entry_t){ME_ACTION, ACT_PAGE_MOVE, 1, {0, 0, 0}});
    ui_app.ui.in_rack = false; ui_app.ui.page = 0; ui_app.ui.row = 0;   // (the SEQ view: three pages)
    const int page0 = ui_app.ui.page, row0 = ui_app.ui.row;
    ev_press(MOD); ev_turn(CTL_ENC_A, 1); ev_release(MOD);
    CHECK_EQ(ui_app.ui.page, page0 + 1);
    CHECK_EQ(ui_app.ui.row, row0);
    ev_turn(CTL_ENC_A, 1);                                            // without a modifier: rows
    CHECK_EQ(ui_app.ui.row, row0 + 1);
    ev_press(SHIFT); ev_turn(CTL_ENC_A, 1); ev_release(SHIFT);        // Shift's starting entry: pages
    CHECK_EQ(ui_app.ui.page, page0 + 2);
}

TEST(modifiers_key_entry_overrides_its_layout_function) {
    ui_fresh();
    keymap_set(4 * KEY_COLS + 3, (key_fn_t){ACT_JUMP, 2});
    ev_press(SHIFT); ev_tap(CTL_KEY(4, 3)); ev_release(SHIFT);
    CHECK(ui_app.ui.jump[2].valid);                                    // Default: Shift + jump key saves
    modifiers_set(MODL_SHIFT, CTL_KEY(4, 3), (mod_entry_t){ME_ACTION, ACT_OCTAVE, 1, {0, 0, 0}});
    const int oct = ui_app.in.octave;
    ev_press(SHIFT); ev_tap(CTL_KEY(4, 3)); ev_release(SHIFT);
    CHECK_EQ(ui_app.in.octave, oct + 1);
}

TEST(modifiers_shift_and_mod_together_have_their_own_layer) {
    ui_fresh();
    mod_key();
    for (int c = 1; c < CTL_COUNT; c++) if (!is_col_knob(c)) CHECK(modifiers_get(MODL_BOTH, (control_id_t)c).kind == ME_DEFAULT);   // starts empty (but K1..K4)
    const control_id_t k = CTL_KEY(4, 3);
    modifiers_set(MODL_MOD, k, (mod_entry_t){ME_ACTION, ACT_OCTAVE, -1, {0, 0, 0}});
    modifiers_set(MODL_BOTH, k, (mod_entry_t){ME_ACTION, ACT_OCTAVE, 1, {0, 0, 0}});
    const int oct = ui_app.in.octave;
    ev_press(SHIFT); ev_press(MOD);
    ev_idle(1);
    CHECK_EQ(ui_app.ui.layer_held, MODL_BOTH);                         // the header's "SM"
    CHECK_STR(modifiers_layer_mark(ui_app.ui.layer_held), "SM");
    ev_tap(k);
    CHECK_EQ(ui_app.in.octave, oct + 1);                                // the Shift + Mod entry, not Mod's
    ev_release(SHIFT);
    ev_tap(k);                                                          // Mod alone again: Mod's entry
    CHECK_EQ(ui_app.in.octave, oct);
    ev_release(MOD);
    CHECK_STR(modifiers_layer_name(MODL_BOTH), "Sh+Mod");
}

TEST(modifiers_a_shift_mod_knob_entry_plays_and_learns_nothing) {
    ui_fresh();
    mod_key();
    ui_app.rack.cfg.knob_mode = 1;                                      // Direct: no catch
    ui_app.ui.page = 0; ui_app.ui.row = 1; ui_app.ui.mods_layer = MODL_SHIFT;
    modifiers_set(MODL_BOTH, CTL_COL_KNOB_1, (mod_entry_t){ME_PARAM, ACT_NONE, 0, {MACRO_CFG, 0, CFGP_VOLUME}});
    ev_press(SHIFT); ev_press(MOD);
    ev_knob(CTL_COL_KNOB_1, 0);
    const float vol0 = ui_app.rack.cfg.volume;
    ev_knob(CTL_COL_KNOB_1, INPUT_VALUE_MAX);
    CHECK(ui_app.rack.cfg.volume > vol0);                               // K2's Shift + Mod entry plays ...
    ev_release(MOD); ev_release(SHIFT);
    const mod_entry_t k2 = modifiers_get(MODL_SHIFT, CTL_COL_KNOB_1);
    CHECK(k2.kind == ME_ACTION && k2.act == ACT_MACRO && k2.arg == 5);  // ... and learns nothing into Shift's K2
}

TEST(modifiers_tab_layer_row_steps_through_the_three_layers) {
    ui_fresh();
    ui_app.ui.in_rack = true;
    ui_app.ui.menu_tab = tab_index_of(&ui_app.rack, TAB_MODS);
    ui_app.ui.row = 1;                                                  // Layer
    ui_app.ui.mods_layer = MODL_SHIFT;
    ev_turn(CTL_ENC_B, 1);
    CHECK_EQ(ui_app.ui.mods_layer, MODL_MOD);
    ev_turn(CTL_ENC_B, 1);
    CHECK_EQ(ui_app.ui.mods_layer, MODL_BOTH);
    ev_turn(CTL_ENC_B, 1);
    CHECK_EQ(ui_app.ui.mods_layer, MODL_SHIFT);
    ev_turn(CTL_ENC_B, -1);
    CHECK_EQ(ui_app.ui.mods_layer, MODL_BOTH);
}

// 2026-11-27: no learn chord. Shift + Mod + a column knob plays that layer's macro (13..16), it learns nothing.
TEST(modifiers_shift_mod_and_a_column_knob_play_macros_13_to_16_not_learn) {
    ui_fresh();
    mod_key();
    ui_app.ui.page = 0; ui_app.ui.row = 1; ui_app.ui.mods_layer = MODL_SHIFT;
    const mod_entry_t was = modifiers_get(MODL_SHIFT, CTL_COL_KNOB_2);
    ev_press(SHIFT); ev_press(MOD);
    ev_knob(CTL_COL_KNOB_2, 300);
    ev_release(MOD); ev_release(SHIFT);
    const mod_entry_t now = modifiers_get(MODL_SHIFT, CTL_COL_KNOB_2);
    CHECK(now.kind == was.kind && now.act == was.act && now.arg == was.arg);     // nothing learned
    const mod_entry_t both = modifiers_get(MODL_BOTH, CTL_COL_KNOB_2);
    CHECK(both.kind == ME_ACTION && both.act == ACT_MACRO && both.arg == 14);   // macro 15
}

TEST(modifiers_shift_r1_learns_macro_1) {
    ui_fresh();
    CHECK(synth_ui_open_node(&ui_app.ui, &ui_app.rack, 0, 0));          // the oscillator's node page, its second value
    ui_app.ui.row = 4 + 2;
    page_t pg;
    ui_node_page_now(&pg);
    ev_press(SHIFT); ev_knob(CTL_KNOB_R1, 400); ev_release(SHIFT);
    CHECK(ui_app.ui.macro[0].n == 2 && ui_app.ui.macro[0].d[1].t.kind == MACRO_MODULE && ui_app.ui.macro[0].d[1].t.prm == pg.params[1]);
}

TEST(modifiers_tab_selects_and_learn_button_assigns_on_push) {
    ui_fresh();
    CHECK(ui_app.ui.in_rack);                                           // (home: the map, in the menu)
    ui_app.ui.menu_tab = tab_index_of(&ui_app.rack, TAB_MODS);
    ui_app.ui.row = 0;
    ev_idle(1);
    CHECK(synth_ui_on_mods_tab(&ui_app.ui, &ui_app.rack));
    ev_tap(CTL_KEY(2, 1));
    CHECK_EQ(ui_app.ui.mods_ctl, CTL_KEY(2, 1));                       // a key press selects the key
    ev_knob(CTL_COL_KNOB_3, 100);
    CHECK_EQ(ui_app.ui.mods_ctl, CTL_COL_KNOB_3);                      // a K4 turn selects K4
    ui_app.ui.row = 7;                                                  // Learn
    ev_tap(CTL_JOY_SW);
    ev_idle(1);
    CHECK(synth_ui_at_home(&ui_app.ui, &ui_app.rack) && ui_app.ui.learn_wait);   // home: the map, a node page's value next
    CHECK(synth_ui_open_node(&ui_app.ui, &ui_app.rack, 0, 0));
    ui_app.ui.row = 4 + 2;
    page_t pg;
    ui_node_page_now(&pg);
    ev_tap(CTL_JOY_SW);
    const mod_entry_t e = modifiers_get(MODL_SHIFT, CTL_COL_KNOB_3);
    CHECK(!ui_app.ui.learn_wait && e.kind == ME_PARAM && e.m.prm == pg.params[1]);
    CHECK(!ui_app.ui.latched);
}

TEST(modifiers_learn_button_back_cancels) {
    ui_fresh();
    ui_app.ui.mods_ctl = CTL_COL_KNOB_3;
    ui_app.ui.learn_req = true;
    ev_idle(1);
    CHECK(ui_app.ui.learn_wait);
    ev_tap(CTL_BTN_2);
    CHECK(!ui_app.ui.learn_wait);
    const mod_entry_t k4 = modifiers_get(MODL_SHIFT, CTL_COL_KNOB_3);
    CHECK(k4.kind == ME_ACTION && k4.act == ACT_MACRO && k4.arg == 7);  // its starting entry kept
}

TEST(modifiers_func_list_keeps_the_settings) {
    ui_fresh();
    const mod_entry_t k1 = modifiers_get(MODL_SHIFT, CTL_COL_KNOB_0);
    const int i = modifiers_fn_index(CTL_COL_KNOB_0, k1);
    CHECK(i > 0);                                                       // Spk is in K1's list: stepping away and back finds it
    CHECK(same_entry(modifiers_fn_at(CTL_COL_KNOB_0, i), k1));
    for (int j = 0; j < modifiers_fn_count(CTL_ENC_A); j++)             // every entry of the list is found at its own index
        CHECK_EQ(modifiers_fn_index(CTL_ENC_A, modifiers_fn_at(CTL_ENC_A, j)), j);
    for (int j = 0; j < modifiers_fn_count(CTL_KEY(2, 2)); j++)
        CHECK_EQ(modifiers_fn_index(CTL_KEY(2, 2), modifiers_fn_at(CTL_KEY(2, 2), j)), j);
}

TEST(modifiers_ui_cfg_round_trip) {
    ui_fresh();
    modifiers_set(MODL_SHIFT, CTL_JOY_UP, (mod_entry_t){ME_DEFAULT, ACT_NONE, 0, {0, 0, 0}});            // a cleared starting entry
    modifiers_set(MODL_MOD, CTL_ENC_A, (mod_entry_t){ME_ACTION, ACT_PAGE_MOVE, 1, {0, 0, 0}});
    modifiers_set(MODL_MOD, CTL_KEY(3, 2), (mod_entry_t){ME_ACTION, ACT_NOTE, 7, {0, 0, 0}});
    modifiers_set(MODL_SHIFT, CTL_COL_KNOB_3, (mod_entry_t){ME_PARAM, ACT_NONE, 0, {MACRO_MODULE, ui_app.rack.slot[0].id, 1}});
    modifiers_set(MODL_MOD, CTL_COL_KNOB_0, (mod_entry_t){ME_PARAM, ACT_NONE, 0, {MACRO_FM, 2, DXV_EG_T3}});
    modifiers_set(MODL_BOTH, CTL_KEY(0, 1), (mod_entry_t){ME_ACTION, ACT_MENU, 0, {0, 0, 0}});
    mod_entry_t before[MODL_COUNT][CTL_COUNT];
    for (int l = 0; l < MODL_COUNT; l++) for (int c = 1; c < CTL_COUNT; c++) before[l][c] = modifiers_get(l, (control_id_t)c);
    static char txt[STORAGE_FILE_MAX];
    ui_settings_to_text(&ui_app.ui, &ui_app.rack, txt, sizeof txt);
    CHECK(strstr(txt, "shift joyu act default") != NULL);
    CHECK(strstr(txt, "mod k1 param fm 2 10") != NULL);
    CHECK(strstr(txt, "shiftmod f2 act ") != NULL);
    modifiers_init();
    CHECK(ui_settings_from_text(&ui_app.ui, &ui_app.rack, txt));
    int diff = 0;
    for (int l = 0; l < MODL_COUNT; l++) for (int c = 1; c < CTL_COUNT; c++) diff += !same_entry(before[l][c], modifiers_get(l, (control_id_t)c));
    CHECK_EQ(diff, 0);
}

TEST(modifiers_ui_cfg_first_format_still_loads) {
    ui_fresh();
    modifiers_set(MODL_SHIFT, CTL_COL_KNOB_2, (mod_entry_t){ME_ACTION, ACT_ROW_MOVE, 1, {0, 0, 0}});
    CHECK(ui_settings_from_text(&ui_app.ui, &ui_app.rack, "knob catch\nshift 1 none\nshift 2 cfg spk\n"));
    const mod_entry_t k1 = modifiers_get(MODL_SHIFT, CTL_COL_KNOB_0), k2 = modifiers_get(MODL_SHIFT, CTL_COL_KNOB_1);
    CHECK(k1.kind == ME_DEFAULT);
    CHECK(k2.kind == ME_PARAM && k2.m.kind == MACRO_CFG && k2.m.prm == CFGP_SPEAKER);
    CHECK(modifiers_get(MODL_SHIFT, CTL_COL_KNOB_2).kind == ME_ACTION);   // the other entries are kept
}

TEST(modifiers_saved_by_themselves_and_loaded_at_start) {
    ui_stub_ramcard(true);
    ui_fresh();
    modifiers_set(MODL_MOD, CTL_ENC_B, (mod_entry_t){ME_ACTION, ACT_OCTAVE, 1, {0, 0, 0}});
    ev_idle(400);                                                          // the stub clock runs 10 ms per step: past the 2 s autosave
    ui_fresh();                                                             // "power cycle" with the same card
    const mod_entry_t e = modifiers_get(MODL_MOD, CTL_ENC_B);
    CHECK(e.kind == ME_ACTION && e.act == ACT_OCTAVE);
}

TEST(modifiers_deleted_module_target_is_pruned) {
    ui_fresh();
    modifiers_set(MODL_MOD, CTL_KNOB_R1, (mod_entry_t){ME_PARAM, ACT_NONE, 0, {MACRO_MODULE, 200, 1}});   // no module 200
    synth_ui_rebuild_pages(&ui_app.ui, &ui_app.rack);
    CHECK(modifiers_get(MODL_MOD, CTL_KNOB_R1).kind == ME_DEFAULT);
}

// 2026-11-27: K1..K4 play the macros of the layer held: none 1..4 (the binding), Shift 5..8, Mod 9..12, Shift + Mod 13..16 (every board).
TEST(modifiers_the_column_knobs_play_the_layers_macros) {
    for (int proto = 0; proto < 2; proto++) {
        ui_board(proto == 1);
        ui_fresh();
        for (int l = 0; l < MODL_COUNT; l++)
            for (int k = 0; k < SYNTH_UI_COL_KNOBS; k++) {
                const mod_entry_t e = modifiers_get(l, (control_id_t)(CTL_COL_KNOB_0 + k));
                CHECK(e.kind == ME_ACTION && e.act == ACT_MACRO && e.arg == SYNTH_UI_MACRO_LAYER(l) + k);
            }
        // no modifier: K1 plays macro 1 (its first destination moves, once the knob has caught it on the way)
        const int slot = rack_find(&ui_app.rack, ui_app.ui.macro[0].d[0].t.id);
        CHECK(slot != RACK_NONE);
        const float before = ui_app.rack.slot[slot].v[ui_app.ui.macro[0].d[0].t.prm];
        for (int v = 0; v <= INPUT_VALUE_MAX; v += 64) ev_knob(CTL_COL_KNOB_0, v);
        ev_knob(CTL_COL_KNOB_0, INPUT_VALUE_MAX);
        CHECK(ui_app.rack.slot[slot].v[ui_app.ui.macro[0].d[0].t.prm] != before);
        // Shift + K1: macro 5, which has no destination: the knob says so, macro 1's parameter stays
        const float set = ui_app.rack.slot[slot].v[ui_app.ui.macro[0].d[0].t.prm];
        ev_press(SHIFT);
        ev_knob(CTL_COL_KNOB_0, 0);
        ev_release(SHIFT);
        CHECK_EQ(ui_app.rack.slot[slot].v[ui_app.ui.macro[0].d[0].t.prm], set);
    }
    ui_board(false);
}

TEST(modifiers_shift_note_latches_until_pressed_again) {
    ui_fresh();
    const control_id_t f1 = CTL_KEY(0, 0), note = CTL_KEY(4, 0), other = CTL_KEY(4, 1);   // F1 = Shift in the built-in layouts
    ev_press(f1); ev_press(note); ev_release(note); ev_release(f1);
    CHECK(ui_app.in.held[note] != 0);                                           // Shift + note: still sounding after both are released
    ev_press(other); ev_release(other);
    CHECK(ui_app.in.held[other] == 0);                                          // a plain note is not latched
    CHECK(ui_app.in.held[note] != 0);
    ev_press(note);
    CHECK(ui_app.in.held[note] == 0);                                           // the next press releases the latched note
    ev_release(note);
    CHECK(ui_app.in.held[note] == 0);
    ev_press(note);
    CHECK(ui_app.in.held[note] != 0);                                           // and the key plays normally again
    ev_release(note);
    CHECK(ui_app.in.held[note] == 0);
    ev_press(f1); ev_tap(note); ev_tap(other); ev_release(f1);                  // two latched notes
    CHECK(ui_app.in.held[note] != 0 && ui_app.in.held[other] != 0);
    const bool in_rack = ui_app.ui.in_rack;
    ev_press(SHIFT); ev_tap(CTL_BTN_2); ev_release(SHIFT);                      // Shift + Back: release all, and no Back on the screen
    CHECK(ui_app.in.held[note] == 0 && ui_app.in.held[other] == 0);
    CHECK_STR(ui_app.popup.info.text, "Released 2");
    CHECK(ui_app.ui.in_rack == in_rack);
    ev_tap(note);
    CHECK(ui_app.in.held[note] == 0);                                           // no latch left on the key
    mod_key();                                                                  // Mod + note: no latch (Shift only, the user)
    ev_press(MOD); ev_press(note); ev_release(note); ev_release(MOD);
    CHECK(ui_app.in.held[note] == 0);
}
