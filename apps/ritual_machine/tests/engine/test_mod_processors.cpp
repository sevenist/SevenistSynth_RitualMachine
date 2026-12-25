// Slew, Math, Func and Range in the rack (the user's pick of 2026-12-23): modulators with an input. Another modulator is aimed at their In / A / B
// (their values add the cables up), and they send the result on to a target. Their engine modules are tested alone in
// framework/tests/test_math_mods.cpp; here: chains through the whole engine, the scope, and loops.
#include <cmath>
#include <string>
#include <vector>
#include "rig.h"
#include "platform/engine/engine_synth.h"
#include "platform/engine/rack_graph.h"
extern "C" {
#include "core/rack.h"
#include "core/synth_params.h"
}

using namespace tst;

namespace {

struct Chain {
    std::vector<uint8_t> fast = std::vector<uint8_t>(6u << 20), bulk = std::vector<uint8_t>(6u << 20);
    rack_t rack;
    synth_params_t params;
    Chain() {
        CHECK_EQ(engine_synth_init(fast.data(), fast.size(), bulk.data(), bulk.size()), 0);
        synth_params_default(&params);
        params.amp_env.attack_ms = 2; params.amp_env.release_ms = 30;
        rack_clear(&rack);
        rack_insert(&rack, 0, MOD_OSC);
        rack_cables_from_rows(&rack);
        rack.slot[0].v[MP_OC_WAVE] = 3;
        rack.slot[0].v[MP_OC_LEVEL] = 0.5f;
        rack.cfg.voices = 4;
    }
    ~Chain() { engine_synth_shutdown(); }
    // a module of `type` at the end of the rack, its target set (the oscillator's level when `to` is -1), Dpth as given
    int add(module_type_t type, int to = -1, int param = 0, float depth = 1.0f) {
        CHECK(rack_insert(&rack, rack.count, type));
        const int k = rack.count - 1;
        aim(k, to, param, depth);
        return k;
    }
    void aim(int k, int to, int param, float depth) {
        rack.slot[k].tgt_id = to < 0 ? rack.slot[0].id : rack.slot[to].id;
        rack.slot[k].tgt_param = static_cast<uint8_t>(to < 0 ? 1 : param);
        rack.slot[k].v[rack_depth_index(static_cast<module_type_t>(rack.slot[k].type))] = depth;
    }
    void build() { engine_synth_build(&rack, &params); }
    double rms(double seconds) {
        const int sr = engine_synth_sample_rate();
        int16_t buf[2 * 64];
        double sum = 0;
        long n = 0;
        for (long end = static_cast<long>(seconds * sr); n < end; n += 64) {
            engine_synth_render(buf, 64);
            for (int i = 0; i < 64; i++) sum += static_cast<double>(buf[2 * i]) * buf[2 * i];
        }
        return std::sqrt(sum / static_cast<double>(n));
    }
    double note(int key) {
        engine_synth_note_on(key);
        rms(0.05);
        const double r = rms(0.1);
        engine_synth_note_off(key);
        rms(0.4);
        return r;
    }
    // the biggest change of the level from one window of `win` seconds to the next, over `seconds` of a held key
    double wobble(double seconds, double win) {
        engine_synth_note_on(60);
        rms(0.05);
        double prev = rms(win), most = 0;
        for (double t = win; t < seconds; t += win) { const double r = rms(win); most = std::fmax(most, std::fabs(r - prev)); prev = r; }
        engine_synth_note_off(60);
        return most;
    }
};

}  // namespace

TEST(follower_into_func_neg_into_the_level_turns_the_key_tracking_upside_down) {
    Chain a;
    const int nf = a.add(MOD_NOTEFOL, 0, 0, 1.0f);                                    // (aimed below at the Func)
    a.rack.slot[nf].v[MP_NF_CTR] = 4; a.rack.slot[nf].v[MP_NF_SPAN] = 4;
    const int fu = a.add(MOD_FUNC, -1, 1, 80.0f);                                      // the oscillator's level, 80 %
    a.rack.slot[fu].v[MP_FU_FN] = 1;                                                   // Neg
    a.aim(nf, fu, 0, 1.0f);                                                            // the Func's In
    a.build();
    const double lo = a.note(36), hi = a.note(84);
    std::printf("    follower -> Func Neg -> level: C2 rms %.0f, C6 %.0f\n", lo, hi);
    CHECK(hi > 50.0);
    CHECK(lo > 2.0 * hi);                                                              // high keys now close it
}

