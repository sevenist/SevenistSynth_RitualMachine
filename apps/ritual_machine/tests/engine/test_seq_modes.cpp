// The step sequencer's modes (engine/core/seq_paths.h, sequencer.h; ADR-057): the snake's path over the board of 16 steps, the bounce's box,
// the Euclidean pulse, when it starts again, the tree and its chances, and the modes changed while the pattern plays.
#include <algorithm>
#include <cstring>
#include <set>
#include <string>
#include <vector>
#include "rig.h"
#include "engine/core/sequencer.h"
#include "platform/engine/engine_synth.h"

extern "C" {
#include "core/rack.h"
#include "core/seq.h"
#include "core/synth_params.h"
}

using namespace tst;

namespace {
struct On { double beat; int step; };

// A sequencer on a clock of its own. Step k plays note 20 + k: the notes heard are the steps played.
struct ModeBench {
    Sequencer seq;
    Transport tr;
    SeqSetup set;
    std::vector<On> on;
    int held = 0;
    explicit ModeBench(int steps, int notes = 64, int bpm = 120) {
        seq.clear();
        tr.mbpm = 1000 * bpm;
        tr.inc_q32 = (static_cast<uint64_t>(bpm) << 32) / (60ull * static_cast<uint64_t>(kSampleRate));
        set.run = 1; set.steps = static_cast<uint8_t>(steps);
        for (int k = 0; k < notes; k++) note(k, 20 + k);
    }
    void note(int k, int n) {
        SeqChunk c;
        c.first = static_cast<uint8_t>(k); c.count = 1;
        c.step[0].note[0] = static_cast<uint8_t>(n);
        seq.chunk(c);
    }
    void start() { seq.setup(set); tr.running = true; tr.beat_q32 = 0; seq.rewind(); }
    void block() {
        SeqEvent e[kSeqEvents];
        const int n = seq.advance(tr, kBlock, e, kSeqEvents);
        const double beat = static_cast<double>(tr.beat_q32) / 4294967296.0;
        for (int i = 0; i < n; i++) { held += e[i].on ? 1 : -1; if (e[i].on) on.push_back({beat, e[i].note - 20}); }
        if (tr.running) tr.beat_q32 += tr.inc_q32 * kBlock;
    }
    void run_to(double beat) { while (static_cast<double>(tr.beat_q32) / 4294967296.0 < beat) block(); }
    double tol() const { return 0.51 * static_cast<double>(tr.inc_q32) * kBlock / 4294967296.0; }
    std::vector<int> steps() const { std::vector<int> o; for (const On &e : on) o.push_back(e.step); return o; }
};

std::vector<int> played(int mode, int steps, double beats, int way = 0) {
    ModeBench b(steps);
    b.set.mode = static_cast<uint8_t>(mode); b.set.way = static_cast<uint8_t>(way);
    b.start();
    b.run_to(beats - 0.1);
    return b.steps();
}
}  // namespace

TEST(seq_snake_zigzags_over_the_board) {
    CHECK(played(SEQ_MODE_SNAKE, 16, 4.5) == std::vector<int>({0, 1, 2, 3, 7, 6, 5, 4, 8, 9, 10, 11, 15, 14, 13, 12, 0, 1}));
    CHECK(played(SEQ_MODE_SNAKE, 6, 2.0) == std::vector<int>({0, 1, 2, 3, 5, 4, 0, 1}));       // the squares that are not there are left out
    CHECK(played(SEQ_MODE_SNAKE, 40, 4.5) == played(SEQ_MODE_SNAKE, 16, 4.5));                  // a board is 16 steps at most
    CHECK(played(SEQ_MODE_SNAKE, 1, 1.0) == std::vector<int>({0, 0, 0, 0}));
}

TEST(seq_snake_wanders_to_neighbours_and_never_straight_back) {
    for (int steps : {16, 11, 5, 2, 1}) {
        const std::vector<int> o = played(SEQ_MODE_SNAKE, steps, 200.0, SEQ_WAY_WANDER);
        std::set<int> seen;
        int bad = 0, back = 0;
        for (size_t i = 0; i < o.size(); i++) {
            seen.insert(o[i]);
            if (o[i] < 0 || o[i] >= steps) bad++;
            if (static_cast<int>(i) % steps == 0) { if (o[i] != 0) bad++; continue; }            // a pass starts on the first step
            if (steps > 1 && std::abs(o[i] / 4 - o[i - 1] / 4) + std::abs(o[i] % 4 - o[i - 1] % 4) != 1) bad++;
            if (static_cast<int>(i) % steps > 1 && o[i] == o[i - 2]) back++;
        }
        CHECK_EQ(bad, 0);
        if (steps == 16) { CHECK_EQ(back, 0); CHECK_EQ(seen.size(), 16u); }                      // (a short board has dead ends)
    }
}

