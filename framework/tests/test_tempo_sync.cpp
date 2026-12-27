// Rates and times in note lengths (core/tempo_sync.h, ADR-092): the cycle's length at the tempo, the shared modules at the clock's place without a jump,
// another tempo followed, the delay's echoes (halved until they fit the line, an outside clock's jitter ignored).
#include <cmath>
#include <vector>
#include "engine/core/tempo_sync.h"
#include "rig.h"

using namespace tst;

namespace {

// A shared LFO alone on the output: a saw up, so its value is its place in the cycle.
struct LfoRig {
    DspRig rig;
    LfoRig(int sync, int32_t rate) {
        GraphDesc g;
        NodeDesc *l = rig.add(g, 1, T_LFO_G);
        l->param[LFO_SHAPE] = LFOS_SAW_UP; l->param[LFO_RATE] = rate; l->param[LFO_LEVEL] = 16000; l->param[LFO_SYNC] = sync;
        rig.add(g, 2, T_MASTER_OUT);
        g.connect(1, 0, 2, Dst::In, 0);
        CHECK(rig.eng.load(g) == Err::Ok);
    }
    std::vector<double> run(double s) { std::vector<double> y; rig.run(DspRig::blocks_for(s), &y); return y; }
};

// The seconds between the saw's falls.
std::vector<double> falls(const std::vector<double> &y) {
    std::vector<double> at;
    for (size_t i = 1; i < y.size(); i++) if (y[i] < y[i - 1] - 8000) if (at.empty() || static_cast<double>(i) / kSampleRate - at.back() > 0.005) at.push_back(static_cast<double>(i) / kSampleRate);
    return at;
}
double period(const std::vector<double> &y) {
    const std::vector<double> f = falls(y);
    return f.size() < 2 ? 0 : (f.back() - f.front()) / static_cast<double>(f.size() - 1);
}

// A short click into the delay (all wet, no feedback): the seconds to its echo.
double echo_at(int sync, int bpm, int32_t time_16ms = 350 * 16) {
    DspRig rig;
    GraphDesc g;
    rig.add(g, 1, T_CONST_G)->param[CONST_VALUE] = 0;
    NodeDesc *d = rig.add(g, 2, T_DELAY);
    d->param[DLY_TIME] = time_16ms; d->param[DLY_MIX] = kUnity; d->param[DLY_FEEDBACK] = 0; d->param[DLY_SYNC] = sync;
    rig.add(g, 3, T_MASTER_OUT);
    g.connect(1, 0, 2, Dst::In, 0); g.connect(1, 0, 2, Dst::In, 1); g.connect(2, 0, 3, Dst::In, 0);
    CHECK(rig.eng.load(g) == Err::Ok);
    rig.eng.set_transport(bpm, false, false);
    std::vector<double> y;
    rig.run(DspRig::blocks_for(1.5));                                      // (a glide to the tempo's time has ended)
    rig.eng.set_param(1, CONST_VALUE, 20000);
    rig.run(4, &y);
    rig.eng.set_param(1, CONST_VALUE, 0);
    rig.run(DspRig::blocks_for(1.2), &y);
    for (size_t i = 0; i < y.size(); i++) if (std::fabs(y[i]) > 3000) return static_cast<double>(i) / kSampleRate;
    return 0;
}

}  // namespace

TEST(sync_lengths_go_from_eight_bars_to_a_triplet_32th) {
    CHECK_EQ(sync_units(SYNC_OFF), 0);
    CHECK_EQ(sync_units(SYNC_8BAR), 32 * 48);
    CHECK_EQ(sync_units(SYNC_1BAR), 4 * 48);
    CHECK_EQ(sync_units(SYNC_4D), 72);
    CHECK_EQ(sync_units(SYNC_4), 48);
    CHECK_EQ(sync_units(SYNC_8T), 16);
    CHECK_EQ(sync_units(SYNC_32T), 4);
    for (int k = 2; k <= kSyncLens; k++) CHECK(sync_units(k) < sync_units(k - 1));
    CHECK_EQ(sync_units(-1), 0); CHECK_EQ(sync_units(kSyncLens + 1), 0);
}

TEST(sync_an_lfos_cycle_is_the_note_length_at_the_tempo) {
    struct C { int sync, bpm; double s; };
    for (const C &c : {C{SYNC_4, 120, 0.5}, C{SYNC_8T, 120, 1.0 / 6}, C{SYNC_16, 90, 60.0 / 90 / 4}, C{SYNC_2, 200, 0.6}}) {
        LfoRig l(c.sync, 0);
        l.rig.eng.set_transport(c.bpm, false, false);                      // the tempo counts with the clock stopped too
        CHECK_NEAR(period(l.run(4.0)), c.s, c.s * 0.004);
        l.rig.eng.set_transport(c.bpm, true, false);
        l.run(0.5);
        CHECK_NEAR(period(l.run(4.0)), c.s, c.s * 0.004);
    }
    LfoRig l(SYNC_4, 0);
    l.rig.eng.set_transport(120, true, false);
    l.run(1.0);
    l.rig.eng.set_transport(60, true, false);                              // the tempo turned while it plays
    l.run(1.0);
    CHECK_NEAR(period(l.run(5.0)), 1.0, 0.005);
}

