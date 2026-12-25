// The note stage (engine/core/note_fx.h): the scale snap, the chords, the harmonizer, the echoes and the arpeggiator, on a clock the test drives.
#include <algorithm>
#include <vector>
#include "test.h"
#include "engine/core/note_fx.h"

using namespace sc;

namespace {

struct Ev { double beat; int note, vel; bool on, sink; };

// A stage on a clock of its own: `run` = the machine clock runs, else the stage's own clock is used.
struct Bench {
    NoteFx fx;
    NoteFxSetup s;
    Transport tr;
    std::vector<Ev> ev;
    double beat = 0;                                    // where the clock is, in beats
    explicit Bench(int bpm = 120, bool run = true) {
        tr.running = run;
        tr.mbpm = 1000 * bpm;
        tr.inc_q32 = (static_cast<uint64_t>(bpm) << 32) / (60ull * static_cast<uint64_t>(kSampleRate));
        tr.beat_q32 = 0;
        fx.clear();
    }
    void apply() { fx.setup(s); }
    void block() {
        NfxEvent out[64];
        const double at = static_cast<double>(tr.beat_q32) / 4294967296.0;
        const int n = fx.advance(tr, kBlock, out, 64);
        for (int i = 0; i < n; i++) ev.push_back({at, out[i].note, out[i].vel, out[i].on != 0, out[i].sink != 0});
        if (tr.running) tr.beat_q32 += tr.inc_q32 * kBlock;
        beat = at;
    }
    void run_beats(double beats) {
        const double until = beat + beats;
        while (beat < until) block();
    }
    std::vector<int> ons() const { std::vector<int> v; for (const auto &e : ev) if (e.on) v.push_back(e.note); return v; }
    std::vector<int> offs() const { std::vector<int> v; for (const auto &e : ev) if (!e.on) v.push_back(e.note); return v; }
    std::vector<int> sounding() const {                 // what is on after all the events
        std::vector<int> v;
        for (const auto &e : ev) {
            auto it = std::find(v.begin(), v.end(), e.note);
            if (e.on && it == v.end()) v.push_back(e.note);
            if (!e.on && it != v.end()) v.erase(it);
        }
        return v;
    }
};

const uint16_t kMajorMask = 0xAB5;

}  // namespace

TEST(note_fx_off_passes_notes_through_and_releases_them) {
    Bench b;
    b.apply();
    CHECK(!b.fx.active());
    b.s.snap = NFX_SNAP_NEAREST; b.apply();
    CHECK(b.fx.active());
    b.fx.note_on(60, 100); b.block();
    b.fx.note_off(60); b.block();
    CHECK_EQ(b.ev.size(), 2u);
    CHECK(b.ev[0].on && b.ev[0].note == 60 && b.ev[0].vel == 100);
    CHECK(!b.ev[1].on && b.ev[1].note == 60);
}

TEST(note_fx_snap_moves_notes_into_the_key) {
    // C major: C# is between C and D: nearest ties go down, Up goes to D, Down to C
    CHECK_EQ(NoteFx::snap_note(61, 0, kMajorMask, NFX_SNAP_NEAREST), 60);
    CHECK_EQ(NoteFx::snap_note(61, 0, kMajorMask, NFX_SNAP_UP), 62);
    CHECK_EQ(NoteFx::snap_note(61, 0, kMajorMask, NFX_SNAP_DOWN), 60);
    CHECK_EQ(NoteFx::snap_note(60, 0, kMajorMask, NFX_SNAP_NEAREST), 60);          // already in key
    CHECK_EQ(NoteFx::snap_note(66, 0, kMajorMask, NFX_SNAP_NEAREST), 65);          // F# -> F (tie down)
    CHECK_EQ(NoteFx::snap_note(61, 0, kMajorMask, NFX_SNAP_OFF), 61);
    // a root other than C: D major has C# and F#, no C or F
    CHECK_EQ(NoteFx::snap_note(60, 2, kMajorMask, NFX_SNAP_NEAREST), 59);          // C -> B
    CHECK_EQ(NoteFx::snap_note(65, 2, kMajorMask, NFX_SNAP_UP), 66);
    // a pentatonic: C D E G A
    CHECK_EQ(NoteFx::snap_note(65, 0, 0x295, NFX_SNAP_NEAREST), 64);               // F -> E
    CHECK_EQ(NoteFx::snap_note(71, 0, 0x295, NFX_SNAP_UP), 72);                    // B -> C
    // the ends of the range
    CHECK_EQ(NoteFx::snap_note(0, 1, kMajorMask, NFX_SNAP_DOWN), 0);               // nothing below: stays
    CHECK(NoteFx::snap_note(127, 0, 0x295, NFX_SNAP_UP) <= 127);
    Bench b;
    b.s.snap = NFX_SNAP_NEAREST; b.s.scale = kMajorMask; b.apply();
    b.fx.note_on(61, 90); b.block(); b.fx.note_off(61); b.block();
    CHECK_EQ(b.ev.size(), 2u);
    CHECK_EQ(b.ev[0].note, 60);
    CHECK_EQ(b.ev[1].note, 60);                                                    // the key let go releases the note it started
}

