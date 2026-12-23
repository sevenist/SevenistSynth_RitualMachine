// The play mode (ADR-075): the sound's setting reaches the engine's note stage (engine/core/note_fx.h) through the bridge, and the stage's
// notes reach the voices and MIDI OUT. The stage's own logic is tested in framework/tests/test_note_fx.cpp.
#include <algorithm>
#include <vector>
#include "rig.h"
#include "platform/engine/engine_synth.h"
extern "C" {
#include "core/keyboard.h"
#include "core/rack.h"
#include "core/seq.h"
#include "core/synth_params.h"
}

using namespace tst;

namespace {
struct Out { std::vector<uint8_t> bytes; };
Out g_out;
void out_write(const uint8_t *b, int n) { g_out.bytes.insert(g_out.bytes.end(), b, b + n); }

struct PlayApp {
    std::vector<uint8_t> fast = std::vector<uint8_t>(6u << 20), bulk = std::vector<uint8_t>(6u << 20);
    rack_t rack;
    synth_params_t params;
    long frames = 0;
    PlayApp() {
        CHECK_EQ(engine_synth_init(fast.data(), fast.size(), bulk.data(), bulk.size()), 0);
        g_out.bytes.clear();
        engine_synth_midi_port(out_write);
        synth_params_default(&params);
        rack_clear(&rack);
        rack_insert(&rack, 0, MOD_OSC);
        rack_cables_from_rows(&rack);
        rack.cfg.voices = 4;                                                   // poly: a chord is several voices
        keyboard_set((scl_keys_t){0, 0, 0, 0});
        engine_synth_build(&rack, &params);
    }
    ~PlayApp() { engine_synth_midi_port(nullptr); engine_synth_shutdown(); keyboard_set((scl_keys_t){0, 0, 0, 0}); }
    void set() { engine_synth_set_params(&rack, &params); }
    void run(double seconds) {
        const int sr = engine_synth_sample_rate();
        int16_t buf[2 * 64];
        for (long end = frames + static_cast<long>(seconds * sr); frames < end; frames += 64) engine_synth_render(buf, 64);
    }
    // The notes sent to MIDI OUT, in order: on (true) and off.
    std::vector<std::pair<int, bool>> notes() const {
        std::vector<std::pair<int, bool>> v;
        for (size_t i = 0; i < g_out.bytes.size();) {                          // (the clock and its start / stop are one byte)
            const uint8_t st = g_out.bytes[i];
            const size_t len = st >= 0xF8 ? 1 : 3;
            if (i + len > g_out.bytes.size()) break;
            if (st == MIDI_NOTE_ON || st == MIDI_NOTE_OFF) v.push_back({g_out.bytes[i + 1], st == MIDI_NOTE_ON && g_out.bytes[i + 2] > 0});
            i += len;
        }
        return v;
    }
};
}  // namespace

TEST(play_arp_plays_the_held_keys_in_turn_and_sends_what_it_plays_to_midi) {
    PlayApp a;
    a.rack.cfg.play.mode = PLAY_ARP;
    a.rack.cfg.play.rate = 2;                                                  // 1/16: eight a second at 120 BPM
    a.set();
    engine_synth_set_clock(120, 0);                                            // (the transport stands still: the arp uses its own clock)
    engine_synth_note_on(64);
    engine_synth_note_on(60);
    engine_synth_note_on(67);
    a.run(1.0);
    std::vector<int> on;
    for (const auto &n : a.notes()) if (n.second) on.push_back(n.first);
    std::printf("    1 s of an arp on three keys: %zu note ons\n", on.size());
    CHECK(on.size() >= 7 && on.size() <= 10);
    const int up[3] = {60, 64, 67};
    for (size_t i = 0; i < on.size(); i++) CHECK_EQ(on[i], up[i % 3]);
    engine_synth_note_off(64); engine_synth_note_off(60); engine_synth_note_off(67);
    a.run(0.2);
    const auto all = a.notes();
    int ons = 0, offs = 0;
    for (const auto &n : all) (n.second ? ons : offs)++;
    CHECK_EQ(ons, offs);                                                       // nothing hangs
    const size_t before = all.size();
    a.run(0.5);
    CHECK_EQ(a.notes().size(), before);                                        // and it stopped
}

