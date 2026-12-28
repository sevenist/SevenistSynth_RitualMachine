#pragma once
// The recording tap (ADR-041: capture / resampling). The audio thread hands it every block the master output receives (before the
// volume), mixed to mono; another thread takes the frames and writes them where they go (the card: platform/engine/capture_job.cpp).
// One producer, one consumer, no lock: a ring of frames between them. When the consumer is too slow the ring fills and the frames that
// do not fit are lost (counted in dropped()).
//
// Armed, the tap waits: for the next bar line of the running clock (to the sample), or for the first block louder than a threshold, or
// for nothing. Recording, it stops by itself after `limit` frames when there is one (a number of bars), else at stop().
// Armed for the step sequencer (arm_seq), it waits for the pass the sequencer marks (SeqPos::rec_start) and records its rec_frames;
// with a tail it goes on after them until the sound has stayed under a threshold for a while (or for `tail_max` frames at most).
// Armed for a pass of a loop on the clock (arm_loop, an overdub), it records from the loop's next start to the one after, and takes the
// output's monitor input too (the loop itself, which other recordings leave out). What is played over it fades in and out over 5 ms at
// the two ends: it is cut there, and the loop would click.
#include <atomic>
#include <cstdint>
#include "engine/core/module.h"

namespace sc {

class CaptureTap {
public:
    enum State : int { Idle, Armed, Recording, Done };

    // [control thread, Idle] the ring: `frames` a power of two.
    void set_buffer(q15 *buf, uint32_t frames) { buf_ = buf; mask_ = frames - 1; }
    // [control thread, Idle] threshold: q15 peak that starts the recording (0 = at once); at_bar: with the clock running, the next
    // bar line starts it instead; limit: frames to record (0 = until stop()); wait_clock: nothing until the clock runs (armed before a
    // run is started, so the recording begins with its first bar).
    void arm(q15 threshold, bool at_bar, uint32_t limit, bool wait_clock = false);
    // [control thread, Idle] the sequencer's marked pass: its frames, then (tail_max > 0) on until `tail_quiet` frames in a row stayed
    // under `tail_threshold`, `tail_max` frames after the pass at most.
    void arm_seq(q15 tail_threshold, uint32_t tail_quiet, uint32_t tail_max);
    // [control thread, Idle] one pass of a loop of `len` beats (Q32) that starts at the clock's multiples of it. The clock stopping ends it.
    void arm_loop(uint64_t len);
    bool mixes() const { return at_loop_; }             // [audio thread] the pass has the monitor in it: the output feeds it, whatever feeds the others
    void stop();                                        // [control] Recording -> Done (the ring is still to be emptied), Armed -> Done
    void reset();                                       // [control, once the consumer is done] -> Idle, the ring empty
    void feed(const q15 *l, const q15 *r, int n, const Transport *t, const SeqPos *seq = nullptr, const q15 *monitor = nullptr);   // [audio thread]
    uint32_t take(q15 *dst, uint32_t max);              // [consumer] up to max frames: how many came

    State state() const { return static_cast<State>(state_.load(std::memory_order_acquire)); }
    uint32_t waiting() const { return w_.load(std::memory_order_acquire) - r_.load(std::memory_order_acquire); }   // frames in the ring
    uint32_t frames() const { return time_.load(std::memory_order_relaxed); }      // recorded so far (the lost ones too)
    uint32_t dropped() const { return dropped_.load(std::memory_order_relaxed); }
    uint32_t peak() const { return peak_.load(std::memory_order_relaxed); }        // the most frames that have waited in the ring since arm
    uint32_t size() const { return buf_ ? mask_ + 1 : 0; }                         // the ring's frames

private:
    q15 *buf_ = nullptr;
    uint32_t mask_ = 0;
    std::atomic<uint32_t> w_{0}, r_{0};                 // frames written / taken since arm (the ring index is the value & mask_)
    std::atomic<int> state_{Idle};
    std::atomic<uint32_t> time_{0}, dropped_{0}, peak_{0};
    q15 threshold_ = 0;
    bool at_bar_ = false, wait_clock_ = false;
    uint32_t limit_ = 0;
    bool at_seq_ = false, at_loop_ = false;
    uint64_t loop_ = 0, loop_end_ = 0;                  // a loop's pass: its length, where it ends (beats, Q32)
    q15 tail_threshold_ = 0;
    uint32_t tail_quiet_ = 0, tail_max_ = 0, quiet_ = 0;
};

CaptureTap &capture_tap();                              // the one tap (the master output feeds it)

}  // namespace sc
