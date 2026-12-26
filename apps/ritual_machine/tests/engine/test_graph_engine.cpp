// The synth's graph through the engine (ADR-054): parallel paths, a mixer's levels and pans live, Para on any processor, effects per
// voice or once, modulators where their target runs, the amp as a Gain and an envelope, the release fade of a path with no envelope;
// through the production path (rack_t -> the bridge -> the engine -> stereo samples).
#include <algorithm>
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

struct GApp {
    std::vector<uint8_t> fast, bulk;
    rack_t rack;
    synth_params_t params;
    GApp() : fast(6u << 20), bulk(6u << 20) {
        CHECK_EQ(engine_synth_init(fast.data(), fast.size(), bulk.data(), bulk.size()), 0);
        synth_params_default(&params);
        rack_clear(&rack);
        rack.cfg.voices = 4;
        rack.cfg.mono = 0;
    }
    ~GApp() { engine_synth_shutdown(); }
    // a sine oscillator `coarse` semitones up into a wide-open filter; returns the filter's slot (the oscillator is the slot before it)
    int chain(int coarse) {
        const int o = rack_add(&rack, MOD_OSC), f = rack_add(&rack, MOD_FILTER);
        CHECK(o != RACK_NONE && f != RACK_NONE);
        rack.slot[o].v[MP_OC_WAVE] = 0;
        rack.slot[o].v[MP_OC_COARSE] = static_cast<float>(coarse);
        rack.slot[f].v[MP_FL_CUT] = 15000;
        rack.slot[f].v[MP_FL_ENVAMT] = 0;
        CHECK(rack_audio_connect(&rack, o, f, 0));
        return f;
    }
    void out(int slot) { CHECK(rack_audio_connect(&rack, slot, RACK_OUT, 0)); }
    // an envelope on a Gain's level (the amp): A 1 ms, full sustain, release `rel_ms`
    int amp_env(int gain, double rel_ms) {
        const int e = rack_add(&rack, MOD_ENV);
        CHECK(e != RACK_NONE && rack_set_target(&rack, e, gain, 0));
        rack.slot[gain].v[MP_GN_LVL] = 0;
        rack.slot[e].v[MP_EN_A] = 1; rack.slot[e].v[MP_EN_D] = 1; rack.slot[e].v[MP_EN_S] = 1; rack.slot[e].v[MP_EN_R] = static_cast<float>(rel_ms);
        rack.slot[e].v[MP_EN_DEPTH] = 100;
        rack.slot[e].v[MP_EN_ACV] = rack.slot[e].v[MP_EN_DCV] = rack.slot[e].v[MP_EN_RCV] = 0;
        return e;
    }
    void build() { engine_synth_build(&rack, &params); }
    std::vector<double> run(double seconds, std::vector<double> *right = nullptr) {
        const int frames = static_cast<int>(seconds * engine_synth_sample_rate());
        std::vector<int16_t> buf(static_cast<size_t>(frames) * 2);
        for (int done = 0; done < frames;) {
            const int n = std::min(frames - done, 173);
            engine_synth_render(&buf[static_cast<size_t>(done) * 2], n);
            done += n;
        }
        std::vector<double> l(static_cast<size_t>(frames));
        if (right) right->assign(static_cast<size_t>(frames), 0.0);
        for (int i = 0; i < frames; i++) { l[static_cast<size_t>(i)] = buf[static_cast<size_t>(i) * 2]; if (right) (*right)[static_cast<size_t>(i)] = buf[static_cast<size_t>(i) * 2 + 1]; }
        return l;
    }
};

double tone(const std::vector<double> &x, double hz) {                   // single-bin DFT magnitude, normalised to the length
    const double w = 2 * 3.14159265358979323846 * hz / engine_synth_sample_rate();
    double re = 0, im = 0;
    for (size_t i = 0; i < x.size(); i++) { re += x[i] * std::cos(w * static_cast<double>(i)); im -= x[i] * std::sin(w * static_cast<double>(i)); }
    return std::sqrt(re * re + im * im) / static_cast<double>(x.size());
}
double hz(int note) { return 440.0 * std::pow(2.0, (note - 69) / 12.0); }