TEST(note_fx_key_steps_count_scale_notes) {
    CHECK_EQ(NoteFx::key_step(60, 2, 0, kMajorMask), 64);                          // C + 2 steps = E
    CHECK_EQ(NoteFx::key_step(62, 2, 0, kMajorMask), 65);                          // D + 2 = F (a minor third)
    CHECK_EQ(NoteFx::key_step(60, 4, 0, kMajorMask), 67);
    CHECK_EQ(NoteFx::key_step(60, -1, 0, kMajorMask), 59);
    CHECK_EQ(NoteFx::key_step(60, 7, 0, kMajorMask), 72);                          // an octave
    CHECK_EQ(NoteFx::key_step(60, 2, 0, 0xFFF), 64);                               // no key: C major
    CHECK_EQ(NoteFx::key_step(69, 2, 9, 0x5AD), 72);                               // A minor: A + 2 = C
}

TEST(note_fx_chords_match_the_step_entry_and_follow_the_key) {
    uint8_t c[kNfxOut];
    CHECK_EQ(NoteFx::chord_notes(60, 0, 0, 0, 0xFFF, c), 3);                       // Maj
    CHECK(c[0] == 60 && c[1] == 64 && c[2] == 67);
    CHECK_EQ(NoteFx::chord_notes(60, 11, 0, 0, 0xFFF, c), 4);                      // Min7
    CHECK(c[0] == 60 && c[1] == 63 && c[2] == 67 && c[3] == 70);
    CHECK_EQ(NoteFx::chord_notes(60, 0, 1, 0, 0xFFF, c), 3);                       // first inversion: E G C
    CHECK(c[0] == 64 && c[1] == 67 && c[2] == 72);
    CHECK_EQ(NoteFx::chord_notes(60, 6, 0, 0, 0xFFF, c), 2);                       // 5: the fifth only
    CHECK(c[0] == 60 && c[1] == 67 && c[2] == 0);
    // the diatonic triad and seventh: on D in C major, D F A (C)
    CHECK_EQ(NoteFx::chord_notes(62, kNfxChordDiatonic, 0, 0, kMajorMask, c), 3);
    CHECK(c[0] == 62 && c[1] == 65 && c[2] == 69);
    CHECK_EQ(NoteFx::chord_notes(62, kNfxChordDiatonic + 1, 0, 0, kMajorMask, c), 4);
    CHECK(c[0] == 62 && c[1] == 65 && c[2] == 69 && c[3] == 72);
    CHECK_EQ(NoteFx::chord_notes(67, kNfxChordDiatonic, 0, 0, kMajorMask, c), 3);  // G: G B D
    CHECK(c[1] == 71 && c[2] == 74);
    // high notes come back down into the range
    NoteFx::chord_notes(125, 0, 0, 0, 0xFFF, c);
    CHECK(c[2] <= 127);
}

