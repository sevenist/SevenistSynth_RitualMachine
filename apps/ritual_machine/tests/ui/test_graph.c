// The synth's graph (ADR-054): the audio is the cables, the scope is inferred per module, the Para switch, the voice buses, the fixed
// ends (OUT, the FM / Strings / Input voice); the model's rules (rack.c) and the map's menu on them (scr_map.c, scr_rack.c).
#include "ui_test.h"
#include "core/nav_graph.h"
#include <math.h>

#define CHECK_NEAR(a, b, eps) CHECK(fabs((double)(a) - (double)(b)) < (eps))

static int find_type(const rack_t *r, int type) { for (int i = 0; i < r->count; i++) if (r->slot[i].type == type) return i; return RACK_NONE; }
static bool cabled(const rack_t *r, int from, int to) { return rack_audio_cable(r, from, to, 0) >= 0; }
// A module at the end of the order, no cables (its slot).
static int add(rack_t *r, module_type_t t) { const int s = rack_add(r, t); CHECK(s != RACK_NONE); return s; }

TEST(graph_audio_goes_where_the_cables_take_it) {
    rack_t r;
    rack_clear(&r);
    const int oc = add(&r, MOD_OSC), fl = add(&r, MOD_FILTER), sa = add(&r, MOD_SAT);
    CHECK(!rack_has_signal(&r, fl));                              // no cable: nothing reaches it
    CHECK(rack_audio_connect(&r, oc, fl, 0));                     // one oscillator into two parallel processors
    CHECK(rack_audio_connect(&r, oc, sa, 0));
    CHECK(rack_audio_connect(&r, fl, RACK_OUT, 0));
    CHECK(rack_audio_connect(&r, sa, RACK_OUT, 0));
    CHECK(rack_has_signal(&r, fl) && rack_has_signal(&r, sa) && rack_has_signal(&r, RACK_OUT));
    CHECK(rack_audio_reaches(&r, oc, RACK_OUT));
    CHECK(!rack_audio_reaches(&r, fl, sa));
    CHECK_EQ(rack_audio_outs(&r, oc), 2);
    CHECK_EQ(rack_audio_ins(&r, RACK_OUT), 2);
    char why[40];
    CHECK(!rack_audio_can(&r, oc, fl, 0, why, sizeof why));       // the same cable again
    CHECK_STR(why, "Already cabled to 2 FL");
    CHECK(rack_audio_connect(&r, fl, sa, 0));
    CHECK(!rack_audio_can(&r, sa, fl, 0, why, sizeof why));       // a loop
    CHECK_STR(why, "2 FL is before it: a loop");
    CHECK(!rack_audio_can(&r, fl, oc, 0, why, sizeof why));       // a source takes no audio
    CHECK_STR(why, "1 OC takes no audio");
    CHECK(!rack_audio_can(&r, RACK_VOICE, fl, 0, NULL, 0));      // the Modular type has no voice node
    CHECK(!rack_audio_can(&r, RACK_OUT, fl, 0, NULL, 0));        // nothing comes out of the OUT
}

TEST(graph_inputs_mixer_has_four) {
    rack_t r;
    rack_clear(&r);
    const int a = add(&r, MOD_OSC), b = add(&r, MOD_OSC), mx = add(&r, MOD_MIXER), fl = add(&r, MOD_FILTER);
    CHECK_EQ(rack_audio_inputs(MOD_MIXER), 4);
    CHECK_EQ(rack_audio_inputs(MOD_FILTER), 1);
    CHECK_EQ(rack_audio_inputs(MOD_OSC), 0);
    CHECK_EQ(rack_audio_inputs(MOD_FOLLOW), 1);
    CHECK(rack_audio_connect(&r, a, mx, 0));
    CHECK(rack_audio_connect(&r, b, mx, 3));
    CHECK(rack_audio_connect(&r, b, mx, 1));                      // the same source into another input: another cable
    CHECK(!rack_audio_can(&r, b, mx, 4, NULL, 0));
    CHECK(!rack_audio_can(&r, a, fl, 1, NULL, 0));                // a filter has one input
    CHECK_EQ(r.cable[rack_audio_cable(&r, b, mx, 3)].param, 3);
    CHECK(rack_is_processor(MOD_MIXER) && !rack_type_voice_only(MOD_MIXER) && rack_can_para(&r, mx));
    CHECK_EQ(rack_mparam_count(MOD_MIXER), 8);
    CHECK_EQ(rack_param_count(MOD_MIXER), 4);                     // its levels are modulation targets
    CHECK(rack_depth_unit(MOD_MIXER, 2) != NULL);
}

