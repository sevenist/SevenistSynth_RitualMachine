#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <thread>
#include "rig.h"
#include "engine/modules/sampler_modules.h"

using namespace sc;
using namespace tst;

namespace {
// voice chain + global FX; the variant changes ids, parameters and structure so rebuilds really add / remove / keep modules
void build_variant(DspRig &rig, GraphDesc &g, int variant) {
    rig.add(g, 1, T_NOTE_IN);
    NodeDesc *o = rig.add(g, 2, T_OSC);
    o->param[OSC_WAVE] = variant % 2 ? WAVE_SAW_ : WAVE_PULSE_;
    NodeDesc *f = rig.add(g, 3, T_FILTER_V);
    f->param[FLT_CUTOFF] = (60 + 10 * (variant % 4)) * 256;
    rig.add(g, 4, T_ENV);
    rig.add(g, 5, T_VCA_V)->param[VCA_LEVEL] = 0;
    rig.add(g, 6, T_VOICE_OUT)->param[VO_TAIL_MS] = 300;
    rig.add(g, 7, T_BUS_IN);
    g.connect(1, 0, 2, Dst::In, 0);
    g.connect(1, 1, 4, Dst::In, 0);
    g.connect(2, 0, 3, Dst::In, 0);
    g.connect(3, 0, 5, Dst::In, 0);
    g.connect(4, 0, 5, Dst::Param, VCA_LEVEL);
    g.connect(5, 0, 6, Dst::In, 0);
    int last = 7;
    if (variant % 3 != 0) { rig.add(g, 8, T_CHORUS); g.connect(7, 0, 8, Dst::In, 0); g.connect(7, 1, 8, Dst::In, 1); last = 8; }
    if (variant % 2 == 0) {
        rig.add(g, 9, T_DELAY)->param[DLY_TIME] = (100 + 20 * variant) * 16;
        g.connect(last, 0, 9, Dst::In, 0);
        g.connect(last, 1 % (last == 7 ? 2 : 2), 9, Dst::In, 1);
        last = 9;
    }
    rig.add(g, 10, T_REVERB)->param[RVB_MIX] = 8000;
    g.connect(last, 0, 10, Dst::In, 0);
    g.connect(last, 1, 10, Dst::In, 1);
    rig.add(g, 11, T_MASTER_OUT);
    g.connect(10, 0, 11, Dst::In, 0);
    g.connect(10, 1, 11, Dst::In, 1);
}
}  // namespace

TEST(audio_thread_survives_rebuilds_notes_and_parameter_traffic) {
    DspRig rig(6);
    GraphDesc g;
    build_variant(rig, g, 0);
    CHECK(rig.eng.load(g) == Err::Ok);

    std::atomic<bool> stop{false};
    std::atomic<uint64_t> blocks{0};
    std::atomic<int> peak{0};
    std::thread audio([&] {
        q15 l[kBlock], r[kBlock];
        while (!stop.load()) {
            rig.eng.render(l, r);
            int p = 0;
            for (int i = 0; i < kBlock; i++) { int a = l[i] < 0 ? -l[i] : l[i]; if (a > p) p = a; }
            if (p > peak.load()) peak.store(p);
            blocks.fetch_add(1);
            if ((blocks.load() & 7) == 0) std::this_thread::sleep_for(std::chrono::microseconds(100));   // roughly real time on a fast PC
        }
    });

    uint32_t rng = 12345;
    auto next = [&] { rng = rng * 1664525u + 1013904223u; return rng >> 8; };
    int loads = 0, posted = 0, dropped = 0;
    auto t0 = std::chrono::steady_clock::now();
    while (std::chrono::steady_clock::now() - t0 < std::chrono::milliseconds(2500)) {
        switch (next() % 6) {
        case 0: case 1: {
            GraphDesc v;
            build_variant(rig, v, static_cast<int>(next() % 12));
            if (rig.eng.load(v) == Err::Ok) loads++;
            break;
        }
        case 2: (rig.eng.note_on(40 + static_cast<int>(next() % 40), 60 + static_cast<int>(next() % 60)) ? posted : dropped)++; break;
        case 3: (rig.eng.note_off(40 + static_cast<int>(next() % 40)) ? posted : dropped)++; break;
        case 4: (rig.eng.set_param(3, FLT_CUTOFF, static_cast<int32_t>(next() % (110 * 256))) ? posted : dropped)++; break;
        default: rig.eng.gc(); break;
        }
        if (next() % 4 == 0) std::this_thread::sleep_for(std::chrono::microseconds(300));
    }
    stop.store(true);
    audio.join();
    rig.eng.gc();
    std::printf("    %llu blocks rendered while: %d rebuilds, %d commands posted (%d dropped), peak %d\n",
                static_cast<unsigned long long>(blocks.load()), loads, posted, dropped, peak.load());
    CHECK(blocks.load() > 1500);
    CHECK(loads > 50);
    CHECK(peak.load() <= 32767);
    CHECK(rig.heap.check());
    rig.eng.shutdown();
    CHECK_EQ(rig.heap.used(), 0);
}

