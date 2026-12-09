// The Limiter (LM) in the rack (the user, 2026-12-08): a cheap effect (per voice before a Para point, shared after it or in row M, in a
// pads FX chain), Drv / Ceil / Rel as the engine's values, Drv a modulation target in dB.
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

// A saw (A2) into OUT, two voices, a flat amp envelope.
void make_rack(rack_t &r, synth_params_t &p) {
    synth_params_default(&p);
    rack_clear(&r);
    CHECK(rack_insert_row(&r, 0, 0, MOD_OSC));
    r.slot[0].v[MP_OC_WAVE] = static_cast<float>(rack_wave_pos(3));
    r.cfg.type = SYNTH_MODULAR;
    r.cfg.voices = 2;
    rack_cables_from_rows(&r);
    p.amp_env.attack_ms = 1; p.amp_env.decay_ms = 1; p.amp_env.sustain = 1.0f; p.amp_env.release_ms = 50;
    p.amp_env.a_curve = p.amp_env.d_curve = p.amp_env.r_curve = 0;
}

int node_of_slot(const rack_t &r, int slot) { return RN_MODULES + 2 * (r.slot[slot].id % 100); }
int on_path(rack_t &r, module_type_t t) { const int k = rack_audio_cable(&r, 0, RACK_OUT, 0); CHECK(k >= 0); return rack_insert_on_cable(&r, k, t); }
const NodeDesc *node(const RackGraph &rg, int id) {
    for (int i = 0; i < rg.g.n_nodes; i++) if (rg.g.node[i].id == id) return &rg.g.node[i];
    return nullptr;
}
bool loads(const rack_t &r, const synth_params_t &p, RackGraph &rg) {
    DspRig rig;
    return rack_graph_build(r, p, rig.eng.registry(), rg) && rig.eng.load(rg.g, 2) == Err::Ok;
}
// The left channel's peak over the second half of 0.3 s of A2 held.
double peak(const rack_t &r, const synth_params_t &p) {
    std::vector<uint8_t> fast(6u << 20), bulk(6u << 20);
    CHECK_EQ(engine_synth_init(fast.data(), fast.size(), bulk.data(), bulk.size()), 0);
    engine_synth_build(&r, &p);
    engine_synth_note_on(45);
    const int frames = static_cast<int>(0.3 * engine_synth_sample_rate()) / 256 * 256;
    std::vector<int16_t> buf(static_cast<size_t>(frames) * 2);
    engine_synth_render(buf.data(), frames);
    engine_synth_shutdown();
    double pk = 0;
    for (int i = frames / 2; i < frames; i++) pk = std::fmax(pk, std::fabs(static_cast<double>(buf[static_cast<size_t>(i) * 2])));
    return pk;
}

}  // namespace

TEST(limiter_is_a_cheap_effect_with_its_drive_as_target) {
    CHECK(std::string(rack_type_code(MOD_LIMIT)) == "LM" && std::string(rack_type_name(MOD_LIMIT)) == "Limiter");
    CHECK(rack_is_fx(MOD_LIMIT) && !rack_type_shared_only(MOD_LIMIT) && !rack_type_voice_only(MOD_LIMIT));
    CHECK(std::string(rack_param_name(MOD_LIMIT, 0)) == "Drv" && rack_ms_target_ok(MOD_LIMIT, 0));
    const depth_unit_t *u = rack_depth_unit(MOD_LIMIT, 0);
    CHECK(u != nullptr && std::string(u->unit) == "dB" && u->max == static_cast<float>(kLimiterModDb));
    CHECK_EQ(rack_mix_param(MOD_LIMIT), -1);
}

// Per voice on the oscillator's path, once with its Para on, once after a delay in row M; its values as the engine's.
TEST(limiter_runs_where_it_sits_with_its_values) {
    struct Case { bool para, row_m; int type; };
    for (const Case &c : {Case{false, false, T_LIMITER_V}, Case{true, false, T_LIMITER}, Case{false, true, T_LIMITER}}) {
        rack_t r; synth_params_t p;
        make_rack(r, p);
        if (c.row_m) CHECK(rack_append(&r, MOD_DELAY) != RACK_NONE);
        const int lm = c.row_m ? rack_append(&r, MOD_LIMIT) : on_path(r, MOD_LIMIT);
        CHECK(lm != RACK_NONE);
        if (lm == RACK_NONE) continue;
        r.slot[lm].para = c.para;
        r.slot[lm].v[MP_LM_DRIVE] = 12; r.slot[lm].v[MP_LM_CEIL] = -3.5f; r.slot[lm].v[MP_LM_REL] = 250;
        RackGraph rg;
        CHECK(loads(r, p, rg));
        const NodeDesc *n = node(rg, node_of_slot(r, lm));
        CHECK(n != nullptr && n->type == c.type);
        CHECK(n != nullptr && n->param[LIM_DRIVE] == 120 && n->param[LIM_CEIL] == -35 && n->param[LIM_RELEASE] == 250);
    }
}

// Once (after the voices), with a lot of drive: the output stays under Ceil (the master limiter is off in these tests).
TEST(limiter_holds_the_sound_under_its_ceiling) {
    rack_t r; synth_params_t p;
    make_rack(r, p);
    const double dry = peak(r, p);
    const int lm = on_path(r, MOD_LIMIT);
    r.slot[lm].para = true;
    r.slot[lm].v[MP_LM_DRIVE] = 24; r.slot[lm].v[MP_LM_CEIL] = -6;
    const double ceil = 32768.0 * std::pow(10.0, -6.0 / 20.0), lim = peak(r, p);
    std::printf("    the saw's peak %.0f; +24 dB into -6 dB: %.0f (ceiling %.0f)\n", dry, lim, ceil);
    CHECK(lim <= ceil + 1);
    CHECK(lim > ceil * 0.95);
}

// An LFO cabled onto Drv: a parameter cable into the limiter's drive, its depth in dB of the 24 a full cable means.
TEST(a_modulator_moves_the_limiters_drive) {
    rack_t r; synth_params_t p;
    make_rack(r, p);
    const int lm = on_path(r, MOD_LIMIT), lf = rack_add(&r, MOD_LFO);
    CHECK(rack_mod_connect(&r, lf, lm, 0));
    RackGraph rg;
    CHECK(loads(r, p, rg));
    int k = -1;
    for (int e = 0; e < rg.g.n_edges; e++) {
        const EdgeDesc &d = rg.g.edge[e];
        if (d.src_id == node_of_slot(r, lf) && d.dst_id == node_of_slot(r, lm) && d.dst_kind == Dst::Param && d.dst_port == LIM_DRIVE) k = e;
    }
    CHECK(k >= 0);
    CHECK(k >= 0 && std::abs(rg.g.edge[k].depth - 32768 * 6 / kLimiterModDb) < 400);   // the dB unit's default: 6 dB
}

TEST(the_pads_fx_chains_take_the_limiter) {
    rack_t fx;
    rack_init_fx(&fx);
    CHECK(rack_insert_row(&fx, 0, 0, MOD_LIMIT));
    synth_config_t cfg;
    synth_config_init(&cfg);
    DspRig rig;
    register_sampler_modules(rig.eng.registry());
    RackGraph rg;
    CHECK(pads_graph_build(fx, cfg, rig.eng.registry(), rg));
    int n = 0;
    for (int i = 0; i < rg.g.n_nodes; i++) n += rg.g.node[i].type == T_LIMITER;
    CHECK_EQ(n, 1);
}
