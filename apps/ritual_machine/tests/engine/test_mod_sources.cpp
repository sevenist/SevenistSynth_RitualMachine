// The note follower (MOD_NOTEFOL) and the random modulator (MOD_RANDOM) in the rack: each aimed at an oscillator's level, heard through the
// engine. Their engine modules are tested alone in framework/tests/test_sources.cpp.
#include <cmath>
#include <vector>
#include "rig.h"
#include "platform/engine/engine_synth.h"
extern "C" {
#include "core/rack.h"
#include "core/synth_params.h"
}

using namespace tst;

namespace {

struct ModApp {
    std::vector<uint8_t> fast = std::vector<uint8_t>(6u << 20), bulk = std::vector<uint8_t>(6u << 20);
    rack_t rack;
    synth_params_t params;
    int mod = -1;
    // an oscillator (a saw, level 0.5) and one modulator of `type` aimed at its level, Dpth 80 % of the range
    explicit ModApp(module_type_t type) {
        CHECK_EQ(engine_synth_init(fast.data(), fast.size(), bulk.data(), bulk.size()), 0);
        synth_params_default(&params);
        params.amp_env.attack_ms = 2; params.amp_env.release_ms = 30;
        rack_clear(&rack);
        rack_insert(&rack, 0, MOD_OSC);
        rack_cables_from_rows(&rack);
        rack.slot[0].v[MP_OC_WAVE] = 3;
        rack.slot[0].v[MP_OC_LEVEL] = 0.5f;
        rack.cfg.voices = 4;
        CHECK(rack_insert(&rack, 1, type));
        mod = 1;
        rack.slot[mod].tgt_id = rack.slot[0].id;
        rack.slot[mod].tgt_param = 1;                                           // the oscillator's level
        rack.slot[mod].v[rack_depth_index(type)] = 80.0f;
    }
    ~ModApp() { engine_synth_shutdown(); }
    void build() { engine_synth_build(&rack, &params); }
    // the rms of the next `seconds`
    double rms(double seconds) {
        const int sr = engine_synth_sample_rate();
        int16_t buf[2 * 64];
        double sum = 0;
        long n = 0;
        for (long end = static_cast<long>(seconds * sr); n < end; n += 64) {
            engine_synth_render(buf, 64);
            for (int i = 0; i < 64; i++) sum += static_cast<double>(buf[2 * i]) * buf[2 * i];
        }
        return std::sqrt(sum / static_cast<double>(n));
    }
    // a key held for 0.15 s, measured in the middle of it, then released and left to die away
    double note(int key) {
        engine_synth_note_on(key);
        rms(0.05);
        const double r = rms(0.1);
        engine_synth_note_off(key);
        rms(0.4);
        return r;
    }
};

}  // namespace

TEST(note_follower_opens_the_level_on_high_keys_and_closes_it_on_low_ones) {
    ModApp a(MOD_NOTEFOL);
    a.rack.slot[a.mod].v[MP_NF_CTR] = 4; a.rack.slot[a.mod].v[MP_NF_SPAN] = 4;      // C4 is zero; four octaves reach Dpth
    a.build();
    const double lo = a.note(36), mid = a.note(60), hi = a.note(84);
    std::printf("    note follower on the level: C2 rms %.0f, C4 %.0f, C6 %.0f\n", lo, mid, hi);
    CHECK(lo > 50.0);                                                                // level 0.5 - 0.4 x half the span: 0.3
    CHECK(mid > 1.3 * lo);
    CHECK(hi > 1.3 * mid);                                                           // 0.5 + 0.4 x half the span
}

TEST(note_follower_with_a_negative_depth_does_the_opposite) {
    ModApp a(MOD_NOTEFOL);
    a.rack.slot[a.mod].v[MP_NF_CTR] = 4; a.rack.slot[a.mod].v[MP_NF_SPAN] = 4;
    a.rack.slot[a.mod].v[MP_NF_DEPTH] = -80.0f;
    a.build();
    const double lo = a.note(36), hi = a.note(84);
    std::printf("    note follower, Dpth -80: C2 rms %.0f, C6 %.0f\n", lo, hi);
    CHECK(hi > 50.0);
    CHECK(lo > 1.5 * hi);
}

TEST(note_follower_span_sets_how_fast_it_goes_and_the_centre_where_it_is_zero) {
    {
        ModApp a(MOD_NOTEFOL);
        a.rack.slot[a.mod].v[MP_NF_CTR] = 5; a.rack.slot[a.mod].v[MP_NF_SPAN] = 4;      // C5 (72) is zero
        a.build();
        const double c5 = a.note(72), c4 = a.note(60);
        std::printf("    centre C5: C5 rms %.0f, C4 %.0f\n", c5, c4);
        CHECK(c4 < 0.8 * c5);                                                        // the level is 0.5 at C5, lower under it
    }
    double w = 0, s = 0;
    {
        ModApp wide(MOD_NOTEFOL);                                                    // (one engine at a time)
        wide.rack.slot[wide.mod].v[MP_NF_CTR] = 4; wide.rack.slot[wide.mod].v[MP_NF_SPAN] = 4;   // C5 a quarter of the way: level 0.5 + 0.2
        wide.build();
        w = wide.note(72);
    }
    {
        ModApp steep(MOD_NOTEFOL);
        steep.rack.slot[steep.mod].v[MP_NF_CTR] = 4; steep.rack.slot[steep.mod].v[MP_NF_SPAN] = 1;   // C5 all the way: level 0.5 + 0.8
        steep.build();
        s = steep.note(72);
    }
    std::printf("    C5 with a span of 4 octaves: rms %.0f, of 1 octave: %.0f\n", w, s);
    CHECK(s > 1.3 * w);
}

TEST(random_note_gives_each_key_its_own_level) {
    ModApp a(MOD_RANDOM);
    a.rack.slot[a.mod].v[MP_RN_MODE] = RNDM_NOTE;
    a.build();
    double lo = 1e9, hi = 0;
    for (int k = 0; k < 8; k++) {
        const double r = a.note(60);
        lo = std::fmin(lo, r); hi = std::fmax(hi, r);
    }
    std::printf("    random per note: eight times C4 between rms %.0f and %.0f\n", lo, hi);
    CHECK(lo > 0.0);
    CHECK(hi > 1.5 * lo);
}

TEST(random_step_moves_the_level_while_a_key_is_held) {
    ModApp a(MOD_RANDOM);
    a.rack.slot[a.mod].v[MP_RN_MODE] = RNDM_STEP;
    a.rack.slot[a.mod].v[MP_RN_RATE] = 5.0f;
    a.build();
    engine_synth_note_on(60);
    a.rms(0.05);
    double lo = 1e9, hi = 0;
    for (int k = 0; k < 20; k++) {                                                   // 20 windows of 0.1 s: a new value every other window
        const double r = a.rms(0.1);
        lo = std::fmin(lo, r); hi = std::fmax(hi, r);
    }
    engine_synth_note_off(60);
    std::printf("    random step at 5 Hz on the level: windows between rms %.0f and %.0f\n", lo, hi);
    CHECK(hi > 1.5 * lo);
}
