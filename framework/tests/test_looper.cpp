// The Looper (fx2_modules.h, 2026-12-26): Rec waits for the bar line and records a bar, then the loop plays over the input.
#include <algorithm>
#include "rig.h"

using namespace tst;

namespace {

// A constant `dc` (the test moves it) -> Looper (both inputs) -> master, the clock at 120 BPM (a beat is 0.5 s: a 4-beat loop is 2 s).
struct Rig {
    DspRig rig{4, true};                                       // (a bulk heap of its own: the loop is 576 KB)
    GraphDesc g;
    NodeDesc *fx = nullptr;
    std::vector<double> y;
    explicit Rig(int length = 1) {
        NodeDesc *s = rig.add(g, 1, T_CONST_G);
        s->param[CONST_VALUE] = 0;
        fx = rig.add(g, 2, T_LOOPER);
        fx->param[LPR_LENGTH] = length;
        rig.add(g, 3, T_MASTER_OUT);
        g.connect(1, 0, 2, Dst::In, 0);
        g.connect(1, 0, 2, Dst::In, 1);
        g.connect(2, 0, 3, Dst::In, 0);
        CHECK(rig.eng.load(g) == Err::Ok);
    }
    void run(double seconds) { rig.run(DspRig::blocks_for(seconds), &y); }
    void input(int32_t v) { rig.eng.set_param(1, CONST_VALUE, v); }
    double at(double sec) const { return y[static_cast<size_t>(sec * kSampleRate)]; }
};

}  // namespace

TEST(looper_records_from_the_bar_line_and_plays_the_loop_over_the_input) {
    Rig r;
    r.rig.eng.set_transport(120, true, false);
    r.run(0.3);
    r.rig.eng.set_param(2, LPR_MODE, LPRM_REC);                // armed at 0.3 s: the bar line is at 2 s
    r.run(1.7 + 0.001);
    r.input(8000);                                             // the first second of the bar (2 .. 3 s) is a level, the second one silent
    r.run(1.0);
    r.input(0);
    r.run(1.0);                                                // 3 .. 4 s: silence; the loop is made at 4 s
    r.run(3.0);                                                // 4 .. 7 s: the loop plays: level, silence, level
    std::printf("    the loop at 4.5 s: %.0f, 5.5 s: %.0f, 6.5 s: %.0f; before the bar line %.0f\n", r.at(4.5), r.at(5.5), r.at(6.5), r.at(1.5));
    CHECK_NEAR(r.at(1.5), 0.0, 1.0);                           // nothing before it (the input alone: nothing)
    CHECK_NEAR(r.at(2.5), 8000.0, 1.0);                        // the input passes while it records
    CHECK_NEAR(r.at(4.5), 8000.0, 1.0);
    CHECK_NEAR(r.at(5.5), 0.0, 1.0);
    CHECK_NEAR(r.at(6.5), 8000.0, 1.0);
    // the loop's seam is on the bar line: the level starts within a block of 4 s, 6 s
    size_t first = 0;
    for (size_t i = static_cast<size_t>(3.9 * kSampleRate); i < r.y.size(); i++) if (r.y[i] > 4000.0) { first = i; break; }
    std::printf("    the loop starts at %.4f s\n", static_cast<double>(first) / kSampleRate);
    CHECK_NEAR(static_cast<double>(first) / kSampleRate, 4.0, 0.0025);                  // (the input rose 1 ms into the bar)
    // the level and the clear
    r.rig.eng.set_param(2, LPR_LEVEL, 8192);
    r.run(0.6);
    CHECK_NEAR(r.y.back(), r.y.back() > 100 ? 2000.0 : 0.0, 1.0);
    r.rig.eng.set_param(2, LPR_LEVEL, kUnity);
    r.rig.eng.set_param(2, LPR_MODE, LPRM_CLEAR);
    r.run(2.5);
    CHECK_NEAR(r.at(static_cast<double>(r.y.size()) / kSampleRate - 0.1), 0.0, 1.0);
}

TEST(looper_dub_adds_the_input_and_play_adds_nothing) {
    Rig r(0);                                                  // 2 beats: a second
    r.rig.eng.set_transport(120, false, false);                // the clock stopped: Rec starts at once
    r.input(4000);
    r.rig.eng.set_param(2, LPR_MODE, LPRM_REC);
    r.run(1.2);                                                // the loop is made at 1 s: 4000
    r.input(0);
    r.run(1.0);
    CHECK_NEAR(r.at(1.5), 4000.0, 1.0);
    CHECK_NEAR(r.at(2.1), 4000.0, 1.0);
    r.rig.eng.set_param(2, LPR_MODE, LPRM_DUB);
    r.input(1000);
    r.run(1.0);                                                // a full pass over it: the loop is 5000 from here on
    r.input(0);
    r.run(1.0);
    std::printf("    after a dub: %.0f\n", r.at(3.9));
    CHECK_NEAR(r.at(3.9), 5000.0, 4.0);
    r.rig.eng.set_param(2, LPR_MODE, LPRM_PLAY);
    r.input(500);
    r.run(2.0);
    CHECK_NEAR(r.at(5.9), 5500.0, 4.0);                        // the input over the loop, which stays what it was
    r.input(0);
    r.run(1.0);
    CHECK_NEAR(r.at(6.9), 5000.0, 4.0);
    // a feedback below 1 lets the old loop fade at each dub pass
    r.rig.eng.set_param(2, LPR_FEEDBACK, kUnity / 2);
    r.rig.eng.set_param(2, LPR_MODE, LPRM_DUB);
    r.run(3.1);                                                // 7 .. 8 s reads 5000 and writes 2500, 8 .. 9 reads 2500 and writes 1250
    CHECK_NEAR(r.at(8.9), 2500.0, 5.0);
    CHECK_NEAR(r.at(9.9), 1250.0, 5.0);
}

// A loop longer than the buffer (4 bars at 120 BPM is 8 s) is cut to the buffer's length and runs on its own.
TEST(looper_cuts_a_loop_longer_than_its_buffer) {
    Rig r(3);
    r.rig.eng.set_transport(120, false, false);
    r.input(6000);
    r.rig.eng.set_param(2, LPR_MODE, LPRM_REC);
    r.run(0.1);
    r.input(0);
    r.run(3.1 - 0.1);                                          // the loop is made at kLooperMaxMs
    r.run(0.3);
    const double secs = kLooperMaxMs / 1000.0;
    std::printf("    a 4-bar loop of %.1f s: %.0f at %.2f s\n", secs, r.at(secs + 0.05), secs + 0.05);
    CHECK_NEAR(r.at(secs + 0.05), 6000.0, 2.0);                // the first 0.1 s again, a buffer later
    CHECK_NEAR(r.at(secs + 0.2), 0.0, 2.0);
}
