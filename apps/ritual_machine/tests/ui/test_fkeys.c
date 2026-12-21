// The 16 keys' layouts and the F KEYS tab (ADR-066: core/sections.c, scr_fkeys.c, app/app_sections.c): encoder A's click, the steps on the
// keys, the sections' key maps edited on the device and kept in sections.cfg.
#include "ui_test.h"
#include "app/app_internal.h"
#include "core/led_roles.h"
#include "core/ui_screen.h"
#include "core/keyboard.h"

extern int ui_stub_key_cols;
extern led_color_t ui_stub_led[CTL_COUNT];
extern int ui_stub_pad_notes, ui_stub_note_offs, ui_stub_last_semis, ui_stub_last_pad, ui_stub_pad_pushes, ui_stub_pseq_pos;
extern uint32_t ui_stub_pseq_count;

#define F(k) CTL_KEY(0, (k))
#define KEY16(k) CTL_KEY(1 + (k) / 4, (k) % 4)

static void hwv2(void) {
    ui_stub_key_cols = 4;
    ui_fresh();
    ui_app.sections = true;
    ev_idle(1);
}
static void done(void) { ui_stub_key_cols = KEY_COLS; }

static void with(control_id_t mod, control_id_t c) { ev_press(mod); ev_tap(c); ev_release(mod); }
static void shift_f(int k) { with(CTL_BTN_2, F(k)); }
static void mod_f(int k)   { with(CTL_BTN_1, F(k)); }
static void click(void) { ev_tap(CTL_ENC_A_SW); }
static void to_editor(void) { with(CTL_BTN_2, CTL_BTN_3); CHECK(ui_list_pick("Setup")); CHECK(ui_list_pick("F keys")); }
static bool rest(int k) { return seq_step_is_rest(&ui_app.seq.step[k]); }

TEST(layouts_encoder_a_click_cycles_the_ones_the_section_has_on) {
    hwv2();
    CHECK_EQ(ui_app.layout[SEC_SYNTH], LAY_PLAY);
    click(); CHECK_EQ(ui_app.layout[SEC_SYNTH], LAY_STEPS); CHECK_EQ(ui_app.ui.hdr_keys, LAY_STEPS); CHECK_STR(ui_app.popup.info.text, "STEPS");
    shift_f(SEC_PADS); CHECK_EQ(ui_app.ui.hdr_keys, LAY_PLAY);                                   // each section keeps its own
    click(); CHECK_EQ(ui_app.layout[SEC_PADS], LAY_STEPS);
    shift_f(0); CHECK_EQ(ui_app.ui.hdr_keys, LAY_STEPS);
    click(); CHECK_EQ(ui_app.layout[SEC_SYNTH], LAY_PLAY);
    shift_f(SEC_SYNTH2); click(); CHECK_EQ(ui_app.layout[SEC_SYNTH2], LAY_PLAY);       // PERFORM: its playing keys only
    CHECK_STR(ui_app.popup.info.text, "NOTES only");
    done();
}

TEST(layouts_the_synths_keys_as_steps_put_notes_in_and_out) {
    hwv2();
    click();
    const bool was = rest(1);
    ev_tap(KEY16(1));
    CHECK(rest(1) != was);
    CHECK_EQ(ui_app.ui.cursor, 1);
    ev_tap(KEY16(1));
    CHECK(rest(1) == was);
    const bool five = rest(5);
    with(CTL_BTN_2, KEY16(5));                                                 // Shift: the cursor only
    CHECK_EQ(ui_app.ui.cursor, 5);
    CHECK(rest(5) == five);
    ui_app.seq.steps = 8;
    const bool twelve = rest(12);
    ev_tap(KEY16(12));                                                         // past the pattern's end
    CHECK(rest(12) == twelve && ui_app.ui.cursor == 5);
    for (int c = 0; c < CTL_COUNT; c++) CHECK_EQ(ui_app.in.held[c], 0);         // no note from them
    click();
    ev_press(KEY16(1)); CHECK(ui_app.in.held[KEY16(1)] != 0); ev_release(KEY16(1));   // the keyboard again
    done();
}

TEST(layouts_a_step_key_lights_when_its_step_has_a_note) {
    hwv2();
    click();
    ui_app.seq.steps = 16;
    if (!rest(2)) ev_tap(KEY16(2));
    ev_idle(5);
    const led_color_t off = led_role_rgb(LR_PAD, false), on = led_role_rgb(LR_PAD, true);
    CHECK_EQ(ui_stub_led[KEY16(2)].r, off.r);
    ev_tap(KEY16(2)); ev_idle(5);
    CHECK_EQ(ui_stub_led[KEY16(2)].r, on.r);
    CHECK_EQ(ui_stub_led[KEY16(2)].g, on.g);
    done();
}

