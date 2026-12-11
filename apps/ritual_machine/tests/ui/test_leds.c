// Key LED colours by role (core/led_roles.h, key_leds.c) and the LEDS tab (scr_leds.c). The stubs record the colour of every LED.
#include "ui_test.h"
#include "core/led_roles.h"
#include "core/curves.h"
#include "core/patch.h"
#include <stdlib.h>
#include <string.h>

extern led_color_t ui_stub_led[CTL_COUNT];

static bool near_rgb(led_color_t c, int r, int g, int b) { return abs(c.r - r) <= 3 && abs(c.g - g) <= 3 && abs(c.b - b) <= 3; }
#define SHIFT_KEY CTL_KEY(0, 0)                     // F1 is Shift in the built-in layouts

TEST(leds_default_roles_match_the_first_colours) {
    led_roles_init();
    CHECK(near_rgb(led_role_rgb(LR_NOTE, false), 45, 45, 45));
    CHECK(near_rgb(led_role_rgb(LR_SHARP, false), 0, 0, 41));
    CHECK(near_rgb(led_role_rgb(LR_ROOT, false), 94, 0, 140));
    CHECK(near_rgb(led_role_rgb(LR_NOTE, true), 140, 255, 0));                  // a held note
    CHECK(near_rgb(led_role_rgb(LR_SHIFT, false), 43, 79, 0));
    CHECK(near_rgb(led_role_rgb(LR_SHIFT, true), 140, 255, 0));
    CHECK(near_rgb(led_role_rgb(LR_MENU, true), 80, 0, 255));
    CHECK(near_rgb(led_role_rgb(LR_JUMP, false), 40, 0, 22));
    CHECK(near_rgb(led_role_rgb(LR_JUMP, true), 161, 0, 88));
    CHECK(near_rgb(led_role_rgb(LR_BACK, true), 89, 0, 0));                    // no active state: the idle colour
    CHECK(near_rgb(led_role_rgb(LR_PLAY, true), 0, 255, 0));                    // Play stays green (the user)
    CHECK(near_rgb(led_role_rgb(LR_NONE, false), 0, 0, 0));
}

TEST(leds_role_of_each_key_function) {
    CHECK_EQ(led_role_of((key_fn_t){ACT_NOTE, 0}), LR_ROOT);                     // the base note is a C
    CHECK_EQ(led_role_of((key_fn_t){ACT_NOTE, 13}), LR_SHARP);                   // C#
    CHECK_EQ(led_role_of((key_fn_t){ACT_NOTE, 4}), LR_NOTE);                     // E
    CHECK_EQ(led_role_of((key_fn_t){ACT_MOD, 0}), LR_MOD);
    CHECK_EQ(led_role_of((key_fn_t){ACT_JUMP, 3}), LR_JUMP);
    CHECK_EQ(led_role_of((key_fn_t){ACT_PAGE_MOVE, 1}), LR_NAV);
    CHECK_EQ(led_role_of((key_fn_t){ACT_NONE, 0}), LR_NONE);
    CHECK_EQ(led_role_of((key_fn_t){ACT_ZOOM, 1}), LR_ZOOM);
    CHECK_EQ(led_role_of((key_fn_t){ACT_LATCH, 0}), LR_EDIT);
    CHECK_EQ(led_role_of((key_fn_t){ACT_VALUE_FINE, -1}), LR_EDIT);
    CHECK_EQ(led_role_of((key_fn_t){ACT_METRONOME, 0}), LR_TEMPO);
    CHECK_EQ(led_role_of((key_fn_t){ACT_SECTION, 0}), LR_SECTION);
    CHECK_EQ(led_role_of((key_fn_t){ACT_PAD_MUTE, 0}), LR_PADFN);
    CHECK_EQ(led_role_of((key_fn_t){ACT_PAD_REC, 0}), LR_REC);
    CHECK_EQ(led_role_of((key_fn_t){ACT_JOY_MODE, 0}), LR_JOY);
    for (int i = 0; i < keymap_fn_count(); i++) {                               // only the cursor keys are left on Nav
        const key_fn_t f = keymap_fn_at(i);
        if (led_role_of(f) == LR_NAV)
            CHECK(f.act == ACT_NAV || f.act == ACT_ROW_TOP || f.act == ACT_ROW_MOVE || f.act == ACT_PAGE_MOVE);
    }
}

