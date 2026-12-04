// The key layouts (core/keymap.h, 2026-11-27): the three built-in ones and User 1..4, each with its keys and its modifier layers
// (core/modifiers.h: the built-in layouts share one set, each User layout has its own), the functions Lay U1..U4 that go to one, and
// keys.cfg (the User layouts, their layers; a file of before is User 1's).
#include "ui_test.h"
#include "app/app_internal.h"

#define SHIFT CTL_BTN_3

static const key_fn_t kLay2 = {ACT_LAYOUT, 1};

static mod_entry_t act(uint8_t a, int8_t arg) { return (mod_entry_t){ME_ACTION, a, arg, {MACRO_NONE, 0, 0}}; }
static bool same_fn(key_fn_t a, key_fn_t b) { return a.act == b.act && a.arg == b.arg; }

TEST(layouts_are_three_built_in_then_four_user_ones) {
    ui_fresh();
    CHECK_EQ(KEYMAP_LAYOUTS, 7);
    CHECK_STR(keymap_layout_name(KEYMAP_USER), "User 1");
    CHECK_STR(keymap_layout_name(KEYMAP_USER + 3), "User 4");
    char t[16];
    keymap_fn_name(kLay2, t, sizeof t);
    CHECK_STR(t, "Lay U2");                                           // the four functions, in the keys' list ...
    keymap_fn_token(kLay2, t, sizeof t);
    CHECK_STR(t, "layout2");
    CHECK(keymap_fn_index(kLay2) > 0);
    bool in_mods = false;                                             // ... and in a key's modifier entries
    for (int i = 0; i < modifiers_fn_count(CTL_KEY(4, 7)); i++) {
        const mod_entry_t e = modifiers_fn_at(CTL_KEY(4, 7), i);
        in_mods |= e.kind == ME_ACTION && e.act == ACT_LAYOUT && e.arg == 3;
    }
    CHECK(in_mods);
}

TEST(each_user_layout_keeps_its_own_keys_and_layers) {
    ui_fresh();
    const int key = 4 * KEY_COLS + 7;
    keymap_select(KEYMAP_USER);                                       // User 1: a key and a Shift entry of its own
    keymap_set(key, (key_fn_t){ACT_METRONOME, 0});
    CHECK(modifiers_set(MODL_SHIFT, CTL_KEY(4, 6), act(ACT_TAP, 0)));
    keymap_select(KEYMAP_USER + 1);                                   // User 2: none of them
    CHECK(!same_fn(keymap_get(key), (key_fn_t){ACT_METRONOME, 0}));
    CHECK(modifiers_get(MODL_SHIFT, CTL_KEY(4, 6)).kind == ME_DEFAULT);
    CHECK(modifiers_set(MODL_MOD, CTL_KEY(4, 6), act(ACT_PLAY, 0)));
    keymap_select(0);                                                 // a built-in layout: the built-in layers (neither)
    CHECK(modifiers_get(MODL_SHIFT, CTL_KEY(4, 6)).kind == ME_DEFAULT && modifiers_get(MODL_MOD, CTL_KEY(4, 6)).kind == ME_DEFAULT);
    keymap_select(KEYMAP_USER);                                       // User 1 again: its own back
    CHECK(same_fn(keymap_get(key), (key_fn_t){ACT_METRONOME, 0}));
    CHECK(modifiers_get(MODL_SHIFT, CTL_KEY(4, 6)).act == ACT_TAP && modifiers_get(MODL_MOD, CTL_KEY(4, 6)).kind == ME_DEFAULT);
    keymap_select(KEYMAP_USER + 1);
    CHECK(modifiers_get(MODL_MOD, CTL_KEY(4, 6)).act == ACT_PLAY);
}

