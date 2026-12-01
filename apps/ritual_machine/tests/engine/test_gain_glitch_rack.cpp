// The Gain (GN) and the Glitch (GL) in the rack (the user, 2026-11-29): Gain is a cheap effect (per voice before a Para point, shared after
// it or in row M, in a pads FX chain), its Lvl a modulation target in %; Glitch always runs shared, its Act and Mix are targets.
#include <cmath>
#include <string>
#include <vector>
#include "rig.h"
#include "rack_m.h"
#include "engine/modules/fx2_modules.h"
#include "engine/modules/sampler_modules.h"
#include "platform/engine/engine_synth.h"
#include "platform/engine/rack_graph.h"

extern "C" {
#include "core/rack.h"
#include "core/synth_config.h"
#include "core/synth_params.h"
}

using namespace tst;

namespace {

// Branch 1: a saw (A2); row M empty. A flat amp envelope.
void make_rack(rack_t &r, synth_params_t &p) {
    synth_params_default(&p);
    rack_clear(&r);
    CHECK(rack_insert_row(&r, 0, 0, MOD_OSC));
    r.slot[0].v[MP_OC_WAVE] = static_cast<float>(rack_wave_pos(3));
    r.cfg.type = SYNTH_MODULAR;
    r.cfg.voices = 2;
    rack_cables_from_rows(&r);                                          // (set up on rows: OC (-> FL) -> OUT, ADR-054)
    p.amp_env.attack_ms = 1; p.amp_env.decay_ms = 1; p.amp_env.sustain = 1.0f; p.amp_env.release_ms = 50;
    p.amp_env.a_curve = p.amp_env.d_curve = p.amp_env.r_curve = 0;
}

int node_of_slot(const rack_t &r, int slot) { return RN_MODULES + 2 * (r.slot[slot].id % 100); }
// A module on the oscillator's path into OUT (ADR-054: onto that cable); its slot.
int on_path(rack_t &r, module_type_t t) { const int k = rack_audio_cable(&r, 0, RACK_OUT, 0); CHECK(k >= 0); return rack_insert_on_cable(&r, k, t); }
int type_of_node(const RackGraph &rg, int id) {
    for (int i = 0; i < rg.g.n_nodes; i++) if (rg.g.node[i].id == id) return rg.g.node[i].type;
    return -1;
}
const NodeDesc *node(const RackGraph &rg, int id) {
    for (int i = 0; i < rg.g.n_nodes; i++) if (rg.g.node[i].id == id) return &rg.g.node[i];
    return nullptr;
}
int param_cable(const RackGraph &rg, int from, int to, int param) {
    for (int k = 0; k < rg.g.n_edges; k++) {
        const EdgeDesc &e = rg.g.edge[k];
        if (e.src_id == from && e.dst_id == to && e.dst_kind == Dst::Param && e.dst_port == param) return k;
    }
    return -1;
}
bool loads(const rack_t &r, const synth_params_t &p, RackGraph &rg) {
    DspRig rig;
    return rack_graph_build(r, p, rig.eng.registry(), rg) && rig.eng.load(rg.g, 2) == Err::Ok;
}
double rms(const rack_t &r, const synth_params_t &p) {
    std::vector<uint8_t> fast(6u << 20), bulk(6u << 20);
    CHECK_EQ(engine_synth_init(fast.data(), fast.size(), bulk.data(), bulk.size()), 0);
    engine_synth_build(&r, &p);
    engine_synth_note_on(45);
    const int frames = static_cast<int>(0.3 * engine_synth_sample_rate()) / 256 * 256;
    std::vector<int16_t> buf(static_cast<size_t>(frames) * 2);
    engine_synth_render(buf.data(), frames);
    engine_synth_shutdown();
    double s = 0;
    for (int i = frames / 2; i < frames; i++) s += static_cast<double>(buf[static_cast<size_t>(i) * 2]) * buf[static_cast<size_t>(i) * 2];
    return std::sqrt(s / (frames / 2));
}

}  // namespace