// A role whose name has a space ("Enc A", "Pad fn") is saved as one word and read back.
TEST(leds_roles_with_a_space_round_trip) {
    led_roles_init();
    led_role_set(LR_ENC, (led_role_def_t){{3, 40}, {7, 80}, 0});
    led_role_set(LR_PADFN, (led_role_def_t){{2, 10}, {5, 90}, 0});
    static char txt[1024];
    led_roles_to_text(txt, sizeof txt);
    CHECK(strstr(txt, "led enca ") != NULL && strstr(txt, "led padfn ") != NULL);
    led_roles_from_text_begin();
    for (char *line = strtok(txt, "\n"); line; line = strtok(NULL, "\n")) led_roles_from_line(line);
    CHECK(led_role(LR_ENC)->idle.color == 3 && led_role(LR_ENC)->active.pct == 80);
    CHECK(led_role(LR_PADFN)->idle.pct == 10 && led_role(LR_PADFN)->active.color == 5);
    led_roles_init();
}

// The new roles' active states: Click lights with the metronome on, Zoom only on the RACK map where it can still go that way.
TEST(leds_click_and_zoom_keys_show_when_they_act) {
    ui_fresh();
    led_roles_init();
    const control_id_t click = CTL_KEY(4, 1), zin = CTL_KEY(4, 2);
    keymap_set(4 * KEY_COLS + 1, (key_fn_t){ACT_METRONOME, 0});
    keymap_set(4 * KEY_COLS + 2, (key_fn_t){ACT_ZOOM, 1});
    synth_ui_go(&ui_app.ui, &ui_app.rack, SYNTH_GO_SEQ);                        // (away from the map: home is it)
    ev_idle(5);
    CHECK(near_rgb(ui_stub_led[click], 41, 10, 14));                            // Rose 16 %
    CHECK(near_rgb(ui_stub_led[zin], 16, 0, 51));                               // Indigo 20 %: not on the map
    ev_tap(click);
    ev_idle(1);
    CHECK(ui_app.metronome && near_rgb(ui_stub_led[click], 255, 60, 90));       // the click on: Rose
    ev_tap(click);
    ui_app.ui.in_rack = true;
    ui_app.ui.menu_tab = tab_index_of(&ui_app.rack, TAB_RACK);
    ui_app.ui.map_zoom = 0;
    ev_idle(1);
    CHECK(near_rgb(ui_stub_led[zin], 80, 0, 255));                              // the map on show, it can zoom in: Indigo
}

TEST(leds_keys_follow_their_state) {
    ui_fresh();
    ev_idle(5);
    CHECK(near_rgb(ui_stub_led[SHIFT_KEY], 43, 79, 0));
    ev_press(SHIFT_KEY);
    CHECK(near_rgb(ui_stub_led[SHIFT_KEY], 140, 255, 0));                       // Shift held: Active
    ev_release(SHIFT_KEY);
    CHECK(near_rgb(ui_stub_led[SHIFT_KEY], 43, 79, 0));
    const control_id_t note = CTL_KEY(4, 0);                                    // bottom-left: the base note (Root)
    ev_press(note);
    CHECK(near_rgb(ui_stub_led[note], 140, 255, 0));
    ev_release(note);
    CHECK(near_rgb(ui_stub_led[note], 94, 0, 140));
}