// The panel's buttons Play, B1, B2, B3 have a function in each layout (the user, 2026-12-04), as the keys; keys.cfg names them.
TEST(the_panels_buttons_take_a_function_in_a_layout) {
    ui_fresh();
    static const uint8_t was[KEY_BUTTONS] = {ACT_PLAY, ACT_MENU, ACT_BACK, ACT_SHIFT};
    for (int l = 0; l < KEYMAP_USER; l++) { keymap_select(l); for (int i = 0; i < KEY_BUTTONS; i++) CHECK_EQ(keymap_get(KEYMAP_BTN + i).act, was[i]); }
    CHECK_EQ(keymap_key_of(CTL_BTN_1), KEYMAP_BTN + 1);
    CHECK_EQ(keymap_ctl_of(KEYMAP_BTN), CTL_PLAY);
    CHECK_EQ(keymap_key_of(CTL_ENC_A), -1);
    synth_ui_go(&ui_app.ui, &ui_app.rack, SYNTH_GO_KEYS);               // the KEYS tab: a push on the button selects it, Func gives it one
    ev_tap(CTL_BTN_2);
    CHECK_EQ(ui_app.ui.key_cur, KEYMAP_BTN + 2);
    CHECK(synth_ui_on_keys_tab(&ui_app.ui, &ui_app.rack));
    ev_tap(CTL_PLAY);
    CHECK_EQ(ui_app.ui.key_cur, KEYMAP_BTN);
    CHECK(!ui_app.seq.running);
    ui_app.ui.row = 3;
    ev_turn(CTL_ENC_B, 1);                                              // Play -> the next one: Oct -
    CHECK_EQ(keymap_get(KEYMAP_BTN).act, ACT_OCTAVE);
    CHECK_EQ(keymap_layout(), KEYMAP_USER);                             // (a built-in layout: copied)
    keymap_set(KEYMAP_BTN + 1, (key_fn_t){ACT_NOTE, 7});
    static char txt[STORAGE_FILE_MAX];
    keymap_to_text(txt, sizeof txt);
    CHECK(strstr(txt, "key play oct-\n") != NULL && strstr(txt, "key b1 note 7\n") != NULL && strstr(txt, "key b2") == NULL);
    keymap_init();
    CHECK(keymap_from_text(txt));
    CHECK(keymap_get(KEYMAP_BTN).act == ACT_OCTAVE && keymap_get(KEYMAP_BTN + 1).arg == 7 && keymap_get(KEYMAP_BTN + 3).act == ACT_SHIFT);
    ev_tap(CTL_BTN_2); ev_tap(CTL_BTN_2);                               // Back twice leaves the tab (the first selected it)
    ev_tap(CTL_BTN_2); ev_tap(CTL_BTN_2);
    CHECK(synth_ui_at_home(&ui_app.ui, &ui_app.rack));
    const int oct = ui_app.in.octave;
    ev_tap(CTL_PLAY);                                                   // and the buttons do it
    CHECK_EQ(ui_app.in.octave, oct - 1);
    CHECK(!ui_app.seq.running);
    ev_press(CTL_BTN_1);
    CHECK(ui_app.in.held[CTL_BTN_1] != 0);
    ev_release(CTL_BTN_1);
    CHECK_EQ(ui_app.in.held[CTL_BTN_1], 0);
    app_set_section(&ui_app, true);                                     // the Pads section's layout: as before
    CHECK_EQ(keymap_get(KEYMAP_BTN).act, ACT_PLAY);
    app_set_section(&ui_app, false);
}

TEST(a_layout_function_goes_to_its_user_layout_from_a_key_and_a_modifier) {
    ui_fresh();
    keymap_set(4 * KEY_COLS + 7, kLay2);                              // (a built-in layout edited: into User 1)
    CHECK_EQ(keymap_layout(), KEYMAP_USER);
    ev_tap(CTL_KEY(4, 7));                                            // the key: User 2
    CHECK_EQ(keymap_layout(), KEYMAP_USER + 1);
    CHECK_STR(ui_app.popup.info.title, "LAYOUT");
    CHECK_STR(ui_app.popup.info.text, "User 2");
    CHECK(modifiers_set(MODL_SHIFT, CTL_KEY(4, 6), act(ACT_LAYOUT, 0)));   // in User 2, Shift + a key: back to User 1
    ev_press(SHIFT); ev_tap(CTL_KEY(4, 6)); ev_release(SHIFT);
    CHECK_EQ(keymap_layout(), KEYMAP_USER);
    CHECK(same_fn(keymap_get(4 * KEY_COLS + 7), kLay2));              // User 1's key is still there
}

TEST(editing_a_built_in_layout_copies_it_with_its_layers_into_the_user_layout_chosen_last) {
    ui_fresh();
    keymap_select(KEYMAP_USER + 2);                                   // User 3 chosen last
    keymap_select(1);                                                 // then a built-in one, with a built-in layer entry
    CHECK(modifiers_set(MODL_SHIFT, CTL_KEY(4, 5), act(ACT_PLAY, 0)));
    const key_fn_t seven = keymap_get(4 * KEY_COLS + 1);
    ui_app.ui.in_rack = true;
    ui_app.ui.menu_tab = tab_index_of(&ui_app.rack, TAB_KEYS);
    ui_app.ui.key_cur = 4 * KEY_COLS + 0;
    ui_app.ui.row = 3;                                                // Func
    ev_turn(CTL_ENC_B, 1);
    CHECK_EQ(keymap_layout(), KEYMAP_USER + 2);                       // into User 3
    CHECK(popup_info_showing(&ui_app.popup) && !strcmp(ui_app.popup.info.text, "Copied to User 3"));   // (a popup says where)
    CHECK(same_fn(keymap_get(4 * KEY_COLS + 1), seven));              // the built-in layout's other keys ...
    CHECK(modifiers_get(MODL_SHIFT, CTL_KEY(4, 5)).act == ACT_PLAY);  // ... and its layers came along
}

