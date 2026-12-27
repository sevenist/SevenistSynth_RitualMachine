// PW / Timbre and Morph run 0 .. 1 on every oscillator: none is silent at an end (rack.c osc_ends maps the ones that were), and the middle of the
// range is what the knob says. Through the production path, C2 / C4 / C6 held 0.3 s.
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include "rig.h"
#include "rack_m.h"
#include "platform/engine/engine_synth.h"
extern "C" {
#include "core/rack.h"
#include "core/synth_config.h"
#include "core/synth_params.h"
}
using namespace tst;

TEST(oscillators_sound_at_both_ends_of_timbre_and_morph) {
    std::vector<uint8_t> fast(6u << 20), bulk(6u << 20);
    CHECK_EQ(engine_synth_init(fast.data(), fast.size(), bulk.data(), bulk.size()), 0);
    const int rate = engine_synth_sample_rate(), n = rate * 3 / 10, rel = rate / 20;
    std::vector<int16_t> b(static_cast<size_t>(n) * 2);
    for (int wav = 0; wav < OC_WAVE_COUNT; wav++) {
        rack_t rack;
        synth_params_t params;
        synth_params_default(&params);
        rack_init(&rack);
        rack_m_dry(rack);
        rack_clear(&rack);
        CHECK(rack_insert(&rack, 0, MOD_OSC));
        rack_cables_from_rows(&rack);
        rack.slot[0].v[MP_OC_WAVE] = static_cast<float>(wav);
        params.amp_env.attack_ms = 2; params.amp_env.decay_ms = 1; params.amp_env.sustain = 1; params.amp_env.release_ms = 5;
        char name[24];
        rack_mparam_format(&rack.slot[0], MP_OC_WAVE, name, sizeof name);
        if (!std::strcmp(name, "Dust") || !std::strcmp(name, "Foley")) continue;      // (a few clicks a second at an end: none may fall in the note)
        // the short, struck ones ring for a part of the note only
        bool brief = false;
        for (const char *p : {"Karp", "Kick", "Modal", "PBass", "PBassS", "BSnare", "PSnare", "PSnrS", "PHat", "PHat2", "Cymbal"}) brief |= !std::strcmp(name, p);
        double low = 0;
        int at = 0, at_note = 0;
        for (int note : {36, 60, 84})
            for (int k = 0; k < 8; k++) {
                static const float ends[8][2] = {{0, 0}, {0, 1}, {1, 0}, {1, 1}, {0, 0.5f}, {1, 0.5f}, {0.5f, 0}, {0.5f, 1}};
                rack.slot[0].v[MP_OC_PW] = ends[k][0];
                rack.slot[0].v[MP_OC_MORPH] = ends[k][1];
                engine_synth_build(&rack, &params);
                engine_synth_note_on(note);
                engine_synth_render(b.data(), n);
                double s = 0, e = 0;
                for (int i = 0; i < n; i++) s += b[static_cast<size_t>(i) * 2];
                s /= n;
                for (int i = 0; i < n; i++) { const double d = b[static_cast<size_t>(i) * 2] - s; e += d * d; }
                const double lev = 20 * std::log10(std::sqrt(e / n) / 32768 + 1e-6);
                if (lev < low) { low = lev; at = k; at_note = note; }
                engine_synth_note_off(note);
                std::vector<int16_t> tail(static_cast<size_t>(rel) * 2);
                engine_synth_render(tail.data(), rel);
            }
        const double least = brief ? -72 : -56;
        if (low < -40) std::printf("    %-7s quietest %.0f dBFS (note %d, end %d)\n", name, low, at_note, at);
        CHECK(low > least);
    }
    engine_synth_shutdown();
}

TEST(oscillator_ends_leave_the_middle_as_it_was) {
    rack_t rack;
    rack_init(&rack);
    rack_slot_t s = rack.slot[0];
    CHECK_EQ(s.type, MOD_OSC);
    for (int wav = 0; wav < OC_WAVE_COUNT; wav++) {
        s.v[MP_OC_WAVE] = static_cast<float>(wav);
        char name[24];
        rack_mparam_format(&s, MP_OC_WAVE, name, sizeof name);
        float t0 = -1, m0 = -1;
        for (int i = 0; i <= 100; i++) {
            const float v = static_cast<float>(i) / 100;
            s.v[MP_OC_PW] = s.v[MP_OC_MORPH] = v;
            const float t = rack_osc_timbre(&s), m = rack_osc_morph(&s);
            CHECK(t > t0 && m > m0 && t <= 1 && m <= 1);                    // the whole knob moves it
            t0 = t; m0 = m;
            if (v > 0.21f && v < 0.79f && std::strcmp(name, "Wind")) { CHECK_EQ(t, v); CHECK_EQ(m, v); }
        }
    }
}