// While a modifier is held, a key shows the role of its function in that layer (core/modifiers.h); Default keeps the layout's.
TEST(leds_keys_show_the_layer_held) {
    ui_fresh();
    led_roles_init();
    const control_id_t note = CTL_KEY(4, 0), other = CTL_KEY(4, 1);              // the Root key, and the next note
    keymap_set(1 * KEY_COLS + 0, (key_fn_t){ACT_MOD, 0});                       // A1 = Mod
    const control_id_t mod = CTL_KEY(1, 0);
    modifiers_set(MODL_SHIFT, note, (mod_entry_t){ME_ACTION, ACT_PLAY, 0, {MACRO_NONE, 0, 0}});
    modifiers_set(MODL_MOD, note, (mod_entry_t){ME_ACTION, ACT_NONE, 0, {MACRO_NONE, 0, 0}});
    modifiers_set(MODL_BOTH, note, (mod_entry_t){ME_ACTION, ACT_JUMP, 1, {MACRO_NONE, 0, 0}});
    ev_idle(5);
    const led_color_t other0 = ui_stub_led[other];
    CHECK(near_rgb(ui_stub_led[note], 94, 0, 140));                             // Root
    ev_press(SHIFT_KEY);
    CHECK(near_rgb(ui_stub_led[note], 0, 51, 0));                               // Shift: Play's idle green
    CHECK(near_rgb(ui_stub_led[other], other0.r, other0.g, other0.b));          // Default: unchanged
    CHECK(near_rgb(ui_stub_led[SHIFT_KEY], 140, 255, 0));                       // the Shift key itself: held
    ev_press(mod);
    CHECK(near_rgb(ui_stub_led[note], 40, 0, 22));                              // Shift + Mod: Jump's idle pink
    CHECK(near_rgb(ui_stub_led[mod], 0, 255, 190));                             // the Mod key: held
    ev_release(SHIFT_KEY);
    CHECK(near_rgb(ui_stub_led[note], 0, 0, 0));                                // Mod: None, dark
    ev_release(mod);
    CHECK(near_rgb(ui_stub_led[note], 94, 0, 140));                             // back to Root
    modifiers_init();
}

TEST(leds_tab_edits_and_previews_a_role) {
    ui_fresh();
    ui_app.ui.in_rack = true;
    ui_app.ui.menu_tab = tab_index_of(&ui_app.rack, TAB_LEDS);
    CHECK(ui_app.ui.menu_tab >= 0);
    ui_app.ui.row = 1;                                                          // Role
    ev_turn(CTL_ENC_B, LR_SHIFT);
    CHECK_EQ(ui_app.ui.led_role, LR_SHIFT);
    ev_idle(5);
    CHECK(near_rgb(ui_stub_led[SHIFT_KEY], 140, 255, 0));                       // the preview: the role's Active colour
    CHECK(near_rgb(ui_stub_led[CTL_KEY(4, 0)], 0, 0, 0));                       // every other role is off (a Root key here)
    ui_app.ui.row = 2;                                                          // on the Idle rows the preview shows the Idle colour
    ev_idle(5);
    CHECK(near_rgb(ui_stub_led[SHIFT_KEY], 43, 79, 0));
    ui_app.ui.row = 4;                                                         // Active colour: Lime -> Green
    ev_turn(CTL_ENC_B, 1);
    ev_idle(1);
    CHECK(near_rgb(ui_stub_led[SHIFT_KEY], 0, 255, 0));
    ui_app.ui.row = 5;                                                          // Active %: 100 -> 50
    ev_turn(CTL_ENC_B, -10);
    ev_idle(1);
    CHECK(near_rgb(ui_stub_led[SHIFT_KEY], 0, 128, 0));
    ev_tap(CTL_BTN_1);                                                          // leave the menu: the key shows its idle colour again
    ev_idle(5);
    CHECK(near_rgb(ui_stub_led[SHIFT_KEY], 43, 79, 0));
    ui_app.ui.in_rack = true;
    ui_app.ui.menu_tab = tab_index_of(&ui_app.rack, TAB_LEDS);
    ui_app.ui.row = 7;                                                          // Reset (after Value)
    ev_tap(CTL_JOY_SW);
    CHECK(near_rgb(led_role_rgb(LR_SHIFT, true), 140, 255, 0));
}

