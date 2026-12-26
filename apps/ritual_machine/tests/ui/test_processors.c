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

TEST(pitch_quant_is_a_modulator_with_an_input_a_page_of_its_own_and_goes_with_the_sound) {
    ui_fresh();
    ui_set_type(SYNTH_MODULAR);
    rack_t *r = &ui_app.rack;
    CHECK_STR(rack_type_code(MOD_QUANT), "QN");
    CHECK(rack_is_modulator(MOD_QUANT) && rack_can_target(MOD_QUANT) && !rack_is_audio(MOD_QUANT) && !rack_is_fx(MOD_QUANT));
    CHECK_EQ(rack_param_count(MOD_QUANT), 1);
    CHECK_STR(rack_param_name(MOD_QUANT, 0), "In");
    CHECK(rack_depth_index(MOD_QUANT) == MP_QN_DEPTH);
    CHECK_EQ(rack_quant_span(0), 0); CHECK_EQ(rack_quant_span(1), 12); CHECK_EQ(rack_quant_span(5), 96);
    int osc = -1;
    for (int i = 0; i < r->count && osc < 0; i++) if (r->slot[i].type == MOD_OSC) osc = i;
    CHECK(osc >= 0);
    if (osc < 0) return;
    CHECK(rack_can_insert(r, r->count, ROW_M, MOD_QUANT));
    CHECK(rack_insert_row(r, r->count, r->slot[osc].row, MOD_QUANT));
    const int qn = r->count - 1;
    CHECK_EQ((int)r->slot[qn].v[MP_QN_SCALE], 1);                                         // Major
    CHECK_EQ((int)r->slot[qn].v[MP_QN_SPAN], 0);                                          // Auto
    synth_ui_rebuild_pages(&ui_app.ui, r);
    CHECK(synth_ui_open_node(&ui_app.ui, r, qn, 0));
    page_t pg;
    ui_node_page_now(&pg);
    CHECK_EQ(pg.count, 4);
    CHECK(synth_ui_open_node(&ui_app.ui, r, qn, 1));
    ui_node_page_now(&pg);
    CHECK_EQ(pg.params[0], PRM_TGT);
    ev_idle(2);
    r->slot[qn].tgt_id = r->slot[osc].id; r->slot[qn].tgt_param = 0;
    r->slot[qn].v[MP_QN_SCALE] = 11; r->slot[qn].v[MP_QN_ROOT] = 9; r->slot[qn].v[MP_QN_MODE] = 2; r->slot[qn].v[MP_QN_SPAN] = 3;
    CHECK(patch_to_text(r, &ui_app.params, &ui_app.ui, false, NULL, false, txt, sizeof txt) > 0);
    CHECK(strstr(txt, " QN "));
    rack_clear(r);
    CHECK(patch_from_text(r, &ui_app.params, &ui_app.ui, NULL, NULL, txt));
    int b = -1;
    for (int i = 0; i < r->count; i++) if (r->slot[i].type == MOD_QUANT) b = i;
    CHECK(b >= 0);
    if (b < 0) return;
    CHECK((int)r->slot[b].v[MP_QN_SCALE] == 11 && (int)r->slot[b].v[MP_QN_ROOT] == 9 && (int)r->slot[b].v[MP_QN_MODE] == 2 && (int)r->slot[b].v[MP_QN_SPAN] == 3);
}

TEST(transient_shaper_is_an_fx_with_atk_and_sus_as_targets_and_goes_with_the_sound) {
    ui_fresh();
    ui_set_type(SYNTH_MODULAR);
    rack_t *r = &ui_app.rack;
    CHECK_STR(rack_type_code(MOD_TRANSIENT), "TS");
    CHECK(rack_is_fx(MOD_TRANSIENT) && rack_is_audio(MOD_TRANSIENT) && !rack_is_modulator(MOD_TRANSIENT));
    CHECK_EQ(rack_param_count(MOD_TRANSIENT), 2);
    CHECK_STR(rack_param_name(MOD_TRANSIENT, 0), "Atk"); CHECK_STR(rack_param_name(MOD_TRANSIENT, 1), "Sus");
    CHECK_EQ(rack_audio_inputs(MOD_TRANSIENT), 1);
    CHECK(rack_can_insert(r, r->count, ROW_M, MOD_TRANSIENT));
    CHECK(rack_insert_row(r, r->count, ROW_M, MOD_TRANSIENT));
    const int ts = r->count - 1;
    CHECK_EQ((int)r->slot[ts].v[MP_TS_SPD], 1);                                            // Mid
    synth_ui_rebuild_pages(&ui_app.ui, r);
    CHECK(synth_ui_open_node(&ui_app.ui, r, ts, 0));
    page_t pg;
    ui_node_page_now(&pg);
    CHECK_EQ(pg.count, 4);
    ev_idle(2);
    r->slot[ts].v[MP_TS_ATK] = 60; r->slot[ts].v[MP_TS_SUS] = -35; r->slot[ts].v[MP_TS_SPD] = 2; r->slot[ts].v[MP_TS_OUT] = -3.5f;
    CHECK(patch_to_text(r, &ui_app.params, &ui_app.ui, false, NULL, false, txt, sizeof txt) > 0);
    CHECK(strstr(txt, " TS "));
    rack_clear(r);
    CHECK(patch_from_text(r, &ui_app.params, &ui_app.ui, NULL, NULL, txt));
    int b = -1;
    for (int i = 0; i < r->count; i++) if (r->slot[i].type == MOD_TRANSIENT) b = i;
    CHECK(b >= 0);
    if (b < 0) return;
    CHECK((int)r->slot[b].v[MP_TS_ATK] == 60 && (int)r->slot[b].v[MP_TS_SUS] == -35 && (int)r->slot[b].v[MP_TS_SPD] == 2 && r->slot[b].v[MP_TS_OUT] < -3.4f);
}

