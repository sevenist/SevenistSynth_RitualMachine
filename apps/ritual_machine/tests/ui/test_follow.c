// The envelope follower (MOD_FOLLOW, "EF"; the user, 2026-11-29: fed by an audio cable): a modulator with its FOLLOW page (Atk Rel Gain
// Dpth) and a DEST page, its audio cables in made like any audio cable, saved with the sound.
#include "ui_test.h"
#include "core/patch.h"
#include "core/card_layout.h"

static char txt[STORAGE_FILE_MAX];

TEST(follower_has_its_pages_takes_an_audio_cable_and_goes_with_the_sound) {
    ui_fresh();
    ui_set_type(SYNTH_MODULAR);
    rack_t *r = &ui_app.rack;
    int osc = -1;
    for (int i = 0; i < r->count && osc < 0; i++) if (r->slot[i].type == MOD_OSC) osc = i;
    CHECK(osc >= 0);
    if (osc < 0) return;
    CHECK(rack_insert_row(r, osc + 1, r->slot[osc].row, MOD_FOLLOW));
    const int ef = osc + 1, osc_id = r->slot[osc].id, ef_id = r->slot[ef].id;
    CHECK(rack_slot_is_mod(r, ef) && !rack_slot_is_audio(r, ef));
    CHECK(rack_audio_connect(r, osc, ef, 0));                            // (audio into it: it listens; nothing comes out)
    CHECK(rack_set_target(r, ef, osc, 1));                               // it moves the oscillator's level (it follows itself)
    synth_ui_rebuild_pages(&ui_app.ui, r);
    char want[24];
    snprintf(want, sizeof want, "%d FOLLOW", ef_id);
    CHECK(synth_ui_open_node(&ui_app.ui, r, ef, 0));
    page_t pg;
    ui_node_page_now(&pg);
    CHECK_STR(pg.title, want);
    CHECK_EQ(pg.count, 6);                                               // (Mode and Thr: the comparator, 2026-12-26)
    CHECK_EQ(pg.params[0], MP_EF_ATK); CHECK_EQ(pg.params[1], MP_EF_REL); CHECK_EQ(pg.params[2], MP_EF_GAIN); CHECK_EQ(pg.params[3], MP_EF_MODE);
    CHECK_EQ(pg.params[4], MP_EF_THR); CHECK_EQ(pg.params[5], MP_EF_DEPTH);
    char mode[16];
    rack_mparam_format(&r->slot[ef], MP_EF_MODE, mode, sizeof mode);
    CHECK_STR(mode, "Env");
    char v[16];
    rack_mparam_format(&r->slot[ef], MP_EF_ATK, v, sizeof v);
    CHECK_STR(v, "5ms");
    ev_idle(2);                                                          // (drawn: its graph)
    CHECK(synth_ui_open_node(&ui_app.ui, r, ef, 1));
    ui_node_page_now(&pg);
    snprintf(want, sizeof want, "%d FOLLOW DEST", ef_id);
    CHECK_STR(pg.title, want);
    CHECK_EQ(pg.params[0], PRM_TGT);
    ev_idle(2);
    r->slot[ef].v[MP_EF_REL] = 400;
    CHECK(patch_to_text(r, &ui_app.params, &ui_app.ui, false, NULL, false, txt, sizeof txt) > 0);
    CHECK(strstr(txt, " EF ") != NULL);
    rack_delete(r, ef);
    int mine = 0;                                                        // its cable went with it
    for (int k = 0; k < r->n_cables; k++) mine += r->cable[k].from == ef_id || r->cable[k].to == ef_id;
    CHECK_EQ(mine, 0);
    CHECK(patch_from_text(r, &ui_app.params, &ui_app.ui, NULL, NULL, txt));
    const int back = rack_find(r, ef_id);
    CHECK(back != RACK_NONE);
    if (back == RACK_NONE) return;
    CHECK_EQ(r->slot[back].type, MOD_FOLLOW);
    CHECK_EQ(r->slot[back].tgt_id, osc_id); CHECK_EQ(r->slot[back].tgt_param, 1);
    CHECK_EQ((int)r->slot[back].v[MP_EF_REL], 400);
    CHECK_EQ(rack_audio_ins(r, back), 1);                                // the audio cable from the oscillator
}