TEST(sync_a_shared_lfo_goes_to_the_clocks_place_without_a_jump) {
    for (double before : {0.0, 0.07, 0.19, 0.31, 0.43}) {                  // it was anywhere in its cycle when the clock starts
        LfoRig l(SYNC_4, 0);
        l.rig.eng.set_transport(120, false, false);
        if (before > 0) l.run(before);
        l.rig.eng.set_transport(120, true, false);
        const std::vector<double> y = l.run(3.0);
        double off = 0, step = 0;
        for (size_t i = static_cast<size_t>(0.25 * kSampleRate); i < y.size(); i++) {
            const double beat = std::fmod(static_cast<double>(i) / kSampleRate * 2.0, 1.0);
            if (beat < 0.02 || beat > 0.98) continue;
            off = std::fmax(off, std::fabs(y[i] - 16000 * (2 * beat - 1)));
        }
        for (size_t i = 1; i < y.size(); i++) if (y[i] > y[i - 1]) step = std::fmax(step, y[i] - y[i - 1]);
        std::printf("    started %.2f s into it: off the clock by %.0f of 32000 after 0.25 s, the biggest rise in a sample %.0f\n", before, off, step);
        CHECK(off < 400);
        CHECK(step < 1200);
    }
}

TEST(sync_off_leaves_the_rate_and_a_synced_random_steps_with_the_clock) {
    LfoRig l(SYNC_OFF, 2 * 12 * 256);                                      // 4 Hz
    l.rig.eng.set_transport(77, true, false);
    CHECK_NEAR(period(l.run(4.0)), 0.25, 0.002);

    DspRig rig;
    GraphDesc g;
    NodeDesc *r = rig.add(g, 1, T_RANDOM_G);
    r->param[RND_MODE] = RNDM_STEP; r->param[RND_SYNC] = SYNC_8; r->param[RND_SLEW] = 0;
    rig.add(g, 2, T_MASTER_OUT);
    g.connect(1, 0, 2, Dst::In, 0);
    CHECK(rig.eng.load(g) == Err::Ok);
    rig.run(DspRig::blocks_for(0.13));
    rig.eng.set_transport(120, true, false);
    std::vector<double> y;
    rig.run(DspRig::blocks_for(6.0), &y);
    int steps = 0, late = 0;
    for (size_t i = static_cast<size_t>(0.6 * kSampleRate); i < y.size(); i++) {
        if (std::fabs(y[i] - y[i - 1]) < 200) continue;
        const double at = std::fmod(static_cast<double>(i) / kSampleRate, 0.25);
        if (std::fmin(at, 0.25 - at) > 0.004) late++; else steps++;
    }
    std::printf("    %d steps on the 8ths, %d elsewhere\n", steps, late);
    CHECK_EQ(late, 0);
    CHECK(steps >= 15);
}

TEST(sync_the_sweeping_effects_repeat_with_the_note_length) {
    struct F { const char *name; int type, sync; };
    for (const F &f : {F{"tremolo", T_TREMOLO, TRM_SYNC}, F{"phaser", T_PHASER, PHS_SYNC}, F{"flanger", T_FLANGER, FLG_SYNC}}) {
        auto wave = [&](int sync) {
            DspRig rig;
            GraphDesc g;
            NodeDesc *s = rig.add(g, 1, T_OSC_G);
            s->param[OSC_WAVE] = WAVE_SINE_; s->param[OSC_PITCH] = hz_to_pitch(440.0); s->param[OSC_LEVEL] = 12000;
            rig.add(g, 2, f.type)->param[f.sync] = sync;
            rig.add(g, 3, T_MASTER_OUT);
            g.connect(1, 0, 2, Dst::In, 0); g.connect(1, 0, 2, Dst::In, 1); g.connect(2, 0, 3, Dst::In, 0);
            CHECK(rig.eng.load(g) == Err::Ok);
            rig.eng.set_transport(120, true, false);
            rig.run(DspRig::blocks_for(1.0));
            std::vector<double> y, env;
            rig.run(DspRig::blocks_for(4.0), &y);
            const size_t w = static_cast<size_t>(kSampleRate / 100);       // the level every 10 ms
            for (size_t i = 0; i + w <= y.size(); i += w) env.push_back(rms(std::vector<double>(y.begin() + static_cast<long>(i), y.begin() + static_cast<long>(i + w))));
            return env;
        };
        auto apart = [](const std::vector<double> &e, size_t lag) {
            double d = 0, v = 0, m = 0;
            for (double x : e) m += x;
            m /= static_cast<double>(e.size());
            for (size_t i = 0; i + lag < e.size(); i++) { d += (e[i] - e[i + lag]) * (e[i] - e[i + lag]); v += (e[i] - m) * (e[i] - m); }
            return std::sqrt(d / v);
        };
        const std::vector<double> half = wave(SYNC_2);                      // a cycle of 1 s
        const double same = apart(half, 100), other = apart(half, 50);
        std::printf("    %-8s a cycle later %.3f, half a cycle later %.3f\n", f.name, same, other);
        CHECK(same < 0.1);
        CHECK(other > 4 * same);
    }
}