TEST(seq_bounce_box_is_closed_and_a_flight_ends_on_another_wall) {
    uint32_t r = 7;
    auto rnd = [&r](int n) { r = r * 1664525u + 1013904223u; return static_cast<int>((r >> 8) % static_cast<uint32_t>(n)); };
    int bad = 0;
    for (int go = 0; go < 4000; go++) {
        const int n = SEQ_WALL_MIN + rnd(SEQ_WALLS - SEQ_WALL_MIN + 1);
        seq_wall_t w[SEQ_WALLS] = {};
        for (seq_wall_t &x : w) x = seq_wall_t{static_cast<uint8_t>(rnd(16)), static_cast<uint8_t>(rnd(16))};
        seq_box_t box;
        seq_box_make(&box, w, n);
        uint32_t round = 0;
        for (int k = 0; k < n; k++) {
            round += box.arc[k];
            if (static_cast<uint16_t>(box.from[k] + box.arc[k]) != box.from[(k + 1) % n]) bad++;
        }
        if (round != 65536u) bad++;
        seq_flight_t f;
        seq_flight(&box, w, 0, 128, seq_box_launch(&box, 0, rnd(SEQ_ANGLES)), 1 + rnd(SEQ_CROSS_MAX), &f);
        for (int hop = 0; hop < 20; hop++) {
            if (f.to_wall >= n || f.to_wall == f.from_wall || f.slots < 1 || f.slots > SEQ_FLIGHT_MAX) bad++;
            seq_flight_t g;
            if (seq_flight_unpack(seq_flight_pack(&f, f.slots - 1), &g) != f.slots - 1) bad++;
            if (g.from_wall != f.from_wall || g.from_pos != f.from_pos || g.to_wall != f.to_wall || g.to_pos != f.to_pos || g.slots != f.slots) bad++;
            seq_flight(&box, w, f.to_wall, f.to_pos, seq_box_mirror(&box, f.to_wall, f.dir), 1 + rnd(SEQ_CROSS_MAX), &f);
        }
    }
    CHECK_EQ(bad, 0);
}

// The hits the header's maths gives: the slot of each, and its wall.
namespace {
std::vector<On> bounces(const SeqSetup &set, int slots) {
    seq_box_t box;
    seq_box_make(&box, set.wall, set.steps);
    seq_flight_t f;
    seq_flight(&box, set.wall, 0, 128, seq_box_launch(&box, 0, set.angle), set.cross, &f);
    std::vector<On> o{{0.0, 0}};
    for (int at = f.slots; at < slots; at += f.slots) {
        o.push_back({at * 0.25, f.to_wall});
        seq_flight(&box, set.wall, f.to_wall, f.to_pos, seq_box_mirror(&box, f.to_wall, f.dir), set.cross, &f);
    }
    return o;
}
int heard(int rank, int slots) {                                              // the hits in `slots` steps with every wall that bouncy
    SeqSetup s;
    s.steps = 6;
    for (seq_wall_t &w : s.wall) w.bounce = static_cast<uint8_t>(seq_bounce_code(rank)) & 15u;
    return static_cast<int>(bounces(s, slots).size());
}
}  // namespace

TEST(seq_bounce_every_hit_lands_on_a_step) {
    for (int go = 0; go < 6; go++) {
        ModeBench b(3 + go * 2);
        b.set.mode = SEQ_MODE_BOUNCE;
        b.set.cross = static_cast<uint8_t>(3 + go * 2); b.set.angle = static_cast<uint8_t>(17 + go * 2);
        b.set.wall[1].wide = 2; b.set.wall[2].bounce = static_cast<uint8_t>(seq_bounce_code(5)) & 15u;
        b.start();
        b.run_to(31.9);
        const std::vector<On> want = bounces(b.set, 128);
        CHECK_EQ(b.on.size(), want.size());
        int bad = 0;
        for (size_t i = 0; i < want.size() && i < b.on.size(); i++) {
            if (b.on[i].step != want[i].step || std::abs(b.on[i].beat - want[i].beat) > b.tol()) bad++;
        }
        CHECK_EQ(bad, 0);
    }
}

TEST(seq_bounce_a_bouncier_wall_brings_the_next_note_sooner) {
    CHECK(heard(5, 256) > heard(3, 256));
    CHECK(heard(3, 256) > heard(1, 256));
    CHECK(heard(1, 256) > heard(0, 256));
}

TEST(seq_bounce_with_bars_starts_again_free_goes_on) {
    for (int bars : {1, 0}) {
        ModeBench b(5);
        b.set.mode = SEQ_MODE_BOUNCE; b.set.bars = static_cast<uint8_t>(bars); b.set.angle = 24;
        b.start();
        b.run_to(15.9);
        std::vector<int> bar[4];
        for (const On &e : b.on) bar[std::min(3, static_cast<int>((e.beat + b.tol()) / 4.0))].push_back(e.step);
        const bool same = bar[0] == bar[1] && bar[1] == bar[2] && bar[2] == bar[3];
        CHECK(!bar[0].empty());
        CHECK_EQ(bar[0][0], 0);
        if (bars) CHECK(same); else CHECK(!same);
    }
}

TEST(seq_bounce_chosen_while_playing_launches_at_once) {
    ModeBench b(6);
    b.start();
    b.run_to(0.9);
    b.set.mode = SEQ_MODE_BOUNCE;
    b.seq.setup(b.set);
    b.on.clear();
    b.run_to(3.0);
    CHECK(!b.on.empty());
    if (!b.on.empty()) { CHECK_EQ(b.on[0].step, 0); CHECK_NEAR(b.on[0].beat, 1.0, b.tol()); }
    CHECK(b.seq.nodes() != 0);
}