int count_type(const RackGraph &rg, int type) {
    int n = 0;
    for (int i = 0; i < rg.g.n_nodes; i++) n += rg.g.node[i].type == type;
    return n;
}
// The graph the bridge makes of a rack (a rig's registry has every module type).
const RackGraph &graph_of(const rack_t &r, const synth_params_t &p) {
    static RackGraph rg;
    DspRig rig;
    CHECK(rack_graph_build(r, p, rig.eng.registry(), rg));
    return rg;
}
int cables_from(const RackGraph &rg, int node, Dst kind) {
    int n = 0;
    for (int k = 0; k < rg.g.n_edges; k++) n += rg.g.edge[k].src_id == node && rg.g.edge[k].dst_kind == kind;
    return n;
}
int node_of_slot(const rack_t &r, int slot) { return RN_MODULES + 2 * (r.slot[slot].id % 100); }

}  // namespace

TEST(two_parallel_paths_sound_and_stay_independent) {
    GApp a;
    a.out(a.chain(0));                                                       // one path plays the key, the other a fifth up
    a.out(a.chain(7));
    a.build();
    engine_synth_note_on(57);
    a.run(0.1);
    const std::vector<double> y = a.run(0.3);
    const double root = tone(y, hz(57)), fifth = tone(y, hz(64));
    std::printf("    path 1 (A3) %.0f, path 2 (E4) %.0f\n", root, fifth);
    CHECK(root > 500.0 && fifth > 500.0);
    CHECK(root < 2.0 * fifth && fifth < 2.0 * root);                         // the same level into OUT
    engine_synth_note_off(57);
    a.run(0.3);
    GApp b;                                                                  // the second alone: it plays, and its voice ends after the release
    b.out(b.chain(7));
    b.build();
    engine_synth_note_on(57);
    b.run(0.1);
    CHECK(tone(b.run(0.2), hz(64)) > 500.0);
    engine_synth_note_off(57);
    b.run(0.4);
    CHECK(rms(b.run(0.1)) < 1.0);
}

// A mixer that runs once (its Para on), each path into one input: its levels and pans are its nodes' values, changed live.
TEST(a_mixer_sets_each_inputs_level_and_pan_live) {
    GApp a;
    const int f1 = a.chain(0), f2 = a.chain(7), mx = rack_add(&a.rack, MOD_MIXER);
    CHECK(rack_audio_connect(&a.rack, f1, mx, 0) && rack_audio_connect(&a.rack, f2, mx, 1));
    a.out(mx);
    CHECK(rack_set_para(&a.rack, mx, true));
    a.rack.slot[mx].v[MP_MX_P2] = 5;                                          // (a pan: a node per channel from the start)
    const RackGraph &rg = graph_of(a.rack, a.params);
    CHECK_EQ(count_type(rg, T_MIX4_G), 2);
    CHECK_EQ(count_type(rg, T_BUS_IN), 2);                                    // one voice bus per input
    a.build();
    engine_synth_note_on(57);
    a.run(0.1);
    const double fifth_before = tone(a.run(0.3), hz(64));
    const unsigned builds = engine_synth_build_count();
    a.rack.slot[mx].v[MP_MX_L2] = 0.0f;                                       // input 2 off
    a.rack.slot[mx].v[MP_MX_P1] = -100.0f;                                    // input 1 hard left
    engine_synth_set_params(&a.rack, &a.params);
    a.run(0.05);
    std::vector<double> r, l = a.run(0.3, &r);
    std::printf("    left: A3 %.0f E4 %.0f; right: A3 %.0f\n", tone(l, hz(57)), tone(l, hz(64)), tone(r, hz(57)));
    CHECK_EQ(engine_synth_build_count(), builds);                             // the mixer's values, no rebuild
    CHECK(tone(l, hz(57)) > 500.0);
    CHECK(tone(l, hz(64)) < 0.01 * fifth_before);                            // (what is left is the A3's leakage in this short DFT)
    CHECK(tone(r, hz(57)) < 5.0);
}