// Notes given on the audio thread (a plugin's): the engine's play_* calls.
TEST(a_note_played_on_the_audio_thread_sounds_as_a_posted_one) {
    DspRig a(4), b(4);
    GraphDesc g;
    build_variant(a, g, 4);
    CHECK(a.eng.load(g) == Err::Ok);
    CHECK(b.eng.load(g) == Err::Ok);
    std::vector<double> xa, xb;
    const int notes[3] = {48, 55, 60};
    for (int k = 0; k < 3; k++) {
        a.eng.note_on(notes[k], 40 + 30 * k);
        b.eng.play_note_on(notes[k], 40 + 30 * k);
        a.run(50, &xa); b.run(50, &xb);
    }
    a.eng.note_off(55);
    b.eng.play_note_off(55);
    a.run(50, &xa); b.run(50, &xb);
    CHECK(tst::rms(xa) > 100.0);
    CHECK(xa == xb);
    CHECK_EQ(a.eng.active_voices(), 3);                                // (55 rings out: its tail)
    a.eng.all_notes_off();
    b.eng.play_all_off();
    CHECK_EQ(b.eng.active_voices(), 0);
    a.run(50, &xa); b.run(50, &xb);
    CHECK(xa == xb);
    CHECK_EQ(a.eng.active_voices(), 0);
}

// What the control thread posted before the note comes first: the note stands.
TEST(a_note_played_on_the_audio_thread_comes_after_what_was_posted) {
    DspRig rig(4);
    GraphDesc g;
    build_variant(rig, g, 1);
    rig.eng.play_note_on(50);                                          // no graph yet: nothing to play, nothing breaks
    rig.run(2);
    CHECK(rig.eng.load(g) == Err::Ok);
    rig.eng.all_notes_off();
    rig.eng.play_note_on(60);                                          // the first graph and the command wait: taken now
    CHECK(!rig.eng.switching());
    rig.run(1);
    CHECK_EQ(rig.eng.active_voices(), 1);
    CHECK(rig.eng.load(g, 2) == Err::Ok);                              // another voice count silences the voices at the switch ...
    rig.eng.play_note_on(64);                                          // ... not the note played after it
    rig.run(1);
    CHECK_EQ(rig.eng.active_voices(), 1);
    CHECK_EQ(rig.eng.voice(0).note, 64);
    rig.eng.set_voice_mode(VoiceMode::Mono, true, 0);                  // Mono: the key held before comes back
    rig.eng.play_note_on(67);
    rig.eng.play_note_on(72);
    rig.run(1);
    rig.eng.play_note_off(72);
    rig.run(1);
    CHECK_EQ(rig.eng.voice(0).note, 67);
    rig.eng.play_note_off(67);
    rig.run(1);
    CHECK(!rig.eng.voice(0).gate);
    rig.eng.play_note_on(-1);                                          // not notes
    rig.eng.play_note_on(128);
    rig.run(1);
    CHECK(!rig.eng.voice(0).gate);
}