TEST(play_chord_mode_starts_a_chord_a_key) {
    PlayApp a;
    a.rack.cfg.play.mode = PLAY_CHORD;
    a.rack.cfg.play.chord = 0;                                                 // Maj
    a.set();
    a.run(0.1);
    CHECK_EQ(engine_synth_active_voices(), 0);
    engine_synth_note_on(60);
    a.run(0.2);
    CHECK_EQ(engine_synth_active_voices(), 3);
    engine_synth_note_off(60);
    a.run(0.1);
    a.rack.cfg.play.mode = PLAY_OFF;                                           // switched off: one key, one voice again
    a.set();
    a.run(4.5);                                                                // (the first chord's tails are over)
    engine_synth_note_on(60);
    a.run(0.2);
    CHECK_EQ(engine_synth_active_voices(), 1);
}

TEST(play_harmonizer_in_key_and_snap_use_the_keyboards_scale) {
    PlayApp a;
    keyboard_set((scl_keys_t){1, 0, 1, 0});                                    // C major
    a.rack.cfg.play.mode = PLAY_HARM;
    a.rack.cfg.play.unit = 1; a.rack.cfg.play.add1 = 2; a.rack.cfg.play.add2 = 4;     // a third and a fifth, in key
    a.set();
    engine_synth_note_on(62);                                                  // D: D F A
    a.run(0.2);
    CHECK_EQ(engine_synth_active_voices(), 3);
    engine_synth_note_off(62);

    PlayApp b;                                                                 // snap: C# into C major goes to C; the arp tells which note it played
    keyboard_set((scl_keys_t){1, 0, 1, 0});
    b.rack.cfg.play.mode = PLAY_ARP;
    b.rack.cfg.play.snap = 1;
    b.set();
    engine_synth_note_on(61);
    b.run(0.3);
    const auto n = b.notes();
    CHECK(!n.empty());
    for (const auto &x : n) CHECK_EQ(x.first, 60);
}

TEST(play_delay_sends_echoes_and_the_mode_off_lets_go) {
    PlayApp a;
    a.rack.cfg.play.mode = PLAY_DELAY;
    a.rack.cfg.play.rate = 0;                                                  // 1/8: a quarter of a second at 120 BPM
    a.rack.cfg.play.echoes = 3;
    a.set();
    engine_synth_set_clock(120, 0);
    engine_synth_note_on(60);
    engine_synth_note_off(60);
    a.run(1.5);
    int ons = 0;
    for (const auto &n : a.notes()) if (n.second) ons++;
    CHECK_EQ(ons, 3);                                                          // the echoes (the key itself goes out from the app, not the engine)
}

TEST(play_the_sequencers_notes_go_through_the_mode_only_when_asked) {
    auto note_ons = [](int seq_in) {
        PlayApp a;
        a.rack.cfg.play.mode = PLAY_CHORD;                                     // a chord a note: three note ons for each one of the sequencer's
        a.rack.cfg.play.chord = 0;
        a.rack.cfg.play.seq = static_cast<uint8_t>(seq_in);
        a.set();
        seq_t q;
        seq_init(&q);
        q.bpm = 120;
        engine_synth_seq_set(&q);
        engine_synth_set_clock(q.bpm, 0);
        a.run(0.2);
        seq_set_running(&q, true);
        engine_synth_seq_set(&q);
        engine_synth_set_clock(q.bpm, 1);
        a.run(2.0);
        int n = 0;
        for (const auto &x : a.notes()) if (x.second) n++;
        return n;
    };
    const int plain = note_ons(0), chords = note_ons(1);
    std::printf("    the sequencer's note ons: %d plain, %d through a chord\n", plain, chords);
    CHECK(plain >= 4);
    CHECK_EQ(chords, 3 * plain);
}