TEST(layouts_the_pads_keys_as_steps_edit_the_selected_pads_hits) {
    hwv2();
    shift_f(SEC_PADS);
    ev_tap(KEY16(2));                                                          // pad 3: played, so selected
    CHECK_EQ(ui_app.ui.pad_cur, 2);
    pseq_pattern_t *p = &ui_app.pbank.pat[ui_app.pbank.cur];
    click();
    ev_tap(KEY16(6));
    CHECK(pseq_find(p, 2, 6) >= 0);
    ev_tap(KEY16(6));
    CHECK(pseq_find(p, 2, 6) < 0);
    click(); click(); click();                                                 // past chromatic mode and the punch keys: the pads
    ev_tap(KEY16(6));
    CHECK_EQ(ui_app.ui.pad_cur, 6);                                            // pads again
    ev_tap(F(2)); click();                                                     // the STEPS screen: steps already, the layout stays
    CHECK_EQ(ui_app.layout[SEC_PADS], LAY_PLAY);
    ev_tap(KEY16(3));
    CHECK(pseq_find(p, 6, 3) >= 0);
    done();
}

TEST(fkeys_the_tab_is_there_only_with_the_sections) {
    ui_fresh();
    CHECK_EQ(tab_index_of(&ui_app.rack, TAB_FKEYS), -1);
    hwv2();
    to_editor();
    CHECK(tab_index_of(&ui_app.rack, TAB_FKEYS) >= 0);
    CHECK(synth_ui_on_fkeys_tab(&ui_app.ui, &ui_app.rack));
    done();
}

TEST(fkeys_an_f_key_picks_its_row_and_the_edit_changes_what_it_opens) {
    hwv2();
    to_editor();
    ui_app.ui.fk_scope = 1 + SEC_SYNTH;
    ev_tap(F(3)); CHECK_EQ(ui_app.ui.row, 2 + 3);                              // F4's row, nothing opened
    CHECK(synth_ui_on_fkeys_tab(&ui_app.ui, &ui_app.rack));
    shift_f(3); CHECK_EQ(ui_app.ui.row, 2 + SEC_SLOTS + 3);
    click();    CHECK_EQ(ui_app.ui.row, 2 + SEC_PUSH);
    ev_tap(F(3));
    ev_turn(CTL_ENC_B, TGT_MACROS - TGT_PATTERNS);                              // PATTERNS -> MACROS
    CHECK_EQ(ui_app.secmap.sec[SEC_SYNTH][3], TGT_MACROS);
    CHECK_STR(ui_app.ui.hdr_tab[3], "MACRO");                                  // the header's tabs follow
    ev_tap(CTL_BTN_3);                                                         // Back: off the rows, the keys open again
    CHECK_EQ(ui_app.ui.row, 0);
    ev_tap(F(1)); CHECK_EQ(synth_ui_where(&ui_app.ui, &ui_app.rack), SYNTH_GO_SOUND);
    ev_tap(F(3)); CHECK_EQ(synth_ui_where(&ui_app.ui, &ui_app.rack), SYNTH_GO_MACROS);
    done();
}

TEST(fkeys_the_last_layout_stays_and_one_gone_off_is_left) {
    hwv2();
    click(); CHECK_EQ(ui_app.layout[SEC_SYNTH], LAY_STEPS);
    to_editor();
    ui_app.ui.fk_scope = 1 + SEC_SYNTH;
    const screen_def_t *s = screen_for_tab(TAB_FKEYS);
    const int steps_row = 2 + SEC_LAYERS * SEC_SLOTS + 1;                      // "Keys STEPS" (rows: element + 1)
    CHECK(s->n > steps_row);
    ui_app.ui.row = steps_row;
    ev_turn(CTL_ENC_B, 1);
    CHECK_EQ(ui_app.secmap.layouts[SEC_SYNTH], 1 << LAY_PLAY);
    CHECK_EQ(ui_app.layout[SEC_SYNTH], LAY_PLAY);
    ui_app.ui.row = steps_row - 1;
    ev_turn(CTL_ENC_B, 1);                                                     // the last one: it stays on
    CHECK_EQ(ui_app.secmap.layouts[SEC_SYNTH], 1 << LAY_PLAY);
    done();
}

