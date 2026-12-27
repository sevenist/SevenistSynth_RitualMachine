#pragma once
// The step sequencers (ADR-042): a pattern of steps played on the machine clock (Transport, module.h) by the audio thread, so its
// timing does not depend on the control thread. The engine owns two: one plays notes (the synth's: Engine::seq_setup / seq_steps post
// the pattern as commands, its events become notes), one pushes pads (the Pads section's: Engine::pseq_setup / pseq_hits, its events
// go to the Pads module). StepSeq is what they share: the step times, the direction, the queued pattern, the position.
//
// Timing: a step lasts 1 / steps-per-beat of a beat (SeqRate); every second step is late by `swing` % of a step. Step times are
// computed from the step count since the start (no accumulation: it cannot drift against the clock). Like the pads' start on the
// grid, an event sounds in the block nearest to its time (within half a block).
// A run starts when the clock runs and `run` is set: at once when the clock starts with it (beat 0), else on the next bar line.
// So the control thread posts the setup BEFORE it starts the clock.
//
// A queued pattern (several patterns, a chain): the control thread sends the next pattern ahead (its content and a setup with
// `queue` set); the audio thread goes on to it when the playing one has played all its steps, so the change is on time whatever the
// control thread does then. taken() says so (a serial and the queued pattern's id).
//
// A step of notes: up to kSeqChord notes, a gate length in steps (or a quarter, a half, three quarters of one), a velocity, a
// probability, a condition (it plays in pass k of each n of its pattern, counted from the run's start) and a ratchet (1..4 hits inside
// the step: each hit lasts until the next one, the last one until the gate's end; with a gate under a step, each lasts that share). Notes are keyed by number: a pitch that still sounds is
// released before it starts again. At most kSeqHeld notes are held; the one that ends first gives way.
// A pad pattern is a list of hits (a pad on a step, with a level, a probability, a ratchet and a length after which the pad is let
// go: the Pads module stops a Gate or Toggle pad then, a one-shot pad plays on).
//
// Modes (SeqSetup::mode; engine/core/seq_paths.h, ADR-057): the steps in order (a list, in a direction); a Euclidean pulse whose hits take the
// steps in turn (isorhythm: `hits` and `steps` cycle apart, from the run's start); 16 steps as a 4 x 4 board a snake walks over; a ball in a box with a wall a step (seq_bounce.h: the slot of a bounce plays that wall's step); or 16 nodes of a tree the pulse's beats run through, several at once.
// Only which steps play in a slot changes; the slots' times are the same. On the board a pass starts on its first step. The pulse starts again
// every `bars` bars, counted on the clock from where the run started, whatever was changed meanwhile; bars = 0: its slots go on one after the
// other and wander against the bar. What runs through the tree goes on over that.
// What a pass is (the queued pattern, the pass to record): the steps once; the pulse's: its bars, or its slots.
//
// A pass to record (resampling the pattern, record_pass): a pass is the pattern's steps once, from the first step played in it. After
// `skip` whole passes the next one is marked in pos() in the block it starts (rec_start, rec_frames), so a recording begins with its
// first step and lasts exactly its steps. With `stop`, the run ends where that pass ends: its next step does not play, everything held
// is let go, halts() counts it, and it does not start again by itself: a setup with run = 0 (the application saw it stop) clears that.
#include <cstdint>
#include "engine/core/command_queue.h"
#include "engine/core/seq_paths.h"
#include "engine/dsp/config.h"
#include "engine/core/module.h"