TEST(graph_scope_is_inferred_per_module) {
    rack_t r;
    rack_clear(&r);
    const int oc = add(&r, MOD_OSC), fl = add(&r, MOD_FILTER), sa = add(&r, MOD_SAT), lf = add(&r, MOD_LFO), ph = add(&r, MOD_PHASER);
    CHECK(rack_audio_connect(&r, oc, fl, 0) && rack_audio_connect(&r, fl, sa, 0) && rack_audio_connect(&r, sa, RACK_OUT, 0));
    CHECK(rack_audio_connect(&r, oc, ph, 0) && rack_audio_connect(&r, ph, RACK_OUT, 0));
    CHECK(rack_set_target(&r, lf, sa, 0));
    CHECK(!rack_slot_is_shared(&r, fl) && !rack_slot_is_shared(&r, sa) && !rack_slot_is_shared(&r, lf));
    CHECK(rack_slot_is_shared(&r, RACK_OUT));
    CHECK_EQ(rack_voice_buses(&r), 1);                            // both paths meet in OUT: one bus
    CHECK(!rack_can_para(&r, oc));                                // a source never
    CHECK(rack_set_para(&r, fl, true));                           // the filter and what it feeds run once
    CHECK(!rack_slot_is_shared(&r, oc));
    CHECK(rack_slot_is_shared(&r, fl) && rack_slot_is_shared(&r, sa));
    CHECK(rack_slot_is_shared(&r, lf));                           // a modulator runs where its target runs
    CHECK(!rack_slot_is_shared(&r, ph));                          // the other path keeps its own (per voice)
    CHECK_EQ(rack_voice_buses(&r), 2);                            // the voices summed into the filter, and into OUT
    CHECK_EQ(r.slot[fl].penv, PARA_ENV_LEGATO);
    const int rv = add(&r, MOD_REVERB);                           // a heavy effect: always once, no switch
    CHECK(rack_slot_is_shared(&r, rv) && !rack_can_para(&r, rv));
    CHECK(rack_type_shared_only(MOD_SPECTRAL) && !rack_type_shared_only(MOD_COMP) && rack_is_fx(MOD_COMP) && !rack_is_fx(MOD_FILTER));
}

TEST(graph_a_resonator_never_takes_what_runs_once) {
    rack_t r;
    rack_clear(&r);
    const int oc = add(&r, MOD_OSC), fl = add(&r, MOD_FILTER), rs = add(&r, MOD_COMB), dl = add(&r, MOD_DELAY);
    CHECK(rack_audio_connect(&r, oc, fl, 0) && rack_audio_connect(&r, fl, rs, 0) && rack_audio_connect(&r, rs, RACK_OUT, 0));
    CHECK(!rack_set_para(&r, fl, true));                          // the resonator after it follows the key
    CHECK_EQ(r.slot[fl].para, 0);
    char why[40];
    CHECK(rack_audio_connect(&r, oc, dl, 0));
    CHECK(!rack_audio_can(&r, dl, rs, 0, why, sizeof why));       // nor from a heavy effect
    CHECK_STR(why, "3 RS runs per voice: before it");
    CHECK(rack_audio_connect(&r, rs, dl, 0));                      // the other way is fine
}

TEST(graph_voice_buses_are_four) {
    rack_t r;
    rack_clear(&r);
    const int oc = add(&r, MOD_OSC);
    int dl[4];
    for (int k = 0; k < 4; k++) dl[k] = add(&r, MOD_DELAY);
    CHECK(rack_audio_connect(&r, oc, RACK_OUT, 0));
    for (int k = 0; k < 3; k++) CHECK(rack_audio_connect(&r, oc, dl[k], 0));
    CHECK_EQ(rack_voice_buses(&r), 4);
    char why[40];
    const int oc2 = add(&r, MOD_OSC);
    CHECK(!rack_audio_can(&r, oc2, dl[3], 0, why, sizeof why));    // a fifth place: no bus left
    CHECK_STR(why, "4 places take voice audio at most");
    CHECK(rack_audio_connect(&r, oc2, dl[0], 0));                  // into a place that already has one: the same bus
    CHECK(rack_audio_connect(&r, dl[0], dl[3], 0));                // once into once: no bus
    CHECK_EQ(rack_voice_buses(&r), 4);
}