TEST(note_fx_chord_mode_plays_a_chord_and_releases_it) {
    Bench b;
    b.s.mode = NFX_CHORD; b.s.chord = 1; b.apply();                                // Min
    b.fx.note_on(60, 100); b.block();
    auto on = b.ons();
    std::sort(on.begin(), on.end());
    CHECK(on == (std::vector<int>{60, 63, 67}));
    b.ev.clear();
    b.fx.note_off(60); b.block();
    auto off = b.offs();
    std::sort(off.begin(), off.end());
    CHECK(off == (std::vector<int>{60, 63, 67}));
    CHECK(b.sounding().empty());
}

TEST(note_fx_two_chords_sharing_a_note_keep_it_until_both_are_let_go) {
    Bench b;
    b.s.mode = NFX_CHORD; b.s.chord = 0; b.apply();                                // Maj: C E G and E G# B share E
    b.fx.note_on(60, 100); b.fx.note_on(64, 100); b.block();
    b.ev.clear();
    b.fx.note_off(60); b.block();
    auto o1 = b.offs();
    CHECK(std::find(o1.begin(), o1.end(), 64) == o1.end());                        // E is the second chord's too
    CHECK(std::find(o1.begin(), o1.end(), 67) != o1.end());
    b.ev.clear();
    b.fx.note_off(64); b.block();
    auto o2 = b.offs();
    CHECK(std::find(o2.begin(), o2.end(), 64) != o2.end());
}

TEST(note_fx_harmonizer_adds_notes_in_semitones_or_in_key) {
    Bench b;
    b.s.mode = NFX_HARM; b.s.h1 = 4; b.s.h2 = 7; b.apply();
    b.fx.note_on(60, 100); b.block();
    auto on = b.ons(); std::sort(on.begin(), on.end());
    CHECK(on == (std::vector<int>{60, 64, 67}));
    Bench k;                                                                       // in key: +2 steps (a third) and +4 (a fifth), on D in C major
    k.s.mode = NFX_HARM; k.s.h1 = 2; k.s.h2 = 4; k.s.h_key = 1; k.s.scale = kMajorMask; k.apply();
    k.fx.note_on(62, 100); k.block();
    on = k.ons(); std::sort(on.begin(), on.end());
    CHECK(on == (std::vector<int>{62, 65, 69}));
    Bench d;                                                                       // an interval of 0 adds nothing; one below sounds below
    d.s.mode = NFX_HARM; d.s.h1 = -12; d.s.h2 = 0; d.apply();
    d.fx.note_on(60, 100); d.block();
    on = d.ons(); std::sort(on.begin(), on.end());
    CHECK(on == (std::vector<int>{48, 60}));
}

TEST(note_fx_delay_repeats_the_note_quieter_on_the_beat_grid) {
    Bench b(120, true);
    b.s.mode = NFX_DELAY; b.s.rate = SEQ_RATE_8; b.s.repeats = 3; b.s.decay = 50; b.s.gate = 50; b.apply();   // an 8th: half a beat
    b.fx.note_on(60, 100); b.block();
    b.fx.note_off(60); b.block();
    b.run_beats(3);
    std::vector<Ev> on;
    for (const auto &e : b.ev) if (e.on) on.push_back(e);
    CHECK_EQ(on.size(), 4u);                                                       // the note and three echoes
    if (on.size() == 4) {
        CHECK(on[0].vel == 100 && on[1].vel == 50 && on[2].vel == 25 && on[3].vel == 12);
        CHECK_NEAR(on[1].beat - on[0].beat, 0.5, 0.05);
        CHECK_NEAR(on[2].beat - on[1].beat, 0.5, 0.05);
        CHECK(!on[0].sink && on[1].sink);                                          // the echoes are the machine's own
    }
    CHECK(b.sounding().empty());                                                   // each echo is let go
}

