// The joystick as an XY pad on the pads (ADR-074): the kit's own two bindings, a pad's value, an FX value, the engine told, Steps left out.
#include "ui_test.h"
#include "app/app_internal.h"
#include "core/pad_seq.h"
#include "core/curves.h"

extern int ui_stub_pad_sets, ui_stub_pads_fx, ui_stub_key_cols;
#define SHIFT CTL_BTN_3

static void pads_section(void) { ui_fresh(); app_set_section(&ui_app, true); ev_idle(1); }
static void xy_toggle(void) { ev_press(SHIFT); ev_tap(CTL_JOY_SW); ev_release(SHIFT); }
static float norm_of(ctl_target_t t) { return qpage_ui_norm(&ui_app.ui, &ui_app.params, &ui_app.seq, &ui_app.rack, &t); }
static const ctl_target_t PAD0_LEVEL = {QP_KIND_PAD, 0, PADP_LEVEL};

TEST(padsjoy_the_sound_and_the_kit_have_their_own_two_bindings) {
    ui_fresh();
    const macro_t vol = {MACRO_CFG, 0, CFGP_VOLUME};
    ui_app.ui.joy[0] = ctl_map_plain(vol);
    app_set_section(&ui_app, true);                                    // the kit's: none yet, the sound's are kept
    CHECK_EQ(ui_app.ui.joy[0].t.kind, MACRO_NONE);
    CHECK(ui_app.ui.joy_kit);
    ui_app.ui.joy[1] = ctl_map_plain(PAD0_LEVEL);
    app_set_section(&ui_app, false);
    CHECK_EQ(ui_app.ui.joy[0].t.kind, MACRO_CFG);
    CHECK_EQ(ui_app.ui.joy[1].t.kind, MACRO_NONE);
    CHECK_EQ(synth_ui_joy_get(&ui_app.ui, true)[1].t.kind, QP_KIND_PAD);       // (wherever they are now)
    CHECK_EQ(synth_ui_joy_get(&ui_app.ui, false)[0].t.kind, MACRO_CFG);
    CHECK(!ui_app.ui.joy_kit);
}

TEST(padsjoy_a_kit_binding_is_written_and_read_as_text) {
    const mapping_t pad = ctl_map_plain((ctl_target_t){QP_KIND_PAD, 5, PADP_PAN}), fx = ctl_map_plain((ctl_target_t){QP_KIND_PFX, 3, 2}),
                    sq = ctl_map_plain((ctl_target_t){QP_KIND_PSEQ, 0, PSP_SWING});
    const mapping_t all[3] = {pad, fx, sq};
    for (int i = 0; i < 3; i++) {
        char t[64];
        mapping_t back;
        CHECK(mapping_to_text(&all[i], t, sizeof t) > 0);
        CHECK(mapping_parse(t, &back));
        CHECK(back.t.kind == all[i].t.kind && back.t.id == all[i].t.id && back.t.prm == all[i].t.prm);
    }
}

TEST(padsjoy_the_stick_moves_a_pads_value_and_springs_back) {
    pads_section();
    ui_app.ui.joy[0] = ctl_map_plain(PAD0_LEVEL);
    const float before = norm_of(PAD0_LEVEL);
    xy_toggle();
    CHECK(ui_app.ui.joy_xy);
    const int sets = ui_stub_pad_sets;
    ev_knob(CTL_JOY_X, 0);                                             // left: below where it was
    CHECK(norm_of(PAD0_LEVEL) < before);
    CHECK(ui_stub_pad_sets > sets);                                    // the engine was told
    ev_knob(CTL_JOY_X, INPUT_VALUE_MAX);
    CHECK(norm_of(PAD0_LEVEL) > before);
    ev_knob(CTL_JOY_X, INPUT_AXIS_CENTER);                             // let go: the value it had
    CHECK(norm_of(PAD0_LEVEL) > before - 0.01f && norm_of(PAD0_LEVEL) < before + 0.01f);
    xy_toggle();
    CHECK(!ui_app.ui.joy_xy);
}

TEST(padsjoy_the_stick_moves_an_fx_value_and_the_engine_is_told) {
    pads_section();
    rack_t *fx = &ui_app.pads.fx;
    while (fx->count) rack_delete(fx, 0);
    CHECK(rack_insert_row(fx, fx->count, 0, MOD_FILTER));
    const ctl_target_t cut = {QP_KIND_PFX, (uint8_t)fx->slot[0].id, 0};
    ui_app.ui.joy[1] = ctl_map_plain(cut);
    const float before = norm_of(cut);
    xy_toggle();
    const int sets = ui_stub_pads_fx;
    ev_knob(CTL_JOY_Y, 0);                                             // (a low Y value is up)
    CHECK(norm_of(cut) > before || before >= 0.99f);
    CHECK(ui_stub_pads_fx > sets);
    ev_knob(CTL_JOY_Y, INPUT_AXIS_CENTER);
    CHECK(norm_of(cut) > before - 0.01f && norm_of(cut) < before + 0.01f);
}

TEST(padsjoy_leaving_the_section_puts_the_values_back_and_ends_xy) {
    pads_section();
    ui_app.ui.joy[0] = ctl_map_plain(PAD0_LEVEL);
    const float before = norm_of(PAD0_LEVEL);
    xy_toggle();
    ev_knob(CTL_JOY_X, INPUT_VALUE_MAX);
    CHECK(norm_of(PAD0_LEVEL) > before);
    app_set_section(&ui_app, false);
    CHECK(!ui_app.ui.joy_xy);
    CHECK(norm_of(PAD0_LEVEL) > before - 0.01f && norm_of(PAD0_LEVEL) < before + 0.01f);
}

