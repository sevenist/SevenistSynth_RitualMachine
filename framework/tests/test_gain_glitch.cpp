// Gain (a level a modulator moves, a trim after it) and Glitch (Repeat / Reverse / Stop on the last second of its input, while Act is on),
// fx2_modules.h (the user, 2026-11-29).
#include <algorithm>
#include "rig.h"

using namespace tst;

namespace {

// A 220 Hz sine (or a constant `dc`) -> the module (both inputs; type -1: none) -> master. `mod`: a node cabled into the module's parameter `mod_param`.
struct Chain {
    DspRig rig;
    GraphDesc g;
    NodeDesc *fx = nullptr;
    explicit Chain(int type, bool stereo, int32_t dc = 0) {
        NodeDesc *s = rig.add(g, 1, dc ? T_CONST_G : T_OSC_G);
        if (dc) s->param[CONST_VALUE] = dc;
        else { s->param[OSC_WAVE] = WAVE_SINE_; s->param[OSC_PITCH] = hz_to_pitch(220.0); s->param[OSC_LEVEL] = 12000; }
        rig.add(g, 3, T_MASTER_OUT);
        if (type < 0) { g.connect(1, 0, 3, Dst::In, 0); return; }
        fx = rig.add(g, 2, type);
        g.connect(1, 0, 2, Dst::In, 0);
        if (stereo) g.connect(1, 0, 2, Dst::In, 1);
        g.connect(2, 0, 3, Dst::In, 0);
    }
    NodeDesc *mod(int type, int mod_param) {
        NodeDesc *m = rig.add(g, 4, type);
        g.connect(4, 0, 2, Dst::Param, mod_param);
        return m;
    }
    std::vector<double> play(double seconds) {
        CHECK(rig.eng.load(g) == Err::Ok);
        std::vector<double> y;
        rig.run(DspRig::blocks_for(seconds), &y);
        return y;
    }
};

double peak(const std::vector<double> &x, size_t from, size_t to) {
    double p = 0;
    for (size_t i = from; i < to && i < x.size(); i++) p = std::max(p, std::fabs(x[i]));
    return p;
}

constexpr int kFade = kSampleRate / 750 > 8 ? kSampleRate / 750 : 8;
int beat_len(int units, int bpm) { return static_cast<int>(static_cast<int64_t>(units) * 60 * kSampleRate / (48 * static_cast<int64_t>(bpm))); }

// The Glitch on a sine: `before` blocks with Act off, then Act on (a live change: it lands at the next block's start) for `during` blocks.
struct GlitchRun {
    std::vector<double> y;
    size_t t0 = 0;                          // the first sample with Act on
};
GlitchRun glitch(int mode, int div, int bpm, int before, int during, int32_t decay = 0) {
    Chain c(T_GLITCH, true);
    c.fx->param[GLT_MODE] = mode; c.fx->param[GLT_DIV] = div; c.fx->param[GLT_DECAY] = decay;
    CHECK(c.rig.eng.load(c.g) == Err::Ok);
    c.rig.eng.set_transport(bpm, false, false);
    GlitchRun r;
    c.rig.run(before, &r.y);
    r.t0 = r.y.size();
    c.rig.eng.set_param(2, GLT_ACT, kUnity);
    c.rig.run(during, &r.y);
    return r;
}

}  // namespace

TEST(gain_scales_by_its_level_and_its_trim) {
    const std::vector<double> dry = Chain(-1, false).play(0.2);
    Chain unity(T_GAIN, true);
    const std::vector<double> same = unity.play(0.2);
    CHECK(same == dry);                                                     // level 1, trim 0: the input as it is
    Chain half(T_GAIN, true);
    half.fx->param[GAIN_LEVEL] = 16384;
    Chain boost(T_GAIN, true);
    boost.fx->param[GAIN_TRIM] = 60;                                        // +6 dB
    const std::vector<double> h = half.play(0.2), b = boost.play(0.2);
    const double pd = peak(dry, 0, dry.size()), ph = peak(h, 0, h.size()), pb = peak(b, 0, b.size());
    std::printf("    peak %.0f; level 0.5: %.0f; trim +6 dB: %.0f\n", pd, ph, pb);
    CHECK(std::fabs(ph / pd - 0.5) < 0.002);
    CHECK(std::fabs(pb / pd - 1.995) < 0.005);
}