namespace sc {

constexpr int kSeqSteps = 64;           // the longest pattern
constexpr int kSeqChord = 4;            // notes of one step
constexpr int kSeqRatchet = 4;          // hits of one step at most
constexpr int kSeqHeld = 16;            // notes held at once
constexpr int kSeqChunk = 16;           // steps per SeqChunk
constexpr int kSeqEvents = 32;          // note events of one block (what does not fit sounds in the next one)
constexpr int kSeqIds = 8;              // the patterns whose passes are counted apart (SeqSetup::id)
constexpr int kSeqNudgeMax = 50;        // the most a step can be late, % of a step
constexpr int kSeqRatchets = 8;         // steps ratcheting at once (a tree's nodes; a ninth plays once)

struct SeqStep {
    uint8_t note[kSeqChord] = {};       // MIDI notes, 0 = none (all 0: a rest)
    uint8_t len = 1;                    // the gate in steps, 1..kSeqSteps
    uint8_t vel = 100;                  // 1..127
    uint8_t prob = 100;                 // the chance in % that the step plays
    uint8_t ratchet = 1;                // 1..kSeqRatchet
    uint8_t gate = 0;                   // with len 1: 1..3 = it is let go after that many quarters of the step (0: after the step)
    uint8_t every = 0;                  // the condition (seq_paths.h: seq_cond_plays; 0: every pass)
    uint8_t nudge = 0;                  // the step is late by this % of a step (0..kSeqNudgeMax): a micro-timing (a lazy snare); not a slide's
    uint8_t slide = 0;                  // 1: it is held into the next step, whose notes are slid into (one voice: no new attack, the pitch
};                                      // glides; several voices: the two overlap; the same pitch: one long note). No ratchet then.

// A rate is how many steps a beat (a stored number: the new ones come after the old). The slow ones are less than one a beat: seq_rate_units
// counts steps in 12 beats (24, 36, 48, 72, 96; 6, 9, 12, 18), so every rate is a whole number of them.
enum SeqRate : uint8_t { SEQ_RATE_8, SEQ_RATE_8T, SEQ_RATE_16, SEQ_RATE_16T, SEQ_RATE_32,
                         SEQ_RATE_2, SEQ_RATE_2T, SEQ_RATE_4, SEQ_RATE_4T, SEQ_RATES };
enum SeqDir : uint8_t { SEQ_FORWARD, SEQ_REVERSE, SEQ_PINGPONG, SEQ_RANDOM, SEQ_DIRS };
int seq_steps_per_beat(int rate);       // (0 for a rate slower than a beat: use seq_rate_units)
constexpr int kSeqRateSpan = 12;        // beats
int seq_rate_units(int rate);           // the steps in kSeqRateSpan beats

struct SeqSetup {
    uint8_t run = 0;                    // 1: it plays while the clock runs
    uint8_t steps = 16;                 // the pattern's length, 1..kSeqSteps
    uint8_t rate = SEQ_RATE_16;
    uint8_t dir = SEQ_FORWARD;
    uint8_t swing = 0;                  // 0..75 % of a step
    int8_t transpose = 0;               // semitones added to every note
    uint8_t queue = 0;                  // SEQ_LIVE: the playing pattern's settings; SEQ_QUEUE: the queued one's (it is now complete); SEQ_UNQUEUE
    uint8_t id = 0;                     // SEQ_QUEUE: the pattern's number: what taken() reports when it becomes the playing one, and whose passes are counted
    uint8_t mode = SEQ_MODE_LIST;       // how the next step is found (seq_paths.h); the others' settings are kept but not used:
    uint8_t way = 0;                    //   SEQ_MODE_SNAKE: SEQ_WAY_*
    uint8_t cross = 8, angle = 22;      //   SEQ_MODE_BOUNCE: the steps a flight across the box takes (x1), the launch angle's code (seq_bounce.h)
    uint8_t pulse = 16, hits = 4, rot = 0;   // SEQ_MODE_EUCLID, _TREE: the slots of the pulse (1..kSeqSteps), its hits, how many slots late ...
    uint8_t bars = 0;                   //   ... and after how many bars it starts again (0: never)
    uint8_t life = 0;                   //   SEQ_MODE_TREE: how many times a beat of the root is sent on before it dies (0: it never does)
    seq_node_t node[SEQ_NODES] = {};    //   ... and the wires of nodes 0 .. steps - 1
    seq_wall_t wall[SEQ_WALLS] = {};    //   SEQ_MODE_BOUNCE: the walls 0 .. steps - 1 (their widths and bounciness)
};
static_assert(sizeof(SeqSetup) <= kCmdBlobMax, "the settings must fit in one command");
enum : uint8_t { SEQ_LIVE, SEQ_QUEUE, SEQ_UNQUEUE };

struct SeqChunk {                       // steps first .. first + count - 1 (one command)
    uint8_t first = 0, count = 0;
    uint8_t queue = 0;                  // 1: of the queued pattern
    SeqStep step[kSeqChunk];
};
static_assert(sizeof(SeqChunk) <= kCmdBlobMax, "a chunk of steps must fit in one command");

struct SeqEvent { uint8_t on, note, vel, slide; };   // slide: a note on that is slid into

// The pads' pattern: its hits, in any order.
constexpr int kPadSeqHits = ENGINE_PADSEQ_HITS;   // hits of one pattern (dsp/config.h; 160 by default)
constexpr int kPadSeqGroups = 8;        // a routed pattern (Engine::pseq_route): pad p is lane p % 8 of group p / 8, one module a group
constexpr int kPadSeqPads = 64;         // the pads of a pattern (a lane each)
constexpr int kPadSeqChunk = 40;        // hits per PadHitChunk
constexpr int kPadSeqHeld = 16;         // pads waiting to be let go
constexpr int kPadSeqRatchets = 8;      // pads ratcheting at once
constexpr int kPadSeqEvents = 160;      // pad events of one block
struct PadHit {                          // 6 bytes
    uint16_t pad     : 6;               // 0..63
    uint16_t step    : 6;               // 0..63
    uint16_t level   : 4;               // 0..15: (level + 1) / 16 of the pad's level
    uint16_t prob    : 4;               // 0..10: the chance in tens of %
    uint16_t ratchet : 2;               // 0..3: 1..4 hits
    uint16_t len     : 6;               // 0..63: let go after 1..64 steps
    uint16_t nudge   : 4;               // 0..15: late by nudge x 3 % of a step (a micro-timing)
    int8_t   pitch;                     // semitones over the pad's own tune
};
struct PadHitChunk {                    // hits first .. first + count - 1 of a pattern of `total` hits (one command)
    uint64_t mutes = 0;                 // the pads silent while this pattern plays (a song's entry), bit p = pad p
    uint8_t first = 0, count = 0, total = 0;
    uint8_t queue = 0;                  // 1: of the queued pattern
    PadHit hit[kPadSeqChunk];
};
static_assert(sizeof(PadHitChunk) <= kCmdBlobMax, "a chunk of hits must fit in one command");
// A push at a level 0..15 (release 0) or the pad let go (1). Or 8 pads' bits of a mask (ADR-067; pad = the byte 0..7, level = its bits):
// the song's mutes (PADSEQ_MUTES, sent by the sequencer as a pattern is taken) or the hand's flips of them (PADSEQ_FLIPS, the application's).
// A note played live across keys (chromatic mode): PADSEQ_NOTE starts the pad `pitch` semitones over its tune like a push of the sequencer,
// PADSEQ_NOTE_OFF lets that note go (the pitch tells which one; a one-shot plays on).
enum { PADSEQ_PUSH, PADSEQ_RELEASE, PADSEQ_MUTES, PADSEQ_FLIPS, PADSEQ_NOTE, PADSEQ_NOTE_OFF };
struct PadSeqEvent { uint8_t pad, level, release; int8_t pitch; };

// The time of step slot k of a run that started at `base` (beats Q32): k steps later, the odd ones late by the swing.
uint64_t seq_slot_time(uint64_t base, uint32_t k, int steps_per_beat, int swing);
uint64_t seq_slot_time_units(uint64_t base, uint32_t k, int units, int swing);   // the same, the rate as seq_rate_units

// Where a pattern of 16 steps of a 16th, forward, that began on beat 0 is at the end of this block of `tr`: computed from the clock's place
// alone, so the clock may jump. What the modules that follow the step sequencer follow in a host (Engine::play_clock).
SeqPos seq_pos_at(const Transport &tr, int frames);

// What the two sequencers share. A subclass holds the pattern and plays it.
class StepSeq {
public:
    virtual ~StepSeq() = default;
    void setup(const SeqSetup &s);                      // [AUDIO]
    void use_fill(const std::atomic<bool> *f) { fill_ = f; }   // [INIT] where the Fill flag is read (the engine's)
    void rewind() { rewind_ = true; }                   // [AUDIO] the clock was started again: the next block starts a new run
    void record_pass(int skip, bool stop);              // [AUDIO] the pass to record (see above); skip < 0: none (a pass being recorded is forgotten)
    uint32_t halts() const { return halts_; }           // how many runs a recorded pass stopped
    const SeqPos &pos() const { return pos_; }
    int step() const { return pos_.running ? cur_ : -1; }   // the step that plays (a tree: the last one it started), -1 when none does
    // A tree: the nodes that play, a bit each. Euclid: the slot of the pulse that plays (its step() is a note of the color, not a place in it).
    uint32_t nodes() const {
        if (!pos_.running) return 0;
        if (set_.mode == SEQ_MODE_BOUNCE) return seq_flight_pack(&flight_, flown_);    // the ball: its flight and how far along it
        return set_.mode == SEQ_MODE_EUCLID ? static_cast<uint32_t>(beat_slot_) : live_;
    }
    uint32_t taken() const { return taken_; }               // (how many queued patterns were taken) << 8 | the last one's id
    uint32_t count() const { return slot_ ? slot_ - 1 : 0; }   // how many steps played before it (it starts again at another rate)
    uint32_t frac() const { return frac_; }                 // how far into it the block ends, 0..0xFFFF (in time: also going backwards)

protected:
    void reset();                                       // stopped, no queue (the subclass clears its pattern)
    void run(const Transport &tr, int frames);          // one block: what is due in it, then the position at its end
    int steps() const {
        const int most = set_.mode == SEQ_MODE_LIST || set_.mode == SEQ_MODE_EUCLID ? kSeqSteps : SEQ_BOARD;
        return set_.steps < 1 ? 1 : (set_.steps > most ? most : set_.steps);
    }
    uint64_t slot_time(uint32_t k) const { return seq_slot_time_units(base_, k, seq_rate_units(set_.rate), set_.swing); }
    uint32_t rnd() { return seq_rnd(&rng_); }