TEST(sync_the_delays_echo_is_the_note_length) {
    const double free_s = echo_at(SYNC_OFF, 120, 300 * 16);
    CHECK_NEAR(free_s, 0.3, 0.002);
    CHECK_NEAR(echo_at(SYNC_8, 120), 0.25, 0.002);
    CHECK_NEAR(echo_at(SYNC_8D, 120), 0.375, 0.002);
    CHECK_NEAR(echo_at(SYNC_16T, 90), 60.0 / 90 / 6, 0.002);
    CHECK_NEAR(echo_at(SYNC_2, 40), 0.75, 0.002);                          // 3 s: halved until it fits the line
}

TEST(sync_the_delay_follows_the_tempo_and_not_its_jitter) {
    // the echo of a sine: while the time stays the echo is steady, and a time that moves bends its pitch. A clock that shakes by 0.1 % must not.
    auto play = [](int shake) {
        DspRig rig;
        GraphDesc g;
        NodeDesc *s = rig.add(g, 1, T_OSC_G);
        s->param[OSC_WAVE] = WAVE_SINE_; s->param[OSC_PITCH] = hz_to_pitch(440.0); s->param[OSC_LEVEL] = 12000;
        NodeDesc *d = rig.add(g, 2, T_DELAY);
        d->param[DLY_MIX] = kUnity; d->param[DLY_FEEDBACK] = 0; d->param[DLY_SYNC] = SYNC_8;
        rig.add(g, 3, T_MASTER_OUT);
        g.connect(1, 0, 2, Dst::In, 0); g.connect(1, 0, 2, Dst::In, 1); g.connect(2, 0, 3, Dst::In, 0);
        CHECK(rig.eng.load(g) == Err::Ok);
        std::vector<double> y;
        for (int b = 0; b < DspRig::blocks_for(1.5); b++) {
            rig.eng.play_clock(true, 120000 + ((b / 20) & 1 ? shake : -shake), 0);
            rig.run(1, &y);
        }
        return y;
    };
    const std::vector<double> still = play(0), jitter = play(100), moved = play(2000);
    double a = 0, b = 0;
    for (size_t i = static_cast<size_t>(0.7 * kSampleRate); i < still.size(); i++) { a = std::fmax(a, std::fabs(jitter[i] - still[i])); b = std::fmax(b, std::fabs(moved[i] - still[i])); }
    std::printf("    a clock shaking by 0.1 %%: %.0f apart; by 2 %%: %.0f\n", a, b);
    CHECK(b > 1000);
    // (the first tempo it saw was 0.1 % off, so its echo is a hair earlier: a fixed distance, no bend)
    const std::vector<double> &j = jitter;
    double bend = 0;
    const size_t cyc = static_cast<size_t>(kSampleRate / 440.0 * 11 + 0.5);                                   // 11 cycles: 1200 samples at 48 kHz
    for (size_t i = static_cast<size_t>(0.7 * kSampleRate); i + cyc < j.size(); i++) bend = std::fmax(bend, std::fabs(j[i] - j[i + cyc]));
    double bend0 = 0;
    for (size_t i = static_cast<size_t>(0.7 * kSampleRate); i + cyc < still.size(); i++) bend0 = std::fmax(bend0, std::fabs(still[i] - still[i + cyc]));
    CHECK(bend < bend0 + 60);
}

TEST(sync_a_delay_switched_to_a_note_length_glides_there) {
    DspRig rig;
    GraphDesc g;
    NodeDesc *s = rig.add(g, 1, T_OSC_G);
    s->param[OSC_WAVE] = WAVE_SINE_; s->param[OSC_PITCH] = hz_to_pitch(110.0); s->param[OSC_LEVEL] = 12000;
    NodeDesc *d = rig.add(g, 2, T_DELAY);
    d->param[DLY_TIME] = 300 * 16; d->param[DLY_MIX] = kUnity; d->param[DLY_FEEDBACK] = 0;
    rig.add(g, 3, T_MASTER_OUT);
    g.connect(1, 0, 2, Dst::In, 0); g.connect(1, 0, 2, Dst::In, 1); g.connect(2, 0, 3, Dst::In, 0);
    CHECK(rig.eng.load(g) == Err::Ok);
    rig.run(DspRig::blocks_for(1.0));
    std::vector<double> y;
    rig.eng.set_param(2, DLY_SYNC, SYNC_8);
    rig.run(DspRig::blocks_for(0.6), &y);
    rig.eng.set_param(2, DLY_SYNC, SYNC_OFF);
    rig.run(DspRig::blocks_for(0.6), &y);
    double step = 0;
    for (size_t i = 1; i < y.size(); i++) step = std::fmax(step, std::fabs(y[i] - y[i - 1]));
    std::printf("    the biggest step %.0f (the sine's own: %.0f)\n", step, 12000 * 2 * 3.14159 * 110 / kSampleRate);
    CHECK(step < 12000 * 2 * 3.14159 * 110 / kSampleRate * 3);
}