TEST(a_mixer_per_voice_mixes_two_oscillators_at_its_levels) {
    GApp a;
    const int o1 = rack_add(&a.rack, MOD_OSC), o2 = rack_add(&a.rack, MOD_OSC), mx = rack_add(&a.rack, MOD_MIXER);
    a.rack.slot[o1].v[MP_OC_WAVE] = 0; a.rack.slot[o2].v[MP_OC_WAVE] = 0; a.rack.slot[o2].v[MP_OC_COARSE] = 7;
    CHECK(rack_audio_connect(&a.rack, o1, mx, 0) && rack_audio_connect(&a.rack, o2, mx, 1));
    a.out(mx);
    a.rack.slot[mx].v[MP_MX_L2] = 0.25f;
    const RackGraph &rg = graph_of(a.rack, a.params);
    CHECK_EQ(count_type(rg, T_MIX4_V), 1);
    a.build();
    engine_synth_note_on(57);
    a.run(0.1);
    const std::vector<double> y = a.run(0.3);
    const double root = tone(y, hz(57)), fifth = tone(y, hz(64));
    std::printf("    mixer per voice: A3 %.0f, E4 at 25 %% %.0f\n", root, fifth);
    CHECK(fifth > 0.15 * root && fifth < 0.35 * root);
}

TEST(para_on_either_path_or_both) {
    // 0: no Para; 1: Para on the first path's filter; 2: on the second's; 3: both. The filters that run once are global nodes, the others
    // per voice; every combination plays both paths, and everything stops after the release (no envelope: the release fade).
    for (int combo = 0; combo < 4; combo++) {
        GApp a;
        const int f1 = a.chain(0), f2 = a.chain(7);
        a.out(f1); a.out(f2);
        if (combo & 1) CHECK(rack_set_para(&a.rack, f1, true));
        if (combo & 2) CHECK(rack_set_para(&a.rack, f2, true));
        const RackGraph &rg = graph_of(a.rack, a.params);
        const int shared = (combo & 1) + ((combo >> 1) & 1);
        CHECK_EQ(count_type(rg, T_FILTER_G), shared);
        CHECK_EQ(count_type(rg, T_FILTER_V), 2 - shared);
        CHECK_EQ(count_type(rg, T_BUS_IN), combo == 0 ? 1 : 2);              // OUT's bus, or one per filter that runs once (and OUT's)
        a.build();
        engine_synth_note_on(57);
        engine_synth_note_on(60);
        a.run(0.1);
        const std::vector<double> y = a.run(0.3);
        const double root = tone(y, hz(57)), fifth = tone(y, hz(64)), c4 = tone(y, hz(60)), g4 = tone(y, hz(67));
        std::printf("    para %s: A3 %.0f E4 %.0f C4 %.0f G4 %.0f\n", combo == 0 ? "none  " : combo == 1 ? "1     " : combo == 2 ? "2     " : "1 + 2 ", root, fifth, c4, g4);
        CHECK(root > 200.0 && fifth > 200.0 && c4 > 200.0 && g4 > 200.0);         // both keys on both paths
        engine_synth_note_off(57);
        engine_synth_note_off(60);
        a.run(0.5);
        CHECK(rms(a.run(0.1)) < 1.0);                                           // and everything stops after the release
    }
}

