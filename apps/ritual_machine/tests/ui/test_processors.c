// Slew, Math, Func and Range (MOD_SLEW "SL", MOD_MATH "MA", MOD_FUNC "FU", MOD_RANGE "RA"), 2026-12-23: modulators with an input. Other modulators
// are aimed at their In (Math: A and B), they send the result on with Tgt / Prm / Dpth; saved with the sound.
#include "ui_test.h"
#include "core/patch.h"
#include "core/card_layout.h"

static char txt[STORAGE_FILE_MAX];

TEST(slew_math_func_range_are_modulators_with_inputs_to_aim_at) {
    ui_fresh();
    ui_set_type(SYNTH_MODULAR);
    rack_t *r = &ui_app.rack;
    const struct { module_type_t t; const char *code; int inputs; int page0; int pages; } c[4] = {
        {MOD_SLEW, "SL", 1, 4, 2}, {MOD_MATH, "MA", 2, 4, 2}, {MOD_FUNC, "FU", 1, 3, 2}, {MOD_RANGE, "RA", 1, 4, 3}};
    for (int k = 0; k < 4; k++) {
        CHECK_STR(rack_type_code(c[k].t), c[k].code);
        CHECK(rack_is_modulator(c[k].t) && rack_can_target(c[k].t) && !rack_is_audio(c[k].t) && !rack_is_fx(c[k].t));
        CHECK_EQ(rack_param_count(c[k].t), c[k].inputs);                                   // what others aim at
        CHECK(rack_depth_index(c[k].t) >= 0);
        CHECK(rack_can_insert(r, r->count, ROW_M, c[k].t));
    }
    CHECK_STR(rack_param_name(MOD_MATH, 0), "A"); CHECK_STR(rack_param_name(MOD_MATH, 1), "B");
    CHECK_STR(rack_param_name(MOD_SLEW, 0), "In");
    // an LFO aimed at a Math's B, the Math aimed at the oscillator; the pages are the ones listed
    int osc = -1;
    for (int i = 0; i < r->count && osc < 0; i++) if (r->slot[i].type == MOD_OSC) osc = i;
    CHECK(osc >= 0);
    if (osc < 0) return;
    CHECK(rack_insert_row(r, osc + 1, r->slot[osc].row, MOD_MATH));
    const int ma = osc + 1;
    CHECK(rack_insert_row(r, ma + 1, r->slot[osc].row, MOD_LFO));
    const int lf = ma + 1;
    synth_ui_rebuild_pages(&ui_app.ui, r);
    CHECK(rack_slot_is_mod(r, ma));
    CHECK(synth_ui_open_node(&ui_app.ui, r, ma, 0));
    page_t pg;
    ui_node_page_now(&pg);
    CHECK_EQ(pg.count, 4);
    CHECK(synth_ui_open_node(&ui_app.ui, r, lf, 1));                                       // the LFO's DEST page: Tgt, Prm
    ui_node_page_now(&pg);
    CHECK_EQ(pg.params[0], PRM_TGT);
    ui_app.ui.row = 5;
    for (int i = 0; i < 40 && r->slot[lf].tgt_id != r->slot[ma].id; i++) ev_turn(CTL_ENC_B, 1);     // Tgt: around to the Math
    CHECK_EQ(r->slot[lf].tgt_id, r->slot[ma].id);
    ui_app.ui.row = 6;
    ev_turn(CTL_ENC_B, 1);                                                                 // Prm: A, then B
    CHECK(r->slot[lf].tgt_param == 0 || r->slot[lf].tgt_param == 1);
    ev_idle(2);
}

TEST(slew_math_func_range_go_with_the_sound) {
    ui_fresh();
    ui_set_type(SYNTH_MODULAR);
    rack_t *r = &ui_app.rack;
    int osc = -1;
    for (int i = 0; i < r->count && osc < 0; i++) if (r->slot[i].type == MOD_OSC) osc = i;
    CHECK(osc >= 0);
    if (osc < 0) return;
    const int osc_id = r->slot[osc].id;
    const module_type_t ts[4] = {MOD_SLEW, MOD_MATH, MOD_FUNC, MOD_RANGE};
    int at[4];
    for (int k = 0; k < 4; k++) {
        CHECK(rack_insert_row(r, r->count, r->slot[osc].row, ts[k]));
        at[k] = r->count - 1;
        r->slot[at[k]].tgt_id = osc_id; r->slot[at[k]].tgt_param = 1;
    }
    r->slot[at[0]].v[MP_SL_RISE] = 120.0f; r->slot[at[0]].v[MP_SL_FALL] = 30.0f; r->slot[at[0]].v[MP_SL_MODE] = 1;
    r->slot[at[1]].v[MP_MA_OP] = 5; r->slot[at[1]].v[MP_MA_A] = 0.25f; r->slot[at[1]].v[MP_MA_B] = -0.5f;
    r->slot[at[2]].v[MP_FU_FN] = 9; r->slot[at[2]].v[MP_FU_STEPS] = 7;
    r->slot[at[3]].v[MP_RA_INLO] = -0.5f; r->slot[at[3]].v[MP_RA_OUTHI] = 0.75f; r->slot[at[3]].v[MP_RA_CURVE] = 30; r->slot[at[3]].v[MP_RA_CLAMP] = 0;
    CHECK(patch_to_text(r, &ui_app.params, &ui_app.ui, false, NULL, false, txt, sizeof txt) > 0);
    CHECK(strstr(txt, " SL ") && strstr(txt, " MA ") && strstr(txt, " FU ") && strstr(txt, " RA "));
    rack_clear(r);
    CHECK(patch_from_text(r, &ui_app.params, &ui_app.ui, NULL, NULL, txt));
    int b[4] = {-1, -1, -1, -1};
    for (int i = 0; i < r->count; i++)
        for (int k = 0; k < 4; k++) if (r->slot[i].type == ts[k]) b[k] = i;
    for (int k = 0; k < 4; k++) CHECK(b[k] >= 0);
    if (b[0] < 0 || b[1] < 0 || b[2] < 0 || b[3] < 0) return;
    CHECK_EQ(r->slot[b[0]].tgt_param, 1);
    CHECK((int)r->slot[b[0]].v[MP_SL_RISE] == 120 && (int)r->slot[b[0]].v[MP_SL_FALL] == 30 && (int)r->slot[b[0]].v[MP_SL_MODE] == 1);
    CHECK_EQ((int)r->slot[b[1]].v[MP_MA_OP], 5);
    CHECK(r->slot[b[1]].v[MP_MA_A] > 0.249f && r->slot[b[1]].v[MP_MA_A] < 0.251f && r->slot[b[1]].v[MP_MA_B] < -0.499f && r->slot[b[1]].v[MP_MA_B] > -0.501f);
    CHECK_EQ((int)r->slot[b[2]].v[MP_FU_FN], 9); CHECK_EQ((int)r->slot[b[2]].v[MP_FU_STEPS], 7);
    CHECK(r->slot[b[3]].v[MP_RA_INLO] < -0.499f && r->slot[b[3]].v[MP_RA_OUTHI] > 0.749f && (int)r->slot[b[3]].v[MP_RA_CURVE] == 30 && (int)r->slot[b[3]].v[MP_RA_CLAMP] == 0);
}