TEST(seq_pulse_spreads_its_hits_evenly) {
    auto text = [](int len, int hits, int rot) { std::string s; for (int i = 0; i < len; i++) s += seq_pulse_hit(i, len, hits, rot) >= 0 ? 'x' : '.'; return s; };
    CHECK(text(8, 3, 0) == "x..x..x.");
    CHECK(text(8, 3, 1) == ".x..x..x");                                       // a step later
    CHECK(text(16, 4, 0) == "x...x...x...x...");
    CHECK(text(8, 0, 0) == "........");
    CHECK(text(4, 9, 2) == "xxxx");
    int bad = 0;
    for (int len = 1; len <= 64; len++) for (int hits = 1; hits <= len; hits++) {
        std::vector<int> at;
        for (int i = 0; i < len; i++) if (seq_pulse_hit(i, len, hits, 0) >= 0) at.push_back(i);
        if (static_cast<int>(at.size()) != hits || at[0] != 0) { bad++; continue; }
        int lo = 99, hi = 0;
        for (size_t i = 0; i < at.size(); i++) {
            const int gap = (i + 1 < at.size() ? at[i + 1] : len) - at[i];
            lo = std::min(lo, gap); hi = std::max(hi, gap);
        }
        if (hi - lo > 1) bad++;                                                // no two gaps differ by more than a slot
        for (int rot = 0; rot < len; rot += 5) for (int k = 0; k < hits; k++)  // a hit keeps its number, and is where seq_pulse_slot says
            if (seq_pulse_hit(seq_pulse_slot(k, len, hits, rot), len, hits, rot) != k || seq_pulse_slot(k, len, hits, rot) != (at[static_cast<size_t>(k)] + rot) % len) bad++;
    }
    CHECK_EQ(bad, 0);
}

TEST(seq_euclid_hits_are_the_notes) {
    ModeBench b(3);
    b.set.mode = SEQ_MODE_EUCLID; b.set.pulse = 8; b.set.hits = 3;
    b.start();
    b.run_to(3.95);
    CHECK(b.steps() == std::vector<int>({0, 1, 2, 0, 1, 2}));                  // hit k plays note k, the same in every pulse
    const double at[6] = {0, 0.75, 1.5, 2.0, 2.75, 3.5};
    for (size_t i = 0; i < b.on.size() && i < 6; i++) CHECK_NEAR(b.on[i].beat, at[i], b.tol());
    // one of them without a note: a rest there. Rotated: each a slot later, its note with it
    ModeBench c(3);
    c.note(1, 0);
    c.set.mode = SEQ_MODE_EUCLID; c.set.pulse = 8; c.set.hits = 3; c.set.rot = 1;
    c.start();
    c.run_to(2.2);
    CHECK(c.steps() == std::vector<int>({0, 2}));
    if (c.on.size() == 2) { CHECK_NEAR(c.on[0].beat, 0.25, c.tol()); CHECK_NEAR(c.on[1].beat, 1.75, c.tol()); }
    // no note, or no hit: nothing plays
    ModeBench n(8, 0);
    n.set.mode = SEQ_MODE_EUCLID;
    n.start(); n.run_to(4.0);
    CHECK(n.on.empty());
    ModeBench z(8);
    z.set.mode = SEQ_MODE_EUCLID; z.set.hits = 0;
    z.start(); z.run_to(4.0);
    CHECK(z.on.empty());
}

TEST(seq_euclid_the_color_and_the_hits_cycle_apart) {
    ModeBench b(4);                                                             // 4 notes over 3 hits: isorhythm
    b.set.mode = SEQ_MODE_EUCLID; b.set.pulse = 8; b.set.hits = 3;
    b.start();
    b.run_to(3.95);
    CHECK(b.steps() == std::vector<int>({0, 1, 2, 3, 0, 1}));                   // the notes go on where the pulse starts again
    const double at[6] = {0, 0.75, 1.5, 2.0, 2.75, 3.5};
    for (size_t i = 0; i < b.on.size() && i < 6; i++) CHECK_NEAR(b.on[i].beat, at[i], b.tol());
    ModeBench f(2);                                                             // fewer notes than hits
    f.set.mode = SEQ_MODE_EUCLID; f.set.pulse = 8; f.set.hits = 3;
    f.start();
    f.run_to(3.95);
    CHECK(f.steps() == std::vector<int>({0, 1, 0, 1, 0, 1}));
    f.start();                                                                  // a new run: from the first note
    f.run_to(0.5);
    CHECK_EQ(f.steps().empty() ? -1 : f.steps().back(), 0);
}

TEST(seq_euclid_pulse_wanders_free_or_starts_again_on_the_bar) {
    ModeBench f(16, 64, 133);
    f.set.mode = SEQ_MODE_EUCLID; f.set.pulse = 17; f.set.hits = 1;
    f.start();
    f.run_to(17.0 * 40);
    int bad = 0;
    for (size_t i = 0; i < f.on.size(); i++) if (std::fabs(f.on[i].beat - 4.25 * static_cast<double>(i)) > f.tol()) bad++;
    CHECK(f.on.size() >= 159); CHECK_EQ(bad, 0);
    for (int rate = 0; rate < SEQ_RATES; rate++) for (int bars : {1, 2, 4, 8}) {
        ModeBench b(16, 64, 133);
        b.set.mode = SEQ_MODE_EUCLID; b.set.pulse = 7; b.set.hits = 1; b.set.bars = static_cast<uint8_t>(bars); b.set.rate = static_cast<uint8_t>(rate);
        b.start();
        b.run_to(64.0 - 0.02);
        const int u = seq_rate_units(rate), pass = bars * 4 * u / kSeqRateSpan;          // (the slow rates too: a step every 2 beats ..)
        std::vector<double> want;
        for (int s = 0; s < 64 * u / kSeqRateSpan; s++) if (s % pass % 7 == 0) want.push_back(static_cast<double>(s) * kSeqRateSpan / u);
        CHECK_EQ(b.on.size(), want.size());
        for (size_t i = 0; i < want.size() && i < b.on.size(); i++) if (std::fabs(b.on[i].beat - want[i]) > b.tol()) bad++;
        CHECK_EQ(bad, 0);
    }
}