TEST(gain_and_glitch_are_effects_with_their_targets) {
    CHECK(std::string(rack_type_code(MOD_GAIN)) == "GN" && std::string(rack_type_code(MOD_GLITCH)) == "GL");
    CHECK(rack_is_fx(MOD_GAIN) && !rack_type_shared_only(MOD_GAIN));
    CHECK(rack_is_fx(MOD_GLITCH) && rack_type_shared_only(MOD_GLITCH));
    CHECK(std::string(rack_param_name(MOD_GAIN, 0)) == "Lvl" && rack_ms_target_ok(MOD_GAIN, 0));
    CHECK(std::string(rack_param_name(MOD_GLITCH, 0)) == "Act" && rack_ms_target_ok(MOD_GLITCH, 0));
    CHECK_EQ(rack_mix_param(MOD_GLITCH), 1);
    for (module_type_t t : {MOD_GAIN, MOD_GLITCH}) {
        const depth_unit_t *u = rack_depth_unit(t, 0);
        CHECK(u != nullptr && std::string(u->unit) == "%");
    }
    CHECK(rack_mparam_is_continuous(MOD_GLITCH, MP_GL_ACT));               // (a bar: a macro, Learn and the map's knobs take it)
    CHECK(!rack_mparam_is_continuous(MOD_GLITCH, MP_GL_DIV));
}

// Per voice on the oscillator's path, once with its Para on, once after a delay; its values as the engine's.
TEST(gain_runs_where_it_sits_and_scales_the_sound) {
    struct Case { bool para, row_m; int type; };
    for (const Case &c : {Case{false, false, T_GAIN_V}, Case{true, false, T_GAIN}, Case{false, true, T_GAIN}}) {
        rack_t r; synth_params_t p;
        make_rack(r, p);
        if (c.row_m) CHECK(rack_append(&r, MOD_DELAY) != RACK_NONE);
        const int gn = c.row_m ? rack_append(&r, MOD_GAIN) : on_path(r, MOD_GAIN);
        CHECK(gn != RACK_NONE);
        if (gn == RACK_NONE) continue;
        r.slot[gn].para = c.para;
        r.slot[gn].v[MP_GN_LVL] = 0.5f; r.slot[gn].v[MP_GN_GAIN] = 6;
        RackGraph rg;
        CHECK(loads(r, p, rg));
        const NodeDesc *n = node(rg, node_of_slot(r, gn));
        CHECK(n != nullptr && n->type == c.type);
        CHECK(n != nullptr && n->param[GAIN_LEVEL] == 16384 && n->param[GAIN_TRIM] == 60);
    }
    rack_t r; synth_params_t p;
    make_rack(r, p);
    const double dry = rms(r, p);
    const int g = on_path(r, MOD_GAIN);
    r.slot[g].v[MP_GN_LVL] = 0.5f;
    const double half = rms(r, p);
    r.slot[g].v[MP_GN_LVL] = 0;
    const double none = rms(r, p);
    std::printf("    the saw %.0f; through Lvl 0.5 %.0f; Lvl 0 %.0f\n", dry, half, none);
    CHECK(std::fabs(half / dry - 0.5) < 0.02);
    CHECK(none < 1.0);
}

// A modulator on the Gain's Lvl, voice or shared; a follower on the Glitch's Act; a motion sequencer lane on the Act.
TEST(a_modulator_moves_the_gains_level_and_the_glitchs_act) {
    {
        rack_t r; synth_params_t p;
        make_rack(r, p);
        const int g = on_path(r, MOD_GAIN), lf = rack_add(&r, MOD_LFO);
        CHECK(rack_mod_connect(&r, lf, g, 0));
        RackGraph rg;
        CHECK(loads(r, p, rg));
        const int k = param_cable(rg, node_of_slot(r, lf), node_of_slot(r, g), GAIN_LEVEL);
        CHECK(k >= 0);
        CHECK(k >= 0 && std::abs(rg.g.edge[k].depth - 16384) < 400);        // the LFO's default: 50 % of the level's range
    }
    {
        rack_t r; synth_params_t p;
        make_rack(r, p);
        CHECK(rack_insert_row(&r, 1, 0, MOD_FOLLOW));
        const int gl = rack_append(&r, MOD_GLITCH);
        CHECK(gl != RACK_NONE);
        CHECK(rack_audio_connect(&r, 0, 1, 0));
        CHECK(rack_mod_connect(&r, 1, gl, 0));
        RackGraph rg;
        CHECK(loads(r, p, rg));
        CHECK_EQ(type_of_node(rg, node_of_slot(r, gl)), T_GLITCH);
        CHECK(param_cable(rg, node_of_slot(r, 1), node_of_slot(r, gl), GLT_ACT) >= 0);
    }
}

