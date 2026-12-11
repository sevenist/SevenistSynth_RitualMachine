// The key layouts (core/keymap.h, ADR-055): two built in, User 1..4 on the card, each 4 pages with their keys and their Shift / Mod layers
// (core/modifiers.h); the page keys; editing a Default layout; the files. And the keyboard (core/keyboard.h): the scale, its root, the
// orientation, on the block of "Keys" keys.
#include "ui_test.h"
#include "app/app_internal.h"
#include "core/keyboard.h"
#include "core/led_roles.h"

#define SHIFT CTL_BTN_3
#define U1    KEYMAP_DEFAULTS
#define K(r, c) ((r) * KEY_COLS + (c))

extern int ui_stub_key_cols;                                          // tools/host/ui_stubs.c: the key columns of the board (4: one page)

static mod_entry_t act(uint8_t a, int8_t arg) { return (mod_entry_t){ME_ACTION, a, arg, {MACRO_NONE, 0, 0}}; }
static bool is_fn(int key, uint8_t a, int arg) { const key_fn_t f = keymap_fn(key); return f.act == a && f.arg == arg; }

// A board with 4 columns of keys (HWV2): one page at a time.
static void one_page(void) { ui_stub_ramcard(true); ui_stub_key_cols = 4; ui_fresh(); }

TEST(layouts_are_two_defaults_then_four_user_ones_with_four_pages) {
    one_page();
    CHECK_EQ(KEYMAP_LAYOUTS, 6);
    CHECK_STR(keymap_layout_name(0), "Default 1");
    CHECK_STR(keymap_layout_name(U1 + 3), "User 4");
    CHECK_EQ(keymap_layout(), 0);
    CHECK_EQ(keymap_page(), 0);
    char t[16];
    keymap_fn_name((key_fn_t){ACT_KEY_PAGE, 1}, t, sizeof t);
    CHECK_STR(t, "KPg 2");
    keymap_fn_token((key_fn_t){ACT_KEYS, 1}, t, sizeof t);
    CHECK_STR(t, "keys+1");
    bool in_mods = false;                                             // in a key's modifier entries too
    for (int i = 0; i < modifiers_fn_count(CTL_KEY(4, 3)); i++) {
        const mod_entry_t e = modifiers_fn_at(CTL_KEY(4, 3), i);
        in_mods |= e.kind == ME_ACTION && e.act == ACT_KEY_PAGE && e.arg == 3;
    }
    CHECK(in_mods);
    for (int i = 0; i < keymap_fn_count(); i++) {                     // every function reads back from its word
        key_fn_t f = keymap_fn_at(i), g;
        keymap_fn_token(f, t, sizeof t);
        CHECK(keymap_fn_parse(t, &g) && g.act == f.act && g.arg == f.arg);
    }
    ui_stub_key_cols = KEY_COLS;
}

