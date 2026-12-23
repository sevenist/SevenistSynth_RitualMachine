// KeyMap (the note follower) and Random (synth_modules.h): two modulation sources. A constant stands in for the pitch CV or the gate, the
// module's output is what the master plays.
#include "rig.h"

using namespace tst;

namespace {

// a constant -> KeyMap (global) -> master: the output of the map for a pitch CV
double keymap_out(int cv, int centre, int span) {
    DspRig rig;
    GraphDesc g;
    rig.add(g, 1, T_CONST_G)->param[CONST_VALUE] = cv;
    NodeDesc *k = rig.add(g, 2, T_KEYMAP_G);
    k->param[KEY_CENTRE] = centre; k->param[KEY_SPAN] = span;
    rig.add(g, 3, T_MASTER_OUT);
    g.connect(1, 0, 2, Dst::In, 0);
    g.connect(2, 0, 3, Dst::In, 0);
    CHECK(rig.eng.load(g) == Err::Ok);
    std::vector<double> y;
    rig.run(4, &y);
    return y.back();
}

int cv_of_note(int note) { return (note - 60) * 32768 / 72; }                // NoteIn's pitch CV: 1.0 = 72 semitones above C4

struct RandBench {
    DspRig rig;
    RandBench(int mode, double hz, int slew_ms = 0, bool uni = false, bool gated = false) {
        GraphDesc g;
        NodeDesc *r = rig.add(g, 2, T_RANDOM_G);
        r->param[RND_MODE] = mode;
        r->param[RND_RATE] = static_cast<int32_t>(std::lround(std::log2(hz) * 12 * 256));
        r->param[RND_SLEW] = slew_ms;
        r->param[RND_UNIPOLAR] = uni ? 1 : 0;
        rig.add(g, 3, T_MASTER_OUT);
        if (gated) { rig.add(g, 1, T_CONST_G)->param[CONST_VALUE] = 0; g.connect(1, 0, 2, Dst::In, 0); }
        g.connect(2, 0, 3, Dst::In, 0);
        CHECK(rig.eng.load(g) == Err::Ok);
    }
    std::vector<double> run(double seconds) { std::vector<double> y; rig.run(DspRig::blocks_for(seconds), &y); return y; }
};

int changes(const std::vector<double> &y, double min_jump) {
    int n = 0;
    for (size_t i = 1; i < y.size(); i++) if (std::fabs(y[i] - y[i - 1]) > min_jump) n++;
    return n;
}

double max_step(const std::vector<double> &y) {
    double m = 0;
    for (size_t i = 1; i < y.size(); i++) m = std::fmax(m, std::fabs(y[i] - y[i - 1]));
    return m;
}

}  // namespace

TEST(keymap_is_zero_at_the_centre_and_follows_the_keys_up_and_down) {
    const double c4 = keymap_out(cv_of_note(60), 60, 60);
    const double c5 = keymap_out(cv_of_note(72), 60, 60);                    // an octave up of a span of five
    const double c3 = keymap_out(cv_of_note(48), 60, 60);
    std::printf("    key map: C4 %.0f, C5 %.0f, C3 %.0f (of 32767)\n", c4, c5, c3);
    CHECK(std::fabs(c4) < 8);
    CHECK(std::fabs(c5 - 32767.0 * 12 / 60) < 40);
    CHECK(std::fabs(c3 + 32767.0 * 12 / 60) < 40);
}

TEST(keymap_centre_and_span_move_the_zero_and_the_slope) {
    CHECK(std::fabs(keymap_out(cv_of_note(72), 72, 60)) < 8);               // the centre on C5: zero there
    CHECK(keymap_out(cv_of_note(60), 72, 60) < -6000);                      // and C4 under it
    CHECK(keymap_out(cv_of_note(72), 60, 12) > 32700);                      // a span of an octave: C5 is full scale
    CHECK(keymap_out(cv_of_note(120), 60, 12) > 32700);                     // and it stops there
    CHECK(keymap_out(cv_of_note(0), 60, 12) < -32700);
}

