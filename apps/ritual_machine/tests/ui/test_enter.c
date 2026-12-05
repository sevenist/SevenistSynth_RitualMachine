// Push = Enter on a value (apps/ritual_machine/docs/DESIGN.md ADR-046 phase 2): on a node page (scr_node.c; the main view's pages until
// 2026-11-27) a push latches a value (never "right"), up / down then step it by four, a push or Back releases it; a two-state row flips
// (the PATTERNS page's Chain: core/ui_input.c page_enter); encoder A's move releases.
#include "ui_test.h"

static float pw(void) { return ui_app.rack.slot[0].v[MP_OC_PW]; }      // OSC 1's row 2 (Timb / PW) on the startup rack

TEST(enter_latches_a_page_value_without_changing_it) {
    ui_fresh();
    synth_ui_t *ui = &ui_app.ui;
    const int row = ui_open_node_row(0, MP_OC_PW); CHECK(row > 0);
    const float v0 = pw();
    ev_tap(CTL_JOY_SW);
    CHECK(ui->latched);
    CHECK(pw() == v0);                                                  // (the push used to step the value up)
    ev_tap(CTL_JOY_SW);
    CHECK(!ui->latched);
    CHECK(pw() == v0);
}

TEST(enter_latched_up_down_step_by_four) {
    ui_fresh();
    synth_ui_t *ui = &ui_app.ui;
    const int row = ui_open_node_row(0, MP_OC_PW); CHECK(row > 0);
    const float v0 = pw();
    ev_tap(CTL_JOY_RIGHT);                                              // one step (no latch needed, as before)
    const float one = pw() - v0;
    CHECK(one > 0.0f);
    ev_tap(CTL_JOY_SW);
    ev_tap(CTL_JOY_UP);                                                 // latched: up = four steps, the focus stays
    CHECK_EQ(ui->row, row);
    CHECK(pw() - v0 > 4.5f * one && pw() - v0 < 5.5f * one);
    ev_tap(CTL_JOY_DOWN);
    CHECK(pw() - v0 > 0.5f * one && pw() - v0 < 1.5f * one);
    ev_tap(CTL_BTN_2);                                                  // Back releases, nothing else
    CHECK(!ui->latched);
    CHECK_EQ(ui->row, row);
    ev_tap(CTL_JOY_DOWN);                                               // released: down moves the focus again
    CHECK_EQ(ui->row, row + 1);
}

TEST(enter_released_by_another_row_or_page) {
    ui_fresh();
    synth_ui_t *ui = &ui_app.ui;
    const int row = ui_open_node_row(0, MP_OC_PW); CHECK(row > 0);
    ev_tap(CTL_JOY_SW);
    CHECK(ui->latched);
    ev_turn(CTL_ENC_A, 1);                                              // encoder A: the next row
    CHECK(!ui->latched);
    CHECK_EQ(ui->row, row + 1);
}

TEST(enter_short_push_latches_held_push_binds_the_joystick) {
    ui_fresh();
    synth_ui_t *ui = &ui_app.ui;
    const int row = ui_open_node_row(0, MP_OC_PW); CHECK(row > 0);
    ev_press(CTL_JOY_SW);
    CHECK(!ui->latched);                                                // a parameter row: it waits for the release
    ev_release(CTL_JOY_SW);
    CHECK(ui->latched);
    CHECK_EQ(ui->joy[0].t.kind, MACRO_NONE);                            // not bound
    ev_tap(CTL_JOY_SW);                                                 // released
    ev_press(CTL_JOY_SW);
    ev_idle(60);                                                        // held: bound to X, nothing latched
    ev_release(CTL_JOY_SW);
    CHECK(!ui->latched);
    CHECK(ui->joy[0].t.kind != MACRO_NONE);
    CHECK_STR(ui_app.popup.info.title, "JOY");
}

TEST(enter_flips_a_two_state_row) {
    ui_fresh();
    synth_ui_t *ui = &ui_app.ui;
    ui->in_rack = false; ui->page = ui_find_page(GLOBAL_PAGE, 9);                            // PATTERNS (GP_SEQ_PAT)
    CHECK(ui->page >= 0);
    CHECK(ui_app.ui.bank != NULL);
    ui->row = PAT_ROW_CHAIN;
    const int was = ui_app.ui.bank->chain_on;
    ev_tap(CTL_JOY_SW);
    CHECK_EQ(ui_app.ui.bank->chain_on, !was);
    CHECK(!ui->latched);
}

