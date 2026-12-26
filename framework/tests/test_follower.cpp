// Follower (envelope follower, synth_modules.h): it follows a signal's level with its attack and release times, scaled by its gain,
// never above 1 nor below 0, and it is silent on silence.
#include "rig.h"

using namespace tst;

namespace {

// source (a global oscillator or a constant) -> Follower -> master left: the follower's output is what the master plays.
struct FollowBench {
    DspRig rig;
    FollowBench(int src_type, int attack_ms, int release_ms, int gain_q8) {
        GraphDesc g;
        NodeDesc *s = rig.add(g, 1, src_type);
        if (src_type == T_OSC_G) { s->param[OSC_WAVE] = WAVE_SINE_; s->param[OSC_PITCH] = hz_to_pitch(220.0); s->param[OSC_LEVEL] = 16384; }
        else s->param[CONST_VALUE] = 16384;                                      // a level of 0.5
        NodeDesc *f = rig.add(g, 2, T_FOLLOW_G);
        f->param[FOL_ATTACK] = attack_ms; f->param[FOL_RELEASE] = release_ms; f->param[FOL_GAIN] = gain_q8;
        rig.add(g, 3, T_MASTER_OUT);
        g.connect(1, 0, 2, Dst::In, 0);
        g.connect(2, 0, 3, Dst::In, 0);
        CHECK(rig.eng.load(g) == Err::Ok);
    }
    std::vector<double> run(double seconds) { std::vector<double> y; rig.run(DspRig::blocks_for(seconds), &y); return y; }
};

double at(const std::vector<double> &y, double seconds) { return y[static_cast<size_t>(seconds * kSampleRate)]; }

}  // namespace

TEST(follower_rises_in_its_attack_time_and_falls_in_its_release_time) {
    FollowBench b(T_CONST_G, 20, 200, 256);
    std::vector<double> up = b.run(0.5);
    const double target = 16384.0;
    std::printf("    follower: %.0f at the attack time, %.0f after 0.5 s (target %.0f)\n", at(up, 0.020), at(up, 0.49), target);
    CHECK(std::fabs(at(up, 0.020) / target - 0.632) < 0.03);                // one time constant: 1 - 1/e
    CHECK(std::fabs(at(up, 0.49) / target - 1.0) < 0.01);
    b.rig.eng.set_param(1, CONST_VALUE, 0);
    std::vector<double> down = b.run(0.5);
    std::printf("    follower: %.0f at the release time\n", at(down, 0.200));
    CHECK(std::fabs(at(down, 0.200) / target - 0.368) < 0.03);
    CHECK(at(down, 0.49) < 0.1 * target);
    for (double v : down) CHECK(v >= 0.0);
}

TEST(follower_holds_near_a_sines_peak_and_its_gain_stops_at_full_scale) {
    FollowBench b(T_OSC_G, 1, 300, 256);
    std::vector<double> y = b.run(1.0);
    double lo = 1e9, hi = 0;
    for (size_t i = static_cast<size_t>(0.5 * kSampleRate); i < y.size(); i++) { lo = std::fmin(lo, y[i]); hi = std::fmax(hi, y[i]); }
    std::printf("    follower on a sine of peak 16384: %.0f .. %.0f\n", lo, hi);
    CHECK(hi < 16384.0 * 1.01 && hi > 16384.0 * 0.95);
    CHECK(lo > 16384.0 * 0.9);                                               // a small ripple at a release of 300 ms
    FollowBench loud(T_CONST_G, 1, 100, 8 * 256);                            // 0.5 x 8: clipped at 1
    std::vector<double> z = loud.run(0.3);
    CHECK(at(z, 0.25) >= 32766.0);
}

TEST(follower_on_silence_is_zero) {
    DspRig rig;
    GraphDesc g;
    rig.add(g, 2, T_FOLLOW_G);
    rig.add(g, 3, T_MASTER_OUT);
    g.connect(2, 0, 3, Dst::In, 0);
    CHECK(rig.eng.load(g) == Err::Ok);
    std::vector<double> y;
    rig.run(DspRig::blocks_for(0.1), &y);
    for (double v : y) CHECK(v == 0.0);
}

// Gate mode (a comparator, 2026-12-26): the follower's level against a threshold, a hysteresis of 30 %: the output is a gate, 0 or full.
TEST(follower_in_gate_mode_is_a_comparator_with_a_hysteresis) {
    FollowBench b(T_CONST_G, 2, 20, 256);
    b.rig.eng.set_param(2, FOL_MODE, 1);
    b.rig.eng.set_param(2, FOL_THRESH, 8192);                                // level 0.25: the source is 0.5
    std::vector<double> y = b.run(0.1);
    CHECK(at(y, 0.09) >= 32766.0);                                           // above: on, at full scale (not the level)
    for (double v : y) CHECK(v == 0.0 || v >= 32766.0);
    b.rig.eng.set_param(1, CONST_VALUE, 5000);                               // 0.15: below the level but above 70 % of it (0.175)? no: 0.15 < 0.175, off
    y = b.run(0.2);
    CHECK(at(y, 0.19) == 0.0);
    b.rig.eng.set_param(1, CONST_VALUE, 7500);                               // 0.229: between 0.175 and 0.25: it stays off (a rising signal has to pass the level)
    y = b.run(0.1);
    CHECK(at(y, 0.09) == 0.0);
    b.rig.eng.set_param(1, CONST_VALUE, 16384);
    y = b.run(0.1);
    CHECK(at(y, 0.09) >= 32766.0);
    b.rig.eng.set_param(1, CONST_VALUE, 7500);                               // ... and falling to 0.229: it stays on (the hysteresis)
    y = b.run(0.2);
    CHECK(at(y, 0.19) >= 32766.0);
    b.rig.eng.set_param(1, CONST_VALUE, 3000);
    y = b.run(0.2);
    CHECK(at(y, 0.19) == 0.0);
    b.rig.eng.set_param(2, FOL_MODE, 0);                                     // back to a follower: a level again
    b.rig.eng.set_param(1, CONST_VALUE, 16384);
    y = b.run(0.2);
    CHECK(at(y, 0.19) > 15000.0 && at(y, 0.19) < 17000.0);
}
