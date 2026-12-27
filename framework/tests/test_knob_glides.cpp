// The knobs that glide (KnobGlide, synth_modules.cpp): the Filter's Res in every algorithm and mode, the Shaper's Drive and Out. A constant goes in, so
// the output only moves because the knob does: turned in one go it must run there, not jump, and end where a module started on that value is.
#include <cmath>
#include <vector>
#include "rig.h"

using namespace sc;
using namespace tst;

namespace {

struct Rig {
    DspRig rig;
    Module *m;
    int64_t t = 0;
    double hz;                                                              // the input: a sine at hz, 0: a constant
    Rig(int type, std::vector<std::pair<int, int32_t>> set, double f) : hz(f) {
        Memory mem{&rig.heap, &rig.heap, nullptr};
        m = rig.eng.registry().get(type)->create(mem);
        for (int j = 0; j < m->info().n_param; j++) m->set_param(j, m->info().param[j].def);
        for (auto &s : set) m->set_param(s.first, s.second);
        m->reset();
    }
    ~Rig() { destroy_module(rig.heap, m); }
    std::vector<double> run(double seconds) {
        std::vector<double> y;
        VoiceState vs;
        ProcessCtx ctx{kBlock, 0, &vs, nullptr, nullptr, nullptr, nullptr};
        q15 in[kBlock], out[kBlock];
        for (int b = 0; b < DspRig::blocks_for(seconds); b++) {
            for (q15 &x : in) { x = static_cast<q15>(hz > 0 ? std::lround(4000 * std::sin(6.283185307 * hz * static_cast<double>(t) / kSampleRate)) : 4000); t++; }
            Ports p{};
            for (auto &i : p.in) i = in;
            p.out[0] = out;
            m->process(ctx, p);
            for (q15 o : out) y.push_back(o);
        }
        return y;
    }
};
double step_of(const std::vector<double> &y) { double w = 0; for (size_t i = 1; i < y.size(); i++) w = std::fmax(w, std::fabs(y[i] - y[i - 1])); return w; }
double peak_of(const std::vector<double> &y) { double w = 0; for (double v : y) w = std::fmax(w, std::fabs(v)); return w; }
// The biggest corner: a value that jumps, or bends at once (the second difference)
double bend_of(const std::vector<double> &y) { double w = 0; for (size_t i = 2; i < y.size(); i++) w = std::fmax(w, std::fabs(y[i] - 2 * y[i - 1] + y[i - 2])); return w; }

}  // namespace

TEST(filter_resonance_glides_and_lands) {
    struct Case { const char *name; int algo, mode, sections; };
    for (const Case &c : {Case{"LP", FLTA_SVF, FLTM_LP, 1}, Case{"LP24", FLTA_SVF, FLTM_LP, 2}, Case{"BP", FLTA_SVF, FLTM_BP, 1}, Case{"HP", FLTA_SVF, FLTM_HP, 1},
                          Case{"Notch", FLTA_SVF, FLTM_NOTCH, 1}, Case{"AP", FLTA_SVF, FLTM_AP, 1}, Case{"Ladder", FLTA_LADDER, FLTM_LP, 1}, Case{"Cham", FLTA_CHAM, FLTM_LP, 1}}) {
        auto with = [&](int32_t res) { return std::vector<std::pair<int, int32_t>>{{FLT_ALGO, c.algo}, {FLT_MODE, c.mode}, {FLT_SECTIONS, c.sections}, {FLT_CUTOFF, 72 * 256}, {FLT_RES, res}}; };
        // a sine at half the cutoff: the resonance moves its level (and phase) smoothly, wherever in the sine's cycle the knob moves
        double before = 0, during = 0, err = 0;
        for (int k = 0; k < 6; k++) {
            Rig a(T_FILTER_G, with(2000), 261.6), b(T_FILTER_G, with(24000), 261.6);
            const double lead = 0.1 + 0.0007 * k;
            before = std::fmax(before, bend_of(a.run(lead)));
            b.run(lead);
            a.m->set_param(FLT_RES, 24000);
            during = std::fmax(during, bend_of(a.run(0.4)));
            b.run(0.4);
            const std::vector<double> ya = a.run(0.05), yb = b.run(0.05);
            before = std::fmax(before, bend_of(yb));
            for (size_t i = 0; i < ya.size(); i++) err = std::fmax(err, std::fabs(ya[i] - yb[i]));
        }
        std::printf("    %-6s bend %5.1f with Res still, %5.1f while it moves; %.0f from one started there\n", c.name, before, during, err);
        CHECK(during < 1.2 * before + 5);
        CHECK(err <= 2);
    }
}

TEST(shaper_drive_and_out_glide_and_land) {
    for (int knob : {static_cast<int>(SHP_DRIVE), static_cast<int>(SHP_OUT)})
        for (int autog : {0, 1}) {
            auto with = [&](int32_t v) { return std::vector<std::pair<int, int32_t>>{{SHP_MODE, SHPM_TANH}, {SHP_DRIVE, 0}, {SHP_OUT, 0}, {SHP_AUTO, autog}, {SHP_MIX, kUnity}, {knob, v}}; };
            Rig a(T_SHAPER_G, with(0), 0), b(T_SHAPER_G, with(256), 0);
            const double from = a.run(0.05).back(), to = b.run(0.05).back();
            a.m->set_param(knob, 256);                                       // +6 dB in one go
            const std::vector<double> y = a.run(0.3);
            std::printf("    %-5s Auto %d: %.0f -> %.0f, the biggest step %.0f\n", knob == SHP_DRIVE ? "Drive" : "Out", autog, from, to, step_of(y));
            CHECK(step_of(y) < 40);                                          // (one jump: about 3000)
            CHECK_NEAR(y.back(), to, 2);
            CHECK(peak_of(y) <= std::fmax(std::fabs(from), std::fabs(to)) + 40);
        }
}