// A slow cable (a constant) moves the level along a line, clamped to 0 .. 1; a fast one (an oscillator) every sample.
TEST(gain_follows_a_cable_slow_or_fast) {
    const std::vector<double> dry = Chain(-1, false).play(0.2);
    Chain down(T_GAIN, true);
    down.mod(T_CONST_G, GAIN_LEVEL)->param[CONST_VALUE] = -kUnity;          // level 1 - a full cable: silence
    Chain up(T_GAIN, true);
    up.fx->param[GAIN_LEVEL] = 0;
    up.mod(T_CONST_G, GAIN_LEVEL)->param[CONST_VALUE] = kUnity;             // level 0 + a full cable: the input
    const std::vector<double> d = down.play(0.2), u = up.play(0.2);
    double du = 0;
    for (size_t i = kBlock; i < u.size(); i++) du = std::max(du, std::fabs(u[i] - dry[i]));
    std::printf("    level 1 - cable: peak %.0f; level 0 + cable vs the input: %.0f\n", peak(d, kBlock, d.size()), du);
    CHECK(peak(d, kBlock, d.size()) == 0.0);
    CHECK(du <= 1.0);
    // amplitude modulation: a constant input, a 1 kHz sine on the level (0 + the sine, its negative half clamped to 0). Within a block the
    // level rises and falls (a line over the block could not).
    Chain am(T_GAIN, true, 16000);
    am.fx->param[GAIN_LEVEL] = 0;
    NodeDesc *o = am.mod(T_OSC_G, GAIN_LEVEL);
    o->param[OSC_WAVE] = WAVE_SINE_; o->param[OSC_PITCH] = hz_to_pitch(1000.0); o->param[OSC_LEVEL] = kUnity;
    const std::vector<double> a = am.play(0.3);
    int turns = 0, blocks = 0;                                              // (blocks with a peak of the sine in them: about 1 in 3 at 16 samples)
    for (size_t blk = 4; blk + 1 < a.size() / kBlock; blk++, blocks++) {
        bool rose = false, fell = false;
        for (int i = 1; i < kBlock; i++) {
            const double s = a[blk * kBlock + i] - a[blk * kBlock + i - 1];
            if (s > 50) rose = true;
            if (s < -50 && rose) fell = true;
        }
        turns += rose && fell;
    }
    std::printf("    a 1 kHz sine on the level: %d of %d blocks rise and fall, peak %.0f\n", turns, blocks, peak(a, kBlock * 4, a.size()));
    CHECK(turns >= 3 && turns * 6 > blocks);
    CHECK(peak(a, kBlock * 4, a.size()) > 15000.0);
}

// Repeat: the Div before Act, again and again (each pass faded at its ends); the dry sine would have gone on (half a cycle away).
TEST(glitch_repeats_the_slice_before_act) {
    const int len = beat_len(12, 120);                                      // 1/16 at 120 BPM: 6000 samples at 48 kHz
    const GlitchRun r = glitch(GLTM_REPEAT, 5, 120, DspRig::blocks_for(0.4), DspRig::blocks_for(0.6));
    const std::vector<double> dry = Chain(T_GLITCH, true).play(1.2);       // (Act off: the input through, bit for bit)
    double err = 0, off = 0;
    for (int pass = 0; pass < 3; pass++)
        for (int k = kFade; k < len - kFade; k++) {
            const size_t t = r.t0 + static_cast<size_t>(pass) * len + k;
            err = std::max(err, std::fabs(r.y[t] - dry[r.t0 - len + k]));
            off = std::max(off, std::fabs(r.y[t] - dry[t]));
        }
    std::printf("    slice %d samples: the passes vs the slice %.0f, vs the dry sine %.0f\n", len, err, off);
    CHECK(err <= 3.0);
    CHECK(off > 5000.0);
}

TEST(glitch_reverse_plays_the_slice_backwards) {
    const int len = beat_len(24, 120);                                      // 1/8
    const GlitchRun r = glitch(GLTM_REVERSE, 3, 120, DspRig::blocks_for(0.4), DspRig::blocks_for(0.6));
    const std::vector<double> dry = Chain(T_GLITCH, true).play(1.2);
    double err = 0;
    for (int pass = 0; pass < 2; pass++)
        for (int k = kFade; k < len - kFade; k++) err = std::max(err, std::fabs(r.y[r.t0 + static_cast<size_t>(pass) * len + k] - dry[r.t0 - 1 - k]));
    std::printf("    1/8 backwards: %.0f\n", err);
    CHECK(err <= 3.0);
}

// The Div follows the clock: 1/16 at 60 BPM is twice as long; Dec makes each pass quieter.
TEST(glitch_div_follows_the_tempo_and_dec_fades_the_passes) {
    const int len = beat_len(12, 60);
    const GlitchRun r = glitch(GLTM_REPEAT, 5, 60, DspRig::blocks_for(0.6), DspRig::blocks_for(0.8), 16384);
    const std::vector<double> dry = Chain(T_GLITCH, true).play(1.6);
    double err = 0;
    for (int k = kFade; k < len - kFade; k++) err = std::max(err, std::fabs(r.y[r.t0 + k] - dry[r.t0 - len + k]));
    const double p1 = peak(r.y, r.t0 + kFade, r.t0 + len - kFade), p2 = peak(r.y, r.t0 + len + kFade, r.t0 + 2 * len - kFade);
    std::printf("    1/16 at 60 BPM = %d samples: first pass vs the slice %.0f; Dec 50 %%: pass 2 / pass 1 = %.3f\n", len, err, p2 / p1);
    CHECK(err <= 3.0);
    CHECK(std::fabs(p2 / p1 - 0.5) < 0.01);
}