TEST(fkeys_the_map_is_written_and_read_back) {
    sec_map_t m, b;
    sections_default(&m);
    m.sec[SEC_PADS][SEC_SLOTS * SEC_MOD + 1] = TGT_INHERIT;                     // (the factory had a kit page there)
    m.global[SEC_SLOTS * SEC_MOD + SEC_PUSH] = TGT_PRESETS;
    m.layouts[SEC_SYNTH2] = 1 << LAY_PLAY | 1 << LAY_STEPS;
    char t[512];
    CHECK(sections_to_text(&m, t, sizeof t) > 0);
    sections_default(&b);
    b.global[0] = TGT_MAP;                                                     // (what is there goes: the file is the whole difference)
    CHECK(sections_from_text(&b, t));
    CHECK_EQ(memcmp(&m, &b, sizeof m), 0);
    CHECK(!sections_from_text(&b, "pads\n"));
    CHECK_EQ(memcmp(&m, &b, sizeof m), 0);
}

TEST(fkeys_an_edit_is_saved_to_the_card) {
    ui_stub_ramcard(true);
    hwv2();
    to_editor();
    ev_tap(F(1));                                                              // the global F2
    ev_turn(CTL_ENC_B, 1);
    const uint8_t set = ui_app.secmap.global[1];
    CHECK(set != TGT_NONE);
    ev_idle(400);
    sections_default(&ui_app.secmap);
    CHECK(persist_load(&ui_app.keep, KEEP_SECTIONS));
    CHECK_EQ(ui_app.secmap.global[1], set);
    ui_stub_ramcard(false);
    done();
}

/* ---------------- "To a key": the screen on show onto a key, from the menu ---------------- */

static void menu(void) { with(CTL_BTN_2, CTL_BTN_3); }

TEST(fkeys_to_a_section_key_takes_the_screen_under_the_menu) {
    hwv2();
    ev_tap(F(1));                                                              // SOUND
    const synth_go_t where = synth_ui_where(&ui_app.ui, &ui_app.rack);
    menu();
    CHECK(ui_list_pick("To SYNTH"));
    CHECK(popup_info_showing(&ui_app.popup));
    mod_f(3);                                                                  // the next F key, with its layer (a free one: Mod + F4)
    CHECK_EQ(ui_app.secmap.sec[SEC_SYNTH][SEC_MOD * SEC_SLOTS + 3], TGT_SOUND);
    CHECK_EQ(ui_app.secmap.global[SEC_MOD * SEC_SLOTS + 3], TGT_KEYS_NEXT);
    ev_tap(F(0)); mod_f(3);                                                    // and the key opens it
    CHECK_EQ(synth_ui_where(&ui_app.ui, &ui_app.rack), where);
    done();
}

TEST(fkeys_to_a_global_key_says_when_the_section_has_its_own) {
    hwv2();
    ev_tap(F(1));
    menu();
    CHECK(ui_list_pick("To global"));
    ev_tap(F(0));                                                              // the section has its own F1
    CHECK_EQ(ui_app.secmap.global[0], TGT_SOUND);
    CHECK_EQ(sections_resolve(&ui_app.secmap, SEC_SYNTH, 0, SEC_PLAIN), TGT_MAP);
    CHECK(popup_info_showing(&ui_app.popup));
    done();
}

TEST(fkeys_to_a_key_takes_encoder_as_click_and_a_quick_page) {
    hwv2();
    with(CTL_BTN_1, F(1));                                                     // sound page 2
    menu();
    CHECK(ui_list_pick("To SYNTH"));
    CHECK_EQ(ui_app.ui.qp_open, 2);                                            // the page is back on show
    click();
    CHECK_EQ(ui_app.secmap.sec[SEC_SYNTH][SEC_PUSH], TGT_SOUND_PAGE2);
    done();
}

TEST(fkeys_to_a_key_is_cancelled_by_back_and_gives_up_after_a_while) {
    hwv2();
    sec_map_t was = ui_app.secmap;
    ev_tap(F(1));
    menu(); CHECK(ui_list_pick("To SYNTH"));
    ev_tap(CTL_BTN_3);
    CHECK_EQ(ui_app.assign_to, 0);
    ev_tap(F(0));                                                              // only opens the map again
    CHECK_EQ(memcmp(&was, &ui_app.secmap, sizeof was), 0);
    ev_tap(F(1));
    menu(); CHECK(ui_list_pick("To SYNTH"));
    ev_idle(9000);
    ev_tap(F(0));
    CHECK_EQ(memcmp(&was, &ui_app.secmap, sizeof was), 0);
    done();
}

/* ---------------- F1..F4's LEDs ---------------- */

