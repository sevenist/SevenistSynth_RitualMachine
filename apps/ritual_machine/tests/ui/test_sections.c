// The sections on HWV2 (core/sections.h, app/app_sections.c): F1..F4 per section, B1 / B2 / B3 = Mod / Shift / Back.
#include "ui_test.h"
#include "app/app_internal.h"
#include "core/ui_screen.h"

extern int ui_stub_key_cols;

#define F(k) CTL_KEY(0, (k))

static void hwv2(void) {
    ui_stub_key_cols = 4;
    ui_fresh();
    ui_app.sections = true;
}
static void done(void) { ui_stub_key_cols = KEY_COLS; }

static void with(control_id_t mod, control_id_t c) { ev_press(mod); ev_tap(c); ev_release(mod); }
static void shift_f(int k) { with(CTL_BTN_2, F(k)); }
static void mod_f(int k)   { with(CTL_BTN_1, F(k)); }
static synth_go_t where(void) { return synth_ui_where(&ui_app.ui, &ui_app.rack); }
static bool on_grid(void) { return ui_app.section == SECTION_PADS && !ui_app.ui.in_rack && !ui_app.ui.pad_steps && !ui_app.ui.pad_fx; }

TEST(sections_factory_map_overrides_the_global_keys) {
    sec_map_t m;
    sections_default(&m);
    CHECK_EQ(sections_resolve(&m, SEC_SYNTH, 0, SEC_PLAIN), TGT_MAP);
    CHECK_EQ(sections_resolve(&m, SEC_PADS, 0, SEC_PLAIN), TGT_GRID);
    CHECK_EQ(sections_resolve(&m, SEC_SYNTH, 0, SEC_SHIFT), TGT_GO_SYNTH);     // (inherited)
    CHECK_EQ(sections_resolve(&m, SEC_PADS, 3, SEC_SHIFT), TGT_GO_PADS2);       // (the four sections are Shift + F1..F4: ADR-074)
    CHECK_EQ(sections_resolve(&m, SEC_SYNTH, 1, SEC_SHIFT), TGT_GO_SYNTH2);
    CHECK_EQ(sections_resolve(&m, SEC_PADS2, 0, SEC_PLAIN), TGT_KIT_PAGE1);
    CHECK_EQ(sections_resolve(&m, SEC_PADS2, 0, SEC_MOD), TGT_KIT_PAGE1);
    CHECK_EQ(sections_resolve(&m, SEC_PADS, 0, SEC_MOD), TGT_KIT_PAGE1);
    CHECK_EQ(sections_resolve(&m, SEC_SYNTH2, 0, SEC_MOD), TGT_SOUND_PAGE1);
    CHECK_EQ(sections_resolve(&m, SEC_SYNTH, 9, SEC_PLAIN), TGT_NONE);
}

TEST(sections_f_keys_open_the_synths_screens) {
    hwv2();
    ev_tap(F(1)); CHECK_EQ(where(), SYNTH_GO_SOUND);
    ev_tap(F(2)); CHECK_EQ(where(), SYNTH_GO_SEQ);
    ev_tap(F(3)); CHECK_EQ(where(), SYNTH_GO_PATTERNS);
    ev_tap(F(0)); CHECK_EQ(where(), SYNTH_GO_RACK);
    ev_tap(F(1)); ev_tap(F(1));   CHECK_EQ(where(), SYNTH_GO_PRESETS);        // SOUND again: its second page
    done();
}

TEST(sections_shift_f_changes_section_and_the_keys_follow) {
    hwv2();
    ev_tap(F(1));                                                              // SYNTH on SOUND
    shift_f(SEC_PADS); CHECK(on_grid());
    ev_tap(F(1)); CHECK_EQ(ui_app.ui.pad_fx != 0, 1);
    ev_tap(F(2)); CHECK(ui_app.ui.pad_steps); CHECK(!ui_app.ui.pseq_setup);
    ev_tap(F(3)); CHECK(ui_app.ui.pad_steps); CHECK(ui_app.ui.pseq_setup);
    ev_tap(F(0)); CHECK(on_grid());
    ev_tap(F(2));
    shift_f(0); CHECK_EQ(ui_app.section, SECTION_SYNTH); CHECK_EQ(where(), SYNTH_GO_SOUND);   // as it was left
    shift_f(SEC_PADS); CHECK(ui_app.ui.pad_steps);                                    // ... and the pads too
    shift_f(SEC_PADS); CHECK(on_grid());                                              // its own section again: its first screen
    done();
}