// A cheap effect runs per voice (its mono version); a heavy one runs once, stereo (the filter after it is a pair); an effect after a
// Para module runs once.
TEST(effects_per_voice_or_once) {
    {
        GApp a;                                                              // OC -> PH -> FL: the phaser per voice
        const int f = a.chain(0);
        a.out(f);
        CHECK(rack_insert_on_cable(&a.rack, rack_audio_cable(&a.rack, f - 1, f, 0), MOD_PHASER) != RACK_NONE);
        const int ph = a.rack.count - 1;
        a.rack.slot[ph].v[MP_PH_MIX] = 1.0f;
        const RackGraph &rg = graph_of(a.rack, a.params);
        CHECK_EQ(count_type(rg, T_PHASER_V), 1);
        CHECK_EQ(count_type(rg, T_PHASER), 0);
        a.build();
        engine_synth_note_on(57);
        a.run(0.1);
        CHECK(rms(a.run(0.3)) > 1000.0);
    }
    {
        GApp a;                                                              // OC -> RV -> FL: the reverb runs once, the filter after it is a pair
        const int f = a.chain(0);
        a.out(f);
        CHECK(rack_insert_on_cable(&a.rack, rack_audio_cable(&a.rack, f - 1, f, 0), MOD_REVERB) != RACK_NONE);
        const int rv = a.rack.count - 1;
        a.rack.slot[rv].v[MP_RV_OUT] = 1;                                     // Out: Stereo (Mono, the default, sends its left taps to both)
        CHECK(rack_slot_is_shared(&a.rack, rv) && rack_slot_is_shared(&a.rack, f));
        const RackGraph &rg = graph_of(a.rack, a.params);
        CHECK_EQ(count_type(rg, T_REVERB), 1);
        CHECK_EQ(count_type(rg, T_FILTER_G), 2);
        CHECK_EQ(count_type(rg, T_FILTER_V), 0);
        a.build();
        engine_synth_note_on(57);
        a.run(0.1);
        std::vector<double> r, l = a.run(0.4, &r);
        double diff = 0;
        for (size_t i = 0; i < l.size(); i++) diff = std::fmax(diff, std::fabs(l[i] - r[i]));
        std::printf("    OC RV FL: rms %.0f, largest L / R difference %.0f\n", rms(l), diff);
        CHECK(rms(l) > 500.0);
        CHECK(diff > 100.0);                                                  // the reverb made it stereo
    }
    {
        GApp a;                                                              // OC -> FL (Para) -> TR: the tremolo runs once
        const int f = a.chain(0);
        CHECK(rack_set_para(&a.rack, f, true));
        const int tr = rack_add(&a.rack, MOD_TREM);
        CHECK(rack_audio_connect(&a.rack, f, tr, 0));
        a.out(tr);
        const RackGraph &rg = graph_of(a.rack, a.params);
        CHECK_EQ(count_type(rg, T_TREMOLO), 1);
        CHECK_EQ(count_type(rg, T_TREMOLO_V), 0);
        CHECK_EQ(count_type(rg, T_FILTER_G), 1);                             // still mono up to the tremolo
    }
}

// A modulator aimed at a filter that runs once is global, and that filter has its envelope, gated by the keyboard.
TEST(modulators_and_the_filter_envelope_reach_what_runs_once) {
    GApp a;
    const int f = a.chain(0);
    const int fm = rack_add(&a.rack, MOD_FILTER);
    CHECK(rack_audio_connect(&a.rack, f, fm, 0));
    a.out(fm);
    CHECK(rack_set_para(&a.rack, fm, true));
    a.rack.slot[fm].v[MP_FL_CUT] = 400;
    a.rack.slot[fm].v[MP_FL_ENVAMT] = 4;
    const int lf = rack_add(&a.rack, MOD_LFO);
    a.rack.slot[lf].tgt_id = a.rack.slot[fm].id; a.rack.slot[lf].tgt_param = 0;
    const RackGraph &rg = graph_of(a.rack, a.params);
    CHECK_EQ(count_type(rg, T_LFO_G), 1);
    CHECK_EQ(cables_from(rg, node_of_slot(a.rack, lf), Dst::Param), 1);       // (the voices come summed in mono: one filter)
    CHECK_EQ(count_type(rg, T_GATE_IN), 1);
    CHECK_EQ(count_type(rg, T_ENV_G), 1);                                     // its envelope
    a.rack.slot[lf].v[MP_LF_DEPTH] = 0;                                       // the envelope alone: bright at the attack, darker later
    a.rack.slot[f - 1].v[MP_OC_WAVE] = 3;                                     // a saw: harmonics for the filter to take away
    a.rack.slot[fm].v[MP_FL_D] = 150; a.rack.slot[fm].v[MP_FL_S] = 0;
    a.build();
    engine_synth_note_on(45);                                                 // A2, 110 Hz: its 8th harmonic at 880 Hz
    const std::vector<double> early = a.run(0.05);
    a.run(0.4);
    const std::vector<double> late = a.run(0.2);
    const double e = tone(early, 880.0), l = tone(late, 880.0);
    std::printf("    filter that runs once (400 Hz, envelope 4 oct): 880 Hz early %.0f, late %.0f\n", e, l);
    CHECK(e > 2.5 * l);
}

