// FM's voice as a modulation target in the rack (ADR-058): its pitch, its feedback, each operator's level and ratio, from an LFO, an
// envelope, the velocity, a motion sequencer's lane, a follower of the voice itself.
#include <cmath>
#include <string>
#include <vector>
#include "rig.h"
#include "platform/engine/dx7_convert.h"
#include "platform/engine/rack_graph.h"

extern "C" {
#include "core/rack.h"
#include "core/synth_config.h"
#include "core/synth_params.h"
}

using namespace tst;

namespace {

void make_fm(rack_t &r, synth_params_t &p) {
    synth_params_default(&p);
    rack_clear(&r);
    r.cfg.type = SYNTH_FM;
    r.cfg.voices = 2;
    r.cfg.fm_patch = DX7_INIT;
    dx7_load_factory(&r.cfg.fm, DX7_INIT);
}
int node_of_slot(const rack_t &r, int slot) { return RN_MODULES + 2 * (r.slot[slot].id % 100); }
const EdgeDesc *cable_to(const RackGraph &rg, int from, int param) {
    for (int k = 0; k < rg.g.n_edges; k++) {
        const EdgeDesc &e = rg.g.edge[k];
        if (e.src_id == from && e.dst_id == RN_DX7 && e.dst_kind == Dst::Param && e.dst_port == param) return &e;
    }
    return nullptr;
}
// The rack built and played (A4 held): the output after `from` s, `len` s of it.
std::vector<double> play(const rack_t &r, const synth_params_t &p, RackGraph &rg, double from, double len) {
    DspRig rig;
    std::vector<double> y;
    const bool ok = rack_graph_build(r, p, rig.eng.registry(), rg) && rig.eng.load(rg.g, 2) == Err::Ok;
    CHECK(ok);
    if (!ok) return y;
    CHECK(rig.eng.set_blob(RN_DX7, &rg.fm_patch, sizeof rg.fm_patch));
    rig.run(1);
    rig.eng.note_on(69, 100);
    rig.run(DspRig::blocks_for(from));
    rig.run(DspRig::blocks_for(len), &y);
    return y;
}

}  // namespace

TEST(fm_voice_targets_are_named_and_cycled) {
    rack_t r; synth_params_t p;
    make_fm(r, p);
    const int dl = rack_append(&r, MOD_DELAY), lf = rack_add(&r, MOD_LFO);
    CHECK(dl != RACK_NONE && lf != RACK_NONE);
    // Tgt: none, the delay, FM, OP1 .. OP6, none; Prm: the two of that target
    const char *want[] = {"2 DL", "FM", "OP1", "OP2", "OP3", "OP4", "OP5", "OP6"};
    char nm[16];
    snprintf(nm, sizeof nm, "%d DL", r.slot[dl].id);
    want[0] = nm;
    for (int dir = 1; dir >= -1; dir -= 2) {
        r.slot[lf].tgt_id = 0; r.slot[lf].tgt_param = 0;
        for (int k = 0; k < 8; k++) {
            rack_cycle_target(&r, lf, dir);
            char got[8];
            rack_target_name(&r, rack_target(&r, r.slot[lf].tgt_id), r.slot[lf].tgt_param, got, sizeof got);
            CHECK(std::string(got) == want[dir > 0 ? k : 7 - k]);
        }
        rack_cycle_target(&r, lf, dir);
        CHECK_EQ(r.slot[lf].tgt_id, 0);
    }
    CHECK(rack_set_target(&r, lf, RACK_VOICE, VP_LEVEL1 + 2));
    CHECK(std::string(rack_target_unit(&r, r.slot[lf].tgt_id, r.slot[lf].tgt_param)->unit) == "%");
    rack_cycle_param(&r, lf, 1);
    CHECK_EQ(r.slot[lf].tgt_param, VP_RATIO1 + 2);
    CHECK(std::string(rack_target_param(&r, RACK_VOICE, VP_RATIO1 + 2)) == "Ratio");
    CHECK(std::string(rack_target_unit(&r, r.slot[lf].tgt_id, r.slot[lf].tgt_param)->unit) == "st");
    rack_cycle_param(&r, lf, 1);
    CHECK_EQ(r.slot[lf].tgt_param, VP_LEVEL1 + 2);
    CHECK(!rack_set_target(&r, lf, RACK_VOICE, VP_COUNT));
    // a second target: a cable; Disconnect all takes both
    CHECK(rack_mod_connect(&r, lf, RACK_VOICE, VP_PITCH));
    CHECK_EQ(rack_mod_targets(&r, lf), 2);
    rack_mod_t m[RACK_MODS_MAX];
    CHECK_EQ(rack_mods(&r, m, RACK_MODS_MAX), 2);
    CHECK(m[0].to == RACK_VOICE && m[0].cable == -1 && m[1].param == VP_PITCH && m[1].cable >= 0);
    rack_cable_cycle_param(&r, m[1].cable, 1);
    CHECK_EQ(r.cable[m[1].cable].param, VP_FB);
    CHECK(rack_unlink(&r, lf));
    CHECK_EQ(rack_mods(&r, m, RACK_MODS_MAX), 0);
    // a lane: every pair, the voice's 14 among them
    const int ms = rack_add(&r, MOD_MSEQ);
    ms_lane_t *l = &rack_ms(&r, ms)->lane[0];
    int voice = 0;
    for (int k = 0; k < 40; k++) { rack_ms_cycle_target(&r, ms, 0, 1); if (l->tgt_id == 0) break; voice += l->tgt_id == RACK_ID_VOICE; }
    CHECK_EQ(voice, VP_COUNT);
    // a type without a voice to modulate (the input): no such target, and what aimed there aims at nothing
    CHECK(rack_set_target(&r, lf, RACK_VOICE, VP_PITCH));
    r.cfg.type = SYNTH_INPUT;
    CHECK(rack_target(&r, RACK_ID_VOICE) == RACK_NONE && rack_mod_targets(&r, lf) == 0 && !rack_mod_can(&r, lf, RACK_VOICE, nullptr, 0));
    RackGraph rg;
    DspRig rig;
    CHECK(rack_graph_build(r, p, rig.eng.registry(), rg));
}