TEST(seq_euclid_stays_on_the_bar_whatever_is_changed_while_it_plays) {
    // Bars, Len, Hits changed at odd moments: one hit a pass, at its start, is on a bar line as soon as the next one comes
    ModeBench b(16);
    b.set.mode = SEQ_MODE_EUCLID; b.set.pulse = 64; b.set.hits = 1; b.set.bars = 4;
    b.start();
    b.run_to(9.3);
    b.set.bars = 1; b.seq.setup(b.set);                                        // in the third bar
    b.run_to(21.6);
    b.set.pulse = 40; b.seq.setup(b.set);
    b.run_to(29.8);
    b.set.bars = 2; b.seq.setup(b.set);
    b.run_to(47.9);
    const std::vector<double> want = {0, 12, 16, 20, 24, 28, 32, 40};
    CHECK_EQ(b.on.size(), want.size());
    for (size_t i = 0; i < want.size() && i < b.on.size(); i++) CHECK_NEAR(b.on[i].beat, want[i], b.tol());
    // another rate on a beat: the bars are still the clock's
    ModeBench r(16);
    r.set.mode = SEQ_MODE_EUCLID; r.set.pulse = 64; r.set.hits = 1; r.set.bars = 1;
    r.start();
    r.run_to(5.9);
    r.set.rate = SEQ_RATE_16T; r.seq.setup(r.set);
    r.run_to(18.9);
    r.set.rate = SEQ_RATE_8; r.seq.setup(r.set);
    r.run_to(31.9);
    CHECK_EQ(r.on.size(), 8u);
    for (size_t i = 0; i < r.on.size(); i++) CHECK_NEAR(r.on[i].beat, 4.0 * static_cast<double>(i), r.tol());
    // another rate in the middle of a bar: the pulse is where the bar's slots of the new rate put it (beat 2 = slot 12 of 1/16T, a hit of 2 in 6)
    ModeBench m(16);
    m.set.mode = SEQ_MODE_EUCLID; m.set.pulse = 6; m.set.hits = 2; m.set.bars = 1;
    m.start();
    m.run_to(1.9);
    m.set.rate = SEQ_RATE_16T; m.seq.setup(m.set);
    m.run_to(4.4);
    const std::vector<double> mid = {0, 0.75, 1.5, 2.0, 2.5, 3.0, 3.5, 4.0};
    CHECK_EQ(m.on.size(), mid.size());
    for (size_t i = 0; i < mid.size() && i < m.on.size(); i++) CHECK_NEAR(m.on[i].beat, mid[i], m.tol());
    // fewer bars when more than that has played: the queued pattern still waits for the bar line
    ModeBench q(16);
    q.set.mode = SEQ_MODE_EUCLID; q.set.bars = 4;
    q.start();
    q.run_to(9.3);
    SeqChunk c;
    c.first = 0; c.count = 1; c.queue = 1; c.step[0].note[0] = 100;
    q.seq.chunk(c);
    SeqSetup next;
    next.steps = 16; next.queue = SEQ_QUEUE; next.id = 5;
    q.seq.setup(next);
    q.set.bars = 1; q.seq.setup(q.set);
    q.run_to(13.0);
    double at = -1;
    for (const On &e : q.on) if (e.step == 80 && at < 0) at = e.beat;
    CHECK_NEAR(at, 12.0, q.tol());
}

TEST(seq_modes_change_patterns_and_record_at_the_end_of_their_pass) {
    // a pulse of one bar goes on to the queued pattern on the bar line; a free one after its slots
    for (int bars : {1, 0}) {
        ModeBench b(16);
        b.set.mode = SEQ_MODE_EUCLID; b.set.pulse = 6; b.set.hits = 2; b.set.bars = static_cast<uint8_t>(bars);
        b.start();
        b.run_to(0.2);
        SeqChunk c;
        c.first = 0; c.count = 1; c.queue = 1; c.step[0].note[0] = 100;
        b.seq.chunk(c);
        SeqSetup su;
        su.steps = 16; su.queue = SEQ_QUEUE; su.id = 3;
        b.seq.setup(su);
        b.run_to(7.0);
        double at = -1;
        for (const On &e : b.on) if (e.step == 80 && at < 0) at = e.beat;
        CHECK_NEAR(at, bars ? 4.0 : 1.5, b.tol());
    }
    // the pass to record: its bars, its slots, or the board's steps
    struct { int mode, bars; double beats; } const t[] = {{SEQ_MODE_EUCLID, 2, 8.0}, {SEQ_MODE_EUCLID, 0, 1.5}, {SEQ_MODE_SNAKE, 0, 4.0}, {SEQ_MODE_BOUNCE, 0, 4.0}};
    for (const auto &k : t) {
        ModeBench b(16);
        b.set.mode = static_cast<uint8_t>(k.mode); b.set.pulse = 6; b.set.hits = 2; b.set.bars = static_cast<uint8_t>(k.bars);
        b.start();
        b.seq.record_pass(1, true);
        double from = -1, frames = 0;
        while (static_cast<double>(b.tr.beat_q32) / 4294967296.0 < 30.0 && !b.seq.halts()) {
            const double beat = static_cast<double>(b.tr.beat_q32) / 4294967296.0;
            b.block();
            if (b.seq.pos().rec_start) { from = beat; frames = b.seq.pos().rec_frames; }
        }
        CHECK_NEAR(from, k.beats, b.tol());                                    // after one pass ...
        CHECK_NEAR(frames * static_cast<double>(b.tr.inc_q32) / 4294967296.0, k.beats, 1e-3);   // ... for one
        CHECK_EQ(b.seq.halts(), 1u);
        CHECK_EQ(b.held, 0);
    }
}