TEST(keys_cfg_holds_every_user_layout_and_its_layers) {
    ui_fresh();
    keymap_select(KEYMAP_USER + 3);                                   // User 4: a key, a layer entry
    keymap_set(2 * KEY_COLS + 2, (key_fn_t){ACT_TAP, 0});
    CHECK(modifiers_set(MODL_BOTH, CTL_KEY(3, 3), act(ACT_METRONOME, 0)));
    keymap_select(KEYMAP_USER + 1);
    static char txt[STORAGE_FILE_MAX];
    const int n = keymap_to_text(txt, sizeof txt);
    CHECK(n > 0 && n < STORAGE_FILE_MAX - 1);
    CHECK(strstr(txt, "layout user2\n") != NULL);
    CHECK(strstr(txt, "user 4 keys8x4\nkey 2.2 tap\nshiftmod c4 act click\n") != NULL);   // only what differs from its nearest built-in layout
    keymap_init();
    modifiers_init();
    CHECK(keymap_from_text(txt));
    CHECK_EQ(keymap_layout(), KEYMAP_USER + 1);
    keymap_select(KEYMAP_USER + 3);
    CHECK(same_fn(keymap_get(2 * KEY_COLS + 2), (key_fn_t){ACT_TAP, 0}));
    CHECK(modifiers_get(MODL_BOTH, CTL_KEY(3, 3)).act == ACT_METRONOME);
    static char ui[STORAGE_FILE_MAX];                                 // ui.cfg keeps the built-in layouts' layers only
    ui_settings_to_text(&ui_app.ui, &ui_app.rack, ui, sizeof ui);
    CHECK(strstr(ui, "shiftmod c4") == NULL);
}

TEST(an_old_keys_cfg_is_user_1_and_its_layers_come_from_ui_cfg) {
    ui_fresh();
    CHECK(keymap_from_text("layout user\nkey 4.7 click\n"));         // a file of before 2026-11-27
    CHECK_EQ(keymap_layout(), KEYMAP_USER);
    CHECK(same_fn(keymap_get(4 * KEY_COLS + 7), (key_fn_t){ACT_METRONOME, 0}));
    CHECK(ui_settings_from_text(&ui_app.ui, &ui_app.rack, "knob catch\nmodifiers\nshift a2 act tap\n"));
    CHECK(modifiers_get(MODL_SHIFT, CTL_KEY(1, 1)).act == ACT_TAP);  // its layers: those ui.cfg had
    keymap_select(KEYMAP_USER + 2);
    CHECK(modifiers_get(MODL_SHIFT, CTL_KEY(1, 1)).act == ACT_TAP);  // (every User layout's)
    keymap_select(0);
    CHECK(modifiers_get(MODL_SHIFT, CTL_KEY(1, 1)).act == ACT_TAP);  // and the built-in ones'
    CHECK(keymap_dirty());                                            // keys.cfg is written again in the new form
}

TEST(a_layer_set_has_room_for_sixty_four_entries) {
    ui_fresh();
    keymap_select(KEYMAP_USER);
    int ok = 0;
    for (int l = 0; l < MODL_COUNT; l++)
        for (int k = 0; k < KEY_COUNT; k++) ok += modifiers_set(l, (control_id_t)(CTL_KEY_FIRST + k), act(ACT_TAP, 0));
    CHECK(ok >= MODS_DIFFS - 20 && ok <= MODS_DIFFS);                // (some defaults already differ)
    keymap_select(0);
    keymap_select(KEYMAP_USER);                                       // all of them back
    int back = 0;
    for (int l = 0; l < MODL_COUNT; l++)
        for (int k = 0; k < KEY_COUNT; k++) back += modifiers_get(l, (control_id_t)(CTL_KEY_FIRST + k)).act == ACT_TAP;
    CHECK_EQ(back, ok);
}

// keys.cfg is written only for what it holds: a fresh start or an edit of the built-in layouts' layers (ui.cfg's) leaves it alone (a card
// that shows up late must load it, not get the defaults written over it: app_card.c).
TEST(keys_cfg_is_dirty_only_for_the_user_layouts) {
    ui_fresh();
    CHECK(!keymap_dirty());
    CHECK(modifiers_set(MODL_SHIFT, CTL_KEY(4, 5), act(ACT_PLAY, 0)));    // a built-in layout's layers: ui.cfg
    CHECK(!keymap_dirty());
    keymap_select(KEYMAP_USER + 1);
    CHECK(keymap_dirty());
    keymap_save();
    CHECK(modifiers_set(MODL_SHIFT, CTL_KEY(4, 5), act(ACT_TAP, 0)));     // a User layout's layers: keys.cfg
    CHECK(keymap_dirty());
}