TEST(leds_saved_in_ui_cfg) {
    ui_fresh();
    led_role_set(LR_MOD, (led_role_def_t){{2, 50}, {6, 100}});                  // Red 50 %, Lime 100 %
    static char txt[STORAGE_FILE_MAX];
    ui_settings_to_text(&ui_app.ui, &ui_app.rack, txt, sizeof txt);
    CHECK(strstr(txt, "leds\nled mod red 50 lime 100\n") != NULL);
    CHECK(strstr(txt, "led shift") == NULL);                                    // only what differs from the defaults
    led_roles_init();
    CHECK(ui_settings_from_text(&ui_app.ui, &ui_app.rack, txt));
    CHECK(near_rgb(led_role_rgb(LR_MOD, false), 128, 0, 0));
    CHECK(near_rgb(led_role_rgb(LR_MOD, true), 140, 255, 0));
}

// The brightness of every LED: MACHINE > LEDs, Eco 20, Low 40, Medium 60, High 100 % (the user, 2026-12-04); the machine's, not the sound's.
TEST(leds_brightness_is_set_in_machine_and_saved_in_ui_cfg) {
    extern int ui_stub_led_pct;
    ui_fresh();
    ev_idle(2);
    CHECK_EQ(ui_stub_led_pct, 100);
    synth_ui_go(&ui_app.ui, &ui_app.rack, SYNTH_GO_MACHINE);
    ui_app.ui.row = 4;
    ev_turn(CTL_ENC_B, 1);                                                      // already full
    CHECK_EQ(ui_app.rack.cfg.led_pct, 100);
    ev_turn(CTL_ENC_B, -1);
    CHECK_EQ(ui_app.rack.cfg.led_pct, 60);
    ev_idle(2);
    CHECK_EQ(ui_stub_led_pct, 60);
    char v[16];
    static const struct { int pct; const char *name; } level[4] = {{20, "Eco"}, {40, "Low"}, {60, "Medium"}, {100, "High"}};
    for (int i = 0; i < 5; i++) synth_config_adjust(&ui_app.rack.cfg, CFGP_LEDS, -1);
    for (int i = 0; i < 4; i++) {
        synth_config_format(&ui_app.rack.cfg, CFGP_LEDS, v, sizeof v);
        CHECK_STR(v, level[i].name);
        CHECK_EQ(ui_app.rack.cfg.led_pct, level[i].pct);
        synth_config_adjust(&ui_app.rack.cfg, CFGP_LEDS, 1);
    }
    ui_app.rack.cfg.led_pct = 40;

    static char txt[STORAGE_FILE_MAX];
    ui_settings_to_text(&ui_app.ui, &ui_app.rack, txt, sizeof txt);
    CHECK(strstr(txt, "\nbright 40\n") != NULL);
    ui_app.rack.cfg.led_pct = 100;
    CHECK(ui_settings_from_text(&ui_app.ui, &ui_app.rack, txt));
    CHECK_EQ(ui_app.rack.cfg.led_pct, 40);
    CHECK(ui_settings_from_text(&ui_app.ui, &ui_app.rack, "knob catch\nbright 101\n"));   // out of range, or not in the file: as it was
    CHECK_EQ(ui_app.rack.cfg.led_pct, 40);
    CHECK(ui_settings_from_text(&ui_app.ui, &ui_app.rack, "bright 50\n"));        // (a file of before the levels: the nearest)
    CHECK_EQ(ui_app.rack.cfg.led_pct, 60);
    ui_app.rack.cfg.led_pct = 35;

    char preset[256] = "";                                                       // a sound loaded leaves it
    bool edited = false;
    patch_to_text(&ui_app.rack, &ui_app.params, &ui_app.ui, false, "", false, txt, sizeof txt);
    CHECK(patch_from_text(&ui_app.rack, &ui_app.params, &ui_app.ui, preset, &edited, txt));
    CHECK_EQ(ui_app.rack.cfg.led_pct, 35);
}

