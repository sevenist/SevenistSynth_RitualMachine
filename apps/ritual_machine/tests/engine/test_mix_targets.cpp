// A modulator aimed at a module's Mix (the user, 2026-11-29: ducking, dub throws): the Saturator, the Resonator and every effect with a Mix
// take it, per voice or shared, its depth in % of the whole range (the engines' ModLine: a line over the block).
#include <cmath>
#include <string>
#include <vector>
#include "rig.h"
#include "rack_m.h"
#include "engine/modules/fx_modules.h"
#include "engine/modules/fx2_modules.h"
#include "platform/engine/engine_synth.h"
#include "platform/engine/rack_graph.h"

extern "C" {
#include "core/rack.h"
#include "core/synth_config.h"
#include "core/synth_params.h"
}

using namespace tst;

namespace {

// Branch 1: a saw (A2) and the module under test after it, an LFO in the same row; row M empty. A flat amp envelope.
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

}  // namespace

TEST(every_mix_is_a_target_in_percent) {
    const module_type_t with_mix[] = {MOD_SAT, MOD_COMB, MOD_RING, MOD_PHASER, MOD_FLANGER, MOD_DELAY, MOD_REVERB, MOD_CHORUS,
                                      MOD_SPECTRAL, MOD_CAB, MOD_ENSEMBLE, MOD_HADAMARD, MOD_GLITCH};
    for (module_type_t t : with_mix) {
        const int k = rack_mix_param(t);
        CHECK(k >= 0);
        CHECK(std::string(rack_param_name(t, k)) == "Mix");
        const depth_unit_t *u = rack_depth_unit(t, k);
        CHECK(u != nullptr && std::string(u->unit) == "%");
        CHECK(rack_ms_target_ok(t, k));
    }
    CHECK_EQ(rack_mix_param(MOD_FILTER), -1);
    CHECK_EQ(rack_mix_param(MOD_COMP), -1);
}

// A module on the oscillator's path into OUT (ADR-054: onto that cable); its slot.
int on_path(rack_t &r, module_type_t t) { const int k = rack_audio_cable(&r, 0, RACK_OUT, 0); CHECK(k >= 0); return rack_insert_on_cable(&r, k, t); }

// Once (at the end, a heavy effect or a Para one): a global LFO's cable into the node's Mix; per voice (a cheap effect on the path, the
// resonator, the saturator): the voice LFO's.
TEST(a_modulator_reaches_a_mix_shared_or_per_voice) {
    struct Case { module_type_t t; bool row_m; int dst; };
    const Case cases[] = {{MOD_REVERB, true, RVB_MIX}, {MOD_DELAY, true, DLY_MIX}, {MOD_CHORUS, true, CHR_MIX}, {MOD_HADAMARD, true, HDM_MIX},
                          {MOD_PHASER, false, PHS_MIX}, {MOD_RING, false, SFT_MIX}, {MOD_COMB, false, CMB_MIX}, {MOD_SAT, false, SHP_MIX},
                          {MOD_SAT, true, SHP_MIX}};
    for (const Case &c : cases) {
        rack_t r; synth_params_t p;
        make_rack(r, p);
        const int fx = c.row_m ? rack_append(&r, c.t) : on_path(r, c.t);
        CHECK(fx != RACK_NONE);
        if (fx == RACK_NONE) continue;
        if (c.row_m && rack_can_para(&r, fx)) CHECK(rack_set_para(&r, fx, true));   // (the old row M ran once)
        CHECK(rack_insert_row(&r, r.count, 0, MOD_LFO));
        const int lfo = r.count - 1;
        CHECK(rack_mod_connect(&r, lfo, fx, rack_mix_param(c.t)));
        RackGraph rg;
        CHECK(loads(r, p, rg));
        const int k = param_cable(rg, node_of_slot(r, lfo), node_of_slot(r, fx), c.dst);
        std::printf("    %s (%s): LFO -> Mix %s\n", rack_type_code(c.t), c.row_m ? "shared" : "voice", k >= 0 ? "wired" : "MISSING");
        CHECK(k >= 0);
    }
}

// Ducking: a follower on the oscillator, aimed at row M's delay Mix with -100 %: the cable is there (a voice source, a shared target: a send
// bus, no delayed cable), and the knobs of the depth stay live.
TEST(a_follower_ducks_a_shared_delays_mix) {
    rack_t r; synth_params_t p;
    make_rack(r, p);
    CHECK(rack_insert_row(&r, 1, 0, MOD_FOLLOW));
    const int ef = 1, dl = rack_append(&r, MOD_DELAY);
    CHECK(dl != RACK_NONE);
    CHECK(rack_audio_connect(&r, 0, ef, 0));
    CHECK(rack_mod_connect(&r, ef, dl, rack_mix_param(MOD_DELAY)));
    r.slot[ef].v[MP_EF_DEPTH] = -100.0f;
    RackGraph rg;
    CHECK(loads(r, p, rg));
    const int k = param_cable(rg, node_of_slot(r, ef), node_of_slot(r, dl), DLY_MIX);
    CHECK(k >= 0 && !rg.g.edge[k].delayed);
    CHECK(k >= 0 && rg.g.edge[k].depth < -32000);                          // -100 % = the whole range down
}
