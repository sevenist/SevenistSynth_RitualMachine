// Sync, the chorus' Rate and Dpth and the saturator's Auto from the rack to the engine (ADR-092): the parameters the graph gets, a graph that loads,
// an LFO and a delay heard at the machine clock's tempo.
#include <cmath>
#include <vector>
#include "rig.h"
#include "rack_m.h"
#include "engine/core/tempo_sync.h"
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

int node_of_slot(const rack_t &r, int slot) { return RN_MODULES + 2 * (r.slot[slot].id % 100); }

struct Built {
    rack_t r;
    synth_params_t p;
    RackGraph rg;
    int k = -1;
    explicit Built(module_type_t t) {
        synth_params_default(&p);
        rack_clear(&r);
        CHECK(rack_insert_row(&r, 0, 0, MOD_OSC));
        r.cfg.type = SYNTH_MODULAR;
        r.cfg.voices = 2;
        rack_cables_from_rows(&r);
        k = rack_is_modulator(t) ? rack_add(&r, t) : rack_append(&r, t);
        CHECK(k != RACK_NONE);
        if (rack_is_modulator(t)) CHECK(rack_set_target(&r, k, 0, 0));
    }
    bool build() {
        DspRig rig;
        return rack_graph_build(r, p, rig.eng.registry(), rg) && rig.eng.load(rg.g, 2) == Err::Ok;
    }
    // The value of parameter `param` of the module's node (the graph as it was built).
    int32_t at(int param) {
        for (int i = 0; i < rg.g.n_nodes; i++) if (rg.g.node[i].id == node_of_slot(r, k)) return rg.g.node[i].param[param];
        return -99999;
    }
};

}  // namespace

TEST(sync_of_the_rack_reaches_every_module) {
    struct C { module_type_t t; int mp, param; };
    for (const C &c : {C{MOD_LFO, MP_LF_SYNC, LFO_SYNC}, C{MOD_RANDOM, MP_RN_SYNC, RND_SYNC}, C{MOD_TREM, MP_TR_SYNC, TRM_SYNC}, C{MOD_PHASER, MP_PH_SYNC, PHS_SYNC},
                       C{MOD_FLANGER, MP_PH_SYNC, FLG_SYNC}, C{MOD_DELAY, MP_DL_SYNC, DLY_SYNC}}) {
        Built b(c.t);
        CHECK(b.build());
        CHECK_EQ(b.at(c.param), 0);
        const int most = static_cast<int>(rack_mparam_desc(c.t, c.mp)->max);
        for (int k = 1; k <= most; k++) {
            b.r.slot[b.k].v[c.mp] = static_cast<float>(k);
            CHECK(b.build());
            const int len = b.at(c.param);
            CHECK_EQ(len, c.t == MOD_DELAY ? k + SYNC_2 - 1 : k);
            CHECK_NEAR(sync_units(len) / 48.0, rack_sync_beats(&b.r.slot[b.k]), 1e-6);           // the application's lengths are the engine's
        }
        CHECK_EQ(b.at(c.param), SYNC_32T);
    }
}

TEST(chorus_rate_and_depth_and_the_saturators_auto_reach_the_engine) {
    Built b(MOD_CHORUS);
    CHECK(b.build());
    CHECK_EQ(b.at(CHR_RATE), 0); CHECK_EQ(b.at(CHR_DEPTH), 4096);                               // as new: the mode itself
    b.r.slot[b.k].v[MP_CH_RATE] = 2; b.r.slot[b.k].v[MP_CH_DEPTH] = 50;
    CHECK(b.build());
    CHECK_EQ(b.at(CHR_RATE), 3072); CHECK_EQ(b.at(CHR_DEPTH), 2048);
    b.r.slot[b.k].v[MP_CH_RATE] = 10; b.r.slot[b.k].v[MP_CH_DEPTH] = 165;
    CHECK(b.build());
    CHECK(b.at(CHR_RATE) <= kChorusRateMax && b.at(CHR_RATE) > kChorusRateMax - 4);
    CHECK(b.at(CHR_DEPTH) <= kChorusDepthMax && b.at(CHR_DEPTH) > kChorusDepthMax - 4);
    // a shared envelope follower aimed at them
    const int ef = rack_add(&b.r, MOD_FOLLOW), ch = b.k;
    CHECK(ef != RACK_NONE);
    CHECK(rack_audio_connect(&b.r, 0, ef, 0));
    for (int prm = 1; prm <= 2; prm++) {
        CHECK(rack_ms_target_ok(MOD_CHORUS, prm));
        CHECK(rack_set_target(&b.r, ef, ch, prm));
        CHECK(b.build());
        bool there = false;
        for (int e = 0; e < b.rg.g.n_edges; e++)
            there |= b.rg.g.edge[e].dst_id == node_of_slot(b.r, ch) && b.rg.g.edge[e].dst_kind == Dst::Param && b.rg.g.edge[e].dst_port == (prm == 1 ? CHR_RATE : CHR_DEPTH);
        CHECK(there);
    }
    Built s(MOD_SAT);
    CHECK(s.build());
    CHECK_EQ(s.at(SHP_AUTO), 0);
    s.r.slot[s.k].v[MP_SA_AUTO] = 1;
    for (int m = 0; m < SHPM_N; m++) {
        s.r.slot[s.k].v[MP_SA_MODE] = static_cast<float>(m);
        CHECK(s.build());
        CHECK_EQ(s.at(SHP_AUTO), 1);
        CHECK_EQ(s.at(SHP_MODE), m);
    }
}

TEST(sync_heard_a_short_note_comes_back_a_dotted_8th_later) {
    static uint8_t fast[4u << 20], bulk[4u << 20];
    CHECK_EQ(engine_synth_init(fast, sizeof fast, bulk, sizeof bulk), 0);
    Built b(MOD_DELAY);
    rack_slot_t &dl = b.r.slot[b.k];
    dl.v[MP_DL_TIME] = 700; dl.v[MP_DL_FB] = 0; dl.v[MP_DL_MIX] = 0.5f; dl.v[MP_DL_PONG] = 0;
    dl.v[MP_DL_SYNC] = 5;                                                                       // 1/8D
    b.p.amp_env.attack_ms = 1; b.p.amp_env.release_ms = 5;
    engine_synth_build(&b.r, &b.p);
    for (int bpm : {120, 90}) {
        engine_synth_set_clock(bpm, 0);
        int16_t out[2 * kBlock];
        const double sr = engine_synth_sample_rate();
        auto run = [&](double s, std::vector<double> *y) {
            for (int i = 0; i < static_cast<int>(s * sr / kBlock); i++) {
                engine_synth_render(out, kBlock);
                double p = 0;
                for (int k = 0; k < kBlock; k++) p = std::fmax(p, std::abs(static_cast<int>(out[2 * k])));
                if (y) y->push_back(p);
            }
        };
        run(2.0, nullptr);
        std::vector<double> y;
        engine_synth_note_on(60);
        run(0.03, &y);
        engine_synth_note_off(60);
        run(1.0, &y);
        double dry = -1, echo = -1;
        const double blk = kBlock / sr;
        for (size_t i = 0; i < y.size(); i++) {
            const double t = static_cast<double>(i) * blk;
            if (y[i] < 500) continue;
            if (dry < 0) dry = t; else if (echo < 0 && t > dry + 0.15) echo = t;
        }
        std::printf("    at %d BPM the echo is %.3f s later (%.3f)\n", bpm, echo - dry, 60.0 / bpm * 0.75);
        CHECK_NEAR(echo - dry, 60.0 / bpm * 0.75, 0.004);
    }
    engine_synth_shutdown();
}