TEST(random_step_holds_a_value_for_a_period_and_changes_at_the_rate) {
    RandBench b(RNDM_STEP, 10.0);
    std::vector<double> y = b.run(2.0);
    const int n = changes(y, 200);
    std::printf("    random step at 10 Hz: %d changes in 2 s\n", n);
    CHECK(n >= 17 && n <= 23);
    double lo = 1e9, hi = -1e9;
    for (double v : y) { lo = std::fmin(lo, v); hi = std::fmax(hi, v); }
    CHECK(lo < -8000 && hi > 8000);                                          // it spreads over the range
    CHECK(lo >= -32768 && hi <= 32767);
}

TEST(random_smooth_goes_in_lines_where_step_jumps) {
    RandBench step(RNDM_STEP, 5.0), smooth(RNDM_SMOOTH, 5.0);
    const double js = max_step(step.run(2.0)), jm = max_step(smooth.run(2.0));
    std::printf("    biggest sample step: Step %.0f, Smooth %.0f\n", js, jm);
    CHECK(js > 2000);
    CHECK(jm < 400);                                                         // 65535 over 9600 samples at the most: 7 a sample (a block's edges 30)
}

TEST(random_noise_is_white_noise_over_the_range) {
    RandBench b(RNDM_NOISE, 1.0);
    const double r = tst::rms(b.run(0.5));
    std::printf("    random noise rms %.0f (a uniform full range: 18900)\n", r);
    CHECK(r > 17000 && r < 20800);
}

TEST(random_slew_darkens_the_noise_and_rounds_the_steps) {
    RandBench raw(RNDM_NOISE, 1.0), slewed(RNDM_NOISE, 1.0, 20);
    std::vector<double> ra = raw.run(0.6), sl = slewed.run(0.6);
    ra.erase(ra.begin(), ra.begin() + 9600);                                  // (its first value, random, takes some time constants to go)
    sl.erase(sl.begin(), sl.begin() + 9600);
    const double a = tst::rms(ra), s = tst::rms(sl);
    std::printf("    noise rms: raw %.0f, slew 20 ms %.0f\n", a, s);
    CHECK(s < 0.05 * a);                                                      // a one-pole of 960 samples: about 0.023
    RandBench steps(RNDM_STEP, 5.0, 50);
    CHECK(max_step(steps.run(2.0)) < 600);                                    // the jump is spread over a few time constants
}

TEST(random_unipolar_stays_positive) {
    RandBench b(RNDM_STEP, 20.0, 0, true);
    for (double v : b.run(1.0)) CHECK(v >= 0.0);
    RandBench n(RNDM_NOISE, 1.0, 0, true);
    double hi = 0;
    for (double v : n.run(0.2)) { CHECK(v >= 0.0); hi = std::fmax(hi, v); }
    CHECK(hi > 30000);
}

TEST(random_note_takes_a_new_value_on_each_gate_and_holds_it) {
    RandBench b(RNDM_NOTE, 1.0, 0, false, true);
    std::vector<double> held = b.run(0.2);
    CHECK_EQ(changes(held, 1), 0);                                           // no gate: nothing moves
    std::vector<double> values;
    for (int k = 0; k < 6; k++) {
        b.rig.eng.set_param(1, CONST_VALUE, 32767);                          // a key down
        std::vector<double> on = b.run(0.1);
        CHECK_EQ(changes(on, 1), 0);                                         // the value holds while the key is down
        values.push_back(on.back());
        b.rig.eng.set_param(1, CONST_VALUE, 0);
        b.run(0.05);
    }
    int distinct = 0;
    for (size_t i = 1; i < values.size(); i++) if (std::fabs(values[i] - values[i - 1]) > 100) distinct++;
    std::printf("    random per note: %d of 5 notes got a value unlike the one before\n", distinct);
    CHECK(distinct >= 4);
}

TEST(random_instances_do_not_repeat_each_other) {
    RandBench a(RNDM_STEP, 10.0), b(RNDM_STEP, 10.0);
    std::vector<double> x = a.run(0.5), y = b.run(0.5);
    int same = 0;
    for (size_t i = 0; i < x.size(); i++) same += x[i] == y[i];
    CHECK(same < static_cast<int>(x.size()) / 4);
}
