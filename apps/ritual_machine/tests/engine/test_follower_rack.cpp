// The envelope follower (MOD_FOLLOW, "EF") in the rack: audio cables into it from any audio module, its targets like an LFO's. It runs
// per voice, or once when a source or a target of it is shared; a cable that closes a loop (it follows what it moves) is one block late.
// Every rack below must load (the plan refuses a loop without a late cable, and a shared node feeding a voice one directly).
#include <cmath>
#include <string>
#include <vector>
#include "rig.h"
#include "rack_m.h"
#include "platform/engine/engine_synth.h"
#include "platform/engine/rack_graph.h"

extern "C" {
#include "core/rack.h"
#include "core/synth_config.h"
#include "core/synth_params.h"
}

using namespace tst;

namespace {

// Branch 1: a saw (A2, 110 Hz) into a low-pass filter at 30 Hz (below it); a follower at the end of the branch's row. No effects, a flat amp envelope.
void make_rack(rack_t &r, synth_params_t &p) {
    synth_params_default(&p);
    rack_clear(&r);
    CHECK(rack_insert_row(&r, 0, 0, MOD_OSC));
    CHECK(rack_insert_row(&r, 1, 0, MOD_FILTER));
    CHECK(rack_insert_row(&r, 2, 0, MOD_FOLLOW));
    r.slot[0].v[MP_OC_WAVE] = static_cast<float>(rack_wave_pos(3));     // SawUp
    r.slot[1].v[MP_FL_CUT] = 30; r.slot[1].v[MP_FL_ENVAMT] = 0;
    r.cfg.type = SYNTH_MODULAR;
    r.cfg.voices = 2;
    rack_cables_from_rows(&r);                                          // (set up on rows: OC (-> FL) -> OUT, ADR-054)
    p.amp_env.attack_ms = 1; p.amp_env.decay_ms = 1; p.amp_env.sustain = 1.0f; p.amp_env.release_ms = 50;
    p.amp_env.a_curve = p.amp_env.d_curve = p.amp_env.r_curve = 0;
}

int node_of_slot(const rack_t &r, int slot) { return RN_MODULES + 2 * (r.slot[slot].id % 100); }
int type_of_node(const RackGraph &rg, int id) {
    for (int i = 0; i < rg.g.n_nodes; i++) if (rg.g.node[i].id == id) return rg.g.node[i].type;
    return -1;
}
// The cable from node `from` into parameter `param` of node `to`: its index, -1 when there is none.
int param_cable(const RackGraph &rg, int from, int to, int param) {
    for (int k = 0; k < rg.g.n_edges; k++) {
        const EdgeDesc &e = rg.g.edge[k];
        if (e.src_id == from && e.dst_id == to && e.dst_kind == Dst::Param && e.dst_port == param) return k;
    }
    return -1;
}
int cables_into(const RackGraph &rg, int node) {
    int n = 0;
    for (int k = 0; k < rg.g.n_edges; k++) n += rg.g.edge[k].dst_id == node && rg.g.edge[k].dst_kind == Dst::In;
    return n;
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

TEST(the_follower_takes_audio_cables_and_gives_none) {
    rack_t r; synth_params_t p;
    make_rack(r, p);
    CHECK(std::string(rack_type_code(MOD_FOLLOW)) == "EF");
    CHECK(rack_is_modulator(MOD_FOLLOW) && rack_can_target(MOD_FOLLOW) && !rack_is_audio(MOD_FOLLOW) && rack_takes_audio(MOD_FOLLOW));
    CHECK_EQ(rack_depth_index(MOD_FOLLOW), MP_EF_DEPTH);
    CHECK_EQ(rack_audio_ins(&r, 2), 0);                                 // (no chain into it: it is not in the row's chain)
    CHECK(rack_audio_can(&r, 0, 2, 0, nullptr, 0));                        // an oscillator into it
    CHECK(rack_audio_can(&r, 1, 2, 0, nullptr, 0));                        // a filter's output
    CHECK(!rack_audio_can(&r, 2, 1, 0, nullptr, 0));                       // nothing comes out of it
    CHECK(rack_audio_connect(&r, 0, 2, 0));
    CHECK_EQ(rack_audio_ins(&r, 2), 1);
    CHECK(!rack_slot_is_shared(&r, 2));
    RackGraph rg;
    CHECK(loads(r, p, rg));
    CHECK_EQ(type_of_node(rg, node_of_slot(r, 2)), -1);                 // no target: no node (no CPU)
}

TEST(a_follower_on_the_oscillator_opens_the_filter_per_voice) {
    rack_t r; synth_params_t p;
    make_rack(r, p);
    const double closed = rms(r, p);
    CHECK(rack_audio_connect(&r, 0, 2, 0));                                // it listens to the oscillator
    CHECK(rack_mod_connect(&r, 2, 1, 0));                               // and moves the cutoff
    r.slot[2].v[MP_EF_DEPTH] = 5.0f;                                    // +5 octaves at full level
    RackGraph rg;
    CHECK(loads(r, p, rg));
    const int ef = node_of_slot(r, 2), fl = node_of_slot(r, 1);
    CHECK_EQ(type_of_node(rg, ef), T_FOLLOW_V);
    CHECK_EQ(cables_into(rg, ef), 1);
    const int k = param_cable(rg, ef, fl, FLT_CUTOFF);
    CHECK(k >= 0 && !rg.g.edge[k].delayed);                             // no loop: a direct cable
    const double open = rms(r, p);
    std::printf("    filter at 30 Hz: rms %.0f; opened by the follower: %.0f\n", closed, open);
    CHECK(open > closed * 2.0);
}

TEST(a_follower_on_its_own_target_closes_the_loop_one_block_late) {
    rack_t r; synth_params_t p;
    make_rack(r, p);
    CHECK(rack_audio_connect(&r, 1, 2, 0));                                // it listens to the filter
    CHECK(rack_mod_connect(&r, 2, 1, 0));                               // and moves that filter's cutoff
    CHECK(rack_mod_connect(&r, 2, 0, 1));                               // and the oscillator's level (before the filter)
    RackGraph rg;
    CHECK(loads(r, p, rg));
    const int ef = node_of_slot(r, 2);
    const int kf = param_cable(rg, ef, node_of_slot(r, 1), FLT_CUTOFF), ko = param_cable(rg, ef, node_of_slot(r, 0), OSC_LEVEL);
    CHECK(kf >= 0 && rg.g.edge[kf].delayed);
    CHECK(ko >= 0 && rg.g.edge[ko].delayed);
    CHECK(rms(r, p) > 10.0);
}

TEST(a_follower_of_a_shared_module_runs_once_and_reaches_the_voices_late) {
    rack_t r; synth_params_t p;
    make_rack(r, p);
    const int m = rack_append(&r, MOD_FILTER);                           // at the end, run once (its Para on: the old row M)
    CHECK(m != RACK_NONE && rack_set_para(&r, m, true));
    r.slot[m].v[MP_FL_CUT] = 15000;
    const int ef = 2;
    CHECK(rack_audio_connect(&r, m, ef, 0));
    CHECK(rack_slot_is_shared(&r, ef));
    CHECK(rack_mod_connect(&r, ef, 1, 0));                              // a voice target: branch 1's filter
    CHECK(rack_mod_connect(&r, ef, m, 0));                              // and a shared one: its own source (a loop)
    RackGraph rg;
    CHECK(loads(r, p, rg));
    const int n = node_of_slot(r, ef);
    CHECK_EQ(type_of_node(rg, n), T_FOLLOW_G);
    const int kv = param_cable(rg, n, node_of_slot(r, 1), FLT_CUTOFF), ks = param_cable(rg, n, node_of_slot(r, m), FLT_CUTOFF);
    CHECK(kv >= 0 && rg.g.edge[kv].delayed);                            // shared -> a voice: one block late
    CHECK(ks >= 0 && rg.g.edge[ks].delayed);                            // its own source
    CHECK(rms(r, p) > 10.0);
}

TEST(a_voice_source_into_a_follower_of_a_shared_target_comes_on_a_send_bus) {
    rack_t r; synth_params_t p;
    make_rack(r, p);
    const int m = rack_append(&r, MOD_FILTER);
    CHECK(m != RACK_NONE && rack_set_para(&r, m, true));                 // (run once: the old row M)
    r.slot[m].v[MP_FL_CUT] = 300;
    const int ef = 2;
    CHECK(rack_audio_connect(&r, 0, ef, 0));                               // the oscillator (per voice)
    CHECK(!rack_slot_is_shared(&r, ef));
    CHECK(rack_mod_connect(&r, ef, m, 0));                              // row M's cutoff: the follower runs once, on the voices' sum
    CHECK(rack_slot_is_shared(&r, ef));
    RackGraph rg;
    CHECK(loads(r, p, rg));
    const int n = node_of_slot(r, ef);
    CHECK_EQ(type_of_node(rg, n), T_FOLLOW_G);
    CHECK_EQ(cables_into(rg, n), 1);                                    // the send bus
    const int ks = param_cable(rg, n, node_of_slot(r, m), FLT_CUTOFF);
    CHECK(ks >= 0 && !rg.g.edge[ks].delayed);                           // after the voices: no loop
    CHECK(rms(r, p) > 10.0);
}

TEST(the_followers_knobs_never_rebuild_the_graph) {
    rack_t r; synth_params_t p;
    make_rack(r, p);
    CHECK(rack_audio_connect(&r, 0, 2, 0));
    CHECK(rack_mod_connect(&r, 2, 1, 0));
    std::vector<uint8_t> fast(6u << 20), bulk(6u << 20);
    CHECK_EQ(engine_synth_init(fast.data(), fast.size(), bulk.data(), bulk.size()), 0);
    engine_synth_build(&r, &p);
    int16_t buf[2 * 256];
    engine_synth_note_on(57);
    engine_synth_render(buf, 256);
    const unsigned before = engine_synth_build_count();
    for (int i = 0; i < rack_mparam_count(MOD_FOLLOW); i++) {
        if (i == MP_EF_MODE) { CHECK(!rack_mparam_is_continuous(MOD_FOLLOW, i)); continue; }       // (the choice: below)
        CHECK(rack_mparam_is_continuous(MOD_FOLLOW, i));
        for (int s = 0; s <= 20; s++) {
            rack_mparam_set_norm(&r.slot[2], i, static_cast<float>(s) / 20.0f);
            engine_synth_set_params(&r, &p);
            engine_synth_render(buf, 256);
        }
        rack_mparam_reset(&r.slot[2], i);
    }
    r.slot[2].v[MP_EF_MODE] = 1;                                         // Env -> Gate: a value of the node, not a new graph
    engine_synth_set_params(&r, &p);
    engine_synth_render(buf, 256);
    std::printf("    %u rebuilds over the knobs and the mode (last: %s)\n", engine_synth_build_count() - before, engine_synth_build_reason());
    CHECK_EQ(engine_synth_build_count(), before);
    engine_synth_shutdown();
}

// Mode Gate (2026-12-26): the follower as a comparator. The oscillator's level (a saw, about 0.5) against Thr: below it the gate stays shut and the filter closed, above it the
// gate opens it at full depth.
TEST(a_follower_in_gate_mode_opens_the_filter_only_above_its_threshold) {
    rack_t r; synth_params_t p;
    make_rack(r, p);
    const double closed = rms(r, p);
    CHECK(rack_audio_connect(&r, 0, 2, 0));
    CHECK(rack_mod_connect(&r, 2, 1, 0));
    r.slot[2].v[MP_EF_DEPTH] = 5.0f;
    r.slot[2].v[MP_EF_MODE] = 1;                                        // Gate
    r.slot[2].v[MP_EF_GAIN] = 1;
    RackGraph rg;
    r.slot[2].v[MP_EF_THR] = 1.0f;                                      // the level never gets there
    CHECK(loads(r, p, rg));
    const int ef = node_of_slot(r, 2);
    CHECK_EQ(type_of_node(rg, ef), T_FOLLOW_V);
    int mode = -1, thr = -1;
    for (int i = 0; i < rg.g.n_nodes; i++) if (rg.g.node[i].id == ef) { mode = rg.g.node[i].param[FOL_MODE]; thr = rg.g.node[i].param[FOL_THRESH]; }
    CHECK_EQ(mode, 1);
    CHECK_EQ(thr, 32767);
    const double shut = rms(r, p);
    r.slot[2].v[MP_EF_THR] = 0.05f;                                     // a low level: the gate opens at once
    const double open = rms(r, p);
    std::printf("    filter at 30 Hz: rms %.0f; threshold 1.0 (never on): %.0f; threshold 0.05 (on): %.0f\n", closed, shut, open);
    CHECK(shut < closed * 1.5);
    CHECK(open > closed * 2.0);
}
