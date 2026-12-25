#include "engine/core/note_fx.h"
#include <cstring>
#include "engine/core/sequencer.h"

namespace sc {

namespace {

constexpr uint16_t kMajor = 0xAB5;          // the scale the steps count in when the key is "every note" (C major)

struct ChordDef { uint8_t n, iv[4]; };
// The step entry's chords (apps/ritual_machine/src/core/seq.c, same order; a test holds the two together).
const ChordDef kChords[14] = {
    {3, {0, 4, 7, 0}},  {3, {0, 3, 7, 0}},  {3, {0, 3, 6, 0}},  {3, {0, 4, 8, 0}},
    {3, {0, 2, 7, 0}},  {3, {0, 5, 7, 0}},  {2, {0, 7, 0, 0}},  {4, {0, 4, 7, 9}},
    {4, {0, 3, 7, 9}},  {4, {0, 4, 7, 10}}, {4, {0, 4, 7, 11}}, {4, {0, 3, 7, 10}},
    {4, {0, 3, 6, 10}}, {4, {0, 3, 6, 9}},
};

int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

}  // namespace

/* ---------------- the key ---------------- */

bool NoteFx::in_key(int note, int root, uint16_t scale) {
    const unsigned mask = scale ? scale : 0xFFFu;
    const int pc = ((note - root) % 12 + 12) % 12;
    return (mask >> pc & 1u) != 0;
}

int NoteFx::snap_note(int note, int root, uint16_t scale, int snap) {
    if (snap == NFX_SNAP_OFF || in_key(note, root, scale)) return note;
    for (int d = 1; d <= 11; d++) {
        const int lo = note - d, hi = note + d;
        const bool l = lo >= 0 && in_key(lo, root, scale), h = hi <= 127 && in_key(hi, root, scale);
        if (snap == NFX_SNAP_UP) { if (h) return hi; }
        else if (snap == NFX_SNAP_DOWN) { if (l) return lo; }
        else if (l) return lo;                                  // nearest; a tie goes down
        else if (h) return hi;
    }
    return note;
}

int NoteFx::key_step(int note, int steps, int root, uint16_t scale) {
    if (scale == 0 || scale == 0xFFF) { scale = kMajor; root = 0; }
    const int dir = steps < 0 ? -1 : 1;
    int n = note, count = 0;
    while (count < (steps < 0 ? -steps : steps)) {
        n += dir;
        if (n < 0 || n > 127) return clampi(n, 0, 127);
        if (in_key(n, root, scale)) count++;
    }
    return n;
}

int NoteFx::chord_notes(int note, int type, int inversion, int root, uint16_t scale, uint8_t out[kNfxOut]) {
    const int t = clampi(type, 0, kNfxChordTypes - 1);
    int b[kNfxOut] = {0, 0, 0, 0}, n;
    if (t < kNfxChordDiatonic) {
        n = kChords[t].n;
        for (int k = 0; k < n; k++) b[k] = note + kChords[t].iv[k];
    } else {
        n = t == kNfxChordDiatonic ? 3 : 4;
        for (int k = 0; k < n; k++) b[k] = key_step(note, 2 * k, root, scale);
    }
    int v[kNfxOut] = {0, 0, 0, 0};
    const int i0 = ((inversion % n) + n) % n;
    for (int k = 0; k < n; k++) v[k] = b[(k + i0) % n] + (k + i0 >= n ? 12 : 0);
    while (v[n - 1] > 127) for (int k = 0; k < n; k++) v[k] -= 12;
    while (v[0] < 0) for (int k = 0; k < n; k++) v[k] += 12;
    for (int k = 0; k < kNfxOut; k++) out[k] = static_cast<uint8_t>(k < n ? v[k] : 0);
    return n;
}

/* ---------------- state ---------------- */

void NoteFx::clear() {
    for (auto &h : held_) h = Held{};
    for (auto &e : echo_) e = Echo{};
    qn_ = 0; ncur_ = 0; off_t_ = 0; next_k_ = 0; idx_ = 0; last_j_ = 0xFFFFFFFFu;
    arm_now_ = false; order_ = 0; tl_known_ = false; pos_ = free_ = 0;
}

void NoteFx::setup(const NoteFxSetup &from) {
    NoteFxSetup s = from;
    s.mode = static_cast<uint8_t>(s.mode % NFX_MODES);
    s.snap = static_cast<uint8_t>(s.snap % NFX_SNAPS);
    s.root = static_cast<uint8_t>(s.root % 12);
    s.scale = static_cast<uint16_t>((s.scale & 0xFFF) ? (s.scale & 0xFFF) : 0xFFF);
    s.rate = static_cast<uint8_t>(s.rate < SEQ_RATES ? s.rate : SEQ_RATE_16);
    s.gate = static_cast<uint8_t>(clampi(s.gate, 5, 100));
    s.pattern = static_cast<uint8_t>(s.pattern % NFX_PATTERNS);
    s.octaves = static_cast<uint8_t>(clampi(s.octaves, 1, kNfxMaxOctaves));
    s.swing = static_cast<uint8_t>(clampi(s.swing, 0, 75));
    s.latch = s.latch ? 1 : 0;
    s.chord = static_cast<uint8_t>(s.chord % kNfxChordTypes);
    s.inversion = static_cast<uint8_t>(s.inversion & 3);
    s.h1 = static_cast<int8_t>(clampi(s.h1, -24, 24));
    s.h2 = static_cast<int8_t>(clampi(s.h2, -24, 24));
    s.repeats = static_cast<uint8_t>(clampi(s.repeats, 1, kNfxMaxRepeats));
    s.decay = static_cast<uint8_t>(clampi(s.decay, 0, 90));
    bool any_down = false;
    for (const auto &h : held_) if (h.used && h.down) any_down = true;
    // (seq too: a sequencer note that is sounding would get its note-off on the other path, and its chord would hang)
    if (s.mode != set_.mode || s.snap != set_.snap || s.seq != set_.seq || (set_.latch && !s.latch && !any_down)) release_all();
    else if (set_.latch && !s.latch) {                          // latch off with keys still down: the latched ones let go
        for (int i = 0; i < kNfxHeld; i++) if (held_[i].used && !held_[i].down) drop(i);
    }
    set_ = s;
}

void NoteFx::push(int note, int vel, bool on, bool sink) {
    if (qn_ >= kNfxQueue) return;
    NfxEvent &e = q_[qn_++];
    e.note = static_cast<uint8_t>(clampi(note, 0, 127));
    e.vel = static_cast<uint8_t>(clampi(vel, 1, 127));
    e.on = on ? 1 : 0;
    e.sink = sink ? 1 : 0;
}

int NoteFx::find_in(int in) const {
    for (int i = 0; i < kNfxHeld; i++) if (held_[i].used && held_[i].in == in) return i;
    return -1;
}

bool NoteFx::out_used_by_other(int note, int except) const {
    for (int i = 0; i < kNfxHeld; i++) {
        if (i == except || !held_[i].used) continue;
        for (int k = 0; k < held_[i].nout; k++) if (held_[i].outs[k] == note) return true;
    }
    return false;
}

void NoteFx::release_outs(Held &h) {
    const int self = static_cast<int>(&h - held_);
    for (int k = 0; k < h.nout; k++)
        if (!out_used_by_other(h.outs[k], self)) push(h.outs[k], 64, false, h.sink);
    h.nout = 0;
}

void NoteFx::drop(int idx) { held_[idx] = Held{}; }

void NoteFx::arp_off() {
    for (int k = 0; k < ncur_; k++) push(cur_[k], 64, false, true);
    ncur_ = 0;
}

void NoteFx::release_all() {
    for (int i = 0; i < kNfxHeld; i++) if (held_[i].used) { release_outs(held_[i]); drop(i); }
    arp_off();
    for (auto &e : echo_) { if (e.used && e.on_sent) push(e.note, 64, false, true); e = Echo{}; }
    arm_now_ = false;
    idx_ = 0;
    last_j_ = 0xFFFFFFFFu;
}

void NoteFx::relock() {                       // the clock the stage follows changed (the transport started, stopped or jumped back)
    arp_off();
    for (auto &e : echo_) { if (e.used && e.on_sent) push(e.note, 64, false, true); e = Echo{}; }
    bool any = false;
    for (const auto &h : held_) if (h.used) any = true;
    arm_now_ = any && set_.mode == NFX_ARP;
}

/* ---------------- the notes played ---------------- */

uint64_t NoteFx::step_len() const { return (static_cast<uint64_t>(kSeqRateSpan) << 32) / static_cast<uint64_t>(seq_rate_units(set_.rate)); }
uint64_t NoteFx::slot_time(uint32_t k) const { return seq_slot_time_units(0, k, seq_rate_units(set_.rate), set_.swing); }

uint32_t NoteFx::first_slot_after(uint64_t t) const {
    const uint64_t u = static_cast<uint64_t>(seq_rate_units(set_.rate));
    uint32_t k = static_cast<uint32_t>(((t >> 16) * u / kSeqRateSpan) >> 16);
    k = k > 1 ? k - 2 : 0;
    while (slot_time(k) <= t) k++;
    return k;
}

uint32_t NoteFx::rand() {
    rng_ ^= rng_ << 13; rng_ ^= rng_ >> 17; rng_ ^= rng_ << 5;
    return rng_;
}

void NoteFx::pass_notes(int n, uint8_t out[kNfxOut], int *count) const {
    int c = 0;
    out[c++] = static_cast<uint8_t>(clampi(n, 0, 127));
    if (set_.mode == NFX_CHORD) {
        c = chord_notes(n, set_.chord, set_.inversion, set_.root, set_.scale, out);
    } else if (set_.mode == NFX_HARM) {
        const int h[2] = {set_.h1, set_.h2};
        for (int k = 0; k < 2; k++) {
            if (!h[k]) continue;
            const int x = clampi(set_.h_key ? key_step(n, h[k], set_.root, set_.scale) : n + h[k], 0, 127);
            bool dup = false;
            for (int j = 0; j < c; j++) if (out[j] == x) dup = true;
            if (!dup) out[c++] = static_cast<uint8_t>(x);
        }
    }
    *count = c;
}

void NoteFx::note_on(int note, int velocity127, bool from_seq) {
    if (note < 0 || note > 127) return;
    const int vel = clampi(velocity127, 1, 127);
    const int n = snap_note(note, set_.root, set_.scale, set_.snap);
    int idx = find_in(note);
    if (set_.mode == NFX_ARP) {
        bool any_down = false, any = false;
        for (const auto &h : held_) if (h.used) { any = true; if (h.down) any_down = true; }
        if (set_.latch && any && !any_down) {                               // a new chord after the latched one: it goes
            for (int i = 0; i < kNfxHeld; i++) if (held_[i].used) drop(i);
            arp_off();
            any = false; idx = -1;
        }
        if (idx < 0) {
            for (int i = 0; i < kNfxHeld && idx < 0; i++) if (!held_[i].used) idx = i;
            if (idx < 0) { uint32_t o = 0xFFFFFFFFu; for (int i = 0; i < kNfxHeld; i++) if (held_[i].order < o) { o = held_[i].order; idx = i; } }
        }
        Held &h = held_[idx];
        h = Held{};
        h.used = h.down = true; h.in = static_cast<uint8_t>(note); h.note = static_cast<uint8_t>(n); h.vel = static_cast<uint8_t>(vel); h.order = order_++; h.sink = true;
        if (!any) { idx_ = 0; last_j_ = 0xFFFFFFFFu; arm_now_ = true; }
        return;
    }
    if (idx >= 0) { release_outs(held_[idx]); drop(idx); }
    idx = -1;
    for (int i = 0; i < kNfxHeld && idx < 0; i++) if (!held_[i].used) idx = i;
    if (idx < 0) { uint32_t o = 0xFFFFFFFFu; for (int i = 0; i < kNfxHeld; i++) if (held_[i].order < o) { o = held_[i].order; idx = i; } release_outs(held_[idx]); }
    Held &h = held_[idx];
    h = Held{};
    h.used = h.down = true; h.in = static_cast<uint8_t>(note); h.note = static_cast<uint8_t>(n); h.vel = static_cast<uint8_t>(vel); h.order = order_++; h.sink = from_seq;
    int c = 0;
    pass_notes(n, h.outs, &c);
    h.nout = static_cast<uint8_t>(c);
    for (int k = 0; k < c; k++) push(h.outs[k], vel, true, from_seq);
    if (set_.mode == NFX_DELAY) {
        const uint64_t len = step_len();
        const uint64_t on_len = len * set_.gate / 100;
        int v = vel;
        for (int k = 1; k <= set_.repeats; k++) {
            v = v * (100 - set_.decay) / 100;
            if (v < 1) break;
            for (auto &e : echo_) {
                if (e.used) continue;
                e.used = true; e.on_sent = false;
                e.note = static_cast<uint8_t>(n); e.vel = static_cast<uint8_t>(v);
                e.t_on = pos_ + len * static_cast<uint64_t>(k);
                e.t_off = e.t_on + on_len;
                break;
            }
        }
    }
}

void NoteFx::note_off(int note) {
    const int idx = find_in(note);
    if (idx < 0) { push(note, 64, false, false); return; }                  // not one the stage knows (it started before the mode was on)
    if (set_.mode == NFX_ARP) {
        if (set_.latch) { held_[idx].down = false; return; }
        drop(idx);
        bool any = false;
        for (const auto &h : held_) if (h.used) any = true;
        if (!any) { arp_off(); arm_now_ = false; }
        return;
    }
    release_outs(held_[idx]);
    drop(idx);
}

/* ---------------- the clock ---------------- */

int NoteFx::sorted_held(uint8_t *notes, uint8_t *vels, bool played) const {
    uint32_t key[kNfxHeld];
    int n = 0;
    for (int i = 0; i < kNfxHeld; i++) {
        if (!held_[i].used) continue;
        const uint32_t k = played ? held_[i].order : held_[i].note;
        int j = n++;
        while (j > 0 && key[j - 1] > k) { key[j] = key[j - 1]; notes[j] = notes[j - 1]; vels[j] = vels[j - 1]; j--; }
        key[j] = k; notes[j] = held_[i].note; vels[j] = held_[i].vel;
    }
    return n;
}

void NoteFx::fire(uint64_t t) {
    arp_off();
    uint8_t notes[kNfxHeld], vels[kNfxHeld];
    const int n = sorted_held(notes, vels, set_.pattern == NFX_PLAYED);
    if (n == 0) return;
    const int oct = set_.octaves;
    auto start = [&](int note, int vel) {
        while (note > 127) note -= 12;
        push(note, vel, true, true);
        if (ncur_ < kNfxHeld) cur_[ncur_++] = static_cast<uint8_t>(note);
    };
    if (set_.pattern == NFX_CHORDS) {
        const int o = static_cast<int>(idx_ % static_cast<uint32_t>(oct));
        for (int k = 0; k < n; k++) start(notes[k] + 12 * o, vels[k]);
    } else {
        const uint32_t m = static_cast<uint32_t>(n * oct);
        uint32_t j = 0;
        switch (set_.pattern) {
        case NFX_DOWN: j = m - 1 - idx_ % m; break;
        case NFX_UPDOWN: { const uint32_t p = m > 1 ? 2 * m - 2 : 1, q = idx_ % p; j = q < m ? q : p - q; break; }
        case NFX_RANDOM:
            j = rand() % m;
            if (m > 1 && j == last_j_) j = (j + 1 + rand() % (m - 1)) % m;
            break;
        default: j = idx_ % m; break;
        }
        last_j_ = j;
        start(notes[j % static_cast<uint32_t>(n)] + 12 * static_cast<int>(j / static_cast<uint32_t>(n)), vels[j % static_cast<uint32_t>(n)]);
    }
    idx_++;
    off_t_ = t + step_len() * set_.gate / 100;
}

int NoteFx::advance(const Transport &tr, int frames, NfxEvent *out, int max) {
    const bool run = tr.running;
    if (!active() && qn_ == 0) {                                            // off: only the clock's place is kept, for when it is switched on
        free_ = (run ? tr.beat_q32 : free_) + tr.inc_q32 * static_cast<uint64_t>(frames);
        tl_run_ = run; tl_known_ = true;
        return 0;
    }
    if (!tl_known_) { tl_known_ = true; tl_run_ = run; }
    else if (run != tl_run_ || (run && tr.beat_q32 < pos_)) { relock(); tl_run_ = run; }
    pos_ = run ? tr.beat_q32 : free_;
    const uint64_t end = pos_ + tr.inc_q32 * static_cast<uint64_t>(frames);

    for (auto &e : echo_) {
        if (!e.used) continue;
        if (!e.on_sent && e.t_on < end) { push(e.note, e.vel, true, true); e.on_sent = true; }
        if (e.on_sent && e.t_off < end) {
            bool key_holds = false;                                         // the key is still down on this pitch: the echo's end must not cut it
            for (const auto &h : held_)
                if (h.used && h.down) for (int k = 0; k < h.nout; k++) if (h.outs[k] == e.note) key_holds = true;
            if (!key_holds) push(e.note, 64, false, true);
            e = Echo{};
        }
    }
    bool any = false;
    for (const auto &h : held_) if (h.used) any = true;
    if (set_.mode == NFX_ARP && any) {
        if (arm_now_) { arm_now_ = false; fire(pos_); next_k_ = first_slot_after(pos_); }
        for (;;) {
            const uint64_t t = slot_time(next_k_);
            if (t >= end) break;
            if (ncur_ && off_t_ <= t) arp_off();
            fire(t);
            next_k_++;
        }
        if (ncur_ && off_t_ < end) arp_off();
    }
    free_ = end;

    const int n = qn_ < max ? qn_ : max;
    for (int i = 0; i < n; i++) out[i] = q_[i];
    if (n < qn_) std::memmove(q_, q_ + n, sizeof(NfxEvent) * static_cast<size_t>(qn_ - n));
    qn_ -= n;
    return n;
}

}  // namespace sc