TEST(math_adds_or_multiplies_what_is_aimed_at_a) {
    double add = 0, mul = 0;
    for (int op = 0; op < 2; op++) {
        Chain a;
        const int nf = a.add(MOD_NOTEFOL, 0, 0, 1.0f);
        a.rack.slot[nf].v[MP_NF_CTR] = 4; a.rack.slot[nf].v[MP_NF_SPAN] = 4;
        const int ma = a.add(MOD_MATH, -1, 1, 80.0f);
        a.rack.slot[ma].v[MP_MA_OP] = op == 0 ? 0.0f : 2.0f;                          // A+B, then AxB
        a.rack.slot[ma].v[MP_MA_B] = 0.5f;
        a.aim(nf, ma, 0, 1.0f);                                                       // A: the key (0 at C4)
        a.build();
        (op == 0 ? add : mul) = a.note(60);
    }
    std::printf("    C4: A+B rms %.0f, AxB %.0f\n", add, mul);
    CHECK(mul > 50.0);
    CHECK(add > 1.3 * mul);                                                           // 0 + 0.5 raises the level, 0 x 0.5 leaves it
}

TEST(two_sources_into_one_input_add_up) {
    double one = 0, two = 0;
    for (int n = 1; n <= 2; n++) {
        Chain a;
        const int fu = a.add(MOD_FUNC, -1, 1, 80.0f);                                  // Abs of the input
        const int nf1 = a.add(MOD_NOTEFOL, fu, 0, 1.0f);
        a.rack.slot[nf1].v[MP_NF_CTR] = 4; a.rack.slot[nf1].v[MP_NF_SPAN] = 4;
        if (n == 2) {
            const int nf2 = a.add(MOD_NOTEFOL, fu, 0, 1.0f);                           // the same again, by a cable's way: a second source
            a.rack.slot[nf2].v[MP_NF_CTR] = 4; a.rack.slot[nf2].v[MP_NF_SPAN] = 4;
        }
        a.build();
        (n == 1 ? one : two) = a.note(72);
    }
    std::printf("    C5 through Abs: one follower rms %.0f, two %.0f\n", one, two);
    CHECK(two > 1.2 * one);                                                           // 0.25 and 0.5 raise the level more
}

TEST(slew_makes_random_steps_round) {
    double hard = 0, soft = 0;
    for (int with = 0; with < 2; with++) {
        Chain a;
        const int rn = a.add(MOD_RANDOM, -1, 1, 80.0f);
        a.rack.slot[rn].v[MP_RN_MODE] = RNDM_STEP; a.rack.slot[rn].v[MP_RN_RATE] = 6.0f;
        if (with) {
            const int sl = a.add(MOD_SLEW, -1, 1, 80.0f);
            a.rack.slot[sl].v[MP_SL_RISE] = 500.0f; a.rack.slot[sl].v[MP_SL_FALL] = 500.0f;
            a.aim(rn, sl, 0, 1.0f);                                                    // Random -> Slew's In
        }
        a.build();
        (with ? soft : hard) = a.wobble(2.0, 0.02);
    }
    std::printf("    biggest change between 20 ms windows: steps %.0f, slewed %.0f\n", hard, soft);
    CHECK(hard > 500.0);
    CHECK(soft < 0.5 * hard);
}

TEST(a_loop_of_two_slews_builds_and_still_sounds) {
    Chain a;
    const int rn = a.add(MOD_RANDOM, 0, 0, 1.0f);
    const int s1 = a.add(MOD_SLEW, -1, 1, 50.0f);
    const int s2 = a.add(MOD_SLEW, -1, 1, 30.0f);
    a.aim(rn, s1, 0, 1.0f);
    a.aim(s1, s2, 0, 0.5f);                                                            // Slew 1 -> Slew 2's In
    a.aim(s2, s1, 0, 0.5f);                                                            // and back: a loop
    a.build();
    const double r = a.note(60);
    std::printf("    a loop of two slews: rms %.0f\n", r);
    CHECK(r > 50.0);
}

