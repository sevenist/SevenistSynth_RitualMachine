#include "engine/sampler/capture.h"

namespace sc {

CaptureTap &capture_tap() {
    static CaptureTap tap;
    return tap;
}

void CaptureTap::arm(q15 threshold, bool at_bar, uint32_t limit, bool wait_clock) {
    if (!buf_ || state() != Idle) return;
    wait_clock_ = wait_clock;
    threshold_ = threshold;
    at_bar_ = at_bar;
    limit_ = limit;
    at_seq_ = at_loop_ = false;
    tail_max_ = 0;
    w_.store(0); r_.store(0);
    time_.store(0); dropped_.store(0); peak_.store(0);
    state_.store(Armed, std::memory_order_release);
}

void CaptureTap::arm_seq(q15 tail_threshold, uint32_t tail_quiet, uint32_t tail_max) {
    if (!buf_ || state() != Idle) return;
    threshold_ = 0;
    at_bar_ = false;
    wait_clock_ = false;
    limit_ = 0;
    at_seq_ = true;
    at_loop_ = false;
    tail_threshold_ = tail_threshold;
    tail_quiet_ = tail_quiet;
    tail_max_ = tail_max;
    quiet_ = 0;
    w_.store(0); r_.store(0);
    time_.store(0); dropped_.store(0); peak_.store(0);
    state_.store(Armed, std::memory_order_release);
}

void CaptureTap::arm_loop(uint64_t len) {
    if (!buf_ || !len || state() != Idle) return;
    at_seq_ = at_bar_ = wait_clock_ = false;
    at_loop_ = true;
    loop_ = len;
    threshold_ = 0;
    limit_ = tail_max_ = 0;
    w_.store(0); r_.store(0);
    time_.store(0); dropped_.store(0); peak_.store(0);
    state_.store(Armed, std::memory_order_release);
}

void CaptureTap::stop() {
    int s = state_.load();
    while ((s == Armed || s == Recording) && !state_.compare_exchange_weak(s, Done)) {}
}

void CaptureTap::reset() {
    state_.store(Idle, std::memory_order_release);
    w_.store(0); r_.store(0);
}

void CaptureTap::feed(const q15 *l, const q15 *r, int n, const Transport *t, const SeqPos *seq, const q15 *monitor) {
    int s = state_.load(std::memory_order_acquire);
    if (s != Armed && s != Recording) return;
    int from = 0;
    if (s == Armed) {
        if (at_loop_) {                                                       // the loop's start at or after this block's
            if (!t || !t->running) return;
            const uint64_t start = (t->beat_q32 + loop_ - 1) / loop_ * loop_;
            from = t->sample_at(start, n);
            if (from >= n) return;
            loop_end_ = start + loop_;
        } else if (at_seq_) {                                                        // the sequencer's marked pass: from this block's start
            if (!seq || !seq->rec_start || !seq->rec_frames) return;
            limit_ = seq->rec_frames;
        } else if (wait_clock_ && !(t && t->running)) {
            return;
        } else if (at_bar_ && t && t->running) {                                     // the bar line at or after this block's start
            const uint64_t bar = 4ull << 32;
            from = t->sample_at((t->beat_q32 + bar - 1) / bar * bar, n);
            if (from >= n) return;
        } else if (threshold_ > 0) {
            int32_t peak = 0;
            for (int i = 0; i < n; i++) {
                const int32_t a = l[i] < 0 ? -l[i] : l[i], b = r[i] < 0 ? -r[i] : r[i];
                if (a > peak) peak = a;
                if (b > peak) peak = b;
            }
            if (peak < threshold_) return;
        }
        if (!state_.compare_exchange_strong(s, Recording)) return;           // (stopped meanwhile)
    }
    uint32_t k = static_cast<uint32_t>(n - from);
    const uint32_t done = time_.load(std::memory_order_relaxed);
    const uint32_t cap = limit_ ? limit_ + tail_max_ : 0;                     // (with a tail: the pass, then the tail at most)
    if (cap && done + k > cap) k = cap - done;
    bool over = false;                                                        // a loop's pass: it ends in this block
    if (at_loop_) {
        const int to = t && t->running ? t->sample_at(loop_end_, n) : 0;      // (the clock stopped: it ends here)
        over = to < n;
        k = to > from ? static_cast<uint32_t>(to - from) : 0;
    }
    const uint32_t w = w_.load(std::memory_order_relaxed), room = mask_ + 1 - (w - r_.load(std::memory_order_acquire));
    const uint32_t fit = k < room ? k : room;
    if (at_loop_) {
        constexpr uint64_t fade = kSampleRate / 200;
        const uint64_t left = k ? (loop_end_ - (t->beat_q32 + static_cast<uint64_t>(from) * t->inc_q32)) / t->inc_q32 : 0;   // to its end, in samples
        for (uint32_t i = 0; i < fit; i++) {
            int32_t x = (static_cast<int32_t>(l[from + i]) + r[from + i]) >> 1;
            const uint64_t in = done + i, out = left > i ? left - i : 0, g = in < out ? in : out;
            if (g < fade) x = x * static_cast<int32_t>(g) / static_cast<int32_t>(fade);
            buf_[(w + i) & mask_] = sat16(x + (monitor ? monitor[from + i] : 0));
        }
    } else
        for (uint32_t i = 0; i < fit; i++) buf_[(w + i) & mask_] = static_cast<q15>((static_cast<int32_t>(l[from + i]) + r[from + i]) >> 1);
    w_.store(w + fit, std::memory_order_release);
    const uint32_t held = mask_ + 1 - room + fit;
    if (held > peak_.load(std::memory_order_relaxed)) peak_.store(held, std::memory_order_relaxed);
    if (fit < k) dropped_.fetch_add(k - fit, std::memory_order_relaxed);
    time_.store(done + k, std::memory_order_relaxed);
    bool end = over || (cap && done + k >= cap);
    if (!end && tail_max_ && done + k > limit_) {                             // the tail: on until it has been quiet for a while
        int32_t peak = 0;
        for (uint32_t i = 0; i < k; i++) {
            const int32_t a = l[from + i] < 0 ? -l[from + i] : l[from + i], b = r[from + i] < 0 ? -r[from + i] : r[from + i];
            if (a > peak) peak = a;
            if (b > peak) peak = b;
        }
        quiet_ = peak < tail_threshold_ ? quiet_ + k : 0;
        end = quiet_ >= tail_quiet_;
    }
    if (end) { int rec = Recording; state_.compare_exchange_strong(rec, Done); }
}

uint32_t CaptureTap::take(q15 *dst, uint32_t max) {
    const uint32_t r = r_.load(std::memory_order_relaxed), have = w_.load(std::memory_order_acquire) - r;
    const uint32_t k = have < max ? have : max;
    for (uint32_t i = 0; i < k; i++) dst[i] = buf_[(r + i) & mask_];
    r_.store(r + k, std::memory_order_release);
    return k;
}

}  // namespace sc
