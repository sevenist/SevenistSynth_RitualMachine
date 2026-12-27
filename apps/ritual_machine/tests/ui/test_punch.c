// Performing (ADR-067): the punch keys (a layout of the Pads section), the kit's quick page on their knobs, FX values on the kit's pages.
#include "ui_test.h"
#include "app/app_internal.h"
#include "core/pages.h"

extern int ui_stub_key_cols, ui_stub_punch, ui_stub_pad_pushes, ui_stub_pads_fx;

#define SHIFT CTL_BTN_2
#define F(k) CTL_KEY(0, (k))
#define KEY16(k) CTL_KEY(1 + (k) / 4, (k) % 4)

static void click(void) { ev_tap(CTL_ENC_A_SW); }
// The Pads section on the punch keys; chain A: a delay and a filter, chain B: a reverb, chain C: nothing.
static void punch(void) {
    ui_stub_key_cols = 4;
    ui_fresh();
    ui_app.sections = true;
    ev_idle(1);
    ev_press(SHIFT); ev_tap(F(SEC_PADS)); ev_release(SHIFT);
    rack_t *fx = &ui_app.pads.fx;
    while (fx->count) rack_delete(fx, 0);
    CHECK(rack_insert_row(fx, fx->count, 0, MOD_DELAY));
    CHECK(rack_insert_row(fx, fx->count, 0, MOD_FILTER));
    CHECK(rack_insert_row(fx, fx->count, 1, MOD_REVERB));
    click(); click(); click();
}
static void done(void) { ui_stub_key_cols = KEY_COLS; }
static void hold(control_id_t c) { ev_press(c); ev_idle(80); ev_release(c); }

TEST(punch_is_a_layout_of_the_pads) {
    punch();
    CHECK_EQ(ui_app.layout[SEC_PADS], LAY_PUNCH);
    CHECK_EQ(ui_app.ui.hdr_keys, LAY_PUNCH);
    CHECK_STR(ui_app.popup.info.text, "PUNCH");
    click();
    CHECK_EQ(ui_app.layout[SEC_PADS], LAY_PLAY);
    static char txt[STORAGE_FILE_MAX];
    sec_map_t m = ui_app.secmap, back;
    CHECK(sections_layout_toggle(&m, SEC_PADS, LAY_CHROMA));
    sections_to_text(&m, txt, sizeof txt);
    CHECK(strstr(txt, "layouts pads play steps punch"));
    CHECK(sections_from_text(&back, txt));
    CHECK_EQ(back.layouts[SEC_PADS], m.layouts[SEC_PADS]);
    CHECK(sections_from_text(&back, "sections\nlayouts synth play punch\n"));
    CHECK_EQ(back.layouts[SEC_SYNTH], 1 << LAY_PLAY);                                  // the synth has no punch keys
    done();
}

TEST(punch_a_tap_switches_a_module_and_a_hold_lasts_until_the_release) {
    punch();
    const int pushes = ui_stub_pad_pushes;
    ev_tap(KEY16(0));
    CHECK_EQ(ui_stub_punch, 1 << 0);                                                   // A1 out
    ev_tap(KEY16(4));
    CHECK_EQ(ui_stub_punch, 1 << 0 | 1 << 4);                                          // B1 too
    ev_tap(KEY16(0)); ev_tap(KEY16(4));
    CHECK_EQ(ui_stub_punch, 0);
    ev_press(KEY16(1));
    CHECK_EQ(ui_stub_punch, 1 << 1);                                                   // at once
    ev_idle(80);
    ev_release(KEY16(1));
    CHECK_EQ(ui_stub_punch, 0);                                                        // held: back with the release
    ev_tap(KEY16(1));
    hold(KEY16(1));                                                                    // held on one that is out: in for the hold
    CHECK_EQ(ui_stub_punch, 1 << 1);
    ev_tap(KEY16(1));
    ev_tap(KEY16(2)); ev_tap(KEY16(8));                                                // no module there: nothing
    CHECK_EQ(ui_stub_punch, 0);
    CHECK_EQ(ui_app.punch, 0);
    CHECK_EQ(ui_stub_pad_pushes, pushes);                                              // no pad played
    ev_press(SHIFT); ev_tap(KEY16(6)); ev_release(SHIFT);                              // Shift: still the pad keys
    CHECK_EQ(ui_app.ui.pad_cur, 6);
    CHECK_EQ(ui_stub_punch, 0);
    done();
}