// Default 1's pages 1 and 2 are the user's User 1 and 2, as their card had them on 2026-12-04.
TEST(default_1_is_the_users_own_layout_and_f4_cycles_its_two_pages) {
    one_page();
    CHECK(is_fn(0, ACT_SHIFT, 0) && is_fn(1, ACT_MOD, 0) && is_fn(2, ACT_BACK, 0) && is_fn(3, ACT_KEY_PAGE, 1));
    for (int r = 1; r < KEY_ROWS; r++) for (int c = 0; c < 4; c++) CHECK_EQ(keymap_get(K(r, c)).arg, (KEY_ROWS - 1 - r) * 4 + c);   // 16 notes
    CHECK(is_fn(KEYMAP_BTN, ACT_PLAY, 0) && is_fn(KEYMAP_BTN + 1, ACT_MENU, 0) && is_fn(KEYMAP_BTN + 2, ACT_BACK, 0) && is_fn(KEYMAP_BTN + 3, ACT_SHIFT, 0));
    ev_tap(CTL_KEY(0, 3));
    CHECK_EQ(keymap_page(), 1);
    CHECK_STR(ui_app.popup.info.text, "Page 2");
    CHECK(is_fn(3, ACT_KEY_PAGE, 0));
    CHECK(is_fn(K(1, 0), ACT_ZOOM, 1) && is_fn(K(1, 1), ACT_ZOOM, -1) && is_fn(K(1, 2), ACT_OCTAVE, -1) && is_fn(K(1, 3), ACT_OCTAVE, 1));
    for (int c = 0; c < 4; c++) CHECK(is_fn(K(2, c), ACT_NONE, 0) && is_fn(K(3, c), ACT_JUMP, c) && is_fn(K(4, c), c ? ACT_NONE : ACT_NOTE, c ? 0 : 12));
    for (int c = 0; c < 4; c++) CHECK(modifiers_get(MODL_MOD, CTL_KEY(3, c)).act == ACT_JUMP && modifiers_get(MODL_MOD, CTL_KEY(3, c)).arg == 4 + c);
    ev_tap(CTL_KEY(0, 3));                                            // and back: the layers with it
    CHECK_EQ(keymap_page(), 0);
    CHECK(modifiers_get(MODL_MOD, CTL_KEY(3, 0)).kind == ME_DEFAULT);
    ev_press(CTL_KEY(0, 0)); ev_tap(CTL_KEY(0, 3)); ev_release(CTL_KEY(0, 0));     // Shift + F4: page 3, Mod + F4: page 4 (from page 1)
    CHECK_EQ(keymap_page(), 2);
    CHECK_EQ(keymap_get(K(4, 0)).arg, 12);                            // the keyboard an octave up
    ev_tap(CTL_KEY(0, 3));
    ev_press(CTL_KEY(0, 1)); ev_tap(CTL_KEY(0, 3)); ev_release(CTL_KEY(0, 1));
    CHECK_EQ(keymap_page(), 3);
    CHECK(is_fn(K(1, 1), ACT_NAV, NAV_UP));
    CHECK(!keymap_dirty());                                           // (a page is not a setting: nothing to write)
    ui_stub_key_cols = KEY_COLS;
}

TEST(default_2_is_the_keyboard_on_every_page) {
    one_page();
    CHECK(keymap_select(1));
    static const int first[KEYMAP_PAGES] = {0, 12, 24, -12};
    for (int p = 0; p < KEYMAP_PAGES; p++) {
        CHECK_EQ(keymap_page(), p);
        CHECK_EQ(keymap_get(K(4, 0)).act, ACT_NOTE);
        CHECK_EQ(keymap_get(K(4, 0)).arg, first[p]);
        ev_tap(CTL_KEY(0, 3));
    }
    CHECK_EQ(keymap_page(), 0);                                       // (KPg +: round)
    ui_stub_key_cols = KEY_COLS;
}

TEST(a_board_with_eight_columns_shows_two_pages) {
    ui_stub_key_cols = KEY_COLS;
    ui_fresh();
    CHECK(keymap_two_pages() && keymap_shows(0) && keymap_shows(1) && !keymap_shows(2));
    CHECK(is_fn(K(4, 0), ACT_KEYS, 0) && is_fn(K(3, 4), ACT_JUMP, 0));
    CHECK_EQ(modifiers_get(MODL_MOD, CTL_KEY(3, 5)).arg, 5);          // page 2's layer on the right half
    CHECK(modifiers_get(MODL_MOD, CTL_KEY(3, 1)).kind == ME_DEFAULT);
    keymap_go_page(3);                                                // page 4: the pair 3 + 4
    CHECK(keymap_page() == 2 && keymap_shows(3));
    CHECK(is_fn(K(4, 0), ACT_KEYS, 1) && is_fn(K(1, 5), ACT_NAV, NAV_UP));
    CHECK(keymap_set(K(2, 6), (key_fn_t){ACT_TAP, 0}));               // an edit on the right half is page 4's
    CHECK(modifiers_set(MODL_SHIFT, CTL_KEY(2, 6), act(ACT_PLAY, 0)));
    static char txt[STORAGE_FILE_MAX];
    CHECK(keymap_layout_to_text(txt, sizeof txt) > 0);
    const char *p4 = strstr(txt, "page 4\n");
    CHECK(p4 && strstr(p4, "key 2.2 tap\n") && strstr(p4, "shift b3 act play\n"));
    keymap_go_page(KEYMAP_PAGES);                                     // the next pair
    CHECK_EQ(keymap_page(), 0);
    ui_stub_key_cols = KEY_COLS;
}