TEST(sections_a_key_opens_the_same_screen_whatever_came_before) {
    static const int before[][3] = {{-1, -1, -1}, {1, 0, -1}, {0, 1, 2}, {1, 2, 0}};     // Shift + F's
    for (int k = 0; k < 4; k++) {
        synth_go_t syn = SYNTH_GO_COUNT;
        for (int b = 0; b < 4; b++) {
            hwv2();
            for (int i = 0; i < 3 && before[b][i] >= 0; i++) shift_f(before[b][i]);
            shift_f(0);
            ev_tap(F(k));
            if (b == 0) syn = where(); else CHECK_EQ(where(), syn);
            CHECK_EQ(ui_app.section, SECTION_SYNTH);
        }
    }
    done();
}

TEST(sections_synth2_has_its_own_keys_and_plays_the_synth) {
    hwv2();
    shift_f(SEC_PADS);
    shift_f(SEC_SYNTH2); CHECK_EQ(ui_app.section, SECTION_SYNTH); CHECK_EQ(where(), SYNTH_GO_MACROS);
    ev_tap(F(1)); CHECK_EQ(where(), SYNTH_GO_JOY);
    ev_tap(F(0)); CHECK_EQ(where(), SYNTH_GO_MACROS);
    ev_tap(F(0)); CHECK_EQ(where(), SYNTH_GO_GMACROS);                         // MACROS again: the global macros
    ev_tap(F(0)); CHECK_EQ(where(), SYNTH_GO_MACROS);                          // ... and round
    CHECK(!strcmp(ui_app.ui.hdr_sec, "SY2"));
    done();
}

// ADR-074: the same F key again goes to the next page of its tab, and round to the first.
TEST(sections_the_same_f_key_again_turns_the_pages_of_its_tab) {
    hwv2();
    ev_tap(F(1)); CHECK_EQ(where(), SYNTH_GO_SOUND);
    CHECK_EQ(ui_app.ui.hdr_tab_on, 1); CHECK_EQ(ui_app.ui.hdr_pages, 2); CHECK_EQ(ui_app.ui.hdr_page, 0);
    ev_tap(F(1)); CHECK_EQ(where(), SYNTH_GO_PRESETS);
    CHECK_EQ(ui_app.ui.hdr_tab_on, 1); CHECK_EQ(ui_app.ui.hdr_page, 1); CHECK_STR(ui_app.ui.hdr_tab[1], "VOX");
    ev_tap(F(1)); CHECK_EQ(where(), SYNTH_GO_SOUND);                           // round
    ev_tap(F(2)); CHECK_EQ(where(), SYNTH_GO_SEQ);
    ev_tap(F(2)); CHECK_EQ(where(), SYNTH_GO_SEQ_SETUP); CHECK_EQ(ui_app.ui.hdr_tab_on, 2); CHECK_STR(ui_app.ui.hdr_tab[2], "SSET");
    ev_tap(F(2)); CHECK_EQ(where(), SYNTH_GO_SEQ);
    ev_tap(F(3)); ev_tap(F(3)); CHECK_EQ(where(), SYNTH_GO_PATTERNS);          // one page: it stays
    CHECK_EQ(ui_app.ui.hdr_pages, 0);
    ev_tap(F(1)); ev_tap(F(2));                                                // another key: its own first screen, not a page turned
    CHECK_EQ(where(), SYNTH_GO_SEQ);
    shift_f(SEC_PADS);                                                         // PADS: GRID again is the sample files, and back
    ev_tap(F(0)); CHECK(ui_app.ui.br_open == BROWSE_PAD); CHECK_EQ(ui_app.ui.hdr_tab_on, 0); CHECK_STR(ui_app.ui.hdr_tab[0], "FILES");
    ev_tap(F(0)); CHECK(!ui_app.ui.br_open); CHECK(on_grid());
    done();
}