TEST(punch_the_fourth_row_switches_whole_chains) {
    punch();
    ev_tap(KEY16(12));
    CHECK_EQ(ui_stub_punch, 0x00F);
    ev_tap(KEY16(0));                                                                  // a module of a chain that is out: its own switch
    CHECK_EQ(ui_stub_punch, 0x00F);
    ev_tap(KEY16(12));
    CHECK_EQ(ui_stub_punch, 1 << 0);                                                   // ... shows when the chain is back
    ev_tap(KEY16(0));
    ev_tap(KEY16(14));                                                                 // chain C has nothing
    CHECK_EQ(ui_stub_punch, 0);
    ev_tap(KEY16(13));
    ev_tap(KEY16(15));                                                                 // all: what is still in goes
    CHECK_EQ(ui_stub_punch, 0x0FF);
    ev_tap(KEY16(15));                                                                 // and all come back
    CHECK_EQ(ui_stub_punch, 0);
    ev_tap(KEY16(13));
    hold(KEY16(15));
    CHECK_EQ(ui_stub_punch, 0x0F0);                                                    // as before the hold
    done();
}

TEST(punch_a_module_gone_or_another_song_leaves_nothing_switched_out) {
    punch();
    ev_tap(KEY16(1));
    CHECK_EQ(ui_stub_punch, 1 << 1);
    rack_delete(&ui_app.pads.fx, 1);                                                   // chain A's filter
    app_fx_changed(&ui_app);
    CHECK_EQ(ui_stub_punch, 0);
    ev_tap(KEY16(0));
    app_punch_clear(&ui_app);
    CHECK_EQ(ui_stub_punch, 0);
    CHECK_EQ(ui_app.punch, 0);
    done();
}

TEST(punch_the_knobs_play_the_kits_quick_page) {
    punch();
    ui_app.rack.cfg.knob_mode = 1;                                                     // Direct
    rack_t *fx = &ui_app.pads.fx;
    const uint8_t id = (uint8_t)fx->slot[0].id;                                        // the delay
    CHECK(qpage_add(&ui_app.ui.qp_kit, 0, (ctl_target_t){QP_KIND_PFX, id, 0}));
    ev_idle(1);
    const float was = fx->slot[0].v[0];
    const int sent = ui_stub_pads_fx;
    ev_knob(CTL_COL_KNOB_0, 0);
    ev_knob(CTL_COL_KNOB_0, INPUT_VALUE_MAX);
    CHECK(fx->slot[0].v[0] != was);
    CHECK(ui_stub_pads_fx > sent);                                                     // the engine got the chains
    CHECK_EQ(ui_app.ui.qp_open, 0);                                                    // the punch screen stays
    static char txt[2048];
    const int n = qpages_to_text(&ui_app.ui.qp_kit, txt, sizeof txt, 0);
    char line[24];
    snprintf(line, sizeof line, "page 1 pfx %d 0", id);
    CHECK(n > 0 && strstr(txt, line));
    qpages_t read = {0};
    CHECK(qpages_from_line(&read, line));
    CHECK(read.n[0] == 1 && read.item[0][0].kind == QP_KIND_PFX && read.item[0][0].id == id);
    done();
}

TEST(punch_a_knob_steps_through_a_value_with_choices) {
    punch();
    rack_t *fx = &ui_app.pads.fx;
    while (fx->count) rack_delete(fx, 0);
    CHECK(rack_insert_row(fx, 0, 0, MOD_SAT));
    CHECK(qpage_add(&ui_app.ui.qp_kit, 0, (ctl_target_t){QP_KIND_PFX, (uint8_t)fx->slot[0].id, MP_SA_MODE}));
    ev_idle(1);
    ui_app.rack.cfg.knob_mode = 0;                                                     // Catch
    CHECK_EQ((int)fx->slot[0].v[MP_SA_MODE], 1);                                       // Clip
    ev_knob(CTL_COL_KNOB_0, 0);                                                        // below it: not caught yet
    CHECK_EQ((int)fx->slot[0].v[MP_SA_MODE], 1);
    ev_knob(CTL_COL_KNOB_0, INPUT_VALUE_MAX);                                          // across it: caught
    CHECK_EQ((int)fx->slot[0].v[MP_SA_MODE], 13);                                      // Wrap, the last one
    CHECK_STR(ui_app.popup.info.title, "A1 Mod");
    done();
}
