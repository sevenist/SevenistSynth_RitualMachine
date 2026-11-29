// A cable on an effect's Mix (ModLine, module.h): the mix is its base plus the modulation (full scale = the whole range), clamped, as a
// line over the block. Every effect with a Mix takes it: at Mix 0 a full cable sounds as Mix 1 does, at Mix 1 a full negative one as dry.
#include <string>
#include "rig.h"

using namespace tst;

namespace {

// A 220 Hz sine -> the effect (both inputs of a stereo one) -> master; a constant cabled into the effect's Mix (none when `mod` is 0).
std::vector<double> play(int type, int mix_param, int32_t mix, int32_t mod, bool stereo, double seconds) {
    DspRig rig;
    GraphDesc g;
    NodeDesc *s = rig.add(g, 1, T_OSC_G);
    s->param[OSC_WAVE] = WAVE_SINE_; s->param[OSC_PITCH] = hz_to_pitch(220.0); s->param[OSC_LEVEL] = 12000;
    NodeDesc *fx = rig.add(g, 2, type);
    fx->param[mix_param] = mix;
    if (type == T_SPECTRAL) fx->param[SPX_MODE] = SPXM_ROBOT;               // (its default, Thru, sounds as dry)
    rig.add(g, 3, T_MASTER_OUT);
    g.connect(1, 0, 2, Dst::In, 0);
    if (stereo) g.connect(1, 0, 2, Dst::In, 1);
    g.connect(2, 0, 3, Dst::In, 0);
    if (mod) {
        NodeDesc *c = rig.add(g, 4, T_CONST_G);
        c->param[CONST_VALUE] = mod;
        g.connect(4, 0, 2, Dst::Param, mix_param);
    }
    CHECK(rig.eng.load(g) == Err::Ok);
    std::vector<double> y;
    rig.run(DspRig::blocks_for(seconds), &y);
    return y;
}

double max_diff(const std::vector<double> &a, const std::vector<double> &b, size_t from) {
    double d = 0;
    for (size_t i = from; i < a.size() && i < b.size(); i++) d = std::fmax(d, std::fabs(a[i] - b[i]));
    return d;
}

}  // namespace

TEST(mod_line_is_the_base_without_a_cable_and_a_clamped_line_with_one) {
    ModLine l;
    int32_t v, st;
    CHECK(!l.begin(nullptr, 20000, 32, &v, &st));
    CHECK_EQ(v, 20000 * 256); CHECK_EQ(st, 0);
    q15 m[32];
    for (q15 &x : m) x = 10000;
    CHECK(l.begin(m, 20000, 32, &v, &st));                                  // first block: base + its modulation, clamped at full scale
    CHECK_EQ(v >> 8, 30000); CHECK_EQ(st, 0);
    for (q15 &x : m) x = -32767;
    l.begin(m, 20000, 32, &v, &st);                                         // next: a line from 30000 to 0 (clamped), exact at its end
    CHECK_EQ(v, 30000 * 256 + st);
    CHECK(std::abs((v + 31 * st) >> 8) <= 1);
    for (q15 &x : m) x = 32767;
    l.begin(m, 20000, 32, &v, &st);
    CHECK(std::abs(((v + 31 * st) >> 8) - 32767) <= 1);
}

TEST(every_effects_mix_follows_a_cable) {
    struct Fx { const char *name; int type, mix; bool stereo; };
    const Fx fx[] = {{"phaser", T_PHASER, PHS_MIX, true}, {"flanger", T_FLANGER, FLG_MIX, true}, {"shifter", T_SHIFTER, SFT_MIX, true},
                     {"convolver", T_CONV, CNV_MIX, true}, {"delay", T_DELAY, DLY_MIX, true}, {"reverb", T_REVERB, RVB_MIX, true},
                     {"chorus", T_CHORUS, CHR_MIX, true}, {"spectral", T_SPECTRAL, SPX_MIX, true}, {"ensemble", T_ENSEMBLE, ENS_MIX, true},
                     {"hadamard", T_HADAMARD, HDM_MIX, true}, {"shaper", T_SHAPER_G, SHP_MIX, false}};
    const size_t from = static_cast<size_t>(0.25 * kSampleRate);           // (past the chorus' gain glide)
    for (const Fx &f : fx) {
        if (f.type == T_SHIFTER) continue;                                  // (below: its mode needs setting)
        const std::vector<double> dry = play(f.type, f.mix, 0, 0, f.stereo, 0.5), wet = play(f.type, f.mix, kUnity, 0, f.stereo, 0.5);
        const std::vector<double> up = play(f.type, f.mix, 0, kUnity, f.stereo, 0.5), down = play(f.type, f.mix, kUnity, -kUnity, f.stereo, 0.5);
        const double dw = max_diff(dry, wet, from), du = max_diff(up, wet, from), dd = max_diff(down, dry, from);
        std::printf("    %-9s dry vs wet %6.0f; Mix 0 + cable vs wet %4.0f; Mix 1 - cable vs dry %4.0f\n", f.name, dw, du, dd);
        CHECK(dw > 100.0);                                                  // (the effect changes the sound: the test can see the mix)
        CHECK(du <= 2.0);
        CHECK(dd <= 2.0);
    }
}

