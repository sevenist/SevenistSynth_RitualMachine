// The note follower (MOD_NOTEFOL, "NF") and the random modulator (MOD_RANDOM, "RN"), 2026-12-23: modulators like an LFO, each with a page of its
// own and a DEST page (Tgt / Prm / Dpth), saved with the sound.
#include "ui_test.h"
#include "core/patch.h"
#include "core/card_layout.h"

static char txt[STORAGE_FILE_MAX];

static int add_after_osc(rack_t *r, module_type_t t, int *osc_id) {
    int osc = -1;
    for (int i = 0; i < r->count && osc < 0; i++) if (r->slot[i].type == MOD_OSC) osc = i;
    if (osc < 0) return -1;
    *osc_id = r->slot[osc].id;
    return rack_insert_row(r, osc + 1, r->slot[osc].row, t) ? osc + 1 : -1;
}

TEST(note_follower_and_random_are_modulators_with_codes_and_pages) {
    ui_fresh();
    ui_set_type(SYNTH_MODULAR);
    rack_t *r = &ui_app.rack;
    CHECK_STR(rack_type_code(MOD_NOTEFOL), "NF");
    CHECK_STR(rack_type_code(MOD_RANDOM), "RN");
    const module_type_t ts[2] = {MOD_NOTEFOL, MOD_RANDOM};
    for (int k = 0; k < 2; k++) {
        const module_type_t t = ts[k];
        CHECK(rack_is_modulator(t) && rack_can_target(t) && !rack_is_audio(t) && !rack_is_fx(t));
        CHECK(rack_depth_index(t) >= 0);
        CHECK(rack_can_insert(r, 0, 0, t) && rack_can_insert(r, r->count, ROW_M, t));
        int osc_id = 0;
        const int m = add_after_osc(r, t, &osc_id);
        CHECK(m >= 0);
        if (m < 0) return;
        CHECK(rack_slot_is_mod(r, m));
        synth_ui_rebuild_pages(&ui_app.ui, r);
        CHECK(synth_ui_open_node(&ui_app.ui, r, m, 0));
        page_t pg;
        ui_node_page_now(&pg);
        CHECK_EQ(pg.count, k == 0 ? 3 : 6);                                        // NF: Ctr Span Dpth; RN: Mode Rate Sync Slew Pol Dpth
        CHECK_EQ(pg.params[pg.count - 1], rack_depth_index(t));
        CHECK(synth_ui_open_node(&ui_app.ui, r, m, 1));                            // the DEST page
        ui_node_page_now(&pg);
        CHECK_EQ(pg.params[0], PRM_TGT); CHECK_EQ(pg.params[1], PRM_TPRM);
        ui_app.ui.row = 5;
        for (int i = 0; i < 40 && r->slot[m].tgt_id != osc_id; i++) ev_turn(CTL_ENC_B, 1);
        CHECK_EQ(r->slot[m].tgt_id, osc_id);
        ev_idle(2);
        rack_delete(r, m);
    }
}

TEST(note_follower_and_random_go_with_the_sound) {
    ui_fresh();
    ui_set_type(SYNTH_MODULAR);
    rack_t *r = &ui_app.rack;
    int osc_id = 0;
    const int nf = add_after_osc(r, MOD_NOTEFOL, &osc_id);
    CHECK(nf >= 0);
    if (nf < 0) return;
    const int rn = add_after_osc(r, MOD_RANDOM, &osc_id);
    CHECK(rn >= 0);
    if (rn < 0) return;
    const int nf_now = rn <= nf ? nf + 1 : nf;                                      // (the random one went in front of it)
    r->slot[nf_now].tgt_id = osc_id; r->slot[nf_now].tgt_param = 1;
    r->slot[nf_now].v[MP_NF_CTR] = 5; r->slot[nf_now].v[MP_NF_SPAN] = 3; r->slot[nf_now].v[MP_NF_DEPTH] = -40.0f;
    r->slot[rn].tgt_id = osc_id; r->slot[rn].tgt_param = 1;
    r->slot[rn].v[MP_RN_MODE] = 2; r->slot[rn].v[MP_RN_RATE] = 7.5f; r->slot[rn].v[MP_RN_SLEW] = 120; r->slot[rn].v[MP_RN_POL] = 1;
    r->slot[rn].v[MP_RN_DEPTH] = 55.0f;
    CHECK(patch_to_text(r, &ui_app.params, &ui_app.ui, false, NULL, false, txt, sizeof txt) > 0);
    CHECK(strstr(txt, " NF ") != NULL && strstr(txt, " RN ") != NULL);
    rack_clear(r);
    CHECK(patch_from_text(r, &ui_app.params, &ui_app.ui, NULL, NULL, txt));
    int a = -1, b = -1;
    for (int i = 0; i < r->count; i++) { if (r->slot[i].type == MOD_NOTEFOL) a = i; if (r->slot[i].type == MOD_RANDOM) b = i; }
    CHECK(a >= 0 && b >= 0);
    if (a < 0 || b < 0) return;
    CHECK_EQ(r->slot[a].tgt_param, 1);
    CHECK_EQ((int)r->slot[a].v[MP_NF_CTR], 5); CHECK_EQ((int)r->slot[a].v[MP_NF_SPAN], 3);
    CHECK(r->slot[a].v[MP_NF_DEPTH] < -39.9f && r->slot[a].v[MP_NF_DEPTH] > -40.1f);
    CHECK_EQ((int)r->slot[b].v[MP_RN_MODE], 2); CHECK_EQ((int)r->slot[b].v[MP_RN_SLEW], 120); CHECK_EQ((int)r->slot[b].v[MP_RN_POL], 1);
    CHECK(r->slot[b].v[MP_RN_RATE] > 7.4f && r->slot[b].v[MP_RN_RATE] < 7.6f);
    CHECK(r->slot[b].v[MP_RN_DEPTH] > 54.9f && r->slot[b].v[MP_RN_DEPTH] < 55.1f);
}
