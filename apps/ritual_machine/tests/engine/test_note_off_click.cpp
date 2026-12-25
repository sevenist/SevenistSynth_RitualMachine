// A note let go on a patch with no amp of its own (an oscillator and a filter, no Gain and Envelope): the voice fades out through the release
// fade (ADR-054) instead of being cut. The user (2026-12-24): a little click at the note off.
#include <algorithm>
#include <cmath>
#include <vector>
#include "rig.h"
#include "platform/engine/engine_synth.h"

extern "C" {
#include "core/rack.h"
#include "core/synth_config.h"
#include "core/synth_params.h"
}

using namespace tst;

namespace {
struct NoAmp {
    std::vector<uint8_t> fast = std::vector<uint8_t>(6u << 20), bulk = std::vector<uint8_t>(6u << 20);
    rack_t rack;
    synth_params_t params;
    NoAmp(int wave, int filter_type, float cut) {
        CHECK_EQ(engine_synth_init(fast.data(), fast.size(), bulk.data(), bulk.size()), 0);
        synth_params_default(&params);
        rack_clear(&rack);
        rack_insert(&rack, 0, MOD_OSC);
        rack.slot[0].v[MP_OC_WAVE] = static_cast<float>(wave);
        rack_insert(&rack, 1, MOD_FILTER);
        rack.slot[1].v[MP_FL_TYPE] = static_cast<float>(filter_type);
        rack.slot[1].v[MP_FL_CUT] = cut;
        rack_cables_from_rows(&rack);
        rack.cfg.voices = 4;
        engine_synth_build(&rack, &params);
    }
    ~NoAmp() { engine_synth_shutdown(); }
    void run(double seconds, std::vector<double> &l) {
        const int frames = static_cast<int>(seconds * engine_synth_sample_rate());
        std::vector<int16_t> buf(static_cast<size_t>(frames) * 2);
        for (int done = 0; done < frames;) {
            const int n = std::min(frames - done, 173);
            engine_synth_render(&buf[static_cast<size_t>(done) * 2], n);
            done += n;
        }
        for (int i = 0; i < frames; i++) l.push_back(buf[static_cast<size_t>(i) * 2]);
    }
};
}  // namespace

// The largest step between two samples in the 30 ms after the note off, against the largest one of the note while it is held.
TEST(a_note_off_without_an_amp_does_not_click) {
    struct Case { int wave; int ft; float cut; int note; const char *what; };
    const Case cases[] = {
        {0, 1, 8000, 36, "sine, bass"}, {0, 1, 8000, 60, "sine"}, {1, 1, 3000, 36, "saw (wave 1) through a low-pass, bass"},
        {1, 7, 2000, 48, "saw through the ladder"}, {2, 1, 8000, 41, "wave 2, low"},
    };
    for (const Case &c : cases) {
        NoAmp a(c.wave, c.ft, c.cut);
        std::vector<double> y;
        engine_synth_note_on(c.note);
        a.run(0.4, y);
        const size_t off = y.size();
        engine_synth_note_off(c.note);
        a.run(0.3, y);
        const double sr = engine_synth_sample_rate();
        double held = 0, after = 0;
        for (size_t i = off - static_cast<size_t>(0.1 * sr); i < off; i++) held = std::max(held, std::fabs(y[i] - y[i - 1]));
        for (size_t i = off; i < off + static_cast<size_t>(0.03 * sr); i++) after = std::max(after, std::fabs(y[i] - y[i - 1]));
        double peak = 0;
        for (size_t i = off - static_cast<size_t>(0.1 * sr); i < off; i++) peak = std::max(peak, std::fabs(y[i]));
        std::printf("    %s: largest step held %.0f, in the 30 ms after the note off %.0f (the wave's peak %.0f)\n", c.what, held, after, peak);
        if (c.wave == 0 && c.note == 36) {                             // a smooth bass sine: what the fade adds above it is the tick (its second difference's energy)
            double hf = 0;
            for (size_t i = off - 20; i < off + static_cast<size_t>(0.04 * sr); i++) { const double d2 = y[i + 1] - 2 * y[i] + y[i - 1]; hf += d2 * d2; }
            std::printf("      high-frequency energy %.0f (the sine alone about 1500; an 8 ms fade made 3400)\n", hf);
            CHECK(hf < 2200.0);
        }
        CHECK(after < 1.1 * held + 8.0);
        CHECK(std::fabs(y.back()) < 8.0);                              // and it ends
    }
}