// The user, 2026-12-04: the brightness was not kept. At the start the board's card shows up after the app has started: reading the key layout
// counted as an edit of ui.cfg, so ui.cfg was written with the defaults instead of read.
TEST(ui_cfg_is_read_when_the_card_shows_up_after_the_start) {
    extern uint32_t ui_stub_sd_gen;
    ui_stub_ramcard(true);
    ui_fresh();
    keymap_set(1 * KEY_COLS, (key_fn_t){ACT_TAP, 0});                           // (User 1)
    CHECK(keymap_save());
    ui_app.rack.cfg.led_pct = 40;
    ui_app.rack.cfg.volume = 0.5f;
    CHECK(ui_settings_save(&ui_app.ui, &ui_app.rack));
    static char keys[STORAGE_FILE_MAX], lay[STORAGE_FILE_MAX], ui[STORAGE_FILE_MAX], now[STORAGE_FILE_MAX];
    const int nk = storage_read(KEYMAP_FILE, keys, sizeof keys), nl = storage_read("system/config/layout1.cfg", lay, sizeof lay),
              nu = storage_read(UI_SETTINGS_FILE, ui, sizeof ui);
    CHECK(nk > 0 && nl > 0 && nu > 0);
    ui_stub_ramcard(false);                                                     // the start: no card yet
    ui_fresh();
    CHECK_EQ(ui_app.rack.cfg.led_pct, 100);
    ui_stub_ramcard(true);
    CHECK(storage_write(KEYMAP_FILE, keys, nk) && storage_write("system/config/layout1.cfg", lay, nl) && storage_write(UI_SETTINGS_FILE, ui, nu));
    ui_stub_sd_gen = 1;                                                         // it shows up
    ev_idle(2);
    CHECK_EQ(ui_app.rack.cfg.led_pct, 40);
    CHECK(ui_app.rack.cfg.volume == 0.5f);
    CHECK_EQ(keymap_get(1 * KEY_COLS).act, ACT_TAP);
    ev_idle(400);                                                               // ... and it stays on the card
    CHECK(storage_read(UI_SETTINGS_FILE, now, sizeof now) > 0 && strstr(now, "\nbright 40\n") != NULL);
    ui_stub_sd_gen = 0;
}

/* ---------------- the pots' LEDs (ADR-045): the Knob and Volume roles ---------------- */

static int brightest(led_color_t c) { return c.r > c.g ? (c.r > c.b ? c.r : c.b) : (c.g > c.b ? c.g : c.b); }

