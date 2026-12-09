// The Limiter (fx2_modules.h, 2026-12-08): the input raised by the drive, its peaks held under the ceiling, no latency; a cable moves the drive.
#include <algorithm>
#include "rig.h"

using namespace tst;

namespace {

// A sine at 12000 (-8.7 dBFS; 220 Hz unless `hz`) -> the limiter (both inputs; type -1: none) -> master. `mod`: a constant cabled
// into the drive; `rel`: the release in ms.
std::vector<double> play(int type, int32_t drive, int32_t ceil, int32_t mod = 0, double seconds = 0.3, double hz = 220.0, int32_t rel = 100) {
    DspRig rig;
    GraphDesc g;
    NodeDesc *s = rig.add(g, 1, T_OSC_G);
    s->param[OSC_WAVE] = WAVE_SINE_; s->param[OSC_PITCH] = hz_to_pitch(hz); s->param[OSC_LEVEL] = 12000;
    rig.add(g, 3, T_MASTER_OUT);
    if (type < 0) g.connect(1, 0, 3, Dst::In, 0);
    else {
        NodeDesc *l = rig.add(g, 2, type);
        l->param[LIM_DRIVE] = drive; l->param[LIM_CEIL] = ceil; l->param[LIM_RELEASE] = rel;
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

// The power of x at hz (Goertzel), over the last half of x (the limiter settled), Hann windowed (else the fundamental's leakage reads
// as harmonics).
double tone_power(const std::vector<double> &x, double hz) {
    const size_t from = x.size() / 2, n = x.size() - from;
    const double pi = 3.14159265358979323846, w = 2.0 * pi * hz / kSampleRate, c = 2.0 * std::cos(w);
    double s1 = 0, s2 = 0;
    for (size_t i = 0; i < n; i++) {
        const double win = 0.5 - 0.5 * std::cos(2.0 * pi * static_cast<double>(i) / static_cast<double>(n - 1));
        const double s0 = x[from + i] * win + c * s1 - s2; s2 = s1; s1 = s0;
    }
    return (s1 * s1 + s2 * s2 - c * s1 * s2) / static_cast<double>(n * n);
}

// The harmonics 2..15 against the fundamental, in dB.
double thd_db(const std::vector<double> &y, double hz) {
    double h = 0;
    for (int k = 2; k <= 15; k++) h += tone_power(y, hz * k);
    return 10.0 * std::log10(h / tone_power(y, hz) + 1e-30);
}

// A held bass note pushed into the ceiling, at a short release (the user, 2026-12-09: "clicks around 20 on release"): the gain must
// not move within the note's cycles (it did: recovered between two peaks, it clipped the next one flat), so no harmonics come out.
TEST(limiter_does_not_distort_a_held_bass_note_at_a_short_release) {
    for (double hz : {41.2, 55.0, 110.0}) {
        const double dry = thd_db(play(-1, 0, 0, 0, 1.0, hz), hz);
        for (int32_t rel : {10, 20, 100}) {
            const double t = thd_db(play(T_LIMITER, 120, -10, 0, 1.0, hz, rel), hz);   // +12 dB into -1 dB
            std::printf("    release %4d ms, %5.1f Hz: THD %6.1f dB (the oscillator alone %6.1f dB)\n", static_cast<int>(rel), hz, t, dry);
            CHECK(t < -60.0);
        }
    }
}

// The master limiter (MasterOut's Limit) on the same held bass notes, loud (24000: -2.7 dBFS) and raised by 6 and 12 dB.
TEST(master_limit_does_not_distort_a_held_bass_note) {
    for (double hz : {41.2, 55.0, 110.0}) {
        for (int32_t db : {6, 12}) {
            DspRig rig;
            GraphDesc g;
            NodeDesc *s = rig.add(g, 1, T_OSC_G);
            s->param[OSC_WAVE] = WAVE_SINE_; s->param[OSC_PITCH] = hz_to_pitch(hz); s->param[OSC_LEVEL] = 24000;
            rig.add(g, 2, T_MASTER_OUT)->param[MO_LIMIT] = db;
            g.connect(1, 0, 2, Dst::In, 0);
            CHECK(rig.eng.load(g) == Err::Ok);
            std::vector<double> y;
            rig.run(DspRig::blocks_for(1.5), &y);
            const double t = thd_db(y, hz);
            std::printf("    Limit +%2d dB, %5.1f Hz: THD %6.1f dB\n", static_cast<int>(db), hz, t);
            CHECK(t < -60.0);
        }
    }
}

TEST(limiter_has_a_per_voice_mono_version) {
    DspRig rig;
    const ModuleType *v = rig.eng.registry().get(T_LIMITER_V), *s = rig.eng.registry().get(T_LIMITER);
    CHECK(v && s);
    if (!v || !s) return;
    CHECK(v->info->scope == Scope::Voice && v->info->n_in == 1 && v->info->n_out == 1);
    CHECK(s->info->scope == Scope::Global && s->info->n_in == 2 && s->info->n_out == 2);
}
