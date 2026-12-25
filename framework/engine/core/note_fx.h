#pragma once
// The note stage, the "play mode" (2026-12-23): between the notes that are played (the keys, MIDI, the plugin host's notes, and the step
// sequencer's when `seq` is on) and the voices. It changes which notes the voices get, and when:
//   Off    the notes as they come (the scale snap may still move them);
//   Arp    the held notes one after the other on the machine clock: Up, Down, Up / Down, Random, As played, Chords; over 1..4 octaves,
//          at a rate, with a gate length, a swing and a latch (the notes stay when the keys are let go, until a new chord);
//   Chord  one key plays a chord: one of the 14 chords of the sequencer's step entry (seq.c), or a triad / seventh of the key's scale;
//   Harm   the key plus one or two more notes at intervals: semitones, or steps of the key's scale;
//   Delay  the key, then echoes of it at a rate, each quieter.
// The scale snap is apart from the modes: with Snap on, a note out of the key moves to the nearest note in it (or the one below, or above),
// whatever the mode. The key (scale mask + root) also gives the Harm steps and the diatonic chords their notes, snap or not.
//
// Threads: setup() / note_on() / note_off() / all_off() / advance() are the audio thread's (the engine calls them from its command drain
// and from render()). The stage never allocates. Its events (notes on and off for the voices) wait in a small queue and leave in advance(),
// at most `max` a block; the rest leave in the next one.
//
// Time: the arp's steps and the echoes follow the machine clock when it runs (so they stay on the beat with the sequencers), else a clock of
// the stage's own at the same tempo, so the keys arp with the transport stopped. The first note of a chord of keys sounds at once;
// the grid carries on from the next step. An event sounds in the block that holds its time (like the sequencers').
#include <cstdint>
#include "engine/core/module.h"
#include "engine/core/sequencer.h"

namespace sc {

enum NfxMode : uint8_t { NFX_OFF, NFX_ARP, NFX_CHORD, NFX_HARM, NFX_DELAY, NFX_MODES };
enum NfxPattern : uint8_t { NFX_UP, NFX_DOWN, NFX_UPDOWN, NFX_RANDOM, NFX_PLAYED, NFX_CHORDS, NFX_PATTERNS };
enum NfxSnap : uint8_t { NFX_SNAP_OFF, NFX_SNAP_NEAREST, NFX_SNAP_DOWN, NFX_SNAP_UP, NFX_SNAPS };

constexpr int kNfxChordTypes = 16;       // 0..13: the step entry's chords (seq.c, same order); 14: a triad of the key's scale; 15: its seventh
constexpr int kNfxChordDiatonic = 14;
constexpr int kNfxHeld = 16;             // keys held at once
constexpr int kNfxOut = 4;               // notes one key plays (a chord, a harmony)
constexpr int kNfxEchoes = 16;           // echoes waiting
constexpr int kNfxQueue = 128;           // events waiting (all held keys' chords, the echoes and the arp let go at once)
constexpr int kNfxMaxOctaves = 4;
constexpr int kNfxMaxRepeats = 8;

struct NoteFxSetup {
    uint8_t mode = NFX_OFF;
    uint8_t seq = 0;                     // 1: the step sequencer's notes go through the stage too
    uint8_t snap = NFX_SNAP_OFF;         // NfxSnap
    uint8_t root = 0;                    // 0 C .. 11 B
    uint16_t scale = 0xFFF;              // the key: a bit a semitone above the root (bit 0 = the root); 0xFFF = every note (the steps then
                                         // count in a C major scale: Harm in key, the diatonic chords)
    uint8_t rate = SEQ_RATE_16;      // SeqRate (sequencer.h: 8th .. 32nd, triplets, and the slow ones: half, quarter)
    uint8_t gate = 70;                   // a note's length, % of its step (5..100): the arp's and the echoes'
    // Arp
    uint8_t pattern = NFX_UP;
    uint8_t octaves = 1;                 // 1..4
    uint8_t swing = 0;                   // 0..75 % of a step, every second step late
    uint8_t latch = 0;
    // Chord
    uint8_t chord = 0;                   // 0 .. kNfxChordTypes - 1
    uint8_t inversion = 0;               // 0..3 (as the step entry's: the lowest notes go up an octave)
    // Harm
    int8_t h1 = 4, h2 = 7;               // the two added notes: semitones (-24..24), or steps of the key (-7..7) with h_key; 0 = none
    uint8_t h_key = 0;
    // Delay
    uint8_t repeats = 3;                 // 1..kNfxMaxRepeats
    uint8_t decay = 30;                  // % of the velocity lost at each repeat
};

struct NfxEvent {
    uint8_t note = 0, vel = 0;
    uint8_t on = 0;
    uint8_t sink = 0;                    // 1: a note the machine made on its own clock (an arp note, an echo, the sequencer's): MIDI OUT's
};

class NoteFx {
public:
    void clear();                        // everything forgotten, no event (the voices were cleared)
    void setup(const NoteFxSetup &s);    // a change of mode or snap lets go of what sounds; the other values do not
    const NoteFxSetup &set() const { return set_; }
    bool active() const { return set_.mode != NFX_OFF || set_.snap != NFX_SNAP_OFF; }     // notes go through it
    bool takes_seq() const { return active() && set_.seq != 0; }
    bool pending() const { return qn_ > 0; }