TEST(graph_delete_keeps_the_path) {
    rack_t r;
    rack_clear(&r);
    const int oc = add(&r, MOD_OSC), fl = add(&r, MOD_FILTER);
    (void)oc;
    CHECK(rack_audio_connect(&r, 0, fl, 0) && rack_audio_connect(&r, fl, RACK_OUT, 0));
    r.cable[rack_audio_cable(&r, 0, fl, 0)].amt = 0.5f;
    CHECK(rack_delete(&r, fl));
    CHECK_EQ(r.count, 1);
    const int k = rack_audio_cable(&r, 0, RACK_OUT, 0);            // what fed it now goes where it went, at its level
    CHECK(k >= 0);
    CHECK_NEAR(r.cable[k].amt, 0.5, 1e-6);
    CHECK_EQ(r.n_cables, 1);
}

TEST(graph_append_and_insert_on_a_cable) {
    rack_t r;
    rack_clear(&r);
    const int oc = add(&r, MOD_OSC);
    CHECK(rack_audio_connect(&r, oc, RACK_OUT, 0));
    const int fl = rack_append(&r, MOD_FILTER);                   // at the end of the signal: OC -> FL -> OUT
    CHECK(fl != RACK_NONE);
    CHECK(cabled(&r, oc, fl) && cabled(&r, fl, RACK_OUT) && !cabled(&r, oc, RACK_OUT));
    CHECK_EQ(rack_append(&r, MOD_LFO), RACK_NONE);                // not a processor
    const int sa = rack_insert_on_cable(&r, rack_audio_cable(&r, oc, fl, 0), MOD_SAT);   // OC -> SA -> FL
    CHECK(sa != RACK_NONE);
    CHECK(cabled(&r, oc, sa) && cabled(&r, sa, fl) && !cabled(&r, oc, fl));
    const rack_t before = r;
    CHECK(rack_insert_on_cable(&r, rack_audio_cable(&r, oc, sa, 0), MOD_COMB) != RACK_NONE);   // a resonator: fine per voice
    r = before;
    CHECK(rack_set_para(&r, sa, true));
    CHECK_EQ(rack_insert_on_cable(&r, rack_audio_cable(&r, sa, fl, 0), MOD_COMB), RACK_NONE);   // after something that runs once: refused
    CHECK_EQ(r.count, before.count);                               // ... and the rack is as it was
}

TEST(graph_cables_from_rows) {
    rack_t r;
    rack_clear(&r);
    CHECK(rack_insert_row(&r, 0, 0, MOD_OSC));                    // branch 1: OC OC FL
    CHECK(rack_insert_row(&r, 1, 1, MOD_OSC));                    // branch 2: OC SA (interleaved in the slot order)
    CHECK(rack_insert_row(&r, 2, 0, MOD_OSC));
    CHECK(rack_insert_row(&r, 3, 0, MOD_FILTER));
    CHECK(rack_insert_row(&r, 4, 1, MOD_SAT));
    CHECK(rack_insert_row(&r, 5, ROW_M, MOD_DELAY));              // row M: DL RV
    CHECK(rack_insert_row(&r, 6, ROW_M, MOD_REVERB));
    CHECK(rack_insert_row(&r, 7, 0, MOD_LFO));                    // (a modulator: no cables)
    rack_cables_from_rows(&r);
    CHECK(cabled(&r, 0, 3) && cabled(&r, 2, 3));                  // the two oscillators of branch 1 into its filter
    CHECK(cabled(&r, 1, 4));
    CHECK(cabled(&r, 3, 5) && cabled(&r, 4, 5));                  // the branches' ends into row M's first module
    CHECK(cabled(&r, 5, 6) && cabled(&r, 6, RACK_OUT));
    CHECK_EQ(r.n_cables, 7);
    CHECK(rack_slot_is_shared(&r, 5) && !rack_slot_is_shared(&r, 3));
}