TEST(padsjoy_a_value_of_the_pad_editor_binds_on_a_held_push_but_not_the_patterns_steps) {
    pads_section();
    ui_app.ui.pad_edit = true;                                         // the pad editor, PLAY
    ui_app.ui.pad_page = 0;
    ctl_target_t t = {0, 0, 0};
    int row = 0;
    for (int r = 1; r < 30 && !row; r++) { ui_app.ui.pad_row = (uint8_t)r; if (pads_ui_target_at_cursor(&ui_app.ui, &t) && t.kind == QP_KIND_PAD) row = r; }
    CHECK(row > 0);
    ev_press(CTL_JOY_SW); ev_idle(60); ev_release(CTL_JOY_SW);         // held: it binds
    CHECK(ui_app.ui.joy_kit);
    CHECK(ui_app.ui.joy[0].t.kind == QP_KIND_PAD && ui_app.ui.joy[0].t.prm == t.prm);
    CHECK_STR(ui_app.popup.info.title, "JOY");
    ui_app.ui.pad_edit = false;                                        // the pattern's settings
    app_pads_view_go(&ui_app, VIEW_SEQ);
    CHECK(ui_app.ui.pad_steps);
    ui_app.ui.pseq_setup = true;
    bool steps = false, swing = false;
    for (int r = 0; r < 12; r++) {
        ui_app.ui.pseq_row = (uint8_t)r;
        if (!pads_ui_target_at_cursor(&ui_app.ui, &t) || t.kind != QP_KIND_PSEQ) continue;
        int axis = 0;
        if (t.prm == PSP_STEPS) { steps = true; CHECK_EQ(synth_ui_joy_click(&ui_app.ui, &ui_app.rack, &axis), JOY_CLICK_NONE); }
        if (t.prm == PSP_SWING) { swing = true; CHECK_EQ(synth_ui_joy_click(&ui_app.ui, &ui_app.rack, &axis), JOY_CLICK_BOUND); }
    }
    CHECK(steps && swing);
}

/* ---------------- PADS 2's joystick tab, and Shift's header ---------------- */

static void hwv2(void) { ui_stub_key_cols = 4; ui_fresh(); ui_app.sections = true; ev_idle(1); }
static void done(void) { ui_stub_key_cols = KEY_COLS; }
#define F(k) CTL_KEY(0, (k))
static void shift_f(int k) { ev_press(CTL_BTN_2); ev_tap(F(k)); ev_release(CTL_BTN_2); }

TEST(padsjoy_pads2_f4_is_the_joystick_over_the_pads) {
    hwv2();
    shift_f(SEC_PADS2);                                                // the kit's first page
    CHECK_EQ(ui_app.ui.qp_open, 4);
    ev_tap(F(3));
    CHECK(ui_app.section == SECTION_PADS && ui_app.ui.in_rack);
    CHECK_EQ(synth_ui_where(&ui_app.ui, &ui_app.rack), SYNTH_GO_JOY);
    CHECK_STR(ui_app.ui.hdr_sec, "PA2");
    CHECK_EQ(ui_app.ui.hdr_tab_on, 3);
    CHECK(ui_app.ui.joy_kit);
    ev_tap(F(0));                                                      // the kit's pages again
    CHECK_EQ(ui_app.ui.qp_open, 4);
    shift_f(SEC_PADS); ev_tap(CTL_BTN_3);
    shift_f(SEC_PADS2);                                                // the section comes back onto what it was left on
    done();
}

TEST(padsjoy_shift_makes_the_tabs_the_sections_in_their_colours) {
    hwv2();
    ev_tap(F(1));
    CHECK_STR(ui_app.ui.hdr_tab[0], "MAP");
    CHECK(!ui_app.ui.hdr_shift);
    ev_press(CTL_BTN_2);
    CHECK(ui_app.ui.hdr_shift);
    CHECK_STR(ui_app.ui.hdr_tab[0], "SYNTH"); CHECK_STR(ui_app.ui.hdr_tab[1], "SYN2");
    CHECK_STR(ui_app.ui.hdr_tab[2], "PADS");  CHECK_STR(ui_app.ui.hdr_tab[3], "PAD2");
    CHECK_EQ(ui_app.ui.hdr_tab_on, 0);                                 // the section you are in
    for (int k = 0; k < 4; k++) CHECK_EQ(ui_app.ui.hdr_tab_sec[k], k);
    app_draw_frame(&ui_app);                                           // (drawn)
    ev_press(CTL_BTN_1);                                               // Shift + Mod: free, the screen's tabs again
    CHECK(!ui_app.ui.hdr_shift);
    ev_release(CTL_BTN_1);
    ev_release(CTL_BTN_2);
    CHECK(!ui_app.ui.hdr_shift);
    CHECK_STR(ui_app.ui.hdr_tab[0], "MAP");
    CHECK_EQ(ui_app.ui.hdr_tab_on, 1);
    ev_press(CTL_BTN_2); ev_tap(F(2)); ev_release(CTL_BTN_2);          // PADS: Shift shows PADS as the one you are in
    ev_press(CTL_BTN_2);
    CHECK_EQ(ui_app.ui.hdr_tab_on, 2);
    ev_release(CTL_BTN_2);
    done();
}
