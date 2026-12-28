#include "engine/modules/builtin.h"
#include <atomic>
#include <cmath>
#include <cstring>
#include "engine/sampler/capture.h"
#include "engine/dsp/block.h"

namespace sc {
namespace {

class NoteIn : public Module {
public:
    const ModuleInfo &info() const override {
        static const ModuleInfo i = {"NoteIn", Scope::Voice, 0, 3, 0, false, {}, {"pitch", "gate", "vel"}, {}, Rate::Control};
        return i;
    }
    SC_HOT void process(const ProcessCtx &ctx, const Ports &p) override {
        const VoiceState *v = ctx.voice;
        q15 pitch = v ? pitch_to_cv(v->pitch) : 0, gate = v && v->gate ? kUnity : 0, vel = v ? v->velocity : 0;
        q15 *o0 = p.out[0], *o1 = p.out[1], *o2 = p.out[2];
        const int n = ctx.frames;
        if (pairs_ok(o0, n) && pairs_ok(o1, n) && pairs_ok(o2, n)) {          // (the plan's blocks: two samples a store, one loop for the three)
            const uint32_t w0 = q15_pair(pitch), w1 = q15_pair(gate), w2 = q15_pair(vel);
            q15_pair_t *d0 = reinterpret_cast<q15_pair_t *>(o0), *d1 = reinterpret_cast<q15_pair_t *>(o1), *d2 = reinterpret_cast<q15_pair_t *>(o2);
            for (int k = 0; k < n / 2; k++) { d0[k] = w0; d1[k] = w1; d2[k] = w2; }
            return;
        }
        for (int i = 0; i < n; i++) { o0[i] = pitch; o1[i] = gate; o2[i] = vel; }
    }
};

class VoiceOut : public Module {
public:
    const ModuleInfo &info() const override {
        static const ModuleInfo i = {"VoiceOut", Scope::Voice, 4, 0, 6, false, {"in", "in2", "in3", "in4"}, {},
                                     {{"level", kUnity, 0, kUnity}, {"pan", 0, -32768, 32767}, {"tail_ms", 4000, 0, 60000}, {"in2", 0, 0, 1},
                                      {"in3", 0, 0, 1}, {"in4", 0, 0, 1}}};
        return i;
    }
    void reset() override { silent_ = 0; }
    void set_blob(const void *data, size_t bytes) override { if (bytes == sizeof pans_) std::memcpy(&pans_, data, sizeof pans_); }
    void set_param(int idx, int32_t v) override {
        if (idx == VO_LEVEL) level_ = static_cast<q15>(v);
        else if (idx == VO_PAN) pan_ = static_cast<q15>(v);
        else if (idx == VO_TAIL_MS) tail_blocks_ = static_cast<uint32_t>(v) * kControlRate / 1000u;
        else if (idx == VO_IN2) in2_ = v != 0;
        else if (idx == VO_IN3) send_[0] = v != 0;
        else if (idx == VO_IN4) send_[1] = v != 0;
    }
    SC_HOT void process(const ProcessCtx &ctx, const Ports &p) override {
        // pan: linear, the louder side stays at `level` (centre = both at level)
        int32_t pan = pan_ + (ctx.voice ? pans_.pan[ctx.voice->copy & 3] : 0);
        pan = pan < -32767 ? -32767 : (pan > 32767 ? 32767 : pan);
        q15 gl = pan > 0 ? mul15(level_, static_cast<q15>(32767 - pan)) : level_;
        q15 gr = pan < 0 ? mul15(level_, static_cast<q15>(32767 + pan)) : level_;
        // The bus is 32 bits: the voices add without clipping, BusIn saturates the sum once (a q15 bus clipped after every voice).
        add(ctx.frames, p.in[0], gl, gr, ctx.bus_l, ctx.bus_r, ctx.bus_mono, 0);
        if (in2_ && ctx.bus2_l) add(ctx.frames, p.in[1], gl, gr, ctx.bus2_l, ctx.bus2_r, ctx.bus_mono, 1);
        for (int b = 0; b < kSendBuses; b++)
            if (send_[b] && ctx.send_l[b]) add(ctx.frames, p.in[2 + b], gl, gr, ctx.send_l[b], ctx.send_r[b], ctx.bus_mono, 2 + b);

        VoiceState *v = ctx.voice;
        if (!v || v->gate) { silent_ = 0; return; }
        bool quiet = block_peak(p.in[0], ctx.frames) <= 4 && (!in2_ || block_peak(p.in[1], ctx.frames) <= 4);
        for (int b = 0; b < kSendBuses; b++) quiet = quiet && (!send_[b] || block_peak(p.in[2 + b], ctx.frames) <= 4);
        silent_ = quiet ? silent_ + 1 : 0;
        if (silent_ >= 8 || v->release_age >= tail_blocks_) v->done = true;
    }
private:
    // mono, bit: the engine's ProcessCtx::bus_mono and this bus's bit in it (a centred voice into a bus whose right half is its left one
    // adds to the left one only; a panned one first makes the right one real)
    SC_INLINE static void add(int n, const q15 *x, q15 gl, q15 gr, int32_t *bl, int32_t *br, uint8_t *mono, int bit) {
        if (mono && ((*mono >> bit) & 1u)) {
            if (gl == gr) {
                for (int i = 0; i < n; i++) bl[i] += mul15(x[i], gl);
                return;
            }
            for (int i = 0; i < n; i++) br[i] = bl[i];
            *mono = static_cast<uint8_t>(*mono & ~(1u << bit));
        }
        if (gl == gr) {                                              // centred (the usual case): one product for both sides
            for (int i = 0; i < n; i++) { const int32_t m = mul15(x[i], gl); bl[i] += m; br[i] += m; }
        } else {
            for (int i = 0; i < n; i++) { bl[i] += mul15(x[i], gl); br[i] += mul15(x[i], gr); }
        }
    }
    q15 level_ = kUnity, pan_ = 0;
    VoicePans pans_{};
    bool in2_ = false, send_[kSendBuses] = {};
    uint32_t silent_ = 0, tail_blocks_ = 4000u * kControlRate / 1000u;
};

class BusIn : public Module {
public:
    const ModuleInfo &info() const override {
        static const ModuleInfo i = {"BusIn", Scope::Global, 0, 2, 1, true, {}, {"L", "R"}, {{"bus", 0, 0, 1 + kSendBuses}}};
        return i;
    }
    void set_param(int idx, int32_t v) override { if (idx == BUS_SEL) bus_ = static_cast<int>(v); }   // 0, 1: the voice buses; 2, 3: the sends
    SC_HOT void process(const ProcessCtx &ctx, const Ports &p) override {
        const int32_t *bl = ctx.bus_l, *br = ctx.bus_r;
        int bit = 0;
        if (bus_ == 1 && ctx.bus2_l) { bl = ctx.bus2_l; br = ctx.bus2_r; bit = 1; }
        else if (bus_ >= 2 && bus_ < 2 + kSendBuses && ctx.send_l[bus_ - 2]) { bl = ctx.send_l[bus_ - 2]; br = ctx.send_r[bus_ - 2]; bit = bus_; }
        if (ctx.bus_mono && ((*ctx.bus_mono >> bit) & 1u)) {               // (every voice centred: the right half is the left one)
            for (int i = 0; i < ctx.frames; i++) { const q15 v = sat16(bl[i]); p.out[0][i] = v; p.out[1][i] = v; }
            return;
        }
        for (int i = 0; i < ctx.frames; i++) { p.out[0][i] = sat16(bl[i]); p.out[1][i] = sat16(br[i]); }
    }
private:
    int bus_ = 0;
};

class MasterOut : public Module {
public:
    const ModuleInfo &info() const override {
        static const ModuleInfo i = {"MasterOut", Scope::Global, 3, 0, 5, true, {"L", "R", "monitor"}, {},
                                     {{"level", kUnity, 0, kUnity}, {"boost", 0, 0, 1}, {"mono", 0, 0, 1}, {"tap", 1, 0, 1},
                                      {"limit", 0, 0, kMasterLimitMaxDb}}};
        return i;
    }
    // level: q15 gain; boost = 1 doubles it (saturating), so the master volume reaches 2.0; mono = 1 sends (L + R) / 2 to both outputs.
    // A new gain is reached by a linear ramp over one block: the volume knob moves in 5 % steps, applied at once they were audible as zipper noise.
    // tap = 0: the recording tap is fed elsewhere (an AudioIn's dry input).
    // limit = dB of drive (0 = off): see limited().
    // in 2 (monitor, mono): heard on both sides under the volume and the limiter, but not recorded: it joins after the tap (a backtrack).
    void set_param(int idx, int32_t v) override {
        if (idx == MO_LEVEL) level_ = static_cast<q15>(v);
        else if (idx == MO_BOOST) boost_ = v != 0;
        else if (idx == MO_MONO) mono_ = v != 0;
        else if (idx == MO_TAP) { tap_on_ = v != 0; return; }
        else if (idx == MO_LIMIT) {
            const int32_t db = v < 0 ? 0 : v > kMasterLimitMaxDb ? kMasterLimitMaxDb : v;
            const float drive = db ? std::pow(10.0f, static_cast<float>(db) / 20.0f) : 0.0f;
            if ((drive > 0.0f) != (drive_ > 0.0f)) {                         // on or off: the look-ahead starts empty, the gain from silence
                std::memset(ahead_, 0, sizeof ahead_);
                ahead_peak_ = 0;
                env_ = 0.0f; hold_ = 0;
                cgain_ = 0;
            }
            drive_ = drive;
            return;
        }
        target_ = boost_ ? 2 * static_cast<int32_t>(level_) : level_;     // q15 gain, up to 2.0
        if (first_) { gain_ = target_; }
    }
    SC_HOT void process(const ProcessCtx &ctx, const Ports &p) override {
        const q15 *l = p.in[0], *r = p.in[1];
        first_ = false;
        const int n = ctx.frames;
        // a recording takes what comes in, before the volume (feed is in flash: called only while the tap is armed or recording)
        const CaptureTap::State ts = tap_.state();
        if ((ts == CaptureTap::Armed || ts == CaptureTap::Recording) && (tap_on_ || tap_.mixes()))
            tap_.feed(l, r, n, ctx.transport, ctx.seq, p.in[MO_IN_MONITOR] != ctx.silence ? p.in[MO_IN_MONITOR] : nullptr);
        alignas(16) q15 ml[kBlock], mr[kBlock];
        if (p.in[MO_IN_MONITOR] != ctx.silence) {                             // (unplugged: nothing is copied)
            const q15 *m = p.in[MO_IN_MONITOR];
            for (int i = 0; i < n; i++) { ml[i] = sat16(static_cast<int32_t>(l[i]) + m[i]); mr[i] = sat16(static_cast<int32_t>(r[i]) + m[i]); }
            l = ml; r = mr;
        }
        if (drive_ > 0.0f) {
            limited(l, r, ctx.out_l, ctx.out_r, n);
            gain_ = target_;
            return;
        }
        if (gain_ == target_) {                                               // the volume still (the usual case): one gain
            if (mono_) steady<true>(l, r, ctx.out_l, ctx.out_r, n, gain_);
            else steady<false>(l, r, ctx.out_l, ctx.out_r, n, gain_);
            return;
        }
        if (mono_) ramp<true>(l, r, ctx.out_l, ctx.out_r, n);
        else ramp<false>(l, r, ctx.out_l, ctx.out_r, n);
        gain_ = target_;
    }
private:
    template <bool M>
    static SC_HOT void steady(const q15 *l, const q15 *r, q15 *ol, q15 *orr, int n, int32_t g) {
        for (int i = 0; i < n; i++) {
            q15 a = l[i], b = r[i];
            if (M) a = b = static_cast<q15>((static_cast<int32_t>(a) + b) >> 1);
            ol[i] = sat16((static_cast<int32_t>(a) * g + (1 << 14)) >> 15);
            orr[i] = sat16((static_cast<int32_t>(b) * g + (1 << 14)) >> 15);
        }
    }
    template <bool M>
    SC_HOT void ramp(const q15 *l, const q15 *r, q15 *ol, q15 *orr, int n) const {
        const int32_t step = (target_ - gain_) / n;                           // the last sample lands exactly on the target
        int32_t g = gain_;
        for (int i = 0; i < n - 1; i++) {
            g += step;
            q15 a = l[i], b = r[i];
            if (M) a = b = static_cast<q15>((static_cast<int32_t>(a) + b) >> 1);
            ol[i] = sat16((static_cast<int32_t>(a) * g + (1 << 14)) >> 15);
            orr[i] = sat16((static_cast<int32_t>(b) * g + (1 << 14)) >> 15);
        }
        q15 a = l[n - 1], b = r[n - 1];
        if (M) a = b = static_cast<q15>((static_cast<int32_t>(a) + b) >> 1);
        ol[n - 1] = sat16((static_cast<int32_t>(a) * target_ + (1 << 14)) >> 15);
        orr[n - 1] = sat16((static_cast<int32_t>(b) * target_ + (1 << 14)) >> 15);
    }
    // The limiter (limit > 0). What comes in is raised by the volume and the drive and goes out one block late: the block going out and
    // the one just in are both known, so the gain at the end of this block already suits the next one. Between its two ends the gain
    // moves in a straight line, and both ends keep the outgoing block under the ceiling, so every sample between them is under it too:
    // no overshoot, no step, no clipping. The gain follows a peak envelope: a peak is held 25 ms (a cycle of 40 Hz: a held bass note's
    // gain does not move within its cycles; without the hold it came back between two peaks, -30 dB of harmonics at +12 dB: the user,
    // 2026-12-09), then released with a 150 ms time constant. The gain is worked out once a block (float), applied per sample in Q13
    // (the volume x the drive reaches 2 x 3.98 = 7.96: 65 200 in Q13, times a q15 sample still fits in 32 bits).
    static constexpr float kCeiling = 30950.0f;                               // -0.5 dBFS: room for the DAC's filter between samples
    static constexpr float kReleaseX = static_cast<float>(kBlock) / (0.150f * static_cast<float>(kSampleRate));
    static constexpr float kDecay = 1.0f - kReleaseX + kReleaseX * kReleaseX * 0.5f;   // exp(-x) per block: a 150 ms time constant
    static constexpr int kHoldBlocks = (kSampleRate / 40 + kBlock - 1) / kBlock;
    SC_HOT void limited(const q15 *l, const q15 *r, q15 *ol, q15 *orr, int n) {
        int32_t peak = 0;                                                     // the new block's peak (after the mono sum)
        for (int i = 0; i < n; i++) {
            int32_t a = l[i], b = r[i];
            if (mono_) a = b = (a + b) >> 1;
            a = a < 0 ? -a : a;
            b = b < 0 ? -b : b;
            peak = a > peak ? a : peak;
            peak = b > peak ? b : peak;
        }
        const float g_vol = static_cast<float>(target_) * drive_ * (1.0f / 32768.0f);   // the gain without the limiter
        const float pk = static_cast<float>(peak > ahead_peak_ ? peak : ahead_peak_) * g_vol;   // the outgoing block's and the next one's
        if (pk >= env_) { env_ = pk; hold_ = kHoldBlocks; }                // a new peak: taken at once, and held
        else if (hold_ > 0) hold_--;
        else env_ = pk + (env_ - pk) * kDecay;                                // the release: down towards this peak, never under it
        const float lim = env_ > kCeiling ? kCeiling / env_ : 1.0f;          // (pk <= env_: pk x lim <= the ceiling)
        const int32_t c1 = static_cast<int32_t>(g_vol * lim * 8192.0f);      // Q13, rounded down (never above the ceiling)
        const int32_t step = (c1 - cgain_) * 256 / n;                         // in 1/256 of a Q13 step: an even ramp (|c1 - c0| < 2^16)
        int32_t g8 = cgain_ * 256;
        for (int i = 0; i < n; i++) {
            g8 += step;
            const int32_t g = i == n - 1 ? c1 : g8 >> 8;                      // the last sample lands exactly on c1
            ol[i] = sat16((static_cast<int32_t>(ahead_[0][i]) * g + (1 << 12)) >> 13);
            orr[i] = sat16((static_cast<int32_t>(ahead_[1][i]) * g + (1 << 12)) >> 13);
            q15 a = l[i], b = r[i];
            if (mono_) a = b = static_cast<q15>((static_cast<int32_t>(a) + b) >> 1);
            ahead_[0][i] = a;
            ahead_[1][i] = b;
        }
        cgain_ = c1;
        ahead_peak_ = peak;
    }
    CaptureTap &tap_ = capture_tap();
    q15 level_ = kUnity;
    bool boost_ = false, mono_ = false, first_ = true, tap_on_ = true;
    int32_t target_ = kUnity, gain_ = kUnity;                                 // q15 gain (0..65534): the set one, and where the ramp is
    float drive_ = 0.0f;                                                      // the limiter: its drive (linear; 0 = off),
    float env_ = 0.0f;                                                        // its peak envelope (after the volume and the drive),
    int hold_ = 0;                                                            // the blocks its last peak is still held,
    int32_t cgain_ = 0, ahead_peak_ = 0;                                      // the gain at the last block's end (Q13), the held block's peak
    q15 ahead_[2][kBlock] = {};                                               // the block held back (L, R)
};

std::atomic<AudioInReader> g_audio_in{nullptr};
std::atomic<int32_t> g_audio_in_peak{0};

class AudioIn : public Module {
public:
    const ModuleInfo &info() const override {
        static const ModuleInfo i = {"AudioIn", Scope::Global, 0, 2, 3, false, {}, {"L", "R"},
                                     {{"chan", AIN_LEFT, 0, AIN_CHAN_COUNT - 1}, {"level", kAudioInUnity, 0, 4 * kAudioInUnity}, {"tap", 0, 0, 1}}};
        return i;
    }
    void set_param(int idx, int32_t v) override {
        if (idx == AIN_CHAN) chan_ = static_cast<int>(v);
        else if (idx == AIN_LEVEL) level_ = v;
        else if (idx == AIN_TAP) tap_on_ = v != 0;
    }
    SC_HOT void process(const ProcessCtx &ctx, const Ports &p) override {
        const int n = ctx.frames;
        q15 *ol = p.out[0], *orr = p.out[1];
        const AudioInReader read = g_audio_in.load(std::memory_order_acquire);
        if (read) read(buf_, n);
        else std::memset(buf_, 0, sizeof(int16_t) * 2 * static_cast<size_t>(n));
        int32_t pk = 0;
        for (int i = 0; i < 2 * n; i++) { const int32_t a = buf_[i] < 0 ? -static_cast<int32_t>(buf_[i]) : buf_[i]; if (a > pk) pk = a; }
        if (pk > g_audio_in_peak.load(std::memory_order_relaxed)) g_audio_in_peak.store(pk, std::memory_order_relaxed);
        const int32_t g = level_;
        switch (chan_) {
            case AIN_STEREO:
                for (int i = 0; i < n; i++) { ol[i] = gain(buf_[2 * i], g); orr[i] = gain(buf_[2 * i + 1], g); }
                break;
            case AIN_RIGHT:
                for (int i = 0; i < n; i++) ol[i] = orr[i] = gain(buf_[2 * i + 1], g);
                break;
            case AIN_SUM:
                for (int i = 0; i < n; i++) ol[i] = orr[i] = gain((buf_[2 * i] + buf_[2 * i + 1]) >> 1, g);
                break;
            case AIN_DIFF:
                for (int i = 0; i < n; i++) ol[i] = orr[i] = gain((buf_[2 * i] - buf_[2 * i + 1]) >> 1, g);
                break;
            default:
                for (int i = 0; i < n; i++) ol[i] = orr[i] = gain(buf_[2 * i], g);
                break;
        }
        const CaptureTap::State ts = tap_.state();
        if (tap_on_ && !tap_.mixes() && (ts == CaptureTap::Armed || ts == CaptureTap::Recording)) tap_.feed(ol, orr, n, ctx.transport, ctx.seq);
    }
private:
    SC_INLINE static q15 gain(int32_t x, int32_t g) { return sat16((x * g + (1 << 11)) >> 12); }
    CaptureTap &tap_ = capture_tap();
    alignas(16) int16_t buf_[2 * kBlock] = {};
    int chan_ = AIN_LEFT;
    int32_t level_ = kAudioInUnity;
    bool tap_on_ = false;
};

template <typename T>
ModuleType type_of() { return module_type_of<T>(); }

}  // namespace

void set_audio_in(AudioInReader reader) { g_audio_in.store(reader, std::memory_order_release); }
int audio_in_peak() { return g_audio_in_peak.exchange(0, std::memory_order_relaxed); }

void register_builtin_modules(Registry &reg) {
    reg.add(T_NOTE_IN, type_of<NoteIn>());
    reg.add(T_VOICE_OUT, type_of<VoiceOut>());
    reg.add(T_BUS_IN, type_of<BusIn>());
    reg.add(T_MASTER_OUT, type_of<MasterOut>());
    reg.add(T_AUDIO_IN, type_of<AudioIn>());
}

}  // namespace sc