    void note_on(int note, int velocity127, bool from_seq = false);
    void note_off(int note);
    // The events of this block (the queue, then what the clock brings): returns how many were written to out.
    int advance(const Transport &tr, int frames, NfxEvent *out, int max);

    // Pure helpers (also for the tests and the application's screens).
    static int snap_note(int note, int root, uint16_t scale, int snap);
    static bool in_key(int note, int root, uint16_t scale);
    static int key_step(int note, int steps, int root, uint16_t scale);        // `steps` notes of the key up (or down) from note
    static int chord_notes(int note, int type, int inversion, int root, uint16_t scale, uint8_t out[kNfxOut]);   // how many

private:
    struct Held {
        bool used = false, down = false;
        uint8_t in = 0, note = 0, vel = 100;
        uint32_t order = 0;
        uint8_t outs[kNfxOut] = {};
        uint8_t nout = 0;
        bool sink = false;
    };
    struct Echo { bool used = false, on_sent = false; uint8_t note = 0, vel = 0; uint64_t t_on = 0, t_off = 0; };

    void push(int note, int vel, bool on, bool sink);
    int find_in(int in) const;
    bool out_used_by_other(int note, int except) const;
    void release_outs(Held &h);
    void drop(int idx);
    void release_all();
    void start_pass(Held &h, int note, int vel, bool from_seq);
    void pass_notes(int note, uint8_t out[kNfxOut], int *n) const;
    int sorted_held(uint8_t *notes, uint8_t *vels, bool played_order) const;
    void fire(uint64_t t);
    void arp_off();
    uint64_t step_len() const;
    uint64_t slot_time(uint32_t k) const;
    uint32_t first_slot_after(uint64_t t) const;
    uint32_t rand();

    NoteFxSetup set_;
    Held held_[kNfxHeld];
    uint32_t order_ = 0;
    NfxEvent q_[kNfxQueue];
    int qn_ = 0;
    Echo echo_[kNfxEchoes];
    // the arp
    uint8_t cur_[kNfxHeld] = {};
    int ncur_ = 0;
    uint64_t off_t_ = 0;
    uint32_t next_k_ = 0, idx_ = 0, last_j_ = 0xFFFFFFFFu;
    bool arm_now_ = false;
    // the clock
    uint64_t free_ = 0, pos_ = 0;
    bool tl_run_ = false, tl_known_ = false;
    uint32_t rng_ = 0x9E3779B9u;
    void relock();
};

}  // namespace sc
