// Clicks when an oscillator's Timbre / Morph / PW move (the user, 2026-12-09: "OSCs are clicking / skipping samples when modulating
// parameters, by hand and with a MOD source": Pulsar timbre and morph, Buzz timbre, Pulse on a rapid PW change, FM2 timbre, Terra morph
// and timbre, Terrn morph). The module alone, as the engine plays it (a block per call), C3 held 1 s while the value moves like a knob (a
// new value every 10 ms, 0.05 -> 0.95 -> 0.05 in 0.5 s, twice) or under an LFO on a cable (8 Hz, 0.5 +- 0.45). A value moving smoothly
// keeps every step from one sample to the next within what the oscillator does when held at any value of that range (steady renders at
// 0.05, 0.10 .. 0.95); a jump in the waveform (a value stepping once a block, a phase that jumps) steps out of it.
#include <algorithm>
#include <string>
#include <vector>
#include "rig.h"

using namespace tst;

namespace {

struct Osc { const char *name; int type, model_param, model, pitch_param, timbre_param, morph_param; };
const Osc kOscs[] = {
    {"Pulse", T_OSC, OSC_WAVE, WAVE_PULSE_, OSC_PITCH, OSC_PW, -1},
    {"Pulsar", T_OSCX, OSCX_ENGINE, OSCX_PULSAR, OSCX_PITCH, OSCX_TIMBRE, OSCX_MORPH},
    {"FM2", T_OSCX, OSCX_ENGINE, OSCX_FM2, OSCX_PITCH, OSCX_TIMBRE, OSCX_MORPH},
    {"Fold", T_OSCX, OSCX_ENGINE, OSCX_FOLD, OSCX_PITCH, OSCX_TIMBRE, OSCX_MORPH},
    {"Terra", T_OSCX, OSCX_ENGINE, OSCX_TERRA, OSCX_PITCH, OSCX_TIMBRE, OSCX_MORPH},
    {"Buzz", T_MIOSC, MI_MODEL, MI_BUZZ, MI_PITCH, MI_TIMBRE, MI_MORPH_P},
    {"Terrn", T_MIOSC, MI_MODEL, MI_P_TERRAIN, MI_PITCH, MI_TIMBRE, MI_MORPH_P},
};

constexpr int kNote = 48;
constexpr double kPi = 3.14159265358979323846;

double sweep(double t) { const double u = std::fmod(t, 0.5) / 0.5; return 0.05 + 0.9 * (u < 0.5 ? 2 * u : 2 - 2 * u); }
double lfo(double t) { return (14700.0 / 32768.0) * std::sin(2 * kPi * 8.0 * t); }

enum How { STEADY, KNOB, LFO };

std::vector<double> render(const Osc &o, int param, How how, double v = 0.5, double seconds = 1.0) {
    DspRig rig;
    Memory mem{&rig.heap, &rig.heap, nullptr};
    Module *m = rig.eng.registry().get(o.type)->create(mem);
    for (int j = 0; j < m->info().n_param; j++) m->set_param(j, m->info().param[j].def);
    m->set_param(o.model_param, o.model);
    m->set_param(o.pitch_param, kNote * 256);
    m->set_param(param, static_cast<int32_t>((how == KNOB ? sweep(0) : v) * 32767));
    m->reset();
    q15 cv[kBlock] = {}, gate[kBlock], mod[kBlock], out[kBlock];
    for (q15 &g : gate) g = kUnity;
    VoiceState vs;
    ProcessCtx ctx{kBlock, 0, &vs, nullptr, nullptr, nullptr, nullptr};
    std::vector<double> y;
    const int total = DspRig::blocks_for(seconds) * kBlock, step = kSampleRate / 100;      // (a knob value every 10 ms)
    for (int i = 0; i < total; i += kBlock) {
        Ports p{};
        for (auto &in : p.in) in = cv;
        p.in[1] = gate; p.out[0] = out;
        if (how == KNOB && i % step < kBlock) m->set_param(param, static_cast<int32_t>(sweep(static_cast<double>(i - i % step) / kSampleRate) * 32767));
        if (how == LFO) {
            for (int k = 0; k < kBlock; k++) mod[k] = static_cast<q15>(lfo(static_cast<double>(i + k) / kSampleRate) * 32767);
            p.mod[param] = mod;
        }
        m->process(ctx, p);
        for (int k = 0; k < kBlock; k++) y.push_back(out[k]);
    }
    destroy_module(rig.heap, m);
    return y;
}

const size_t kFrom = static_cast<size_t>(0.05 * kSampleRate);      // (past the start)
struct Steps { double d1 = 1, d2 = 1; };                           // the biggest first and second differences
Steps biggest(const std::vector<double> &y) {
    Steps s;
    for (size_t i = kFrom; i < y.size(); i++) {
        s.d1 = std::max(s.d1, std::fabs(y[i] - y[i - 1]));
        s.d2 = std::max(s.d2, std::fabs(y[i] - 2 * y[i - 1] + y[i - 2]));
    }
    return s;
}
// The value at sample i
double value_at(How how, size_t i) {
    const int step = kSampleRate / 100;
    return how == KNOB ? sweep(static_cast<double>(i - i % step) / kSampleRate) : 0.5 + lfo(static_cast<double>(i) / kSampleRate);
}

}  // namespace