TEST(editing_a_default_layout_makes_it_the_first_free_user_one) {
    one_page();
    synth_ui_go(&ui_app.ui, &ui_app.rack, SYNTH_GO_KEYS);
    ui_app.ui.key_cur = K(4, 0);
    ui_app.ui.row = 4;                                                // Func
    ev_turn(CTL_ENC_B, 1);
    CHECK_EQ(keymap_layout(), U1);
    CHECK(popup_info_showing(&ui_app.popup) && !strcmp(ui_app.popup.info.text, "Copied to User 1"));
    CHECK(is_fn(K(4, 1), ACT_KEYS, 0) && is_fn(3, ACT_KEY_PAGE, 1));  // the other keys came along
    CHECK(modifiers_get(MODL_SHIFT, CTL_KEY(0, 3)).arg == 2);         // ... and the layers
    CHECK(keymap_select(0));                                          // Default 1 is as it was; User 1 went to the card
    CHECK(is_fn(K(4, 0), ACT_KEYS, 0));
    CHECK(modifiers_set(MODL_SHIFT, CTL_KEY(4, 1), act(ACT_TAP, 0))); // a layer's edit too: the next free one
    CHECK_EQ(keymap_layout(), U1 + 1);
    CHECK(keymap_save() && keymap_select(U1));
    CHECK(!is_fn(K(4, 0), ACT_KEYS, 0) && modifiers_get(MODL_SHIFT, CTL_KEY(4, 1)).kind == ME_DEFAULT);
    for (int u = 2; u < 4; u++) { CHECK(keymap_select(0) && keymap_set(K(4, 2), (key_fn_t){ACT_TAP, 0})); CHECK_EQ(keymap_layout(), U1 + u); }
    CHECK(keymap_select(0));
    char note[28];
    keymap_notice(note, sizeof note);
    CHECK(!keymap_set(K(4, 2), (key_fn_t){ACT_TAP, 0}));              // the four are used: refused, said so
    CHECK(keymap_notice(note, sizeof note) && !strcmp(note, "User 1-4 are all used"));
    CHECK(is_fn(K(4, 2), ACT_KEYS, 0));
    CHECK(keymap_select(U1 + 1));                                     // Erase (asked): its file goes, Default 1
    synth_ui_go(&ui_app.ui, &ui_app.rack, SYNTH_GO_KEYS);
    ui_app.ui.row = 5;
    ev_tap(CTL_JOY_SW);
    CHECK(popup_modal(&ui_app.popup));
    ev_turn(CTL_ENC_B, -1);
    ev_tap(CTL_JOY_SW);
    char buf[16];
    CHECK_EQ(keymap_layout(), 0);
    CHECK(storage_read("system/config/layout2.cfg", buf, sizeof buf) < 0 && storage_read("system/config/layout1.cfg", buf, sizeof buf) > 0);
    CHECK(keymap_set(K(4, 2), (key_fn_t){ACT_TAP, 0}));
    CHECK_EQ(keymap_layout(), U1 + 1);                                // (free again)
    ui_stub_key_cols = KEY_COLS;
}

