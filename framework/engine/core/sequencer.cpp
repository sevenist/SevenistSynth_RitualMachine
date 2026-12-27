#include "engine/core/sequencer.h"

namespace sc {

int seq_rate_units(int rate) {
    static const uint8_t units[SEQ_RATES] = {24, 36, 48, 72, 96, 6, 9, 12, 18};
    return units[rate >= 0 && rate < SEQ_RATES ? rate : SEQ_RATE_16];
}

int seq_steps_per_beat(int rate) { return seq_rate_units(rate) / kSeqRateSpan; }

// Step k starts at k * 12 / units beats: whole spans first, then the rest (no overflow however long it runs).
uint64_t seq_slot_time_units(uint64_t base, uint32_t k, int units, int swing) {
    const uint64_t u = static_cast<uint64_t>(units > 0 ? units : 1), span = kSeqRateSpan;
    uint64_t t = base + ((k / u) * span << 32) + (((k % u) * span << 32) / u);
    if (k & 1u) t += (((span << 32) / u) * static_cast<uint64_t>(swing < 0 ? 0 : swing)) / 100;
    return t;
}

uint64_t seq_slot_time(uint64_t base, uint32_t k, int steps_per_beat, int swing) {
    return seq_slot_time_units(base, k, steps_per_beat * kSeqRateSpan, swing);
}

// (StepSeq::run's own arithmetic at that rate: a step due before the middle of the block starts with it)
SeqPos seq_pos_at(const Transport &tr, int frames) {
    SeqPos p;
    p.running = tr.running;
    const uint64_t step = (tr.beat_q32 + tr.inc_q32 * static_cast<uint64_t>(frames / 2)) >> 30;
    const uint64_t f = (tr.beat_q32 + tr.inc_q32 * static_cast<uint64_t>(frames) - (step << 30)) >> 14;
    p.pos_q16 = static_cast<uint32_t>(step % p.steps) << 16 | static_cast<uint32_t>(f > 0xFFFF ? 0xFFFF : f);
    return p;
}

/* ---------------- what the sequencers share ---------------- */

void StepSeq::reset() {
    set_ = SeqSetup{};
    next_set_ = SeqSetup{};
    queued_ = false; played_ = 0; taken_ = 0;
    playing_ = false; first_ = true; rewind_ = false;
    cur_ = 0; bounce_ = 1; heading_ = SEQ_HEAD_RIGHT; rests_ = noted_ = false; live_ = due_ = 0; color_ = 0; beat_slot_ = 0; flight_ = seq_flight_t{}; flown_ = 0; bar_from_ = 0; slot_ = 0; base_ = 0; step_at_ = next_at_ = 0;
    rng_ = 0x2545F491u;
    pos_ = SeqPos{};
    frac_ = 0;
    rec_skip_ = -1; rec_stop_ = rec_on_ = rec_begun_ = false; rec_from_ = rec_to_ = 0;
    halt_ = false; halts_ = 0;
}

void StepSeq::record_pass(int skip, bool stop) {
    rec_skip_ = skip < 0 ? -1 : skip;
    rec_stop_ = stop;
    rec_on_ = rec_begun_ = false;
}

// A pass starts at t, at slot slot_: the recorded one has ended, the one asked for begins.
void StepSeq::pass_start(uint64_t t) {
    rec_on_ = false;
    if (rec_skip_ > 0) { rec_skip_--; return; }
    if (rec_skip_ < 0) return;
    rec_skip_ = -1;
    rec_on_ = rec_begun_ = true;
    rec_from_ = t;
    rec_to_ = slot_time(slot_ + static_cast<uint32_t>(pass_slots()));
}

void StepSeq::setup(const SeqSetup &from) {
    SeqSetup s = from;
    if (s.mode == SEQ_MODE_CLASSIC) { s.mode = SEQ_MODE_LIST; s.dir = SEQ_FORWARD; }     // (its slides are the steps' own)
    if (s.queue == SEQ_UNQUEUE) { queued_ = false; return; }
    if (s.queue == SEQ_QUEUE) { next_set_ = s; queued_ = true; return; }
    if (!s.run) halt_ = false;                          // (the application saw the run end)
    if (playing_ && !first_ && s.rate != set_.rate) {   // another rate while it plays: the next step keeps its time, the new rate counts from it
        base_ = next_at_;
        slot_ = 0;
    }
    set_ = s;
}

int StepSeq::pass_slots() const {
    if (barred()) return set_.bars * 4 * seq_rate_units(set_.rate) / kSeqRateSpan;
    if (set_.mode == SEQ_MODE_BOUNCE) return SEQ_BOARD;                 // (the ball never starts again: a pass is 16 steps)
    if (!pulsed()) return steps();
    return set_.pulse < 1 ? 1 : (set_.pulse > kSeqSteps ? kSeqSteps : set_.pulse);
}

// From the clock, not from a count: a rate, a number of bars or a pattern changed while it plays does not move the pulse off the bar. (The
// swing is left out; the small allowance: a run that goes on from a triplet's time, which is rounded down.)
int StepSeq::bar_slot(uint32_t k) const {
    const uint64_t u = static_cast<uint64_t>(seq_rate_units(set_.rate)), pass = static_cast<uint64_t>(set_.bars) * 4u << 32;
    const uint64_t at = seq_slot_time_units(base_, k, static_cast<int>(u), 0) + (1u << 16) - bar_from_;
    return static_cast<int>((at % pass * u / kSeqRateSpan) >> 32);
}

// A tree, slot by slot: what the nodes of the slot before send on while their beat lives, and the root when the pulse hits. Beats that meet on a
// node are one, and it lives as long as the youngest.
void StepSeq::grow(bool start, bool beat) {
    const int n = steps();
    uint8_t prob[SEQ_NODES];
    for (int k = 0; k < n; k++) prob[k] = static_cast<uint8_t>(chance(k));
    uint8_t left[SEQ_NODES] = {};
    uint32_t to = 0;
    for (int k = 0; k < n && !start; k++) {
        if (!(live_ >> k & 1u)) continue;
        const uint8_t l = set_.life && left_[k] > set_.life ? set_.life : left_[k];     // (a shorter life counts for the beats on their way too)
        if (!l) continue;
        const uint32_t go = seq_tree_go(set_.node, n, k, prob, &rng_);
        const uint8_t after = l == kEndless ? kEndless : static_cast<uint8_t>(l - 1);
        for (int j = 0; j < n; j++) if ((go >> j & 1u) && after > left[j]) left[j] = after;
        to |= go;
    }
    if (beat && rnd() % 100u < prob[0]) { to |= 1u; left[0] = set_.life ? set_.life : kEndless; }
    live_ = due_ = to;
    std::memcpy(left_, left, sizeof left_);
}

// The ball: launched off the middle of the first wall on the run's first slot (and again where its bars start over), then every flight a whole
// number of slots, its speed set by the wall it left (seq_bounce.h). A launch angle changed meanwhile is taken at the next wall.
bool StepSeq::bounce(int at, bool start) {
    seq_box_t box;
    seq_box_make(&box, set_.wall, steps());
    noted_ = true;
    if (start || !flight_.slots || (set_.bars && at == 0)) {            // (no flight yet: the type was chosen while playing)
        angle_ = set_.angle;
        seq_flight(&box, set_.wall, 0, 128, seq_box_launch(&box, 0, angle_), set_.cross, &flight_);
        flown_ = 0;
        cur_ = 0;
        return true;
    }
    if (++flown_ < flight_.slots) return false;                         // in the air
    const int hit = flight_.to_wall < box.n ? flight_.to_wall : box.n - 1;   // (fewer walls than when it left)
    const uint16_t dir = angle_ != set_.angle ? seq_box_launch(&box, hit, set_.angle) : seq_box_mirror(&box, hit, flight_.dir);
    angle_ = set_.angle;
    seq_flight(&box, set_.wall, hit, flight_.to_pos, dir, set_.cross, &flight_);
    flown_ = 0;
    cur_ = hit;
    return true;
}

// Which step plays in slot `at` of the pass (0 = its first).
bool StepSeq::next_step(int at) {
    const int n = steps();
    const bool start = first_;
    first_ = false;
    if (set_.mode != SEQ_MODE_TREE) live_ = due_ = 0;
    switch (set_.mode) {
        case SEQ_MODE_EUCLID:
        case SEQ_MODE_TREE: {
            if (start) { noted_ = false; cur_ = 0; color_ = 0; }
            if (cur_ >= n) cur_ = n - 1;                    // (the pattern got shorter)
            const int len = set_.pulse < 1 ? 1 : (set_.pulse > kSeqSteps ? kSeqSteps : set_.pulse);
            const int hit = seq_pulse_hit(at % len, len, set_.hits, set_.rot);
            if (set_.mode == SEQ_MODE_TREE) { grow(start, hit >= 0); return due_ != 0; }
            beat_slot_ = at % len;
            if (hit < 0) return false;
            cur_ = static_cast<int>(color_++ % static_cast<uint32_t>(n));
            return noted_ = true;
        }
        case SEQ_MODE_SNAKE: {
            if (at == 0 || cur_ >= n) { cur_ = 0; heading_ = SEQ_HEAD_RIGHT; return true; }
            if (set_.way != SEQ_WAY_WANDER) cur_ = seq_tour_at(seq_zigzag(), SEQ_BOARD, n, at);
            else cur_ = seq_wander(cur_, &heading_, n, rnd());
            return true;
        }
        case SEQ_MODE_BOUNCE: return bounce(at, start);
        default: break;
    }
    if (start) {
        bounce_ = 1;
        cur_ = set_.dir == SEQ_REVERSE ? n - 1 : (set_.dir == SEQ_RANDOM ? static_cast<int>(rnd() % static_cast<uint32_t>(n)) : 0);
        return true;
    }
    switch (set_.dir) {
        case SEQ_REVERSE: cur_ = cur_ < 1 || cur_ > n ? n - 1 : cur_ - 1; break;     // (cur_ > n: the pattern got shorter)
        case SEQ_PINGPONG:
            if (n < 2) { cur_ = 0; break; }
            if (cur_ >= n - 1) bounce_ = -1; else if (cur_ <= 0) bounce_ = 1;
            cur_ += bounce_;
            if (cur_ > n - 1) cur_ = n - 1;
            break;
        case SEQ_RANDOM: cur_ = static_cast<int>(rnd() % static_cast<uint32_t>(n)); break;
        default: cur_ = cur_ + 1 >= n ? 0 : cur_ + 1; break;
    }
    return true;
}

// The next step is due at t: which one it is (the direction; the queued pattern when the playing one has played its steps), then it plays.
void StepSeq::step_due(uint64_t t) {
    if (!first_ && (barred() ? bar_slot(slot_) == 0 : played_ >= pass_slots())) {   // the pass is over: again, or on to the queued pattern
        if (rec_on_ && rec_stop_) {                     // ... or the recorded pass ends the run (before a queued pattern is taken)
            rec_on_ = false;
            stop_all();
            playing_ = false;
            halt_ = true;
            halts_++;
            return;
        }
        played_ = 0;
        pass_[id_]++;
        if (queued_) {
            const uint8_t run = set_.run;
            set_ = next_set_;
            set_.run = run;
            set_.queue = SEQ_LIVE;
            take();
            id_ = static_cast<uint8_t>(next_set_.id % kSeqIds);
            queued_ = false;
            taken_ = ((taken_ >> 8) + 1) << 8 | next_set_.id;
            first_ = true;                              // it starts at its first step, its time counted from here
            base_ = t;
            slot_ = 0;
            bar_from_ += (t + (1u << 16) - bar_from_) / (4ull << 32) * (4ull << 32);     // (its bars from the bar line it starts on)
        }
    }
    if (barred()) played_ = bar_slot(slot_);
    if (played_ == 0) pass_start(t);
    rests_ = !next_step(played_++);
    step_at_ = t;
    const uint32_t slot = slot_++;
    next_at_ = slot_time(slot_);
    if (!rests_ && !due_) play(t, slot);                // (a tree's nodes: run() starts them one by one, as the block has room)
}

void StepSeq::run(const Transport &tr, int frames) {
    if (rewind_ && playing_) { stop_all(); playing_ = false; }
    rewind_ = false;
    pos_.rec_start = 0;
    if (halt_) { pos_.running = false; return; }
    if (!tr.running || !set_.run) {
        if (playing_) { stop_all(); playing_ = false; }
        pos_.running = false;
        return;
    }
    if (!playing_) {                                    // a run starts: on the next bar line (beat 0 when the clock starts with it)
        const uint64_t bar = 4ull << 32;
        playing_ = true; first_ = true;
        for (uint32_t &p : pass_) p = 0;
        id_ = static_cast<uint8_t>(set_.id % kSeqIds);
        base_ = bar_from_ = (tr.beat_q32 + bar - 1) / bar * bar;
        slot_ = 0;
        played_ = 0;
        due_ = 0;
    }
    const uint64_t lim = tr.beat_q32 + tr.inc_q32 * static_cast<uint64_t>(frames / 2);   // what is due before the middle of the block starts with it
    while (room()) {
        if (due_) {                                     // the nodes of this slot that have not started yet
            for (cur_ = 0; !(due_ >> cur_ & 1u); cur_++) {}
            due_ &= due_ - 1u;
            play(step_at_, slot_ - 1);
            continue;
        }
        // the earliest thing due: what the pattern still owes, then the next step (in this order when they share an instant)
        uint64_t t_pend = 0;
        const bool pend = pending(&t_pend);
        const uint64_t t_step = slot_time(slot_);
        if (pend && t_pend <= lim && t_pend <= t_step) fire();
        else if (t_step <= lim) step_due(t_step);
        else break;
        if (halt_) { pos_.running = false; return; }
    }
    if (rec_begun_) {                                   // the pass to record began in this block: from its first sample, for its steps
        rec_begun_ = false;
        pos_.rec_start = 1;
        pos_.rec_frames = tr.inc_q32 ? static_cast<uint32_t>((rec_to_ - rec_from_ + tr.inc_q32 / 2) / tr.inc_q32) : 0;
    }
    // where the block ends: the step and how far into it (going backwards the fraction runs down, so a lane that follows it is continuous)
    pos_.running = !first_;
    pos_.steps = static_cast<uint8_t>(steps());
    if (!first_) {
        const uint64_t end = tr.beat_q32 + tr.inc_q32 * static_cast<uint64_t>(frames);
        const uint64_t len = next_at_ > step_at_ ? next_at_ - step_at_ : 1;
        uint64_t f = end > step_at_ ? ((end - step_at_) << 16) / len : 0;
        if (f > 0xFFFF) f = 0xFFFF;
        frac_ = static_cast<uint32_t>(f);
        const bool list = set_.mode == SEQ_MODE_LIST;
        const bool back = list && (set_.dir == SEQ_REVERSE || (set_.dir == SEQ_PINGPONG && bounce_ < 0));
        if (rests_) f = noted_ ? 0xFFFF : 0;                // (between two hits of the pulse: the end of the step it played, where a lane waits)
        pos_.pos_q16 = (static_cast<uint32_t>(cur_) << 16) | static_cast<uint32_t>(back ? 0xFFFF - f : f);
        if (set_.mode == SEQ_MODE_TREE) {                   // several nodes at once: a lane follows the clock, 16 slots around
            pos_.steps = 16;
            pos_.pos_q16 = (slot_ - 1) % 16u << 16 | frac_;
        }
    }
}

/* ---------------- notes ---------------- */

void Sequencer::clear() {
    reset();
    for (SeqStep &s : step_) s = SeqStep{};
    for (SeqStep &s : next_step_) s = SeqStep{};
    for (Held &h : held_) h = Held{};
    for (Ratchet &r : rt_) r = Ratchet{};
}

void Sequencer::chunk(const SeqChunk &c) {
    SeqStep *to = c.queue ? next_step_ : step_;
    for (int i = 0; i < c.count && i < kSeqChunk && c.first + i < kSeqSteps; i++) to[c.first + i] = c.step[i];
}

void Sequencer::take() { for (int i = 0; i < kSeqSteps; i++) step_[i] = next_step_[i]; }

void Sequencer::emit(bool on, int note, int vel, bool slid) {
    if (n_ >= max_) return;
    out_[n_++] = SeqEvent{static_cast<uint8_t>(on ? 1 : 0), static_cast<uint8_t>(note), static_cast<uint8_t>(vel), static_cast<uint8_t>(slid ? 1 : 0)};
}

void Sequencer::stop_all() {
    for (Held &h : held_) {
        if (h.note) emit(false, h.note, 0);
        h = Held{};
    }
    for (Ratchet &r : rt_) r = Ratchet{};
    slid_ = false;
    prev_ok_ = false;
}

// One hit of a step: its notes start, each held until off_at.
void Sequencer::hit(const SeqStep &s, uint64_t off_at, bool slid) {
    for (int k = 0; k < kSeqChord; k++) {
        if (!s.note[k]) continue;
        bool twice = false;
        for (int j = 0; j < k; j++) twice |= s.note[j] == s.note[k];
        if (twice) continue;
        int note = s.note[k] + set_.transpose;
        note = note < 1 ? 1 : (note > 127 ? 127 : note);
        if (slid) {                                                     // the same pitch slid into: it goes on, one long note
            bool tied = false;
            for (int i = 0; i < kSeqHeld && !tied; i++)
                if (held_[i].note == note) { held_[i].off_at = off_at; tied = true; }
            if (tied) continue;
        }
        int slot = -1, first_off = 0;
        for (int i = 0; i < kSeqHeld; i++) {
            if (held_[i].note == note) { emit(false, note, 0); held_[i].note = 0; }      // the same pitch is retriggered
            if (!held_[i].note) { if (slot < 0) slot = i; }
            else if (!held_[first_off].note || held_[i].off_at < held_[first_off].off_at) first_off = i;
        }
        if (slot < 0) { slot = first_off; emit(false, held_[slot].note, 0); }            // all busy: the one that ends first gives way
        held_[slot].note = static_cast<uint8_t>(note);
        held_[slot].off_at = off_at;
        const int vel = s.vel < 1 ? 1 : (s.vel > 127 ? 127 : s.vel);
        emit(true, note, vel, slid);
    }
}

void Sequencer::play(uint64_t t, uint32_t slot) {
    const SeqStep &s = step_[cur_];
    const bool from = slid_;                                             // the step before slid: true only if this one plays
    slid_ = false;
    bool any = false;
    for (int k = 0; k < kSeqChord; k++) any |= s.note[k] != 0;
    if (!any) return;
    const bool prev = prev_ok_;
    prev_ok_ = false;
    if (s.every && !seq_cond_plays(s.every, pass(), prev, fill())) return;
    if (s.prob < 100 && set_.mode != SEQ_MODE_TREE && rnd() % 100u >= s.prob) return;    // (a tree: the wire into the node was drawn)
    prev_ok_ = true;
    const int len = s.len < 1 ? 1 : (s.len > kSeqSteps ? kSeqSteps : s.len);
    const uint64_t gate = len == 1 && s.gate < 4 ? s.gate : 0;
    const uint64_t end = gate ? t + (next_at_ - t) * gate / 4 : slot_time(slot + static_cast<uint32_t>(len));
    if (s.slide) {                                                       // held until just after the next step starts
        slid_ = true;
        hit(s, slot_time(slot + 1) + 1, from);
        return;
    }
    const int r = from || s.ratchet < 1 ? 1 : (s.ratchet > kSeqRatchet ? kSeqRatchet : s.ratchet);
    Ratchet *rt = nullptr;
    for (Ratchet &x : rt_) if (!x.left) { rt = &x; break; }
    if (s.nudge && rt && !from) {                                        // a late step: all its hits wait, as a ratchet's later ones do (the first at t + delay)
        const uint64_t sl = next_at_ - t, dly = sl * static_cast<uint64_t>(s.nudge > kSeqNudgeMax ? kSeqNudgeMax : s.nudge) / 100;
        rt->sub = sl / static_cast<uint64_t>(r);
        rt->left = r;
        rt->step = cur_;
        rt->at = t + dly;
        rt->end = end + dly;
        return;
    }
    if (r == 1 || !rt) { hit(s, end, from); return; }
    rt->sub = (next_at_ - t) / static_cast<uint64_t>(r);
    rt->left = r - 1;
    rt->step = cur_;
    rt->at = t + rt->sub;
    rt->end = end;
    hit(s, gate ? t + rt->sub * gate / 4 : rt->at);
}

// What is owed: a note's end, or a ratchet hit; a note's end first when they share an instant.
bool Sequencer::pending(uint64_t *at) const {
    bool any = false;
    for (int i = 0; i < kSeqHeld; i++)
        if (held_[i].note && (!any || held_[i].off_at < *at)) { *at = held_[i].off_at; any = true; }
    for (const Ratchet &r : rt_) if (r.left && (!any || r.at < *at)) { *at = r.at; any = true; }
    return any;
}

void Sequencer::fire() {
    int h = -1;
    for (int i = 0; i < kSeqHeld; i++)
        if (held_[i].note && (h < 0 || held_[i].off_at < held_[h].off_at)) h = i;
    Ratchet *r = nullptr;
    for (Ratchet &x : rt_) if (x.left && (!r || x.at < r->at)) r = &x;
    if (h >= 0 && (!r || held_[h].off_at <= r->at)) {
        emit(false, held_[h].note, 0);
        held_[h].note = 0;
        return;
    }
    if (!r) return;
    r->left--;
    r->at += r->sub;                                    // (the hit that is due: r->at before this)
    const SeqStep &s = step_[r->step];
    const uint64_t gate = s.len <= 1 && s.gate < 4 ? s.gate : 0;
    hit(s, gate ? r->at - r->sub + r->sub * gate / 4 : (r->left > 0 ? r->at : r->end));
}

int Sequencer::advance(const Transport &tr, int frames, SeqEvent *out, int max) {
    out_ = out; n_ = 0; max_ = max;
    run(tr, frames);
    return n_;
}

/* ---------------- pads ---------------- */

void PadSequencer::clear() {
    reset();
    for (PadHit &h : hit_) h = PadHit{};
    for (PadHit &h : next_hit_) h = PadHit{};
    for (uint8_t &l : lane_) l = 0;
    for (uint8_t &l : next_lane_) l = 0;
    n_hits_ = n_next_ = 0;
    mutes_ = next_mutes_ = said_ = 0;
    for (Held &h : held_) h = Held{};
    for (Ratchet &r : rt_) r = Ratchet{};
}

void PadSequencer::chunk(const PadHitChunk &c) {
    PadHit *to = c.queue ? next_hit_ : hit_;
    for (int i = 0; i < c.count && i < kPadSeqChunk && c.first + i < kPadSeqHits; i++) to[c.first + i] = c.hit[i];
    (c.queue ? n_next_ : n_hits_) = c.total < kPadSeqHits ? c.total : kPadSeqHits;
    (c.queue ? next_mutes_ : mutes_) = c.mutes;
}

void PadSequencer::lanes(const uint8_t *len, bool queue) {
    uint8_t *to = queue ? next_lane_ : lane_;
    for (int p = 0; p < kPadSeqPads; p++) to[p] = len[p] > kSeqSteps ? kSeqSteps : len[p];
}

void PadSequencer::take() {
    for (int i = 0; i < kPadSeqPads; i++) lane_[i] = next_lane_[i];
    for (int i = 0; i < n_next_; i++) hit_[i] = next_hit_[i];
    n_hits_ = n_next_;
    mutes_ = next_mutes_;
    say_mutes(mutes_);                  // (before the taken pattern's first hits)
}

void PadSequencer::emit(int pad, int level, bool release, int pitch) {
    if (n_ >= max_) return;
    out_[n_++] = PadSeqEvent{static_cast<uint8_t>(pad), static_cast<uint8_t>(level), static_cast<uint8_t>(release ? PADSEQ_RELEASE : PADSEQ_PUSH),
                             static_cast<int8_t>(pitch)};
}

void PadSequencer::say_mutes(uint64_t mask) {
    if (mask == said_ || n_ + 8 > max_) return;
    for (int b = 0; b < 8; b++)
        out_[n_++] = PadSeqEvent{static_cast<uint8_t>(b), static_cast<uint8_t>(mask >> (8 * b)), PADSEQ_MUTES, 0};
    said_ = mask;
}

void PadSequencer::stop_all() {
    for (Held &h : held_) {
        if (h.on) emit(h.pad, 0, true);
        h = Held{};
    }
    for (Ratchet &r : rt_) r = Ratchet{};
}

// The pad is let go at off_at (a pad pushed again before that: at the later hit's time).
void PadSequencer::hold(int pad, uint64_t off_at) {
    int slot = -1, first_off = -1;
    for (int i = 0; i < kPadSeqHeld; i++) {
        if (held_[i].on && held_[i].pad == pad) { slot = i; break; }
        if (!held_[i].on) { if (slot < 0) slot = i; }
        else if (first_off < 0 || held_[i].off_at < held_[first_off].off_at) first_off = i;
    }
    if (slot < 0) { slot = first_off; emit(held_[slot].pad, 0, true); }      // all busy: the one that ends first is let go now
    held_[slot].on = 1;
    held_[slot].pad = static_cast<uint8_t>(pad);
    held_[slot].off_at = off_at;
}

int PadSequencer::lane_step(int len, uint32_t slot) {
    if (len < 2) return 0;
    const uint32_t l = static_cast<uint32_t>(len), k = slot % l;
    switch (set_.dir) {
        case SEQ_REVERSE: return static_cast<int>(l - 1 - k);
        case SEQ_PINGPONG: { const uint32_t j = slot % (2 * l - 2); return static_cast<int>(j < l ? j : 2 * l - 2 - j); }
        case SEQ_RANDOM: return static_cast<int>(rnd() % l);
        default: return static_cast<int>(k);
    }
}

void PadSequencer::play(uint64_t t, uint32_t slot) {
    int lane_at[kPadSeqPads];                           // the step each lane of its own length is on (-1: not worked out yet)
    for (int &a : lane_at) a = -1;
    for (int i = 0; i < n_hits_; i++) {
        const PadHit &h = hit_[i];
        int at = cur_;
        if (lane_[h.pad]) {
            if (lane_at[h.pad] < 0) lane_at[h.pad] = lane_step(lane_[h.pad], slot);
            at = lane_at[h.pad];
        }
        if (static_cast<int>(h.step) != at) continue;
        if (h.prob < 10 && rnd() % 10u >= h.prob) continue;
        uint64_t dly = h.nudge ? (next_at_ - t) * static_cast<uint64_t>(h.nudge) * 3u / 100u : 0;     // a late hit: all of its hits wait for the pending list
        Ratchet *free_r = nullptr;
        for (Ratchet &r : rt_) if (!r.left) { free_r = &r; break; }
        if (!free_r && dly) dly = 0;                        // (no free place: it plays on time, once)
        if (!dly) {
            emit(static_cast<int>(h.pad), static_cast<int>(h.level), false, h.pitch);
            hold(static_cast<int>(h.pad), slot_time(slot + h.len + 1u));
            if (!h.ratchet || !free_r) continue;
        }
        Ratchet &r = *free_r;                               // its further hits inside the step
        r.left = static_cast<uint8_t>(h.ratchet + (dly ? 1 : 0));
        r.pad = static_cast<uint8_t>(h.pad);
        r.level = static_cast<uint8_t>(h.level);
        r.pitch = h.pitch;
        r.sub = (next_at_ - t) / (h.ratchet + 1u);
        r.at = t + (dly ? dly : r.sub);
        if (dly) hold(static_cast<int>(h.pad), slot_time(slot + h.len + 1u) + dly);
    }
}

// What is owed: a pad to let go, or a ratchet hit; the release first when they share an instant.
bool PadSequencer::pending(uint64_t *at) const {
    bool any = false;
    for (const Held &h : held_) if (h.on && (!any || h.off_at < *at)) { *at = h.off_at; any = true; }
    for (const Ratchet &r : rt_) if (r.left && (!any || r.at < *at)) { *at = r.at; any = true; }
    return any;
}

void PadSequencer::fire() {
    int h = -1, r = -1;
    for (int i = 0; i < kPadSeqHeld; i++) if (held_[i].on && (h < 0 || held_[i].off_at < held_[h].off_at)) h = i;
    for (int i = 0; i < kPadSeqRatchets; i++) if (rt_[i].left && (r < 0 || rt_[i].at < rt_[r].at)) r = i;
    if (h >= 0 && (r < 0 || held_[h].off_at <= rt_[r].at)) {
        emit(held_[h].pad, 0, true);
        held_[h].on = 0;
        return;
    }
    if (r < 0) return;
    emit(rt_[r].pad, rt_[r].level, false, rt_[r].pitch);
    rt_[r].left--;
    rt_[r].at += rt_[r].sub;
}

int PadSequencer::advance(const Transport &tr, int frames, PadSeqEvent *out, int max) {
    out_ = out; n_ = 0; max_ = max;
    say_mutes(tr.running && set_.run ? mutes_ : 0);
    run(tr, frames);
    return n_;
}

}  // namespace sc