TEST(oscillators_do_not_click_when_their_values_move) {
    int worst = 0;
    for (const Osc &o : kOscs) {
        for (int which = 0; which < 2; which++) {
            const int param = which ? o.morph_param : o.timbre_param;
            if (param < 0) continue;
            Steps env[20];                                                   // held at 0.05 k
            for (int k = 1; k <= 19; k++) env[k] = biggest(render(o, param, STEADY, 0.05 * k, 0.3));
            int clicks[3] = {};
            double most[3] = {};
            for (How how : {KNOB, LFO}) {
                const std::vector<double> y = render(o, param, how);
                for (size_t i = kFrom; i < y.size(); i++) {
                    double lo = 1, hi = 0;                                   // the values of the last 15 ms (a glide, a pulsaret lag behind)
                    for (int ms = 0; ms <= 15; ms++) {
                        const double v = value_at(how, i > static_cast<size_t>(ms * kSampleRate / 1000) ? i - ms * kSampleRate / 1000 : 0);
                        lo = std::min(lo, v); hi = std::max(hi, v);
                    }
                    Steps e{1, 1};                                           // what those values do, and the ones beside them (+-0.1)
                    for (int k = 1; k <= 19; k++) if (0.05 * k >= lo - 0.1001 && 0.05 * k <= hi + 0.1001) { e.d1 = std::max(e.d1, env[k].d1); e.d2 = std::max(e.d2, env[k].d2); }
                    const double r = std::max(std::fabs(y[i] - y[i - 1]) / e.d1, std::fabs(y[i] - 2 * y[i - 1] + y[i - 2]) / e.d2);
                    if (r > 1.25) clicks[how]++;
                    most[how] = std::max(most[how], r);
                }
                worst = std::max(worst, clicks[how]);
            }
            std::printf("    %-7s %-6s clicks: knob %4d (x %.2f), LFO %4d (x %.2f)\n", o.name, which ? "morph" : "timbre",
                        clicks[KNOB], most[KNOB], clicks[LFO], most[LFO]);
            // (FM2's Morph picks one of 16 ratios: the modulator's frequency steps as it passes from one to the next, by design)
            const bool stepped = o.type == T_OSCX && o.model == OSCX_FM2 && which == 1;
            if (!stepped) { CHECK(clicks[KNOB] == 0); CHECK(clicks[LFO] == 0); }
        }
    }
    std::printf("    the most clicks: %d\n", worst);
}