TEST(a_layout_and_its_layers_come_back_after_a_restart) {
    one_page();
    keymap_go_page(2);
    CHECK(keymap_set(K(2, 2), (key_fn_t){ACT_TAP, 0}));               // User 1, page 3: a key, a button, a layer entry
    CHECK(keymap_set(KEYMAP_BTN + 1, (key_fn_t){ACT_NOTE, 7}));
    CHECK(modifiers_set(MODL_BOTH, CTL_KEY(3, 3), act(ACT_METRONOME, 0)));
    ev_idle(600);                                                     // written by itself
    ui_fresh();
    CHECK_EQ(keymap_layout(), U1);
    CHECK_EQ(keymap_page(), 0);                                       // (a layout starts on its page 1)
    CHECK(is_fn(K(2, 2), ACT_KEYS, 0) && is_fn(KEYMAP_BTN + 1, ACT_MENU, 0));
    keymap_go_page(2);
    CHECK(is_fn(K(2, 2), ACT_TAP, 0) && is_fn(KEYMAP_BTN + 1, ACT_NOTE, 7) && modifiers_get(MODL_BOTH, CTL_KEY(3, 3)).act == ACT_METRONOME);
    CHECK(!keymap_dirty());
    CHECK(storage_write(KEYMAP_FILE, "layout user2\nuser 2 keys8x4\nkey 1.0 tap\n", 40));   // a file of before the pages: Default 1
    ui_fresh();
    CHECK_EQ(keymap_layout(), 0);
    ui_stub_key_cols = KEY_COLS;
}

// A layout made before the card showed up goes to a free place, not over one of the card's.
TEST(a_layout_made_without_the_card_does_not_replace_one_that_is_there) {
    extern uint32_t ui_stub_sd_gen;
    one_page();
    CHECK(keymap_set(K(1, 0), (key_fn_t){ACT_TAP, 0}) && keymap_save());
    static char one[STORAGE_FILE_MAX], buf[STORAGE_FILE_MAX];
    const int n = storage_read("system/config/layout1.cfg", one, sizeof one);
    ui_stub_ramcard(false);
    ui_fresh();
    CHECK(keymap_set(K(1, 0), (key_fn_t){ACT_METRONOME, 0}));
    CHECK_EQ(keymap_layout(), U1);
    CHECK(!keymap_select(1));                                         // (it could not be kept: not left)
    ui_stub_ramcard(true);
    CHECK(storage_write("system/config/layout1.cfg", one, n));
    ui_stub_sd_gen = 1;
    ev_idle(2);
    CHECK_EQ(keymap_layout(), U1 + 1);
    CHECK(storage_read("system/config/layout1.cfg", buf, sizeof buf) == n && !strcmp(one, buf));
    CHECK(storage_read("system/config/layout2.cfg", buf, sizeof buf) > 0 && strstr(buf, "key 1.0 click\n"));
    ui_stub_sd_gen = 0;
    ui_stub_key_cols = KEY_COLS;
}

TEST(a_layouts_layers_have_room_for_a_hundred_and_twenty_eight_entries) {
    one_page();
    int ok = 0;
    for (int p = 0; p < KEYMAP_PAGES; p++) {
        keymap_go_page(p);
        for (int l = 0; l < MODL_COUNT; l++)
            for (int k = 0; k < KEY_COUNT; k++) if (k % KEY_COLS < 4) ok += modifiers_set(l, (control_id_t)(CTL_KEY_FIRST + k), act(ACT_TAP, 0));
    }
    CHECK(ok >= MODS_DIFFS - 12 && ok <= MODS_DIFFS);                // (some entries were there)
    CHECK(!modifiers_set(MODL_SHIFT, CTL_KNOB_R1, act(ACT_MACRO, 3)));
    static char txt[STORAGE_FILE_MAX];
    CHECK(keymap_layout_to_text(txt, sizeof txt) > 0);                // ... and they fit the file
    modifiers_reset();                                                // the page shown
    CHECK(modifiers_get(MODL_SHIFT, CTL_KEY(1, 0)).kind == ME_DEFAULT);
    keymap_go_page(0);
    CHECK(modifiers_get(MODL_SHIFT, CTL_KEY(1, 0)).act == ACT_TAP);
    ui_stub_key_cols = KEY_COLS;
}

