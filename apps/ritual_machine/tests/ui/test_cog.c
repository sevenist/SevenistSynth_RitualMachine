// A module's hidden settings: the last page of its node page, SET (ui_pages.c mod_hidden, scr_node.c; they were behind the cog of the
// EDIT view's first page until 2026-11-27), then Reset; and the value reset.
#include "ui_test.h"

static int slot_of(module_type_t t) { for (int i = 0; i < ui_app.rack.count; i++) if (ui_app.rack.slot[i].type == t) return i; return -1; }

TEST(set_page_holds_the_hidden_settings_then_reset) {
    ui_fresh();
    const int osc = slot_of(MOD_OSC);                          // the startup rack's oscillator
    CHECK(osc >= 0);
    int defs[UI_NODE_PAGES];
    const int n = ui_module_page_list(&ui_app.rack, osc, defs);
    CHECK(n >= 2 && defs[n - 1] == UI_PAGE_SET);
    page_t pg;
    ui_module_page(&ui_app.rack, osc, UI_PAGE_SET, &pg);
    CHECK_EQ(pg.count, 4);
    CHECK_EQ(pg.params[0], MP_OC_QUAL);
    CHECK_EQ(pg.params[1], MP_OC_MUTE);
    CHECK_EQ(pg.params[2], MP_OC_HARM);                       // the MI models' third control
    CHECK_EQ(pg.params[3], PRM_RESET);                        // then Reset (ADR-046 phase 5)
    ui_module_page(&ui_app.rack, osc, 1, &pg);                 // OSC TUNE: Crs, Fine, Qnt (Q is on SET)
    CHECK_EQ(pg.count, 3);
    CHECK_EQ(pg.params[2], MP_OC_PSNAP);
    for (int k = 0; k < n - 1; k++) {                          // the hidden settings are on no other page
        ui_module_page(&ui_app.rack, osc, defs[k], &pg);
        for (int i = 0; i < pg.count; i++) CHECK(pg.params[i] != MP_OC_MUTE);
    }
    const int eg = slot_of(MOD_EG);                            // no SET where the first page is drawn by hand
    if (eg >= 0) { const int m = ui_module_page_list(&ui_app.rack, eg, defs); CHECK(defs[m - 1] != UI_PAGE_SET); }
}

TEST(set_page_reset_asks_then_puts_every_value_of_the_module_back) {
    ui_fresh();
    const int fl = slot_of(MOD_FILTER);
    CHECK(fl >= 0);
    rack_slot_t *s = &ui_app.rack.slot[fl];
    rack_t fresh;                                              // what a new filter starts with
    rack_init_fx(&fresh);
    CHECK(rack_insert(&fresh, 0, MOD_FILTER));
    const float cut0 = fresh.slot[0].v[MP_FL_CUT], res0 = fresh.slot[0].v[MP_FL_RES];
    s->v[MP_FL_CUT] = cut0 * 0.25f; s->v[MP_FL_RES] = res0 + 1.0f;
    CHECK(synth_ui_open_node(&ui_app.ui, &ui_app.rack, fl, UI_PAGE_SET));
    page_t pg;
    ui_node_page_now(&pg);
    CHECK(pg.count == 3 && pg.params[0] == MP_FL_FMQ && pg.params[1] == MP_FL_CLIP && pg.params[2] == PRM_RESET);   // a filter's: FMq (its cost under audio-rate FM), Clip, Reset
    ui_app.ui.row = 5 + 2;
    ev_tap(CTL_JOY_SW);                                        // Reset: asked, No focused
    CHECK(popup_modal(&ui_app.popup));
    ev_tap(CTL_JOY_SW);
    CHECK(s->v[MP_FL_CUT] == cut0 * 0.25f);                    // No: nothing
    ev_tap(CTL_JOY_SW);
    ev_tap(CTL_JOY_LEFT);                                      // Yes
    ev_tap(CTL_JOY_SW);
    CHECK(s->v[MP_FL_CUT] == cut0 && s->v[MP_FL_RES] == res0);
    CHECK(!popup_modal(&ui_app.popup));
}