// The user, 2026-12-05: left / right on a Sampler's File only go through the samples already in use; a push opens the sample browser,
// the highlighted file plays on the sampler, a push keeps it, Back puts the sampler's own back.
TEST(a_push_on_a_samplers_file_opens_the_browser) {
    ui_fresh();
    synth_ui_t *ui = &ui_app.ui;
    rack_t *r = &ui_app.rack;
    CHECK(rack_insert(r, r->count, MOD_SAMPLER));
    const int sm = r->count - 1;
    r->slot[sm].v[MP_SM_FILE] = 1;                                      // demo0
    r->slot[sm].v[MP_SM_SLICE] = 1;
    synth_ui_rebuild_pages(ui, r);
    CHECK(ui_open_node_row(sm, MP_SM_FILE) > 0);
    ev_tap(CTL_JOY_RIGHT);                                              // right: the next file, no browser
    CHECK_EQ((int)r->slot[sm].v[MP_SM_FILE], 2);
    CHECK(!ui->br_open);
    r->slot[sm].v[MP_SM_SLICE] = 1;
    ev_tap(CTL_JOY_SW);                                                 // a push: the browser, on the sampler's file
    CHECK_EQ(ui->br_open, BROWSE_SAMPLER);
    CHECK(!ui->latched);
    CHECK_EQ(ui->br_cur, 2);                                            // kit/ demo0 demo1
    ev_turn(CTL_ENC_A, 1);                                              // demo2: once it rests, on the sampler (the keys play it)
    ev_idle(30);
    CHECK_EQ((int)r->slot[sm].v[MP_SM_FILE], 3);
    CHECK_EQ((int)r->slot[sm].v[MP_SM_SLICE], 0);
    ev_tap(CTL_BTN_2);                                                  // Back: the sampler as it was
    CHECK(!ui->br_open);
    CHECK_EQ((int)r->slot[sm].v[MP_SM_FILE], 2);
    CHECK_EQ((int)r->slot[sm].v[MP_SM_SLICE], 1);
    ev_tap(CTL_JOY_SW);
    ev_turn(CTL_ENC_A, -1);                                             // demo0, chosen before it rested
    ev_tap(CTL_JOY_SW);
    CHECK(!ui->br_open);
    CHECK_EQ((int)r->slot[sm].v[MP_SM_FILE], 1);
    CHECK_EQ((int)r->slot[sm].v[MP_SM_SLICE], 0);
    CHECK_EQ(ui->map_at, sm + 1);                                       // back on its node page
}

// The user, 2026-12-05: outside the Pads a sample could not be heard from the browser. Encoder A's push plays the highlighted one on its own;
// a move, or the browser closing, stops it.
extern int ui_stub_preview, ui_stub_previews;
TEST(encoder_a_push_in_the_browser_plays_the_sample_on_its_own) {
    ui_fresh();
    synth_ui_t *ui = &ui_app.ui;
    rack_t *r = &ui_app.rack;
    CHECK(rack_insert(r, r->count, MOD_SAMPLER));
    const int sm = r->count - 1;
    r->slot[sm].v[MP_SM_FILE] = 1;
    synth_ui_rebuild_pages(ui, r);
    CHECK(ui_open_node_row(sm, MP_SM_FILE) > 0);
    ev_tap(CTL_JOY_SW);                                                 // the browser, on demo0
    CHECK_EQ(ui->br_open, BROWSE_SAMPLER);
    const int n = ui_stub_previews;
    ev_tap(CTL_ENC_A_SW);                                               // listen
    CHECK_EQ(ui_stub_previews, n + 1);
    CHECK(ui_stub_preview >= 0);
    CHECK_EQ(ui->br_open, BROWSE_SAMPLER);                              // (still browsing)
    ev_turn(CTL_ENC_A, 1);                                              // a move: it stops
    CHECK_EQ(ui_stub_preview, -1);
    ev_tap(CTL_ENC_A_SW);
    CHECK(ui_stub_preview >= 0);
    ev_tap(CTL_BTN_2);                                                  // Back: stopped too
    CHECK(!ui->br_open);
    CHECK_EQ(ui_stub_preview, -1);
}
