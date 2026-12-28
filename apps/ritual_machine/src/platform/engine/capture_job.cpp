#if defined(PLATFORM_SIM) || defined(ARDUINO_ARCH_ESP32)
// Recording what plays into a new sample on the card (engine_synth.h: engine_synth_capture_*; ADR-041 capture / resampling). The audio
// thread fills the tap's ring (engine/sampler/capture.h); the thread that owns the card empties it here, a chunk per call to
// engine_synth_capture_step, into `<name>.smp.tmp` of the samples folder; when the recording has stopped and the ring is empty it
// writes the header and renames the file into place. The UI polls the state, then rescans the library.
#include <atomic>
#include <cstdio>
#include <cstring>
#include <new>
#ifdef ARDUINO_ARCH_ESP32
#include <esp_heap_caps.h>
#endif
#include "engine/sampler/capture.h"
#include "engine/sampler/running_peaks.h"
#include "engine/sampler/smp_format.h"
#include "core/card_layout.h"
#include "platform/engine/engine_synth.h"

using namespace sc;

namespace {

// The ring between the audio and the card. A card's write can stall for more than a second (measured on HWV2: 0.67 s in ordinary takes,
// 1.4 s once), so it is as long as there is room for, taken for the take: from the engine's big heap (about 1 MB free in the synth
// section), else from the system's (small: the Pads section with its sounds and effects leaves the engine little).
struct RingSize { uint32_t frames; bool engine; size_t spare; };
constexpr RingSize kRings[] = {
    {65536, true, 256 * 1024},     // 1.49 s
    {32768, true, 64 * 1024},      // 0.74 s
    {16384, true, 0}, {16384, false, 0}, {8192, false, 0},
};
constexpr uint32_t kChunkFrames = 2 * kSmpBlockFrames;                    // written at a time: 8 KB = 16 sectors, one card command

struct Cap {
    char dst[224], tmp[232];
    FILE *f = nullptr;
    q15 *ring = nullptr;
    uint32_t ring_frames = 0;
    bool ring_borrowed = false, self_borrowed = false;                    // from the engine's heap (else the system's)
    uint32_t frames = 0;                                                  // written to the file
    q15 arm_threshold = 0;                                                // how the tap is armed once the file is open
    int arm_bar = 0;                                                      // as engine_synth_capture_start's at_bar
    uint32_t arm_limit = 0;
    bool arm_seq = false;                                                 // ... or for the step sequencer's marked pass, with its tail
    uint32_t arm_tail = 0;
    int arm_loop = 0;                                                     // ... or for a pass of the backtrack's loop, in 1/96 beats
    RunningPeaks peaks;                                                   // the overview while the length is unknown
    q15 chunk[kChunkFrames];
};

Cap *g_cap = nullptr;
std::atomic<int> g_state{CAPTURE_IDLE};
std::atomic<bool> g_posted{false};
std::atomic<bool> g_stop{false};                                          // stop asked (it may come before the tap is armed)

void *mem_new(size_t bytes) {
#ifdef ARDUINO_ARCH_ESP32
    return heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
#else
    return ::operator new(bytes, std::nothrow);
#endif
}

void mem_free(void *m) {
    if (!m) return;
#ifdef ARDUINO_ARCH_ESP32
    heap_caps_free(m);
#else
    ::operator delete(m);
#endif
}

void release() {
    Cap *c = g_cap;
    if (!c) return;
    g_cap = nullptr;
    if (c->ring_borrowed) engine_synth_give_back(c->ring); else mem_free(c->ring);
    const bool borrowed = c->self_borrowed;
    c->~Cap();
    if (borrowed) engine_synth_give_back(c); else mem_free(c);
}

// The job and its ring, for one take: false = no memory for them.
bool acquire() {
    release();                                                                // (none is left by a finished take; be sure)
    void *m = engine_synth_borrow(sizeof(Cap), 0);
    const bool borrowed = m != nullptr;
    if (!m) m = mem_new(sizeof(Cap));
    if (!m) return false;
    g_cap = new (m) Cap;
    g_cap->self_borrowed = borrowed;
    for (const RingSize &r : kRings) {
        void *ring = r.engine ? engine_synth_borrow(sizeof(q15) * r.frames, r.spare) : mem_new(sizeof(q15) * r.frames);
        if (!ring) continue;
        g_cap->ring = static_cast<q15 *>(ring);
        g_cap->ring_frames = r.frames;
        g_cap->ring_borrowed = r.engine;
        return true;
    }
    release();
    return false;
}

void finish(Cap &c, bool ok) {
    if (c.f) std::fclose(c.f);
    c.f = nullptr;
    if (ok) { std::remove(c.dst); ok = std::rename(c.tmp, c.dst) == 0; }
    if (!ok) std::remove(c.tmp);
    capture_tap().reset();
    g_state.store(ok ? CAPTURE_DONE : CAPTURE_FAILED);
}

}  // namespace

