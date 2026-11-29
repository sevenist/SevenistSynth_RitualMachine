// The Strings MULTI page (the user, 2026-11-29: "a single key can trigger up to 4 voices ... a table with 3 columns, pitch offset, detune
// offset, low pass offset; 3 lines are editable as the first one is the default voice"; then, on the board: "the table should be the way
// to edit, do not make a list of parameters"): on the voice node, after STRINGS. Vox, then the table: the joystick goes from cell to cell,
// push latches one. Saved in presets on a line of its own.
#include "ui_test.h"
#include "core/patch.h"
#include "core/ui_screen.h"

// The voice node on its MULTI page (the focus where the page opens: Vox).
static void multi_page(void) {
    int defs[UI_NODE_PAGES];
    const int n = ui_node_page_list(&ui_app.rack, NAV_VOICE, defs);
    int def = -1;
    for (int i = 0; i < n && def < 0; i++) {
        page_t p;
        ui_node_page(&ui_app.rack, NAV_VOICE, defs[i], &p);
        if (!strcmp(p.title, "MULTI")) def = defs[i];
    }
    CHECK(def >= 0);
    synth_ui_open_node(&ui_app.ui, &ui_app.rack, NAV_VOICE, def);
}

// The value the focus is on (as a knob or a macro would take it), -1: none.
static int focused_param(void) {
    macro_t t;
    return synth_ui_node_target(&ui_app.ui, &ui_app.rack, &t) && t.kind == MACRO_GLOBAL ? t.prm : -1;
}

TEST(strings_has_a_multi_page_after_its_first_and_it_has_no_rows) {
    ui_fresh();
    ui_set_type(SYNTH_STRINGS);
    int defs[UI_NODE_PAGES];
    ui_node_page_list(&ui_app.rack, NAV_VOICE, defs);
    page_t p;
    ui_node_page(&ui_app.rack, NAV_VOICE, defs[1], &p);
    CHECK_STR(p.title, "MULTI");
    CHECK_EQ(p.count, 0);                                                   // the table is the page
    CHECK(ui_app.params.str.voices == 1);                                   // one voice a key: the sound as before
    multi_page();
    CHECK_EQ(focused_param(), P_STR_VOX);
}

// Down from Vox: copy 2's Pit; right goes along the line and wraps at its end (no edit); down a line; push latches, then right steps the
// value; encoder B steps the focused one without a latch.
TEST(the_joystick_goes_through_the_table_and_a_push_edits_a_cell) {
    ui_fresh();
    ui_set_type(SYNTH_STRINGS);
    str_params_t *s = &ui_app.params.str;
    const str_params_t before = *s;
    multi_page();
    ev_tap(CTL_JOY_DOWN);
    CHECK_EQ(focused_param(), P_STR_C2_PIT);
    ev_tap(CTL_JOY_RIGHT);
    CHECK_EQ(focused_param(), P_STR_C2_DET);
    ev_tap(CTL_JOY_RIGHT);
    CHECK_EQ(focused_param(), P_STR_C2_LP);
    ev_tap(CTL_JOY_RIGHT);
    CHECK_EQ(focused_param(), P_STR_C2_PIT);                                // (wrapped)
    ev_tap(CTL_JOY_LEFT);
    CHECK_EQ(focused_param(), P_STR_C2_LP);
    CHECK(!memcmp(s, &before, sizeof before));                              // moving edits nothing
    ev_tap(CTL_JOY_DOWN);
    CHECK_EQ(focused_param(), P_STR_C3_LP);
    ev_tap(CTL_JOY_LEFT);
    ev_tap(CTL_JOY_LEFT);
    CHECK_EQ(focused_param(), P_STR_C3_PIT);
    ev_tap(CTL_JOY_SW);
    CHECK(ui_app.ui.latched);
    ev_tap(CTL_JOY_RIGHT);
    CHECK(s->cp_pit[1] == before.cp_pit[1] + 1);
    CHECK(s->cp_pit[0] == before.cp_pit[0] && s->cp_pit[2] == before.cp_pit[2]);   // the others as they were
    ev_tap(CTL_JOY_SW);
    CHECK(!ui_app.ui.latched);
    ev_tap(CTL_JOY_DOWN);
    CHECK_EQ(focused_param(), P_STR_C4_PIT);
    ev_turn(CTL_ENC_B, -1);
    CHECK(s->cp_pit[2] == before.cp_pit[2] - 1);
    ev_tap(CTL_JOY_UP); ev_tap(CTL_JOY_UP); ev_tap(CTL_JOY_UP);
    CHECK_EQ(focused_param(), P_STR_VOX);
    for (int i = 0; i < 6; i++) ev_tap(CTL_JOY_RIGHT);                      // Vox has no neighbour: left / right step it
    CHECK(s->voices == 4);                                                  // ... and it stops at 4
}

// The page draws on both screens, the whole table inside the screen.
TEST(the_multi_table_fits_the_screen) {
    ui_fresh();
    ui_set_type(SYNTH_STRINGS);
    multi_page();
    ui_app.params.str.lp_on = 0;                                            // (the LP column dim)
    ui_app.params.str.voices = 2;
    u8g2_t *g = ui_app.display;
    synth_ui_draw(&ui_app.ui, &ui_app.params, &ui_app.seq, &ui_app.rack, g);
    gui_style_t st;
    const int w = u8g2_GetDisplayWidth(g), h = u8g2_GetDisplayHeight(g) - (ui_legend_shown(&ui_app.ui, &ui_app.rack, false) ? ui_legend_h(g) : 0);
    gui_style_init(&st, w, h);
    gui_rect_t area = gui_inset(gui_rect(0, 0, w, h), st.margin);
    gui_take_top(&area, GUI_BAR_H);
    gui_rect_t rect[64];
    memset(rect, 0, sizeof rect);
    ui_layout_boxes(g, &st, area, scr_node_screen.el, scr_node_screen.n, rect);
    const gui_rect_t last = rect[scr_node_screen.n - 1];                   // copy 4's LP
    printf("    screen %d px: the table ends at %d, the area at %d\n", u8g2_GetDisplayHeight(g), last.y + last.h, area.y + area.h);
    CHECK(last.h > 0 && last.y + last.h <= area.y + area.h);
    CHECK(last.x + last.w <= area.x + area.w);
}

TEST(a_preset_keeps_the_multi_values_and_an_old_one_plays_one_voice_a_key) {
    ui_fresh();
    ui_set_type(SYNTH_STRINGS);
    str_params_t *s = &ui_app.params.str;
    s->voices = 3; s->cp_pit[1] = 7; s->cp_det[2] = -40; s->cp_lp[0] = -2.5f;
    static char txt[STORAGE_FILE_MAX];
    CHECK(patch_to_text(&ui_app.rack, &ui_app.params, &ui_app.ui, false, NULL, false, txt, sizeof txt) > 0);
    CHECK(strstr(txt, "\nmulti 3 ") != NULL);
    synth_params_default(&ui_app.params);
    CHECK(patch_from_text(&ui_app.rack, &ui_app.params, &ui_app.ui, NULL, NULL, txt));
    CHECK(s->voices == 3 && s->cp_pit[1] == 7 && s->cp_det[2] == -40 && s->cp_lp[0] == -2.5f);
    char *m = strstr(txt, "\nmulti ");                                      // a file from before MULTI: one voice a key
    CHECK(m != NULL);
    if (m) m[1] = '#';
    s->voices = 3;
    CHECK(patch_from_text(&ui_app.rack, &ui_app.params, &ui_app.ui, NULL, NULL, txt));
    CHECK(s->voices == 1);
}