TEST(leds_pots_show_the_catch_as_the_shade_and_the_value_as_saturation) {
    ui_fresh();
    led_roles_init();
    const control_id_t k1 = CTL_COL_KNOB_0;
    ev_idle(5);
    CHECK(brightest(ui_stub_led[k1]) > 0 && brightest(ui_stub_led[k1]) < 60);       // not moved yet: nothing caught, Away (dim)
    ui_app.rack.cfg.knob_mode = 1;                                                  // Direct: every knob is caught
    ev_knob(k1, INPUT_VALUE_MAX);                                                   // K1 plays macro 1 (the filter's cutoff): its Blue
    ev_idle(5);
    CHECK(near_rgb(ui_stub_led[k1], 0, 0, 255));                                   // at the top: the full Blue
    ev_knob(k1, 0);
    ev_idle(5);
    CHECK(ui_stub_led[k1].b > 250 && ui_stub_led[k1].r > 150);                     // at the bottom: pale
    led_role_def_t d = *led_role(LR_KNOB);
    d.value = 0;                                                                     // Value off: the shade as it is
    led_role_set(LR_KNOB, d);
    ev_idle(5);
    CHECK(near_rgb(ui_stub_led[k1], 0, 0, 255));
    char buf[512];
    led_roles_to_text(buf, (int)sizeof buf);
    CHECK(strstr(buf, "led knob amber 15 amber 100 novalue") != NULL);            // saved, and read back
    led_roles_from_text_begin();
    CHECK_EQ(led_role(LR_KNOB)->value, 1);
    CHECK(led_roles_from_line("led knob amber 15 amber 100 novalue"));
    CHECK_EQ(led_role(LR_KNOB)->value, 0);
    led_roles_init();
    // the volume: always caught, its level as saturation
    ev_knob(CTL_VOLUME, INPUT_VALUE_MAX);
    ev_idle(5);
    CHECK(near_rgb(ui_stub_led[CTL_VOLUME], 0, 255, 0));
    ev_knob(CTL_VOLUME, 0);
    ev_idle(5);
    CHECK(ui_stub_led[CTL_VOLUME].r > 150 && ui_stub_led[CTL_VOLUME].g > 250);     // pale green
    // the menu: the col knobs still play their macros
    ui_app.ui.in_rack = true;
    ev_idle(5);
    CHECK(!near_rgb(ui_stub_led[k1], 0, 0, 0));
    // the LEDS tab on Knob: the knobs in its colour, the volume and the keys off
    ui_app.ui.menu_tab = tab_index_of(&ui_app.rack, TAB_LEDS);
    ui_app.ui.row = 1;
    ui_app.ui.led_role = LR_KNOB;
    ev_idle(5);
    CHECK(near_rgb(ui_stub_led[k1], 255, 150, 0));
    CHECK(near_rgb(ui_stub_led[CTL_KNOB_R2], 255, 150, 0));
    CHECK(near_rgb(ui_stub_led[CTL_VOLUME], 0, 0, 0));
    CHECK(near_rgb(ui_stub_led[SHIFT_KEY], 0, 0, 0));
    ui_app.ui.led_role = LR_SHIFT;
    ev_idle(5);
    CHECK(near_rgb(ui_stub_led[k1], 0, 0, 0));
    ev_tap(CTL_BTN_1);
}

TEST(leds_pots_measuring_never_moves_a_walked_value) {
    ui_fresh();
    seq_t *q = &ui_app.seq;
    const int steps = q->steps;
    ui_app.ui.cursor = steps - 1;
    for (int p = 0; p < ui_app.ui.page_count; p++) {                               // every page, its knobs' LEDs painted many times
        ui_app.ui.in_rack = false; ui_app.ui.page = p;
        ev_idle(10);
    }
    CHECK_EQ(q->steps, steps);
    CHECK_EQ(ui_app.ui.cursor, steps - 1);
}

#include "core/patch.h"

// The macros' colours (ADR-045): one each by default, the MACROS tab's Color row, saved with the sound; R1..R3 show them.
TEST(leds_macro_knobs_show_their_macros_colour_set_in_the_macros_tab) {
    ui_fresh();
    led_roles_init();
    ui_app.rack.cfg.knob_mode = 1;                                                  // (Direct: no catch; K1 plays macro 1 since 2026-11-27)
    for (int a = 0; a < 8; a++)                                                     // 1..8 each its own; 9..16 start as 1..8 (too few colours)
        for (int b = a + 1; b < 8; b++) CHECK(ui_app.ui.macro[a].color != ui_app.ui.macro[b].color);
    for (int a = 8; a < SYNTH_UI_MACROS; a++) CHECK_EQ(ui_app.ui.macro[a].color, ui_app.ui.macro[a - 8].color);
    CHECK_STR(led_palette_name(ui_app.ui.macro[0].color), "Blue");
    ev_knob(CTL_COL_KNOB_0, INPUT_VALUE_MAX);                                          // macro 1 at the top: the full Blue
    ev_idle(5);
    CHECK(ui_app.ui.macro[0].n > 0);
    CHECK(near_rgb(ui_stub_led[CTL_COL_KNOB_0], 0, 0, 255));
    // the Color row: Blue -> Indigo
    ui_app.ui.in_rack = true;
    ui_app.ui.menu_tab = tab_index_of(&ui_app.rack, TAB_MACROS);
    ui_app.ui.macro_cur = 0;
    ui_app.ui.row = 3;                                                              // Color
    ev_turn(CTL_ENC_B, 1);
    CHECK_STR(led_palette_name(ui_app.ui.macro[0].color), "Indigo");
    ev_tap(CTL_BTN_1);
    ev_idle(5);
    CHECK(near_rgb(ui_stub_led[CTL_COL_KNOB_0], 80, 0, 255));
    // saved with the sound, read back; the sound's hash sees it
    const uint32_t h = patch_hash(&ui_app.rack, &ui_app.params, &ui_app.ui);
    static char txt[8192];
    CHECK(patch_to_text(&ui_app.rack, &ui_app.params, &ui_app.ui, true, NULL, false, txt, (int)sizeof txt) > 0);
    CHECK(strstr(txt, "mcolor 1 indigo") != NULL);
    CHECK(strstr(txt, "mcolor 2") == NULL);                                         // a default colour is not written
    ui_app.ui.macro[0].color = 2;
    CHECK(patch_hash(&ui_app.rack, &ui_app.params, &ui_app.ui) != h);
    CHECK(patch_from_text(&ui_app.rack, &ui_app.params, &ui_app.ui, NULL, NULL, txt));
    CHECK_STR(led_palette_name(ui_app.ui.macro[0].color), "Indigo");
    CHECK_STR(led_palette_name(ui_app.ui.macro[1].color), "Teal");
}