    virtual bool room() const = 0;                      // the block's output can take what one more step or pending event may emit
    virtual bool pending(uint64_t *at) const = 0;       // the earliest thing the pattern still owes (a note's end, a ratchet hit) and its time
    virtual void fire() = 0;                            // ... it happens
    virtual void play(uint64_t t, uint32_t slot) = 0;   // step cur_ starts at t; it is slot `slot` of the run, next_at_ is its end
    virtual void stop_all() = 0;                        // the run ends: everything held is let go
    virtual void take() = 0;                            // the queued pattern's content becomes the playing one's
    virtual int chance(int step) const { (void)step; return 100; }   // a tree: the chance in % of the wire into the node (the root: that a beat starts there)

    uint32_t pass() const { return pass_[id_]; }        // how many passes of the playing pattern this run has played
    bool fill() const { return fill_ && fill_->load(std::memory_order_relaxed); }   // the machine's Fill (the conditions "Fill" / "Not fill")

    SeqSetup set_;
    const std::atomic<bool> *fill_ = nullptr;
    int cur_ = 0;                       // the step that plays
    uint64_t next_at_ = 0;              // its end

private:
    void step_due(uint64_t t);
    bool pulsed() const { return set_.mode == SEQ_MODE_EUCLID || set_.mode == SEQ_MODE_TREE; }
    bool barred() const { return (pulsed() || set_.mode == SEQ_MODE_BOUNCE) && set_.bars; }   // the pass is bars of the clock, not a number of slots
    bool bounce(int at, bool start);                    // the ball, slot by slot: true when it hits a wall (cur_)
    int pass_slots() const;                             // how many slots a pass lasts
    int bar_slot(uint32_t k) const;                     // (barred) which slot of its pass slot k of the run is
    bool next_step(int at);                             // cur_ for slot `at` of the pass (a tree: due_); false: the slot plays nothing
    void grow(bool start, bool beat);                   // a tree: the nodes of this slot
    void pass_start(uint64_t t);