// Stop: the sine slows (fewer zero crossings later in the Div) to a halt, then silence.
TEST(glitch_stop_slows_the_sound_to_a_halt) {
    const int len = beat_len(48, 120);                                      // 1/4: half a second
    const GlitchRun r = glitch(GLTM_STOP, 1, 120, DspRig::blocks_for(0.3), DspRig::blocks_for(0.8));
    auto crossings = [&](size_t from, size_t to) {
        int n = 0;
        for (size_t i = from + 1; i < to; i++) n += (r.y[i - 1] < 0) != (r.y[i] < 0);
        return n;
    };
    const size_t q = static_cast<size_t>(len / 4);
    const int c1 = crossings(r.t0, r.t0 + q), c3 = crossings(r.t0 + 2 * q, r.t0 + 3 * q);
    const double after = peak(r.y, r.t0 + len + len / 50 + kBlock, r.t0 + len + kSampleRate / 10);   // (the halt: a little after the Div)
    std::printf("    zero crossings: first quarter %d, third %d; after the halt peak %.0f\n", c1, c3, after);
    CHECK(c1 > 40 && c3 < c1 * 0.6);
    CHECK(after == 0.0);
}

// Act off: the glitch fades out and the input comes back, bit for bit once the fade is over; no step larger than the sine's own.
TEST(glitch_act_off_brings_the_input_back_without_a_click) {
    Chain c(T_GLITCH, true);
    c.fx->param[GLT_DIV] = 5;
    CHECK(c.rig.eng.load(c.g) == Err::Ok);
    std::vector<double> y;
    c.rig.run(DspRig::blocks_for(0.3), &y);
    c.rig.eng.set_param(2, GLT_ACT, kUnity);
    c.rig.run(DspRig::blocks_for(0.3), &y);
    const size_t off = y.size();
    c.rig.eng.set_param(2, GLT_ACT, 0);
    c.rig.run(DspRig::blocks_for(0.2), &y);
    const std::vector<double> dry = Chain(T_GLITCH, true).play(0.9);
    double back = 0, step = 0;
    for (size_t i = off + kFade + 1; i < y.size(); i++) back = std::max(back, std::fabs(y[i] - dry[i]));
    for (size_t i = 1; i < y.size(); i++) step = std::max(step, std::fabs(y[i] - y[i - 1]));
    const double sine_step = 12000.0 * 2 * 3.14159265 * 220.0 / kSampleRate;
    std::printf("    after Act off vs the input %.0f; largest step %.0f (the sine's own %.0f)\n", back, step, sine_step);
    CHECK(back == 0.0);
    CHECK(step < sine_step * 4.0);                                         // (a 1.3 ms crossfade between two sines; a click is ~ 20000)
}

// The clock of a host (a plugin's song) gives a tempo that is no whole number: the Div follows it, also while the song stands still.
TEST(glitch_takes_the_tempo_of_a_host) {
    for (int mbpm : {93700, 121350}) {
        const int len = static_cast<int>(int64_t{12} * 60000 * kSampleRate / (int64_t{48} * mbpm));       // 1/16
        Chain c(T_GLITCH, true);
        c.fx->param[GLT_DIV] = 5;
        CHECK(c.rig.eng.load(c.g) == Err::Ok);
        c.rig.eng.play_clock(false, mbpm, 0);
        c.rig.run(DspRig::blocks_for(0.4));
        c.rig.eng.set_param(2, GLT_ACT, kUnity);
        std::vector<double> y;
        c.rig.run(DspRig::blocks_for(0.6), &y);
        const auto off = [&](int period) {                                   // how far a pass is from the one `period` samples before it
            double worst = 0;
            for (int k = 2 * kFade; k < len - 2 * kFade; k++) worst = std::max(worst, std::fabs(y[static_cast<size_t>(period + k)] - y[static_cast<size_t>(k)]));
            return worst;
        };
        std::printf("    %.2f BPM: a pass of %d samples repeats within %.0f; of the whole number's %d: %.0f\n", mbpm / 1000.0, len, off(len), beat_len(12, mbpm / 1000), off(beat_len(12, mbpm / 1000)));
        CHECK(off(len) <= 1.0);
        CHECK(off(beat_len(12, mbpm / 1000)) > 50.0);
    }
}