// The amp is a Gain with an envelope on its level: no release fade on that path, the voice sounds through the envelope's release and
// ends after it.
TEST(an_envelope_on_a_gain_is_the_amp_and_the_voice_ends_after_its_release) {
    GApp a;
    const int f = a.chain(0), gn = rack_add(&a.rack, MOD_GAIN);
    CHECK(rack_audio_connect(&a.rack, f, gn, 0));
    a.out(gn);
    a.amp_env(gn, 200);
    const RackGraph &rg = graph_of(a.rack, a.params);
    CHECK_EQ(count_type(rg, T_VCA_V), 0);                                    // (enveloped: no fade)
    CHECK_EQ(count_type(rg, T_GAIN_V), 1);
    a.build();
    engine_synth_note_on(57);
    a.run(0.1);
    const double held = rms(a.run(0.2));
    engine_synth_note_off(57);
    const double rel = rms(a.run(0.06));                                      // in the release
    a.run(0.4);
    const double after = rms(a.run(0.1));
    std::printf("    held %.0f, 0..60 ms after the key %.0f, 400 ms later %.1f\n", held, rel, after);
    CHECK(held > 500.0);
    CHECK(rel > 0.2 * held);
    CHECK(after < 1.0);
}

// No envelope on the way: the voice fades out a few ms after its key (no drone).
TEST(a_path_without_an_envelope_fades_at_the_release) {
    GApp a;
    a.out(a.chain(0));
    const RackGraph &rg = graph_of(a.rack, a.params);
    CHECK_EQ(count_type(rg, T_VCA_V), 1);                                    // the fade on OUT's voice bus
    CHECK_EQ(count_type(rg, T_ENV), 2);                                      // the filter's own and the fade's
    a.build();
    engine_synth_note_on(57);
    a.run(0.1);
    CHECK(rms(a.run(0.1)) > 500.0);
    engine_synth_note_off(57);
    a.run(0.03);
    CHECK(rms(a.run(0.05)) < 1.0);
}

// Paraphony: per-voice audio into a Para filter, an envelope that runs once after it: each voice goes in through a Para gate (a
// released key stops while others play; the last chord sounds through the envelope's release), no release fade.
TEST(per_voice_audio_into_an_enveloped_part_that_runs_once_goes_through_a_para_gate) {
    GApp a;
    const int f = a.chain(0), gn = rack_add(&a.rack, MOD_GAIN);
    CHECK(rack_set_para(&a.rack, f, true));
    CHECK(rack_audio_connect(&a.rack, f, gn, 0));
    a.out(gn);
    const int e = a.amp_env(gn, 300);
    CHECK(rack_slot_is_shared(&a.rack, e));                                   // (aimed at what runs once: it runs once)
    const RackGraph &rg = graph_of(a.rack, a.params);
    CHECK_EQ(count_type(rg, T_PARA_GATE), 1);
    CHECK_EQ(count_type(rg, T_VCA_V), 0);
    CHECK_EQ(count_type(rg, T_ENV_G), 2);                                     // the filter's own, and the amp
    a.build();
    engine_synth_note_on(57);
    a.run(0.2);
    engine_synth_note_off(57);
    const double rel = rms(a.run(0.1));
    a.run(0.6);
    std::printf("    the last key through the shared release: %.0f, then %.1f\n", rel, rms(a.run(0.1)));
    CHECK(rel > 100.0);
    CHECK(rms(a.run(0.1)) < 1.0);
}