// The Scope (2026-12-26): an FX with no target, one setting (the cycles it draws), its page, saved with the sound.
TEST(scope_is_an_fx_without_targets_with_a_page_and_goes_with_the_sound) {
    ui_fresh();
    ui_set_type(SYNTH_MODULAR);
    rack_t *r = &ui_app.rack;
    CHECK_STR(rack_type_code(MOD_SCOPE), "SC");
    CHECK(rack_is_fx(MOD_SCOPE) && rack_is_audio(MOD_SCOPE) && !rack_is_modulator(MOD_SCOPE));
    CHECK_EQ(rack_param_count(MOD_SCOPE), 0);
    CHECK_EQ(rack_audio_inputs(MOD_SCOPE), 1);
    CHECK(rack_insert_row(r, r->count, ROW_M, MOD_SCOPE));
    const int sc = r->count - 1;
    CHECK_EQ((int)r->slot[sc].v[MP_SC_CYC], 2);
    synth_ui_rebuild_pages(&ui_app.ui, r);
    CHECK(synth_ui_open_node(&ui_app.ui, r, sc, 0));
    page_t pg;
    ui_node_page_now(&pg);
    CHECK_EQ(pg.count, 1);
    CHECK_EQ(pg.params[0], MP_SC_CYC);
    ev_idle(3);                                                          // (drawn: silent, a flat line)
    r->slot[sc].v[MP_SC_CYC] = 4;
    CHECK(patch_to_text(r, &ui_app.params, &ui_app.ui, false, NULL, false, txt, sizeof txt) > 0);
    CHECK(strstr(txt, " SC "));
    rack_clear(r);
    CHECK(patch_from_text(r, &ui_app.params, &ui_app.ui, NULL, NULL, txt));
    int b = -1;
    for (int i = 0; i < r->count; i++) if (r->slot[i].type == MOD_SCOPE) b = i;
    CHECK(b >= 0);
    if (b >= 0) CHECK_EQ((int)r->slot[b].v[MP_SC_CYC], 4);
}

// The Looper (2026-12-26): a shared FX with no target and four settings (Mode, Len, Lvl, Fb), its page, saved with the sound.
TEST(looper_is_a_shared_fx_with_a_page_and_goes_with_the_sound) {
    ui_fresh();
    ui_set_type(SYNTH_MODULAR);
    rack_t *r = &ui_app.rack;
    CHECK_STR(rack_type_code(MOD_LOOPER), "LP");
    CHECK(rack_is_fx(MOD_LOOPER) && rack_is_audio(MOD_LOOPER) && !rack_is_modulator(MOD_LOOPER) && rack_type_shared_only(MOD_LOOPER));
    CHECK_EQ(rack_param_count(MOD_LOOPER), 0);
    CHECK_EQ(rack_audio_inputs(MOD_LOOPER), 1);
    CHECK(rack_insert_row(r, r->count, ROW_M, MOD_LOOPER));
    const int lp = r->count - 1;
    CHECK_EQ((int)r->slot[lp].v[MP_LP_MODE], 0);                          // Clear
    CHECK_EQ((int)r->slot[lp].v[MP_LP_LEN], 1);                           // a bar
    synth_ui_rebuild_pages(&ui_app.ui, r);
    CHECK(synth_ui_open_node(&ui_app.ui, r, lp, 0));
    page_t pg;
    ui_node_page_now(&pg);
    CHECK_EQ(pg.count, 4);
    CHECK_EQ(pg.params[0], MP_LP_MODE);
    ev_idle(3);                                                          // (drawn)
    r->slot[lp].v[MP_LP_MODE] = 3; r->slot[lp].v[MP_LP_LEN] = 2;
    CHECK(patch_to_text(r, &ui_app.params, &ui_app.ui, false, NULL, false, txt, sizeof txt) > 0);
    CHECK(strstr(txt, " LP "));
    rack_clear(r);
    CHECK(patch_from_text(r, &ui_app.params, &ui_app.ui, NULL, NULL, txt));
    int b = -1;
    for (int i = 0; i < r->count; i++) if (r->slot[i].type == MOD_LOOPER) b = i;
    CHECK(b >= 0);
    if (b >= 0) CHECK_EQ((int)r->slot[b].v[MP_LP_MODE], 3);
    if (b >= 0) CHECK_EQ((int)r->slot[b].v[MP_LP_LEN], 2);
}