// STEPS again: the next page of 16 steps, round to the first; a pattern of 16 or fewer has the one.
TEST(sections_steps_again_turns_its_pages_of_sixteen) {
    hwv2();
    shift_f(SEC_PADS);
    ui_app.pbank.pat[ui_app.pbank.cur].steps = 40;
    ev_tap(F(2)); CHECK(ui_app.ui.pad_steps);
    CHECK_EQ(ui_app.ui.hdr_pages, 3); CHECK_EQ(ui_app.ui.hdr_page, 0);
    ev_tap(F(2)); CHECK_EQ(ui_app.ui.pseq_step, 16); CHECK_EQ(ui_app.ui.hdr_page, 1);
    ev_tap(F(2)); CHECK_EQ(ui_app.ui.pseq_step, 32); CHECK_EQ(ui_app.ui.hdr_page, 2);
    ev_tap(F(2)); CHECK_EQ(ui_app.ui.pseq_step, 0); CHECK_EQ(ui_app.ui.hdr_page, 0);
    ui_app.pbank.pat[ui_app.pbank.cur].steps = 16;
    ev_tap(F(2)); CHECK_EQ(ui_app.ui.pseq_step, 0); CHECK_EQ(ui_app.ui.hdr_pages, 0);
    done();
}

// The quick pages: the key of the first page again goes 1, 2, 3 and round; another F key leaves; PADS 2 is the kit's pages on the pads.
TEST(sections_a_pages_key_again_turns_the_quick_pages) {
    hwv2();
    shift_f(SEC_SYNTH2);
    ev_tap(F(2)); CHECK_EQ(ui_app.ui.qp_open, 1); CHECK_EQ(ui_app.ui.hdr_tab_on, 2);
    ev_tap(F(2)); CHECK_EQ(ui_app.ui.qp_open, 2);
    ev_tap(F(2)); CHECK_EQ(ui_app.ui.qp_open, 3);
    ev_tap(F(2)); CHECK_EQ(ui_app.ui.qp_open, 1);
    ev_tap(F(3)); CHECK_EQ(ui_app.ui.qp_open, 1);                              // F4: nothing yet
    ev_tap(F(0)); CHECK_EQ(ui_app.ui.qp_open, 0); CHECK_EQ(where(), SYNTH_GO_MACROS);
    shift_f(SEC_PADS2);
    CHECK_EQ(ui_app.ui.qp_open, 4); CHECK(ui_app.section == SECTION_PADS); CHECK(!strcmp(ui_app.ui.hdr_sec, "PA2"));
    ev_tap(F(0)); CHECK_EQ(ui_app.ui.qp_open, 5);
    ev_tap(F(0)); CHECK_EQ(ui_app.ui.qp_open, 6);
    ev_tap(F(0)); CHECK_EQ(ui_app.ui.qp_open, 4);
    ev_tap(CTL_BTN_3); CHECK_EQ(ui_app.ui.qp_open, 0); CHECK(on_grid());       // Back: the grid, in PADS
    shift_f(SEC_SYNTH); shift_f(SEC_PADS2); CHECK_EQ(ui_app.ui.qp_open, 4);    // the section comes back onto its page
    shift_f(SEC_PADS2); CHECK_EQ(ui_app.ui.qp_open, 4);                        // its own again: its first screen
    done();
}

// An older sections.cfg named the section "perform": it is SYNTH 2.
TEST(sections_an_older_cfg_with_perform_is_read_as_synth_2) {
    sec_map_t m;
    CHECK(sections_from_text(&m, "sections\nkey perform plain f4 macros\nkey global shift f3 perform\nlayouts perform play steps\n"));
    CHECK_EQ(sections_resolve(&m, SEC_SYNTH2, 3, SEC_PLAIN), TGT_MACROS);
    CHECK_EQ(sections_resolve(&m, SEC_SYNTH, 2, SEC_SHIFT), TGT_GO_SYNTH2);
    CHECK_EQ(m.layouts[SEC_SYNTH2], 1 << LAY_PLAY | 1 << LAY_STEPS);
}

