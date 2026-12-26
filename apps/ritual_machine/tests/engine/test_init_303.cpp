// The Modular engine's new-sound patch (Init): a simple 303 (the user, 2026-12-24), through the production path. And the pad's "Edit in rack" sound:
// one Sampler straight to the output.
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
struct App303 {
    std::vector<uint8_t> fast = std::vector<uint8_t>(6u << 20), bulk = std::vector<uint8_t>(6u << 20);
    rack_t rack;
    synth_params_t params;
    App303() {
        CHECK_EQ(engine_synth_init(fast.data(), fast.size(), bulk.data(), bulk.size()), 0);
        synth_params_default(&params);
        rack_init_engine(&rack, SYNTH_MODULAR);
        engine_synth_build(&rack, &params);
    }
    ~App303() { engine_synth_shutdown(); }
    std::vector<double> run(double seconds) {
        const int frames = static_cast<int>(seconds * engine_synth_sample_rate());
        std::vector<int16_t> buf(static_cast<size_t>(frames) * 2);
        for (int done = 0; done < frames;) {
            const int n = std::min(frames - done, 173);
            engine_synth_render(&buf[static_cast<size_t>(done) * 2], n);
            done += n;
        }
        std::vector<double> l(static_cast<size_t>(frames));
        for (int i = 0; i < frames; i++) l[static_cast<size_t>(i)] = buf[static_cast<size_t>(i) * 2];
        return l;
    }
};
double rms_of(const std::vector<double> &x, size_t from, size_t to) {
    double s = 0;
    for (size_t i = from; i < to; i++) s += x[i] * x[i];
    return std::sqrt(s / static_cast<double>(to - from));
}
// how much of the signal is high frequency: the rms of the first difference over the rms
double brightness(const std::vector<double> &x, size_t from, size_t to) {
    std::vector<double> d(to - from - 1);
    for (size_t i = 0; i + 1 < to - from; i++) d[i] = x[from + i + 1] - x[from + i];
    return rms_of(d, 0, d.size()) / (rms_of(x, from, to) + 1e-9);
}
}  // namespace

TEST(a_new_modular_sound_is_a_simple_303) {
    rack_t r;
    rack_init_engine(&r, SYNTH_MODULAR);
    CHECK_EQ(r.cfg.type, SYNTH_MODULAR);
    CHECK_EQ(r.cfg.voices, 1);                                        // mono, with glide and legato: a slide
    CHECK_EQ(r.cfg.legato, 1);
    CHECK(r.cfg.glide > 0);
    int oscs = 0, filters = 0, gains = 0, envs = 0, others = 0;
    for (int i = 0; i < r.count; i++) {
        switch (r.slot[i].type) {
            case MOD_OSC: oscs++; break;
            case MOD_FILTER: filters++; break;
            case MOD_GAIN: gains++; break;
            case MOD_ENV: envs++; break;
            default: others++; break;
        }
    }
    CHECK(oscs == 1 && filters == 1 && gains == 1 && envs == 1 && others == 0);   // simple: an oscillator, a filter, an amp
    const int fl = [&] { for (int i = 0; i < r.count; i++) if (r.slot[i].type == MOD_FILTER) return i; return -1; }();
    CHECK(fl >= 0);
    CHECK_EQ(static_cast<int>(r.slot[fl].v[MP_FL_TYPE]), 7);          // the ladder
    CHECK(r.slot[fl].v[MP_FL_RES] > 3 && r.slot[fl].v[MP_FL_ENVAMT] > 2);   // resonant, opened by its envelope
    CHECK(r.slot[fl].v[MP_FL_S] == 0);                                // each note: open, then closing
}

TEST(the_303_plays_a_note_that_starts_bright_and_closes) {
    App303 a;
    engine_synth_note_on(36);                                         // C2
    const std::vector<double> y = a.run(0.8);
    const double sr = engine_synth_sample_rate();
    CHECK(rms_of(y, static_cast<size_t>(0.02 * sr), static_cast<size_t>(0.1 * sr)) > 200);   // it sounds
    const double early = brightness(y, static_cast<size_t>(0.01 * sr), static_cast<size_t>(0.06 * sr));
    const double late = brightness(y, static_cast<size_t>(0.5 * sr), static_cast<size_t>(0.8 * sr));
    std::printf("    303: brightness early %.3f, late %.3f\n", early, late);
    CHECK(early > late * 1.3);                                        // the filter's envelope closes: the squelch
}

TEST(a_sample_for_the_rack_is_a_sampler_a_filter_and_an_amp) {
    rack_t r;
    rack_init_sample(&r, 4);
    CHECK_EQ(r.count, 4);
    CHECK_EQ(r.slot[0].type, MOD_SAMPLER);
    CHECK_EQ(r.slot[1].type, MOD_FILTER);
    CHECK_EQ(r.slot[2].type, MOD_GAIN);                               // the amp: a Gain whose level the envelope drives
    CHECK_EQ(r.slot[3].type, MOD_ENV);
    CHECK_EQ(static_cast<int>(r.slot[0].v[MP_SM_FILE]), 5);           // the catalog index + 1
    CHECK(rack_audio_cable(&r, 0, 1, 0) >= 0 && rack_audio_cable(&r, 1, 2, 0) >= 0 && rack_audio_cable(&r, 2, RACK_OUT, 0) >= 0);
}

// The sequencer click (the user, 2026-12-26; recorded on the board): a note off and the next note on at the same step. The mono voice restarts,
// and it must not restart the oscillator and the envelope from zero while it still sounds: that is a step in the output.
TEST(a_retrigger_while_the_voice_still_sounds_does_not_step_the_output) {
    struct Case { int first, second; const char *what; };
    const Case cases[] = {{36, 36, "the same note again"}, {36, 43, "a fifth up"}, {43, 36, "a fifth down"}};
    for (const Case &c : cases) {
        App303 a;
        a.rack.cfg.legato = 0;                                         // (the retrigger path; with legato the next note is tied only while the key is held)
        engine_synth_build(&a.rack, &a.params);
        engine_synth_note_on(c.first);
        std::vector<double> y = a.run(0.25);
        const size_t at = y.size();
        engine_synth_note_off(c.first);                                // the sequencer: off and on in the same instant
        engine_synth_note_on(c.second);
        const std::vector<double> z = a.run(0.05);
        y.insert(y.end(), z.begin(), z.end());
        const double sr = engine_synth_sample_rate();
        double held = 0, after = 0;
        for (size_t i = at - static_cast<size_t>(0.1 * sr); i < at; i++) held = std::max(held, std::fabs(y[i] - y[i - 1]));
        for (size_t i = at; i < at + static_cast<size_t>(0.01 * sr); i++) after = std::max(after, std::fabs(y[i] - y[i - 1]));
        double level = 0;
        for (size_t i = at - static_cast<size_t>(0.1 * sr); i < at; i++) level = std::max(level, std::fabs(y[i]));
        std::printf("    %s: largest step held %.0f, in the 10 ms after %.0f (the sound's peak %.0f)\n", c.what, held, after, level);
        CHECK(level > 500);
        CHECK(after < 1.5 * held + 40.0);
    }
}