// A tree on a bench: node k grows from `from` with the chance `prob`.
namespace {
struct TreeBench : ModeBench {
    TreeBench(int len, int hits) : ModeBench(1) { set.mode = SEQ_MODE_TREE; set.pulse = static_cast<uint8_t>(len); set.hits = static_cast<uint8_t>(hits); for (seq_node_t &t : set.node) t.roll = SEQ_ROLL_EACH; }
    void chance(int k, int prob, int ratchet = 1) {
        SeqChunk c;
        c.first = static_cast<uint8_t>(k); c.count = 1;
        c.step[0].note[0] = static_cast<uint8_t>(20 + k); c.step[0].prob = static_cast<uint8_t>(prob); c.step[0].ratchet = static_cast<uint8_t>(ratchet);
        seq.chunk(c);
    }
    void grow(int from, int prob) { const int k = set.steps++; set.node[k].from = static_cast<uint8_t>(from); chance(k, prob); }
    // how many beats of the root were followed by these nodes in the next slot, over `beats`: key = the nodes as bits
    std::vector<int> follow(int beats) {
        start();
        run_to(beats - 0.1);
        std::vector<int> n(1u << set.steps, 0);
        for (int b = 0; b < beats; b++) {
            unsigned m = 0;
            for (const On &e : on) if (std::fabs(e.beat - b - 0.25) < tol()) m |= 1u << e.step;
            n[m]++;
        }
        return n;
    }
};
}  // namespace

TEST(seq_tree_sends_the_beat_on_to_the_next_nodes) {
    TreeBench b(8, 1);                                                         // a beat of the root every 8 slots
    b.grow(0, 100); b.grow(0, 100); b.grow(1, 100); b.grow(3, 100);            // 0 -> 1, 2;  1 -> 3 -> 4
    b.start();
    b.run_to(3.95);
    CHECK(b.steps() == std::vector<int>({0, 1, 2, 3, 4, 0, 1, 2, 3, 4}));      // 1 and 2 together, a slot after the root
    const double at[5] = {0, 0.25, 0.25, 0.5, 0.75};
    for (size_t i = 0; i < b.on.size() && i < 10; i++) CHECK_NEAR(b.on[i].beat, at[i % 5] + 2.0 * static_cast<double>(i / 5), b.tol());
    // a shorter pulse than the branch: the next beat starts beside the one that is still on its way
    TreeBench c(2, 1);
    c.grow(0, 100); c.grow(1, 100);
    c.start();
    c.run_to(1.2);
    CHECK(c.steps() == std::vector<int>({0, 1, 0, 2, 1, 0, 2}));
    // a node without a note is silent, what grows from it plays; a chance of 0: never
    TreeBench d(8, 1);
    d.grow(0, 100); d.grow(1, 100); d.grow(0, 0);
    d.note(1, 0);
    d.start();
    d.run_to(1.9);
    CHECK(d.steps() == std::vector<int>({0, 2}));
    // another tree queued: it starts with its own root, the beats still on their way in the first one do not go on in it
    TreeBench q(4, 1);
    for (int k = 0; k < 6; k++) q.grow(k, 100);                                // (a chain longer than the pulse)
    q.start();
    q.run_to(0.6);
    for (int k = 0; k < 7; k++) {
        SeqChunk n;
        n.first = static_cast<uint8_t>(k); n.count = 1; n.queue = 1;
        n.step[0].note[0] = static_cast<uint8_t>(40 + k); n.step[0].prob = 100;
        q.seq.chunk(n);
    }
    SeqSetup next = q.set;
    next.queue = SEQ_QUEUE; next.id = 2;
    q.seq.setup(next);
    q.run_to(1.6);
    CHECK(q.steps() == std::vector<int>({0, 1, 2, 3, 20, 21, 22}));
}