TEST(graph_fm_strings_input_feed_their_voice) {
    for (int type = SYNTH_FM; type <= SYNTH_INPUT; type++) {
        rack_t r;
        rack_clear(&r);
        r.cfg.type = (uint8_t)type;
        CHECK(!rack_insert_row(&r, 0, ROW_M, MOD_OSC));           // the voice is their source
        CHECK(!rack_insert_row(&r, 0, ROW_M, MOD_COMB));          // (nor the resonator: per voice only)
        CHECK(rack_insert_row(&r, 0, ROW_M, MOD_LFO));            // a modulator: yes (ADR-054 step 4: on what runs after the voice)
        CHECK(rack_delete(&r, 0));
        const int rv = rack_append(&r, MOD_REVERB);               // nothing went into OUT: the voice into it
        CHECK(rv != RACK_NONE);
        CHECK(cabled(&r, RACK_VOICE, rv) && cabled(&r, rv, RACK_OUT));
        const int fl = rack_append(&r, MOD_FILTER);
        CHECK(cabled(&r, rv, fl) && cabled(&r, fl, RACK_OUT) && !cabled(&r, RACK_VOICE, fl));
        CHECK(rack_has_signal(&r, fl));
        CHECK(rack_slot_is_shared(&r, fl));                       // the voices come summed (as row M was)
        CHECK_EQ(rack_voice_buses(&r), 0);
    }
}

TEST(graph_holds_twenty_four_modules) {
    rack_t r;
    rack_clear(&r);
    for (int i = 0; i < RACK_MAX; i++) CHECK(rack_add(&r, i % 2 ? MOD_EQ : MOD_OSC) != RACK_NONE);
    CHECK_EQ(r.count, 24);
    CHECK_EQ(rack_add(&r, MOD_FILTER), RACK_NONE);
    CHECK_EQ(RACK_CABLES, 48);
}

TEST(types_are_modular_fm_strings_input_and_one_voice_is_mono) {
    synth_config_t c;
    synth_config_init(&c);
    CHECK_EQ(c.type, SYNTH_MODULAR);
    CHECK_EQ(c.voices, 1);
    CHECK(synth_config_is_mono(&c));
    CHECK_EQ(synth_config_adjust(&c, CFGP_VOICES, 1), CFG_REBUILD);
    CHECK(!synth_config_is_mono(&c));
    CHECK_EQ(synth_config_adjust(&c, CFGP_TYPE, 1), CFG_REBUILD);
    CHECK_STR(synth_type_name((synth_type_t)c.type), "FM");
    CHECK_EQ(synth_config_adjust(&c, CFGP_TYPE, 1), CFG_REBUILD);
    CHECK_STR(synth_type_name((synth_type_t)c.type), "Strings");
    CHECK(!synth_config_is_mono(&c));                             // Strings is never mono
    CHECK_EQ(synth_config_adjust(&c, CFGP_TYPE, 1), CFG_REBUILD);
    CHECK_STR(synth_type_name((synth_type_t)c.type), "Input");
    CHECK(!synth_config_is_mono(&c));                             // Input: one silent voice, not mono (no Glide / Legato rows)
    CHECK_EQ(synth_config_voices(&c), 1);
    CHECK_EQ(synth_config_adjust(&c, CFGP_VOICES, 1), CFG_UNCHANGED);
    CHECK_EQ(synth_config_adjust(&c, CFGP_TYPE, 1), CFG_UNCHANGED);
}

// The amp of the default patches: a Gain at Lvl 0 that an envelope opens fully, on the signal's path before the effects.
static void check_amp(const rack_t *r, int before) {
    const int gn = find_type(r, MOD_GAIN), en = find_type(r, MOD_ENV);
    CHECK(gn != RACK_NONE && en != RACK_NONE);
    CHECK_NEAR(r->slot[gn].v[MP_GN_LVL], 0, 1e-6);
    CHECK_EQ(r->slot[en].tgt_id, r->slot[gn].id);
    CHECK_EQ(r->slot[en].tgt_param, 0);
    CHECK_NEAR(r->slot[en].v[MP_EN_DEPTH], 100, 1e-6);
    CHECK_NEAR(r->slot[en].v[MP_EN_D], 200, 1e-6);
    CHECK_NEAR(r->slot[en].v[MP_EN_S], 0.7, 1e-6);
    CHECK(cabled(r, before, gn));
    const int dl = find_type(r, MOD_DELAY), rv = find_type(r, MOD_REVERB);
    CHECK(cabled(r, gn, dl) && cabled(r, dl, rv) && cabled(r, rv, RACK_OUT));
    CHECK_NEAR(r->slot[dl].v[MP_DL_TIME], 1000, 1e-3);
    CHECK_NEAR(r->slot[rv].v[MP_RV_MIX], 0.4, 1e-6);
    CHECK_EQ(rack_audio_ins(r, RACK_OUT), 1);
}

