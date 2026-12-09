// The Limiter (fx2_modules.h, 2026-12-08): the input raised by the drive, its peaks held under the ceiling, no latency; a cable moves the drive.
#include <algorithm>
#include "rig.h"

using namespace tst;

namespace {

// A 220 Hz sine at 12000 (-8.7 dBFS) -> the limiter (both inputs; type -1: none) -> master. `mod`: a constant cabled into the drive.
std::vector<double> play(int type, int32_t drive, int32_t ceil, int32_t mod = 0, double seconds = 0.3) {
    DspRig rig;
    GraphDesc g;
    NodeDesc *s = rig.add(g, 1, T_OSC_G);
    s->param[OSC_WAVE] = WAVE_SINE_; s->param[OSC_PITCH] = hz_to_pitch(220.0); s->param[OSC_LEVEL] = 12000;
    rig.add(g, 3, T_MASTER_OUT);
    if (type < 0) g.connect(1, 0, 3, Dst::In, 0);
    else {
        NodeDesc *l = rig.add(g, 2, type);
        l->param[LIM_DRIVE] = drive; l->param[LIM_CEIL] = ceil;
        g.connect(1, 0, 2, Dst::In, 0);
        g.connect(1, 0, 2, Dst::In, 1);
        g.connect(2, 0, 3, Dst::In, 0);
        if (mod) {
            rig.add(g, 4, T_CONST_G)->param[CONST_VALUE] = mod;
            g.connect(4, 0, 2, Dst::Param, LIM_DRIVE);
        }
    }
    CHECK(rig.eng.load(g) == Err::Ok);
    std::vector<double> y;
    rig.run(DspRig::blocks_for(seconds), &y);
    return y;
}

double peak(const std::vector<double> &x, size_t from = 0) {
    double p = 0;
    for (size_t i = from; i < x.size(); i++) p = std::max(p, std::fabs(x[i]));
    return p;
}

}  // namespace

TEST(limiter_passes_a_quiet_signal_and_holds_a_loud_one_under_its_ceiling) {
    const std::vector<double> dry = play(-1, 0, 0);
    const std::vector<double> flat = play(T_LIMITER, 0, 0);                  // no drive, ceiling 0 dB: the input as it is
    double diff = 0;
    for (size_t i = 0; i < dry.size(); i++) diff = std::max(diff, std::fabs(flat[i] - dry[i]));
    CHECK(diff <= 1.0);

    const double pd = peak(dry);
    const double p6 = peak(play(T_LIMITER, 60, -10));                        // +6 dB: 23 900, under -1 dB (29 205): only the drive
    CHECK(std::fabs(p6 / pd - 1.995) < 0.01);

    const double ceil = 32768.0 * std::pow(10.0, -1.0 / 20.0);
    const std::vector<double> loud = play(T_LIMITER, 120, -10);              // +12 dB: 47 800 asked, held at -1 dB
    std::printf("    dry peak %.0f, +6 dB %.0f, +12 dB %.0f (ceiling %.0f)\n", pd, p6, peak(loud), ceil);
    CHECK(peak(loud) <= ceil);
    CHECK(peak(loud, loud.size() / 2) > ceil - 30);                          // and it gets there (the release brings it back up)
    const std::vector<double> low = play(T_LIMITER, 240, -120);              // +24 dB into -12 dB: still under it
    CHECK(peak(low) <= 32768.0 * std::pow(10.0, -12.0 / 20.0));
}

TEST(limiter_drive_follows_a_cable) {
    const double ceil = 32768.0 * std::pow(10.0, -1.0 / 20.0), pd = peak(play(-1, 0, 0));
    const std::vector<double> up = play(T_LIMITER, 0, -10, kUnity);          // 0 dB + a full cable (+24 dB): held at the ceiling
    const std::vector<double> back = play(T_LIMITER, 240, -10, -kUnity);     // +24 dB - a full cable: the input's level
    std::printf("    drive 0 + cable: %.0f (ceiling %.0f); drive 24 - cable: %.0f (dry %.0f)\n", peak(up, up.size() / 2), ceil, peak(back, back.size() / 2), pd);
    CHECK(peak(up) <= ceil);
    CHECK(peak(up, up.size() / 2) > ceil - 30);
    CHECK(std::fabs(peak(back, back.size() / 2) / pd - 1.0) < 0.01);
}

TEST(limiter_has_a_per_voice_mono_version) {
    DspRig rig;
    const ModuleType *v = rig.eng.registry().get(T_LIMITER_V), *s = rig.eng.registry().get(T_LIMITER);
    CHECK(v && s);
    if (!v || !s) return;
    CHECK(v->info->scope == Scope::Voice && v->info->n_in == 1 && v->info->n_out == 1);
    CHECK(s->info->scope == Scope::Global && s->info->n_in == 2 && s->info->n_out == 2);
}