// F1..F4 follow the header's tabs (ADR-074): the section's hue (SYNTH green, SYNTH 2 amber, PADS sky, PADS 2 red), bright when on show, dim else.
static bool lit_in(int sec, int k, bool active) {
    static const int hue[SEC_COUNT] = {LP_GREEN, LP_AMBER, LP_SKY, LP_RED};
    const led_role_def_t *d = led_role(LR_SECTION);
    const led_color_t want = led_shade_rgb((led_shade_t){(uint8_t)hue[sec], active ? d->active.pct : d->idle.pct}), got = ui_stub_led[F(k)];
    return got.r == want.r && got.g == want.g && got.b == want.b;
}
static bool lit(int k, bool active) { return lit_in(SEC_SYNTH, k, active); }
static bool dark(int k) { const led_color_t got = ui_stub_led[F(k)]; return !got.r && !got.g && !got.b; }

TEST(fkeys_leds_show_the_screen_on_show_and_follow_the_modifiers) {
    hwv2();
    ev_tap(F(1));                                                              // SOUND
    CHECK(lit(0, false)); CHECK(lit(1, true)); CHECK(lit(2, false)); CHECK(lit(3, false));
    ev_tap(F(2));                                                              // SEQ
    CHECK(lit(1, false)); CHECK(lit(2, true));
    ev_press(CTL_BTN_2);                                                       // Shift: the sections, SYNTH on, each key in its section's colour
    CHECK(lit_in(SEC_SYNTH, 0, true)); CHECK(lit_in(SEC_SYNTH2, 1, false)); CHECK(lit_in(SEC_PADS, 2, false)); CHECK(lit_in(SEC_PADS2, 3, false));
    CHECK(!lit(1, false) && !lit(2, false));                                   // (not the section's own colour)
    ev_release(CTL_BTN_2);
    ev_press(CTL_BTN_1); ev_tap(F(1)); ev_release(CTL_BTN_1);                  // Mod + F2: sound page 2 ...
    CHECK(lit(0, false)); CHECK(lit(1, false));                                // ... no F key's own screen
    ev_press(CTL_BTN_1);
    CHECK(lit(1, true)); CHECK(lit(0, false));                                 // ... lit with Mod held
    ev_release(CTL_BTN_1);
    shift_f(SEC_PADS);                                                                // PADS: its grid on F1, in PADS' colour
    CHECK(lit_in(SEC_PADS, 0, true)); CHECK(!lit(0, true));
    ui_app.secmap.sec[SEC_PADS][1] = TGT_NONE;
    ev_idle(30);
    CHECK(dark(1));
    ev_press(CTL_BTN_1); ev_press(CTL_BTN_2);                                  // both: free
    CHECK(dark(0));
    done();
}

/* ---------------- chromatic mode (ADR-072): the 16 keys play the selected pad ---------------- */

// The Pads section in chromatic mode, the keyboard chromatic from C, pad A3 selected and holding a sample.
static void chroma(void) {
    hwv2();
    keyboard_set((scl_keys_t){0, 0, 0, SCL_STRAIGHT});
    shift_f(SEC_PADS);
    snprintf(ui_app.pads.pad[2].file, sizeof ui_app.pads.pad[2].file, "kick");
    ev_tap(KEY16(2));
    click(); click();
}

TEST(chroma_is_a_layout_of_the_pads_alone) {
    chroma();
    CHECK_EQ(ui_app.layout[SEC_PADS], LAY_CHROMA);
    CHECK_EQ(ui_app.ui.hdr_keys, LAY_CHROMA);
    CHECK_STR(ui_app.popup.info.text, "CHROMA");
    click(); click();                                                          // past the punch keys
    CHECK_EQ(ui_app.layout[SEC_PADS], LAY_PLAY);
    shift_f(0); click(); click();                                              // the synth: notes, steps, notes
    CHECK_EQ(ui_app.layout[SEC_SYNTH], LAY_PLAY);
    static char txt[STORAGE_FILE_MAX];
    sec_map_t m = ui_app.secmap, back;
    CHECK(sections_layout_toggle(&m, SEC_PADS, LAY_STEPS));                    // PADS with its keys and chromatic mode only: kept
    sections_to_text(&m, txt, sizeof txt);
    CHECK(strstr(txt, "layouts pads play chroma"));
    CHECK(sections_from_text(&back, txt));
    CHECK_EQ(back.layouts[SEC_PADS], m.layouts[SEC_PADS]);
    CHECK(sections_from_text(&back, "sections\nlayouts synth play chroma\n"));
    CHECK_EQ(back.layouts[SEC_SYNTH], 1 << LAY_PLAY);
    done();
}