TEST(note_fx_the_slow_rates_are_half_and_quarter_notes_and_their_triplets) {
    CHECK_EQ(seq_rate_units(SEQ_RATE_2), 6);                                       // a step every two beats: 6 steps in 12 beats
    CHECK_EQ(seq_rate_units(SEQ_RATE_4T), 18);
    CHECK_EQ(seq_steps_per_beat(SEQ_RATE_16), 4);
    for (const int rate : {static_cast<int>(SEQ_RATE_2), static_cast<int>(SEQ_RATE_2T), static_cast<int>(SEQ_RATE_4), static_cast<int>(SEQ_RATE_4T)}) {
        Bench b(120, true);
        b.s.mode = NFX_DELAY; b.s.rate = static_cast<uint8_t>(rate); b.s.repeats = 3; b.s.decay = 50; b.s.gate = 50; b.apply();
        b.fx.note_on(60, 100); b.block();
        b.fx.note_off(60); b.block();
        b.run_beats(12);
        std::vector<Ev> on;
        for (const auto &e : b.ev) if (e.on) on.push_back(e);
        CHECK_EQ(on.size(), 4u);
        const double beats = 12.0 / seq_rate_units(rate);                          // the step in beats: 2, 1.33, 1, 0.67
        if (on.size() == 4) {
            CHECK_NEAR(on[1].beat - on[0].beat, beats, 0.05);
            CHECK_NEAR(on[3].beat - on[2].beat, beats, 0.05);
        }
    }
    CHECK_EQ(seq_slot_time(0, 3, 2, 0), seq_slot_time_units(0, 3, 24, 0));         // the old call is the same at a whole number of steps a beat
    CHECK_EQ(seq_slot_time_units(0, 6, 6, 0), 12ull << 32);                        // six half notes: twelve beats
}

TEST(note_fx_echoes_do_not_cut_a_key_that_is_still_down) {
    Bench b(120, true);
    b.s.mode = NFX_DELAY; b.s.rate = SEQ_RATE_8; b.s.repeats = 3; b.s.decay = 50; b.s.gate = 50; b.apply();
    b.fx.note_on(60, 100); b.block();
    b.run_beats(3);                                                                // every echo has come and gone, the key is held
    CHECK(b.sounding() == (std::vector<int>{60}));                                 // the note still sounds
    b.fx.note_off(60); b.block();
    CHECK(b.sounding().empty());                                                   // and ends with the key
}

TEST(note_fx_arp_up_down_and_updown_orders) {
    const std::vector<int> held = {64, 60, 67};                                    // played E C G
    auto run = [&](int pattern, int octaves, int count) {
        Bench b(120, true);
        b.s.mode = NFX_ARP; b.s.pattern = static_cast<uint8_t>(pattern); b.s.octaves = static_cast<uint8_t>(octaves); b.s.rate = SEQ_RATE_16; b.apply();
        for (int n : held) b.fx.note_on(n, 100);
        b.run_beats(4);
        auto v = b.ons();
        v.resize(std::min<size_t>(v.size(), static_cast<size_t>(count)));
        return v;
    };
    CHECK(run(NFX_UP, 1, 7) == (std::vector<int>{60, 64, 67, 60, 64, 67, 60}));
    CHECK(run(NFX_DOWN, 1, 7) == (std::vector<int>{67, 64, 60, 67, 64, 60, 67}));
    CHECK(run(NFX_UPDOWN, 1, 8) == (std::vector<int>{60, 64, 67, 64, 60, 64, 67, 64}));    // the ends are not played twice
    CHECK(run(NFX_PLAYED, 1, 6) == (std::vector<int>{64, 60, 67, 64, 60, 67}));
    CHECK(run(NFX_UP, 2, 7) == (std::vector<int>{60, 64, 67, 72, 76, 79, 60}));
    CHECK(run(NFX_UPDOWN, 2, 12) == (std::vector<int>{60, 64, 67, 72, 76, 79, 76, 72, 67, 64, 60, 64}));
    const auto chords = run(NFX_CHORDS, 2, 6);                                     // all held notes together, the octaves taking turns
    CHECK(chords == (std::vector<int>{60, 64, 67, 72, 76, 79}));
}