// The Glitch always runs once (like a delay); with Act off the sound goes through it unchanged.
TEST(the_glitch_runs_once_and_passes_the_sound_while_off) {
    rack_t r; synth_params_t p;
    make_rack(r, p);
    const double dry = rms(r, p);
    const int gl = on_path(r, MOD_GLITCH);
    CHECK(rack_slot_is_shared(&r, gl));
    RackGraph rg;
    CHECK(loads(r, p, rg));
    CHECK_EQ(type_of_node(rg, node_of_slot(r, gl)), T_GLITCH);
    const double through = rms(r, p);
    r.slot[gl].v[MP_GL_ACT] = 1;                                             // on from the start: it repeats the silence before the note
    const double on = rms(r, p);
    std::printf("    the saw %.0f; through the glitch, Act 0: %.0f, Act 1: %.0f\n", dry, through, on);
    CHECK(std::fabs(through / dry - 1.0) < 0.01);
    CHECK(on < dry * 0.1);
}

// The pads' FX chains take both.
TEST(the_pads_fx_chains_take_gain_and_glitch) {
    rack_t fx;
    rack_init_fx(&fx);
    CHECK(rack_insert_row(&fx, 0, 0, MOD_GAIN));
    CHECK(rack_insert_row(&fx, 1, 1, MOD_GLITCH));
    synth_config_t cfg;
    synth_config_init(&cfg);
    DspRig rig;
    register_sampler_modules(rig.eng.registry());                            // (the Pads module)
    RackGraph rg;
    CHECK(pads_graph_build(fx, cfg, rig.eng.registry(), rg));
    int gain = 0, glitch = 0;
    for (int i = 0; i < rg.g.n_nodes; i++) { gain += rg.g.node[i].type == T_GAIN; glitch += rg.g.node[i].type == T_GLITCH; }
    CHECK_EQ(gain, 1);
    CHECK_EQ(glitch, 1);
}

// Act from a macro or a knob is a live value: the graph is not rebuilt (the buffer would be lost), and Repeat plays what came before it.
TEST(the_glitchs_values_move_live_and_repeat_plays_the_note_before_act) {
    rack_t r; synth_params_t p;
    make_rack(r, p);
    const int gl = rack_append(&r, MOD_GLITCH);
    CHECK(gl != RACK_NONE);
    std::vector<uint8_t> fast(6u << 20), bulk(6u << 20);
    CHECK_EQ(engine_synth_init(fast.data(), fast.size(), bulk.data(), bulk.size()), 0);
    engine_synth_build(&r, &p);
    std::vector<int16_t> buf(2 * 256);
    engine_synth_note_on(45);
    for (int b = 0; b < 40; b++) engine_synth_render(buf.data(), 256);       // the note sounds into the buffer
    engine_synth_note_off(45);
    const unsigned before = engine_synth_build_count();
    r.slot[gl].v[MP_GL_ACT] = 1;                                            // Act on, with the note released (its tail: the 50 ms release)
    engine_synth_set_params(&r, &p);
    for (int b = 0; b < 10; b++) engine_synth_render(buf.data(), 256);
    double ss = 0;
    for (int b = 0; b < 20; b++) {
        engine_synth_render(buf.data(), 256);
        for (int16_t x : buf) ss += static_cast<double>(x) * x;
    }
    const double held = std::sqrt(ss / (20.0 * 512));
    r.slot[gl].v[MP_GL_DIV] = 7; r.slot[gl].v[MP_GL_MODE] = 1; r.slot[gl].v[MP_GL_ACT] = 0;
    engine_synth_set_params(&r, &p);
    engine_synth_render(buf.data(), 256);
    std::printf("    the released note repeated: rms %.0f; %u rebuilds (Act, Div, Mode)\n", held, engine_synth_build_count() - before);
    CHECK(held > 1000.0);
    CHECK_EQ(engine_synth_build_count(), before);
    engine_synth_shutdown();
}