TEST(cog_reset_keeps_the_samplers_file) {
    rack_t r;
    rack_init_fx(&r);
    r.fx = false;
    CHECK(rack_insert(&r, 0, MOD_SAMPLER));
    r.slot[0].v[MP_SM_FILE] = 3; r.slot[0].v[MP_SM_LEVEL] = 0.1f;
    CHECK(rack_slot_reset(&r, 0));
    CHECK(r.slot[0].v[MP_SM_FILE] == 3 && r.slot[0].v[MP_SM_LEVEL] != 0.1f);
}

TEST(value_reset_on_shift_push_while_latched_and_as_a_mappable_action) {
    ui_fresh();
    synth_ui_t *ui = &ui_app.ui;
    const int fl = slot_of(MOD_FILTER);
    rack_slot_t *s = &ui_app.rack.slot[fl];
    rack_t fresh;
    rack_init_fx(&fresh);
    CHECK(rack_insert(&fresh, 0, MOD_FILTER));
    CHECK(ui_open_node_row(fl, MP_FL_CUT) > 0);                // the filter's node page, on its cutoff
    s->v[MP_FL_CUT] = fresh.slot[0].v[MP_FL_CUT] * 0.5f;
    ev_press(CTL_BTN_3); ev_tap(CTL_JOY_SW); ev_release(CTL_BTN_3);    // not latched: Shift + push is XY mode, as before
    CHECK(ui->joy_xy && s->v[MP_FL_CUT] != fresh.slot[0].v[MP_FL_CUT]);
    ev_press(CTL_BTN_3); ev_tap(CTL_JOY_SW); ev_release(CTL_BTN_3);
    CHECK(!ui->joy_xy);
    ev_tap(CTL_JOY_SW);                                                  // latched: the value's default
    CHECK(ui->latched);
    ev_press(CTL_BTN_3); ev_tap(CTL_JOY_SW); ev_release(CTL_BTN_3);
    CHECK(s->v[MP_FL_CUT] == fresh.slot[0].v[MP_FL_CUT] && ui->latched && !ui->joy_xy);
    ev_tap(CTL_JOY_SW);
    // the action Reset on a layer entry (Shift + a note key here): the focused value, latched or not
    const control_id_t k = (control_id_t)CTL_KEY(4, 7);
    modifiers_set(MODL_SHIFT, k, (mod_entry_t){ME_ACTION, ACT_VALUE_RESET, 0, {MACRO_NONE, 0, 0}});
    s->v[MP_FL_CUT] *= 0.5f;
    ev_press(CTL_BTN_3); ev_tap(k); ev_release(CTL_BTN_3);
    CHECK(s->v[MP_FL_CUT] == fresh.slot[0].v[MP_FL_CUT]);
    modifiers_reset();
}

// A compressor's sidechain (ADR-088): the key's high-pass is behind its cog; where the key comes from (a pads bus) only in the Pads FX chains, since
// the synth rack has the key as a cable (its second audio input, "key").
TEST(compressor_cog_holds_the_key_high_pass_and_the_pads_key_only_in_the_fx_chains) {
    rack_t fx;
    rack_init_fx(&fx);
    CHECK(fx.fx);
    CHECK(rack_insert(&fx, 0, MOD_COMP));
    page_t pg;
    ui_module_page(&fx, 0, UI_PAGE_SET, &pg);
    CHECK_EQ(pg.count, 3);
    CHECK_EQ(pg.params[0], MP_CP_KHP); CHECK_EQ(pg.params[1], MP_CP_KEY); CHECK_EQ(pg.params[2], PRM_RESET);
    rack_t r;
    rack_clear(&r);
    const int cp = rack_add(&r, MOD_COMP);
    CHECK(cp != RACK_NONE);
    ui_module_page(&r, cp, UI_PAGE_SET, &pg);
    CHECK_EQ(pg.count, 2);
    CHECK_EQ(pg.params[0], MP_CP_KHP); CHECK_EQ(pg.params[1], PRM_RESET);
    char v[16];
    r.slot[cp].v[MP_CP_KHP] = 3;
    rack_mparam_format(&r.slot[cp], MP_CP_KHP, v, sizeof v);
    CHECK_STR(v, "150Hz");
    fx.slot[0].v[MP_CP_KEY] = 2;
    rack_mparam_format(&fx.slot[0], MP_CP_KEY, v, sizeof v);
    CHECK_STR(v, "A");
    CHECK_EQ(rack_audio_inputs(MOD_COMP), 2);
    CHECK_EQ(rack_audio_inputs(MOD_FILTER), 1);
}