// A plugin's life: the host's notes on the audio thread, while the editor changes values, plays its own notes and rebuilds the graph.
TEST(notes_on_the_audio_thread_beside_control_traffic) {
    DspRig rig(6);
    GraphDesc g;
    build_variant(rig, g, 0);
    CHECK(rig.eng.load(g) == Err::Ok);
    std::atomic<bool> stop{false};
    std::atomic<int> played{0}, silent{0}, peak{0};
    std::atomic<uint64_t> blocks{0};
    std::thread audio([&] {
        q15 l[kBlock], r[kBlock];
        int p = 0;
        for (int n = 0; !stop.load(); n++) {
            const int note = 36 + n / 8 % 24;
            if (n % 8 == 0) {                                          // a note each 8 blocks, held for 6
                rig.eng.play_note_on(note, 100);
                played++;
                bool there = false;
                for (int v = 0; v < 6; v++) there |= rig.eng.voice(v).active && rig.eng.voice(v).gate && rig.eng.voice(v).note == note;
                if (!there) silent++;
            }
            if (n % 8 == 6) rig.eng.play_note_off(note);
            if (n % 1000 == 999) rig.eng.play_all_off();
            rig.eng.render(l, r);
            for (int i = 0; i < kBlock; i++) p = std::max(p, std::abs(static_cast<int>(l[i])));
            blocks++;
            if ((n & 7) == 0) std::this_thread::sleep_for(std::chrono::microseconds(100));
        }
        peak = p;
    });
    uint32_t rng = 777;
    auto next = [&] { rng = rng * 1664525u + 1013904223u; return rng >> 8; };
    int loads = 0;
    const auto t0 = std::chrono::steady_clock::now();
    while (std::chrono::steady_clock::now() - t0 < std::chrono::milliseconds(1500)) {
        switch (next() % 5) {
        case 0: {
            GraphDesc v;
            build_variant(rig, v, static_cast<int>(next() % 12));
            if (rig.eng.load(v, 2 + static_cast<int>(next() % 5)) == Err::Ok) loads++;      // (the voice count changes too)
            break;
        }
        case 1: rig.eng.note_on(70 + static_cast<int>(next() % 10)); break;
        case 2: rig.eng.note_off(70 + static_cast<int>(next() % 10)); break;
        case 3: rig.eng.set_param(3, FLT_CUTOFF, static_cast<int32_t>(next() % (110 * 256))); break;
        default: rig.eng.gc(); break;
        }
        if (next() % 4 == 0) std::this_thread::sleep_for(std::chrono::microseconds(300));
    }
    stop.store(true);
    audio.join();
    std::printf("    %llu blocks, %d notes played on the audio thread beside %d rebuilds, peak %d\n",
                static_cast<unsigned long long>(blocks.load()), played.load(), loads, peak.load());
    CHECK(played.load() > 100);
    CHECK_EQ(silent.load(), 0);
    CHECK(loads > 30);
    CHECK(peak.load() > 1000);
    rig.eng.gc();
    CHECK(rig.heap.check());
    rig.eng.shutdown();
    CHECK_EQ(rig.heap.used(), 0);
}

TEST(command_ring_is_ordered_and_reports_overflow) {
    CommandRing<8> ring;
    Command c;
    CHECK(!ring.push(c));                                              // no slots before attach()
    alignas(16) static uint8_t mem[8 * sizeof(Command) + 1024];
    Heap heap;
    heap.init(mem, sizeof mem);
    CHECK(ring.attach(heap));
    for (int i = 0; i < 8; i++) { c.value = i; CHECK(ring.push(c)); }
    c.value = 99;
    CHECK(!ring.push(c));                                              // full: rejected, not overwritten
    for (int i = 0; i < 8; i++) { Command o; CHECK(ring.pop(o)); CHECK_EQ(o.value, i); }
    Command o;
    CHECK(!ring.pop(o));
    c.value = 5;
    CHECK(ring.push(c));
    CHECK(ring.pop(o));
    CHECK_EQ(o.value, 5);
    // a payload comes out whole, with the header (a copy moves the `size` bytes of it only)
    Command b;
    b.type = Cmd::SetBlob; b.node = 7; b.idx = 3; b.note = 60; b.value = -12345; b.size = kCmdBlobMax;
    for (int i = 0; i < kCmdBlobMax; i++) b.blob[i] = static_cast<uint8_t>(i * 7 + 1);
    CHECK(ring.push(b));
    Command r;
    CHECK(ring.pop(r));
    CHECK(r.type == Cmd::SetBlob);
    CHECK_EQ(r.node, 7); CHECK_EQ(r.idx, 3); CHECK_EQ(r.note, 60); CHECK_EQ(r.value, -12345); CHECK_EQ(r.size, kCmdBlobMax);
    CHECK(std::memcmp(r.blob, b.blob, kCmdBlobMax) == 0);
    b.size = 5;
    for (int i = 0; i < 5; i++) b.blob[i] = static_cast<uint8_t>(200 + i);
    CHECK(ring.push(b));
    CHECK(ring.pop(r));
    CHECK_EQ(r.size, 5);
    CHECK(std::memcmp(r.blob, b.blob, 5) == 0);
}