TEST(default_patches_have_their_amp_and_effects) {
    rack_t r;
    rack_init(&r);                                                // OC -> FL -> SA -> GN -> DL -> RV -> OUT, an LFO on the cutoff
    CHECK_EQ(r.slot[0].type, MOD_OSC);
    CHECK_EQ(r.slot[1].type, MOD_FILTER);
    CHECK_EQ(r.slot[3].tgt_id, r.slot[1].id);
    CHECK(cabled(&r, 0, 1) && cabled(&r, 1, 2));
    check_amp(&r, 2);
    rack_init_startup(&r);                                        // four oscillators into the filter, then the amp
    const int fl = find_type(&r, MOD_FILTER);
    for (int i = 0; i < 4; i++) CHECK(cabled(&r, i, fl));
    check_amp(&r, fl);
}

TEST(fx_modules_have_pages_and_spectral_a_cog) {
    rack_t r;
    rack_clear(&r);
    const int k = rack_add(&r, MOD_SPECTRAL);
    CHECK(k != RACK_NONE);
    CHECK_EQ(r.slot[k].row, ROW_M);                               // (drawn with the effects until the map's own layout)
    CHECK_EQ(rack_mparam_count(MOD_SPECTRAL), 7);
    CHECK_EQ(module_hidden_count(MOD_SPECTRAL), 3);
    char v[16];
    rack_mparam_format(&r.slot[k], MP_SP_HI, v, sizeof v);
    CHECK_STR(v, "20.0kHz");
    for (int t = MOD_TREM; t < MOD_TYPE_COUNT; t++) {            // every FX type: a code, a name, parameters, a modulation target
        if (!rack_is_fx((module_type_t)t)) continue;
        CHECK(rack_type_code((module_type_t)t)[0] != 0);
        if (t == MOD_SCOPE || t == MOD_LOOPER) { CHECK(!rack_can_target((module_type_t)t)); continue; }       // (a picture, a loop: settings, nothing to modulate)
        CHECK(rack_mparam_count((module_type_t)t) >= 2);
        CHECK(rack_param_count((module_type_t)t) >= 1);
        CHECK(rack_is_audio((module_type_t)t) && rack_is_processor((module_type_t)t));
    }
}

// The map's menu on a filter: its Para row, then Env trig under it. ui->row of a node is its index + 1 (nav_graph.h); of the menu's items
// NAV_NODES + 2 + item (13 Audio to, 14..33 the cables each with its In, 34 Para, 35 Env trig: scr_map.c's k_items).
#define MAP_ITEM(i) (NAV_NODES + 2 + (i))
enum { MENU_PARA = MAP_ITEM(34), MENU_PENV = MAP_ITEM(35) };

static int open_rack_tab(void) {
    ui_app.ui.in_rack = true;
    ui_app.ui.menu_tab = tab_index_of(&ui_app.rack, TAB_RACK);
    return ui_app.ui.menu_tab;
}

TEST(map_menu_para_row) {
    ui_fresh();
    rack_init_startup(&ui_app.rack);
    synth_ui_init(&ui_app.ui, &ui_app.rack);
    ui_app.rack.cfg.menu_list = 1;                                // (the menu as a list: its rows)
    ev_idle(1);
    CHECK(open_rack_tab() >= 0);
    const int fl = find_type(&ui_app.rack, MOD_FILTER);
    ui_app.ui.row = fl + 1;                                       // the filter's node
    ev_tap(CTL_JOY_SW);                                           // push: the menu
    CHECK(ui_app.ui.rack_menu);
    ui_app.ui.row = MENU_PARA;
    ev_turn(CTL_ENC_B, 1);
    CHECK_EQ(ui_app.rack.slot[fl].para, 1);
    CHECK(rack_slot_is_shared(&ui_app.rack, fl));
    ui_app.ui.row = MENU_PENV;                                    // a Para module offers Env trig
    ev_turn(CTL_ENC_B, 1);
    CHECK_EQ(ui_app.rack.slot[fl].penv, PARA_ENV_RETRIG);
    ev_turn(CTL_ENC_B, 1);                                        // (two choices: Legato, Retrig)
    CHECK_EQ(ui_app.rack.slot[fl].penv, PARA_ENV_RETRIG);
    ev_tap(CTL_BTN_2);                                            // Back closes the menu
    CHECK(!ui_app.ui.rack_menu);
}