TEST(note_fx_arp_random_stays_in_the_notes_and_does_not_repeat_at_once) {
    Bench b(120, true);
    b.s.mode = NFX_ARP; b.s.pattern = NFX_RANDOM; b.s.octaves = 2; b.apply();
    b.fx.note_on(60, 100); b.fx.note_on(64, 100); b.fx.note_on(67, 100);
    b.run_beats(8);
    const auto v = b.ons();
    CHECK(v.size() >= 30);
    bool in = true, repeat = false;
    for (size_t i = 0; i < v.size(); i++) {
        const int n = v[i];
        if (n != 60 && n != 64 && n != 67 && n != 72 && n != 76 && n != 79) in = false;
        if (i && v[i] == v[i - 1]) repeat = true;
    }
    CHECK(in);
    CHECK(!repeat);
    std::vector<int> distinct = v;
    std::sort(distinct.begin(), distinct.end());
    distinct.erase(std::unique(distinct.begin(), distinct.end()), distinct.end());
    CHECK(distinct.size() >= 5);
}

TEST(note_fx_arp_keeps_the_grid_the_gate_and_the_swing) {
    Bench b(120, true);
    b.s.mode = NFX_ARP; b.s.rate = SEQ_RATE_16; b.s.gate = 50; b.s.swing = 50; b.apply();
    b.fx.note_on(60, 100);
    b.run_beats(2);
    std::vector<Ev> on, off;
    for (const auto &e : b.ev) (e.on ? on : off).push_back(e);
    CHECK(on.size() >= 7);
    // the first note at once (step 0), then the grid: a sixteenth is a quarter of a beat, every second step (1, 3 ...) late by half a step
    if (on.size() >= 6) {
        CHECK_NEAR(on[0].beat, 0.0, 0.03);
        CHECK_NEAR(on[1].beat, 0.25 + 0.125, 0.03);
        CHECK_NEAR(on[2].beat, 0.5, 0.03);
        CHECK_NEAR(on[3].beat, 0.75 + 0.125, 0.03);
    }
    (void)off;
}

TEST(note_fx_arp_gate_releases_each_note_before_the_next) {
    Bench b(120, true);
    b.s.mode = NFX_ARP; b.s.rate = SEQ_RATE_16; b.s.gate = 40; b.apply();
    b.fx.note_on(60, 100); b.fx.note_on(64, 100);
    b.run_beats(2);
    int maxn = 0, cur = 0;
    for (const auto &e : b.ev) { cur += e.on ? 1 : -1; maxn = std::max(maxn, cur); }
    CHECK_EQ(maxn, 1);                                                             // one arp note at a time
    for (size_t i = 0; i + 1 < b.ev.size(); i++) {
        if (b.ev[i].on && !b.ev[i + 1].on) CHECK_NEAR(b.ev[i + 1].beat - b.ev[i].beat, 0.25 * 0.4, 0.04);
    }
    b.s.gate = 100; b.apply();                                                     // a full gate: the off comes with the next on, never after it
    b.ev.clear();
    b.run_beats(1);
    cur = 0; maxn = 0;
    for (const auto &e : b.ev) { cur += e.on ? 1 : -1; maxn = std::max(maxn, cur); }
    CHECK(maxn <= 1);
}

TEST(note_fx_arp_stops_when_the_keys_go_and_latch_keeps_it_going) {
    Bench b(120, true);
    b.s.mode = NFX_ARP; b.apply();
    b.fx.note_on(60, 100); b.fx.note_on(64, 100);
    b.run_beats(1);
    b.fx.note_off(60); b.fx.note_off(64);
    b.run_beats(1);
    CHECK(b.sounding().empty());
    const size_t n = b.ev.size();
    b.run_beats(1);
    CHECK_EQ(b.ev.size(), n);                                                      // silent

    Bench l(120, true);
    l.s.mode = NFX_ARP; l.s.latch = 1; l.apply();
    l.fx.note_on(60, 100); l.fx.note_on(64, 100);
    l.run_beats(1);
    l.fx.note_off(60); l.fx.note_off(64);                                          // the keys are let go: the arp goes on
    const size_t before = l.ev.size();
    l.run_beats(1);
    CHECK(l.ev.size() > before + 3);
    l.ev.clear();
    l.fx.note_on(67, 100);                                                         // a new chord replaces the latched one
    l.run_beats(1);
    auto v = l.ons();
    CHECK(!v.empty());
    for (int n2 : v) CHECK_EQ(n2, 67);
    l.s.latch = 0; l.apply();                                                      // latch off with no key down: it stops
    l.fx.note_off(67);
    l.run_beats(1);
    l.ev.clear();
    l.run_beats(1);
    CHECK(l.ev.empty());
}