TEST(chroma_keys_play_the_selected_pad_and_the_modifiers_keep_theirs) {
    chroma();
    const int pushes = ui_stub_pad_pushes;
    ev_press(KEY16(13));                                                       // bottom row, second key: one semitone up
    CHECK_EQ(ui_stub_pad_notes, 1);
    CHECK_EQ(ui_stub_last_pad, 2);
    CHECK_EQ(ui_stub_last_semis, 1);
    CHECK_EQ(ui_app.ui.pad_cur, 2);                                            // the pad stays selected
    ev_idle(5);
    CHECK_EQ(ui_stub_led[KEY16(12)].r, led_role_rgb(LR_ROOT, false).r);        // C
    CHECK_EQ(ui_stub_led[KEY16(13)].g, led_role_rgb(LR_SHARP, true).g);        // C#, held
    ev_release(KEY16(13));
    CHECK_EQ(ui_stub_note_offs, 1);
    CHECK_EQ(ui_stub_pad_pushes, pushes);

    with(CTL_BTN_2, KEY16(5));                                                 // Shift: that pad is the one played, no sound
    CHECK_EQ(ui_app.ui.pad_cur, 5);
    CHECK_EQ(ui_stub_pad_notes, 1);
    ev_tap(KEY16(0));
    CHECK_EQ(ui_stub_last_pad, 5);
    CHECK_EQ(ui_stub_last_semis, 12);                                          // the top row is the highest
    with(CTL_BTN_1, KEY16(2));                                                 // Mod: mutes the key's pad
    CHECK(ui_app.pads.pad[2].mute || pseq_pad_muted(&ui_app.pbank, 2, false));
    done();
}

TEST(chroma_follows_the_scale_and_shift_joystick_is_its_octave) {
    chroma();
    keyboard_set((scl_keys_t){2, 9, 0, SCL_STRAIGHT});                         // A minor, in key
    ev_tap(KEY16(12));
    CHECK_EQ(ui_stub_last_semis, -3);                                          // the lowest key: the A nearest the sample
    ev_tap(KEY16(13));
    CHECK_EQ(ui_stub_last_semis, -1);                                          // B
    ev_tap(KEY16(14));
    CHECK_EQ(ui_stub_last_semis, 0);                                           // C
    const int synth_octave = ui_app.in.octave;
    ev_press(CTL_BTN_2);
    ev_tap(CTL_JOY_UP);
    ev_release(CTL_BTN_2);
    CHECK_EQ(ui_app.chroma_oct, 1);
    CHECK_EQ(ui_app.in.octave, synth_octave);
    ev_tap(KEY16(12));
    CHECK_EQ(ui_stub_last_semis, 9);
    for (int i = 0; i < 9; i++) { ev_press(CTL_BTN_2); ev_tap(CTL_JOY_DOWN); ev_release(CTL_BTN_2); }
    CHECK_EQ(ui_app.chroma_oct, -4);
    done();
}

TEST(chroma_is_recorded_into_the_pattern_with_its_pitch) {
    chroma();
    pseq_pattern_t *p = &ui_app.pbank.pat[ui_app.pbank.cur];
    app_pseq_rec_set(&ui_app, true);
    ui_app.pads_run = true;
    ui_app.dirty = true;
    ev_idle(2);
    ui_stub_pseq_pos = 4; ui_stub_pseq_count = 4;
    ev_press(KEY16(15));                                                       // three semitones up
    ui_stub_pseq_pos = 6; ui_stub_pseq_count = 6;
    ev_release(KEY16(15));
    ui_stub_pseq_pos = 7; ui_stub_pseq_count = 7;
    ev_idle(2);
    const int at = pseq_find(p, 2, 4);
    CHECK(at >= 0);
    if (at >= 0) { CHECK_EQ(p->hit[at].pitch, 3); CHECK_EQ(p->hit[at].len + 1, 2); }
    ui_stub_pseq_pos = -1;
    done();
}

TEST(chroma_leaves_the_steps_screen_and_the_stopped_pads_keys_alone) {
    chroma();
    ev_tap(F(2));                                                              // STEPS: its keys are steps
    const int notes = ui_stub_pad_notes;
    ev_tap(KEY16(6));
    CHECK_EQ(ui_stub_pad_notes, notes);
    CHECK(pseq_find(&ui_app.pbank.pat[ui_app.pbank.cur], 2, 6) >= 0);
    ev_tap(F(0));                                                              // the grid again: notes
    ev_tap(KEY16(6));
    CHECK_EQ(ui_stub_pad_notes, notes + 1);
    done();
}
