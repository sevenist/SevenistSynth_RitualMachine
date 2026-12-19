// The quick pages (ADR-065: core/pages.c, scr_qpage.c, app/app_qpage.c): their lists and text, adding with Mod + push, K1..K4's catch.
#include "ui_test.h"
#include "app/app_internal.h"
#include "core/patch.h"

extern int ui_stub_key_cols;

#define F(k) CTL_KEY(0, (k))
#define KNOB(f) ((int)((f) * INPUT_VALUE_MAX))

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
static void mod_push(void) { with(CTL_BTN_1, CTL_ENC_B_SW); }
static void confirm(void)  { ev_tap(CTL_ENC_B_SW); }

static const ctl_target_t vol = {MACRO_CFG, 0, CFGP_VOLUME};
static float vol_norm(void) { return synth_ui_target_norm(&ui_app.params, &ui_app.seq, &ui_app.rack, &vol); }

TEST(pages_hold_eight_values_once_each_and_keep_their_order) {
    qpages_t q = {{0}};
    for (int i = 0; i < 9; i++) CHECK_EQ(qpage_add(&q, 0, (ctl_target_t){MACRO_GLOBAL, 0, (uint16_t)i}), i < QPAGE_ITEMS);
    CHECK_EQ(qpage_add(&q, 1, (ctl_target_t){MACRO_GLOBAL, 0, 1}), 1);
    CHECK_EQ(qpage_add(&q, 1, (ctl_target_t){MACRO_GLOBAL, 0, 1}), 0);
    qpage_remove(&q, 0, 0);
    CHECK_EQ(q.n[0], 7);
    CHECK_EQ(q.item[0][0].prm, 1);
    CHECK_EQ(qpage_move(&q, 0, 0, 1), 1);
    CHECK_EQ(q.item[0][0].prm, 2);
    CHECK_EQ(qpage_move(&q, 0, 0, -1), 0);
}

TEST(pages_are_written_and_read_back_of_every_kind) {
    qpages_t q = {{0}}, b = {{0}};
    const ctl_target_t all[] = {{MACRO_MODULE, 3, 1}, {MACRO_CFG, 0, CFGP_VOLUME}, {MACRO_SEQ, 0, SQP_SWING}, {QP_KIND_PAD, 17, PADP_LEVEL},
                                {QP_KIND_PSEQ, 0, PSP_SWING}, {MACRO_MACRO, 0, 2}};
    for (int i = 0; i < 6; i++) qpage_add(&q, i % 3, all[i]);
    char t[512];
    qpages_to_text(&q, t, sizeof t, 0);
    for (const char *line = t; line && *line; line = strchr(line, '\n'), line = line ? line + 1 : NULL) CHECK(qpages_from_line(&b, line));
    CHECK_EQ(memcmp(&q, &b, sizeof q), 0);
}

TEST(pages_go_with_the_sound) {
    hwv2();
    qpage_add(&ui_app.ui.qp_sound, 1, vol);
    static char t[STORAGE_FILE_MAX];
    CHECK(patch_to_text(&ui_app.rack, &ui_app.params, &ui_app.ui, false, NULL, false, t, sizeof t) > 0);
    const uint32_t h = patch_hash(&ui_app.rack, &ui_app.params, &ui_app.ui);
    memset(&ui_app.ui.qp_sound, 0, sizeof ui_app.ui.qp_sound);
    CHECK(patch_hash(&ui_app.rack, &ui_app.params, &ui_app.ui) != h);
    CHECK(patch_from_text(&ui_app.rack, &ui_app.params, &ui_app.ui, NULL, NULL, t));
    CHECK_EQ(ui_app.ui.qp_sound.n[1], 1);
    synth_ui_sound_new(&ui_app.ui, &ui_app.rack);                              // a new sound: no pages
    CHECK_EQ(ui_app.ui.qp_sound.n[1], 0);
    done();
}

TEST(pages_mod_f_opens_them_and_back_leaves_for_the_sections_screen) {
    hwv2();
    ev_tap(F(1));
    mod_f(1); CHECK_EQ(ui_app.ui.qp_open, 2);
    CHECK_EQ(ui_app.ui.hdr_tab_on, -1);
    ev_turn(CTL_ENC_A, 1); CHECK_EQ(ui_app.ui.qp_open, 3);                     // encoder A: the next page
    ev_turn(CTL_ENC_A, 1); CHECK_EQ(ui_app.ui.qp_open, 1);
    ev_tap(CTL_BTN_3); CHECK_EQ(ui_app.ui.qp_open, 0);
    CHECK_EQ(synth_ui_where(&ui_app.ui, &ui_app.rack), SYNTH_GO_RACK);
    mod_f(0); ev_tap(F(1)); CHECK_EQ(ui_app.ui.qp_open, 0);                    // an F key leaves it
    shift_f(1); mod_f(0); CHECK_EQ(ui_app.ui.qp_open, 4);                      // PADS: the kit's
    CHECK(!strcmp(ui_app.ui.hdr_sec, "PAD"));
    shift_f(0); CHECK_EQ(ui_app.ui.qp_open, 0);
    shift_f(1); CHECK_EQ(ui_app.ui.qp_open, 4);                                // the section comes back onto it
    done();
}