TEST(map_fm_draws_its_voice_into_the_effects) {
    ui_fresh();
    ui_set_type(SYNTH_FM);
    CHECK_EQ(tab_kind(&ui_app.rack, 0), TAB_RACK);
    CHECK(open_rack_tab() >= 0);
    ev_idle(1);
    rack_t *r = &ui_app.rack;                                     // the start patch, now FM: its voice in the per-voice part's place
    const int oc = find_type(r, MOD_OSC), dl = find_type(r, MOD_DELAY), rv = find_type(r, MOD_REVERB);
    CHECK(oc != RACK_NONE && dl != RACK_NONE && rv != RACK_NONE);
    int to[RACK_VOICE_BUSES], port[RACK_VOICE_BUSES];
    CHECK_EQ(rack_voice_into(r, to, port, NULL), 1);                    // where the oscillators' path met the delay (the old row M's start)
    CHECK_EQ(to[0], dl);
    CHECK(rack_has_signal(r, rv) && !rack_has_signal(r, oc));     // the per-voice part does not play
    nav_graph_t g;                                                // the map: the voice into the delay, no oscillators, no MIX, no AMP
    nav_build(&g, r);
    CHECK_EQ(g.node[NAV_VOICE].kind, NODE_VOICE);
    CHECK_EQ(g.node[oc].kind, NODE_NONE);
    CHECK_EQ(g.node[dl].kind, NODE_MODULE);
    bool voice_in = false, out = false;
    for (int e = 0; e < g.n_edges; e++) {
        voice_in |= g.edge[e].from == NAV_VOICE && g.edge[e].to == dl && g.edge[e].kind == EDGE_AUDIO;
        out |= g.edge[e].from == rv && g.edge[e].to == NAV_OUT;
    }
    CHECK(voice_in && out);
    CHECK(rack_audio_connect(r, RACK_VOICE, rv, 0));              // a cable of its own: then only its own
    CHECK_EQ(rack_voice_into(r, to, port, NULL), 1);
    CHECK_EQ(to[0], rv);
}

// The per-voice part in FM (rack_voice_part, ADR-054 step 4): the oscillators, what they feed per voice (the filter, the amp's Gain),
// what modulates those (the amp's envelope); not what runs once, not a module with no cables yet. Its routes become its own cables
// (rack_voice_own, the same places); with nowhere to go, the voice goes into OUT.
TEST(the_voice_part_its_own_cables_and_out_as_the_last_route) {
    rack_t r;
    rack_init_startup(&r);
    r.cfg.type = SYNTH_FM;
    const int oc = find_type(&r, MOD_OSC), fl = find_type(&r, MOD_FILTER), gn = find_type(&r, MOD_GAIN), en = find_type(&r, MOD_ENV);
    const int dl = find_type(&r, MOD_DELAY), rv = find_type(&r, MOD_REVERB);
    CHECK(oc != RACK_NONE && fl != RACK_NONE && gn != RACK_NONE && en != RACK_NONE && dl != RACK_NONE && rv != RACK_NONE);
    const int lone = rack_add(&r, MOD_SAT);                                // no cables yet
    bool part[RACK_MAX];
    rack_voice_part(&r, part);
    CHECK(part[oc] && part[fl] && part[gn] && part[en]);
    CHECK(!part[dl] && !part[rv] && !part[lone]);
    int to[RACK_VOICE_BUSES], port[RACK_VOICE_BUSES];
    float lvl[RACK_VOICE_BUSES];
    CHECK_EQ(rack_voice_into(&r, to, port, lvl), 1);
    CHECK_EQ(to[0], dl);
    CHECK(rack_voice_own(&r));                                              // its own now: the same route, level 1
    CHECK(!rack_voice_own(&r));                                             // (once)
    CHECK(rack_audio_cable(&r, RACK_VOICE, dl, 0) >= 0);
    CHECK_EQ(rack_voice_into(&r, to, port, lvl), 1);
    CHECK(to[0] == dl && lvl[0] == 1.0f);
    r.cfg.type = SYNTH_MODULAR;                                             // Modular: no voice, no part
    rack_voice_part(&r, part);
    CHECK(!part[oc]);
    CHECK_EQ(rack_voice_into(&r, to, port, lvl), 0);

    rack_clear(&r);                                                         // FM with nothing: the voice into OUT
    r.cfg.type = SYNTH_FM;
    CHECK_EQ(rack_voice_into(&r, to, port, lvl), 1);
    CHECK_EQ(to[0], RACK_OUT);
}