// The panel's buttons Play, B1, B2, B3 have a function in each page (the user, 2026-12-04), as the keys.
TEST(the_panels_buttons_take_a_function_in_a_layout) {
    one_page();
    CHECK_EQ(keymap_key_of(CTL_BTN_1), KEYMAP_BTN + 1);
    CHECK_EQ(keymap_ctl_of(KEYMAP_BTN), CTL_PLAY);
    CHECK_EQ(keymap_key_of(CTL_ENC_A), -1);
    synth_ui_go(&ui_app.ui, &ui_app.rack, SYNTH_GO_KEYS);             // the KEYS tab: a push on the button selects it, Func gives it one
    ev_tap(CTL_BTN_2);
    CHECK_EQ(ui_app.ui.key_cur, KEYMAP_BTN + 2);
    CHECK(synth_ui_on_keys_tab(&ui_app.ui, &ui_app.rack));
    ev_tap(CTL_PLAY);
    CHECK_EQ(ui_app.ui.key_cur, KEYMAP_BTN);
    CHECK(!ui_app.seq.running);
    ui_app.ui.row = 4;
    ev_turn(CTL_ENC_B, 1);                                            // Play -> the next one: Oct -
    CHECK_EQ(keymap_fn(KEYMAP_BTN).act, ACT_OCTAVE);
    keymap_set(KEYMAP_BTN + 1, (key_fn_t){ACT_NOTE, 7});
    ev_tap(CTL_BTN_2); ev_tap(CTL_BTN_2);                             // Back twice leaves the tab (the first selected it)
    ev_tap(CTL_BTN_2); ev_tap(CTL_BTN_2);
    CHECK(synth_ui_at_home(&ui_app.ui, &ui_app.rack));
    const int oct = ui_app.in.octave;
    ev_tap(CTL_PLAY);                                                 // and the buttons do it
    CHECK_EQ(ui_app.in.octave, oct - 1);
    CHECK(!ui_app.seq.running);
    ev_press(CTL_BTN_1);
    CHECK(ui_app.in.held[CTL_BTN_1] != 0);
    ev_release(CTL_BTN_1);
    CHECK_EQ(ui_app.in.held[CTL_BTN_1], 0);
    app_set_section(&ui_app, true);                                   // the Pads section's layout: as before
    CHECK_EQ(keymap_get(KEYMAP_BTN).act, ACT_PLAY);
    app_set_section(&ui_app, false);
    ui_stub_key_cols = KEY_COLS;
}

/* ---------------- the keyboard: the scale and the orientation ---------------- */

TEST(the_keyboard_goes_where_the_orientation_says) {
    one_page();
    CHECK(keymap_get(K(4, 0)).arg == 0 && keymap_get(K(4, 3)).arg == 3 && keymap_get(K(3, 0)).arg == 4 && keymap_get(K(1, 3)).arg == 15);   // Straight
    keyboard_set((scl_keys_t){0, 0, 0, SCL_TOP});
    CHECK(keymap_get(K(1, 0)).arg == 0 && keymap_get(K(1, 3)).arg == 3 && keymap_get(K(2, 0)).arg == 4 && keymap_get(K(4, 3)).arg == 15);
    keyboard_set((scl_keys_t){0, 0, 0, SCL_VERTICAL});
    CHECK(keymap_get(K(4, 0)).arg == 0 && keymap_get(K(1, 0)).arg == 3 && keymap_get(K(4, 1)).arg == 4 && keymap_get(K(1, 3)).arg == 15);
    keymap_set(K(1, 0), (key_fn_t){ACT_TAP, 0});                      // a key taken out of the block leaves its place empty
    CHECK(keymap_get(K(4, 0)).arg == 0 && keymap_get(K(4, 1)).arg == 4);
    keyboard_set((scl_keys_t){0, 0, 0, 0});
    ui_stub_key_cols = KEY_COLS;                                             // two pages side by side with the same keys: one keyboard, 8 a row
    ui_fresh();
    for (int r = 1; r < KEY_ROWS; r++) for (int c = 4; c < 8; c++) CHECK(keymap_set(K(r, c), (key_fn_t){ACT_KEYS, 0}));
    CHECK(keymap_get(K(4, 7)).arg == 7 && keymap_get(K(3, 0)).arg == 8 && keymap_get(K(1, 7)).arg == 31);
    ui_stub_key_cols = KEY_COLS;
}