TEST(a_processor_aimed_at_a_shared_effect_runs_once) {
    synth_params_t p;
    rack_t r;
    synth_params_default(&p);
    rack_clear(&r);
    CHECK(rack_insert_row(&r, 0, 0, MOD_OSC));
    r.cfg.type = SYNTH_MODULAR;
    r.cfg.voices = 2;
    rack_cables_from_rows(&r);
    const int k = rack_audio_cable(&r, 0, RACK_OUT, 0);
    CHECK(k >= 0);
    CHECK(rack_insert_on_cable(&r, k, MOD_REVERB));
    int rv = -1;
    for (int i = 0; i < r.count; i++) if (r.slot[i].type == MOD_REVERB) rv = i;
    CHECK(rv >= 0);
    CHECK(rack_insert(&r, r.count, MOD_LFO));
    const int lf = r.count - 1;
    CHECK(rack_insert(&r, r.count, MOD_SLEW));
    const int sl = r.count - 1;
    r.slot[lf].tgt_id = r.slot[sl].id; r.slot[lf].tgt_param = 0;
    r.slot[sl].tgt_id = r.slot[rv].id; r.slot[sl].tgt_param = 0;                       // the reverb's Mix, which runs once
    DspRig rig;
    RackGraph rg;
    CHECK(rack_graph_build(r, p, rig.eng.registry(), rg));
    CHECK(rig.eng.load(rg.g, 2) == Err::Ok);
    int slew_g = 0, slew_v = 0, lfo_g = 0, lfo_v = 0;
    for (int i = 0; i < rg.g.n_nodes; i++) {
        const int t = rg.g.node[i].type;
        slew_g += t == T_SLEW_G; slew_v += t == T_SLEW_V; lfo_g += t == T_LFO_G; lfo_v += t == T_LFO_V;
    }
    std::printf("    Slew nodes: %d once, %d per voice; LFO nodes: %d once, %d per voice\n", slew_g, slew_v, lfo_g, lfo_v);
    CHECK_EQ(slew_g, 1); CHECK_EQ(slew_v, 0);
    CHECK_EQ(lfo_g, 1); CHECK_EQ(lfo_v, 0);                                            // the source of a global processor runs once too
}

TEST(a_processor_with_no_target_is_not_built_and_nothing_aimed_at_it_breaks_the_graph) {
    synth_params_t p;
    rack_t r;
    synth_params_default(&p);
    rack_clear(&r);
    CHECK(rack_insert_row(&r, 0, 0, MOD_OSC));
    r.cfg.type = SYNTH_MODULAR;
    rack_cables_from_rows(&r);
    CHECK(rack_insert(&r, r.count, MOD_LFO));
    CHECK(rack_insert(&r, r.count, MOD_SLEW));
    r.slot[r.count - 2].tgt_id = r.slot[r.count - 1].id; r.slot[r.count - 2].tgt_param = 0;   // LFO -> Slew, the Slew sends nowhere
    DspRig rig;
    RackGraph rg;
    CHECK(rack_graph_build(r, p, rig.eng.registry(), rg));
    CHECK(rig.eng.load(rg.g, 2) == Err::Ok);
    for (int i = 0; i < rg.g.n_nodes; i++) CHECK(rg.g.node[i].type != T_SLEW_V && rg.g.node[i].type != T_SLEW_G);
}

// ---- the pitch quantizer (MOD_QUANT "QN"): the key's pitch through it onto the oscillator's pitch

namespace {
// the pitch heard (Hz) of a held key: the rising zero crossings of the left channel over 0.4 s
double heard_hz(Chain &a, int key) {
    const int sr = engine_synth_sample_rate();
    engine_synth_note_on(key);
    a.rms(0.1);
    int16_t buf[2 * 64];
    long crossings = 0, n = 0;
    int16_t last = 0;
    for (const long end = static_cast<long>(0.4 * sr); n < end; n += 64) {
        engine_synth_render(buf, 64);
        for (int i = 0; i < 64; i++) { crossings += last < 0 && buf[2 * i] >= 0; last = buf[2 * i]; }
    }
    engine_synth_note_off(key);
    a.rms(0.3);
    return static_cast<double>(crossings) / (static_cast<double>(n) / sr);
}
}  // namespace

TEST(quantizer_puts_the_followed_key_s_pitch_modulation_onto_the_scale_s_notes) {
    // Note Follow (1 octave = its full Dpth) into a Pitch Quant (Span Auto) at 12 st into the oscillator's pitch at 12 st: key 65 is F4 and the
    // modulation 5 st, so it sounds 65 + 5 = 70. In a major pentatonic (0 2 4 7 9) the 5 st go to the nearest note, 4 (a 7 is two away): 69;
    // Down 69; Up 72; every note (Chrom) 70
    struct C { int scale, mode; double want; };
    const C cases[] = {{0, 0, 70}, {10, 0, 69}, {10, 1, 69}, {10, 2, 72}};
    for (const C &c : cases) {
        Chain a;
        const int qn = a.add(MOD_QUANT, 0, 0, 12.0f);
        a.rack.slot[qn].v[MP_QN_SCALE] = static_cast<float>(c.scale); a.rack.slot[qn].v[MP_QN_MODE] = static_cast<float>(c.mode);
        const int nf = a.add(MOD_NOTEFOL, qn, 0, 1.0f);
        a.rack.slot[nf].v[MP_NF_CTR] = 4; a.rack.slot[nf].v[MP_NF_SPAN] = 1;
        a.build();
        const double hz = heard_hz(a, 65);
        const double semis = 69.0 + 12.0 * std::log2(hz / 440.0);
        std::printf("    scale %d mode %d: %.2f Hz (note %.2f), wanted %.0f\n", c.scale, c.mode, hz, semis, c.want);
        CHECK(std::fabs(semis - c.want) < 0.25);
    }
}