    SeqSetup next_set_;                 // the queued pattern's settings ...
    int rec_skip_ = -1;                 // the pass to record: whole passes to let go before it (-1: none asked) ...
    bool rec_stop_ = false;             // ... the run ends with it
    bool rec_on_ = false;               // it is being played
    bool rec_begun_ = false;            // it began in this block, from rec_from_ to rec_to_ (beats Q32)
    uint64_t rec_from_ = 0, rec_to_ = 0;
    bool halt_ = false;                 // a recorded pass stopped the run: no new run until a setup with run = 0
    uint32_t halts_ = 0;
    bool queued_ = false;               // ... it is complete and waits for the playing one's end
    uint32_t pass_[kSeqIds] = {};
    uint8_t id_ = 0;                    // the playing pattern's number
    int played_ = 0;                    // steps of the playing pattern played in this pass
    uint32_t taken_ = 0;
    bool playing_ = false, first_ = true, rewind_ = false;
    int bounce_ = 1;                    // ping-pong: the way it goes
    int heading_ = SEQ_HEAD_RIGHT;      // the snake's
    bool rests_ = false;                // the pulse does not hit in this slot: cur_ is the last step it played
    bool noted_ = false;                // ... and it has played one in this run
    uint32_t color_ = 0;                // Euclid: the hits of this run so far (each takes the next note: the pulse and the notes cycle apart)
    int beat_slot_ = 0;                 // ... and the pulse's slot that plays
    seq_flight_t flight_{};             // Bounce: the flight the ball is on ...
    int flown_ = 0, angle_ = 0;         // ... its steps done, and the launch angle it has
    uint32_t live_ = 0, due_ = 0;       // a tree: the nodes that play in this slot, those that still have to start
    uint8_t left_[SEQ_NODES] = {};      // ... how many more times the beat of each goes on (kEndless: without end)
    static constexpr uint8_t kEndless = 255;
    uint64_t bar_from_ = 0;             // the bar line the pulse's passes are counted from
    uint32_t slot_ = 0;                 // the slot of the NEXT step
    uint64_t base_ = 0;                 // the beat slot 0 is on
    uint64_t step_at_ = 0;              // the playing step's start
    uint32_t rng_ = 0x2545F491u;
    SeqPos pos_;
    uint32_t frac_ = 0;
};

// The synth's: steps of notes.
class Sequencer : public StepSeq {
public:
    void clear();                                       // [INIT] an empty pattern, stopped
    void chunk(const SeqChunk &c);                      // [AUDIO]
    // [AUDIO] one block: the note events due in it, in order (at most `max`, at least 2 * kSeqChord). Then pos() is where the block ends.
    int advance(const Transport &tr, int frames, SeqEvent *out, int max);

private:
    struct Held { uint8_t note = 0; uint64_t off_at = 0; };
    bool room() const override { return n_ + 2 * kSeqChord <= max_; }
    bool pending(uint64_t *at) const override;
    void fire() override;
    void play(uint64_t t, uint32_t slot) override;
    void stop_all() override;
    void take() override;
    int chance(int step) const override { return step_[step].prob; }
    void emit(bool on, int note, int vel, bool slid = false);
    void hit(const SeqStep &s, uint64_t off_at, bool slid = false);
    bool slid_ = false;                                 // the step before slides into the next one
    bool prev_ok_ = false;                              // the last step with notes played (the condition "Pre")

