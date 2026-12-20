// The bridge's MIDI (ADR-070): the clock and the sequencer's notes out, and the outside clock running the machine.
#include <cmath>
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
struct Out { std::vector<uint8_t> bytes; };
Out g_out;
void out_write(const uint8_t *b, int n) { g_out.bytes.insert(g_out.bytes.end(), b, b + n); }

struct MidiApp {
    std::vector<uint8_t> fast = std::vector<uint8_t>(6u << 20), bulk = std::vector<uint8_t>(6u << 20);
    rack_t rack;
    synth_params_t params;
    long frames = 0;
    double next_tick = 0;                       // the outside clock's next tick, in frames
    double tick_bpm = 0;                        // 0: none is sent
    MidiApp() {
        CHECK_EQ(engine_synth_init(fast.data(), fast.size(), bulk.data(), bulk.size()), 0);
        g_out.bytes.clear();
        engine_synth_midi_port(out_write);
        synth_params_default(&params);
        rack_clear(&rack);
        rack_insert(&rack, 0, MOD_OSC);
        rack_cables_from_rows(&rack);
        engine_synth_build(&rack, &params);
    }
    ~MidiApp() { engine_synth_midi_port(nullptr); engine_synth_shutdown(); }
    void run(double seconds) {
        const int sr = engine_synth_sample_rate();
        int16_t buf[2 * 64];
        for (long end = frames + static_cast<long>(seconds * sr); frames < end; frames += 64) {
            while (tick_bpm > 0 && next_tick <= static_cast<double>(frames)) {
                engine_synth_midi_byte(MIDI_CLOCK);
                next_tick += sr * 60.0 / (tick_bpm * MIDI_PPQN);
            }
            engine_synth_render(buf, 64);
        }
    }
};

int count_of(uint8_t status) {                  // messages out with this status byte
    int n = 0;
    for (size_t i = 0; i < g_out.bytes.size();) {
        const uint8_t s = g_out.bytes[i];
        if (s == status) n++;
        i += s >= 0xF8 ? 1 : 3;
    }
    return n;
}
}  // namespace

TEST(midi_clock_and_the_sequencers_notes_go_out) {
    MidiApp a;
    seq_t q;
    seq_init(&q);                                                             // notes on every second step, 1/16
    q.bpm = 120;
    engine_synth_seq_set(&q);
    engine_synth_set_clock(q.bpm, 0);
    a.run(0.2);
    CHECK(g_out.bytes.empty());                                               // stopped: nothing
    seq_set_running(&q, true);
    engine_synth_seq_set(&q);
    engine_synth_set_clock(q.bpm, 1);
    a.run(2.0);                                                               // four beats
    CHECK_EQ(count_of(MIDI_START), 1);
    const int ticks = count_of(MIDI_CLOCK), on = count_of(MIDI_NOTE_ON);
    std::printf("    2 s at 120 BPM: %d ticks, %d note ons, %d note offs\n", ticks, on, count_of(MIDI_NOTE_OFF));
    CHECK(ticks >= 95 && ticks <= 98);                                        // 24 a beat
    CHECK(on >= 4);
    seq_set_running(&q, false);
    engine_synth_seq_set(&q);
    engine_synth_set_clock(q.bpm, 0);
    a.run(0.2);
    CHECK_EQ(count_of(MIDI_STOP), 1);
    CHECK_EQ(count_of(MIDI_NOTE_OFF), count_of(MIDI_NOTE_ON));                // nothing left sounding
}

TEST(midi_the_outside_clock_sets_the_tempo_and_the_start) {
    MidiApp a;
    engine_synth_midi_clock_ext(true);
    engine_synth_set_clock(120, 0);
    a.tick_bpm = 90;
    a.run(2.0);
    std::printf("    the clock read: %.1f BPM\n", engine_synth_midi_mbpm() / 1000.0);
    CHECK(engine_synth_midi_mbpm() >= 89800 && engine_synth_midi_mbpm() <= 90200);
    midi_msg_t m;
    CHECK(!engine_synth_midi_take(&m));                                       // ticks are not for the app
    engine_synth_midi_byte(MIDI_START);
    CHECK(engine_synth_midi_take(&m));
    CHECK_EQ(m.status, MIDI_START);
    a.next_tick = static_cast<double>(a.frames);                              // (the first tick after Start is its beat 1)
    a.run(0.05);                                                              // the app takes a few ms to start the machine
    engine_synth_set_clock(120, 1);                                           // ... at its own tempo until the clock's is in the pattern
    a.run(0.5);
    g_out.bytes.clear();
    a.run(8.0);                                                               // 12 beats at 90
    const int ticks = count_of(MIDI_CLOCK);
    std::printf("    8 s: %d ticks out (288 at 90 BPM)\n", ticks);
    CHECK(ticks >= 286 && ticks <= 290);                                      // at the clock's tempo, not at 120
    engine_synth_midi_clock_ext(false);
    CHECK_EQ(engine_synth_midi_mbpm(), 0);
    engine_synth_midi_byte(MIDI_START);
    CHECK(!engine_synth_midi_take(&m));                                       // on the machine's clock Start is not followed
}

TEST(midi_notes_in_reach_the_app) {
    MidiApp a;
    for (const int b : {0x92, 60, 100, 62, 90, 0x82, 60, 0, 0xE0, 0, 96}) engine_synth_midi_byte(static_cast<uint8_t>(b));   // (running status; channel 3)
    midi_msg_t m;
    CHECK(engine_synth_midi_take(&m));
    CHECK(m.status == MIDI_NOTE_ON && m.ch == 2 && m.d1 == 60 && m.d2 == 100);
    CHECK(engine_synth_midi_take(&m));
    CHECK(m.status == MIDI_NOTE_ON && m.d1 == 62);
    CHECK(engine_synth_midi_take(&m));
    CHECK(m.status == MIDI_NOTE_OFF && m.d1 == 60);
    CHECK(engine_synth_midi_take(&m));
    CHECK(m.status == MIDI_BEND && m.d2 == 96);
    CHECK(!engine_synth_midi_take(&m));
    engine_synth_midi_send(MIDI_NOTE_ON, 64, 100);                            // a key's note out
    a.run(0.05);
    CHECK(g_out.bytes.size() == 3 && g_out.bytes[0] == MIDI_NOTE_ON && g_out.bytes[1] == 64 && g_out.bytes[2] == 100);
}

TEST(midi_bend_moves_the_voices) {
    MidiApp a;
    std::vector<int16_t> buf(2 * 48000);
    auto crossings = [&] {
        int n = 0;
        for (int done = 0; done < 48000; done += 64) engine_synth_render(&buf[static_cast<size_t>(done) * 2], 64 > 48000 - done ? 48000 - done : 64);
        for (int i = 4801; i < 48000; i++) n += buf[static_cast<size_t>(i - 1) * 2] < 0 && buf[static_cast<size_t>(i) * 2] >= 0;
        return n;
    };
    a.rack.slot[0].v[MP_OC_WAVE] = 3;                                         // SawUp: one rising crossing a period
    engine_synth_set_params(&a.rack, &a.params);
    engine_synth_note_vel(57, 100);                                           // 220 Hz
    const int flat = crossings();
    engine_synth_bend(2 * 256);                                               // two semitones up
    const int bent = crossings();
    std::printf("    crossings in 0.9 s: %d, bent %d\n", flat, bent);
    CHECK(flat > 180 && flat < 220);
    CHECK(std::abs(static_cast<double>(bent) / flat - 1.1225) < 0.02);
    engine_synth_bend(0);
}