TEST(seq_tree_chances_one_roll_or_a_roll_each) {
    const int beats = 4000;
    auto near = [&](int n, double part) { return std::fabs(static_cast<double>(n) / beats - part) < 0.03; };
    for (int each = 0; each < 2; each++) {
        auto run = [&](int a, int b2) {
            TreeBench b(4, 1);
            b.grow(0, a); b.grow(0, b2);
            b.set.node[0].roll = each ? SEQ_ROLL_EACH : SEQ_ROLL_ONE;
            return b.follow(beats);                                            // [0] none, [2] the first, [4] the second, [6] both
        };
        std::vector<int> n = run(30, 70);
        if (each) { CHECK(near(n[0], 0.21)); CHECK(near(n[2], 0.09)); CHECK(near(n[4], 0.49)); CHECK(near(n[6], 0.21)); }
        else      { CHECK_EQ(n[0], 0); CHECK(near(n[2], 0.30)); CHECK(near(n[4], 0.70)); CHECK_EQ(n[6], 0); }
        n = run(30, 30);
        if (each) CHECK(near(n[6], 0.09)); else { CHECK_EQ(n[0], 0); CHECK(near(n[2], 0.5)); CHECK(near(n[4], 0.5)); CHECK_EQ(n[6], 0); }
        n = run(100, 100);                                                     // one roll: the chances are shares, so 100 and 100 = half the time each
        if (each) CHECK_EQ(n[6], beats); else { CHECK(near(n[2], 0.5)); CHECK(near(n[4], 0.5)); CHECK_EQ(n[2] + n[4], beats); }
        n = run(20, 60);
        if (each) CHECK(near(n[0], 0.32)); else { CHECK(near(n[2], 0.25)); CHECK(near(n[4], 0.75)); }
        n = run(0, 10);                                                        // (a share of nothing is never taken)
        CHECK_EQ(n[2], 0); if (each) CHECK(near(n[4], 0.1)); else CHECK_EQ(n[4], beats);
        CHECK_EQ(run(0, 0)[0], beats);
    }
    TreeBench t(4, 1);                                                         // three wires and one roll
    t.set.node[0].roll = SEQ_ROLL_ONE;
    t.grow(0, 50); t.grow(0, 40); t.grow(0, 30);
    const std::vector<int> n = t.follow(beats);
    for (int k = 1; k < 4; k++) { int c = 0; for (unsigned m = 0; m < n.size(); m++) if (m >> k & 1u) c += n[m]; CHECK(near(c, k == 1 ? 50 / 120.0 : k == 2 ? 40 / 120.0 : 30 / 120.0)); }
    TreeBench w(8, 1);                                                         // the wire back is one of them: 1 goes on to 2, or back to the root
    w.grow(0, 100); w.grow(1, 50);
    w.set.node[1].roll = SEQ_ROLL_ONE; w.set.node[1].back = 1; w.set.node[1].back_prob = 50;
    w.start();
    w.run_to(beats - 0.1);
    int on = 0, back = 0;
    for (size_t i = 0; i + 1 < w.on.size(); i++) if (w.on[i].step == 1) { on += w.on[i + 1].step == 2; back += w.on[i + 1].step == 0; }
    CHECK(on > 500 && back > 500 && std::abs(on - back) < (on + back) / 10);
    TreeBench r(4, 1);                                                         // the root's own chance: that the beat starts there
    r.chance(0, 25);
    r.start();
    r.run_to(beats - 0.1);
    CHECK(near(static_cast<int>(r.on.size()), 0.25));
}

TEST(seq_tree_loops_back_to_a_node_before) {
    TreeBench b(16, 1);
    b.grow(0, 100); b.grow(1, 100);
    b.set.node[2].back = 2; b.set.node[2].back_prob = 100;                     // 0 -> 1 -> 2 -> 1 -> 2 ...
    b.start();
    b.run_to(2.2);
    CHECK(b.steps() == std::vector<int>({0, 1, 2, 1, 2, 1, 2, 1, 2}));
    b.run_to(400);                                                             // two beats in the same loop on the same slots are one
    CHECK_EQ(b.held, 1);
    CHECK_EQ(b.seq.nodes() & ~7u, 0u);
    std::vector<double> last;
    for (const On &e : b.on) if (e.beat > 390) last.push_back(e.beat);
    CHECK(last.size() <= 10 * 4 * 2 + 4);
    b.set.node[2].back_prob = 0; b.seq.setup(b.set);                           // the wire cut while it plays: the branch ends
    b.run_to(404.2); b.on.clear(); b.run_to(407.9);
    CHECK_EQ(b.on.size(), 2u);                                                 // (the beat of 404 itself)
}

TEST(seq_tree_beats_die_after_their_life) {
    TreeBench b(64, 1);                                                        // one beat every 64 slots, in a loop that never lets it go
    b.grow(0, 100);
    b.set.node[1].back = 1; b.set.node[1].back_prob = 100;                     // 0 -> 1 -> 0 ...
    b.set.life = 5;
    b.start();
    b.run_to(15.9);
    CHECK(b.steps() == std::vector<int>({0, 1, 0, 1, 0, 1}));                  // the root, then five times on
    b.run_to(31.9);
    CHECK_EQ(b.on.size(), 12u);                                                // the next beat has a life of its own
    CHECK_EQ(b.held, 0);
    b.set.life = 0; b.seq.setup(b.set);                                        // without end
    b.on.clear(); b.run_to(47.9);
    CHECK_EQ(b.on.size(), 64u);
    b.set.life = 3; b.seq.setup(b.set);                                        // and a life given while it runs ends it too
    b.run_to(50.0); b.on.clear(); b.run_to(63.9);
    CHECK_EQ(b.on.size(), 0u);
    // two beats that meet: the younger one's life
    TreeBench m(2, 1);
    m.grow(0, 100);
    m.set.node[1].back = 1; m.set.node[1].back_prob = 100;
    m.set.life = 2;
    m.start();
    m.run_to(3.95);
    CHECK(m.steps() == std::vector<int>({0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1}));
    // a wire back goes to any node: into another branch, onto itself
    TreeBench w(16, 1);
    w.grow(0, 100); w.grow(0, 0); w.grow(2, 100);                              // 0 -> 1, 0 -> 2 (never) -> 3
    w.set.node[1].back = 3; w.set.node[1].back_prob = 100;                     // 1 -> 2
    w.set.node[3].back = 4; w.set.node[3].back_prob = 100;                     // 3 -> 3
    w.set.life = 6;
    w.start();
    w.run_to(3.95);
    CHECK(w.steps() == std::vector<int>({0, 1, 2, 3, 3, 3, 3}));
}