TEST(the_keyboard_plays_a_scale_in_key_or_chromatic) {
    one_page();
    synth_ui_go(&ui_app.ui, &ui_app.rack, SYNTH_GO_KEYBOARD);         // the tab: Scale, Root, Mode, Orient
    ev_turn(CTL_ENC_B, 2);
    CHECK_EQ(keyboard()->scale, 2);
    app_draw_frame(&ui_app);
    ui_app.ui.row = 2;
    ev_turn(CTL_ENC_B, -3);                                           // C -> A
    CHECK_EQ(keyboard()->root, 9);
    static const int minor[8] = {9, 11, 12, 14, 16, 17, 19, 21};      // A B C D E F G A
    for (int i = 0; i < 8; i++) CHECK_EQ(keymap_get(K(4 - i / 4, i % 4)).arg, minor[i]);
    ev_press(CTL_KEY(4, 2));
    CHECK_EQ(ui_app.in.held[CTL_KEY(4, 2)] - 1, KEYBOARD_BASE_NOTE + 12);
    ev_release(CTL_KEY(4, 2));
    CHECK_EQ(led_role_of(keymap_get(K(4, 0))), LR_ROOT);              // the LEDs: the root, the others
    CHECK_EQ(led_role_of(keymap_get(K(4, 1))), LR_NOTE);
    ui_app.ui.row = 3;
    ev_turn(CTL_ENC_B, 1);                                            // Chromatic: every semitone from C, the scale on the LEDs
    CHECK_EQ(keymap_get(K(4, 1)).arg, 1);
    CHECK_EQ(led_role_of(keymap_get(K(4, 1))), LR_OFFKEY);            // C#
    CHECK_EQ(led_role_of(keymap_get(K(4, 0))), LR_NOTE);              // C, in A minor
    CHECK_EQ(led_role_of(keymap_get(K(2, 1))), LR_ROOT);              // A
    app_draw_frame(&ui_app);
    ev_idle(600);                                                     // the machine's: ui.cfg
    keyboard_set((scl_keys_t){0, 0, 0, 0});
    ui_fresh();
    CHECK(keyboard()->scale == 2 && keyboard()->root == 9 && keyboard()->chromatic == 1);
    for (int s = 0; s < SCL_SCALES; s++) {                             // every scale: its notes are in it, rising, the root first
        keyboard_set((scl_keys_t){(unsigned char)s, 4, 0, 0});
        for (int i = 0; i < 16; i++) CHECK(scl_in_key(keyboard(), scl_semis(keyboard(), i)) && (i == 0 || scl_semis(keyboard(), i) > scl_semis(keyboard(), i - 1)));
        CHECK(scl_is_root(keyboard(), scl_semis(keyboard(), 0)));
    }
    keyboard_set((scl_keys_t){0, 0, 0, 0});
    ui_stub_key_cols = KEY_COLS;
}

// The top left key held at the start: back to Default 1.
static bool reset_after(int hold_ms, int wait_ms) {
    ui_fresh();
    keymap_select(1);
    for (const uint32_t t0 = audio_millis(); (int)(audio_millis() - t0) < wait_ms;) ev_idle(1);
    ev_press(KEYMAP_RESET_KEY);
    for (const uint32_t t0 = audio_millis(); (int)(audio_millis() - t0) < hold_ms;) ev_idle(1);
    ev_release(KEYMAP_RESET_KEY);
    ev_idle(60);
    return keymap_layout() == 0;
}

TEST(the_top_left_key_held_at_the_start_goes_back_to_default_1) {
    CHECK(reset_after(KEYMAP_RESET_HOLD_MS + 200, 0));
    CHECK(!reset_after(KEYMAP_RESET_HOLD_MS / 2, 0));                    // let go too soon
    CHECK(!reset_after(KEYMAP_RESET_HOLD_MS + 200, KEYMAP_RESET_WINDOW_MS + 200));   // pressed too late
}