extern "C" {

namespace {
constexpr q15 kTailThreshold = 33;                                        // a tail ends under -60 dB ...
constexpr double kTailQuietS = 0.25, kTailMaxS = 30.0;                    // ... for a quarter of a second, 30 s after the pass at most

bool start(const char *name, int threshold, int at_bar, uint32_t limit_frames, bool at_seq, bool tail, int loop = 0) {
    if (g_state.load() != CAPTURE_IDLE || !name || !name[0] || engine_synth_render_poll(nullptr) == RENDER_RUNNING) return false;
    if (!acquire()) return false;
    Cap &c = *g_cap;
    std::snprintf(c.dst, sizeof c.dst, "%s/%s/%s.smp", engine_synth_card_root(), STORAGE_DIR_SAMPLES, name);
    std::snprintf(c.tmp, sizeof c.tmp, "%s.tmp", c.dst);
    c.f = nullptr;
    c.frames = 0;
    c.peaks.reset();
    capture_tap().set_buffer(c.ring, c.ring_frames);
    c.arm_threshold = static_cast<q15>(threshold < 0 ? 0 : threshold > 32767 ? 32767 : threshold);
    c.arm_bar = at_bar;
    c.arm_limit = limit_frames;
    c.arm_seq = at_seq;
    c.arm_loop = loop;
    c.arm_tail = tail ? static_cast<uint32_t>(kTailMaxS * engine_synth_sample_rate()) : 0;
    g_stop.store(false);
    g_state.store(CAPTURE_ARMED);
    g_posted.store(true);                                                  // the card thread opens the file, then arms the tap
    return true;
}
}  // namespace

bool engine_synth_capture_start(const char *name, int threshold, int at_bar, uint32_t limit_frames) {
    return start(name, threshold, at_bar, limit_frames, false, false);
}

bool engine_synth_capture_start_seq(const char *name, int tail) { return start(name, 0, 0, 0, true, tail != 0); }

bool engine_synth_capture_start_loop(const char *name, int ticks) { return ticks > 0 && start(name, 0, 0, 0, false, false, ticks); }

int engine_synth_capture_listening(void) {
    return g_cap && g_state.load() == CAPTURE_ARMED && !g_posted.load() && capture_tap().state() != CaptureTap::Idle;
}

void engine_synth_capture_stop(void) { g_stop.store(true); capture_tap().stop(); }

capture_state_t engine_synth_capture_poll(uint32_t *frames, uint32_t *dropped) {
    int s = g_state.load();
    if (s == CAPTURE_ARMED && capture_tap().state() == CaptureTap::Recording) s = CAPTURE_RECORDING;
    if ((s == CAPTURE_ARMED || s == CAPTURE_RECORDING) && capture_tap().state() == CaptureTap::Done) s = CAPTURE_FINISHING;
    if (frames) *frames = capture_tap().frames();
    if (dropped) *dropped = capture_tap().dropped();
    return static_cast<capture_state_t>(s);
}

void engine_synth_capture_done(void) {
    const int s = g_state.load();
    if (s != CAPTURE_DONE && s != CAPTURE_FAILED && s != CAPTURE_EMPTY) return;
    release();                                                                 // (before IDLE: the next take makes its own)
    g_state.store(CAPTURE_IDLE);
}

bool engine_synth_capture_step(void) {
    if (!g_cap) return false;
    const int s = g_state.load();
    if (s != CAPTURE_ARMED) return false;                                  // (ARMED covers armed, recording and finishing: the tap knows which)
    Cap &c = *g_cap;
    CaptureTap &tap = capture_tap();
    if (g_posted.exchange(false)) {                                        // open the file here: only this thread touches the card
        c.f = std::fopen(c.tmp, "wb");
        std::memset(c.chunk, 0, kSmpBlockBytes);                           // the header is written last: a zero block holds its place
        if (!c.f || std::fwrite(c.chunk, 1, kSmpBlockBytes, c.f) != kSmpBlockBytes) { finish(c, false); return false; }
        if (c.arm_loop > 0) tap.arm_loop((static_cast<uint64_t>(c.arm_loop) << 32) / 96);
        else if (c.arm_seq) tap.arm_seq(kTailThreshold, static_cast<uint32_t>(kTailQuietS * engine_synth_sample_rate()), c.arm_tail);
        else tap.arm(c.arm_threshold, c.arm_bar != 0, c.arm_limit, c.arm_bar == CAPTURE_AT_CLOCK);
        if (g_stop.load()) tap.stop();
        return true;
    }
    const bool ended = tap.state() == CaptureTap::Done;
    if (tap.waiting() < kChunkFrames && !ended) return false;              // not a chunk's worth yet
    const uint32_t n = tap.take(c.chunk, kChunkFrames);
    if (n) {
        if (std::fwrite(c.chunk, sizeof(q15), n, c.f) != n) { tap.stop(); finish(c, false); return false; }
        c.peaks.add(c.chunk, n);
        c.frames += n;
    }
    if (!ended || tap.waiting()) return true;
    if (!c.frames) {                                                       // stopped before any sound: no file
        std::fclose(c.f); c.f = nullptr;
        std::remove(c.tmp);
        tap.reset();
        g_state.store(CAPTURE_EMPTY);
        return false;
    }
    SmpHeader h;                                                           // the last block padded, then the header in its place
    h.sample_rate = static_cast<uint32_t>(engine_synth_sample_rate());
    h.frames = c.frames;
    h.root_note = 60;
    c.peaks.finish(h.peaks);
    const uint32_t tail = h.blocks() * kSmpBlockFrames - h.frames;
    std::memset(c.chunk, 0, sizeof c.chunk);
    bool ok = !tail || std::fwrite(c.chunk, sizeof(q15), tail, c.f) == tail;
    smp_write_header(reinterpret_cast<uint8_t *>(c.chunk), h);
    ok = ok && std::fseek(c.f, 0, SEEK_SET) == 0 && std::fwrite(c.chunk, 1, kSmpBlockBytes, c.f) == kSmpBlockBytes && std::fflush(c.f) == 0;
    finish(c, ok);
    return false;
}

}  // extern "C"
#endif  // PLATFORM_SIM || ARDUINO_ARCH_ESP32