TEST(seq_tree_of_sixteen_nodes_loses_no_note) {
    TreeBench b(4, 4);                                                         // a beat every slot, 15 nodes on the root: 16 notes a slot from the second on
    for (int k = 1; k < SEQ_NODES; k++) b.grow(0, 100);
    b.set.rate = SEQ_RATE_32;
    b.start();
    b.run_to(16.0 - 0.03);
    const int slots = 16 * 8;
    CHECK_EQ(b.on.size(), static_cast<size_t>(slots + 15 * (slots - 1)));
    int late = 0;
    const double block = 2.0 * b.tol();
    for (const On &e : b.on) { const double in = e.beat * 8 - std::floor(e.beat * 8 + 0.5); if (in / 8 > 3 * block) late++; }
    CHECK_EQ(late, 0);                                                         // (a block takes 32 events: the rest of a slot follows in the next ones)
    b.set.run = 0; b.seq.setup(b.set); b.block();
    CHECK_EQ(b.held, 0);
    // ratchets of several nodes at once
    TreeBench r(8, 1);
    r.grow(0, 100); r.grow(0, 100);
    r.chance(1, 100, 2); r.chance(2, 100, 4);
    r.start();
    r.run_to(1.9);
    CHECK_EQ(std::count_if(r.on.begin(), r.on.end(), [](const On &e) { return e.step == 1; }), 2);
    CHECK_EQ(std::count_if(r.on.begin(), r.on.end(), [](const On &e) { return e.step == 2; }), 4);
}

TEST(seq_modes_survive_any_change_while_playing) {
    uint32_t r = 12345;
    auto rnd = [&r](int n) { r = r * 1664525u + 1013904223u; return static_cast<int>((r >> 8) % static_cast<uint32_t>(n)); };
    int bad = 0;
    size_t notes = 0;
    for (int go = 0; go < 60; go++) {
        ModeBench b(1 + rnd(64), 1 + rnd(64), 60 + rnd(180));
        b.start();
        for (int i = 0; i < 20000; i++) {
            if (rnd(60) == 0) {
                SeqSetup &s = b.set;
                switch (rnd(13)) {
                    case 0: s.steps = static_cast<uint8_t>(1 + rnd(64)); break;
                    case 1: s.rate = static_cast<uint8_t>(rnd(SEQ_RATES)); break;
                    case 2: s.dir = static_cast<uint8_t>(rnd(SEQ_DIRS)); break;
                    case 3: s.mode = static_cast<uint8_t>(rnd(SEQ_MODES)); break;
                    case 4: s.way = static_cast<uint8_t>(rnd(2)); break;
                    case 5: s.cross = static_cast<uint8_t>(rnd(40)); s.angle = static_cast<uint8_t>(rnd(40)); break;
                    case 6: s.wall[rnd(SEQ_WALLS)] = seq_wall_t{static_cast<uint8_t>(rnd(16)), static_cast<uint8_t>(rnd(16))}; break;
                    case 7: s.pulse = static_cast<uint8_t>(1 + rnd(64)); break;
                    case 8: s.hits = static_cast<uint8_t>(rnd(65)); break;
                    case 9: s.rot = static_cast<uint8_t>(rnd(64)); break;
                    case 10: case 11: {                                                          // (the tree: any wires, also ones no tree has)
                        const int k = rnd(SEQ_NODES);
                        s.mode = SEQ_MODE_TREE;
                        s.node[k] = seq_node_t{static_cast<uint8_t>(rnd(k + 1)), static_cast<uint8_t>(rnd(2)), static_cast<uint8_t>(rnd(17)), static_cast<uint8_t>(rnd(101))};
                        break;
                    }
                    default: s.bars = static_cast<uint8_t>((1 << rnd(5)) >> 1); s.swing = static_cast<uint8_t>(rnd(51)); break;
                }
                b.seq.setup(s);
            }
            b.block();
            if (b.seq.step() < 0 || b.seq.step() >= kSeqSteps) bad++;
            if (b.held < 0 || b.held > kSeqHeld) bad++;
        }
        notes += b.on.size();
        b.set.run = 0; b.seq.setup(b.set);
        b.block();
        if (b.held != 0) bad++;                                                // nothing left hanging
    }
    CHECK_EQ(bad, 0);
    CHECK(notes > 3000);
}