TEST(note_fx_arp_runs_on_its_own_clock_when_the_transport_is_stopped) {
    Bench b(120, false);
    b.s.mode = NFX_ARP; b.apply();
    b.fx.note_on(60, 100); b.fx.note_on(67, 100);
    for (int i = 0; i < 50; i++) b.block();                                        // the stage's own clock: the beat the transport does not move
    // (the bench counts the stage's beat by the transport, which stands still; time is in blocks)
    const double secs = 50.0 * kBlock / kSampleRate;
    const int expected = static_cast<int>(secs * 120 / 60 * 4);                    // sixteenths
    CHECK(static_cast<int>(b.ons().size()) >= expected - 1);
    CHECK(static_cast<int>(b.ons().size()) <= expected + 2);
}

TEST(note_fx_clock_start_and_stop_do_not_hang_the_arp_note) {
    Bench b(120, false);
    b.s.mode = NFX_ARP; b.s.gate = 100; b.apply();
    b.fx.note_on(60, 100);
    for (int i = 0; i < 20; i++) b.block();
    b.tr.running = true; b.tr.beat_q32 = 0;                                        // the transport starts
    for (int i = 0; i < 20; i++) b.block();
    b.tr.running = false;
    for (int i = 0; i < 20; i++) b.block();
    b.fx.note_off(60);
    for (int i = 0; i < 4; i++) b.block();
    CHECK(b.sounding().empty());
}

TEST(note_fx_changing_the_mode_lets_go_of_what_sounds) {
    Bench b;
    b.s.mode = NFX_CHORD; b.apply();
    b.fx.note_on(60, 100); b.block();
    CHECK_EQ(b.sounding().size(), 3u);
    b.s.mode = NFX_OFF; b.s.snap = NFX_SNAP_NEAREST; b.apply(); b.block();
    CHECK(b.sounding().empty());
    b.s.mode = NFX_ARP; b.apply();
    b.fx.note_on(60, 100); b.run_beats(1);
    b.s.mode = NFX_HARM; b.apply(); b.run_beats(1);
    CHECK(b.sounding().empty());
    b.s.mode = NFX_OFF; b.s.snap = NFX_SNAP_OFF; b.apply();
    CHECK(!b.fx.active());
    b.ev.clear();
    for (int i = 0; i < 5; i++) b.block();
    CHECK(b.ev.empty());                                                           // switched off: nothing comes any more
}

TEST(note_fx_a_note_it_does_not_know_is_still_released) {
    Bench b;
    b.s.mode = NFX_CHORD; b.apply();
    b.fx.note_off(72); b.block();                                                  // started before the mode was on
    CHECK_EQ(b.ev.size(), 1u);
    CHECK(!b.ev[0].on && b.ev[0].note == 72);
}

TEST(note_fx_many_keys_do_not_overflow_the_stage) {
    Bench b;
    b.s.mode = NFX_ARP; b.s.pattern = NFX_CHORDS; b.s.octaves = 4; b.apply();
    for (int n = 40; n < 70; n++) b.fx.note_on(n, 100);                            // more than kNfxHeld keys
    b.run_beats(2);
    CHECK(!b.ev.empty());
    for (int n = 40; n < 70; n++) b.fx.note_off(n);
    b.run_beats(1);
    CHECK(b.sounding().empty());
    Bench c;
    c.s.mode = NFX_CHORD; c.apply();
    for (int n = 20; n < 100; n++) c.fx.note_on(n, 100);
    c.block();
    for (int n = 20; n < 100; n++) c.fx.note_off(n);
    c.block(); c.block();
    CHECK(c.sounding().size() <= 32u);                                             // the oldest keys were let go as new ones came; nothing grows
}