// FM's voice as a source node (ADR-054 step 4): with nothing after it, into OUT (rack_voice_into); its cable's level is the level it
// plays at (a cable at 0.5: half the amplitude); two routes, OUT and a Gain into OUT, both sound.
TEST(the_fm_voice_plays_at_its_cables_levels) {
    double full = 0;
    {
        GApp a;
        a.rack.cfg.type = SYNTH_FM;
        a.build();
        engine_synth_note_on(60);
        full = rms(a.run(0.4));
        std::printf("    FM voice into OUT (no cable): rms %.0f\n", full);
        CHECK(full > 300.0);
    }
    {
        GApp a;
        a.rack.cfg.type = SYNTH_FM;
        CHECK(rack_audio_connect(&a.rack, RACK_VOICE, RACK_OUT, 0));
        a.rack.cable[a.rack.n_cables - 1].amt = 0.5f;
        a.build();
        engine_synth_note_on(60);
        const double half = rms(a.run(0.4));
        std::printf("    at 0.5: rms %.0f (%.2f of it)\n", half, half / full);
        CHECK(half > full * 0.45 && half < full * 0.55);
    }
    {
        GApp a;
        a.rack.cfg.type = SYNTH_FM;
        const int gn = rack_add(&a.rack, MOD_GAIN);
        CHECK(rack_audio_connect(&a.rack, RACK_VOICE, RACK_OUT, 0));
        CHECK(rack_audio_connect(&a.rack, RACK_VOICE, gn, 0));
        a.out(gn);
        a.rack.cable[a.rack.n_cables - 3].amt = 0.25f;                     // (the voice into OUT)
        a.rack.cable[a.rack.n_cables - 2].amt = 0.25f;                     // (the voice into the Gain)
        a.build();
        engine_synth_note_on(60);
        const double both = rms(a.run(0.4));
        std::printf("    two routes at 0.25 each: rms %.0f (%.2f of it)\n", both, both / full);
        CHECK(both > full * 0.4 && both < full * 0.6);                     // (a Gain at its default 0 dB: 0.25 + 0.25)
    }
}

// A compressor's sidechain (ADR-088): its second audio input is the key. A quiet tone through it, a loud tone of another pitch into the key: the quiet
// one is pushed down while the key plays; the key itself is not heard (it only goes to the detector). Per voice, and once (Para on).
TEST(a_compressors_key_cable_ducks_the_signal_under_another_oscillator) {
    for (int shared = 0; shared < 2; shared++) {
        double level[2] = {0, 0};
        for (int keyed = 0; keyed < 2; keyed++) {
            GApp a;
            const int o1 = rack_add(&a.rack, MOD_OSC), o2 = rack_add(&a.rack, MOD_OSC), cp = rack_add(&a.rack, MOD_COMP);
            a.rack.slot[o1].v[MP_OC_WAVE] = 0; a.rack.slot[o1].v[MP_OC_LEVEL] = 0.1f;
            a.rack.slot[o2].v[MP_OC_WAVE] = 0; a.rack.slot[o2].v[MP_OC_COARSE] = 12; a.rack.slot[o2].v[MP_OC_LEVEL] = 0.9f;
            a.rack.slot[cp].v[MP_CP_THR] = -20; a.rack.slot[cp].v[MP_CP_RATIO] = 20; a.rack.slot[cp].v[MP_CP_REL] = 50; a.rack.slot[cp].v[MP_CP_GAIN] = 0;
            CHECK(rack_audio_connect(&a.rack, o1, cp, 0));
            if (keyed) {
                CHECK_EQ(rack_audio_port(&a.rack, o2, cp), 1);                    // the first free input: the key
                CHECK(rack_audio_connect(&a.rack, o2, cp, 1));
            }
            a.out(cp);
            if (shared) CHECK(rack_set_para(&a.rack, cp, true));
            a.build();
            engine_synth_note_on(57);
            a.run(0.2);
            level[keyed] = tone(a.run(0.3), hz(57));
        }
        std::printf("    comp %s: A3 %.0f alone, %.0f with the key (A4 at 90 %%)\n", shared ? "once  " : "voice ", level[0], level[1]);
        CHECK(level[0] > 100.0);
        CHECK(level[1] < 0.35 * level[0]);                                        // -9 dB or more
    }
}

TEST(a_compressors_second_audio_input_is_named_key) {
    char b[8];
    CHECK_EQ(rack_audio_inputs(MOD_COMP), 2);
    CHECK(std::string(rack_audio_input_name(MOD_COMP, 0, b, sizeof b)) == "in");
    CHECK(std::string(rack_audio_input_name(MOD_COMP, 1, b, sizeof b)) == "key");
    CHECK(std::string(rack_audio_input_name(MOD_MIXER, 2, b, sizeof b)) == "in3");
    CHECK_EQ(rack_comp_keyhp(0), 0); CHECK_EQ(rack_comp_keyhp(5), 400);
}