TEST(seq_modes_of_the_application_reach_the_engine) {
    static uint8_t fast[4u << 20], bulk[4u << 20];
    CHECK_EQ(engine_synth_init(fast, sizeof fast, bulk, sizeof bulk), 0);
    seq_t q;
    seq_init(&q);
    q.bpm = 120;
    CHECK(seq_mode_set(&q, SEQ_MODE_SNAKE));
    seq_set_running(&q, true);
    engine_synth_seq_set(&q);
    engine_synth_set_clock(q.bpm, 1);
    std::vector<int> at;
    int16_t out[2 * kBlock];
    auto run = [&](double s) { for (int i = 0; i < static_cast<int>(s * engine_synth_sample_rate() / kBlock); i++) {
        engine_synth_render(out, kBlock);
        const int p = engine_synth_seq_pos();
        if (p >= 0 && (at.empty() || at.back() != p)) at.push_back(p);
    } };
    run(0.95);                                                                 // 8 steps of 125 ms
    CHECK(at == std::vector<int>({0, 1, 2, 3, 7, 6, 5, 4}));
    CHECK(seq_mode_set(&q, SEQ_MODE_BOUNCE));
    CHECK_EQ(q.steps, 6);
    engine_synth_seq_set(&q);
    at.clear();
    run(4.0);                                                                  // the ball: wall after wall, never the one it left
    CHECK(at.size() >= 6);
    int off = 0;
    for (size_t i = 1; i < at.size(); i++) if (at[i] < 0 || at[i] >= 6) off++;
    CHECK_EQ(off, 0);
    CHECK(engine_synth_seq_nodes() != 0);
    engine_synth_shutdown();
}

// What sounds is what the screen shows: the whole way through the application's model, the bridge and the engine, for every type, with the
// patterns, the types and the notes changed while it plays. After every block the voices held are compared with the steps the screen lights
// (a tree: its lit nodes; the others: the step at the position).
namespace {
struct Shown {
    seq_t q;
    seq_bank_t bank;
    seq_pattern_t pats[SEQ_PATTERNS];
    int16_t out[2 * kBlock];
    int wrong = 0, heard = 0;
    std::string first;
    Shown() {
        seq_init(&q);
        seq_bank_init(&bank, pats, &q);
        q.bpm = 120;
        seq_set_running(&q, true);
    }
    // the notes of the type in use: all different, each type and pattern in a range of its own
    void tune(int low) {
        for (int k = 0; k < q.steps; k++) { std::memset(q.step[k].note, 0, sizeof q.step[k].note); q.step[k].note[0] = static_cast<uint8_t>(low + k); q.step[k].len = 1; }
    }
    void run(double seconds, const char *what) {
        const int blocks = static_cast<int>(seconds * engine_synth_sample_rate() / kBlock);
        for (int i = 0; i < blocks; i++) {
            engine_synth_seq_set(&q);                                          // (as the application: every frame)
            engine_synth_set_clock(q.bpm, 1);
            engine_synth_render(out, kBlock);
            if (i < 100) continue;                                             // (what was held from before the change lets go)
            const int pos = engine_synth_seq_pos();
            const uint32_t nodes = engine_synth_seq_nodes();
            std::set<int> lit;
            for (int k = 0; k < SEQ_MAX_STEPS && pos >= 0; k++) {
                if (q.how.mode == SEQ_MODE_TREE ? (k >= SEQ_NODES || !(nodes >> k & 1u)) : k != pos) continue;
                for (int v = 0; v < SEQ_CHORD; v++) if (q.step[k].note[v]) lit.insert(q.step[k].note[v] + q.transpose);
            }
            uint8_t n[16];
            const int count = engine_synth_voice_notes(n, 16);
            for (int c = 0; c < count; c++) {
                heard++;
                if (lit.count(n[c])) continue;
                if (!wrong++) first = std::string(what) + ": note " + std::to_string(n[c]) + " sounds, step " + std::to_string(pos) + " is lit (its note " +
                                      std::to_string(pos >= 0 ? q.step[pos].note[0] : 0) + ")";
            }
        }
    }
};
}  // namespace

TEST(seq_modes_what_sounds_is_what_is_shown) {
    static uint8_t fast[4u << 20], bulk[4u << 20];
    CHECK_EQ(engine_synth_init(fast, sizeof fast, bulk, sizeof bulk), 0);
    static Shown s;
    static const char *const name[SEQ_MODES] = {"Poly", "Euclid", "Snake", "Bounce", "Tree", "Classic"};
    static const int order[] = {SEQ_MODE_LIST, SEQ_MODE_TREE, SEQ_MODE_BOUNCE, SEQ_MODE_SNAKE, SEQ_MODE_EUCLID, SEQ_MODE_BOUNCE, SEQ_MODE_TREE, SEQ_MODE_LIST, SEQ_MODE_BOUNCE};
    for (int round = 0; round < 2; round++) for (const int m : order) {
        seq_mode_set(&s.q, m);
        if (m == SEQ_MODE_TREE) while (s.q.steps < 7) seq_tree_add(&s.q, s.q.steps / 2);
        s.tune(40 + 12 * (m % 5) + round);
        const int before = s.heard;
        s.run(3.0, name[m]);
        CHECK(s.heard > before);
    }
    // another pattern and back, while it plays
    for (int k : {1, 2, 0, 1}) {
        seq_bank_select(&s.bank, &s.q, k);
        seq_set_running(&s.q, true);
        seq_mode_set(&s.q, k == 1 ? SEQ_MODE_TREE : SEQ_MODE_BOUNCE);
        if (s.q.how.mode == SEQ_MODE_TREE) while (s.q.steps < 5) seq_tree_add(&s.q, 0);
        s.tune(50 + k);
        s.run(2.0, "another pattern");
    }
    if (s.wrong) std::printf("    %s (%d of %d)\n", s.first.c_str(), s.wrong, s.heard);
    CHECK_EQ(s.wrong, 0);
    engine_synth_shutdown();
}
