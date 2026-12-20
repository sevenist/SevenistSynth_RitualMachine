// The Classic type through the bridge (ADR-069): the slide on a one-voice sound and on a sound with several voices.
#include <cmath>
#include <cstdio>
#include <vector>
#include "rig.h"
#include "platform/engine/engine_synth.h"
extern "C" {
#include "core/seq.h"
#include "core/rack.h"
#include "core/synth_params.h"
}

using namespace tst;

namespace {
std::vector<uint8_t> g_out;
void out_write(const uint8_t *b, int n) { if (b[0] < 0xF8) g_out.insert(g_out.end(), b, b + n); }   // (the clock left out)

struct ClassicApp {
    std::vector<uint8_t> fast = std::vector<uint8_t>(6u << 20), bulk = std::vector<uint8_t>(6u << 20);
    rack_t rack;
    synth_params_t params;
    seq_t q;
    std::vector<double> x;                                // the left channel, all of it
    explicit ClassicApp(int voices) {
        CHECK_EQ(engine_synth_init(fast.data(), fast.size(), bulk.data(), bulk.size()), 0);
        g_out.clear();
        engine_synth_midi_port(out_write);
        synth_params_default(&params);
        rack_clear(&rack);
        rack.cfg.voices = static_cast<uint8_t>(voices);
        rack_insert(&rack, 0, MOD_OSC);
        rack_cables_from_rows(&rack);
        rack.slot[0].v[MP_OC_WAVE] = 3;                                   // SawUp: one rising crossing a period
        engine_synth_build(&rack, &params);
        seq_init(&q);
        CHECK(seq_mode_set(&q, SEQ_MODE_CLASSIC));
        for (int k = 0; k < SEQ_MAX_STEPS; k++) seq_step_clear(&q.step[k]);
        q.bpm = 60;                                                       // a step (1/16): 0.25 s = 12000 frames
        q.step[0].note[0] = 45; q.step[0].flags = SEQ_SLIDE;              // 110 Hz, 436 frames a period
        q.step[1].note[0] = 57;                                           // 220 Hz, 218 frames
    }
    ~ClassicApp() { engine_synth_midi_port(nullptr); engine_synth_shutdown(); }
    void play(double seconds) {
        seq_set_running(&q, true);
        engine_synth_seq_set(&q);
        engine_synth_set_clock(q.bpm, 1);
        int16_t buf[2 * 64];
        for (int done = 0; done < static_cast<int>(seconds * 48000); done += 64) {
            engine_synth_render(buf, 64);
            for (int i = 0; i < 64; i++) x.push_back(buf[2 * i]);
        }
    }
    // The first whole period (frames between rising zero crossings) that starts at or after `from`.
    int period(int from) const {
        int first = 0;
        for (size_t i = static_cast<size_t>(from) + 1; i < x.size(); i++)
            if (x[i - 1] < 0 && x[i] >= 0) { if (first) return static_cast<int>(i) - first; first = static_cast<int>(i); }
        return 0;
    }
};
}  // namespace

TEST(classic_slide_glides_into_the_next_note_on_one_voice) {
    ClassicApp a(1);
    a.q.step[1].flags = SEQ_SLIDE;                                        // (held on into the rest: its pitch is read there)
    a.play(0.6);
    const int before = a.period(6000), just = a.period(12000 + 96), after = a.period(12000 + 11000);
    std::printf("    periods: %d before the step, %d just after, %d later\n", before, just, after);
    CHECK(std::abs(before - 436) <= 3);
    CHECK(just > 240 && just < 430);                                      // on its way: the sound has no Glide of its own
    CHECK(std::abs(after - 218) <= 8);                                    // nearly there, 0.23 s after the step
    CHECK(rms(std::vector<double>(a.x.begin() + 11000, a.x.begin() + 13000)) > 1000.0);   // no gap at the step
    // on MIDI OUT the two notes overlap: on, on, off
    CHECK(g_out.size() >= 9 && g_out[0] == 0x90 && g_out[1] == 45 && g_out[3] == 0x90 && g_out[4] == 57 && g_out[6] == 0x80 && g_out[7] == 45);
}

TEST(classic_without_a_slide_the_second_note_starts_on_its_pitch_after_a_gap) {
    ClassicApp a(1);
    a.q.step[0].flags = 0;
    a.play(0.6);
    CHECK(rms(std::vector<double>(a.x.begin() + 7000, a.x.begin() + 11500)) < 100.0);     // half a step's gate
    const int just = a.period(12000 + 96);
    CHECK(std::abs(just - 218) <= 3);
}

TEST(classic_slide_on_a_sound_with_voices_only_ties_and_the_same_pitch_is_one_note) {
    ClassicApp a(4);
    a.play(0.6);
    CHECK(rms(std::vector<double>(a.x.begin() + 11000, a.x.begin() + 13000)) > 1000.0);
    CHECK(g_out.size() >= 9 && g_out[3] == 0x90 && g_out[6] == 0x80 && g_out[7] == 45);
    ClassicApp b(1);
    b.q.step[1].note[0] = 45;                                             // the same pitch: a tie
    b.play(0.6);
    int ons = 0;
    for (size_t i = 0; i + 2 < g_out.size(); i += 3) ons += g_out[i] == 0x90;
    CHECK_EQ(ons, 1);
}