// The transient shaper (ADR-089) in the rack: a sine through a Gain that an envelope opens fast and closes over 250 ms (a hit), then the shaper.
// Attack up lifts the first 15 ms, Sustain up the tail; per voice and once (Para on); a modulator on Atk moves it without a rebuild.
TEST(a_transient_shaper_lifts_the_attack_or_the_tail_per_voice_and_once) {
    auto rms_of = [](const std::vector<double> &x, double a, double b) {
        double s = 0;
        const size_t i0 = static_cast<size_t>(a * engine_synth_sample_rate()), i1 = static_cast<size_t>(b * engine_synth_sample_rate());
        for (size_t i = i0; i < i1 && i < x.size(); i++) s += x[i] * x[i];
        return std::sqrt(s / static_cast<double>(i1 - i0));
    };
    for (int shared = 0; shared < 2; shared++) {
        double att[3], tail[3];
        for (int mode = 0; mode < 3; mode++) {                                    // 0 flat, 1 attack +100, 2 sustain +100
            GApp a;
            const int o = rack_add(&a.rack, MOD_OSC), gn = rack_add(&a.rack, MOD_GAIN), ts = rack_add(&a.rack, MOD_TRANSIENT);
            a.rack.slot[o].v[MP_OC_WAVE] = 0; a.rack.slot[o].v[MP_OC_LEVEL] = 0.4f;
            const int e = a.amp_env(gn, 50);
            a.rack.slot[e].v[MP_EN_A] = 1; a.rack.slot[e].v[MP_EN_D] = 250; a.rack.slot[e].v[MP_EN_S] = 0;
            CHECK(rack_audio_connect(&a.rack, o, gn, 0) && rack_audio_connect(&a.rack, gn, ts, 0));
            a.out(ts);
            if (shared) CHECK(rack_set_para(&a.rack, ts, true));
            a.rack.slot[ts].v[MP_TS_ATK] = mode == 1 ? 100.0f : 0.0f;
            a.rack.slot[ts].v[MP_TS_SUS] = mode == 2 ? 100.0f : 0.0f;
            a.build();
            engine_synth_note_on(57);
            const std::vector<double> y = a.run(0.4);
            att[mode] = rms_of(y, 0.002, 0.015); tail[mode] = rms_of(y, 0.10, 0.20);
        }
        std::printf("    transient %s: attack window %.0f -> %.0f (attack +100); tail %.0f -> %.0f (sustain +100)\n", shared ? "once  " : "voice ", att[0], att[1], tail[0], tail[2]);
        CHECK(att[0] > 100.0 && tail[0] > 100.0);
        CHECK(att[1] > 1.3 * att[0]);
        CHECK(std::fabs(tail[1] - tail[0]) < 0.15 * tail[0]);
        CHECK(tail[2] > 1.3 * tail[0]);
    }
}

TEST(a_transient_shaper_has_atk_and_sus_as_modulation_targets) {
    CHECK(rack_is_fx(MOD_TRANSIENT));
    CHECK_EQ(rack_param_count(MOD_TRANSIENT), 2);
    CHECK_EQ(rack_audio_inputs(MOD_TRANSIENT), 1);
    GApp a;
    const int o = rack_add(&a.rack, MOD_OSC), ts = rack_add(&a.rack, MOD_TRANSIENT), lf = rack_add(&a.rack, MOD_LFO);
    CHECK(rack_audio_connect(&a.rack, o, ts, 0));
    a.out(ts);
    CHECK(rack_set_target(&a.rack, lf, ts, 1));                               // the LFO on Sus
    const RackGraph &rg = graph_of(a.rack, a.params);
    CHECK_EQ(count_type(rg, T_TRANSIENT_V), 1);
    CHECK(cables_from(rg, node_of_slot(a.rack, lf), Dst::Param) >= 1);
}

