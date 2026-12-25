// The oscillator's pitch modulation in the rack: the Fine target (cents) and the Qnt option that snaps a Pit modulation to semitones. The
// engine's side (what the oscillator does with them) is tested in framework/tests/test_math_mods.cpp.
#include <cstring>
#include <memory>
#include "rig.h"
#include "platform/engine/engine_synth.h"
#include "platform/engine/rack_graph.h"
#include "engine/modules/mi_osc.h"
#include "engine/modules/osc_engines.h"
#include "engine/modules/synth_modules.h"
extern "C" {
#include "core/rack.h"
#include "core/synth_params.h"
}

using namespace tst;
using namespace sc;

const Registry *engine_synth_registry();               // (engine_synth.cpp)

namespace {

// one oscillator (`wave`) and one LFO aimed at its parameter `prm`, Dpth `depth` (in the parameter's unit)
struct PitchApp {
    std::vector<uint8_t> fast = std::vector<uint8_t>(6u << 20), bulk = std::vector<uint8_t>(6u << 20);
    rack_t rack;
    synth_params_t params;
    std::unique_ptr<RackGraph> rg = std::unique_ptr<RackGraph>(new RackGraph);
    PitchApp(int wave, int prm, float depth, bool snap) {
        CHECK_EQ(engine_synth_init(fast.data(), fast.size(), bulk.data(), bulk.size()), 0);
        synth_params_default(&params);
        rack_clear(&rack);
        rack_insert(&rack, 0, MOD_OSC);
        rack_cables_from_rows(&rack);
        rack.slot[0].v[MP_OC_WAVE] = (float)wave;
        rack.slot[0].v[MP_OC_PSNAP] = snap ? 1.0f : 0.0f;
        rack.cfg.voices = 2;
        CHECK(rack_insert(&rack, 1, MOD_LFO));
        rack.slot[1].tgt_id = rack.slot[0].id;
        rack.slot[1].tgt_param = prm;
        rack.slot[1].v[rack_depth_index(MOD_LFO)] = depth;
        CHECK(rack_graph_build(rack, params, *engine_synth_registry(), *rg));
    }
    ~PitchApp() { engine_synth_shutdown(); }
    const NodeDesc *osc(int type) const { for (int i = 0; i < rg->g.n_nodes; i++) if (rg->g.node[i].type == type) return &rg->g.node[i]; return nullptr; }
    // the edge into the oscillator's parameter `dst`: its depth (the cable gain)
    bool edge_to(int type, int dst, q15 *gain) const {
        const NodeDesc *o = osc(type);
        for (int k = 0; o && k < rg->g.n_edges; k++)
            if (rg->g.edge[k].dst_id == o->id && rg->g.edge[k].dst_kind == Dst::Param && rg->g.edge[k].dst_port == dst) { *gain = rg->g.edge[k].depth; return true; }
        return false;
    }
};

}  // namespace

TEST(the_oscillator_has_a_fine_target_in_cents) {
    CHECK_EQ(rack_param_count(MOD_OSC), 5);
    CHECK(!strcmp(rack_param_name(MOD_OSC, 4), "Fine"));
    CHECK(rack_depth_unit(MOD_OSC, 4) != nullptr && !strcmp(rack_depth_unit(MOD_OSC, 4)->unit, "c"));
    for (int wave : {3, 10, 40}) {                                        // a classic wave, an engine, a model
        PitchApp a(wave, 4, 50.0f, false);                                // Dpth 50 cents
        const int id = rack_wave_id(wave), type = id >= OC_FIRST_MI ? T_MIOSC : (id >= OC_FIRST_ENGINE ? T_OSCX : T_OSC);
        const int dst = type == T_MIOSC ? MI_FINE : (type == T_OSCX ? OSCX_FINE : OSC_FINE);
        q15 gain = 0;
        CHECK(a.edge_to(type, dst, &gain));
        CHECK_NEAR(gain, 16384, 40);                                      // half a cable (a full one is 100 cents)
        q15 pit = 0;
        CHECK(!a.edge_to(type, type == T_MIOSC ? MI_PITCH : (type == T_OSCX ? OSCX_PITCH : OSC_PITCH), &pit));   // and nothing on the coarse input
    }
}

TEST(the_qnt_option_sets_the_oscillators_semitone_snap) {
    for (int wave : {3, 10, 40}) {
        const int id = rack_wave_id(wave), type = id >= OC_FIRST_MI ? T_MIOSC : (id >= OC_FIRST_ENGINE ? T_OSCX : T_OSC);
        const int ps = type == T_MIOSC ? MI_PSNAP : (type == T_OSCX ? OSCX_PSNAP : OSC_PSNAP);
        { PitchApp off(wave, 0, 3.0f, false); CHECK(off.osc(type) != nullptr && off.osc(type)->param[ps] == 0); }
        { PitchApp on(wave, 0, 3.0f, true); CHECK(on.osc(type) != nullptr && on.osc(type)->param[ps] == 1); }
    }
}

// ADR-083: the VOICES tab's estimate, from the engine's own registry: more voices cost more, and a fit comes out of it.
TEST(the_cpu_estimate_grows_with_the_voices) {
    PitchApp a(1, 0, 0.0f, false);
    audio_cpu_t two{}, eight{};
    engine_synth_cpu_estimate(&a.rack, &a.params, &two);
    CHECK(two.ok);
    CHECK_EQ(static_cast<int>(two.voices), 2);
    a.rack.cfg.voices = 8;
    engine_synth_cpu_estimate(&a.rack, &a.params, &eight);
    CHECK(eight.all_pct > two.all_pct);
    CHECK(two.all_pct > 0 && two.all_pct < 100);
    CHECK_EQ(static_cast<int>(eight.fit), static_cast<int>(two.fit));
    std::printf("    estimate: 2 voices %d %%, 8 voices %d %%, fit %d, rough %d\n", two.all_pct, eight.all_pct, two.fit, two.rough);
}