// The LED language (ADR-046 phase 6): among the pots and encoder A a default colour has one meaning. Red is recording; Amber the column
// knobs; Volume its own; no macro takes one of those, and encoder A's Pads colour is nobody else's. (Encoder A's Synth Sky is also macro 7's,
// left as it is: that macro shows only on a knob mapped to it.)
TEST(leds_a_pots_default_colour_has_one_meaning) {
    led_roles_init();
    const int knob = led_role(LR_KNOB)->active.color, vol_idle = led_role(LR_VOLUME)->idle.color, vol = led_role(LR_VOLUME)->active.color;
    const int rec = led_role(LR_BACK)->active.color, enc_pads = led_role(LR_ENC)->active.color;
    CHECK_STR(led_palette_name(rec), "Red");
    CHECK(enc_pads != knob && enc_pads != rec && enc_pads != vol && enc_pads != vol_idle && enc_pads != led_role(LR_ENC)->idle.color);
    for (int k = 0; k < SYNTH_UI_MACROS; k++) {
        const int c = synth_ui_macro_default_color(k);
        CHECK(c != rec && c != knob && c != vol && c != vol_idle && c != enc_pads);
    }
}

extern bool app_catch_stale;                       // app/app_internal.h

// Shift / Mod held (ADR-045): every pot shows what it does in that layer, at once.
TEST(leds_pots_show_the_layer_while_shift_or_mod_is_held) {
    ui_fresh();
    led_roles_init();
    ui_app.rack.cfg.knob_mode = 1;                                                  // (Direct: no catch to wait for)
    ev_knob(CTL_COL_KNOB_0, INPUT_VALUE_MAX);
    ev_idle(5);
    CHECK(near_rgb(ui_stub_led[CTL_COL_KNOB_0], 0, 0, 255));                       // K1 = macro 1 (the filter's cutoff) at the top: the full Blue
    ev_press(CTL_BTN_3);                                                            // Shift
    ev_idle(1);
    const led_color_t k1s = ui_stub_led[CTL_COL_KNOB_0];                            // K1 + Shift = macro 5, empty: its Pink, Away (dim)
    CHECK(!near_rgb(k1s, 0, 0, 0) && brightest(k1s) < 60);
    const led_color_t r1 = ui_stub_led[CTL_KNOB_R1];                                // R1 + Shift = learn into macro 1: its Blue, as pale
    CHECK(r1.b > 250 && r1.r == r1.g && r1.r < r1.b);                               //  as macro 1's value (the first filter's cutoff)
    ev_release(CTL_BTN_3);
    ev_idle(1);
    CHECK(near_rgb(ui_stub_led[CTL_COL_KNOB_0], 0, 0, 255));                       // back at once
    // a Mod entry that plays macro 2 on K3: macro 2's colour (Teal) while Mod is held
    modifiers_set(MODL_MOD, CTL_COL_KNOB_2, (mod_entry_t){ME_ACTION, ACT_MACRO, 1, {MACRO_NONE, 0, 0}});
    ui_app.ui.macro[1].n = 0;
    CHECK(synth_ui_macro_add(&ui_app.ui, 1, &(macro_t){MACRO_CFG, 0, CFGP_VOLUME}));
    ui_app.in.mod = true;
    app_catch_stale = true;
    ev_idle(2);
    CHECK(near_rgb(ui_stub_led[CTL_COL_KNOB_2], 0, 200, 255));
    ui_app.in.mod = false;
    modifiers_init();
    ev_idle(2);
}