TEST(sections_shift_back_is_the_menu_and_back_closes_it) {
    hwv2();
    with(CTL_BTN_2, CTL_BTN_3);
    CHECK(popup_modal(&ui_app.popup));
    ev_tap(F(1));                                                              // (a popup: F keys wait)
    CHECK_EQ(where(), SYNTH_GO_RACK);
    ev_tap(CTL_BTN_3);
    CHECK(!popup_modal(&ui_app.popup));
    done();
}

TEST(sections_mod_back_opens_the_screens_settings) {
    hwv2();
    with(CTL_BTN_1, CTL_BTN_3); CHECK_EQ(where(), SYNTH_GO_SOUND);             // the map's cog
    with(CTL_BTN_1, CTL_BTN_3); CHECK_EQ(where(), SYNTH_GO_RACK);
    ev_tap(F(2));
    with(CTL_BTN_1, CTL_BTN_3); CHECK_EQ(where(), SYNTH_GO_SEQ_SETUP);
    with(CTL_BTN_1, CTL_BTN_3); CHECK_EQ(where(), SYNTH_GO_SEQ);
    shift_f(SEC_PADS); ev_tap(F(2));
    with(CTL_BTN_1, CTL_BTN_3); CHECK(ui_app.ui.pseq_setup);
    with(CTL_BTN_1, CTL_BTN_3); CHECK(!ui_app.ui.pseq_setup);
    done();
}

TEST(sections_off_the_layouts_keys_and_buttons_are_as_before) {
    ui_fresh();                                                                // (every control, 8 columns: no sections)
    CHECK(!ui_app.sections);
    ev_press(CTL_BTN_3); CHECK(ui_app.in.shift); ev_release(CTL_BTN_3);        // B3 = Shift in the layout
}

TEST(sections_header_tabs_say_what_the_f_keys_open) {
    hwv2();
    ev_tap(F(1));
    CHECK(!strcmp(ui_app.ui.hdr_sec, "SYN"));
    CHECK(!strcmp(ui_app.ui.hdr_tab[0], "MAP"));
    CHECK_EQ(ui_app.ui.hdr_tab_on, 1);
    ev_tap(F(3)); CHECK_EQ(ui_app.ui.hdr_tab_on, 3);
    shift_f(SEC_PADS);
    CHECK(!strcmp(ui_app.ui.hdr_sec, "PAD"));
    CHECK(!strcmp(ui_app.ui.hdr_tab[0], "GRID"));
    CHECK_EQ(ui_app.ui.hdr_tab_on, 0);
    shift_f(SEC_SYNTH2);
    CHECK(!strcmp(ui_app.ui.hdr_sec, "SY2"));
    CHECK(!strcmp(ui_app.ui.hdr_tab[0], "MACRO"));
    CHECK_EQ(ui_app.ui.hdr_tab_on, 0);
    shift_f(SEC_PADS2);
    CHECK(!strcmp(ui_app.ui.hdr_sec, "PA2"));
    CHECK(!strcmp(ui_app.ui.hdr_tab[0], "KP1"));
    done();
}

TEST(sections_up_never_reaches_a_view_selector) {
    hwv2();
    for (int k = 0; k < 4; k++) {
        ev_tap(F(k));
        for (int i = 0; i < 12; i++) { synth_ui_handle(&ui_app.ui, &ui_app.params, &ui_app.seq, &ui_app.rack, UI_NAV_UP); CHECK(!ui_app.ui.view_sel); }
    }
    shift_f(SEC_PADS);
    for (int k = 0; k < 4; k++) {
        ev_tap(F(k));
        for (int i = 0; i < 20; i++) { app_pads_event(&ui_app, UI_NAV_UP); CHECK(!ui_app.ui.view_sel); }
    }
    done();
}