TEST(fm_modulators_reach_the_voice_per_voice) {
    const struct { module_type_t type; int param, dst; float depth, range; } cases[] = {
        {MOD_LFO, VP_PITCH, DX7_PITCH, 12, 96}, {MOD_ENV, VP_LEVEL1 + 1, DX7_LEVEL1 + 1, 50, 100}, {MOD_EG, VP_RATIO1 + 5, DX7_RATIO1 + 5, -24, 96},
        {MOD_VEL, VP_FB, DX7_FB, 40, 100}};
    for (const auto &c : cases) {
        rack_t r; synth_params_t p;
        make_fm(r, p);
        rack_append(&r, MOD_DELAY);
        const int m = rack_add(&r, c.type);
        CHECK(rack_mod_connect(&r, m, RACK_VOICE, c.param));
        r.slot[m].v[rack_depth_index(c.type)] = c.depth;
        RackGraph rg;
        play(r, p, rg, 0.01, 0.01);
        const EdgeDesc *e = cable_to(rg, c.type == MOD_VEL ? static_cast<int>(RN_NOTE) : node_of_slot(r, m), c.dst);
        CHECK(e != nullptr && !e->delayed);
        if (e) CHECK_NEAR(e->depth, c.depth / c.range * 32767, 2);
    }
}

// Heard: an LFO on the carrier's level is a tremolo; the velocity to a modulator's level makes a harder note brighter.
TEST(fm_modulation_is_heard) {
    rack_t r; synth_params_t p;
    make_fm(r, p);
    const int lf = rack_add(&r, MOD_LFO);
    r.slot[lf].v[MP_LF_RATE] = 5;
    CHECK(rack_mod_connect(&r, lf, RACK_VOICE, VP_LEVEL1));
    r.slot[lf].v[MP_LF_DEPTH] = 30;
    RackGraph rg;
    const std::vector<double> y = play(r, p, rg, 0.1, 0.6);
    double lo = 1e9, hi = 0;
    const size_t win = static_cast<size_t>(kSampleRate / 100);
    for (size_t at = 0; at + win < y.size(); at += win) {
        double s = 0;
        for (size_t i = at; i < at + win; i++) s += y[i] * y[i];
        const double v = std::sqrt(s / static_cast<double>(win));
        lo = std::min(lo, v); hi = std::max(hi, v);
    }
    std::printf("    the tremolo: %.1f dB deep\n", 20 * std::log10(hi / lo));
    CHECK_NEAR(20 * std::log10(hi / lo), 0.30 * 99 / 8 * 6.02, 2.5);       // (99 is the top: only the lower half of the LFO is heard)
}

// A lane of a motion sequencer, and a follower that listens to the voice (it runs once, its cable a block late: no loop in the graph).
TEST(fm_lanes_and_followers_reach_the_voice) {
    rack_t r; synth_params_t p;
    make_fm(r, p);
    const int dl = rack_append(&r, MOD_DELAY), ms = rack_add(&r, MOD_MSEQ), ef = rack_add(&r, MOD_FOLLOW);
    CHECK(dl != RACK_NONE && ms != RACK_NONE && ef != RACK_NONE);
    ms_lane_t *l = &rack_ms(&r, ms)->lane[3];
    l->tgt_id = RACK_ID_VOICE; l->tgt_param = VP_RATIO1 + 1; l->depth = 24;
    rack_voice_own(&r);
    CHECK(rack_audio_connect(&r, RACK_VOICE, ef, 0));
    CHECK(rack_mod_connect(&r, ef, RACK_VOICE, VP_FB));
    RackGraph rg;
    play(r, p, rg, 0.05, 0.05);
    const EdgeDesc *e = cable_to(rg, node_of_slot(r, ms), DX7_RATIO1 + 1);
    CHECK(e != nullptr && e->src_port == 3);
    const EdgeDesc *f = cable_to(rg, node_of_slot(r, ef), DX7_FB);
    CHECK(f != nullptr && f->delayed);
}