void app_seq_rec_set(app_t *app, bool on);        // app/app_internal.h

// Encoder A (ADR-045): the section, and a recording armed (blinking) or running (lit) in Rec's Active red.
TEST(leds_encoder_a_shows_the_section_and_the_recording) {
    ui_fresh();
    led_roles_init();
    ev_idle(5);
    CHECK(near_rgb(ui_stub_led[CTL_ENC_A], 36, 72, 153));                           // the synth: Sky 60 %
    app_set_section(&ui_app, true);
    ev_idle(5);
    CHECK(near_rgb(ui_stub_led[CTL_ENC_A], 0, 153, 114));                           // Pads: Mint 60 %
    app_set_section(&ui_app, false);
    app_seq_rec_set(&ui_app, true);                                                 // the notes' Rec armed, the sequencer stopped: it blinks
    int red = 0, other = 0;
    for (int k = 0; k < 40; k++) {
        ev_idle(1);
        if (near_rgb(ui_stub_led[CTL_ENC_A], 255, 0, 0)) red++; else other++;
    }
    CHECK(red > 0 && other > 0);
    ev_tap(CTL_PLAY);                                                               // running: lit
    for (int k = 0; k < 10; k++) { ev_idle(1); CHECK(near_rgb(ui_stub_led[CTL_ENC_A], 255, 0, 0)); }
    ev_tap(CTL_PLAY);
    app_seq_rec_set(&ui_app, false);
    ev_idle(2);
    CHECK(near_rgb(ui_stub_led[CTL_ENC_A], 36, 72, 153));
}

// The card comes back after edits made without it: those go to it, what was not touched is read from it.
TEST(a_card_that_comes_back_gets_the_edits_made_without_it) {
    extern uint32_t ui_stub_sd_gen;
    extern int ui_stub_sd;
    static char b[STORAGE_FILE_MAX];
    ui_stub_ramcard(true);
    ui_fresh();
    ui_stub_sd = SD_NONE;                                                       // pulled out ...
    ui_stub_sd_gen = ui_app.sd_gen + 1;
    ev_idle(1);
    ui_app.rack.cfg.volume = 0.25f;                                             // ... the volume (ui.cfg) and a curve edited meanwhile
    CHECK(curve_user_new(2) >= 0);
    ev_idle(600);
    CHECK(storage_read(UI_SETTINGS_FILE, b, sizeof b) < 0);                     // (nowhere to write them)
    CHECK(storage_write(UI_SETTINGS_FILE, "knob catch\nvol 1\n", 17));
    CHECK(storage_write("system/config/seq.cfg", "seq 88 1 0\n", 11));
    ui_stub_sd = -1;                                                            // back in, with files of its own
    ui_stub_sd_gen++;
    ev_idle(1);
    CHECK(storage_read(UI_SETTINGS_FILE, b, sizeof b) > 0 && strstr(b, "vol 0.25") != NULL);
    CHECK(storage_read(CURVES_FILE, b, sizeof b) > 0 && strstr(b, "curve 3") != NULL);
    CHECK_EQ((int)(ui_app.rack.cfg.volume * 100), 25);
    CHECK_EQ(ui_app.seq.bpm, 88);
    for (int k = 0; k < KEEP_COUNT; k++) CHECK(!persist_changed(&ui_app.keep, k));
    ui_stub_sd_gen = 0;
    ui_stub_ramcard(false);
}