    SeqStep step_[kSeqSteps];
    SeqStep next_step_[kSeqSteps];      // the queued pattern
    Held held_[kSeqHeld];
    struct Ratchet { int left = 0, step = 0; uint64_t at = 0, sub = 0, end = 0; };   // the hits still to come of a step: the next one's time, their spacing, the last one's end
    Ratchet rt_[kSeqRatchets];
    SeqEvent *out_ = nullptr;
    int n_ = 0, max_ = 0;
};

// The Pads section's: a list of hits.
class PadSequencer : public StepSeq {
public:
    void clear();                                       // [INIT] an empty pattern, stopped
    void chunk(const PadHitChunk &c);                   // [AUDIO]
    // [AUDIO] the lane lengths (kPadSeqPads bytes). A pad with a length L plays step slot % L of the run (backwards, ping-pong or at random with
    // the pattern's direction), so lanes of other lengths drift against each other and against the pattern: polymeter. 0: the pattern's step.
    void lanes(const uint8_t *len, bool queue);
    void say_mutes_again() { said_ = ~0ull; }           // [AUDIO] the pads player may be another one: it is told the mutes again
    // [AUDIO] one block: the pad events due in it, in order (`max` at least kPadSeqEvents: a step may push every pad).
    int advance(const Transport &tr, int frames, PadSeqEvent *out, int max);

private:
    struct Held { uint8_t on = 0, pad = 0; uint64_t off_at = 0; };                           // a pad to let go
    struct Ratchet { uint8_t left = 0, pad = 0, level = 0; int8_t pitch = 0; uint64_t at = 0, sub = 0; };       // hits still to come inside the step
    bool room() const override { return n_ + 128 <= max_; }       // (a step: a push per pad, and as many pads let go early)
    bool pending(uint64_t *at) const override;
    void fire() override;
    void play(uint64_t t, uint32_t slot) override;
    void stop_all() override;
    void take() override;
    void emit(int pad, int level, bool release, int pitch = 0);
    void say_mutes(uint64_t mask);      // the mask's 8 events, when it is not the one said last
    void hold(int pad, uint64_t off_at);
    int lane_step(int len, uint32_t slot);               // the step a lane of `len` steps is on in slot `slot`

    PadHit hit_[kPadSeqHits];
    PadHit next_hit_[kPadSeqHits];      // the queued pattern
    uint8_t lane_[kPadSeqPads] = {}, next_lane_[kPadSeqPads] = {};
    int n_hits_ = 0, n_next_ = 0;
    uint64_t mutes_ = 0, next_mutes_ = 0, said_ = 0;
    Held held_[kPadSeqHeld];
    Ratchet rt_[kPadSeqRatchets];
    PadSeqEvent *out_ = nullptr;
    int n_ = 0, max_ = 0;
};

}  // namespace sc