TEST(pages_perform_has_the_first_sound_and_kit_pages_on_f3_and_f4) {
    hwv2();
    shift_f(2);
    ev_tap(F(2)); CHECK_EQ(ui_app.ui.qp_open, 1); CHECK(!strcmp(ui_app.ui.hdr_sec, "PRF")); CHECK_EQ(ui_app.ui.hdr_tab_on, 2);
    ev_tap(F(3)); CHECK_EQ(ui_app.ui.qp_open, 4); CHECK_EQ(ui_app.section, SECTION_SYNTH); CHECK_EQ(ui_app.ui.hdr_tab_on, 3);
    ev_tap(F(0)); CHECK_EQ(synth_ui_where(&ui_app.ui, &ui_app.rack), SYNTH_GO_MACROS);
    done();
}

TEST(pages_mod_push_adds_the_value_under_the_cursor) {
    hwv2();
    ev_tap(F(1));                                                              // SOUND: the cursor on a live setting
    macro_t m;
    int row = 0;
    for (int r = 1; r < 20 && !row; r++) { ui_app.ui.row = r; if (synth_ui_target_at_cursor(&ui_app.ui, &ui_app.rack, &m) && m.prm == CFGP_VOLUME) row = r; }
    CHECK(row > 0);
    mod_push();
    CHECK(popup_modal(&ui_app.popup));
    confirm();
    CHECK(!popup_modal(&ui_app.popup));
    CHECK_EQ(ui_app.ui.qp_sound.n[0], 1);
    CHECK_EQ(ui_app.ui.qp_sound.item[0][0].prm, CFGP_VOLUME);
    done();
}

TEST(pages_a_knob_catches_its_value_then_drives_it) {
    hwv2();
    ui_app.rack.cfg.knob_mode = 0;
    qpage_add(&ui_app.ui.qp_sound, 0, vol);
    mod_f(0);
    const float was = vol_norm();
    CHECK(was > 0.2f && was < 0.8f);
    ev_knob(CTL_COL_KNOB_0, KNOB(0.0f));                                       // below it: nothing moves
    CHECK(vol_norm() == was);
    ev_knob(CTL_COL_KNOB_0, KNOB(1.0f));                                       // across it: caught
    CHECK(vol_norm() > 0.99f);
    ev_knob(CTL_COL_KNOB_0, KNOB(0.5f));
    CHECK(vol_norm() > 0.45f && vol_norm() < 0.55f);
    ev_turn(CTL_ENC_B, 2);                                                     // changed by hand: the knob has to catch again
    const float by_hand = vol_norm();
    ev_knob(CTL_COL_KNOB_0, KNOB(0.1f));
    CHECK(vol_norm() == by_hand);
    ev_knob(CTL_COL_KNOB_1, KNOB(0.9f));                                       // an empty tile's knob: nothing
    CHECK(vol_norm() == by_hand);
    done();
}

TEST(pages_direct_knobs_set_at_once_and_follow_the_half_under_the_cursor) {
    hwv2();
    ui_app.rack.cfg.knob_mode = 1;
    for (int i = 0; i < 4; i++) qpage_add(&ui_app.ui.qp_sound, 0, (ctl_target_t){MACRO_SEQ, 0, (uint16_t)i});
    qpage_add(&ui_app.ui.qp_sound, 0, vol);                                    // the second half's first
    mod_f(0);
    ev_tap(CTL_JOY_DOWN); ev_tap(CTL_JOY_DOWN);
    CHECK_EQ(ui_app.ui.qp_sel, 4);
    ev_knob(CTL_COL_KNOB_0, KNOB(0.25f));
    CHECK(vol_norm() > 0.2f && vol_norm() < 0.3f);
    done();
}

TEST(pages_a_tiles_menu_removes_it) {
    hwv2();
    qpage_add(&ui_app.ui.qp_sound, 0, vol);
    mod_f(0);
    mod_push();
    CHECK(popup_modal(&ui_app.popup));
    confirm();
    CHECK_EQ(ui_app.ui.qp_sound.n[0], 0);
    ev_tap(CTL_JOY_SW);                                                        // the "+": it says how to add
    CHECK(popup_info_showing(&ui_app.popup));
    done();
}

TEST(pages_a_pads_level_goes_on_the_kits_page_and_is_saved_with_the_pads) {
    ui_stub_ramcard(true);
    hwv2();
    shift_f(1);
    ev_tap(CTL_JOY_SW);                                                        // the selected pad's editor, then TONE: Level is its first row
    CHECK(ui_app.ui.pad_edit);
    ui_app.ui.pad_page = 1; ui_app.ui.pad_row = 1;
    mod_push();
    CHECK(popup_modal(&ui_app.popup));
    confirm();
    CHECK_EQ(ui_app.ui.qp_kit.n[0], 1);
    CHECK_EQ(ui_app.ui.qp_kit.item[0][0].kind, QP_KIND_PAD);
    mod_f(0);
    ui_app.rack.cfg.knob_mode = 1;
    ev_knob(CTL_COL_KNOB_0, KNOB(0.3f));
    CHECK(ui_app.pads.pad[ui_app.ui.qp_kit.item[0][0].id].level >= 29 && ui_app.pads.pad[ui_app.ui.qp_kit.item[0][0].id].level <= 31);
    ev_idle(400);                                                              // pads.cfg is written ...
    memset(&ui_app.ui.qp_kit, 0, sizeof ui_app.ui.qp_kit);
    CHECK(persist_load(&ui_app.keep, KEEP_PADS));                              // ... and read back with the page
    CHECK_EQ(ui_app.ui.qp_kit.n[0], 1);
    ui_stub_ramcard(false);
    done();
}