// The Scope module (2026-12-26): the sound passes through it unchanged, per voice and once, and the page's tap (audio_osc_scope on its rack id) sees it.
TEST(a_scope_passes_the_sound_and_is_tapped_by_its_rack_id) {
    CHECK(rack_is_fx(MOD_SCOPE));
    CHECK_EQ(rack_param_count(MOD_SCOPE), 0);                                 // (no target: nothing to modulate)
    CHECK_EQ(rack_audio_inputs(MOD_SCOPE), 1);
    for (int shared = 0; shared < 2; shared++) {
        double level[2];
        int16_t pic[1024];
        for (int with = 0; with < 2; with++) {
            GApp a;
            const int o = rack_add(&a.rack, MOD_OSC);
            a.rack.slot[o].v[MP_OC_WAVE] = 0; a.rack.slot[o].v[MP_OC_LEVEL] = 0.4f;
            int sc = -1;
            if (with) { sc = rack_add(&a.rack, MOD_SCOPE); CHECK(rack_audio_connect(&a.rack, o, sc, 0)); a.out(sc); if (shared) CHECK(rack_set_para(&a.rack, sc, true)); }
            else a.out(o);
            a.build();
            engine_synth_note_on(57);
            const std::vector<double> y = a.run(0.3);
            double s = 0;
            for (size_t i = y.size() / 2; i < y.size(); i++) s += y[i] * y[i];
            level[with] = std::sqrt(s / (static_cast<double>(y.size()) / 2));
            if (with) {
                engine_synth_scope(a.rack.slot[sc].id, nullptr, 0);             // (taps it)
                a.run(0.1);
                CHECK(engine_synth_scope(a.rack.slot[sc].id, pic, 1024) > 1024u);
                int hi = 0;
                for (int i = 0; i < 1024; i++) hi = std::max<int>(hi, pic[i]);
                std::printf("    scope %s: tapped peak %d\n", shared ? "once  " : "voice ", hi);
                CHECK(hi > 3000);
            }
        }
        CHECK(std::fabs(level[1] - level[0]) < 0.02 * level[0]);              // untouched
    }
}

// The Looper (2026-12-26): one shared module (never per voice) that records what reaches it from where the clock says, then plays it over the sound.
TEST(a_looper_records_the_sound_and_plays_it_after_the_note_has_gone) {
    CHECK(rack_is_fx(MOD_LOOPER) && rack_type_shared_only(MOD_LOOPER));
    CHECK_EQ(rack_audio_inputs(MOD_LOOPER), 1);
    GApp a;
    const int o = rack_add(&a.rack, MOD_OSC), lp = rack_add(&a.rack, MOD_LOOPER);
    a.rack.slot[o].v[MP_OC_WAVE] = 0; a.rack.slot[o].v[MP_OC_LEVEL] = 0.4f;
    CHECK(rack_audio_connect(&a.rack, o, lp, 0));
    a.out(lp);
    a.rack.slot[lp].v[MP_LP_LEN] = 0;                                         // two beats: a second at 120 BPM
    a.rack.slot[lp].v[MP_LP_MODE] = 1;                                        // Rec (the clock stopped: it starts at once)
    const RackGraph &rg = graph_of(a.rack, a.params);
    CHECK_EQ(count_type(rg, T_LOOPER), 1);
    a.build();
    engine_synth_set_clock(120, 0);
    engine_synth_note_on(57);
    a.run(0.45);
    engine_synth_note_off(57);
    a.run(0.1);
    const std::vector<double> y = a.run(1.5);                                 // 0.55 .. 2.05 s: the second of the loop is made at 1 s
    auto level = [&](double from, double to) {
        double s = 0; size_t n = 0;
        for (size_t i = static_cast<size_t>(from * kSampleRate); i < static_cast<size_t>(to * kSampleRate) && i < y.size(); i++, n++) s += y[i] * y[i];
        return n ? std::sqrt(s / static_cast<double>(n)) : 0.0;
    };
    std::printf("    the loop: 1.1 .. 1.35 s rms %.0f (the note), 1.7 .. 1.95 s rms %.0f (the gap)\n", level(0.6, 0.85), level(1.15, 1.4));
    CHECK(level(1.15 - 0.55, 1.4 - 0.55) > 1000.0);                           // the note again, a loop later
    CHECK(level(1.7 - 0.55, 1.95 - 0.55) < 50.0);                             // and the silence after it
}