// A module's page has no top bar of its own: with the sections its title is as high as the other screens' header, VALUES / PORTS under it.
TEST(sections_module_page_title_is_as_high_as_the_header) {
    hwv2();
    CHECK(synth_ui_open_node(&ui_app.ui, &ui_app.rack, 0, -1));
    app_draw_frame(&ui_app);                                                // (hdr_sec: the app sets it as it draws)
    const screen_def_t *s = screen_shown(&ui_app.ui, &ui_app.rack, TAB_RACK);
    u8g2_t *g = ui_app.display;
    gui_style_t st;
    gui_style_init(&st, u8g2_GetDisplayWidth(g), u8g2_GetDisplayHeight(g));
    const gui_rect_t area = gui_rect(0, UI_TABS_H, u8g2_GetDisplayWidth(g), u8g2_GetDisplayHeight(g) - UI_TABS_H);
    gui_rect_t r[80] = {0}, plain[80] = {0};
    ui_layout_boxes(g, &st, area, s->el, s->n, r, ui_app.ui.hdr_sec ? GUI_BAR_H - 1 : 0);
    ui_layout_boxes(g, &st, area, s->el, s->n, plain, 0);
    CHECK_EQ(r[0].h, GUI_BAR_H - 1);
    CHECK_EQ(r[1].y, area.y + GUI_BAR_H);                                   // the tabs, under the rule
    CHECK(plain[0].h < r[0].h);                                             // (without sections: as before)
    done();
}

// The sample browser wears it too: the section's badge at the header's left.
TEST(sections_sample_browser_wears_the_section_badge) {
    hwv2();
    shift_f(SEC_PADS); ev_tap(F(0));                                           // PADS, GRID again: the files
    CHECK(ui_app.ui.br_open);
    app_draw_frame(&ui_app);
    CHECK(ui_app.ui.hdr_sec);
    CHECK_STR(ui_app.ui.hdr_sec, "PAD");
    done();
}

// HWV2 has no Mute key in Pads: Mod + pad mutes. On the song's list it is the entry's mute (ADR-067).
TEST(sections_mod_and_a_pad_mutes_it_and_on_the_song_list_in_the_entry) {
    hwv2();
    shift_f(SEC_PADS);
    CHECK(on_grid());
    const control_id_t pad2 = CTL_KEY(1, 1);                                   // the 4 x 4 block: the second pad
    with(CTL_BTN_1, pad2);
    CHECK(ui_app.pads.pad[1].mute);
    with(CTL_BTN_1, pad2);
    CHECK(!ui_app.pads.pad[1].mute);
    ev_tap(F(3));                                                              // the pattern's settings ...
    CHECK(ui_app.ui.pseq_setup);
    ui_app.ui.pseq_row = 6;                                                    // ... List
    ev_tap(CTL_JOY_SW);
    CHECK(pads_ui_song_shown(&ui_app.ui));
    with(CTL_BTN_1, pad2);
    CHECK(ui_app.pbank.song[0].mutes == (1ull << 1) && !ui_app.pads.pad[1].mute);
    CHECK_EQ(ui_app.pbank.pat[0].n, 0);                                        // no step was set by the keys
    with(CTL_BTN_1, pad2);
    CHECK(ui_app.pbank.song[0].mutes == 0);
    ev_tap(F(3));                                                              // the screen's own key: its top, the settings
    CHECK(!pads_ui_song_shown(&ui_app.ui) && ui_app.ui.pseq_setup);
    done();
}

// ... and B3 (Back) held with a pad opens that pad's tools; let go alone it is Back.
TEST(sections_back_and_a_pad_open_its_tools) {
    hwv2();
    shift_f(SEC_PADS);
    ev_tap(F(2));                                                              // STEPS
    CHECK(ui_app.ui.pad_steps);
    ev_tap(CTL_KEY(1, 0));                                                     // a hit: the selected pad's step 1
    with(CTL_BTN_3, CTL_KEY(1, 0));                                            // the first pad of the block: A1's tools
    CHECK(ui_app.ui.pad_steps && popup_modal(&ui_app.popup));
    CHECK(ui_list_pick("Clear"));
    ev_idle(1);
    CHECK_EQ(ui_app.pbank.pat[0].n, 0);
    ev_tap(CTL_BTN_3);
    CHECK(!ui_app.ui.pad_steps);
    done();
}
