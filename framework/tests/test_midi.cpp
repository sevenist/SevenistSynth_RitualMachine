// MIDI's bytes and the follower of an outside clock (control/midi.h).
#include "control/midi.h"
#include "test.h"
#include <vector>

static std::vector<midi_msg_t> parse(const std::vector<uint8_t> &bytes) {
    midi_parser_t p = {};
    std::vector<midi_msg_t> out;
    midi_msg_t m;
    for (uint8_t b : bytes) if (midi_parse(&p, b, &m)) out.push_back(m);
    return out;
}

TEST(midi_parses_notes_running_status_and_real_time_between) {
    const auto v = parse({0x91, 60, 100, 62, 0xF8, 0, 0x81, 60, 40, 0xB0, 1, 127, 0xE2, 0, 96});
    CHECK_EQ(v.size(), 6u);
    CHECK(v[0].status == MIDI_NOTE_ON && v[0].ch == 1 && v[0].d1 == 60 && v[0].d2 == 100);
    CHECK(v[1].status == MIDI_CLOCK);                                        // inside the second note's bytes
    CHECK(v[2].status == MIDI_NOTE_OFF && v[2].d1 == 62);                    // on at velocity 0: off (running status)
    CHECK(v[3].status == MIDI_NOTE_OFF && v[3].d1 == 60);
    CHECK(v[4].status == MIDI_CC && v[4].d1 == MIDI_CC_WHEEL && v[4].d2 == 127);
    CHECK(v[5].status == MIDI_BEND && v[5].ch == 2 && v[5].d1 == 0 && v[5].d2 == 96);
}

TEST(midi_skips_system_messages_and_stray_bytes) {
    const auto v = parse({5, 6, 0xF0, 1, 2, 3, 0xF7, 4, 5, 0xF2, 1, 2, 0xC3, 9, 10, 0x90, 64, 90});
    CHECK_EQ(v.size(), 3u);
    CHECK(v[0].status == 0xC0 && v[0].d1 == 9);                              // one data byte, and running
    CHECK(v[1].status == 0xC0 && v[1].d1 == 10);
    CHECK(v[2].status == MIDI_NOTE_ON && v[2].d1 == 64);
}

TEST(midi_clock_follower_measures_the_tempo_and_the_place) {
    const uint32_t rate = 48000;
    midi_follow_t f = {};
    uint32_t t = 0xFFFFF000u;                                                // (the sample count wraps)
    midi_follow_start(&f);
    uint64_t beat = 0;
    CHECK(!midi_follow_beat(&f, t, rate, &beat));                            // no tick yet
    for (int i = 0; i < 49; i++, t += 1000) midi_follow_tick(&f, t, rate);   // 1000 samples a tick: 120 BPM
    CHECK_EQ(midi_follow_mbpm(&f, rate), 120000);
    CHECK(midi_follow_beat(&f, t - 1000, rate, &beat));
    CHECK_NEAR(static_cast<double>(beat) / 4294967296.0, 2.0, 0.001);        // the 49th tick: beat 2
    CHECK(midi_follow_beat(&f, t - 500, rate, &beat));
    CHECK_NEAR(static_cast<double>(beat) / 4294967296.0, 2.0 + 0.5 / 24, 0.001);
    for (int i = 0; i < 100; i++, t += 800) midi_follow_tick(&f, t, rate);   // 150 BPM
    CHECK_EQ(midi_follow_mbpm(&f, rate), 150000);
    midi_follow_stop(&f);
    CHECK(!midi_follow_beat(&f, t, rate, &beat));
    t += rate;                                                               // a pause: measured anew
    midi_follow_tick(&f, t, rate);
    CHECK_EQ(midi_follow_mbpm(&f, rate), 0);
}
