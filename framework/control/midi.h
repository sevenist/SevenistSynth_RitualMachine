#pragma once
// MIDI (the 5-pin / TRS wire): a byte parser, and a follower of an outside clock. Plain C, header only, no HAL.
#include <stdbool.h>
#include <stdint.h>

enum { MIDI_NOTE_OFF = 0x80, MIDI_NOTE_ON = 0x90, MIDI_CC = 0xB0, MIDI_BEND = 0xE0,
       MIDI_CLOCK = 0xF8, MIDI_START = 0xFA, MIDI_CONTINUE = 0xFB, MIDI_STOP = 0xFC };
#define MIDI_CC_WHEEL    1
#define MIDI_CC_ALL_OFF  123

typedef struct { uint8_t status, ch, d1, d2; } midi_msg_t;       // status: a MIDI_* above (without its channel), or another real-time byte

typedef struct { uint8_t status, have, d1; } midi_parser_t;      // zeroed: ready

// One byte from the wire; true: *m is a whole message. Running status is followed; a real-time byte may come inside another message;
// system exclusive and system common messages are skipped; a note on at velocity 0 is a note off.
static inline bool midi_parse(midi_parser_t *p, uint8_t b, midi_msg_t *m) {
    if (b >= 0xF8) { m->status = b; m->ch = m->d1 = m->d2 = 0; return true; }
    if (b >= 0x80) { p->status = b < 0xF0 ? b : 0; p->have = 0; return false; }
    if (!p->status) return false;                                            // (a skipped message's data, or a stray byte)
    const uint8_t kind = p->status & 0xF0;
    if (kind != 0xC0 && kind != 0xD0 && !p->have) { p->d1 = b; p->have = 1; return false; }
    m->status = kind;
    m->ch = p->status & 0x0F;
    m->d1 = p->have ? p->d1 : b;
    m->d2 = p->have ? b : 0;
    p->have = 0;
    if (m->status == MIDI_NOTE_ON && !m->d2) m->status = MIDI_NOTE_OFF;
    return true;
}

/* ---------------- following a clock: 24 ticks a beat, times in samples of the caller's ---------------- */

#define MIDI_PPQN      24
#define MIDI_FOLLOW_N  49                       // the ticks the tempo is measured over: two beats

typedef struct {
    uint32_t at[MIDI_FOLLOW_N];                 // the last ticks' times ...
    uint8_t  n, head;                           // ... how many are held, where the next one goes
    uint32_t ticks;                             // since Start: the first tick after it is beat 0
    bool     running;                           // after Start / Continue, until Stop
} midi_follow_t;

static inline void midi_follow_start(midi_follow_t *f) { f->ticks = 0; f->running = true; }
static inline void midi_follow_continue(midi_follow_t *f) { f->running = true; }
static inline void midi_follow_stop(midi_follow_t *f) { f->running = false; }

static inline void midi_follow_tick(midi_follow_t *f, uint32_t now, uint32_t rate) {
    if (f->n && now - f->at[(f->head + MIDI_FOLLOW_N - 1) % MIDI_FOLLOW_N] > rate / 2) f->n = 0;   // (the clock had stopped: measured anew)
    f->at[f->head] = now;
    f->head = (uint8_t)((f->head + 1) % MIDI_FOLLOW_N);
    if (f->n < MIDI_FOLLOW_N) f->n++;
    if (f->running) f->ticks++;
}

// The clock's tempo in thousandths of a BPM, to a tenth of a BPM; 0: not known yet (under a quarter of a beat of ticks).
static inline int midi_follow_mbpm(const midi_follow_t *f, uint32_t rate) {
    if (f->n < MIDI_PPQN / 4 + 1) return 0;
    const uint32_t span = f->at[(f->head + MIDI_FOLLOW_N - 1) % MIDI_FOLLOW_N] - f->at[(f->head + MIDI_FOLLOW_N - f->n) % MIDI_FOLLOW_N];
    if (!span) return 0;
    const uint64_t mbpm = (uint64_t)(f->n - 1) * rate * 60000u / ((uint64_t)MIDI_PPQN * span);
    const int tenth = (int)((mbpm + 50) / 100) * 100;
    return tenth < 20000 ? 20000 : tenth > 400000 ? 400000 : tenth;
}

// Where the clock's song is at `now`, in beats (Q32) from Start; false: stopped, or no tick since Start.
static inline bool midi_follow_beat(const midi_follow_t *f, uint32_t now, uint32_t rate, uint64_t *beat_q32) {
    const int mbpm = midi_follow_mbpm(f, rate);
    if (!f->running || !f->ticks) return false;
    const uint64_t tick_q32 = (1ull << 32) / MIDI_PPQN;
    uint64_t at = (uint64_t)(f->ticks - 1) * tick_q32;
    if (mbpm && f->n) {                                                          // and the part of a tick since the last one
        const uint32_t since = now - f->at[(f->head + MIDI_FOLLOW_N - 1) % MIDI_FOLLOW_N];
        const uint64_t part = ((uint64_t)since * (uint32_t)mbpm << 32) / ((uint64_t)rate * 60000u);
        at += part < tick_q32 ? part : tick_q32;
    }
    *beat_q32 = at;
    return true;
}