TEST(the_shifters_mix_follows_a_cable) {
    auto run = [](int32_t mix, int32_t mod) {
        DspRig rig;
        GraphDesc g;
        NodeDesc *s = rig.add(g, 1, T_OSC_G);
        s->param[OSC_WAVE] = WAVE_SINE_; s->param[OSC_PITCH] = hz_to_pitch(220.0); s->param[OSC_LEVEL] = 12000;
        NodeDesc *fx = rig.add(g, 2, T_SHIFTER);
        fx->param[SFT_MODE] = 0; fx->param[SFT_MIX] = mix;                  // ring modulation
        rig.add(g, 3, T_MASTER_OUT);
        g.connect(1, 0, 2, Dst::In, 0); g.connect(1, 0, 2, Dst::In, 1); g.connect(2, 0, 3, Dst::In, 0);
        if (mod) { NodeDesc *c = rig.add(g, 4, T_CONST_G); c->param[CONST_VALUE] = mod; g.connect(4, 0, 2, Dst::Param, SFT_MIX); }
        CHECK(rig.eng.load(g) == Err::Ok);
        std::vector<double> y;
        rig.run(DspRig::blocks_for(0.3), &y);
        return y;
    };
    const size_t from = static_cast<size_t>(0.1 * kSampleRate);
    const std::vector<double> dry = run(0, 0), wet = run(kUnity, 0);
    CHECK(max_diff(dry, wet, from) > 100.0);
    CHECK(max_diff(run(0, kUnity), wet, from) <= 2.0);
    CHECK(max_diff(run(kUnity, -kUnity), dry, from) <= 2.0);
}

// The cable's line has no step inside a block: a mix that a slow ramp moves changes by at most a little each sample (no zipper).
TEST(a_moving_mix_has_no_step_inside_a_block) {
    DspRig rig;
    GraphDesc g;
    NodeDesc *c = rig.add(g, 1, T_CONST_G);
    c->param[CONST_VALUE] = 16384;                                          // a DC in: the output is the mix of it and the clipped wet
    NodeDesc *sh = rig.add(g, 2, T_SHAPER_G);
    sh->param[SHP_MODE] = SHPM_CLIP; sh->param[SHP_DRIVE] = 4 * 256; sh->param[SHP_MIX] = 0;
    NodeDesc *l = rig.add(g, 4, T_LFO_G);
    l->param[LFO_SHAPE] = LFOS_SINE; l->param[LFO_RATE] = 12 * 256 * 2;      // 4 Hz
    rig.add(g, 3, T_MASTER_OUT);
    g.connect(1, 0, 2, Dst::In, 0); g.connect(2, 0, 3, Dst::In, 0);
    g.connect(4, 0, 2, Dst::Param, SHP_MIX);
    CHECK(rig.eng.load(g) == Err::Ok);
    std::vector<double> y;
    rig.run(DspRig::blocks_for(0.5), &y);
    double lo = 1e9, hi = -1e9, step = 0;
    for (size_t i = 1; i < y.size(); i++) { lo = std::fmin(lo, y[i]); hi = std::fmax(hi, y[i]); step = std::fmax(step, std::fabs(y[i] - y[i - 1])); }
    std::printf("    a 4 Hz LFO on the mix: %.0f .. %.0f, largest step %.1f\n", lo, hi, step);
    CHECK(hi - lo > 8000.0);
    CHECK(step < 40.0);
}
